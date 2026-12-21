// The story scripts of UpdateStoryState's pass (0x63c1c0), translated from the asm
// one by one. Each script starts with "is story N running" (Story_IsRunning(N, 1),
// which makes N g_CurrentMissionID); a running story whose script is not ported
// stops the game.
#include "core/story.h"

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

#include <cstring>

#include <stdexcept>
#include <string>

namespace ig2 {

namespace {

// a story check (LogCheckError and a CStdString thrown): the script's catch ends the story
struct StoryCheckFailed : std::logic_error {
    using std::logic_error::logic_error;
};

[[noreturn]] void not_ported(int story, const char* what)
{
    throw std::logic_error("story " + std::to_string(story) + ": " + what + " (not ported)");
}

// the trigger flags (g_StoryTrig_*)
bool trig(const Memory& m, uint32_t addr)
{
    return m.at<uint8_t>(addr) != 0;
}
constexpr uint32_t kTrigSpaceBattleEnded = 0xba24ab;
constexpr uint32_t kTrigTimer = 0xba24ad;
constexpr uint32_t kTrigMissionEnded = 0xba24b4;
constexpr uint32_t kTrigSpaceBattleStarted = 0xba24a9;
constexpr uint32_t kTrigMessageAnswered = 0xba24ae;
constexpr uint32_t kTrigMessageExpired = 0xba24af;
constexpr uint32_t kTrigDaily = 0xba24b8;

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

void player_money(Game& game, double amount);

// 6 (0x5e264a), story 6: a planet (story planet 0x3d) turns rebel (empire 10) with a
// fleet (0x3d); after 150 days a second rebel fleet (0x3f) attacks the player; after
// 250 days, while the rebels hold it, the nearest empire sends a fleet (0x45) to take
// it back
void script_6(Game& game)
{
    auto& m = game.mem;
    constexpr int kRebels = 10;
    auto owner = [&](int planet) { return m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(planet) * 0x188 + 0x20); };
    if (story_just_started(game, 0)) {
        const int p = story_resolve_planet(game, 0x3d, 0);
        if (p == 0)
            throw std::logic_error("story 6: no planet 0x3d (GameAssert)");
        story_set_planet_owner(game, p, kRebels, -1);
        story_place_starting_buildings(game, 0x3d);
        story_fill_planet_from_txt(game, 0x3d);
        story_new_fleet(game, game.keyed.get(5, 0x3d), kRebels, 0x3d, 0.1f, 2, p);
        story_add_ships(game, 0x3d, 3, 2);
        story_add_ships(game, 0x3d, 2, 4);
        story_start_timer(game, 0x3d, 0xfa);
        story_start_timer(game, 0x3e, 0x96);
        story_new_message(game, 0x3d, 0);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188); // its name
        story_set_var(m, 0x3d, 0);
    }
    const auto name = [&](int p) { return planet_name(game, p); };
    if (trig(m, 0xba24b1) && m.at<int32_t>(0xba24bc) == 0x3d) { // the message read
        story_fail_objective(game, 0x3d);
        story_update_objective(game, 0x3d, {name(story_resolve_planet(game, 0x3d, 0))}, 1);
        story_set_var(m, 0x3d, 2);
    }
    if (trig(m, kTrigDaily)) {
        // the second fleet, when idle, goes for the player's planets, else fleets
        if (const int f = story_resolve_fleet(game, 0x3f, 1); f != 0 && story_fleet_idle(game, -f))
            if (!story_fleet_to_planet(game, 0x3f, -player(m)))
                story_fleet_to_fleet(game, 0x3f, -player(m));
        // the empire's fleet, when idle, goes back to the planet while the rebels hold it
        if (const int f = story_resolve_fleet(game, 0x45, 1); f != 0 && story_fleet_idle(game, -f)) {
            if (owner(story_resolve_planet(game, 0x3d, 0)) == kRebels)
                story_fleet_to_planet(game, 0x45, 0x3d);
            else
                story_delete_fleet(game, -f);
        }
        const int v = story_get_var(m, 0x3d);
        const int p = story_resolve_planet(game, 0x3d, 0);
        if (v == 1 && owner(p) == kRebels) {
            story_update_objective(game, 0x3d, {name(p)}, 1);
            story_set_var(m, 0x3d, 2);
        } else if (v == 1) {
            story_highlight_objective(game, 0x3d);
            story_set_var(m, 0x3d, 1);
        }
    }
    // a ground battle on the planet ended: the empire's fleet took it, or the player
    const bool ground_ended = trig(m, 0xba24ac);  // g_StoryTrig_GroundBattleEnded
    const int32_t ground_planet = m.at<int32_t>(0xb84f90); // g_StoryTrig_GroundPlanet
    if (ground_ended && m.at<int32_t>(0xba4228) == 0x45 && ground_planet == story_resolve_planet(game, 0x3d, 0)) {
        if (const int f = story_resolve_fleet(game, 0x45, 0); f != 0)
            story_delete_fleet(game, -f);
        story_win_mission(game, 0, true);
    } else if (ground_ended && ground_planet == story_resolve_planet(game, 0x3d, 0) &&
               m.at<uint8_t>(0xba424c)) { // g_StoryTrig_GroundAttackerWon
        if (story_get_var(m, 0x45) == 0) {
            story_new_message(game, 0x3e, 0);
            player_money(game, 15000.0);
            story_set_diplomatic_state(game, player(m), 9, 10);
        } else {
            story_new_message(game, 0x40, 0);
            player_money(game, 10000.0);
            story_set_diplomatic_state(game, player(m), 9, 8);
        }
        story_fleet_leave(game, 0x45);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x3e) && owner(story_resolve_planet(game, 0x3d, 0)) == kRebels) {
        story_new_fleet(game, game.keyed.get(5, 0x3f), kRebels, 0x3f, 0.09f, 2, story_resolve_planet(game, 0x3d, 0));
        story_add_ships(game, 0x3f, 3, 1);
        story_fleet_to_planet(game, 0x3f, -player(m));
    }
    if (timer_expired(m, 0x3d)) {
        if (owner(story_resolve_planet(game, 0x3d, 0)) != kRebels) { // taken back already
            story_new_message(game, 0x3e, 0);
            player_money(game, 15000.0);
            story_set_diplomatic_state(game, player(m), 9, 10);
            story_win_mission(game, 0, true);
            return;
        }
        story_end_queue_push(game, 6, 2); // SendMissionSignal_Story
        story_new_message(game, 0x3f, 0);
        const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(story_resolve_planet(game, 0x3d, 0)) * 0x188;
        const int e = story_find_nearest_empire_planet(game, static_cast<int32_t>(m.at<float>(r + 0x18)),
                                                       static_cast<int32_t>(m.at<float>(r + 0x1c)));
        story_set_var(m, 0x44, e);
        if (e == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x45), e, 0x45, 0.1f, 2, m.at<int32_t>(0xb84d98));
            story_add_ships(game, 0x45, 3, 3);
            story_add_ships(game, 0x45, 2, 6);
            story_add_units(game, 0x45, 1, 6);
            story_fleet_to_planet(game, 0x45, 0x3d);
            story_set_var(m, 0x45, 1);
        }
    }
}

// 10 (0x5e4c7f, the last branch), story 10: with fewer than 3 planets the player has
// some days (by difficulty) to colonize a planet (special event 10); then a deadline
// (0x65) to grow it to 5000..10000 people; message 0x6f the start, 0x71 too late, 0x68
// failed, 0x66 done (20,000 + 5,000 for each 90 days left)
void script_10(Game& game)
{
    auto& m = game.mem;
    static constexpr int32_t kPopulation[5] = {0, 5, 7, 8, 10};          // thousands
    static constexpr int32_t kGrowDays[5] = {0, 0x438, 0x438, 0x438, 0x438};
    static constexpr int32_t kColonizeDays[5] = {0, 2000, 0x640, 0x4b0, 1000};
    const int diff = m.at<int32_t>(0x712668); // g_Difficulty
    const auto viewed = [&](int32_t id) { return trig(m, 0xba24b1) && m.at<int32_t>(0xba24bc) == id; };
    const auto pop = [&](int p) { return m.at<int32_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188 + 0x28); };
    if (story_just_started(game, 0)) {
        if (m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4) < 3) { // g_EmpirePlanetCount
            story_start_timer(game, 0x6d, kColonizeDays[diff]);
            story_set_var(m, 0x65, 0);
            story_set_var(m, 0x66, 0);
            story_new_message(game, 0x6f, 0);
            story_set_var(m, 0x67, 0);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (viewed(0x6f))
        story_set_var(m, 0x67, 1);
    if (timer_expired(m, 0x6d)) {
        story_new_message(game, 0x71, 0);
        story_win_mission(game, 0, true);
    }
    if (story_is_special_event(game, 10, player(m), 0, 0) && story_get_var(m, 0x65) == 0) { // a planet colonized
        story_timer_stop(game, 0x6d);
        story_add_planet_id(m, m.at<int32_t>(0xba4238), 0x65); // g_StorySpecial_Data2
        story_start_timer(game, 0x65, kGrowDays[diff]);
        story_new_message(game, 0x65, 0);
        const int p = story_resolve_planet(game, 0x65, 0);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
        story_set_event_param(game, 2, kPopulation[diff]);
        story_fail_objective(game, 0x65);
        story_set_var(m, 0x65, 1);
        story_highlight_objective(game, 0x67);
    }
    if (viewed(0x65))
        story_set_var(m, 0x66, 1);
    if (viewed(0x65) || (trig(m, kTrigDaily) && story_get_var(m, 0x66) != 0)) {
        story_highlight_objective(game, 0x65);
        story_highlight_objective(game, 0x66);
        story_highlight_objective(game, 0x69);
        const int p = story_resolve_planet(game, 0x65, 0);
        if (story_find_building(game, p, 1) == 0) {
            story_update_objective(game, 0x69, {planet_name(game, p)}, 1);
        } else {
            const int days = story_timer_days_left(game, 0x65);
            if (days >= 0x1f)
                story_update_objective(game, 0x65, {std::to_string((days + 0x1d) / 0x1e), planet_name(game, p)}, 1);
            else if (days > 1)
                story_update_objective(game, 0x66, {std::to_string(days), planet_name(game, p)}, 1);
        }
    }
    if ((trig(m, kTrigDaily) && story_timer_days_left(game, 0x65) != 0) || timer_expired(m, 0x65)) {
        const int p = story_resolve_planet(game, 0x65, 0);
        if (pop(p) < kPopulation[diff] * 1000) {
            if (timer_expired(m, 0x65)) {
                story_new_message(game, 0x68, 0);
                story_win_mission(game, 0, true);
            }
        } else {
            story_new_message(game, 0x66, 0);
            const int reward = story_timer_days_left(game, 0x65) / 0x5a * 5000 + 20000;
            player_money(game, static_cast<double>(reward)); // (line 0xe01)
            story_set_event_param(game, 1, reward / 1000);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, kTrigDaily) && story_is_running(game, 10, true)) {
        if (story_get_var(m, 0x65) != 0 && m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(story_resolve_planet(game, 0x65, 0)) * 0x188 + 0x20) != player(m)) {
            if (story_get_var(m, 0x66) == 0)
                story_remove_messages(game, 0x65);
            story_win_mission(game, 0, true);
            return;
        }
        if (story_get_var(m, 0x67) != 0) {
            if (story_get_var(m, 0x65) == 0) {
                bool colony_ship = false; // a design with +0x34 set (a colony ship) in the player's fleets
                const int pl = player(m);
                for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
                    const uint8_t* u = game.fleet_unit(i);
                    int16_t fleet, d;
                    std::memcpy(&fleet, u, 2);
                    std::memcpy(&d, u + 2, 2);
                    if (d != 0x7fff && game.fleet(fleet)[0x15] == pl && unit_design(game, pl, d)[0x34] != 0)
                        colony_ship = true;
                }
                if (!colony_ship) {
                    story_highlight_objective(game, 0x68);
                    story_update_objective(game, 0x67, {}, 1);
                } else {
                    story_highlight_objective(game, 0x67);
                    story_update_objective(game, 0x68, {}, 1);
                }
            } else {
                story_highlight_objective(game, 0x67);
                story_highlight_objective(game, 0x68);
            }
        }
    }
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

// 22 (0x5e7dc7), story 0xdd: of the story planets 500 .. 500 + var 500 - 1 the player
// has not seen, the nearest to the player's (message 0xdd, the Kra'hen's 0x2405); the
// player's first fleet there, or the player colonizing it, earns 20,000 (message 0xdf,
// 0x2407) when nobody else holds it; another empire colonizing it ends the story
void script_22(Game& game)
{
    auto& m = game.mem;
    const bool krahen = m.at<int32_t>(0x712664) == 2; // g_SelectedRaceIndex
    if (story_just_started(game, 0)) {
        const int n = story_get_var(m, 500);
        if (story_resolve_fleet(game, -player(m), 1) == 0)
            throw StoryCheckFailed("story 22: the player has no fleet (check failed, st_begin.cpp 0x8d3)");
        if (n == 0)
            throw StoryCheckFailed("story 22: no planets (check failed, st_begin.cpp 0x8d4)");
        int best = 0, best_dist = 1000000, best_k = 0;
        for (int k = 0; k < n; k++) {
            const int p = story_resolve_planet(game, k + 500, 0);
            if (p == 0)
                throw StoryCheckFailed("story 22: no planet (check failed, st_begin.cpp 0x8d8)");
            const int d = planet_distance_to_empire(m, p, -1);
            if (m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(p) * 0x188) == 0 &&
                d < best_dist) {
                best_dist = d;
                best = p;
                best_k = k;
            }
        }
        if (best == 0)
            throw StoryCheckFailed("story 22: no unseen planet (check failed, st_begin.cpp 0x8e1)");
        story_add_planet_id(m, best, 0xdd);
        story_new_message(game, krahen ? 0x2405 : 0xdd, 0);
        story_set_message_param(game, 1, game.keyed.get(0x1d, best_k + 1));
    }
    const bool special10 = story_is_special_event(game, 10, 0, 0, 0);
    // the player colonized it, or the player's fleet arrived there: the reward
    if (!story_is_special_event(game, 10, player(m), 0, 0) ||
        m.at<int32_t>(0xba4238) != story_resolve_planet(game, 0xdd, 0)) { // g_StorySpecial_Data2
        const bool arrived = trig(m, 0xba24a8) && m.at<int32_t>(0xb84fb0) == 1 && // the move mode
                             story_resolve_planet(game, 0xdd, 0) == m.at<int32_t>(0xb986c8); // g_StoryTrig_ArrivedTarget
        if (!arrived || game.fleet(m.at<int32_t>(0xba33fc))[0x15] != player(m)) {
            if (special10 && m.at<int32_t>(0xba4238) == story_resolve_planet(game, 0xdd, 0) &&
                m.at<int32_t>(0xba4234) != player(m))
                story_win_mission(game, 0, true);
            return;
        }
    }
    const int p = story_resolve_planet(game, 0xdd, 0);
    const int owner = m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188 + 0x20);
    if (owner == 0 || owner == player(m)) {
        story_new_message(game, krahen ? 0x2407 : 0xdf, 0);
        player_money(game, 20000.0); // (line 0xe01)
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188); // its name
    }
    story_win_mission(game, 0, true);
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

// 501 (0x1f5, in StoryModule_Line), the campaign's news: messages 0x2166 .. 0x216c on
// timers 0x1393 .. 0x1399 (story 680 starts some of them)
// 170 (0x5f8403's last part), a technology offered: the player may buy one research
// it may take (CountAvailableMissions) for half its cost (message 0x6a5; Kra'hen
// 0x125d), or 140 days later for at most that, all the money there is (0x6a6 /
// 0x125e). The ids 0x125d/0x125e are read back as 0x6a5/0x6a6 first, so their own
// answers never match.
bool answered(const Memory& m, int32_t id, int32_t answer);
bool expired(const Memory& m, int32_t id);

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

// 806 (0x326, 0x62001c), the mafia: 10 days on, one of the player's known planets
// (not 854's) with over 10 buildings, barracks among them, and a 0x20..0x23 building
// if any had one (a stream-0 pick), gets them marked (+0x19 bit 4). Every 20..40
// days (then difficulty 120/80/40/20 to 1.5 times that) two more of its buildings
// are marked; at 70% marked it is lost to owner 10 after 18 days. Two working
// unmarked barracks there end it: a research (0x75..0x78, else 0x71..0x74) done.
// Lost or not the player's: once more after 360 days, then the end.
void script_806(Game& game)
{
    auto& m = game.mem;
    const auto slots = [&](int p) { return m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); }; // g_Planet_BuildingSlotsUsed
    const auto bld = [&](int p, int b) -> BuildingRecord& {
        return game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
    };
    const auto name = [](int p) { return g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188; }; // g_PlanetNames_Array
    const auto unmark_all = [&](int p) {
        for (int b = 1; b <= slots(p); b++)
            bld(p, b).raw[0x19] &= 0xef;
    };
    // the planet left the story: again in 360 days, or the end the second time
    const auto again_or_end = [&] {
        if (story_get_var(m, 0x1f83) != 0) {
            story_win_mission(game, 0, true);
        } else {
            story_set_var(m, 0x1f83, 1);
            story_start_timer(game, 0x1f85, 0x168);
        }
    };
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x1f84, 0);
        story_set_var(m, 0x1f83, 0);
        story_start_timer(game, 0x1f85, 10);
    }
    if (timer_expired(m, 0x1f85)) {
        int best = 0, best_c20 = 0, offered = 0;
        const int skip = story_resolve_planet(game, 0x215c, 1);
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
            const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
            if (m.at<uint8_t>(r + 0x20) != player(m) ||
                m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(p) * 0x188) <= 0 || p == skip)
                continue;
            int all = 0, c7 = 0, c20 = 0;
            for (int b = 1; b <= slots(p); b++) {
                const BuildingRecord& rb = bld(p, b);
                if (rb.type() == 0 || rb.get<uint16_t>(8) != 0)
                    continue;
                if (rb.type() == 7)
                    c7++;
                else if (rb.type() >= 0x20 && rb.type() <= 0x23)
                    c20++;
                all++;
            }
            if (all > 10 && c7 != 0 && (c20 != 0 || best_c20 == 0)) {
                offered++; // RandomPick_Offer(1) on stream 0
                if (game.rng.draw(0, 1, offered) <= 1) {
                    best_c20 = c20;
                    best = p;
                }
            }
        }
        if (best == 0) {
            story_start_timer(game, 0x1f85, 0x5a);
        } else {
            story_add_planet_id(m, best, 0x1f7c);
            for (int b = 1; b <= slots(best); b++) {
                BuildingRecord& rb = bld(best, b);
                if ((rb.type() == 7 || (rb.type() >= 0x20 && rb.type() <= 0x23)) && rb.get<uint16_t>(8) == 0)
                    rb.raw[0x19] |= 0x10;
            }
            // (var 0x1f83 == 0: PlayVideo of 6:0x1f7d, the screen's)
            story_new_message(game, story_get_var(m, 0x1f83) == 0 ? 0x1aa4 : 0x1f7f, 0);
            story_set_message_param(game, 1, name(story_resolve_planet(game, 0x1f7c, 0)));
            story_fail_objective(game, 0x1f7c, -1);
            story_start_timer(game, 0x1f7c, game.rng.draw(5, 0x14, 0x28)); // (st_elem.cpp 0x3cb)
            story_set_var(m, 0x1f84, 1);
            story_update_objective(game, 0x1f7d, {planet_name(game, best)}, 1);
            planet_set_story_locks(game, 0x1f7c, true);
            m.at<uint8_t>(name(story_resolve_planet(game, 0x1f7c, 0)) + 0x187) = 0; // g_Planet_OwnerLock
        }
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0x1f84) != 0) {
        const int p = story_resolve_planet(game, 0x1f7c, 0);
        if (m.at<uint8_t>(name(p) + 0x20) != player(m)) {
            story_new_message(game, 0x1f84, 0);
            story_highlight_objective(game, 0x1f7d);
            planet_remove_info_tag(game, p, -0x1f7c, false);
            planet_set_story_locks(game, 0x1f7c, false);
            story_remove_planet_id(game, 0x1f7c);
            story_set_var(m, 0x1f84, 0);
            story_highlight_objective(game, 0x1f7d);
            again_or_end();
        } else {
            int barracks = 0;
            for (int b = 1; b <= slots(p); b++) {
                const BuildingRecord& rb = bld(p, b);
                if (rb.type() == 7 && rb.get<uint16_t>(8) == 0 && (rb.raw[0x19] & 1) && !(rb.raw[0x19] & 0x10))
                    barracks++;
            }
            if (barracks > 1) {
                unmark_all(p);
                story_new_message(game, 0x1f7d, 0);
                const auto done = [&](int item) {
                    return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(player(m))) == 5;
                };
                int item = 0x75;
                while (item <= 0x78 && done(item))
                    item++;
                if (item > 0x78) {
                    item = 0x71;
                    while (item <= 0x74 && done(item))
                        item++;
                }
                research_set_status(game, item, 5, -1);
                story_set_message_param(game, 1, 0x982d38 + static_cast<uint32_t>(item) * 0x114); // g_Item_Name
                planet_adjust_morale_penalty(game, p, 0x14);
                story_win_mission(game, 0, true);
            }
        }
    }
    if (timer_expired(m, 0x1f7c)) {
        const int p = story_resolve_planet(game, 0x1f7c, 0);
        for (int k = 0; k < 2; k++) {
            int pick = 0, offered = 0;
            for (int b = 1; b <= slots(p); b++) {
                const BuildingRecord& rb = bld(p, b);
                if (rb.type() == 0 || rb.get<uint16_t>(8) != 0 || (rb.raw[0x19] & 0x10) || rb.type() == 7 || rb.type() == 1)
                    continue;
                offered++; // RandomPick_Offer(1) on stream 5
                if (game.rng.draw(5, 1, offered) <= 1)
                    pick = b;
            }
            if (pick != 0)
                bld(p, pick).raw[0x19] |= 0x10; // (Mission_Log "Bolygo %d, epulet %d ->maffia")
        }
        int total = 0, marked = 0;
        for (int b = 1; b <= slots(p); b++) {
            const BuildingRecord& rb = bld(p, b);
            if (rb.type() != 0 && rb.get<uint16_t>(8) == 0 && (rb.raw[0x19] & 0x10))
                marked++;
            total++;
        }
        const int t = story_pick_by_difficulty(m, 0x78, 0x50, 0x28, 0x14);
        if (marked * 100 / total >= 0x46)
            story_start_timer(game, 0x1f7d, 0x12);
        else
            story_start_timer(game, 0x1f7c, game.rng.draw(5, t, t * 3 / 2)); // (st_elem.cpp 0x421)
    }
    if (timer_expired(m, 0x1f7d)) {
        story_new_message(game, 0x1f7e, 0);
        const int p = story_resolve_planet(game, 0x1f7c, 0);
        story_set_message_param(game, 1, name(p));
        unmark_all(p);
        story_set_planet_owner(game, p, 10, -1);
        planet_set_story_locks(game, -p, false);
        planet_remove_info_tag(game, p, -0x1f7c, false);
        story_highlight_objective(game, 0x1f7d);
        story_set_var(m, 0x1f84, 0);
        story_remove_planet_id(game, 0x1f7c);
        again_or_end();
    }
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

