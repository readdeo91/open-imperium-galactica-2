#include "ui/research.h"

#include "ui/assets.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/starmap.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/x87vec.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

constexpr uint32_t kItem = 0x982d38; // g_Item_Name (0x114 an item)
uint32_t item(int i) { return kItem + static_cast<uint32_t>(i) * 0x114; }

// the research globals (misc.c's names)
constexpr uint32_t kPage = 0x99bf3c;          // g_ResearchUI_Page
constexpr uint32_t kPageItem = 0x993a1c;      // g_ResearchUI_PageItem
constexpr uint32_t kPageLastItem = 0x6e8084;  // g_ResearchUI_PageLastItem[13]
constexpr uint32_t kPageLastItemInit = 0x6e8050;
constexpr uint32_t kPageStates = 0x6e80b8;    // g_ResearchUI_PageStates[13]
constexpr uint32_t kPageState = 0xa2d4e8;     // g_ResearchUI_PageState
constexpr uint32_t kSelectedTech = 0x992c68;  // g_Research_SelectedTechIndex
constexpr uint32_t kActiveResearch = 0x9930d0; // g_EmpireActiveResearchID[empire]
constexpr uint32_t kPlayerActive = 0xa2d5c4;  // g_PlayerActiveResearchID (a command sent)
constexpr uint32_t kResearching = 0xa12124;   // g_ResearchUI_PlayerResearching (fast research)
constexpr uint32_t kProjectStatuses = 0x99c0a8; // g_ResearchProjectStatuses[empire]
constexpr uint32_t kOpenFrame = 0xa12580;     // g_ResearchUI_OpenFrame
constexpr uint32_t kOpened = 0xa2d5c5;        // g_ResearchUI_Opened
constexpr uint32_t kClosing = 0xa2cb8c;       // g_ResearchUI_Closing
constexpr uint32_t kPlayOpening = 0x6e8040;   // g_ResearchUI_PlayOpening
constexpr uint32_t kSceneDrawn = 0xa2d4e4;    // g_ResearchUI_SceneDrawn
constexpr uint32_t kShownPage = 0x6e8a40;     // g_ResearchUI_ShownPage
constexpr uint32_t kAnimPhase = 0x6e8a44;     // g_ResearchUI_PageAnimPhase
constexpr uint32_t kAnimAngle = 0xa2d5bc;     // g_ResearchUI_PageAnimAngle
constexpr uint32_t kAnimMinAngle = 0xa2d638;  // g_ResearchUI_PageAnimMinAngle
constexpr uint32_t kAnimMaxAngle = 0x6e8a38;  // g_ResearchUI_PageAnimMaxAngle
constexpr uint32_t kPressedButton = 0x6e8a48; // g_ResearchUI_PressedButton
constexpr uint32_t kPressStart = 0xa2d655;    // g_ResearchUI_PressStart
constexpr uint32_t kPressDone = 0xa12125;     // g_ResearchUI_PressDone
constexpr uint32_t kPressBaseZ = 0xa120b4;    // g_ResearchUI_PressBaseZ
constexpr uint32_t kButtonBaseZ = 0xa2c9dc;   // g_ResearchUI_ButtonBaseZ[button]
constexpr uint32_t kSparkX = 0x6e811c, kSparkY = 0x6e8120;
constexpr uint32_t kSparkLife = 0xa11d28;     // g_ResearchUI_SparkLife[10]
constexpr uint32_t kSparkTurn = 0xa2d5c8;
constexpr uint32_t kSparkSpread = 0xa2d65c;
constexpr uint32_t kWheelFrame = 0xa2d64c, kWheelTarget = 0xa2d650, kWheelTurning = 0xa2d654;
constexpr uint32_t kWheelBackward = 0xa12127, kWheelFrontPage = 0x6e8044;
constexpr uint32_t kWheelButtonMask = 0x6e8b5c, kWheelPages = 0x6e8b70, kWheelButtons = 0x6e8b84;
constexpr uint32_t kWheelSparkX = 0x6e8b98, kWheelSparkY = 0x6e8bac;
constexpr uint32_t kDragging = 0xa12168;      // g_Research3DIsDragging
constexpr uint32_t kDragX = 0xa12578, kDragY = 0xa1257c;
constexpr uint32_t kBallDragging = 0xa11d50;
constexpr uint32_t kRotX = 0xa11fd0, kRotY = 0xa11fd4; // g_Research3DRotationX / Y
// per item (k = item - 1): floats
constexpr uint32_t kItemBaseX = 0xa1202c, kItemBaseY = 0xa12070, kItemBaseZ = 0xa11fe8;
constexpr uint32_t kItemPosX = 0x6e8a58, kItemPosY = 0x6e8a9c, kItemPosZ = 0x6e8ae0;
constexpr uint32_t kItemScaleX = 0xa2d4f0, kItemScaleY = 0xa2d578, kItemScaleZ = 0xa2d534;
constexpr uint32_t kAnimProgress = 0xa2cb98;
// per item number (0..16)
constexpr uint32_t kState = 0xa2cb28;    // g_Research3DObjectState
constexpr uint32_t kRotation = 0xa120b8; // g_Research3DObjectRotation_Minus1
constexpr uint32_t kFlyX = 0xa124f0, kFlyY = 0xa12534;
constexpr uint32_t kLabFade = 0xa2cb1c, kLabFadeTarget = 0xa2d4d8; // ship, tank, building
constexpr uint32_t kPanels = 0xa2cbe0; // g_ResearchUI_Panels

constexpr uint32_t kViewMode = 0x99c008, kAnimInProgress = 0x96e40c, kInitDone = 0x9903b4;
constexpr uint32_t kPlayer = 0x6d2c68;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78;
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kHover = 0x990394; // g_UI_HoverElement

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

} // namespace

bool Research::can_start(int tech)
{
    // the condition ToggleResearch, EnterStep3 and the draw share: the item is
    // researchable (3) and, without the scenario editor, the empire's labs are there
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kPlayer);
    const uint32_t r = item(tech);
    if (m.at<uint8_t>(r + 0x45 + static_cast<uint32_t>(e)) != 3)
        return false;
    if (m.at<int32_t>(0x9a3054) != 0) // g_Debug_ScenarioEdit
        return true;
    const uint32_t labs = 0x6da9a0 + static_cast<uint32_t>(e) * 16; // g_Empire_LabCounts
    return m.at<uint8_t>(r + 0x31) <= m.at<int32_t>(labs) && m.at<uint8_t>(r + 0x32) <= m.at<int32_t>(labs + 4) &&
           m.at<uint8_t>(r + 0x33) <= m.at<int32_t>(labs + 8);
}

