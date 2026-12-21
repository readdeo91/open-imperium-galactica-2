// The helpers of the story scripts (core/story_lib.h).
#include "core/story_lib.h"

#include "core/espionage.h"
#include "core/planets.h"
#include "core/empires.h"
#include "core/grwar.h"
#include "core/story_globals.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"
#include "core/colonies.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/endgame.h"
#include "core/notify.h"
#include "core/ai_daily.h"
#include "core/buildings.h"
#include "core/grwar.h"
#include "core/session.h"
#include <cmath>
#include <bit>
#include "core/fleets.h"
#include "core/starmap_sim.h"
#include "core/tutorial.h"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include <stdexcept>
#include <string>


namespace ig2 {

// the trigger flags (g_StoryTrig_*)
bool trig(const Memory& m, uint32_t addr)
{
    return m.at<uint8_t>(addr) != 0;
}

// special event 0x19 (a design's ship lost): the story id (+0x80) of design data 2 of
// the owner of fleet data 1
int32_t special_design_story(Game& game)
{
    auto& m = game.mem;
    const int owner = game.fleet(m.at<int32_t>(0xba4234))[0x15];
    int32_t v;
    std::memcpy(&v, unit_design(game, owner, m.at<int32_t>(0xba4238)) + 0x80, 4);
    return v;
}

// g_StoryTrig_TimerExpired for timer id
bool timer_expired(const Memory& m, int32_t id)
{
    return trig(m, kTrigTimer) && m.at<int32_t>(0xb97a40) == id; // g_StoryTrig_TimerID
}

int32_t race(const Memory& m)
{
    return m.at<int32_t>(0x712664); // g_SelectedRaceIndex (1-based)
}

int32_t player(const Memory& m)
{
    return m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
}

// Story_SpaceBattleEnded_Empire (0x6420e0): which side (1..3) of the battle that just
// ended was the empire's; 0 for none or no battle
int space_battle_ended_empire(const Memory& m, int32_t empire)
{
    if (!trig(m, kTrigSpaceBattleEnded))
        return 0;
    const uint32_t o = m.at<uint32_t>(0xba426c); // g_StoryActiveObjectPtr
    if (m.at<int32_t>(o + 0x18) == empire)
        return 1;
    if (m.at<int32_t>(o + 0x48) == empire)
        return 2;
    if (m.at<int32_t>(0xba1378) > 2 && m.at<int32_t>(o + 0x78) == empire) // g_StoryActiveObjectType
        return 3;
    return 0;
}

// the side (1..) of the space battle that just ended with a fleet of story id `id`
// (StoryScript_23's inline form of GetMissionCounter 0x5d32b3: with fewer than 3
// sides the first two are looked at)
int battle_side_of_story(const Memory& m, int32_t id)
{
    if (!trig(m, kTrigSpaceBattleEnded))
        return 0;
    const uint32_t o = m.at<uint32_t>(0xba426c); // g_StoryActiveObjectPtr
    const int n = m.at<int32_t>(0xba1378);       // g_StoryActiveObjectType
    if (n < 3) {
        if (m.at<int32_t>(o + 0x24) == id)
            return 1;
        return m.at<int32_t>(o + 0x54) == id ? 2 : 0;
    }
    for (int i = 0; i < n; i++)
        if (m.at<int32_t>(o + 0x24 + static_cast<uint32_t>(i) * 0x30) == id)
            return i + 1;
    return 0;
}

// StoryScript_23's flight: the fleet steps away from (ox, oy) by its distance from it,
// plus 30 at the angle of that step turned by rand(5, -50, 50) degrees (line `line`)
void flee_from(Game& game, int fleet, float ox, float oy, int line)
{
    auto& m = game.mem;
    const auto rd = [&](uint32_t a) { return m.at<double>(a); };
    uint8_t* f = game.fleet(fleet);
    float fx, fy;
    std::memcpy(&fx, f + 0x30, 4);
    std::memcpy(&fy, f + 0x34, 4);
    float dx = static_cast<float>(static_cast<double>(fx) - ox);
    const float dy = static_cast<float>(static_cast<double>(fy) - oy);
    float dist = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
    if (dist < rd(0x67e488)) { // 0.1
        dx = std::bit_cast<float>(0x3d4ccccdu);
        dist = std::bit_cast<float>(0x3dcccccdu);
    }
    if (dx > dist)
        dx = dist;
    if (-dist > dx)
        dx = -dist;
    float angle = static_cast<float>(std::acos(static_cast<double>(dx) / dist));
    if (dy < m.at<float>(0x67e320)) // 0
        angle = static_cast<float>(rd(0x67e480) - angle); // 6.283
    const int r = game.rng.draw(5, -50, 50);
    (void)line;
    angle = static_cast<float>(static_cast<double>(r) * rd(0x67e490) / rd(0x67e6c8) + angle); // 3.1415, 180
    const float y = static_cast<float>(std::sin(static_cast<double>(angle)) * rd(0x67e560) + // 30
                                       (static_cast<double>(dy) + fy));
    const float x = static_cast<float>(std::cos(static_cast<double>(angle)) * rd(0x67e560) +
                                       (static_cast<double>(dx) + fx));
    fleet_set_order(game, fleet, 1, 0, std::bit_cast<uint32_t>(x), std::bit_cast<uint32_t>(y));
}

// Planet_DistanceToEmpire (0x5d985a): the nearest of empire's planets the player knows
// to planet p (empire -1: the player), 1000000 when none; planets 1 .. g_MaxPlanets - 1
int planet_distance_to_empire(Memory& m, int p, int empire)
{
    if (empire == -1)
        empire = player(m);
    int best = 1000000;
    const auto rec = [](int q) { return g::kPlanetRecords + static_cast<uint32_t>(q) * 0x188; };
    for (int q = 1; q < m.at<int32_t>(0x6d2cf4); q++) {
        if (m.at<uint8_t>(rec(q) + 0x20) != empire ||
            m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(q) * 0x188) < 0)
            continue;
        const int dx = static_cast<int32_t>(static_cast<double>(m.at<float>(rec(q) + 0x18)) - m.at<float>(rec(p) + 0x18));
        const int dy = static_cast<int32_t>(static_cast<double>(m.at<float>(rec(q) + 0x1c)) - m.at<float>(rec(p) + 0x1c));
        const int d = static_cast<int32_t>(std::sqrt(static_cast<double>(static_cast<float>(dx * dx + dy * dy))));
        if (d < best)
            best = d;
    }
    return best;
}

// SetSpecialEmpireStatus (0x5deb28): story planet 0x1fe0 goes to empire 10 and shows
void story_set_special_empire_status(Game& game)
{
    const int p = story_resolve_planet(game, 0x1fe0, 1);
    if (p == 0)
        throw std::logic_error("SetSpecialEmpireStatus: no planet 0x1fe0 (GameAssert, story.cpp 0x1613)");
    story_set_planet_owner(game, p, 10, -1);
    story_unhide_planet(game, -p);
}

// Story_RemovePlanetID (0x5d8bd7): the id's entry in the planet id map cleared (the
// count stays).
void story_remove_planet_id(Game& game, int id)
{
    auto& m = game.mem;
    if (id < 0)
        return;
    int i = 1;
    while (i <= g::Story_PlanetIDMapCount(m) && m.at<int32_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8) != id)
        i++;
    if (i > g::Story_PlanetIDMapCount(m))
        throw StoryCheckFailed("Story_RemovePlanetID: id " + std::to_string(id) + " not found (check failed)");
    m.at<uint8_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8 + 4) = 0;
    m.at<int32_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8) = 0;
}

// Story_PickByDifficulty (0x642760): one of four by g_Difficulty (1, 2, 3, other).
int story_pick_by_difficulty(const Memory& m, int a, int b, int c, int d)
{
    const int diff = m.at<int32_t>(0x712668);
    return diff == 1 ? a : diff == 2 ? b : diff == 3 ? c : d;
}

// Planet_AdjustMoralePenalty (0x5d9817)(planet, n): the penalty less n * 10, its step 6.
void planet_adjust_morale_penalty(Game& game, int p, int n)
{
    const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
    game.mem.at<int32_t>(r + 0x174) -= n * 10; // g_Planet_MoralePenalty
    game.mem.at<int32_t>(r + 0x178) = 6;       // g_Planet_MoralePenaltyStep
}

// Planet_InfectWithVirus (0x5244f0): info tag 100 (unless one of slots 1..5 has it),
// g_StoryManager_HasVirus set
void planet_infect_with_virus(Game& game, int p)
{
    auto& m = game.mem;
    bool has = false;
    for (int k = 1; k <= 5; k++)
        if (m.at<int16_t>(0x96f688 + static_cast<uint32_t>(p) * 0x188 + static_cast<uint32_t>(k) * 2) == 100) // g_Planet_InfoTags
            has = true;
    if (!has)
        planet_add_info_tag(game, p, 100, true);
    m.at<int32_t>(0xba13c8) = 1; // g_StoryManager_HasVirus
}

// ActivateMission (0x5d8676)(fleet id (<1: -fleet), planet id): Fleet_SetOrder 1, mode 1
// to the planet (SetMissionState's order 1 form)
bool story_fleet_go_to_planet(Game& game, int fleet_id, int planet_id)
{
    auto& m = game.mem;
    const int fleet = fleet_id < 1 ? -fleet_id : story_resolve_fleet(game, fleet_id, 0);
    const int planet = story_resolve_planet(game, planet_id, 0);
    if (fleet < 1 || planet < 1) {
        m.at<int32_t>(0xba24c0) = 1; // g_Story_LookupFailed
        return false;
    }
    fleet_set_order(game, fleet, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(planet)), 0);
    m.at<int32_t>(0xba24c0) = 0;
    return true;
}

