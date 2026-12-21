#include "ui/space_battle.h"

#include "ui/assets.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/starmap.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/session.h"
#include "core/spacewar.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

float bits_float(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

constexpr uint32_t kView = 0x99c008;          // g_CurrentViewMode
constexpr uint32_t kRequested = 0x98fd50;     // g_RequestedViewMode
constexpr uint32_t kSetUp = 0x96e328;         // g_SetUpViewMode
constexpr uint32_t kPending = 0x990a61;       // g_ViewSwitchPending
constexpr uint32_t kAnim = 0x96e40c;          // g_UI_AnimInProgress
constexpr uint32_t kQueuedView = 0xb82264;    // g_Starmap_QueuedView
constexpr uint32_t kOverlayFlag = 0xb8226e;   // g_Starmap_OverlayFlag
constexpr uint32_t kSpeedLocked = 0x99c690;   // g_SpaceBattle_SpeedLocked
constexpr uint32_t kScreenLocked = 0xbc968c;  // g_UI_ScreenLocked (20 bytes)
constexpr uint32_t kSavedLocks = 0xad253c;    // g_SpaceBattle_SavedScreenLocks
constexpr uint32_t kSavedLock13 = 0xad2549;   // g_SpaceBattle_SavedScreenLock13
constexpr uint32_t kLockOptions = 0xbc9699;   // g_UI_ScreenLocked_Options
constexpr uint32_t kEnterProgress = 0xb821f4; // g_SpaceBattle_EnterProgress
constexpr uint32_t kGlideSpeed = 0x707e30;    // g_SpaceBattle_CameraGlideSpeed
constexpr uint32_t kGlideProgress = 0xabebb8; // g_SpaceBattle_CameraGlideProgress
constexpr uint32_t kCamSnap = 0x707e34;       // g_SpaceBattle_CamSnap
constexpr uint32_t kCamEye = 0xabd5e8;        // g_SpaceBattle_CamEyeX..W
constexpr uint32_t kCamLook = 0xad2500;       // g_SpaceBattle_CamLookX..W
constexpr uint32_t kDrawEye = 0xad24e0;       // g_SpaceBattle_DrawEyeX..W
constexpr uint32_t kDrawLook = 0xabd5d8;      // g_SpaceBattle_DrawLookX..W
constexpr uint32_t kCursorModeSB = 0xa9a510;  // g_SpaceBattle_CursorMode
constexpr uint32_t kShotCam = 0xabb218;       // g_SpaceBattle_ShotCam
constexpr uint32_t kShotCamShot = 0x707e38;   // g_SpaceBattle_ShotCamShot
constexpr uint32_t kShotCamHidden = 0x707e3c; // g_SpaceBattle_ShotCamHidden
constexpr uint32_t kShotCamLocked = 0xad257c; // g_SpaceBattle_ShotCamLocked
constexpr uint32_t kPanelFade = 0x707e44;     // g_SpaceBattle_PanelFade
constexpr uint32_t kViewBefore = 0xad2570;    // g_SpaceBattle_ViewBefore
constexpr uint32_t kTickCount = 0x99c550;     // g_CurrentTickCount (GetTickCount)
constexpr uint32_t kGlobalScale = 0xb776a4;   // g_Starmap_GlobalScale
constexpr uint32_t kOrigin = 0xb47ce0;        // g_Starmap_Origin_X..W
constexpr uint32_t kStarSet = 0xabebc8;       // g_SpaceBattle_StarSprites (the set record)
constexpr uint32_t kStarPoints = 0xabec08;    // g_SpaceBattle_StarSpritePoints (1000 x 0x4c)
constexpr uint32_t kEditorMode = 0xad2564;    // g_SpaceBattle_EditorMode
constexpr float kHalfPi = 1.57075f;           // 0x3fc90e56

void lock_all(Memory& m)
{
    for (uint32_t i = 0; i < 20; i++)
        m.at<uint8_t>(kScreenLocked + i) = 1;
}

} // namespace

uint32_t SpaceBattle::battle() const
{
    return game_.mem.at<uint32_t>(0x6f1490); // g_pCurrentSpaceBattleData
}

// SpaceBattle_EnterView (0x569f30)
void SpaceBattle::enter()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    // the weapon buttons' names (texts 0xb, 3, 1..10, 0x24 apart from s_Lasers 0x704e80)
    // and the formations' (0xb, 3, 11..20, 0x14 apart from s_formation_1 0x704fe8)
    for (int i = 1; i <= 10; i++) {
        const std::string a = game_.text.get(0xb, 3, i), b = game_.text.get(0xb, 3, i + 10);
        const uint32_t pa = 0x704e80 + static_cast<uint32_t>(i - 1) * 0x24, pb = 0x704fe8 + static_cast<uint32_t>(i - 1) * 0x14;
        for (std::size_t k = 0; k <= a.size() && k < 0x24; k++)
            B(pa + static_cast<uint32_t>(k)) = k < a.size() ? static_cast<uint8_t>(a[k]) : 0;
        for (std::size_t k = 0; k <= b.size() && k < 0x14; k++)
            B(pb + static_cast<uint32_t>(k)) = k < b.size() ? static_cast<uint8_t>(b[k]) : 0;
    }
    if (!B(kOverlayFlag)) {
        if (I(kSpeedLocked) == 0) {
            I(kSpeedLocked) = 1;
            for (uint32_t i = 0; i < 20; i++) {
                const uint8_t v = B(kScreenLocked + i);
                B(kScreenLocked + i) = 1;
                B(kSavedLocks + i) = v;
            }
        }
    } else {
        I(kSpeedLocked) = 1;
        lock_all(m);
    }
    if (B(0xbca328)) // g_Tutorial_WaitBattle
        B(0xbca328) = 0;
    I(kRequested) = 0;
    // the mouse kept inside the screen (UpdateMousePosition): the port's mouse is the app's
    if (I(kSetUp) != 2 && (I(kSetUp) != 0xd || !B(kOverlayFlag))) {
        B(kAnim) = 1;
        I(kQueuedView) = 0xb;
        I(kView) = 2;
        return;
    }
    if (B(kEditorMode))
        throw std::logic_error("SpaceBattle_EnterView: the battle editor is not ported");
    const int index = I(0xabb210); // g_CurrentSpaceBattleIndex
    m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(index) * 0x2dec;
    setup_scene();
    // Music_PlayRandomSpaceWar, the BigBlast1 sound and UIImage_Load(0x1f): not ported
    game_.crt.srand(game_.wall_clock()); // srand(time(0))
    set_click_mask(game_, assets_, 0x1f); // UI_SetClickMask(0x1f)
    B(kOverlayFlag) = 1;
}

