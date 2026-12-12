#include "core/tick.h"

#include "core/ai_daily.h"
#include "core/economy.h"
#include "core/empires.h"
#include "core/game.h"
#include "core/starmap_sim.h"
#include "core/trade.h"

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
        !m.at<uint8_t>(0x99c582) && m.at<uint8_t>(0xa08d01))
        game.not_ported("the half-year autosave");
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
        game.not_ported("Espionage_Service");
        game.not_ported("ProcessDiplomacyAI");
    }
    update_trade_timers(game);
    for (const char* step : {"InfoUI_SampleChartsMonthly", "UpdateResearch", "Story_TickTimers",
                             "StoryMsg_RemoveExpired", "Diplomacy_DailyUpdate", "Planets_RepairBuildings"})
        game.not_ported(step);
    starmap_update_simulation(game);
    game.not_ported("Game_CheckVictory");
    m.at<int32_t>(0x993f0c)++; // g_GameTotalMonths (the simulated tick count)
    game.not_ported("GrWar_Tick, Colony_TickBattleEffects");
    game.not_ported("SpaceBattles_UpdateAll");
    m.at<uint8_t>(0x999f58) = 0; // g_IsGameSimulationPaused
}

void net_step_commands(Game& game)
{
    auto& m = game.mem;
    for (uint32_t e = 1; e <= 8; e++) {
        int32_t& hired = m.at<int32_t>(0x96f4f4 + e * 4);
        hired = 0;
        if (m.at<uint8_t>(0x96e438 + e) == 5 || !m.at<uint8_t>(0x99c620 + e)) // g_Empire_Race, g_EmpireActiveFlags
            continue;
        const int slots = m.at<int32_t>(0x99036c + e * 4); // g_Empire_SpySlotCount
        for (int s = 1; s <= slots; s++) {
            const uint32_t rec = 0x993f30 + (static_cast<uint32_t>(s) + e * 13) * 0x4c; // g_Spy_Records
            if (m.at<int16_t>(rec + 0x10) > 0 && m.at<int16_t>(rec + 0x16) == 0)
                hired++;
        }
    }
}

} // namespace ig2
