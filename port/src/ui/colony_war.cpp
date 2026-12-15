// The colony screen's ground battle units: UpdateGroundWarObjects (0x4188b0), which
// makes a unit's models, and GrWar_UpdateSelectionVisuals (0x41a4b0), which places
// them each frame. Both write the unit's own fields as the original does (its flags,
// its place and orientation: GrWar_UpdateUnitPosition, GrWar_SetMoveTarget); they run
// only while the unit's planet is on the colony screen.
#include "ui/assets.h"
#include "ui/colony.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/x87vec.h"

#include <cmath>
#include <set>
#include <string>

namespace ig2::ui {

namespace {

constexpr float kHalfPi = 1.5707964f; // 0x3fc90e56

// the original's folder strings are written with '/' (vector/colony/); the data
// files' names use '\\', as the other screens' folders
std::string folder(Memory& m, uint32_t a)
{
    std::string s = mem_cstr(m, a, 0x20);
    for (char& c : s)
        if (c == '/')
            c = '\\';
    return s;
}

void folders(Assets& assets, Memory& m, uint32_t vector, uint32_t textures)
{
    assets.vector_folder = folder(m, vector);
    assets.texture_folder = folder(m, textures);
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

} // namespace ig2::ui
