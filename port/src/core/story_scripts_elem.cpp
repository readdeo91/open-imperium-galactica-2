// The story scripts of UpdateStoryState's pass (0x63c1c0): the campaigns (st_elem.cpp),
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

// 801 (0x61c244)
void script_801(Game& game)
{
    auto& m = game.mem;
    int32_t design = 0, n3 = 0, value = 0, value2 = 0, value3 = 0, n4 = 0, i = 0, i2 = 0, value4 = 0, value5 = 0, n5 = 0, n6 = 0,
            i3 = 0, n7 = 0, n8 = 0, value6 = 0, value7 = 0, value8 = 0, value9 = 0;
    int32_t aa8[5] = {};
    if (story_just_started(game, 0)) {
        story_give_rivals_fleets(game, 3);
        story_set_var(m, 0x1f53, 2);
        story_script_03(game, 0);
        story_new_message(game, 0x1389, 0xb4);
        story_set_message_param(game, 1, race_name(game, player(m)));
        story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x1f4a, 0)));
    }
    if (message_viewed(m, 0x1389)) {
        story_resolve_planet(game, 0x1f4a, 0);
        story_resolve_planet(game, 0x1f4a, 0);
        aa8[0] = 0;
        aa8[1] = 0x4b0;
        aa8[2] = 0x3e8;
        aa8[3] = 0x3e8;
        aa8[4] = 0x258;
        story_start_timer(game, 0x1f41, aa8[m.at<int32_t>(g_Difficulty)]);
        story_start_timer(game, 0x1f42, aa8[m.at<int32_t>(g_Difficulty)] + 0xc8);
        story_fail_objective(game, 0x1f4a);
        story_set_planet_friendly(game, 0x1f4a, 1);
        story_set_planet_friendly(game, 0x1f4b, 1);
        design = unit_design_allocate_slot(game, player(m), 0);
        put_record(unit_design(game, player(m), design), 0x84,
                   {{0x16, 2, 1},
                    {0x18, 1, 1},
                    {0x19, 1, 1},
                    {0x1a, 1, 1},
                    {0x20, 4, 15000},
                    {0x24, 4, 300},
                    {0x3c, 4, 0x3dcccccd},
                    {0x40, 2, 6},
                    {0x44, 4, 12},
                    {0x48, 4, 12}},
                   game.keyed.get(5, 0x1f4a));
        m.at<int32_t>(0xba13d4) = design;
        unit_design_recalc_stats(game, player(m), design, false, true);
        put<uint8_t>(unit_design(game, player(m), design) + 0x34, 0);
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x270e);
        put<uint8_t>(unit_design(game, player(m), design) + 0x28, 1);
        design = unit_design_allocate_slot(game, player(m), 0);
        put_record(unit_design(game, player(m), design), 0x84,
                   {{0x16, 2, 1},
                    {0x18, 1, 0},
                    {0x19, 1, 1},
                    {0x1a, 1, 1},
                    {0x20, 4, 15000},
                    {0x24, 4, 300},
                    {0x3c, 4, 0x3dcccccd},
                    {0x40, 2, 6},
                    {0x44, 4, 12},
                    {0x48, 4, 12}},
                   game.keyed.get(5, 0x1f4b));
        m.at<int32_t>(0xba13fc) = design;
        unit_design_recalc_stats(game, player(m), design, false, true);
        put<uint8_t>(unit_design(game, player(m), design) + 0x34, 0);
        put<int32_t>(unit_design(game, player(m), design) + 0x80, 0x270f);
        story_set_var(m, 0x1f49, 1);
    }
    if (message_expired(m, 0x1389)) {
        story_start_timer(game, 0x1f41, 1);
        story_set_var(m, 0x1f49, 1);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
        story_resolve_planet(game, 0x1f4a, 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget) &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m) && story_get_var(m, 0x1f49) != 0) {
        n3 = 0;
        value = story_get_var(m, 0x1f53);
        value2 = story_get_var(m, 0x1f51);
        value3 = story_get_var(m, 0x1f52);
        n4 = m.at<int32_t>(0xba13d4);
        if (value != 0) {
            for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
                if (get<int16_t>(game.fleet_unit(i) + 2) == n4 &&
                    get<int16_t>(game.fleet_unit(i) + 0) == m.at<int32_t>(g_StoryTrig_ArrivedFleet) && value != 0 &&
                    i != value2 && i != value3) {
                    n3++;
                    story_set_var(m, -value + 0x1f53, i);
                    value--;
                    at<int32_t>(m, g_Planet_Population, story_resolve_planet(game, 0x1f4a, 0) * 0x188) =
                        (value != 0 ? 0x1a90 : 0x12c);
                    if ((static_cast<uint8_t>((get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x53) >> 3)) &
                         1) == 0) {
                        put<uint8_t>(
                            game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x53,
                            static_cast<uint8_t>((get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x53) | 8)));
                        fleet_name(game, get<int16_t>(game.fleet_unit(i) + 0), game.keyed.get(5, 0x1f4a));
                    }
                    put<int16_t>(game.fleet_unit(i) + 2, static_cast<int16_t>(m.at<int16_t>(0xba13fc)));
                }
            }
        }
        if (n3 != 0) {
            story_set_var(m, 0x1f41, 1);
            if (value < 0) {
                value = 0;
            }
            story_set_var(m, 0x1f53, value);
            if (value != 0) {
                story_new_message(game, 0x1f42, 0);
            } else if (value == 0) {
                story_new_message(game, 0x1f48, 0);
                story_set_message_param(game, 3, planet_name(game, story_resolve_planet(game, 0x1f4b, 0)));
                diplomacy_set_player_state_except_krahen(game, 0xa);
                story_remove_planet(game, story_resolve_planet(game, 0x1f4a, 0));
                story_highlight_objective(game, 0x1f4b);
                story_update_objective(game, 0x1f4c, {}, 1);
                if (race(m) != 1) {
                    story_play_video(game, game.keyed.get(6, 0x1f4b));
                }
                if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f4b, 0) * 0x188) == 0x10) {
                    story_set_planet_owner(game, story_resolve_planet(game, 0x1f4b, 0), player(m), -1);
                    story_set_planet_friendly(game, 0x1f4b, 0);
                    planet_add_info_tag(game, story_resolve_planet(game, 0x1f4b, 0), 0x1f41, true);
                }
                for (i2 = 1; i2 <= 8; i2++) {
                    if (i2 != player(m)) {
                        story_set_diplomatic_state(game, player(m), i2, 3);
                    }
                }
                story_end_queue_push(game, 0x321, 2);
                story_timer_stop(game, 0x1f41);
            }
        }
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m) &&
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188 + player(m) * 2) >= 0 &&
        (at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) == player(m) ||
         at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) == 0)) {
        value4 = story_get_var(m, 0x1f51);
        value5 = story_get_var(m, 0x1f52);
        n5 = at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) == player(m);
        n6 = m.at<int32_t>(0xba13fc);
        if (value4 != 0 || value5 != 0) {
            for (i3 = 1; i3 <= m.at<int32_t>(g_FleetUnitCount); i3++) {
                if (get<int16_t>(game.fleet_unit(i3) + 2) == n6 &&
                    get<int16_t>(game.fleet_unit(i3) + 0) == m.at<int32_t>(g_StoryTrig_ArrivedFleet) &&
                    (i3 == value4 || i3 == value5)) {
                    if (i3 == value4) {
                        story_set_var(m, 0x1f51, 0);
                        n7 = 0x1f40;
                    } else {
                        story_set_var(m, 0x1f52, 0);
                        n7 = 0x1a90;
                    }
                    if (value4 == 0 || value5 == 0 ||
                        get<int16_t>(game.fleet_unit(value4) + 0) != get<int16_t>(game.fleet_unit(value5) + 0)) {
                        if (fleet_text(game, i3).compare(game.keyed.get(5, 0x1f4a)) == 0) {
                            fleet_name(game, i3, default_fleet_name(game));
                            put<uint8_t>(game.fleet(i3) + 0x53,
                                         static_cast<uint8_t>((get<uint8_t>(game.fleet(i3) + 0x53) & 0xf7)));
                        }
                    }
                    value4 = 0;
                    value5 = 0;
                    if (n5 != 0 && story_get_var(m, 0x1f4f) != m.at<int32_t>(g_StoryTrig_ArrivedTarget)) {
                        n8 = story_get_var(m, 0x1f4f) == 0;
                        story_set_var(m, 0x1f4f, m.at<int32_t>(g_StoryTrig_ArrivedTarget));
                        at<int32_t>(m, g_Planet_Population, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) =
                            at<int32_t>(m, g_Planet_Population, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) + n7;
                        story_set_var(m, 0x1f41, 2);
                        story_new_message(game, (n8 != 0) + 0x1f43, 0);
                        story_set_message_param(game, 1, planet_name(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget)));
                        put<int16_t>(game.fleet_unit(i3) + 2, static_cast<int16_t>(m.at<int16_t>(0xba13d4)));
                        planet_add_info_tag(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 0x1f42, true);
                    } else if (n5 != 0) {
                        at<int32_t>(m, g_Planet_Population, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) =
                            at<int32_t>(m, g_Planet_Population, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) + n7;
                        story_set_var(m, 0x1f41, 2);
                        put<int16_t>(game.fleet_unit(i3) + 2, static_cast<int16_t>(m.at<int16_t>(0xba13d4)));
                    } else {
                        story_new_message(game, 0x1f45, 0);
                        story_set_var(m, 0x1f41, 2);
                        story_set_var(m, 0x1f4f, m.at<int32_t>(g_StoryTrig_ArrivedTarget));
                        planet_colonize_if_not_owned(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), player(m), 0xb);
                        place_building_on_planet(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 2, false, 0, -1, -1);
                        place_building_on_planet(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 2, false, 0, -1, -1);
                        place_building_on_planet(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 5, false, 0, -1, -1);
                        place_building_on_planet(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 6, false, 0, -1, -1);
                        place_building_on_planet(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 0x34, false, 0, -1, -1);
                        fleet_remove_unit(game, i3);
                        at<int32_t>(m, g_Planet_Population, m.at<int32_t>(g_StoryTrig_ArrivedTarget) * 0x188) = n7;
                        planet_add_info_tag(game, m.at<int32_t>(g_StoryTrig_ArrivedTarget), 0x1f41, true);
                    }
                }
            }
        }
        if (story_get_var(m, 0x1f51) == 0 && story_get_var(m, 0x1f52) == 0) {
            story_highlight_objective(game, 0x1f4c);
        }
    }
    if (timer_expired(m, 0x1f41)) {
        story_end_queue_push(game, 0x321, 2);
        if (story_get_var(m, 0x1f41) == 1) {
            story_new_message(game, 0x1f47, 0);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f4a, 0)));
            story_set_message_param(game, 2, race_name(game, player(m)));
            story_set_message_param(game, 3, planet_name(game, story_resolve_planet(game, 0x1f4b, 0)));
            if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f4b, 0) * 0x188) == 0x10) {
                story_set_planet_owner(game, story_resolve_planet(game, 0x1f4b, 0), player(m), -1);
                story_set_planet_friendly(game, 0x1f4b, 0);
            }
        } else {
            story_new_message(game, 0x1f49, 0);
            story_set_planet_friendly(game, 0x1f4b, 0);
        }
        story_remove_planet(game, story_resolve_planet(game, 0x1f4a, 0));
        story_highlight_objective(game, 0x1f4b);
        story_update_objective(game, 0x1f4c, {}, 1);
        if (race(m) != 1) {
            story_play_video(game, game.keyed.get(6, 0x1f4c));
        }
    }
    if (timer_expired(m, 0x1f42)) {
        value6 = story_get_var(m, 0x1f51);
        value7 = story_get_var(m, 0x1f52);
        if (value6 != 0 || value7 != 0) {
            if (get<int16_t>(game.fleet_unit(value6) + 2) == 0x7fff) {
                value6 = 0;
                story_set_var(m, 0x1f51, 0);
            }
            if (get<int16_t>(game.fleet_unit(value7) + 2) == 0x7fff) {
                value7 = 0;
                story_set_var(m, 0x1f52, 0);
            }
        }
        if (value6 != 0 || value7 != 0) {
            story_new_message(game, 0x1f4a, 0);
            story_start_timer(game, 0x1f43, 0x1e);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x1f43)) {
        value8 = story_get_var(m, 0x1f51);
        value9 = story_get_var(m, 0x1f52);
        if (value8 != 0 || value9 != 0) {
            if (get<int16_t>(game.fleet_unit(value8) + 2) == 0x7fff) {
                value8 = 0;
                story_set_var(m, 0x1f51, 0);
            }
            if (get<int16_t>(game.fleet_unit(value9) + 2) == 0x7fff) {
                value9 = 0;
                story_set_var(m, 0x1f52, 0);
            }
        }
        if (value8 != 0 || value9 != 0) {
            if (value8 != 0) {
                fleet_remove_unit(game, value8);
            }
            if (value9 != 0) {
                fleet_remove_unit(game, value9);
            }
            story_new_message(game, 0x1f4b, 0);
        }
        story_win_mission(game, 0, true);
    }
}

