#include "core/notify.h"
#include "core/espionage.h"

#include "core/commands.h"
#include "core/planets.h"
#include "core/story.h"

#include "core/ai_daily.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/grwar.h"
#include "core/research.h"
#include "core/spies.h"
#include "core/trade.h"

#include <cstring>
#include <stdexcept>

namespace ig2 {

namespace {

// Image addresses.
constexpr uint32_t kSpyRecords = 0x993f30;   // g_Spy_Records: 0x4c bytes [slot + empire*13]
constexpr uint32_t kSlotCount = 0x99036c;    // g_Empire_SpySlotCount: int [e]
constexpr uint32_t kMission = 0x6d3184;      // g_SpyMission table: 0x20 bytes per mission
constexpr uint32_t kRace = 0x96e438;         // g_Empire_Race: byte [e]
constexpr uint32_t kActive = 0x99c620;       // g_EmpireActiveFlags: byte [e]
constexpr uint32_t kController = 0x992d34;   // g_EmpireControllerType_Array: byte [e] (1 human)
constexpr uint32_t kDiscovery = 0x96e78c;    // g_EmpireDiscoveryMatrix: byte [e*19 + other]
constexpr uint32_t kGrievance = 0x9fc150;    // g_DiplomacyMatrix_SpyGrievance: short [(spy's + target*19) * 19]
constexpr uint32_t kOutcomeState = 0x6d34e0; // the spy state by encounter result: int [result], read as a short
constexpr uint32_t kRankThreshold = 0x6d3970; // g_SpyRankExperienceThresholds: int [rank]
constexpr uint32_t kRaceSkill = 0x6d39c0;    // g_SpyRace_SkillPointsPerRank: int [spy race]
constexpr uint32_t kTrainingExp = 0x70a190;  // g_SpyTraining_Experience: int [training kind]
constexpr uint32_t kItems = 0x982d38;        // research item i at kItems + i*0x114 (items 1..192)
constexpr uint32_t kPlanets = 0x96f520;      // planet p's record at kPlanets + p*0x188
constexpr uint32_t kHostageKind = 0x9965c0, kHostageHolder = 0x9961f8; // int [target empire]
constexpr uint32_t kReports = 0x96e8f8;      // g_SpyReport_*: 0x30 bytes [n], n = 1..g_SpyReport_Count
constexpr uint32_t kReportCount = 0x992cc4;
constexpr uint32_t kSelectedSpy = 0x99bf98;  // g_SpyUI_SelectedSpy

int32_t ftol(double x) { return static_cast<int32_t>(static_cast<int64_t>(x)); }

struct Spies {
    Game& game;
    Memory& m;
    explicit Spies(Game& g) : game(g), m(g.mem) {}

    int player() { return m.at<int32_t>(0x6d2c68); }
    bool network() { return m.at<uint8_t>(0x99c582) != 0; }
    bool tutorial() { return m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198); } // g_TutorialEventActive, g_TutorialWaitClickFlag
    int forced() { return m.at<int32_t>(0x9a3028); }                               // g_Debug_ForcedSpyResult
    int max_planets() { return m.at<int32_t>(0x6d2cf4); }
    uint8_t race(int e) { return m.at<uint8_t>(kRace + static_cast<uint32_t>(e)); }
    bool active(int e) { return m.at<uint8_t>(kActive + static_cast<uint32_t>(e)) != 0; }
    uint8_t controller(int e) { return m.at<uint8_t>(kController + static_cast<uint32_t>(e)); }
    int32_t& slots(int e) { return m.at<int32_t>(kSlotCount + static_cast<uint32_t>(e) * 4); }
    int16_t& grievance(int spy_empire, int target)
    {
        return m.at<int16_t>(kGrievance + static_cast<uint32_t>((spy_empire + target * 19) * 0x26));
    }

    uint32_t rec(int e, int s) { return kSpyRecords + static_cast<uint32_t>(s + e * 13) * 0x4c; }
    template <class T> T& S(int e, int s, int off) { return m.at<T>(rec(e, s) + static_cast<uint32_t>(off)); }
    int16_t& state(int e, int s) { return S<int16_t>(e, s, 0x10); }
    int16_t& candidate(int e, int s) { return S<int16_t>(e, s, 0x16); }
    uint8_t& double_agent_for(int e, int s) { return S<uint8_t>(e, s, 0x18); }
    uint16_t& mission(int e, int s) { return S<uint16_t>(e, s, 0x1a); }
    uint8_t& target(int e, int s) { return S<uint8_t>(e, s, 0x1c); }
    int16_t& param1(int e, int s) { return S<int16_t>(e, s, 0x1e); }
    int16_t& param2(int e, int s) { return S<int16_t>(e, s, 0x20); }
    int32_t& total_time(int e, int s) { return S<int32_t>(e, s, 0x24); }
    int32_t& time_left(int e, int s) { return S<int32_t>(e, s, 0x28); }
    int32_t& encounter_time(int e, int s) { return S<int32_t>(e, s, 0x2c); }
    uint8_t infiltrate(int e, int s) { return S<uint8_t>(e, s, 0x31); }
    uint8_t counter_int(int e, int s) { return S<uint8_t>(e, s, 0x32); }
    uint8_t combat(int e, int s) { return S<uint8_t>(e, s, 0x33); }
    uint8_t loyalty(int e, int s) { return S<uint8_t>(e, s, 0x34); }
    int32_t& experience(int e, int s) { return S<int32_t>(e, s, 0x3c); }
    uint8_t& rank(int e, int s) { return S<uint8_t>(e, s, 0x40); }
    uint8_t& known_by(int e, int s, int other) { return S<uint8_t>(e, s, 0x41 + other); }

    template <class T> T mis(int mission, int off) { return m.at<T>(kMission + static_cast<uint32_t>(mission * 0x20 + off)); }

