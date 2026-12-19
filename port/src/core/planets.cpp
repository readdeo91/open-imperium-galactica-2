#include "core/notify.h"
#include "core/planets.h"
#include "core/story.h"

#include "core/colony.h"
#include "core/buildings.h"
#include "core/galaxy.h"
#include "core/fleets.h"
#include "core/diplomacy.h"
#include "core/game.h"
#include "core/research.h"

#include <cstdlib>
#include <stdexcept>

namespace ig2 {

static uint8_t* record(Game& game, int planet)
{
    return game.mem.ptr(g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize, g::kPlanetRecordSize);
}

static void copy_initial_production(Game& game, int planet)
{
    std::memcpy(record(game, planet) + g::kPlanet_ProductionQueue, game.mem.ptr(g::InitialPlanetConstructionData, 0x40), 0x40);
}

void reset_planet_state(Game& game, int planet, int keep_owner)
{
    auto& m = game.mem;
    g::Planet_SurfaceType(m, planet) = static_cast<uint8_t>(game.rng.draw(1, 1, 8));
    const auto map = static_cast<uint8_t>(game.rng.draw(1, 1, 6));
    g::Planet_ColonyMapID(m, planet) = map == 0x3c ? 0x3f : map;
    const int choice = game.rng.draw(1, 1, 5);
    g::Planet_BaseProductionPercent(m, planet) = g::Planet_BaseProductionChoices(m, choice);
    g::Planet_BlinkCount(m, planet) = 0;
    g::Planet_VirusTime(m, planet) = 0;
    g::Planet_StoryRadarAlert(m, planet) = 0;
    g::Planet_ResetToMinus1_NeverRead(m, planet) = -1;
    g::Planet_StoryFriendly(m, planet) = 0;
    g::Planet_GroundWarOn(m, planet) = 0;
    g::Planet_ShipProductionCapacity(m, planet) = 0;
    g::Planet_TankProductionCapacity(m, planet) = 0;
    copy_initial_production(game, planet);
    uint8_t* r = record(game, planet);
    std::memset(r + g::kPlanet_SatelliteLevel + 1, 0, 18); // empires 1..18 (4 dwords and a short)
    if (keep_owner == 0) {
        g::Planet_Owner(m, planet) = 0;
        std::memset(r + g::kPlanet_Knowledge + 2, 0, 36); // empires 1..18 (9 dwords)
    }
    g::Planet_OrbitCount(m, planet) = 0;
    std::memset(r + g::kPlanet_InfoTags + 2, 0, 10); // slots 1..5 (2 dwords and a short)
    g::Planet_RevoltLock(m, planet) = 0;
    g::Planet_OwnerLock(m, planet) = 0;
}

void init_planet_data(Game& game, int planet, int owner, int race, bool home)
{
    auto& m = game.mem;
    g::Planet_Owner(m, planet) = static_cast<uint8_t>(owner);
    g::Planet_Race(m, planet) = static_cast<uint8_t>(race);
    g::Planet_Population(m, planet) = home ? game.rng.draw(1, 0x22c4, 0x238c) + 2000 : game.rng.draw(1, 0xb54, 0xc1c);
    g::Planet_PopulationChange(m, planet) = 0;
    g::Planet_Morale(m, planet) = 500;
    g::Planet_TaxLevel(m, planet) = 3;
    g::Planet_PopPointsAccrued(m, planet) = 0;
    g::Planet_PopPointsLastMonth(m, planet) = 0;
    g::Planet_TaxAccrued(m, planet) = 0;
    g::Planet_TaxLastMonth(m, planet) = 0;
    g::Planet_TankCount(m, planet) = 0;
    g::Planet_TankStrength(m, planet) = 0;
    g::Planet_AutoBuildMode(m, planet) = 1;
    g::Planet_Priority(m, planet) = 2;
    g::Planet_AutoBuildWait(m, planet) = 0;
    g::Planet_MilitaryStatus(m, planet) = 0;
    g::Planet_DefenseLevel(m, planet) = 0;
    copy_initial_production(game, planet);
    g::Planet_ShipProductionCapacity(m, planet) = 0;
    g::Planet_TankProductionCapacity(m, planet) = 0;
    g::Planet_Knowledge(m, planet, owner) = 1000;
}

void planet_colonize(Game& game, int planet, int owner, int race, int building_arg, bool home, int lo, int hi)
{
    init_planet_data(game, planet, owner, race, home);
    auto place = [&](int type) {
        const int r = game.rng.draw(1, lo, hi);
        place_building_on_planet(game, planet, type, building_arg != 0, r);
    };
    place(1);
    if (home)
        for (int type : {2, 2, 4, 6, 0x13, 0x34, 0x34, 0xe, 10})
            place(type);
}

void clear_all_planet_combat_states(Game& game)
{
    auto& m = game.mem;
    const int count = g::ScenarioNumPlanets(m);
    for (int i = 0; i < count; i++) {
        g::GameObject_IsActiveFlag(m, i) = 1;
        if (g::GrBattle_GroupCount(m, i) > 0)
            throw std::logic_error("ClearAllPlanetCombatStates: ground units are not ported yet");
    }
    // UpdateGlobalCombatStatus (0x426f10): a planet without an owner has no ground war.
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++) {
        if (g::Planet_Owner(m, p) != 0)
            throw std::logic_error("UpdateGlobalCombatStatus: ground war winners are not ported yet");
        g::Planet_GroundWarOn(m, p) = 0;
    }
}

