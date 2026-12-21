// What the story scripts share (core/story_scripts*.cpp): the triggers, the story
// engine's smaller helpers and the few forms the translated scripts are written in.
#pragma once

#include "core/game_fwd.h"
#include "core/story.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2 {

struct GroundUnit;

// the trigger flags (g_StoryTrig_*)
constexpr uint32_t kTrigSpaceBattleEnded = 0xba24ab;
constexpr uint32_t kTrigTimer = 0xba24ad;
constexpr uint32_t kTrigMissionEnded = 0xba24b4;
constexpr uint32_t kTrigSpaceBattleStarted = 0xba24a9;
constexpr uint32_t kTrigMessageAnswered = 0xba24ae;
constexpr uint32_t kTrigMessageExpired = 0xba24af;
constexpr uint32_t kTrigDaily = 0xba24b8;

bool trig(const Memory& m, uint32_t addr);
// special event 0x19 (a design's ship lost): the story id (+0x80) of design data 2 of
// the owner of fleet data 1
int32_t special_design_story(Game& game);
// g_StoryTrig_TimerExpired for timer id
bool timer_expired(const Memory& m, int32_t id);
int32_t race(const Memory& m);
int32_t player(const Memory& m);
// Story_SpaceBattleEnded_Empire (0x6420e0): which side (1..3) of the battle that just
// ended was the empire's; 0 for none or no battle
int space_battle_ended_empire(const Memory& m, int32_t empire);
// the side (1..) of the space battle that just ended with a fleet of story id `id`
// (StoryScript_23's inline form of GetMissionCounter 0x5d32b3: with fewer than 3
// sides the first two are looked at)
int battle_side_of_story(const Memory& m, int32_t id);
// StoryScript_23's flight: the fleet steps away from (ox, oy) by its distance from it,
// plus 30 at the angle of that step turned by rand(5, -50, 50) degrees (line `line`)
void flee_from(Game& game, int fleet, float ox, float oy, int line);
// Planet_DistanceToEmpire (0x5d985a): the nearest of empire's planets the player knows
// to planet p (empire -1: the player), 1000000 when none; planets 1 .. g_MaxPlanets - 1
int planet_distance_to_empire(Memory& m, int p, int empire);
// SetSpecialEmpireStatus (0x5deb28): story planet 0x1fe0 goes to empire 10 and shows
void story_set_special_empire_status(Game& game);
// Story_RemovePlanetID (0x5d8bd7): the id's entry in the planet id map cleared (the
// count stays).
void story_remove_planet_id(Game& game, int id);
// Story_PickByDifficulty (0x642760): one of four by g_Difficulty (1, 2, 3, other).
int story_pick_by_difficulty(const Memory& m, int a, int b, int c, int d);
// Planet_AdjustMoralePenalty (0x5d9817)(planet, n): the penalty less n * 10, its step 6.
void planet_adjust_morale_penalty(Game& game, int p, int n);
// Planet_InfectWithVirus (0x5244f0): info tag 100 (unless one of slots 1..5 has it),
// g_StoryManager_HasVirus set
void planet_infect_with_virus(Game& game, int p);
// ActivateMission (0x5d8676)(fleet id (<1: -fleet), planet id): Fleet_SetOrder 1, mode 1
// to the planet (SetMissionState's order 1 form)
bool story_fleet_go_to_planet(Game& game, int fleet_id, int planet_id);
// Story_FleetArrivedAtPlanet (0x642420)(story fleet id (0: any), planet id (0: any)):
// a fleet's move order 1 ended this step
bool story_fleet_arrived_at_planet(Game& game, int fleet_id, int planet_id);
// Story_SpaceBattleStarted_StoryFleet (0x642250)(id): a space battle started this step
// with a fleet of story id `id` as one of its two fleets (0: any battle)
bool story_battle_started_with(Game& game, int id);
// Story_SetFleetNotTargetable (0x5d8446)(id, flag) and Story_SetFleetStoryMark (0x5d823f)
// (id): fleet +0x53 bit 1 = flag, bit 0 set
void story_fleet_flags(Game& game, int id, bool not_targetable, bool mark);
// Story_TagPlanet (0x5d8f66)(id (<1: -planet), tag, story (-1: the current)): the tag
// on the planet and an end action 6 (planet << 16 | tag) for the story.
void story_tag_planet(Game& game, int id, int tag, int story);
// Story_SetPlanetRadarAlert (0x5d9021)(id, on): g_Planet_StoryRadarAlert
void story_set_planet_radar_alert(Game& game, int id, bool on);
float planet_x(const Memory& m, int p);
float planet_y(const Memory& m, int p);
// g_Empire_RadarRangeByLevel of the planet's owner and radar level
float planet_radar_range(const Memory& m, int p);
// FindNearestPlayerObject (0x5d672a)(x, y, what): whether the point is inside the radar
// of one of the player's known planets (what & 1) or fleets (what & 2)
bool find_nearest_player_object(Game& game, int x, int y, int what);
// FindPositionForNewPlanet (0x5d68ef)(planet, distance (0: 40)): up to 1000 tries of a
// point at rand(5, radar + 0.7d, radar + 1.5d) from a random planet of the player (its
// radar range), at a random angle (stream 5, 1..360); taken when no planet is within 20
// and no radar of the player's sees it. The planet moves there.
bool story_find_position_for_new_planet(Game& game, int planet, int dist);
// Story_GroundBattleEnded_At (0x642360)(fleet story id (0: any), planet id (0: any))
bool story_ground_battle_ended_at(Game& game, int fleet_id, int planet_id);
// Story_SpaceBattleEnded_StoryFleet (0x641fb0)(id): with id 0, 1 for any battle that
// just ended; else the side of the story fleet id
int story_space_battle_ended(const Memory& m, int32_t id);
// Story_SpaceBattleStarted_Fleet (0x6422b0)(fleet): a space battle started this step
// with the fleet as one of its two (0: any battle)
bool story_battle_started_fleet(const Memory& m, int f);
// A story battle pulls in the player's fleets within 10 (Distance2D_Rounded 0x641ec0
// from the story fleet's ftol'd place) by AddFleetToSpaceWar (0x5dc45c, up to 4 in
// g_SpaceBattle_FleetTable) and sets the battle's story flags (no retreat for some).
// The loop runs to g_FleetUnitCount over g_Fleets (the original's bug, reading past the
// array into other heap blocks): the port takes those as not the player's.
void story_pull_player_fleets(Game& game, int f, bool no_retreat);
// Empire_GetKnownPlanetCentre (0x5d74e9)(&x, &y, empire): the mean place of the
// empire's planets the player knows (float sums; 0, 0 for none)
void empire_known_planet_centre(Game& game, int empire, float& x, float& y);
// Story_RevealNearestHiddenPlanet (0x5d5b3a): of the story planets 11001..11015 the
// player does not know, the nearest (ftol'd differences, the first of equals) to the
// middle of the player's known planets is unhidden
int story_reveal_nearest_hidden_planet(Game& game);
// Empire_PickRandomAtPeace (0x5dabca)(skip1, skip2): of the active empires 1..8 other
// than the player and the two skipped that the player is at peace with or better
// (Diplomacy_IsBelowPeace 0x5d97cf: relation type <= 2), one by a weighted reservoir
// draw (weight 10 if the player has discovered it, else 1; stream 5, 1..sum, taken
// when <= the weight); 0 for none
int empire_pick_random_at_peace(Game& game, int skip1, int skip2);
// g_StoryTrig_MessageAnswered for message id with the answer
bool message_answered(const Memory& m, int32_t id, int32_t answer);
// g_StoryTrig_MessageExpired for message id (0: any)
bool message_expired(const Memory& m, int32_t id);
// AddEmpireMoney_Logged(player, -1, amount, file, line) (the scripts' "-1 > 0 ?
// -1 : player" is always the player)
void player_money(Game& game, double amount);
// StoryFlag_Set / StoryFlag_Clear (0x5d924f / 0x5d928d): story flag `id` (added when
// missing, up to 150 flags) set to 1 / 0; g_Story_LookupFailed when there is no room
void story_flag_put(Memory& m, int32_t id, uint8_t value);
// FindPlanetByDiplomaticStatus (0x5d9cd6)(distance, unexplored): a free planet the
// player knows (with `unexplored` one not explored yet), outside the radar of the
// player's planets and fleets, whose distance d to the player's nearest known planet
// is the smallest under 150, or else near `distance`: once the best so far is within
// distance + 100, a planet under distance + 100 replaces it by a draw (stream 5,
// 1..the sum of |distance - d| of those so far) of at most its own |distance - d|.
// None: check failed (story.cpp 0xec2).
int find_planet_by_diplomatic_status(Game& game, int distance, bool unexplored);
// Story_SetFleetReportWhenSeen (0x5d83d4) / Story_SetFleetBlink (0x5d8362)(id (<0:
// -fleet), on): fleet +0x52 bit 6 / bit 7; Story_ClearFleetStoryMark (0x5d8296)(id):
// +0x53 bit 0 cleared
void story_fleet_bit(Game& game, int id, uint32_t off, uint8_t bit, bool on);
// Empire_PickRandomBelowPeace (0x5dab0b)(skip): of the active empires 1..8 other than
// the player and `skip` that the player is below peace with (relation type < 3), one
// by a reservoir draw (stream 5, 1..n, taken under 2); 0 for none
int empire_pick_random_below_peace(Game& game, int skip);
// Story_FindNearestFleet (0x5d6b72)(x, y, owner (0: any but 0xff)): the first of the
// nearest fleets 1..g_FleetCount by ftol'd differences (x - fleet x, in the x87's
// precision) squared
int story_find_nearest_fleet(Game& game, int x, int y, int owner);
// Trader_NextStoryId (0x5d3c0a): one more than the largest story id 0x2774..10999 of
// empire 9's fleets 0..g_FleetCount - 1
int trader_next_story_id(Game& game);
// Research_PrerequisitesDone (0x642640)(item, empire (-1: the player)): the item is
// known to the empire but not yet researched (status 1..3) and its prerequisites
// (+0x2d, +0x2e, +0x2f; 0 for none) are researched (status 5)
bool research_prerequisites_done(Game& game, int item, int e);
// Story_SetMessageSender (0x4d28a0): the newest message's empire: 1..8, 13 or 14, else 1
void story_message_sender(Memory& m, int empire);
// Story_AddSpecialDiplomacy (0x5d75da)(id, empire, -1): the option `id` of special.eng
// in the empire's diplomacy menu, and an end action 3 for story id / 10
void story_add_special_diplomacy(Game& game, int id, int empire);
// Empire_FindStrongestOther (0x5da9d7) / Empire_FindStrongestKnown (0x5daa56)(skip1,
// skip2): the active empire 1..8 with the most g_EmpireMilitaryStrength, not the
// player's or a skipped one (known: discovered by the player); 0 for none
int empire_find_strongest(Game& game, int skip1, int skip2, bool known);
// StoryTriggerEarthquake (0x5dc3f1)(planet): the colony screen of the planet is asked
// for, and shakes when it opens
void story_trigger_earthquake(Game& game, int planet);
// the message ids of stories 153..156 for the third race are 3000 higher
int race_message(const Memory& m, int id);
// Empire_NearestKnownPlanetDistance (0x5d99d8): as planet_distance_to_empire from a
// fleet, the places truncated to ints first
int fleet_distance_to_empire(Game& game, int fleet, int empire);

