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

// g_DefaultFleetName (0x982d30): a CString that starts as "-Fleet" (0x6db988, the
// static constructor at 0x4b2e70) and that LoadGameTextFiles (0x494c30) sets to text
// 17/5/46 at start-up ("Flotta" in the Hungarian texts). New computer fleets get it;
// a fleet whose name differs from it counts as named (+0x53 bit 3).
const std::string& default_fleet_name(const Game& game);

// Fleet_SetOrder (0x51ddd0)(fleet, order, target kind, target, target 2): orders 13
// and 14 add a waypoint to a fleet moving to a point (Fleet_AddWaypoint; 14 also
// sets the patrol flag, +0x52 bit 1); otherwise they become order 1. A colonizer or terraformer fleet (+0x52 bits 3, 4) gives its unit
// back to the empire's count (g_EmpireTotalColonizers 0x99c434, ..Terraformers
// 0x990ab4); +0x52 bit 5 is cleared for human empires and when the fleet holds only
// such units. Sets +0x40 order, +0x42 kind, +0x44/+0x48 the target (raw 32-bit
// values: a float, or a planet/fleet number as a float) and drops the waypoints.
void fleet_set_order(Game& game, int fleet, int order, int kind, uint32_t target, uint32_t target2);
inline void fleet_stop(Game& game, int fleet) { fleet_set_order(game, fleet, 0, 0, 0, 0); }

// Fleet_NextWaypoint (0x51df70): a fleet moving to a point that has waypoints goes
// on to the first (Fleet_PopWaypoint), else the order 0.
void fleet_next_waypoint(Game& game, int fleet);

// Fleet_Delete (0x51d7f0): fleets attacking it stop, its ships are removed
// (Fleet_RemoveUnit), the record is freed (owner 0xff) and the owner's fleet count
// lowered; its tank stacks are deleted (Tanks_Delete).
void fleet_delete(Game& game, int fleet);
// Transfer_Close (0x5ade20): the transfer window closing (the screen's); deletes the
// player's empty side in a single-player game.
void transfer_close(Game& game);
// The transfer window is up (view 2, g_Transfer_Open) with the fleet on one of its
// sides (g_Transfer_SideA/B): Fleet_RemoveUnit and Starmap_UpdateSimulation then
// leave an emptied fleet of the player's to Transfer_Close.
bool transfer_shows(Game& game, int fleet);
// Starmap_RestorePanelCamera (0x5b3f20): the camera glides back from a panel
void starmap_restore_panel_camera(Game& game);
// the transfer screen closed for good because its fleet or planet is gone
void transfer_screen_gone(Game& game);

// (Fleet_RemoveUnit: ai_daily.h)

// FindNearestPlanetToFleet (0x51d450)(fleet, max distance, same owner, no ground
// war): the planet nearest (|dx| + |dy| stored as a float, strictly below the best
// so far) to a fleet with an owner (0xff counts); 0 when none, or (no ground war)
// when the nearest one has a ground war.
int find_nearest_planet_to_fleet(Game& game, int fleet, float max_dist, bool same_owner, bool no_ground_war);

// FindNearestFleetToPlanet (0x51d540)(planet, max distance, same owner, idle,
// has room, not in battle, preferred): `preferred` if it qualifies and is near
// enough; else the nearest qualifying fleet (once one is found only idle fleets can
// replace it). Qualifying: an owner (not 0, not 0xff), the planet's owner (same
// owner), no order or moving to this planet (idle), +0x5c < +0x78 (has room), not
// a colonizer/terraformer, not in a space battle (+0x52 bit 0).
int find_nearest_fleet_to_planet(Game& game, int planet, float max_dist, bool same_owner, bool idle, bool has_room,
                                 bool not_in_battle, int preferred);

// Tanks_Remove (0x51e7e0)(owner, design, n): the first stack of the owner's design
// (fleet, or planet as -planet) loses n tanks (at most what it has); an emptied
// stack is freed.
void tanks_remove(Game& game, int owner, int design, int n);

// Tanks_Delete (0x51e9b0, also inlined): Tanks_Remove and, for a planet,
// GrWar_DeleteUnitEntry (0x427510) for each tank (its ground units lose them too).
void tanks_delete(Game& game, int owner, int design, int n);

// TransferUnitsBetweenFleets (0x51ea20)(from, to, design, n): tanks between fleets
// and planets (planet p as -p); a planet left loses the ground units and its tank
// groups are rearranged; the transfer screen recounts.
void transfer_units_between_fleets(Game& game, int from, int to, int design, int n);

// TransferUnitDesignToFleet (0x51e5b0)(ship entry, fleet): the entry moves to the
// fleet with its totals; the transfer screen and fleet panel are told.
void transfer_unit_design_to_fleet(Game& game, int entry, int to);

// Fleet_Merge (0x51da40)(a, b): b joins a: a keeps the larger +0x7c, takes b's name
// when its own is the default one and b's story id when it has none; fleets
// attacking b attack a; b's ships and tanks move to a and b is freed.
void fleet_merge(Game& game, int a, int b);

} // namespace ig2
