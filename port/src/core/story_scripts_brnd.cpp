// The story scripts of UpdateStoryState's pass (0x63c1c0): the random events of the campaigns (st_brnd.cpp),
// translated by tools/storydec.py from the original's code (what it cannot turn into
// C++, like the records built on the stack, is filled in by hand); the forms they are
// written in are in core/story_lib.h.
#include "core/story_scripts.h"

#include "core/ai.h"
#include "core/ai_daily.h"
#include "core/buildings.h"
#include "core/colonies.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/endgame.h"
#include "core/espionage.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/notify.h"
#include "core/planets.h"
#include "core/session.h"
#include "core/spies.h"
#include "core/story_globals.h"
#include "core/story_lib.h"
#include "core/trade.h"
#include "core/tutorial.h"

#include <cmath>
#include <string>

namespace ig2
{

// 220 (0x604e3c)
void script_220(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x13880;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8a1, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8a1, 0);
    }
    if (timer_expired(m, 0x8a1)) {
        if (at<uint8_t>(m, 0x983509, player(m)) == 5 && story_player_firepower(game) / 3 > 0x7e4) {
            story_new_message(game, 0x898, 0xa0);
        } else {
            story_start_timer(game, 0x8a1, 0x1f4);
        }
    }
    if ((message_answered(m, 0x898, 3)) || (message_answered(m, 0x899, 3))) {
        story_start_timer(game, 0x899, 0x168);
    }
    if (timer_expired(m, 0x899)) {
        story_new_message(game, 0x899, 0xa0);
    }
    if ((message_answered(m, 0x898, 2)) || (message_answered(m, 0x899, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x898), player(m), 0x898, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x898);
        story_set_var(m, 0x8a1, 1);
    }
    if ((message_answered(m, 0x898, 4)) || (message_expired(m, 0x898)) || (message_answered(m, 0x899, 4)) ||
        (message_expired(m, 0x899))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8a1) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x899);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) = m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) + 0x14;
        }
    }
}

// 221 (0x6056b7)
void script_221(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x30d40;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8ab, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8ab, 0);
    }
    if (timer_expired(m, 0x8ab)) {
        if (at<uint8_t>(m, 0x98361d, player(m)) == 5 && story_player_firepower(game) / 3 > 0x9d8) {
            story_new_message(game, 0x8a2, 0xa0);
        } else {
            story_start_timer(game, 0x8ab, 0x1f4);
        }
    }
    if ((message_answered(m, 0x8a2, 3)) || (message_answered(m, 0x8a3, 3))) {
        story_start_timer(game, 0x8a3, 0x168);
    }
    if (timer_expired(m, 0x8a3)) {
        story_new_message(game, 0x8a3, 0xa0);
    }
    if ((message_answered(m, 0x8a2, 2)) || (message_answered(m, 0x8a3, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8a2), player(m), 0x8a2, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8a2);
        story_set_var(m, 0x8ab, 1);
    }
    if ((message_answered(m, 0x8a2, 4)) || (message_expired(m, 0x8a2)) || (message_answered(m, 0x8a3, 4)) ||
        (message_expired(m, 0x8a3))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8ab) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8a3);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0xa;
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 0x16;
        }
    }
}

// 222 (0x605e1e)
void script_222(Game& game)
{
    auto& m = game.mem;
    int32_t fleet = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8b5, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8b5, 0);
    }
    if (timer_expired(m, 0x8b5)) {
        if (at<uint8_t>(m, 0x9831cd, player(m)) == 5 && story_player_firepower(game) / 3 > 0x3fc) {
            story_new_message(game, 0x8ac, 0xa0);
        } else {
            story_start_timer(game, 0x8b5, 0x1f4);
        }
    }
    if (message_answered(m, 0x8ac, 2)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8ac), player(m), 0x8ac, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8ac);
        story_set_var(m, 0x8b5, 1);
    }
    if ((message_answered(m, 0x8ac, 3)) || (message_expired(m, 0x8ac))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8b5) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8ad);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 8;
        }
    }
}

// 223 (0x6063d2)
void script_223(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x6978;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8bf, game.rng.draw(5, 0x7d0, 0xbb8));
        story_set_var(m, 0x8bf, 0);
    }
    if (timer_expired(m, 0x8bf)) {
        if (story_player_firepower(game) / 3 > 0x2d0) {
            story_new_message(game, 0x8b6, 0xa0);
        } else {
            story_start_timer(game, 0x8bf, 0x32);
        }
    }
    if ((message_answered(m, 0x8b6, 3)) || (message_answered(m, 0x8b7, 3))) {
        story_start_timer(game, 0x8b7, 0x168);
    }
    if (timer_expired(m, 0x8b7)) {
        story_new_message(game, 0x8b7, 0xa0);
    }
    if ((message_answered(m, 0x8b6, 2)) || (message_answered(m, 0x8b7, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8b6), player(m), 0x8b6, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8b6);
        story_set_var(m, 0x8bf, 1);
    }
    if ((message_answered(m, 0x8b6, 4)) || (message_expired(m, 0x8b6)) || (message_answered(m, 0x8b7, 4)) ||
        (message_expired(m, 0x8b7))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8bf) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8b7);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) = m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) + 5;
        }
    }
}

