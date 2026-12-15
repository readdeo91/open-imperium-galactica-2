// The colony screen's ground battle units: UpdateGroundWarObjects (0x4188b0), which
// makes a unit's models, and GrWar_UpdateSelectionVisuals (0x41a4b0), which places
// them each frame. Both write the unit's own fields as the original does (its flags,
// its place and orientation: GrWar_UpdateUnitPosition, GrWar_SetMoveTarget); they run
// only while the unit's planet is on the colony screen.
#include "ui/assets.h"
#include "ui/colony.h"
#include "ui/draw2d.h"
#include "ui/text.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/x87vec.h"

#include <cmath>
#include <set>
#include <stdexcept>
#include <string>

namespace ig2::ui {

namespace {

constexpr float kHalfPi = 1.5707964f; // 0x3fc90e56

void folders(Assets& assets, Memory& m, uint32_t vector, uint32_t textures)
{
    assets.vector_folder = mem_cstr(m, vector, 0x20);
    assets.texture_folder = mem_cstr(m, textures, 0x20);
}

} // namespace

void Colony::load_war_models()
{
    // ColonyEffects_Load (0x40ba60), the models the units use: racs2.xvb (+0x194, the
    // selection grid), akna.xvb (+0x198, the mine), manipulated.xvb (+0x19c, the
    // manipulation sign), hordozo.xvb (+0x1a4, the carrier). The rest of it (the
    // effects' textures and models): not ported.
    Memory& m = game_.mem;
    const std::string kept = assets_.vector_folder;
    assets_.vector_folder = "vector\\colony\\";
    war_grid_ = scene_.load_model(mem_cstr(m, 0x6aeff8, 0x20));
    war_mine_ = scene_.load_model(mem_cstr(m, 0x6af064, 0x20));
    war_sign_ = scene_.load_model(mem_cstr(m, 0x6af088, 0x20));
    war_carrier_ = scene_.load_model(mem_cstr(m, 0x6af098, 0x20));
    assets_.vector_folder = kept;
    // +0x14c friend.bmp, +0x150 enemy.bmp, +0x154 nyilak.bmp, +0x158 epuletkij.bmp
    // (g_Str_Friend_BMP 0x6aef00, g_Str_Enemy_BMP, g_Str_Arrows_BMP,
    // g_Str_BuildingSelection_BMP), from the colony's textures
    static const uint32_t names[4] = {0x6aef00, 0x6aef0c, 0x6aef18, 0x6aef24};
    for (int k = 0; k < 4; k++)
        overlay_textures_[k] = assets_.load_texture(mem_cstr(m, names[k], 0xc));
    // +0x1cc rcloud.bmp (g_Str_RedCloud_BMP2, the +0x1bc list's), and the effect
    // frame's empty object drawing the lists (Object_CreateEmpty(g_ColonyScene_
    // EffectFrame), RegisterObjectCallback(Colony_DrawEffectLists))
    smoke_texture_ = assets_.load_texture(mem_cstr(m, 0x6aee98, 0xc));
    // +0x120.. the shadows by tank base: kerekes, kozepes, lebego, mega, aknarako.bmp
    for (uint32_t k = 0; k < 5; k++)
        shadow_textures_[k] = assets_.load_texture(mem_cstr(m, 0x6aeec0 + k * 0xc, 0xc));
    // +0x160.. lens/flare.bmp, lens/sec1..sec7.bmp (0x6aef34, 0x10 apart)
    for (uint32_t k = 0; k < 8; k++)
        flare_textures_[k] = assets_.load_texture(mem_cstr(m, 0x6aef34 + k * 0x10, 0x10));
    Handle fx = scene_.create_empty(effect_frame_.get());
    fx->callback = [this] { draw_effect_lists(); };
}

void Colony::add_smoke(const GroundSmoke& e)
{
    // CreateVisualEffect (0x428f70) on the planet shown's +0x1bc list (the unit's
    // planet is the one shown): in views 3, 2, 15 and 13; with the list's planet
    // (+0x14) set it must be the one shown, and unless a network battle is on there
    // the player must own it, or be allied there (the battle's +0x8b1 + empire), or
    // see it (g_PlanetData +0xa4 + empire; empire 7 also when +0xab is clear)
    Memory& m = game_.mem;
    const int view = m.at<int32_t>(0x99c008), cur = m.at<int32_t>(0x982960), player = m.at<int32_t>(0x6d2c68);
    if (view != 3 && view != 2 && view != 0xf && view != 0xd)
        return;
    const int planet = m.at<int32_t>(0x788b24 + static_cast<uint32_t>(cur) * 0x8ec);
    if (planet != -1 && planet != cur)
        return;
    if (planet != -1 && !(m.at<int32_t>(0x99ec70) && cur == m.at<int32_t>(0x99ec74))) {
        const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188;
        if (m.at<uint8_t>(0x96f540 + p188) != static_cast<uint8_t>(player) &&
            !m.at<uint8_t>(0x789205 + static_cast<uint32_t>(player) + static_cast<uint32_t>(cur) * 0x8ec) &&
            !(player == 7 && !m.at<uint8_t>(0x96f5eb + p188)) &&
            !m.at<uint8_t>(0x96f5e4 + p188 + static_cast<uint32_t>(player)))
            return;
    }
    Scene::Particle q;
    q.x = e.x;
    q.y = e.y;
    q.z = e.z;
    q.vx = e.vx;
    q.vy = e.vy;
    q.vz = e.vz;
    q.red = e.red;
    q.green = e.green;
    q.blue = e.blue;
    q.fade = q.f28 = 0;
    q.size = e.size;
    q.kind = 3;
    q.frame = q.f3c = 0;
    smoke_[cur].push_back(q);
}

void Colony::update_smoke()
{
    // GrWar_UpdateEffects (0x420310), each battle's +0x1bc list in view 3 every 5th
    // frame; the smoke (kind 3): it fades by 15 a step (by 4 once past 190) and goes
    // past 240; it moves by its speed, which keeps 0.97 of itself, and grows by 0.5;
    // past 190 each colour moves a fifth of the way to the three's average (a float),
    // truncated. A dropped particle takes the last one's place, which is looked at next.
    Memory& m = game_.mem;
    const int frame = static_cast<int32_t>(m.at<float>(0x830440)); // g_GameTime_Frames
    if (m.at<int32_t>(0x99c008) != 3 || frame % 5 != 0)
        return;
    for (auto& [planet, list] : smoke_) {
        if (planet < 1 || planet > m.at<int32_t>(0x993f04)) // g_ScenarioNumPlanets
            continue;
        for (std::size_t i = 0; i < list.size(); i++) {
            Scene::Particle& p = list[i];
            if (p.kind != 3)
                continue;
            p.fade += p.fade < 0xbe ? 0xf : 4;
            if (0xf0 < p.fade) {
                list[i] = list.back();
                list.pop_back();
                i--;
                continue;
            }
            p.x = p.x + p.vx;
            p.y = p.vy + p.y;
            p.z = p.z + p.vz;
            p.vx = static_cast<float>(static_cast<double>(p.vx) * 0.97);
            p.vy = static_cast<float>(static_cast<double>(p.vy) * 0.97);
            p.vz = static_cast<float>(static_cast<double>(p.vz) * 0.97);
            p.size = static_cast<float>(static_cast<double>(p.size) + 0.5);
            if (0xbe < p.fade) {
                const float avg = static_cast<float>(static_cast<double>(p.red + p.green + p.blue) / 3.0);
                for (int* c : {&p.red, &p.green, &p.blue})
                    *c = static_cast<int>(static_cast<double>(avg - static_cast<float>(*c)) / 5.0 + static_cast<double>(*c));
            }
        }
    }
}

void Colony::draw_effect_lists()
{
    // Colony_DrawEffectLists (0x40a450), unless g_UI_AnimInProgress: the planet
    // shown's three effect lists (DrawParticleSystem). Only the +0x1bc list (mode 0,
    // added) has particles in the port; the +0 and +0x1d4 lists stay empty.
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x96e40c))
        return;
    const auto it = smoke_.find(m.at<int32_t>(0x982960));
    if (it != smoke_.end())
        scene_.draw_particle_system(it->second, m.at<int32_t>(0x788b1c + static_cast<uint32_t>(it->first) * 0x8ec),
                                    smoke_texture_);
}

