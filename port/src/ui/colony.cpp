#include "ui/colony.h"

#include "ui/assets.h"
#include "ui/outbox.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/ai_daily.h"
#include "core/buildings.h"
#include "core/colony.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/random.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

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
    snow_ = scene_.create_empty(world_frame_.get());
    Handle& snow = snow_;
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

void Colony::update_lighting()
{
    // Colony_UpdateLighting (0x44b9f0), each frame. Camera_ApplyViewGlobals first: the
    // camera is set again before anything is drawn, so the port leaves it.
    Memory& m = game_.mem;
    const float s = static_cast<float>(std::sin(1.0471666666666666)); // sin of the double 0x3ff0c131d5acb6f4
    const float s2 = s * s;
    const int sun_blue = ftol(static_cast<double>(s2) * 255.0);
    const int sun_green = ftol(static_cast<double>(s) * 255.0);
    m.at<int32_t>(0x8093f0) = ftol(static_cast<double>(s) * 60.0 + 30.0);  // g_ColonyLight_Tmp1_NeverRead
    m.at<int32_t>(0x8093f4) = ftol(static_cast<double>(s2) * 60.0 + 30.0); // ..Tmp2
    m.at<int32_t>(0x8093f8) = ftol(static_cast<double>(s2) * static_cast<double>(s) * 60.0 + 30.0); // ..Tmp3
    Scene::set_light_colour(world_root_, world_ambient_light_, 0x1e1e1e);
    Scene::set_light_colour(background_, background_light_, 0x323232);
    // Render_SetFogColor(the fog's red, green and blue): the port draws no fog
    const double t = static_cast<float>(std::sin(0.8975714285714286)); // 0x3fecb8e7b77139a3
    const float q = static_cast<float>(std::sqrt(std::sqrt(std::sqrt(t))));
    const float q2 = q * q;
    m.at<int32_t>(0x8093fc) = ftol(static_cast<double>(q) * 150.0);  // ..Tmp4
    m.at<int32_t>(0x809400) = ftol(static_cast<double>(q2) * 150.0); // ..Tmp5
    m.at<int32_t>(0x809404) = ftol(static_cast<double>(q2) * static_cast<double>(q) * 150.0); // ..Tmp6
    Scene::set_light_colour(world_root_, sun_light_, 0xc8c8c8);
    // the sun's and its aura's points, 4500 away along (-sin, -sin, -cos) of the double
    // 0x3fef6a3d70a3d70b, coloured 0xffGGBB from the first sine, sized 1000 and 2000
    const float a = static_cast<float>(std::sin(0.98171875000000010));
    const float c = static_cast<float>(std::cos(0.98171875000000010));
    const uint32_t colour = ((static_cast<uint32_t>(sun_green) | 0xff00u) << 8) | static_cast<uint32_t>(sun_blue);
    for (const auto& [set, size] : {std::pair<uint32_t, float>{0x802a70, 1000.0f}, {0x802aa8, 2000.0f}}) {
        const uint32_t p = m.at<uint32_t>(set);
        m.at<float>(p) = a * -4500.0f;
        m.at<float>(p + 4) = a * -4500.0f;
        m.at<float>(p + 8) = c * -4500.0f;
        m.at<uint32_t>(p + 0xc) = colour;
        m.at<float>(p + 0x14) = size;
    }
    const float v[3] = {2.0f, 2.0f, 2.0f};
    Scene::set_light_vector(world_root_, sun_light_, v);
    // Camera_WorldToView of (-9000, -9000, 9000): its result is never read
}

void Colony::weather_update_snow()
{
    // Weather_UpdateSnow (0x4446d0): while it snows, the flakes' count swings with
    // sin(frames / 600) between 0 and 1000; each flake moves by its velocity
    // (0x81c3b8) and one past the ground (x > 0) is thrown back up and rolled anew as
    // Weather_InitSnow does (the second, smaller, box wins again)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0x8304a9))
        return;
    auto& crt = game_.crt;
    float sn = static_cast<float>(std::sin(static_cast<double>(m.at<float>(0x830440)) / 600.0));
    const bool neg = sn < 0.0f;
    if (neg)
        sn = -sn;
    const float r1 = static_cast<float>(std::sqrt(static_cast<double>(sn)));
    const float r2 = static_cast<float>(std::sqrt(static_cast<double>(r1)));
    int count = ftol(static_cast<double>(r2) * 500.0);
    if (neg)
        count = -count;
    count += 500;
    m.at<int32_t>(0x6ad12c) = count; // g_Weather_SnowCount
    m.at<int32_t>(0x824a28) = count; // the sprite set's count
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const auto roll = [&](double span) {
        const int mod = ftol(span);
        return mod < 1 ? 0 : crt.rand() % mod;
    };
    for (int i = 0; i < count; i++) {
        const uint32_t p = m.at<uint32_t>(0x824a18) + static_cast<uint32_t>(i) * 0x4c;
        const uint32_t v = 0x81c3bc + static_cast<uint32_t>(i) * 0xc;
        m.at<float>(p) = m.at<float>(v - 4) + m.at<float>(p);
        m.at<float>(p + 4) = m.at<float>(v) + m.at<float>(p + 4);
        m.at<float>(p + 8) = m.at<float>(p + 8) + m.at<float>(v + 4);
        if (!(m.at<float>(p) > 0.0f))
            continue;
        const double w = W, h = H;
        m.at<float>(p) = static_cast<float>(w / -10.0);
        m.at<float>(p + 4) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) + m.at<float>(0x98fd4c) - w / 10.0);
        m.at<float>(p + 8) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) - m.at<float>(0x96e324) - w / 10.0);
        m.at<float>(p + 4) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) - w / 10.0);
        m.at<float>(p + 8) = static_cast<float>(static_cast<double>(static_cast<float>(roll(h / 5.0))) - h / 10.0);
        m.at<uint32_t>(p + 0xc) = 0x80ffffff;
        m.at<float>(v - 4) = 10.0f;
        {
            const double r = static_cast<double>(crt.rand() % 0x32) / 30.0 + 1.0;
            m.at<float>(p + 0x14) = static_cast<float>(r + r);
        }
        m.at<float>(v) = static_cast<float>(crt.rand() % 6 - 3);
        m.at<float>(v + 4) = static_cast<float>(crt.rand() % 6 - 3);
    }
    Scene::set_position(snow_, 0, m.at<float>(0x98fd4c), -m.at<float>(0x96e324));
}

