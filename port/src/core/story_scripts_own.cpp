// The story scripts of UpdateStoryState's pass (0x63c1c0): the scripts UpdateStoryState runs itself, in network games too
// (story.cpp), translated by tools/storydec.py from the original's code (what it cannot turn into C++, like the records built on
// the stack, is filled in by hand); the forms they are written in are in core/story_lib.h.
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

// 402 (0x63d0fe)
void script_402(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, days = 0, planet = 0;
    if (story_just_started(game, 0)) {
        m.at<int32_t>(g_Story_GigabombReady) = 1;
        story_set_var(m, 0xfb5, 0);
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x12 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_CurrentPlanetID) * 0x188) != 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, m.at<int32_t>(g_CurrentPlanetID) * 0x188) != player(m)) {
        m.at<int32_t>(g_Story_GigabombReady) = 0;
        story_start_timer(game, 0xfb6, 0x3c);
        n = m.at<int32_t>(g_CurrentPlanetID);
        story_set_var(m, 0xfb5, 1);
        story_add_planet_id(m, n, 0xfb5);
        story_update_objective(game, 0xfb5, {planet_name(game, n), std::to_string(0x3c)}, 1);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0xfb5) != 0) {
        story_highlight_objective(game, 0xfb5);
        days = story_timer_days_left(game, 0xfb6);
        planet = story_resolve_planet(game, 0xfb5, 0);
        if (at<uint8_t>(m, g_PlanetOwnerIDs, planet * 0x188) == 0) {
            story_win_mission(game, 0, true);
        } else if (days != 0) {
            story_update_objective(game, 0xfb5, {planet_name(game, planet), std::to_string(days)}, 1);
        } else {
            story_remove_planet(game, planet);
            story_play_video(game, game.keyed.get(6, 0xfb5));
            story_win_mission(game, 0, true);
        }
    }
}

// 404 (0x63e5bd)
void script_404(Game& game)
{
    auto& m = game.mem;
    int32_t fleet = 0, fleet2 = 0, n = 0, n2 = 0, n3 = 0, i = 0, n4 = 0, n5 = 0, n6 = 0, n7 = 0, n8 = 0, n9 = 0, i2 = 0, n10 = 0;
    if (story_just_started(game, 0)) {
        fleet = story_resolve_fleet(game, 0xfc9, 1);
        if (fleet == 0) {
            story_new_fleet(game, game.keyed.get(5, 0xfc9), 9, 0xfc9, 0.1f, 1, 0);
        } else {
            put<int32_t>(game.fleet(fleet) + 0x3c, 0x3dcccccd);
        }
        story_set_var(m, 0xfc9, m.at<int32_t>(g_Game_Clock) / 0x32);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        fleet2 = story_resolve_fleet(game, 0xfc9, 1);
        if (fleet2 != 0) {
            n = m.at<int32_t>(g_Game_Clock) / 0x32 * 0x28 - story_get_var(m, 0xfc9) * 0x28;
            n2 = 0;
            n3 = 0;
            for (i = 1; i <= m.at<int32_t>(g_FleetUnitCount); i++) {
                if (get<int16_t>(game.fleet_unit(i) + 2) != 0x7fff &&
                    get<uint8_t>(game.fleet(get<int16_t>(game.fleet_unit(i) + 0)) + 0x15) == player(m) &&
                    get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i) + 2)) + 0x1c) != 0) {
                    n4 = get<int16_t>(game.fleet_unit(i) + 0);
                    n5 = ftol(get<float>(game.fleet(fleet2) + 0x30) - get<float>(game.fleet(n4) + 0x30));
                    n6 = ftol(get<float>(game.fleet(fleet2) + 0x34) - get<float>(game.fleet(n4) + 0x34));
                    n7 = n5 * n5 + n6 * n6;
                    n8 =
                        get<int32_t>(
                            unit_design(game, player(m),
                                        get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i) + 2)) + 0x1c)) +
                            0x24) -
                        get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i) + 2)) + 0x24);
                    if (n8 > 0 && n8 <= n && (n2 == 0 || n3 > n7)) {
                        n2 = n4;
                        n3 = n7;
                    }
                }
            }
            if (n2 != 0) {
                fleet_set_order(game, fleet2, 1, 2, order_arg(static_cast<double>(n2)), 0);
            }
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 2 &&
        m.at<int32_t>(g_StoryTrig_ArrivedFleetStoryID) == 0xfc9) {
        n9 = m.at<int32_t>(g_Game_Clock) / 0x32 * 0x28 - story_get_var(m, 0xfc9) * 0x28;
        for (i2 = 1; i2 <= m.at<int32_t>(g_FleetUnitCount); i2++) {
            if (get<int16_t>(game.fleet_unit(i2) + 2) != 0x7fff &&
                get<int16_t>(game.fleet_unit(i2) + 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget) &&
                get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i2) + 2)) + 0x1c) != 0) {
                n10 = get<int32_t>(
                          unit_design(game, player(m),
                                      get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i2) + 2)) + 0x1c)) +
                          0x24) -
                      get<int32_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i2) + 2)) + 0x24);
                if (n10 <= n9) {
                    put<int16_t>(game.fleet_unit(i2) + 2,
                                 static_cast<int16_t>(
                                     get<int16_t>(unit_design(game, player(m), get<int16_t>(game.fleet_unit(i2) + 2)) + 0x1c)));
                    n9 = n9 - n10;
                }
            }
        }
        story_set_var(m, 0xfc9, m.at<int32_t>(g_Game_Clock) / 0x32 - n9 / 0x28);
        cleanup_game_resources(game);
        fleet_set_order(game, story_resolve_fleet(game, 0xfc9, 0), 0, 0, 0, 0);
    }
}

