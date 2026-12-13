// The played space battle (src/spwc.c, spacewar.c in ig2source; docs/space-combat.md,
// "How a played battle runs").
//
// Up to 10 battles are kept in g_SpaceBattleDataArray (0xa9e6c8, 0x2dec bytes each);
// g_pCurrentSpaceBattleData (0x6f1490) points at the one being set up or run. The
// battle's objects (600 bytes each, at most 120: +0xc20, count +0xc28), their lists
// and the shot lists are malloc'd: they live in the port's heap arena (Memory::alloc),
// so the original's pointers and offsets carry over.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// g_pCurrentSpaceBattleData
uint32_t space_battle_current(Game& game);

// GetShipClassIndex (0x572c60)(empire, design): the design's row in the ship template
// table (0..11): hulls below 0x4d give (min(hull, 0x11) - 5) / 2; the four tech models
// 0x4d..0x50 give 8..11 and copy their model file name into the race's template row.
int ship_class_index(Game& game, int empire, int design);

// AddShipToSpaceBattle (0x5731d0)(side, design or 0x8000 + class, empire, fleet unit,
// orbital pointer, object, extra), thiscall on the battle: a ship (or an asteroid or
// orbital structure) as a battle object. Returns its object index, -1 when the 120
// objects are used.
int space_battle_add_ship(Game& game, uint32_t battle, int side, int design, int empire, int unit, uint32_t extra_ptr,
                          int object, int extra);

// ModifyShipWeaponSlotCount (0x5775e0)(object, weapon, count, unit), thiscall on the
// battle: count more of a weapon on the object; a new weapon gets a slot (0x70 bytes)
// with the weapon table's values and a first reload draw.
void space_battle_add_weapon(Game& game, uint32_t object, int weapon, int count, int unit);

} // namespace ig2
