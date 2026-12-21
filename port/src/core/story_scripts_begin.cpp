// The story scripts of UpdateStoryState's pass (0x63c1c0): the opening stories (st_begin.cpp),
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

// 1 (0x5df270)
void script_1(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, planet2 = 0, i = 0, fleet = 0, n = 0, n2 = 0, n3 = 0, n4 = 0, n5 = 0, n6 = 0;
    std::string text;
    int32_t a3c[3] = {};
    int32_t a24[5] = {};
    a24[0] = 0;
    a24[1] = 0x1f4;
    a24[2] = 0x15e;
    a24[3] = 0x15e;
    a24[4] = 0xfa;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, 0xb, 0);
        if (planet == 0) {
            game_assert(0x14);
        }
        if (planet == 0) {
            planet = story_pick_free_planet_at_distance(game, 0x23, 0x50);
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, planet, 0xb);
        }
        story_unhide_planet(game, 0xb);
        story_set_planet_owner(game, planet, 0xa, -1);
        story_set_planet_radar_alert(game, 0xb, 1);
        story_place_starting_buildings(game, 0xb);
        story_fill_planet_from_txt(game, 0xb);
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet * 0x188 + player(m) * 2) = 0;
        story_new_fleet(game, game.keyed.get(5, 0xb), 0xa, 0xb, 0.06f, 2, planet);
        story_add_ships(game, 0xb, 3, 2);
        story_add_ships(game, 0xb, 2, 3);
        story_add_units(game, 0xb, 1, 2);
        story_start_timer(game, 0x12, 0x1e);
        if (story_fleet_to_fleet(game, 0xb, -player(m)) == 0) {
            story_fleet_to_planet(game, 0xb, -player(m));
        }
        story_flag_put(m, 0xb, 0);
        story_start_timer(game, 0x13, 0xa);
    }
    if (timer_expired(m, 0x12)) {
        planet2 = story_resolve_planet(game, 0xb, 0);
        story_new_fleet(game, game.keyed.get(5, 0xc), 0xa, 0xc, 0.06f, 2, planet2);
        story_add_ships(game, 0xc, 3, 2);
        story_add_ships(game, 0xc, 2, 3);
        story_add_units(game, 0xc, 1, 2);
        if (story_fleet_to_fleet(game, 0xc, -player(m)) == 0) {
            story_fleet_to_planet(game, 0xc, -player(m));
        }
    }
    if (timer_expired(m, 0xc) && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xb, 0) * 0x188) == 0xa) {
        story_flag_put(m, 0xb, 1);
        story_new_message(game, 0xb, 0);
        story_set_message_param(game, 0xb, planet_name(game, story_resolve_planet(game, 0xb, 0)));
    }
    if (message_viewed(m, 0xb)) {
        story_fail_objective(game, 0xb);
        story_update_objective(game, 0xb, {planet_name(game, story_resolve_planet(game, 0xb, 0))}, 1);
    }
    if ((trig(m, g_StoryTrig_SpaceBattleStarted) &&
         (get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet1)) + 0x16) == 0xb ||
          get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet2)) + 0x16) == 0xb)) ||
        (trig(m, g_StoryTrig_SpaceBattleStarted) &&
         (get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet1)) + 0x16) == 0xc ||
          get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet2)) + 0x16) == 0xc))) {
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
    }
    if (trig(m, g_StoryTrig_GroundBattleEnded) && m.at<int32_t>(g_StoryTrig_GroundPlanet) == story_resolve_planet(game, 0xb, 0) &&
        trig(m, g_StoryTrig_GroundAttackerWon)) {
        story_new_message(game, 0xc, 0);
        player_money(game, 12000.0);
        story_highlight_objective(game, 0xb);
        if (story_resolve_fleet(game, 0xb, 0) == 0 && story_resolve_fleet(game, 0xc, 0) == 0 &&
            story_resolve_fleet(game, 0xe, 0) == 0) {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x13)) {
        a3c[0] = 0xb;
        a3c[1] = 0xc;
        a3c[2] = 0xe;
        for (i = 0; i < 3; i++) {
            fleet = story_resolve_fleet(game, a3c[i], 0);
            if (fleet != 0 && story_fleet_idle(game, -fleet) != 0 && story_fleet_to_fleet(game, a3c[i], -player(m)) == 0) {
                story_fleet_to_planet(game, a3c[i], -player(m));
            }
        }
        story_start_timer(game, 0x13, 0xa);
    }
    if (timer_expired(m, 0xb)) {
        text = game.keyed.get(5, 0xe);
        story_new_fleet(game, text, 0xa, 0xe, 0.06f, 2, story_resolve_fleet(game, 0xb, 0));
        story_add_ships(game, 0xe, 3, 3);
        story_add_ships(game, 0xe, 2, 5);
        story_add_units(game, 0xe, 1, 4);
        if (story_fleet_to_fleet(game, 0xe, -player(m)) == 0) {
            story_fleet_to_planet(game, 0xe, -player(m));
        }
        story_new_message(game, 0xd, 0);
    }
    if (trig(m, g_StoryTrig_PlanetInRadar) && m.at<int32_t>(g_StoryTrig_RadarPlanet) == story_resolve_planet(game, 0xb, 0) &&
        story_flag_is_clear(game, 0xb) != 0) {
        story_flag_put(m, 0xb, 1);
        story_start_timer(game, 0xc, 1);
        story_start_timer(game, 0xb, a24[m.at<int32_t>(g_Difficulty)]);
    }
    n = story_space_battle_ended(m, 0xb);
    if (n == 0) {
        n2 = story_space_battle_ended(m, 0xc);
        if (n2 == 0) {
            n3 = story_space_battle_ended(m, 0xe);
            if (n3 == 0) {
                goto L5e01b3;
            }
        }
    }
    if (story_flag_is_clear(game, 0xb) != 0) {
        story_flag_put(m, 0xb, 1);
        story_start_timer(game, 0xc, 5);
        story_start_timer(game, 0xb, a24[m.at<int32_t>(g_Difficulty)]);
    }
    if (story_resolve_fleet(game, 0xb, 0) == 0 && story_resolve_fleet(game, 0xc, 0) == 0 &&
        story_resolve_fleet(game, 0xe, 0) == 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xb, 0) * 0x188) != 0xa) {
        story_win_mission(game, 0, true);
    }