// 802 (0x61db5e)
void script_802(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, planet = 0, n4 = 0, n5 = 0, i = 0, n6 = 0, n7 = 0, planet2 = 0, planet3 = 0, n8 = 0, i2 = 0,
            planet4 = 0, n9 = 0, n10 = 0, n11 = 0, n12 = 0, n13 = 0, n14 = 0, n15 = 0, fleet = 0, planet5 = 0, i3 = 0, design = 0;
    std::string text;
    n = 0;
    n2 = 0;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x1f54, 0);
        planet = story_resolve_planet(game, 0x1f54, 1);
        if (planet == 0 || at<uint8_t>(m, g_PlanetOwnerIDs, planet * 0x188) != player(m)) {
            planet = 0;
            n4 = 0;
            n5 = 5;
            for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m) &&
                    at<int32_t>(m, g_Planet_BuildingCount, i * 4) > 3) {
                    n6 = at<int32_t>(m, g_Planet_BuildingCount, i * 4);
                    n4 = n4 + n6;
                    if (game.rng.draw(n5, 1, n4) <= n6) {
                        planet = i;
                    }
                }
            }
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, planet, 0x1f54);
        }
        story_fail_objective(game, 0x1f54);
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f54 : 0x233c), 0x78);
        story_set_message_param(game, 1, planet_name(game, planet));
        story_start_timer(game, 0x1f54, 0x5dc);
        story_start_timer(game, 0x1f59, 0x8c);
        planet_set_story_locks(game, -planet, true);
    }
    if ((message_answered(m, 0x1f54, 2)) || (message_answered(m, 0x233c, 2))) {
        enable_spy_mission(game, 0x1f55);
        story_update_objective(game, 0x1f55, {}, 1);
    }
    if ((message_expired(m, 0x1f54)) || (message_expired(m, 0x233c))) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f55 : 0x233d), 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f54, 0)));
        enable_spy_mission(game, 0x1f55);
        story_update_objective(game, 0x1f55, {}, 1);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x1f55) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x1f55) {
        if (is_spy_mission_enabled(game, 0x1f55) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = story_spy_chance(game, 2, 0x32, 0xa, 0xa, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x1f55);
            story_highlight_objective(game, 0x1f55);
            story_update_objective(game, 0x1f56, {}, 1);
            n7 = story_find_nearest_non_campaign_empire(game);
            if (n7 == 0) {
                throw StoryCheckFailed("check");
            }
            story_set_var(m, 0x1f5d, n7);
            planet2 = story_resolve_planet(game, 0x1f55, 0);
            if (planet2 == 0 || at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) != n7) {
                planet2 = story_resolve_planet(game, -n7, 0);
                if (planet2 == 0) {
                    game_assert(0x1b7);
                }
                story_add_planet_id(m, planet2, 0x1f55);
            }
            story_set_var(m, 0x2345, 1);
            story_new_message(game, (race(m) - 2 != 0 ? 0x1f56 : 0x233e), 0);
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
            story_set_message_param(game, 1, planet_name(game, planet2));
            story_fail_objective(game, 0x1f55);
            planet_set_story_locks(game, 0x1f55, true);
            story_start_timer(game, 0x1f56, 0x1e);
        }
    }
    if (trig(m, g_StoryTrig_GroundBattleEnded) &&
        m.at<int32_t>(g_StoryTrig_GroundPlanet) == story_resolve_planet(game, 0x1f55, 0) &&
        story_timer_days_left(game, 0x1f56) != 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f55, 0) * 0x188) == player(m)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f58 : 0x2340), 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f54, 0)));
        planet_remove_info_tag(game, story_resolve_planet(game, 0x1f55, 0), -0x1f55, false);
        story_highlight_objective(game, 0x1f56);
        story_timer_stop(game, 0x1f56);
        story_set_var(m, 0x2345, 1);
        story_set_var(m, 0x1f56, 1);
        if (story_get_var(m, 0x1f57) != 0) {
            story_start_timer(game, 0x1f5d, 0xa);
        } else {
            story_start_timer(game, 0x1f55, 0x15);
        }
    }
    if (timer_expired(m, 0x1f56)) {
        planet_set_story_locks(game, 0x1f55, false);
        planet3 = story_resolve_planet(game, 0x1f55, 0);
        n8 = 0;
        if (story_resolve_planet(game, 0, 1) != 0) {
            for (i2 = 0; i2 < 0x64; i2++) {
                planet4 = story_resolve_planet(game, 0, 0);
                if (n8 != 0) {
                    n9 = ftol(at<float>(m, g_PlanetXCoordinates_Array, planet3 * 0x188) -
                              at<float>(m, g_PlanetXCoordinates_Array, planet4 * 0x188));
                    n10 = ftol(at<float>(m, g_PlanetYCoordinates_Array, planet3 * 0x188) -
                               at<float>(m, g_PlanetYCoordinates_Array, planet4 * 0x188));
                    n11 = ftol(at<float>(m, g_PlanetXCoordinates_Array, planet3 * 0x188) -
                               at<float>(m, g_PlanetXCoordinates_Array, n8 * 0x188));
                    n12 = ftol(at<float>(m, g_PlanetYCoordinates_Array, planet3 * 0x188) -
                               at<float>(m, g_PlanetYCoordinates_Array, n8 * 0x188));
                    n13 = ftol(std::sqrt(static_cast<double>(n11 * n11 + n12 * n12)));
                    if (ftol(std::sqrt(static_cast<double>(n9 * n9 + n10 * n10))) <= n13) {
                        goto L61e791;
                    }
                }
                n8 = planet4;
            L61e791:;
            }
            n14 = ftol(at<float>(m, g_PlanetXCoordinates_Array, planet3 * 0x188) -
                       at<float>(m, g_PlanetXCoordinates_Array, n8 * 0x188));
            n15 = ftol(at<float>(m, g_PlanetYCoordinates_Array, planet3 * 0x188) -
                       at<float>(m, g_PlanetYCoordinates_Array, n8 * 0x188));
            if (ftol(std::sqrt(static_cast<double>(n14 * n14 + n15 * n15))) < 0xc8) {
                story_set_var(m, 0x1f5c, 1);
            } else {
                story_add_planet_id(m, n8, 0x1f56);
            }
        } else {
            story_set_var(m, 0x1f5c, 1);
        }
        story_set_var(m, 0x1f59, 1);
        text = game.keyed.get(5, 0x1f54);
        story_new_fleet(game, text, story_get_var(m, 0x1f5d), 0x1f54, 0.05f, -planet3, 1);
        story_add_ships(game, 0x1f54, 3, 3);
        planet_remove_info_tag(game, story_resolve_planet(game, 0x1f55, 0), -0x1f55, false);
        story_fleet_bit(game, 0x1f54, 0x53, 1, true);
        if (story_get_var(m, 0x1f5c) != 0) {
            story_fleet_leave(game, 0x1f54);
        } else {
            story_fleet_go_to_planet(game, 0x1f54, 0x1f56);
        }
    }
    if ((trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
         m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x1f54 &&
         story_resolve_planet(game, 0x1f56, 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget)) ||
        (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x10 &&
         m.at<int32_t>(g_StorySpecial_Data1) == 0x1f54)) {
        story_highlight_objective(game, 0x1f56);
        if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1) {
            story_delete_fleet(game, 0x1f54);
        }
        story_set_var(m, 0x1f56, 1);
        if (story_get_var(m, 0x1f57) != 0) {
            n = 1;
        } else if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f54, 0) * 0x188) == player(m)) {
            story_new_message(game, (race(m) - 2 != 0 ? 0x1f57 : 0x233f), 0);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f54, 0)));
        }
    }
    if (story_battle_started_with(game, 0x1f54) && story_battle_started_empire(game, player(m))) {
        m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
        m.at<int32_t>(g_StoryBattle_NoPlayerRetreat) = 1;
    }
    if (story_space_battle_lost(game, 0x1f54) && space_battle_ended_empire(m, player(m)) != 0) {
        fleet = story_resolve_fleet(game, 0x1f54, 1);
        if (fleet != 0) {
            fleet_delete(game, fleet);
        }
        story_set_var(m, 0x1f56, 1);
        story_highlight_objective(game, 0x1f56);
        if (story_get_var(m, 0x1f57) != 0) {
            story_start_timer(game, 0x1f5d, 0xa);
        } else {
            story_start_timer(game, 0x1f55, 0x15);
        }
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f58 : 0x2340), 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f54, 0)));
    }
    if (story_space_battle_ended(m, 0x1f54) && story_resolve_fleet(game, 0x1f54, 1) != 0) {
        if (story_get_var(m, 0x1f5c) != 0) {
            story_fleet_leave(game, 0x1f54);
        } else {
            story_fleet_go_to_planet(game, 0x1f54, 0x1f56);
        }
    }
    if (timer_expired(m, 0x1f55)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f5c : 0x2344), 0);
        n2 = 1;
        story_update_objective(game, 0x1f57, {}, 1);
        story_set_var(m, 0x1f54, 1);
        m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) + 0x19;
        research_set_status(game, 0xb7, 3, player(m));
        story_set_message_param(game, 1, text_at(m, 0x98f284));
    }
    if (((story_is_special_event(game, 0xd, player(m), 0, 0) && m.at<int32_t>(g_StorySpecial_Data2) == 0xb7) ||
         trig(m, g_StoryTrig_DailyTick)) &&
        at<uint8_t>(m, 0x98f2c9, player(m)) == 5 && story_get_var(m, 0x1f5a) == 0) {
        story_highlight_objective(game, 0x1f57);
        story_start_timer(game, 0x1f57, 0xf);
        story_timer_stop(game, 0x1f54);
        story_new_message(game, (race(m) - 2 != 0 ? 0x2020 : 0x2408), 0);
        story_set_var(m, 0x1f5a, 1);
    }
    if (timer_expired(m, 0x1f57)) {
        planet_set_story_locks(game, 0x1f54, false);
        story_new_message(game, (race(m) - 2 != 0 ? 0x1f5d : 0x2345), 0);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x1f54, 0)));
        planet_adjust_morale_penalty(game, story_resolve_planet(game, 0x1f54, 0), 0x14);
        n = 1;
    }
    if (timer_expired(m, 0x1f54)) {
        story_highlight_objective(game, 0x1f56);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f54, 0) * 0x188) == player(m)) {
            empire_morale_penalty(m, -0xf);
        }
        story_set_planet_grass_map(game, story_resolve_planet(game, 0x1f54, 0));
        planet_set_story_locks(game, 0x1f54, false);
        story_set_var(m, 0x1f57, 1);
        if (story_get_var(m, 0x1f56) == 0 &&
            (story_resolve_fleet(game, 0x1f59, 0) == 0 || story_resolve_fleet(game, 0x1f54, 0) != 0)) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f54, 0) * 0x188) == player(m)) {
                story_new_message(game, (race(m) - 2 != 0 ? 0x2024 : 0x240c), 0);
            }
            story_play_video(game, game.keyed.get(6, 0x2024));
            story_end_queue_push(game, 0x322, 2);
            story_set_var(m, 0x1f58, 1);
            story_start_timer(game, 0x1f5a, 0x168);
        } else {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f54, 0) * 0x188) == player(m)) {
                story_new_message(game, (race(m) - 2 != 0 ? 0x2023 : 0x240b), 0);
            }
            story_play_video(game, game.keyed.get(6, 0x2023));
            n = 1;
        }
    }
    if (timer_expired(m, 0x1f59)) {
        planet5 = story_resolve_planet(game, 0x1f54, 0);
        for (i3 = 1; i3 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet5 * 4); i3++) {
            if (get<uint8_t>(building(game, planet5, i3) + 0) != 0 && game.rng.draw(5, 0, 1) != 0) {
                put<int32_t>(
                    building(game, planet5, i3) + 4,
                    get<int32_t>(building(game, planet5, i3) + 4) +
                        game.rng.draw(
                            5, 1,
                            at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i3) + 0) * 0x24) - 1));
                if (get<int32_t>(building(game, planet5, i3) + 4) >
                    at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i3) + 0) * 0x24) - 1) {
                    put<int32_t>(building(game, planet5, i3) + 4,
                                 at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i3) + 0) * 0x24) -
                                     1);
                }
            }
        }
        story_trigger_earthquake(game, planet5);
    }
    if (timer_expired(m, 0x1f5a) && story_get_var(m, 0x2345) == 0) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x1f5d)) {
        story_new_message(game, (race(m) - 2 != 0 ? 0x2022 : 0x240a), 0);
        story_set_var(m, 0x1f54, 1);
        m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) + 0x19;
        n = 1;
    }
    if (n != 0) {
        if (story_get_var(m, 0x1f58) == 0) {
            story_end_queue_push(game, 0x322, 2);
        }
        story_win_mission(game, 0, true);
    }
    if (n2 != 0) {
        design = story_get_or_add_race_design(game, player(m), 0x1f5d, 3);
        put<int32_t>(unit_design(game, player(m), design) + 0x24, get<int32_t>(unit_design(game, player(m), design) + 0x24) / 2);
    }
}

// 804 (0x61f70f)
void script_804(Game& game)
{
    auto& m = game.mem;
    std::string text, text2;
    int32_t n = 0, planet = 0, fleet = 0, planet2 = 0, i = 0, planet3 = 0, fleet2 = 0, planet4 = 0, i2 = 0, planet5 = 0;
    if (story_just_started(game, 0)) {
        text = game.keyed.get(5, 0x1f68);
        story_new_fleet(game, text, 0xa, 0x1f68, 0.06f, -story_resolve_planet(game, 0x1f68, 0), 5);
        text2 = game.keyed.get(5, 0x1f69);
        story_new_fleet(game, text2, 0xa, 0x1f69, 0.06f, -story_resolve_planet(game, 0x1f69, 0), 5);
        story_add_ships(game, 0x1f69, 3, 1);
        story_add_ships(game, 0x1f69, 3, 1);
        story_fleet_to_planet(game, 0x1f68, -player(m));
        story_fleet_to_planet(game, 0x1f69, -player(m));
        story_fill_planet_from_txt(game, 0x1f68);
        story_place_starting_buildings(game, 0x1f68);
        story_fill_planet_from_txt(game, 0x1f69);
        story_place_starting_buildings(game, 0x1f69);
        story_fill_planet_from_txt(game, 0x1f6a);
        story_place_starting_buildings(game, 0x1f6a);
        story_start_timer(game, 0x1f6c, 0x64);
        story_start_timer(game, 0x1f6d, 0x1f4);
        story_start_timer(game, 0x1f6e, 0x15e);
        story_start_timer(game, 0x1f71, 3);
        story_update_objective(game, 0x1f69, {}, 1);
        if (m.at<int32_t>(g_Difficulty) == 1) {
            at<int16_t>(m, g_Empire_PlanetKnowledge_Map, story_resolve_planet(game, 0x1f68, 0) * 0x188 + player(m) * 2) = 1;
        }
    }
    if ((timer_expired(m, 0x1f6c)) || (timer_expired(m, 0x1f6d)) || (timer_expired(m, 0x1f6e))) {
        n = m.at<int32_t>(g_StoryTrig_TimerID) - 4;
        planet = story_resolve_planet(game, n, 0);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet * 0x188) == 0xa) {
            fleet = story_new_fleet(game, text_at(m, 0xba43d4), 0xa, game.rng.draw(5, 0x1f6a, 0x1f6c), 0.05f, 2, planet);
            put<int16_t>(game.fleet(fleet) + 0x16, 0x1f71);
            planet2 = story_resolve_planet(game, -player(m), 0);
            if (planet2 != 0) {
                fleet_set_order(game, fleet, 2, 1, order_arg(static_cast<double>(planet2)), 0);
            }
            story_start_timer(game, n + 4, 0x3e8);
        }
    }
    if (timer_expired(m, 0x1f71)) {
        story_start_timer(game, 0x1f71, 3);
        for (i = 0; i < 3; i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, i + 0x1f68, 0) * 0x188) == 0xa) {
                story_tag_fleets_at_planet(game, i + 0x1f68, 0x1f71);
            }
        }
        story_gather_fleets_into(game, 0x1f71);
        for (i = 1; i <= m.at<int32_t>(g_FleetCount); i++) {
            if (get<int16_t>(game.fleet(i) + 0x16) == 0x1f71 && get<uint8_t>(game.fleet(i) + 0x15) == 0xa &&
                get<int16_t>(game.fleet(i) + 0x40) == 0) {
                if (get<int32_t>(game.fleet(i) + 0x5c) != 0) {
                    planet3 = story_resolve_planet(game, -player(m), 0);
                    if (planet3 != 0) {
                        fleet_set_order(game, i, 2, 1, order_arg(static_cast<double>(planet3)), 0);
                    }
                } else {
                    fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(i) + 0x30)),
                                                      ftol(get<float>(game.fleet(i) + 0x34)), player(m));
                    if (fleet2 != 0) {
                        fleet_set_order(game, i, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
                    }
                }
            }
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0) && story_get_var(m, 0x1f71) == 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f68, 0) * 0x188) != 0xa &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f69, 0) * 0x188) != 0xa &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f6a, 0) * 0x188) != 0xa) {
        story_end_queue_push(game, 0x324, 2);
        story_highlight_objective(game, 0x1f69);
        planet4 = story_resolve_planet(game, 0x1f68, 0);
        for (i2 = 0x1f68; i2 < 0x1f6b; i2++) {
            planet5 = story_resolve_planet(game, i2, 0);
            if (planet5 == m.at<int32_t>(g_StoryTrig_GroundPlanet)) {
                planet4 = planet5;
            }
        }
        story_add_planet_id(m, planet4, 0x1f6c);
        story_set_var(m, 0x1f71, 1);
    }
}

// 805 (0x61ffb6)
void script_805(Game& game)
{
    if (story_just_started(game, 0)) {
        story_win_mission(game, 0, true);
    }
}

// 808 (0x621beb)
void script_808(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, value = 0, n = 0, i = 0, planet2 = 0, i2 = 0, planet3 = 0, n2 = 0, n3 = 0, n4 = 0, i3 = 0, n5 = 0, n6 = 0,
            n7 = 0, planet4 = 0, value2 = 0, planet5 = 0, n8 = 0, n9 = 0, i6 = 0, n10 = 0, n11 = 0, value3 = 0, value4 = 0,
            planet6 = 0, planet7 = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, 0x1f90, 0);
        value = story_get_var(m, 0x1458);
        if (planet == 0) {
            story_add_planet_id(m, story_resolve_planet(game, -value, 0), 0x1f90);
        }
        story_fail_objective(game, 0x1f90);
        planet_set_story_locks(game, 0x1f90, true);
        story_start_timer(game, 0x1f90, 0x99);
        story_start_timer(game, 0x1f91, 0x2aa);
        story_update_objective(game, 0x1f91, {race_name(game, value), planet_name(game, story_resolve_planet(game, 0x1f90, 0))},
                               1);
        increment_empire_statistic(game, value, -1);
        n = planet;
        for (i = 1; i <= m.at<int32_t>(g_TankStackCount); i++) {
            if (at<int16_t>(m, g_TankStacks_Owner, i * 8) == -n && at<int16_t>(m, g_TankStacks_Design, i * 8) != 0x7fff) {
                tanks_delete(game, -n, at<int16_t>(m, g_TankStacks_Design, i * 8), at<int32_t>(m, g_TankStacks_Count, i * 8));
            }
        }
        story_fill_planet_from_txt(game, 0x1f90);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        planet2 = story_resolve_planet(game, 0x1f90, 0);
        if (planet2 != 0 && at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) != player(m)) {
            for (i2 = 1; i2 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet2 * 4); i2++) {
                if (get<uint8_t>(building(game, planet2, i2) + 0) >= 0x20 &&
                    get<uint8_t>(building(game, planet2, i2) + 0) <= 0x23) {
                    remove_building_from_planet(game, planet2, i2);
                }
            }
        }
    }
    if (timer_expired(m, 0x1f90)) {
        story_set_var(m, 0x1f90, 1);
        if (story_get_var(m, 0x1900) == 1) {
            story_start_timer(game, 0x1f98, 0x14);
        }
    }
    if (story_ground_battle_started_at(game, 0, 0x1f90)) {
        planet3 = story_resolve_planet(game, 0x1f90, 0);
        n2 = planet3;
        m.at<int32_t>(g_Temp_SelectedID_or_InvalidID) = planet3;
        m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
        n3 = 0;
        n4 = 0;
        for (i3 = 1; i3 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, n2 * 4); i3++) {
            if (get<uint8_t>(building(game, n2, i3) + 0) > 0) {
                if (get<uint8_t>(building(game, n2, i3) + 0) >= 0x1c && get<uint8_t>(building(game, n2, i3) + 0) <= 0x1f) {
                    remove_building_from_planet(game, n2, i3);
                } else {
                    n5 = at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, n2, i3) + 0) * 0x24);
                    if (get<uint8_t>(building(game, n2, i3) + 0) >= 0xe && get<uint8_t>(building(game, n2, i3) + 0) <= 0x10) {
                        n6 = n5;
                        n4 = n4 + n6;
                    } else {
                        n6 = n5 - get<int32_t>(building(game, n2, i3) + 4);
                    }
                    n3 = n3 + n6;
                }
            }
        }
        story_set_var(m, 0x1f93, n3);
        story_set_var(m, 0x1f94, n4);
        if (story_get_var(m, 0x1f90) != 0) {
            add_unit_to_fleet(game, -planet3, 1, 0xa);
        }
        for (GroundUnit* unit : ground_groups(game, planet3)) {
            if (unit != nullptr && unit->get<int32_t>(0x194) != player(m) && game.rng.draw(5, 0, 1) != 0) {
                unit->set(0x188, unit->get<uint32_t>(0x188) | 4);
            }
        }
    }
    n7 = 0;
    if (story_ground_battle_ended_at(game, 0, 0x1f90)) {
        planet4 = story_resolve_planet(game, 0x1f90, 0);
        for (GroundUnit* unit : ground_groups(game, planet4)) {
            if (unit != nullptr) {
                unit->set(0x188, unit->get<uint32_t>(0x188) & ~4u);
                unit->set(0x188, unit->get<uint32_t>(0x188) & 0xfffff6ffu);
            }
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0x1f90)) {
        m.at<int32_t>(g_Temp_SelectedID_or_InvalidID) = 0;
    }
    if (story_ground_battle_ended_at(game, 0, 0x1f90)) {
        story_highlight_objective(game, 0x1f91);
        value2 = story_get_var(m, 0x1458);
        planet5 = story_resolve_planet(game, 0x1f90, 0);
        story_set_planet_owner(game, planet5, value2, -1);
        m.at<int32_t>(g_Temp_SelectedID_or_InvalidID) = 0;
        n8 = 0;
        n9 = 0;
        for (i6 = 1; i6 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet5 * 4); i6++) {
            if (get<uint8_t>(building(game, planet5, i6) + 0) > 0) {
                n10 = at<int32_t>(m, g_BuildingType_HitPoints, get<uint8_t>(building(game, planet5, i6) + 0) * 0x24);
                if (get<uint8_t>(building(game, planet5, i6) + 0) >= 0xe &&
                    get<uint8_t>(building(game, planet5, i6) + 0) <= 0x10) {
                    n11 = n10;
                    n9 = n9 + n11;
                } else {
                    n11 = n10 - get<int32_t>(building(game, planet5, i6) + 4);
                }
                n8 = n8 + n11;
            }
        }
        value3 = story_get_var(m, 0x1f93);
        value4 = story_get_var(m, 0x1f94);
        if (n9 <= 0) {
            n7 = 1;
            if (n8 <= 0 || (value3 * 4 - value4 * 8) / 5 > n8) {
                n7 = 2;
            }
        }
    }
    if (timer_expired(m, 0x1f91)) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x1458), -0x10);
        if (story_get_var(m, 0x1f99) != 0) {
            story_new_message(game, 0x1f93, 0);
            story_message_sender(m, story_get_var(m, 0x1458));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
        }
        story_win_mission(game, 0, true);
    }
    if (n7 != 0) {
        if (n7 == 2) {
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x1458), -2);
            story_new_message(game, 0x1f92, 0);
            story_message_sender(m, story_get_var(m, 0x1458));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_var(m, 0x2152, 2);
            story_set_var(m, 0x1f92, 0);
        } else {
            story_set_diplomatic_state(game, player(m), story_get_var(m, 0x1458), 0x19);
            if (diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x1458)) != 0) {
                diplomacy_set_peace(game, player(m), story_get_var(m, 0x1458));
            }
            story_new_message(game, 0x1f91, 0);
            story_message_sender(m, story_get_var(m, 0x1458));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            planet6 = story_resolve_planet(game, 0x1f90, 0);
            planet7 = get_nearest_object(
                game, ftol(at<float>(m, g_PlanetXCoordinates_Array, story_resolve_planet(game, 0x1f90, 0) * 0x188)),
                ftol(at<float>(m, g_PlanetYCoordinates_Array, planet6 * 0x188)), player(m));
            if (planet7 != 0) {
                story_set_message_param(game, 2, planet_name(game, planet7));
                add_unit_to_fleet(game, -planet7,
                                  story_get_or_add_race_design(game, at<uint8_t>(m, g_PlanetOwnerIDs, planet7 * 0x188), 0x322, 3),
                                  3);
            } else {
                story_set_message_param(game, 2, std::string("--"));
            }
            story_set_var(m, 0x2152, 3);
            story_set_var(m, 0x1f92, 1);
        }
        story_timer_stop(game, 0x1f91);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x1f98)) {
        story_new_message(game, 0x1f98, 0);
    }
}