// 224 (0x606baf)
void script_224(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x38270;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8c9, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8c9, 0);
    }
    if (timer_expired(m, 0x8c9)) {
        if (at<uint8_t>(m, 0x98361d, player(m)) == 5 && story_player_firepower(game) / 3 > 0x5f0) {
            story_new_message(game, 0x8c0, 0xa0);
        } else {
            story_start_timer(game, 0x8c9, 0x1f4);
        }
    }
    if ((message_answered(m, 0x8c0, 3)) || (message_answered(m, 0x8c1, 3))) {
        story_start_timer(game, 0x8c1, 0x168);
    }
    if (timer_expired(m, 0x8c1)) {
        story_new_message(game, 0x8c1, 0xa0);
    }
    if ((message_answered(m, 0x8c0, 2)) || (message_answered(m, 0x8c1, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8c0), player(m), 0x8c0, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8c0);
        story_set_var(m, 0x8c9, 1);
    }
    if ((message_answered(m, 0x8c0, 4)) || (message_expired(m, 0x8c0)) || (message_answered(m, 0x8c1, 4)) ||
        (message_expired(m, 0x8c1))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8c9) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8c1);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) = m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) + 0xc;
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 4;
        }
    }
}

// 225 (0x6073ad)
void script_225(Game&) {}

// 226 (0x60749e)
void script_226(Game& game)
{
    auto& m = game.mem;
    int32_t fleet = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8dd, game.rng.draw(5, 0x9c4, 0xdac));
        story_set_var(m, 0x8dd, 0);
    }
    if (timer_expired(m, 0x8dd)) {
        if (story_player_firepower(game) / 2 > 0x208) {
            story_new_message(game, 0x8d4, 0xa0);
        } else {
            story_start_timer(game, 0x8dd, 0x32);
        }
    }
    if (message_answered(m, 0x8d4, 2)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8d4), player(m), 0x8d4, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8d4);
        story_set_var(m, 0x8dd, 1);
    }
    if ((message_answered(m, 0x8d4, 3)) || (message_expired(m, 0x8d4))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8dd) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8d5);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) = m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) + 0xa;
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0xa;
        }
    }
}

// 227 (0x607a47)
void script_227(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, fleet = 0, fleet2 = 0, fleet3 = 0;
    n = 0x2710;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8e7, game.rng.draw(5, 0x5dc, 0x7d0));
        story_set_var(m, 0x8e7, 0);
    }
    if (timer_expired(m, 0x8e7)) {
        story_new_message(game, 0x8de, 0xa0);
    }
    if ((message_answered(m, 0x8de, 3)) || (message_answered(m, 0x8df, 3))) {
        story_start_timer(game, 0x8df, 0x3c);
    }
    if (timer_expired(m, 0x8df)) {
        story_new_message(game, 0x8df, 0xa0);
    }
    if ((message_answered(m, 0x8de, 2)) || (message_answered(m, 0x8df, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8de), player(m), 0x8de, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8de);
        story_set_var(m, 0x8e7, 1);
    }
    n2 = 0;
    if ((message_answered(m, 0x8de, 4)) || (message_expired(m, 0x8de)) || (message_answered(m, 0x8df, 4)) ||
        (message_expired(m, 0x8df))) {
        story_new_fleet(game, game.keyed.get(5, 0x8de), 0xa, 0x8de, 0.0f, 1, 0);
        n2 = 1;
    }
    if ((timer_expired(m, 0x8e0)) || n2 != 0) {
        fleet = story_resolve_fleet(game, 0x8de, 1);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else {
            fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                              ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
            if (fleet2 == 0) {
                story_fleet_leave(game, 0x8de);
                story_win_mission(game, 0, true);
            } else {
                fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
            }
        }
        story_start_timer(game, 0x8e0, 4);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8e7) != 0) {
        fleet3 = story_find_design_in_fleets(game, player(m), 0x8df);
        if (fleet3 == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) && (fleet3 == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet3 ||
                                                               m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet3)) {
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 8;
        }
    }
}

