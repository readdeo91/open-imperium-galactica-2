// The design screen's scene (the background, the chassis model and its pods, the
// item carousel) and its drawing (DesignUI_UpdateScene, DesignUI_Draw,
// DesignUI_DrawTexts, DesignUI_DrawMenus).
#include "ui/design.h"

#include "ui/assets.h"
#include "ui/design_globals.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/laserbox.h"
#include "ui/text.h"
#include "ui/textedit.h"
#include "ui/topbar.h"
#include "ui/uibox.h"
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

namespace {

// Light_AddAmbient: a removed light's slot is taken again (the original's lights are
// records of the screen's globals)
int add_ambient(Scene& scene, Handle h, uint32_t colour)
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

void remove_light(Handle h, int& light) // Light_Remove
{
    if (h && light >= 0 && light < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(light)].type = -1;
    light = -1;
}

float clamp_t(float t) // the screen's transparency clamp: below 0.01 is 0.01, above 0.95 is 1
{
    if (t < 0.01f)
        t = 0.01f;
    if (0.95f < t)
        t = 1.0f;
    return t;
}

std::string pod_name(int n)
{
    char b[16];
    std::snprintf(b, sizeof b, "POD%02d", n); // s_POD_02d
    return b;
}

} // namespace

// ---- the overlays ----

void Design::add_overlay_objects()
{
    // UI_AddStatusIconsObject, UI_AddLayer1Object, the texts (DesignUI_DrawTexts),
    // UI_AddLayer2Object, the menus (DesignUI_DrawMenus), UI_AttachStatusTextOverlay,
    // UI_AddLayer3Object
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world);
    overlay_[0]->callback = [this] { top_bar_.draw_status_icons(); };
    overlay_[1] = scene_.create_empty(world);
    overlay_[1]->callback = [this] { prims_.draw_layer(1); };
    texts_object_ = scene_.create_empty(world);
    texts_object_->callback = [this] { draw_texts(); };
    overlay_[2] = scene_.create_empty(world);
    overlay_[2]->callback = [this] { prims_.draw_layer(2); };
    menus_object_ = scene_.create_empty(world);
    menus_object_->callback = [this] { draw_menus(); };
    overlay_[3] = scene_.create_empty(world);
    overlay_[3]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[4] = scene_.create_empty(world);
    overlay_[4]->callback = [this] { prims_.draw_layer(3); };
}

void Design::remove_overlay_objects()
{
    // UI_CleanupGlobalObjects1 / 2, and the texts' and menus' objects
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(texts_object_);
    Scene::unregister(menus_object_);
}

// ---- the scene ----

void Design::load_scene()
{
    // DesignUI_LoadScene (0x473ef0)
    Memory& m = game_.mem;
    assets_.vector_folder = "vector\\design\\screen\\";
    assets_.texture_folder = "textures\\design\\screen\\";
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : models_)
        h = {};
    for (auto& r : pod_lights_)
        for (PodLight& p : r)
            p = {};
    for (CarouselItem& c : carousel_)
        c = {};
    overlay_[0] = overlay_[1] = overlay_[2] = overlay_[3] = overlay_[4] = {};
    texts_object_ = menus_object_ = {};
    selected_pod_ = {};
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    Model* world = scene_.world_model();
    scene_.create_empty(world); // UI_AddTintQuadObject
    background_ = scene_.create_scaled(scene_.load_model("desbck.xvb"), world, 1.1f);
    Scene::set_world(background_, false);
    // the 6 buttons (6 / i / 0) get their own material: their textures change
    // (g_DesignUI_ButtonMaterials; GetObjectPositionProperties keeps the first)
    for (TextureRecord*& t : button_tex_)
        t = nullptr;
    child0_ = Scene::sub_object(background_, 0); // g_DesignUI_BackgroundChild0
    Scene::force_on(child0_, 0x40);
    Scene::force_off(child0_, 4);
    Scene::set_position(background_, 0, 0, -650.0f);
    Scene::set_rotation(background_, 0, 0, 0);
    panel_tex_[0] = assets_.load_texture("des_panel1.bmp");
    panel_tex_[1] = assets_.load_texture("des_panel2.bmp");
    panel_tex_[2] = assets_.load_texture("des_panel3.bmp");
    // g_UnusedVec (30, 25, -210); the viewport is the whole screen
    scene_.near_z = 0.1f; // g_Render_NearZ
    const Handle top = scene_.world_object();
    ambient_light_ = add_ambient(scene_, top, 0x141414);
    {
        const float v[3] = {0, 0, -10.0f};
        main_light_ = scene_.add_light(top, 1, 0x808080, v);
    }
    for (int i = 1; i <= 5; i++)
        Scene::set_hidden(Scene::sub_object(background_, i), true);
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    {
        const float v[3] = {200.0f, 0, -1400.0f};
        orange_light_ = scene_.add_light(Scene::sub_object(background_, 6), 1, 0x7f5d00, v);
        blue_light_ = scene_.add_light(top, 1, 0x4e7f, v);
    }
    add_overlay_objects();
    m.at<float>(kOpenFrame) = m.at<uint8_t>(kPlayOpening) ? 0.0f : 60.0f;
    m.at<float>(kModelSpinX) = 0.0f;
    m.at<float>(kModelSpinY) = 0.0f;
}

void Design::unload_chassis_models()
{
    // DesignUI_UnloadChassisModels (0x471a20)
    Memory& m = game_.mem;
    for (int k = 0; k < 24; k++) {
        const uint32_t r = model_rec(k);
        if (!m.at<uint8_t>(r + 9))
            continue;
        for (int p = 0; p < 0x14; p++) {
            if (m.at<uint8_t>(r + 0x120 + static_cast<uint32_t>(p)))
                remove_light(pod_lights_[k][p].h, pod_lights_[k][p].light);
            m.at<uint8_t>(r + 0x120 + static_cast<uint32_t>(p)) = 0;
        }
        Scene::unregister(models_[k]); // (and UnregisterObject_ByID: the model goes with it)
        m.at<uint8_t>(r + 9) = 0;
        m.at<uint8_t>(r + 8) = 0;
    }
}

void Design::load_chassis_model(int model)
{
    // DesignUI_LoadChassisModel (0x471d40)
    Memory& m = game_.mem;
    assets_.vector_folder = "vector\\design\\alapok\\";
    unload_chassis_models();
    remove_overlay_objects();
    std::string file = model >= 0 && model < kModels
                           ? mem_cstr(m, m.at<uint32_t>(kModelFileNames + static_cast<uint32_t>(model) * 4), 64)
                           : std::string();
    if (!file.empty()) {
        float scale = m.at<float>(kModelScale + static_cast<uint32_t>(model) * 4) * 0.5f;
        if (m.at<int32_t>(kPlayer) == 1) { // (the first empire's ships drawn smaller)
            if (model == 5 || model == 6)
                scale *= 0.5f;
            if (model == 7 || model == 8)
                scale *= 0.6f;
            if (model == 9 || model == 10)
                scale *= 0.8f;
        }
        if (model < 5) {
            assets_.texture_folder = "textures\\talalmanyok\\";
        } else if (model <= 0xe) {
            // the ships' textures are the race's: the name's fifth character
            const uint8_t* d = shown_design();
            const char race = static_cast<char>(*reinterpret_cast<const int16_t*>(d + 0x40));
            if (model < 0xc && file.size() > 4)
                file[4] = static_cast<char>(race + '0');
            assets_.texture_folder = "textures\\spacewar\\";
        } else if (model >= 0x13 && model <= 0x18) {
            assets_.texture_folder = "textures\\design\\tankalapok\\";
        } else if (model >= 0xf && model <= 0x12) {
            assets_.texture_folder = "textures\\design\\urbazis\\";
        } else {
            assets_.texture_folder = "textures\\design\\alapok\\";
        }
        Handle& h = models_[model];
        h = scene_.create_scaled(scene_.load_model(file), scene_.world_model(), scale);
        Scene::set_world(h, false);
        Scene::set_position(h, 0, -15.0f, -1400.0f);
        if (!m.at<uint8_t>(kRestoring))
            Scene::set_rotation(h, 1.0474f, 0.7854f, 0);
        else if (h)
            std::memcpy(h->rot, model_matrix_[model], sizeof model_matrix_[model]); // Object_SetRotationMatrix
        m.at<uint8_t>(model_rec(model) + 9) = 1;
        m.at<uint8_t>(model_rec(model) + 8) = 1;
    }
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    // (screens\design_be1.wav: no sound yet)
    add_overlay_objects();
}