// StoryScript_150 (0x5f5d2f), story 0x96, a virus: a random planet of the player
// (planet id 0x5dd) gets 50 more days of the virus and is infected; message 0x5dd with
// its name; won at once.
void script_150(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x96, true) || !story_just_started(game, 0))
        return;
    story_new_message(game, 0x5dd, 0);
    const int p = story_resolve_planet(game, -player(m), 0);
    story_add_planet_id(m, p, 0x5dd);
    m.at<int16_t>(0x96f5d8 + static_cast<uint32_t>(p) * 0x188) += 0x32; // g_Planet_VirusTime
    planet_infect_with_virus(game, p);
    story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
    planet_add_info_tag(game, p, 100, false);
    story_win_mission(game, 0, true);
}

void script_170(Game& game)
{
    auto& m = game.mem;
    const bool other = race(m) != 3;
    const int first = other ? 0x6a5 : 0x125d, second = other ? 0x6a6 : 0x125e;
    int32_t& msg = m.at<int32_t>(0xba24bc); // g_StoryTrig_MessageID
    if (msg == 0x125d)
        msg = 0x6a5;
    if (msg == 0x125e)
        msg = 0x6a6;
    const auto name = [](int item) { return 0x982d38 + static_cast<uint32_t>(item) * 0x114; }; // g_Item_Name
    const auto status = [&](int item) {
        return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(player(m)));
    };
    if (story_just_started(game, 0)) {
        const int item = count_available_missions(game, -1, 0);
        if (item == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_set_var(m, 0x6a5, item);
            const int cost = m.at<int32_t>(0x982d6c + static_cast<uint32_t>(item) * 0x114) / 2; // g_Item_ResearchCost
            story_set_var(m, 0x6a6, cost);
            story_new_message(game, first, 0x32);
            story_set_var(m, 0x6ad, 1);
            story_set_message_param(game, 1, name(item));
            story_set_event_param(game, 2, cost);
        }
    }
    if (trig(m, kTrigDaily) && status(story_get_var(m, 0x6a5)) == 5) {
        if (story_get_var(m, 0x6ad) == 1)
            story_remove_messages(game, first);
        else if (story_get_var(m, 0x6ad) == 2)
            story_remove_messages(game, other ? 0x6a6 : 0x125e);
    }
    if (answered(m, 0x6a5, 2) || answered(m, 0x6a6, 2) || answered(m, 0x125d, 2) || answered(m, 0x125e, 2)) {
        player_money(game, static_cast<double>(-story_get_var(m, 0x6a6))); // (line 0xe01)
        research_set_status(game, story_get_var(m, 0x6a5), 5, player(m));
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x6a5, 3) || answered(m, 0x125d, 3)) {
        story_start_timer(game, 0x6a5, 0x8c);
        story_set_var(m, 0x6ad, 0);
    }
    if (expired(m, 0x6a5) || answered(m, 0x6a6, 4) || expired(m, 0x6a6) || expired(m, 0x125d) ||
        answered(m, 0x125e, 4) || expired(m, 0x125e))
        story_win_mission(game, 0, true);
    if (timer_expired(m, 0x6a5)) {
        const int item = story_get_var(m, 0x6a5);
        if (status(item) < 5) {
            story_new_message(game, second, 0x32);
            story_set_var(m, 0x6ad, 2);
            story_set_message_param(game, 1, name(item));
            story_set_event_param(game, 2, story_get_var(m, 0x6a6));
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (answered(m, 0x6a6, 2) || answered(m, 0x125e, 2)) {
        int pay = static_cast<int>(get_empire_money(game, player(m), 0));
        if (story_get_var(m, 0x6a6) < pay)
            pay = story_get_var(m, 0x6a6);
        player_money(game, static_cast<double>(-pay)); // (line 0xe01)
        story_win_mission(game, 0, true);
    }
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

// 316 (0x614847), story 0x13c: one of the player's planets (Story_ResolvePlanet(-player),
// up to 9 tries for one with radar) gets message 0xc58 (race 3: 0x1040), radar
// level 2 and 360 days (timer 0xc59); no such planet: the end. When the time is up the
// planet still the player's gives message 0xc59; its radar level is then 1 if it is
// the player's, else 0.
void script_316(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x13c, true))
        return;
    const auto radar = [&](int p) -> uint8_t& { return m.at<uint8_t>(0x96f58e + static_cast<uint32_t>(p) * 0x188); }; // g_Planet_RadarLevel
    const auto owner = [&](int p) { return static_cast<int>(m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(p) * 0x188)); }; // g_PlanetOwnerIDs
    if (story_just_started(game, 0)) {
        int tries = 10, p;
        do {
            p = story_resolve_planet(game, -player(m), 0);
            tries--;
        } while (tries != 0 && p != 0 && radar(p) == 0);
        if (tries == 0 || p == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, m.at<int32_t>(0x712664) == 3 ? 0x1040 : 0xc58, 0); // g_SelectedRaceIndex
            story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
            story_start_timer(game, 0xc59, 0x168);
            story_add_planet_id(m, p, 0xc59);
            story_fail_objective(game, 0xc59, -1);
            radar(p) = 2;
        }
    }
    if (timer_expired(m, 0xc59)) {
        const int p = story_resolve_planet(game, 0xc59, 0);
        if (owner(p) == player(m)) {
            story_new_message(game, 0xc59, 0);
            story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
        }
        radar(p) = owner(p) == player(m) ? 1 : 0;
        story_win_mission(game, 0, true);
    }
}

// 403 (0x63d61a), story 0x193, the pirate planet's guards (started by story 816):
// planet 0xfbf (owner 10) is guarded by up to 4 fleets 0xfbe..0xfc1. Daily: with the
// planet taken, the guards still able (+0x5c) are sent at it (order 2, 1), and 60 days
// on (timer 0xfc3) they are gone and the story won; without any guard able it is won at
// once. The guards pick a player fleet within 50 of the planet and of themselves (a
// weighted draw on stream 5 over 2505 - distance², 4 sums) and chase it (order 2, 2);
// none picked: a chase is stopped. Every 30 days (0xfc6) the idle guards patrol to the
// next of 8 points 60 around the planet; every 150 days (0xfc7) a lost guard comes
// back (one of them by stream 5 draws) at the planet: 3 x design 3, 8 x design 2 and
// 3 units of design 1.
void script_403(Game& game)
{
    auto& m = game.mem;
    const auto pf = [&](int f, uint32_t off) {
        float v;
        std::memcpy(&v, game.fleet(f) + off, 4);
        return v;
    };
    const auto pi16 = [&](int f, uint32_t off) {
        int16_t v;
        std::memcpy(&v, game.fleet(f) + off, 2);
        return v;
    };
    const auto pi32 = [&](int f, uint32_t off) {
        int32_t v;
        std::memcpy(&v, game.fleet(f) + off, 4);
        return v;
    };
    const auto owner = [&](int p) { return m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(p) * 0x188); };
    const auto px = [&](int p) { return m.at<float>(0x96f538 + static_cast<uint32_t>(p) * 0x188); };
    const auto py = [&](int p) { return m.at<float>(0x96f53c + static_cast<uint32_t>(p) * 0x188); };
    const auto ftol = [](double v) { return static_cast<int>(v); };
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xfc7, 0x19);
        story_start_timer(game, 0xfc6, 0xc);
    }
    if (trig(m, kTrigDaily)) {
        struct Sum { int count = 0, sum = 0, stream = 5; } sums[4];
        int target[4] = {}, guard[4] = {};
        const int nf = m.at<int32_t>(0x993a58); // g_FleetCount
        for (int i = 1; i <= nf; i++) {
            const int id = pi16(i, 0x16);
            if (game.fleet(i)[0x15] == 10 && id >= 0xfbe && id < 0xfc2)
                guard[id - 0xfbe] = i; // (0xfc2 lands on the loop's own counter)
        }
        int able = 0, unable = 1;
        const int p = story_resolve_planet(game, 0xfbf, 0);
        if (owner(p) != 10) {
            unable = 0;
            for (int k = 0; k < 4; k++) {
                if (guard[k] == 0)
                    continue;
                if (pi32(guard[k], 0x5c) != 0) {
                    able = 1;
                    fleet_set_order(game, guard[k], 2, 1, std::bit_cast<uint32_t>(static_cast<float>(p)), 0);
                    target[k] = -1;
                } else {
                    unable = 1;
                }
            }
            if (!able && !unable) {
                story_win_mission(game, 0, true);
            } else if (story_get_var(m, 0xfc3) == 0) {
                story_start_timer(game, 0xfc3, 0x3c);
                story_set_var(m, 0xfc3, 1);
            }
        } else if (story_get_var(m, 0xfc3) != 0) {
            story_timer_stop(game, 0xfc3);
            story_set_var(m, 0xfc3, 0);
        }
        if (timer_expired(m, 0xfc3)) {
            for (int k = 0; k < 4; k++)
                if (guard[k] != 0)
                    fleet_delete(game, guard[k]);
            story_win_mission(game, 0, true);
        }
        for (int i = 1; i <= m.at<int32_t>(0x993a58); i++) {
            if (game.fleet(i)[0x15] != player(m))
                continue;
            const int dx = ftol(static_cast<double>(pf(i, 0x30)) - px(p));
            const int dy = ftol(static_cast<double>(pf(i, 0x34)) - py(p));
            if (dx * dx + dy * dy >= 0x9c4)
                continue;
            for (int k = 0; k < 4; k++) {
                if (guard[k] == 0 || target[k] < 0)
                    continue;
                const int ex = ftol(static_cast<double>(pf(i, 0x30)) - pf(guard[k], 0x30));
                const int ey = ftol(static_cast<double>(pf(i, 0x34)) - pf(guard[k], 0x34));
                const int d2 = ex * ex + ey * ey;
                if (d2 >= 0x9c4)
                    continue;
                const int w = 0x9c4 - d2 + 5;
                sums[k].count++;
                sums[k].sum += w;
                if (game.rng.draw(sums[k].stream, 1, sums[k].sum) <= w)
                    target[k] = i;
            }
        }
        for (int k = 0; k < 4; k++) {
            const int f = guard[k];
            if (f == 0)
                continue;
            if (target[k] > 0) {
                if (pi16(f, 0x42) != 2)
                    fleet_set_order(game, f, 2, 2, std::bit_cast<uint32_t>(static_cast<float>(target[k])), 0);
            } else if (target[k] == 0 && pi16(f, 0x42) == 2) {
                fleet_set_order(game, f, 0, 0, 0, 0);
            }
        }
    }
    if (timer_expired(m, 0xfc6)) { // the patrol
        story_start_timer(game, 0xfc6, 0x1e);
        const int a = (story_get_var(m, 0xfc7) + 1) % 8;
        constexpr int kOffs[8] = {0, 4, 2, 6, 1, 5, 3, 7};
        story_set_var(m, 0xfc7, a);
        const int p = story_resolve_planet(game, 0xfbf, 0);
        if (owner(p) == 10)
            for (int k = 0; k < 4; k++) {
                const int f = story_resolve_fleet(game, 0xfbe + k, 1);
                if (f == 0 || pi16(f, 0x42) != 0)
                    continue;
                const double ang = static_cast<double>(kOffs[k] + a) * 3.1415 / 4.0;
                const int x = ftol(std::cos(ang) * 60.0 + static_cast<double>(px(p)));
                const int y = ftol(std::sin(ang) * 60.0 + static_cast<double>(py(p)));
                fleet_set_order(game, f, 1, 0, std::bit_cast<uint32_t>(static_cast<float>(x)),
                                std::bit_cast<uint32_t>(static_cast<float>(y)));
            }
    }
    if (timer_expired(m, 0xfc7)) { // a lost guard comes back
        story_start_timer(game, 0xfc7, 0x96);
        int n = 0, pick = -1;
        for (int k = 0; k < 4; k++)
            if (story_resolve_fleet(game, 0xfbe + k, 1) == 0) {
                n++;
                if (game.rng.draw(5, 1, n) <= 1)
                    pick = k;
            }
        if (pick >= 0 && owner(story_resolve_planet(game, 0xfbf, 0)) == 10) {
            char name[0x100];
            std::snprintf(name, sizeof name, game.keyed.get(5, 0xfbe).c_str(), game.keyed.get(5, 0xfbf + pick).c_str());
            const int p = story_resolve_planet(game, 0xfbf, 0);
            story_new_fleet(game, name, 10, 0xfbe + pick, std::bit_cast<float>(0x3da3d70au), 2, p);
            story_add_ships(game, 0xfbe + pick, 3, 3);
            story_add_ships(game, 0xfbe + pick, 2, 8);
            story_add_units(game, 0xfbe + pick, 1, 3);
            // (GameLog "New ship at planet %d"; a cos/sin place 60 around it, unused)
        }
    }
}

// Story_SpaceBattleStarted_Fleet (0x6422b0)(fleet): a space battle started this step
// with the fleet as one of its two (0: any battle)
bool story_battle_started_fleet(const Memory& m, int f)
{
    if (!trig(m, kTrigSpaceBattleStarted))
        return false;
    return f == 0 || m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f; // g_SpaceBattle_Fleet1, 2
}

// 807 (0x620dac), story 0x327: message 0x1ab8; answer 4: 30 days on (timer 0x1f8e)
// message 0x1ab9, answers 5 and 6 end it. Answer 3 to 0x1ab9: 360 days (timer 0x1f86)
// and the planet (0x1f86, else the one nearest the player's capital, owner 0) is
// shown with a date a year on (0x1f87, 360 days). Then: a player fleet within 20 of
// the planet with at most 6 ships of types 5 and 6, 2 of 7 and 8, 20 tanks and no
// other ship is met by fleet 0x1f86 (owner 10, speed 10, the last such fleet attacked);
// no fleet near: message 0x1f87, too big: 0x1f88, and the end. Fleet 0x1f86 beaten:
// message 0x1f8f, else 0x1f8a: answers 3 (var 0x1f86 = 1) and 4 change the relations
// with empire 9 and end it (then pirate fleet 0x1f88 is sent out), 5 gives 60 days
// (timer 0x1f8a) for a player fleet 0x1f8a (with message 0x1f8b and timer 0x1f8f, every
// 30 days: the story ends when none of the player's fleets has design 0x1e79, 0x1e83
// or 0x1e8d). A battle of such a fleet gives +10 space damage and +15 defence.
void script_807(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x327, true))
        return;
    bool pirates = false;
    if (story_just_started(game, 0))
        story_new_message(game, 0x1ab8, 0);
    if (answered(m, 0x1ab8, 4))
        story_start_timer(game, 0x1f8e, 0x1e);
    if (answered(m, 0x1ab8, 5) || answered(m, 0x1ab8, 6))
        story_win_mission(game, 0, true);
    if (timer_expired(m, 0x1f8e))
        story_new_message(game, 0x1ab9, 0);
    if (answered(m, 0x1ab9, 3))
        story_start_timer(game, 0x1f86, 0x168);
    if (answered(m, 0x1ab9, 4))
        story_win_mission(game, 0, true);
    const auto px = [&](int p) { return m.at<float>(0x96f538 + static_cast<uint32_t>(p) * 0x188); }; // g_PlanetXCoordinates_Array
    const auto py = [&](int p) { return m.at<float>(0x96f53c + static_cast<uint32_t>(p) * 0x188); };
    const auto ftol = [](float v) { return static_cast<int>(v); };
    if (timer_expired(m, 0x1f86)) {
        int p = story_resolve_planet(game, 0x1f86, 1);
        if (p == 0) {
            const int home = story_resolve_planet(game, -player(m), 0);
            p = get_nearest_object(game, ftol(px(home)), ftol(py(home)), 0);
            story_add_planet_id(m, p, 0x1f86);
        }
        story_fail_objective(game, 0x1f86, -1);
        story_new_message(game, 0x1f86, 0);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
        story_start_timer(game, 0x1f87, 0x168);
        char date[64];
        std::snprintf(date, sizeof date, "%d.%2d.%2d", m.at<int32_t>(0x990458) + 1, m.at<int32_t>(0x993284), m.at<int32_t>(0x993f08)); // year, month, day
        story_update_objective(game, 0x1f87, {planet_name(game, p), date}, 1);
    }
    if (timer_expired(m, 0x1f87)) {
        story_highlight_objective(game, 0x1f87);
        const int p = story_resolve_planet(game, 0x1f86, 0);
        bool near = false;
        int chosen = 0;
        for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) { // g_FleetCount
            const uint8_t* F = game.fleet(f);
            if (F[0x15] != player(m))
                continue;
            float fx, fy;
            std::memcpy(&fx, F + 0x30, 4);
            std::memcpy(&fy, F + 0x34, 4);
            const int dx = ftol(fx) - ftol(px(p)), dy = ftol(fy) - ftol(py(p)); // Distance2D_Int
            if (static_cast<int>(std::sqrt(static_cast<double>(static_cast<float>(dx * dx + dy * dy)))) >= 0x14)
                continue;
            near = true;
            int small = 0, mid = 0, tanks = 0, other = 0;
            for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
                int16_t holder, d;
                std::memcpy(&holder, game.fleet_unit(u), 2);
                std::memcpy(&d, game.fleet_unit(u) + 2, 2);
                if (holder != f || d == 0x7fff)
                    continue;
                int32_t type;
                std::memcpy(&type, unit_design(game, player(m), d) + 0x48, 4);
                if (type == 5 || type == 6)
                    small++;
                else if (type == 7 || type == 8)
                    mid++;
                else
                    other++;
            }
            for (int k = 1; k <= m.at<int32_t>(0x96df60); k++) { // g_TankStackCount
                const uint32_t st = 0x999fa0 + static_cast<uint32_t>(k) * 8; // g_TankStacks
                const int d = m.at<int16_t>(st + 2);
                if (d != 0x7fff && m.at<int16_t>(st) == f && unit_design(game, player(m), d)[0x36] != 0)
                    tanks += m.at<int32_t>(st + 4);
            }
            if (small <= 6 && mid <= 2 && tanks <= 0x14 && other == 0)
                chosen = f;
        }
        if (!near) {
            story_new_message(game, 0x1f87, 0);
            story_win_mission(game, 0, true);
        } else if (chosen == 0) {
            story_new_message(game, 0x1f88, 0);
            story_win_mission(game, 0, true);
        } else {
            const uint8_t* C = game.fleet(chosen);
            float cx, cy;
            std::memcpy(&cx, C + 0x30, 4);
            std::memcpy(&cy, C + 0x34, 4);
            const int f = story_create_fleet(game, game.keyed.get(5, 0x1f86), 10, 0x1f86, ftol(cx), ftol(cy), 10.0f);
            fleet_set_order(game, f, 2, 2, std::bit_cast<uint32_t>(static_cast<float>(chosen)), 0);
        }
    }
    if (story_space_battle_ended(m, 0x1f86) != 0) {
        const int side = battle_side_of_story(m, 0x1f86);
        const bool won = side != 0 && m.at<int32_t>(0x96e320) == // g_SpaceBattle_Winner (Story_SpaceBattleWon_StoryFleet)
                                          m.at<int32_t>(m.at<uint32_t>(0xba426c) + 0x18 + static_cast<uint32_t>(side - 1) * 0x30);
        if (won) {
            story_new_message(game, 0x1f8f, 0);
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x1f8a, 0);
        }
        story_delete_fleet(game, 0x1f86); // FailStoryEvent
    }
    if (answered(m, 0x1f8a, 3)) {
        story_set_diplomatic_state(game, player(m), 10, 10);
        story_set_diplomatic_state(game, player(m), 9, 12);
        story_set_var(m, 0x1f86, 1);
        pirates = true;
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x1f8a, 4)) {
        story_set_diplomatic_state(game, player(m), 10, 10);
        story_set_diplomatic_state(game, player(m), 9, 16);
        pirates = true;
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x1f8a, 5)) {
        story_set_diplomatic_state(game, player(m), 10, 10);
        story_set_diplomatic_state(game, player(m), 9, 12);
        story_start_timer(game, 0x1f8a, 0x3c);
    }
    if (timer_expired(m, 0x1f8a)) {
        const int f = story_new_fleet(game, game.keyed.get(5, 0x1f8a), player(m), 0x1f8a, 0.1f, 1, 0);
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0); // g_StoryNewFleet_Planet
        story_release_fleet(game, 0x1f8a); // TriggerStoryEvent
        story_new_message(game, 0x1f8b, 0);
        story_start_timer(game, 0x1f8f, 0x1e);
    }
    const auto special = [&] {
        int f = story_find_design_in_fleets(game, player(m), 0x1e79);
        if (f == 0)
            f = story_find_design_in_fleets(game, player(m), 0x1e83);
        if (f == 0)
            f = story_find_design_in_fleets(game, player(m), 0x1e8d);
        return f;
    };
    if (timer_expired(m, 0x1f8f)) {
        if (special() == 0)
            story_win_mission(game, 0, true);
        else
            story_start_timer(game, 0x1f8f, 0x1e);
    }
    if (story_battle_started_with(game, 0) && story_battle_started_fleet(m, special())) {
        m.at<int32_t>(0xba141c) += 10; // g_StoryBonus_SpaceDamageBattle
        m.at<int32_t>(0xba1428) += 15; // g_StoryBonus_SpaceDefenseBattle
    }
    if (pirates) {
        const int f = story_new_fleet(game, game.keyed.get(5, 0x1f88), 10, 0x1f88, 0.0f, 1, 0);
        story_fleet_flags(game, 0x1f88, false, true); // Story_SetFleetStoryMark
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0);
    }
}