// Story_FleetArrivedAtPlanet (0x642420)(story fleet id (0: any), planet id (0: any)):
// a fleet's move order 1 ended this step
bool story_fleet_arrived_at_planet(Game& game, int fleet_id, int planet_id)
{
    auto& m = game.mem;
    if (!trig(m, 0xba24a8) || m.at<int32_t>(0xb84fb0) != 1) // g_StoryTrig_FleetArrived, move mode
        return false;
    if (fleet_id != 0 && m.at<int32_t>(0xba4250) != fleet_id) // g_StoryTrig_ArrivedFleetStoryID
        return false;
    return planet_id == 0 || story_resolve_planet(game, planet_id, 0) == m.at<int32_t>(0xb986c8); // g_StoryTrig_ArrivedTarget
}

// Story_SpaceBattleStarted_StoryFleet (0x642250)(id): a space battle started this step
// with a fleet of story id `id` as one of its two fleets (0: any battle)
bool story_battle_started_with(Game& game, int id)
{
    const auto& m = game.mem;
    if (!trig(m, kTrigSpaceBattleStarted))
        return false;
    if (id == 0)
        return true;
    const auto sid = [&](uint32_t a) {
        int16_t v;
        std::memcpy(&v, game.fleet(m.at<int16_t>(a)) + 0x16, 2);
        return static_cast<int>(v);
    };
    return sid(0x98296e) == id || sid(0x982974) == id; // g_SpaceBattle_Fleet1, 2
}

// Story_SetFleetNotTargetable (0x5d8446)(id, flag) and Story_SetFleetStoryMark (0x5d823f)
// (id): fleet +0x53 bit 1 = flag, bit 0 set
void story_fleet_flags(Game& game, int id, bool not_targetable, bool mark)
{
    const int f = story_resolve_fleet(game, id, 0);
    if (f >= 1) {
        uint8_t& b = game.fleet(f)[0x53];
        b = mark ? (b | 1) : static_cast<uint8_t>((b & 0xfd) | (not_targetable ? 2 : 0));
    }
    game.mem.at<int32_t>(0xba24c0) = f < 1; // g_Story_LookupFailed
}

// Story_TagPlanet (0x5d8f66)(id (<1: -planet), tag, story (-1: the current)): the tag
// on the planet and an end action 6 (planet << 16 | tag) for the story.
void story_tag_planet(Game& game, int id, int tag, int story)
{
    auto& m = game.mem;
    const int p = id < 1 ? -id : story_resolve_planet(game, id, 0);
    if (story == -1)
        story = m.at<int32_t>(0xb835fc); // g_CurrentMissionID
    m.at<int32_t>(0xba24c0) = p < 1; // g_Story_LookupFailed
    if (p < 1)
        return;
    planet_add_info_tag(game, p, tag, true);
    if (story != 0)
        story_add_end_action(game, 6, static_cast<int32_t>((static_cast<uint32_t>(tag) & 0xffff) | static_cast<uint32_t>(p) << 16), story);
}

// Story_SetPlanetRadarAlert (0x5d9021)(id, on): g_Planet_StoryRadarAlert
void story_set_planet_radar_alert(Game& game, int id, bool on)
{
    auto& m = game.mem;
    const int p = story_resolve_planet(game, id, 0);
    m.at<int32_t>(0xba24c0) = p < 1; // g_Story_LookupFailed
    if (p >= 1)
        m.at<uint8_t>(0x96f5db + static_cast<uint32_t>(p) * 0x188) = on;
}

float planet_x(const Memory& m, int p) { return m.at<float>(0x96f538 + static_cast<uint32_t>(p) * 0x188); }

float planet_y(const Memory& m, int p) { return m.at<float>(0x96f53c + static_cast<uint32_t>(p) * 0x188); }

// g_Empire_RadarRangeByLevel of the planet's owner and radar level
float planet_radar_range(const Memory& m, int p)
{
    const uint32_t r = static_cast<uint32_t>(p) * 0x188;
    return m.at<float>(0x96f290 + static_cast<uint32_t>(m.at<uint8_t>(0x96f540 + r)) * 32 +
                       static_cast<uint32_t>(m.at<uint8_t>(0x96f58e + r)) * 4);
}

// FindNearestPlayerObject (0x5d672a)(x, y, what): whether the point is inside the radar
// of one of the player's known planets (what & 1) or fleets (what & 2)
bool find_nearest_player_object(Game& game, int x, int y, int what)
{
    auto& m = game.mem;
    radar_update_empire_ranges(game);
    const int pl = player(m);
    const auto inside = [](float dx, float dy, float r) {
        return static_cast<long double>(r) * r > static_cast<long double>(dx) * dx + static_cast<long double>(dy) * dy;
    };
    if (what & 1)
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
            const uint32_t r = static_cast<uint32_t>(p) * 0x188;
            if (m.at<uint8_t>(0x96f540 + r) != pl || m.at<int16_t>(0x96f5f8 + r + static_cast<uint32_t>(pl) * 2) < 0)
                continue;
            if (inside(planet_x(m, p) - static_cast<float>(x), planet_y(m, p) - static_cast<float>(y), planet_radar_range(m, p)))
                return true;
        }
    if (what & 2)
        for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) { // g_FleetCount
            const uint8_t* fl = game.fleet(f);
            if (fl[0x15] != pl)
                continue;
            float fx, fy, fr;
            std::memcpy(&fx, fl + 0x30, 4);
            std::memcpy(&fy, fl + 0x34, 4);
            std::memcpy(&fr, fl + 0x7c, 4);
            if (inside(fx - static_cast<float>(x), fy - static_cast<float>(y), fr))
                return true;
        }
    return false;
}

// FindPositionForNewPlanet (0x5d68ef)(planet, distance (0: 40)): up to 1000 tries of a
// point at rand(5, radar + 0.7d, radar + 1.5d) from a random planet of the player (its
// radar range), at a random angle (stream 5, 1..360); taken when no planet is within 20
// and no radar of the player's sees it. The planet moves there.
bool story_find_position_for_new_planet(Game& game, int planet, int dist)
{
    auto& m = game.mem;
    if (dist == 0)
        dist = 40;
    int tries = 1000;
    float x = 0, y = 0;
    for (;;) {
        tries--;
        const int home = story_resolve_planet(game, -player(m), 0);
        if (home == 0)
            return false;
        const double range = planet_radar_range(m, home);
        const int hi = static_cast<int>(range + static_cast<double>(dist) * 1.5);
        const int lo = static_cast<int>(range + static_cast<double>(dist) * 0.7);
        const int r = game.rng.draw(5, lo, hi);
        const int a = game.rng.draw(5, 1, 360);
        x = static_cast<float>(std::cos(static_cast<double>(a) * 3.141592 / 180.0) * static_cast<double>(r) + planet_x(m, home));
        y = static_cast<float>(std::sin(static_cast<double>(a) * 3.141592 / 180.0) * static_cast<double>(r) + planet_y(m, home));
        bool clear = true;
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
            const int dx = static_cast<int>(x - planet_x(m, p));
            const int dy = static_cast<int>(y - planet_y(m, p));
            if (dx * dx + dy * dy < 400)
                clear = false;
        }
        if (tries == 0)
            break;
        if (!clear)
            continue;
        if (!find_nearest_player_object(game, static_cast<int>(x), static_cast<int>(y), 3))
            break;
    }
    if (tries < 1)
        return false; // (Mission_Log)
    m.at<float>(0x96f538 + static_cast<uint32_t>(planet) * 0x188) = x;
    m.at<float>(0x96f53c + static_cast<uint32_t>(planet) * 0x188) = y;
    return true;
}

// Story_GroundBattleEnded_At (0x642360)(fleet story id (0: any), planet id (0: any))
bool story_ground_battle_ended_at(Game& game, int fleet_id, int planet_id)
{
    auto& m = game.mem;
    if (!trig(m, 0xba24ac) || (fleet_id != 0 && m.at<int32_t>(0xba4228) != fleet_id)) // g_ScriptEventSubID
        return false;
    return planet_id == 0 || m.at<int32_t>(0xb84f90) == story_resolve_planet(game, planet_id, 0); // g_StoryTrig_GroundPlanet
}

// Story_SpaceBattleEnded_StoryFleet (0x641fb0)(id): with id 0, 1 for any battle that
// just ended; else the side of the story fleet id
int story_space_battle_ended(const Memory& m, int32_t id)
{
    if (id == 0)
        return trig(m, kTrigSpaceBattleEnded) ? 1 : 0;
    return battle_side_of_story(m, id);
}

// Story_SpaceBattleStarted_Fleet (0x6422b0)(fleet): a space battle started this step
// with the fleet as one of its two (0: any battle)
bool story_battle_started_fleet(const Memory& m, int f)
{
    if (!trig(m, kTrigSpaceBattleStarted))
        return false;
    return f == 0 || m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f; // g_SpaceBattle_Fleet1, 2
}