void Colony::update_ground_war_objects(GroundUnit& u)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cur = I(0x982960);
    if (auto it = group_objects_.find(&u); it != group_objects_.end()) {
        // a new unit where a removed one was: the old one's objects are gone
        Scene::unregister(it->second.body);
        Scene::unregister(it->second.gun);
        group_objects_.erase(it);
    }
    GroupObjects& o = group_objects_[&u];
    Model* objects = object_frame_.get();
    Model* effects = effect_frame_.get();
    const uint32_t flags = u.get<uint32_t>(0x188);
    const auto load = [&](const std::string& name) {
        auto& model = war_models_[assets_.vector_folder + name];
        if (!model)
            model = scene_.load_model(name);
        return model;
    };
    if (flags & 0x20000) {
        // a mine: akna.xvb at 0.0066, at its cell's middle on the ground
        o.body = scene_.create_scaled(war_mine_, objects, 0.0066f); // 0x3bd844d0
        Scene::force_on(o.body, 0x2000);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x30);
        Scene::set_position(o.body, 0, 0, 0);
        Scene::set_rotation(o.body, 0, kHalfPi, 0);
        // g_pTempObjectPool freed; StartObjectIteration (with the 0x400 flag off)
        Scene::force_on(o.body, 0x400);
        const auto verts = scene_.gather_vertices();
        Scene::force_off(o.body, 0x400);
        const double w = F(0x6aea8c), h = F(0x6aea90); // g_PlanetWidth, g_PlanetHeight
        const float x = static_cast<float>(-((w * (((static_cast<float>(u.get<int32_t>(0x1a0)) + 0.5) / 2.0) / 99.0) * 100.0) / 99.0 - w / 2.0));
        const float y = static_cast<float>((h * (((static_cast<float>(u.get<int32_t>(0x1a4)) + 0.5) / 2.0) / 99.0) * 100.0) / 99.0 - h / 2.0);
        u.set<float>(0x1d4, x);
        u.set<float>(0xc, x);
        u.set<float>(0x1d8, y);
        u.set<float>(0x10, y);
        const float g = terrain_height_under(verts, x, y, cur - 1); // GetTerrainHeight
        u.set<float>(0x1dc, g);
        Scene::set_position(o.body, g - 5.0f, x, y);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x200);
        return;
    }
    const int chassis = u.get<int32_t>(0x134);
    const bool turret = flags & 0x4000000;
    const bool gun = u.raw[0x130] != 0;
    if (!turret) {
        // the body: the chassis's model (g_Str_Wheeled_XVB + chassis x 0x38, its folder
        // by the record's +0x34: 0 starmap\transfer, 1 spacewar, 2 talalmanyok,
        // 3 colony), its texture the owner's (tankok\<chassis><owner, at most 10>.bmp)
        const uint32_t rec = static_cast<uint32_t>(chassis) * 0x38;
        const int kind = I(0x6a9ae4 + rec);
        if (kind == 0)
            folders(assets_, m, 0x6af5d0, 0x6af5ec);
        if (kind == 1)
            folders(assets_, m, 0x6af608, 0x6af61c);
        if (kind == 2)
            folders(assets_, m, 0x6af630, 0x6af644);
        if (kind == 3)
            folders(assets_, m, 0x6af65c, 0x6af66c);
        auto model = load(mem_cstr(m, 0x6a9ab0 + rec, 0x34)); // LoadModelXVB_2
        o.body = scene_.create_unit(model, objects, ((F(0x6acf38 + static_cast<uint32_t>(chassis) * 4) / 1024.0f) / 10.0f) / 5.0f);
        Scene::force_on(o.body, 0x2000);
        int owner = u.get<int32_t>(0x194);
        if (10 < owner)
            owner = 10;
        static const uint32_t names[5] = {0x6af680, 0x6af698, 0x6af6ac, 0x6af6c0, 0x6af6d4};
        if (chassis >= 0 && chassis < 5) {
            std::string name = mem_cstr(m, names[chassis], 0x20);
            if (const auto at = name.find("%d"); at != std::string::npos)
                name.replace(at, 2, std::to_string(owner));
            Scene::set_texture(Scene::sub_object(o.body, 0), assets_.load_texture(name));
        }
        Scene::set_position(o.body, 0, 0, 0);
        Scene::set_rotation(o.body, 0, kHalfPi, 0);
        Scene::set_position(o.body, u.get<float>(0x1dc), u.get<float>(0x1d4), u.get<float>(0x1d8));
        folders(assets_, m, 0x6af6ec, 0x6af6fc);
        grwar_update_unit_position(game_, u);
        scene_.add_light(o.body, 0, 0x4b4b4b, nullptr); // Light_AddAmbient
    }
    folders(assets_, m, 0x6af710, 0x6af720);
    // g_EmpireUnitDesigns[+0x198] + +0x15c x 0x84 (read only for a tank: a turret's
    // +0x15c is its building type)
    const uint8_t* design = turret ? nullptr : unit_design(game_, u.get<int32_t>(0x198), u.get<int32_t>(0x15c));
    if (!turret && I(0x6a96bc + (static_cast<uint32_t>(design[0x51]) - 0xa1) * 0x38) == 2)
        folders(assets_, m, 0x6af734, 0x6af748);
    if (!turret) {
        if (gun) {
            // the gun: the design's first weapon (+0x51, else +0x52) among gepagyuv0..,
            // 0x11 for none or weapon 0x9c, 0x12 for 0x9d
            int b = design[0x51];
            int w = 0;
            if ((b == 0 && (b = design[0x52]) == 0) || (w = b - 0xa1) == -5)
                w = 0x11;
            else if (w == -4)
                w = 0x12;
            auto model = load(mem_cstr(m, 0x6a9688 + static_cast<uint32_t>(w) * 0x38, 0x34)); // LoadModelXVB
            if (w < 0x11) {
                o.gun = scene_.create_unit(model, objects,
                                           (F(0x6acf4c + static_cast<uint32_t>(w + chassis * 9) * 4) / 1024.0f) / 10.0f);
            } else {
                if (w == 0x11)
                    o.gun = scene_.create_unit(model, objects, 1.95e-05f); // 0x37a3d70a
                else if (w == 0x12)
                    o.gun = scene_.create_unit(model, objects, 8.8e-05f); // 0x38b851ec
                if (o.gun)
                    Scene::force_on(o.gun, 0x20);
            }
            if (o.gun) {
                Scene::force_on(o.gun, 0x2000);
                scene_.add_light(o.gun, 0, 0x4b4b4b, nullptr);
            }
        }
    } else if (gun) {
        // a turret's gun: gepagyuv0.. + (its type - 0x98)
        const int type = u.get<int32_t>(0x15c);
        auto model = load(mem_cstr(m, 0x6a9688 + static_cast<uint32_t>(type - 0x98) * 0x38, 0x34));
        o.gun = scene_.create_unit(model, objects, (F(0x6acc94 + static_cast<uint32_t>(type) * 4) / 1024.0f) / 10.0f);
        scene_.add_light(o.gun, 0, 0x191919, nullptr);
        Scene::force_on(o.gun, 0x2000);
    }
    if (gun && o.gun)
        Scene::set_rotation(o.gun, 0, kHalfPi, 0);
    if (!turret) {
        const double a = u.get<float>(0x1c0);
        if (gun && o.gun)
            Scene::set_position(o.gun, -10.0f, static_cast<float>(std::cos(a) * -25.0), static_cast<float>(std::sin(a) * -25.0));
    } else if (gun && o.gun) {
        Scene::set_position(o.gun, u.get<float>(0x1dc), u.get<float>(0x1d4), u.get<float>(0x1d8));
    }
    folders(assets_, m, 0x6af760, 0x6af770);
    if ((u.get<uint32_t>(0x188) & 0x8000) && u.get<int32_t>(0x194) == I(0x6d2c68) && gun) {
        // a unit being built (0x8000) of the player's: half transparent
        if (o.gun)
            Scene::set_transparency(o.gun, 0.5f);
        if (u.raw[0x130] && o.body)
            Scene::set_transparency(o.body, 0.5f);
    }
    if (!(u.get<uint32_t>(0x188) & 0x4000000)) {
        // the selection grid (0.06) and the manipulation sign (0.04) in the effects'
        // frame, hidden; the carrier (0.04) high above. Their place: the original's
        // locals there are 0 (local_78, local_70, local_6c's low half).
        o.grid = scene_.create_scaled(war_grid_, effects, 0.06f); // 0x3d75c28f
        for (uint32_t f : {8u, 4u, 0x20u, 1u})
            Scene::force_off(o.grid, f);
        Scene::set_rotation(o.grid, 0, kHalfPi, 0);
        Scene::set_position(o.grid, -5.0f, 0, 0);
        Scene::set_hidden(o.grid, true);
        o.sign = scene_.create_scaled(war_sign_, effects, 0.04f); // 0x3d23d70a
        for (uint32_t f : {8u, 4u, 0x20u, 1u})
            Scene::force_off(o.sign, f);
        Scene::set_rotation(o.sign, 0, kHalfPi, 0);
        Scene::set_position(o.sign, -5.0f, 0, 0);
        Scene::set_hidden(o.sign, true);
        o.carrier = scene_.create_scaled(war_carrier_, objects, 0.04f);
        Scene::set_rotation(o.carrier, 0, kHalfPi, 0);
        Scene::set_position(o.carrier, -200.0f, 0, 0);
    }
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x30);
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x200);
}

