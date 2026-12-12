#include "core/session.h"

#include "core/buildings.h"
#include "core/campaign.h"
#include "core/designs.h"
#include "core/research.h"
#include "core/colonies.h"
#include "core/ui_init.h"
#include "core/diplomacy.h"
#include "core/messages.h"
#include "core/infotext.h"
#include "core/fleets.h"
#include "core/ai.h"
#include "core/story.h"
#include "core/empires.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/spies.h"

#include <cmath>
#include <cstring>
#include <string>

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

void session_after_designs(Game& game, int mode);
void session_finish(Game& game, int mode);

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
        initialize_empires(game);
    for (int e = 1; e <= 18; e++)
        for (int k = 41; k <= m.at<int32_t>(0x9828f4 + static_cast<uint32_t>(e - 1) * 4); k++) {
            unit_design_fit_best_equipment(game, e, k, false);
            unit_design_recalc_stats(game, e, k, false, true);
        }
    session_after_designs(game, mode);
}

// From 0x4c05cd: counters, the planets' random looks, current planet, radar ranges,
// screen state.
void session_after_designs(Game& game, int mode)
{
    auto& m = game.mem;
    (void)mode;
    m.at<int32_t>(0xba4978) = 0; // g_Market_SlotCount
    zero32(m, 0x96e3c4, 18);     // g_Empire_FleetCount_E1
    zero32(m, 0x990ab8, 18);     // g_EmpireTotalShips
    zero32(m, 0x99c438, 18);     // g_EmpireTotalTanks
    fill32(m, 0x77f560, 18, -1); // g_Net_EmpireColonyPlanet_E2
    for (uint32_t i = 0; i <= 0x110; i += 0x10)
        for (uint32_t k = 0; k < 3; k++) {
            m.at<int32_t>(0x6da9b0 + i + k * 4) = 0; // g_Empire_LabCounts_E1Ship/Tank/Bld
            m.at<int32_t>(0x990210 + i + k * 4) = 0; // g_Empire_LabBuildings_E1Ship/Tank/Building
        }
    for (int p = 1; p <= g::ScenarioNumPlanets(m); p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        for (int e = 1; e <= 18; e++) {
            m.at<int16_t>(rec + 0xd8 + static_cast<uint32_t>(e) * 2) = 0; // knowledge
            m.at<uint8_t>(rec + 0xc4 + static_cast<uint32_t>(e)) = 0;     // satellite level
        }
        m.at<int32_t>(rec + 0x114) = 0; // orbit count
        zero32(m, rec + 0x11c, 0x13);
        m.at<int32_t>(rec + 0x174) = 0;
        m.at<int32_t>(rec + 0x178) = 0;
        // colour (three components 0x80..0xff) and looks (main.cpp lines 0xb9e-0xba5)
        uint32_t colour = static_cast<uint32_t>(game.rng.draw(1, 0x80, 0xff));
        colour = colour << 8 | static_cast<uint32_t>(game.rng.draw(1, 0x80, 0xff));
        colour = colour << 8 | static_cast<uint32_t>(game.rng.draw(1, 0x80, 0xff));
        m.at<uint32_t>(rec + 0x17c) = colour;
        m.at<uint8_t>(rec + 0x180) = static_cast<uint8_t>(game.rng.draw(1, 0, 0x63));
        m.at<uint8_t>(rec + 0x181) = static_cast<uint8_t>(game.rng.draw(1, 5, 9));
        m.at<uint8_t>(rec + 0x182) = static_cast<uint8_t>(game.rng.draw(1, 8, 0xf));
        m.at<uint8_t>(rec + 0x183) = static_cast<uint8_t>(game.rng.draw(1, 0, 0x63));
        m.at<uint8_t>(rec + 0x184) = static_cast<uint8_t>(game.rng.draw(1, 0x14, 0x63));
        m.at<uint8_t>(rec + 0x185) = static_cast<uint8_t>(game.rng.draw(1, 0x32, 0x63));
        m.at<int32_t>(0x992948 + static_cast<uint32_t>(p - 1) * 4) = 0; // g_Planet_LastNearestFleet_P1
        m.at<int32_t>(0x996624 + static_cast<uint32_t>(p - 1) * 4) = 0; // g_Planet_RevoltCounter_P1
    }
    zero32(m, 0x9930d4, 18);    // g_EmpireActiveResearchID_E1
    m.at<int32_t>(0x9939c4) = 0; // g_EmpireGlobalStatusFlags
    m.at<int32_t>(0x996590) = 0;
    m.at<int32_t>(0x999f5c) = 1; // g_Starmap_CurrentViewMode
    m.at<uint8_t>(0x993a20) = 0; // g_EmpireUI_StarmapFlag
    g::CurrentPlanetID(m) = 1;
    m.at<int32_t>(0x990c24) = 1; // g_Starmap_CurrentFleet
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++)
        if (g::Planet_Owner(m, p) == g::Player_EmpireID(m))
            g::CurrentPlanetID(m) = p;
    // (the wormhole emitter list is freed: none in the port yet)
    m.at<int32_t>(0x993148) = 0; // g_StarmapSimulationTime
    g::NewGame_GalaxyBuilt(m) = 0;
    m.at<int32_t>(0x990b14) = 0; // g_WormholeCount
    m.at<int32_t>(0xb80da8) = 0; // g_Wormhole_EmitterList
    // EffectList_Clear(g_Starmap_WormholeGlowList): {items, count, capacity}; the
    // port keeps no glow effects yet, so the list is empty here
    m.at<uint32_t>(0xb15e30) = 0;
    m.at<int32_t>(0xb15e34) = 0;
    m.at<int32_t>(0xb15e38) = 0;
    // radar ranges by level (8) for 18 empires: range, and the squared ftol'd range
    // as a float; the factor 1.0
    uint32_t off = 0x20;
    for (uint32_t e = 0; e < 18; e++) {
        for (uint32_t lv = 0; lv < 8; lv++) {
            const float r = m.at<float>(0x6d3af0 + lv * 4); // g_DefaultSensorRanges
            m.at<float>(0x96f290 + off) = r;
            const int v = static_cast<int>(r);
            off += 4;
            m.at<float>(0x98fd60 + off) = static_cast<float>(v * v);
        }
        m.at<float>(0x990a68 + e * 4) = 1.0f; // g_Empire_RadarFactor_E1
    }
    m.at<int32_t>(0x99c0a9) = 0; // g_EmpireFastResearchFlags
    m.at<int32_t>(0x99c0ad) = 0;
    m.at<int32_t>(0x99c0b1) = 0;
    m.at<int32_t>(0x992ccc) = 0; // g_SelectedUnit_Index
    m.at<int32_t>(0x99c0b5) = 0;
    m.at<int32_t>(0x96e330) = 1; // g_Colony_PlaceBuildingType
    m.at<int32_t>(0x99bf3c) = 1; // g_ResearchUI_Page
    m.at<int32_t>(0x993a1c) = 5; // g_ResearchUI_PageItem
    m.at<int32_t>(0x992c68) = 5; // g_Research_SelectedTechIndex
    m.at<int16_t>(0x99c0b9) = 0;
    m.at<int32_t>(0x982d34) = 1; // g_DesignUI_ListPos
    m.at<int32_t>(0x9903b8) = 3; // g_DesignUI_SelectedDesign
    m.at<int32_t>(0x98fd5c) = 1; // g_Research_TreeUnlockedFlag
    design_load_slot_type_names(game);
    init_colony_view(game);
    m.at<int32_t>(0x99bf98) = 1; // g_SpyUI_SelectedSpy
    zero32(m, 0x9965c4, 8);      // g_UI_NotificationFlags
    m.at<int32_t>(0x992cc4) = 0; // g_SpyReport_Count
    init_message_animations(game);
    init_message_system(game);
    research_ui_init_state(game);
    research_update_unlocks(game);
    init_trade(game);
    m.at<int32_t>(0xa9dc54) = 0; // g_StatusBar_QueueCount
    m.at<int32_t>(0xa9dc58) = 0; // g_MessageList_Count
    const std::string a = mem_cstr(m, 0x9a30e0, 64);
    std::memcpy(m.ptr(0xa9dc5c, static_cast<uint32_t>(a.size() + 1)), a.c_str(), a.size() + 1); // g_StatusBar_Text
    m.at<int32_t>(0x9e09a8) = 0;    // g_StoryMsg_Count
    m.at<int32_t>(0xb85928) = 0x32; // g_Story_Dword_b85928_NeverRead
    const std::string b = mem_cstr(m, 0x9a30e4, 64);
    std::memcpy(m.ptr(0xa9db8c, static_cast<uint32_t>(b.size() + 1)), b.c_str(), b.size() + 1); // g_StatusMessageBuffer
    load_info_strings(game);
    reset_story_state(game.mem);
    initialize_campaign_clear(game.mem);
    if (mode == 0)
        game.not_ported("InitializeCampaign: story pick, scenario, mirrored map (campaign)");
    load_game_info_strings(game);
    sync_game_state(game);
    if (mode == 0 || mode == 2 || mode == 3) // (the flag set at the session's start)
        create_quick_start_fleets(game);
    session_finish(game, mode);
}

