#include "core/tick.h"
#include "core/spacewar.h"

#include "core/ai.h"
#include "core/ai_daily.h"
#include "core/charts.h"
#include "core/commands.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/economy.h"
#include "core/empires.h"
#include "core/espionage.h"
#include "core/fleets.h"
#include "core/buildings.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/notify.h"
#include "core/research.h"
#include "core/save.h"
#include "core/session.h"
#include "core/original_save.h"
#include "core/starmap_sim.h"
#include "core/story.h"
#include "core/trade.h"
#include "core/tutorial.h"

#include <algorithm>
#include <cstdio>
#include <utility>
#include <cstring>
#include <stdexcept>

namespace ig2 {

void time_advance_clock(Game& game)
{
    auto& m = game.mem;
    int32_t& clock = m.at<int32_t>(0x993a14); // g_Game_Clock
    clock += m.at<int32_t>(0x98ffc4);        // g_Game_SimulationSpeedMultiplier
    m.at<int32_t>(0x99660c)++;               // g_SimTickCount
    m.at<int32_t>(0x990458) = clock / 18000;            // g_Game_CurrentYear
    m.at<int32_t>(0x993284) = clock / 1500 % 12 + 1;    // g_Game_CurrentMonth
    m.at<int32_t>(0x993f08) = clock / 50 % 30 + 1;      // g_Game_CurrentDay
}

void game_save_effects(Game& game)
{
    auto& m = game.mem;
    // ProcessGameSaveLoad(slot, title, 2) -> ProcessSaveData: writing the ground
    // battles changes them (SaveGroundWarState, GrWar_SerializeUnitGroup: every
    // group's turret rate back to 0.65, among others); the fleet and ship lists are
    // resized to their counts + 100 on the way, and every save ends with
    // InitGameVariables (UI timers only) and CleanupGameResources, which rebuilds the
    // fleet and planet unit totals from the ship and tank lists. A fleet's tank
    // strength (+0x68) is a sum of truncated terms, so the rebuild can differ from
    // the running total.
    save_write_effects(game);
    game.resize_fleets(m.at<int32_t>(0x993a58) + 100);      // g_FleetCount
    game.resize_fleet_units(m.at<int32_t>(0x990004) + 100); // g_FleetUnitCount
    cleanup_game_resources(game);
}

bool game_day_began(Game& game)
{
    auto& m = game.mem;
    const int32_t day = m.at<int32_t>(0x993f08);
    int32_t& last = m.at<int32_t>(0x96e44c); // g_GameStartDay
    if (last == day)
        return false;
    last = day;
    if (day == 1 && m.at<int32_t>(0x993284) % 6 == 1 && !m.at<uint8_t>(0xbc806c) && !m.at<uint8_t>(0xbc8198) &&
        !m.at<uint8_t>(0x99c582) && m.at<uint8_t>(0xa08d01)) {
        game_save_effects(game);
        // ProcessGameSaveLoad(0x18, "Autosave <year> <month> 1", 2): saves\save24.sav. The
        // port writes its own save of the state the game goes on with, after the
        // clean-up (the original's file is written before it; its load path is not
        // the port's, see docs/changes/to-trace.md).
        // port-side: a file that cannot be written is told on the console, and the
        // game goes on (time no longer stops on it)
        if (!game.save_dir.empty()) {
            try {
                save_game(game, game.save_dir / "save24.ig2save",
                          "Autosave " + std::to_string(m.at<int32_t>(0x990458)) + " " +
                              std::to_string(m.at<int32_t>(0x993284)) + " 1");
            } catch (const std::exception& e) {
                std::fprintf(stderr, "ig2: the autosave: %s\n", e.what());
            }
        }
    }
    return true;
}

void tick_pass(Game& game)
{
    auto& m = game.mem;
    // g_GameTotalTickCount: every tick unless g_Game_InitializationComplete or
    // g_UI_AnimInProgress is set
    if (!m.at<uint8_t>(0x9903b4) && !m.at<uint8_t>(0x96e40c))
        m.at<int32_t>(0x98fff0)++;
}

void paused_tick(Game& game, int view)
{
    auto& m = game.mem;
    if (view != 3) // g_CurrentViewMode: the colony screen
        return;
    int32_t& timer = m.at<int32_t>(0x9a30c8); // g_MainLoop_UpdateTimer
    timer = (timer + 1) % 60;
    if (timer == 0)
        recalculate_empire_economy(game, false, 0);
}

void sim_tick(Game& game)
{
    auto& m = game.mem;
    // the screen showing: the checker's T line when it gives one (see Game::screen_view)
    const int view = game.screen_view >= 0 ? game.screen_view : m.at<int32_t>(0x99c008);
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    if (m.at<int32_t>(0x99ec48) != 0 || m.at<int32_t>(0x99ec70) != 0) { // g_Net_SpaceBattleActive, _GroundBattleActive
        if (net)
            throw std::logic_error("Desync_HostBattleCheck (a network game's battle) is not ported");
        update_global_combat_status(game); // no clock while a battle is being played
    } else if (!net && (view == 0xb || (view == 3 && grwar_get_winner(game, m.at<int32_t>(0x982960)) == -1))) {
        // the battle screen, or the colony screen of a planet the player has taken
        // (IsPlanetOccupiedByPlayer): the clock stands
        if (view == 3)
            planets_repair_buildings(game);
        update_global_combat_status(game);
    } else
        sim_day(game);
    m.at<int32_t>(0x993f0c)++; // g_Game_SimTickCount (the simulated tick count)
    if (m.at<int32_t>(0x99ec48) == 0 && (view != 0xb || net)) {
        grwar_tick(game); // not while a space battle is shown (single player)
        colony_tick_battle_effects(game);
    }
    if (view == 0xb || net)
        space_battles_update_all(game);
    m.at<uint8_t>(0x999f58) = 0; // g_IsGameSimulationPaused
}

void sim_day(Game& game)
{
    auto& m = game.mem;
    time_advance_clock(game);
    if (game_day_began(game)) {
        if (m.at<int32_t>(0x993f08) % 6 == 1)
            recalculate_empire_economy(game, true, 0);
        empire_daily_update(game);
        if (m.at<int32_t>(0x9a301c) == 0) // g_Debug_AIDisabled
            ai_daily_update(game);
        espionage_service(game);
        process_diplomacy_ai(game);
    }
    update_trade_timers(game);
    info_sample_charts_monthly(game);
    update_research(game);
    story_tick_timers(game);
    story_msg_remove_expired(game);
    diplomacy_daily_update(game);
    planets_repair_buildings(game);
    starmap_update_simulation(game);
    game_check_victory(game);
}

namespace {

// A command whose handler is not ported: taken (so the processor's loop goes on, as
// the original's would after running it) and named in game.missing.
void unported(Game& game, const Command& c)
{
    char buf[96];
    std::snprintf(buf, sizeof buf, "command 0x%x from empire %d", c.type, c.empire);
    game.not_ported(buf);
}

// Every command of a processor's ranges that is not taken yet, unported.
void unported_range(Game& game, StepCommands& cmds, int first, int last)
{
    for (int t; (t = cmds.next_in_range(first, last)) > 0;)
        unported(game, *cmds.take(t));
}

// ProcessColonyViewCommands (0x462dd0): commands 0x1f..0x27 first, then 300..399,
// one at a time until none is left.
void colony_view_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    for (;;) {
        int t = cmds.next_in_range(0x1f, 0x27);
        if (t < 1 && (t = cmds.next_in_range(300, 399)) < 1)
            return;
        Command& c = *cmds.take(t);
        switch (t) {
        case 0x1f: { // (planet, type, x, y): build a building there, if the empire can pay now
            const int e = c.empire, planet = c.arg<int32_t>(0), type = c.arg<int32_t>(1);
            const int player = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
            if (e == player && m.at<int32_t>(0x830514) > 0) // g_Game_CurrentTickCount
                m.at<int32_t>(0x830514)--;
            if (m.at<int32_t>(0x9a3054) == 0) { // g_Debug_ScenarioEdit: free when set
                const int item = m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24); // g_BuildingTypeData: the item
                if (!(get_empire_money(game, e, 0) >= static_cast<double>(item_get_price(game, e, item)))) {
                    // the player gets "not enough money" on the status line (screen); the
                    // colony screen of the planet drops its placement model
                    if (e == player && m.at<int32_t>(0x99c008) == 3 && planet == m.at<int32_t>(0x982960) &&
                        !m.at<uint8_t>(0x96e40c)) {           // g_UI_AnimInProgress
                        m.at<uint8_t>(0x824a60) = 1;          // g_Colony_PlacementModelRemove
                        m.at<uint8_t>(0x77f5ac) = 0;          // g_Colony_ReusePreviewModel
                    }
                    break;
                }
                add_empire_money(game, e, 0, static_cast<double>(-item_get_price(game, e, item)));
            }
            const int slot = place_building_on_planet(game, planet, type, false, 0, c.arg<int32_t>(2), c.arg<int32_t>(3));
            // the player's colony screen of the planet selects the new building
            if (!m.at<uint8_t>(0x990a61) && !m.at<uint8_t>(0x96e40c) && m.at<uint8_t>(0x821df8) && // g_ViewSwitchPending, g_IsUIInitialized
                m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == planet &&
                m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(planet) * 0x188) == player)
                m.at<int32_t>(0x992ccc) = slot; // g_SelectedUnit_Index
            break;
        }
        case 0x20: { // (planet, slot): demolish a building; half its price comes back
            const int planet = c.arg<int32_t>(0), slot = c.arg<int32_t>(1);
            const int type = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot)).raw[0];
            const int item = m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24); // g_BuildingTypeData: the item
            add_empire_money(game, c.empire, 0, static_cast<double>(item_get_price(game, c.empire, item) / 2)); // AddEmpireMoney_Logged
            remove_building_from_planet(game, planet, slot);
            break;
        }
        case 0x21: { // (planet, slot): switch a building's repair off or on (flag 2 of +0x19)
            auto& b = game.buildings.at(static_cast<std::size_t>(c.arg<int32_t>(0))).at(static_cast<std::size_t>(c.arg<int32_t>(1)));
            b.raw[0x19] ^= 2;
            break;
        }
        case 0x22: // (planet, group, x, y): a move order
            grwar_command_move(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2), c.arg<int32_t>(3));
            break;
        case 0x23: // (planet, group, x, y): a waypoint added to the group's path
            grwar_command_add_waypoint(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2), c.arg<int32_t>(3));
            break;
        case 0x27: // (planet): the planet's self-destruct countdown starts (399 ticks)
            m.at<int32_t>(grwar_battle(c.arg<int32_t>(0)) + 0x334) = 399;
            break;
        case 0x12c: // (planet): the countdown stops
            m.at<int32_t>(grwar_battle(c.arg<int32_t>(0)) + 0x334) = -1;
            break;
        case 0x24: // (planet, group, target): an attack order (a building: -its slot)
            grwar_command_attack(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2));
            break;
        case 0x25: // (planet, group): stop
            grwar_command_stop(game, c.arg<int32_t>(0), c.arg<int32_t>(1));
            break;
        case 0x26: // the planet whose colony screen the empire has open (-1: none)
            m.at<int32_t>(0x77f558 + static_cast<uint32_t>(c.empire) * 4) = c.arg<int32_t>(0); // g_Net_EmpireColonyPlanet
            break;
        case 0x12f: // (planet): the empire retreats from the planet's ground battle
            grwar_command_retreat(game, c.empire, c.arg<int32_t>(0));
            break;
        case 0x12d: // (planet, group, kind): a Detonator or Devastator goes off
            grwar_command_detonate(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2));
            break;
        case 0x130: // (planet, x, y, kind): an air or laser strike
            grwar_command_strike(game, c.empire, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2),
                                 c.arg<int32_t>(3));
            break;
        case 0x134: // (planet, group, on): the group lays a mine when it next moves
            grwar_command_lay_mines(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2));
            break;
        case 0x133: { // (planet, slot): the building's damage is paid off at once
            const int planet = c.arg<int32_t>(0), slot = c.arg<int32_t>(1);
            const auto& b = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
            const int type = b.raw[0];
            // ftol((float)damage * (float)price / (float)hit points), the item's own price
            // (g_Item_Price, not Item_GetPrice), in the x87's double precision
            const auto cost = [&] {
                const int item = m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24);
                const float price = static_cast<float>(m.at<int32_t>(0x982d4c + static_cast<uint32_t>(item) * 0x114));
                const float damage = static_cast<float>(b.get<int32_t>(4));
                const float hp = static_cast<float>(g::BuildingType_HitPoints(m, static_cast<uint32_t>(type)));
                return static_cast<int>(static_cast<double>(damage) * price / static_cast<double>(hp));
            };
            const int price = cost();
            if (type == 0)
                break;
            if (get_empire_money(game, c.empire, 0) < static_cast<double>(price)) {
                if (c.empire == m.at<int32_t>(0x6d2c68)) { // SetStatusMessage(sprintf(text 3/2/10, the item's name))
                    std::string s = game.text.get(3, 2, 10);
                    const std::string name = item_name(game, m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24));
                    if (const auto at = s.find("%s"); at != std::string::npos)
                        s.replace(at, 2, name);
                    s.resize(std::min<std::size_t>(s.size(), 99));
                    m.at<int32_t>(0xa9dd24) = 0; // g_StatusMessage_Ticks
                    std::memcpy(m.ptr(0xa9db8c, static_cast<uint32_t>(s.size() + 1)), s.c_str(), s.size() + 1);
                }
                break;
            }
            add_empire_money(game, c.empire, 0, -static_cast<double>(cost()));
            for (int k = 0; k < 6; k++) // six times, each with the damage left (0 after the first)
                grwar_adjust_unit_health(game, planet, slot, -b.get<int32_t>(4), false, 10000);
            break;
        }
        case 0x132: { // (planet, slot): switch a building off or on (flag 0x20 of +0x19)
            auto& b = game.buildings.at(static_cast<std::size_t>(c.arg<int32_t>(0))).at(static_cast<std::size_t>(c.arg<int32_t>(1)));
            b.raw[0x19] ^= 0x20;
            break;
        }
        default:
            unported(game, c);
        }
    }
}

