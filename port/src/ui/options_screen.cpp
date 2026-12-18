// The options screen (OptionsUI_*): entering and leaving, the save slots, the mouse,
// the panels, the texts, the switches and the sliders.
#include "ui/options_screen.h"

#include "ui/assets.h"
#include "ui/device.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/laserbox.h"
#include "ui/options.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uibox.h"
#include "ui/uiprim.h"

#include "core/endgame.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/original_save.h"
#include "core/save.h"
#include "core/session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

// the screen's state (g_OptionsUI_*)
constexpr uint32_t kOpenAnim = 0xa10a08, kOpening = 0xa08cc1, kClosing = 0xa08cc8, kCloseFade = 0xa117e4;
constexpr uint32_t kLeaving = 0xa08d00, kWasPaused = 0xa10a10, kQuitPressed = 0xa08cc0, kDrawMenuScene = 0xa117dc;
constexpr uint32_t kReturnView = 0x990b04, kTab = 0x6e7960, kPauseOnLeave = 0xa11d04, kDemoSkipTint = 0x6e797c;
constexpr uint32_t kPanelSet = 0xa10a18, kBright = 0xa10b80, kFlash = 0xa10df8, kFlashKind = 0xa10e70;
constexpr uint32_t kPanelsTime = 0xa10ef0, kStage = 0xa117d8, kListStage = 0xa08ce8, kMainStage = 0xa10a0c;
constexpr uint32_t kSliders = 0xa10ff8; // 3 of 0x2a0: x, y, width, value, 6 labels of 0x64, title, drag, active, usable
constexpr uint32_t kDragStartValue = 0xa10fec, kDragStartX = 0xa08cf8, kLines = 0xa08d08;
constexpr uint32_t kSpriteTable = 0x6e5660, kSlotSelected = 0x6e5698, kSlots = 0xa117f0; // 0x34 a slot
constexpr uint32_t kGfxPreset = 0xa08cc4, kGammaAvailable = 0xa9ac11;
constexpr uint32_t kMusicVolume = 0x6eff1c, kSoundVolume = 0x6eff20, kGamma = 0x6ca1fc;
constexpr uint32_t kTutorialMouseX = 0xa117e8, kTutorialMouseY = 0xa10fe8, kTutorialMouseButton = 0xa10fe4;
// the game's
constexpr uint32_t kViewMode = 0x99c008, kSetUpViewMode = 0x96e328, kInitDone = 0x9903b4, kUIAnim = 0x96e40c;
constexpr uint32_t kHelpReturnView = 0x941d80, kMessagesReturnView = 0x9f3d04, kPaused = 0x990cf9;
constexpr uint32_t kQueuedView = 0xb82264, kReadyView = 0xb82268, kInvasion = 0x96e464, kInUpdateLoop = 0xa03b74;
constexpr uint32_t kMQC = 0x96f28c, kNetwork = 0x99c582, kCheat = 0x99c68c, kDemo = 0x99c68e;
constexpr uint32_t kTutorialActive = 0xbc806c, kTutorialWait = 0xbc8198;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78, kPressed = 0xa03b3b, kReleased = 0xa03b50, kAnyDown = 0xa03b40;
constexpr uint32_t kRawMouseX = 0x6e175c, kRawMouseY = 0x6e1760;
constexpr uint32_t kHover = 0x990394, kHoverID = 0x993e68, kHoverLocked = 0xa03b6c, kLayer = 0x6d1718;
constexpr uint32_t kCharWidth = 0x6d2c7c, kCharHeight = 0x6d2c90, kCharWidth2 = 0x6d2c84, kIntensity = 0x6ca1f0;
constexpr uint32_t kBlink = 0x99c55d;
constexpr uint32_t kEditActive = 0x96e31c, kEditField = 0x99658c, kEditMaxLen = 0x990064, kEditX = 0x992ce0;
constexpr uint32_t kEditY = 0x992ce4, kEditFont = 0x993e64, kEditColour = 0x990c18, kEditReplace = 0x9828ec;
constexpr uint32_t kEditBuffer = 0x996964, kEditCursor = 0x993a18;
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10, kScreenW = 0x830794, kScreenH = 0x830790;

uint32_t slider(int s) { return kSliders + static_cast<uint32_t>(s) * 0x2a0; }
uint32_t slot(int i) { return kSlots + static_cast<uint32_t>(i) * 0x34; }


} // namespace

bool OptionsScreen::tutorial() const
{
    // (g_TutorialEventActive || g_TutorialWaitClickFlag) && !g_DemoMode: the screen's
    // "t", one more element and the tutorial's own quit buttons
    const Memory& m = game_.mem;
    return (m.at<uint8_t>(kTutorialActive) || m.at<uint8_t>(kTutorialWait)) && !m.at<uint8_t>(kDemo);
}

// ---- the save slots ----

void OptionsScreen::read_slot_headers()
{
    // Save_ReadSlotHeader (0x52a606) for slots 1..24: whether the slot's file is there,
    // its name, date, player and race. The port's save<N>.ig2save in the save folder is read
    // before the original's Saves\save<N>.sav.
    Memory& m = game_.mem;
    for (int i = 1; i <= 24; i++) {
        const uint32_t r = slot(i);
        std::memset(m.ptr(r, 0x34), 0, 0x34);
        slot_file_[i].clear();
        std::string name;
        try {
            const auto own = game_.save_dir.empty() ? std::filesystem::path{}
                                                    : game_.save_dir / ("save" + std::to_string(i) + ".ig2save");
            const auto orig = game_dir / "Saves" / ("save" + std::to_string(i) + ".sav");
            if (!own.empty() && std::filesystem::exists(own)) {
                const SaveInfo s = read_save_info(own);
                name = s.title;
                m.at<int32_t>(r + 0x20) = s.year;
                m.at<int32_t>(r + 0x24) = s.month;
                m.at<int32_t>(r + 0x28) = s.day;
                slot_file_[i] = own;
            } else if (!game_dir.empty() && std::filesystem::exists(orig)) {
                const OriginalSaveInfo s = read_original_save_info(orig);
                name = s.name;
                m.at<int32_t>(r + 0x20) = s.year;
                m.at<int32_t>(r + 0x24) = s.month;
                m.at<int32_t>(r + 0x28) = s.day;
                m.at<int32_t>(r + 0x2c) = s.player;
                m.at<int32_t>(r + 0x30) = s.race;
                slot_file_[i] = orig;
            }
        } catch (const std::exception&) {
            slot_file_[i].clear(); // a damaged file: an empty slot
        }
        if (slot_file_[i].empty())
            continue;
        m.at<uint8_t>(r) = 1;
        std::strncpy(reinterpret_cast<char*>(m.ptr(r + 1, 0x1f)), name.c_str(), 0x1e);
    }
}

