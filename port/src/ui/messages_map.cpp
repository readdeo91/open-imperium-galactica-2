// The message's map (messages.cpp of the original): RenderMessageUI (0x4d6db0) builds
// the picture once per block with a map number, MessagesUI_DrawMap (0x4d9350) copies it
// onto the screen each frame and MessagesUI_DrawMapMarkers (0x4d7ec0) blinks the
// marked planets and fleets over it.
#include "ui/messages.h"

#include "core/colonies.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/memory.h"
#include "core/starmap_sim.h"
#include "ui/assets.h"
#include "ui/bmp.h"
#include "ui/draw2d.h"
#include "ui/text.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

constexpr uint32_t kMapX = 0x6def64;      // g_MessagesUI_MapX (screen pixels)
constexpr uint32_t kMapY = 0x6def68;      // g_MessagesUI_MapY
constexpr uint32_t kMapW = 0x6def6c;      // g_MessagesUI_MapWidth
constexpr uint32_t kMapH = 0x6def70;      // g_MessagesUI_MapHeight
constexpr uint32_t kMapId = 0x9e30dc;     // g_MsgBlock_MapId
constexpr uint32_t kFrameCounter = 0x9fb3cc; // g_MessageUI_FrameCounter
constexpr uint32_t kBitmap = 0x9fb3ec;    // g_MessageUI_BackgroundBitmap (the port keeps 1: made)
constexpr uint32_t kIntensity = 0x6ca1f0; // g_ColorIntensityMultiplier
constexpr uint32_t kPulse300 = 0x99314c;  // g_UI_Pulse300
constexpr uint32_t kPalette = 0x6bb364;   // g_EntityColorPalette: COLORREF (red in the low byte) per owner
constexpr uint32_t kPlanetShape = 0x6e0590; // g_MapDot_PlanetShape: 4x4 ints, by column
constexpr uint32_t kFleetShape = 0x6e05d0;  // g_MapDot_FleetShape: 3x3 ints, by column
constexpr uint32_t kRangeByLevel = 0x96f290; // g_Empire_RadarRangeByLevel: float [e*8 + level]
constexpr uint32_t kCheat = 0x99c68c;     // g_CheatMode
constexpr uint32_t kRadarFleet = 0xba13c0; // g_Story_RadarFleet
constexpr uint32_t kSeer = 0xba3400;      // g_Story_SeerShowsAllFleets
constexpr uint32_t kFleetCount = 0x993a58; // g_FleetCount

// __ftol of an x87 value: toward zero (long double is the x87 format here)
int ftol(long double v) { return static_cast<int>(static_cast<int64_t>(v)); }

