// The trade screen's scene (the background, the offer's model) and its drawing
// (TradeUI_BuildScene, TradeUI_UpdateScene, TradeUI_Draw, TradeUI_DrawTexts,
// RefreshTradeUI, DrawTradeUITooltip, HandleTradeUIMouseInput's texts, the ticker).
#include "ui/trade.h"

#include "ui/assets.h"
#include "ui/draw2d.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/trade_globals.h"
#include "ui/uibox.h"
#include "ui/uiprim.h"

#include "core/designs.h"
#include "core/economy.h"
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

namespace {

void draw_int(Text& text, int v, int x, int y, int len, int font, int flags, int colour) // DrawInt
{
    const std::string s = std::to_string(v);
    text.draw(s.c_str(), x, y, len, font, flags, colour);
}

void set_viewport(Memory& m, int l, int r, int t, int b)
{
    m.at<int32_t>(kVpLeft) = l;
    m.at<int32_t>(kVpRight) = r;
    m.at<int32_t>(kVpTop) = t;
    m.at<int32_t>(kVpBottom) = b;
    m.at<int32_t>(kVpWidth) = r - l + 1;
    m.at<int32_t>(kVpHeight) = b - t + 1;
}

} // namespace

// ---- the overlays ----

void Trade::add_overlay_objects()
{
    // UI_AddStatusIconsObject, the empty object (TradeUI_EmptyCallback, a bare ret),
    // UI_AddLayer1Object, the texts (TradeUI_DrawTexts), UI_AddLayer2Object, the
    // planet and pod lists (RefreshTradeUI), UI_AttachStatusTextOverlay
    Model* world = scene_.world_model();
    overlay_[1] = scene_.create_empty(world);
    overlay_[1]->callback = [this] { top_bar_.draw_status_icons(); };
    empty_object_ = scene_.create_empty(world);
    overlay_[2] = scene_.create_empty(world);
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    texts_object_ = scene_.create_empty(world);
    texts_object_->callback = [this] { draw_texts(); };
    overlay_[3] = scene_.create_empty(world);
    overlay_[3]->callback = [this] { prims_.draw_layer(2); };
    refresh_object_ = scene_.create_empty(world);
    refresh_object_->callback = [this] { refresh(); };
    overlay_[4] = scene_.create_empty(world);
    overlay_[4]->callback = [this] { top_bar_.draw_status_texts(); };
}

void Trade::remove_overlay_objects()
{
    // UI_CleanupGlobalObjects1 / 2, and the screen's callback objects
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(empty_object_);
    Scene::unregister(texts_object_);
    Scene::unregister(refresh_object_);
}

// ---- the scene ----

void Trade::build_scene()
{
    // TradeUI_BuildScene (0x648670)
    Memory& m = game_.mem;
    assets_.vector_folder = "vector\\trade\\";
    assets_.texture_folder = "textures\\trade\\";
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : overlay_)
        h = {};
    empty_object_ = texts_object_ = refresh_object_ = preview_ = preview_pool_ = {};
    pool_model_.reset();
    m.at<uint8_t>(kPreviewShown) = 0;
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddTintQuadObject
    background_ = scene_.create_scaled(scene_.load_model("tozs1bck.xvb"), world, 1.15f); // 0x3f933333
    Scene::set_world(background_, false);
    Scene::set_position(background_, 0, 15.0f, -650.0f);
    Scene::set_rotation(background_, 0, 0, 0);
    child0_ = Scene::sub_object(background_, 0); // g_TradeUI_BackgroundChild0
    Scene::force_on(child0_, 0x40);
    // g_UnusedVec (30, 25, -210); the viewport is the whole screen
    scene_.near_z = 0.1f; // g_Render_NearZ
    const int sw = m.at<int32_t>(kScreenW), sh = m.at<int32_t>(kScreenH);
    set_viewport(m, 0, (sw * 0x27f - 0x27f) / 0x27f, 0, (sh * 0x1df - 0x1df) / 0x1df);
    m.at<float>(kOpenFrame) = m.at<uint8_t>(kPlayOpening) ? 0.0f : 50.0f;
    const Handle top = scene_.world_object();
    ambient_light_ = scene_.add_light(top, 0, 0x141414, nullptr);
    {
        const float v[3] = {0, 0, -10.0f};
        grey_light_ = scene_.add_light(top, 1, 0x808080, v);
    }
    {
        const float v[3] = {200.0f, 0, -650.0f};
        orange_light_ = scene_.add_light(top, 1, 0x7f5d00, v);
        blue_light_ = scene_.add_light(top, 1, 0x4e7f, v);
    }
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    add_overlay_objects();
    pool_model_ = scene_.create_empty_model(); // g_TradeUI_PreviewPool
    preview_pool_ = scene_.create_scaled(pool_model_, world, 1.0f);
    overlay_[5] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[5]->callback = [this] { prims_.draw_layer(3); };
    m.at<uint8_t>(kRefreshFlag) = 1;
}

