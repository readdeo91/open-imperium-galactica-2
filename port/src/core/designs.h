// Unit designs: each empire's ship and tank designs (0x84-byte records, heap arrays
// g_EmpireUnitDesigns[empire] 0x990a00; design 0 unused; designs 1..40 come from the
// defaults g_DefaultUnitDesigns 0x6d41f8).
//
// A design record: +0x16 short chassis kind, +0x20 build work, +0x24 price, +0x28
// byte tank capacity, +0x2c firepower, +0x30 hull, +0x34..+0x39 chassis flags
// (colony ship, terraformer, small craft, orbit unit, mobile base, flag 0x39),
// +0x3c float (speed or evasion), +0x40 short race (slot layout set), +0x44 chassis,
// +0x48 hull item, +0x4c slot count, +0x51.. item per slot, +0x5e.. amount per slot,
// +0x6a shield level, +0x6b, +0x70.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

// The design record of `empire`'s design `index` (the design screen's edit copy
// g_DesignUI_EditDesign for index < 1; with `market`, market slot `index`).
uint8_t* unit_design(Game& game, int empire, int index, bool market = false);

// UnitDesigns_ResizeArrays (0x51fe90): an empire's design array is made
// count + 10 long when it has none, is too short, or has more than 10 spare.
void unit_designs_resize_arrays(Game& game);

int design_count_slots(Game& game, int race, int chassis);              // Design_CountSlots 0x4711f0
int design_slot_capacity(Game& game, int race, int chassis, int slot);  // Design_GetSlotCapacity 0x471260
bool design_item_fits_slot(Game& game, int chassis, int item, int slot, int min_status, int empire, int race); // 0x4712c0
int item_build_work(Game& game, int empire, int item); // Item_GetBuildWork 0x471080: race 4 builds item 13 in half
int item_price(Game& game, int empire, int item);      // Item_GetPrice 0x470fe0

// UnitDesign_FitBestEquipment (0x520020): each slot of the design gets the
// researched item the empire's race likes best (+100; tanks with `tank_prefs` use the
// tank table), minus 100 for some item groups per race, and as many as fit.
void unit_design_fit_best_equipment(Game& game, int empire, int index, bool tank_prefs);

// UnitDesign_RecalcStats (0x520350): build work, price (with `with_price`), tank
// capacity, firepower and hull from the chassis and items; armour (0x31-0x36) and
// item 0x25 then add a share of the totals.
void unit_design_recalc_stats(Game& game, int empire, int index, bool market, bool with_price);

// InitializeUnitDesign (0x51f480): clears a design's state and slots.
void initialize_unit_design(Game& game, int empire, int index);
// UnitDesign_AllocateSlot (0x51f600)(empire, race): the last design marked free
// (short +0x16 < 0) or a new one at the end; cleared, +0x18 = 1, race = `race` or
// the empire's. Returns its index.
int unit_design_allocate_slot(Game& game, int empire, int race);

// Tutorial_SignalEvent (0x64ede0)
void tutorial_signal_event(Game& game, int event);

} // namespace ig2
