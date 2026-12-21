#include "core/notify.h"
#include "core/battles.h"
#include "core/spacewar.h"
#include "core/story.h"
#include "core/colonies.h"
#include "core/story_lib.h"

#include "core/ai_daily.h"
#include "core/diplomacy.h"
#include "core/espionage.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/grwar.h"
#include "core/planets.h"
#include "core/session.h"

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace ig2 {

// StoryFlag_Get (0x5d930a): the value of story flag `id` (0 when there is none, and
// g_Story_LookupFailed says which).
uint8_t story_flag_get(Game& game, int id)
{
    auto& m = game.mem;
    int i = 1;
    while (i <= m.at<int32_t>(0xba33f0) && m.at<int32_t>(0xb83610 + static_cast<uint32_t>(i) * 8) != id) // g_StoryFlag_Count, _ID
        i++;
    if (i > m.at<int32_t>(0xba33f0))
        i = 0;
    m.at<int32_t>(0xba24c0) = i < 1; // g_Story_LookupFailed
    return i < 1 ? 0 : m.at<uint8_t>(0xb83614 + static_cast<uint32_t>(i) * 8); // g_StoryFlag_Value
}

namespace {

template <class T> T& field(uint8_t* rec, int off) { return *reinterpret_cast<T*>(rec + off); }

constexpr uint32_t kTankStacks = 0x999fa0; // 8 bytes: +0 holder short, +2 design short, +4 count
constexpr uint32_t kReport0 = 0xb800a8;    // g_SpaceBattle_Report0: two 0x30-byte records
constexpr uint32_t kOrbitUnits = 0x96f61e; // g_Planet_OrbitUnits: short [planet * 0xc4 + i], i from 1
constexpr uint32_t kOrbitCount = 0x96f634; // g_Planet_OrbitCount: int at planet * 0x188

uint8_t planet_owner(Game& game, int p)
{
    return game.mem.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20);
}

// Story_OnSpaceBattleStart (0x5dc5a9): clears the story's battle switches and
// bonuses, then (outside two campaign set-ups) sets g_StoryTrig_SpaceBattleStarted
// for UpdateStoryState. The set-ups are story 0x6c's, by its flag 0x439: when set and
// its fleet 0x43a attacks its fleet 0x439, no battle, both stop and the pass after the
// movement sees the arrival; when clear, the player attacking 0x43a has 0x439 with them.
void story_on_space_battle_start(Game& game)
{
    auto& m = game.mem;
    for (uint32_t a : {0xba33f4u, 0xba4274u, 0xba1420u, 0xba142cu, 0xba1430u, 0xba1414u, 0xba141cu})
        m.at<int32_t>(a) = 0;
    for (uint32_t i = 1; i <= 18; i++) {
        m.at<int32_t>(0xba42d8 + i * 4) = 0;
        m.at<int32_t>(0xba4324 + i * 4) = 0;
    }
    m.at<int32_t>(0xba4370) = 0; // g_IsTutorialSpaceBattle
    const auto story_id = [&](uint32_t slot) { return field<int16_t>(game.fleet(m.at<int16_t>(slot)), 0x16); };
    if (story_flag_get(game, 0x439) && story_id(0x98296e) == 0x43a && story_id(0x982974) == 0x439) {
        fleet_stop(game, story_resolve_fleet(game, 0x439, 0));
        fleet_stop(game, story_resolve_fleet(game, 0x43a, 0));
        m.at<int32_t>(0xba4250) = 0x43a;                                // g_StoryTrig_ArrivedFleetStoryID
        m.at<int32_t>(0xba33fc) = story_resolve_fleet(game, 0x43a, 0); // g_StoryTrig_ArrivedFleet
        m.at<int32_t>(0xb986c8) = story_resolve_fleet(game, 0x439, 0); // g_StoryTrig_ArrivedTarget
        m.at<int32_t>(0xb84fb0) = 2;                                    // g_StoryTrig_ArrivedMoveMode
        m.at<uint8_t>(0xba24a8) = 1;                                    // g_StoryTrig_FleetArrived
        m.at<int32_t>(0xba33f4) = 1;                                    // g_StoryBattle_Skip
        return;
    }
    if (story_is_running(game, 0x6c, true) && story_flag_is_clear(game, 0x439) &&
        game.fleet(m.at<int16_t>(0x98296e))[0x15] == m.at<int32_t>(0x6d2c68) && story_id(0x982974) == 0x43a) {
        const int f = story_resolve_fleet(game, 0x439, 0);
        if (f != 0) {
            add_fleet_to_space_war(game, f);
            m.at<int32_t>(0xba42fc) = 1; // g_StoryBattle_FleetAdded_Unused
            m.at<int32_t>(0xba142c) = 1; // g_StoryBattle_NoEnemyTactics
            m.at<int32_t>(0xba1430) = 1; // g_StoryBattle_NoPlayerRetreat
        }
        return;
    }
    m.at<uint8_t>(0xba24a9) = 1; // g_StoryTrig_SpaceBattleStarted
    update_story_state(game, true);
}

// SpaceBattle_RevealFleetTech (0x5be6c0): each major empire in the battle learns the
// items (main item +0x48 and the equipment list +0x4c/+0x51) of the other fleets'
// ships and fighters (tank stacks of design kind 1): g_Empire_ResearchKnowledge
// [item][seen by][owner].
void space_battle_reveal_fleet_tech(Game& game)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(0x98fd58); // g_SpaceBattle_FleetCount
    const auto slot = [&](int i) { return m.at<int16_t>(0x98296e + static_cast<uint32_t>(i) * 6); };
    const auto learn = [&](int owner, int seer, const uint8_t* d) {
        int32_t item = 0, count = 0;
        std::memcpy(&item, d + 0x48, 4);
        std::memcpy(&count, d + 0x4c, 4);
        const auto mark = [&](uint32_t it) {
            m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(owner) + static_cast<uint32_t>(seer) * 9 + it * 0x114) = 1;
        };
        mark(static_cast<uint32_t>(item));
        for (int k = 0; k < count; k++)
            mark(d[0x51 + k]);
    };
    for (int i = 0; i < n; i++) {
        const int f = slot(i);
        for (int j = 0; j < n; j++) {
            if (f <= 0)
                continue;
            const int owner = game.fleet(f)[0x15];
            const int seer = game.fleet(slot(j))[0x15];
            if (owner >= 9 || seer >= 9)
                continue;
            for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
                const uint8_t* U = game.fleet_unit(u);
                int16_t fl = 0, design = 0;
                std::memcpy(&fl, U, 2);
                std::memcpy(&design, U + 2, 2);
                if (fl == f && design != 0x7fff)
                    learn(owner, seer, game.design(owner, design));
            }
            for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) { // g_TankStackCount
                const uint32_t S = kTankStacks + static_cast<uint32_t>(s) * 8;
                const int16_t design = m.at<int16_t>(S + 2);
                if (m.at<int16_t>(S) != f || design == 0x7fff)
                    continue;
                const uint8_t* d = game.design(owner, design);
                if (field<int16_t>(const_cast<uint8_t*>(d), 0x16) == 1)
                    learn(owner, seer, d);
            }
        }
    }
}

