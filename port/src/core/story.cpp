#include "core/story.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/research.h"
#include "core/colonies.h"
#include "core/ai_daily.h"
#include "core/story_lib.h"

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

namespace {

using Pairs = std::vector<std::pair<int32_t, int32_t>>;

// a heap list's count and its two pointer slots (markers: non-null while it has entries)
void sync_list(Game& game, const Pairs& list, uint32_t count, uint32_t ids, uint32_t values)
{
    game.mem.at<int32_t>(count) = static_cast<int32_t>(list.size());
    game.heap_pointer(ids, !list.empty());
    game.heap_pointer(values, !list.empty());
}

void sync_missions(Game& game, int32_t id)
{
    const uint32_t slot = static_cast<uint32_t>(id) & 0xff;
    sync_list(game, game.story_lists.missions[slot], 0xba27f8 + slot * 0xc, 0xba27f0 + slot * 0xc,
              0xba27f4 + slot * 0xc); // g_MissionCounts, g_MissionLookupTable, g_MissionDataPtrs
}

// (id, value) at the end of a list, as the original's "grow by one" copies do it
void push_pair(Game& game, Pairs& list, int32_t id, int32_t value, uint32_t count, uint32_t ids, uint32_t values)
{
    list.emplace_back(id, value);
    sync_list(game, list, count, ids, values);
}

// the entry at k removed (the later ones move down); the arrays are freed when empty
void erase_pair(Game& game, Pairs& list, std::size_t k, uint32_t count, uint32_t ids, uint32_t values)
{
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
    sync_list(game, list, count, ids, values);
}

int find_mission(const Game& game, int32_t id)
{
    const auto& list = game.story_lists.missions[static_cast<uint32_t>(id) & 0xff];
    for (std::size_t k = 0; k < list.size(); k++)
        if (list[k].first == id)
            return static_cast<int>(k);
    return -1;
}

} // namespace

bool story_is_running(Game& game, int32_t id, bool set_current)
{
    if (find_mission(game, id) < 0)
        return false;
    if (set_current)
        game.mem.at<int32_t>(0xb835fc) = id; // g_CurrentMissionID
    return true;
}

bool story_just_started(Game& game, int32_t id)
{
    if (id == 0)
        id = game.mem.at<int32_t>(0xb835fc);
    const int k = find_mission(game, id);
    const int32_t flag = k < 0 ? 0 : game.story_lists.missions[static_cast<uint32_t>(id) & 0xff][static_cast<std::size_t>(k)].second;
    // (Mission_Log "Story %d started" when set)
    return (flag & 0xff) != 0;
}

bool story_start(Game& game, int32_t id, bool now)
{
    if (id == 0)
        return false;
    if (find_mission(game, id) >= 0) {
        game.mem.at<int32_t>(0xb835fc) = id;
        return false;
    }
    // (Mission_Log "Story start: %d")
    if (!now) {
        push_pair(game, game.story_lists.pending, id, 0, 0xb84fa0, 0xb84f98, 0xb84f9c); // g_StoryPending_*
    } else {
        game.story_lists.missions[static_cast<uint32_t>(id) & 0xff].emplace_back(id, 1);
        sync_missions(game, id);
    }
    return true;
}

void planet_set_story_locks(Game& game, int id, bool lock)
{
    auto& m = game.mem;
    const int p = id < 1 ? -id : story_resolve_planet(game, id, 0);
    if (p == 0)
        return;
    const uint32_t r = g::kPlanetRecords + static_cast<uint32_t>(p) * 0x188;
    m.at<uint8_t>(r + 0x186) = lock; // g_Planet_RevoltLock
    m.at<uint8_t>(r + 0x187) = lock; // g_Planet_OwnerLock
    story_add_end_action(game, 8, p, m.at<int32_t>(0xb835fc)); // g_CurrentMissionID
}