// A story battle pulls in the player's fleets within 10 (Distance2D_Rounded 0x641ec0
// from the story fleet's ftol'd place) by AddFleetToSpaceWar (0x5dc45c, up to 4 in
// g_SpaceBattle_FleetTable) and sets the battle's story flags (no retreat for some).
// The loop runs to g_FleetUnitCount over g_Fleets (the original's bug, reading past the
// array into other heap blocks): the port takes those as not the player's.
void story_pull_player_fleets(Game& game, int f, bool no_retreat)
{
    auto& m = game.mem;
    const auto ff = [&](int i, uint32_t off) {
        float v;
        std::memcpy(&v, game.fleet(i) + off, 4);
        return v;
    };
    const int fx = static_cast<int>(ff(f, 0x30)), fy = static_cast<int>(ff(f, 0x34));
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        if (static_cast<std::size_t>(i) >= game.fleets.size() || game.fleet(i)[0x15] != player(m))
            continue;
        const int dx = static_cast<int>(static_cast<double>(static_cast<float>(fx)) - ff(i, 0x30));
        const int dy = static_cast<int>(static_cast<double>(static_cast<float>(fy)) - ff(i, 0x34));
        const float d = static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(dx * dx) + static_cast<float>(dy * dy))));
        if (static_cast<int>(d) >= 10)
            continue;
        if (int& n = m.at<int32_t>(0x98fd58); n < 4) { // g_SpaceBattle_FleetCount
            n++;
            m.at<int16_t>(0x982968 + static_cast<uint32_t>(n) * 6) = static_cast<int16_t>(i);
            m.at<uint8_t>(0x982968 + static_cast<uint32_t>(n) * 6 + 2) = 1;
        }
        m.at<int32_t>(0xba42fc) = 1; // g_StoryBattle_FleetAdded_Unused
        m.at<int32_t>(0xba1420) = 1; // g_StoryBattle_NoWarDeclaration
        m.at<int32_t>(0xba142c) = 1; // g_StoryBattle_NoEnemyTactics
        if (no_retreat)
            m.at<int32_t>(0xba1430) = 1; // g_StoryBattle_NoPlayerRetreat
    }
}

// Empire_GetKnownPlanetCentre (0x5d74e9)(&x, &y, empire): the mean place of the
// empire's planets the player knows (float sums; 0, 0 for none)
void empire_known_planet_centre(Game& game, int empire, float& x, float& y)
{
    auto& m = game.mem;
    x = 0.0f;
    y = 0.0f;
    int n = 0;
    for (int p = 0; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
        if (m.at<uint8_t>(r + 0x20) != empire ||
            m.at<int16_t>(r + 0xd8 + static_cast<uint32_t>(player(m)) * 2) < 0) // g_Empire_PlanetKnowledge_Map
            continue;
        n++;
        x = static_cast<float>(static_cast<double>(x) + m.at<float>(r + 0x18));
        y = static_cast<float>(static_cast<double>(y) + m.at<float>(r + 0x1c));
    }
    if (n == 0)
        return;
    x = static_cast<float>(static_cast<double>(x) / static_cast<float>(n));
    y = static_cast<float>(static_cast<double>(y) / static_cast<float>(n));
}

// Story_RevealNearestHiddenPlanet (0x5d5b3a): of the story planets 11001..11015 the
// player does not know, the nearest (ftol'd differences, the first of equals) to the
// middle of the player's known planets is unhidden
int story_reveal_nearest_hidden_planet(Game& game)
{
    auto& m = game.mem;
    float cx = 0.0f, cy = 0.0f;
    empire_known_planet_centre(game, player(m), cx, cy);
    int best = 0, best_d = 0;
    for (int k = 1; k <= 15; k++) {
        const int p = story_resolve_planet(game, k + 11000, 1);
        if (p == 0)
            continue;
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
        if (m.at<int16_t>(r + 0xd8 + static_cast<uint32_t>(player(m)) * 2) >= 0)
            continue;
        const int dx = static_cast<int>(static_cast<double>(cx) - m.at<float>(r + 0x18));
        const int dy = static_cast<int>(static_cast<double>(cy) - m.at<float>(r + 0x1c));
        if (best != 0 && dx * dx + dy * dy >= best_d)
            continue;
        best = p;
        best_d = dx * dx + dy * dy;
    }
    if (best == 0)
        throw StoryCheckFailed("Story_RevealNearestHiddenPlanet: none (check failed, story.cpp 0x794)");
    story_unhide_planet(game, -best);
    return best;
}

// Empire_PickRandomAtPeace (0x5dabca)(skip1, skip2): of the active empires 1..8 other
// than the player and the two skipped that the player is at peace with or better
// (Diplomacy_IsBelowPeace 0x5d97cf: relation type <= 2), one by a weighted reservoir
// draw (weight 10 if the player has discovered it, else 1; stream 5, 1..sum, taken
// when <= the weight); 0 for none
int empire_pick_random_at_peace(Game& game, int skip1, int skip2)
{
    auto& m = game.mem;
    int pick = 0, sum = 0;
    for (int e = 1; e <= 8; e++) {
        if (e == player(m) || e == skip1 || e == skip2 || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
            continue;
        if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(player(m)) * 0x2d2 + static_cast<uint32_t>(e) * 0x26) <= 2) // g_DiplomacyMatrix_RelationType
            continue;
        const int w = m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player(m)) * 0x13 + static_cast<uint32_t>(e)) != 0 ? 10 : 1; // g_EmpireDiscoveryMatrix
        sum += w;
        if (game.rng.draw(5, 1, sum) <= w) // Random_Range
            pick = e;
    }
    return pick;
}

// g_StoryTrig_MessageAnswered for message id with the answer
bool message_answered(const Memory& m, int32_t id, int32_t answer)
{
    return trig(m, kTrigMessageAnswered) && m.at<int32_t>(0xba24bc) == id && m.at<int32_t>(0xb835f0) == answer;
}

// g_StoryTrig_MessageExpired for message id (0: any)
bool message_expired(const Memory& m, int32_t id)
{
    return trig(m, kTrigMessageExpired) && (id == 0 || m.at<int32_t>(0xba24bc) == id);
}

// AddEmpireMoney_Logged(player, -1, amount, file, line) (the scripts' "-1 > 0 ?
// -1 : player" is always the player)
void player_money(Game& game, double amount)
{
    add_empire_money(game, player(game.mem), -1, amount);
}

// StoryFlag_Set / StoryFlag_Clear (0x5d924f / 0x5d928d): story flag `id` (added when
// missing, up to 150 flags) set to 1 / 0; g_Story_LookupFailed when there is no room
void story_flag_put(Memory& m, int32_t id, uint8_t value)
{
    int& count = m.at<int32_t>(0xba33f0); // g_StoryFlag_Count
    int i = 1;
    while (i <= count && m.at<int32_t>(0xb83610 + static_cast<uint32_t>(i) * 8) != id) // g_StoryFlag_ID
        i++;
    if (i > count) {
        if (count < 0x96) {
            i = ++count;
            m.at<int32_t>(0xb83610 + static_cast<uint32_t>(i) * 8) = id;
        } else {
            i = 0;
        }
    }
    if (i >= 1)
        m.at<uint8_t>(0xb83614 + static_cast<uint32_t>(i) * 8) = value; // g_StoryFlag_Value
    m.at<int32_t>(0xba24c0) = i < 1; // g_Story_LookupFailed
}

// FindPlanetByDiplomaticStatus (0x5d9cd6)(distance, unexplored): a free planet the
// player knows (with `unexplored` one not explored yet), outside the radar of the
// player's planets and fleets, whose distance d to the player's nearest known planet
// is the smallest under 150, or else near `distance`: once the best so far is within
// distance + 100, a planet under distance + 100 replaces it by a draw (stream 5,
// 1..the sum of |distance - d| of those so far) of at most its own |distance - d|.
// None: check failed (story.cpp 0xec2).
int find_planet_by_diplomatic_status(Game& game, int distance, bool unexplored)
{
    auto& m = game.mem;
    int best_d = 0x96, best = 0, sum = 0;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
        const int16_t known = m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(p) * 0x188);
        if (m.at<uint8_t>(r + 0x20) != 0 || known < 0 || (unexplored && known != 0))
            continue;
        if (find_nearest_player_object(game, static_cast<int>(m.at<float>(r + 0x18)), static_cast<int>(m.at<float>(r + 0x1c)), 3))
            continue;
        const int d = planet_distance_to_empire(m, p, -1);
        if (d >= best_d && d >= distance + 100)
            continue;
        if (best_d <= distance + 100) {
            const int a = std::abs(distance - d);
            sum += a;
            if (game.rng.draw(5, 1, sum) > a) // Random_Range
                continue;
        }
        best_d = d;
        best = p;
    }
    if (best == 0)
        throw StoryCheckFailed("FindPlanetByDiplomaticStatus: no planet (check failed, story.cpp 0xec2)");
    return best;
}

// Story_SetFleetReportWhenSeen (0x5d83d4) / Story_SetFleetBlink (0x5d8362)(id (<0:
// -fleet), on): fleet +0x52 bit 6 / bit 7; Story_ClearFleetStoryMark (0x5d8296)(id):
// +0x53 bit 0 cleared
void story_fleet_bit(Game& game, int id, uint32_t off, uint8_t bit, bool on)
{
    const int f = id < 0 ? -id : story_resolve_fleet(game, id, 0);
    if (f >= 1) {
        uint8_t& b = game.fleet(f)[off];
        b = static_cast<uint8_t>((b & ~bit) | (on ? bit : 0));
    }
    game.mem.at<int32_t>(0xba24c0) = f < 1; // g_Story_LookupFailed
}