// One unit of the automatic battle: its slot (ship, tank stack, orbit place or
// building), firepower, hit points (defence * 30) and type (1 ship, 2 fighter,
// 3 orbit unit, 4 planetary gun).
struct Unit {
    int32_t index = 0, fp = 0, hp = 0, type = 0;
};

bool cannot_hit(int shooter, int target) { return (shooter == 4 && target == 2) || (shooter == 2 && target == 4); }

// Invasion_RevealTankTech (0x522ac0)(fleet, planet): between two major empires,
// the planet's owner learns the items of the fleet's tanks (design kind 2), the
// invader those of the planet's tanks and its buildings.
void invasion_reveal_tank_tech(Game& game, int fleet, int planet)
{
    auto& m = game.mem;
    const uint32_t defender = planet_owner(game, planet);
    const uint32_t attacker = game.fleet(fleet)[0x15];
    if (defender >= 9 || attacker >= 9)
        return;
    const auto learn = [&](uint32_t owner, uint32_t seer, const uint8_t* d) {
        int32_t item = 0, count = 0;
        std::memcpy(&item, d + 0x48, 4);
        std::memcpy(&count, d + 0x4c, 4);
        m.at<uint8_t>(0x982df8 + owner + seer * 9 + static_cast<uint32_t>(item) * 0x114) = 1;
        for (int k = 0; k < count; k++)
            m.at<uint8_t>(0x982df8 + owner + seer * 9 + static_cast<uint32_t>(d[0x51 + k]) * 0x114) = 1;
    };
    const auto stacks = [&](int holder, uint32_t owner, uint32_t seer) {
        for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) {
            const uint32_t S = kTankStacks + static_cast<uint32_t>(s) * 8;
            const int16_t design = m.at<int16_t>(S + 2);
            if (m.at<int16_t>(S) != holder || design == 0x7fff)
                continue;
            const uint8_t* d = game.design(static_cast<int>(owner), design);
            int16_t kind = 0;
            std::memcpy(&kind, d + 0x16, 2);
            if (kind == 2)
                learn(owner, seer, d);
        }
    };
    if (m.at<int32_t>(0x96df60) > 0) {
        stacks(fleet, attacker, defender);
        stacks(-planet, defender, attacker);
    }
    const auto& buildings = game.buildings.at(static_cast<std::size_t>(planet));
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const int type = buildings.at(static_cast<std::size_t>(i)).type();
        if (type != 0)
            m.at<uint8_t>(0x982df8 + m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24) * 0x114u + attacker * 9 + defender) = 1;
    }
}

