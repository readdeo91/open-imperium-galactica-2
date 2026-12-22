// One game: its memory image, random generators and the original's data files.
#pragma once

#include "core/archive.h"
#include "core/buildings.h"
#include "core/colony.h"
#include "core/diplomacy.h"
#include "core/globals.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/random.h"
#include "core/startup.h"
#include "core/text.h"

#include <filesystem>
#include <array>
#include <cstring>
#include <initializer_list>
#include <ctime>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace ig2 {

struct Game {
    Memory mem;
    CrtRand crt;      // the C runtime's rand() state, bound to g_CRT_holdrand in mem
    RandomTable rng;  // bound to g_RandomTable in mem
    WeightedPick pick{&g::WeightedPick_Count(mem), &g::WeightedPick_TotalWeight(mem)};
    DataFiles data;
    StringTable text;
    bool text_loaded = false; // LoadGameTextFiles has run (Game::load_game_dir)
    KeyedStrings keyed;
    std::vector<ColonySurface> colony_surfaces;      // g_ColonySurfaces (heap)
    std::vector<ColonyBackground> colony_backgrounds; // g_ColonyBackgrounds (heap)

    // g_Fleets (0x80 bytes each) and g_FleetUnits (6 bytes each): heap arrays grown
    // by realloc_or_array_resize; the counts are in the image.
    std::vector<std::array<uint8_t, 0x80>> fleets;
    std::vector<std::array<uint8_t, 6>> fleet_units;
    void resize_fleets(int n);
    void resize_fleet_units(int n);
    uint8_t* fleet(int i) { return fleets.at(static_cast<std::size_t>(i)).data(); }
    uint8_t* fleet_unit(int i) { return fleet_units.at(static_cast<std::size_t>(i)).data(); }
    // g_EmpireUnitDesigns[empire]: each empire's unit designs (core/designs.h), heap.
    std::vector<std::vector<std::array<uint8_t, 0x84>>> unit_designs = std::vector<std::vector<std::array<uint8_t, 0x84>>>(19);
    uint8_t* design(int empire, int i)
    {
        return unit_designs.at(static_cast<std::size_t>(empire)).at(static_cast<std::size_t>(i)).data();
    }
    // Each planet's ground battle units (g_PlanetData[i] +0x330/+0x188, heap), index = planet - 1.
    std::vector<PlanetGroundUnits> ground_units = std::vector<PlanetGroundUnits>(200);
    // g_ColonyGround_ProximityGrid (heap, 200 x 200 per planet, built on first use)
    std::vector<std::vector<int8_t>> proximity_grids = std::vector<std::vector<int8_t>>(256);
    // The colony path maps (g_PathMaps record of each planet at 0x822d8c + planet * 0x24,
    // +8..+0x14 heap): maps 1..4 of 200 x 200 shorts, one after another, index = planet.
    // Built by PathMap_Build from the terrain and the surface alone, so a game loaded
    // with the built flag (+0x20) set and no maps here builds them again on first use.
    std::vector<std::vector<uint16_t>> path_maps = std::vector<std::vector<uint16_t>>(256);
    // GrWar_FindEnemyInRange's reads past a smaller enemy's member list (heap memory,
    // ig2source bugs.md): when a recording gave them (the checker's S lines), the values
    // in order (enemy group, value, the reader's member count); else the port picks
    // with 0 and 0x7fffffff and stops when the picks differ.
    bool stray_members_known = false;
    std::deque<std::array<int32_t, 3>> stray_members;

