// The story scripts of UpdateStoryState's pass (0x63c1c0): the random events (st_rnd.cpp),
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

// 101 (0x5e9fce)
void script_101(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, planet2 = 0, fleet = 0, fleet2 = 0, n = 0, n2 = 0, i = 0, n3 = 0, n4 = 0, n5 = 0, n6 = 0, n7 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) >= 0xf) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x3f3, 0);
        planet = story_resolve_planet(game, -player(m), 0);
        story_add_planet_id(m, planet, 0x3f3);
        story_add_planet_id(m, story_pick_free_planet_at_distance(game, 0x64, 0), 0x3f4);
        story_new_message(game, 0x3f3, 0x14);
        story_set_message_param(game, 1, race_name(game, player(m)));
        story_set_message_param(game, 2, planet_name(game, planet));
    }
    if (message_answered(m, 0x3f3, 2)) {
        story_start_timer(game, 0x3fb, 0x3c);
    }
    if (timer_expired(m, 0x3fb)) {
        planet2 = story_resolve_planet(game, 0x3f3, 0);
        story_new_fleet(game, game.keyed.get(5, 0x3f3), 9, 0x3f3, 0.04f, 1, (planet2 & 0xffff) * 0x10000);
        story_fleet_bit(game, 0x3f3, 0x53, 2, true);
        story_fleet_go_to_planet(game, 0x3f3, 0x3f3);
    }
    if (message_answered(m, 0x3f3, 3)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x3f3)) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x3f3) {
        if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
            story_resolve_planet(game, 0x3f3, 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget)) {
            story_new_message(game, 0x3fb, 0);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x3f4, 0)));
            story_fleet_go_to_planet(game, 0x3f3, 0x3f4);
            story_start_timer(game, 0x3f3, 0xf);
            story_fleet_bit(game, 0x3f3, 0x53, 1, true);
        } else if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
                   story_resolve_planet(game, 0x3f4, 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget)) {
            if (get<int32_t>(game.fleet(story_resolve_fleet(game, 0x3f3, 0)) + 0x54) <= 1) {
                story_new_message(game, 0x3f5, 0);
                story_set_diplomatic_state(game, player(m), 9, 3);
                player_money(game, 3500.0);
            } else {
                story_new_message(game, 0x3f4, 0);
                story_set_diplomatic_state(game, player(m), 9, 7);
                player_money(game, 10000.0);
            }
            story_delete_fleet(game, 0x3f4);
            fleet = story_resolve_fleet(game, 0x3f3, 0);
            if (fleet != 0) {
                story_fleet_bit(game, 0x3f3, 0x53, 2, false);
                put<int16_t>(game.fleet(fleet) + 0x16, static_cast<int16_t>(trader_next_story_id(game)));
                put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xf7)));
                put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xfe)));
                put<int32_t>(game.fleet(fleet) + 0x3c, 0);
                put<uint8_t>(game.fleet(fleet) + 0x18, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x18) & 0xfe)));
                fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(story_resolve_planet(game, -player(m), 0))), 0);
            }
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x3f3)) {
        story_resolve_planet(game, 0x3f4, 0);
        text = game.keyed.get(5, 0x3f4);
        story_new_fleet(game, text, 0xa, 0x3f4, 0.05f, -story_resolve_planet(game, 0x3f4, 0), 0);
        story_fleet_to_fleet(game, 0x3f4, 0x3f3);
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted) &&
        (get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet1)) + 0x16) == 0x3f3 ||
         get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet2)) + 0x16) == 0x3f3) &&
        trig(m, g_StoryTrig_SpaceBattleStarted) &&
        (get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet1)) + 0x16) == 0x3f4 ||
         get<int16_t>(game.fleet(m.at<int16_t>(g_SpaceBattle_Fleet2)) + 0x16) == 0x3f4)) {
        fleet2 = story_resolve_fleet(game, 0x3f3, 0);
        if (fleet2 == 0) {
            throw StoryCheckFailed("check");
        }
        n = ftol(get<float>(game.fleet(fleet2) + 0x30));
        n2 = ftol(get<float>(game.fleet(fleet2) + 0x34));
        for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
            if (get<uint8_t>(game.fleet(i) + 0x15) == player(m)) {
                n3 = ftol(static_cast<double>(n) - get<float>(game.fleet(i) + 0x30));
                n4 = ftol(static_cast<double>(n2) - get<float>(game.fleet(i) + 0x34));
                if (ftol(std::sqrt(static_cast<double>(n3 * n3) + static_cast<double>(n4 * n4))) < 0xa) {
                    add_fleet_to_space_war(game, i);
                    m.at<int32_t>(g_StoryBattle_FleetAdded_Unused) = 1;
                    m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
                    m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
                }
            }
        }
    }
    n5 = story_space_battle_ended(m, 0x3f3);
    if (n5 != 0) {
        if (story_resolve_fleet(game, 0x3f3, 0) != 0) {
            story_fleet_go_to_planet(game, 0x3f3, 0x3f4);
        } else {
            story_new_message(game, 0x3f8, 0);
            if (story_fleet_go_to_planet(game, 0x3f4, 0x3f4) == 0) {
                story_win_mission(game, 0, true);
            }
        }
    }
    n6 = story_space_battle_ended(m, 0x3f4);
    if (n6 != 0) {
        if (story_resolve_fleet(game, 0x3f3, 0) == 0) {
            n7 = story_space_battle_ended(m, 0x3f4);
            if (n7 != 0) {
                goto L5eaf60;
            }
            story_win_mission(game, 0, true);
        } else {
        L5eaf60:;
            story_fleet_go_to_planet(game, 0x3f4, 0x3f4);
        }
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x3f4) {
        story_delete_fleet(game, 0x3f4);
        story_win_mission(game, 0, true);
    }
}

// 108 (0x5ebaa0)
void script_108(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, fleet = 0, n5 = 0, n6 = 0, n8 = 0, n9 = 0, n10 = 0, fleet2 = 0, n11 = 0, n12 = 0, i = 0, n13 = 0, n14 = 0,
            n15 = 0, n16 = 0, n17 = 0, fleet3 = 0;
    float n = 0, n2 = 0, n3 = 0, n4 = 0, n7 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        story_add_planet_id(m, planet, 0x439);
        story_new_fleet(game, game.keyed.get(5, 0x439), 9, 0x439, 0.03f, 1, (planet & 0xffff) * 0x10000);
        story_add_ships(game, 0x439, 8, 3);
        story_fleet_bit(game, 0x439, 0x53, 2, true);
        fleet = story_resolve_fleet(game, 0x439, 0);
        n = get<float>(game.fleet(fleet) + 0x30);
        n2 = get<float>(game.fleet(fleet) + 0x34);
        n3 = static_cast<double>(game.rng.draw(5, -0x14, 0x14)) + at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188);
        n4 = static_cast<double>(game.rng.draw(5, -0x14, 0x14)) + at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188);
        n5 = ftol(n - n3);
        n6 = ftol(n2 - n4);
        n7 = std::sqrt(static_cast<double>(n5 * n5) + static_cast<double>(n6 * n6));
        fleet_set_order(game, fleet, 1, 0, order_arg((n3 - n) * 300.0f / n7 + n), order_arg((n4 - n2) * 300.0f / n7 + n2));
        n8 = m.at<int32_t>(g_StoryNewFleet_Dist) + game.rng.draw(5, 0x23, 0x37);
        n9 = m.at<int32_t>(g_StoryNewFleet_Angle) + game.rng.draw(5, -0x19, 0x19);
        text = game.keyed.get(5, 0x43a);
        story_create_fleet(game, text, 0xa, 0x43a,
                           ftol(std::cos(static_cast<double>(n9) * 3.141592 / 180.0) * static_cast<double>(n8) +
                                at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188)),
                           ftol(std::sin(static_cast<double>(n9) * 3.141592 / 180.0) * static_cast<double>(n8) +
                                at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188)),
                           0.05f);
        story_add_ships(game, 0x43a, 3, 2);
        story_add_ships(game, 0x43a, 2, 8);
        story_fleet_to_fleet(game, 0x43a, 0x439);
        story_new_message(game, 0x439, 0);
        story_flag_put(m, 0x439, 1);
        story_flag_put(m, 0x43a, 1);
        story_fleet_bit(game, 0x439, 0x53, 1, true);
        story_fleet_bit(game, 0x439, 0x52, 0x80, true);
    }
    n10 = 0;
    if (story_fleet_arrived_at_fleet(game, 0x43a, 0x439) != 0) {
        story_flag_put(m, 0x439, 0);
        story_start_timer(game, 0x441, 0x23);
        fleet_set_order(game, story_resolve_fleet(game, 0x439, 0), 0, 0, 0, 0);
        fleet2 = story_resolve_fleet(game, 0x43a, 0);
        fleet_set_order(game, fleet2, 0, 0, 0, 0);
        n11 = 0;
        n12 = 0;
        for (i = 1; i <= m.at<int32_t>(g_FleetCount); i++) {
            if (get<uint8_t>(game.fleet(i) + 0x15) == player(m)) {
                n13 = ftol(get<float>(game.fleet(fleet2) + 0x30) - get<float>(game.fleet(i) + 0x30));
                n14 = ftol(get<float>(game.fleet(fleet2) + 0x34) - get<float>(game.fleet(i) + 0x34));
                n15 = n13 * n13 + n14 * n14;
                if (n12 == 0 || n11 > n15) {
                    n12 = i;
                    n11 = n15;
                }
            }
        }
        if (n11 < 0x32) {
            fleet_set_order(game, n12, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
        }
    } else if (story_space_battle_ended(m, 0x439) && story_space_battle_ended(m, 0x43a)) {
        if (story_resolve_fleet(game, 0x439, 0) != 0 && space_battle_ended_empire(m, player(m)) != 0) {
            story_new_message(game, 0x43a, 0);
            story_set_diplomatic_state(game, player(m), 9, 8);
            n16 = game.rng.draw(5, 0, 0xa) + story_get_fleet_level(m) * 4;
            player_money(game, static_cast<double>(n16 * 0x3e8));
            story_set_event_param(game, 1, n16);
            n10 = 1;
            story_win_mission(game, 0, true);
        } else {
            n10 = 1;
            story_fleet_leave(game, 0x43a);
            story_set_diplomatic_state(game, player(m), 9, -6);
            story_win_mission(game, 0, true);
        }
    } else if (story_space_battle_ended(m, 0x43a) && story_resolve_fleet(game, 0x43a, 0) == 0 &&
               space_battle_ended_empire(m, player(m)) != 0) {
        if (story_resolve_fleet(game, 0x439, 0) != 0) {
            story_set_diplomatic_state(game, player(m), 9, 0xc);
            story_new_message(game, 0x43b, 0);
            n17 = game.rng.draw(5, 0, 0xa) + story_get_fleet_level(m) * 5;
            player_money(game, static_cast<double>(n17 * 0x3e8));
            story_set_event_param(game, 1, n17);
        } else {
            story_set_diplomatic_state(game, player(m), 9, -2);
        }
        n10 = 1;
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_flag_get(game, 0x439) != 0 && story_fleet_idle(game, 0x43a) != 0) {
        story_fleet_to_fleet(game, 0x43a, 0x439);
    }
    if (n10 != 0) {
        fleet3 = story_resolve_fleet(game, 0x439, 0);
        if (fleet3 > 0) {
            story_fleet_bit(game, 0x439, 0x52, 0x80, false);
            story_fleet_bit(game, 0x439, 0x53, 2, false);
            put<int16_t>(game.fleet(fleet3) + 0x16, static_cast<int16_t>(trader_next_story_id(game)));
            put<uint8_t>(game.fleet(fleet3) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet3) + 0x53) & 0xf7)));
            put<uint8_t>(game.fleet(fleet3) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet3) + 0x53) & 0xfe)));
            put<int32_t>(game.fleet(fleet3) + 0x3c, 0);
            put<uint8_t>(game.fleet(fleet3) + 0x18, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet3) + 0x18) & 0xfe)));
            fleet_set_order(game, fleet3, 1, 1, order_arg(static_cast<double>(story_resolve_planet(game, -player(m), 0))), 0);
        }
    }
    if (timer_expired(m, 0x441)) {
        story_flag_put(m, 0x43a, 0);
        story_fleet_to_fleet(game, 0x43a, 0x439);
    }
    if (story_fleet_arrived_at_planet(game, 0x43a, 0)) {
        story_delete_fleet(game, 0x43a);
        story_set_diplomatic_state(game, player(m), 9, -2);
        story_win_mission(game, 0, true);
    }
}

// 116 (0x5ec735)
void script_116(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0;
    if (story_just_started(game, 0)) {
        empire = empire_pick_random_below_peace(game, 5);
        if (empire == 0 || at<uint8_t>(m, g_DiplomacyMatrix_RelationType, player(m) * 0x2d2 + empire * 0x26) == 2) {
            story_win_mission(game, 0, false);
        } else {
            story_set_var(m, 0x489, empire);
            story_new_message(game, 0x489, 0x8c);
            story_set_message_param(game, 1, race_name(game, player(m)));
            story_set_message_param(game, 2, race_name(game, empire));
        }
    }
    if (message_answered(m, 0x489, 2)) {
        diplomacy_set_peace(game, player(m), story_get_var(m, 0x489));
        story_set_diplomatic_state(game, player(m), 9, 3);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x489)) == 0) {
        story_remove_messages(game, 0x489);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x489, 3)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x425)) {
        story_set_diplomatic_state(game, player(m), 9, -2);
        story_win_mission(game, 0, true);
    }
}

// 127 (0x5edcfa)
void script_127(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, n = 0, n2 = 0, n3 = 0, value = 0, i2 = 0, planet = 0;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x4f7, story_pick_empire(game, 5, 0, 0));
        story_new_message(game, 0x4f7, 0xa1);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x4f7)));
    }
    if (message_viewed(m, 0x4f7)) {
        story_start_timer(game, 0x4f7, 0x3c);
        enable_spy_mission(game, 0x4f7);
        story_update_objective(game, 0x4f7, {}, 1);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x4f7) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
    }
    if (timer_expired(m, 0x4f7)) {
        remove_spy_mission(game, 0x4f7);
        for (i = 0; i < 0xc && at<int32_t>(m, g_SpyMission_StoryIds, i * 4) != 0x4f7; i++) {
        }
        if (i >= 0xc) {
            game_assert(0x4d2);
        }
        n = i + 0xe;
        n2 = 0;
        n3 = 0;
        for (i = 1; i <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i++) {
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i * 0x4c) == 3 &&
                static_cast<int16_t>(at<int16_t>(m, g_Spy_Mission, player(m) * 0x3dc + i * 0x4c)) == n) {
                n2++;
                at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i * 0x4c) = 1;
                n3 = i;
            }
        }
        if (n2 == 0) {
            story_win_mission(game, 0, true);
        } else if (n2 == 1) {
            if (at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + n3 * 0x4c) > 1) {
                value = story_get_var(m, 0x4f7);
                story_new_message(game, 0x4f8, 0);
                story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + n3 * 0x4c));
                at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + n3 * 0x4c) = 1;
                at<int32_t>(m, g_Spy_Experience_Matrix, player(m) * 0x3dc + n3 * 0x4c) =
                    at<int32_t>(m, g_Spy_Experience_Matrix, player(m) * 0x3dc + n3 * 0x4c) + game.rng.draw(5, 0x320, 0x4b0);
                if (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + value) == 0) {
                    diplomacy_on_empire_met(game, value, 1);
                    at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + value) = 1;
                }
                for (i2 = 0; i2 < 3; i2++) {
                    planet = story_resolve_planet(game, -value, 0);
                    if (planet != 0) {
                        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet * 0x188 + player(m) * 2) = 1;
                    }
                }
                for (i2 = 1; i2 <= 0xc0; i2++) {
                    if (at<uint8_t>(m, g_EmpireResearchStatus_Base, i2 * 0x114 + value) == 5) {
                        at<uint8_t>(m, g_Empire_ResearchKnowledge_Array, player(m) * 9 + value + i2 * 0x114) = 1;
                    }
                }
                story_win_mission(game, 0, true);
            } else {
                story_new_message(game, 0x4f9, 0);
                story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + n3 * 0x4c));
                at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + n3 * 0x4c) = 0;
                story_win_mission(game, 0, true);
            }
        } else {
            story_new_message(game, 0x4fa, 0);
            story_win_mission(game, 0, true);
        }
    }
}