void Trade::set_goods_visibility(int sub, int part, bool on)
{
    // SetTradeUIObjectVisibility (0x646b00): a part of the background's goods
    const Handle h = Scene::sub_object(Scene::sub_object(background_, sub), part);
    Scene::set_hidden(h, !on);
    Scene::set_anim_frame(h, game_.mem.at<float>(kOpenFrame));
}

void Trade::remove_preview()
{
    // UnregisterObject(g_TradeUI_PreviewObject), UnregisterObject_ByID(the mesh)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kPreviewShown))
        return;
    Scene::unregister(preview_);
    m.at<uint8_t>(kPreviewShown) = 0;
    // (g_TradeUI_ExtraPreview_Unused is never set)
}

void Trade::update_for_item(int chassis, int race)
{
    // UpdateTradeUIForItem (0x6480e0): the offer's model, hidden until the scene places
    // it (UpdateTradeUIObjectPosition): a building's for chassis 0..4, a space ship's
    // (the race group's template row) for 5..0xb, the design screen's chassis for
    // 0xc..0xe, the hull's tech model for 0xf..0x18, the race's first ship for 0x19
    Memory& m = game_.mem;
    if (m.at<int32_t>(kSelectedRow) == kNone)
        return;
    remove_preview();
    m.at<uint8_t>(kExtraPreview) = 0;
    float scale = 1.0f;
    std::string file;
    const auto ptr_name = [&](uint32_t table, int i) {
        return mem_cstr(m, m.at<uint32_t>(table + static_cast<uint32_t>(i) * 4), 64);
    };
    const auto tech_model = [&](int c) { // g_Research_TechModelFile[the chassis' hull]
        return ptr_name(0x6e8434, m.at<int32_t>(0x6d3e7c + static_cast<uint32_t>(c) * 0x24));
    };
    if (chassis < 5) {
        file = ptr_name(0x6c77ec, chassis); // g_DesignUI_ChassisModelFileNames
        assets_.texture_folder = "textures\\talalmanyok\\";
        assets_.vector_folder = "vector\\talalmanyok\\";
    } else if (chassis <= 0xb) {
        file = mem_cstr(m, 0x6fbe70 + static_cast<uint32_t>((((chassis - 5) / 2 + race * 0xc) * 3) * 0x10), 0x30);
        assets_.texture_folder = "textures\\spacewar\\";
        assets_.vector_folder = "vector\\spacewar\\";
    } else if (chassis < 0xf) {
        file = ptr_name(0x6c77ec, chassis);
        scale = 2.0f;
        assets_.texture_folder = "textures\\spacewar\\";
        assets_.vector_folder = "vector\\design\\alapok\\";
    } else if (chassis <= 0x12) {
        file = tech_model(chassis);
        assets_.texture_folder = "textures\\talalmanyok\\";
        assets_.vector_folder = "vector\\talalmanyok\\";
    } else if (chassis < 0x19) {
        file = tech_model(chassis);
        assets_.texture_folder = "textures\\talalmanyok\\";
        assets_.vector_folder = "vector\\talalmanyok\\";
        if (chassis == 0x13)
            scale = 0.5f;
    } else if (chassis == 0x19) {
        file = mem_cstr(m, 0x6fbe70 + static_cast<uint32_t>(race) * 0x240, 0x30);
        assets_.texture_folder = "textures\\spacewar\\";
        assets_.vector_folder = "vector\\spacewar\\";
    }
    // (any other chassis: the original loads its uninitialised name buffer; the port
    // loads nothing and the preview is an empty object)
    const std::shared_ptr<Model> mesh = file.empty() ? nullptr : scene_.load_model(file);
    preview_ = mesh ? scene_.create_scaled(mesh, pool_model_.get(), scale * 0.08f) : scene_.create_empty(pool_model_.get());
    Scene::set_world(preview_, false);
    Scene::set_position(preview_, m.at<float>(kNoOrdersShift) - 190.0f, 105.0f, -650.0f);
    Scene::set_rotation(preview_, 1.57075f, 0.785375f, 0); // 0x3fc90e56, 0x3f490e56
    Scene::set_hidden(preview_, true);
    m.at<uint8_t>(kPreviewShown) = 1;
    m.at<uint8_t>(kPreviewNew) = 1;
    m.at<int32_t>(kSelectedMarketSlot) = slot_of_row(m.at<int32_t>(kSelectedRow));
    m.at<uint8_t>(kPodListOpen) = 0;
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
}

void Trade::update_preview_position()
{
    // UpdateTradeUIObjectPosition (0x6477d0): a new preview starts out of sight
    // (slide pi/2) and slides in; it slides right (no orders: over the orders' place)
    // or left, fading with the slide, turning all the while
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(kPreviewShown))
        return;
    bool empty;
    if (!m.at<uint8_t>(kPreviewNew)) {
        empty = m.at<uint8_t>(kRecordEmpty) != 0;
    } else {
        F(kSlideTarget) = 0.0f;
        F(kPreviewSlide) = 1.57075f;
        m.at<uint8_t>(kPreviewNew) = 0;
        empty = m.at<int32_t>(kRecordCounts + static_cast<uint32_t>(m.at<int32_t>(kPlayer)) * 4) < 1;
        m.at<uint8_t>(kRecordEmpty) = empty;
    }
    const double k = empty ? 300.0 : -200.0;
    const float f = static_cast<float>((1.0 - std::cos(static_cast<double>(F(kPreviewSlide)))) * k);
    const float fmax = static_cast<float>((1.0 - std::cos(1.57075)) * k);
    Scene::set_hidden(preview_, false);
    if (preview_) {
        float out[9];
        compose_rotation(preview_->rot, out, 0.03f, 0.0f); // 0x3cf5c28f
        std::memcpy(preview_->rot, out, sizeof out);    // Object_SetRotationMatrix
    }
    Scene::set_position(preview_, (F(kNoOrdersShift) - 190.0f) + f, 145.0f, -650.0f);
    const float t = f / fmax;
    Scene::set_transparency(preview_, t);
    F(kPreviewAlpha) = t;
}

