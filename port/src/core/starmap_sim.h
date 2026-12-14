// The starmap's simulation step (Starmap_UpdateSimulation 0x5c3e70): radar and who
// sees what (every 10th tick), then fleets: movement, arrivals, battles.
//
// Fleet record fields used (0x80 bytes, Game::fleets):
//   +0x15 owner (0xff free)   +0x16 short story id   +0x18 flags (bit 0: no radar)
//   +0x19 + e: seen by empire e (e = 0..18)
//   +0x30/+0x34 float x, y    +0x38 float speed      +0x3c float speed override
//   +0x40 short order         +0x42 short target kind (1 planet, 2 fleet)
//   +0x44 float target        +0x4c short colonizers +0x4e short terraformers
//   +0x52 flags (bit 0 in a space battle, 3/4 no colonizer/terraformer count,
//         5 hidden, 6 story radar alert)   +0x53 flags (bit 4 cloaked)
//   +0x7c float radar radius
// Planet radar: g_Planet_RadarLevel (planet record +0x4e); an empire's knowledge of a
// planet: short at planet record +0xb8 + e*2 (g_Empire_PlanetKnowledge_Map).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// Radar_UpdateEmpireRanges (0x5207f0): per empire the radar level (the best of
// items 33..36 researched, +1 for empire 2; the player +g_Story_RadarBoost's 1 in
// single player), its range (g_RadarLevel_Range) and square, and the factor 1.5 for
// computer empires (1 when allied with a human). Entry 0 gets the player's. Returns
// the player's radar level.
int radar_update_empire_ranges(Game& game);

void starmap_update_simulation(Game& game);

// The end of the starmap's fleet-path draw (0x5a4000, called by Starmap_DrawOverlay
// every starmap frame unless g_Starmap_ZoomedInHide): for each wormhole end
// (g_WormholeCount records of 0x1c bytes from 0x99c4c4: end 1 flag +0, fleet +2; end 2
// flag +0xc, fleet +0xe) whose flag is clear and whose fleet (> 0) the player sees
// (+0x19 + player), the flag is set and the fleet is always shown (+0x53 bit 0). The
// simulation reads the flags (the wormholes' fleets stay in the player's sight), so
// this screen code changes the game; a run without the starmap on screen does not.
void starmap_mark_seen_wormholes(Game& game);

// OnUnitBuilt (0x5c1c50): a built or bought unit goes to the planet, its orbit or a
// fleet (see starmap_sim.cpp).
void on_unit_built(Game& game, int planet, int fleet, int design, int count, int redirect, bool to_fleet, int kind,
                   bool pack, bool orbital, bool whole);

// ShowCombatStartedMessage (0x5dd356): the story after a ground battle.
void show_combat_started_message(Game& game);

} // namespace ig2