void update_starmap_bounds(Game& game)
{
    auto& m = game.mem;
    m.at<float>(0xb47cf0) = m.at<float>(0x992c6c); // g_Starmap_ZoomTarget = g_Starmap_Zoom
    float max_x = -300.0f, max_y = -300.0f, min_x = 300.0f, min_y = 300.0f;
    m.at<int32_t>(0xad4214) = 0;          // g_Starmap_RotationTarget
    m.at<uint32_t>(0xb80b5c) = 0xbf733333; // g_Starmap_TiltTarget (-0.95)
    const int player = g::Player_EmpireID(m);
    int seen = 0;
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<int16_t>(rec + 0x60 + static_cast<uint32_t>(player) * 2) <= 0 && m.at<uint8_t>(rec + 0x20) != player)
            continue;
        const float x = m.at<float>(rec + 0x18), y = m.at<float>(rec + 0x1c);
        if (x > max_x)
            max_x = x;
        if (y > max_y)
            max_y = y;
        if (x < min_x)
            min_x = x;
        if (y < min_y)
            min_y = y;
        seen++;
    }
    if (seen <= 0)
        return;
    m.at<float>(0xaffde8) = static_cast<float>((static_cast<double>(min_x) + max_x) / m.at<float>(0x67e318));
    m.at<float>(0xb0d8cc) = static_cast<float>((static_cast<double>(min_y) + max_y) / m.at<float>(0x67e358));
    auto half_abs = [](double v) {
        const int32_t i = static_cast<int32_t>(v); // __ftol
        return static_cast<float>((i < 0 ? -i : i) / 2);
    };
    const float w = half_abs(static_cast<double>(max_x) - min_x);
    const float h = half_abs(-static_cast<double>(min_y) - -static_cast<double>(max_y));
    const double c = m.at<float>(0x67e838);
    auto fit = [&](float v, uint32_t div) {
        const int32_t i = static_cast<int32_t>(v * c / m.at<float>(div) - c);
        return static_cast<float>(i < 0 ? -i : i);
    };
    float a = fit(w, 0x67e74c);
    const float b = fit(h, 0x67e748);
    if (a > b)
        a = b;
    m.at<float>(0xb47cf0) = static_cast<float>(a / m.at<double>(0x67e308));
    m.at<float>(0x70bcb8) = m.at<float>(0xb47cf0); // g_Starmap_FitZoom_Unused
}