// 856 (0x63199f), story 0x358: planet 0x2170 is locked (message 0x2170, 130 days to
// timer 0x2170); a colony made there is undone (owner 0; the player's: notice 0x2170).
// Timer 0x2170: message 0x2171 and 330 days to 0x2171: message 0x2172. Its answers 2
// (50,000) and 3 (30,000) set var 0x2170 and show objective 0x2171; 2, 3 and 4 start
// 1,200 days (timer 0x2179): with empire 5 there, its fleet 0x2171 (speed 0.08) is sent
// near the planet (rand(5, -10, 10) each way) with message 0x2179. Fleet 0x2171 attacks
// the nearest player fleet within 40 (the order's target is the loop's end, fleets + 1:
// the original's). A player fleet reaching the planet becomes 0x2172 (bit 1 of +0x18)
// with message 0x2173 (var 0x2170 set; 0x2174 if its +0x58 is 0) or 0x2177. Message
// 0x2173's answers 5..7 (5 and 6 offered from 5 and 20 at +0x58) set var 0x2173 and 15
// days (0x2173): the fleet's tanks are lost by type (92, 80, 70, 50 in 100; at most 5
// or 20 tanks with answers 5, 6); answer 3 (or 2 to 0x2177 with +0x58) 15 days to
// 0x2175, the same and 5..10 ships lost (65 in 100 each); answer 3 to 0x2174 (or 2 to
// 0x2177) 15 days to 0x2174, ships only (message 0x2175). After 0x2173 or 0x2175: with
// +0x58 message 0x2176 / 0x2178 and design 0x2171 or 0x2172 (rand(5, 0, 1)) for the
// player and the end; else message 0x216f. Answer 4 to 0x2173, 2 to 0x2174 or 3 to
// 0x2177 lets the fleet go.
void script_856(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x358, true))
        return;
    const auto fl = [&](int f) { return game.fleet(f); };
    const auto fi32 = [&](int f, int off) {
        int32_t v;
        std::memcpy(&v, fl(f) + off, 4);
        return v;
    };
    const auto release = [&](int f) {
        fl(f)[0x18] &= 0xfe;
        std::memset(fl(f) + 0x16, 0, 2);
    };
    const auto must_fleet = [&](int id, int line) {
        const int f = story_resolve_fleet(game, id, 0);
        if (f == 0)
            throw StoryCheckFailed("story 856: fleet 0x2172 is gone (check failed, line " + std::to_string(line) + ")");
        return f;
    };
    const auto px = [&](int p) { return m.at<float>(0x96f538 + static_cast<uint32_t>(p) * 0x188); }; // g_PlanetXCoordinates_Array
    const auto py = [&](int p) { return m.at<float>(0x96f53c + static_cast<uint32_t>(p) * 0x188); };
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x2170, 0x82);
        story_new_message(game, 0x2170, 0);
        planet_set_story_locks(game, 0x2170, true);
    }
    if (story_is_special_event(game, 10, 0, 0, 0) && m.at<int32_t>(0xba4238) == story_resolve_planet(game, 0x2170, 0)) { // g_StorySpecial_Data2
        story_set_planet_owner(game, story_resolve_planet(game, 0x2170, 0), 0, -1);
        if (m.at<int32_t>(0xba4234) == player(m)) // g_StorySpecial_Data1
            ui_show_notice(game, game.keyed.get(5, 0x2170), 1);
    }
    if (timer_expired(m, 0x2170)) {
        story_new_message(game, 0x2171, 0);
        // PlayVideo(text 6, 0x2171): the screen's
        story_start_timer(game, 0x2171, 0x14a);
    }
    if (timer_expired(m, 0x2171))
        story_new_message(game, 0x2172, 0); // (two money checks before Story_DisableAnswer are `if (0)`)
    bool paid = false;
    if (answered(m, 0x2172, 2)) {
        player_money(game, -50000.0);
        paid = true;
        story_set_var(m, 0x2170, 1);
        story_start_timer(game, 0x2179, 0x4b0);
    }
    if (answered(m, 0x2172, 3)) {
        player_money(game, -30000.0);
        paid = true;
        story_set_var(m, 0x2170, 1);
        story_start_timer(game, 0x2179, 0x4b0);
    }
    if (answered(m, 0x2172, 4))
        story_start_timer(game, 0x2179, 0x4b0);
    if (paid) {
        const int p = story_resolve_planet(game, 0x2170, 1);
        story_fail_objective(game, 0x2170, -1);
        story_update_objective(game, 0x2171, {planet_name(game, p)}, 1);
    }
    if (timer_expired(m, 0x2179) && m.at<uint8_t>(0x99c625) != 0) { // g_EmpireActiveFlags[5]
        const int f = story_new_fleet(game, game.keyed.get(5, 0x2171), 5, 0x2171, std::bit_cast<float>(0x3da3d70au), 2, 0);
        (void)f;
        const int p = story_resolve_planet(game, 0x2170, 0);
        const int rx = game.rng.draw(5, -10, 10); // (line 0x1760)
        const int ry = game.rng.draw(5, -10, 10);
        const int g2 = story_resolve_fleet(game, 0x2171, 0);
        fleet_set_order(game, g2, 1, 0, std::bit_cast<uint32_t>(static_cast<float>(rx) + px(p)),
                        std::bit_cast<uint32_t>(static_cast<float>(ry) + py(p)));
        story_new_message(game, 0x2179, 0);
    }
    if (trig(m, 0xba24a8) && m.at<int32_t>(0xb84fb0) == 0 && m.at<int32_t>(0xba4250) == 0x2171 && // g_StoryTrig_FleetArrived, ArrivedMoveMode, ArrivedFleetStoryID
        story_get_var(m, 0x2171) == 0)
        story_set_var(m, 0x2171, 1);
    // (a daily Story_GetVar(0x2171) whose value is not used)
    if (const int f = story_resolve_fleet(game, 0x2171, 0); f != 0) {
        int best = 1000;
        const int p = story_resolve_planet(game, 0x2170, 0);
        int i = 1;
        for (; i <= m.at<int32_t>(0x993a58); i++) { // g_FleetCount
            if (fl(i)[0x15] != player(m))
                continue;
            float fx, fy;
            std::memcpy(&fx, fl(i) + 0x30, 4);
            std::memcpy(&fy, fl(i) + 0x34, 4);
            const int dx = static_cast<int>(static_cast<double>(fx) - px(p)); // Distance2D_Rounded
            const int dy = static_cast<int>(static_cast<double>(fy) - py(p));
            const float d = static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(dx * dx)) + static_cast<float>(dy * dy)));
            if (static_cast<int>(d) < best)
                best = static_cast<int>(d);
        }
        if (best < 0x28)
            fleet_set_order(game, f, 2, 2, std::bit_cast<uint32_t>(static_cast<float>(i)), 0); // (the loop's end: the original's)
    } else {
        story_set_var(m, 0x2171, 0);
    }
    if (story_fleet_arrived_at_planet(game, 0, 0x2170) && fl(m.at<int32_t>(0xba33fc))[0x15] == player(m) && // g_StoryTrig_ArrivedFleet
        story_get_var(m, 0x2172) == 0) {
        const int f = m.at<int32_t>(0xba33fc);
        const int16_t id = 0x2172;
        std::memcpy(fl(f) + 0x16, &id, 2);
        fl(f)[0x18] |= 1;
        if (story_get_var(m, 0x2170) == 1)
            story_new_message(game, fi32(f, 0x58) != 0 ? 0x2173 : 0x2174, 0);
        else
            story_new_message(game, 0x2177, 0);
        story_set_var(m, 0x2172, 1);
    }
    if (trig(m, 0xba24b0) && m.at<int32_t>(0xba24bc) == 0x2173) { // g_StoryTrig_MessageStep
        if (const int f = story_resolve_fleet(game, 0x2172, 0); f != 0) {
            const auto disable = [&](int a) { // Story_DisableAnswer
                const int n = m.at<int32_t>(0x9f8a18); // g_StoryMsg_DisabledAnswerCount
                m.at<int32_t>(0x9f8ba0 + static_cast<uint32_t>(n) * 4) = a; // g_StoryMsg_DisabledAnswers
                m.at<int32_t>(0x9f8a18) = n + 1;
            };
            if (fi32(f, 0x58) < 5)
                disable(5);
            if (fi32(f, 0x58) < 0x14)
                disable(6);
        }
    }
    for (int a = 5; a <= 7; a++)
        if (answered(m, 0x2173, a)) {
            story_set_var(m, 0x2173, a - 4);
            story_start_timer(game, 0x2173, 0xf);
        }
    if (answered(m, 0x2173, 3))
        story_start_timer(game, 0x2175, 0xf);
    if (answered(m, 0x2173, 4) || answered(m, 0x2174, 2) || answered(m, 0x2177, 3)) {
        story_set_var(m, 0x2172, 0);
        if (const int f = story_resolve_fleet(game, 0x2172, 0); f != 0)
            release(f);
    }
    if (answered(m, 0x2174, 3))
        story_start_timer(game, 0x2174, 0xf);
    if (answered(m, 0x2177, 2)) {
        if (const int f = story_resolve_fleet(game, 0x2172, 0); f != 0) {
            if (fi32(f, 0x58) != 0)
                story_start_timer(game, 0x2175, 0xf);
            story_start_timer(game, 0x2174, 0xf);
        }
    }
    static constexpr int kLoss[5] = {0, 0x5c, 0x50, 0x46, 0x32}; // tank types 1..4
    // the fleet's tanks lost (at most `limit`, -1: all); the number lost
    const auto lose_tanks = [&](int f, int limit, int line) {
        int total = 0;
        for (int k = 1; k <= m.at<int32_t>(0x96df60); k++) { // g_TankStackCount
            const uint32_t st = 0x999fa0 + static_cast<uint32_t>(k) * 8; // g_TankStacks
            const int d = m.at<int16_t>(st + 2);
            if (d == 0x7fff || m.at<int16_t>(st) != f)
                continue;
            const uint8_t* des = unit_design(game, fl(f)[0x15], d);
            if (des[0x36] == 0)
                continue;
            int32_t type;
            std::memcpy(&type, des + 0x44, 4);
            if (type < 1 || type > 4)
                throw StoryCheckFailed("story 856: a tank of type " + std::to_string(type) + " (assert)");
            const int chance = kLoss[type];
            int lost = 0;
            int n = m.at<int32_t>(st + 4);
            if (limit >= 0) {
                n = std::min(n, limit);
                limit -= n;
            }
            for (int j = 1; j <= n; j++)
                if (game.rng.draw(5, 0, 99) < chance) // (line `line`)
                    lost++;
            (void)line;
            tanks_delete(game, f, d, lost);
            total += lost;
        }
        return total;
    };
    const auto lose_ships = [&](int f) {
        const int n = game.rng.draw(5, 5, 10);
        int lost = 0;
        for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
            int16_t holder, d;
            std::memcpy(&holder, game.fleet_unit(u), 2);
            std::memcpy(&d, game.fleet_unit(u) + 2, 2);
            if (d == 0x7fff || holder != f)
                continue;
            if (game.rng.draw(5, 0, 99) < 0x41 && lost < n) {
                fleet_remove_unit(game, u);
                lost++;
            }
        }
        return lost;
    };
    const auto reward = [&] {
        const int r = game.rng.draw(5, 0, 1);
        story_get_or_add_race_design(game, player(m), r != 0 ? 0x2171 : 0x2172, 3);
    };
    if (timer_expired(m, 0x2173)) {
        const int f = must_fleet(0x2172, 0x17d9);
        release(f);
        story_set_var(m, 0x2172, 0);
        int limit = -1;
        if (story_get_var(m, 0x2173) == 1)
            limit = 5;
        if (story_get_var(m, 0x2173) == 2)
            limit = 0x14;
        const int tanks = lose_tanks(f, limit, 0x17f7);
        if (fi32(f, 0x58) != 0) {
            // PlayVideo(text 6, 0x2176): the screen's
            story_new_message(game, 0x2176, 0);
            story_set_event_param(game, 1, tanks);
            reward();
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x216f, 0);
        }
    }
    if (timer_expired(m, 0x2174)) {
        const int f = must_fleet(0x2172, 0x1810);
        release(f);
        story_set_var(m, 0x2172, 0);
        const int ships = lose_ships(f);
        story_new_message(game, 0x2175, 0);
        story_set_event_param(game, 1, ships);
    }
    if (timer_expired(m, 0x2175)) {
        const int f = must_fleet(0x2172, 0x1825);
        release(f);
        story_set_var(m, 0x2172, 0);
        const int ships = lose_ships(f);
        const int tanks = lose_tanks(f, -1, 0x183f);
        if (fi32(f, 0x58) != 0) {
            // PlayVideo(text 6, 0x2176): the screen's
            story_new_message(game, 0x2178, 0);
            story_set_event_param(game, 1, tanks);
            story_set_event_param(game, 2, ships);
            reward();
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x216f, 0);
        }
    }
}

// 816 (0x625170), story 0x330, a pirate planet: story planet 0x1fe0 becomes the pirates'
// (0xfbf, from fleet.txt with its buildings) and story 403 its guards; the info line
// 0x1fe1. A battle ended with the planet not the pirates': the line removed, and with
// none of the 10 fleets 0xfbe.. left the story is won. Timer 0x1ff7 with the planet
// still theirs: message 0x15ee and 80 days on a fleet 0x1ff9 sets out from it (var
// 0x1ff5 = 1); it arrives: won; beaten by the player: message 0x15ef, 10 days on var
// 0x1ff5 = 2 and won.
void script_816(Game& game)
{
    auto& m = game.mem;
    const auto owner = [&](int p) { return m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(p) * 0x188); };
    if (story_just_started(game, 0)) {
        story_fail_objective(game, 0x1fe0, -1);
        story_add_planet_id(m, story_resolve_planet(game, 0x1fe0, 0), 0xfbf);
        story_fill_planet_from_txt(game, 0x1fe0);
        story_place_starting_buildings(game, 0x1fe0);
        story_start(game, 0x193, false);
        story_update_objective(game, 0x1fe1, {planet_name(game, story_resolve_planet(game, 0x1fe0, 0))}, 1);
        story_set_var(m, 0x1fe1, 1);
    }
    if (story_ground_battle_ended_at(game, 0, 0) || story_space_battle_ended(m, 0) != 0) {
        const int p = story_resolve_planet(game, 0x1fe0, 0);
        if (owner(p) != 10) {
            if (story_get_var(m, 0x1fe1) != 0) {
                story_highlight_objective(game, 0x1fe1);
                planet_remove_info_tag(game, story_resolve_planet(game, 0x1fe0, 0), -0x1fe0, false);
                story_set_var(m, 0x1fe1, 0);
            }
            bool any = false;
            for (int k = 0; k <= 9; k++)
                any = any || story_resolve_fleet(game, 0xfbe + k, 1) != 0;
            if (!any)
                story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x1ff7) && owner(story_resolve_planet(game, 0x1fe0, 0)) == 10) {
        story_new_message(game, 0x15ee, 0);
        story_start_timer(game, 0x1ffd, 0x50);
    }
    if (timer_expired(m, 0x1ffd)) {
        const int p = story_resolve_planet(game, 0x1fe0, 0);
        story_new_fleet(game, game.keyed.get(5, 0x1ff9), 10, 0x1ff9, std::bit_cast<float>(0x3d75c28fu), 2, p);
        story_fleet_leave(game, 0x1ff9);
        story_set_var(m, 0x1ff5, 1);
    }
    if (trig(m, 0xba24a8) && m.at<int32_t>(0xb84fb0) == 0 && m.at<int32_t>(0xba4250) == 0x1ff9) // arrived (order 0)
        story_win_mission(game, 0, true);
    if (space_battle_ended_empire(m, player(m)) != 0 && story_space_battle_ended(m, 0x1ff9) != 0) {
        story_new_message(game, 0x15ef, 0);
        story_start_timer(game, 0x15f3, 10);
    }
    if (timer_expired(m, 0x15f3)) {
        story_set_var(m, 0x1ff5, 2);
        story_win_mission(game, 0, true);
    }
}

// StoryScript_820 (0x625a5a), story 0x334, the pirate base (st_elem.cpp): planet id
// 0x2008 becomes a pirate planet (owner 10); with the player at two planets or more the
// pirates' story (0x335, script_821) starts and the base is tagged; the message read,
// the base is shown (moved out of the player's radar, alerting it) and its raiders
// (fleet 0x2009) set out; seen by radar or 420 days on, a message with the base's name
// (once); taken from the pirates: a reward of 233,984 (0x39210) and the story won.
void script_820(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x334, true))
        return;
    if (story_just_started(game, 0)) {
        const int p = story_resolve_planet(game, 0x2008, 1);
        if (p == 0)
            throw std::logic_error("story 820: no planet 0x2008 (assert, st_elem.cpp 0xaa5)");
        story_set_planet_owner(game, p, 10, -1);
        story_fill_planet_from_txt(game, 0x2008);
        story_place_starting_buildings(game, 0x2008);
        story_start_timer(game, 0x2009, 1);
    }
    if (timer_expired(m, 0x2009)) {
        if (m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4) < 2) { // g_EmpirePlanetCount
            story_start_timer(game, 0x2009, 10);
        } else {
            story_new_message(game, 0x200e, 0);
            story_start(game, 0x335, false);
            story_tag_planet(game, 0x2008, -0x2008, -1);
            story_set_var(m, 0x2011, 0);
        }
    }
    if (trig(m, 0xba24b1) && m.at<int32_t>(0xba24bc) == 0x200e) { // the message read
        story_unhide_planet(game, 0x2008);
        story_set_planet_radar_alert(game, 0x2008, true);
        const int p = story_resolve_planet(game, 0x2008, 0);
        story_find_position_for_new_planet(game, p, 50);
        story_new_fleet(game, game.keyed.get(5, 0x2009), 10, 0x2009, std::bit_cast<float>(0x3d75c28fu), 2, p);
        story_start_timer(game, 0x2011, 420);
    }
    const bool seen = trig(m, 0xba24b3) && m.at<int32_t>(0xb835e8) == story_resolve_planet(game, 0x2008, 0); // g_StoryTrig_RadarPlanet
    if ((seen || timer_expired(m, 0x2011)) && story_get_var(m, 0x2011) == 0) {
        story_new_message(game, 0x200b, 0);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(story_resolve_planet(game, 0x2008, 0)) * 0x188);
        story_fail_objective(game, 0x2008, -1);
        story_set_var(m, 0x2011, 1);
    }
    if (story_ground_battle_ended_at(game, 0, 0x2008) &&
        m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(story_resolve_planet(game, 0x2008, 0)) * 0x188) != 10) {
        story_new_message(game, 0x200d, 0);
        story_set_event_param(game, 1, 0x39210);
        player_money(game, 233984.0); // 0x39210
        story_win_mission(game, 0, true);
    }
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

void story_fleet_bit(Game& game, int id, uint32_t off, uint8_t bit, bool on);

