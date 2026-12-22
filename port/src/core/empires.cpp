#include "core/notify.h"
#include "core/empires.h"
#include "core/endgame.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

#include "core/fleets.h"
#include "core/story.h"
#include "core/game.h"

namespace ig2 {

void empire_update_budget_shares(Game& game)
{
    auto& m = game.mem;
    for (uint32_t off = 0; off <= 0x330; off += 0x30) {
        double sum = 0.0;
        for (uint32_t k = 0; k < 3; k++)
            sum = sum + m.at<double>(0x96dfb0 + off + k * 8);
        for (uint32_t k = 0; k < 5; k++) {
            const int v = static_cast<int>(m.at<double>(0x96dfb0 + off + k * 8) * 100.0 / sum); // __ftol
            m.at<double>(0x999c00 + off + k * 8) = static_cast<double>(v) / 100.0;
        }
        double& s0 = m.at<double>(0x999c00 + off);
        double& s1 = m.at<double>(0x999c08 + off);
        double& s2 = m.at<double>(0x999c10 + off);
        double total;
        for (;;) {
            total = 0.0;
            total = total + s0;
            total = total + s1;
            total = total + s2;
            if (!(total < 1.0))
                break;
            if (s0 > 0.0)
                s0 = s0 + 0.01;
            else if (s1 > 0.0)
                s1 = s1 + 0.01;
            else
                s2 = s2 + 0.01;
        }
        if (total > 1.0) {
            const double v = s0 - (total - 1.0);
            s0 = v;
            if (v < 0.0) {
                s1 = v + s1;
                s0 = 0.0;
            }
            if (s1 < 0.0) {
                s2 = s2 + s1;
                s1 = 0.0;
            }
        }
    }
}

void initialize_empire_resources(Game& game, bool reset, int empire)
{
    auto& m = game.mem;
    if (reset) {
        static constexpr double kPercents[6] = {0.0, 40.0, 40.0, 20.0, 10.0, 10.0};
        for (int e = 1; e <= 18; e++)
            if (empire == e || empire == 0)
                for (uint32_t k = 0; k < 6; k++)
                    m.at<double>(0x96dfa8 + static_cast<uint32_t>(e - 1) * 0x30 + k * 8) = kPercents[k];
    }
    empire_update_budget_shares(game);
    for (int e = 1; e <= 18; e++) {
        if (empire != e && empire != 0)
            continue;
        const uint32_t off = static_cast<uint32_t>(e) * 0x30;
        if (reset) {
            m.at<int32_t>(0x9932e0 + off) = 0; // g_Empire_MoneyLimits
            m.at<int32_t>(0x9932e4 + off) = 0;
        }
        for (uint32_t k = 0; k < 10; k++)
            m.at<int32_t>(0x9932e8 + off + k * 4) = 0;
        const double money = m.at<double>(0x99c018 + static_cast<uint32_t>(e - 1) * 8); // g_Empire_Money_Array
        for (uint32_t k = 0; k < 5; k++)
            m.at<double>(0x982998 + off + k * 8) = m.at<double>(0x999bd0 + off + k * 8) * money; // pools = shares * money
    }
}

} // namespace ig2

namespace ig2 {

namespace {

int32_t ftol(double v) { return static_cast<int32_t>(static_cast<int64_t>(v)); }
int sign(int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }

} // namespace

void game_check_victory(Game& game)
{
    auto& m = game.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const auto active = [&](int e) { return m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) != 0; };
    int others = 0, not_allied = 0, last = 0;
    for (int e = 1; e <= m.at<int32_t>(0x6d2cf8); e++) // g_MajorEmpireCount
        if (active(e) && e != player) {
            others++;
            last = e;
            if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(e + player * 19) * 0x26) != 5) // not allied
                not_allied++;
        }
    if (others == 0 && active(player) && m.at<int32_t>(0x99c008) < 0xe) // g_CurrentViewMode
        game_win(game, true);
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    const int race_index = m.at<int32_t>(0x712664); // g_SelectedRaceIndex (> 0: the campaign)
    if (net || race_index < 1)
        return;
    if (active(player) && not_allied == 0) {
        game_win(game, true); // only allies left
        return;               // (the last rival's check needs a rival not allied)
    }
    if (m.at<int32_t>(0xba1460) == 0 && active(player) && others == 1 && not_allied > 0) {
        const float rival = m.at<float>(0x99c588 + static_cast<uint32_t>(last) * 4);
        const float own = m.at<float>(0x99c588 + static_cast<uint32_t>(player) * 4);
        if (static_cast<float>(rival + rival) < own &&
            m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(last) * 4) * 2 < m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player) * 4)) {
            m.at<int32_t>(0xba1464) = last; // g_Story_LastRivalEmpireID
            story_start(game, 0x195, false);
        }
    }
}

