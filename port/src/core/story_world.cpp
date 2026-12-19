// The story helpers that change the world: story fleets, story planets and story
// messages (story.cpp 0x5d3000-0x5dc000, misc.cpp's Story_NewMessage). Read in the asm.
#include "core/story.h"
#include "core/buildings.h"
#include "core/colonies.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/planets.h"
#include "core/session.h"
#include "core/starmap_sim.h"
#include "core/notify.h"
#include "core/trade.h"
#include "core/ai_daily.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace ig2 {

namespace {

constexpr uint32_t kFleetCount = 0x993a58;   // g_FleetCount
constexpr uint32_t kAutoFleet = 0xba437c;    // g_AutoFleetObjectiveID
constexpr uint32_t kFilledFromTxt = 0xba4378; // g_Story_FleetFilledFromTxt
constexpr uint32_t kLookupFailed = 0xba24c0; // g_Story_LookupFailed
constexpr uint32_t kStoryFleet = 0xb986d0;   // g_StoryFleet: 0x54 each (story, id, design, counts[4][9])
constexpr uint32_t kStoryFleetCount = 0xba42bc;
constexpr uint32_t kStoryBuilding = 0xb83ad8; // g_StoryBuilding: story, planet, type, damage
constexpr uint32_t kStoryBuildingCount = 0xba42d0;
constexpr uint32_t kDifficulty = 0x712668;

// a field of fleet record `fleet` (Game::fleets, 0x80 bytes)
template <class T>
T fleet_field(Game& game, int fleet, int offset)
{
    T v;
    std::memcpy(&v, game.fleet(fleet) + offset, sizeof v);
    return v;
}

uint32_t planet_rec(int planet)
{
    return g::kPlanetRecords + static_cast<uint32_t>(planet) * 0x188;
}

int player(Memory& m)
{
    return m.at<int32_t>(0x6d2c68);
}

int difficulty(Memory& m)
{
    const int d = m.at<int32_t>(kDifficulty);
    if (d < 1 || d > 4)
        throw std::logic_error("story: the difficulty is not 1..4 (GameAssert)");
    return d;
}

// The story id of a fleet.txt or story-building row (0: none) is running.
bool row_story_running(Game& game, int32_t story)
{
    return story == 0 || story_is_running(game, story, false);
}

// Story_GetFleetLevel (0x5d3043): 1 + how many of 2, 4, 6, 9, 12, 15, 19, 24 the
// player's planet count reaches, stopping at the first it does not (at most 9).
int story_fleet_level(Memory& m)
{
    static constexpr int kSteps[8] = {2, 4, 6, 9, 12, 15, 19, 24};
    const int planets = m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4); // g_EmpirePlanetCount
    int level = 1;
    while (level < 9 && kSteps[level - 1] <= planets)
        level++;
    return level;
}


} // namespace

int story_resolve_fleet(Game& game, int id, int mode)
{
    (void)mode; // only whether a failure is logged
    auto& m = game.mem;
    if (id == 0)
        id = -player(m);
    const int count = m.at<int32_t>(kFleetCount);
    int fleet = 0;
    if (id > 0) {
        for (fleet = 1; fleet <= count; fleet++) {
            if (fleet_field<int16_t>(game, fleet, 0x16) == id && game.fleet(fleet)[0x15] != 0xff)
                break;
        }
    }
    if (id < 0) {
        fleet = count + 1;
        int n = 0;
        for (int i = 1; i <= count; i++)
            if (game.fleet(i)[0x15] == -id)
                n++;
        const int pick = game.rng.draw(5, 1, n); // (story.cpp line 0x713)
        n = 0;
        for (int i = 1; i <= count; i++)
            if (game.fleet(i)[0x15] == -id && ++n == pick)
                fleet = i;
    }
    if (fleet > count) // LogCheckError "fSearch" unless mode 1
        fleet = 0;
    return fleet;
}

void story_add_ships(Game& game, int id, int design, int count)
{
    auto& m = game.mem;
    if (m.at<int32_t>(kFilledFromTxt) == id)
        return;
    m.at<int32_t>(kAutoFleet) = 0;
    const int fleet = id < 1 ? -id : story_resolve_fleet(game, id, 0);
    if (fleet < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return;
    }
    const uint8_t* d = unit_design(game, game.fleet(fleet)[0x15], design);
    int16_t kind;
    std::memcpy(&kind, d + 0x16, 2);
    if (kind == 2 || d[0x36] != 0)
        add_unit_to_fleet(game, fleet, design, count);
    else
        for (int i = 0; i < count; i++)
            fleet_add_one_unit(game, fleet, design);
    m.at<int32_t>(kLookupFailed) = 0;
}

void story_add_units(Game& game, int id, int design, int count)
{
    auto& m = game.mem;
    if (m.at<int32_t>(kFilledFromTxt) == id)
        return;
    const int fleet = id < 1 ? -id : story_resolve_fleet(game, id, 0);
    if (fleet < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return;
    }
    add_unit_to_fleet(game, fleet, design, count);
    m.at<int32_t>(kLookupFailed) = 0;
}

void story_check_auto_fleet(Game& game)
{
    auto& m = game.mem;
    const int32_t id = m.at<int32_t>(kAutoFleet);
    if (id != 0) { // LogCheckError "Automatic AddShip"
        story_add_ships(game, id, 3, 1);
        m.at<int32_t>(kAutoFleet) = 0;
    }
}

