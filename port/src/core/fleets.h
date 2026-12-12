// Fleets (0x80-byte records, g_Fleets) and their ships (6-byte entries,
// g_FleetUnits) and tanks (8-byte stacks from g_TankStacks 0x999fa0). The
// original keeps fleets and ship entries on the heap; here they are in Game.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>
#include <string>

namespace ig2 {

// CreateNewFleet (0x51cd50): reuses the last free record (+0x15 owner 0xff), else
// appends (capacity g_Fleets_Capacity grows by 100). Name copied without a bound;
// +0x15 owner, +0x16 story id, +0x19+owner known flag, +0x30/+0x34 position,
// +0x38 speed (/100; 0 means 6, above 1 also +0x3c), +0x53 bit 3 when the name is
// not the default one. Returns the fleet.
int create_new_fleet(Game& game, const std::string& name, int owner, int story_id, float x, float y, float speed);

// Fleet_AddOneUnit (0x51e2e0) with FleetTotals_AddShips (0x51e0c0): one ship of
// the owner's design.
void fleet_add_one_unit(Game& game, int fleet, int design);

// AddUnitToFleet (0x51e8b0) for a fleet (> 0): Tanks_Add (0x51e6d0) and
// UnitTotals_Add (0x51ec20). Planets (fleet <= 0) are not ported yet.
void add_unit_to_fleet(Game& game, int fleet, int design, int count);

// FleetTotals_AddShips (0x51e0c0): a fleet's ship totals (+0x54 count, +0x60
// firepower, +0x6c hull, +0x78 tank capacity; colonizers, terraformers).
void fleet_totals_add_ships(Game& game, int fleet, int design, int n);

// UnitTotals_Add (0x51ec20): tanks (design kind 2) add to the count and to the
// strength sqrt(hull * firepower) * n (x87 doubles, truncated); other kinds to a
// fleet's ship and fighter totals. Owner <= 0 is planet -owner.
void unit_totals_add(Game& game, int owner, int design, int n);

// The quick-start fleets of InitializeGameSession (0x4c0a1d..0x4c0c8d): per
// active empire 1-8 a fleet 15 above story planet -k (Story_ResolvePlanet mode 2)
// with 2-3 ships of design 0x2b (more for the player at difficulty 1 and 2) and
// tanks 0x2a ×8, 0x29 ×2; the player's planet becomes the current one. Then the 8
// traders (owner 9, story ids 10001..10008, speed 5: a leftover argument on the
// stack) at random positions (GetRandom line 0xc79, the second draw is x), one
// ship of design 8 each.
void create_quick_start_fleets(Game& game);

} // namespace ig2