void Colony::update_selection_visuals(GroundUnit& u)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto it = group_objects_.find(&u);
    GroupObjects none;
    GroupObjects& o = it != group_objects_.end() ? it->second : none;
    const auto flags = [&] { return u.get<uint32_t>(0x188); };
    const auto show = [](Handle h, bool on) {
        if (h)
            Scene::set_hidden(h, !on);
    };
    const int tick = I(0x830454); // g_GrWar_TickCounter
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    float bob = static_cast<float>(std::sin(static_cast<double>((static_cast<float>(u.get<int32_t>(0x244)) / 3.0f + static_cast<float>(tick)) / 5.0f)) * 2.5);
    uint32_t f = flags();
    if (!(f & 0x20000) && !(f & 0x4000000) && u.get<int32_t>(0x134) != 2)
        bob = bob - 3.0f;
    bool seen = true;
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec, p188 = static_cast<uint32_t>(cur) * 0x188;
    const uint8_t kept = B(0x78923f + pd); // g_PlanetData_IsVisibleOrSyncNeeded, restored at the end
    if (((player == 7 && !B(0x96f5eb + p188)) || B(0x96f5e4 + static_cast<uint32_t>(player) + p188) < 2) &&
        B(0x96f540 + p188) != static_cast<uint8_t>(player) && !B(0x789205 + pd + static_cast<uint32_t>(player)))
        B(0x78923f + pd) = 0;
    else
        B(0x78923f + pd) = 1;
    if (I(0x99ec70) != 0 && cur == I(0x99ec74))
        B(0x78923f + pd) = 1;
    // an enemy's mine is not seen until found (+0x28c); an advanced radar sees all
    if ((f & 0x20000) && u.get<int32_t>(0x194) != player && !u.raw[0x28c])
        seen = false;
    if (B(0x78922c + static_cast<uint32_t>(u.get<int32_t>(0x194)) + pd)) // g_GrWar_HasAdvancedRadar
        seen = true;
    if (!(f & 0x200000))
        bob = 0;
    const bool cheat = B(0x99c68c) != 0;
    const bool gun = u.raw[0x130] != 0;
    const float* M = reinterpret_cast<const float*>(u.raw.data() + 0x40);
    const auto top = [&] { return m.at<float>(0x6ad0b4 + static_cast<uint32_t>(u.get<int32_t>(0x134)) * 4); }; // g_GrWar_ChassisTopHeight
    const auto mat = [&](uint32_t off) { return u.get<float>(off); };
    // the body's place: its matrix's up axis x the chassis's height over the ground
    // point (+0x88..), lifted by the drop (+0x264.., when +0x278 bit 8)
    const auto place_body = [&](float lift) {
        const float t = top();
        float x, y, z;
        if (!(u.raw[0x278] & 8)) {
            x = mat(0x48) * t + mat(0x88) + lift;
            y = mat(0x54) * t + mat(0x8c);
            z = mat(0x60) * t + mat(0x90);
        } else {
            x = mat(0x48) * t + mat(0x26c) + mat(0x88);
            y = mat(0x54) * t + mat(0x264) + mat(0x8c);
            z = mat(0x60) * t + mat(0x268) + mat(0x90);
        }
        if (o.body)
            Scene::set_position(o.body, x, y, z);
    };
    const auto place_gun = [&] {
        const float fx = mat(0x48) * 12.0f - mat(0x44) * 10.0f;
        const float fy = mat(0x54) * 12.0f - mat(0x50) * 10.0f;
        const float fz = mat(0x60) * 12.0f - mat(0x5c) * 10.0f;
        const float t = top();
        float x, y, z;
        if (!(u.raw[0x278] & 8)) {
            z = mat(0x60) * t + mat(0x90) + fz;
            y = mat(0x54) * t + mat(0x8c) + fy;
            x = mat(0x48) * t + mat(0x88) + fx + bob;
        } else {
            z = mat(0x60) * t + mat(0x268) + mat(0x90) + fz;
            y = mat(0x54) * t + mat(0x264) + mat(0x8c) + fy;
            x = mat(0x48) * t + mat(0x26c) + mat(0x88) + fx + bob;
        }
        if (o.gun)
            Scene::set_position(o.gun, x, y, z);
    };
    const auto move = [&](bool body_first_at_origin) {
        // GrWar_SetMoveTarget, GrWar_CalculateMoveVector (0, 1, 0): the speed factor
        if (body_first_at_origin && o.body)
            Scene::set_position(o.body, 0, 0, 0);
        grwar_set_move_target(reinterpret_cast<float*>(u.raw.data() + 0x40), u.get<float>(0x1c0),
                              reinterpret_cast<float*>(u.raw.data() + 0x1c), u.raw[0x284] != 0);
        u.raw[0x284] = 0;
    };
    const auto speed = [&] {
        u.set<float>(0x150, (u.get<float>(0x20) + 1.0f) * 3.0f); // (0, 1, 0) x S: S[1]
        if (o.body)
            Scene::set_rotation_matrix(o.body, M);
    };
    const auto gun_matrix = [&](float* out) {
        const float axis[3] = {mat(0x48), mat(0x54), mat(0x60)};
        float r[9];
        x87::rotation_matrix(axis, -(u.get<float>(0x1c4) - u.get<float>(0x1c0)), r);
        x87::mat_mul(M, r, out);
    };
    if (!(f & 0x10))
        goto done;
    if ((B(0x78923f + pd) && seen) || cheat) {
        if (gun)
            show(o.gun, true);
        if (!(flags() & 0x4000000))
            show(o.body, true);
    }
    if (flags() & 0x204200) {
        const float axis[3] = {1, 0, 0};
        if (!(flags() & 0x4000000) && o.body)
            Scene::set_rotation(o.body, 0, kHalfPi, 0);
        if (!(flags() & 0x20000) && gun && o.gun)
            Scene::set_rotation(o.gun, 0, kHalfPi, 0);
        if (!(flags() & 0x4000000) && o.body)
            Scene::rotate_local(o.body, axis, u.get<float>(0x1c0));
        if (!(flags() & 0x20000) && gun && o.gun)
            Scene::rotate_local(o.gun, axis, u.get<float>(0x1c4));
        if (!(flags() & 0x4020000))
            grwar_set_move_target(reinterpret_cast<float*>(u.raw.data() + 0x40), u.get<float>(0x1c0),
                                  reinterpret_cast<float*>(u.raw.data() + 0x1c), u.raw[0x284] != 0);
        u.raw[0x284] = 0;
        if (!(flags() & 0x4020000)) {
            speed();
            if (o.body)
                place_body(bob);
            float g[9];
            gun_matrix(g);
            if (gun && o.gun)
                Scene::set_rotation_matrix(o.gun, g);
            u.set<float>(0x1d4, mat(0x8c));
            u.set<float>(0x1d8, mat(0x90));
            u.set<float>(0x1dc, mat(0x88));
        }
        if (!(flags() & 0x4000000)) {
            if (gun)
                place_gun();
        } else if (!(flags() & 0x20000) && gun && o.gun) {
            Scene::set_position(o.gun, u.get<float>(0x1dc), u.get<float>(0x1d4), u.get<float>(0x1d8));
        }
        u.set<uint32_t>(0x188, flags() & 0xffffbdffu);
    }
    if (!(flags() & 0x4000000) && (flags() & 0x8000) && u.get<int32_t>(0x194) == player) {
        // a unit being built: pulsing
        const double t5 = static_cast<double>(tick) / 5.0;
        if (gun && o.gun)
            Scene::set_transparency(o.gun, static_cast<float>((std::sin(t5) + 1.0) / 4.0 + 0.25));
        if (o.body)
            Scene::set_transparency(o.body, static_cast<float>((std::cos(t5) + 1.0) / 4.0 + 0.25));
    }
    {
        const float fade = static_cast<float>(1.0 - ((std::sin(static_cast<double>(tick) / 4.0) + 1.0) / 4.0 + 0.1));
        // the selection grid (selected, 0x10000)
        if (!(flags() & 0x20000)) {
            show(o.grid, (flags() & 0x10000) != 0);
            if (o.grid)
                Scene::set_transparency(o.grid, fade);
        }
        // the manipulation sign (0x1000000), turning
        if (!(flags() & 0x20000)) {
            show(o.sign, (flags() & 0x1000000) != 0);
            const float r = static_cast<float>(tick) / 10.0f;
            if (o.sign) {
                Scene::set_rotation(o.sign, r, r, r);
                Scene::set_transparency(o.sign, fade);
            }
        }
    }
    if (!(flags() & 2) || seen) {
        if (gun && !(flags() & 0x20000))
            show(o.gun, true);
        if (!(flags() & 0x4000000))
            show(o.body, true);
    } else {
        if (gun && !(flags() & 0x20000))
            show(o.gun, false);
        if (!(flags() & 0x4000000))
            show(o.body, false);
    }
    if ((u.get<uint32_t>(0x18c) & 4) && gun)
        show(o.gun, false); // a turret not placed until its building is finished
    if ((flags() & 0x40) && !(flags() & 0x200)) {
        if (!(flags() & 0x4020000)) {
            move(true);
            speed();
            place_body(bob);
            float g[9];
            gun_matrix(g);
            if (!(flags() & 0x20000) && gun && o.gun)
                Scene::set_rotation_matrix(o.gun, g);
            const float h = mat(0x88);
            u.set<float>(0x1dc, h);
            u.set<float>(0x1d4, mat(0x8c));
            u.set<float>(0x1d8, mat(0x90));
            if (!(flags() & 0x20000) && o.grid)
                Scene::set_position(o.grid, h - 7.0f, mat(0x8c), mat(0x90));
            if (!(flags() & 0x20000) && o.sign)
                Scene::set_position(o.sign, h - 7.0f, u.get<float>(0x1d4), u.get<float>(0x1d8));
            if (!(flags() & 0x20000) && gun)
                place_gun();
        } else if (gun && o.gun) {
            Scene::set_position(o.gun, u.get<float>(0x1dc), u.get<float>(0x1d4), u.get<float>(0x1d8));
        }
        u.set<uint32_t>(0x188, flags() & 0xffffffbfu);
    }
    if (flags() & 0x200000) {
        const float x = ((u.get<float>(0x1dc) - 7.0f) + bob) - 6.0f;
        if (!(flags() & 0x20000) && o.grid)
            Scene::set_position(o.grid, x, u.get<float>(0x1d4), u.get<float>(0x1d8));
        if (!(flags() & 0x20000) && o.sign)
            Scene::set_position(o.sign, x, u.get<float>(0x1d4), u.get<float>(0x1d8));
    }
    if (!(flags() & 0x4020000) && o.carrier) {
        // the carrier over the unit while it is dropped (+0x264..; shown unless +0x278 bit 1)
        Scene::set_position(o.carrier, (u.get<float>(0x1dc) + u.get<float>(0x26c)) - 20.0f,
                            u.get<float>(0x1d4) + u.get<float>(0x264), u.get<float>(0x1d8) + u.get<float>(0x268));
        show(o.carrier, !(u.raw[0x278] & 1));
    }
    if ((flags() & 2) && !seen) {
        if (gun && !(flags() & 0x20000))
            show(o.gun, false);
        if (!(flags() & 0x4000000))
            show(o.body, false);
    }
    if ((!B(0x78923f + pd) || !seen) && !cheat) {
        if (gun)
            show(o.gun, false);
        if (!(flags() & 0x4000000))
            show(o.body, false);
    }
    if ((flags() & 2) && !cheat) {
        if (gun && !(flags() & 0x20000))
            show(o.gun, false);
        if (!(flags() & 0x4000000))
            show(o.body, false);
    }
