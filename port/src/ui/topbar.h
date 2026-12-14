// The bar over the top of the screens below 14: the time buttons, money and date
// (TopBar_Draw 0x558a20), the status icons beside them (UI_DrawStatusIcons
// 0x559b40), the status line (StatusBar_Draw 0x55b330) and the texts around it
// (UI_DrawStatusTexts 0x559d40), and the bar's mouse elements
// (TopBar_CreateUIElements 0x558540, TopBar_UpdateButtons 0x558760).
//
// The state is the original's globals in the game's memory image.
#pragma once

#include <functional>

#include "ui/draw2d.h"
#include "ui/text.h"
#include "ui/uiprim.h"

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class TopBar {
public:
    TopBar(Game& game, Draw2D& draw, Text& text) : game_(game), draw_(draw), text_(text) {}

    // TopBar_CreateUIElements (InitializeGameSimulation_Alt): g_UI_ElementCount 0, every
    // element disabled, then the bar's elements -0x1c..-0x16 with their s_text 0x12/1
    // tooltips; the drop-down lists closed.
    void create_elements();
    // TopBar_UpdateButtons (each frame, from Game_Draw): which of the bar's buttons
    // take the mouse, and the messages button's tooltip.
    void update_buttons();

    // StatusBar_Tick (0x55af10), on the main loop's 10 ms UI tick below screen 14: the
    // timed status message's clock, and the notification line (the next queued one
    // when the line on show has scrolled past, then its scrolling)
    void status_bar_tick();

    // UI_DrawStatusIcons: the starmap's g_UI_StatusIconsObject callback
    void draw_status_icons();
    // UI_DrawStatusTexts: g_UI_StatusTextsObject's callback
    void draw_status_texts();

    // TopBar_HandleMenus (0x5594f0), each main loop pass after the time buttons: the
    // screen list (element 6), the message list or the messages screen (7) and the
    // research list (8)
    void handle_menus();
    // ResearchUI_GoToTech (the research screen's), for the research list
    std::function<void(int)> go_to_tech;
    // UI_DrawOverlayPanels (0x55a0f0), from each screen's draw: the tooltip's box and
    // the open lists' boxes, and the three boxes behind the bar's texts
    void draw_overlay_panels(UIPrims& prims);

private:
    void draw();            // TopBar_Draw
    void draw_status_bar(); // StatusBar_Draw
    void draw_menu_texts(); // TopBar_DrawMenuTexts (0x558de0)
    void draw_message_lines(); // MessageList_DrawLines (0x55aec0)
    // the player's labs are enough for the item (or g_Debug_ScenarioEdit)
    bool labs_enough(int item) const;
    // the research money line's value: the points left times the race's cost
    // multiplier and the item's cost over the points (doubled with the double research)
    int research_money(int item) const;
    // Sprite_DrawFrame (0x497490)(id, frame): the frame from the sprite's own place,
    // unclipped (only ids from 1000, the shared table, are drawn here)
    void sprite(int id, int frame);
    // the test the bar repeats: may the player use the messages and research buttons
    // on this screen (see topbar.cpp)
    bool buttons_usable() const;
    bool story_msg_any_pending() const;  // StoryMsg_AnyPending (0x4d3880)
    bool planet_occupied_by_player() const; // IsPlanetOccupiedByPlayer(g_CurrentPlanetID)

    Game& game_;
    Draw2D& draw_;
    Text& text_;
};

} // namespace ig2::ui