// 405 (0x63ee0f)
void script_405(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0) && story_get_var(m, 0xfdb) == 0) {
        if (m.at<int32_t>(g_Story_LastRivalEmpireID) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x23f0, 0);
        story_set_message_param(game, 1, race_name(game, m.at<int32_t>(g_Story_LastRivalEmpireID)));
        story_message_sender(m, m.at<int32_t>(g_Story_LastRivalEmpireID));
    }
    if (message_answered(m, 0x23f0, 2)) {
        story_start_timer(game, 0xfd3, 1);
    }
    if (timer_expired(m, 0xfd3)) {
        game_win(game, true);
    }
}

// 406 (0x63f180)
void script_406(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xfdd, 1);
    }
    if (timer_expired(m, 0xfdd)) {
        update_all_scripts(game);
        story_win_mission(game, 0, true);
    }
}

// 902 (0x63f3fa)
void script_902(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0, roll = 0, roll2 = 0, n = 0;
    if (story_just_started(game, 0)) {
        fleet_add_one_unit(game, m.at<int32_t>(g_Starmap_CurrentFleet), 0x1c);
        story_add_planet_id(m, story_resolve_planet(game, -player(m), 0), 0x233d);
    }
    if (trig(m, g_StoryTrig_Special) && m.at<int32_t>(g_StorySpecial_Type) == 0x11) {
        planet = story_resolve_planet(game, 0x233d, 0);
        roll = game.rng.draw(5, 0x14, 0x1c);
        roll2 = game.rng.draw(5, 1, 0x168);
        n = ftol(std::cos(static_cast<double>(roll2) * 3.1415 / 180.0) * static_cast<double>(roll));
        wormhole_create(
            game, ftol(get<float>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x30)),
            ftol(get<float>(game.fleet(m.at<int32_t>(g_StorySpecial_Data1)) + 0x34)),
            ftol(static_cast<double>(n) + at<float>(m, g_PlanetXCoordinates_Array, planet * 0x188)),
            ftol(static_cast<double>(ftol(std::sin(static_cast<double>(roll2) * 3.1415 / 180.0) * static_cast<double>(roll))) +
                 at<float>(m, g_PlanetYCoordinates_Array, planet * 0x188)));
        starmap_sync_wormhole_sprites(game);
    }
}

