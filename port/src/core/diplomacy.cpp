#include "core/diplomacy.h"

#include "core/ai_daily.h"
#include "core/campaign.h"
#include "core/game.h"
#include "core/globals.h"

#include <stdexcept>
#include <cstring>

namespace ig2 {

void diplomacy_load_specials(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0x8a7700) = 0; // g_DiploSpecialActive_Count
    if (m.at<int32_t>(0x8ab5b8) != 0) // g_DiploSpecial_Loaded
        return;
    int32_t& count = m.at<int32_t>(0x83451c); // g_DiploSpecial_Count
    count = 0;
    m.at<int32_t>(0x8ab5b8) = 1;
    game.diplo_specials.clear();
    int state = 0, n = 0, k = 0;
    for (std::string line : read_text_lines(game, "diplomac\\special.eng")) {
        if (line.size() > 999)
            line.resize(999);
        line = line.substr(0, std::strlen(line.c_str()));
        while (!line.empty() && static_cast<signed char>(line.back()) <= 0x1f)
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        const uint32_t rec = 0x8a78c0 + static_cast<uint32_t>(count) * 0x48;
        bool ok = false;
        if (state == 0) {
            const auto slash = line.find('/');
            if (line[0] == '#' && slash != std::string::npos) {
                m.at<int32_t>(rec) = crt_atoi(line.substr(1, slash - 1).c_str());
                n = crt_atoi(line.c_str() + slash + 1);
                if (n > 0 && n < 6) {
                    if (static_cast<int>(game.diplo_specials.size()) <= count)
                        game.diplo_specials.resize(static_cast<std::size_t>(count + 1));
                    auto& sp = game.diplo_specials[static_cast<std::size_t>(count)];
                    sp.lines1.assign(static_cast<std::size_t>(n), std::string());
                    sp.lines2.assign(static_cast<std::size_t>(n), std::string());
                    game.heap_pointer(rec + 0x40, true);
                    game.heap_pointer(rec + 0x44, true);
                    k = 0;
                    ok = true;
                }
            }
        } else if (line.size() > 1 && line[0] == '-') {
            auto& sp = game.diplo_specials[static_cast<std::size_t>(count)];
            const std::string text = line.substr(2 <= line.size() ? 2 : line.size());
            if (state == 1)
                std::memcpy(m.ptr(rec + 4, static_cast<uint32_t>(text.size() + 1)), text.c_str(), text.size() + 1);
            else if (state == 2) {
                sp.text38 = text;
                game.heap_pointer(rec + 0x38, true);
            } else if (state == 3) {
                sp.text3c = text;
                game.heap_pointer(rec + 0x3c, true);
            } else if (state == 4)
                sp.lines1[static_cast<std::size_t>(k)] = text;
            else {
                sp.lines2[static_cast<std::size_t>(k)] = text;
                if (++k < n)
                    state = 3;
            }
            ok = true;
        }
        if (!ok)
            continue; // LogError "Error in special file"
        if (++state == 6) {
            count++;
            state = 0;
        }
    }
}

void init_message_system(Game& game)
{
    auto& m = game.mem;
    diplomacy_load_specials(game);
    m.at<int32_t>(0x834504) = 0; // g_NumDiplomaticEvents
    for (uint32_t a = 0x8aa640; a < 0x8ab590; a += 0xc4) {
        m.at<int32_t>(a - 8) = 0;
        m.at<int32_t>(a) = 0;
        m.at<uint8_t>(a + 4) = 0;
        m.at<int32_t>(a + 8) = 0;
        m.at<uint8_t>(a + 0xc) = 1;
        m.at<uint8_t>(a + 0xe) = 0;
        m.at<uint8_t>(a + 0xf) = 0;
        m.at<uint8_t>(a + 0x10) = 0;
        m.at<uint8_t>(a + 0xd) = 0;
        m.at<uint8_t>(a + 0x11) = 0;
        m.at<int32_t>(a + 0x14) = -1;
        m.at<int32_t>(a + 0x18) = -1;
        m.at<int32_t>(a + 0x1c) = -1;
    }
    m.at<uint8_t>(0x8ab59c) = 1; // g_Diplomacy_MessageSystemReady
    game.crt.srand(game.wall_clock());
    for (uint32_t e = 0; e < 18; e++) {
        m.at<int32_t>(0x834530 + e * 4) = game.crt.rand() % 10;     // unused
        m.at<int32_t>(0x8a7720 + e * 4) = game.crt.rand() % 10;     // unused
        m.at<int32_t>(0x8a9714 + e * 4) = game.crt.rand() % 12 + 1; // g_Diplo_BirthdayMonth
        m.at<int32_t>(0x8a779c + e * 4) = game.crt.rand() % 10;     // unused
        const int age = game.crt.rand() % 10 + 30;
        m.at<uint8_t>(0x8a9d61 + e) = 0;          // g_Diplo_BirthdaySent
        m.at<int32_t>(0x8a9d14 + e * 4) = age;    // g_Diplo_EmperorAge
    }
    m.at<int32_t>(0x8a6a90) = -1; // g_Diplomacy_LastUpdateDay
    m.at<uint8_t>(0x8ab5a0) = 0;  // g_DiplomacyUI_Opened
}

