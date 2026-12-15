// The spies screen's scene (the background, the carousel of the agents' faces, the
// status icons, the face circle) and its drawing (SpyUI_InitializeScene, UpdateScene,
// UpdateAgentCarousel, TurnCarouselToSelected, Draw, DrawReports and the names,
// DrawInfo, DrawActionMenu).
#include "ui/spies.h"

#include "ui/assets.h"
#include "ui/draw2d.h"
#include "ui/spies_globals.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

using namespace spies;

namespace {

void set_viewport(Memory& m, int l, int r, int t, int b)
{
    m.at<int32_t>(kVpLeft) = l;
    m.at<int32_t>(kVpRight) = r;
    m.at<int32_t>(kVpTop) = t;
    m.at<int32_t>(kVpBottom) = b;
    m.at<int32_t>(kVpWidth) = r - l + 1;
    m.at<int32_t>(kVpHeight) = b - t + 1;
}

int add_ambient(Scene& scene, Handle h, uint32_t colour) // Light_AddAmbient: a free slot or a new one
{
    if (!h)
        return -1;
    for (std::size_t i = 0; i < h->lights.size(); i++)
        if (h->lights[i].type == -1) {
            h->lights[i] = Light{};
            h->lights[i].type = 0;
            h->lights[i].colour = colour;
            return static_cast<int>(i);
        }
    return scene.add_light(h, 0, colour, nullptr);
}

float clamp_t(float t) // the screen's transparency clamp
{
    if (t < 0.0001f)
        t = 1e-06f;
    if (0.9f < t)
        t = 0.9999999f;
    return t;
}

template <typename... A> std::string fmt(const std::string& f, A... a) // sprintf
{
    char buf[0x200];
    std::snprintf(buf, sizeof buf, f.c_str(), a...);
    return buf;
}

constexpr float kTwoPi = 6.283f;

} // namespace

// ---- the overlays ----

void Spies::remove_overlay_objects()
{
    // UI_CleanupGlobalObjects1 / 2, and the screen's callback objects
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(reports_object_);
    Scene::unregister(scene_object_);
    Scene::unregister(action_menu_object_);
}

void Spies::remove_place_lights()
{
    // Light_Remove of the lights on the selected agent's place
    Memory& m = game_.mem;
    for (int k = 0; k < kPlaces; k++) {
        if (!m.at<uint8_t>(kPlaceLightOn + place(k)))
            continue;
        const Handle h = Scene::sub_object(bg2a_, k);
        const int l = place_light_[k];
        if (h && l >= 0 && l < static_cast<int>(h->lights.size()))
            h->lights[static_cast<std::size_t>(l)].type = -1;
        place_light_[k] = -1;
        m.at<uint8_t>(kPlaceLightOn + place(k)) = 0;
    }
}

void Spies::place_screen_pos(Handle h)
{
    // GetObjectProperties (the drawn position, x 1024), WorldToScreen, both coordinates
    // over the width (the original's)
    Memory& m = game_.mem;
    float* p = &m.at<float>(kPlacePosX);
    p[0] = h->drawn[0] * 1024.0f;
    p[1] = h->drawn[1] * 1024.0f;
    p[2] = h->drawn[2] * 1024.0f;
    const float k = -(scene_.focal / p[2]);
    const float w = static_cast<float>(m.at<int32_t>(kScreenW) - 1);
    m.at<float>(kPlaceScreenX) = ((k * p[0] + scene_.half_w) * 639.0f) / w;
    m.at<float>(kPlaceScreenY) = ((k * p[1] + scene_.half_h) * 639.0f) / w;
}

// ---- the scene ----

void Spies::initialize_scene()
{
    // SpyUI_InitializeScene (0x592770)
    Memory& m = game_.mem;
    assets_.vector_folder = "vector\\spy\\";
    assets_.texture_folder = "textures\\spy\\";
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : overlay_)
        h = {};
    reports_object_ = scene_object_ = action_menu_object_ = {};
    for (int k = 0; k < kPlaces; k++) {
        place_light_[k] = -1;
        status_icon_[k] = {};
    }
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // (the other screens' panels' texture)
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddTintQuadObject
    background_ = scene_.create_scaled(scene_.load_model("spybck2.xvb"), world, 0.45f); // 0x3ee66666
    Scene::set_world(background_, false);
    child0_ = Scene::sub_object(background_, 0);
    Scene::force_on(child0_, 0x40);
    bg2a_ = scene_.create_scaled(scene_.load_model("spybck2a.xvb"), world, 0.75f); // 0x3f400000
    Scene::set_world(bg2a_, false);
    Scene::force_on(bg2a_, 0x20020);
    Scene::set_position(bg2a_, 0, -125.0f, -1000.0f);
    for (int k = 0; k < kPlaces; k++) {
        place_obj_[k] = Scene::sub_object(Scene::sub_object(Scene::sub_object(bg2a_, k), 1), 0);
        m.at<int32_t>(kPlaceSpy + place(k)) = -1;
        m.at<uint8_t>(kPlaceLightOn + place(k)) = 0;
        m.at<uint8_t>(kPlaceAtFront + place(k)) = 0;
    }
    Scene::set_position(background_, 0, 2.0f, -650.0f);
    Scene::set_rotation(background_, 0, 0, 0);
    // g_UnusedVec (30, 25, -210)
    scene_.near_z = 0.1f; // g_Render_NearZ
    m.at<int32_t>(kCarouselIndex) = 0;
    const int sw = m.at<int32_t>(kScreenW), sh = m.at<int32_t>(kScreenH);
    set_viewport(m, 0, (sw * 0x27f - 0x27f) / 0x27f, 0, (sh * 0x1df - 0x1df) / 0x1df);
    m.at<uint8_t>(kDragTurn) = 0;
    m.at<float>(kSpeed) = 0.0f;
    const Handle top = scene_.world_object();
    ambient_light_ = add_ambient(scene_, top, 0x141414);
    {
        const float v[3] = {0, 0, -10.0f};
        white_light_ = scene_.add_light(top, 1, 0x808080, v);
    }
    reports_object_ = scene_.create_empty(world);
    reports_object_->callback = [this] { draw_reports(); };
    overlay_[1] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[1]->callback = [this] { prims_.draw_layer(1); };
    bg2b_ = scene_.create_scaled(scene_.load_model("spybck2b.xvb"), world, 0.30299997f); // 0x3e9b22d1
    Scene::set_world(bg2b_, false);
    Scene::set_position(bg2b_, 0, 182.0f, -1000.0f);
    Scene::set_hidden(Scene::sub_object(bg2b_, 2), true);
    circle_ = scene_.create_scaled(scene_.load_model("kor.xvb"), world, 0.17300001f); // 0x3e3126e9
    Scene::set_world(circle_, false);
    Scene::set_position(circle_, 0, 182.0f, -1000.0f);
    Scene::set_hidden(circle_, true);
    {
        const float v[3] = {200.0f, 0, -1000.0f};
        orange_light_ = scene_.add_light(top, 1, 0x7f5d00, v);
        blue_light_ = scene_.add_light(top, 1, 0x4e7f, v);
    }
    for (int r = 0; r < 16; r++) // g_SpyUI_RaceAgentTextureFiles
        race_textures_[r] = assets_.load_texture(std::to_string(r + 1) + "_a.bmp");
    Scene::set_hidden(Scene::sub_object(Scene::sub_object(background_, 1), 5), true);
    Scene::set_hidden(Scene::sub_object(Scene::sub_object(background_, 1), 4), true);
    rebuild_carousel();
    const int player = m.at<int32_t>(kPlayer);
    const auto place_textures = [&] {
        for (int k = 0; k < kPlaces; k++) {
            const int spy = m.at<int32_t>(kPlaceSpy + place(k));
            if (spy == -1) {
                Scene::set_hidden(place_obj_[k], true);
            } else {
                Scene::set_hidden(place_obj_[k], false);
                const int race = m.at<uint8_t>(spy_rec(spy, player) + kSpyRace);
                // (&g_SpyUI_IsActive + race * 4): the texture table less one
                Scene::set_texture(place_obj_[k], 1 <= race && race <= 16 ? race_textures_[race - 1] : nullptr);
            }
        }
    };
    place_textures();
    m.at<uint8_t>(kInSceneUpdate) = 1;
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    overlay_[2] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[2]->callback = [this] { top_bar_.draw_status_icons(); };
    scene_object_ = scene_.create_empty(world);
    scene_object_->callback = [this] { draw_info(); };
    overlay_[3] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[3]->callback = [this] { prims_.draw_layer(2); };
    action_menu_object_ = scene_.create_empty(world);
    action_menu_object_->callback = [this] { draw_action_menu(); };
    overlay_[4] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[4]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[5] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[5]->callback = [this] { prims_.draw_layer(3); };
    if (!m.at<uint8_t>(kPlayOpening)) {
        m.at<float>(kOpenFrame) = 50.0f;
        if (m.at<int32_t>(kSelected) != m.at<int32_t>(kShownSpy)) {
            m.at<int32_t>(kShownSpy) = m.at<int32_t>(kSelected);
            // anim\fejek\<race>.ani on the circle: the face animation is not ported
            Scene::set_hidden(circle_, false);
        }
    } else {
        m.at<float>(kOpenFrame) = 0.0f;
    }
    assets_.vector_folder = "vector\\spy\\";
    assets_.texture_folder = "textures\\spy\\";
    {
        // g_SpyUI_StatusTextureFiles
        static const char* const files[3] = {"spy_status_0.bmp", "spy_status_2.bmp", "spy_status_3.bmp"};
        for (int i = 0; i < 35; i++) {
            char name[32];
            if (i < 3)
                std::snprintf(name, sizeof name, "%s", files[i]);
            else
                std::snprintf(name, sizeof name, "0100%02d.bmp", i - 3);
            status_textures_[i] = assets_.load_texture(name);
        }
    }
    for (int k = 0; k < kPlaces; k++) { // g_SpyUI_StatusIconModelFiles: negyzet0..9, a, b
        const std::string file = std::string("negyzet") + "0123456789ab"[k] + ".xvb";
        status_icon_[k] = scene_.create_scaled(scene_.load_model(file), world, 0.012f); // 0x3c449ba6
        Scene::set_world(status_icon_[k], false);
        Scene::set_position(status_icon_[k], 0, 0, 0);
        Scene::set_hidden(status_icon_[k], true);
        Scene::force_off(status_icon_[k], 2);
    }
    m.at<int32_t>(kCentred) = -1;
    // g_SpyUI_InitCleared_Unused = 0
}