void Trade::update_scene()
{
    // TradeUI_UpdateScene (0x6489c0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float of = F(kOpenFrame);
    if (!B(kOpened) && 50.0f <= of) {
        B(kOpened) = 1;
        B(kInitDone) = 0;
    }
    Scene::set_anim_frame(background_, of);
    B(kSceneDrawn) = 1;
    Handle sub = Scene::sub_object(background_, 2);
    Scene::set_hidden(sub, !(35.0f <= of));
    Scene::set_anim_frame(sub, of);
    sub = Scene::sub_object(background_, 4);
    Scene::set_hidden(sub, !(of <= 25.0f));
    Scene::set_anim_frame(sub, of);
    if (!B(kPlayOpening)) {
        Scene::set_position(child0_, F(kChild0X), F(kChild0Y), F(kChild0Z));
        Scene::set_rotation(child0_, 0, 0, 0);
    } else {
        const float k = 1.0f - of / 50.0f;
        Scene::set_position(child0_, F(kChild0X), k * 200.0f + F(kChild0Y), F(kChild0Z) - k * 1000.0f);
        const float b = static_cast<float>(std::sin(static_cast<double>(k) * 2.1) * 2.0);
        const float a = static_cast<float>(std::sin(static_cast<double>(k + k)) * 3.0);
        Scene::set_rotation(child0_, a, b, 0);
    }
    if (of == 50.0f) {
        F(kIdleAnim) = static_cast<float>(static_cast<double>(F(kIdleAnim)) + 0.25);
        if (10.0f <= F(kIdleAnim))
            F(kIdleAnim) = 0.0f;
    }
    Scene::set_anim_frame(child0_, F(kIdleAnim) + of);
    float t = 1e-06f;
    if (of <= 25.0f) {
        t = static_cast<float>(1.35 - static_cast<double>((of + of) / 50.0f));
        if (t < 0.0001f)
            t = 1e-06f;
        if (0.9f < t)
            t = 0.9999999f;
    }
    Scene::set_transparency(child0_, t);
    // the camera
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f; // 0x44160000
    scene_.half_w = (static_cast<float>(I(kScreenW) - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(I(kScreenH) - 1) * 240.0f) / 479.0f;
    // the two coloured lights go round
    {
        const double a = static_cast<double>(F(kLightClock) * 20.0f);
        const float o[3] = {static_cast<float>(std::sin(a) * 300.0), static_cast<float>(std::cos(a) * 200.0), -850.0f};
        Scene::set_light_vector(scene_.world_object(), orange_light_, o);
        const float b[3] = {static_cast<float>(std::sin(a + 1.57075) * 300.0), static_cast<float>(std::cos(a + 1.57075) * 200.0),
                            -850.0f};
        Scene::set_light_vector(scene_.world_object(), blue_light_, b);
    }
    // part 4 is off while closing to the info screen and opening from it
    const bool shown = (!B(kClosing) || I(kCloseToView) != 9) && (B(kOpened) || I(kCameFromView) != 9);
    sub = Scene::sub_object(background_, 4);
    Scene::set_hidden(sub, !shown);
    Scene::set_anim_frame(sub, of);
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    // the ticker's panel, faded in and out with the text
    {
        const uint32_t txt = kTickerTexts + static_cast<uint32_t>(I(kTickerQueue)) * 0x54;
        I(kTickerTextWidth) = static_cast<int>(mem_cstr(m, txt, 0x54).size()) *
                              m.at<int32_t>(0x6d2c7c + static_cast<uint32_t>(I(kTickerFont)) * 4); // g_Font_CharWidth
        float a = of / 50.0f;
        const float scroll = F(kTickerScroll);
        if (scroll < 200.0f)
            a *= scroll / 200.0f;
        if (static_cast<float>(I(kTickerTextWidth) + 0x1b8) < scroll)
            a *= -(scroll - 640.0f - static_cast<float>(I(kTickerTextWidth))) / 200.0f;
        if (a < 0.0f)
            a = 0.0f;
        prims_.panel(0x1e, 0x1c9, 0x23f, 0xf, 0x1b, 0x4c, 0x7a, ftol(250.0f - a * 38.0f), 0x36, 0x98, 0xf4, ftol(255.0f - a * 98.0f),
                     false);
    }
    // the goods on the background: all hidden
    for (int i = 0; i < 8; i++)
        set_goods_visibility(m.at<int32_t>(kGoods + static_cast<uint32_t>(i) * 8), m.at<int32_t>(kGoods + static_cast<uint32_t>(i) * 8 + 4),
                             false);
    update_preview_position();
    int c = ftol(of / 50.0f * 128.0f);
    if (0x80 < c)
        c = 0x80;
    const uint32_t tint = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                          static_cast<uint32_t>(0xff - c) | 0xff000000u;
    draw_.fullscreen(0x34, tint); // UIImage_DrawFullscreen(0x34)
    scene_.render(false);
    draw_offer_details(ftol(F(kNoOrdersShift) + 210.0f - 190.0f), 0x1b5); // HandleTradeUIMouseInput
    draw_ticker();
    // once the old preview has slid out, the new selection's comes
    if (!B(kRefreshFlag) && F(kPreviewSlide) == F(kSlideTarget)) {
        B(kRefreshFlag) = 1;
        const int s = slot_of_row(I(kSelectedRow));
        update_for_item(m.at<int32_t>(slot_rec(s) + kSlotChassis), m.at<int16_t>(slot_rec(s) + kSlotRace));
    }
}

// ---- the texts drawn over the scene ----

void Trade::draw_offer_details(int x, int y)
{
    // HandleTradeUIMouseInput (0x6479f0), whatever its name: the shown offer's details
    // under its model (hull, price, firepower, the 0x3c value in %, one of its items at
    // a time), faded with the preview and slid in with the opening. Its stack keeps the
    // opening's shift d: the item lines move by -d where the rest moves by +d.
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kPreviewShown) || m.at<int32_t>(kSelectedRow) == kNone)
        return;
    const float t = 1.0f - m.at<float>(kPreviewAlpha);
    const uint32_t S = slot_rec(m.at<int32_t>(kSelectedMarketSlot));
    int32_t& mult = m.at<int32_t>(kMult);
    mult = ftol(t * 100.0f);
    float d = 0.0f;
    if (!m.at<uint8_t>(kOpened)) {
        d = (1.0f - m.at<float>(kOpenFrame) / 50.0f) * 100.0f;
        mult = ftol(t * m.at<float>(kOpenFrame) * 100.0f / 50.0f);
    }
    const auto X = [&](int dx) { return ftol(static_cast<float>(x + dx) + d); };
    const auto label = [&](int, int n) { return game_.text.get(8, 3, n) + ":"; };
    const int x0 = X(0);
    text_.draw(label(3, 1).c_str(), x0, y, 6, 2, 4, 1);
    const int hull = m.at<int32_t>(S + kSlotHull);
    text_.draw(mem_cstr(m, kItems + static_cast<uint32_t>(hull) * 0x114, 0x24).c_str(), X(0x28), y, 0x10, 2, 4, 2);
    const int race = m.at<int16_t>(S + kSlotRace);
    int price = item_get_price(game_, race, hull);
    for (int i = 1; i <= m.at<int32_t>(S + kSlotSlots); i++) {
        const int8_t item = m.at<int8_t>(S + kSlotItems + static_cast<uint32_t>(i)); // (a signed char)
        if (item != 0)
            price += item_get_price(game_, race, item) * m.at<uint8_t>(S + kSlotCounts + static_cast<uint32_t>(i));
    }
    if (m.at<uint8_t>(S + kSlotSoldInFives))
        price /= 5;
    const int xp = X(0x96), xv = X(0xbe);
    text_.draw(label(3, 2).c_str(), xp, y, 0xe, 2, 4, 1);
    draw_int(text_, price, xv, y, 10, 2, 4, 2);
    text_.draw(label(3, 3).c_str(), x0, y + 0xf, 0xc, 2, 4, 1);
    draw_int(text_, m.at<int32_t>(S + kSlotFirepower), X(0x41), y + 0xf, 0x10, 2, 4, 2);
    text_.draw(label(3, 4).c_str(), xp, y + 0xf, 0x13, 2, 4, 1);
    draw_int(text_, ftol(m.at<float>(S + kSlotStat) * 100.0f + 0.5), xv, y + 0xf, 4, 2, 6, 2);
    // the items: "<item n> - name", one at a time
    std::vector<std::string> lines;
    const int slots = design_count_slots(game_, race, m.at<int32_t>(S + kSlotChassis));
    for (int i = 1; i <= slots; i++) {
        const uint8_t item = m.at<uint8_t>(S + kSlotItems + static_cast<uint32_t>(i));
        if (item == 0)
            continue;
        char b[100];
        std::snprintf(b, sizeof b, (game_.text.get(8, 3, 5) + " %d - ").c_str(), static_cast<int>(lines.size()) + 1);
        lines.push_back(b + mem_cstr(m, kItems + static_cast<uint32_t>(item) * 0x114, 0x24));
    }
    text_.draw(label(3, 6).c_str(), ftol(static_cast<float>(x) - d), y - 0x89, 0xd, 2, 4, 1);
    const int xl = ftol(static_cast<float>(x + 0x3c) - d);
    if (lines.empty()) {
        text_.draw(game_.text.get(8, 3, 7).c_str(), xl, y - 0x88, 0xd, 2, 4, 0x25);
    } else {
        const std::string& s = lines[static_cast<std::size_t>(ftol(m.at<float>(kLightClock) * 10.0f) % static_cast<int>(lines.size()))];
        text_.draw(s.c_str(), xl, y - 0x88, static_cast<int>(s.size()), 2, 4, 0x25);
    }
    mult = 100;
}

