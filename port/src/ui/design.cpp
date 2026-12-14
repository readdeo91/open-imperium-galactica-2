#include "ui/design.h"

#include "ui/assets.h"
#include "ui/design_globals.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/textedit.h"
#include "ui/uiprim.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

using namespace design;

// ---- helpers ----

uint8_t* Design::player_design(int index)
{
    // g_EmpireUnitDesigns[player] + index * 0x84 (record 0 is the array's first)
    auto& list = game_.unit_designs.at(static_cast<std::size_t>(game_.mem.at<int32_t>(kPlayer)));
    if (index >= 0 && static_cast<std::size_t>(index) < list.size())
        return list[static_cast<std::size_t>(index)].data();
    return game_.mem.ptr(kEditDesign, 0x84); // (past the array: the original reads whatever is there)
}

uint8_t* Design::shown_design()
{
    // g_DesignUI_EditMode 0: the selected design; else g_DesignUI_EditDesign
    if (game_.mem.at<int32_t>(kEditMode) == 0)
        return player_design(game_.mem.at<int32_t>(kSelectedDesign));
    return game_.mem.ptr(kEditDesign, 0x84);
}

bool Design::any_item_fits(int slot, int min_status)
{
    // Design_ItemFitsSlot(chassis, item, slot, status, player, race) for items 1..0xc0
    const uint8_t* d = shown_design();
    int chassis, race;
    std::memcpy(&chassis, d + 0x44, 4);
    race = *reinterpret_cast<const int16_t*>(d + 0x40);
    const int e = game_.mem.at<int32_t>(kPlayer);
    for (int item = 1; item < 0xc1; item++)
        if (design_item_fits_slot(game_, chassis, item, slot, min_status, e, race))
            return true;
    return false;
}

int Design::slot_count(int race, int model)
{
    return design_count_slots(game_, race, model); // Design_CountSlots (inlined in the original)
}

int Design::slot_capacity(const uint8_t* d, int slot)
{
    // the slot's capacity, at most the item's g_Item_MaxPerSlot
    Memory& m = game_.mem;
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int race = *reinterpret_cast<const int16_t*>(d + 0x40);
    const int set = m.at<int32_t>(kRaceSlotSet + static_cast<uint32_t>(race) * 4);
    const int cap = m.at<int32_t>(layout_rec(set, chassis, slot) + 4);
    const int max = m.at<uint8_t>(item_rec(d[0x50 + slot]) + 0x24);
    return cap < max ? cap : max;
}

bool Design::ui_element_visible(int n)
{
    // IsUIElementVisible (0x4e0280): flag 0x40 clear
    return !(game_.mem.at<uint32_t>(0xa03b98 + static_cast<uint32_t>(n + 0x1e) * 0x80 + 0x78) & 0x40);
}

void Design::start_name_edit()
{
    // the design's name edited in place (field 0x33), the first key replacing it
    Memory& m = game_.mem;
    m.at<int32_t>(kTextEditX) = m.at<int32_t>(kNameX);
    m.at<int32_t>(kTextEditY) = m.at<int32_t>(kNameY);
    m.at<uint32_t>(kTextEditBuffer) = kEditDesign;
    m.at<int32_t>(kTextEditCursor) = static_cast<int32_t>(std::strlen(reinterpret_cast<const char*>(m.ptr(kEditDesign, 0x84))));
    m.at<uint8_t>(kTextEditActive) = 1;
    m.at<int32_t>(kTextEditField) = 0x33;
    m.at<int32_t>(kTextEditMaxLen) = 0x10;
    m.at<int32_t>(kTextEditFont) = 2;
    m.at<int32_t>(kTextEditColour) = 2;
    m.at<uint8_t>(kTextEditReplace) = 1;
}

void Design::remove_pod_mark()
{
    // Light_Remove(&g_DesignUI_PodMark): the mark is never added, so only its state
    if (game_.mem.at<int32_t>(kPodMarkState) != 10000)
        game_.mem.at<int32_t>(kPodMarkState) = 10000;
}

void Design::clear_edit_state()
{
    game_.mem.at<uint8_t>(kEditing) = 0;
    remove_pod_mark();
}

void Design::finish_edit(bool replace)
{
    // the edit kept: unless a version with the same slots, the empty slots are cleared
    // and command 0x33 (mode, design, the record, replace) sent; the name's edit ends
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kPlayer);
    clear_edit_state();
    unit_design_recalc_stats(game_, e, -1, false, true);
    if (m.at<int32_t>(kEditMode) != 0) {
        if (m.at<int32_t>(kEditMode) != 2 || !unit_design_is_same_slots(game_, e, m.at<int32_t>(kSelectedDesign), -1)) {
            unit_design_clear_empty_slots(game_, e, -1);
            const uint8_t* d = m.ptr(kEditDesign, 0x84);
            sync_multiplayer_state(game_, 0x33, e,
                                   {CommandArg(m.at<int32_t>(kEditMode)), CommandArg(m.at<int32_t>(kSelectedDesign)),
                                    CommandArg(std::vector<uint8_t>(d, d + 0x84)), CommandArg(CommandArg::Byte{static_cast<uint8_t>(replace)})});
        }
        m.at<int32_t>(kEditMode) = 0;
        if (m.at<uint8_t>(kTextEditActive) && m.at<int32_t>(kTextEditField) == 0x33)
            m.at<uint8_t>(kTextEditActive) = 0;
    }
}

// ---- entering and leaving ----