// 809 (0x622a7e)
void script_809(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, planet2 = 0, planet3 = 0, fleet = 0, planet4 = 0, i = 0;
    float n = 0, n2 = 0;
    std::string text, text2, text3;
    if (story_just_started(game, 0)) {
        fail_empire_missions(game);
        story_place_starting_buildings(game, 0x1f9b);
        story_place_starting_buildings(game, 0x1f9c);
        story_place_starting_buildings(game, 0x1f9d);
        story_fill_planet_from_txt(game, 0x1f9b);
        story_fill_planet_from_txt(game, 0x1f9c);
        story_fill_planet_from_txt(game, 0x1f9d);
        story_update_objective(game, 0x1f9b, {}, 1);
        planet = story_resolve_planet(game, 0x1f9b, 0);
        planet2 = get_nearest_object(
            game, ftol(at<float>(m, g_PlanetXCoordinates_Array, story_resolve_planet(game, 0x1f9b, 0) * 0x188)),
            ftol(at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188)), player(m));
        if (planet2 == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, planet2, 0x1fa3);
        planet3 = story_resolve_planet(game, 0x1f9b, 0);
        point_on_line(n, n2, at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188),
                      at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188),
                      at<float>(m, g_PlanetXCoordinates_Array, story_resolve_planet(game, 0x1f9b, 0) * 0x188),
                      at<float>(m, g_PlanetYCoordinates_Array, planet3 * 0x188), 25.0f);
        story_create_fleet(game, game.keyed.get(5, 0x1f9b), 0xd, 0x1f9b, ftol(n), ftol(n2), 0.05f);
        story_add_ships(game, 0x1f9b, 0x2d, 1);
        story_start_timer(game, 0x1fa3, 5);
        text = game.keyed.get(5, 0x1f9c);
        story_new_fleet(game, text, 0xd, 0x1f9c, 0.0f, 2, story_resolve_planet(game, 0x1f9b, 0));
        text2 = game.keyed.get(5, 0x1f9d);
        story_new_fleet(game, text2, 0xd, 0x1f9d, 0.0f, 2, story_resolve_planet(game, 0x1f9c, 0));
        text3 = game.keyed.get(5, 0x1f9e);
        story_new_fleet(game, text3, 0xd, 0x1f9e, 0.0f, 2, story_resolve_planet(game, 0x1f9d, 0));
    }
    if (timer_expired(m, 0x1fa3)) {
        fleet = story_resolve_fleet(game, 0x1f9b, 1);
        planet4 = story_resolve_planet(game, 0x1fa3, 0);
        if (fleet != 0) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, planet4 * 0x188) != player(m)) {
                story_fleet_leave(game, 0x1f9b);
            } else {
                if (at<int32_t>(m, g_Planet_Population, planet4 * 0x188) > 0x3e8) {
                    at<int32_t>(m, g_Planet_Population, planet4 * 0x188) =
                        at<int32_t>(m, g_Planet_Population, planet4 * 0x188) - story_pick_by_difficulty(m, 0xa, 0x1e, 0x1e, 0x32);
                }
                story_start_timer(game, 0x1fa3, 5);
            }
        }
    }
    if (story_battle_started_empire(game, 0xd)) {
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
    }
    if (story_space_battle_ended(m, 0x1f9b) && story_resolve_fleet(game, 0x1f9b, 0) == 0) {
        story_highlight_objective(game, 0x1f9b);
        if (story_get_var(m, 0x1f9b) == 0) {
            story_start_timer(game, 0x1f9a, 6);
            story_set_var(m, 0x1f9b, 1);
        }
    }
    if (timer_expired(m, 0x1f9a)) {
        story_new_message(game, 0x1f9a, 0);
        story_start_timer(game, 0x1f9b, 0x1e);
    }
    if (timer_expired(m, 0x1f9b)) {
        story_new_message(game, 0x1f9c, 0);
        story_update_objective(game, 0x1f9c, {}, 1);
    }
    if (story_ground_battle_ended_at(game, 0, 0)) {
        for (i = 0; i < 4 && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, i + 0x1f9b, 0) * 0x188) != 0xd; i++) {
        }
        if (i >= 4) {
            story_win_mission(game, 0, true);
        }
    }
}

// 810 (0x62320d)
void script_810(Game& game)
{
    auto& m = game.mem;
    int32_t value = 0, value2 = 0;
    if (story_just_started(game, 0)) {
        value = story_get_var(m, 0x1fad);
        if (value == 0) {
            value = empire_pick_random_at_peace(game, 5, 0);
            story_set_var(m, 0x1fad, value);
        }
        if (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + value) == 0) {
            discover_empire(game, value);
        }
        story_new_message(game, 0x19c9, 0);
        story_message_sender(m, story_get_var(m, 0x1fad));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1fad)));
        story_set_message_param(game, 2, text_at(m, player(m) * 0xb + 0x990c28));
        story_set_message_param(game, 3, race_name(game, player(m)));
        increment_empire_statistic(game, story_get_var(m, 0x1fad), -1);
    }
    if ((message_answered(m, 0x19c9, 2)) || (message_answered(m, 0x1a90, 2))) {
        story_update_objective(game, 0x1fa5, {race_name(game, story_get_var(m, 0x1fad))}, 1);
        story_set_var(m, 0x1fa4, 1);
        m.at<int32_t>(g_Story_LabShareEmpire) = story_get_var(m, 0x1fad);
        story_start_timer(game, 0x177b, 0x32);
        story_start_timer(game, 0x19ca, 0x168);
    }
    if ((message_answered(m, 0x19c9, 3)) || (message_answered(m, 0x1a90, 3)) || (message_expired(m, 0x19c9)) ||
        (message_expired(m, 0x1a90))) {
        story_set_var(m, 0x1fa5, 1);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x177b) && story_get_var(m, 0x1a2c) == 1) {
        story_new_message(game, 0x1a2d, 0x64);
        story_message_sender(m, player(m));
        story_start_timer(game, 0x177b, 0x32);
        story_set_var(m, 0x1a2d, 1);
        story_set_var(m, 0x1a2c, 0);
    }
    if (message_answered(m, 0x1a2d, 2)) {
        story_start_timer(game, 0x1a2d, 0x64);
    }
    if (timer_expired(m, 0x177b) && story_get_var(m, 0x1a2c) == 0) {
        value2 = story_get_var(m, 0x1fad);
        if (diplomacy_is_below_peace(m, player(m), value2) == 0) {
            story_start_timer(game, 0x177b, 0x32);
        } else {
            if (story_get_var(m, 0x1a2d) == 0) {
                story_new_message(game, 0x177b, 0);
                story_message_sender(m, value2);
                story_set_message_param(game, 1, race_name(game, value2));
            } else {
                story_new_message(game, 0x1a37, 0);
                story_message_sender(m, value2);
                story_set_message_param(game, 1, race_name(game, value2));
                story_set_var(m, 0x1fa6, 1);
            }
            story_set_var(m, 0x1fa4, 0);
            m.at<int32_t>(g_Story_LabShareEmpire) = 0;
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        if (at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x1fad)) == 0) {
            throw StoryCheckFailed("check");
        }
    }
    if (timer_expired(m, 0x19ca)) {
        story_new_message(game, 0x19ca, 0);
        story_message_sender(m, m.at<int32_t>(g_Story_LabShareEmpire));
        story_set_message_param(game, 1, race_name(game, m.at<int32_t>(g_Story_LabShareEmpire)));
        story_set_var(m, 0x1fa4, 0);
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
        story_highlight_objective(game, 0x1fa5);
    }
    if ((message_answered(m, 0x19ca, 2)) || (message_answered(m, 0x1a92, 2))) {
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x19ca, 3)) || (message_answered(m, 0x1a92, 3))) {
        story_win_mission(game, 0, true);
    }
    if ((message_expired(m, 0x19ca)) || (message_expired(m, 0x1a92))) {
        story_new_message(game, 0x19cb, 0);
        story_message_sender(m, story_get_var(m, 0x1fad));
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x1a2d)) {
        if (game.rng.draw(5, 1, 2) == 1) {
            story_new_message(game, 0x1a2e, 0x3c);
        } else {
            story_new_message(game, 0x1a2f, 0x3c);
        }
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1fad)));
        story_message_sender(m, player(m));
    }
    if ((message_answered(m, 0x1a2e, 2)) || (message_answered(m, 0x1a2f, 2))) {
        story_start_timer(game, 0x1a31, 0xa);
    }
    if (timer_expired(m, 0x1a31)) {
        story_new_message(game, 0x1a35, 0);
        story_message_sender(m, story_get_var(m, 0x1fad));
        diplomacy_set_war(game, player(m), story_get_var(m, 0x1fad));
        story_set_var(m, 0x1fa6, 1);
        story_win_mission(game, 0, true);
    }
}

// 811 (0x623e14)
void script_811(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x1fae, 0x1e);
    }
    if (timer_expired(m, 0x1fae)) {
        story_win_mission(game, 0, true);
    }
}

// 813 (0x623ee1)
void script_813(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x1fc3, 0x168);
        market_set_story_discount(game, 1);
    }
    if (timer_expired(m, 0x1fc3)) {
        market_set_story_discount(game, 0);
        story_new_message(game, 0x1fc3, 0);
        story_win_mission(game, 0, true);
    }
}

// 814 (0x623fc7)
void script_814(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, planet2 = 0, planet3 = 0, n = 0, n2 = 0, i = 0, n3 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, 0x1fcc, 0);
        if (planet == 0) {
            game_assert(0x80a);
        }
        story_set_planet_owner(game, planet, 0xa, -1);
        story_start_timer(game, 0x1fcc, 0x2d0);
        story_fill_planet_from_txt(game, 0x1fcc);
        story_place_starting_buildings(game, 0x1fcc);
        story_update_objective(game, 0x1fcd, {planet_name(game, planet)}, 1);
        story_fail_objective(game, 0x1fcc);
    }
    if (timer_expired(m, 0x1fcc)) {
        story_win_mission(game, 0, true);
    }
    if (story_ground_battle_started_at(game, 0, 0x1fcc)) {
        planet2 = story_resolve_planet(game, 0x1fcc, 0);
        at<int32_t>(m, g_PlanetSelfDestructTimer_Base, planet2 * 0x8ec) = 0xbb8;
        m.at<int32_t>(0xba1400) = planet2;
    }
    if (story_ground_battle_ended_at(game, 0, 0x1fcc)) {
        planet3 = story_resolve_planet(game, 0x1fcc, 0);
        at<int32_t>(m, g_PlanetSelfDestructTimer_Base, planet3 * 0x8ec) = -1;
        n = at<uint8_t>(m, g_PlanetOwnerIDs, planet3 * 0x188) != player(m);
        n2 = 1;
        for (i = 1; i <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, planet3 * 4); i++) {
            if (get<uint8_t>(building(game, planet3, i) + 0) == 0x2b &&
                static_cast<int16_t>(get<int16_t>(building(game, planet3, i) + 8)) == 0) {
                n2 = 0;
            }
        }
        if (n == 0 && n2 == 0) {
            planet_remove_info_tag(game, planet3, -0x1fcc, false);
            story_new_message(game, 0x1fcc, 0);
            story_timer_stop(game, 0x1fcc);
            story_highlight_objective(game, 0x1fcd);
        }
        if (n == 0 && n2 != 0) {
            story_new_message(game, 0x1fcd, 0);
            story_win_mission(game, 0, true);
        }
        if (n != 0 && n2 == 0) {
            story_new_message(game, 0x1fce, 0);
        }
        if (n != 0 && n2 != 0) {
            story_new_message(game, 0x1fcd, 0);
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_MessageStep) && m.at<int32_t>(g_StoryTrig_MessageID) == 0x1fcc && m.at<int32_t>(0xba13f0) != 0) {
        story_disable_answer(m, 2);
    }
    if (message_answered(m, 0x1fcc, 2)) {
        m.at<int32_t>(0xba13f4) = 1;
        story_set_diplomatic_state(game, player(m), 9, 0x64);
        m.at<int32_t>(0xba13f0) = 1;
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x1fcc, 3)) || (message_expired(m, 0x1fcc))) {
        market_set_story_discount(game, 1);
        story_set_diplomatic_state(game, player(m), 9, 0x50);
    }
    if (message_answered(m, 0x1fcc, 4)) {
        player_money(game, 500000.0);
        story_set_diplomatic_state(game, player(m), 9, 0x5a);
        story_update_objective(game, 0x1fcc, {}, 1);
        story_start_timer(game, 0x1fcd, 0x1e);
    }
    if (timer_expired(m, 0x1fcd)) {
        text = std::string();
        n3 = game.rng.draw(5, 0x64, 0xc8) * 0x64;
        text = text_format(game.keyed.get(5, 0x1fcc), n3);
        show_notification(game, text, 1, false, false);
        player_money(game, static_cast<double>(n3));
        story_start_timer(game, 0x1fcd, 0x1e);
    }
}

// 815 (0x62475f)
void script_815(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, planet2 = 0, planet3 = 0, i = 0;
    float n = 0, n2 = 0;
    if (story_just_started(game, 0)) {
        story_update_objective(game, 0x1fd7, {}, 1);
        m.at<uint8_t>(g_Story_TriangleActive) = 1;
        story_set_var(m, 0x1fde, 1);
        if (race(m) == 3) {
            m.at<int32_t>(g_Story_TriangleRed) = 1;
        } else {
            m.at<int32_t>(g_Story_TriangleRed) = 0;
        }
        planet = story_resolve_planet(game, 0x1fd6, 1);
        planet2 = story_resolve_planet(game, 0x1fd7, 1);
        planet3 = story_resolve_planet(game, 0x1fd8, 1);
        if (planet == 0 || planet2 == 0 || planet3 == 0) {
            game_assert(0x8ec);
        }
        story_set_planet_owner(game, planet, 0xc, -1);
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet * 0x188 + player(m) * 2) = -1;
        story_set_planet_owner(game, planet2, 0xc, -1);
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet2 * 0x188 + player(m) * 2) = -1;
        story_set_planet_owner(game, planet3, 0xc, -1);
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, planet3 * 0x188 + player(m) * 2) = -1;
        story_fill_planet_from_txt(game, 0x1fd6);
        story_fill_planet_from_txt(game, 0x1fd7);
        story_fill_planet_from_txt(game, 0x1fd8);
        m.at<int32_t>(g_Story_TriangleX) = at<int32_t>(m, g_PlanetXCoordinates_Array, planet * 0x188);
        m.at<int32_t>(g_Story_TriangleY) = at<int32_t>(m, g_PlanetYCoordinates_Array, planet * 0x188);
        m.at<int32_t>(g_Story_TriangleX1) = at<int32_t>(m, g_PlanetXCoordinates_Array, planet2 * 0x188);
        m.at<int32_t>(g_Story_TriangleY1) = at<int32_t>(m, g_PlanetYCoordinates_Array, planet2 * 0x188);
        m.at<int32_t>(g_Story_TriangleX2) = at<int32_t>(m, g_PlanetXCoordinates_Array, planet3 * 0x188);
        m.at<int32_t>(g_Story_TriangleY2) = at<int32_t>(m, g_PlanetYCoordinates_Array, planet3 * 0x188);
        n = (m.at<float>(g_Story_TriangleX) + m.at<float>(g_Story_TriangleX1) + m.at<float>(g_Story_TriangleX2)) / 3.0;
        n2 = (m.at<float>(g_Story_TriangleY) + m.at<float>(g_Story_TriangleY1) + m.at<float>(g_Story_TriangleY2)) / 3.0;
        m.at<float>(g_Story_TriangleX) = static_cast<float>((m.at<float>(g_Story_TriangleX) * 8.0f + (n + n)) / 10.0);
        m.at<float>(g_Story_TriangleX1) = static_cast<float>((m.at<float>(g_Story_TriangleX1) * 8.0f + (n + n)) / 10.0);
        m.at<float>(g_Story_TriangleX2) = static_cast<float>((m.at<float>(g_Story_TriangleX2) * 8.0f + (n + n)) / 10.0);
        m.at<float>(g_Story_TriangleY) = static_cast<float>((m.at<float>(g_Story_TriangleY) * 8.0f + (n2 + n2)) / 10.0);
        m.at<float>(g_Story_TriangleY1) = static_cast<float>((m.at<float>(g_Story_TriangleY1) * 8.0f + (n2 + n2)) / 10.0);
        m.at<float>(g_Story_TriangleY2) = static_cast<float>((m.at<float>(g_Story_TriangleY2) * 8.0f + (n2 + n2)) / 10.0);
    }
    if (trig(m, g_StoryTrig_DailyTick) && m.at<uint8_t>(g_Story_TriangleActive) != 0 && story_get_var(m, 0x1fde) != 0) {
        story_resolve_planet(game, 0x1fd6, 0);
        story_resolve_planet(game, 0x1fd7, 0);
        story_resolve_planet(game, 0x1fd8, 0);
        for (i = 1; i <= m.at<int32_t>(g_FleetCount); i++) {
            if (get<uint8_t>(game.fleet(i) + 0x15) != 0xff &&
                point_in_triangle(m.at<float>(g_Story_TriangleX), m.at<float>(g_Story_TriangleY), m.at<float>(g_Story_TriangleX1),
                                  m.at<float>(g_Story_TriangleY1), m.at<float>(g_Story_TriangleX2),
                                  m.at<float>(g_Story_TriangleY2), get<float>(game.fleet(i) + 0x30),
                                  get<float>(game.fleet(i) + 0x34)) != 0) {
                if (get<uint8_t>(game.fleet(i) + 0x15) == player(m) && story_get_var(m, 0x1fdf) != 1) {
                    if (story_get_var(m, 0x1fd6) == 1) {
                        story_start_timer(game, 0x1fd6, 1);
                    } else {
                        story_start_timer(game, 0x1fd7, 1);
                    }
                    story_set_var(m, 0x1fdf, 1);
                    m.at<int32_t>(g_Story_TriangleRed) = 1;
                }
                if (get<uint8_t>(game.fleet(i) + 0x15) == player(m)) {
                    fleet_delete(game, i);
                }
            }
        }
    }
    if (timer_expired(m, 0x1fd7)) {
        story_new_message(game, 0x1fd7, 0);
        story_set_var(m, 0x1fd6, 1);
        story_set_var(m, 0x1fdf, 0);
    }
    if (timer_expired(m, 0x1fd6)) {
        story_new_message(game, 0x1fd8, 0);
        research_set_status(game, 0xb1, 3, player(m));
        story_set_message_param(game, 1, text_at(m, 0x98ec0c));
        story_set_var(m, 0x1fd8, 1);
        story_highlight_objective(game, 0x1fd7);
        story_update_objective(game, 0x1fd8, {}, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x1fd8) != 0 && at<uint8_t>(m, 0x98ec51, player(m)) == 5) {
        story_highlight_objective(game, 0x1fd8);
        story_set_var(m, 0x1fd8, 0);
        story_new_message(game, 0x1fd9, 0);
        story_unhide_planet(game, 0x1fd6);
        story_unhide_planet(game, 0x1fd7);
        story_unhide_planet(game, 0x1fd8);
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, story_resolve_planet(game, 0x1fd6, 0) * 0x188 + player(m) * 2) = 1;
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, story_resolve_planet(game, 0x1fd7, 0) * 0x188 + player(m) * 2) = 1;
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, story_resolve_planet(game, 0x1fd8, 0) * 0x188 + player(m) * 2) = 1;
        story_set_var(m, 0x1fde, 0);
        story_end_queue_push(game, 0x32f, 2);
        if (race(m) != 3) {
            story_start_timer(game, 0x1fdf, 0x1e);
        }
    }
    if (timer_expired(m, 0x1fdf)) {
        story_new_message(game, 0x1720, 0);
        player_money(game, 100000.0);
    }
    if ((story_ground_battle_ended_at(game, 0, 0x1fd6) || story_ground_battle_ended_at(game, 0, 0x1fd7) ||
         story_ground_battle_ended_at(game, 0, 0x1fd8)) &&
        (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1fd6, 0) * 0x188) != 0xc ||
         at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1fd7, 0) * 0x188) != 0xc ||
         at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1fd8, 0) * 0x188) != 0xc)) {
        m.at<uint8_t>(g_Story_TriangleActive) = 0;
        story_win_mission(game, 0, true);
    }
}

