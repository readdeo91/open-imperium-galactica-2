// The story scripts of UpdateStoryState's pass (0x63c1c0): the traders' tales (st_fable.cpp),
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

// 301 (0x60e57b)
void script_301(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, n2 = 0, n3 = 0, n4 = 0, n5 = 0, n6 = 0, fleet = 0, n7 = 0, n8 = 0, n9 = 0, fleet2 = 0, fleet3 = 0;
    n = 0;
    if (space_battle_ended_empire(m, player(m)) != 0 && space_battle_ended_empire(m, 9) != 0 && story_get_var(m, 0xbc3) == 0) {
        for (i = 0; i < m.at<int32_t>(g_StoryActiveObjectType); i++) {
            if (at<int32_t>(m, 0x24, m.at<int32_t>(g_StoryActiveObjectPtr) + i * 0x30) >= 0x2710 &&
                at<int32_t>(m, 0x24, m.at<int32_t>(g_StoryActiveObjectPtr) + i * 0x30) <= 0x2af8) {
                break;
            }
        }
        i = (i < m.at<int32_t>(g_StoryActiveObjectType) ? i + 1 : 0);
        if (i != 0) {
            n2 = at<int32_t>(m, -0x10, m.at<int32_t>(g_StoryActiveObjectPtr) + i * 0x30);
            n3 = 1;
            n4 = 0;
            n5 = 0;
            n6 = 0x64;
        L60e9c2:;
            n3 = 0;
            fleet = story_resolve_fleet(game, -9, 0);
            n7 = get<int16_t>(game.fleet(fleet) + 0x16);
            if (n7 >= 0x2710 && n7 <= 0x2af8) {
                n3 = 1;
            }
            if (fleet == n2) {
                n3 = 0;
            }
            if (n3 != 0) {
                n8 = fleet_distance_to_empire(game, fleet, -1);
                if (n8 > 0x3c && (n4 == 0 || n8 < n5)) {
                    n5 = n8;
                    n4 = fleet;
                }
            }
            n6--;
            if (n6 != 0) {
                goto L60e9c2;
            }
            fleet = n4;
            if (fleet == 0) {
                story_win_mission(game, 0, true);
            } else {
                story_set_var(m, 0xbc3, 1);
                story_new_message(game, (race(m) - 3 != 0 ? 0xbc3 : 0xfab), 0);
                story_set_message_param(game, 1, fleet_text(game, fleet));
                story_set_message_param(game, 2, text_at(m, m.at<int32_t>(g_StoryActiveObjectPtr) + i * 0x30 - 0x30));
                story_fleet_bit(game, -fleet, 0x53, 2, false);
                put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) | 8)));
                put<uint8_t>(game.fleet(fleet) + 0x18, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x18) & 0xfe)));
                put<int16_t>(game.fleet(fleet) + 0x16, 0xbc3);
                story_fill_fleet_from_txt(game, fleet, 0xbc3);
                story_start_timer(game, 0xbc3, 0xa);
                n = 1;
            }
        }
    }
    if (!trig(m, g_StoryTrig_TimerExpired) || m.at<int32_t>(g_StoryTrig_TimerID) != 0xbc3) {
        n9 = story_space_battle_ended(m, 0xbc3);
        if (n9 == 0 && n == 0) {
            goto L60edbd;
        }
    }
    story_start_timer(game, 0xbc3, 0xa);
    if (story_resolve_fleet(game, 0xbc3, 0) != 0) {
        fleet2 = story_resolve_fleet(game, 0xbc3, 0);
        fleet3 = story_find_nearest_fleet(game, ftol(get<float>(game.fleet(fleet2) + 0x30)),
                                          ftol(get<float>(game.fleet(fleet2) + 0x34)), player(m));
        if (fleet3 == 0) {
            story_fleet_leave(game, 0xbc3);
            story_win_mission(game, 0, true);
        } else {
            fleet_set_order(game, fleet2, 2, 2, order_arg(static_cast<double>(fleet3)), 0);
        }
    } else {
        story_win_mission(game, 0, true);
    }
