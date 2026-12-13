#include "core/tick.h"

#include "core/ai.h"
#include "core/ai_daily.h"
#include "core/charts.h"
#include "core/diplomacy.h"
#include "core/economy.h"
#include "core/empires.h"
#include "core/espionage.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/research.h"
#include "core/save.h"
#include "core/starmap_sim.h"
#include "core/story.h"
#include "core/trade.h"

#include <stdexcept>

namespace ig2 {

void time_advance_clock(Game& game)
{
    auto& m = game.mem;
    int32_t& clock = m.at<int32_t>(0x993a14); // g_Game_Clock
    clock += m.at<int32_t>(0x98ffc4);        // g_Game_SimulationSpeedMultiplier
    m.at<int32_t>(0x99660c)++;               // g_SimTickCount
    m.at<int32_t>(0x990458) = clock / 18000;            // g_Game_CurrentYear
    m.at<int32_t>(0x993284) = clock / 1500 % 12 + 1;    // g_Game_CurrentMonth
    m.at<int32_t>(0x993f08) = clock / 50 % 30 + 1;      // g_Game_CurrentDay
}

bool game_day_began(Game& game)
{
    auto& m = game.mem;
    const int32_t day = m.at<int32_t>(0x993f08);
    int32_t& last = m.at<int32_t>(0x96e44c); // g_GameStartDay
    if (last == day)
        return false;
    last = day;
    if (day == 1 && m.at<int32_t>(0x993284) % 6 == 1 && !m.at<uint8_t>(0xbc806c) && !m.at<uint8_t>(0xbc8198) &&
        !m.at<uint8_t>(0x99c582) && m.at<uint8_t>(0xa08d01)) {
        // ProcessGameSaveLoad(0x18, "Autosave year month 1", 2): ProcessSaveData
        // resizes the fleet and ship lists to their counts + 100 on the way, and
        // every save ends with InitGameVariables (UI timers only) and
        // CleanupGameResources, which rebuilds the fleet and planet unit totals from
        // the ship and tank lists. A fleet's tank strength (+0x68) is a sum of
        // truncated terms, so the rebuild can differ from the running total by one.
        game.resize_fleets(m.at<int32_t>(0x993a58) + 100);       // g_FleetCount
        game.resize_fleet_units(m.at<int32_t>(0x990004) + 100);  // g_FleetUnitCount
        cleanup_game_resources(game);
        // ProcessGameSaveLoad(0x18, "Autosave <year> <month> 1", 2): saves\save24.sav. The
        // port writes its own save of the state the game goes on with, after the
        // clean-up (the original's file is written before it; its load path is not
        // the port's, see docs/changes/to-trace.md).
        if (!game.save_dir.empty())
            save_game(game, game.save_dir / "save24.ig2save",
                      "Autosave " + std::to_string(m.at<int32_t>(0x990458)) + " " + std::to_string(m.at<int32_t>(0x993284)) + " 1");
    }
    return true;
}

void sim_tick(Game& game)
{
    auto& m = game.mem;
    time_advance_clock(game);
    if (game_day_began(game)) {
        if (m.at<int32_t>(0x993f08) % 6 == 1)
            recalculate_empire_economy(game, true, 0);
        empire_daily_update(game);
        if (m.at<int32_t>(0x9a301c) == 0) // g_Debug_AIDisabled
            ai_daily_update(game);
        espionage_service(game);
        process_diplomacy_ai(game);
    }
    update_trade_timers(game);
    info_sample_charts_monthly(game);
    update_research(game);
    story_tick_timers(game);
    story_msg_remove_expired(game);
    diplomacy_daily_update(game);
    planets_repair_buildings(game);
    starmap_update_simulation(game);
    game_check_victory(game);
    m.at<int32_t>(0x993f0c)++; // g_GameTotalMonths (the simulated tick count)
    if (m.at<int32_t>(0x99ec48) == 0 && (m.at<int32_t>(0x99c008) != 0xb || m.at<uint8_t>(0x99c582))) {
        grwar_tick(game); // not while a space battle is shown (single player)
        colony_tick_battle_effects(game);
    }
    // SpaceBattles_UpdateAll (0x56a360): the ten battles' SpaceBattle_Update, only on
    // the battle screen (view 0xb) or in a network game
    if (m.at<int32_t>(0x99c008) == 0xb || m.at<uint8_t>(0x99c582))
        throw std::logic_error("SpaceBattles_UpdateAll: a played space battle (not ported)");
    m.at<uint8_t>(0x999f58) = 0; // g_IsGameSimulationPaused
}

void net_step_commands(Game& game)
{
    spies_count_hired(game);
}

} // namespace ig2
