#include "core/tutorial.h"
#include "core/buildings.h"

#include "core/game.h"
#include "core/story.h"

#include <stdexcept>

namespace ig2 {

namespace {
constexpr uint32_t kGrid = 0x760820; // g_Colony_PlacementGrid, 200 x 200
constexpr uint32_t kGroundRecords = 0x76cac0; // g_ColonyGround_Records: 0xc0 per planet

uint8_t& cell(Game& game, int x, int y, uint32_t grid = kGrid)
{
    return game.mem.at<uint8_t>(static_cast<uint32_t>(static_cast<int64_t>(grid) + y * 200 + x));
}

// MSVC's x % 2 for the original's "& 0x80000001" sequences.
int rem2(int v) { return v % 2; }

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // truncation, like __ftol
} // namespace

void planet_buildings_resize(Game& game, int planet, int new_alloc)
{
    auto& list = game.buildings[static_cast<std::size_t>(planet)];
    int32_t& alloc = g::Planet_BuildingSlotsAlloc(game.mem, planet);
    std::vector<BuildingRecord> fresh(static_cast<std::size_t>(new_alloc + 2));
    if (alloc > 0 && new_alloc > 0) {
        const int keep = std::min(alloc + 1, new_alloc + 1);
        for (int i = 0; i < keep && i < static_cast<int>(list.size()); i++)
            fresh[static_cast<std::size_t>(i)] = list[static_cast<std::size_t>(i)];
    }
    list = std::move(fresh);
    alloc = new_alloc;
    game.heap_pointer(g::kPlanet_Buildings + static_cast<uint32_t>(planet) * 4, true);
}

void colony_grid_from_surface(Game& game, int map, uint32_t grid)
{
    const auto& surf = game.colony_surfaces.at(static_cast<std::size_t>(map));
    for (int row = 0; row < 50; row++)
        for (int col = 0; col < 50; col++) {
            const uint8_t bits = surf.raw[0xa6 + static_cast<std::size_t>(row * 13 + col / 4)];
            const uint8_t v = (bits >> ((col % 4) * 2)) & 3 ? 1 : 0;
            for (int dy = 0; dy < 4; dy++)
                for (int dx = 0; dx < 4; dx++)
                    game.mem.at<uint8_t>(grid + static_cast<uint32_t>((row * 4 + dy) * 200 + col * 4 + dx)) = v;
        }
}

void colony_grid_mark_footprint(Game& game, int x, int y, int w, int h, bool mark_border)
{
    if (x >= 200 || y >= 200 || x < 0 || y < 0)
        return;
    const int x_hi = w / 2 + rem2(w) + x;
    const int x_lo = x - w / 2 - 1;
    const int y_hi = y + h / 2;
    const int y_lo = y - h / 2 - rem2(h) - 1;
    for (int i = x_lo; i < x_hi + 1; i++)
        for (int j = y_lo; j < y_hi + 1; j++) {
            uint8_t& c = cell(game, i, j);
            if (i == x_lo || j == y_lo || i == x_hi || j == y_hi) {
                if (mark_border)
                    c = static_cast<uint8_t>(c + 0x20);
            } else {
                c = 1;
            }
        }
}

// ColonyGrid_IsBorderBlocked (0x440cd0) on the placement grid.
static bool border_blocked(Game& game, int x, int y, int w, int h, uint32_t grid = kGrid)
{
    if (w == 3 && h == 3)
        return false;
    if (x >= 200 || y >= 200 || x <= -1 || y <= -1)
        return false;
    const int x0 = x - w / 2, x1 = w / 2 + rem2(w) + x;
    const int y0 = y - h / 2 - rem2(h), y1 = h / 2 + y;
    // (w or h of 1 would loop forever in the original; callers pass w + 2, h + 2)
    for (int i = x0; i < x1; i += w - 1)
        for (int j = y0; j < y1; j++)
            if (cell(game, i, j, grid) & 0x1f)
                return true;
    for (int i = x0; i < x1; i++)
        for (int j = y0; j < y1; j += h - 1)
            if (cell(game, i, j, grid) & 0x1f)
                return true;
    return false;
}

static bool area_blocked(Game& game, int x, int y, int w, int h, uint32_t grid = kGrid)
{
    if (x < 15 || y < 15 || y >= 185 || x >= 185)
        return true;
    if (border_blocked(game, x, y, w + 2, h + 2, grid))
        return true;
    const int i0 = x - w / 2, i1 = w / 2 + rem2(w) + x - 1;
    const int j0 = y - h / 2 - rem2(h), j1 = h / 2 + y - 1;
    if (i0 < 0 || i1 >= 200 || j0 < 0 || j1 >= 200 || i0 > i1)
        return false;
    for (int i = i0; i <= i1; i++)
        for (int j = j0; j <= j1; j++)
            if (cell(game, i, j, grid) != 0)
                return true;
    return false;
}

// ColonyGrid_FindNearestFree (0x441370)(blocked, x, y, &out_x, &out_y, w, h): the
// square rings around (x, y), each cell tested with blocked(x, y, w, h).
template <class Blocked>
static bool find_nearest_free(Blocked blocked, int x, int y, int& out_x, int& out_y, int w, int h)
{
    if (!(9 < x && 9 < y && y < 190 && x < 190))
        return false;
    const int left = x - (w / 2 + 1), right = 200 - (w / 2 + 1) - x;
    const int up = y - (h / 2 + 1), down = 200 - (h / 2 + 1) - y;
    int rings = 0;
    if (0 < left)
        rings = left;
    if (rings < up)
        rings = up;
    if (rings < right)
        rings = right;
    if (rings < down)
        rings = down;
    auto found = [&](int cx, int cy) {
        if (blocked(cx, cy, w, h))
            return false;
        out_x = cx;
        out_y = cy;
        return true;
    };
    for (int r = 0; r < rings; r++)
        for (int k = 0; k <= r; k++) {
            if (r <= left) {
                if (k <= up && found(x - r, y - k))
                    return true;
                if (k <= down && found(x - r, y + k))
                    return true;
            }
            if (r <= right) {
                if (k <= up && found(x + r, y - k))
                    return true;
                if (k <= down && found(x + r, y + k))
                    return true;
            }
            if (r <= up) {
                if (k <= left && found(x - k, y - r))
                    return true;
                if (k <= right && found(x + k, y - r))
                    return true;
            }
            if (r <= down) {
                if (k <= left && found(x - k, y + r))
                    return true;
                if (k <= right && found(x + k, y + r))
                    return true;
            }
        }
    return false;
}

bool colony_grid_area_blocked(Game& game, int x, int y, int w, int h, uint32_t grid)
{
    return area_blocked(game, x, y, w, h, grid);
}

bool colony_grid_find_free(Game& game, int x, int y, int& out_x, int& out_y, int w, int h, uint32_t grid)
{
    return find_nearest_free([&](int cx, int cy, int ww, int hh) { return area_blocked(game, cx, cy, ww, hh, grid); }, x, y,
                             out_x, out_y, w, h);
}

bool colony_find_cell_off_buildings(Game& game, int planet, int x, int y, int& out_x, int& out_y)
{
    const auto& grid = game.proximity_grids.at(static_cast<std::size_t>(planet));
    return find_nearest_free(
        [&](int cx, int cy, int, int) { return grid.at(static_cast<std::size_t>(cy * 200 + cx)) != 0; }, x, y,
        out_x, out_y, 1, 1);
}

bool colony_find_building_spot(Game& game, int planet, int type, int& x, int& y)
{
    auto& m = game.mem;
    const int map = g::Planet_ColonyMapID(m, planet);
    colony_grid_from_surface(game, map);
    int sum_x = 0, sum_y = 0, n = 0;
    const auto& list = game.buildings[static_cast<std::size_t>(planet)];
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const auto& b = list.at(static_cast<std::size_t>(i));
        if (!b.type())
            continue;
        const float bx = b.get<float>(0xc), by = b.get<float>(0x10);
        colony_grid_mark_footprint(game, ftol(bx), ftol(by), g::BuildingModel_CellsX(m, b.type()),
                                   g::BuildingModel_CellsY(m, b.type()), true);
        // ftol(float(sum) + x) with the sum stored as a float first
        sum_x = ftol(static_cast<double>(static_cast<float>(sum_x)) + bx);
        sum_y = ftol(static_cast<double>(static_cast<float>(sum_y)) + by);
        n++;
    }
    for (int i = 0; i < g::GrBattle_GroupCount(m, planet - 1); i++) {
        const GroundUnit* u = grwar_unit(game, planet, i);
        if (u && !(u->get<uint32_t>(0x188) & 0x40000002u) && !(u->get<uint32_t>(0x18c) & 4))
            colony_grid_mark_footprint(game, u->get<int32_t>(0x1a0), u->get<int32_t>(0x1a4), 1, 1, false);
    }
    const auto& surf = game.colony_surfaces.at(static_cast<std::size_t>(map));
    int cx = surf.get<int32_t>(0x5bc), cy = surf.get<int32_t>(0x5c0);
    if (n != 0) {
        cx = sum_x / n;
        cy = sum_y / n;
    }
    if (x >= 0) {
        cx = x;
        cy = y;
    }
    return colony_grid_find_free(game, cx, cy, x, y, g::BuildingModel_CellsX(m, type), g::BuildingModel_CellsY(m, type));
}