// 228 (0x60839c)
void script_228(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x5dc0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8f1, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8f1, 0);
    }
    if (timer_expired(m, 0x8f1)) {
        if (at<uint8_t>(m, 0x9833f5, player(m)) == 5 && story_player_firepower(game) / 3 > 0xfa) {
            story_new_message(game, 0x8e8, 0xa0);
        } else {
            story_start_timer(game, 0x8f1, 0x1f4);
        }
    }
    if ((message_answered(m, 0x8e8, 3)) || (message_answered(m, 0x8e9, 3))) {
        story_start_timer(game, 0x8e9, 0x168);
    }
    if (timer_expired(m, 0x8e9)) {
        story_new_message(game, 0x8e9, 0xa0);
    }
    if ((message_answered(m, 0x8e8, 2)) || (message_answered(m, 0x8e9, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8e8), player(m), 0x8e8, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8e8);
        story_set_var(m, 0x8f1, 1);
    }
    if ((message_answered(m, 0x8e8, 4)) || (message_expired(m, 0x8e8)) || (message_answered(m, 0x8e9, 4)) ||
        (message_expired(m, 0x8e9))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8f1) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8e9);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0xc;
        }
    }
}

// 229 (0x608baa)
void script_229(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0;
    n = 0x3d090;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x8fb, game.rng.draw(5, 0x1f4, 0x3e8));
        story_set_var(m, 0x8fb, 0);
    }
    if (timer_expired(m, 0x8fb)) {
        if (at<uint8_t>(m, 0x983731, player(m)) == 5 && story_player_firepower(game) / 2 > 0xdc0) {
            story_new_message(game, 0x8f2, 0xa0);
        } else {
            story_start_timer(game, 0x8fb, 0x1f4);
        }
    }
    if ((message_answered(m, 0x8f2, 3)) || (message_answered(m, 0x8f3, 3))) {
        story_start_timer(game, 0x8f3, 0x168);
    }
    if (timer_expired(m, 0x8f3)) {
        story_new_message(game, 0x8f3, 0xa0);
    }
    if ((message_answered(m, 0x8f2, 2)) || (message_answered(m, 0x8f3, 2))) {
        player_money(game, static_cast<double>(-n));
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x8f2), player(m), 0x8f2, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x8f2);
        story_set_var(m, 0x8fb, 1);
    }
    if ((message_answered(m, 0x8f2, 4)) || (message_expired(m, 0x8f2)) || (message_answered(m, 0x8f3, 4)) ||
        (message_expired(m, 0x8f3))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) && story_get_var(m, 0x8fb) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x8f3);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
                   (fleet == 0 || m.at<int16_t>(g_SpaceBattle_Fleet1) == fleet || m.at<int16_t>(g_SpaceBattle_Fleet2) == fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) = m.at<int32_t>(g_StoryBonus_SpaceDamageBattle) + 0xa;
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0x10;
        }
    }
}