// Story_FillFleetFromFleetTxt (0x5d41d6)(fleet, story id)
static void story_fill_fleet_from_txt(Game& game, int fleet, int story)
{
    auto& m = game.mem;
    m.at<int32_t>(kFilledFromTxt) = 0;
    const int diff = difficulty(m);
    const int level = story_fleet_level(m);
    bool filled = false;
    for (int i = 0; i < m.at<int32_t>(kStoryFleetCount); i++) {
        const uint32_t r = kStoryFleet + static_cast<uint32_t>(i) * 0x54;
        if (m.at<int32_t>(r + 4) != story || !row_story_running(game, m.at<int32_t>(r)))
            continue;
        int design = m.at<int32_t>(r + 8);
        if (design < 1)
            design = -design;
        else
            design = story_get_or_add_race_design(game, game.fleet(fleet)[0x15], design, 3);
        story_add_ships(game, -fleet, design, m.at<int16_t>(r + 0xa + static_cast<uint32_t>(diff - 1) * 0x12 + static_cast<uint32_t>(level) * 2));
        filled = true;
    }
    if (filled)
        m.at<int32_t>(kFilledFromTxt) = story;
}

// CreateFleet (0x5d7d82)(name, owner, story, x, y, speed): owner 0 only for story
// 0x5e7 (GameAssert); a speed up to 1.0 is a fraction of 100.
static int story_create_fleet(Game& game, const std::string& name, int owner, int story, int x, int y, float speed)
{
    auto& m = game.mem;
    if (owner == 0 && story != 0x5e7)
        throw std::logic_error("CreateFleet: owner 0 (GameAssert)");
    if (!(speed > m.at<float>(0x67e2fc)))
        speed = speed * m.at<float>(0x67e3a0);
    const int fleet = create_new_fleet(game, name, owner, story, static_cast<float>(x), static_cast<float>(y), speed);
    story_fill_fleet_from_txt(game, fleet, story);
    return fleet;
}

bool story_near_player(Game& game, int x, int y, int what)
{
    auto& m = game.mem;
    radar_update_empire_ranges(game);
    const int pl = player(m);
    const float fx = static_cast<float>(x), fy = static_cast<float>(y);
    if (what & 1)
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
            const uint32_t r = planet_rec(p);
            if (m.at<uint8_t>(r + 0x20) != pl || m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(pl) * 2 + r - 0x96f520) < 0)
                continue;
            const double dx = static_cast<float>(static_cast<double>(m.at<float>(r + 0x18)) - fx);
            const double dy = static_cast<float>(static_cast<double>(m.at<float>(r + 0x1c)) - fy);
            const double range = m.at<float>(0x96f290 + static_cast<uint32_t>(pl) * 0x20 +
                                             static_cast<uint32_t>(m.at<uint8_t>(r + 0x6e)) * 4); // the planet's radar
            if (range * range > dx * dx + dy * dy)
                return true;
        }
    if (what & 2)
        for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) { // g_FleetCount
            if (game.fleet(f)[0x15] != pl)
                continue;
            const double dx = static_cast<float>(static_cast<double>(fleet_field<float>(game, f, 0x30)) - fx);
            const double dy = static_cast<float>(static_cast<double>(fleet_field<float>(game, f, 0x34)) - fy);
            const double range = fleet_field<float>(game, f, 0x7c);
            if (range * range > dx * dx + dy * dy)
                return true;
        }
    return false;
}