void Colony::weather_update_rain()
{
    // Weather_UpdateRainAndLightning (0x4449f0): each drop (g_Weather_RainDropsY
    // 0x8030d4, 0x18 bytes: x, y, z and their velocities) moves; one past the ground
    // (x > 0) is thrown back up, rolled as the snow's flakes are, and falls at (50, 17, 0)
    Memory& m = game_.mem;
    auto& crt = game_.crt;
    const auto roll = [&](double span) {
        const int mod = ftol(span);
        return mod < 1 ? 0 : crt.rand() % mod;
    };
    for (int i = 0; i < m.at<int32_t>(0x6ad130); i++) {
        const uint32_t p = 0x8030d4 + static_cast<uint32_t>(i) * 0x18;
        m.at<float>(p - 4) = m.at<float>(p - 4) + m.at<float>(p + 8);
        m.at<float>(p) = m.at<float>(p) + m.at<float>(p + 0xc);
        m.at<float>(p + 4) = m.at<float>(p + 0x10) + m.at<float>(p + 4);
        if (!(m.at<float>(p - 4) > 0.0f))
            continue;
        const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90);
        m.at<float>(p - 4) = static_cast<float>(w / -10.0);
        m.at<float>(p) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) + m.at<float>(0x98fd4c) - w / 10.0);
        m.at<float>(p + 4) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) - m.at<float>(0x96e324) - w / 10.0);
        m.at<float>(p) = static_cast<float>(static_cast<double>(static_cast<float>(roll(w / 5.0))) - w / 10.0);
        m.at<float>(p + 4) = static_cast<float>(static_cast<double>(static_cast<float>(roll(h / 5.0))) - h / 10.0);
        m.at<float>(p + 8) = 50.0f;
        m.at<float>(p + 0xc) = 17.0f;
        m.at<float>(p + 0x10) = 0.0f;
    }
    if (m.at<int32_t>(0x8304a4) != 0) { // g_Weather_Lightning
        // one frame in 400 flashes: the lightning's light 0x806060 for it, black otherwise;
        // a flash's thunder (one of four, rand() & 3) is not played
        const int flash = crt.rand() % 400 < 1 ? 0x80 : 0;
        const int rg = (flash * 3) >> 2;
        if (flash == 0x80)
            crt.rand(); // PlaySoundEffectFile(0x6a7418 + (rand() % 4) * 0x118, 0)
        Scene::set_light_colour(world_root_, lightning_light_,
                                static_cast<uint32_t>(flash) << 16 | static_cast<uint32_t>(rg) << 8 | static_cast<uint32_t>(rg));
    }
}

void Colony::draw_rain()
{
    // Weather_DrawRain (0x445290), from the info panel: each drop a line from its point
    // (x, centre x + y, z - centre y) to 25 further down and 8.5 along, through the
    // camera; pale blue (green on an acid-rain planet, info tag 0x776) fading in from
    // the top, drawn when its top is in front of the camera
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    for (int i = 0; i < m.at<int32_t>(0x6ad130); i++) {
        const uint32_t p = 0x8030d4 + static_cast<uint32_t>(i) * 0x18;
        const float a[3] = {m.at<float>(p - 4), m.at<float>(0x98fd4c) + m.at<float>(p), m.at<float>(p + 4) - m.at<float>(0x96e324)};
        const float b[3] = {static_cast<float>(static_cast<double>(a[0]) + 25.0), static_cast<float>(static_cast<double>(a[1]) + 8.5), a[2]};
        float va[3], vb[3];
        scene_.to_view(a, va);
        scene_.to_view(b, vb);
        uint32_t ca = 0x109696c0, cb = 0x809696c0;
        if (planet_has_info_tag(game_, cur, 0x776))
            ca = 0x1064fa64, cb = 0x8064fa64;
        if (va[2] < 0.0f)
            scene_.draw_line_3d_gradient(va, ca, vb, cb);
    }
}

void Colony::build_roads()
{
    // Colony_BuildRoads (0x444210), with the roads option on (g_Option_Roads). The old
    // pieces go (UnloadModel_ByName of ut0..ut9.xvb: the port keeps no model cache to
    // unload); then each row of g_Colony_OccupancyGrid's runs of 0x20-or-more cells
    // (the buildings' borders) longer than 3 get a piece along them, each end pulled
    // in by one where the cells above and below it are borders too; then each column's
    // runs of border cells not already under a row's piece (bit 8) get one, with no
    // length limit; then bit 8 is cleared everywhere
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0x824c4c))
        return;
    for (Handle& h : roads_)
        Scene::unregister(h);
    roads_.clear();
    const auto cell = [&](int k) { return m.at<uint8_t>(static_cast<uint32_t>(0x77f5b0 + k)); };
    int len = 0, start = 0;
    for (int row = 0, base = 0; base < 40000; base += 200, row++) {
        bool run = false;
        int c = 0;
        // the run's two ends: the far one is the column before c (c - 1 if the cells
        // above and below it are borders), the near one start (start + 1 likewise)
        const auto close = [&](int far_col, int far_above, int far_below) {
            int a = 0;
            if (0 < base && cell(far_above) >= 0x20)
                a = 1;
            if (base < 0x9b78 && cell(far_below) >= 0x20)
                a++;
            const int end = a == 2 ? far_col - 1 : far_col;
            int b = 0;
            if (0 < base && cell(base + start - 200) >= 0x20)
                b = 1;
            if (base < 0x9b78 && cell(base + start + 200) >= 0x20)
                b++;
            add_road_piece(row, b == 2 ? start + 1 : start, end, 0);
        };
        for (c = 0; c < 200; c++) {
            if (cell(base + c) >= 0x20) {
                if (run) {
                    len++;
                } else {
                    len = 1;
                    start = c;
                    run = true;
                }
            } else {
                if (run && 3 < len)
                    close(c, base + c - 0xc9, base + c + 0xc7);
                run = false;
            }
        }
        if (run && 3 < len)
            close(200, base + 200 - 0xc9, base + 200 + 0xc7);
    }
    for (int col = 0; col < 200; col++) {
        bool run = false;
        int r = 0;
        for (r = 0; r < 200; r++) {
            const uint8_t v = cell(r * 200 + col);
            if (v < 0x20 || (v & 8)) {
                if (run)
                    add_road_piece(col, start, r, 1);
                run = false;
            } else if (!run) {
                run = true;
                start = r;
            }
        }
        if (run)
            add_road_piece(col, start, r, 1);
    }
    for (int k = 0; k < 40000; k++)
        m.at<uint8_t>(static_cast<uint32_t>(0x77f5b0 + k)) &= 0xf7;
}