void Design::enter()
{
    // DesignUI_EnterScreen (0x476980)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(kSceneDrawn) = 0;
    const int came_from = I(kSetUpViewMode);
    I(kCameFromView) = came_from;
    bool opened;
    if (came_from == 10 || came_from == 1 || came_from == 0xd) {
        B(kPlayOpening) = 0;
        opened = true;
    } else {
        B(kPlayOpening) = B(kOpeningOption);
        opened = B(kOpeningOption) == 0;
    }
    F(kEnterValue) = opened ? 3.0f : 29.0f; // g_DesignUI_EnterValue_Unused
    B(kOpened) = opened;
    B(kInitDone) = !opened;
    prims_.set_reset(kPanels);
    for (int i = 0; i < 15; i++)
        I(kRowReveal + static_cast<uint32_t>(i) * 4) = -10 * i;
    B(kDesignChanged) = 0;
    // PlayWavFile(screens\design_screen21.wav): no sound yet
    for (int i = 0; i < kCarousel; i++)
        B(carousel_rec(i) + 0x21) = 0;
    const bool back = (I(0x9f3d04) == 5 && came_from == 10) || (came_from == 1 && I(0x941d80) == 5) ||
                      (came_from == 0xd && I(0x990b04) == 5); // the messages', help's or options' return view
    if (back) {
        I(kWantedModel) = I(kShownModel);
        I(kModelSwapDir) = 0;
        B(kRestoring) = 1;
    } else {
        F(kPulsePhase) = 0.0f;
        F(kClock) = 0.0f;
        F(kBackgroundPulse) = 0.0f;
        I(kModelSwapDir) = -1;
        I(kWantedModel) = -1;
        B(kRestoring) = 0;
    }
    F(kModelSwapOffset) = F(kModelSwapDistance);
    I(kShownModel) = -1;
    B(kCarouselModelsLoaded) = 0;
    for (int k = 0; k < 24; k++) {
        const uint32_t r = model_rec(k);
        B(r + 9) = 0;
        B(r + 8) = 0;
        for (uint32_t o = 0x120; o <= 0x130; o += 4)
            m.at<int32_t>(r + o) = 0; // the pods' coloured flags
    }
    I(kPodMarkState) = 10000;
    B(kFlyInDone) = 0;
    B(kEditing) = 0;
    F(kCarouselFlyIn) = 0.0f;
    B(kCarouselHovering) = 0;
    B(kPickSlotFromList) = 0;
    B(kPodHeld) = 0;
    B(kModelSlidIn) = 0;
    I(kPressedButton) = -1;
    I(kPrevPressedButton) = -1;
    B(kButtonPressNew) = 0;
    I(kPickedPodObject) = -1;
    I(kSelectedPodIndex) = -1;
    B(kModelDragging) = 0;
    B(kClosing) = 0;
    B(kMakeEmptyHover) = 0;
    I(kListSlotToPick) = -1;
    m.at<uint32_t>(0x99c694) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 4;                         // g_Screen_EnterValue_Unused
    I(kEditMode) = 0;
    B(kItemMenuOpen) = 0;
    B(kSlotItemMenuOpen) = 0;
    B(kChassisMenuOpen) = 0;
    B(kSellMenuOpen) = 0;
    B(kNewVersionMenuOpen) = 0;
    I(kListScroll) = 0;
    I(kSelectedSlot) = 0;
    build_design_list();
    I(kSelectedDesign) = list_.at(static_cast<std::size_t>(I(kListPos)));
    load_scene();
    // (PlaySoundEffectFile(screens\design_screen21.wav) unless opened: no sound yet)
    if (B(0x99c68e))
        game_.not_ported("design screen: the demo mode (DemoMode_ShowModel)");
    built_ = true;
}

void Design::leave()
{
    // DesignUI_LeaveScreen (0x476c90): with the opening animation on, the screen closes
    // (drawn and the game run until its frame is back at 0, twice) before the view
    // changes to anything but the messages (10), the help (1) or the options (13)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kPlayOpening) = B(kOpeningOption);
    B(kInitDone) = 1;
    I(kModelSwapDir) = 1;
    const int view = I(kViewMode);
    const bool kept = view == 10 || view == 1 || view == 0xd;
    if (B(kOpeningOption) && !kept) {
        if (B(0x99c68e))
            game_.not_ported("design screen: the demo mode (DemoMode_ShowModel)");
        int zeros = 0;
        I(kViewMode) = 5;
        B(kClosing) = 1;
        I(kCloseToView) = view;
        // (screens\design_screen23.wav: no sound yet)
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (zeros == 2)
                    break;
                zeros++;
                if (zeros == 2 && I(kPodMarkState) != 10000)
                    remove_pod_mark();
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
        // the screen drawn once more and kept as the next screen's background
        B(0x99c580) = 1; // g_UI_TransitionActive
        draw();
        assets_.capture_screen_to_image(2);
        B(0x99c580) = 0;
    }
    const Handle top = scene_.world_object();
    if (!kept) {
        for (int* l : {&ambient_light_, &main_light_, &blue_light_})
            if (*l >= 0)
                top->lights.at(static_cast<std::size_t>(*l)).type = -1; // Light_Remove
        if (orange_light_ >= 0) {
            const Handle six = Scene::sub_object(background_, 6);
            if (six)
                six->lights.at(static_cast<std::size_t>(orange_light_)).type = -1;
        }
        ambient_light_ = main_light_ = orange_light_ = blue_light_ = -1;
    }
    // the buttons' materials back (SetSubObjectProperty of the saved ones): the scene
    // is built anew on the next entry
    // UIImage_Unload(0x5f); RegisterGameSound(design_screen21.wav)
    for (int k = 0; k < 24; k++) {
        const uint32_t r = model_rec(k);
        if (!B(r + 9))
            continue;
        for (int p = 0; p < 0x14; p++) {
            if (B(r + 0x120 + static_cast<uint32_t>(p))) {
                PodLight& pl = pod_lights_[k][p];
                if (pl.h && pl.light >= 0)
                    pl.h->lights.at(static_cast<std::size_t>(pl.light)).type = -1;
                pl.light = -1;
            }
            B(r + 0x120 + static_cast<uint32_t>(p)) = 0;
        }
    }
    init_game_variables(game_);
    B(kInitDone) = 0;
    B(kOpened) = 0;
    remove_overlay_objects();
    built_ = false;
}

