// The story's state that the rest of the game writes. Only what is ported so far;
// it lives in the game's memory image (core/globals.h).
#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "core/game_fwd.h"
#include "core/memory.h"

#include <cstdint>

namespace ig2 {

// a story check (LogCheckError and a CStdString thrown): the script's catch ends the story
struct StoryCheckFailed : std::logic_error {
    using std::logic_error::logic_error;
};

// Story_AddPlanetID (0x5d8b22): g_Story_PlanetIDMap, 1-based 8-byte entries (story
// id, planet as a byte). An existing id is overwritten (the original logs "Failed
// addbolygoazonosito"); planet 0 is refused with a log line. The original has no
// limit on the count.
void story_add_planet_id(Memory& m, int planet, int id);
int story_planet_of(const Memory& m, int id);

// Story_SetVar (0x5d9391): StoryVar_FindOrAdd (0x5d5f7b) finds the id or adds a slot
// while there are fewer than 500; with no slot the value is lost.
// g_Story_LookupFailed = no slot.
void story_set_var(Memory& m, int id, int32_t value);

} // namespace ig2

namespace ig2 {

// ResetStoryState (0x5ddec7): the 16 story trigger flags 0xba24a8.. cleared;
// g_Story_Dword_b85928_NeverRead = 30.
void reset_story_state(Memory& m);

// InitializeCampaign's clearing part (0x5d33a4): the mission lookup table (256
// 12-byte entries, two heap pointers and a count), the story triangle block
// (0x128 bytes), story history, end queue and pending lists, current story id.
// The rest (mode 0 only: story pick, scenario file, mirrored map, campaign
// buildings) is not ported.
void initialize_campaign_clear(Memory& m);

} // namespace ig2

