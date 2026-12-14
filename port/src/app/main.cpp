// The game program: loads a save of the original (or the port's own) and runs it on
// the starmap, with the original's timing (MainGameLoop_Update 0x4c1140): a UI tick
// every 10 ms, a game tick every 50 ms (a simulation step unless paused), both
// catching up at most 500 ms.
//
//   ig2 GAME_DIR SAVE [--save-dir DIR]
//
// GAME_DIR is the original's folder (ig2nt.exe, Data, ...). SAVE is an original save
// (.sav) or the port's (.ig2save, convert_save). With --save-dir the half-year
// autosave is written there; without it nothing is written.
//
// Until the top bar is drawn its time buttons are on keys: Space pauses, 1 2 3 set
// the speed. The camera keys are the original's (arrows, numpad + and -, = and -);
// the mouse at the screen's edge scrolls; a left click selects a fleet or planet.
#include "core/commands.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/original_save.h"
#include "core/save.h"
#include "core/tick.h"
#include "ui/assets.h"
#include "ui/device.h"
#include "ui/draw2d.h"
#include "core/notify.h"
#include "ui/elements.h"
#include "ui/options.h"
#include "ui/topbar.h"
#include "ui/scene.h"
#include "ui/starmap.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

// SDL keys to the Windows virtual-key codes the original's handlers take
int virtual_key(SDL_Keycode k)
{
    switch (k) {
    case SDLK_LEFT: return 0x25;
    case SDLK_UP: return 0x26;
    case SDLK_RIGHT: return 0x27;
    case SDLK_DOWN: return 0x28;
    case SDLK_KP_PLUS: return 0x6b;
    case SDLK_KP_MINUS: return 0x6d;
    default: return 0;
    }
}

