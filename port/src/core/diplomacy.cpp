#include "core/notify.h"
#include "core/diplomacy.h"
#include "core/story.h"

#include "core/ai_daily.h"
#include "core/campaign.h"
#include "core/commands.h"
#include "core/designs.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/trade.h"
#include "core/research.h"
#include "core/planets.h"
#include "core/globals.h"
#include "core/memory.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <cstring>

namespace ig2 {

void diplomacy_add_special(Game& game, int id, int empire)
{
    auto& m = game.mem;
    const int known = m.at<int32_t>(0x83451c); // g_DiploSpecial_Count
    int index = 0;
    while (index < known && m.at<int32_t>(0x8a78c0 + static_cast<uint32_t>(index) * 0x48) != id)
        index++;
    if (index >= known) // LogError "Unknown special in diplomacy"
        return;
    int32_t& count = m.at<int32_t>(0x8a7700); // g_DiploSpecialActive_Count
    int k = 0;
    while (k < count && m.at<int32_t>(0x833ad8 + static_cast<uint32_t>(k) * 0xc) != 0)
        k++;
    if (k >= count)
        k = count++;
    const uint32_t r = 0x833ad8 + static_cast<uint32_t>(k) * 0xc; // g_DiploSpecialActive_Id, _Empire, _Index
    m.at<int32_t>(r) = id;
    m.at<int32_t>(r + 4) = empire;
    m.at<int32_t>(r + 8) = index;
}

void diplomacy_remove_special(Game& game, int id, int empire)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0x8a7700);
    for (int k = 0; k < count; k++) {
        const uint32_t r = 0x833ad8 + static_cast<uint32_t>(k) * 0xc;
        if (m.at<int32_t>(r) != id || m.at<int32_t>(r + 4) != empire)
            continue;
        m.at<int32_t>(r) = 0;
        while (count != 0 && m.at<int32_t>(0x833ad8 + static_cast<uint32_t>(count - 1) * 0xc) == 0)
            count--;
        return;
    }
    // LogError: not active
}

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

    // The message chain (misc.c / diplomac.c), in the order a message travels.
    struct Status {
        bool allied, war, spy, attitude_low, grudge;
        int level;
    };
    Status load_status(int a, int b);
    int relationship(int e1, int e2, int mode, int request, bool forced);
    void make_peace(int a, int b);
    int event_index(int id);
    void on_empire_met(int e, bool notify);
    void send_message(int from, int to, uint8_t flag, int category, int kind1, int value1, int kind2, int value2,
                      int param5, int variant);
    void deliver(const uint32_t (&msg)[13]);
    void apply_one_sided(int from, int to, int category, int kind);
    int update_matrix(int from, int to, int category, int kind, int value1);
    int value_item(int e, int kind, int value, bool giving, bool checked, int relation);
    bool judge_offer(int from, int to, int category, int kind1, int value1, int kind2, int value2);
    void show_reply(int replier, int to, bool counter, bool accepted, bool answers_counter, int category, int kind1,
                    int value1, int kind2, int value2, int param5, int variant);
    void process_reply(uint32_t (&w)[12]);

    void move(int a, int b);
};

// LoadDiplomacyStatus (0x47d910)(a, b): how a stands with b, kept in six globals.
// The strength level is 0, 1 above a relative strength of 4,199, 2 above 5,800.
Diplo::Status Diplo::load_status(int a, int b)
{
    const uint8_t r = rel(a, b);
    const int16_t strength = v(a, b, kRelativeStrength);
    Status s{};
    s.allied = r == 5;
    s.war = r == 1 || r == 2;
    s.level = strength < 0x1068 ? 0 : strength > 0x16a8 ? 2 : 1;
    s.spy = v(a, b, kSpyGrievance) > 600;
    s.attitude_low = v(a, b, kAttitude) < 3000;
    s.grudge = v(a, b, kGrudge) > 1000;
    m.at<uint8_t>(0x833ad0) = s.allied;      // g_Diplomacy_IsAllied
    m.at<uint8_t>(0x8a9790) = s.war;         // g_Diplomacy_IsAtWarOrHoldFire
    m.at<int32_t>(0x8ab588) = s.level;       // g_Diplomacy_OtherStrengthLevel
    m.at<uint8_t>(0x834464) = s.spy;         // g_Diplomacy_HasSpyGrievance
    m.at<uint8_t>(0x8a9d5c) = s.attitude_low; // g_Diplomacy_AttitudeLow
    m.at<uint8_t>(0x8a7704) = s.grudge;      // g_Diplomacy_HasGrudge
    return s;
}

// GetDiplomaticRelationship (0x47d9c0)(e1, e2, mode, request, forced): the tone of a
// message (the text variant). Mode 2, for e1's own message to e2, follows e1's
// strength level, war and alliance with e2. Otherwise e2's view of e1 decides: for
// talk (request 6) the strength level; for an accepted answer 2 (0 at level 2, 1
// allied); else up to four coin flips (stream 9, its state restored after) over
// attitude, strength, grudge, war and spy grievance.
int Diplo::relationship(int e1, int e2, int mode, int request, bool forced)
{
    if (mode == 2) {
        const Status s = load_status(e1, e2);
        if (request != 6 && request != 0) {
            if (s.level == 0)
                return s.war ? 4 : s.allied ? 0 : 1;
            if (s.level == 1)
                return s.war ? 5 : s.allied ? 0 : 2;
            return s.war ? 6 : s.allied ? 0 : 3;
        }
        if (s.level == 0)
            return s.allied ? 1 : 0;
        if (s.level == 2 && !s.allied)
            return 2;
        return 1;
    }
    const Status s = load_status(e2, e1);
    if (request == 6)
        return s.level == 0 ? 0 : s.level == 2 ? 2 : 1;
    if (forced)
        return s.allied ? 1 : s.level == 2 ? 0 : 2;
    // Stream 9's state (g_RandomTable_Stream9) is put back afterwards: the coin flips
    // leave the game's random numbers as they were. The original's jumps, labelled by
    // their addresses.
    const uint32_t saved = game.rng.state(9);
    const auto done = [&](int v) {
        game.rng.set_state(9, saved);
        return v;
    };
    int r = 2;
    if (s.attitude_low) {
        r = 4;
        if (draw(1, 2) == 2)
            goto at_5e;
        goto at_73;
    }
at_5e:
    if (s.level == 0) {
        r = 1;
        goto at_73;
    }
    if (r != 2)
        goto at_73;
at_90:
    if (!s.grudge)
        goto at_9d;
    r = 0;
at_a2:
    if (draw(1, 2) == 2)
        goto at_bf;
at_cf:
    if (r == 2)
        goto at_f1;
    goto last;
at_73:
    if (draw(1, 2) == 2)
        goto at_90;
at_9d:
    if (r != 2)
        goto at_a2;
at_bf:
    if (!s.war)
        goto at_cf;
    r = 5;
last:
    if (draw(1, 2) != 2)
        return done(r);
at_f1:
    return done(s.spy ? 3 : r);
}

