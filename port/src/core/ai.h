// The computer empires' start: InitTaskQueue and the AI's unit designs.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// ProcessAIAgents (0x4da970)(empire, all): for a computer empire, per chassis 1-24
// a primary design and (single player, plain chassis without prerequisite) a
// secondary one: kept in g_AI_DesignTarget_Primary/Secondary (25 shorts per empire
// from 0x9fbbbc). A missing one is made once the chassis' hull is researched (an
// existing unused design 41.. of the chassis, else a new slot), named by
// UnitDesign_MakeRaceName, then fitted (when g_AI_RedesignTimer is 0) and
// recalculated; planets building it get the work difference. Chassis 13 and 14
// only with `all` or the empire's AI flag. Then, with the timer at 0, the other
// designs 41.. are refitted. Ends with CleanupGameResources.
void process_ai_agents(Game& game, int empire, bool all);

// UnitDesign_MakeRaceName (0x51fcd0): s_design.txt (keyed table 0x3b) number
// (chassis + empire*100)*10 + secondary, then (secondary) one less, then
// chassis*10, then the chassis' hull item name.
void unit_design_make_race_name(Game& game, int empire, int chassis, uint8_t* design, int secondary);

// CleanupGameResources (0x51e9b0): every fleet's and planet's totals recounted
// from the ship entries and tank stacks; entries of fleets past the count freed.
void cleanup_game_resources(Game& game);

// InitTaskQueue (0x4da660): AI state per empire (ProcessAIAgents for the main
// empires), the diplomacy matrix start values, Empire_DailyUpdate, empires without
// planets inactive, production plans cleared.
void init_task_queue(Game& game);

} // namespace ig2