void Design::colour_pod(int model, int pod, Handle h, bool dim, float level, bool selected)
{
    // DesignUI_ColourPod (0x471740): the pod's ambient light; the selected one (level
    // 100) pulses. Editing, a pod an item fits is green, else blue.
    Memory& m = game_.mem;
    if (level == 100.0f)
        level = static_cast<float>((std::sin(static_cast<double>(m.at<float>(kClock) * 200.0f)) + 1.0) * 50.0);
    const uint32_t lo = static_cast<uint32_t>(ftol(level * 32.0f / 100.0f)) & 0xff;
    const uint32_t hi = static_cast<uint32_t>(ftol(level * 255.0f / 100.0f)) & 0xff;
    const bool editing = m.at<uint8_t>(kEditing) != 0;
    const uint32_t colour = editing && !dim ? lo | hi << 8 | lo << 16 : hi | lo << 8 | lo << 16;
    const uint32_t flag = model_rec(model) + 0x120 + static_cast<uint32_t>(pod);
    PodLight& pl = pod_lights_[model][pod];
    if (m.at<uint8_t>(flag))
        remove_light(pl.h, pl.light);
    if (editing || dim || selected) {
        pl.h = h;
        pl.light = add_ambient(scene_, h, colour);
        m.at<uint8_t>(flag) = 1;
    }
}

void Design::update_pods(int race, int model)
{
    // DesignUI_UpdatePods (0x471b30): the pods of the model's slots coloured, up to
    // ten more hidden
    Memory& m = game_.mem;
    if (model < 0 || model >= kModels || !models_[model])
        return;
    const Model* md = models_[model]->model.get();
    const int sel = m.at<int32_t>(kSelectedSlot);
    for (int p = 0; p < slot_count(race, model) + 10; p++) {
        const int idx = Scene::next_sub_object(md, pod_name(p + 1), 0); // Object_FindChildByNamePart
        if (idx == -1)
            continue;
        const Handle h = Scene::sub_object(models_[model], idx);
        if (slot_count(race, model) <= p) {
            Scene::set_hidden(h, true);
            continue;
        }
        const bool fits = any_item_fits(p + 1, 5);
        if (p == sel - 1)
            colour_pod(model, p, h, !fits, 100.0f, true);
        else
            colour_pod(model, p, h, !fits, 20.0f, false);
    }
}

void Design::update_pod_visibility(int race)
{
    // DesignUI_UpdatePodVisibility (0x473340): while closing, the pods fade with the
    // model
    Memory& m = game_.mem;
    const int shown = m.at<int32_t>(kShownModel);
    if (shown == -1 || shown >= kModels || !models_[shown])
        return;
    m.at<int32_t>(kPodHitCount) = 0;
    m.at<int32_t>(kPodResetUnused) = -1;
    const Model* md = models_[shown]->model.get();
    for (int p = 0; p < slot_count(race, shown); p++) {
        const int idx = Scene::next_sub_object(md, pod_name(p + 1), 0);
        if (idx == -1)
            continue;
        const Handle h = Scene::sub_object(models_[shown], idx);
        if (m.at<uint8_t>(kEditing)) {
            Scene::set_hidden(h, false);
            Scene::force_on(h, 0x40);
            Scene::force_on(h, 0x800);
            Scene::set_transparency(h, clamp_t(m.at<float>(kModelSwapOffset) / m.at<float>(kModelSwapDistance)));
        } else {
            Scene::set_hidden(h, true);
        }
    }
}

void Design::update_pod_picking(int race)
{
    // DesignUI_UpdatePodPicking (0x473500): editing, the pods are shown; one under the
    // mouse gets the tooltip, a press on one selects its slot (the nearest of those
    // under the mouse) and holding it opens the carousel
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int shown = I(kShownModel);
    if (shown == -1 || shown >= kModels || !models_[shown])
        return;
    I(kPodHitCount) = 0;
    I(kPodResetUnused) = -1;
    const Model* md = models_[shown]->model.get();
    const int W = scene_.dev().width();
    const float radius = m.at<float>(kModelScale + static_cast<uint32_t>(shown) * 4) * 50.0f;
    for (int p = 0; p < slot_count(race, shown); p++) {
        const int slot = p + 1;
        const int idx = Scene::next_sub_object(md, pod_name(slot), 0);
        if (idx == -1)
            continue;
        const Handle h = Scene::sub_object(models_[shown], idx);
        if (!B(kEditing)) {
            Scene::set_hidden(h, true);
            continue;
        }
        Scene::set_hidden(h, false);
        Scene::force_on(h, 0x40);
        Scene::force_on(h, 0x800);
        const float off = F(kModelSwapOffset), dist = F(kModelSwapDistance);
        Scene::set_transparency(h, off == 0.0f ? clamp_t(off / dist) : clamp_t((off + 40.0f) / dist));
        const float* v = h->drawn; // GetObjectProperties: +0xc0
        if (off != 0.0f || F(kCarouselOpen) != 0.0f || F(kCarouselFlyIn) != 0.0f)
            continue;
        // WorldToScreen, both coordinates over the width (the original's)
        const float k = -(scene_.focal / v[2]);
        float sx = k * v[0] + scene_.half_w, sy = k * v[1] + scene_.half_h;
        sx = (sx * 639.0f) / static_cast<float>(W - 1);
        sy = (sy * 639.0f) / static_cast<float>(W - 1);
        const float mx = static_cast<float>(I(kMouseX)), my = static_cast<float>(I(kMouseY));
        const float d = std::sqrt((sy - my) * (sy - my) + (sx - mx) * (sx - mx));
        const bool near = d < radius && !B(kPickSlotFromList) && I(kHoverID) == 0 && B(kEditing) && !B(kLeftDown) &&
                          !B(kRightDown);
        if (near) {
            const bool fits = any_item_fits(slot, 5);
            if (fits)
                m.at<int32_t>(kCursorShape) = 1;
            const std::string tip = game_.text.get(5, 1, fits ? 0xf : 0x10);
            const int size = ftol(radius * 2.0f); // ftol(scale * 100)
            create_ui_element(game_, 0x55, 0, ftol(mx - radius), ftol(my - radius), size, size, tip.c_str(), 0, 1);
            hide_ui_element(game_, 0x55);
        }
        show_ui_element(game_, 0x55);
        const int n = I(kPodHitCount);
        if (d < radius && B(kPressed) && B(kLeftDown) && !B(kPickSlotFromList) && (I(kHoverID) == 0 || I(kHover) == 0x55) &&
            n < 0x14) {
            I(kPodHitObject + static_cast<uint32_t>(n) * 4) = idx;
            I(kPodHitSlot + static_cast<uint32_t>(n) * 4) = p;
            F(kPodHitDepth + static_cast<uint32_t>(n) * 4) = v[2];
            I(kPodHitCount) = n + 1;
        }
        // (the slot list's pick, g_DesignUI_PickSlotFromList, is never set)
    }
    const int hits = I(kPodHitCount);
    if (hits <= 0)
        return;
    // (PlayClickSound(2) on a press: no sound yet)
    float depth = F(kPodHitDepth);
    int obj = I(kPodHitObject), slot = I(kPodHitSlot);
    for (int i = 0; i < hits; i++) {
        if (depth < F(kPodHitDepth + static_cast<uint32_t>(i) * 4)) {
            depth = F(kPodHitDepth + static_cast<uint32_t>(i) * 4);
            obj = I(kPodHitObject + static_cast<uint32_t>(i) * 4);
            slot = I(kPodHitSlot + static_cast<uint32_t>(i) * 4);
        }
    }
    if (I(kSelectedPodIndex) != obj)
        I(kSelectedSlot) = slot + 1;
    I(kPickedPodObject) = obj;
    if (B(kEditing) && I(kSelectedSlot) != 0 && any_item_fits(I(kSelectedSlot), 5)) {
        B(kPodHeld) = 1;
        F(kPodHoldTicks) = 0.0f;
        F(kCarouselFlyIn) = 0.0f;
    }
    if (I(kSelectedPodIndex) != I(kPickedPodObject)) {
        if (I(kSelectedPodIndex) != -1 && I(kPodMarkState) != 10000)
            remove_pod_mark();
        I(kSelectedPodIndex) = I(kPickedPodObject);
        selected_pod_ = Scene::sub_object(models_[shown], obj);
    }
}

void Design::update_button_textures()
{
    // DesignUI_UpdateButtonTextures (0x472070): the buttons' panels lit (panel 1 out
    // of an edit, 2 in one) where their elements are on, else dark (panel 3)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kDesignChanged))
        return;
    const auto pick = [&](int element, int lit) { return ui_element_visible(element) ? panel_tex_[lit] : panel_tex_[2]; };
    if (!m.at<uint8_t>(kEditing)) {
        button_tex_[0] = pick(1, 0);
        button_tex_[3] = pick(2, 0);
        button_tex_[4] = pick(3, 0);
        button_tex_[5] = pick(4, 0);
    } else {
        button_tex_[0] = pick(5, 1);
        button_tex_[3] = pick(6, 1);
        button_tex_[4] = pick(7, 1);
        button_tex_[5] = pick(8, 1);
    }
    button_tex_[1] = pick(0x1f, 1);
    button_tex_[2] = pick(0x20, 1);
    const Handle six = Scene::sub_object(background_, 6);
    for (int i = 0; i < 6; i++)
        if (button_tex_[i])
            Scene::set_texture(Scene::sub_object(Scene::sub_object(six, i), 0), button_tex_[i]);
}