// 128 (0x5ee2fb)
void script_128(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0, roll = 0, roll2 = 0, n2 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        story_add_planet_id(m, story_pick_free_planet_at_distance(game, 0x64, 0x96), 0x501);
        n = count_available_missions(game, -1, 0);
        if (n == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_set_var(m, 0x501, n);
            story_start_timer(game, 0x509, 2);
            story_set_var(m, 0x509, 0);
        }
    }
    if (timer_expired(m, 0x509)) {
        if (at<uint8_t>(m, g_EmpireResearchStatus_Base, story_get_var(m, 0x501) * 0x114 + player(m)) < 5) {
            if (story_get_var(m, 0x509) != 0) {
                story_new_message(game, 0x507, 0x28);
            } else {
                story_new_message(game, 0x501, 0x28);
            }
            planet = story_resolve_planet(game, 0x501, 0);
            story_set_message_param(game, 1, planet_name(game, planet));
            text = text_format(std::string("%.2f"), static_cast<double>(game.rng.draw(5, 0, 0x63)) / 100.0 +
                                                        (at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188) + 300.0f));
            story_set_message_param(game, 2, text);
            text = text_format(std::string("%.2f"), static_cast<double>(game.rng.draw(5, 0, 0x63)) / 100.0 +
                                                        (at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188) + 300.0f));
            story_set_message_param(game, 3, text);
            roll = game.rng.draw(5, 0, 0x258);
            text = text_format(std::string("%.2f"),
                               static_cast<double>(game.rng.draw(5, 0, 0x63)) / 100.0 + static_cast<double>(roll));
            story_set_message_param(game, 4, text);
            story_set_var(m, 0x502, 1);
            story_set_var(m, 0x503, 1);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x503) != 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x501, 0) * 0x188) != 0) {
        if (story_get_var(m, 0x502) != 0) {
            story_remove_messages(game, 0x501);
        }
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x501, 2)) {
        story_set_var(m, 0x502, 0);
        player_money(game, -10000.0);
        story_fail_objective(game, 0x501);
    }
    if ((message_answered(m, 0x501, 3)) || (message_expired(m, 0x501))) {
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x501, 4)) {
        story_start_timer(game, 0x509, 0x5a);
    }
    if (story_fleet_arrived_at_planet(game, 0, 0x501) && story_get_var(m, 0x503) != 0 &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m)) {
        story_new_message(game, 0x506, 0);
        story_start_timer(game, 0x501, 0x14);
        story_set_var(m, 0x503, 0);
    }
    if (timer_expired(m, 0x501)) {
        if (game.rng.draw(5, 1, 0x14) == 1) {
            story_new_message(game, 0x503, 0);
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x502, 0);
            story_play_video(game, game.keyed.get(6, 0x502));
            story_start_timer(game, 0x502, 0xf);
        }
    }
    if (timer_expired(m, 0x502)) {
        roll2 = game.rng.draw(5, 1, 0x64);
        if (research_prerequisites_done(game, story_get_var(m, 0x501), -1) == 0) {
            n2 = 0;
            n2 = count_available_missions(game, -1, 0);
            story_set_var(m, 0x501, n2);
        }
        if (roll2 <= 7 || story_get_var(m, 0x501) == 0) {
            story_new_message(game, 0x504, 0);
        } else {
            story_new_message(game, 0x505, 0);
            game.rng.draw(5, 0, 2);
            research_set_status(game, story_get_var(m, 0x501), 5, player(m));
            story_set_message_param(game, 1, item_name(game, story_get_var(m, 0x501)));
        }
        story_win_mission(game, 0, true);
    }
}

// 131 (0x5ef595)
void script_131(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, planet = 0, planet2 = 0, i = 0, n4 = 0, n5 = 0, i2 = 0, planet3 = 0, planet4 = 0, value = 0,
            i3 = 0, fleet = 0, n6 = 0, n7 = 0, i4 = 0, value2 = 0, i5 = 0, fleet2 = 0;
    if (story_just_started(game, 0)) {
        if (at<uint8_t>(m, 0x986af1, player(m)) != 5) {
            story_win_mission(game, 0, false);
        } else {
            n = 0;
            n2 = 0;
            n3 = 0x64;
        L5ef625:;
            planet = story_resolve_planet(game, -player(m), 0);
            planet2 = story_resolve_planet(game, -player(m), 0);
            for (i = 1;
                 i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4) &&
                 (get<uint8_t>(building(game, planet, i) + 0) > 0x10 || get<uint8_t>(building(game, planet, i) + 0) < 0xe ||
                  static_cast<int16_t>(get<int16_t>(building(game, planet, i) + 8)) != 0);
                 i++) {
            }
            if (i > at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4)) {
                planet = 0;
            }
            for (i = 1;
                 i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet2 * 4) &&
                 (get<uint8_t>(building(game, planet2, i) + 0) > 0x10 || get<uint8_t>(building(game, planet2, i) + 0) < 0xe ||
                  static_cast<int16_t>(get<int16_t>(building(game, planet2, i) + 8)) != 0);
                 i++) {
            }
            if (i > at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet2 * 4)) {
                planet2 = 0;
            }
            if (planet != 0 && planet2 != 0 && planet != planet2 &&
                (n == 0 || planet_distance_int(game, planet, planet2) > planet_distance_int(game, n, n2))) {
                n = planet;
                n2 = planet2;
            }
            n4 = n3;
            n3--;
            if (n4 != 0) {
                goto L5ef625;
            }
            n5 = empire_get_active_research(m, -1);
            if (n == 0 || n5 == 0) {
                story_win_mission(game, 0, false);
            } else {
                story_add_planet_id(m, n, 0x51f);
                story_add_planet_id(m, n2, 0x520);
                story_fail_objective(game, 0x51f);
                story_fail_objective(game, 0x520);
                story_set_var(m, 0x527, n5);
                for (i2 = 1; i2 < 3 && at<uint8_t>(m, g_ResearchTimeCost, n5 * 0x114 + i2) != 0; i2++) {
                }
                at<uint8_t>(m, g_ResearchTimeCost, n5 * 0x114 + i2) = 0xb8;
                research_set_status(game, n5, 2, player(m));
                story_new_message(game, 0x51f, 0);
                story_set_message_param(game, 1, planet_name(game, n));
                story_set_message_param(game, 2, planet_name(game, n2));
                story_set_message_param(game, 3, item_name(game, n5));
                story_start_timer(game, 0x51f, 5);
            }
        }
    }
    if (timer_expired(m, 0x51f)) {
        planet3 = story_resolve_planet(game, 0x51f, 0);
        story_new_fleet(game, game.keyed.get(5, 0x51f), 9, 0x51f, 0.01f, 2, planet3);
        story_fleet_go_to_planet(game, 0x51f, 0x520);
        story_fleet_bit(game, 0x51f, 0x53, 2, true);
        story_fleet_bit(game, 0x51f, 0x53, 1, true);
        planet3 = story_resolve_planet(game, 0x520, 0);
        story_new_fleet(game, game.keyed.get(5, 0x520), 0xa, 0x520, 0.06f, 1, (planet3 & 0xffff) * 0x10000);
        story_fleet_to_fleet(game, 0x520, 0x51f);
        story_new_message(game, 0x522, 0x14);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x520, 0)));
        planet4 = story_resolve_planet(game, 0x520, 0);
        story_update_objective(game, 0x51f, {planet_name(game, story_resolve_planet(game, 0x51f, 0)), planet_name(game, planet4)},
                               1);
    }
    if (story_fleet_arrived_at_planet(game, 0x51f, 0x520)) {
        story_new_message(game, 0x520, 0);
        story_play_video(game, game.keyed.get(6, 0x520));
        value = story_get_var(m, 0x527);
        for (i3 = 1; i3 <= 3; i3++) {
            if (at<uint8_t>(m, g_ResearchTimeCost, value * 0x114 + i3) == 0xb8) {
                at<uint8_t>(m, g_ResearchTimeCost, value * 0x114 + i3) = 0;
            }
        }
        if (at<int32_t>(m, g_EmpireActiveResearchID, player(m) * 4) == 0) {
            research_set_status(game, value, 4, player(m));
        } else {
            research_set_status(game, value, 3, player(m));
        }
        story_fleet_leave(game, 0x51f);
        story_fleet_bit(game, 0x51f, 0x53, 1, false);
        story_release_fleet(game, 0x51f);
        story_fleet_leave(game, 0x520);
        story_win_mission(game, 0, true);
    }
    if (story_battle_started_with(game, 0x51f) && story_battle_started_with(game, 0x520)) {
        fleet = story_resolve_fleet(game, 0x51f, 0);
        if (fleet == 0) {
            throw StoryCheckFailed("check");
        }
        n6 = ftol(get<float>(game.fleet(fleet) + 0x30));
        n7 = ftol(get<float>(game.fleet(fleet) + 0x34));
        for (i4 = 1; i4 <= m.at<int32_t>(g_FleetUnitCount); i4++) {
            if (get<uint8_t>(game.fleet(i4) + 0x15) == player(m) &&
                ftol(distance_2d(static_cast<double>(n6), static_cast<double>(n7), get<float>(game.fleet(i4) + 0x30),
                                 get<float>(game.fleet(i4) + 0x34))) < 0xa) {
                add_fleet_to_space_war(game, i4);
                m.at<int32_t>(g_StoryBattle_FleetAdded_Unused) = 1;
                m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
                m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
            }
        }
    }
    if (story_space_battle_ended(m, 0x51f) && story_resolve_fleet(game, 0x51f, 0) == 0) {
        story_new_message(game, 0x521, 0);
        story_fleet_leave(game, 0x520);
        value2 = story_get_var(m, 0x527);
        for (i5 = 1; i5 <= 3; i5++) {
            if (at<uint8_t>(m, g_ResearchTimeCost, value2 * 0x114 + i5) == 0xb8) {
                at<uint8_t>(m, g_ResearchTimeCost, value2 * 0x114 + i5) = 0;
            }
        }
        research_set_status(game, value2, 3, player(m));
        at<int32_t>(m, g_ResearchProgressArray, value2 * 0x114 + player(m) * 4) = 0;
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        fleet2 = story_resolve_fleet(game, 0x51f, 0);
        if (fleet2 != 0 && story_fleet_idle(game, -fleet2) != 0) {
            story_fleet_go_to_planet(game, 0x51f, 0x520);
        }
    }
}

// 132 (0x5f01a4)
void script_132(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, roll = 0, roll2 = 0, roll3 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        planet = story_reveal_nearest_hidden_planet(game);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, planet, 0x529);
        story_place_starting_buildings(game, 0x529);
        story_new_message(game, 0x529, 0x1e);
        story_set_message_param(game, 1, planet_name(game, planet));
        text = std::string();
        roll = game.rng.draw(5, 0, 0x258);
        roll2 = game.rng.draw(5, 0, 0x63);
        roll3 = game.rng.draw(5, 0, 0x63);
        text =
            text_format(std::string("%.2f, %.2f, %.2f"),
                        static_cast<double>(game.rng.draw(5, 0, 0x63)) / 100.0 +
                            (at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188) + 300.0f),
                        static_cast<double>(roll3) / 100.0 + (at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188) + 300.0f),
                        static_cast<double>(roll2) / 100.0 + static_cast<double>(roll));
        story_set_message_param(game, 2, text);
        story_set_var(m, 0x529, 1);
    }
    if (message_answered(m, 0x529, 2)) {
        player_money(game, -1000.0);
        story_fail_objective(game, 0x529);
        story_set_planet_radar_alert(game, 0x529, 1);
        story_set_var(m, 0x531, 0);
    }
    if ((message_answered(m, 0x529, 3)) || (message_expired(m, 0x529))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x529, 0) * 0x188) != 0) {
        if (story_get_var(m, 0x531) != 0) {
            story_remove_messages(game, 0x529);
        }
        story_win_mission(game, 0, true);
    }
    if ((trig(m, g_StoryTrig_PlanetInRadar) && m.at<int32_t>(g_StoryTrig_RadarPlanet) == story_resolve_planet(game, 0x529, 0)) ||
        (story_fleet_arrived_at_planet(game, 0, 0x529) &&
         get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m))) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x529, 0) * 0x188) != 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x52a, 0);
            story_win_mission(game, 0, true);
        }
    }
}

// 133 (0x5f0730)
void script_133(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, empire = 0, empire2 = 0, roll = 0, roll2 = 0, roll3 = 0, roll4 = 0, roll5 = 0, value = 0, value2 = 0,
            value3 = 0, n = 0, planet2 = 0, planet3 = 0;
    std::string text, text2, text3;
    if (story_just_started(game, 0)) {
        planet = story_reveal_nearest_hidden_planet(game);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, planet, 0x533);
        empire = story_pick_empire(game, 0, 0, 0);
        empire2 = story_pick_empire(game, empire, 0, 0);
        if (empire == 0 || empire2 == 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x533, empire);
        story_set_var(m, 0x534, empire2);
        story_new_message(game, 0x533, 0x1e);
        story_set_message_param(game, 1, planet_name(game, planet));
        text = std::string();
        roll = game.rng.draw(5, 0, 0x258);
        roll2 = game.rng.draw(5, 0, 0x63);
        roll3 = game.rng.draw(5, 0, 0x63);
        text =
            text_format(std::string("%.2f, %.2f, %.2f"),
                        static_cast<double>(game.rng.draw(5, 0, 0x63)) / 100.0 +
                            (at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188) + 300.0f),
                        static_cast<double>(roll3) / 100.0 + (at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188) + 300.0f),
                        static_cast<double>(roll2) / 100.0 + static_cast<double>(roll));
        story_set_message_param(game, 2, text);
        story_place_starting_buildings(game, 0x533);
        story_set_var(m, 0x53b, 1);
        story_set_var(m, 0x53a, 0);
    }
    goto L5f0af9;
    if (get_empire_money(game, player(m), 0) < 6000.0) {
        story_disable_answer(m, 3);
    }