L5e01b3:;
    n4 = story_space_battle_ended(m, 0xe);
    if (n4 != 0 &&
        m.at<int32_t>(g_SpaceBattle_Winner) == at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n4 * 0x30) &&
        story_fleet_to_fleet(game, 0xe, -player(m)) == 0) {
        story_fleet_to_planet(game, 0xe, -player(m));
    }
    n5 = story_space_battle_ended(m, 0xc);
    if (n5 != 0 &&
        m.at<int32_t>(g_SpaceBattle_Winner) == at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n5 * 0x30) &&
        story_fleet_to_fleet(game, 0xc, -player(m)) == 0) {
        story_fleet_to_planet(game, 0xc, -player(m));
    }
    n6 = story_space_battle_ended(m, 0xb);
    if (n6 != 0 &&
        m.at<int32_t>(g_SpaceBattle_Winner) == at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n6 * 0x30) &&
        story_fleet_to_fleet(game, 0xb, -player(m)) == 0) {
        story_fleet_to_planet(game, 0xb, -player(m));
    }
}

// 5 (0x5e1246)
void script_5(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, fleet = 0, n = 0, n2 = 0, n3 = 0, n4 = 0, n5 = 0, i = 0, n6 = 0, n7 = 0, n8 = 0, n9 = 0, n10 = 0, n11 = 0,
            n12 = 0, n13 = 0, i2 = 0, n14 = 0, n15 = 0, n16 = 0, fleet2 = 0, n17 = 0, n18 = 0;
    if (story_just_started(game, 0) || (timer_expired(m, 0x3b))) {
        if (story_resolve_fleet(game, -player(m), 0) == 0) {
            throw StoryCheckFailed("check");
        }
        planet = story_resolve_planet(game, -player(m), 0);
        story_add_planet_id(m, planet, 0x33);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_fleet(
            game, game.keyed.get(5, 0x33), 0xd, 0x33,
            static_cast<double>((m.at<int32_t>(g_Difficulty) == 1
                                     ? 5
                                     : (m.at<int32_t>(g_Difficulty) == 2 ? 6 : (m.at<int32_t>(g_Difficulty) == 3 ? 7 : 8)))),
            1, 0x78);
        story_start_timer(game, 0x33, 1);
        story_fleet_to_planet(game, 0x33, 0x33);
        story_new_message(game, 0x33, 0);
        story_set_message_param(game, 1, planet_name(game, planet));
        story_set_var(m, 0x33, 0);
        story_set_var(m, 0x34, 0);
        story_set_var(m, 0x35, 0);
    }
    if (message_viewed(m, 0x33)) {
        story_update_objective(game, 0x33, {}, 1);
        story_fleet_bit(game, 0x33, 0x53, 1, true);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        fleet = story_resolve_fleet(game, 0x33, 0);
        if (fleet == 0) {
            throw StoryCheckFailed("check");
        }
        if (m.at<int32_t>(g_Difficulty) == 1) {
            n = 1;
        } else if (m.at<int32_t>(g_Difficulty) == 2) {
            n = 2;
        } else {
            n = (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x33, 0) * 0x188) != 0xd
                     ? (get<int32_t>(game.fleet(fleet) + 0x5c) != 0 ? 3 : 2)
                     : 2);
            if (n != 3 && m.at<int32_t>(g_Difficulty) == 4 && story_resolve_fleet(game, -player(m), 0) == 0) {
                n = 4;
            }
        }
        if (n == 4) {
            story_fleet_go_to_planet(game, 0x33, 0x33);
        } else if (n == 3) {
            story_fleet_to_planet(game, 0x33, 0x33);
        } else if (n == 2) {
            n2 = 3;
            n3 = get<int32_t>(game.fleet(fleet) + 0x60);
            n4 = 0;
            n5 = 0;
            for (i = 1; i <= m.at<int32_t>(g_FleetCount); i++) {
                if (get<uint8_t>(game.fleet(i) + 0x15) == player(m)) {
                    n6 = (get<int32_t>(game.fleet(i) + 0x60) <= n3 / 2 ? 1 : (get<int32_t>(game.fleet(i) + 0x60) <= n3 ? 2 : 3));
                    if (n6 < n2) {
                        n2 = n6;
                        n5 = i;
                        n7 = ftol(get<float>(game.fleet(fleet) + 0x30)) - ftol(get<float>(game.fleet(i) + 0x30));
                        n8 = ftol(get<float>(game.fleet(fleet) + 0x34)) - ftol(get<float>(game.fleet(i) + 0x34));
                        n4 = ftol(std::sqrt(static_cast<double>(n7 * n7 + n8 * n8)));
                    } else if (n6 == n2) {
                        n9 = ftol(get<float>(game.fleet(fleet) + 0x30)) - ftol(get<float>(game.fleet(i) + 0x30));
                        n10 = ftol(get<float>(game.fleet(fleet) + 0x34)) - ftol(get<float>(game.fleet(i) + 0x34));
                        n11 = ftol(std::sqrt(static_cast<double>(n9 * n9 + n10 * n10)));
                        if (n5 == 0 || n11 < n4) {
                            n5 = i;
                            n4 = n11;
                        }
                    }
                }
            }
            if (n5 != 0) {
                fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(n5)), 0);
            } else {
                story_fleet_leave(game, 0x33);
                story_fleet_bit(game, 0x33, 0x53, 1, false);
                story_set_var(m, 0x35, 1);
            }
        } else {
            n12 = 0;
            n13 = 0;
            for (i2 = 1; i2 <= m.at<int32_t>(g_FleetCount); i2++) {
                if (get<uint8_t>(game.fleet(i2) + 0x15) == player(m)) {
                    n14 = ftol(get<float>(game.fleet(fleet) + 0x30)) - ftol(get<float>(game.fleet(i2) + 0x30));
                    n15 = ftol(get<float>(game.fleet(fleet) + 0x34)) - ftol(get<float>(game.fleet(i2) + 0x34));
                    n16 = ftol(std::sqrt(static_cast<double>(n14 * n14 + n15 * n15)));
                    if (n12 == 0 || n16 < n13) {
                        n13 = n16;
                        n12 = i2;
                    }
                }
            }
            if (n12 == 0) {
                story_fleet_leave(game, 0x33);
                story_fleet_bit(game, 0x33, 0x53, 1, false);
                story_set_var(m, 0x35, 1);
            } else {
                fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(n12)), 0);
            }
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x35) != 0) {
        fleet2 = story_resolve_fleet(game, 0x33, 0);
        if (fleet2 != 0 && story_fleet_idle(game, -fleet2) != 0) {
            story_fleet_leave(game, -fleet2);
        }
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x10 &&
        m.at<int32_t>(g_StorySpecial_Data1) == 0x33) {
        story_win_mission(game, 0, true);
    }
    n17 = story_space_battle_ended(m, 0x33);
    if (n17 != 0 && space_battle_ended_empire(m, player(m)) != 0) {
        n18 = story_space_battle_ended(m, 0x33);
        if (n18 == 0 ||
            m.at<int32_t>(g_SpaceBattle_Winner) == at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n18 * 0x30)) {
            if (story_get_var(m, 0x34) == 0 && m.at<int32_t>(g_Difficulty) > 2 &&
                story_resolve_planet(game, -player(m), 1) != 0) {
                story_set_var(m, 0x34, 1);
                story_new_message(game, 0x35, 0);
            }
        } else {
            empire_morale_penalty(m, 0x14);
            story_new_message(game, 0x34, 0);
            story_start(game, 0x33, false);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_GroundBattleEnded) &&
        m.at<int32_t>(g_StoryTrig_GroundPlanet) == story_resolve_planet(game, 0x33, 0)) {
        if (trig(m, g_StoryTrig_GroundAttackerWon)) {
            if (story_get_var(m, 0x33) == 0) {
                story_set_var(m, 0x33, 1);
                if (story_resolve_planet(game, -player(m), 1) != 0) {
                    story_new_message(game, 0x36, 0);
                }
            }
        } else if (story_resolve_fleet(game, 0x33, 0) != 0) {
            story_fleet_leave(game, 0x33);
            story_fleet_bit(game, 0x33, 0x53, 1, false);
            story_set_var(m, 0x35, 1);
        } else {
            story_new_message(game, 0x34, 0);
            story_start(game, 0x33, false);
            story_win_mission(game, 0, true);
        }
    }
}