// Story_CheckForcedGroundBattle (0x5dcf0e): missions 0x328, 0x32e and 0x338 force a
// played ground battle on their planets.
void story_check_forced_ground_battle(Game& game, int planet)
{
    auto& m = game.mem;
    m.at<int32_t>(0xb84fac) = 0; // g_Story_GroundBattleMustPlay
    if (story_is_running(game, 0x328, true) && story_resolve_planet(game, 0x1f90, 0) == planet)
        m.at<int32_t>(0xb84fac) = 1;
    if (story_is_running(game, 0x32e, true) && story_resolve_planet(game, 0x1fcc, 0) == planet)
        m.at<int32_t>(0xb84fac) = 1;
    if (story_is_running(game, 0x338, true) && story_resolve_planet(game, 0x2031, 0) == planet &&
        story_get_var(m, 0x2034) == 0)
        m.at<int32_t>(0xb84fac) = 1;
}

// Story_OnGroundBattleStart (0x5dd160) / Story_OnGroundBattleEnd (0x5dd260): the
// story's ground battle triggers.
void story_ground_battle_fleet(Game& game, int fleet)
{
    auto& m = game.mem;
    uint8_t* F = game.fleet(fleet);
    if (fleet == 0 || F[0x15] == 0xff) {
        m.at<int32_t>(0xba4228) = 0; // g_ScriptEventSubID
        m.at<int32_t>(0xb84fb4) = 0; // g_StoryTrig_GroundFleetOwner
    } else {
        m.at<int32_t>(0xba4228) = field<int16_t>(F, 0x16);
        m.at<int32_t>(0xb84fb4) = F[0x15];
    }
}

void story_on_ground_battle_start(Game& game, int fleet, int planet)
{
    auto& m = game.mem;
    if (m.at<int32_t>(0xba13ec) != 0) // g_Story_SkipGroundBattleStart_NeverSet
        return;
    m.at<int32_t>(0xb85924) = fleet == 0 || game.fleet(fleet)[0x15] == 0xff ? 0 : fleet; // g_StoryTrig_GroundFleet
    story_ground_battle_fleet(game, fleet);
    m.at<int32_t>(0xba148c) = planet_owner(game, planet); // g_StoryTrig_GroundOwnerAtStart
    m.at<int32_t>(0xba13d8) = 0;                         // g_Temp_SelectedID_or_InvalidID
    m.at<int32_t>(0xb84f90) = planet;                    // g_StoryTrig_GroundPlanet
    m.at<int32_t>(0xba1380) = 0;
    m.at<int32_t>(0xb84fac) = 0;
    m.at<uint8_t>(0xba24aa) = 1; // g_StoryTrig_GroundBattleStarted
    update_story_state(game, true);
}

} // namespace

void story_on_ground_battle_end(Game& game, int fleet, int planet, bool attacker_won)
{
    auto& m = game.mem;
    m.at<int32_t>(0xb85924) = fleet;
    story_ground_battle_fleet(game, fleet);
    m.at<int32_t>(0xb84f90) = planet;
    m.at<int32_t>(0xba138c) = planet_owner(game, planet); // g_StoryTrig_GroundOwnerAtEnd
    m.at<uint8_t>(0xba24ac) = 1;                          // g_StoryTrig_GroundBattleEnded
    m.at<uint8_t>(0xba424c) = attacker_won;
    m.at<uint8_t>(0xb835f8) = !attacker_won;
    m.at<int32_t>(0xba1420) = 0; // g_StoryBattle_NoWarDeclaration
}

