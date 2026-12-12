// Research: each item's research status per empire (item record +0x45 + empire:
// 1 locked, 2 prerequisites partly done, 3 researchable, 5 done; 0 not for this
// race).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// Research_UpdateUnlocks (0x4f99b0): for empires 1..g_EmpireCount, a locked item
// (1) becomes 2 when one prerequisite is done or it has none (or the flag at item
// +0xa4 + empire is set); a 2 becomes 3 when all are done; the research cheat makes
// both 3.
void research_update_unlocks(Game& game);

// CompleteResearch (0x4faf80): marks `item` done for `empire` (unless it is), with
// the points (item +0x58 + empire*4) = ftol(cost * the race's multiplier); for a
// human, a new chassis also gets a design (Research_AddDesignForNewChassis). Item
// 0x95 also completes 0xaa.
void complete_research(Game& game, int empire, int item);

// InitializeGameData (0x4bf770)(mode): starting research. Campaign: computer
// empires get items by difficulty. Quick start: every research item up to the
// starting tech level (+1 for computer players above difficulty 3). Then each
// pair of empires 1..8 that both have an item gets its flag for that item.
void initialize_game_data(Game& game, int mode);

} // namespace ig2
