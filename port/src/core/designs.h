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
#include <string>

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
// UnitDesign_AllocateSlot (0x51f620)(empire, race): the last design marked free
// (short +0x16 < 0) or a new one at the end; cleared, +0x18 = 1, race = `race` or
// the empire's. Returns its index.
int unit_design_allocate_slot(Game& game, int empire, int race);

// UnitDesign_IsSame (0x51fd30)(a, b): the same kind (+0x16), race (+0x40), chassis
// (+0x44), hull (+0x48) and item count (+0x4c), and the same items (+0x51..) and
// their numbers (+0x5e..).
bool unit_design_is_same(const uint8_t* a, const uint8_t* b);

// Design_CountUnits (0x476000)(empire, holder, design) and Design_SumUnitValue
// (0x4761a0): the empire's ships (fleet units), tanks (stacks) and, with holder 0,
// orbit units whose design is `design` or was replaced by it (+0x1c); holder (a
// fleet, or -planet for stacks) narrows it. The count, or the sum of their designs'
// prices (+0x24).
int design_count_units(Game& game, int empire, int holder, int design);
int design_sum_unit_value(Game& game, int empire, int holder, int design);

// FinalizeDesignProcess (0x4765e0)(empire, holder, design): units whose design was
// replaced by `design` (+0x1c) take it; then CleanupGameResources.
void finalize_design_process(Game& game, int empire, int holder, int design);

// CancelDesignProcess (0x476770)(empire, holder, design): when the design was
// replaced (+0x1c), the empire's ships and tank stacks of it (in `holder` only when
// not 0) take the replacement; a planet's stacks (holder < 0) also switch the ground
// battle's groups (GrWar_SwitchGroupsToDesign, when `holder` is that planet).
// Then CleanupGameResources.
void cancel_design_process(Game& game, int empire, int holder, int design);

// Design_DeleteUnits (0x51f710)(empire, design, holder, mark): the empire's ships and
// tanks of the design (or one it replaced) go (in `holder` only when not 0; a
// planet's leave its ground battle too, GrWar_DeleteUnitEntry for each), then
// fleets left empty. With holder 0 also its orbit units and the design's production
// queue entries, and with `mark` the design itself (+0x16 = -1).
void design_delete_units(Game& game, int empire, int design, int holder, bool mark);

// The design screen's helpers. A design index < 1 is the edit copy
// (g_DesignUI_EditDesign 0x96e338).
// Design_CopySlot (0x51fc70)(empire, from, to): the record `from` over `to`; nothing
// when both are < 1.
void design_copy_slot(Game& game, int empire, int from, int to);
// UnitDesign_IsSameSlots (0x51fe40)(empire, a, b): UnitDesign_IsSame of the two;
// false when both are < 1.
bool unit_design_is_same_slots(Game& game, int empire, int a, int b);
// UnitDesign_ClearEmptySlots (0x51ffe0)(empire, index): slots 1..12 with no items
// (+0x5d+i == 0) lose their item (+0x50+i).
void unit_design_clear_empty_slots(Game& game, int empire, int index);
// Design_MakeNumberedName (0x476f90)(empire, name): `name` without its trailing
// digits, then one past the highest number among the empire's live designs whose
// names start with that prefix (their trailing digits, whatever stands between); the
// name unchanged when no number is due or prefix + number is over 14 characters.
std::string design_make_numbered_name(Game& game, int empire, const char* name);
// Design_GetSlotTypeName (0x471230)(design, slot): the address of the slot's type
// name (g_DesignSlotTypes_Name 0x6bd154 + type * 0x54; type -1 when not found).
uint32_t design_slot_type_name(Game& game, const uint8_t* design, int slot);

// ProcessDesignMessages (0x47c7e0): the step's design commands 0x33..0x3b.
struct StepCommands;
void design_commands(Game& game, StepCommands& cmds);

// Tutorial_SignalEvent (0x64ede0)
void tutorial_signal_event(Game& game, int event);

} // namespace ig2