void initialize_all_planets(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= g::ScenarioNumPlanets(m); p++)
        reset_planet_state(game, p, 0);

    const int max_planets = g::MaxPlanets_Global(m);
    for (int p = 1; p <= max_planets; p++)
        g::Planet_HomeSlot(m, p) = 0;
    g::Empire_StartPlanet(m, 1) = game.rng.draw(1, 1, max_planets);
    g::Planet_HomeSlot(m, g::Empire_StartPlanet(m, 1)) = 1;
    int pick = 0; // the original's local is not initialized; empire 2 always sets it
    for (int k = 2; k <= g::MajorEmpireCount(m); k++) {
        int best = 0;
        for (int b = 1; b <= g::MaxPlanets_Global(m); b++) {
            if (g::Planet_HomeSlot(m, b) != 0)
                continue;
            int nearest = 10000000;
            for (int j = 1; j < k; j++) {
                const int start = g::Empire_StartPlanet(m, j);
                const int r = game.rng.draw(1, 10, 35);
                const double dx = static_cast<double>(g::Planet_X(m, b)) - g::Planet_X(m, start);
                const double dy = static_cast<double>(g::Planet_Y(m, b)) - g::Planet_Y(m, start);
                const int v = static_cast<int>((dy * dy + dx * dx) * r);
                if (v < nearest)
                    nearest = v;
            }
            if (best < nearest) {
                best = nearest;
                pick = b;
            }
        }
        g::Planet_HomeSlot(m, pick) = k;
        g::Empire_StartPlanet(m, k) = pick;
    }

    for (int e = 1; e <= g::MajorEmpireCount(m); e++) {
        if (!g::EmpireActiveFlags(m, e))
            continue;
        const int race = g::Empire_Race(m, e);
        int top = 0;
        for (int t = 1; t <= 8; t++)
            if (top < g::RacePlanetTypeGrowthRate(m, race * 9 + t))
                top = g::RacePlanetTypeGrowthRate(m, race * 9 + t);
        game.pick.reset();
        int surface = 0;
        for (int t = 1; t <= 8; t++)
            if (g::RacePlanetTypeGrowthRate(m, race * 9 + t) == top && game.pick.pick(game.rng, 1, 1))
                surface = t;
        const int home = g::Empire_StartPlanet(m, e);
        g::Planet_BaseProductionPercent(m, home) = g::Planet_BaseProductionChoices(m, 3);
        g::Planet_SurfaceType(m, home) = static_cast<uint8_t>(surface);
        const auto map = static_cast<uint8_t>(game.rng.draw(1, 1, 6));
        g::Planet_ColonyMapID(m, home) = map == 0x3c ? 0x3f : map;
    }

    planet_assign_colony_maps(game);
    clear_all_planet_combat_states(game);
    for (int e = 1; e <= g::MajorEmpireCount(m); e++)
        if (g::EmpireActiveFlags(m, e))
            planet_colonize(game, g::Empire_StartPlanet(m, e), e, e, 1, true, 0, 0);
}

