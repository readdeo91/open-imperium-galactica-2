// The game program: loads a save of the original (or the port's own) and runs it,
// or without a save starts in the main menu (view 15), with the original's main
// loop (app/mainloop.cpp): the screen switch, the mouse and key handling, a UI
// tick every 10 ms and a game tick every 50 ms.
//
//   ig2 GAME_DIR [SAVE | loadN] [demomode] [--save-dir DIR]
//
// GAME_DIR is the original's folder (ig2nt.exe, ig2.ini, Data, ...). SAVE is an
// original save (.sav) or the port's (.ig2save, convert_save); loadN is the
// original's switch, slot N of the save folder; without either the main menu opens.
// The saves (the options screen's and the half-year autosave) go to --save-dir, by
// default GAME_DIR/Saves.
//
// The keys are the original's: Space or P pauses, 1 2 3 set the speed, F1..F11 open
// the screens (F2 the starmap), Esc the options (and back), the camera keys (arrows,
// numpad + and -, = and -). The mouse at the screen's edge scrolls; a left click
// selects a fleet or planet.
#include "app/mainloop.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/original_save.h"
#include "core/save.h"
#include "core/startup.h"
#include "ui/outbox.h"
#include "ui/assets.h"
#include "ui/device.h"
#include "ui/draw2d.h"
#include "core/notify.h"
#include "ui/elements.h"
#include "ui/options.h"
#include "ui/placeholder.h"
#include "ui/topbar.h"
#include "ui/scene.h"
#include "ui/starmap.h"
#include "ui/colony.h"
#include "ui/messages.h"
#include "ui/design.h"
#include "ui/spies.h"
#include "ui/diplomacy.h"
#include "ui/space_battle.h"
#include "ui/trade.h"
#include "ui/help.h"
#include "ui/main_menu.h"
#include "ui/options_screen.h"
#include "ui/info.h"
#include "ui/research.h"
#include "ui/screen.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <unistd.h>