L60edbd:;
}

// 302 (0x60edd1)
void script_302(Game& game)
{
    auto& m = game.mem;
    uint8_t n = 0;
    int32_t n2 = 0, fleet = 0, n3 = 0, value = 0, n4 = 0, fleet2 = 0;
    if (story_just_started(game, 0)) {
        n = story_is_running(game, 0x130, false);
        if (n != 0) {
            story_win_mission(game, 0, false);
        } else {
            n2 = 0x64;
        L60f0b9:;
            fleet = story_resolve_fleet(game, -9, 0);
            n2--;
            if (n2 != 0 && (get<int16_t>(game.fleet(fleet) + 0x16) < 0x2710 || get<int16_t>(game.fleet(fleet) + 0x16) > 0x2af8)) {
                goto L60f0b9;
            }
            if (n2 != 0) {
                story_new_message(game, (race(m) - 3 != 0 ? 0xbcd : 0xfb5), 0);
                story_set_message_param(game, 1, fleet_text(game, fleet));
                put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) | 8)));
                story_set_var(m, 0xbcd, get<int16_t>(game.fleet(fleet) + 0x16));
            } else {
                story_win_mission(game, 0, true);
            }
        }
    }
    n3 = trig(m, g_StoryTrig_SpaceBattleEnded);
    if (n3 != 0) {
        value = story_get_var(m, 0xbcd);
        n4 = story_space_battle_ended(m, value);
        if (n4 != 0 &&
            m.at<int32_t>(g_SpaceBattle_Winner) != at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n4 * 0x30)) {
            fleet2 = story_resolve_fleet(game, story_get_var(m, 0xbcd), 0);
            if (fleet2 != 0) {
                fleet_delete(game, fleet2);
            }
            if (space_battle_ended_empire(m, player(m)) != 0) {
                story_new_message(game, (race(m) - 3 != 0 ? 0xbce : 0xfb6), 0);
            } else {
                story_win_mission(game, 0, true);
            }
        }
    }
    if ((message_viewed(m, 0xfb6)) || (message_viewed(m, 0xbce))) {
        player_money(game, 24000.0);
        story_win_mission(game, 0, true);
    }
}

// 303 (0x60f5ed)
void script_303(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, n2 = 0, i = 0, n3 = 0, fleet = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xbd7, 0xa);
    }
    if (timer_expired(m, 0xbd7)) {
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
            story_set_var(m, 0xbd7, get<int16_t>(game.fleet(n) + 0x16));
            story_set_var(m, 0xbd8, ftol(get<float>(game.fleet(n) + 0x44)));
            put<int16_t>(game.fleet(n) + 0x16, 0xbd7);
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 2)));
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 8)));
            put<uint8_t>(game.fleet(n) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(n) + 0x53) | 1)));
            fleet_set_order(game, n, 0, 0, 0, 0);
            story_new_message(game, 0xbd7, 0);
            story_set_message_param(game, 1, fleet_text(game, n));
            story_start_timer(game, 0xbd8, 0xf0);
        } else {
            story_start_timer(game, 0xbd7, 0xa);
        }
    }
    if ((trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 2 &&
         m.at<int32_t>(g_StoryTrig_ArrivedTargetStoryID) == 0xbd7 &&
         get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m)) ||
        (timer_expired(m, 0xbd8))) {
        fleet = story_resolve_fleet(game, 0xbd7, 0);
        if (fleet == 0) {
            game_assert(0xdb);
        }
        put<int16_t>(game.fleet(fleet) + 0x16, static_cast<int16_t>(story_get_var(m, 0xbd7)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xfd)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xf7)));
        put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) & 0xfe)));
        fleet_set_order(game, fleet, 1, 1, order_arg(static_cast<double>(story_get_var(m, 0xbd8))), 0);
        if (timer_expired(m, 0xbd8)) {
            story_new_message(game, 0xbd8, 0);
        } else {
            player_money(game, 10000.0);
            story_new_message(game, 0xbd9, 0);
        }
        story_win_mission(game, 0, true);
    }
}