void handle_empire_defeat(Game& game, int e)
{
    auto& m = game.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    if (e < 9 && e != player)
        add_game_message(game, 3, race_name(game, e), false, false);
    for (int f = 1; f <= m.at<int32_t>(0x993a58); f++)
        if (game.fleet(f)[0x15] == e)
            fleet_delete(game, f);
    // CloseDiplomacyEventForEmpire (0x4807d0): the conversation open with it (its event
    // record is the last with its ID, g_CurrentDiplomaticEventIndex) ends: the
    // conversation's state goes back to none
    if (e < 9) {
        int found = -1;
        for (int k = 0; k < m.at<int32_t>(0x834504); k++) // g_NumDiplomaticEvents
            if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(k) * 0xc4) == e)
                found = k;
        if (found != -1 && m.at<int32_t>(0x6c81c8) == found) { // g_CurrentDiplomaticEventIndex
            m.at<uint8_t>(0x8a76f5) = 0;  // g_Diplomacy_TextLookupFlag_Unused
            m.at<uint8_t>(0x8ab599) = 0;  // g_DiploConv_ProposalReady
            m.at<int32_t>(0x6c81d8) = -1; // g_DiploMenu_ActiveSub
            m.at<int32_t>(0x6c81dc) = -1; // g_DiploOffer_SavedActiveSub
            m.at<uint8_t>(0x8aa651 + static_cast<uint32_t>(found) * 0xc4) = 0; // g_DiplomaticEvents_RestoreMenus_NeverSet
            m.at<int32_t>(0x833ad4) = -1; // g_DiploConv_ActionSubmenu
            m.at<int32_t>(0x8a94e0) = -1; // g_DiploConv_Action
            m.at<int32_t>(0x8ab594) = 0;  // g_DiploConv_ExchangeStage
            m.at<int32_t>(0x6c81c8) = -1;
        }
    }
    m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) = 0; // g_EmpireActiveFlags
    if (e == player && m.at<uint8_t>(0x99c581)) // g_Multiplayer_GameActiveFlag (on in a single game too)
        game_lose(game);
    game_check_victory(game);
}