void OptionsScreen::save_slot(int i, const std::string& name)
{
    // ProcessGameSaveLoad(slot, name, 2): the port writes its own format into the
    // save folder (--save-dir, or the game's Saves folder)
    if (game_.save_dir.empty()) {
        game_.not_ported("ProcessGameSaveLoad: saving without a save folder");
        return;
    }
    try {
        std::filesystem::create_directories(game_.save_dir);
        save_game(game_, game_.save_dir / ("save" + std::to_string(i) + ".ig2save"), name);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ig2: saving slot %d: %s\n", i, e.what());
    }
}

void OptionsScreen::return_to_view()
{
    // back to the view the screen came from; the starmap's spy view (11) by way of
    // the starmap
    Memory& m = game_.mem;
    const int back = m.at<int32_t>(kReturnView);
    m.at<int32_t>(kUIAnim) = 1;
    m.at<int32_t>(kViewMode) = back;
    if (back == 0xb) {
        m.at<int32_t>(kViewMode) = 2;
        m.at<int32_t>(kQueuedView) = back;
        m.at<int32_t>(kReadyView) = 0;
    }
}

void OptionsScreen::save_named_game()
{
    // OptionsUI_SaveNamedGame (0x4efc90): Enter in the name: saved, then back to the
    // view it came from when that is below 11 (the starmap's spy view branch inside
    // can never be taken: a bug kept)
    Memory& m = game_.mem;
    m.at<uint8_t>(kEditActive) = 0;
    save_slot(m.at<int32_t>(kSlotSelected), text_edit_name());
    read_slot_headers();
    const int back = m.at<int32_t>(kReturnView);
    if (back < 0xb) {
        m.at<int32_t>(kViewMode) = back;
        m.at<int32_t>(kUIAnim) = 1;
    }
}

void OptionsScreen::cancel_save_name()
{
    // OptionsUI_CancelSaveName (0x4efd20): Escape in the name: the slots read again
    game_.mem.at<uint8_t>(kEditActive) = 0;
    read_slot_headers();
}

std::string OptionsScreen::text_edit_name()
{
    // g_TextEdit_Buffer: the selected slot's name
    Memory& m = game_.mem;
    const uint32_t a = m.at<uint32_t>(kEditBuffer);
    return std::string(reinterpret_cast<const char*>(m.ptr(a, 0x1f)), strnlen(reinterpret_cast<const char*>(m.ptr(a, 0x1f)), 0x1e));
}

// ---- entering and leaving ----

void OptionsScreen::enter()
{
    // OptionsUI_EnterScreen (0x4ed1b0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int came = I(kSetUpViewMode);
    if (came == 0xb)
        remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2
    B(kInUpdateLoop) = 1;          // g_Mouse_InUpdateLoop
    if (B(kTutorialWait) || B(kTutorialActive))
        game_.not_ported("TutorialVoice_Pause");
    B(kInitDone) = 1;
    prims_.set_reset(kPanelSet); // UIPanelSet_Reset(g_OptionsUI_PanelSet)
    if (came != 0xd)
        I(kReturnView) = came;
    if (came == 1)
        I(kReturnView) = I(kHelpReturnView);
    else if (came == 10)
        I(kReturnView) = I(kMessagesReturnView);
    B(kClosing) = 0;
    I(kCloseFade) = 0;
    B(kLeaving) = 0;
    // the sliders: music and sound (texts (0xd, 4, 1..6) for the labels, 7 and 8 the
    // titles), the gamma (9, then 2..6; the title 10)
    const auto set_slider = [&](int s, int value, int y, const int (&labels)[6], int title) {
        const uint32_t r = slider(s);
        I(r + 0xc) = value;
        I(r) = 0x1e;
        I(r + 4) = y;
        I(r + 8) = 0xdc;
        B(r + 0x29a) = 1; // drag
        B(r + 0x29b) = 0; // active
        for (int k = 0; k < 6; k++) {
            const uint32_t fmt = 0x6e7b20 + static_cast<uint32_t>(s * 6 + k) * 4; // g_Str_Dash_Sp_*
            const std::string t = mem_cstr(m, fmt, 4) + game_.text.get(0xd, 4, labels[k]); // StringFormat: the two joined
            char* dst = reinterpret_cast<char*>(m.ptr(r + 0x10 + static_cast<uint32_t>(k) * 0x64, 0x64));
            std::strncpy(dst, t.c_str(), 0x63);
            dst[0x63] = 0;
        }
        const std::string t = game_.text.get(0xd, 4, title);
        char* dst = reinterpret_cast<char*>(m.ptr(r + 0x268, 0x32));
        std::strncpy(dst, t.c_str(), 0x31);
        dst[0x31] = 0;
    };
    set_slider(0, I(kMusicVolume), 0x6e, {1, 2, 3, 4, 5, 6}, 7);
    set_slider(1, I(kSoundVolume), 0x96, {1, 2, 3, 4, 5, 6}, 8);
    set_slider(2, I(kGamma), 0x6e, {9, 2, 3, 4, 5, 6}, 10);
    B(kWasPaused) = B(kPaused);
    set_game_paused(game_, true, false);
    remove_overlay_objects();
    m.at<uint32_t>(0x99c694) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 0;                         // g_Screen_EnterValue_Unused
    read_slot_headers();
    build_scene();
    F(kOpenAnim) = 0.0f;
    B(kOpening) = 0;
    B(kInitDone) = 0;
    if (B(kTutorialActive)) {
        I(kTutorialMouseX) = I(kRawMouseX);
        I(kTutorialMouseButton) = B(kAnyDown);
        I(kTutorialMouseY) = I(kRawMouseY);
    }
    B(kDrawMenuScene) = 0;
    for (int s = 0; s < 3; s++) {
        B(slider(s) + 0x29b) = 0;
        B(slider(s) + 0x29c) = 1;
    }
    if (I(kTab) == 0) {
        B(slider(0) + 0x29b) = 1;
        B(slider(1) + 0x29b) = 1;
    } else if (I(kTab) == 1) {
        B(slider(2) + 0x29b) = 1;
        if (!B(kGammaAvailable))
            B(slider(2) + 0x29c) = 0;
    }
    B(kQuitPressed) = 0;
    if (I(kReturnView) != 3 && I(kReturnView) != 0xb)
        B(kInvasion) = 0;
    built_ = true;
}

