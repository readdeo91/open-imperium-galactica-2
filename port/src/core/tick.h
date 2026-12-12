// The simulation tick (MainGameLoop_Update 0x4c1140, its 50 ms game step).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// Time_AdvanceClock (0x523d40): g_Game_Clock += speed, the tick count, and year
// (clock / 18000), month (clock / 1500 % 12 + 1), day (clock / 50 % 30 + 1).
void time_advance_clock(Game& game);

// Game_HalfYearAutosave (0x5240f0): true once per new day (g_GameStartDay holds
// the last). On the 1st of months 1 and 7 it autosaves (single player, option on,
// no tutorial): not ported.
bool game_day_began(Game& game);

// One simulation step of a single-player game on the starmap or a ground battle
// screen, as MainGameLoop_Update runs it (see port/README.md). Steps not ported
// are listed in game.missing.
void sim_tick(Game& game);

// The command processors at the end of Net_AdvanceStep (0x4e5b10), every step, with
// no commands queued: Net_ReceiveSpyCommands (0x59e1e0) recounts each empire's hired
// spies (g_Empire_SpiesHired 0x96f4f4: state > 0, not a candidate; empires 1..8 not
// of race 5 and active). The other processors (ProcessColonyViewCommands,
// Net_ReceiveResearchCommands, UpdateStarmapVisuals, ProcessDesignMessages,
// Diplomacy_ProcessCommands, Net_ReceiveBudgetCommands, Net_ProcessStoryCommands,
// HandleTradeBuyMessage, Net_ProcessSpaceBattleCommands, Net_MultiGetFinished) are
// not ported yet.
void net_step_commands(Game& game);

} // namespace ig2
