#include "core/research.h"

#include "core/designs.h"
#include "core/game.h"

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