void Research::set_children_hidden(Handle h, bool hidden)
{
    // the objects of the object's model, when it is a scene (SubObject_SetChildrenVisible
    // 0x4f1bf0, and the loops of SubObject_Hide over them)
    if (!h || !h->model || h->model->mesh)
        return;
    Model* model = h->model.get();
    for (std::size_t i = 0; i < model->objects.size(); i++)
        Scene::set_hidden(Handle{model, static_cast<int>(i)}, hidden);
}

void Research::read_button_base_z()
{
    // the root's object 13's six buttons: their z (GetObjectPosition_Fast x 1024) into
    // g_ResearchUI_ButtonBaseZ[100..105]; object 11 hidden, 13 shown
    Memory& m = game_.mem;
    const Handle group = Scene::sub_object(root_, 0xd);
    for (int i = 0; i < 6; i++) {
        const Handle b = Scene::sub_object(group, i);
        m.at<float>(kButtonBaseZ + static_cast<uint32_t>(100 + i) * 4) = b ? b->pos[2] * 1024.0f : 0.0f;
    }
    Scene::set_hidden(Scene::sub_object(root_, 0xb), true);
    Scene::set_hidden(group, false);
}

void Research::add_overlay_objects()
{
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[0]->callback = [this] { top_bar_.draw_status_icons(); };
    opening_object_ = scene_.create_empty(world);
    opening_object_->callback = [this] { draw_opening(); };
    overlay_[1] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[1]->callback = [this] { prims_.draw_layer(1); };
    page_object_ = scene_.create_empty(world);
    page_object_->callback = [this] { draw_page(); };
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[2]->callback = [this] { prims_.draw_layer(2); };
    empty_object_ = scene_.create_empty(world); // ResearchUI_EmptyCallback: nothing
    overlay_[3] = scene_.create_empty(world);   // UI_AttachStatusTextOverlay
    overlay_[3]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[4] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[4]->callback = [this] { prims_.draw_layer(3); };
}

void Research::remove_overlay_objects()
{
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(opening_object_);
    Scene::unregister(page_object_);
    Scene::unregister(empty_object_);
}

void Research::build_scene()
{
    // ResearchUI_BuildScene (0x4f3bb0)
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    assets_.clear_texture_cache();
    scene_.reset();
    assets_.texture_folder = "textures\\design\\screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    assets_.vector_folder = "vector\\colony\\";
    assets_.texture_folder = "textures\\colony\\";
    scene_.load_model("hatter1.xvb"); // g_ColonyBackgroundModel (not placed here)
    assets_.vector_folder = "vector\\research\\screen\\";
    assets_.texture_folder = "textures\\research\\screen\\";
    F(kPressBaseZ) = 0.0f;
    Model* world = scene_.world_model();
    scene_.create_empty(world); // UI_AddTintQuadObject (its rectangle is never set)
    root_ = scene_.create_scaled(scene_.load_model("resbck.xvb"), world, 0.95f);
    Scene::set_world(root_, false);
    child14_ = Scene::sub_object(root_, 0xe);
    Scene::force_on(child14_, 0x40);
    Scene::set_position(root_, 0, static_cast<float>(ftol(F(0xa2d5c0))), -650.0f); // g_ResearchUI_RootY
    Scene::set_rotation(root_, 0, 0, 0);
    Scene::set_hidden(Scene::sub_object(root_, 0xd), true);
    ball_ = scene_.create_scaled(scene_.load_model("focilabda.xvb"), world, 0.22f);
    Scene::set_world(ball_, false);
    Scene::force_on(ball_, 0x20);
    Scene::force_on(ball_, 0x40);
    Scene::force_on(ball_, 4);
    Scene::set_position(ball_, 0, -35.0f, -950.0f);
    Scene::set_rotation(ball_, 0, 0, 0);
    start_texture_ = assets_.load_texture("fejl_start.bmp");
    stop_texture_ = assets_.load_texture("fejl_stop.bmp");
    empty_texture_ = assets_.load_texture("fejl_emp.bmp");
    double_active_texture_ = assets_.load_texture("fejl_double_a.bmp");
    double_texture_ = assets_.load_texture("fejl_double.bmp");
    // g_UnusedVec (30, 25, -210); the viewport is the whole screen
    scene_.near_z = 0.1f; // g_Render_NearZ
    F(kOpenFrame) = m.at<uint8_t>(kPlayOpening) ? 0.0f : 60.0f;
    const Handle top = scene_.world_object();
    scene_.add_light(top, 0, 0x202020, nullptr);
    {
        const float v[3] = {0, 0, -10.0f};
        scene_.add_light(top, 1, 0x808080, v);
    }
    scene_.lod_threshold = 10000.0f; // g_Render_LodThreshold
    {
        const float v[3] = {200.0f, 0, -300.0f};
        orange_light_ = scene_.add_light(top, 1, 0xffba00, v);
        blue_light_ = scene_.add_light(top, 1, 0x9cff, v);
    }
    for (int i : {8, 9, 4, 3})
        Scene::set_hidden(Scene::sub_object(root_, i), true);
    add_overlay_objects();
    if (m.at<uint8_t>(kOpened)) {
        read_button_base_z();
        m.at<uint8_t>(kInitDone) = m.at<uint8_t>(kOpened) == 0;
    }
    assets_.texture_folder = "textures\\starmap\\";
    if (starmap_)
        starmap_->load_arrow_textures(); // Starmap_LoadArrowTextures
    assets_.vector_folder = "vector\\";
    F(kRotY) = 0.0f;
    assets_.texture_folder = "textures\\";
}

