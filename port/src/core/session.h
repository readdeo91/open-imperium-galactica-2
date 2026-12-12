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

} // namespace ig2