void Design::enter2()
{
    // DesignUI_EnterStep2 (0x479440)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    I(0xa03b84) = 0x56; // g_UI_ElementCount
    I(0xa03b70) = 0x5f; // g_UI_MaskResource
    set_click_mask(game_, assets_, 0x5f);
    m.at<uint8_t>(kEditing) = 0;
    remove_pod_mark();
    const auto t = [&](int c) { return game_.text.get(5, 1, c).c_str(); };
    create_ui_element(game_, 1, 2, 0, 0x128, 0x42, 0x30, t(1), 0, 1);
    create_ui_element(game_, 2, 3, 0x41, 0x127, 0x43, 0x31, t(2), 1, 1);
    create_ui_element(game_, 3, 4, 0, 0x157, 0x42, 0x31, t(3), 1, 1);
    create_ui_element(game_, 4, 5, 0x41, 0x157, 0x44, 0x32, t(4), 0, 1);
    create_ui_element(game_, 5, 2, 0, 0x128, 0x42, 0x30, t(5), 0, 1);
    create_ui_element(game_, 6, 3, 0x41, 0x127, 0x43, 0x31, t(6), 1, 1);
    create_ui_element(game_, 7, 4, 0, 0x157, 0x42, 0x31, t(7), 1, 1);
    create_ui_element(game_, 8, 5, 0x41, 0x157, 0x44, 0x32, t(8), 1, 1);
    create_ui_element(game_, 9, 0, 5, 0x5d, 0x7b, 0xe9, t(9), 0, 1); // the list
    create_ui_element(game_, 10, 0, I(kScrollBarX), I(kScrollBarY), 10, 0xea, t(10), 0, 1);
    create_ui_element(game_, 0x54, 0, 0x1f2, 0x5c, 0x8a, 0xea, t(0xb), 0, 1); // the slot list
    create_ui_element(game_, 0x55, 0, 0x1f2, 0x5c, 0x8a, 0xea, "", 0, 1);     // the pods' tooltip
    create_ui_element(game_, 0x56, 0, I(kNameX) - 3, I(kNameY) - 3, 0x66, 0xe, t(0xc), 0, 1); // the name
    // the slots' - and + (0x33 + 2k, 0x34 + 2k for the row k, from 0)
    for (int k = 0; k < 16; k++) {
        const int y = I(kSlotListY) + k * 0xf + 1;
        create_ui_element(game_, 0x33 + 2 * k, 0, I(kSlotListX) + 0x55, y, 0x14, 0xe, t(0xd), 0, 1);
        create_ui_element(game_, 0x34 + 2 * k, 0, I(kSlotListX) + 0x6e, y, 0x14, 0xe, t(0xe), 0, 1);
    }
    disable_ui_element_range(game_, 0xb, 0x52);
    show_ui_element(game_, 0x55);
}

void Design::enter3()
{
    // DesignUI_EnterStep3 (0x4798e0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (F(kCarouselOpen) != 0.0f) {
        disable_ui_element_range(game_, 1, I(0xa03b84) + 1);
        return;
    }
    uint8_t* d = shown_design();
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int race = *reinterpret_cast<int16_t*>(d + 0x40);
    if (I(kEditMode) == 0) {
        const int hull = I(chassis_rec(chassis) + 0xc);
        if (I(kListCount) < 1 || B(item_rec(hull) + 0x26) || d[0x19]) {
            hide_ui_element(game_, 1);
            show_ui_element(game_, 2);
            show_ui_element(game_, 3);
            show_ui_element(game_, 4);
        } else {
            for (int n = 1; n <= 4; n++)
                hide_ui_element(game_, n);
        }
        disable_ui_element_range(game_, 5, 8);
        hide_ui_element_range(game_, 9, 10);
    } else {
        disable_ui_element_range(game_, 1, 4);
        hide_ui_element_range(game_, 5, 8);
        disable_ui_element_range(game_, 9, 10);
    }
    int first_off;
    if (I(kEditMode) == 0) {
        first_off = 0x1f;
    } else {
        show_ui_element(game_, 0x1f);
        show_ui_element(game_, 0x20);
        if (F(kCarouselOpen) == 0.0f && F(kCarouselFlyIn) == 0.0f && F(kModelSwapOffset) == 0.0f && I(kSelectedSlot) != 0 &&
            B(kEditing)) {
            if (slot_capacity(d, I(kSelectedSlot)) > 1) {
                // (the up and down buttons at 0, 0: their places are the mask's)
                create_ui_element(game_, 0x20, 1, 0, 0, 0x20, 9, game_.text.get(5, 1, 0xd).c_str(), 0, 1);
                create_ui_element(game_, 0x1f, 6, 0, 0, 0x20, 9, game_.text.get(5, 1, 0xe).c_str(), 0, 1);
            }
        }
        first_off = slot_count(race, chassis) + 0x1f;
    }
    disable_ui_element_range(game_, first_off, 0x32);
    if (B(kOpened) && !B(kClosing)) {
        uint8_t* d2 = shown_design();
        int c2;
        std::memcpy(&c2, d2 + 0x44, 4);
        if (F(kCarouselOpen) == 0.0f && slot_count(*reinterpret_cast<int16_t*>(d2 + 0x40), c2) > 0)
            hide_ui_element(game_, 0x54);
        else
            show_ui_element(game_, 0x54);
    }
    update_button_textures();
    show_ui_element(game_, 0xc);
    enable_ui_element(game_, 0x56,
                      !(I(kEditMode) < 1 || (B(kTextEditActive) && I(kTextEditField) == 0x33)));
}

void Design::build_design_list()
{
    // DesignUI_BuildDesignList (0x479cb0): the player's designs of a kind (+0x16) not
    // below 0 and listed (+0x18), from 1, sorted by chassis (an insertion sort from
    // the back); the selected design is the list's at g_DesignUI_ListPos
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int e = I(kPlayer);
    const int num = I(kNumDesigns + static_cast<uint32_t>(e - 1) * 4);
    list_.assign(static_cast<std::size_t>(num + 2), 0);
    int count = 0;
    I(kListCount) = 0;
    for (int i = 1; i <= num; i++) {
        const uint8_t* d = player_design(i);
        if (*reinterpret_cast<const int16_t*>(d + 0x16) >= 0 && d[0x18]) {
            count++;
            list_[static_cast<std::size_t>(count)] = i;
        }
    }
    I(kListCount) = count;
    const auto chassis = [&](int k) {
        int c;
        std::memcpy(&c, player_design(list_[static_cast<std::size_t>(k)]) + 0x44, 4);
        return c;
    };
    for (int i = count - 1; i >= 1; i--) {
        for (int j = i; j < count; j++) {
            if (chassis(j) <= chassis(j + 1))
                break;
            std::swap(list_[static_cast<std::size_t>(j)], list_[static_cast<std::size_t>(j + 1)]);
        }
    }
    list_[0] = 0;
    if (count > 0) {
        const int pos = I(kListPos);
        I(kSelectedDesign) = pos >= 0 && static_cast<std::size_t>(pos) < list_.size() ? list_[static_cast<std::size_t>(pos)] : 0;
        return;
    }
    I(kListPos) = 0;
    I(kSelectedDesign) = list_[0];
}