// Net_ReceiveResearchCommands (0x4fb600): commands 0x29..0x31, one at a time.
void research_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    for (int t; (t = cmds.next_in_range(0x29, 0x31)) > 0;) {
        Command& c = *cmds.take(t);
        const uint32_t e = static_cast<uint32_t>(c.empire);
        const bool player = c.empire == m.at<int32_t>(0x6d2c68);
        switch (t) {
        case 0x29: { // (item): stop researching it (status 3, researchable)
            const uint32_t item = static_cast<uint32_t>(c.arg<int32_t>(0));
            m.at<uint8_t>(0x982d7d + item * 0x114 + e) = 3; // g_EmpireResearchStatus
            m.at<int32_t>(0x9930d0 + e * 4) = 0;            // g_EmpireActiveResearchID
            if (player)
                m.at<int32_t>(0xa2d5c4) = 0; // g_PlayerActiveResearchID
            break;
        }
        case 0x2a: { // (item): research it (status 4)
            const uint32_t item = static_cast<uint32_t>(c.arg<int32_t>(0));
            m.at<int32_t>(0x9930d0 + e * 4) = static_cast<int32_t>(item);
            m.at<uint8_t>(0x982d7d + item * 0x114 + e) = 4;
            if (player)
                m.at<int32_t>(0xa2d5c4) = 0; // (cleared on start too)
            break;
        }
        case 0x2b: // double the research money on or off
            m.at<uint8_t>(0x99c0a8 + e) = !m.at<uint8_t>(0x99c0a8 + e); // g_ResearchProjectStatuses
            break;
        default: // 0x31: finish every invention (console r2)
            unported(game, c);
        }
    }
}