void start_planet_invasion(Game& game, int fleet, int planet)
{
    auto& m = game.mem;
    if (field<int32_t>(game.fleet(fleet), 0x5c) < 1)
        return;
    if (planet_has_info_tag(game, planet, -8620)) {
        // Invasion_FleetLostAtShield (0x5d3c96): the fleet is lost; the first time the
        // message 0x21b0. (Its parameter gets the message's id for an index, over the
        // limit of 5, so the planet's name never shows: a bug, kept.)
        fleet_delete(game, fleet);
        if (story_get_var(m, 0x21ae) == 0) {
            story_set_var(m, 0x21ae, 1);
            story_new_message(game, 0x21b0, 0);
            story_set_message_param(game, 0x21b0, planet_name(game, story_resolve_planet(game, 0x21ae, 0)));
        }
        return;
    }
    invasion_reveal_tank_tech(game, fleet, planet);
    const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    // an overrun: (hull + 0.1) / (fortress + tank strength + 0.1) above 5 (the switch
    // read is g_Debug_AutoSpaceBattles, not the ground one)
    const int32_t defence = m.at<int32_t>(0x99c10c + static_cast<uint32_t>(planet) * 4) + m.at<int32_t>(rec + 0x5c);
    const float r = static_cast<float>((static_cast<double>(field<int32_t>(game.fleet(fleet), 0x68)) + 0.1) /
                                       (static_cast<double>(defence) + 0.1));
    const bool overrun = m.at<int32_t>(0x9a3014) == 0 && r > 5.0f && m.at<int32_t>(0x9a3008) == 0;
    story_check_forced_ground_battle(game, planet);
    const auto human = [&](int e) { return m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 1; };
    const int attacker = game.fleet(fleet)[0x15];
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    bool simulated = ((m.at<int32_t>(0x9a300c) != 0 || overrun) && m.at<int32_t>(0xb84fac) == 0) ||
                     (!human(attacker) && !human(planet_owner(game, planet))) || net;
    if (net) {
        const int manual = m.at<int32_t>(0x999b74);
        simulated = !((manual == 0 || manual == 2) && human(attacker) && human(planet_owner(game, planet)));
    }
    grwar_initialize_invasion_effect(game, fleet, planet, simulated);
    story_on_ground_battle_start(game, fleet, planet);
    if (m.at<int32_t>(0xba1420) == 0 || net)
        diplomacy_declare_war(game, attacker, planet_owner(game, planet), false, 0); // then Battle_NoOp
    m.at<int32_t>(0xba1420) = 0;
    if (!simulated) {
        if (net)
            m.at<int32_t>(0x99ec70) = 1; // g_Net_GroundBattleActive
        m.at<int32_t>(0x99ec74) = planet; // g_Empire_TargetPlanetID
        grwar_start_battle(game, planet);
        update_global_combat_status(game);
        return;
    }
    simulate_ground_battle(game, planet);
    const bool won = field<int32_t>(game.fleet(fleet), 0x5c) > 0;
    story_on_ground_battle_end(game, fleet, planet, won);
    const int player = m.at<int32_t>(0x6d2c68);
    // the result to the player (the owner is the one before the planet changes hands)
    const std::string name = planet_name(game, planet);
    if (overrun) {
        if (!won) {
            if (planet_owner(game, planet) == player)
                add_game_message(game, 0x18, name, true, false);
            if (attacker == player)
                add_game_message(game, 0x19, name, true, false);
        } else {
            if (planet_owner(game, planet) == player)
                add_game_message(game, 0x17, name, true, false);
            if (attacker == player)
                add_game_message(game, 0x16, name, true, false);
        }
    } else if (won) {
        if (planet_owner(game, planet) == player)
            add_game_message(game, 0xb, name, true, false);
        if (attacker == player && planet != m.at<int32_t>(0xba13d8)) // g_Temp_SelectedID_or_InvalidID
            add_game_message(game, 0xc, name, true, false);
    }
    if (won) {
        planet_change_owner(game, planet, attacker);
        m.at<int32_t>(0x962080 + static_cast<uint32_t>(attacker) * 4)++; // g_Empire_BattlesWon (from empire 1)
    }
    update_global_combat_status(game);
}

