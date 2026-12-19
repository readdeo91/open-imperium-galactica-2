// The story scripts of UpdateStoryState's pass (0x63c1c0), translated from the asm
// one by one. Each script starts with "is story N running" (Story_IsRunning(N, 1),
// which makes N g_CurrentMissionID); a running story whose script is not ported
// stops the game.
#include "core/story.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"

#include <stdexcept>
#include <string>

namespace ig2 {

namespace {

[[noreturn]] void not_ported(int story, const char* what)
{
    throw std::logic_error("story " + std::to_string(story) + ": " + what + " (not ported)");
}

// the trigger flags (g_StoryTrig_*)
bool trig(const Memory& m, uint32_t addr)
{
    return m.at<uint8_t>(addr) != 0;
}
constexpr uint32_t kTrigSpaceBattleEnded = 0xba24ab;
constexpr uint32_t kTrigTimer = 0xba24ad;
constexpr uint32_t kTrigMissionEnded = 0xba24b4;
constexpr uint32_t kTrigSpaceBattleStarted = 0xba24a9;
constexpr uint32_t kTrigMessageAnswered = 0xba24ae;
constexpr uint32_t kTrigMessageExpired = 0xba24af;
constexpr uint32_t kTrigDaily = 0xba24b8;

// g_StoryTrig_TimerExpired for timer id
bool timer_expired(const Memory& m, int32_t id)
{
    return trig(m, kTrigTimer) && m.at<int32_t>(0xb97a40) == id; // g_StoryTrig_TimerID
}

int32_t race(const Memory& m)
{
    return m.at<int32_t>(0x712664); // g_SelectedRaceIndex (1-based)
}

int32_t player(const Memory& m)
{
    return m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
}

// Story_SpaceBattleEnded_Empire (0x6420e0): which side (1..3) of the battle that just
// ended was the empire's; 0 for none or no battle
int space_battle_ended_empire(const Memory& m, int32_t empire)
{
    if (!trig(m, kTrigSpaceBattleEnded))
        return 0;
    const uint32_t o = m.at<uint32_t>(0xba426c); // g_StoryActiveObjectPtr
    if (m.at<int32_t>(o + 0x18) == empire)
        return 1;
    if (m.at<int32_t>(o + 0x48) == empire)
        return 2;
    if (m.at<int32_t>(0xba1378) > 2 && m.at<int32_t>(o + 0x78) == empire) // g_StoryActiveObjectType
        return 3;
    return 0;
}

// 118 (0x5ece35): a space battle the player won against empire 9 (with 0x12e
// running, once per story var 0xbcd)
void script_118(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x49d, 0);
        story_set_var(m, 0x49e, 0);
    }
    if (space_battle_ended_empire(m, player(m)) == 0 || space_battle_ended_empire(m, 9) == 0 ||
        m.at<int32_t>(0x96e320) != player(m)) // g_SpaceBattle_Winner
        return;
    const int side = space_battle_ended_empire(m, 9);
    const uint32_t rec = m.at<uint32_t>(0xba426c) + static_cast<uint32_t>(side - 1) * 0x30;
    bool same = false;
    if (story_is_running(game, 0x12e, false) && story_get_var(m, 0xbcd) == m.at<int32_t>(rec + 0x24))
        same = true;
    if (m.at<int32_t>(rec + 0x24) < 10000 || m.at<int32_t>(rec + 0x24) > 11000 || same)
        return;
    int32_t a = story_get_var(m, 0x49d);
    int32_t b = story_get_var(m, 0x49e);
    story_set_var(m, 0x49d, ++a);
    if (a == 5) {
        not_ported(118, "Story_NewMessage(0x4a7)");
    }
    if (game.rng.draw(5, 1, 3) != 1) // (line 0x401)
        return;
    story_set_var(m, 0x49e, ++b);
    not_ported(118, "Story_NewMessage(0x49d), SetEventParameter and the money");
}

// g_StoryTrig_MessageAnswered for message id with the answer
bool answered(const Memory& m, int32_t id, int32_t answer)
{
    return trig(m, kTrigMessageAnswered) && m.at<int32_t>(0xba24bc) == id && m.at<int32_t>(0xb835f0) == answer;
}