// SpaceBattle_SetupScene (0x5764c0): once per battle shown (+0x1f7e running, +0x1f7c
// not yet set). The simulation's part is space_battle_setup_scene_state (the scene
// flag, the end flag, the scale 0.0004, the centre, SelectAllOwn, AnimateScene, the
// wings' sprites, AddObjectLines, +0x1fe8 and the panel flags); here the camera's
// start (the starmap's), the scene's origin, the group and its objects, the planet,
// the debris, the shot types' objects, the textures, the background stars and the
// grid.
void SpaceBattle::setup_scene()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(b + 0x1f7e) || B(b + 0x1f7c))
        return;
    if (!space_battle_setup_scene_state(game_))
        return;
    I(0x6ea198) = I(0xa08ccc); // g_BuildingRes_Applied = g_Option_BuildingRes
    // Starmap_StoreSpriteBaseColours: not ported (the overlay fade is not)
    // the starmap's camera (g_View_Pivot, AngleX, AngleY, OffsetZ): kept to glide back
    // to (+0x1fec.., +0x1ffc..) and the battle camera's start (+0xc5c.., +0xc80..)
    for (int a = 0; a < 3; a++) {
        F(b + 0x1fec + a * 4) = scene_.pivot[a];
        F(b + 0xc5c + a * 4) = scene_.pivot[a];
    }
    F(b + 0x1ff8) = 0;
    F(b + 0xc68) = 0;
    F(kEnterProgress) = 0.001f; // 0x3a83126f
    F(b + 0x1ffc) = scene_.angles[0];
    F(b + 0x2000) = scene_.angles[1];
    F(b + 0x2004) = scene_.offset[2];
    F(b + 0xc80) = scene_.angles[0];
    F(b + 0xc84) = scene_.angles[1];
    F(b + 0xc88) = scene_.offset[2];
    assets_.vector_folder = "vector\\spacewar\\";
    assets_.texture_folder = "textures\\spacewar\\";
    // the scene's origin (+0x1fc4..): everything moved so that it is at 0
    for (int a = 0; a < 4; a++)
        F(kOrigin + a * 4) = F(b + 0x1fc4 + a * 4);
    const float origin[3] = {F(kOrigin), F(kOrigin + 4), F(kOrigin + 8)};
    shift_scene(origin);
    for (int a = 0; a < 3; a++)
        F(b + 0x1fec + a * 4) -= origin[a];
    Handle group = starmap_->battle_group_object();
    Model* gm = starmap_->battle_group();
    Scene::set_position(group, F(b + 0x1fb4), F(b + 0x1fb8), F(b + 0x1fbc));
    Scene::set_scale(group, F(b + 0x1fd8), F(b + 0x1fd8), F(b + 0x1fd8));
    // the wings' models (the four names at 0x7082c0, 0xc apart; g_ModelLoad_SkipBounds):
    // the models of the sets +0x15dc, +0x1614, +0x164c, +0x1684 (their +8)
    for (uint32_t i = 0; i < 4; i++) {
        auto model = scene_.load_model(mem_cstr(m, 0x7082c0 + i * 0xc, 0xc));
        wing_models_[i] = model;
        m.at<uint32_t>(b + 0x15e4 + i * 0x38) = scene_.model_id(model);
    }
    if (I(b + 0xc8c) != -1) {
        // the planet: b<surface - 1 mod 8>2.xvb from the starmap's folders, scaled by
        // its size +0x858 x 1.16, at +0x84c.., with its two cloud layers (bolygo3.xvb,
        // x 1.02 and 1.04, 0.7 transparent; the second draws the guns' markers,
        // SpaceBattle_DrawProjectileMarkers)
        assets_.vector_folder = "vector\\starmap\\";
        assets_.texture_folder = "textures\\starmap\\";
        const int p = I(b + 0x1f78);
        const int surface = static_cast<int>(m.at<uint8_t>(0x96f542 + static_cast<uint32_t>(p) * 0x188)) - 1;
        char name[32];
        std::snprintf(name, sizeof name, "b%d2.xvb", surface % 8); // C's remainder
        const float size = static_cast<float>(I(b + 0x858));
        const float px = static_cast<float>(I(b + 0x84c)), py = static_cast<float>(I(b + 0x850)), pz = static_cast<float>(I(b + 0x854));
        planet_ = scene_.create_scaled(scene_.load_model(name), gm, size * 1.16f);
        Scene::set_rotation(planet_, kHalfPi, kHalfPi, 0);
        Scene::set_position(planet_, px, py, pz);
        assets_.vector_folder = "vector\\spacewar\\";
        assets_.texture_folder = "textures\\spacewar\\";
        auto clouds = scene_.load_model("bolygo3.xvb");
        cloud_ = scene_.create_scaled(clouds, gm, size * 1.02f);
        Scene::set_rotation(cloud_, 0, kHalfPi, 0);
        Scene::set_position(cloud_, px, py, pz);
        Scene::set_transparency(cloud_, 0.7f);
        cloud2_ = scene_.create_scaled(clouds, gm, size * 1.04f);
        Scene::set_rotation(cloud2_, 0, kHalfPi, 0);
        Scene::set_position(cloud2_, px, py, pz);
        Scene::set_transparency(cloud2_, 0.7f);
        cloud2_->callback = [this] { draw_gun_markers(); }; // SpaceBattle_DrawProjectileMarkers
        // the 20 karika.xvb rings (+0x1a88): hidden, and never shown; not made
    }
    // the objects' models, in an empty model's object (+0x1c70, +0x1c68)
    objects_model_ = scene_.create_empty_model();
    objects_parent_ = scene_.create_scaled(objects_model_, gm, 1.0f);
    objects_.assign(static_cast<std::size_t>(std::max(0, I(b + 0xc28))), Handle{});
    object_lights_.assign(objects_.size(), -1);
    for (int k = 0; k < I(b + 0xc28); k++)
        create_object_model(k);
    lines_ = scene_.create_empty(gm);  // +0x1be0
    hud_ = scene_.create_empty(gm);    // +0x1bd0
    Handle unused = scene_.create_empty(gm); // +0x1bd8
    for (auto& w : wing_sets_)
        w = scene_.create_empty(gm); // +0x1c40.. +0x1c58
    // the debris: 40 of darab1..3.xvb (by rand() % 3), 0.0015, hidden
    {
        auto d1 = scene_.load_model("darab1.xvb");
        auto d2 = scene_.load_model("darab2.xvb");
        auto d3 = scene_.load_model("darab3.xvb");
        std::shared_ptr<Model> last = d1;
        for (auto& h : debris_) {
            const int r = game_.crt.rand() % 3;
            if (r == 0)
                last = d1;
            else if (r == 1)
                last = d2;
            else if (r == 2)
                last = d3;
            h = scene_.create_scaled(last, gm, 0.0015f);
            Scene::set_hidden(h, true);
        }
    }
    // SpaceBattle_SelectAllOwn: the core's. The selection rings: each object's (+0x3c,
    // lap.xvb 0x7083a0) and two more (+0x1be8, +0x1bf0: 0x7083a8, the height marker and
    // the move's target), scale 0.0015, unlit, hidden, half faded, turned a quarter (the
    // objects' twice); the two without Z writes
    {
        auto lap = scene_.load_model(mem_cstr(m, 0x7083a0, 8));
        rings_.assign(static_cast<std::size_t>(std::max(0, I(b + 0xc28))), Handle{});
        for (Handle& h : rings_) {
            h = scene_.create_scaled(lap, gm, 0.0015f); // 0x3ac49ba6
            Scene::set_lit(h, false);
            Scene::set_hidden(h, true);
            Scene::set_transparency(h, 0.5f);
            Scene::set_rotation(h, 0, kHalfPi, 0);
            Scene::set_rotation(h, 0, kHalfPi, 0);
        }
        auto lap2 = scene_.load_model(mem_cstr(m, 0x7083a8, 8));
        for (Handle& h : markers_) {
            h = scene_.create_scaled(lap2, gm, 0.0015f);
            Scene::set_lit(h, false);
            Scene::set_hidden(h, true);
            Scene::set_transparency(h, 0.5f);
            Scene::force_on(h, 4);
        }
    }
    for (Handle h : {hud_, unused, lines_, wing_sets_[0], wing_sets_[1], wing_sets_[2], wing_sets_[3]})
        Scene::force_on(h, 0x10000);
    load_shot_models();
    // the sprite sets: the background stars on the galaxy core, the battle's five
    // effect sets (+0x142c) on +0x1bd0 (its callback SpaceBattle_DrawHud),
    // the four wing sets
    if (Handle core = starmap_->galaxy_core()) {
        core->sprite_sets = kStarSet;
        core->sprite_set_count = 1;
    }
    hud_->sprite_sets = b + 0x142c;
    hud_->sprite_set_count = 5;
    hud_->callback = [this] { draw_hud(); }; // SpaceBattle_DrawHud
    for (uint32_t i = 0; i < 4; i++) {
        wing_sets_[i]->sprite_sets = b + 0x15dc + i * 0x38;
        wing_sets_[i]->sprite_set_count = 1;
    }
    // the panels' fixed places
    I(b + 0x1e14) = 0x37;
    I(b + 0x1e18) = 0x50;
    I(b + 0x1e1c) = 0xb0;
    I(b + 0x1e20) = 0x6b;
    I(b + 0x1e3c) = 0x19;
    I(b + 0x1e60) = 200;
    I(b + 0x1e64) = 1;
    I(b + 0x1e68) = 0xa7;
    I(b + 0x1e6c) = 0xdc;
    I(b + 0x1e88) = 0xe;
    I(b + 0x1eac) = 300;
    I(b + 0x1eb0) = 0x1e;
    I(b + 0x1eb4) = 0xb2;
    I(b + 0x1eb8) = 0x160;
    I(b + 0x1ed4) = 3;
    // +0x1c60: an empty object in the world, its callback SpaceBattle_DrawLineOverlay
    overlay_ = scene_.create_empty(scene_.world_model());
    overlay_->callback = [this] { draw_line_overlay(); };
    // the viewport: the whole screen
    Device& dev = scene_.dev();
    I(0x993a30) = 0;
    I(0x993a60) = 0;
    I(0x993a2c) = (dev.width() * 0x27f - 0x27f) / 0x27f;
    I(0x993a5c) = (dev.height() * 0x1df - 0x1df) / 0x1df;
    scene_.half_w = (static_cast<float>(dev.width() - 1) * 320.0f) / 639.0f;
    F(b + 0x2010) = scene_.half_w;
    scene_.half_h = (static_cast<float>(dev.height() - 1) * 250.0f) / 479.0f;
    // the textures: szar.bmp (+0x16d4), the explosions (animated.bmp, anim2.bmp,
    // smoke.bmp: 25 frames each), star.bmp, texcsor.bmp: the five sets' textures
    szar_ = assets_.load_texture("szar.bmp");
    lightning_ = assets_.load_texture("villam.bmp"); // (the original loads them with the first bolt)
    flare_ = assets_.load_texture("flare.bmp");
    TextureRecord* tex[5] = {assets_.load_texture("animated.bmp", 0x19), assets_.load_texture("anim2.bmp", 0x19),
                             assets_.load_texture("smoke.bmp", 0x19), assets_.load_texture("star.bmp"),
                             assets_.load_texture("texcsor.bmp")};
    for (uint32_t k = 0; k < 5; k++)
        m.at<uint32_t>(b + 0x1430 + k * 0x38) = scene_.texture_id(tex[k]);
    // the background stars: 1000 points in a sphere of 700 round the galaxy core,
    // grey (rand() % 255 / 2), size rand() % 100 / 20 + 1, after srand(0x66)
    m.at<uint32_t>(kStarSet) = kStarPoints;
    m.at<int32_t>(kStarSet + 0x10) = 1000;
    m.at<uint8_t>(kStarSet + 0xc) = 0;
    m.at<uint32_t>(kStarSet + 4) = 0;
    m.at<uint32_t>(kStarSet + 0x14) = 0x42c80000; // 100.0
    game_.crt.srand(0x66);
    for (uint32_t i = 0; i < 1000; i++) {
        const uint32_t grey = static_cast<uint32_t>((game_.crt.rand() % 0xff) / 2);
        float v[3];
        for (float& c : v)
            c = static_cast<float>(game_.crt.rand() % 100 - 0x32);
        const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); // Vector3_Normalize
        float u[3] = {v[0], v[1], v[2]};
        if (n != 0.0f)
            for (float& c : u)
                c /= n;
        const uint32_t p = kStarPoints + i * 0x4c;
        for (uint32_t a = 0; a < 3; a++)
            F(p + a * 4) = static_cast<float>(static_cast<double>(u[a]) * 700.0);
        m.at<uint32_t>(p + 0xc) = (grey << 8 | grey) << 8 | grey;
        F(p + 0x14) = static_cast<float>(game_.crt.rand() % 100) / 20.0f + 1.0f;
    }
    // AnimateScene, UpdateShotSprites, AddObjectLines: the core's (setup_scene_state)
    build_grid_lines();
    // the ten weapon and formation buttons (+0x24b8, 0x94 apart), in view space: the
    // icon (ikon<n>.xvb, the n-th character of "0123456789", 0x7083fc), the clock
    // (ora.xvb, at frame 15, hidden) and the "no" sign (no.xvb, hidden), each with
    // the button's ambient light (+0x38)
    {
        Model* gm = starmap_->battle_group();
        const std::string digits = mem_cstr(m, 0x7083fc, 0xc);
        for (uint32_t i = 0; i < 10; i++) {
            auto ora = scene_.load_model("ora.xvb");
            auto no = scene_.load_model("no.xvb");
            std::string name = mem_cstr(m, 0x708418, 0x10); // "ikon0.xvb"
            name[4] = digits[i];
            const uint32_t btn = b + 0x24b8 + i * 0x94;
            auto& h = buttons_[i];
            h[0] = scene_.create_scaled(scene_.load_model(name), gm, bits_float(0x3ca3d70a)); // 0.02
            Scene::set_rotation(h[0], kHalfPi, 0, 0);
            h[1] = scene_.create_scaled(ora, gm, bits_float(0x3c656042)); // 0.014
            h[2] = scene_.create_scaled(no, gm, bits_float(0x3c656042));
            for (const Handle& o : h)
                Scene::set_world(o, false);
            F(btn + 0x18) = 300.0f;
            const float y0 = static_cast<float>(static_cast<int>(i) * 0x2a - 200);
            F(btn + 0x1c) = i == 9 ? y0 + 15.0f : y0;
            F(btn + 0x20) = -600.0f;
            Device& dv = scene_.dev();
            F(btn + 0x18) = (static_cast<float>(dv.width() - 1) * 300.0f) / 639.0f;
            F(btn + 0x1c) = (F(btn + 0x1c) * static_cast<float>(dv.height() - 1)) / 479.0f;
            for (const Handle& o : h)
                Scene::set_position(o, F(btn + 0x18), F(btn + 0x1c), F(btn + 0x20));
            Scene::force_off(h[0], 6);
            Scene::force_on(h[0], 0x20c0000);
            Scene::force_off(h[1], 0xf);
            Scene::force_on(h[1], 0x20c0000);
            Scene::force_off(h[2], 0xf);
            Scene::force_on(h[2], 0x20c0000);
            Scene::set_anim_frame(h[1], 15.0f);
            Scene::set_hidden(h[1], true);
            Scene::set_hidden(h[2], true);
            I(btn + 0x38) = Scene::add_light(h[0], 0, 0x808080, nullptr); // Light_AddAmbient
        }
    }
    if (!B(b + 0x2dd5)) {
        for (uint32_t i = 0; i < 10; i++)
            I(b + 0x24fc + i * 0x94) = 0;
    } else {
        // the formations' background (final2x.bmp, g_SpaceBattle_BackgroundTexture) on
        // each icon's first part; its material's +0x48 cleared (not kept by the port's
        // materials)
        TextureRecord* bg = assets_.load_texture("final2x.bmp");
        for (uint32_t i = 0; i < 10; i++) {
            Scene::set_texture(Scene::sub_object(buttons_[i][0], 0), bg);
            B(b + 0x2548 + i * 0x94) = 0;
        }
    }
    for (int a = 0; a < 4; a++)
        F(b + 0xc6c + a * 4) = F(b + 0xc5c + a * 4);
    // the camera's turn to look at the player's ships: from their centre (SpaceBattle_
    // GetOwnerCentre), or 3.1415 at a planet
    if (I(b + 0xc8c) == -1) {
        float c[3] = {0, 0, 0};
        int n = 0;
        const int player = I(b + 0xc3c);
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t o = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
            if (B(o) && I(o + 0x14) == player) {
                n++;
                for (uint32_t a = 0; a < 3; a++)
                    c[a] = F(o + 0x44 + a * 4) + c[a];
            }
        }
        for (float& x : c)
            x = x / static_cast<float>(n);
        if (n == 0) {
            F(b + 0x1f98) = 0;
        } else {
            c[2] = c[2] * -1.0f;
            c[0] = 0.0f;
            const float l = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]); // VectorNormalize
            if (l != 0.0f)
                for (float& x : c)
                    x /= l;
            if (0.0f <= c[2])
                F(b + 0x1f98) = static_cast<float>(3.1415 - std::asin(static_cast<double>(c[1])));
            else
                F(b + 0x1f98) = static_cast<float>(std::asin(static_cast<double>(c[1])));
        }
    } else {
        m.at<uint32_t>(b + 0x1f98) = 0x40490e56; // 3.1415
    }
    I(0xad255c) = 0; // g_SpaceBattle_LineOverlayRamp
    // the selection model's handle dropped without its object (the last battle's
    // model stays in the selection group, as faded as it was left)
    sel_model_ = Handle{};
    I(0xabe5ac) = -1; // g_SpaceBattle_SelModelShown
    I(0xabebb4) = -1; // g_SpaceBattle_SelModelWanted
    pick_selection_model(b);
    I(0xad14e8) = I(b + 0x40 + static_cast<uint32_t>(I(b + 0xc3c)) * 0x6c); // g_SpaceBattle_FighterAttackSlider
    I(b + 0x200c) = 0;
    F(kGlideSpeed) = 1.0f;
    B(kCamSnap) = 1;
    B(0xabe5fc) = 0; // g_SpaceBattle_RetreatConfirmOpen
    B(b + 0x200b) = 0;
    F(kPanelFade) = -1.0f;
    B(b + 0x1d31) = 0;
    built_ = true;
}