// Diplomacy_MakePeace (0x521c80)(a, b): the pair is at peace (status 3); fleets of
// either attacking a planet or fleet of the other stop; every pair of either empire
// has at least 600 peace days left.
void Diplo::make_peace(int a, int b)
{
    m.at<uint8_t>(rec(a, b) + kRelation) = 3;
    m.at<uint8_t>(rec(b, a) + kRelation) = 3;
    const auto attacks = [&](int f, int owner, int kind, int victim) {
        uint8_t* F = game.fleet(f);
        if (F[0x15] != owner || field<int16_t>(F, 0x40) != 2 || field<int16_t>(F, 0x42) != kind)
            return false;
        const int t = static_cast<int32_t>(field<float>(F, 0x44));
        if (kind == 1)
            return m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(t) * g::kPlanetRecordSize + 0x20) == victim;
        return game.fleet(t)[0x15] == victim;
    };
    for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) { // g_FleetCount
        if (attacks(f, a, 1, b))
            fleet_stop(game, f);
        if (attacks(f, b, 1, a))
            fleet_stop(game, f);
        if (attacks(f, a, 2, b))
            fleet_stop(game, f);
        if (attacks(f, b, 2, a))
            fleet_stop(game, f);
    }
    for (int e : {a, b})
        for (uint32_t c = 0; c < 18; c++) {
            int32_t& days = m.at<int32_t>(0x990460 + static_cast<uint32_t>(e) * 0x4c + c * 4); // g_Diplomacy_PeaceDaysLeft
            if (days < 600)
                days = 600;
        }
}

// The player's diplomatic event slot for empire id (the last match), -1 for none.
int Diplo::event_index(int id)
{
    int k = -1;
    for (int i = 0; i < m.at<int32_t>(0x834504); i++) // g_NumDiplomaticEvents
        if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(i) * 0xc4) == id)
            k = i;
    return k;
}

void Diplo::on_empire_met(int e, bool notify)
{
    diplomacy_on_empire_met(game, e, notify);
}

// Diplomacy_SendMessage (0x4811a0)(from, to, flag, category, kind1, value1, kind2,
// value2, param5, variant): nothing between race-5 empires. The message is kept in
// g_Diplomacy_LastMessage (13 dwords, the last never set) and delivered; the player
// gets a notice (not ported).
void Diplo::send_message(int from, int to, uint8_t flag, int category, int kind1, int value1, int kind2, int value2,
                         int param5, int variant)
{
    const auto race = [&](int e) { return m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e)); };
    if (race(from) == 5 || race(to) == 5)
        return;
    constexpr uint32_t M = 0x8a6c98; // g_Diplomacy_LastMessage
    m.at<uint8_t>(M) = flag;
    m.at<int32_t>(M + 0x04) = m.at<int32_t>(0x993a14); // g_Game_Clock
    m.at<int32_t>(M + 0x08) = from;
    m.at<int32_t>(M + 0x0c) = to;
    m.at<int32_t>(M + 0x10) = category;
    m.at<int32_t>(M + 0x14) = kind1;
    m.at<int32_t>(M + 0x18) = value1;
    m.at<int32_t>(M + 0x1c) = kind2;
    m.at<int32_t>(M + 0x20) = value2;
    m.at<int32_t>(M + 0x24) = param5;
    m.at<uint8_t>(M + 0x28) = 0;
    m.at<int32_t>(M + 0x2c) = variant;
    uint32_t msg[13];
    std::memcpy(msg, m.ptr(M, sizeof msg), sizeof msg);
    deliver(msg);
    if (to == m.at<int32_t>(0x6d2c68))
        add_game_message(game, 0xa, race_name(game, from), true, false);
}

// Diplomacy_DeliverMessage (0x481bf0)(message): the player meets the sender; both
// know each other and the receiver's count of messages from the sender grows by
// 1,000; one-sided acts (war, breaking a treaty) happen at once and the receiver's
// view of the sender changes (UpdateDiplomacyMatrix). The player keeps the message
// when its event slot stores messages or the flag is set (a CRT rand() % 10,000 is
// written first and then overwritten by the copy). A computer receiver judges the
// offer and answers (ShowDiplomacyMessage).
void Diplo::deliver(const uint32_t (&msg)[13])
{
    const auto word = [&](int i) { return static_cast<int32_t>(msg[i]); };
    const int from = word(2), to = word(3), category = word(4), kind1 = word(5), value1 = word(6), kind2 = word(7),
              value2 = word(8);
    const int player = m.at<int32_t>(0x6d2c68);
    if (to == player && event_index(from) < 0)
        on_empire_met(from, true);
    m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(from * 19 + to)) = 1; // g_EmpireDiscoveryMatrix
    m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(to * 19 + from)) = 1;
    m.at<int16_t>(rec(to, from) + 0x08) = static_cast<int16_t>(m.at<int16_t>(rec(to, from) + 0x08) + 1000);
    load_status(from, to);
    apply_one_sided(from, to, category, kind1);
    int variant = update_matrix(from, to, category, kind1, value1);
    if (from != player && to == player) {
        const uint32_t E = static_cast<uint32_t>(0x8aa638 + event_index(from) * 0xc4);
        if (m.at<uint8_t>(E + 0x14) || (msg[0] & 0xff)) {
            m.at<int32_t>(E + 0x60) = game.crt.rand() % 10000; // g_DiplomaticEvents_Msg_Last
            m.at<uint8_t>(E + 0x17) = 1;                      // g_DiplomaticEventFlag
            std::memcpy(m.ptr(E + 0x30, sizeof msg), msg, sizeof msg);
        }
    }
    if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(to)) == 1) // a human receiver answers on screen
        return;
    const int forced = m.at<int32_t>(0x9a3024); // g_Debug_ForcedDipAnswer
    const bool answer = forced == 0 ? judge_offer(from, to, category, kind1, value1, kind2, value2) : forced - 1 != 0;
    m.at<uint8_t>(0x8ab59d) = answer; // g_DiplomaticAction_Flag
    if (variant < 0)
        variant = relationship(from, to, 3, category, answer);
    if ((m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198)) && category == 6) // the tutorial
        variant = 2;
    show_reply(to, from, false, answer, false, category, kind1, value1, word(7), word(8), word(9), variant);
}

