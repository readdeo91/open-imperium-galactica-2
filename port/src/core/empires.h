// Empires: money and budget.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// Empire_UpdateBudgetShares (0x5254c0): for each of 18 empires, the five budget
// shares (doubles at 0x999c00 + (e-1)*0x30) = ftol(percent * 100 / the sum of the
// first three percents) / 100, percents at 0x96dfb0 + (e-1)*0x30; then the first
// three shares are nudged by 0.01 until they sum to at least 1, and an excess is
// taken from the first (a negative rest from the second, then the third).
void empire_update_budget_shares(Game& game);

// InitializeEmpireResources (0x525690)(reset, empire): with `reset` the percents of
// empire `empire` (0 = all 18) become 0, 40, 40, 20, 10, 10; then the shares; then
// for that empire (or all) the money limits are cleared (the first two only with
// `reset`) and the five budget pools = share * money.
void initialize_empire_resources(Game& game, bool reset, int empire);

} // namespace ig2