void colony_build_proximity_map(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t rec = kGroundRecords + static_cast<uint32_t>(planet) * 0xc0;
    if (!m.at<uint8_t>(rec + 0xb8)) {
        game.heap_pointer(rec + 0xb4, true);
        m.at<uint8_t>(rec + 0xb8) = 1;
    }
    auto& grid = game.proximity_grids.at(static_cast<std::size_t>(planet));
    grid.assign(40000, 0);
    const auto& list = game.buildings[static_cast<std::size_t>(planet)];
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const auto& b = list.at(static_cast<std::size_t>(i));
        if (!b.type())
            continue;
        const int cx = ftol(b.get<float>(0xc)), cy = ftol(b.get<float>(0x10));
        int w = g::BuildingModel_CellsX(m, b.type()) + 22;
        int h = g::BuildingModel_CellsY(m, b.type()) + 22;
        for (int ring = 1; ring < 13; ring++, w -= 2, h -= 2)
            for (int xx = cx - w / 2; xx < w / 2 + rem2(w) + cx; xx++)
                for (int yy = cy - h / 2 - rem2(h); yy < cy + h / 2; yy++) {
                    // one row up, and only the linear index is checked (rows wrap)
                    const int k = yy * 200 - 200 + xx;
                    if (k >= 0 && k < 40000 && grid[static_cast<std::size_t>(k)] < ring)
                        grid[static_cast<std::size_t>(k)] = static_cast<int8_t>(ring);
                }
    }
}