int simulate_space_battle(Game& game, int f1, int f2, int planet)
{
    auto& m = game.mem;
    uint8_t* F1 = game.fleet(f1);
    // the battle report (two records of 0x30: name, +0x18 empire, +0x1c result,
    // +0x20 fleet, +0x24 story id, +0x28 hull, +0x2c hull afterwards)
    const auto report = [&](int side, uint32_t off) -> int32_t& { return m.at<int32_t>(kReport0 + static_cast<uint32_t>(side) * 0x30 + off); };
    const auto copy_name = [&](int side, const char* name) {
        std::memcpy(m.ptr(kReport0 + static_cast<uint32_t>(side) * 0x30, static_cast<uint32_t>(std::strlen(name) + 1)), name, std::strlen(name) + 1);
    };
    report(0, 0x24) = field<int16_t>(F1, 0x16);
    report(0, 0x18) = F1[0x15];
    report(0, 0x20) = f1;
    report(0, 0x28) = field<int32_t>(F1, 0x6c);
    copy_name(0, reinterpret_cast<const char*>(F1));
    report(0, 0x1c) = 0;
    report(0, 0x2c) = 0;
    uint8_t* F2 = game.fleet(f2); // fleet 0's record when a planet is attacked
    if (f2 == 0) {
        report(1, 0x24) = 0;
        report(1, 0x28) = 0;
        report(1, 0x20) = 0;
        report(1, 0x18) = planet_owner(game, planet);
        copy_name(1, "");
    } else {
        report(1, 0x20) = f2;
        report(1, 0x24) = field<int16_t>(F2, 0x16);
        report(1, 0x18) = F2[0x15];
        report(1, 0x28) = field<int32_t>(F2, 0x6c);
        copy_name(1, reinterpret_cast<const char*>(F2));
    }
    const int32_t defence1 = field<int32_t>(F1, 0x60);
    int32_t defence2 = field<int32_t>(F2, 0x60);
    report(1, 0x1c) = 0;
    report(1, 0x2c) = 0;
    int owner[3] = {0, F1[0x15], F2[0x15]};
    if (f2 == 0) {
        defence2 = 0;
        owner[2] = planet_owner(game, planet);
    }
    game.rng.draw(7, 0, 100); // drawn and not used
    const int fleet_of[3] = {0, f1, f2};

    // the sides' unit counts: ships and fighters, the planet's orbit units and
    // working planetary guns on side 2
    int count[3] = {0, 0, 0};
    const auto design_of = [&](int side, int d) { return game.design(owner[side], d); };
    const auto unit_fleet = [&](int u) { int16_t v; std::memcpy(&v, game.fleet_unit(u), 2); return v; };
    const auto unit_design = [&](int u) { int16_t v; std::memcpy(&v, game.fleet_unit(u) + 2, 2); return v; };
    const auto stack = [&](int s) { return kTankStacks + static_cast<uint32_t>(s) * 8; };
    for (int side = 1; side <= 2; side++)
        for (int u = 1; u <= m.at<int32_t>(0x990004); u++)
            if (unit_design(u) != 0x7fff && unit_fleet(u) == fleet_of[side])
                count[side]++;
    for (int side = 1; side <= 2; side++)
        for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) {
            const int16_t d = m.at<int16_t>(stack(s) + 2);
            if (d != 0x7fff && m.at<int16_t>(stack(s)) == fleet_of[side] && field<int16_t>(design_of(side, d), 0x16) == 1)
                count[side] += m.at<int32_t>(stack(s) + 4);
        }
    auto& buildings = game.buildings.at(static_cast<std::size_t>(planet > 0 ? planet : 0));
    const auto working_gun = [&](int i) {
        const BuildingRecord& b = buildings.at(static_cast<std::size_t>(i));
        return b.get<int16_t>(8) == 0 && b.type() > 0x1b && b.type() < 0x20;
    };
    const uint32_t orbit_count = kOrbitCount + static_cast<uint32_t>(planet) * 0x188;
    if (planet > 0) {
        count[2] += m.at<int32_t>(orbit_count);
        for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++)
            if (working_gun(i))
                count[2]++;
    }
    std::vector<Unit> units[3] = {{}, std::vector<Unit>(static_cast<std::size_t>(count[1] + 1)),
                                  std::vector<Unit>(static_cast<std::size_t>(count[2] + 1))};
    int alive[3] = {0, 0, 0}, fighters[3] = {0, 0, 0}, guns[3] = {0, 0, 0};
    const auto add = [&](int side, int index, int32_t fp, int32_t hp, int type) {
        units[side].at(static_cast<std::size_t>(++alive[side])) = Unit{index, fp, hp, type};
    };
    for (int side = 1; side <= 2; side++)
        for (int u = 1; u <= m.at<int32_t>(0x990004); u++)
            if (unit_design(u) != 0x7fff && unit_fleet(u) == fleet_of[side]) {
                uint8_t* d = design_of(side, unit_design(u));
                add(side, u, field<int32_t>(d, 0x2c), field<int32_t>(d, 0x30) * 30, 1);
            }
    for (int side = 1; side <= 2; side++)
        for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) {
            const int16_t ds = m.at<int16_t>(stack(s) + 2);
            if (ds == 0x7fff || m.at<int16_t>(stack(s)) != fleet_of[side])
                continue;
            uint8_t* d = design_of(side, ds);
            if (field<int16_t>(d, 0x16) != 1)
                continue;
            for (int k = m.at<int32_t>(stack(s) + 4); k > 0; k--) {
                fighters[side]++;
                add(side, s, field<int32_t>(d, 0x2c), field<int32_t>(d, 0x30) * 30, 2);
            }
        }
    if (planet > 0) {
        for (int i = 1; i <= m.at<int32_t>(orbit_count); i++) {
            const int16_t ds = m.at<int16_t>(kOrbitUnits + static_cast<uint32_t>(planet * 0xc4 + i) * 2);
            uint8_t* d = design_of(2, ds); // the designs of side 2's owner
            add(2, i, field<int32_t>(d, 0x2c), field<int32_t>(d, 0x30) * 30, 3);
        }
        for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++)
            if (working_gun(i)) {
                guns[2]++;
                const uint32_t item = m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(buildings.at(static_cast<std::size_t>(i)).type()) * 0x24);
                add(2, i, m.at<int32_t>(0x6a18b4 + item * 4), m.at<int32_t>(0x982d58 + item * 0x114) * 30, 4); // g_Item_Firepower, g_Item_HullValue
            }
    }

    const int n1 = count[1], total = count[1] + count[2];
    int target[3] = {0, 0, 0};
    int ptr = game.rng.draw(7, 1, total);
    const auto firepower = [&] {
        int32_t sum = 0;
        for (int side = 1; side <= 2; side++)
            for (int i = 1; i <= count[side]; i++)
                sum += units[side][static_cast<std::size_t>(i)].fp;
        return sum;
    };
    int32_t all_fp = firepower();
    // stalemate: one side only fighters and the other only planetary guns
    bool stalemate = (alive[1] - fighters[1] <= 0 && alive[2] - guns[2] < 1) || (alive[2] - fighters[2] < 1 && alive[1] < 1);
    if (all_fp > 0 && alive[1] > 0) {
        while (alive[2] > 0 && all_fp > 0 && !stalemate) {
            // the next living unit after the pointer, in a circle through both sides
            int side = 1, idx = 0;
            do {
                ptr = ptr % total + 1;
                side = n1 < ptr ? 2 : 1;
                idx = side == 2 ? ptr - n1 : ptr;
            } while (units[side][static_cast<std::size_t>(idx)].hp < 1);
            const int enemy = 3 - side;
            const Unit shooter = units[side][static_cast<std::size_t>(idx)];
            std::vector<Unit>& them = units[enemy];
            int32_t fp = shooter.fp;
            do {
                int t = target[enemy];
                if (t == 0) {
                    // a new target: the r-th living enemy, the next ones if it cannot be hit
                    const int n = alive[enemy];
                    const int r = game.rng.draw(7, 1, n);
                    int k = r;
                    do {
                        int j = 1, left = k;
                        while (j <= count[enemy]) {
                            if (left < 1)
                                break;
                            if (them[static_cast<std::size_t>(j)].hp > 0)
                                left--;
                            j++;
                        }
                        t = j - 1;
                        target[enemy] = t;
                        k = k % n + 1;
                    } while (cannot_hit(shooter.type, them[static_cast<std::size_t>(t)].type) && k != r);
                    if (cannot_hit(shooter.type, them[static_cast<std::size_t>(t)].type))
                        fp = 0;
                }
                Unit& u = them[static_cast<std::size_t>(t)];
                int32_t damage = fp < u.hp ? fp : u.hp;
                if (cannot_hit(shooter.type, u.type)) {
                    damage = 0;
                    target[enemy] = 0;
                }
                const int32_t before = u.hp;
                fp -= damage;
                u.hp = before - damage;
                if (u.hp < 1) {
                    alive[enemy]--;
                    if (u.type == 2)
                        fighters[enemy]--;
                    if (u.type == 4)
                        guns[enemy]--;
                }
                // a dead target is let go (entry 0 when there is none: never read as alive)
                if (target[1] && units[1][static_cast<std::size_t>(target[1])].hp < 1)
                    target[1] = 0;
                if (target[2] && units[2][static_cast<std::size_t>(target[2])].hp < 1)
                    target[2] = 0;
                if (alive[1] > 0 && alive[2] > 0 &&
                    ((alive[1] - fighters[1] <= 0 && alive[2] - guns[2] <= 0) || (alive[2] - fighters[2] <= 0 && alive[1] - guns[1] <= 0)))
                    stalemate = true;
            } while (fp > 0 && alive[1] > 0 && alive[2] > 0 && !stalemate);
            all_fp = firepower();
            if (alive[1] < 1)
                break;
        }
    }

    // the dead: ships leave their fleet, fighters their stack, orbit units their place,
    // guns the planet
    for (int side = 1; side <= 2; side++)
        for (int i = 1; i <= count[side]; i++) {
            const Unit& u = units[side][static_cast<std::size_t>(i)];
            if (u.hp > 0)
                continue;
            if (u.type == 1)
                fleet_remove_unit(game, u.index);
            else if (u.type == 2)
                tanks_delete(game, m.at<int16_t>(stack(u.index)), m.at<int16_t>(stack(u.index) + 2), 1);
            else if (u.type == 3)
                m.at<int16_t>(kOrbitUnits + static_cast<uint32_t>(u.index + planet * 0xc4) * 2) = 0;
            else if (u.type == 4)
                remove_building_from_planet(game, planet, u.index);
        }
    // the orbit list closes its gaps
    int32_t& orbits = m.at<int32_t>(orbit_count);
    for (int i = 1; i <= orbits;) {
        int16_t* slots = &m.at<int16_t>(kOrbitUnits + static_cast<uint32_t>(planet * 0xc4) * 2);
        if (slots[i] == 0) {
            orbits--;
            for (int j = i; j <= orbits; j++)
                slots[j] = slots[j + 1];
        } else
            i++;
    }
    const int player = m.at<int32_t>(0x6d2c68);
    if (owner[1] == player || owner[2] == player)
        game.not_ported("SimulateSpaceBattle: the battle report (UI_ShowNotice, Hungarian only)");

    // g_LastBattle_DefenceLost1 / 2: the defence each fleet lost (all of it when none
    // is left)
    m.at<int32_t>(0xba340c) = field<int32_t>(F1, 0x54) != 0 ? defence1 - field<int32_t>(F1, 0x60) : defence1;
    m.at<int32_t>(0xba3410) = field<int32_t>(F2, 0x54) != 0 ? defence2 - field<int32_t>(F2, 0x60) : defence2;
    if (f2 == 0)
        m.at<int32_t>(0xba3410) = 0;
    report(0, 0x2c) = field<int32_t>(F1, 0x6c);
    report(1, 0x2c) = f2 == 0 ? 0 : field<int32_t>(F2, 0x6c);
    int winner = alive[1] < 1 ? 2 : 1;
    if (stalemate) {
        if (alive[1] - fighters[1] <= 0 && alive[2] - guns[2] <= 0)
            winner = 2;
        if (alive[2] - fighters[2] <= 0 && alive[1] - guns[1] <= 0)
            winner = 1;
    }
    m.at<int32_t>(0x96e320) = report(winner - 1, 0x18); // g_SpaceBattle_Winner
    if (stalemate) {
        report(0, 0x1c) = 2;
        report(1, 0x1c) = 3;
    } else if (winner == 1) {
        report(0, 0x1c) = 3;
        report(1, 0x1c) = 1;
    } else {
        report(0, 0x1c) = 1;
        report(1, 0x1c) = 3;
    }
    // Story_OnSpaceBattleEnd (0x5dc871)(&g_SpaceBattle_Report0, 2 sides, no pass)
    m.at<uint8_t>(0xba137c) = 0; // g_StoryTrig_SpaceBattlePlayerSide_Unused
    for (int i = 0; i < 2; i++)
        if (report(i, 0x18) == player)
            m.at<uint8_t>(0xba137c) = 1;
    m.at<uint32_t>(0xba426c) = 0xb800a8; // g_StoryActiveObjectPtr
    m.at<int32_t>(0xba1378) = 2;         // g_StoryActiveObjectType
    m.at<uint8_t>(0xba24ab) = 1;         // g_StoryTrig_SpaceBattleEnded
    m.at<int32_t>(0xba1420) = 0;         // g_StoryBattle_NoWarDeclaration
    // the loser's fleet (fleet 0's record for a planet) is pushed 6 units towards home
    uint8_t* L = game.fleet(report(2 - winner, 0x20));
    if (L[0x15] != 0xff) {
        const uint32_t o = L[0x15];
        const float dx = static_cast<float>(static_cast<float>(m.at<int32_t>(0x9ff6e8 + o * 4)) - field<float>(L, 0x30)); // g_AI_HomeX
        const float dy = static_cast<float>(static_cast<float>(m.at<int32_t>(0x9ff734 + o * 4)) - field<float>(L, 0x34)); // g_AI_HomeY
        const int ix = ftol(dx), iy = ftol(dy);
        const float d = static_cast<float>(std::sqrt(static_cast<double>(iy * iy + ix * ix)) + 0.001);
        field<float>(L, 0x30) = static_cast<float>(static_cast<double>(dx) * 6.0 / d + field<float>(L, 0x30));
        field<float>(L, 0x34) = static_cast<float>(static_cast<double>(dy) * 6.0 / d + field<float>(L, 0x34));
    }
    if (field<int32_t>(game.fleet(f1), 0x6c) < 1)
        fleet_delete(game, f1);
    if (f2 != 0 && field<int32_t>(game.fleet(f2), 0x6c) < 1)
        fleet_delete(game, f2);
    return m.at<int32_t>(0x96e320);
}