// SpaceBattle_CreateObjectModel (0x5718b0)(k): the object's model from its template
// (g_SpaceBattle_ShipTemplates_Array, 0x30 per template, 12 per row: the row the
// object's +4, the column its +8; columns from 8 on are the inventions' models, from
// vector\talalmanyok\), scaled by the template's scale, with an ambient light of the
// object's colour (+0x224, its bytes the other way round), always lit (0x10000000).
void SpaceBattle::create_object_model(int k)
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    const uint32_t o = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
    const auto idx = static_cast<std::size_t>(k);
    if (objects_[idx])
        return;
    const int col = m.at<int32_t>(o + 8), row = m.at<int32_t>(o + 4);
    if (col < 8) {
        assets_.vector_folder = "vector\\spacewar\\";
        assets_.texture_folder = "textures\\spacewar\\";
    } else {
        assets_.vector_folder = "vector\\talalmanyok\\";
        assets_.texture_folder = "textures\\talalmanyok\\";
    }
    const uint32_t t = 0x6fbe70 + static_cast<uint32_t>(col + row * 0xc) * 0x30;
    const std::string name = mem_cstr(m, t, 0x10);
    auto& model = unit_models_[assets_.vector_folder + name]; // LoadUnitModelXVB: one load per name
    if (!model)
        model = scene_.load_model(name);
    Handle h = scene_.create_scaled(model, objects_model_.get(), m.at<float>(0x6fbe80 + static_cast<uint32_t>(col + row * 0xc) * 0x30));
    objects_[idx] = h;
    const uint32_t c = m.at<uint32_t>(o + 0x224);
    if (c != 0) {
        const uint32_t rgb = (c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff);
        const float zero[3] = {0, 0, 0};
        object_lights_[idx] = Scene::add_light(h, 0, rgb, zero);
    }
    Scene::force_on(h, 0x10000000);
    place_object_model(k);
    assets_.vector_folder = "vector\\spacewar\\";
    assets_.texture_folder = "textures\\spacewar\\";
}

// SpaceBattle_PlaceObjectModel (0x570cf0)(k)'s scene part (the object's turn is the
// core's place_object_model): a lost object's model shown only while it explodes
// (+0x17c 1..0x29, not +0x1d4); a live one shown (0.01 transparent; a cloaked one,
// +0x1d7, only the player's own, 0.6 transparent), at its place (+0x44..), turned by
// its euler angles (+0x148, +0x14c + 3.1415, +0x150) when it has no owner, else by
// its matrix (+0xe4).
void SpaceBattle::place_object_model(int k)
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    const uint32_t o = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
    const auto idx = static_cast<std::size_t>(k);
    if (idx >= objects_.size() || !objects_[idx])
        return;
    Handle h = objects_[idx];
    if (!m.at<uint8_t>(o)) {
        const int e = m.at<int32_t>(o + 0x17c);
        Scene::set_hidden(h, !(e != 0 && e < 0x2a && !m.at<uint8_t>(o + 0x1d4)));
        return;
    }
    if (!m.at<uint8_t>(o + 0x1d7) || m.at<int32_t>(o + 0x14) == m.at<int32_t>(b + 0xc3c)) {
        Scene::set_transparency(h, m.at<uint8_t>(o + 0x1d7) ? 0.6f : 0.01f);
        Scene::set_hidden(h, false);
    } else {
        Scene::set_hidden(h, true);
    }
    Scene::set_position(h, m.at<float>(o + 0x44), m.at<float>(o + 0x48), m.at<float>(o + 0x4c));
    if (m.at<int32_t>(o + 0x14) == 0) {
        Scene::set_rotation(h, m.at<float>(o + 0x148), m.at<float>(o + 0x14c) + 3.1415f, m.at<float>(o + 0x150));
    } else {
        float r[9];
        for (uint32_t i = 0; i < 9; i++)
            r[i] = m.at<float>(o + 0xe4 + i * 4);
        Scene::set_rotation_matrix(h, r);
    }
}

// ShotEffects_LoadModels (0x5b0b40 area): each shot type in use (0x7020e0, 0x78 apart,
// its name at +0): an empty object in the group with the type's sprite set (+0x3c),
// unlit, its flags (+0x1c off, +0x18 and 0x10000 on), transparency +0x20 / 255; the
// set's model (+0x44) the type's model (g_ModelLoad_SkipBounds), or its first
// object's when +0x24 is 0 and it has fewer than 2 objects.
void SpaceBattle::load_shot_models()
{
    Memory& m = game_.mem;
    Model* gm = starmap_->battle_group();
    shot_types_.clear();
    for (uint32_t rec = 0x7020e0; rec < 0x7033a0; rec += 0x78) {
        if (!m.at<uint8_t>(rec))
            continue;
        Handle h = scene_.create_empty(gm);
        h->sprite_sets = rec + 0x3c;
        h->sprite_set_count = 1;
        auto model = scene_.load_model(mem_cstr(m, rec, 0x14));
        Scene::set_lit(h, false);
        Scene::force_off(h, m.at<uint32_t>(rec + 0x1c));
        Scene::force_on(h, m.at<uint32_t>(rec + 0x18) | 0x10000);
        Scene::set_transparency(h, static_cast<float>(m.at<int32_t>(rec + 0x20)) / 255.0f);
        Scene::set_anim_frame(h, 0);
        std::shared_ptr<Model> set_model = model;
        if (m.at<float>(rec + 0x24) == 0.0f && model && model->objects.size() < 2 && !model->objects.empty() &&
            model->objects[0].model)
            set_model = model->objects[0].model;
        m.at<uint32_t>(rec + 0x44) = scene_.model_id(set_model);
        shot_types_.push_back(h);
    }
}