int32_t imul(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

// the starmap's (x, y) on the map: x mirrored, 600 units across (the fild of the
// size is stored as a float first)
int map_x(float x, int w) { return ftol((300.0L - x) * static_cast<float>(w) / 600.0L); }
int map_y(float y, int h) { return ftol((y + 300.0L) * static_cast<float>(h) / 600.0L); }

struct MarkerEntry {
    int fleet; // 0: Story_ResolvePlanet into the planets' list; 1: Story_ResolveFleet into the fleets'
    int slot;
    int id;
};
struct MarkerCase {
    int map;
    std::vector<MarkerEntry> entries;
};

// Message_GetMapMarkers (0x63b7c6)'s switch, every case
const std::vector<MarkerCase>& marker_cases()
{
    static const std::vector<MarkerCase> t = {
        {0x3d, {{0, 0, 0x3d}}},
        {0xc9, {{0, 0, 0xc9}}},
        {0x3f3, {{0, 0, 0x3f3}}},
        {0x3fb, {{0, 0, 0x3f4}}},
        {0x4d9, {{1, 0, 0x4da}}},
        {0x501, {{0, 0, 0x501}}},
        {0x50b, {{0, 0, 0x50b}}},
        {0x51f, {{0, 0, 0x51f}, {0, 1, 0x520}}},
        {0x529, {{0, 0, 0x529}}},
        {0x533, {{0, 0, 0x533}}},
        {0x53d, {{0, 0, 0x53d}}},
        {0x547, {{0, 0, 0x547}}},
        {0x548, {{0, 0, 0x548}}},
        {0x551, {{0, 0, 0x551}}},
        {0x55b, {{0, 0, 0x55b}}},
        {0x565, {{0, 0, 0x565}}},
        {0x570, {{0, 0, 0x56f}}},
        {0x571, {{0, 0, 0x56f}}},
        {0x575, {{0, 0, 0x56f}}},
        {0x576, {{0, 0, 0x56f}}},
        {0x577, {{0, 0, 0x56f}}},
        {0x5a1, {{0, 0, 0x5a1}}},
        {0x5ab, {{0, 0, 0x5ab}}},
        {0x5ac, {{0, 0, 0x5ab}}},
        {0x5bf, {{0, 0, 0x5bf}}},
        {0x5c7, {{0, 0, 0x5c7}}},
        {0x5dd, {{0, 0, 0x5dd}}},
        {0x5e7, {{0, 0, 0x5e7}}},
        {0x5f1, {{0, 0, 0x5f1}}},
        {0x5fb, {{0, 0, 0x5fb}}},
        {0x605, {{0, 0, 0x605}}},
        {0x608, {{0, 0, 0x605}}},
        {0x60f, {{0, 0, 0x60f}}},
        {0x610, {{0, 0, 0x60f}}},
        {0x619, {{0, 0, 0x619}}},
        {0x637, {{0, 0, 0x637}}},
        {0x64b, {{0, 0, 0x64b}}},
        {0x669, {{0, 0, 0x669}}},
        {0x673, {{0, 0, 0x673}}},
        {0x67d, {{0, 0, 0x67d}}},
        {0x688, {{0, 0, 0x687}}},
        {0x6cd, {{0, 0, 0x6cd}}},
        {0x6db, {{0, 0, 0x6d7}}},
        {0x906, {{0, 0, 0x906}}},
        {0x91a, {{0, 0, 0x91a}, {0, 1, 0x91b}, {0, 2, 0x91c}}},
        {0x938, {{0, 0, 0x938}}},
        {0xc30, {{0, 0, 0xc31}}},
        {0xc31, {{0, 0, 0xc31}}},
        {0xc3a, {{0, 0, 0xc3a}}},
        {0xc44, {{0, 0, 0xc44}}},
        {0xc45, {{0, 0, 0xc44}}},
        {0xc58, {{0, 0, 0xc59}}},
        {0xc59, {{0, 0, 0xc59}}},
        {0x1f86, {{0, 0, 0x1f86}}},
        {0x2199, {{0, 0, 0x2198}, {0, 1, 0x2199}, {0, 2, 0x219a}}},
    };
    return t;
}

// Story_ResolveFleet (story.c 1379) for an id > 0: the fleet whose +0x16 is the id and
// whose owner is not 0xff; 0 when none (the original logs "fSearch %d failed")
int resolve_fleet(Game& game, int id)
{
    const int n = game.mem.at<int32_t>(kFleetCount);
    int f = 1;
    for (; f <= n; f++) {
        const uint8_t* r = game.fleet(f);
        int16_t sid;
        std::memcpy(&sid, r + 0x16, 2);
        if (sid == id && r[0x15] != 0xff)
            break;
    }
    return f > n ? 0 : f;
}

void get_map_markers(Game& game, int map, int planets[5], int fleets[5])
{
    for (int i = 0; i < 5; i++)
        planets[i] = fleets[i] = 0;
    for (const MarkerCase& c : marker_cases()) {
        if (c.map != map)
            continue;
        for (const MarkerEntry& e : c.entries) {
            if (e.fleet)
                fleets[e.slot] = resolve_fleet(game, e.id);
            else
                planets[e.slot] = story_resolve_planet(game, e.id, 0);
        }
    }
}

bool listed(const int list[5], int v)
{
    for (int i = 0; i < 5; i++)
        if (list[i] == v)
            return true;
    return false;
}

} // namespace

void Messages::debug_show_map(int map)
{
    game_.mem.at<int32_t>(kMapId) = map;
    render_map(map);
}