void Research::build_page_scene(int page)
{
    // ResearchUI_BuildPageScene (0x4f20d0)
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    F(kSparkTurn) = 0.0f;
    for (int i = 0; i < 10; i++)
        F(kSparkLife + static_cast<uint32_t>(i) * 4) = (static_cast<float>(i) / 10.0f) * 50.0f + 100.0f;
    m.at<uint8_t>(kSparkSpread) = 1;
    remove_overlay_objects();
    const int player = m.at<int32_t>(kPlayer);
    for (int k = 1; k <= 16; k++) {
        Item& it = items_[k - 1];
        const uint32_t ki = static_cast<uint32_t>(k - 1) * 4;
        it.tech = page * 0x10 - 0x11 + k;
        const uint32_t generic = 0x6a9688 + static_cast<uint32_t>(k - 1) * 0x38; // g_Str_Gepagyuv0_XVB's table
        const auto page_file = [&] {
            const uint32_t p = m.at<uint32_t>(0x6e83f8 + static_cast<uint32_t>(page) * 0x40 + ki); // g_ResearchUI_PageModelFiles
            return p ? mem_cstr(m, p, 64) : std::string();
        };
        std::string name;
        bool talalmanyok = false;
        if (page == 1) {
            if (generic < 0x6a9731) {
                name = page_file();
                talalmanyok = true;
            } else {
                const uint32_t p = m.at<uint32_t>(0x6e8434 + static_cast<uint32_t>(k) * 4); // g_Research_TechModelFile
                name = mem_cstr(m, p, 64);
                assets_.texture_folder = "textures\\spacewar\\";
                assets_.vector_folder = "vector\\spacewar\\";
                // the ship models' fifth letter is the race's digit
                if (generic < 0x6a98f0 && name.size() > 4)
                    name[4] = static_cast<char>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) + '0');
            }
        } else if (page >= 6 && page <= 9) {
            const uint8_t bt = m.at<uint8_t>(item(it.tech + 1) + 0x27); // the building type
            if (bt != 0) {
                // g_BuildingModel_File2 (+0x28) for page 8, else g_BuildingModel_File
                name = mem_cstr(m, (page == 8 ? 0x6ad0f4u : 0x6ad0ccu) + static_cast<uint32_t>(bt) * 0x6c, 64);
                assets_.texture_folder = "textures\\colony\\";
                assets_.vector_folder = "vector\\colony\\";
            }
        } else if (page == 0xb) {
            const uint32_t p = m.at<uint32_t>(0x6e86b4 + static_cast<uint32_t>(k) * 4); // g_Research_TechModelFile_Index160
            const std::string mine = p ? mem_cstr(m, p, 64) : std::string();
            if (mine.empty()) {
                name = mem_cstr(m, generic, 0x38);
                assets_.texture_folder = "textures\\colony\\";
                assets_.vector_folder = "vector\\colony\\";
            } else {
                name = mine;
                assets_.texture_folder = "textures\\talalmanyok\\";
                assets_.vector_folder = "vector\\talalmanyok\\";
            }
        } else {
            name = page_file();
            talalmanyok = true;
        }
        if (talalmanyok) {
            assets_.texture_folder = "textures\\talalmanyok\\";
            assets_.vector_folder = "vector\\talalmanyok\\";
        }
        if (name.empty()) {
            it.created = false;
            it.shown = false;
            continue;
        }
        const float scale = m.at<float>(0x6e8138 + static_cast<uint32_t>(it.tech) * 4); // g_Research_TechModelScale
        it.h = scene_.create_scaled(scene_.load_model(name), scene_.world_model(), scale * 0.04f);
        it.status = 0;
        it.light_on = false;
        it.light = -1;
        F(kItemScaleX + ki) = it.h->scale[0];
        F(kItemScaleY + ki) = it.h->scale[4];
        F(kItemScaleZ + ki) = it.h->scale[8];
        Scene::set_world(it.h, false);
        const float bx = F(kItemPosX + ki) * 2.2f;
        F(kAnimProgress + ki) = 0.0f;
        m.at<int32_t>(kState + static_cast<uint32_t>(k) * 4) = 0;
        const float by = F(kItemPosY + ki) * 2.2f;
        F(kItemBaseX + ki) = bx;
        const float bz = F(kItemPosZ + ki) * 2.2f;
        F(kItemBaseY + ki) = by;
        F(kItemBaseZ + ki) = bz;
        Scene::set_position(it.h, bx, by - 35.0f, bz - 950.0f);
        // the buildings stand upright (90 degrees), the rest at 60; a random turn
        const int r = game_.crt.rand();
        Scene::set_rotation(it.h, page < 6 || page > 9 ? 1.0471667f : 1.57075f, static_cast<float>((r % 0x13a) / 200), 0);
        F(kRotation + static_cast<uint32_t>(k) * 4) = 0.0f;
        Scene::set_hidden(it.h, true);
        it.created = true;
        it.shown = true;
    }
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    // (a page's sound, screens\research_screen17.wav or scrn17h.wav: no sound yet)
    add_overlay_objects();
}

void Research::enter()
{
    // ResearchUI_EnterScreen (0x4f70e0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(kSceneDrawn) = 0;
    B(kDragging) = 0;
    B(kBallDragging) = 0;
    const int came_from = I(0x96e328); // g_SetUpViewMode
    I(0xa2d624) = came_from;           // g_ResearchUI_CameFromView
    // PlayWavFile(screens\research_screen01.wav): no sound yet
    B(kSparkSpread) = 0;
    for (int i = 0; i < 10; i++)
        F(kSparkLife + static_cast<uint32_t>(i) * 4) = (static_cast<float>(i) / 10.0f) * 50.0f + 100.0f;
    prims_.set_reset(kPanels);
    const int player = I(kPlayer);
    B(kResearching) = B(kProjectStatuses + static_cast<uint32_t>(player));
    if (came_from == 10 || came_from == 1 || came_from == 0xd)
        B(kPlayOpening) = 0;
    else
        B(kPlayOpening) = B(0x6d2c64); // g_Option_KellKinyitasDefault
    const bool resumed = (I(0x9f3d04) == 5 && came_from == 10) || (came_from == 1 && I(0x941d80) == 5) ||
                         (came_from == 0xd && I(0x990b04) == 5);
    if (!resumed) {
        F(0xa2d648) = 0.0f; // g_ResearchUI_IdleAnimFrame
        F(0xa2d1ac) = 2.0f; // g_ResearchUI_PulseClock
    }
    for (int i = 0; i < 3; i++) {
        F(kLabFade + static_cast<uint32_t>(i) * 4) = 1.0f;
        F(kLabFadeTarget + static_cast<uint32_t>(i) * 4) = 1.0f;
    }
    B(kWheelTurning) = 0;
    for (uint32_t i = 0; i < 5; i++) {
        I(kWheelButtons + i * 4) = I(0x6e8b48 + i * 4);
        I(kWheelPages + i * 4) = I(0x6e8b34 + i * 4);
        I(kWheelButtonMask + i * 4) = I(0x6e8b20 + i * 4);
    }
    B(kPressDone) = 1;
    F(kWheelTarget) = 0.0f;
    F(kWheelFrame) = 0.0f;
    turn_wheel_to_page(I(kWheelFrontPage));
    I(kPressedButton) = -1;
    // g_ResearchUI_ListRowFade: 0, -1, ... -7, twice
    for (uint32_t r = 0; r < 2; r++)
        for (int i = 0; i < 8; i++)
            F(0xa12128 + (r * 8 + static_cast<uint32_t>(i)) * 4) = static_cast<float>(-i);
    B(kClosing) = 0;
    F(kAnimAngle) = F(kAnimMaxAngle);
    B(kOpened) = B(kPlayOpening) == 0;
    I(0x99c694) = 0xa2d5d8; // g_CurrentScreen_SpriteTable = g_ResearchUI_SpriteTable
    F(0xa2d5c0) = B(kOpened) ? 3.0f : 29.0f; // g_ResearchUI_RootY
    B(kInitDone) = !B(kOpened);
    build_scene();
    build_page_scene(I(kPage));
    if (!B(kOpened)) {
        Scene::set_hidden(ball_, true);
    } else {
        read_button_base_z();
        Scene::set_hidden(ball_, false);
    }
    B(kPlayerActive) = 0;
    I(kShownPage) = I(kPage);
    I(kAnimPhase) = -1;
    I(kPageState) = I(kPageStates + static_cast<uint32_t>(I(kPage)) * 4);
    I(kPageItem) = I(kPageLastItem + static_cast<uint32_t>(I(kPage)) * 4);
    I(0x6e804c) = -1; // g_ResearchUI_TextTech
    I(0x6e8048) = -1;
    built_ = true;
    if (B(kResearching) && I(kViewMode) == 4 && !B(kAnimInProgress))
        set_start_stop_button(true);
    // each page's last item moves on to one that can be seen (status 2 or more); none: -1
    for (int page = 1; page <= 12; page++) {
        int32_t& last = I(kPageLastItem + static_cast<uint32_t>(page) * 4);
        const auto status = [&](int i) {
            return m.at<uint8_t>(item(page * 0x10 - 0x10 + i) + 0x45 + static_cast<uint32_t>(player));
        };
        uint8_t s = status(last);
        while (s < 2 && last < 0x11) {
            last++;
            s = status(last);
        }
        if (last == 0x11)
            last = -1;
    }
    // (the opening's sound; the demo mode's model: not ported)
    if (B(0x99c68e))
        game_.not_ported("research screen: the demo mode (DemoMode_ShowModel)");
}