bool Design::carousel_screen_pos(Handle h, float& sx, float& sy)
{
    // GetObjectPosition_Fast x 16384, Camera_WorldToScreen, both coordinates over the
    // width (the original's): the item is in view space, so this is not where it is
    // drawn
    if (!h)
        return false;
    const float p[3] = {h->pos[0] * 16384.0f, h->pos[1] * 16384.0f, h->pos[2] * 16384.0f};
    float v[3];
    scene_.to_view(p, v);
    const float k = -(scene_.focal / v[2]);
    const int W = scene_.dev().width();
    sx = ((k * v[0] + scene_.half_w) * 639.0f) / static_cast<float>(W - 1);
    sy = ((k * v[1] + scene_.half_h) * 639.0f) / static_cast<float>(W - 1);
    return true;
}

void Design::show_carousel_tooltip(int i)
{
    // DesignUI_ShowCarouselTooltip (0x472210)
    Memory& m = game_.mem;
    if (i < 0 || i >= kCarousel)
        return;
    const uint32_t r = carousel_rec(i);
    if (!m.at<uint8_t>(r + 0x20)) {
        carousel_[i].light = add_ambient(scene_, carousel_[i].h, 0xe0e86);
        m.at<uint8_t>(r + 0x20) = 1;
    }
    float sx = 0, sy = 0;
    carousel_screen_pos(carousel_[i].h, sx, sy);
    const int mx = m.at<int32_t>(kMouseX), my = m.at<int32_t>(kMouseY);
    const float d = std::sqrt((sy - static_cast<float>(my)) * (sy - static_cast<float>(my)) +
                              (sx - static_cast<float>(mx)) * (sx - static_cast<float>(mx)));
    if (d < 30.0f) {
        m.at<int32_t>(kCursorShape) = 1;
        const std::string name = mem_cstr(m, item_rec(m.at<int32_t>(r + 4)), 0x40);
        create_ui_element(game_, 0xc, 0, mx - 0xf, my - 0xf, 0x1e, 0x1e, name.c_str(), 0, 1);
        hide_ui_element(game_, 0xc);
    } else if (!m.at<uint8_t>(kCarouselHovering)) {
        show_ui_element(game_, 0xc);
    }
    m.at<int32_t>(kCarouselPicked) = i;
    m.at<uint8_t>(kCarouselHovering) = 1;
}

void Design::fit_carousel_item()
{
    // DesignUI_FitCarouselItem (0x472420): the picked item into the selected slot, as
    // many as fit; the selected design's stats are recalculated too
    Memory& m = game_.mem;
    const int slot = m.at<int32_t>(kSelectedSlot);
    uint8_t* d = shown_design();
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int picked = m.at<int32_t>(kCarouselPicked);
    const uint8_t item = picked >= 0 && picked < kCarousel ? static_cast<uint8_t>(m.at<int32_t>(carousel_rec(picked) + 4)) : 0;
    d[slot + 0x50] = item;
    const int race = *reinterpret_cast<int16_t*>(d + 0x40);
    const int cap = design_slot_capacity(game_, race, chassis, slot);
    const int max = m.at<uint8_t>(item_rec(item) + 0x24);
    const int n = max <= cap ? max : cap;
    if (item == 0x12 && m.at<int32_t>(chassis_rec(chassis) + 0xc) == 5)
        tutorial_signal_event(game_, 0xb);
    const int e = m.at<int32_t>(kPlayer);
    d[m.at<int32_t>(kSelectedSlot) + 0x5d] = static_cast<uint8_t>(n);
    unit_design_recalc_stats(game_, e, m.at<int32_t>(kSelectedDesign), false, true);
    unit_design_recalc_stats(game_, e, -1, false, true);
}

void Design::update_carousel_hover()
{
    // DesignUI_UpdateCarouselHover (0x472590): the carousel's item under the mouse
    // lit and named
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (F(kCarouselOpen) != 1000.0f || F(kCarouselFlyIn) != 0.0f || F(kModelSwapOffset) != 0.0f || B(kFlyInDone) ||
        I(kCarouselDir) != 1)
        return;
    if (I(kSelectedSlot) != 0) {
        if (B(kCarouselHovering))
            return;
        const float mx = static_cast<float>(I(kMouseX)), my = static_cast<float>(I(kMouseY));
        for (int i = 0; i < I(kCarouselCount) && i < kCarousel; i++) {
            const uint32_t r = carousel_rec(i);
            if (!B(r + 0x21) || !B(r))
                continue;
            float sx = 0, sy = 0;
            carousel_screen_pos(carousel_[i].h, sx, sy);
            const float d = std::sqrt((sy - my) * (sy - my) + (sx - mx) * (sx - mx));
            if (50.0f <= d) {
                if (B(r + 0x20)) {
                    remove_light(carousel_[i].h, carousel_[i].light);
                    B(r + 0x20) = 0;
                }
            } else {
                I(kCursorShape) = 1;
                if (!B(kCarouselHovering)) {
                    show_carousel_tooltip(i);
                    // DrawBoxOutline_NoCorners (0x498fd0)(SlotListX - 3, SlotListY + 0x11 + 15i,
                    // 0x73, 0xd, colour 3): four DrawColoredBox, the corners left out
                    const int bx = I(kSlotListX) - 3, by = I(kSlotListY) + 0x11 + i * 0xf;
                    draw_.colored_box(bx + 1, by, 0x73 - 2, 1, 3, false);
                    draw_.colored_box(bx + 1, by - 1 + 0xd, 0x73 - 2, 1, 3, false);
                    draw_.colored_box(bx, by + 1, 1, 0xd - 2, 3, false);
                    draw_.colored_box(bx - 1 + 0x73, by + 1, 1, 0xd - 2, 3, false);
                }
            }
        }
        if (B(kCarouselHovering))
            return;
    }
    if (F(kCarouselFlyIn) == 0.0f && I(kCarouselDir) != -1)
        I(kCarouselPicked) = -1;
}

void Design::load_carousel_models()
{
    // DesignUI_LoadCarouselModels (0x4727c0): a model for each item that fits the
    // selected slot (researched or not): its own (vector\talalmanyok), a ground unit's
    // (vector\colony) for the items 161..176 without one, else bugos!.xvb
    Memory& m = game_.mem;
    if (m.at<int32_t>(kSelectedSlot) != 0) {
        const uint8_t* d = shown_design();
        int chassis;
        std::memcpy(&chassis, d + 0x44, 4);
        const int race = *reinterpret_cast<const int16_t*>(d + 0x40);
        const int e = m.at<int32_t>(kPlayer);
        remove_overlay_objects();
        int c = 0;
        for (int item = 1; item <= 0xc0; item++) {
            if (!design_item_fits_slot(game_, chassis, item, m.at<int32_t>(kSelectedSlot), 1, e, race))
                continue;
            if (c >= kCarousel)
                break;
            const uint32_t r = carousel_rec(c);
            m.at<int32_t>(r + 4) = item;
            const uint32_t ground = 0x6a7388 + static_cast<uint32_t>(item - 1) * 0x38; // g_GroundUnitModels_ByItem
            const std::string own = mem_cstr(m, m.at<uint32_t>(0x6e8438 + static_cast<uint32_t>(item - 1) * 4), 64); // g_Item_ModelFile
            std::string name;
            if (ground < 0x6a9688 || 0x6a99d0 < ground || !own.empty()) {
                name = own;
                assets_.vector_folder = "vector\\talalmanyok\\";
                assets_.texture_folder = "textures\\talalmanyok\\";
            } else {
                name = mem_cstr(m, ground, 0x38);
                assets_.vector_folder = "vector\\colony\\";
                assets_.texture_folder = "textures\\colony\\";
            }
            if (name.empty()) {
                name = "bugos!.xvb";
                assets_.vector_folder = "vector\\main\\";
                assets_.texture_folder = "textures\\main\\";
            }
            Handle& h = carousel_[c].h;
            h = scene_.create_scaled(scene_.load_model(name), scene_.world_model(), 0.03f);
            m.at<uint8_t>(r + 0x20) = 0;
            Scene::set_world(h, false);
            const int rr = game_.crt.rand();
            Scene::set_rotation(h, 1.0474f, static_cast<float>((rr % 0x13a) / 200), 0);
            Scene::set_position(h, 0, -15.0f, -350.0f);
            Scene::set_hidden(h, true);
            m.at<uint8_t>(r + 0x21) = 1;
            m.at<uint8_t>(r) = 0;
            m.at<uint8_t>(kCarouselModelsLoaded) = 1;
            c++;
        }
        add_overlay_objects();
    }
    m.at<int32_t>(kCarouselPicked) = -1;
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
}