void story_win_mission(Game& game, int32_t id, bool history)
{
    auto& m = game.mem;
    if (id == 0)
        id = m.at<int32_t>(0xb835fc);
    // (GameLog "WIN %d")
    if (find_mission(game, id) >= 0)
        m.at<int32_t>(0xb835fc) = id;
    // else LogError(5, "Story name mismatch (active: %s) ...") with the running ids
    for (int i = 0; i < m.at<int32_t>(0xba4374); i++) { // g_StoryEndAction_Count
        const uint32_t e = 0xba3414 + static_cast<uint32_t>(i) * 0xc; // type, data, story id
        if (m.at<int32_t>(e + 8) != id)
            continue;
        const int32_t data = m.at<int32_t>(e + 4);
        switch (m.at<int32_t>(e)) {
        case 0:
            break;
        case 1: // a planet's blinking taken off
            m.at<uint8_t>(0x96f5da + static_cast<uint32_t>(data) * 0x188) -= 1; // g_Planet_BlinkCount
            break;
        case 2: // a planet's info tag -id taken off (data: planet << 16 | id)
            planet_remove_info_tag(game, static_cast<int>(static_cast<uint32_t>(data) >> 16),
                                   -static_cast<int>(static_cast<uint16_t>(data)), false);
            break;
        case 3: // a diplomacy menu option (data: empire << 16 | special id)
            diplomacy_remove_special(game, static_cast<uint16_t>(data),
                                     static_cast<int>(static_cast<uint32_t>(data) >> 16));
            break;
        case 4: // an objective's info line
            game_info_remove(game, data);
            break;
        case 6: // a planet's info tag (data: planet << 16 | tag)
            planet_remove_info_tag(game, static_cast<int>(static_cast<uint32_t>(data) >> 16),
                                   static_cast<int16_t>(data), false);
            break;
        case 10: // a story message
            story_remove_message(game, data);
            break;
        case 7: { // UnitDesign_HideStoryDesign: the empire's design of the story no longer shown
            const int e2 = static_cast<int>(static_cast<uint32_t>(data) >> 16);
            for (int d = 0x28; d <= m.at<int32_t>(0x9828f0 + static_cast<uint32_t>(e2) * 4); d++) { // g_EmpireNumUnitDesigns
                uint8_t* r = unit_design(game, e2, d);
                int32_t story;
                std::memcpy(&story, r + 0x80, 4);
                if (story == static_cast<uint16_t>(data)) {
                    r[0x18] = 0;
                    break;
                }
            }
            break;
        }
        case 8: // the planet's locks off (it adds an end action 8 again, which stays)
            planet_set_story_locks(game, -data, false);
            break;
        case 9:
            if (data > 0 && data <= m.at<int32_t>(0x6d2cf4)) // g_MaxPlanets_Global
                m.at<uint8_t>(0x96f58e + static_cast<uint32_t>(data) * 0x188) = 0; // g_Planet_RadarLevel
            break;
        case 5:
            remove_spy_mission(game, data);
            break;
        case 0xb: { // story 0x348's half price over: the player's designs with +0x34 set, and
                    // what is being built of them, cost twice as much again
            const int pl = m.at<int32_t>(0x6d2c68);
            const auto cheap = [&](int d) { return unit_design(game, pl, d)[0x34] != 0; };
            for (int d = 0x28; d <= m.at<int32_t>(0x9828f0 + static_cast<uint32_t>(pl) * 4); d++) // g_EmpireNumUnitDesigns
                if (cheap(d))
                    for (int off : {0x24, 0x20}) {
                        int32_t v;
                        std::memcpy(&v, unit_design(game, pl, d) + off, 4);
                        v *= 2;
                        std::memcpy(unit_design(game, pl, d) + off, &v, 4);
                    }
            for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
                const uint32_t rec = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
                const int d = m.at<int16_t>(rec + 0x78); // g_Planet_ProductionQueue_Design
                if (m.at<uint8_t>(rec + 0x20) == pl && d > 0 && cheap(d))
                    m.at<int32_t>(rec + 0xa0) *= 2; // g_Planet_ProductionWorkLeft
            }
            break;
        }
        case 0xd:
            if (m.at<int32_t>(0xba1468 + static_cast<uint32_t>(data) * 4) > 0) // g_Story_AvoidPlayerTargetCount
                m.at<int32_t>(0xba1468 + static_cast<uint32_t>(data) * 4) -= 1;
            break;
        case 0xe:
            m.at<int32_t>(0xba13c0) = 0; // g_Story_RadarFleet
            break;
        case 0xf:
            m.at<int32_t>(0xba13bc) = 0; // g_Story_LabShareEmpire
            break;
        default: // GameAssert in the original too (0xc)
            throw std::logic_error("Story_WinMission: unknown end action " + std::to_string(m.at<int32_t>(e)));
        }
        m.at<int32_t>(e) = 0;
        m.at<int32_t>(e + 4) = 0;
        m.at<int32_t>(e + 8) = 0;
    }
    while (m.at<int32_t>(0xba4374) != 0 && m.at<int32_t>(0xba3408 + static_cast<uint32_t>(m.at<int32_t>(0xba4374)) * 0xc) == 0)
        m.at<int32_t>(0xba4374) -= 1;
    auto& list = game.story_lists.missions[static_cast<uint32_t>(id) & 0xff];
    std::size_t k = 0;
    while (k < list.size() && list[k].first != id && list[k].first != -id)
        k++;
    if (k < list.size()) {
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
        sync_missions(game, id);
    }
    push_pair(game, game.story_lists.end_queue, id, 1, 0xb83ad0, 0xb83ac8, 0xb83acc); // g_StoryEndQueue_*
    if (history) {
        auto& h = game.story_lists.history;
        bool seen = false;
        for (const auto& [hid, v] : h)
            seen = seen || hid == id;
        if (!seen)
            push_pair(game, h, id, m.at<int32_t>(0x993a14), 0xba4268, 0xba4260, 0xba4264); // the clock
    }
}