// Empire_PickRandomBelowPeace (0x5dab0b)(skip): of the active empires 1..8 other than
// the player and `skip` that the player is below peace with (relation type < 3), one
// by a reservoir draw (stream 5, 1..n, taken under 2); 0 for none
int empire_pick_random_below_peace(Game& game, int skip)
{
    auto& m = game.mem;
    int pick = 0, n = 0;
    for (int e = 1; e < 9; e++) {
        if (e == player(m) || e == skip || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
            continue;
        if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(e) * 0x26 + static_cast<uint32_t>(player(m)) * 0x2d2) >= 3) // g_DiplomacyMatrix_RelationType
            continue;
        n++;
        if (game.rng.draw(5, 1, n) < 2) // Random_Range
            pick = e;
    }
    return pick;
}

// Story_FindNearestFleet (0x5d6b72)(x, y, owner (0: any but 0xff)): the first of the
// nearest fleets 1..g_FleetCount by ftol'd differences (x - fleet x, in the x87's
// precision) squared
int story_find_nearest_fleet(Game& game, int x, int y, int owner)
{
    auto& m = game.mem;
    int best = 0, best_d = 0;
    for (int i = 1; i <= m.at<int32_t>(0x993a58); i++) { // g_FleetCount
        const uint8_t o = game.fleet(i)[0x15];
        if (owner != 0 ? o != owner : o == 0xff)
            continue;
        float fx, fy;
        std::memcpy(&fx, game.fleet(i) + 0x30, 4);
        std::memcpy(&fy, game.fleet(i) + 0x34, 4);
        const int dx = static_cast<int>(static_cast<double>(static_cast<float>(x)) - fx);
        const int dy = static_cast<int>(static_cast<double>(static_cast<float>(y)) - fy);
        const int d = dx * dx + dy * dy;
        if (best != 0 && d >= best_d)
            continue;
        best = i;
        best_d = d;
    }
    return best;
}

// Trader_NextStoryId (0x5d3c0a): one more than the largest story id 0x2774..10999 of
// empire 9's fleets 0..g_FleetCount - 1
int trader_next_story_id(Game& game)
{
    int best = 0x2774;
    for (int i = 0; i < game.mem.at<int32_t>(0x993a58); i++) { // g_FleetCount
        int16_t sid;
        std::memcpy(&sid, game.fleet(i) + 0x16, 2);
        if (game.fleet(i)[0x15] == 9 && best < sid && sid < 11000)
            best = sid;
    }
    return best + 1;
}

// Research_PrerequisitesDone (0x642640)(item, empire (-1: the player)): the item is
// known to the empire but not yet researched (status 1..3) and its prerequisites
// (+0x2d, +0x2e, +0x2f; 0 for none) are researched (status 5)
bool research_prerequisites_done(Game& game, int item, int e)
{
    auto& m = game.mem;
    if (e == -1)
        e = player(m);
    const uint32_t it = 0x982d38 + static_cast<uint32_t>(item) * 0x114; // g_Item_Name
    const int s = m.at<uint8_t>(it + static_cast<uint32_t>(e) + 0x45);
    if (s == 0 || s > 3)
        return false;
    for (uint32_t k = 0x2d; k <= 0x2f; k++) {
        const int pre = m.at<uint8_t>(it + k);
        if (pre != 0 && m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(pre) * 0x114 + static_cast<uint32_t>(e)) != 5) // g_EmpireResearchStatus_Base
            return false;
    }
    return true;
}

// Story_SetMessageSender (0x4d28a0): the newest message's empire: 1..8, 13 or 14, else 1
void story_message_sender(Memory& m, int empire)
{
    const bool known = (empire >= 1 && empire <= 8) || empire == 13 || empire == 14;
    m.at<int32_t>(0x9f601c + static_cast<uint32_t>(m.at<int32_t>(0x9f8c18)) * 4) = known ? empire : 1; // g_StoryMsg_SenderEmpire
}

// Story_AddSpecialDiplomacy (0x5d75da)(id, empire, -1): the option `id` of special.eng
// in the empire's diplomacy menu, and an end action 3 for story id / 10
void story_add_special_diplomacy(Game& game, int id, int empire)
{
    diplomacy_add_special(game, id, empire);
    story_add_end_action(game, 3, static_cast<int32_t>(static_cast<uint32_t>(empire) << 16 | static_cast<uint16_t>(id)), id / 10);
}

// Empire_FindStrongestOther (0x5da9d7) / Empire_FindStrongestKnown (0x5daa56)(skip1,
// skip2): the active empire 1..8 with the most g_EmpireMilitaryStrength, not the
// player's or a skipped one (known: discovered by the player); 0 for none
int empire_find_strongest(Game& game, int skip1, int skip2, bool known)
{
    auto& m = game.mem;
    const auto strength = [&](int e) { return m.at<float>(0x99c588 + static_cast<uint32_t>(e) * 4); }; // g_EmpireMilitaryStrength_Array
    int best = 0;
    for (int e = 1; e <= 8; e++) {
        if (e == player(m) || e == skip1 || e == skip2 || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
            continue;
        if (known && !m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player(m)) * 0x13 + static_cast<uint32_t>(e))) // g_EmpireDiscoveryMatrix
            continue;
        if (best == 0 || strength(e) > strength(best))
            best = e;
    }
    return best;
}

// StoryTriggerEarthquake (0x5dc3f1)(planet): the colony screen of the planet is asked
// for, and shakes when it opens
void story_trigger_earthquake(Game& game, int planet)
{
    auto& m = game.mem;
    if (planet == 0)
        throw std::logic_error("StoryTriggerEarthquake: no planet (GameAssert, story.cpp line 0x121c)");
    m.at<int32_t>(0x98fd50) = 3;      // g_RequestedViewMode
    m.at<int32_t>(0x96df64) = planet; // g_Starmap_TargetPlanetID
    m.at<int32_t>(0x809ac4) = 0;      // g_Earthquake_StartedPlanetID
    m.at<int32_t>(0x7f9a54) = planet; // g_Earthquake_PlanetID
}

// the message ids of stories 153..156 for the third race are 3000 higher
int race_message(const Memory& m, int id)
{
    return race(m) == 3 ? id + 3000 : id;
}

// Empire_NearestKnownPlanetDistance (0x5d99d8): as planet_distance_to_empire from a
// fleet, the places truncated to ints first
int fleet_distance_to_empire(Game& game, int fleet, int empire)
{
    auto& m = game.mem;
    if (empire == -1)
        empire = player(m);
    float fx, fy;
    std::memcpy(&fx, game.fleet(fleet) + 0x30, 4);
    std::memcpy(&fy, game.fleet(fleet) + 0x34, 4);
    int best = 1000000;
    for (int q = 1; q < m.at<int32_t>(0x6d2cf4); q++) { // g_MaxPlanets_Global
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(q) * 0x188;
        if (m.at<uint8_t>(r + 0x20) != empire ||
            m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(q) * 0x188) < 0) // g_Empire_PlanetKnowledge_Map
            continue;
        const int dx = static_cast<int32_t>(m.at<float>(r + 0x18)) - static_cast<int32_t>(fx);
        const int dy = static_cast<int32_t>(m.at<float>(r + 0x1c)) - static_cast<int32_t>(fy);
        const int d = static_cast<int32_t>(std::sqrt(static_cast<double>(static_cast<float>(dx * dx + dy * dy))));
        if (d < best)
            best = d;
    }
    return best;
}

void add_market_item(Game& game)
{
    auto& m = game.mem;
    uint8_t* d = game.design(1, 3);
    auto put = [&](uint32_t off, int32_t v) { std::memcpy(d + off, &v, 4); };
    put(0x6c, 5);
    d[0x70] = 0;
    put(0x74, m.at<int32_t>(0x990458)); // g_Game_CurrentYear
    put(0x78, m.at<int32_t>(0x993284)); // g_Game_CurrentMonth
    put(0x7c, m.at<int32_t>(0x993f08)); // g_Game_CurrentDay
    int32_t& count = m.at<int32_t>(0xba4978); // g_Market_SlotCount
    int k = 0;
    for (; k < count; k++)
        if (m.at<int16_t>(0x99ca9e + static_cast<uint32_t>(k) * 0x84) < 1) // g_MarketSlot_Kind
            break;
    if (k >= count) {
        if (count >= 0x28)
            return;
        k = count;
        count++;
    }
    const uint32_t slot = 0x99ca88 + static_cast<uint32_t>(k) * 0x84; // g_MarketSlots
    std::memcpy(m.ptr(slot, 0x84), d, 0x84);
    put_text(m, slot, text_at(m, 0x98329c)); // g_Item_Name_Item5
    int32_t& price = m.at<int32_t>(slot + 0x24); // g_MarketSlot_Price
    price = static_cast<int32_t>(static_cast<double>(price) * 0.5);
}

namespace {

int32_t field32(const Memory& m, uint32_t addr) { return m.at<int32_t>(addr); }

// a var, flag or timer by id, 1.. (0: none), its count at `count`, its records of 8 bytes at `ids`
int lookup(Memory& m, uint32_t count, uint32_t ids, int32_t id)
{
    int i = 1;
    while (i <= m.at<int32_t>(count) && at<int32_t>(m, ids, i * 8) != id)
        i++;
    if (i > m.at<int32_t>(count))
        i = 0;
    m.at<int32_t>(g_Story_LookupFailed) = i < 1;
    return i;
}

int32_t owner_of(Memory& m, int p) { return at<uint8_t>(m, g_PlanetOwnerIDs, p * 0x188); }
int32_t knowledge(Memory& m, int p) { return at<int16_t>(m, g_Empire_PlanetKnowledge_Map, p * 0x188 + player(m) * 2); }
bool met(Memory& m, int e) { return at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + e) != 0; }

} // namespace