void Design::update_item_carousel()
{
    // DesignUI_UpdateItemCarousel (0x472c70): the researched items that fit the slot
    // turn round the model; the picked one flies into the pod
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (I(kSelectedSlot) == 0)
        return;
    const int e = I(kPlayer);
    const auto status = [&](int item) { return m.at<uint8_t>(item_rec(item) + 0x45 + static_cast<uint32_t>(e)); };
    const auto fits = [&](int item) {
        const uint8_t* d = shown_design();
        int chassis;
        std::memcpy(&chassis, d + 0x44, 4);
        return design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 1, e, *reinterpret_cast<const int16_t*>(d + 0x40));
    };
    if (!B(kPodHeld) && F(kCarouselOpen) != 0.0f) {
        I(kCarouselCount) = 0;
        I(kCarouselShown) = 0;
        for (int item = 1; item <= 0xc0; item++) {
            if (!fits(item))
                continue;
            if (status(item) == 5 && I(kCarouselCount) < kCarousel && B(carousel_rec(I(kCarouselCount)) + 0x21))
                I(kCarouselShown)++;
            I(kCarouselCount)++;
        }
        int placed = 0, c = 0;
        for (int item = 1; item <= 0xc0; item++) {
            if (!fits(item))
                continue;
            if (c >= kCarousel)
                break;
            const uint32_t r = carousel_rec(c);
            Handle& h = carousel_[c].h;
            I(r + 4) = item;
            if (status(item) == 5 && B(r + 0x21)) {
                if (!B(r)) {
                    Scene::set_hidden(h, false);
                    B(r) = 1;
                }
                const float shown = static_cast<float>(I(kCarouselShown));
                bool normal = true;
                if (c == I(kCarouselPicked)) {
                    if (F(kCarouselFlyIn) != 0.0f) {
                        normal = false;
                        fit_carousel_item();
                        // GetObjectProperties(g_DesignUI_SelectedPodObject) x 1024
                        if (selected_pod_) {
                            F(kFlyInTargetX) = selected_pod_->drawn[0] * 1024.0f;
                            F(kFlyInTargetY) = selected_pod_->drawn[1] * 1024.0f;
                            F(kFlyInTargetZ) = selected_pod_->drawn[2] * 1024.0f;
                        }
                        const float f = F(kCarouselFlyIn) / 1000.0f, g = 1.0f - f;
                        const float a = (static_cast<float>(placed) / shown) * 6.283f;
                        const double ang = static_cast<double>(F(kClock) + a);
                        const float z = g * F(kFlyInTargetZ) - f * 350.0f;
                        const float y = static_cast<float>(static_cast<double>(g) * F(kFlyInTargetY) +
                                                           (static_cast<double>(f) * 70.0 * std::cos(ang) - 15.0) * f);
                        const float x = static_cast<float>(static_cast<double>(g) * F(kFlyInTargetX) +
                                                           static_cast<double>(f) * 90.0 * std::sin(ang) * f);
                        Scene::set_position(h, x, y, z);
                        Scene::set_transparency(h, clamp_t(1.0f - F(kCarouselFlyIn) / 1000.0f));
                    } else if (I(kCarouselDir) == -1) {
                        normal = false; // (the picked one stays where it is while the carousel closes)
                    }
                }
                if (normal && F(kCarouselOpen) != 0.0f) {
                    Scene::set_transparency(h, clamp_t(1.0f - F(kCarouselOpen) / 1000.0f));
                    const float a = (static_cast<float>(placed) / shown) * 6.283f;
                    const double ang = static_cast<double>(F(kClock) + a);
                    Scene::set_position(h, static_cast<float>(std::sin(ang) * 90.0), static_cast<float>(std::cos(ang) * 70.0 - 15.0),
                                        50.0f - (F(kCarouselOpen) / 1000.0f) * 400.0f);
                }
                if (F(kOpenFrame) < 60.0f)
                    Scene::set_transparency(h, clamp_t(1.0f - F(kOpenFrame) / 60.0f));
                Scene::add_rotation(h, 0, 0.05f, 0);
                if (B(r + 0x21))
                    placed++;
            } else if (B(r) && B(r + 0x21)) {
                Scene::set_hidden(h, true);
                B(r) = 0;
            }
            c++;
        }
    }
    if (I(kSelectedSlot) != 0 && !B(kPodHeld) && F(kCarouselOpen) == 0.0f) {
        I(kCarouselCount) = 0;
        for (int item = 1; item <= 0xc0; item++) {
            if (!fits(item))
                continue;
            const int c = I(kCarouselCount);
            if (c < kCarousel && status(item) == 5 && B(carousel_rec(c) + 0x21) && B(carousel_rec(c))) {
                Scene::set_hidden(carousel_[c].h, true);
                B(carousel_rec(c)) = 0;
            }
            I(kCarouselCount)++;
        }
        if (B(kMakeEmptyHover)) {
            // the "make empty" row: the slot emptied
            uint8_t* d = shown_design();
            const int s = I(kSelectedSlot);
            d[s + 0x50] = 0;
            d[s + 0x5d] = 0;
            unit_design_recalc_stats(game_, e, -1, false, true);
        }
    }
}

bool Design::is_right_press_on_model()
{
    // DesignUI_IsRightPressOnModel (0x4744b0): a right press near the model's centre
    Memory& m = game_.mem;
    const int shown = m.at<int32_t>(kShownModel);
    if (shown == -1 || shown >= kModels || !models_[shown] || m.at<float>(kModelSwapOffset) != 0.0f ||
        m.at<uint8_t>(kRestoring))
        return false;
    const float* v = models_[shown]->drawn;
    const float k = -(scene_.focal / v[2]);
    const int W = scene_.dev().width();
    const float sx = ((k * v[0] + scene_.half_w) * 639.0f) / static_cast<float>(W - 1);
    const float sy = ((k * v[1] + scene_.half_h) * 639.0f) / static_cast<float>(W - 1);
    const float mx = static_cast<float>(m.at<int32_t>(kMouseX)), my = static_cast<float>(m.at<int32_t>(kMouseY));
    const float d = std::sqrt((sy - my) * (sy - my) + (sx - mx) * (sx - mx));
    const float lim = static_cast<float>((W * 0xa0 - 0xa0) / 0x27f);
    return d < lim && m.at<uint8_t>(kPressed) && m.at<uint8_t>(kRightDown);
}

void Design::button_anim(int button, float frame)
{
    // a pressed button's model: 6 / n for n < 100, 0xd / n - 100 below 200, 0xf / n -
    // 200 below 300
    Handle group;
    int n = button;
    if (button < 100) {
        group = Scene::sub_object(background_, 6);
    } else if (button < 200) {
        group = Scene::sub_object(background_, 0xd);
        n = button - 100;
    } else if (button < 300) {
        group = Scene::sub_object(background_, 0xf);
        n = button - 200;
    } else {
        return;
    }
    Scene::set_anim_frame(Scene::sub_object(group, n), frame);
}