void story_add_end_action(Game& game, int32_t type, int32_t data, int32_t story)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0xba4374); // g_StoryEndAction_Count
    if (count > 0x12a)
        return; // LogError(5, ...)
    int i = 0;
    while (i < count && m.at<int32_t>(0xba3414 + static_cast<uint32_t>(i) * 0xc) != 0)
        i++;
    if (i >= count)
        count++;
    const uint32_t e = 0xba3414 + static_cast<uint32_t>(i) * 0xc;
    m.at<int32_t>(e) = type;
    m.at<int32_t>(e + 4) = data;
    m.at<int32_t>(e + 8) = story;
}

bool story_in_history(const Game& game, int32_t id)
{
    for (const auto& [hid, v] : game.story_lists.history)
        if (hid == id)
            return true;
    return false;
}

namespace {

int story_timer_find(const Memory& m, int32_t id)
{
    int i = 1;
    while (i <= m.at<int32_t>(0xba248c) && m.at<int32_t>(0xba0a10 + static_cast<uint32_t>(i) * 8) != id)
        i++;
    return i > m.at<int32_t>(0xba248c) ? 0 : i;
}

int story_timer_days_left_(Memory& m, int32_t id)
{
    const int i = story_timer_find(m, id);
    m.at<uint32_t>(0xba24c0) = i < 1 ? 1u : 0u; // g_Story_LookupFailed
    return i < 1 ? 0 : (m.at<int32_t>(0xba0a14 + static_cast<uint32_t>(i) * 8) + 0x31) / 0x32;
}

int story_timer_find_or_add(Memory& m, int32_t id)
{
    int i = story_timer_find(m, id);
    if (i == 0 && m.at<int32_t>(0xba248c) < 300)
        i = ++m.at<int32_t>(0xba248c);
    return i;
}

} // namespace

void story_start_timer(Game& game, int32_t id, int32_t days)
{
    auto& m = game.mem;
    story_timer_days_left_(m, id); // (Mission_Log "Coutner started", or LogCheckError when it runs)
    const int i = story_timer_find_or_add(m, id);
    if (i >= 1) {
        m.at<int32_t>(0xba0a14 + static_cast<uint32_t>(i) * 8) = days * 0x32; // g_StoryTimer_TicksLeft
        m.at<int32_t>(0xba0a10 + static_cast<uint32_t>(i) * 8) = id;
    }
    m.at<uint32_t>(0xba24c0) = i < 1 ? 1u : 0u;
}