// 304 (0x60fcdf)
void script_304(Game& game)
{
    auto& m = game.mem;
    uint8_t n = 0;
    int32_t n2 = 0, fleet = 0, n3 = 0;
    if (story_just_started(game, 0)) {
        n = story_is_running(game, 0x131, false);
        if (n != 0) {
            story_win_mission(game, 0, false);
        } else {
            n2 = 0x64;
        L60ffc7:;
            fleet = story_resolve_fleet(game, -9, 0);
            n2--;
            if (n2 != 0 && (get<int16_t>(game.fleet(fleet) + 0x16) < 0x2710 || get<int16_t>(game.fleet(fleet) + 0x16) > 0x2af8)) {
                goto L60ffc7;
            }
            if (n2 != 0) {
                story_new_message(game, (race(m) - 3 != 0 ? 0xbe1 : 0xfc9), 0);
                story_set_message_param(game, 1, fleet_text(game, fleet));
                put<uint8_t>(game.fleet(fleet) + 0x53, static_cast<uint8_t>((get<uint8_t>(game.fleet(fleet) + 0x53) | 8)));
                put<int16_t>(game.fleet(fleet) + 0x16, 0xbe1);
            } else {
                story_win_mission(game, 0, true);
            }
        }
    }
    n3 = story_space_battle_ended(m, 0xbe1);
    if (n3 != 0 &&
        m.at<int32_t>(g_SpaceBattle_Winner) != at<int32_t>(m, -0x18, m.at<int32_t>(g_StoryActiveObjectPtr) + n3 * 0x30)) {
        if (space_battle_ended_empire(m, player(m)) != 0) {
            story_new_message(game, (race(m) - 3 != 0 ? 0xbe2 : 0xfca), 0);
            player_money(game, 36000.0);
        }
        story_win_mission(game, 0, true);
    }
}

// 308 (0x6112e3)
void script_308(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0, n = 0, n2 = 0, value = 0, planet = 0, i = 0, planet2 = 0, value2 = 0, i2 = 0, planet3 = 0;
    if (story_just_started(game, 0)) {
        empire = find_random_active_empire(game, 5, 1, 3);
        story_set_var(m, 0xc09, empire);
        if (empire == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0xc09, 0x64);
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0xc09)));
    }
    if (message_answered(m, 0xc09, 2)) {
        player_money(game, -2000.0);
        n = 0x64;
        n2 = 4;
        value = story_get_var(m, 0xc09);
    L611670:;
        planet = story_resolve_planet(game, -value, 0);
        planet_has_info_tag(game, planet, -0xc09);
        if (planet != 0 && !planet_has_info_tag(game, planet, -0xc09)) {
            story_add_planet_id(m, planet, -n2 + 0xc0d);
            planet_add_info_tag(game, planet, -0xc09, true);
            at<uint8_t>(m, g_Planet_RadarLevel, planet * 0x188) = 4;
            n2--;
        }
        if (n2 != 0) {
            n--;
            if (n != 0) {
                goto L611670;
            }
        }
        story_start_timer(game, 0xc0a, 0x5a);
    }
    if ((message_answered(m, 0xc09, 3)) || (message_expired(m, 0xc09))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0xc0a)) {
        for (i = 0; i < 4; i++) {
            planet2 = story_resolve_planet(game, i + 0xc09, 1);
            if (planet2 != 0) {
                planet_remove_info_tag(game, planet2, -0xc09, false);
                at<uint8_t>(m, g_Planet_RadarLevel, planet2 * 0x188) = 0;
            }
        }
        show_notification(game, game.keyed.get(5, 0xc09), 1, false, false);
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        value2 = story_get_var(m, 0xc09);
        for (i2 = 0; i2 < 4; i2++) {
            planet3 = story_resolve_planet(game, i2 + 0xc09, 1);
            if (planet3 != 0 && at<uint8_t>(m, g_PlanetOwnerIDs, planet3 * 0x188) != value2) {
                planet_remove_info_tag(game, planet3, -0xc09, false);
                at<uint8_t>(m, g_Planet_RadarLevel, planet3 * 0x188) = 0;
            }
        }
    }
}