void Spies::update_agent_carousel()
{
    // SpyUI_UpdateAgentCarousel (0x591e30): the carousel turned to the angle (and wound
    // in while opening), each place's status icon, its fade (only the front three of the
    // twelve show), and a click on a face selecting its agent
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const double angle = m.at<double>(kAngle);
    const float f = F(kOpenFrame) / 50.0f;
    int best = -1;
    float best_z = -100000.0f;
    const float a = B(kOpened) ? static_cast<float>(angle)
                               : static_cast<float>(angle - std::sin(static_cast<double>((1.0f - f) * 3.1415f)));
    Scene::set_rotation(bg2a_, 0, a, 0);
    Scene::set_position(bg2a_, 0, -125.0f - (1.0f - f) * 150.0f, f * -1000.0f);
    const int player = I(kPlayer);
    for (int k = 0; k < kPlaces; k++) {
        if (B(kInSceneUpdate))
            break;
        const Handle sub = Scene::sub_object(bg2a_, k);
        Scene::set_rotation(sub, 0, -static_cast<float>(angle), 0);
        float* p = &F(kPlacePosX);
        p[0] = sub->drawn[0] * 1024.0f;
        p[1] = sub->drawn[1] * 1024.0f;
        p[2] = sub->drawn[2] * 1024.0f;
        const int spy = I(kPlaceSpy + place(k));
        if (spy == -1) {
            Scene::set_hidden(status_icon_[k], true);
        } else {
            Scene::set_hidden(status_icon_[k], false);
            int t = 0;
            switch (m.at<int16_t>(spy_rec(spy, player) + kSpyState)) {
            case 0:
            case 1:
                t = 0;
                break;
            case 2:
                t = 1;
                break;
            case 3:
                t = ftol(F(kLightTime) * 240.0) % 32 + 3;
                break;
            case 4:
                t = 2;
                break;
            }
            Scene::set_texture(Scene::sub_object(status_icon_[k], 0), status_textures_[t]);
            Scene::set_position(status_icon_[k], p[0] + 30.0f, p[1] + 47.0f, p[2]);
        }
        // WorldToScreen, over the width
        {
            const float kk = -(scene_.focal / p[2]);
            const float w = static_cast<float>(I(kScreenW) - 1);
            F(kPlaceScreenX) = ((kk * p[0] + scene_.half_w) * 639.0f) / w;
            F(kPlaceScreenY) = ((kk * p[1] + scene_.half_h) * 639.0f) / w;
        }
        const float fm = static_cast<float>(std::fmod((angle / 6.283) * 12.0 + static_cast<double>(k) - 5.0, 12.0));
        float t;
        if (fm <= 3.0f || 9.0f <= fm) {
            Scene::set_hidden(sub, false);
            B(kPlaceAtFront + place(k)) = 1;
            t = fm <= 3.0f ? fm / 3.0f : 1.0f - (fm - 9.0f) / 3.0f;
        } else {
            t = 1.0f;
            B(kPlaceAtFront + place(k)) = 0;
        }
        t = t <= 0.7f ? 0.0f : static_cast<float>((static_cast<double>(t) - 0.7) * 3.3333);
        F(kPlaceFade + place(k)) = t;
        Scene::set_transparency(sub, clamp_t(t));
        Scene::force_on(sub, 0x200);
        Scene::set_transparency(place_obj_[k], clamp_t(t));
        Scene::force_on(place_obj_[k], 0x200);
        Scene::set_transparency(status_icon_[k], clamp_t(t));
        // a click on the face
        const float g = 20.0f - (p[2] - -1000.0f) / 40.0f;
        const float mx = static_cast<float>(I(kMouseX)), my = static_cast<float>(I(kMouseY));
        float x0 = F(kPlaceScreenX) - (50.0f - g);
        if (x0 < mx && mx < (x0 + 100.0f) - (g + g)) {
            const float y0 = F(kPlaceScreenY) - (70.0f - g);
            if (y0 < my && my < (y0 + 180.0f) - (g + g) && B(kPressed) && B(kLeftDown) && B(kOpened) && best_z < p[2]) {
                best = k;
                best_z = p[2];
            }
        }
    }
    if (best != -1 && -880.0f < best_z && I(kPlaceSpy + place(best)) != -1 &&
        0 < m.at<int16_t>(spy_rec(I(kPlaceSpy + place(best)), player) + kSpyState) && I(kShownReport) == 0) {
        // (PlayClickSound(0) on a press: no sound yet)
        remove_place_lights();
        I(kSelected) = I(kPlaceSpy + place(best));
        I(kCarouselIndex) = best;
        if (state(I(kSelected)) == 1)
            reset_order(true, true);
    }
}