L5f0af9:;
    if (message_answered(m, 0x533, 2)) {
        player_money(game, -3000.0);
        story_fail_objective(game, 0x533);
        story_set_planet_radar_alert(game, 0x533, 1);
        roll4 = game.rng.draw(5, 0x104, 0x13e);
        roll5 = game.rng.draw(5, 0xf0, 0x158);
        story_start_timer(game, 0x533, roll4);
        story_start_timer(game, 0x534, roll5);
        story_set_var(m, 0x53b, 0);
    }
    if (message_answered(m, 0x533, 3)) {
        player_money(game, -6000.0);
        story_fail_objective(game, 0x533);
        story_set_planet_radar_alert(game, 0x533, 1);
        story_start_timer(game, 0x53b, 0x14);
        story_set_var(m, 0x53b, 0);
    }
    if ((message_answered(m, 0x533, 4)) || (message_expired(m, 0x533))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x533)) {
        value = story_get_var(m, 0x533);
        story_add_planet_id(m, story_resolve_planet(game, -value, 0), 0x534);
        text2 = game.keyed.get(5, 0x534);
        story_new_fleet(game, text2, value, 0x534, 0.05f, -story_resolve_planet(game, 0x534, 0), 0);
        story_add_ships(game, 0x534, 4, 1);
        story_add_ships(game, 0x534, 3, 3);
        story_add_units(game, 0x534, 1, 3);
        story_fleet_go_to_planet(game, 0x534, 0x533);
    }
    if (timer_expired(m, 0x534)) {
        value2 = story_get_var(m, 0x534);
        story_add_planet_id(m, story_resolve_planet(game, -value2, 0), 0x535);
        text3 = game.keyed.get(5, 0x535);
        story_new_fleet(game, text3, value2, 0x535, 0.05f, -story_resolve_planet(game, 0x535, 0), 0);
        story_add_ships(game, 0x535, 4, 1);
        story_add_ships(game, 0x535, 3, 4);
        story_add_units(game, 0x535, 1, 4);
        story_fleet_go_to_planet(game, 0x535, 0x533);
    }
    if (story_fleet_arrived_at_planet(game, 0x534, 0) || story_fleet_arrived_at_planet(game, 0x535, 0)) {
        if (story_fleet_arrived_at_planet(game, 0x535, 0)) {
            value3 = story_get_var(m, 0x534);
        } else {
            value3 = story_get_var(m, 0x533);
        }
        n = -(story_fleet_arrived_at_planet(game, 0x535, 0) != 0 ? -1 : 0) + 0x534;
        planet2 = story_resolve_planet(game, 0x533, 0);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) == 0) {
            planet_colonize_if_not_owned(game, planet2, value3, 0);
            story_delete_fleet(game, n);
        } else {
            story_fleet_go_to_planet(game, n, n);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x533, 0) * 0x188) != 0) {
        if (story_resolve_fleet(game, 0x534, 1) != 0) {
            story_fleet_go_to_planet(game, 0x534, 0x534);
            story_release_fleet(game, 0x534);
        }
        if (story_resolve_fleet(game, 0x535, 1) != 0) {
            story_fleet_go_to_planet(game, 0x535, 0x535);
            story_release_fleet(game, 0x535);
        }
        if (story_get_var(m, 0x53b) == 1) {
            story_remove_messages(game, 0x533);
        }
        story_win_mission(game, 0, true);
    }
    if ((trig(m, g_StoryTrig_PlanetInRadar) && m.at<int32_t>(g_StoryTrig_RadarPlanet) == story_resolve_planet(game, 0x533, 0)) ||
        (story_fleet_arrived_at_planet(game, 0, 0x533) &&
         get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m))) {
        planet3 = story_resolve_planet(game, 0x533, 0);
        if (story_get_var(m, 0x53a) == 0) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, planet3 * 0x188) != 0) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, planet3 * 0x188) != player(m)) {
                    story_new_message(game, 0x535, 0);
                }
                planet_remove_info_tag(game, story_resolve_planet(game, 0x533, 0), -0x533, false);
            } else {
                story_new_message(game, 0x534, 0);
                planet_remove_info_tag(game, story_resolve_planet(game, 0x533, 0), -0x533, false);
            }
            story_set_var(m, 0x53a, 1);
        }
    }
    if (story_is_special_event(game, 0xa, player(m), 0, 0) &&
        m.at<int32_t>(g_StorySpecial_Data2) == story_resolve_planet(game, 0x533, 0)) {
        if (story_resolve_fleet(game, 0x534, 1) != 0) {
            story_fleet_go_to_planet(game, 0x534, 0x534);
            story_release_fleet(game, 0x534);
        }
        if (story_resolve_fleet(game, 0x535, 1) != 0) {
            story_fleet_go_to_planet(game, 0x535, 0x535);
            story_release_fleet(game, 0x535);
        }
        story_win_mission(game, 0, true);
    }
}

// 136 (0x5f1736)
void script_136(Game& game)
{
    auto& m = game.mem;
    float n = 0, n2 = 0;
    int32_t planet = 0, roll = 0, roll2 = 0;
    if (story_just_started(game, 0)) {
        story_add_planet_id(m, story_reveal_nearest_hidden_planet(game), 0x551);
        story_new_fleet(game, game.keyed.get(5, 0x552), 0xa, 0x552, 0.07f, 1, 0);
        story_add_planet_id(m, m.at<int32_t>(g_StoryNewFleet_Planet), 0x552);
        point_on_line(n, n2, at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188),
                      at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188),
                      static_cast<double>(m.at<int32_t>(g_StoryNewFleet_OffsetX)),
                      static_cast<double>(m.at<int32_t>(g_StoryNewFleet_OffsetY)), 25.0f);
        fleet_set_order(game, story_resolve_fleet(game, 0x552, 0), 1, 0, order_arg(n), order_arg(n2));
        story_fleet_bit(game, 0x552, 0x52, 0x40, true);
        story_start_timer(game, 0x554, 0x258);
    }
    if (timer_expired(m, 0x554)) {
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_FleetInRadar) && m.at<int32_t>(g_StoryTrig_RadarFleet) == story_resolve_fleet(game, 0x552, 0)) {
        story_timer_stop(game, 0x554);
        if (story_var_equals(game, 0x550, 1) != 0) {
            story_start_timer(game, 0x551, 0x1e);
        } else {
            story_new_message(game, 0x551, 0x78);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x551, 0)));
            story_set_var(m, 0x550, 1);
        }
    }
    if (message_answered(m, 0x551, 2)) {
        story_fail_objective(game, 0x551);
        planet = story_resolve_planet(game, 0x551, 0);
        roll = game.rng.draw(5, -0xa, 0xa);
        roll2 = game.rng.draw(5, -0xa, 0xa);
        fleet_set_order(
            game, story_resolve_fleet(game, 0x552, 0), 1, 0,
            order_arg(static_cast<float>(static_cast<double>(roll2) + at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188))),
            order_arg(static_cast<float>(static_cast<double>(roll) + at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188))));
    }
    if (message_answered(m, 0x551, 3)) {
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x551)) {
        story_set_diplomatic_state(game, player(m), 0xa, -1);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (story_fleet_arrived_at_planet(game, 0, 0x551) &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m)) {
        story_timer_stop(game, 0x551);
        story_start_timer(game, 0x552, 0xe);
        planet_remove_info_tag(game, story_resolve_planet(game, 0x551, 0), -0x551, false);
    }
    if (story_space_battle_ended(m, 0x552) && space_battle_ended_empire(m, player(m)) != 0) {
        if (story_var_at_least(game, 0x556, 1) != 0) {
            if (story_space_battle_won(game, 0x552)) {
                story_set_diplomatic_state(game, player(m), 0xa, -0xa);
                player_money(game, 5000.0);
                story_new_message(game, 0x556, 0);
            } else {
                story_set_diplomatic_state(game, player(m), 0xa, -5);
                story_new_message(game, 0x558, 0);
                story_fleet_leave(game, 0x552);
            }
            story_win_mission(game, 0, true);
        } else {
            if (!story_space_battle_won(game, 0x552)) {
                story_set_diplomatic_state(game, player(m), 0xa, -5);
                story_new_message(game, 0x559, 0);
            } else {
                story_set_diplomatic_state(game, player(m), 0xa, -5);
                story_new_message(game, 0x558, 0);
                story_fleet_leave(game, 0x552);
            }
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x551)) {
        story_new_message(game, 0x557, 0);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x552)) {
        if (game.rng.draw(5, 1, 0xa) == 1) {
            story_new_message(game, 0x553, 0);
            story_fleet_leave(game, 0x552);
            story_win_mission(game, 0, true);
        } else {
            research_set_status(game, count_available_missions(game, -1, 0), 5, player(m));
            story_new_message(game, (game.rng.draw(5, 0, 1) != 0 ? -1 : 0) + 0x553, 0);
        }
    }
    if ((message_answered(m, 0x552, 2)) || (message_answered(m, 0x552, 3))) {
        story_set_var(m, 0x556, 2);
        story_set_diplomatic_state(game, player(m), 0xa, -7);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x552, 4)) {
        story_set_diplomatic_state(game, player(m), 0xa, 9);
        story_fleet_leave(game, 0x552);
        story_flag_put(m, 0x551, 1);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x553, 2)) {
        story_set_diplomatic_state(game, player(m), 0xa, -7);
        player_money(game, 25000.0);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x553, 5)) {
        story_set_diplomatic_state(game, player(m), 0xa, -0xa);
        player_money(game, 30000.0);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x553, 6)) {
        story_set_diplomatic_state(game, player(m), 0xa, -0x11);
        player_money(game, 50000.0);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x553, 4)) {
        story_set_diplomatic_state(game, player(m), 0xa, 9);
        story_fleet_leave(game, 0x552);
        story_win_mission(game, 0, true);
    }
}

// 138 (0x5f279e)
void script_138(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, i = 0, n = 0, n2 = 0, i2 = 0, n3 = 0, i3 = 0, i4 = 0, n4 = 0, n5 = 0, roll = 0;
    std::string text;
    int32_t a35c[7] = {};
    if (story_just_started(game, 0)) {
        planet = story_reveal_nearest_hidden_planet(game);
        story_add_planet_id(m, planet, 0x565);
        story_new_message(game, 0x565, 0);
        story_set_message_param(game, 1, planet_name(game, planet));
        story_fail_objective(game, 0x565);
        story_set_var(m, 0x565, 1);
        for (i = 1; i <= 0x12; i++) {
            if (i != player(m)) {
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet * 0x188 + i * 2) = -1;
            }
        }
        story_set_var(m, 0x566, 0);
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x565, 0) * 0x188) != 0) {
        story_unhide_planet(game, 0x565);
        story_win_mission(game, 0, true);
    }
    if (story_fleet_arrived_at_planet(game, 0, 0x565) &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m) && story_get_var(m, 0x566) == 0 &&
        story_timer_days_left(game, 0x565) == 0) {
        n = 0;
        if (story_get_var(m, 0x565) != 0) {
            story_set_var(m, 0x565, 0);
            story_set_var(m, 0x568, 1);
            planet_remove_info_tag(game, story_resolve_planet(game, 0x565, 0), -0x565, false);
            text = game.keyed.get(5, 0x565);
            put_text(m, story_resolve_planet(game, 0x565, 0) * 0x188 + 0x96f520, text);
            n = 1;
        }
        n2 = 0;
        for (i2 = 0; i2 <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i2++) {
            if (at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + i2 * 0x4c) == 0xe &&
                at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i2 * 0x4c) > 0) {
                n2++;
            }
        }
        n2 = -n2 + 2;
        if (n2 < 0) {
            n2 = 0;
        }
        if (n2 == 2 || n != 0) {
            story_new_message(game, 0x566, 0);
            story_set_var(m, 0x566, 1);
        } else if (n2 == 1) {
            story_new_message(game, 0x567, 0);
            story_set_var(m, 0x566, 1);
        } else {
            story_new_message(game, 0x568, 0);
            story_start_timer(game, 0x565, 7);
        }
        story_set_var(m, 0x567, n2);
    }
    if ((message_answered(m, 0x566, 3)) || (message_answered(m, 0x567, 3))) {
        story_set_var(m, 0x566, 0);
    }
    if ((message_answered(m, 0x566, 2)) || (message_answered(m, 0x567, 2))) {
        story_set_var(m, 0x566, 0);
        n3 = 0;
        a35c[0] = 0x7161a8;
        a35c[1] = 0x7161b0;
        a35c[2] = 0x7161b8;
        a35c[3] = 0x7161c0;
        a35c[4] = 0x7161c8;
        a35c[5] = 0x7161d0;
        a35c[6] = 0x7161d8;
        for (i3 = 0; i3 <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i3++) {
            if (at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + i3 * 0x4c) == 0xe &&
                at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i3 * 0x4c) > 0) {
                n3++;
            }
        }
        if (n3 > 2) {
            n3 = 2;
        }
        n3 = -n3 + 2;
        if (story_get_var(m, 0x567) < n3) {
            n3 = story_get_var(m, 0x567);
        }
        if (story_get_var(m, 0x568) != 0) {
            story_set_var(m, 0x568, 0);
            n3 = 2;
        }
        for (i4 = 0; i4 < n3; i4++) {
            n4 = 0x1e;
        L5f300f:;
            n5 = 1;
            roll = game.rng.draw(5, 0, 6);
            for (i3 = 0; i3 <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i3++) {
                if (at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + i3 * 0x4c) == 0xe &&
                    at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i3 * 0x4c) > 0 &&
                    text_at(m, player(m) * 0x3dc + i3 * 0x4c + 0x993f30).compare(text_at(m, a35c[roll])) == 0) {
                    n5 = 0;
                }
            }
            n4--;
            if (n4 != 0 && n5 == 0) {
                goto L5f300f;
            }
            i3 = create_new_spy(game, player(m));
            if (i3 > 0) {
                put_record(&at<uint8_t>(m, g_Spy_Records, player(m) * 0x3dc + i3 * 0x4c), 0x4c,
                           {{0x10, 2, 1},
                            {0x12, 1, 14},
                            {0x14, 2, 4},
                            {0x16, 2, 100},
                            {0x1a, 2, 4},
                            {0x1c, 1, 3},
                            {0x24, 4, 1000},
                            {0x31, 1, 5},
                            {0x32, 1, 2},
                            {0x33, 1, 6},
                            {0x34, 1, 1},
                            {0x3c, 4, 9740},
                            {0x40, 1, 2}});
                put_text(m, player(m) * 0x3dc + i3 * 0x4c + 0x993f30, text_at(m, a35c[roll]));
                at<int16_t>(m, g_Spy_IsCandidate, player(m) * 0x3dc + i3 * 0x4c) = 1;
                at<int32_t>(m, g_Spy_Experience_Matrix, player(m) * 0x3dc + i3 * 0x4c) = game.rng.draw(
                    4, at<int32_t>(m, g_SpyRankExperienceMin, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + i3 * 0x4c) * 4),
                    at<int32_t>(m, g_SpyRankExperienceThresholds, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + i3 * 0x4c) * 4));
                m.at<int32_t>(g_Story_UpdateLock) = 1;
                espionage_add_log_message(game, 2, i3, 0, 0, 0, 0, player(m), 0, 0, 0, 0, 0, 0, 0);
                m.at<int32_t>(g_Story_UpdateLock) = 0;
            }
        }
    }
}

// 139 (0x5f32ab)
void script_139(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        n2 = 0x2710;
        n = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == 0 &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0 &&
                story_near_player(game, ftol(at<float>(m, g_PlanetXCoordinates_Array, i * 0x188)),
                                  ftol(at<float>(m, g_PlanetYCoordinates_Array, i * 0x188)), 3) == 0) {
                n3 = planet_distance_to_empire(m, i, -1);
                if (n3 < n2) {
                    n2 = n3;
                    n = i;
                }
            }
        }
        if (n == 0) {
            throw StoryCheckFailed("check");
        }
        n = story_resolve_planet(game, 0, 0);
        story_add_planet_id(m, n, 0x56f);
        story_place_starting_buildings(game, 0x56f);
        story_set_planet_radar_alert(game, 0x56f, 1);
        story_set_var(m, 0x56f, 0);
    }
    if (trig(m, g_StoryTrig_PlanetInRadar) && m.at<int32_t>(g_StoryTrig_RadarPlanet) == story_resolve_planet(game, 0x56f, 0)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x56f, 0) * 0x188) != 0) {
            story_win_mission(game, 0, true);
        } else if (story_var_equals(game, 0x573, 1) != 0) {
            story_timer_stop(game, 0x575);
            story_timer_stop(game, 0x573);
            story_set_var(m, 0x573, 0);
            if (game.rng.draw(5, 1, 0xa) < 4) {
                story_new_message(game, 0x576, 0);
                story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x56f, 0)));
                story_win_mission(game, 0, true);
            } else {
                story_new_message(game, 0x575, 0);
                story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x56f, 0)));
                story_set_planet_owner(game, story_resolve_planet(game, 0x56f, 0), player(m), -1);
                story_win_mission(game, 0, true);
            }
        } else {
            story_new_message(game, 0x56f, 0);
            story_set_planet_owner(game, story_resolve_planet(game, 0x56f, 0), player(m), -1);
            story_win_mission(game, 0, true);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x56f, 0)));
        }
    }
    if ((trig(m, g_StoryTrig_DailyTick) || story_is_special_event(game, 0xa, 0, 0, 0)) &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x56f, 0) * 0x188) != 0) {
        if (story_get_var(m, 0x56f) != 0) {
            story_remove_messages(game, 0x570);
        }
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x570, 2)) {
        story_set_var(m, 0x56f, 0);
        story_start_timer(game, 0x56f, 0x1a);
    }
    if ((message_answered(m, 0x570, 3)) || (message_answered(m, 0x570, 4)) || (message_expired(m, 0x570))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x56f)) {
        story_new_message(game, 0x572, 0);
        story_set_planet_owner(game, story_resolve_planet(game, 0x56f, 0), player(m), -1);
        story_win_mission(game, 0, true);
    }
}