// 903 (0x63f851)
void script_903(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, 0, 0);
        story_add_planet_id(m, planet, 0xfbf);
        story_set_planet_owner(game, planet, 0xa, -1);
        story_start(game, 0x193, false);
        story_win_mission(game, 0, true);
    }
}

// 904 (0x63fac2)
void script_904(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0;
    if (story_just_started(game, 0)) {
        for (i = 0; i < 5; i++) {
            fleet_add_one_unit(game, m.at<int32_t>(g_Starmap_CurrentFleet), 4);
        }
    }
}

// 905 (0x63fd0c)
void script_905(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        const int new_fleet = story_new_fleet(game, game.keyed.get(5, 0x1f88), 0xa, 0x1f88, 0.0f, 1, 0); // before the target is read
        fleet_set_order(game, new_fleet, 1, 1,
                        order_arg(static_cast<double>(m.at<int32_t>(g_StoryNewFleet_Planet))), 0);
        story_win_mission(game, 0, true);
    }
}

// 906 (0x63ffcf)
void script_906(Game& game)
{
    if (story_just_started(game, 0)) {
        player_money(game, -100000.0);
        story_win_mission(game, 0, true);
    }
}

// 908 (0x64022f)
void script_908(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0, i2 = 0;
    if (story_just_started(game, 0)) {
        for (i = 1; i <= 0x12; i++) {
            for (i2 = 0; i2 <= 0x28; i2++) {
                std::memcpy(unit_design(game, i, i2), &at<uint8_t>(m, 0x6d41f8, i2 * 0x84),
                            0x84); // the designs every empire starts with
                put<int16_t>(unit_design(game, i, i2) + 0x40, static_cast<int16_t>(i));
                if (i2 > 0) {
                    unit_design_fit_best_equipment(game, i, i2, false);
                }
                if (i2 > 0) {
                    unit_design_recalc_stats(game, i, i2, false, true);
                }
            }
        }
        story_win_mission(game, 0, true);
    }
}

// 909 (0x640581)
void script_909(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_set_planet_grass_map(game, m.at<int32_t>(g_CurrentPlanetID));
        story_win_mission(game, 0, true);
    }
}

// 910 (0x6407af)
void script_910(Game& game)
{
    if (story_just_started(game, 0)) {
        story_add_special_diplomacy(game, 0x217b, 2);
    }
}

// 911 (0x6409d4)
void script_911(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (get<uint8_t>(game.fleet(m.at<int32_t>(g_Starmap_CurrentFleet)) + 0x15) == player(m)) {
            story_fill_fleet_from_txt(game, m.at<int32_t>(g_Starmap_CurrentFleet), 0x270f);
        }
        story_win_mission(game, 0, true);
    }
}

// 913 (0x640c23)
void script_913(Game& game)
{
    if (story_just_started(game, 0)) {
        add_market_item(game);
        story_win_mission(game, 0, true);
    }
}

// 917 (0x640e48)
void script_917(Game& game)
{
    auto& m = game.mem;
    int32_t i = 0;
    if (story_just_started(game, 0)) {
        for (i = 0; i < 9; i++) {
            fleet_add_one_unit(game, m.at<int32_t>(g_Starmap_CurrentFleet),
                               story_get_or_add_race_design(game, player(m), at<int32_t>(m, g_Mercenary_ID, i * 0x1c), 3));
        }
    }
}

// 918 (0x6410be)
void script_918(Game& game)
{
    auto& m = game.mem;
    uint8_t n = 0, n2 = 0;
    n = story_is_running(game, 0x396, false);
    if (n != 0) {
        m.at<int32_t>(g_CurrentMissionID) = 0x396;
        n2 = 1;
    } else {
        n2 = 0;
    }
    if (n2 != 0 && 1) {
    }
}

} // namespace ig2