// 230 (0x6093c0)
void script_230(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, design = 0, value = 0, value2 = 0, n2 = 0, i = 0, n3 = 0, n4 = 0, n5 = 0, n6 = 0, n7 = 0, value3 = 0,
            i2 = 0, design2 = 0, value4 = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x8fe, empire);
        story_new_message(game, 0x8fc, 0x46);
        story_set_message_param(game, 1, race_name(game, empire));
        story_set_var(m, 0x905, 0);
    }
    if (message_answered(m, 0x8fc, 2)) {
        story_update_objective(game, 0x8fd, {race_name(game, story_get_var(m, 0x8fe))}, 1);
        design = unit_design_allocate_slot(game, player(m), 0);
        put_record(unit_design(game, player(m), design), 0x84,
                   {{0x16, 2, 1},
                    {0x18, 1, 1},
                    {0x19, 1, 1},
                    {0x1a, 1, 1},
                    {0x20, 4, 150000},
                    {0x24, 4, 300},
                    {0x3c, 4, 0x3dcccccd},
                    {0x40, 2, player(m)},
                    {0x44, 4, 12},
                    {0x48, 4, 12}},
                   game.keyed.get(5, 0x8fc));
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x8fc);
        story_set_var(m, 0x8fd, design);
        unit_design_recalc_stats(game, player(m), design, false, true);
        put<int32_t>(unit_design(game, player(m), design) + 0x20, get<int32_t>(unit_design(game, player(m), design) + 0x20) * 5);
        design = unit_design_allocate_slot(game, player(m), 0);
        put_record(unit_design(game, player(m), design), 0x84,
                   {{0x16, 2, 1},
                    {0x18, 1, 1},
                    {0x19, 1, 1},
                    {0x1a, 1, 1},
                    {0x20, 4, 150000},
                    {0x24, 4, 300},
                    {0x3c, 4, 0x3dcccccd},
                    {0x40, 2, player(m)},
                    {0x44, 4, 12},
                    {0x48, 4, 12}},
                   game.keyed.get(5, 0x8fd));
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x8fd);
        put<uint8_t>(unit_design(game, player(m), design) + 0x18, 0);
        unit_design_recalc_stats(game, player(m), design, false, true);
        put<int32_t>(unit_design(game, player(m), design) + 0x20, get<int32_t>(unit_design(game, player(m), design) + 0x20) * 5);
        story_start_timer(game, 0x8fc, 3);
        story_start_timer(game, 0x8fe, 0x438);
        show_notification(game, game.keyed.get(5, 0x8fe), 1, true, false);
    }
    if ((message_answered(m, 0x8fc, 3)) || (message_expired(m, 0x8fc))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x8fc)) {
        value = story_get_var(m, 0x8fd);
        value2 = story_get_var(m, 0x8fe);
        story_start_timer(game, 0x8fc, 3);
        n2 = 0;
        for (i = 1; n2 == 0 && i <= m.at<int32_t>(g_FleetUnitCount); i++) {
            if (get<int16_t>(game.fleet_unit(i) + 2) == value) {
                n3 = get<int16_t>(game.fleet_unit(i) + 0);
                if (get<uint8_t>(game.fleet(n3) + 0x15) == player(m) && get<int16_t>(game.fleet(n3) + 0x40) != 0 &&
                    get<int16_t>(game.fleet(n3) + 0x42) == 1) {
                    n4 = ftol(get<float>(game.fleet(n3) + 0x44));
                    if (at<int16_t>(m, g_Planet_VirusTime, n4 * 0x188) <= 0 &&
                        at<uint8_t>(m, g_PlanetOwnerIDs, n4 * 0x188) == value2) {
                        n5 = ftol(at<float>(m, g_PlanetXCoordinates_Array, n4 * 0x188)) - ftol(get<float>(game.fleet(n3) + 0x30));
                        n6 = ftol(at<float>(m, g_PlanetYCoordinates_Array, n4 * 0x188)) - ftol(get<float>(game.fleet(n3) + 0x34));
                        if (ftol(std::sqrt(static_cast<double>(n5 * n5 + n6 * n6))) < 0x14) {
                            story_new_message(game, 0x8fe, 0);
                            put<int16_t>(game.fleet_unit(i) + 2,
                                         static_cast<int16_t>(story_get_or_add_race_design(game, player(m), 0x8fd, 3)));
                            at<int32_t>(m, g_Planet_Population, n4 * 0x188) = at<int32_t>(m, g_Planet_Population, n4 * 0x188) / 2;
                            n7 = story_get_var(m, 0x905) + 1;
                            if (n7 == 3) {
                                story_start_timer(game, 0x8fe, 1);
                            }
                            story_set_var(m, 0x905, n7);
                            break;
                        }
                    }
                }
            }
        }
    }
    if (timer_expired(m, 0x8fe)) {
        value3 = story_get_var(m, 0x8fd);
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetUnitCount); i2++) {
            if (get<int16_t>(game.fleet_unit(i2) + 2) == value3 &&
                get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i2) + 0)) + 0x15) == player(m)) {
                break;
            }
        }
        if (i2 <= m.at<int32_t>(g_FleetUnitCount) || story_get_var(m, 0x905) != 0) {
            story_new_message(game, 0x8fd, 0);
        } else {
            story_new_message(game, 0x900, 0);
        }
        design2 = story_get_or_add_race_design(game, player(m), 0x8fd, 3);
        value4 = story_get_var(m, 0x8fd);
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetUnitCount); i2++) {
            if (get<int16_t>(game.fleet_unit(i2) + 2) == value4 &&
                get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i2) + 0)) + 0x15) == player(m)) {
                put<int16_t>(game.fleet_unit(i2) + 2, static_cast<int16_t>(design2));
            }
        }
        design_delete_units(game, player(m), value4, 0, true);
        story_start(game, 0x8fd, false);
        story_win_mission(game, 0, true);
    }
}

// 2301 (0x60a18f)
void script_2301(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x59e3, 0xa);
    }
    if (timer_expired(m, 0x59e3)) {
        story_start_timer(game, 0x59e3, 0xa);
        if (story_find_design_in_fleets(game, player(m), 0x8fd) == 0) {
            design_delete_units(game, player(m), story_get_or_add_race_design(game, player(m), 0x8fd, 3), 0, true);
            story_win_mission(game, 0, true);
        }
    }
}