void Trade::draw_ticker()
{
    // TradeUI_DrawTicker (0x6465c0): the queue's first text scrolls right to left in a
    // viewport of x 35..600; past the screen the next one comes
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int l = I(kVpLeft), r = I(kVpRight), t = I(kVpTop), b = I(kVpBottom);
    const int sw = I(kScreenW), sh = I(kScreenH);
    set_viewport(m, (sw * 0x23 - 0x23) / 0x27f, (sw * 600 - 600) / 0x27f, 0, (sh * 0x1df - 0x1df) / 0x1df);
    if (I(kTickerQueueCount) != 0) {
        if (static_cast<float>(I(kTickerTextWidth) + 0x280) < F(kTickerScroll)) {
            const int n = --I(kTickerQueueCount);
            F(kTickerScroll) = 0.0f;
            for (int i = 0; i < n; i++)
                I(kTickerQueue + static_cast<uint32_t>(i) * 4) = I(kTickerQueue + static_cast<uint32_t>(i + 1) * 4);
        }
        const float of = F(kOpenFrame);
        const std::string s = mem_cstr(m, kTickerTexts + static_cast<uint32_t>(I(kTickerQueue)) * 0x54, 0x54);
        const int w = static_cast<int>(s.size()) * I(0x6d2c7c + static_cast<uint32_t>(I(kTickerFont)) * 4);
        I(kTickerTextWidth) = w;
        int32_t& mult = I(kMult);
        mult = ftol(of * 50.0f / 50.0f + 50.0f);
        const float scroll = F(kTickerScroll);
        if (scroll < 200.0f)
            mult = ftol(static_cast<double>(scroll) / 200.0 * static_cast<double>(mult));
        if (static_cast<float>(w + 0x1b8) < scroll)
            mult = ftol(-(static_cast<double>(scroll - 640.0f - static_cast<float>(w))) / 200.0 * static_cast<double>(mult));
        const int x = m.at<uint8_t>(kOpened) ? ftol((640.0f - scroll) - (700.0f - of / 50.0f * 700.0f)) : ftol(640.0f - scroll);
        text_.draw(s.c_str(), x, 0x1cc, static_cast<int>(s.size()), I(kTickerFont), 0xc, 0x22);
    }
    set_viewport(m, l, r, t, b);
    I(kMult) = 100;
}

