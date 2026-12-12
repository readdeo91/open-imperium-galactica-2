#include "core/planets.h"

#include "core/colony.h"
#include "core/buildings.h"
#include "core/galaxy.h"
#include "core/game.h"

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

} // namespace ig2