void Design::update_scene()
{
    // DesignUI_UpdateScene (0x474610)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int race = *reinterpret_cast<int16_t*>(shown_design() + 0x40);
    if (I(kShownModel) != I(kWantedModel) || B(kDesignChanged)) {
        I(kModelSwapDir) = 1;
        I(kCarouselDir) = 0;
        F(kCarouselOpen) = 0.0f;
    }
    if (30.0f <= F(kPodHoldTicks)) {
        // a pod held: the carousel opens with the items of its slot
        I(kCarouselDir) = 1;
        F(kPodHoldTicks) = 0.0f;
        B(kPodHeld) = 0;
        if (B(kEditing) && I(kSelectedSlot) != 0 && any_item_fits(I(kSelectedSlot), 5)) {
            unload_carousel_models();
            load_carousel_models();
        }
    }
    if (B(kOpened)) {
        if (I(kCarouselDir) == -1) {
            F(kCarouselOpen) -= 140.0f;
            if (F(kCarouselOpen) <= 0.0f) {
                F(kCarouselOpen) = 0.0f;
                I(kCarouselDir) = 0;
            }
        } else if (I(kCarouselDir) == 1) {
            F(kCarouselOpen) += 140.0f;
            if (1000.0f <= F(kCarouselOpen))
                F(kCarouselOpen) = 1000.0f;
        }
        if (I(kModelSwapDir) == -1) {
            F(kModelSwapOffset) -= 40.0f;
            if (F(kModelSwapOffset) <= 0.0f) {
                B(kModelSlidIn) = 1;
                F(kModelSwapOffset) = 0.0f;
                I(kModelSwapDir) = 0;
            }
        } else if (I(kModelSwapDir) == 1) {
            F(kModelSwapOffset) += 40.0f;
            if (F(kModelSwapDistance) <= F(kModelSwapOffset)) {
                F(kModelSwapOffset) = F(kModelSwapDistance);
                if (!B(kClosing)) {
                    // the model slid away: the wanted one comes in
                    unload_carousel_models();
                    const int old = I(kShownModel);
                    if (old != -1 && B(model_rec(old) + 8) && B(model_rec(old) + 9)) {
                        Scene::set_hidden(models_[old], true);
                        B(model_rec(old) + 8) = 0;
                    }
                    I(kShownModel) = I(kWantedModel);
                    load_chassis_model(I(kShownModel));
                    bool restored = false;
                    if (B(kRestoring)) {
                        update_pod_visibility(race);
                        restored = B(kRestoring) != 0;
                    }
                    if (!restored) {
                        I(kModelSwapDir) = -1;
                        I(kSelectedPodIndex) = -1;
                        I(kPickedPodObject) = -1;
                    } else {
                        I(kModelSwapDir) = 0;
                        F(kModelSwapOffset) = 0.0f;
                    }
                }
            }
        }
        const int shown = I(kShownModel);
        if (B(kOpened) && shown != -1 && shown < kModels) {
            Scene::set_position(models_[shown], 0, -15.0f, (F(kModelSwapOffset) - 1400.0f) - F(kCarouselOpen));
            float t;
            if (!B(kClosing)) {
                t = F(kModelSwapOffset) / F(kModelSwapDistance);
                if (t < 0.01f)
                    t = 0.01f;
            } else {
                t = 1.0f - F(kOpenFrame) / 60.0f;
                if (t < 0.01f)
                    t = 0.01f;
            }
            if (0.95f < t)
                t = 1.0f;
            Scene::set_transparency(models_[shown], t);
        }
    }
    Scene::set_anim_frame(background_, F(kOpenFrame));
    B(kSceneDrawn) = 1;
    if (F(kOpenFrame) == 60.0f) {
        F(kBackgroundPulse) += 0.25f;
        if (10.0f <= F(kBackgroundPulse))
            F(kBackgroundPulse) = 0.0f;
    }
    Scene::set_anim_frame(child0_, F(kBackgroundPulse) + F(kOpenFrame));
    // the opening done: the screen is open (InitGameVariables in view 5)
    bool buttons;
    if ((B(kOpened) && !B(kClosing)) || F(kOpenFrame) < 60.0f) {
        buttons = B(kOpened) != 0;
    } else {
        B(kOpened) = 1;
        if (I(kViewMode) == 5) {
            init_game_variables(game_);
            B(kInitDone) = 0;
        }
        buttons = true;
    }
    if (buttons && !B(kClosing) && 60.0f <= F(kOpenFrame)) {
        // the pressed button goes down 7 frames a draw to 10 and back
        if (B(kButtonPressNew)) {
            B(kButtonPressNew) = 0;
            B(kButtonPressReturning) = 0;
            if (I(kPrevPressedButton) != -1)
                button_anim(I(kPrevPressedButton), 60.0f);
            I(kPrevPressedButton) = I(kPressedButton);
        }
        if (I(kPressedButton) != -1) {
            int32_t& f = I(kButtonPressFrame);
            if (!B(kButtonPressReturning)) {
                f += 7;
                if (f < 0xb) {
                    if (f == 10)
                        B(kButtonPressReturning) = 1;
                } else {
                    B(kButtonPressReturning) = 1;
                    f = 10;
                }
            } else if (f != 0) {
                f -= 7;
                if (f < 0)
                    f = 0;
            }
            button_anim(I(kPressedButton), static_cast<float>(f + 0x3c));
        }
    }
    const float L = B(kClosing) ? (F(kOpenFrame) / 60.0f + F(kOpenFrame) / 60.0f) - 1.0f : 1.0f;
    I(kLeftPanelW) = 0x7c;
    I(kLeftPanelX) = 5;
    I(kBottomRightPanelX) = 0x1d7;
    F(kSidePanelsY) = 209.0f - L * 117.0f;
    I(kBottomRightPanelW) = 0xa6;
    I(kBottomLeftPanelX) = 5;
    I(kBottomLeftPanelW) = 0xae;
    I(kRightPanelX) = 499;
    F(kSidePanelsH) = L * 234.0f;
    I(kRightPanelW) = 0x88;
    F(kBottomPanelsY) = 398.0f - L * 33.0f;
    F(kBottomPanelsH) = L * 72.0f;
    F(kTopPanelX) = 320.0f - L * 160.0f;
    F(kTopPanelY) = 51.0f - L * 29.0f;
    F(kTopPanelW) = L * 320.0f;
    F(kTopPanelH) = L * 57.0f;
    F(kBottomRightPanelY) = F(kBottomPanelsY);
    F(kBottomRightPanelH) = F(kBottomPanelsH);
    Scene::set_transparency(child0_, F(kOpenFrame) <= 30.0f ? clamp_t(1.35f - (F(kOpenFrame) + F(kOpenFrame)) / 60.0f) : 0.01f);
    const float a = B(kClosing) ? 0.0f : 1.0f - F(kOpenFrame) / 60.0f;
    const auto bright = [&](int k) { return F(kBrightness + static_cast<uint32_t>(k) * 4); };
    const float out_a = a * 225.0f + 30.0f, fill_a = a * 155.0f + 100.0f;
    if (30.0f < F(kOpenFrame) || !B(kClosing)) {
        const auto panel = [&](int k, float x, float y, float w, float h) {
            prims_.set_panel(k, kPanels, x, y, w, h, false, {0, bright(k) * 54.0f, bright(k) * 90.0f, fill_a},
                             {0, bright(k) * 90.0f, bright(k) * 130.0f, out_a}, 0.005f, 0.005f);
        };
        panel(0, static_cast<float>(I(kLeftPanelX)), F(kSidePanelsY), static_cast<float>(I(kLeftPanelW)), F(kSidePanelsH));
        panel(1, static_cast<float>(I(kBottomRightPanelX)), F(kBottomRightPanelY), static_cast<float>(I(kBottomRightPanelW)),
              F(kBottomRightPanelH));
        panel(2, static_cast<float>(I(kBottomLeftPanelX)), F(kBottomPanelsY), static_cast<float>(I(kBottomLeftPanelW)),
              F(kBottomPanelsH));
        panel(3, static_cast<float>(I(kRightPanelX)), F(kSidePanelsY), static_cast<float>(I(kRightPanelW)), F(kSidePanelsH));
        panel(4, F(kTopPanelX), F(kTopPanelY), F(kTopPanelW), F(kTopPanelH));
    }
    if (B(kOpened) && is_right_press_on_model()) {
        I(kDragLastX) = I(kMouseX);
        I(kDragLastY) = I(kMouseY);
        B(kModelDragging) = 1;
    }
    F(kModelSpinX) *= 0.8f;
    F(kModelSpinY) *= 0.8f;
    bool check_dir = true;
    if (0.0f < F(kCarouselFlyIn)) {
        F(kCarouselFlyIn) -= 140.0f;
        if (F(kCarouselFlyIn) < 0.0f) {
            // the item is in: the carousel closes
            F(kCarouselFlyIn) = 0.0f;
            B(kFlyInDone) = 1;
        } else {
            check_dir = B(kFlyInDone) != 0;
        }
    } else {
        check_dir = B(kFlyInDone) != 0;
    }
    if (check_dir && I(kCarouselDir) == 1 && I(kCarouselPicked) != -1) {
        B(kFlyInDone) = 0;
        I(kCarouselDir) = -1;
    }
    if (B(kReleased) && I(kCarouselDir) == 1) {
        if (I(kCarouselPicked) == -1)
            I(kCarouselDir) = -1;
        if (I(kCarouselDir) == 1 && I(kCarouselPicked) != -1 && F(kCarouselFlyIn) == 0.0f && F(kCarouselOpen) == 1000.0f)
            F(kCarouselFlyIn) = 1000.0f;
    }
    if (B(kOpened) && !B(kClosing) && B(kModelSlidIn))
        Scene::set_position(background_, 0, 0, F(kModelSwapOffset) - 650.0f);
    if (B(kReleased) && B(kPodHeld))
        B(kPodHeld) = 0;
    if (B(kEditing) && I(kSelectedSlot) != 0 && any_item_fits(I(kSelectedSlot), 5)) {
        update_item_carousel();
        update_carousel_hover();
    }
    if (B(kPlayOpening)) {
        Scene::set_position(child0_, F(kChild0BaseX), F(kChild0BaseY), (1.0f - F(kOpenFrame) / 60.0f) * 1000.0f + F(kChild0BaseZ));
        Scene::set_transparency(child0_, clamp_t(1.0f - F(kOpenFrame) / 60.0f));
    }
    // the camera
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f;
    const float hh = B(kPlayOpening) ? 250.0f - (F(kOpenFrame) * 10.0f) / 60.0f : 240.0f;
    scene_.half_w = (static_cast<float>(scene_.dev().width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(scene_.dev().height() - 1) * hh) / 479.0f;
    {
        const double c = static_cast<double>(F(kClock) * 20.0f);
        float v[3] = {static_cast<float>(std::sin(c) * 300.0), static_cast<float>(std::cos(c) * 200.0), -350.0f};
        Scene::set_light_vector(Scene::sub_object(background_, 6), orange_light_, v);
        const double c2 = static_cast<double>(F(kClock) * 20.0f) + 1.57075;
        v[0] = static_cast<float>(std::sin(c2) * 300.0);
        v[1] = static_cast<float>(std::cos(c2) * 200.0);
        Scene::set_light_vector(scene_.world_object(), blue_light_, v);
    }
    if (F(kModelSwapOffset) == F(kModelSwapDistance)) {
        B(kDesignChanged) = 0;
        update_button_textures();
    }
    {
        // sub-object 7 (the way to the planet's screen) off where the screen came from
        // or goes to the colony (view 9)
        const Handle seven = Scene::sub_object(background_, 7);
        bool show;
        if (B(kOpened) && !B(kClosing))
            show = false;
        else if (B(kClosing))
            show = I(kCloseToView) != 9 && (B(kOpened) || I(kCameFromView) != 9);
        else
            show = I(kCameFromView) != 9;
        Scene::set_hidden(seven, !show);
    }
    {
        const int c = ftol(F(kOpenFrame) / 60.0f * 128.0f);
        const uint32_t colour = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                                static_cast<uint32_t>(0xff - c) | 0xff000000u;
        draw_.fullscreen(0x34, colour); // UIImage_DrawFullscreen(0x34)
    }
    scene_.render(false);
    if (I(kShownModel) != -1)
        update_pods(race, I(kShownModel));
    // the model turned: dragged with the right button, else slowly on its own
    const int shown = I(kShownModel);
    const auto spin = [&](float sx, float sy) {
        if (shown < 0 || shown >= kModels || !models_[shown])
            return;
        float cur[9];
        std::memcpy(cur, models_[shown]->rot, sizeof cur); // GetObjectMatrix
        compose_rotation(cur, model_matrix_[shown], sx, sy);
        std::memcpy(models_[shown]->rot, model_matrix_[shown], sizeof cur); // Object_SetRotationMatrix
    };
    bool idle = false;
    if (!B(kReleased) && B(kModelDragging)) {
        if (B(kOpened) && shown != -1) {
            spin(F(kModelSpinX), F(kModelSpinY));
            const int dx = I(kDragLastX) - I(kMouseX), dy = I(kDragLastY) - I(kMouseY);
            I(kDragLastX) = I(kMouseX);
            I(kDragLastY) = I(kMouseY);
            F(kModelSpinX) = static_cast<float>(F(kModelSpinX) * 0.9 + (static_cast<float>(dx) / 30.0f) * 0.1);
            F(kModelSpinY) = static_cast<float>(F(kModelSpinY) * 0.9 + (static_cast<float>(dy) / 30.0f) * 0.1);
        }
    } else {
        if (B(kReleased) && B(kModelDragging))
            B(kModelDragging) = 0;
        if (B(kOpened)) {
            if (shown != -1)
                spin(F(kModelSpinX), F(kModelSpinY));
            idle = true;
        }
    }
    if (idle && B(kOpened) && shown != -1)
        spin(0.002f, 0.0f);
    if (B(0x6ca1f8)) { // g_UIPanel_Effects: the panels' lines
        const float t = F(kPanelsTime);
        const auto line = [&](int k, int x, int y, int w, int h, float tt, int kind) {
            prims_.draw_polygon(x, y, w, h, 0, ftol(bright(k) * 54.0f), ftol(bright(k) * 90.0f), ftol(fill_a), tt, kind);
        };
        const int x[5] = {I(kLeftPanelX), I(kBottomRightPanelX), I(kBottomLeftPanelX), I(kRightPanelX), ftol(F(kTopPanelX))};
        const int y[5] = {ftol(F(kSidePanelsY)), ftol(F(kBottomRightPanelY)), ftol(F(kBottomPanelsY)), ftol(F(kSidePanelsY)),
                          ftol(F(kTopPanelY))};
        const int w[5] = {I(kLeftPanelW), I(kBottomRightPanelW), I(kBottomLeftPanelW), I(kRightPanelW), ftol(F(kTopPanelW))};
        const int h[5] = {ftol(F(kSidePanelsH)), ftol(F(kBottomRightPanelH)), ftol(F(kBottomPanelsH)), ftol(F(kSidePanelsH)),
                          ftol(F(kTopPanelH))};
        const double speed[5] = {1.0, 0.5, 1.0 / 1.5, 1.8, 1.2};
        for (int k = 0; k < 5; k++)
            line(k, x[k], y[k], w[k], h[k], static_cast<float>(std::fmod(static_cast<double>(t) * speed[k], 1.0)), 0);
        for (int k = 0; k < 5; k++) {
            const float flash = F(kFlash + static_cast<uint32_t>(k) * 4);
            if (flash != 0.0f)
                line(k, x[k], y[k], w[k], h[k], 1.0f - flash, I(kFlashKind + static_cast<uint32_t>(k) * 4));
        }
    }
    B(kRestoring) = 0;
}

void Design::draw()
{
    // DesignUI_Draw (0x47c610)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    update_scene();
    if (m.at<uint8_t>(kReleased))
        m.at<uint8_t>(kSlotItemMenuOpen) = 0;
    const int race = *reinterpret_cast<int16_t*>(shown_design() + 0x40);
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing)) {
        update_pod_visibility(race);
        return;
    }
    // the list's scroll bar, when the list is longer than its 15 rows
    const int count = I(kListCount);
    const int knob = count > 0xf ? 0xdb6 / count : 0;
    if (count > 0xf && knob < 0xea) {
        const int off = ((0xea - knob) * I(kListScroll)) / (count - 0xf);
        const float a = 1.0f - m.at<float>(kOpenFrame) / 60.0f;
        const int out_a = ftol(a * 225.0f + 30.0f), fill_a = ftol(a * 155.0f + 100.0f);
        const float sby = static_cast<float>(I(kScrollBarY));
        prims_.panel(I(kScrollBarX), ftol(sby), 10, 0xea, 0, 0x36, 0x5a, fill_a, 0, 0x5a, 0x82, out_a, false);
        prims_.panel(I(kScrollBarX) + 1, ftol(static_cast<float>(off) + sby + 1.0f), 8, knob - 2, 0, 0x36, 0x5a, fill_a, 0, 0x5a,
                     0x82, out_a, false);
        hide_ui_element(game_, 10);
    } else {
        show_ui_element(game_, 10);
    }
    update_pod_picking(race);
    update_carousel_hover();
}