void init_game_subsystems(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++)
        std::memcpy(record(game, p), record(game, 0), g::kPlanetRecordSize);
    generate_planet_positions(game, g::ScenarioNumPlanets(m));
    name_star_systems(game, g::ScenarioNumPlanets(m));
    initialize_all_planets(game);
    g::NewGame_GalaxyBuilt(m) = 1;
}

int planet_resolve_revolt(Game& game, int planet, int spy_empire, bool no_morale_stop)
{
    auto& m = game.mem;
    const uint32_t R = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    const bool net = m.at<uint8_t>(0x99c582) != 0; // g_IsNetworkGame
    const int owner = m.at<uint8_t>(R + 0x20);
    if (!(owner < 9 && m.at<uint8_t>(R + 0x187) == 0) && !net) // Planet_CanChangeOwner
        return 4;
    int total = 0, chosen = 0;
    m.at<int32_t>(0x993280) = 0; // g_WeightedPick_Count
    m.at<int32_t>(0x98fd54) = 0; // g_WeightedPick_TotalWeight
    const float px = m.at<float>(R + 0x18), py = m.at<float>(R + 0x1c);
    for (int e = 1; e < 9; e++) {
        if (e == owner || !m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(owner) * 0x13 + static_cast<uint32_t>(e)))
            continue; // g_EmpireDiscoveryMatrix
        float sum = 0.0f, n = 0.0f;
        for (int q = 1; q <= m.at<int32_t>(0x6d2cf4); q++) { // g_MaxPlanets_Global
            const uint32_t Q = g::kPlanetRecords + static_cast<uint32_t>(q) * g::kPlanetRecordSize;
            if (m.at<uint8_t>(Q + 0x20) != e)
                continue;
            n = static_cast<float>(n + 1.0f);
            // the differences in the x87's precision, truncated
            const int dx = static_cast<int>(static_cast<long double>(px) - m.at<float>(Q + 0x18));
            const int dy = static_cast<int>(static_cast<long double>(py) - m.at<float>(Q + 0x1c));
            sum = static_cast<float>(static_cast<float>(std::abs(dx) + std::abs(dy)) + sum);
        }
        const float avg = n != 0.0f ? static_cast<float>(sum / n) : 0.0f;
        if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) || !(n > 0.0f)) // g_EmpireActiveFlags
            continue;
        const int weight = static_cast<int>(1000.0L / (static_cast<long double>(avg) + 1.0L));
        total += weight;
        m.at<int32_t>(0x993280)++;
        m.at<int32_t>(0x98fd54) = total;
        if (game.rng.draw(1, 1, total) <= weight)
            chosen = e;
    }
    if (game.rng.draw(8, 1, 100) < m.at<int32_t>(R + 0x30) / 20 && !no_morale_stop) {
        m.at<int32_t>(R + 0x174) = 400; // g_Planet_MoralePenalty
        m.at<int32_t>(R + 0x178) = 1;   // g_Planet_MoralePenaltyStep
        return 4;
    }
    int result = game.rng.draw(8, 1, 3);
    int to = chosen;
    if (chosen == 0) {
        result = 2;
        to = 10;
    } else if (result == 1) {
        if (spy_empire > 0)
            to = spy_empire;
    } else if (result == 2)
        to = 10;
    planet_change_owner(game, planet, to);
    if (to == m.at<int32_t>(0x6d2c68)) // g_Player_EmpireID
        add_game_message(game, 0x13, planet_name(game, planet), true, false);
    if (to == spy_empire && spy_empire > 0)
        result = 1;
    return result;
}