void OptionsScreen::build_scene()
{
    // EnterScreen's scene: no models, the overlay objects (from the main menu,
    // g_Multiplayer_MessageQueueCount, the menu's scene is kept and drawn behind)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kMQC)) {
        assets_.clear_texture_cache();
        scene_.reset(); // InitializeModelCache
        for (Handle& h : overlay_)
            h = {};
        panels_object_ = texts_object_ = empty_object_ = {};
        overlay_[0] = scene_.create_empty(scene_.world_model()); // UI_AddTintQuadObject
        // g_UnusedVec (30, 25, -210)
        scene_.near_z = 0.1f; // g_Render_NearZ
        m.at<int32_t>(kVpLeft) = 0;
        m.at<int32_t>(kVpRight) = (m.at<int32_t>(kScreenW) * 0x27f - 0x27f) / 0x27f;
        m.at<int32_t>(kVpTop) = 0;
        m.at<int32_t>(kVpBottom) = (m.at<int32_t>(kScreenH) * 0x1df - 0x1df) / 0x1df;
        m.at<int32_t>(kVpWidth) = m.at<int32_t>(kVpRight) + 1;
        m.at<int32_t>(kVpHeight) = m.at<int32_t>(kVpBottom) + 1;
    }
    // (from the main menu, g_Multiplayer_MessageQueueCount: the menu's scene is kept)
    assets_.texture_folder = "textures\\design_screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    Model* world = scene_.world_model();
    overlay_[1] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[1]->callback = [this] { top_bar_.draw_status_icons(); };
    panels_object_ = scene_.create_empty(world);
    panels_object_->callback = [this] { draw_panels(); };
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    texts_object_ = scene_.create_empty(world);
    texts_object_->callback = [this] { draw_texts(); };
    overlay_[3] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[3]->callback = [this] { prims_.draw_layer(2); };
    empty_object_ = scene_.create_empty(world); // OptionsUI_EmptyCallback
    overlay_[4] = scene_.create_empty(world);   // UI_AttachStatusTextOverlay
    overlay_[4]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[5] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[5]->callback = [this] { prims_.draw_layer(3); };
}

void OptionsScreen::remove_overlay_objects()
{
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(panels_object_);
    Scene::unregister(texts_object_);
    Scene::unregister(empty_object_);
}

void OptionsScreen::leave()
{
    // OptionsUI_LeaveScreen (0x4ede20): the panels close (the screen drawn and the game
    // run until the fade is back at 0, seen three times); the options kept
    // (Options_SaveTableToRegistry)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kOpening) = 0;
    B(kClosing) = 1;
    I(kCloseFade) = ftol(m.at<float>(kOpenAnim));
    options_apply_switch_table(game_); // Options_SaveTableToRegistry
    if (B(kDemo))
        game_.not_ported("OptionsUI_LeaveScreen: DemoMode_ShowModel");
    const int view = I(kViewMode);
    I(kViewMode) = 0xd;
    int seen = 0;
    for (;;) {
        if (I(kCloseFade) == 0) {
            if (seen == 2)
                break;
            B(kLeaving) = 1;
            seen++;
        }
        B(0x99c574) = 1; // g_DrawFrame_Forced
        if (draw_frame)
            draw_frame(); // Game_DrawFrame
        if (update_game_logic)
            update_game_logic(); // UpdateGameLogic
        B(0x99c574) = 0;
        if (!draw_frame || !update_game_logic)
            break;
    }
    I(kViewMode) = view;
    if (view == 0xf) {
        // TutorialVoice_Delete (the sound: not ported), ClearTutorialData(1) (only with
        // a tutorial running), Net_ExitToMainScreen
        if (B(kTutorialActive) || B(kTutorialWait))
            game_.not_ported("OptionsUI_LeaveScreen: ClearTutorialData");
        net_exit_to_main_screen(game_);
    }
    else if (B(kTutorialActive) || B(kTutorialWait))
        game_.not_ported("TutorialVoice_Resume");
    B(kClosing) = 0;
    remove_overlay_objects();
    if (B(kTutorialActive) || B(kTutorialWait)) {
        if (!B(kDemo)) {
            B(0xa03b6d) = 0; // g_MouseRaw_LeftButtonDown
            B(0xa03b75) = 0; // g_MouseRaw_RightButtonDown
            B(kAnyDown) = 0;
            B(0xa03b6a) = 0; // g_Mouse_LeftButtonDown
            B(0xa03b5d) = 0; // g_Mouse_RightButtonDown
            B(kPressed) = 0; // g_Mouse_AnyButtonPressed
        }
        if (B(kTutorialActive)) {
            I(kRawMouseX) = I(kTutorialMouseX);
            I(kRawMouseY) = I(kTutorialMouseY);
            B(kAnyDown) = static_cast<uint8_t>(I(kTutorialMouseButton));
        }
    }
    if (I(kViewMode) == 0xf && tutorial())
        game_.not_ported("ClearTutorialData");
    set_game_paused(game_, B(kWasPaused) != 0, false);
    if (B(kPauseOnLeave))
        set_game_paused(game_, true, false);
    B(kPauseOnLeave) = 0;
    B(kInvasion) = 0;
    built_ = false;
}

// ---- the UI elements ----