// ---- the texts ----

void Design::draw_texts()
{
    // DesignUI_DrawTexts (0x479f00): the list, the design's values, the slots (or the
    // carousel's items), the name's edit and the menus' panels. The rows come in with
    // g_DesignUI_RowReveal as the colour multiplier.
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto mult = [&](int row) {
        const int v = I(kRowReveal + static_cast<uint32_t>(row) * 4);
        I(kMult) = v < 0 ? 0 : v;
    };
    const auto txt = [&](const std::string& s, int x, int y, int len, int font, int flags, int colour) {
        text_.draw(s.c_str(), x, y, len, font, flags, colour);
    };
    const auto num = [&](int v, int x, int y, int len, int font, int flags, int colour) { // DrawInt
        txt(std::to_string(v), x, y, len, font, flags, colour);
    };
    const auto label = [&](int n, uint32_t tail) { // GetStringFromID(5, 2, n) + the data's ":" string
        return game_.text.get(5, 2, n) + mem_cstr(m, tail, 16);
    };
    const auto name_of = [&](int item) { return mem_cstr(m, item_rec(item), 0x40); };
    uint8_t* d = shown_design();
    const int race = *reinterpret_cast<int16_t*>(d + 0x40);
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int e = I(kPlayer);
    // the slot type's name: of the wanted model's layout (the original's), -1 past the table
    const auto type_name = [&](int slot) {
        const int set = I(kRaceSlotSet + static_cast<uint32_t>(race) * 4);
        const int type = I(layout_rec(set, I(kWantedModel), slot));
        int k = 0;
        for (uint32_t a = kSlotTypes; a < 0x6be3b0; a += 0x54, k++)
            if (m.at<int32_t>(a) == type)
                return mem_cstr(m, kSlotTypes + 4 + static_cast<uint32_t>(k) * 0x54, 0x50);
        return mem_cstr(m, kSlotTypes + 4 - 0x54, 0x50);
    };
    if (!B(kClosing)) {
        // the list
        const int scroll = I(kListScroll);
        for (int i = scroll + 1; i <= I(kListCount) && i <= I(kListScroll) + 0xf; i++) {
            const uint8_t* ld = player_design(list_.at(static_cast<std::size_t>(i)));
            int hull;
            std::memcpy(&hull, ld + 0x48, 4);
            const int colour = m.at<uint8_t>(item_rec(hull) + 0x26) || ld[0x19] ? 0xc : 1;
            const int row = i - I(kListScroll) - 1;
            if (row < 0xf)
                mult(row);
            else
                I(kMult) = 100;
            if (I(kEditMode) != 0)
                I(kMult) = 0x32;
            txt(reinterpret_cast<const char*>(ld), I(kListX), I(kListY) + row * 15, 0x10, 2, 4, colour);
            I(kMult) = 100;
        }
        const int pos = I(kListPos);
        if (I(kEditMode) == 0 && I(kListScroll) + 1 <= pos && pos <= I(kListCount) && pos <= I(kListScroll) + 0xf && B(kOpened))
            draw_ui_box_type2(game_, scene_.dev(), I(kListX) - 5, I(kListY) + (pos - I(kListScroll)) * 15 - 0x12, 0x72, 0xd, 0x22);
        mult(8);
        I(kWantedModel) = I(chassis_rec(chassis) + 8); // the model follows the shown design
        txt(label(1, 0x6c7b7c), I(kLabelX), I(kNameY), 7, 2, 4, 1);
        mult(9);
        if (!B(kTextEditActive) || I(kTextEditField) != 0x33)
            txt(reinterpret_cast<const char*>(d), I(kNameX), I(kNameY), 0x10, 2, 4, 2);
        mult(10);
        txt(label(2, 0x6c7b80), I(kLabelX), I(kValueY), 7, 2, 4, 1);
        mult(11);
        if (d[0x37]) {
            txt(mem_cstr(m, 0x6c7b84, 8), I(kNameX), I(kValueY), 4, 2, 4, 2);
        } else {
            float f;
            std::memcpy(&f, d + 0x3c, 4);
            const double v = d[0x38] ? (static_cast<double>(f) * 100.0 + 0.5) / 4.0 : static_cast<double>(f) * 100.0 + 0.5;
            num(ftol(v), I(kNameX), I(kValueY), 4, 2, 4, 2);
        }
        int32_t v32;
        mult(12);
        txt(label(3, 0x6c7b88), I(kLabelX), I(kValueY) + 0xf, 0xa, 2, 4, 1);
        mult(13);
        std::memcpy(&v32, d + 0x2c, 4);
        num(v32, I(kLabelX) + 0x46, I(kValueY) + 0xf, 5, 2, 4, 2);
        mult(12);
        txt(label(4, 0x6c7b8c), I(kLabelX), I(kValueY) + 0x1e, 0xa, 2, 4, 1);
        mult(13);
        std::memcpy(&v32, d + 0x30, 4);
        num(v32, I(kLabelX) + 0x46, I(kValueY) + 0x1e, 5, 2, 4, 2);
        mult(0);
        txt(label(5, 0x6c7b90), 0xa8, 0x1b, 6, 2, 4, 1);
        mult(1);
        int hull;
        std::memcpy(&hull, d + 0x48, 4);
        txt(name_of(hull), 0xd7, 0x1b, 0x10, 2, 4, 2);
        mult(2);
        txt(label(6, 0x6c7b94), 0x147, 0x1b, 0x10, 2, 4, 1);
        mult(3);
        std::memcpy(&v32, d + 0x20, 4);
        num(ftol(static_cast<double>(v32) / 0.03 / 1000.0 / 50.0), 0x1a7, 0x1b, 8, 2, 6, 2);
        mult(4);
        txt(label(7, 0x6c7b98), 0xa8, 0x2a, 0xe, 2, 4, 1);
        mult(5);
        std::memcpy(&v32, d + 0x24, 4);
        num(v32, 0xd7, 0x2a, 0xa, 2, 4, 2);
        mult(6);
        txt(label(8, 0x6c7ba0), 0x147, 0x2a, 0x13, 2, 4, 1);
        mult(7);
        num(design_count_units(game_, e, 0, I(kSelectedDesign)), 0x1bd, 0x2a, 4, 2, 6, 2);
        const uint8_t tanks = player_design(I(kSelectedDesign))[0x28];
        if (tanks > 0) {
            txt(label(9, 0x6c7ba4), 0x147, 0x39, 0x13, 2, 4, 1);
            mult(7);
            num(tanks, 0x1bd, 0x39, 4, 2, 6, 2);
        }
        mult(7);
        const int sel = I(kSelectedSlot);
        if (sel > 0) {
            txt(label(0xa, 0x6c7ba8), 0x1ea, I(kNameY), 6, 2, 4, 1);
            mult(8);
            txt(type_name(sel), 0x208, I(kNameY), 0x10, 2, 4, 2);
            const int item = d[sel + 0x50];
            if (item > 0) {
                int cap = design_slot_capacity(game_, race, chassis, sel);
                const int max = m.at<uint8_t>(item_rec(item) + 0x24);
                if (max < cap) // (min of the two)
                    cap = max;
                mult(9);
                txt(label(0xb, 0x6c7bac), 0x1ea, I(kValueY), 5, 2, 4, 1);
                mult(10);
                txt(name_of(item), 0x208, I(kValueY), 0x10, 2, 4, 2);
                mult(11);
                txt(label(0xc, 0x6c7bb0), 0x1ea, I(kValueY2), 6, 2, 4, 1);
                mult(12);
                num(d[sel + 0x5d], 0x212, I(kValueY2), 2, 2, 4, 2);
                mult(13);
                txt(label(0xd, 0x6c7bb4), 0x230, I(kValueY2), 4, 2, 4, 1);
                mult(14);
                num(cap, 0x24f, I(kValueY2), 2, 2, 4, 2);
            } else {
                mult(9);
                txt(label(0xb, 0x6c7bb8), 0x1ea, I(kValueY), 5, 2, 4, 1);
                mult(10);
                txt(mem_cstr(m, 0x6c7bbc, 8), 0x208, I(kValueY), 0x10, 2, 4, 2);
                mult(11);
                txt(label(0xc, 0x6c7bc0), 0x1ea, I(kValueY2), 6, 2, 4, 1);
                mult(12);
                txt(mem_cstr(m, 0x6c7bc4, 8), 0x212, I(kValueY2), 2, 2, 4, 2);
                mult(13);
                txt(label(0xd, 0x6c7bc8), 0x230, I(kValueY2), 4, 2, 4, 1);
                mult(14);
                txt(mem_cstr(m, 0x6c7bcc, 8), 0x24f, I(kValueY2), 2, 2, 4, 2);
            }
        } else {
            txt(label(0xa, 0x6c7bd0), 0x1ea, I(kNameY), 4, 2, 4, 1);
            mult(8);
            txt(mem_cstr(m, 0x6c7bd4, 8), 0x208, I(kNameY), 0x10, 2, 4, 2);
            mult(9);
            txt(label(0xb, 0x6c7bd8), 0x1ea, I(kValueY), 5, 2, 4, 1);
            mult(10);
            txt(name_of(hull), 0x208, I(kValueY), 0x10, 2, 4, 2);
        }
        I(kMult) = 100;
    }
    if (B(kOpened)) {
        if (B(kClosing))
            return;
        B(kPickSlotFromList) = 0;
        disable_ui_element_range(game_, 0x33, 0x52);
        const int X = I(kSlotListX), Y = I(kSlotListY);
        const float ratio = F(kModelSwapOffset) / F(kModelSwapDistance);
        if (F(kCarouselOpen) == 0.0f) {
            // the slots: the item and its count (or the slot's type), the - and +
            // buttons and their sprites, all sliding in with the model
            for (int k = 1; k <= slot_count(race, chassis); k++) {
                const int y = Y + 15 * k;
                const int item = d[k + 0x50];
                if (item > 0) {
                    const float t = (1.0f - ratio) * 16.0f;
                    if (1.0f <= t)
                        txt(name_of(item), ftol(ratio * 50.0f + static_cast<float>(X) - 4.0f), y + 5, ftol(t), 2, 4, 1);
                    int cap = design_slot_capacity(game_, race, chassis, k);
                    const int max = m.at<uint8_t>(item_rec(item) + 0x24);
                    if (max < cap)
                        cap = max;
                    const int count = d[k + 0x5d];
                    const int colour = count >= cap ? 0x22 : 1;
                    const int digits = count < 10 ? 1 : 2;
                    if (ratio < 0.6f) {
                        const int x = ftol(static_cast<float>(X - (digits * 6) / 2 + 0x6c) - ratio * 35.0f);
                        if (count > 0)
                            num(count, x, y + 5, 2, 2, 4, colour);
                        else
                            txt(mem_cstr(m, 0x6c7bdc, 4), x, y + 5, 2, 2, 4, 2);
                    }
                    const bool buttons = I(kEditMode) != 0 && cap > 1;
                    if (buttons) {
                        hide_ui_element(game_, 0x33 + 2 * k);
                        hide_ui_element(game_, 0x34 + 2 * k);
                    }
                    if (ratio < 0.8f) {
                        draw_.sprite_frame(kSpriteTable, buttons ? 1 : 3, 1, ftol(static_cast<float>(X + 0x5c) - ratio * 35.0f), y + 4);
                        if (ratio < 0.2f)
                            draw_.sprite_frame(kSpriteTable, buttons ? 2 : 4, 1, ftol(static_cast<float>(X + 0x73) - ratio * 35.0f),
                                               y + 4);
                    }
                } else {
                    const float t = (1.0f - ratio) * 13.0f;
                    if (1.0f <= t)
                        txt(type_name(k), ftol(ratio * 50.0f + static_cast<float>(X) - 4.0f), y + 5, ftol(t), 2, 4, 0xc);
                    const float t2 = (1.0f - ratio) * 5.0f;
                    if (1.0f <= t2)
                        txt(game_.text.get(5, 2, 0xe), ftol((static_cast<float>(X + 0x5a) - ratio * 35.0f) + 4.0f), y + 5, ftol(t2), 2,
                            4, 2);
                }
            }
            if (!B(kPickSlotFromList) && I(kSelectedSlot) != 0)
                draw_ui_box_type3(game_, scene_.dev(), X - 7, Y + 15 * I(kSelectedSlot) + 2, 0x84, 0xd, 1);
        } else {
            // the carousel's items as a list, the one under the mouse lit; the last row
            // empties the slot
            for (int i = 0; i < I(kCarouselCount) && i < kCarousel; i++) {
                const uint32_t r = carousel_rec(i);
                if (B(r + 0x21) && B(r + 0x20)) {
                    remove_light(carousel_[i].h, carousel_[i].light);
                    B(r + 0x20) = 0;
                }
            }
            B(kCarouselHovering) = 0;
            int last = -2;
            const int mx = I(kMouseX), my = I(kMouseY);
            for (int i = 0; i < I(kCarouselCount) && i < kCarousel; i++) {
                const uint32_t r = carousel_rec(i);
                const int y = Y + 15 * (i + 1);
                if (!B(r))
                    continue;
                const std::string name = name_of(I(r + 4));
                txt(name, X, y + 5, static_cast<int>(name.size()), 2, 4, 2);
                if (y < my && my <= y + 0xf && X < mx && mx < X + 0x73 && !B(kCarouselHovering) && F(kCarouselOpen) == 1000.0f &&
                    F(kCarouselFlyIn) == 0.0f) {
                    show_carousel_tooltip(i);
                    draw_ui_box_type3(game_, scene_.dev(), X - 3, y + 2, 0x73, 0xd, 1);
                }
                last = i;
            }
            const int y = Y + 15 * (last + 3);
            txt(game_.text.get(5, 2, 0xf), X, y + 5, 0xe, 2, 4, 2);
            if (y < my && my <= y + 0xf && X < mx && mx < X + 0x73) {
                draw_ui_box_type3(game_, scene_.dev(), X - 3, y + 2, 0x73, 0xd, 2);
                B(kMakeEmptyHover) = 1;
            } else {
                B(kMakeEmptyHover) = 0;
            }
        }
        if (B(kTextEditActive) && I(kTextEditField) == 0x33)
            draw_text_edit(game_, draw_, text_);
        // the menus' panels (layer 2: under the menus' texts)
        const auto menu_panel = [&](int x, int y, int w, int h) {
            I(kLayer) = 2;
            prims_.panel(x, y, w, h, 0, 0xa, 0, 0x3c, 0, 5, 0, 0x1e, false);
            I(kLayer) = 1;
        };
        const auto fitting = [&] {
            int n = 0;
            for (int item = 0; item <= 0xc0; item++)
                if (design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 5, e, race))
                    n++;
            return n;
        };
        if (B(kItemMenuOpen))
            menu_panel(I(kSellMenuX) - 6, I(kSellMenuY) - 2, 0x82, fitting() * 13 + 4);
        if (B(kSlotItemMenuOpen))
            menu_panel(I(kSlotItemMenuX) - 6, Y + 15 * I(kSelectedSlot), 0x82, fitting() * 13 + 4);
        if (B(kChassisMenuOpen)) {
            int n = 0;
            for (int c = 1; c <= 24; c++) {
                const int hull = I(chassis_rec(c) + 0xc);
                if (m.at<uint8_t>(item_rec(hull) + 0x45 + static_cast<uint32_t>(e)) == 5 && m.at<uint8_t>(item_rec(hull) + 0x26) == 0)
                    n++;
            }
            menu_panel(I(kSellMenuX) - 6, I(kSellMenuY) - 2, 0x82, n * 13 + 4);
        }
        if (B(kSellMenuOpen))
            menu_panel(I(kSellMenuX) - 6, I(kSellMenuY) - 2, static_cast<int>(sell_text().size()) * 6 + 10, 0x11);
        if (B(kNewVersionMenuOpen)) {
            const bool single = player_design(I(kSelectedDesign))[0x37] != 0;
            const std::string line = new_version_line();
            const std::string first = game_.text.get(0x11, 3, 0x20); // g_DesignUI_NewVersionText
            const int len = single ? 0 : static_cast<int>(line.size());
            const int chars = len > static_cast<int>(first.size()) ? len : static_cast<int>(first.size());
            I(kNewVersionMenuChars) = chars;
            menu_panel(I(kSellMenuX) - 6, I(kSellMenuY) - 2, chars * 8 + 10, (single ? 1 : 2) * 15 + 4);
        }
    }
    if (B(kClosing))
        return;
    const float t = F(kOpenFrame) / 60.0f;
    if (t != 1.0f && t != 0.0f && !B(kOpened)) {
        // the panels' laser boxes in 0x4c grey: each from its own corner of the screen,
        // the last (the middle panel) from the top's middle
        const auto box = [&](int ox, int oy, int x, int y, int w, int h) {
            I(0x8f6e78) = ox; // g_UILaserBox_OriginX
            I(0x8f6e74) = oy;
            ui_laser_box(game_, draw_, assets_, x, y, w, h, 0x4c, 0x4c, 0x4c, t);
        };
        box(0, 0, I(0x830df0), ftol(F(0x830db0)), I(0x830da0), ftol(F(0x830dac)));
        box(0x27f, 0x1df, I(0x830ec0), ftol(F(0x830ea0)), I(0x830e38), ftol(F(0x830ebc)));
        box(0, 0x1df, I(0x830ec4), ftol(F(0x830e9c)), I(0x830e40), ftol(F(0x830eb8)));
        box(0x27f, 0, I(0x830db4), ftol(F(0x830db0)), I(0x830da0), ftol(F(0x830dac)));
        const int h = ftol(F(0x830db8)), w = ftol(F(0x830bd0)), y = ftol(F(0x830de8)), x = ftol(F(0x830df4));
        box(0x140, 0, x, y, w, h);
    }
    if (F(kOpenFrame) != 60.0f)
        ui_spark_draw(game_, draw_);
}