// g_StoryTrig_MessageViewed for message id
bool message_viewed(const Memory& m, int32_t id);
// StoryFlag_IsClear (0x5d9349)(id): 0, or no such flag
bool story_flag_is_clear(Game& game, int32_t id);
// StoryTimer_IsRunning (0x5d91d3), StoryVar_AtLeast (0x5d9563), StoryVar_Equals (0x5d951c): false
// when there is no such timer or var
bool story_timer_is_running(Game& game, int32_t id);
bool story_var_at_least(Game& game, int32_t id, int32_t value);
bool story_var_equals(Game& game, int32_t id, int32_t value);
// ResetStoryValue (0x5d93de)(id): the var plus one
void story_increment_var(Game& game, int32_t id);
// Story_DisableAnswer (0x4d29e0)(answer): the message being shown does not offer it
void story_disable_answer(Memory& m, int answer);
// Story_SpaceBattleEnded_Fleet (0x642060)(fleet), Story_SpaceBattleStarted_Empire (0x642300)(empire),
// Story_SpaceBattleWon_StoryFleet (0x642160)(id), Story_SpaceBattleLostBy (0x6427c0)(id):
// the battle that just ended (started), by a fleet, an empire or a story fleet (0: any,
// the first side)
int space_battle_ended_fleet(const Memory& m, int32_t fleet);
bool story_battle_started_empire(Game& game, int empire);
bool story_space_battle_won(Game& game, int32_t id);
bool story_space_battle_lost(Game& game, int32_t id);
// Story_GroundBattleStarted_At (0x6428b0)(fleet story id (0: any), planet id (0: any))
bool story_ground_battle_started_at(Game& game, int fleet_id, int planet_id);
// Story_FleetArrivedAtFleet (0x6423c0)(fleet story id, target story id; 0: any)
bool story_fleet_arrived_at_fleet(Game& game, int fleet_id, int target_id);
// AddFleetToSpaceWar (0x5dc45c)(fleet): the battle's third or fourth fleet
void add_fleet_to_space_war(Game& game, int fleet);