void Spies::turn_carousel_to_selected()
{
    // SpyUI_TurnCarouselToSelected (0x592510): the carousel's speed set to bring the
    // selected agent's place to the middle of the screen
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing) || I(kCarouselIndex) == -1)
        return;
    const int idx = rebuild_carousel();
    if (idx == -1) // (the original takes sub-object -1)
        return;
    // GetObjectProperties without the x 1024 here: WorldToScreen gives the same point
    const Handle sub = Scene::sub_object(bg2a_, idx);
    float* p = &F(kPlacePosX);
    p[0] = sub->drawn[0];
    p[1] = sub->drawn[1];
    p[2] = sub->drawn[2];
    {
        const float kk = -(scene_.focal / p[2]);
        const float w = static_cast<float>(I(kScreenW) - 1);
        F(kPlaceScreenX) = ((kk * p[0] + scene_.half_w) * 639.0f) / w;
        F(kPlaceScreenY) = ((kk * p[1] + scene_.half_h) * 639.0f) / w;
    }
    if (I(kSelected) != I(kLastSpy)) {
        I(kCentred) = -1;
        I(kLastSpy) = I(kSelected);
    }
    if (I(kCentred) == idx)
        return;
    const float x = F(kPlaceScreenX);
    if (316.0f < x && x < 324.0f) {
        I(kCentred) = idx;
        return;
    }
    const int d = std::abs(ftol(x - 320.0f));
    F(kSpeed) = static_cast<float>(d) / 320.0f * (x < 320.0f ? -0.1f : 0.1f);
}