// 817 (0x62566c)
void script_817(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, i2 = 0;
    if (story_just_started(game, 0)) {
        story_new_fleet(game, game.keyed.get(5, 0x1fea), 0xb, 0x1fea, 0.07f, 3, 0);
        if (story_get_var(m, 0x1c52) != 0) {
            story_fleet_to_planet(game, 0x1fea, -player(m));
        } else if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f4b, 0) * 0x188) == player(m)) {
            story_fleet_to_planet(game, 0x1fea, 0x1f4b);
        } else {
            story_fleet_to_planet(game, 0x1fea, -player(m));
        }
        story_start_timer(game, 0x1ff3, 0x14);
        story_update_objective(game, 0x1feb, {}, 1);
    }
    if (timer_expired(m, 0x1ff3)) {
        if (story_resolve_fleet(game, 0x1fea, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            if (story_fleet_idle(game, 0x1fea) != 0) {
                story_fleet_to_planet(game, 0x1fea, -player(m));
            }
            story_start_timer(game, 0x1ff3, 0xa);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && m.at<int32_t>(g_Difficulty) == 4) {
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == 0xb) {
                for (i2 = 1; i2 <= at<int32_t>(m, g_Planet_BuildingSlotsUsed, i * 4); i2++) {
                    if (get<uint8_t>(building(game, i, i2) + 0) > 0) {
                        remove_building_from_planet(game, i, i2);
                    }
                }
                planet_change_owner(game, i, 0);
            }
        }
    }
}

// 818 (0x625984)
void script_818(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x1ffd, 1);
        story_start(game, 0x330, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x330 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
}

// 824 (0x626c19)
void script_824(Game& game)
{
    auto& m = game.mem;
    int32_t value = 0, n = 0, planet = 0, n2 = 0, n3 = 0, i = 0, n4 = 0, n5 = 0, n6 = 0, planet2 = 0, n7 = 0, n8 = 0, n9 = 0,
            i2 = 0, n10 = 0, n11 = 0, n12 = 0, planet3 = 0, planet4 = 0, empire = 0, value2 = 0, value3 = 0, value4 = 0,
            value5 = 0, value6 = 0, planet5 = 0, i3 = 0, fleet = 0;
    std::string text, text2;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x2035, 0);
        value = story_get_var(m, 0x1458);
        if (value == 0) {
            throw StoryCheckFailed("check");
        }
        if (at<uint8_t>(m, g_EmpireActiveFlags, value) == 0 || story_resolve_planet(game, -value, 1) == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_end_action(game, 0xf, 0, 0x338);
        if (diplomacy_is_below_peace(m, player(m), value) != 0) {
            diplomacy_set_peace(game, player(m), value);
        }
        increment_empire_statistic(game, value, -1);
        n = 0;
        planet = story_resolve_planet(game, 0x1f90, 0);
        n2 = 0;
        n3 = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == value) {
                n3 = n3 + at<int32_t>(m, g_Planet_BuildingCount, i * 4);
                n2++;
                if (i != planet) {
                    n = i;
                }
            }
        }
        n4 = n3 / (n2 != 0 ? n2 : 1);
        n5 = 0xf4240;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == value && i != planet) {
                n6 = planet_distance_to_empire(m, i, -1);
                if (at<int32_t>(m, g_Planet_BuildingCount, i * 4) < n4 && n5 > n6) {
                    n = i;
                    n5 = n6;
                }
            }
        }
        if (n == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, n, 0x2031);
        story_fail_objective(game, 0x2031);
        place_building_on_planet(game, n, 0x2b, true, 0, -1, -1);
        add_unit_to_fleet(game, -n, 1, 0xb);
        if (story_get_var(m, 0x1f92) != 0) {
            story_new_message(game, 0x2031, 0x64);
            story_message_sender(m, story_get_var(m, 0x1458));
        } else {
            story_new_message(game, 0x2032, 0x64);
            story_message_sender(m, story_get_var(m, 0x1458));
        }
        story_set_message_param(game, 1, race_name(game, value));
        story_set_message_param(game, 2, planet_name(game, n));
    }
    if ((message_expired(m, 0x2031)) || (message_answered(m, 0x2031, 4))) {
        if (message_expired(m, 0x2031)) {
            story_new_message(game, 0x2033, 0);
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_message_sender(m, story_get_var(m, 0x1458));
        }
        story_win_mission(game, 0, true);
    }
    if ((message_expired(m, 0x2032)) || (message_answered(m, 0x2032, 4))) {
        if (message_expired(m, 0x2032)) {
            story_new_message(game, 0x2034, 0);
            story_message_sender(m, story_get_var(m, 0x1458));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
        }
        diplomacy_set_war(game, player(m), story_get_var(m, 0x1458));
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x2031, 3)) || (message_answered(m, 0x2032, 3))) {
        enable_spy_mission(game, 0x2031);
        story_start_timer(game, 0x2031, 0x2d0);
        story_update_objective(game, 0x2031, {planet_name(game, story_resolve_planet(game, 0x2031, 0))}, 1);
    }
    if (timer_expired(m, 0x2031) && story_get_var(m, 0x2034) == 0) {
        story_new_message(game, 0x203d, 0);
        story_message_sender(m, story_get_var(m, 0x1458));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
        story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
        diplomacy_set_war(game, player(m), story_get_var(m, 0x1458));
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2031) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 1, 0x1e, 0x32, 0x64, 1) == 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2031) {
        if (is_spy_mission_enabled(game, 0x2031) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = story_spy_chance(game, 2, 0x32, 0xa, 0xa, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x2031);
            story_new_message(game, 0x2035, 0);
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
            story_set_message_param(game, 3, text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c + 0x993f30));
            story_set_event_param(game, 4, 8);
            enable_spy_mission(game, 0x2032);
            enable_spy_mission(game, 0x2033);
            story_set_var(m, 0x2031, 1);
            story_highlight_objective(game, 0x2031);
            story_update_objective(game, 0x2032, {planet_name(game, story_resolve_planet(game, 0x2031, 0))}, 1);
        }
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2032) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 1, 0x1e, 0x32, 0x64, 1) == 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2032) {
        if (is_spy_mission_enabled(game, 0x2032) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = story_spy_chance(game, 2, 0x32, 0xa, 0xa, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x2032);
            story_play_video(game, game.keyed.get(6, 0x2035));
            story_new_message(game, 0x2036, 0);
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
            story_set_message_param(game, 3, text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c + 0x993f30));
            story_set_var(m, 0x2032, 1);
            if (story_get_var(m, 0x2033) != 0) {
                story_highlight_objective(game, 0x2032);
                story_update_objective(game, 0x2033, {planet_name(game, story_resolve_planet(game, 0x2031, 0))}, 1);
            }
        }
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2033) {
        if (is_spy_mission_enabled(game, 0x2033) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = story_spy_chance(game, 2, 0x32, 0xa, 0xa, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x2033);
            story_new_message(game, 0x2037, 0);
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
            story_set_message_param(game, 3, text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c + 0x993f30));
            story_set_var(m, 0x2033, 1);
            if (story_get_var(m, 0x2032) != 0) {
                story_highlight_objective(game, 0x2032);
                story_update_objective(game, 0x2033, {planet_name(game, story_resolve_planet(game, 0x2031, 0))}, 1);
            }
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x2034) == 0 && story_get_var(m, 0x2032) == 0) {
        planet2 = story_resolve_planet(game, 0x2031, 0);
        n7 = 0x3e8;
        n8 = ftol(at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188));
        n9 = ftol(at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188));
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetCount); i2++) {
            if (get<uint8_t>(game.fleet(i2) + 0x15) == player(m)) {
                n10 = ftol(static_cast<double>(n8) - get<float>(game.fleet(i2) + 0x30));
                n11 = ftol(static_cast<double>(n9) - get<float>(game.fleet(i2) + 0x34));
                n12 = n10 * n10 + n11 * n11;
                if (n12 < n7) {
                    n7 = n12;
                }
            }
        }
        if (n7 < 0x64) {
            story_set_planet_owner(game, planet2, 0, -1);
            if (story_get_var(m, 0x2031) == 0) {
                story_new_message(game, 0x2038, 0);
            } else {
                story_new_message(game, 0x2039, 0);
            }
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
            story_win_mission(game, 0, true);
        }
    }
    if (story_ground_battle_started_at(game, 0, 0x2031) && m.at<int32_t>(g_StoryTrig_GroundFleetOwner) == player(m) &&
        story_get_var(m, 0x2034) == 0) {
        planet3 = story_resolve_planet(game, 0x2031, 0);
        at<int32_t>(m, g_PlanetSelfDestructTimer_Base, planet3 * 0x8ec) = (story_get_var(m, 0x2033) != 0 ? 0xbb8 : 0xc8);
        m.at<int32_t>(0xba1400) = planet3;
        m.at<int32_t>(g_StoryBattle_NoWarDeclaration) = 1;
    }
    if (story_ground_battle_ended_at(game, 0, 0x2031) && m.at<int32_t>(g_StoryTrig_GroundFleetOwner) == player(m) &&
        story_get_var(m, 0x2034) == 0) {
        story_set_var(m, 0x2034, 1);
        m.at<int32_t>(0xba1400) = 0;
        planet_remove_info_tag(game, story_resolve_planet(game, 0x2031, 0), -0x2031, false);
        story_highlight_objective(game, 0x2031);
        story_highlight_objective(game, 0x2032);
        story_highlight_objective(game, 0x2033);
        planet4 = story_resolve_planet(game, 0x2031, 0);
        at<int32_t>(m, g_PlanetSelfDestructTimer_Base, planet4 * 0x8ec) = -1;
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet4 * 0x188) == 0 ||
            at<uint8_t>(m, g_PlanetOwnerIDs, planet4 * 0x188) == story_get_var(m, 0x1458)) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, planet4 * 0x188) == story_get_var(m, 0x1458)) {
                story_set_planet_owner(game, planet4, 0, -1);
            }
            story_new_message(game, 0x203a, 0);
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_message_sender(m, story_get_var(m, 0x1458));
        } else {
            if (story_get_var(m, 0x1f92) != 0) {
                story_new_message(game, 0x203b, 0);
                story_message_sender(m, story_get_var(m, 0x1458));
            } else {
                empire = story_pick_empire(game, story_get_var(m, 0x1458), 0, 0);
                story_set_var(m, 0x2036, empire);
                story_new_message(game, 0x203c, 0);
                story_message_sender(m, story_get_var(m, 0x1458));
                story_set_message_param(game, 3, race_name(game, empire));
            }
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
            story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x2031, 0)));
        }
    }
    if (message_answered(m, 0x203b, 2)) {
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x203b, 4)) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x1458), 0x19);
        if (diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x1458)) != 0) {
            diplomacy_set_peace(game, player(m), story_get_var(m, 0x1458));
        }
        value2 = story_get_var(m, 0x1458);
        story_set_planet_owner(game, story_resolve_planet(game, 0x2031, 0), value2, -1);
        m.at<int32_t>(g_Story_LabShareEmpire) = story_get_var(m, 0x1458);
        story_update_objective(game, 0x2034, {race_name(game, story_get_var(m, 0x1458))}, 1);
        story_start_timer(game, 0x2033, 0x708);
        story_start_timer(game, 0x2034, 0x1e);
    }
    if (message_answered(m, 0x203b, 5)) {
        story_set_diplomatic_state(game, player(m), story_get_var(m, 0x1458), 0x19);
        if (diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x1458)) != 0) {
            diplomacy_set_peace(game, player(m), story_get_var(m, 0x1458));
        }
        value3 = story_get_var(m, 0x1458);
        story_set_planet_owner(game, story_resolve_planet(game, 0x2031, 0), value3, -1);
        story_start_timer(game, 0x2035, 0x44c);
        story_start_timer(game, 0x2034, 0x1e);
    }
    if (message_answered(m, 0x203c, 2)) {
        diplomacy_set_war(game, player(m), story_get_var(m, 0x1458));
        diplomacy_set_war(game, player(m), story_get_var(m, 0x2036));
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0x203c, 4)) {
        value4 = story_get_var(m, 0x1458);
        story_set_planet_owner(game, story_resolve_planet(game, 0x2031, 0), value4, -1);
        m.at<int32_t>(g_Story_LabShareEmpire) = story_get_var(m, 0x1458);
        // (in Hungarian the race's own text, with an i for the first)
        value = story_get_var(m, 0x1458);
        text =
            m.at<int32_t>(g_Language) != 4 ? race_name(game, value) : game.text.get(0x11, 1, value + 5) + (value == 1 ? "i" : "");
        story_update_objective(game, 0x2034, {text}, 1);
        story_start_timer(game, 0x2033, 0x438);
    }
    if (message_answered(m, 0x203c, 5)) {
        value5 = story_get_var(m, 0x1458);
        story_set_planet_owner(game, story_resolve_planet(game, 0x2031, 0), value5, -1);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && m.at<int32_t>(g_Story_LabShareEmpire) != 0 &&
        (at<uint8_t>(m, g_EmpireActiveFlags, m.at<int32_t>(g_Story_LabShareEmpire)) == 0 ||
         diplomacy_is_below_peace(m, player(m), m.at<int32_t>(g_Story_LabShareEmpire)) != 0)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2033)) {
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
        story_highlight_objective(game, 0x2034);
        if (at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x1458)) != 0) {
            story_new_message(game, 0x203e, 0);
            story_message_sender(m, story_get_var(m, 0x1458));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2034)) {
        value6 = story_get_var(m, 0x2035);
        story_set_var(m, 0x2035, value6 + 1);
        if (value6 < 4 && at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x1458)) != 0 &&
            diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x1458)) == 0) {
            story_start_timer(game, 0x2034, 0x168);
            planet5 = story_resolve_planet(game, -player(m), 0);
            if (planet5 == 0) {
                throw StoryCheckFailed("check");
            }
            for (i3 = 1; i3 <= m.at<int32_t>(g_MaxPlanets_Global); i3++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i3 * 0x188) == player(m) &&
                    at<int32_t>(m, g_Planet_Population, i3 * 0x188) > at<int32_t>(m, g_Planet_Population, planet5 * 0x188)) {
                    planet5 = i3;
                }
            }
            fleet = story_new_fleet(game, game.keyed.get(5, 0x2031), player(m), 0, 0.0f, 2, planet5);
            story_add_ships(game, -fleet, story_get_or_add_race_design(game, player(m), 0x2031, 3), 2);
            story_add_ships(game, -fleet, story_get_or_add_race_design(game, player(m), 0x2032, 3), 2);
            story_add_ships(game, -fleet, story_get_or_add_race_design(game, player(m), 0x2033, 3), 1);
            text2 = text_format(game.keyed.get(5, 0x2032), race_name(game, story_get_var(m, 0x1458)).c_str(),
                                planet_name(game, planet5).c_str());
            show_notification(game, text2, 1, false, false);
        }
    }
}

// 830 (0x628f42)
void script_830(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_script_03(game, 1);
        story_new_message(game, 0x2075, 0);
        story_set_message_param(game, 1, race_name(game, player(m)));
        story_set_message_param(game, 2, planet_name(game, story_resolve_planet(game, 0x206d, 0)));
        story_start_timer(game, 0x206d, 0x384);
        story_start_timer(game, 0x206e, 0xf);
        story_fail_objective(game, 0x206d);
        story_set_planet_radar_alert(game, 0x206e, 1);
        story_fill_planet_from_txt(game, 0x206d);
        story_fill_planet_from_txt(game, 0x206e);
    }
    if (trig(m, g_StoryTrig_PlanetInRadar) && m.at<int32_t>(g_StoryTrig_RadarPlanet) == story_resolve_planet(game, 0x206e, 0)) {
        story_new_message(game, 0x2074, 0);
        story_set_var(m, 0x206c, 1);
    }
    if (timer_expired(m, 0x206e)) {
        story_new_message(game, 0x206c, 0);
    }
    if (message_viewed(m, 0x206c)) {
        story_update_objective(game, 0x206d, {}, 1);
    }
    if (story_ground_battle_ended_at(game, 0, 0x206d) && trig(m, g_StoryTrig_GroundAttackerWon)) {
        story_set_var(m, 0x206d, 1);
        story_highlight_objective(game, 0x206d);
        if (story_get_var(m, 0x206c) == 0) {
            story_new_message(game, 0x206d, 0);
            story_fail_objective(game, 0x206e);
            story_set_planet_radar_alert(game, 0x206e, 0);
            story_update_objective(game, 0x206e, {}, 1);
        } else if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x206e, 0) * 0x188) == 0x10) {
            story_new_message(game, 0x2073, 0);
            story_update_objective(game, 0x206e, {}, 1);
        } else {
            story_new_message(game, 0x2072, 0);
        }
    }
    if (story_ground_battle_ended_at(game, 0, 0x206e) && trig(m, g_StoryTrig_GroundAttackerWon)) {
        game_info_remove(game, 0x206e);
    }
    if (timer_expired(m, 0x206d)) {
        if (story_get_var(m, 0x206d) == 1) {
            story_new_message(game, 0x206e, 0);
        } else {
            story_new_message(game, 0x206f, 0);
        }
        story_remove_planet(game, story_resolve_planet(game, 0x206d, 0));
        story_play_video(game, game.keyed.get(6, 0x206d));
        story_win_mission(game, 0, true);
    }
}

