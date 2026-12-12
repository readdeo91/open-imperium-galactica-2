// The starting colonies of a quick-start game (InitializeEmpires) and the helpers
// that fill a colony with buildings.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// Story_ResolvePlanet (0x5d58d7)(id, mode): a story planet id > 0 through the id
// map; id <= 0: a random planet of empire -id that the player knows of
// (GetRandom(mode == 2 ? 2 : 5, 1, count), story.cpp line 0x75b). 0 when none.
int story_resolve_planet(Game& game, int id, int mode);

// GetNearestObject (0x5d6d6e)(x, y, owner): the planet the player knows of with
// `owner` (-1: any owned) nearest to (x, y): squared distances of the ftol'd
// float differences, the first of equals wins.
int get_nearest_object(Game& game, int x, int y, int owner);

// Colony_AddCivilianBuildings (0x5db0b2): living quarters, hospitals, police,
// stadiums, ... until the colony's population is served; random kinds on stream 5.
void colony_add_civilian_buildings(Game& game, int planet);

// Colony_AddPowerPlants (0x5db481): power plants (0x34-0x37, random among the
// researched ones, stream 5) until the energy balance is not negative. The energy
// use is read as an int over the short field (+0xc) and its neighbour.
void colony_add_power_plants(Game& game, int planet);

// InitializeEmpires (0x4bf920): quick start. Each active empire 1..8's home planet
// gets its population (random around a base by g_StartingPopulationLevel, stream 1,
// main.cpp lines 0x9f0-0x9fc) and buildings, and the starting colonies: 1-3 by the
// map size (level 1), MaxPlanets/15 (level 2) or MaxPlanets/(AI players + 3)
// (level 3), each the free planet nearest to the home planet. Planet_Colonize gets
// the empire as the race too (the planet's race byte becomes the empire number).
void initialize_empires(Game& game);

// FindEmpireHomePlanet (0x5b9550)(empire): for the player the first unowned of
// story planets 10001-10003, else (or for others) the free planet nearest to story
// planet -empire (GetNearestObject, owner 0); colonized (Planet_Colonize(p, empire,
// race, 1, 0, 0, 0)). Returns the planet.
int find_empire_home_planet(Game& game, int empire);

} // namespace ig2