void Research::enter2()
{
    // ResearchUI_EnterStep2 (0x4f9230)
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0x19; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0x58; // g_UI_MaskResource
    set_click_mask(game_, assets_, 0x58);
    const auto t = [&](int c) { return game_.text.get(4, 1, c).c_str(); };
    create_ui_element(game_, 1, 0x11, 10, 0x114, 0x50, 0x15, t(6), 1, 1);   // start / stop
    create_ui_element(game_, 3, 0, 9, 0x13b, 0x50, 0x16, t(7), 1, 1);
    create_ui_element(game_, 4, 0x12, 10, 0x15d, 0x49, 0x18, t(8), 1, 1);   // fast research
    create_ui_element(game_, 6, 6, 10, 0x179, 0x37, 0x17, t(9), 1, 1);
    create_ui_element(game_, 7, 7, 10, 0x179, 0x37, 0x17, t(10), 1, 1);
    create_ui_element(game_, 8, 8, 10, 0x179, 0x37, 0x17, t(0xb), 1, 1);
    create_ui_element(game_, 10, 10, 10, 0x179, 0x37, 0x17, t(0xc), 1, 1);
    create_ui_element(game_, 0xd, 0xd, 10, 0x179, 0x37, 0x17, t(0xd), 1, 1);
    create_ui_element(game_, 0xe, 0xe, 10, 0x179, 0x37, 0x17, t(0xe), 1, 1);
    create_ui_element(game_, 0xf, 0xf, 10, 0x179, 0x37, 0x17, t(0xf), 1, 1);
    create_ui_element(game_, 0x12, 0, 0xaf, 0x1d, 0x12a, 0x32, t(0x10), 1, 1); // the texts
    create_ui_element(game_, 0x13, 0, 10, 0xbd, 0x37, 0x32, t(0x11), 1, 1);
    create_ui_element(game_, 0x14, 0, 10, 0xf5, 0x37, 0x32, t(0x12), 1, 1);
    create_ui_element(game_, 0x15, 0, 10, 0x129, 0x37, 0x32, t(0x13), 1, 1);
    create_ui_element(game_, 0x16, 0, 0x23f, 0xbd, 0x37, 0x32, t(0x14), 1, 1);
    create_ui_element(game_, 0x17, 0, 0x23f, 0xf5, 0x37, 0x32, t(0x15), 1, 1);
    create_ui_element(game_, 0x18, 0, 0x23f, 0x129, 0x37, 0x32, t(0x16), 1, 1);
    create_ui_element(game_, 0x19, 0, 4, 0x10, 0x68, 0x2e, t(0x17), 1, 1); // the active research
}

void Research::enter3()
{
    // ResearchUI_EnterStep3 (0x4f9740)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int player = m.at<int32_t>(kPlayer);
    const int active = m.at<int32_t>(kActiveResearch + static_cast<uint32_t>(player) * 4);
    if (active < 1)
        show_ui_element(game_, 3);
    else
        hide_ui_element(game_, 3);
    if (B(kOpened))
        m.at<int32_t>(0xa2d5d4)++; // g_ResearchUI_Step3Count_Unused
    show_ui_element(game_, 0x11);
    show_ui_element(game_, 0x19);
    disable_ui_element_range(game_, 1, 2);
    const auto t = [&](int c) { return game_.text.get(4, 1, c).c_str(); };
    if (active < 1) {
        if (can_start(m.at<int32_t>(kSelectedTech))) {
            create_ui_element(game_, 1, 0x11, 10, 0x114, 0x50, 0x15, t(0x18), 1, 1);
            hide_ui_element(game_, 1);
        }
    } else {
        create_ui_element(game_, 1, 0x11, 10, 0x114, 0x50, 0x15, t(0x18), 1, 1);
        hide_ui_element(game_, 1);
        hide_ui_element(game_, 0x19);
    }
    if (!B(kOpened) || B(kClosing))
        show_ui_element(game_, 0x12);
    else
        hide_ui_element(game_, 0x12);
    for (int i = 0; i < 3; i++) { // ship, tank, building labs: elements 0x13 / 0x16 ...
        if (F(kLabFade + static_cast<uint32_t>(i) * 4) == 0.0f) {
            hide_ui_element(game_, 0x13 + i);
            hide_ui_element(game_, 0x16 + i);
        } else {
            show_ui_element(game_, 0x13 + i);
            show_ui_element(game_, 0x16 + i);
        }
    }
}