// 831 (0x6293f7)
void script_831(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, n = 0, n2 = 0, i2 = 0, i3 = 0;
    int32_t a4e4[5] = {};
    a4e4[0] = 0;
    a4e4[1] = 0xc;
    a4e4[2] = 0xa;
    a4e4[3] = 7;
    a4e4[4] = 5;
    if (story_just_started(game, 0)) {
        if (at<uint8_t>(m, 0x98dc25, player(m)) == 5) {
            story_win_mission(game, 0, true);
        } else {
            story_new_message(game, 0x2076, 0);
        }
    }
    if (message_viewed(m, 0x2076)) {
        story_update_objective(game, 0x2077, {}, 1);
        story_start_timer(game, 0x2078, 4);
        story_start_timer(game, 0x2077, a4e4[m.at<int32_t>(g_Difficulty)] * 0x1e);
    }
    if (timer_expired(m, 0x2078)) {
        story_new_message(game, 0x2077, 0);
        story_set_event_param(game, 1, a4e4[m.at<int32_t>(g_Difficulty)] + 4);
        story_set_event_param(game, 2, a4e4[m.at<int32_t>(g_Difficulty)]);
        for (i = 0xa1; i <= 0xab; i++) {
            at<int32_t>(m, g_Item_ResearchPoints, i * 0x114) = at<int32_t>(m, g_Item_ResearchPoints, i * 0x114) / 2;
            at<int32_t>(m, g_ResearchProgressArray, i * 0x114 + player(m) * 4) =
                at<int32_t>(m, g_ResearchProgressArray, i * 0x114 + player(m) * 4) / 2;
        }
        story_set_var(m, 0x207f, 1);
    }
    n = 0;
    if (story_is_special_event(game, 0xd, player(m), 0, 0) && m.at<int32_t>(g_StorySpecial_Data2) >= 0xa1 &&
        m.at<int32_t>(g_StorySpecial_Data2) <= 0xab) {
        if (story_timer_is_running(game, 0x2077) != 0) {
            story_new_message(game, 0x2078, 0);
            story_set_message_param(game, 1, item_name(game, m.at<int32_t>(g_StorySpecial_Data2)));
            n = 1;
        } else {
            story_new_message(game, 0x2079, 0);
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2077)) {
        n2 = 0;
        for (i2 = 0xa1; i2 <= 0xab; i2++) {
            if (at<uint8_t>(m, g_EmpireResearchStatus_Base, i2 * 0x114 + player(m)) == 4 ||
                at<int32_t>(m, g_ResearchProgressArray, i2 * 0x114 + player(m) * 4) > 0) {
                n2 = 1;
            }
        }
        if (n2 != 0) {
            story_new_message(game, 0x207a, 0);
        } else {
            story_new_message(game, 0x207b, 0);
        }
        n = 1;
    }
    if (n != 0 && story_get_var(m, 0x207f) != 0) {
        story_set_var(m, 0x207f, 0);
        for (i3 = 0xa1; i3 <= 0xab; i3++) {
            at<int32_t>(m, g_Item_ResearchPoints, i3 * 0x114) = at<int32_t>(m, g_Item_ResearchPoints, i3 * 0x114) * 2;
            at<int32_t>(m, g_ResearchProgressArray, i3 * 0x114 + player(m) * 4) =
                at<int32_t>(m, g_ResearchProgressArray, i3 * 0x114 + player(m) * 4) * 2;
        }
    }
}

// 832 (0x62993d)
void script_832(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, planet = 0, i2 = 0, fleet = 0, planet2 = 0, fleet2 = 0, fleet3 = 0, roll = 0, roll2 = 0, n2 = 0, fleet4 = 0;
    std::string text, text2, text3;
    float n = 0;
    if (story_just_started(game, 0)) {
        for (i = 0; i < 3; i++) {
            planet = story_resolve_planet(game, i + 0x2080, 0);
            if (planet == 0) {
                game_assert(0xe94);
            }
            story_set_planet_owner(game, planet, 0xd, -1);
            story_fail_objective(game, i + 0x2080);
        }
        story_fill_planet_from_txt(game, 0x2080);
        story_place_starting_buildings(game, 0x2080);
        story_fill_planet_from_txt(game, 0x2081);
        story_place_starting_buildings(game, 0x2081);
        story_fill_planet_from_txt(game, 0x2082);
        story_place_starting_buildings(game, 0x2082);
        story_start_timer(game, 0x2081, story_pick_by_difficulty(m, 0xbb8, 0xa28, 0x898, 0x76c));
        story_new_message(game, 0x2080, 0);
        text = game.keyed.get(5, 0x2080);
        story_new_fleet(game, text, 0xd, 0x2080, 0.09f, 2, story_resolve_planet(game, 0x2080, 0));
        text2 = game.keyed.get(5, 0x2081);
        story_new_fleet(game, text2, 0xd, 0x2081, 0.09f, 2, story_resolve_planet(game, 0x2081, 0));
        text3 = game.keyed.get(5, 0x2082);
        story_new_fleet(game, text3, 0xd, 0x2082, 0.09f, 2, story_resolve_planet(game, 0x2082, 0));
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        for (i2 = 0; i2 < 3; i2++) {
            fleet = story_resolve_fleet(game, i2 + 0x2080, 1);
            planet2 = story_resolve_planet(game, i2 + 0x2080, 0);
            if (fleet != 0) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) != 0xd) {
                    if (get<int32_t>(game.fleet(fleet) + 0x5c) != 0) {
                        fleet_set_order(game, fleet, 2, 1, order_arg(static_cast<double>(planet2)), 0);
                    } else {
                        fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                                          ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
                        if (fleet2 != 0) {
                            fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
                        }
                    }
                } else {
                    fleet3 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                                      ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
                    if (fleet3 != 0 &&
                        distance_2d(get<float>(game.fleet(fleet) + 0x30), get<float>(game.fleet(fleet) + 0x34),
                                    get<float>(game.fleet(fleet3) + 0x30), get<float>(game.fleet(fleet3) + 0x34)) < 20.0f) {
                        fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet3)), 0);
                    } else if (game.rng.draw(5, 1, 0x1e) == 1) {
                        roll = game.rng.draw(5, 5, 0x14);
                        roll2 = game.rng.draw(5, 1, 0x168);
                        n = std::sin(static_cast<double>(roll2) * 3.1415 / 180.0) * static_cast<double>(roll) +
                            at<float>(m, g_PlanetYCoordinates_Array, planet2 * 0x188);
                        fleet_set_order(game, fleet, 1, 0,
                                        order_arg(static_cast<float>(std::cos(static_cast<double>(roll2) * 3.1415 / 180.0) *
                                                                         static_cast<double>(roll) +
                                                                     at<float>(m, g_PlanetXCoordinates_Array, planet2 * 0x188))),
                                        order_arg(static_cast<float>(n)));
                    }
                }
            }
        }
    }
    if (message_viewed(m, 0x2080)) {
        story_update_objective(game, 0x2081, {}, 1);
    }
    n2 = 0;
    if (story_ground_battle_ended_at(game, 0, 0) && m.at<int32_t>(g_StoryTrig_GroundOwnerAtEnd) == 0xd &&
        story_resolve_planet(game, -0xd, 1) == 0) {
        story_start_timer(game, 0x2087, 0x64);
        n2 = 1;
    }
    if (timer_expired(m, 0x2087) && story_resolve_planet(game, -0xd, 1) == 0) {
    L62a142:;
        fleet4 = story_resolve_fleet(game, -0xd, 1);
        if (fleet4 != 0) {
            fleet_delete(game, fleet4);
            goto L62a142;
        }
        n2 = 1;
    }
    if ((n2 != 0 || story_space_battle_ended(m, 0)) && story_resolve_planet(game, -0xd, 1) == 0 &&
        story_resolve_fleet(game, -0xd, 1) == 0) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2081)) {
        story_new_message(game, 0x2081, 0);
        story_start_timer(game, 0x2089, 3);
    }
    if (timer_expired(m, 0x2089)) {
        update_all_scripts(game);
    }
}

// 834 (0x62a2ab)
void script_834(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, i = 0, fleet = 0, n = 0, n2 = 0, i2 = 0;
    if (story_just_started(game, 0)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            planet = story_resolve_planet(game, 0x2094, 1);
            if (planet == 0) {
                game_assert(0xf36);
            }
            planet_set_story_locks(game, -planet, true);
            story_fail_objective(game, 0x2094);
            at<uint8_t>(m, g_Planet_RadarLevel, planet * 0x188) = 5;
            story_add_end_action(game, 9, planet, 0x342);
            story_start_timer(game, 0x2094, 0xf0);
            story_start_timer(game, 0x2095, 0x190);
            story_start_timer(game, 0x2096, 0x2bc);
            story_start_timer(game, 0x2097, 0x2ee);
            story_start_timer(game, 0x2098, 0x2f3);
            story_new_message(game, 0x2094, 0);
        }
    }
    if (story_is_special_event(game, 0xa, 0, 0, 0) &&
        m.at<int32_t>(g_StorySpecial_Data2) == story_resolve_planet(game, 0x2094, 0)) {
        story_set_planet_owner(game, story_resolve_planet(game, 0x2170, 0), 0, -1);
        if (m.at<int32_t>(g_StorySpecial_Data1) == player(m)) {
            ui_show_notice(game, game.keyed.get(5, 0x2170), 1);
        }
    }
    if (message_viewed(m, 0x2094)) {
        story_update_objective(game, 0x2095, {}, 1);
    }
    if (timer_expired(m, 0x2094)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x2094), 1, 0x2094, 0.09f, 2, -1);
            story_fleet_go_to_planet(game, 0x2094, 0x2094);
        }
    }
    if (timer_expired(m, 0x2095)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x2095), 1, 0x2095, 0.09f, 2, -1);
            story_fleet_go_to_planet(game, 0x2095, 0x2094);
        }
    }
    if (timer_expired(m, 0x2096)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x2096), 1, 0x2096, 0.09f, 2, -1);
            story_fleet_go_to_planet(game, 0x2096, 0x2094);
        }
    }
    if (timer_expired(m, 0x2097)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x2097), 1, 0x2097, 0.09f, 2, -1);
            story_fleet_go_to_planet(game, 0x2097, 0x2094);
        }
    }
    if (timer_expired(m, 0x2098)) {
        if (story_resolve_planet(game, -1, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            story_new_fleet(game, game.keyed.get(5, 0x2098), 1, 0x2098, 0.09f, 2, -1);
            story_fleet_go_to_planet(game, 0x2098, 0x2094);
            story_set_var(m, 0x209d, 1);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        for (i = 0; i < 5; i++) {
            fleet = story_resolve_fleet(game, i + 0x2094, 1);
            if (fleet != 0 && story_fleet_idle(game, -fleet) != 0) {
                story_fleet_go_to_planet(game, -fleet, 0x2094);
            }
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x2094, 0x2094) || story_fleet_arrived_at_planet(game, 0x2095, 0x2094) ||
        story_fleet_arrived_at_planet(game, 0x2096, 0x2094) || story_fleet_arrived_at_planet(game, 0x2097, 0x2094) ||
        story_fleet_arrived_at_planet(game, 0x2098, 0x2094)) {
        n = -1;
    L62abd5:;
        n2 = n;
        n = find_nearest_fleet_to_planet(game, story_resolve_planet(game, 0x2094, 0), 20.0f, false, false, false, false, n2 + 1);
        if (n != 0 && n > n2 && get<uint8_t>(game.fleet(n) + 0x15) != player(m)) {
            goto L62abd5;
        }
        if (n != 0) {
            fleet_set_order(game, m.at<int32_t>(g_StoryTrig_ArrivedFleet), 2, 2, order_arg(static_cast<double>(n)), 0);
        } else {
            story_new_message(game, 0x2095, 0);
            story_start(game, 0x196, false);
            story_win_mission(game, 0, true);
        }
    }
    if (story_space_battle_ended(m, 0) && story_get_var(m, 0x209d) != 0) {
        for (i2 = 0; i2 < 5 && story_resolve_fleet(game, i2 + 0x2094, 0) == 0; i2++) {
        }
        if (i2 >= 5) {
            story_new_message(game, 0x2096, 0);
            story_win_mission(game, 0, true);
        }
    }
}

// 835 (0x62ad7e)
void script_835(Game& game)
{
    auto& m = game.mem;
    int32_t n3 = 0, n4 = 0, value = 0, i = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        // (in Hungarian the race's own text, with an i for the first)
        value = story_get_var(m, 0x20a7);
        text =
            m.at<int32_t>(g_Language) != 4 ? race_name(game, value) : game.text.get(0x11, 1, value + 5) + (value == 1 ? "i" : "");
        story_update_objective(game, 0x209f, {text}, 1);
        story_set_var(m, 0x209f, 0);
    }
    if (story_ground_battle_ended_at(game, 0, 0) || trig(m, g_StoryTrig_DailyTick)) {
        n3 = 0;
        n4 = 0;
        value = story_get_var(m, 0x20a7);
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == value &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                n3++;
                n4 = i;
                if (planet_get_owner_lock(game, -n4) != 0) {
                    planet_set_story_locks(game, -n4, false);
                }
            }
        }
        if (n3 == 1) {
            planet_set_story_locks(game, -n4, true);
        } else if (n3 == 0 && story_get_var(m, 0x209f) == 0) {
            story_new_message(game, 0x20a0, 0);
            story_highlight_objective(game, 0x209f);
            story_start_timer(game, 0x209f, 0x14);
            story_set_var(m, 0x209f, 1);
        }
    }
    if (timer_expired(m, 0x209f)) {
        story_new_message(game, 0x20a1, 0);
        story_add_planet_id(m, story_find_most_fortified_planet(game, 0), 0x209f);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0x209f, 0)));
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x209e)) {
        story_new_message(game, 0x209f, 0);
        story_win_mission(game, 0, true);
    }
}

// 836 (0x62b1d2)
void script_836(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0, i = 0, i2 = 0, i3 = 0, planet2 = 0, i4 = 0, fleet = 0, fleet2 = 0;
    std::string text, text2;
    n = 1;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x20a8, 0x258);
        planet = story_resolve_planet(game, 0x209f, 1);
        if (planet == 0 || at<uint8_t>(m, g_PlanetOwnerIDs, planet * 0x188) != player(m)) {
            planet = story_find_most_fortified_planet(game, 0);
            story_remove_planet_id(game, 0x209f);
            story_add_planet_id(m, planet, 0x209f);
        }
        planet = story_resolve_planet(game, -n, 0);
        if (planet != 0) {
            text = game.keyed.get(5, 0x20a8);
            story_new_fleet(game, text, n, 0x20a8, 0.09f, 2, story_resolve_planet(game, -n, 0));
            story_fleet_to_planet(game, 0x20a8, 0x209f);
        } else {
            story_win_mission(game, 0, true);
        }
        story_update_objective(game, 0x20a9, {planet_name(game, story_resolve_planet(game, 0x209f, 0))}, 1);
    }
    if (story_ground_battle_ended_at(game, 0, 0x209f) && trig(m, g_StoryTrig_GroundAttackerWon)) {
        for (i = 0; i < 5; i++) {
            if (story_resolve_fleet(game, i + 0x209e, 1) != 0) {
                story_release_fleet(game, i + 0x209e);
            }
        }
        story_new_message(game, 0x20a9, 0);
        story_start_timer(game, 0x20a9, 0x1e);
    }
    if (timer_expired(m, 0x20a9)) {
        story_new_message(game, 0x20aa, 0);
        for (i2 = 1; i2 <= 8; i2++) {
            for (i3 = 1; i3 <= 8; i3++) {
                if (i2 != i3) {
                    diplomacy_set_alliance(game, i2, i3);
                }
            }
        }
        for (i3 = 1; i3 <= 8; i3++) {
            if (i3 != player(m)) {
                diplomacy_set_war(game, player(m), i3);
            }
        }
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x20a8)) {
        story_start_timer(game, 0x20ab, 0x190);
        if (story_resolve_planet(game, -n, 0) != 0) {
            text2 = game.keyed.get(5, 0x20a9);
            story_new_fleet(game, text2, n, 0x20a9, 0.09f, 2, story_resolve_planet(game, -n, 0));
            story_fleet_to_planet(game, 0x20a9, 0x209f);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x20ab)) {
        story_start_timer(game, 0x20ac, 0x3e8);
        planet2 = story_resolve_planet(game, -n, 0);
        if (planet2 != 0) {
            story_new_fleet(game, game.keyed.get(5, 0x20aa), n, 0x20aa, 0.09f, 2, planet2);
            story_fleet_to_planet(game, 0x20aa, 0x209f);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x20ac)) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        for (i4 = 0; i4 < 5; i4++) {
            fleet = story_resolve_fleet(game, i4 + 0x20a8, 1);
            if (fleet != 0 && get<int32_t>(game.fleet(fleet) + 0x5c) <= 0) {
                fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                                  ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
                if (fleet2 != 0) {
                    fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
                }
            } else if (fleet != 0 && story_fleet_idle(game, -fleet) != 0) {
                story_fleet_to_planet(game, -fleet, 0x209f);
            }
        }
    }
}

// 837 (0x62b9c1)
void script_837(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x20b2, 5);
    }
    if (timer_expired(m, 0x20b2)) {
        n = 0;
        n2 = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) != 0 &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                n2++;
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m)) {
                    n++;
                }
            }
        }
        if (n * 3 > n2 * 2) {
            show_notification(game, game.keyed.get(5, 0x20b3), 1, true, false);
            const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x20b2), player(m), 0x20b2, 0.0f, 1, 0); // before the target is read
            fleet_set_order(game, new_fleet, 1, 1,
                            order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
            story_play_video(game, game.keyed.get(6, 0x20b2));
            story_new_message(game, 0x20b2, 0);
            story_set_message_param(game, 1, planet_name(game, m.at<int32_t>(g_StoryNewFleet_Planet)));
            story_win_mission(game, 0, true);
        } else {
            story_start_timer(game, 0x20b2, 5);
        }
    }
}

