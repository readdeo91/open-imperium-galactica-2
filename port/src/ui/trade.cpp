// The trade screen's logic: entering and leaving, its UI elements, the mouse and the
// keys, the tick (TradeUI_EnterScreen, HandleTradeUISelection, HandleTradeUIScroll,
// TradeUI_HandleInput, HandleTradeUIKeyboardInput, TradeUI_Tick, TradeUI_LeaveScreen
// and their helpers).
#include "ui/trade.h"

#include "ui/assets.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/trade_globals.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ig2::ui {

using namespace trade;

// ---- the market ----

namespace {

int16_t kind_at(Memory& m, int s) { return m.at<int16_t>(slot_rec(s) + kSlotKind); }

// The loop the original repeats inline wherever a row's slot is wanted: the first slot
// of the kind, then for each row the next one (both stop at g_Market_SlotCount)
int walk(Memory& m, int kind, int row)
{
    const int count = m.at<int32_t>(kSlotCount);
    int s = 0;
    if (kind_at(m, 0) != kind) {
        do {
            if (count <= s)
                break;
            s++;
        } while (kind_at(m, s) != kind);
    }
    for (int r = row; r > 0; r--) {
        s++;
        while (kind_at(m, s) != kind && s < count)
            s++;
    }
    return s;
}

} // namespace

int Trade::slot_of_row(int row)
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(kSelectedRow) == kNone)
        return -1;
    return walk(m, m.at<int32_t>(kKindTab) + 1, row);
}

int Trade::find_slot_of_kind(int kind, int start)
{
    // Market_FindSlotOfKind (0x646320)
    Memory& m = game_.mem;
    int s = start;
    while (kind_at(m, s) != kind && s < m.at<int32_t>(kSlotCount))
        s++;
    return s;
}

int Trade::market_item_from_selection()
{
    // GetMarketItemIDFromSelection (0x646370)
    return slot_of_row(game_.mem.at<int32_t>(kSelectedRow));
}

int Trade::cost_of(int slot, int quantity)
{
    // GetProductionCostOfMarketItem (0x649200)
    Memory& m = game_.mem;
    const uint32_t S = slot_rec(slot);
    if (!m.at<uint8_t>(S + kSlotSoldInFives))
        return m.at<int32_t>(S + kSlotPrice) * quantity;
    return (m.at<int32_t>(S + kSlotPrice) * quantity) / 5;
}

bool Trade::trade_planet(int p)
{
    // the planet lists' test: the player's, with a working trade centre (unit type 0x32)
    // or with a cheat on
    Memory& m = game_.mem;
    return m.at<uint8_t>(planet_rec(p) + 0x20) == static_cast<uint8_t>(m.at<int32_t>(kPlayer)) &&
           (count_units_of_type_on_planet(game_, p, 0x32, true) > 0 || m.at<uint8_t>(kCheatMode) || m.at<uint8_t>(kCheatTradeAll));
}

namespace {

// FindNextAvailableMarketItem (0x6499d0) / FindPreviousAvailableMarketItem (0x649a50):
// the row kept in the list's 8 shown rows, the list scrolled by one towards it
void keep_in_view(int& row, int32_t& scroll, int count)
{
    int r = row;
    int r2;
    if (r < scroll + 8) {
        if (scroll <= r)
            goto done;
    up:
        r = scroll - 1;
        scroll = r;
    } else if (r < scroll) {
        goto up;
    }
    r2 = scroll + 7;
    if (scroll + 7 < r) {
        r = scroll + 8;
        r2 = r;
        scroll = scroll + 1;
    }
    if (scroll + 8 <= r)
        r = r2;
    if (count - 8 < scroll)
        scroll = count - 8;
    if (r < 0)
        r = 0;
    if (scroll < 0)
        scroll = 0;
done:
    row = r;
}

} // namespace

void Trade::find_next(int& row)
{
    Memory& m = game_.mem;
    keep_in_view(row, m.at<int32_t>(kShipScroll), m.at<int32_t>(kShipCount));
}

