// The diplomacy screen's scene (the background, the six balls with their race squares,
// the tube and the circle, the lights) and its drawing: DiplomacyUI_BuildScene,
// UpdateScene (the texts, the chosen empire's information, the balls' lights),
// AnimateScene (the opening and closing, the tube, the panels, the render),
// UpdateEventSquares (the squares' lights and effect lines) and ClickEventObject.
#include "ui/diplomacy.h"

#include "ui/assets.h"
#include "ui/diplomacy_globals.h"
#include "ui/draw2d.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/notify.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace ig2::ui {

using namespace diplomacy;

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

void set_colour(Handle h, int l, uint32_t colour) // Light_SetColour
{
    if (h && l >= 0 && l < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(l)].colour = colour;
}

float clamp01(float t) // the transparencies' clamp in AnimateScene
{
    if (t < 0.0001f)
        t = 0.0f;
    if (0.99999f < t)
        t = 1.0f;
    return t;
}

void draw_int(Text& text, int v, int x, int y, int len, int font, int flags, int colour) // DrawInt
{
    const std::string s = std::to_string(v);
    text.draw(s.c_str(), x, y, len, font, flags, colour);
}

const char* const kRaceTextureFiles[16] = {"1a.bmp", "1b.bmp", "2a.bmp", "2b.bmp", "3a.bmp", "3b.bmp", "4a.bmp", "4b.bmp",
                                           "5a.bmp", "5b.bmp", "6a.bmp", "6b.bmp", "7a.bmp", "7b.bmp", "8a.bmp", "8b.bmp"};

} // namespace

// ---- the lights and the objects ----

void Diplomacy::remove_light(Handle h, int& light, uint8_t* flag)
{
    // Light_Remove
    if (*flag && h && light >= 0 && light < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(light)].type = -1;
    light = -1;
    *flag = 0;
}

void Diplomacy::remove_red_lights()
{
    // the loop over g_DiplomacyUI_EventRedLightOn (BuildScene, ClickEventObject)
    for (Event& e : events_)
        if (e.red_on)
            remove_light(e.ball, e.red, &e.red_on);
}

void Diplomacy::remove_overlay_objects()
{
    // UI_CleanupGlobalObjects1 / 2, and the screen's callback objects
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(conversation_object_);
    Scene::unregister(scene_object_);
}

// ---- the scene ----

