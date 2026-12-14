#include "core/story.h"

#include "core/game.h"
#include "core/globals.h"

#include <cstring>
#include <stdexcept>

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

namespace ig2 {

void update_story_state(Game& game, bool again)
{
    auto& m = game.mem;
    if (m.at<int32_t>(0xba42b4) != 0) // g_Story_UpdateLock
        return;
    m.at<int32_t>(0xba43ac)++;     // g_StartingStoryID
    m.at<uint8_t>(0xba3404) = 0;   // g_Story_UpdateAgain_Unused
    if (m.at<int32_t>(0xba437c) != 0) // g_AutoFleetObjectiveID
        throw std::logic_error("UpdateStoryState: an automatic fleet objective (not ported)");
    m.at<int32_t>(0xba14cc) = 0; // g_Story_KeepMissionID_AlwaysZero
    for (uint32_t i = 0; i < 0x100; i++)
        if (m.at<int32_t>(0xba27f8 + i * 0xc) != 0) // g_MissionCounts
            throw std::logic_error("UpdateStoryState: a story is running (the story scripts are not ported)");
    // UpdateStoryState_Tail (0x641338)
    if (m.at<int32_t>(0xba13c8) != 0 && m.at<uint8_t>(0xba24b8)) // g_StoryManager_HasVirus, daily
        throw std::logic_error("UpdateStoryState: the story virus check (not ported)");
    for (uint32_t a = 0xba24a8; a <= 0xba24b8; a++) // the trigger flags
        m.at<uint8_t>(a) = 0;
    if (again && (m.at<int32_t>(0xb83ad0) != 0 || m.at<int32_t>(0xb84fa0) != 0 || m.at<int32_t>(0xba14c8) != 0))
        throw std::logic_error("UpdateStoryState: the story end, start or research queue (not ported)");
    m.at<int32_t>(0xba42b0) = 0; // g_Story_DebugStep
    m.at<int32_t>(0xba43ac)--;
    m.at<int32_t>(0xba42b4) = 0;
}

void story_trigger_special(Game& game, int type, int32_t d1, int32_t d2, int32_t d3, int32_t d4, int32_t d5,
                           int32_t d6, int32_t d7)
{
    auto& m = game.mem;
    m.at<uint8_t>(0xba24b6) = 1;     // g_StoryTrig_Special
    m.at<int32_t>(0xba33f8) = type;  // g_StorySpecial_Type
    m.at<int32_t>(0xba4234) = d1;    // _Data1
    m.at<int32_t>(0xba4238) = d2;    // _Data2
    m.at<int32_t>(0xba422c) = d3;    // _Data3
    m.at<int32_t>(0xba4230) = d4;    // _Data4_Unused
    m.at<int32_t>(0xba4240) = d5;    // _Data5_Unused
    m.at<int32_t>(0xba4244) = d6;    // _Data6_Unused
    m.at<int32_t>(0xba423c) = d7;    // _Data7_Unused
    update_story_state(game, true);
}

void story_tick_timers(Game& game)
{
    auto& m = game.mem;
    for (int i = 1; i <= m.at<int32_t>(0xba248c); i++) { // g_StoryTimer_Count
        int32_t& left = m.at<int32_t>(0xba0a14 + static_cast<uint32_t>(i) * 8); // g_StoryTimer_TicksLeft
        if (left > -1 && (left -= m.at<int32_t>(0x98ffc4)) < 1) { // g_Game_SimulationSpeedMultiplier
            m.at<uint8_t>(0xba24ad) = 1; // g_StoryTrig_TimerExpired
            m.at<int32_t>(0xb97a40) = m.at<int32_t>(0xba0a10 + static_cast<uint32_t>(i) * 8); // g_StoryTrig_TimerID
            left = -1;
            update_story_state(game, true);
        }
    }
    if (m.at<int32_t>(0x7f9a54) != 0 && m.at<int32_t>(0x809ac4) != 0) // an earthquake: by the wall clock
        throw std::logic_error("Story_TickTimers: an earthquake's end (not ported)");
    const int32_t clock = m.at<int32_t>(0x993a14);  // g_Game_Clock
    int32_t& last = m.at<int32_t>(0xba4380);         // g_Story_LastPeriodicUpdateTick
    if (clock < last || last + 0x32 < clock) {
        last = clock;
        m.at<uint8_t>(0xba24b8) = 1; // g_StoryTrig_DailyTick
        update_story_state(game, true);
    }
}

void story_msg_remove_expired(Game& game)
{
    auto& m = game.mem;
    const int32_t clock = m.at<int32_t>(0x993a14);
    for (int i = 0; i < m.at<int32_t>(0x9e09a8); i++) { // g_StoryMsg_Count
        const int32_t expiry = m.at<int32_t>(0x9dd470 + static_cast<uint32_t>(i) * 0x88); // g_StoryMsg_ExpiryTick
        if (expiry < clock && expiry != 0 && !m.at<uint8_t>(0x9dd46c + static_cast<uint32_t>(i) * 0x88)) // g_StoryMsg_Done
            throw std::logic_error("StoryMsg_RemoveExpired: an expired story message (not ported)");
    }
}

void story_on_message_answered(Game& game, int message, int answer)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba24bc) = message; // g_StoryTrig_MessageID
    m.at<int32_t>(0xb835f0) = answer;  // g_StoryTrig_MessageValue
    m.at<uint8_t>(0xba24ae) = 1;       // g_StoryTrig_MessageAnswered
    // (Mission_Log "Message selected: %d, %d")
    update_story_state(game, true);
}

void story_on_message_step(Game& game, int message, int step)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba24bc) = message;
    m.at<int32_t>(0xb835f0) = step;
    m.at<uint8_t>(0xba24b0) = 1; // g_StoryTrig_MessageStep
    update_story_state(game, true);
}

void story_on_message_viewed(Game& game, int message)
{
    auto& m = game.mem;
    const uint32_t ids = m.at<uint32_t>(0xb83600);    // g_StoryMsg_ViewedIDs
    const uint32_t values = m.at<uint32_t>(0xb83604); // g_StoryMsg_ViewedValues
    const int32_t count = m.at<int32_t>(0xb83608);    // g_StoryMsg_ViewedCount
    if (ids != 0) {
        int i = 0;
        while (i < count && m.at<int32_t>(ids + static_cast<uint32_t>(i) * 4) != message)
            i++;
        if (i < count)
            return; // Mission_Log "Megnezes failed (double): %d"
    }
    // (Mission_Log "Megnezes: %d")
    m.at<int32_t>(0xba24bc) = message;
    m.at<uint8_t>(0xba24b1) = 1; // g_StoryTrig_MessageViewed
    const uint32_t size = static_cast<uint32_t>(count) * 4 + 4;
    const uint32_t new_ids = m.alloc(size), new_values = m.alloc(size);
    for (int i = 0; i < count; i++) {
        const uint32_t k = static_cast<uint32_t>(i) * 4;
        m.at<int32_t>(new_ids + k) = m.at<int32_t>(ids + k);
        m.at<int32_t>(new_values + k) = m.at<int32_t>(values + k);
    }
    m.at<int32_t>(new_values + static_cast<uint32_t>(count) * 4) = 0;
    m.at<int32_t>(new_ids + static_cast<uint32_t>(count) * 4) = message;
    m.at<int32_t>(0xb83608) = count + 1;
    if (ids != 0)
        m.free(ids);
    if (values != 0)
        m.free(values);
    m.at<uint32_t>(0xb83600) = new_ids;
    m.at<uint32_t>(0xb83604) = new_values;
    update_story_state(game, true);
}

} // namespace ig2
