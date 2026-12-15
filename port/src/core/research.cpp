#include "core/notify.h"
#include "core/research.h"
#include "core/story.h"

#include "core/ai.h"
#include "core/ai_daily.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/session.h"

#include "core/trade.h"

#include <cstring>
#include <string>

namespace ig2 {

namespace {
uint32_t item(int i) { return 0x982d38 + static_cast<uint32_t>(i) * 0x114; }
uint8_t& status(Memory& m, int it, int empire) { return m.at<uint8_t>(item(it) + 0x45 + static_cast<uint32_t>(empire)); }
} // namespace

void research_update_unlocks(Game& game)
{
    auto& m = game.mem;
    const int cheat = m.at<int32_t>(0x9a302c); // g_Cheat_AllResearch
    const int empires = g::EmpireCount(m);
    for (int e = 1; e <= empires; e++)
        for (uint32_t p = 0x982e7a; p < 0x98fc67; p += 0x114) { // item +0x2e
            const uint8_t a = m.at<uint8_t>(p - 1), b = m.at<uint8_t>(p), c = m.at<uint8_t>(p + 1);
            uint8_t& st = m.at<uint8_t>(p + 0x17 + static_cast<uint32_t>(e));
            const bool flag = m.at<uint8_t>(p + 0x76 + static_cast<uint32_t>(e)) != 0;
            auto done = [&](uint8_t pre) { return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(pre) * 0x114 + static_cast<uint32_t>(e)) == 5; };
            if (st == 1 && ((done(a) && a) || (done(b) && b) || (done(c) && c) || (!a && !b && !c) || flag))
                st = 2;
            if (st == 2 && (done(a) || !a || flag) && (done(b) || !b || flag) && (done(c) || !c || flag))
                st = 3;
            if (cheat && (st == 1 || st == 2))
                st = 3;
        }
}

// Research_AddDesignForNewChassis (0x4fbd40)
static void add_design_for_new_chassis(Game& game, int empire, int it)
{
    auto& m = game.mem;
    int chassis = 1;
    for (uint32_t p = 0x6d3ea0; m.at<int32_t>(p) != it; p += 0x24) { // g_Chassis1_HullItem
        chassis++;
        if (p + 0x24 > 0x6d41dc)
            return;
    }
    if (chassis >= 0x19)
        return;
    const int k = unit_design_allocate_slot(game, empire, 0);
    if (k <= 0)
        return;
    uint8_t* d = unit_design(game, empire, k);
    std::memcpy(d + 0x44, &chassis, 4);
    const std::string name = mem_cstr(m, item(it), 0x114);
    std::memcpy(d, name.c_str(), name.size() + 1);
    unit_design_recalc_stats(game, empire, k, false, true);
    unit_design_fit_best_equipment(game, empire, k, false);
    unit_design_recalc_stats(game, empire, k, false, true);
}

void complete_research(Game& game, int empire, int it)
{
    auto& m = game.mem;
    for (;;) {
        if (status(m, it, empire) == 5)
            return;
        const float cost = static_cast<float>(m.at<int32_t>(item(it) + 0x38));
        const float mult = m.at<float>(0x6bd09c + static_cast<uint32_t>(g::Empire_Race(m, empire)) * 4);
        m.at<int32_t>(item(it) + 0x58 + static_cast<uint32_t>(empire) * 4) =
            static_cast<int>(static_cast<double>(cost) * static_cast<double>(mult));
        status(m, it, empire) = 5;
        if ((m.at<uint8_t>(item(it) + 0x26) || m.at<int32_t>(item(it) + 0x28)) && g::EmpireControllerType(m, empire) == 1) {
            add_design_for_new_chassis(game, empire, it);
            if (g::CurrentViewMode(m) == 5 && empire == g::Player_EmpireID(m) && m.at<int32_t>(0x833a38) == 0 &&
                m.at<uint8_t>(0x833a20) == 0)
                game.not_ported("CompleteResearch: the design screen's list");
        }
        research_update_unlocks(game);
        int32_t& active = m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(empire) * 4); // g_EmpireActiveResearchID
        if (active == it) {
            active = 0;
            if (empire == g::Player_EmpireID(m))
                m.at<int32_t>(0xa2d5c4) = 0; // g_PlayerActiveResearchID
        }
        if (it != 0x95)
            return;
        it = 0xaa;
    }
}