void Diplomacy::build_scene()
{
    // DiplomacyUI_BuildScene
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : overlay_)
        h = {};
    conversation_object_ = scene_object_ = {};
    for (Event& e : events_)
        e = Event{};
    ambient_light_ = white_light_ = orange_light_ = blue_light_ = circle_light_ = -1;
    assets_.texture_folder = "textures\\design\\screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    assets_.vector_folder = "vector\\diplomac\\";
    assets_.texture_folder = "textures\\diplomac\\";
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddTintQuadObject
    background_ = scene_.create_scaled(scene_.load_model("dipbck8.xvb"), world, 1.1f); // 0x3f8ccccd
    Scene::set_world(background_, false);
    child0_ = Scene::sub_object(background_, 0);
    Scene::force_on(child0_, 0x40);
    Scene::set_position(background_, 0, static_cast<float>(ftol(F(kBackgroundY))), -650.0f);
    Scene::set_rotation(background_, 0, 0, 0);
    // g_UnusedVec (30, 25, -210)
    scene_.near_z = 0.1f; // g_Render_NearZ
    const int sw = I(kScreenW), sh = I(kScreenH);
    set_viewport(m, 0, (sw * 0x27f - 0x27f) / 0x27f, 0, (sh * 0x1df - 0x1df) / 0x1df);
    F(kProgress) = m.at<uint8_t>(kPlayOpening) ? 0.0f : 80.0f;
    const Handle top = scene_.world_object();
    ambient_light_ = add_ambient(scene_, top, 0x141414);
    {
        const float v[3] = {0, 0, -10.0f};
        white_light_ = scene_.add_light(top, 1, 0x808080, v); // g_DiplomacyUI_GreyLight
        const float o[3] = {200.0f, 0, -350.0f};
        orange_light_ = scene_.add_light(top, 1, 0x7f5d00, o);
        blue_light_ = scene_.add_light(top, 1, 0x004e7f, o);
    }
    const Handle sub = Scene::sub_object(background_, 1);
    Scene::set_hidden(Scene::sub_object(sub, 9), true);
    Scene::set_hidden(Scene::sub_object(sub, 8), true);
    const auto ball_model = scene_.load_model("golya.xvb");
    for (int i = 0; i < 6; i++) {
        Event& e = events_[i];
        const uint32_t pos = kEventPosX + static_cast<uint32_t>(i) * 0x10;
        const float x = F(pos), y = F(pos + 4), z = F(pos + 8);
        e.ball = scene_.create_scaled(ball_model, world, 0.04f); // 0x3d23d70a
        Scene::set_world(e.ball, false);
        Scene::set_position(e.ball, x, y, z);
        // three rand()s, the first one the last argument
        const float r1 = static_cast<float>(game_.crt.rand() % 0x13a) / 20.0f;
        const float r2 = static_cast<float>(game_.crt.rand() % 0x13a) / 20.0f;
        const float r3 = static_cast<float>(game_.crt.rand() % 0x13a) / 20.0f;
        Scene::set_rotation(e.ball, r3, r2, r1);
        Scene::force_on(e.ball, 0x40);
        Scene::force_on(e.ball, 0x800);
        Scene::force_off(e.ball, 8);
        char name[32];
        std::snprintf(name, sizeof name, "negyzet%d.xvb", i + 1);
        e.square = scene_.create_scaled(scene_.load_model(name), world, 0.04f);
        Scene::set_world(e.square, false);
        Scene::set_hidden(e.square, true);
        Scene::set_position(e.square, x, y, z);
        Scene::force_on(e.square, 0x200);
        // the original creates the tube here six times over (into the same global): the
        // port makes it once
        if (i == 0) {
            tube_ = scene_.create_scaled(scene_.load_model("tube.xvb"), world, 0.148f); // 0x3e178d50
            Scene::set_world(tube_, false);
        }
        Scene::set_position(tube_, 0, 0, F(kEventPosZ));
        Scene::set_hidden(tube_, true);
        e.red_on = e.blue_on = e.green_on = 0;
        F(kBallTransparency + static_cast<uint32_t>(i) * 0x6c) = m.at<uint8_t>(kOpened) ? 0.0f : 1.0f;
    }
    circle_ = scene_.create_scaled(scene_.load_model("kor.xvb"), world, 0.105f); // 0x3dd70a3d
    Scene::set_world(circle_, false);
    Scene::set_position(circle_, 0, 0, F(kEventPosZ));
    Scene::set_hidden(circle_, true);
    circle_light_ = add_ambient(scene_, circle_, 0xffffff);
    if (!m.at<uint8_t>(kPlayOpening)) {
        for (int k : {0, 1, 3, 2, 7, 6, 5, 4})
            Scene::set_hidden(Scene::sub_object(sub, k), true);
        Scene::set_hidden(tube_, false);
    }
    for (int r = 0; r < 16; r++) // g_DiplomacyUI_RaceTextureFiles
        race_textures_[r] = assets_.load_texture(kRaceTextureFiles[r]);
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    overlay_[1] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[1]->callback = [this] { top_bar_.draw_status_icons(); };
    conversation_object_ = scene_.create_empty(world);
    conversation_object_->callback = [this] { handle_conversation(); };
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    scene_object_ = scene_.create_empty(world);
    scene_object_->callback = [this] { update_scene(); };
    overlay_[3] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[3]->callback = [this] { prims_.draw_layer(2); };
    overlay_[4] = scene_.create_empty(world); // g_DiplomacyUI_EmptyObject (DiplomacyUI_EmptyCallback)
    overlay_[5] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[5]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[6] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[6]->callback = [this] { prims_.draw_layer(3); };
    for (Event& e : events_) // g_DiplomacyUI_EventSquareLightOn (+0x68 .. +0x6a)
        e.current_on = e.glow_on = 0;
    prims_.set_reset(kSquarePanels);
    // the first event of an empire still in the game (else the last one, or -1)
    int cur = I(kCurrentEvent);
    for (int i = 0; i < I(kNumEvents); i++) {
        cur = i;
        if (m.at<uint8_t>(kActive + static_cast<uint32_t>(event_id(i))))
            break;
    }
    I(kCurrentEvent) = cur;
    m.at<uint8_t>(kProposalReady) = 0;
    I(kActiveSub) = -1;
    I(kSavedActiveSub) = -1;
    m.at<uint8_t>(event_rec(cur) + kEvRestoreMenus) = 0; // (with -1: the byte before the table)
    I(kActionSubmenu) = -1;
    I(kAction) = -1;
    I(kExchangeStage) = 0;
    F(kTubeFrame) = 0;
    if (-1 < cur) {
        remove_red_lights();
        Event& e = events_[cur];
        if (!e.red_on) {
            // "anim\fejek\" + the race's head: the animation is not ported
            head_path_ = "anim\\fejek\\" + std::to_string(m.at<uint8_t>(kRace + static_cast<uint32_t>(event_id(cur))));
            e.red = add_ambient(scene_, e.ball, 0x860e0e);
            e.red_on = 1;
        }
    }
}

