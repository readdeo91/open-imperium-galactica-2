// Colony terrain: backgrounds and ground surfaces (colony\TerepLeiro.txt and
// colony\gen_maps\N.map), loaded once at start-up by LoadColonyTerrainData
// (0x4426b0). See ig2source docs/text/terepleiro.md.
#pragma once

#include "core/game_fwd.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ig2 {

// One g_ColonySurfaces record (0x2714 bytes, heap) kept in the original's layout.
struct ColonySurface {
    std::array<uint8_t, 0x2714> raw{};
    std::vector<uint8_t> weathers; // the list +4 points at (+8 = its length)

    uint8_t type() const { return raw[0]; } // 0..8 (a planet's surface type - 1)
    template <class T> T get(std::size_t off) const
    {
        T v;
        std::memcpy(&v, raw.data() + off, sizeof v);
        return v;
    }
    template <class T> void set(std::size_t off, T v) { std::memcpy(raw.data() + off, &v, sizeof v); }
};

// One g_ColonyBackgrounds record (0x3c bytes).
struct ColonyBackground {
    std::array<uint8_t, 0x3c> raw{};
    std::vector<uint8_t> weathers;    // +0x30 (+0x2c = count)
    std::vector<uint8_t> times_of_day; // +0x38 (+0x34 = count); loaded, never read
};

// LoadColonyTerrainData, without BuildingModel_InitBlockGrids (not ported yet).
// Sets g_NumColonyBackgrounds / g_NumColonySurfaces in the memory image.
void load_colony_terrain(Game& game);

// ColonySurface_NextOfType (0x441da0): the next surface record of `type` after
// that type's cursor (g_ColonySurface_TypeCursor), wrapping round; moves the
// cursor past it. Index 60 is returned as 63 (the original's '<' -> '?' rule).
int colony_surface_next_of_type(Game& game, int type);

// Planet_AssignColonyMaps (0x441e60): clears the cursors of types 0..7 (two dwords;
// type 8's stays) and gives planets 1..count the next map of their surface type.
void planet_assign_colony_maps(Game& game);

// Colony_GetTerrainHeight (0x443300)(x, y, planet - 1): the height of the
// planet's colony map at (x, y) in 50x50 cells: the cell's triangle (heights
// short / 16 - 700) hit by a vertical ray (RayTriangleIntersection, 0x402580),
// 100000 when missed, plus the map's base height (+0x84).
float colony_get_terrain_height(Game& game, float x, float y, int planet_index);

// RayTriangleIntersection (0x402580)(p0, p1, p2, q, r, out): where the line q->r meets
// the plane of the triangle; false when they are parallel.
bool ray_triangle_intersection(const float p0[3], const float p1[3], const float p2[3], const float q[3], const float r[3],
                               float out[3]);

} // namespace ig2
