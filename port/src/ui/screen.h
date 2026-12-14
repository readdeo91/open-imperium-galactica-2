// A screen of the game (one view number, g_CurrentViewMode 0x99c008), as the
// original's main loop calls it: WinMain's screen switch (0x4c1140's caller, misc.c
// ≈ 72060-72290) runs the enter steps when the view changes and the screen's frame
// handler on each mouse event; MainGameLoop_Update runs every screen's tick on the
// 10 ms UI tick; Game_DrawFrame (0x4b9f20) runs the third enter step and the draw of
// the screen on show; Global_HandleInput (0x4bd9b0) passes it the keys.
#pragma once

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Screen {
public:
    virtual ~Screen() = default;
    // the switch's three enter steps (for example Starmap_Enter,
    // Starmap_CreateUIElements, StarmapUI_UpdateCommands); the third also runs before
    // every draw
    virtual void enter() {}
    virtual void enter2() {}
    virtual void enter3() {}
    // the switch's per-event call (for example Starmap_HandleMouse)
    virtual void frame() {}
    // the leave hook, run when the view changes away from this screen
    virtual void leave() {}
    // the screen's part of the 10 ms UI tick (for example Starmap_Tick); every
    // screen's tick runs whatever the view, and checks the view itself
    virtual void tick() {}
    // Game_DrawFrame's draw of the screen
    virtual void draw() {}
    // Global_HandleInput(key, character, down): a key down (key, 0, 1), up (key, 0,
    // 0), or a character (0, character, 1)
    virtual void key(int vk, int ch, bool down)
    {
        (void)vk;
        (void)ch;
        (void)down;
    }
};

// InitGameVariables (0x4c16f0): in a single-player game set up and running, while
// g_Game_InitializationComplete or g_UI_AnimInProgress is set, the render ticks
// catch up with the clock (so the time a screen took to set up is not played).
void init_game_variables(Game& game);

// RefreshCurrentPlanetUI (0x55a5e0): every screen's drop-down list closed.
void refresh_current_planet_ui(Game& game);

} // namespace ig2::ui