void OptionsScreen::enter2()
{
    // OptionsUI_EnterStep2 (0x4ef310): load, save, quit, the slot list, (the tutorial's
    // second quit button), the three tabs, the four presets, the main panel and the
    // back area; tooltips texts (0xd, 1, n)
    Memory& m = game_.mem;
    const int t = tutorial() ? 1 : 0;
    m.at<int32_t>(0xa03b84) = t + 0x12; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0;        // g_UI_MaskResource
    const auto tip = [&](int n) { return game_.text.get(0xd, 1, n); };
    create_ui_element(game_, 1, 0, 0x16e, 0x3e, 0x4e, 0x25, tip(1).c_str(), 1, 1);
    create_ui_element(game_, 2, 0, 0x1c4, 0x3e, 0x4e, 0x25, tip(2).c_str(), 0, 1);
    create_ui_element(game_, 3, 0, 0x21d, 0x3e, 0x4e, 0x25, tip(3).c_str(), 0, 1);
    create_ui_element(game_, 4, 0, 0x166, 0x71, 0x10d, 0x150, tip(4).c_str(), 0, 1);
    create_ui_element(game_, 10 + t, 0, 0xd, 0x42, 0x5a, 0x14, tip(5).c_str(), 1, 1);
    create_ui_element(game_, 11 + t, 0, 0x6c, 0x42, 0x5a, 0x14, tip(6).c_str(), 1, 1);
    create_ui_element(game_, 12 + t, 0, 0xcb, 0x42, 0x5a, 0x14, tip(7).c_str(), 1, 1);
    create_ui_element(game_, 13 + t, 0, 0xd, 0x1a6, 0x43, 0x14, tip(8).c_str(), 1, 1);
    create_ui_element(game_, 14 + t, 0, 0x54, 0x1a6, 0x43, 0x14, tip(9).c_str(), 1, 1);
    create_ui_element(game_, 15 + t, 0, 0x9b, 0x1a6, 0x43, 0x14, tip(10).c_str(), 1, 1);
    create_ui_element(game_, 16 + t, 0, 0xe1, 0x1a6, 0x43, 0x14, tip(11).c_str(), 1, 1);
    create_ui_element(game_, 17 + t, 0, 9, 0x3e, 0x120, 0x180, "", 0, 1);
    create_ui_element(game_, 18 + t, 0, 0, 0, 0x159, 0x1df, tip(12).c_str(), 1, 1);
}

void OptionsScreen::enter3()
{
    // OptionsUI_EnterStep3 (0x4ef820): which buttons are on (load: a saved slot; save:
    // not under invasion, not the autosave slots 23 and 24, or confirming the quit)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const bool tut = tutorial();
    const int t = tut ? 1 : 0;
    const int sel = I(kSlotSelected);
    enable_ui_element(game_, 1, B(slot(sel)) && !tut && !B(kQuitPressed) && !B(kNetwork));
    enable_ui_element(game_, 2,
                      (!B(kMQC) && (!B(kInvasion) || B(kCheat)) && !B(kNetwork) && sel < 0x17 && !tut) || B(kQuitPressed));
    hide_ui_element(game_, 3);
    enable_ui_element(game_, 4, !B(kEditActive) && !tut);
    show_ui_element(game_, 8);
    show_ui_element(game_, 9 + t);
    if (!tut) {
        create_ui_element(game_, 3, 0, 0x21d, 0x3e, 0x4e, 0x25, game_.text.get(0xd, 1, B(kMQC) ? 0xd : 3).c_str(), 0, 1);
    } else {
        hide_ui_element(game_, 2);
        create_ui_element(game_, 3, 0, 0x21d - t * 100, 0x3e, 0x4e + t * 100, 0x25, "", 0, 1);
        create_ui_element(game_, 9, 0, 0x21d - t * 100, 0x66, 0x4e + t * 100, 0x25, "", 1, 1);
    }
    hide_ui_element_range(game_, 10 + t, 12 + t);
    hide_ui_element_range(game_, 17 + t, 18 + t);
    if (I(kTab) == 1)
        hide_ui_element_range(game_, t ? 0xe : 0xd, t + 0x10);
    else
        disable_ui_element_range(game_, 13 + t, 16 + t);
}

// ---- the mouse ----

void OptionsScreen::apply_preset(int preset)
{
    // a graphics preset: the switches it sets take its value (the custom preset, 3,
    // changes none); then Options_SaveTableToRegistry
    Memory& m = game_.mem;
    m.at<int32_t>(kGfxPreset) = preset;
    if (preset < 3)
        for (int n = 0; n < 16; n++) {
            const uint32_t r = option_switch(n);
            if (m.at<uint8_t>(r + 0x218))
                m.at<int32_t>(r + 0x204) = m.at<int32_t>(r + 0x21c + static_cast<uint32_t>(preset) * 4);
        }
    options_apply_switch_table(game_); // (the registry writes are not ported)
}