bool message_viewed(const Memory& m, int32_t id)
{
    return trig(m, g_StoryTrig_MessageViewed) && field32(m, g_StoryTrig_MessageID) == id;
}

bool story_flag_is_clear(Game& game, int32_t id)
{
    const int i = lookup(game.mem, g_StoryFlag_Count, g_StoryFlag_ID, id);
    return i < 1 || at<uint8_t>(game.mem, g_StoryFlag_Value, i * 8) == 0;
}

bool story_timer_is_running(Game& game, int32_t id)
{
    const int i = lookup(game.mem, g_StoryTimer_Count, g_StoryTimer_ID, id);
    return i > 0 && at<int32_t>(game.mem, g_StoryTimer_TicksLeft, i * 8) > 0;
}

bool story_var_at_least(Game& game, int32_t id, int32_t value)
{
    const int i = lookup(game.mem, g_StoryVar_Count, g_StoryVar_ID, id);
    return i > 0 && at<int32_t>(game.mem, g_StoryVar_Value, i * 8) >= value;
}

bool story_var_equals(Game& game, int32_t id, int32_t value)
{
    const int i = lookup(game.mem, g_StoryVar_Count, g_StoryVar_ID, id);
    return i > 0 && at<int32_t>(game.mem, g_StoryVar_Value, i * 8) == value;
}

void story_increment_var(Game& game, int32_t id)
{
    story_set_var(game.mem, id, story_get_var(game.mem, id) + 1);
}

void story_disable_answer(Memory& m, int answer)
{
    int32_t& n = m.at<int32_t>(g_StoryMsg_DisabledAnswerCount);
    at<int32_t>(m, g_StoryMsg_DisabledAnswers, n * 4) = answer;
    n++;
}

int space_battle_ended_fleet(const Memory& m, int32_t fleet)
{
    if (!trig(m, g_StoryTrig_SpaceBattleEnded))
        return 0;
    const uint32_t r = m.at<uint32_t>(g_StoryActiveObjectPtr);
    if (field32(m, r + 0x20) == fleet)
        return 1;
    if (field32(m, r + 0x50) == fleet)
        return 2;
    return field32(m, g_StoryActiveObjectType) > 2 && field32(m, r + 0x80) == fleet ? 3 : 0;
}

bool story_battle_started_empire(Game& game, int empire)
{
    auto& m = game.mem;
    return trig(m, g_StoryTrig_SpaceBattleStarted) && (game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet1))[0x15] == empire ||
                                                       game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet2))[0x15] == empire);
}

namespace {

// whether the side of the battle that just ended with story fleet id won; -1: no side
int story_side_won(const Memory& m, int32_t id)
{
    const int side = story_space_battle_ended(m, id);
    if (side == 0)
        return -1;
    return field32(m, g_SpaceBattle_Winner) ==
           field32(m, m.at<uint32_t>(g_StoryActiveObjectPtr) + static_cast<uint32_t>(side) * 0x30 - 0x18);
}

} // namespace

bool story_space_battle_won(Game& game, int32_t id) { return story_side_won(game.mem, id) == 1; }
bool story_space_battle_lost(Game& game, int32_t id) { return story_side_won(game.mem, id) == 0; }

bool story_ground_battle_started_at(Game& game, int fleet_id, int planet_id)
{
    auto& m = game.mem;
    return trig(m, g_StoryTrig_GroundBattleStarted) && (fleet_id == 0 || m.at<int32_t>(g_ScriptEventSubID) == fleet_id) &&
           (planet_id == 0 || m.at<int32_t>(g_StoryTrig_GroundPlanet) == story_resolve_planet(game, planet_id, 0));
}

bool story_fleet_arrived_at_fleet(Game& game, int fleet_id, int target_id)
{
    auto& m = game.mem;
    return trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 2 &&
           (fleet_id == 0 || m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == fleet_id) &&
           (target_id == 0 || m.at<int32_t>(g_StoryTrig_ArrivedTargetStoryID) == target_id);
}

void add_fleet_to_space_war(Game& game, int fleet)
{
    auto& m = game.mem;
    int32_t& n = m.at<int32_t>(g_SpaceBattle_FleetCount);
    if (n >= 4)
        return; // (logged)
    n++;
    at<int16_t>(m, g_SpaceBattle_FleetTable, n * 6) = static_cast<int16_t>(fleet);
    at<uint8_t>(m, 0x98296a, n * 6) = 1;
}

namespace {

void set_relation(Memory& m, int a, int b, uint8_t relation)
{
    at<uint8_t>(m, g_DiplomacyMatrix_RelationType, a * 0x2d2 + b * 0x26) = relation;
    at<uint8_t>(m, g_DiplomacyMatrix_RelationType, b * 0x2d2 + a * 0x26) = relation;
}

} // namespace

bool diplomacy_is_below_peace(const Memory& m, int a, int b)
{
    return m.at<uint8_t>(g_DiplomacyMatrix_RelationType + static_cast<uint32_t>(a * 0x2d2 + b * 0x26)) <= 2;
}

void diplomacy_set_peace(Game& game, int a, int b)
{
    diplomacy_make_peace(game, a, b);
    set_relation(game.mem, a, b, 3);
}

void diplomacy_set_alliance(Game& game, int a, int b)
{
    diplomacy_make_peace(game, a, b);
    set_relation(game.mem, a, b, 5);
}

void diplomacy_set_war(Game& game, int a, int b)
{
    story_set_diplomatic_state(game, a, b, -100);
    set_relation(game.mem, a, b, 1);
}

void diplomacy_set_player_state_except_krahen(Game& game, int change)
{
    const int pl = player(game.mem);
    for (int e = 1; e <= 8; e++)
        if (e != 5 && e != pl)
            story_set_diplomatic_state(game, pl, e, change);
}

void discover_empire(Game& game, int empire)
{
    auto& m = game.mem;
    if (met(m, empire))
        return; // (logged)
    at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + empire) = 1;
    diplomacy_on_empire_met(game, empire, true);
}

int empire_find_strongest_known_except_top(Game& game, int skip)
{
    return empire_find_strongest(game, skip, empire_find_strongest(game, 0, 0, false), true);
}

int empire_get_active_research(const Memory& m, int empire)
{
    if (empire == -1)
        empire = player(m);
    return field32(m, g_EmpireActiveResearchID + static_cast<uint32_t>(empire) * 4);
}

void empire_morale_penalty(Memory& m, int n)
{
    m.at<int32_t>(g_EmpireGlobalStatusFlags) -= n * 10;
    m.at<int32_t>(g_Save_EmpireResearchStatus_Base) = 6;
}

int find_random_active_empire(Game& game, int a, int b, int c)
{
    auto& m = game.mem;
    int e = game.rng.draw(5, 1, 8);
    int tries = 10;
    while (e == a || e == b || e == c || e == player(m) || at<uint8_t>(m, g_EmpireActiveFlags, e) == 0) {
        if (--tries == 0)
            throw StoryCheckFailed("FindRandomActiveEmpire: none (story.cpp)");
        e = e % 8 + 1;
    }
    return e;
}

int story_pick_known_empire(Game& game, int a, int b, int c)
{
    const int e = story_pick_empire(game, a, b, c);
    if (!met(game.mem, e))
        throw StoryCheckFailed("CountUnitsInFleets: the empire is not met (story.cpp)");
    return e;
}

void increment_empire_statistic(Game& game, int empire, int story)
{
    auto& m = game.mem;
    if (empire < 1 || empire > 8)
        return;
    at<int32_t>(m, g_Story_AvoidPlayerTargetCount, empire * 4) += 1;
    story_add_end_action(game, 0xd, empire, story == -1 ? m.at<int32_t>(g_CurrentMissionID) : story);
}

namespace {

int nearest_non_campaign_empire(Game& game, int from, bool at_peace)
{
    auto& m = game.mem;
    const int x = ftol(planet_x(m, from)), y = ftol(planet_y(m, from));
    int pick = 0, best = 0;
    bool any_met = false;
    for (int p = 1; p <= m.at<int32_t>(g_MaxPlanets_Global); p++) {
        const int e = owner_of(m, p);
        if (e == 0 || e == player(m) || e > 8 || e == 1 || e == 5 || e == 3)
            continue;
        if (at_peace && diplomacy_is_below_peace(m, player(m), e))
            continue;
        const int dx = ftol(static_cast<double>(x) - planet_x(m, p)), dy = ftol(static_cast<double>(y) - planet_y(m, p));
        const int d = dx * dx + dy * dy;
        if (pick != 0 && d >= best)
            continue;
        if (!any_met || met(m, e)) {
            pick = p;
            best = d;
            any_met = any_met || met(m, e);
        }
    }
    m.at<int32_t>(g_NearestEmpirePlanetID) = pick;
    return pick == 0 ? 0 : owner_of(m, pick);
}

} // namespace

int story_find_nearest_non_campaign_empire(Game& game)
{
    const int from = story_resolve_planet(game, -player(game.mem), 0);
    if (from == 0)
        throw StoryCheckFailed("Story_FindNearestNonCampaignEmpire: no planet of the player");
    const int e = nearest_non_campaign_empire(game, from, false);
    if (e == 0)
        throw StoryCheckFailed("Story_FindNearestNonCampaignEmpire: no empire");
    return e;
}