void Trade::find_previous(int& row)
{
    Memory& m = game_.mem;
    keep_in_view(row, m.at<int32_t>(kTankScroll), m.at<int32_t>(kTankCount));
}

void Trade::select_row_slot()
{
    // the rows' shared tail: the slot of the selected row, its quantity and unit price,
    // the quantity to buy back to 0
    Memory& m = game_.mem;
    const int s = slot_of_row(m.at<int32_t>(kSelectedRow));
    m.at<int32_t>(kSelectedSlot) = s;
    m.at<int32_t>(kSelectedQuantity) = m.at<int32_t>(slot_rec(s) + kSlotQuantity);
    m.at<int32_t>(kUnitPrice) = cost_of(s, 1);
    m.at<int32_t>(kBuyQuantity) = 0;
}

namespace {

// TradeUI_SelectShipOfferRow / TradeUI_SelectTankOfferRow: the row within the list's
// count; true when a row is selected
bool clamp_row(Memory& m, int count)
{
    int32_t& row = m.at<int32_t>(kSelectedRow);
    if (count <= row)
        row = count - 1;
    if (count == 0)
        row = kNone;
    else if (row != kNone)
        return true;
    m.at<int32_t>(kSelectedQuantity) = 0;
    m.at<int32_t>(kBuyQuantity) = 0;
    return false;
}

} // namespace

void Trade::select_ship_row()
{
    // TradeUI_SelectShipOfferRow (0x649ad0)
    if (clamp_row(game_.mem, game_.mem.at<int32_t>(kShipCount)))
        select_row_slot();
}

void Trade::select_tank_row()
{
    // TradeUI_SelectTankOfferRow (0x649bf0)
    if (clamp_row(game_.mem, game_.mem.at<int32_t>(kTankCount)))
        select_row_slot();
}

void Trade::update_shown_offer()
{
    // TradeUI_UpdateShownOffer (0x64c130): a new selection's model comes at once when
    // none is shown; otherwise the shown one slides out first (the scene's refresh brings
    // the new one, UpdateTradeUIForItem)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int row = I(kSelectedRow);
    if ((I(kShownRow) == -1 && row == kNone) || (row == I(kShownRow) && I(kShownKindTab) == I(kKindTab)))
        return;
    if (I(kShownRow) == -1) {
        if (row != kNone) {
            const int s = slot_of_row(row);
            update_for_item(m.at<int32_t>(slot_rec(s) + kSlotChassis), m.at<int16_t>(slot_rec(s) + kSlotRace));
        }
    } else {
        m.at<uint8_t>(kRefreshFlag) = 0;
        m.at<float>(kSlideTarget) = 1.57075f; // 0x3fc90e56
        m.at<uint8_t>(kRecordEmpty) = I(kRecordCounts + static_cast<uint32_t>(I(kPlayer)) * 4) < 1;
    }
    I(kShownRow) = row;
    I(kShownKindTab) = I(kKindTab);
}

void Trade::show_changed_offer()
{
    // the keys' tail (HandleTradeUIKeyboardInput's LAB_0064c4d8 / LAB_0064c685): as
    // TradeUI_UpdateShownOffer
    update_shown_offer();
}

void Trade::queue_ticker_text(int text, int n)
{
    // TradeUI_QueueTickerText (0x646460): n entries of the text; the queue ends at
    // g_TradeUI_SelectedMarketSlot (99 entries), past it "Tozsde Queue is full" is logged
    Memory& m = game_.mem;
    int32_t& count = m.at<int32_t>(kTickerQueueCount);
    const int end = count + n;
    while (count < end) {
        const uint32_t a = kTickerQueue + static_cast<uint32_t>(count) * 4;
        if (a == kTickerQueueEnd) {
            std::fprintf(stderr, "Tozsde Queue is full! (Max 100) %d\n", count);
            return;
        }
        m.at<int32_t>(a) = text;
        count++;
    }
}