// g_StoryTrig_MessageExpired for message id (0: any)
bool expired(const Memory& m, int32_t id)
{
    return trig(m, kTrigMessageExpired) && (id == 0 || m.at<int32_t>(0xba24bc) == id);
}

// AddEmpireMoney_Logged(player, -1, amount, file, line) (the scripts' "-1 > 0 ?
// -1 : player" is always the player)
void player_money(Game& game, double amount)
{
    add_empire_money(game, player(game.mem), -1, amount);
}

// 179 (0x5fca4c), story 0xb3: an offer of a fleet for 17,000 a year (message 0x6ff,
// when the player has researched item 78 and has the firepower), then a yearly
// payment (0x700)
void script_179(Game& game)
{
    auto& m = game.mem;
    constexpr int32_t kPrice = 0x4268;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x6ff, 0);
        story_set_var(m, 0x706, 0);
        story_start_timer(game, 0x707, 1);
        story_add_end_action(game, 10, 0x700, 0xb3);
    }
    if (timer_expired(m, 0x707)) {
        if (m.at<uint8_t>(0x988195 + static_cast<uint32_t>(player(m))) == 5) // g_Item_EmpireStatus (item 78)
            not_ported(179, "Story_PlayerFleetFirepower");
        story_start_timer(game, 0x707, game.rng.draw(5, 490, 1200)); // (line 0x14e3)
    }
    if (answered(m, 0x6ff, 2))
        not_ported(179, "the fleet bought (Story_NewFleet, Story_ResolveFleet, Fleet_SetOrder)");
    if (answered(m, 0x6ff, 3))
        story_win_mission(game, 0, true);
    if (answered(m, 0x6ff, 4) || expired(m, 0x6ff))
        not_ported(179, "SetEventStatus, Story_NewFleet");
    if (timer_expired(m, 0x6ff))
        not_ported(179, "Story_FindDesignInFleets");
    if (answered(m, 0x700, 2) || answered(m, 0x700, 4)) {
        if (answered(m, 0x700, 4))
            story_set_var(m, 0x706, 1);
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
    }
    bool done = false;
    if (answered(m, 0x700, 3) || expired(m, 0x700)) {
        done = true;
        story_win_mission(game, 0, true);
    }
    if (trig(m, kTrigSpaceBattleStarted) && story_get_var(m, 0x6ff) != 0)
        not_ported(179, "Story_FindDesignInFleets (a space battle)");
    if (story_is_special_event(game, 0x19, 0, 0, 0)) {
        const uint32_t owner = m.at<uint8_t>(m.at<uint32_t>(0x999b70) + static_cast<uint32_t>(m.at<int32_t>(0xba4234)) * 0x80 + 0x15);
        const uint32_t designs = m.at<uint32_t>(0x990a00 + owner * 4); // g_EmpireUnitDesigns
        if (m.at<int32_t>(designs + static_cast<uint32_t>(m.at<int32_t>(0xba4238)) * 0x84 + 0x80) / 10 == 0xb3) {
            done = true;
            story_win_mission(game, 0, true);
        }
    }
    if (done)
        not_ported(179, "GetStoryValue, SuccessMissionObjective");
}

