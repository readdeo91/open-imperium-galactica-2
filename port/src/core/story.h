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
