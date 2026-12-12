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

namespace ig2 {

// Empire_DailyUpdate (0x4d97f0), once a day and at the end of the set-up:
// 1. military strength (1.0 + per planet (defence/200 + tanks + fortress +
//    population/2000) + per fleet (firepower + tank strength)), planet counts,
//    fleet defence; main empires without planets lose a day (HandleEmpireDefeat at
//    0, or below 96 with strength 1.0: not ported);
// 2. per pair of active empires (a, b) the diplomacy record 0x26 bytes at
//    0x9fc150 + (19a + b) * 0x26: relative strength from log(strength a / b), decay
//    of grudges and talk, treaty affinity, trust, fear, the effective trust, the
//    planets' mean Manhattan distance, shared views (third empires' attitudes);
// 3. attitude from all of these, limited by the relation; allies (relation 4+)
//    learn each other's researched items; values limited to 0..10000 (the message
//    count is set to 0 whenever it is not: a bug, kept);
// 4. AI war states.
// All x87 sums are done in doubles as the original's 53-bit precision does.
void empire_daily_update(Game& game);

} // namespace ig2