void Colony::add_road_piece(int line, int from, int to, int column)
{
    // Colony_AddRoadPiece (0x443d90)(line, from, to, along a column): a run longer than 9
    // is cut into pieces of at most 9. A row's piece marks its cells (bit 8, unless
    // bit 0x80) so the columns skip them. ut<n>.xvb, n the length, scaled by the table at
    // 0x6aeab4 (whose first entry is g_Colony_LensFlareStep), stands on the terrain at
    // the run's middle, 2.5 down, turned a quarter (a row's also a quarter about x)
    Memory& m = game_.mem;
    int n = to - from;
    if (9 < n) {
        for (int k = (n - 1) / 9 + 1; k > 0; k--) {
            const int end = 9 < to - from ? from + 9 : to;
            add_road_piece(line, from, end, column);
            from = end;
        }
        return;
    }
    if (column == 0)
        for (int c = from; c < to; c++) {
            uint8_t& v = m.at<uint8_t>(static_cast<uint32_t>(0x77f5b0 + line * 200 + c));
            if (!(v & 0x80))
                v |= 8;
        }
    if (9 < n)
        n = 9;
    char name[32];
    std::snprintf(name, sizeof name, "ut%d.xvb", n); // g_Str_Road_XVB
    Handle h = scene_.create_scaled(scene_.load_model(name), object_frame_.get(),
                                    m.at<float>(0x6aeab4 + static_cast<uint32_t>(n) * 4));
    const double W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const int cur = m.at<int32_t>(0x982960);
    const double sum = from + to, dl = line;
    float along = static_cast<float>(sum / 2.0), across = static_cast<float>(dl + 0.5);
    along = static_cast<float>(static_cast<double>(along) / 2.0);
    across = static_cast<float>(static_cast<double>(across) / 2.0);
    along = static_cast<float>(static_cast<double>(along) / 99.0 * 100.0);
    across = static_cast<float>(static_cast<double>(across) / 99.0 * 100.0);
    const float along8 = static_cast<float>(sum / 8.0), line4 = static_cast<float>(dl / 4.0);
    float y, z, height = 0.0f;
    if (column == 0) {
        y = static_cast<float>(-(W * along / 99.0 - W / 2.0));
        z = static_cast<float>(H * across / 99.0 - H / 2.0);
        if (!(200.0f < along8) && !(200.0f < line4))
            height = colony_get_terrain_height(game_, along8, line4, cur - 1);
        Scene::set_rotation(h, 0, kHalfPi, 0);
        const float axis[3] = {1.0f, 0.0f, 0.0f};
        Scene::rotate_local(h, axis, kHalfPi);
    } else {
        y = static_cast<float>(-(W * across / 99.0 - W / 2.0));
        z = static_cast<float>(H * along / 99.0 - H / 2.0);
        if (!(200.0f < line4) && !(200.0f < along8))
            height = colony_get_terrain_height(game_, line4, along8, cur - 1);
        Scene::set_rotation(h, 0, kHalfPi, 0);
    }
    Scene::set_position(h, static_cast<float>(static_cast<double>(height) - 2.5), y, z);
    Scene::force_on(h, 0x2000);
    if (!m.at<uint8_t>(0x7f8aa9)) // g_Option_Shadows
        Scene::force_off(h, 0x800000);
    else
        Scene::force_on(h, 0x800000);
    roads_.push_back(h);
}

