#include "core/story.h"

namespace ig2 {

void StoryState::add_planet_id(int planet, int id)
{
    if (planet == 0)
        return; // LogError(7, "st_bAddNewAzonosito %d")
    for (auto& e : planet_ids_)
        if (e.id == id) {
            e.planet = static_cast<uint8_t>(planet);
            return;
        }
    planet_ids_.push_back({id, static_cast<uint8_t>(planet)});
}

int StoryState::planet_of(int id) const
{
    for (const auto& e : planet_ids_)
        if (e.id == id)
            return e.planet;
    return 0;
}

void StoryState::set_var(int id, int32_t value)
{
    for (auto& v : vars_)
        if (v.id == id) {
            v.value = value;
            lookup_failed_ = false;
            return;
        }
    if (vars_.size() < 500) {
        vars_.push_back({id, value});
        lookup_failed_ = false;
    } else {
        lookup_failed_ = true;
    }
}

} // namespace ig2