    uint32_t planet(int p) { return kPlanets + static_cast<uint32_t>(p) * 0x188; }
    uint8_t owner(int p) { return m.at<uint8_t>(planet(p) + 0x20); }
    int16_t& knowledge(int p, int e) { return m.at<int16_t>(planet(p) + 0xd8 + static_cast<uint32_t>(e) * 2); }
    // Planet_CanRevolt (0x4b3200) and Planet_CanChangeOwner (0x4b3220).
    bool can_revolt(int p) { return owner(p) <= 8 && m.at<uint8_t>(planet(p) + 0x186) == 0; }
    bool can_change_owner(int p) { return owner(p) <= 8 && m.at<uint8_t>(planet(p) + 0x187) == 0; }
    uint8_t item_status(int item, int e) { return m.at<uint8_t>(kItems + static_cast<uint32_t>(item) * 0x114 + 0x45 + static_cast<uint32_t>(e)); }
    // Whether `e` has seen `owner`'s item (0x982df8 + item*0x114 + e*9 + owner).
    uint8_t& item_known(int item, int e, int owner)
    {
        return m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(item * 0x114 + e * 9 + owner));
    }

    void log(int what, int spy, int code, int success, int st, int mis, int temp, int t, int t2, int p1, int p2, int p3 = 0,
             int p4 = 0, int p5 = 0)
    {
        espionage_add_log_message(game, what, spy, code, success, st, mis, temp, t, t2, p1, p2, p3, p4, p5);
    }
    void message(const char* what) { game.not_ported(what); }

    void service_spy(int e, int s);
    uint8_t story_decides(int what, int e, int s, int mi, int tgt, int p1, int p2);
    void encounter(int e, int s);
    void mission_end(int e, int s);
    void handle_captured_spy(int target, int fate, int own, int slot);
    int move_to_empire(int to, int from, int slot);
    void keep_selected_spy(int empire);
};

// Spy_MoveToEmpire (0x596b90)(to, from, slot): the spy record moves to `to`'s first
// free slot (or a new one, up to 12; else -1); the old slot is freed and the new
// one gets state 1. Returns the new slot.
int Spies::move_to_empire(int to, int from, int slot)
{
    int i = 1;
    const int n = slots(to);
    while (i <= n && state(to, i) >= 1)
        i++;
    if (n < i) {
        if (n > 11)
            return -1;
        i = n + 1;
        slots(to) = i;
    }
    std::memmove(m.ptr(rec(to, i), 0x4c), m.ptr(rec(from, slot), 0x4c), 0x4c);
    state(from, slot) = 0;
    state(to, i) = 1;
    return i;
}

// The end of Espionage_HandleCapturedSpy: in the spy screen, the selection moves
// off a freed slot (up first, then down).
void Spies::keep_selected_spy(int empire)
{
    int32_t& sel = m.at<int32_t>(kSelectedSpy);
    if (sel < slots(empire)) {
        do {
            if (state(empire, sel) != 0)
                break;
            sel++;
        } while (sel < slots(empire));
    }
    if (sel < 1)
        return;
    do {
        if (state(empire, sel) != 0)
            return;
        sel--;
    } while (sel > 0);
}

// Espionage_HandleCapturedSpy (0x59d810)(captor, fate, spy's empire, slot): what a
// computer captor does with a caught spy. 1 and 5: let go (state 1); 2: turned to the
// captor (Spy_MoveToEmpire; killed when the captor has no free slot); 3: sent back
// as a double agent for the captor; 4 and 6: killed.
void Spies::handle_captured_spy(int captor, int fate, int own, int slot)
{
    const bool mine = own == player();
    switch (fate) {
    case 1:
    case 5:
        state(own, slot) = 1;
        if (mine) {
            log(fate == 1 ? 0xf : 0x12, slot, 0, 0, 0, 0, captor, 0, 0, 0, 0);
            add_game_message(game, 0x65, "", false, false);
        }
        return;
    case 2:
        if (move_to_empire(captor, own, slot) >= 0) {
            if (mine) {
                log(0x10, slot, 0, 0, 0, 0, captor, 0, 0, 0, 0);
                add_game_message(game, 0x71, "", false, false);
            }
            return;
        }
        break;
    case 3:
        state(own, slot) = 1;
        double_agent_for(own, slot) = static_cast<uint8_t>(captor);
        if (mine) {
            log(0x12, slot, 0, 0, 0, 0, captor, 0, 0, 0, 0);
            add_game_message(game, 0x65, "", false, false);
        }
        return;
    case 4:
    case 6:
        break;
    default:
        return;
    }
    state(own, slot) = 0;
    if (mine) {
        log(0x11, slot, 0, 0, 0, 0, captor, 0, 0, 0, 0);
        add_game_message(game, 0x6a, "", false, false);
    }
    if (m.at<int32_t>(0x99c008) == 7 && captor == player()) // g_CurrentViewMode: the spy screen
        keep_selected_spy(player());
}

// StoryScript_story_01 (0x5ddbe6) / _02 (0x5ddcc8): a story's own mission (14..25, its story
// id from g_SpyMission_StoryIds) at its encounter (1: caught?) or its end (2: success?). The
// story answers in g_StoryActiveDialogueAnswerID; no answer is 0.
uint8_t Spies::story_decides(int what, int e, int s, int mi, int tgt, int p1, int p2)
{
    if (mi < 14 || mi > 25)
        throw std::logic_error("StoryScript_story_0" + std::to_string(what) + ": not a story's mission (GameAssert)");
    m.at<int32_t>(0xba24c4) = m.at<int32_t>(0x711e80 + static_cast<uint32_t>(mi) * 4); // g_StorySpy_MissionStoryId
    m.at<int32_t>(0xba4270) = tgt; // g_StorySpy_OtherEmpire_Unused
    m.at<int32_t>(0xba1388) = p1;  // g_StorySpy_MissionParam1_Unused
    m.at<int32_t>(0xb8360c) = p2;  // g_StorySpy_MissionParam2_Unused
    m.at<int32_t>(0xba24a0) = e;   // g_StorySpy_Empire
    m.at<int32_t>(0xb835f4) = s;   // g_StorySpy_Slot
    m.at<uint8_t>(0xba24b7) = 1;   // g_StoryTrig_SpyEvent
    m.at<int32_t>(0xb85920) = what; // g_StoryDesignCategory
    int32_t& answer = m.at<int32_t>(0xba4224); // g_StoryActiveDialogueAnswerID
    answer = -1;
    update_story_state(game, true);
    if (answer < 0)
        answer = 0;
    return static_cast<uint8_t>(answer);
}