// 51 (0x5e237b)
void script_51(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        put<int32_t>(unit_design(game, player(m), story_get_or_add_race_design(game, player(m), 0x1ff, 3)) + 0x24,
                     get<int32_t>(unit_design(game, player(m), story_get_or_add_race_design(game, player(m), 0x1ff, 3)) + 0x24) /
                         2);
        show_notification(game, game.keyed.get(5, 0x1ff), 1, true, false);
        story_win_mission(game, 0, true);
    }
}

// 7 (0x5e3195)
void script_7(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, i = 0, n4 = 0, n5 = 0, planet = 0, i2 = 0, n6 = 0, n7 = 0;
    std::string text;
    int32_t a108[5] = {};
    n = 0x3a98;
    a108[0] = 0;
    a108[1] = 0x3e8;
    a108[2] = 0x30c;
    a108[3] = 0x276;
    a108[4] = 0x1f4;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x47, 0x14);
        story_new_message(game, 0x47, 0);
        story_flag_put(m, 0x47, 0);
        story_flag_put(m, 0x48, 0);
    }
    if (timer_expired(m, 0x47)) {
        n2 = 0;
        n3 = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m) &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                n4 = at<int32_t>(m, g_Planet_TankProductionCapacity, i * 0x188) + at<int32_t>(m, g_Planet_BuildingCount, i * 4);
                if (n3 == 0 || n4 > n2) {
                    n3 = i;
                    n2 = n4;
                }
            }
        }
        if (n3 == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, n3, 0x49);
        story_set_var(m, 0x47, 4);
        story_new_message(game, 0x48, 0x96);
        story_set_event_param(game, 1, story_get_var(m, 0x47));
        story_set_event_param(game, 2, n * story_get_var(m, 0x47));
        story_set_message_param(game, 3, planet_name(game, n3));
        story_set_event_param(game, 4, a108[m.at<int32_t>(g_Difficulty)]);
    }
    if (message_answered(m, 0x48, 2)) {
        story_start_timer(game, 0x48, a108[m.at<int32_t>(g_Difficulty)]);
        story_flag_put(m, 0x47, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_flag_get(game, 0x47) != 0) {
        story_highlight_objective(game, 0x47);
        text = std::to_string(story_timer_days_left(game, 0x48));
        story_update_objective(game, 0x47, {planet_name(game, story_resolve_planet(game, 0x49, 0)), text}, 1);
    }
    if (message_answered(m, 0x48, 3)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x48)) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_flag_get(game, 0x47) != 0) {
        n5 = 0;
        planet = story_resolve_planet(game, 0x49, 0);
        for (i2 = 1; i2 <= m.at<int32_t>(g_TankStackCount); i2++) {
            if (at<int16_t>(m, g_TankStacks_Design, i2 * 8) != 0x7fff &&
                get<int16_t>(unit_design(game, side_owner(game, at<int16_t>(m, g_TankStacks_Owner, i2 * 8)),
                                         at<int16_t>(m, g_TankStacks_Design, i2 * 8)) +
                             0x16) == 2 &&
                get<int32_t>(unit_design(game, side_owner(game, at<int16_t>(m, g_TankStacks_Owner, i2 * 8)),
                                         at<int16_t>(m, g_TankStacks_Design, i2 * 8)) +
                             0x44) == 0x13 &&
                at<int16_t>(m, g_TankStacks_Owner, i2 * 8) == -planet) {
                n5 = n5 + at<int32_t>(m, g_TankStacks_Count, i2 * 8);
            }
        }
        story_get_var(m, 0x47);
        if (n5 >= story_get_var(m, 0x47)) {
            n5 = story_get_var(m, 0x47);
            for (i2 = 1; i2 <= m.at<int32_t>(g_TankStackCount) && n5 > 0; i2++) {
                if (at<int16_t>(m, g_TankStacks_Design, i2 * 8) != 0x7fff &&
                    get<int16_t>(unit_design(game, side_owner(game, at<int16_t>(m, g_TankStacks_Owner, i2 * 8)),
                                             at<int16_t>(m, g_TankStacks_Design, i2 * 8)) +
                                 0x16) == 2 &&
                    get<int32_t>(unit_design(game, side_owner(game, at<int16_t>(m, g_TankStacks_Owner, i2 * 8)),
                                             at<int16_t>(m, g_TankStacks_Design, i2 * 8)) +
                                 0x44) == 0x13) {
                    n6 = at<int16_t>(m, g_TankStacks_Owner, i2 * 8);
                    if (n6 == -planet) {
                        n7 = (n5 < at<int32_t>(m, g_TankStacks_Count, i2 * 8) ? n5 : at<int32_t>(m, g_TankStacks_Count, i2 * 8));
                        tanks_delete(game, n6, at<int16_t>(m, g_TankStacks_Design, i2 * 8), n7);
                        n5 = n5 - n7;
                    }
                }
            }
            story_timer_stop(game, 0x48);
            player_money(game, static_cast<double>(n * story_get_var(m, 0x47)));
            if (story_flag_get(game, 0x48) != 0) {
                story_new_message(game, 0x4b, 0);
                story_win_mission(game, 0, true);
            } else if (story_pick_free_planet_at_distance(game, 0x50, 0) != 0) {
                story_new_message(game, 0x49, 0);
            } else {
                story_win_mission(game, 0, true);
            }
            story_flag_put(m, 0x47, 0);
            story_highlight_objective(game, 0x47);
        }
    }
    if (message_answered(m, 0x49, 2)) {
        story_update_objective(game, 0x49, {}, 1);
        story_start_timer(game, 0x49, 0x168);
        m.at<int32_t>(g_Story_DestroyerDoublePrice) = 1;
    }
    if (message_answered(m, 0x49, 3)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x48)) {
        story_new_message(game, 0x4a, 0);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x49)) {
        m.at<int32_t>(g_Story_DestroyerDoublePrice) = 0;
        story_win_mission(game, 0, true);
    }
}