void Messages::render_map(int map)
{
    // RenderMessageUI (0x4d6db0)
    Memory& m = game_.mem;
    m.at<int32_t>(kFrameCounter)++;
    const int w = m.at<int32_t>(kMapW), h = m.at<int32_t>(kMapH);
    const std::string file = mem_cstr(m, 0x6e1160, 0x20); // "screen\\mesmap.bmp"
    auto bmp = decode_bmp(assets_.read(file));
    if (!bmp)
        throw std::runtime_error("RenderMessageUI: " + file + " (the original asserts)");
    // a black bitmap of the map's size, the picture stretched onto it (StretchBlt,
    // SRCCOPY, the DC's default stretch mode)
    Image& im = map_image_;
    im.w = w;
    im.h = h;
    im.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint8_t* s = bmp->px(x * bmp->w / w, y * bmp->h / h);
            uint8_t* d = im.px(x, y);
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
            d[3] = 255;
        }
    int marked_planets[5], marked_fleets[5];
    get_map_markers(game_, map, marked_planets, marked_fleets);
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<uint8_t> add(n * 3, 0); // per pixel red, green, blue added at the end
    std::vector<int8_t> cover(n, 0);    // how many radar circles cover the pixel
    radar_update_empire_ranges(game_);
    const int player = g::Player_EmpireID(m);
    const int fleet_count = m.at<int32_t>(kFleetCount);
    const int maxp = g::MaxPlanets_Global(m);
    // the fleets' records (g_Fleets, 0x80 bytes, from 1) are the port's game.fleets
    auto fb = [&](int f, uint32_t off) { return game_.fleet(f)[off]; };
    auto ff = [&](int f, uint32_t off) {
        float v;
        std::memcpy(&v, game_.fleet(f) + off, 4);
        return v;
    };
    auto fleet_radar_shown = [&](int f) {
        return ((fb(f, 0x15) == player && (fb(f, 0x52) & 0x20) == 0) ||
                (m.at<int32_t>(kRadarFleet) == f && (fb(f, 0x18) & 1) == 0)) &&
               0.0f < ff(f, 0x7c);
    };
    auto own_known = [&](int p) { return g::Planet_Owner(m, p) == player && g::Planet_Knowledge(m, p, player) > 0; };
    auto planet_range = [&](int p) {
        const uint8_t level = m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x6e);
        return ftol(m.at<float>(kRangeByLevel + static_cast<uint32_t>(level + player * 8) * 4));
    };
    // a filled radar ellipse: blue 0x2f for a fleet, red 0x2f (and blue cleared) for a planet
    auto fill = [&](int cx, int cy, int r, bool planet) {
        const int rx = imul(r, w) / 600, ry = imul(r, h) / 600;
        const int x0 = cx - rx < 0 ? 0 : cx - rx, y0 = cy - ry < 0 ? 0 : cy - ry;
        const int x1 = rx + cx <= w ? rx + cx : w, y1 = cy + ry <= h ? cy + ry : h;
        const int32_t lim = imul(imul(ry, rx), imul(ry, rx));
        for (int x = x0; x < x1; x++)
            for (int y = y0; y < y1; y++) {
                const int32_t a = imul(cy - y, rx), b = imul(cx - x, ry);
                if (imul(a, a) + imul(b, b) < lim) {
                    const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
                    if (planet) {
                        add[i * 3] = 0x2f;
                        add[i * 3 + 2] = 0;
                    } else {
                        add[i * 3 + 2] = 0x2f;
                    }
                    cover[i]++;
                }
            }
    };
    // the ring: points round the edge set to 0x78 in channel chan where at most one circle covers
    auto ring = [&](int cx, int cy, int r, int points, int chan) {
        const double rx = imul(r, w) / 600 - 1, ry = imul(r, h) / 600 - 1;
        for (int i = 0; i < points; i++) {
            const float fi = static_cast<float>(i);
            const double a = static_cast<double>((static_cast<long double>(fi) / points + static_cast<long double>(fi) / points) * 3.1415L);
            const int x = ftol(static_cast<long double>(std::cos(a)) * rx + cx + 0.5L);
            const int y = ftol(static_cast<long double>(std::sin(a)) * ry + cy + 0.5L);
            if (x < 0 || y < 0 || x >= w || y >= h)
                continue;
            const std::size_t k = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (cover[k] <= 1)
                add[k * 3 + static_cast<std::size_t>(chan)] = 0x78;
        }
    };
    for (int f = 1; f <= fleet_count; f++)
        if (fleet_radar_shown(f))
            fill(map_x(ff(f, 0x30), w), map_y(ff(f, 0x34), h), ftol(ff(f, 0x7c)), false);
    for (int p = 1; p <= maxp; p++)
        if (own_known(p))
            fill(map_x(g::Planet_X(m, p), w), map_y(g::Planet_Y(m, p), h), planet_range(p), true);
    for (int p = 1; p <= maxp; p++)
        if (own_known(p))
            ring(map_x(g::Planet_X(m, p), w), map_y(g::Planet_Y(m, p), h), planet_range(p), 12, 0);
    for (int f = 1; f <= fleet_count; f++)
        if (fleet_radar_shown(f))
            ring(map_x(ff(f, 0x30), w), map_y(ff(f, 0x34), h), ftol(ff(f, 0x7c)), 8, 2);
    // FinalizeScreenRender: the colours added, saturating
    for (std::size_t i = 0; i < n; i++)
        for (int c = 0; c < 3; c++) {
            const int v = im.rgba[i * 4 + static_cast<std::size_t>(c)] + add[i * 3 + static_cast<std::size_t>(c)];
            im.rgba[i * 4 + static_cast<std::size_t>(c)] = static_cast<uint8_t>(v > 255 ? 255 : v);
        }
    // DrawColoredPixel: the owner's colour (half of it where the shape has 1) scaled by
    // g_ColorIntensityMultiplier, added, saturating
    const int mult = m.at<int32_t>(kIntensity);
    auto dots = [&](int cx, int cy, int size, uint32_t shape, uint8_t owner) {
        const uint32_t c = m.at<uint32_t>(kPalette + static_cast<uint32_t>(owner) * 4);
        const int half = size / 2;
        for (int i = 0; i < size; i++)
            for (int j = 0; j < size; j++) {
                const int s = m.at<int32_t>(shape + static_cast<uint32_t>(i * size + j) * 4);
                if (s == 0)
                    continue;
                const uint32_t cc = s == 1 ? (static_cast<uint32_t>(static_cast<int32_t>(c) >> 1) & 0x7f7f7f) : c;
                const int x = cx - half + i, y = cy - half + j;
                if (x < 0 || y < 0 || x >= w || y >= h)
                    continue;
                uint8_t* d = im.px(x, y);
                const uint8_t add_rgb[3] = {static_cast<uint8_t>(static_cast<int>((cc & 0xff) * static_cast<uint32_t>(mult)) / 100),
                                            static_cast<uint8_t>(static_cast<int>((cc >> 8 & 0xff) * static_cast<uint32_t>(mult)) / 100),
                                            static_cast<uint8_t>(static_cast<int>((cc >> 16 & 0xff) * static_cast<uint32_t>(mult)) / 100)};
                for (int k = 0; k < 3; k++) {
                    const int v = d[k] + add_rgb[k];
                    d[k] = static_cast<uint8_t>(v > 255 ? 255 : v);
                }
            }
    };
    const bool cheat = m.at<uint8_t>(kCheat) != 0;
    for (int p = 1; p <= maxp; p++) {
        if (listed(marked_planets, p))
            continue;
        if (g::Planet_Knowledge(m, p, player) > 0 || cheat)
            dots(map_x(g::Planet_X(m, p), w), map_y(g::Planet_Y(m, p), h), 4, kPlanetShape, g::Planet_Owner(m, p));
    }
    for (int f = 1; f <= fleet_count; f++) {
        const uint8_t owner = fb(f, 0x15);
        if (owner == 0xff || owner == 0 || listed(marked_fleets, f))
            continue;
        if ((fb(f, static_cast<uint32_t>(0x19 + player)) != 0 && (fb(f, 0x18) & 1) == 0) || (fb(f, 0x53) & 1) != 0 ||
            m.at<int32_t>(kSeer) != 0 || cheat)
            dots(map_x(ff(f, 0x30), w), map_y(ff(f, 0x34), h), 3, kFleetShape, owner);
    }
    m.at<uint32_t>(kBitmap) = 1;
    map_dirty_ = true;
}