// ---- entering and leaving ----

void Trade::enter()
{
    // TradeUI_EnterScreen (0x6496d0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    I(kCameFromView) = I(kSetUpViewMode);
    B(kSceneDrawn) = 0;
    I(kShownRow) = -1;
    I(kShownKindTab) = -1;
    B(kRowShown) = 0;
    B(kPodListOpen) = 0;
    F(kRowFade) = 0.0f;
    F(kRowFadeTarget) = 1.0f;
    I(kSelectedRow) = kNone;
    I(kSelectedSlot) = 1;
    F(kNoOrdersShiftTarget) = I(kRecordCounts + static_cast<uint32_t>(I(kPlayer)) * 4) < 1 ? F(kNoOrdersShiftMax) : 0.0f;
    F(kNoOrdersShift) = F(kNoOrdersShiftTarget);
    // PlayWavFile(screens/trade/screen19.wav): no sound yet
    m.at<uint32_t>(0x99c694) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 1;                         // g_Screen_EnterValue_Unused
    // (TradeUI_DrawPlanetList draws the list here too, only its count is used)
    if (draw_planet_list(false) == 0)
        queue_ticker_text(0, 2);
    const int came = I(kSetUpViewMode);
    B(kPlayOpening) = B(kOpeningOption);
    if (came == 10 || came == 1 || came == 0xd)
        B(kPlayOpening) = 0;
    B(kOpened) = B(kPlayOpening) == 0;
    B(kInitDone) = !B(kOpened);
    F(kLightClock) = 0.0f;
    F(kIdleAnim) = 0.0f;
    B(kClosing) = 0;
    B(kFlag4880) = 0;
    I(kVar48a4) = -1;
    I(kVar48b8) = -1;
    build_scene();
    disable_ui_element_range(game_, 0x14, 0x17);
    disable_ui_element_range(game_, 0x1d, 0x20);
    B(kPlanetListOpen) = 0;
    I(kDestPlanet) = -1;
    I(kHoverPlanet) = -1;
    // (PlaySoundEffectFile(screens/trade/screen19.wav) unless opened: no sound yet)
    built_ = true;
}

void Trade::leave()
{
    // TradeUI_LeaveScreen (0x649830): the preview goes; with the opening animation on,
    // the screen closes (drawn and the game run until its frame is back at 0, seen
    // twice) before the view changes to anything but the messages (10), the help (1) or
    // the options (13); for those the screen is drawn once more and kept as their
    // background
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kInitDone) = 1;
    B(kPodListOpen) = 0;
    disable_ui_element_range(game_, 0x14, 0x17);
    disable_ui_element_range(game_, 0x1d, 0x20);
    B(kPlayOpening) = B(kOpeningOption);
    remove_preview();
    const int view = I(kViewMode);
    const bool kept = view == 10 || view == 1 || view == 0xd;
    if (B(kPlayOpening) && !kept) {
        I(kCloseToView) = view;
        I(kViewMode) = 8;
        B(kClosing) = 1;
        // Object_NoOp(background); PlaySoundEffectFile(screens/trade/scrn19ki.wav): no sound yet
        bool seen = false;
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (seen)
                    break;
                seen = true;
            }
            B(0x99c574) = 1; // g_DrawFrame_Forced
            if (draw_frame)
                draw_frame();
            if (update_game_logic)
                update_game_logic();
            B(0x99c574) = 0;
            if (!draw_frame || !update_game_logic)
                break;
        }
        I(kViewMode) = view;
    } else if (kept) {
        B(0x99c580) = 1; // g_UI_TransitionActive
        draw();
        assets_.capture_screen_to_image(2);
        B(0x99c580) = 0;
    }
    // Light_Remove of the four lights
    const Handle top = scene_.world_object();
    for (int* l : {&ambient_light_, &grey_light_, &orange_light_, &blue_light_}) {
        if (top && *l >= 0 && *l < static_cast<int>(top->lights.size()))
            top->lights[static_cast<std::size_t>(*l)].type = -1;
        *l = -1;
    }
    // RegisterGameSound(screens/trade/screen19.wav)
    I(kCloseToView) = 0;
    B(kInitDone) = 0;
    B(kOpened) = 0;
    remove_overlay_objects();
    built_ = false;
}