// 839 (0x62bcf0)
void script_839(Game& game)
{
    auto& m = game.mem;
    std::string text;
    int32_t n = 0, i = 0, roll = 0, i2 = 0, n2 = 0, fleet = 0, fleet2 = 0;
    if (story_just_started(game, 0)) {
        story_pick_brumi_planets(game);
        text = game.keyed.get(5, 0x20c6);
        story_new_fleet(game, text, 0xa, 0x20c6, 0.08f, 2, story_resolve_planet(game, 0x20c7, 0));
        story_add_ships(game, 0x20c6, 3, 0x3e8);
        story_fleet_go_to_planet(game, 0x20c6, 0x20c8);
        story_start_timer(game, 0x20cf, 0x258);
        story_start_timer(game, 0x20ce, 0xa);
        story_new_message(game, 0x20c6, 0);
    }
    if (message_viewed(m, 0x20c6)) {
        story_update_objective(game, 0x20c6, {}, 1);
    }
    n = 0;
    if ((timer_expired(m, 0x20ce)) || story_is_special_event(game, 0xa, player(m), 0, 0)) {
        for (i = 0; i < 3 && at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, i + 0x20c7, 0) * 0x188) == 0; i++) {
        }
        if (i < 3) {
            story_resolve_planet(game, 0x20c9, 0);
            story_resolve_planet(game, 0x20c8, 0);
            story_resolve_planet(game, 0x20c7, 0);
            story_remove_planet_id(game, 0x20c7);
            story_remove_planet_id(game, 0x20c8);
            story_remove_planet_id(game, 0x20c9);
            story_pick_brumi_planets(game);
            if (story_get_var(m, 0x20cf) == 0) {
                story_timer_stop(game, 0x20c7);
                story_timer_stop(game, 0x20c8);
                n = 1;
            }
        }
        story_start_timer(game, 0x20ce, 5);
    }
    if (story_fleet_arrived_at_planet(game, 0x20c6, 0) || n != 0) {
        roll = game.rng.draw(5, 1, (n != 0 ? 3 : 5));
        switch (roll) {
        case 1:
        case 2:
        case 3:
            story_fleet_go_to_planet(game, 0x20c6, 0x20c6 + roll);
            break;
        case 4:
            story_start_timer(game, 0x20c7, 0x14);
            break;
        case 5:
            story_start_timer(game, 0x20c8, 0x1e);
            break;
        }
    }
    if (timer_expired(m, 0x20c7)) {
        story_add_ships(game, 0x20c6, 3, 1);
        for (i2 = 0; i2 < 3; i2++) {
            story_add_ships(game, 0x20c6, 2, 1);
        }
        story_fleet_go_to_planet(game, 0x20c6, game.rng.draw(5, 0x20c7, 0x20c9));
    }
    if (timer_expired(m, 0x20c8)) {
        story_fleet_go_to_planet(game, 0x20c6, game.rng.draw(5, 0x20c7, 0x20c9));
    }
    if (story_space_battle_ended(m, 0x20c6) && story_resolve_fleet(game, 0x20c6, 0) == 0) {
        n2 = game.rng.draw(5, 0x19, 0x20) * 0x3e8;
        player_money(game, static_cast<double>(n2));
        story_new_message(game, 0x20c7, 0);
        story_set_event_param(game, 1, n2);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x20cf)) {
        story_set_var(m, 0x20cf, 1);
        fleet = story_resolve_fleet(game, 0x20c6, 0);
        if (fleet == 0) {
            story_win_mission(game, 0, true);
        } else {
            fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                              ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
            if (fleet2 == 0) {
                story_fleet_leave(game, -fleet);
                story_win_mission(game, 0, true);
            } else {
                fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
            }
        }
        story_start_timer(game, 0x20cf, 5);
    }
}

// 840 (0x62c500)
void script_840(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, i2 = 0, value = 0, n2 = 0, i3 = 0, n3 = 0, design = 0, design2 = 0, i4 = 0, n4 = 0, i5 = 0, n5 = 0,
            n6 = 0, n7 = 0, i6 = 0, i7 = 0, fleet = 0;
    int32_t a5ec[5] = {};
    a5ec[0] = 3;
    n = 2;
    a5ec[1] = 4;
    a5ec[2] = 3;
    a5ec[3] = 2;
    a5ec[4] = 2;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x20d0, a5ec[m.at<int32_t>(g_Difficulty)] * 0x168);
        story_set_var(m, 0x20d0, 0);
        story_update_objective(game, 0x20d1, {std::to_string(5)}, 1);
        story_start_timer(game, 0x20d7, 0x1e);
        story_new_message(game, 0x20d0, 0);
        story_set_event_param(game, 1, a5ec[m.at<int32_t>(g_Difficulty)]);
    }
    if (timer_expired(m, 0x20d7)) {
        for (i = 0x28; i <= at<int32_t>(m, g_EmpireNumUnitDesigns, player(m) * 4); i++) {
            if (get<uint8_t>(unit_design(game, player(m), i) + 0x34) != 0) {
                put<int32_t>(unit_design(game, player(m), i) + 0x24, get<int32_t>(unit_design(game, player(m), i) + 0x24) / 2);
                put<int32_t>(unit_design(game, player(m), i) + 0x20, get<int32_t>(unit_design(game, player(m), i) + 0x20) / 2);
            }
        }
        for (i2 = 1; i2 <= m.at<int32_t>(g_MaxPlanets_Global); i2++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == player(m) &&
                at<int16_t>(m, g_Planet_ProductionQueue_Design, i2 * 0x188) > 0 &&
                get<uint8_t>(unit_design(game, player(m), at<int16_t>(m, g_Planet_ProductionQueue_Design, i2 * 0x188)) + 0x34) !=
                    0) {
                at<int32_t>(m, g_Planet_ProductionWorkLeft, i2 * 0x188) =
                    at<int32_t>(m, g_Planet_ProductionWorkLeft, i2 * 0x188) / 2;
            }
        }
        story_add_end_action(game, 0xb, 0, 0x348);
        story_new_message(game, 0x20d2, 0);
    }
    if (story_get_var(m, 0x20d1) == 0 && story_is_special_event(game, 0xa, player(m), 0, 0)) {
        story_increment_var(game, 0x20d0);
        value = story_get_var(m, 0x20d0);
        if (value == 1) {
            story_highlight_objective(game, 0x20d1);
        } else {
            story_highlight_objective(game, 0x20d2);
        }
        if (value < 5) {
            story_update_objective(game, 0x20d2, {std::to_string(-value + 5)}, 1);
        }
        if (value == 5) {
            story_start_timer(game, 0x20d1, 1);
            story_set_var(m, 0x20d1, 1);
        }
    }
    n2 = 0;
    if (timer_expired(m, 0x20d1)) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x20d0)) {
        story_timer_stop(game, 0x20d0);
        story_timer_stop(game, 0x20d1);
        story_set_var(m, 0x20d1, 1);
        i3 = 1;
        n3 = 0;
        for (; i3 <= m.at<int32_t>(g_MaxPlanets_Global); i3++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i3 * 0x188) == player(m) &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i3 * 0x188 + player(m) * 2) >= 0) {
                n3++;
            }
        }
        if (n3 < n + 1) {
            story_new_message(game, 0x20d9, 0);
            story_start(game, 0x196, false);
        } else {
            if (timer_expired(m, 0x20d1)) {
                story_new_message(game, 0x20d1, 0);
            } else {
                story_new_message(game, 0x20d3, 0);
            }
            story_start_timer(game, 0x20d2, 0x1e);
            story_start_timer(game, 0x20d9, 0x384);
            n2 = 1;
            if (story_get_var(m, 0x20d0) == 0) {
                game_info_remove(game, 0x20d1);
            } else {
                game_info_remove(game, 0x20d2);
            }
        }
    }
    if (n2 != 0) {
        design = story_get_or_add_race_design(game, 0x11, 0x20d1, 1);
        design2 = story_get_or_add_race_design(game, 0x11, 0x20d2, 1);
        for (i4 = 0; i4 < n; i4++) {
            n4 = 0;
            for (i5 = 1; i5 <= m.at<int32_t>(g_MaxPlanets_Global); i5++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i5 * 0x188) == player(m) &&
                    at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i5 * 0x188 + player(m) * 2) >= 0 &&
                    (n4 == 0 ||
                     at<int32_t>(m, g_Planet_Population, n4 * 0x188) > at<int32_t>(m, g_Planet_Population, i5 * 0x188))) {
                    n4 = i5;
                }
            }
            story_set_planet_owner(game, n4, 0x11, -1);
            n5 = story_pick_by_difficulty(m, 1, 2, 2, 2);
            n6 = story_pick_by_difficulty(m, 0, 0, 1, 2);
            if (n5 != 0) {
                add_unit_to_fleet(game, -n4, design, n5);
            }
            if (n6 != 0) {
                add_unit_to_fleet(game, -n4, design2, n6);
            }
        }
        story_set_var(m, 0x20d9, 1);
        story_update_objective(game, 0x20d3, {}, 1);
        n7 = 0;
        for (i4 = 0; i4 < m.at<int32_t>(g_StoryEndAction_Count); i4++) {
            if (at<int32_t>(m, g_StoryEndAction_Type, i4 * 0xc) == 0xb &&
                at<int32_t>(m, g_StoryEndAction_StoryID, i4 * 0xc) == 0x348) {
                at<int32_t>(m, g_StoryEndAction_Type, i4 * 0xc) = 0;
                n7 = 1;
            }
        }
        if (n7 != 0) {
            for (i6 = 0x28; i6 <= at<int32_t>(m, g_EmpireNumUnitDesigns, player(m) * 4); i6++) {
                if (get<uint8_t>(unit_design(game, player(m), i6) + 0x34) != 0) {
                    put<int32_t>(unit_design(game, player(m), i6) + 0x24,
                                 get<int32_t>(unit_design(game, player(m), i6) + 0x24) * 2);
                    put<int32_t>(unit_design(game, player(m), i6) + 0x20,
                                 get<int32_t>(unit_design(game, player(m), i6) + 0x20) * 2);
                }
            }
            for (i7 = 1; i7 <= m.at<int32_t>(g_MaxPlanets_Global); i7++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i7 * 0x188) == player(m) &&
                    at<int16_t>(m, g_Planet_ProductionQueue_Design, i7 * 0x188) > 0 &&
                    get<uint8_t>(unit_design(game, player(m), at<int16_t>(m, g_Planet_ProductionQueue_Design, i7 * 0x188)) +
                                 0x34) != 0) {
                    at<int32_t>(m, g_Planet_ProductionWorkLeft, i7 * 0x188) =
                        at<int32_t>(m, g_Planet_ProductionWorkLeft, i7 * 0x188) * 2;
                }
            }
        }
    }
    if (timer_expired(m, 0x20d9)) {
        story_new_message(game, 0x20d9, 0);
        story_start(game, 0x196, false);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x20d2)) {
        story_new_message(game, 0x20d4, 0);
    }
    if (((story_ground_battle_ended_at(game, 0, 0) && trig(m, g_StoryTrig_GroundAttackerWon)) ||
         trig(m, g_StoryTrig_DailyTick)) &&
        story_resolve_planet(game, -0x11, 1) == 0 && story_get_var(m, 0x20d9) == 1) {
        story_set_var(m, 0x20d9, 2);
        story_new_message(game, 0x20d5, 0);
        story_start_timer(game, 0x20d8, 0x14);
        fleet = story_new_fleet(game, game.keyed.get(5, 0x20d1), player(m), 0, 0.06f, 1, 0);
        story_fill_fleet_from_txt(game, fleet, 0x20d1);
        fleet_set_order(game, fleet, 1, 0, order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_highlight_objective(game, 0x20d3);
    }
    if (timer_expired(m, 0x20d8)) {
        story_new_message(game, 0x20d8, 0);
        story_win_mission(game, 0, true);
    }
}

// 841 (0x62d2c9)
void script_841(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_new_message(game, 0x20da, 0);
        story_start_timer(game, 0x20db, 0x118);
        if (at<uint8_t>(m, 0x9833f5, player(m)) == 5) {
            story_win_mission(game, 0, true);
        } else {
            story_set_var(m, 0x20e2, 6);
            m.at<int32_t>(0x9833e8) = m.at<int32_t>(0x9833e8) / 2;
            m.at<int32_t>(0x9833e4) = m.at<int32_t>(0x9833e4) / 2;
            at<int32_t>(m, 0x983408, player(m) * 4) = at<int32_t>(m, 0x983408, player(m) * 4) / 2;
            story_set_var(m, 0x20e3, 1);
            story_update_objective(game, 0x20db, {text_at(m, 0x9833b0)}, 1);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<uint8_t>(m, 0x9833f5, player(m)) == 5) {
        story_new_message(game, 0x20dc, 0);
        story_win_mission(game, 0, true);
    }
}

// 842 (0x62d49c)
void script_842(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0;
    int32_t a660[5] = {};
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x20ed, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x20ed) != 0) {
        n = 0;
        for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
            if (get<int16_t>(game.fleet_unit(i) + 2) != 0x7fff &&
                get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x15) == player(m) &&
                get<uint8_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i) + 2)) + 0x34) != 0) {
                n = 1;
            }
        }
        if (n != 0) {
            story_new_message(game, 0x20e4, 0);
            a660[0] = 0;
            a660[1] = 0x438;
            a660[2] = 0x384;
            a660[3] = 0x21c;
            a660[4] = 0x21c;
            story_start_timer(game, 0x20ed, a660[m.at<int32_t>(g_Difficulty)]);
            story_set_var(m, 0x20e4, 0);
            story_set_var(m, 0x20ed, 0);
            story_update_objective(game, 0x20e5, {}, 1);
        }
    }
    if (story_is_special_event(game, 0xa, player(m), 0, 0) && story_get_var(m, 0x20ed) == 0) {
        story_increment_var(game, 0x20e4);
        if (story_get_var(m, 0x20e4) == 1) {
            story_highlight_objective(game, 0x20e5);
        } else {
            story_highlight_objective(game, 0x20e6);
        }
        if (story_get_var(m, 0x20e4) == 2) {
            story_new_message(game, 0x20e5, 0);
            empire_morale_penalty(m, 0x14);
            story_win_mission(game, 0, true);
        } else {
            story_update_objective(game, 0x20e6, {}, 1);
        }
    }
    if (timer_expired(m, 0x20ed)) {
        story_new_message(game, 0x20ed, 0);
        story_win_mission(game, 0, true);
    }
}

// 843 (0x62d7ed)
void script_843(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, fleet = 0;
    float n = 0, n2 = 0;
    std::string text, text2;
    if (story_just_started(game, 0)) {
        story_update_objective(game, 0x20ef, {}, 1);
        planet = story_resolve_planet(game, 0x1f6c, 0);
        story_new_fleet(game, game.keyed.get(5, 0x2094), 0xa, 0x20ee, 0.04f, -planet, 5);
        story_add_ships(game, 0x20ee, 2, 5);
        story_add_ships(game, 0x20ee, 3, 2);
        fleet = story_resolve_fleet(game, 0x20ee, 0);
        n = std::cos(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
            at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        n2 = std::sin(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
             at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        fleet_set_order(game, fleet, 1, 0, order_arg(n), order_arg(n2));
        story_start_timer(game, 0x20f3, 0x1e);
        story_start_timer(game, 0x20ee, 0x12c);
    }
    if (timer_expired(m, 0x20f3)) {
        story_start_timer(game, 0x20f4, 0x14);
        text = game.keyed.get(5, 0x2095);
        story_new_fleet(game, text, 0xa, 0x20ef, 0.04f, -story_resolve_planet(game, 0x1f6c, 0), 5);
        story_add_ships(game, 0x20ef, 2, 5);
        story_add_ships(game, 0x20ef, 3, 2);
        fleet = story_resolve_fleet(game, 0x20ef, 0);
        n = std::cos(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
            at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        n2 = std::sin(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
             at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        fleet_set_order(game, fleet, 1, 0, order_arg(n), order_arg(n2));
    }
    if (timer_expired(m, 0x20f4)) {
        text2 = game.keyed.get(5, 0x2096);
        story_new_fleet(game, text2, 0xa, 0x20f0, 0.04f, -story_resolve_planet(game, 0x1f6c, 0), 5);
        story_add_ships(game, 0x20f0, 2, 5);
        story_add_ships(game, 0x20f0, 3, 2);
        fleet = story_resolve_fleet(game, 0x20f0, 0);
        n = std::cos(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
            at<float>(m, g_PlanetXCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        n2 = std::sin(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Angle)) * 3.141592 / 180.0) * 300.0 +
             at<float>(m, g_PlanetYCoordinates_Array, m.at<int32_t>(g_StoryNewFleet_Planet) * 0x188);
        fleet_set_order(game, fleet, 1, 0, order_arg(n), order_arg(n2));
    }
    if (timer_expired(m, 0x20ee)) {
        story_new_message(game, 0x20ef, 0);
        story_win_mission(game, 0, true);
    }
    if (story_space_battle_ended(m, 0) && story_resolve_fleet(game, 0x20ee, 0) == 0 &&
        story_resolve_fleet(game, 0x20ef, 0) == 0 && story_resolve_fleet(game, 0x20f0, 0) == 0) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 0 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x20ee) {
        story_delete_fleet(game, 0x20ee);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 0 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x20ef) {
        story_delete_fleet(game, 0x20ef);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 0 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x20f0) {
        story_delete_fleet(game, 0x20f0);
    }
}

// 844 (0x62df9e)
void script_844(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, fleet = 0, fleet2 = 0, planet = 0, fleet3 = 0, planet2 = 0;
    float n = 0, n2 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        empire = story_pick_empire(game, 0, 0, 0);
        story_set_var(m, 0x2101, empire);
        story_set_var(m, 0x2100, story_pick_empire(game, empire, 0, 0));
        story_new_message(game, 0x20f9, 0);
        story_new_fleet(game, game.keyed.get(5, 0x20fb), 0xa, 0x20fb, 8.0f, 1, 0);
        story_add_ships(game, 0x20fb, 3, 3);
        story_add_ships(game, 0x20fb, 2, 0xa);
        empire_known_planet_centre(game, player(m), n, n2);
        fleet = story_resolve_fleet(game, 0x20fb, 0);
        fleet_set_order(game, fleet, 1, 0, order_arg(static_cast<float>(2.0f * n - get<float>(game.fleet(fleet) + 0x30))),
                        order_arg(static_cast<float>(2.0f * n2 - get<float>(game.fleet(fleet) + 0x34))));
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 0 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x20fb) {
        story_new_message(game, 0x20fa, 0);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2101)));
        story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x2100)));
        story_delete_fleet(game, 0x20fb);
        story_start_timer(game, 0x20f9, 0x5a);
    }
    if (story_battle_started_with(game, 0x20fb)) {
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 0;
    }
    if (story_space_battle_lost(game, 0x20fb)) {
        story_new_message(game, 0x20fb, 0);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2101)));
        story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x2100)));
        story_delete_fleet(game, 0x20fb);
        story_start_timer(game, 0x20f9, 0x5a);
    }
    if (timer_expired(m, 0x20f9)) {
        if (at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x2100)) == 0) {
            throw StoryCheckFailed("check");
        }
        if (at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0x2101)) == 0) {
            throw StoryCheckFailed("check");
        }
        text = game.keyed.get(5, 0x20f9);
        fleet2 = story_new_fleet(game, text, 9, 0x20f9, 6.0f, 2, story_resolve_planet(game, -story_get_var(m, 0x2101), 0));
        planet = story_resolve_planet(game, -story_get_var(m, 0x2100), 0);
        story_add_planet_id(m, planet, 0x20f9);
        fleet_set_order(game, fleet2, 1, 1, order_arg(static_cast<double>(planet)), 0);
        story_set_var(m, 0x20f9, 1);
    }
    if (story_battle_started_with(game, 0x20f9)) {
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
        m.at<int32_t>(g_StoryBattle_NoPlayerRetreat) = 1;
    }
    if (story_space_battle_lost(game, 0x20f9)) {
        story_new_message(game, 0x20fc, 0);
        player_money(game, 100000.0);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x20f9) != 0) {
        fleet3 = story_resolve_fleet(game, 0x20f9, 0);
        if (fleet3 == 0) {
            story_win_mission(game, 0, true);
        } else if (at<int32_t>(m, g_EmpirePlanetCount, story_get_var(m, 0x2100) * 4) < 1) {
            story_delete_fleet(game, -fleet3);
            story_win_mission(game, 0, true);
        } else if (get<int16_t>(game.fleet(fleet3) + 0x40) != 1 || get<int16_t>(game.fleet(fleet3) + 0x42) != 1 ||
                   at<uint8_t>(m, g_PlanetOwnerIDs, ftol(get<float>(game.fleet(fleet3) + 0x44)) * 0x188) !=
                       story_get_var(m, 0x2100)) {
            planet2 = story_resolve_planet(game, 0x20f9, 0);
            if (at<uint8_t>(m, g_PlanetOwnerIDs, planet2 * 0x188) != story_get_var(m, 0x2100)) {
                story_remove_planet_id(game, 0x20f9);
                planet2 = story_resolve_planet(game, -story_get_var(m, 0x2100), 0);
                story_add_planet_id(m, planet2, 0x20f9);
            }
            fleet_set_order(game, fleet3, 1, 1, order_arg(static_cast<double>(planet2)), 0);
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x20f9, 0)) {
        story_delete_fleet(game, 0x20f9);
        story_win_mission(game, 0, true);
    }
}