// The encounter with the target's counter-intelligence (state 3, in the mission's
// last 50 ticks before the time left).
void Spies::encounter(int e, int s)
{
    const int tgt = target(e, s);
    const int mi = mission(e, s);
    uint8_t flags[13] = {};
    int count = 0;
    for (int o = 1; o <= slots(tgt); o++)
        if (state(tgt, o) == 3 && mission(tgt, o) == 13) {
            count++;
            flags[o] = 1;
        }
    if (mis<uint8_t>(mi, 0x19)) { // g_SpyMission_IsStory
        if (story_decides(1, e, s, mi, tgt, param1(e, s), param2(e, s))) {
            state(e, s) = static_cast<int16_t>(m.at<int32_t>(0x6d34e4)); // g_Spy_OutcomeState_Killed
            if (e == player())
                log(1, s, 1, 0, state(e, s), mission(e, s), target(e, s), param1(e, s), param2(e, s), 0, 0);
        }
        return; // (the encounter time stays)
    }
    if (!mis<uint8_t>(mi, 0x18)) // g_SpyMission_HasEnemyTarget
        return;

    const int dbl = double_agent_for(e, s);
    int known = 0;
    for (int k = 1; k <= 8; k++)
        if (active(k) && known_by(e, s, k))
            known++;
    int chosen = 0, sum = 0;
    for (int rep = count; rep >= 1; rep--) {
        game.pick.reset();
        int picked = 0;
        for (int o = 1; o <= slots(tgt); o++)
            if (flags[o] && game.pick.pick(game.rng, 4, 1))
                picked = o;
        if (picked > 0) {
            chosen = picked;
            flags[picked] = 0;
            sum += counter_int(tgt, picked) * 10;
        }
    }
    int a = game.rng.draw(4, 0, infiltrate(e, s) * 140);
    const int b = game.rng.draw(4, 0, sum / (count + 1) * 10);
    if (known_by(e, s, tgt))
        a /= 3;
    if (race(e) == 3)
        a = ftol(a * m.at<double>(0x67e308)); // 1.5
    if (m.at<int32_t>(0x712668) == 1 && !network() && controller(e) == 1) // g_Difficulty
        a = ftol(a * m.at<double>(0x67e308));
    if (b <= a)
        chosen = 0;
    if (tutorial())
        chosen = 0;
    bool evaded = chosen == 0 && dbl != tgt;
    if (!network() && forced() == 2)
        evaded = false;

    if (!evaded) {
        const int x = game.rng.draw(4, 0, combat(tgt, chosen) * 10);
        const int y = game.rng.draw(4, 0, combat(e, s) * 10);
        const int res = y * 100 / (y + x + 1);
        int result;
        bool handle = false;
        int fate = 0;
        if (dbl == tgt) {
            result = 4;
        } else if (res < 45 || (!network() && forced() == 2)) {
            result = 2; // captured
            uint8_t& met = m.at<uint8_t>(kDiscovery + static_cast<uint32_t>(tgt * 19 + e));
            if (!met) {
                if (tgt == player()) {
                    story_trigger_special(game, 0xb, tgt, e);
                    diplomacy_on_empire_met(game, e, true);
                }
                met = 1;
            }
            if (controller(tgt) != 1) {
                fate = game.rng.draw(4, 2, 4);
                if (fate == 2 || fate == 3) {
                    // The original reads the loyalty and the double agent byte of the
                    // target empire's spy in the caught spy's slot number.
                    const int l = game.rng.draw(4, 1, loyalty(tgt, s) + 3);
                    if (l > 3 || double_agent_for(tgt, s) != 0)
                        fate = game.rng.draw(4, 1, 2) != 1 ? 6 : 5;
                }
                handle = true;
            } else if (tgt == player()) {
                log(3, chosen, 0, 0, 0, 0, e, s, 0, 0, 0);
            }
            grievance(e, tgt) += 2000;
        } else if (res < 52) {
            if (known < 3) {
                result = 3; // escaped: the mission starts over
                const int t = game.rng.draw(4, 50, 100) * 50;
                total_time(e, s) = t;
                time_left(e, s) = t;
                grievance(e, tgt) += 500;
            } else {
                result = 1; // killed
                if (tgt == player())
                    log(4, chosen, 0, 0, 0, 0, e, s, 0, 0, 0);
                grievance(e, tgt) += 2000;
            }
        } else {
            result = 4;
            grievance(e, tgt) += 500;
        }

        state(e, s) = m.at<int16_t>(kOutcomeState + static_cast<uint32_t>(result) * 4);
        if (e == player())
            log(1, s, result, 0, state(e, s), mission(e, s), target(e, s), param1(e, s), param2(e, s), 0, 0);
        if (tgt == player() && dbl == tgt)
            log(7, 0, result, 0, state(e, s), mission(e, s), target(e, s), param1(e, s), param2(e, s), 0, 0);
        if (result == 2 || result == 3)
            known_by(e, s, tgt) = 1;
        mission(e, s) = 0;
        if (handle)
            handle_captured_spy(tgt, fate, e, s);
    }
    encounter_time(e, s) = -1000;
}