void Trade::count_offers()
{
    // TradeUI_CountOffers (0x6493e0): the ships (kind 1) and tanks (kind 2) offered;
    // a list scrolled past its end goes back a page
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    int ships = 0, tanks = 0;
    for (int s = 0; s < I(kSlotCount); s++) {
        const int k = m.at<int16_t>(slot_rec(s) + kSlotKind);
        if (k == 1)
            ships++;
        if (k == 2)
            tanks++;
    }
    I(kShipCount) = ships;
    I(kTankCount) = tanks;
    if (I(kShipCount) < I(kShipScroll) + 8)
        I(kShipScroll) -= 8;
    if (I(kTankCount) < I(kTankScroll) + 8)
        I(kTankScroll) -= 8;
    if (I(kShipScroll) < 0)
        I(kShipScroll) = 0;
    if (I(kTankScroll) < 0)
        I(kTankScroll) = 0;
}

void Trade::draw_offer_rows(int x, int y, int tab, int scroll, int rows)
{
    // TradeUI_DrawOfferRows (0x649250): name, unit price, quantity
    Memory& m = game_.mem;
    const int kind = tab + 1, count = m.at<int32_t>(kSlotCount);
    const auto kind_of = [&](int i) { return m.at<int16_t>(slot_rec(i) + kSlotKind); };
    int s = 0;
    if (kind_of(s) != kind) {
        do {
            if (count <= s)
                break;
            s++;
        } while (kind_of(s) != kind);
    }
    for (int r = scroll; r > 0; r--) {
        s++;
        while (kind_of(s) != kind && s < count)
            s++;
    }
    for (int i = 0; i < rows; i++, y += 0xb) {
        if (!(i + scroll < m.at<int32_t>(kShipCount + static_cast<uint32_t>(tab) * 4)))
            continue;
        const uint32_t S = slot_rec(s);
        text_.draw(mem_cstr(m, S, 0x16).c_str(), x, y, 0x10, 2, 4, 0x25);
        draw_int(text_, cost_of(s, 1), x + 0x78, y, 7, 2, 4, 0x25);
        draw_int(text_, m.at<int32_t>(S + kSlotQuantity), x + 0xa5, y, 3, 2, 4, 0x25);
        s++;
        while (kind_of(s) != kind && s < count)
            s++;
    }
}