int story_find_nearest_non_campaign_empire_at_peace(Game& game)
{
    const int from = story_resolve_planet(game, -player(game.mem), 0);
    return from == 0 ? 0 : nearest_non_campaign_empire(game, from, true);
}

void update_all_scripts(Game& game) { handle_empire_defeat(game, player(game.mem)); }

namespace {

// the place of the story's mission in g_SpyMission_StoryIds, 12 for none (logged)
int spy_mission_index(Memory& m, int id)
{
    int i = 0;
    while (i < 12 && at<int32_t>(m, g_SpyMission_StoryIds, i * 4) != id)
        i++;
    return i;
}

} // namespace

bool enable_spy_mission(Game& game, int id)
{
    auto& m = game.mem;
    const int i = spy_mission_index(m, id);
    if (i >= 12)
        return false;
    at<uint8_t>(m, g_ProductionQueues, i * 0x20) = 1;
    story_add_end_action(game, 5, id, m.at<int32_t>(g_CurrentMissionID));
    return true;
}

bool remove_spy_mission(Game& game, int id)
{
    const int i = spy_mission_index(game.mem, id);
    if (i >= 12)
        return false;
    at<uint8_t>(game.mem, g_ProductionQueues, i * 0x20) = 0;
    return true;
}

bool is_spy_mission_enabled(Game& game, int id)
{
    const int i = spy_mission_index(game.mem, id);
    return i < 12 && at<uint8_t>(game.mem, g_ProductionQueues, i * 0x20) != 0;
}

int spy_mission_from_story_id(Game& game, int id)
{
    const int i = spy_mission_index(game.mem, id);
    return i < 12 ? i + 14 : 0;
}

namespace {

// the spy's skills for a kind of deed, weighted to 100
int spy_skill(Memory& m, int kind, int w32, int w33, int line)
{
    const int spy = m.at<int32_t>(g_StorySpy_Empire) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c;
    const auto skill = [&](int off) { return static_cast<int>(at<uint8_t>(m, g_Spy_Records, spy + 0x30 + off)); };
    switch (kind) {
    case 1:
    case 2:
        return skill(1) * 100;
    case 3:
        return skill(1) * 30 + skill(3) * 70;
    case 4:
        return skill(2) * w32 + skill(3) * w33;
    default:
        game_assert(line);
        return 0;
    }
}

} // namespace

int calculate_spy_chance(Game& game, int kind, int divisor, int lo, int hi, int roll)
{
    const int v = std::max(lo, std::min(hi, spy_skill(game.mem, kind, 70, 30, 0x11a2) * 50 / divisor / 10));
    return roll != 0 ? game.rng.draw(5, 0, 99) < v : v;
}

int story_spy_chance(Game& game, int kind, int base, int percent, int lo, int hi, int roll)
{
    const int skill = spy_skill(game.mem, kind, 60, 40, 0x11c6);
    const int v = std::max(lo, std::min(hi, ftol(static_cast<double>(skill * percent) / 100.0 + static_cast<double>(base))));
    return roll != 0 ? game.rng.draw(5, 0, 99) < v : v;
}

bool start_counter_espionage(Game& game, int base)
{
    auto& m = game.mem;
    const int32_t empire = m.at<int32_t>(g_StorySpy_Empire), slot = m.at<int32_t>(g_StorySpy_Slot);
    const int pl = player(m);
    m.at<int32_t>(g_StorySpy_Empire) = pl;
    m.at<int32_t>(g_Spy_CounterIntelCatcherIndex) = 0;
    bool caught = false;
    for (int i = 1; i <= at<int32_t>(m, g_Empire_SpySlotCount, pl * 4) && !caught; i++) {
        const int spy = pl * 0x3dc + i * 0x4c;
        if (at<int16_t>(m, g_Spy_State, spy) != 3 || at<int16_t>(m, g_Spy_Mission, spy) != 0xd)
            continue;
        m.at<int32_t>(g_StorySpy_Slot) = i;
        if (story_spy_chance(game, 4, base, 10, 10, 100, 1) != 0) {
            caught = true;
            m.at<int32_t>(g_Spy_CounterIntelCatcherIndex) = i;
        }
    }
    m.at<int32_t>(g_StorySpy_Empire) = empire;
    m.at<int32_t>(g_StorySpy_Slot) = slot;
    return caught;
}

void planet_colonize_if_not_owned(Game& game, int planet, int owner, int race)
{
    if (owner_of(game.mem, planet) != owner)
        planet_colonize(game, planet, owner, race == 0 ? owner : race, 0, false, 0, 0);
}

int planet_distance_int(Game& game, int a, int b)
{
    auto& m = game.mem;
    const int dx = ftol(static_cast<double>(planet_x(m, a)) - planet_x(m, b));
    const int dy = ftol(static_cast<double>(planet_y(m, a)) - planet_y(m, b));
    return ftol(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}

int planet_get_owner_lock(Game& game, int id)
{
    const int p = id > 0 ? story_resolve_planet(game, id, 0) : -id;
    return p == 0 ? 0 : at<uint8_t>(game.mem, g_Planet_OwnerLock, p * 0x188);
}

void starmap_refresh_production_preview(Game& game)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(g_Starmap_BuildPanelOpen))
        return;
    if (m.at<uint8_t>(g_Starmap_ShipModelShown))
        m.at<uint8_t>(g_Starmap_ShipModelRemove) = 1;
    if (m.at<uint8_t>(g_Starmap_TankModelShown))
        m.at<uint8_t>(g_Starmap_TankModelRemove) = 1;
    const int p = m.at<int32_t>(g_CurrentPlanetID) * 0x188;
    const auto done = [&](int32_t left, int design) {
        return 1.0f - static_cast<float>(left) / static_cast<float>(get<int32_t>(unit_design(game, player(m), design) + 0x20));
    };
    if (const int d = at<int16_t>(m, g_Planet_ProductionQueue_Design, p); d > 0) {
        m.at<uint8_t>(g_Starmap_ShipModelCreate) = 1;
        m.at<float>(g_Starmap_ShipModelProgress) = done(at<int32_t>(m, g_Planet_ProductionWorkLeft, p), d);
    }
    if (const int d = at<int16_t>(m, g_Planet_TankQueue_Design, p); d > 0) {
        m.at<uint8_t>(g_Starmap_TankModelCreate) = 1;
        m.at<float>(g_Starmap_TankModelProgress) = done(at<int32_t>(m, g_Planet_ProductionWorkLeft_Line1, p), d);
    }
}

namespace {

// Starmap_DeselectRemovedPlanet (0x5b89e0): the current planet, removed, gives way to
// one of the player's (the last), else to the first known
void deselect_removed_planet(Game& game, int planet)
{
    auto& m = game.mem;
    int32_t& current = m.at<int32_t>(g_CurrentPlanetID);
    if (current != planet)
        return;
    int now = current;
    for (int p = 1; p <= m.at<int32_t>(g_MaxPlanets_Global); p++)
        if (knowledge(m, p) > 0 && p != planet && (now == planet || owner_of(m, p) == player(m)))
            now = p;
    if (game.refresh_current_planet_ui)
        game.refresh_current_planet_ui();
    if (m.at<uint8_t>(g_Transfer_Open) && m.at<uint8_t>(g_Transfer_WithPlanet)) {
        starmap_restore_panel_camera(game);
        transfer_close(game);
    }
    if (m.at<uint8_t>(g_Starmap_PlanetCloseUp)) {
        at<float>(m, g_Planet_VisualScale_Array, planet * 4) = m.at<float>(g_Starmap_CloseUpPlanetScale);
        m.at<float>(g_Starmap_CloseUpPlanetScale) = at<float>(m, g_Planet_VisualScale_Array, now * 4);
        at<float>(m, g_Planet_VisualScale_Array, now * 4) = 0;
    }
    current = now;
    starmap_refresh_production_preview(game);
    m.at<int32_t>(g_TankInfo_Scroll) = 0;
    m.at<int32_t>(g_TankInfo_Selected) = 0;
    m.at<int32_t>(g_SelectedUnit_Index) = 0;
}

} // namespace

void story_remove_planet(Game& game, int planet)
{
    auto& m = game.mem;
    planet_change_owner(game, planet, 0);
    // Story_HidePlanetFromAllEmpires (0x5d8e60)
    m.at<int32_t>(g_Story_LookupFailed) = planet <= 0;
    if (planet > 0)
        for (int e = 1; e <= 18; e++)
            at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet * 0x188 + e * 2) = -1;
    deselect_removed_planet(game, planet);
}

int story_reveal_planet_near_player(Game& game)
{
    int tries = 100;
    while (knowledge(game.mem, story_resolve_planet(game, 0, 0)) != 0 && tries-- != 0) {
    }
    return story_reveal_nearest_hidden_planet(game);
}

int story_pick_free_planet_at_distance(Game& game, int lo, int hi)
{
    auto& m = game.mem;
    if (hi == 0)
        hi = lo * 2;
    if (lo + 30 >= hi)
        game_assert(0xecb);
    if (story_resolve_planet(game, 0, 1) == 0)
        return story_resolve_planet(game, 0, 0);
    int pick = 0, best = 1001000, n = 1;
    for (int tries = 100; tries != 0; tries--) {
        const int p = story_resolve_planet(game, 0, 0);
        int d = 1000000;
        for (int q = 1; q < m.at<int32_t>(g_MaxPlanets_Global); q++)
            if (owner_of(m, q) == player(m) && knowledge(m, q) >= 0)
                d = std::min(d, planet_distance_int(game, q, p));
        if (d <= hi || d >= best) {
            if (d <= lo || d >= hi)
                continue;
            if (game.rng.draw(5, 1, n++) != 1)
                continue;
        }
        pick = p;
        best = d;
    }
    return pick == 0 ? story_resolve_planet(game, 0, 0) : pick;
}