void story_timer_stop(Game& game, int32_t id)
{
    auto& m = game.mem;
    const int i = story_timer_find_or_add(m, id);
    if (i >= 1)
        m.at<int32_t>(0xba0a14 + static_cast<uint32_t>(i) * 8) = -1;
    m.at<uint32_t>(0xba24c0) = i < 1 ? 1u : 0u;
}

int32_t story_get_var(Memory& m, int32_t id)
{
    int i = 1;
    while (i <= m.at<int32_t>(0xba249c) && m.at<int32_t>(0xba14d0 + static_cast<uint32_t>(i) * 8) != id) // g_StoryVar_Count, _ID
        i++;
    if (i > m.at<int32_t>(0xba249c))
        i = 0;
    m.at<uint32_t>(0xba24c0) = i < 1 ? 1 : 0; // g_Story_LookupFailed
    return i < 1 ? 0 : m.at<int32_t>(0xba14d4 + static_cast<uint32_t>(i) * 8); // g_StoryVar_Value
}

bool story_is_special_event(Game& game, int32_t type, int32_t d1, int32_t d2, int32_t d3)
{
    const auto& m = game.mem;
    return m.at<uint8_t>(0xba24b6) && type == m.at<int32_t>(0xba33f8) && (d1 == 0 || m.at<int32_t>(0xba4234) == d1) &&
           (d2 == 0 || m.at<int32_t>(0xba4238) == d2) && (d3 == 0 || m.at<int32_t>(0xba422c) == d3);
}

int32_t story_get_value(Game& game, int32_t id)
{
    const auto& m = game.mem;
    int i = 0;
    while (i < m.at<int32_t>(0xba42d4) && m.at<int32_t>(0xba24c8 + static_cast<uint32_t>(i) * 8) != id) // g_Campaign_Values*
        i++;
    if (i >= m.at<int32_t>(0xba42d4))
        return 10; // LogCheckError "Value not found: %d"
    // by g_Difficulty: 0, 2.0, 1.3, 1.3, 1.0 (floats on the stack)
    static constexpr float kScale[5] = {0.0f, 2.0f, 1.3f, 1.3f, 1.0f};
    const float v = static_cast<float>(m.at<int32_t>(0xba24cc + static_cast<uint32_t>(i) * 8));
    return static_cast<int32_t>(static_cast<double>(v) * static_cast<double>(kScale[m.at<int32_t>(0x712668)]));
}

void story_end_queue_push(Game& game, int32_t id, int32_t value)
{
    push_pair(game, game.story_lists.end_queue, id, value, 0xb83ad0, 0xb83ac8, 0xb83acc);
}