// A mission's end (state 3, no time left): the success roll, the effect, the
// experience and the report.
void Spies::mission_end(int e, int s)
{
    int p2 = param2(e, s), p1 = param1(e, s);
    const int tgt = target(e, s);
    const int mi = mission(e, s);
    int A = 0, B = 0, C = 0, D = 0, code = 0;
    if (mis<uint8_t>(mi, 0x19)) {
        const uint8_t done = story_decides(2, e, s, mi, tgt, p1, p2);
        const int most = done ? mis<int32_t>(mi, 8) : 400; // g_SpyMission_Experience
        experience(e, s) += game.rng.draw(4, done ? most / 2 : 200, most);
        state(e, s) = static_cast<int16_t>(m.at<int32_t>(0x6d34f0)); // g_Spy_OutcomeState_Ready
        if (e == player())
            log(1, s, 4, done, state(e, s), mi, tgt, p1, p2, A, B);
        grievance(e, tgt) += 500;
        return; // (the spy's mission number stays)
    }

    const int dbl = double_agent_for(e, s);
    float f = race(e) == 3 ? 2.0f : 1.0f;
    if (m.at<int32_t>(0x712668) == 1 && !network() && controller(e) == 1)
        f = f + f;
    const uint8_t inf = infiltrate(e, s);
    const uint8_t lo = mis<uint8_t>(mi, 0x15), full = mis<uint8_t>(mi, 0x16), mx = mis<uint8_t>(mi, 0x17);
    int chance;
    if (inf < lo) {
        chance = 0;
    } else if (inf >= full) {
        chance = ftol(static_cast<double>(static_cast<float>(mx)) * f);
    } else {
        const float a = static_cast<float>(inf - lo + 1), b = static_cast<float>(full - lo + 1);
        float q = static_cast<float>(static_cast<double>(a) / b);
        if (q > m.at<float>(0x67e2fc)) // 1.0
            q = 1.0f;
        chance = ftol(static_cast<double>(static_cast<float>(mx)) * q * f);
    }
    if (chance > mx + 10)
        chance = mx + 10;
    if (chance > 90 && mi > 1)
        chance = 90;
    else if (chance > 100)
        chance = 100;

    bool ok = game.rng.draw(4, 1, 100) <= chance;
    if (!network() && m.at<uint8_t>(0x99c68c) && e == player()) // g_CheatMode
        ok = true;
    if (tutorial())
        ok = true;
    const bool enemy = mis<uint8_t>(mi, 0x18) != 0;
    if (enemy && !active(tgt))
        ok = false;
    if (mis<int32_t>(mi, 0) == 1 && p1 > 0 && owner(p1) != tgt) // g_SpyMission_TargetKind 1: a planet
        ok = false;
    if (!network() && forced() == 1)
        ok = true;
    if (race(tgt) == 5)
        ok = false;

    auto fail = [&](int c) {
        ok = false;
        code = c;
    };
    if (enemy && !active(tgt)) {
        fail(997);
    } else if (ok) {
        switch (mi) {
        case 2: // the target's statistics
            for (int p = 1; p <= max_planets(); p++)
                if (owner(p) == tgt) {
                    A++;
                    B += m.at<int32_t>(planet(p) + 0x28);
                }
            for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
                const uint8_t* u = game.fleet_unit(i);
                int16_t fl, design;
                std::memcpy(&fl, u, 2);
                std::memcpy(&design, u + 2, 2);
                if (design != 0x7fff && game.fleet(fl)[0x15] == tgt)
                    C++;
            }
            for (int item = 1; item <= 0xc0; item++)
                if (item_status(item, tgt) == 5)
                    D++;
            break;
        case 3: // planets of the target
            if (p1 == 0) {
                int n = 0;
                for (int p = 1; p <= max_planets(); p++)
                    if (owner(p) == tgt && knowledge(p, e) == 0) {
                        if (game.rng.draw(4, 0, n) == 0)
                            A = p;
                        if (game.rng.draw(4, 0, n) == 0)
                            B = p;
                        n++;
                    }
                if (A == B || game.rng.draw(4, 0, 2) != 0)
                    B = 0;
                if (A > 0)
                    knowledge(A, e) = 1;
                if (B > 0)
                    knowledge(B, e) = 1;
                if (A != 0 || B != 0)
                    break;
                for (int p = 1; p <= max_planets(); p++)
                    if (owner(p) == tgt && knowledge(p, e) > 0)
                        p1 = p;
                if (p1 == 0) {
                    fail(999);
                    break;
                }
            }
            A = p1;
            break;
        case 4: { // the target's buildings and units: up to 3 not seen yet
            int n = 0;
            for (int item = 1; item <= 0xc0; item++) {
                if (item_status(item, tgt) != 5)
                    continue;
                if ((A == 0 || game.rng.draw(4, 0, n) == 0) && item_known(item, e, tgt) == 0)
                    A = item;
                else if ((B == 0 || game.rng.draw(4, 0, n) == 0) && item_known(item, e, tgt) == 0)
                    B = item;
                else if ((C == 0 || game.rng.draw(4, 0, n) == 0) && item_known(item, e, tgt) == 0)
                    C = item;
                n++;
            }
            if (B == C)
                C = 0;
            if (A == C)
                C = 0;
            if (A == B)
                B = 0;
            for (int item : {A, B, C})
                if (item > 0)
                    item_known(item, e, tgt) = 1;
            if (A == 0 && B == 0 && C == 0)
                fail(999);
            break;
        }
        case 5: { // money
            const int r = game.rng.draw(4, 0, ftol(get_empire_money(game, tgt, 0)));
            int x = r / 100 * 100;
            A = x;
            if (x <= 0 && controller(tgt) == 1) {
                ok = false;
                break;
            }
            add_empire_money(game, tgt, 0, static_cast<double>(-x)); // AddEmpireMoney_Logged
            if (controller(tgt) != 1)
                x += game.rng.draw(4, 2000, 10000);
            A = x;
            add_empire_money(game, e, 0, static_cast<double>(x));
            if (e == player())
                add_game_message(game, 0x87, "", true, false);
            break;
        }
        case 6: { // sabotage a building (param1 the planet, param2 the kind)
            int slot = 0;
            int pl = find_building_by_owner_type_and_planet(game, 4, tgt, p1, p2, slot);
            if (pl <= 0)
                pl = find_building_by_owner_type_and_planet(game, 4, tgt, p1, 0, slot);
            if (pl <= 0)
                pl = find_building_by_owner_type_and_planet(game, 4, tgt, 0, p2, slot);
            if (pl <= 0)
                pl = find_building_by_owner_type_and_planet(game, 4, tgt, 0, 0, slot);
            A = pl;
            B = slot;
            if (pl <= 0) {
                fail(999);
                break;
            }
            C = game.buildings.at(static_cast<std::size_t>(pl)).at(static_cast<std::size_t>(slot)).type();
            remove_building_from_planet(game, pl, slot);
            if (tgt == player())
                add_game_message2(game, 0x88, item_name(game, m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(C) * 0x24)), planet_name(game, pl), true, false); // g_BuildingTypeData
            break;
        }
        case 7: { // sabotage a unit (param1 the item kind, 0 any)
            game.pick.reset();
            const int units = m.at<int32_t>(0x990004);
            auto scan = [&](bool by_kind) {
                for (int i = 1; i <= units; i++) {
                    const uint8_t* u = game.fleet_unit(i);
                    int16_t fl, design;
                    std::memcpy(&fl, u, 2);
                    std::memcpy(&design, u + 2, 2);
                    if (design == 0x7fff || game.fleet(fl)[0x15] != tgt)
                        continue;
                    const uint8_t* d = game.design(tgt, design);
                    int32_t story, kind;
                    std::memcpy(&story, d + 0x80, 4);
                    std::memcpy(&kind, d + 0x48, 4);
                    if (story != 0 || (by_kind && p1 != 0 && p1 != kind))
                        continue;
                    if (game.pick.pick(game.rng, 4, 1))
                        A = i;
                }
            };
            scan(true);
            if (A == 0)
                scan(false); // the weighted pick is not reset
            if (A <= 0) {
                fail(999);
                break;
            }
            int16_t design;
            std::memcpy(&design, game.fleet_unit(A) + 2, 2);
            std::memcpy(&B, game.design(tgt, design) + 0x48, 4);
            fleet_remove_unit(game, A);
            if (tgt == player())
                add_game_message(game, 0x89, item_name(game, B), true, false);
            break;
        }
        case 8: // steal a technology (param1 the item, 0 any)
            if (p1 == 0) {
                game.pick.reset();
                for (int item = 1; item <= 0xc0; item++)
                    if (item_status(item, e) < 5 && item_status(item, tgt) == 5 && game.pick.pick(game.rng, 4, 1))
                        p1 = item;
            }
            if (p1 <= 0 || item_status(p1, tgt) != 5) {
                fail(999);
                break;
            }
            if (p1 == 0x12)
                tutorial_signal_event(game, 9);
            else if (p1 == 6)
                tutorial_signal_event(game, 10);
            complete_research(game, e, p1);
            if (dbl > 0)
                complete_research(game, dbl, p1);
            break;
        case 9: // a revolt (param1 the planet, 0 any)
            game.pick.reset();
            for (int p = 1; p <= max_planets(); p++)
                if ((p1 == 0 || p1 == p) && owner(p) == tgt && ((can_revolt(p) && can_change_owner(p)) || network()) &&
                    game.pick.pick(game.rng, 4, 1))
                    A = p;
            if (A <= 0) {
                fail(999);
                break;
            }
            planet_resolve_revolt(game, A, e, true);
            if (tgt == player())
                add_game_message(game, 0x8b, planet_name(game, A), true, false);
            break;
        case 10: { // kill a spy
            game.pick.reset();
            int k = 0;
            for (int o = 1; o <= slots(tgt); o++)
                if ((state(tgt, o) == 1 || state(tgt, o) == 2) && candidate(tgt, o) == 0 && game.pick.pick(game.rng, 4, 1))
                    k = o;
            if (k <= 0) {
                fail(999);
                break;
            }
            const int a = game.rng.draw(4, 0, combat(tgt, k) * 4);
            const int b = game.rng.draw(4, 0, combat(e, s) * 4);
            if (b <= a) {
                fail(998);
                break;
            }
            state(tgt, k) = 0;
            A = rank(tgt, k);
            if (tgt == player()) {
                log(6, k, 0, 0, 0, 0, e, s, 0, 0, 0);
                add_game_message(game, 0x8c, "", true, false);
            }
            break;
        }
        case 11: { // kidnap
            int32_t& kind = m.at<int32_t>(kHostageKind + static_cast<uint32_t>(tgt) * 4);
            if (kind != 0 || (!network() && tgt == 5)) {
                fail(999);
                break;
            }
            const int r = game.rng.draw(4, 1, 5);
            A = r;
            m.at<int32_t>(kHostageHolder + static_cast<uint32_t>(tgt) * 4) = e;
            kind = r;
            if (tgt == player())
                add_game_message(game, 0x8d, game.text.get(0x11, 3, r + 9), true, false); // g_SpyKidnapVictimNames
            break;
        }
        case 12: { // revolts
            int k = 1;
            if (game.rng.draw(4, 2, 4) >= k) {
                do {
                    int pl = 0;
                    game.pick.reset();
                    for (int p = 1; p <= max_planets(); p++)
                        if (owner(p) == tgt && ((can_revolt(p) && can_change_owner(p)) || network()) &&
                            game.pick.pick(game.rng, 4, 100000 / (m.at<int32_t>(planet(p) + 0x30) + 100)))
                            pl = p;
                    if (pl > 0)
                        planet_resolve_revolt(game, pl, e, true);
                    k++;
                } while (k <= game.rng.draw(4, 2, 4)); // a new bound each round
            }
            if (tgt == player())
                add_game_message(game, 0x8e, "", true, false);
            break;
        }
        default:
            break;
        }
    }

    int ex = mis<int32_t>(mi, 8); // g_SpyMission_Experience
    if (mission(e, s) == 1)
        ex = m.at<int32_t>(kTrainingExp + static_cast<uint32_t>(param1(e, s)) * 4);
    experience(e, s) += ok ? game.rng.draw(4, ex / 2, ex) : game.rng.draw(4, 200, 400);
    state(e, s) = static_cast<int16_t>(m.at<int32_t>(0x6d34f0)); // g_Spy_OutcomeState_Ready
    if (e == player())
        log(1, s, 4, ok, state(e, s), mi, tgt, p1, p2, A, B, C, D, code);
    if (dbl == player())
        log(7, 0, 4, ok, state(e, s), mi, tgt, p1, p2, A, B, C, D, code);
    mission(e, s) = 0;
    grievance(e, tgt) += 500;
}