void Design::start_new_version()
{
    // DesignUI_StartNewVersion (0x477510): the selected design copied to the edit
    // record (mode 3), its name's "v<n>" ending counted up, the name's edit begun
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    // (PlayClickSound(0) on a press: no sound yet)
    I(kEditMode) = 3;
    design_copy_slot(game_, I(kPlayer), I(kSelectedDesign), -1);
    m.at<uint8_t>(kEditing) = 1;
    if (I(kSelectedPodIndex) != -1)
        remove_pod_mark();
    char* name = reinterpret_cast<char*>(m.ptr(kEditDesign, 0x84));
    const int len = static_cast<int>(std::strlen(name));
    I(kPickedPodObject) = -1;
    I(kSelectedPodIndex) = -1;
    I(kSelectedSlot) = 0;
    I(kPressedButton) = 4;
    m.at<uint8_t>(kButtonPressNew) = 1;
    m.at<uint8_t>(kTextEditActive) = 1;
    m.at<int32_t>(kTextEditField) = 0x33;
    int value = 0, mul = 1, i = len - 1;
    for (; i >= 0; i--) {
        const char c = name[i];
        if (c == 'v' || c == 'V' || c < '0' || c > '9')
            break;
        value += (c - '0') * mul;
        mul *= 10;
    }
    if (i > 0 && value != 0 && (name[i] == 'v' || name[i] == 'V'))
        std::snprintf(name + i, static_cast<std::size_t>(0x84 - i), "v%d", value + 1);
    m.at<int32_t>(kTextEditX) = I(kNameX);
    m.at<int32_t>(kTextEditFont) = 2;
    m.at<int32_t>(kTextEditColour) = 2;
    m.at<uint32_t>(kTextEditBuffer) = kEditDesign;
    m.at<uint8_t>(kTextEditReplace) = 1;
    m.at<int32_t>(kTextEditMaxLen) = 0x10;
    m.at<int32_t>(kTextEditY) = I(kNameY);
    m.at<int32_t>(kTextEditCursor) = static_cast<int32_t>(std::strlen(name));
}

void Design::key(int vk, int ch, bool down)
{
    // DesignUI_OnKey (0x477710)(key, character, down): Up and Down move in the list; r
    // a copy of the selected design (mode 2), Enter a new version, Escape the edit
    // dropped
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const uint8_t* d = shown_design();
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int e = I(kPlayer);
    bool moved = false;
    int pos = 0;
    if (vk == 0x26) {
        if (down && I(kListPos) >= 2) {
            pos = I(kListPos) - 1;
            if (pos <= I(kListScroll))
                I(kListScroll) = I(kListPos) - 2;
            moved = true;
        }
    } else if (vk == 0x28 && down && I(kListPos) < I(kListCount)) {
        pos = I(kListPos) + 1;
        if (I(kListScroll) + 0xf < pos)
            I(kListScroll) = I(kListScroll) + 1;
        moved = true;
    }
    if (moved) {
        I(kListPos) = pos;
        I(kSelectedDesign) = list_.at(static_cast<std::size_t>(pos));
    }
    const bool usable = I(kListCount) > 0 && m.at<uint8_t>(item_rec(I(chassis_rec(chassis) + 0xc)) + 0x26) == 0 && d[0x19] == 0;
    if (ch == 0x72 && down && I(kEditMode) == 0 && usable) {
        // (PlayClickSound(0) on a press: no sound yet)
        I(kPressedButton) = 3;
        m.at<uint8_t>(kButtonPressNew) = 1;
        m.at<uint8_t>(kEditing) = 1;
        if (I(kSelectedPodIndex) != -1)
            remove_pod_mark();
        I(kPickedPodObject) = -1;
        I(kSelectedPodIndex) = -1;
        I(kSelectedSlot) = 0;
        I(kEditMode) = 2;
        design_copy_slot(game_, e, I(kSelectedDesign), -1);
        const std::string n = design_make_numbered_name(game_, e, reinterpret_cast<const char*>(player_design(I(kSelectedDesign))));
        std::memcpy(m.ptr(kEditDesign, 0x84), n.c_str(), n.size() + 1);
        start_name_edit();
    }
    if (vk == 0xd) {
        if (down && I(kEditMode) == 0 && usable)
            start_new_version();
    } else if (vk == 0x1b && down && I(kEditMode) != 0) {
        // (PlayClickSound(0) on a press: no sound yet)
        unit_design_recalc_stats(game_, e, -1, false, true);
        I(kPressedButton) = 3;
        m.at<uint8_t>(kButtonPressNew) = 1;
        clear_edit_state();
        I(kEditMode) = 0;
        I(kSelectedSlot) = 0;
        build_design_list();
        if (m.at<uint8_t>(kTextEditActive) && I(kTextEditField) == 0x33)
            m.at<uint8_t>(kTextEditActive) = 0;
    }
}

void Design::end_name_edit()
{
    // DesignUI_EndNameEdit (0x479dd0)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kTextEditActive) && m.at<int32_t>(kTextEditField) == 0x33)
        m.at<uint8_t>(kTextEditActive) = 0;
}

void Design::unload_carousel_models()
{
    // the carousel's loaded models unregistered (UnregisterObject, UnregisterObject_ByID)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kCarouselModelsLoaded))
        return;
    for (int i = 0; i < m.at<int32_t>(kCarouselCount) && i < kCarousel; i++) {
        const uint32_t r = carousel_rec(i);
        if (m.at<uint8_t>(r + 0x21)) {
            Scene::unregister(carousel_[i].h);
            carousel_[i].light = -1;
            m.at<uint8_t>(r + 0x21) = 0;
            m.at<uint8_t>(r) = 0;
        }
    }
}