void planet_change_owner(Game& game, int planet, int owner)
{
    auto& m = game.mem;
    if (planet < 1)
        return;
    if (planet == m.at<int32_t>(0x982960)) // g_CurrentPlanetID
        m.at<int32_t>(0x992ccc) = 0;      // g_SelectedUnit_Index
    const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    for (uint32_t i = 0; i < 16; i++) // the production queue
        m.at<uint32_t>(rec + 0x78 + i * 4) = m.at<uint32_t>(0x6d3b20 + i * 4);
    if (g::Planet_Owner(m, planet) != 0) {
        const float self = static_cast<float>(planet);
        for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) {
            uint8_t* F = game.fleet(f);
            if (F[0x15] != 0xff && *reinterpret_cast<int16_t*>(F + 0x40) == 2 && *reinterpret_cast<int16_t*>(F + 0x42) == 1 &&
                *reinterpret_cast<float*>(F + 0x44) == self)
                fleet_stop(game, f);
        }
    }
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) { // g_TankStackCount
        const uint32_t st = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        if (m.at<int16_t>(st) == -planet && m.at<int16_t>(st + 2) != 0x7fff)
            tanks_delete(game, -planet, m.at<int16_t>(st + 2), m.at<int32_t>(st + 4));
    }
    const uint32_t b = grwar_battle(planet);
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        GroundUnit* u = grwar_unit(game, planet, i);
        if (u && (u->get<uint32_t>(0x188) & 0x4000000)) { // turrets
            u->set<int32_t>(0x194, owner);
            u->set<int32_t>(0x198, owner);
        }
    }
    m.at<uint8_t>(b + 0x8cc) = 0;
    for (int q = 1; q <= g::MaxPlanets_Global(m); q++) { // redirects (+0xac) to the planet
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(q) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(r + 0x20) != 0 && m.at<uint8_t>(r + 0xac) == static_cast<uint32_t>(planet))
            m.at<uint8_t>(r + 0xac) = 0;
    }
    if (m.at<uint8_t>(0x9965bc) && planet == m.at<int32_t>(0x982960)) { // g_Starmap_BuildPanelOpen
        // the build panel shuts (frame 0x11, animating, not opening), the starmap turns
        // back, and Starmap_RestorePanelCamera when the panel moved the camera (its
        // PlayClickSound(5): no sound yet); the production models go
        auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
        auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
        B(0xb821d8) = 1;                 // g_Starmap_BuildPanelAnimating
        B(0x70b730) = 0;                 // g_Starmap_BuildPanelOpening
        m.at<int32_t>(0xb82244) = 0x11;  // g_Starmap_BuildPanelFrame
        B(0x9965bc) = 0;
        F(0xad4214) = F(0xb101e4); // g_Starmap_RotationTarget = g_Starmap_SavedRotation
        F(0xb80b5c) = F(0xad2bbc); // g_Starmap_TiltTarget = g_Starmap_SavedTilt
        if (B(0xb4a014)) {         // g_Starmap_PanelCameraMoved
            F(0xb7bb64) = F(0xb47cf0);
            F(0xaffde8) = F(0xb15e4c);
            F(0xb0d8cc) = F(0xb10510);
            B(0xb821e9) = 1;
            m.at<int32_t>(0xb0e25c) = 8;
            F(0xb47cf0) = F(0xb80b70);
            F(0xad4214) = F(0xb101e4);
            F(0xb80b5c) = F(0xad2bbc);
            B(0xb4a014) = 0;
            B(0x9903b4) = 1; // g_Game_InitializationComplete
        }
        if (B(0xb0e258)) // g_Starmap_TankModelShown
            B(0xad3e90) = 1;
        if (B(0xb49fe0)) // g_Starmap_ShipModelShown
            B(0xb7bb70) = 1;
    }
    for (int slot = 1; slot <= g::Planet_BuildingSlotsUsed(m, planet); slot++) {
        const BuildingRecord& bd = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
        if (bd.type() == 0 || bd.get<int16_t>(8) != 0)
            continue;
        const int item = m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(bd.type()) * 0x24); // g_BuildingTypeData
        // a captured building's item the new owner lacks is researched at once
        const uint32_t at = static_cast<uint32_t>(owner + item * 0x114);
        if (m.at<uint8_t>(0x982d7d + at) > 4) // g_EmpireResearchStatus
            continue;
        m.at<uint8_t>(0x982ddc + at) = 1; // g_Item_ResearchAcquired
        const float points = static_cast<float>(m.at<int32_t>(0x982d70 + static_cast<uint32_t>(item) * 0x114)); // g_Item_ResearchPoints
        const float mult = m.at<float>(0x6bd09c + static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(owner))) * 4);
        m.at<int32_t>(0x982d90 + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(owner) * 4) = // g_ResearchProgressArray
            static_cast<int32_t>(static_cast<double>(points) * mult);
        m.at<uint8_t>(0x982d7d + at) = 5;
        research_update_unlocks(game);
        if (owner == m.at<int32_t>(0x6d2c68))
            add_game_message(game, 7, item_name(game, item), false, false);
    }
    m.at<int32_t>(0x992944 + static_cast<uint32_t>(planet) * 4) = 0; // g_Planet_LastNearestFleet_NeverRead
    m.at<int32_t>(0x996620 + static_cast<uint32_t>(planet) * 4) = 0; // g_Planet_RevoltCounter
    m.at<uint8_t>(rec + 0x20) = static_cast<uint8_t>(owner);
    m.at<uint8_t>(rec + 0x6c) = 1;  // auto-build
    m.at<uint8_t>(rec + 0x6d) = 2;  // priority
    m.at<uint8_t>(rec + 0x34) = 3;  // tax level
    m.at<int32_t>(rec + 0x68) = 0;  // auto-build wait
    m.at<int32_t>(rec + 0x30) = 500; // morale
    m.at<int32_t>(rec + 0x114) = 0; // orbit count
    if (m.at<uint8_t>(0x750800) && m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x990a61) && !m.at<uint8_t>(0x96e40c) &&
        m.at<int32_t>(0x982960) == planet) { // g_Colony_Placing on this planet's colony view
        m.at<uint8_t>(0x750800) = 0;
        m.at<uint8_t>(0x824a60) = 1; // g_Colony_PlacementModelRemove
    }
    const int player = m.at<int32_t>(0x6d2c68);
    if (owner > 0 && owner < 9)
        for (int e = 1; e < 9; e++) {
            uint8_t& met = m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(e * 19 + owner)); // g_EmpireDiscoveryMatrix
            if (g::EmpireActiveFlags(m, e) && e != owner && !met && m.at<int16_t>(rec + 0xd8 + static_cast<uint32_t>(e) * 2) > 0) {
                if (e == player) {
                    story_trigger_special(game, 0xb, player, owner);
                    diplomacy_on_empire_met(game, owner, true);
                }
                met = 1;
            }
        }
    m.at<int32_t>(b + 0x334) = -1; // g_PlanetSelfDestructTimer
    if (m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == planet)
        for (uint32_t a : {0x7f8ab0u, 0x824a58u, 0x779758u, 0x824fc0u}) // the colony's build, tax, auto-build, priority lists
            m.at<uint8_t>(a) = 0;
    if (owner > 0)
        for (uint32_t e = 1; e <= 18; e++) {
            int16_t& k = m.at<int16_t>(rec + 0xd8 + e * 2);
            if (k < 0)
                k = 0;
        }
    if (!m.at<uint8_t>(0x99c582) && owner != player && m.at<int16_t>(rec + 0xb8) >= 1) // g_Planet_VirusTime
    {
        planet_remove_info_tag(game, planet, 100, false);
        m.at<int16_t>(rec + 0xb8) = 0;
        planet_cure_virus(game, planet);
    }
    if (planet == m.at<int32_t>(0x982960) && game.refresh_current_planet_ui)
        game.refresh_current_planet_ui();
}

} // namespace ig2