void Spies::service_spy(int e, int s)
{
    // Rank-ups.
    while (rank(e, s) < 20 && experience(e, s) >= m.at<int32_t>(kRankThreshold + rank(e, s) * 4u)) {
        rank(e, s)++;
        S<int32_t>(e, s, 0x38) += m.at<int32_t>(kRaceSkill + S<uint8_t>(e, s, 0x12) * 4u); // skill points
        if (e == player())
            log(0xc, s, 0, 0, 0, 0, 0, rank(e, s), 0, 0, 0);
    }
    // Counter-intelligence experience on day 1: min(exp * 0.03 + 1, GetRandom(50, 100))
    // with the macro's second draw.
    if (state(e, s) == 3 && mission(e, s) == 13 && m.at<int32_t>(0x993f08) == 1) {
        const double c = m.at<double>(0x67e688), one = m.at<double>(0x67e438); // 0.03, 1.0
        const double d = experience(e, s) * c + one;
        const int r = game.rng.draw(4, 50, 100);
        const double v = d < r ? experience(e, s) * c + one : static_cast<double>(game.rng.draw(4, 50, 100));
        experience(e, s) = ftol(experience(e, s) + v);
    }
    // A double agent can be found by its own empire's counter-intelligence.
    if ((state(e, s) == 1 || (state(e, s) == 3 && mission(e, s) == 13)) && double_agent_for(e, s) > 0) {
        for (int o = 1; o <= slots(e); o++) {
            if (o == s || state(e, o) != 3 || mission(e, o) != 13)
                continue;
            int v = infiltrate(e, s) - counter_int(e, o) + 10;
            v = v <= 0 ? 0 : v >= 20 ? 20 : v;
            if (game.rng.draw(4, 0, v * 5000) < 50) {
                state(e, s) = 0;
                if (e == player())
                    log(0x13, s, 1, 0, 0, 0, double_agent_for(e, s), 0, 0, 0, 0);
            }
        }
    }
    if (state(e, s) != 2 && state(e, s) != 3)
        return;
    if (state(e, s) == 3 && time_left(e, s) - 50 < encounter_time(e, s) && encounter_time(e, s) < time_left(e, s))
        encounter(e, s);
    if (!mis<uint8_t>(mission(e, s), 0x1a)) // g_SpyMission_NoCountdown
        time_left(e, s) -= 50;
    if (time_left(e, s) > 0)
        return;
    if (state(e, s) == 2) {
        state(e, s) = 1;
        if (e == player())
            add_game_message(game, 0x82, "", false, false);
    }
    if (time_left(e, s) <= 0 && state(e, s) == 3)
        mission_end(e, s);
}

} // namespace