void set_game_speed(Game& game, int speed, bool force)
{
    auto& m = game.mem;
    int32_t& setting = m.at<int32_t>(0x99bf40);
    int32_t& sim = m.at<int32_t>(0x98ffc4);
    int32_t& battle = m.at<int32_t>(0x96e434);
    const int32_t net_speed = m.at<int32_t>(0x999f60);
    if (!m.at<uint8_t>(0x99c582)) {
        if (m.at<int32_t>(0x99c690) != 0) // g_SpaceBattle_SpeedLocked
            return;
        setting = speed;
        if (speed == 1) {
            sim = 1;
            battle = 1;
            return;
        }
        if (speed == 2) {
            sim = 4;
            battle = 2;
            return;
        }
    } else {
        if (net_speed != 4) {
            setting = net_speed;
            if (net_speed == 1) {
                sim = 4;
                battle = 1;
            } else if (net_speed == 2) {
                sim = 8;
                battle = 2;
            } else if (net_speed == 3) {
                sim = 16;
                battle = 2;
            }
            return;
        }
        if (!force)
            return;
        setting = speed;
        if (speed == 1) {
            sim = 4;
            battle = 1;
            return;
        }
        if (speed == 2) {
            sim = 8;
            battle = 2;
            return;
        }
    }
    setting = speed;
    if (speed == 3) {
        sim = 16;
        battle = 4;
    }
}

