// Buildings on planets: the per-planet building lists and placing a building on the
// colony map.
//
// The lists are heap arrays in the original (g_Planet_Buildings[planet], 0x20-byte
// records, slot 0 unused), grown by realloc_or_array_resize in steps of 20 slots;
// the counts are globals (g_Planet_BuildingSlotsUsed, g_Planet_BuildingCount,
// g_Planet_BuildingSlotsAlloc). Here the records live in Game::buildings and the
// counts in the memory image.
//
// A building record (0x20 bytes):
//   +0x00 type (0 = free slot)   +0x01 owner      +0x04 damage (Planet_Colonize: 0)
//   +0x08 short build time left (0 = built)       +0x0a planet
//   +0x0c float x, +0x10 float y on the colony map (cells of the 200 x 200 grid)
//   +0x18 byte working %         +0x19 flags      +0x1a short energy use
//   +0x1c short workers          +0x1e 0          +0x1f 1
// Freshly allocated slots are uninitialized heap memory in the original (malloc);
// here they are zero. Only bits of +0x19 and the unwritten bytes +2, +3, +0x14..0x17
// could tell the difference.
#pragma once

#include "core/game_fwd.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ig2 {

struct BuildingRecord {
    std::array<uint8_t, 0x20> raw{};
    uint8_t type() const { return raw[0]; }
    template <class T> T get(std::size_t off) const
    {
        T v;
        std::memcpy(&v, raw.data() + off, sizeof v);
        return v;
    }
    template <class T> void set(std::size_t off, T v) { std::memcpy(raw.data() + off, &v, sizeof v); }
};

// realloc_or_array_resize (0x5253b0) for one planet's list: a new buffer of
// new_alloc + 2 records keeping min(old + 1, new + 1) of the old ones; the
// allocated count becomes new_alloc.
void planet_buildings_resize(Game& game, int planet, int new_alloc);

// ProcessPlanetEnvironmentData (0x441080) without the proximity part: fills a 200 x
// 200 byte grid (g_Colony_PlacementGrid unless `grid` names another, as the colony
// view's g_Colony_OccupancyGrid 0x77f5b0) from colony surface `map`'s 50 x 50
// passability map (+0xa6, 13 bytes a row, 2 bits a 4 x 4 cell block; non-zero = 1).
void colony_grid_from_surface(Game& game, int map, uint32_t grid = 0x760820);

// ColonyGrid_MarkFootprint (0x440f10): sets the inside of the (w+2) x (h+2) box
// around (x, y) to 1 and, with mark_border, adds 0x20 to its border cells. Only x
// and y are range-checked: boxes near the edge write outside the grid.
void colony_grid_mark_footprint(Game& game, int x, int y, int w, int h, bool mark_border);

// ColonyGrid_FindNearestFree (0x441370) with ColonyGrid_IsAreaBlocked_Placement
// (0x440e00): searches square rings around (x, y) for a w x h area of free cells
// whose surrounding border has no cell with (cell & 0x1f) != 0. False when (x, y) is
// within 10 cells of the edge or nothing is free.
// The colony view's Colony_FindPlacementSpot searches g_Colony_OccupancyGrid
// (0x77f5b0) the same way (ColonyGrid_IsAreaBlocked 0x441270 is the same test on it).
bool colony_grid_find_free(Game& game, int x, int y, int& out_x, int& out_y, int w, int h, uint32_t grid = 0x760820);
bool colony_grid_area_blocked(Game& game, int x, int y, int w, int h, uint32_t grid = 0x760820);

// ColonyGrid_FindNearestFree with GrWar's proximity test (0x420050, the planet's
// proximity grid byte, g_ColonyGrid_ProximityRecord): the nearest cell around (x, y)
// outside every building's rings. The grid must be built.
bool colony_find_cell_off_buildings(Game& game, int planet, int x, int y, int& out_x, int& out_y);

// Colony_FindBuildingSpot (0x441950): builds the planet's grid, marks its buildings
// (and ground units: not ported), then searches from the average position of the
// buildings (or the surface's AI start point, or the given x, y when x >= 0).
bool colony_find_building_spot(Game& game, int planet, int type, int& x, int& y);

// Colony_FindTankSpot (0x441730)(planet, &x, &y, px, py): like
// Colony_FindBuildingSpot for a 1 x 1 spot, ground units marked 3 x 3, from the
// buildings' average position; x, y are only written when a spot is found. With a
// point (px != -1) the search starts there and cells within the proximity grid's
// rings (near buildings) are taken too.
bool colony_find_tank_spot(Game& game, int planet, int& x, int& y, int px, int py);

// ColonyGrid_BuildProximityMap (0x438ab0): the planet's proximity grid (200 x 200):
// around every building 12 rings from its footprint + 22 cells inward, a cell
// keeping the highest ring (1-12). Built on first use and kept (stale) until the
// ground battle ends (colony_free_proximity_map).
void colony_build_proximity_map(Game& game, int planet);
void colony_free_proximity_map(Game& game, int planet);

// Planet_AddBuilding (0x5209d0): puts a building in the first free slot (or a new
// one), with damage damage_percent % of the type's hit points, the type's build time * 50
// (/ 1.5 for race 4) unless `built`, working % 100 with the story and surface
// exceptions, the type's energy use and workers. Signals the tutorial. Turrets
// (types 0x1c..0x23) are not ported yet. Returns the slot.
int planet_add_building(Game& game, int planet, int type, bool built, float x, float y, int damage_percent);

// PlaceBuildingOnPlanet (0x520ef0): finds a spot (x, y < 0: anywhere) and adds the
// building there; 0 when no spot is free.
int place_building_on_planet(Game& game, int planet, int type, bool built, int damage_percent, int x = -1, int y = -1);

} // namespace ig2