// Diplomacy_IsBelowPeace (0x5d97cf), Diplomacy_SetPeace (0x5d9747), Diplomacy_SetAlliance (0x5d96c1),
// Diplomacy_SetWar (0x5d978a), Diplomacy_SetPlayerStateExceptKrahen (0x5d962d)(change)
bool diplomacy_is_below_peace(const Memory& m, int a, int b);
void diplomacy_set_peace(Game& game, int a, int b);
void diplomacy_set_alliance(Game& game, int a, int b);
void diplomacy_set_war(Game& game, int a, int b);
void diplomacy_set_player_state_except_krahen(Game& game, int change);
// DiscoverEmpire (0x5de861)(empire): met, unless it was
void discover_empire(Game& game, int empire);
// Empire_FindStrongestKnownExceptTop (0x5daaed)(skip): the strongest known, but not
// the strongest of all
int empire_find_strongest_known_except_top(Game& game, int skip);
// Empire_GetActiveResearch (0x5da2d9)(empire (-1: the player))
int empire_get_active_research(const Memory& m, int empire);
// SetScriptTimer (0x5d97f4)(n): the player's empire-wide morale less n * 10, its step 6
void empire_morale_penalty(Memory& m, int n);
// FindRandomActiveEmpire (0x5da73f)(a, b, c): story_pick_empire without the search for
// a met one; none: the check fails
int find_random_active_empire(Game& game, int a, int b, int c);
// CountUnitsInFleets (0x5da95d)(a, b, c): story_pick_empire, which must be met, or the
// check fails
int story_pick_known_empire(Game& game, int a, int b, int c);
// IncrementEmpireStatistic (0x5d9677)(empire, story (-1: the current)): the empire's
// AI leaves the player alone while the story runs (end action 13)
void increment_empire_statistic(Game& game, int empire, int story);
// Story_FindNearestNonCampaignEmpire (0x5d6f1a): the owner of the planet of empires 2, 4, 6, 7, 8
// nearest to one of the player's planets, among the met ones if there are any
// (g_NearestEmpirePlanetID); none: the check fails. ..AtPeace (0x5dacc5): at peace with
// the player or better; 0 for none
int story_find_nearest_non_campaign_empire(Game& game);
int story_find_nearest_non_campaign_empire_at_peace(Game& game);
// HandleEmpireDefeat of the player (UpdateAllScripts 0x5d4873)
void update_all_scripts(Game& game);