// 311 (0x612baa), story 0x137: with the player holding 4 planets or more, a trader
// (0xfc9, empire 9, marked, blinking, not targetable) sets off for a planet
// (g_StoryNewFleet_Planet) and a raider (0xc27, empire 10) comes at it from the far
// side of that planet, mirrored through the trader's start. A battle of the two pulls
// in the player's fleets within 10 of the trader. After a battle of the raider's: the
// raider gone and the trader alive, message 0xc17 (answer 2 starts story 0x194, answer
// 3 lets the trader go for 13,500); the trader lost, the raider sails off. Later the
// trader gone ends it.
void script_311(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xc1b) != 0)
            throw StoryCheckFailed("story 311: var 0xc1b set (check failed, st_fable.cpp 0x28e)");
        story_set_var(m, 0xc1b, 1);
    }
    if (story_just_started(game, 0)) {
        if (m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4) < 4) { // g_EmpirePlanetCount
            story_win_mission(game, 0, false);
        } else {
            // PlayVideo(text 6, 0xc16): the screen's
            story_new_message(game, 0xc16, 0);
            const int f = story_new_fleet(game, game.keyed.get(5, 0xfc9), 9, 0xfc9, std::bit_cast<float>(0x3cf5c28fu), 1, 0);
            const int target = m.at<int32_t>(0xba2488); // g_StoryNewFleet_Planet
            fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(target)), 0);
            story_fleet_flags(game, 0xfc9, false, true); // Story_SetFleetStoryMark
            story_fleet_bit(game, 0xfc9, 0x52, 0x80, true); // Story_SetFleetBlink
            story_fleet_flags(game, 0xfc9, true, false); // Story_SetFleetNotTargetable
            const double px = m.at<float>(0x96f538 + static_cast<uint32_t>(target) * 0x188);
            const double py = m.at<float>(0x96f53c + static_cast<uint32_t>(target) * 0x188);
            const int x = static_cast<int>(px - (px - static_cast<double>(static_cast<float>(m.at<int32_t>(0xba2494)))) * 2); // g_StoryNewFleet_OffsetX
            const int y = static_cast<int>(-py + static_cast<double>(static_cast<float>(m.at<int32_t>(0xba2490) * 2))); // g_StoryNewFleet_OffsetY
            story_create_fleet(game, game.keyed.get(5, 0xc27), 10, 0xc27, x, y, std::bit_cast<float>(0x3d8f5c29u));
            story_fleet_to_fleet(game, 0xc27, 0xfc9); // LinkStoryEvents
            story_set_var(m, 0xc28, 0);
        }
    }
    if (story_battle_started_with(game, 0xc27) && story_battle_started_with(game, 0xfc9)) {
        const int f = story_resolve_fleet(game, 0xfc9, 0);
        if (f == 0)
            throw StoryCheckFailed("story 311: no fleet 0xfc9 (check failed, st_fable.cpp 0x2a9)");
        story_pull_player_fleets(game, f, false);
    }
    if (battle_side_of_story(m, 0xc27) != 0) { // Story_SpaceBattleEnded_StoryFleet
        if (story_resolve_fleet(game, 0xc27, 1) == 0) {
            if (story_resolve_fleet(game, 0xfc9, 1) != 0) {
                story_fleet_bit(game, 0xfc9, 0x52, 0x80, false);
                story_fleet_bit(game, 0xfc9, 0x53, 1, false); // Story_ClearFleetStoryMark
                story_new_message(game, 0xc17, 0);
                story_set_var(m, 0xc28, 1);
            } else {
                story_win_mission(game, 0, true);
            }
        } else if (story_resolve_fleet(game, 0xfc9, 1) == 0) {
            story_fleet_leave(game, 0xc27); // SuccessMissionObjective
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0xc28) != 0 && story_resolve_fleet(game, 0xfc9, 1) == 0) {
        story_remove_messages(game, 0xc17); // SetObjectDiscovered
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0xc17, 2)) {
        story_start(game, 0x194, false);
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0xc17, 3)) {
        story_fleet_leave(game, 0xfc9);
        player_money(game, 13500.0);
        story_win_mission(game, 0, true);
    }
}

// StoryScript_821 (0x625f08), story 0x335, the pirates' ransom (st_elem.cpp): a pirate
// base (planet id 0x2008, owner 10) sends raiders (fleet 0x200a) after the player's
// trader (fleet 0x200f) as it goes from one of the player's planets to another; a
// battle with them pulls the player's fleets within 10 into it; the trader lost costs
// a ransom of 20,000 + rand(5, 2, 10) * 1000 and a new trader after 90 days; the base
// taken ends it.
void script_821(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x335, true))
        return;
    const auto fleet_i16 = [&](int f, uint32_t off) {
        int16_t v;
        std::memcpy(&v, game.fleet(f) + off, 2);
        return static_cast<int>(v);
    };
    const auto fleet_f = [&](int f, uint32_t off) {
        float v;
        std::memcpy(&v, game.fleet(f) + off, 4);
        return v;
    };
    const auto set_story_id = [&](int f, int16_t id) { std::memcpy(game.fleet(f) + 0x16, &id, 2); };
    const auto go = [&](int q) { // Fleet_SetOrder(trader, 1, 1, planet)
        const int f = story_resolve_fleet(game, 0x200f, 0);
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(q)), 0);
    };
    const auto planets = [&] { return m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4); }; // g_EmpirePlanetCount
    const auto owner = [&](int p) { return m.at<uint8_t>(g::kPlanetRecords + 0x20 + static_cast<uint32_t>(p) * 0x188); };
    int from = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x201b, 10);
        story_set_var(m, 0x2009, 0);
        story_set_var(m, 0x2013, 0);
        story_set_var(m, 0x201b, 1);
        story_set_var(m, 0x201a, 0);
    }
    if (timer_expired(m, 0x201b)) { // a new trader
        if (planets() > 1) {
            const int t = game.rng.draw(5, 0x96, 200); // (line 0xb18)
            story_start_timer(game, 0x2008, t);
            const int p = story_resolve_planet(game, -player(m), 0);
            story_new_fleet(game, game.keyed.get(5, 0x200e), 9, 0x200f, 0.06f, 2, p);
            story_add_ships(game, 0x200f, 8, 1);
            story_fleet_flags(game, 0x200f, true, false);
            story_fleet_flags(game, 0x200f, false, true);
            from = p;
            story_set_var(m, 0x201b, 0);
        } else {
            story_start_timer(game, 0x201b, 10);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x200f, 0)) {
        if (story_get_var(m, 0x201a) != 0) {
            story_delete_fleet(game, 0x200f);
            story_win_mission(game, 0, true);
        } else {
            from = m.at<int32_t>(0xb986c8); // g_StoryTrig_ArrivedTarget
        }
    }
    if (from != 0 && planets() > 1) { // the trader's next planet
        int n = 100, q = 0;
        while (--n != 0) {
            q = story_resolve_planet(game, -player(m), 0);
            if (q != from)
                break;
        }
        if (n == 0) {
            story_set_var(m, 0x2019, 0);
        } else {
            go(q);
            story_set_var(m, 0x2019, q);
        }
    }
    if (trig(m, kTrigDaily)) {
        if (story_resolve_fleet(game, 0x200f, 1) == 0 && story_get_var(m, 0x201b) == 0) {
            if (story_get_var(m, 0x201a) != 0) {
                story_win_mission(game, 0, true);
            } else {
                story_start_timer(game, 0x201b, 0x5a);
                story_set_var(m, 0x201b, 1);
            }
        } else if (story_fleet_idle(game, 0x200f)) {
            if (story_get_var(m, 0x2019) == 0 && planets() > 1)
                story_set_var(m, 0x2019, story_resolve_planet(game, -player(m), 0));
            if (const int q = story_get_var(m, 0x2019); q != 0)
                go(q);
        } else if (const int f = story_resolve_fleet(game, 0x200f, 0);
                   fleet_i16(f, 0x42) == 1 && fleet_i16(f, 0x40) == 1 &&
                   owner(static_cast<int>(fleet_f(f, 0x44))) != player(m)) { // its planet was lost
            const int q = story_resolve_planet(game, -player(m), 0);
            go(q);
            story_set_var(m, 0x2019, q);
        }
        if (owner(story_resolve_planet(game, 0x2008, 0)) != 10) { // the base taken
            if (story_get_var(m, 0x201a) == 0)
                story_fleet_leave(game, 0x200a);
            story_set_var(m, 0x201a, 1);
        }
        if (story_fleet_idle(game, 0x200a)) {
            if (story_resolve_fleet(game, 0x200f, 1) == 0)
                set_story_id(story_resolve_fleet(game, 0x200a, 0), 0x200b);
            else
                story_fleet_to_fleet(game, 0x200a, 0x200f);
        }
        if (story_fleet_idle(game, 0x200b)) { // the raiders back home
            if (owner(story_resolve_planet(game, 0x2008, 0)) == 10)
                story_fleet_go_to_planet(game, 0x200b, 0x2008);
            else
                story_delete_fleet(game, 0x200b);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x200b, 0x2008))
        story_delete_fleet(game, 0x200b);
    if (timer_expired(m, 0x2008) && story_get_var(m, 0x2009) < 3) { // raiders
        if (owner(story_resolve_planet(game, 0x2008, 0)) == 10) {
            story_new_fleet(game, game.keyed.get(5, 0x200a), 10, 0x200a, 0.08f, 2, story_resolve_planet(game, 0x2008, 0));
            story_add_ships(game, 0x200a, 3, story_get_var(m, 0x2013) * 4 + 3);
            story_set_var(m, 0x2013, 0);
            story_add_ships(game, 0x200a, 2, 0x14);
            story_fleet_to_fleet(game, 0x200a, 0x200f);
        }
        story_set_var(m, 0x2009, story_get_var(m, 0x2009) + 1); // ResetStoryValue
    }
    if (story_battle_started_with(game, 0x200a) && story_battle_started_with(game, 0x200f)) {
        const int f = story_resolve_fleet(game, 0x200f, 0);
        if (f == 0)
            throw StoryCheckFailed("story 821: no trader (check failed, st_elem.cpp 0xba6)");
        story_pull_player_fleets(game, f, true);
    }
    bool lost = false;
    if (battle_side_of_story(m, 0x200f) != 0) { // Story_SpaceBattleEnded_StoryFleet
        if (story_resolve_fleet(game, 0x200f, 0) == 0) {
            lost = true;
        } else { // the trader won: the raiders go home
            if (const int g = story_resolve_fleet(game, 0x200a, 1); g != 0) {
                set_story_id(g, 0x200b);
                story_fleet_go_to_planet(game, 0x200b, 0x2008);
            }
            story_start_timer(game, 0x2008, 0x78);
            if (story_get_var(m, 0x2018) == 0) {
                story_new_message(game, 0x200a, 0);
                story_set_var(m, 0x2018, 1);
            }
        }
    }
    if (lost) { // the ransom
        story_new_message(game, 0x2009, 0);
        const int r = game.rng.draw(5, 2, 10) * 1000 + 20000; // (line 0xbef)
        story_set_event_param(game, 1, r);
        story_start_timer(game, 0x201b, 0x5a);
        story_set_var(m, 0x201b, 1);
        story_set_var(m, 0x2013, story_get_var(m, 0x2013) + 1); // ResetStoryValue
        player_money(game, static_cast<double>(-r)); // (line 0xe01)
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

// StoryScript_134 (0x5f1571), story 0x86: an uncharted planet (id 0x53d) shown, with
// its buildings; taken by anyone (a daily look, or the player's fleet arriving) ends
// it, the player's fleet at a free one with message 0x53e.
void script_134(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x86, true))
        return;
    const auto owner = [&](int p) { return m.at<uint8_t>(g::kPlanetRecords + 0x20 + static_cast<uint32_t>(p) * 0x188); };
    if (story_just_started(game, 0)) {
        const int p = story_reveal_nearest_hidden_planet(game);
        story_add_planet_id(m, p, 0x53d);
        story_place_starting_buildings(game, 0x53d);
        story_new_message(game, 0x53d, 0);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
        story_fail_objective(game, 0x53d, -1);
    }
    if (trig(m, kTrigDaily) && owner(story_resolve_planet(game, 0x53d, 0)) != 0)
        story_win_mission(game, 0, true);
    if (story_fleet_arrived_at_planet(game, 0, 0x53d) &&
        game.fleet(m.at<int32_t>(0xba33fc))[0x15] == player(m)) { // g_StoryTrig_ArrivedFleet
        if (owner(story_resolve_planet(game, 0x53d, 0)) == 0)
            story_new_message(game, 0x53e, 0);
        story_win_mission(game, 0, true);
    }
}

void script_501(Game& game)
{
    for (int k = 0; k < 7; k++)
        if (timer_expired(game.mem, 0x1393 + k))
            story_new_message(game, 0x2166 + k, 0);
}

// 854 (0x356, 0x630480 in StoryScript_854's listing), the police: 100 days on, the
// player's planet with the most tanks (over 4) and too few police stations (5,000
// people each) or barracks (7,000) has its tank groups turn to a rebel fleet
// (0x2165); a ground battle with them follows
void script_854(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x215c, 100);
        story_set_var(m, 0x215c, 0);
        const int f = story_new_fleet(game, "dummy", 10, 0x2165, std::bit_cast<float>(0x3d75c28fu), 3, 0);
        story_add_ships(game, 0x2165, 3, 1);
        game.fleet(f)[0x18] |= 1;
        story_set_var(m, 0x2165, 0);
    }
    constexpr int kPolicePeople = 5000, kBarracksPeople = 7000;
    const auto rec = [](int p) { return g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188; };
    // the planet's built (+8 == 0), working (+0x19 bit 1) buildings of a type
    const auto count_built = [&](int p, int type) {
        int n = 0;
        for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); b++) { // g_Planet_BuildingSlotsUsed
            const BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
            if (r.type() == type && r.get<uint16_t>(8) == 0 && (r.raw[0x19] & 1))
                n++;
        }
        return n;
    };
    int revolt_now = 0; // the planet whose tanks turned in this pass
    int best = 0;
    bool revolt = false;
    if (timer_expired(m, 0x215c)) {
        best = story_resolve_planet(game, 0x215c, 1);
        const int skip = story_resolve_planet(game, 0x1f7c, 1);
        int best_tanks = 0;
        if (best == 0) {
            for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
                if (m.at<uint8_t>(rec(p) + 0x20) != player(m) ||
                    m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(p) * 0x188) <= 0 ||
                    p == skip)
                    continue;
                const int police = count_built(p, 6), barracks = count_built(p, 7);
                const int tanks = m.at<int32_t>(rec(p) + 0x58);
                const int pop = m.at<int32_t>(rec(p) + 0x28);
                if (tanks >= 5 && pop > police * kPolicePeople && pop > barracks * kBarracksPeople &&
                    (best == 0 || best_tanks < tanks)) {
                    best = p;
                    best_tanks = tanks;
                }
            }
        }
        // (Mission_Log "Best planet: %d tank num: %d")
        if (story_get_var(m, 0x215c) == 3) {
            story_new_message(game, 0x215f, 0);
            story_win_mission(game, 0, true);
        } else {
            revolt = best != 0 && m.at<int32_t>(rec(best) + 0x58) >= 5;
            story_start_timer(game, 0x215c, game.rng.draw(5, 0x50, 0xb4)); // (line 0x1610)
        }
    }
    if (revolt) {
        const int planet = best;
        bool turned = false;
        int f = story_resolve_fleet(game, 0x2165, 0);
        if (f == 0) {
            f = story_new_fleet(game, "dummy", 10, 0x2165, std::bit_cast<float>(0x3d75c28fu), 3, 0);
            story_add_ships(game, 0x2165, 3, 1);
            game.fleet(f)[0x18] |= 1;
        }
        std::vector<std::pair<int, int>> rebel_design; // the player's design -> empire 10's copy
        const int most = m.at<int32_t>(rec(planet) + 0x58) < 7 ? 1 : 2;
        int taken = 0;
        bool again = true;
        while (taken < most && again) {
            again = false;
            // RandomPick_Offer(5): each fitting group in turn, rand(1, k) <= 1
            int pick = -1, seen = 0;
            for (int i = 0; i < m.at<int32_t>(grwar_battle(planet) + 0x180); i++) {
                const GroundUnit* u = grwar_unit(game, planet, i);
                if (!u)
                    continue;
                const uint32_t fl = u->get<uint32_t>(0x188);
                if ((fl & 2) || (fl & 0x40000000) || (u->get<uint8_t>(0x18c) & 4)) // IsUnitReadyForCombat
                    continue;
                if (u->get<int32_t>(0x194) != player(m) || (fl & 0x4000000) || (fl & 0x20000) ||
                    u->get<int32_t>(0x190) + taken > most)
                    continue;
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    pick = i;
            }
            if (pick < 0)
                continue;
            GroundUnit& u = *grwar_unit(game, planet, pick);
            const int members = u.get<int32_t>(0x190);
            taken += members;
            turned = true;
            again = true;
            tanks_remove(game, -planet, u.get<int32_t>(0x15c), members);
            if (!(u.get<uint32_t>(0x188) & 0x4000000) && !(u.get<uint32_t>(0x188) & 0x20000)) {
                u.set<int32_t>(0x194, 10); // GrWar_UpdateSelectionID
                u.set<int32_t>(0x198, 10);
            }
            for (int k = 0; k < members; k++)
                u.list19c.at(static_cast<std::size_t>(k)) = f;
            u.raw[0x285] = 1;
            m.at<uint8_t>(grwar_battle(planet) + 0x8cc) = 0; // the winner no longer known
            const int design = u.get<int32_t>(0x15c);
            int copy = 0;
            for (const auto& [from, to] : rebel_design)
                if (from == design)
                    copy = to;
            if (copy == 0) {
                copy = unit_design_allocate_slot(game, 10, 0);
                std::memcpy(unit_design(game, 10, copy), unit_design(game, player(m), design), 0x84); // UnitDesign_WriteSlot
                rebel_design.push_back({design, copy});
            }
            u.set<int32_t>(0x15c, copy);
        }
        if (turned) {
            if (story_resolve_planet(game, 0x215c, 1) == 0)
                story_add_planet_id(m, planet, 0x215c);
            story_fail_objective(game, 0x215c, -1);
            // (var 0x2164 == 0: PlayVideo of 6:0x215d, the screen's)
            story_set_var(m, 0x2164, 1);
            m.at<int32_t>(0x98fd50) = 3;      // g_RequestedViewMode: the planet's ground war
            m.at<int32_t>(0x96df64) = planet; // g_Starmap_TargetPlanetID
            m.at<int32_t>(0xba42b8) = planet; // g_GrWar_SkipUpdatePlanet
            set_game_paused(game, true, false);
            revolt_now = planet;
            m.at<int32_t>(0xba144c) = 1; // g_Story_TanksTurnedMessage
            story_set_var(m, 0x215c, story_get_var(m, 0x215c) + 1); // ResetStoryValue
        }
    }
    // g_StoryTrig_GroundBattleEnded on the revolt's planet (var 0x2165): the police
    // fight again, and a message by the count of revolts
    if (trig(m, 0xba24ac) && m.at<int32_t>(0xb84f90) == story_get_var(m, 0x2165)) {
        m.at<int32_t>(0xba144c) = 0; // g_Story_TanksTurnedMessage
        const int planet = m.at<int32_t>(0xb84f90);
        story_set_var(m, 0x2165, 0);
        // (Mission_Log)
        if (story_get_var(m, 0x215c) == 1)
            story_new_message(game, 0x215c, 0);
        else if (story_get_var(m, 0x215c) == 2)
            story_new_message(game, 0x215d, 0);
        story_set_message_param(game, 1, rec(planet));
        for (int i = 0; i < m.at<int32_t>(grwar_battle(planet) + 0x180); i++) {
            GroundUnit* u = grwar_unit(game, planet, i);
            if (u && u->get<int32_t>(0x194) == player(m))
                u->set<uint32_t>(0x188, u->get<uint32_t>(0x188) & ~(4u | 0x900u)); // SetPlanetObjectFlag(0), ClearUnitScriptFlag
        }
    }
    if (trig(m, 0xba24b1) && m.at<int32_t>(0xba24bc) == 0x215c)
        story_update_objective(game, 0x215d, {planet_name(game, story_resolve_planet(game, 0x215c, 0))}, 1);
    const bool started_here = trig(m, 0xba24aa) && m.at<uint8_t>(rec(m.at<int32_t>(0xb84f90)) + 0x20) == player(m) &&
                              story_get_var(m, 0x2164) != 0; // Story_GroundBattleStarted_At(0, 0)
    if (started_here || revolt_now != 0) {
        // the player's groups each fight with the police's chance: 80 * police * 5000 /
        // (people + 1) percent, 25 .. 75 (SetPlanetObjectFlag(1): +0x188 bit 4)
        const int planet = trig(m, 0xba24aa) ? m.at<int32_t>(0xb84f90) : revolt_now;
        story_set_var(m, 0x2165, planet);
        const int police = count_built(planet, 6);
        int chance = police * kPolicePeople * 0x50 / (m.at<int32_t>(rec(planet) + 0x28) + 1);
        chance = chance < 0x19 ? 0x19 : (chance > 0x4b ? 0x4b : chance);
        // (Mission_Log "Ground battle on %d (%s), police: ..."; the cheat mode's notice)
        for (int i = 0; i < m.at<int32_t>(grwar_battle(planet) + 0x180); i++) {
            GroundUnit* u = grwar_unit(game, planet, i);
            if (u && u->get<int32_t>(0x194) == player(m) && game.rng.draw(5, 1, 100) > chance) // (line 0x16ce)
                u->set<uint32_t>(0x188, u->get<uint32_t>(0x188) | 4);
        }
    }
    // daily after a revolt: enough police (0x215e) or barracks (0x2161) end the story,
    // as does losing the planet
    if (trig(m, kTrigDaily) && story_get_var(m, 0x2164) != 0) {
        const int p = story_resolve_planet(game, 0x215c, 0);
        if (m.at<uint8_t>(rec(p) + 0x20) == player(m)) {
            const int police = count_built(p, 6), barracks = count_built(p, 7);
            const int pop = m.at<int32_t>(rec(p) + 0x28);
            if (pop < police * kPolicePeople) {
                story_new_message(game, 0x215e, 0);
                story_set_message_param(game, 1, rec(p));
                story_win_mission(game, 0, true);
            } else if (pop < barracks * kBarracksPeople) {
                story_new_message(game, 0x2161, 0);
                story_set_message_param(game, 1, rec(p));
                story_win_mission(game, 0, true);
            }
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x2165)) {
        story_new_message(game, 0x215e, 0);
        story_win_mission(game, 0, true);
    }
}