bool Diplomacy::click_event_object(int i)
{
    // DiplomacyUI_ClickEventObject: a press within 40 of the ball's place on the screen
    Memory& m = game_.mem;
    float dx = m.at<float>(kEventPosX + static_cast<uint32_t>(i) * 0x10) + 340.0f;
    if (3 < i)
        dx -= 30.0f;
    if (!m.at<uint8_t>(kActive + static_cast<uint32_t>(event_id(i))))
        return false;
    const float dy = (m.at<float>(kEventPosY + static_cast<uint32_t>(i) * 0x10) + 240.0f) -
                     static_cast<float>(m.at<int32_t>(kMouseY));
    dx -= static_cast<float>(m.at<int32_t>(kMouseX));
    if (!(std::sqrt(static_cast<double>(dy * dy + dx * dx)) < 40.0))
        return false;
    if (!m.at<uint8_t>(kLeftDown) || !m.at<uint8_t>(kPressed))
        return false;
    remove_red_lights();
    Event& e = events_[i];
    if (e.red_on)
        return false;
    head_path_ = "anim\\fejek\\" + std::to_string(m.at<uint8_t>(kRace + static_cast<uint32_t>(event_id(i))));
    e.red = add_ambient(scene_, e.ball, 0x860e0e);
    e.red_on = 1;
    return true;
}

// ---- the texts and the information ----