// 8 (0x5e3ed3)
void script_8(Game& game)
{
    auto& m = game.mem;
    int32_t design = 0, n = 0, n2 = 0, i = 0;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x51, 0);
        design = story_get_or_add_race_design(game, player(m), 0x51, 3);
        put<int32_t>(unit_design(game, player(m), design) + 0x6c, 3);
        put<int32_t>(unit_design(game, player(m), design) + 0x74, m.at<int32_t>(g_Game_CurrentYear));
        put<int32_t>(unit_design(game, player(m), design) + 0x78, m.at<int32_t>(g_Game_CurrentMonth));
        put<int32_t>(unit_design(game, player(m), design) + 0x7c, m.at<int32_t>(g_Game_CurrentDay));
        put<int32_t>(unit_design(game, player(m), design) + 0x24, get<int32_t>(unit_design(game, player(m), design) + 0x24) / 3);
        n = m.at<int32_t>(g_Market_SlotCount);
        m.at<int32_t>(g_Market_SlotCount) = m.at<int32_t>(g_Market_SlotCount) + 1;
        std::memcpy(&at<uint8_t>(m, 0x99ca88, n * 0x84), unit_design(game, player(m), design), 0x84); // the market's slot
        story_set_var(m, 0x52, n);
        story_set_var(m, 0x59, 0);
    }
    if (message_viewed(m, 0x51)) {
        story_update_objective(game, 0x51, {}, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        n2 = 0;
        for (i = 0; i < m.at<int32_t>(g_Market_SlotCount); i++) {
            if (at<int16_t>(m, g_MarketSlot_Kind, i * 0x84) > 0 && at<int32_t>(m, g_MarketSlot_StoryDesignId, i * 0x84) == 0x51) {
                n2 = 1;
            }
        }
        if (n2 == 0) {
            story_new_message(game, 0x52, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x13 &&
        (player(m) == 0 || m.at<int32_t>(g_StorySpecial_Data1) == player(m)) && story_get_var(m, 0x59) == 0 &&
        get<int32_t>(unit_design(game, player(m), m.at<int32_t>(g_StorySpecial_Data2)) + 0x80) == 0x51) {
        story_new_message(game, 0x53, 0);
        story_set_var(m, 0x59, 1);
    }
}

// 9 (0x5e4427)
void script_9(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, value = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_known_empire(game, 0, 0, 0);
        if (at<uint8_t>(m, g_DiplomacyMatrix_TradeAgreement, player(m) * 0x2d2 + empire * 0x26) != 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x5b, 0x3e8);
        story_set_var(m, 0x5c, empire);
        story_new_message(game, 0x5b, 0x78);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x5c)));
        story_set_event_param(game, 2, story_get_var(m, 0x5b));
    }
    if (timer_expired(m, 0x5b)) {
        if (at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x5c)) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x5c, 0x78);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x5c)));
        story_set_event_param(game, 2, story_get_var(m, 0x5b));
    }
    if ((message_answered(m, 0x5b, 2)) || (message_answered(m, 0x5c, 2))) {
        player_money(game, static_cast<double>(-story_get_var(m, 0x5b)));
        value = story_get_var(m, 0x5b);
        at<uint8_t>(m, g_DiplomacyMatrix_TradeAgreement, player(m) * 0x2d2 + value * 0x26) = 1;
        at<uint8_t>(m, g_DiplomacyMatrix_TradeAgreement, value * 0x2d2 + player(m) * 0x26) = 1;
        place_building_on_planet(game, story_resolve_planet(game, -value, 0), 0x30, true, 0, -1, -1);
        story_set_diplomatic_state(game, player(m), value, 0x14);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x5b, 3)) {
        story_start_timer(game, 0x5b, 0x12c);
    }
    if ((message_answered(m, 0x5b, 4)) || (message_answered(m, 0x5c, 3)) || (message_answered(m, 0x5c, 4))) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x5b)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x5c)) {
        story_win_mission(game, 0, true);
    }
}