// ---- the UI elements ----

void Trade::enter2()
{
    // HandleTradeUISelection (0x64abc0): the buy row's buttons (-, +, the destination
    // planet, buy), the two lists' scroll bars and rows, the preview
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    I(0xa03b84) = 0x25; // g_UI_ElementCount
    I(0xa03b70) = 0;    // g_UI_MaskResource
    const auto t = [&](int c) { return game_.text.get(8, 1, c); };
    const int bx = I(kBuyX), by = I(kBuyY), dx = I(kDestX);
    create_ui_element(game_, 0x19, 0, bx + 0xf, by + 0x14, 0x28, 0xf, t(1).c_str(), 0, 1);
    create_ui_element(game_, 0x1a, 0, bx + 0x41, by + 0x14, 0x28, 0xf, t(2).c_str(), 0, 1);
    create_ui_element(game_, 0x1b, 0, dx - 5, by + 0x14, 0x37, 0xf, t(3).c_str(), 0, 1);
    create_ui_element(game_, 0x1c, 0, bx + 0x73, by + 0x14, 0x28, 0xf, t(4).c_str(), 1, 1);
    create_ui_element(game_, 0x21, 0, 300, 0x3f, 0x12, 0x56, t(5).c_str(), 0, 1);
    create_ui_element(game_, 0x22, 0, 0x143, 0x3f, 0x12, 0x56, t(5).c_str(), 0, 1);
    create_ui_element(game_, 0x23, 0, 0x69, 0x3f, 0xbb, 0x58, t(6).c_str(), 0, 1);
    create_ui_element(game_, 0x24, 0, 0x15b, 0x3f, 0xbb, 0x58, t(7).c_str(), 0, 1);
    create_ui_element(game_, 0x25, 0, 200, 300, 0xf0, 0xaa, t(8).c_str(), 0, 1);
}

void Trade::enter3()
{
    // HandleTradeUIScroll (0x64aea0), each frame: the preview's element follows the
    // preview; which of the elements are on (HideUIElement clears the off flag)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const double c = std::cos(static_cast<double>(F(kPreviewSlide)));
    const int off = ftol((1.0 - c) * (m.at<uint8_t>(kRecordEmpty) ? 300.0 : -200.0));
    create_ui_element(game_, 0x25, 0, ftol(static_cast<float>(off) + F(kNoOrdersShift)), 300, 0xf0, 0xaa,
                      game_.text.get(8, 1, 8).c_str(), 0, 1);
    for (int e : {0xc, 0x18})
        show_ui_element(game_, e);
    for (int e : {0x21, 0x22, 0x23, 0x24})
        hide_ui_element(game_, e);
    for (int e : {1, 2, 3, 4, 8, 0xb, 0xe, 0x10, 0x13, 0x25})
        show_ui_element(game_, e);
    hide_ui_element(game_, 0x1b);
    if (I(kSelectedRow) == kNone) {
        show_ui_element(game_, 0x19);
        show_ui_element(game_, 0x1a);
        show_ui_element(game_, 0x1c);
    } else {
        hide_ui_element(game_, 0x19);
        hide_ui_element(game_, 0x1a);
        hide_ui_element(game_, 0x25);
        bool buy = false;
        if (I(kDestPlanet) != -1 && I(kBuyQuantity) != 0) {
            const int cost = cost_of(slot_of_row(I(kSelectedRow)), I(kBuyQuantity));
            buy = static_cast<double>(cost) <= get_empire_money(game_, I(kPlayer), 0);
        }
        if (buy)
            hide_ui_element(game_, 0x1c);
        else
            show_ui_element(game_, 0x1c);
    }
    disable_ui_element_range(game_, 1, 0x18);
    disable_ui_element_range(game_, 0x1d, 0x20);
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        for (int e = 1; e <= I(0xa03b84); e++)
            show_ui_element(game_, e);
}