// Diplomacy_ApplyOneSidedTreaty (0x490560): outside the tutorial, treaty messages
// that need no answer: war (kind 2); breaking the pact (4: the receiver's grudge
// +1,000, peace, no trade agreement) or the alliance (6: peace, the sender's grudge
// +2,000).
void Diplo::apply_one_sided(int from, int to, int category, int kind)
{
    if (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198) || category != 0) // g_TutorialEventActive, _WaitClickFlag
        return;
    const auto add = [&](uint32_t a, int d) { m.at<int16_t>(a) = static_cast<int16_t>(m.at<int16_t>(a) + d); };
    if (kind == 2)
        diplomacy_declare_war(game, from, to, true, 0);
    else if (kind == 4) {
        add(rec(to, from) + kGrudge, 1000);
        make_peace(to, from);
        m.at<uint8_t>(rec(to, from) + kRelation) = 3;
        m.at<uint8_t>(rec(from, to) + kRelation) = 3;
        m.at<uint8_t>(rec(to, from) + kTradeAgreement) = 0;
        m.at<uint8_t>(rec(from, to) + kTradeAgreement) = 0;
    } else if (kind == 6) {
        make_peace(to, from);
        add(rec(from, to) + kGrudge, 2000);
        m.at<uint8_t>(rec(from, to) + kRelation) = 3;
        m.at<uint8_t>(rec(to, from) + kRelation) = 3;
    }
}

// UpdateDiplomacyMatrix (0x490a50): how the receiver's view of the sender (R) changes.
// War and broken treaties cost trust and add grudge. Talk (category 6) is believed
// or not on a draw (stream 9) against a threshold of 20..80; it returns the answer's
// text variant, every other message -1.
int Diplo::update_matrix(int from, int to, int category, int kind, int value1)
{
    const uint32_t R = rec(to, from);
    const auto get = [&](uint32_t off) { return m.at<int16_t>(R + off); };
    const auto set = [&](uint32_t off, int x) { m.at<int16_t>(R + off) = static_cast<int16_t>(x); };
    const auto add = [&](uint32_t off, int d) { set(off, get(off) + d); };
    enum : uint32_t { kFear = 0x0e, kTalk = 0x12, kThreats = 0x14, kCompliments = 0x18, kPlots = 0x1a };
    if (category == 0) {
        if (kind == 2) {
            if (get(kGiftBalance) < 5000)
                add(kGrudge, 5000 - get(kGiftBalance));
            if (get(kTrust) > 5000)
                add(kGrudge, 1000);
            add(kGrudge, 2000);
            add(kTrust, -3000);
        } else if (kind == 4 || kind == 6) {
            add(kTrust, -3000);
            add(kGrudge, 3000);
        }
    }
    const auto strength = [&](int e) { return static_cast<double>(m.at<float>(0x99c588 + static_cast<uint32_t>(e) * 4)); };
    const bool weaker = strength(to) < strength(from) * 0.7;
    const bool much_stronger = strength(to) > strength(from) * 1.4;
    if (category != 6)
        return -1;
    const auto threshold = [](double x) {
        const int t = static_cast<int32_t>(x);
        return t < 20 ? 20 : t > 80 ? 80 : t;
    };
    const int rs = get(kRelativeStrength) - 5000;
    int result = -1;
    switch (kind) {
    case 0:
    case 2:
    case 9: { // friendly talk
        const int t = threshold((static_cast<double>(get(kTalk)) - static_cast<double>(rs) / 2.0 - 1000.0) * 60.0 / 2000.0 + 20.0);
        if (draw(1, 100) > t) {
            add(kTalk, 1000);
            if (get(kTalk) <= 2000)
                add(kTrust, 1000);
            add(kFear, -1000);
            result = weaker ? 2 : 1;
        } else {
            result = 0;
            add(kTrust, -(get(kTalk) / 2));
            add(kTalk, -500);
        }
        if (get(kThreats) > 0)
            add(kGrudge, 500);
        return result;
    }
    case 1:
    case 3:
    case 4: { // threats, spy complaints, insults
        add(kThreats, 1000);
        if (get(kFear) < 5000)
            set(kFear, 5000);
        result = much_stronger ? (weaker ? 2 : 0) : (weaker ? 2 : 1);
        if (kind == 3) {
            int16_t& spy = m.at<int16_t>(rec(from, to) + kSpyGrievance);
            const int16_t old = spy;
            if (old < 100)
                result--;
            if (old > 1500)
                result++;
            result = result < 0 ? 0 : result > 2 ? 2 : result;
            spy = static_cast<int16_t>(old - 500);
            if (spy < 0)
                spy = 0;
        }
        const float mult = kind == 4 ? 1.5f : 1.0f;
        bool cowed = false;
        if (result == 1 || result == 2) {
            const int t = threshold((static_cast<double>(get(kThreats)) - static_cast<double>(rs) / 1.5 - 1000.0) * 60.0 / 2000.0 + 20.0);
            if (draw(1, 100) <= t)
                cowed = true;
        }
        if (cowed) {
            add(kThreats, -1000);
            set(kFear, 5000);
            result = 3;
            add(kTrust, -1000);
        } else if (result == 0)
            set(kTrust, static_cast<int32_t>(static_cast<double>(static_cast<float>(get(kTrust))) - static_cast<double>(mult) * 1500.0));
        else if (result == 1) {
            add(kTrust, -500);
            add(kFear, 300);
        } else if (result == 2)
            set(kFear, static_cast<int32_t>(static_cast<double>(mult) * 1000.0 + static_cast<double>(static_cast<float>(get(kFear)))));
        if (get(kGiftBalance) < 0x1324)
            add(kGrudge, 2000);
        if (get(kTalk) > 0)
            add(kGrudge, 500);
        if ((kind == 1 || kind == 4) && get(kGiftBalance) > 5000)
            set(kGiftBalance, 5000);
        return result;
    }
    case 6: { // a plot of value1 against the receiver
        const uint32_t T = rec(to, value1);
        int d = (m.at<int16_t>(T + kAttitude) - get(kAttitude)) / 3;
        d = d < -2000 ? -2000 : d > 2000 ? 2000 : d;
        const int t = threshold(static_cast<double>(get(kPlots) + d) * 40.0 / 2000.0 + 50.0);
        if (draw(1, 100) > t) {
            add(kPlots, 1000);
            m.at<int16_t>(T + kTrust) = static_cast<int16_t>(m.at<int16_t>(T + kTrust) - 2000);
            return 2;
        }
        add(kTrust, -2000 - get(kPlots) / 2);
        m.at<int16_t>(T + kTrust) = static_cast<int16_t>(m.at<int16_t>(T + kTrust) + static_cast<int16_t>(get(kPlots) + 500));
        const uint32_t B = rec(value1, to);
        m.at<int16_t>(B + kTrust) = static_cast<int16_t>(m.at<int16_t>(B + kTrust) + 500);
        return 0;
    }
    case 8: // compliments
        add(kCompliments, 1000);
        if (get(kCompliments) < 500)
            add(kTrust, 500);
        add(kFear, -500);
        return -1;
    default:
        return -1;
    }
}