// 11 (0x5e5863)
void script_11(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x6f, 0x5a);
    }
    if (message_viewed(m, 0x6f)) {
        story_start_timer(game, 0x6f, 0x398);
        story_set_var(m, 0x6f, 1);
    }
    if (message_expired(m, 0x6f)) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0xa &&
        (player(m) == 0 || m.at<int32_t>(g_StorySpecial_Data1) == player(m)) && story_get_var(m, 0x6f) != 0) {
        story_new_message(game, 0x70, 0);
        empire_morale_penalty(m, 0x1e);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6f)) {
        story_new_message(game, 0x71, 0);
        story_win_mission(game, 0, true);
    }
}

// 12 (0x5e5c28)
void script_12(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, i = 0, n4 = 0, n5 = 0, n6 = 0;
    n = 0;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x79, 0);
        if (at<int32_t>(m, g_EmpireActiveResearchID, player(m) * 4) == 0) {
            n = 1;
        } else {
            story_set_var(m, 0x81, 1);
            story_start_timer(game, 0x81, 0xb4);
        }
    }
    if (timer_expired(m, 0x81) && story_get_var(m, 0x81) != 0) {
        story_set_var(m, 0x81, 0);
        n = 1;
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0xd &&
        (player(m) == 0 || m.at<int32_t>(g_StorySpecial_Data1) == player(m)) && story_get_var(m, 0x81) != 0) {
        story_set_var(m, 0x81, 0);
        n = 1;
    }
    if (n != 0) {
        n2 = 0;
        n3 = 0x64;
        for (i = 1; i <= 0xc0; i++) {
            n4 = -1;
            if (n4 == -1) {
                n4 = player(m);
            }
            n5 = i * 0x114 + 0x982d38;
            if (at<uint8_t>(m, 0x45, n5 + n4) != 0 && at<uint8_t>(m, 0x45, n5 + n4) <= 3 &&
                (at<uint8_t>(m, 0x2d, n5) == 0 ||
                 at<uint8_t>(m, g_EmpireResearchStatus_Base, at<uint8_t>(m, 0x2d, n5) * 0x114 + n4) == 5) &&
                (at<uint8_t>(m, 0x2e, n5) == 0 ||
                 at<uint8_t>(m, g_EmpireResearchStatus_Base, at<uint8_t>(m, 0x2e, n5) * 0x114 + n4) == 5) &&
                (at<uint8_t>(m, 0x2f, n5) == 0 ||
                 at<uint8_t>(m, g_EmpireResearchStatus_Base, at<uint8_t>(m, 0x2f, n5) * 0x114 + n4) == 5)) {
                n6 = at<uint8_t>(m, 0x982df0, i * 0x114);
                if (n6 == 0) {
                    n6 = 0x14;
                }
                if (n2 == 0 || n3 > n6) {
                    n2 = i;
                    n3 = n6;
                }
            }
        }
        if (n2 > 0) {
            story_set_var(m, 0x79, n2);
            story_set_var(m, 0x7a, at<int32_t>(m, g_Item_ResearchPoints, n2 * 0x114));
            story_set_var(m, 0x7a, at<int32_t>(m, g_Item_ResearchCost, n2 * 0x114));
            story_new_message(game, 0x79, 0);
            story_set_message_param(game, 1, item_name(game, n2));
            at<int32_t>(m, g_Item_ResearchPoints, n2 * 0x114) = at<int32_t>(m, g_Item_ResearchPoints, n2 * 0x114) / 3;
            at<int32_t>(m, g_ResearchProgressArray, n2 * 0x114 + player(m) * 4) =
                at<int32_t>(m, g_ResearchProgressArray, n2 * 0x114 + player(m) * 4) / 3;
            at<int32_t>(m, g_Item_ResearchCost, n2 * 0x114) = at<int32_t>(m, g_Item_ResearchCost, n2 * 0x114) / 3;
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0xd &&
        (player(m) == 0 || m.at<int32_t>(g_StorySpecial_Data1) == player(m)) &&
        m.at<int32_t>(g_StorySpecial_Data2) == story_get_var(m, 0x79)) {
        story_new_message(game, 0x7a, 0);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x79) != 0 &&
        at<uint8_t>(m, g_EmpireResearchStatus_Base, story_get_var(m, 0x79) * 0x114 + player(m)) == 5) {
        story_win_mission(game, 0, true);
    }
}