namespace {

// The relation matrix (0x26-byte records from 0x9fc150, a * 19 + b: how a sees b).
constexpr uint32_t kMatrix = 0x9fc150;
enum : uint32_t {
    kSpyGrievance = 0x00,
    kTreatyHistory = 0x02,
    kGrudge = 0x0a,
    kTrust = 0x0c,
    kGiftBalance = 0x10,
    kRelativeStrength = 0x1c,
    kSharedViews = 0x1e,
    kAttitude = 0x22,
    kTradeAgreement = 0x24,
    kRelation = 0x25,
};

struct Diplo {
    Game& game;
    Memory& m;
    explicit Diplo(Game& g) : game(g), m(g.mem) {}

    uint32_t rec(int a, int b) { return kMatrix + static_cast<uint32_t>(a * 19 + b) * 0x26; }
    int16_t v(int a, int b, uint32_t off) { return m.at<int16_t>(rec(a, b) + off); }
    uint8_t rel(int a, int b) { return m.at<uint8_t>(rec(a, b) + kRelation); }
    bool net() { return m.at<uint8_t>(0x99c582) != 0; } // g_IsNetworkGame
    int draw(int lo, int hi) { return game.rng.draw(9, lo, hi); }

    // Empire_CountWars (0x4dd9d0): the empires a is at war with (status 1).
    int count_wars(int a)
    {
        int n = 0;
        for (int c = 1; c <= m.at<int32_t>(0x6d2cfc); c++) // g_EmpireCount
            if (c != a && rel(a, c) == 1)
                n++;
        return n;
    }

    // CanProposeCeaseFire (0x491050) and CanMakePeace (0x491160)(a, b, bias): at war
    // (cease fire) or below Neutral (peace), trust above 4,899 and either trust above
    // 5,499, b's relative strength at least 5,500 (6,000 for peace) or two wars; then
    // relative strength + ftol(((shared views - 5000) * 0.2 - (grudge + spy
    // grievance) * 0.5) / 2) + (trust - 5000) / 2 + bias above (13 - wars) * 500
    // ((15 - wars) * 500 for peace). Network games add 1,000 to the bias.
    bool can_settle(int a, int b, int bias, bool peace)
    {
        if (net())
            bias += 1000;
        if (peace ? rel(a, b) >= 3 : rel(a, b) != 1)
            return false;
        const double views = static_cast<double>(v(a, b, kSharedViews) - 5000) * 0.2;
        const double hate = (static_cast<double>(v(a, b, kGrudge)) + static_cast<double>(v(a, b, kSpyGrievance))) * 0.5;
        const int term = static_cast<int32_t>((views - hate) / 2.0);
        const int wars = count_wars(a);
        const int trust = v(a, b, kTrust);
        const int strength = v(a, b, kRelativeStrength);
        if (trust < 0x1324 || (trust < 0x157c && strength < (peace ? 0x1770 : 0x157c) && wars <= 1))
            return false;
        return strength + term + (trust - 5000) / 2 + bias > ((peace ? 15 : 13) - wars) * 500;
    }