void Spies::update_scene()
{
    // SpyUI_UpdateScene (0x592f20)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int player = I(kPlayer);
    I(kCarouselIndex) = rebuild_carousel();
    update_agent_carousel();
    turn_carousel_to_selected();
    float& ff = F(kFaceFlip);
    if (25.0f <= F(kOpenFrame) && I(kSelected) != I(kShownSpy) && ftol(ff) != 0) {
        ff = 0.0f;
        // (PlaySoundEffectFile(screens/spy/screen21.wav) when opened: no sound yet)
        I(kShownSpy) = I(kSelected);
        // anim\fejek\<race>.ani: the face animation is not ported
    }
    if (!B(kOpened) && 50.0f <= F(kOpenFrame)) {
        B(kOpened) = 1;
        B(kInitComplete) = 0;
    }
    rebuild_carousel();
    const float of = F(kOpenFrame);
    Scene::set_anim_frame(background_, of);
    B(kSceneDrawn) = 1;
    Handle sub = Scene::sub_object(background_, 1);
    if ((!B(kOpened) && of < 25.0f) || B(kClosing)) {
        Scene::set_hidden(bg2b_, true);
        Scene::set_hidden(sub, false);
    } else {
        Scene::set_hidden(bg2b_, false);
        Scene::set_hidden(sub, true);
    }
    Scene::set_anim_frame(sub, of);
    Scene::set_hidden(Scene::sub_object(bg2b_, 3), true);
    Scene::set_transparency(Scene::sub_object(Scene::sub_object(background_, 3), 0), 0.8f); // 0x3f4ccccd
    Scene::set_transparency(Scene::sub_object(Scene::sub_object(background_, 2), 1), 0.8f);
    if (B(kPlayOpening)) {
        const float k = 1.0f - of / 50.0f;
        Scene::set_position(child0_, F(kOpenOffsetX), k * 200.0f + F(kOpenOffsetY), F(kOpenOffsetZ) - k * 1000.0f);
        const float b = static_cast<float>(std::sin(static_cast<double>((1.0f - of / 50.0f) * 2.1f)) * 2.0);
        const float a = static_cast<float>(std::sin(static_cast<double>(k + k)) * 3.0);
        Scene::set_rotation(child0_, a, b, 0);
    }
    if (25.0f <= of && !B(kClosing)) {
        I(kSpin)++;
        Scene::set_rotation(bg2b_, 0, 0, static_cast<float>(I(kSpin)) / 220.0f);
        Scene::set_rotation(circle_, 0, 0, 0);
        const float axis[3] = {0, 1.0f, 0};
        Scene::rotate_local(bg2b_, axis, F(kFaceFlipBase));
        Scene::rotate_local(circle_, axis, F(kFaceFlipBase));
        if (ftol(ff) == 0x1e) {
            Scene::set_position(bg2b_, 0, 182.0f, -1000.0f);
            Scene::set_position(circle_, 0, 182.0f, -1000.0f);
        } else {
            Scene::rotate_local(bg2b_, axis, ff * 0.104716666f);
            Scene::rotate_local(circle_, axis, ff * 0.104716666f);
            float v;
            if (ftol(ff) < 0x10) {
                Scene::set_position(bg2b_, 0, 182.0f - (ff + ff), ff * 40.0f - 1000.0f);
                v = ff;
            } else {
                v = 29.0f - ff;
                Scene::set_position(bg2b_, 0, 182.0f - (v + v), v * 40.0f - 1000.0f);
                v = 29.0f - ff;
            }
            Scene::set_position(circle_, 0, 182.0f - (v + v), v * 40.0f - 1000.0f);
            if (0xf < ftol(ff))
                Scene::set_hidden(circle_, false); // (and the face animation, not ported)
        }
    }
    if (of == 50.0f) {
        F(kLoopFrame) = static_cast<float>(static_cast<double>(F(kLoopFrame)) + 0.25);
        if (10.0f <= F(kLoopFrame))
            F(kLoopFrame) = 0.0f;
    }
    Scene::set_anim_frame(child0_, F(kLoopFrame) + of);
    Scene::set_transparency(child0_, of <= 25.0f ? clamp_t(static_cast<float>(1.35 - static_cast<double>((of + of) / 50.0f)))
                                                 : 1e-06f);
    // the camera
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f; // 0x44160000
    scene_.half_w = (static_cast<float>(I(kScreenW) - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(I(kScreenH) - 1) * 240.0f) / 479.0f;
    {
        const double a = static_cast<double>(F(kLightTime) * 20.0f);
        const float o[3] = {static_cast<float>(std::sin(a) * 300.0), static_cast<float>(std::cos(a) * 200.0), -1000.0f};
        Scene::set_light_vector(scene_.world_object(), orange_light_, o);
        const float b[3] = {static_cast<float>(std::sin(a + 1.57075) * 300.0), static_cast<float>(std::cos(a + 1.57075) * 200.0),
                            -1000.0f};
        Scene::set_light_vector(scene_.world_object(), blue_light_, b);
    }
    // (g_SpyUI_DragTurn_Unused is never set)
    if (B(kClosing)) {
        const float k = 1.0f - of / 50.0f;
        Scene::set_transparency(circle_, clamp_t(k));
        Scene::set_position(circle_, 0, k * 70.0f + 182.0f, -1000.0f - k * 700.0f);
    }
    // (25 <= the frame: the face animation's frame on the circle's texture, not ported)
    for (int k = 0; k < kPlaces; k++) {
        const int spy = I(kPlaceSpy + place(k));
        if (spy == -1) {
            Scene::set_hidden(place_obj_[k], true);
        } else {
            Scene::set_hidden(place_obj_[k], false);
            const int race = m.at<uint8_t>(spy_rec(spy, player) + kSpyRace);
            Scene::set_texture(place_obj_[k], 1 <= race && race <= 16 ? race_textures_[race - 1] : nullptr);
        }
    }
    // the selected agent's place lit with a pulsing grey (the colour's top byte is a
    // leftover of the stack in the original; the port takes 0)
    const uint32_t grey = static_cast<uint32_t>(ftol((std::sin(static_cast<double>(F(kLightTime) * 90.0f)) + 1.0) * 127.0)) & 0xff;
    const uint32_t colour = grey << 16 | grey << 8 | grey;
    remove_place_lights();
    const int idx = rebuild_carousel();
    // (no place: the original reads the bytes before the places' table)
    if (idx != -1 && !B(kPlaceLightOn + place(idx)) && B(kPlaceAtFront + place(idx))) {
        place_light_[idx] = add_ambient(scene_, Scene::sub_object(bg2a_, idx), colour);
        B(kPlaceLightOn + place(idx)) = 1;
    }
    int c = ftol(of / 50.0f * 128.0f);
    if (0x80 < c)
        c = 0x80;
    const uint32_t tint = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                          static_cast<uint32_t>(0xff - c) | 0xff000000u;
    draw_.fullscreen(0x34, tint); // UIImage_DrawFullscreen(0x34)
    scene_.render(false);
    B(kInSceneUpdate) = 0;
}

// ---- the drawing ----

void Spies::draw()
{
    // SpyUI_Draw (0x59b1b0): the pop-up lists' and the buttons' panels, then the scene
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const auto panel = [&](int x, int y, int w, int h) {
        prims_.panel(x, y, w, h, 0, 10, 0x1e, 100, 0, 10, 0x32, 100, false);
    };
    const auto menu_panel = [&](int x, int y, int w, int h) {
        I(kLayer) = 2;
        prims_.panel(x, y, w, h, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        I(kLayer) = 1;
    };
    const int player = I(kPlayer);
    if (B(kOpened) && !B(kClosing)) {
        I(kCarouselIndex) = rebuild_carousel();
        if (B(kMissionListOpen)) {
            const int rank = m.at<uint8_t>(spy_rec(I(kSelected), player) + kSpyRank);
            int n = 0;
            for (int mi = 1; mi <= 0x1a; mi++)
                if (B(kMOffered + mission(mi)) && (B(kMMinRank + mission(mi)) <= rank || B(kCheatMode)))
                    n++;
            menu_panel(I(kMenuX) - 5, I(kMenuY) - 2, 0x8e, n * 0xd + 4);
        }
        if (B(kEmpireListOpen)) {
            int n = 0;
            for (int e = 1; e < 9; e++)
                if (B(kActive + static_cast<uint32_t>(e)) && (B(kDiscovery + static_cast<uint32_t>(e + player * 0x13)) || B(kCheatMode)) &&
                    e != player)
                    n++;
            if (n == 0)
                n = 1;
            menu_panel(I(kMenuX) - 6, I(kMenuY) - 2, 0x9a, n * 0xd + 4);
        }
        if (0 < I(kTargetListKind))
            menu_panel(I(kMenuX) - 6, I(kMenuY) - 2, I(kMenuColumns) * 0x72 + 3, I(kMenuRows) * 0xd + 4);
        if (I(kFireConfirmOpen))
            menu_panel(I(kMenuX) - 6, I(kMenuY) - 2, I(kWidthChars) * 6 + 10, I(kFireLastRow) * 0xd + 0x11);
        const int type = I(kShownReport);
        if (0 < type) {
            if (type == 2) {
                panel(0x1db, 0x12a, 0x96, 0x19);
                panel(0x1db, 0x14c, 0x96, 0x19);
                panel(0x1db, 0x16e, 0x96, 0x19);
            } else if (type == 3) {
                panel(0x1db, 0x12a, 0x96, 0x19);
                panel(0x1db, 0x14c, 0x96, 0x19);
                panel(0x1db, 0x16e, 0x96, 0x19);
                panel(0x1db, 400, 0x96, 0x19);
            } else {
                if (reorder_offered())
                    panel(0x1db, 0x1a8, 0x3c, 0x19);
                panel(0x235, 0x1a8, 0x3c, 0x19);
            }
        }
        if (I(kShownReport) == 0) {
            const int mi = I(kOMission);
            bool ok_panel = false;
            if (!B(kIsActive)) {
                ok_panel = state(I(kSelected)) == 3;
            } else {
                if (0 < mi) {
                    panel(0x1db, 0x1a8, 0x3c, 0x19);
                    if (0 < I(kOTarget) || !B(kMHasEnemy + mission(mi)))
                        panel(0x235, 0x1a8, 0x3c, 0x19);
                }
                panel(0x1d6, 0x10d, 0xa2, 0xf);
                if (0 < mi) {
                    if (B(kMHasEnemy + mission(mi)))
                        panel(0x1d6, 0x12f, 0xa2, 0xf);
                    if ((0 < I(kOTarget) || mi == 1) && 0 < I(kMTargetKind + mission(mi)))
                        panel(0x20a, 0x140, 0x6e, 0xf);
                    if ((0 < I(kOTarget) || mi == 1) && 0 < I(kMTargetKind2 + mission(mi)))
                        panel(0x20a, 0x151, 0x6e, 0xf);
                } else {
                    const int16_t st = state(I(kSelected));
                    ok_panel = !(st < 1 || st == 3 || st == 4);
                }
            }
            if (ok_panel)
                panel(0x1db, 0x1a8, 0x3c, 0x19);
        }
    }
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    update_scene();
}

void Spies::draw_reports()
{
    // SpyUI_DrawReports (0x596ca0): the two frames once opened enough (UI_DrawRectOutline),
    // then the agents' names (0x591680)
    Memory& m = game_.mem;
    if (35.0f < m.at<float>(kOpenFrame)) {
        m.at<int32_t>(kLayer) = 1;
        const int sw = m.at<int32_t>(kScreenW) - 1, sh = m.at<int32_t>(kScreenH) - 1;
        for (const int x0 : {6, 0x1d0}) {
            const int x = (sw * x0) / 0x27f, y = (sh * 0xf8) / 0x1df, w = (sw * 0xac) / 0x27f, h = (sh * 0xd9) / 0x1df;
            prims_.add(x, y, w, 1, 0, 0x2d, 0x5a, 0x80, true);
            prims_.add(x, y - 1 + h, w, 1, 0, 0x2d, 0x5a, 0x80, true);
            prims_.add(x, y, 1, h, 0, 0x2d, 0x5a, 0x80, true);
            prims_.add(x - 1 + w, y, 1, h, 0, 0x2d, 0x5a, 0x80, true);
        }
        m.at<int32_t>(kLayer) = 1;
    }
    draw_names();
}

void Spies::draw_names()
{
    // 0x591680: the agent's name (or "---") under each place, faded with the place and
    // the panels' slide; the selected one's pulses
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int player = I(kPlayer);
    for (int k = 0; k < kPlaces; k++) {
        if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
            break;
        place_screen_pos(Scene::sub_object(Scene::sub_object(Scene::sub_object(bg2a_, k), 1), 0));
        const int sel = rebuild_carousel();
        const float fade = F(kPlaceFade + place(k));
        I(kIntensity) = ftol(static_cast<double>((1.0f - fade) * F(kPanelSlide) * 100.0f) / 100.0);
        if (static_cast<double>(fade) < 0.8) {
            const int x = ftol(F(kPlaceScreenX) - 40.0f), y = ftol(F(kPlaceScreenY) - 2.0f);
            const int spy = I(kPlaceSpy + place(k));
            if (spy == -1) {
                text_.draw("---", x, y, 0xe, 1, 0xd, 2); // 0x70a77c
            } else {
                if (k == sel)
                    I(kIntensity) = ftol(static_cast<double>(I(kNamePulse)) / 100.0 * I(kIntensity));
                const std::string name = mem_cstr(m, spy_rec(spy, player), 0x10);
                text_.draw(name.c_str(), x, y, 0xe, 1, 0x4d, 2);
            }
        }
        I(kIntensity) = 100;
    }
}

void Spies::draw_info()
{
    // SpyUI_DrawInfo (0x596d20): the report (or the order, or the agent's mission) on the
    // right, the agent's details and skills on the left, the agents' count at the foot
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!B(kOpened) || B(kClosing))
        return;
    const auto t = [&](const std::string& s, int x, int y, int len, int font, int flags, int colour) {
        text_.draw(s.c_str(), x, y, len, font, flags, colour);
    };
    const auto tx = [&](int a, int b, int c) { return game_.text.get(a, b, c); };
    const int player = I(kPlayer);
    if (B(kCheatMode)) {
        t(std::to_string(I(kSelected)), 100, 100, 5, 2, 4, 6);
        t(std::to_string(I(kSlotCount + static_cast<uint32_t>(player) * 4)), 100, 0x78, 5, 2, 4, 6);
    }
    if (0 < I(kShownReport))
        draw_report_texts();
    // the agent
    I(kSlope) = -0x21; // g_GdiText_Slope (the port's text does not slant)
    const int sel = I(kSelected);
    if (0 < sel) {
        const uint32_t r = spy_rec(sel, player);
        const int16_t st = m.at<int16_t>(r + kSpyState);
        t(tx(7, 5, 1), 0xc, 0x100, 7, 2, 4, 1);
        t(mem_cstr(m, r, 0x10), 0x3b, 0x100, 0xe, 2, 4, 2);
        t(tx(7, 5, 2), 0xc, 0x110, 7, 2, 4, 1);
        t(tx(0x11, 1, m.at<uint8_t>(r + kSpyRace) + 5), 0x3b, 0x110, 0x10, 2, 4, 2); // g_RaceName
        t(tx(7, 5, 3), 0xc, 0x120, 7, 2, 4, 1);
        t(std::to_string(m.at<int32_t>(r + kSpyExperience)), 0x3b, 0x120, 6, 2, 4, 2);
        t(tx(7, 5, 4), 0xc, 0x130, 7, 2, 4, 1);
        t(tx(0x11, 2, m.at<uint8_t>(r + kSpyRank)), 0x3b, 0x130, 0xe, 2, 4, 2); // g_SpyLevelNames
        if (I(kShownReport) == 0 && !B(kIsActive)) {
            if (st == 3) { // on a mission
                const int mi = m.at<uint16_t>(r + kSpyMission);
                t(tx(7, 5, 5), 0x1d6, 0x100, 0x1b, 2, 4, 1);
                t(mission_name(mi), 0x1de, 0x111, 0x1a, 2, 4, 2);
                if (B(kMHasEnemy + mission(mi))) {
                    t(tx(7, 5, 6), 0x1d6, 0x122, 0x1b, 2, 4, 1);
                    t(empire_name(m.at<uint8_t>(r + kSpyTarget)), 0x1de, 0x133, 0x1a, 2, 4, 2);
                }
                const int kinds[2] = {I(kMTargetKind + mission(mi)), I(kMTargetKind2 + mission(mi))};
                const int params[2] = {m.at<int16_t>(r + kSpyParam1), m.at<int16_t>(r + kSpyParam2)};
                for (int j = 0; j < 2; j++) {
                    const int kind = kinds[j], p = params[j], y = j == 0 ? 0x144 : 0x155;
                    if (kind < 1)
                        continue;
                    t(target_kind_text(kind), 0x1d6, y, 9, 2, 4, 1);
                    if (p < 1) {
                        t(tx(7, 5, 7), 0x212, y, 0x12, 2, 4, 2);
                    } else if (kind == 1) {
                        t(mem_cstr(m, planet_rec(p), 0x20), 0x212, y, 0x12, 2, 4, 2);
                    } else if (kind == 2 || kind == 4) {
                        t(mem_cstr(m, item_name(p), 0x40), 0x212, y, 0x12, 2, 4, 2);
                    } else if (kind == 3) {
                        t(mem_cstr(m, item_name(m.at<int32_t>(chassis_hull(p))), 0x40), 0x212, y, 0x12, 2, 4, 2);
                    } else if (kind == 5) {
                        t(training_level_text(p), 0x212, y, 0x13, 2, 4, 2);
                    }
                }
                if (!B(kMNoCountdown + mission(mi))) {
                    const std::string label = tx(7, 5, 8);
                    t(label, 0x1d6, 0x166, 0x16, 2, 4, 1);
                    const std::string days =
                        std::to_string((m.at<int32_t>(r + kSpyTimeLeft) + 0x31) / 0x32) + " " + tx(7, 5, 9);
                    t(days, static_cast<int>(label.size()) * 6 + 0x1d6, 0x166, 0xf, 2, 4, 2);
                }
            } else {
                t(tx(7, 5, 10), 0x1d6, 0x100, 7, 2, 4, 1);
                t(tx(0x11, 3, st), 0x212, 0x100, 0x16, 2, 4, 2); // g_SpyStateNames
            }
        }
        // the skills, a "+" each to raise it with the skill points
        const bool plus = 0 < m.at<int32_t>(r + kSpySkillPoints) && (st == 1 || st == 2 || st == 3);
        const uint32_t skills[4] = {kSpyInfiltrate, kSpyCounterInt, kSpyCombat, kSpyLoyalty};
        for (int j = 0; j < 4; j++) {
            const int y = 0x142 + j * 0x10;
            t(tx(7, 5, 0xb + j), 0xc, y, 0xe, 2, 4, 1);
            t(std::to_string(m.at<uint8_t>(r + skills[j])), 0x65, y, 2, 2, 6, 2);
            if (plus)
                t("+", 0x70, y - 2, 3, 3, 5, 1);
        }
        if (plus)
            t(std::to_string(m.at<int32_t>(r + kSpySkillPoints)), 0x8e, 0x172, 2, 2, 4, 2);
    }
    I(kSlope) = 0;
    // the agents hired out of the limit
    t(tx(7, 5, 0xf) + " " + std::to_string(I(kSpiesHired + static_cast<uint32_t>(player) * 4)) + "  " + tx(7, 5, 0x10) + " " +
          std::to_string(I(kSpyLimit + static_cast<uint32_t>(player) * 4)),
      0xc, 0x1bf, 0x1b, 3, 4, 1);
    if (I(kShownReport) != 0)
        return;
    // the order
    if (!B(kIsActive)) {
        if (state(sel) != 3)
            return;
        t(tx(7, 5, 0x1c), 0x1fb, 0x1b1, 10, 2, 7, 2); // (call back)
        return;
    }
    const int mi = I(kOMission);
    t(tx(7, 5, 0x11), 0x1d6, 0x100, 0x1b, 2, 4, 1);
    t(mi < 1 ? tx(7, 5, 0x12) : mission_name(mi), 0x1de, 0x111, 0x1a, 2, 4, 2);
    if (mi < 1) {
        const int16_t st = state(sel);
        if (st < 1 || st == 3 || st == 4)
            return;
        t(tx(7, 5, 0x1b), 0x1fb, 0x1b1, 10, 2, 7, 2); // (fire)
        return;
    }
    const bool enemy = B(kMHasEnemy + mission(mi)) != 0;
    const int target = I(kOTarget);
    if (enemy) {
        t(tx(7, 5, 0x13), 0x1d6, 0x122, 0x1b, 2, 4, 1);
        t(target < 1 ? tx(7, 5, 0x12) : empire_name(target), 0x1de, 0x133, 0x1a, 2, 4, 2);
    }
    const int kind = I(kMTargetKind + mission(mi));
    if ((0 < target || mi == 1) && 0 < kind) {
        t(target_kind_text(kind), 0x1d6, 0x144, 9, 2, 4, 1);
        const int p = I(kOParam1);
        if (p < 1) {
            t(tx(7, 5, p == 0 ? 7 : 0x12), 0x212, 0x144, 0x10, 2, 4, 2);
        } else if (kind == 1) {
            t(mem_cstr(m, planet_rec(p), 0x20), 0x212, 0x144, 0x12, 2, 4, 2);
        } else if (kind == 2 || kind == 4) {
            t(mem_cstr(m, item_name(p), 0x40), 0x212, 0x144, 0x12, 2, 4, 2);
        } else if (kind == 3) {
            t(mem_cstr(m, item_name(m.at<int32_t>(chassis_hull(p))), 0x40), 0x212, 0x144, 0x12, 2, 4, 2);
        } else if (kind == 5) {
            t(training_level_text(p), 0x212, 0x144, 0x13, 2, 4, 2);
        }
    }
    const int kind2 = I(kMTargetKind2 + mission(mi));
    if (0 < target && 0 < kind2) {
        t(target_kind_text(kind2), 0x1d6, 0x155, 9, 2, 4, 1);
        const int p = I(kOParam2);
        if (p < 1)
            t(tx(7, 5, p == 0 ? 7 : 0x12), 0x212, 0x155, 0x10, 2, 4, 2);
        else
            t(mem_cstr(m, item_name(p), 0x40), 0x212, 0x155, 0x10, 2, 4, 2);
    }
    if (!B(kMNoCountdown + mission(mi))) {
        t(tx(7, 5, 0x15), 0x1d6, 0x177, 0x16, 2, 4, 1);
        if (I(kODays) < 1)
            t("---", 0x230, 0x177, 3, 2, 4, 2);
        else
            t(std::to_string(I(kODays)) + " " + tx(7, 5, 9), 0x230, 0x177, 0xf, 2, 4, 2);
        t(tx(7, 5, 0x16), 0x1d6, 0x188, 0xc, 2, 4, 1);
        if (B(kMIsStory + mission(mi))) {
            t("???", 0x230, 0x188, 3, 2, 4, 2);
        } else if (99 < I(kOSuccess) * I(kOEvade)) {
            t(std::to_string((I(kOSuccess) * I(kOEvade)) / 100) + "%", 0x230, 0x188, 4, 2, 4, 2);
        } else {
            t("---", 0x230, 0x188, 3, 2, 4, 2);
        }
    }
    t(tx(7, 5, 0x17), 0x1d6, 0x199, 0x16, 2, 4, 1);
    if (I(kOCost) < 1)
        t("---", 0x230, 0x199, 5, 2, 4, 2);
    else
        t("$" + std::to_string(I(kOCost)), 0x230, 0x199, 7, 2, 4, 2);
    t(tx(7, 5, 0x18), 0x1fb, 0x1b1, 0x14, 2, 7, 2); // (cancel)
    if (target < 1 && enemy)
        return;
    const bool short_of = get_empire_money(game_, player, 0) < static_cast<double>(I(kOCost));
    t(tx(7, 5, short_of ? 0x1a : 0x19), 0x255, 0x1b1, 9, 2, 7, 2); // (send)
}

void Spies::draw_report_texts()
{
    // DrawInfo's report part: the first report's texts and its buttons' labels
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto t = [&](const std::string& s, int x, int y, int len, int font, int flags, int colour) {
        text_.draw(s.c_str(), x, y, len, font, flags, colour);
    };
    const auto tx = [&](int a, int b, int c) { return game_.text.get(a, b, c); };
    const auto planet_name = [&](int p) { return mem_cstr(m, planet_rec(p), 0x20); };
    const auto item = [&](int i) { return mem_cstr(m, item_name(i), 0x40); };
    const auto line = [&](const std::string& s, int y, int colour) { t(s, 0x1d6, y, 0x1c, 2, 4, colour); };
    const int player = I(kPlayer);
    const int type = I(kShownReport);
    const int p1 = I(kRParam1), p2 = I(kRParam2), p3 = I(kRParam3);
    const int te = I(kRTargetEmpire);
    if (type == 1 || type == 7) {
        // a mission's end (7: the agent's own report)
        const int mi = I(kRMission), target = I(kRTarget), p4 = I(kRParam4), p5 = I(kRParam5);
        const bool success = B(kRSuccess) != 0;
        const int code = I(kRCode) & 0xff;
        if (type == 7) {
            if (code == 4 && !success) {
                line(tx(7, 2, 3), 0x100, 6);
                line(tx(7, 2, 4), 0x111, 6);
            } else {
                line(tx(7, 2, 5), 0x100, 7);
                line(tx(7, 2, 6), 0x111, 7);
            }
        } else {
            // g_SpyResultTexts[code], g_SpyResultText_Failure for a failed code 4
            t(code == 4 && !success ? tx(0x11, 3, 9) : tx(0x11, 3, code + 4), 0x1d6, 0x100, 0x1f, 2, 4, 6);
        }
        line(tx(7, 2, 7), 0x122, 1);
        line(mission_name(mi), 0x133, 2);
        if (B(kMHasEnemy + mission(mi))) {
            line(tx(7, 2, 8), 0x144, 1);
            line(empire_name(te), 0x155, 2);
        }
        if (!success && p5 == 0x3e5) {
            line(tx(7, 2, 9), 0x166, 1);
            line(tx(7, 2, 10), 0x177, 6);
        }
        const auto lost = [&](int a, int b, int c) { // the agent lost: two lines
            line(tx(7, a, b), 0x166, 1);
            line(tx(7, a, c), 0x177, 6);
        };
        switch (mi) {
        case 1:
            if (success)
                line(tx(7, 2, 0xb), 0x166, 2);
            break;
        case 2:
            if (success) {
                line(fmt(tx(7, 2, 0xc), p1), 0x166, 2);
                line(fmt(tx(7, 2, 0xd), p2), 0x177, 2);
                line(fmt(tx(7, 2, 0xe), p3), 0x188, 2);
                line(fmt(tx(7, 2, 0xf), p4), 0x199, 2);
            }
            break;
        case 3:
            if (!success) {
                if (p5 == 999)
                    lost(2, 0x16, 0x17);
            } else if (target == 0) {
                const std::string a = fmt(tx(7, 2, 0x10), planet_name(p1).c_str());
                if (0 < p1)
                    line(a, 0x166, 2);
                const std::string b = fmt(tx(7, 2, 0x11), planet_name(p2).c_str());
                if (0 < p2)
                    line(b, 0x177, 2);
            } else {
                line(fmt(tx(7, 2, 0x12), planet_name(p1).c_str()), 0x166, 2);
                line(fmt(tx(7, 2, 0x13), m.at<int32_t>(planet_rec(p1) + kPlanetPopulation)), 0x177, 2);
                line(fmt(tx(7, 2, 0x14), tx(0x11, 4, m.at<int32_t>(planet_rec(p1) + kPlanetMorale) / 100 + 0x29).c_str()), 0x188,
                     2); // g_MoraleBandNames
                line(fmt(tx(7, 2, 0x15), m.at<int32_t>(planet_rec(p1) + kPlanetTanks)), 0x199, 2);
            }
            break;
        case 4:
            if (!success) {
                if (p5 == 999)
                    lost(2, 0x19, 0x1a);
            } else {
                if (0 < p1) {
                    line(tx(7, 2, 0x18), 0x166, 1);
                    line(item(p1), 0x177, 2);
                }
                if (0 < p2)
                    line(item(p2), 0x188, 2);
                if (0 < p3)
                    line(item(p3), 0x199, 2);
            }
            break;
        case 5:
            if (success) {
                line(tx(7, 2, 0x1b), 0x166, 1);
                line(std::to_string(p1), 0x177, 2);
            }
            break;
        case 6:
            if (!success) {
                if (p5 == 999)
                    lost(3, 1, 2);
            } else if (0 < p1 && 0 < p2) {
                line(tx(7, 2, 0x1c), 0x166, 1);
                line(planet_name(p1), 0x177, 2);
                line(tx(7, 2, 0x1d), 0x188, 1);
                line(item(m.at<uint8_t>(building_item(p3))), 0x199, 2);
            }
            break;
        case 7:
            if (success) {
                line(tx(7, 3, 3), 0x166, 1);
                line(item(p2), 0x177, 2); // (the original jumps into mission 4's last DrawText with Param2)
            } else if (p5 == 999) {
                lost(3, 4, 5);
            }
            break;
        case 8:
            if (!success) {
                if (p5 == 999)
                    lost(3, 7, 8);
            } else {
                line(tx(7, 3, 6), 0x166, 1);
                line(item(target), 0x177, 2);
            }
            break;
        case 9:
            if (!success) {
                if (p5 == 999)
                    lost(3, 10, 0xb);
            } else {
                line(tx(7, 3, 9), 0x166, 1);
                line(planet_name(p1), 0x177, 2);
                line(tx(0x11, 3, p2 + 0xe), 0x188, 2); // g_PlanetChangeTexts
            }
            break;
        case 10:
            if (success) {
                line(fmt(tx(7, 3, 0x17), p1), 0x166, 2);
            } else if (p5 == 0x3e6) {
                line(tx(7, 3, 0xc), 0x166, 1);
                line(tx(7, 3, 0xd), 0x177, 6);
            } else if (p5 == 999) {
                lost(3, 0xe, 0xf);
            }
            break;
        case 11:
            if (!success) {
                if (p5 == 999)
                    lost(3, 0x10, 0x11);
            } else {
                // the kidnapped one: on one line if it fits, else on two
                const std::string a = tx(7, 3, 0x18);
                const std::string b = fmt(tx(7, 3, 0x19), tx(0x11, 3, p1 + 9).c_str()); // g_SpyKidnapVictimNames
                if ((a + b).size() < 0x1c) {
                    t(a + b, 0x1d6, 0x166, 0x1b, 2, 4, 2);
                } else {
                    t(a, 0x1d6, 0x166, 0x1b, 2, 4, 2);
                    t(b, 0x1e2, 0x177, 0x1b, 2, 4, 2);
                }
            }
            break;
        case 12:
            if (success) {
                line(tx(7, 3, 0x12), 0x177, 2);
                line(tx(7, 3, 0x13), 0x188, 2);
            }
            break;
        }
    } else if (type == 2) { // an agent for hire
        line(tx(7, 3, 0x14), 0x100, 7);
        line(tx(7, 3, 0x15), 0x111, 7);
        line(tx(7, 3, 0x16) + std::to_string(hire_cost()), 0x122, 7);
    } else {
        // the others: a title and a line (with the empire's name)
        const auto two = [&](int set, int a, int ca, int b) {
            line(tx(7, set, a), 0x100, ca);
            line(fmt(tx(7, set, b), empire_name(te).c_str()), 0x111, 7);
        };
        const auto hun = [&](int e) { // the race's name, with the Hungarian suffix for empire 1
            if (I(kLanguage) == 4)
                return tx(0x11, 1, e + 5) + (e == 1 ? "i" : "");
            return empire_name(e);
        };
        switch (type) {
        case 3:
            line(tx(7, 3, 0x1a), 0x100, 7);
            line(fmt(tx(7, 3, 0x1b), empire_name(te).c_str()), 0x111, 7);
            break;
        case 4:
            two(3, 0x1c, 7, 0x1d);
            break;
        case 5:
            two(3, 0x1e, 6, 0x1f);
            break;
        case 6:
            two(3, 0x20, 6, 0x21);
            break;
        case 8:
            line(tx(7, 4, 2), 0x100, 7);
            break;
        case 9:
            line(tx(7, 4, 3), 0x100, 7);
            line(tx(7, 4, 4), 0x111, 7);
            break;
        case 10:
            line(tx(7, 4, 5), 0x100, 6);
            break;
        case 0xb:
            line(tx(7, 4, 6), 0x100, 7);
            line(tx(7, 4, 7), 0x111, 7);
            break;
        case 0xc:
            line(tx(7, 4, 8), 0x100, 7);
            line(tx(7, 4, 9), 0x111, 7);
            line(tx(0x11, 2, I(kRTarget)), 0x122, 2); // g_SpyLevelNames
            break;
        case 0xd:
            line(tx(7, 4, 10), 0x100, 7);
            line(tx(7, 4, 0xb), 0x111, 7);
            break;
        case 0xe:
            line(tx(7, 4, 0xc), 0x100, 7);
            break;
        case 0xf:
            two(4, 0xd, 7, 0xe);
            break;
        case 0x10:
            two(4, 0xf, 7, 0x10);
            break;
        case 0x11:
            two(4, 0x11, 7, 0x12);
            break;
        case 0x12:
            line(tx(7, 4, 0x13), 0x100, 7);
            line(fmt(tx(7, 4, 0x14), hun(te).c_str()), 0x111, 7);
            break;
        case 0x13:
            line(tx(7, 4, 0x15), 0x100, 7);
            line(tx(7, 4, 0x16), 0x111, 7);
            line(fmt(tx(7, 4, 0x17), hun(te).c_str()), 0x122, 7);
            break;
        }
    }
    // the buttons' labels
    const auto label = [&](int c, int x, int y, int len) { t(tx(7, 4, c), x, y, len, 2, 7, 2); };
    if (type == 2) {
        const int cost = hire_cost();
        if (I(kSpiesHired + static_cast<uint32_t>(player) * 4) < I(kSpyLimit + static_cast<uint32_t>(player) * 4)) {
            const bool ok = static_cast<double>(cost) <= get_empire_money(game_, player, 0) || cost < 1;
            label(ok ? 0x1a : 0x19, 0x226, 0x133, 0x18);
        } else {
            label(0x18, 0x226, 0x133, 0x19);
        }
        label(0x1b, 0x226, 0x155, 0x18);
        label(0x1c, 0x226, 0x177, 0x18);
    } else if (type == 3) {
        label(0x1d, 0x226, 0x133, 0x18);
        label(0x1e, 0x226, 0x155, 0x18);
        label(0x1f, 0x226, 0x177, 0x18);
        label(0x20, 0x226, 0x199, 0x18);
    } else {
        if (reorder_offered())
            label(0x21, 0x1fb, 0x1b1, 7);
        label(0x22, 0x255, 0x1b1, 7);
    }
}

void Spies::draw_action_menu()
{
    // SpyUI_DrawActionMenu (0x59a830): the open pop-up list's rows (the one under the
    // mouse in colour 6, those too dear in 0xc, or 0x25 under the mouse)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto t = [&](const std::string& s, int x, int y, int len, int font, int flags, int colour) {
        text_.draw(s.c_str(), x, y, len, font, flags, colour);
    };
    int player = I(kPlayer);
    const int sel = I(kSelectedAction);
    const auto race_mult = [&] { return m.at<float>(kCostMult + static_cast<uint32_t>(B(kRace + static_cast<uint32_t>(player))) * 4); };
    if (B(kMissionListOpen)) {
        int y = 0;
        for (int mi = 1; mi <= 0x1a; mi++) {
            if (!B(kMOffered + mission(mi)))
                continue;
            if (m.at<uint8_t>(spy_rec(I(kSelected), player) + kSpyRank) < B(kMMinRank + mission(mi)) && !B(kCheatMode))
                continue;
            float cost = static_cast<float>(I(kMCost + mission(mi)));
            if (mi == 1)
                cost = static_cast<float>(I(kTrainingLevelCost));
            cost *= race_mult();
            int colour = mi == sel ? 6 : 3;
            const int only = I(kOnlySpyMission);
            if (0 < only && mi != only) {
                colour = 0xc;
                if (mi == sel)
                    colour = 0x25;
            }
            if (get_empire_money(game_, player, 0) < static_cast<double>(cost))
                colour = 0xc;
            if (get_empire_money(game_, player, 0) < static_cast<double>(cost) && mi == sel)
                colour = 0x25;
            t(mission_name(mi), I(kMenuX), I(kMenuY) + y + 3, 0x16, 2, 4, colour);
            y += 0xd;
        }
    }
    if (B(kEmpireListOpen)) {
        int n = 0, y = 0;
        for (int e = 1; e < 9; e++) {
            if (!B(kActive + static_cast<uint32_t>(e)))
                continue;
            if (!B(kDiscovery + static_cast<uint32_t>(e + player * 0x13)) && !B(kCheatMode))
                continue;
            if (e == player)
                continue;
            int colour = e == sel ? 6 : 3;
            if (B(kRace + static_cast<uint32_t>(e)) == 5)
                colour = 1;
            t(empire_name(e), I(kMenuX), I(kMenuY) + y + 3, 0x18, 2, 4, colour);
            n++;
            y += 0xd;
        }
        if (n == 0)
            t(game_.text.get(7, 5, 0x14), I(kMenuX), I(kMenuY) + 3, 0x18, 2, 4, 3);
    }
    const int kind = I(kTargetListKind);
    const int rows = I(kMenuRows);
    const auto at = [&](int n, const std::string& s, int colour, int len) {
        if (rows == 0) // (the original divides by zero)
            return;
        t(s, I(kMenuX) + (n / rows) * 0x72, I(kMenuY) + (n % rows) * 0xd + 3, len, 2, 4, colour);
    };
    const int target = I(kOTarget);
    if (1 <= kind && kind <= 4)
        at(0, game_.text.get(7, 5, 7), sel == 1 ? 6 : 3, 0x12); // none
    if (kind == 1) {
        int n = 1;
        for (int p = 1; p <= I(kMaxPlanets); p++) {
            if (m.at<uint8_t>(planet_rec(p) + kPlanetOwner) != target)
                continue;
            if (m.at<int16_t>(planet_knowledge(p, player)) <= 0 && !B(kCheatMode))
                continue;
            at(n++, mem_cstr(m, planet_rec(p), 0x20), p + 1 == sel ? 6 : 3, 0x12);
        }
    }
    if (kind == 2) {
        int n = 1;
        for (int i = 1; i <= 0xc0; i++) {
            if (!B(research_knowledge(i, player, target)) && !B(kCheatMode))
                continue;
            if (i < 0x51 || 0x90 < i)
                continue;
            at(n++, mem_cstr(m, item_name(i), 0x40), i + 1 == sel ? 6 : 3, 0x12);
        }
    }
    if (kind == 3) {
        int n = 1;
        for (int c = 1; c <= 0x18; c++) {
            const int hull = m.at<int32_t>(chassis_hull(c));
            if (!B(research_knowledge(hull, player, target)) && !B(kCheatMode))
                continue;
            if (m.at<int16_t>(chassis_kind(c)) != 1 || m.at<uint8_t>(chassis_small(c)) != 0)
                continue;
            at(n++, mem_cstr(m, item_name(hull), 0x40), c + 1 == sel ? 6 : 3, 0x12);
        }
    }
    if (kind == 4) {
        int n = 1;
        for (int i = 1; i <= 0xc0; i++) {
            if (!B(research_knowledge(i, player, target)) && !B(kCheatMode))
                continue;
            if (4 < B(item_status(i, player)))
                continue;
            at(n++, mem_cstr(m, item_name(i), 0x40), i + 1 == sel ? 6 : 3, 0x12);
        }
    }
    if (kind == 5) {
        const double money = get_empire_money(game_, player, 0);
        for (int level = 1; level <= 5; level++) {
            float cost = static_cast<float>(I(kOMission) == 1 ? I(kTrainingLevelCost + static_cast<uint32_t>(level - 1) * 4)
                                                               : I(kMCost + mission(I(kOMission))));
            cost *= race_mult();
            int colour = level == sel ? 6 : 3;
            if (money < static_cast<double>(cost)) {
                colour = 0xc;
                if (level == sel)
                    colour = 0x25;
            }
            at(level - 1, training_level_text(level), colour, 0x13);
        }
    }
    if (I(kFireConfirmOpen)) {
        const int w = I(kWidthChars);
        t(game_.text.get(0x11, 6, 0x2b), I(kMenuX), I(kMenuY) + 3, w, 2, 5, 2); // g_Str_SpyFireConfirm
        for (int r = 1; r <= 2; r++)
            t(game_.text.get(0x11, 6, r + 0x2b), I(kMenuX), I(kMenuY) + r * 0xd + 3, w, 2, 5, r == sel ? 6 : 1);
    }
    (void)player;
}

} // namespace ig2::ui