// ---- the mouse ----

void Trade::frame()
{
    // TradeUI_HandleInput (0x649d10): the hovered element's action (g_UI_HoverElementID
    // is the element number + 0x1e)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    if (B(kReleased))
        B(kPodListOpen) = 0;
    const int id = I(kHoverID);
    const bool pressed = B(kPressed) != 0, released = B(kReleased) != 0;
    const bool held = (pressed && B(kLeftDown)) || B(kRightDown);
    bool rows = false;
    if (id == 0x37) { // -
        if (released)
            goto end;
        // (PlayClickSound(0) on a press: no sound yet)
        if (I(kBuyQuantity) != 0 && held)
            I(kBuyQuantity)--;
    }
    if (id == 0x38) { // +
        if (released)
            goto end;
        if (I(kBuyQuantity) < I(kSelectedQuantity) && held)
            I(kBuyQuantity)++;
    }
    if (id == 0x39) { // the destination planet: a list of the trade planets while held
        if (!pressed && !B(kPlanetListOpen))
            goto end;
        if (!released) {
            if (!B(kPlanetListOpen)) {
                int n = 0;
                I(kPlanetListW) = 0x16;
                for (int p = 1; p <= I(kMaxPlanets); p++)
                    if (trade_planet(p))
                        n++;
                if (n == 0)
                    n = 1;
                I(kPlanetListX) = I(kMouseX) + 0xc;
                I(kPlanetListY) = I(kMouseY) - (n * 0xd) / 2;
                if (I(kMouseX) + 6 < 0)
                    I(kPlanetListX) = 6;
                if (I(kPlanetListY) - 2 < 0)
                    I(kPlanetListY) = 2;
                if (0x280 < I(kPlanetListX) + 4 + I(kPlanetListW) * 6)
                    I(kPlanetListX) = (0x6a - I(kPlanetListW)) * 6;
                if (0x1e0 < n * 0xd + 2 + I(kPlanetListY))
                    I(kPlanetListY) = n * -0xd + 0x1de;
            }
            I(kPlanetListHoverRow) = -1;
            int row = 0, y = 0;
            for (int p = 1; p <= I(kMaxPlanets); p++) {
                if (!trade_planet(p))
                    continue;
                if (I(kPlanetListX) <= I(kMouseX) && I(kMouseX) <= I(kPlanetListX) + 0x84 && y + I(kPlanetListY) <= I(kMouseY) &&
                    I(kMouseY) < y + 0xd + I(kPlanetListY)) {
                    I(kHoverPlanet) = p;
                    I(kPlanetListHoverRow) = row;
                }
                row++;
                y += 0xd;
            }
            B(kPlanetListOpen) = 1;
            I(kHoverLocked) = 1;
        } else {
            B(kPlanetListOpen) = 0;
            I(kDestPlanet) = I(kHoverPlanet);
            I(kOrderDeliveryDays) = I(kDeliveryDays);
        }
    }
    if (id == 0x3a) { // buy: command 0x51 with the order (g_TradeMessageData_Buffer)
        // (PlayClickSound(2) on a press: no sound yet)
        const int e = I(kPlayer);
        const int s = slot_of_row(I(kSelectedRow));
        I(kBuyBuffer) = I(kDestPlanet);
        I(kBuyBuffer + 4) = I(kOrderDeliveryDays);
        I(kBuyBuffer + 8) = s;
        I(kBuyBuffer + 0xc) = I(kBuyQuantity);
        I(kBuyBuffer + 0x10) = cost_of(s, I(kBuyQuantity));
        std::memcpy(m.ptr(kBuyBuffer + 0x14, 0x84), m.ptr(slot_rec(s), 0x84), 0x84);
        const uint8_t* b = m.ptr(kBuyBuffer, 0x98);
        sync_multiplayer_state(game_, 0x51, e, {CommandArg(std::vector<uint8_t>(b, b + 0x98))});
        if (I(kBuyBuffer + 0x14 + kSlotHull) == 5)
            tutorial_signal_event(game_, 0x27);
    }
    if (id == 0x3f || id == 0x40) { // the scroll bars
        const uint32_t count = id == 0x3f ? kShipCount : kTankCount, scroll = id == 0x3f ? kShipScroll : kTankScroll;
        I(scroll) = ftol(static_cast<float>(I(kMouseY) - 0x3f) / 86.0f * static_cast<float>(I(count)) - 4.0f);
        if (I(scroll) < 0)
            I(scroll) = 0;
        if (I(count) < I(scroll) + 8)
            I(scroll) = I(count) - 8;
        I(kHoverLocked) = 1;
        goto end;
    }
    if (id == 0x41) { // a ship offer's row
        if (0 < I(kShipCount)) {
            // (PlayClickSound(0) on a press)
            I(kKindTab) = 0;
            int row = (I(kMouseY) - 0x3f) / 0xb + I(kShipScroll);
            find_next(row);
            I(kSelectedRow) = row;
            select_ship_row();
            I(kHoverLocked) = 1;
        }
        rows = true;
    } else if (id == 0x42) { // a tank offer's row
        if (0 < I(kTankCount)) {
            int row = (I(kMouseY) - 0x3f) / 0xb + I(kTankScroll);
            I(kKindTab) = 1;
            find_previous(row);
            I(kSelectedRow) = row;
            select_tank_row();
            I(kHoverLocked) = 1;
        }
        rows = true;
    }
    if (rows) {
        // LAB_0064a62c: while a button is held, the shown offer follows the selection
        const int row = I(kSelectedRow);
        if ((B(kLeftDown) || B(kRightDown)) && !B(kReleased) && (I(kShownRow) != -1 || row != kNone) &&
            (row != I(kShownRow) || I(kShownKindTab) != I(kKindTab)))
            update_shown_offer();
    }
end:
    if (I(kHover) == 0x25 && B(kPressed)) { // the preview: its pod list while pressed
        B(kPodListOpen) = 1;
        I(kPodListX) = I(kMouseX);
        I(kPodListY) = I(kMouseY);
    }
}