void Design::draw_menus()
{
    // DesignUI_DrawMenus (0x47bff0): the menus' texts, the one under the mouse lit
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!B(kOpened) || B(kClosing))
        return;
    const uint8_t* d = shown_design();
    int chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    const int race = *reinterpret_cast<const int16_t*>(d + 0x40);
    const int e = I(kPlayer);
    const int hover = I(kMenuHover);
    const auto txt = [&](const std::string& s, int x, int y, int len, int font, int colour) {
        text_.draw(s.c_str(), x, y, len, font, 4, colour);
    };
    if (B(kItemMenuOpen)) {
        int y = 0;
        for (int item = 0; item <= 0xc0; item++)
            if (design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 5, e, race)) {
                txt(mem_cstr(m, item_rec(item), 0x40), I(kSellMenuX), y + 3 + I(kSellMenuY), 0x10, 2, item == hover ? 2 : 1);
                y += 0xd;
            }
    }
    if (B(kSlotItemMenuOpen)) {
        int y = 0;
        for (int item = 0; item <= 0xc0; item++)
            if (design_item_fits_slot(game_, chassis, item, I(kSelectedSlot), 5, e, race)) {
                txt(mem_cstr(m, item_rec(item), 0x40), I(kSlotItemMenuX), y + I(kSelectedSlot) * 0xf + 5 + I(kSlotListY), 0x10, 2,
                    item == hover ? 2 : 1);
                y += 0xd;
            }
    }
    if (B(kChassisMenuOpen)) {
        int y = 0;
        for (int c = 1; c <= 24; c++) {
            const int hull = I(chassis_rec(c) + 0xc);
            if (m.at<uint8_t>(item_rec(hull) + 0x45 + static_cast<uint32_t>(e)) == 5 && m.at<uint8_t>(item_rec(hull) + 0x26) == 0) {
                txt(mem_cstr(m, item_rec(hull), 0x40), I(kSellMenuX), y + 3 + I(kSellMenuY), 0x10, 2, c == hover ? 2 : 1);
                y += 0xd;
            }
        }
    }
    if (B(kSellMenuOpen))
        txt(sell_text(), I(kSellMenuX), I(kSellMenuY) + 3, 0x28, 2, hover == 1 ? 2 : 1);
    if (B(kNewVersionMenuOpen)) {
        const bool single = player_design(I(kSelectedDesign))[0x37] != 0;
        const int rows = single ? 1 : 2;
        int y = 0xf;
        for (int r = 1; r <= rows; r++, y += 0xf) {
            // the cost line is the second row (the first, for a single unit)
            const std::string s = (r == 2 || (single && r == 1)) ? new_version_line() : game_.text.get(0x11, 3, 0x20);
            txt(s, I(kSellMenuX), y - 0xc + I(kSellMenuY), static_cast<int>(s.size()), 3, r == hover ? 2 : 1);
        }
    }
}

} // namespace ig2::ui