void story_pick_brumi_planets(Game& game)
{
    auto& m = game.mem;
    const int a = story_resolve_planet(game, 0x20c7, 0), b = story_resolve_planet(game, 0x20c8, 0),
              c = story_resolve_planet(game, 0x20c9, 0);
    if (a != 0 && b != 0 && c != 0) {
        story_unhide_planet(game, -a);
        story_unhide_planet(game, -b);
        story_unhide_planet(game, -c);
        return;
    }
    int best = 1000, pick[3] = {};
    for (int tries = 30; tries > 0; tries--) {
        const int p = story_resolve_planet(game, 0, 0);
        const auto nearest = [&](int skip) {
            int q = 0, d = 0;
            for (int i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++)
                if (i != p && i != skip && owner_of(m, i) == 0 && knowledge(m, i) >= 0 &&
                    (d == 0 || planet_distance_int(game, p, i) < d)) {
                    q = i;
                    d = planet_distance_int(game, p, i);
                }
            return q;
        };
        const int q = nearest(0), r = nearest(q);
        const int d = planet_distance_to_empire(m, p, player(m)) + planet_distance_to_empire(m, q, player(m)) +
                      planet_distance_to_empire(m, r, player(m));
        if (d < best) {
            pick[0] = p;
            pick[1] = q;
            pick[2] = r;
            best = d;
        }
    }
    for (int i = 0; i < 3; i++)
        story_add_planet_id(m, pick[i], 0x20c7 + i);
}

int story_find_most_fortified_planet(Game& game, int)
{
    auto& m = game.mem;
    int pick = 0, best = 0;
    for (int p = 1; p <= m.at<int32_t>(g_MaxPlanets_Global); p++) {
        if (owner_of(m, p) != player(m) || knowledge(m, p) <= 0)
            continue;
        int n = 0;
        for (int b = 1; b <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, p * 4); b++) {
            const uint8_t* r = building(game, p, b);
            if (r[0] != 0 && get<int16_t>(r + 8) == 0) {
                if (r[0] >= 0x20 && r[0] <= 0x23)
                    n += r[0] * 3 - 0x5b;
                n++;
            }
            if (n > best) {
                best = n;
                pick = p;
            }
        }
    }
    return pick;
}

namespace {

// the `n` planets of `empire` the player knows with the smallest (largest) value, in the
// order they came in, at `list`; the last planet is not looked at
template <class Value> uint32_t best_planets(Game& game, int empire, int n, uint32_t list, bool largest, Value value)
{
    auto& m = game.mem;
    if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) < 3)
        return 0;
    int v[4] = {};
    const auto worse = [&](int a, int b) { return largest ? a < b : a > b; };
    for (int p = 1; p < m.at<int32_t>(g_MaxPlanets_Global); p++) {
        if (owner_of(m, p) != empire || knowledge(m, p) < 0)
            continue;
        const int d = value(p);
        int k = 0;
        for (int i = 0; i < n; i++)
            if (v[i] == 0 || (v[k] != 0 && worse(v[i], v[k])))
                k = i;
        if (v[k] == 0 || worse(v[k], d)) {
            v[k] = d;
            at<int32_t>(m, list, k * 4) = p;
        }
    }
    for (int i = 0; i < n; i++)
        if (at<int32_t>(m, list, i * 4) == 0)
            return 0;
    return list;
}

} // namespace

uint32_t story_find_top_production_planets(Game& game)
{
    auto& m = game.mem;
    return best_planets(game, player(m), 3, g_Story_TopProductionPlanets, true, [&](int p) {
        return at<int32_t>(m, g_Planet_ShipProductionCapacity, p * 0x188) + at<int32_t>(m, g_Planet_TankProductionCapacity, p * 0x188) + 1;
    });
}

uint32_t story_find_player_planets_nearest_empire(Game& game, int empire)
{
    return best_planets(game, player(game.mem), 3, g_Story_PlayerPlanetsNearestEmpire, false,
                        [&](int p) { return planet_distance_to_empire(game.mem, p, empire); });
}

uint32_t story_find_krahen_planets_nearest_player(Game& game)
{
    return best_planets(game, 5, 4, g_Story_KrahenPlanetsNearestPlayer, false,
                        [&](int p) { return planet_distance_to_empire(game.mem, p, player(game.mem)); });
}

void story_set_planet_friendly(Game& game, int id, bool on)
{
    auto& m = game.mem;
    const int p = story_resolve_planet(game, id, 0);
    m.at<int32_t>(g_Story_LookupFailed) = p <= 0;
    if (p > 0)
        at<uint8_t>(m, g_Planet_StoryFriendly, p * 0x188) = on;
}

void story_set_planet_grass_map(Game& game, int planet)
{
    auto& m = game.mem;
    at<uint8_t>(m, g_Planet_SurfaceType, planet * 0x188) = 4;
    at<uint8_t>(m, g_Planet_ColonyMapID, planet * 0x188) = 0x3f;
    if (owner_of(m, planet) > 0) {
        bool centre = false;
        for (int b = 1; b <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4); b++) {
            auto& list = game.buildings.at(static_cast<std::size_t>(planet));
            const BuildingRecord old = list.at(static_cast<std::size_t>(b));
            if (old.type() == 0)
                continue;
            const int x0 = ftol(old.get<float>(0xc)), y0 = ftol(old.get<float>(0x10));
            int x = x0, y = y0;
            remove_building_from_planet(game, planet, b);
            if (old.type() == 1 && !centre) {
                centre = true;
                continue;
            }
            colony_find_building_spot(game, planet, old.type(), x, y);
            if (x != x0 || y != y0)
                continue;
            const int slot = planet_add_building(game, planet, old.type(), true, static_cast<float>(x), static_cast<float>(y), 0);
            BuildingRecord& now = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
            const auto place = std::array{now.get<int32_t>(0xc), now.get<int32_t>(0x10), now.get<int32_t>(0x14)};
            now = old;
            now.set<int32_t>(0xc, place[0]);
            now.set<int32_t>(0x10, place[1]);
            now.set<int32_t>(0x14, place[2]);
        }
        place_building_on_planet(game, planet, 1, true, 0, -1, -1);
    }
    if (m.at<int32_t>(g_CurrentViewMode) == 3 && m.at<int32_t>(g_CurrentPlanetID) == planet) {
        m.at<int32_t>(g_RequestedViewMode) = 3;
        m.at<int32_t>(g_Starmap_TargetPlanetID) = planet;
    }
}

void story_script_03(Game& game, int which)
{
    const int id1 = which != 0 ? 0x206d : 0x1f4a, id2 = id1 + 1;
    const int a = story_resolve_planet(game, id1, 1);
    if (a == 0)
        throw StoryCheckFailed("StoryScript_story_03: no first planet");
    const int b = story_resolve_planet(game, id2, 1);
    if (b == 0)
        throw StoryCheckFailed("StoryScript_story_03: no second planet");
    story_unhide_planet(game, -a);
    story_unhide_planet(game, -b);
    story_set_planet_owner(game, a, 0x10, 0xb);
    story_set_planet_owner(game, b, 0x10, 0xb);
    at<int32_t>(game.mem, g_Planet_Population, a * 0x188) = 14800;
    story_place_starting_buildings(game, id1);
    story_place_starting_buildings(game, id2);
    planet_set_story_locks(game, -a, true);
}

void reset_empire_story_states(Game& game)
{
    int p[3];
    for (int i = 0; i < 3; i++) {
        p[i] = story_resolve_planet(game, 0x1f68 + i, 1);
        if (p[i] == 0)
            game_assert(0x1582 + i * 2);
    }
    for (int i = 0; i < 3; i++)
        story_unhide_planet(game, -p[i]);
    for (int i = 0; i < 3; i++)
        story_set_planet_owner(game, p[i], 0xa, -1);
}

void fail_empire_missions(Game& game)
{
    for (int i = 0; i < 3; i++) {
        const int p = story_resolve_planet(game, 0x1f9b + i, 1);
        if (p == 0)
            game_assert(0x15d5);
        story_set_planet_owner(game, p, 0xd, -1);
        story_fail_objective(game, -p);
    }
}

int find_building_on_empire_planets(Game& game, int empire, int& planet, int& slot, int defences)
{
    auto& m = game.mem;
    planet = 0;
    int first_work = 0, n = 0; // the first building's work left
    for (int p = 1; p <= m.at<int32_t>(g_MaxPlanets_Global); p++) {
        if (owner_of(m, p) != empire || knowledge(m, p) < 0)
            continue;
        for (int b = 1; b <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, p * 4); b++) {
            const uint8_t* r = building(game, p, b);
            const int32_t work = get<int32_t>(r + 4);
            if (r[0] == 0 || get<int16_t>(r + 8) != 0)
                continue;
            if (planet == 0) {
                planet = p;
                slot = b;
                first_work = work;
            }
            if (!(defences == 0 || (defences == 1 && r[0] >= 0x34 && r[0] <= 0x37)) || !(work == 0 || first_work != 0 || n == 0))
                continue;
            if (work == 0 && first_work != 0) {
                n = 0;
                first_work = 0;
            }
            if (n == 0 || game.rng.draw(5, 0, n) == 0) {
                planet = p;
                slot = b;
            }
            n++;
        }
    }
    return planet;
}