// 231 (0x60a46a)
void script_231(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, planet = 0, design = 0, n2 = 0, planet2 = 0, value = 0, i = 0, n3 = 0, n4 = 0, n5 = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        if (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + empire) == 0) {
            story_win_mission(game, 0, false);
        } else {
            planet = story_resolve_planet(game, -empire, 0);
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, planet, 0x906);
            story_fail_objective(game, 0x906);
            story_new_message(game, 0x906, 0);
            story_set_message_param(game, 1, planet_name(game, planet));
        }
    }
    if (message_answered(m, 0x906, 3)) {
        design = unit_design_allocate_slot(game, player(m), 0);
        put_record(unit_design(game, player(m), design), 0x84,
                   {{0x16, 2, 1},
                    {0x18, 1, 1},
                    {0x19, 1, 1},
                    {0x1a, 1, 1},
                    {0x20, 4, 150000},
                    {0x24, 4, 300},
                    {0x3c, 4, 0x3dcccccd},
                    {0x40, 2, player(m)},
                    {0x44, 4, 13},
                    {0x48, 4, 13}},
                   game.keyed.get(5, 0x906));
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x906);
        story_set_var(m, 0x906, design);
        unit_design_recalc_stats(game, player(m), design, false, true);
        story_start_timer(game, 0x906, 3);
        story_update_objective(game, 0x907, {planet_name(game, story_resolve_planet(game, 0x906, 0))}, 1);
    }
    if ((message_answered(m, 0x906, 4)) || (message_expired(m, 0x906))) {
        story_win_mission(game, 0, true);
    }
    n2 = 0;
    if (trig(m, g_StoryTrig_DailyTick)) {
        planet2 = story_resolve_planet(game, 0x906, 0);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) == player(m)) {
            n2 = 1;
            story_win_mission(game, 0, true);
        } else {
            value = story_get_var(m, 0x906);
            story_start_timer(game, 0x906, 3);
            for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
                if (get<int16_t>(game.fleet_unit(i) + 2) == value) {
                    n3 = get<int16_t>(game.fleet_unit(i) + 0);
                    if (get<uint8_t>(game.fleet(n3) + 0x15) == player(m)) {
                        n4 = ftol(get<float>(game.fleet(n3) + 0x30)) -
                             ftol(at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188));
                        n5 = ftol(get<float>(game.fleet(n3) + 0x34)) -
                             ftol(at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188));
                        if (ftol(std::sqrt(static_cast<double>(n4 * n4 + n5 * n5))) < 0x14) {
                            story_new_message(game, 0x908, 0);
                            story_add_planet_id(m, planet2, 0x5a47);
                            story_start(game, 0x907, false);
                            n2 = 1;
                            fleet_delete(game, n3);
                            story_win_mission(game, 0, true);
                            break;
                        }
                    }
                }
            }
        }
    }
    if (n2 != 0) {
        design_delete_units(game, player(m), story_get_or_add_race_design(game, player(m), 0x906, 3), 0, true);
    }
}

// 2311 (0x60ae05)
void script_2311(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x5a47, 2);
    }
    if (timer_expired(m, 0x5a47)) {
        story_play_video(game, game.keyed.get(6, 0x908));
        story_remove_planet(game, story_resolve_planet(game, 0x5a47, 0));
        story_win_mission(game, 0, true);
    }
}

// 232 (0x60b0fa)
void script_232(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        for (i = 1; i < m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if ((at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) > 0x32 || at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == 0) &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) == 0 && game.rng.draw(5, 0, 2) == 0) {
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) = 1;
                n++;
            }
        }
        if (n != 0) {
            story_new_message(game, 0x910, 0);
        }
        story_win_mission(game, 0, true);
    }
}

// 233 (0x60b406)
void script_233(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, i2 = 0, planet = 0, i3 = 0, planet2 = 0;
    if (story_just_started(game, 0)) {
        n = story_find_top_production_planets(game);
        if (n == 0) {
            story_win_mission(game, 0, false);
        } else {
            story_new_message(game, 0x91a, 0x64);
            for (i = 0; i < 3; i++) {
                if (at<int32_t>(m, 0x0, n + i * 4) <= 0) {
                    throw StoryCheckFailed("check");
                }
                story_add_planet_id(m, at<int32_t>(m, 0x0, n + i * 4), i + 0x91a);
                story_set_message_param(game, i + 1, planet_name(game, at<int32_t>(m, 0x0, n + i * 4)));
            }
        }
    }
    if (message_answered(m, 0x91a, 2)) {
        for (i2 = 0; i2 < 3; i2++) {
            planet = story_resolve_planet(game, i2 + 0x91a, 0);
            planet_add_info_tag(game, planet, 0x91b, true);
            planet_adjust_morale_penalty(game, planet, -0x14);
        }
        story_start_timer(game, 0x91b, 0x438);
    }
    if ((message_answered(m, 0x91a, 3)) || (message_expired(m, 0x91a))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x91b)) {
        story_new_message(game, 0x91b, 0);
        for (i3 = 0; i3 < 3; i3++) {
            planet2 = story_resolve_planet(game, i3 + 0x91a, 0);
            planet_remove_info_tag(game, planet2, 0x91b, false);
            planet_adjust_morale_penalty(game, planet2, 0x14);
        }
        story_win_mission(game, 0, true);
    }
}