void update_research(Game& game)
{
    auto& m = game.mem;
    for (int e = 1; e <= 18; e++) {
        // g_Game_SimulationSpeedMultiplier, read for each empire: the player's research
        // finishing (below) sets speed 1 (ResumeNormalGameSpeed) for the empires after
        // it in the same step, while the clock already moved at the old speed.
        const int32_t speed = m.at<int32_t>(0x98ffc4);
        double& limit = m.at<double>(0x993328 + static_cast<uint32_t>(e - 1) * 0x30); // g_Empire_MoneyLimits research
        int32_t& active = m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(e) * 4);    // g_EmpireActiveResearchID
        const int it = active;
        if (it <= 0) {
            limit = 0;
            continue;
        }
        const uint32_t r = item(it);
        const uint32_t labs = 0x6da9a0 + static_cast<uint32_t>(e) * 16; // g_Empire_LabCounts: ship, tank, building
        const int need[3] = {m.at<uint8_t>(r + 0x31), m.at<uint8_t>(r + 0x32), m.at<uint8_t>(r + 0x33)};
        int extra[3];
        for (int k = 0; k < 3; k++) {
            const int x = m.at<int32_t>(labs + static_cast<uint32_t>(k) * 4) - need[k];
            extra[k] = (x <= 0 ? 0 : x) * (need[k] != 0);
        }
        const bool fast = m.at<uint8_t>(0x99c0a8 + static_cast<uint32_t>(e)) != 0; // g_EmpireFastResearchFlags
        const bool human = g::EmpireControllerType(m, e) == 1;
        const float diff = m.at<float>(0x6bd13c + static_cast<uint32_t>(g::Difficulty(m)) * 4);
        float add = static_cast<float>((static_cast<double>(extra[2]) + extra[1] + extra[0] + 5.0) / 5.0 * speed);
        if (fast)
            add = add + add;
        if (!human)
            add = add * diff;
        if (e == g::Player_EmpireID(m) && !m.at<uint8_t>(0x99c582))
            add = static_cast<float>((m.at<int32_t>(0xba1404) + 100.0) / 100.0 * add); // g_StoryEventResearchBonus
        const uint32_t race = g::Empire_Race(m, e);
        const float pmult = m.at<float>(0x6bd09c + race * 4); // g_Race_ResearchPointsMult
        int32_t& cur = m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(e) * 4);
        float full = static_cast<float>(static_cast<float>(m.at<int32_t>(r + 0x38)) * static_cast<double>(pmult));
        const float rest = static_cast<float>(static_cast<double>(full) - static_cast<float>(cur));
        if (!(add < rest))
            add = rest;
        if (add < m.at<float>(0x67e2fc)) // 1.0
            add = 1.0f;
        const bool edit = m.at<int32_t>(0x9a3054) != 0; // g_Debug_ScenarioEdit
        if ((e == g::Player_EmpireID(m) && edit) ||
            (need[0] <= m.at<int32_t>(labs) && need[1] <= m.at<int32_t>(labs + 4) && need[2] <= m.at<int32_t>(labs + 8))) {
            const double cost_base =
                static_cast<double>(static_cast<float>(m.at<int32_t>(r + 0x34))) * m.at<float>(0x6bd060 + race * 4); // g_Race_ResearchCostMult
            float cost = static_cast<float>(cost_base * add / full);
            if (fast)
                cost = cost + cost;
            if (!human)
                cost = static_cast<float>(static_cast<double>(cost) / diff);
            if (cost <= get_empire_money(game, e, 3)) {
                add_empire_money(game, e, 3, -static_cast<double>(cost)); // AddEmpireMoney_Logged
                cur = static_cast<int32_t>(static_cast<double>(static_cast<float>(cur)) + add);
            }
            const double month = static_cast<double>(add) * static_cast<double>(31 - m.at<int32_t>(0x993f08)) * m.at<double>(0x67e550) /
                                 static_cast<double>(speed); // * 50.0
            full = static_cast<float>(static_cast<float>(m.at<int32_t>(r + 0x38)) * static_cast<double>(pmult));
            double left = static_cast<double>(full) - static_cast<double>(static_cast<float>(cur));
            if (fast)
                left = left + left;
            const double take = month < left ? month : left;
            limit = cost_base * take / full;
        } else {
            limit = 0;
        }
        if (edit)
            cur = static_cast<int32_t>(static_cast<double>(full) + m.at<float>(0x67e44c)); // + 10.0
        const double goal = static_cast<double>(static_cast<float>(m.at<int32_t>(r + 0x38))) * pmult;
        if (goal <= static_cast<float>(cur) || status(m, it, e) == 5) {
            if (e == g::Player_EmpireID(m)) {
                add_game_message(game, 2, item_name(game, it), false, false);
                set_game_speed(game, 1, false); // ResumeNormalGameSpeed (0x526080)
                if (g::CurrentViewMode(m) == 4) {
                    m.at<int32_t>(0x6e8a48) = 0xcc; // g_ResearchUI_PressedButton
                    m.at<uint8_t>(0xa2d655) = 1;    // g_ResearchUI_PressStart
                    m.at<uint8_t>(0xa2d5c4) = 0;    // g_PlayerActiveResearchID
                }
                if (active == 0x12)
                    tutorial_signal_event(game, 9);
                if (active == 6)
                    tutorial_signal_event(game, 10);
            }
            const int item = active;
            complete_research(game, e, item);
            active = 0;
            story_trigger_special(game, 0xd, e, item);
            ai_pick_research(game, e);
            process_ai_agents(game, e, false);
        }
    }
}