    // CanProposeAlliance (0x4912e0)(a, b, bias): with a pact, trust above 4,899, spy
    // grievance below 1,000, treaty history above 5,720, attitude + bias above 7,000
    // (bias +1,000 in network games) and b not a's war target; refused when a is one
    // of the two strongest empires other than b and b is already allied with both.
    bool can_propose_alliance(int a, int b, int bias)
    {
        if (net())
            bias += 1000;
        const auto strength = [&](int e) { return m.at<float>(0x99c588 + static_cast<uint32_t>(e) * 4); };
        const auto active = [&](int e) { return m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) != 0; };
        const int n = m.at<int32_t>(0x6d2cf8); // g_MajorEmpireCount
        int first = 0;
        for (int e = 1; e <= n; e++)
            if (active(e) && e != b && (first == 0 || strength(first) < strength(e)))
                first = e;
        int second = 0;
        for (int e = 1; e <= n; e++)
            if (active(e) && e != b && e != first && (second == 0 || strength(second) < strength(e)))
                second = e;
        // rel(b, first) and rel(b, second) == 5, plus a being one of them: below 3
        const int lined_up = (rel(b, first) == 5) + (a == first || a == second) + (rel(b, second) == 5);
        return rel(a, b) == 4 && lined_up < 3 && v(a, b, kTrust) > 0x1323 && v(a, b, kSpyGrievance) < 1000 &&
               v(a, b, kTreatyHistory) > 0x1658 && v(a, b, kAttitude) + bias > 7000 && ai_pick_war_target(game, a) != b;
    }

    void move(int a, int b);
};