// DiplomacyAI_ValueItem (0x490660)(e, kind, value, giving, checked, relation): what an
// item of a deal is worth to e. Money (0): its amount; 0 when `checked`, not `giving`
// and e has less. An empire (1): 8,000, 0 for e itself. A planet (2): +0x44 x 24
// (at most 100,000); when e gives it, 10,000,000 with 3 planets or fewer, else
// doubled with 4, doubled again with 5, then x 1.2; when e receives it, x 0.6, then
// x (1 + (production % - 100 + growth - 100) / 100 / 3), growth from the table row
// of the owner's race (+0x21), or of e's empire number for a free planet. A planet
// that cannot change hands is worth 10,000,000 to give and 0 to receive; a received
// one is worth 0 with target morale below 300, without a building of type 1, without
// one of 2 or 3, or without one of 4 or 5, and 0 when `checked` in a war (relation
// 1). A technology (3): the item's +0x58 + e*4 x race factor x +0x34, over (+0x38 x
// another race factor + 1); x 1.3 when e has it at status 1, 0 when researched.
// A treaty (4): 50,000 cease fire, 25,000 peace, 0 for 3, 1,000 for 4 and 5. War on
// another empire (5): 30,000 when at war or hold fire with it, 10,000 at peace, 0
// with a pact or alliance.
int Diplo::value_item(int e, int kind, int value, bool giving, bool checked, int relation)
{
    const uint32_t ue = static_cast<uint32_t>(e);
    switch (kind) {
    case 0:
        if (m.at<double>(0x99c010 + ue * 8) < static_cast<double>(value) && checked && !giving) // g_Empire_Money
            return 0;
        return value;
    case 1:
        return value == e ? 0 : 8000;
    case 2: {
        const uint32_t P = 0x96f520 + static_cast<uint32_t>(value) * 0x188;
        int v = std::min(m.at<int32_t>(P + 0x44) * 24, 100000);
        const int planets = m.at<int32_t>(0x99c5d4 + ue * 4); // g_EmpirePlanetCount
        if (planets <= 3 && giving)
            v = 10000000;
        if (planets <= 4 && giving)
            v *= 2;
        if (planets <= 5 && giving)
            v *= 2;
        v = static_cast<int32_t>(static_cast<double>(v) * (giving ? 1.2 : 0.6));
        const int race = m.at<uint8_t>(P + 0x20) ? m.at<uint8_t>(P + 0x21) : e;
        const float f1 = static_cast<float>(static_cast<double>(planet_get_production_percent(game, value) - 100) / 100.0);
        const int growth = m.at<int32_t>(0x6d3c50 + static_cast<uint32_t>(m.at<uint8_t>(P + 0x22) + race * 9) * 4) - 100;
        const float f2 = static_cast<float>(static_cast<double>(growth) / 100.0 + f1);
        v = static_cast<int32_t>((static_cast<double>(f2) / 3.0 + 1.0) * static_cast<float>(v));
        const bool can_change = m.at<uint8_t>(P + 0x20) < 9 && m.at<uint8_t>(P + 0x187) == 0; // Planet_CanChangeOwner
        if (!can_change && giving)
            v = 10000000;
        if (!can_change) {
            if (giving)
                return v;
            v = 0;
        } else if (giving) {
            return v;
        }
        if (m.at<int32_t>(0x99621c + static_cast<uint32_t>(value) * 4) < 300) // g_Planet_TargetMorale
            v = 0;
        if (count_units_of_type_on_planet(game, value, 1, false) == 0)
            v = 0;
        if (count_units_of_type_on_planet(game, value, 3, false) + count_units_of_type_on_planet(game, value, 2, false) == 0)
            v = 0;
        if (count_units_of_type_on_planet(game, value, 5, false) + count_units_of_type_on_planet(game, value, 4, false) == 0)
            v = 0;
        if (checked && relation == 1)
            return 0;
        return v;
    }
    case 3: {
        const uint32_t I = 0x982d38 + static_cast<uint32_t>(value) * 0x114; // the research item
        const uint32_t race = m.at<uint8_t>(0x96e438 + ue) * 4;              // g_Empire_Race
        const double num = static_cast<double>(static_cast<float>(m.at<int32_t>(I + 0x58 + ue * 4))) *
                           m.at<float>(0x6bd060 + race) * static_cast<float>(m.at<int32_t>(I + 0x34));
        const double den = static_cast<double>(static_cast<float>(m.at<int32_t>(I + 0x38))) * m.at<float>(0x6bd09c + race) + 1.0;
        int v = static_cast<int32_t>(num / den);
        const uint8_t status = m.at<uint8_t>(I + 0x45 + ue);
        if (status == 1)
            v = static_cast<int32_t>(static_cast<double>(v) * 1.3); // 0x67e708
        return status == 5 ? 0 : v;
    }
    case 4:
        switch (value) {
        case 1:
            return 50000;
        case 2:
            return 25000;
        case 3:
            return 0;
        case 4:
        case 5:
            return 1000;
        default:
            return value;
        }
    case 5: {
        const uint8_t r = rel(e, value);
        int v = (r == 1 || r == 2) ? 30000 : value;
        if (r == 3)
            v = 10000;
        return (r == 4 || r == 5) ? 0 : v;
    }
    default:
        return value;
    }
}