void set_game_paused(Game& game, bool paused, bool force)
{
    auto& m = game.mem;
    uint8_t& p = m.at<uint8_t>(0x990cf9); // g_Game_Paused
    if (m.at<uint8_t>(0x99c582) && m.at<int32_t>(0x999f60) != 4)
        p = 0;
    else if (m.at<uint8_t>(0x99c582) && !force)
        return;
    else
        p = paused;
}

void session_finish(Game& game, int mode)
{
    auto& m = game.mem;
    init_task_queue(game);
    m.at<uint8_t>(0xb8224c) = 0; // g_Starmap_BackgroundGenerated
    m.at<uint8_t>(0x77f5ac) = 0; // g_Colony_ReusePreviewModel
    if (mode == 0)
        game.not_ported("Story_Start (campaign)");
    for (uint32_t b = 0xa9e6c8; b < 0xabb200; b += 0x2dec) // g_SpaceBattleDataArray
        if (m.at<uint8_t>(b + 0x1f7e))
            game.not_ported("InitSpaceBattleData of a used battle (a second game in one run)");
    m.at<uint8_t>(0xb8226e) = 0; // g_Starmap_OverlayFlag
    m.at<uint8_t>(0x967144) = 0; // g_InfoUI_Opened
    m.at<uint8_t>(0x934e5b) = 0; // g_HelpUI_FullyOpen
    m.at<uint8_t>(0xad2b41) = 0; // g_SpyUI_Opened
    if (mode != 2 && mode != 1 && m.at<int32_t>(0x712668) == 1) {
        // the easy start: a second colony with buildings, both with more production
        const int player = g::Player_EmpireID(m), planets = g::MaxPlanets_Global(m);
        int home = 1;
        while (home <= planets && g::Planet_Owner(m, home) != player)
            home++;
        const int second = find_empire_home_planet(game, player);
        if (home <= planets && second != 0) {
            g::Planet_BaseProductionPercent(m, home) = 150;
            g::Planet_BaseProductionPercent(m, second) = 125;
            for (int type : {0xe, 7, 0x34, 4, 6})
                place_building_on_planet(game, home, type, true, 0);
            for (int type : {0x15, 0xf, 0x10, 4, 6, 7, 3, 0x34, 0x34, 0x34, 10})
                place_building_on_planet(game, second, type, true, 0);
            m.at<int32_t>(0x96f520 + static_cast<uint32_t>(home) * 0x188 + 0x28) = 0x3e2c;   // population
            m.at<int32_t>(0x96f520 + static_cast<uint32_t>(second) * 0x188 + 0x28) = 0x3b24;
        }
    }
    if (mode == 0) {
        // campaign: the player's neighbours get a home planet
        const int player = g::Player_EmpireID(m);
        if (player == 1) {
            find_empire_home_planet(game, 3);
            find_empire_home_planet(game, 5);
        }
        if (player == 3) {
            find_empire_home_planet(game, 1);
            find_empire_home_planet(game, 5);
        }
        if (player == 5) {
            find_empire_home_planet(game, 1);
            find_empire_home_planet(game, 3);
        }
    }
    update_starmap_bounds(game);
    m.at<float>(0x990a5c) = m.at<float>(0xaffde8);       // g_Starmap_Camera_X
    m.at<float>(0x993a24) = m.at<float>(0xb0d8cc);       // g_Starmap_Camera_Y
    m.at<float>(0x992c6c) = m.at<float>(0xb47cf0);       // g_Starmap_Zoom
    m.at<uint32_t>(0x993f00) = m.at<uint32_t>(0xb80b5c); // g_Starmap_Tilt
    m.at<uint32_t>(0x990b00) = m.at<uint32_t>(0xad4214); // g_Starmap_Rotation
    const int n = g::ScenarioNumPlanets(m);
    for (int p = 0; p < n; p++) {
        const uint32_t v = 0x7893ec + static_cast<uint32_t>(p) * 0x8ec; // g_PlanetVisualData_Base
        m.at<uint32_t>(v - 4) = 0xc4016383;
        m.at<uint32_t>(v) = 0x43f9ebeb;
        m.at<uint32_t>(v + 4) = 0xc4898000;
        m.at<uint32_t>(v + 8) = 0xbf490e56;
        m.at<uint32_t>(v + 0xc) = 0;
        m.at<int32_t>(v - 0x64) = -1;
    }
    for (int p = 0; p < n; p++) {
        const uint32_t a = 0x96f714 + static_cast<uint32_t>(p) * 0x188; // g_Planet1_AutoBuildMode
        if (m.at<uint8_t>(a - 0x4c)) {
            m.at<uint8_t>(a) = 1;
            m.at<uint8_t>(a + 1) = 2;
            m.at<uint8_t>(a - 0x38) = 3;
        }
    }
    const int empires = m.at<int32_t>(0x6d2cfc), majors = m.at<int32_t>(0x6d2cf8);
    for (int e = 1; e <= empires; e++) {
        const uint32_t ue = static_cast<uint32_t>(e);
        m.at<uint8_t>(0x988d71 + ue) = 0;
        m.at<uint8_t>(0x98b32d + ue) = 0;
        m.at<uint8_t>(0x98d8e9 + ue) = 0;
        m.at<uint8_t>(0x98cbe2) = 7; // g_Item_Prerequisite2_Item147
        if (e <= majors)
            for (int k = 1; k <= majors; k++) {
                const uint32_t a = 0x98b3b1 + (ue - 1) * 9 + static_cast<uint32_t>(k);
                m.at<uint8_t>(a - 0x25bc) = 0;
                m.at<uint8_t>(a) = 0;
                m.at<uint8_t>(a + 0x25bc) = 0;
            }
    }
    if (!m.at<uint8_t>(0x99c582) && m.at<int32_t>(0x712668) == 1)
        m.at<uint8_t>(0x9886f9 + static_cast<uint32_t>(g::Player_EmpireID(m))) = 5; // item 83 researched
    const int r = game.rng.draw(1, 0xa0, 0xf0); // main.cpp line 0xd24
    for (uint32_t a : {0xbc968cu, 0xbc9690u, 0xbc9694u, 0xbc9698u, 0xbc969cu, 0x99c690u})
        m.at<int32_t>(a) = 0; // g_UI_ScreenLocked.., g_SpaceBattle_SpeedLocked
    m.at<int32_t>(0xba145c) = r * 50; // g_Market_ExtraOfferTimer
    set_game_speed(game, 1, true);
    set_game_paused(game, false, true);
    empire_daily_update(game);
}

} // namespace ig2