// 181 (0x5fdc08), story 0xb5: the same kind of offer as 179 (message 0x713, item at
// 0x983731 researched), 25,000 a year (0x714); 0x716 the refusal's diplomacy
void script_181(Game& game)
{
    auto& m = game.mem;
    constexpr int32_t kPrice = 0x61a8;
    if (story_just_started(game, 0)) {
        story_set_var(m, 0x71b, 0);
        story_set_var(m, 0x71a, 0);
        story_add_end_action(game, 10, 0x714, 0xb5);
        story_start_timer(game, 0x71b, 1);
    }
    if (timer_expired(m, 0x71b)) {
        if (m.at<uint8_t>(0x983731 + static_cast<uint32_t>(player(m))) == 5) // g_Item_EmpireStatus
            not_ported(181, "GetEmpireMoney, Story_PlayerFleetFirepower");
        story_start_timer(game, 0x71b, 0x23a);
    }
    if (answered(m, 0x713, 2) || answered(m, 0x713, 5))
        not_ported(181, "the fleet bought (Story_NewFleet, Fleet_SetOrder)");
    if (answered(m, 0x713, 4) || answered(m, 0x713, 6) || expired(m, 0x713))
        story_win_mission(game, 0, true);
    // Story_SpaceBattleEnded_StoryFleet(0): any space battle's end
    if ((trig(m, kTrigSpaceBattleEnded) || trig(m, kTrigDaily)) && story_get_var(m, 0x71b) != 0)
        not_ported(181, "Story_FindDesignInFleets");
    if (timer_expired(m, 0x713))
        not_ported(181, "Story_FindDesignInFleets (the yearly payment)");
    if (answered(m, 0x714, 2) || answered(m, 0x714, 4)) {
        if (answered(m, 0x714, 4))
            story_set_var(m, 0x71a, 1);
        player_money(game, -static_cast<double>(kPrice)); // (line 0xe01)
    }
    bool done = false;
    if (answered(m, 0x714, 3)) {
        done = true;
        story_timer_stop(game, 0x713);
        story_win_mission(game, 0, true);
    }
    if (expired(m, 0x714))
        not_ported(181, "Story_NewMessage(0x715)");
    if (answered(m, 0x716, 2) || expired(m, 0x716))
        not_ported(181, "SetDiplomaticState");
    if (answered(m, 0x716, 3)) {
        done = true;
        story_win_mission(game, 0, true);
    }
    if (trig(m, kTrigSpaceBattleStarted) && story_get_var(m, 0x71b) != 0)
        not_ported(181, "Story_FindDesignInFleets (a space battle)");
    if (story_is_special_event(game, 0x19, 0, 0, 0)) {
        const uint32_t owner = m.at<uint8_t>(m.at<uint32_t>(0x999b70) + static_cast<uint32_t>(m.at<int32_t>(0xba4234)) * 0x80 + 0x15);
        const uint32_t designs = m.at<uint32_t>(0x990a00 + owner * 4); // g_EmpireUnitDesigns
        if (m.at<int32_t>(designs + static_cast<uint32_t>(m.at<int32_t>(0xba4238)) * 0x84 + 0x80) / 10 == 0xb5) {
            done = true;
            story_win_mission(game, 0, true);
        }
    }
    if (done)
        not_ported(181, "GetStoryValue, SuccessMissionObjective");
}

// 199 (0x603dd4): special event 0x18 for the player: a video (not the first race);
// the third ends the story
void script_199(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0))
        story_set_var(m, 0x7c7, 0);
    if (!story_is_special_event(game, 0x18, player(m), 0, 0))
        return;
    const int32_t v = story_get_var(m, 0x7c7);
    if (race(m) != 1)
        not_ported(199, "PlayVideo (story text 6, 0x7c7)");
    if (v == 3)
        story_win_mission(game, 0, true);
}

// 242 (0x603f04), story 0xf2: every 1800..2880 days (timer 0x975) an offer of one of
// nine designs (0x712568, 0x1c bytes each) the player's research and firepower allow
void script_242(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0))
        story_start_timer(game, 0x975, game.rng.draw(5, 1800, 2880)); // (line 0x1b8a)
    if (timer_expired(m, 0x975))
        not_ported(242, "the design offer (Story_PlayerFleetFirepower, RandomPick_Offer, Story_NewMessage)");
    if (answered(m, 0x975, 2))
        not_ported(242, "the design bought");
    if (trig(m, kTrigTimer)) { // any timer: a bought design's yearly payment
        const int32_t id = m.at<int32_t>(0xb97a40);
        int k = -1;
        for (int i = 0; i < 9; i++)
            if (m.at<int32_t>(0x712568 + static_cast<uint32_t>(i) * 0x1c) == id && story_get_var(m, id) == 1)
                k = i;
        if (k >= 0)
            not_ported(242, "Story_FindDesignInFleets (a design's payment)");
    }
    if (trig(m, kTrigSpaceBattleStarted))
        for (int i = 0; i < 9; i++)
            if (story_get_var(m, m.at<int32_t>(0x712568 + static_cast<uint32_t>(i) * 0x1c)) == 1)
                not_ported(242, "Story_FindDesignInFleets (a space battle)");
    if (story_is_special_event(game, 0x19, 0, 0, 0)) {
        const uint32_t owner = m.at<uint8_t>(m.at<uint32_t>(0x999b70) + static_cast<uint32_t>(m.at<int32_t>(0xba4234)) * 0x80 + 0x15);
        const uint32_t designs = m.at<uint32_t>(0x990a00 + owner * 4);
        const int32_t v = m.at<int32_t>(designs + static_cast<uint32_t>(m.at<int32_t>(0xba4238)) * 0x84 + 0x80);
        for (int i = 0; i < 9; i++)
            if (m.at<int32_t>(0x712568 + static_cast<uint32_t>(i) * 0x1c) == v)
                not_ported(242, "Story_GetOrAddRaceDesign, Fleet_RemoveUnit (a design destroyed)");
    }
}