void update_story_state(Game& game, bool again)
{
    auto& m = game.mem;
    if (m.at<int32_t>(0xba42b4) != 0) // g_Story_UpdateLock
        return;
    m.at<int32_t>(0xba43ac)++;     // g_StartingStoryID
    m.at<uint8_t>(0xba3404) = 0;   // g_Story_UpdateAgain_Unused
    story_check_auto_fleet(game); // g_AutoFleetObjectiveID left by a script: one ship of design 3
    m.at<int32_t>(0xba14cc) = 0; // g_Story_KeepMissionID_AlwaysZero
    story_run_scripts(game);
    // UpdateStoryState_Tail (0x641338)
    // the virus over (no planet's g_Planet_VirusTime > 0, no fleet but a dead one (owner
    // 0xff) with flag +0x52 bit 2): g_StoryManager_HasVirus off, info tag 0x65 off
    if (m.at<int32_t>(0xba13c8) != 0 && m.at<uint8_t>(0xba24b8)) { // g_StoryManager_HasVirus, daily
        const int maxp = m.at<int32_t>(0x6d2cf4);
        bool active = false;
        for (int p = 1; p <= maxp && !active; p++)
            active = m.at<int16_t>(0x96f5d8 + static_cast<uint32_t>(p) * 0x188) > 0;
        for (int f = 1; f <= m.at<int32_t>(0x993a58) && !active; f++) // g_FleetCount
            active = game.fleet(f)[0x15] != 0xff && (game.fleet(f)[0x52] >> 2 & 1);
        if (!active) {
            m.at<int32_t>(0xba13c8) = 0;
            for (int p = 1; p <= maxp; p++)
                if (planet_has_info_tag(game, p, 0x65))
                    planet_remove_info_tag(game, p, 0x65, false);
        }
    }
    story_check_auto_fleet(game);
    for (uint32_t a = 0xba24a8; a <= 0xba24b8; a++) // the trigger flags
        m.at<uint8_t>(a) = 0;
    // "just started" lasts one pass
    for (auto& list : game.story_lists.missions)
        for (auto& [id, flag] : list)
            if (flag != 0 && id != m.at<int32_t>(0xba14cc))
                flag = 0;
    auto& lists = game.story_lists;
    // the stories won during the pass: each its own pass with g_StoryTrig_MissionEnded
    while (again && !lists.end_queue.empty()) {
        const auto [id, value] = lists.end_queue.front();
        m.at<uint8_t>(0xba24b4) = 1;  // g_StoryTrig_MissionEnded
        m.at<int32_t>(0xba4254) = id; // g_StoryTrig_EndedMissionID
        m.at<int32_t>(0xb84fa8) = value;
        std::size_t k = 0;
        while (k < lists.end_queue.size() && lists.end_queue[k].first != id && lists.end_queue[k].first != -id)
            k++;
        if (k < lists.end_queue.size())
            erase_pair(game, lists.end_queue, k, 0xb83ad0, 0xb83ac8, 0xb83acc);
        // (Mission_Log)
        update_story_state(game, false);
    }
    if (m.at<uint8_t>(0xba3404))
        update_story_state(game, true);
    // the stories started during the pass join the running ones, "just started"
    while (again && !lists.pending.empty()) {
        const int32_t id = lists.pending.front().first;
        lists.missions[static_cast<uint32_t>(id) & 0xff].emplace_back(id, 1);
        sync_missions(game, id);
        erase_pair(game, lists.pending, 0, 0xb84fa0, 0xb84f98, 0xb84f9c);
        update_story_state(game, false);
    }
    while (again && !lists.special.empty()) {
        const auto [type, data] = lists.special.front();
        erase_pair(game, lists.special, 0, 0xba14c8, 0xba14c0, 0xba14c4);
        m.at<uint8_t>(0xba24b6) = 1;     // g_StoryTrig_Special
        m.at<int32_t>(0xba33f8) = type;  // g_StorySpecial_Type
        m.at<int32_t>(0xba4234) = data;  // _Data1
        update_story_state(game, false);
    }
    m.at<int32_t>(0xba42b0) = 0; // g_Story_DebugStep
    m.at<int32_t>(0xba43ac)--;
    m.at<int32_t>(0xba42b4) = 0;
}

int count_available_missions(Game& game, int empire, int category)
{
    auto& m = game.mem;
    const int pl = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
    if (empire == -1)
        empire = pl;
    const auto status = [&](int item) {
        return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(empire));
    };
    int n = 0, pick = 0;
    for (int cat = 0; cat <= 10; cat++) {
        int k = 1;
        for (; k < 0x11; k++) {
            const int i = cat * 0x10 + k;
            const uint32_t it = 0x982d38 + static_cast<uint32_t>(i) * 0x114;
            const uint8_t s = status(i);
            bool ok = s != 0 && s <= 3;
            for (uint32_t q = 0; ok && q < 3; q++) {
                const uint8_t pre = m.at<uint8_t>(it + 0x2d + q); // g_Item_Prerequisite1..3
                ok = pre == 0 || status(pre) == 5;
            }
            if (ok)
                break;
        }
        if (k < 0x11 && (category == 0 || cat == category)) {
            const int r = game.rng.draw(5, 0, n++); // (line 0xf25)
            if (r == 0)
                pick = cat * 0x10 + k;
        }
    }
    return pick;
}