void Trade::draw_scroll_bar(int x, int y, int count, int scroll, int rows, int h)
{
    // TradeUI_DrawScrollBar (0x649480)
    float knob, pos;
    if (count == 0) {
        knob = static_cast<float>(h);
        pos = 0.0f;
    } else {
        knob = static_cast<float>(rows) * 1.00001f / static_cast<float>(count) * static_cast<float>(h);
        if (static_cast<float>(h) < knob)
            knob = static_cast<float>(h);
        pos = static_cast<float>(scroll) / (static_cast<float>(count) * 1.00001f - static_cast<float>(rows)) *
              (static_cast<float>(h) - knob);
        if (pos < 0.0f)
            pos = 0.0f;
    }
    prims_.panel(x, y, 0xd, h, 0x21, 0x29, 0x28, 0x44, 0x21, 0x29, 0x28, 0x80, false);
    prims_.panel(x, ftol(static_cast<float>(y) + pos), 0xd, ftol(knob), 0x2c, 0x36, 0x34, 0x80, 0x2c, 0x36, 0x34, 0x9e, false);
}

int Trade::draw_planet_list(bool draw)
{
    // TradeUI_DrawPlanetList (0x649630): the trade planets' names, the hovered one
    // highlighted; their count
    Memory& m = game_.mem;
    int n = 0, y = 0;
    for (int p = 1; p <= m.at<int32_t>(kMaxPlanets); p++) {
        if (!trade_planet(p))
            continue;
        if (draw)
            text_.draw(mem_cstr(m, planet_rec(p), 0x20).c_str(), m.at<int32_t>(kPlanetListX), y + 3 + m.at<int32_t>(kPlanetListY), 0x16, 2,
                       4, n == m.at<int32_t>(kPlanetListHoverRow) ? 0x25 : 1);
        n++;
        y += 0xd;
    }
    return n;
}

// ---- TradeUI_Draw ----