// SpaceBattle_FreeScene (0x58a890): the scene moved back from its origin, the objects'
// models and lights gone (here: the group emptied), the scene's state freed
// (space_battle_free_scene_state). The shots' sounds: not ported.
void SpaceBattle::free_scene()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    if (!m.at<uint8_t>(b + 0x1f7c))
        return;
    const float back[3] = {-m.at<float>(kOrigin), -m.at<float>(kOrigin + 4), -m.at<float>(kOrigin + 8)};
    shift_scene(back);
    m.at<float>(kOrigin) = 0;
    m.at<float>(kOrigin + 4) = 0;
    m.at<float>(kOrigin + 8) = 0;
    if (Model* gm = starmap_->battle_group())
        gm->objects.clear();
    objects_.clear();
    object_lights_.clear();
    shot_types_.clear();
    // the overlay's object (+0x1c60, in the world): taken off the world's list when it
    // is the last one there, else unregistered (its slot kept, empty)
    if (overlay_) {
        if (static_cast<std::size_t>(overlay_.index) + 1 == overlay_.model->objects.size())
            overlay_.model->objects.pop_back();
        else
            Scene::unregister(overlay_);
    }
    planet_ = cloud_ = cloud2_ = hud_ = lines_ = objects_parent_ = overlay_ = Handle{};
    wing_sets_.fill(Handle{});
    debris_.fill(Handle{});
    for (auto& h : buttons_)
        h.fill(Handle{});
    rings_.clear();
    markers_.fill(Handle{});
    objects_model_.reset();
    space_battle_free_scene_state(game_, b);
    built_ = false;
}

// SpaceBattle_ScaleScene (0x58b510)(f): the scene and the camera times f (the scale
// 0.0004 out on the starmap, 1 in the battle): the draw camera, the scale (the
// core's), g_Starmap_GlobalScale, the camera's distance and pivot, the group, the
// galaxy core, the planets and the starmap's sprites (Starmap::battle_scale), the grid,
// the battle's five effect sets and the background stars (the lightning bolts in the
// core's space_battle_scale_scene).
void SpaceBattle::scale_scene(float f)
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    for (uint32_t a = 0; a < 3; a++) {
        F(kDrawEye + a * 4) = F(kDrawEye + a * 4) * f;
        F(kDrawLook + a * 4) = F(kDrawLook + a * 4) * f;
    }
    space_battle_scale_scene(game_, b, f); // +0x1d31, +0x1fd8, AddObjectLines, the shot sprites
    F(kGlobalScale) = F(kGlobalScale) * f;
    F(b + 0xc88) = f * F(b + 0xc88);
    for (uint32_t a = 0; a < 3; a++)
        F(b + 0xc5c + a * 4) = f * F(b + 0xc5c + a * 4);
    Handle group = starmap_->battle_group_object();
    Scene::set_position(group, F(b + 0x1fb4), F(b + 0x1fb8), F(b + 0x1fbc));
    Scene::set_scale(group, F(b + 0x1fd8), F(b + 0x1fd8), F(b + 0x1fd8));
    starmap_->battle_scale(f);
    build_grid_lines();
    for (uint32_t s = 0; s < 5; s++) {
        const uint32_t rec = b + 0x142c + s * 0x38;
        const int n = m.at<int32_t>(rec + 0x10);
        uint32_t p = m.at<uint32_t>(rec);
        for (int i = 0; i < n; i++, p += 0x4c)
            for (uint32_t a : {0u, 4u, 8u, 0x14u, 0x10u})
                F(p + a) = f * F(p + a);
    }
    {
        const int n = m.at<int32_t>(kStarSet + 0x10);
        uint32_t p = m.at<uint32_t>(kStarSet);
        for (int i = 0; i < n; i++, p += 0x4c)
            for (uint32_t a : {0u, 4u, 8u, 0x14u, 0x10u})
                F(p + a) = f * F(p + a);
    }
    for (uint32_t a = 0; a < 4; a++)
        F(b + 0xc6c + a * 4) = F(b + 0xc5c + a * 4);
}

// SpaceBattle_ShiftScene (0x58d4b0)(d): the camera's pivot, the starmap's sprites and
// the galaxy core moved by -d (Starmap::battle_shift), then AddObjectLines and the grid.
void SpaceBattle::shift_scene(const float d[3])
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    for (uint32_t a = 0; a < 3; a++)
        m.at<float>(b + 0xc5c + a * 4) = m.at<float>(b + 0xc5c + a * 4) - d[a];
    starmap_->battle_shift(d);
    space_battle_add_object_lines(game_, b);
    build_grid_lines();
    for (uint32_t a = 0; a < 4; a++)
        m.at<float>(b + 0xc6c + a * 4) = m.at<float>(b + 0xc5c + a * 4);
}

// SpaceBattle_BuildGridLines (0x585d70): the battle's grid in its line buffer (+0xc1c,
// 0x20 bytes a line: two ends of x, y, z, colour): for each of the +0x810 lines along
// y (0x804 apart) and the +0x814 along z (0x808 apart), three lines at the floor's
// height (+0x844) from one side (+0x824 or +0x81c) to the middle and on, the colour
// 0xc0 << 24 | 0x2040 brightening (255 - (255 - 0xc0) x t) toward the middle (t the
// distance from the middle over a quarter of the lines, when at most 1), the outer
// ends black (0). The first line written is the buffer's second: the first is left as
// it was (a bug), and the z lines follow the y lines' last.
void SpaceBattle::build_grid_lines()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    const bool editor = m.at<uint8_t>(kEditorMode) != 0;
    const int alpha0 = editor ? 0x40 : 0xc0;
    const auto bits = [](int a) {
        const uint32_t v = static_cast<uint32_t>(a) << 24 | 0x2040;
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    };
    const float c0 = bits(alpha0);
    const uint32_t buf = m.at<uint32_t>(b + 0xc1c);
    if (!buf)
        return;
    const float s = F(b + 0x1fd8);
    int rec = 1;
    auto put = [&](uint32_t p, float v) { m.at<float>(p) = v; };
    const int nx = m.at<int32_t>(b + 0x810);
    if (nx > 0) {
        const int half = nx / 2;
        const float lo = F(b + 0x824) * s + F(b + 0x1fbc);
        const float floor = F(b + 0x844) * s + F(b + 0x1fb4);
        const float step = F(b + 0x804);
        const float hi = F(b + 0x828) * s + F(b + 0x1fbc);
        int alpha = alpha0;
        for (int i = 0; i < nx; i++) {
            const float t = static_cast<float>(half - std::abs(i - half)) / static_cast<float>(half / 2);
            if (t <= 1.0f)
                alpha = ftol(255.0f - static_cast<float>(255 - alpha) * t);
            const float c = editor ? c0 : bits(alpha);
            const float y = ((static_cast<float>(i) - static_cast<float>(half)) * F(b + 0x804) + step / 2.0f) * s + F(b + 0x1fb8);
            const uint32_t p = buf + static_cast<uint32_t>(i) * 0x60; // floats 8..0x1f: records 1..3
            const float v[24] = {floor, y, lo / 2.0f, c, floor, y, lo, editor ? c : 0.0f,
                                 floor, y, lo / 2.0f, c, floor, y, hi / 2.0f, c,
                                 floor, y, hi / 2.0f, c, floor, y, hi, editor ? c : 0.0f};
            for (uint32_t k = 0; k < 24; k++)
                put(p + 0x20 + k * 4, v[k]);
            rec += 3;
            alpha = alpha0;
        }
    }
    const int nz = m.at<int32_t>(b + 0x814);
    if (nz > 0) {
        const int half = nz / 2;
        const float lo = F(b + 0x81c) * s + F(b + 0x1fb8);
        const float floor = F(b + 0x844) * s + F(b + 0x1fb4);
        const float step = F(b + 0x808);
        const float hi = F(b + 0x820) * s + F(b + 0x1fb8);
        int alpha = alpha0;
        for (int i = 0; i < nz; i++) {
            const float t = static_cast<float>(half - std::abs(i - half)) / static_cast<float>(half / 2);
            if (t <= 1.0f)
                alpha = ftol(255.0f - static_cast<float>(255 - alpha) * t);
            const float c = editor ? c0 : bits(alpha);
            const float z = ((static_cast<float>(i) - static_cast<float>(half)) * F(b + 0x808) + step / 2.0f) * s + F(b + 0x1fbc);
            const uint32_t p = buf + static_cast<uint32_t>(rec) * 0x20 + static_cast<uint32_t>(i) * 0x60;
            const float v[24] = {floor, lo / 2.0f, z, c, floor, lo, z, editor ? c : 0.0f,
                                 floor, lo / 2.0f, z, c, floor, hi / 2.0f, z, c,
                                 floor, hi / 2.0f, z, c, floor, hi, z, editor ? c : 0.0f};
            for (uint32_t k = 0; k < 24; k++)
                put(p + k * 4, v[k]);
            alpha = alpha0;
        }
    }
}

