#include "ui/colony.h"

#include "ui/assets.h"
#include "ui/outbox.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/buildings.h"
#include "core/colony.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

constexpr float kHalfPi = 1.57075f; // 0x3fc90e56

// Object_MultiplyScale_NoRebuild (0x404de0): the scale matrix's rows times x, y, z
void multiply_scale(Handle h, float x, float y, float z)
{
    if (!h)
        return;
    for (int k = 0; k < 3; k++) {
        h->scale[k] *= x;
        h->scale[3 + k] *= y;
        h->scale[6 + k] *= z;
    }
}

// GetObjectTexture: the first material of the object's mesh
TextureRecord* object_texture(Handle h)
{
    if (!h || !h->model || !h->model->mesh || h->model->mesh->materials.empty())
        return nullptr;
    return h->model->mesh->materials[0];
}

} // namespace

std::shared_ptr<Model> Colony::unit_model(const std::string& name)
{
    auto& m = unit_models_[name];
    if (!m)
        m = scene_.load_model(name);
    return m;
}

void Colony::mark_occupancy(int x, int y, int w, int h, bool mark_border)
{
    Memory& m = game_.mem;
    const auto rem2 = [](int v) { return v % 2; }; // C's remainder (negative for a negative v)
    if (x >= 200 || y >= 200 || x < 0 || y < 0)
        return;
    const int x_hi = w / 2 + rem2(w) + x;
    const int x_lo = x - w / 2 - 1;
    const int y_hi = y + h / 2;
    const int y_lo = y - h / 2 - rem2(h) - 1;
    for (int i = x_lo; i < x_hi + 1; i++)
        for (int j = y_lo; j < y_hi + 1; j++) {
            uint8_t& c = m.at<uint8_t>(static_cast<uint32_t>(static_cast<int64_t>(0x77f5b0) + j * 200 + i));
            if (i == x_lo || j == y_lo || i == x_hi || j == y_hi) {
                if (mark_border)
                    c = static_cast<uint8_t>(c + 0x20);
            } else {
                c = 1;
            }
        }
}

float Colony::terrain_height_under(const std::vector<Scene::GatherVertex>& verts, float x, float y, int planet_index)
{
    // the range of the vertices' heights starts at 0 either way (the original's
    // minimum and maximum both start at 0)
    Memory& m = game_.mem;
    float lo = 0, hi = 0;
    for (const auto& v : verts) {
        if (v.x < lo)
            lo = v.x;
        if (hi < v.x)
            hi = v.x;
    }
    float best = verts.empty() ? 0.0f : -100000.0f;
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90); // g_PlanetWidth, Height
    for (const auto& v : verts) {
        if (!((v.x - lo) / (hi - lo) > 0.995f))
            continue;
        const float cx = 49.0f - (((W / 2.0f + v.y + x) / W) * 50.0f * 49.0f) / 50.0f;
        const float cy = (((H / 2.0f + v.z + y) / H) * 50.0f * 49.0f) / 50.0f;
        float h = 0;
        if (!(200.0f < cx) && !(200.0f < cy))
            h = colony_get_terrain_height(game_, cx, cy, planet_index);
        h -= v.x;
        if (best < h)
            best = h;
    }
    return best;
}

void Colony::load_planet_weather()
{
    // Colony_LoadPlanetWeather (0x445600)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec;
    const int weather = m.at<int32_t>(0x789224 + pd);   // g_PlanetData_Weather
    const int bg = m.at<int32_t>(0x789228 + pd);        // g_PlanetData_Background
    m.at<int32_t>(0x8249e8) = bg;                       // g_Colony_BackgroundIndex
    const auto& rec = game_.colony_backgrounds.at(static_cast<std::size_t>(bg)).raw;
    std::memcpy(&m.at<uint8_t>(0x827f38), rec.data() + 0x20, 12); // g_Colony_FogRed, Green, Blue
    const bool option = m.at<uint8_t>(0x8249ec) != 0;              // g_Option_Weather
    auto set = [&](uint8_t lightning, int rain_drops, int snow, uint8_t rain, uint8_t snowing, uint8_t clear) {
        m.at<uint8_t>(0x8304a4) = lightning;  // g_Weather_Lightning
        m.at<int32_t>(0x6ad130) = rain_drops; // g_Weather_RainDropCount
        m.at<int32_t>(0x6ad12c) = snow;       // g_Weather_SnowCount
        m.at<uint8_t>(0x8304a8) = rain;       // g_Weather_Rain
        m.at<uint8_t>(0x8304a9) = snowing;    // g_Weather_Snow
        m.at<uint8_t>(0x8304aa) = clear;      // g_Colony_ClearWeather
    };
    if (weather == 0 || !option)
        set(0, 0, 0, 0, 0, 1);
    if (weather == 2 && option)
        set(1, 1000, 0, 1, 0, 0);
    if (weather == 1 && option)
        set(0, 0, 1000, 0, 1, 0);
}

void Colony::weather_init_snow()
{
    // Weather_InitSnow (0x444db0): only while it snows. The flakes' sprite set
    // (0x824a18: the points 0x809ad8, 0x4c bytes each, 1000 of them, hopehely.bmp,
    // size 100) on the snow object (0x779750) in the world frame; each flake's
    // position is rolled twice (the second, smaller, box wins), then its size and
    // fall (0x81c3b8: 10, then x and y drift in -3..2).
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0x8304a9))
        return;
    auto& crt = game_.crt;
    const uint32_t set = 0x824a18;
    m.at<uint32_t>(set) = 0x809ad8;
    m.at<int32_t>(set + 0x10) = 1000;
    m.at<uint8_t>(set + 0xc) = 0;
    m.at<uint32_t>(set + 4) = scene_.texture_id(assets_.load_texture(mem_cstr(m, 0x6b124c, 32)));
    Handle snow = scene_.create_empty(world_frame_.get());
    snow->sprite_sets = set; // 0x404900(object, sets, 1)
    snow->sprite_set_count = 1;
    m.at<float>(set + 0x14) = 100.0f;
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const auto roll = [&](float span) {
        const int mod = ftol(span);
        return mod < 1 ? 0 : crt.rand() % mod;
    };
    for (int i = 0; i < 1000; i++) {
        const uint32_t p = 0x809ad8 + static_cast<uint32_t>(i) * 0x4c;
        const uint32_t v = 0x81c3bc + static_cast<uint32_t>(i) * 0xc;
        m.at<float>(p) = static_cast<float>(-roll(W / 10.0f));
        m.at<float>(p + 4) = static_cast<float>(roll(H)) - H / 2.0f;
        m.at<float>(p + 8) = static_cast<float>(roll(W)) - W / 2.0f;
        m.at<uint32_t>(p + 0xc) = 0x80ffffff;
        m.at<float>(p + 0x14) = static_cast<float>((static_cast<double>(crt.rand() % 5) / 3.0 + 1.0) * 10.0);
        m.at<float>(p + 4) = static_cast<float>(roll(W / 5.0f)) - W / 10.0f;
        m.at<float>(p + 8) = static_cast<float>(roll(H / 5.0f)) - H / 10.0f;
        m.at<uint32_t>(p + 0xc) = 0x80ffffff;
        m.at<float>(v - 4) = 10.0f;
        {
            const double r = static_cast<double>(crt.rand() % 0x32) / 30.0 + 1.0;
            m.at<float>(p + 0x14) = static_cast<float>(r + r);
        }
        m.at<float>(v) = static_cast<float>(crt.rand() % 6 - 3);
        m.at<float>(v + 4) = static_cast<float>(crt.rand() % 6 - 3);
    }
    Scene::set_position(snow, 0, m.at<float>(0x98fd4c), -m.at<float>(0x96e324));
}