// 19 (0x5e63e4)
void script_19(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, n4 = 0, empire = 0, n6 = 0, i = 0;
    n = 0;
    n2 = 0;
    if (story_just_started(game, 0)) {
        if (start_counter_espionage(game, 0x14) != 0) {
            n2 = 1;
            story_win_mission(game, 0, true);
        } else {
            n = 1;
            story_start_timer(game, 0xc4, 0xa);
        }
    }
    if (timer_expired(m, 0xc4)) {
        story_new_message(game, 0xbf, 0);
        story_play_video(game, game.keyed.get(6, 0xbf));
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0xbf, 0)));
        story_start_timer(game, 0xbf, 0x12c);
        story_start_timer(game, 0xc3, 0x50);
        story_start_timer(game, 0xc5, 0x8c);
        story_start_timer(game, 0xc6, 0xc8);
    }
    if ((timer_expired(m, 0xc3)) || (timer_expired(m, 0xc6)) || (timer_expired(m, 0xc5))) {
        if (start_counter_espionage(game, 0x28) != 0) {
            n2 = 1;
            story_win_mission(game, 0, true);
        } else {
            n = 2;
        }
    }
    if (timer_expired(m, 0xbf)) {
        if (start_counter_espionage(game, 0x28) != 0) {
            story_new_message(game, 0xc1, 0);
            story_message_sender(
                m, (m.at<int32_t>(g_Spy_CounterIntelCatcherIndex) != 0
                        ? at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_Spy_CounterIntelCatcherIndex) * 0x4c)
                        : 1));
            story_win_mission(game, 0, true);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (n != 0) {
        find_building_on_empire_planets(game, player(m), n3, n4, n == 1);
        if (n3 != 0) {
            story_add_planet_id(m, n3, 0xbf);
            // the building found is damaged by 40..90% of its type's hit points, never destroyed
            uint8_t* b = building(game, n3, n4);
            const int32_t full = at<int32_t>(m, g_BuildingType_HitPoints, b[0] * 0x24);
            int32_t damage = get<int32_t>(b + 4) + full * game.rng.draw(5, 0x28, 0x5a) / 0x64;
            if (damage >= full) {
                damage = full - 1;
            }
            put<int32_t>(b + 4, damage);
            show_notification(game,
                              text_format(game.keyed.get(5, 0xbf),
                                          item_name(game, at<uint8_t>(m, g_BuildingTypeData, b[0] * 0x24)),
                                          planet_name(game, n3)),
                              1, false, false);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (n2 != 0) {
        empire = story_pick_empire(game, 5, 1, 0);
        n6 = 0;
        for (i = 1; i <= at<int32_t>(m, g_Empire_SpySlotCount, empire * 4); i++) {
            if (at<int16_t>(m, g_Spy_State, empire * 0x3dc + i * 0x4c) > 0) {
                n6 = i;
            }
        }
        if (n6 != 0) {
            espionage_add_log_message(game, 3, m.at<int32_t>(g_Spy_CounterIntelCatcherIndex), 0, 0, 0, 0, empire, n6, 0, 0, 0, 0,
                                      0, 0);
        }
    }
}

// 20 (0x5e6bf2)
void script_20(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, n = 0, n2 = 0, i2 = 0, n3 = 0, n4 = 0, n6 = 0, n7 = 0, i3 = 0, n8 = 0, n9 = 0;
    if (story_just_started(game, 0)) {
        for (i = 1; i <= 8 && (i == player(m) || at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + i) == 0 ||
                               at<uint8_t>(m, g_EmpireActiveFlags, i) == 0);
             i++) {
        }
        if (i > 8) {
            n = 0xf4240;
            n2 = 0;
            for (i2 = 1; i2 <= m.at<int32_t>(g_MaxPlanets_Global); i2++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) != 0 &&
                    at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) != player(m) &&
                    at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) != 5) {
                    n3 = planet_distance_to_empire(m, i2, -1);
                    if (n3 < n) {
                        n = n3;
                        n2 = i2;
                    }
                }
            }
            if (n2 == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, n2, 0xc9);
            story_fail_objective(game, 0xc9);
            i = at<uint8_t>(m, g_PlanetOwnerIDs, n2 * 0x188);
            discover_empire(game, i);
            story_new_message(game, 0xc9, 0);
            story_set_message_param(game, 1, race_name(game, i));
            story_set_message_param(game, 2, planet_name(game, n2));
        }
        story_start_timer(game, 0xc9, 0x14);
        story_set_var(m, 0xc9, i);
    }
    if (timer_expired(m, 0xc9)) {
        story_new_message(game, 0xca, 0);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0xc9)));
        story_set_var(m, 0xca, 1);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 3 && m.at<int32_t>(g_StorySpy_What) == 1 &&
        m.at<uint8_t>(g_StorySpy_Success) != 0 && m.at<int32_t>(g_StorySpy_Mission) == 4 &&
        m.at<int32_t>(g_StorySpy_TargetEmpire) == story_get_var(m, 0xc9) && story_get_var(m, 0xca) >= 1 &&
        story_get_var(m, 0xca) <= 2) {
        n4 = 0;
        n6 = 0;
        n7 = 5;
        for (i3 = 0; i3 < 5; i3++) {
            n8 = at<int32_t>(m, g_StorySpy_Param1, i3 * 4);
            if (n8 != 0) {
                n9 = -1;
                if (n9 == -1) {
                    n9 = player(m);
                }
                if (at<uint8_t>(m, g_EmpireResearchStatus_Base, n8 * 0x114 + n9) != 0 &&
                    at<uint8_t>(m, g_EmpireResearchStatus_Base, n8 * 0x114 + n9) <= 4) {
                    n6++;
                    if (game.rng.draw(n7, 1, n6) <= 1) {
                        n4 = n8;
                    }
                }
            }
        }
        if (n4 != 0) {
            story_new_message(game, 0xcb, 0);
            story_set_message_param(game, 1, item_name(game, n4));
            story_set_var(m, 0xcb, n4);
            story_set_var(m, 0xca, 3);
        } else if (story_get_var(m, 0xca) == 1) {
            story_new_message(game, 0xce, 0);
            story_set_var(m, 0xca, 2);
        } else {
            story_new_message(game, 0xcf, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 3 && m.at<int32_t>(g_StorySpy_What) == 1 &&
        m.at<uint8_t>(g_StorySpy_Success) != 0 && m.at<int32_t>(g_StorySpy_Mission) == 8 &&
        m.at<int32_t>(g_StorySpy_TargetEmpire) == story_get_var(m, 0xc9) && story_get_var(m, 0xca) == 3 &&
        m.at<int32_t>(g_StorySpy_Target) == story_get_var(m, 0xcb)) {
        story_new_message(game, 0xcc, 0);
        story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_SpyEvent_SpyIndex) * 0x4c));
        story_win_mission(game, 0, true);
    } else if (story_get_var(m, 0xca) == 3 &&
               at<uint8_t>(m, g_EmpireResearchStatus_Base, story_get_var(m, 0xcb) * 0x114 + player(m)) == 5) {
        story_new_message(game, 0xcd, 0);
        story_win_mission(game, 0, true);
    }
}

