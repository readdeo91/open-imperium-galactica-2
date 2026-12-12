// The story's state that the rest of the game writes. Only what is ported so far;
// it lives in the game's memory image (core/globals.h).
#pragma once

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