void Colony::building_centre(int slot, bool odd, float& px, float& py)
{
    // a building's place in the world from its record's cell (+0xc, +0x10), half a cell
    // further for an odd footprint when `odd` (as the colony's set-up places it)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(slot));
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(rec.type()) * 0x6c;
    float odd_x = 0, odd_y = 0;
    if (odd) {
        odd_x = std::fmod(static_cast<double>(static_cast<float>(m.at<int32_t>(bm + 0x58))), 2.0) != 0.0 ? 1.0f : 0.0f;
        odd_y = std::fmod(static_cast<double>(static_cast<float>(m.at<int32_t>(bm + 0x5c))), 2.0) != 0.0 ? 1.0f : 0.0f;
    }
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    px = -(((((odd_x * 0.5f + rec.get<float>(0xc)) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
    py = ((((odd_y * -0.5f + rec.get<float>(0x10)) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f;
}

void Colony::find_building_top(int index, float& x, float& y, float& z)
{
    // Colony_FindBuildingTop (0x43fb20)(index = slot - 1): the building's own triangles
    // (flag 0x100000 on for the while) hit by five vertical segments (x from -15000 to
    // 15000) at its centre and 10 and 20 off it; the first's hit gives the place, the
    // least x of all five its top (a segment that misses gives 0). Then 100 higher for
    // types 10 and 6, 60 for 0x1c..0x1f
    Handle b = static_cast<std::size_t>(index) < buildings_.size() ? buildings_[static_cast<std::size_t>(index)] : Handle{};
    float cy, cz;
    building_centre(index + 1, true, cy, cz);
    Scene::force_on(b, 0x100000);
    float hit[3];
    const auto ray = [&](float dy, float dz) {
        const float from[3] = {-15000.0f, cy + dy, cz + dz}, to[3] = {15000.0f, cy + dy, cz + dz};
        scene_.ray_pick(from, to, hit);
    };
    ray(0, 0);
    x = hit[0];
    y = hit[1];
    z = hit[2];
    for (const auto& [dy, dz] : {std::pair{-10.0f, -10.0f}, {10.0f, 10.0f}, {-20.0f, 20.0f}, {20.0f, -20.0f}}) {
        ray(dy, dz);
        if (hit[0] < x)
            x = hit[0];
    }
    Scene::force_off(b, 0x100000);
    const int type = game_.buildings.at(static_cast<std::size_t>(game_.mem.at<int32_t>(0x982960)))
                         .at(static_cast<std::size_t>(index + 1))
                         .type();
    if (type == 10)
        x -= 100.0f;
    if (type == 6)
        x -= 100.0f;
    if (type >= 0x1c && type <= 0x1f)
        x -= 60.0f;
}

void Colony::init_building_effects(int slot)
{
    // ColonyView_InitBuildingEffects (0x44afb0): three places on the building (its own
    // triangles hit by segments from x -1500 to 15000 at (+30, -25), (-30, +30) and
    // (-30, -30) off its cell), kept in its slot record (+0x20, +0x30, +0x40). The
    // chimneys' smoke ("fust1", "fust2", ...: BuildingSmoke emitters on
    // g_Colony_SmokeEmitterList, with the special effects option): not ported
    Handle b = buildings_[static_cast<std::size_t>(slot - 1)];
    SlotView& v = slot_views_[static_cast<std::size_t>(slot - 1)];
    float cy, cz;
    building_centre(slot, false, cy, cz);
    Scene::force_on(b, 0x100000);
    const std::pair<float, float> at[3] = {{cy + 30.0f, cz - 25.0f}, {cy - 30.0f, cz + 30.0f}, {cy - 30.0f, cz - 30.0f}};
    for (int k = 0; k < 3; k++) {
        const float from[3] = {-1500.0f, at[k].first, at[k].second}, to[3] = {15000.0f, at[k].first, at[k].second};
        scene_.ray_pick(from, to, v.points[k]);
    }
    Scene::force_off(b, 0x100000);
}

void Colony::create_status_markers(int index)
{
    // ColonyView_CreateStatusMarkers (0x43ff40)(index = slot - 1): the lightning
    // ("villam.xvb", +8), ember ("ember.xvb", +0x10) and cross ("kereszt.xvb", +0x18)
    // over the building's top, in the effect frame at 0.025, unlit, not blended; the
    // first two turned a quarter
    float x, y, z;
    find_building_top(index, x, y, z);
    Memory& m = game_.mem;
    SlotView& v = slot_views_[static_cast<std::size_t>(index)];
    const uint32_t names[3] = {0x6b0e08, 0x6b0e14, 0x6b0e20};
    for (int k = 0; k < 3; k++) {
        Handle h = scene_.create_scaled(scene_.load_model(mem_cstr(m, names[k], 16)), effect_frame_.get(), 0.025f);
        v.markers[k] = h;
        Scene::force_off(h, 8);
        Scene::force_off(h, 1);
        Scene::set_position(h, x - 30.0f, y, z);
        if (k < 2)
            Scene::set_rotation(h, 0, kHalfPi, 0);
    }
}

void Colony::animate_building_markers(int index)
{
    // ColonyView_AnimateBuildingMarkers (0x440110)(index = slot - 1), the player's own
    // planet only: the ember while the building is built, not switched off (+0x19 bits
    // 1, 4, 8, 0x20 clear) and bit 0x40 set; the lightning while built and bit 8 set;
    // the cross while bit 0x20 is set. The first two swell with sin(frames / 20 + index)
    // and spin about x, the cross swells less and turns about its own first axis
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(index + 1));
    const uint8_t f = rec.raw[0x19];
    const bool built = rec.get<int16_t>(8) == 0;
    const bool own = m.at<uint8_t>(0x96f540 + static_cast<uint32_t>(cur) * 0x188) == m.at<int32_t>(0x6d2c68);
    SlotView& v = slot_views_[static_cast<std::size_t>(index)];
    const double frames = m.at<float>(0x830440); // g_GameTime_Frames
    const double phase = static_cast<double>(static_cast<float>(index));
    const auto spin = [&](Handle h) {
        Scene::set_hidden(h, false);
        Scene::set_uniform_scale(h, static_cast<float>((std::sin(frames / 20.0 + phase) / 5.0 + 1.0) / 4000.0));
        Scene::set_rotation(h, 0, kHalfPi, 0);
        const float axis[3] = {1, 0, 0};
        Scene::rotate_local(h, axis, static_cast<float>(frames / 55.0 + phase));
    };
    if ((f & 0xd) == 0 && built && !(f & 0x20) && (f & 0x40) && own)
        spin(v.markers[1]);
    else
        Scene::set_hidden(v.markers[1], true);
    if (!(f & 8) || !built || (f & 0x20) || !own)
        Scene::set_hidden(v.markers[0], true);
    else
        spin(v.markers[0]);
    if ((f & 0x20) && own) {
        Handle h = v.markers[2];
        Scene::set_hidden(h, false);
        Scene::set_uniform_scale(h, static_cast<float>((std::sin(frames / 20.0 + phase) / 10.0 + 0.5) / 4000.0));
        Scene::set_rotation(h, static_cast<float>(frames / 55.0 + phase), 0, 0);
        return;
    }
    Scene::set_hidden(v.markers[2], true);
}

void Colony::update_buildings(bool visible)
{
    // Colony_UpdateScene (0x44f9e0), each building slot with its object: under
    // construction (+8 the time left), Object +0x104 (the cut, with flag 0x1000000)
    // rises from the ground, with (1 - left / (the type's build time x 50, / 1.5 for
    // race 4)) of the way done: the building's height less (done x the type's
    // g_UnitConfig_FloatArray_2 x 2.1) plus that size; the scaffolding
    // (Construction_UpdateBlocks) is raised to done x 10 when that goes up. Built: no
    // cut, and with +0x19 bit 0x10 (switched off) the building fades in and out
    // (0.26 + sin(frames / 15 + slot) / 4). Then the markers, and the building shown
    // when the planet is seen
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188;
    auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
    const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(cur) * 4); // g_Planet_BuildingSlotsUsed
    for (int slot = 1; slot <= used; slot++) {
        if (static_cast<std::size_t>(slot) >= list.size() || static_cast<std::size_t>(slot - 1) >= buildings_.size())
            break;
        BuildingRecord& rec = list[static_cast<std::size_t>(slot)];
        Handle b = buildings_[static_cast<std::size_t>(slot - 1)];
        if (rec.type() == 0 || !b)
            continue;
        const uint16_t left = rec.get<uint16_t>(8);
        if (left != 0) {
            int time = m.at<int32_t>(0x6a228c + static_cast<uint32_t>(rec.type()) * 0x24) * 50; // g_BuildingType_BuildTime
            if (m.at<uint8_t>(0x96e438 + m.at<uint8_t>(0x96f540 + p188)) == 4)          // g_Empire_Race of the owner
                time = ftol(static_cast<double>(time) / 1.5);
            float done = 1.0f - static_cast<float>(left) / static_cast<float>(time);
            if (done < 0.0f)
                done = 0.0f;
            Scene::force_on(b, 0x1000000);
            const float size = m.at<float>(0x6a7e20 + static_cast<uint32_t>(rec.type()) * 4); // g_UnitConfig_FloatArray_2
            b->cut = static_cast<float>((static_cast<double>(rec.get<float>(0x14)) -
                                         static_cast<double>(done) * static_cast<double>(size) * 2.1) +
                                        static_cast<double>(size)); // ClearSubObject
            const int level = ftol(static_cast<double>(done) * 10.0);
            int& stored = slot_views_[static_cast<std::size_t>(slot - 1)].level; // +0x50
            if (stored == -1 || stored < level) {
                construction_update_blocks(slot, level);
                stored = level;
            }
        } else {
            if (rec.raw[0x19] & 0x10)
                Scene::set_transparency(b, static_cast<float>(std::sin(static_cast<double>(m.at<float>(0x830440)) / 15.0 +
                                                                       static_cast<double>(slot)) *
                                                                  0.25 +
                                                              0.26));
            else
                Scene::set_transparency(b, 0.0f);
            Scene::force_off(b, 0x1000000);
        }
        animate_building_markers(slot - 1);
        Scene::set_hidden(b, !visible);
    }
    // the roads with the buildings; a shadow map to redo when they go (no shadow map
    // here)
    for (Handle& r : roads_) {
        Scene::set_hidden(r, !visible);
        if (!visible && m.at<uint8_t>(0x8304fc)) // g_Colony_RoadsShown
            m.at<uint8_t>(0x8304cc) = 0;          // g_Colony_ShadowMapValid
        m.at<uint8_t>(0x8304fc) = visible ? 1 : 0;
    }
}

void Colony::init_block_grids()
{
    // BuildingModel_InitBlockGrids (0x442020): each building type from 1 on gets its 10 x
    // 10 byte grid of scaffolding heights (g_BuildingModel_BlockGrids 0x6a7f14, 100 bytes
    // a type) in its model record's +0x60, and its highest level over its cells in
    // g_BuildingModel_MaxBlockLevel (0x808e98, never read)
    Memory& m = game_.mem;
    int k = 0;
    for (uint32_t grid = 0x6a7f14, rec = 0x6ad190; grid < 0x6a9684; grid += 100, rec += 0x6c, k++) {
        m.at<uint32_t>(rec + 8) = grid;
        uint8_t top = 0;
        const int cx = m.at<int32_t>(rec), cy = m.at<int32_t>(rec + 4);
        for (int x = 0; x < cx; x++)
            for (int y = 0; y < cy; y++)
                top = std::max(top, m.at<uint8_t>(grid + static_cast<uint32_t>(x + y * 10)));
        m.at<uint8_t>(0x808e98 + static_cast<uint32_t>(k)) = top;
    }
}

void Colony::construction_update_blocks(int slot, int level)
{
    // Construction_UpdateBlocks (0x432de0): a scaffolding block on each cell of the
    // building's footprint (half a cell further for an odd size), raised to `level` but
    // no higher than the type's grid allows there (its +0x60, 10 bytes a row)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(slot));
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(rec.type()) * 0x6c;
    const int cells_x = m.at<int32_t>(bm + 0x58), cells_y = m.at<int32_t>(bm + 0x5c);
    const float odd_x = std::fmod(static_cast<double>(static_cast<float>(cells_x)), 2.0) != 0.0 ? 1.0f : 0.0f;
    const float odd_y = std::fmod(static_cast<double>(static_cast<float>(cells_y)), 2.0) != 0.0 ? 1.0f : 0.0f;
    const float ax = static_cast<float>(static_cast<double>(odd_x) * 0.5);
    const float ay = static_cast<float>(static_cast<double>(odd_y) * -0.5);
    const double hx = static_cast<double>(cells_x) / 2.0, hy = static_cast<double>(cells_y) / 2.0;
    const float x0 = static_cast<float>((static_cast<double>(rec.get<float>(0xc)) - hx) + static_cast<double>(ax));
    const float x1 = static_cast<float>((static_cast<double>(rec.get<float>(0xc)) + static_cast<double>(ax)) + hx);
    const float y0 = static_cast<float>((static_cast<double>(rec.get<float>(0x10)) - hy) + static_cast<double>(ay));
    const float y1 = static_cast<float>((static_cast<double>(rec.get<float>(0x10)) + static_cast<double>(ay)) + hy);
    uint32_t row = m.at<uint32_t>(bm + 0x60);
    for (int iy = ftol(y0); static_cast<float>(iy) < y1; iy++, row += 10) {
        uint32_t p = row;
        for (int ix = ftol(x0); static_cast<float>(ix) < x1; ix++, p++) {
            const int lvl = std::min(level, static_cast<int>(m.at<uint8_t>(p)));
            const int i = construction_find_or_add(ix, iy, slot);
            construction_set_level(*blocks_[static_cast<std::size_t>(i)], slot, lvl, ix, iy);
        }
    }
}

int Colony::construction_find_or_add(int cx, int cy, int slot)
{
    // ConstructionBlocks_FindOrAdd (0x433060): the block of that cell and slot, or a new
    // one in the first free place (the list grows by one when none is free)
    for (std::size_t i = 0; i < blocks_.size(); i++)
        if (blocks_[i] && blocks_[i]->cx == cx && blocks_[i]->cy == cy && blocks_[i]->slot == slot)
            return static_cast<int>(i);
    std::size_t i = 0;
    while (i < blocks_.size() && blocks_[i])
        i++;
    if (i == blocks_.size())
        blocks_.emplace_back();
    blocks_[i] = std::make_unique<Block>();
    return static_cast<int>(i);
}

void Colony::construction_set_level(Block& b, int slot, int level, int cx, int cy)
{
    // ConstructionBlock_SetLevel (0x432c20): on a new level, the block's object is made
    // again from that level's stand model ("allvanyN.xvb"), at the level's scale x 0.038
    // (g_ConstructionBlock_LevelScale), unlit (0x200), on its cell's centre at the
    // building's height plus the type's size, turned a quarter. +8 keeps the height plus
    // the model record's +0x64
    if (level == b.level)
        return;
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(slot));
    const int h = ftol(rec.get<float>(0x14));
    const uint32_t type = rec.type();
    b.cy = cy;
    b.cx = cx;
    b.level = level;
    b.slot = slot;
    Scene::unregister(b.obj);
    b.obj = scene_.create_scaled(stands_[level], effect_frame_.get(),
                                 static_cast<float>(static_cast<double>(m.at<float>(0x6ad0f8 + static_cast<uint32_t>(level) * 4)) * 0.038));
    Scene::force_on(b.obj, 0x200);
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const float fx = static_cast<float>(static_cast<double>(cx) + 0.5);
    const float fy = static_cast<float>(static_cast<double>(cy) + 0.5);
    const float px = static_cast<float>(-((W * (((fx / 2.0f) / 99.0f) * 100.0f)) / 99.0f - static_cast<double>(W) / 2.0));
    const float py = static_cast<float>((H * (((fy / 2.0f) / 99.0f) * 100.0f)) / 99.0f - static_cast<double>(H) / 2.0);
    b.x = px;
    b.y = py;
    b.top = static_cast<float>(h) + m.at<float>(0x6ad130 + type * 0x6c);
    Scene::set_position(b.obj, static_cast<float>(h) + m.at<float>(0x6a7e20 + type * 4), px, py);
    Scene::set_rotation(b.obj, 0, kHalfPi, 0);
}

void Colony::construction_remove_slot(int slot)
{
    // (0x433000): the slot's blocks dropped
    for (auto& b : blocks_)
        if (b && b->slot == slot) {
            Scene::unregister(b->obj);
            b.reset();
        }
}

void Colony::construction_step_topple(Block& b)
{
    // ConstructionBlock_StepTopple (0x433460): the first call sets the block to fall
    // away from its building's cell (the axis (0, dy, -dx) / the distance, 1 when 0)
    // after rand() % 30 steps; then it tips about that axis by a growing angle (0.005
    // more each step) and fades out from 45° on
    Memory& m = game_.mem;
    if (!b.toppling) {
        const int cur = m.at<int32_t>(0x982960);
        const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(b.slot));
        const float fy = static_cast<float>(ftol(rec.get<float>(0x10)));
        const float fx = static_cast<float>(ftol(rec.get<float>(0xc)));
        const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
        const float a = ((fx / 2.0f) / 99.0f) * 100.0f, c = ((fy / 2.0f) / 99.0f) * 100.0f;
        const float px = static_cast<float>(-((W * a) / 99.0f - static_cast<double>(W) / 2.0));
        const float py = static_cast<float>((H * c) / 99.0f - static_cast<double>(H) / 2.0);
        const float dx = px - b.x, dy = py - b.y;
        float len = static_cast<float>(std::sqrt(static_cast<double>(dy * dy + dx * dx)));
        if (len == 0.0f)
            len = 1.0f;
        b.axis[0] = 0;
        b.angle = 0;
        b.toppling = true;
        b.axis[1] = dy / len;
        b.axis[2] = -(dx / len);
        b.delay = game_.crt.rand() % 0x1e;
        return;
    }
    if (b.delay != 0) {
        b.delay--;
        return;
    }
    Scene::set_rotation(b.obj, 0, kHalfPi, 0);
    Scene::rotate_local(b.obj, b.axis, b.angle);
    const float t = -b.angle;
    Scene::set_transparency(b.obj, t < 0.785375 ? 0.0f : static_cast<float>((static_cast<double>(t) - 0.785375) / 0.785375));
    b.angle -= b.speed;
    b.speed = static_cast<float>(static_cast<double>(b.speed) + 0.005);
}

void Colony::construction_tick()
{
    // ConstructionBlocks_Tick (0x4332b0), every 5th frame: the blocks shown when the
    // planet is seen (or holds the network battle); with g_Construction_AnyBlockFinishing,
    // the finishing ones topple and go once past a quarter turn
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const int player = m.at<int32_t>(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188, pd = static_cast<uint32_t>(cur) * 0x8ec;
    const auto hidden = [&] {
        return (m.at<int32_t>(0x99ec70) == 0 || cur != m.at<int32_t>(0x99ec74)) &&
               m.at<uint8_t>(0x96f540 + p188) != static_cast<uint8_t>(player) &&
               (player != 7 || m.at<uint8_t>(0x96f5eb + p188) != 0) &&
               m.at<uint8_t>(0x96f5e4 + p188 + static_cast<uint32_t>(player)) == 0 &&
               m.at<uint8_t>(0x789205 + pd + static_cast<uint32_t>(player)) == 0;
    };
    for (auto& b : blocks_)
        if (b)
            Scene::set_hidden(b->obj, hidden());
    if (!m.at<uint8_t>(0x825000)) // g_Construction_AnyBlockFinishing
        return;
    for (auto& b : blocks_) {
        if (b && b->finishing) {
            construction_step_topple(*b);
            if (b->angle <= -1.57075f) {
                Scene::unregister(b->obj);
                b.reset();
            }
        }
        if (b)
            Scene::set_hidden(b->obj, hidden());
    }
}

void Colony::add_building(int slot)
{
    // ColonyView_AddBuilding (0x44b2f0)(slot, record), from Planet_AddBuilding on the
    // planet on screen: the slot table grows to the planet's slots; the building's
    // object is the placement model when that was just placed (g_Colony_ReusePreviewModel:
    // its light dropped, the placement's handle kept, as in the original), else a new
    // one. It is set at the terrain's height under it (GetTerrainHeight over its own
    // vertices, gathered with 0x400), its footprint marked, then the effects, markers
    // and scaffolding level as at the set-up. The cracking sound: no sound yet
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int cur = m.at<int32_t>(0x982960);
    const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(cur) * 4); // g_Planet_BuildingSlotsUsed
    if (m.at<int32_t>(0x8249f0) < used) {                                     // g_Colony_NumUnits
        buildings_.resize(static_cast<std::size_t>(used));
        slot_views_.resize(static_cast<std::size_t>(used));
        m.at<int32_t>(0x8249f0) = used;
    }
    BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(slot));
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(rec.type()) * 0x6c; // g_BuildingModel_File
    Handle& obj = buildings_[static_cast<std::size_t>(slot - 1)];
    if (slot < 1000) {
        if (!B(0x77f5ac)) {
            const std::shared_ptr<Model> model = unit_model(mem_cstr(m, bm, 0x50));
            obj = scene_.create_unit(model, object_frame_.get(), (m.at<float>(bm + 0x50) / 1024.0f) / 1000.0f);
            Scene::force_off(obj, 0x10000);
        } else {
            obj = placement_;
            Scene::remove_light(placement_, placement_light_);
            B(0x77f5ac) = 0;
        }
    }
    Scene::set_position(obj, 0, 0, 0);
    Scene::set_rotation(obj, 0, kHalfPi, 0);
    Scene::force_on(obj, 0x400);
    if (rec.type() == 10) {
        Scene::force_on(obj, 0x100);
        Scene::force_off(obj, 1);
    }
    const auto verts = scene_.gather_vertices();
    Scene::force_off(obj, 0x400);
    Scene::force_off(obj, 0x40);
    Scene::set_transparency(obj, 0.0f);
    const int cells_x = m.at<int32_t>(bm + 0x58), cells_y = m.at<int32_t>(bm + 0x5c);
    float px, py;
    building_centre(slot, true, px, py);
    const float h = terrain_height_under(verts, px, py, cur - 1);
    mark_occupancy(ftol(rec.get<float>(0xc)), ftol(rec.get<float>(0x10)), cells_x, cells_y, true);
    rec.set<float>(0x14, h - 1.0f); // (the set-up keeps h itself)
    Scene::set_position(obj, h - 1.0f, px, py);
    B(0x8304e8) = 1; // g_Colony_RoadsDirty
    Scene::force_on(obj, 0x80);
    init_building_effects(slot);
    create_status_markers(slot - 1);
    B(0x81f298) = 1; // g_Colony_ShadowMapDirty
    slot_views_[static_cast<std::size_t>(slot - 1)].level = -1;
    // ColonyView_AddPowerPlantParticles: not ported (it draws no rand())
    Scene::force_on(obj, 0x10000000);
}

void Colony::clear_occupancy(int x, int y, int w, int h, bool clear_border)
{
    // ColonyGrid_ClearFootprint (0x4445c0): the footprint's inside back to 0, its border
    // 0x20 less
    Memory& m = game_.mem;
    const auto rem2 = [](int v) { return v % 2; };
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
                if (clear_border)
                    c = static_cast<uint8_t>(c - 0x20);
            } else {
                c = 0;
            }
        }
}

