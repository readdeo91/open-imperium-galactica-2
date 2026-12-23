// The game program's main loop, as the original's: WinMain's loop in
// InitializeApplication (0x4c17a0, misc.c ≈ 71800-72290) with its mouse-event loop,
// the held-button loop and the screen switch; the window procedure (0x4becf0) that
// turns window messages into the mouse state and the key queue; Mouse_UpdateState
// (0x4dfc50); MainGameLoop_Update (0x4c1140) with its 10 ms UI tick (Input_HandleKeys
// 0x4bdc40 and every screen's tick) and its 50 ms game tick (the core's simulation
// step); Game_DrawFrame (0x4b9f20).
//
// All of it works on the original's globals in the game's memory image. SDL's events
// stand in for the window messages: the mouse in 640x480 units, keys as Windows
// virtual-key codes, text as cp1250 characters.
#pragma once

#include "ui/screen.h"

#include <SDL3/SDL.h>

#include <array>
#include <functional>
#include <cstdint>
#include <string>
#include <vector>

namespace ig2 {
struct Game;
}

namespace ig2::ui {
class Device;
class Draw2D;
class TopBar;
class Text;
} // namespace ig2::ui

namespace ig2::app {

class MainLoop {
public:
    MainLoop(Game& game, SDL_Window* window, ui::Device& dev, ui::TopBar& top_bar, ui::Text& text);

    // the screen for a view (1..16)
    void set_screen(int view, ui::Screen* screen) { screens_[view] = screen; }
    // WinMain's loop: the game starts on view `view` with g_UI_AnimInProgress set,
    // until the window is closed.
    // loaded: the command line's "load" path (a save loaded before); else the main
    // menu's start (g_CurrentViewMode 15, nothing set up)
    void run(int view, bool loaded = true);

    // debugging: IG2_SHOT=FILE.bmp:N writes frame N and ends the program
    void set_shot(const char* spec);
    // debugging: IG2_INPUT, window messages played at given frames, comma-separated:
    // "N:key:NAME" (an SDL key name: down, then up a frame later), "N:char:C",
    // "N:move:X:Y", "N:down:X:Y" / "N:up:X:Y" (the left button), "N:rdown:X:Y" /
    // "N:rup:X:Y", "N:shot:FILE.bmp" (that frame written); X and Y in 640x480 units
    void set_input(const char* spec);

    // the 2D drawer, for the mouse cursor (MOUSE.BMP); no cursor is drawn without it
    ui::Draw2D* draw2d = nullptr;

    // what the UI tick runs after UIBox_Tick and OptionsUI_Tick, whatever the view:
    // Starmap_UpdateCameraKeys, then (unless a switch or animation is pending)
    // Starmap_EdgeScroll
    std::function<void()> camera_keys, edge_scroll;
    // the design screen's text edit: Enter (DesignUI_EndNameEdit), Escape (DesignUI_CancelEdit)
    std::function<void()> design_end_name_edit, design_cancel_edit;
    // OptionsUI_SaveNamedGame and OptionsUI_CancelSaveName (view 13's save name)
    std::function<void()> options_save_named, options_cancel_save_name;
    // the main menu's MainMenu_GoBack, MainMenu_ConfirmTextEdit, MainMenu_CancelTextEdit
    std::function<void()> menu_go_back, menu_confirm_edit, menu_cancel_edit;
    void request_exit() { exit_ = true; } // exit(0)

    // for the screens' own loops (the starmap's close-up zoom): UpdateGameLogic
    // (0x4c1110) and Game_DrawFrame (0x4b9f20) once each
    void nested_update_game_logic() { update_game_logic(); }
    void nested_draw_frame() { game_draw_frame(); }

private:
    // the PeekMessage loops: the waiting events to window_proc; false once the window
    // is closed (g_GameExitRequested)
    bool pump_messages();
    void window_proc(const SDL_Event& e);
    void key_message(int msg, int vk);
    void char_message(int ch);
    void mouse_message(int msg, int x, int y);
    void escape_key();
    void options_toggle(bool when_free);
    void mouse_update_state();
    void update_game_logic(); // UpdateGameLogic (0x4c1110)
    void main_game_loop_update();
    void input_handle_keys();
    bool pop_key_event();
    void tutorial_draw_text();
    void global_handle_input(int vk, int ch, bool down); // Global_HandleInput (0x4bd9b0)
    // Input_HandleKeys' console opening (Enter or `): in debug mode or a network game,
    // below view 13, field 1 is edited in the bar from the prefill text at `prefill`
    void open_console(uint32_t prefill);
    void starmap_process_pending_screen_switch();       // 0x5c7410
    void game_draw_frame();
    void after_frame();
    ui::Screen* screen(int view);

    Game& game_;
    SDL_Window* window_;
    ui::Device& dev_;
    ui::TopBar& top_bar_;
    ui::Text& text_;
    std::array<ui::Screen*, 17> screens_{};
    std::string stopped_; // the core threw: time stands still, the screens go on
    // port-side: the reason into <save folder>/stopped.txt and the state into
    // <save folder>/stopped.ig2save, for a report without the console
    void report_stop();
    void clip_mouse(); // g_Mouse_ClipRect
    SDL_Rect clip_{0, 0, 0, 0};
    std::vector<std::string> missing_seen_;
    std::string title_;
    struct Scripted {
        int frame;
        std::string what, a;
        int x, y;
    };
    std::vector<Scripted> script_;
    std::string shot_file_;
    int shot_frame_ = 0, frames_ = 0;
    bool exit_ = false;
};

} // namespace ig2::app
