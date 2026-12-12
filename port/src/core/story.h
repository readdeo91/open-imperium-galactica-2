// The story's state that the rest of the game writes. Only what is ported so far.
#pragma once

#include <cstdint>
#include <vector>

namespace ig2 {

class StoryState {
public:
    // Story_AddPlanetID (0x5d8b22): g_Story_PlanetIDMap, 1-based 8-byte entries
    // (story id, planet as a byte). An existing id is overwritten (the original
    // logs "Failed addbolygoazonosito"); planet 0 is refused with a log line.
    // There is no limit on the count in the original.
    void add_planet_id(int planet, int id);
    int planet_of(int id) const;

    // Story_SetVar (0x5d9391): StoryVar_FindOrAdd (0x5d5f7b) finds the id or adds a
    // slot while there are fewer than 500; with no slot the value is lost and
    // g_Story_LookupFailed is set.
    void set_var(int id, int32_t value);
    bool lookup_failed() const { return lookup_failed_; }

    struct PlanetId {
        int32_t id;
        uint8_t planet;
    };
    struct Var {
        int32_t id;
        int32_t value;
    };
    const std::vector<PlanetId>& planet_ids() const { return planet_ids_; }
    const std::vector<Var>& vars() const { return vars_; }

private:
    std::vector<PlanetId> planet_ids_; // entry k is the original's k + 1
    std::vector<Var> vars_;
    bool lookup_failed_ = false;
};

} // namespace ig2