void Colony::remove_building(int slot, int type, int x, int y)
{
    // ColonyView_RemoveBuilding (0x44b830)(slot, type, x, y), from
    // RemoveBuildingFromPlanet on the planet on screen: a placement under way is
    // dropped; then, when the slot has its object, the blast (BuildingBlast_Construct
    // takes the object over: its storm model, sinking and lights are not ported, so the
    // object goes at once; its rand() calls and dirt marker are the core's), the
    // footprint cleared, the roads redone (unless the planet before this one has a
    // ground war: g_Planet_GroundWarOn_PrevPlanet, as in the original), its scaffolding
    // set to topple and its markers dropped. The cracking sound: no sound yet
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int cur = m.at<int32_t>(0x982960);
    if (B(0x750800) && m.at<int32_t>(0x99c008) == 3 && !B(0x990a61) && !B(0x96e40c)) { // g_Colony_Placing
        B(0x750800) = 0;
        B(0x824a60) = 1; // g_Colony_PlacementModelRemove
    }
    if (slot < 1 || static_cast<std::size_t>(slot - 1) >= buildings_.size())
        return;
    Handle& obj = buildings_[static_cast<std::size_t>(slot - 1)];
    if (!obj)
        return;
    Scene::unregister(obj);
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(type) * 0x6c;
    clear_occupancy(x, y, m.at<int32_t>(bm + 0x58), m.at<int32_t>(bm + 0x5c), true);
    if (!B(0x96f3fc + static_cast<uint32_t>(cur) * 0x188))
        B(0x8304e8) = 1; // g_Colony_RoadsDirty
    for (auto& k : blocks_)
        if (k && k->slot == slot)
            k->finishing = true;
    B(0x825000) = 0;
    for (auto& k : blocks_)
        if (k && k->finishing) {
            B(0x825000) = 1;
            break;
        }
    for (Handle& h : slot_views_[static_cast<std::size_t>(slot - 1)].markers)
        Scene::unregister(h);
    B(0x81f298) = 1; // g_Colony_ShadowMapDirty
}