done:
    u.set<uint32_t>(0x188, flags() & 0xffffffdfu);
    B(0x78923f + pd) = kept;
}

void Colony::drop_removed_group_objects()
{
    std::set<const GroundUnit*> live;
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i))
            live.insert(g);
    for (auto it = group_objects_.begin(); it != group_objects_.end();) {
        if (live.count(it->first)) {
            ++it;
            continue;
        }
        // GrWar_RemoveOneTank: the body and the gun go; the grid, the sign and the
        // carrier stay in the scene where they were (the original does not free them)
        Scene::unregister(it->second.body);
        Scene::unregister(it->second.gun);
        it = group_objects_.erase(it);
    }
}

void Colony::unregister_planet_objects()
{
    // UnregisterPlanetObjects (0x40e8b0): each unit with objects (0x10) loses its
    // body and gun, and the flag
    for (int i = 0; i < group_count(); i++) {
        GroundUnit* g = group(i);
        if (!g || !(g->get<uint32_t>(0x188) & 0x10))
            continue;
        if (auto it = group_objects_.find(g); it != group_objects_.end()) {
            if (!(g->get<uint32_t>(0x188) & 0x4000000))
                Scene::unregister(it->second.body);
            if (g->raw[0x130])
                Scene::unregister(it->second.gun);
        }
        g->set<uint32_t>(0x188, g->get<uint32_t>(0x188) & 0xffffffefu);
    }
    group_objects_.clear();
}