int story_new_fleet(Game& game, const std::string& name, int owner, int story, float speed, int mode, int data)
{
    auto& m = game.mem;
    story_check_auto_fleet(game);
    m.at<int32_t>(kAutoFleet) = story;
    int x = 0, y = 0;
    const auto rd = [&](uint32_t a) { return m.at<double>(a); }; // .rdata: 1.5, 0.7, 3.141592, 180
    // the point at dist and angle (degrees) from (cx, cy): cos/sin of angle * pi / 180
    const auto place = [&](double cx, double cy, int dist, int angle) {
        const double a = static_cast<double>(angle) * rd(0x67f218) / rd(0x67e6c8);
        x = static_cast<int32_t>(std::cos(a) * static_cast<double>(dist) + cx);
        y = static_cast<int32_t>(std::sin(a) * static_cast<double>(dist) + cy);
        m.at<int32_t>(0xba2494) = x; // g_StoryNewFleet_OffsetX
        m.at<int32_t>(0xba2490) = y; // g_StoryNewFleet_OffsetY
    };
    if (mode < 0) { // around planet -mode, data (20) * 0.7 .. 1.5 out
        if (data == 0)
            data = 0x14;
        const int planet = -mode;
        m.at<int32_t>(0xba2488) = planet; // g_StoryNewFleet_Planet
        const int dist = game.rng.draw(5, static_cast<int32_t>(static_cast<double>(data) * rd(0x67e710)),
                                       static_cast<int32_t>(static_cast<double>(data) * rd(0x67e308))); // (line 0x9fb)
        m.at<int32_t>(0xba2480) = dist; // g_StoryNewFleet_Dist
        const int angle = game.rng.draw(5, 1, 0x168); // (line 0x9fc)
        m.at<int32_t>(0xba2484) = angle; // g_StoryNewFleet_Angle
        place(m.at<float>(planet_rec(planet) + 0x18), m.at<float>(planet_rec(planet) + 0x1c), dist, angle);
    } else if (mode == 1) {
        // around planet data >> 16 (0: the player's), out of the player's radar: its
        // radius plus (data & 0xffff, 20) * 0.7 .. 1.5; up to 1000 tries, the planet
        // given for the first 99
        int far = data & 0xffff;
        if (far == 0)
            far = 0x14;
        int planet_given = static_cast<int>(static_cast<uint32_t>(data) >> 16);
        int tries = 1000, given = 100;
        for (;;) {
            tries--;
            if (--given == 0)
                planet_given = 0;
            const int planet = planet_given != 0 ? planet_given : story_resolve_planet(game, -player(m), 0);
            m.at<int32_t>(0xba2488) = planet;
            const uint32_t r = planet_rec(planet);
            const double radius = m.at<float>(0x96f290 + static_cast<uint32_t>(m.at<uint8_t>(r + 0x20)) * 0x20 +
                                              static_cast<uint32_t>(m.at<uint8_t>(r + 0x6e)) * 4); // g_Empire_RadarRangeByLevel
            const int dist = game.rng.draw(5, static_cast<int32_t>(radius + static_cast<double>(far) * rd(0x67e710)),
                                           static_cast<int32_t>(radius + static_cast<double>(far) * rd(0x67e308))); // (line 0xa0c)
            m.at<int32_t>(0xba2480) = dist;
            const int angle = game.rng.draw(5, 1, 0x168); // (line 0xa0d)
            m.at<int32_t>(0xba2484) = angle;
            place(m.at<float>(r + 0x18), m.at<float>(r + 0x1c), dist, angle);
            if (tries == 0 || !story_near_player(game, x, y, 3))
                break;
        }
    } else if (mode == 2 || mode == 4) {
        if (mode == 2 && data == 0)
            data = story_resolve_planet(game, -owner, 0);
        if (mode == 4 && data == 0)
            throw std::logic_error("Story_NewFleet: mode 4 without a fleet (GameAssert)");
        m.at<int32_t>(0xba2484) = 0; // g_StoryNewFleet_Angle
        m.at<int32_t>(0xba2480) = 0; // g_StoryNewFleet_Dist
        m.at<int32_t>(0xba2488) = data; // g_StoryNewFleet_Planet
        const float fx = mode == 2 ? m.at<float>(planet_rec(data) + 0x18) : fleet_field<float>(game, data, 0x30);
        const float fy = mode == 2 ? m.at<float>(planet_rec(data) + 0x1c) : fleet_field<float>(game, data, 0x34);
        x = static_cast<int32_t>(fx);
        y = static_cast<int32_t>(fy);
        m.at<int32_t>(0xba2494) = x; // g_StoryNewFleet_OffsetX
        m.at<int32_t>(0xba2490) = y; // g_StoryNewFleet_OffsetY
    } else if (mode == 3) { // 350 out from (0, 0) at a random angle
        m.at<int32_t>(0xba2480) = 0x15e;
        const int angle = game.rng.draw(5, 0, 0x167); // (line 0xa24)
        m.at<int32_t>(0xba2484) = angle;
        place(0.0, 0.0, 0x15e, angle);
    }
    // other modes: at (0, 0)
    return story_create_fleet(game, name, owner, story, x, y, speed);
}

bool story_fleet_idle(Game& game, int id)
{
    auto& m = game.mem;
    const int fleet = id < 1 ? -id : story_resolve_fleet(game, id, 0);
    m.at<int32_t>(kLookupFailed) = fleet == 0;
    return fleet != 0 && fleet_field<int16_t>(game, fleet, 0x40) == 0;
}

bool story_fleet_to_planet(Game& game, int fleet_id, int planet_id)
{
    auto& m = game.mem;
    const int fleet = story_resolve_fleet(game, fleet_id, 0);
    const int planet = story_resolve_planet(game, planet_id, 0);
    if (fleet < 1 || planet < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return false;
    }
    fleet_set_order(game, fleet, 2, 1, std::bit_cast<uint32_t>(static_cast<float>(planet)), 0);
    m.at<int32_t>(kLookupFailed) = 0;
    return true;
}

bool story_fleet_to_fleet(Game& game, int fleet_id, int target_id)
{
    auto& m = game.mem;
    const int fleet = story_resolve_fleet(game, fleet_id, 0);
    const int target = story_resolve_fleet(game, target_id, 0);
    if (fleet < 1 || target < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return false;
    }
    fleet_set_order(game, fleet, 2, 2, std::bit_cast<uint32_t>(static_cast<float>(target)), 0);
    m.at<int32_t>(kLookupFailed) = 0;
    return true;
}

bool story_delete_fleet(Game& game, int id)
{
    auto& m = game.mem;
    const int fleet = id < 0 ? -id : story_resolve_fleet(game, id, 0);
    const bool failed = fleet < 1;
    if (!failed)
        fleet_delete(game, fleet);
    m.at<int32_t>(kLookupFailed) = failed;
    return !failed;
}

void story_set_planet_owner(Game& game, int planet, int owner, int race)
{
    auto& m = game.mem;
    const uint32_t p = planet_rec(planet);
    if (race == -1)
        race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(owner)); // g_Empire_Race
    if (m.at<uint8_t>(p + 0x20) == 0) {
        planet_colonize(game, planet, owner, race, 1, false, 0, 0);
    } else {
        planet_change_owner(game, planet, owner);
        if (race != 0)
            m.at<uint8_t>(p + 0x21) = static_cast<uint8_t>(race);
    }
}