// 309 (0x611a3a)
void script_309(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xc1b) != 0) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0xc1b, 1);
    }
    if (story_just_started(game, 0) || (timer_expired(m, 0xc13))) {
        story_new_message(game, 0xc13, 0x78);
    }
    if (message_answered(m, 0xc13, 2)) {
        player_money(game, -20000.0);
        story_start(game, 0x194, false);
        story_win_mission(game, 0, true);
    }
    if (message_answered(m, 0xc13, 3)) {
        story_start_timer(game, 0xc13, 0x5a);
    }
    if (message_answered(m, 0xc13, 4)) {
        story_win_mission(game, 0, true);
    }
}

// 310 (0x611fbb)
void script_310(Game& game)
{
    auto& m = game.mem;
    int32_t spy = 0, i = 0, n = 0, i2 = 0;
    std::string text, text2;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xc1b) != 0) {
            throw StoryCheckFailed("check");
        }
        if (at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4) >= 0xc) {
            throw StoryCheckFailed("check");
        }
        story_set_var(m, 0xc1b, 1);
    }
    if (story_just_started(game, 0)) {
        story_new_message(game, 0xc14, 0x78);
        story_set_var(m, 0xc1d, 0);
    }
    if (message_answered(m, 0xc14, 2)) {
        spy = create_new_spy(game, player(m));
        if (spy <= 0) {
            throw StoryCheckFailed("check");
        }
        put_record(&at<uint8_t>(m, g_Spy_Records, player(m) * 0x3dc + spy * 0x4c), 0x4c,
                   {{0x10, 2, 1},
                    {0x12, 1, 1},
                    {0x14, 2, 4},
                    {0x16, 2, 100},
                    {0x1a, 2, 4},
                    {0x1c, 1, 3},
                    {0x24, 4, 1000},
                    {0x31, 1, 1},
                    {0x3c, 4, 9740},
                    {0x40, 1, 1}});
        put_text(m, player(m) * 0x3dc + spy * 0x4c + 0x993f30, game.keyed.get(5, 0xc14));
        at<int16_t>(m, g_Spy_IsCandidate, player(m) * 0x3dc + spy * 0x4c) = 1;
        at<int32_t>(m, g_Spy_Experience_Matrix, player(m) * 0x3dc + spy * 0x4c) = game.rng.draw(
            5, at<int32_t>(m, g_SpyRankExperienceMin, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + spy * 0x4c) * 4),
            at<int32_t>(m, g_SpyRankExperienceThresholds, at<uint8_t>(m, g_Spy_Rank, player(m) * 0x3dc + spy * 0x4c) * 4));
        m.at<int32_t>(g_Story_UpdateLock) = 1;
        espionage_add_log_message(game, 2, spy, 0, 0, 0, 0, player(m), 0, 0, 0, 0, 0, 0, 0);
        m.at<int32_t>(g_Story_UpdateLock) = 0;
        story_start(game, 0x194, false);
        story_start_timer(game, 0xc1d, 0xb4);
        story_set_var(m, 0xc1d, 1);
    }
    if (timer_expired(m, 0xc1d)) {
        text = game.keyed.get(5, 0xc14);
        if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc) > 0 && text_at(m, player(m) * 0x3dc + 0x993f30).compare(text) == 0) {
            at<int16_t>(m, g_Spy_State, player(m) * 0x3dc) = 0;
        } else {
            for (i = 1; i <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i++) {
                if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i * 0x4c) > 0 &&
                    static_cast<int16_t>(at<int16_t>(m, g_Spy_IsCandidate, player(m) * 0x3dc + i * 0x4c)) != 0 &&
                    text_at(m, player(m) * 0x3dc + i * 0x4c + 0x993f30).compare(text) == 0) {
                    at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i * 0x4c) = 0;
                }
            }
        }
    }
    if (trig(m, g_StoryTrig_SpyEvent) && m.at<int32_t>(g_StoryDesignCategory) == 3 && m.at<int32_t>(g_StorySpy_What) == 1 &&
        m.at<int32_t>(g_StorySpy_Code) == 1 &&
        (text_at(m, player(m) * 0x3dc + m.at<int32_t>(g_SpyEvent_SpyIndex) * 0x4c + 0x993f30).compare(game.keyed.get(5, 0xc14)) !=
                 0
             ? -1
             : 0) +
                1 !=
            0) {
        story_new_message(game, 0xc15, 0);
        story_fleet_leave(game, 0xfc9);
        story_win_mission(game, 0, true);
        story_win_mission(game, 0x194, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0xc1d) != 0) {
        text2 = game.keyed.get(5, 0xc14);
        n = 0;
        for (i2 = 0; i2 <= at<int32_t>(m, g_Empire_SpySlotCount, player(m) * 4); i2++) {
            if (at<int16_t>(m, g_Spy_State, player(m) * 0x3dc + i2 * 0x4c) > 0 &&
                text_at(m, player(m) * 0x3dc + i2 * 0x4c + 0x993f30).compare(text2) == 0) {
                n = 1;
            }
        }
        if (n == 0) {
            story_fleet_leave(game, 0xfc9);
            story_win_mission(game, 0, true);
            story_win_mission(game, 0x194, true);
        }
    }
    if (message_answered(m, 0xc13, 3)) {
        story_win_mission(game, 0, true);
    }
}

