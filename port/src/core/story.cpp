#include "core/story.h"

#include "core/globals.h"

#include <cstring>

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

namespace ig2 {

void reset_story_state(Memory& m)
{
    for (uint32_t a = 0xba24a8; a <= 0xba24b7; a++)
        m.at<uint8_t>(a) = 0;
    m.at<int32_t>(0xb85928) = 0x1e;
}

void initialize_campaign_clear(Memory& m)
{
    for (uint32_t i = 0; i < 0x100; i++) {
        const uint32_t e = 0xba27f0 + i * 0xc; // g_MissionLookupTable
        m.at<int32_t>(e + 8) = 0;
        m.at<int32_t>(e) = 0;
        m.at<int32_t>(e + 4) = 0;
    }
    std::memset(m.ptr(0xba1398, 0x128), 0, 0x128); // g_Story_TriangleActive
    for (uint32_t a : {0xba4268u, 0xba4260u, 0xba4264u, 0xb83ad0u, 0xb83ac8u, 0xb83accu, 0xb84fa0u, 0xb84f98u, 0xb84f9cu,
                       0x9a3060u})
        m.at<int32_t>(a) = 0;
}

} // namespace ig2