// 680 (0x2a8, in 0x640dac's listing), the human campaign's line: the stories it starts,
// one after another, on timers of Story_GetValue days, and the win after story 0x35a
void script_680(Game& game)
{
    auto& m = game.mem;
    const auto ended = [&](int32_t id, int32_t value) {
        return trig(m, 0xba24b4) && m.at<int32_t>(0xba4254) == id && m.at<int32_t>(0xb84fa8) == value;
    };
    const auto next_timer = [&](int32_t id) { story_start_timer(game, id, story_get_value(game, id)); };
    if (story_just_started(game, 0)) {
        story_start(game, 0x1f5, false);
        story_start(game, 0x356, false);
        story_start_timer(game, 0x1393, 300);
        next_timer(0x1a91);
    }
    if (timer_expired(m, 0x1a91)) {
        story_start(game, 0x326, false);
        story_start_timer(game, 0x1395, 300);
        next_timer(0x1a92);
    }
    if (timer_expired(m, 0x1a92)) {
        story_start(game, 0x334, false);
        story_start_timer(game, 0x1397, 300);
        next_timer(0x1a93);
    }
    if (timer_expired(m, 0x1a93)) {
        story_start_timer(game, 0x1398, 300);
        story_set_special_empire_status(game);
        story_new_message(game, 0x1ab1, 0);
        story_start(game, 0x330, false);
        next_timer(0x1a95);
    }
    if (ended(0x330, 1))
        story_start(game, 0x327, false);
    if (timer_expired(m, 0x1a95))
        story_start(game, 0x358, false);
    if (ended(0x358, 1))
        next_timer(0x1a96);
    if (timer_expired(m, 0x1a96))
        story_start(game, 0x359, false);
    if (ended(0x359, 1))
        next_timer(0x1a97);
    if (timer_expired(m, 0x1a97))
        story_start(game, 0x35a, false);
    if (ended(0x35a, 1))
        story_win_mission(game, 0, true);
}

// 23 (0x5e859e), story 23: a pirate (empire 9) fleet 0xe7 runs from the player; after
// 160 + 40 a difficulty days an escort 0xe8 comes for it from one of the player's
// planets. The escort reaching it: 0xe8 (the escort takes its name and story id), it
// sails off. Destroyed by the player: 0xe9 (14,000) or before the escort 0xea
// (25,000); the escort destroyed: 0xec, it sails off; special event 0x10: 0xeb.
void script_23(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        constexpr int kSpeed[5] = {0, 6, 7, 7, 8}; // by g_Difficulty
        const int difficulty = m.at<int32_t>(0x712668);
        const int f = story_new_fleet(game, game.keyed.get(5, 0xe7), 9, 0xe7,
                                      static_cast<float>(kSpeed[difficulty]), 1, 0);
        story_add_ships(game, 0xe7, 3, 2);
        story_new_message(game, 0xe7, 0);
        story_start_timer(game, 0xe7, difficulty * 0x28 + 0xa0);
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0);
        story_set_var(m, 0xe8, 1);
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0xe8) != 0) {
        const int f = story_resolve_fleet(game, 0xe7, 0);
        if (f == 0)
            throw StoryCheckFailed("story 23: no fleet 0xe7 (check failed, st_begin.cpp 0x91e)");
        const auto fpos = [&](int k, uint32_t off) { float v; std::memcpy(&v, game.fleet(k) + off, 4); return static_cast<double>(v); };
        int planet = 0, fleet = 0, pd = 1000000, fd = 1000000;
        const int pl = player(m);
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
            const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
            if (m.at<uint8_t>(r + 0x20) != pl ||
                m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(pl) * 2 + static_cast<uint32_t>(p) * 0x188) < 0)
                continue;
            const int dx = static_cast<int32_t>(m.at<float>(r + 0x18) - fpos(f, 0x30));
            const int dy = static_cast<int32_t>(m.at<float>(r + 0x1c) - fpos(f, 0x34));
            if (dx * dx + dy * dy < pd) {
                planet = p;
                pd = dx * dx + dy * dy;
            }
        }
        if (planet == 0)
            throw StoryCheckFailed("story 23: the player has no planet (check failed bbest)");
        for (int k = 1; k <= m.at<int32_t>(0x993a58); k++) {
            if (game.fleet(k)[0x15] != pl)
                continue;
            const int dx = static_cast<int32_t>(fpos(k, 0x30) - fpos(f, 0x30));
            const int dy = static_cast<int32_t>(fpos(k, 0x34) - fpos(f, 0x34));
            if (dx * dx + dy * dy < fd) {
                fleet = k;
                fd = dx * dx + dy * dy;
            }
        }
        if (fd <= 0x90) {
            flee_from(game, f, static_cast<float>(fpos(fleet, 0x30)), static_cast<float>(fpos(fleet, 0x34)), 0x959);
        } else if (pd < 100) {
            const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(planet) * 0x188;
            flee_from(game, f, m.at<float>(r + 0x18), m.at<float>(r + 0x1c), 0x93f);
        } else {
            fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(planet)), 0);
        }
    }
    if (timer_expired(m, 0xe7)) {
        const int f = story_resolve_fleet(game, 0xe7, 0);
        if (f == 0)
            throw StoryCheckFailed("story 23: no fleet 0xe7 (check failed, st_begin.cpp 0x962)");
        const int home = story_resolve_planet(game, -player(m), 0);
        const int e = story_new_fleet(game, game.keyed.get(5, 0xe8), 9, 0xe8, 0.0f, 2, home);
        story_add_ships(game, 0xe8, 3, 3);
        story_add_ships(game, 0xe8, 2, 5);
        fleet_set_order(game, e, 1, 2, std::bit_cast<uint32_t>(static_cast<float>(f)), 0);
        story_set_var(m, 0xe7, 1);
    }
    if (trig(m, 0xba24a8) && m.at<int32_t>(0xb84fb0) == 2 && m.at<int32_t>(0xba4250) == 0xe8 && // g_StoryTrig_FleetArrived, move mode, fleet
        m.at<int32_t>(0xba247c) == 0xe7) {                                                      // its target
        if (const int e = story_resolve_fleet(game, 0xe8, 0); e != 0) {
            const int16_t id = 0xe7;
            std::memcpy(game.fleet(e) + 0x16, &id, 2);
        }
        const int f = story_resolve_fleet(game, 0xe7, 0);
        if (f == 0)
            throw StoryCheckFailed("story 23: no fleet 0xe7 (check failed, st_begin.cpp 0x976)");
        std::memset(game.fleet(f) + 0x3c, 0, 4);
        const std::string name = game.keyed.get(5, 0xe7);
        std::memcpy(game.fleet(f), name.c_str(), name.size() + 1); // strcpy
        story_new_message(game, 0xe8, 0);
        story_fleet_leave(game, 0xe7);
        story_set_var(m, 0xe8, 0);
    }
    if (battle_side_of_story(m, 0xe8) != 0 && story_resolve_fleet(game, 0xe8, 0) == 0) {
        story_new_message(game, 0xec, 0);
        story_fleet_leave(game, 0xe7);
        story_set_var(m, 0xe8, 0);
    }
    if (battle_side_of_story(m, 0xe7) != 0 && story_resolve_fleet(game, 0xe7, 0) == 0) {
        if (story_get_var(m, 0xe7) == 0) {
            story_new_message(game, 0xea, 0);
            player_money(game, 25000.0);
        } else {
            story_new_message(game, 0xe9, 0);
            player_money(game, 14000.0);
        }
        story_win_mission(game, 0, true);
    }
    if (trig(m, 0xba24b6) && m.at<int32_t>(0xba33f8) == 0x10 && m.at<int32_t>(0xba4234) == 0xe7) { // special event 0x10
        story_new_message(game, 0xeb, 0);
        story_win_mission(game, 0, true);
    }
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

// 117 (0x5ec9fb), story 0x75: an empire at peace (not 5; var 0x493; it must exist, be
// discovered and have no trade agreement with the player) offers one (message 0x493,
// 40 days, the two races' names). Daily: an agreement made meanwhile ends it. Answer 2:
// the agreement both ways, relations +8 with it and +3 with empire 9. Answer 3 or the
// message expiring: -1 with empire 9.
void script_117(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x75, true))
        return;
    const auto trade = [&](int a, int b) -> uint8_t& {
        return m.at<uint8_t>(0x9fc174 + static_cast<uint32_t>(a) * 0x2d2 + static_cast<uint32_t>(b) * 0x26); // g_DiplomacyMatrix_TradeAgreement
    };
    if (story_just_started(game, 0)) {
        const int e = empire_pick_random_at_peace(game, 5, 0);
        if (e == 0)
            throw StoryCheckFailed("story 117: no empire at peace (check failed, line 0x3b5)");
        if (m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player(m)) * 0x13 + static_cast<uint32_t>(e)) == 0) // g_EmpireDiscoveryMatrix
            throw StoryCheckFailed("story 117: the empire is not discovered (check failed, line 0x3b6)");
        if (trade(player(m), e) != 0)
            throw StoryCheckFailed("story 117: a trade agreement already (check failed, line 0x3b7)");
        story_set_var(m, 0x493, e);
        story_new_message(game, 0x493, 0x28);
        story_set_message_param(game, 1, race_name(game, player(m))); // g_Empire_RaceNames_Array
        story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x493)));
    }
    if (trig(m, kTrigDaily) && trade(player(m), story_get_var(m, 0x493)) != 0) {
        story_remove_messages(game, 0x493); // SetObjectDiscovered
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x493, 2)) {
        const int e = story_get_var(m, 0x493);
        trade(e, player(m)) = 1;
        trade(player(m), e) = 1;
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x493), 8);
        story_set_diplomatic_state(game, player(m), 9, 3);
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x493, 3) || expired(m, 0x493)) {
        story_set_diplomatic_state(game, player(m), 9, -1);
        story_win_mission(game, 0, true);
    }
}

// 118 (0x5ece35): a space battle the player won against empire 9 (with 0x12e
// running, once per story var 0xbcd)
void script_118(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x49d, 0);
        story_set_var(m, 0x49e, 0);
    }
    if (space_battle_ended_empire(m, player(m)) == 0 || space_battle_ended_empire(m, 9) == 0 ||
        m.at<int32_t>(0x96e320) != player(m)) // g_SpaceBattle_Winner
        return;
    const int side = space_battle_ended_empire(m, 9);
    const uint32_t rec = m.at<uint32_t>(0xba426c) + static_cast<uint32_t>(side - 1) * 0x30;
    bool same = false;
    if (story_is_running(game, 0x12e, false) && story_get_var(m, 0xbcd) == m.at<int32_t>(rec + 0x24))
        same = true;
    if (m.at<int32_t>(rec + 0x24) < 10000 || m.at<int32_t>(rec + 0x24) > 11000 || same)
        return;
    int32_t a = story_get_var(m, 0x49d);
    int32_t b = story_get_var(m, 0x49e);
    story_set_var(m, 0x49d, ++a);
    if (a == 5) { // the fifth win: only the message
        story_new_message(game, 0x4a7, 0);
        return;
    }
    if (game.rng.draw(5, 1, 3) != 1) // (line 0x401)
        return;
    story_set_var(m, 0x49e, ++b);
    story_new_message(game, 0x49d, 0);
    const int reward = game.rng.draw(5, 3, 5) * 2000; // (line 0x406)
    story_set_event_param(game, 1, reward);
    player_money(game, static_cast<double>(reward)); // (line 0xe01)
}

// g_StoryTrig_MessageAnswered for message id with the answer
bool answered(const Memory& m, int32_t id, int32_t answer)
{
    return trig(m, kTrigMessageAnswered) && m.at<int32_t>(0xba24bc) == id && m.at<int32_t>(0xb835f0) == answer;
}

// g_StoryTrig_MessageExpired for message id (0: any)
bool expired(const Memory& m, int32_t id)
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

// 4 (0x5e0607), story 4: a virus ship (fleet 0x29, empire 10) for the player's planet
// with the most buildings (story planet 0x29). Message 0x29 (100 days): answer 7 pays
// 7,000 and ends it; 4, 6 or the message expiring sends the ship, while the planet is
// still the player's, from around it (Story_NewFleet mode 1) to a point short of it by
// 1/5/15/25 (difficulty), and once there a timer (60/30/20/10 days) until it infects
// the planet (+20 virus time, Planet_InfectWithVirus, message 0x2c) and sails off.
// The ship destroyed in a space battle it lost: message 0x2a before the infection;
// after it, message 0x2e and the planet's virus time cut to at most 5.
void script_4(Game& game)
{
    auto& m = game.mem;
    const auto rec = [](int p) { return g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188; };
    const auto owner = [&](int p) { return static_cast<int>(m.at<uint8_t>(rec(p) + 0x20)); };
    const auto virus = [&](int p) -> int16_t& { return m.at<int16_t>(rec(p) + 0xb8); }; // g_Planet_VirusTime
    const int diff = m.at<int32_t>(0x712668); // g_Difficulty
    if (story_just_started(game, 0)) {
        int best = 0, most = 0;
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) // g_MaxPlanets_Global
            if (owner(p) == player(m) && most < g::Planet_BuildingCount(m, p)) {
                best = p;
                most = g::Planet_BuildingCount(m, p);
            }
        if (best == 0)
            throw StoryCheckFailed("story 4: the player has no planet with buildings (check failed, st_begin.cpp 0x157)");
        story_add_planet_id(m, best, 0x29);
        story_new_message(game, 0x29, 100);
        story_flag_put(m, 0x29, 0);
    }
    if (answered(m, 0x29, 7)) {
        player_money(game, -7000.0); // (story.cpp line 0xe01)
        story_win_mission(game, 0, true);
    }
    if (answered(m, 0x29, 4) || answered(m, 0x29, 6) || expired(m, 0x29)) {
        if (owner(story_resolve_planet(game, 0x29, 0)) == player(m)) {
            const int p = story_resolve_planet(game, 0x29, 0);
            const int f = story_new_fleet(game, game.keyed.get(5, 0x29), 10, 0x29, 0.04f, 1, p << 16);
            story_update_objective(game, 0x29, {}, 1);
            const float px = m.at<float>(rec(p) + 0x18), py = m.at<float>(rec(p) + 0x1c);
            float fx, fy;
            std::memcpy(&fx, game.fleet(f) + 0x30, 4);
            std::memcpy(&fy, game.fleet(f) + 0x34, 4);
            const float dx = px - fx, dy = py - fy;
            float dist = static_cast<float>(std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy));
            if (dist == 0.0f)
                dist = 1.0f;
            const float short_by = static_cast<float>(diff == 1 ? 1 : diff == 2 ? 5 : diff == 3 ? 15 : 25);
            const int x = static_cast<int>(static_cast<double>(px) - (static_cast<double>(px) - fx) * short_by / dist);
            const int y = static_cast<int>(static_cast<double>(py) - (static_cast<double>(py) - fy) * short_by / dist);
            fleet_set_order(game, f, 1, 0, std::bit_cast<uint32_t>(static_cast<float>(x)),
                            std::bit_cast<uint32_t>(static_cast<float>(y)));
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, 0xba24a8) && m.at<int32_t>(0xb84fb0) == 0 && m.at<int32_t>(0xba4250) == 0x29) { // arrived (move mode 0)
        static constexpr int32_t kDays[5] = {0, 0x3c, 0x1e, 0x14, 10};
        story_start_timer(game, 0x31, kDays[diff]);
    }
    if (timer_expired(m, 0x31)) {
        const int p = story_resolve_planet(game, 0x29, 0);
        if (story_resolve_fleet(game, 0x29, 0) == 0 || owner(p) != player(m)) {
            story_win_mission(game, 0, true);
        } else {
            story_highlight_objective(game, 0x29);
            story_update_objective(game, 0x2a, {}, 1);
            story_fleet_leave(game, 0x29); // SuccessMissionObjective
            virus(p) = static_cast<int16_t>(virus(p) + 0x14);
            planet_infect_with_virus(game, p);
            story_flag_put(m, 0x29, 1);
            story_new_message(game, 0x2c, 0);
        }
    }
    if (trig(m, kTrigDaily) && story_flag_get(game, 0x29)) {
        if (const int f = story_resolve_fleet(game, 0x29, 1); f == 0)
            story_win_mission(game, 0, true);
        else if (story_fleet_idle(game, -f)) // GetStoryEventStatus
            story_fleet_leave(game, -f);
    }
    if (const int side = battle_side_of_story(m, 0x29);
        side != 0 && m.at<int32_t>(0x96e320) != // g_SpaceBattle_Winner
                         m.at<int32_t>(m.at<uint32_t>(0xba426c) + 0x18 + static_cast<uint32_t>(side - 1) * 0x30)) {
        if (story_resolve_fleet(game, 0x29, 1) == 0) {
            if (!story_flag_get(game, 0x29)) {
                story_new_message(game, 0x2a, 0);
                story_win_mission(game, 0, true);
            } else {
                const int p = story_resolve_planet(game, 0x29, 0);
                if (virus(p) > 0 && owner(p) == player(m)) {
                    story_new_message(game, 0x2e, 0);
                    virus(p) = virus(p) < 5 ? virus(p) : 5;
                }
                story_win_mission(game, 0, true);
            }
        }
    }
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