void Design::cancel_edit()
{
    // DesignUI_CancelEdit (0x477a60): Escape in the name's edit: the carousel closed
    // (or its picked item sent in), the edit dropped
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (I(kEditMode) == 0)
        return;
    if (I(kCarouselDir) == 1) {
        if (I(kCarouselPicked) == -1)
            I(kCarouselDir) = -1;
        else if (F(kCarouselFlyIn) == 0.0f && F(kCarouselOpen) == 1000.0f)
            F(kCarouselFlyIn) = 1000.0f;
    }
    if (B(kPodHeld))
        B(kPodHeld) = 0;
    unload_carousel_models();
    B(kItemMenuOpen) = 0;
    B(kSlotItemMenuOpen) = 0;
    // (PlayClickSound(0) on a press: no sound yet)
    unit_design_recalc_stats(game_, I(kPlayer), -1, false, true);
    I(kPressedButton) = 3;
    B(kButtonPressNew) = 1;
    clear_edit_state();
    I(kEditMode) = 0;
    I(kSelectedSlot) = 0;
    build_design_list();
    if (B(kTextEditActive) && I(kTextEditField) == 0x33)
        B(kTextEditActive) = 0;
    refresh_current_planet_ui(game_);
}

// ---- the frame ----

std::string Design::sell_text()
{
    // g_DesignUI_SellTexts + the units' value: their sum (Design_SumUnitValue) over 2
    // (10 for +0x36 designs, 0.5 for the player's destroyers with
    // g_Story_DestroyerDoublePrice); 0 for designs of id 0x6a5..2999 but 0x8fc, 0x8fd,
    // 0x906 and 0x924..0x937
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kPlayer);
    const int sel = m.at<int32_t>(kSelectedDesign);
    const uint8_t* d = player_design(sel);
    float div = 2.0f;
    if (d[0x36])
        div = 10.0f;
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    if (m.at<int32_t>(0xba1444) != 0 && chassis == 5 && *reinterpret_cast<const int16_t*>(d + 0x40) == e)
        div = 0.5f;
    int id;
    std::memcpy(&id, d + 0x80, 4);
    int value;
    if ((0x6a4 < id && id < 3000 && id != 0x8fc && id != 0x8fd && id != 0x906 && (id < 0x924 || 0x937 < id)) || div < 0.0f)
        value = 0;
    else
        value = ftol(static_cast<float>(design_sum_unit_value(game_, e, 0, sel)) / div);
    return game_.text.get(0x11, 3, 0x1c) + std::to_string(value); // g_DesignUI_SellTexts (text 0x11/3/0x1c)
}

std::string Design::new_version_line()
{
    // the new version's cost: (the units x the new price - their value) x 2, not below
    // 0; text 0x11/3/0x21 (g_DesignUI_NewVersionText_1) when the empire has the money
    // (or nothing is to pay), else 0x11/3/0x22, then " - $" and the sum
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kPlayer);
    const int sel = m.at<int32_t>(kSelectedDesign);
    int cost = (design_count_units(game_, e, 0, sel) * m.at<int32_t>(kEditDesign + 0x24) - design_sum_unit_value(game_, e, 0, sel)) * 2;
    if (cost < 0)
        cost = 0;
    const double money = get_empire_money(game_, e, 0);
    const bool can = static_cast<double>(cost) <= money || cost < 1;
    return game_.text.get(0x11, 3, can ? 0x21 : 0x22) + " - $" + std::to_string(cost);
}