void Research::set_press_base_z(int button)
{
    // ResearchUI_SetPressBaseZ (0x4f4260)
    Memory& m = game_.mem;
    if (button > 99 && button < 200)
        m.at<float>(kPressBaseZ) = m.at<float>(kButtonBaseZ + static_cast<uint32_t>(button) * 4);
}

void Research::press_button_model(int button, int depth)
{
    // ResearchUI_PressButtonModel (0x4f4280): buttons < 100 are the root's object 10's,
    // 100.. object 13's, 200.. object 15's (an animation frame), 300.. object 12's
    Memory& m = game_.mem;
    const float d = static_cast<float>(depth * -0x1e);
    float z = 0; // (a button without a case keeps the stack's old value: 0 here)
    if (button < 100) {
        const Handle b = Scene::sub_object(Scene::sub_object(root_, 10), button);
        if (b) {
            if (button == 3)
                z = d - 5300.0f;
            else if (button == 1)
                z = d - 6000.0f;
            Scene::set_position(b, b->pos[0] * 1024.0f, b->pos[1] * 1024.0f, z);
        }
        return;
    }
    if (button < 200) {
        const Handle b = Scene::sub_object(Scene::sub_object(root_, 0xd), button - 100);
        if (b)
            Scene::set_position(b, b->pos[0] * 1024.0f, b->pos[1] * 1024.0f, m.at<float>(kPressBaseZ) + d);
        return;
    }
    if (button < 300) {
        Scene::set_anim_frame(Scene::sub_object(Scene::sub_object(root_, 0xf), button - 200), static_cast<float>(depth + 0x3c));
        return;
    }
    if (button < 400) {
        const int i = button - 300;
        const Handle b = Scene::sub_object(Scene::sub_object(root_, 0xc), i);
        if (!b)
            return;
        if (i == 3)
            z = d - 2950.0f;
        if (i == 1)
            z = d - 3250.0f;
        if (i == 2)
            z = d - 3060.0f;
        if (i == 4)
            z = d - 3260.0f;
        Scene::set_position(b, b->pos[0] * 1024.0f, b->pos[1] * 1024.0f, z);
    }
}

void Research::set_start_stop_button(bool on)
{
    // ResearchUI_SetStartStopButtonOn / Off (0x4f45a0 / 0x4f4530): the fast-research
    // button down or up, its face's texture
    Memory& m = game_.mem;
    if (m.at<int32_t>(kViewMode) != 4 || m.at<uint8_t>(kAnimInProgress))
        return;
    press_button_model(0xc9, on ? 10 : 0);
    const Handle face = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 0xf), 1), 0);
    Scene::set_texture(face, on ? double_active_texture_ : double_texture_);
}

void Research::rotate_option_tables(int n)
{
    // ResearchUI_RotateOptionTables (0x4f6c80): the wheel's five tables turn n places
    // (each entry to the next, the last to the first)
    Memory& m = game_.mem;
    for (; n > 0; n--)
        for (uint32_t t : {kWheelButtonMask, kWheelPages, kWheelButtons, kWheelSparkX, kWheelSparkY}) {
            const int32_t last = m.at<int32_t>(t + 16);
            for (uint32_t i = 4; i > 0; i--)
                m.at<int32_t>(t + i * 4) = m.at<int32_t>(t + (i - 1) * 4);
            m.at<int32_t>(t) = last;
        }
}

void Research::turn_wheel_to_page(int page)
{
    // ResearchUI_TurnWheelToPage (0x4f6de0)
    Memory& m = game_.mem;
    // (the parameter is a float but every caller passes an int, and the table holds
    // ints: the compare is of the two ints' bits as floats, so an int compare here)
    int pos = 0;
    for (int i = 4; i >= 0; i--)
        if (m.at<int32_t>(kWheelPages + static_cast<uint32_t>(i) * 4) == page)
            pos = i;
    m.at<uint8_t>(kWheelBackward) = (pos == 1 || pos == 2) ? 1 : 0;
    m.at<int32_t>(kPressedButton) = m.at<int32_t>(kWheelButtons + static_cast<uint32_t>(pos) * 4);
    m.at<int32_t>(kSparkX) = m.at<int32_t>(kWheelSparkX + static_cast<uint32_t>(pos) * 4);
    m.at<int32_t>(kSparkY) = m.at<int32_t>(kWheelSparkY + static_cast<uint32_t>(pos) * 4);
    if (pos != 0)
        rotate_option_tables(5 - pos);
    if (m.at<int32_t>(kViewMode) == 4) {
        const auto t = [&](int c) { return game_.text.get(4, 1, c).c_str(); };
        const auto mask = [&](int i) { return m.at<int32_t>(kWheelButtonMask + static_cast<uint32_t>(i) * 4); };
        create_ui_element(game_, 9, mask(0), 10, 0x179, 0x37, 0x17, t(1), 1, 1);
        create_ui_element(game_, 0x10, mask(1), 10, 0x179, 0x37, 0x17, t(2), 1, 1);
        create_ui_element(game_, 0xb, mask(2), 10, 0x179, 0x37, 0x17, t(3), 1, 1);
        create_ui_element(game_, 5, mask(3), 10, 0x179, 0x37, 0x17, t(4), 1, 1);
        create_ui_element(game_, 0xc, mask(4), 10, 0x179, 0x37, 0x17, t(5), 1, 1);
    }
    if (pos != 0) {
        float& target = m.at<float>(kWheelTarget);
        target = static_cast<float>((5 - pos) * 10) + target;
        if (50.0f <= target)
            target -= 50.0f;
    }
    // (PlayClickSound when opened: no sound yet)
}

