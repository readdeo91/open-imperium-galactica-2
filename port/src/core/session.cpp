#include "core/session.h"

#include "core/buildings.h"
#include "core/campaign.h"
#include "core/designs.h"
#include "core/research.h"
#include "core/empires.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/spies.h"

#include <cmath>
#include <cstring>

namespace ig2 {

namespace {
void zero32(Memory& m, uint32_t addr, int count)
{
    std::memset(m.ptr(addr, static_cast<uint32_t>(count) * 4), 0, static_cast<std::size_t>(count) * 4);
}
void fill32(Memory& m, uint32_t addr, int count, int32_t v)
{
    for (int i = 0; i < count; i++)
        m.at<int32_t>(addr + static_cast<uint32_t>(i) * 4) = v;
}
int ftol(double v) { return static_cast<int>(v); }

// Time_DateToTicks (0x523c00)
int date_to_ticks(int year, int month, int day, int ticks) { return ticks + (day - 31 + (month + year * 12) * 30) * 50; }
} // namespace

void cleanup_planet_data(Game& game, int index)
{
    auto& m = game.mem;
    const uint32_t o = 0x789240 + static_cast<uint32_t>(index) * 0x8ec; // g_PlanetData
    for (uint32_t off : {0xc4u, 0xd4u, 0xe0u, 0xdcu, 0xe4u, 0xd8u, 0xe8u, 0x4u, 0x0u, 0x180u, 0x330u, 0x188u})
        m.at<uint32_t>(o + off) = 0;
    game.ground_groups[static_cast<std::size_t>(index)].clear();
}

void initialize_game_session_from_seed(Game& game, uint32_t seed, int mode)
{
    auto& m = game.mem;
    const bool quick = mode == 3 || mode == 2;

    game.rng.init(seed, game.crt);
    for (uint32_t i = 0; i < 8; i++)
        m.at<int32_t>(0xb768b8 + i * 4) = 0; // g_Notice_Colours (the notice lines are strings: screen)
    for (int i = 0; i < 200; i++)
        cleanup_planet_data(game, i);
    for (int k = 0; k < 200; k++) {
        const uint32_t o = 0x789254 + static_cast<uint32_t>(k) * 0x8ec;
        const int32_t id = k + 1;
        m.at<int32_t>(o + 0x178) = id;
        m.at<int32_t>(0x76cc3c + static_cast<uint32_t>(k) * 0xc0) = id; // g_PlanetInitPtr2_Array
        m.at<int32_t>(o) = id;
        m.at<int32_t>(o + 0x1bc) = id;
        m.at<int32_t>(o + 0x134) = -1;
        m.at<int32_t>(o + 0x8bc) = 0;
    }
    for (uint32_t a : {0x99dfb0u, 0x996220u, 0x992d4cu, 0x99696cu, 0x96e46cu, 0x99c110u})
        zero32(m, a, 200);
    zero32(m, 0x999b7c, 18); // g_Empire_GrowthRate_Array
    zero32(m, 0x992c78, 18); // g_Empire_FleetPower_Array
    game.resize_fleets(100);
    game.resize_fleet_units(100);
    for (int p = 1; p <= 200; p++) {
        planet_buildings_resize(game, p, 0);
        g::Planet_BuildingSlotsUsed(m, p) = 0;
    }
    init_campaign_settings(game);

    zero32(m, 0x99c0c4, 18); // g_Empire_HappinessRate_Array
    zero32(m, 0x99bef4, 18); // g_Empire_TaxRate_Array
    zero32(m, 0x992cec, 18); // g_Empire_OffenseRating_Array
    zero32(m, 0x99000c, 18); // g_Empire_DefenseRating_Array
    const int peace_days[5] = {0, 1800, 1800, 300, 0}; // by difficulty 1..4
    for (int e = 1; e <= 18; e++) {
        const int diff = g::Difficulty(m);
        const bool human = g::EmpireControllerType(m, e) == 1;
        double& money = m.at<double>(0x99c018 + static_cast<uint32_t>(e - 1) * 8);
        money = 50000.0;
        if (diff == 2 && human)
            money = 80000.0;
        else if (diff == 1 && human)
            money = 125000.0;
        uint8_t& active = g::EmpireActiveFlags(m, e);
        if (mode == 2) {
            if (human)
                active = 1;
        } else {
            if (mode == 3)
                money = static_cast<double>(g::StartingMoney(m));
            active = e > g::EmpireCount(m) ? 0 : 1;
            if (mode == 3 && !human && e > 8)
                active = 0;
        }
        std::memset(m.ptr(0x96e7a0 + static_cast<uint32_t>(e - 1) * 0x13, 18), 0, 18);
        for (int j = 1; j <= 18; j++) {
            int32_t& days = m.at<int32_t>(0x9904ac + static_cast<uint32_t>(e - 1) * 0x4c + static_cast<uint32_t>(j - 1) * 4);
            days = (g::EmpireControllerType(m, j) == 1 || g::Difficulty(m) != 4) ? peace_days[g::Difficulty(m)] : 600;
        }
        m.at<uint8_t>(0x96e7a0 + static_cast<uint32_t>(e - 1) * 0x14) = 1; // g_EmpireDiscoveryMatrix_E1E1 diagonal
        m.at<uint8_t>(0x96e7a9 + static_cast<uint32_t>(e - 1) * 0x13) = 1;
    }
    if (mode == 3) {
        // (asserts 0 < g_NumAIPlayers <= 7, main.cpp 0xac3 / 0xac4)
        for (int dropped = 0; dropped < 7 - g::NumAIPlayers(m);) {
            int e;
            do
                e = game.rng.draw(1, 1, 8); // main.cpp line 0xac8
            while (!g::EmpireActiveFlags(m, e) || g::EmpireControllerType(m, e) == 1);
            dropped++;
            g::EmpireActiveFlags(m, e) = 0;
        }
    }
    if (quick) {
        if (mode == 3)
            g::MaxPlanets_Global(m) = g::ScenarioInitialNumPlanets(m);
        g::ScenarioNumPlanets(m) = g::MaxPlanets_Global(m);
        init_game_subsystems(game);
        if (g::EmpireActiveFlags(m, 3))
            for (int p = 1; p <= g::MaxPlanets_Global(m); p++)
                if (g::Planet_Owner(m, p) == 3) {
                    place_building_on_planet(game, p, 0x30, true, 0);
                    place_building_on_planet(game, p, 0x32, true, 0);
                    place_building_on_planet(game, p, 0x34, true, 0);
                }
    } else {
        g::MaxPlanets_Global(m) = 0;
        g::ScenarioNumPlanets(m) = 0;
    }
    // (mode 0 and 1 leave g_MaxPlanets_Global as it was before the quick start branch
    // sets it to 90 for modes other than 2 and 3: only reached with `quick`)

    m.at<uint8_t>(0x99c629) = 1; // g_EmpireUIStatusFlags + 1, + 2
    m.at<uint8_t>(0x99c62a) = 1;
    m.at<uint8_t>(0x9965b3) = 1; // g_TutorialUIEnabled
    m.at<uint8_t>(0x98fd60) = 1; // g_UI_TaskQueue_Visible
    m.at<uint8_t>(0x9965b2) = 1; // g_UI_Minimap_Visible
    initialize_empire_resources(game, true, 0);
    m.at<int32_t>(0x990458) = 2327; // g_Game_CurrentYear
    m.at<int32_t>(0x993284) = 3;    // g_Game_CurrentMonth
    m.at<int32_t>(0x993f08) = 12;   // g_Game_CurrentDay
    m.at<int32_t>(0x96e44c) = 12;   // g_GameStartDay
    m.at<int32_t>(0x993a14) = date_to_ticks(2327, 3, 12, 0); // g_Game_Clock
    m.at<int32_t>(0x99660c) = 0;    // g_SimTickCount
    zero32(m, 0x96f4f8, 8); // g_Empire_SpiesHired_E1
    zero32(m, 0x96e414, 8); // g_EmpireMilitaryPower_Base
    zero32(m, 0x9965e8, 8); // g_Empire_ResourceConsumption_Array
    zero32(m, 0x990370, 8); // g_Empire_SpySlotCount_E1
    m.at<int32_t>(0x993f0c) = 0; // g_GameTotalMonths (ticks simulated)
    m.at<int32_t>(0x98fff0) = 0; // g_GameTotalTickCount
    m.at<int32_t>(0xbca2b0) = 0; // g_Tutorial_Tick
    m.at<int32_t>(0x99c54c) = 1; // g_Net_StepInterval
    m.at<int32_t>(0x99ec48) = 0; // g_Net_SpaceBattleActive
    m.at<int32_t>(0x99ec70) = 0; // g_Net_GroundBattleActive
    for (uint32_t a = 0x991024;; a += 0x324) { // g_Empire_PlanetSpyCentres: 7 blocks of 200
        zero32(m, a, 200);
        if (a + 0x324 > 0x992620)
            break;
    }
    for (uint32_t a = 0x994322; a <= 0x995e26;) // spy candidates: 13 a block
        for (int i = 0; i < 13; i++, a += 0x4c) {
            m.at<int16_t>(a - 6) = 0;
            m.at<int16_t>(a) = 0;
            m.at<uint8_t>(a + 2) = 0;
            m.at<int16_t>(a + 4) = 0;
            m.at<int32_t>(a + 0x22) = 0;
        }
    for (int e = 1; e <= 8; e++) {
        if (g::Empire_Race(m, e) == 5)
            continue;
        std::memcpy(m.ptr(0x99430c + static_cast<uint32_t>(e - 1) * 0x3dc, 0x3dc), m.ptr(0x99c698, 0x3dc), 0x3dc);
        create_new_spy(game, e);
    }
    for (uint32_t a = 0x6d3340; a <= 0x6d34c0; a += 0x20)
        m.at<uint8_t>(a) = 0; // g_ProductionQueues
    zero32(m, 0x996544, 18);         // g_EmpireUnitDesignCapacity_E1
    fill32(m, 0x9828f4, 18, 0x2e);   // g_EmpireNumUnitDesigns_E1
    m.at<int32_t>(0x9930cc) = 0;     // g_FleetWaypointCount
    m.at<int32_t>(0x993a58) = 0;     // g_FleetCount
    m.at<int32_t>(0x990004) = 0;     // g_FleetUnitCount
    m.at<int32_t>(0x96df60) = 0;     // g_TankStackCount
    unit_designs_resize_arrays(game);

    // the item table from its defaults, each empire's item status by race
    std::memcpy(m.ptr(0x982d38, 0x3405 * 4), m.ptr(0x6948a0, 0x3405 * 4), 0x3405 * 4);
    for (uint32_t item = 0x114; item <= 0xcf00; item += 0x114)
        for (int e = 1; e <= g::EmpireCount(m); e++)
            m.at<uint8_t>(item + static_cast<uint32_t>(e + 1) + 0x982d7c) =
                m.at<uint8_t>(g::Empire_Race(m, e) + item + 0x6948e5);
    // item strength = sqrt(firepower * hull) (g_Item_Firepower is its own int array)
    for (uint32_t i = 0, hull = 0x982e6c; hull <= 0x98fc58; hull += 0x114, i++) {
        const float f = static_cast<float>(m.at<int32_t>(0x6a18b8 + i * 4));
        const float h = static_cast<float>(m.at<int32_t>(hull));
        m.at<int32_t>(0x993674 + i * 4) = ftol(std::sqrt(static_cast<double>(f) * static_cast<double>(h)));
    }
    // designs 0..40 of every empire from the defaults, 1..40 fitted with the best
    // researched items; designs past 40 (none in a new game) from the defaults too
    auto copy_default = [&](int e, int k) {
        uint8_t* d = game.unit_designs.at(static_cast<std::size_t>(e)).at(static_cast<std::size_t>(k)).data();
        std::memcpy(d, m.ptr(0x6d41f8 + static_cast<uint32_t>(k) * 0x84, 0x84), 0x84); // g_DefaultMarketData
        const int16_t race = g::Empire_Race(m, e);
        std::memcpy(d + 0x40, &race, 2);
    };
    for (int e = 1; e <= 18; e++)
        for (int k = 0; k <= 40; k++) {
            copy_default(e, k);
            if (k > 0) {
                unit_design_fit_best_equipment(game, e, k, false);
                unit_design_recalc_stats(game, e, k, false, true);
            }
        }
    for (int e = 1; e <= 18; e++)
        for (int k = 41; k <= m.at<int32_t>(0x9828f4 + static_cast<uint32_t>(e - 1) * 4); k++)
            copy_default(e, k);
    initialize_game_data(game, mode);
    if (mode == 3)
        game.not_ported("InitializeEmpires");
    for (int e = 1; e <= 18; e++)
        for (int k = 41; k <= m.at<int32_t>(0x9828f4 + static_cast<uint32_t>(e - 1) * 4); k++) {
            unit_design_fit_best_equipment(game, e, k, false);
            unit_design_recalc_stats(game, e, k, false, true);
        }
}

} // namespace ig2