// DiplomacyAI_JudgeOffer (0x4914e0)(-, -, from, to, category, kind1, value1, kind2,
// value2): whether the computer receiver `to` accepts. The tutorial accepts
// everything, so do one-sided acts (0: 2, 4, 6) and talk (6: 0-4, 6, 8, 9).
// - Treaties (0): cease fire and peace by CanProposeCeaseFire / CanMakePeace from the
//   receiver's side; pact and alliance alike need peace (status 3: an alliance offer,
//   made only with a pact, is always refused), trust above 4,899, spy grievance below
//   1,000, attitude + bias above 6,000 and the sender not the receiver's war target;
//   war together needs no war and the same target; trade a pact or more, no trade
//   yet, treaty affinity above 5,360 or gift balance above 5,100, and attitude + bias
//   + (gifts - 5000) / 2 above 7,000. Race 7 senders get a bias of 1,000, network
//   games 1,000 more.
// - An exchange (1: the sender gives kind1/value1 for kind2/value2): accepted when
//   the receiver's mood (5,000; 10,000 with trust above 5,500; -10,000 below 4,500;
//   -30,000 at war, -20,000 hold fire, +10,000 pact, +20,000 alliance (+40,000 for a
//   technology); -10,000 with gifts below 4,500) + bias + the value of what it gets
//   is above the value of what it gives (DiplomacyAI_ValueItem). Money for money:
//   accepted when the sender gives more, else refused (-1,000,000). An empire that is
//   the receiver itself, a technology it has not researched, and the war/peace items
//   (5, 6) have their own checks and values.
// - A request (2: give kind1/value1): needs gifts of 4,500 and not difficulty 4; a
//   goodwill sum from gifts, trust, the treaty, fear and grudge must reach the
//   item's value (money, technology, treaty) and the gift balance pays for it, fear
//   -2,000; an empire (kind 1) is given with a pact or when the receiver is not at
//   peace or better with it.
// - A gift (3) is taken (a planet that can change hands, a technology not yet
//   researched); a tenth of its value moves into the gift balances.
// - Category 4 (a story offer) tells the story and is refused.
bool Diplo::judge_offer(int from, int to, int category, int kind1, int value1, int kind2, int value2)
{
    if (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198))
        return true;
    const auto status = [&](int item, int e) { return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(e)); };
    if (category == 0 && (kind1 == 2 || kind1 == 4 || kind1 == 6))
        return true;
    if (category == 6) {
        if (kind1 <= 4 || kind1 == 6 || kind1 == 8 || kind1 == 9)
            return true;
    } else if (category == 4) {
        m.at<uint8_t>(0x8ab59d) = 1; // g_DiplomaticAction_Flag
        story_on_diplomacy_answer(game, m.at<int32_t>(0x8a78c0 + static_cast<uint32_t>(kind1) * 0x48), to); // g_DiploSpecial_Id
    } else if (category == 2) {
        if (kind1 == 3 && status(value1, to) != 5)
            return false;
    } else if (category == 1 && kind2 == 3 && status(value2, to) != 5) {
        return false;
    }
    int bias = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(from)) == 7 ? 1000 : 0;
    int got = 0, given = 0; // [esp+0x14], [esp+0x10]
    if (category == 2) {
        got = value_item(from, kind1, value1, true, false, rel(to, from));
    } else if (category == 1 || category == 3) {
        got = value_item(from, kind1, value1, false, category == 1, rel(to, from));
        if (category == 1) {
            given = value_item(to, kind2, value2, true, true, rel(to, from));
            if (kind1 == 1 && kind2 != 1)
                return false;
        }
    }
    const uint32_t R = rec(to, from), S = rec(from, to);
    const auto get = [&](uint32_t off) { return static_cast<int>(m.at<int16_t>(R + off)); };
    constexpr uint32_t kFear = 0x0e;
    const int wars = count_wars(to);
    const auto planets = [&](int e) { return m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(e) * 4); }; // g_EmpirePlanetCount
    if (category == 0) {
        switch (kind1) {
        case 0:
            return can_settle(to, from, bias, false);
        case 1:
            return can_settle(to, from, bias, true);
        case 3:
        case 5:
            if (net())
                bias += 1000;
            return rel(to, from) == 3 && get(kTrust) >= 0x1324 && get(kSpyGrievance) < 1000 &&
                   get(kAttitude) + bias > 6000 && ai_pick_war_target(game, to) != from;
        case 7:
            return wars == 0 && ai_pick_war_target(game, to) == value1;
        case 8:
            if (net())
                bias += 1000;
            if (rel(to, from) < 4 || m.at<uint8_t>(R + kTradeAgreement) != 0 || get(kTrust) < 0x1324 ||
                get(kSpyGrievance) > 999)
                return false;
            if (get(kTreatyHistory) < 0x14f1 && get(kGiftBalance) < 0x13ed)
                return false;
            return get(kAttitude) + bias + (get(kGiftBalance) - 5000) / 2 > 7000 && ai_pick_war_target(game, to) != from;
        default:
            return false;
        }
    }
    int16_t& gifts_to = m.at<int16_t>(R + kGiftBalance);
    int16_t& gifts_from = m.at<int16_t>(S + kGiftBalance);
    if (category == 3) {
        if (kind1 == 2) {
            const uint32_t P = 0x96f520 + static_cast<uint32_t>(value1) * 0x188;
            if (!(m.at<uint8_t>(P + 0x20) < 9 && m.at<uint8_t>(P + 0x187) == 0)) // Planet_CanChangeOwner
                return false;
        } else if (kind1 == 3 && status(value1, to) == 5) {
            return false;
        }
        const int16_t tenth = static_cast<int16_t>(got / 10);
        gifts_to = static_cast<int16_t>(gifts_to + tenth);
        gifts_from = static_cast<int16_t>(gifts_from - tenth);
        return true;
    }
    if (category == 2) {
        const int gb = gifts_to;
        const uint8_t r = rel(to, from);
        int x = (gb - 5000) * 5;
        if (get(kTrust) > 5000)
            x += 5000;
        if (r >= 4)
            x += 5000;
        if (r >= 5) {
            x += 10000;
            if (kind1 == 3)
                x += 20000;
        }
        if (planets(to) <= 5 && kind1 == 0)
            x /= 2;
        x += (std::max(get(kFear), 5000) - get(kGrudge) + bias - 5000) * 10;
        if (r < 3)
            x = 0;
        if (gb < 0x1194)
            x = 0;
        if (gb <= 0x157c && r < 4 && get(kTrust) <= 5000 && get(kFear) < 6000)
            x = 0;
        if (m.at<int32_t>(0x712668) == 4 || gb < 0x1194) // g_Difficulty
            return false;
        switch (kind1) {
        case 0:
        case 3:
        case 4: {
            if (x < got)
                return false;
            const int tenth = got / 10;
            gifts_to = static_cast<int16_t>(gb - tenth - 500);
            gifts_from = static_cast<int16_t>(gifts_from + tenth + 500);
            m.at<int16_t>(R + kFear) = static_cast<int16_t>(m.at<int16_t>(R + kFear) - 2000);
            return true;
        }
        case 1:
            if (to == value1)
                return false;
            return r >= 4 || rel(to, value1) <= 2;
        default:
            return false;
        }
    }
    if (category != 1)
        return false;
    // an exchange
    int x = get(kTrust) > 0x157c ? 10000 : 5000;
    if (get(kTrust) < 0x1194)
        x -= 10000;
    const uint8_t r = rel(to, from);
    if (r == 1)
        x -= 30000;
    if (r == 2)
        x -= 20000;
    if (r == 4)
        x += 10000;
    if (r == 5) {
        x += 20000;
        if (kind1 == 3)
            x += 20000;
    }
    if (gifts_to < 0x1194)
        x -= 10000;
    if (kind1 == 0 && kind2 == 0) {
        if (got > given)
            return true;
        x -= 1000000;
    }
    if (kind1 == 1) {
        if (to == value1)
            return false;
    } else if (kind1 == 5) {
        // the sender declares war on value1: refused when the sender is at war with it
        // already, the receiver holds a grudge, or the receiver's attitude to value1
        // is not exactly 1 (asm 0x491d04 compares the attitude, +0x22, with 1)
        if (rel(from, value1) == 1 || get(kGrudge) > 1000 || v(to, value1, kAttitude) != 1)
            return false;
        got = (v(to, value1, kRelativeStrength) - 4000) * 10000;
        if (wars > 1)
            got += wars * 20000 - 20000;
        if (planets(from) > 10)
            got *= 2;
    } else if (kind1 == 6) {
        // the sender makes peace with the receiver
        if (!can_settle(from, to, 0, true) || get(kRelativeStrength) < 6000 || r != 1 || get(kGrudge) > 1000)
            return false;
        got = (get(kRelativeStrength) - 5000) * 10000;
        if (wars > 1)
            got += wars * 20000 - 20000;
        if (planets(from) > 10)
            given *= 2; // the other side's value is doubled (asm 0x491c71)
    }
    if (kind2 == 1) {
        if (to == value2)
            return false;
    } else if (kind2 == 5) {
        ai_pick_war_target(game, to); // result not used
        if (get(kGrudge) > 1000 || wars > 0)
            return false;
        const int strength = v(to, value2, kRelativeStrength);
        const uint8_t r2 = rel(to, value2);
        if (strength > 0x157c || r2 >= 4 || r2 == 1)
            return false;
        given = (strength + 2) * 10000;
        if (planets(from) > 5)
            given *= 2;
    } else if (kind2 == 6) {
        can_settle(from, to, 0, true); // result not used
        if (r != 1 || get(kGrudge) > 1000)
            return false;
        given = (7000 - get(kRelativeStrength)) * 20000;
        if (planets(from) > 5)
            given *= 2;
        if (kind1 == 2)
            given *= planets(from);
    }
    return x + bias + got > given;
}

