// A new game's planets: reset, home planets of the major empires, first colonies.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// ResetPlanetState (0x5b9930). Draws on stream 1: surface type 1..8 (starmap.cpp
// line 0x14fb), colony map 1..6 (0x14fc; 60 would become 63, which a 1..6 draw
// never gives) and base production g_Planet_BaseProductionChoices[1..5] (0x14fe).
// Clears the blink, virus, story radar/friendly flags, ground war flag, production
// capacities, satellite levels of empires 1..18, orbit count, info tag slots 1..5
// and the revolt/owner locks; sets +0xc0 to -1 (never read); copies the 0x40-byte
// g_InitialPlanetConstructionData to the production lines. With keep_owner == 0 the
// owner and the knowledge of empires 1..18 are cleared too.
void reset_planet_state(Game& game, int planet, int keep_owner);

// InitPlanetData (0x5b9690): makes `planet` a colony of `owner` with `race`.
// Population 2900..3100 (line 0x14be), or 8900..9100 + 2000 for a home planet
// (line 0x14bd). Morale 500, tax level 3, auto-build on, priority 2; clears the
// counters, tanks, military status and production capacities; copies the starting
// production lines; the owner's knowledge of the planet becomes 1000 (owned).
void init_planet_data(Game& game, int planet, int owner, int race, bool home);

// Planet_Colonize (0x5b9760): InitPlanetData, then the starting buildings with
// GetRandom(1, lo, hi) each (lines 0x14e1.. 0x14f2; the new game passes 0, 0, so
// every draw only steps the stream): a colony hub (type 1), and for a home planet
// two of type 2, one each of 4, 6, 0x13, two of 0x34, one of 0xe and one of 10.
// Each goes through PlaceBuildingOnPlanet(planet, type, building_arg, draw): built
// when building_arg != 0, with the draw as its damage percent.
void planet_colonize(Game& game, int planet, int owner, int race, int building_arg, bool home, int lo, int hi);

// ClearAllPlanetCombatStates (0x427000): marks the ground-war object lists of
// planets 0..count-1 active (the index is the planet - 1, so the last planet's list
// is skipped) and places their units; then UpdateGlobalCombatStatus. Only the new
// game's case is ported: no units yet, no owners.
void clear_all_planet_combat_states(Game& game);

// InitializeAllPlanets (0x5b9a60):
// 1. ResetPlanetState(p, 0) for every planet.
// 2. Home planets: g_Planet_HomeSlot[1..g_MaxPlanets_Global] = 0. Empire 1 starts
//    at GetRandom(1, 1, g_MaxPlanets_Global) (line 0x1529). Each next major empire
//    k starts at the free planet whose smallest "distance" to the earlier starts is
//    largest, where each distance is ftol(squared distance * GetRandom(1, 10, 35))
//    (line 0x1539, one draw per pair). The pick is kept across empires: when no
//    planet scores above 0 the previous pick is taken again.
// 3. For each active major empire its home gets base production choice 3 (100%), a
//    surface type among its race's best growth rates (one Random_WeightedPick(1, 1)
//    per tie: an even choice) and a colony map draw (line 0x1560).
// 4. Planet_AssignColonyMaps, ClearAllPlanetCombatStates, then Planet_Colonize(home,
//    e, e, 1, home, 0, 0) for each active major empire (race = empire number here).
void initialize_all_planets(Game& game);

// InitGameSubsystems (0x5b9d50): the galaxy of a new random game. Copies planet
// record 0 (a template; zero in a new process) over records 1..g_MaxPlanets_Global,
// then GeneratePlanetPositions, Galaxy_NameStarSystems and InitializeAllPlanets for
// g_ScenarioNumPlanets planets, and sets g_NewGame_GalaxyBuilt. (The GameYield calls
// between the steps pump window messages.)
void init_game_subsystems(Game& game);

// Planet_ChangeOwner (0x521190)(planet, owner): the production queue is reset
// (g_InitialPlanetConstructionData), fleets attacking the planet stop (when it had
// an owner), its tanks are deleted, its turrets change sides, planets redirecting
// to it stop, the owner gains the research of its finished buildings, the planet
// gets auto-build on, priority 2, tax level 3, morale 500; empires 1..8 that know
// the planet meet the new owner; negative knowledge becomes 0; a virus is cured
// (computer owners). Screens: the build panel and colony lists close.
void planet_change_owner(Game& game, int planet, int owner);

// Planet_ResolveRevolt (0x521750)(planet, spy empire, no morale stop): nothing (4)
// when the owner is not 1..8 or the planet is locked (+0x187), single player. Each
// empire 1..8 that knows the owner and is active, with planets, is weighted
// ftol(1000 / (its planets' average Manhattan distance to this one + 1)), and a
// running weighted pick (stream 1, GetRandom(1, 1, total) <= weight) chooses one.
// Then GetRandom(8, 1, 100) < morale / 20 stops it (morale penalty 400, step 1;
// result 4) unless no_morale_stop. GetRandom(8, 1, 3): 1 the spy's empire (the
// chosen one without a spy), 2 the rebels (10; also when none was chosen), 3 the
// chosen one. Planet_ChangeOwner; a message 0x13 when the player gains it. Result:
// the roll (2 when none was chosen), 1 when the spy's empire got it.
int planet_resolve_revolt(Game& game, int planet, int spy_empire, bool no_morale_stop);

} // namespace ig2