// EnableSpyMission (0x5dbcbf)(story id): the story's spy mission offered (end action 5
// takes it off); RemoveSpyMission (0x5dbd45), IsSpyMissionEnabled (0x5dbc45),
// SpyMission_FromStoryId (0x5dbdb6): its mission number (0 for none)
bool enable_spy_mission(Game& game, int id);
bool remove_spy_mission(Game& game, int id);
bool is_spy_mission_enabled(Game& game, int id);
int spy_mission_from_story_id(Game& game, int id);
// CalculateSpyChance (0x5dbdf7)(kind, divisor, lo, hi, roll) and Story_SpyChance
// (0x5dbf9b)(kind, base, percent, lo, hi, roll) of the spy g_StorySpy_Empire/_Slot: a
// chance from its skills (kinds 1, 2: +0x31; 3: +0x31 and +0x33; 4: +0x32 and +0x33),
// or, with roll, whether a stream 5 draw is under it
int calculate_spy_chance(Game& game, int kind, int divisor, int lo, int hi, int roll);
int story_spy_chance(Game& game, int kind, int base, int percent, int lo, int hi, int roll);
// StartCounterEspionage (0x5dc158)(base): whether one of the player's spies on mission
// 13 catches the spy (g_Spy_CounterIntelCatcherIndex)
bool start_counter_espionage(Game& game, int base);