// SpaceBattle_StartCameraGlide (0x58aea0): from the camera as it is (+0x1d90.. the
// turn within one round, the tilt, the distance, the screen centre, the pivot) to the
// goal +0x1f98.. (the turn the shorter way round, the tilt +0x1f9c, the distance
// +0x1fa0, the pivot +0x1fa4..; the screen centre 320), from now (+0x1d9c).
// The focus glide (+0x1ddc): with nothing selected, to the goal's pivot, tilt and
// distance with the turn kept (no wrap); otherwise to the selected objects' centre
// (GetFocusCentre, the distance from their spread), the screen centre 160, the turn
// kept, the first selected object in +0x1dd8.
void SpaceBattle::start_camera_glide()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    F(kGlideSpeed) = 1.0f;
    m.at<uint8_t>(b + 0x1d8e) = 1;
    const double turns = static_cast<double>(F(b + 0xc80) / 6.283f);
    const double fl = std::floor(turns);
    F(b + 0x1d94) = F(b + 0xc84);
    F(b + 0x1d98) = F(b + 0xc88);
    F(b + 0x1da0) = F(b + 0x2010);
    for (uint32_t a = 0; a < 4; a++)
        F(b + 0x1da4 + a * 4) = F(b + 0xc5c + a * 4);
    float from = static_cast<float>((turns - fl) * 6.283);
    F(b + 0x1d90) = from;
    if (m.at<uint8_t>(b + 0x1ddc)) {
        if (m.at<int32_t>(b + 0x15ac) == 0) {
            m.at<int32_t>(b + 0x1dd8) = -1;
            m.at<uint32_t>(b + 0x1564) = 0x43a00000; // 320
            F(b + 0x1558) = from;
            for (uint32_t a = 0; a < 4; a++)
                F(b + 0x1568 + a * 4) = F(b + 0x1fa4 + a * 4);
            F(b + 0x1560) = F(b + 0x1fa0);
            F(b + 0x155c) = F(b + 0x1f9c);
        } else {
            const int n = m.at<int32_t>(b + 0xc28);
            int k = 0;
            while (k < n && !m.at<uint8_t>(m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181))
                k++;
            m.at<int32_t>(b + 0x1dd8) = k;
            float centre[4] = {0, 0, 0, 0}; // (with several, the fourth is the original's stack's)
            get_focus_centre(b, centre, &F(b + 0x1560));
            m.at<uint32_t>(b + 0x1564) = 0x43200000; // 160
            for (uint32_t a = 0; a < 4; a++)
                F(b + 0x1568 + a * 4) = centre[a];
            F(b + 0x1558) = F(b + 0x1d90);
            F(b + 0x155c) = F(b + 0x1f9c);
        }
        rotation_from_euler(F(b + 0x1558), F(b + 0x155c), kHalfPi, &F(b + 0x1578));
        rotation_from_euler(F(b + 0x1d90), F(b + 0x1d94), kHalfPi, &F(b + 0x1db4));
        F(b + 0x1d9c) = static_cast<float>(m.at<int32_t>(b + 0x1de0));
        return;
    }
    for (uint32_t a = 0; a < 4; a++)
        F(b + 0x1568 + a * 4) = F(b + 0x1fa4 + a * 4);
    F(b + 0x155c) = F(b + 0x1f9c);
    F(b + 0x1560) = F(b + 0x1fa0);
    float to = F(b + 0x1f98);
    F(b + 0x1558) = to;
    while (to < 0.0f) {
        to = F(b + 0x1558) + 6.283f;
        F(b + 0x1558) = to;
    }
    while (from < 0.0f) {
        from = F(b + 0x1d90) + 6.283f;
        F(b + 0x1d90) = from;
    }
    const float diff = F(b + 0x1558) - F(b + 0x1d90);
    if (0.0f <= diff) {
        if (3.1415f < diff)
            F(b + 0x1558) = F(b + 0x1558) - 6.283f;
    } else if (diff < -3.1415f) {
        F(b + 0x1558) = F(b + 0x1558) + 6.283f;
    }
    m.at<int32_t>(b + 0x1dd8) = -1;
    m.at<uint32_t>(b + 0x1564) = 0x43a00000; // 320
    rotation_from_euler(F(b + 0x1558), F(b + 0x155c), kHalfPi, &F(b + 0x1578));
    rotation_from_euler(F(b + 0x1d90), F(b + 0x1d94), kHalfPi, &F(b + 0x1db4));
    F(b + 0x1d9c) = static_cast<float>(m.at<int32_t>(b + 0x1de0));
}

// SpaceBattle_StepCameraGlide (0x58a2c0): while gliding (+0x1d8e), t = the time since
// the start / +0x1fe4 x the glide speed / 50, eased (EaseInOutQuad): the turn, tilt and
// screen centre in a line, the distance on a log scale, the pivot with the distance;
// g_SpaceBattle_EnterProgress t (in) or 1 - t (out). At the end: in, the scene scaled
// by 2500; out, the view the battle was left for requested (2 when none).
void SpaceBattle::step_camera_glide()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(b + 0x1d8e))
        return;
    const float t = (static_cast<float>(m.at<int32_t>(b + 0x1de0)) - F(b + 0x1d9c)) /
                    static_cast<float>(m.at<int32_t>(b + 0x1fe4)) * F(kGlideSpeed) / 50.0f;
    // the focus glide follows the focused objects' centre; with none of them selected
    // any more, the focus is left at the end (ToggleFocusCamera)
    bool lost = false;
    if (m.at<int32_t>(b + 0x1dd8) != -1 && !B(b + 0x1d8d) && B(b + 0x1ddc))
        lost = get_focus_centre(b, &F(b + 0x1568), &F(b + 0x1560));
    const auto ease = [](float x) -> float { // EaseInOutQuad
        if (1.0f < x)
            return 1.0f;
        if (x < 0.5f)
            return x * x + x * x;
        const float y = (1.0f - x) * (1.0f - x);
        return 1.0f - (y + y);
    };
    const float p = ease(t);
    F(kGlideProgress) = p;
    float turn;
    if (!B(b + 0x1d8d)) {
        if (B(b + 0x1ddc))
            turn = t < 1.0f ? t * t : (t + t) - 1.0f; // Ease_QuadThenLinear
        else
            turn = (F(b + 0x1558) - F(b + 0x1d90)) * p;
    } else {
        turn = (F(b + 0x1558) - F(b + 0x1d90)) * ease(t);
    }
    F(b + 0xc80) = turn + F(b + 0x1d90);
    F(b + 0xc84) = (F(b + 0x155c) - F(b + 0x1d94)) * p + F(b + 0x1d94);
    F(b + 0x2010) = (F(b + 0x1564) - F(b + 0x1da0)) * p + F(b + 0x1da0);
    const float ratio = F(b + 0x1d98) / F(b + 0x1560);
    float k = p;
    const float lg = static_cast<float>(std::log(static_cast<double>(ratio)));
    F(b + 0xc88) = static_cast<float>(static_cast<double>(F(b + 0x1d98)) / std::exp(static_cast<double>(lg * p)));
    if (0.1 < std::fabs(static_cast<double>(lg)))
        k = 1.0f - (F(b + 0x1560) - F(b + 0xc88)) / (F(b + 0x1560) - F(b + 0x1d98));
    F(b + 0xc5c) = (F(b + 0x1568) - F(b + 0x1da4)) * k + F(b + 0x1da4);
    F(b + 0xc60) = (F(b + 0x156c) - F(b + 0x1da8)) * k + F(b + 0x1da8);
    F(b + 0xc64) = (F(b + 0x1570) - F(b + 0x1dac)) * k + F(b + 0x1dac);
    if (B(b + 0x2009))
        F(kEnterProgress) = p;
    if (B(b + 0x2008))
        F(kEnterProgress) = 1.0f - p;
    if (F(kEnterProgress) == 0.0f)
        F(kEnterProgress) = 0.001f;
    if (1.0f <= p) {
        if (!B(b + 0x1d8d)) {
            if (!B(b + 0x1ddc))
                B(b + 0x1d8e) = 0;
            B(b + 0x1d8c) = 1;
        } else {
            B(b + 0x1d8e) = 0;
            B(b + 0x1d8c) = 1;
            B(b + 0x200b) = 0;
        }
        const int queued = m.at<int32_t>(kQueuedView);
        if (B(b + 0x2008)) {
            B(b + 0x1d8e) = 0;
            m.at<int32_t>(kRequested) = queued == 0 ? 2 : queued;
            F(kEnterProgress) = 0.001f;
        }
        if (B(b + 0x2009)) {
            scale_scene(2500.0f);
            B(b + 0x2009) = 0;
            F(kEnterProgress) = 1.0f;
        }
        if (m.at<int32_t>(kSpeedLocked) != 0) {
            m.at<int32_t>(kSpeedLocked) = 0;
            m.at<uint8_t>(kLockOptions) = m.at<uint8_t>(kSavedLock13);
        }
    }
    if (B(b + 0x200b)) {
        // the panel's glide: its fade (+0x200c), the eased value (1 - it when leaving
        // the focus) once the panels have faded, else the panels' fade; the panel
        // itself (UI_DrawPanel) with the panels
        float fade = F(kPanelFade);
        if (F(kPanelFade) < 0.0f || 1.0f < F(kPanelFade)) {
            fade = p;
            if (B(b + 0x1d8d))
                fade = 1.0f - p;
        }
        F(b + 0x200c) = fade;
    }
    for (uint32_t a = 0; a < 4; a++)
        F(b + 0xc6c + a * 4) = F(b + 0xc5c + a * 4);
    if (lost)
        toggle_focus_camera(b);
}