// ---- the keys ----

void Trade::key(int vk, int, bool down)
{
    // HandleTradeUIKeyboardInput (0x64c2d0): + and - the quantity, up and down the row,
    // left and right the list
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_ || !down)
        return;
    switch (vk) {
    case 0x6b: // VK_ADD
        if (I(kSelectedRow) != kNone && I(kBuyQuantity) < I(kSelectedQuantity))
            I(kBuyQuantity)++;
        return;
    case 0x6d: // VK_SUBTRACT
        if (I(kSelectedRow) != kNone && I(kBuyQuantity) != 0)
            I(kBuyQuantity)--;
        return;
    case 0x28: // down
    case 0x26: { // up
        const int d = vk == 0x28 ? 1 : -1;
        int row = I(kSelectedRow) + d;
        if (I(kKindTab) == 0) {
            find_next(row);
            I(kSelectedRow) = row;
            select_ship_row();
        } else if (I(kKindTab) == 1) {
            find_previous(row);
            I(kSelectedRow) = row;
            select_tank_row();
        }
        show_changed_offer();
        return;
    }
    case 0x27: // right: the tank list
        if (I(kKindTab) == 0 && 0 < I(kTankCount)) {
            I(kKindTab) = 1;
            int row = I(kSelectedRow);
            find_previous(row);
            I(kSelectedRow) = row;
            select_tank_row();
        }
        update_shown_offer();
        return;
    case 0x25: // left: the ship list
        if (I(kKindTab) == 1 && 0 < I(kShipCount)) {
            I(kKindTab) = 0;
            int row = I(kSelectedRow);
            find_next(row);
            I(kSelectedRow) = row;
            select_ship_row();
        }
        update_shown_offer();
        return;
    default:
        return;
    }
}