void espionage_add_log_message(Game& game, int what, int spy, int code, int success, int state, int mission,
                               int target_empire, int target, int target2, int p1, int p2, int p3, int p4, int p5)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba4280) = code; // g_StorySpy_*
    m.at<uint8_t>(0xba4284) = static_cast<uint8_t>(success);
    m.at<int32_t>(0xba4288) = state;
    m.at<int32_t>(0xba428c) = mission;
    m.at<int32_t>(0xba4290) = target_empire;
    m.at<int32_t>(0xba4294) = target;
    m.at<int32_t>(0xba4298) = target2;
    m.at<int32_t>(0xba429c) = p1;
    m.at<int32_t>(0xba42a0) = p2;
    m.at<int32_t>(0xba4278) = what;
    m.at<int32_t>(0xba427c) = spy;
    m.at<int32_t>(0xba42a4) = p3;
    m.at<int32_t>(0xba42a8) = p4;
    m.at<int32_t>(0xba42ac) = p5;
    // Story_OnSpyEvent (0x5dda93).
    if (!m.at<uint8_t>(0x99c582)) {
        m.at<uint8_t>(0xba24b7) = 1;  // g_StoryTrig_SpyEvent
        m.at<int32_t>(0xb85920) = 3; // g_StoryDesignCategory
        update_story_state(game, true);
    }
    int32_t& count = m.at<int32_t>(kReportCount);
    if (count >= 50) {
        count--;
        std::memmove(m.ptr(kReports + 0x30, 0x30u * 50), m.ptr(kReports + 0x60, 0x30u * 49), static_cast<std::size_t>(count) * 0x30);
    }
    count++;
    const uint32_t r = kReports + static_cast<uint32_t>(count) * 0x30;
    m.at<uint8_t>(r) = static_cast<uint8_t>(what);
    m.at<int32_t>(r + 4) = spy;
    m.at<uint8_t>(r + 8) = static_cast<uint8_t>(code);
    m.at<uint8_t>(r + 9) = static_cast<uint8_t>(success);
    m.at<uint8_t>(r + 10) = static_cast<uint8_t>(state);
    m.at<int32_t>(r + 0xc) = mission;
    m.at<int32_t>(r + 0x10) = target_empire;
    m.at<int32_t>(r + 0x14) = target;
    m.at<int32_t>(r + 0x18) = target2;
    m.at<int32_t>(r + 0x1c) = p1;
    m.at<int32_t>(r + 0x20) = p2;
    m.at<int32_t>(r + 0x24) = p3;
    m.at<int32_t>(r + 0x28) = p4;
    m.at<int32_t>(r + 0x2c) = p5;
    if (what <= 6 && code != 2) {
        if (code == 4 && success == 0)
            add_game_message(game, 100, "", false, false);
        else
            add_game_message(game, what + 100, "", false, false);
    }
}

void remove_building_from_planet(Game& game, int planet, int slot)
{
    auto& m = game.mem;
    BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
    const uint32_t fx = 0x788954 + static_cast<uint32_t>(planet) * 0x8ec; // the planet's colony battle data
    if (b.type() == 0x2b)
        m.at<int32_t>(fx + 0x334) = -1; // g_PlanetSelfDestructTimer
    if (colony_screen_of(game, planet)) { // the colony view of this planet
        // ColonyView_RemoveBuilding: when the building has its screen object
        // (g_pPlanetObjectDataArray, cleared here), a blast (BuildingBlast_Construct)
        // whose dirt marker the simulation ticks. A building already removed has none:
        // shots still on their way to it destroy it again (its damage stays over its
        // hit points) without a blast (freegame, tick 107,807: a laser fired by the
        // ray's shooter in the same weapon loop)
        if (b.raw[0] != 0) {
            colony_add_wreck_marker(game, planet);
            // BuildingBlast_Construct (0x437030)'s blast, unless the screen is changing
            // (g_UI_AnimInProgress, g_ViewSwitchPending): CreateVisualEffect and 24
            // DrawParticle on this planet's battle, 73 rand() calls, and 2 more in each
            // DrawParticle while the battle's +0x334 is not 0
            if (!m.at<uint8_t>(0x96e40c) && !m.at<uint8_t>(0x990a61))
                game.crt.skip(73 + (m.at<int32_t>(fx + 0x334) != 0 ? 48 : 0));
            if (!game.building_removed)
                game.not_ported("ColonyView_RemoveBuilding: the blast, the footprint and the construction blocks");
        }
        if (game.building_removed) // the screen's part (the placement, the object, the footprint, ...)
            game.building_removed(slot, b.raw[0], ftol(b.get<float>(0xc)), ftol(b.get<float>(0x10)));
        m.at<int32_t>(0x992ccc) = 0; // g_SelectedUnit_Index
    }
    grwar_remove_building_turrets(game, planet, slot);
    b.raw[0] = 0;
    g::Planet_BuildingCount(m, planet)--;
    grwar_forget_group_as_target(game, planet, -slot);
}