void Design::frame()
{
    // DesignUI_Frame (0x477bb0): the pressed element's action
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    const int old_slot = I(kSelectedSlot);
    const int old_design = I(kSelectedDesign);
    const int e = I(kPlayer);
    const int mx = I(kMouseX), my = I(kMouseY);
    const bool pressed = B(kPressed), released = B(kReleased), left = B(kLeftDown);
    B(kMakeEmptyHover) = 0;
    const int hover = I(kHover);
    const auto status = [&](int item) { return m.at<uint8_t>(item_rec(item) + 0x45 + static_cast<uint32_t>(e)); };
    const auto chassis_usable = [&](int c) {
        const int hull = I(chassis_rec(c) + 0xc);
        return status(hull) == 5 && m.at<uint8_t>(item_rec(hull) + 0x26) == 0;
    };
    bool done = false; // LAB_004793e4
    if (B(kOpened) && !B(kClosing) && hover == 0x54) {
        // the slot list: a press on a slot selects it (and, editing, opens its items'
        // menu); the menu's item under the mouse goes in on the release
        if (F(kCarouselOpen) != 0.0f) {
            done = true;
        } else {
            // (PlayClickSound(0) on a press: no sound yet)
            uint8_t* d = shown_design();
            int chassis;
            std::memcpy(&chassis, d + 0x44, 4);
            const int race = *reinterpret_cast<int16_t*>(d + 0x40);
            if (pressed)
                I(kMenuHover) = -1;
            if (released) {
                if (I(kMenuHover) != -1 && B(kEditing)) {
                    const int slot = I(kSelectedSlot);
                    if (I(kMenuHover) == 0) {
                        d[slot + 0x50] = 0;
                        d[slot + 0x5d] = 0;
                        unit_design_recalc_stats(game_, e, -1, false, true);
                    } else {
                        for (int item = 0; item < 0xc1; item++) {
                            if (design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 5, e, race) && I(kMenuHover) == item) {
                                if (item == 0x12 && I(chassis_rec(chassis) + 0xc) == 5)
                                    tutorial_signal_event(game_, 0xb);
                                const int s = I(kSelectedSlot);
                                d[s + 0x50] = static_cast<uint8_t>(item);
                                const int set = I(kRaceSlotSet + static_cast<uint32_t>(race) * 4);
                                const int cap = I(layout_rec(set, chassis, s) + 4);
                                const int max = m.at<uint8_t>(item_rec(item & 0xff) + 0x24);
                                d[s + 0x5d] = static_cast<uint8_t>(cap < max ? cap : max);
                                unit_design_recalc_stats(game_, e, -1, false, true);
                            }
                        }
                    }
                }
                I(kMenuHover) = -1;
            }
            const int slots = slot_count(race, chassis);
            int y = I(kSlotListY);
            for (int s = 1; s <= slots; s++, y += 0xf) {
                if (!released && (pressed || !B(kEditing)) && left && I(kSlotListX) < mx && mx < I(kSlotListX) + 0x73 &&
                    y + 0xf < my && my <= y + 0x1e) {
                    I(kSelectedSlot) = s;
                    if (B(kEditing)) {
                        B(kSlotItemMenuOpen) = 1;
                        B(kHoverLocked) = 1;
                    }
                }
            }
            if (left && B(kHoverLocked) && !pressed) {
                I(kMenuHover) = -1;
                int row = 0;
                for (int item = 0; item < 0xc1; item++) {
                    if (!design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 5, e, race))
                        continue;
                    const int base = I(kSelectedSlot) * 0xf + I(kSlotListY);
                    if (I(kSlotItemMenuX) < mx && mx < I(kSlotItemMenuX) + 0x6e && row + base + 2 <= my &&
                        my < row + (I(kSelectedSlot) * 3 + 3) * 5 + I(kSlotListY))
                        I(kMenuHover) = item;
                    row += 0xd;
                }
            }
        }
    }
    if (!done && hover == 1) {
        // a new design: the chassis menu while held, the chassis under the mouse taken
        // on the release (mode 1)
        if (!B(kChassisMenuOpen) && !pressed) {
            done = true;
        } else {
            // (PlayClickSound(0) on a press: no sound yet)
            I(kPressedButton) = 0;
            B(kButtonPressNew) = 1;
            if (!released) {
                if (!B(kChassisMenuOpen)) {
                    int n = 0;
                    for (int c = 1; c <= 24; c++)
                        if (chassis_usable(c))
                            n++;
                    m.at<int32_t>(kSellMenuX) = mx + 0xc;
                    m.at<int32_t>(kSellMenuY) = n * -0xd + 0x16e;
                }
                I(kMenuHover) = -1;
                int y = m.at<int32_t>(kSellMenuY);
                for (int c = 1; c <= 24; c++) {
                    if (!chassis_usable(c))
                        continue;
                    if (m.at<int32_t>(kSellMenuX) <= mx && mx <= m.at<int32_t>(kSellMenuX) + 0x78 && y <= my && my < y + 0xd)
                        I(kMenuHover) = c;
                    y += 0xd;
                }
                B(kChassisMenuOpen) = 1;
                B(kHoverLocked) = 1;
            } else {
                if (I(kMenuHover) > 0) {
                    B(kEditing) = 1;
                    if (I(kSelectedPodIndex) != -1)
                        remove_pod_mark();
                    I(kPickedPodObject) = -1;
                    I(kSelectedPodIndex) = -1;
                    I(kSelectedSlot) = 0;
                    I(kEditMode) = 1;
                    initialize_unit_design(game_, e, -1);
                    I(kEditDesign + 0x44) = I(kMenuHover);
                    m.at<int16_t>(kEditDesign + 0x40) = m.at<uint8_t>(kEmpireRace + static_cast<uint32_t>(e));
                    unit_design_recalc_stats(game_, e, -1, false, true);
                    const int hull = I(chassis_rec(I(kMenuHover)) + 0xc);
                    const std::string n = design_make_numbered_name(game_, e, reinterpret_cast<const char*>(m.ptr(item_rec(hull), 0x40)));
                    std::memcpy(m.ptr(kEditDesign, 0x84), n.c_str(), n.size() + 1);
                    start_name_edit();
                }
                B(kChassisMenuOpen) = 0;
            }
        }
    }
    if (!done && hover == 2) {
        // a copy of the selected design (mode 2) with a numbered name
        // (PlayClickSound(0) on a press: no sound yet)
        I(kPressedButton) = 3;
        B(kButtonPressNew) = 1;
        B(kEditing) = 1;
        if (I(kSelectedPodIndex) != -1)
            remove_pod_mark();
        I(kPickedPodObject) = -1;
        I(kSelectedPodIndex) = -1;
        I(kSelectedSlot) = 0;
        I(kEditMode) = 2;
        design_copy_slot(game_, e, I(kSelectedDesign), -1);
        const std::string n = design_make_numbered_name(game_, e, reinterpret_cast<const char*>(player_design(I(kSelectedDesign))));
        std::memcpy(m.ptr(kEditDesign, 0x84), n.c_str(), n.size() + 1);
        start_name_edit();
    }
    if (!done && hover == 3)
        start_new_version();
    if (!done && hover == 4) {
        // sell: the menu while held, command 0x34 (design, 2, 0) on the release over it
        if (B(0xbc8198)) { // g_TutorialWaitClickFlag
            done = true;
        } else if (!B(kSellMenuOpen) && !pressed) {
            done = true;
        } else {
            // (PlayClickSound(0): no sound yet)
            I(kPressedButton) = 5;
            B(kButtonPressNew) = 1;
            if (!released) {
                if (!B(kSellMenuOpen)) {
                    m.at<int32_t>(kSellMenuX) = mx + 0x10;
                    m.at<int32_t>(kSellMenuY) = my - 8;
                }
                I(kMenuHover) = -1;
                const int len = static_cast<int>(sell_text().size());
                if (m.at<int32_t>(kSellMenuX) <= mx && mx <= m.at<int32_t>(kSellMenuX) + len * 6 && m.at<int32_t>(kSellMenuY) <= my &&
                    my < m.at<int32_t>(kSellMenuY) + 0xd)
                    I(kMenuHover) = 1;
                B(kSellMenuOpen) = 1;
                B(kHoverLocked) = 1;
            } else {
                if (I(kMenuHover) > 0)
                    sync_multiplayer_state(game_, 0x34, e,
                                           {CommandArg(I(kSelectedDesign)), CommandArg(I(kMenuHover) + 1),
                                            CommandArg(m.at<int32_t>(0x99c684))}); // g_Sync_ZeroArg_NeverSet
                B(kSellMenuOpen) = 0;
                build_design_list();
            }
        }
    }
    bool skip_rest = false; // LAB_00478c38
    if (!done && hover == 5) {
        // done: the edit kept; for a new version (mode 3) a menu: the version replacing
        // the old one (its units refitted, paid for) or kept beside it
        if (F(kCarouselOpen) != 0.0f) {
            done = true;
        } else if (I(kEditMode) != 3) {
            if (!pressed) {
                done = true;
            } else {
                // (PlayClickSound(0): no sound yet)
                I(kPressedButton) = 0;
                B(kButtonPressNew) = 1;
                unit_design_recalc_stats(game_, e, -1, false, true);
                if (I(kWantedModel) == 6)
                    for (int s = 1; s <= I(kEditDesign + 0x4c); s++)
                        if (m.at<uint8_t>(kEditDesign + 0x50 + static_cast<uint32_t>(s)))
                            tutorial_signal_event(game_, 0xc);
                finish_edit(false);
                B(0xa03b5c) = 1; // g_Mouse_LastInUpdateLoop
                skip_rest = true;
            }
        } else if (!B(kNewVersionMenuOpen) && !pressed) {
            done = true;
        } else {
            // (PlayClickSound(0): no sound yet)
            I(kPressedButton) = 0;
            B(kButtonPressNew) = 1;
            unit_design_recalc_stats(game_, e, -1, false, true);
            const bool single = player_design(I(kSelectedDesign))[0x37] != 0;
            if (!released) {
                const std::string line = new_version_line();
                const std::string first = game_.text.get(0x11, 3, 0x20); // g_DesignUI_NewVersionText
                const int len0 = single ? 0 : static_cast<int>(first.size());
                int chars;
                if (len0 < static_cast<int>(line.size()))
                    chars = static_cast<int>(line.size());
                else if (!single)
                    chars = static_cast<int>(first.size());
                else
                    chars = 0;
                m.at<int32_t>(kNewVersionMenuChars) = chars;
                if (!B(kNewVersionMenuOpen)) {
                    const int lim = chars * -8 + 0x274;
                    m.at<int32_t>(kSellMenuX) = mx + 0xc;
                    if (lim < mx + 0xc)
                        m.at<int32_t>(kSellMenuX) = lim;
                    m.at<int32_t>(kSellMenuY) = single ? my - 0x13 : my - 0x22;
                }
                const int rows = 2 - (single ? 1 : 0);
                I(kMenuHover) = -1;
                int y = m.at<int32_t>(kSellMenuY);
                for (int r = 1; r <= rows; r++, y += 0xf)
                    if (m.at<int32_t>(kSellMenuX) <= mx && mx <= m.at<int32_t>(kSellMenuX) + chars * 8 && y <= my && my < y + 0xf)
                        I(kMenuHover) = r;
                B(kNewVersionMenuOpen) = 1;
                B(kHoverLocked) = 1;
            } else {
                bool replace_path = I(kMenuHover) == 2;
                if (!replace_path && single) {
                    if (I(kMenuHover) != 1) {
                        B(kNewVersionMenuOpen) = 0;
                        skip_rest = true;
                    } else
                        replace_path = true;
                }
                if (!skip_rest) {
                    if (replace_path) {
                        // the replacing version, when the empire can pay for the refit
                        int cost = (design_count_units(game_, e, 0, I(kSelectedDesign)) * I(kEditDesign + 0x24) -
                                    design_sum_unit_value(game_, e, 0, I(kSelectedDesign))) * 2;
                        if (cost < 0)
                            cost = 0;
                        if (static_cast<double>(cost) <= get_empire_money(game_, e, 0) || cost < 1)
                            finish_edit(false);
                    } else if (I(kMenuHover) == 1) {
                        // kept beside the old one (replace byte 1)
                        const bool was_editing_name = B(kTextEditActive) && I(kTextEditField) == 0x33;
                        finish_edit(true);
                        if (was_editing_name) {
                            B(kNewVersionMenuOpen) = 0;
                            skip_rest = true;
                        }
                    }
                    if (!skip_rest)
                        B(kNewVersionMenuOpen) = 0;
                }
            }
        }
    }
    (void)skip_rest;
    if (!done && hover == 6) {
        // cancel
        // (PlayClickSound(0): no sound yet)
        unit_design_recalc_stats(game_, e, -1, false, true);
        I(kPressedButton) = 3;
        B(kButtonPressNew) = 1;
        clear_edit_state();
        I(kEditMode) = 0;
        I(kSelectedSlot) = 0;
        build_design_list();
        if (B(kTextEditActive) && I(kTextEditField) == 0x33)
            B(kTextEditActive) = 0;
    }
    if (!done && hover == 7) {
        // the best equipment fitted
        I(kPressedButton) = 4;
        B(kButtonPressNew) = 1;
        unit_design_fit_best_equipment(game_, e, -1, false);
        unit_design_recalc_stats(game_, e, -1, false, true);
    }
    if (!done && hover == 8) {
        // emptied
        I(kPressedButton) = 5;
        B(kButtonPressNew) = 1;
        initialize_unit_design(game_, e, -1);
        unit_design_recalc_stats(game_, e, -1, false, true);
    }
    if (!done && hover == 9) {
        // the list: the row under the mouse
        if (released || ((!B(kHoverLocked) && !pressed) || !left)) {
            done = true;
        } else {
            // (PlayClickSound(0), screens\design_ki1.wav on a press: no sound yet)
            I(kListPos) = ((my - I(kListY)) + 5) / 0xf + 1 + I(kListScroll);
            if (I(kListPos) <= I(kListScroll))
                I(kListPos) = I(kListScroll) + 1;
            if (I(kListCount) <= I(kListPos))
                I(kListPos) = I(kListCount);
            if (I(kListScroll) + 0xf <= I(kListPos))
                I(kListPos) = I(kListScroll) + 0xf;
            B(kHoverLocked) = 1;
            I(kSelectedDesign) = list_.at(static_cast<std::size_t>(I(kListPos)));
        }
    }
    if (!done && hover != 10) {
        const auto cap_of = [&](int slot) {
            // min(the slot's capacity, the item's MaxPerSlot), of the edit record
            const int race = m.at<int16_t>(kEditDesign + 0x40);
            const int set = I(kRaceSlotSet + static_cast<uint32_t>(race) * 4);
            const int cap = I(layout_rec(set, I(kEditDesign + 0x44), slot) + 4);
            const int max = m.at<uint8_t>(item_rec(m.at<uint8_t>(kEditDesign + 0x50 + static_cast<uint32_t>(slot))) + 0x24);
            return cap < max ? cap : max;
        };
        uint8_t* counts = m.ptr(kEditDesign + 0x5d, 0x10);
        if (hover == 0x1f) {
            // the selected slot's count up (repeating after 7 frames held)
            if (F(kCarouselOpen) != 0.0f || F(kCarouselFlyIn) != 0.0f || F(kModelSwapOffset) != 0.0f || I(kSelectedSlot) == 0) {
                done = true;
            } else if (!released) {
                if (pressed)
                    I(kCountUpHold) = 0;
                I(kCountUpHold)++;
                I(kPressedButton) = 2;
                B(kButtonPressNew) = 1;
                if (I(kCountUpHold) == 1 || 7 < I(kCountUpHold)) {
                    if (counts[old_slot] < cap_of(old_slot))
                        counts[old_slot]++;
                    unit_design_recalc_stats(game_, e, -1, false, true);
                }
                B(kHoverLocked) = 1;
            }
        }
        if (!done && hover == 0x20) {
            // and down
            if (F(kCarouselOpen) != 0.0f || F(kCarouselFlyIn) != 0.0f || F(kModelSwapOffset) != 0.0f || I(kSelectedSlot) == 0) {
                done = true;
            } else if (!released) {
                if (pressed)
                    I(kCountDownHold) = 0;
                I(kCountDownHold)++;
                I(kPressedButton) = 1;
                B(kButtonPressNew) = 1;
                if (I(kCountDownHold) == 1 || 7 < I(kCountDownHold)) {
                    if (counts[old_slot] != 0)
                        counts[old_slot]--;
                    unit_design_recalc_stats(game_, e, -1, false, true);
                }
                B(kHoverLocked) = 1;
            }
        }
        if (!done && 0x32 < hover && hover < 0x53) {
            // the slot list's - (0x33 + 2k) and + (0x34 + 2k) of the slot k
            const int slot = (hover - 0x33) / 2;
            const bool minus = (hover - 0x33) % 2 == 0;
            if (!released) {
                if (minus) {
                    if (pressed)
                        I(kSlotCountDownHold) = 0;
                    I(kSlotCountDownHold)++;
                    if (I(kSlotCountDownHold) == 1 || 7 < I(kSlotCountDownHold)) {
                        if (counts[slot] != 0)
                            counts[slot]--;
                        unit_design_recalc_stats(game_, e, -1, false, true);
                    }
                } else {
                    if (pressed)
                        I(kSlotCountUpHold) = 0;
                    I(kSlotCountUpHold)++;
                    if (I(kSlotCountUpHold) == 1 || 7 < I(kSlotCountUpHold)) {
                        if (counts[slot] < cap_of(slot))
                            counts[slot]++;
                        unit_design_recalc_stats(game_, e, -1, false, true);
                    }
                }
                B(kHoverLocked) = 1;
            }
        }
        if (!done && hover == 0x56) {
            // the name: its edit begun
            m.at<int32_t>(kTextEditX) = I(kNameX);
            m.at<int32_t>(kTextEditFont) = 2;
            m.at<int32_t>(kTextEditColour) = 2;
            m.at<uint32_t>(kTextEditBuffer) = kEditDesign;
            m.at<int32_t>(kTextEditCursor) = static_cast<int32_t>(std::strlen(reinterpret_cast<const char*>(m.ptr(kEditDesign, 0x84))));
            B(kTextEditActive) = 1;
            I(kTextEditField) = 0x33;
            m.at<int32_t>(kTextEditMaxLen) = 0x10;
            m.at<int32_t>(kTextEditY) = I(kNameY);
            B(kTextEditReplace) = 1;
        }
        done = true;
    }
    if (!done) {
        // the scroll bar (10)
        if (B(kHoverLocked) || pressed) {
            if (I(kListCount) < 0x10) {
                I(kListScroll) = 0;
            } else {
                const int range = I(kListCount) - 0xf;
                const int knob = 0xe01 / I(kListCount);
                const int track = 0xef - knob;
                I(kListScroll) = (((my - knob / 2) - 0x22) * range + track / 2) / track;
                if (I(kListScroll) < 0)
                    I(kListScroll) = 0;
                if (range <= I(kListScroll))
                    I(kListScroll) = range;
            }
            if (I(kListPos) <= I(kListScroll))
                I(kListPos) = I(kListScroll) + 1;
            if (I(kListScroll) + 0xf <= I(kListPos))
                I(kListPos) = I(kListScroll) + 0xf;
            B(kHoverLocked) = 1;
            I(kSelectedDesign) = list_.at(static_cast<std::size_t>(I(kListPos)));
        }
    }
    // LAB_004793e4
    if (I(kListPos) <= I(kListScroll))
        I(kListScroll) = I(kListPos) - 1;
    if (I(kListScroll) + 0xf <= I(kListPos))
        I(kListScroll) = I(kListPos) - 0xf;
    if (I(kListScroll) < 0)
        I(kListScroll) = 0;
    if (I(kSelectedDesign) != old_design) {
        I(kSelectedSlot) = 0;
        B(kDesignChanged) = 1;
    }
}