// ShowDiplomacyMessage (0x481450)(replier, to, counter, accepted, answers counter,
// category, kind1, value1, kind2, value2, param5, variant): the answer is kept in
// g_Diplomacy_LastReply (12 dwords; +0x13 and +0x28 are never set) and processed.
void Diplo::show_reply(int replier, int to, bool counter, bool accepted, bool answers_counter, int category, int kind1,
                       int value1, int kind2, int value2, int param5, int variant)
{
    constexpr uint32_t L = 0x8a94e8; // g_Diplomacy_LastReply
    m.at<int32_t>(L) = replier;
    m.at<int32_t>(L + 0x04) = to;
    m.at<int32_t>(L + 0x08) = category;
    m.at<int32_t>(L + 0x0c) = m.at<int32_t>(0x993a14);
    m.at<uint8_t>(L + 0x10) = counter;
    m.at<uint8_t>(L + 0x11) = answers_counter;
    m.at<uint8_t>(L + 0x12) = accepted;
    m.at<int32_t>(L + 0x14) = kind1;
    m.at<int32_t>(L + 0x18) = value1;
    m.at<int32_t>(L + 0x1c) = kind2;
    m.at<int32_t>(L + 0x20) = value2;
    m.at<int32_t>(L + 0x24) = param5;
    m.at<int32_t>(L + 0x2c) = variant;
    uint32_t w[12];
    std::memcpy(w, m.ptr(L, sizeof w), sizeof w);
    process_reply(w);
}