// 142 (0x5f39de)
void script_142(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, n2 = 0, i2 = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        for (i = 1; i <= m.at<int32_t>(g_WormholeCount); i++) {
            if (at<uint8_t>(m, g_Wormhole_Seen1, i * 0x1c) != 0 || at<uint8_t>(m, g_Wormhole_Seen2, i * 0x1c) != 0) {
                n = 1;
            }
        }
        if (n != 0 || m.at<int32_t>(g_WormholeCount) == 0) {
            story_win_mission(game, 0, true);
        }
        story_set_var(m, 0x58d, 0);
    } else if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x58d) == 0) {
        n2 = 0;
        for (i2 = 1; i2 <= m.at<int32_t>(g_WormholeCount); i2++) {
            if (at<uint8_t>(m, g_Wormhole_Seen1, i2 * 0x1c) != 0 || at<uint8_t>(m, g_Wormhole_Seen2, i2 * 0x1c) != 0) {
                n2 = 1;
            }
        }
        if (n2 != 0) {
            n2 = 0;
            for (i2 = 1; i2 <= m.at<int32_t>(g_WormholeCount); i2++) {
                if (at<uint8_t>(m, g_Wormhole_Seen1, i2 * 0x1c) != 0 && at<uint8_t>(m, g_Wormhole_Seen2, i2 * 0x1c) != 0) {
                    n2 = 1;
                }
            }
            if (n2 != 0) {
                story_win_mission(game, 0, true);
            } else {
                story_set_var(m, 0x58d, 1);
                story_new_message(game, race_message(m, 0x58d), 0);
            }
        }
    }
    if (story_is_special_event(game, 0x14, player(m), 0, 0)) {
        if (m.at<int32_t>(g_StorySpecial_Data2) == 1) {
            story_new_message(game, 0x591, 0);
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, race_message(m, 0x58f), 0);
        }
    }
}

// 144 (0x5f3ca7)
void script_144(Game& game)
{
    auto& m = game.mem;
    OfferPick pick;
    int32_t n = 0, i = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x5a1, 0x1e);
        story_set_var(m, 0x5a1, 0);
    }
    if (timer_expired(m, 0x5a1)) {
        pick = OfferPick{5};
        n = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<int32_t>(m, g_Planet_Morale, i * 0x188) / 0xa < 0xc8 && pick.offer(game, 1) != 0) {
                n = i;
            }
        }
        if (n != 0) {
            story_new_message(game, 0x5a1, 0);
            story_set_message_param(game, 1, planet_name(game, n));
            story_start_timer(game, 0x5a2, 0x78);
            story_add_planet_id(m, n, 0x5a1);
        } else {
            story_start_timer(game, 0x5a1, 0x1e);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_timer_days_left(game, 0x5a2) != 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x5a1, 0) * 0x188) != player(m)) {
        story_timer_stop(game, 0x5a2);
    }
    if (timer_expired(m, 0x5a2) && at<int32_t>(m, g_Planet_Morale, story_resolve_planet(game, 0x5a1, 0) * 0x188) / 0xa > 0x12c) {
        story_new_message(game, 0x5a6, 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x5a1, 0)));
    }
    if (story_is_special_event(game, 0x15, 0, 0, 0) && story_get_var(m, 0x5a1) == 0) {
        story_new_message(game, 0x5a4, 0);
        story_set_message_param(game, 1, planet_name(game, m.at<int32_t>(g_StorySpecial_Data1)));
        story_set_var(m, 0x5a1, 1);
    }
    if (story_is_special_event(game, 0x16, 0, 0, 0) && story_get_var(m, 0x5a1) == 0) {
        story_new_message(game, 0x5a5, 0);
        story_set_message_param(game, 1, planet_name(game, m.at<int32_t>(g_StorySpecial_Data1)));
        story_set_message_param(game, 2,
                                race_name(game, at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_StorySpecial_Data1) * 0x188)));
        story_set_var(m, 0x5a1, 1);
    }
}

// 145 (0x5f40b6)
void script_145(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, planet = 0, planet2 = 0, value = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x5b3, empire);
        planet = story_resolve_planet(game, -empire, 0);
        story_add_planet_id(m, planet, 0x5ab);
        story_set_planet_owner(game, planet, 9, -1);
        story_start_timer(game, 0x5ab, 0x1e);
    }
    if (timer_expired(m, 0x5ab)) {
        story_new_message(game, 0x5ab, 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x5ab, 0)));
        story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x5b3)));
    }
    goto L5f42bd;
    if (get_empire_money(game, player(m), 0) < 10000.0) {
        story_disable_answer(m, 3);
    }
L5f42bd:;
    if (message_answered(m, 0x5ab, 2)) {
        player_money(game, -50000.0);
        story_set_var(m, 0x5ab, 7);
        story_start_timer(game, 0x5ac, 0xf);
    }
    if (message_answered(m, 0x5ab, 3)) {
        player_money(game, -10000.0);
        story_set_var(m, 0x5ab, 2);
        story_start_timer(game, 0x5ac, 0xf);
    }
    if (message_answered(m, 0x5ab, 4)) {
        story_set_var(m, 0x5ab, 0);
        story_start_timer(game, 0x5ac, 5);
    }
    if (message_expired(m, 0x5ab)) {
        story_start_timer(game, 0x5ad, 7);
    }
    if (timer_expired(m, 0x5ac)) {
        if (game.rng.draw(5, 1, 0xa) > story_get_var(m, 0x5ab)) {
            story_start_timer(game, 0x5ad, 0xf);
        } else {
            story_set_planet_owner(game, story_resolve_planet(game, 0x5ab, 0), player(m), -1);
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x5b3), -0xa);
            story_new_message(game, 0x5ac, 0);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x5ab, 0)));
            story_set_message_param(game, 2, race_name(game, player(m)));
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x5ad)) {
        text = game.keyed.get(5, 0x5ab);
        planet2 = story_resolve_planet(game, -story_get_var(m, 0x5b3), 0);
        story_new_fleet(game, text, story_get_var(m, 0x5b3), 0x5ab, 0.05f, 2, planet2);
        story_fleet_go_to_planet(game, 0x5ab, 0x5ab);
    }
    if (story_fleet_arrived_at_planet(game, 0x5ab, 0)) {
        value = story_get_var(m, 0x5b3);
        story_set_planet_owner(game, story_resolve_planet(game, 0x5ab, 0), value, -1);
        story_delete_fleet(game, 0x5ab);
    }
    if (story_space_battle_ended(m, 0x5ab)) {
        if (!story_space_battle_won(game, 0x5ab)) {
            story_set_planet_owner(game, story_resolve_planet(game, 0x5ab, 0), player(m), -1);
            story_new_message(game, 0x5ad, 0);
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x5b3), -0x12);
        }
        story_win_mission(game, 0, true);
    }
}

// 146 (0x5f487a)
void script_146(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, value = 0;
    OfferPick pick;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x5bd, 0);
        story_start_timer(game, 0x5bd, 0xa);
    }
    if (timer_expired(m, 0x5bd)) {
        n = 0;
        pick = OfferPick{5};
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m) &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) > 0 &&
                at<int32_t>(m, g_Planet_Morale, i * 0x188) < 0x15e && pick.offer(game, 1) != 0) {
                n = i;
            }
        }
        if (n != 0) {
            story_add_planet_id(m, n, 0x5b5);
            story_start_timer(game, 0x5b5, 2);
        } else {
            value = story_get_var(m, 0x5bd);
            if (value > 0xa) {
                story_win_mission(game, 0, true);
            } else {
                story_set_var(m, 0x5bd, value + 1);
                story_start_timer(game, 0x5bd, 0x168);
            }
        }
    }
    if (timer_expired(m, 0x5b5)) {
        story_new_message(game, 0x5b5, 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x5b5, 0)));
        story_start_timer(game, 0x5b6, 0x1e);
    }
}

// 147 (0x5f4b61)
void script_147(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, planet = 0, n = 0, planet2 = 0, planet3 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x5c7, empire);
        planet = story_resolve_planet(game, -empire, 0);
        story_add_planet_id(m, planet, 0x5bf);
        n = 0x64;
    L5f4c25:;
        planet2 = story_resolve_planet(game, -empire, 0);
        if (planet == planet2) {
            n--;
            if (n != 0) {
                goto L5f4c25;
            }
        }
        if (planet == planet2) {
            story_win_mission(game, 0, true);
        } else {
            story_add_planet_id(m, planet2, 0x5ca);
            story_new_message(game, (story_flag_get(game, 0x551) != 0 ? 0x5c7 : 0x5bf), 0);
            story_set_message_param(game, 1, race_name(game, empire));
            story_set_message_param(game, 2, race_name(game, empire));
            story_set_message_param(game, 3, planet_name(game, planet));
            story_set_message_param(game, 4, planet_name(game, planet2));
        }
    }
    if ((message_answered(m, 0x5bf, 2)) || (message_answered(m, 0x5c7, 2))) {
        story_start_timer(game, 0x5bf, 0x19);
        story_set_var(m, 0x5bf, 2);
        story_add_special_diplomacy(game, 0x5bf, story_get_var(m, 0x5c7));
    }
    if ((message_answered(m, 0x5bf, 3)) || (message_answered(m, 0x5c7, 3))) {
        story_set_var(m, 0x5bf, 1);
        story_start_timer(game, 0x5bf, 0x19);
        story_add_special_diplomacy(game, 0x5bf, story_get_var(m, 0x5c7));
    }
    if ((message_expired(m, 0x5bf)) || (message_expired(m, 0x5c7))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x5bf)) {
        if (story_get_var(m, 0x5bf) > 1) {
            text = game.keyed.get(5, 0x5bf);
            planet3 = story_resolve_planet(game, 0x5bf, 0);
            story_new_fleet(game, text, story_get_var(m, 0x5c7), 0x5bf, 0.05f, 2, planet3);
            story_fleet_go_to_planet(game, 0x5bf, 0x5c0);
        } else if (story_get_var(m, 0x5bf) == 1) {
            story_win_mission(game, 0, true);
        } else {
            story_set_diplomatic_state(game, player(m), 0xa, -6);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_DiplomacyAnswer) && m.at<int32_t>(g_StoryTrig_DiploAnswerID) == 0x5bf) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x5c7), 0xa);
        story_set_var(m, 0x5bf, 0);
    }
    if (story_space_battle_ended(m, 0x5bf) && space_battle_ended_empire(m, player(m)) != 0 &&
        !story_space_battle_won(game, 0x5c9)) {
        story_new_message(game, 0x5c0, 0);
        story_win_mission(game, 0, true);
    }
}

// 148 (0x5f520b)
void script_148(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, planet = 0, n = 0, planet2 = 0, planet3 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x5d1, empire);
        planet = story_resolve_planet(game, -empire, 0);
        story_add_planet_id(m, planet, 0x5c9);
        n = 0x64;
    L5f52d0:;
        planet2 = story_resolve_planet(game, -empire, 0);
        if (planet == planet2) {
            n--;
            if (n != 0) {
                goto L5f52d0;
            }
        }
        if (planet == planet2) {
            story_win_mission(game, 0, true);
        } else {
            story_add_planet_id(m, planet2, 0x5ca);
            story_new_message(game, 0x5c9, 0xf);
            story_add_planet_id(m, planet, 0x5c9);
            story_add_planet_id(m, planet2, 0x5ca);
            story_set_message_param(game, 1, race_name(game, empire));
            story_set_message_param(game, 2, planet_name(game, planet));
            story_set_message_param(game, 3, planet_name(game, planet2));
        }
    }
    if (message_answered(m, 0x5c9, 2)) {
        story_set_var(m, 0x5c9, 2);
        story_start_timer(game, 0x5c9, 0x14);
        story_add_special_diplomacy(game, 0x5c9, story_get_var(m, 0x5d1));
    }
    if (message_answered(m, 0x5c9, 3)) {
        story_set_var(m, 0x5c9, 1);
        story_start_timer(game, 0x5c9, 0x14);
        story_add_special_diplomacy(game, 0x5c9, story_get_var(m, 0x5d1));
    }
    if (message_expired(m, 0x5c9)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x5c9)) {
        if (story_get_var(m, 0x5c9) > 1) {
            text = game.keyed.get(5, 0x5c9);
            planet3 = story_resolve_planet(game, 0x5c9, 0);
            story_new_fleet(game, text, story_get_var(m, 0x5d1), 0x5c9, 0.05f, 2, planet3);
            story_fleet_go_to_planet(game, 0x5c9, 0x5ca);
        } else if (story_get_var(m, 0x5c9) == 1) {
            story_win_mission(game, 0, true);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_DiplomacyAnswer) && m.at<int32_t>(g_StoryTrig_DiploAnswerID) == 0x5c9) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x5d1), 0xa);
        story_set_var(m, 0x5c9, 0);
    }
    if (story_space_battle_ended(m, 0x5c9) && space_battle_ended_empire(m, player(m)) != 0) {
        if (story_space_battle_won(game, 0x5c9)) {
            story_new_message(game, 0x5cc, 0);
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x5d1), -0xf);
        } else {
            story_new_message(game, 0x5ca, 0);
            player_money(game, 100000.0);
            story_win_mission(game, 0, true);
        }
    }
}

// 149 (0x5f5834)
void script_149(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, i = 0, n = 0, n2 = 0, i2 = 0, n3 = 0, n4 = 0, n5 = 0, n6 = 0, n7 = 0, i3 = 0;
    std::string text;
    OfferPick pick;
    if (story_just_started(game, 0)) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) < 8) {
            story_win_mission(game, 0, true);
        } else {
            planet = story_resolve_planet(game, -player(m), 0);
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            text = std::string();
            for (i = 0; i < 4; i++) {
                n = 0;
                n2 = 0;
                for (i2 = 1; i2 <= m.at<int32_t>(g_MaxPlanets_Global); i2++) {
                    if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == player(m) &&
                        at<uint8_t>(m, g_Planet_SurfaceType, i2 * 0x188) != 7 && !planet_has_info_tag(game, i2, 0x5d3)) {
                        n3 = ftol(at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188) -
                                  at<float>(m, g_PlanetXCoordinates_Array, i2 * 0x188));
                        n4 = ftol(at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188) -
                                  at<float>(m, g_PlanetYCoordinates_Array, i2 * 0x188));
                        n5 = n3 * n3 + n4 * n4;
                        if (n == 0 || n5 < n2) {
                            n2 = n5;
                            n = i2;
                        }
                    }
                }
                if (n != 0) {
                    planet_add_info_tag(game, n, 0x5d3, true);
                    if (!text.empty()) {
                        text += std::string(", ");
                    }
                    text += planet_name(game, n);
                }
            }
            if (text.empty()) {
                throw StoryCheckFailed("check");
            }
            story_new_message(game, 0x5d3, 0);
            story_set_message_param(game, 1, text);
            story_start_timer(game, 0x5d3, 0x96);
        }
    }
    if (timer_expired(m, 0x5d3)) {
        n6 = 0;
        n7 = 0;
        pick = OfferPick{5};
        for (i3 = 1; i3 <= m.at<int32_t>(g_MaxPlanets_Global); i3++) {
            if (planet_has_info_tag(game, i3, 0x5d3)) {
                if (pick.offer(game, 1) != 0) {
                    n7 = i3;
                }
                n6++;
            }
        }
        if (n7 != 0) {
            planet_remove_info_tag(game, n7, 0x5d3, false);
        }
        if (n6 <= 1) {
            story_new_message(game, 0x5d4, 0);
            story_win_mission(game, 0, true);
        } else {
            story_start_timer(game, 0x5d3, 0x14);
        }
    }
}