void Colony::draw_selected_overlay(GroundUnit& u)
{
    // UnitGroup_DrawSelectedOverlay (0x419c30), for a unit shown (+0x188 bit 0x10),
    // selected (8) and not hidden (0x20)
    const uint32_t f = u.get<uint32_t>(0x188);
    if (!(f & 0x10) || !(f & 8) || (f & 0x20))
        return;
    draw_ground_quad(u);
    draw_target_marker(u);
    // the body's drawn place (+0x160), a turret's gun's (+0x168) when it has one; a
    // turret without a gun leaves the original's place uninitialised (stack garbage):
    // the port draws nothing then
    auto it = group_objects_.find(&u);
    if (it == group_objects_.end())
        return;
    Handle h = (f & 0x4000000) ? (u.raw[0x130] ? it->second.gun : Handle{}) : it->second.body;
    if (!h)
        return;
    const float p[3] = {h->drawn[0] * 1024.0f, h->drawn[1] * 1024.0f, h->drawn[2] * 1024.0f}; // GetObjectProperties
    if (!(p[2] < 0.0f))
        return;
    // WorldToScreen, then to 640x480
    const float k = -(scene_.focal / p[2]);
    float sx = k * p[0] + scene_.half_w, sy = k * p[1] + scene_.half_h;
    // +0xe8 halved each frame it is drawn
    u.set<int32_t>(0xe8, u.get<int32_t>(0xe8) / 2);
    const int n = u.get<int32_t>(0x190);
    // the tanks alive (+0x154's counts above 0), counted once (+0x125, +0x128)
    const auto alive = [&] {
        if (u.raw[0x125])
            return u.get<int32_t>(0x128);
        int c = 0;
        for (int i = 0; i < n; i++)
            if (static_cast<std::size_t>(i) < u.list154.size() && u.list154[static_cast<std::size_t>(i)] > 0)
                c++;
        u.raw[0x125] = 1;
        u.set<int32_t>(0x128, c);
        return c;
    };
    const int count = alive();
    sx = (sx * 639.0f) / static_cast<float>(scene_.dev().width() - 1);
    sy = (sy * 479.0f) / static_cast<float>(scene_.dev().height() - 1);
    if (1 < count)
        text_.draw(std::to_string(alive()).c_str(), static_cast<int>(sx - 8.0f), static_cast<int>(sy - 8.0f), 4, 2, 0xd, 2); // DrawInt
    if (f & 4) // retreating: the text (3, 5, 4) under it
        text_.draw(game_.text.get(3, 5, 4).c_str(), static_cast<int>(sx), static_cast<int>(sy + 10.0f), 5, 2, 0xd, 6);
}

