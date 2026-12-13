// Space battles that are resolved on the starmap (no battle screen), and how a
// battle starts. ig2source docs/battles.md describes the rules.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// StartFleetBattle (0x5c3920)(attacker fleet, defender fleet or 0, target planet or
// 0): fills the battle's fleet table, finds the planet the battle is at, reveals the
// fleets' technology to each other, runs the story's battle-start hook, declares war,
// then plays the battle (a battle screen: not ported) or resolves it
// (SimulateSpaceBattle). An attacker left with ships and tanks then invades the
// target planet.
void start_fleet_battle(Game& game, int attacker, int defender, int planet);

// SimulateSpaceBattle (0x5c1f40)(fleet 1, fleet 2 or 0, planet or 0): the automatic
// battle. Returns the winning empire.
int simulate_space_battle(Game& game, int f1, int f2, int planet);

// StartPlanetInvasion (0x5c35d0)(fleet, planet): a fleet with tanks lands them on
// the planet (a story planet's shield destroys it: not ported). The empires learn
// each other's tank and building technology; the battle is automatic for an
// overrun (hull over 5 times the planet's fortress and tank strength) or when
// neither side is human, else played (not ported). The invasion declares war. When
// the invaders survive, the planet is theirs and counts as a battle won.
void start_planet_invasion(Game& game, int fleet, int planet);

// Story_OnGroundBattleEnd (0x5dd260)(fleet, planet, attacker won): the story's ground
// battle end trigger.
void story_on_ground_battle_end(Game& game, int fleet, int planet, bool attacker_won);

} // namespace ig2