void Trade::draw()
{
    // TradeUI_Draw (0x64c820)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    // the destination planet lost (taken, or its trade centre gone)
    if (I(kDestPlanet) != -1 && !trade_planet(I(kDestPlanet)))
        I(kDestPlanet) = -1;
    if (B(kOpened) && !B(kClosing)) {
        if (B(kPlanetListOpen)) {
            int n = 0;
            for (int p = 1; p <= I(kMaxPlanets); p++)
                if (trade_planet(p))
                    n++;
            if (n == 0)
                n = 1;
            I(kLayer) = 2;
            prims_.panel(I(kPlanetListX) - 5, I(kPlanetListY) - 2, 0x8e, n * 0xd + 4, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
            I(kLayer) = 1;
        }
        count_offers();
        draw_scroll_bar(0x12f, 0x3f, I(kShipCount), I(kShipScroll), 8, 0x56);
        draw_scroll_bar(0x143, 0x3f, I(kTankCount), I(kTankScroll), 8, 0x56);
        const int bx = I(kBuyX), by = I(kBuyY);
        if (I(kSelectedRow) != kNone) {
            prims_.panel(bx + 0xf, by + 0x14, 0x28, 0xf, 0xb, 0xd, 0xd, 0x7f, 0xb, 0xd, 0xd, 0x61, false);
            prims_.panel(bx + 0x41, by + 0x14, 0x28, 0xf, 0xb, 0xd, 0xd, 0x7f, 0xb, 0xd, 0xd, 0x61, false);
            if (I(kDestPlanet) != -1 && I(kBuyQuantity) != 0) {
                const int cost = cost_of(slot_of_row(I(kSelectedRow)), I(kBuyQuantity));
                if (static_cast<double>(cost) <= get_empire_money(game_, I(kPlayer), 0))
                    prims_.panel(bx + 0x73, by + 0x14, 0x28, 0xf, 0xb, 0xd, 0xd, 0x7f, 0xb, 0xd, 0xd, 0x61, false);
            }
        }
        prims_.panel(I(kDestX) - 5, by + 0x14, 0x37, 0xf, 0xb, 0xd, 0xd, 0x7f, 0xb, 0xd, 0xd, 0x61, false);
    }
    // the orders' panel, unless it is slid away (no orders)
    if (F(kNoOrdersShift) == 0.0f) {
        const float k = F(kOpenFrame) / 50.0f;
        prims_.panel(0x106, ftol((1.0f - k) * 139.0f / 2.0f + 295.0f), 0x166, ftol(k * 169.0f), 0x21, 0x29, 0x28, ftol(255.0f - k * 128.0f),
                     0x21, 0x29, 0x28, ftol(255.0f - k * 228.0f), false);
    }
    update_scene();
    draw_tooltip(I(kPodListX), I(kPodListY));
}

void Trade::draw_texts()
{
    // TradeUI_DrawTexts (0x64b1b0): the lists' headers and rows, the buy row, the
    // orders; the preview's panels
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto t = [&](int n) { return game_.text.get(8, 2, n); };
    const auto tc = [&](int n) { return t(n) + ":"; };
    if (B(kOpened) && !B(kClosing)) {
        count_offers();
        text_.draw(tc(3).c_str(), 0x69, 0x31, 8, 2, 4, 1);
        text_.draw(t(4).c_str(), 0xe0, 0x31, 6, 2, 4, 1);
        text_.draw(t(5).c_str(), 0x10d, 0x31, 5, 2, 4, 1);
        text_.draw(t(6).c_str(), 0x15b, 0x31, 0xc, 2, 4, 1);
        text_.draw(t(4).c_str(), 0x1d2, 0x31, 6, 2, 4, 1);
        text_.draw(t(5).c_str(), 0x1ff, 0x31, 5, 2, 4, 1);
        draw_offer_rows(0x69, 0x3f, 0, I(kShipScroll), 8);
        draw_offer_rows(0x15b, 0x3f, 1, I(kTankScroll), 8);
        const int row = I(kSelectedRow);
        if (row != kNone) {
            const int tab = I(kKindTab);
            const int scroll = I(kShipScroll + static_cast<uint32_t>(tab) * 4);
            if (scroll <= row && row < scroll + 8)
                draw_ui_box_type2(game_, scene_.dev(), tab != 0 ? 0x157 : 0x65, (row - scroll) * 11 + 0x3e, 0xc4, 0xa, 1);
        }
        I(kTotal) = I(kBuyQuantity) * I(kUnitPrice);
        const int bx = I(kBuyX), by = I(kBuyY), dx = I(kDestX);
        if (I(kSelectedRow) != kNone) {
            text_.draw(tc(7).c_str(), bx, by, 7, 2, 4, 1);
            draw_int(text_, I(kBuyQuantity), bx + 0x28, by, 3, 2, 6, 0x25);
            text_.draw("/", bx + 0x41, by, 1, 2, 4, 1);
            draw_int(text_, I(kSelectedQuantity), bx + 0x50, by, 3, 2, 4, 0x25);
            text_.draw(tc(4).c_str(), dx, 195, 6, 2, 4, 1);
            draw_int(text_, I(kTotal), dx + 0x28, 195, 8, 2, 4, 0x25);
            text_.draw("-", bx + 0x15, by + 0x19, 5, 2, 5, 0);
            text_.draw("-", bx + 0x14, by + 0x18, 5, 2, 5, 0x25);
            text_.draw("+", bx + 0x47, by + 0x19, 5, 2, 5, 0);
            text_.draw("+", bx + 0x46, by + 0x18, 5, 2, 5, 0x25);
            if (I(kDestPlanet) != -1) {
                if (I(kBuyQuantity) != 0 &&
                    static_cast<double>(cost_of(slot_of_row(I(kSelectedRow)), I(kBuyQuantity))) <= get_empire_money(game_, I(kPlayer), 0))
                    text_.draw(t(8).c_str(), bx + 0x78, by + 0x18, 5, 2, 5, 0x25);
                text_.draw(tc(9).c_str(), dx + 0x5c, 195, 4, 2, 4, 1);
                draw_int(text_, I(kOrderDeliveryDays), dx + 0x82, 195, 3, 2, 4, 0x25);
            }
        }
        text_.draw(tc(10).c_str(), dx, by + 0x18, 8, 2, 5, 0x25);
        if (I(kDestPlanet) != -1)
            text_.draw(mem_cstr(m, planet_rec(I(kDestPlanet)), 0x20).c_str(), dx + 0x3c, by + 0x18, 0x14, 2, 4, 0x25);
        else
            text_.draw("---", dx + 0x3c, by + 0x18, 3, 2, 5, 0x25);
        if (F(kNoOrdersShift) == 0.0f) {
            const int ox = I(kOrdersX);
            text_.draw(tc(0xb).c_str(), ox, 300, 0xc, 2, 4, 1);
            text_.draw(t(9).c_str(), ox + 0x64, 300, 4, 2, 4, 1);
            text_.draw(t(0xc).c_str(), ox + 0x96, 300, 0xa, 2, 4, 1);
            text_.draw(t(0xd).c_str(), ox + 0x12c, 300, 8, 2, 4, 1);
        }
    }
    // the orders, in a viewport opening with the screen
    if (F(kNoOrdersShift) == 0.0f) {
        const int l = I(kVpLeft), r = I(kVpRight), top = I(kVpTop), b = I(kVpBottom);
        const int sw = I(kScreenW), sh = I(kScreenH);
        const int e = I(kPlayer);
        const int count = I(kRecordCounts + static_cast<uint32_t>(e) * 4);
        const float k = F(kOpenFrame) / 50.0f;
        int rows = count + 1;
        if (rows >= 0xb)
            rows = 0xb;
        const int bottom = ftol((static_cast<float>(rows * 0xf + 8) * k + 320.0f - 7.0f - 25.0f) * static_cast<float>(sh - 1) / 479.0f);
        set_viewport(m, 0, (sw * 0x27f - 0x27f) / 0x27f, (sh * 0x127 - 0x127) / 0x1df, bottom);
        const int ox = I(kOrdersX);
        for (int i = 0, y = 0x13e; i < count && y < 0x1d4; i++, y += 0xf) {
            const uint32_t rec = kRecords + static_cast<uint32_t>(i + e * 50) * 0x98;
            text_.draw(mem_cstr(m, planet_rec(m.at<int32_t>(rec)), 0x20).c_str(), ox, y, 0x10, 2, 0xc, 0x25);
            draw_int(text_, m.at<int32_t>(rec + 4), ox + 0x64, y, 4, 2, 0xc, 0x25);
            text_.draw(mem_cstr(m, rec + 0x14, 0x16).c_str(), ox + 0x96, y, 0x10, 2, 0xc, 0x25);
            draw_int(text_, m.at<int32_t>(rec + 0xc), ox + 0x12c, y, 7, 2, 0xc, 0x25);
        }
        set_viewport(m, l, r, top, b);
    }
    // the preview's two panels (layer 3). The original's x of the first adds the
    // stack slot of (1 - alpha) and the second subtracts the one of OpenFrame / 50
    // (stale while the screen is open: the port keeps the last value)
    if (B(kPreviewShown) && I(kSelectedRow) != kNone) {
        float tt = 1.0f - F(kPreviewAlpha);
        I(kLayer) = 3;
        if (!B(kOpened)) {
            last_open_k_ = F(kOpenFrame) / 50.0f;
            tt *= last_open_k_;
        }
        const int out_a = ftol(255.0f - tt * 228.0f), fill_a = ftol(255.0f - tt * 128.0f);
        const float base = F(kNoOrdersShift) + 210.0f - 190.0f - 5.0f;
        prims_.panel(ftol(base + tt), 0x1b0, 0xf0, 0x20, 0x21, 0x29, 0x28, fill_a, 0x21, 0x29, 0x28, out_a, false);
        prims_.panel(ftol(base - last_open_k_), 0x127, 0xf0, 0x13, 0x21, 0x29, 0x28, fill_a, 0x21, 0x29, 0x28, out_a, false);
        I(kLayer) = 1;
    }
}

void Trade::refresh()
{
    // RefreshTradeUI (0x64bf70): the destination planet list's names (or "none"), the
    // pod list's panel (layer 3)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (m.at<uint8_t>(kPlanetListOpen)) {
        if (draw_planet_list(true) == 0)
            text_.draw(game_.text.get(8, 2, 0xe).c_str(), I(kPlanetListX), I(kPlanetListY) + 3, 0x16, 2, 4, 0x25);
    }
    if (m.at<uint8_t>(kPodListOpen)) {
        const uint32_t S = slot_rec(I(kSelectedMarketSlot));
        const int n = design_count_slots(game_, m.at<int16_t>(S + kSlotRace), m.at<int32_t>(S + kSlotChassis));
        if (n == 0 || (n * 0xe) / 2 != -1) {
            I(kLayer) = 3;
            const int h = n == 0 ? 7 : (n * 0xe) / 2;
            prims_.panel(I(kPodListX) - 5, (I(kPodListY) - h) - 5, 0x10e, h * 2 + 5, 0x21, 0x29, 0x28, 0x7f, 0x21, 0x29, 0x28, 0x1b, false);
            I(kLayer) = 1;
        }
    }
}