// One computer empire a's diplomatic move towards b (the body of ProcessDiplomacyAI's
// loop, from the decision to speak). A later match replaces an earlier one; at most
// one message goes out. g_DiplomacyProcessingActive (0xba1448, set while a network
// message is handled) cuts the checks short.
void Diplo::move(int a, int b)
{
    const uint32_t R = rec(a, b);
    const auto busy = [&] { return m.at<int32_t>(0xba1448) != 0; };
    const auto relation = [&] { return m.at<uint8_t>(R + kRelation); };
    int32_t& peace_days = m.at<int32_t>(0x99045c + static_cast<uint32_t>(a * 19 + b) * 4); // g_Diplomacy_PeaceDaysLeft
    int category = -1, kind = 0, third = 0;

    // the friendly offers (category 0 treaties, category 6 talk)
    [&] {
        if (busy())
            return;
        if (relation() < 3) {
            if (can_settle(a, b, -1000, true) && draw(1, 100) < 51 && draw(1, 2) == 1)
                category = 0, kind = 1; // peace treaty
            if (busy())
                return;
        }
        if (relation() == 1) {
            if (can_settle(a, b, -1000, false) && draw(1, 100) < 34 && draw(1, 2) == 1)
                category = 0, kind = 0; // cease fire
            if (busy())
                return;
        }
        if (relation() == 3) {
            const int bias = net() ? 0 : -1000;
            if (v(a, b, kTrust) > 0x1323 && v(a, b, kSpyGrievance) < 1000 && v(a, b, kAttitude) + bias > 6000 &&
                ai_pick_war_target(game, a) != b && draw(1, 100) < 34) {
                if (draw(1, 2) == 1)
                    category = 0, kind = 3; // nonaggression pact
                else
                    category = 6, kind = 2; // talk: improve the relationship
            }
            if (busy())
                return;
        }
        if (relation() == 4) {
            if (can_propose_alliance(a, b, -1000) && draw(1, 100) < 34) {
                if (draw(1, 3) == 1)
                    category = 0, kind = 5; // alliance
                else if (draw(1, 2) == 1)
                    category = 6, kind = 2;
            }
            if (busy())
                return;
        }
        if (relation() > 3 && m.at<uint8_t>(R + kTradeAgreement) == 0) {
            const int bias = net() ? 400 : -600;
            const int trust = v(a, b, kTrust), gifts = v(a, b, kGiftBalance);
            if (trust > 0x1323 && v(a, b, kSpyGrievance) < 1000 && (v(a, b, kTreatyHistory) > 0x14f0 || gifts > 0x13ec) &&
                v(a, b, kAttitude) + bias + (gifts - 5000) / 2 > 7000 && ai_pick_war_target(game, a) != b &&
                draw(1, 100) < 34)
                category = 0, kind = 8; // trade agreement
        }
    }();

    if (relation() == 5 && draw(1, 100) < 6)
        category = 6, kind = 8; // talk: compliments to an ally

    // the hostile branch
    bool turn_on = false;
    [&] {
        if (draw(1, 100) >= 51)
            return;
        if (!(ai_pick_war_target(game, a) == b ||
              (draw(1, 100) < 51 && relation() == 1 && !can_settle(a, b, -1000, false))) ||
            peace_days >= 500)
            return;
        if (relation() < 2) {
            const int wars = count_wars(a);
            const int strength = v(a, b, kRelativeStrength);
            if (strength > 6999 || (strength > 5999 && wars > 1))
                return; // b is much stronger
        }
        if (draw(1, 100) < 31 && relation() < 4) {
            category = 6;
            kind = draw(1, 2) == 1 ? 1 : 4; // talk: threat or insult
        }
        if (draw(1, 100) < 51)
            turn_on = true;
    }();
    if (draw(1, 100) < 51 && v(a, b, kSpyGrievance) > 1000 && relation() > 1) {
        category = 6, kind = 3; // talk: your spies did too much damage
        draw(1, 100);           // drawn and not used
        turn_on = true;
    }

    [&] {
        if (busy())
            return;
        if (turn_on && relation() > 2) {
            if (relation() == 5)
                category = 0, kind = 6; // break the alliance
            if (relation() == 4)
                category = 0, kind = 4; // break the pact
            if (draw(1, 100) < 51 && (relation() == 3 || m.at<int32_t>(0x712668) > 2) && // g_Difficulty
                ai_pick_war_target(game, a) == b && peace_days < 0) {
                const auto race = [&](int e) { return m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e)); };
                if (race(a) == 5 || race(b) == 5 || (!m.at<uint8_t>(0x9965b3) && !net()))
                    throw std::logic_error("ProcessDiplomacyAI: Diplomacy_DeclareWar (not ported)");
                throw std::logic_error("ProcessDiplomacyAI: a war declaration message (not ported)");
            }
            if (busy())
                return;
        }
        if (draw(1, 100) < 26 && relation() > 2) {
            const int c = ai_pick_war_target(game, a);
            if (c > 0 && c != b && v(b, c, kAttitude) < 0x1194 && rel(b, c) == 3) {
                if (draw(1, 2) == 1)
                    category = 0, kind = 7; // declare war together on c
                else
                    category = 6, kind = 6; // talk: report a plot of c
                third = c;
            }
        }
    }();

    draw(1, 100); // drawn and not used
    if (category >= 0) {
        m.at<int32_t>(0x9fc00c + static_cast<uint32_t>(b + a * 9) * 4) = 0; // g_Diplomacy_DaysSinceAIMessage
        (void)kind;
        (void)third;
        throw std::logic_error("ProcessDiplomacyAI: Diplomacy_SendMessage (not ported)");
    }
}

} // namespace