void initialize_game_data(Game& game, int mode)
{
    auto& m = game.mem;
    if (mode == 0) {
        for (int e = 1; e <= g::EmpireCount(m); e++) {
            if (g::EmpireControllerType(m, e) == 1)
                continue;
            const int d = g::Difficulty(m);
            if (d > 2) {
                complete_research(game, e, 6);
                complete_research(game, e, 0x12);
                complete_research(game, e, 0x16);
            }
            if (d > 1)
                complete_research(game, e, 0x99);
            if (d > 3) {
                complete_research(game, e, 0x92);
                complete_research(game, e, 0xa2);
            }
        }
    } else if (mode == 3) {
        for (int e = 1; e <= 8; e++) {
            if (!g::EmpireActiveFlags(m, e))
                continue;
            const int level = m.at<int32_t>(0x992cc8) + // g_StartingTechLevel
                              (g::EmpireControllerType(m, e) == 2 && g::Difficulty(m) > 3 ? 1 : 0);
            int it = 1;
            for (uint32_t p = 0x6a2a6c; p < 0x6a2d69; p += 4, it++) { // g_ResearchMinStoryLevel
                const uint8_t st = status(m, it, e);
                if (st != 0 && st != 5 && m.at<int32_t>(p) <= level)
                    complete_research(game, e, it);
            }
        }
        research_update_unlocks(game);
    }
    // for each item and each pair of empires 1..8 that both have it researched, the
    // pair's flags (item +0xc9 + 9*(a-1) + b, both ways)
    for (uint32_t p = 0x982e91; p < 0x98fc7e; p += 0x114) // item 1 +0x45: status per empire
        for (int a = 1; a < 9; a++)
            if (m.at<uint8_t>(p + static_cast<uint32_t>(a)) == 5)
                for (int b = 1; b < 9; b++)
                    if (m.at<uint8_t>(p + static_cast<uint32_t>(b)) == 5) {
                        m.at<uint8_t>(p + 0x84 + static_cast<uint32_t>(9 * (a - 1) + b)) = 1;
                        m.at<uint8_t>(p + 0x84 + static_cast<uint32_t>(9 * (b - 1) + a)) = 1;
                    }
}

} // namespace ig2