void OptionsScreen::frame()
{
    // OptionsUI_Frame (0x4ee250): quit (confirmed by save, then to view 15), the name
    // edit to save, load, the slot list, the sliders dragged, back, the tabs, the presets
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const bool tut = tutorial();
    const int hover = I(kHover);
    const bool pressed = B(kPressed) != 0;
    // the quit and save buttons (the original's gotos as lambdas)
    const auto check_released = [&]() { // LAB_004ee3ad
        if (B(kReleased)) {
            B(kQuitPressed) = 0;
            return true;
        }
        return !B(kQuitPressed); // LAB_004ee43b
    };
    const auto save_button = [&]() -> int { // LAB_004ee2c6: 0 return, 1 go on
        if (hover != 2)
            return check_released() ? 1 : 0;
        if (!B(kQuitPressed)) {
            if (pressed) {
                if (!B(kEditActive)) {
                    const int sel = I(kSlotSelected);
                    B(kEditActive) = 1;
                    I(kEditField) = 0x83;
                    I(kEditMaxLen) = 0x1e;
                    I(kEditX) = 0x17c;
                    I(kEditFont) = 2;
                    I(kEditColour) = 2;
                    B(kEditReplace) = 1;
                    I(kEditY) = sel * 0xc + 0x76;
                    m.at<uint32_t>(kEditBuffer) = static_cast<uint32_t>(sel) * 0x34 + 0xa117f1;
                    I(kEditCursor) = static_cast<int32_t>(text_edit_name().size());
                } else {
                    save_named_game();
                }
            }
            return check_released() ? 1 : 0;
        }
        if (B(kReleased)) {
            if (!B(kMQC)) {
                I(kViewMode) = 0xf;
                I(kUIAnim) = 1;
                return 0;
            }
            return check_released() ? 1 : 0;
        }
        return B(kQuitPressed) ? 0 : 1;
    };
    int go_on;
    if (hover == 3) {
        if (pressed) {
            // PlayClickSound(0): not ported
            if (!B(kMQC) && !tut)
                B(kQuitPressed) = 1;
            else {
                I(kViewMode) = 0xf;
                I(kUIAnim) = 1;
            }
            go_on = save_button();
        } else {
            go_on = check_released() ? 1 : 0;
        }
    } else {
        go_on = save_button();
    }
    if (!go_on)
        return;
    if (hover == 1) {
        const int sel = I(kSlotSelected);
        if (0 < I(slot(sel) + 0x30))
            game_.not_ported("PlaySpecificCDEntryVideo"); // the race's video before the load: taken as played
        if (load_save && !slot_file_[sel].empty()) {
            // ProcessGameSaveLoad(slot, "", 1), LoadMessageAnimations, SetGameSpeed(1),
            // the start view: the program started again on the file
            load_save(slot_file_[sel]);
        }
    }
    const bool released = B(kReleased) != 0;
    if (hover == 4) {
        if (!released) {
            const int i = (I(kMouseY) - 0x82) / 0xc + 1;
            if (m.at<uint8_t>(slot(i)) || i < 0x17) {
                I(kSlotSelected) = i < 1 ? 1 : std::min(i, 0x18);
                B(kHoverLocked) = 1;
            }
        }
    } else if (4 < hover && hover < 8) {
        const uint32_t r = slider(hover - 5);
        if (B(r + 0x29b) && B(r + 0x29c)) {
            if (pressed) {
                I(kDragStartValue) = I(r + 0xc);
                B(kHoverLocked) = 1;
                I(kDragStartX) = I(kMouseX);
            }
            if (!released) {
                if (B(kHoverLocked)) {
                    int v = ftol(static_cast<double>(static_cast<float>(I(kMouseX) - I(kDragStartX)) / static_cast<float>(I(r + 8))) * 100.0 +
                                 static_cast<double>(I(kDragStartValue)));
                    if (!B(r + 0x29a)) {
                        v = std::clamp(v, 0, 100);
                        v = v / 0x21 * 0x21;
                    }
                    I(r + 0xc) = std::clamp(v, 0, 100);
                }
            } else {
                B(kHoverLocked) = 0;
            }
        }
    }
    const int t = tut ? 1 : 0;
    if (hover == t + 0x12 && pressed && m.at<float>(kOpenAnim) == 100.0f)
        return_to_view();
    if (hover == 9)
        return_to_view();
    for (int k = 0; k < 3; k++)
        if (hover == t + 10 + k && pressed)
            I(kTab) = k;
    for (int k = 0; k < 4; k++)
        if (hover == t + 0xd + k && B(kPressed))
            apply_preset(k);
}

// ---- the tick ----

void OptionsScreen::tick()
{
    // OptionsUI_Tick (0x4edd90): the panels' glow, the opening (0.6 a tick) and the
    // closing (2 a tick)
    Memory& m = game_.mem;
    if (m.at<int32_t>(kViewMode) != 0xd)
        return;
    prims_.set_update(kPanelSet);
    float& a = m.at<float>(kOpenAnim);
    if (a < 100.0f && m.at<uint8_t>(kOpening)) {
        a = static_cast<float>(static_cast<double>(a) + 0.6);
        if (100.0f < a)
            a = 100.0f;
    }
    int32_t& f = m.at<int32_t>(kCloseFade);
    if (m.at<uint8_t>(kClosing) && f != 0) {
        f -= 2;
        if (f < 0)
            f = 0;
    }
}

// ---- the drawing ----

void OptionsScreen::draw()
{
    // OptionsUI_Draw (0x4ece90): the screen it came from (the capture) tinted with the
    // opening, then the scene (its objects draw the panels and the texts)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!built_)
        return;
    if (B(kMQC) || B(kDrawMenuScene)) {
        if (main_menu_scene)
            main_menu_scene(); // MainMenu_UpdateScene
        B(kDrawMenuScene) = 1;
        return;
    }
    int c = ftol(m.at<float>(kOpenAnim) / 100.0f * 128.0f);
    if (B(kClosing))
        c = ftol(static_cast<float>(m.at<int32_t>(kCloseFade)) / 100.0f * 128.0f);
    if (0x80 < c)
        c = 0x80;
    if (B(kDemoSkipTint) && B(kDemo)) {
        scene_.render(false);
        return;
    }
    const uint32_t tint = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                          static_cast<uint32_t>(0xff - c) | 0xff000000u;
    draw_.fullscreen(0x35, tint); // UIImage_DrawFullscreen(0x35)
    scene_.render(false);
    B(kDemoSkipTint) = 0;
}

