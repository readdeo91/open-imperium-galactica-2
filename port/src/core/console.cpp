#include "core/console.h"

#include "core/diplomacy.h"
#include "core/empires.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/research.h"
#include "core/colonies.h"
#include "core/story.h"
#include "core/story_lib.h"
#include "core/trade.h"
#include "core/tutorial.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <utility>
#include <string>
#include <strings.h>

namespace ig2 {

namespace {

uint32_t planet(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; }

} // namespace

void console_process_command(Game& game, const std::string& line)
{
    auto& m = game.mem;
    const char* c = line.c_str();
    if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame: /clearlog, /kick, /kill, the chat
        game.not_ported("Console_ProcessCommand: the network game's commands and chat");
    if (!m.at<uint8_t>(0x99c68d) && !m.at<uint8_t>(0x99c68c)) // g_DebugMode, g_CheatMode
        return;
    // the original's compares: _strcmpi for whole words, strnicmp with the length it
    // pushes for prefixes (some shorter than the word: "kil", "des", "dmea")
    const auto is = [&](const char* w) { return strcasecmp(c, w) == 0; };
    const auto pre = [&](const char* w, std::size_t n = 0) { return strncasecmp(c, w, n ? n : std::strlen(w)) == 0; };
    const auto num = [&](std::size_t at) { return std::atoi(line.size() > at ? c + at : ""); };
    const int player = m.at<int32_t>(0x6d2c68);
    const int cur_planet = m.at<int32_t>(0x982960), cur_fleet = m.at<int32_t>(0x990c24);
    const auto toggle_int = [&](uint32_t a) { m.at<int32_t>(a) = m.at<int32_t>(a) == 0; return m.at<int32_t>(a); };
    const auto toggle_byte = [&](uint32_t a) { m.at<uint8_t>(a) = m.at<uint8_t>(a) == 0; return static_cast<int>(m.at<uint8_t>(a)); };
    // the switches that show "<name>: %d" on the notice board in colour 7 (their GameLog
    // line is not kept). The int switches but dscenario and dspeed show (value == 0):
    // "AI: 0" when the AI was just switched off by g_Debug_AIDisabled = 1.
    const auto shown = [&](const char* text, int v) { ui_show_notice(game, text + std::to_string(v), 7); };
    const auto inv = [](int v) { return static_cast<int>(v == 0); };

    if (pre("debug", 6)) {
        m.at<int32_t>(0xa9ab90)++; // g_CheatToggleCount
        m.at<uint8_t>(0x99c68c) = m.at<uint8_t>(0x99c68c) == 0;
        // SyncMultiplayerState(0x3fd, "enabled/disabled cheat mode"): the text goes to the
        // other players (none in a single-player game)
    } else if (is("skirmish"))
        game.not_ported("Console skirmish: WriteConfigInt");
    else if (pre("story") || pre("s ")) { // a story started at once; after a '/', the debug step
        const std::size_t slash = line.find('/');
        if (slash != std::string::npos)
            m.at<int32_t>(0xba42b0) = num(slash + 1); // g_Story_DebugStep
        story_start(game, num(pre("s ") ? 2 : 5), true);
    }
    else if (pre("win", 3))
        story_win_mission(game, num(3), true);
    else if (pre("m "))
        add_empire_money(game, player, 0, static_cast<double>(num(2)));
    else if (pre("csekk", 5) || pre("keccs", 5))
        game.not_ported("Console csekk/keccs: the messages' missing files and voices reports");
    else if (pre("kill", 3))
        handle_empire_defeat(game, num(4));
    else if (pre("dest", 3)) // "des": also "destroy" and "desynch" end here
        story_remove_planet(game, cur_planet);
    else if (pre("vo1", 3))
        m.at<int32_t>(0x6c8120) = num(3); // g_Debug_RelationOverride1
    else if (pre("vo2", 3))
        m.at<int32_t>(0x6c8124) = num(3);
    else if (pre("saveterv", 8) || is("saveallterv"))
        game.not_ported("Console saveterv: Design_LogAsStoryDesign");
    else if (pre("armageddon", 10)) {
        for (int e = 1; e < 9; e++)
            if (e != player)
                handle_empire_defeat(game, e);
    } else if (is("over"))
        m.at<int32_t>(0x8ab6b8) = 2; // g_Net_DialogMode
    else if (is("r")) {
        // every item not done (status not 0 or 5, no 'c' mark) done, story event 0xd each
        for (int n = 192; n >= 1; n--) {
            const uint32_t st = 0x982d7d + static_cast<uint32_t>(n) * 0x114 + static_cast<uint32_t>(player);
            if (m.at<uint8_t>(st) != 0 && m.at<uint8_t>(st) != 5 && m.at<char>(st + 0x72) != 'c') {
                complete_research(game, player, n);
                story_trigger_special(game, 0xd, player, 5);
            }
        }
        research_update_unlocks(game);
    } else if (is("r2"))
        game.not_ported("Console r2: SyncMultiplayerState 0x31");
    else if (is("dirany"))
        toggle_int(0x9a3000); // g_Debug_ForeignFleetInfo
    else if (is("infoold"))
        toggle_byte(0x96df30);
    else if (is("asteroids"))
        toggle_byte(0xad2554);
    else if (is("spweditor")) {
        m.at<int32_t>(0x98fd50) = 0xb; // g_RequestedViewMode
        game.not_ported("Console spweditor: the space battle editor");
    } else if (pre("spwload ", 8) || pre("spwsave ", 8))
        game.not_ported("Console spwload/spwsave: the space battle editor's line-ups");
    else if (is("dmouse"))
        toggle_int(0x9a3020);
    else if (is("tradecheat"))
        toggle_byte(0xbc8000); // g_Cheat_TradeAll
    else if (is("ismerkedes")) {
        for (int e = 1; e < 9; e++) {
            m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player * 19 + e)) = 1; // g_EmpireDiscoveryMatrix
            diplomacy_on_empire_met(game, e, true);
        }
    } else if (pre("megismer ", 9)) {
        const int e = num(9);
        m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player * 19 + e)) = 1;
        diplomacy_on_empire_met(game, e, true);
    } else if (is("zold")) {
        toggle_byte(0x934da4); // g_Debug_ZoldSwap
        game.not_ported("Console zold: UIColour_BuildRamps");
    } else if (pre("sm "))
        story_new_message(game, num(3), 0);
    else if (pre("kozepre", 7))
        game.not_ported("Console kozepre: SetEmpireFocus on the selection");
    else if (pre("ctut", 4)) {
        tutorial_start_script(game, line.size() > 5 ? line.substr(5) : "", 0);
        m.at<uint8_t>(0xbc8064) = 1; // g_TutorialCounter
    } else if (pre("savetut", 7) || pre("mp2", 3))
        game.not_ported("Console savetut/mp2: the tutorial recorder");
    else if (pre("ms"))
        m.at<int32_t>(0x9fb3c4) = num(2); // g_MsgBlock_SpeedOverride
    else if (is("diranyfull"))
        toggle_int(0x9a3004);
    else if (is("dspwar"))
        toggle_int(0x9a2ffc);
    else if (is("dero"))
        toggle_int(0x9a2ff8);
    else if (is("dbattle"))
        shown("Battle: ", inv(toggle_int(0x9a3008)));
    else if (is("dgrbattle"))
        shown("Battle: ", inv(toggle_int(0x9a300c)));
    else if (is("doverrun"))
        shown("SP Overrun: ", inv(toggle_int(0x9a3010)));
    else if (is("dgroverrun"))
        shown("GR Overrun: ", inv(toggle_int(0x9a3014)));
    else if (is("shadow"))
        shown("Shadow of Obstacles: ", toggle_byte(0x6aeaa4));
    else if (is("ut"))
        shown("Ut: ", toggle_byte(0x824c4c));
    else if (is("arnyek"))
        shown("Shadow: ", toggle_byte(0x7f8aa9));
    else if (is("idojaras"))
        shown("Weather: ", toggle_byte(0x8249ec));
    else if (is("specfx"))
        shown("SpecFX: ", toggle_byte(0x809ab4));
    else if (is("radarrange"))
        shown("RadarRange: ", toggle_byte(0xb47564));
    else if (is("dresearch")) {
        shown("ResearchNeeded: ", inv(toggle_int(0x9a302c)));
        research_update_unlocks(game);
    } else if (is("dai"))
        shown("AI: ", inv(toggle_int(0x9a301c)));
    else if (is("dscenario"))
        shown("SaveScenario: ", toggle_int(0x9a303c));
    else if (is("dspeed"))
        shown("speed booster: ", toggle_int(0x9a3018));
    else if (is("alltankinv"))
        toggle_byte(0x833a45);
    else if (is("dscenedit"))
        shown("scenario edit: ", inv(toggle_int(0x9a3054)));
    else if (pre("xchg", 4)) {
        int a = 0, b = 0;
        if (std::sscanf(c + std::min<std::size_t>(4, line.size()), "%d %d", &a, &b) == 2)
            for (uint32_t off : {0x18u, 0x1cu})
                std::swap(m.at<int32_t>(planet(a) + off), m.at<int32_t>(planet(b) + off));
    } else if (pre("jump", 4)) {
        // every story timer that runs: N days (50 ticks each) nearer, at least 1 left
        const int days = num(4);
        for (int i = 0; i < m.at<int32_t>(0xba248c); i++) { // g_StoryTimer_Count
            int32_t& t = m.at<int32_t>(0xba0a1c + static_cast<uint32_t>(i) * 8);
            if (t > 0)
                t = days * 0x32 < t ? t - days * 0x32 : 1;
        }
    } else if (is("desynch"))
        game.not_ported("Console desynch: a GetRandom draw to force a desync (network)");
    else if (is("dsz")) {
        // the notice board's colours: 7, 3, 6, 2 (ebp, set by the "s " compare), 8
        static const std::pair<const char*, int> words[] = {{"elso", 7}, {"masodik", 3}, {"piros", 6}, {"feher", 2}, {"utolso", 8}};
        for (const auto& [w, col] : words)
            ui_show_notice(game, w, col);
    } else if (pre("dmeasure", 4))
        toggle_int(0x9a3040);
    else if (pre("ddip", 4)) {
        const int v = m.at<int32_t>(0x9a3024) = num(4);
        ui_show_notice(game, std::string("Dip valasz:") + " = " + (v == 0 ? "rnd" : v == 1 ? "no" : "yes"), 7);
    } else if (pre("dkem", 4)) {
        const int v = m.at<int32_t>(0x9a3028) = num(4);
        ui_show_notice(game, "Kem eredmeny:" + std::to_string(v), 7);
    } else if (is("mc") || is("mcm"))
        game.not_ported("Console mc/mcm: the memory manager's check (mcm also quits)");
    else if (pre("seten", 5)) {
        const int e = num(5);
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 2) { // g_EmpireControllerType: AI
            ui_show_notice(game, "You have changed your race", 7);
            m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(player)) = 2;
            m.at<int32_t>(0x6d2c68) = e;
            m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) = 1;
        }
        game.not_ported("Console seten: DesignUI_SelectFirstListed, ProcessAIAgents");
    } else if (pre("setgfx", 6)) {
        ui_show_notice(game, "You have changed your race gfx", 7);
        m.at<int32_t>(0x6d2c68) = num(6);
    } else if (pre("anim", 4)) { // a video's file, or its number in the story texts
        const std::size_t at = line.find_first_not_of(' ', 4);
        const int n = num(4);
        story_play_video(game, n != 0 ? game.keyed.get(6, n) : at == std::string::npos ? "" : line.substr(at));
    } else if (is("exception"))
        game.not_ported("Console exception: a write to address 0 (the crash handler's test)");
    else if (is("dbox"))
        toggle_int(0x9a3058);
    else if (pre("dmulti", 6))
        game.not_ported("Console dmulti: SyncMultiplayerState 0x403");
    else if (pre("dfelszin", 8) || pre("depuletek", 8))
        game.not_ported("Console dfelszin/depuletek: the colonies rebuilt (Planet_AssignColonyMaps, Planets_RelocateAllBuildings)");
    else if (pre("allweapons", 10)) {
        // SyncMultiplayerState(0x75, player, 0), then 0x3fd (player, "added all weapons")
        if (game.send_command) {
            const char* s = "added all weapons";
            game.send_command(0x75, m.at<int32_t>(0x6d2c68), {});
            game.send_command(0x3fd, m.at<int32_t>(0x6d2c68), {std::vector<uint8_t>(s, s + std::strlen(s) + 1)});
        }
    } else if (pre("destroy", 7))
        game.not_ported("Console destroy: the space battles' cheat (sync 0x76)");
    else if (pre("dcounter"))
        story_start_timer(game, num(8), 1);
    else if (is("dcol"))
        planet_colonize(game, cur_planet, player, m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)), 1, false, 0, 0);
    else if (is("ddelp")) {
        // the planet taken from its owner and off the map
        planet_change_owner(game, cur_planet, 0);
        std::memcpy(m.ptr(planet(cur_planet), 4), "n/a", 4);
        m.at<float>(planet(cur_planet) + 0x18) = -300.0f;
        m.at<float>(planet(cur_planet) + 0x1c) = -300.0f;
        for (uint32_t i = 0; i < 9; i++)
            m.at<int32_t>(planet(cur_planet) + 0xda + i * 4) = -1;
    } else if (is("ddelf"))
        fleet_delete(game, cur_fleet);
    else if (is("dres")) {
        const int item = m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(player) * 4); // g_EmpireActiveResearchID
        if (item != 0) {
            m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(player)) = 5;
            research_update_unlocks(game);
        }
    } else if (pre("dlakossag"))
        m.at<int32_t>(planet(cur_planet) + 0x28) = num(9) - 300 + game.crt.rand() % 600;
    else if (pre("dgazd"))
        m.at<int32_t>(planet(cur_planet) + 0x24) = num(5);
    else if (is("dgy"))
    {
        // SyncMultiplayerState(0x40f, player, 4, &g_CurrentPlanetID, 0)
        if (game.send_command) {
            const int32_t p = m.at<int32_t>(0x982960);
            std::vector<uint8_t> b(4);
            std::memcpy(b.data(), &p, 4);
            game.send_command(0x40f, m.at<int32_t>(0x6d2c68), {b});
        }
    }
    else if (is("dgo")) {
        // the selected fleet jumps to its target
        uint8_t* F = game.fleet(cur_fleet);
        int16_t order, kind;
        std::memcpy(&order, F + 0x40, 2);
        std::memcpy(&kind, F + 0x42, 2);
        if (order > 0) {
            float tx, ty;
            std::memcpy(&tx, F + 0x44, 4);
            std::memcpy(&ty, F + 0x48, 4);
            if (kind == 0) {
                std::memcpy(F + 0x30, F + 0x44, 4);
                std::memcpy(F + 0x34, F + 0x48, 4);
            } else if (kind == 1) {
                const int t = static_cast<int>(tx);
                std::memcpy(F + 0x30, game.fleet(t) + 0x30, 4);
                std::memcpy(F + 0x34, game.fleet(t) + 0x34, 4);
            } else {
                const int p = static_cast<int>(tx);
                std::memcpy(F + 0x30, m.ptr(planet(p) + 0x18, 4), 4);
                std::memcpy(F + 0x34, m.ptr(planet(p) + 0x1c, 4), 4);
            }
        }
    } else if (is("dfinish")) {
        // the buildings under construction on the planet finished
        auto& list = game.buildings.at(static_cast<std::size_t>(cur_planet));
        const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(cur_planet) * 4);
        for (int s = 1; s <= used && static_cast<std::size_t>(s) < list.size(); s++)
            if (list[static_cast<std::size_t>(s)].type() != 0 && list[static_cast<std::size_t>(s)].get<int16_t>(8) != 0)
                list[static_cast<std::size_t>(s)].set<int16_t>(8, 0);
    } else if (is("dfelejt")) {
        // every planet empires 1..8 know of forgotten (the unknown ones stay)
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++)
            if (m.at<int16_t>(planet(p) + 0xda) >= 0)
                for (uint32_t e = 0; e < 8; e++)
                    m.at<int16_t>(planet(p) + 0xda + e * 2) = 0;
    } else if (is("ddesnev") || is("dnames") || pre("dregen", 6))
        game.not_ported("Console ddesnev/dnames/dregen: the galaxy's names and colonies made again");
    else if (pre("dgenciv")) {
        if (m.at<uint8_t>(planet(cur_planet) + 0x20) != 0) {
            m.at<int32_t>(planet(cur_planet) + 0x28) = num(7) - 300 + game.crt.rand() % 600;
            colony_add_civilian_buildings(game, cur_planet);
            colony_add_power_plants(game, cur_planet);
        }
    } else if (pre("dgenmil"))
        game.not_ported("Console dgenmil: the forts placed (Random_Range, PlaceBuildingOnPlanet)");
    else if (pre("tervcolor"))
        game.not_ported("Console tervcolor: Story_SetDesignColor");
}

} // namespace ig2