void Messages::draw_map()
{
    // MessagesUI_DrawMap (0x4d9350): with the cheats, the map's numbers; the map
    // (DDCopyBitmapAt: a BitBlt of the bitmap at its size) and its markers
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kCheat)) {
        text_.draw(std::to_string(m.at<int32_t>(kMapId)).c_str(), 10, 0xf, 5, 2, 0, 2);
        text_.draw(std::to_string(m.at<int32_t>(kFrameCounter)).c_str(), 10, 0x19, 5, 2, 0, 7);
        text_.draw(std::to_string(m.at<int32_t>(0x9fb3d0)).c_str(), 10, 0x23, 5, 2, 0, 6); // g_MsgBlock_ParseCount
    }
    if (m.at<int32_t>(kMapId) == 0 || m.at<uint32_t>(kBitmap) == 0)
        return;
    Device& dev = draw_.device();
    if (map_dirty_) {
        dev.destroy_texture(map_texture_);
        map_texture_ = dev.create_texture(map_image_);
        map_dirty_ = false;
    }
    const float x0 = static_cast<float>(m.at<int32_t>(kMapX)), y0 = static_cast<float>(m.at<int32_t>(kMapY));
    const float x1 = x0 + static_cast<float>(map_image_.w), y1 = y0 + static_cast<float>(map_image_.h);
    TLVertex v[6];
    const float xs[6] = {x0, x1, x1, x0, x1, x0}, ys[6] = {y0, y0, y1, y0, y1, y1};
    const float us[6] = {0, 1, 1, 0, 1, 0}, vs[6] = {0, 0, 1, 0, 1, 1};
    for (int i = 0; i < 6; i++) {
        v[i].x = xs[i];
        v[i].y = ys[i];
        v[i].z = 0;
        v[i].rhw = 1;
        v[i].u = us[i];
        v[i].v = vs[i];
    }
    RenderState rs;
    rs.z_enable = false;
    rs.z_write = false;
    rs.linear = false;
    rs.clamp = true;
    dev.draw(rs, &map_texture_, v, 6);
    draw_map_markers(m.at<int32_t>(kMapId));
}