// 137 (0x5f23d0), story 0x89: an unexplored free planet (story planet 0x55b) with a
// radar alert and a message (0x55b; 0x14fb for race 2, 0x1113 for race 3). Someone
// taking it ends the story; seeing it on radar after an empire took it, message 0x55f.
// A player's fleet reaching it: a research the player may take (CountAvailableMissions)
// is completed (message 0x55c with its name, and a video). The rand(5, 1..10) drawn
// first only decides whether a second draw (1..5) is made when there is none.
void script_137(Game& game)
{
    auto& m = game.mem;
    const auto owner = [&](int p) { return static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188 + 0x20)); };
    if (story_just_started(game, 0)) {
        const int p = find_planet_by_diplomatic_status(game, 0, true);
        if (p == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_add_planet_id(m, p, 0x55b);
            story_new_message(game, race(m) == 3 ? 0x1113 : race(m) == 2 ? 0x14fb : 0x55b, 0);
            story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188); // its name
            story_fail_objective(game, 0x55b, -1);
            story_set_planet_radar_alert(game, 0x55b, true);
        }
    }
    if (trig(m, kTrigDaily) && owner(story_resolve_planet(game, 0x55b, 0)) != 0)
        story_win_mission(game, 0, true);
    if (trig(m, 0xba24b3) && m.at<int32_t>(0xb835e8) == story_resolve_planet(game, 0x55b, 0)) { // g_StoryTrig_PlanetInRadar, RadarPlanet
        const int p = story_resolve_planet(game, 0x55b, 0);
        if (owner(p) != 0) {
            if (owner(p) != player(m))
                story_new_message(game, 0x55f, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0, 0x55b) &&
        game.fleet(m.at<int32_t>(0xba33fc))[0x15] == player(m)) { // g_StoryTrig_ArrivedFleet's owner
        int r = game.rng.draw(5, 1, 10); // (line 0x98a)
        const int item = count_available_missions(game, -1, 0);
        if (item == 0 && r >= 6)
            r = game.rng.draw(5, 1, 5); // (line 0x98c)
        if (item != 0) {
            // PlayVideo(text 6, 0x55e): the screen's
            research_set_status(game, item, 5, player(m));
            story_new_message(game, 0x55c, 0);
            story_set_message_param(game, 1, 0x982d38 + static_cast<uint32_t>(item) * 0x114); // g_Item_Name
        }
        story_win_mission(game, 0, true);
    }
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

// 124 (0x5ed140), story 0x7c: an empire the player is not at peace with (var 0x4d9)
// sends a fleet (0x4d9, empire 10, 3 of design 3 and 5 of design 2) after a trader
// (0x4da, empire 9, 2 of design 8, marked, not targetable, blinking), placed at
// rand(5, 10..15) + 1 per try (up to 100) from where the trader was put, outside the
// player's radar. Message 0x4d9 (480 days) and a video; after 480 days (timer 0x4e1)
// both go. Either seen on the radar: the timer stops, message 0x4da (the trader seen)
// or 0x4db from the empire, and the empire's fleet chases the player's nearest fleet
// (daily, and after its battles) until there is none (it sails off). Battles with it
// are not a declaration of war. Once seen or gone, the trader becomes an ordinary
// trader (a new trader story id) sailing to one of the empire's planets.
void script_124(Game& game)
{
    auto& m = game.mem;
    const auto rd = [&](uint32_t a) { return m.at<double>(a); };
    bool done = false;
    const auto fleet_xy = [&](int f, int& x, int& y) {
        float fx, fy;
        std::memcpy(&fx, game.fleet(f) + 0x30, 4);
        std::memcpy(&fy, game.fleet(f) + 0x34, 4);
        x = static_cast<int>(fx);
        y = static_cast<int>(fy);
    };
    // the empire's fleet goes for the player's nearest fleet, or sails off and the story ends
    const auto chase = [&](int f) {
        int x, y;
        fleet_xy(f, x, y);
        const int t = story_find_nearest_fleet(game, x, y, player(m));
        if (t == 0) {
            story_fleet_leave(game, 0x4d9); // SuccessMissionObjective
            story_win_mission(game, 0, true);
        } else {
            fleet_set_order(game, f, 2, 2, std::bit_cast<uint32_t>(static_cast<float>(t)), 0);
        }
    };
    if (story_just_started(game, 0)) {
        const int e = empire_pick_random_below_peace(game, 0);
        if (e == 0) {
            story_win_mission(game, 0, false);
        } else {
            story_set_var(m, 0x4d9, e);
            int r = game.rng.draw(5, 10, 15); // (line 0x431)
            story_new_fleet(game, game.keyed.get(5, 0x4da), 9, 0x4da, std::bit_cast<float>(0x3cf5c28fu), 1, 0);
            story_add_ships(game, 0x4da, 8, 2); // SetMissionObjectiveValue
            story_fleet_flags(game, 0x4da, true, false);
            int tries = 100, x, y;
            do {
                const double a = static_cast<double>(m.at<int32_t>(0xba2484)) * rd(0x67f218) / rd(0x67e6c8); // g_StoryNewFleet_Angle
                x = static_cast<int>(std::cos(a) * r + static_cast<double>(m.at<int32_t>(0xba2494))); // g_StoryNewFleet_OffsetX
                y = static_cast<int>(std::sin(a) * r + static_cast<double>(m.at<int32_t>(0xba2490))); // g_StoryNewFleet_OffsetY
                r++;
            } while (--tries != 0 && find_nearest_player_object(game, x, y, 3));
            if (tries == 0)
                throw StoryCheckFailed("story 124: no place outside the radar (check failed, st_rnd.cpp 0x43d)");
            story_create_fleet(game, game.keyed.get(5, 0x4d9), 10, 0x4d9, x, y, std::bit_cast<float>(0x3d8f5c29u));
            story_add_ships(game, 0x4d9, 3, 3);
            story_add_ships(game, 0x4d9, 2, 5);
            story_fleet_flags(game, 0x4da, false, true); // Story_SetFleetStoryMark
            story_fleet_bit(game, 0x4d9, 0x52, 0x40, true); // Story_SetFleetReportWhenSeen
            story_fleet_bit(game, 0x4da, 0x52, 0x40, true);
            story_fleet_bit(game, 0x4da, 0x52, 0x80, true); // Story_SetFleetBlink
            story_new_message(game, 0x4d9, 0x1e0);
            // PlayVideo(text 6, 0x4d9): the screen's
            story_start_timer(game, 0x4e1, 0x1e0);
        }
    }
    if (timer_expired(m, 0x4e1)) {
        story_fleet_bit(game, 0x4da, 0x53, 1, false); // Story_ClearFleetStoryMark
        story_fleet_bit(game, 0x4d9, 0x53, 1, false);
        story_fleet_flags(game, 0x4da, false, false);
        story_delete_fleet(game, 0x4d9); // FailStoryEvent
        done = true;
        story_win_mission(game, 0, true);
    }
    const auto seen = [&](int id) { return trig(m, 0xba24b2) && m.at<int32_t>(0xba4258) == story_resolve_fleet(game, id, 0); }; // g_StoryTrig_FleetInRadar, RadarFleet
    if (seen(0x4da) || seen(0x4d9)) {
        story_timer_stop(game, 0x4e1);
        story_fleet_bit(game, seen(0x4da) ? 0x4d9 : 0x4da, 0x52, 0x40, false);
        story_fleet_bit(game, 0x4da, 0x53, 1, false);
        story_fleet_flags(game, 0x4da, false, false);
        done = true;
        const int f = story_resolve_fleet(game, 0x4d9, 0);
        if (f == 0)
            throw StoryCheckFailed("story 124: no fleet 0x4d9 (check failed, st_rnd.cpp 0x463)");
        chase(f);
        story_new_message(game, seen(0x4da) ? 0x4da : 0x4db, 0);
        const int e = story_get_var(m, 0x4d9);
        // Story_SetMessageSender: empires 1..8, 13 and 14, else 1
        m.at<int32_t>(0x9f601c + static_cast<uint32_t>(m.at<int32_t>(0x9f8c18)) * 4) = // g_StoryMsg_SenderEmpire[g_StoryMsg_NewIndex]
            (e >= 1 && e <= 8) || e == 0xd || e == 0xe ? e : 1;
        story_set_message_param(game, 1, race_name(game, e));
        story_set_var(m, 0x4e1, 1);
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0x4e1) != 0) {
        if (const int f = story_resolve_fleet(game, 0x4d9, 0); f == 0)
            story_win_mission(game, 0, true);
        else
            chase(f);
    }
    if (story_battle_started_with(game, 0x4d9))
        m.at<int32_t>(0xba1420) = 1; // g_StoryBattle_NoWarDeclaration
    if (story_space_battle_ended(m, 0x4d9) != 0) {
        if (const int f = story_resolve_fleet(game, 0x4d9, 0); f == 0)
            story_win_mission(game, 0, true);
        else
            chase(f);
    }
    if (done) {
        if (const int t = story_resolve_fleet(game, 0x4da, 0); t != 0) {
            story_fleet_bit(game, 0x4da, 0x52, 0x80, false);
            story_fleet_flags(game, 0x4da, false, false);
            const int16_t sid = static_cast<int16_t>(trader_next_story_id(game));
            std::memcpy(game.fleet(t) + 0x16, &sid, 2);
            game.fleet(t)[0x53] &= 0xf7;
            game.fleet(t)[0x53] &= 0xfe;
            std::memset(game.fleet(t) + 0x3c, 0, 4);
            game.fleet(t)[0x18] &= 0xfe;
            int p = story_resolve_planet(game, -story_get_var(m, 0x4d9), 1);
            if (p == 0)
                p = story_resolve_planet(game, -player(m), 0);
            fleet_set_order(game, t, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(p)), 0);
        }
    }
}

// 315 (0x6144d1), story 0x13b: a research setback. Every 10 days (timer 0xc4f) it
// looks for the player's labs of kinds 1..3 (g_Empire_LabCounts_Minus1) and active
// research; with both, message 0xc4e and the research bonus down by 30 for 150 days
// (timer 0xc4e), then message 0xc4f, the bonus back and the story won.
void script_315(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0))
        story_start_timer(game, 0xc4f, 10);
    if (timer_expired(m, 0xc4f)) {
        int i = 1;
        while (i <= 3 && m.at<int32_t>(0x6da99c + static_cast<uint32_t>(player(m)) * 16 + static_cast<uint32_t>(i) * 4) == 0)
            i++;
        if (i <= 3 && m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(player(m)) * 4) > 0) { // g_EmpireActiveResearchID
            story_new_message(game, 0xc4e, 0);
            m.at<int32_t>(0xba1404) -= 30; // g_StoryEventResearchBonus
            story_start_timer(game, 0xc4e, 0x96);
        } else {
            story_start_timer(game, 0xc4f, 10);
        }
    }
    if (timer_expired(m, 0xc4e)) {
        story_new_message(game, 0xc4f, 0);
        m.at<int32_t>(0xba1404) += 30;
        story_win_mission(game, 0, true);
    }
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

// 129 (0x5eec8e), story 0x81: a hidden planet is revealed (0x50b) with a research to
// be had (var 0x50b, none: the story ends). Message 0x50b (20 days) gives its place
// (x + 300, y + 300 and a third figure, each with rand(5, 0, 99) / 100 added).
// Answer 2: 3,000 paid, the objective failed and 400 days (timer 0x50f) for the
// player. Answer 3 or the message expiring ends it, as does the planet taken (daily).
// A player fleet reaching the planet: var 0x50b set to 1 (the research lost: the
// original's), message 0x510, the planet's tag gone, fleet 0x50c sent there, and 20
// days on (timer 0x50b) message 0x50d (time out) or 0x50c and 15 days later 0x50f with
// the research (or another; none: text 0x50b).
void script_129(Game& game)
{
    auto& m = game.mem;
    if (!story_is_running(game, 0x81, true))
        return;
    if (story_just_started(game, 0)) {
        const int p = story_reveal_nearest_hidden_planet(game);
        story_add_planet_id(m, p, 0x50b);
        const int item = count_available_missions(game, -1, 0);
        story_set_var(m, 0x50b, item);
        story_set_var(m, 0x512, 0);
        if (item == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x50b, 0x14);
            story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
            const auto fmt = [](double v) {
                char b[64];
                std::snprintf(b, sizeof b, "%.2f", v);
                return std::string(b);
            };
            const float k300 = m.at<float>(0x67e644);
            int r = game.rng.draw(5, 0, 99); // (line 0x60a)
            story_set_message_param(game, 2, fmt(static_cast<double>(r) / 100.0 + (static_cast<double>(m.at<float>(0x96f538 + static_cast<uint32_t>(p) * 0x188)) + k300)));
            r = game.rng.draw(5, 0, 99); // (line 0x60c)
            story_set_message_param(game, 3, fmt(static_cast<double>(r) / 100.0 + (static_cast<double>(m.at<float>(0x96f53c + static_cast<uint32_t>(p) * 0x188)) + k300)));
            const int whole = game.rng.draw(5, 0, 600); // (line 0x60e)
            r = game.rng.draw(5, 0, 99);
            story_set_message_param(game, 4, fmt(static_cast<double>(r) / 100.0 + static_cast<double>(whole)));
            story_set_var(m, 0x50d, 1);
            story_set_var(m, 0x50e, 1);
            story_set_var(m, 0x50f, 0);
        }
    }
    if (answered(m, 0x50b, 2)) {
        player_money(game, -3000.0);
        story_fail_objective(game, 0x50b, -1);
        story_start_timer(game, 0x50f, 400);
        story_set_var(m, 0x50d, 0);
    }
    if (answered(m, 0x50b, 3) || expired(m, 0x50b))
        story_win_mission(game, 0, true);
    if (trig(m, kTrigDaily) && story_get_var(m, 0x50e) != 0 &&
        m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(story_resolve_planet(game, 0x50b, 0)) * 0x188) != 0) { // g_PlanetOwnerIDs
        if (story_get_var(m, 0x50d) != 0)
            story_remove_messages(game, 0x50b); // SetObjectDiscovered
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x50f))
        story_set_var(m, 0x50f, 1);
    if (story_fleet_arrived_at_planet(game, 0, 0x50b) && game.fleet(m.at<int32_t>(0xba33fc))[0x15] == player(m) && // g_StoryTrig_ArrivedFleet
        story_get_var(m, 0x512) == 0) {
        story_set_var(m, 0x512, 1);
        planet_remove_info_tag(game, story_resolve_planet(game, 0x50b, 0), -0x50b, false);
        story_set_var(m, 0x50b, 1);
        story_new_message(game, 0x510, 0);
        story_start_timer(game, 0x50b, 0x14);
        story_set_var(m, 0x50e, 0);
        story_fleet_go_to_planet(game, 0x50c, 0x50c); // ActivateMission
        story_release_fleet(game, 0x50c); // TriggerStoryEvent
    }
    if (timer_expired(m, 0x50b)) {
        game.rng.draw(5, 1, 20); // (line 0x668, not used)
        if (story_get_var(m, 0x50f) == 1) { // StoryVar_Equals
            story_new_message(game, 0x50d, 0);
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x50c, 0);
            // PlayVideo(text 6, 0x50c): the screen's
            story_start_timer(game, 0x50c, 0xf);
        }
    }
    if (timer_expired(m, 0x50c)) {
        story_new_message(game, 0x50f, 0);
        if (!research_prerequisites_done(game, story_get_var(m, 0x50b), -1))
            story_set_var(m, 0x50b, count_available_missions(game, -1, 0));
        if (const int item = story_get_var(m, 0x50b); item != 0) {
            research_set_status(game, item, 5, player(m));
            story_set_message_param(game, 1, 0x982d38 + static_cast<uint32_t>(item) * 0x114); // g_Item_Name
        } else {
            story_set_message_param(game, 1, game.keyed.get(5, 0x50b));
        }
        story_win_mission(game, 0, true);
    }
}

// 176 (0x5f9e9d), story 0xb0: an offer of a fleet for 3,000 a year (message 0x6e1,
// after rand(5, 0x6a4..0x898) days; the race of an empire SetEventStatus picks as its
// parameter), then the yearly pay (0x6e2, or paid without asking once answered 4).
// Two money checks before Story_DisableAnswer(2) are compiled out (`if (0)`).
void script_176(Game& game)
{
    auto& m = game.mem;
    constexpr int32_t kPrice = 0xbb8;
    bool done = false;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x6e8, 0);
        story_start_timer(game, 0x6e9, game.rng.draw(5, 0x6a4, 0x898)); // (line 0x12bc)
        story_set_var(m, 0x6e1, 0);
        story_add_end_action(game, 10, 0x6e2, 0xb0);
    }
    if (timer_expired(m, 0x6e9)) {
        story_new_message(game, 0x6e1, 0x3c);
        const int e = story_pick_empire(game, 0, 0, 0);
        story_set_message_param(game, 1, race_name(game, e));
    }
    if (answered(m, 0x6e1, 2)) { // bought: the fleet comes to the player's planet
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
        story_new_fleet(game, game.keyed.get(5, 0x6e1), player(m), 0x6e1, 0.0f, 1, 0);
        story_set_var(m, 0x6e1, 1);
        const int f = story_resolve_fleet(game, 0x6e1, 0);
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0); // g_StoryNewFleet_Planet
        story_start_timer(game, 0x6e1, 0x168);
        story_release_fleet(game, 0x6e1); // TriggerStoryEvent
    }
    if (answered(m, 0x6e1, 3) || expired(m, 0x6e1))
        story_win_mission(game, 0, true);
    if (timer_expired(m, 0x6e1)) { // the yearly pay, while the player has the fleet's ships
        if (story_find_design_in_fleets(game, player(m), 0x6e1) == 0) {
            story_win_mission(game, 0, true);
        } else {
            if (story_get_var(m, 0x6e8) == 0)
                story_new_message(game, 0x6e2, 0x3c);
            else
                player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
            story_start_timer(game, 0x6e1, 0x168);
        }
    }
    if (answered(m, 0x6e2, 2) || answered(m, 0x6e2, 4)) {
        if (answered(m, 0x6e2, 4))
            story_set_var(m, 0x6e8, 1);
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
    }
    if (answered(m, 0x6e2, 3)) {
        done = true;
        story_timer_stop(game, 0x6e1);
        story_win_mission(game, 0, true);
    }
    if (expired(m, 0x6e2)) {
        done = true;
        story_timer_stop(game, 0x6e1);
        story_new_message(game, 0x6e3, 0);
        story_win_mission(game, 0, true);
    }
    if (trig(m, kTrigSpaceBattleStarted) && story_get_var(m, 0x6e1) != 0) {
        // Story_SpaceBattleStarted_StoryFleet(0), _Fleet(f)
        const int f = story_find_design_in_fleets(game, player(m), 0x6e1);
        if (f == 0)
            story_win_mission(game, 0, true);
        else if (m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f) // g_SpaceBattle_Fleet1, 2
            m.at<int32_t>(0xba141c) += 0xe; // g_StoryBonus_SpaceDamageBattle
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) && special_design_story(game) / 10 == 0xb0) {
        done = true;
        story_win_mission(game, 0, true);
    }
    if (done) { // the mercenaries leave: their ships go to empire 10 and sail off
        const int f = story_take_story_units(game, 0xb0, 10);
        if (f == 0)
            throw StoryCheckFailed("story 176: no mercenary ships (check failed, st_rnd.cpp 0x1316)");
        const std::string name = game.keyed.get(5, 0x6e1);
        std::memcpy(game.fleet(f), name.c_str(), name.size() + 1); // strcpy
        if (const int from = m.at<int32_t>(0xba1384); from != 0 && // g_StoryActiveScriptID
            std::strcmp(reinterpret_cast<const char*>(game.fleet(from)), name.c_str()) == 0) {
            game.fleet(from)[0x53] &= 0xf7;
            std::strcpy(reinterpret_cast<char*>(game.fleet(from)), &m.at<char>(0x982d30)); // g_DefaultFleetName
        }
        story_fleet_leave(game, -f);
    }
}

// 179 (0x5fca4c), story 0xb3: an offer of a fleet for 17,000 a year (message 0x6ff,
// when the player has researched item 78 and has the firepower), then a yearly
// payment (0x700)
void script_179(Game& game)
{
    auto& m = game.mem;
    constexpr int32_t kPrice = 0x4268;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x6ff, 0);
        story_set_var(m, 0x706, 0);
        story_start_timer(game, 0x707, 1);
        story_add_end_action(game, 10, 0x700, 0xb3);
    }
    if (timer_expired(m, 0x707)) {
        if (m.at<uint8_t>(0x988195 + static_cast<uint32_t>(player(m))) == 5 && // g_Item_EmpireStatus (item 78)
            story_player_firepower(game) / 3 > 1500)
            story_new_message(game, 0x6ff, 0x3c);
        else
            story_start_timer(game, 0x707, game.rng.draw(5, 490, 1200)); // (line 0x14e3)
    }
    if (answered(m, 0x6ff, 2)) { // bought: the fleet comes to the player's planet, its story id cleared
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
        story_new_fleet(game, game.keyed.get(5, 0x6ff), player(m), 0x6ff, 0.0f, 1, 0);
        story_set_var(m, 0x6ff, 1);
        const int f = story_resolve_fleet(game, 0x6ff, 0);
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0); // g_StoryNewFleet_Planet
        story_release_fleet(game, 0x6ff); // TriggerStoryEvent
        story_start_timer(game, 0x6ff, 0x168);
    }
    if (answered(m, 0x6ff, 3))
        story_win_mission(game, 0, true);
    if (answered(m, 0x6ff, 4) || expired(m, 0x6ff)) { // refused: another empire gets it
        const int e = story_pick_empire(game, 0, 0, 0);
        story_new_fleet(game, game.keyed.get(5, 0x6ff), e, 0x6ff, 0.0f, 2, 0);
        story_release_fleet(game, 0x6ff);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6ff)) { // the yearly pay, while the player has the fleet's ships
        if (story_find_design_in_fleets(game, player(m), 0x6ff) == 0) {
            story_win_mission(game, 0, true);
        } else {
            if (story_get_var(m, 0x706) == 0)
                story_new_message(game, 0x700, 0);
            else
                player_money(game, -static_cast<double>(kPrice));
            story_start_timer(game, 0x6ff, 0x168);
        }
    }
    if (answered(m, 0x700, 2) || answered(m, 0x700, 4)) {
        if (answered(m, 0x700, 4))
            story_set_var(m, 0x706, 1);
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
    }
    bool done = false;
    if (answered(m, 0x700, 3) || expired(m, 0x700)) {
        done = true;
        story_win_mission(game, 0, true);
    }
    if (trig(m, kTrigSpaceBattleStarted) && story_get_var(m, 0x6ff) != 0) {
        // Story_SpaceBattleStarted_StoryFleet(0), _Fleet(f): the fleet with its ships fights
        // better
        const int f = story_find_design_in_fleets(game, player(m), 0x6ff);
        if (f == 0) {
            story_win_mission(game, 0, true);
        } else if (m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f) { // g_SpaceBattle_Fleet1, 2
            m.at<int32_t>(0xba141c) += 0xd;  // g_StoryBonus_SpaceDamageBattle
            m.at<int32_t>(0xba1428) += 0x12; // g_StoryBonus_SpaceDefenseBattle
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0)) {
        if (special_design_story(game) / 10 == 0xb3) {
            done = true;
            story_win_mission(game, 0, true);
        }
    }
    if (done) { // the mercenaries leave: their ships go to empire 10 and sail off
        const int f = story_take_story_units(game, 0xb3, 10);
        if (f == 0)
            throw StoryCheckFailed("story 179: no mercenary ships (check failed, st_rnd.cpp 0x1529)");
        const std::string name = game.keyed.get(5, 0x6ff);
        std::memcpy(game.fleet(f), name.c_str(), name.size() + 1); // strcpy
        if (const int from = m.at<int32_t>(0xba1384); from != 0 && // g_StoryActiveScriptID
            std::strcmp(reinterpret_cast<const char*>(game.fleet(from)), name.c_str()) == 0) {
            game.fleet(from)[0x53] &= 0xf7;
            std::strcpy(reinterpret_cast<char*>(game.fleet(from)), &m.at<char>(0x982d30)); // g_DefaultFleetName
        }
        story_fleet_leave(game, -f);
    }
}