void process_diplomacy_ai(Game& game)
{
    auto& m = game.mem;
    Diplo d(game);
    const bool net = d.net();
    const bool enabled = m.at<uint8_t>(0x9965b3) != 0; // g_Feature_DiplomacyEnabled
    if (m.at<int32_t>(0x9a301c) != 0 || (!enabled && !net)) // g_Debug_AIDisabled
        return;
    const int n = m.at<int32_t>(0x6d2cf8); // g_MajorEmpireCount
    // g_Diplomacy_DaysSinceAIMessage: rows of 9 from empire 1, columns 1..n
    for (int a = 1; a <= n; a++)
        for (int b = 1; b <= n; b++)
            m.at<int32_t>(0x9fc00c + static_cast<uint32_t>(b + a * 9) * 4)++;
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0; // g_CheatMode
    for (int a = 1; a <= m.at<int32_t>(0x6d2cf8); a++) {
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(a)) == 1) // g_EmpireControllerType: human
            continue;
        for (int b = 1; b <= m.at<int32_t>(0x6d2cf8); b++) {
            if (a == b || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(a)) || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(b)) ||
                a == 5 || b == 5 || !m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(b + a * 19)))
                continue;
            const int days = m.at<int32_t>(0x9fc00c + static_cast<uint32_t>(b + a * 9) * 4);
            if (!(days > 300 || (days > 30 && cheat && !net)))
                continue;
            if (game.rng.draw(9, 1, 100) != 1 && !(cheat && !net && game.rng.draw(9, 1, 10) == 1))
                continue;
            if (!net) {
                if (b == m.at<int32_t>(0x6d2c68)) { // g_Player_EmpireID
                    // a's unanswered message to the player (the last event from a; -1
                    // when none, which reads the byte before the first record)
                    int ev = -1;
                    for (int k = 0; k < m.at<int32_t>(0x834504); k++) // g_NumDiplomaticEvents
                        if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(k) * 0xc4) == a)
                            ev = k;
                    if (m.at<uint8_t>(static_cast<uint32_t>(0x8aa64f + ev * 0xc4)) != 0)
                        continue;
                }
                if (!enabled)
                    continue;
            }
            d.move(a, b);
        }
    }
}

void diplomacy_declare_war(Game& game, int a, int b, bool declared, int skip)
{
    auto& m = game.mem;
    if (a == 9 || a == 10 || b == 9 || b == 10 || a == b)
        return;
    const auto rec = [](int x, int y) { return kMatrix + static_cast<uint32_t>(x * 19 + y) * 0x26; };
    const auto disc = [&](int x, int y) -> uint8_t& { return m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(x * 19 + y)); };
    const uint8_t old = m.at<uint8_t>(rec(a, b) + kRelation);
    if (old == 1)
        return;
    disc(a, b) = 1;
    disc(b, a) = 1;
    // the old status's row of the grudge tables: alliance 0, pact 1, neutral 2, else 3
    const int row = old == 5 ? 0 : old == 4 ? 1 : old == 3 ? 2 : 3;
    const int column = declared ? 0 : 1;
    int16_t& victim_trust = m.at<int16_t>(rec(b, a) + kTrust);
    if (victim_trust > 1999)
        victim_trust = 2000;
    for (int c = 1; c < 19; c++) {
        const uint8_t rel_bc = m.at<uint8_t>(rec(b, c) + kRelation);
        if (rel_bc == 1 || rel_bc == 2 || !disc(c, a) || c == a || c == skip)
            continue;
        const uint32_t k = static_cast<uint32_t>(row + column * 4) * 8;
        // g_Diplomacy_WarGrudge_Victim (0x6c7d94) for b itself, _Others (0x6c7d98) for the rest
        const int16_t add = m.at<int16_t>((c == b ? 0x6c7d94 : 0x6c7d98) + k);
        const uint32_t R = rec(c, a);
        m.at<int16_t>(R + kGrudge) = static_cast<int16_t>(m.at<int16_t>(R + kGrudge) + add);
        // the cut is to trust (+0x0c), the clamp at 0 to effective trust (+0x06): a bug
        if (rel_bc == 5) {
            m.at<int16_t>(R + kTrust) = static_cast<int16_t>(m.at<int16_t>(R + kTrust) - 5000);
            if (m.at<int16_t>(R + 6) < 0)
                m.at<int16_t>(R + 6) = 0;
        }
        if (rel_bc == 4) {
            m.at<int16_t>(R + kTrust) = static_cast<int16_t>(m.at<int16_t>(R + kTrust) - 2000);
            if (m.at<int16_t>(R + 6) < 0)
                m.at<int16_t>(R + 6) = 0;
        }
    }
    m.at<uint8_t>(rec(a, b) + kRelation) = 1;
    m.at<uint8_t>(rec(b, a) + kRelation) = 1;
    m.at<uint8_t>(rec(a, b) + kTradeAgreement) = 0;
    m.at<uint8_t>(rec(b, a) + kTradeAgreement) = 0;
    const int player = m.at<int32_t>(0x6d2c68);
    if ((disc(player, a) || disc(player, b) || m.at<uint8_t>(0x99c68c)) && a < 9 && b < 9)
        game.not_ported("AddGameMessage_TwoParams 6 (a war declared)");
    const auto has_event = [&](int e) {
        for (int k = 0; k < m.at<int32_t>(0x834504); k++)
            if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(k) * 0xc4) == e)
                return true;
        return false;
    };
    if (a == player && !has_event(b))
        game.not_ported("OnEmpireMet (war declared)");
    if (b == player && !has_event(a))
        game.not_ported("OnEmpireMet (war declared)");
}