// 400 (inline in UpdateStoryState at 0x63c260): the campaign's own story. At its start
// the race's first stories and timers; then timer 0xfa2 starts the race's fable,
// 0xfa3 a random story of the race's empires (every 600..900 days).
void script_400(Game& game)
{
    auto& m = game.mem;
    const int32_t r = race(m);
    if (story_just_started(game, 0)) {
        if (r != 3)
            story_start(game, 0x76, false);
        story_start(game, 0x8e, false);
        story_start(game, 0xc7, false);
        if (r == 2)
            story_start(game, 0x361, false);
        if (r == 3)
            story_start(game, 0x345, false);
        const uint32_t pool = 0x7124ec + static_cast<uint32_t>(r - 1) * 0x28; // count, picks, ids
        for (int i = 0; i < m.at<int32_t>(pool + 4); i++) {
            int seen = 0, chosen = 0;
            for (int k = 2; k <= m.at<int32_t>(pool) + 1; k++) {
                const int32_t id = m.at<int32_t>(pool + static_cast<uint32_t>(k) * 4);
                if (story_is_running(game, id, false))
                    continue;
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    chosen = k;
            }
            if (chosen != 0)
                story_start(game, m.at<int32_t>(pool + static_cast<uint32_t>(chosen) * 4), false);
        }
        if (r == 3) {
            story_start_timer(game, 0xfa1, game.rng.draw(5, 300, 450)); // (line 0x17d0)
        } else {
            story_start(game, 0x191, false);
            story_start(game, 0xf2, false);
        }
        if (r == 3 && story_get_var(m, 0xfa1) == 1)
            story_start(game, 0x34a, false);
    }
    const bool won_401 = trig(m, kTrigMissionEnded) && m.at<int32_t>(0xba4254) == 0x191 && m.at<int32_t>(0xb84fa8) == 1;
    if (won_401 || timer_expired(m, 0xfa1)) {
        story_start_timer(game, 0xfa2, game.rng.draw(5, 120, 180)); // (line 0x17dc)
        story_start_timer(game, 0xfa3, game.rng.draw(5, 600, 650)); // (line 0x17dd)
    }
    if (timer_expired(m, 0xfa2)) {
        const uint32_t fables = 0x712104 + static_cast<uint32_t>(r - 1) * 0x28; // count, ids
        int32_t v = story_get_var(m, 0xfa1);
        if (v == 0)
            v = game.rng.draw(5, 1, m.at<int32_t>(fables)); // (line 0x17e6; LogCheckError)
        const int32_t id = m.at<int32_t>(fables + static_cast<uint32_t>(v) * 4);
        story_start(game, id, false);
        game.registry.write("Fable " + std::to_string(r), std::to_string(v)); // Story_GetFableKey, WriteConfigInt
    }
    if (timer_expired(m, 0xfa3)) {
        // the empires' story lists (0x8c bytes each, count then ids): counted once
        if (m.at<int32_t>(0x7121f4) < 0)
            for (uint32_t e = 0; e < 5; e++) {
                int j = 0;
                while (m.at<int32_t>(0x7121f8 + e * 0x8c + static_cast<uint32_t>(j) * 4) != 0)
                    j++;
                m.at<int32_t>(0x7121f4 + e * 0x8c) = j;
            }
        int seen = 0;
        int32_t chosen = 0;
        const uint32_t lists = 0x7124b0 + static_cast<uint32_t>(r - 1) * 0x14; // count, list numbers
        for (int i = 1; i <= m.at<int32_t>(lists); i++) {
            const uint32_t e = static_cast<uint32_t>(m.at<int32_t>(lists + static_cast<uint32_t>(i) * 4));
            for (int j = 1; j <= m.at<int32_t>(0x7121f4 + e * 0x8c); j++) {
                const int32_t id = m.at<int32_t>(0x7121f4 + e * 0x8c + static_cast<uint32_t>(j) * 4);
                if (id <= 0)
                    continue;
                seen++;
                if (game.rng.draw(5, 1, seen) <= 1)
                    chosen = id;
            }
        }
        if (chosen > 0 && !story_in_history(game, chosen))
            story_start(game, chosen, false);
        story_start_timer(game, 0xfa3, game.rng.draw(5, 600, 900)); // (line 0x1820)
    }
}