void espionage_service(Game& game)
{
    Spies sp(game);
    auto& m = game.mem;
    m.at<uint8_t>(0x6d32e0) = 0; // g_GameInitFlag
    for (int e = 1; e <= 8; e++) {
        if (sp.race(e) == 5 || !sp.active(e))
            continue;
        for (int s = 1; s <= sp.slots(e); s++)
            if (sp.state(e, s) > 0)
                sp.service_spy(e, s);
    }

    // A new spy candidate.
    const int majors = m.at<int32_t>(0x6d2cf8); // g_MajorEmpireCount
    const int r = game.rng.draw(4, 0, 12500 / majors);
    if ((r < 50 || (!sp.network() && sp.forced() == 3)) && !m.at<uint8_t>(0xbca327)) { // g_Tutorial_NewSpiesDisabled
        const int k = game.rng.draw(4, 1, majors);
        int candidates = 0;
        for (int o = 1; o <= sp.slots(k); o++)
            if (sp.state(k, o) > 0 && sp.candidate(k, o) != 0)
                candidates++;
        if (sp.active(k) && candidates == 0 && sp.race(k) != 5) {
            // A spy left in slot 0 is moved in instead of a new one.
            const int ns = sp.state(k, 0) == 0 ? create_new_spy(game, k) : sp.move_to_empire(k, k, 0);
            if (ns > 0 && sp.controller(k) == 1) {
                sp.candidate(k, ns) = 1;
                if (k == sp.player())
                    sp.log(2, ns, 0, 0, 0, 0, k, 0, 0, 0, 0);
            }
        }
    }

    // The spy screen shows the newest report when nothing else is open.
    if (m.at<int32_t>(0x99c008) == 7 && !(m.at<uint8_t>(0xad2630) && m.at<int32_t>(0xad2754) > 0)) {
        const int32_t shown = m.at<int32_t>(0xad2620); // g_SpyUI_ShownReportType
        if (shown <= 0 && !m.at<uint8_t>(0xad27c8) && shown == 0 && m.at<int32_t>(kReportCount) > 0) {
            m.at<int32_t>(0xad25f4) = m.at<int32_t>(kSelectedSpy); // g_SpyUI_SavedSpySlot
            m.at<int32_t>(0xad2620) = m.at<int32_t>(kReports + 0x30) & 0xff;
            m.at<int32_t>(kSelectedSpy) = m.at<int32_t>(kReports + 0x34);
        }
    }
    spies_count_hired(game);
}

void spies_count_hired(Game& game)
{
    auto& m = game.mem;
    for (uint32_t e = 1; e <= 8; e++) {
        int32_t& hired = m.at<int32_t>(0x96f4f4 + e * 4); // g_Empire_SpiesHired
        hired = 0;
        if (m.at<uint8_t>(kRace + e) == 5 || !m.at<uint8_t>(kActive + e))
            continue;
        const int slots = m.at<int32_t>(kSlotCount + e * 4);
        for (int s = 1; s <= slots; s++) {
            const uint32_t rec = kSpyRecords + (static_cast<uint32_t>(s) + e * 13) * 0x4c;
            if (m.at<int16_t>(rec + 0x10) > 0 && m.at<int16_t>(rec + 0x16) == 0)
                hired++;
        }
    }
}


// EstimateSpyEvadeChance (0x59e5c0): the encounter's evasion roll tried `trials`
// times. Unlike Spies::encounter, the defenders' counter-intelligence is summed as
// ci * 10 / k for the k-th pick, and the picks stop once k passes the defenders
// left (both as the original); a try passes when the defenders' roll is not above
// the spy's or no defender was picked.
int estimate_spy_evade_chance(Game& game, int e, int s, int mission, int tgt, int trials, int stream)
{
    Spies sp(game);
    Memory& m = game.mem;
    if (!sp.mis<uint8_t>(mission, 0x18)) // g_SpyMission_HasEnemyTarget
        return 100;
    int passed = 0;
    for (int t = trials; t > 0; t--) {
        uint8_t flags[13] = {};
        int left = 0, sum = 0;
        for (int o = 1; o <= sp.slots(tgt); o++)
            if (sp.state(tgt, o) == 3 && sp.mission(tgt, o) == 13) {
                left++;
                flags[o] = 1;
            }
        int last = 0;
        for (int k = 1; k <= left; k++) {
            int picked = 0;
            game.pick.reset();
            for (int o = 1; o <= sp.slots(tgt); o++)
                if (flags[o] && game.pick.pick(game.rng, stream, 1))
                    picked = o;
            if (picked > 0) {
                flags[picked] = 0;
                left--;
                sum += sp.counter_int(tgt, picked) * 10 / k;
                last = picked;
            }
        }
        int a = game.rng.draw(stream, 0, sp.infiltrate(e, s) * 0x8c);
        const int b = game.rng.draw(stream, 0, sum * 10);
        if (sp.known_by(e, s, tgt))
            a /= 3;
        if (sp.race(e) == 3)
            a = ftol(a * m.at<double>(0x67e308)); // 1.5
        if (m.at<int32_t>(0x712668) == 1 && !sp.network() && sp.controller(e) == 1) // g_Difficulty
            a = ftol(a * m.at<double>(0x67e308));
        if (b <= a || last == 0)
            passed++;
    }
    int r = passed * 100 / trials;
    if (mission > 0 && sp.mis<uint8_t>(mission, 0x1a)) // g_SpyMission_NoCountdown
        r = 0;
    return r;
}