// 850 (0x62e8ab)
void script_850(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, n = 0, i = 0, i2 = 0, n2 = 0, n3 = 0, value = 0, n4 = 0, i3 = 0, n10 = 0, n11 = 0;
    std::string text, text2;
    OfferPick pick;
    if (story_just_started(game, 0)) {
        empire = empire_pick_random_at_peace(game, 5, 0);
        story_set_var(m, 0x213d, empire);
        if (empire == 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x213b, 0);
        if (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + empire) == 0) {
            discover_empire(game, empire);
        }
        increment_empire_statistic(game, empire, -1);
        n = story_find_player_planets_nearest_empire(game, empire);
        if (n == 0) {
            throw StoryCheckFailed("check");
        }
        if (story_get_var(m, 0x1f41) == 2) {
            story_new_message(game, 0x14be, 0x64);
        } else {
            story_new_message(game, 0x14bf, 0x64);
            story_message_sender(m, story_get_var(m, 0x213d));
        }
        story_set_message_param(game, 4, race_name(game, story_get_var(m, 0x213d)));
        for (i = 0; i < 3; i++) {
            story_add_planet_id(m, at<int32_t>(m, 0x0, n + i * 4), i + 0x2134);
            story_set_message_param(game, i + 1, planet_name(game, at<int32_t>(m, 0x0, n + i * 4)));
        }
    }
    if ((message_answered(m, 0x14be, 2)) || (message_answered(m, 0x14bf, 2))) {
        story_set_var(m, 0x14be, 1);
        story_get_var(m, 0x213d);
        for (i2 = 0; i2 < 3; i2++) {
            story_tag_planet(game, i2 + 0x2134, 0xc8, -1);
        }
        m.at<int32_t>(g_Story_FoodExportTotal) = 0;
        story_start_timer(game, 0x1fae, 0x1e);
    }
    if ((message_answered(m, 0x14be, 3)) || (message_expired(m, 0x14be))) {
        story_set_var(m, 0x14be, 0);
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x14bf, 3)) || (message_expired(m, 0x14bf))) {
        story_set_var(m, 0x14be, 0);
        story_start_timer(game, 0x14bf, 0x12c);
    }
    if (timer_expired(m, 0x1fae)) {
        n2 = ftol(static_cast<double>(m.at<int32_t>(g_Story_FoodExportTotal)) * 1.2 / static_cast<double>(0xa));
        n3 = m.at<int32_t>(g_Story_FoodExportTotal) / 0xa;
        player_money(game, static_cast<double>(n2));
        m.at<int32_t>(g_Story_FoodExportTotal) = 0;
        value = story_get_var(m, 0x1fae);
        value++;
        story_set_var(m, 0x1fae, value);
        text = text_format(game.keyed.get(5, 0x2135), n3, n2);
        show_notification(game, text, 1, false, false);
        if (value == 0x54) {
            story_win_mission(game, 0, true);
        } else if (value == 0xc) {
            story_set_var(m, 0x213c, 1);
            story_new_message(game, 0x1fb0, 0x64);
            story_message_sender(m, story_get_var(m, 0x16b1));
            story_set_event_param(game, 3, n3);
            story_set_event_param(game, 4, n2);
        } else {
            story_start_timer(game, 0x1fae, 0x1e);
            if (story_get_var(m, 0x213c) == 0 && game.rng.draw(5, 1, 6) == 1) {
                story_set_var(m, 0x213c, 1);
                story_start_timer(game, 0x14c1, 0xd);
            }
        }
    }
    if (message_answered(m, 0x1fb0, 2)) {
        story_set_var(m, 0x1fae, 0);
        story_start_timer(game, 0x1fae, 0x1e);
    }
    if ((message_answered(m, 0x1fb0, 3)) || (message_expired(m, 0x1fb0))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x14c1)) {
        n4 = 0;
        pick = OfferPick{5};
        for (i3 = 1; i3 <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i3++) {
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i3 * 0x4c) == 1 &&
                pick.offer(game, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + i3 * 0x4c) + 1) != 0) {
                n4 = i3;
            }
        }
        story_new_message(game, 0x14c8, 0x64);
        story_message_sender(m, (n4 != 0 ? at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + n4 * 0x4c) : 1));
        story_set_var(m, 0x2136, n4);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x213d)));
        if (n4 != 0) {
            text2 = text_at(m, player(m) * 0x3dc + n4 * 0x4c + 0x993f30);
        } else {
            text2 = game.keyed.get(5, 0x2136);
        }
        story_set_message_param(game, 2, text2);
        enable_spy_mission(game, 0x2135);
    }
    if (message_answered(m, 0x14c8, 2) && story_get_var(m, 0x2136) != 0) {
        send_player_command(game, 0x49, {story_get_var(m, 0x2136), spy_mission_from_story_id(game, 0x2135), 0, 0, 0, 10});
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2135) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2135) {
        if (is_spy_mission_enabled(game, 0x2135) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 4, 0x1e, 0x1e, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            if (story_get_var(m, 0x1f78) == 0) {
                story_new_message(game, 0x14c9, 0);
                story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
                story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x213d)));
                story_set_message_param(game, 2,
                                        text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c + 0x993f30));
                story_timer_stop(game, 0x14bf);
                story_timer_stop(game, 0x1fae);
                story_start_timer(game, 0x14c2, 0x8c);
            } else {
                story_new_message(game, 0x14ca, 0x78);
                story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
                story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x213d)));
                story_set_message_param(game, 2,
                                        text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c + 0x993f30));
            }
            remove_spy_mission(game, 0x2135);
        }
    }
    if (timer_expired(m, 0x14bf)) {
        story_set_var(m, 0x1f77, 1);
    }
    if (story_ground_battle_started_at(game, 0, 0) && story_get_var(m, 0x1f77) == 1 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_StoryTrig_GroundPlanet) * 0x188) == player(m)) {
        n10 = m.at<int32_t>(g_StoryTrig_GroundPlanet);
        n11 = 0;
        for (GroundUnit* unit : ground_groups(game, n10)) {
            if (unit != nullptr && unit->get<int32_t>(0x194) == player(m) && game.rng.draw(5, 0, 1) != 0) {
                unit->set(0x188, unit->get<uint32_t>(0x188) | 4);
                story_set_var(m, 0x1f78, 1);
                n11 = 1;
            }
        }
        if (n11 != 0 && story_get_var(m, 0x213b) == 0) {
            story_start_timer(game, 0x213b, 2);
            story_set_var(m, 0x213b, 1);
        }
    }
    if (timer_expired(m, 0x213b)) {
        story_new_message(game, 0x14d0, 0);
        story_play_video(game, game.keyed.get(6, 0x14d0));
        story_start_timer(game, 0x14c2, 0x190);
    }
    if (timer_expired(m, 0x14c2)) {
        story_new_message(game, 0x14d1, 0);
        story_set_var(m, 0x1f77, 0);
        player_money(game, -2000.0);
        story_win_mission(game, 0, true);
    }
}

// 852 (0x62fb92)
void script_852(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0;
    OfferPick pick;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x1fa4, 0x320);
        m.at<int32_t>(g_Story_LabShareEmpire) = story_get_var(m, 0x2149);
        increment_empire_statistic(game, story_get_var(m, 0x2149), -1);
        story_start_timer(game, 0x2148, 0x190);
        story_set_var(m, 0x2083, 0);
    }
    if (trig(m, g_StoryTrig_DailyTick) && diplomacy_is_below_peace(m, player(m), story_get_var(m, 0x2149)) != 0) {
        story_new_message(game, 0x177b, 0);
        story_message_sender(m, story_get_var(m, 0x2149));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2149)));
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x1fa4)) {
        story_new_message(game, 0x191d, 0);
        story_message_sender(m, story_get_var(m, 0x2149));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2149)));
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2148)) {
        n = 0;
        pick = OfferPick{5};
        for (i = 1; i <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i++) {
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i * 0x4c) == 1 &&
                pick.offer(game, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + i * 0x4c) + 1) != 0) {
                n = i;
            }
        }
        if (n != 0) {
            story_set_var(m, 0x214a, n);
            story_new_message(game, 0x1a2d, 0x64);
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + n * 0x4c));
            story_set_var(m, 0x214b, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + n * 0x4c));
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2149)));
            story_set_message_param(game, 2, text_at(m, player(m) * 0x3dc + n * 0x4c + 0x993f30));
        } else {
            story_increment_var(game, 0x2148);
            if (story_get_var(m, 0x2148) < 0xa) {
                story_start_timer(game, 0x2148, 0x14);
            }
        }
    }
    if (message_answered(m, 0x1a2d, 2) && story_get_var(m, 0x214a) != 0) {
        enable_spy_mission(game, 0x2149);
        send_player_command(game, 0x49, {story_get_var(m, 0x214a), spy_mission_from_story_id(game, 0x2149), 0, 0, 0, 10});
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2149) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x2149) {
        if (is_spy_mission_enabled(game, 0x2149) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 1;
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x2149);
            story_new_message(game, 0x1a2f, 0x78);
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2149)));
            story_message_sender(m, at<uint8_t>(m, g_Spy_Race, player(m) * 0x3dc + m.at<int32_t>(g_StorySpy_Slot) * 0x4c));
        }
    }
    if (message_answered(m, 0x1a2f, 2)) {
        story_start_timer(game, 0x1a31, 0x19);
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
    }
    if (timer_expired(m, 0x1a31)) {
        story_new_message(game, 0x1a35, 0);
        diplomacy_set_war(game, player(m), story_get_var(m, 0x2149));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x2149)));
        story_message_sender(m, story_get_var(m, 0x2149));
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x1a32)) {
        m.at<int32_t>(g_Story_LabShareEmpire) = 0;
        story_new_message(game, 0x1a34, 0);
        story_message_sender(m, story_get_var(m, 0x2149));
        diplomacy_set_war(game, player(m), story_get_var(m, 0x2149));
        story_win_mission(game, 0, true);
    }
}

// 860 (0x6344be)
void script_860(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0, n4 = 0, i2 = 0, planet = 0, n5 = 0, n6 = 0;
    std::string text;
    if (story_just_started(game, 0)) {
        if (m.at<uint8_t>(0x99c621) == 0 || m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        increment_empire_statistic(game, 1, -1);
        story_new_message(game, 0x2198, 0);
        story_start_timer(game, 0x2198, 0x50);
        discover_empire(game, 1);
        if (diplomacy_is_below_peace(m, player(m), 1) != 0) {
            diplomacy_set_peace(game, player(m), 1);
        }
    }
    if (timer_expired(m, 0x2198)) {
        n = 1;
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        n2 = story_find_player_planets_nearest_empire(game, n);
        if (n2 == 0) {
            throw StoryCheckFailed("check");
        }
        for (i = 0; i < 3; i++) {
            story_add_planet_id(m, at<int32_t>(m, 0x0, n2 + i * 4), i + 0x2198);
        }
        story_new_message(game, 0x2199, 0x64);
        story_set_message_param(game, 1, planet_name(game, at<int32_t>(m, 0x0, n2)));
        story_set_message_param(game, 2, planet_name(game, at<int32_t>(m, 0x4, n2)));
        story_set_message_param(game, 3, planet_name(game, at<int32_t>(m, 0x8, n2)));
        story_set_message_param(game, 4, text_at(m, player(m) * 0xb + 0x990c28));
        story_set_message_param(game, 5, race_name(game, player(m)));
    }
    if ((message_answered(m, 0x2199, 5)) || (message_expired(m, 0x2199))) {
        story_start_timer(game, 0x219a, 0x12c);
    }
    n3 = 0;
    if (message_answered(m, 0x2199, 6)) {
        n3 = 1;
    }
    if (message_answered(m, 0x2199, 7)) {
        n3 = 2;
    }
    if (message_answered(m, 0x2199, 8)) {
        n3 = 3;
    }
    if (message_answered(m, 0x2199, 9)) {
        n3 = 4;
    }
    if (n3 != 0) {
        story_set_var(m, 0x219e, 1);
        story_start_timer(game, 0x2199, 0x1e);
        n4 = n3 + 0xc8;
        for (i2 = 0; i2 < 3; i2++) {
            planet = story_resolve_planet(game, i2 + 0x2198, 0);
            if (at<uint8_t>(m, g_PlanetOwnerIDs, planet * 0x188) == player(m)) {
                story_tag_planet(game, -planet, n4, -1);
            }
        }
        m.at<int32_t>(g_Story_FoodExportTotal) = 0;
        story_add_special_diplomacy(game, 0x2199, 1);
    }
    if (trig(m, g_StoryTrig_DiplomacyAnswer) && m.at<int32_t>(g_StoryTrig_DiploAnswerID) == 0x2199) {
        story_timer_stop(game, 0x2199);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x2199)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        n5 = ftol(static_cast<double>(m.at<int32_t>(g_Story_FoodExportTotal)) * 1.2 / static_cast<double>(0xa));
        n6 = m.at<int32_t>(g_Story_FoodExportTotal) / 0xa;
        player_money(game, static_cast<double>(n5));
        m.at<int32_t>(g_Story_FoodExportTotal) = 0;
        if (story_get_var(m, 0x2198) < 0xb) {
            text = text_format(game.keyed.get(5, 0x2199), n6, n5);
            show_notification(game, text, 1, false, false);
            story_increment_var(game, 0x2198);
            story_start_timer(game, 0x2199, 0x1e);
        } else {
            story_new_message(game, 0x219c, 0);
            story_set_event_param(game, 1, n6);
            story_set_event_param(game, 2, n5);
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x219a)) {
        story_win_mission(game, 0, true);
    }
}

// 861 (0x634e04)
void script_861(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (m.at<uint8_t>(0x99c621) == 0 || m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        increment_empire_statistic(game, 1, -1);
        story_new_message(game, 0x21a2, 0);
        enable_spy_mission(game, 0x21a3);
        story_update_objective(game, 0x21a3, {}, 1);
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 1 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x21a3) {
        m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 1, 0x1e, 0x32, 0x64, 1) == 0;
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 2 &&
        m.at<int32_t>(g_StorySpy_MissionStoryId) == 0x21a3) {
        if (is_spy_mission_enabled(game, 0x21a3) == 0) {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = 0;
        } else {
            m.at<int32_t>(g_StoryActiveDialogueAnswerID) = calculate_spy_chance(game, 2, 0x32, 0x14, 0x64, 1);
        }
        if (m.at<int32_t>(g_StoryActiveDialogueAnswerID) != 0) {
            remove_spy_mission(game, 0x21a3);
            story_highlight_objective(game, 0x21a3);
            if (story_get_var(m, 0x21a2) != 5) {
                story_new_message(game, 0x21a3, 0xc8);
            } else {
                story_start_timer(game, 0x21a4, 0xa);
            }
        }
    }
    if ((message_answered(m, 0x21a3, 2)) || (message_answered(m, 0x21a3, 4))) {
        player_money(game, 200000.0);
        story_start_timer(game, 0x21a3, 0x64);
    }
    if ((message_answered(m, 0x21a3, 3)) || (message_answered(m, 0x21a3, 5))) {
        story_start_timer(game, 0x21a4, 0x64);
    }
    if (message_expired(m, 0x21a3)) {
        story_start_timer(game, 0x21a4, 0xa);
    }
    if (timer_expired(m, 0x21a4)) {
        story_new_message(game, 0x21a4, 0);
        story_start_timer(game, 0x21a3, 0x64);
    }
    if (timer_expired(m, 0x21a3)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        if (m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x21a5, 0x78);
        story_set_message_param(game, 1, text_at(m, m.at<int32_t>(g_Empire_RaceNames_Krahen)));
    }
    if (message_answered(m, 0x21a5, 2)) {
        story_set_var(m, 0x21a3, 1);
        if (at<uint8_t>(m, g_DiplomacyMatrix_RelationType_E0E1, player(m) * 0x2d2) < 4) {
            diplomacy_set_peace(game, player(m), 1);
        }
        diplomacy_set_war(game, player(m), 5);
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0x21a5, 3)) || (message_expired(m, 0x21a5))) {
        story_set_var(m, 0x21a3, 0);
        if (at<uint8_t>(m, 0x9fc233, player(m) * 0x2d2) < 4) {
            diplomacy_set_peace(game, player(m), 5);
        }
        diplomacy_set_war(game, player(m), 1);
        story_win_mission(game, 0, true);
    }
}