// 151 (0x5f5e4d)
void script_151(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, fleet = 0, planet2 = 0, planet3 = 0, planet4 = 0, n = 0, fleet2 = 0, value = 0, n2 = 0, n3 = 0, n4 = 0,
            n5 = 0, n6 = 0, n7 = 0, i = 0, n8 = 0, planet5 = 0, i2 = 0, value2 = 0, n9 = 0, n10 = 0, i3 = 0, n11 = 0, n12 = 0;
    OfferPick pick;
    int32_t a4c8[4] = {};
    int32_t a4b0[4] = {};
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        story_add_planet_id(m, planet, 0x5e7);
        fleet = story_new_fleet(game, game.keyed.get(5, 0x5e7), 0, 0x5e7, 0.07f, 3, 0);
        m.at<int32_t>(g_AutoFleetObjectiveID) = 0;
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) | 0x40)));
        fleet_set_order(game, fleet, 2, 1, order_arg(static_cast<double>(planet)), 0);
        story_set_var(m, 0x5e7, 0xc8);
        story_set_var(m, 0x5e8, 1);
        story_set_var(m, 0x5e9, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x5e8) != 0 &&
        fleet_distance_to_empire(game, story_resolve_fleet(game, 0x5e7, 0), -1) < 0x96) {
        if (race(m) != 1) {
            story_play_video(game, game.keyed.get(6, 0x5e7));
        }
        story_fleet_bit(game, 0x5e7, 0x53, 1, true);
        story_set_var(m, 0x5e8, 0);
        story_new_message(game, race_message(m, 0x5e7), 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x5e7, 0)));
        story_update_objective(game, 0x5e7, {}, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_fleet_idle(game, 0x5e7) != 0) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x5e7, 0) * 0x188) == 0) {
            planet2 = story_resolve_planet(game, 0x5e7, 0);
            fleet_set_order(game, story_resolve_fleet(game, 0x5e7, 0), 1, 1, order_arg(static_cast<double>(planet2)), 0);
        } else {
            planet3 = story_resolve_planet(game, 0x5e7, 0);
            fleet_set_order(game, story_resolve_fleet(game, 0x5e7, 0), 2, 1, order_arg(static_cast<double>(planet3)), 0);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x5e7, 0x5e7)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x5e7, 0) * 0x188) == 0) {
            story_delete_fleet(game, 0x5e7);
            story_win_mission(game, 0, true);
        } else {
            planet4 = story_resolve_planet(game, 0x5e7, 0);
            fleet_set_order(game, story_resolve_fleet(game, 0x5e7, 0), 2, 1, order_arg(static_cast<double>(planet4)), 0);
        }
    }
    n = 0;
    if (story_is_special_event(game, 0x12, 0, 1, 0)) {
        n = find_nearest_fleet_to_planet(game, story_resolve_planet(game, 0x5e7, 0), 15.0f, true, true, false, false, false);
    }
    if (story_is_special_event(game, 0x12, 0, 2, 0)) {
        n = m.at<int32_t>(g_StorySpecial_Data3);
    }
    if (n != 0) {
        fleet2 = story_resolve_fleet(game, 0x5e7, 0);
        value = story_get_var(m, 0x5e7);
        if (get<int32_t>(game.fleet(n) + 0x60) < value) {
            value = value - get<int32_t>(game.fleet(n) + 0x60);
            fleet_delete(game, n);
            story_set_var(m, 0x5e7, value);
            story_new_message(game, race_message(m, 0x5e9), 0);
            story_set_event_param(game, 1, -value + 0xc8);
            story_set_event_param(game, 2, (-value * 0x64 + 0x4e20) / 0xc8);
        } else {
            n2 = get<uint8_t>(game.fleet(n) + 0x15);
            n3 = get<int32_t>(game.fleet(n) + 0x60);
            n4 = 0;
            n5 = 0;
            while (value > 0) {
                pick = OfferPick{5};
                n6 = 0;
                n7 = 0;
                for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
                    if (get<int16_t>(game.fleet_unit(i) + 2) != 0x7fff && get<int16_t>(game.fleet_unit(i) + 0) == n &&
                        pick.offer(game, get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(i) + 2)) + 0x2c) != 0 ||
                                             n6 == 0) != 0) {
                        n6 = i;
                    }
                }
                for (i = 1; i <= m.at<int32_t>(g_TankStackCount); i++) {
                    if (at<int16_t>(m, g_TankStacks_Design, i * 8) != 0x7fff &&
                        get<int16_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, i * 8)) + 0x16) != 2 &&
                        at<int16_t>(m, g_TankStacks_Owner, i * 8) == n &&
                        (pick.offer(
                             game, get<int32_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, i * 8)) + 0x2c)) != 0 ||
                         n6 == 0)) {
                        n7 = 1;
                        n6 = i;
                    }
                }
                if (n6 == 0) {
                    break;
                }
                if (n7 != 0) {
                    value = value - get<int32_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, n6 * 8)) + 0x2c);
                    n3 = n3 - get<int32_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, n6 * 8)) + 0x2c);
                    tanks_delete(game, n, at<int16_t>(m, g_TankStacks_Design, n6 * 8), 1);
                    n5++;
                } else {
                    value = value - get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(n6) + 2)) + 0x2c);
                    if (value >= -get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(n6) + 2)) + 0x2c) / 2) {
                        n3 = n3 - get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(n6) + 2)) + 0x2c);
                        fleet_remove_unit(game, n6);
                        n4++;
                    }
                }
            }
            story_set_var(m, 0x5e7, value);
            if (value <= 0) {
                if (race(m) == 1) {
                    story_play_video(game, game.keyed.get(6, 0x5ea));
                }
                fleet_delete(game, fleet2);
                if (n4 + n5 == 0) {
                    story_new_message(game, 0x5e8, 0);
                } else {
                    story_new_message(game, race_message(m, 0x5ea), 0);
                    story_set_event_param(game, 1, n4);
                    story_set_event_param(game, 2, n5);
                }
                story_win_mission(game, 0, true);
            } else {
                story_new_message(game, race_message(m, 0x5e9), 0);
            }
        }
    }
    if (story_is_special_event(game, 0x12, 0, 1, 0) && story_resolve_fleet(game, 0x5e7, 1) != 0) {
        a4c8[0] = 0;
        a4c8[1] = 0;
        a4c8[2] = 0;
        a4c8[3] = 0;
        a4b0[0] = 2;
        a4b0[1] = 3;
        a4b0[2] = 4;
        a4b0[3] = 5;
        n8 = 0;
        planet5 = story_resolve_planet(game, 0x5e7, 0);
        for (i2 = 0; i2 < 4; i2++) {
            a4c8[i2] = count_units_of_type_on_planet(game, planet5, i2 + 0x1c, true);
            n8 = n8 + a4c8[i2] * a4b0[i2];
        }
        value2 = story_get_var(m, 0x5e7);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet5 * 0x188) == player(m)) {
            if (n8 == 0) {
                if (race(m) != 1) {
                    story_play_video(game, game.keyed.get(6, 0x5ef));
                }
                if (value2 == 0xc8) {
                    story_new_message(game, race_message(m, 0x5ef), 0);
                } else {
                    story_new_message(game, 0x5ed, 0);
                }
            } else if (n8 < value2) {
                if (race(m) != 1) {
                    story_play_video(game, game.keyed.get(6, 0x5ee));
                }
                story_new_message(game, 0x5ec, 0);
            } else {
                if (race(m) != 1) {
                    story_play_video(game, game.keyed.get(6, 0x5ee));
                }
                story_new_message(game, race_message(m, 0x5eb), 0);
            }
        }
        if (n8 < value2) {
            value2 = (value2 * 0x64 - n8 * 0x64) / 0xc8 / 2;
            n9 = 0;
            n10 = 0;
            for (i3 = 1; i3 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet5 * 4); i3++) {
                if (static_cast<int16_t>(get<int16_t>(building(game, planet5, i3) + 8)) == 0 &&
                    get<uint8_t>(building(game, planet5, i3) + 0) > 0) {
                    if (get<uint8_t>(building(game, planet5, i3) + 0) != 1 && game.rng.draw(5, 1, 0x64) <= value2) {
                        remove_building_from_planet(game, planet5, i3);
                        n9++;
                    } else if (game.rng.draw(5, 1, 0x64) <= value2) {
                        if (get<int32_t>(building(game, planet5, i3) + 4) >
                            at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i3) + 0) * 0x24) *
                                game.rng.draw(5, 5, 0x5f) / 0x64) {
                            n11 = get<int32_t>(building(game, planet5, i3) + 4);
                        } else {
                            n11 = at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i3) + 0) * 0x24) *
                                  game.rng.draw(5, 5, 0x5f) / 0x64;
                        }
                        put<int32_t>(building(game, planet5, i3) + 4, n11);
                        n10++;
                    }
                }
            }
            n12 = value2 * at<int32_t>(m, g_Planet_Population, planet5 * 0x188) / 0x64;
            at<int32_t>(m, g_Planet_Population, planet5 * 0x188) = at<int32_t>(m, g_Planet_Population, planet5 * 0x188) - n12;
            story_set_event_param(game, 1, n9);
            story_set_event_param(game, 2, n10);
            story_set_event_param(game, 3, n12);
        }
        fleet_delete(game, m.at<int32_t>(g_StorySpecial_Data1));
        story_win_mission(game, 0, true);
    }
}

// 161 (0x5f7933)
void script_161(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0, i = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x64b, 0xa);
    }
    if (timer_expired(m, 0x64b)) {
        n = 0;
        if (at<uint8_t>(m, 0x98bdf5, player(m)) == 5) {
            planet = story_resolve_planet(game, -player(m), 0);
            if (story_find_building(game, planet, 0x36) != 0) {
                n = 1;
            }
        }
        if (n != 0) {
            story_add_planet_id(m, planet, 0x64b);
            story_new_message(game, race_message(m, 0x64b), 0);
            story_set_message_param(game, 1, planet_name(game, planet));
            for (i = 1; i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4); i++) {
                if (get<uint8_t>(building(game, planet, i) + 0) == 0x36) {
                    put<uint8_t>(
                        building(game, planet, i) + 0x18,
                        static_cast<uint8_t>(ftol(static_cast<double>(get<uint8_t>(building(game, planet, i) + 0x18)) * 1.33)));
                }
            }
            planet_add_info_tag(game, planet, 0x64b, true);
            story_win_mission(game, 0, true);
        } else {
            story_start_timer(game, 0x64b, 0x3c);
        }
    }
}

// 163 (0x5f7b93)
void script_163(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, i2 = 0, n3 = 0, n4 = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        n2 = 0;
        for (i = 0; i < 0xc; i++) {
            for (i2 = 1; i2 <= 0x10 && at<uint8_t>(m, g_EmpireResearchStatus_Base, i * 0x1140 + i2 * 0x114 + player(m)) != 4;
                 i2++) {
            }
            if (i2 <= 0x10) {
                n3 = n;
                n++;
                if (game.rng.draw(5, 0, n3) == 0) {
                    n2 = i * 0x10 + i2;
                }
            }
        }
        n4 = n2;
        if (n4 != 0) {
            research_set_status(game, n4, 5, player(m));
            story_new_message(game, race_message(m, 0x65f), 0);
            story_set_message_param(game, 1, item_name(game, n4));
            story_win_mission(game, 0, true);
        } else {
            story_win_mission(game, 0, false);
        }
    }
}

// 164 (0x5f7d71)
void script_164(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        if (!planet_has_info_tag(game, planet, 0x60f)) {
            story_add_planet_id(m, planet, 0x669);
            at<int32_t>(m, g_Planet_BaseProductionPercent, planet * 0x188) =
                at<int32_t>(m, g_Planet_BaseProductionPercent, planet * 0x188) + (race(m) - 3 != 0 ? 0x14 : 0x10);
            story_new_message(game, race_message(m, 0x669), 0);
            story_set_message_param(game, 1, planet_name(game, planet));
        }
        story_win_mission(game, 0, true);
    }
}

// 165 (0x5f7ebe)
void script_165(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, i = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x673, 0x3c);
        planet = story_resolve_planet(game, -player(m), 0);
        planet_adjust_morale_penalty(game, planet, 0x14);
        story_add_planet_id(m, planet, 0x673);
        for (i = 1; i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4); i++) {
            if (get<uint8_t>(building(game, planet, i) + 0) >= 0x13 && get<uint8_t>(building(game, planet, i) + 0) <= 0x16) {
                put<uint8_t>(building(game, planet, i) + 0x19,
                             static_cast<uint8_t>((get<uint8_t>(building(game, planet, i) + 0x19) & 0xfe)));
            }
        }
        story_fail_objective(game, 0x673);
        player_money(game, 100000.0);
        story_new_message(game, 0x673, 0);
        story_play_video(game, game.keyed.get(6, 0x673));
        story_set_message_param(game, 1, planet_name(game, planet));
    }
    if (timer_expired(m, 0x673)) {
        story_win_mission(game, 0, true);
    }
}

// 166 (0x5f8155)
void script_166(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0, n2 = 0, i = 0;
    if (story_just_started(game, 0)) {
        n = 0x14;
    L5f81ad:;
        planet = story_resolve_planet(game, -player(m), 0);
        n2 = 0;
        for (i = 1; i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet * 4); i++) {
            if (get<uint8_t>(building(game, planet, i) + 0) == 0xd &&
                static_cast<int16_t>(get<int16_t>(building(game, planet, i) + 8)) == 0) {
                n2 = 1;
            }
        }
        if (n2 == 0) {
            n--;
            if (n != 0) {
                goto L5f81ad;
            }
        }
        if (n2 == 0) {
            story_win_mission(game, 0, false);
        } else {
            story_play_video(game, game.keyed.get(6, 0x67d));
            story_new_message(game, 0x67d, 0);
            story_add_planet_id(m, planet, 0x67d);
            story_set_message_param(game, 2, planet_name(game, planet));
            story_set_message_param(game, 1, race_name(game, player(m)));
            empire_morale_penalty(m, 5);
            planet_adjust_morale_penalty(game, planet, 0xa);
            story_win_mission(game, 0, true);
        }
    }
}

// 169 (0x5f838e)
void script_169(Game& game)
{
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x69b, 0);
        story_win_mission(game, 0, true);
    }
}

// 171 (0x5f8d39)
void script_171(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x6af, 0x32);
        story_set_event_param(game, 1, 7);
    }
    if ((message_answered(m, 0x6af, 2)) || (message_answered(m, 0x6b0, 2))) {
        player_money(game, static_cast<double>(-0x1b58));
        story_start_timer(game, 0x6af, 0xf);
    }
    if (message_answered(m, 0x6af, 3)) {
        story_start_timer(game, 0x6b0, game.rng.draw(5, 0x1e, 0x5a));
    }
    if (message_answered(m, 0x6af, 4)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x6af)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6b0)) {
        story_new_message(game, 0x6b0, 0x32);
        story_set_event_param(game, 1, 7);
    }
    if ((message_answered(m, 0x6b0, 3)) || (message_expired(m, 0x6b0))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6af)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x6b1 : 0x1269), 0);
        story_win_mission(game, 0, true);
    }
}

// 172 (0x5f9154)
void script_172(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x6b9, 0x32);
        story_set_event_param(game, 1, 9);
    }
    if (message_answered(m, 0x6b9, 2)) {
        player_money(game, static_cast<double>(-0x2328));
        story_start_timer(game, 0x6b9, 0xf);
    }
    if (message_answered(m, 0x6b9, 3)) {
        story_start_timer(game, 0x6ba, game.rng.draw(5, 0x1e, 0x5a));
    }
    if ((message_expired(m, 0x6b9)) || (message_answered(m, 0x6b9, 4))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6ba)) {
        story_new_message(game, 0x6ba, 0x32);
        story_set_event_param(game, 1, 9);
    }
    if ((message_answered(m, 0x6ba, 3)) || (message_answered(m, 0x6ba, 6)) || (message_expired(m, 0x6ba))) {
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x6ba, 5)) {
        n = ftol(get_empire_money(game, player(m), 0));
        if (n > 0x2328) {
            n = n * 0x3e8;
        }
        player_money(game, static_cast<double>(-9));
        story_start_timer(game, 0x6b9, 0xf);
    }
    if (timer_expired(m, 0x6b9)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x6bb : 0x1273), 0);
        story_win_mission(game, 0, true);
    }
}

// 173 (0x5f966f)
void script_173(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x6c3, 0x32);
        story_set_event_param(game, 1, 3);
    }
    if ((message_answered(m, 0x6c3, 4)) || (message_answered(m, 0x6c4, 2))) {
        player_money(game, static_cast<double>(-0xbb8));
        story_start_timer(game, 0x6c3, 0xf);
    }
    if (message_answered(m, 0x6c3, 5)) {
        story_start_timer(game, 0x6c4, game.rng.draw(5, 0x1e, 0x5a));
    }
    if ((message_expired(m, 0x6c3)) || (message_expired(m, 0x6c4)) || (message_answered(m, 0x6c4, 3)) ||
        (message_answered(m, 0x6c3, 6))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6c4)) {
        story_new_message(game, 0x6c4, 0x32);
        story_set_event_param(game, 1, 3);
    }
    if (timer_expired(m, 0x6c3)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x6c5 : 0x127d), 0);
        story_win_mission(game, 0, true);
    }
}