void Research::update_item_lights()
{
    // ResearchUI_UpdateItemLights (0x4f31b0): an item that can be seen is shown, lit by
    // its status (2 dim yellow, 3 yellow, 4 cyan); a done one (5) unlit, flagged 0x40
    // and 0x800, and marked just done when it is the selected one
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(kPlayer);
    const int page = m.at<int32_t>(kPage);
    for (int k = 1; k <= 16; k++) {
        Item& it = items_[k - 1];
        const int tech = page * 0x10 - 0x10 + k;
        const uint8_t s = m.at<uint8_t>(item(tech) + 0x45 + static_cast<uint32_t>(player));
        if (s < 2) {
            if (it.created) {
                Scene::set_hidden(it.h, true);
                it.shown = false;
            }
            continue;
        }
        if (!it.created)
            continue;
        Scene::set_hidden(it.h, false);
        it.shown = true;
        if (static_cast<int>(s) == it.status) // (the +0x28 kept 0: always on)
            continue;
        const auto light = [&](uint32_t colour) {
            if (!it.light_on) {
                it.light = scene_.add_light(it.h, 0, colour, nullptr);
                it.light_on = true;
            } else if (it.light >= 0) {
                it.h->lights.at(static_cast<std::size_t>(it.light)).colour = colour; // Light_SetColour
            }
            Scene::force_on(it.h, 0x40);
            Scene::force_on(it.h, 0x800);
            Scene::force_off(it.h, 8);
        };
        if (s == 2)
            light(0x202000);
        if (s == 3)
            light(0x404000);
        if (s == 4)
            light(0x4040);
        if (s == 5) {
            const uint32_t seen = 0xa12588 + static_cast<uint32_t>(it.tech) * 8; // g_ResearchUI_ItemStatusSeen
            if (m.at<int32_t>(kSelectedTech) - 1 == it.tech && m.at<int32_t>(seen) != 5) {
                m.at<int32_t>(seen) = 5;
                m.at<uint8_t>(seen + 4) = 1; // g_ResearchUI_ItemJustDone
            }
            Scene::force_on(it.h, 8);
            if (it.light_on) {
                it.light_on = false;
                if (it.light >= 0)
                    it.h->lights.at(static_cast<std::size_t>(it.light)).type = -1; // Light_Remove
            }
            Scene::force_off(it.h, 0x40);
            Scene::force_off(it.h, 0x800);
        }
    }
}

void Research::select_item(int k)
{
    // ResearchUI_SelectItem (0x4f2b50)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    int32_t& state = I(kState + static_cast<uint32_t>(k) * 4);
    if (m.at<uint8_t>(kPressed) && state == 0) {
        m.at<uint8_t>(kDragging) = 1;
        I(kDragX) = I(kMouseX);
        I(kDragY) = I(kMouseY);
    }
    const int page = I(kPage);
    I(kPageItem) = k;
    I(kPageLastItem + static_cast<uint32_t>(page) * 4) = k;
    I(kSelectedTech) = page * 0x10 - 0x10 + k;
    if (I(kSelectedTech) == 0xa2)
        tutorial_signal_event(game_, 8);
    if (state == 0) {
        m.at<float>(kFlyX + static_cast<uint32_t>(k) * 4) = 0.0f;
        m.at<float>(kFlyY + static_cast<uint32_t>(k) * 4) = -50.0f;
    }
    if (state != 1) {
        for (int i = 1; i <= 16; i++) {
            int32_t& s = I(kState + static_cast<uint32_t>(i) * 4);
            if (s == 1)
                s = -1;
        }
        state = 1;
    }
    I(kDragX) = I(kMouseX);
    I(kDragY) = I(kMouseY);
}

void Research::toggle_research()
{
    // ResearchUI_ToggleResearch (0x4f78b0): start the selected item (command 0x2a) or
    // stop the active one (0x29)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kPlayerActive))
        return;
    const int player = m.at<int32_t>(kPlayer);
    const int32_t& active = m.at<int32_t>(kActiveResearch + static_cast<uint32_t>(player) * 4);
    if (active == 0 && can_start(m.at<int32_t>(kSelectedTech))) {
        // (PlayClickSound on a press: no sound yet)
        m.at<int32_t>(kPressedButton) = 0xcc;
        m.at<uint8_t>(kPressStart) = 1;
        m.at<uint8_t>(kPlayerActive) = 1;
        sync_multiplayer_state(game_, 0x2a, player, {m.at<int32_t>(kSelectedTech)});
    }
    if (0 < active) {
        m.at<int32_t>(kPressedButton) = 0xcc;
        m.at<uint8_t>(kPressStart) = 1;
        m.at<uint8_t>(kPlayerActive) = 1;
        if (0 < active)
            sync_multiplayer_state(game_, 0x29, player, {active});
    }
}

void Research::toggle_double_money()
{
    // ResearchUI_ToggleDoubleMoney (0x4f79f0): fast research on or off (command 0x2b)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kPlayerActive))
        return;
    set_start_stop_button(!m.at<uint8_t>(kResearching));
    m.at<uint8_t>(kResearching) = !m.at<uint8_t>(kResearching);
    sync_multiplayer_state(game_, 0x2b, m.at<int32_t>(kPlayer), {});
}

void Research::open_wheel_page(int page)
{
    // the pages on the wheel (1..5): turned to the front, the page's last item
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    m.at<uint8_t>(kPressStart) = 1;
    I(kPage) = page;
    I(kPageState) = I(kPageStates + static_cast<uint32_t>(page) * 4);
    turn_wheel_to_page(page);
    I(kPageItem) = I(kPageLastItem + static_cast<uint32_t>(I(kPage)) * 4);
    I(kSelectedTech) = I(kPage) * 0x10 - 0x10 + I(kPageItem);
    set_press_base_z(I(kPressedButton));
}

void Research::open_page(int page)
{
    // ResearchUI_OpenPage6..10 (0x4f7b70 ...) and the frame's pages 11 and 12: the
    // page's button pressed, the sparks at it
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    static const int kButton[13] = {0, 0, 0, 0, 0, 0, 0x12d, 0x12f, 0x12e, 0x130, 1, 3, 0x6a};
    static const int kX[13] = {0, 0, 0, 0, 0, 0, 0x1ec, 0x1ed, 0x218, 0x1c0, 0x96, 0x96, 0x140};
    static const int kY[13] = {0, 0, 0, 0, 0, 0, 0x172, 0x1c8, 0x19e, 0x199, 0x172, 0x1ca, 0x19b};
    I(kPressedButton) = kButton[page];
    I(kPageState) = I(kPageStates + static_cast<uint32_t>(page) * 4);
    I(kPageItem) = I(kPageLastItem + static_cast<uint32_t>(page) * 4);
    m.at<uint8_t>(kPressStart) = 1;
    I(kPage) = page;
    I(kSelectedTech) = I(kPageItem) + page * 0x10 - 0x10;
    if (page == 0xc)
        m.at<float>(kPressBaseZ) = m.at<float>(kButtonBaseZ + 0x6a * 4);
    I(kSparkX) = kX[page];
    I(kSparkY) = kY[page];
}