void Colony::init_scene()
{
    // InitializeColony3DScene (0x448530)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cur = I(0x982960);
    B(0x6ea198) = B(0xa08ccc); // g_BuildingRes_Applied = g_Option_BuildingRes
    I(0x808ed8) = cur;         // g_SelectedPlanetID
    load_planet_weather();
    I(0x8304c0)++; // g_SceneInitializationCounter
    assets_.vector_folder = "vector\\colony\\";
    assets_.texture_folder = "textures\\colony\\";
    assets_.clear_texture_cache();
    scene_.reset();
    unit_models_.clear(); // InitializeModelCache
    assets_.texture_folder = "textures\\design_screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    assets_.texture_folder = "textures\\colony\\";
    selected_texture_ = assets_.load_texture("epkij.bmp"); // g_SelectedTexture_ID
    footprint_texture_ = assets_.load_texture(mem_cstr(game_.mem, 0x6aefd4, 0x10)); // ColonyEffects_Load's hazalap.bmp
    for (uint32_t k = 0; k < 14; k++) // ColonyEffects_LoadLandZTextures (g_Str_LandZ1_BMP ... at 0x6aedd8, 12 apart)
        landz_textures_[k] = assets_.load_texture(mem_cstr(game_.mem, 0x6aedd8 + k * 12, 12));
    // Render_SetFogRange(2000, 2200): the port draws no fog
    Model* world = scene_.world_model();
    world_frame_ = scene_.create_empty_model();
    panel_frame_ = scene_.create_empty_model();
    overlay_frame_ = scene_.create_empty_model();
    object_frame_ = scene_.create_empty_model();
    effect_frame_ = scene_.create_empty_model();
    preview_frame_ = scene_.create_empty_model();
    world_root_ = scene_.create_scaled(world_frame_, world, 1.0f);
    panel_root_ = scene_.create_scaled(panel_frame_, world, 1.0f);
    overlay_root_ = scene_.create_scaled(overlay_frame_, world, 1.0f);
    Scene::force_on(world_root_, 0x10000);
    Scene::force_on(panel_root_, 0x10000);
    Scene::force_on(overlay_root_, 0x10000);
    scene_.add_light(world_root_, 0, 0x969696, nullptr); // g_ColonyLight_WorldAmbient
    scene_.add_light(panel_root_, 0, 0x404040, nullptr); // g_ColonyLight_PanelAmbient
    {
        // the lightning's light (g_Colony_LightningLight): black until a flash
        const float v[3] = {1, 1, 0};
        scene_.add_light(world_root_, 1, 0, v);
    }
    // the background: the record's model at 11, stretched to 1.1 along z, turned a
    // quarter, 3000 behind
    const auto& bg = game_.colony_backgrounds.at(static_cast<std::size_t>(I(0x8249e8))).raw;
    background_ = scene_.create_scaled(scene_.load_model(reinterpret_cast<const char*>(bg.data())), world_frame_.get(), 11.0f);
    sun_ = scene_.create_empty(world_frame_.get()); // g_Colony_SunObject
    sun_->callback = [this] { mark_sun_pixel(); };
    multiply_scale(background_, 1.0f, 1.0f, 1.1f);
    Scene::set_rotation(background_, 0, kHalfPi, 0);
    Scene::set_position(background_, -3000.0f, 0, 0);
    Scene::force_on(background_, 0x20);
    Scene::force_off(background_, 0x100);
    Scene::force_off(background_, 1);
    {
        // fogalap.xvb: the fog's base at 12.1, 800 ahead; ProcessIteratedObject's
        // pass over its vertices (the fog's colours) is not ported
        Handle fog = scene_.create_scaled(scene_.load_model(mem_cstr(m, 0x6b131c, 32)), world_frame_.get(), 12.1f);
        Scene::force_off(fog, 1);
        Scene::force_off(fog, 0x100);
        Scene::set_rotation(fog, 0, kHalfPi, 0);
        Scene::set_position(fog, 800.0f, 0, 0);
        Scene::force_on(fog, 0x2000);
    }
    Handle bg_sub = Scene::sub_object(background_, 0);
    TextureRecord* bg_texture = object_texture(bg_sub); // g_Colony_BackgroundTexture
    bg_texture_ = bg_texture;
    scene_.add_light(background_, 0, 0, nullptr);       // g_ColonyLight_BackgroundAmbient (black)
    {
        const float v[3] = {10, 10, -10};
        scene_.add_light(world_root_, 1, 0xffffff, v);   // the sun
        scene_.add_light(panel_root_, 1, 0xffffff, v);   // g_ColonyLight_PanelDirectional
        scene_.add_light(overlay_root_, 1, 0xffffff, v); // g_ColonyLight_OverlayDirectional
    }
    // the terrain: the surface's model (+9) from vector\colony\terrainobj\, its
    // textures from textures\colony\terrainmap\<surface type>\ (its folder)
    const int map = B(0x96f543 + static_cast<uint32_t>(cur) * 0x188); // g_Planet_ColonyMapID
    const int surface = B(0x96f542 + static_cast<uint32_t>(cur) * 0x188); // g_Planet_SurfaceType
    const auto& surf = game_.colony_surfaces.at(static_cast<std::size_t>(map));
    assets_.vector_folder = "vector\\colony\\terrainobj\\";
    assets_.texture_folder = "textures\\colony\\terrainmap\\" + std::to_string(surface) + "\\";
    const std::shared_ptr<Model> terrain_model = scene_.load_model(reinterpret_cast<const char*>(surf.raw.data() + 9));
    terrain_ = scene_.create_scaled(terrain_model, world_frame_.get(), 1.0f);
    if (!B(0x7f8aa9)) // g_Option_Shadows
        Scene::force_off(terrain_, 0x800000);
    else
        Scene::force_on(terrain_, 0x800000);
    // each level of detail: "tt" and "fak" parts drawn their way, the lakes
    // ("tavak") see-through (Mesh_GetVertices keeps their vertices for the waves:
    // not ported)
    const bool shadows = B(0x7f8aa9) && B(0x6ea190) && B(0x6aeaa4);
    for (Model* lod = terrain_model.get(); lod; lod = Scene::next_level(lod)) {
        for (int i = Scene::next_sub_object(lod, "tt", 0); i != -1; i = Scene::next_sub_object(lod, "tt", i + 1)) {
            Handle h{lod, i};
            Scene::force_on(h, 0x10000);
            if (B(0x7f8aa9)) {
                if (shadows)
                    Scene::force_off(h, 0x800000);
                if (shadows)
                    Scene::force_on(h, 0x400000);
            }
        }
        for (int i = Scene::next_sub_object(lod, "fak", 0); i != -1; i = Scene::next_sub_object(lod, "fak", i + 1)) {
            Handle h{lod, i};
            Scene::force_on(h, 0x10000);
            Scene::force_on(h, 0x200);
            Scene::force_off(h, 1);
            Scene::force_on(h, 0x100);
            if (B(0x7f8aa9)) {
                if (shadows)
                    Scene::force_off(h, 0x800000);
                if (shadows)
                    Scene::force_on(h, 0x400000);
            }
            Scene::force_on(h, 0x20);
        }
        for (int i = Scene::next_sub_object(lod, "tavak", 0); i != -1; i = Scene::next_sub_object(lod, "tavak", i + 1)) {
            Handle h{lod, i};
            if (surface == 1 || surface == 5) {
                for (int k = 0; k < 2; k++) {
                    Handle s = Scene::sub_object(h, k);
                    if (!s)
                        continue;
                    // SetSubObjectEmissiveColor: the port has no emissive colour
                    Scene::force_on(s, 0xc000);
                    Scene::set_transparency(s, 0.28f);
                    Scene::force_on(s, 8);
                    Scene::force_off(s, 0x2000);
                    s->scale[8] = 0.1f; // +0x30 (and +0xa0, the matrix built from it)
                }
            } else {
                const float k = h->scale[8] / 0.5f;
                h->scale[8] = 0.5f;
                for (int j = 0; j < 2; j++) {
                    Handle s = Scene::sub_object(h, j);
                    if (!s)
                        continue;
                    Scene::set_transparency(s, 0.4f);
                    s->scale[8] = 0.2f;
                    s->pos[2] = k * s->pos[2];
                }
            }
        }
    }
    // FindNamedObject's "gejzir1", "gejzir2", ... count the geysers: nothing kept
    if (const int lava = Scene::next_sub_object(terrain_model.get(), mem_cstr(m, 0x6b1398, 8), 0); lava != -1)
        Scene::force_off(Handle{terrain_model.get(), lava}, 8);
    assets_.texture_folder = "textures\\colony\\";
    assets_.vector_folder = "vector\\colony\\";
    Scene::force_on(terrain_, 0x2000);
    multiply_scale(terrain_, 4.0f, 4.0f, 4.0f);
    Scene::set_rotation(terrain_, 0, kHalfPi, 0);
    Scene::force_on(terrain_, 0x80);
    Scene::set_position(terrain_, surf.get<float>(0x84), 0, 0);
    // the sun's and its aura's sprites (g_Colony_SunSprite 0x802a70, g_Colony_SunAuraSprite
    // 0x802aa8: one point each, sun.bmp and sunaura.bmp); Colony_UpdateLighting places
    // them (not ported), so they are not drawn yet
    sun_sprite_ = scene_.create_empty(world_frame_.get());
    m.at<uint32_t>(0x802a70) = 0x824b68;
    I(0x802a70 + 0x10) = 1;
    B(0x802a70 + 0xc) = 0;
    m.at<uint32_t>(0x802a70 + 4) = scene_.texture_id(assets_.load_texture(mem_cstr(m, 0x6b13e0, 16)));
    m.at<uint32_t>(0x802aa8) = 0x802a20;
    I(0x802aa8 + 0x10) = 1;
    B(0x802aa8 + 0xc) = 0;
    m.at<uint32_t>(0x802aa8 + 4) = scene_.texture_id(assets_.load_texture(mem_cstr(m, 0x6b13e8, 16)));
    // the terrain's extent from its vertices (StartObjectIteration with 0x400 on the
    // terrain): its scale is set so it reaches g_ColonyTerrain_MaxX (4096)
    Scene::force_on(terrain_, 0x400);
    {
        const auto verts = scene_.gather_vertices();
        Scene::force_off(terrain_, 0x400);
        float lo = 0, hi = 0;
        for (const auto& v : verts) {
            if (v.y < lo)
                lo = v.y;
            if (hi < v.y)
                hi = v.y;
        }
        F(0x779748) = hi; // g_ColonyTerrain_MeshMaxX (the minimum is never read)
    }
    F(0x77f540) = 4096.0f;  // g_ColonyTerrain_MaxX
    F(0x77f53c) = 4096.0f;  // MaxY
    F(0x776a50) = -4096.0f; // MinX
    F(0x777024) = -4096.0f; // MinY
    // (the asserts that the planet is 8192 across)
    F(0x6aea8c) = F(0x77f540) - F(0x776a50); // g_PlanetWidth
    F(0x6aea90) = F(0x77f53c) - F(0x777024); // g_PlanetHeight
    {
        const float s = F(0x77f540) / F(0x779748);
        multiply_scale(terrain_, s, s, s);
    }
    Scene::set_rotation(terrain_, 0, kHalfPi, 0);
    // PrepareTerrainObject: the terrain's vertex pass for the shadow map (no shadow
    // map here)
    colony_grid_from_surface(game_, map, 0x77f5b0); // ProcessPlanetEnvironmentData(..., g_Colony_OccupancyGrid, 0, cur)
    // the buildings (g_pPlanetObjectDataArray: an object a slot, the empty ones none)
    const int used = I(0x99e2d0 + static_cast<uint32_t>(cur) * 4); // g_Planet_BuildingSlotsUsed
    I(0x8249f0) = used;                                             // g_Colony_NumUnits
    buildings_.assign(static_cast<std::size_t>(std::max(used, 0)), Handle{});
    object_root_ = scene_.create_scaled(object_frame_, world_frame_.get(), 1.0f);
    Scene::force_on(object_root_, 0x10000);
    auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
    for (int slot = 1; slot <= used; slot++) {
        if (static_cast<std::size_t>(slot) >= list.size())
            break;
        BuildingRecord& rec = list[static_cast<std::size_t>(slot)];
        if (!rec.type())
            continue;
        const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(rec.type()) * 0x6c; // g_BuildingModel_File
        const std::shared_ptr<Model> model = unit_model(mem_cstr(m, bm, 0x50));
        Handle obj = scene_.create_unit(model, object_frame_.get(), (m.at<float>(bm + 0x50) / 1024.0f) / 1000.0f);
        buildings_[static_cast<std::size_t>(slot - 1)] = obj;
        Scene::force_off(obj, 0x10000);
        Scene::force_on(obj, 0x2000);
        Scene::force_on(obj, 0x10000000);
        Scene::force_on(obj, 0x80);
        if (B(0x7f8aa9) && B(0x6ea190))
            Scene::force_on(obj, 0x400000);
        for (Model* lod = model.get(); lod; lod = Scene::next_level(lod)) {
            for (int i = Scene::next_sub_object(lod, "_A_", 0); i != -1; i = Scene::next_sub_object(lod, "_A_", i + 1)) {
                Scene::set_transparency(Handle{lod, i}, 0.6f);
                Scene::force_on(Handle{lod, i}, 8);
            }
            for (int i = Scene::next_sub_object(lod, "_B_", 0); i != -1; i = Scene::next_sub_object(lod, "_B_", i + 1)) {
                Scene::set_texture(Handle{lod, i}, bg_texture);
                Scene::force_on(Handle{lod, i}, 0xc000);
            }
            for (int i = Scene::next_sub_object(lod, "_C_", 0); i != -1; i = Scene::next_sub_object(lod, "_C_", i + 1)) {
                Scene::set_texture(Handle{lod, i}, bg_texture);
                Scene::force_on(Handle{lod, i}, 0xc000);
                Scene::set_transparency(Handle{lod, i}, 0.6f);
                Scene::force_on(Handle{lod, i}, 8);
            }
            for (int i = Scene::next_sub_object(lod, "+r", 0); i != -1; i = Scene::next_sub_object(lod, "+r", i + 1)) {
                if (!B(0x7f8aa9) || !B(0x6ea190))
                    Scene::force_off(Handle{lod, i}, 0x800000);
                else
                    Scene::force_on(Handle{lod, i}, 0x800000);
                if (B(0x7f8aa9) && B(0x6ea190))
                    Scene::force_off(Handle{lod, i}, 0x400000);
            }
        }
        Scene::set_position(obj, 0, 0, 0);
        Scene::set_rotation(obj, 0, kHalfPi, 0);
        Scene::force_on(obj, 0x400);
        if (rec.type() == 10) {
            Scene::force_on(obj, 0x100);
            Scene::force_off(obj, 1);
            Scene::force_on(obj, 0x200);
        }
        const auto verts = scene_.gather_vertices();
        Scene::force_off(obj, 0x400);
        const int cells_x = m.at<int32_t>(bm + 0x58), cells_y = m.at<int32_t>(bm + 0x5c);
        const float odd_x = std::fmod(static_cast<double>(static_cast<float>(cells_x)), 2.0) != 0.0 ? 1.0f : 0.0f;
        const float odd_y = std::fmod(static_cast<double>(static_cast<float>(cells_y)), 2.0) != 0.0 ? 1.0f : 0.0f;
        const float W = F(0x6aea8c), H = F(0x6aea90);
        const float px = -(((((odd_x * 0.5f + rec.get<float>(0xc)) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
        const float py = ((((odd_y * -0.5f + rec.get<float>(0x10)) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f;
        const float h = terrain_height_under(verts, px, py, cur - 1);
        mark_occupancy(ftol(rec.get<float>(0xc)), ftol(rec.get<float>(0x10)), cells_x, cells_y, true);
        rec.set<float>(0x14, h); // the building's height, kept in its record
        Scene::set_position(obj, h - 1.0f, px, py);
        // ColonyView_InitBuildingEffects, ColonyView_CreateStatusMarkers and
        // ColonyView_AddPowerPlantParticles: not ported (none draws rand())
    }
    // SetObjectProperties (the sun's sprites): not ported
    F(0x802a84) = 100.0f; // g_Sun_Scale
    F(0x802abc) = 100.0f; // g_SunAura_Scale
    weather_init_snow();
    // the rain's drops (g_Weather_RainDropsY 0x8030d4, 0x18 bytes each) and the second,
    // never drawn, rain's (0x77977c)
    for (const auto& [base, count_at] : {std::pair<uint32_t, uint32_t>{0x8030d4, 0x6ad130}, {0x77977c, 0x8304a0}}) {
        for (int i = 0; i < I(count_at); i++) {
            const uint32_t p = base + static_cast<uint32_t>(i) * 0x18;
            const float W = F(0x6aea8c), H = F(0x6aea90);
            const auto roll = [&](float span) {
                const int mod = ftol(span);
                return mod < 1 ? 0 : game_.crt.rand() % mod;
            };
            F(p - 4) = static_cast<float>(static_cast<int>(static_cast<float>(-roll(W / 10.0f))));
            F(p) = static_cast<float>(static_cast<int>(static_cast<float>(roll(W / 5.0f)))) - W / 10.0f;
            F(p + 4) = static_cast<float>(static_cast<int>(static_cast<float>(roll(H / 5.0f)))) - H / 10.0f;
            F(p + 8) = 51.0f;
            F(p + 0xc) = 17.0f;
            F(p + 0x10) = 0.0f;
        }
    }
    // Colony_BuildRoads: not ported
    B(0x8304e8) = 0; // g_Colony_RoadsDirty
    B(0x8304e0) = 1; // g_Colony3D_Built_NeverRead
    Handle battle_draw = scene_.create_empty(world_frame_.get()); // g_Colony_BattleDrawObject
    battle_draw->callback = [this] { draw_battle_and_flare(); };
    effect_root_ = scene_.create_scaled(effect_frame_, world_frame_.get(), 1.0f);
    Scene::force_on(effect_root_, 0x10000);
    Handle hud = scene_.create_empty(world_frame_.get()); // g_Colony_HudObject
    hud->callback = [this] { draw_hud(); };
    Handle icons = scene_.create_empty(world_frame_.get()); // UI_AddStatusIconsObject
    icons->callback = [this] { top_bar_.draw_status_icons(); };
    Handle layer1 = scene_.create_empty(world_frame_.get()); // UI_AddLayer1Object
    layer1->callback = [this] { prims_.draw_layer(1); };
    Handle info = scene_.create_empty(panel_frame_.get()); // g_Colony_InfoPanelObject
    info->callback = [this] { draw_info_panel(); };
    Handle placement_info = scene_.create_empty(overlay_frame_.get()); // g_Colony_PlacementInfoObject
    placement_info->callback = [this] { draw_placement_info(); };
    Handle layer2 = scene_.create_empty(overlay_frame_.get()); // UI_AddLayer2Object
    layer2->callback = [this] { prims_.draw_layer(2); };
    Handle build_list = scene_.create_empty(overlay_frame_.get()); // g_Colony_BuildListObject
    build_list->callback = [this] { draw_build_list(); };
    preview_root_ = scene_.create_scaled(preview_frame_, overlay_frame_.get(), 1.0f);
    Scene::force_on(preview_root_, 0x10000);
    scene_.add_light(preview_root_, 0, 0x4b4b4b, nullptr);
    Handle texts = scene_.create_empty(overlay_frame_.get()); // UI_AttachStatusTextOverlay
    texts->callback = [this] { top_bar_.draw_status_texts(); };
    Handle layer3 = scene_.create_empty(overlay_frame_.get()); // UI_AddLayer3Object
    layer3->callback = [this] { prims_.draw_layer(3); };
    // ColonyEffects_Load (the units' models only; neither draws rand()), then
    // UpdateGroundWarObjects for each unit of the planet
    load_war_models();
    group_objects_.clear();
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i))
            update_ground_war_objects(*g);
    game_.ground_war_objects = [this](GroundUnit& u) { update_ground_war_objects(u); };
    // the damaged units' smoke: the particles of the battle's +0x1bc effect list
    game_.ground_war_smoke = [this](const GroundSmoke& e) { add_smoke(e); };
    // BuildMulDiv255Table; the jammer's random bytes (never read), 0x10000 rand()
    for (uint32_t i = 0; i < 0x10000; i++)
        B(0x750804 + i) = static_cast<uint8_t>(game_.crt.rand());
    // (the never read colour grids' transposition)
    if (const int viz = Scene::next_sub_object(terrain_model.get(), "VIZ", 0); viz != -1) {
        for (int k = 0; k < 2; k++) { // both "VIZ" searches find the same part
            Handle h{terrain_model.get(), viz};
            Scene::force_on(h, 0xc008);
            Scene::force_off(h, 0x2000);
            Scene::set_transparency(h, 0.63f);
        }
    }
    B(0x830429) = 1; // g_UIRefreshActive
    B(0x8304cd) = 1; // g_Colony_SceneNotYetDrawn
    B(0x8304cc) = 0; // g_Colony_ShadowMapValid
    built_ = true;
}

void Colony::enter()
{
    // ColonyUI_EnterScreen (0x4561d0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    I(0x824fc8) = 0;      // g_Colony_TypeModelObject
    F(0x6aeae8) = -1.0f;  // g_ColonyCam_LastPivotX
    F(0x6aeaec) = -1.0f;  // g_ColonyCam_LastPivotY
    I(0x830514) = 0;      // g_Game_CurrentTickCount
    I(0x824be0) = -1;     // g_Colony_MouseObject
    I(0x830510) = 0;      // g_ColonyUI_BuildPressTime
    B(0x83044c) = 0;      // g_GrWar_BannerShown
    // the effect objects and the planet's cloud and flare lists are freed (none here)
    I(0x76a468) = 0;      // g_Colony_PreviewModel
    B(0x8304e9) = 0;      // g_Colony_PlanetPreviewLoaded
    B(0x81f6d9) = B(0x6eff10); // g_Speech_SoundEnabled = g_SoundEnabled
    B(0x8304e8) = 1;      // g_Colony_RoadsDirty
    // UIImage_Unload: image 1 is the surface's picture (+99 of its record)
    const int cur = I(0x982960);
    {
        const int map = B(0x96f543 + static_cast<uint32_t>(cur) * 0x188);
        const auto& surf = game_.colony_surfaces.at(static_cast<std::size_t>(map)).raw;
        const std::string name = reinterpret_cast<const char*>(surf.data() + 99);
        std::memcpy(&B(0x6ca320), name.c_str(), name.size() + 1); // g_UIImage1_FileName
        assets_.unload_ui_image(1);
    }
    // g_PlanetData_pRelatedObject's list is freed (the port keeps none)
    I(0x830448) = 0;      // g_ColonyCam_Preset
    I(0x830438) = 0;      // g_ColonyCam_ArrowKeys
    m.at<uint16_t>(0x83043c) = 0; // g_ColonyCam_ZoomKeys
    B(0x830444) = 0;
    B(0x8249f8) = 0;      // g_Colony_MouseCellInvalid
    B(0x809acc) = 0;      // g_Colony_DemolishConfirmOpen
    B(0x77f5ad) = 0;      // g_Colony_RepairConfirmOpen
    tutorial_signal_event(game_, 7);
    B(0x830429) = 0;      // g_UIRefreshActive
    if (!B(0xbca324) && !B(0xbc806c)) { // g_TutorialRec_Recording, g_TutorialEventActive
        // the cursor is drawn 2 % towards the centre when it is on the screen's edge
        int x = I(0x6e175c), y = I(0x6e1760);
        if (x < 1 || x > 0x27b) {
            x = ftol((x - 320) * 0.98 + 320.0);
            I(0x6e175c) = x;
            I(0xa03b7c) = x;
        }
        if (y < 1 || y > 0x1d9) {
            y = ftol((y - 240) * 0.98 + 240.0);
            I(0x6e1760) = y;
            I(0xa03b78) = y;
        }
        // UpdateMousePosition(x, y, 1) moves the system cursor: not in a window
    }
    I(0x830458) = 0;          // g_LineQueue_Count
    B(0x9903b4) = 1;          // g_Game_InitializationComplete
    I(0x99c694) = 0x6a2d70;   // g_CurrentScreen_SpriteTable = g_ColonyUI_SpriteTable
    I(0x96df68) = 0x20;
    I(0x992ccc) = 0;          // g_SelectedUnit_Index
    const int sw = I(0x830794), sh = I(0x830790);
    I(0x993a2c) = (sw * 0x27f - 0x27f) / 0x27f; // g_Viewport_Right
    I(0x993a30) = 0;          // g_Viewport_Left
    I(0x993a60) = 0;          // g_Viewport_Top
    I(0x99c57c) = -1;
    B(0x750800) = 0;          // g_Colony_Placing
    B(0x7f8ab0) = 0;          // g_ColonyUI_BuildListOpen
    B(0x824a58) = 0;          // g_ColonyUI_TaxListOpen
    I(0x993a5c) = (sh * 0x1df - 0x1df) / 0x1df; // g_Viewport_Bottom
    B(0x779758) = 0;          // g_ColonyUI_AutoBuildListOpen
    I(0x993f2c) = I(0x993a2c) + 1; // g_Viewport_Width
    I(0x993f10) = I(0x993a5c) + 1; // g_Viewport_Height
    B(0x824fc0) = 0;          // g_ColonyUI_PriorityListOpen
    // PlayWavFile: the building, mortar and thunder sounds (no sound yet)
    init_scene();
    B(0x6aea88) = 1;          // g_ColonyCam_DragArmed
    I(0x7f8aac) = -1;         // g_Colony_TypeModelShownType
    B(0x77f5ac) = 0;          // g_Colony_ReusePreviewModel
    B(0x808ef2) = 0;          // g_ColonyUI_InfoPanelOpen
    I(0x830420) = 0;          // g_Colony_ObjectsSelected
    // the surface's ambient sound (no sound yet; the rand() calls stay)
    const int surface = B(0x96f542 + static_cast<uint32_t>(cur) * 0x188);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec;
    if (surface == 3 || surface == 6)
        game_.crt.rand(); // Desert_windatmos1 + (rand() % 2)
    if (I(0x789224 + pd) == 2 && B(0x8249ec))
        game_.crt.rand(); // Rain1 + rand() % 3
    if (surface == 2 || surface == 9 || surface == 8 || surface == 1 || surface == 5)
        game_.crt.rand(); // Rock_windatmos1 + rand() % 3
    if (surface == 4)
        game_.crt.rand(); // Volcanic_atmos1 + rand() % 2
    // surface 7: Icy_atmos_1
    prims_.set_reset(0x776a58); // UIPanelSet_Reset(g_ColonyUI_Panels)
    B(0x777028) = 0;          // g_Colony_DragSelecting
    B(0x81f6b0) = 0;
    I(0x83041c) = 0;          // g_UI_RefreshTimer
    I(0x809ac0) = 0;          // g_Colony_SelectionKind
    // the camera as the planet's colony view left it
    F(0x96e324) = F(0x788b00 + pd); // g_ColonyCam_CenterY
    F(0x98fd4c) = F(0x788afc + pd); // g_ColonyCam_CenterX
    F(0x96df70) = F(0x788b04 + pd); // g_ColonyCam_Zoom
    F(0x982d24) = F(0x788b08 + pd); // g_ColonyCam_Pitch
    F(0x9961ec) = F(0x788b0c + pd); // g_ColonyCam_Yaw
    if (std::fabs(static_cast<double>(F(0x98fd4c))) > 5000.0)
        F(0x98fd4c) = 0;
    if (std::fabs(static_cast<double>(F(0x96e324))) > 5000.0)
        F(0x96e324) = 0;
    if (B(0x788ad8 + pd)) { // g_PlanetData_GlideOnEnter: glide to the next building
        const int used = I(0x99e2d0 + static_cast<uint32_t>(cur) * 4);
        const auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
        const auto type_at = [&](int i) {
            return static_cast<std::size_t>(i) < list.size() ? list[static_cast<std::size_t>(i)].type() : 0;
        };
        int& sel = I(0x992ccc);
        sel++;
        if (used < sel)
            sel = 1;
        bool found = false;
        for (; sel <= used; sel++)
            if (type_at(sel)) {
                found = true;
                break;
            }
        if (!found) {
            sel = 1;
            for (; sel <= used; sel++)
                if (type_at(sel)) {
                    found = true;
                    break;
                }
            if (!found)
                sel = 0;
        }
        if (sel != 0) {
            B(0x830428) = 1;        // g_ColonyCam_Gliding
            F(0x7fa9f8) = 10.0f;    // g_ColonyCam_GlideFramesLeft
            const BuildingRecord& rec = list[static_cast<std::size_t>(sel)];
            const float W = F(0x6aea8c), H = F(0x6aea90);
            F(0x779744) = -((((rec.get<float>(0xc) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
            F(0x77973c) = -((((rec.get<float>(0x10) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f);
            if (B(0x96f540 + static_cast<uint32_t>(cur) * 0x188) != static_cast<uint8_t>(I(0x6d2c68)))
                sel = 0;
            B(0x788ad8 + pd) = 0;
        }
    }
    // ColonyUI_LoadStandModels: not ported (it draws no rand())
    sync_multiplayer_state(game_, 0x26, I(0x6d2c68), {CommandArg(cur)});
    I(0x81f298) = 0; // g_Colony_ShadowMapDirty
    if (B(0x99c68e))
        game_.not_ported("colony screen: the demo mode's model (DemoMode_ShowModel)");
    init_game_variables(game_);
    B(0x9903b4) = 0; // g_Game_InitializationComplete
}

void Colony::leave()
{
    // CleanupPlanet (0x456ae0): g_CurrentPlanetID is g_SelectedPlanetID meanwhile (the
    // planet the screen was built for) and comes back at the end, so a view switch to
    // another colony (Page Up / Down) keeps its planet
    Memory& m = game_.mem;
    const int old_planet = m.at<int32_t>(0x982960);
    m.at<int32_t>(0x982960) = m.at<int32_t>(0x808ed8);
    m.at<int32_t>(0x830450) = 0; // g_GrWar_BannerTimer
    m.at<uint8_t>(0x830429) = 0; // g_UIRefreshActive
    const int view = m.at<int32_t>(0x99c008);
    if (built_ && (view == 10 || view == 1 || view == 0xd)) {
        // the screen drawn once more (g_UI_TransitionActive) and kept as the next
        // screen's background (UI_CaptureScreenToImage(2))
        m.at<uint8_t>(0x99c580) = 1;
        draw();
        assets_.capture_screen_to_image(2);
        m.at<uint8_t>(0x99c580) = 0;
    }
    // the construction blocks, the effect, smoke and effect object lists, the
    // clouds and flares: the screen's, gone with the scene
    {
        // g_ColonyViewData's lists (the front end keeps the landing zone's in
        // landing_zone_; +0xa8 cleared makes them rebuilt): cleared
        const uint32_t pv = static_cast<uint32_t>(m.at<int32_t>(0x982960)) * 0xc0;
        if (m.at<uint8_t>(0x76cb68 + pv)) {
            m.at<uint32_t>(0x76cb70 + pv) = 0; // g_pColonyViewObjectList
            m.at<int32_t>(0x76cb6c + pv) = 0;  // g_ColonyView_ActiveObjectCount_Base
            for (uint32_t k = 0; k < 0xe; k++) {
                m.at<uint32_t>(0x76caf8 + pv + k * 4) = 0;
                m.at<uint32_t>(0x76caf8 + pv + (k + 0xe) * 4) = 0;
            }
            m.at<uint8_t>(0x76cb68 + pv) = 0;
        }
    }
    m.at<uint32_t>(0x76a468) = 0; // g_Colony_PreviewModel
    if (m.at<uint8_t>(0x99c68e))   // g_DemoMode
        game_.not_ported("CleanupPlanet: the demo mode's model (DemoMode_ShowModel)");
    unregister_planet_objects(); // UnregisterPlanetObjects (the selected planet's)
    game_.ground_war_objects = nullptr;
    game_.ground_war_smoke = nullptr;
    smoke_.clear(); // CleanupPlanet frees the battles' effect lists
    // the roads, ClearColonyObjectList, ClearGroundWarObjectList: the screen's; the
    // sounds registered again: not ported
    m.at<int32_t>(0x76a46c) = 0; // g_PreviousViewMode
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    m.at<uint8_t>(0x96e464) = grwar_get_winner(game_, m.at<int32_t>(0x982960)) == -1; // g_Planet_IsUnderInvasion
    sync_multiplayer_state(game_, 0x26, m.at<int32_t>(0x6d2c68), {CommandArg(-1)});
    // the camera kept in the planet's record for the next visit
    m.at<uint8_t>(0x8304e8) = 0; // g_Colony_RoadsDirty
    const uint32_t pd = static_cast<uint32_t>(m.at<int32_t>(0x808ed8)) * 0x8ec;
    m.at<float>(0x788b00 + pd) = m.at<float>(0x96e324); // g_ColonyCam_CenterY
    m.at<float>(0x788afc + pd) = m.at<float>(0x98fd4c); // g_ColonyCam_CenterX
    m.at<float>(0x788b04 + pd) = m.at<float>(0x96df70); // g_ColonyCam_Zoom
    m.at<float>(0x788b08 + pd) = m.at<float>(0x982d24); // g_ColonyCam_Pitch
    m.at<float>(0x788b0c + pd) = m.at<float>(0x9961ec); // g_ColonyCam_Yaw
    m.at<int32_t>(0x982960) = old_planet;
    // UI_CleanupGlobalObjects1 and 2: the screen's objects
    buildings_.clear();
    built_ = false;
}

void Colony::tick()
{
    // Colony_UpdateSelectionKind (0x45ed00's neighbour, 0x4645a0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cur = I(0x982960);
    const uint32_t battle = static_cast<uint32_t>(cur) * 0x8ec;
    const auto groups_count = [&] { return I(0x788ad4 + battle); };
    const auto& units = game_.ground_units.at(static_cast<std::size_t>(cur > 0 ? cur - 1 : 0));
    const auto group_flags = [&](int i) -> uint32_t {
        if (cur <= 0 || static_cast<std::size_t>(i) >= units.units.size() || !units.units[static_cast<std::size_t>(i)])
            return 0;
        return units.units[static_cast<std::size_t>(i)]->get<uint32_t>(0x188);
    };
    const auto group_used = [&](int i) {
        return cur > 0 && static_cast<std::size_t>(i) < units.used.size() && units.used[static_cast<std::size_t>(i)];
    };
    int kind = 0;
    if (I(0x99c008) == 3) {
        prims_.set_update(0x776a58); // UIPanelSet_Update(g_ColonyUI_Panels)
        if (I(0x99c008) == 3) {
            int n = 0;
            for (int i = 0; i < groups_count(); i++)
                if (group_used(i) && !(group_flags(i) & 2) && (group_flags(i) & 8))
                    n++;
            if (n != 0)
                kind = 1;
            else if (I(0x992ccc) != 0)
                kind = 2;
        }
    }
    I(0x809ac0) = kind;

    // ColonyView_Tick (0x45f2a0)
    const int frames0 = ftol(F(0x830440));
    if (I(0x99c008) == 3) {
        const bool fighting = grwar_get_winner(game_, cur) == -1;
        // the music (ground war or the game's tracks): no sound yet
        B(0x83044c) = I(0x830450) != 0; // g_GrWar_BannerShown
        if (B(0x83044c))
            I(0x830450)--;
        B(0x830538) = fighting; // g_ColonyView_PrevNoSelection
        if (frames0 % 3 == 0 && F(0x6aeab0) != -1.0f) {
            F(0x6aeab0) = F(0x6aeab4) * 40.0f + F(0x6aeab0); // g_Colony_LensFlareSize
            if (F(0x6aeab0) <= 1.0f)
                F(0x6aeab0) = 1.0f;
        }
    }
    F(0x830440) = static_cast<float>(F(0x830440) + 1.0); // g_GameTime_Frames
    const int frames = ftol(F(0x830440));
    // the colony speech queue's delays (every 10th) and ConstructionBlocks_Tick (every
    // 5th): none here
    int32_t& ping = I(0x6aeaf0);
    int32_t& counter = I(0x830508);
    int32_t& dir = I(0x6aec94);
    if (!B(0x750800)) {
        if (frames % 2 == 0) {
            if (ping < 0) {
                ping = -1;
                counter--;
                dir = 1;
                if (counter < 0)
                    counter = 0;
            } else if (frames % 5 == 0) {
                ping--;
            }
        }
    } else if (frames % 2 == 0 && ++counter > 0x27) {
        counter = 0x27;
        if (frames % 6 == 0)
            ping += dir;
        if (ping < 10) {
            if (ping < 0) {
                ping = 0;
                dir = 1;
            }
        } else {
            ping = 9;
            dir = -1;
        }
    }
    // the camera's keys: velocities, damped
    const uint32_t arrows = m.at<uint32_t>(0x830438);
    const uint32_t zooms = m.at<uint32_t>(0x83043c);
    float& yv = F(0x83052c);
    float& zv = F(0x830528);
    float& pv = F(0x830530);
    yv = static_cast<float>(static_cast<double>((arrows >> 8) & 0xff) * 0.0035 + (yv - static_cast<double>(arrows & 0xff) * 0.0035));
    zv = static_cast<float>((static_cast<double>(zooms & 0xff) * 1.7 + zv) - static_cast<double>((zooms >> 8) & 0xff) * 1.7);
    pv = static_cast<float>(static_cast<double>(arrows >> 24) * 0.0025 + (pv - static_cast<double>((arrows >> 16) & 0xff) * 0.0025));
    if (std::fabs(static_cast<double>(yv)) > 0.02)
        yv = static_cast<float>(yv / std::fabs(static_cast<double>(yv)) * 0.02);
    if (std::fabs(static_cast<double>(pv)) > 0.02)
        pv = static_cast<float>(pv / std::fabs(static_cast<double>(pv)) * 0.02);
    if (std::fabs(static_cast<double>(zv)) > 17.0)
        zv = static_cast<float>(zv / std::fabs(static_cast<double>(zv)) * 17.0);
    F(0x9961ec) += yv;
    F(0x982d24) += pv;
    F(0x96df70) += zv;
    yv = static_cast<float>(yv * 0.9);
    zv = static_cast<float>(zv * 0.85);
    pv = static_cast<float>(pv * 0.79);
    if (F(0x982d24) < -1.4922125f)
        F(0x982d24) = -1.4922125f;
    if (-0.05f < F(0x982d24))
        F(0x982d24) = -0.05f;
    if (F(0x96df70) <= 240.0f) {
        if (F(0x96df70) < -1100.0f)
            F(0x96df70) = -1100.0f;
    } else {
        F(0x96df70) = 240.0f;
    }
    // GrWar_UpdateEffects for every planet: the landing pods (the simulation's part,
    // in the core, drawing live)
    pod_draws_.live = true;
    grwar_update_effects(game_, pod_draws_);
    update_smoke(); // (its effect lists' part, in the front end)
    if (I(0x99c008) == 3 && !B(0x96e40c) && !B(0x990a61)) {
        // the smoke emitters and effects (every 5th): none here
        if (frames % 5 == 0) {
            // the surface's ambient sounds (no sound yet; the rand() calls stay)
            auto& crt = game_.crt;
            const int surface = B(0x96f542 + static_cast<uint32_t>(cur) * 0x188);
            if ((surface == 1 || surface == 5) && crt.rand() % 1000 < 4) {
                if ((crt.rand() & 0x80000001) == 0)
                    crt.rand(); // Forestbird + rand() % 10
                else
                    crt.rand(); // Crickets + rand() % 3
            }
            if ((surface == 2 || surface == 9 || surface == 8) && crt.rand() % 1000 < 4)
                crt.rand(); // Rockbird + rand() % 4
            if ((surface == 3 || surface == 6) && crt.rand() % 1000 < 4) {
                if ((crt.rand() & 0x80000001) == 0)
                    crt.rand(); // Desertbird + rand() % 3
            }
            if (surface == 7 && crt.rand() % 1000 < 4) {
                crt.rand(); // which: IcyBird or Cracking
                crt.rand();
            }
        }
        if (I(0x99c008) == 3) {
            // the type model's and the preview's turn (RotateObjectLocal: no such
            // objects yet), ColonyView_SpawnBuildingEffects (not ported, no rand()),
            // the selection's glow (g_GlobalRender_Intensity: not drawn yet)
        }
    }
}

void Colony::update_scene()
{
    // Colony_UpdateScene (0x44f9e0), so far: the visibility, the drag, the glide and
    // ease, the camera (two rand() a frame for the earthquake's shake), and the draw
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188, pd = static_cast<uint32_t>(cur) * 0x8ec;
    scene_.lod_threshold = 5625.0f; // g_Render_LodThreshold = 0x15f9
    const bool visible = (player == 7 && !B(0x96f5eb + p188)) || B(0x96f5e4 + static_cast<uint32_t>(player) + p188) ||
                         B(0x96f540 + p188) == static_cast<uint8_t>(player) || B(0x789205 + static_cast<uint32_t>(player) + pd);
    B(0x78923f + pd) = visible; // g_PlanetData_IsVisibleOrSyncNeeded
    if (I(0x99ec70) != 0 && cur == I(0x99ec74))
        B(0x78923f + pd) = 1;
    // Colony_UpdatePreviewObject: not ported. The group under the mouse
    // (GrWar_CheckCoordinateCollision on the units' objects, not ported): none
    I(0x824be0) = -1; // g_Colony_MouseObject
    {
        // g_Colony_OwnObjectSelected: the first selected group is the player's
        B(0x8249e0) = 0;
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && (g->get<uint32_t>(0x188) & 8)) {
                if (i != 10000) {
                    B(0x8249e0) = 1;
                    if (g->get<int32_t>(0x194) != player)
                        B(0x8249e0) = 0;
                }
                break;
            }
    }
    // GrWar_UpdateSelectionVisuals for each unit (the objects of units the core has
    // removed dropped first, as GrWar_RemoveOneTank does)
    drop_removed_group_objects();
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i))
            update_selection_visuals(*g);
    // UpdateColonyVisuals, the roads, the buildings' construction and markers, the
    // groups' selection marks and GrWar_RenderHUD: not ported
    update_placement();
    if (!B(0x7f8ab0)) { // g_ColonyUI_BuildListOpen
        if ((B(0x77f5ae) || B(0x777029)) && B(0x6aea88)) {
            F(0x76080c) = F(0x9961ec); // g_ColonyCam_DragStartYaw
            I(0x824be8) = I(0xa03b7c); // DragStartMouseX
            I(0x824be4) = I(0xa03b78); // DragStartMouseY
            B(0x6aea88) = 0;
            F(0x821e0c) = F(0x982d24); // DragStartPitch
        }
        if (B(0x824bdc) && B(0x808ef1)) { // both buttons down: turn
            F(0x9961ec) = static_cast<float>(F(0x76080c) - static_cast<float>(I(0x824be8) - I(0xa03b7c)) / 200.0);
            F(0x982d24) = static_cast<float>(static_cast<float>(I(0x824be4) - I(0xa03b78)) / 200.0 + F(0x821e0c));
            if (F(0x982d24) < -1.4922125f)
                F(0x982d24) = -1.4922125f;
            if (-0.05f < F(0x982d24))
                F(0x982d24) = -0.05f;
        }
        if (B(0x808ef0) || B(0x7f8aa8))
            B(0x6aea88) = 1;
    }
    float& cx = F(0x98fd4c);
    float& cy = F(0x96e324);
    if (B(0x830428)) {
        cx = static_cast<float>((F(0x779744) - cx) / 2.0 + cx);
        cy = static_cast<float>((F(0x77973c) - cy) / 2.0 + cy);
        F(0x7fa9f8) = static_cast<float>(F(0x7fa9f8) - 1.0);
        if (F(0x7fa9f8) == 0.0f)
            B(0x830428) = 0;
    }
    if (B(0x808f68)) { // g_ColonyCam_Easing
        F(0x96df70) = static_cast<float>((F(0x824a64) - F(0x96df70)) / 4.0 + F(0x96df70));
        F(0x982d24) = static_cast<float>((F(0x824c00) - F(0x982d24)) / 4.0 + F(0x982d24));
        F(0x8249f4) = static_cast<float>(F(0x8249f4) + 1.0);
        if (15.0f <= F(0x8249f4))
            B(0x808f68) = 0;
    }
    if (cx < -3800.0f)
        cx = -3800.0f;
    if (cy < -3800.0f)
        cy = -3800.0f;
    if (3800.0f < cx)
        cx = 3800.0f;
    if (3800.0f < cy)
        cy = 3800.0f;
    const bool quake = I(0x7f9a54) == cur; // g_Earthquake_PlanetID
    float* pivot = scene_.pivot;
    float* offset = scene_.offset;
    pivot[0] = 0;
    pivot[1] = static_cast<float>((game_.crt.rand() % 0x1f - 0xf) * static_cast<int>(quake)) + cx;
    const int shake = game_.crt.rand();
    offset[0] = 0;
    offset[1] = 0;
    scene_.angles[2] = kHalfPi;
    scene_.angles[0] = F(0x9961ec);
    pivot[2] = static_cast<float>((shake % 0x1f - 0xf) * static_cast<int>(quake)) - cy;
    scene_.angles[1] = F(0x982d24);
    offset[2] = 600.0f - F(0x96df70);
    Device& dev = scene_.dev();
    scene_.half_w = (static_cast<float>(dev.width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(dev.height() - 1) * 240.0f) / 479.0f;
    const float W = F(0x6aea8c), H = F(0x6aea90);
    const auto cell = [&](float y, float z, float& gx, float& gy) {
        gx = 49.0f - (((W / 2.0f + y) / W) * 50.0f * 49.0f) / 50.0f;
        gy = (((H / 2.0f + z) / H) * 50.0f * 49.0f) / 50.0f;
        if (gx < 0.6f)
            gx = 0.6f;
        if (gy < 0.6f)
            gy = 0.6f;
    };
    {
        float gx, gy;
        cell(pivot[1], pivot[2], gx, gy);
        pivot[0] = colony_get_terrain_height(game_, gx, gy, cur - 1);
    }
    // g_ColonyCam_Follow: behind the first selected unit, turning toward its heading by
    // at most 0.025 a frame (g_ColonyCam_FollowAngle 0x6aeae4); with none selected it
    // stops. The original counts the selected units again after the weather (the same
    // count: nothing between changes them) to skip the free camera below.
    bool following = false;
    if (B(0x8304e2)) {
        int n = 0;
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && !(g->get<uint32_t>(0x188) & 2) && (g->get<uint32_t>(0x188) & 8))
                n++;
        if (n == 0) {
            B(0x8304e2) = 0;
        } else {
            following = true;
            // the first selected unit that is live, placed and not in a pod; the original
            // reads past the list when there is none (the port leaves the camera)
            GroundUnit* u = nullptr;
            for (int i = 0; i < group_count() && !u; i++)
                if (GroundUnit* g = group(i)) {
                    const uint32_t f = g->get<uint32_t>(0x188);
                    if (!(f & 2) && !(f & 0x40000000) && !(g->raw[0x18c] & 4) && (f & 8))
                        u = g;
                }
            if (u) {
                const float ground = u->get<float>(0x1dc);
                pivot[1] = u->get<float>(0x1d4);
                pivot[2] = u->get<float>(0x1d8);
                pivot[0] = ground - 30.0f;
                const float heading = -u->get<float>(0x1c0) - 1.57075f;
                float& angle = F(0x6aeae4);
                if (angle != -1000.0f) {
                    if (0.025 <= std::fabs(static_cast<double>(heading - angle))) {
                        const float d = heading - angle;
                        angle = static_cast<float>((static_cast<double>(d) / std::fabs(static_cast<double>(d))) * 0.025 + angle);
                    } else {
                        angle = heading;
                    }
                } else {
                    angle = heading; // (the original's fVar7 is the heading then)
                }
                offset[0] = ground - 90.0f;
                offset[1] = static_cast<float>(std::sin(static_cast<double>(angle)) * 130.0 + pivot[1]);
                offset[2] = static_cast<float>(std::cos(static_cast<double>(angle)) * 130.0 + pivot[2]);
            }
        }
    }
    scene_.near_z = 25.0f; // g_Render_NearZ = 0x41c80000
    // Colony_UpdateLighting, the weather's updates: not ported
    if (!following) {
        // the camera behind the pivot, (zoom - 800) away, kept within 3900 and above the ground
        offset[0] = F(0x96df70) - 800.0f;
        pivot[0] = 0;
        offset[2] = 0;
        const float d = offset[0];
        offset[1] = offset[0];
        offset[0] = static_cast<float>(std::cos(static_cast<double>(F(0x982d24))) * d);
        offset[1] = static_cast<float>(std::sin(static_cast<double>(F(0x982d24))) * offset[1]);
        const float r = offset[1];
        offset[1] = static_cast<float>(std::sin(static_cast<double>(F(0x9961ec))) * r);
        offset[2] = static_cast<float>(std::cos(static_cast<double>(F(0x9961ec))) * r);
        offset[0] += pivot[0];
        offset[1] += pivot[1];
        offset[2] += pivot[2];
        {
            // Point_ClampAlongLineAndShift(offset, pivot, 3900)
            const float lim = 3900.0f;
            const float dy = offset[1] - pivot[1], dz = offset[2] - pivot[2];
            const float oy = offset[1], oz = offset[2];
            if (lim < offset[1]) {
                offset[1] = lim;
                offset[2] = ((lim - pivot[1]) / dy) * dz + pivot[2];
            }
            if (lim < offset[2]) {
                offset[2] = lim;
                offset[1] = ((lim - pivot[2]) / dz) * dy + pivot[1];
            }
            if (offset[1] < -lim) {
                offset[1] = -lim;
                offset[2] = -((lim + pivot[1]) / dy) * dz + pivot[2];
            }
            if (offset[2] < -lim) {
                offset[2] = -lim;
                offset[1] = -((lim + pivot[2]) / dz) * dy + pivot[1];
            }
            pivot[1] = (offset[1] - oy) + pivot[1];
            pivot[2] = (offset[2] - oz) + pivot[2];
        }
        if (pivot[1] == cx && -pivot[2] == cy) {
            F(0x6aeae8) = -1.0f;
            F(0x6aeaec) = -1.0f;
        } else {
            F(0x6aeaec) = -pivot[2];
            F(0x6aeae8) = pivot[1];
        }
        {
            float gx, gy;
            cell(offset[1], offset[2], gx, gy);
            const float ground = colony_get_terrain_height(game_, gx, gy, cur - 1) - 100.0f;
            if (ground < offset[0]) {
                pivot[0] = -(offset[0] - ground);
                offset[0] = ground;
            }
        }
    }
    // the buildings' 0x80 (off while placing one)
    const int used = I(0x99e2d0 + static_cast<uint32_t>(cur) * 4);
    const auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
    for (int i = 1; i < used; i++) {
        if (static_cast<std::size_t>(i) >= list.size() || !list[static_cast<std::size_t>(i)].type())
            continue;
        Handle h = static_cast<std::size_t>(i - 1) < buildings_.size() ? buildings_[static_cast<std::size_t>(i - 1)] : Handle{};
        if (!B(0x750800))
            Scene::force_on(h, 0x80);
        else
            Scene::force_off(h, 0x80);
    }
    B(0x8304cd) = 0; // g_Colony_SceneNotYetDrawn
    // the render picks the point under the mouse (Scene_Render's pick)
    scene_.begin_pick(static_cast<float>(dev.width() - 1) * static_cast<float>(I(0xa03b7c)) / 639.0f,
                      static_cast<float>(dev.height() - 1) * static_cast<float>(I(0xa03b78)) / 479.0f);
    scene_.render(true); // Scene_Render(-1, 0, mouse, &pick, 1): the look-at camera
    scene_.pick_active = false;
    float wy = scene_.pick_world[1], wz = scene_.pick_world[2];
    const float cw = F(0x6aea8c), ch = F(0x6aea90);
    const auto cell_of = [&](float py, float pz, int& gx, int& gy) {
        gx = ftol(std::floor(static_cast<double>(((((cw / 2.0f - py) * 99.0f) / cw) / 100.0f) * 198.0f)));
        gy = ftol(std::floor(static_cast<double>(((((ch / 2.0f + pz) * 99.0f) / ch) / 100.0f) * 198.0f)));
    };
    if (6000.0f < std::fabs(wy) || scene_.pick_world[0] == 12345678.0f) {
        B(0x8249f8) = 1; // g_Colony_MouseCellInvalid
        wy = 0;
        wz = 0;
    } else {
        int gx, gy;
        cell_of(wy, wz, gx, gy);
        if (!B(0x750800) || find_placement_spot(gx, gy))
            B(0x8249f8) = 0;
        else {
            B(0x8249f8) = 1;
            if (placement_)
                Scene::set_hidden(placement_, true);
            B(0x6aea94) = 0;
        }
    }
    I(0x8304c4) = ftol(wy); // g_Colony_MousePointX
    I(0x8304c8) = ftol(wz);
    {
        int gx, gy;
        cell_of(wy, wz, gx, gy);
        I(0x6aea98) = gx; // g_Colony_MouseCellX
        I(0x6aea9c) = gy;
    }
    // HandleGroundWarInput: not ported
    // the building under the mouse (g_Colony_MouseBuildingIdx0): the first of the hit
    // object and its parents that is a building's object
    int hit = -1;
    for (auto it = scene_.pick_path.rbegin(); it != scene_.pick_path.rend() && hit == -1; ++it)
        for (std::size_t k = 0; k < buildings_.size(); k++)
            if (buildings_[k] && &buildings_[k].obj() == *it)
                hit = static_cast<int>(k);
    I(0x6aeaa0) = hit;
    // the preview pass (the selection's model in its panel), the panels' texts and the
    // rest: not ported
}

void Colony::draw()
{
    // ColonyUI_Draw (0x45ed00)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188, pd = static_cast<uint32_t>(cur) * 0x8ec;
    const bool visible = (player == 7 && !B(0x96f5eb + p188)) || B(0x96f5e4 + static_cast<uint32_t>(player) + p188) ||
                         B(0x96f540 + p188) == static_cast<uint8_t>(player) || B(0x789205 + static_cast<uint32_t>(player) + pd);
    B(0x78923f + pd) = visible;
    if (I(0x99ec70) != 0 && cur == I(0x99ec74))
        B(0x78923f + pd) = 1;
    const bool own = B(0x96f540 + p188) == static_cast<uint8_t>(player) && !B(0x96f584 + p188); // and no ground war
    bool boxes = own;
    if (!own) {
        // a group of the player's (or anyone's, for -1) on the ground with +0x18b bit 3
        const auto& units = game_.ground_units.at(static_cast<std::size_t>(cur - 1));
        for (int i = 0; i < I(0x788ad4 + pd) && !boxes; i++) {
            if (static_cast<std::size_t>(i) >= units.used.size() || !units.used[static_cast<std::size_t>(i)])
                continue;
            const auto& g = units.units[static_cast<std::size_t>(i)];
            if (g && (g->raw[0x18b] & 8) && (player == -1 || g->get<int32_t>(0x194) == player))
                boxes = true;
        }
    }
    if (boxes) {
        prims_.add(0x22, 0x23, 0x78, 0x7e, 0, 0x1e, 0x3c, 100, false);
        prims_.add(0x10, 0x30, 0x12, 0x40, 0, 0x1e, 0x3c, 100, false);
        prims_.add(0x9a, 0x2e, 0x18, 0x53, 0, 0x1e, 0x3c, 100, false);
        prims_.add(0x9a, 0x87, 0x2c, 0xd, 0, 0x1e, 0x3c, 100, false);
    }
    int panel = 0;
    const uint32_t panels = 0x776a58; // g_ColonyUI_Panels
    const auto bright = [&](int i) { return F(0x776bc0 + static_cast<uint32_t>(i) * 4); };
    if (B(0x808ef2) && !B(0x99c580)) { // the info panel open, no transition
        const float b = bright(0);
        prims_.set_panel(0, panels, 319.0f, 33.0f, 302.0f, 326.0f, false, {0, b * 54.0f, b * 90.0f, 100},
                         {0, b * 90.0f, b * 130.0f, 70}, 0.005f, 0.005f);
        panel = 1;
        if (B(0x96f540 + p188) == static_cast<uint8_t>(player))
            for (int y = 0x120; y < 0x162; y += 0x16) {
                prims_.panel(399, y, 0x66, 0x12, 0, 0, 0, 0x9b, 0, 0, 0, 0x4b, false);
                prims_.panel(0x1f9, y, 0x20, 0x12, 0, 0, 0, 0x9b, 0, 0, 0, 0x4b, false);
                if (y != 0x136) {
                    prims_.panel(0x21d, y, 0x16, 0x12, 0, 0, 0, 0x9b, 0, 0, 0, 0x4b, false);
                    prims_.panel(0x237, y, 0x16, 0x12, 0, 0, 0, 0x9b, 0, 0, 0, 0x4b, false);
                }
            }
    }
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    {
        const float b = bright(panel);
        prims_.set_panel(panel, panels, 5.0f, 423.0f, 162.0f, 52.0f, false, {0, b * 54.0f, b * 90.0f, 100},
                         {0, b * 90.0f, b * 130.0f, 70}, 0.005f, 0.005f);
    }
    if (B(0x96f540 + p188) == static_cast<uint8_t>(player) && !B(0x96f584 + p188)) {
        const int p1 = panel + 1, p2 = panel + 2;
        // (the third's g_ColonyUI_Panel1_Brightness[p1] is the same float as p2's)
        const float b1 = bright(p1), b2 = bright(p2);
        prims_.set_panel(p1, panels, 6.0f, 403.0f, 77.0f, 17.0f, false, {0, b1 * 54.0f, b1 * 90.0f, 100},
                         {0, b1 * 90.0f, b1 * 130.0f, 70}, 0.005f, 0.005f);
        prims_.set_panel(p2, panels, 89.0f, 403.0f, 77.0f, 17.0f, false, {0, b2 * 54.0f, b2 * 90.0f, 100},
                         {0, b2 * 90.0f, b2 * 130.0f, 70}, 0.005f, 0.005f);
    }
    // the mouse buttons as the colony sees them
    const uint8_t left = B(0xa03b6a), right = B(0xa03b5d);
    const uint8_t right_prev = B(0x8249f9);
    B(0x808ef1) = left;                              // g_ColonyMouse_LeftDown
    B(0x824bdc) = right;                             // RightDown
    B(0x777029) = !B(0x8249d0) && left;              // LeftPressed
    B(0x7f8aa8) = !left && B(0x8249d0);              // LeftReleased
    B(0x8249d0) = left;                              // LeftDownPrev
    B(0x77f5ae) = !right_prev && right;              // RightPressed
    B(0x8249f9) = right;                             // RightDownPrev
    B(0x808ef0) = !right && right_prev;              // RightReleased
    // (the callbacks: the HUD's, the placement's and the build list's are set on the
    // scene's objects in init_scene, as the info panel's; the battle's: not ported)
    update_scene();
}

} // namespace ig2::ui
