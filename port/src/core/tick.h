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

} // namespace ig2