// 174 (0x5f9a7c)
void script_174(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_add_planet_id(m, story_resolve_planet(game, -player(m), 0), 0x6cd);
        story_new_message(game, 0x6cd, 0);
        planet_adjust_morale_penalty(game, 0x6cd, -4);
        enable_spy_mission(game, 0x6cd);
        story_start_timer(game, 0x6cd, 0x1e);
        story_start_timer(game, 0x6ce, 0x3c);
        story_start_timer(game, 0x6cf, 0x5a);
        story_start_timer(game, 0x6d0, 0x96);
    }
    if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x6cd, 0) * 0x188) != player(m)) {
        story_new_message(game, 0x6ce, 0);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x6cd) {
        if (is_spy_mission_enabled(game, 0x6cd) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 4, 0x32, 0x14, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x6cd);
            story_new_message(game, 0x6d0, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x6d0)) {
        story_set_planet_owner(game, story_resolve_planet(game, 0x6cd, 0), 0, -1);
        story_new_message(game, 0x6d1, 0);
        story_start_timer(game, 0x6d1, 0x5a);
    }
    if (timer_expired(m, 0x6d1)) {
        story_new_message(game, 0x6d2, 0);
        story_win_mission(game, 0, true);
    }
    if (story_ground_battle_ended_at(game, 0, 0x6cd) &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_GroundFleet)) + 0x15) == player(m) &&
        trig(m, g_StoryTrig_GroundAttackerWon)) {
        story_new_message(game, 0x6d3, 0);
        story_win_mission(game, 0, true);
    }
}

// 177 (0x5fa8ec)
void script_177(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0, fleet2 = 0, fleet3 = 0, n2 = 0, n3 = 0;
    n = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x6f3, 1);
        story_set_var(m, 0x6ea, 0);
        story_set_var(m, 0x6eb, 0);
        story_set_var(m, 0x6f2, 0);
        story_add_end_action(game, 0xa, 0x6ec, 0xb1);
        story_add_end_action(game, 0xa, 0x6ee, 0xb1);
        story_add_end_action(game, 0xa, 0x6f1, 0xb1);
    }
    if (timer_expired(m, 0x6f3)) {
        if (at<uint8_t>(m, 0x983509, player(m)) == 5 && story_player_firepower(game) / 3 > 0x140) {
            story_new_message(game, 0x6eb, 0x78);
        } else {
            story_start_timer(game, 0x6f3, 0x1f4);
        }
    }
    if (message_answered(m, 0x6eb, 2)) {
        player_money(game, -8500.0);
        fleet = story_new_fleet(game, game.keyed.get(5, 0x6eb), player(m), 0x6eb, 0.0f, 1, 0);
        story_set_var(m, 0x6eb, 1);
        fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x6eb);
        story_start_timer(game, 0x6eb, 0x168);
    }
    if ((message_answered(m, 0x6eb, 3)) || (message_expired(m, 0x6eb))) {
        story_win_mission(game, 0, true);
    }
    if (story_space_battle_ended(m, 0) && story_get_var(m, 0x6eb) != 0) {
        fleet2 = story_find_design_in_fleets(game, player(m), 0x6eb);
        if (fleet2 != 0) {
            if (space_battle_ended_fleet(m, fleet2)) {
                story_increment_var(game, 0x6ea);
                if (story_get_var(m, 0x6ea) == 2) {
                    story_new_message(game, 0x6ee, 0x64);
                    if (story_timer_days_left(game, 0x6eb) > 0 && story_timer_days_left(game, 0x6eb) < 0x78) {
                        story_start_timer(game, 0x6eb, 0x78);
                    }
                }
            }
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (message_answered(m, 0x6ee, 4)) {
        story_set_var(m, 0x6f2, 1);
    }
    if (message_answered(m, 0x6ee, 3)) {
        n = 1;
        story_start_timer(game, 0x6ec, 0xa);
    }
    if (message_expired(m, 0x6ee)) {
        n = 1;
        story_start_timer(game, 0x6ec, 0xa);
        story_new_message(game, 0x6ef, 0);
    }
    if (timer_expired(m, 0x6ec)) {
        story_new_message(game, 0x6f0, 0);
        if (game.rng.draw(5, 1, 0x64) < 0x46) {
            story_pick_empire(game, 0, 0, 0);
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x6eb)) {
        if (story_find_design_in_fleets(game, player(m), 0x6eb) != 0) {
            if (story_get_var(m, 0x6ea) >= 2) {
                if (story_get_var(m, 0x6f2) == 0) {
                    story_new_message(game, 0x6f1, 0);
                } else {
                    player_money(game, -10000.0);
                }
            } else {
                story_new_message(game, 0x6ec, 0x3c);
            }
            story_start_timer(game, 0x6eb, 0x168);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (message_answered(m, 0x6ec, 2)) {
        player_money(game, -8500.0);
    }
    if ((message_answered(m, 0x6f1, 2)) || (message_answered(m, 0x6f1, 4))) {
        if (message_answered(m, 0x6f1, 4)) {
            story_set_var(m, 0x6f2, 1);
        }
        player_money(game, -10000.0);
    }
    if ((message_answered(m, 0x6ec, 3)) || (message_answered(m, 0x6f1, 3))) {
        n = 1;
        story_timer_stop(game, 0x6eb);
        story_start_timer(game, 0x6ec, 0xf);
    }
    if ((message_expired(m, 0x6ec)) || (message_expired(m, 0x6f1))) {
        n = 1;
        story_timer_stop(game, 0x6eb);
        story_start_timer(game, 0x6ec, 0xf);
        story_new_message(game, 0x6ef, 0);
    }
    if (story_battle_started_with(game, 0) && story_get_var(m, 0x6eb) != 0) {
        fleet3 = story_find_design_in_fleets(game, player(m), 0x6eb);
        if (fleet3 == 0 && story_battle_started_fleet(m, fleet3)) {
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 0xa;
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) &&
        get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x15),
                                 m.at<int32_t>(g_StorySpecial_Data2)) +
                     0x80) /
                0xa ==
            0xb1) {
        n = 1;
        story_win_mission(game, 0, true);
    }
    if (n != 0) {
        n2 = 0;
        n2 = story_take_story_units(game, 0xb1, 0xa);
        if (n2 == 0) {
            throw StoryCheckFailed("check");
        }
        fleet_name(game, n2, game.keyed.get(5, 0x6eb));
        n3 = m.at<int32_t>(g_StoryActiveScriptID);
        if (n3 != 0 && fleet_text(game, n3).compare(game.keyed.get(5, 0x6eb)) == 0) {
            put<uint8_t>(game.fleet(n3) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n3) + 0x53) & 0xf7)));
            fleet_name(game, n3, default_fleet_name(game));
        }
        story_fleet_leave(game, -n2);
    }
}

// 178 (0x5fb722)
void script_178(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, fleet = 0, fleet2 = 0, fleet3 = 0, fleet4 = 0, fleet5 = 0, n2 = 0, i = 0, n3 = 0, i2 = 0, i3 = 0, n4 = 0,
            n5 = 0, n6 = 0, i4 = 0, design = 0, i5 = 0;
    n = 0;
    if (story_just_started(game, 0) || (timer_expired(m, 0x6fd))) {
        story_set_var(m, 0x6fc, 0);
        if (at<uint8_t>(m, 0x98361d, player(m)) == 5 && at<uint8_t>(m, 0x98cd0d, player(m)) == 5 &&
            story_player_firepower(game) / 3 > 0x3e8) {
            story_new_message(game, 0x6f5, 0x3c);
        } else {
            story_start_timer(game, 0x6fd, 0x212);
        }
    }
    if (message_answered(m, 0x6f5, 6)) {
        player_money(game, -20000.0);
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x6f5), 0xa, 0x6f5, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_set_var(m, 0x6fd, 1);
    }
    if ((message_answered(m, 0x6f5, 3)) || (message_answered(m, 0x6f5, 5)) || (message_answered(m, 0x6f5, 7)) ||
        (message_expired(m, 0x6f5))) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x6fd) != 0) {
        fleet = story_resolve_fleet(game, 0x6f5, 0);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (story_fleet_idle(game, -fleet) != 0) {
            fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(story_resolve_planet(game, -player(m), 0))), 0);
        }
    }
    if (story_space_battle_ended(m, 0x6f5) && story_get_var(m, 0x6fd) != 0) {
        fleet2 = story_resolve_fleet(game, 0x6f5, 0);
        if (fleet2 != 0) {
            story_fleet_leave(game, -fleet2);
        }
        story_win_mission(game, 0, true);
    }
    if (story_space_battle_ended(m, 0) && story_get_var(m, 0x6fc) != 0) {
        fleet3 = story_find_design_in_fleets(game, player(m), 0x6f5);
        if (fleet3 == 0) {
            story_win_mission(game, 0, true);
        } else if (space_battle_ended_fleet(m, fleet3)) {
            story_new_message(game, 0x6f6, 0);
            n = 1;
            story_win_mission(game, 0, true);
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0) && story_get_var(m, 0x6fc) != 0) {
        fleet4 = story_find_design_in_fleets(game, player(m), 0x6f5);
        if (fleet4 != 0 && m.at<int32_t>(g_StoryTrig_GroundFleet) == fleet4) {
            story_new_message(game, 0x6f9, 0);
            n = 1;
        }
        story_win_mission(game, 0, true);
    }
    if (story_fleet_arrived_at_planet(game, 0x6f5, 0) && story_get_var(m, 0x6fd) != 0) {
        story_set_var(m, 0x6fd, 0);
        story_set_var(m, 0x6fc, 1);
        fleet5 = story_resolve_fleet(game, 0x6f5, 0);
        if (fleet5 == 0) {
            throw StoryCheckFailed("check");
        }
        n2 = get<uint8_t>(game.fleet(fleet5) + 0x15);
        for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
            if (get<int16_t>(game.fleet_unit(i) + 2) != 0x7fff && get<int16_t>(game.fleet_unit(i) + 0) == fleet5 &&
                get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(i) + 2)) + 0x80) != 0) {
                put<int16_t>(
                    game.fleet_unit(i) + 2,
                    static_cast<int16_t>(story_get_or_add_race_design(
                        game, player(m), get<int32_t>(unit_design(game, n2, get<int16_t>(game.fleet_unit(i) + 2)) + 0x80), 3)));
            }
        }
        for (i = 1; i <= m.at<int32_t>(g_TankStackCount); i++) {
            if (at<int16_t>(m, g_TankStacks_Design, i * 8) != 0x7fff && at<int16_t>(m, g_TankStacks_Owner, i * 8) == fleet5 &&
                get<int32_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, i * 8)) + 0x80) != 0) {
                at<int16_t>(m, g_TankStacks_Design, i * 8) = static_cast<int16_t>(story_get_or_add_race_design(
                    game, player(m), get<int32_t>(unit_design(game, n2, at<int16_t>(m, g_TankStacks_Design, i * 8)) + 0x80), 3));
            }
        }
        put<uint8_t>(game.fleet(fleet5) + 0x15, static_cast<uint8_t>(m.at<uint8_t>(g_Player_EmpireID)));
        story_release_fleet(game, 0x6f5);
        story_start_timer(game, 0x6f5, 0x3e8);
        story_start_timer(game, 0x6f6, 0x384);
    }
    if (timer_expired(m, 0x6f6)) {
        n3 = 0;
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetUnitCount); i2++) {
            if (get<int16_t>(game.fleet_unit(i2) + 2) != 0x7fff &&
                get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i2) + 0)) + 0x15),
                                         get<int16_t>(game.fleet_unit(i2) + 2)) +
                             0x80) /
                        0xa ==
                    0xb2) {
                n3 = 1;
            }
        }
        for (i2 = 1; i2 <= m.at<int32_t>(g_TankStackCount); i2++) {
            if (at<int16_t>(m, g_TankStacks_Design, i2 * 8) != 0x7fff && at<int16_t>(m, g_TankStacks_Owner, i2 * 8) > 0 &&
                get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(at<int16_t>(m, g_TankStacks_Owner, i2 * 8)) + 0x15),
                                         at<int16_t>(m, g_TankStacks_Design, i2 * 8)) +
                             0x80) /
                        0xa ==
                    0xb2) {
                n3 = 1;
            }
        }
        if (n3 != 0) {
            story_new_message(game, 0x6f8, 0);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) &&
        get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x15),
                                 m.at<int32_t>(g_StorySpecial_Data2)) +
                     0x80) /
                0xa ==
            0xb2) {
        n = 1;
        story_win_mission(game, 0, true);
    }
    if (n != 0 || (timer_expired(m, 0x6f5))) {
        i3 = 0;
        n4 = 0;
        n5 = 0;
        n6 = 0;
        for (i3 = 1; i3 <= m.at<int32_t>(g_FleetCount); i3++) {
            if (get<uint8_t>(game.fleet(i3) + 0x15) == player(m)) {
                n5 = 0;
                for (i4 = 1; i4 <= m.at<int32_t>(g_FleetUnitCount); i4++) {
                    if (get<int16_t>(game.fleet_unit(i4) + 0) == i3 && get<int16_t>(game.fleet_unit(i4) + 2) != 0x7fff &&
                        get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i4) + 2)) + 0x80) / 0xa == 0xb2 &&
                        get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i4) + 0)) + 0x15) == player(m)) {
                        if (n5 == 0) {
                            n4 = story_new_fleet(game, game.keyed.get(5, 0x6f5), 0xa, 0, 0.0f, -1, 0);
                            put<int32_t>(game.fleet(n4) + 0x30, get<int32_t>(game.fleet(i3) + 0x30));
                            put<int32_t>(game.fleet(n4) + 0x34, get<int32_t>(game.fleet(i3) + 0x34));
                            n5 = 1;
                        }
                        design = story_get_or_add_race_design(
                            game, 0xa, get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i4) + 2)) + 0x80),
                            3);
                        fleet_remove_unit(game, i4);
                        fleet_add_one_unit(game, n4, design);
                    }
                }
                for (i4 = 1; i4 <= m.at<int32_t>(g_TankStackCount); i4++) {
                    if (at<int16_t>(m, g_TankStacks_Owner, i4 * 8) == i3 &&
                        at<int16_t>(m, g_TankStacks_Design, i4 * 8) != 0x7fff &&
                        get<int32_t>(unit_design(game, player(m), at<int16_t>(m, g_TankStacks_Design, i4 * 8)) + 0x80) / 0xa ==
                            0xb2 &&
                        get<uint8_t>(game.fleet(at<int16_t>(m, g_TankStacks_Owner, i4 * 8)) + 0x15) == player(m)) {
                        if (n5 == 0) {
                            n4 = story_new_fleet(game, game.keyed.get(5, 0x6f5), 0xa, 0, 0.0f, -1, 0);
                            put<int32_t>(game.fleet(n4) + 0x30, get<int32_t>(game.fleet(i3) + 0x30));
                            put<int32_t>(game.fleet(n4) + 0x34, get<int32_t>(game.fleet(i3) + 0x34));
                            n5 = 1;
                        }
                        add_unit_to_fleet(
                            game, n4,
                            story_get_or_add_race_design(
                                game, 0xa,
                                get<int32_t>(unit_design(game, player(m), at<int16_t>(m, g_TankStacks_Design, i4 * 8)) + 0x80),
                                3),
                            at<int32_t>(m, g_TankStacks_Count, i4 * 8));
                        tanks_delete(game, i3, at<int16_t>(m, g_TankStacks_Design, i4 * 8),
                                     at<int32_t>(m, g_TankStacks_Count, i4 * 8));
                    }
                }
                if (n5 != 0) {
                    i4 = get<int32_t>(game.fleet(n4) + 0x5c) - get<int32_t>(game.fleet(n4) + 0x78);
                    for (i5 = 0; i5 < i4; i5++) {
                        fleet_add_one_unit(game, n4, story_get_or_add_race_design(game, 0xa, 0x6f6, 3));
                    }
                    if (fleet_text(game, i3).compare(game.keyed.get(5, 0x6f5)) == 0) {
                        put<uint8_t>(game.fleet(i3) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(i3) + 0x53) & 0xf7)));
                        fleet_name(game, i3, default_fleet_name(game));
                    }
                    story_fleet_leave(game, -n4);
                }
                n6 = (n6 | n5);
            }
        }
        if (timer_expired(m, 0x6f5) && n6 != 0) {
            story_new_message(game, 0x6f7, 0);
            player_money(game, 10000.0);
            story_win_mission(game, 0, true);
        }
    }
}