// SpaceBattle_GetFocusCentre (0x58aba0)(out centre, out distance), thiscall on the
// battle: over the focus list (+0x2bdc, count +0x2dbc): with several, their mean place
// and 2.5 x the farthest one's distance from it; with one, its place (and +0x50) and
// its size (+0x214's +0x10) x 3072; with none, the origin and 40. True when none of
// them is still alive and selected.
bool SpaceBattle::get_focus_centre(uint32_t b, float* centre, float* distance)
{
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int n = m.at<int32_t>(b + 0x2dbc);
    const uint32_t objs = m.at<uint32_t>(b + 0xc20);
    const auto obj = [&](int i) {
        return objs + static_cast<uint32_t>(m.at<int32_t>(b + 0x2bdc + static_cast<uint32_t>(i) * 4)) * 600;
    };
    bool lost = true;
    if (1 < n) {
        float sx = 0, sy = 0, sz = 0;
        std::vector<float> places(static_cast<std::size_t>(n) * 3);
        for (int i = 0; i < n; i++) {
            const uint32_t p = obj(i);
            sx += F(p + 0x44);
            sy += F(p + 0x48);
            sz += F(p + 0x4c);
            for (uint32_t a = 0; a < 3; a++)
                places[static_cast<std::size_t>(i) * 3 + a] = F(p + 0x44 + a * 4);
            if (m.at<uint8_t>(p) && m.at<uint8_t>(p + 0x181))
                lost = false;
        }
        const float cnt = static_cast<float>(n);
        centre[0] = sx / cnt;
        centre[1] = sy / cnt;
        centre[2] = sz / cnt;
        float far = 0;
        for (int i = 0; i < n; i++) {
            const float* q = &places[static_cast<std::size_t>(i) * 3];
            const float dx = centre[0] - q[0], dy = centre[1] - q[1], dz = centre[2] - q[2];
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz); // Vector3Distance
            if (far < d)
                far = d;
        }
        *distance = far * 2.5f;
        return lost;
    }
    if (n == 1) {
        const uint32_t p = obj(0);
        for (uint32_t a = 0; a < 4; a++)
            centre[a] = F(p + 0x44 + a * 4);
        if (m.at<uint8_t>(p) && m.at<uint8_t>(p + 0x181))
            lost = false;
        *distance = F(m.at<uint32_t>(p + 0x214) + 0x10) * 3072.0f;
        return lost;
    }
    centre[0] = centre[1] = centre[2] = 0.0f;
    *distance = 40.0f;
    return true;
}

// SpaceBattle_UpdateCamera (0x5815f0): the camera (the eye at distance +0xc88 from the
// pivot +0xc5c, turned by +0xc80 and tilted by +0xc84) into g_SpaceBattle_CamEye/
// CamLook, and the draw camera following it (0.85 of the way left each tick; snapped
// once after setup, or while gliding). The shot camera (C): the eye on the first live
// shot, glided to, then held on it.
void SpaceBattle::update_camera()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(b + 0x1fe8))
        return;
    if (m.at<int32_t>(kShotCam) != 0 && B(b + 0x1d8e))
        m.at<int32_t>(kShotCam) = 0;
    if (F(b + 0xc84) < -1.56075f)
        m.at<uint32_t>(b + 0xc84) = 0xbfc7c6a8;
    // g_View_*: the camera's view globals (the port's are the scene's, set at the draw)
    float r[9];
    rotation_from_euler(F(b + 0xc84), -F(b + 0xc80), kHalfPi, r);
    const float off = F(b + 0xc88);
    for (uint32_t a = 0; a < 4; a++)
        F(kCamLook + a * 4) = F(b + 0xc5c + a * 4);
    F(kCamEye) = r[0] * 0.0f + r[1] * 0.0f + r[2] * off + F(b + 0xc5c);
    F(kCamEye + 4) = r[3] * 0.0f + r[4] * 0.0f + r[5] * off + F(b + 0xc60);
    F(kCamEye + 8) = r[6] * 0.0f + r[7] * 0.0f + r[8] * off + F(b + 0xc64);
    if (m.at<int32_t>(kShotCam) == 0) {
        B(kShotCamLocked) = 0;
        m.at<int32_t>(kShotCamHidden) = -1;
    } else {
        // the shot camera: the eye on the first live shot (+0xc24, 0xa8 each, count
        // +0xc2c), looking along its heading (+0x40) x 10; the shot hidden once the
        // camera has reached it (g_Render_NearZ 1: the draw sets its own)
        const int n = m.at<int32_t>(b + 0xc2c);
        if (n != 0) {
            int k = 0;
            while (k < n && !B(m.at<uint32_t>(b + 0xc24) + static_cast<uint32_t>(k) * 0xa8))
                k++;
            if (k < n) {
                if (m.at<int32_t>(kShotCamShot) == k) {
                    if (B(kShotCamLocked))
                        m.at<int32_t>(kShotCamHidden) = k;
                } else {
                    B(kShotCamLocked) = 0;
                    m.at<int32_t>(kShotCamHidden) = -1;
                    m.at<int32_t>(kShotCamShot) = k;
                }
                const uint32_t s = m.at<uint32_t>(b + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
                for (uint32_t a = 0; a < 3; a++) {
                    F(kCamEye + a * 4) = F(s + 4 + a * 4);
                    F(kCamLook + a * 4) = F(s + 0x40 + a * 4) * 10.0f + F(kCamEye + a * 4);
                }
            }
        }
    }
    if (B(kCamSnap)) {
        for (uint32_t a = 0; a < 3; a++) {
            F(kDrawEye + a * 4) = F(kCamEye + a * 4);
            F(kDrawLook + a * 4) = F(kCamLook + a * 4);
        }
        F(kDrawLook + 12) = F(b + 0xc68);
        F(kDrawEye + 12) = F(kCamEye + 12);
        B(kCamSnap) = 0;
        return;
    }
    if (m.at<int32_t>(kShotCam) != 0) {
        if (B(kShotCamLocked)) {
            for (uint32_t a = 0; a < 3; a++) {
                F(kDrawLook + a * 4) = F(kCamLook + a * 4);
                F(kDrawEye + a * 4) = F(kCamEye + a * 4);
            }
            F(kCamLook + 12) = F(b + 0xc68);
            return;
        }
        const float dx = F(kDrawEye) - F(kCamEye), dy = F(kDrawEye + 4) - F(kCamEye + 4), dz = F(kDrawEye + 8) - F(kCamEye + 8);
        if (std::sqrt(dx * dx + dy * dy + dz * dz) < 1.0f) { // Vector3Distance
            for (uint32_t a = 0; a < 3; a++) {
                F(kDrawLook + a * 4) = F(kCamLook + a * 4);
                F(kDrawEye + a * 4) = F(kCamEye + a * 4);
            }
            B(kShotCamLocked) = 1;
            return;
        }
    }
    if (!B(kShotCamLocked) && !B(b + 0x1d8e)) {
        for (uint32_t a = 0; a < 3; a++) {
            F(kDrawEye + a * 4) = (F(kDrawEye + a * 4) - F(kCamEye + a * 4)) * 0.85f + F(kCamEye + a * 4);
            F(kDrawLook + a * 4) = (F(kDrawLook + a * 4) - F(kCamLook + a * 4)) * 0.85f + F(kCamLook + a * 4);
        }
        return;
    }
    for (uint32_t a = 0; a < 3; a++) {
        F(kDrawEye + a * 4) = F(kCamEye + a * 4);
        F(kDrawLook + a * 4) = F(kCamLook + a * 4);
    }
}

// SpaceBattle_UpdateWeaponButtons (0x582b00), each frame: each of the ten buttons
// (+0x24b8, 0x94 apart) slid in by its fade (+0x28, 0..50, eased), its clock at the
// weapons' reload (+0x2aa8 / 10 x 1.65); out of the formation's choice: the "no" sign by
// the button's kind (+0x2af8: 3 three quarters, 6 half, 7 hidden), the button and its
// UI element shown or disabled, the chosen weapon's button blinking (weapon cursor);
// in it, the element disabled, the chosen formation's clock at 0 and the others' at 32.
// Button 9 (retreat) has neither clock nor sign.
void SpaceBattle::update_weapon_buttons()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto ease = [](float x) -> float { // EaseInOutQuad
        if (1.0f < x)
            return 1.0f;
        if (x < 0.5f)
            return x * x + x * x;
        const float y = (1.0f - x) * (1.0f - x);
        return 1.0f - (y + y);
    };
    const float W1 = static_cast<float>(scene_.dev().width() - 1);
    for (int i = 0; i < 10; i++) {
        const auto& h = buttons_[static_cast<std::size_t>(i)];
        if (!h[0])
            return;
        const uint32_t btn = b + 0x24b8 + static_cast<uint32_t>(i) * 0x94;
        const float e = ease(1.0f - static_cast<float>(I(btn + 0x28)) / 50.0f);
        const float slide = (1.0f - e) * 50.0f;
        const float x = (slide * 150.0f) / 50.0f + 150.0f;
        const float y = static_cast<float>(i * 0x2a - 200);
        F(btn + 0x18) = x;
        F(btn + 0x1c) = i == 9 ? y + 15.0f : y;
        const float z = -200.0f - (slide * 400.0f) / 50.0f;
        F(btn + 0x20) = z;
        for (const Handle& o : h)
            Scene::set_position(o, (F(btn + 0x18) + 320.0f) - (F(b + 0x2010) * 639.0f) / W1, F(btn + 0x1c), F(btn + 0x20));
        Scene::set_anim_frame(h[1], (static_cast<float>(I(b + 0x2aa8 + static_cast<uint32_t>(i) * 4)) / 10.0f) * 1.65f);
        Scene::set_hidden(h[1], false);
        Scene::set_transparency(h[1], 0.0f);
        const int element = I(b + 0x1ed4) + i;
        const int ex = ftol(static_cast<double>(F(btn + 0x18) - 20.0f + 320.0f));
        const int ey = ftol(static_cast<double>(F(btn + 0x1c) - 20.0f + 250.0f));
        if (!m.at<uint8_t>(b + 0x2dd5)) {
            const int kind = I(b + 11000 + static_cast<uint32_t>(i) * 4);
            bool sign = false;
            if (kind == 3) {
                Scene::set_transparency(h[2], 0.75f);
                Scene::set_hidden(h[2], false);
                sign = true;
            } else if (kind == 6) {
                Scene::set_transparency(h[2], 0.5f);
                Scene::set_hidden(h[2], false);
                sign = true;
            } else if (kind == 7) {
                Scene::set_hidden(h[2], true);
            }
            I(b + 0x1f6c) = kind;
            if (I(btn + 0x28) == 0) {
                Scene::set_hidden(h[0], true);
                Scene::set_hidden(h[1], true);
                show_ui_element(game_, element); // (disables it)
            } else {
                Scene::set_hidden(h[0], false);
                update_ui_element_position(game_, element, ex, ey, -1, -1);
                hide_ui_element(game_, element); // (enables it)
            }
            if (I(kCursorModeSB) == 4 && I(b + 0x1f8c) != -1 && I(b + 0x1f8c) == i) {
                if (I(0xad256c) % 0x32 <= 0x19) { // g_SpaceBattle_BlinkCounter
                    Scene::set_hidden(h[0], false);
                    if (!sign)
                        Scene::set_hidden(h[2], false);
                } else {
                    Scene::set_hidden(h[0], true);
                    if (sign)
                        Scene::set_hidden(h[2], true);
                }
            }
            if (i == 9) {
                Scene::set_hidden(h[1], true);
                Scene::set_hidden(h[2], true);
            }
        } else {
            hide_ui_element(game_, element);
            update_ui_element_position(game_, element, ex, ey, -1, -1);
            Scene::set_hidden(h[2], true);
            Scene::set_anim_frame(h[1], i == I(b + 0x2dd8) ? 0.0f : 32.0f);
        }
    }
}