// 21 (0x5e7589)
void script_21(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n3 = 0, n4 = 0, i = 0, n5 = 0, n7 = 0, n8 = 0, n9 = 0, i2 = 0, n10 = 0, n11 = 0, n12 = 0, value = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        n3 = 0;
        n4 = 5;
        for (i = 1; i <= 8; i++) {
            if (i != player(m) && i != 5 && at<uint8_t>(m, g_EmpireActiveFlags, i) != 0) {
                n5 = (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + i) != 0 ? 0xa : 1);
                n3 = n3 + n5;
                if (game.rng.draw(n4, 1, n3) <= n5) {
                    n = i;
                }
            }
        }
        if (n == 0) {
            throw StoryCheckFailed("check");
        }
        n7 = 0;
        n8 = 5;
        n9 = 0;
        for (i2 = 1; i2 < at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i2++) {
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i2 * 0x4c) != 0 &&
                at<uint8_t>(m, g_Spy_DoubleAgentFor, player(m) * 0x3dc + i2 * 0x4c) != 0) {
                n9 = i2;
                n = at<uint8_t>(m, g_Spy_DoubleAgentFor, player(m) * 0x3dc + i2 * 0x4c);
                break;
            }
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i2 * 0x4c) != 0) {
                n10 = (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i2 * 0x4c) - 1 != 0 ? 1 : 0xa);
                n7 = n7 + n10;
                if (game.rng.draw(n8, 1, n7) <= n10) {
                    n9 = i2;
                }
            }
        }
        if (n9 == 0) {
            throw StoryCheckFailed("check");
        }
        at<uint8_t>(m, g_Spy_DoubleAgentFor, player(m) * 0x3dc + n9 * 0x4c) = static_cast<uint8_t>(n);
        story_set_var(m, 0xd3, n9);
        story_new_message(game, 0xd3, 0);
        story_start_timer(game, 0xd3, 0x168);
    }
    if (timer_expired(m, 0xd3)) {
        story_new_message(game, 0xd5, 0);
        empire_morale_penalty(m, -4);
        story_win_mission(game, 0, true);
    }
    n11 = 0;
    n12 = 0;
    if (trig(m, g_StoryTrig_DailyTick) && at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + story_get_var(m, 0xd3) * 0x4c) == 0) {
        n12 = 1;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 3 && m.at<int32_t>(g_StorySpy_What) == 1 &&
        m.at<int32_t>(g_StorySpy_Code) == 1) {
        value = story_get_var(m, 0xd3);
        if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 3 && m.at<int32_t>(g_StorySpy_What) == 1 &&
            m.at<int32_t>(g_StorySpy_Code) == 1 && (value == 0 || m.at<int32_t>(g_SpyEvent_SpyIndex) == value)) {
            n11 = 1;
        }
    }
    if (n11 != 0) {
        if (m.at<int32_t>(g_SpyEvent_SpyIndex) == story_get_var(m, 0xd3)) {
            story_new_message(game, 0xd6, 0);
            story_win_mission(game, 0, true);
        }
    } else if (n12 != 0) {
        story_new_message(game, 0xd7, 0);
        story_win_mission(game, 0, true);
    }
}