// 234 (0x60b97c)
void script_234(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, i2 = 0, n3 = 0;
    float n2 = 0;
    if (story_just_started(game, 0)) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) < 5) {
            story_win_mission(game, 0, false);
        } else {
            if (story_in_history(game, 0xeb)) {
                story_win_mission(game, 0, true);
            } else {
                story_new_message(game, 0x924, 0);
                n = 0;
                for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
                    if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m)) {
                        n = n + at<int32_t>(m, g_Planet_Population, i * 0x188);
                    }
                }
                story_set_event_param(game, 1, ftol(static_cast<double>(n) * 0.9));
                story_set_event_param(game, 2, ftol(static_cast<double>(n) * 0.8));
                story_set_event_param(game, 3, ftol(static_cast<double>(n) * 0.7));
            }
        }
    }
    if ((message_answered(m, 0x924, 2)) || (message_answered(m, 0x924, 3)) || (message_answered(m, 0x924, 4))) {
        n2 = 0.9f;
        if (message_answered(m, 0x924, 3)) {
            n2 = 0.8f;
        } else if (message_answered(m, 0x924, 4)) {
            n2 = 0.7f;
        }
        for (i2 = 1; i2 < m.at<int32_t>(g_MaxPlanets_Global); i2++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == player(m)) {
                at<int32_t>(m, g_Planet_Population, i2 * 0x188) =
                    ftol(static_cast<double>(at<int32_t>(m, g_Planet_Population, i2 * 0x188)) * n2);
            }
        }
        if (message_answered(m, 0x924, 3)) {
            story_start_timer(game, 0x924, 0x32);
        } else if (message_answered(m, 0x924, 4)) {
            story_start_timer(game, 0x925, 0x32);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x924)) {
        story_new_message(game, 0x925, 0);
        empire_morale_penalty(m, 0x28);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x925)) {
        story_new_message(game, 0x926, 0);
        empire_morale_penalty(m, 0x46);
        n3 = count_available_missions(game, -1, 0);
        if (n3 != 0) {
            research_set_status(game, n3, 5, -1);
            story_set_message_param(game, 1, item_name(game, n3));
        } else {
            story_set_message_param(game, 1, game.keyed.get(5, 0x925));
        }
        story_win_mission(game, 0, true);
    }
}

// 235 (0x60c187)
void script_235(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, n3 = 0, i2 = 0, value = 0, n4 = 0, n5 = 0, i3 = 0, n6 = 0, n7 = 0, n8 = 0, n9 = 0, fleet = 0;
    float n2 = 0;
    int32_t a2c8[7] = {};
    int32_t a2a0[7] = {};
    if (story_just_started(game, 0)) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) < 5) {
            story_win_mission(game, 0, false);
        } else {
            if (story_in_history(game, 0xea)) {
                story_win_mission(game, 0, true);
            } else {
                story_new_message(game, 0x92e, 0);
                n = 0;
                for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
                    if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m)) {
                        n = n + at<int32_t>(m, g_Planet_Population, i * 0x188);
                    }
                }
                story_set_event_param(game, 1, ftol(static_cast<double>(n) * 0.85));
                story_set_event_param(game, 2, ftol(static_cast<double>(n) * 0.75));
                story_set_event_param(game, 3, ftol(static_cast<double>(n) * 0.65));
            }
        }
    }
    if ((message_answered(m, 0x92e, 2)) || (message_answered(m, 0x92e, 3)) || (message_answered(m, 0x92e, 4))) {
        n2 = 0.85f;
        if (message_answered(m, 0x92e, 3)) {
            n2 = 0.75f;
        } else if (message_answered(m, 0x92e, 4)) {
            n2 = 0.65f;
        }
        n3 = 0;
        for (i2 = 1; i2 < m.at<int32_t>(g_MaxPlanets_Global); i2++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == player(m)) {
                n3 = ftol((1.0f - n2) * static_cast<double>(at<int32_t>(m, g_Planet_Population, i2 * 0x188)) +
                          static_cast<double>(n3));
                at<int32_t>(m, g_Planet_Population, i2 * 0x188) =
                    ftol(static_cast<double>(at<int32_t>(m, g_Planet_Population, i2 * 0x188)) * n2);
            }
        }
        story_set_var(m, 0x92f, n3);
        if (message_answered(m, 0x92e, 3)) {
            story_start_timer(game, 0x92e, 0x32);
        } else if (message_answered(m, 0x92e, 4)) {
            story_start_timer(game, 0x92f, 0x32);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if ((timer_expired(m, 0x92e)) || (timer_expired(m, 0x92f))) {
        a2c8[0] = 7;
        a2c8[1] = 0xf;
        a2c8[2] = 0x1e;
        a2c8[3] = 0x32;
        a2c8[4] = 0x50;
        a2c8[5] = 0x8c;
        a2c8[6] = -1;
        a2a0[0] = 0x385;
        a2a0[1] = 0x385;
        a2a0[2] = 0x386;
        a2a0[3] = 0x386;
        a2a0[4] = 0x387;
        a2a0[5] = 0x387;
        a2a0[6] = 0x387;
        value = story_get_var(m, 0x92f);
        n4 = ((timer_expired(m, 0x92e)) != 0 ? 3 : 6) + value / 0x222e0;
        n5 = 0;
        for (i3 = 0; a2c8[i3] > 0 && value > a2c8[i3] * 0x3e8; i3++) {
            n5 = a2c8[i3];
        }
        n6 = a2c8[i3];
        n7 = i3 + 0x92e;
        n8 = i3 + 0x92f;
        if (n6 == -1) {
            n6 = 0x118;
        }
        n9 = (value - n5 * 0x3e8) / (n6 - n5) * n4 / 0x3e8;
        if (n9 > n4) {
            n9 = n4;
        } else if (n9 < 0) {
            n9 = 0;
        }
        story_new_message(game, 0x92f, 0);
        fleet = story_new_fleet(game, game.keyed.get(5, 0x92f), player(m), 0, 0.0f, 1, 0);
        fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_add_ships(game, -fleet, story_get_or_add_race_design(game, player(m), n7, 3), n4 - n9);
        story_add_ships(game, -fleet, story_get_or_add_race_design(game, player(m), n8, 3), n9);
        story_add_units(game, -fleet, story_get_or_add_race_design(game, player(m), a2a0[i3], 3), n4);
        story_win_mission(game, 0, true);
    }
}

