// The story's state that the rest of the game writes. Only what is ported so far;
// it lives in the game's memory image (core/globals.h).
#pragma once

#include "core/game_fwd.h"
#include "core/memory.h"

#include <cstdint>

namespace ig2 {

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
// Only the pass with no story running and those queues empty is ported (no
// recording has a story yet); anything else throws.
void update_story_state(Game& game, bool again);

// Story_TriggerSpecialEvent (0x5dd7b7)(type, data 1..7): sets g_StoryTrig_Special,
// g_StorySpecial_Type and the seven data words, then runs a pass. The call sites
// push 0 for the data they do not use.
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

} // namespace ig2