// SpaceBattle_StartLeaving (0x58d690): the scene scaled back to the starmap's
// (0.0004), the end flag (+0x2008), the glide back to the starmap's camera
// (+0x1ffc.., +0x1fec..), the view kept at the battle while it glides.
void SpaceBattle::start_leaving()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    scale_scene(0.0004f); // 0x39d1b717
    B(b + 0x2008) = 1;
    m.at<int32_t>(b + 0x1fe4) = 0x50;
    F(b + 0x1f98) = F(b + 0x1ffc);
    F(b + 0x1f9c) = F(b + 0x2000);
    F(b + 0x1fa0) = F(b + 0x2004);
    F(b + 0x1fa4) = F(b + 0x1fec);
    F(b + 0x1fa8) = F(b + 0x1ff0);
    F(b + 0x1fac) = F(b + 0x1ff4);
    B(b + 0x1ddc) = 0;
    start_camera_glide();
    B(b + 0x1d8d) = 0;
    B(b + 0x1d8c) = 0;
    if (m.at<int32_t>(kView) == 0xd)
        F(kGlideSpeed) = 5.0f;
    m.at<int32_t>(kView) = 0xb;
    B(kAnim) = 0;
    B(kPending) = 0;
    if (m.at<int32_t>(kSpeedLocked) == 0) {
        m.at<int32_t>(kSpeedLocked) = 1;
        lock_all(m);
    }
    if (F(kPanelFade) < 0.0f || 1.0f < F(kPanelFade))
        F(kPanelFade) = F(b + 0x200c);
}

// SpaceBattle_LeaveView (0x56a1b0): the first call starts the glide out and pauses;
// the second, once it is over, frees the scene and, for a battle that has ended
// (+0x200a), finishes it (the core's space_battle_finish) and gives the screens back.
void SpaceBattle::leave()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    // Tutorial_SignalEvent(0x20): not ported
    const int view = I(kView);
    if (!B(b + 0x2008)) {
        start_leaving();
        I(kSpeedLocked) = 1;
        I(kQueuedView) = view != 2 ? view : 0;
        set_game_paused(game_, true, false);
        return;
    }
    free_scene();
    if (I(kView) != 2) {
        if (I(kView) == 0xd) {
            // the starmap's picture for the planet screen (StarmapUI_Draw and
            // UI_CaptureScreenToImage(2)): not taken
            m.at<uint8_t>(0xad2bb0) = 0; // g_Starmap_DrawingForCapture
            m.at<uint8_t>(0x99c580) = 0; // g_UI_TransitionActive
            if (I(kView) == 0xd)
                B(0x96e464) = 1; // g_Planet_IsUnderInvasion
        } else {
            I(kQueuedView) = I(kView);
            I(kView) = 2;
            B(kAnim) = 1;
        }
    }
    if (B(b + 0x200a)) {
        if (B(0x99c582))
            throw std::logic_error("SpaceBattle_LeaveView: a network game's end (message 0x44d) is not ported");
        space_battle_finish(game_, b);
        for (uint32_t i = 0; i < 20; i++)
            B(kScreenLocked + i) = B(kSavedLocks + i);
        B(kOverlayFlag) = 0;
        I(kSpeedLocked) = 0;
        return; // RegisterGameSound(BigBlast1): not ported
    }
    I(kSpeedLocked) = 1;
    set_game_paused(game_, true, false);
}

// SpaceBattle_TwinkleStars (0x56dd80): the tables once (a speed, a base brightness and
// a sine per star), then each star's alpha: 255 - (255 - (base + sine[clock x speed %
// 360])) x (1 - g_Starmap_ZoomOutLevel), its colour 0x646464.
void SpaceBattle::twinkle_stars()
{
    Memory& m = game_.mem;
    const int clock = ftol(m.at<float>(0xb821f8) / 10.0f); // g_Starmap_AnimClock
    if (m.at<int32_t>(0x707e48) != 0) {                   // g_SpaceBattle_TwinkleTablesPending
        m.at<int32_t>(0x707e48) = 0;
        for (int i = 0; i < 1000; i++) {
            const double s = std::sin(static_cast<double>(static_cast<float>(i) * 82.0f));
            m.at<float>(0xad153c + static_cast<uint32_t>(i) * 4) =
                static_cast<float>((((s / 3.0 + 1.0) / 4.0) * 180.0) / 3.1415);
        }
        for (int i = 0; i < 1000; i++)
            m.at<int32_t>(0xabd608 + static_cast<uint32_t>(i) * 4) =
                ftol(std::sin(static_cast<double>(static_cast<float>(i) * 415.0f)) * 30.0 + 120.0);
        for (int i = 0; i < 360; i++)
            m.at<int32_t>(0xabe600 + static_cast<uint32_t>(i) * 4) =
                ftol(std::sin(static_cast<double>(static_cast<float>(i)) / 180.0 * 3.141592) * 90.0);
    }
    const int n = m.at<int32_t>(kStarSet + 0x10);
    const float keep = 1.0f - m.at<float>(0x70bcbc); // g_Starmap_ZoomOutLevel
    uint32_t p = m.at<uint32_t>(kStarSet);
    for (int i = 0; i < n; i++, p += 0x4c) {
        const int a = ftol(static_cast<float>(i + clock) * m.at<float>(0xad153c + static_cast<uint32_t>(i) * 4));
        const int v = m.at<int32_t>(0xabe600 + static_cast<uint32_t>(a % 0x168) * 4) + m.at<int32_t>(0xabd608 + static_cast<uint32_t>(i) * 4);
        const uint32_t c = static_cast<uint32_t>(ftol(255.0f - (255.0f - static_cast<float>(v)) * keep)) << 24 | 0x646464;
        m.at<uint32_t>(p + 0xc) = c;
        m.at<uint32_t>(p + 0x48) = c;
    }
}

// SpaceBattle_Draw (0x582ee0). SpaceBattleUI_Draw calls it for each of the ten
// battles, and only the one with a scene (+0x1f7c, the one shown) draws: here that one.
void SpaceBattle::draw()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(kView) != 0xb)
        return;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(b + 0x1f7c) || !built_)
        return;
    update_selection_model();
    switch (I(kCursorModeSB)) { // g_Mouse_CursorShape (the shapes themselves: not drawn)
    case 0:
        I(0xa08920) = 1;
        break;
    case 2:
        I(0xa08920) = 5;
        break;
    case 3:
        I(0xa08920) = 7;
        break;
    case 4:
        I(0xa08920) = 6;
        break;
    default:
        break;
    }
    step_camera_glide();
    starmap_->battle_update_scene(F(b + 0xc88)); // SpaceBattle_UpdateStarmapScene
    twinkle_stars();
    const int32_t now = I(kTickCount);
    const int32_t delta = now - I(b + 0x1de4);
    I(b + 0x1de0) = now;
    I(b + 0x1de4) = now;
    I(b + 0x1de8) = delta;
    F(b + 0x1dec) = static_cast<float>(delta) / 3000.0f;
    retreat_confirm_input();
    update_weapon_buttons();
    update_marker_fades(b, delta);
    I(b + 0x1d58) += delta;
    I(b + 0x1d5c) += delta;
    scene_.half_w = F(b + 0x2010); // g_ScreenWidthHalf
    // SetObjectProperties2(+0x1be0, the line buffer, its count)
    if (lines_) {
        lines_->lines = m.at<uint32_t>(b + 0xc1c);
        lines_->line_count = I(b + 0x1a84);
    }
    // the objects' models where the simulation put them (the original places them as
    // it steps: SpaceBattle_PlaceObjectModel's scene part)
    for (int k = 0; k < I(b + 0xc28) && k < static_cast<int>(objects_.size()); k++)
        place_object_model(k);
    update_height_marker(b);
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    if (B(b + 0x1fe8)) {
        B(b + 0x1fe8) = 0;
        update_camera();
        B(b + 0x1fe8) = 1;
    }
    float eye[3] = {F(kDrawEye), F(kDrawEye + 4), F(kDrawEye + 8)};
    float look[3] = {F(kDrawLook), F(kDrawLook + 4), F(kDrawLook + 8)};
    if (B(b + 0x1d8e)) {
        float r[9];
        rotation_from_euler(F(b + 0xc84), -F(b + 0xc80), kHalfPi, r);
        for (uint32_t a = 0; a < 3; a++)
            look[a] = F(b + 0xc5c + a * 4);
        const float d = F(b + 0xc88);
        eye[0] = r[2] * d + look[0];
        eye[1] = r[5] * d + look[1];
        eye[2] = r[8] * d + look[2];
    } else if (m.at<int32_t>(kShotCam) != 0 && -1 < m.at<int32_t>(kShotCamHidden) && B(kShotCamLocked)) {
        // the shot camera, on the shot it reached: its place and heading as they are now
        const uint32_t s = m.at<uint32_t>(b + 0xc24) + static_cast<uint32_t>(m.at<int32_t>(kShotCamHidden)) * 0xa8;
        for (uint32_t a = 0; a < 3; a++) {
            eye[a] = F(s + 4 + a * 4);
            look[a] = F(s + 0x40 + a * 4) * 10.0f + eye[a];
        }
    }
    const float dx = eye[0] - look[0], dy = eye[1] - look[1], dz = eye[2] - look[2];
    scene_.near_z = std::sqrt(dx * dx + dy * dy + dz * dz) / 6.0f; // g_Render_NearZ
    for (int a = 0; a < 3; a++) {
        scene_.pivot[a] = look[a];
        scene_.offset[a] = eye[a];
    }
    scene_.render(true); // Scene_Render(-1, 0, 0, 0, 1): the look-at camera
    // the shots' sounds (Shot_UpdateSound): no sound yet
    handle_mouse(b); // SpaceBattle_HandleMouse
    if (B(b + 0x1fe8)) {
        // the first frame: the glide in, to a distance of 2.5 x the farthest object
        // (200 without one) at the tilt -0.8
        I(b + 0x1fe4) = 0x50;
        m.at<uint32_t>(b + 0x1f9c) = 0xbf4ccccd;
        float r = 0.0f;
        if (I(b + 0xc28) == 0) {
            r = 200.0f;
        } else {
            for (int k = 0; k < I(b + 0xc28); k++) {
                const uint32_t o = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
                if (B(o) && !B(o + 0x1d4)) {
                    const float x = F(o + 0x44), y = F(o + 0x48), z = F(o + 0x4c);
                    const float l = std::sqrt(x * x + y * y + z * z); // Vector3Distance from 0
                    if (r < l)
                        r = l;
                }
            }
            r = r != 0.0f ? r * 2.5f : 200.0f;
        }
        F(b + 0x1fa4) = 0;
        F(b + 0x1fa8) = 0;
        F(b + 0x1fac) = 0;
        B(b + 0x1ddc) = 0;
        F(b + 0x1fa0) = r * F(b + 0x1fd8);
        start_camera_glide();
        B(b + 0x1d8d) = 0;
        B(b + 0x1d8c) = 0;
        B(b + 0x1fe8) = 0;
        B(b + 0x2009) = 1;
        const int q = ftol(static_cast<double>(F(b + 0x1f98)) / 1.57075 + 0.5);
        F(kGlideSpeed) = 5.0f;
        F(b + 0xc7c) = static_cast<float>(static_cast<double>(q) * 1.57075);
        if (I(kViewBefore) != 0xd)
            F(kGlideSpeed) = 1.0f;
        I(kSpeedLocked) = 1;
        lock_all(m);
        I(0xabe5f8) = now; // g_SpaceBattleTimestamp
    }
    // the texts: the player's empire retreating (+0x2de0), the enemy's (+0x2de1), the
    // formation's choice (+0x2dd5, faded with its button), all as bright as the glide
    int32_t& intensity = I(0x6ca1f0); // g_ColorIntensityMultiplier
    const int32_t saved = intensity;
    intensity = ftol(F(kEnterProgress) * 100.0f);
    int y = 0x1e;
    if (B(b + 0x2de0)) {
        text_.draw(game_.text.get(0xb, 1, 2).c_str(), 200, 0x1e, 0x46, 2, 6, 2);
        y = 0x28;
    }
    if (B(b + 0x2de1)) {
        text_.draw(game_.text.get(0xb, 1, 3).c_str(), 200, y, 0x46, 2, 6, 2);
        y += 10;
    }
    if (B(b + 0x2dd5)) {
        intensity = (intensity * ((I(b + 0x24e0) * 100) / 0x32)) / 100;
        text_.draw(game_.text.get(0xb, 1, 4).c_str(), 200, y, 0x46, 2, 6, 2);
    }
    // (a network game's names line: not reached)
    intensity = saved;
    if (B(0xabe5fc)) // g_SpaceBattle_RetreatConfirmOpen
        draw_retreat_confirm();
}

