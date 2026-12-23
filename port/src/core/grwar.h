// Ground wars (GrWar*, grwar.cpp of the original): each planet's ground battle
// state, g_GrBattle_Groups - 0x330 = 0x789240 + (planet - 1) * 0x8ec in the image
// (its unit lists are heap: Game::ground_units).
//   +0x148 int (-1: no battle running)  +0x180 int unit count  +0x188 alive flags (heap)
//   +0x18c int planet                   +0x330 unit pointers (heap)
//   +0x88c byte   +0x8b1 + e: empire e has units   +0x8c8 int cached winner
//   +0x8cc byte winner cached           +0x8d8 + e: empire e has units with flag 0x800000
#pragma once

#include "core/game_fwd.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <vector>

namespace ig2 {

// One ground battle unit (a tank group or a building's turret; 0x290 bytes, heap),
// kept in the original's layout. Fields used so far:
//   +0x148 float range        +0x154 list: per member hit points (+0x190 members)
//   +0x158 int hit points     +0x15c int type (turrets: building type + 0x85)
//   +0x188 flags (0x2 dead, 0x10 shown, 0x100 has target, 0x20000, 0x800000,
//          0x4000000 turret, 0x40000000)   +0x18c flags (0x4 not placed yet)
//   +0x194/+0x198 int owner   +0x19c list (+0x190 members)
//   +0x1a0/+0x1a4 colony grid cell   +0x1d0 weapon bits (1, 2, 0x100, 0x400)
//   +0x1d4/+0x1d8/+0x1dc float position   +0x238 int building slot
//   +0x244 int its slot in the planet's list
struct GroundUnit {
    std::array<uint8_t, 0x290> raw{};
    std::vector<int32_t> list154;
    std::vector<int32_t> list19c;
    // the waypoint list (+0x234, CRT_realloc of +0x22c * 8 bytes: x, y), with +0x234
    // marked non-null while the list is held
    std::vector<std::array<int32_t, 2>> waypoints;
    template <class T> T get(std::size_t off) const
    {
        T v;
        std::memcpy(&v, raw.data() + off, sizeof v);
        return v;
    }
    template <class T> void set(std::size_t off, T v) { std::memcpy(raw.data() + off, &v, sizeof v); }
};

// A puff of a damaged unit's smoke (UnitGroup_UpdateSmokeAndPulse's CreateVisualEffect,
// 0x40 bytes: +0 vx, +4 vy, +8 vz, +0xc x (height), +0x10 y, +0x14 z, +0x18 red,
// +0x1c green, +0x20 blue, +0x24 / +0x28 size, +0x2c 0, +0x30 3); the screen draws it
struct GroundSmoke {
    float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, size = 0;
    int red = 0, green = 0, blue = 0;
};

// A planet's units: g_PlanetData +0x330 (pointers) and +0x188 (used flags); the
// slot count (+0x180) is in the image.
// A removed group keeps its object until the slot is reused: the original deletes
// it but leaves the pointer, and some code reads the freed group afterwards.
struct PlanetGroundUnits {
    std::vector<std::unique_ptr<GroundUnit>> units;
    std::vector<uint8_t> used;
    // The battle's losses (+0x8c4, a heap list, newest first; GrBattle_CountLoss):
    // kind (0 a group or a building, 1 a fortress), owner, type (a design, or
    // -building type), count. Only the colony screen frees it.
    std::vector<std::array<int32_t, 4>> losses;
    // Objects of the colony screen's battle: shots (+0xd4, count +0xe0, and +0xdc,
    // count +0xe4, 0x38 bytes each) and attack effects (+0xd8, count +0xe8, 0x44 bytes:
    // CreateTankAttackEffect, the air strikes). Only that screen makes and moves them
    // (not ported), but they stay with the planet, also in saves. A slot whose pointer
    // is null holds an empty vector.
    std::vector<std::vector<uint8_t>> shots_d4, shots_dc, effects_d8;
};

// The ground unit's constructor (inlined in AddTurretToPlanet, AddTankToPlanet and
// SaveGroundWarState): one C runtime rand() for the +0x26c number (and a third of it
// at +0x264, +0x268). The original leaves the fields it does not set as the heap had
// them; the port zeroes them.
std::unique_ptr<GroundUnit> new_ground_unit(Game& game);

// GrWar_UpdateUnitPosition (0x41a360) and GrWar_SetMoveTarget (0x419ee0), for the
// colony screen
void grwar_update_unit_position(Game& game, GroundUnit& u);
void grwar_set_move_target(float* mat, float angle, float* s, bool snap);

inline uint32_t grwar_battle(int planet) { return 0x789240 + static_cast<uint32_t>(planet - 1) * 0x8ec; }

// GrWar_GetWinner (0x427540): the empire holding the planet's ground, -10 when no
// one, -1 while the battle goes on. A running battle (+0x148 != -1) in single
// player: -1. Otherwise the cached winner, or (computed from the units, cached) the
// one empire with units. Units: not ported.
int grwar_get_winner(Game& game, int planet);

// UpdateGlobalCombatStatus (0x4645c0): g_Planet_GroundWarOn (planet record +0x64)
// for owned planets is "the winner is -1"; units of a running ground war mark their
// fleets as in battle (not ported). Unowned planets: 0.
void update_global_combat_status(Game& game);

// The planet's unit in slot i (used), else nullptr.
GroundUnit* grwar_unit(Game& game, int planet, int i);

// Every used ground unit of `empire` built from `design` takes the rewritten design's
// weapons and range (from ProcessDesignMessages, command 0x33).
void grwar_refresh_design_units(Game& game, int empire, int design);

// Building_AddTurrets (0x40c980)(type, -, owner, slot, planet): defence buildings
// 0x1c..0x23 get their turrets (AddTurretToPlanet, 0x40d070): one for 0x1c..0x20,
// 4 for 0x21 and 0x22, 6 for 0x23, sharing the type's hit points, placed around the
// building on the terrain (Colony_GetTerrainHeight).
void building_add_turrets(Game& game, int type, int owner, int slot, int planet);

// ResetPlanetUnitStates (0x40c920)(slot) of a planet: its units on the building
// slot are placed (+0x18c bit 2 cleared) and the cached winner dropped. Also what
// Building_FinishConstruction (0x433680) does to them.
void reset_planet_unit_states(Game& game, int planet, int slot);

// UpdatePlanetUnitCounts (0x427450)(design, planet): one tank of the planet owner's
// design (the chassis' hit points) joins the planet's ground units
// (AddTankToPlanet 0x40c290, merged into a group of the same design and hit
// points) on a free spot (Colony_FindTankSpot).
void update_planet_unit_counts(Game& game, int design, int planet);

// GrWar_RearrangeTankGroups (0x436380), thiscall on the planet's battle: the
// owner's tank groups (no flags 0x4028000) are brought to 20: three merges at a
// time while there are 20 or more, then evened out per design and split (the
// largest group's last member) while fewer than 20 and a group has 2 or more.
void rearrange_tank_groups(Game& game, int planet, int owner);

// GrWar_ForgetGroupAsTarget (0x425a60)(group), thiscall on the planet's battle:
// units aiming at the group (+0x23c with flag 0x100, +0x27c) stop. The battle's
// shots (+0xd4 / +0xdc lists): not ported.
void grwar_forget_group_as_target(Game& game, int planet, int i);

// A blast's particles on a planet's colony view: n times three rand() for a velocity,
// vy and vx (rand() % 60 / 10 - 3) and vz (rand() % 30 / 10 - 4), each divided by
// scale, then DrawParticle (0x4287e0)(z, x, y, vz, vx, vy), thiscall on the planet's
// battle. While the battle's +0x334 (the self-destruct timer, -1 when none) is not 0
// it puts a kind 7 effect of 0x44 bytes in the first free slot of the +0xd8 list
// (growing it by one): position +0x14, velocity +8, kind 7, +0x3c 0, attacker (+0x40)
// 10000, and makes its 3D object (two rand()). It never sets +0x20..+0x34, the life
// (+0x2c) among them: the zeroed heap makes it 0, so it is counted down from 0 and
// never frees the particle. GrWar_UpdateEffects moves the particles on the colony
// screen and frees each once it has fallen long enough (grwar_update_effects). The
// position, which only the screen reads, is left 0 here.
void grwar_draw_particles(Game& game, int planet, int n, double scale);

// RemoveUnitGroup (0x40d870)(group), thiscall on the planet's battle. A building's
// turret (flag 0x4000000; not while GrWar_RemoveBuildingTurrets runs) is marked dead
// (flag 2, first member 0 hit points); when it was the building's last live turret
// the building goes (RemoveBuildingFromPlanet, then ForgetGroupAsTarget(-slot)) and
// the turret stays in the list. Any other group leaves the list: its live member
// count is noted (+0x125/+0x128); a group with flag 0x20000 explodes: units parked
// on its grid cell (+0x254/+0x258) are released, the C runtime's rand() picks a
// sound, and every other placed, live unit (not flag 0x40000000) within 100 takes
// ftol((float)(100 - distance) * 500) damage (GrWar_DamageTarget), which may remove
// it in turn. Colony-view effects, speech and sound are not ported.
void grwar_remove_unit_group(Game& game, int planet, int i);

// GrWar_RemoveBuildingTurrets (0x40cf70)(slot), thiscall on the planet's battle:
// every turret of the building slot leaves (RemoveUnitGroup, ForgetGroupAsTarget),
// with g_GrWar_RemovingBuildingTurrets set meanwhile.
void grwar_remove_building_turrets(Game& game, int planet, int slot);

// GrWar_DamageTarget (0x40fb40)(target, damage, attacker), thiscall on the planet's
// battle. True when the target is destroyed (the caller then removes it). When the
// attacker is the player's (single player) the damage is x (100 + the story's
// ground damage bonuses) / 100. A group (target >= 0) draws a C runtime rand() for a
// 1-in-15 speech. A building (target -slot) takes the damage on its record and its
// turrets (AdjustUnitHealth); it is destroyed when its damage reaches its hit
// points. A turret's damage goes to its building too: the building and its turrets
// go when it is full, else the turret group takes it (ApplyDamageToUnit).
bool grwar_damage_target(Game& game, int planet, int target, int damage, int attacker);

// GrWar_RemoveOneTank (0x40eb20)(design, owner), thiscall on the planet's battle:
// the owner's last group of the design (not flag 0x8000) loses a member; a group
// of one is removed. False when there is none.
bool grwar_remove_one_tank(Game& game, int planet, int design, int owner);

// GrWar_SwitchGroupsToDesign (0x439f30)(owner, from, to), thiscall on the planet's
// battle: every group of the owner's with design `from`, unless its flags have
// 0x4000000 or 0x20000, takes design `to` and its weapons from it
// (UpdatePlanetObjectProperties). CancelDesignProcess calls it for a planet's tanks.
void grwar_switch_groups_to_design(Game& game, int planet, int owner, int from, int to);

// GrWar_InitializeInvasionEffect (0x427130)(fleet, planet, simulated): the fleet
// becomes the planet's invader (battle +0x338) and its tanks land as ground units
// (AddTankToPlanet with the chassis' hit points, merged into groups): at grid cell
// (100, 100) for an automatic battle, else on a free spot. A computer player's land
// at once (GrWar_CheckGroupCollision, out of the landing state). Then they leave
// the fleet (Tanks_Remove) and the invader's tank groups are rearranged.
void grwar_initialize_invasion_effect(Game& game, int fleet, int planet, bool simulated);

// SimulateGroundBattle (0x42f400), thiscall on the planet's battle: the automatic
// ground battle. Every unit's target and move state is reset; then the fight runs
// until GrWar_GetWinner has a winner (not ported yet: only a battle already decided
// is), and EndColonyGroundBattle(planet, winner, simulated).
void simulate_ground_battle(Game& game, int planet);

// EndColonyGroundBattle (0x464060)(planet, winner, simulated): mines removed, pods
// recharged, the invader's battle flag cleared; the invaders' surviving tank groups
// return to a fleet with room (theirs, else one within 20) or are lost; units with
// flag 0x8000 go; a planet with no buildings left becomes unowned; every member is
// healed; the tank groups of planet - 1's owner are rearranged (a bug). After a
// played battle (not ported) it also hands the planet to the winner.
void end_colony_ground_battle(Game& game, int planet, int winner, bool simulated);

// ProcessColonyViewCommands (0x462dd0), the ground battle orders: 0x22 (planet, group,
// x, y) a move (UpdateTankPosition; not for groups with flag 0x80000000), 0x24 (planet,
// group, target) an attack (GrWar_SetTankTarget; a group target must be used), 0x25
// (planet, group) a stop. 0x22 and 0x24 drop the group's waypoints.
void grwar_command_add_waypoint(Game& game, int planet, int slot, int x, int y);
void grwar_command_move(Game& game, int planet, int slot, int x, int y);
void grwar_command_attack(Game& game, int planet, int slot, int target);
void grwar_command_stop(Game& game, int planet, int slot);

// Command 0x134 (planet, group, on): the group's mine laying (+0x250, a byte), set
// with no check; GrWar_UpdateUnitGroup lays one mine when the group enters another
// cell and clears it.
void grwar_command_lay_mines(Game& game, int planet, int slot, int on);

// Command 0x130 (planet, x, y, kind): an air (kind 0) or laser (1) strike at the cell
// (FireSpecialWeapon); the empire's charge starts again from 0.
void grwar_command_strike(Game& game, int empire, int planet, int x, int y, int kind);

// Command 0x12d (planet, group, kind): DetonateObject (0x429940). The group blows up as a
// Detonator (0) or Devastator (1): every group within 6 cells, its own side's too, takes
// up to 80,000 (160,000) and every building near up to 10,000 (20,000), less with
// distance. Nothing checks that the group is still there.
void grwar_command_detonate(Game& game, int planet, int slot, int kind);

// Command 0x12f (planet): the empire's retreat. Frees the planet's colony grid and
// view lists, then toggles the retreat flag (g_PlanetEmpireRetreatStatus, battle
// +0x89e + empire) of g_CurrentPlanetID's battle, not the command's planet (a bug).
void grwar_command_retreat(Game& game, int empire, int planet);

// GrWar_Tick (0x426e60), once per simulated tick unless a space battle is shown:
// counts g_GrWar_TickCounter; each planet's self-destruct timer (battle +0x334,
// -1 off) runs down g_BattleSpeedMultiplier times and at 0 destroys the colony
// (DestroyColonyBuildings: not ported); every 300th tick each planet's object
// lists are trimmed (GrWar_TrimObjectLists). The colony view's ground battle (AI,
// projectiles) is not ported.
// The colony screen's landing clicks (single player, no command): GrWar_SetCameraTarget
// (0x42d7c0, left click: one waiting unit) and UpdatePlanetViewPosition (0x42d950,
// right click: every waiting unit, or every unit with all).
void grwar_land_unit(Game& game, int planet, int x, int y, int empire);
void grwar_land_troops(Game& game, int planet, int x, int y, int empire, bool all);

void grwar_tick(Game& game);

// A wreck or dirt marker of the colony view (0x24 bytes, vtable 0x67e3c0; its
// position, size and texture are the screen's) at the head of
// g_Colony_EffectObjectList: ApplyDamageToUnit for a destroyed group,
// BuildingBlast_Construct for a removed building.
void colony_add_wreck_marker(Game& game, int planet);
// AdjustUnitHealth (0x521010)(planet, slot, damage, skip, attacker): the building's
// damage (+4) changes by `damage`, not below 0; without skip its turrets share it.
void grwar_adjust_unit_health(Game& game, int planet, int slot, int damage, bool skip, int attacker);
// DestroyColonyBuildings (0x409120)(planet): the self-destruct's end (see grwar.cpp)
void destroy_colony_buildings(Game& game, int planet);

// GrWar_StartBattle (0x42d4c0)(planet): a played ground battle starts. Mines and pods
// are reset, the laser strike charges set; a battle already decided ends at once
// (EndColonyGroundBattle), otherwise, when the player (or a network battle) takes
// part, the colony screen of the planet is requested and the game is slowed to speed
// 1 and paused.
void grwar_start_battle(Game& game, int planet);
// The colony screen of `planet` is showing (Game::screen_view or g_CurrentViewMode 3,
// g_CurrentPlanetID): the screen's own state, for the markers only.
bool colony_screen_of(Game& game, int planet);

// Colony_TickBattleEffects (0x4647c0): path maps unused for 600 ticks are freed,
// effects and projectiles advance (not ported while there are none), and the
// never-read float counter g_ColonyBattleTicks_NeverRead grows by 1.
// The landing pods' draws of the screen frames (stream 0, phase-1 draws in the
// tick vectors): each pod back in orbit rolls its next drop height (GetRandom(0, 0,
// 499) at 0x4329cb); the frames before a step hand them over in order.
struct PodDraws {
    // live (the front end): the draws are made here, from game.rng, as the original
    // makes them (with the rising pod's six stream-0 draws for its exhaust)
    bool live = false;
    std::deque<int> resets;
    // a retreating group's pickup (+0x278 0x40) rolls GetRandom(2, 0, 19) at 0x431af4:
    // under 6 the pod explodes with it
    std::deque<int> pickups;
};

// One screen frame's part of ColonyView_Tick (0x45f2a0) that the simulation reads:
// g_GameTime_Frames (0x830440) += 1, and in frames that are multiples of 5
// GrWar_UpdateEffects (0x420310) moves every planet's landing pods
// (GrWar_UpdateGroupArrival 0x431960, for each used group that is not dead and not
// waiting in orbit, +0x278 bit 1 clear): a pod falls (+0x26c += max(2, sqrt(-z)),
// x and y a third of that), lands, and rises back to orbit, where it ends (+0x278
// bit 1). What a landing does depends on +0x278: 0x10 (a troop drop) frees the group
// (0x8000000 cleared); 0x20 hands the group back to its owner (+0x194 = +0x198) in
// orbit again; 0x40 does the same and removes it (0x40000000); none of them
// forgets the group as a target and marks it (+0x278 bit 3), and the group dies
// (0x2) when its pod is back in orbit. The smoke, pulse and effects (view 3 only)
// are the screen's and are not kept.
void grwar_screen_frame(Game& game, PodDraws& draws);
// GrWar_UpdateEffects (0x420310) for every planet: the pods' part above, in frames
// (g_GameTime_Frames) that are multiples of 5
void grwar_update_effects(Game& game, PodDraws& draws);

void colony_tick_battle_effects(Game& game);

// Planets_RepairBuildings (0x462d00), every simulated tick: on each owned planet
// without a ground war, every damaged building is repaired by the planet's repair
// rate (g_Planet_RepairRate, at most its damage) times the simulation speed, through
// AdjustUnitHealth (its turrets heal with it); a planet that repaired something, or
// that has a ground war, gets RecalculateEmpireEconomy(0, planet).
void planets_repair_buildings(Game& game);

} // namespace ig2