void OptionsScreen::draw_panels()
{
    // OptionsUI_DrawPanels (0x4eb820): the buttons' panels open one after the other
    // (load, save, quit, the slot list, the main panel), each with its stage of the
    // opening (g_OptionsUI_OpenAnim, 0..100); the slider tracks, the tabs, the presets.
    // The laser boxes and the sparks of the opening (UI_DrawLaserBox, UISpark_Draw).
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!B(kAnyDown))
        B(kQuitPressed) = 0;
    for (int s = 0; s < 3; s++) {
        B(slider(s) + 0x29b) = 0;
        B(slider(s) + 0x29c) = 1;
    }
    if (I(kTab) == 0) {
        B(slider(0) + 0x29b) = 1;
        B(slider(1) + 0x29b) = 1;
    } else if (I(kTab) == 1) {
        B(slider(2) + 0x29b) = 1;
        if (!B(kGammaAvailable))
            B(slider(2) + 0x29c) = 0;
    }
    I(kLayer) = 1; // g_UIPrim_Layer
    const bool tut = tutorial();
    const int t = tut ? 1 : 0;
    const float open = F(kOpenAnim);
    float& A = F(kStage);
    const auto bright = [&](int n) { return F(kBright + static_cast<uint32_t>(n) * 4); };
    const auto panel = [&](int n, int bn, float x, float y, float w, float h) {
        const double k = 1.0 - static_cast<double>(A) / 100.0;
        const float b = bright(bn);
        prims_.set_panel(n, kPanelSet, x, y, w, h, false,
                         {20.0f, b * 54.0f, b * 100.0f, static_cast<float>(k * 195.0 + 60.0)},
                         {0.0f, b * 90.0f, b * 130.0f, static_cast<float>(k * 205.0 + 50.0)}, 0.005f, 0.005f);
    };
    const auto flash = [&](int bn, int x, int y, int w, int h) {
        if (F(kFlash + static_cast<uint32_t>(bn) * 4) == 0.0f || B(kClosing))
            return;
        const float k = 1.0f - static_cast<float>(static_cast<double>(open) / 100.0);
        const float b = bright(bn);
        prims_.draw_polygon(x, y, w, h, 0, ftol(b * 54.0f), ftol(b * 90.0f), ftol(k * 120.0f + 135.0f),
                            1.0f - F(kFlash + static_cast<uint32_t>(bn) * 4), I(kFlashKind + static_cast<uint32_t>(bn) * 4));
    };
    const auto closing = [&] {
        if (B(kClosing))
            A = static_cast<float>(I(kCloseFade));
    };
    // UI_DrawLaserBox of a panel at its stage A / 100 (in (0x3c, 0x50, 0xfa)) while the
    // screen opens: the buttons' from the top right corner, the slot list's from the
    // bottom right, the main panel's from the top left
    const auto laser = [&](int x, int y, int w, int h) {
        ui_laser_box(game_, draw_, assets_, x, y, w, h, 0x3c, 0x50, 0xfa,
                     static_cast<float>(static_cast<double>(A) / 100.0));
    };
    I(0x8f6e78) = 0x27f; // g_UILaserBox_OriginX
    I(0x8f6e74) = 0;
    const int sel = I(kSlotSelected);
    // load
    if (!B(kNetwork) && B(slot(sel)) && !tut && !B(kQuitPressed)) {
        A = open < 33.0f ? open * 3.0f : 100.0f;
        if (open < 33.0f && open != 100.0f && !B(kClosing))
            laser(0x16e, 0x3e, 0x4e, 0x21);
        closing();
        panel(0, 0, 366, 62, 78, 33);
        flash(0, 0x16e, 0x3e, 0x4e, 0x21);
    }
    // save
    if (!tut && (!B(kNetwork) || B(kQuitPressed)) &&
        (B(kQuitPressed) || (!B(kMQC) && (!B(kInvasion) || B(kCheat)) && sel <= 0x16))) {
        if (33.0f < open && open < 66.0f) {
            A = (open - 33.0f) * 3.0f;
            if (open != 100.0f && !B(kClosing))
                laser(0x1c4, 0x3e, 0x4e, 0x21);
        } else
            A = open < 33.0f ? 0.0f : 100.0f;
        closing();
        panel(1, 1, 452, 62, 78, 33);
        flash(1, 0x1c4, 0x3e, 0x4e, 0x21);
    }
    // quit (in the tutorial, wider, with the second button under it)
    if (66.0f < open) {
        A = (open - 66.0f) * 3.0f; // up to 102 at 100 (kept)
        if (open != 100.0f && !B(kClosing)) {
            laser(0x21d - t * 100, 0x3e, 0x4e + t * 100, 0x21);
            if (tut)
                laser(0x21d - t * 100, 0x66, 0x4e + t * 100, 0x21);
        }
    } else if (open < 66.0f)
        A = 0.0f;
    closing();
    int fb = 2;
    panel(2, 2, static_cast<float>(0x21d - t * 100), 62, static_cast<float>(0x4e + t * 100), 33);
    if (tut) {
        fb = 3;
        panel(2, 3, static_cast<float>(0x21d - t * 100), 102, static_cast<float>(0x4e + t * 100), 33); // index 2 again (a bug kept)
    }
    flash(fb, 0x21d - t * 100, 0x3e, 0x4e + t * 100, 0x21);
    int bn = fb + 1;
    // the slot list
    I(0x8f6e78) = 0x27f;
    I(0x8f6e74) = 0x1df;
    if (open < 50.0f) {
        A = open * 2.0f;
        if (!B(kClosing) && !tut)
            laser(0x169, 0x74, 0x109, 0x14a);
    } else
        A = 100.0f;
    closing();
    if (!tut) {
        panel(3, bn, 361, 116, 265, 330);
        if (A == 100.0f) {
            const float b = bright(bn);
            const float tt = static_cast<float>(std::fmod(static_cast<double>(F(kPanelsTime)) * 1.8, 1.0));
            prims_.draw_polygon(0x169, 0x74, 0x109, 0x14a, 0, ftol(b * 54.0f), ftol(b * 90.0f),
                                ftol(static_cast<double>(A) / 100.0 * 255.0), tt, 0);
        }
        flash(bn, 0x169, 0x74, 0x109, 0x14a);
        F(kListStage) = A;
    }
    // the main panel
    I(0x8f6e78) = 0;
    I(0x8f6e74) = 0;
    if (50.0f < open && open < 100.0f) {
        A = (open - 50.0f) * 2.0f;
        if (!B(kClosing))
            laser(9, 0x3e, 0x120, 0x180);
    } else if (open < 50.0f)
        A = 0.0f;
    else if (open == 100.0f)
        A = 100.0f;
    closing();
    bn++;
    panel(4, bn, 9, 62, 288, 384);
    F(kMainStage) = A;
    // the slider tracks
    for (int s = 0; s < 3; s++) {
        const uint32_t r = slider(s);
        if (!B(r + 0x29b))
            continue;
        const double k = 1.0 - static_cast<double>(A) / 100.0;
        const bool on = I(kHoverID) == s + 0x23;
        const int fa = on ? ftol(k * 245.0 + 10.0) : ftol(k * 235.0 + 20.0);
        const int oa = on ? fa : ftol(k * 225.0 + 30.0);
        prims_.panel(I(r), I(r + 4) - 3, I(r + 8), 10, 0x14, 0x36, on ? 0x96 : 0x64, fa, 0xe6, 0xe6, 0xe6, oa, false);
    }
    // the tabs, and on the graphics tab the presets
    bn++;
    panel(5, bn, 13, 66, 90, 20);
    panel(6, bn, 108, 66, 90, 20);
    panel(7, bn, 203, 66, 90, 20);
    if (I(kTab) == 1) {
        panel(8, bn, 13, 422, 67, 20);
        panel(9, bn, 84, 422, 67, 20);
        panel(10, bn, 155, 422, 67, 20);
        panel(11, bn, 225, 422, 67, 20);
    }
    ui_spark_draw(game_, draw_);
    I(kLayer) = 1;
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
}

