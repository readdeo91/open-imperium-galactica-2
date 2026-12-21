// The story scripts of UpdateStoryState's pass (0x63c1c0): the scenarios' stories (st_scen.cpp),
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

// 360 (0x614c75)
void script_360(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_resolve_fleet(game, 0xe11, 0) == 0) {
            game_assert(0x9b);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && get<uint8_t>(game.fleet(story_resolve_fleet(game, 0xe11, 0)) + 0x15) != 0) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 361 (0x614f28)
void script_361(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0, value = 0;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe1b) == 0) {
            game_assert(0xb1);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        n = 1;
        for (i = 1; i <= 7; i++) {
            value = story_get_var(m, i + 0xe1a);
            if (value != 0 && at<uint8_t>(m, g_EmpireActiveFlags, value) != 0) {
                n = 0;
            }
        }
        if (n != 0) {
            story_win_mission(game, 0, true);
            game_win(game, true);
        }
    }
}

// 362 (0x615209)
void script_362(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_resolve_planet(game, 0xe25, 0) == 0) {
            game_assert(0xd0);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xe25, 0) * 0x188) == player(m)) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 363 (0x6154b5)
void script_363(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_resolve_fleet(game, 0xe2f, 0) == 0) {
            game_assert(0xe7);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_resolve_fleet(game, 0xe2f, 0) == 0) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 364 (0x61574e)
void script_364(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_resolve_planet(game, 0xe39, 0) == 0) {
            game_assert(0xfe);
        }
    }
    if (trig(m, g_StoryTrig_FleetArrived) && m.at<int32_t>(g_StoryTrig_ArrivedMoveMode) == 1 &&
        story_resolve_planet(game, 0xe39, 0) == m.at<int32_t>(g_StoryTrig_ArrivedTarget) &&
        get<uint8_t>(game.fleet(m.at<int32_t>(g_StoryTrig_ArrivedFleet)) + 0x15) == player(m)) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xe39, 0) * 0x188) == player(m)) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 365 (0x615aa9)
void script_365(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_resolve_planet(game, 0xe43, 0) == 0) {
            game_assert(0x116);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        at<int16_t>(m, g_Empire_PlanetKnowledge_Map, story_resolve_planet(game, 0xe43, 0) * 0x188 + player(m) * 2) > 0) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 366 (0x615d57)
void script_366(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe4d) == 0) {
            game_assert(0x12a);
        }
        story_start_timer(game, 0xe4d, story_get_var(m, 0xe4d));
    }
    if (timer_expired(m, 0xe4d)) {
        story_win_mission(game, 0, true);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        story_timer_days_left(game, 0xe4d);
    }
}

// 367 (0x616046)
void script_367(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe57) == 0) {
            game_assert(0x143);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        !(get_empire_money(game, player(m), 0) <= static_cast<double>(story_get_var(m, 0xe57)))) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 368 (0x616309)
void script_368(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe61) == 0) {
            game_assert(0x157);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) > story_get_var(m, 0xe61)) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 369 (0x6165aa)
void script_369(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe6b) == 0) {
            game_assert(0x16b);
        }
        if (story_resolve_planet(game, 0xe6b, 0) == 0) {
            game_assert(0x16c);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        at<uint8_t>(m, g_PlanetOwnerIDs, story_resolve_planet(game, 0xe6b, 0) * 0x188) == player(m) &&
        at<int32_t>(m, g_Planet_Population, story_resolve_planet(game, 0xe6b, 0) * 0x188) > story_get_var(m, 0xe6b)) {
        story_win_mission(game, 0, true);
        game_win(game, true);
    }
}

// 370 (0x6168db)
void script_370(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe75) == 0) {
            game_assert(0x180);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && at<uint8_t>(m, g_EmpireActiveFlags, story_get_var(m, 0xe75)) == 0) {
        update_all_scripts(game);
    }
}

// 371 (0x616b62)
void script_371(Game& game)
{
    auto& m = game.mem;
    int32_t value = 0, days = 0;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe7f) == 0) {
            game_assert(0x194);
        }
        story_start_timer(game, 0xe7f, story_get_var(m, 0xe7f));
        story_set_var(m, 0xe80, 0);
    }
    if (timer_expired(m, 0xe7f)) {
        update_all_scripts(game);
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        value = story_get_var(m, 0xe80);
        if (value != 0) {
            story_highlight_objective(game, value + 0xe7e);
        }
        days = story_timer_days_left(game, 0xe7f);
        if (days > 0x168) {
            story_update_objective(game, 0xe7f, {std::to_string((days + 0x167) / 0x168)}, 1);
            story_set_var(m, 0xe80, 1);
        } else if (days > 0x1e) {
            story_update_objective(game, 0xe80, {std::to_string((days + 0x1d) / 0x1e)}, 1);
            story_set_var(m, 0xe80, 2);
        } else if (days > 1) {
            story_update_objective(game, 0xe81, {std::to_string(days)}, 1);
            story_set_var(m, 0xe80, 3);
        }
    }
}

// 372 (0x616ffa)
void script_372(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0;
    if (story_just_started(game, 0)) {
        if (story_resolve_fleet(game, 0xe89, 0) == 0) {
            game_assert(0x1be);
        }
    }
    if (trig(m, g_StoryTrig_SpaceBattleStarted)) {
        m.at<int32_t>(g_StoryBattle_NoEnemyTactics) = 1;
        m.at<int32_t>(g_StoryBattle_NoPlayerRetreat) = 1;
    }
    n = trig(m, g_StoryTrig_SpaceBattleEnded);
    if (n != 0) {
        if (story_resolve_fleet(game, 0xe89, 0) != 0) {
            update_all_scripts(game);
        } else {
            story_win_mission(game, 0, true);
            game_win(game, true);
        }
    }
}

// 373 (0x6173f0)
void script_373(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe93) == 0) {
            game_assert(0x1d6);
        }
        if (story_get_var(m, 0xe94) == 0) {
            game_assert(0x1d7);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) &&
        at<uint8_t>(m, g_EmpireResearchStatus_Base, story_get_var(m, 0xe94) * 0x114 + story_get_var(m, 0xe93)) == 5) {
        update_all_scripts(game);
    }
}

// 374 (0x6176d7)
void script_374(Game& game)
{
    auto& m = game.mem;
    int32_t n = 0, i = 0;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xe9d) == 0) {
            game_assert(0x1e9);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick)) {
        n = 0;
        for (i = 1; i <= 7; i++) {
            if (story_get_var(m, i + 0xe9c) != 0 &&
                at<uint8_t>(m, g_DiplomacyMatrix_RelationType, player(m) * 0x2d2 + story_get_var(m, i + 0xe9c) * 0x26) == 5) {
                n = 1;
            }
        }
        if (n != 0) {
            story_win_mission(game, 0, true);
            game_win(game, true);
        }
    }
}

// 375 (0x6179dc)
void script_375(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        if (story_get_var(m, 0xea7) == 0) {
            game_assert(0x1fe);
        }
        if (story_get_var(m, 0xea8) == 0) {
            game_assert(0x1ff);
        }
    }
    if (trig(m, g_StoryTrig_DailyTick) && story_resolve_planet(game, -story_get_var(m, 0xea7), 1) == 0) {
        if (at<int32_t>(m, g_EmpirePlanetCount, player(m) * 4) > story_get_var(m, 0xea7)) {
            story_win_mission(game, 0, true);
            game_win(game, true);
        } else {
            update_all_scripts(game);
        }
    }
}

} // namespace ig2