void story_fill_planet_from_txt(Game& game, int id)
{
    auto& m = game.mem;
    const int planet = story_resolve_planet(game, id, 0);
    if (planet == 0)
        return;
    const int diff = difficulty(m);
    for (int i = 0; i < m.at<int32_t>(kStoryFleetCount); i++) {
        const uint32_t r = kStoryFleet + static_cast<uint32_t>(i) * 0x54;
        if (m.at<int32_t>(r + 4) != -id || !row_story_running(game, m.at<int32_t>(r)))
            continue;
        int design = m.at<int32_t>(r + 8);
        if (design < 1)
            design = -design;
        else
            design = story_get_or_add_race_design(game, m.at<uint8_t>(planet_rec(planet) + 0x20), design, 1);
        // always the second level's count
        add_unit_to_fleet(game, -planet, design, m.at<int16_t>(r + 0xe + static_cast<uint32_t>(diff - 1) * 0x12));
    }
}

void story_place_starting_buildings(Game& game, int id)
{
    auto& m = game.mem;
    const int planet = story_resolve_planet(game, id, 0);
    if (planet == 0)
        return;
    int population = 3000;
    for (int i = 0; i < m.at<int32_t>(kStoryBuildingCount); i++) {
        const uint32_t r = kStoryBuilding + static_cast<uint32_t>(i) * 0x10;
        if (m.at<int32_t>(r + 4) != id || !row_story_running(game, m.at<int32_t>(r)))
            continue;
        const int type = m.at<int32_t>(r + 8);
        place_building_on_planet(game, planet, type, true, m.at<int32_t>(r + 0xc), -1, -1);
        population += m.at<int32_t>(0x6a2298 + static_cast<uint32_t>(type) * 0x24); // g_BuildingType_Workers
    }
    m.at<int32_t>(planet_rec(planet) + 0x28) = population + game.rng.draw(5, -200, 1300); // (line 0x611)
}

void story_set_diplomatic_state(Game& game, int a, int b, int change)
{
    int16_t& v = game.mem.at<int16_t>(0x9fc154 + static_cast<uint32_t>(a) * 0x26 + static_cast<uint32_t>(b) * 0x2d2);
    v = static_cast<int16_t>(v + change * 100); // g_DiplomacyMatrix_ScriptAdjust
}

bool story_fleet_leave(Game& game, int id)
{
    auto& m = game.mem;
    const int fleet = id < 0 ? -id : story_resolve_fleet(game, id, 0);
    if (fleet < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return false;
    }
    uint8_t* f = game.fleet(fleet);
    int16_t order;
    std::memcpy(&order, f + 0x40, 2);
    if (!((f[0x18] >> 1) & 1) || order == 0) {
        f[0x18] |= 2;
        int dx = (game.rng.draw(5, 0, 1) * 2 - 1) * 300; // (line 0xa8e)
        int dy = game.rng.draw(5, -300, 300);            // (line 0xa8f)
        if (game.rng.draw(5, 0, 1) != 0)                 // (line 0xa90)
            std::swap(dx, dy);
        // the middle of the player's known planets (ftol'd float sums)
        int sx = 0, sy = 0, n = 0;
        const int pl = player(m);
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
            const uint32_t r = planet_rec(p);
            if (m.at<uint8_t>(r + 0x20) != pl || m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(pl) * 2 + static_cast<uint32_t>(p) * 0x188) < 0)
                continue;
            n++;
            sx = static_cast<int32_t>(static_cast<double>(static_cast<float>(sx)) + m.at<float>(r + 0x18));
            sy = static_cast<int32_t>(static_cast<double>(static_cast<float>(sy)) + m.at<float>(r + 0x1c));
        }
        if (n == 0)
            sx = sy = 0;
        else {
            sx /= n;
            sy /= n;
        }
        // away from them: the sign of each step against which side the fleet is on
        const bool west = static_cast<double>(static_cast<float>(sx)) - fleet_field<float>(game, fleet, 0x30) < 50.0;
        if (west != (dx >= 0))
            dx = -dx;
        const bool north = static_cast<double>(static_cast<float>(sy)) - fleet_field<float>(game, fleet, 0x34) < 50.0;
        if (north != (dy >= 0))
            dy = -dy;
        fleet_set_order(game, fleet, 1, 0, std::bit_cast<uint32_t>(static_cast<float>(dx)),
                        std::bit_cast<uint32_t>(static_cast<float>(dy)));
    }
    m.at<int32_t>(kLookupFailed) = 0;
    return true;
}

int story_find_nearest_empire_planet(Game& game, int x, int y)
{
    auto& m = game.mem;
    int best = 0, best_d = 0;
    const auto dist = [&](int p) {
        const uint32_t r = planet_rec(p);
        const int dx = static_cast<int32_t>(static_cast<double>(static_cast<float>(x)) - m.at<float>(r + 0x18));
        const int dy = static_cast<int32_t>(static_cast<double>(static_cast<float>(y)) - m.at<float>(r + 0x1c));
        return dx * dx + dy * dy;
    };
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const int owner = m.at<uint8_t>(planet_rec(p) + 0x20);
        if (owner == 0 || owner == player(m) || owner > 8)
            continue;
        if (best != 0 && dist(p) >= best_d)
            continue; // "not taking"
        best = p;
        best_d = dist(p);
    }
    m.at<int32_t>(0xb84d98) = best; // g_NearestEmpirePlanetID
    return best == 0 ? 0 : m.at<uint8_t>(planet_rec(best) + 0x20);
}