void colony_free_proximity_map(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t rec = kGroundRecords + static_cast<uint32_t>(planet) * 0xc0;
    if (!m.at<uint8_t>(rec + 0xb8))
        return;
    game.heap_pointer(rec + 0xb4, false);
    game.proximity_grids.at(static_cast<std::size_t>(planet)).clear();
    m.at<uint8_t>(rec + 0xb8) = 0;
}

bool colony_find_tank_spot(Game& game, int planet, int& x, int& y, int px, int py)
{
    auto& m = game.mem;
    const int map = g::Planet_ColonyMapID(m, planet);
    colony_grid_from_surface(game, map);
    if (px != -1) {
        // ProcessPlanetEnvironmentData's proximity part: cells within 12 rings of a
        // building are taken too (the grid is built once and kept until freed)
        if (!m.at<uint8_t>(kGroundRecords + static_cast<uint32_t>(planet) * 0xc0 + 0xb8))
            colony_build_proximity_map(game, planet);
        const auto& grid = game.proximity_grids.at(static_cast<std::size_t>(planet));
        for (int k = 0; k < 40000; k++)
            if (grid[static_cast<std::size_t>(k)] > 0)
                cell(game, k % 200, k / 200) = 1;
    }
    int sum_x = 0, sum_y = 0, n = 0;
    const auto& list = game.buildings[static_cast<std::size_t>(planet)];
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const auto& b = list.at(static_cast<std::size_t>(i));
        if (!b.type())
            continue;
        const float bx = b.get<float>(0xc), by = b.get<float>(0x10);
        colony_grid_mark_footprint(game, ftol(bx), ftol(by), g::BuildingModel_CellsX(m, b.type()),
                                   g::BuildingModel_CellsY(m, b.type()), true);
        sum_x = ftol(static_cast<double>(static_cast<float>(sum_x)) + bx);
        sum_y = ftol(static_cast<double>(static_cast<float>(sum_y)) + by);
        n++;
    }
    for (int i = 0; i < g::GrBattle_GroupCount(m, planet - 1); i++) {
        const GroundUnit* u = grwar_unit(game, planet, i);
        if (u && !(u->get<uint32_t>(0x188) & 0x40000002u) && !(u->get<uint32_t>(0x18c) & 4))
            colony_grid_mark_footprint(game, u->get<int32_t>(0x1a0), u->get<int32_t>(0x1a4), 3, 3, false);
    }
    const auto& surf = game.colony_surfaces.at(static_cast<std::size_t>(map));
    int cx = surf.get<int32_t>(0x5bc), cy = surf.get<int32_t>(0x5c0);
    if (n != 0) {
        cx = sum_x / n;
        cy = sum_y / n;
    }
    if (px != -1) {
        cx = px;
        cy = py;
    }
    return colony_grid_find_free(game, cx, cy, x, y, 1, 1);
}

