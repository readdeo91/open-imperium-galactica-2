// Ground wars (GrWar*, grwar.cpp of the original): each planet's ground battle
// state, g_GrBattle_Groups - 0x330 = 0x789240 + (planet - 1) * 0x8ec in the image
// (its unit lists are heap, Game::ground_groups, not ported yet).
//   +0x148 int (-1: no battle running)  +0x180 int unit count  +0x188 alive flags (heap)
//   +0x18c int planet                   +0x330 unit pointers (heap)
//   +0x88c byte   +0x8b1 + e: empire e has units   +0x8c8 int cached winner
//   +0x8cc byte winner cached           +0x8d8 + e: empire e has units with flag 0x800000
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

inline uint32_t grwar_battle(int planet) { return 0x789240 + static_cast<uint32_t>(planet - 1) * 0x8ec; }

// GrWar_GetWinner (0x427540): the empire holding the planet's ground, -10 when no
// one, -1 while the battle goes on. A running battle (+0x148 != -1) in single
// player: -1. Otherwise the cached winner, or (computed from the units, cached) the
// one empire with units. Units: not ported.
int grwar_get_winner(Game& game, int planet);

// UpdateGlobalCombatStatus (0x4645c0): g_Planet_GroundWarOn (planet record +0x64)
// for owned planets is "the winner is -1"; units of a running ground war mark their
// fleets as in battle (not ported). Unowned planets: 0.
void update_global_combat_status(Game& game);

} // namespace ig2
