// InitializeGameSession (0x4bfc00): a new game.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// The part from InitRandomTable(seed) on (the part before it sets the scenario
// name, difficulty and player empire from the menu or config; ported later).
// mode: 0 campaign, 2 network, 3 quick start / free game.
void initialize_game_session_from_seed(Game& game, uint32_t seed, int mode);

// InitializeGameSession (0x4bfc00)(seed, mode, race, difficulty): the whole of it. A
// race or difficulty of 0 reads the config's "campaign" / "Difficulty" (not ported:
// taken as 0, the free game's defaults for the race, the current difficulty kept).
void initialize_game_session(Game& game, uint32_t seed, int mode, int race, int difficulty);

// SingleStartGame (0x4e8d30): the network state of a single-player game.
void single_start_game(Game& game);

// Debug_LoadInitFile (0x4cb2f0): init\init in the game folder, lines name=value
// (story, rnd, money, speed, ai, savescenario, measure, scenedit) into the debug
// globals.
void debug_load_init_file(Game& game);

// Skirmish_StartGame (0x4cadf0)(race, players, flag, tech, planets, money, difficulty,
// population): a free game for the player's race against `players` computer empires.
void skirmish_start_game(Game& game, int race, int players, int flag, int tech, int planets, int money,
                         int difficulty, int population);

// MainMenu_StartCampaign (0x4c3ef0): only while g_MainMenu_CampaignStarting is set
// and the emblem animation (g_MainMenu_EmblemAnim) is at 100. The empires as
// Skirmish_StartGame's (all computers, the player's empire is set by the session
// from the race); g_Difficulty from the menu's choice (0: 1, 1: 4, 2: 2; another
// keeps it); InitializeGameSession(g_Debug_RandomSeed or the time, 0, the race + 1,
// g_Difficulty); paused. The intro video of empires 1, 3 and 5 is not ported.
void main_menu_start_campaign(Game& game);

// CleanupPlanetData (0x42dbf0): frees a planet's ground battle object lists (object
// `index`, planet index + 1) and zeroes their pointers and counts.
void cleanup_planet_data(Game& game, int index);

// SetGameSpeed (0x525e70)(setting, force): the speed buttons. Alone: 1, 2, 3 give the
// simulation step 1, 4, 16 (battles 1, 2, 4); nothing while a space battle holds the
// speed. In a network game the host's g_NetGame_SpeedSetting rules unless forced.
void set_game_speed(Game& game, int speed, bool force);

// SetGamePaused (0x525fe0)(paused, force): in a network game only forced, and never
// unless the host's speed setting is 4 (then always unpaused).
void set_game_paused(Game& game, bool paused, bool force);

} // namespace ig2