// 102 (0x5eb014), story 0x66, an escort (st_rnd.cpp): only under 15 planets of the
// player (a check). Empire e's planet (0x3fe) and one of the player's (0x3fd); message
// 0x3fd (e's race). Agreed: 60 days on an escorted ship of e (fleet 0x3fd, owner 9,
// not targetable) comes near planet 0x3fd and goes there; arrived, it sets off for
// 0x3fe and (rand(5, 1..100) < 60) in 4 days e's attackers (fleet 0x3fe, owner 10)
// come after it (message 0x405); arrived at 0x3fe: 10,000 and e's goodwill (+8). The
// battle pulls in the player's fleets within 10; the ship lost: e's anger (-14),
// message 0x402. Refused or expired: the story ends (expired: -2 with e).
void script_102(Game& game)
{
    auto& m = game.mem;
    const auto answered = [&](int v) {
        return trig(m, kTrigMessageAnswered) && m.at<int32_t>(0xba24bc) == 0x3fd && m.at<int32_t>(0xb835f0) == v;
    };
    const bool expired = trig(m, kTrigMessageExpired) && m.at<int32_t>(0xba24bc) == 0x3fd;
    if (story_just_started(game, 0)) {
        if (m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4) >= 0xf) // g_EmpirePlanetCount
            throw StoryCheckFailed("story 102: 15 planets or more (check failed, st_rnd.cpp 0x124)");
        const int e = story_pick_empire(game, 0, 0, 0);
        story_add_planet_id(m, story_resolve_planet(game, -player(m), 0), 0x3fd);
        const int q = story_resolve_planet(game, -e, 0);
        story_add_planet_id(m, q, 0x3fe);
        if (q == 0)
            throw StoryCheckFailed("story 102: no planet of the empire (check failed, st_rnd.cpp 0x129)");
        story_new_message(game, 0x3fd, 0x14);
        story_set_message_param(game, 1, race_name(game, e)); // g_Empire_RaceNames_Array
    }
    if (answered(2))
        story_start_timer(game, 0x405, 0x3c);
    if (timer_expired(m, 0x405)) {
        const int p = story_resolve_planet(game, 0x3fd, 0);
        story_new_fleet(game, game.keyed.get(5, 0x3fd), 9, 0x3fd, std::bit_cast<float>(0x3d23d70au), 1,
                        static_cast<int32_t>((static_cast<uint32_t>(p) & 0xffff) << 16));
        story_fleet_flags(game, 0x3fd, true, false);
        story_fleet_go_to_planet(game, 0x3fd, 0x3fd);
    }
    if (answered(3) || expired)
        story_win_mission(game, 0, true);
    if (story_fleet_arrived_at_planet(game, 0x3fd, 0)) {
        if (m.at<int32_t>(0xb986c8) == story_resolve_planet(game, 0x3fd, 0)) { // g_StoryTrig_ArrivedTarget
            story_fleet_go_to_planet(game, 0x3fd, 0x3fe);
            story_resolve_planet(game, 0x3fe, 0); // (Mission_Log)
            if (game.rng.draw(5, 1, 100) < 0x3c) // (line 0x151)
                story_start_timer(game, 0x3fd, 4);
            story_new_message(game, 0x405, 0);
            story_fleet_flags(game, 0x3fd, false, true);
        } else if (m.at<int32_t>(0xb986c8) == story_resolve_planet(game, 0x3fe, 0)) {
            story_delete_fleet(game, 0x3fd);
            story_delete_fleet(game, 0x3fe);
            story_new_message(game, 0x3fe, 0);
            player_money(game, 10000.0); // (line 0xe01)
            story_set_diplomatic_state(game, player(m), 9, 8);
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x3fd)) { // the attackers
        story_new_fleet(game, game.keyed.get(5, 0x3fe), 10, 0x3fe, std::bit_cast<float>(0x3d75c28fu),
                        -story_resolve_planet(game, 0x3fe, 0), 0); // (around e's planet)
        story_add_ships(game, 0x3fe, 3, 4);
        story_add_ships(game, 0x3fe, 2, 0x10);
        story_fleet_to_fleet(game, 0x3fe, 0x3fd);
    }
    if (story_battle_started_with(game, 0x3fd) && story_battle_started_with(game, 0x3fe)) {
        const int f = story_resolve_fleet(game, 0x3fd, 0);
        if (f == 0)
            throw StoryCheckFailed("story 102: no escorted ship (check failed, st_rnd.cpp 0x172)");
        story_pull_player_fleets(game, f, false);
    }
    if (battle_side_of_story(m, 0x3fd) != 0) { // Story_SpaceBattleEnded_StoryFleet
        if (story_resolve_fleet(game, 0x3fd, 1) != 0) {
            story_fleet_go_to_planet(game, 0x3fd, 0x3fe);
        } else {
            story_set_diplomatic_state(game, player(m), 9, -14);
            story_new_message(game, 0x402, 0);
            story_fleet_leave(game, 0x3fe);
            story_win_mission(game, 0, true);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x3fe, 0)) { // the attackers home
        story_delete_fleet(game, 0x3fe);
        story_win_mission(game, 0, true);
    }
    if (expired) {
        story_set_diplomatic_state(game, player(m), 9, -2);
        story_win_mission(game, 0, true);
    }
}

// 181 (0x5fdc08), story 0xb5: the same kind of offer as 179 (message 0x713, item at
// 0x983731 researched), 25,000 a year (0x714); 0x716 the refusal's diplomacy
void script_181(Game& game)
{
    auto& m = game.mem;
    constexpr int32_t kPrice = 0x61a8;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x71b, 0);
        story_set_var(m, 0x71a, 0);
        story_add_end_action(game, 10, 0x714, 0xb5);
        story_start_timer(game, 0x71b, 1);
    }
    if (timer_expired(m, 0x71b)) {
        if (m.at<uint8_t>(0x983731 + static_cast<uint32_t>(player(m))) == 5 && // g_Item_EmpireStatus
            get_empire_money(game, player(m), 0) > 50000.0 && story_player_firepower(game) / 3 > 3000) {
            const int e = story_pick_empire(game, 0, 0, 0);
            story_new_message(game, 0x713, 0x3c);
            story_set_var(m, 0x713, e);
            story_set_message_param(game, 1, race_name(game, e));
        } else {
            story_start_timer(game, 0x71b, 0x23a);
        }
    }
    if (answered(m, 0x713, 2) || answered(m, 0x713, 5)) { // bought
        const int f = story_new_fleet(game, game.keyed.get(5, 0x713), player(m), 0x713, 0.0f, 1, 0);
        story_release_fleet(game, 0x713); // TriggerStoryEvent
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0); // g_StoryNewFleet_Planet
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
        story_start_timer(game, 0x713, 0x168);
        story_start_timer(game, 0x715, 100);
        story_set_var(m, 0x71b, 1);
    }
    if (answered(m, 0x713, 4) || answered(m, 0x713, 6) || expired(m, 0x713))
        story_win_mission(game, 0, true);
    // Story_SpaceBattleEnded_StoryFleet(0): any space battle's end
    if ((trig(m, kTrigSpaceBattleEnded) || trig(m, kTrigDaily)) && story_get_var(m, 0x71b) != 0 &&
        story_find_design_in_fleets(game, player(m), 0x713) == 0) { // its ships all lost
        story_remove_messages(game, 0x714); // MarkPlanetAsExplored
        story_remove_messages(game, 0x716);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x713)) { // the yearly pay
        if (story_find_design_in_fleets(game, player(m), 0x713) == 0) {
            story_win_mission(game, 0, true);
        } else {
            if (story_get_var(m, 0x71a) == 0)
                story_new_message(game, 0x714, 0x3c);
            else
                player_money(game, -static_cast<double>(kPrice));
            story_start_timer(game, 0x713, 0x168);
        }
    }
    if (answered(m, 0x714, 2) || answered(m, 0x714, 4)) {
        if (answered(m, 0x714, 4))
            story_set_var(m, 0x71a, 1);
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
    }
    bool done = false;
    if (answered(m, 0x714, 3)) {
        done = true;
        story_timer_stop(game, 0x713);
        story_win_mission(game, 0, true);
    }
    if (expired(m, 0x714)) { // not paid: they leave
        story_new_message(game, 0x715, 0);
        story_timer_stop(game, 0x713);
        done = true;
        story_win_mission(game, 0, true);
    }
    // (timer 0x715 is tested and nothing done)
    if (answered(m, 0x716, 2) || expired(m, 0x716))
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x713), -10);
    if (answered(m, 0x716, 3)) {
        done = true;
        story_win_mission(game, 0, true);
    }
    if (trig(m, kTrigSpaceBattleStarted) && story_get_var(m, 0x71b) != 0) {
        const int f = story_find_design_in_fleets(game, player(m), 0x713);
        if (f != 0 && (m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f)) { // g_SpaceBattle_Fleet1, 2
            m.at<int32_t>(0xba1414) += 0x12; // g_StoryBonus_SpaceHitBattle
            m.at<int32_t>(0xba1428) += 0x14; // g_StoryBonus_SpaceDefenseBattle
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0)) {
        if (special_design_story(game) / 10 == 0xb5) {
            done = true;
            story_win_mission(game, 0, true);
        }
    }
    if (done) { // the ships go back to the empire that sent them and sail off
        const int f = story_take_story_units(game, 0xb5, story_get_var(m, 0x713));
        if (f == 0)
            throw StoryCheckFailed("story 181: no mercenary ships (check failed, st_rnd.cpp 0x1619)");
        const std::string name = game.keyed.get(5, 0x713);
        std::memcpy(game.fleet(f), name.c_str(), name.size() + 1); // strcpy
        if (const int from = m.at<int32_t>(0xba1384); from != 0 && // g_StoryActiveScriptID
            std::strcmp(reinterpret_cast<const char*>(game.fleet(from)), name.c_str()) == 0) {
            game.fleet(from)[0x53] &= 0xf7;
            std::strcpy(reinterpret_cast<char*>(game.fleet(from)), &m.at<char>(0x982d30)); // g_DefaultFleetName
        }
        story_fleet_leave(game, -f);
    }
}

// 199 (0x603dd4): special event 0x18 for the player: a video (not the first race);
// the third ends the story
void script_199(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0))
        story_set_var(m, 0x7c7, 0);
    if (!story_is_special_event(game, 0x18, player(m), 0, 0))
        return;
    const int32_t v = story_get_var(m, 0x7c7);
    if (race(m) != 1)
        not_ported(199, "PlayVideo (story text 6, 0x7c7)");
    if (v == 3)
        story_win_mission(game, 0, true);
}

// 242 (0x603f04), story 0xf2: every 1800..2880 days (timer 0x975) an offer of one of
// nine designs (0x712568, 0x1c bytes each) the player's research and firepower allow
void script_242(Game& game)
{
    auto& m = game.mem;
    // g_Mercenary_*: 9 records of 0x1c: id, hull level, attack, defense, accuracy (%),
    // wage (thousands a year), the firepower wanted
    const auto merc = [&](int i, int k) { return m.at<int32_t>(0x712568 + static_cast<uint32_t>(i) * 0x1c + static_cast<uint32_t>(k) * 4); };
    enum { kId, kHull, kAttack, kDefense, kAccuracy, kWage, kFirepower };
    const int pl = player(m);
    const auto researched = [&](int item) { return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(pl) + static_cast<uint32_t>(item) * 0x114) == 5; };
    if (story_just_started(game, 0))
        story_start_timer(game, 0x975, game.rng.draw(5, 1800, 2880)); // (line 0x1b8a)
    if (timer_expired(m, 0x975)) {
        // one design picked from those the player can use (RandomPick_Offer, stream 5:
        // the k-th fitting one replaces the pick when rand(1, k) is 1)
        int pick = -1;
        const int firepower = story_player_firepower(game) / 3;
        int seen = 0;
        for (int i = 0; i < 9; i++) {
            const int hull = merc(i, kHull);
            if (story_get_var(m, merc(i, kId)) == 0 && (hull < 3 || researched(hull + 3)) &&
                (hull > 4 || !researched(hull + 7)) && merc(i, kFirepower) < firepower) {
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    pick = i;
            }
        }
        if (pick >= 0) {
            story_set_var(m, 0x975, story_get_var(m, 0x975) + 1); // ResetStoryValue
            story_set_var(m, 0x976, pick);
            story_set_var(m, merc(pick, kId), 1);
            story_new_message(game, 0x975, 0x78);
            const int d = story_get_or_add_race_design(game, pl, merc(pick, kId), 3);
            const uint8_t* rec = unit_design(game, pl, d);
            story_set_message_param(game, 1, std::string(reinterpret_cast<const char*>(rec)));
            int32_t hull_item;
            std::memcpy(&hull_item, rec + 0x48, 4);
            story_set_message_param(game, 2, "1 " + item_name(game, hull_item));
            story_set_event_param(game, 3, merc(pick, kWage));
            std::string bonus;
            const int kinds[3][2] = {{kAttack, 0x975}, {kDefense, 0x976}, {kAccuracy, 0x977}};
            for (const auto& [k, text] : kinds) {
                if (merc(pick, k) == 0)
                    continue;
                if (!bonus.empty())
                    bonus += ", ";
                bonus += game.keyed.get(5, text) + ": +" + std::to_string(merc(pick, k)) + "%";
            }
            story_set_message_param(game, 4, bonus);
        }
        if (story_get_var(m, 0x975) < 4)
            story_start_timer(game, 0x975, game.rng.draw(5, 0x9d8, 0xe10)); // (line 0x1bb8)
    }
    if (answered(m, 0x975, 2)) { // bought: one ship of it comes to the player's planet
        const int i = story_get_var(m, 0x976);
        player_money(game, static_cast<double>(merc(i, kWage) * -1000)); // (line 0xe01)
        const int d = story_get_or_add_race_design(game, pl, merc(i, kId), 3);
        const int f = story_new_fleet(game, std::string(reinterpret_cast<const char*>(unit_design(game, pl, d))), pl, 0,
                                      0.0f, 1, 0);
        fleet_add_one_unit(game, f, story_get_or_add_race_design(game, pl, merc(i, kId), 3));
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(m.at<int32_t>(0xba2488))), 0); // g_StoryNewFleet_Planet
        story_start_timer(game, merc(i, kId), 0x168);
    }
    if (trig(m, kTrigTimer)) { // a bought design's yearly pay, while the player has it
        const int32_t id = m.at<int32_t>(0xb97a40);
        int k = -1;
        for (int i = 0; i < 9; i++)
            if (merc(i, kId) == id && story_get_var(m, id) == 1)
                k = i;
        if (k >= 0) {
            if (story_find_design_in_fleets(game, pl, id) == 0) {
                story_set_var(m, id, 2);
            } else {
                player_money(game, static_cast<double>(merc(k, kWage) * -1000));
                story_start_timer(game, id, 0x168);
            }
        }
    }
    if (trig(m, kTrigSpaceBattleStarted))
        for (int i = 0; i < 9; i++)
            if (story_get_var(m, merc(i, kId)) == 1) {
                const int f = story_find_design_in_fleets(game, pl, merc(i, kId));
                if (f != 0 && (m.at<int16_t>(0x98296e) == f || m.at<int16_t>(0x982974) == f)) { // g_SpaceBattle_Fleet1, 2
                    m.at<int32_t>(0xba141c) += merc(i, kAttack);   // g_StoryBonus_SpaceDamageBattle
                    m.at<int32_t>(0xba1428) += merc(i, kDefense);  // g_StoryBonus_SpaceDefenseBattle
                    m.at<int32_t>(0xba1414) += merc(i, kAccuracy); // g_StoryBonus_SpaceHitBattle
                }
            }
    if (story_is_special_event(game, 0x19, 0, 0, 0)) { // a ship of one lost: the others of it go too
        const int32_t v = special_design_story(game);
        int k = -1;
        for (int i = 0; i < 9; i++)
            if (merc(i, kId) == v)
                k = i;
        if (k >= 0) {
            const int d = story_get_or_add_race_design(game, pl, v, 3);
            for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
                int16_t fleet, ud;
                std::memcpy(&fleet, game.fleet_unit(u), 2);
                std::memcpy(&ud, game.fleet_unit(u) + 2, 2);
                if (ud == d && game.fleet(fleet)[0x15] == pl)
                    fleet_remove_unit(game, u);
            }
            story_set_var(m, v, 2);
        }
    }
}

// 400 (inline in UpdateStoryState at 0x63c260): the campaign's own story. At its start
// the race's first stories and timers; then timer 0xfa2 starts the race's fable,
// 0xfa3 a random story of the race's empires (every 600..900 days).
void script_400(Game& game)
{
    auto& m = game.mem;
    const int32_t r = race(m);
    if (story_just_started(game, 0)) {
        if (r != 3)
            story_start(game, 0x76, false);
        story_start(game, 0x8e, false);
        story_start(game, 0xc7, false);
        if (r == 2)
            story_start(game, 0x361, false);
        if (r == 3)
            story_start(game, 0x345, false);
        const uint32_t pool = 0x7124ec + static_cast<uint32_t>(r - 1) * 0x28; // count, picks, ids
        for (int i = 0; i < m.at<int32_t>(pool + 4); i++) {
            int seen = 0, chosen = 0;
            for (int k = 2; k <= m.at<int32_t>(pool) + 1; k++) {
                const int32_t id = m.at<int32_t>(pool + static_cast<uint32_t>(k) * 4);
                if (story_is_running(game, id, false))
                    continue;
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    chosen = k;
            }
            if (chosen != 0)
                story_start(game, m.at<int32_t>(pool + static_cast<uint32_t>(chosen) * 4), false);
        }
        if (r == 3) {
            story_start_timer(game, 0xfa1, game.rng.draw(5, 300, 450)); // (line 0x17d0)
        } else {
            story_start(game, 0x191, false);
            story_start(game, 0xf2, false);
        }
        if (r == 3 && story_get_var(m, 0xfa1) == 1)
            story_start(game, 0x34a, false);
    }
    const bool won_401 = trig(m, kTrigMissionEnded) && m.at<int32_t>(0xba4254) == 0x191 && m.at<int32_t>(0xb84fa8) == 1;
    if (won_401 || timer_expired(m, 0xfa1)) {
        story_start_timer(game, 0xfa2, game.rng.draw(5, 120, 180)); // (line 0x17dc)
        story_start_timer(game, 0xfa3, game.rng.draw(5, 600, 650)); // (line 0x17dd)
    }
    if (timer_expired(m, 0xfa2)) {
        const uint32_t fables = 0x712104 + static_cast<uint32_t>(r - 1) * 0x28; // count, ids
        int32_t v = story_get_var(m, 0xfa1);
        if (v == 0)
            v = game.rng.draw(5, 1, m.at<int32_t>(fables)); // (line 0x17e6; LogCheckError)
        const int32_t id = m.at<int32_t>(fables + static_cast<uint32_t>(v) * 4);
        story_start(game, id, false);
        game.registry.write("Fable " + std::to_string(r), std::to_string(v)); // Story_GetFableKey, WriteConfigInt
    }
    if (timer_expired(m, 0xfa3)) {
        // the empires' story lists (0x8c bytes each, count then ids): counted once
        if (m.at<int32_t>(0x7121f4) < 0)
            for (uint32_t e = 0; e < 5; e++) {
                int j = 0;
                while (m.at<int32_t>(0x7121f8 + e * 0x8c + static_cast<uint32_t>(j) * 4) != 0)
                    j++;
                m.at<int32_t>(0x7121f4 + e * 0x8c) = j;
            }
        int seen = 0;
        int32_t chosen = 0;
        const uint32_t lists = 0x7124b0 + static_cast<uint32_t>(r - 1) * 0x14; // count, list numbers
        for (int i = 1; i <= m.at<int32_t>(lists); i++) {
            const uint32_t e = static_cast<uint32_t>(m.at<int32_t>(lists + static_cast<uint32_t>(i) * 4));
            for (int j = 1; j <= m.at<int32_t>(0x7121f4 + e * 0x8c); j++) {
                const int32_t id = m.at<int32_t>(0x7121f4 + e * 0x8c + static_cast<uint32_t>(j) * 4);
                if (id <= 0)
                    continue;
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    chosen = id;
            }
        }
        if (chosen > 0 && !story_in_history(game, chosen))
            story_start(game, chosen, false);
        story_start_timer(game, 0xfa3, game.rng.draw(5, 600, 900)); // (line 0x1820)
    }
}

// 401 (0x63cca3): every 220..280 days (timer 0xfab) one of the race's next stories,
// four times; the third also gives the rivals fleets (difficulty 2 and up)
void script_401(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xfab, game.rng.draw(5, 220, 280)); // (line 0x1830)
        story_set_var(m, 0xfab, 0);
    }
    if (!timer_expired(m, 0xfab))
        return;
    const int32_t v = story_get_var(m, 0xfab);
    story_set_var(m, 0xfab, v + 1);
    const int32_t difficulty = m.at<int32_t>(0x712668);
    if (v == 2 && difficulty >= 2)
        story_give_rivals_fleets(game, difficulty > 2 ? 2 : 1);
    if (v >= 4) {
        story_win_mission(game, 0, true);
        return;
    }
    const int32_t group = m.at<int32_t>(0x7120e4 + static_cast<uint32_t>(race(m) - 1) * 0x10 + static_cast<uint32_t>(v) * 4);
    const uint32_t pool = 0x711ff4 + static_cast<uint32_t>(group) * 0x28; // count, ids
    int32_t id = 0;
    for (bool ok = false; !ok;) {
        ok = true;
        const int k = game.rng.draw(5, 1, m.at<int32_t>(pool)); // (line 0x184a)
        id = m.at<int32_t>(pool + static_cast<uint32_t>(k) * 4);
        if (id == 9) { // only with another living empire the player has met
            int e = 1;
            for (;; e++) {
                if (e <= 8 && e == player(m))
                    continue;
                if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
                    continue;
                if (!m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player(m)) * 0x13 + static_cast<uint32_t>(e)))
                    continue;
                break;
            }
            if (e > 8)
                ok = false;
        }
    }
    story_set_var(m, 0xfac, id);
    story_start(game, id, false);
    story_start_timer(game, 0xfab, story_get_value(game, group + 1));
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