// Net_ReceiveSpyCommands (0x59dbe0): the spy commands 0x47..0x4f of the step, one at
// a time, then the hired spies recounted (spies_count_hired). Arguments after the
// sender's empire; a spy is (empire, slot), record at 0x993f30 + (slot + e*13)*0x4c.
void spy_commands(Game& game, StepCommands& cmds)
{
    Spies sp(game);
    auto& m = game.mem;
    const auto rec = [](int e, int s) { return kSpyRecords + static_cast<uint32_t>(s + e * 13) * 0x4c; };
    for (int t; (t = cmds.next_in_range(0x47, 0x4f)) > 0;) {
        Command& c = *cmds.take(t);
        const int e = c.empire;
        switch (t) {
        case 0x47: { // (slot): the spy died; the spy screen's selection moves off it
            const int s = c.arg<int32_t>(0);
            m.at<int16_t>(rec(e, s) + 0x10) = 0; // g_Spy_State
            if (m.at<int32_t>(0x99c008) == 7 && e == sp.player()) // g_CurrentViewMode: the spy screen
                sp.keep_selected_spy(e);
            break;
        }
        case 0x48: { // (slot): recall a spy on a mission
            const uint32_t r = rec(e, c.arg<int32_t>(0));
            if (m.at<int16_t>(r + 0x10) == 3) {
                m.at<int16_t>(r + 0x1a) = 0; // g_Spy_Mission
                m.at<int16_t>(r + 0x10) = 1;
            }
            break;
        }
        case 0x49: { // (slot, mission, target empire, param 1, param 2, time): a new mission
            const int s = c.arg<int32_t>(0), mission = c.arg<int32_t>(1);
            const int p1 = c.arg<int32_t>(3);
            // the mission's price (g_SpyMission_Cost, 0x20 per mission; training: by
            // the skill, g_SpyTraining_Cost) times the race's spy price factor
            int32_t base = m.at<int32_t>(0x6d3194 + static_cast<uint32_t>(mission) * 0x20);
            if (mission == 1)
                base = m.at<int32_t>(0x70a178 + static_cast<uint32_t>(p1) * 4);
            const float f = static_cast<float>(base);
            const int cost = static_cast<int>(static_cast<double>(f) *
                                              m.at<float>(0x6d39fc + static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e))) * 4));
            const uint32_t r = rec(e, s);
            if (get_empire_money(game, e, 0) >= static_cast<double>(cost) && m.at<int16_t>(r + 0x10) == 1) {
                add_empire_money(game, e, 0, static_cast<double>(-cost));
                m.at<int16_t>(r + 0x10) = 3;
                m.at<int16_t>(r + 0x1a) = static_cast<int16_t>(mission);
                m.at<uint8_t>(r + 0x1c) = static_cast<uint8_t>(c.arg<int32_t>(2)); // g_Spy_TargetEmpire
                m.at<int16_t>(r + 0x1e) = static_cast<int16_t>(p1);                 // g_Spy_MissionParam1
                m.at<int16_t>(r + 0x20) = c.arg<int16_t>(4);                        // g_Spy_MissionParam2
                const int time = c.arg<int32_t>(5) * 50;
                m.at<int32_t>(r + 0x24) = time; // g_Spy_MissionTotalTime
                m.at<int32_t>(r + 0x28) = time; // g_Spy_MissionTimeLeft
                m.at<int32_t>(r + 0x2c) = game.rng.draw(4, time / 3, time - 30); // g_Spy_EncounterTime
            }
            if (e == sp.player())
                m.at<uint8_t>(0xad275d) = 0; // g_SpyOrder_Sent
            break;
        }
        case 0x4a: // (fate, spy's empire, slot): what the player does with a caught spy
            sp.handle_captured_spy(e, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2));
            break;
        case 0x4b: { // (answer, slot): a candidate hired (1, if the empire can pay), turned away (2), or (3) turned away, but nine times in ten first copied over the empire's slot 0
            const int answer = c.arg<int32_t>(0), s = c.arg<int32_t>(1);
            const uint32_t r = rec(e, s);
            if (answer == 1) {
                // the price: rank times the race's hire factor (0x6d3a38) times 0x67e640;
                // nothing for a race-14 spy
                int cost = 0;
                if (m.at<uint8_t>(r + 0x12) != 0xe) { // g_Spy_Race
                    const float rank = static_cast<float>(m.at<uint8_t>(r + 0x40)); // g_Spy_Rank
                    cost = static_cast<int>(static_cast<double>(rank) *
                                            m.at<float>(0x6d3a38 + static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e))) * 4) *
                                            m.at<float>(0x67e640));
                }
                if (get_empire_money(game, e, 0) >= static_cast<double>(cost) || cost == 0) {
                    add_empire_money(game, e, 0, static_cast<double>(-cost));
                    m.at<int16_t>(r + 0x16) = 0; // g_Spy_IsCandidate
                } else {
                    m.at<int16_t>(r + 0x10) = 0;
                }
            } else if (answer == 2) {
                m.at<int16_t>(r + 0x10) = 0;
            } else if (answer == 3) {
                // nine times in ten the candidate's record lands in the empire's slot 0
                if (game.rng.draw(4, 1, 10) > 1)
                    std::memcpy(m.ptr(rec(e, 0), 0x4c), m.ptr(r, 0x4c), 0x4c);
                m.at<int16_t>(r + 0x10) = 0;
            }
            break;
        }
        case 0x4c: { // (slot, skill): spend a skill point
            const uint32_t r = rec(e, c.arg<int32_t>(0));
            if (m.at<int16_t>(r + 0x10) > 0 && m.at<int32_t>(r + 0x38) > 0) { // g_Spy_SkillPoints
                m.at<uint8_t>(r + 0x30 + static_cast<uint32_t>(c.arg<int32_t>(1)))++; // g_Spy_Skills
                m.at<int32_t>(r + 0x38)--;
            }
            break;
        }
        default: {
            char buf[64];
            std::snprintf(buf, sizeof buf, "command 0x%x from empire %d", t, e);
            game.not_ported(buf);
        }
        }
    }
    spies_count_hired(game);
}

} // namespace ig2