// 236 (0x60ccaf)
void script_236(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, n = 0, i = 0, n2 = 0, i2 = 0;
    if (story_just_started(game, 0)) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) < 0xa) {
            story_win_mission(game, 0, false);
        } else {
            story_new_message(game, 0x938, 0x64);
            player_money(game, 12000.0);
            planet = story_resolve_planet(game, -player(m), 0);
            story_add_planet_id(m, planet, 0x938);
            story_set_message_param(game, 1, planet_name(game, planet));
        }
    }
    if ((message_answered(m, 0x938, 2)) || (message_expired(m, 0x938))) {
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x938, 3)) {
        story_start_timer(game, 0x938, 0x32);
    }
    if (trig(m, g_StoryTrig_MessageStep) && m.at<int32_t>(g_StoryTrig_MessageID) == 0x938 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x938, 0) * 0x188) != player(m)) {
        story_disable_answer(m, 4);
    }
    if (message_answered(m, 0x938, 4)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x938, 0) * 0x188) == player(m)) {
            planet_adjust_morale_penalty(game, story_resolve_planet(game, 0x938, 0), 0x1e);
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x938)) {
        story_new_message(game, 0x939, 0x64);
    }
    if (message_answered(m, 0x939, 2)) {
        n = story_reveal_planet_near_player(game);
        if (n == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, n, 0x938);
        story_set_planet_owner(game, n, player(m), 0xa);
        at<int32_t>(m, g_Planet_Population, n * 0x188) = 0x2800;
        story_place_starting_buildings(game, 0x938);
        story_fill_planet_from_txt(game, 0x938);
        story_new_fleet(game, game.keyed.get(5, 0x938), player(m), 0x938, 0.0f, -n, 0x14);
        story_add_ships(game, 0x938, 3, 3);
        story_add_ships(game, 0x938, 2, 5);
        story_release_fleet(game, 0x938);
        story_new_fleet(game, game.keyed.get(5, 0x939), player(m), 0x939, 0.0f, -n, 0x14);
        story_release_fleet(game, 0x939);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x939, 3)) {
        story_start_timer(game, 0x939, 0x32);
    }
    if (message_answered(m, 0x939, 4)) {
        story_start_timer(game, 0x93a, 6);
    }
    if (message_expired(m, 0x939)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x939)) {
        story_new_message(game, 0x93a, 0);
        empire_morale_penalty(m, 0xa);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x93a)) {
        story_new_message(game, 0x93b, 0);
        for (i = 0; i < 5; i++) {
            game.pick.reset();
            n2 = 0;
            for (i2 = 1; i2 < m.at<int32_t>(g_MaxPlanets_Global); i2++) {
                if (at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i2 * 0x188 + player(m) * 2) == 0 &&
                    game.pick.pick(game.rng, 5, 1) != 0) {
                    n2 = i2;
                }
            }
            if (n2 == 0) {
                break;
            }
            at<int16_t>(m, g_Empire_PlanetKnowledge_Map, n2 * 0x188 + player(m) * 2) = 1;
        }
        story_win_mission(game, 0, true);
    }
}