void Colony::building_finished(int slot)
{
    // Building_FinishConstruction (0x433680), its colony view part: the building lit
    // again (0x40 off), its blocks set to topple, its tagged parts made over as the
    // set-up does, and the shadow map marked dirty
    Memory& m = game_.mem;
    if (static_cast<std::size_t>(slot - 1) >= buildings_.size())
        return;
    Handle b = buildings_[static_cast<std::size_t>(slot - 1)];
    Scene::force_off(b, 0x40);
    for (auto& k : blocks_)
        if (k && k->slot == slot)
            k->finishing = true;
    m.at<uint8_t>(0x825000) = 0;
    for (auto& k : blocks_)
        if (k && k->finishing) {
            m.at<uint8_t>(0x825000) = 1;
            break;
        }
    const bool shadows = m.at<uint8_t>(0x7f8aa9) && m.at<uint8_t>(0x6ea190);
    if (shadows)
        Scene::force_on(b, 0x400000);
    if (b)
        apply_building_tags(b->model.get());
    m.at<uint8_t>(0x81f298) = 1; // g_Colony_ShadowMapDirty
    Scene::force_on(b, 0x10000000);
}

void Colony::apply_building_tags(Model* model)
{
    // the building model's tagged parts, in each level of detail: "_A_" half seen
    // (0.6, 8 on), "_B_" the background's texture (0xc000 on), "_C_" both, "+r" cast
    // shadows only with the shadow map
    const bool shadows = game_.mem.at<uint8_t>(0x7f8aa9) && game_.mem.at<uint8_t>(0x6ea190);
    for (Model* lod = model; lod; lod = Scene::next_level(lod)) {
        for (int i = Scene::next_sub_object(lod, "_A_", 0); i != -1; i = Scene::next_sub_object(lod, "_A_", i + 1)) {
            Scene::set_transparency(Handle{lod, i}, 0.6f);
            Scene::force_on(Handle{lod, i}, 8);
        }
        for (int i = Scene::next_sub_object(lod, "_B_", 0); i != -1; i = Scene::next_sub_object(lod, "_B_", i + 1)) {
            Scene::set_texture(Handle{lod, i}, bg_texture_);
            Scene::force_on(Handle{lod, i}, 0xc000);
        }
        for (int i = Scene::next_sub_object(lod, "_C_", 0); i != -1; i = Scene::next_sub_object(lod, "_C_", i + 1)) {
            Scene::set_texture(Handle{lod, i}, bg_texture_);
            Scene::force_on(Handle{lod, i}, 0xc000);
            Scene::set_transparency(Handle{lod, i}, 0.6f);
            Scene::force_on(Handle{lod, i}, 8);
        }
        for (int i = Scene::next_sub_object(lod, "+r", 0); i != -1; i = Scene::next_sub_object(lod, "+r", i + 1)) {
            if (!shadows)
                Scene::force_off(Handle{lod, i}, 0x800000);
            else
                Scene::force_on(Handle{lod, i}, 0x800000);
            if (shadows)
                Scene::force_off(Handle{lod, i}, 0x400000);
        }
    }
}

