// Money, the market of ship designs and trade deliveries.
//
// The market (g_MarketSlots 0x99ca88, up to 40 slots of 0x84 bytes: a copy of a unit
// design record, g_Market_SlotCount 0xba4978) offers designs for sale; a slot whose
// kind (short +0x16) is <= 0 is free. A bought design is delivered later: trade
// records per empire 1..18 (g_TradeRecords_E1Planet 0xba68e8 + (e-1)*0x1db0, 50
// records of 0x98 bytes; counts g_TradeRecordCounts_Array 0xba4834): +0 planet,
// +4 days left, +8 market slot, +0xc count, +0x10 money paid, +0x14 the design
// (0x84 bytes).
//
// Market slot / design record fields used here: +0x00 name, +0x16 short kind (1 ship,
// 2 tank), +0x24 price, +0x34/+0x35/+0x36/+0x38 kind flags, +0x37 not for sale,
// +0x40 short race, +0x44 chassis, +0x48 hull item, +0x6c count offered, +0x70 byte,
// +0x74/+0x78/+0x7c year, month, day offered, +0x80 story design id.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// Time_DateToTicks (0x523c00)
inline int date_to_ticks(int year, int month, int day, int ticks) { return ticks + (day - 31 + (month + year * 12) * 30) * 50; }

// AddEmpireMoney (0x525890)(empire, pool, amount): the empire's money is kept in
// budget pools (doubles at 0x982990 + empire*0x30 + pool*8; pools 1..3 make up the
// money at 0x99c010 + empire*8). A gain goes to `pool`, or (pool <= 0) to pools 1..5
// by the empire's shares (0x999bd0); a computer empire's gain is first multiplied by
// the difficulty's factor (0x6bd128: 0, 0.75, 1.2, 1.6, 1.5) and halved in network
// games. A cost is taken from `pool` (up to what it holds), then from the other pools
// above their limits (0x9932e8); with pool 0 and too little money it empties the
// pools and charges the rest by the shares (money goes below 0) and returns false; with
// a pool > 0 and too little money it changes nothing and returns false.
bool add_empire_money(Game& game, int empire, int pool, double amount);

// GetEmpireMoney (0x525770)(empire, pool): what a pool can spend: pool <= 0 the
// money; else the pool plus the other pools 1..3 above their limits, at most the
// money above limit 0 (0x9932e0), and 0 when the pool's share is below 0.01.
double get_empire_money(Game& game, int empire, int pool);

// CountUnitsOfTypeOnPlanet (0x51d790): built buildings of a type on a planet
// (`working`: only those with flag +0x19 bit 0).
int count_units_of_type_on_planet(Game& game, int planet, int type, bool working);

// Story_PickRandomPoolDesign (0x5d40aa): a random story design id from 10000 to
// g_StoryNumAvailableDesigns - 1 (stream 11); its chassis to `chassis`; 0 when no
// story design has that id.
int story_pick_random_pool_design(Game& game, int32_t& chassis);

// Story_GetOrAddRaceDesign (0x5d3e7f)(empire, story id, fallback): the empire's
// design with that story id (from design 40 on), else a new design made from the
// story design, else `fallback`.
int story_get_or_add_race_design(Game& game, int empire, int story_id, int fallback);

// UpdateTradeTimers (0x64d590): see port/README.md (the simulation tick).
void update_trade_timers(Game& game);

// HandleTradeBuyMessage (0x64cc70): the step's purchases (command 0x51, a 0x98-byte
// trade record: +0 planet, +4 days, +8 market slot, +0xc quantity, +0x10 price).
void process_trade_completion(Game& game, int empire, uint8_t* record);

struct StepCommands;
void trade_buy_commands(Game& game, StepCommands& cmds);

} // namespace ig2