void diplomacy_daily_update(Game& game)
{
    auto& m = game.mem;
    int32_t& last = m.at<int32_t>(0x8a6a90); // g_Diplomacy_LastUpdateDay
    const int32_t day = m.at<int32_t>(0x993f08);
    if (last != day) {
        last = day;
        if (m.at<int32_t>(0x993284) == 1 && day == 1) { // a new year: the emperors' birthdays
            std::memset(&m.at<uint8_t>(0x8a9d61), 0, 18); // g_Diplo_BirthdaySent
            for (uint32_t a = 0x8a9d14; a < 0x8a9d59; a += 4)
                m.at<int32_t>(a)++; // g_Diplo_EmperorAge
        }
    }
    if (!m.at<uint8_t>(0x8ab59c)) // g_Diplomacy_MessageSystemReady
        return;
    m.at<int32_t>(0x8a9fd4) = m.at<int32_t>(0x993a14) / 100; // g_DiplomacyUI_ClockHundreds_Unused (g_Game_Clock / 100)
    const int n = m.at<int32_t>(0x834504);                    // g_NumDiplomaticEvents
    m.at<int32_t>(0x834918) = n;                              // g_DiplomacyUI_ShownEventCount
    auto rel = [&](int a, int b) { return m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(a * 19 + b) * 0x26); };
    auto hostage = [&](int e) { return m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(e) * 4); }; // g_Empire_HostageKind
    auto owner = [&](int p) { return static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20)); };
    for (int k = 0; k < m.at<int32_t>(0x834918); k++) {
        // the event record (0xc4 bytes from g_DiplomaticEvents_ID_Array 0x8aa638):
        // +0x17 pending, +0x38 from, +0x3c to, +0x40 kind, +0x44 / +0x4c the two
        // offers, +0x48 / +0x50 their planets, +0x58 cancelled
        const uint32_t E = 0x8aa638 + static_cast<uint32_t>(k) * 0xc4;
        auto v = [&](uint32_t off) { return m.at<int32_t>(E + off); };
        if (m.at<uint8_t>(E + 0x58) || !m.at<uint8_t>(E + 0x17))
            continue;
        const int from = v(0x38), to = v(0x3c), kind = v(0x40), give = v(0x44), take = v(0x4c);
        bool cancel = false;
        if (kind == 0 && give == 5 && rel(from, to) == 5)
            cancel = true;
        if (kind == 1) {
            if (give == 4 && hostage(to) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != from)
                cancel = true;
            if (give == 5 && rel(v(0x48), from) == 1)
                cancel = true;
            if (take == 4 && hostage(from) == 0)
                cancel = true;
            if (take == 2 && owner(v(0x50)) != to)
                cancel = true;
            if (take == 5 && rel(v(0x50), to) == 1)
                cancel = true;
        }
        if (kind == 2) {
            if (give == 4 && hostage(from) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != to)
                cancel = true;
            if (give == 5 && rel(v(0x48), to) == 1)
                cancel = true;
        }
        if (kind == 3) {
            if (give == 4 && hostage(to) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != from)
                cancel = true;
            if (give == 5 && rel(v(0x48), from) == 1)
                cancel = true;
        }
        if (!cancel)
            continue;
        m.at<uint8_t>(E + 0x58) = 1;
        m.at<uint8_t>(E + 0x17) = 0;
        if (m.at<uint8_t>(0x99c581)) // g_Multiplayer_GameActiveFlag
            game.not_ported("Diplomacy_DailyUpdate: SyncMultiplayerState 0x41");
    }
}

} // namespace ig2