// Diplomacy_ProcessReceivedMessage (0x481e60)(the 12-dword answer): a CRT rand() %
// 10,000 replaces dword 10 of the copy. A counter-offer for a human is stored (for
// the player only); for a computer a CRT coin flip answers it, and a counter-offered
// exchange is answered back. An answer to the player is stored. Accepted treaties
// then take effect (cease fire: peace, then hold fire; war together; peace; pact;
// alliance; trade) and the story hears of it. In the tutorial, empire 6's answers
// signal its events.
void Diplo::process_reply(uint32_t (&w)[12])
{
    const auto word = [&](int i) { return static_cast<int32_t>(w[i]); };
    w[10] = static_cast<uint32_t>(game.crt.rand() % 10000);
    const int replier = word(0), to = word(1), category = word(2), kind1 = word(5), value1 = word(6), kind2 = word(7),
              value2 = word(8);
    const int player = m.at<int32_t>(0x6d2c68);
    const auto event = [&](int k) { return static_cast<uint32_t>(0x8aa638 + k * 0xc4); };
    if (w[4] & 0xff) { // a counter-offer
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(to)) == 1) {
            if (to != player)
                return;
            m.at<uint8_t>(0x8a76f5) = 0; // g_Diplomacy_TextLookupFlag_Unused
            m.at<uint8_t>(event(event_index(replier)) + 0x2c) = 1; // CounterOfferArrived
            m.at<uint8_t>(event(event_index(replier)) + 0x0c) = 0; // Sent_NeverRead
            std::memcpy(m.ptr(event(event_index(replier)) + 0x94, sizeof w), w, sizeof w); // CounterOffer
            return;
        }
        const int forced = m.at<int32_t>(0x9a3024);
        bool answer = forced == 0 ? (game.crt.rand() & 1) != 0 : forced - 1 != 0;
        m.at<uint8_t>(0x8ab59d) = answer;
        if (category != 1)
            return;
        if (kind1 == 3 && m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(value1) * 0x114 + static_cast<uint32_t>(to)) != 5) {
            answer = false;
            m.at<uint8_t>(0x8ab59d) = 0;
        }
        const int variant = relationship(player, to, 3, 1, answer); // the player, not the replier
        show_reply(to, replier, false, m.at<uint8_t>(0x8ab59d) != 0, true, 1, kind1, value1, kind2, value2, word(9), variant);
        return;
    }
    if (to == player) {
        m.at<uint8_t>(0x8a76f5) = 0;
        const uint32_t E = event(event_index(replier));
        m.at<uint8_t>(E + 0x18) = 1; // ReplyArrived
        m.at<uint8_t>(E + 0x16) = 0; // AwaitingReply
        m.at<uint8_t>(E + 0x0c) = 0; // Sent_NeverRead
        std::memcpy(m.ptr(E + 0x64, sizeof w), w, sizeof w); // Details
    }
    if (replier == 6) {
        if (category == 1 && kind1 == 3 && value1 == 0x12 && kind2 == 3 && value2 == 0xf)
            tutorial_signal_event(game, 0x2a);
        else if (category == 6 && kind1 == 2)
            tutorial_signal_event(game, 0xd);
    }
    if (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198) || !((w[4] >> 16) & 0xff))
        return;
    // What a giver hands the taker in an exchange (1: both ways), a request (2: the
    // replier gives) or a gift (3: the sender gives). Money: the replier's account
    // changes first. A promise of peace with value always makes the replier make
    // peace, whoever gave it (a bug for the sender's side of an exchange and for
    // gifts); a promise of war makes the giver declare it.
    const auto give = [&](int giver, int taker, int kind, int value) {
        switch (kind) {
        case 0: // money
            if (replier == giver) {
                add_empire_money(game, giver, 0, static_cast<double>(-value));
                add_empire_money(game, taker, 0, static_cast<double>(value));
            } else {
                add_empire_money(game, taker, 0, static_cast<double>(value));
                add_empire_money(game, giver, 0, static_cast<double>(-value));
            }
            break;
        case 2: // a planet
            planet_change_owner(game, value, taker);
            break;
        case 3: // a technology; item +0x7b + giver * 9 + taker: who learnt it from whom
            complete_research(game, taker, value);
            m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(value) * 0x114 + static_cast<uint32_t>(giver * 9 + taker)) = 1;
            research_update_unlocks(game);
            break;
        case 6: // peace with value
            make_peace(value, replier);
            break;
        case 5: // war on value
            diplomacy_declare_war(game, giver, value, true, 0);
            break;
        case 4: // the taker's families held hostage are freed
            m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(taker) * 4) = 0; // g_Empire_HostageKind
            m.at<int32_t>(0x9961f8 + static_cast<uint32_t>(taker) * 4) = 0; // g_Empire_HostageHolder
            break;
        case 1: // the planets of empire value the giver knows and the taker does not
            for (int p = 1; p < m.at<int32_t>(0x6d2cf4); p++) // g_MaxPlanets_Global
                if (g::Planet_Owner(m, p) == value && g::Planet_Knowledge(m, p, giver) > 0 &&
                    g::Planet_Knowledge(m, p, taker) == 0)
                    g::Planet_Knowledge(m, p, taker) = 1;
            break;
        default:
            break;
        }
    };
    if (category == 1) {
        give(to, replier, kind1, value1);
        give(replier, to, kind2, value2);
    } else if (category == 2) {
        give(replier, to, kind1, value1);
    } else if (category == 3) {
        give(to, replier, kind1, value1);
    }
    const auto both = [&](uint32_t off, uint8_t x) {
        m.at<uint8_t>(rec(to, replier) + off) = x;
        m.at<uint8_t>(rec(replier, to) + off) = x;
    };
    switch (category == 0 ? kind1 : -1) {
    case 0: // cease fire: peace, then hold fire
        make_peace(to, replier);
        both(kRelation, 2);
        break;
    case 7: // war together on value1
        diplomacy_declare_war(game, to, value1, true, replier);
        diplomacy_declare_war(game, replier, value1, true, to);
        break;
    case 1:
        make_peace(to, replier);
        break;
    case 3:
        make_peace(to, replier);
        both(kRelation, 4);
        break;
    case 5:
        make_peace(to, replier);
        both(kRelation, 5);
        break;
    case 8:
        both(kTradeAgreement, 1);
        break;
    default:
        break;
    }
    story_trigger_special(game, 0xc, category, to, replier, kind1, value1, kind2, value2);
}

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
                    diplomacy_declare_war(game, a, b, true, 0);
                else
                    send_message(a, b, 1, 0, 2, -1, -1, -1, -1, relationship(a, b, 2, 0, false));
                category = -1;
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
        send_message(a, b, 0, category, kind, third, -1, -1, -1, relationship(a, b, 2, category, false));
    }
}

} // namespace