void research_set_status(Game& game, int item, int status, int empire)
{
    auto& m = game.mem;
    if (empire < 0)
        empire = m.at<int32_t>(0x6d2c68);
    const uint32_t st = 0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(empire);
    const uint32_t active = 0x9930d0 + static_cast<uint32_t>(empire) * 4; // g_EmpireActiveResearchID
    if (status != 4 && m.at<uint8_t>(st) == 4)
        m.at<int32_t>(active) = 0;
    if (status == 4)
        m.at<int32_t>(active) = item;
    if (status == 5) {
        push_pair(game, game.story_lists.special, empire, item, 0xba14c8, 0xba14c0, 0xba14c4);
        const float points = static_cast<float>(m.at<int32_t>(0x982d70 + static_cast<uint32_t>(item) * 0x114));
        const float mult = m.at<float>(0x6bd09c + static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(empire))) * 4);
        m.at<int32_t>(0x982d90 + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(empire) * 4) =
            static_cast<int32_t>(static_cast<double>(points) * static_cast<double>(mult)); // g_ResearchProgressArray
        complete_research(game, empire, item);
    } else {
        m.at<uint8_t>(st) = static_cast<uint8_t>(status);
    }
    research_update_unlocks(game);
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
    // an earthquake seen on the colony screen ends after 10 seconds of the wall clock:
    // g_Earthquake_PlanetID, _StartedPlanetID, _StartTick, g_CurrentTickCount
    if (m.at<int32_t>(0x7f9a54) != 0 && m.at<int32_t>(0x809ac4) != 0 &&
        m.at<int32_t>(0x826f48) + 10000 < m.at<int32_t>(0x99c550)) {
        m.at<int32_t>(0x7f9a54) = 0;
        m.at<int32_t>(0x809ac4) = 0;
    }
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
        if (expiry < clock && expiry != 0 && !m.at<uint8_t>(0x9dd46c + static_cast<uint32_t>(i) * 0x88) && // g_StoryMsg_Done
            m.at<int32_t>(0x9dd468 + static_cast<uint32_t>(i) * 0x88) != m.at<int32_t>(0x9f8bf0)) { // g_MessageUI_MessageReceiverID
            // Story_OnMessageExpired (0x5dd401)
            m.at<int32_t>(0xba24bc) = m.at<int32_t>(0x9dd468 + static_cast<uint32_t>(i) * 0x88); // g_StoryTrig_MessageID
            m.at<uint8_t>(0xba24af) = 1; // g_StoryTrig_MessageExpired
            update_story_state(game, true);
            // then the record i, whatever the pass left there; one message a call
            const int last = --m.at<int32_t>(0x9e09a8);
            for (int j = i; j < last; j++) {
                const uint32_t uj = static_cast<uint32_t>(j);
                std::memmove(&m.at<uint8_t>(0x9dd468 + uj * 0x88), &m.at<uint8_t>(0x9dd468 + (uj + 1) * 0x88), 0x88);
                std::memmove(&m.at<uint8_t>(0x9f3d28 + uj * 0x54), &m.at<uint8_t>(0x9f3d28 + (uj + 1) * 0x54), 0x54);
                m.at<int32_t>(0x9f601c + uj * 4) = m.at<int32_t>(0x9f601c + (uj + 1) * 4); // g_StoryMsg_SenderEmpire
            }
            return;
        }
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

void story_on_diplomacy_answer(Game& game, int id, int empire)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba4248) = id;     // g_StoryTrig_DiploAnswerID
    m.at<int32_t>(0xba2478) = empire; // g_StoryTrig_DiploAnswerEmpire
    m.at<int32_t>(0xba2498) = 0;      // g_StoryTrig_DiploAnswerExtra_AlwaysZero
    m.at<uint8_t>(0xba24b5) = 1;      // g_StoryTrig_DiplomacyAnswer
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
    auto& viewed = game.story_lists.viewed;
    for (const auto& [id, v] : viewed)
        if (id == message)
            return; // Mission_Log "Megnezes failed (double): %d"
    // (Mission_Log "Megnezes: %d")
    m.at<int32_t>(0xba24bc) = message;
    m.at<uint8_t>(0xba24b1) = 1; // g_StoryTrig_MessageViewed
    push_pair(game, viewed, message, 0, 0xb83608, 0xb83600, 0xb83604); // g_StoryMsg_Viewed*
    update_story_state(game, true);
}

int story_timer_days_left(Game& game, int32_t id)
{
    return story_timer_days_left_(game.mem, id);
}

} // namespace ig2