    // Image slots that hold a heap pointer in the original (CStrings, lists): the
    // port marks them (0 or a non-zero marker) and keeps the object itself in Game.
    std::vector<uint32_t> heap_slots;
    void heap_pointer(uint32_t addr, bool non_null);
    // g_Colony_EffectObjectList (0x821e04): the colony view's wreck markers (vtable
    // 0x67e3c0, 0x24 bytes), newest first; the port keeps each one's fade counter
    // (+0x20) and marks the image slot. colony_wrecks_planet: the planet on screen
    // when they were made (the screen frees them on entering or leaving it), -1 when
    // made off the colony screens (a self-destruct; freed when one is entered).
    std::vector<int32_t> colony_wrecks;
    int colony_wrecks_planet = 0;
    // The screen showing, when a checker knows it (its tick vectors' view) and keeps
    // g_CurrentViewMode as the start state left it; -1: g_CurrentViewMode.
    int screen_view = -1;
    // g_SpaceBattleSpeech (0xad2514): each phrase's rest (+8) by voice 1..9 and phrase
    // 1..10: 10 when spoken, one less every 11 frames of the battle screen
    std::array<std::array<int8_t, 11>, 10> battle_speech_rest{};
    std::vector<std::string> mafia_names; // g_MafiaBuildingNames (64 CStrings)
    std::vector<struct DiploSpecial> diplo_specials;
    std::vector<uint8_t> message_animations; // g_MessageAnimations_Buffer
    std::vector<std::string> info_strings;   // g_InfoStr_Text
    std::vector<std::pair<int32_t, std::string>> game_info_texts; // g_GameInfo_Texts
    // g_GameInfo_Active (count g_GameInfo_ActiveCount, at most g_GameInfo_ActiveMax):
    // the info lines shown now, 0xc bytes each (+0 id, +4 CString, +8 value).
    struct GameInfoActive {
        int32_t id = 0;
        std::string text;
        int32_t value = 0;
    };
    std::vector<GameInfoActive> game_info_active;
    std::array<std::string, 8> notice_lines; // g_Notice_Lines (CStrings): the notice board
    // g_FleetWaypoints (0xc bytes each, count g_FleetWaypointCount): heap, kept for
    // the original's saves (the port's fleets do not use them yet).
    std::vector<std::array<uint8_t, 0xc>> fleet_waypoints;
    // The story engine's heap lists, (id, value) pairs. The image holds their counts
    // and, in the pointer slots, Game::heap_pointer markers (core/story.cpp keeps them).
    struct StoryLists {
        // g_MissionLookupTable / g_MissionDataPtrs (count g_MissionCounts), by mission id & 0xff
        std::array<std::vector<std::pair<int32_t, int32_t>>, 256> missions;
        std::vector<std::pair<int32_t, int32_t>> history; // g_StoryHistoryIDs / Values
        std::vector<std::pair<int32_t, int32_t>> pending; // g_StoryPending_IDs / Flags
        std::vector<std::pair<int32_t, int32_t>> viewed;  // g_StoryMsg_ViewedIDs / Values
        // not in the original's saves (empty between passes):
        std::vector<std::pair<int32_t, int32_t>> end_queue; // g_StoryEndQueue_IDs / Values
        std::vector<std::pair<int32_t, int32_t>> special;   // g_Story_DoneResearchQueue_Empire / _Item
    };
    StoryLists story_lists;
    // time(0) for the original's srand(time(0)) calls (a check sets it to the
    // recording's).
    // DesignUI_BuildDesignList: the design screen's list, rebuilt by the design commands
    // when the player's design screen is up (set by the front end)
    std::function<void()> design_list_rebuild;
    // UpdateGroundWarObjects (0x4188b0): a new ground unit's models, made by
    // AddTankToPlanet, AddTurretToPlanet and GrWar_PlaceMine when its planet is on the
    // colony screen (set by the front end)
    std::function<void(GroundUnit&)> ground_war_objects;
    // Building_FinishConstruction (0x433680)'s colony view part (set by the front end)
    std::function<void(int slot)> building_finished;
    // ColonyView_AddBuilding (0x44b2f0), from Planet_AddBuilding (set by the front end)
    std::function<void(int slot)> building_added;
    // ColonyView_RemoveBuilding (0x44b830)'s screen part, from RemoveBuildingFromPlanet
    // (set by the front end)
    std::function<void(int slot, int type, int x, int y)> building_removed;
    // CreateVisualEffect of UnitGroup_UpdateSmokeAndPulse: a damaged unit's smoke on
    // the colony screen (set by the front end)
    std::function<void(const GroundSmoke&)> ground_war_smoke;
    // ResearchUI_ToggleDoubleMoney: the tutorial's <DOUBLEGOMB ON> (set by the front end)
    std::function<void()> research_toggle_double_money;
    // RefreshCurrentPlanetUI (0x55a5e0): every screen's drop-down list closed (set by
    // the front end; Planet_ChangeOwner calls it for the current planet)
    std::function<void()> refresh_current_planet_ui;
    // SyncMultiplayerState from the core (the console): the command's type, empire and
    // arguments (each its bytes), into the front end's outgoing buffer. Unset: dropped.
    std::function<void(int type, int empire, const std::vector<std::vector<uint8_t>>& args)> send_command;
    // SyncMultiplayerState(type, empire, 4, &a, 4, &b, ..., 0) from the simulation: each
    // argument an int32. Dropped without send_command: the checks take every command,
    // these included, from the recording's step.
    void send_ints(int type, int empire, std::initializer_list<int32_t> args)
    {
        if (!send_command)
            return;
        std::vector<std::vector<uint8_t>> a;
        for (int32_t v : args) {
            std::vector<uint8_t> b(4);
            std::memcpy(b.data(), &v, 4);
            a.push_back(std::move(b));
        }
        send_command(type, empire, a);
    }
    // The tutorial's script (malloc(size + 100) in the original) and its <PLAYMOUSE>
    // recording: 0x24 bytes a frame (core/tutorial.cpp)
    std::vector<uint8_t> tutorial_script;
    std::vector<uint8_t> tutorial_mouse;
    std::function<uint32_t()> wall_clock = [] { return static_cast<uint32_t>(std::time(nullptr)); };

    // Where the game writes its saves (the half-year autosave: save24.ig2save); with
    // none (the checks) no file is written.
    std::filesystem::path save_dir;
    // The game folder (the original's working directory: Debug_LoadInitFile's init\init)
    std::filesystem::path game_dir;
    // init/config (InitializeApplication's g_InitConfig): read by open_game_dir
    InitConfig init_config;
    // The options' registry key as a file (the program sets its name; app/main.cpp)
    Registry registry;

    // g_Scenario_LoadError (0xa9d4d0, a CString): Scenario_LoadFile's last error
    std::string scenario_load_error;
    // g_Scenario_DescriptionText (0x9d37f8, malloc'd; the image slot is marked):
    // the started scenario's description lines joined (Scenario_JoinDescription)
    std::string scenario_description;

    // Steps of the original that the port skips for now (named once each).
    std::vector<std::string> missing;
    void not_ported(const std::string& what);

    // g_Planet_Buildings: each planet's building records (heap), index = planet 0..200.
    std::vector<std::vector<BuildingRecord>> buildings = std::vector<std::vector<BuildingRecord>>(201);

    Game()
    {
        rng.bind(&g::RandomTable(mem, 0));
        crt.bind(&g::CRT_holdrand(mem));
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // Loads ig2nt.exe's data and mounts the data files from the game folder, then
    // loads the string tables as InitializeApplication does.
    void open_game_dir(const std::filesystem::path& dir);
};

} // namespace ig2
