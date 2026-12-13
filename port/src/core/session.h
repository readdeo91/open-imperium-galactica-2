// InitializeGameSession (0x4bfc00): a new game.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// The part from InitRandomTable(seed) on (the part before it sets the scenario
// name, difficulty and player empire from the menu or config; ported later).
// mode: 0 campaign, 2 network, 3 quick start / free game.
void initialize_game_session_from_seed(Game& game, uint32_t seed, int mode);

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