void Colony::draw_ground_quad(GroundUnit& u)
{
    // UnitGroup_DrawGroundQuad (0x41c030): friend.bmp under the player's unit,
    // enemy.bmp under another's, +0xec on each side of its place, at its ground
    // height (5 below for a tank), alpha +0xf0; each triangle first adds
    // 1 + rand() % 3 to g_ParticleEffect_Counter2
    Memory& m = game_.mem;
    TextureRecord* tex = overlay_textures_[u.get<int32_t>(0x194) == m.at<int32_t>(0x6d2c68) ? 0 : 1];
    const float s = u.get<float>(0xec);
    const float x0 = u.get<float>(0x1d4) - s, x1 = s + u.get<float>(0x1d4);
    const float y1 = s + u.get<float>(0x1d8), y0 = u.get<float>(0x1d8) - s;
    const float h = u.get<float>(0x1dc) + ((u.get<uint32_t>(0x188) & 0x4000000) ? 0.0f : -5.0f);
    const uint32_t colour = static_cast<uint32_t>(u.get<int32_t>(0xf0)) << 24 | 0xffffff;
    const auto vert = [&](float px, float py, float tu, float tv) {
        TLVertex t{};
        t.x = h;
        t.y = px;
        t.z = py;
        t.rhw = 0.5f;
        t.diffuse = colour;
        t.u = tu;
        t.v = tv;
        return t;
    };
    int32_t& counter = m.at<int32_t>(0x83046c);
    const TLVertex a[3] = {vert(x0, y1, 0, 1), vert(x1, y1, 1, 1), vert(x1, y0, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(a, 3, 3, tex);
    const TLVertex c[3] = {vert(x0, y1, 0, 1), vert(x0, y0, 0, 0), vert(x1, y0, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(c, 3, 3, tex);
}

void Colony::draw_target_marker(GroundUnit& u)
{
    // UnitGroup_DrawTargetMarker (0x41c310): with a target (+0x23c not 10000) and
    // +0x188 bit 0x100, the target's square once a frame: nyilak.bmp on a unit (its
    // +0x124 marks it drawn), epuletkij.bmp on a building (-slot; the object data's
    // +0x94 marks it); alpha +0xfc; each triangle first adds 1 + rand() % 3 to
    // g_ParticleEffect_Counter3
    Memory& m = game_.mem;
    const int t = u.get<int32_t>(0x23c);
    if (t == 10000 || !(u.get<uint32_t>(0x188) & 0x100))
        return;
    const int planet = u.get<int32_t>(0x280);
    GroundUnit* target = nullptr;
    if (-1 < t) {
        target = group(t);
        if (!target || target->raw[0x124])
            return;
        target->raw[0x124] = 1;
    }
    TextureRecord* tex = overlay_textures_[t < 0 ? 3 : 2];
    if (t < 0) {
        const std::size_t k = static_cast<std::size_t>(-t - 1);
        if (k < building_marked_.size()) {
            if (building_marked_[k])
                return;
            building_marked_[k] = 1;
        }
    }
    float hx = u.get<float>(0xf8), hy = 0, off = (u.get<uint32_t>(0x188) & 0x4000000) ? 0.0f : -5.0f;
    float x = 0, y = 0, h = 0;
    if (t < 0) {
        const uint32_t rec = m.at<uint32_t>(0x99e918 + static_cast<uint32_t>(planet) * 4) + static_cast<uint32_t>(-t) * 0x20;
        const uint32_t type = m.at<uint8_t>(rec);
        const int ix = static_cast<int>(m.at<float>(rec + 0xc)), iy = static_cast<int>(m.at<float>(rec + 0x10));
        const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
        const int cx = m.at<int32_t>(0x6ad124 + type * 0x6c), cy = m.at<int32_t>(0x6ad128 + type * 0x6c);
        const float odd_x = std::fmod(static_cast<double>(cx), 2.0) != 0 ? 1.0f : 0.0f;
        const float odd_y = std::fmod(static_cast<double>(cy), 2.0) != 0 ? 1.0f : 0.0f;
        x = -(((((static_cast<float>(ix) + odd_x * 0.5f) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
        y = ((((static_cast<float>(iy) + odd_y * -0.5f) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f;
        float d = u.get<float>(0xf8) - 45.0f;
        d = d + d;
        h = m.at<float>(rec + 0x14);
        const float scale = m.at<float>(0x6ad134 + type * 0x6c); // g_UnitConfig_FloatArray_1
        hx = static_cast<float>(cx * 0x28) * scale + d;
        hy = static_cast<float>(cy * 0x28) * scale + d;
        off = m.at<float>(0x6a7e20 + type * 4) - 20.0f; // g_UnitConfig_FloatArray_2
    } else {
        x = target->get<float>(0x1d4);
        y = target->get<float>(0x1d8);
        h = target->get<float>(0x1dc);
        hy = hx;
    }
    h = h + off;
    const uint32_t colour = static_cast<uint32_t>(u.get<int32_t>(0xfc)) << 24 | 0xffffff;
    const auto vert = [&](float px, float py, float tu, float tv) {
        TLVertex v{};
        v.x = h;
        v.y = px;
        v.z = py;
        v.rhw = 0.5f;
        v.diffuse = colour;
        v.u = tu;
        v.v = tv;
        return v;
    };
    int32_t& counter = m.at<int32_t>(0x830470);
    const TLVertex a[3] = {vert(x - hx, y + hy, 0, 1), vert(x + hx, y + hy, 1, 1), vert(x + hx, y - hy, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(a, 3, 3, tex);
    const TLVertex c[3] = {vert(x - hx, y + hy, 0, 1), vert(x - hx, y - hy, 0, 0), vert(x + hx, y - hy, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(c, 3, 3, tex);
}


void Colony::draw_battle_and_flare()
{
    // Colony_DrawBattleAndFlare (0x45cac0): GrWar_DrawBattle (0x42d380) on the planet
    // shown's battle: each used group that is not gone (+0x188 bit 2) nor a mine or
    // turret (0x4020000) with its tank base's shadow texture (SetSurfacePalette(battle
    // +0x120 + base x 4); the base must not be negative, GameAssert)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    for (int i = 0; i < group_count(); i++) {
        GroundUnit* g = group(i);
        if (!g)
            continue;
        const uint32_t f = g->get<uint32_t>(0x188);
        if ((f & 2) || (f & 0x4020000))
            continue;
        if (g->get<int32_t>(0x134) < 0)
            throw std::logic_error("GrWar_DrawBattle: GameAssert (TankBase >= 0)");
        draw_unit_and_path_marks(*g);
    }
    // the projectiles (GrWar_DrawProjectile): the core makes none (Colony_
    // TickBattleEffects throws on one)
    for (int i = 0; i < m.at<int32_t>(0x8249dc); i++) // g_GrWar_ProjectileCount
        game_.not_ported("GrWar_DrawBattle: a projectile (GrWar_DrawProjectile)");
    // the line queue (g_LineQueue_End0 0x802af8: from -0x10, to +0, colour +0x10, 0x24
    // apart), then emptied
    int32_t& lines = m.at<int32_t>(0x830458); // g_LineQueue_Count
    for (int i = 0; i < lines; i++) {
        const uint32_t e = 0x802af8 + static_cast<uint32_t>(i) * 0x24;
        const float a[3] = {m.at<float>(e - 0x10), m.at<float>(e - 0xc), m.at<float>(e - 8)};
        const float b[3] = {m.at<float>(e), m.at<float>(e + 4), m.at<float>(e + 8)};
        scene_.draw_line_3d(a, b, m.at<uint32_t>(e + 0x10));
    }
    lines = 0;
    // each g_Colony_EffectObjectList object's draw (the wreck markers, 0x439cf0): the
    // core keeps only their fades, not their places
    if (!game_.colony_wrecks.empty())
        game_.not_ported("Colony_DrawBattleAndFlare: the wreck markers (0x439cf0)");
    // in clear weather the lens flare at the sun's place
    if (m.at<uint8_t>(0x8304aa)) // g_Colony_ClearWeather
        draw_lens_flare(m.at<float>(0x824a08), m.at<float>(0x824a0c), 0xff, 160.0f);
    (void)cur;
}

void Colony::mark_sun_pixel()
{
    // Colony_MarkSunPixel (0x43eff0), g_Colony_SunObject's callback, in clear weather:
    // the sun (-2000, -6000, -6000) kept at 0x824a08 into view space; in front (z < 0)
    // to the screen (WorldToScreen: screen pixels, into 0x824a08 / 0x824a0c); inside
    // -10..650 x -10..490 (640 units, though these are pixels: kept) it stays and a red
    // dot is drawn there (DrawDot_Opaque, which scales 640 units to the screen), else
    // both are -1. Colony_DrawLensFlare reads that pixel back.
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0x8304aa))
        return;
    float& sx = m.at<float>(0x824a08);
    float& sy = m.at<float>(0x824a0c);
    sx = -2000.0f;
    sy = -6000.0f;
    m.at<float>(0x824a10) = -6000.0f;
    const float w[3] = {sx, sy, m.at<float>(0x824a10)};
    float v[3];
    scene_.to_view(w, v); // Camera_WorldToView
    bool on = false;
    if (v[2] < 0.0f) {
        const float k = scene_.focal / v[2];
        sx = -k * v[0] + scene_.half_w;
        sy = -k * v[1] + scene_.half_h;
        on = sx < 650.0f && sy < 490.0f && !(sx < -10.0f) && !(sy < -10.0f);
    }
    if (!on) {
        sx = -1.0f;
        sy = -1.0f;
        return;
    }
    if (sx != -1.0f)
        draw_.dot(static_cast<int>(sx), static_cast<int>(sy), 0xff, 0, 0, false); // __ftol
}

void Colony::draw_lens_flare(float x, float y, int alpha, float size)
{
    // Colony_DrawLensFlare (0x43f140)(x, y, alpha, size), in 640 units: the pixel at
    // (x, y) on the screen ((W - 1) x ftol / 639, (H - 1) x ftol / 479) read back when
    // inside 0..640 x 0..480; red >= 0xf0 with green and blue below 0xf (the sun's dot
    // not covered) sets g_Colony_LensFlareStep to 1, else -1 (Colony_UpdateLensFlare
    // grows or shrinks g_Colony_LensFlareSize by 40 a step). The size starts at and is
    // capped to `size`; above 1, with the sun on screen (x not -1), the flare
    // (alpha = ftol(size / 160 x 255)) and its seven sections along the line through
    // the screen's centre (d = the centre less the sun):
    //   flare at the sun, size; sec1 at 1.2 d, size; sec7 (0.9, 1) d, size / 2; sec6
    //   (0.6, 0.8) d, size / 4; and from the other side, sec4 0.1, size / 8; sec3 0.3,
    //   size / 8; sec5 (0.6, 0.7), size / 16; sec2 1.3, size / 16
    // (`alpha` itself is unused: the alpha comes from the size.)
    (void)alpha;
    Memory& m = game_.mem;
    const float dx = 320.0f - x, dy = 240.0f - y;
    float len = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
    if (len == 0.0f)
        len = 0.01f;
    const float nx = dx / len, ny = dy / len;
    uint32_t px = 0;
    if (0.0f <= x && 0.0f <= y && x < 640.0f && y < 480.0f) {
        const int W = scene_.dev().width(), H = scene_.dev().height();
        const int py = ((H - 1) * static_cast<int>(y)) / 0x1df;
        const int pxx = ((W - 1) * static_cast<int>(x)) / 0x27f;
        px = scene_.dev().read_pixel(pxx, py); // BackBuffer_Lock, ReadScreenPixel
    }
    float& fsize = m.at<float>(0x6aeab0); // g_Colony_LensFlareSize
    if (fsize == -1.0f)
        fsize = size;
    const bool seen = (px & 0xff) >= 0xf0 && ((px >> 8) & 0xff) < 0xf && ((px >> 16) & 0xff) < 0xf;
    m.at<float>(0x6aeab4) = seen ? 1.0f : -1.0f; // g_Colony_LensFlareStep
    if (fsize > size)
        fsize = size;
    const float s = fsize;
    if (!(1.0f < s))
        return;
    const int a = static_cast<int>(static_cast<double>(s) / 160.0 * 255.0); // __ftol
    if (x == -1.0f)
        return;
    draw_flare_sprite(x, y, a, s, flare_textures_[0]);
    float ex = nx * len, ey = ny * len;
    const auto at = [](float d, double k, double c) { return static_cast<float>(static_cast<double>(d) * k + c); };
    draw_flare_sprite(at(ex, 1.2, 320.0), at(ey, 1.2, 240.0), a, s, flare_textures_[1]);
    draw_flare_sprite(at(ex, 0.9, 320.0), ey + 240.0f, a, s / 2.0f, flare_textures_[7]);
    draw_flare_sprite(at(ex, 0.6, 320.0), at(ey, 0.8, 240.0), a, s / 4.0f, flare_textures_[6]);
    ex = -ex;
    ey = -ey;
    draw_flare_sprite(at(ex, 0.1, 320.0), at(ey, 0.1, 240.0), a, s / 8.0f, flare_textures_[4]);
    draw_flare_sprite(at(ex, 0.3, 320.0), at(ey, 0.3, 240.0), a, s / 8.0f, flare_textures_[3]);
    draw_flare_sprite(at(ex, 0.6, 320.0), at(ey, 0.7, 240.0), a, s / 16.0f, flare_textures_[5]);
    draw_flare_sprite(at(ex, 1.3, 320.0), at(ey, 1.3, 240.0), a, s / 16.0f, flare_textures_[2]);
}

void Colony::draw_flare_sprite(float x, float y, int alpha, float size, TextureRecord* tex)
{
    // Colony_DrawFlareSprite (0x43ee00)(x, y, alpha, size): a square of `size` to each
    // side of (x, y) scaled from 640 units to the screen (the size not scaled), colour
    // alpha << 24 | 0xffffff, z 1/65536, rhw 0.5, through DrawTexturedTriangles_Blend
    // mode 1: the colour times its alpha (alpha 255), added (ONE, ONE), Z tested, not
    // written
    const float cx = (static_cast<float>(scene_.dev().width() - 1) * x) / 639.0f;
    const float cy = (static_cast<float>(scene_.dev().height() - 1) * y) / 479.0f;
    const uint32_t colour = static_cast<uint32_t>(alpha) << 24 | 0xffffff;
    const uint32_t al = colour >> 24;
    const uint32_t c = 0xff000000u | ((((colour >> 16) & 0xff) * al >> 8) << 16) | ((((colour >> 8) & 0xff) * al >> 8) << 8) |
                       ((colour & 0xff) * al >> 8);
    const auto vert = [&](float vx, float vy, float u, float v) {
        TLVertex t;
        t.x = vx;
        t.y = vy;
        t.z = 1.0f / 65536.0f;
        t.rhw = 0.5f;
        t.diffuse = c;
        t.u = u;
        t.v = v;
        return t;
    };
    const float x0 = cx - size, y0 = cy - size, x1 = cx + size, y1 = cy + size;
    const TLVertex q[6] = {vert(x0, y0, 0, 0), vert(x1, y0, 1, 0), vert(x1, y1, 1, 1),
                           vert(x0, y0, 0, 0), vert(x0, y1, 0, 1), vert(x1, y1, 1, 1)};
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = true;
    rs.z_write = false;
    rs.linear = true;
    scene_.dev().draw(rs, tex && tex->loaded ? &tex->tex : nullptr, q, 6);
}

void Colony::draw_unit_and_path_marks(GroundUnit& u)
{
    // UnitGroup_DrawModelAndPathMarks (0x41b440): with the planet's +0x8eb (battle
    // record) set: the shadow when the shadows option is on (and the card can) and,
    // unless a network battle is on there, the player sees the planet (satellite level
    // +0xa4 + empire at least 2; empire 7 only with +0xab), owns it, or is allied there
    // (+0x8b1 + empire); then for the player's selected group (+0x188 bit 8) a cross
    // under each waypoint left (+0x230 up to the count +0x22c, the list +0x234, 8 bytes
    // each: x, y in quarter cells), 10 below the ground, its arms 6 + 3 sin(tick / 10)
    // long, colour 0x808288be. (The core keeps no waypoints: the list stays empty.)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960), player = m.at<int32_t>(0x6d2c68);
    const uint32_t b = static_cast<uint32_t>(cur) * 0x8ec;
    if (!m.at<uint8_t>(0x78923f + b))
        return;
    const bool net = m.at<int32_t>(0x99ec70) && cur == m.at<int32_t>(0x99ec74);
    if (m.at<uint8_t>(0x7f8aa9) && m.at<uint8_t>(0x6ea190)) { // g_Option_Shadows, g_Render_ShadowMapSupported
        const uint32_t p = static_cast<uint32_t>(cur) * 0x188;
        bool draw = net;
        if (!draw && (player != 7 || m.at<uint8_t>(0x96f5eb + p)) &&
            m.at<uint8_t>(0x96f5e4 + p + static_cast<uint32_t>(player)) >= 2)
            draw = true;
        if (!draw && (m.at<uint8_t>(0x96f540 + p) == static_cast<uint32_t>(player) ||
                      m.at<uint8_t>(0x789205 + b + static_cast<uint32_t>(player))))
            draw = true;
        if (draw)
            draw_unit_shadow(u);
    }
    if (u.get<int32_t>(0x194) != player || !(u.get<uint32_t>(0x188) & 8))
        return;
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90); // g_PlanetWidth, g_PlanetHeight
    const uint32_t list = u.get<uint32_t>(0x234);
    for (int i = u.get<int32_t>(0x230); i < u.get<int32_t>(0x22c); i++) {
        const float y = static_cast<float>(m.at<int32_t>(list + static_cast<uint32_t>(i) * 8 + 4));
        const float x = static_cast<float>(m.at<int32_t>(list + static_cast<uint32_t>(i) * 8));
        const float px = -static_cast<float>(static_cast<double>(W * (((x / 2.0f) / 99.0f) * 100.0f) / 99.0f) -
                                             static_cast<double>(W) / 2.0);
        const float py = static_cast<float>(static_cast<double>(H * (((y / 2.0f) / 99.0f) * 100.0f) / 99.0f) -
                                            static_cast<double>(H) / 2.0);
        const float gx = x / 4.0f, gy = y / 4.0f;
        float ground = 0.0f;
        if (!(200.0f < gx) && !(200.0f < gy))
            ground = colony_get_terrain_height(game_, gx, gy, cur - 1);
        ground = ground - 10.0f;
        const auto arm = [&] {
            return std::sin(static_cast<double>(m.at<int32_t>(0x830454)) / 10.0) * 3.0 + 6.0; // g_GrWar_TickCounter
        };
        float a[3], c[3], va[3], vc[3];
        a[0] = c[0] = ground;
        a[1] = static_cast<float>(static_cast<double>(px) - arm());
        c[1] = static_cast<float>(arm() + static_cast<double>(px));
        a[2] = c[2] = py;
        scene_.to_view(a, va);
        scene_.to_view(c, vc);
        scene_.draw_line_3d(va, vc, 0x808288be);
        a[1] = c[1] = px;
        a[2] = static_cast<float>(static_cast<double>(py) - arm());
        c[2] = static_cast<float>(arm() + static_cast<double>(py));
        scene_.to_view(a, va);
        scene_.to_view(c, vc);
        scene_.draw_line_3d(va, vc, 0x808288be);
    }
}

void Colony::draw_unit_shadow(GroundUnit& u)
{
    // GrWar_DrawUnitModel (0x41b800): unless a mine or turret (0x4020000), a square of
    // half side R = g_GlobalFloatArray_1[base] (0x6ad0c8) around the unit's place
    // offset by g_GlobalFloatArray_2[base] (0x6ad0dc) on both axes, 2 below its height,
    // grey by g = 255; its uv corners turn with the heading (+0x1c0): (1 + sin, cos of
    // 0.785375 .. 5.497625 less the heading) / 2. A landing pod (+0x278 bit 8): g = 0
    // at +0x26c <= -200, else g = ftol(+0x26c / 200 x 255 + 255), R grows by
    // (255 - g) / 4 and the place moves by (+0x264, +0x268). Each of the two triangles
    // first adds 1 + rand() % 3 to g_ParticleEffect_Counter; drawn in mode 2 (the
    // background darkened by the texture's colour).
    Memory& m = game_.mem;
    if (u.get<uint32_t>(0x188) & 0x4020000)
        return;
    const double hd = static_cast<double>(u.get<float>(0x1c0));
    const auto half = [](double v) { return static_cast<float>((v + 1.0) * 0.5); };
    const float s1 = half(std::sin(0.785375 - hd)), c1 = half(std::cos(0.785375 - hd));
    const float s2 = half(std::sin(2.356125 - hd)), c2 = half(std::cos(2.356125 - hd));
    const float s3 = half(std::sin(3.9268750000000003 - hd)), c3 = half(std::cos(3.9268750000000003 - hd));
    const float s4 = half(std::sin(5.497625 - hd)), c4 = half(std::cos(5.497625 - hd));
    const int base = u.get<int32_t>(0x134);
    const uint32_t k = static_cast<uint32_t>(base) * 4;
    float X = u.get<float>(0x1d4) + m.at<float>(0x6ad0dc + k);
    float Y = u.get<float>(0x1d8) + m.at<float>(0x6ad0dc + k);
    float R = m.at<float>(0x6ad0c8 + k);
    int32_t g = 0xff;
    if (u.raw[0x278] & 8) {
        if (u.get<float>(0x26c) <= -200.0f) {
            g = 0;
        } else {
            g = static_cast<int32_t>(static_cast<double>(u.get<float>(0x26c)) / 200.0 * 255.0 + 255.0); // __ftol
            R = static_cast<float>(static_cast<double>(0xff - g) / 4.0 + static_cast<double>(R));
            X = X + u.get<float>(0x264);
            Y = Y + u.get<float>(0x268);
        }
    }
    // (g x 255) / 255 as the compiler's multiply, then 0xff in the top byte by an or
    const int32_t q = static_cast<int32_t>((static_cast<int64_t>(g) * 255) / 255);
    const uint32_t uq = static_cast<uint32_t>(q);
    const uint32_t colour = ((((uq | 0xffffff00u) << 8) | uq) << 8) | uq;
    const float h = u.get<float>(0x1dc) - 2.0f;
    const float xl = X - R, yh = R + Y, xh = R + X, yl = Y - R;
    const auto vert = [&](float px, float py, float tu, float tv) {
        TLVertex t{};
        t.x = h;
        t.y = px;
        t.z = py;
        t.rhw = 0.5f;
        t.diffuse = colour;
        t.u = tu;
        t.v = tv;
        return t;
    };
    TextureRecord* tex = 0 <= base && base < 5 ? shadow_textures_[base] : nullptr;
    int32_t& counter = m.at<int32_t>(0x830468); // g_ParticleEffect_Counter
    const TLVertex a[3] = {vert(xl, yh, c3, s3), vert(xh, yh, c2, s2), vert(xh, yl, c1, s1)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(a, 3, 2, tex);
    const TLVertex c[3] = {vert(xl, yh, c3, s3), vert(xl, yl, c4, s4), vert(xh, yl, c1, s1)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(c, 3, 2, tex);
}

} // namespace ig2::ui
