#include "core/story.h"

#include "core/globals.h"

namespace ig2 {

void story_add_planet_id(Memory& m, int planet, int id)
{
    if (planet == 0)
        return; // LogError(7, "st_bAddNewAzonosito %d")
    int& count = g::Story_PlanetIDMapCount(m);
    int i = 1;
    while (i <= count && m.at<int32_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8) != id)
        i++;
    if (i > count)
        i = ++count; // else: Mission_Log + LogError "Failed addbolygoazonosito"
    m.at<uint8_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8 + 4) = static_cast<uint8_t>(planet);
    m.at<int32_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8) = id;
}

int story_planet_of(const Memory& m, int id)
{
    const int count = g::Story_PlanetIDMapCount(m);
    for (int i = 1; i <= count; i++)
        if (m.at<int32_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8) == id)
            return m.at<uint8_t>(g::kStory_PlanetIDMap + static_cast<uint32_t>(i) * 8 + 4);
    return 0;
}

void story_set_var(Memory& m, int id, int32_t value)
{
    int& count = g::StoryVar_Count(m);
    int i = 1;
    while (i <= count && m.at<int32_t>(g::kStoryVar + static_cast<uint32_t>(i) * 8) != id)
        i++;
    if (i > count)
        i = count < 500 ? ++count : 0;
    if (i >= 1) {
        m.at<int32_t>(g::kStoryVar + static_cast<uint32_t>(i) * 8 + 4) = value;
        m.at<int32_t>(g::kStoryVar + static_cast<uint32_t>(i) * 8) = id;
    }
    g::Story_LookupFailed(m) = i < 1 ? 1u : 0u;
}

} // namespace ig2