void story_tag_fleets_at_planet(Game& game, int planet_id, int story)
{
    auto& m = game.mem;
    const int p = story_resolve_planet(game, planet_id, 0);
    const int owner = owner_of(m, p);
    for (int f = 1; f <= m.at<int32_t>(g_FleetCount); f++) {
        uint8_t* F = game.fleet(f);
        if (F[0x15] == owner && get<int16_t>(F + 0x40) == 0 && get<int16_t>(F + 0x16) == 0 &&
            get<float>(F + 0x30) == planet_x(m, p) && get<float>(F + 0x34) == planet_y(m, p))
            put<int16_t>(F + 0x16, story);
    }
}

void story_gather_fleets_into(Game& game, int story)
{
    auto& m = game.mem;
    for (int a = 1; a <= m.at<int32_t>(g_FleetCount); a++) {
        const uint8_t* A = game.fleet(a);
        if (A[0x15] == 0xff || get<int16_t>(A + 0x40) != 0 || get<int16_t>(A + 0x16) != story)
            continue;
        for (int b = a + 1; b <= m.at<int32_t>(g_FleetCount); b++) {
            const uint8_t* B = game.fleet(b);
            A = game.fleet(a);
            if (B[0x15] != A[0x15] || get<int16_t>(B + 0x40) != 0)
                continue;
            const int dx = ftol(static_cast<double>(get<float>(A + 0x30)) - get<float>(B + 0x30));
            const int dy = ftol(static_cast<double>(get<float>(A + 0x34)) - get<float>(B + 0x34));
            if (dx * dx + dy * dy < 10) {
                fleet_merge(game, b, a);
                break;
            }
        }
    }
}

int wormhole_create(Game& game, int x1, int y1, int x2, int y2)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(g_WormholeCount);
    if (count >= 5)
        return 0;
    const int n = ++count;
    const uint32_t w = g_Wormhole_X1 + static_cast<uint32_t>(n) * 0x1c;
    const auto end = [&](uint32_t r, int x, int y, uint32_t name) {
        m.at<float>(r) = static_cast<float>(x);
        m.at<float>(r + 4) = static_cast<float>(y);
        m.at<uint8_t>(r + 8) = 0; // g_Wormhole_Seen1 / 2
        const int f = create_new_fleet(game, text_at(m, name), 0, 0, m.at<float>(r), m.at<float>(r + 4), 0.0f);
        m.at<int16_t>(r + 0xa) = static_cast<int16_t>(f);
        game.fleet(f)[0x53] |= 6;
    };
    end(w, x1, y1, 0x6eb2d0);
    end(w + 0xc, x2, y2, 0x6eb2e0);
    // its colour from the table, made paler by half
    for (uint32_t c = 0; c < 3; c++) {
        const int v = at<uint8_t>(m, g_Wormhole_ColourTable, n * 12 + static_cast<int>(c) * 4);
        m.at<uint8_t>(w + 0x18 + c) = static_cast<uint8_t>(255 - (255 - v) / 2);
    }
    // (then its emitter and its two glows on the starmap: not drawn by the port)
    return n;
}

void starmap_sync_wormhole_sprites(Game& game)
{
    Memory& m = game.mem;
    const int32_t n = m.at<int32_t>(0x990b14); // g_WormholeCount
    for (int32_t w = 1; w <= n; w++) {
        const uint32_t rec = 0x99c4a0 + static_cast<uint32_t>(w) * 0x1c;    // g_Wormhole_X1 ... (from 1)
        const uint32_t p = 0xad3f18 + static_cast<uint32_t>(w - 1) * 0x98; // g_Starmap_Sprites7Points
        const uint32_t colour = static_cast<uint32_t>(m.at<uint8_t>(rec + 0x18)) << 16 |
                                static_cast<uint32_t>(m.at<uint8_t>(rec + 0x19)) << 8 | m.at<uint8_t>(rec + 0x1a);
        m.at<int32_t>(p) = 0;
        m.at<uint32_t>(p + 4) = m.at<uint32_t>(rec);     // X1
        m.at<uint32_t>(p + 8) = m.at<uint32_t>(rec + 4); // Y1
        m.at<uint32_t>(p + 0xc) = colour;
        m.at<int32_t>(p + 0x14) = 0;
        m.at<int32_t>(p + 0x4c) = 0;
        m.at<uint32_t>(p + 0x50) = m.at<uint32_t>(rec + 0xc);  // X2
        m.at<uint32_t>(p + 0x54) = m.at<uint32_t>(rec + 0x10); // Y2
        m.at<uint32_t>(p + 0x58) = colour;
        m.at<int32_t>(p + 0x60) = 0;
    }
    m.at<uint32_t>(g_Starmap_Sprites7) = 0xad3f18;
    m.at<int32_t>(g_Starmap_Sprites7_Count) = n * 2;
}

void market_set_story_discount(Game& game, int on)
{
    auto& m = game.mem;
    int32_t& n = m.at<int32_t>(g_Market_StoryDiscountCount);
    const bool ends = on == 0 && n == 1, begins = on != 0 && n == 0;
    if (on == 0 && n < 1)
        return;
    n += on != 0 ? 1 : -1;
    if (!ends && !begins)
        return;
    for (int i = 0; i < m.at<int32_t>(g_Market_SlotCount); i++) {
        int32_t& price = at<int32_t>(m, g_MarketSlot_Price, i * 0x84);
        price = ftol(static_cast<double>(price) * (begins ? 0.8 : 1.25));
    }
}

void game_assert(int line) { throw std::logic_error("GameAssert in a story script (line " + std::to_string(line) + ")"); }

void story_play_video(Game& game, const std::string& file) { game.not_ported("PlayVideo " + file); }

int side_owner(Game& game, int side)
{
    return side > 0 ? get<uint8_t>(game.fleet(side) + 0x15) : at<uint8_t>(game.mem, g_PlanetOwnerIDs, side * -0x188);
}

uint8_t* building(Game& game, int planet, int slot)
{
    return game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot)).raw.data();
}

std::string text_at(Memory& m, uint32_t addr) { return addr == 0 ? std::string() : std::string(&m.at<char>(addr)); }
void put_text(Memory& m, uint32_t addr, const std::string& text) { std::memcpy(m.ptr(addr, static_cast<uint32_t>(text.size()) + 1), text.c_str(), text.size() + 1); }
std::string fleet_text(Game& game, int fleet) { return reinterpret_cast<const char*>(game.fleet(fleet)); }
void fleet_name(Game& game, int fleet, const std::string& text) { std::strcpy(reinterpret_cast<char*>(game.fleet(fleet)), text.c_str()); }
std::string design_text(Game& game, int empire, int design) { return reinterpret_cast<const char*>(unit_design(game, empire, design)); }
void design_name(Game& game, int empire, int design, const std::string& text) { std::strcpy(reinterpret_cast<char*>(unit_design(game, empire, design)), text.c_str()); }

void put_record(uint8_t* to, uint32_t size, std::initializer_list<RecordField> fields, const std::string& name)
{
    std::memset(to, 0, size);
    for (const auto& f : fields)
        std::memcpy(to + f.offset, &f.value, f.size);
    std::memcpy(to, name.c_str(), name.size() + 1);
}

bool point_in_triangle(float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
{
    const float d = (by - ay) * (px - ax) - (bx - ax) * (py - ay);
    if (d == 0.0f)
        return false; // (its flags word: the caller's byte is 0)
    const auto same = [&](float e) { return 0.0f < d ? !(e <= 0.0f) : !(0.0f < e); };
    return same((cy - ay) * (px - ax) - (cx - ax) * (py - ay)) && same((by - cy) * (px - cx) - (bx - cx) * (py - cy)) &&
           same((cx - ax) * (by - ay) - (cy - ay) * (bx - ax));
}

std::vector<GroundUnit*> ground_groups(Game& game, int planet)
{
    std::vector<GroundUnit*> out;
    const auto& pg = game.ground_units.at(static_cast<std::size_t>(planet));
    for (std::size_t i = 0; i < pg.units.size(); i++)
        out.push_back(i < pg.used.size() && pg.used[i] ? pg.units[i].get() : nullptr);
    return out;
}

void send_player_command(Game& game, int type, std::initializer_list<int32_t> args)
{
    if (!game.send_command)
        return;
    std::vector<std::vector<uint8_t>> bytes;
    for (int32_t a : args) {
        const auto* p = reinterpret_cast<const uint8_t*>(&a);
        bytes.emplace_back(p, p + 4);
    }
    game.send_command(type, player(game.mem), bytes);
}

std::string text_vformat(const char* format, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buf, sizeof buf, format, args);
    va_end(args);
    return buf;
}

bool OfferPick::offer(Game& game, int32_t weight)
{
    count++;
    total += weight;
    return game.rng.draw(stream, 1, total) <= weight;
}

double distance_2d(double x1, double y1, double x2, double y2)
{
    const int dx = ftol(x1 - x2), dy = ftol(y1 - y2);
    return std::sqrt(static_cast<double>(dx * dx) + static_cast<double>(dy * dy));
}

void point_on_line(float& x, float& y, double x1, double y1, double x2, double y2, double d)
{
    const int dx = ftol(x1 - x2), dy = ftol(y1 - y2);
    const double len = std::sqrt(static_cast<double>(dx * dx) + static_cast<double>(dy * dy));
    x = static_cast<float>((x2 - x1) * d / len + x1);
    y = static_cast<float>((y2 - y1) * d / len + y1);
}

} // namespace ig2