// 180 (0x5fd513)
void script_180(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0, design = 0, value = 0, i2 = 0, fleet = 0, design2 = 0;
    if (story_just_started(game, 0)) {
        n = 0;
        n2 = 0;
        for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
            if (get<int16_t>(game.fleet_unit(i) + 2) != 0x7fff &&
                get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x15) == player(m)) {
                n3 = get<int16_t>(game.fleet_unit(i) + 2);
                if (get<int16_t>(unit_design(game, player(m), n3) + 0x16) == 1 &&
                    get<int32_t>(unit_design(game, player(m), n3) + 0x80) == 0 &&
                    get<int32_t>(unit_design(game, player(m), n3) + 0x2c) > n2) {
                    n2 = get<int32_t>(unit_design(game, player(m), n3) + 0x2c);
                    n = n3;
                }
            }
        }
        if (n == 0) {
            story_win_mission(game, 0, false);
        } else {
            story_new_message(game, 0x709, 0x3c);
            story_set_message_param(game, 1, design_text(game, player(m), n));
            story_set_var(m, 0x709, 0);
            story_set_var(m, 0x70a, n);
        }
    }
    if ((message_answered(m, 0x709, 2)) || (message_answered(m, 0x709, 4))) {
        design = story_get_or_add_race_design(game, player(m), 0x709, 3);
        value = story_get_var(m, 0x70a);
        design_copy_slot(game, player(m), value, design);
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x709);
        put<uint8_t>(unit_design(game, player(m), design) + 0x18, 0);
        put<uint8_t>(unit_design(game, player(m), design) + 0x19, 1);
        design_name(game, player(m), design, game.keyed.get(5, 0x709));
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetUnitCount); i2++) {
            if (get<int16_t>(game.fleet_unit(i2) + 2) == value &&
                get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i2) + 0)) + 0x15) == player(m)) {
                put<int16_t>(game.fleet_unit(i2) + 2, static_cast<int16_t>(design));
                break;
            }
        }
        story_set_var(m, 0x709, 1);
    }
    if (story_battle_started_with(game, 0) && story_get_var(m, 0x709) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x709);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (story_battle_started_fleet(m, fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0x1e;
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) &&
        get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x15),
                                 m.at<int32_t>(g_StorySpecial_Data2)) +
                     0x80) /
                0xa ==
            0xb4) {
        design2 = story_get_or_add_race_design(game, player(m), 0x709, 3);
        design_name(game, player(m), design2, item_name(game, get<int32_t>(unit_design(game, player(m), design2) + 0x48)));
        put<int32_t>(unit_design(game, player(m), design2) + 0x80, 0);
        put<uint8_t>(unit_design(game, player(m), design2) + 0x18, 1);
        put<uint8_t>(unit_design(game, player(m), design2) + 0x19, 0);
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x709, 5)) || (message_expired(m, 0x709))) {
        story_win_mission(game, 0, true);
    }
}

// 182 (0x5fe951)
void script_182(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, fleet = 0, n3 = 0, n4 = 0;
    n = 0;
    n2 = 0x6d60;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x71d, 0);
        story_set_var(m, 0x724, 0);
        story_start_timer(game, 0x725, 1);
        story_add_end_action(game, 0xa, 0x71e, 0xb6);
    }
    if (timer_expired(m, 0x725)) {
        if (at<uint8_t>(m, 0x983845, player(m)) == 5 && story_player_firepower(game) / 3 > 0x7d0) {
            story_new_message(game, 0x71d, 0x3c);
        } else {
            story_start_timer(game, 0x725, 0x24e);
        }
    }
    if (message_answered(m, 0x71d, 2)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x71d), player(m), 0x71d, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_release_fleet(game, 0x71d);
        player_money(game, static_cast<double>(-n2));
        story_start_timer(game, 0x71d, 0x168);
        story_set_var(m, 0x71d, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x71d) != 0 &&
        story_find_design_in_fleets(game, player(m), 0x71d) == 0) {
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x71d, 3)) || (message_expired(m, 0x71d))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x71d)) {
        if (story_find_design_in_fleets(game, player(m), 0x71d) != 0) {
            if (story_get_var(m, 0x724) == 0) {
                story_new_message(game, 0x71e, 0x3c);
            } else {
                player_money(game, static_cast<double>(-n2));
            }
            story_start_timer(game, 0x71d, 0x168);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if ((message_answered(m, 0x71e, 2)) || (message_answered(m, 0x71e, 4))) {
        if (message_answered(m, 0x71e, 4)) {
            story_set_var(m, 0x724, 1);
        }
        player_money(game, static_cast<double>(-n2));
    }
    if (message_answered(m, 0x71e, 3)) {
        n = 1;
        story_timer_stop(game, 0x71d);
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x71e)) {
        n = 1;
        story_new_message(game, 0x71f, 0);
        story_timer_stop(game, 0x71d);
        story_win_mission(game, 0, true);
    }
    if ((story_battle_started_with(game, 0) & story_get_var(m, 0x71d)) != 0) {
        fleet = story_find_design_in_fleets(game, player(m), 0x713);
        if (fleet != 0 && story_battle_started_fleet(m, fleet)) {
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0x1c;
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 0x16;
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) &&
        get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x15),
                                 m.at<int32_t>(g_StorySpecial_Data2)) +
                     0x80) /
                0xa ==
            0xb6) {
        n = 1;
        story_win_mission(game, 0, true);
    }
    if (n != 0) {
        n3 = 0;
        n3 = story_take_story_units(game, 0xb6, 0xa);
        if (n3 == 0) {
            throw StoryCheckFailed("check");
        }
        fleet_name(game, n3, game.keyed.get(5, 0x71d));
        n4 = m.at<int32_t>(g_StoryActiveScriptID);
        if (n4 != 0 && fleet_text(game, n4).compare(game.keyed.get(5, 0x71d)) == 0) {
            put<uint8_t>(game.fleet(n4) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n4) + 0x53) & 0xf7)));
            fleet_name(game, n4, default_fleet_name(game));
        }
        story_fleet_leave(game, -n3);
    }
}

// 183 (0x5ff3c4)
void script_183(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, value = 0, n2 = 0;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x72f, story_pick_known_empire(game, 5, 0, 0));
        story_new_message(game, 0x727, 0x3c);
        story_message_sender(m, story_get_var(m, 0x72f));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x72f)));
        story_set_var(m, 0x72e, 0);
        story_set_var(m, 0x72d, 0);
    }
    goto L5ff537;
    if (get_empire_money(game, player(m), 0) < 3400.0) {
        story_disable_answer(m, 7);
        story_disable_answer(m, 9);
    }
L5ff537:;
    if (message_answered(m, 0x727, 4)) {
        player_money(game, -4000.0);
        story_set_var(m, 0x727, 1);
        story_set_var(m, 0x728, 1);
        m.at<int32_t>(g_StoryBonus_TankLabs) = m.at<int32_t>(g_StoryBonus_TankLabs) + 1;
        m.at<int32_t>(g_StoryBonus_BuildingLabs) = m.at<int32_t>(g_StoryBonus_BuildingLabs) + 1;
        m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) + 0x14;
        story_start_timer(game, 0x727, 0xb4);
        if (game.rng.draw(5, 1, 0x64) > 0x3c) {
            story_start_timer(game, 0x728, 0x14);
        }
    }
    if ((message_answered(m, 0x727, 7)) || (message_answered(m, 0x727, 9))) {
        player_money(game, -3400.0);
        story_set_var(m, 0x727, 1);
        n = count_available_missions(game, -1, 0);
        if (n != 0) {
            research_set_status(game, n, 5, player(m));
        }
        story_start_timer(game, 0x727, 0xb4);
        if (game.rng.draw(5, 1, 0x64) > 0x3c) {
            story_start_timer(game, 0x728, 0x14);
        }
    }
    if ((message_answered(m, 0x727, 3)) || (message_answered(m, 0x727, 6)) || (message_answered(m, 0x727, 0xa))) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x72f), 2);
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x727)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x727)) {
        value = story_get_var(m, 0x72e);
        value++;
        story_set_var(m, 0x72e, value);
        if (value < 9) {
            story_start_timer(game, 0x727, 0xb4);
        }
        if (story_get_var(m, 0x72d) != 0) {
            player_money(game, -4000.0);
        } else if (story_get_var(m, 0x728) == 0) {
            story_new_message(game, 0x728, 0x3c);
            story_message_sender(m, story_get_var(m, 0x72f));
            story_set_var(m, 0x728, 1);
        } else {
            story_new_message(game, 0x72a, 0x3c);
            story_message_sender(m, story_get_var(m, 0x72f));
        }
    }
    if ((message_answered(m, 0x728, 2)) || (message_answered(m, 0x728, 4)) || (message_answered(m, 0x72a, 2)) ||
        (message_answered(m, 0x728, 6)) || (message_answered(m, 0x72a, 4))) {
        player_money(game, -4000.0);
        if ((message_answered(m, 0x728, 6)) || (message_answered(m, 0x72a, 4))) {
            story_set_var(m, 0x72d, 1);
        }
    }
    n2 = 0;
    if ((message_answered(m, 0x728, 5)) || (message_answered(m, 0x72a, 3))) {
        n2 = 1;
        story_timer_stop(game, 0x727);
        story_win_mission(game, 0, true);
    }
    if ((message_expired(m, 0x728)) || (message_expired(m, 0x72a))) {
        story_new_message(game, 0x729, 0);
        story_message_sender(m, story_get_var(m, 0x72f));
        n2 = 1;
        story_timer_stop(game, 0x727);
        story_win_mission(game, 0, true);
    }
    if (n2 != 0) {
        m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) - 0x14;
        m.at<int32_t>(g_StoryBonus_TankLabs) = m.at<int32_t>(g_StoryBonus_TankLabs) - 1;
        m.at<int32_t>(g_StoryBonus_BuildingLabs) = m.at<int32_t>(g_StoryBonus_BuildingLabs) - 1;
    }
}

// 184 (0x5fff5e)
void script_184(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, n4 = 0, n5 = 0, empire = 0, fleet = 0, fleet2 = 0, n6 = 0, empire2 = 0, planet = 0;
    std::string text;
    n = 0;
    n2 = 0;
    n3 = 0;
    n4 = 0;
    n5 = 0xc350;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x739, 0);
        story_add_end_action(game, 0xa, 0x732, 0xb8);
        story_start_timer(game, 0x739, 1);
    }
    if (timer_expired(m, 0x739)) {
        if (at<uint8_t>(m, 0x983959, player(m)) == 5 && story_player_firepower(game) / 3 > 0xbb8) {
            story_new_message(game, 0x731, 0x3c);
        } else {
            story_start_timer(game, 0x739, 0x262);
        }
    }
    goto L600140;
    if (get_empire_money(game, player(m), 0) < static_cast<double>(n5)) {
        story_disable_answer(m, 3);
    }
L600140:;
    if (message_answered(m, 0x731, 2)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x731), player(m), 0x731, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 0,
                        order_arg(at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188)),
                        order_arg(at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188)));
        player_money(game, static_cast<double>(n5 * -2));
        story_start_timer(game, 0x731, 0x2d0);
    }
    if (message_answered(m, 0x731, 3)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x731), player(m), 0x731, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 0,
                        order_arg(at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188)),
                        order_arg(at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188)));
        player_money(game, static_cast<double>(-n5));
        story_start_timer(game, 0x731, 0x168);
    }
    if ((message_answered(m, 0x731, 4)) || (message_expired(m, 0x731))) {
        if (game.rng.draw(5, 0, 0x63) < 0x46) {
            empire = story_pick_empire(game, 0, 0, 0);
            text = game.keyed.get(5, 0x731);
            put<int16_t>(game.fleet(story_new_fleet(game, text, empire, 0x731, 0.0f, 2, story_resolve_planet(game, -empire, 0))) +
                             0x16,
                         0);
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x731)) {
        if (story_find_design_in_fleets(game, player(m), 0x731) != 0) {
            if (story_get_var(m, 0x738) == 0) {
                story_new_message(game, 0x732, 0x3c);
            } else {
                player_money(game, static_cast<double>(-n5));
            }
            story_start_timer(game, 0x731, 0x168);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if ((message_answered(m, 0x732, 2)) || (message_answered(m, 0x732, 4))) {
        if (message_answered(m, 0x732, 4)) {
            story_set_var(m, 0x738, 1);
        }
        player_money(game, static_cast<double>(-n5));
    }
    if (message_answered(m, 0x732, 3)) {
        n4 = 0xa;
        story_timer_stop(game, 0x731);
        if (game.rng.draw(5, 1, 2) == 1) {
            n = 1;
            story_win_mission(game, 0, true);
        } else {
            n2 = 1;
        }
    }
    if (message_expired(m, 0x732)) {
        n2 = 1;
        n4 = 0xa;
        story_new_message(game, 0x733, 0);
        story_timer_stop(game, 0x731);
    }
    if (story_fleet_arrived_at_planet(game, 0x732, 0) && story_get_var(m, 0x739) != 0) {
        n4 = story_get_var(m, 0x739);
        n3 = 1;
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x739) != 0) {
        fleet = story_resolve_fleet(game, 0x732, 0);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else if (story_fleet_idle(game, -fleet) != 0) {
            story_fleet_go_to_planet(game, 0x732, 0x731);
        }
    }
    if (story_battle_started_with(game, 0)) {
        fleet2 = story_find_design_in_fleets(game, player(m), 0x713);
        if (fleet2 != 0 && story_battle_started_fleet(m, fleet2)) {
            m.at<int32_t>(g_StoryBonus_SpaceHitBattle) = m.at<int32_t>(g_StoryBonus_SpaceHitBattle) + 0x14;
            m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) = m.at<int32_t>(g_StoryBonus_SpaceDefenseBattle) + 6;
        }
    }
    if (story_is_special_event(game, 0x19, 0, 0, 0) &&
        get<int32_t>(unit_design(game, get<uint8_t>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x15),
                                 m.at<int32_t>(g_StorySpecial_Data2)) +
                     0x80) /
                0xa ==
            0xb8) {
        n4 = 0xa;
        n = 1;
        story_win_mission(game, 0, true);
    }
    if (n4 != 0) {
        n6 = 0;
        n6 = story_take_story_units(game, 0xb8, n4);
        if (n6 == 0) {
            throw StoryCheckFailed("check");
        }
        fleet_name(game, n6, game.keyed.get(5, 0x731));
        put<int16_t>(game.fleet(n6) + 0x16, 0x732);
        if (n3 != 0) {
            if (n6 != 0) {
                put<int16_t>(game.fleet(n6) + 0x16, 0);
            }
        } else if (n2 != 0) {
            empire2 = story_pick_empire(game, 0, 0, 0);
            story_set_var(m, 0x739, empire2);
            planet = story_resolve_planet(game, -empire2, 0);
            story_add_planet_id(m, planet, 0x731);
            fleet_set_order(game, n6, 1, 1, order_arg(static_cast<double>(planet)), 0);
        } else if (n != 0) {
            story_fleet_leave(game, -n6);
        }
    }
}