void story_new_message(Game& game, int id, int days)
{
    auto& m = game.mem;
    set_game_speed(game, 1, false); // ResumeNormalGameSpeed
    const int count = m.at<int32_t>(0x9e09a8); // g_StoryMsg_Count
    if (count >= 100) // "Message Limit Exceeded"
        return;
    m.at<uint8_t>(0x9e09a4) = 1;      // g_MessageUI_MessageTextPtr
    m.at<int32_t>(0x9f8c18) = count;  // g_StoryMsg_NewIndex
    const int32_t clock = m.at<int32_t>(0x993a14);
    m.at<int32_t>(0x9e09a0) = days != 0 ? clock + days * 50 : 0; // g_MessageUI_MessageTimestamp
    const uint32_t r = 0x9dd468 + static_cast<uint32_t>(count) * 0x88;
    for (uint32_t k = 0; k < 5; k++)
        std::memcpy(&m.at<char>(r + 0x24 + k * 0x14), "#=#", 4);
    m.at<int32_t>(r) = id;
    m.at<int32_t>(r + 8) = m.at<int32_t>(0x9e09a0);
    m.at<uint8_t>(r + 4) = 0;
    m.at<uint8_t>(r + 5) = 0;
    m.at<int32_t>(r + 0xc) = clock;
    m.at<int32_t>(0x9f601c + static_cast<uint32_t>(count) * 4) = 0; // g_StoryMsg_SenderEmpire
    m.at<int32_t>(0x9e09a8) = count + 1;
    const int n = m.at<int32_t>(0x9f3abc); // g_MsgIndex_Count
    int k = 0;
    while (k < n && m.at<int32_t>(0x9e3100 + static_cast<uint32_t>(k) * 0x44) != id)
        k++;
    const uint32_t e = 0x9e3100 + static_cast<uint32_t>(k) * 0x44;
    if (m.at<uint8_t>(e + 5) != 0 && m.at<int32_t>(0x99c008) != 10) // automatic: the messages screen
        m.at<int32_t>(0x98fd50) = 10;
    // "Unknown message number" is only logged
}

void story_set_message_param(Game& game, int k, uint32_t text)
{
    auto& m = game.mem;
    if (k > 5) // "Alias Limit Exceeded"
        return;
    const uint32_t dst = 0x9dd478 + static_cast<uint32_t>(m.at<int32_t>(0x9f8c18)) * 0x88 + static_cast<uint32_t>(k) * 0x14;
    const std::size_t len = std::strlen(&m.at<char>(text)) + 1; // unbounded, as in the original
    std::memmove(&m.at<char>(dst), &m.at<char>(text), len);
}

void story_set_message_param(Game& game, int k, const std::string& text)
{
    auto& m = game.mem;
    if (k > 5)
        return;
    const uint32_t dst = 0x9dd478 + static_cast<uint32_t>(m.at<int32_t>(0x9f8c18)) * 0x88 + static_cast<uint32_t>(k) * 0x14;
    std::memcpy(&m.at<char>(dst), text.c_str(), text.size() + 1);
}

int story_pick_empire(Game& game, int a, int b, int c)
{
    auto& m = game.mem;
    const int pl = player(m);
    int e = game.rng.draw(5, 1, 8); // (line 0xfe1)
    const auto taken = [&](int x) {
        return x == a || x == b || x == c || x == pl || m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(x)) == 0; // g_EmpireActiveFlags
    };
    int tries = 10;
    while ((taken(e) || m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(e + pl * 0x13)) == 0) && --tries != 0)
        e = (e & 7) + 1; // g_EmpireDiscoveryMatrix: met ones first
    if (tries == 0) {
        tries = 10;
        while (taken(e) && --tries != 0)
            e = (e & 7) + 1;
    }
    if (tries == 0)
        throw std::runtime_error("SetEventStatus: no empire (check cnt, story.cpp line 0xfeb)");
    return e;
}

int story_player_firepower(Game& game)
{
    auto& m = game.mem;
    const int pl = player(m);
    int total = 0;
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        const uint8_t* u = game.fleet_unit(i);
        int16_t fleet, d;
        std::memcpy(&fleet, u, 2);
        std::memcpy(&d, u + 2, 2);
        if (d != 0x7fff && game.fleet(fleet)[0x15] == pl) {
            int32_t fp;
            std::memcpy(&fp, unit_design(game, pl, d) + 0x2c, 4);
            total += fp;
        }
    }
    return total;
}

void story_set_event_param(Game& game, int k, int value)
{
    story_set_message_param(game, k, std::to_string(value)); // _itoa
}

