// The colonies' economy: RecalculateEmpireEconomy (0x45fc90) and its helpers.
//
// RecalculateEmpireEconomy(full, planet) walks the owned planets (all of them, or
// only `planet` when it is not 0) and works out from their buildings which ones are
// manned and powered, the energy balance, the per-type building counts and outputs,
// the ship and tank production capacities, the defences, the labs, the spy limit
// and the trade ports. With `full` (the sim tick on days 1, 7, 13, 19 and 25) it
// also rolls the planets' weather, runs the revolt counters, advances construction,
// moves the 19 problem levels and the morale, grows the population (day 1), collects
// the taxes and lets the colonies' auto-build pick and place a building per empire.
// See port/README.md (the economy).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

void recalculate_empire_economy(Game& game, bool full, int planet);

// Item_GetPrice (0x470fe0)(empire, item): the item's price (+0x14 of the item
// record); races 4 and 7 pay 0.75 for item 13, race 5 pays 0.7000001 for items
// up to 0x50 and from 0x91 on except 13 and 14 (both truncated).
int item_get_price(Game& game, int empire, int item);

// Planet_FindInfoTagInRange (0x524bc0)(planet, lo, hi): the first of the planet's
// info tags 1..5 in lo..hi, else 0.
int planet_find_info_tag_in_range(Game& game, int planet, int lo, int hi);

} // namespace ig2