// UpdateStarmapVisuals (0x5c7490): commands 1..9, then 0x14..0x1d, then the rest of
// its ranges (not ported).
void starmap_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    unported_range(game, cmds, 1, 9);
    for (int t; (t = cmds.next_in_range(0x14, 0x1d)) > 0;) {
        Command& c = *cmds.take(t);
        switch (t) {
        case 0x16: { // colonize (mode 1) or terraform (mode 2) the planet with the empire's nearest fleet
            const int planet = c.arg<int32_t>(0), mode = c.arg<int32_t>(1);
            const uint32_t pl = 0x96f520 + static_cast<uint32_t>(planet) * 0x188; // g_Planets
            const int x = static_cast<int>(m.at<float>(pl + 0x18)), y = static_cast<int>(m.at<float>(pl + 0x1c));
            if (mode == 1)
                dispatch_colonization_fleet(game, find_empire_best_fleet_for_mission(game, x, y, c.empire), planet);
            if (mode == 2)
                dispatch_invasion_fleet(game, dispatch_transport_fleet(game, x, y, c.empire), planet);
            if (c.empire == m.at<int32_t>(0x6d2c68)) // g_Player_EmpireID
                m.at<uint8_t>(0xb15e48) = 0;          // g_UI_ColonizationFleetActive
            break;
        }
        case 0x14: { // (fleet): split: an empty fleet of the owner at the fleet's place
            // (named g_DefaultFleetName, its story id copied); the old fleet stops. For
            // the player the transfer screen opens with the two fleets.
            const int fleet = c.arg<int32_t>(0);
            if (game.fleet(fleet)[0x15] != c.empire)
                break;
            m.at<int32_t>(0xb821e0)--; // g_NewFleetCreationCounter
            const uint8_t* F = game.fleet(fleet);
            int16_t story = 0;
            std::memcpy(&story, F + 0x16, 2);
            float x = 0, y = 0;
            std::memcpy(&x, F + 0x30, 4);
            std::memcpy(&y, F + 0x34, 4);
            const int split = create_new_fleet(game, default_fleet_name(game), c.empire, story, x, y, 0.0f);
            fleet_set_order(game, fleet, 0, 0, 0, 0);
            if (c.empire != m.at<int32_t>(0x6d2c68)) // g_Player_EmpireID
                break;
            m.at<int32_t>(0x99c430) = 0;     // g_Starmap_FleetOrder
            m.at<uint8_t>(0x96e3bc) = 0;     // g_Transfer_WithPlanet
            m.at<int32_t>(0x982d20) = 0;     // g_Transfer_RowCount
            m.at<int32_t>(0x9965b8) = 0;     // g_FleetPanel_Scroll
            m.at<uint8_t>(0xb821da) = 0;     // g_Transfer_ModelsReady
            m.at<uint8_t>(0xb821db) = 0;     // g_Transfer_GroupsBuilt
            m.at<int32_t>(0x990c24) = split; // g_Starmap_CurrentFleet
            m.at<uint8_t>(0x96f4f0) = 1;     // g_Transfer_Open
            m.at<uint8_t>(0x96e32c) = 1;     // g_Transfer_Recount
            m.at<int32_t>(0x99beec) = fleet; // g_Transfer_SideA
            m.at<int32_t>(0x99bee8) = split; // g_Transfer_SideB
            // a fleet name being typed (field 20..29) is put back and the typing ends
            if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) / 10 == 2) // g_TextEdit_Active, _FieldID
                game.not_ported("command 0x14: the fleet name being typed");
            break;
        }
        case 0x15: { // (fleet, order, target kind, target, target 2): Fleet_SetOrder
            fleet_set_order(game, c.arg<int32_t>(0), c.arg<int32_t>(1), c.arg<int32_t>(2), c.arg<uint32_t>(3), c.arg<uint32_t>(4));
            if (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198)) // the tutorial's "fleet sent out of radar" check
                game.not_ported("command 0x15 in the tutorial");
            break;
        }
        case 0x18: { // (planet, level): a satellite (1) or spy satellite (2) of the empire over the
            // planet (+0xc4 + empire), paid from pool 0 (g_Satellite_DeployCost[level]) if
            // the empire has the money; the player's terraform/satellite mode ends either way
            const int planet = c.arg<int32_t>(0), level = c.arg<int32_t>(1);
            const int cost = m.at<int32_t>(0x6d3b10 + static_cast<uint32_t>(level) * 4);
            if (get_empire_money(game, c.empire, 0) < static_cast<double>(cost)) {
                if (c.empire != m.at<int32_t>(0x6d2c68))
                    break; // (the player's: a status line)
            } else {
                add_empire_money(game, c.empire, 0, static_cast<double>(-cost));
                m.at<uint8_t>(0x96f520 + static_cast<uint32_t>(planet) * 0x188 + 0xc4 + static_cast<uint32_t>(c.empire)) =
                    static_cast<uint8_t>(level); // g_Planet_SatelliteLevel
            }
            if (c.empire == m.at<int32_t>(0x6d2c68))
                m.at<uint8_t>(0xb7bb78) = 0; // g_UI_TerraformProjectActive
            break;
        }
        case 0x19: { // (planet, what, value): the planet's tax level, auto-build mode or priority
            const uint32_t R = 0x96f520 + static_cast<uint32_t>(c.arg<int32_t>(0)) * 0x188; // the planet record
            uint8_t& tax = m.at<uint8_t>(R + 0x34);      // g_Planet_TaxLevel 0..7
            uint8_t& auto_build = m.at<uint8_t>(R + 0x6c); // g_Planet_AutoBuildMode
            uint8_t& priority = m.at<uint8_t>(R + 0x6d);  // g_Planet_Priority 0..3
            const int what = c.arg<int32_t>(1);
            const uint8_t value = c.arg<uint8_t>(2);
            // 1/2 tax down/up, 3/4 priority down/up (not past the ends); 5/6/7 copy the
            // planet's tax, auto-build mode or priority to every planet of the empire that
            // the empire knows; 8/9/10 set them to the value
            if ((what == 1 && tax == 0) || (what == 2 && tax > 6) || (what == 3 && priority == 0) || (what == 4 && priority > 2))
                break;
            if (what == 1)
                tax--;
            if (what == 2)
                tax++;
            if (what == 3)
                priority--;
            if (what == 4)
                priority++;
            if (what >= 5 && what <= 7) {
                const uint32_t off = what == 5 ? 0x34 : what == 6 ? 0x6c : 0x6d;
                for (int q = 1; q <= m.at<int32_t>(0x6d2cf4); q++) { // g_MaxPlanets_Global
                    const uint32_t Q = 0x96f520 + static_cast<uint32_t>(q) * 0x188;
                    if (m.at<uint8_t>(Q + 0x20) == c.empire && m.at<int16_t>(Q + 0xd8 + static_cast<uint32_t>(c.empire) * 2) >= 0)
                        m.at<uint8_t>(Q + off) = m.at<uint8_t>(R + off);
                }
            } else {
                if (what == 8)
                    tax = value;
                if (what == 9)
                    auto_build = value;
                if (what == 10)
                    priority = value;
            }
            break;
        }
        case 0x1c: { // (from, to, design, entry, n): move n units of a design between fleets or planets
            // from/to: a fleet, or -planet; both the empire's. Ships first (only ship entry
            // `entry` when not 0), then tanks of the design (into a fleet no more than its
            // room, +0x78 - +0x5c), from the first stack of it; then, from a fleet holding
            // more tanks than its room, the overflow goes along from every tank stack.
            const int from = c.arg<int32_t>(0), to = c.arg<int32_t>(1), design = c.arg<int32_t>(2);
            const int entry = c.arg<int32_t>(3);
            int n = c.arg<int32_t>(4);
            const auto owns = [&](int h) {
                if (h > 0)
                    return game.fleet(h)[0x15] == c.empire;
                return h < 0 && m.at<uint8_t>(0x96f540 - static_cast<uint32_t>(h) * 0x188) == c.empire; // g_PlanetOwnerIDs
            };
            if (!owns(from) || !owns(to))
                break; // GameLog "BUG ... Command arrived"
            const auto i32 = [](const uint8_t* p) {
                int32_t v;
                std::memcpy(&v, p, 4);
                return v;
            };
            const auto room = [&](int f) { return i32(game.fleet(f) + 0x78) - i32(game.fleet(f) + 0x5c); };
            for (int i = 1; i <= m.at<int32_t>(0x990004) && n > 0; i++) { // g_FleetUnitCount
                int16_t uf, ud;
                std::memcpy(&uf, game.fleet_unit(i), 2);
                std::memcpy(&ud, game.fleet_unit(i) + 2, 2);
                if (uf == from && ud == design && (entry == 0 || i == entry)) {
                    transfer_unit_design_to_fleet(game, i, to);
                    n--;
                }
            }
            int16_t kind;
            std::memcpy(&kind, game.design(c.empire, design) + 0x16, 2);
            if (kind == 2 && to > 0 && n >= room(to))
                n = room(to);
            for (int s = 1; s <= m.at<int32_t>(0x96df60) && n > 0; s++) { // g_TankStackCount
                const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
                if (m.at<int16_t>(S) != from || m.at<int16_t>(S + 2) != design)
                    continue;
                if (n > m.at<int32_t>(S + 4))
                    n = m.at<int32_t>(S + 4);
                transfer_units_between_fleets(game, from, to, design, n);
                break;
            }
            n = from > 0 ? std::max(-room(from), 0) : 0;
            for (int s = 1; s <= m.at<int32_t>(0x96df60) && n > 0; s++) {
                const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
                const int16_t d = m.at<int16_t>(S + 2);
                if (d == 0x7fff || m.at<int16_t>(S) != from)
                    continue;
                int16_t k2;
                std::memcpy(&k2, game.design(c.empire, d) + 0x16, 2);
                if (k2 != 2)
                    continue;
                int k = std::min(m.at<int32_t>(S + 4), n);
                if (to > 0 && k >= std::max(room(to), 0))
                    k = std::max(room(to), 0);
                transfer_units_between_fleets(game, from, to, d, k);
                n -= k;
            }
            break;
        }
        case 0x1d: { // (mode, planet, queue, -, entry id, value): change a production queue
            // Queue q of planet record P: designs (shorts) at +0x78+q*8, counts +0x88+q*4,
            // repeat +0x90+q*4, entry ids +0x98+q*4, load-into-fleet +0xad+q*4 (4 entries
            // each), work left on entry 0 +0xa0+q*4, position +0xa8+q. The entry is the last
            // one whose id is the command's (-1: none).
            const int mode = c.arg<int32_t>(0), planet = c.arg<int32_t>(1), q = c.arg<int32_t>(2);
            const int id = c.arg<int32_t>(4), value = c.arg<int32_t>(5);
            const uint32_t P = 0x96f520 + static_cast<uint32_t>(planet) * 0x188;
            if (m.at<uint8_t>(P + 0x20) != c.empire)
                break;
            const uint32_t uq = static_cast<uint32_t>(q);
            const auto design_at = [&](int k) -> int16_t& { return m.at<int16_t>(P + 0x78 + uq * 8 + static_cast<uint32_t>(k) * 2); };
            const auto byte_at = [&](uint32_t off, int k) -> uint8_t& { return m.at<uint8_t>(P + off + uq * 4 + static_cast<uint32_t>(k)); };
            int idx = -1;
            for (int k = 0; k < 4; k++)
                if (byte_at(0x98, k) == static_cast<uint8_t>(id))
                    idx = k;
            const int current = m.at<int32_t>(0x982960); // g_CurrentPlanetID
            if (mode > 3 && mode != 5) { // the build panel's 3D model goes (screen state)
                if (q == 0 && m.at<uint8_t>(0xb49fe0) && planet == current)
                    m.at<uint8_t>(0xb7bb70) = 1; // g_Starmap_ShipModelRemove
                if (q == 1 && m.at<uint8_t>(0xb0e258) && planet == current)
                    m.at<uint8_t>(0xad3e90) = 1; // g_Starmap_TankModelRemove
            }
            const auto design_flag = [&](int k) { return game.design(c.empire, design_at(k))[0x37]; };
            bool models = false; // the build panel's models come back
            if (mode == 1 && idx >= 0) { // fewer (not below 1); the position stays inside entry 0's count
                for (int i = 1; i <= value; i++)
                    if (byte_at(0x88, idx) > 1)
                        byte_at(0x88, idx)--;
                uint8_t& pos = m.at<uint8_t>(P + 0xa8 + uq);
                if (pos >= byte_at(0x88, 0))
                    pos = static_cast<uint8_t>(byte_at(0x88, 0) - 1);
            } else if (mode == 2 && idx >= 0) { // more (not past 100)
                for (int i = 1; i <= value; i++)
                    if (byte_at(0x88, idx) < 100)
                        byte_at(0x88, idx)++;
            } else if (mode == 3 && idx >= 0) {
                if (design_flag(idx) == 0)
                    byte_at(0x90, idx) = byte_at(0x90, idx) == 0;
            } else if (mode == 4) {
                // the design of the entry becomes `value`; 0 removes the entry. Taking off
                // the entry being built refunds the price share not yet worked
                // (1 - left / work) x price, to pool 1.
                if (idx >= 0) {
                    const int16_t d = design_at(idx);
                    if (idx == 0 && d != 0) {
                        int32_t left = m.at<int32_t>(P + 0xa0 + uq * 4), work, price;
                        std::memcpy(&work, game.design(c.empire, design_at(0)) + 0x20, 4);
                        std::memcpy(&price, game.design(c.empire, d) + 0x24, 4);
                        const float lf = static_cast<float>(left), wf = static_cast<float>(work), pf = static_cast<float>(price);
                        add_empire_money(game, c.empire, 1,
                                         (1.0 - static_cast<double>(lf) / wf) * pf); // 1.0f at 0x67e2fc
                    }
                    if (d != 0 && value == 0) {
                        // the later entries move up; their ids are swapped along, not copied
                        for (int a = idx; a <= 2; a++) {
                            design_at(a) = design_at(a + 1);
                            byte_at(0x88, a) = byte_at(0x88, a + 1);
                            byte_at(0x90, a) = byte_at(0x90, a + 1);
                            byte_at(0xad, a) = byte_at(0xad, a + 1);
                            std::swap(byte_at(0x98, a), byte_at(0x98, a + 1));
                        }
                        design_at(3) = 0;
                    } else {
                        while (idx > 0 && design_at(idx - 1) == 0) // no gaps
                            idx--;
                        design_at(idx) = static_cast<int16_t>(value);
                        byte_at(0x88, idx) = 1;
                        byte_at(0x90, idx) = 0;
                        byte_at(0xad, idx) = 0;
                    }
                    if (idx == 0) {
                        std::memcpy(&m.at<int32_t>(P + 0xa0 + uq * 4), game.design(c.empire, design_at(0)) + 0x20, 4);
                        m.at<uint8_t>(P + 0xa8 + uq) = 0;
                    }
                }
                models = true;
            } else if (mode == 5 && idx >= 0) {
                byte_at(0xad, idx) = byte_at(0xad, idx) == 0;
            } else if (mode > 5) {
                models = true;
            }
            if (models) {
                const bool panel = m.at<uint8_t>(0x9965bc) != 0; // g_Starmap_BuildPanelOpen
                if (q == 0 && m.at<int16_t>(P + 0x78) > 0 && panel && planet == current) {
                    m.at<uint8_t>(0xad6b08) = 1; // g_Starmap_ShipModelCreate
                    m.at<int32_t>(0xb80740) = 0;
                }
                if (q == 1 && m.at<int16_t>(P + 0x80) > 0 && panel && planet == current) {
                    m.at<uint8_t>(0xb7bba8) = 1; // g_Starmap_TankModelCreate
                    m.at<int32_t>(0xaecaf4) = 0;
                }
            }
            if (c.empire == m.at<int32_t>(0x6d2c68) && m.at<int32_t>(0x99c008) == 2 && !m.at<uint8_t>(0x96e40c) &&
                !m.at<uint8_t>(0x990a61) && (idx < 0 || design_flag(idx) == 0))
                game.not_ported("SetObjectTexture (command 0x1d on the planet view)");
            break;
        }
        case 0x17: { // (planet, slot): remove a space base, for its sell value. Any empire
            // may sell any planet's base: the original checks only the slot (1..count)
            const int planet = c.arg<int32_t>(0), slot = c.arg<int32_t>(1);
            const uint32_t R = 0x96f520 + static_cast<uint32_t>(planet) * 0x188;
            int32_t& count = m.at<int32_t>(R + 0x114); // g_Planet_OrbitCount
            if (slot < 1 || slot > count || count <= 0)
                break;
            auto unit = [&](int i) -> int16_t& { return m.at<int16_t>(R + 0xfe + static_cast<uint32_t>(i) * 2); }; // g_Planet_OrbitUnits
            const int value = unit_get_sell_value(game, c.empire, unit(slot));
            add_empire_money(game, c.empire, 0, static_cast<double>(value)); // AddEmpireMoney_Logged
            count--;
            for (int i = slot; i <= count; i++)
                unit(i) = unit(i + 1);
            break;
        }
        case 0x1a: { // (planet, 0x40 bytes): the planet's whole production queue (+0x78),
            // when the empire owns it (the cheat's Home key)
            const int planet = c.arg<int32_t>(0);
            const uint32_t R = 0x96f520 + static_cast<uint32_t>(planet) * 0x188;
            if (c.empire != m.at<uint8_t>(R + 0x20))
                break;
            uint8_t q[0x40] = {};
            if (c.args.size() > 1)
                std::memcpy(q, c.args[1].data(), std::min<std::size_t>(sizeof q, c.args[1].size()));
            std::memcpy(m.ptr(R + 0x78, 0x40), q, 0x40);
            break;
        }
        case 0x1b: { // (fleet): delete a fleet with no ships left
            const int f = c.arg<int32_t>(0);
            int32_t ships = 0; // +0x54
            std::memcpy(&ships, game.fleet(f) + 0x54, 4);
            if (ships < 1)
                fleet_delete(game, f);
            break;
        }
        default:
            unported(game, c);
        }
    }
    // the second loop (0x5c881f): 0x3fc..0x40f
    for (int t; (t = cmds.next_in_range(0x3fc, 0x40f)) > 0;) {
        Command& c = *cmds.take(t);
        switch (t) {
        case 0x400: // (planet, target): the planet's production redirect (a byte, +0xac)
            m.at<uint8_t>(0x96f520 + static_cast<uint32_t>(c.arg<int32_t>(0)) * 0x188 + 0xac) = c.arg<uint8_t>(1);
            break;
        case 0x406: // (speed): SetGameSpeed(speed, forced)
            set_game_speed(game, c.arg<int32_t>(0), true);
            break;
        case 0x407: // (paused): SetGamePaused(the low byte, forced)
            set_game_paused(game, c.arg<uint8_t>(0) != 0, true);
            break;
        case 0x40f: { // (planet): the console's dgy: both production entries finish (work left -1)
            const uint32_t R = 0x96f520 + static_cast<uint32_t>(c.arg<int32_t>(0)) * 0x188;
            for (uint32_t i = 0; i < 2; i++)
                if (m.at<int16_t>(R + 0x78 + i * 8) != 0)
                    m.at<int32_t>(R + 0xa0 + i * 4) = -1; // g_Planet_ProductionWorkLeft
            break;
        }
        case 0x3fc:   // (text): a player's chat line, "name: text" in colour 3
        case 0x3fd: { // (text): a console cheat's line, "name text" in colour 7
            const auto& a = c.args.at(0);
            const std::string text(reinterpret_cast<const char*>(a.data()), strnlen(reinterpret_cast<const char*>(a.data()), a.size()));
            const std::string name = mem_cstr(m, 0x990c28 + static_cast<uint32_t>(c.empire) * 11, 11); // the empire's name
            ui_show_notice(game, name + (t == 0x3fc ? ": " : " ") + text, t == 0x3fc ? 3 : 7);
            break;
        }
        default: // 0x401..0x405: desync checks, the
            // step interval, an empire handed to the computer, the logs
            unported(game, c);
        }
    }
    unported_range(game, cmds, 0x7d0, 0x7d0);
}