void Design::tick()
{
    // DesignUI_Tick (0x47d420)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (B(kPodHeld))
        F(kPodHoldTicks) = F(kPodHoldTicks) + 1.0f;
    if (m.at<int32_t>(kViewMode) != 5)
        return;
    prims_.set_update(kPanels);
    F(kClock) = static_cast<float>(F(kClock) + 0.0006);
    F(kPulsePhase) = static_cast<float>(F(kPulsePhase) + 0.02);
    F(kPulseScale) = static_cast<float>((std::sin(static_cast<double>(F(kPulsePhase))) + 1.0) / 8.0 + 0.75);
    const bool opening_option = B(kOpeningOption);
    if (B(kPlayOpening)) {
        float& of = F(kOpenFrame);
        if (!B(kClosing)) {
            if (B(kSceneDrawn) && !B(kOpened)) {
                of = static_cast<float>(of + 0.8);
                if (60.0f < of)
                    of = 60.0f;
            }
        } else {
            of = static_cast<float>(of - 1.2);
            if (of < 0.0f)
                of = 0.0f;
        }
    }
    for (int i = 0; i < 15; i++) {
        int32_t& r = m.at<int32_t>(kRowReveal + static_cast<uint32_t>(i) * 4);
        if (!opening_option) {
            r = 100;
        } else {
            if (r < 100)
                r++;
            if (100 < r)
                r = 100;
        }
    }
}

} // namespace ig2::ui