// SpaceBattleUI_TickIfShown / SpaceBattleUI_Tick (0x581a40)
void SpaceBattle::tick()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(kView) != 0xb)
        return;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(b + 0x1f7c) && built_) {
        I(0xad2578) += 1; // g_CombatTickCount
        if (!B(b + 0x1fe8) && !B(b + 0x2009)) {
            int32_t& ramp = I(0xad255c); // g_SpaceBattle_LineOverlayRamp
            if (!B(b + 0x2008)) {
                if (100 < ++ramp)
                    ramp = 100;
            } else if (--ramp < 0) {
                ramp = 0;
            }
        }
        F(0xb821f8) = F(0xb821f8) + 1.0f; // g_Starmap_AnimClock
        I(0xad256c) += 1;                 // g_SpaceBattle_BlinkCounter
        // Starmap_UpdateWormholeEffects, UIPanelSet_Update: not ported
        if (!B(b + 0x1d8e)) {
            // the camera's moves (+0x1df0 zoom, +0x1df4 turn, +0x1df8 tilt: the keys'
            // and mouse's, not ported), kept over the battle's grid
            float v = F(b + 0xc88) - (F(b + 0xc88) / 25.0f) * F(b + 0x1df0);
            F(b + 0xc88) = v;
            if (v < 5.0f)
                F(b + 0xc88) = 5.0f;
            if (F(b + 0x1df0) < 0.0f && 400.0f < F(b + 0xc88))
                F(b + 0xc88) = 400.0f;
            float w = F(b + 0x804) + F(b + 0x804);
            if (F(b + 0xc60) < w + F(b + 0x81c))
                F(b + 0xc60) = w + F(b + 0x81c);
            if (F(b + 0x820) - w < F(b + 0xc60))
                F(b + 0xc60) = F(b + 0x820) - w;
            w = F(b + 0x808) + F(b + 0x808);
            if (F(b + 0xc64) < w + F(b + 0x824))
                F(b + 0xc64) = w + F(b + 0x824);
            if (F(b + 0x828) - w < F(b + 0xc64))
                F(b + 0xc64) = F(b + 0x828) - w;
            w = F(b + 0x80c) + F(b + 0x80c);
            if (F(b + 0xc5c) < w + F(b + 0x82c))
                F(b + 0xc5c) = w + F(b + 0x82c);
            if (F(b + 0x830) - w < F(b + 0xc5c))
                F(b + 0xc5c) = F(b + 0x830) - w;
            float d[3] = {F(b + 0xc6c) - F(b + 0xc5c), F(b + 0xc70) - F(b + 0xc60), F(b + 0xc74) - F(b + 0xc64)};
            if (0.01 <= std::fabs(static_cast<double>(d[0])) || 0.01 <= std::fabs(static_cast<double>(d[1])) ||
                0.01 <= std::fabs(static_cast<double>(d[2]))) {
                for (float& c : d)
                    c = c / 4.0f;
                const float mag = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); // of the quarter
                if (1.5f < mag / 4.0f) {
                    const float s = 1.5f / (mag / 4.0f);
                    for (float& c : d)
                        c = s * c;
                }
                for (uint32_t a = 0; a < 3; a++)
                    F(b + 0xc5c + a * 4) = d[a] + F(b + 0xc5c + a * 4);
            } else {
                for (uint32_t a = 0; a < 3; a++)
                    F(b + 0xc5c + a * 4) = F(b + 0xc6c + a * 4);
            }
            F(b + 0xc80) = F(b + 0x1df4) / 60.0f + F(b + 0xc80);
            const float tilt = F(b + 0x1df8) / 250.0f + F(b + 0xc84);
            F(b + 0xc84) = tilt;
            if (tilt < -1.56075f)
                m.at<uint32_t>(b + 0xc84) = 0xbfc7c6a8;
            if (-0.2f < F(b + 0xc84))
                m.at<uint32_t>(b + 0xc84) = 0xbe4ccccd;
        }
        // the camera pad's glow (g_CameraPad_*): the pad is not ported
        if (--I(b + 0x2050) < 0) {
            space_battle_update_status(game_, b); // SpaceBattle_UpdateStatus
            update_status_panel(b);
            I(b + 0x2050) = 5;
        }
        if (!B(b + 0x1fe8) && !B(b + 0x2009)) {
            // the ten buttons' fades (+0x24b8 + i x 0x94: +0x2c shown, +0x28 0..50)
            for (int i = 0; i < 10; i++) {
                const uint8_t formations_closing = B(b + 0x2dd6);
                const uint32_t btn = b + 0x24b8 + static_cast<uint32_t>(i) * 0x94;
                int32_t& shown = I(btn + 0x2c);
                if (i == 9) {
                    if (!formations_closing && (B(b + 0x2dd5) ||
                                                (B(b + 0x68 + static_cast<uint32_t>(I(b + 0xc3c)) * 0x6c) && I(0xba1430) == 0)))
                        shown = 1;
                    else
                        shown = 0;
                } else {
                    if (formations_closing || (!B(b + 0x2dd5) && (I(b + 0x2a80 + static_cast<uint32_t>(i) * 4) == 0 ||
                                                                  I(b + 0x204c) == 0 || I(b + 0x203c) == 0)))
                        shown = 0;
                    else
                        shown = 1;
                }
                if (B(b + 0x2008))
                    shown = 0;
                int32_t& fade = I(btn + 0x28);
                fade = shown == 0 ? fade - 1 : fade + 1;
                if (0x32 < fade)
                    fade = 0x32;
                if (fade < 0) {
                    fade = 0;
                    if (formations_closing) {
                        B(b + 0x2dd6) = 0;
                        B(b + 0x2dd5) = 0;
                        // the buttons' textures and texts back (SetUIElementText): not ported
                    }
                }
                // (+0x2dd5: the buttons' texts the formations' names: not ported)
            }
            if (I(b + 0x2dd8) != I(b + 0x2ddc)) {
                char name[32];
                std::snprintf(name, sizeof name, "felallas%d", I(b + 0x2dd8) + 1);
                space_battle_apply_formation(game_, b, name);
                I(b + 0x2ddc) = I(b + 0x2dd8);
            }
        }
        F(0xb776a0) = F(0xb776a0) + 0.0002f; // g_Starmap_SlowClock
        I(0xabebc0) += 1;                   // g_SpaceBattle_FrameCount_NeverRead
        update_camera();
        float& fade = F(kPanelFade);
        if (0.0f <= fade && fade <= 1.0f) {
            fade = fade - 0.02f;
            if (fade < 0.0f)
                fade = 0.0f;
        }
    }
    // the speech cooldown (g_SpaceBattleSpeech): the speech is not ported
    if (++I(0xad2580) > 10)
        I(0xad2580) = 0;
    if (0 < I(0xad3848)) // g_Starmap_OrderMessageTimer
        I(0xad3848) -= 1;
}

} // namespace ig2::ui