void diplomacy_on_empire_met(Game& game, int e, bool notify)
{
    auto& m = game.mem;
    if (e <= 0 || m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e)) == 5) // g_Empire_Race
        return;
    int32_t& n = m.at<int32_t>(0x834504); // g_NumDiplomaticEvents
    for (int k = 0; k < n; k++)
        if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(k) * 0xc4) == e)
            return;
    if (m.at<int32_t>(0x6d2c68) == e) // g_Player_EmpireID
        return;
    if (e < 9) {
        const uint32_t E = 0x8aa638 + static_cast<uint32_t>(n) * 0xc4;
        m.at<int32_t>(E) = 0;
        m.at<int32_t>(E + 0x08) = 0;
        m.at<uint8_t>(E + 0x0c) = 0;
        m.at<int32_t>(E + 0x10) = 0;
        m.at<uint8_t>(E + 0x14) = 1; // StoreMessages
        m.at<uint8_t>(E + 0x16) = 0;
        m.at<uint8_t>(E + 0x17) = 0;
        m.at<uint8_t>(E + 0x18) = 0;
        m.at<uint8_t>(E + 0x15) = 0;
        m.at<uint8_t>(E + 0x19) = 0;
        m.at<int32_t>(E + 0x1c) = -1;
        m.at<int32_t>(E + 0x20) = -1;
        m.at<int32_t>(E + 0x24) = -1;
        m.at<uint32_t>(E + 4) = m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)); // the controller type
        m.at<int32_t>(E) = e;
        n++;
        if (notify)
            add_game_message(game, 0x1a, race_name(game, e), true, false);
    }
}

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
        add_game_message2(game, 6, race_name(game, a), race_name(game, b), true, false);
    const auto has_event = [&](int e) {
        for (int k = 0; k < m.at<int32_t>(0x834504); k++)
            if (m.at<int32_t>(0x8aa638 + static_cast<uint32_t>(k) * 0xc4) == e)
                return true;
        return false;
    };
    if (a == player && !has_event(b))
        diplomacy_on_empire_met(game, b, true);
    if (b == player && !has_event(a))
        diplomacy_on_empire_met(game, a, true);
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

// GetDiplomaticRelationship (0x47d9c0), for the diplomacy screen
int diplomacy_relationship(Game& game, int e1, int e2, int mode, int request, bool forced)
{
    Diplo d(game);
    return d.relationship(e1, e2, mode, request, forced);
}

// Diplomacy_ProcessCommands (0x4829b0): every 0x3d, then every 0x3e, 0x3f, 0x40 and
// 0x41 (each type drained before the next). The event record of an empire is the
// last one with its id; with none the index is -1 and the write lands 0xc4 bytes
// before the first record, as in the original.
// Diplomacy_SendWarDeclaration (0x482940)(a, b): with the diplomacy screens on
// (g_Feature_DiplomacyEnabled, or a network game) and neither empire of race 5, a
// declaration of war goes as a message (category 0, kind 2, in the tone of
// GetDiplomaticRelationship mode 2); otherwise the war starts at once.
void diplomacy_send_war_declaration(Game& game, int a, int b)
{
    auto& m = game.mem;
    const auto race = [&](int e) { return m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e)); }; // g_Empire_Race
    if (race(a) != 5 && race(b) != 5 && (m.at<uint8_t>(0x9965b3) || m.at<uint8_t>(0x99c582))) {
        Diplo d(game);
        d.send_message(a, b, 1, 0, 2, -1, -1, -1, -1, d.relationship(a, b, 2, 0, false));
        return;
    }
    diplomacy_declare_war(game, a, b, true, 0);
}

void diplomacy_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    Diplo d(game);
    const int player = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
    const auto event = [&](int e) { return static_cast<uint32_t>(0x8aa638 + d.event_index(e) * 0xc4); };
    // 0x3d (allow, target): the argument is copied over g_Diplomacy_CallsCmd_Allow
    // (0x834920) and what follows (g_Diplomacy_CallsCmd_Target 0x834924); another
    // empire telling the player it takes or refuses calls
    while (Command* c = cmds.take(0x3d)) {
        if (!c->args.empty())
            std::memcpy(m.ptr(0x834920, static_cast<uint32_t>(c->args[0].size())), c->args[0].data(), c->args[0].size());
        if (c->empire == player || m.at<int32_t>(0x834924) != player)
            continue;
        if (m.at<uint8_t>(0x834920)) {
            m.at<uint8_t>(event(c->empire) + 0x15) = 0; // g_DiplomaticEvents_CallsBlocked
            continue;
        }
        m.at<uint8_t>(event(c->empire) + 0x15) = 1;
        // the player's diplomacy screen on that empire drops its open menu
        if (d.event_index(c->empire) == m.at<int32_t>(0x6c81c8) && m.at<int32_t>(0x8825b4) != 0) { // g_CurrentDiplomaticEventIndex, g_DiploMenu44_SelectedItem
            m.at<int32_t>(0x6c81d8) = -1; // g_DiploMenu_ActiveSub
            m.at<int32_t>(0x6c81dc) = -1; // g_DiploOffer_SavedActiveSub
            m.at<int32_t>(0x833ad4) = -1; // g_DiploConv_ActionSubmenu
            m.at<int32_t>(0x8a94e0) = -1; // g_DiploConv_Action
        }
    }
    // 0x3e (the 13-dword message): delivered (Diplomacy_DeliverMessage); a message to
    // the player also goes on its message list (AddGameMessage 0xa, the sender's race)
    while (Command* c = cmds.take(0x3e)) {
        uint32_t msg[13] = {};
        if (!c->args.empty())
            std::memcpy(msg, c->args[0].data(), std::min(sizeof msg, c->args[0].size()));
        d.deliver(msg);
        if (static_cast<int32_t>(msg[3]) == player)
            add_game_message(game, 0xa, race_name(game, c->empire), true, false);
    }
    // 0x3f (the 12-dword answer): Diplomacy_ProcessReceivedMessage
    while (Command* c = cmds.take(0x3f)) {
        uint32_t w[12] = {};
        if (!c->args.empty())
            std::memcpy(w, c->args[0].data(), std::min(sizeof w, c->args[0].size()));
        d.process_reply(w);
    }
    // 0x40 (target): another empire's message to the player was taken back: its flag goes
    while (Command* c = cmds.take(0x40))
        if (c->empire != player && c->arg<int32_t>(0) == player)
            m.at<uint8_t>(event(c->empire) + 0x17) = 0; // g_DiplomaticEventFlag
    // 0x41 (target): to the player: the sender's event bytes +0x16 and +0xc are cleared
    while (Command* c = cmds.take(0x41))
        if (c->arg<int32_t>(0) == player) {
            m.at<uint8_t>(event(c->empire) + 0x16) = 0;
            m.at<uint8_t>(event(c->empire) + 0xc) = 0;
        }
}

void diplomacy_make_peace(Game& game, int a, int b) { Diplo(game).make_peace(a, b); }

void diplomacy_set_nonaggression_pact(Game& game, int a, int b)
{
    Diplo(game).make_peace(a, b);
    auto& m = game.mem;
    m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(a) * 0x2d2 + static_cast<uint32_t>(b) * 0x26) = 4; // g_DiplomacyMatrix_RelationType
    m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(b) * 0x2d2 + static_cast<uint32_t>(a) * 0x26) = 4;
}

} // namespace ig2