void Diplomacy::update_scene()
{
    // DiplomacyUI_UpdateScene (0x48e4b0), the scene object's callback
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    int32_t& intensity = I(kIntensity);
    // Render_NoOp; the debug overrides of the relationship (never set in the game)
    if (I(kOverride1) != -1) {
        const bool low = !B(kOfferTextShown) && !B(kBottomText2Shown);
        const int x = low ? 0xb4 : 10, y = low ? 0x19a : 0x28;
        const int o = I(kOverride1);
        std::string name;
        if (0 <= o && o <= 5)
            name = cstr(kStatusNames + static_cast<uint32_t>(o) * 0x19, 0x19);
        else if (5 < o)
            name = cstr(kTooHigh);
        // (below 0: the buffer as it was on the stack; the port draws nothing)
        text_.draw(cstr(kOverrideText1).c_str(), x, y, 0x32, 3, 4, 0x22);
        if (o < 6)
            text_.draw(name.c_str(), x + 0xe1, y, 0x28, 3, 4, 3);
        else if (B(kBlink))
            text_.draw(name.c_str(), x + 0xe1, y, 0x28, 3, 4, 6);
    }
    if (I(kOverride2) != -1) {
        const bool low = !B(kOfferTextShown) && !B(kBottomText2Shown);
        const int x = low ? 0xb4 : 10, y = low ? 0x1ae : 0x3c;
        text_.draw(cstr(kOverrideText2).c_str(), x, y, 0x32, 3, 4, 0x22);
        draw_int(text_, I(kOverride2), x + 0xe1, y, 5, 3, 4, 3);
    }
    if (!B(kOpened) || B(kClosing))
        return;
    // the texts: the offer and the answer below (x 0xac), the others at the information
    const auto lines = [&](uint32_t text, int x, bool bottom) {
        const int n = I(text_count(text));
        for (int k = 0; k < n; k++) {
            I(kTextLineCount) = n;
            if (bottom)
                I(kBottomTextY) = 0x18b;
            const std::string s = string_create_localized(game_, cstr(text + static_cast<uint32_t>(k) * 100, 100));
            text_.draw(s.c_str(), x, k * 0xe + (bottom ? I(kBottomTextY) : I(kInfoY)), 0x50, 2, 4, 2);
        }
    };
    if (B(kOfferTextShown)) {
        intensity = ftol(F(kWidePanelFade) / 1.27);
        lines(kOfferText1, 0xac, true);
    }
    if (B(kCounterTextShown)) {
        intensity = ftol(F(kTextPanelFade) / 1.27);
        lines(kCounterText, I(kDefaultX) - 0xf, false);
    }
    if (B(kOfferText2Shown)) {
        intensity = ftol(F(kTextPanelFade) / 1.27);
        lines(kOfferText2, I(kDefaultX) - 0xf, false);
    }
    if (B(kBottomText2Shown)) {
        intensity = ftol(F(kWidePanelFade) / 1.27);
        lines(kBottomText2, 0xac, true);
    }
    if (B(kAnswerTextShown)) {
        intensity = ftol(F(kTextPanelFade) / 1.27);
        lines(kAnswerText, I(kDefaultX) - 0xf, false);
    }
    intensity = 100;
    // the balls: a press on one chooses its empire
    for (int i = 0; i < 6; i++) {
        Event& e = events_[i];
        if (i < I(kShown)) {
            if (i != I(kCurrentEvent) && click_event_object(i)) {
                // (PlayClickSound(0) on a press: no sound)
                B(kTextLookupFlag) = 0;
                I(kCurrentEvent) = i;
                B(event_rec(i) + kEvRestoreMenus) = 0;
                B(kProposalReady) = 0;
                I(kActiveSub) = -1;
                I(kSavedActiveSub) = -1;
                I(kActionSubmenu) = -1;
                I(kAction) = -1;
                I(kExchangeStage) = 0;
                const int tf = ftol(F(kTubeFrame));
                if (tf == 0x1e) {
                    F(kTubeFrame) = 0;
                    // (screens\diplomac\screen21.wav: no sound)
                } else if (0xf < tf && head_path_ != loaded_head_) {
                    // Ani_GetFileName differs: the circle shown and the head's animation
                    // started. The animation is not ported: the port leaves the circle
                    // hidden, as its texture would show only the file's placeholder
                    // picture ("String osztály")
                    loaded_head_ = head_path_;
                }
            }
            if (i < 10) {
                intensity = I(kRowFade + static_cast<uint32_t>(i) * 4);
                if (intensity < 0)
                    intensity = 0;
            } else {
                intensity = 100;
            }
            if (!B(kActive + static_cast<uint32_t>(event_id(i))))
                text_.draw(cstr(deal_word(7), 0x41).c_str(), I(kEventNameX + static_cast<uint32_t>(i) * 4),
                           ftol(F(kEventPosY + static_cast<uint32_t>(i) * 0x10) + 291.0f), 0, I(kEventNameFont), 7, 6);
            intensity = 100;
            Scene::force_on(e.ball, 0x40);
            Scene::set_hidden(e.square, false);
        } else {
            Scene::set_hidden(e.square, true);
        }
    }
    // the balls' lights: blue while the empire is not storing messages (or blinking
    // while an answer is awaited), green blinking when its flag is up
    for (int i = 0; i < I(kShown); i++) {
        Event& e = events_[i];
        const uint32_t ev = event_rec(i);
        // (g_DiplomacyUI_EntryValue_NeverRead = g_DiplomacyUI_EntryValues[i] + 2)
        if (!B(ev + kEvStore) || (B(ev + kEvAwaiting) && B(kBlink))) {
            if (!e.blue_on) {
                e.blue = add_ambient(scene_, e.ball, 0x0e0e86);
                e.blue_on = 1;
            }
        } else if (e.blue_on) {
            remove_light(e.ball, e.blue, &e.blue_on);
        }
        if (!B(ev + kEvFlag) || !B(kBlink) || !B(kActive + static_cast<uint32_t>(m.at<int32_t>(ev)))) {
            if (e.green_on)
                remove_light(e.ball, e.green, &e.green_on);
        } else if (!e.green_on) {
            e.green = add_ambient(scene_, e.ball, 0x0e860e);
            e.green_on = 1;
        }
    }
    const int cur = I(kCurrentEvent);
    if (cur == -1)
        return;
    // the chosen empire: its name, the planets known of it, the trade, the relation
    const int id = event_id(cur);
    const int player = I(kPlayer);
    const int ix = I(kInfoX), iy = I(kInfoY);
    const int value_colour = I(kInfoValueColour), label_colour = I(kInfoLabelColour);
    const auto fade = [&](int k) {
        intensity = I(kRowFade + static_cast<uint32_t>(k) * 4);
        if (intensity < 0)
            intensity = 0;
    };
    fade(0);
    text_.draw(empire_race_name(id).c_str(), ix - 3, iy, 0x14, I(kInfoTitleFont), 4, value_colour);
    fade(1);
    text_.draw((game_.text.get(6, 10, 9) + ":").c_str(), ix - 3, iy + 0x14, 0xf, 2, 4, label_colour);
    int planets = 0;
    for (int p = 1; p < I(kMaxPlanets) + 1; p++)
        if (m.at<uint8_t>(planet_rec(p) + 0x20) == static_cast<uint32_t>(id) && 0 < m.at<int16_t>(planet_known(p, player)))
            planets++;
    draw_int(text_, planets, ix + 0x5e, iy + 0x14, 5, 2, 4, value_colour);
    fade(3);
    text_.draw((game_.text.get(6, 10, 10) + ":").c_str(), ix - 3, iy + 0x28, 0x37, 2, 4, label_colour);
    {
        const std::string t = game_.text.get(6, 10, B(trade_agreement(player, id)) ? 0xb : 0xc);
        text_.draw(t.c_str(), ix + 0x39, iy + 0x28, 0x19, 2, 4, value_colour);
    }
    fade(4);
    text_.draw((game_.text.get(6, 10, 0xd) + ":").c_str(), ix - 3, iy + 0x32, 0xf, 2, 4, label_colour);
    text_.draw(cstr(kStatusNames + static_cast<uint32_t>(B(relation(player, id))) * 0x19, 0x19).c_str(), ix + 0x39,
               iy + 0x32, 0x19, 2, 4, value_colour);
    fade(5);
    if (!B(kCheatMode)) {
        intensity = 100;
        return;
    }
    // the cheat mode: the relative strength, red below 0x1069, blinking above 0x16a7
    text_.draw((game_.text.get(6, 10, 0xe) + ":").c_str(), ix - 3, iy + 0x46, 0xf, 2, 4, label_colour);
    const int strength = m.at<int16_t>(relative_strength(player, id));
    int colour = label_colour;
    if (0x16a7 < strength)
        colour = 6;
    bool draw = true;
    if (strength < 0x1069) {
        colour = 0x22;
        draw = B(kBlink) != 0;
    } else if (0x16a7 < strength) {
        draw = B(kBlink) != 0;
    }
    if (draw)
        draw_int(text_, strength, ix + 0x2a, iy + 0x46, 0xf, 2, 4, colour);
    intensity = 100;
}