void empire_daily_update(Game& game)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(0x6d2cfc); // g_EmpireCount
    auto strength = [&](int e) -> float& { return m.at<float>(0x99c588 + static_cast<uint32_t>(e) * 4); };
    auto planets = [&](int e) -> int32_t& { return m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(e) * 4); };
    auto defence = [&](int e) -> float& { return m.at<float>(0x993974 + static_cast<uint32_t>(e) * 4); };
    auto active = [&](int e) { return m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) != 0; };
    for (int e = 1; e <= n; e++) {
        strength(e) = 1.0f;
        planets(e) = 0;
        defence(e) = 0.0f;
    }
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    for (int p = 1; p <= max_planets; p++) {
        const uint32_t rec = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
        const int e = m.at<uint8_t>(rec + 0x20);
        if (e == 0)
            continue;
        m.at<int32_t>(0x99c634 + static_cast<uint32_t>(e) * 4) = 100; // g_Empire_NoPlanetDaysLeft
        const float a = static_cast<float>((m.at<int32_t>(rec + 0x74) + m.at<int32_t>(rec + 0x70)) / 200);
        const float b = static_cast<float>(m.at<int32_t>(rec + 0x5c) + m.at<int32_t>(0x99c10c + static_cast<uint32_t>(p) * 4));
        const float c = static_cast<float>(m.at<int32_t>(rec + 0x28) / 2000);
        planets(e)++;
        strength(e) = static_cast<float>(static_cast<double>(a) + b + c + strength(e));
    }
    const int fleets = m.at<int32_t>(0x993a58);
    for (int f = 1; f <= fleets; f++) {
        const uint8_t* r = game.fleets.at(static_cast<std::size_t>(f)).data();
        if (r[0x15] == 0xff)
            continue;
        const int e = r[0x15];
        int32_t fp, tank;
        std::memcpy(&fp, r + 0x60, 4);
        std::memcpy(&tank, r + 0x68, 4);
        const float d = static_cast<float>(fp), t = static_cast<float>(tank);
        strength(e) = static_cast<float>(static_cast<double>(t) + strength(e) + d);
        defence(e) = static_cast<float>(static_cast<double>(d) + defence(e));
    }
    for (int e = 1; e <= n; e++) {
        if (!active(e) || planets(e) != 0 || !m.at<uint8_t>(0x6e12e4 + static_cast<uint32_t>(e)))
            continue;
        int32_t& days = m.at<int32_t>(0x99c634 + static_cast<uint32_t>(e) * 4);
        days--;
        if (days <= 0 || (m.at<uint32_t>(0x99c588 + static_cast<uint32_t>(e) * 4) == 0x3f800000 && days <= 0x5f))
            handle_empire_defeat(game, e);
    }
    auto rec_of = [](int a, int b) { return 0x9fc150 + static_cast<uint32_t>(19 * a + b) * 0x26; };
    auto s16 = [&](uint32_t a) -> int16_t& { return m.at<int16_t>(a); };
    auto add16 = [&](uint32_t a, int v) { s16(a) = static_cast<int16_t>(s16(a) + v); };
    const double ln5 = std::log(5.0);
    for (int a = 1; a <= n; a++)
        for (int b = 1; b <= n; b++) {
            if (a == b || !active(a) || !active(b))
                continue;
            const uint32_t r = rec_of(a, b);
            const double ratio = static_cast<double>(strength(a)) / strength(b);
            const int32_t v = ftol(m.at<double>(0x67ee98) / ln5 * std::log(ratio));
            int x = 5000 - v;
            x = x < 0 ? 0 : (x > 10000 ? 10000 : x);
            s16(r + 0x1c) = static_cast<int16_t>(10000 - x); // relative strength
            add16(r + 0xa, -5);
            if (s16(r + 0xa) < 0)
                s16(r + 0xa) = 0;
            add16(r, -5);
            if (s16(r) < 0)
                s16(r) = 0;
            add16(r + 8, -5);
            if (s16(r + 8) != 0)
                s16(r + 8) = 0;
            const uint8_t rel = m.at<uint8_t>(r + 0x25);
            if (rel == 1)
                add16(r + 2, -8);
            if (rel == 4)
                add16(r + 2, 6);
            if (rel == 5)
                add16(r + 2, 8);
            if (rel <= 1 && s16(r + 2) > 5000)
                s16(r + 2) = 5000;
            if (rel >= 5 && s16(r + 2) < 5000)
                s16(r + 2) = 5000;
            add16(r + 2, sign(5000 - s16(r + 2)) * 4);
            if (s16(r + 2) < 0)
                s16(r + 2) = 0;
            if (s16(r + 2) > 10000)
                s16(r + 2) = 10000;
            add16(r + 4, sign(5000 - s16(r + 4)));
            add16(r + 0xc, sign(5000 - s16(r + 0xc)) * 3);
            add16(r + 0xe, sign(s16(r + 0x1c) - s16(r + 0xe)) * 4);
            add16(r + 0x10, sign(5000 - s16(r + 0x10)));
            for (uint32_t off = 0x12; off <= 0x1a; off += 2)
                add16(r + off, -5);
            for (uint32_t off = 0x12; off <= 0x1a; off += 2)
                if (s16(r + off) < 0)
                    s16(r + off) = 0;
            float f = static_cast<float>(static_cast<double>(strength(a)) / strength(b));
            if (f < m.at<double>(0x67e310))
                f = 0.5f;
            if (f > m.at<double>(0x67e308))
                f = 1.5f;
            const int16_t trust = s16(r + 0xc);
            if (trust < 5000) {
                const float t = static_cast<float>(trust - 5000);
                s16(r + 6) = static_cast<int16_t>(ftol(static_cast<double>(t) * f + m.at<float>(0x67e390)));
            } else {
                s16(r + 6) = trust;
            }
            if (s16(r + 0x10) > 5000)
                s16(r + 6) = static_cast<int16_t>(
                    ftol(static_cast<double>(s16(r + 0x10) - 5000) * m.at<double>(0x67e4d0) + static_cast<double>(s16(r + 6))));
            float count = 0.0f, sum = 0.0f;
            for (int pa = 1; pa <= max_planets; pa++) {
                const uint32_t ra = 0x96f520 + static_cast<uint32_t>(pa) * 0x188;
                if (m.at<uint8_t>(ra + 0x20) != a)
                    continue;
                for (int pb = 1; pb <= max_planets; pb++) {
                    const uint32_t rb = 0x96f520 + static_cast<uint32_t>(pb) * 0x188;
                    if (m.at<uint8_t>(rb + 0x20) != b)
                        continue;
                    count = static_cast<float>(static_cast<double>(count) + m.at<float>(0x67e2fc));
                    const int dx = ftol(static_cast<double>(m.at<float>(ra + 0x18)) - m.at<float>(rb + 0x18));
                    const int dy = ftol(static_cast<double>(m.at<float>(ra + 0x1c)) - m.at<float>(rb + 0x1c));
                    const int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                    sum = static_cast<float>(static_cast<double>(static_cast<float>(d)) + sum);
                }
            }
            if (count != m.at<float>(0x67e320))
                s16(r + 0x20) = static_cast<int16_t>(
                    ftol(static_cast<double>(sum) * m.at<float>(0x67e468) / count / m.at<float>(0x67e838)));
            else
                s16(r + 0x20) = 0;
            int views = 5000;
            if (n >= 1) {
                for (int k = 1; k <= n; k++) {
                    if (!active(k) || k == a || k == b)
                        continue;
                    const uint32_t rak = rec_of(a, k), rbk = rec_of(b, k);
                    views += ((s16(rbk + 0x22) - 5000) * (s16(rak + 0x22) - 5000)) / 7000 +
                             (m.at<uint8_t>(rbk + 0x25) - 3) * (m.at<uint8_t>(rak + 0x25) - 3) * 250;
                }
                views = views > 10000 ? 10000 : (views < 0 ? 0 : views);
            }
            s16(r + 0x1e) = static_cast<int16_t>(views);
        }
    static constexpr int kRelationBonus[6] = {0, -2000, -1000, 0, 1000, 2000};
    for (int a = 1; a <= n; a++)
        for (int b = 1; b <= n; b++) {
            if (a == b || !active(a) || !active(b))
                continue;
            const uint32_t r = rec_of(a, b);
            const int pd = s16(r + 0x20) - 5000;
            const int cpd = pd < 0 ? pd : 0;
            const uint8_t rel = m.at<uint8_t>(r + 0x25);
            double t = m.at<double>(0x67e860) - static_cast<double>(s16(r + 0xa)) * m.at<double>(0x67e310);
            t -= static_cast<double>(s16(r));
            t += (static_cast<double>(s16(r + 6) - 5000) + cpd) * m.at<double>(0x67e310);
            t += kRelationBonus[rel]; // (a relation above 5 would read past the table)
            t += static_cast<double>(s16(r + 0x1e) - 5000) * m.at<double>(0x67e598);
            t += static_cast<double>(s16(r + 0x1c) - 5000) * m.at<double>(0x67e330);
            t += static_cast<double>(s16(r + 2) - 5000) * m.at<double>(0x67e4d0);
            t += static_cast<double>(s16(r + 4) - 5000);
            int16_t att = static_cast<int16_t>(ftol(t));
            if (rel == 1 && att >= 3000)
                att = 3000;
            if (rel == 2 && att >= 5000)
                att = 5000;
            if (rel == 4 && att <= 4000)
                att = 4000;
            if (rel == 5 && att <= 7000)
                att = 7000;
            s16(r + 0x22) = att;
            if (rel >= 4)
                for (uint32_t i = 1; i <= 192; i++)
                    if (m.at<uint8_t>(0x982d38 + i * 0x114 + 0x45 + static_cast<uint32_t>(b)) == 5)
                        m.at<uint8_t>(0x982df8 + i * 0x114 + static_cast<uint32_t>(9 * a + b)) = 1;
            for (uint32_t off : {0x0u, 0x2u, 0x4u, 0x6u, 0x8u, 0xau, 0xcu, 0xeu, 0x12u, 0x14u, 0x16u, 0x18u, 0x1au, 0x1cu,
                                 0x1eu, 0x20u, 0x22u}) {
                const int16_t v = s16(r + off);
                s16(r + off) = v >= 10000 ? 10000 : (v <= 0 ? 0 : v);
            }
        }
    for (int a = 1; a <= n; a++) {
        if (!active(a))
            continue;
        int32_t& ws = m.at<int32_t>(0xa03ae8 + static_cast<uint32_t>(a) * 4); // g_AI_WarState
        ws = 1;
        float enemies = 0.0f;
        for (int k = 1; k <= n; k++)
            if (active(k) && k != a && m.at<uint8_t>(rec_of(a, k) + 0x25) == 1) {
                enemies = static_cast<float>(static_cast<double>(enemies) + defence(k));
                ws = 2;
            }
        if (ws == 2 && enemies > defence(a))
            ws = 3;
        if (ws == 3 && planets(a) <= 2)
            ws = 4;
        if (planets(a) == 0)
            ws = 5;
    }
}

} // namespace ig2