namespace {

std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: ig2 GAME_DIR [SAVE | loadN] [demomode] [--save-dir DIR] (DIR: GAME_DIR/Saves by default)\n");
        return 2;
    }
    const std::filesystem::path game_dir = argv[1];
    std::filesystem::path save_file;
    std::filesystem::path save_dir;
    // WinMain's switches (without regard to case): "load<N>" (strnicmp of 4, atoi of
    // the rest; the last one counts, a slot under 1 is ignored), "demomode" (IsStringInTableCI:
    // g_DemoMode). "profile" (a change to the developers' /program/ig2) is not ported.
    int load_slot = -1;
    bool demo_mode = false;
    for (int i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--save-dir" && i + 1 < argc)
            save_dir = argv[++i];
        else if (lower(a.substr(0, 4)) == "load" && !std::filesystem::exists(a))
            load_slot = std::atoi(a.c_str() + 4);
        else if (lower(a) == "demomode")
            demo_mode = true;
        else if (save_file.empty())
            save_file = a;
    }
    if (save_dir.empty())
        save_dir = game_dir / "Saves";
    if (save_file.empty() && load_slot >= 1) {
        // ProcessGameSaveLoad(N): saves/save<N>.sav; the port's own save of the slot
        // (save<N>.ig2save, the options screen's) first
        const std::filesystem::path own = save_dir / ("save" + std::to_string(load_slot) + ".ig2save");
        save_file = std::filesystem::exists(own) ? own : game_dir / "Saves" / ("save" + std::to_string(load_slot) + ".sav");
    }
    // InitializeApplication: without ig2.ini the original offers setup.exe (not here)
    std::filesystem::path ini = game_dir / "ig2.ini";
    if (std::filesystem::is_directory(game_dir))
        for (const auto& e : std::filesystem::directory_iterator(game_dir))
            if (lower(e.path().filename().string()) == "ig2.ini")
                ini = e.path();
    if (!std::filesystem::exists(ini)) {
        std::fprintf(stderr, "ig2: IG2.INI is missing! You haven't run SETUP yet!\n");
        return 1;
    }

    auto game = std::make_unique<ig2::Game>();
    try {
        game->open_game_dir(game_dir);
        ig2::read_ig2_ini(game->mem, ini); // Global_Init_Step1
        if (demo_mode)
            game->mem.at<uint8_t>(0x99c68e) = 1; // g_DemoMode
        // without a save the program starts in the main menu (WinMain: view 15) on a
        // game not set up yet
        if (save_file.empty())
            ;
        else if (lower(save_file.extension().string()) == ".sav")
            ig2::load_original_save(*game, save_file);
        else
            ig2::load_game(*game, save_file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ig2: %s\n", e.what());
        return 1;
    }
    // without --save-dir the port's saves go beside the original's, into the game's
    // Saves folder (save<N>.ig2save; the slot list reads them before save<N>.sav)
    game->save_dir = save_dir;
    ig2::ui::options_set_defaults(*game);
    // InitializeApplication's Options_LoadFromRegistry: the registry key is a file in the
    // game folder
    game->registry.file = game_dir / "ig2port-registry.txt";
    game->registry.load();
    ig2::ui::options_load_from_registry(*game);
    ig2::Memory& m = game->mem;
    game->screen_view = -1; // the simulation reads g_CurrentViewMode

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    // InitializeDisplayMode's EnumZBufferFormats callback (0x46bf10) stops at the first
    // 16-bit z-buffer: the overlapping radar rings and the like compare their depths
    // at that precision
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    // debugging: IG2_MINIMIZED starts the window minimized (scripted runs and shots
    // without the window coming to the front)
    SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (std::getenv("IG2_MINIMIZED"))
        window_flags |= SDL_WINDOW_MINIMIZED;
    SDL_Window* window = SDL_CreateWindow("Imperium Galactica II", 1024, 768, window_flags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    // the game draws its own cursor (MOUSE.BMP, Game_DrawFrame)
    SDL_HideCursor();
    ig2::ui::Device dev;
    try {
        dev.init(window);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ig2: %s\n", e.what());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    ig2::ui::Assets assets(game->data, dev);
    ig2::ui::Scene scene(dev, assets, m);
    ig2::ui::Draw2D draw(dev, assets, m);
    ig2::ui::UIPrims prims(*game, dev);
    ig2::ui::Text text(*game, dev, assets);
    ig2::ui::TopBar top_bar(*game, draw, text);
    ig2::ui::Starmap starmap(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::Colony colony(*game, scene, assets, draw, prims, text, top_bar);
    colony.set_starmap(&starmap);
    ig2::ui::Research research(*game, scene, assets, draw, prims, text, top_bar);
    game->research_toggle_double_money = [&research] { research.toggle_double_money(); };
    game->refresh_current_planet_ui = [g = game.get()] { ig2::ui::refresh_current_planet_ui(*g); };
    game->send_command = [g = game.get()](int type, int empire, const std::vector<std::vector<uint8_t>>& args) {
        ig2::ui::sync_multiplayer_command(*g, type, empire, args);
    };
    research.set_starmap(&starmap);
    top_bar.go_to_tech = [&](int tech) { research.go_to_tech(tech); };
    ig2::ui::Messages messages(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::Info info(*game, scene, assets, draw, prims, text, top_bar);
    info.set_starmap(&starmap);
    ig2::ui::Design design(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::Trade trade(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::Spies spies(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::Diplomacy diplomacy(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::SpaceBattle space_battle(*game, scene, assets, draw, prims, text, top_bar);
    space_battle.set_starmap(&starmap);
    ig2::ui::Help help(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::OptionsScreen options(*game, scene, assets, draw, prims, text, top_bar);
    ig2::ui::MainMenu main_menu(*game, scene, assets, draw, prims, text, top_bar);
    options.game_dir = game_dir;
    top_bar.create_elements(); // InitializeGameSimulation_Alt's TopBar_CreateUIElements
    if (std::getenv("IG2_CHEAT")) // debugging: g_CheatMode
        m.at<uint8_t>(0x99c68c) = 1;
    if (std::getenv("IG2_DEBUG")) // debugging: g_DebugMode (the console line, the version text)
        m.at<uint8_t>(0x99c68d) = 1;
    if (const char* n = std::getenv("IG2_NOTIFY")) // debugging: AddGameMessage(n) of uzenet.txt, %1 "TEST"
        ig2::add_game_message(*game, std::atoi(n), "TEST", true, false);
    if (std::getenv("IG2_VERBOSE"))
        std::fprintf(stderr, "camera x %g y %g zoom %g rotation %g tilt %g; planets %d/%d fleets %d player %d view %d planet %d fleet %d\n",
                     m.at<float>(0x990a5c), m.at<float>(0x993a24), m.at<float>(0x992c6c), m.at<float>(0x990b00), m.at<float>(0x993f00),
                     m.at<int32_t>(0x6d2cf4), m.at<int32_t>(0x993f04), m.at<int32_t>(0x993a58), m.at<int32_t>(0x6d2c68),
                     m.at<int32_t>(0x999f5c), m.at<int32_t>(0x982960), m.at<int32_t>(0x990c24));
    if (const char* n = std::getenv("IG2_STORYMSG")) {
        // debugging: a story message (Story_NewMessage's record, not its call) of each
        // message index record listed ("3,17": records 3 and 17), dated now, not done
        int count = 0;
        for (const char* p = n; *p;) {
            const int rec = std::atoi(p);
            const uint32_t r = 0x9dd468 + static_cast<uint32_t>(count) * 0x88; // g_StoryMsg_ID
            m.at<int32_t>(r) = m.at<int32_t>(0x9e3100 + static_cast<uint32_t>(rec) * 0x44); // g_MsgIndex_ID
            m.at<uint8_t>(r + 4) = 0;
            m.at<uint8_t>(r + 5) = 0;
            m.at<int32_t>(r + 8) = 0;
            m.at<int32_t>(r + 0xc) = m.at<int32_t>(0x993a14); // the game's clock
            count++;
            while (*p && *p != ',')
                p++;
            if (*p == ',')
                p++;
        }
        m.at<int32_t>(0x9e09a8) = count; // g_StoryMsg_Count
    }
    if (std::getenv("IG2_VERBOSE")) {
        std::fprintf(stderr, "story messages %d, message index %d\n", m.at<int32_t>(0x9e09a8), m.at<int32_t>(0x9f3abc));
        for (int i = 0; i < m.at<int32_t>(0x9f3abc) && i < 400; i++) {
            const uint32_t r = 0x9e3100 + static_cast<uint32_t>(i) * 0x44;
            std::fprintf(stderr, "  index %d: id %d conv %d auto %d %s\n", i, m.at<int32_t>(r), m.at<uint8_t>(r + 4), m.at<uint8_t>(r + 5),
                         ig2::mem_cstr(m, r + 7, 20).c_str());
        }
    }
    dev.begin_frame(); // the screen's size for the set-up
    m.at<int32_t>(0x830794) = dev.width();  // g_ScreenWidth
    m.at<int32_t>(0x830790) = dev.height(); // g_ScreenHeight
    // The original runs full screen, so its cursor is always on the screen. In a window
    // the cursor starts (and goes back, on leaving the window) at the centre; otherwise
    // the last position (0, 0 before the mouse first moves) scrolls the map
    // (Starmap_EdgeScroll).
    m.at<int32_t>(0x6e175c) = 320; // g_MouseX
    m.at<int32_t>(0x6e1760) = 240; // g_MouseY
    m.at<int32_t>(0xa03b7c) = 320; // g_LastMouseX
    m.at<int32_t>(0xa03b78) = 240; // g_LastMouseY

    ig2::app::MainLoop loop(*game, window, dev, top_bar, text);
    loop.draw2d = &draw;
    loop.set_screen(2, &starmap);
    loop.set_screen(3, &colony);
    loop.set_screen(4, &research);
    loop.set_screen(5, &design);
    loop.set_screen(8, &trade);
    loop.set_screen(7, &spies);
    loop.set_screen(6, &diplomacy);
    loop.set_screen(1, &help);
    loop.set_screen(9, &info);
    loop.set_screen(10, &messages);
    loop.set_screen(13, &options);
    loop.set_screen(11, &space_battle);
    loop.set_screen(15, &main_menu);
    std::vector<std::unique_ptr<ig2::ui::Placeholder>> placeholders;
    for (int v = 1; v <= 16; v++)
        if (v != 1 && v != 2 && v != 3 && v != 4 && v != 5 && v != 6 && v != 7 && v != 8 && v != 9 && v != 10 && v != 11 && v != 12 && v != 13 && v != 15) {
            placeholders.push_back(std::make_unique<ig2::ui::Placeholder>(*game, dev, text, v));
            loop.set_screen(v, placeholders.back().get());
        }
    loop.camera_keys = [&] { starmap.camera_keys(); };
    loop.edge_scroll = [&] { starmap.edge_scroll(); };
    starmap.update_game_logic = [&] { loop.nested_update_game_logic(); };
    starmap.draw_frame = [&] { loop.nested_draw_frame(); };
    research.update_game_logic = [&] { loop.nested_update_game_logic(); };
    research.draw_frame = [&] { loop.nested_draw_frame(); };
    messages.update_game_logic = [&] { loop.nested_update_game_logic(); };
    messages.draw_frame = [&] { loop.nested_draw_frame(); };
    info.update_game_logic = [&] { loop.nested_update_game_logic(); };
    info.draw_frame = [&] { loop.nested_draw_frame(); };
    design.update_game_logic = [&] { loop.nested_update_game_logic(); };
    design.draw_frame = [&] { loop.nested_draw_frame(); };
    trade.update_game_logic = [&] { loop.nested_update_game_logic(); };
    trade.draw_frame = [&] { loop.nested_draw_frame(); };
    spies.update_game_logic = [&] { loop.nested_update_game_logic(); };
    spies.draw_frame = [&] { loop.nested_draw_frame(); };
    diplomacy.update_game_logic = [&] { loop.nested_update_game_logic(); };
    diplomacy.draw_frame = [&] { loop.nested_draw_frame(); };
    help.update_game_logic = [&] { loop.nested_update_game_logic(); };
    help.draw_frame = [&] { loop.nested_draw_frame(); };
    options.update_game_logic = [&] { loop.nested_update_game_logic(); };
    options.draw_frame = [&] { loop.nested_draw_frame(); };
    options.main_menu_scene = [&] { main_menu.update_scene(); };
    main_menu.update_game_logic = [&] { loop.nested_update_game_logic(); };
    main_menu.draw_frame = [&] { loop.nested_draw_frame(); };
    main_menu.exit_program = [&] { loop.request_exit(); };
    loop.menu_go_back = [&] { main_menu.go_back(); };
    loop.menu_confirm_edit = [&] { main_menu.confirm_text_edit(); };
    loop.menu_cancel_edit = [&] { main_menu.cancel_text_edit(); };
    loop.options_save_named = [&] { options.save_named_game(); };
    loop.options_cancel_save_name = [&] { options.cancel_save_name(); };
    options.load_save = [&](const std::filesystem::path& file) {
        // the options screen's load: the program started again on the save (a Game
        // cannot be swapped under the screens)
        std::vector<std::string> args = {argv[0], game_dir.string(), file.string()};
        if (!save_dir.empty()) {
            args.push_back("--save-dir");
            args.push_back(save_dir.string());
        }
        std::vector<char*> cargs;
        for (std::string& a : args)
            cargs.push_back(a.data());
        cargs.push_back(nullptr);
        SDL_DestroyWindow(window);
        SDL_Quit();
        unsetenv("IG2_INPUT"); // the scripted input was this run's
        execv("/proc/self/exe", cargs.data());
        std::fprintf(stderr, "ig2: could not start again on %s\n", file.string().c_str());
        std::exit(1);
    };
    loop.design_end_name_edit = [&] { design.end_name_edit(); };
    loop.design_cancel_edit = [&] { design.cancel_edit(); };
    game->design_list_rebuild = [&] { design.rebuild_list(); };
    loop.set_shot(std::getenv("IG2_SHOT"));
    loop.set_input(std::getenv("IG2_INPUT"));
    // g_Startup_InitialViewMode (the starmap unless ig2.ini's startscreen says otherwise)
    // (WinMain: without "load" on the command line, the main menu, view 15)
    if (save_file.empty())
        loop.run(15, false);
    else
        loop.run(m.at<int32_t>(0x710650) > 0 ? m.at<int32_t>(0x710650) : 2);
    if (std::getenv("IG2_VERBOSE"))
    {
        // (no fleets before a game starts: a zeroed record)
        static uint8_t none[0x80] = {};
        const auto fi = static_cast<std::size_t>(m.at<int32_t>(0x990c24));
        uint8_t* f = fi < game->fleets.size() ? game->fleet(static_cast<int>(fi)) : none;
        float tx, ty;
        std::memcpy(&tx, f + 0x44, 4);
        std::memcpy(&ty, f + 0x48, 4);
        std::fprintf(stderr, "clock %d view %d planet %d fleet %d (order %d/%d target %g %g) message \"%s\"\n", m.at<int32_t>(0x993a14),
                     m.at<int32_t>(0x999f5c), m.at<int32_t>(0x982960), m.at<int32_t>(0x990c24), *reinterpret_cast<int16_t*>(f + 0x40),
                     *reinterpret_cast<int16_t*>(f + 0x42), tx, ty, ig2::mem_cstr(m, 0xad4218, 100).c_str());
        // the shown UI elements (flag 0x40 clear) with a size
        for (int n = 0; n < 0x60; n++) {
            const uint32_t r = 0xa03b98 + static_cast<uint32_t>(n + 0x1e) * 0x80;
            if (m.at<int32_t>(r + 8) > 0 && !(m.at<uint32_t>(r + 0x78) & 0x40))
                std::fprintf(stderr, "element %d: %d %d %d %d\n", n, m.at<int32_t>(r), m.at<int32_t>(r + 4),
                             m.at<int32_t>(r + 8), m.at<int32_t>(r + 0xc));
        }
    }
    dev.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