// ---- the tick ----

void Trade::tick()
{
    // TradeUI_Tick (0x64d090)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto step = [](float v, double d) { return static_cast<float>(static_cast<double>(v) + d); };
    if (I(kTickerQueueCount) != 0)
        F(kTickerScroll) = step(F(kTickerScroll), 0.8);
    if (I(kViewMode) != 8)
        return;
    // the orders' panel slides in (no orders) or out
    float& shift = F(kNoOrdersShift);
    const float max = F(kNoOrdersShiftMax);
    bool grow = false;
    if (I(kRecordCounts + static_cast<uint32_t>(I(kPlayer)) * 4) < 1) {
        F(kNoOrdersShiftTarget) = max;
        grow = max != 0.0f;
    }
    if (!grow) {
        if (I(kRecordCounts + static_cast<uint32_t>(I(kPlayer)) * 4) >= 1)
            F(kNoOrdersShiftTarget) = 0.0f;
        if (shift != 0.0f) {
            shift = step(shift, -3.6);
            if (shift < 0.0f)
                shift = 0.0f;
        } else if (F(kNoOrdersShiftTarget) == max) {
            grow = true;
        }
    }
    if (grow && shift != max) {
        shift = step(shift, 3.6);
        if (max < shift)
            shift = max;
    }
    // the unused row fade
    float& fade = F(kRowFade);
    float& fade_target = F(kRowFadeTarget);
    if (fade_target == 0.0f && fade != 0.0f) {
        fade = step(fade, -0.03);
        if (fade <= 0.0f) {
            fade = 0.0f;
            fade_target = 1.0f;
        }
    } else if (fade_target == 1.0f && fade != 1.0f) {
        fade = step(fade, 0.03);
        if (1.0f <= fade)
            fade = 1.0f;
    }
    // the opening and closing animation
    if (B(kPlayOpening)) {
        float& of = F(kOpenFrame);
        if (!B(kClosing)) {
            if (!B(kOpened) && B(kSceneDrawn)) {
                of = step(of, 0.36363637);
                if (50.0f < of)
                    of = 50.0f;
            }
        } else {
            of = step(of, -0.6);
            if (of < 0.0f)
                of = 0.0f;
        }
    }
    // the preview's slide
    float& slide = F(kPreviewSlide);
    const float target = F(kSlideTarget);
    if (target != slide) {
        if (target <= slide) {
            if (target < slide) {
                slide = step(slide, -0.05);
                if (slide < target)
                    slide = target;
            }
        } else {
            slide = step(slide, 0.05);
            if (target < slide)
                slide = target;
        }
    }
    // the selection follows its slot when the market changed under it
    if (I(kSelectedRow) != kNone) {
        const int s = slot_of_row(I(kSelectedRow));
        const int sel = I(kSelectedSlot);
        const int kind = m.at<int16_t>(slot_rec(sel) + kSlotKind);
        if (sel != s && 0 < kind) {
            I(kShownKindTab) = kind - 1;
            int row = 0;
            for (int i = 0; i < sel; i++)
                if (m.at<int16_t>(slot_rec(i) + kSlotKind) - 1 == I(kShownKindTab))
                    row++;
            I(kSelectedRow) = row;
            B(kRowShown) = 1;
            fade_target = 1.0f;
            I(kShownRow) = row;
            I(kKindTab) = I(kShownKindTab);
            if (fade != 0.0f)
                fade_target = 0.0f;
        }
    }
    for (auto [count, scroll] : {std::pair{kShipCount, kShipScroll}, std::pair{kTankCount, kTankScroll}}) {
        if (I(count) - 8 < I(scroll))
            I(scroll) = I(count) - 8;
        if (I(scroll) < 0)
            I(scroll) = 0;
    }
    F(kLightClock) = step(F(kLightClock), 0.0006);
}

} // namespace ig2::ui