// Planet_ColonizeIfNotOwned (0x5db062)(planet, owner, race (0: the owner's))
void planet_colonize_if_not_owned(Game& game, int planet, int owner, int race);
// Planet_DistanceInt (0x6425b0)
int planet_distance_int(Game& game, int a, int b);
// Planet_GetOwnerLock (0x5d8cb2)(id (<1: -planet))
int planet_get_owner_lock(Game& game, int id);
// Story_RemovePlanet (0x5db6d8)(planet): nobody's and hidden from everyone
void story_remove_planet(Game& game, int planet);
// Story_RevealPlanetNearPlayer (0x5d5cb3): up to 101 random planet draws until one the
// player knows but has not explored, and then story_reveal_nearest_hidden_planet all
// the same
int story_reveal_planet_near_player(Game& game);
// Story_PickFreePlanetAtDistance (0x5d9e98)(lo, hi (0: 2 * lo)): of 100 random free planets
// one between lo and hi from the player's nearest, else the nearest past hi
int story_pick_free_planet_at_distance(Game& game, int lo, int hi);
// Story_PickBrumiPlanets (0x5deb88): story planets 0x20c7..0x20c9: of 30 random free
// planets, with the two free ones nearest to each, the trio nearest to the player
void story_pick_brumi_planets(Game& game);
// Story_FindPlayerPlanetMostFortified (0x5de731)(unused)
int story_find_most_fortified_planet(Game& game, int unused);
// Story_FindTopProductionPlanets (0x5de299), Story_FindPlayerPlanetsNearestEmpire
// (0x5de42a)(empire): three of the player's planets; Story_FindKrahenPlanetsNearestPlayer
// (0x5de5a9): four of empire 5's. The address of the list, 0 when there are too few.
uint32_t story_find_top_production_planets(Game& game);
uint32_t story_find_player_planets_nearest_empire(Game& game, int empire);
uint32_t story_find_krahen_planets_nearest_player(Game& game);
// Story_SetPlanetFriendly (0x5d9068)(id, on)
void story_set_planet_friendly(Game& game, int id, bool on);
// Story_SetPlanetGrassMap63 (0x5dc98b)(planet): the surface becomes grass, map 63; the
// buildings that fit it at their places stay
void story_set_planet_grass_map(Game& game, int planet);
// StoryScript_story_03 (0x5df03f)(which): the pirates' two planets of story 801 (1: 0x206d)
void story_script_03(Game& game, int which);
// ResetEmpireStoryStates (0x5de8c4), FailEmpireMissions (0x5de9d6): story planets
// 0x1f68..0x1f6a to empire 10; 0x1f9b..0x1f9d to empire 13
void reset_empire_story_states(Game& game);
void fail_empire_missions(Game& game);
// FindBuildingOnEmpirePlanets (0x5d5fc1)(empire, planet&, slot&, defences only): a random
// finished building
int find_building_on_empire_planets(Game& game, int empire, int& planet, int& slot, int defences);

// Story_TagFleetsAtPlanet (0x5de172)(planet id, story): the owner's idle fleets there
// with no story get this one. Story_GatherFleetsInto (0x5de014)(story): each idle fleet
// of the story merges with the first other one of its owner beside it.
void story_tag_fleets_at_planet(Game& game, int planet_id, int story);
void story_gather_fleets_into(Game& game, int story);
// Wormhole_Create (0x51cf40)(x1, y1, x2, y2): at most 5; its two fleets (+0x53 bits 1, 2).
// The number of holes, 0 when there is no room.
int wormhole_create(Game& game, int x1, int y1, int x2, int y2);
// Starmap_SyncWormholeSprites (0x5a2890): two points of the starmap's set 7 per
// wormhole, at its ends (x 0, y and z from X1/Y1 and X2/Y2), size 0, coloured from the
// record's bytes +0xc..+0xe as RGB with alpha 0; the count is twice g_WormholeCount.
void starmap_sync_wormhole_sprites(Game& game);

