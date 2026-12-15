// The spies' day: Espionage_Service (0x59ba30) and what it calls.
//
// Per empire 1..8 (active, race not 5) and spy slot with state > 0: rank-ups by
// experience, counter-espionage experience on day 1, a double agent's chance to be
// found by its own empire's counter-intelligence, the encounter with the target's
// counter-intelligence in the mission's last 50 ticks, the mission countdown and its
// end (the success roll and the mission's effect, experience, the outcome state).
// Then the daily roll for a new spy candidate and the hired-spy recount. See
// port/README.md (the spies' day).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

void espionage_service(Game& game);

// The recount of hired spies (state > 0, not a candidate) of empires 1..8 into
// g_Empire_SpiesHired, at the end of Espionage_Service and of NetStepCommands.
void spies_count_hired(Game& game);

// Espionage_AddLogMessage (0x596530)(what, spy, code, success, state, mission,
// target empire, target, target2, param1..5): stores the event in the g_StorySpy
// globals, raises the story's spy event (single player) and appends a spy report
// (at most 50, the oldest dropped); kinds below 7 other than code 2 also post a
// game message (100 + kind; 100 for code 4 without success).
void espionage_add_log_message(Game& game, int what, int spy, int code, int success, int state, int mission,
                               int target_empire, int target, int target2, int p1, int p2, int p3, int p4, int p5);

// RemoveBuildingFromPlanet (0x520f50)(planet, slot): the building slot is emptied
// and the planet's building count lowered (a self-destruct building also stops
// the planet's timer).
void remove_building_from_planet(Game& game, int planet, int slot);

// Net_ReceiveSpyCommands (0x59dbe0): the step's spy commands (0x47 a spy died, 0x48
// recall, 0x49 new mission, 0x4a a caught spy's fate, 0x4b hire or turn away a
// candidate, 0x4c spend a skill point), then spies_count_hired.
struct StepCommands;

// EstimateSpyEvadeChance (0x59e5c0)(empire, slot, mission, target empire, trials,
// stream): the percent of `trials` tries of the counter-intelligence encounter
// (Spies::encounter's evasion roll) the spy passes; 100 for a mission without an
// enemy target, 0 for a mission without a countdown. Draws from `stream` (the spy
// screen: 1000 trials on stream 0; spy.cpp lines 0xe17, 0xe18).
int estimate_spy_evade_chance(Game& game, int empire, int slot, int mission, int target, int trials, int stream);
void spy_commands(Game& game, StepCommands& cmds);

} // namespace ig2