void Colony::update_lakes()
{
    // UpdateColonyVisuals (0x44f7d0), each frame: the lakes' waves. Not on a "v...6"
    // surface (the record's +9 'v' and +0xd '6'). Stream 12 of the random table is
    // set to 0 for the call and put back after, so each vertex draws the same phase
    // every frame: the first layer's vertices go to sin(frames / d + r) / 36 high, the
    // second's cos(frames / d + 2r) / 36, d 60 (120 on surface 4), r GetRandom(12, 0,
    // 10000); each layer's normals are made again (Mesh_RecalcNormals) and its
    // transparency follows the camera's pitch ((pitch / 1.57075 + 1) / 1.5)
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const auto& surf = game_.colony_surfaces.at(static_cast<std::size_t>(m.at<uint8_t>(0x96f543 + static_cast<uint32_t>(cur) * 0x188))).raw;
    if (surf[9] == 'v' && surf[0xd] == '6')
        return;
    uint32_t stream = 0; // g_RandomTable_Stream12, set to 0 (the real one is not touched)
    const auto draw = [&] {
        stream = RandomTable::step(stream);
        return static_cast<int>(((stream >> 16) & 0x7fff) % 10001);
    };
    const float k = m.at<uint8_t>(0x96f542 + static_cast<uint32_t>(cur) * 0x188) == 4 ? 4.0f : 2.0f;
    const float d = static_cast<float>(static_cast<double>(k) * 30.0);
    const double frames = m.at<float>(0x830440); // g_GameTime_Frames
    for (int layer = 0; layer < 2; layer++) {
        Handle h = lakes_[layer];
        if (!h || !h.obj().model || !h.obj().model->mesh)
            continue;
        XvMesh& mesh = *h.obj().model->mesh;
        for (XvVertex& v : mesh.v) {
            const int r = layer == 0 ? draw() : draw() * 2;
            const double a = frames / static_cast<double>(d) + static_cast<double>(static_cast<float>(r));
            v.z = static_cast<float>((layer == 0 ? std::sin(a) : std::cos(a)) / 36.0);
        }
        recalc_normals(mesh);
        const double t = static_cast<double>(m.at<float>(0x982d24)) / 1.57075; // g_ColonyCam_Pitch
        Scene::set_transparency(h, static_cast<float>((t + 1.0) / 1.5));
    }
}