namespace {

// String_FormatV for the objectives' lines: %s takes the next argument, %d too (the
// callers pass texts), %% a percent sign
std::string format_info(const std::string& fmt, const std::vector<std::string>& args)
{
    std::string out;
    std::size_t next = 0;
    for (std::size_t i = 0; i < fmt.size(); i++) {
        if (fmt[i] != '%' || i + 1 >= fmt.size()) {
            out += fmt[i];
            continue;
        }
        const char c = fmt[++i];
        if (c == '%')
            out += '%';
        else if (c == 's' || c == 'd' || c == 'i')
            out += next < args.size() ? args[next++] : std::string();
        else
            out += std::string("%") + c;
    }
    return out;
}

void game_info_add(Game& game, int id, const std::vector<std::string>& args, int value)
{
    const auto& texts = game.game_info_texts;
    const int n = game.mem.at<int32_t>(0xa9d464); // g_NumGameInfoEntries
    int index = 0;
    while (index < n && texts.at(static_cast<std::size_t>(index)).first != id)
        index++;
    if (index >= n)
        return; // LogError "GameInfo azon not found: %d"
    for (const auto& e : game.game_info_active)
        if (e.id == index)
            return; // GameLog "Multiple GameInfo azon: %d"
    if (static_cast<int>(game.game_info_active.size()) >= game.mem.at<int32_t>(0xa9d470))
        throw std::runtime_error("GameInfoMut < GameInfoAlloc");
    const std::string& tmpl = texts.at(static_cast<std::size_t>(index)).second;
    Game::GameInfoActive e;
    e.id = index;
    e.value = value == 0 ? 1 : value;
    e.text = string_create_localized(game, args.empty() ? tmpl : format_info(tmpl, args));
    game.game_info_active.push_back(e);
    game.mem.at<int32_t>(0xa9d46c) = static_cast<int32_t>(game.game_info_active.size()); // g_GameInfo_ActiveCount
}

void game_info_remove_(Game& game, int id)
{
    auto& a = game.game_info_active;
    for (std::size_t i = 0; i < a.size(); i++)
        if (game.game_info_texts.at(static_cast<std::size_t>(a[i].id)).first == id) {
            a.erase(a.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    game.mem.at<int32_t>(0xa9d46c) = static_cast<int32_t>(a.size());
}

bool end_action_has(const Memory& m, int type, int data, int story)
{
    for (int i = 0; i < m.at<int32_t>(0xba4374); i++) { // g_StoryEndAction_Count
        const uint32_t e = 0xba3414 + static_cast<uint32_t>(i) * 0xc;
        if (m.at<int32_t>(e) == type && m.at<int32_t>(e + 4) == data && (story < 0 || m.at<int32_t>(e + 8) == story))
            return true;
    }
    return false;
}

} // namespace

void story_update_objective(Game& game, int id, const std::vector<std::string>& args, int value, int story)
{
    if (story == -1)
        story = id / 10;
    game_info_add(game, id, args, value);
    if (story != 0 && !end_action_has(game.mem, 4, id, story))
        story_add_end_action(game, 4, id, story);
}

void story_highlight_objective(Game& game, int id)
{
    auto& m = game.mem;
    for (int i = 0; i < m.at<int32_t>(0xba4374); i++) {
        const uint32_t e = 0xba3414 + static_cast<uint32_t>(i) * 0xc;
        if (m.at<int32_t>(e) == 4 && m.at<int32_t>(e + 4) == id)
            m.at<int32_t>(e) = m.at<int32_t>(e + 4) = m.at<int32_t>(e + 8) = 0;
    }
    game_info_remove_(game, id);
}

void story_unhide_planet(Game& game, int id)
{
    auto& m = game.mem;
    const int planet = id < 1 ? -id : story_resolve_planet(game, id, 0);
    m.at<int32_t>(kLookupFailed) = planet < 1 ? 1 : 0;
    if (planet < 1)
        return;
    for (int e = 1; e < 0x13; e++) {
        int16_t& k = m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(e) * 2 + static_cast<uint32_t>(planet) * 0x188);
        if (k < 0)
            k = 0;
    }
}

void planet_add_info_tag(Game& game, int planet, int tag, bool again)
{
    auto& m = game.mem;
    const uint32_t tags = 0x96f688 + static_cast<uint32_t>(planet) * 0x188; // g_Planet_InfoTags (slots 1..5)
    if (!again)
        for (int k = 1; k < 6; k++)
            if (m.at<int16_t>(tags + static_cast<uint32_t>(k) * 2) == tag)
                return;
    int k = 1;
    while (k < 6 && m.at<int16_t>(tags + static_cast<uint32_t>(k) * 2) != 0)
        k++;
    if (k >= 6)
        return; // LogError "BolygoInfoAdd overflow"
    m.at<int16_t>(tags + static_cast<uint32_t>(k) * 2) = static_cast<int16_t>(tag);
    const int n = m.at<int32_t>(0x99ec3c); // g_InfoStr_Count
    int i = 0;
    while (i < n && m.at<int16_t>(0x996c90 + static_cast<uint32_t>(i) * 0xc) != tag)
        i++;
    if (i >= n)
        i = 0;
    if (i != 0 && m.at<uint8_t>(0x996c98 + static_cast<uint32_t>(i) * 0xc) != 0) // g_InfoStr_Blinks
        m.at<uint8_t>(0x96f5da + static_cast<uint32_t>(planet) * 0x188)++;     // g_Planet_BlinkCount
}

void story_fail_objective(Game& game, int id, int story)
{
    auto& m = game.mem;
    const int planet = id < 1 ? -id : story_resolve_planet(game, id, 0);
    if (story == -1)
        story = id / 10;
    if (planet < 1) {
        m.at<int32_t>(kLookupFailed) = 1;
        return;
    }
    m.at<int32_t>(kLookupFailed) = 0;
    story_unhide_planet(game, -planet);
    const int pl = player(m);
    const int owner = m.at<uint8_t>(planet_rec(planet) + 0x20);
    uint8_t& met = m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(owner + pl * 0x13)); // g_EmpireDiscoveryMatrix
    if (owner != 0 && owner != pl && met == 0) {
        diplomacy_on_empire_met(game, owner, true);
        met = 1;
    }
    int16_t& k = m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(pl) * 2 + static_cast<uint32_t>(planet) * 0x188);
    if (k < 1)
        k = 1;
    if (id > 0) {
        const int n = m.at<int32_t>(0x99ec3c);
        int i = 0;
        while (i < n && m.at<int16_t>(0x996c90 + static_cast<uint32_t>(i) * 0xc) != -id)
            i++;
        if (i < n && i != 0) // InfoStr_FindIndex; 0: LogError "InfoString identifier missing"
            planet_add_info_tag(game, planet, -id, true);
    }
    if (story != 0)
        story_add_end_action(game, 2, (id & 0xffff) | planet << 16, story);
}