// 401 (0x63cca3): every 220..280 days (timer 0xfab) one of the race's next stories,
// four times; the third also gives the rivals fleets (difficulty 2 and up)
void script_401(Game& game)
{
    auto& m = game.mem;
    if (story_just_started(game, 0)) {
        story_start_timer(game, 0xfab, game.rng.draw(5, 220, 280)); // (line 0x1830)
        story_set_var(m, 0xfab, 0);
    }
    if (!timer_expired(m, 0xfab))
        return;
    const int32_t v = story_get_var(m, 0xfab);
    story_set_var(m, 0xfab, v + 1);
    const int32_t difficulty = m.at<int32_t>(0x712668);
    if (v == 2 && difficulty >= 2)
        not_ported(401, "Story_GiveRivalsFleets");
    if (v >= 4) {
        story_win_mission(game, 0, true);
        return;
    }
    const int32_t group = m.at<int32_t>(0x7120e4 + static_cast<uint32_t>(race(m) - 1) * 0x10 + static_cast<uint32_t>(v) * 4);
    const uint32_t pool = 0x711ff4 + static_cast<uint32_t>(group) * 0x28; // count, ids
    int32_t id = 0;
    for (bool ok = false; !ok;) {
        ok = true;
        const int k = game.rng.draw(5, 1, m.at<int32_t>(pool)); // (line 0x184a)
        id = m.at<int32_t>(pool + static_cast<uint32_t>(k) * 4);
        if (id == 9) { // only with another living empire the player has met
            int e = 1;
            for (;; e++) {
                if (e <= 8 && e == player(m))
                    continue;
                if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
                    continue;
                if (!m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player(m)) * 0x13 + static_cast<uint32_t>(e)))
                    continue;
                break;
            }
            if (e > 8)
                ok = false;
        }
    }
    story_set_var(m, 0xfac, id);
    story_start(game, id, false);
    story_start_timer(game, 0xfab, story_get_value(game, group + 1));
}

using Script = void (*)(Game&);
struct Entry {
    int32_t id;
    Script run;
};

// the scripts in the order the pass runs them: the modules (Begin, Rnd, Brnd, Fable,
// Scen, Line, Elem; skipped in a network game), Net, then UpdateStoryState's own
constexpr Entry kModules[] = {
    {118, script_118}, {179, script_179}, {181, script_181}, {199, script_199}, {242, script_242},
};
constexpr Entry kOwn[] = {{400, script_400}, {401, script_401}};

} // namespace

void story_run_scripts(Game& game)
{
    auto& m = game.mem;
    for (const auto& list : game.story_lists.missions)
        for (const auto& [id, flag] : list) {
            bool known = false;
            for (const auto& e : kModules)
                known = known || e.id == id;
            for (const auto& e : kOwn)
                known = known || e.id == id;
            if (!known)
                throw std::logic_error("UpdateStoryState: story " + std::to_string(id) +
                                       " is running (its script is not ported)");
        }
    if (m.at<uint8_t>(0x99c582) == 0) // not a network game
        for (const auto& e : kModules)
            if (story_is_running(game, e.id, true))
                e.run(game);
    for (const auto& e : kOwn)
        if (story_is_running(game, e.id, true))
            e.run(game);
}

} // namespace ig2