void OptionsScreen::draw_switches()
{
    // OptionsUI_DrawSwitches (0x4eb310): the tab's switches, a row of 15 each from 92
    // (192 on the graphics tab); a click steps the value (and makes the preset custom)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int tab = I(kTab);
    int acc = 0;
    for (int n = 0; n < 16; n++) {
        const uint32_t r = option_switch(n);
        if (I(r + 0x20c) != tab)
            continue;
        const int y = acc + 0x5c + (tab == 1 ? 100 : 0);
        acc += 0xf;
        int c1, c2;
        if (!B(r + 0x200)) {
            c1 = c2 = 1;
        } else if (y <= I(kMouseY) && I(kMouseY) < y + 0xf && 0x1f <= I(kMouseX) && I(kMouseX) <= 0x117 && !B(kHoverLocked)) {
            if (B(kPressed)) {
                I(r + 0x204)++;
                if (I(r + 0x208) < I(r + 0x204))
                    I(r + 0x204) = 0;
                I(kGfxPreset) = 3;
                options_apply_switch_table(game_); // Options_SaveTableToRegistry
            }
            c1 = c2 = 2;
        } else {
            c1 = 0x22;
            c2 = 0x25;
        }
        const char* label = reinterpret_cast<const char*>(m.ptr(r, 0x100));
        text_.draw(label, 0x1e, y, static_cast<int>(strnlen(label, 0xff)), 2, 4, c1);
        if (I(r + 0x208) == 1) {
            const std::string v = game_.text.get(0xd, 3, I(r + 0x204) == 1 ? 1 : 2);
            text_.draw(v.c_str(), 0xe6, y, 10, 2, 4, c2);
        } else if (I(r + 0x208) == 2) {
            const std::string v = game_.text.get(0xd, 3, 3 + I(r + 0x204));
            text_.draw(v.c_str(), 0xe6, y, 10, 2, 4, 2);
        }
    }
}