void start_fleet_battle(Game& game, int attacker, int defender, int planet)
{
    auto& m = game.mem;
    if (defender == 0 && planet == 0)
        return;
    uint8_t* A = game.fleet(attacker);
    uint8_t* D = game.fleet(defender);
    const int a_owner = A[0x15];
    const int d_owner = defender == 0 ? planet_owner(game, planet) : D[0x15];
    m.at<int32_t>(0x98fd58) = defender == 0 ? 1 : 2; // g_SpaceBattle_FleetCount
    m.at<int16_t>(0x98296e) = static_cast<int16_t>(attacker);
    m.at<uint8_t>(0x982970) = 1;
    m.at<int16_t>(0x982974) = static_cast<int16_t>(defender);
    m.at<uint8_t>(0x982976) = 2;
    int32_t& target = m.at<int32_t>(0x999f64); // g_Battle_TargetPlanetID
    if (planet == 0) {
        m.at<int32_t>(0x990ab0) = 0; // g_SpaceBattle_AttackOnPlanet
        target = find_nearest_planet_to_fleet(game, attacker, 20.0f, false, false);
        if (A[0x15] != planet_owner(game, target) && D[0x15] != planet_owner(game, target))
            target = 0;
    } else {
        m.at<int32_t>(0x990ab0) = 1;
        target = planet;
    }
    space_battle_reveal_fleet_tech(game);
    story_on_space_battle_start(game);
    if (m.at<int32_t>(0xba1420) == 0 || m.at<uint8_t>(0x99c582)) // g_StoryBattle_NoWarDeclaration
        diplomacy_declare_war(game, a_owner, d_owner, false, 0);  // then Battle_NoOp
    m.at<int32_t>(0xba1420) = 0;
    if (m.at<int32_t>(0xba33f4) != 0) // g_StoryBattle_Skip
        return;

    // who takes part: humans (controller 1), the player, the planet's owner
    const auto controller = [&](int e) { return m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)); };
    const int player = m.at<int32_t>(0x6d2c68);
    const int fleets = m.at<int32_t>(0x98fd58);
    const uint32_t planet_owner_id = target > 0 ? planet_owner(game, target) : 0;
    // the planet's owner when a human controls it, else 0
    int human_planet = static_cast<int>(planet_owner_id);
    if (human_planet != 0 && controller(human_planet) != 1)
        human_planet = 0;
    bool human = false, has_player = false;
    int human_sides = 0;
    for (int i = 0; i < fleets; i++) {
        const uint32_t o = game.fleet(m.at<int16_t>(0x98296e + static_cast<uint32_t>(i) * 6))[0x15];
        human |= controller(static_cast<int>(o)) == 1;
        has_player |= static_cast<int>(o) == player;
        if (controller(static_cast<int>(o)) == 1 && (static_cast<int>(o) != human_planet || human_planet == 0))
            human_sides++;
    }
    if (human_planet != 0)
        human_sides++;
    if (planet_owner_id != 0) {
        human |= controller(static_cast<int>(planet_owner_id)) == 1;
        has_player |= static_cast<int>(planet_owner_id) == player;
    }
    bool lopsided = false;
    if (fleets < 3) {
        const float guns = target > 0 ? static_cast<float>(m.at<int32_t>(0x996968 + static_cast<uint32_t>(target) * 4)) : 0.0f;
        // hull * defence as floats, multiplied at x87 precision (exact in a double)
        const auto prod = [&](uint8_t* f) {
            return static_cast<double>(static_cast<float>(field<int32_t>(f, 0x6c))) * static_cast<float>(field<int32_t>(f, 0x60));
        };
        double ratio;
        if (defender == 0)
            ratio = std::sqrt(prod(A) + 0.1) / (static_cast<double>(guns) + 0.1);
        else
            ratio = std::sqrt(prod(A) + 0.1) / (std::sqrt(prod(D)) + static_cast<double>(guns) + 0.1);
        const float r = static_cast<float>(ratio);
        lopsided = !(m.at<int32_t>(0x9a3010) != 0 || (r <= 5.0f && 0.2 <= static_cast<double>(r)) || m.at<int32_t>(0x9a3008) != 0); // g_Debug_SpOverrunOff, _AutoSpaceBattles
        const auto trader = [&](uint8_t* f) { return field<int16_t>(f, 0x16) > 9999 && field<int16_t>(f, 0x16) < 11000; };
        if (trader(A) || (defender != 0 && trader(D)))
            lopsided = false;
    }
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    const int manual = m.at<int32_t>(0x999b74); // g_NetGame_ManualBattles
    // a battle screen for three or more fleets, or for a human's even battle; in a
    // network game only when manual battles are on and both sides are human
    bool played = fleets > 2 || (((m.at<int32_t>(0x9a3008) == 0 && !lopsided) || m.at<int32_t>(0xba4274) != 0) && human);
    if (net)
        played = (manual == 0 || manual == 1) && human && human_sides == 2;
    if (played) {
        for (int k = 0; k < m.at<int32_t>(0x98fd58); k++)
            fleet_stop(game, m.at<int16_t>(0x98296e + static_cast<uint32_t>(k) * 6));
        const int slot = space_battle_init(game);
        if (slot != -1 && (has_player || manual == 0 || manual == 1)) {
            m.at<int32_t>(0x98fd50) = 0xb; // g_RequestedViewMode: the battle screen
            if (!net) {
                set_game_speed(game, 1, false);
                set_game_paused(game, true, false);
                return; // a network game's only from here
            }
            m.at<int32_t>(0x99ec48) = 1; // g_Net_SpaceBattleActive
            for (uint32_t k = 0; k < 8; k++)
                m.at<int32_t>(0x99ec50 + k * 4) = 0; // g_Net_SpaceBattleDone_E1..
        }
        return;
    }
    const int winner = simulate_space_battle(game, attacker, defender, target);
    m.at<int32_t>(0x962080 + static_cast<uint32_t>(winner) * 4)++; // g_Empire_BattlesWon (from empire 1)
    if (has_player) {
        // the empty strings g_Str_Empty_b822f0..fc for %1
        const bool me = winner == m.at<int32_t>(0x6d2c68);
        if (lopsided && !net)
            add_game_message(game, me ? 0xf : 0x10, mem_string(game, me ? 0xb822f0 : 0xb822f4), false, false);
        else
            add_game_message(game, me ? 0x11 : 0x12, mem_string(game, me ? 0xb822f8 : 0xb822fc), false, false);
    }
    A = game.fleet(attacker);
    if (field<int32_t>(A, 0x54) > 0 && field<int32_t>(A, 0x5c) > 0 && planet > 0)
        start_planet_invasion(game, attacker, planet);
}

} // namespace ig2