int story_find_building(Game& game, int planet, int type)
{
    auto& m = game.mem;
    int seen = 0, found = 0;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        if (planet != 0 && planet != p)
            continue;
        const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); // g_Planet_BuildingSlotsUsed
        for (int s = 1; s <= used; s++) {
            const BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(s));
            if (b.type() != 0 && b.get<int16_t>(8) == 0 && (type == 0 || type == b.type())) {
                if (game.rng.draw(5, 0, seen) == 0) // (line 0x8b5)
                    found = s;
                seen++;
            }
        }
    }
    return found;
}

void story_remove_messages(Game& game, int id)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0x9e09a8); // g_StoryMsg_Count
    for (int i = 0; i < count; i++) {
        if (m.at<int32_t>(0x9dd468 + static_cast<uint32_t>(i) * 0x88) != id)
            continue;
        for (int j = i; j < count - 1; j++) {
            const uint32_t uj = static_cast<uint32_t>(j);
            std::memmove(&m.at<uint8_t>(0x9dd468 + uj * 0x88), &m.at<uint8_t>(0x9dd468 + (uj + 1) * 0x88), 0x88);
            m.at<int32_t>(0x9f601c + uj * 4) = m.at<int32_t>(0x9f601c + (uj + 1) * 4); // g_StoryMsg_SenderEmpire
            std::memmove(&m.at<uint8_t>(0x9f3d28 + uj * 0x54), &m.at<uint8_t>(0x9f3d28 + (uj + 1) * 0x54), 0x54);
        }
        count--;
        break; // (the loop's index is left past the end: only the first goes)
    }
}

int story_find_design_in_fleets(Game& game, int empire, int design)
{
    auto& m = game.mem;
    int d = design;
    if (design >= 0x29) { // a story design: the one whose +0x80 is it, from 40 on
        const int num = m.at<int32_t>(0x9828f0 + static_cast<uint32_t>(empire) * 4); // g_EmpireNumUnitDesigns
        d = 0x28;
        while (d <= num) {
            int32_t story;
            std::memcpy(&story, unit_design(game, empire, d) + 0x80, 4);
            if (story == design)
                break;
            d++;
        }
        if (d > num)
            return 0;
    }
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        const uint8_t* u = game.fleet_unit(i);
        int16_t fleet, ud;
        std::memcpy(&fleet, u, 2);
        std::memcpy(&ud, u + 2, 2);
        if (ud == d && game.fleet(fleet)[0x15] == empire)
            return fleet;
    }
    return 0;
}

void story_release_fleet(Game& game, int id)
{
    if (const int f = story_resolve_fleet(game, id, 0); f != 0) {
        const int16_t zero = 0;
        std::memcpy(game.fleet(f) + 0x16, &zero, 2);
    }
}

void game_info_remove(Game& game, int id)
{
    game_info_remove_(game, id);
}

void planet_remove_info_tag(Game& game, int planet, int tag, bool quiet)
{
    auto& m = game.mem;
    (void)quiet; // (else GameLog "BolygoInfoRemove failed")
    const uint32_t tags = 0x96f688 + static_cast<uint32_t>(planet) * 0x188;
    int k = 1;
    while (k < 6 && m.at<int16_t>(tags + static_cast<uint32_t>(k) * 2) != tag)
        k++;
    if (k >= 6)
        return;
    m.at<int16_t>(tags + static_cast<uint32_t>(k) * 2) = 0;
    const int n = m.at<int32_t>(0x99ec3c); // g_InfoStr_Count
    int i = 0;
    while (i < n && m.at<int16_t>(0x996c90 + static_cast<uint32_t>(i) * 0xc) != tag)
        i++;
    if (i >= n)
        i = 0;
    uint8_t& blink = m.at<uint8_t>(0x96f5da + static_cast<uint32_t>(planet) * 0x188); // g_Planet_BlinkCount
    if (i != 0 && m.at<uint8_t>(0x996c98 + static_cast<uint32_t>(i) * 0xc) != 0 && blink != 0)
        blink--;
}

