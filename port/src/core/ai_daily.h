// The computer empires' day: AI_DailyUpdate (0x4df460) and what it calls.
//
// Per computer main empire (active, controller not 1, g_Empire_IsMainEmpire): the
// main planet, each owned planet's build priorities, then AI_ProcessProduction,
// AI_ProcessResearchAndSpying (major empires, espionage on), AI_ProcessColonization,
// AI_UpdateEmpireStrategy and AI_PickResearch, then the budget percentages by the
// war state. Empire_UpdateBudgetShares ends it. See port/README.md (the AI's day).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

void ai_daily_update(Game& game);

// AI_UpdateEmpireStrategy (0x4ddd60)(empire): the strategy timers, the main fleet's
// tank exchange with the nearest own planet, wars with empires gone end, perhaps a
// war declaration, the attack target (an enemy fleet near enough, mode 2, or the
// best enemy planet, mode 1), every own fleet's evade or regroup
// (AI_EvadeOrRegroupFleet), and the main fleet's order: attack, go home, explore
// the sector grid or fetch tanks; when threatened it leaves its tanks behind.
void ai_update_empire_strategy(Game& game, int empire);

// AI_PickWarTarget (0x4dda10)(empire): the empire it would attack, 0 for none
// (see Strategy::pick_war_target).
int ai_pick_war_target(Game& game, int empire);

// AI_EvadeOrRegroupFleet (0x4dce10)(fleet, kind, target): nonzero when the fleet
// was sent away from a threat or to regroup.
int ai_evade_or_regroup_fleet(Game& game, int fleet, int kind, int target);

// CheckForNearbyEnemyFleets (0x4dc530)(fleet, x, y, radius, -, &dist, &found):
// 3 (close) or 2 when a stronger enemy is near, else 0.
int ai_check_for_nearby_enemy_fleets(Game& game, int fleet, float x, float y, float radius, float& dist, int& found);

// AI_PickResearch (0x4da870): a computer empire without an active research item
// takes the researchable item (status 3, its labs met) with the lowest non-zero
// priority for its race (item +0xb7 + race; 0 only when nothing else).
void ai_pick_research(Game& game, int empire);

// GetSpyMissionChance (0x59e860)(empire, slot, mission, target): the mission's
// success percent for the spy (the spy screen's order shows it; the AI's spying
// uses it too).
int get_spy_mission_chance(Game& game, int empire, int slot, int mission, int target);

// Planet_GetProductionPercent (0x4710c0): the planet's base production percent
// (+4 of the owner record) times the owner's race factor (0x6bd0d8, the player's
// race when unowned) plus an info tag bonus (single player: tag 0xc3a or 0x1f41
// 20, 0x1f42 10, 0x91b 15, the last one found counting), truncated.
int planet_get_production_percent(Game& game, int planet);

// CanColonizePlanet (0x51f160)(empire, planet): a colonizer or terraformer fleet of
// the empire is already on its way there.
bool can_colonize_planet(Game& game, int empire, int planet);

// Planet_HasInfoTag (0x524b40): one of the planet's info tag slots 1..5 is `tag`.
bool planet_has_info_tag(Game& game, int planet, int tag);

// Unit_GetSellValue (0x476450)(empire, design): the price (+0x24) / 2 (10 for
// +0x36 designs, 0.5 for the player's destroyer with g_Story_DestroyerDoublePrice);
// 0 for story designs 1701..2999 other than 0x8fc, 0x8fd, 0x906 and 0x924..0x937.
int unit_get_sell_value(Game& game, int empire, int design);

// Fleet_RemoveUnit (0x51e3a0): the ship entry is freed and the fleet's totals
// lowered; tanks above the fleet's tank room are put off; an emptied computer
// fleet is deleted.
void fleet_remove_unit(Game& game, int unit);

// FindBuildingByOwnerTypeAndPlanet (0x5d64aa)(stream, owner, planet, kind): a
// random built building of the owner (on `planet` when not 0; of type data kind
// `kind` when not 0), each kept with chance 1/n (GetRandom(stream, 0, n) == 0).
// Returns the planet (0 when none) and the building slot.
int find_building_by_owner_type_and_planet(Game& game, int stream, int owner, int planet, int kind, int& slot);

// FindNearestColonizerFleet (0x51f4a0)(x, y, empire): the empire's fleet with
// colonizers not already colonizing, nearest by 2|dx| + |dy|; 0 when none.
int find_empire_best_fleet_for_mission(Game& game, int x, int y, int empire);

// DispatchColonizationFleet (0x51ef10)(fleet, planet): the fleet's first colonizer
// sets off to colonize the planet (in a new fleet when the fleet has other ships).
// Returns the colonizing fleet, 0 without a colonizer.
int dispatch_colonization_fleet(Game& game, int fleet, int planet);

// FindNearestTerraformerFleet (0x51f560)(x, y, empire): as find_empire_best_fleet_for_mission,
// for terraformers (despite the name).
int dispatch_transport_fleet(Game& game, int x, int y, int empire);

// DispatchTerraformerFleet (0x51f080)(fleet, planet): the fleet's first terraformer sets
// off in a new fleet "Terraformer" to terraform the planet (despite the name).
void dispatch_invasion_fleet(Game& game, int fleet, int planet);

} // namespace ig2