static void tutorial_signal_event(Game& game, int event)
{
    auto& m = game.mem;
    if (g::Tutorial_WaitEvent(m) != event)
        return;
    g::Tutorial_WaitEvent(m) = 0;
    if (g::TutorialWaitClickFlag(m)) {
        tutorial_release_input(game); // Starmap_ReleaseCameraKeys, Input_ClearKeyQueue, ColonyCam_ReleaseKeys
        g::TutorialWaitClickFlag(m) = 0;
        g::TutorialEventActive(m) = 1;
        g::Key_ShiftDown(m) = 0;
    }
}

static bool has_info_tag(Game& game, int planet, int16_t tag)
{
    for (int s = 1; s <= 5; s++)
        if (game.mem.at<int16_t>(g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize + g::kPlanet_InfoTags +
                                 static_cast<uint32_t>(s) * 2) == tag)
            return true;
    return false;
}

int planet_add_building(Game& game, int planet, int type, bool built, float x, float y, int damage_percent)
{
    auto& m = game.mem;
    const bool players = g::Planet_Owner(m, planet) == static_cast<uint32_t>(g::Player_EmpireID(m));
    static constexpr struct {
        int type, event;
    } kTutorial[] = {{2, 0x13}, {7, 0x1d}, {0x34, 0x14}, {0x13, 0x17}, {0x15, 0x18}, {0xe, 0x23}, {0x32, 0x26}, {4, 0x29}};
    for (const auto& t : kTutorial)
        if (t.type == type && players)
            tutorial_signal_event(game, t.event);

    int32_t& used = g::Planet_BuildingSlotsUsed(m, planet);
    int32_t& count = g::Planet_BuildingCount(m, planet);
    int slot = 1;
    if (count < used) {
        auto& list = game.buildings[static_cast<std::size_t>(planet)];
        while (slot <= used && list.at(static_cast<std::size_t>(slot)).type() != 0)
            slot++;
    } else {
        if (g::Planet_BuildingSlotsAlloc(m, planet) <= used)
            planet_buildings_resize(game, planet, g::Planet_BuildingSlotsAlloc(m, planet) + 0x14);
        slot = ++used;
    }
    if (slot <= used) {
        count++;
        BuildingRecord& b = game.buildings[static_cast<std::size_t>(planet)].at(static_cast<std::size_t>(slot));
        b.raw[0] = static_cast<uint8_t>(type);
        b.set<int32_t>(4, g::BuildingType_HitPoints(m, type) * damage_percent / 100);
        b.raw[0x19] &= 0x9d;
        const uint8_t owner = g::Planet_Owner(m, planet);
        b.raw[1] = owner;
        const int time = g::BuildingType_BuildTime(m, type) * 50;
        int16_t left = static_cast<int16_t>(time);
        if (g::Empire_Race(m, owner) == 4)
            left = static_cast<int16_t>(ftol(static_cast<double>(time) / 1.5));
        b.set<int16_t>(8, built ? int16_t{0} : left);
        b.raw[10] = static_cast<uint8_t>(planet);
        b.set<float>(0xc, x);
        b.set<float>(0x10, y);
        b.raw[0x18] = 100;
        const uint8_t t = b.raw[0];
        bool done = false;
        if (t == 0x35) {
            if (has_info_tag(game, planet, 0x619)) {
                b.raw[0x18] = 0;
                done = true;
            } else if (has_info_tag(game, planet, 0x5fb)) {
                b.raw[0x18] = static_cast<uint8_t>(story_get_var(m, 0x5fb));
                done = true;
            }
        }
        if (!done && t > 0x12) {
            if (t < 0x17 && has_info_tag(game, planet, 0x60f))
                b.raw[0x18] = static_cast<uint8_t>(story_get_var(m, 0x60f));
            else if (t < 0x17 && has_info_tag(game, planet, 0x669))
                b.raw[0x18] = 0x78;
        }
        if (b.raw[0] > 0x12 && b.raw[0] < 0x17 && has_info_tag(game, planet, static_cast<int16_t>(-0x673)))
            b.raw[0x18] = 0;
        if (b.raw[0] == 0x36 && has_info_tag(game, planet, 0x64b))
            b.raw[0x18] = static_cast<uint8_t>(ftol(static_cast<double>(b.raw[0x18]) * 1.33));
        if (b.raw[0] == 0x35 && g::Planet_SurfaceType(m, planet) == 3)
            b.raw[0x18] = static_cast<uint8_t>(ftol(static_cast<double>(b.raw[0x18]) * 1.5));
        if (b.raw[0] == 0x36 && g::Planet_SurfaceType(m, planet) == 4)
            b.raw[0x18] = static_cast<uint8_t>(ftol(static_cast<double>(b.raw[0x18]) * 1.5));
        b.set<int16_t>(0x1c, g::BuildingType_Workers(m, type));
        b.raw[0x19] &= 0xe2;
        b.set<int16_t>(0x1a, g::BuildingType_EnergyUse(m, type));
        b.raw[0x1e] = 0;
        b.raw[0x1f] = 1;
        if (m.at<int32_t>(0x99c008) == 3 && planet == m.at<int32_t>(0x982960) && !m.at<uint8_t>(0x96e40c) &&
            game.building_added) // g_CurrentViewMode, g_UI_AnimInProgress
            game.building_added(slot);
        building_add_turrets(game, type, g::Planet_Owner(m, planet), slot, planet);
    }
    if (built)
        reset_planet_unit_states(game, planet, slot);
    return slot;
}

int place_building_on_planet(Game& game, int planet, int type, bool built, int damage_percent, int x, int y)
{
    // Story 9's accepted offer asks for planet 0 (its bug: the price taken for the empire):
    // the original builds in the unused record 0, reading the memory before the lists.
    if (planet < 1)
        return 0;
    if (!colony_find_building_spot(game, planet, type, x, y))
        return 0;
    return planet_add_building(game, planet, type, built, static_cast<float>(x), static_cast<float>(y), damage_percent);
}

} // namespace ig2