namespace ig2 {

// UpdateStoryState (0x63c1c0)(again): one pass of the story scripts. Returns at once
// while g_Story_UpdateLock is set. Then every story module runs its scripts (each
// starts with "is story N running"), and UpdateStoryState_Tail clears the 17 story
// trigger flags (g_StoryTrig_*, 0xba24a8..0xba24b8) and, with `again`, works off the
// end queue, the pending starts and the research queue, each with a pass of its own.
// The scripts of the stories in the story save are ported (core/story_scripts.cpp);
// a running story without a script, and any helper not ported yet, throws.
void update_story_state(Game& game, bool again);

// The scripts of the pass in their order (core/story_scripts.cpp).
void story_run_scripts(Game& game);
// the numbers of the stories with a script
std::vector<int> story_script_ids();

// The story engine's helpers the scripts call. The mission lists are
// Game::story_lists (by id & 0xff); the image keeps their counts and heap markers.
// - Story_IsRunning (0x641e30)(id, set): with set the id becomes g_CurrentMissionID;
// - Story_JustStarted (0x6424f0)(id, 0: the current one): its flag (set for the pass
//   after it joined);
// - Story_Start (0x5d5473)(id, now): an id already running only becomes current;
//   otherwise into the pending list (now: straight into the running ones, flag 1);
// - Story_WinMission (0x5d4886)(id, history): its end actions run, it leaves the
//   running ones, joins the end queue (value 1) and, with history, the history (the
//   game clock) once;
// - Story_AddEndAction (0x5d47b9)(type, data, story): the first free entry;
// - Story_StartTimer (0x5d90f9)(id, days): days * 50 ticks; StoryTimer_Stop
//   (0x5d9192): -1 (both add the timer when missing, while under 300);
// - Story_GetVar (0x5d94dd): 0 when missing; both set g_Story_LookupFailed;
// - Story_IsSpecialEvent (0x642480)(type, data 1..3: 0 for any);
// - Story_GetValue (0x5d3cfe)(id): the campaign value scaled by difficulty (10 when
//   missing).
bool story_is_running(Game& game, int32_t id, bool set_current);
bool story_just_started(Game& game, int32_t id);
bool story_start(Game& game, int32_t id, bool now);
void story_win_mission(Game& game, int32_t id, bool history);
void story_add_end_action(Game& game, int32_t type, int32_t data, int32_t story);
// Planet_SetStoryLocks (0x5d8c4c)(id (<1: -planet), lock): the planet's revolt and
// owner locks, and an end action 8 for the current story.
void planet_set_story_locks(Game& game, int id, bool lock);
bool story_in_history(const Game& game, int32_t id);
void story_start_timer(Game& game, int32_t id, int32_t days);
void story_timer_stop(Game& game, int32_t id);
int32_t story_get_var(Memory& m, int32_t id);
bool story_is_special_event(Game& game, int32_t type, int32_t d1, int32_t d2, int32_t d3);
int32_t story_get_value(Game& game, int32_t id);
// SendMissionSignal_Story (0x641bd0) on the end queue: (id, value) appended.
void story_end_queue_push(Game& game, int32_t id, int32_t value);

// The helpers that change the world (core/story_world.cpp):
// - Story_ResolveFleet (0x5d5765)(id, mode): id > 0 the live fleet with that story id
//   (+0x16); id < 0 a random fleet of empire -id (stream 5, line 0x713); 0 the player's.
//   0 when none;
// - SetMissionObjectiveValue (0x5d84b7)(fleet id, design, n): n ships (AddUnitToFleet
//   for design kind 2 or +0x36 set, else one by one); nothing for the fleet
//   g_Story_FleetFilledFromTxt names; clears g_AutoFleetObjectiveID;
// - SetStoryEventValue (0x5d85b5): the same with AddUnitToFleet only;
// - CheckAndResetAutoFleetObjective (0x5d65e9): a story fleet no script filled gets
//   one ship of design 3;
// - Story_NewFleet (0x5d77a1)(name, owner, story, speed, mode, data): mode 2 at planet
//   data (0: a random one of the owner's), mode 4 at fleet data; then CreateFleet
//   (0x5d7d82: a speed up to 1.0 times 100) and Story_FillFleetFromFleetTxt (0x5d41d6:
//   the fleet.txt rows of the story at the difficulty and Story_GetFleetLevel). The
//   random placements (stream 5, at an angle 1..360 by cos/sin of a * 3.141592 / 180):
//   mode < 0 around planet -mode at data (20) * 0.7..1.5; mode 1 around planet
//   data >> 16 (the player's after 99 tries) at its radar radius + (data & 0xffff,
//   20) * 0.7..1.5, drawn again (1000 tries) while inside the player's radar; mode 3
//   350 from (0, 0) at an angle 0..359;
// - GetStoryEventStatus (0x5d861a): the fleet is idle (order 0);
// - SetMissionState (0x5d87fc) / LinkStoryEvents (0x5d8872): Fleet_SetOrder 2 to a
//   planet / a fleet; FailStoryEvent (0x5d7f2b): Fleet_Delete;
// - Story_SetPlanetOwner (0x5db612)(planet, owner, race; -1 the owner's): Planet_Colonize
//   for a free planet, else Planet_ChangeOwner and the race;
// - Story_FillPlanetFromFleetTxt (0x5d43ad): the fleet.txt rows with id -story as the
//   planet's tanks (always the second level's count);
// - Story_PlaceStartingBuildings (0x5d4567): the story buildings, built; population
//   3000 + their workers + GetRandom(5, -200, 1300);
// - Story_NewMessage (0x4d4320)(id, days): the next story message (at most 100),
//   params "#=#", expiry days * 50 ticks (0: none); an automatic one requests the
//   messages screen;
// - Story_SetMessageParam (0x4d28e0)(k, text): param k of the newest message.
// - Story_FindNearestEmpirePlanet (0x5d72ea)(x, y): the planet of an empire 1..8 other
//   than the player's nearest to (x, y) (ftol'd differences, the first of equals; in
//   g_NearestEmpirePlanetID); returns its owner (0: none).
int story_find_nearest_empire_planet(Game& game, int x, int y);
// SetDiplomaticState (0x5d95f1)(a, b, change): g_DiplomacyMatrix_ScriptAdjust[b][a] +=
// change * 100.
void story_set_diplomatic_state(Game& game, int a, int b, int change);
// SuccessMissionObjective (0x5d7f80): the story fleet sails off, once (+0x18 bit 2;
// again when idle): stream 5 draws a step of 300 on one axis and -300..300 on the
// other (which: a third draw), each signed away from the middle of the player's
// known planets (the fleet within 50 counts as before it); Fleet_SetOrder 1, mode 0
// to that point. A missing fleet sets g_Story_LookupFailed.
bool story_fleet_leave(Game& game, int id);
int story_resolve_fleet(Game& game, int id, int mode);
void story_add_ships(Game& game, int id, int design, int count);
void story_add_units(Game& game, int id, int design, int count);
void story_check_auto_fleet(Game& game);
// Story_GetFleetLevel (0x5d3043): 1 + how many of 2, 4, 6, 9, 12, 15, 19, 24 the
// player's planet count reaches, stopping at the first it does not (at most 9).
int story_get_fleet_level(Memory& m);
void story_fill_fleet_from_txt(Game& game, int fleet, int story);
int story_new_fleet(Game& game, const std::string& name, int owner, int story, float speed, int mode, int data);
// CreateFleet (0x5d7d82)(name, owner, story, x, y, speed)
int story_create_fleet(Game& game, const std::string& name, int owner, int story, int x, int y, float speed);
// Story_GiveRivalsFleets (0x5d88e8)(count): every other active empire gets a fleet
// at one of its planets the player knows of (Story_ResolvePlanet(-e, 1)) with
// `count` of its design g_AI_DesignTarget_Primary[e][13] (4 when none).
void story_give_rivals_fleets(Game& game, int count);
// FindNearestPlayerObject (0x5d672a)(x, y, what): whether (x, y) is inside the radar
// of one of the player's known planets (what & 1; the planet's owner's range at its
// radar level, after Radar_UpdateEmpireRanges) or a fleet's (& 2, its +0x7c).
bool story_near_player(Game& game, int x, int y, int what);
bool story_fleet_idle(Game& game, int id);
bool story_fleet_to_planet(Game& game, int fleet_id, int planet_id);
bool story_fleet_to_fleet(Game& game, int fleet_id, int target_id);
bool story_delete_fleet(Game& game, int id);
void story_set_planet_owner(Game& game, int planet, int owner, int race);
void story_fill_planet_from_txt(Game& game, int id);
void story_place_starting_buildings(Game& game, int id);
void story_new_message(Game& game, int id, int days);
void story_set_message_param(Game& game, int k, uint32_t text);
void story_set_message_param(Game& game, int k, const std::string& text);
// SetEventStatus (0x5da813)(a, b, c): a random empire 1..8 (stream 5) other than a, b,
// c and the player, active, and met by the player if one is within 10 steps of
// (e & 7) + 1; else any active one; none: the check throws.
int story_pick_empire(Game& game, int a, int b, int c);
// Story_PlayerFleetFirepower (0x5e1a0e): the sum of +0x2c of the designs of the
// player's fleet units.
int story_player_firepower(Game& game);
// Story_FindDesignInFleets (0x5d89a8)(empire, design): the fleet of the first of the
// empire's units of the design (design > 40: a story id, the design from 40 on whose
// +0x80 it is); 0 for none.
int story_find_design_in_fleets(Game& game, int empire, int design);
// StoryFlag_Get (0x5d930a), in battles.cpp
uint8_t story_flag_get(Game& game, int id);
// GetStoryValue (0x5db705)(story, empire): every ship and tank of a design of the
// story (design +0x80 / 10) not already the empire's moves to one new fleet of the
// empire (Story_NewFleet mode -1, then put where the first one's fleet is), as the
// empire's design for it (Story_GetOrAddRaceDesign, else 3). The last fleet a ship
// came from is g_StoryActiveScriptID. Returns the new fleet, 0 for none.
int story_take_story_units(Game& game, int story, int empire);
// TriggerStoryEvent (0x5d776f): the story fleet's story id (+0x16) cleared.
void story_release_fleet(Game& game, int id);
// StoryTimer_DaysLeft (0x5d8c8e): (ticks left + 49) / 50, 0 (and lookup failed) for no
// timer.
int story_timer_days_left(Game& game, int32_t id);
// SetEventParameter (0x4d2940)(k, value): param k of the newest message = _itoa(value).
void story_set_event_param(Game& game, int k, int value);
// UpdateMissionObjective (0x5d762e)(id, args.., value, story): the info line id shown
// (GameInfo_AddActive: gameinfo.txt's text formatted with the args; once), and an end
// action 4 for the story (story -1: id / 10; 0: none) once.
void story_update_objective(Game& game, int id, const std::vector<std::string>& args, int value, int story = -1);
// HighlightMissionObjective (0x5d76e7): clears the end actions 4 of id, removes the line.
void story_highlight_objective(Game& game, int id);
// Story_UnhidePlanet (0x5d8ed7): every empire's knowledge of the planet < 0 becomes 0.
void story_unhide_planet(Game& game, int id);
// Planet_AddInfoTag (0x524940)(planet, tag, again): into the first free of the 5 tag
// slots (not twice unless again); a blinking tag counts in g_Planet_BlinkCount.
void planet_add_info_tag(Game& game, int planet, int tag, bool again);
// FailMissionObjective (0x5d8cf1)(id, story): the story planet shown to the player
// (unhidden, its owner met, known), tagged -id (id > 0), an end action 2.
void story_fail_objective(Game& game, int id, int story = -1);
// FindBuildingByType (0x5d63c5)(planet, type): a random built building's slot (type 0:
// any; planet 0: every planet, but the slot only), stream 5 draws 0..n for the n-th.
int story_find_building(Game& game, int planet, int type);
// GameInfo_Remove (0x524ff0): the info line of gameinfo.txt id taken off.
void game_info_remove(Game& game, int id);
// Planet_RemoveInfoTag (0x524a80)(planet, tag, quiet): the tag's slot cleared, a
// blinking tag's count taken back.
void planet_remove_info_tag(Game& game, int planet, int tag, bool quiet);
// Planet_CureVirus (0x524210): info tag 100 off; the owner's virus-carrying fleets
// within 10 of it cured (+0x52 bit 2); with no planet's virus days left and no fleet
// carrying it, g_StoryManager_HasVirus off and every planet's info tag 0x65 off.
void planet_cure_virus(Game& game, int planet);
// Story_RemoveMessage (0x4d5d00): the last story message with the id (searched from
// the record past the last) is removed unless done.
void story_remove_message(Game& game, int id);
// SetObjectDiscovered (0x4d5c30): removes the first story message with the id (the
// loop's index is left at the end after one).
void story_remove_messages(Game& game, int id);

// Story_TriggerSpecialEvent (0x5dd7b7)(type, data 1..7): sets g_StoryTrig_Special,
// g_StorySpecial_Type and the seven data words, then runs a pass. The call sites
// push 0 for the data they do not use.
// CountAvailableMissions (0x5da12f)(empire (-1: the player), category (0: any)): of
// the 11 categories, each with an item (the first of its 16) whose research the
// empire may take (status 1..3) and whose prerequisites are done, one by a reservoir
// draw (stream 5, 0..n); 0 for none.
int count_available_missions(Game& game, int empire, int category);
// Research_SetStatus (0x5da3c6)(item, status, empire (<0: the player)): a research
// left (from 4) clears the empire's active one, 4 makes it active; 5 queues (empire,
// item) for the story pass, fills the progress (the points times the race's factor,
// truncated) and completes it; others are stored. The unlocks follow.
void research_set_status(Game& game, int item, int status, int empire);
void story_trigger_special(Game& game, int type, int32_t d1 = 0, int32_t d2 = 0, int32_t d3 = 0, int32_t d4 = 0,
                           int32_t d5 = 0, int32_t d6 = 0, int32_t d7 = 0);

// Story_TickTimers (0x5dddb1), each simulated tick: the story timers run down by the
// simulation speed and each that ends sets g_StoryTrig_TimerExpired and runs a pass;
// an earthquake is forgotten 10,000 ms after it began; and when the clock has moved
// more than 50 ticks from the last daily pass (or gone back), g_StoryTrig_DailyTick
// and a pass.
void story_tick_timers(Game& game);

// StoryMsg_RemoveExpired (0x4d5dd0): the first story message past its expiry tick
// (and not answered) is removed after Story_OnMessageExpired. With no story
// messages: nothing.
void story_msg_remove_expired(Game& game);

// The message screen's calls into the story (each sets its trigger and runs a pass,
// UpdateStoryState(1)):
// - Story_OnMessageAnswered (0x5dd3c5)(message, answer): g_StoryTrig_MessageID,
//   g_StoryTrig_MessageValue, g_StoryTrig_MessageAnswered (and a Mission_Log line);
// - Story_OnMessageStep (0x5dd430)(message, step): the same with
//   g_StoryTrig_MessageStep;
// - Story_OnMessageViewed (0x5dd457)(message): once per message: the id joins
//   g_StoryMsg_ViewedIDs (and a 0 g_StoryMsg_ViewedValues), two heap arrays grown by
//   one each time, and g_StoryTrig_MessageViewed; a message seen before is only logged.
void story_on_message_answered(Game& game, int message, int answer);
void story_on_message_step(Game& game, int message, int step);
void story_on_message_viewed(Game& game, int message);
// Story_OnDiplomacyAnswer (0x5dda46)(special id, empire): the player used a story's
// option in the diplomacy menu.
void story_on_diplomacy_answer(Game& game, int id, int empire);

} // namespace ig2