void Research::frame()
{
    // ResearchUI_Frame (0x4f8c90)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int hover = I(kHover);
    const bool released = m.at<uint8_t>(kReleased);
    if (hover == 1)
        toggle_research();
    if (hover == 4)
        toggle_double_money(); // (the same steps, inline)
    if (hover == 5 && !released)
        open_wheel_page(5);
    if (hover == 6) {
        if (!released)
            open_page(6);
        return;
    }
    if (hover == 7) {
        if (!released)
            open_page(9);
        return;
    }
    if (hover == 8) {
        if (!released)
            open_page(8);
        return;
    }
    if (hover == 9 && !released)
        open_wheel_page(3);
    if (hover == 10) {
        if (!released)
            open_page(7);
        return;
    }
    if (hover == 0xb && !released)
        open_wheel_page(4);
    if (hover == 0xc && !released)
        open_wheel_page(1);
    if (hover == 0xd) {
        if (!released)
            open_page(0xc);
        return;
    }
    if (hover == 0xe) {
        if (!released)
            open_page(10);
        return;
    }
    if (hover == 0xf) {
        if (!released)
            open_page(0xb);
        return;
    }
    if (hover == 0x10 && !released)
        open_wheel_page(2);
    if (hover == 0x12) {
        // the texts typed out at once: each line's shown count = its length
        for (uint32_t r = 0xa2d29c; r <= 0xa2d58b; r += 0xbc)
            m.at<float>(r) = static_cast<float>(mem_cstr(m, r - 0xb4, 0xb4).size());
        return;
    }
    if (hover == 0x19 && !m.at<uint8_t>(kPlayerActive))
        go_to_tech(I(kActiveResearch + static_cast<uint32_t>(I(kPlayer)) * 4));
}

void Research::go_to_tech(int tech)
{
    // ResearchUI_GoToTech (0x4f8930)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    I(kShownPage) = I(kPage);
    const int page = (tech - 1) / 16 + 1; // ((tech - 1) >> 4, rounded towards 0) + 1
    switch (page) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        m.at<uint8_t>(kPressStart) = 1;
        I(kPage) = page;
        if (page != 3)
            I(kPageState) = I(kPageStates + static_cast<uint32_t>(page) * 4);
        turn_wheel_to_page(page);
        set_press_base_z(I(kPressedButton));
        break;
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11: {
        static const int kButton[12] = {0, 0, 0, 0, 0, 0, 0x12d, 0x12f, 0x12e, 0x130, 1, 3};
        static const int kX[12] = {0, 0, 0, 0, 0, 0, 0x1ec, 0x1ed, 0x218, 0x1c0, 0x96, 0x96};
        static const int kY[12] = {0, 0, 0, 0, 0, 0, 0x172, 0x1c8, 0x19e, 0x199, 0x172, 0x1ca};
        I(kPressedButton) = kButton[page];
        m.at<uint8_t>(kPressStart) = 1;
        I(kPage) = page;
        I(kSparkX) = kX[page];
        I(kSparkY) = kY[page];
        break;
    }
    case 12:
        I(kPageItem) = I(kPageLastItem + 12 * 4);
        I(kSelectedTech) = I(kPageItem) + 0xb0;
        I(kPressedButton) = 0x6a;
        m.at<uint8_t>(kPressStart) = 1;
        I(kPage) = 0xc;
        I(kPageState) = I(kPageStates + 12 * 4);
        set_press_base_z(0x6a);
        I(kSparkX) = 0x140;
        I(kSparkY) = 0x19b;
        break;
    default:
        break;
    }
    I(kSelectedTech) = tech;
    I(kPageState) = I(kPageStates + static_cast<uint32_t>(I(kPage)) * 4);
    I(kPageItem) = tech - I(kPage) * 0x10 + 0x10;
    I(kPageLastItem + static_cast<uint32_t>(I(kPage)) * 4) = I(kPageItem);
    if (I(kViewMode) != 4) {
        m.at<uint8_t>(kPressStart) = 0;
        I(kWheelFrontPage) = I(kWheelPages);
    }
}

void Research::key(int vk, int ch, bool down)
{
    // ResearchUI_HandleInput (0x4f7f70)(key, character, down)
    (void)ch;
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int player = I(kPlayer);
    int page = I(kPage);
    bool moved = false;
    int32_t& last = I(kPageLastItem + static_cast<uint32_t>(page) * 4);
    const auto status = [&](int i) {
        return m.at<uint8_t>(item(page * 0x10 - 0x10 + i) + 0x45 + static_cast<uint32_t>(player));
    };
    const uint8_t prev = static_cast<uint8_t>(down);
    if (vk == 0x28) { // down: the next item that can be seen
        if (down && last < 0x10) {
            int i = last + 1;
            uint8_t s = status(i);
            while (s < 2 && i < 0x11) {
                i++;
                s = status(i);
            }
            if (1 < status(i) && i < 0x11) {
                last = i;
                moved = true;
            }
        }
    } else if (vk == 0x26) { // up
        if (down && 1 < last) {
            int i = last - 1;
            bool none = false;
            while (status(i) < 2) {
                if (i < 1) {
                    none = true;
                    break;
                }
                i--;
            }
            if (!none && 0 < i) {
                last = i;
                moved = true;
            }
        }
    } else if (vk == 0x27 || vk == 0x25) { // right / left: the other column
        const int i0 = last;
        if (down && i0 != -1 && (vk == 0x27 ? i0 <= 8 : 9 <= i0)) {
            const int i = vk == 0x27 ? i0 + 8 : i0 - 8;
            if (1 < status(i)) {
                last = i;
                moved = true;
            }
        }
    } else if (vk == 0xd) { // enter
        if (down && m.at<uint8_t>(0xa2d65e) != prev) {
            toggle_research();
            page = I(kPage);
        }
    } else if (vk == 0x44) { // D: fast research
        if (down && m.at<uint8_t>(0xa2d65d) != prev && !m.at<uint8_t>(kPlayerActive)) {
            toggle_double_money();
            page = I(kPage);
        }
    } else if (vk == 0x21) { // page up: the page before in the page order
        if (down && !m.at<uint8_t>(kPlayerActive)) {
            switch (I(kPageState)) {
            case 0: open_page(8); break;
            case 1: open_page(10); break;
            case 2: open_page(0xb); break;
            case 3: open_wheel_page(3); break;
            case 4: open_wheel_page(1); break;
            case 5: open_wheel_page(5); break;
            case 6: open_wheel_page(4); break;
            case 7: open_wheel_page(2); break;
            case 8: open_page(0xc); break;
            case 9: open_page(6); break;
            case 10: open_page(9); break;
            case 0xb: open_page(7); break;
            default: break;
            }
            page = I(kPage);
        }
    } else if (vk == 0x22 && down && !m.at<uint8_t>(kPlayerActive)) { // page down: the page after
        switch (I(kPageState)) {
        case 0: open_page(0xb); break;
        case 1: open_wheel_page(3); break;
        case 2: open_wheel_page(1); break;
        case 3: open_wheel_page(5); break;
        case 4: open_wheel_page(4); break;
        case 5: open_wheel_page(2); break;
        case 6: open_page(0xc); break;
        case 7: open_page(6); break;
        case 8: open_page(9); break;
        case 9: open_page(7); break;
        case 10: open_page(8); break;
        case 0xb: open_page(10); break;
        default: break;
        }
        page = I(kPage);
    }
    m.at<uint8_t>(0xa2d65e) = prev; // g_ResearchUI_ToggleButtonPrevDown
    m.at<uint8_t>(0xa2d65d) = prev; // g_ResearchUI_Elem44PrevDown
    if (moved) {
        I(kPageItem) = I(kPageLastItem + static_cast<uint32_t>(page) * 4);
        I(kSelectedTech) = page * 0x10 - 0x10 + I(kPageItem);
        select_item(I(kPageItem));
    }
}