void OptionsScreen::draw_texts()
{
    // OptionsUI_DrawTexts (0x4efd70): the sliders' texts, the switches, the buttons'
    // texts, the slot list, the tabs, the presets, the name edit, the sliders' bars
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(kOpening) = 1;
    I(kIntensity) = ftol(F(kMainStage)); // g_ColorIntensityMultiplier
    const bool tut = tutorial();
    const int t = tut ? 1 : 0;
    const int hover_id = I(kHoverID);
    // the sliders
    for (int s = 0; s < 3; s++) {
        const uint32_t r = slider(s);
        const char* title = reinterpret_cast<const char*>(m.ptr(r + 0x268, 0x32));
        if (B(r + 0x29b)) {
            create_ui_element(game_, 5 + s, 0, I(r) - 10, I(r + 4) - 5, I(r + 8) + 10, 0x1e, title, 0, 1);
            hide_ui_element(game_, 5 + s);
        } else {
            show_ui_element(game_, 5 + s);
        }
    }
    if (B(slider(0) + 0x29b))
        I(kMusicVolume) = I(slider(0) + 0xc);
    if (B(slider(1) + 0x29b))
        I(kSoundVolume) = I(slider(1) + 0xc); // SetGlobalSoundVolume: not ported
    if (B(slider(2) + 0x29b) && B(slider(2) + 0x29c))
        I(kGamma) = I(slider(2) + 0xc); // the gamma ramp: not ported
    for (int s = 0; s < 3; s++) {
        const uint32_t r = slider(s);
        if (!B(r + 0x29b))
            continue;
        const char* title = reinterpret_cast<const char*>(m.ptr(r + 0x268, 0x32));
        const int tl = static_cast<int>(strnlen(title, 0x31));
        const bool usable = B(r + 0x29c) != 0;
        text_.draw(title, I(r), I(r + 4) + 0xb, tl, 2, 4, usable ? 2 : 1);
        const int x = I(r) + tl * I(kCharWidth2) + 10;
        if (usable) {
            const char* label = reinterpret_cast<const char*>(m.ptr(r + 0x10 + static_cast<uint32_t>(I(r + 0xc) / 20) * 0x64, 0x64));
            text_.draw(label, x, I(r + 4) + 0xb, static_cast<int>(strnlen(label, 0x63)), 2, 4, 0x25);
        } else {
            const std::string na = game_.text.get(0xd, 4, 0xb);
            text_.draw(na.c_str(), x, I(r + 4) + 0xb, 0x14, 2, 4, 0x25);
        }
    }
    draw_switches();
    const int sel = I(kSlotSelected);
    // load
    if (!B(kNetwork) && B(slot(sel)) && !tut && !B(kQuitPressed)) {
        const std::string s = game_.text.get(0xd, 5, 1);
        text_.draw(s.c_str(), 0x195, 0x48, 9, 3, 7, hover_id == 0x1f ? 2 : 1);
    }
    // save
    if (!B(kMQC) && !tut) {
        if (B(kQuitPressed)) {
            const std::string s = game_.text.get(0xd, 5, 2);
            text_.draw(s.c_str(), 0x1eb, 0x48, 9, 3, 7, hover_id == 0x20 ? 2 : 1);
        } else if (sel <= 0x16 && (!B(kInvasion) || B(kCheat)) && !B(kNetwork)) {
            const std::string s = game_.text.get(0xd, 5, 3);
            text_.draw(s.c_str(), 0x1eb, 0x48, 9, 3, 7, hover_id == 0x20 ? 2 : 1);
        }
    }
    // quit
    if (!tut) {
        int n = 6, x = 0x244;
        if (B(kMQC))
            n = 4;
        else if (B(kQuitPressed)) {
            n = 5;
            x = 0x249;
        }
        const std::string s = game_.text.get(0xd, 5, n);
        text_.draw(s.c_str(), x, 0x48, 9, 3, 7, hover_id == 0x21 ? 2 : 1);
    } else {
        const std::string a = game_.text.get(0xd, 5, 7);
        text_.draw(a.c_str(), 0x234 - t * 100, 0x48, 0xf, 3, 4, hover_id == 0x21 ? 2 : 1);
        const std::string b = game_.text.get(0xd, 5, 8);
        text_.draw(b.c_str(), 0x234 - t * 100, 0x70, 0x14, 3, 4, hover_id == 0x27 ? 2 : 1);
    }
    // the slot list: name, year, month, day; the empty slots 1..22 a dash line
    if (!tut) {
        I(kIntensity) = ftol(F(kListStage));
        int y = 0x83;
        for (int i = 1; i <= 24; i++, y += 0xc) {
            int c = 1;
            if (i == sel) {
                draw_ui_box_type2(game_, scene_.dev(), 0x178, y - 4, 0xbb, 0xc, 0x22);
                c = 2;
            }
            if (B(kEditActive) && i == sel)
                continue;
            const uint32_t r = slot(i);
            if (B(r)) {
                text_.draw(reinterpret_cast<const char*>(m.ptr(r + 1, 0x1f)), 0x17c, y - 1, 0x1e, 2, 4, c);
                text_.draw(std::to_string(I(r + 0x20)).c_str(), 0x238, y, 4, 1, 6, c); // DrawInt
                text_.draw(std::to_string(I(r + 0x24)).c_str(), 0x253, y, 2, 1, 6, c);
                text_.draw(std::to_string(I(r + 0x28)).c_str(), 0x262, y, 2, 1, 6, c);
            } else if (i <= 22) {
                text_.draw(mem_cstr(m, 0x6e7bc0, 0x40).c_str(), 0x17c, y - 1, 0x1e, 2, 4, c);
            }
        }
    }
    I(kIntensity) = ftol(F(kMainStage));
    // the tabs
    const int hover = I(kHover);
    const int tab_x[3] = {0x3a, 0x99, 0xf8};
    for (int k = 0; k < 3; k++) {
        const std::string s = game_.text.get(0xd, 5, 9 + k);
        text_.draw(s.c_str(), tab_x[k], 0x46, 0xf, 3, 7, (hover == 10 + t + k || I(kTab) == k) ? 2 : 1);
    }
    if (I(kTab) == 1) {
        const int px[4] = {0x2e, 0x75, 0xbc, 0x102};
        for (int k = 0; k < 4; k++) {
            const std::string s = game_.text.get(0xd, 5, 0xc + k);
            text_.draw(s.c_str(), px[k], 0x1aa, 0xf, 3, 7, (hover == 0xd + t + k || I(kGfxPreset) == k) ? 2 : 1);
        }
    }
    // the name being edited
    if (B(kEditActive) && I(kEditField) == 0x83) {
        const int font = I(kEditFont);
        text_.draw(reinterpret_cast<const char*>(m.ptr(m.at<uint32_t>(kEditBuffer), 0x1f)), I(kEditX), I(kEditY), I(kEditMaxLen), font, 4,
                   I(kEditColour));
        if (B(kBlink)) {
            const int cw = I(kCharWidth + static_cast<uint32_t>(font) * 4);
            const int ch = I(kCharHeight + static_cast<uint32_t>(font) * 4);
            draw_.colored_box(I(kEditX) + cw * std::min(I(kEditCursor), I(kEditMaxLen) - 1), I(kEditY), cw, ch, 1, false);
        }
    }
    // the sliders' bars: a line every 2 pixels up to the value, brighter to the right,
    // the last two longer; the marker at the end (additive)
    std::vector<TLVertex> list;
    const float A = F(kMainStage);
    for (int s = 0; s < 3; s++) {
        const uint32_t r = slider(s);
        if (!B(r + 0x29b))
            continue;
        const int x = I(r), y = I(r + 4), w = I(r + 8), v = I(r + 0xc);
        const int n = (w / 100 * v) / 2 + 10;
        for (int i = 0; i < n; i++) {
            const float kk = static_cast<float>(static_cast<double>(static_cast<float>(i) / static_cast<float>(w) * A * 2.0f) / 100.0);
            int flag = 0;
            if (i == n - 2)
                flag = 1;
            if (i == n - 1)
                flag = 3;
            const uint32_t r2 = static_cast<uint32_t>(ftol(kk * 210.0f)), b2 = static_cast<uint32_t>(ftol(kk * 200.0f));
            const uint32_t t1 = static_cast<uint32_t>(ftol(kk * 10.0f));
            const uint32_t c2 = ((((r2 | 0xffffff00u) << 8) | r2) << 8) | b2;
            const uint32_t c1 = ((((t1 | 0xffffff00u) << 8) | t1) << 8) | b2;
            add_line(list, x + i * 2, y + flag - 2, c1, x + i * 2, y - flag + 6, c2);
        }
        const uint32_t g = static_cast<uint32_t>(ftol(static_cast<double>(A) * 140.0 / 100.0)) & 0xff;
        const uint32_t c = 0xff000000u | (g << 16) | (g << 8) | g;
        const int e = w / 100 * v + x + 0x12;
        add_line(list, e - 3, y + 4, c, e - 1, y + 4, c);
        add_line(list, e - 1, y + 2, c, e - 1, y + 4, c);
        add_line(list, e, y, c, e, y + 3, c);
        add_line(list, e - 1, y - 1, c, e - 1, y, c);
        add_line(list, e - 3, y - 2, c, e - 1, y - 2, c);
    }
    draw_vertex_array(list); // DrawVertexArray(g_OptionsUI_Lines, n, 0, 1)
    I(kIntensity) = 100;
}

void OptionsScreen::add_line(std::vector<TLVertex>& list, int x1, int y1, uint32_t c1, int x2, int y2, uint32_t c2)
{
    // Line2DList_Add (0x4a8e00): the ends scaled from 640 x 480, z 1, rhw 0.5
    const int W = scene_.dev().width() - 1, H = scene_.dev().height() - 1;
    TLVertex a{}, b{};
    a.x = static_cast<float>((W * x1) / 0x27f);
    a.y = static_cast<float>((H * y1) / 0x1df);
    a.z = 1.0f;
    a.rhw = 0.5f;
    a.diffuse = c1;
    b.x = static_cast<float>((W * x2) / 0x27f);
    b.y = static_cast<float>((H * y2) / 0x1df);
    b.z = 1.0f;
    b.rhw = 0.5f;
    b.diffuse = c2;
    list.push_back(a);
    list.push_back(b);
}

void OptionsScreen::draw_vertex_array(const std::vector<TLVertex>& list)
{
    // DrawVertexArray (0x4fe4c0)(list, lines, no z, additive): ONE / ONE, no texture
    if (list.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = false;
    rs.z_write = false;
    scene_.dev().draw_lines(rs, nullptr, list.data(), static_cast<int>(list.size()));
}

} // namespace ig2::ui