void Colony::recalc_normals(XvMesh& mesh)
{
    // Mesh_RecalcNormals (0x4064f0): each face's unit normal is added to its three
    // vertices' sums; a vertex's normal is its sum over its count, made unit, or (1, 0, 0)
    // when no face uses it
    struct Sum {
        float n = 0, x = 0, y = 0, z = 0;
    };
    std::vector<Sum> sums(mesh.v.size());
    for (const XvFace& f : mesh.f) {
        const XvVertex &a = mesh.v[f.a], &b = mesh.v[f.b], &c = mesh.v[f.c];
        float nx = static_cast<float>(static_cast<double>(b.z - a.z) * (c.y - a.y) - static_cast<double>(c.z - a.z) * (b.y - a.y));
        float ny = static_cast<float>(static_cast<double>(b.x - a.x) * (c.z - a.z) - static_cast<double>(c.x - a.x) * (b.z - a.z));
        float nz = static_cast<float>(-(static_cast<double>(c.x - a.x) * (b.y - a.y) - static_cast<double>(b.x - a.x) * (c.y - a.y)));
        const float len = static_cast<float>(std::sqrt(static_cast<double>(nx * nx + ny * ny + nz * nz)));
        if (len == 0.0f) {
            nx = ny = nz = 0.0f;
        } else {
            nx /= len, ny /= len, nz /= len;
        }
        for (const uint16_t i : {f.a, f.b, f.c}) {
            Sum& s = sums[i];
            s.x += nx, s.y += ny, s.z += nz;
            s.n += 1.0f;
        }
    }
    for (std::size_t i = 0; i < mesh.v.size(); i++) {
        Sum& s = sums[i];
        XvVertex& v = mesh.v[i];
        if (s.n == 0.0f) {
            v.nx = 1.0f, v.ny = 0.0f, v.nz = 0.0f;
            continue;
        }
        s.x /= s.n, s.y /= s.n, s.z /= s.n;
        const float len = static_cast<float>(std::sqrt(static_cast<double>(s.z * s.z + s.y * s.y + s.x * s.x))); // VectorNormalize
        if (len != 0.0f)
            s.x /= len, s.y /= len, s.z /= len;
        v.nx = s.x, v.ny = s.y, v.nz = s.z;
    }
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
    init_block_grids();
    load_planet_weather();
    I(0x8304c0)++; // g_SceneInitializationCounter
    assets_.vector_folder = "vector\\colony\\";
    assets_.texture_folder = "textures\\colony\\";
    assets_.clear_texture_cache();
    scene_.reset();
    roads_.clear(); // (the old pieces went with the scene)
    lakes_[0] = lakes_[1] = Handle{}; // g_ColonyLake_Layer1Verts, ..2Verts = 0
    unit_models_.clear(); // InitializeModelCache
    assets_.texture_folder = "textures\\design\\screen\\";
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
    world_ambient_light_ = scene_.add_light(world_root_, 0, 0x969696, nullptr); // g_ColonyLight_WorldAmbient
    scene_.add_light(panel_root_, 0, 0x404040, nullptr); // g_ColonyLight_PanelAmbient
    {
        // the lightning's light (g_Colony_LightningLight): black until a flash
        const float v[3] = {1, 1, 0};
        lightning_light_ = scene_.add_light(world_root_, 1, 0, v);
        // SetLightState(.., 1): the port's lights have no state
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
    background_light_ = scene_.add_light(background_, 0, 0, nullptr); // g_ColonyLight_BackgroundAmbient (black)
    {
        const float v[3] = {10, 10, -10};
        sun_light_ = scene_.add_light(world_root_, 1, 0xffffff, v); // g_ColonyLight_Sun_OrWinnerKnown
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
    // ("tavak") see-through; Mesh_GetVertices keeps the two layers of the last lake
    // found for the waves (g_ColonyLake_Layer1, ..2)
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
                    if (s.obj().model && s.obj().model->mesh)
                        lakes_[k] = s;
                }
            } else {
                const float k = h->scale[8] / 0.5f;
                h->scale[8] = 0.5f;
                for (int j = 0; j < 2; j++) {
                    Handle s = Scene::sub_object(h, j);
                    if (!s)
                        continue;
                    Scene::set_transparency(s, 0.4f);
                    if (s.obj().model && s.obj().model->mesh)
                        lakes_[j] = s;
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
    // them each frame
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
    slot_views_.assign(static_cast<std::size_t>(std::max(used, 0)), SlotView{});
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
        apply_building_tags(model.get());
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
        init_building_effects(slot);
        create_status_markers(slot - 1);
        // ColonyView_AddPowerPlantParticles: not ported (it draws no rand())
        slot_views_[static_cast<std::size_t>(slot - 1)].level = -1; // +0x50
    }
    // SetObjectProperties(g_Colony_SunSpriteObject, the two sets at 0x802a70, 2)
    sun_sprite_->sprite_sets = 0x802a70;
    sun_sprite_->sprite_set_count = 2;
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
    build_roads();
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
    B(0x830420) = 0;          // g_Colony_ObjectsSelected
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
    {
        // ColonyUI_LoadStandModels (0x433120): the scaffolding's ten levels
        // ("allvany1.xvb".. "allvany10.xvb", g_Str_Stand1_XVB 0x6b0ba8, 16 apart)
        for (uint32_t k = 0; k < 10; k++)
            stands_[k] = scene_.load_model(mem_cstr(m, 0x6b0ba8 + k * 0x10, 16));
        blocks_.clear();
        game_.building_finished = [this](int slot) { building_finished(slot); };
        game_.building_added = [this](int slot) { add_building(slot); };
        game_.building_removed = [this](int slot, int type, int x, int y) { remove_building(slot, type, x, y); };
    }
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
    for (auto& b : blocks_)
        if (b)
            Scene::unregister(b->obj);
    blocks_.clear(); // g_Construction_Blocks
    buildings_.clear();
    slot_views_.clear();
    game_.building_finished = nullptr;
    game_.building_added = nullptr;
    game_.building_removed = nullptr;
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
    // the colony speech queue's delays (every 10th): none here
    if (frames % 5 == 0)
        construction_tick();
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
    const bool visible_now = B(0x78923f + pd) != 0;
    // Colony_UpdatePreviewObject: not ported.
    // g_Colony_MouseObject: the first live group (flag 2 clear) whose circle on screen
    // holds the mouse (GrWar_CheckCoordinateCollision), whoever owns it, -1 for none.
    // Turrets not placed yet (+0x18c flag 4) are not left out: their hidden guns keep
    // the place their scene slot was last drawn at (Scene::add_object).
    I(0x824be0) = -1; // g_Colony_MouseObject
    {
        const float mx = static_cast<float>(I(0xa03b7c)), my = static_cast<float>(I(0xa03b78)); // g_LastMouseX / Y
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && !(g->get<uint32_t>(0x188) & 2) && unit_hit(*g, mx, my)) {
                I(0x824be0) = i;
                break;
            }
    }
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
    update_lakes();
    // a network battle on another empire's planet not seen by the player: the groups'
    // selection dropped (but for those with bit 0x40000000)
    if (I(0x99ec70) != 0 && cur == I(0x99ec74) && B(0x96f540 + p188) != static_cast<uint8_t>(player) &&
        !B(0x789205 + pd + static_cast<uint32_t>(player))) {
        I(0x992ccc) = 0; // g_SelectedUnit_Index
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && !(g->get<uint32_t>(0x188) & 0x40000000))
                g->set<uint32_t>(0x188, g->get<uint32_t>(0x188) & 0xfffffff7u);
    }
    // the roads, rebuilt when marked dirty and the planet has no ground war on
    // (g_Planet_GroundWarOn)
    if (B(0x8304e8) && !B(0x96f584 + p188)) {
        build_roads();
        B(0x8304e8) = 0;
    }
    if (B(0x7f8aa9) && B(0x6ea190) && B(0x81f298)) { // the shadows: g_Colony_ShadowMapDirty
        B(0x8304cc) = 0;                             // g_Colony_ShadowMapValid
        B(0x81f298) = 0;
    }
    update_buildings(visible_now);
    {
        // g_Colony_ObjectsSelected: some group selected (bit 8) and not bit 2
        int n = 0;
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && !(g->get<uint32_t>(0x188) & 2) && (g->get<uint32_t>(0x188) & 8))
                n++;
        B(0x830420) = n != 0 ? 1 : 0;
    }
    // GrWar_UpdateSelectionVisuals for each unit (the objects of units the core has
    // removed dropped first, as GrWar_RemoveOneTank does)
    drop_removed_group_objects();
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i))
            update_selection_visuals(*g);
    // GrWar_RenderHUD: not ported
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
    update_lighting();
    // SubObject_Hide on the panel and overlay roots, shown again after HandleGroundWarInput:
    // hidden only while the mouse's world point is found in between; the port keeps them
    weather_update_snow();
    weather_update_rain();
    // Weather_UpdateRain2_Unused (0x444c10): g_Weather_Rain2Count_Unused is never written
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
    // the earthquake (g_Earthquake_PlanetID, _StartedPlanetID, _StartTick) starts to count
    // when the colony screen first shows it
    if (I(0x7f9a54) != I(0x809ac4)) {
        if (I(0x809ac4) == 0)
            I(0x826f48) = I(0x99c550); // g_CurrentTickCount
        I(0x809ac4) = I(0x7f9a54);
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