void Trade::draw_tooltip(int x, int y)
{
    // DrawTradeUITooltip (0x64a870): the pod list of the shown offer, while the preview
    // is pressed: "n - slot type - item (count / capacity)", or the empty slot's line
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kPodListOpen))
        return;
    const uint32_t S = slot_rec(m.at<int32_t>(kSelectedMarketSlot));
    const int race = m.at<int16_t>(S + kSlotRace), chassis = m.at<int32_t>(S + kSlotChassis);
    const int n = design_count_slots(game_, race, chassis);
    if (n == 0) {
        text_.draw((game_.text.get(8, 2, 1) + "!").c_str(), x, y - 7, 0x1e, 2, 4, 1);
        return;
    }
    const int half = (n * 0xe) / 2;
    const uint8_t* design = m.ptr(S, 0x84);
    for (int i = 1, dy = 0xe; i <= n; i++, dy += 0xe) {
        const std::string type = mem_cstr(m, design_slot_type_name(game_, design, i), 0x50);
        const uint8_t item = m.at<uint8_t>(S + kSlotItems + static_cast<uint32_t>(i));
        char b[260];
        if (item == 0) {
            const std::string fmt = "%d - %s - " + game_.text.get(8, 2, 2) + "!";
            std::snprintf(b, sizeof b, fmt.c_str(), i, type.c_str());
        } else {
            int cap = m.at<uint8_t>(kItems + static_cast<uint32_t>(item) * 0x114 + 0x24); // g_Item_MaxPerSlot
            const int c = design_slot_capacity(game_, race, chassis, i);
            if (c < cap)
                cap = c;
            std::snprintf(b, sizeof b, "%d - %s - %s (%d / %d)", i, type.c_str(),
                          mem_cstr(m, kItems + static_cast<uint32_t>(item) * 0x114, 0x24).c_str(),
                          m.at<uint8_t>(S + kSlotCounts + static_cast<uint32_t>(i)), cap);
        }
        text_.draw(b, x, (dy - half) - 0xe + y, static_cast<int>(std::strlen(b)), 2, 4, 1);
    }
}

} // namespace ig2::ui
