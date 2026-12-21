// The story scripts of UpdateStoryState's pass (0x63c1c0): the story lines (st_line.cpp),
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

// 502 (0x618007)
void script_502(Game& game)
{
    auto& m = game.mem;
    if (timer_expired(m, 0x139d) && at<uint8_t>(m, g_EmpireDiscoveryMatrix_E0E1, player(m) * 0x13) != 0 &&
        m.at<uint8_t>(0x99c621) != 0) {
        story_new_message(game, 0x218e, 0);
    }
    if (timer_expired(m, 0x139e) && at<uint8_t>(m, g_EmpireDiscoveryMatrix_E0E1, player(m) * 0x13) != 0 &&
        m.at<uint8_t>(0x99c621) != 0) {
        story_new_message(game, 0x2192, 0);
    }
    if (timer_expired(m, 0x139f) && at<uint8_t>(m, g_EmpireDiscoveryMatrix_E0E1, player(m) * 0x13) != 0 &&
        m.at<uint8_t>(0x99c621) != 0) {
        story_new_message(game, 0x2193, 0);
    }
}

// 530 (0x61825b)
void script_530(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0, n2 = 0, i = 0, n3 = 0, i2 = 0;
    if (story_just_started(game, 0) && m.at<int32_t>(g_Story_DebugStep) == 0) {
        story_start(game, 0x1f6, false);
        story_start(game, 0x321, false);
        story_start_timer(game, 0x14b5, story_get_value(game, 0x14b5));
    }
    if (timer_expired(m, 0x14b5)) {
        story_start_timer(game, 0x139d, 0x12c);
        story_set_var(m, 0x781, 1);
        n = story_find_nearest_non_campaign_empire_at_peace(game);
        if (n != 0) {
            story_set_var(m, 0x1458, n);
            story_set_var(m, 0x1457, 1);
            planet = story_resolve_planet(game, -n, 0);
            story_add_planet_id(m, planet, 0x1f90);
            if (planet != 0) {
                place_building_on_planet(game, planet, 0x10, true, 0, -1, -1);
                place_building_on_planet(game, planet, 0xe, true, 0, -1, -1);
                story_new_message(game, 0x189c, 0xc8);
                story_message_sender(m, n);
                story_set_message_param(game, 1, race_name(game, n));
                story_set_message_param(game, 2, planet_name(game, planet));
            }
        } else {
            story_start_timer(game, 0x206c, 0x64);
        }
        story_start_timer(game, 0x14b6, story_get_value(game, 0x14b6));
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x321 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_set_planet_friendly(game, 0x1f4a, 0);
        story_set_planet_friendly(game, 0x1f4b, 0);
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_get_var(m, 0x1457) != 0 &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0x1f90, 0) * 0x188) != story_get_var(m, 0x1458)) {
        story_remove_messages(game, 0x189c);
        story_set_var(m, 0x1457, 0);
    }
    if ((message_answered(m, 0x189c, 2)) || (message_answered(m, 0x189c, 3))) {
        story_set_var(m, 0x1457, 0);
        if (message_answered(m, 0x189c, 2)) {
            story_set_var(m, 0x1f99, 1);
        }
        story_start(game, 0x328, false);
    }
    if (message_expired(m, 0x189c)) {
        story_set_var(m, 0x1457, 0);
        story_new_message(game, 0x189d, 0);
        story_message_sender(m, story_get_var(m, 0x1458));
        story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x1458)));
        story_start(game, 0x328, false);
    }
    if (timer_expired(m, 0x14b6)) {
        story_start(game, 0x338, false);
        story_start_timer(game, 0x14b7, story_get_value(game, 0x14b7));
    }
    if (timer_expired(m, 0x14b7)) {
        story_start_timer(game, 0x139e, 0x12c);
        if (story_get_var(m, 0x1f41) == 2) {
            story_new_message(game, 0x1f67, 0);
        } else {
            story_new_message(game, 0x1f65, 0);
            story_start(game, 0x331, false);
            story_start_timer(game, 0x14b8, story_get_value(game, 0x14b8));
        }
    }
    if (trig(m, g_StoryTrig_MessageStep) && m.at<int32_t>(g_StoryTrig_MessageID) == 0x1f67) {
        n2 = 0;
        for (i = 1; i <= m.at<int32_t>(g_MaxPlanets_Global); i++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i * 0x188) == player(m) &&
                (planet_has_info_tag(game, i, 0x1f41) || planet_has_info_tag(game, i, 0x1f42))) {
                n2 = 1;
            }
        }
        if (n2 == 0) {
            story_disable_answer(m, 4);
            story_disable_answer(m, 5);
        }
    }
    n3 = 0;
    if (message_answered(m, 0x1f67, 4)) {
        player_money(game, -500000.0);
        n3 = 1;
        story_start_timer(game, 0x14b8, story_get_value(game, 0x14b8));
    }
    if (message_answered(m, 0x1f67, 5)) {
        n3 = 1;
        if (game.rng.draw(5, 0, 0x63) < 0x32) {
            story_start_timer(game, 0x14bc, 0x1e);
        } else {
            story_start_timer(game, 0x14b8, story_get_value(game, 0x14b8));
        }
    }
    if (timer_expired(m, 0x14bc)) {
        story_new_message(game, 0x1f66, 0);
        story_start(game, 0x331, false);
        story_start_timer(game, 0x14b8, story_get_value(game, 0x14b8));
    }
    if (n3 != 0) {
        for (i2 = 1; i2 <= m.at<int32_t>(g_MaxPlanets_Global); i2++) {
            if (at<uint8_t>(m, g_PlanetOwnerIDs, i2 * 0x188) == player(m) &&
                (planet_has_info_tag(game, i2, 0x1f41) || planet_has_info_tag(game, i2, 0x1f42))) {
                if (planet_has_info_tag(game, i2, 0x1f41)) {
                    story_set_planet_owner(game, i2, 0, -1);
                    planet_remove_info_tag(game, i2, 0x1f41, false);
                } else {
                    at<int32_t>(m, g_Planet_Population, i2 * 0x188) = at<int32_t>(m, g_Planet_Population, i2 * 0x188) - 0x23f0;
                    if (at<int32_t>(m, g_Planet_Population, i2 * 0x188) < 0x12c) {
                        at<int32_t>(m, g_Planet_Population, i2 * 0x188) = 0;
                        story_set_planet_owner(game, i2, 0, -1);
                    }
                    planet_remove_info_tag(game, i2, 0x1f42, false);
                }
            }
        }
    }
    if ((message_answered(m, 0x1f67, 3)) || (message_answered(m, 0x1f67, 6)) || (message_expired(m, 0x1f67))) {
        story_start(game, 0x331, false);
        story_start_timer(game, 0x14b8, story_get_value(game, 0x14b8));
        story_start_timer(game, 0x14bd, 0x1e);
    }
    if (timer_expired(m, 0x14bd)) {
        story_new_message(game, 0x13a7, 0);
    }
    if (timer_expired(m, 0x14b8)) {
        if (m.at<uint8_t>(0x99c625) == 0 || m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        story_start(game, 0x352, false);
        story_start_timer(game, 0x139f, 0x12c);
        story_start_timer(game, 0x14b9, story_get_value(game, 0x14b9));
    }
    if (timer_expired(m, 0x14b9)) {
        story_start_timer(game, 0x14be, 5);
    }
    if (timer_expired(m, 0x14be)) {
        if (m.at<uint8_t>(0x99c625) == 0 || m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        if (at<uint8_t>(m, 0x96e791, player(m) * 0x13) == 0 ||
            at<uint8_t>(m, g_EmpireDiscoveryMatrix_E0E1, player(m) * 0x13) == 0) {
            story_start_timer(game, 0x14be, 0xa);
        } else {
            story_start(game, 0x35d, false);
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35d &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x14ba, 0x3c);
    }
    if (timer_expired(m, 0x14ba)) {
        if (m.at<uint8_t>(0x99c625) == 0 || m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        if (story_get_var(m, 0x21a3) < 1) {
            story_start(game, 0x360, false);
        } else {
            story_start(game, 0x35e, false);
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35e &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x14bb, 0x5a);
    }
    if (timer_expired(m, 0x14bb)) {
        if (m.at<uint8_t>(0x99c625) == 0 || m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        story_start(game, 0x35f, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35f &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x360 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
}

// 550 (0x6194b4)
void script_550(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, planet = 0;
    if (story_just_started(game, 0) && m.at<int32_t>(g_Story_DebugStep) == 0) {
        story_start(game, 0x1f6, false);
        story_start(game, 0x322, false);
        story_start_timer(game, 0x157d, story_get_value(game, 0x157d));
    }
    if (timer_expired(m, 0x157d)) {
        story_start_timer(game, 0x139d, 0x12c);
        n = story_find_nearest_non_campaign_empire_at_peace(game);
        if (n != 0) {
            if (at<uint8_t>(m, g_EmpireDiscoveryMatrix, player(m) * 0x13 + n) == 0) {
                discover_empire(game, n);
            }
            story_new_message(game, 0x19c9, 0);
            story_message_sender(m, n);
            story_set_message_param(game, 1, race_name(game, n));
            story_set_var(m, 0x2149, n);
        }
        story_start_timer(game, 0x157f, story_get_value(game, 0x157f));
    }
    if (message_answered(m, 0x19c9, 2)) {
        story_start(game, 0x354, false);
    }
    if (timer_expired(m, 0x157f)) {
        story_start_timer(game, 0x139e, 0x12c);
        story_new_message(game, 0x139d, 0);
        story_set_special_empire_status(game);
        story_start(game, 0x330, false);
        story_start_timer(game, 0x1581, story_get_value(game, 0x1581));
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x330 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_new_message(game, 0x159c, 0);
        story_start(game, 0x32d, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x32d &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_set_var(m, 0x781, 1);
    }
    if (timer_expired(m, 0x1581)) {
        story_new_message(game, 0x15a4, 0);
        planet = story_resolve_planet(game, 0x1fcc, 0);
        if (planet == 0) {
            game_assert(0x167);
        }
        story_set_message_param(game, 1, planet_name(game, planet));
        story_start_timer(game, 0x1582, story_get_value(game, 0x1582));
        story_start_timer(game, 0x139f, 0x12c);
    }
    if ((message_answered(m, 0x15a4, 4)) || (message_answered(m, 0x15a5, 4))) {
        player_money(game, 200000.0);
        story_start(game, 0x32e, false);
    }
    if (timer_expired(m, 0x1582)) {
        story_start(game, 0x35c, false);
        story_start_timer(game, 0x1583, story_get_value(game, 0x1583));
    }
    if (timer_expired(m, 0x1583)) {
        story_start_timer(game, 0x158f, 5);
    }
    if (timer_expired(m, 0x158f)) {
        if (m.at<uint8_t>(0x99c625) == 0 || m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        if (at<uint8_t>(m, 0x96e791, player(m) * 0x13) == 0 ||
            at<uint8_t>(m, g_EmpireDiscoveryMatrix_E0E1, player(m) * 0x13) == 0) {
            story_start_timer(game, 0x14be, 0xa);
        } else {
            story_start(game, 0x35d, false);
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35d &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x1586, 0x3c);
    }
    if (timer_expired(m, 0x1586)) {
        if (story_get_var(m, 0x21a3) < 1) {
            story_start(game, 0x360, false);
        } else {
            story_start(game, 0x35e, false);
            story_start_timer(game, 0x1584, story_get_value(game, 0x1584));
        }
    }
    if (timer_expired(m, 0x1584)) {
        story_start(game, 0x35f, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35f &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
    if (!trig(m, g_StoryTrig_MissionEnded) || m.at<int32_t>(g_StoryTrig_EndedMissionID) != 0x360 ||
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) != 1) {
        if (m.at<int32_t>(g_Story_DebugStep) != 8) {
            goto L61a0a3;
        }
        if (!story_just_started(game, 0)) {
            goto L61a0a3;
        }
    }
    story_win_mission(game, 0, true);
L61a0a3:;
}

// 560 (0x61a0b7)
void script_560(Game& game)
{
    auto& m = game.mem;
    int32_t planet = 0;
    if (story_just_started(game, 0) && m.at<int32_t>(g_Story_DebugStep) == 0) {
        story_start(game, 0x1f5, false);
        story_start(game, 0x322, false);
        story_start_timer(game, 0x1393, 0x12c);
        story_start_timer(game, 0x15e9, story_get_value(game, 0x15e9));
    }
    if (timer_expired(m, 0x15e9)) {
        story_start_timer(game, 0x1394, 0x12c);
        if (story_get_var(m, 0x1f54) == 1) {
            m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) - 0x19;
            story_set_var(m, 0x1ffd, 1);
            story_set_special_empire_status(game);
            story_new_message(game, 0x15ea, 0);
            planet = story_resolve_planet(game, 0x1fe0, 0);
            if (planet == 0) {
                game_assert(0x1ce);
            }
            story_set_message_param(game, 1, planet_name(game, planet));
            story_start(game, 0x330, false);
            story_start_timer(game, 0x15e2, story_get_value(game, 0x15e2));
        } else {
            reset_empire_story_states(game);
            story_new_message(game, 0x15eb, 0);
            story_start(game, 0x324, false);
            story_start_timer(game, 0x15e2, story_get_value(game, 0x15e2));
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x330 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        if (story_get_var(m, 0x1ff5) == 0) {
            story_new_message(game, 0x15ec, 0);
            m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) + 0x19;
            story_start(game, 0x192, false);
        } else if (story_get_var(m, 0x1ff5) == 1) {
            story_new_message(game, 0x15ed, 0);
            story_start(game, 0x192, false);
        } else {
            story_new_message(game, 0x15f1, 0);
            m.at<int32_t>(g_StoryEventResearchBonus) = m.at<int32_t>(g_StoryEventResearchBonus) + 0x19;
        }
    }
    if (timer_expired(m, 0x15e2)) {
        story_start(game, 0x32a, false);
        story_start_timer(game, 0x1396, 0x12c);
        story_start_timer(game, 0x15e3, story_get_value(game, 0x15e3));
    }
    if (timer_expired(m, 0x15e3)) {
        story_start_timer(game, 0x1398, 0x12c);
        story_new_message(game, 0x163b, 0);
        story_play_video(game, game.keyed.get(6, 0x163b));
        story_start(game, 0x329, false);
        story_start_timer(game, 0x15e4, story_get_value(game, 0x15e4));
    }
    if (timer_expired(m, 0x15e4)) {
        story_start(game, 0x358, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x358 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x15e5, story_get_value(game, 0x15e5));
    }
    if (timer_expired(m, 0x15e5)) {
        story_start(game, 0x359, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x359 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x15e6, story_get_value(game, 0x15e6));
    }
    if (timer_expired(m, 0x15e6)) {
        story_start(game, 0x35a, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x35a &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
}

// 710 (0x61b050)
void script_710(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0x1bbd, story_get_value(game, 0x1bbd));
    }
    if (timer_expired(m, 0x1bbd)) {
        story_start(game, 0x349, false);
        story_start_timer(game, 0x1bbe, story_get_value(game, 0x1bbe));
    }
    if (timer_expired(m, 0x1bbe)) {
        story_start(game, 0x33e, false);
        story_start_timer(game, 0x1bbf, story_get_value(game, 0x1bbf));
    }
    if (timer_expired(m, 0x1bbf)) {
        story_start(game, 0x33f, false);
        story_start_timer(game, 0x1bc0, story_get_value(game, 0x1bc0));
    }
    if (timer_expired(m, 0x1bc0)) {
        story_start(game, 0x340, false);
        story_start_timer(game, 0x1bc1, story_get_value(game, 0x1bc1));
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x340 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x1bc2, story_get_value(game, 0x1bc2));
    }
    if (timer_expired(m, 0x1bc2)) {
        story_new_message(game, 0x208a, 0);
        story_start(game, 0x32f, false);
    }
    if (timer_expired(m, 0x1bc1)) {
        story_new_message(game, 0x1c52, 0);
        story_set_var(m, 0x1c52, 1);
        story_start(game, 0x331, false);
        story_start_timer(game, 0x1bc3, story_get_value(game, 0x1bc3));
    }
    if (timer_expired(m, 0x1bc3)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x2197, 0);
        story_start(game, 0x342, false);
        story_start_timer(game, 0x1bc4, story_get_value(game, 0x1bc4));
    }
    if (timer_expired(m, 0x1bc4)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        empire = empire_find_strongest_known_except_top(game, 1);
        if (empire != 0) {
            story_new_message(game, 0x209e, 0);
            story_set_var(m, 0x20a7, empire);
            story_set_message_param(game, 1, race_name(game, story_get_var(m, 0x20a7)));
            story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x20a7)));
            story_start(game, 0x343, false);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x343 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x1bc5, story_get_value(game, 0x1bc5));
    }
    if (timer_expired(m, 0x1bc5)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x20a8, 0);
        story_start(game, 0x344, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x345 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
}

// 720 (0x61b9d1)
void script_720(Game& game)
{
    auto& m = game.mem;
    int32_t empire = 0;
    if (story_just_started(game, 0)) {
        story_start(game, 0x347, false);
        story_start_timer(game, 0x1c21, story_get_value(game, 0x1c21));
    }
    if (timer_expired(m, 0x1c21)) {
        story_start(game, 0x349, false);
        story_start_timer(game, 0x1c22, story_get_value(game, 0x1c22));
    }
    if (timer_expired(m, 0x1c22)) {
        story_start(game, 0x348, false);
        story_start_timer(game, 0x1c23, story_get_value(game, 0x1c23));
    }
    if (timer_expired(m, 0x1c23)) {
        story_new_message(game, 0x1c8e, 0);
        story_set_special_empire_status(game);
        story_start(game, 0x330, false);
        story_start_timer(game, 0x1c24, story_get_value(game, 0x1c24));
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x330 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_new_message(game, 0x1c98, 0);
        reset_empire_story_states(game);
        story_start(game, 0x324, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x324 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 2) {
        story_new_message(game, 0x1ca2, 0);
        story_start(game, 0x34b, false);
    }
    if (timer_expired(m, 0x1c24)) {
        story_start(game, 0x34c, false);
        story_start_timer(game, 0x1c25, story_get_value(game, 0x1c25));
    }
    if (timer_expired(m, 0x1c25)) {
        story_new_message(game, 0x2197, 0);
        story_start_timer(game, 0x1c48, 0x28);
    }
    if (timer_expired(m, 0x1c48)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        empire = empire_find_strongest_known_except_top(game, 1);
        if (empire != 0) {
            story_new_message(game, 0x1c48, 0);
            story_set_var(m, 0x20a7, empire);
            story_set_message_param(game, 2, race_name(game, story_get_var(m, 0x20a7)));
            story_start(game, 0x343, false);
        } else {
            story_win_mission(game, 0, true);
        }
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x343 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_start_timer(game, 0x1c26, story_get_value(game, 0x1c26));
    }
    if (timer_expired(m, 0x1c26)) {
        if (m.at<uint8_t>(0x99c621) == 0) {
            throw StoryCheckFailed("check");
        }
        story_new_message(game, 0x20a8, 0);
        story_start(game, 0x344, false);
    }
    if (trig(m, g_StoryTrig_MissionEnded) && m.at<int32_t>(g_StoryTrig_EndedMissionID) == 0x345 &&
        m.at<int32_t>(g_StoryTrig_EndedMissionValue) == 1) {
        story_win_mission(game, 0, true);
    }
}

} // namespace ig2