// ---- the squares ----

void Diplomacy::update_event_squares()
{
    // DiplomacyUI_UpdateEventSquares (0x47e3f0)
    Memory& m = game_.mem;
    // the lights of the chosen square removed from event 1 on: the loop runs over eight
    // records from the second one (two past the table, whose flags at 0x8a7224 and
    // 0x8a7290 are not lights here); the first event's light stays and is recoloured
    for (int i = 1; i < 6; i++)
        remove_light(events_[i].square, events_[i].current, &events_[i].current_on);
    const float time = m.at<float>(kTime);
    const float wave = static_cast<float>(std::sin(static_cast<double>(time) * 20.0) * 127.0);
    const int cur = m.at<int32_t>(kCurrentEvent);
    if (cur != -1) {
        const uint32_t c = static_cast<uint32_t>(ftol(wave / 2.0f + 192.0f)) & 0xff;
        const uint32_t colour = c << 16 | c << 8 | c;
        Event& e = events_[cur];
        if (!e.current_on) {
            e.current = add_ambient(scene_, e.square, colour);
            e.current_on = 1;
        } else {
            set_colour(e.square, e.current, colour);
        }
    }
    const bool effects = m.at<uint8_t>(kEffects) != 0;
    for (int i = 0; i < 6; i++) {
        if (i == m.at<int32_t>(kCurrentEvent))
            continue;
        Event& e = events_[i];
        const float strength = m.at<float>(kGlow + static_cast<uint32_t>(i) * 4); // the panel set's +0xf0
        const float bright = m.at<float>(kGlow + 0x78 + static_cast<uint32_t>(i) * 4); // +0x168
        int v = -0x59 - ftol(bright * -100.0f);
        if (100 < v)
            v = 100;
        else if (v < 0)
            v = 0;
        // (the original tests i * 0x6c against -0x6c: always true)
        {
            const uint32_t b0 = static_cast<uint32_t>(100 - v) & 0xff, b1 = static_cast<uint32_t>(100 - v / 2) & 0xff,
                           b2 = static_cast<uint32_t>(v + 100) & 0xff;
            const uint32_t colour = b2 << 16 | b1 << 8 | b0; // (the top byte: the stack's)
            if (!e.glow_on) {
                e.glow = add_ambient(scene_, e.square, colour);
                e.glow_on = 1;
            } else {
                set_colour(e.square, e.glow, colour);
            }
        }
        // GetObjectProperties (the drawn place), WorldToScreen (in screen pixels; the
        // original passes them to DrawPolygon as they are)
        if (!e.square)
            continue;
        const float* p = e.square->drawn;
        if (p[2] == 0.0f)
            continue;
        const float kk = -(scene_.focal / p[2]);
        const float sx = kk * p[0] + scene_.half_w, sy = kk * p[1] + scene_.half_h;
        // (a sin() whose result is dropped, with the effects on)
        if (0.0f < strength && effects) {
            const double period = 1.0 / (static_cast<double>(i) / 8.0 + 1.0);
            const float t = static_cast<float>(std::fmod(static_cast<double>(time), period) * 2.0);
            prims_.draw_polygon(ftol(sx - 20.0f), ftol(sy - 37.0f), 0x28, 0x3c, 0, 0x36, 0x5a, 100, t, 0);
            prims_.draw_polygon(ftol(sx - 20.0f), ftol(sy - 37.0f), 0x28, 0x3c, 0, 0x36, 0x5a, 100, t, 3);
        }
    }
}

