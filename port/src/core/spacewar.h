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
#include <vector>

namespace ig2 {

// g_pCurrentSpaceBattleData
uint32_t space_battle_current(Game& game);

// GetShipClassIndex (0x572c60)(empire, design): the design's row in the ship template
// table (0..11): the Transport 0xc, Colony ship 0xd and Terraformer 0xe give 4, 5 and 6,
// other hulls below 0x4d (min(hull, 0x11) - 5) / 2; the four tech models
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

// AddShipsToBattle (0x577a70)(battle, carrier, kind, empire, owner, design, count,
// wings): `count` fighters of a kind (clamped 0..3) in `wings` wings (0xa8 bytes each
// at +0xc24; their draw records, 0x4c bytes, in the kind's list at +0x15cc), each placed
// at the side's centre plus three GetRandom(6, 200, 999) offsets and headed at the
// battle's centre.
void space_battle_add_fighters(Game& game, uint32_t battle, uint32_t carrier, int kind, int empire, uint32_t owner_ptr, int design,
                               int count, int wings);

// AddOrbitalStructureToBattle (0x577790)(kind, count, hits, owner), thiscall on the
// battle: at most 50 (+0xc90, 0xa8 bytes each at +0xc94). The planetary guns 0x71..0x74
// fire weapons 0x14..0x17 (first reload GetRandom(6, 0, reload - 1)); the position is
// the planet's (+0x84c..) plus its radius (+0x858 << 10) along a normalised
// (-100, GetRandom(6,0,99) - 80, GetRandom(6,0,99) - 180), parts swapped (z, y, x).
// The shields 0x79..0x7b scale by 1.3, 1.5, 1.8.
void space_battle_add_orbital(Game& game, uint32_t battle, int kind, int count, int hits, uint32_t owner_ptr);

// ClearSpaceBattleSlot (0x5741c0)(battle): the record's start state: the relation
// table, the grid (128 x 128 x 10 cells of 3.0), the object, scene and particle lists
// (malloc'd), the shot effect lists, the asteroid field (GetRandom(6, 0, 1) for one at
// all, then (6, 0, 2), (6, 0, 5), (6, 0, 7)) and the weapon damage tables.
void space_battle_clear_slot(Game& game, uint32_t battle);

// SpaceBattle_OrderMove (0x579870)(z, x, y, object), thiscall on the battle, outside the
// editor: the object's destination (+0x64..) snapped to its cell (+0x74..), copied to
// +0xb4..+0xd0; nothing for an object with +0x1c0 set.
// SpaceBattle_ToggleShipSelection (0x588f60)(object), thiscall on the battle
void toggle_ship_selection(Game& game, uint32_t battle, int k);
void space_battle_order_move(Game& game, uint32_t battle, float z, float x, float y, int object);
void space_battle_order_ship_attack(Game& game, uint32_t battle, int ship, int target);
void space_battle_process_retreat(Game& game, uint32_t battle, int empire);
void space_battle_order_attack_defence(Game& game, uint32_t battle, int ship, int defence);
void space_battle_set_defence_target(Game& game, uint32_t battle, int defence, int target);
void space_battle_remove_object(Game& game, uint32_t battle, int object);
void init_space_battle_data(Game& game, uint32_t battle);
void space_battle_finish(Game& game, uint32_t battle);
void space_battle_update_status(Game& game, uint32_t battle); // SpaceBattle_UpdateStatus (0x58d7b0): see spacewar.cpp
void space_battle_leave_view(Game& game);
// one frame of the battle screen's speech rests (the end of the screen's frame function)
void space_battle_speech_frame(Game& game);

// SpaceBattle_SetWeaponMask (0x588de0)(object, and, or), thiscall on the battle: a live
// object's weapon mask +0x1bc = (+0x1bc & and) | or (network message 0x44f, the battle
// screen's weapon buttons)
void space_battle_set_weapon_mask(Game& game, uint32_t battle, int object, uint32_t and_mask, uint32_t or_mask);
// the battle screen opening on the current battle (SpaceBattle_EnterView's scene set-up)
void space_battle_enter_view(Game& game);
// the battle screen's parts of it (spacewar.cpp)
bool space_battle_setup_scene_state(Game& game);
std::vector<uint32_t> lightning_bolts(Game& game, uint32_t battle); // the bolts to draw (bolt.h)
void space_battle_scale_scene(Game& game, uint32_t battle, float f);
void space_battle_free_scene_state(Game& game, uint32_t battle);
void space_battle_add_object_lines(Game& game, uint32_t battle); // SpaceBattle_AddObjectLines

// SpaceBattle_DeploySideFormation (0x574c10)(side), thiscall on the battle: the
// formation turned to face away from the empires' centres, the slots near objects
// already placed taken, the side's ships added, each facing the centre and sent to its
// slot's first waypoint.
void space_battle_deploy_side(Game& game, uint32_t battle, int side);
bool space_battle_apply_formation(Game& game, uint32_t battle, const char* name);

// SpaceBattle_SetupForces (0x575310)(battle): each fleet's ships (sorted per side) and
// fighter wings, the planet's guns, shields and orbit units, the formations
// (SPACEWAR\felallas0 for at most five ships, else felallas1) and the sides' centres.
void space_battle_setup_forces(Game& game, uint32_t battle);

// InitSpaceBattle (0x569d30): a battle slot for the fleets in g_SpaceBattle_Fleet1..
// (one already running that has one of them, else the first free one, cleared),
// its forces, and the relations. Returns the slot, -1 when all ten are in use.
int space_battle_init(Game& game);

// SpaceBattle_RunStep (0x5822d0)(battle): one step of a played battle.
void space_battle_run_step(Game& game, uint32_t battle);

// SpaceBattles_UpdateAll (0x56a360), called on the battle screen (or in a network
// game): each running battle's SpaceBattle_Update (0x582680), g_BattleSpeedMultiplier
// steps of SpaceBattle_RunStep.
void space_battles_update_all(Game& game);

} // namespace ig2