// 24 (0x5e97a2)
void script_24(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0, fleet = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xf1, 0xa);
    }
    if (timer_expired(m, 0xf1)) {
        n = 0;
        n2 = 0;
        for (i = 1; i <= m.at<int32_t>(g_FleetCount); i++) {
            if (get<uint8_t>(game.fleet(i) + 0x15) == 9 && get<int16_t>(game.fleet(i) + 0x16) >= 0x2710 &&
                get<int16_t>(game.fleet(i) + 0x16) <= 0x2af8 && (get<uint8_t>(game.fleet(i) + 0x18) & 1) == 0) {
                n3 = fleet_distance_to_empire(game, i, -1);
                if (n == 0 || n3 < n2) {
                    n = i;
                    n2 = n3;
                }
            }
        }
        if (n != 0 && n2 < 0x50) {
            story_set_var(m, 0xf1, get<int16_t>(game.fleet(n) + 0x16));
            story_set_var(m, 0xf2, ftol(get<float>(game.fleet(n) + 0x44)));
            put<int16_t>(game.fleet(n) + 0x16, 0xf1);
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 2)));
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 8)));
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 1)));
            fleet_set_order(game, n, 0, 0, 0, 0);
            story_new_message(game, 0xf1, 0);
            story_set_message_param(game, 1, fleet_text(game, n));
            story_start_timer(game, 0xf2, 0x190);
        } else {
            story_start_timer(game, 0xf1, 0xa);
        }
    }
    if ((trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 2 &&
         m.at<int32_t>(g_StoryTrig_ArrivedTargetStoryID) == 0xf1 &&
         get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m)) ||
        (timer_expired(m, 0xf2))) {
        fleet = story_resolve_fleet(game, 0xf1, 0);
        if (fleet == 0) {
            throw StoryCheckFailed("check");
        }
        put<int16_t>(game.fleet(fleet) + 0x16, static_cast<int16_t>(story_get_var(m, 0xf1)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xfd)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xf7)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xfe)));
        fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(story_get_var(m, 0xf2))), 0);
        fleet_set_order(game, m.at<int32_t>(g_StoryTrig_ArrivedFleet), 0, 0, 0, 0);
        if (timer_expired(m, 0xf2)) {
            story_new_message(game, 0xf3, 0);
            story_set_message_param(game, 1, fleet_text(game, fleet));
            story_win_mission(game, 0, true);
        } else {
            story_set_var(m, 0xf9, 1);
            story_timer_stop(game, 0xf2);
            story_new_message(game, 0xf2, 0);
            player_money(game, 4000.0);
            story_set_message_param(game, 1, fleet_text(game, fleet));
            story_win_mission(game, 0, true);
        }
    }
}

} // namespace ig2