// 857 (0x633492), story 0x359: the strongest empire the player knows (not the strongest
// of all, nor 5; var 0x2183) sells its help for 2,000,000: message 0x217d, objective
// 0x217b and an option in its diplomacy menu. None such: the story ends (var 0x218d 0).
// After 130 days, too little money: message 0x217a; 100 days later, then every 3: the
// empire gone, message 0x2183 and 300 days more; allied with it (relation 5), message
// 0x217e. The option used: paid. Its last planet taken by the player: message 0x217c.
// The 300 days over: 0x217b. Each ends the story.
void script_857(Game& game)
{
    auto& m = game.mem;
    constexpr int kPrice = 2000000;
    if (story_just_started(game, 0)) {
        const int e = empire_find_strongest(game, 5, empire_find_strongest(game, 0, 0, false), true); // Empire_FindStrongestKnownExceptTop
        story_set_var(m, 0x218d, e != 0);
        if (e == 0)
            throw StoryCheckFailed("story 857: no empire (check failed, st_elem.cpp 0x1875)");
        story_set_var(m, 0x2183, e);
        story_new_message(game, 0x217d, 0);
        story_message_sender(m, e);
        story_set_event_param(game, 1, kPrice);
        story_set_message_param(game, 2, race_name(game, e));
        story_start_timer(game, 0x217a, 0x82);
        story_add_special_diplomacy(game, 0x217b, story_get_var(m, 0x2183));
        story_update_objective(game, 0x217b, {race_name(game, e)}, 1);
    }
    if (timer_expired(m, 0x217a)) {
        if (get_empire_money(game, player(m), 0) < static_cast<double>(kPrice)) {
            story_new_message(game, 0x217a, 0);
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2183)));
        }
        story_start_timer(game, 0x217b, 100);
    }
    if (trig(m, 0xba24b5) && m.at<int32_t>(0xba4248) == 0x217b) { // g_StoryTrig_DiplomacyAnswer, DiploAnswerID
        player_money(game, -static_cast<double>(kPrice)); // (story.cpp line 0xe01)
        // PlayVideo(text 6, 0x217c): the screen's
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x217b)) {
        const int e = story_get_var(m, 0x2183);
        if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) {
            story_new_message(game, 0x2183, 0);
            story_start_timer(game, 0x217c, 300);
            story_highlight_objective(game, 0x217b);
        } else if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(player(m)) * 0x2d2 + static_cast<uint32_t>(e) * 0x26) == 5) {
            // PlayVideo(text 6, 0x217e): the screen's
            story_new_message(game, 0x217e, 0);
            story_win_mission(game, 0, true);
        } else {
            story_start_timer(game, 0x217b, 3);
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0) &&
        game.fleet(m.at<int32_t>(0xb85924))[0x15] == player(m) && // g_StoryTrig_GroundFleet
        m.at<int32_t>(0xba138c) == story_get_var(m, 0x2183) &&    // g_StoryTrig_GroundOwnerAtEnd
        story_resolve_planet(game, -story_get_var(m, 0x2183), 0) == 0) {
        story_new_message(game, 0x217c, 0);
        // PlayVideo(text 6, 0x217c): the screen's
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x217c)) {
        story_new_message(game, 0x217b, 0);
        // PlayVideo(text 6, 0x217b): the screen's
        story_win_mission(game, 0, true);
    }
}

// 858 (0x633b7f), story 0x35a, the human campaign's last: empire 5 (it must live, and
// story 857 must have found its empire: var 0x218d). Its known planet with the fewest
// people (story planet 0x2184) gets a fleet (0x2185) and is the objective, message
// 0x2184; none: the story ends. The player taking it: message 0x2185, a nonaggression
// pact offered (menu option 0x2185) to every other empire (var 0x218e + empire) and, 30
// days later, message 0x2186. Each empire asked signs it at once when not yet that far.
// Empire 5 gone after that: message 0x218d and, a day later, the game is won.
void script_858(Game& game)
{
    auto& m = game.mem;
    constexpr int kEnemy = 5;
    const auto rec = [](int p) { return g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188; };
    const auto active = [&](int e) { return m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) != 0; };
    const auto other = [&](int e) { return active(e) && e != player(m) && e != kEnemy; };
    if (story_just_started(game, 0)) {
        if (!active(kEnemy))
            throw StoryCheckFailed("story 858: empire 5 is gone (check failed, st_elem.cpp 0x18de)");
        if (story_get_var(m, 0x218d) == 0)
            throw StoryCheckFailed("story 858: story 857 found no empire (check failed, st_elem.cpp 0x18df)");
        int target = 0;
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
            if (m.at<uint8_t>(rec(p) + 0x20) != kEnemy ||
                m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player(m)) * 2 + static_cast<uint32_t>(p) * 0x188) < 0) // g_Empire_PlanetKnowledge_Map
                continue;
            if (target == 0 || m.at<int32_t>(rec(target) + 0x28) > m.at<int32_t>(rec(p) + 0x28)) // g_Planet_Population
                target = p;
        }
        if (target == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_add_planet_id(m, target, 0x2184);
            int second = 0, tries = 50;
            do {
                second = story_resolve_planet(game, -kEnemy, 0);
                tries--;
            } while (tries != 0 && second == target);
            story_add_planet_id(m, second, 0x2185);
            story_new_message(game, 0x2184, 0);
            story_set_message_param(game, 1, rec(target));
            story_update_objective(game, 0x2185, {planet_name(game, target)}, 1);
            story_fail_objective(game, 0x2184, -1);
            story_new_fleet(game, game.keyed.get(5, 0x2185), kEnemy, 0x2185, std::bit_cast<float>(0x3db851ecu), 2, target);
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0x2184) && game.fleet(m.at<int32_t>(0xb85924))[0x15] == player(m) &&
        m.at<uint8_t>(0xba424c) && story_get_var(m, 0x2186) == 0) { // g_StoryTrig_GroundAttackerWon
        story_set_var(m, 0x2186, 1);
        story_highlight_objective(game, 0x2185);
        planet_remove_info_tag(game, story_resolve_planet(game, 0x2184, 0), -0x2184, false);
        story_new_message(game, 0x2185, 0);
        // PlayVideo(text 6, 0x2185): the screen's
        bool any = false;
        for (int e = 1; e <= 8; e++) {
            if (other(e)) {
                story_add_special_diplomacy(game, 0x2185, e);
                story_set_var(m, e + 0x218e, 1);
                any = true;
            } else {
                story_set_var(m, e + 0x218e, 0);
            }
        }
        story_set_var(m, 0x2197, 1);
        if (any)
            story_update_objective(game, 0x2186, {}, 1);
        story_start_timer(game, 0x2184, 30);
    }
    if (timer_expired(m, 0x2184)) {
        story_set_var(m, 0x218c, 1);
        if (active(kEnemy))
            story_new_message(game, 0x2186, 0); // after PlayVideo(text 6, 0x2187), the screen's
    }
    if (trig(m, 0xba24b5) && m.at<int32_t>(0xba4248) == 0x2185) { // g_StoryTrig_DiplomacyAnswer, DiploAnswerID
        const int e = m.at<int32_t>(0xba2478);                       // g_StoryTrig_DiploAnswerEmpire
        story_set_var(m, e + 0x218e, 0);
        diplomacy_remove_special(game, 0x2185, e);
        if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(player(m)) * 0x2d2 + static_cast<uint32_t>(e) * 0x26) < 4)
            diplomacy_set_nonaggression_pact(game, player(m), e);
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0x2197) != 0) {
        bool all_asked = true;
        for (int e = 1; e <= 8; e++)
            if (other(e) && story_get_var(m, e + 0x218e) != 0)
                all_asked = false;
        if (all_asked) {
            story_set_var(m, 0x2197, 0);
            story_highlight_objective(game, 0x2186);
            // with an empire that signed: PlayVideo(text 6, 0x2186), the screen's
        }
    }
    if (trig(m, kTrigDaily) && story_get_var(m, 0x218c) != 0 && !active(kEnemy)) {
        story_new_message(game, 0x218d, 0);
        story_set_var(m, 0x218c, 0);
        story_start_timer(game, 0x218d, 1);
        story_set_var(m, 0xfdb, 1);
    }
    if (timer_expired(m, 0x218d)) {
        game_win(game, true);
        story_win_mission(game, 0, true);
    }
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

// 152 (0x5f70c4), story 0x98: an earthquake on a planet of the player (message 0x5f1):
// each building with 40 in 100 gets 20..75% of its hit points as damage, at most one
// short of all of them
void script_152(Game& game)
{
    auto& m = game.mem;
    if (!story_just_started(game, 0))
        return;
    story_new_message(game, 0x5f1, 0);
    const int p = story_resolve_planet(game, -player(m), 0);
    story_add_planet_id(m, p, 0x5f1);
    story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
    for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); b++) { // g_Planet_BuildingSlotsUsed
        BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
        if (r.type() == 0 || game.rng.draw(5, 0, 100) >= 0x28) // (st_rnd.cpp line 0xf37)
            continue;
        const int most = g::BuildingType_HitPoints(m, r.type());
        const int percent = game.rng.draw(5, 0x14, 0x4b); // (line 0xf3a)
        int32_t damage = r.get<int32_t>(4) + most * percent / 100;
        if (damage >= most)
            damage = most - 1;
        r.set<int32_t>(4, damage);
    }
    story_trigger_earthquake(game, p);
    story_win_mission(game, 0, true);
}

// 153 (0x5f72db), story 0x99: every 60 days (first after 10), once the player has item
// 133 and the planet picked has a building of type 0x35: message 0x5fb, those buildings'
// +0x18 falls to 10..80% (kept in var 0x5fb), and the planet gets info tag 0x5fb
void script_153(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0))
        story_start_timer(game, 0x5fb, 10);
    if (!timer_expired(m, 0x5fb))
        return;
    int p = 0;
    if (m.at<uint8_t>(0x98bce1 + static_cast<uint32_t>(player(m))) == 5) { // g_Item_EmpireStatus_Item133
        p = story_resolve_planet(game, -player(m), 0);
        if (story_find_building(game, p, 0x35) == 0)
            p = 0;
    }
    if (p == 0) {
        story_start_timer(game, 0x5fb, 0x3c);
        return;
    }
    story_new_message(game, race_message(m, 0x5fb), 0);
    const int percent = game.rng.draw(5, 10, 0x50); // (st_rnd.cpp line 0xf63)
    story_set_var(m, 0x5fb, percent);
    story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
    for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); b++) {
        BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
        if (r.type() == 0x35)
            r.raw[0x18] = static_cast<uint8_t>(r.raw[0x18] * percent / 100);
    }
    planet_add_info_tag(game, p, 0x5fb, true);
    story_add_planet_id(m, p, 0x5fb);
    story_win_mission(game, 0, true);
}

// 155 (0x5f7563), story 0x9b: with 6..39 planets, one of the player's whose base
// production is at most 100% (30 tries) loses half of it; message 0x60f when it has a
// building of type 0x13..0x16, else 0x610. A planet with info tag 0x669 is left alone.
void script_155(Game& game)
{
    auto& m = game.mem;
    if (!story_just_started(game, 0))
        return;
    const int planets = m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player(m)) * 4); // g_EmpirePlanetCount
    if (planets <= 5 || planets >= 0x28) {
        story_win_mission(game, 0, false);
        return;
    }
    int p = 0, tries = 30;
    do {
        p = story_resolve_planet(game, -player(m), 0);
        tries--;
    } while (tries != 0 && g::Planet_BaseProductionPercent(m, p) > 100);
    if (!planet_has_info_tag(game, p, 0x669)) {
        g::Planet_BaseProductionPercent(m, p) /= 2;
        bool found = false;
        for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); b++) {
            const int type = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b)).type();
            if (type >= 0x13 && type <= 0x16)
                found = true;
        }
        story_new_message(game, race_message(m, found ? 0x60f : 0x610), 0);
        story_add_planet_id(m, p, 0x60f);
        story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
    }
    story_win_mission(game, 0, true);
}

// 156 (0x5f77be), story 0x9c: a planet of the player: message 0x619, the +0x18 of its
// buildings of type 0x35 to 0, info tag 0x619
void script_156(Game& game)
{
    auto& m = game.mem;
    if (!story_just_started(game, 0))
        return;
    story_new_message(game, race_message(m, 0x619), 0);
    const int p = story_resolve_planet(game, -player(m), 0);
    story_add_planet_id(m, p, 0x619);
    for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); b++) {
        BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
        if (r.type() == 0x35)
            r.raw[0x18] = 0;
    }
    story_set_message_param(game, 1, g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188);
    planet_add_info_tag(game, p, 0x619, true);
    story_win_mission(game, 0, true);
}

using Script = void (*)(Game&);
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

bool message_answered(const Memory& m, int32_t id, int32_t value)
{
    return trig(m, 0xba24ae) && m.at<int32_t>(0xba24bc) == id && m.at<int32_t>(0xb835f0) == value; // g_StoryTrig_MessageAnswered, _MessageID, _MessageValue
}

bool message_expired(const Memory& m, int32_t id)
{
    return trig(m, 0xba24af) && m.at<int32_t>(0xba24bc) == id; // g_StoryTrig_MessageExpired
}

// 305 (0x6103ef), story 0x131: the news of a trader's fleet (owner 9, story id
// 10000..11000, not hidden), the nearest to the player's planets, for 14,000 (message
// 0xbeb, 100 days; var 0xbeb its story id). Paid (answer 3): the fleet is seen on radar
// (+0x53 bit 3, g_Story_RadarFleet) for 1440 days and more, until it is hidden, message
// 0xbec. Answer 4 asks again after 60 days, 5 or no answer ends it. The fleet lost in a
// battle before that, or taken from the traders: the end.
void script_305(Game& game)
{
    auto& m = game.mem;
    int32_t& radar = m.at<int32_t>(0xba13c0); // g_Story_RadarFleet
    if (story_just_started(game, 0)) {
        int pick = 0, best = 0;
        for (int f = 1; f <= m.at<int32_t>(0x993a58); f++) { // g_FleetCount
            const uint8_t* F = game.fleet(f);
            int16_t id;
            std::memcpy(&id, F + 0x16, 2);
            if (F[0x15] != 9 || id < 10000 || id > 11000 || (F[0x18] & 1))
                continue;
            const int d = fleet_distance_to_empire(game, f, -1);
            if (pick != 0 && d >= best)
                continue;
            pick = f;
            best = d;
        }
        if (pick != 0) {
            story_new_message(game, 0xbeb, 100);
            story_set_message_param(game, 1, std::string(reinterpret_cast<const char*>(game.fleet(pick))));
            int16_t id;
            std::memcpy(&id, game.fleet(pick) + 0x16, 2);
            story_set_var(m, 0xbeb, id);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, kTrigSpaceBattleEnded) && story_get_var(m, 0xbec) == 0) {
        const int id = story_get_var(m, 0xbeb);
        const int side = id == 0 ? 1 : battle_side_of_story(m, id);
        if (side != 0 && m.at<int32_t>(0x96e320) != // g_SpaceBattle_Winner
                             m.at<int32_t>(m.at<uint32_t>(0xba426c) + static_cast<uint32_t>(side - 1) * 0x30 + 0x18)) {
            story_remove_message(game, 0xbeb);
            story_win_mission(game, 0, true);
        }
    }
    // (too little money for answer 3: Story_DisableAnswer, compiled out)
    if (message_answered(m, 0xbeb, 3)) {
        story_set_var(m, 0xbec, 1);
        player_money(game, -14000.0);
        radar = story_resolve_fleet(game, story_get_var(m, 0xbeb), 0);
        story_add_end_action(game, 0xe, 0, 0x131);
        game.fleet(radar)[0x53] |= 8;
        story_start_timer(game, 0xbeb, 0x5a0);
    }
    if (message_answered(m, 0xbeb, 4))
        story_start_timer(game, 0xbed, 60);
    if (message_answered(m, 0xbeb, 5) || message_expired(m, 0xbeb))
        story_win_mission(game, 0, true);
    if (timer_expired(m, 0xbed)) {
        story_new_message(game, 0xbeb, 100);
        const int f = story_resolve_fleet(game, story_get_var(m, 0xbeb), 0);
        if (f == 0)
            throw StoryCheckFailed("story 305: no fleet (check failed, StFable 0x15c)");
        story_set_message_param(game, 1, std::string(reinterpret_cast<const char*>(game.fleet(f))));
    }
    if (timer_expired(m, 0xbeb)) {
        if (radar == 0) {
            story_win_mission(game, 0, true);
        } else if (uint8_t* F = game.fleet(radar); F[0x18] & 1) {
            F[0x53] &= 0xf7;
            const std::string name(reinterpret_cast<const char*>(F));
            radar = 0;
            story_new_message(game, 0xbec, 0);
            story_set_message_param(game, 1, name);
            story_win_mission(game, 0, true);
        } else {
            story_start_timer(game, 0xbeb, 10);
        }
    }
    if (trig(m, kTrigDaily) && radar != 0 && game.fleet(radar)[0x15] != 9) {
        radar = 0;
        story_win_mission(game, 0, true);
    }
}

// 307 (0x610e9c), story 0x133: the way through a wormhole (one not yet known at both
// ends, both with a fleet) for 12,000 (message 0xbff, 100 days, answer 4; var 0xbff its
// number). Paid: both ends known (+8, +0x14, their fleets' +0x53 bit 0). The original
// clears the weighted pick inside the loop, so the last fitting wormhole is taken; each
// still draws.
void script_307(Game& game)
{
    auto& m = game.mem;
    const auto hole = [](int i) { return 0x99c4a0 + static_cast<uint32_t>(i) * 0x1c; }; // g_Wormhole_X1
    if (story_just_started(game, 0)) {
        int pick = 0;
        for (int i = 1; i <= m.at<int32_t>(0x990b14); i++) { // g_WormholeCount
            const uint32_t w = hole(i);
            game.pick.reset();
            if (m.at<uint8_t>(w + 8) != 0 && m.at<uint8_t>(w + 0x14) != 0)
                continue;
            if (m.at<int16_t>(w + 0xa) > 0 && m.at<int16_t>(w + 0x16) > 0 && game.pick.pick(game.rng, 5, 1))
                pick = i;
        }
        if (pick != 0) {
            story_set_var(m, 0xbff, pick);
            story_new_message(game, 0xbff, 100);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (message_answered(m, 0xbff, 4)) {
        player_money(game, -12000.0);
        const uint32_t w = hole(story_get_var(m, 0xbff));
        m.at<uint8_t>(w + 8) = 1;
        game.fleet(m.at<int16_t>(w + 0xa))[0x53] |= 1;
        m.at<uint8_t>(w + 0x14) = 1;
        game.fleet(m.at<int16_t>(w + 0x16))[0x53] |= 1;
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0xbff, 3) || message_answered(m, 0xbff, 5) || message_expired(m, 0xbff))
        story_win_mission(game, 0, true);
}

struct Entry {
    int32_t id;
    Script run;
};

// the scripts in the order the pass runs them: the modules (Begin, Rnd, Brnd, Fable,
// Scen, Line, Elem; skipped in a network game), Net, then UpdateStoryState's own
constexpr Entry kModules[] = {
    {4, script_4}, {6, script_6}, {10, script_10}, {22, script_22}, {23, script_23}, {102, script_102}, {117, script_117}, {118, script_118}, {124, script_124}, {129, script_129}, {134, script_134}, {137, script_137}, {150, script_150}, {152, script_152}, {153, script_153}, {155, script_155}, {156, script_156}, {170, script_170}, {176, script_176}, {179, script_179}, {181, script_181}, {199, script_199}, {242, script_242}, {305, script_305}, {307, script_307}, {311, script_311}, {315, script_315}, {316, script_316}, {403, script_403}, {501, script_501}, {680, script_680}, {806, script_806}, {807, script_807}, {816, script_816}, {820, script_820}, {821, script_821}, {854, script_854}, {856, script_856}, {857, script_857}, {858, script_858},
};
constexpr Entry kOwn[] = {{400, script_400}, {401, script_401}};

} // namespace

void story_run_scripts(Game& game)
{
    auto& m = game.mem;
    for (const auto& list : game.story_lists.missions)
        for (const auto& [id, flag] : list) {
            bool known = false;
            for (const auto& e : kModules)
                known = known || e.id == id;
            for (const auto& e : kOwn)
                known = known || e.id == id;
            if (!known)
                throw std::logic_error("UpdateStoryState: story " + std::to_string(id) +
                                       " is running (its script is not ported)");
        }
    // A script's failed check (LogCheckError, then a CStdString thrown) lands in the
    // script's own catch: Story_WinMission(0, 1) for the current story, then the next
    // script.
    const auto run = [&](const auto& e) {
        try {
            e.run(game);
        } catch (const StoryCheckFailed&) {
            story_win_mission(game, 0, true);
        }
    };
    if (m.at<uint8_t>(0x99c582) == 0) // not a network game
        for (const auto& e : kModules)
            if (story_is_running(game, e.id, true))
                run(e);
    for (const auto& e : kOwn)
        if (story_is_running(game, e.id, true))
            run(e);
}

} // namespace ig2