void planet_cure_virus(Game& game, int planet)
{
    auto& m = game.mem;
    planet_remove_info_tag(game, planet, 100, true); // (only when there)
    if (m.at<int32_t>(0xba13c8) == 0)                // g_StoryManager_HasVirus
        throw std::logic_error("Planet_CureVirus: StoryAdat_VanVirus (assert, routines.cpp 0xe0b)");
    const uint32_t rec = 0x96f520 + static_cast<uint32_t>(planet) * 0x188;
    const uint8_t owner = m.at<uint8_t>(rec + 0x20);
    const int fleets = m.at<int32_t>(0x993a58); // g_FleetCount
    for (int f = 1; f <= fleets; f++) {
        uint8_t* F = game.fleet(f);
        if (F[0x15] != owner || !(F[0x52] & 4))
            continue;
        float fx, fy;
        std::memcpy(&fx, F + 0x30, 4);
        std::memcpy(&fy, F + 0x34, 4);
        const int dx = static_cast<int>(fx - m.at<float>(rec + 0x18));
        const int dy = static_cast<int>(fy - m.at<float>(rec + 0x1c));
        if (dy * dy + dx * dx < 100)
            F[0x52] &= 0xfb;
    }
    const int maxp = m.at<int32_t>(0x6d2cf4);
    for (int p = 1; p <= maxp; p++)
        if (m.at<int16_t>(0x96f5d8 + static_cast<uint32_t>(p) * 0x188) > 0) // g_Planet_VirusTime
            return;
    for (int f = 1; f <= fleets; f++)
        if (game.fleet(f)[0x52] & 4)
            return;
    m.at<int32_t>(0xba13c8) = 0;
    for (int p = 1; p <= maxp; p++)
        planet_remove_info_tag(game, p, 0x65, false);
}

void story_remove_message(Game& game, int id)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0x9e09a8); // g_StoryMsg_Count
    int i = count; // (from the record past the last)
    while (i >= 0 && m.at<int32_t>(0x9dd468 + static_cast<uint32_t>(i) * 0x88) != id)
        i--;
    if (i < 0 || m.at<uint8_t>(0x9dd46c + static_cast<uint32_t>(i) * 0x88) != 0) // g_StoryMsg_Done
        return;
    count--;
    for (int j = i; j < count; j++) {
        const uint32_t uj = static_cast<uint32_t>(j);
        std::memmove(&m.at<uint8_t>(0x9dd468 + uj * 0x88), &m.at<uint8_t>(0x9dd468 + (uj + 1) * 0x88), 0x88);
        std::memmove(&m.at<uint8_t>(0x9f3d28 + uj * 0x54), &m.at<uint8_t>(0x9f3d28 + (uj + 1) * 0x54), 0x54);
        m.at<int32_t>(0x9f601c + uj * 4) = m.at<int32_t>(0x9f601c + (uj + 1) * 4);
    }
}

void story_give_rivals_fleets(Game& game, int count)
{
    auto& m = game.mem;
    for (int e = 1; e < 9; e++) {
        if (m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) == 0 || e == player(m)) // g_EmpireActiveFlags
            continue;
        const int p = story_resolve_planet(game, -e, 1);
        if (p == 0)
            continue;
        const int fleet = story_new_fleet(game, "", e, 0, 0.0f, 2, p);
        const int16_t want = m.at<int16_t>(0x9fbbd6 + static_cast<uint32_t>(e) * 0x32); // g_AI_DesignTarget_Primary[e][13]
        story_add_ships(game, -fleet, want < 1 ? 4 : want, count);
    }
}

int story_take_story_units(Game& game, int story, int empire)
{
    auto& m = game.mem;
    const auto design_story = [&](int owner_fleet, int design) {
        int32_t v;
        std::memcpy(&v, unit_design(game, game.fleet(owner_fleet)[0x15], design) + 0x80, 4);
        return v;
    };
    int fleet = 0;
    const auto new_fleet_at = [&](int from) {
        if (fleet != 0)
            return;
        fleet = story_new_fleet(game, "", empire, 0, 0.0f, -1, 0);
        std::memcpy(game.fleet(fleet) + 0x30, game.fleet(from) + 0x30, 8);
    };
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        int16_t owner, design;
        std::memcpy(&owner, game.fleet_unit(i), 2);
        std::memcpy(&design, game.fleet_unit(i) + 2, 2);
        if (design == 0x7fff || design_story(owner, design) / 10 != story || game.fleet(owner)[0x15] == empire)
            continue;
        const int32_t id = design_story(owner, design);
        m.at<int32_t>(0xba1384) = owner; // g_StoryActiveScriptID
        new_fleet_at(owner);
        fleet_remove_unit(game, i);
        fleet_add_one_unit(game, fleet, story_get_or_add_race_design(game, empire, id, 3));
    }
    for (int k = 1; k <= m.at<int32_t>(0x96df60); k++) { // g_TankStackCount
        const uint32_t t = 0x999fa0 + static_cast<uint32_t>(k) * 8; // g_TankStacks_Owner, _Design, _Count
        const int16_t owner = m.at<int16_t>(t), design = m.at<int16_t>(t + 2);
        if (design == 0x7fff || owner < 1 || design_story(owner, design) / 10 != story || game.fleet(owner)[0x15] == empire)
            continue;
        const int32_t id = design_story(owner, design);
        const int32_t n = m.at<int32_t>(t + 4);
        new_fleet_at(owner);
        tanks_delete(game, owner, design, n);
        add_unit_to_fleet(game, fleet, story_get_or_add_race_design(game, empire, id, 3), n);
    }
    return fleet;
}

} // namespace ig2