void Research::tick()
{
    // ResearchUI_Tick (0x4fac10)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (m.at<int32_t>(kViewMode) != 4 || !built_)
        return;
    for (int i = 0; i < 10; i++) {
        float& l = F(kSparkLife + static_cast<uint32_t>(i) * 4);
        if (l <= 0.0f)
            l = 0.0f;
        else
            l -= 0.5f;
    }
    if (500.0f <= F(kSparkTurn)) {
        F(kSparkTurn) = 0.0f;
        B(kSparkSpread) = 0;
        for (int i = 0; i < 10; i++)
            F(kSparkLife + static_cast<uint32_t>(i) * 4) = (static_cast<float>(i) / 10.0f) * 50.0f + 100.0f;
    } else {
        F(kSparkTurn) += 1.0f;
    }
    const bool dragging = B(kDragging);
    const int sel = m.at<int32_t>(kPageItem);
    for (int i = 0; i <= 16; i++) // (g_Research3DObjectRotation_Minus1 [0..16])
        if (i != sel || !dragging)
            F(kRotation + static_cast<uint32_t>(i) * 4) += 0.02f;
    prims_.set_update(kPanels);
    if (B(kOpened) && B(kSceneDrawn))
        for (int k = 1; k <= 16; k++) {
            Item& it = items_[k - 1];
            if (!it.created)
                continue;
            Scene::set_rotation(it.h, 0, 0, F(kRotation + static_cast<uint32_t>(k) * 4));
            const float axis[3] = {1.0f, 0, 0};
            Scene::rotate_local(it.h, axis, 1.3f);
        }
    float& pulse = F(0xa2d1ac);
    pulse += 0.02f;
    F(0xa120b0) = static_cast<float>(std::sin(static_cast<double>(pulse)) * 0.04 + 0.85); // g_ResearchUI_FadePulse
    F(0xa2cb88) = static_cast<float>((std::sin(static_cast<double>(pulse + pulse)) + 1.0) / 8.0 + 0.25);
    const bool closing = B(kClosing);
    F(0xa2cb90) += 0.0006f; // g_ResearchUI_LightClock
    if (B(kPlayOpening)) {
        float& of = F(kOpenFrame);
        if (!closing) {
            if (B(kSceneDrawn)) {
                of += 0.4f;
                if (60.0f < of)
                    of = 60.0f;
            }
        } else {
            of -= 0.72f;
            if (of < 0.0f)
                of = 0.0f;
        }
    }
    for (uint32_t i = 0; i < 3; i++) {
        float& fade = F(kLabFade + i * 4);
        const float target = F(kLabFadeTarget + i * 4);
        if (target == 0.0f && 0.0f < fade) {
            fade -= 0.02f;
            if (fade < 0.0f)
                fade = 0.0f;
        }
        if (target == 1.0f && fade < 1.0f) {
            fade += 0.02f;
            if (1.0f < fade)
                fade = 1.0f;
        }
    }
    const int phase = m.at<int32_t>(kAnimPhase);
    float& angle = F(kAnimAngle);
    if (!B(kOpened)) {
        if (!closing)
            return;
    } else if (!closing) {
        if (phase == 1 && !(F(kAnimMaxAngle) < angle))
            angle += 0.01f;
        return;
    }
    if (phase == 1 && angle < F(kAnimMaxAngle))
        angle += 0.02f;
}

void Research::leave()
{
    // ResearchUI_LeaveScreen (0x4f7670): with the opening animation on, the lab closes
    // (the screen is drawn and the game run until its frame is back at 0) before the
    // view changes to anything but the messages (10), the help (1) or the options (13)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kPlayOpening) = B(0x6d2c64);
    B(kInitDone) = 1;
    B(kDragging) = 0;
    B(kBallDragging) = 0;
    const int view = I(kViewMode);
    if (B(0x6d2c64) && view != 10 && view != 1 && view != 0xd) {
        if (B(0x99c68e))
            game_.not_ported("research screen: the demo mode (DemoMode_ShowModel)");
        I(kViewMode) = 4;
        B(kClosing) = 1;
        I(0xa2d620) = view; // g_ResearchUI_CloseToView
        Scene::set_hidden(Scene::sub_object(root_, 0xd), true);
        Scene::set_hidden(Scene::sub_object(root_, 0xb), false);
        if (I(kAnimPhase) == 0) {
            I(kAnimPhase) = 1;
            m.at<float>(kAnimAngle) = m.at<float>(kAnimMinAngle);
        } else if (I(kAnimPhase) == -1) {
            I(kAnimPhase) = 1;
        }
        // (screens\research_scrn01ki.wav: no sound yet)
        bool at_zero = false;
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (at_zero)
                    break;
                at_zero = true;
            }
            B(kOpened) = 0;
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
    } else if (view == 10 || view == 1 || view == 0xd) {
        // the screen drawn once more and kept as the next screen's background
        B(0x99c580) = 1; // g_UI_TransitionActive
        draw();
        assets_.capture_screen_to_image(2); // UI_CaptureScreenToImage(2): the picture kept for the next screen
        B(0x99c580) = 0;
    }
    I(kWheelFrontPage) = I(kWheelPages);
    const Handle top = scene_.world_object();
    if (orange_light_ >= 0)
        top->lights.at(static_cast<std::size_t>(orange_light_)).type = -1; // Light_Remove
    if (blue_light_ >= 0)
        top->lights.at(static_cast<std::size_t>(blue_light_)).type = -1;
    I(0xa2d620) = 0;
    I(0xa2d624) = 0;
    B(kSceneDrawn) = 0;
    B(kOpened) = 0;
    B(kInitDone) = 0;
    remove_overlay_objects();
    built_ = false;
}

} // namespace ig2::ui
