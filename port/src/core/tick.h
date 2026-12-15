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
// What writing a save does to the running game (any save: the half-year autosave
// and the player's): the ground battles' save effects, the fleet lists resized and
// CleanupGameResources.
void game_save_effects(Game& game);
bool game_day_began(Game& game);

// MainGameLoop_Update (0x4c1140) on every 50 ms tick, step or not: the total tick
// count (g_GameTotalTickCount 0x98fff0, unless g_Game_InitializationComplete or
// g_UI_AnimInProgress is set).
void tick_pass(Game& game);

// MainGameLoop_Update's tick without a simulation step (0x4c15cb: g_Game_Paused, or
// in single player g_Game_InitializationComplete or g_UI_AnimInProgress): on the
// colony screen g_MainLoop_UpdateTimer (0x9a30c8) counts to 60, and every 60th such
// tick runs RecalculateEmpireEconomy(0, 0), which adds to the per-planet totals
// (labs, spy centres, firepower) as a colony day does. So keeping the game paused on
// a colony screen changes those totals.
void paused_tick(Game& game, int view); // view: g_CurrentViewMode

// One simulation step of a single-player game on the starmap or a ground battle
// screen, as MainGameLoop_Update runs it (see port/README.md). Steps not ported
// are listed in game.missing.
void sim_tick(Game& game);
// The day's part of a step (Time_AdvanceClock .. Game_CheckVictory), which sim_tick
// skips while a battle is being played.
void sim_day(Game& game);

// The command processors at the end of Net_AdvanceStep (0x4e5b10), every step, in
// the original's order, over the step's commands (core/commands.h):
// ProcessColonyViewCommands, Net_ReceiveResearchCommands, UpdateStarmapVisuals,
// ProcessDesignMessages, Diplomacy_ProcessCommands, Net_ReceiveSpyCommands (then
// the hired spies recounted: g_Empire_SpiesHired 0x96f4f4, state > 0, not a
// candidate; empires 1..8 not of race 5 and active), Net_ReceiveBudgetCommands,
// Net_ProcessStoryCommands, HandleTradeBuyMessage, Net_ProcessSpaceBattleCommands.
// Ported commands: 0x15, 0x16, 0x1b, 0x1f, 0x26, 0x29..0x2b, 0x132 and the spy commands. Every
// other command is taken and named in game.missing.
struct StepCommands;
void net_step_commands(Game& game, StepCommands& cmds);

} // namespace ig2