// Net_ReceiveBudgetCommands (0x5b..0x63): 0x5b (three doubles) sets the empire's
// budget percents 1-3 (0x96df80 + empire*0x30, 8 apart), clears 4 and 5 and
// recomputes its shares and pools (InitializeEmpireResources(0, empire)); 0x5c (a
// double) sets its money limit (g_Empire_MoneyLimits 0x9932e0 + empire*0x30). The
// other types of the range are never taken (the original would loop on one).
void budget_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    for (int t; (t = cmds.next_in_range(0x5b, 0x63)) > 0;) {
        Command& c = *cmds.take(t);
        const uint32_t E = static_cast<uint32_t>(c.empire) * 0x30;
        if (t == 0x5b) {
            for (uint32_t k = 0; k < 3; k++)
                m.at<double>(0x96df80 + E + k * 8) = c.arg<double>(k);
            m.at<double>(0x96df98 + E) = 0.0;
            m.at<double>(0x96dfa0 + E) = 0.0;
            initialize_empire_resources(game, false, c.empire);
        } else if (t == 0x5c) {
            m.at<double>(0x9932e0 + E) = c.arg<double>(0);
        } else {
            unported(game, c);
        }
    }
}

// Net_ProcessSpaceBattleCommands (0x56b940), messages 0x6e..0x77 in arrival order.
// 0x70 (the player's move order: z, x, y, object, battle) makes the message's battle
// current (g_CurrentSpaceBattleIndex 0xabb210, g_pCurrentSpaceBattleData 0x6f1490)
// for SpaceBattle_OrderMove; only the index is restored afterwards, the data pointer
// keeps the message's battle.
void space_battle_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    for (int t; (t = cmds.next_in_range(0x6e, 0x77)) > 0;) {
        const Command& c = *cmds.take(t);
        if (t == 0x70) {
            const int saved = m.at<int32_t>(0xabb210);
            const int b = c.arg<int32_t>(4);
            m.at<int32_t>(0xabb210) = b;
            const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
            m.at<uint32_t>(0x6f1490) = battle;
            space_battle_order_move(game, battle, c.arg<float>(0), c.arg<float>(1), c.arg<float>(2), c.arg<int32_t>(3));
            m.at<int32_t>(0xabb210) = saved;
        } else if (t >= 0x71 && t <= 0x74) {
            // (a, b, battle), 0x72 (battle): the battle given made current (its pointer
            // stays; only the index is put back)
            const int saved = m.at<int32_t>(0xabb210);
            const int b = c.arg<int32_t>(t == 0x72 ? 0 : 2);
            m.at<int32_t>(0xabb210) = b;
            const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
            m.at<uint32_t>(0x6f1490) = battle;
            if (t == 0x71)
                space_battle_order_ship_attack(game, battle, c.arg<int32_t>(0), c.arg<int32_t>(1));
            else if (t == 0x72)
                space_battle_process_retreat(game, battle, c.empire);
            else if (t == 0x73)
                space_battle_order_attack_defence(game, battle, c.arg<int32_t>(0), c.arg<int32_t>(1));
            else
                space_battle_set_defence_target(game, battle, c.arg<int32_t>(0), c.arg<int32_t>(1));
            m.at<int32_t>(0xabb210) = saved;
        } else if (t == 0x76) {
            // (battle, object): its ships all leave the battle, killed; index and pointer put back
            const int saved = m.at<int32_t>(0xabb210);
            const int b = c.arg<int32_t>(0);
            m.at<int32_t>(0xabb210) = b;
            const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
            m.at<uint32_t>(0x6f1490) = battle;
            space_battle_remove_object(game, battle, c.arg<int32_t>(1));
            m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(saved) * 0x2dec;
            m.at<int32_t>(0xabb210) = saved;
        } else if (t == 0x75) {
            // (): the console's allweapons: in every active battle (+0x1f7e), each of the
            // empire's objects (+0x14) gets one more of each weapon 0..19 (its unit: the
            // first dword of +0x28's record); each battle is made current meanwhile, and
            // the saved one's index and pointer are put back
            const int saved = m.at<int32_t>(0xabb210);
            for (uint32_t b = 0; b < 10; b++) {
                const uint32_t battle = 0xa9e6c8 + b * 0x2dec;
                m.at<int32_t>(0xabb210) = static_cast<int32_t>(b);
                if (!m.at<uint8_t>(battle + 0x1f7e))
                    continue;
                m.at<uint32_t>(0x6f1490) = battle;
                for (int i = 0; i < m.at<int32_t>(battle + 0xc28); i++) {
                    const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(i) * 600;
                    if (!m.at<uint8_t>(o) || m.at<int32_t>(o + 0x14) != c.empire)
                        continue;
                    for (int k = 0; k < 0x14; k++)
                        space_battle_add_weapon(game, o, k, 1, m.at<int32_t>(m.at<uint32_t>(o + 0x28)));
                }
            }
            m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(saved) * 0x2dec;
            m.at<int32_t>(0xabb210) = saved;
        } else if (t == 0x77) {
            // (value, side, battle): the side's fighter orders (+0x40); the current
            // battle's pointer set from its index
            m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(m.at<int32_t>(0xabb210)) * 0x2dec;
            m.at<int32_t>(0xa9e708 + static_cast<uint32_t>(c.arg<int32_t>(1)) * 0x6c + static_cast<uint32_t>(c.arg<int32_t>(2)) * 0x2dec) =
                c.arg<int32_t>(0);
        } else {
            unported(game, c);
        }
    }
    // the battle screen's messages 0x44c..0x456
    for (int t; (t = cmds.next_in_range(0x44c, 0x456)) > 0;) {
        const Command& c = *cmds.take(t);
        if (t == 0x44f) {
            // SpaceBattle_SetWeaponMask(object, and, or) in the battle given, both the
            // current battle's index and pointer put back after
            const int saved = m.at<int32_t>(0xabb210);
            const int b = c.arg<int32_t>(3);
            m.at<int32_t>(0xabb210) = b;
            m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
            space_battle_set_weapon_mask(game, 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec, c.arg<int32_t>(0), c.arg<uint32_t>(1), c.arg<uint32_t>(2));
            m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(saved) * 0x2dec;
            m.at<int32_t>(0xabb210) = saved;
        } else {
            unported(game, c);
        }
    }
}

} // namespace

void net_step_commands(Game& game, StepCommands& cmds)
{
    colony_view_commands(game, cmds);
    research_commands(game, cmds);
    starmap_commands(game, cmds);
    design_commands(game, cmds);
    diplomacy_commands(game, cmds);
    spy_commands(game, cmds);               // Net_ReceiveSpyCommands
    budget_commands(game, cmds);            // Net_ReceiveBudgetCommands
    unported_range(game, cmds, 0x65, 0x6d); // Net_ProcessStoryCommands
    trade_buy_commands(game, cmds);
    space_battle_commands(game, cmds);      // Net_ProcessSpaceBattleCommands (0x6e..0x77, 0x44c..0x456)
    // what no processor polls (e.g. 0x400, polled by the starmap's register-ranged call)
    for (auto& c : cmds.list)
        if (!c.taken) {
            c.taken = true;
            unported(game, c);
        }
}

} // namespace ig2