// 237 (0x60d6ec)
void script_237(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x942, 0);
        story_start_timer(game, 0x942, 0xc8);
        m.at<int32_t>(g_Story_SeerShowsAllFleets) = 1;
        story_update_objective(game, 0x943, {}, 1);
    }
    if (timer_expired(m, 0x942)) {
        m.at<int32_t>(g_Story_SeerShowsAllFleets) = 0;
        story_new_message(game, 0x943, 0);
        story_win_mission(game, 0, true);
    }
}

// 238 (0x60d9aa)
void script_238(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x94c, 0x3c);
    }
    if (message_answered(m, 0x94c, 2)) {
        m.at<int32_t>(g_Story_RadarBoost) = 1;
        story_start_timer(game, 0x94c, 0x2d0);
    }
    if ((message_answered(m, 0x94c, 3)) || (message_expired(m, 0x94c))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x94c)) {
        story_new_message(game, 0x94d, 0);
        m.at<int32_t>(g_Story_RadarBoost) = 0;
        story_win_mission(game, 0, true);
    }
}

// 239 (0x60dd33)
void script_239(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, planet = 0, planet2 = 0, roll = 0, roll2 = 0, n2 = 0, n3 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        n = 0;
        for (i = 1; i <= m.at<int32_t>(g_WormholeCount); i++) {
            if (at<uint8_t>(m, g_Wormhole_Seen1, i * 0x1c) != 0 && at<uint8_t>(m, g_Wormhole_Seen2, i * 0x1c) != 0) {
                n = 1;
            }
        }
        if (n == 0) {
            story_win_mission(game, 0, false);
        } else {
            planet = story_resolve_planet(game, -player(m), 0);
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            story_set_var(m, 0x957, 0);
            story_new_message(game, 0x956, 0x50);
            story_add_planet_id(m, planet, 0x956);
            story_set_message_param(game, 1, planet_name(game, planet));
        }
    }
    if (message_answered(m, 0x956, 2)) {
        story_set_var(m, 0x957, 1);
        text = game.keyed.get(5, 0x956);
        story_new_fleet(game, text, player(m), 0x956, 0.0f, 2, story_resolve_planet(game, 0x956, 0));
        story_add_ships(game, 0x956, 0x1c, 1);
        story_release_fleet(game, 0x956);
    }
    if ((message_answered(m, 0x956, 3)) || (message_expired(m, 0x956))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x957) != 0 &&
        story_find_design_in_fleets(game, player(m), 0x1c) == 0) {
        story_new_message(game, 0x957, 0);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x11) {
        story_new_message(game, 0x958, 0);
        planet2 = story_resolve_planet(game, 0x956, 0);
        roll = game.rng.draw(5, 0x14, 0x1c);
        roll2 = game.rng.draw(5, 1, 0x168);
        n2 = ftol(std::cos(static_cast<double>(roll2) * 3.1415 / 180.0) * static_cast<double>(roll));
        n3 = wormhole_create(
            game, ftol(get<float>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x30)),
            ftol(get<float>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x34)),
            ftol(static_cast<double>(n2) + at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188)),
            ftol(static_cast<double>(ftol(std::sin(static_cast<double>(roll2) * 3.1415 / 180.0) * static_cast<double>(roll))) +
                 at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188)));
        if (n3 != 0) {
            at<uint8_t>(m, g_Wormhole_Seen1, n3 * 0x1c) = 1;
            put<uint8_t>(
                game.fleet(at<int16_t>(m, g_Wormhole_End1Fleet, n3 * 0x1c)) + 0x53,
                static_cast<uint8_t>((get<uint8_t>(game.fleet(at<int16_t>(m, g_Wormhole_End1Fleet, n3 * 0x1c)) + 0x53) | 1)));
            at<uint8_t>(m, g_Wormhole_Seen2, n3 * 0x1c) = 1;
            put<uint8_t>(
                game.fleet(at<int16_t>(m, g_Wormhole_End2Fleet, n3 * 0x1c)) + 0x53,
                static_cast<uint8_t>((get<uint8_t>(game.fleet(at<int16_t>(m, g_Wormhole_End2Fleet, n3 * 0x1c)) + 0x53) | 1)));
        }
        starmap_sync_wormhole_sprites(game);
        story_win_mission(game, 0, true);
    }
}

} // namespace ig2
