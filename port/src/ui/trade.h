// The trade screen (view 8, "tozsde"): the market's ship and tank offers in two lists,
// the selected offer's model and details, the quantity, the destination planet (one
// with a trade centre) and the buy button, the player's orders on their way and the
// news ticker. Its state is the original's globals (g_TradeUI_*) in the game's memory
// image; the scene's objects and lights are the port's handles. Buying is command
// 0x51 (the core's trade_buy_commands).
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <functional>
#include <memory>
#include <string>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Assets;
class Draw2D;
class Text;
class TopBar;
class UIPrims;

class Trade : public Screen {
public:
    Trade(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // TradeUI_EnterScreen (0x6496d0)
    void enter2() override; // HandleTradeUISelection (0x64abc0): the screen's UI elements
    void enter3() override; // HandleTradeUIScroll (0x64aea0): which of them are on
    void frame() override;  // TradeUI_HandleInput (0x649d10)
    void draw() override;   // TradeUI_Draw (0x64c820)
    void leave() override;  // TradeUI_LeaveScreen (0x649830)
    void tick() override;   // TradeUI_Tick (0x64d090)
    void key(int vk, int ch, bool down) override; // HandleTradeUIKeyboardInput (0x64c2d0)

    std::function<void()> update_game_logic, draw_frame;

private:
    // the market's helpers
    int slot_of_row(int row);            // the slot of the row of the kind tab's list (-1: none selected)
    int find_slot_of_kind(int kind, int start); // Market_FindSlotOfKind (0x646320)
    int market_item_from_selection();    // GetMarketItemIDFromSelection (0x646370)
    int cost_of(int slot, int quantity); // GetProductionCostOfMarketItem (0x649200)
    bool trade_planet(int p);            // the player's, with a trade centre (or a cheat)
    void find_next(int& row);            // FindNextAvailableMarketItem (0x6499d0): the ship list's scroll
    void find_previous(int& row);        // FindPreviousAvailableMarketItem (0x649a50): the tank list's
    void select_ship_row();              // TradeUI_SelectShipOfferRow (0x649ad0)
    void select_tank_row();              // TradeUI_SelectTankOfferRow (0x649bf0)
    void select_row_slot();              // the selected row's slot, quantity and unit price (the rows' shared tail)
    void update_shown_offer();           // TradeUI_UpdateShownOffer (0x64c130)
    void show_changed_offer();           // the keys' and the mouse's tail: the preview follows the selection
    void queue_ticker_text(int text, int n); // TradeUI_QueueTickerText (0x646460)

    // the scene and the drawing (trade_draw.cpp)
    void build_scene();                  // TradeUI_BuildScene (0x648670)
    void update_scene();                 // TradeUI_UpdateScene (0x6489c0)
    void set_goods_visibility(int sub, int part, bool on); // SetTradeUIObjectVisibility (0x646b00)
    void update_preview_position();      // UpdateTradeUIObjectPosition (0x6477d0)
    void update_for_item(int chassis, int race); // UpdateTradeUIForItem (0x6480e0)
    void remove_preview();               // the preview's UnregisterObject / UnregisterObject_ByID
    void draw_offer_details(int x, int y); // HandleTradeUIMouseInput (0x6479f0): the preview's texts
    void draw_ticker();                  // TradeUI_DrawTicker (0x6465c0)
    void count_offers();                 // TradeUI_CountOffers (0x6493e0)
    void draw_offer_rows(int x, int y, int tab, int scroll, int rows); // TradeUI_DrawOfferRows (0x649250)
    void draw_scroll_bar(int x, int y, int count, int scroll, int rows, int h); // TradeUI_DrawScrollBar (0x649480)
    int draw_planet_list(bool draw);     // TradeUI_DrawPlanetList (0x649630)
    void draw_texts();                   // TradeUI_DrawTexts (0x64b1b0)
    void refresh();                      // RefreshTradeUI (0x64bf70): the planet list and the pod list's panel
    void draw_tooltip(int x, int y);     // DrawTradeUITooltip (0x64a870): the pod list
    void add_overlay_objects();
    void remove_overlay_objects();       // UI_CleanupGlobalObjects1 / 2 and the callbacks

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    Handle background_;     // g_TradeUI_BackgroundObj: tozs1bck.xvb
    Handle child0_;         // g_TradeUI_BackgroundChild0
    std::shared_ptr<Model> pool_model_; // g_TradeUI_PreviewPool
    Handle preview_pool_;   // g_TradeUI_PreviewPoolObject
    Handle preview_;        // g_TradeUI_PreviewObject
    Handle overlay_[8];     // the tint quad, status icons, layers, the status texts
    Handle empty_object_, texts_object_, refresh_object_;
    int ambient_light_ = -1, grey_light_ = -1, orange_light_ = -1, blue_light_ = -1;
    float last_open_k_ = 0; // DrawTexts' stack slot of OpenFrame / 50 (kept from the last closed frame)
};

} // namespace ig2::ui