// 862 (0x63554a)
void script_862(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0, fleet = 0, planet = 0, n6 = 0, n7 = 0, i2 = 0, n8 = 0, n9 = 0, n10 = 0, fleet2 = 0,
            fleet3 = 0, design = 0, design2 = 0, i3 = 0;
    float n4 = 0, n5 = 0, n11 = 0, n12 = 0;
    if (story_just_started(game, 0)) {
        if (m.at<uint8_t>(0x99c621) == 0 || m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        m.at<int32_t>(g_Campaign_ProtectKrahen) = 0;
        m.at<int32_t>(g_Campaign_ProtectSolarians) = 0;
        diplomacy_set_war(game, 1, 5);
        story_set_var(m, 0x21cb, 1);
        n = 5;
        n2 = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == n &&
                at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0 &&
                (n2 == 0 || at<int32_t>(m, g_Planet_Population, n2 * 0x188) > at<int32_t>(m, g_Planet_Population, i * 0x188))) {
                n2 = i;
            }
        }
        i = n2;
        if (i == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, i, 0x21ac);
        story_fail_objective(game, 0x21ac);
        story_new_fleet(game, game.keyed.get(5, 0x21ad), n, 0x21ad, 0.12f, -i, 0);
        story_add_ships(game, 0x21ad, story_get_or_add_race_design(game, n, 0x21ad, 3), 0x32);
        story_new_message(game, 0x21ac, 0);
        story_set_message_param(game, 1, planet_name(game, i));
        planet_set_story_locks(game, 0x21ac, true);
        diplomacy_set_alliance(game, player(m), 1);
    }
    if (message_viewed(m, 0x21ac)) {
        story_update_objective(game, 0x21ad, {planet_name(game, story_resolve_planet(game, 0x21ac, 0))}, 1);
        story_set_var(m, 0x21b4, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        n3 = 5;
        if (story_resolve_planet(game, -1, 1) == 0 && story_resolve_fleet(game, -1, 0) == 0 && story_get_var(m, 0x21ad) == 0) {
            story_set_var(m, 0x21ad, 1);
            story_release_fleet(game, 0x21ad);
            story_win_mission(game, 0, true);
        } else if (story_resolve_planet(game, -n3, 0) == 0 && story_resolve_fleet(game, -n3, 0) == 0) {
            story_win_mission(game, 0, true);
        } else {
            fleet = story_resolve_fleet(game, 0x21ad, 0);
            planet = story_resolve_planet(game, 0x21ac, 0);
            if (fleet == 0 && story_get_var(m, 0x21b4) != 0) {
                story_highlight_objective(game, 0x21ad);
                story_set_var(m, 0x21b4, 0);
            }
            if ((fleet == 0 || !(distance_2d(get<float>(game.fleet(fleet) + 0x30), get<float>(game.fleet(fleet) + 0x34),
                                             at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188),
                                             at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188)) <= 100.0f)) &&
                story_get_var(m, 0x21ad) < 1) {
                story_set_var(m, 0x21ad, 2);
                point_on_line(n4, n5, at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188),
                              at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188),
                              (fleet != 0 ? get<float>(game.fleet(fleet) + 0x30) : 0.0f),
                              (fleet != 0 ? get<float>(game.fleet(fleet) + 0x34) : 0.0f), -50.0f);
                story_create_fleet(game, game.keyed.get(5, 0x21af), 1, 0x21af, ftol(n4), ftol(n5), 0.07f);
                story_fleet_bit(game, 0x21af, 0x53, 2, true);
                story_add_ships(game, 0x21af, 3, 0x14);
                story_add_units(game, 0x21af, 1, 0x14);
                story_fleet_go_to_planet(game, 0x21af, 0x21ac);
                story_fleet_to_fleet(game, 0x21ad, 0x21af);
            }
            if (fleet != 0 && story_get_var(m, 0x21ad) < 2) {
                n6 = 0x640;
                n7 = 0;
                for (i2 = 1; i2 <= m.at<int32_t>(g_FleetCount); i2++) {
                    if (get<uint8_t>(game.fleet(i2) + 0x15) == player(m)) {
                        n8 = ftol(get<float>(game.fleet(fleet) + 0x30) - get<float>(game.fleet(i2) + 0x30));
                        n9 = ftol(get<float>(game.fleet(fleet) + 0x34) - get<float>(game.fleet(i2) + 0x34));
                        n10 = ftol(static_cast<double>(n8 * n8) + static_cast<double>(n9 * n9));
                        if (n10 < n6) {
                            n6 = n10;
                            n7 = i2;
                        }
                    }
                }
                if (n7 != 0) {
                    fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(n7)), 0);
                } else {
                    point_on_line(n11, n12, at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188),
                                  at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188), get<float>(game.fleet(fleet) + 0x30),
                                  get<float>(game.fleet(fleet) + 0x34), 30.0f);
                    fleet_set_order(game, fleet, 1, 0, order_arg(n11), order_arg(n12));
                }
            } else if (story_get_var(m, 0x21ad) == 3) {
                if (fleet == 0) {
                    story_win_mission(game, 0, true);
                } else {
                    fleet2 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet) + 0x30)),
                                                      ftol(get<float>(game.fleet(fleet) + 0x34)), player(m));
                    if (fleet2 != 0) {
                        fleet_set_order(game, fleet, 2, 2, order_arg(static_cast<double>(fleet2)), 0);
                    }
                }
            }
        }
    }
    if (story_fleet_arrived_at_planet(game, 0x21af, 0x21ac)) {
        story_delete_fleet(game, 0x21af);
        story_set_var(m, 0x21ad, 3);
        story_set_planet_owner(game, story_resolve_planet(game, 0x21ac, 0), 1, -1);
        planet_set_story_locks(game, 0x21ac, false);
        planet_remove_info_tag(game, story_resolve_planet(game, 0x21ac, 0), -0x21ac, false);
        fleet3 = story_resolve_fleet(game, 0x21ad, 0);
        if (fleet3 != 0) {
            put<int32_t>(game.fleet(fleet3) + 0x3c, 0x3db851ec);
            design = story_get_or_add_race_design(game, 5, 0x21ad, 3);
            design2 = story_get_or_add_race_design(game, 5, 0x21ae, 3);
            for (i3 = 0; i3 < m.at<int32_t>(g_FleetUnitCount); i3++) {
                if (get<int16_t>(game.fleet_unit(i3) + 2) == design && get<int16_t>(game.fleet_unit(i3) + 0) == fleet3) {
                    put<int16_t>(game.fleet_unit(i3) + 2, static_cast<int16_t>(design2));
                }
            }
            cleanup_game_resources(game);
        }
        story_new_message(game, 0x21ad, 0);
        story_highlight_objective(game, 0x21ad);
    }
    if (story_ground_battle_started_at(game, 0, 0x21ac)) {
        m.at<int32_t>(g_Story862_GroundFlag_Unused) = 1;
        fleet_delete(game, m.at<int32_t>(g_StoryTrig_GroundFleet));
        if (story_get_var(m, 0x21ae) == 0) {
            story_set_var(m, 0x21ae, 1);
            story_new_message(game, 0x21b0, 0);
            story_set_message_param(game, 0x21b0, planet_name(game, story_resolve_planet(game, 0x21ae, 0)));
        }
    }
}

// 863 (0x63623e)
void script_863(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, i = 0, n4 = 0, n5 = 0, planet = 0, n8 = 0, n9 = 0, i2 = 0, planet2 = 0;
    std::string text, text2;
    float n6 = 0, n7 = 0, n10 = 0, n11 = 0;
    if (story_just_started(game, 0)) {
        if (m.at<uint8_t>(0x99c621) == 0 || m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x21bf, 1);
        n = 1;
        if (story_resolve_planet(game, -5, 1) == 0) {
            story_win_mission(game, 0, true);
        } else {
            n2 = 0;
            n3 = 0;
            for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
                if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == n &&
                    at<int16_t>(m, g_Empire_PlanetKnowledge_Map, i * 0x188 + player(m) * 2) >= 0) {
                    n4 = planet_distance_to_empire(m, i, 5);
                    if (n2 == 0 || n3 > n4) {
                        n3 = n4;
                        n2 = i;
                    }
                }
            }
            if (n2 == 0) {
                story_win_mission(game, 0, true);
            } else {
                story_add_planet_id(m, n2, 0x21b7);
                story_new_message(game, 0x21b6, 0);
                story_start_timer(game, 0x21b6, 0x168);
                text = text_format(std::string("%d.%2d.%2d"), m.at<int32_t>(g_Game_CurrentYear) + 1,
                                   m.at<int32_t>(g_Game_CurrentMonth), m.at<int32_t>(g_Game_CurrentDay));
                story_update_objective(game, 0x21b7, {text}, 1);
            }
        }
    }
    if (timer_expired(m, 0x21b6)) {
        story_highlight_objective(game, 0x21b7);
        if (!(get_empire_money(game, player(m), 0) <= 500000.0)) {
            story_new_message(game, 0x21b7, 0);
            story_start_timer(game, 0x21b7, 0x50);
            player_money(game, -500000.0);
            story_new_fleet(game, game.keyed.get(5, 0x21be), 1, 0x21b7, 0.09f, 2, 0);
            story_release_fleet(game, 0x21b7);
        } else {
            story_new_message(game, 0x21b8, 0);
            story_start_timer(game, 0x21b8, 0x28);
        }
    }
    if (timer_expired(m, 0x21b7)) {
        n5 = m.at<int32_t>(g_EmpirePlanetCount_Krahen);
        if (n5 >= 3) {
            empire_known_planet_centre(game, player(m), n6, n7);
            planet = get_nearest_object(game, ftol(n6), ftol(n7), 5);
            if (planet == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, planet, 0x21b9);
            planet_set_story_locks(game, -planet, true);
            story_add_end_action(game, 8, planet, 0x35f);
            story_new_message(game, 0x21b9, 0);
            story_set_message_param(game, 1, planet_name(game, planet));
            story_start_timer(game, 0x21b9, 0x14);
            story_update_objective(game, 0x21b8, {planet_name(game, planet)}, 1);
        } else if (n5 >= 1) {
            story_start_timer(game, 0x21b9, 0x14);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (timer_expired(m, 0x21b8)) {
        n8 = m.at<int32_t>(g_EmpirePlanetCount_Krahen);
        if (n8 >= 6) {
            n9 = story_find_krahen_planets_nearest_player(game);
            if (n9 == 0) {
                throw StoryCheckFailed("check");
            }
            story_new_message(game, 0x21ba, 0);
            text2 = std::string();
            for (i2 = 0; i2 < 4; i2++) {
                story_set_message_param(game, i2 + 2, planet_name(game, at<int32_t>(m, 0x0, n9 + i2 * 4)));
                story_add_planet_id(m, i2 + 0x21b8, at<int32_t>(m, 0x0, n9 + i2 * 4));
                planet_set_story_locks(game, -at<int32_t>(m, 0x0, n9 + i2 * 4), true);
                story_add_end_action(game, 8, at<int32_t>(m, 0x0, n9 + i2 * 4), 0x35f);
                if (!text2.empty()) {
                    text2 += std::string(", ");
                }
                text2 += planet_name(game, at<int32_t>(m, 0x0, n9 + i2 * 4));
            }
            story_update_objective(game, 0x21b9, {text2}, 1);
            story_start_timer(game, 0x21ba, 0x14);
            story_set_var(m, 0x21ba, 1);
        } else if (n8 >= 3) {
            empire_known_planet_centre(game, player(m), n10, n11);
            planet2 = get_nearest_object(game, ftol(n10), ftol(n11), 5);
            if (planet2 == 0) {
                throw StoryCheckFailed("check");
            }
            story_add_planet_id(m, planet2, 0x21b9);
            planet_set_story_locks(game, -planet2, true);
            story_add_end_action(game, 8, planet2, 0x35f);
            story_new_message(game, 0x21b9, 0);
            story_set_message_param(game, 1, planet_name(game, planet2));
            story_start_timer(game, 0x21b9, 0x14);
            story_set_var(m, 0x21b9, 0);
            story_update_objective(game, 0x21b8, {planet_name(game, planet2)}, 1);
        } else {
            story_start_timer(game, 0x21b8, 0x14);
        }
    }
    if ((timer_expired(m, 0x21b9)) || (story_ground_battle_ended_at(game, 0, 0) && story_timer_days_left(game, 0x21b9) != 0)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x21b9, 0) * 0x188) != 5) {
            story_new_message(game, 0x21bb, 0);
            story_start_timer(game, 0x21bb, 0x14);
            story_set_var(m, 0x21b9, 0);
            story_highlight_objective(game, 0x21b8);
        } else {
            story_start_timer(game, 0x21b9, 0x14);
        }
    }
    if ((timer_expired(m, 0x21ba)) || (story_ground_battle_ended_at(game, 0, 0) && story_timer_days_left(game, 0x21ba) != 0)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x21b8, 0) * 0x188) != 5 &&
            at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x21b9, 0) * 0x188) != 5 &&
            at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x21ba, 0) * 0x188) != 5 &&
            at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x21bb, 0) * 0x188) != 5) {
            if (m.at<uint8_t>(0x99c625) != 0) {
                story_new_message(game, 0x21bb, 0);
                story_highlight_objective(game, 0x21b9);
                story_start_timer(game, 0x21bb, 0x14);
            } else {
                story_start_timer(game, 0x21bb, 1);
            }
            story_set_var(m, 0x21ba, 0);
        } else {
            story_start_timer(game, 0x21ba, 0x14);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x21bf) != 0 && m.at<uint8_t>(0x99c625) == 0) {
        story_new_message(game, 0x21bc, 0);
        story_start_timer(game, 0x21bc, 0xa);
        story_set_var(m, 0x21bf, 0);
    }
    if (timer_expired(m, 0x21bc)) {
        story_new_message(game, 0x21bd, 0);
        story_start_timer(game, 0x21be, 2);
    }
    if (timer_expired(m, 0x21be)) {
        story_play_video(game, std::string("politikus_win.bik"));
        story_play_video(game, std::string("misc/end_campaign_win.bik"));
        game_win(game, false);
        story_win_mission(game, 0, true);
    }
}

// 864 (0x636ffc)
void script_864(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, n3 = 0, n4 = 0;
    if (story_just_started(game, 0)) {
        if (m.at<uint8_t>(0x99c621) == 0 || m.at<uint8_t>(0x99c625) == 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0x21cb, 0);
        story_new_message(game, 0x21c0, 0);
        story_start_timer(game, 0x21c0, 0xc8);
        diplomacy_set_alliance(game, player(m), 5);
    }
    if (trig(m, g_StoryTrig_DailyTick) && diplomacy_is_below_peace(m, player(m), 5) != 0 && story_get_var(m, 0x210c) == 0) {
        story_set_var(m, 0x210c, 1);
        story_new_message(game, 0x21c9, 0);
        story_start(game, 0x362, false);
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0x21c0)) {
        if (!(get_empire_money(game, player(m), 0) <= 100000.0)) {
            story_new_message(game, 0x21c1, 0);
            story_set_message_param(game, 1, text_at(m, m.at<int32_t>(g_Empire_RaceNames_Krahen)));
        } else {
            story_start_timer(game, 0x210c, 0x34);
        }
    }
    if (message_answered(m, 0x21c1, 2)) {
        n = ftol(get_empire_money(game, player(m), 0) * 0.75);
        player_money(game, static_cast<double>(-n));
        n2 = 5;
        goto L637308;
        n2 = player(m);
    L637308:;
        add_empire_money(game, n2, -1, static_cast<double>(n));
    }
    if (message_answered(m, 0x21c1, 3)) {
        n3 = ftol(get_empire_money(game, player(m), 0) * 0.4);
        player_money(game, static_cast<double>(-n3));
        n4 = 5;
        goto L637436;
        n4 = player(m);
    L637436:;
        add_empire_money(game, n4, -1, static_cast<double>(n3));
    }
    if ((message_answered(m, 0x21c1, 4)) || (message_expired(m, 0x21c1))) {
        story_start_timer(game, 0x21c0, 0x64);
    }
    if (message_answered(m, 0x21c4, 2)) {
        story_start_timer(game, 0x21c2, 0x3c);
    }
    if ((message_answered(m, 0x21c4, 3)) || (message_expired(m, 0x21c4))) {
        story_start_timer(game, 0x21c3, 0xc8);
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 0 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0x21c2) {
        story_fleet_to_fleet(game, 0x21c2, 0x21c0);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            story_new_message(game, 0x21c5, 0);
            diplomacy_set_war(game, player(m), 5);
            story_win_mission(game, 0, true);
        } else if (m.at<uint8_t>(0x99c625) == 0) {
            story_new_message(game, 0x21c6, 0);
            story_set_var(m, 0x21d5, 1);
            story_start(game, 0x362, false);
            story_win_mission(game, 0, true);
        }
    }
}

// 865 (0x637767)
void script_865(Game& game)
{
    auto& m = game.mem;
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x21cb) != 0) {
        if (m.at<uint8_t>(0x99c625) == 0) {
            story_new_message(game, 0x21af, 0);
            story_win_mission(game, 0, true);
        } else if (m.at<uint8_t>(0x99c621) == 0) {
            if (!story_is_running(game, 0x195, 0)) {
                story_new_message(game, 0x21ae, 0);
                m.at<int32_t>(g_Story_BlockLastRivalSignal) = 1;
                story_start(game, 0x363, false);
            }
            story_win_mission(game, 0, true);
        }
    }
}

// 866 (0x637862)
void script_866(Game& game)
{
    auto& m = game.mem;
    if (trig(m, g_StoryTrig_DailyTick)) {
        if (story_get_var(m, 0x21d5) == 0) {
            if (m.at<uint8_t>(0x99c625) == 0) {
                story_new_message(game, 0x21c6, 0);
                story_set_var(m, 0x21d5, 1);
            } else if (m.at<uint8_t>(0x99c621) == 0) {
                if (!story_is_running(game, 0x195, 0)) {
                    story_new_message(game, 0x21ae, 0);
                    m.at<int32_t>(g_Story_BlockLastRivalSignal) = 1;
                    story_start(game, 0x363, false);
                }
                story_win_mission(game, 0, true);
            }
        } else if (m.at<uint8_t>(0x99c621) == 0) {
            story_new_message(game, 0x21c7, 0);
            story_win_mission(game, 0, true);
        }
    }
}

// 867 (0x637988)
void script_867(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x21df, 0x78);
    }
    if (timer_expired(m, 0x21df)) {
        m.at<int32_t>(g_Story_BlockLastRivalSignal) = 0;
        story_win_mission(game, 0, true);
    }
}

// 868 (0x637a51)
void script_868(Game& game)
{
    auto& m = game.mem;
    if (story_is_running(game, 0x364, 1)) {
        if (story_just_started(game, 0)) {
            story_set_var(m, 0x21e9, 0);
        }
    }
}

} // namespace ig2