void Messages::draw_map_markers(int map)
{
    // MessagesUI_DrawMapMarkers (0x4d7ec0): the marked planets and fleets, at the
    // pulse's strength, with DrawPixel (DrawDot, additive). DrawDot takes 640x480
    // units, but the places given are the map's screen pixels: above 640x480 the
    // markers land further right and down than the map (the original's, kept).
    Memory& m = game_.mem;
    int planets[5], fleets[5];
    get_map_markers(game_, map, planets, fleets);
    const int w = m.at<int32_t>(kMapW), h = m.at<int32_t>(kMapH);
    const int mx = m.at<int32_t>(kMapX), my = m.at<int32_t>(kMapY);
    const int pulse = m.at<int32_t>(kPulse300);
    m.at<int32_t>(kIntensity) = pulse;
    auto dots = [&](int cx, int cy, int size, uint32_t shape, uint8_t owner) {
        const uint32_t c = m.at<uint32_t>(kPalette + static_cast<uint32_t>(owner) * 4);
        const int half = size / 2;
        for (int i = 0; i < size; i++)
            for (int j = 0; j < size; j++) {
                const int s = m.at<int32_t>(shape + static_cast<uint32_t>(i * size + j) * 4);
                if (s == 0)
                    continue;
                const uint32_t cc = s == 1 ? (static_cast<uint32_t>(static_cast<int32_t>(c) >> 1) & 0x7f7f7f) : c;
                const int x = cx - half + i, y = cy - half + j;
                if (x < 0 || y < 0 || x >= w || y >= h)
                    continue;
                const int k = m.at<int32_t>(kIntensity);
                draw_.dot(mx + x, my + y, static_cast<uint32_t>(static_cast<int>((cc & 0xff) * static_cast<uint32_t>(k)) / 100),
                          static_cast<uint32_t>(static_cast<int>((cc >> 8 & 0xff) * static_cast<uint32_t>(k)) / 100),
                          static_cast<uint32_t>(static_cast<int>((cc >> 16 & 0xff) * static_cast<uint32_t>(k)) / 100), true);
            }
    };
    for (int i = 0; i < 5; i++)
        if (planets[i] != 0)
            dots(map_x(g::Planet_X(m, planets[i]), w), map_y(g::Planet_Y(m, planets[i]), h), 4, kPlanetShape,
                 g::Planet_Owner(m, planets[i]));
    for (int i = 0; i < 5; i++)
        if (fleets[i] != 0) {
            const uint8_t* f = game_.fleet(fleets[i]);
            float x, y;
            std::memcpy(&x, f + 0x30, 4);
            std::memcpy(&y, f + 0x34, 4);
            dots(map_x(x, w), map_y(y, h), 3, kFleetShape, f[0x15]);
        }
    m.at<int32_t>(kIntensity) = 100;
}

} // namespace ig2::ui