// 312 (0x6137d7)
void script_312(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        story_add_planet_id(m, planet, 0xc31);
        story_new_message(game, 0xc30, 0x64);
        story_set_message_param(game, 1, planet_name(game, planet));
    }
    goto L613a79;
    if (get_empire_money(game, player(m), 0) < 2000.0) {
        story_disable_answer(m, 2);
    }
L613a79:;
    if ((message_answered(m, 0xc30, 2)) || (message_answered(m, 0xc31, 2))) {
        player_money(game, -2000.0);
        planet_add_info_tag(game, story_resolve_planet(game, 0xc31, 0), 0xc30, true);
        story_win_mission(game, 0, true);
    }
    if ((message_answered(m, 0xc30, 3)) || (message_answered(m, 0xc31, 3))) {
        story_start_timer(game, 0xc30, 0x46);
    }
    if ((message_answered(m, 0xc30, 4)) || (message_expired(m, 0xc30)) || (message_answered(m, 0xc31, 4)) ||
        (message_expired(m, 0xc31))) {
        story_win_mission(game, 0, true);
    }
    if (timer_expired(m, 0xc30)) {
        story_new_message(game, 0xc31, 0x32);
        story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0xc31, 0)));
    }
}

// 313 (0x613df0)
void script_313(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, planet, 0xc3a);
        planet_add_info_tag(game, planet, 0xc3a, true);
        story_new_message(game, (race(m) - 3 != 0 ? 0xc3a : 0x1022), 0);
        story_set_message_param(game, 1, planet_name(game, planet));
        story_win_mission(game, 0, true);
    }
}

// 314 (0x6140f8)
void script_314(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0)) {
        planet = story_resolve_planet(game, -player(m), 0);
        if (planet == 0) {
            throw StoryCheckFailed("check");
        }
        story_add_planet_id(m, planet, 0xc44);
        story_new_message(game, (race(m) - 3 != 0 ? 0xc44 : 0x102c), 0);
        story_set_message_param(game, 1, planet_name(game, planet));
        story_fail_objective(game, 0xc44);
        story_start_timer(game, 0xc44, 0x1e);
    }
    if (timer_expired(m, 0xc44)) {
        if (at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xc44, 0) * 0x188) == player(m)) {
            story_new_message(game, (race(m) - 3 != 0 ? 0xc45 : 0x102d), 0);
            story_set_message_param(game, 1, planet_name(game, story_resolve_planet(game, 0xc44, 0)));
        }
        story_win_mission(game, 0, true);
    }
}

} // namespace ig2
