#include "ui/screen.h"

#include "core/game.h"

namespace ig2::ui {

void init_game_variables(Game& game)
{
    Memory& m = game.mem;
    if (m.at<uint8_t>(0x99c581) && !m.at<uint8_t>(0x99c582) && // g_Multiplayer_GameActiveFlag, g_IsNetworkGame
        (m.at<uint8_t>(0x9903b4) || m.at<uint8_t>(0x96e40c))) { // g_Game_InitializationComplete, g_UI_AnimInProgress
        // the original reads GetTickCount here; the port's clock is the app's
        // (g_CurrentTickCount, set by the main loop before each pass)
        const int32_t now = m.at<int32_t>(0x99c550);
        int32_t& last = m.at<int32_t>(0x99c554); // g_UI_LastRenderTick
        int32_t& cur = m.at<int32_t>(0x99c558);  // g_UI_CurrentRenderTick
        if (last < now - 500)
            last = now - 500;
        for (int32_t d = now - last; d > 0x32; d -= 0x32)
            last += 0x32;
        for (int32_t d = now - cur; d > 10; d -= 10)
            cur += 10;
    }
}

void refresh_current_planet_ui(Game& game)
{
    Memory& m = game.mem;
    for (uint32_t a : {0xa9d5f0u, 0xa9d5d8u, 0xa9d5d9u,          // the top bar's screen, research and message lists
                       0xb800a0u, 0xb49fe1u, 0xb80140u, 0xb7bb69u, // the starmap's tax, auto-build, priority, orbit unit
                       0xb7bb68u, 0xb01d38u,                       // its planet list and fleet unit menu
                       0x7f8ab0u, 0x824a58u, 0x779758u, 0x824fc0u, // the colony's build, tax, auto-build, priority
                       0xad27c8u, 0xad2980u})                      // the spies' mission and empire lists
        m.at<uint8_t>(a) = 0;
    m.at<int32_t>(0xad2624) = 0; // g_SpyUI_TargetListKind
    m.at<int32_t>(0xad25a0) = 0; // g_SpyUI_FireConfirmOpen
    for (uint32_t a : {0x831584u, 0x830e50u, 0x830df8u, 0x833a20u, 0x830ec9u, // the design screen's menus
                       0xba48e8u,                                          // the trade screen's planet list
                       0x96d8c1u, 0x962078u, 0x966b70u,                    // the info screen's lists
                       0xa08cc0u})                                         // g_OptionsUI_QuitPressed
        m.at<uint8_t>(a) = 0;
}

} // namespace ig2::ui