int character(SDL_Keycode k)
{
    if (k == SDLK_EQUALS)
        return '=';
    if (k == SDLK_MINUS)
        return '-';
    return 0;
}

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
    if (argc < 3) {
        std::fprintf(stderr, "usage: ig2 GAME_DIR SAVE [--save-dir DIR]\n");
        return 2;
    }
    const std::filesystem::path game_dir = argv[1];
    const std::filesystem::path save_file = argv[2];
    std::filesystem::path save_dir;
    for (int i = 3; i + 1 < argc; i++)
        if (std::string(argv[i]) == "--save-dir")
            save_dir = argv[i + 1];

    auto game = std::make_unique<ig2::Game>();
    try {
        game->open_game_dir(game_dir);
        if (lower(save_file.extension().string()) == ".sav")
            ig2::load_original_save(*game, save_file);
        else
            ig2::load_game(*game, save_file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ig2: %s\n", e.what());
        return 1;
    }
    game->save_dir = save_dir;
    ig2::ui::options_set_defaults(*game);
    ig2::Memory& m = game->mem;
    m.at<int32_t>(0x99c008) = 2; // g_CurrentViewMode: the starmap
    game->screen_view = 2;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window* window = SDL_CreateWindow("Imperium Galactica II", 1024, 768, SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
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
    top_bar.create_elements(); // InitializeGameSimulation_Alt's TopBar_CreateUIElements
    if (std::getenv("IG2_CHEAT")) // debugging: g_CheatMode
        m.at<uint8_t>(0x99c68c) = 1;
    if (const char* n = std::getenv("IG2_NOTIFY")) // debugging: AddGameMessage(n) of uzenet.txt, %1 "TEST"
        ig2::add_game_message(*game, std::atoi(n), "TEST", true, false), std::fprintf(stderr, "queue %d [%s] lang %d\n", m.at<int32_t>(0xa9dc54), &m.at<char>(0xa9d908), m.at<int32_t>(0x6d2c60));
    if (std::getenv("IG2_VERBOSE"))
        std::fprintf(stderr, "camera x %g y %g zoom %g rotation %g tilt %g; planets %d/%d fleets %d player %d view %d planet %d fleet %d\n",
                     m.at<float>(0x990a5c), m.at<float>(0x993a24), m.at<float>(0x992c6c), m.at<float>(0x990b00), m.at<float>(0x993f00),
                     m.at<int32_t>(0x6d2cf4), m.at<int32_t>(0x993f04), m.at<int32_t>(0x993a58), m.at<int32_t>(0x6d2c68),
                     m.at<int32_t>(0x999f5c), m.at<int32_t>(0x982960), m.at<int32_t>(0x990c24));
    dev.begin_frame(); // the screen's size for the set-up
    starmap.init();
    // The original runs full screen, so its cursor is always on the screen. In a window
    // the cursor starts (and goes back, on leaving the window) at the centre; otherwise
    // the last position (0, 0 before the mouse first moves) scrolls the map
    // (Starmap_EdgeScroll).
    starmap.mouse_move(320, 240);
    if (std::getenv("IG2_VERBOSE"))
        std::fprintf(stderr, "clock %d paused %d speed %d\n", m.at<int32_t>(0x993a14), m.at<uint8_t>(0x990cf9), m.at<int32_t>(0x99bf40));

    std::vector<std::string> missing_seen;
    const auto report_missing = [&] {
        for (const auto& w : game->missing)
            if (std::find(missing_seen.begin(), missing_seen.end(), w) == missing_seen.end()) {
                missing_seen.push_back(w);
                std::fprintf(stderr, "not ported: %s\n", w.c_str());
            }
        game->missing.clear();
    };
    report_missing();

    std::string stopped; // the core threw: time stands still, the screen goes on
    uint64_t now = SDL_GetTicks();
    uint64_t ui_tick = now, game_tick = now; // g_UI_CurrentRenderTick, g_UI_LastRenderTick
    bool running = true;
    std::string title;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            case SDL_EVENT_WINDOW_FOCUS_LOST: starmap.mouse_move(320, 240); break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: {
                const bool down = e.type == SDL_EVENT_KEY_DOWN;
                if (down && e.key.key == SDLK_ESCAPE) {
                    running = false;
                    break;
                }
                if (down && !e.key.repeat) {
                    if (e.key.key == SDLK_SPACE)
                        ig2::ui::top_bar_time_button(*game, 2);
                    else if (e.key.key >= SDLK_1 && e.key.key <= SDLK_3)
                        ig2::ui::top_bar_time_button(*game, 3 + static_cast<int>(e.key.key - SDLK_1));
                }
                if (!e.key.repeat || !down)
                    starmap.key(virtual_key(e.key.key), character(e.key.key), down);
                break;
            }
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                float fx = 0, fy = 0;
                if (e.type == SDL_EVENT_MOUSE_MOTION)
                    fx = e.motion.x, fy = e.motion.y;
                else
                    fx = e.button.x, fy = e.button.y;
                // window points to the 640x480 units of the letterboxed screen
                int ww = 0, wh = 0, pw = 0, ph = 0;
                SDL_GetWindowSize(window, &ww, &wh);
                SDL_GetWindowSizeInPixels(window, &pw, &ph);
                const float px = fx * static_cast<float>(pw) / static_cast<float>(std::max(ww, 1));
                const float py = fy * static_cast<float>(ph) / static_cast<float>(std::max(wh, 1));
                const float x0 = static_cast<float>((pw - dev.width()) / 2), y0 = static_cast<float>((ph - dev.height()) / 2);
                const int ux = std::clamp(static_cast<int>((px - x0) * 640.0f / static_cast<float>(dev.width())), 0, 639);
                const int uy = std::clamp(static_cast<int>((py - y0) * 480.0f / static_cast<float>(dev.height())), 0, 479);
                starmap.mouse_move(ux, uy);
                // the main loop's UI_FindElementAtMouse: g_UI_HoverElementID and
                // g_UI_HoverElement (element number)
                const int hover = ig2::ui::find_ui_element_at_mouse(*game);
                m.at<int32_t>(0x993e68) = hover;
                m.at<int32_t>(0x990394) = hover - 0x1e;
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    starmap.mouse_button(true);
                    // a press on the time buttons; elsewhere the map (Starmap_HandleMouse,
                    // not ported, picks only off the screen's elements)
                    if (hover >= 2 && hover <= 5)
                        ig2::ui::top_bar_time_button(*game, hover);
                    else if (e.button.button == SDL_BUTTON_LEFT && hover == 0)
                        starmap.click(ux, uy);
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP)
                    starmap.mouse_button(false);
                break;
            }
            default: break;
            }
        }

        now = SDL_GetTicks();
        m.at<int32_t>(0x99c550) = static_cast<int32_t>(now); // g_CurrentTickCount = GetTickCount()
        if (ui_tick + 500 < now)
            ui_tick = now - 500;
        if (game_tick + 500 < now)
            game_tick = now - 500;
        while (now - ui_tick > 10) {
            ui_tick += 10;
            starmap.ui_tick();
            if (m.at<int32_t>(0x99c008) < 0xe)
                top_bar.status_bar_tick(); // the UI tick's StatusBar_Tick
        }
        while (now - game_tick > 50) {
            game_tick += 50;
            if (!stopped.empty())
                continue;
            try {
                ig2::tick_pass(*game);
                const bool step = !m.at<uint8_t>(0x990cf9) && !m.at<uint8_t>(0x9903b4) && !m.at<uint8_t>(0x96e40c);
                if (step)
                    ig2::sim_tick(*game);
                else
                    ig2::paused_tick(*game, m.at<int32_t>(0x99c008));
                // Net_AdvanceStep's command processors (no commands from this program yet)
                ig2::StepCommands commands;
                ig2::net_step_commands(*game, commands);
            } catch (const std::exception& ex) {
                stopped = ex.what();
                std::fprintf(stderr, "the simulation stopped: %s\n", ex.what());
            }
            report_missing();
        }

        // Game_DrawFrame: g_UI_Pulse300 = (sin(tick * 3.1415 / 300) + 1) * 50
        m.at<int32_t>(0x99314c) =
            static_cast<int32_t>((std::sin(static_cast<double>(m.at<int32_t>(0x99c550)) * 3.1415 / 300.0) + 1.0) * 50.0);
        dev.begin_frame();
        // the display mode's g_ScreenWidth / g_ScreenHeight (the window can be resized)
        m.at<int32_t>(0x830794) = dev.width();
        m.at<int32_t>(0x830790) = dev.height();
        top_bar.update_buttons(); // Game_Draw's TopBar_UpdateButtons
        starmap.draw_frame();
        // IG2_SHOT=FILE.bmp:N: the Nth frame is written to FILE.bmp and the program ends
        if (const char* shot = std::getenv("IG2_SHOT")) {
            static int frames = 0;
            const std::string spec = shot;
            const auto colon = spec.rfind(':');
            const int at = colon == std::string::npos ? 60 : std::atoi(spec.c_str() + colon + 1);
            if (++frames >= at) {
                ig2::ui::Image im = dev.read_pixels();
                for (std::size_t i = 3; i < im.rgba.size(); i += 4)
                    im.rgba[i] = 0xff; // the screen's alpha is no part of the picture
                SDL_Surface* s = SDL_CreateSurfaceFrom(im.w, im.h, SDL_PIXELFORMAT_ABGR8888, im.rgba.data(), im.w * 4);
                if (s) {
                    SDL_SaveBMP(s, spec.substr(0, colon).c_str());
                    SDL_DestroySurface(s);
                }
                running = false;
            }
        }
        dev.end_frame();
        report_missing();

        char buf[256];
        const int speed = m.at<int32_t>(0x99bf40);
        std::snprintf(buf, sizeof buf, "Imperium Galactica II - %d.%02d.%02d - speed %d%s%s", m.at<int32_t>(0x990458),
                      m.at<int32_t>(0x993284), m.at<int32_t>(0x993f08), speed, m.at<uint8_t>(0x990cf9) ? " - paused" : "",
                      stopped.empty() ? "" : " - stopped (see the console)");
        if (title != buf) {
            title = buf;
            SDL_SetWindowTitle(window, buf);
        }
    }
    if (std::getenv("IG2_VERBOSE"))
        std::fprintf(stderr, "clock %d, %s\n", m.at<int32_t>(0x993a14), title.c_str());
    dev.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
