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

// UpdateResearch (0x4fb0a0), every tick for empires 1..18 with an active item:
// the points per tick ((the labs above the item's needs + 5) / 5 * the speed,
// doubled with fast research, times the difficulty's factor for a computer, the
// story bonus for the player), at most what is left, at least 1. With the labs
// met, the cost (the item's cost * the race's cost factor * points / full points)
// is paid from the research pool when it can be and the points added; the
// research money limit (0x993328 + (e-1)*0x30) is the cost of the rest of the
// month's points (else 0). A finished item is completed, the next one picked.
void update_research(Game& game);

// InitializeGameData (0x4bf770)(mode): starting research. Campaign: computer
// empires get items by difficulty. Quick start: every research item up to the
// starting tech level (+1 for computer players above difficulty 3). Then each
// pair of empires 1..8 that both have an item gets its flag for that item.
void initialize_game_data(Game& game, int mode);

} // namespace ig2