// 185 (0x600da8)
void script_185(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, value = 0, i = 0, n = 0, i2 = 0, n2 = 0, n3 = 0, n4 = 0, n5 = 0;
    int32_t nearest[10] = {}, distance[10] = {};
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x743, empire);
        story_new_message(game, 0x73b, 0x3c);
        story_set_message_param(game, 1, race_name(game, empire));
    }
    if (message_answered(m, 0x73b, 2)) {
        player_money(game, -1400.0);
        story_start_timer(game, 0x73b, 0x64);
        value = story_get_var(m, 0x743);
        for (i = 0; i < 0xa; i++) {
            nearest[i] = 0;
            distance[i] = 0x2710;
        }
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == value &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) = 1;
            } else if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == 0 &&
                       at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                n = 0x4e20;
                for (i2 = 1; i2 <= m.at<int32_t>(g_MaxPlanets_Global); i2++) {
                    if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == value &&
                        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i2 * 0x188 + player(m) * 2) >= 0) {
                        n2 = ftol(at<float>(m, g_PlanetXCoordinates_Array, i2 * 0x188) -
                                  at<float>(m, g_PlanetXCoordinates_Array, i * 0x188));
                        n3 = ftol(at<float>(m, g_PlanetYCoordinates_Array, i2 * 0x188) -
                                  at<float>(m, g_PlanetYCoordinates_Array, i * 0x188));
                        n4 = n2 * n2 + n3 * n3;
                        if (n4 < n) {
                            n = n4;
                        }
                    }
                }
                for (i2 = 0; i2 < 0xa && n > distance[i2]; i2++) {
                }
                if (i2 < 0xa) {
                    for (n5 = 8; n5 >= i2; n5--) {
                        distance[n5 + 1] = distance[n5];
                        nearest[n5 + 1] = nearest[n5];
                    }
                    distance[i2] = n;
                    nearest[i2] = i;
                }
            }
        }
        for (i = 0; i < 5; i++) {
            if (nearest[i] != 0) {
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, nearest[i] * 0x188 + player(m) * 2) = 1;
            }
        }
        m.at<int32_t>(g_StoryBonus_ShipLabs) = m.at<int32_t>(g_StoryBonus_ShipLabs) + 1;
    }
    if (message_answered(m, 0x73b, 3)) {
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x73b)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x73b) && at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x743)) != 0) {
        story_new_message(game, 0x73c, 0x64);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x743)));
        story_message_sender(m, story_get_var(m, 0x743));
    }
    if ((message_answered(m, 0x73c, 2)) || (message_expired(m, 0x73c))) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x743), -9);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x73c, 3)) {
        m.at<int32_t>(g_StoryBonus_ShipLabs) = m.at<int32_t>(g_StoryBonus_ShipLabs) - 1;
        story_win_mission(game, 0, true);
    }
}

// 186 (0x60155f)
void script_186(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, value = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_known_empire(game, 0, 0, 0);
        story_new_message(game, 0x745, 0x3c);
        story_set_message_param(game, 2, race_name(game, empire));
        story_set_var(m, 0x74d, empire);
        story_set_var(m, 0x74c, 0);
    }
    if (message_answered(m, 0x745, 2)) {
        m.at<int32_t>(g_Story_RestorHired_NeverRead) = m.at<int32_t>(g_Story_RestorHired_NeverRead) + 3;
        player_money(game, -2000.0);
        story_start_timer(game, 0x746, 0xb4);
    }
    if ((message_answered(m, 0x745, 3)) || (message_expired(m, 0x745))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x746)) {
        value = story_get_var(m, 0x72e);
        value++;
        story_set_var(m, 0x666, value);
        if (value < 6) {
            story_start_timer(game, 0x746, 0xb4);
        }
        story_new_message(game, 0x746, 0x3c);
    }
    if (message_answered(m, 0x746, 2)) {
        player_money(game, -2000.0);
    }
    if (message_answered(m, 0x746, 3)) {
        m.at<int32_t>(g_Story_RestorHired_NeverRead) = m.at<int32_t>(g_Story_RestorHired_NeverRead) - 3;
        story_timer_stop(game, 0x745);
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x746)) {
        story_new_message(game, 0x747, 0);
        m.at<int32_t>(g_Story_RestorHired_NeverRead) = m.at<int32_t>(g_Story_RestorHired_NeverRead) - 3;
        story_win_mission(game, 0, true);
    }
}

// 187 (0x6019fc)
void script_187(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        if (empire == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x74f, 0x3c);
        story_set_message_param(game, 1, race_name(game, empire));
    }
    if (message_answered(m, 0x74f, 2)) {
        player_money(game, -3500.0);
        m.at<int32_t>(g_StoryBonus_SpaceDamage) = m.at<int32_t>(g_StoryBonus_SpaceDamage) + 0xa;
        m.at<int32_t>(g_StoryBonus_SpaceHit) = m.at<int32_t>(g_StoryBonus_SpaceHit) + 0xf;
        m.at<int32_t>(g_StoryBonus_GroundDamage) = m.at<int32_t>(g_StoryBonus_GroundDamage) + 0x14;
        story_start_timer(game, 0x750, 0xb4);
    }
    if ((message_answered(m, 0x74f, 3)) || (message_expired(m, 0x74f))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x750)) {
        if (story_get_var(m, 0x757) != 0) {
            player_money(game, -3500.0);
        } else {
            story_new_message(game, 0x750, 0x3c);
        }
        story_start_timer(game, 0x750, 0xb4);
    }
    if ((message_answered(m, 0x750, 2)) || (message_answered(m, 0x750, 4))) {
        player_money(game, -3500.0);
        if (message_answered(m, 0x750, 4)) {
            story_set_var(m, 0x757, 1);
        }
    }
    if (message_answered(m, 0x750, 3)) {
        m.at<int32_t>(g_StoryBonus_SpaceDamage) = m.at<int32_t>(g_StoryBonus_SpaceDamage) - 0xa;
        m.at<int32_t>(g_StoryBonus_SpaceHit) = m.at<int32_t>(g_StoryBonus_SpaceHit) - 0xf;
        m.at<int32_t>(g_StoryBonus_GroundDamage) = m.at<int32_t>(g_StoryBonus_GroundDamage) - 0x14;
        story_win_mission(game, 0, true);
    }
    if (message_expired(m, 0x750)) {
        story_new_message(game, 0x751, 0);
        m.at<int32_t>(g_StoryBonus_SpaceDamage) = m.at<int32_t>(g_StoryBonus_SpaceDamage) - 0xa;
        m.at<int32_t>(g_StoryBonus_SpaceHit) = m.at<int32_t>(g_StoryBonus_SpaceHit) - 0xf;
        m.at<int32_t>(g_StoryBonus_GroundDamage) = m.at<int32_t>(g_StoryBonus_GroundDamage) - 0x14;
        story_win_mission(game, 0, true);
    }
}

// 188 (0x601fcf)
void script_188(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x759, 0x3c);
    }
    if ((message_answered(m, 0x759, 3)) || (message_answered(m, 0x759, 6))) {
        player_money(game, -20000.0);
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x759, 5)) || (message_answered(m, 0x759, 7))) {
        if (game.rng.draw(5, 1, 0xa) > 4) {
            story_start_timer(game, 0x759, game.rng.draw(5, 4, 0xa) * 0xa);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (message_expired(m, 0x759)) {
        if (game.rng.draw(5, 1, 0xa) > 2) {
            story_start_timer(game, 0x759, game.rng.draw(5, 4, 0xa) * 0xa);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x759)) {
        story_new_message(game, 0x75a, 0x3c);
    }
    if ((message_answered(m, 0x75a, 2)) || (message_answered(m, 0x75a, 6))) {
        player_money(game, -45000.0);
        story_start_timer(game, 0x75d, 0x1e);
    }
    if (message_answered(m, 0x75a, 3)) {
        story_start_timer(game, 0x75b, 0x14);
    }
    if (message_answered(m, 0x75a, 5)) {
        story_start_timer(game, 0x75c, 0x1e);
    }
    if (message_expired(m, 0x75a)) {
        story_start_timer(game, 0x75c, 0xa);
    }
    if (timer_expired(m, 0x75b)) {
        story_new_message(game, 0x75c, 0x3c);
    }
    if (message_answered(m, 0x75c, 2)) {
        player_money(game, -45000.0);
        story_start_timer(game, 0x75d, 0x14);
    }
    if (message_answered(m, 0x75c, 3)) {
        story_start_timer(game, 0x75c, 0x14);
    }
    if (message_expired(m, 0x75c)) {
        story_start_timer(game, 0x75c, 0xa);
    }
    if (timer_expired(m, 0x75c)) {
        if (game.rng.draw(5, 1, 0xa) > 5) {
            story_new_message(game, 0x75f, 0);
            story_start_timer(game, 0x75e, 0x19);
        } else {
            story_new_message(game, 0x75e, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x75d)) {
        story_new_message(game, 0x75d, 0);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x75e)) {
        if (game.rng.draw(5, 1, 0xa) > 5) {
            story_new_message(game, 0x760, 0);
            empire_morale_penalty(m, -6);
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x761, 0);
            empire_morale_penalty(m, -8);
            story_win_mission(game, 0, true);
        }
    }
}

// 189 (0x602944)
void script_189(Game& game)
{
    auto& m = game.mem;
    int32_t roll = 0;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x763, 0x3c);
        roll = game.rng.draw(5, 1, 8);
        if (roll == player(m)) {
            roll = roll % 8 + 1;
        }
        story_set_var(m, 0x76a, roll);
        roll = game.rng.draw(5, 1, 8);
        if (roll == player(m)) {
            roll = roll % 8 + 1;
        }
        story_set_var(m, 0x76b, roll);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x76a)));
        story_set_message_param(game, 2, race_name(game, player(m)));
    }
    if (message_viewed(m, 0x763)) {
        story_start_timer(game, 0x763, 0xc8);
        story_start_timer(game, 0x764, 0x28);
    }
    if (message_expired(m, 0x763)) {
        story_new_message(game, 0x76b, 0);
        story_start_timer(game, 0x763, 0xa);
    }
    if (timer_expired(m, 0x764)) {
        game.rng.draw(5, 1, 0xa);
    }
}

// 190 (0x602c13)
void script_190(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, planet = 0, planet2 = 0, fleet = 0, value = 0, value2 = 0, n5 = 0;
    float n = 0, n2 = 0, n3 = 0, n4 = 0;
    if (story_just_started(game, 0)) {
        empire = story_pick_known_empire(game, 5, 0, 0);
        story_set_var(m, 0x775, empire);
        planet = story_resolve_planet(game, -player(m), 0);
        empire_known_planet_centre(game, player(m), n, n2);
        planet2 = get_nearest_object(game, ftol(n), ftol(n2), empire);
        if (planet2 == 0) {
            throw StoryCheckFailed("check");
        }
        if (story_near_player(game, ftol(at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188)),
                              ftol(at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188)), 3) != 0) {
            story_win_mission(game, 0, false);
        } else {
            n3 = at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188);
            n4 = at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188);
            fleet = story_create_fleet(game, game.keyed.get(5, 0x76d), 0xa, 0x76d, ftol(n4), ftol(n3), 0.08f);
            story_fleet_bit(game, 0x76d, 0x52, 0x40, true);
            point_on_line(n, n2, at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188),
                          at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188),
                          at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188),
                          at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188), -1000.0f);
            if (n < -300.0f) {
                n2 = (-300.0f - n4) / (n - n4 + 0.0001f) * (n2 - n3) + n3;
                n = -300.0f;
            }
            if (!(n <= 300.0f)) {
                n2 = (300.0f - n4) / (n - n4 + 0.0001f) * (n2 - n3) + n3;
                n = 300.0f;
            }
            if (n2 < -300.0f) {
                n = (-300.0f - n3) / (n2 - n3 + 0.0001f) * (n - n4) + n4;
                n2 = -300.0f;
            }
            if (!(n2 <= 300.0f)) {
                n = (300.0f - n3) / (n2 - n3 + 0.0001f) * (n - n4) + n4;
                n2 = 300.0f;
            }
            n = n + static_cast<double>(game.rng.draw(5, -0x14, 0x14));
            n2 = n2 + static_cast<double>(game.rng.draw(5, -0x14, 0x14));
            story_set_var(m, 0x76e, ftol(n));
            story_set_var(m, 0x76f, ftol(n2));
            fleet_set_order(game, fleet, 1, 0, order_arg(n), order_arg(n2));
            put<uint8_t>(game.fleet(fleet) + 0x18, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x18) | 2)));
            story_new_message(game, 0x76d, 0);
            story_play_video(game, game.keyed.get(6, 0x76d));
            story_message_sender(m, empire);
            story_set_message_param(game, 1, race_name(game, empire));
        }
    }
    if (trig(m, g_StoryTrig_FleetInRadar) && m.at<int32_t>(g_StoryTrig_RadarFleet) == story_resolve_fleet(game, 0x76d, 0)) {
        story_new_message(game, 0x775, 0);
    }
    if (story_is_special_event(game, 0x10, 0x76d, 0, 0)) {
        if (story_get_var(m, 0x76d) == 0) {
            story_new_message(game, 0x774, 0);
            story_message_sender(m, story_get_var(m, 0x775));
        }
        story_win_mission(game, 0, true);
    }
    if (story_battle_started_with(game, 0x76d) && story_battle_started_empire(game, player(m))) {
        add_fleet_to_space_war(
            game, story_new_fleet(game, game.keyed.get(5, 0x76e), 9, 0x76e, 0.06f, 4, story_resolve_fleet(game, 0x76d, 0)));
        m.at<int32_t>(g_StoryBattle_FleetAdded_Unused) = 1;
        m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
        m.at<int32_t>(g_StoryBattle_NoPlayerRetreat) = 1;
    }
    if (story_space_battle_ended(m, 0x76d) && space_battle_ended_empire(m, player(m)) != 0) {
        if (story_resolve_fleet(game, 0x76d, 0) != 0) {
            if (story_resolve_fleet(game, 0x76e, 0) == 0) {
                story_fleet_leave(game, 0x76d);
                story_win_mission(game, 0, true);
            } else {
                value = story_get_var(m, 0x76f);
                value2 = story_get_var(m, 0x76e);
                fleet_set_order(game, story_resolve_fleet(game, 0x76d, 0), 1, 0, order_arg(static_cast<double>(value2)),
                                order_arg(static_cast<double>(value)));
                story_delete_fleet(game, 0x76e);
            }
        } else if (story_resolve_fleet(game, 0x76e, 0) != 0) {
            story_start_timer(game, 0x76d, 5);
            story_delete_fleet(game, 0x76e);
        } else {
            story_start_timer(game, 0x76f, 5);
        }
        story_set_var(m, 0x76d, 1);
    }
    if (timer_expired(m, 0x76f)) {
        story_new_message(game, 0x76f, 0);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x76d)) {
        story_new_message(game, 0x76e, 0x46);
        if (race(m) != 1) {
            story_play_video(game, game.keyed.get(6, 0x76e));
        }
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x775)));
    }
    if (message_answered(m, 0x76e, 2)) {
        story_start_timer(game, 0x76e, 0xa);
    }
    if (message_answered(m, 0x76e, 3)) {
        story_start_timer(game, 0x770, 0x14);
    }
    if (message_expired(m, 0x770)) {
        story_new_message(game, 0x773, 0);
        story_start_timer(game, 0x770, 5);
    }
    if (timer_expired(m, 0x76e)) {
        if (game.rng.draw(5, 0, 1) != 0) {
            story_new_message(game, 0x770, 0);
            story_message_sender(m, story_get_var(m, 0x775));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x775)));
            player_money(game, 30000.0);
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x775), 0xf);
        } else {
            story_new_message(game, 0x771, 0);
            story_message_sender(m, story_get_var(m, 0x775));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x775)));
            player_money(game, 5000.0);
            n5 = count_available_missions(game, -1, 0);
            if (n5 != 0) {
                research_set_status(game, n5, 5, player(m));
            }
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x775), 0xf);
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x770)) {
        story_new_message(game, 0x772, 0);
        story_message_sender(m, story_get_var(m, 0x775));
        story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x775)));
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x775), -8);
        story_win_mission(game, 0, true);
    }
}

// 191 (0x603b40)
void script_191(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0;
    if (story_just_started(game, 0)) {
        n = 0x14;
    L603b98:;
        planet = story_resolve_planet(game, -player(m), 0);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        n--;
        if (n != 0 && at<uint8_t>(m, g_Planet_SurfaceType, planet * 0x188) != 1 &&
            at<uint8_t>(m, g_Planet_SurfaceType, planet * 0x188) != 2 &&
            at<uint8_t>(m, g_Planet_SurfaceType, planet * 0x188) != 5) {
            goto L603b98;
        }
        if (n > 0) {
            planet_add_info_tag(game, planet, 0x776, true);
        }
        story_win_mission(game, 0, true);
    }
}

// 192 (0x603cb6)
void script_192(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0x781) == 0) {
            story_win_mission(game, 0, false);
        } else {
            story_new_message(game, 0x1fc2, 0);
            story_start_timer(game, 0x1fc3, 0x168);
            market_set_story_discount(game, 1);
        }
    }
    if (timer_expired(m, 0x1fc3)) {
        market_set_story_discount(game, 0);
        story_new_message(game, 0x1fc3, 0);
        story_win_mission(game, 0, true);
    }
}

} // namespace ig2