// Starmap_RefreshProductionPreview (0x5c9bc0): with the build panel open, the models of
// the ship and tank in production are made again (their progress 1 - work left / the
// design's work)
void starmap_refresh_production_preview(Game& game);

// Market_SetStoryDiscount (0x5da5e9)(on): the market's prices * 0.8 while a story asks
// for it, then * 1.25
void market_set_story_discount(Game& game, int on);
// AddMarketItem (0x64d4b0): empire 1's design 3, dated today, onto the market under
// item 5's name, at half its price
void add_market_item(Game& game);

// GameAssert (0x523120): a message box and the end of the game
void game_assert(int line);
void story_play_video(Game& game, const std::string& file); // PlayVideo (0x5dc2a1)

// ---- the forms of the translated scripts ----

// A value at an address of the original made of a base and an index in bytes.
template <class T> T& at(Memory& m, int64_t base, int64_t index = 0) { return m.at<T>(static_cast<uint32_t>(base + index)); }
// A field of a fleet, unit or building record.
template <class T> T get(const uint8_t* p)
{
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
template <class T, class V> void put(uint8_t* p, V value)
{
    const T v = static_cast<T>(value);
    std::memcpy(p, &v, sizeof v);
}
uint8_t* building(Game& game, int planet, int slot);
// the owner of a side: a fleet (> 0) or minus a planet
int side_owner(Game& game, int side);
inline int32_t ftol(double v) { return static_cast<int32_t>(static_cast<int64_t>(v)); }

// The original's texts: at an address, a fleet's name, a unit design's name.
std::string text_at(Memory& m, uint32_t addr);
void put_text(Memory& m, uint32_t addr, const std::string& text);
std::string fleet_text(Game& game, int fleet);
void fleet_name(Game& game, int fleet, const std::string& text);
std::string design_text(Game& game, int empire, int design);
void design_name(Game& game, int empire, int design, const std::string& text);
std::string text_vformat(const char* format, ...); // sprintf
template <class T> T text_arg(T v) { return v; }
inline const char* text_arg(const std::string& v) { return v.c_str(); }
template <class... A> std::string text_format(const std::string& format, const A&... args)
{
    return text_vformat(format.c_str(), text_arg(args)...);
}
// a record the script builds on its stack and copies over `to`: `size` bytes, zero but
// for the fields, and the name at its start
struct RecordField {
    uint32_t offset, size;
    int32_t value;
};
void put_record(uint8_t* to, uint32_t size, std::initializer_list<RecordField> fields, const std::string& name = {});
// IsPointInTriangle2D (0x402220): the point c on the same side of all three edges
bool point_in_triangle(float px, float py, float ax, float ay, float bx, float by, float cx, float cy);
// g_GrBattle_Groups of the planet: its ground units, null where the slot is free
std::vector<GroundUnit*> ground_groups(Game& game, int planet);
// a command of the player's, as the screens send it (SyncMultiplayerState): dropped
// where no front end takes it
void send_player_command(Game& game, int type, std::initializer_list<int32_t> args);

// Fleet_SetOrder's targets: a number as it is, a coordinate as its float's bits
inline uint32_t order_arg(int32_t v) { return static_cast<uint32_t>(v); }
inline uint32_t order_arg(double v) { return std::bit_cast<uint32_t>(static_cast<float>(v)); }

// The weighted picker on the scripts' stack (0x641ce0, RandomPick_Offer 0x641d10): each
// offer is taken with chance weight / the sum so far.
struct OfferPick {
    int32_t count = 0, total = 0, stream = 5;
    explicit OfferPick(int32_t s = 5) : stream(s) {}
    bool offer(Game& game, int32_t weight);
};

// Distance2D_Rounded (0x641ec0): of the differences without their fractions.
double distance_2d(double x1, double y1, double x2, double y2);
// CalculatePointOnLine (0x641f20)(&x, &y, x1, y1, x2, y2, d): the point d from 1 towards 2
void point_on_line(float& x, float& y, double x1, double y1, double x2, double y2, double d);

} // namespace ig2