// ---- the animation ----

void Diplomacy::animate_scene()
{
    // DiplomacyUI_AnimateScene: the opening (progress 0 to 80) and closing, the balls
    // flying in, the squares, the tube's turn, the panels, the camera, the render
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float P = F(kProgress);
    if (!B(kOpened) && 80.0f <= P) {
        B(kOpened) = 1;
        B(kInitComplete) = 0;
    }
    const Handle sub = Scene::sub_object(background_, 1);
    if (60.0f <= P && !B(kClosing)) {
        for (int k : {0, 1, 3, 2, 7, 6, 5, 4})
            Scene::set_hidden(Scene::sub_object(sub, k), true);
        Scene::set_hidden(tube_, false);
    }
    Scene::set_anim_frame(background_, P);
    B(kSceneDrawn) = 1;
    float& fade = F(kEventFade);
    if (B(kOpened)) {
        if (!B(kClosing)) {
            if (0.0f < fade)
                fade = static_cast<float>(static_cast<double>(fade) - 0.03);
            if (fade < 0.0f)
                fade = 0.0f;
        } else {
            if (fade < 1.0f)
                fade = static_cast<float>(static_cast<double>(fade) + 0.09);
            if (1.0f < fade)
                fade = 1.0f;
        }
    }
    for (int i = 0; i < 6; i++) {
        Event& e = events_[i];
        const uint32_t pos = kEventPosX + static_cast<uint32_t>(i) * 0x10;
        const float f = 1.0f - P / 80.0f;
        const double a = static_cast<double>(f * 4.0f + static_cast<float>(i / 2));
        const double b = static_cast<double>(f * 3.0f + static_cast<float>(i / 2));
        const auto place = [&](Handle h) {
            const float y = static_cast<float>(std::cos(a) * 500.0 * f + F(pos + 4));
            const float x = static_cast<float>(std::sin(b) * 820.0 * f + F(pos));
            Scene::set_position(h, x, y, F(pos + 8));
        };
        place(e.ball);
        const bool live = i < I(kShown) && B(kActive + static_cast<uint32_t>(event_id(i)));
        if (live || !B(kOpened))
            Scene::add_rotation(e.ball, 0.02f, 0.02f, 0.02f); // 0x3ca3d70a
        else
            Scene::add_rotation(e.ball, -0.005f, 0, 0); // 0xbba3d70a
        float& bt = F(kBallTransparency + static_cast<uint32_t>(i) * 0x6c);
        if (0.5f < bt)
            bt = static_cast<float>(static_cast<double>(bt) - 0.02);
        Scene::set_transparency(e.ball, clamp01(bt));
        Scene::set_transparency(e.square, clamp01(fade));
        Scene::force_on(e.square, 0x200);
        if (i < I(kShown)) {
            const int race = B(kRace + static_cast<uint32_t>(event_id(i)));
            // (&g_DiplomacyUI_BackgroundObj + race * 8): "<race>a.bmp"; calls blocked:
            // "<race>b.bmp"
            const int t = B(event_rec(i) + kEvCallsBlocked) ? 2 * race - 1 : 2 * race - 2;
            Scene::set_texture(Scene::sub_object(e.square, 0), 0 <= t && t < 16 ? race_textures_[t] : nullptr);
        }
        if (B(kOpened) && B(kClosing))
            place(e.square);
    }
    {
        const bool hide = P <= 40.0f || P == 80.0f;
        for (int k = 0; k < 4; k++) {
            const Handle h = Scene::sub_object(sub, k);
            Scene::set_hidden(h, hide);
            Scene::set_anim_frame(h, P); // (child 3's frame set after the branch)
        }
    }
    if (B(kClosing)) {
        const float k = 1.0f - P / 80.0f;
        Scene::set_transparency(circle_, clamp01(k));
        Scene::set_position(circle_, 0, 0, k * 500.0f + F(kEventPosZ));
        Scene::add_rotation(circle_, 0.2f, 0, 0); // 0x3e4ccccd
    }
    if (60.0f <= P && !B(kClosing)) {
        I(kTubeSpin)++;
        const float spin = static_cast<float>(I(kTubeSpin));
        const Handle t0 = Scene::sub_object(tube_, 0), t1 = Scene::sub_object(tube_, 1);
        Scene::set_rotation(t0, 0, 0, spin / 220.0f);
        Scene::set_rotation(t1, 0, 0, spin / -90.0f);
        Scene::set_rotation(circle_, 0, 0, 0);
        const float y_axis[3] = {0, 1.0f, 0}; // (the double 0.0078125's words: 0, 1.0f)
        const float x_axis[3] = {1.0f, 0, 0};
        Scene::rotate_local(t0, y_axis, F(kTubeAngle));
        Scene::rotate_local(circle_, y_axis, F(kTubeAngle));
        Scene::rotate_local(t1, x_axis, F(kTubeAngle));
        const float tf = F(kTubeFrame);
        if (ftol(tf) == 0x1e) {
            Scene::set_position(tube_, 0, 0, F(kEventPosZ));
            Scene::set_position(circle_, 0, 0, F(kEventPosZ));
        } else {
            Scene::rotate_local(t0, y_axis, static_cast<float>(tf * 0.104716666));
            Scene::rotate_local(circle_, y_axis, static_cast<float>(tf * 0.104716666));
            const float d = 16.0f <= tf ? 29.0f - tf : tf;
            Scene::set_position(tube_, 0, 0, d * 30.0f + F(kEventPosZ));
            Scene::set_position(circle_, 0, 0, d * 30.0f + F(kEventPosZ));
            Scene::rotate_local(t1, x_axis, static_cast<float>(tf * 0.104716666));
            if (0xe < ftol(tf) && head_path_ != loaded_head_) {
                // the head's animation (re)started on the circle and the circle
                // shown: the animation is not ported, so the port leaves the circle
                // hidden (its texture would show only the placeholder picture)
                loaded_head_ = head_path_;
            }
        }
    }
    {
        // the background's moving part (its base place g_DiplomacyUI_Background0Base* is
        // never set: 0)
        const float f = 1.0f - P / 80.0f;
        Scene::set_position(child0_, 0, f * 200.0f, 0 - f * 1000.0f);
        const float r1 = static_cast<float>(std::sin(static_cast<double>(f * 2.1f)));
        const float r0 = static_cast<float>(std::sin(static_cast<double>(f + f)));
        Scene::set_rotation(child0_, r0 * 3.0f, r1 + r1, 0);
        float& idle = F(kIdleAnim);
        if (P == 80.0f) {
            idle += 0.25f;
            if (10.0f <= idle)
                idle = 0;
        }
        Scene::set_anim_frame(child0_, idle + P);
    }
    if (P <= 40.0f) {
        Scene::set_transparency(child0_, clamp01(1.35f - (P + P) / 80.0f));
    } else {
        // the three panels: the information, the offer below (as high as its lines) and
        // the answer at the information, opening with the progress
        const float s = (P / 80.0f + P / 80.0f) - 1.0f;
        const float info = F(kInfoPanelFade), wide = F(kWidePanelFade), txt = F(kTextPanelFade);
        const float h = static_cast<float>(I(kTextLineCount) * 14 + 10) * s;
        prims_.panel(I(kInfoX) - 10, ftol(static_cast<float>(I(kInfoY) + 0x28) - s * 50.0f), 0xac, ftol(s * 100.0f), 0, 0x36,
                     0x5a, ftol(255.0f - info), 0, 0x5a, 0x82, ftol(255.0f - (info + info)), false, 0.005f, 0.005f, 0, 0);
        prims_.panel(0xa0, ftol(static_cast<float>(I(kBottomTextY) - 9)), 0x1d1, ftol(h), 0, 0x36, 0x5a, ftol(255.0f - wide), 0,
                     0x5a, 0x82, ftol(255.0f - (wide + wide)), false, 0.005f, 0.005f, 0, 0);
        prims_.panel(I(kDefaultX) - 0x17, ftol(static_cast<float>(I(kInfoY) + 0xf) - s * 25.0f), 0x1b8, ftol(h), 0, 0x36, 0x5a,
                     ftol(255.0f - txt), 0, 0x5a, 0x82, ftol(255.0f - (txt + txt)), false, 0.005f, 0.005f, 0, 0);
        Scene::set_transparency(child0_, 0);
    }
    // the camera
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f; // 0x44160000
    const float hh = B(kPlayOpening) ? 250.0f - (P * 10.0f) / 80.0f : 240.0f;
    scene_.half_w = (static_cast<float>(I(kScreenW) - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(I(kScreenH) - 1) * hh) / 479.0f;
    {
        const double a = static_cast<double>(F(kLightClock) * 20.0f);
        const Handle top = scene_.world_object();
        const float o[3] = {static_cast<float>(std::sin(a) * 300.0), static_cast<float>(std::cos(a) * 200.0), -350.0f};
        Scene::set_light_vector(top, orange_light_, o);
        const float b[3] = {static_cast<float>(std::sin(a + 1.57075) * 300.0), static_cast<float>(std::cos(a + 1.57075) * 200.0),
                            -350.0f};
        Scene::set_light_vector(top, blue_light_, b);
    }
    if ((B(kPlayOpening) && !B(kOpened)) || B(kClosing)) {
        F(kBackgroundY) = (1.0f - P / 80.0f) * 29.0f;
        Scene::set_position(background_, 0, static_cast<float>(ftol(F(kBackgroundY))), -650.0f);
    }
    // (the chosen empire's head: UpdateAnimation_And_RenderIfTime on the circle's
    // texture, not ported)
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    update_event_squares();
    const int c = ftol(P / 80.0f * 128.0f);
    const uint32_t tint = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                          static_cast<uint32_t>(0xff - c) | 0xff000000u;
    draw_.fullscreen(0x34, tint); // UIImage_DrawFullscreen(0x34)
    scene_.render(false);
}

} // namespace ig2::ui
