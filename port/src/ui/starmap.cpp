#include "ui/starmap.h"
#include "ui/uibox.h"

#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/textedit.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/ai_daily.h"
#include "core/fleets.h"
#include "core/designs.h"
#include "core/notify.h"
#include "core/starmap_sim.h"
#include "core/story.h"
#include "core/trade.h"
#include "core/tutorial.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
#include <tuple>
#include <utility>

namespace ig2::ui {

namespace {

// globals of the starmap screen (addresses in the original)
constexpr uint32_t kStarmapSprites = 0xaeccb0;      // g_Starmap_Sprites0..10: 11 sprite set records
constexpr uint32_t kPlanetSprites = 0xb80b78;       // g_Starmap_PlanetSprites0..7: 8 records
constexpr uint32_t kPlanetSpritePoints = 0xb58a88;  // g_Starmap_PlanetSpritePoints: 200 points a set
constexpr uint32_t kStarPoints = 0xb18f10;          // g_Starmap_Sprites0Points (2,500)
constexpr uint32_t kSprites2Points = 0xad9258;
constexpr uint32_t kSprites3Points = 0xad5bf8;
constexpr uint32_t kSprites6Points = 0xaed508;
constexpr uint32_t kSprites8Points = 0xb79c18;
constexpr uint32_t kSprites9Points = 0xb77ce8;
constexpr uint32_t kSprites10Points = 0xb10518;
constexpr uint32_t kPlanetSpriteIndex = 0xb49cb8;   // int per planet object
constexpr uint32_t kPlanetSpriteSize = 0xad5570;    // float per planet object
constexpr uint32_t kPlanetObjX = 0xad42a4;          // float per planet object (0)
constexpr uint32_t kOrbitTable = 0xaebb44;          // g_PlanetOrbit_Table: 0x14 a planet
constexpr uint32_t kPlanets = 0x96f520;             // planet records (0x188 bytes), planet 1 at +0x188
constexpr uint32_t kStarmapSpriteTable = 0x70b450;  // g_StarmapUI_SpriteTable
constexpr uint32_t kStarmapPanels = 0xaecf18;       // g_StarmapUI_Panels
constexpr uint32_t kFleetPanels = 0xb80158;         // g_FleetPanel_Panels

// one sprite set record's fields
uint32_t& set_points(Memory& m, uint32_t rec) { return m.at<uint32_t>(rec); }
uint32_t& set_texture(Memory& m, uint32_t rec) { return m.at<uint32_t>(rec + 4); }
uint8_t& set_skip(Memory& m, uint32_t rec) { return m.at<uint8_t>(rec + 0xc); }
int32_t& set_count(Memory& m, uint32_t rec) { return m.at<int32_t>(rec + 0x10); }
float& set_size(Memory& m, uint32_t rec) { return m.at<float>(rec + 0x14); }

uint32_t planet(int p) { return kPlanets + static_cast<uint32_t>(p) * 0x188; }

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the surface type's model / sprite set: (surface - 1) % 8 as the original's signed
// remainder (a surface of 0, asserted against, gives -1)
int surface_set(int surface) { return (surface - 1) % 8; }

} // namespace

// ---------------------------------------------------------------------------------
// Starmap_GenerateStarsAndClouds (0x5a13f0): once a game (g_Starmap_BackgroundGenerated)
// the stars of set 0 and the clouds of sets 8, 9 and 10, drawn from the C runtime's
// rand() after srand(1). The simulation's later rand() calls see the state this
// leaves, as in the original.
//
// Points (0x4c bytes): +0 x, +4 y, +8 z, +0xc colour, +0x14 size, +0x48 the colour to
// return to. The loops write past their sets as the original does:
//   stars 0..1749 the spiral arms, then 1500..2499 a disc (overwriting arms 1500..1749),
//   1750..2499 a thick disc, 1950..2499 a far shell; the colour's alpha is 0 (stars
//   show once Starmap_TwinkleStars sets it);
//   sets 8 and 9: 105 clouds each (the loops stop at byte 0x1f2c), however many
//   g_Option_FogResolution x 50 the sets count;
//   five lights (Starmap_LightClouds) at arm positions written into set 9's first
//   five points;
//   set 10: 30 groups of 10; the colour to return to (+0x48) is written only for the
//   first 30 points (a group's index, not its points), so the copy at the end of
//   Starmap_Initialize3D leaves points 30..299 black.
void Starmap::generate_stars_and_clouds()
{
    Memory& m = game_.mem;
    uint8_t& generated = m.at<uint8_t>(0xb8224c); // g_Starmap_BackgroundGenerated
    if (generated)
        return;
    generated = 1;
    CrtRand& crt = game_.crt;
    crt.srand(1);
    const double rmax = std::sqrt(180000.0); // sqrt(0x4105f900'00000000)

    // a point of the spiral arms: (z-ish height, x, y)
    struct Arm {
        float h, x, y;
        float dist;
    };
    const auto arm = [&](bool colour_draw, int* colour_rand) {
        float a, b;
        if ((crt.rand() & 1) == 0) {
            a = 1.0f;
            b = 0.0f;
        } else {
            a = 0.0f;
            b = 1.0f;
        }
        const int h = crt.rand();
        const int r1 = crt.rand(), r2 = crt.rand();
        const float x = (static_cast<float>(r1 % 600 - 300) * a + static_cast<float>(r2 % 50)) - 25.0f;
        const int r3 = crt.rand(), r4 = crt.rand();
        const float y = (static_cast<float>(r3 % 600 - 300) * b + static_cast<float>(r4 % 50)) - 25.0f;
        if (colour_draw)
            *colour_rand = crt.rand();
        const double d2 = static_cast<double>(x * x + y * y);
        const double d = std::sqrt(d2);
        const float r100 = static_cast<float>(d / 100.0);
        const int span = ftol(static_cast<double>(r100) * 100.0f);
        int k = 0;
        if (span >= 1)
            k = crt.rand() % span;
        const float ang = static_cast<float>(((static_cast<double>(k) / 100.0 - static_cast<double>(r100) / 2.0) / 2.5) + r100);
        const double c = std::cos(static_cast<double>(ang)), s = std::sin(static_cast<double>(ang));
        Arm p;
        p.h = static_cast<float>(((1.0 - d / rmax) + 0.3) * static_cast<double>(h % 30 - 15));
        p.x = static_cast<float>(c * x - s * y);
        p.y = static_cast<float>(s * x + c * y);
        p.dist = static_cast<float>(d);
        return p;
    };
    const auto put = [&](uint32_t base, int i, float x, float y, float z) {
        const uint32_t p = base + static_cast<uint32_t>(i) * 0x4c;
        m.at<float>(p) = x;
        m.at<float>(p + 4) = y;
        m.at<float>(p + 8) = z;
        return p;
    };
    const auto grey = [](int v) { return static_cast<uint32_t>((v << 8 | v) << 8 | v); };
    const uint32_t stars = set_points(m, kStarmapSprites);

    for (int i = 0; i < 1750; i++) { // the arms (to 0x20788)
        int c = 0;
        const Arm a = arm(true, &c);
        const uint32_t p = put(stars, i, a.h, a.x, a.y);
        m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = grey(c % 100);
    }
    for (int i = 1500; i < 2500; i++) { // a disc (0x1bd50 to 190,000)
        const int r = crt.rand() % 600 - 300;
        const double ang = static_cast<double>((static_cast<float>(crt.rand() % 400) / 400.0f) * 6.283f);
        const int c = crt.rand();
        const uint32_t p = put(stars, i, 0.0f, static_cast<float>(-(std::sin(ang) * r)), static_cast<float>(std::cos(ang) * r));
        m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = grey(c % 100);
    }
    for (int i = 1750; i < 2500; i++) { // a thick disc (0x20788 to 190,000)
        const int r = crt.rand() % 1800 - 900;
        const int a = crt.rand() % 400;
        const int h = crt.rand();
        const double ang = static_cast<double>((static_cast<float>(a) / 400.0f) * 6.283f);
        const int c = crt.rand();
        const uint32_t p = put(stars, i, static_cast<float>(h % 600 - 300), static_cast<float>(-(std::sin(ang) * r)),
                               static_cast<float>(std::cos(ang) * r));
        m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = grey(c % 100);
    }
    for (int i = 1950; i < 2500; i++) { // a far shell (0x251c0 to 190,000)
        float v[3];
        v[0] = static_cast<float>(crt.rand() % 100 - 50);
        v[1] = static_cast<float>(crt.rand() % 100 - 50);
        v[2] = static_cast<float>(crt.rand() % 100 - 50);
        // VectorNormalize
        const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (len > 0)
            for (float& e : v)
                e /= len;
        const float r = static_cast<float>(crt.rand() % 500 + 900);
        const int c = crt.rand();
        const uint32_t p = put(stars, i, r * v[0], r * v[1], r * v[2]);
        m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = grey(c % 100);
    }
    // the clouds of sets 8 and 9
    for (const auto& [rec, size_mod, size_add] : {std::tuple{kStarmapSprites + 8 * 0x38, 6, 5}, std::tuple{kStarmapSprites + 9 * 0x38, 20, 12}}) {
        const uint32_t pts = set_points(m, rec);
        for (int i = 0; i < 105; i++) { // to byte 0x1f2c
            int extra = 0;
            const Arm a = arm(true, &extra);
            const uint32_t p = put(pts, i, a.h, a.x, a.y);
            m.at<float>(p + 0x14) = static_cast<float>(crt.rand() % size_mod + size_add);
            const int g = crt.rand(), r = crt.rand(), b = crt.rand();
            // green from the first draw, blue from the third, red from the second plus
            // the arm's extra draw
            const uint32_t col = static_cast<uint32_t>((g % 50 + 50) * 0x100) |
                                 static_cast<uint32_t>(r % 100 + extra % 50 + 0x69) |
                                 static_cast<uint32_t>((b % 50 + 50) * 0x10000) | 0xc8000000u;
            m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = col;
        }
    }
    // five lights, at arm points written into set 9's first five points
    {
        const uint32_t pts = set_points(m, kStarmapSprites + 9 * 0x38);
        for (int i = 0; i < 5; i++) { // to byte 0x17c
            const Arm a = arm(false, nullptr);
            put(pts, i, a.h, a.x, a.y);
            const int b = crt.rand() % 50; // the arguments are evaluated last first
            const int g = crt.rand() % 50;
            const int r = crt.rand() % 50;
            light_clouds(a.h, a.x, a.y, 25.0f, r, g, b);
        }
    }
    // set 10: 30 groups of 10 cloud puffs
    {
        const uint32_t pts = set_points(m, kStarmapSprites + 10 * 0x38);
        int i = 0;
        for (int grp = 0; grp < 30; grp++) {
            const int gx = crt.rand() % 900 - 450;
            const int gy = crt.rand() % 900 - 450;
            float gz = static_cast<float>(crt.rand() % 300) * 1.5f;
            if ((crt.rand() & 1) != 0)
                gz = -gz;
            const int cg = crt.rand(), cr = crt.rand();
            const int cb = crt.rand() % 100 + 50;
            for (int k = 0; k < 10; k++, i++) {
                const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
                m.at<float>(p) = (static_cast<float>(crt.rand() % 100) + static_cast<float>(gx) * 1.5f) - 50.0f;
                m.at<float>(p + 4) = (static_cast<float>(crt.rand() % 100) + static_cast<float>(gy) * 1.5f) - 50.0f;
                m.at<float>(p + 8) = (static_cast<float>(crt.rand() % 100) + gz) - 50.0f;
                m.at<float>(p + 0x14) = static_cast<float>(crt.rand() % 25 + 25);
                const int a = crt.rand(), b = crt.rand(), c = crt.rand();
                m.at<uint32_t>(p + 0xc) = static_cast<uint32_t>((a % 50 + cr % 100 + 50) * 0x100) |
                                          static_cast<uint32_t>((b % 50 + cg % 100 + 50) * 0x10000) |
                                          static_cast<uint32_t>(c % 50 + cb) | 0xc8000000u;
                // the bug: +0x48 of point `grp` (not of this point) takes point grp's colour
                const uint32_t q = pts + static_cast<uint32_t>(grp) * 0x4c;
                m.at<uint32_t>(q + 0x48) = m.at<uint32_t>(q + 0xc);
            }
        }
    }
}

// Starmap_LightClouds (0x5a0e40)(x, y, z, power, r, g, b): each of the 105 clouds of
// sets 8 and 9 gains f x (r, g, b), f = (1 - distance / sqrt(720900))^power, on its
// colour (each channel capped at 255, not floored: a far cloud's negative f can carry
// into the bits above), alpha 0xc8.
void Starmap::light_clouds(float x, float y, float z, float power, int r, int g, int b)
{
    Memory& m = game_.mem;
    for (uint32_t rec : {kStarmapSprites + 8 * 0x38, kStarmapSprites + 9 * 0x38}) {
        const uint32_t pts = set_points(m, rec);
        for (int i = 0; i < 105; i++) {
            const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
            const float dz = z - m.at<float>(p + 8), dy = y - m.at<float>(p + 4), dx = x - m.at<float>(p);
            const float d = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
            const float f = static_cast<float>(std::pow(1.0 - static_cast<double>(d) / std::sqrt(720900.0), static_cast<double>(power)));
            const uint32_t old = m.at<uint32_t>(p + 0xc);
            int cr = ftol(static_cast<double>(static_cast<float>(r) * f + static_cast<float>((old >> 16) & 0xff)));
            int cg = ftol(static_cast<double>(static_cast<float>(g) * f + static_cast<float>((old >> 8) & 0xff)));
            int cb = ftol(static_cast<double>(static_cast<float>(b) * f + static_cast<float>(old & 0xff)));
            if (cr > 0xff)
                cr = 0xff;
            if (cg > 0xff)
                cg = 0xff;
            if (cb > 0xff)
                cb = 0xff;
            const uint32_t col = ((static_cast<uint32_t>(cr) | 0xffffc800u) << 8 | static_cast<uint32_t>(cg)) << 8 | static_cast<uint32_t>(cb);
            m.at<uint32_t>(p + 0xc) = col;
            m.at<uint32_t>(p + 0x48) = col;
        }
    }
}

// Starmap_PulsePlanetSprites (0x5a8670), each frame: a planet the player knows (or
// with the cheat) has its sprite sized (sin(g_Starmap_AnimClock / 4 / 13 + i) / 2.5
// + its size) x g_Starmap_GlobalScale; every planet's sprite goes white (+0xc and
// the colour to return to, +0x48).
void Starmap::pulse_planet_sprites()
{
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const float gs = m.at<float>(0xb776a4);
    for (int i = 0; i < m.at<int32_t>(0x6d2cf4); i++) { // g_MaxPlanets_Global
        const uint32_t P = planet(i + 1);
        const int k = surface_set(m.at<uint8_t>(P + 0x22));
        if (k < 0)
            continue; // (the original reads the record before the first set)
        const int idx = m.at<int32_t>(kPlanetSpriteIndex + static_cast<uint32_t>(i) * 4);
        const uint32_t pt = set_points(m, kPlanetSprites + static_cast<uint32_t>(k) * 0x38) + static_cast<uint32_t>(idx) * 0x4c;
        if (m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || m.at<uint8_t>(0x99c68c)) {
            const long double a = static_cast<long double>(m.at<float>(0xb821f8)) / 4.0L / 13.0L + static_cast<long double>(i);
            const long double v = static_cast<long double>(std::sin(static_cast<double>(a))) / 2.5L;
            m.at<float>(pt + 0x14) = static_cast<float>((v + m.at<float>(kPlanetSpriteSize + static_cast<uint32_t>(i) * 4)) * gs);
        }
        m.at<uint32_t>(pt + 0xc) = 0xffffff;
        m.at<uint32_t>(pt + 0x48) = 0xffffff;
    }
}

// Starmap_DriftClouds (0x5a1190), each tick on the starmap: every 5th tick (of
// g_Starmap_CloudClock) each cloud of sets 8 and 9 drifts a little in x, y, z and
// size, by sines and cosines of the clock over periods that grow with its number.
void Starmap::drift_clouds()
{
    Memory& m = game_.mem;
    const int clock = ++m.at<int32_t>(0xb82250); // g_Starmap_CloudClock
    if (clock % 5 != 0)
        return;
    const int n = m.at<int32_t>(0x70b728); // g_CloudTexture_Count
    const auto wave = [&](bool cosine, int i, double period) {
        const double a = static_cast<double>(static_cast<long double>(clock) / (static_cast<long double>(i) + period) + static_cast<long double>(i));
        return static_cast<long double>(cosine ? std::cos(a) : std::sin(a));
    };
    const auto add = [&](uint32_t p, long double d) { m.at<float>(p) = static_cast<float>(d + m.at<float>(p)); };
    for (int i = 0; i < n; i++) {
        const uint32_t p = m.at<uint32_t>(0xaece70) + static_cast<uint32_t>(i) * 0x4c; // g_Starmap_Sprites8
        add(p, wave(true, i, 319.0) / 40.0L);
        add(p + 4, wave(false, i, 210.0) / 40.0L);
        add(p + 8, wave(false, i, 250.0) / 40.0L);
        add(p + 0x14, wave(true, i, 400.0) / 70.0L);
    }
    for (int i = 0; i < n; i++) {
        const uint32_t p = m.at<uint32_t>(0xaecea8) + static_cast<uint32_t>(i) * 0x4c; // g_Starmap_Sprites9
        add(p, wave(false, i, 279.0) / 9.0L);
        add(p + 4, wave(true, i, 210.0) / 9.0L);
        add(p + 8, wave(false, i, 150.0) / 9.0L);
        add(p + 0x14, wave(false, i, 220.0) / 20.0L);
    }
}

// Starmap_TwinkleStars (0x5a8400), each frame: a quarter of the 2,500 stars (every
// fourth from g_Starmap_TwinklePhase) take the alpha
// sine[(speed[i] x (i + AnimClock / 10)) & 0xff] + base[i]. The tables are made once:
// speed[i] = ((sin(82 i) / 3 + 1) / 4) x 180 / 3.1415, base[i] = sin(415 i) x 30 + 120,
// sine[k] = sin(k / 128 x 3.141592) x 90. Zoomed out (g_Starmap_ZoomOutLevel <= 0.99)
// the alpha is 255 - (255 - a) x the level, into both colours.
void Starmap::twinkle_stars()
{
    Memory& m = game_.mem;
    const int t = ftol(static_cast<double>(m.at<float>(0xb821f8) / 10.0f)); // g_Starmap_AnimClock
    int32_t* speed = &m.at<int32_t>(0xb15e68); // g_Starmap_StarTwinkleSpeed
    int32_t* base = &m.at<int32_t>(0xad6b18);  // g_Starmap_StarTwinkleBase
    int32_t* sine = &m.at<int32_t>(0xb8075c);  // g_Starmap_TwinkleSine
    if (m.at<int32_t>(0x70bcb0) != 0) { // g_Starmap_TwinkleTablesPending
        m.at<int32_t>(0x70bcb0) = 0;
        for (int i = 0; i < 2500; i++)
            speed[i] = ftol(((std::sin(static_cast<double>(static_cast<float>(i) * 82.0f)) / 3.0 + 1.0) / 4.0) * 180.0 / 3.1415);
        for (int i = 0; i < 2500; i++)
            base[i] = ftol(std::sin(static_cast<double>(static_cast<float>(i) * 415.0f)) * 30.0 + 120.0);
        for (int i = 0; i < 256; i++)
            sine[i] = ftol(std::sin(static_cast<double>(static_cast<float>(i) / 128.0f) * 3.141592) * 90.0);
    }
    uint8_t& phase = m.at<uint8_t>(0xb82260); // g_Starmap_TwinklePhase
    const uint32_t stars = set_points(m, kStarmapSprites);
    const float level = m.at<float>(0x70bcbc); // g_Starmap_ZoomOutLevel
    const int first = phase;
    if (first < 2500) {
        for (int i = first; i < 2500; i += 4) {
            const uint32_t p = stars + static_cast<uint32_t>(i) * 0x4c;
            const int a = sine[(static_cast<uint32_t>(speed[i]) * static_cast<uint32_t>(i + t)) & 0xff] + base[i];
            if (level <= 0.99f) {
                const int v = ftol(static_cast<double>(255.0f - (255.0f - static_cast<float>(a)) * level));
                m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(p + 0x48) = static_cast<uint32_t>(v) << 24 | 0x646464u;
            } else
                m.at<uint32_t>(p + 0xc) = static_cast<uint32_t>(a) << 24 | 0x646464u;
        }
    }
    phase = static_cast<uint8_t>((phase + 1) & 3);
}

// ---------------------------------------------------------------------------------
// Starmap_Initialize3D (0x5a2910). Not built yet (their screens are not ported): the
// space battle groups, the production model and its callback, the radar range rings,
// the status icon and UI layer objects, the orbit base models, the wormhole sprites.
void Starmap::init()
{
    Memory& m = game_.mem;
    m.at<float>(0x70bcbc) = 1.0f;  // g_Starmap_ZoomOutLevel
    m.at<float>(0xb776a4) = 1.0f;  // g_Starmap_GlobalScale
    m.at<uint8_t>(0xb8226c) = 0;   // g_Starmap_ZoomedInHide
    m.at<float>(0xb47ce0) = 0;     // g_Starmap_Origin_X
    m.at<float>(0xb47ce4) = 0;     // g_Starmap_Origin_Y
    m.at<float>(0xb47ce8) = 0;     // g_Starmap_Origin_Z
    m.at<int32_t>(0x70b728) = m.at<int32_t>(0xa08cfc) * 50; // g_CloudTexture_Count = g_Option_FogResolution x 50
    assets_.vector_folder = "vector\\starmap\\";
    assets_.clear_texture_cache();
    // g_LastLoadedTextureID: the UI boxes' fill
    assets_.texture_folder = "textures\\design_screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp");
    assets_.texture_folder = "textures\\starmap\\";
    scene_.reset();
    Model* world = scene_.world_model();

    const float ambient_none[3] = {0, 0, 0};
    Scene::add_light(scene_.world_object(), 0, 0x404040, ambient_none);
    const float sun[3] = {10, 10, -10};
    Scene::add_light(scene_.world_object(), 1, 0x808080, sun);

    // the galaxy's core
    Handle core = scene_.create_scaled(scene_.load_model("gomb.xvb"), world, 2.0f);
    core_ = core;
    Scene::force_on(core, 0xc0000);
    Scene::force_off(core, 6);
    for (int k = 0; k < 2; k++)
        if (Handle a = Scene::sub_object(core, k))
            if (Handle b = Scene::sub_object(a, 0))
                Scene::add_light(b, 0, 0x404040, ambient_none);

    // the planets: a model by surface type, two cloud shells, a sprite in the type's set
    std::shared_ptr<Model> models[8];
    for (int k = 0; k < 8; k++)
        models[k] = scene_.load_model("b" + std::to_string(k) + "0.xvb");
    const std::shared_ptr<Model> cloud = scene_.load_model("felhoo_0.xvb");
    for (int s = 0; s < 8; s++) {
        const uint32_t rec = kPlanetSprites + static_cast<uint32_t>(s) * 0x38;
        set_points(m, rec) = kPlanetSpritePoints + static_cast<uint32_t>(s) * 0x3b60;
        set_count(m, rec) = 0;
        set_skip(m, rec) = 0;
        char name[16];
        std::snprintf(name, sizeof name, "n%d.bmp", s + 1);
        set_texture(m, rec) = scene_.texture_id(assets_.load_texture(name));
    }
    for (uint32_t s = 1; s <= 10; s++)
        if (s == 1) {
            const uint32_t rec = kStarmapSprites + 0x38;
            set_points(m, rec) = 0;
            set_count(m, rec) = 0;
            set_skip(m, rec) = 0;
            set_texture(m, rec) = 0;
        }
    planets_.clear();
    clouds_.clear();
    clouds2_.clear();
    const int n = m.at<int32_t>(0x993f04); // g_ScenarioNumPlanets
    for (int i = 0; i < n; i++) {
        const uint32_t P = planet(i + 1);
        const uint8_t surface = m.at<uint8_t>(P + 0x22);
        const int k = surface_set(surface);
        const float sc = static_cast<float>(m.at<uint8_t>(P + 0x180)) / 200000.0f + 0.002f;
        const auto& model = k >= 0 ? models[k] : nullptr;
        planets_.push_back(scene_.create_scaled(model, world, sc / 8.0f));
        clouds_.push_back(scene_.create_scaled(cloud, world, (sc + 0.0001f) / 8.0f));
        clouds2_.push_back(scene_.create_scaled(cloud, world, (sc + 0.0002f) / 8.0f));
        Scene::force_off(clouds_.back(), 8);
        Scene::force_off(clouds2_.back(), 8);
        m.at<float>(kPlanetObjX + static_cast<uint32_t>(i) * 4) = 0;
        if (k >= 0) {
            const uint32_t rec = kPlanetSprites + static_cast<uint32_t>(k) * 0x38;
            const int idx = set_count(m, rec);
            m.at<int32_t>(kPlanetSpriteIndex + static_cast<uint32_t>(i) * 4) = idx;
            set_count(m, rec) = idx + 1;
            const uint32_t p = set_points(m, rec) + static_cast<uint32_t>(idx) * 0x4c;
            m.at<float>(p) = 0;
            m.at<float>(p + 4) = m.at<float>(P + 0x18);
            m.at<float>(p + 8) = m.at<float>(P + 0x1c);
            m.at<uint32_t>(p + 0xc) = m.at<uint32_t>(P + 0x17c);
            m.at<uint32_t>(p + 0x48) = m.at<uint32_t>(P + 0x17c);
            m.at<float>(p + 0x14) = static_cast<float>(m.at<uint8_t>(P + 0x181));
        }
        m.at<float>(kPlanetSpriteSize + static_cast<uint32_t>(i) * 4) = static_cast<float>(m.at<uint8_t>(P + 0x181) >> 1);
        clouds_.back()->transparency = 0.5f;
        clouds2_.back()->transparency = 0.5f;
        const uint32_t o = kOrbitTable + static_cast<uint32_t>(i) * 0x14;
        m.at<float>(o) = static_cast<float>(m.at<uint8_t>(P + 0x182)) / 100.0f;
        m.at<float>(o + 4) = static_cast<float>(m.at<uint8_t>(P + 0x183)) / 50.0f - 1.0f;
        m.at<float>(o + 8) = static_cast<float>(m.at<uint8_t>(P + 0x184)) / 20.0f + 2.0f;
        m.at<float>(o + 0xc) = static_cast<float>(m.at<uint8_t>(P + 0x185)) / 100.0f + 0.1f;
    }

    Handle story = scene_.create_empty(world); // g_Starmap_CallbackObject
    story->callback = [this] { object_callback(); };
    Handle selection = scene_.create_empty(world); // g_Starmap_SelectionObject: the planet sprites
    Handle particles = scene_.create_empty(world); // g_Starmap_ParticleObject: sets 0..10
    selection_ = selection;
    particles_ = particles;
    // g_SpaceBattle_SceneGroup (CreateObjectHandle): an empty model and its object
    // g_SpaceBattle_SceneGroupObject in the world, the space battle's scene
    battle_group_model_ = scene_.create_empty_model();
    battle_group_ = scene_.create_scaled(battle_group_model_, world, 1.0f);
    Handle overlay = scene_.create_empty(world); // g_Starmap_OverlayObject
    overlay->callback = [this] { draw_overlay(); };

    // g_Starmap_TankModels: the five tank chassis (g_Str_Wheeled_XVB 0x6a9ab0, by
    // 0x38) from the colony's folders
    assets_.texture_folder = "textures\\colony\\";
    assets_.vector_folder = "vector\\colony\\";
    for (int i = 0; i < 5; i++)
        tank_models_[static_cast<std::size_t>(i)] = scene_.load_model(mem_cstr(m, 0x6a9ab0 + static_cast<uint32_t>(i) * 0x38, 0x38));
    assets_.vector_folder = "vector\\starmap\\";
    assets_.texture_folder = "textures\\starmap\\";

    // the build panel's textures (gyart_gr*.bmp: g_Starmap_ProductionTexture1, 2, 3)
    production_tex_[0] = assets_.load_texture("gyart_gr.bmp");
    production_tex_[1] = assets_.load_texture("gyart_gr_2.bmp");
    production_tex_[2] = assets_.load_texture("gyart_gr_3.bmp");
    // the radar's rings (with g_Option_RadarRange): a planet's (rrange.xvb at 0.0495)
    // per planet, a fleet's (rrang2.xvb at 0.0295) for the rest of the 400; each
    // turned 90 degrees, 0.1 faded, unlit, hidden, flag 0x10 forced on and 8 off
    radar_rings_.clear();
    {
        const int n = m.at<int32_t>(0x993f04); // g_ScenarioNumPlanets
        if (m.at<uint8_t>(0xb47564)) {
            radar_rings_.resize(400);
            const auto ring = [&](const std::shared_ptr<Model>& model, float scale, int i) {
                Handle h = scene_.create_scaled(model, world, scale);
                Scene::set_rotation(h, 0, 1.57075f, 0);
                Scene::set_transparency(h, 0.1f);
                Scene::set_lit(h, false);
                Scene::set_hidden(h, true);
                Scene::force_on(h, 0x10);
                Scene::force_off(h, 8);
                radar_rings_[static_cast<std::size_t>(i)] = h;
            };
            auto planet_ring = scene_.load_model("rrange.xvb");
            for (int i = 0; i < n && i < 400; i++)
                ring(planet_ring, 0.0495f, i);
            auto fleet_ring = scene_.load_model("rrang2.xvb");
            for (int i = 0; i < 400 - n; i++)
                ring(fleet_ring, 0.0295f, n + i);
        }
    }
    // g_Starmap_UnitModelGroup: an empty model at 1.0 under the world, for the build
    // panel's preview models
    unit_group_ = scene_.create_empty_model();
    scene_.create_scaled(unit_group_, world, 1.0f); // g_Starmap_UnitModelGroupObject
    // the build panel's model (gyartas.xvb) at 0.6336 in view space at (0, -50, -600),
    // its parts (Starmap_LoadProductionParts 0x5a0620) and a dim ambient light
    production_model_ = scene_.create_scaled(scene_.load_model("gyartas.xvb"), world, 0.6336f);
    Scene::set_world(production_model_, false);
    Scene::set_position(production_model_, 0, -50.0f, -600.0f);
    {
        // the parts: group g's four "GroupNN" objects. The original also gives each
        // part's mesh its own copy of its first material (+0x48 cleared); the parts
        // are sub-scenes, not meshes, so that (Get/SetSubObjectProperty) does nothing
        static const int kGroup[8][4] = {{9, 8, 0xb, 10},          {0x11, 0x10, 0x13, 0x12}, {0x19, 0x18, 0x1b, 0x1a},
                                         {0x21, 0x20, 0x23, 0x22}, {0xd, 0xc, 0xf, 0xe},     {0x15, 0x14, 0x17, 0x16},
                                         {0x1d, 0x1c, 0x1f, 0x1e}, {0x25, 0x24, 0x27, 0x26}};
        for (int g = 0; g < 8; g++)
            for (int k = 0; k < 4; k++) {
                char name[16];
                std::snprintf(name, sizeof name, "Group%02d", kGroup[g][k]);
                Handle part;
                Scene::find_by_name(production_model_, name, part); // (not found: left as it was)
                production_parts_[static_cast<std::size_t>(k + g * 4)] = part;
            }
    }
    {
        const float ambient_dim[3] = {0, 0, 0};
        Scene::add_light(production_model_, 0, 0x0a0a0a, ambient_dim);
    }
    Handle production = scene_.create_empty(world); // g_Starmap_ProductionCallbackObject
    production->callback = [this] { production_callback(); };

    // the camera pad, in view space
    pad_ = scene_.create_scaled(scene_.load_model("kezel.xvb"), world, 0.17f);
    Scene::force_off(pad_, 6);
    Scene::force_on(pad_, 0x80000);
    pad_->world = false;
    Scene::force_on(pad_, 0x2000000);
    Scene::set_position(pad_, 0, 170.0f, -600.0f);
    Scene::set_rotation(pad_, 0, 0, 0);

    // sprite sets 0..10
    const auto set = [&](int s, uint32_t pts, int count, TextureRecord* tex) {
        const uint32_t rec = kStarmapSprites + static_cast<uint32_t>(s) * 0x38;
        set_points(m, rec) = pts;
        set_count(m, rec) = count;
        set_skip(m, rec) = 0;
        if (tex || s == 0)
            set_texture(m, rec) = scene_.texture_id(tex);
    };
    set(0, kStarPoints, 2500, nullptr);
    set(2, kSprites2Points, m.at<int32_t>(0xb7bb58), assets_.load_texture("radar.bmp")); // g_RadarOutline_SpriteCount
    set(3, kSprites3Points, 40, assets_.load_texture("select.bmp"));
    set(4, 0, 0, nullptr);
    set_texture(m, kStarmapSprites + 4 * 0x38) = 0;
    set(5, 0, 0, nullptr);
    set_texture(m, kStarmapSprites + 5 * 0x38) = 0;
    set(6, kSprites6Points, 0, assets_.load_texture("select.bmp"));
    const int clouds_n = m.at<int32_t>(0x70b728);
    set(8, kSprites8Points, clouds_n, assets_.load_texture("felho3.bmp"));
    set(9, kSprites9Points, clouds_n, assets_.load_texture("felho2.bmp"));
    set(10, kSprites10Points, 300, assets_.load_texture("felho2.bmp"));
    arrow_head_ = assets_.load_texture("nyilhegy.bmp");
    arrow_shaft_ = assets_.load_texture("nyilszar.bmp");
    bermuda_ = assets_.load_texture("bermuda.bmp");
    sync_wormhole_sprites(); // set 7, then its flag cleared and wormhole.bmp
    set_skip(m, kStarmapSprites + 7 * 0x38) = 0;
    set_texture(m, kStarmapSprites + 7 * 0x38) = scene_.texture_id(assets_.load_texture("wormhole.bmp"));
    particles->sprite_sets = kStarmapSprites;
    particles->sprite_set_count = 11;
    selection->sprite_sets = kPlanetSprites;
    selection->sprite_set_count = 8;

    generate_stars_and_clouds();

    const float pad_dir[3] = {200, 0, 0};
    pad_orange_ = Scene::add_light(pad_, 1, 0x7f5d00, pad_dir);
    pad_blue_ = Scene::add_light(pad_, 1, 0x004e7f, pad_dir);

    Handle icons = scene_.create_empty(world); // UI_AddStatusIconsObject: g_UI_StatusIconsObject
    icons->callback = [this] { top_bar_.draw_status_icons(); };
    Handle layer1 = scene_.create_empty(world); // UI_AddLayer1Object: g_UI_Layer1Object
    layer1->callback = [this] { prims_.draw_layer(1); };
    load_orbit_base_models();
    add_callback_objects();
    transfer_groups_.clear();

    // every point takes its colour to return to (+0x48)
    for (uint32_t rec = kStarmapSprites; rec + 0x10 < 0xaecf28; rec += 0x38) { // (the loop runs on the count field)
        const int c = set_count(m, rec);
        const uint32_t pts = set_points(m, rec);
        for (int i = 0; i < c && pts; i++)
            m.at<uint32_t>(pts + static_cast<uint32_t>(i) * 0x4c + 0xc) = m.at<uint32_t>(pts + static_cast<uint32_t>(i) * 0x4c + 0x48);
    }
    for (uint32_t rec = kPlanetSprites; rec + 0x10 < 0xb80d48; rec += 0x38) {
        const int c = set_count(m, rec);
        const uint32_t pts = set_points(m, rec);
        for (int i = 0; i < c && pts; i++)
            m.at<uint32_t>(pts + static_cast<uint32_t>(i) * 0x4c + 0xc) = m.at<uint32_t>(pts + static_cast<uint32_t>(i) * 0x4c + 0x48);
    }
    // g_SpaceBattle_SelModelGroup (Model_CreateEmpty) and its object
    // g_SpaceBattle_SelModelGroupObject in the world, its 0x10000 cleared (force_on):
    // the space battle's selection model (SpaceBattle_UpdateSelectionModel). Never
    // hidden: it is the 0th of g_Starmap_PlanetCloudObjects2's 1-based handles.
    sel_model_group_model_ = scene_.create_empty_model();
    sel_model_group_ = scene_.create_scaled(sel_model_group_model_, world, 1.0f);
    Scene::force_on(sel_model_group_, 0x10000);

    // Starmap_Enter (the rest of it is not ported): the panel sets start over
    prims_.set_reset(kFleetPanels);
    prims_.set_reset(kStarmapPanels);
}

// Starmap_Update3D (0x5a3680): the planets on their orbits about their map point
// (radius g_PlanetOrbit_Table +8, period +0xc, angle g_StarmapSimulationTime / period),
// placed at (0, x, y); planets the player does not know (and no cheat) are hidden and
// their sprite takes size 0. First Radar_UpdateEmpireRanges; the planets' radar
// rings are placed here.
void Starmap::update_3d()
{
    Memory& m = game_.mem;
    const int max_planets = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    const float t = m.at<float>(0x993148);           // g_StarmapSimulationTime
    const float scale = m.at<float>(0xb776a4);
    const float ox = m.at<float>(0xb47ce0), oy = m.at<float>(0xb47ce4), oz = m.at<float>(0xb47ce8);
    radar_update_empire_ranges(game_);
    for (int i = 0; i < max_planets && i < static_cast<int>(planets_.size()); i++) {
        const uint32_t P = planet(i + 1);
        const uint32_t o = kOrbitTable + static_cast<uint32_t>(i) * 0x14;
        const float radius = m.at<float>(o + 8), period = m.at<float>(o + 0xc);
        // the planet's radar ring at its map point, sized by its owner's range at its
        // radar level (g_Empire_RadarRangeByLevel) x 0.05 / 50
        const float range = m.at<float>(0x96f290 + (static_cast<uint32_t>(m.at<uint8_t>(P + 0x6e)) + static_cast<uint32_t>(m.at<uint8_t>(P + 0x20)) * 8) * 4);
        if (0.0f < range && m.at<uint8_t>(0xb47564) && static_cast<std::size_t>(i) < radar_rings_.size()) {
            Handle h = radar_rings_[static_cast<std::size_t>(i)];
            Scene::set_position(h, (m.at<float>(kPlanetObjX + static_cast<uint32_t>(i) * 4) - ox) * scale,
                                (m.at<float>(P + 0x18) - oy) * scale, (m.at<float>(P + 0x1c) - oz) * scale);
            const float k = static_cast<float>(static_cast<double>(range) * 0.05 / 50.0 * static_cast<double>(scale));
            Scene::set_scale(h, k, k, k);
        }
        const double s = std::sin(static_cast<double>(t / period)), c = std::cos(static_cast<double>(t / period));
        const float x0 = m.at<float>(kPlanetObjX + static_cast<uint32_t>(i) * 4);
        const float y = m.at<float>(P + 0x18) + static_cast<float>(-(s * radius));
        const float z = m.at<float>(P + 0x1c) + static_cast<float>(c * radius);
        for (Handle h : {planets_[static_cast<std::size_t>(i)], clouds_[static_cast<std::size_t>(i)], clouds2_[static_cast<std::size_t>(i)]})
            Scene::set_position(h, (x0 - ox) * scale, (y - oy) * scale, (z - oz) * scale);
    }
    const int player = m.at<int32_t>(0x6d2c68);
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
    const int n = m.at<int32_t>(0x993f04);
    for (int p = 1; p <= n && p <= static_cast<int>(planets_.size()); p++) {
        const uint32_t P = planet(p);
        const int k = surface_set(m.at<uint8_t>(P + 0x22));
        const std::size_t i = static_cast<std::size_t>(p - 1);
        const int idx = m.at<int32_t>(kPlanetSpriteIndex + static_cast<uint32_t>(i) * 4);
        const uint32_t pts = set_points(m, kPlanetSprites + static_cast<uint32_t>(k) * 0x38);
        const bool unknown = (m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) < 1 && !cheat) || max_planets < p;
        planets_[i]->hidden = unknown;
        clouds_[i]->hidden = unknown;
        clouds2_[i]->hidden = unknown;
        if (k >= 0)
            m.at<float>(pts + 0x14 + static_cast<uint32_t>(idx) * 0x4c) =
                unknown ? 0.0f : scale * m.at<float>(kPlanetSpriteSize + static_cast<uint32_t>(i) * 4);
        // (0x5a39e5) the current planet on the planet view, while g_UI_RefreshNeeded:
        // the selection ring (set 3) moved by its place on the map
        if (p == m.at<int32_t>(0x982960) && m.at<int32_t>(0x999f5c) == 1 && m.at<uint8_t>(0xb80141)) {
            const float dx = (m.at<float>(P + 0x18) - m.at<float>(0xb47ce4)) * scale;
            const float dy = (m.at<float>(P + 0x1c) - m.at<float>(0xb47ce8)) * scale;
            for (int r = 0; r < 40; r++) {
                const uint32_t pt = kSprites3Points + static_cast<uint32_t>(r) * 0x4c;
                m.at<float>(pt + 4) = dx + m.at<float>(pt + 4);
                m.at<float>(pt + 8) = dy + m.at<float>(pt + 8);
            }
        }
    }
}

// The parts of Starmap_UpdateSceneObjects (0x5a9f20) ported: the view (pivot
// (0, camera x, -camera y), offset (0, 0, 600 - zoom), angles (rotation, tilt, pi/2),
// the screen centre (W - 1) x 320 / 639, (H - 1) x 250 / 479, near plane 0.4), the
// planets' and clouds' spin, the pad's lights, the sets' size 100, the camera glide,
// the stars' twinkle, the build panel's animation, the selection ring's (set 3) and
// the wormhole marks' (set 6) sweeps, the build panel's frame model and preview
// models, Starmap_PulsePlanetSprites, the pad's glow state.
void Starmap::update_scene_objects()
{
    Memory& m = game_.mem;
    float& zoom = m.at<float>(0x992c6c);
    float& cam_x = m.at<float>(0x990a5c);
    float& cam_y = m.at<float>(0x993a24);
    float& rotation = m.at<float>(0x990b00);
    float& tilt = m.at<float>(0x993f00);
    // (0x5aad04) the selection ring (set 3, 40 sprites): its alpha 255 - a, where a is
    // 255, or in a close-up zoomed past the return zoom 255 - t^2 x 255 with t the way
    // from it to 600; while the camera glides after a panel (0xb82261) 0xe1 - 23 x the
    // glide ticks; 0x40 with the fleet panel open (which sets 0xb82261). Every third
    // tick (g_Starmap_GridSweepTimer) the sweep steps: of the 40 the step's and the one
    // 20 on get size 2, the others shrink by 0.2 down to 0.5; yellow, light blue on the
    // planet view; the sizes kept divided by sqrt(focal x 0.3 / (600 - zoom)). (Their
    // places: the original never builds the ring (Starmap_BuildSelectionRing is not
    // called), so they are where Starmap_Update3D and the fleet view move them.)
    {
        int a = 0xff;
        if (m.at<uint8_t>(0xad6b00) && zoom > m.at<float>(0xaebb38)) {
            const float t = (zoom - m.at<float>(0xaebb38)) / (600.0f - m.at<float>(0xaebb38));
            a = ftol(255.0 - static_cast<double>(t * t) * 255.0);
        }
        if (m.at<uint8_t>(0xb82261)) {
            if (m.at<uint8_t>(0xb821e9))
                a = 0xe1 - m.at<int32_t>(0xb0e25c) * 0x17;
            else
                m.at<uint8_t>(0xb82261) = 0;
        }
        if (m.at<uint8_t>(0xb821e8)) {
            a = 0x40;
            m.at<uint8_t>(0xb82261) = 1;
        }
        if (m.at<int32_t>(0xb82248) >= 3) {
            float& step = m.at<float>(0xb821fc);
            step += 1.0f;
            m.at<int32_t>(0xb82248) = 0;
            const int k = ftol(step - static_cast<float>(ftol(step / 40.0f) * 40));
            int k2 = k + 0x14;
            if (k2 >= 0x28)
                k2 -= 0x28;
            const float div = static_cast<float>(std::sqrt(static_cast<double>(scene_.focal * 0.3f / (600.0f - zoom))));
            const int view = m.at<int32_t>(0x999f5c);
            for (int i = 0; i < 40; i++) {
                const uint32_t pt = kSprites3Points + static_cast<uint32_t>(i) * 0x4c;
                float& size = m.at<float>(pt + 0x14);
                const float v = m.at<float>(0x70bcb4) * size; // g_Starmap_Sprites3_LastZoomScale
                size = v;
                if (k == i || k2 == i)
                    size = 2.0f;
                else if (v > 0.5f)
                    size = static_cast<float>(static_cast<double>(v) - 0.2);
                m.at<uint32_t>(pt + 0xc) = static_cast<uint32_t>(-(a + 1)) << 24 | (view == 1 ? 0x2080ffu : 0xffff00u);
                size = size / div;
            }
            m.at<float>(0x70bcb4) = div;
        }
    }
    scene_.pivot[0] = 0;
    scene_.pivot[1] = cam_x;
    scene_.pivot[2] = -cam_y;
    scene_.offset[0] = 0;
    scene_.offset[1] = 0;
    scene_.offset[2] = 600.0f - zoom;
    scene_.angles[0] = rotation;
    scene_.angles[1] = tilt;
    scene_.angles[2] = 1.57075f; // 0x3fc90e56
    Device& dev = scene_.dev();
    scene_.half_w = (static_cast<float>(dev.width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(dev.height() - 1) * 250.0f) / 479.0f;
    const float spin = m.at<float>(0xb82218); // g_Starmap_PlanetSpinClock
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    for (int i = 0; i < max_planets && i < static_cast<int>(planets_.size()); i++) {
        const float o = m.at<float>(kOrbitTable + static_cast<uint32_t>(i) * 0x14);
        Scene::set_rotation(planets_[static_cast<std::size_t>(i)], 0, 0, spin * o * 6.0f);
        Scene::set_rotation(clouds_[static_cast<std::size_t>(i)], spin * o * -2.0f, 5.0f, 0);
        Scene::set_rotation(clouds2_[static_cast<std::size_t>(i)], spin * o * 3.0f, 0, 0);
    }
    scene_.near_z = 0.4f;
    // (0x5aaf9e) the wormhole marks (set 6) pulse in tens: g_Starmap_ListSweepStep
    // 0..9; the marks whose index % 10 is it get size 2.5, the others shrink by 0.3
    // down to 1.2
    {
        int32_t& sweep = m.at<int32_t>(0xb82234);
        if (++sweep > 9)
            sweep = 0;
        for (int i = 0; i < m.at<int32_t>(0xaece10); i++) {
            float& size = m.at<float>(kSprites6Points + 0x14 + static_cast<uint32_t>(i) * 0x4c);
            if (std::fmod(static_cast<double>(i), 10.0) == static_cast<double>(sweep))
                size = 2.5f;
            else if (static_cast<double>(size) > 1.2)
                size = static_cast<float>(static_cast<double>(size) - 0.3);
        }
    }
    for (int s = 0; s < 7; s++)
        set_size(m, kStarmapSprites + static_cast<uint32_t>(s) * 0x38) = 100.0f;
    for (int s = 0; s < 8; s++)
        set_size(m, kPlanetSprites + static_cast<uint32_t>(s) * 0x38) = 100.0f;
    // (the frame model hidden during a screen change: not modelled)
    if (m.at<uint8_t>(0x96f4f0) && (!m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0)) && m.at<uint8_t>(0xb821db))
        panel_frames(1, m.at<int32_t>(0x982d20)); // the transfer's, g_Transfer_RowCount
    // the pad's two lights turn
    const float slow = m.at<float>(0xb776a0); // g_Starmap_SlowClock
    if (pad_ && pad_orange_ >= 0) {
        const float a[3] = {static_cast<float>(std::sin(static_cast<double>(slow * 20.0f)) * 300.0),
                            static_cast<float>(std::cos(static_cast<double>(slow * 20.0f)) * 200.0), 0};
        Scene::set_light_vector(pad_, pad_orange_, a);
        const float b[3] = {static_cast<float>(std::sin(static_cast<double>(slow * 20.0f) + 1.57075) * 300.0),
                            static_cast<float>(std::cos(static_cast<double>(slow * 20.0f) + 1.57075) * 200.0), 0};
        Scene::set_light_vector(pad_, pad_blue_, b);
    }
    // on the fleet view the ring moves by the current fleet's +0x30 / +0x34 every frame
    if (m.at<int32_t>(0x999f5c) == 2) {
        uint8_t* f = game_.fleet(m.at<int32_t>(0x990c24));
        for (int i = 0; i < 40; i++) {
            const uint32_t pt = kSprites3Points + static_cast<uint32_t>(i) * 0x4c;
            m.at<float>(pt + 4) = field<float>(f, 0x30) + m.at<float>(pt + 4);
            m.at<float>(pt + 8) = m.at<float>(pt + 8) + field<float>(f, 0x34);
        }
    }
    if (m.at<uint8_t>(0xb821e9)) { // g_Starmap_CameraGliding
        int32_t& ticks = m.at<int32_t>(0xb0e25c);
        ticks--;
        zoom = (m.at<float>(0xb47cf0) - zoom) / 2.0f + zoom;
        cam_x = (m.at<float>(0xaffde8) - cam_x) / 2.0f + cam_x;
        cam_y = (m.at<float>(0xb0d8cc) - cam_y) / 2.0f + cam_y;
        rotation = (m.at<float>(0xad4214) - rotation) / 2.0f + rotation;
        tilt = (m.at<float>(0xb80b5c) - tilt) / 2.0f + tilt;
        if (ticks < 0) {
            m.at<uint8_t>(0xb821e9) = 0;
            init_game_variables(game_);
            m.at<uint8_t>(0x9903b4) = 0; // g_Game_InitializationComplete
        }
    }
    fleet_panel_models();
    // TankInfo_DrawPanels (0x5a8a40): the frames, as the fleet panel's but without the
    // lower left title bar and with the scroll bar in panel 5
    if (m.at<uint8_t>(0xb800a1) && (!m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0)))
        panel_frames(2, m.at<int32_t>(0xb80094));
    transfer_models();
    // the build panel's animation: 12 frames opening (then open, the queues' models
    // asked for, with their progress), 13 shutting (from 0x11 to 0x1e; then the models
    // removed).
    {
        auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
        auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
        const uint32_t r = planet(I(0x982960));
        if (B(0xb821d8)) {
            if (!B(0x70b730)) {
                if (I(0xb82244) < 0x1e)
                    I(0xb82244)++;
                else {
                    B(0xb821d8) = 0;
                    B(0x9965bc) = 0;
                    if (m.at<int16_t>(r + 0x78) > 0 && B(0xb49fe0))
                        B(0xb7bb70) = 1; // g_Starmap_ShipModelRemove
                    if (m.at<int16_t>(r + 0x80) > 0 && B(0xb0e258))
                        B(0xad3e90) = 1; // g_Starmap_TankModelRemove
                }
            } else if (I(0xb82244) < 0xc)
                I(0xb82244)++;
            else {
                B(0xb821d8) = 0;
                B(0x9965bc) = 1;
                const int owner = m.at<uint8_t>(r + 0x20);
                const auto progress = [&](uint32_t left, uint32_t slot) {
                    return static_cast<float>(1.0L - static_cast<long double>(static_cast<float>(m.at<int32_t>(r + left))) /
                                                         static_cast<float>(field<int32_t>(design(owner, m.at<int16_t>(r + slot)), 0x20)));
                };
                if (m.at<int16_t>(r + 0x78) > 0) {
                    B(0xad6b08) = 1; // g_Starmap_ShipModelCreate
                    m.at<float>(0xb80740) = progress(0xa0, 0x78);
                }
                if (m.at<int16_t>(r + 0x80) > 0) {
                    B(0xb7bba8) = 1; // g_Starmap_TankModelCreate
                    m.at<float>(0xaecaf4) = progress(0xa4, 0x80);
                }
            }
        }
        // the frame model: shown at the frame (Object_SetAnimFrame), hidden at frame 0
        // and in a screen change (not while drawing for the capture: there the frame
        // goes back to 0)
        if (!B(0x99c580) || B(0xad2bb0)) {
            if (I(0xb82244) != 0) {
                Scene::set_hidden(production_model_, false);
                Scene::set_anim_frame(production_model_, static_cast<float>(I(0xb82244)));
            } else
                Scene::set_hidden(production_model_, true);
        } else {
            I(0xb82244) = 0;
            Scene::set_hidden(production_model_, true);
        }
        // a mouse release lets the pad's glow die down (only the space battle's
        // SpaceBattleUI_Tick animates it)
        if (B(0xa03b50)) // g_Mouse_AnyButtonReleased
            I(0xb8222c) = 2; // g_CameraPad_GlowState
    }
    update_production_panel();
    twinkle_stars();
    pulse_planet_sprites();
    // (0x5aafd0) the fleet panel's cursor model turns: its spin about z, then 1.3
    // about x, at (150 + panel 2's +0x4dc, panel 2's +0x554 - 150) (both cleared by
    // each panel draw, so (150, -150))
    if (m.at<uint8_t>(0xb80758)) {
        Scene::set_rotation(fleet_cursor_, 0, 0, m.at<float>(0xad6b14));
        const float axis[3] = {1, 0, 0};
        Scene::rotate_local(fleet_cursor_, axis, 1.3f);
        Scene::set_position(fleet_cursor_, static_cast<float>(m.at<int32_t>(0xb8063c) + 0x96),
                            static_cast<float>(m.at<int32_t>(0xb806b4) - 0x96), -600.0f);
    }
    update_orbit_models();
}

void Starmap::draw()
{
    // SetupViewport: the whole screen (g_Viewport_Left, Top, Right, Bottom)
    Memory& m = game_.mem;
    m.at<int32_t>(0x993a30) = 0;
    m.at<int32_t>(0x993a60) = 0;
    m.at<int32_t>(0x993a2c) = ((scene_.dev().width()) * 639 - 639) / 639;
    m.at<int32_t>(0x993a5c) = ((scene_.dev().height()) * 479 - 479) / 479;
    // StarmapUI_Draw (0x5c0d30), in part: TankInfo_UpdateModels, Radar_BuildOutline,
    // the fleet panel regroups when the player's fleets changed
    tank_info_models();
    radar_build_outline();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(0xb821e8) && B(0x982d2c) && B(0xb821e4)) {
        if (!B(0xb821e7))
            B(0xb821e5) = 1; // g_FleetPanel_Recount
        I(0x9965b8) = 0;
    }
    if (B(0x96f4f0))
        transfer_recount();
    update_3d();
    // the close-up keeps the camera on the planet going round its orbit
    if (B(0xad6b00) && !B(0xad3f10)) {
        const int p = I(0x982960);
        const uint32_t o = 0xaebb38 + static_cast<uint32_t>(p) * 0x14;
        const float r = m.at<float>(o);
        const double t = static_cast<double>(m.at<float>(0x993148) / m.at<float>(o + 4));
        const long double s = std::sin(t), c = std::cos(t);
        const double rot = static_cast<double>(m.at<float>(0x990b00));
        const long double c1 = std::cos(rot), s1 = std::sin(rot), c2 = std::cos(rot), s2 = std::sin(rot);
        const uint32_t P = planet(p);
        m.at<float>(0x992c6c) = 599.0f;
        const float ox = static_cast<float>(-(s * r)), oy = static_cast<float>(c * r);
        const float a = static_cast<float>(static_cast<long double>(static_cast<double>(c1 * 0.35L / 1.3L)) - s1 * 0.12L / 1.3L);
        const float b = static_cast<float>(s2 * 0.35L / 1.3L + static_cast<long double>(static_cast<double>(c2 * 0.12L / 1.3L)));
        m.at<float>(0x990a5c) = static_cast<float>((static_cast<long double>(ox) + m.at<float>(P + 0x18)) - a);
        m.at<float>(0x993a24) = static_cast<float>((-static_cast<long double>(m.at<float>(P + 0x1c)) - oy) - b);
    }
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    update_scene_objects();
    // Starmap_UpdateSceneObjects: the pressed build panel part (group part / 2, part
    // part % 2) goes 40 back for the frame, then returns
    const int pressed = I(0x70b448); // g_Starmap_ProductionPressedPart
    Handle part;
    if (pressed != -1) {
        part = production_parts_[static_cast<std::size_t>(pressed % 2 + (pressed / 2) * 4) & 31];
        if (part)
            part->pos[2] += -40.0f / 1024.0f; // AddObjectPosition
    }
    scene_.render();
    if (pressed != -1) {
        if (part)
            part->pos[2] += 40.0f / 1024.0f;
        I(0x70b448) = -1;
    }
}

// StarmapUI_Draw's transfer part: a new step of the fleets' contents regroups the
// transfer panel (scroll back to the top); on a recount (or that change) each design's
// units and tanks on the two sides are counted again (g_Transfer_DesignCountA / B,
// the units' and tank stacks' fleet against g_Transfer_SideA / B); then the rows: the
// designs either side has, ships without +0x36, ships with it, then tanks (kind 2);
// ships only between two fleets, and nothing at all in the empire screen's starmap
// unless it is with a planet.
void Starmap::transfer_recount()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(0x999f70) && B(0xb821da)) { // g_FleetContentsChanged, g_Transfer_ModelsReady
        if (!B(0xb821dc))
            B(0xb821dd) = 1; // g_Transfer_Regroup
        I(0x9965b8) = 0;
    }
    const int player = I(0x6d2c68);
    const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4);
    if (static_cast<int>(transfer_a_.size()) < n + 1) {
        transfer_a_.resize(static_cast<std::size_t>(n + 1));
        transfer_b_.resize(static_cast<std::size_t>(n + 1));
    }
    if (B(0x96e32c) || B(0x999f70))
        transfer_count_sides();
    I(0x982d20) = 0; // g_Transfer_RowCount
    if (!B(0x993a20) || B(0x96e3bc))
        for (int kind = 1; kind < 4; kind++)
            for (int d = 1; d <= n; d++)
                if ((transfer_a_[static_cast<std::size_t>(d)] > 0 || transfer_b_[static_cast<std::size_t>(d)] > 0) && transfer_row_kind(d) == kind)
                    I(0x982d20)++;
}

// each design's units and tanks on side A and side B (g_Transfer_DesignCountA / B)
void Starmap::transfer_count_sides()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    transfer_counts_fit();
    const int n = I(0x9828f0 + static_cast<uint32_t>(I(0x6d2c68)) * 4);
    {
        for (int d = 1; d <= n; d++)
            transfer_a_[static_cast<std::size_t>(d)] = transfer_b_[static_cast<std::size_t>(d)] = 0;
        const int a = I(0x99beec), b = I(0x99bee8);
        for (int i = 1; i <= I(0x990004); i++) { // g_FleetUnitCount
            int16_t f, d;
            std::memcpy(&f, game_.fleet_unit(i), 2);
            std::memcpy(&d, game_.fleet_unit(i) + 2, 2);
            if (d == 0x7fff)
                continue;
            if (f == a)
                transfer_a_.at(static_cast<std::size_t>(d))++;
            if (f == b)
                transfer_b_.at(static_cast<std::size_t>(d))++;
        }
        for (int s = 1; s <= I(0x96df60); s++) { // g_TankStackCount
            const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
            const int16_t f = m.at<int16_t>(S), d = m.at<int16_t>(S + 2);
            if (d == 0x7fff)
                continue;
            if (f == a)
                transfer_a_.at(static_cast<std::size_t>(d)) += I(S + 4);
            if (f == b)
                transfer_b_.at(static_cast<std::size_t>(d)) += I(S + 4);
        }
    }
}

// Starmap_FleetCallback (0x5bee60) from 0x5bf14a: the transfer panel's texts. The two
// sides' names (side B a planet when negative), each fleet's tanks (FleetPanel_
// DrawTankCount 0x5a0900; a planet's from its +0x58), then the rows as the models'
// groups: the name (a design with +0x1c, " (" text 2/4/1 ")") in colour 3 for ships,
// 7 for ships with +0x36, 1 for tanks, over both columns, and each side's count (in
// colour 6 for tanks when that fleet's tanks are full). The rows are counted even
// when not drawn. Then, open or not, g_Transfer_Recount, g_FleetContentsChanged and
// g_UI_PlayerFleetsChanged are cleared.
// FleetPanel_DrawTankCount (0x5a0900): a fleet's tanks, " n/capacity" after text
// 2/5/2, or text 2/5/3 when it carries none (its sprintf has no arguments).
void Starmap::fleet_tank_count(int x, int y, int f)
{
    uint8_t* F = game_.fleet(f);
    std::string s;
    if (field<int32_t>(F, 0x78) == 0)
        s = game_.text.get(2, 5, 2) + game_.text.get(2, 5, 3);
    else {
        char buf[100];
        std::snprintf(buf, sizeof buf, " %d/%d", field<int32_t>(F, 0x5c), field<int32_t>(F, 0x78));
        s = game_.text.get(2, 5, 2) + buf;
    }
    text_.draw(s.c_str(), x + 0x36, y, 0x28, 2, 7, 1);
}

// FleetPanel_DrawGroups (0x5a6c70), from Starmap_PlanetCallback after the minimap. A
// clicked row that is a group becomes the selection. With the models ready (and no
// screen switch drawing): the fleet's name; the 8 groups from the scroll, each its
// design's name (" (" text 2/4/1 ")" with +0x1c) in colour 2 when selected, else 1,
// the selected one boxed (DrawUIBox_Type2), and its count; the fleet's
// tanks. Then, with groups, the selected design: its slots (CountSlots of +0x40,
// +0x44) from y 0xd4 by 0xc, each its item's name and count (a dash for none; the
// count in colour 0x22 when it reaches the slot's limit, the item's per-slot maximum
// or the slot's capacity, whichever is less), or text 2/5/5 for an empty slot; the
// name (" (" text 2/4/5 ")" with +0x1c), texts 2/5/6..9 (2/5/10 for a ship without
// +0x36), its +0x48 item's name, +0x30, +0x2c, ftol(+0x3c * 100 + 0.5) (a quarter of
// it with +0x38) and, for such a ship, +0x28. The designs are the fleet owner's.
void Starmap::fleet_panel_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (I(0x70b444) != -1 && B(0xb821e8) && I(0x70b444) + I(0x9965b8) < I(0xb82214)) {
        I(0xb821ec) = I(0x70b444) + I(0x9965b8); // g_FleetPanel_SelectedGroup
        I(0x70b444) = -1;
    }
    if (!B(0xb821e4) || (B(0x99c580) && !B(0xad2bb0)))
        return;
    const int cur = I(0x990c24);
    uint8_t* F = game_.fleet(cur);
    const int owner = F[0x15];
    text_.draw(std::string(reinterpret_cast<const char*>(F), strnlen(reinterpret_cast<const char*>(F), 0x20)).c_str(), 0x9c, 0x20, 0x13, 3, 7, 3);
    const auto rec = [&](int d) { return const_cast<uint8_t*>(design(owner, d)); };
    const auto dname = [&](uint8_t* r, int id) {
        std::string n(reinterpret_cast<const char*>(r), strnlen(reinterpret_cast<const char*>(r), 0x84));
        if (field<int32_t>(r, 0x1c) > 0)
            n += " (" + game_.text.get(2, 4, id) + ")";
        return n;
    };
    const int scroll = I(0x9965b8), sel = I(0xb821ec);
    for (int i = 0; i < I(0xb82214) && i < static_cast<int>(fleet_groups_.size()); i++) {
        if (i < scroll || i >= scroll + 8)
            continue;
        const FleetGroup& g = fleet_groups_[static_cast<std::size_t>(i)];
        const int col = i == sel ? 2 : 1;
        const int k = i - scroll, x = (k % 2) * 0x81, y = (k / 2) * 0x46;
        text_.draw(dname(rec(g.design), 1).c_str(), x + 0x5b, y + 0x7c, 0x19, 2, 7, col);
        if (i == sel)
            draw_ui_box_type2(game_, scene_.dev(), x + 0x27, y + 0x79, 0x78, 0xd, 0x22);
        text_.draw(std::to_string(g.members.size()).c_str(), x + 0x5b, y + 0x70, 0xe, 2, 7, col);
    }
    fleet_tank_count(0x6e, 0x15b, cur);
    if (fleet_groups_null_ || sel < 0 || sel >= static_cast<int>(fleet_groups_.size()))
        return; // (past the groups the original reads what lies there)
    uint8_t* r = rec(fleet_groups_[static_cast<std::size_t>(sel)].design);
    const int size = field<int16_t>(r, 0x40), chassis = field<int32_t>(r, 0x44);
    int y = 0xd4;
    for (int slot = 1; slot <= design_count_slots(game_, size, chassis); slot++, y += 0xc) {
        const int it = r[0x50 + slot];
        if (it == 0) {
            text_.draw(game_.text.get(2, 5, 5).c_str(), 0x1e5, y, 0, 2, 4, 2);
            continue;
        }
        text_.draw(item_name(game_, it).c_str(), 0x1e5, y, 0x10, 2, 4, 3);
        int cap = m.at<uint8_t>(0x982d5c + static_cast<uint32_t>(it) * 0x114); // g_Item_MaxPerSlot
        if (design_slot_capacity(game_, size, chassis, slot) < cap)
            cap = design_slot_capacity(game_, size, chassis, slot);
        const int n = r[0x5d + slot];
        if (n == 0)
            text_.draw("-", 0x254, y, 2, 2, 4, 6);
        else // DrawInt
            text_.draw(std::to_string(n).c_str(), 599 - ((2 - (n < 10 ? 1 : 0)) * 6) / 2, y, 2, 2, 4, cap <= n ? 0x22 : 3);
    }
    text_.draw(dname(r, 5).c_str(), 0x1d8, 0xc1, 0x1f, 2, 7, 2);
    text_.draw(game_.text.get(2, 5, 6).c_str(), 0x1a4, 0xd4, 0x10, 2, 7, 1);
    text_.draw(game_.text.get(2, 5, 7).c_str(), 0x154, 0xf8, 0x10, 2, 4, 1);
    text_.draw(game_.text.get(2, 5, 8).c_str(), 0x154, 0x104, 0x10, 2, 4, 1);
    text_.draw(game_.text.get(2, 5, 9).c_str(), 0x154, 0x110, 0x10, 2, 4, 1);
    const bool ship = field<int16_t>(r, 0x16) == 1 && r[0x36] == 0;
    if (ship)
        text_.draw(game_.text.get(2, 5, 10).c_str(), 0x154, 0x11c, 0x10, 2, 4, 1);
    text_.draw(item_name(game_, field<int32_t>(r, 0x48)).c_str(), 400, 0xe0, 0x10, 2, 7, 2);
    text_.draw(std::to_string(field<int32_t>(r, 0x30)).c_str(), 0x1b9, 0xf8, 5, 2, 7, 2);
    text_.draw(std::to_string(field<int32_t>(r, 0x2c)).c_str(), 0x1b9, 0x104, 5, 2, 7, 2);
    // fld +0x3c, fmul 100.0f, fadd 0.5, ftol (x87, truncating)
    int v = static_cast<int>(static_cast<long double>(field<float>(r, 0x3c)) * 100.0L + 0.5L);
    if (r[0x38])
        v /= 4; // (cdq / and 3 / sar 2: toward zero)
    text_.draw(std::to_string(v).c_str(), 0x1b9, 0x110, 5, 2, 7, 2);
    if (ship)
        text_.draw(std::to_string(r[0x28]).c_str(), 0x1b9, 0x11c, 5, 2, 7, 2);
}

void Starmap::transfer_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const auto fleet_name = [&](int f) {
        const char* p = reinterpret_cast<const char*>(game_.fleet(f));
        return std::string(p, strnlen(p, 0x20));
    };
    const auto tank_count = [&](int x, int y, int f) { fleet_tank_count(x, y, f); };
    int rows = I(0x982d20);
    if ((!B(0x99c580) || B(0xad2bb0)) && B(0x96f4f0)) {
        const int a = I(0x99beec), b = I(0x99bee8);
        if (B(0xb821da)) {
            text_.draw(fleet_name(a).c_str(), 0x9c, 0x20, 0x13, 3, 7, 3);
            const std::string nb = b < 1 ? mem_cstr(m, planet(-b), 0x20) : fleet_name(b);
            text_.draw(nb.c_str(), 0x1e4, 0x20, 0x13, 3, 7, 3);
            tank_count(0x6e, 0x15b, a);
            if (!B(0x96e3bc))
                tank_count(0x1a4, 0x15b, b);
            else {
                const std::string s = game_.text.get(2, 5, 4) + " " + std::to_string(I(planet(-b) + 0x58));
                text_.draw(s.c_str(), 0x1da, 0x15b, 0x28, 2, 7, 1);
            }
        }
        rows = 0;
        if (!B(0x993a20) || B(0x96e3bc)) {
            transfer_counts_fit();
            const int player = I(0x6d2c68);
            const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4);
            const int scroll = I(0x9965b8);
            const auto full = [&](int f) {
                return f > 0 && field<int32_t>(game_.fleet(f), 0x78) <= field<int32_t>(game_.fleet(f), 0x5c);
            };
            for (int kind = 1; kind < 4; kind++)
                for (int d = 1; d <= n; d++) {
                    const int ca = transfer_a_[static_cast<std::size_t>(d)], cb = transfer_b_[static_cast<std::size_t>(d)];
                    if (!(ca > 0 || cb > 0) || transfer_row_kind(d) != kind)
                        continue;
                    if (scroll <= rows && rows < scroll + 8 && B(0xb821da)) {
                        const int colour = kind == 1 ? 3 : kind == 2 ? 7 : 1;
                        uint8_t* r = const_cast<uint8_t*>(design(player, d));
                        std::string name = design_name(player, d);
                        if (field<int32_t>(r, 0x1c) > 0)
                            name = name + " (" + game_.text.get(2, 4, 1) + ")";
                        const int k = rows - scroll;
                        const int x = (k % 2) * 0x81, y = (k / 2) * 0x46;
                        text_.draw(name.c_str(), x + 0x5b, y + 0x7c, 0x19, 2, 7, colour);
                        text_.draw(name.c_str(), x + 0x1a3, y + 0x7c, 0x19, 2, 7, colour);
                        text_.draw(std::to_string(ca).c_str(), x + 0x5b, y + 0x70, 0xe, 2, 7, kind == 3 && full(a) ? 6 : 1);
                        text_.draw(std::to_string(cb).c_str(), x + 0x1a3, y + 0x70, 0xe, 2, 7, kind == 3 && full(b) ? 6 : 1);
                    }
                    rows++;
                }
        }
    }
    I(0x982d20) = rows; // g_Transfer_RowCount
    B(0x96e32c) = 0;    // g_Transfer_Recount
    B(0x999f70) = 0;    // g_FleetContentsChanged
    B(0x982d2c) = 0;    // g_UI_PlayerFleetsChanged
}

// Starmap_DrawMinimap (0x5c1210), while the space battle's entry is below 1 and no
// screen change, animation or demo model loop is on: the map's -300..300 in the box
// (274..366, 388..453) as x' = -x * s / 100 / 3 * 92 / 2 + 320, y' = y * s / 100 / 3 *
// 65 / 2 + 420 with s = entry * 8 + 1. Each fleet seen (or every one with the cheat)
// a 2 x 1 box in its owner's colour, each known planet a 2 x 2 box (colour 0xc
// unowned), faded out with the battle's entry, the selected one blinking (g_UI_
// Pulse100). Then the view's outline: the screen corners at y 20 and 480 on the map's
// plane (Camera_ScreenToWorld, given pixels that it scales again: off at other
// sizes than 640 x 480), kept while the battle's entry runs; four lines clipped to the
// box.
void Starmap::draw_minimap()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float p = F(0xb821f4); // g_SpaceBattle_EnterProgress
    if (!(p < 1.0f) || B(0x96e40c) || B(0x990a61) || (B(0x99c68e) && !(I(0xbc9658) == 3 && !B(0xb821c9))))
        return;
    const int player = I(0x6d2c68);
    const auto mx = [&](float x) {
        const long double s = static_cast<long double>(p) * 8.0L + 1.0L;
        return static_cast<float>((((-(s * x)) / 100.0L) / 3.0L) * 92.0L / 2.0L + 320.0L);
    };
    const auto my = [&](float y) {
        const long double s = static_cast<long double>(p) * 8.0L + 1.0L;
        return static_cast<float>((((s * y) / 100.0L) / 3.0L) * 65.0L / 2.0L + 420.0L);
    };
    const auto inside = [](float x, float y) { return 274.0f < x && x < 366.0f && 388.0f < y && y < 453.0f; };
    const auto alpha = [&](bool selected) {
        long double v = 1.0L - static_cast<long double>(p);
        if (selected)
            v = v * static_cast<float>(I(0x993164)) * 255.0L / 100.0L;
        else
            v = v * 255.0L;
        return static_cast<int>(v); // __ftol
    };
    for (int i = 1; i <= I(0x993a58); i++) { // g_FleetCount
        const uint8_t* f = game_.fleet(i);
        if (f[0x15] == 0xff)
            continue;
        if (!((((f[0x53] & 1) || I(0xba3400) || f[0x19 + player]) && !(f[0x18] & 1)) || B(0x99c68c)))
            continue;
        const float x = mx(field<float>(const_cast<uint8_t*>(f), 0x30)), y = my(field<float>(const_cast<uint8_t*>(f), 0x34));
        if (inside(x, y))
            draw_.box(static_cast<int>(x - 1.0f), static_cast<int>(y - 1.0f), 2, 1, f[0x15] + 0xf,
                      alpha(i == I(0x990c24) && I(0x999f5c) == 2), false);
    }
    for (int i = 1; i <= I(0x6d2cf4); i++) { // g_MaxPlanets_Global
        const uint32_t P = planet(i);
        if (!(m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || B(0x99c68c)))
            continue;
        const float x = mx(m.at<float>(P + 0x18)), y = my(m.at<float>(P + 0x1c));
        if (inside(x, y)) {
            const int owner = m.at<uint8_t>(P + 0x20);
            draw_.box(static_cast<int>(x - 1.0f), static_cast<int>(y - 1.0f), 2, 2, owner == 0 ? 0xc : owner + 0xf,
                      alpha(i == I(0x982960) && I(0x999f5c) == 1), false);
        }
    }
    const int W = I(0x830794), H = I(0x830790);
    float tl[2], tr[2], bl[2], br[2];
    if (p == 0.0f) {
        float o[3];
        const float top = (static_cast<float>(H - 1) * 20.0f) / 479.0f, bottom = (static_cast<float>(H - 1) * 480.0f) / 479.0f;
        const float right = (static_cast<float>(W - 1) * 640.0f) / 639.0f;
        screen_to_world(0, top, 0, o);
        tl[0] = o[1], tl[1] = o[2];
        screen_to_world(right, top, 0, o);
        tr[0] = o[1], tr[1] = o[2];
        screen_to_world(0, bottom, 0, o);
        bl[0] = o[1], bl[1] = o[2];
        screen_to_world(right, bottom, 0, o);
        br[0] = o[1], br[1] = o[2];
        F(0xb15e58) = bl[0]; // g_Minimap_ViewBottomLeftX / Y
        F(0xb15e5c) = bl[1];
    } else {
        tl[0] = F(0xb15e60), tl[1] = F(0xb15e64);
        tr[0] = F(0xb18ef8), tr[1] = F(0xb18efc);
        bl[0] = F(0xb15e58), bl[1] = F(0xb15e5c);
        br[0] = F(0xb18ef0), br[1] = F(0xb18ef4);
    }
    const auto vx = [&](float x) {
        const long double s = static_cast<long double>(p) * 8.0L + 1.0L;
        return static_cast<float>((((x * s) / -100.0L) / 3.0L) * 92.0L / 2.0L + 320.0L);
    };
    I(0x993a30) = (W * 0x112 - 0x112) / 0x27f; // g_Viewport_Left
    I(0x993a2c) = (W * 0x16d - 0x16d) / 0x27f; // g_Viewport_Right
    I(0x993a60) = (H * 0x184 - 0x184) / 0x1df; // g_Viewport_Top
    I(0x993a5c) = (H * 0x1c4 - 0x1c4) / 0x1df; // g_Viewport_Bottom
    I(0x993f2c) = I(0x993a2c) - I(0x993a30) + 1;
    I(0x993f10) = I(0x993a5c) - I(0x993a60) + 1;
    F(0xb15e60) = tl[0], F(0xb15e64) = tl[1];
    F(0xb18ef0) = br[0], F(0xb18ef4) = br[1];
    F(0xb18ef8) = tr[0], F(0xb18efc) = tr[1];
    const float x1 = vx(tl[0]), y1 = my(tl[1]), x2 = vx(tr[0]), y2 = my(tr[1]);
    const float x3 = vx(bl[0]), y3 = my(bl[1]), x4 = vx(br[0]), y4 = my(br[1]);
    const auto glow = [&] { return static_cast<uint32_t>(static_cast<int>((1.0L - static_cast<long double>(p)) * 255.0L)); };
    draw_.line(x1, y1, x2, y2, 1.0f, glow());
    draw_.line(x1, y1, x3, y3, 1.0f, glow());
    draw_.line(x3, y3, x4, y4, 1.0f, glow());
    draw_.line(x2, y2, x4, y4, 1.0f, glow());
    I(0x993a30) = 0;
    I(0x993a60) = 0;
    I(0x993a2c) = (W * 0x27f - 0x27f) / 0x27f;
    I(0x993a5c) = (H * 0x1df - 0x1df) / 0x1df;
    I(0x993f2c) = I(0x993a2c) + 1;
    I(0x993f10) = I(0x993a5c) + 1;
}

// The transfer's (Starmap_UpdateSceneObjects) and the fleet panel's (FleetPanel_
// UpdateModels) frames in g_FleetPanel_Panels: two columns (the fleet panel's right
// one split in two), four title bars, the scroll bar's track (6) and its thumb (6
// again), each panel's colour from its brightness (+0x168).
void Starmap::panel_frames(int kind, int rows)
{
    Memory& m = game_.mem;
    const auto draw = [&](int i, float x, float y, float w, float h) {
        const float b = m.at<float>(kFleetPanels + 0x168 + static_cast<uint32_t>(i) * 4);
        prims_.set_panel(i, kFleetPanels, x, y, w, h, false, {0, b * 54.0f, b * 90.0f, 100}, {0, b * 60.0f, b * 110.0f, 70}, 0.005f,
                         0.005f);
    };
    draw(0, 28, 27, 273, 334);
    if (kind == 1) {
        draw(1, 338, 27, 273, 334);
        draw(2, 30, 29, 269, 17);
        draw(3, 30, 342, 269, 17);
        draw(4, 340, 29, 269, 17);
        draw(5, 340, 342, 269, 17);
    } else if (kind == 0) {
        draw(1, 338, 186, 273, 175);
        draw(2, 338, 27, 273, 152);
        draw(3, 30, 29, 269, 17);
        draw(4, 30, 342, 269, 17);
        draw(5, 340, 188, 269, 17);
    } else {
        draw(1, 338, 186, 273, 175);
        draw(2, 338, 27, 273, 152);
        draw(3, 30, 29, 269, 17);
        draw(4, 340, 188, 269, 17);
    }
    int h, off;
    if (rows < 9) {
        h = 0x14b;
        off = 0;
    } else {
        h = static_cast<int>(0xa58LL / rows);
        off = ((0x14b - h) * m.at<int32_t>(0x9965b8)) / (rows - 8);
    }
    if (0x14b < off + h) {
        const int e = (off + h - 0x14b) / 2;
        h -= e;
        off -= e;
    }
    const int bar = kind == 2 ? 5 : 6;
    draw(bar, 306, 29, 28, 333);
    draw(bar, 310, static_cast<float>(off + 0x22), 20, static_cast<float>(h - 8));
}

// The current planet's tank stacks (owner -planet, design not 0x7fff), in order.
std::vector<int> Starmap::planet_tank_stacks()
{
    Memory& m = game_.mem;
    std::vector<int> out;
    const int cur = m.at<int32_t>(0x982960);
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) {
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        if (m.at<int16_t>(S + 2) != 0x7fff && m.at<int16_t>(S) == -cur)
            out.push_back(s);
    }
    return out;
}

// TankInfo_ShowRowModel (0x5a9410) and TankInfo_ShowSelectedModel (0x5a9800): a
// stack's chassis model (g_Starmap_TankModels, chassis - 0x13) at 0.04 in row k's
// place (or 0.1 at (150, -150) for the selection), with the texture of its kind and
// the player's colours (capped at 10), turned 90 degrees then -0.5 about x; a row's
// model also forced to flag 0x1000. A new model takes the callback objects off and
// puts them back after (not while a screen animation or switch is under way, when a
// row's model waits). Each
// frame it turns (k % 3 + 1) * 0.03 (0.03 for the selection) about (0, cos -0.5,
// sin -0.5), shown unless an animation, switch or transition is under way.
void Starmap::tank_info_model(int row, int stack)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const bool selected = row < 0;
    int& shown = selected ? I(0xb4a018) : I(0xb49ff0 + static_cast<uint32_t>(row) * 4);
    Handle& h = selected ? tank_selected_ : tank_rows_[static_cast<std::size_t>(row)];
    if (stack == -1) {
        if (shown != -1) {
            Scene::unregister(h);
            shown = -1;
        }
        return;
    }
    const int owner = m.at<uint8_t>(planet(I(0x982960)) + 0x20);
    const uint8_t* r = design(owner, m.at<int16_t>(0x999fa0 + static_cast<uint32_t>(stack) * 8 + 2));
    const int kind = field<int32_t>(const_cast<uint8_t*>(r), 0x44) - 0x13;
    const bool busy = B(0x96e40c) || B(0x990a61); // g_UI_AnimInProgress, g_ViewSwitchPending
    if (shown != kind && (selected || !busy)) { // (a row's waits while busy)
        if (!busy) {
            Scene::unregister(layer2_);
            Scene::unregister(layer3_);
            Scene::unregister(texts_);
            Scene::unregister(fleet_cb_);
            Scene::unregister(planet_cb_);
        }
        if (shown != -1)
            Scene::unregister(h);
        const std::shared_ptr<Model> mdl = kind >= 0 && kind < 5 ? tank_models_[static_cast<std::size_t>(kind)] : nullptr;
        h = scene_.create_scaled(mdl, scene_.world_model(), selected ? 0.1f : 0.04f);
        if (!selected) {
            Scene::set_rotation(h, 1.57075f, 0, 0);
            Scene::set_world(h, false);
            Scene::set_position(h, static_cast<float>((row % 2) * 0x81 - 0xe5), static_cast<float>((row / 2) * 0x46 - 0x9c), -600.0f);
            shown = kind;
            const float axis[3] = {1, 0, 0};
            Scene::rotate_local(h, axis, -0.5f);
            Scene::force_on(h, 0x1000);
        }
        const std::string saved = assets_.texture_folder;
        assets_.texture_folder = "textures\\colony\\";
        Handle sub = Scene::sub_object(h, 0);
        int player = I(0x6d2c68);
        if (player > 10)
            player = 10;
        static const char* const kTank[5] = {"kerekes", "kozep", "lebeg", "lanc", "aknarak"};
        if (kind >= 0 && kind < 5)
            Scene::set_texture(sub, assets_.load_texture(std::string("tankok\\") + kTank[kind] + std::to_string(player) + ".bmp"));
        assets_.texture_folder = saved;
        if (selected) {
            Scene::set_rotation(h, 1.57075f, 0, 0);
            Scene::set_world(h, false);
            Scene::set_position(h, 150.0f, -150.0f, -600.0f);
            shown = kind;
            const float axis[3] = {1, 0, 0};
            Scene::rotate_local(h, axis, -0.5f);
        }
        if (!busy)
            add_callback_objects();
    }
    const float axis[3] = {0, static_cast<float>(std::cos(-0.5)), static_cast<float>(std::sin(-0.5))};
    Scene::rotate_local(h, axis, selected ? 0.03f : static_cast<float>(static_cast<double>(static_cast<float>(row % 3 + 1)) * 0.03));
    Scene::set_hidden(h, busy || B(0x99c580));
}

// TankInfo_UpdateModels (0x5a9d30): closed, every model goes (once); open, the 8
// rows from the scroll get their stacks' models and the selected row the large one;
// g_TankInfo_RowCount is the planet's stacks, or 0 when the scroll is past them (then
// the selected model goes).
void Starmap::tank_info_models()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(0xb800a1)) {
        if (B(0xad6af8)) { // g_TankInfo_ModelsActive
            for (int k = 0; k < 8; k++)
                tank_info_model(k, -1);
            tank_info_model(-1, -1);
        }
        B(0xad6af8) = 0;
        return;
    }
    if (!B(0xad6af8))
        for (uint32_t k = 0; k < 8; k++)
            I(0xb49ff0 + k * 4) = -1;
    B(0xad6af8) = 1;
    const std::vector<int> stacks = planet_tank_stacks();
    const int scroll = I(0xb80754);
    int k = 0;
    for (; k < 8 && scroll + k < static_cast<int>(stacks.size()); k++) {
        const int s = stacks[static_cast<std::size_t>(scroll + k)];
        tank_info_model(k, s);
        if (k == I(0xad5bc4) - scroll)
            tank_info_model(-1, s);
    }
    for (; k < 8; k++)
        tank_info_model(k, -1);
    I(0xb80094) = scroll < static_cast<int>(stacks.size()) ? static_cast<int>(stacks.size()) : 0;
    if (I(0xb80094) == 0)
        tank_info_model(-1, -1);
}

// TankInfo_DrawList (0x5a9b70), after FleetPanel_DrawGroups: the planet's name, the 8
// stacks from the scroll (the design's name and the count, colour 2 when selected,
// else 1) and the selected one's details (TankInfo_DrawDetails 0x5a8f10, as the fleet
// panel's but with the texts at 0x181 and the speed ftol(+0x3c) as it is).
void Starmap::tank_info_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(0xb800a1))
        return;
    const uint32_t P = planet(I(0x982960));
    text_.draw(mem_cstr(m, P, 0x20).c_str(), 0x9c, 0x20, 0x13, 3, 7, 3);
    const int owner = m.at<uint8_t>(P + 0x20);
    const std::vector<int> stacks = planet_tank_stacks();
    const int scroll = I(0xb80754), sel = I(0xad5bc4);
    for (int k = 0; k < 8 && scroll + k < static_cast<int>(stacks.size()); k++) {
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(stacks[static_cast<std::size_t>(scroll + k)]) * 8;
        uint8_t* r = const_cast<uint8_t*>(design(owner, m.at<int16_t>(S + 2)));
        const int col = k == sel - scroll ? 2 : 1;
        const int x = (k % 2) * 0x81, y = (k / 2) * 0x46;
        text_.draw(std::string(reinterpret_cast<const char*>(r), strnlen(reinterpret_cast<const char*>(r), 0x84)).c_str(), x + 0x5b, y + 0x7c, 0x19, 2, 7, col);
        text_.draw(std::to_string(m.at<int32_t>(S + 4)).c_str(), x + 0x74, y + 0x72, 4, 2, 7, col);
        if (k != sel - scroll)
            continue;
        // TankInfo_DrawDetails
        const int size = field<int16_t>(r, 0x40), chassis = field<int32_t>(r, 0x44);
        int ty = 0xd4;
        for (int slot = 1; slot <= design_count_slots(game_, size, chassis); slot++, ty += 0xc) {
            const int it = r[0x50 + slot];
            if (it == 0) {
                text_.draw(game_.text.get(2, 5, 5).c_str(), 0x1e5, ty, 5, 2, 4, 2);
                continue;
            }
            text_.draw(item_name(game_, it).c_str(), 0x1e5, ty, 0x10, 2, 4, 3);
            int cap = m.at<uint8_t>(0x982d5c + static_cast<uint32_t>(it) * 0x114);
            if (design_slot_capacity(game_, size, chassis, slot) < cap)
                cap = design_slot_capacity(game_, size, chassis, slot);
            const int n = r[0x5d + slot];
            if (n == 0)
                text_.draw("-", 0x254, ty, 2, 2, 4, 6);
            else
                text_.draw(std::to_string(n).c_str(), 599 - ((2 - (n < 10 ? 1 : 0)) * 6) / 2, ty, 2, 2, 4, cap <= n ? 0x22 : 3);
        }
        std::string name(reinterpret_cast<const char*>(r), strnlen(reinterpret_cast<const char*>(r), 0x84));
        if (field<int32_t>(r, 0x1c) > 0)
            name += " (" + game_.text.get(2, 4, 5) + ")";
        text_.draw(name.c_str(), 0x1d8, 0xc1, 0x1f, 2, 7, 2);
        text_.draw(game_.text.get(2, 5, 6).c_str(), 0x1a4, 0xd4, 0xf, 2, 7, 1);
        text_.draw(game_.text.get(2, 5, 7).c_str(), 0x181, 0xf8, 0xf, 2, 7, 1);
        text_.draw(game_.text.get(2, 5, 8).c_str(), 0x181, 0x104, 0xf, 2, 7, 1);
        text_.draw(game_.text.get(2, 5, 9).c_str(), 0x181, 0x110, 0xf, 2, 7, 1);
        const bool ship = field<int16_t>(r, 0x16) == 1 && r[0x36] == 0;
        if (ship)
            text_.draw(game_.text.get(2, 5, 10).c_str(), 0x181, 0x11c, 0xf, 2, 7, 1);
        text_.draw(item_name(game_, field<int32_t>(r, 0x48)).c_str(), 400, 0xe0, 0x10, 2, 7, 2);
        text_.draw(std::to_string(field<int32_t>(r, 0x30)).c_str(), 0x1b3, 0xf8, 5, 2, 7, 2);
        text_.draw(std::to_string(field<int32_t>(r, 0x2c)).c_str(), 0x1b3, 0x104, 5, 2, 7, 2);
        text_.draw(std::to_string(static_cast<int>(field<float>(r, 0x3c))).c_str(), 0x1b3, 0x110, 5, 2, 7, 2);
        if (ship)
            text_.draw(std::to_string(static_cast<int8_t>(r[0x28])).c_str(), 0x1b3, 0x11c, 5, 2, 7, 2);
    }
}

// A unit's model as the transfer and the fleet panel place it: the chassis's model
// (g_ChassisModels + chassis * 0x38) from its folder (+0x34: 0 and 2 talalmanyok, 1
// spacewar, 3 colony; the folders stay set), a ship's size digit from design +0x40
// (a char: past 0x4f it wraps negative and is not capped at '8'), at 0.04 in view
// space at z -600, turned 90 degrees then -0.5 about x; a tank (chassis above 0x12)
// with the texture of its kind and the current fleet's owner (capped at 10).
std::shared_ptr<Model> Starmap::place_unit_model(int chassis, int size, Handle& h)
{
    Memory& m = game_.mem;
    const int folder = m.at<int32_t>(0x70b76c + static_cast<uint32_t>(chassis) * 0x38); // g_ChassisModels_Folder
    if (folder == 0 || folder == 2) {
        assets_.texture_folder = "textures\\talalmanyok\\";
        assets_.vector_folder = "vector\\talalmanyok\\";
    }
    if (folder == 1) {
        assets_.vector_folder = "vector\\spacewar\\";
        assets_.texture_folder = "textures\\spacewar\\";
    }
    if (folder == 3) {
        assets_.texture_folder = "textures\\colony\\";
        assets_.vector_folder = "vector\\colony\\";
    }
    std::string name = mem_cstr(m, 0x70b738 + static_cast<uint32_t>(chassis) * 0x38, 0x34); // g_ChassisModels
    if (folder == 1 && chassis < 0xc && name.size() > 4) {
        int8_t c = static_cast<int8_t>(static_cast<int8_t>(size) + '0');
        if (c > '8')
            c = '8';
        name[4] = static_cast<char>(c);
    }
    // (the loaded model's +0x14 record, its +0x10 cleared: not modelled)
    auto mdl = scene_.load_model(name);
    h = scene_.create_scaled(mdl, scene_.world_model(), 0.04f);
    if (chassis > 0x12) {
        const std::string saved = assets_.texture_folder;
        assets_.texture_folder = "textures\\colony\\";
        Handle sub = Scene::sub_object(h, 0);
        int owner = game_.fleet(m.at<int32_t>(0x990c24))[0x15]; // (g_Fleets)
        if (owner >= 0xb)
            owner = 10;
        static const char* const kTank[5] = {"kerekes", "kozep", "lebeg", "lanc", "aknarak"};
        const int t = chassis - 0x13;
        if (t >= 0 && t < 5)
            Scene::set_texture(sub, assets_.load_texture(std::string("tankok\\") + kTank[t] + std::to_string(owner) + ".bmp"));
        assets_.texture_folder = saved;
    }
    Scene::set_rotation(h, 1.57075f, 0, 0);
    Scene::set_world(h, false);
    Scene::set_position(h, 0, 0, -600.0f);
    const float axis[3] = {1, 0, 0};
    Scene::rotate_local(h, axis, -0.5f);
    return mdl;
}

// Starmap_UpdateProductionPanel's preview model for the current planet's ship (or
// tank) queue: the queue's design's chassis model from its folder (a spacewar ship
// below chassis 0xc gets g_Empire_Race[design +0x40] + '0' as its fifth letter, a
// spacewar tank the player's race; capped at '8'), twice under the unit group: the
// fade-in at z -1600 and the fade-out at -1595 (flag 0x40 forced on); a ship at 0.375
// at x -540, a tank at 0.28 at x 540, both at y -350, turned 90 degrees then -0.5
// about x; a tank (chassis above 0x12) with its kind's texture and the planet owner's
// (capped at 10). Then the turn the last removal saved (100.0: none yet, so the
// fade-in's own is saved).
void Starmap::production_preview(bool tank)
{
    Memory& m = game_.mem;
    const uint32_t r = planet(m.at<int32_t>(0x982960));
    const int owner = m.at<uint8_t>(r + 0x20);
    const int d = m.at<int16_t>(r + (tank ? 0x80 : 0x78));
    uint8_t* rec = design(owner, d);
    const int chassis = field<int32_t>(rec, 0x44);
    if (tank)
        m.at<int32_t>(0x70b3a0) = d; // g_Starmap_TankModelDesign_NeverRead
    else
        m.at<int32_t>(0x70b3a4) = chassis; // g_Starmap_ShipModelChassis_NeverRead
    const int folder = m.at<int32_t>(0x70b76c + static_cast<uint32_t>(chassis) * 0x38); // g_ChassisModels_Folder
    if (folder == 0 || folder == 2) {
        assets_.texture_folder = "textures\\talalmanyok\\";
        assets_.vector_folder = "vector\\talalmanyok\\";
    }
    if (folder == 1) {
        assets_.vector_folder = "vector\\spacewar\\";
        assets_.texture_folder = "textures\\spacewar\\";
    }
    if (folder == 3) {
        assets_.texture_folder = "textures\\colony\\";
        assets_.vector_folder = "vector\\colony\\";
    }
    std::string name = mem_cstr(m, 0x70b738 + static_cast<uint32_t>(chassis) * 0x38, 0x34); // g_ChassisModels
    if (folder == 1 && (tank || chassis < 0xc) && name.size() > 4) {
        const int who = tank ? m.at<int32_t>(0x6d2c68) : field<int16_t>(rec, 0x40);
        int8_t c = static_cast<int8_t>(static_cast<int8_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(who))) + '0'); // g_Empire_Race
        if (c > '8')
            c = '8';
        name[4] = static_cast<char>(c);
    }
    // LoadModelXVB_2 (the loaded model's +0x14 record, its +0x10 cleared: not modelled)
    auto mdl = scene_.load_model(name);
    const float scale = tank ? 0.28f : 0.375f;
    const float x = tank ? 540.0f : -540.0f;
    Handle& in = tank ? tank_fade_in_ : ship_fade_in_;
    Handle& out = tank ? tank_fade_out_ : ship_fade_out_;
    const float axis[3] = {1, 0, 0};
    for (int k = 0; k < 2; k++) {
        Handle& h = k == 0 ? in : out;
        h = scene_.create_scaled(mdl, unit_group_.get(), scale);
        if (tank && chassis > 0x12) {
            const std::string saved = assets_.texture_folder;
            assets_.texture_folder = "textures\\colony\\";
            Handle sub = Scene::sub_object(h, 0);
            int o = owner;
            if (o >= 0xb)
                o = 10;
            static const char* const kTank[5] = {"kerekes", "kozep", "lebeg", "lanc", "aknarak"};
            const int t = chassis - 0x13;
            // (a chassis past 0x17 would format whatever the name buffer held)
            if (t >= 0 && t < 5)
                Scene::set_texture(sub, assets_.load_texture(std::string("tankok\\") + kTank[t] + std::to_string(o) + ".bmp"));
            assets_.texture_folder = saved;
        }
        Scene::set_rotation(h, 1.57075f, 0, 0);
        Scene::set_world(h, false);
        Scene::set_position(h, x, -350.0f, k == 0 ? -1600.0f : -1595.0f);
        Scene::rotate_local(h, axis, -0.5f);
        if (k == 1)
            Scene::force_on(h, 0x40);
        Scene::force_on(h, 0x1000);
    }
    const uint32_t saved = tank ? 0xad9234 : 0xb101c0; // g_Starmap_TankModelSavedMatrix / Ship
    if (m.at<uint32_t>(saved) == 0x42c80000) {
        for (int i = 0; i < 9; i++)
            m.at<float>(saved + static_cast<uint32_t>(i) * 4) = in->rot[i]; // GetObjectMatrix
    } else {
        for (int i = 0; i < 9; i++) { // Object_SetRotationMatrix
            in->rot[i] = m.at<float>(saved + static_cast<uint32_t>(i) * 4);
            out->rot[i] = m.at<float>(saved + static_cast<uint32_t>(i) * 4);
        }
    }
}

// Starmap_UpdateProductionPanel (0x5a7710), each frame: the queue parts' textures
// (the repeat flags, the tanks' load-into-fleet flags; the parts are sub-scenes, so
// SetObjectTexture leaves them as they are), the preview models removed (their turn
// saved) or made as asked, then each shown pair turns 0.05 about (0, cos -0.5, sin
// -0.5) and cross-fades by its queue's progress (held in 0.05..0.95); in a screen
// change (not while drawing for the capture) both are hidden.
void Starmap::update_production_panel()
{
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const uint32_t r = planet(m.at<int32_t>(0x982960));
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < 4; k++)
            Scene::set_texture(production_parts_[static_cast<std::size_t>(3 + (k + i * 4) * 4)],
                               production_tex_[m.at<uint8_t>(r + 0x90 + static_cast<uint32_t>(i * 4 + k)) ? 2 : 0]);
    for (int i = 0; i < 4; i++)
        Scene::set_texture(production_parts_[static_cast<std::size_t>(18 + i * 4)],
                           production_tex_[m.at<uint8_t>(r + 0xb1 + static_cast<uint32_t>(i)) ? 2 : 1]);
    const auto remove = [&](Handle& in, Handle& out, uint32_t saved) {
        if (in)
            for (int i = 0; i < 9; i++)
                m.at<float>(saved + static_cast<uint32_t>(i) * 4) = in->rot[i]; // GetObjectMatrix
        Scene::unregister(in);
        Scene::unregister(out);
        // (UnregisterObject_ByID on the mesh: the model goes with its objects)
    };
    if (B(0xb7bb70)) { // g_Starmap_ShipModelRemove
        remove(ship_fade_in_, ship_fade_out_, 0xb101c0);
        B(0xb7bb70) = 0;
        B(0xb49fe0) = 0;                   // g_Starmap_ShipModelShown
        m.at<int32_t>(0x70b3a4) = -1;      // g_Starmap_ShipModelChassis_NeverRead
    }
    if (B(0xad3e90)) { // g_Starmap_TankModelRemove
        remove(tank_fade_in_, tank_fade_out_, 0xad9234);
        B(0xad3e90) = 0;
        B(0xb0e258) = 0;                   // g_Starmap_TankModelShown
        m.at<int32_t>(0x70b3a0) = -1;      // g_Starmap_TankModelDesign_NeverRead
    }
    if (B(0xb7bba8) && m.at<int16_t>(r + 0x80) != 0) { // g_Starmap_TankModelCreate
        production_preview(true);
        B(0xb0e258) = 1;
        B(0xb7bba8) = 0;
    }
    if (B(0xad6b08)) { // g_Starmap_ShipModelCreate
        if (m.at<int16_t>(r + 0x78) == 0) {
            // GameLog "Valami szivas volt a PrShipAdd-dal" (the flag stays)
        } else {
            production_preview(false);
            B(0xad6b08) = 0;
            B(0xb49fe0) = 1;
        }
    }
    const bool hide = m.at<uint8_t>(0x99c580) && !m.at<uint8_t>(0xad2bb0);
    const auto turn = [&](Handle& in, Handle& out, uint32_t progress) {
        const float axis[3] = {0, static_cast<float>(std::cos(-0.5)), static_cast<float>(std::sin(-0.5))};
        Scene::rotate_local(in, axis, 0.05f);
        Scene::rotate_local(out, axis, 0.05f);
        float& p = m.at<float>(progress);
        if (p < 0.05)
            p = 0.05f;
        if (0.95 < p)
            p = 0.95f;
        Scene::set_transparency(in, static_cast<float>(1.0 - static_cast<double>(p)));
        Scene::set_transparency(out, p);
        if (hide) {
            Scene::set_hidden(in, true);
            Scene::set_hidden(out, true);
        }
    };
    if (B(0xb49fe0))
        turn(ship_fade_in_, ship_fade_out_, 0xb80740); // g_Starmap_ShipModelProgress
    if (B(0xb0e258))
        turn(tank_fade_in_, tank_fade_out_, 0xaecaf4); // g_Starmap_TankModelProgress
    assets_.vector_folder = "vector\\starmap\\";
    assets_.texture_folder = "textures\\starmap\\";
}

// Radar_AddOutlineCircle (0x5bc9e0): circle n+1 of at most 400 (+0x14 each from 1:
// x, y, radius, covered, first and last point, owner: a planet, or -fleet) and its
// points (+0xc each from 1, at most 4000: x, y, circle, owner): 8 x k on the circle
// (k 2 below radius 35, 3 below 70, else 4), in k steps of a quarter turn / k / 2
// from half a step, each mirrored into the eight octants.
void Starmap::radar_add_circle(int owner, float x, float y, float r)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (I(0xb18f08) >= 400)
        return;
    const int c = ++I(0xb18f08); // g_RadarOutline_CircleCount
    const uint32_t C = 0xb0e260 + static_cast<uint32_t>(c) * 0x14;
    m.at<float>(C) = x;
    m.at<float>(C + 4) = y;
    m.at<float>(C + 8) = r;
    m.at<uint8_t>(C + 0xc) = 0;
    m.at<int16_t>(C + 0x12) = static_cast<int16_t>(owner);
    int k = r < 70.0f ? (r < 35.0f ? 2 : 3) : 4;
    int last = I(0xad9230) + k * 8; // g_RadarOutline_PointCount
    m.at<int16_t>(C + 0xe) = static_cast<int16_t>(I(0xad9230) + 1);
    if (last > 3999)
        last = 4000;
    m.at<int16_t>(C + 0x10) = static_cast<int16_t>(last);
    // (1.5707963285, the double at 0x67f440, / k / 2)
    const float step = static_cast<float>(1.5707963285 / static_cast<double>(k) / 2.0);
    float a = static_cast<float>(static_cast<long double>(step) / 2.0L);
    for (; k != 0; k--) {
        const float cx = static_cast<float>(static_cast<long double>(std::cos(static_cast<double>(a))) * r);
        const float sy = static_cast<float>(static_cast<long double>(std::sin(static_cast<double>(a))) * r);
        const float px[8] = {cx + x, cx + x, x - cx, x - cx, sy + x, sy + x, x - sy, x - sy};
        const float py[8] = {sy + y, y - sy, sy + y, y - sy, cx + y, y - cx, cx + y, y - cx};
        for (int j = 0; j < 8 && I(0xad9230) < 4000; j++) {
            const int p = ++I(0xad9230);
            const uint32_t P = 0xb01d40 + static_cast<uint32_t>(p) * 0xc;
            m.at<float>(P) = px[j];
            m.at<float>(P + 4) = py[j];
            m.at<int16_t>(P + 0xa) = static_cast<int16_t>(owner);
            m.at<int16_t>(P + 8) = static_cast<int16_t>(c);
        }
        a = static_cast<float>(static_cast<long double>(a) + step);
    }
}

// Radar_UpdateOutline (0x5bc0e0): each uncovered circle against each other uncovered
// one it meets: the other's points inside it (by a margin of 1 on the squared
// radius) are struck off, or all of them, and the other covered, when it lies wholly
// inside (radius larger and the centres nearer than the radii's difference, by 1).
// Two planet circles of the same radius whose centres are within it give an arc of
// this one: about the direction to the other, half-width acos(d / 2 / r). With more
// than two arcs, a sweep from one of them (the one past which the last arc starts,
// last found: the comparison is always with the last arc) over the arcs it meets;
// round the full turn, this circle is covered and its points struck off. Then the
// points left become set 2's sprites (at most 999: planets' red, fleets' blue, faded
// by g_Starmap_ZoomOutLevel), the zoom fade (1 up to zoom 580, to 0 at 590), and
// the rings: a planet circle's on its planet, a fleet circle's (the uncovered ones
// in turn) placed and sized; shown, faded, and hidden again when zoomed in all the
// way; the fleet rings not used hidden.
void Starmap::radar_update_outline()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto circle = [](int i) { return 0xb0e260 + static_cast<uint32_t>(i) * 0x14; };
    const auto strike = [&](uint32_t C) { // the circle's points' circle fields cleared
        int first = m.at<uint16_t>(C + 0xe);
        const int last = m.at<uint16_t>(C + 0x10);
        I(0xad6b10) = first; // g_RadarOutline_PointIter
        if (first <= last) {
            I(0xad6b10) = last + 1;
            for (; first <= last; first++)
                m.at<int16_t>(0xb01d48 + static_cast<uint32_t>(first) * 0xc) = 0;
        }
    };
    for (int a = 1; a <= I(0xb18f08); a++) {
        const uint32_t A = circle(a);
        if (B(A + 0xc))
            continue;
        if (m.at<int16_t>(A + 0x12) == 0x1f && !(B(0xb101b4) & 1)) {
            B(0xb101b4) |= 1;
            I(0xad2bc0) = a; // g_RadarOutline_Planet31Circle_Unused
        }
        const float R = F(A + 8), ax = F(A), ay = F(A + 4);
        const float R2sq = R * R;
        int arcs = 0;
        for (int b = 1; b <= I(0xb18f08); b++) {
            const uint32_t Bc = circle(b);
            if (B(A + 0xc) || B(Bc + 0xc) || b == a)
                continue;
            const float dx = F(Bc) - ax, dy = F(Bc + 4) - ay, r2 = F(Bc + 8);
            const float d2 = static_cast<float>(static_cast<long double>(dy) * dy + static_cast<long double>(dx) * dx);
            const float sum = r2 + R;
            if (static_cast<long double>(sum) * sum < d2)
                continue;
            bool partial = R <= r2;
            if (!partial) {
                const float diff = R - r2;
                partial = static_cast<long double>(diff) * diff + 1.0L <= static_cast<long double>(d2);
            }
            if (partial) {
                int first = m.at<uint16_t>(Bc + 0xe);
                const int last = m.at<uint16_t>(Bc + 0x10);
                I(0xad6b10) = first;
                if (first <= last) {
                    I(0xad6b10) = last + 1;
                    for (; first <= last; first++) {
                        const uint32_t P = 0xb01d40 + static_cast<uint32_t>(first) * 0xc;
                        if (m.at<int16_t>(P + 8) == 0)
                            continue;
                        const float px = F(P) - ax, py = F(P + 4) - ay;
                        if (!(static_cast<long double>(R2sq) - 1.0L < static_cast<long double>(py) * py + static_cast<long double>(px) * px))
                            m.at<int16_t>(P + 8) = 0;
                    }
                }
            } else {
                strike(Bc);
                B(Bc + 0xc) = 1;
            }
            if (d2 <= R2sq && R == r2 && a <= I(0xb18f04) && b <= I(0xb18f04) && static_cast<double>(d2) > 0.01) {
                arcs++;
                const float dist = static_cast<float>(std::sqrt(static_cast<double>(d2)));
                const double c = static_cast<double>(static_cast<long double>(dx) / dist);
                float angle = dy < 0.0f ? static_cast<float>(6.283L - static_cast<long double>(std::acos(c))) : static_cast<float>(std::acos(c));
                const float half = static_cast<float>(std::acos(static_cast<double>(static_cast<long double>(dist) / 2.0L / R)));
                if (half > angle)
                    angle = static_cast<float>(static_cast<long double>(angle) + 6.283L);
                F(0xb18bc8 + static_cast<uint32_t>(arcs) * 4) = angle - half; // g_RadarOutline_ArcStart
                F(0xb7fd70 + static_cast<uint32_t>(arcs) * 4) = half + angle; // the arc's end
                if (!(B(0xb101b4) & 2)) {
                    B(0xb101b4) |= 2;
                    I(0xad2ba8) = arcs; // g_RadarOutline_FirstArcCount_Unused
                }
            }
        }
        if (arcs < 3)
            continue;
        const auto start = [&](int i) -> float& { return F(0xb18bc8 + static_cast<uint32_t>(i) * 4); };
        const auto end = [&](int i) -> float& { return F(0xb7fd70 + static_cast<uint32_t>(i) * 4); };
        int best = 1;
        for (int i = 2; i <= arcs; i++)
            if (start(arcs) < start(best))
                best = i;
        F(0xb101e8) = static_cast<float>(static_cast<long double>(start(best)) + 6.283185536L); // g_RadarOutline_ArcSweepEnd
        m.at<uint32_t>(0xb18bc8 + static_cast<uint32_t>(best) * 4) = 0x461c3c00;                // 9999
        F(0xb7bbac) = static_cast<float>(static_cast<long double>(end(best)) + 0.005L);            // g_RadarOutline_ArcSweep
        bool moved;
        do {
            moved = false;
            I(0xaeccac) = arcs + 1; // g_RadarOutline_LoopIndex
            for (int i = 1; i <= arcs; i++)
                if (start(i) <= F(0xb7bbac) && !(end(i) < F(0xb7bbac))) {
                    F(0xb7bbac) = static_cast<float>(static_cast<long double>(end(i)) + 0.005L);
                    m.at<uint32_t>(0xb18bc8 + static_cast<uint32_t>(i) * 4) = 0x461c3c00;
                    moved = true;
                }
        } while (moved);
        if (!(F(0xb7bbac) < F(0xb101e8))) {
            strike(A);
            B(A + 0xc) = 1;
        }
    }
    // the sprites
    const float gs = F(0xb776a4); // g_Starmap_GlobalScale
    I(0xb7bb58) = 0;              // g_RadarOutline_SpriteCount
    for (int p = 1; p <= I(0xad9230); p++) {
        const uint32_t P = 0xb01d40 + static_cast<uint32_t>(p) * 0xc;
        if (I(0xb7bb58) >= 999 || m.at<int16_t>(P + 8) == 0)
            continue;
        const uint32_t S = kSprites2Points + static_cast<uint32_t>(I(0xb7bb58)) * 0x4c;
        F(S) = -F(0xb47ce0) * gs;
        F(S + 4) = (F(P) - F(0xb47ce4)) * gs;
        F(S + 8) = (F(P + 4) - F(0xb47ce8)) * gs;
        const int alpha = static_cast<int>(255.0L - static_cast<long double>(F(0x70bcbc)) * 255.0L);
        m.at<uint32_t>(S + 0xc) = (static_cast<uint32_t>(alpha) << 24) | (p > I(0xb18f00) ? 0x40c0u : 0xff0000u);
        F(S + 0x14) = static_cast<float>(static_cast<double>(gs) * 1.3);
        I(0xb7bb58)++;
    }
    // the zoom fade
    if (F(0x992c6c) > 580.0f) {
        F(0xb18578) = static_cast<float>(1.0L - (static_cast<long double>(F(0x992c6c)) - 580.0L) / 10.0L);
        if (F(0xb18578) < 0.0f)
            F(0xb18578) = 0.0f;
        else if (F(0xb18578) > 1.0f)
            F(0xb18578) = 1.0f;
    } else
        F(0xb18578) = 1.0f;
    const bool option = B(0xb47564) != 0 && radar_rings_.size() == 400;
    const auto fade = [&] { return static_cast<float>(1.0L - static_cast<long double>(F(0xb18578)) * F(0x70bcbc) * 0.1L); };
    const auto ring = [&](int i) { return radar_rings_[static_cast<std::size_t>(i) % 400]; };
    for (I(0xaeccac) = 1; I(0xaeccac) <= I(0xb18f04); I(0xaeccac)++) {
        const uint32_t C = circle(I(0xaeccac));
        if (B(C + 0xc))
            continue;
        const int owner = m.at<int16_t>(C + 0x12);
        if (option) {
            Scene::set_hidden(ring(owner - 1), false);
            Scene::set_transparency(ring(owner - 1), fade());
        }
        if (F(0x70bcbc) == 0.0f && option)
            Scene::set_hidden(ring(owner - 1), true);
    }
    const int n = I(0x993f04);
    int used = 0;
    for (I(0xaeccac) = I(0xb18f04) + 1; I(0xaeccac) <= I(0xb18f08); I(0xaeccac)++) {
        const uint32_t C = circle(I(0xaeccac));
        if (B(C + 0xc))
            continue;
        // (past the 400 objects the original writes on into the memory after them;
        // here the index wraps)
        if (option) {
            Handle h = ring(n + used);
            Scene::set_position(h, -F(0xb47ce0) * gs, (F(C) - F(0xb47ce4)) * gs, (F(C + 4) - F(0xb47ce8)) * gs);
            const float k = static_cast<float>(static_cast<long double>(F(C + 8)) * 0.05L / 50.0L * gs);
            Scene::set_scale(h, k, k, k);
            Scene::set_hidden(h, false);
            Scene::set_transparency(h, fade());
        }
        if (F(0x70bcbc) == 0.0f && option)
            Scene::set_hidden(ring(n + used), true);
        used++;
    }
    I(0xaeccac) = used;
    for (; I(0xaeccac) < 400 - n; I(0xaeccac)++)
        if (option)
            Scene::set_hidden(ring(n + I(0xaeccac)), true);
    I(0xaecd30) = I(0xb7bb58); // g_Starmap_Sprites2_Count
}

// Radar_BuildOutline (0x5bcd20), each frame: each empire's allies (diplomacy relation
// 5, and itself), Radar_UpdateEmpireRanges, the planet rings hidden, then circles for
// the player's allies' planets (in the allies' order): a planet of radar level 1
// owned by that ally, or of level 3 and up whoever owns it (so once per ally), at its
// owner's range for the level; then the player's fleets (not +0x52 & 0x20) and the
// story's radar fleet (not +0x18 & 1) with a radar range (+0x7c); then the outline.
void Starmap::radar_build_outline()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    int count[0x13] = {};
    int allies[0x13][0x13] = {};
    const int empires = I(0x6d2cfc); // g_EmpireCount
    for (int u = 1; u <= empires && u < 0x13; u++)
        for (int v = 1; v <= empires; v++)
            if (m.at<uint8_t>(0x9fc46d + static_cast<uint32_t>(u - 1) * 0x2d2 + static_cast<uint32_t>(v - 1) * 0x26) == 5 || u == v) {
                if (count[u] + 1 < 0x13)
                    allies[u][count[u] + 1] = v;
                count[u]++;
            }
    radar_update_empire_ranges(game_);
    I(0xad9230) = 0;
    I(0xb18f08) = 0;
    if (m.at<uint8_t>(0xb47564) && radar_rings_.size() == 400)
        for (int i = 0; i < I(0x993f04); i++)
            Scene::set_hidden(radar_rings_[static_cast<std::size_t>(i)], true);
    const int player = I(0x6d2c68);
    if (player >= 0 && player < 0x13)
        for (int k = 1; k <= count[player] && k < 0x13; k++) {
            const int ally = allies[player][k];
            for (int i = 1; i <= I(0x6d2cf4); i++) {
                const uint32_t P = planet(i);
                const uint8_t level = m.at<uint8_t>(P + 0x6e);
                const uint8_t owner = m.at<uint8_t>(P + 0x20);
                if (level != 0 && level != 2 && (owner == ally || level > 1))
                    radar_add_circle(i, m.at<float>(P + 0x18), m.at<float>(P + 0x1c),
                                     m.at<float>(0x96f290 + (static_cast<uint32_t>(level) + static_cast<uint32_t>(owner) * 8) * 4));
            }
        }
    I(0xb18f04) = I(0xb18f08); // g_RadarOutline_PlanetCircleCount
    I(0xb18f00) = I(0xad9230); // g_RadarOutline_PlanetPointCount
    for (int f = 1; f <= I(0x993a58); f++) {
        const uint8_t* F = game_.fleet(f);
        float range;
        std::memcpy(&range, F + 0x7c, 4);
        if (((F[0x15] == static_cast<uint32_t>(player) && !(F[0x52] & 0x20)) || (I(0xba13c0) == f && !(F[0x18] & 1))) && 0.0f < range) {
            float x, y;
            std::memcpy(&x, F + 0x30, 4);
            std::memcpy(&y, F + 0x34, 4);
            radar_add_circle(-f, x, y, range);
        }
    }
    radar_update_outline();
}

// FleetPanel_BuildDesignGroups (0x5a5b80): the current fleet's units by design (each
// unit's number), then its tank stacks (the stack's number once per tank), sorted by
// FleetPanel_CompareGroups (0x5a5af0) on the player's designs: by kind (+0x16), small
// craft (+0x36) last, then by design number (no two equal).
void Starmap::fleet_build_groups()
{
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x990c24);
    fleet_groups_.clear();
    const auto group = [&](int d) -> FleetGroup& {
        for (auto& g : fleet_groups_)
            if (g.design == d)
                return g;
        fleet_groups_.push_back({d, {}});
        return fleet_groups_.back();
    };
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) {
        int16_t f, d;
        std::memcpy(&f, game_.fleet_unit(i), 2);
        std::memcpy(&d, game_.fleet_unit(i) + 2, 2);
        if (d != 0x7fff && f == cur)
            group(d).members.push_back(i);
    }
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) {
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        const int16_t f = m.at<int16_t>(S), d = m.at<int16_t>(S + 2);
        if (d == 0x7fff || f != cur)
            continue;
        FleetGroup& g = group(d);
        for (int k = 0; k < m.at<int32_t>(S + 4); k++)
            g.members.push_back(s);
    }
    m.at<int32_t>(0xb82214) = static_cast<int32_t>(fleet_groups_.size()); // g_FleetPanel_GroupCount
    m.at<uint8_t>(0xb821e6) = 1;                                           // g_FleetPanel_GroupsBuilt
    fleet_groups_null_ = fleet_groups_.empty();
    const int player = m.at<int32_t>(0x6d2c68);
    std::sort(fleet_groups_.begin(), fleet_groups_.end(), [&](const FleetGroup& a, const FleetGroup& b) {
        uint8_t* ra = const_cast<uint8_t*>(design(player, a.design));
        uint8_t* rb = const_cast<uint8_t*>(design(player, b.design));
        const int16_t ka = field<int16_t>(ra, 0x16), kb = field<int16_t>(rb, 0x16);
        if (ka != kb)
            return ka < kb;
        const bool sa = field<uint8_t>(ra, 0x36) != 0, sb = field<uint8_t>(rb, 0x36) != 0;
        if (sa != sb)
            return sb;
        return a.design < b.design;
    });
}

// FleetPanel_UpdateModels (0x5a5e20). On g_FleetPanel_Recount the groups are built
// again; a different count or a different design anywhere marks them changed (the
// old groups are kept for that). Changed: every group's object and the cursor model
// go, and the groups (the count stays). Open: the groups built if they are not; then,
// models not ready, the selection reset, the callback objects off, each group's model
// (as the transfer's), the cursor model (group 0's at twice its scale, at 150, -150),
// the callbacks back on. Each frame the 8 groups from the scroll spin in two columns,
// and the frames are drawn.
void Starmap::fleet_panel_models()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(0xb821e5)) { // g_FleetPanel_Recount
        const auto old = fleet_groups_;
        const bool old_null = fleet_groups_null_;
        const int old_count = I(0xb82214);
        fleet_build_groups();
        bool changed = old_count != I(0xb82214);
        if (!changed)
            for (int i = 0; i < old_count; i++)
                if (old[static_cast<std::size_t>(i)].design != fleet_groups_[static_cast<std::size_t>(i)].design)
                    changed = true;
        if (changed) {
            B(0xb821e7) = 1; // g_FleetPanel_GroupsChanged
            B(0xb821e4) = 0; // g_FleetPanel_ModelsReady
            B(0xb821e6) = 0; // g_FleetPanel_GroupsBuilt
            fleet_groups_ = old;
            fleet_groups_null_ = old_null;
            I(0xb82214) = old_count;
        }
        B(0xb821e5) = 0;
    }
    if (B(0xb821e7)) {
        for (auto& h : fleet_objs_) {
            Scene::unregister(h);
            if (B(0xb80758)) { // g_FleetPanel_CursorModelShown (only with a group)
                Scene::unregister(fleet_cursor_);
                B(0xb80758) = 0;
            }
        }
        fleet_objs_.clear();
        fleet_models_.clear(); // (the original never releases them: g_FleetPanel_ReleaseModels_NeverSet)
        fleet_groups_.clear();
        fleet_groups_null_ = true;
        B(0xb821e7) = 0;
    }
    if (!B(0xb821e8)) // g_FleetPanel_Open
        return;
    if (!B(0xb821e6))
        fleet_build_groups();
    const int count = I(0xb82214);
    const int owner = game_.fleet(I(0x990c24))[0x15];
    if (!B(0xb821e4) && B(0xb821e6)) {
        I(0xb821ec) = 0; // g_FleetPanel_SelectedGroup
        I(0x70b444) = 0; // g_FleetPanel_ClickedRow
        B(0xb01d38) = 0; // g_StarmapPopup_FleetUnitMenuOpen
        Scene::unregister(layer2_);
        Scene::unregister(layer3_);
        Scene::unregister(texts_);
        Scene::unregister(fleet_cb_);
        Scene::unregister(planet_cb_);
        fleet_objs_.assign(static_cast<std::size_t>(std::max(count, 0)), Handle{});
        fleet_models_.assign(static_cast<std::size_t>(std::max(count, 0)), nullptr);
        fleet_scales_.assign(static_cast<std::size_t>(std::max(count, 0)), 0.04f);
        for (int i = 0; i < count && i < static_cast<int>(fleet_groups_.size()); i++) {
            uint8_t* r = const_cast<uint8_t*>(design(owner, fleet_groups_[static_cast<std::size_t>(i)].design));
            fleet_models_[static_cast<std::size_t>(i)] =
                place_unit_model(field<int32_t>(r, 0x44), field<int16_t>(r, 0x40), fleet_objs_[static_cast<std::size_t>(i)]);
        }
        if (count != 0) {
            if (B(0xb80758))
                Scene::unregister(fleet_cursor_);
            fleet_cursor_ = scene_.create_scaled(fleet_models_.empty() ? nullptr : fleet_models_[0], scene_.world_model(),
                                                 fleet_scales_.empty() ? 0.08f : fleet_scales_[0] + fleet_scales_[0]);
            B(0xb80758) = 1;
            Scene::set_rotation(fleet_cursor_, 1.57075f, 0, 0);
            Scene::set_world(fleet_cursor_, false);
            Scene::set_position(fleet_cursor_, 150.0f, -150.0f, -600.0f);
            const float axis[3] = {1, 0, 0};
            Scene::rotate_local(fleet_cursor_, axis, -0.5f);
        }
        B(0xb821e4) = 1;
        assets_.vector_folder = "vector\\starmap\\";
        assets_.texture_folder = "textures\\starmap\\";
        add_callback_objects();
    }
    if (!B(0xb821e6) || !B(0xb821e4))
        return;
    const bool shown = !B(0x99c580) || B(0xad2bb0);
    const int scroll = I(0x9965b8);
    for (int i = 0; i < count && i < static_cast<int>(fleet_objs_.size()); i++) {
        Handle h = fleet_objs_[static_cast<std::size_t>(i)];
        Scene::set_hidden(h, true);
        if (scroll - 1 < i && i < scroll + 8 && shown) {
            Scene::set_hidden(h, false);
            const int k = i - scroll;
            Scene::set_position(h, static_cast<float>((k % 2) * 0x81 - 0xe5), static_cast<float>((k / 2) * 0x46 - 0x9c), -600.0f);
            const float axis[3] = {0, static_cast<float>(std::cos(-0.5)), static_cast<float>(std::sin(-0.5))};
            Scene::rotate_local(h, axis, static_cast<float>(static_cast<double>(static_cast<float>(i % 3 + 1)) * 0.03));
        }
    }
    if (shown)
        panel_frames(0, count);
}

void Starmap::add_callback_objects()
{
    Model* world = scene_.world_model();
    fleet_cb_ = scene_.create_empty(world); // g_Starmap_FleetCallbackObject
    fleet_cb_->callback = [this] { fleet_callback(); };
    layer2_ = scene_.create_empty(world); // UI_AddLayer2Object
    layer2_->callback = [this] { prims_.draw_layer(2); };
    planet_cb_ = scene_.create_empty(world); // g_Starmap_PlanetCallbackObject
    planet_cb_->callback = [this] { planet_callback(); };
    texts_ = scene_.create_empty(world); // UI_AttachStatusTextOverlay: g_UI_StatusTextsObject
    texts_->callback = [this] { top_bar_.draw_status_texts(); };
    layer3_ = scene_.create_empty(world); // UI_AddLayer3Object
    layer3_->callback = [this] { prims_.draw_layer(3); };
}

void Starmap::transfer_counts_fit()
{
    const int n = game_.mem.at<int32_t>(0x9828f0 + static_cast<uint32_t>(game_.mem.at<int32_t>(0x6d2c68)) * 4);
    if (static_cast<int>(transfer_a_.size()) < n + 1) {
        transfer_a_.resize(static_cast<std::size_t>(n + 1));
        transfer_b_.resize(static_cast<std::size_t>(n + 1));
    }
}

// Starmap_UpdateSceneObjects (0x5a9f20), the transfer panel's part. The groups are
// the designs either side has, in the rows' order (records of 0x10 bytes from
// 0xb76a20: +0 the chassis model (design +0x44), +4 / +8 the units on sides A / B,
// +0xc design +0x40).
//  - g_Transfer_Regroup: the groups are walked again; a group past the old count, or
//    one whose model differs, marks them changed (a shorter list does not).
//  - changed: every group's objects go, and its model unless a group before it shares it.
//  - open: the groups are built again each frame.
//  - open, built, models not ready: the callback objects come off (layer 1 and the
//    status icons stay in the starmap), each group gets two copies of its chassis model
//    (0.04 scale, in view space at z -600, turned 90 degrees then -0.5 about x), tanks
//    their texture by the current fleet's owner; then the callbacks go back on, after
//    the models.
//  - each frame the 8 groups from g_FleetPanel_Scroll are shown in two columns of
//    pairs, spinning, the side without units faded to 0.75.
void Starmap::transfer_models()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const uint32_t kGroups = 0xb76a20;
    const auto grp = [&](int i, uint32_t off) -> int32_t& { return I(kGroups + static_cast<uint32_t>(i) * 0x10 + off); };
    const int player = I(0x6d2c68);
    transfer_counts_fit();
    if (B(0xb821dd)) { // g_Transfer_Regroup
        const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4);
        int k = 0;
        for (int kind = 1; kind < 4; kind++)
            for (int d = 1; d <= n; d++) {
                if (!(transfer_a_[static_cast<std::size_t>(d)] > 0 || transfer_b_[static_cast<std::size_t>(d)] > 0) || transfer_row_kind(d) != kind)
                    continue;
                if (I(0xad922c) <= k) {
                    B(0xb821dc) = 1;
                    B(0xb821da) = 0;
                    B(0xb821db) = 0;
                    goto regrouped;
                }
                if (grp(k, 0) != field<int32_t>(const_cast<uint8_t*>(design(player, d)), 0x44)) {
                    B(0xb821dc) = 1;
                    B(0xb821da) = 0;
                    B(0xb821db) = 0;
                }
                k++;
            }
    regrouped:
        B(0xb821dd) = 0;
    }
    if (B(0xb821dc)) { // g_Transfer_GroupsChanged
        for (auto& g : transfer_groups_) {
            Scene::unregister(g.a);
            Scene::unregister(g.b);
            g.model.reset(); // UnregisterObject_ByID (the port's models are shared pointers)
        }
        B(0xb821dc) = 0;
    }
    if (!B(0x96f4f0)) // g_Transfer_Open
        return;
    {
        const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4);
        B(0xb821db) = 1;
        I(0xad922c) = 0;
        for (int kind = 1; kind < 4; kind++)
            for (int d = 1; d <= n; d++) {
                const int a = transfer_a_[static_cast<std::size_t>(d)], b = transfer_b_[static_cast<std::size_t>(d)];
                if (!(a > 0 || b > 0) || transfer_row_kind(d) != kind)
                    continue;
                uint8_t* r = const_cast<uint8_t*>(design(player, d));
                const int g = I(0xad922c);
                grp(g, 0) = field<int32_t>(r, 0x44);
                grp(g, 4) = a;
                grp(g, 8) = b;
                grp(g, 0xc) = field<int16_t>(r, 0x40);
                I(0xad922c)++;
            }
    }
    const int count = I(0xad922c);
    if (!B(0xb821da) && B(0xb821db)) {
        // UI_RemoveLayerObjects, UI_RemoveStatusObjects, the two callback objects
        Scene::unregister(layer2_);
        Scene::unregister(layer3_);
        Scene::unregister(texts_);
        Scene::unregister(fleet_cb_);
        Scene::unregister(planet_cb_);
        transfer_groups_.resize(static_cast<std::size_t>(std::max(count, 0)));
        for (int i = 0; i < count; i++) {
            TransferGroup& tg = transfer_groups_[static_cast<std::size_t>(i)];
            tg.model = place_unit_model(grp(i, 0), grp(i, 0xc), tg.a); // g_Transfer_GroupModelData: the first copy
            place_unit_model(grp(i, 0), grp(i, 0xc), tg.b);
        }
        assets_.vector_folder = "vector\\starmap\\";
        assets_.texture_folder = "textures\\starmap\\";
        B(0xb821da) = 1; // g_Transfer_ModelsReady
        add_callback_objects();
    }
    if (!B(0xb821db) || !B(0xb821da))
        return;
    const int scroll = I(0x9965b8); // g_FleetPanel_Scroll
    for (int i = 0; i < count && i < static_cast<int>(transfer_groups_.size()); i++) {
        TransferGroup& tg = transfer_groups_[static_cast<std::size_t>(i)];
        if (tg.a) {
            Scene::set_hidden(tg.a, true);
            Scene::set_hidden(tg.b, true);
        }
        if (!(scroll - 1 < i && i < scroll + 8) || (B(0x99c580) && !B(0xad2bb0)))
            continue;
        if (tg.a) {
            Scene::set_hidden(tg.a, false);
            Scene::set_hidden(tg.b, false);
            const int k = i - scroll;
            const float y = static_cast<float>((k / 2) * 0x46 - 0x9c);
            Scene::set_position(tg.a, static_cast<float>((k % 2) * 0x81 - 0xe5), y, -600.0f);
            Scene::set_position(tg.b, static_cast<float>((k % 2) * 0x81 + 99), y, -600.0f);
        }
        const float axis[3] = {0, static_cast<float>(std::cos(-0.5)), static_cast<float>(std::sin(-0.5))};
        if (tg.a) {
            const float angle = static_cast<float>(static_cast<double>(i % 3 + 1) * 0.03);
            Scene::rotate_local(tg.a, axis, angle);
            Scene::rotate_local(tg.b, axis, angle);
            Scene::set_transparency(tg.a, static_cast<float>(static_cast<double>(grp(i, 4) == 0) / 4.0 * 3.0));
            Scene::set_transparency(tg.b, static_cast<float>(static_cast<double>(grp(i, 8) == 0) / 4.0 * 3.0));
        }
    }
}

// the transfer's row kind of a design: 1 a ship without +0x36 and 2 one with it (both
// only between two fleets), 3 a tank; 0 none
int Starmap::transfer_row_kind(int d)
{
    Memory& m = game_.mem;
    const uint8_t* r = design(m.at<int32_t>(0x6d2c68), d);
    const int16_t chassis_kind = field<int16_t>(const_cast<uint8_t*>(r), 0x16);
    if (chassis_kind == 2)
        return 3;
    if (chassis_kind == 1 && !m.at<uint8_t>(0x96e3bc))
        return field<uint8_t>(const_cast<uint8_t*>(r), 0x36) ? 2 : 1;
    return 0;
}

bool Starmap::map_to_screen(float x, float y, float& sx, float& sy) const
{
    // (0, x, y) into view space, WorldToScreen (0x4fc7d0), to 640x480 units
    const float p[3] = {0, x, y};
    float v[3];
    scene_.to_view(p, v);
    const float f = scene_.focal / v[2];
    sx = -f * v[0] + scene_.half_w;
    sy = -f * v[1] + scene_.half_h;
    sx = (sx * 639.0f) / static_cast<float>(scene_.dev().width() - 1);
    sy = (sy * 479.0f) / static_cast<float>(scene_.dev().height() - 1);
    return v[2] < 0.0f;
}

// Starmap_DrawFleetIcons (0x5a43b0): each fleet the player sees (an owner, the
// player's sight +0x19, not hidden +0x18 bit 0, or always shown +0x53 bit 0, the
// seer, the cheat; not +0x53 bit 2) in front of the camera: sprite 5 of the starmap's
// table (STAR_PL.BMP), frame (step % 48) x 17 + owner at (x - 14, y - 10), where the
// step is AnimClock / 5 % 48 + 5 for each fleet before it. A +0x53 bit 6 fleet: frame
// (step % 48 + 1) x 17; a +0x52 bit 5 fleet: sprite 7, frame (step % 48) x 16 + owner
// at (x - 7, y - 5). None of them when g_Starmap_ZoomedInHide. Then, unless the screen
// is in a transition (g_UI_TransitionActive without g_Starmap_DrawingForCapture) or
// zoomed-in hide: a +0x53 bit 3 fleet's name (in a network game only the player's,
// or with the cheat) at (x + 1, y + 10) in colour 0 and (x + 1, y + 9) in colour 15 +
// owner, font 1, 20 characters; with the cheat, the current fleet in fleet view gets
// "f/+0x16:" (or "(f)" when +0x16 < 1) and either " order kind tx ty" (+0x40, +0x42,
// +0x44, +0x48) or, with g_Debug_ShowFleetStrength, " !+0x60! t:dist" (the distance
// to the target, the axes' ftol squared and summed as floats), at (x + 1, y + 16) in
// colour 0 and (x, y + 15) in colour 15 + owner, 30 characters. On the starmap
// (g_CurrentViewMode 2) a +0x52 bit 2 or 7 fleet gets sprite 6's frame
// (g_GameTick / 200) % 4 + 1 at (x - 15, y - 13).
void Starmap::draw_fleet_icons()
{
    Memory& m = game_.mem;
    const int clock = ftol(static_cast<double>(m.at<float>(0xb821f8)));
    int step = (clock / 5) % 48;
    const int count = m.at<int32_t>(0x993a58);
    const int player = m.at<int32_t>(0x6d2c68);
    const bool seer = m.at<int32_t>(0xba3400) != 0, cheat = m.at<uint8_t>(0x99c68c) != 0;
    const float scale = m.at<float>(0xb776a4);
    for (int f = 1; f <= count; f++) {
        step += 5;
        uint8_t* F = game_.fleet(f);
        const uint8_t owner = F[0x15];
        if (owner == 0xff)
            continue;
        const bool seen = (F[player + 0x19] != 0 && (F[0x18] & 1) == 0) || (F[0x53] & 1) != 0 || seer || cheat;
        if (!seen || (F[0x53] & 4) != 0)
            continue;
        float sx, sy;
        const float x = (field<float>(F, 0x30) - m.at<float>(0xb47ce4)) * scale;
        const float y = (field<float>(F, 0x34) - m.at<float>(0xb47ce8)) * scale;
        if (!map_to_screen(x, y, sx, sy))
            continue;
        const bool hide = m.at<uint8_t>(0xb8226c) != 0; // g_Starmap_ZoomedInHide
        if (!hide) {
            if (F[0x53] & 0x40)
                draw_.sprite_frame(kStarmapSpriteTable, 5, (step % 48 + 1) * 17, ftol(sx - 14.0f), ftol(sy - 10.0f));
            else if ((F[0x52] & 0x20) == 0)
                draw_.sprite_frame(kStarmapSpriteTable, 5, (step % 48) * 17 + owner, ftol(sx - 14.0f), ftol(sy - 10.0f));
            else
                draw_.sprite_frame(kStarmapSpriteTable, 7, (step % 48) * 16 + owner, ftol(sx - 7.0f), ftol(sy - 5.0f));
        }
        // g_UI_TransitionActive, g_Starmap_DrawingForCapture
        if ((!m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0)) && !hide) {
            if ((F[0x53] & 8) && (!m.at<uint8_t>(0x99c582) || owner == player || cheat)) {
                const std::string name(reinterpret_cast<const char*>(F), strnlen(reinterpret_cast<const char*>(F), 0x14));
                const int x = ftol(sx + 1.0f);
                text_.draw(name.c_str(), x, ftol(sy + 10.0f), 0x14, 1, 0xf, 0);
                text_.draw(name.c_str(), x, ftol(sy + 9.0f), 0x14, 1, 0xf, owner + 0xf);
            }
            if (f == m.at<int32_t>(0x990c24) && m.at<int32_t>(0x999f5c) == 2 && cheat) {
                char buf[128];
                const int16_t ships = field<int16_t>(F, 0x16);
                int n = ships > 0 ? std::snprintf(buf, sizeof buf, "%d/%d:", f, ships) : std::snprintf(buf, sizeof buf, "(%d)", f);
                const int dx = ftol(field<float>(F, 0x30) - field<float>(F, 0x44));
                const int dy = ftol(field<float>(F, 0x34) - field<float>(F, 0x48));
                const float dist = static_cast<float>(
                    std::sqrt(static_cast<double>(static_cast<float>(dy * dy) + static_cast<float>(dx * dx))));
                if (m.at<int32_t>(0x9a2ff8)) // g_Debug_ShowFleetStrength
                    std::snprintf(buf + n, sizeof buf - static_cast<std::size_t>(n), " !%d! t:%.2f", field<int32_t>(F, 0x60),
                                  static_cast<double>(dist));
                else
                    std::snprintf(buf + n, sizeof buf - static_cast<std::size_t>(n), " %d %d %.2f %.2f", field<int16_t>(F, 0x40),
                                  field<int16_t>(F, 0x42), static_cast<double>(field<float>(F, 0x44)),
                                  static_cast<double>(field<float>(F, 0x48)));
                text_.draw(buf, ftol(sx + 1.0f), ftol(sy + 16.0f), 0x1e, 1, 0xf, 0);
                text_.draw(buf, ftol(sx), ftol(sy + 15.0f), 0x1e, 1, 0xf, owner + 0xf);
            }
        }
        if (m.at<int32_t>(0x99c008) == 2 && (F[0x52] & 0x84)) // g_CurrentViewMode
            draw_.sprite_frame(kStarmapSpriteTable, 6, (m.at<int32_t>(0x99c550) / 200) % 4 + 1, ftol(sx - 15.0f),
                               ftol(sy - 13.0f));
    }
}

// Starmap_DrawOverlay (0x5bcf10, the overlay object's callback, after the planets,
// particles and sprites): the planet names and wormhole lines
// (Starmap_DrawPlanetNames 0x5a3b00), the redirect lines (0x5a3f40), the fleet icons,
// the fleet paths (0x5a4000), then into UI layer 1: in the planet close-up past its
// zoom, the big panel and the owner's build rows; the panel at the bottom left (panel
// 1 after the close-up's, else 0); the dark box behind the camera pad; the fleet order
// message; in cheat mode, the cheat's texts (cheat_texts). g_Starmap_MenuIconsShown is set when the menu
// is open, its animation done and a button held.
// Starmap_ProductionCallback (0x5bd930): the build panel's frame, and the boxes of
// the popups.
// - **Opening or shutting** (g_Starmap_BuildPanelAnimating, frame f 0..12, or 30 - f
//   past 12): four glowing panels a side (set 0xaecf18, panels 6..13) slide in from
//   the edges, each 2 frames after the one above (130 * cos(k / 6 * 1.57075)), and the
//   two title panels (14, 15) grow from their centres. The side panels behind them
//   slide in with sin. g_Starmap_SidePanelSlide = f / 12.
// - **Open:** the two side panels, then the ten glowing panels (from index 6, or 16
//   when the animation ran this frame).
// - **The popups' boxes** (layer 2): the tax, auto-build and priority lists, the
//   orbit unit's sell line, and the planet list (its width from the longest name and
//   the longest "NN%-design" line).
// - **The fleet panel's slide** (g_Starmap_FleetPanelsClosing, g_Starmap_SidePanelSlide)
//   and the bottom panel that follows it, and the tank info's panel.
// - g_ScreenScaleX_Unused = (screen width - 1) * 320 / 639.
// the orbit unit menu's line: "-Sell %s. Credits: $%d" (text 0x11/5/0x2d) with the
// design's name and Unit_GetSellValue
std::string Starmap::sell_line(int unit)
{
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const std::string name = design_name(player, unit);
    char buf[256];
    std::snprintf(buf, sizeof buf, game_.text.get(0x11, 5, 0x2d).c_str(), name.c_str(),
                  unit_get_sell_value(game_, player, unit));
    return buf;
}

// Unit_GetSellDivisor (0x4763b0)(empire, design): 2, 10 for a +0x36 design, 0.5 for
// the player's destroyer (chassis 5) with g_Story_DestroyerDoublePrice; -1 for story
// designs (+0x80) 0x6a5..0xbb7 other than 0x8fc, 0x8fd, 0x906 and 0x924..0x937.
float Starmap::unit_sell_divisor(int e, int d)
{
    Memory& m = game_.mem;
    uint8_t* r = design(e, d);
    float div = 2.0f;
    if (field<uint8_t>(r, 0x36) != 0)
        div = 10.0f;
    if (m.at<int32_t>(0xba1444) != 0 && field<int32_t>(r, 0x44) == 5 && field<int16_t>(r, 0x40) == m.at<int32_t>(0x6d2c68))
        div = 0.5f;
    const int story = field<int32_t>(r, 0x80);
    if (story > 0x6a4 && story < 3000 && story != 0x8fc && story != 0x8fd && story != 0x906 &&
        (story < 0x924 || story > 0x937))
        return -1.0f;
    return div;
}

// the refit's price, as the menus and command 0x35 work it out: twice (the units of
// the design in `holder` x the price of the design that replaced it - their value),
// at least 0
int Starmap::refit_cost(int e, int holder, int d)
{
    const int n = design_count_units(game_, e, holder, d);
    const int price = field<int32_t>(design(e, field<int32_t>(design(e, d), 0x1c)), 0x24);
    int cost = static_cast<int32_t>((static_cast<uint32_t>(n) * static_cast<uint32_t>(price) -
                                     static_cast<uint32_t>(design_sum_unit_value(game_, e, holder, d))) * 2u);
    return cost < 0 ? 0 : cost;
}

// FleetPanel_CanDoUnitAction (0x5ae860)(action, empire, design): selling (1) when the
// design's +0x28 x the cursor group's count fits in the current fleet's +0x78 - +0x5c;
// the refit (2) unless the player cannot pay for it.
bool Starmap::fleet_can_do_unit_action(int action, int e, int d)
{
    Memory& m = game_.mem;
    const int g = m.at<int32_t>(0xb821f0);
    const int members = g >= 0 && static_cast<std::size_t>(g) < fleet_groups_.size()
                            ? static_cast<int>(fleet_groups_[static_cast<std::size_t>(g)].members.size())
                            : 0;
    if (action == 1) {
        uint8_t* f = game_.fleet(m.at<int32_t>(0x990c24));
        return static_cast<int>(field<uint8_t>(design(e, d), 0x28)) * members <= field<int32_t>(f, 0x78) - field<int32_t>(f, 0x5c);
    }
    const int cost = refit_cost(e, m.at<int32_t>(0x990c24), d);
    return !(get_empire_money(game_, m.at<int32_t>(0x6d2c68), 0) < static_cast<double>(cost) && cost > 0);
}

// FleetPanel_GetSpecialSellText: a story design's line (s_story.txt): the player's
// 0x708..0x711 designs 0x70a (can) / 0x70b, its 0x92e..0x937 ones 0x930, else
// 0x6e2 (can) / 0x6e3
std::string Starmap::special_sell_text(int e, int d, bool can)
{
    const int story = field<int32_t>(design(e, d), 0x80);
    if (e == game_.mem.at<int32_t>(0x6d2c68)) {
        if (story / 10 == 0xb4)
            return game_.keyed.get(5, can ? 0x70a : 0x70b);
        if (story / 10 == 0xeb)
            return game_.keyed.get(5, 0x930);
    }
    return game_.keyed.get(5, can ? 0x6e2 : 0x6e3);
}

// FleetPanel_GetUnitActionText (0x5ae960)(action, empire, design): texts 0x11/3/0x1c..0x1f
// (g_DesignUI_SellTexts).
// - 1, selling: text 0x1c and the cursor group's count x Unit_GetSellValue; text 0x1f
//   alone when it cannot be done; a story design's own line when the divisor is < 0.
// - 2, the refit: text 0x1d (0x1e when the player cannot pay) and the price.
std::string Starmap::fleet_unit_action_text(int action, int e, int d)
{
    Memory& m = game_.mem;
    std::string s = action >= 1 && action <= 4 ? game_.text.get(0x11, 3, 0x1b + action) : std::string();
    if (action == 1) {
        const int g = m.at<int32_t>(0xb821f0);
        const int members = g >= 0 && static_cast<std::size_t>(g) < fleet_groups_.size()
                                ? static_cast<int>(fleet_groups_[static_cast<std::size_t>(g)].members.size())
                                : 0;
        s += std::to_string(members * unit_get_sell_value(game_, e, d));
        if (unit_sell_divisor(e, d) >= 0.0f) {
            if (!fleet_can_do_unit_action(1, e, d))
                s = game_.text.get(0x11, 3, 0x1f);
        } else
            s = special_sell_text(e, d, fleet_can_do_unit_action(1, e, d));
    } else if (action == 2) {
        const int cost = refit_cost(e, m.at<int32_t>(0x990c24), d);
        if (!fleet_can_do_unit_action(2, e, d))
            s = game_.text.get(0x11, 3, 0x1e) + std::to_string(cost);
        else
            s += std::to_string(cost);
    }
    return s;
}

// the unit menu's rows: 2 when the cursor group's design was replaced (+0x1c > 0)
int Starmap::fleet_unit_menu_rows()
{
    Memory& m = game_.mem;
    const int e = game_.fleet(m.at<int32_t>(0x990c24))[0x15];
    const int g = m.at<int32_t>(0xb821f0);
    const int d = g >= 0 && static_cast<std::size_t>(g) < fleet_groups_.size() ? fleet_groups_[static_cast<std::size_t>(g)].design : 0;
    return (field<int32_t>(design(e, d), 0x1c) > 0 ? 1 : 0) + 1;
}

// FleetPanel_UnitMenuTextWidth (0x5aebd0): the longest row's length
int Starmap::fleet_unit_menu_width()
{
    Memory& m = game_.mem;
    const int e = game_.fleet(m.at<int32_t>(0x990c24))[0x15];
    const int g = m.at<int32_t>(0xb821f0);
    const int d = g >= 0 && static_cast<std::size_t>(g) < fleet_groups_.size() ? fleet_groups_[static_cast<std::size_t>(g)].design : 0;
    std::size_t w = 0;
    for (int k = 1; k <= fleet_unit_menu_rows(); k++)
        w = std::max(w, fleet_unit_action_text(k, e, d).size());
    return static_cast<int>(w);
}

// the stack the tank info has selected (the g_TankInfo_Selected + 1st of the planet's),
// -1 when there is none (the original then reads stack -1)
int Starmap::tank_menu_stack()
{
    const std::vector<int> stacks = planet_tank_stacks();
    const int sel = game_.mem.at<int32_t>(0xad5bc4);
    return sel >= 0 && static_cast<std::size_t>(sel) < stacks.size() ? stacks[static_cast<std::size_t>(sel)] : -1;
}

// TankStackMenu_GetRowText (0x5aedf0)(row, empire, design): 1, text 0x11/3/0x1c and
// the stack's count x Unit_GetSellValue (text 2/4/7 for a story design); 2, text
// 0x1d (0x1e when the player cannot pay) and the refit's price on the planet.
std::string Starmap::tank_stack_row_text(int row, int e, int d)
{
    Memory& m = game_.mem;
    std::string s = row >= 1 && row <= 4 ? game_.text.get(0x11, 3, 0x1b + row) : std::string();
    const int planet_holder = -m.at<int32_t>(0x982960);
    if (row == 1) {
        const int st = tank_menu_stack();
        s += std::to_string(m.at<int32_t>(0x999fa0 + static_cast<uint32_t>(st) * 8 + 4) * unit_get_sell_value(game_, e, d));
        if (unit_sell_divisor(e, d) < 0.0f)
            s = game_.text.get(2, 4, 7);
    } else if (row == 2) {
        const int cost = refit_cost(e, planet_holder, d);
        if (static_cast<double>(cost) <= get_empire_money(game_, m.at<int32_t>(0x6d2c68), 0) || cost < 1)
            s += std::to_string(cost);
        else
            s = game_.text.get(0x11, 3, 0x1e) + std::to_string(cost);
    }
    return s;
}

int Starmap::tank_stack_menu_rows()
{
    Memory& m = game_.mem;
    const int e = m.at<uint8_t>(planet(m.at<int32_t>(0x982960)) + 0x20);
    const int d = m.at<int16_t>(0x999fa0 + static_cast<uint32_t>(tank_menu_stack()) * 8 + 2);
    return (field<int32_t>(design(e, d), 0x1c) > 0 ? 1 : 0) + 1;
}

// TankStackMenu_LongestRow (0x5af1b0)
int Starmap::tank_stack_menu_width()
{
    Memory& m = game_.mem;
    const int e = m.at<uint8_t>(planet(m.at<int32_t>(0x982960)) + 0x20);
    const int d = m.at<int16_t>(0x999fa0 + static_cast<uint32_t>(tank_menu_stack()) * 8 + 2);
    std::size_t w = 0;
    for (int k = 1; k <= tank_stack_menu_rows(); k++)
        w = std::max(w, tank_stack_row_text(k, e, d).size());
    return static_cast<int>(w);
}

// a planet list line's production part: the percent done (100 - work left * 100 /
// the design's work, at most 99; one digit gets a space before it), "%-" and the
// design's name
std::string Starmap::production_line(uint32_t planet_rec, int empire, int index)
{
    Memory& m = game_.mem;
    int pct = 100 - (m.at<int32_t>(planet_rec + 0xa0) * 100) / field<int32_t>(design(empire, index), 0x20);
    if (pct > 99)
        pct = 99;
    std::string s = std::to_string(pct);
    if (s.size() <= 1)
        s = " " + s;
    return s + "%-" + design_name(empire, index);
}

// Starmap_PlanetCallback (0x5c0100): the popup lists' items, over the boxes drawn on
// layer 2 (colour 6 for the item under the mouse, else 3):
// - the design list: the player's designs of the line's kind (and design 0), in
//   columns; with 8 or more +0x37 units counting the orbit and the line's queue, a
//   +0x37 design is drawn in colour 1;
// - the tax levels (text 17/5/22..29), the autobuild modes (17/5/30..36, and two
//   more unless the player's race is 5), the priorities (17/5/42..44);
// - the orbit unit's sell line;
// - the planet list: each own planet's name, and its production line in font 1.
// - the fleet panel's unit menu and the tank info's stack menu (from 0x5c0426).
void Starmap::planet_callback()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(0x99c580) && !B(0xad2bb0))
        return;
    const int player = I(0x6d2c68);
    const uint32_t P = planet(I(0x982960));
    const int px = I(0x70b398), py = I(0x70b39c), hover = I(0xb7bb6c);
    if (B(0x98fffc)) { // the design list
        const int kind = I(0x96f288);
        int idx = 0;
        for (int i = 0; i <= I(0x9828f0 + static_cast<uint32_t>(player) * 4); i++) {
            uint8_t* d = design(player, i);
            if (!((field<int16_t>(d, 0x16) == kind + 1 && field<uint8_t>(d, 0x18) != 0) || i == 0))
                continue;
            int big = I(P + 0x114);
            for (int k = 0; k < 4; k++) {
                const int q = m.at<int16_t>(P + 0x78 + static_cast<uint32_t>(kind) * 8 + static_cast<uint32_t>(k) * 2);
                if (q > 0 && field<uint8_t>(design(player, q), 0x37))
                    big++;
            }
            int colour = i == hover ? 6 : 3;
            if (big > 7 && field<uint8_t>(d, 0x37))
                colour = 1;
            const int rows = I(0xb821d0);
            text_.draw(design_name(player, i).c_str(), px + (idx / rows) * (I(0xb821cc) + 1) * 6, py + (idx % rows) * 0xd + 3,
                       0x12, 2, 4, colour);
            idx++;
        }
    }
    if (B(0xb800a0)) // the tax levels
        for (int k = 0; k < 8; k++)
            text_.draw(game_.text.get(0x11, 5, 22 + k).c_str(), px, k * 0xd + 3 + py, 0x14, 2, 4, k == hover ? 6 : 3);
    if (B(0xb49fe1)) { // the autobuild modes
        const int last = (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) != 5 ? 2 : 0) + 6;
        for (int k = 0; k <= last; k++)
            text_.draw(game_.text.get(0x11, 5, 30 + k).c_str(), px, py + 3 + k * 0xd, 0x14, 2, 4, k == hover ? 6 : 3);
    }
    if (B(0xb80140)) // the priorities 1..3
        for (int k = 1; k <= 3; k++)
            text_.draw(game_.text.get(0x11, 5, 41 + k).c_str(), px, k * 0xd - 10 + py, 0x14, 2, 4, k == hover ? 6 : 3);
    if (B(0xb7bb69)) { // the orbit unit's sell line
        const int unit = m.at<int16_t>(0x96f556 + static_cast<uint32_t>(I(0x990394)) * 2 + static_cast<uint32_t>(I(0x982960)) * 0x188);
        const std::string line = sell_line(unit);
        text_.draw(line.c_str(), px, py + 3, static_cast<int>(line.size()), 2, 4, hover == 1 ? 6 : 3);
    }
    if (B(0xb7bb68)) { // the planet list
        std::size_t name_max = 0, line_max = 0;
        for (int p = 1; p <= I(0x6d2cf4); p++) {
            const uint32_t r = planet(p);
            if (m.at<uint8_t>(r + 0x20) != player)
                continue;
            name_max = std::max(name_max, mem_cstr(m, r, 0x20).size());
            const int16_t d = m.at<int16_t>(r + 0x78);
            if (d > 0)
                line_max = std::max(line_max, production_line(r, player, d).size());
        }
        const int rows = I(0xb821d0);
        const int w = static_cast<int>(line_max + name_max + 1);
        int idx = 0;
        for (int p = 1; p <= I(0x6d2cf4); p++) {
            const uint32_t r = planet(p);
            if (m.at<uint8_t>(r + 0x20) != player)
                continue;
            text_.draw(mem_cstr(m, r, 0x20).c_str(), px + (idx / rows) * w * 6, py + (idx % rows) * 0xd + 3,
                       static_cast<int>(name_max), 2, 4, p == hover ? 6 : 3);
            const int16_t d = m.at<int16_t>(r + 0x78);
            if (d > 0)
                text_.draw(production_line(r, player, d).c_str(), px + 2 + ((idx / rows) * w + static_cast<int>(name_max)) * 6,
                           py + (idx % rows) * 0xd + 4, static_cast<int>(line_max), 1, 4, 1);
            idx++;
        }
    }
    if (B(0xb821e8) && B(0xb01d38)) { // the fleet panel's unit menu: colour 1 when it cannot be done
        const int e = game_.fleet(I(0x990c24))[0x15];
        const int g = I(0xb821f0);
        const int d = g >= 0 && static_cast<std::size_t>(g) < fleet_groups_.size() ? fleet_groups_[static_cast<std::size_t>(g)].design : 0;
        const int rows = fleet_unit_menu_rows();
        for (int k = 1; k <= rows; k++) {
            int colour = k == hover ? 6 : 3;
            const std::string line = fleet_unit_action_text(k, e, d);
            if (!fleet_can_do_unit_action(k, e, d))
                colour = 1;
            text_.draw(line.c_str(), px, py - 10 + k * 0xd, static_cast<int>(line.size()), 2, 4, colour);
        }
    }
    if (B(0xb800a1) && B(0xad4210)) { // the tank info's stack menu: the refit in colour 1 when the player cannot pay
        const int e = m.at<uint8_t>(P + 0x20);
        const int d = m.at<int16_t>(0x999fa0 + static_cast<uint32_t>(tank_menu_stack()) * 8 + 2);
        const int rows = tank_stack_menu_rows();
        for (int k = 1; k <= rows; k++) {
            int colour = k == hover ? 6 : 3;
            const std::string line = tank_stack_row_text(k, e, d);
            if (k != 1) {
                const int cost = refit_cost(e, -I(0x982960), d);
                if (get_empire_money(game_, player, 0) < static_cast<double>(cost) && cost > 0)
                    colour = 1;
            }
            text_.draw(line.c_str(), px, py + k * 0xd - 10, static_cast<int>(line.size()), 2, 4, colour);
        }
    }
    draw_minimap();
    fleet_panel_texts();
    tank_info_texts();
}

void Starmap::production_callback()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const bool shown = !B(0x99c580) || B(0xad2bb0);
    const auto brightness = [&](int i) { return F(kStarmapPanels + 0x168 + static_cast<uint32_t>(i) * 4); };
    const auto glow = [&](int i, float x, float y, float w, float h) {
        const float g = brightness(i) * 54.0f, b = brightness(i) * 90.0f, b2 = brightness(i) * 130.0f;
        prims_.set_panel(i, kStarmapPanels, x, y, w, h, false, {0, g, b, 100}, {0, b, b2, 70}, 0.005f, 0.005f);
    };
    // sin / cos on (double)(v * 1.57075) as the x87 does it: v in float, the product
    // in extended precision
    const auto quarter = [](long double v) { return static_cast<double>(v * static_cast<long double>(1.57075)); };
    const auto side_x = [&](float slide, bool right) {
        const long double off = (1.0L - static_cast<long double>(std::sin(quarter(slide)))) * 200.0L;
        return ftol(static_cast<double>(right ? off + 445.0L : 5.0L - off));
    };
    int idx = 6;
    if (B(0xb821d8) && shown) {
        const int frame = I(0xb82244);
        const float f = static_cast<float>(frame > 0xc ? 0x1e - frame : frame);
        float a[4];
        float k[4];
        for (int i = 0; i < 4; i++) {
            k[i] = f - static_cast<float>(2 * i);
            const long double c = std::cos(quarter(static_cast<long double>(k[i]) / 6.0L));
            a[i] = static_cast<float>(c * 130.0L);
        }
        for (int i = 1; i < 4; i++)
            if (k[i] < 0.0f)
                a[i] = 130.0f;
        for (int i = 0; i < 4; i++)
            if (static_cast<float>(6 + 2 * i) < f)
                a[i] = 0;
        const float ys[4] = {125, 206, 261, 316}, hs[4] = {60, 50, 50, 50};
        for (int i = 0; i < 4; i++)
            glow(6 + i, 11.0f - a[i], ys[i], 120, hs[i]);
        for (int i = 0; i < 4; i++)
            glow(10 + i, a[i] + 511.0f, ys[i], 120, hs[i]);
        const float g = f + 1.0f;
        const long double G = g;
        const float h = static_cast<float>(G * 35.0L / 13.0L), w = static_cast<float>(G * 76.0L / 13.0L);
        const float y = static_cast<float>(103.0L - G * 17.0L / 13.0L), x = static_cast<float>(G * 38.0L / 13.0L);
        glow(14, 70.0f - x, y, w, h);
        glow(15, 570.0f - x, y, w, h);
        F(0xad6b0c) = f / 12.0f; // g_Starmap_SidePanelSlide
        idx = 0x10;
        prims_.panel(side_x(F(0xad6b0c), false), 0x50, 0xbe, 0x124, 0, 0x14, 0x14, 200, 0, 0xf, 0xf, 0x96, false);
        prims_.panel(side_x(F(0xad6b0c), true), 0x50, 0xbf, 0x124, 0, 0x14, 0x14, 200, 0, 0xf, 0xf, 0x96, false);
    }
    if (shown && B(0x9965bc)) {
        prims_.panel(5, 0x50, 0xbe, 0x124, 0, 0x14, 0x14, 200, 0, 0xf, 0xf, 0x96, false);
        prims_.panel(0x1bd, 0x50, 0xbf, 0x124, 0, 0x14, 0x14, 200, 0, 0xf, 0xf, 0x96, false);
        const float ys[4] = {125, 206, 261, 316}, hs[4] = {60, 50, 50, 50};
        for (int i = 0; i < 4; i++)
            glow(idx++, 11.0f, ys[i], 120, hs[i]);
        for (int i = 0; i < 4; i++)
            glow(idx++, 511.0f, ys[i], 120, hs[i]);
        glow(idx++, 32, 86, 76, 35);
        glow(idx++, 532, 86, 76, 35);
    }
    // the popups' boxes, on layer 2
    const int px = I(0x70b398) - 6, py = I(0x70b39c) - 2; // g_StarmapPopup_X / Y
    const auto popup = [&](int w, int h) {
        I(0x6d1718) = 2; // g_UIPrim_Layer
        prims_.panel(px, py, w, h, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        I(0x6d1718) = 1;
    };
    const int player = I(0x6d2c68);
    if (B(0xb800a0)) // the tax list
        popup(0x82, 0x6c);
    if (B(0xb49fe1)) // the auto-build list: 7 rows, 9 when the player's race is not 5
        popup(0x82, ((m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) != 5 ? 2 : 0) + 6) * 13 + 0x11);
    if (B(0xb80140)) // the priority list
        popup(0x82, 0x2b);
    if (B(0xb7bb69)) { // the orbit unit's menu: "-Sell %s. Credits: $%d"
        const int16_t unit =
            m.at<int16_t>(0x96f556 + static_cast<uint32_t>(I(0x990394)) * 2 + static_cast<uint32_t>(I(0x982960)) * 0x188);
        const std::string line = sell_line(unit);
        popup(static_cast<int>(line.size()) * 6 + 10, 0x11);
    }
    if (B(0xb7bb68)) { // the planet list
        std::size_t name_max = 0, line_max = 0;
        for (int p = 1; p <= I(0x6d2cf4); p++) {
            const uint32_t r = planet(p);
            if (m.at<uint8_t>(r + 0x20) != player)
                continue;
            name_max = std::max(name_max, mem_cstr(m, r, 0x20).size());
            const int16_t d = m.at<int16_t>(r + 0x78);
            if (d <= 0)
                continue;
            const std::string line = production_line(r, player, d);
            if (line_max <= line.size())
                line_max = line.size();
        }
        I(0x6d1718) = 2;
        prims_.panel(px, py, static_cast<int>((line_max + name_max + 1) * static_cast<std::size_t>(I(0xb821d4))) * 6 + 3,
                     I(0xb821d0) * 13 + 4, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        I(0x6d1718) = 1;
    }
    if (B(0xb821e8) && B(0xb01d38)) // the fleet panel's unit menu (Starmap_FleetCallback 0x5bff31)
        popup(fleet_unit_menu_width() * 6 + 10, (fleet_unit_menu_rows() - 1) * 13 + 0x11);
    if (B(0xb800a1) && B(0xad4210)) // the tank info's stack menu
        popup(tank_stack_menu_width() * 6 + 10, (tank_stack_menu_rows() - 1) * 13 + 0x11);
    // the fleet panel's slide
    if (I(0xb01d30) && !B(0x96f4f0) && !B(0xb821e8))
        F(0xb18eec) = 1.0f; // g_Starmap_FleetPanelsClosing
    const uint8_t build_opening = B(0x70b730), close_up = B(0xad6b00);
    if (!B(0xb821e9) && (!B(0xb821d8) || !build_opening) && (!close_up || !B(0xad3f10)))
        F(0xb18eec) = 0;
    I(0xb01d30) = (B(0x96f4f0) || B(0xb821e8)) ? 1 : 0;
    const auto glide_part = [&] {
        return (static_cast<long double>(F(0x992c6c)) - F(0xb7bb64)) / (static_cast<long double>(F(0xb47cf0)) - F(0xb7bb64));
    };
    if (F(0xb18eec) != 0.0f)
        F(0xad6b0c) = static_cast<float>(1.0L - glide_part());
    if (B(0x96f4f0) || B(0xb821e8))
        F(0xad6b0c) = static_cast<float>(glide_part());
    {
        const bool open = B(0x9965bc), anim = B(0xb821d8), transfer = B(0x96f4f0);
        const bool closing = F(0xb18eec) != 0.0f;
        if (open || (anim && !build_opening && (close_up || transfer)) || (F(0xad5bc8) != 0.0f && transfer) ||
            (close_up && anim && build_opening) || (closing && (close_up || (anim && build_opening))))
            F(0xad6b0c) = 1.0f;
    }
    if (shown && 0.0f < F(0xad6b0c)) {
        // the panel at the bottom right, sliding in with the side panels; its width
        // follows g_Starmap_BottomPanelTarget (11 with the build panel open, -10 with a
        // transfer or the fleet panel, else 0) a pixel a frame
        int target = 0;
        if (B(0x9965bc))
            target = 0xb;
        if (B(0x96f4f0) || B(0xb821e8))
            target = -10;
        I(0xad2bb4) = target;
        int& pos = I(0xaecaf0);
        if (pos < target)
            pos++;
        else if (pos > target)
            pos--;
        const long double x = (1.0L - static_cast<long double>(std::sin(quarter(F(0xad6b0c))))) * 200.0L + 445.0L;
        glow(idx++, static_cast<float>(x), 380, static_cast<float>(pos + 0xb0), 30);
    }
    if (shown && B(0xb800a1)) // the tank info's panel
        glow(idx++, 445, 380, 176, 30);
    F(0x6ea020) = static_cast<float>(I(0x830794) - 1) * 320.0f / 639.0f;
}

// Starmap_FleetCallback (0x5bee60), the part drawn so far: the radial menu's icons
// (sprite 9, frame g_Starmap_CommandIconFrames[command]) at g_Starmap_MenuIconX/Y
// from the menu's corner, once the menu is 30 ticks open. The loop runs while the
// byte offset is below 0xd: items 0..3. Not yet: the popups, the side panel and tank
// info titles, the minimap, the fleet panel's groups and the tank list.
// Starmap_BuildPlanetProblemList (0x5b9db0): the current planet's problems 1..19
// with a level above 99999 (every one with the cheat), sorted by level, the 4
// worst, from g_Starmap_ProblemList[1]; [0] stays 0.
void Starmap::build_planet_problem_list()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const uint32_t list = 0xb80dac; // g_Starmap_ProblemList
    I(0xb0e250) = 0;                // g_Starmap_ProblemCount
    I(list) = 0;
    const uint32_t r = planet(I(0x982960));
    const auto level = [&](int k) { return I(r + 0x118 + static_cast<uint32_t>(k) * 4); };
    uint32_t end = list; // puVar6: the list's last entry
    for (int k = 1; k <= 0x13; k++) {
        const int v = level(k);
        if (v <= 99999 && !m.at<uint8_t>(0x99c68c))
            continue;
        int i = I(0xb0e250);
        while (i > 0) {
            if (v <= level(I(list + static_cast<uint32_t>(i) * 4)))
                break;
            i--;
        }
        if (i + 1 < 5) {
            if (end < 0xb80dbc) {
                I(0xb0e250)++;
                end += 4;
            }
            if (i + 2 <= I(0xb0e250))
                for (uint32_t a = end, n = static_cast<uint32_t>(I(0xb0e250) - (i + 2) + 1); n != 0; n--, a -= 4)
                    I(a) = I(a - 4);
            I(list + static_cast<uint32_t>(i + 1) * 4) = k;
        }
    }
}

// SelectionInfo_Draw (0x5bafd0)(x, y, flags): the selection's lines in the box at the
// bottom left (drawn at 50, 424, flags 0). Faded by the space battle's entry
// (g_ColorIntensityMultiplier = (1 - g_SpaceBattle_EnterProgress) * 100).
// - A fleet: its name (colour 3; 6 when it is a monster group (+0x53 & 4), 1 when
//   +0x53 & 0x40), its race, its order ("Mozgás: ..." / "Támadás: ..." with the
//   target's name; for the player's own, or with the cheat), its ships, tanks and
//   capacity (shorter forms past 19 characters; shown when it is the player's, with
//   the cheat, or with radar level 2), and its speed (with radar level 3).
// - A planet: its name; with knowledge of it (the player's, a satellite, empire 7's
//   special case, the cheat) the production percent and the growth rate at the left;
//   the satellite level's name for another's planet; its race; the population; and
//   for the player's own (or the cheat) its problems in turn every 30 ticks (the
//   morale first) and what it builds (ship and tank in turn every 30 ticks).
// (The space battle's and the colony screen's versions are not ported.)
void Starmap::selection_info(int x, int y, int flags)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const auto txt = [&](int i) { return game_.text.get(2, 3, i); };
    // in the battle (g_CurrentViewMode 0xb) its own, alone once it is in
    if (I(0x99c008) == 0xb && battle_selection_info) {
        battle_selection_info(x, y, flags);
        if (1.0f <= m.at<float>(0xb821f4))
            return;
    }
    // (Colony_DrawSelectionInfo in the colony: its caller draws it)
    const int saved = I(0x6ca1f0);
    I(0x6ca1f0) = ftol(static_cast<double>((1.0L - m.at<float>(0xb821f4)) * 100.0L));
    const int player = I(0x6d2c68);
    const bool cheat = B(0x99c68c);
    const int radar = radar_update_empire_ranges(game_);
    const int fl = flags + 0xc;
    char buf[0x200];
    const auto draw = [&](const std::string& t, int dx, int dy, int len, int font, int f, int colour) {
        text_.draw(t.c_str(), dx, dy, len, font, f, colour);
    };
    const auto done = [&] { I(0x6ca1f0) = saved; };
    // the name tables LoadGameTextFiles fills: g_Empire_RaceNames_Array (text 0x11/1,
    // from 0x22; entry 0 empty), g_MoraleBandNames (0x11/4 from 0x29) and
    // g_ProblemNames (0x11/4 from 0x15)
    const auto race = [&](int e) { return e == 0 ? std::string() : game_.text.get(0x11, 1, e + 0x21); };
    if (I(0x999f5c) != 1) {
        const int fleet = I(0x990c24);
        if (fleet < 1)
            return done();
        uint8_t* C = game_.fleet(fleet);
        if (C[0x15] == 0xff)
            return done();
        int c = 3, c2 = 0x21;
        if (C[0x53] & 4) {
            c = 6;
            c2 = 6;
        } else if (C[0x53] & 0x40) {
            c = 1;
            c2 = 1;
        }
        const auto cstr = [](const uint8_t* p, std::size_t n) {
            std::string r;
            for (std::size_t i = 0; i < n && p[i]; i++)
                r += static_cast<char>(p[i]);
            return r;
        };
        draw(cstr(C, 0x80), x, y + 3, 0x13, 2, fl, c);
        if (flags == 1)
            y++;
        draw(race(C[0x15]), x, y + 0xf, 0x13, 1, fl, c2);
        if (C[0x15] == player || cheat) {
            const int16_t order = field<int16_t>(C, 0x40), kind = field<int16_t>(C, 0x42);
            if (order == 0)
                draw(txt(3), x, y + 0x18, 0x13, 1, fl, c2);
            else {
                std::string target;
                if (kind == 0)
                    target = txt(4);
                if (kind == 1)
                    target = mem_cstr(m, planet(ftol(field<float>(C, 0x44))), 0x20);
                if (kind == 2)
                    target = cstr(game_.fleet(ftol(field<float>(C, 0x44))), 0x80);
                if (order == 1 || order == 2) {
                    std::snprintf(buf, sizeof buf, (txt(order == 1 ? 5 : 6) + ":%s").c_str(), target.c_str());
                    draw(buf, x, y + 0x18, 0x13, 1, fl, c2);
                }
            }
        }
        const int ships = field<int32_t>(C, 0x54), tanks = field<int32_t>(C, 0x58);
        if ((C[0x15] == player || cheat || radar > 1) && (C[0x53] & 0x44) == 0) {
            std::snprintf(buf, sizeof buf, (txt(7) + ":%d " + txt(8) + ":%d " + txt(9) + ":%d/%d").c_str(), ships - tanks,
                          tanks, field<int32_t>(C, 0x5c), field<int32_t>(C, 0x78));
            if (std::strlen(buf) > 0x13)
                std::snprintf(buf, sizeof buf, (txt(10) + ":%d " + txt(11) + ":%d " + txt(12) + ":%d/%d").c_str(),
                              ships - tanks, tanks, field<int32_t>(C, 0x5c), field<int32_t>(C, 0x78));
            if (std::strlen(buf) > 0x13)
                std::snprintf(buf, sizeof buf, (txt(10) + ":%d " + txt(11) + ":%d " + txt(12) + ":%d").c_str(),
                              ships - tanks, tanks, field<int32_t>(C, 0x5c));
            draw(buf, x, y + 0x21, 0x13, 1, fl, c2);
        }
        if (C[0x15] != player && !cheat && radar < 3)
            return done();
        if (C[0x53] & 4)
            return done();
        std::snprintf(buf, sizeof buf, (txt(0xd) + ": %d").c_str(),
                      ftol(static_cast<double>(static_cast<long double>(field<float>(C, 0x38)) * 100.0L + 0.5L)));
        draw(buf, x, y + 0x2a, 0x13, 1, fl, c2);
        return done();
    }
    // a planet
    const int cur = I(0x982960);
    const uint32_t P = planet(cur);
    const uint8_t owner = m.at<uint8_t>(P + 0x20);
    draw(mem_cstr(m, P, 0x20), x, y + 3, 0x13, 2, fl, 0x22);
    if (flags == 1)
        y++;
    const uint8_t sat = m.at<uint8_t>(P + 0xc4 + static_cast<uint32_t>(player));
    const bool seen = owner == player || (player == 7 && m.at<uint8_t>(P + 0xcb) == 0) || sat != 0;
    if (seen || cheat) {
        draw("\x03:", x - 0x2a, y + 3, 8, 2, 0xc, 1);
        draw(std::to_string(planet_get_production_percent(game_, cur)) + "%", x - 0x20, y + 4, 8, 1, 0xc, 1);
    }
    if (seen || cheat) {
        const uint32_t race = owner != 0 ? m.at<uint8_t>(P + 0x21) : static_cast<uint32_t>(player);
        draw("\x01:", x - 0x2a, y + 0x2a, 8, 2, 0xc, 1);
        draw(std::to_string(I(0x6d3c50 + (m.at<uint8_t>(P + 0x22) + race * 9) * 4)) + "%", x - 0x20, y + 0x2b, 8, 1, 0xc, 1);
    }
    if (owner != player) {
        int level = -1;
        if (player == 7 && m.at<uint8_t>(P + 0xcb) == 0)
            level = 1;
        else if (sat != 0)
            level = sat;
        if (level >= 0)
            draw(mem_cstr(m, 0x983c50 + static_cast<uint32_t>(level) * 0x114, 0x40), x, y + 0x21, 0x13, 1, fl, 0x23);
    }
    draw(race(owner), x, y + 0xf, 0x13, 1, fl, 0x23);
    if (owner != 0 && (seen || cheat)) {
        std::snprintf(buf, sizeof buf, (txt(1) + ": %d (%+d)").c_str(), I(P + 0x28), I(P + 0x2c));
        draw(buf, x, y + 0x18, 0x13, 1, fl, 0x23);
    }
    if (owner != player && (!cheat || owner == 0))
        return done();
    // the problems in turn, every 30 ticks
    const int tick = I(0x98fff0); // g_GameTotalTickCount
    if (cur != I(0xb82298)) {
        I(0xb82290) = tick;
        I(0xb82294) = 0;
        I(0xb82298) = cur;
    }
    for (int d = tick - I(0xb82290); 0x1d < d; d -= 0x1e) {
        I(0xb82290) += 0x1e;
        I(0xb82294)++;
        if (I(0xb0e250) < I(0xb82294))
            I(0xb82294) = 0;
    }
    if (I(0xb0e250) < I(0xb82294))
        I(0xb82294) = 0;
    I(0xb8229c) = I(0xb80dac + static_cast<uint32_t>(I(0xb82294)) * 4);
    if (I(0xb82294) < 1)
        std::snprintf(buf, sizeof buf, (txt(2) + ": %s").c_str(),
                      game_.text.get(0x11, 4, I(P + 0x30) / 100 + 0x29).c_str());
    else
        std::snprintf(buf, sizeof buf, "%d%% %s", I(P + 0x118 + static_cast<uint32_t>(I(0xb8229c)) * 4) / 10000,
                      game_.text.get(0x11, 4, I(0xb8229c) + 0x15).c_str());
    draw(buf, x, y + 0x21, 0x13, 1, fl, 0x23);
    // what it builds: the ship and the tank in turn every 30 ticks
    int q = -1;
    if (m.at<int16_t>(P + 0x78) > 0)
        q = 0;
    if (m.at<int16_t>(P + 0x80) >= 1 && !((tick / 0x1e) % 2 != 0 && q != -1))
        q = 1;
    if (q < 0)
        return done();
    const int dq = m.at<int16_t>(P + 0x78 + static_cast<uint32_t>(q) * 8);
    const int pct = 100 - (I(P + 0xa0 + static_cast<uint32_t>(q) * 4) * 100) / field<int32_t>(design(owner, dq), 0x20);
    const std::string name = design_name(owner, dq);
    for (const char* f : {"%s - %d%%", "%s-%d%%", "%s%d%%"}) {
        std::snprintf(buf, sizeof buf, f, name.c_str(), pct);
        if (std::strlen(buf) <= 0x13)
            break;
    }
    draw(buf, x, y + 0x2a, 0x13, 1, fl, 1);
    done();
}

// Starmap_FleetCallback (0x5bee60) from 0x5bf68f: the notice board (UI_ShowNotice's
// lines) and the game info lines.
// - Outside a network game the board scrolls: when g_CurrentTickCount is more than 100
//   past g_Notice_ScrollTime, one pixel up (g_Notice_ScrollPixels), and at 10 an empty
//   notice in colour 3 moves the lines up (UI_ShowNotice resets the pixels); the time
//   is set to now then, and when it is ahead of now.
// - The info lines (g_GameInfo_Active) at (0x14, 0x28 + 10 i), length 0x50, font 2,
//   flags 4, in their value as the colour.
// - The 8 lines under them from y (n + 5) * 10 less the pixels, length 100, font 2,
//   flags 0xc (clipped to a viewport from that y down), in g_Notice_Colours; the top
//   line fades with g_ColorIntensityMultiplier (9 - pixels) * 10.
void Starmap::notice_board()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(0xa08c34)) { // g_Multiplayer_StatusFlags
        const int now = I(0x99c550), t = I(0xb82208);
        bool set = false;
        if (now > t + 100) {
            if (++I(0xb8220c) >= 10)
                ui_show_notice(game_, "", 3);
            set = true;
        } else if (now < t)
            set = true;
        if (set)
            I(0xb82208) = I(0x99c550);
    }
    int n = 0;
    for (const auto& e : game_.game_info_active) {
        text_.draw(e.text.c_str(), 0x14, 0x28 + n * 10, 0x50, 2, 4, e.value);
        n++;
    }
    n += 5;
    const int w = scene_.dev().width(), h = scene_.dev().height();
    const int right = (w * 0x27f - 0x27f) / 0x27f, top = ((h - 1) * n * 10) / 0x1df, bottom = (h * 0x1df - 0x1df) / 0x1df;
    I(0x993a30) = 0; // g_Viewport_Left, Top, Right, Bottom, Width, Height
    I(0x993a60) = top;
    I(0x993a2c) = right;
    I(0x993a5c) = bottom;
    I(0x993f2c) = right + 1;
    I(0x993f10) = bottom - top + 1;
    for (int i = 0; i < 8; i++) {
        if (i == 0)
            I(0x6ca1f0) = (9 - I(0xb8220c)) * 10; // g_ColorIntensityMultiplier
        text_.draw(game_.notice_lines[static_cast<std::size_t>(i)].c_str(), 0x14, (n + i) * 10 - I(0xb8220c), 100, 2, 0xc,
                   I(0xb768b8 + static_cast<uint32_t>(i) * 4));
        I(0x6ca1f0) = 100;
    }
    I(0x993a60) = 0;
    I(0x993a5c) = bottom;
    I(0x993f2c) = right + 1;
    I(0x993f10) = bottom + 1;
}

// Starmap_FleetCallback's build panel part (from 0x5bf8c2): the planet's name at the
// top (font 3 for 12 characters or fewer, else 2); for the ship (left) and tank
// (right) lines: the capacity (or text 2/4/2 when there is none), the title (2/4/3),
// the four queue slots (the design's name, colour 6 when the design list is open on
// it; the count, times 5 for a design with +0x36, the first slot less what is built;
// the price "$" + count * the design's +0x24), and the progress bar (76 wide; its
// unbuilt part pulses with g_UI_Pulse300 when there is no capacity), which also sets
// g_Starmap_ShipModelProgress / g_Starmap_TankModelProgress. Then the design list's
// box.
uint8_t* Starmap::design(int empire, int index)
{
    return game_.unit_designs.at(static_cast<std::size_t>(empire)).at(static_cast<std::size_t>(index)).data();
}

std::string Starmap::design_name(int empire, int index)
{
    const uint8_t* d = design(empire, index);
    return std::string(reinterpret_cast<const char*>(d), strnlen(reinterpret_cast<const char*>(d), 0x20));
}

void Starmap::build_panel_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960);
    const uint32_t P = planet(cur);
    const auto draw_int = [&](int v, int x, int y, int len, int font, int flags, int colour) { // DrawInt 0x499da0
        text_.draw(std::to_string(v).c_str(), x, y, len, font, flags, colour);
    };
    const std::string name = mem_cstr(m, P, 0x20);
    if (name.size() <= 0xc)
        text_.draw(name.c_str(), 0x140, 0x30, 0xc, 3, 7, 1);
    else
        text_.draw(name.c_str(), 0x140, 0x32, 0x14, 2, 7, 1);
    const int ys[4] = {0x8d, 0xd6, 0x10f, 0x146};
    const int player = I(0x6d2c68), owner = m.at<uint8_t>(P + 0x20);
    for (int s = 0; s < 2; s++) {
        const uint32_t su = static_cast<uint32_t>(s);
        const int x = s * 500;
        const int cap = I(P + 0x70 + su * 4); // g_Planet_ShipProductionCapacity
        if (cap > 0)
            draw_int(cap, x + 0x45, 0x69, 8, 3, 7, 1);
        else
            text_.draw(game_.text.get(2, 4, 2).c_str(), x + 0x45, 0x69, 8, 3, 7, 1);
        text_.draw(game_.text.get(2, 4, 3).c_str(), x + 0x29, 0x5e, 10, 2, 5, 1);
        for (int k = 0; k < 4; k++) {
            const uint32_t ku = static_cast<uint32_t>(k);
            const int d = m.at<int16_t>(P + 0x78 + su * 8 + ku * 2);
            if (d <= 0)
                continue;
            const int mult = field<uint8_t>(design(player, d), 0x36) ? 5 : 1;
            int count = m.at<uint8_t>(P + 0x88 + su * 4 + ku);
            if (k == 0)
                count -= m.at<uint8_t>(P + 0xa8 + su);
            int colour = 3;
            if (m.at<uint8_t>(0x98fffc) && s == I(0x96f288) && k == I(0x99c0bc))
                colour = 6;
            const int y = ys[k], ex = s * 0x1f5 + 0x1f;
            text_.draw(design_name(owner, d).c_str(), ex, y + 2, 0x12, 2, 4, colour);
            draw_int(count * mult, s * 0x13b + 0xa3, y + 0xc, 3, 2, 7, 1);
            const std::string price = "$" + std::to_string(field<int32_t>(design(owner, d), 0x24) * count);
            text_.draw(price.c_str(), ex, y + 0x14 + (s == 0 ? 2 : 0), 10, 2, 4, 1);
        }
        const int16_t q = m.at<int16_t>(P + 0x78 + su * 8);
        if (q > 0) {
            const int w = 0x4c - (I(P + 0xa0 + su * 4) * 0x4c) / field<int32_t>(design(owner, q), 0x20);
            m.at<float>(s == 0 ? 0xb80740 : 0xaecaf4) = static_cast<float>(static_cast<double>(w) / 76.0);
            draw_.colored_box(x + 0x20, 0x98, w, 4, 3, false);
            I(0x6ca1f0) = cap > 0 ? 0 : I(0x99314c); // g_UI_Pulse300
            draw_.colored_box(x + w + 0x20, 0x98, 0x4c - w, 4, 6, false);
            I(0x6ca1f0) = 100;
        }
    }
    if (m.at<uint8_t>(0x98fffc)) { // the design list's box
        I(0x6d1718) = 2;
        prims_.panel(I(0x70b398) - 6, I(0x70b39c) - 2, (I(0xb821cc) + 1) * I(0xb821d4) * 6 + 3, I(0xb821d0) * 0xd + 4, 0, 10,
                     0, 0x3c, 0, 5, 0, 0x1e, false);
        I(0x6d1718) = 1;
    }
}

// InfoStr_GetText (0x524170): the text of the infostr.txt row with that id; row 0
// (and an id not found) gives "-" (s___Error___006ebc7c)
std::string Starmap::info_str_text(int id)
{
    Memory& m = game_.mem;
    const int n = m.at<int32_t>(0x99ec3c); // g_InfoStr_Count
    int i = 0;
    while (i < n && m.at<int16_t>(0x996c90 + static_cast<uint32_t>(i) * 0xc) != id)
        i++;
    if (i >= n)
        i = 0;
    if (i != 0 && i < static_cast<int>(game_.info_strings.size()))
        return game_.info_strings[static_cast<std::size_t>(i)];
    return "-";
}

// PlanetInfo_DrawTexts (0x5b9e90)(x, y): the close-up's planet panel, fading in with
// the zoom (intensity t * t * 80 + 20, t from the return zoom (at least 540) to 600;
// 100 in the colony screen). Labels are texts 2/2/1..18 at x + 10. Lines:
// - the name; the surface type, with " (N% production)" when it is seen (own, the
//   player's satellite there, the cheat; for empire 7 always, a bug of the check);
// - owned: the owner's name; the race (an unowned planet's growth uses the player's
//   race), with "(N% pop grow)" when seen; population "\x01%d (%+d)" when seen;
// - own (or the cheat): morale, tax income "$%d", workers (population against need,
//   colour 6 when short), energy (produced against demand);
// - the tanks, own or with a satellite level above 1 (empire 7: only with its
//   satellite there);
// - the info tag, cycling every 30 ticks through the five slots that have one;
// - own (or the cheat): the problems (level / 10000 "%" name);
// - own: tax, autobuild and priority with their settings and the "-" / "+" buttons
//   (the label lit while a button is held over it).
void Starmap::planet_info_texts(int x, int y)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const auto label = [&](int k) { return game_.text.get(2, 2, k); };
    const int cur = I(0x982960);
    const uint32_t P = planet(cur);
    const float ret = m.at<float>(0xaebb38);
    const int ci = ftol(static_cast<double>(ret <= 540.0f ? 540.0f : ret));
    const float cf = static_cast<float>(ci);
    const int view = I(0x99c008);
    if (!(cf < m.at<float>(0x992c6c)) && view != 3)
        return;
    const float t = static_cast<float>((static_cast<long double>(m.at<float>(0x992c6c)) - cf) / static_cast<float>(600 - ci));
    I(0x6ca1f0) = ftol(static_cast<double>(static_cast<long double>(t) * t * 80.0f + 20.0f));
    if (view == 3)
        I(0x6ca1f0) = 100;
    const int lx = x + 10, vx = x + 0x4e;
    text_.draw(label(1).c_str(), lx, y + 10, 8, 3, 4, 1);
    text_.draw(mem_cstr(m, P, 0x20).c_str(), vx, y + 10, 0x1a, 3, 4, 3);
    text_.draw(label(2).c_str(), lx, y + 0x1a, 8, 3, 4, 1);
    const int owner = B(P + 0x20), player = I(0x6d2c68);
    const bool cheat = B(0x99c68c) != 0;
    const auto seen = [&] {
        if (owner == player)
            return true;
        if (player == 7 && B(P + 0xcb) == 0)
            return true;
        return B(P + 0xc4 + static_cast<uint32_t>(player)) >= 1 || cheat;
    };
    std::string line = game_.text.get(0x11, 5, B(P + 0x22)); // the surface type (17/5/1..8)
    if (seen())
        line += " (" + std::to_string(planet_get_production_percent(game_, cur)) + "% " + game_.text.get(0x11, 5, 20) + ")";
    text_.draw(line.c_str(), vx, y + 0x1a, 0x1b, 3, 4, 0x21);
    int row = 0x2a;
    if (owner != 0) {
        text_.draw(label(3).c_str(), lx, y + 0x2a, 8, 3, 4, 1);
        text_.draw(game_.text.get(0x11, 1, owner + 0x21).c_str(), vx, y + 0x2a, 0x1a, 3, 4, 0x21);
        row = 0x3a;
    }
    const int race = owner == 0 ? player : B(P + 0x21);
    line.clear();
    text_.draw(label(4).c_str(), lx, row + y, 8, 3, 4, 1);
    if (owner != 0)
        line = game_.text.get(0x11, 1, B(P + 0x21) + 5) + " "; // g_RaceName
    if (seen())
        line += "(" + std::to_string(I(0x6d3c50 + static_cast<uint32_t>(race * 9 + B(P + 0x22)) * 4)) + "% " +
                game_.text.get(0x11, 5, 21) + ")";
    text_.draw(line.c_str(), vx, row + y, 0x1a, 3, 4, 0x21);
    int r = row + 0x10;
    if (owner != 0 && seen()) {
        text_.draw(label(5).c_str(), lx, r + y, 8, 3, 4, 1);
        char buf[64];
        std::snprintf(buf, sizeof buf, "\x01%d (%+d)", I(P + 0x28), I(P + 0x2c));
        text_.draw(buf, vx, r + y, 0x1a, 3, 4, 0x21);
        r = row + 0x20;
    }
    if (owner != 0 && (owner == player || cheat)) {
        text_.draw(label(6).c_str(), lx, r + y, 8, 3, 4, 1);
        text_.draw(game_.text.get(0x11, 4, I(P + 0x30) / 100 + 0x29).c_str(), vx, r + y, 0x1a, 3, 4, 0x21);
        text_.draw(label(7).c_str(), lx, r + 0x10 + y, 8, 3, 4, 1);
        text_.draw(("$" + std::to_string(I(P + 0x44))).c_str(), vx, r + 0x10 + y, 0x1a, 3, 4, 0x21);
        const int wc = I(P + 0x50) <= I(P + 0x28) ? 0x21 : 6;
        text_.draw(label(8).c_str(), lx, r + 0x20 + y, 8, 3, 4, 1);
        text_.draw(("\x01" + std::to_string(I(P + 0x28))).c_str(), vx, r + 0x20 + y, 0x1a, 3, 4, wc);
        text_.draw(label(9).c_str(), x + 0x8c, r + 0x20 + y, 8, 3, 4, 1);
        text_.draw(("\x01" + std::to_string(I(P + 0x50))).c_str(), x + 0xd0, r + 0x20 + y, 0x1a, 3, 4, wc);
        const int ec = I(P + 0x4c) <= I(P + 0x48) ? 0x21 : 6;
        text_.draw(label(10).c_str(), lx, r + 0x30 + y, 8, 3, 4, 1);
        text_.draw(("\x02" + std::to_string(I(P + 0x48))).c_str(), vx, r + 0x30 + y, 0x1a, 3, 4, ec);
        text_.draw(label(11).c_str(), x + 0x8c, r + 0x30 + y, 8, 3, 4, 1);
        text_.draw(("\x02" + std::to_string(I(P + 0x4c))).c_str(), x + 0xd0, r + 0x30 + y, 0x1a, 3, 4, ec);
        r += 0x40;
    }
    if (owner != 0 &&
        (owner == player || ((player != 7 || B(P + 0xcb) != 0) && B(P + 0xc4 + static_cast<uint32_t>(player)) > 1) || cheat)) {
        text_.draw(label(12).c_str(), lx, r + y, 8, 3, 4, 1);
        text_.draw(std::to_string(I(P + 0x58)).c_str(), vx, r + y, 8, 3, 4, 0x21);
        r += 0x10;
    }
    // the info tag: the slot moves on every 30 ticks to the next one with a tag
    text_.draw(label(13).c_str(), lx, r + y, 8, 3, 4, 1);
    if (cur != I(0xb8228c)) {
        I(0xb82288) = I(0x98fff0);
        I(0x70bcc4) = 1;
        I(0xb8228c) = cur;
    }
    const auto tag = [&](int s) { return m.at<int16_t>(P + 0x168 + static_cast<uint32_t>(s) * 2); };
    int elapsed = I(0x98fff0) - I(0xb82288);
    while (elapsed > 0x1d) {
        I(0xb82288) += 0x1e;
        elapsed -= 0x1e;
        int s = I(0x70bcc4);
        do
            s = s % 5 + 1;
        while (tag(s) == 0 && s != I(0x70bcc4));
        I(0x70bcc4) = s;
    }
    if (tag(I(0x70bcc4)) != 0)
        text_.draw(info_str_text(tag(I(0x70bcc4))).c_str(), vx, r + y, 0x1a, 3, 4, 6);
    if (owner != 0 && (owner == player || cheat)) {
        int yy = r + 0x10 + y;
        text_.draw(label(14).c_str(), lx, yy, 9, 3, 4, 1);
        yy += 2;
        for (int i = 1; i <= I(0xb0e250); i++) {
            const int k = I(0xb80dac + static_cast<uint32_t>(i) * 4); // g_Starmap_ProblemList1..
            text_.draw(std::to_string(I(P + 0x118 + static_cast<uint32_t>(k) * 4) / 10000).c_str(), x + 0x56, yy, 2, 2, 6, 6);
            text_.draw("%", x + 99, yy, 1, 2, 4, 6);
            text_.draw(game_.text.get(0x11, 4, k + 0x15).c_str(), x + 0x70, yy, 0x20, 2, 4, 0x21);
            yy += 0xc;
        }
    }
    if (owner == player) {
        text_.draw(label(15).c_str(), lx, y + 0x104, 0x20, 2, 4, 1);
        text_.draw(label(16).c_str(), lx, y + 0x11a, 0x20, 2, 4, 1);
        text_.draw(label(17).c_str(), lx, y + 0x130, 0x20, 2, 4, 1);
        text_.draw(game_.text.get(0x11, 5, 22 + B(P + 0x34)).c_str(), x + 0x52, y + 0x104, 0x10, 2, 5, 0x21);
        text_.draw(game_.text.get(0x11, 5, 30 + B(P + 0x6c)).c_str(), x + 0x52, y + 0x11a, 0x10, 2, 5, 0x21);
        text_.draw(game_.text.get(0x11, 5, 41 + B(P + 0x6d)).c_str(), x + 0x52, y + 0x130, 0x10, 2, 5, 0x21);
        int yy = y + 0x10f;
        for (int i = 0; i < 3; i++) {
            const int mx = I(0xa03b7c), my = I(0xa03b78);
            const int c = B(0xa03b40) && x + 0xba <= mx && mx <= x + 0xd8 && yy - 0x10 <= my && my <= yy ? 2 : 1;
            text_.draw(label(18).c_str(), x + 0xba, yy - 0xb, 5, 2, 5, c);
            if (i != 1) {
                text_.draw("-", x + 0xe4, yy - 0xd, 1, 3, 4, 1);
                text_.draw("+", x + 0xfe, yy - 0xd, 1, 3, 4, 1);
            }
            yy += 0x16;
        }
    }
    I(0x6ca1f0) = 100;
}

void Starmap::fleet_callback()
{
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x99c580) && !m.at<uint8_t>(0xad2bb0))
        return;
    build_planet_problem_list();
    // (the cheat's colony map name: not yet)
    if (m.at<int32_t>(0x99c008) == 0xb && battle_unit_panel) // g_CurrentViewMode
        battle_unit_panel(0x140, 0x22);
    if (m.at<uint8_t>(0xad6b00)) // g_Starmap_PlanetCloseUp
        planet_info_texts(0x140, 0x22);
    // the fleet's state icon: sprite 0xb for +0x53 & 0x40, 3 for & 4
    if (m.at<int32_t>(0x999f5c) != 1 && m.at<int32_t>(0x990c24) > 0) {
        const uint8_t st = game_.fleet(m.at<int32_t>(0x990c24))[0x53];
        if (st & 0x40)
            draw_.sprite_frame(kStarmapSpriteTable, 0xb, 1, 6, 0x1ae); // Sprite_DrawFirstFrameAt
        else if (st & 4)
            draw_.sprite_frame(kStarmapSpriteTable, 3, 1, 6, 0x1ad);
    }
    selection_info(0x32, 0x1a8, 0);
    // the transfer and production buttons (sinking with the space battle's entry)
    const int by = ftol(static_cast<double>(static_cast<long double>(m.at<float>(0xb821f4)) * 400.0L + 430.0L));
    if (m.at<uint8_t>(0xb80d78))
        draw_.sprite_frame(kStarmapSpriteTable, 9, m.at<int32_t>(0x70b3ac), 0xab, by);
    if (m.at<uint8_t>(0xad2bb8))
        draw_.sprite_frame(kStarmapSpriteTable, 9, m.at<int32_t>(0x70b3b0), 0x1a3, by);
    // the redirect being picked: its icon blinks
    if (m.at<int32_t>(0xad45c4) && m.at<uint8_t>(0x99c55d))
        draw_.sprite_frame(kStarmapSpriteTable, 9, m.at<int32_t>(0x70b3b4), 0x1d7, 0x1ae);
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) / 10 == 2) // a planet's or fleet's name edited
        draw_text_edit(game_, draw_, text_);
    transfer_texts();
    notice_board();
    if ((!m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0)) && m.at<uint8_t>(0x9965bc))
        build_panel_texts();
    if (m.at<uint8_t>(0xb47540) && 30.0f <= m.at<float>(0xb82224) && m.at<uint8_t>(0xb821d9) &&
        (!m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0))) {
        for (uint32_t i = 0; i * 4 < 0xd; i++) {
            const int cmd = m.at<int32_t>(0xb7fd58 + i * 4); // g_Starmap_MenuCommands
            if (cmd > 0)
                draw_.sprite_frame(kStarmapSpriteTable, 9, m.at<int32_t>(0x70b3a8 + static_cast<uint32_t>(cmd) * 4),
                                   m.at<int32_t>(0x70b420 + i * 4) + m.at<int32_t>(0xb768b4),
                                   m.at<int32_t>(0x70b434 + i * 4) + m.at<int32_t>(0xb768d8));
        }
    }
}

// Starmap_DrawOverlay (0x5bcf10) from 0x5bd2f5: the cheat's texts, all font 2, flags 4.
// - A selected planet's virus time (+0xb8, when not 0): "Virusido:" N at (0xa, 0x17c),
//   colour 2.
// - Story_GetFleetLevel " " g_Difficulty at (0xa, 0x186), 5 characters, colour 2.
// - With a story id (g_Campaign_CurrentStoryID) or a loaded id (g_ScriptVar_LastLoadID):
//   "s" id, then " m" id, at (0x32, 0x186), colour 6.
// - Every mission id of the 256 lists, each followed by ", ", at (0xa, 0x190), 0x38
//   characters, colour 3; the story history's ids the same at (0xa, 0x19a), colour 7.
// - The story timers 1..g_StoryTimer_Count that run (ticks not -1): id " : " ticks / 50
//   at (0x21c, 0x8c + 10 per one shown), 0xd characters, colour 3.
void Starmap::cheat_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto num = [](int v) { return std::to_string(v); };
    if (I(0x999f5c) == 1) { // a planet selected
        const int16_t virus = m.at<int16_t>(planet(I(0x982960)) + 0xb8);
        if (virus != 0)
            text_.draw(("Virusido:" + num(virus)).c_str(), 0xa, 0x17c, 0xf, 2, 4, 2);
    }
    // Story_GetFleetLevel (0x5d2f82): 1 + how many of 2, 4, 6, 9, 12, 15, 19, 24 the
    // player's planet count reaches (in turn), at most 9
    static constexpr int kSteps[8] = {2, 4, 6, 9, 12, 15, 19, 24};
    const int planets = I(0x99c5d4 + static_cast<uint32_t>(I(0x6d2c68)) * 4); // g_EmpirePlanetCount
    int level = 1;
    while (level < 9 && kSteps[level - 1] <= planets)
        level++;
    text_.draw((num(level) + " " + num(I(0x712668))).c_str(), 0xa, 0x186, 5, 2, 4, 2);
    if (I(0x9a3060) || I(0x9a3064)) {
        std::string t;
        if (I(0x9a3060))
            t = "s" + num(I(0x9a3060));
        if (I(0x9a3064))
            t += " m" + num(I(0x9a3064));
        text_.draw(t.c_str(), 0x32, 0x186, 0xf, 2, 4, 6);
    }
    std::string list;
    for (const auto& slot : game_.story_lists.missions)
        for (const auto& e : slot)
            list += num(e.first) + ", ";
    text_.draw(list.c_str(), 0xa, 0x190, 0x38, 2, 4, 3);
    list.clear();
    for (const auto& e : game_.story_lists.history)
        list += num(e.first) + ", ";
    text_.draw(list.c_str(), 0xa, 0x19a, 0x38, 2, 4, 7);
    int y = 0x8c;
    for (int i = 1; i <= I(0xba248c); i++) { // g_StoryTimer_Count
        const int ticks = I(0xba0a1c + static_cast<uint32_t>(i - 1) * 8);
        if (ticks == -1)
            continue;
        text_.draw((num(I(0xba0a18 + static_cast<uint32_t>(i - 1) * 8)) + " : " + num(ticks / 50)).c_str(), 0x21c, y, 0xd, 2, 4, 3);
        y += 10;
    }
}

void Starmap::draw_overlay()
{
    Memory& m = game_.mem;
    m.at<float>(0xad6b0c) = 0; // g_Starmap_SidePanelSlide
    draw_planet_names();
    draw_redirect_lines();
    draw_fleet_icons();
    draw_fleet_paths();
    const bool shown = !m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0); // g_UI_TransitionActive, g_Starmap_DrawingForCapture
    const float zoom = m.at<float>(0x992c6c);                              // g_Starmap_Zoom
    const auto brightness = [&](int i) { return m.at<float>(kStarmapPanels + 0x168 + static_cast<uint32_t>(i) * 4); };
    const auto colours = [&](int i, UIPrims::Colour& fill, UIPrims::Colour& outline) {
        const float g = brightness(i) * 54.0f, b = brightness(i) * 90.0f, b2 = brightness(i) * 130.0f;
        fill = {0, g, b, 100};
        outline = {0, b, b2, 70};
    };
    int panel = 0;
    if (shown && m.at<uint8_t>(0xad6b00)) { // g_Starmap_PlanetCloseUp
        const float back = m.at<float>(0xaebb38); // g_Starmap_CloseUpReturnZoom
        const int v = ftol(back > 540.0f ? back : 540.0f);
        const float fv = static_cast<float>(v);
        if (fv < zoom) {
            UIPrims::Colour fill, outline;
            colours(0, fill, outline);
            prims_.set_panel(0, kStarmapPanels, 319, 33, 302, 326, false, fill, outline, 0.005f, 0.005f);
            panel = 1;
            const uint32_t P = planet(m.at<int32_t>(0x982960)); // g_CurrentPlanetID
            if (m.at<uint8_t>(P + 0x20) == static_cast<uint32_t>(m.at<int32_t>(0x6d2c68))) {
                const float span = static_cast<float>(600 - v);
                for (int y = 0x120; y < 0x162; y += 0x16) {
                    const auto row = [&](int x, int w) {
                        const float t = (zoom - fv) / span;
                        const int oa = ftol(255.0f - t * 180.0f), fa = ftol(255.0f - t * 100.0f);
                        prims_.panel(x, y, w, 0x12, 0, 0, 0, fa, 0, 0, 0, oa, false);
                    };
                    row(399, 0x66);
                    row(0x1f9, 0x20);
                    if (y != 0x136) {
                        row(0x21d, 0x16);
                        row(0x237, 0x16);
                    }
                }
            }
        }
        m.at<float>(0xad6b0c) = (zoom - back) / (600.0f - back);
    }
    if (shown) {
        UIPrims::Colour fill, outline;
        colours(panel, fill, outline);
        prims_.set_panel(panel, kStarmapPanels, 5, 423, 162, 52, false, fill, outline, 0.005f, 0.005f);
    }
    if ((!m.at<uint8_t>(0x99c68e) || m.at<int32_t>(0xbc9658) == 3) && shown) // g_DemoMode, g_DemoMode_ModelKind
        prims_.add(0x10f, 0x181, 0x62, 0x47, 0, 0, 0, 0x40, false);
    if (shown && m.at<uint8_t>(0x99c68c)) // g_CheatMode
        cheat_texts();
    m.at<uint8_t>(0xb821d9) = 0; // g_Starmap_MenuIconsShown
    if (m.at<uint8_t>(0xb47540) && !(m.at<float>(0xb82224) < 30.0f) && m.at<uint8_t>(0xa03b68) && shown)
        m.at<uint8_t>(0xb821d9) = 1;
    // the fleet order message (g_Starmap_OrderMessage), fading with its timer: colour 6
    // for an attack order (g_Starmap_OrderMessageOrder 2), else 7
    const int timer = m.at<int32_t>(0xad3848); // g_Starmap_OrderMessageTimer
    if (timer > 0) {
        m.at<int32_t>(0x6ca1f0) = timer; // g_ColorIntensityMultiplier
        char msg[0x101];
        for (uint32_t k = 0; k < 0x100; k++)
            msg[k] = static_cast<char>(m.at<uint8_t>(0xad4218 + k));
        msg[0x100] = 0;
        text_.draw(msg, 6, 0x19c, 100, 2, 4, m.at<int32_t>(0xb7bb74) != 2 ? 7 : 6);
        m.at<int32_t>(0x6ca1f0) = 100;
    }
}

// Starmap_DrawPlanetNames (0x5a3b00): each planet the player knows (or the cheat) is
// shown, and if its map point is in front of the camera: its name, centred, sqrt(zoom
// / 5) below the point, in font 1, colour 15 + owner, clipped to the viewport, when
// it has an owner, the story or the tutorial asks, or it blinks (+0xba, then at
// g_UI_Pulse300); beyond zoom 590 the names fade out. An attacked planet (+0xb8)
// gets sprite 4's frame (tick / 200) % 4 + 1 at the point - 13. Not yet: the
// wormhole lines (DrawLine3D).
void Starmap::draw_planet_names()
{
    Memory& m = game_.mem;
    const int saved = m.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    const int player = m.at<int32_t>(0x6d2c68);
    const float scale = m.at<float>(0xb776a4);
    const float ox = m.at<float>(0xb47ce0), oy = m.at<float>(0xb47ce4), oz = m.at<float>(0xb47ce8);
    const float zoom = m.at<float>(0x992c6c);
    const bool shown = !m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0);
    for (int p = 1; p <= max_planets; p++) {
        const uint32_t P = planet(p);
        if (!(m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) > 0) && !m.at<uint8_t>(0x99c68c))
            continue;
        const std::size_t i = static_cast<std::size_t>(p - 1);
        if (i < planets_.size()) { // SubObject_Show
            planets_[i]->hidden = false;
            clouds_[i]->hidden = false;
            clouds2_[i]->hidden = false;
        }
        const float w[3] = {-ox * scale, (m.at<float>(P + 0x18) - oy) * scale, (m.at<float>(P + 0x1c) - oz) * scale};
        float v[3];
        scene_.to_view(w, v);
        if (!(v[2] < 0.0f))
            continue;
        const float f = scene_.focal / v[2];
        const float sx = -f * v[0] + scene_.half_w, sy = -f * v[1] + scene_.half_h; // WorldToScreen
        const float x640 = static_cast<float>(static_cast<double>(sx * 639.0f) / static_cast<float>(scene_.dev().width() - 1));
        const float y640 = static_cast<float>(static_cast<double>(sy * 479.0f) / static_cast<float>(scene_.dev().height() - 1));
        const uint8_t owner = m.at<uint8_t>(P + 0x20), blink = m.at<uint8_t>(P + 0xba);
        if (owner || m.at<int32_t>(0xba13e4) || m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198) || blink) {
            // (g_Story_ShowPlanetNames_NeverSet, g_TutorialEventActive, g_TutorialWaitClickFlag)
            m.at<int32_t>(0x6ca1f0) = blink ? m.at<int32_t>(0x99314c) : saved; // g_UI_Pulse300
            if (!(zoom < 590.0f))
                m.at<int32_t>(0x6ca1f0) = ftol(100.0 - (static_cast<double>(zoom) - 590.0) / 9.1 * 100.0);
            const int below = ftol(std::sqrt(static_cast<double>(zoom / 5.0f)));
            if (shown && !m.at<uint8_t>(0xb8226c)) {
                char name[0x19];
                for (uint32_t k = 0; k < 0x18; k++)
                    name[k] = static_cast<char>(m.at<uint8_t>(P + k));
                name[0x18] = 0;
                text_.draw(name, ftol(x640), ftol(static_cast<float>(below) + y640), 0x14, 1, 0xf, owner + 0xf);
            }
        }
        if (m.at<int16_t>(P + 0xb8) != 0) {
            const int frame = (m.at<int32_t>(0x99c550) / 200) % 4 + 1; // g_CurrentTickCount
            draw_.sprite_frame(kStarmapSpriteTable, 4, frame, ftol(x640 - 13.0f), ftol(y640 - 13.0f));
        }
    }
    m.at<int32_t>(0x6ca1f0) = saved;
    // the wormholes both of whose ends the player has seen (or the cheat): a line each
    // way in the wormhole's colour
    if (m.at<uint8_t>(0xb8226c))
        return;
    const int n = m.at<int32_t>(0x990b14); // g_WormholeCount
    for (int w = 1; w <= n; w++) {
        const uint32_t r = 0x99c4a0 + static_cast<uint32_t>(w) * 0x1c; // g_Wormhole_X1 ...
        if (!((m.at<uint8_t>(r + 8) && m.at<uint8_t>(r + 0x14)) || m.at<uint8_t>(0x99c68c)))
            continue;
        const float a[3] = {0, m.at<float>(r), m.at<float>(r + 4)};
        const float b[3] = {0, m.at<float>(r + 0xc), m.at<float>(r + 0x10)};
        const uint32_t colour = ((static_cast<uint32_t>(m.at<uint8_t>(r + 0x18)) | 0x4000u) << 8 | m.at<uint8_t>(r + 0x19)) << 8 |
                                m.at<uint8_t>(r + 0x1a);
        draw_line_3d(a, b, colour, 0.7f, 1);
        draw_line_3d(b, a, colour, 0.7f, 1);
    }
}

// 0x5a3f40: unless g_Starmap_ZoomedInHide, a line from each of the player's planets
// that sends its new units elsewhere (+0xac, a planet) to that planet.
void Starmap::draw_redirect_lines()
{
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0xb8226c))
        return;
    const int n = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    const uint32_t player = static_cast<uint32_t>(m.at<int32_t>(0x6d2c68));
    for (int p = 1; p <= n; p++) {
        const uint32_t P = planet(p);
        const uint8_t to = m.at<uint8_t>(P + 0xac);
        if (m.at<uint8_t>(P + 0x20) != player || to == 0)
            continue;
        const uint32_t T = planet(to);
        const float a[3] = {0, m.at<float>(P + 0x18), m.at<float>(P + 0x1c)};
        const float b[3] = {0, m.at<float>(T + 0x18), m.at<float>(T + 0x1c)};
        draw_line_3d(a, b, 0x40643287, 0.7f, 1);
    }
}

// 0x5a4000: unless g_Starmap_ZoomedInHide. The dash clock (0xb82258) moves every second
// call. Each fleet the player sees (as the fleet icons) and not +0x53 bits 2 and 6:
// when it is the player's (or the cheat's foreign-fleet switches allow, or it is the
// story's fleet 0x1f88) and it has an order (+0x40 > 0) and is not +0x52 bit 5, a line
// to its target (+0x42 kind 0: the point +0x44 / +0x48, 1: planet +0x44, 2: fleet
// +0x44), red (0x80ff0000) for an attack order (2), else 0x80464b5f. The current fleet
// on the fleet view, while g_UI_RefreshNeeded, also gets its waypoints (+0x50, then
// each waypoint's +8) as dashed lines. Then the set 6 count is cleared and the
// wormhole ends' fleets the player sees are marked (starmap_mark_seen_wormholes).
void Starmap::draw_fleet_paths()
{
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0xb8226c))
        return;
    if (++m.at<int32_t>(0xb8225c) % 2 == 0)
        m.at<int32_t>(0xb82258)++;
    path_dash_ = 0;
    const int count = m.at<int32_t>(0x993a58);
    const int player = m.at<int32_t>(0x6d2c68);
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
    const bool info = m.at<int32_t>(0x9a3000) != 0, info_all = m.at<int32_t>(0x9a3004) != 0; // g_Debug_ForeignFleetInfo(All)
    const auto foreign_ok = [&](uint8_t owner) {
        if (owner == player)
            return true;
        if (owner <= 8 && cheat && info)
            return true;
        return cheat && info_all;
    };
    for (int f = 1; f <= count; f++) {
        uint8_t* F = game_.fleet(f);
        if (F[0x15] == 0xff)
            continue;
        const bool seen = (F[0x19 + player] != 0 && (F[0x18] & 1) == 0) || (F[0x53] & 1) || m.at<int32_t>(0xba3400) != 0 || cheat;
        if (!seen || (F[0x53] & 0x44))
            continue;
        float start[4] = {0, field<float>(F, 0x30), field<float>(F, 0x34), 0};
        if ((foreign_ok(F[0x15]) || field<int16_t>(F, 0x16) == 0x1f88) && field<int16_t>(F, 0x40) > 0 && !(F[0x52] & 0x20)) {
            const int16_t kind = field<int16_t>(F, 0x42);
            if (kind == 0) {
                path_end_[0] = 0;
                path_end_[1] = field<float>(F, 0x44);
                path_end_[2] = field<float>(F, 0x48);
            }
            if (kind == 2) {
                uint8_t* T = game_.fleet(ftol(static_cast<double>(field<float>(F, 0x44))));
                path_end_[0] = 0;
                path_end_[1] = field<float>(T, 0x30);
                path_end_[2] = field<float>(T, 0x34);
            }
            if (kind == 1) {
                const uint32_t T = planet(ftol(static_cast<double>(field<float>(F, 0x44))));
                path_end_[0] = 0;
                path_end_[1] = m.at<float>(T + 0x18);
                path_end_[2] = m.at<float>(T + 0x1c);
            }
            const uint32_t colour = field<int16_t>(F, 0x40) != 2 ? 0x80464b5fu : 0x80ff0000u;
            draw_line_3d(start, path_end_, colour, 1.5f, 1);
        }
        if (f != m.at<int32_t>(0x990c24) || m.at<int32_t>(0x999f5c) != 2 || !m.at<uint8_t>(0xb80141))
            continue;
        if (!foreign_ok(F[0x15]))
            continue;
        int wp = field<int16_t>(F, 0x50);
        while (wp > 0 && static_cast<std::size_t>(wp) < game_.fleet_waypoints.size()) {
            for (int k = 0; k < 4; k++)
                start[k] = path_end_[k];
            uint8_t* W = game_.fleet_waypoints[static_cast<std::size_t>(wp)].data();
            path_end_[0] = 0;
            path_end_[1] = field<float>(W, 0);
            path_end_[2] = field<float>(W, 4);
            const int dash = (m.at<int32_t>(0xb82258) + path_dash_) % 15;
            draw_line_3d(start, path_end_, dash != 0 ? 0x80464b5fu : 0x808c96beu, 1.5f, 1);
            path_dash_--;
            wp = field<int16_t>(W, 8);
        }
    }
    m.at<int32_t>(0xaece10) = 0; // g_Starmap_Sprites6_Count
    starmap_mark_seen_wormholes(game_);
}

// Starmap_SyncWormholeSprites (0x5a2890): two points of set 7 per wormhole, at its
// ends (x 0, y and z from X1/Y1 and X2/Y2), size 0, coloured from the record's bytes
// +0xc..+0xe as RGB with alpha 0; the count is twice g_WormholeCount.
void Starmap::sync_wormhole_sprites()
{
    Memory& m = game_.mem;
    const int32_t n = m.at<int32_t>(0x990b14); // g_WormholeCount
    for (int32_t w = 1; w <= n; w++) {
        const uint32_t rec = 0x99c4a0 + static_cast<uint32_t>(w) * 0x1c;    // g_Wormhole_X1 ... (from 1)
        const uint32_t p = 0xad3f18 + static_cast<uint32_t>(w - 1) * 0x98; // g_Starmap_Sprites7Points
        const uint32_t colour = static_cast<uint32_t>(m.at<uint8_t>(rec + 0x18)) << 16 |
                                static_cast<uint32_t>(m.at<uint8_t>(rec + 0x19)) << 8 | m.at<uint8_t>(rec + 0x1a);
        m.at<int32_t>(p) = 0;
        m.at<uint32_t>(p + 4) = m.at<uint32_t>(rec);     // X1
        m.at<uint32_t>(p + 8) = m.at<uint32_t>(rec + 4); // Y1
        m.at<uint32_t>(p + 0xc) = colour;
        m.at<int32_t>(p + 0x14) = 0;
        m.at<int32_t>(p + 0x4c) = 0;
        m.at<uint32_t>(p + 0x50) = m.at<uint32_t>(rec + 0xc);  // X2
        m.at<uint32_t>(p + 0x54) = m.at<uint32_t>(rec + 0x10); // Y2
        m.at<uint32_t>(p + 0x58) = colour;
        m.at<int32_t>(p + 0x60) = 0;
    }
    set_points(m, kStarmapSprites + 7 * 0x38) = 0xad3f18; // g_Starmap_Sprites7
    set_count(m, kStarmapSprites + 7 * 0x38) = n * 2;
}

// Starmap_LoadOrbitBaseModels (0x59fee0): from vector\talalmanyok\ (textures from
// textures\talalmanyok\), for each of ten orbit slots ur_kurbazis, ur_urbazis and
// ur_nehezur, each its own load, at 0.04 under the world, in view space, turned
// (1.57075, 0, 0), hidden; then the folders back to the starmap's.
void Starmap::load_orbit_base_models()
{
    assets_.vector_folder = "vector\\talalmanyok\\";
    assets_.texture_folder = "textures\\talalmanyok\\";
    static const char* const kNames[3] = {"ur_kurbazis.xvb", "ur_urbazis.xvb", "ur_nehezur.xvb"};
    for (int slot = 0; slot < 10; slot++)
        for (int k = 0; k < 3; k++) {
            Handle& h = orbit_bases_[static_cast<std::size_t>(slot * 3 + k)];
            h = scene_.create_scaled(scene_.load_model(kNames[k]), scene_.world_model(), 0.04f);
            Scene::set_world(h, false);
            Scene::set_rotation(h, 1.57075f, 0, 0); // 0x3fc90e56
            Scene::set_hidden(h, true);
        }
    assets_.vector_folder = "vector\\starmap\\";
    assets_.texture_folder = "textures\\starmap\\";
}

// Starmap_UpdateOrbitModels (0x59fb00), from Starmap_UpdateSceneObjects: elements
// 0x65..0x6e get flag 0x40 (ShowUIElement) and all thirty models are hidden. In the
// planet view's close-up of one of the player's planets, each orbit unit i (of
// +0x114) shows its slot's model by the design's +0x48 - 0x4d (at most 2), with
// b = 2, or (600 - zoom) / 20 + 1 above zoom 580, and transparency b - 1 held to
// 0..1. Above zoom 580 the unit also gets element 0x65 + i: 80 x 80 at its screen
// point less 40, the design's name as the tooltip, then flag 0x40 cleared
// (HideUIElement). (A "<text 2/5> %d" line is formatted for nothing.) The model goes
// round at (sin a x b x 150 - 180, cos a x b x 150 - 75, -700), a = (slow clock / 4
// + i / count + (b - 1) / 10) x 6.283, and turns 0.01 about y.
void Starmap::update_orbit_models()
{
    Memory& m = game_.mem;
    for (int k = 0; k < 10; k++) {
        show_ui_element(game_, k + 0x65);
        for (int j = 0; j < 3; j++)
            Scene::set_hidden(orbit_bases_[static_cast<std::size_t>(k * 3 + j)], true);
    }
    const int p = m.at<int32_t>(0x982960); // g_CurrentPlanetID
    const uint32_t P = planet(p);
    if (m.at<int32_t>(0x999f5c) != 1 || !m.at<uint8_t>(0xad6b00) || m.at<uint8_t>(P + 0x20) != m.at<int32_t>(0x6d2c68))
        return;
    const int count = m.at<int32_t>(P + 0x114); // g_Planet_OrbitCount
    const float zoom = m.at<float>(0x992c6c);
    float b = 2.0f;
    const float countf = static_cast<float>(count);
    if (zoom > 580.0f)
        b = static_cast<float>((600.0f - zoom) / 20.0 + 1.0);
    float t = b - 1.0f;
    if (t > 1.0f)
        t = 1.0f;
    else if (t < 0.0f)
        t = 0.0f;
    const double tenth = static_cast<double>(t) / 10.0;
    for (int i = 0; i < count; i++) {
        const int owner = m.at<uint8_t>(planet(m.at<int32_t>(0x982960)) + 0x20);
        const int d = m.at<int16_t>(planet(m.at<int32_t>(0x982960)) + 0x100 + static_cast<uint32_t>(i) * 2);
        uint8_t* rec = const_cast<uint8_t*>(design(owner, d));
        int kind = field<int32_t>(rec, 0x48) - 0x4d;
        if (kind > 2)
            kind = 2;
        const int slot = kind + i * 3;
        if (slot < 0) // (the original would take the object before the table; no orbit design has +0x48 below 0x4d)
            continue;
        Handle h = orbit_bases_[static_cast<std::size_t>(slot)];
        Scene::set_transparency(h, t);
        Scene::set_hidden(h, false);
        if (zoom > 580.0f) {
            // GetObjectPosition_Fast, WorldToScreen, to 640 x 480
            const float f = scene_.focal / h->pos[2];
            float sx = -f * h->pos[0] + scene_.half_w;
            float sy = -f * h->pos[1] + scene_.half_h;
            sx = (sx * 639.0f) / static_cast<float>(scene_.dev().width() - 1);
            sy = (sy * 479.0f) / static_cast<float>(scene_.dev().height() - 1);
            create_ui_element(game_, i + 0x65, 0, static_cast<int>(sx - 40.0f), static_cast<int>(sy - 40.0f), 0x50, 0x50,
                              std::string(reinterpret_cast<const char*>(rec), strnlen(reinterpret_cast<const char*>(rec), 0x84)).c_str(), 0, 1);
            hide_ui_element(game_, i + 0x65);
        }
        const float fi = static_cast<float>(i) / countf;
        const long double base = static_cast<long double>(m.at<float>(0xb776a0)) / 4.0f + fi; // g_Starmap_SlowClock
        const double ay = static_cast<double>((base + static_cast<long double>(tenth)) * 6.283L);
        const float y = static_cast<float>(static_cast<long double>(std::cos(ay)) * b * 150.0L - 75.0L);
        const float x = static_cast<float>(static_cast<long double>(std::sin(ay)) * b * 150.0L - 180.0L);
        Scene::set_position(h, x, y, -700.0f);
        Scene::add_rotation(h, 0, 0.01f, 0);
    }
}

// Starmap_ObjectCallback (0x5a2400), drawn with the scene: while the story's triangle
// is active (and no space battle is coming in), its three corners wander about their
// map points (g_Story_TriangleX/Y, X1/Y1, X2/Y2) by sines and cosines of
// g_Starmap_ObjectCallbackClock, yellow (red with g_Story_TriangleRed) dimmed as the
// battle comes in, their alpha (198 - 25 sin(..) + 0xe7, its low byte) flickering;
// bermuda.bmp across it, additive. The clock then steps 1 + rand() % 3.
void Starmap::object_callback()
{
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0xba1398) || !(m.at<float>(0xb821f4) < 1.0f)) // g_Story_TriangleActive, g_SpaceBattle_EnterProgress
        return;
    const long double clock = m.at<int32_t>(0xb82254);
    const float gs = m.at<float>(0xb776a4);
    const auto corner = [&](TLVertex& v, long double tx, long double ty, long double flicker, float u, float vv) {
        const float px = static_cast<float>(tx), py = static_cast<float>(ty);
        const int bright = static_cast<int>((256.0L - static_cast<long double>(m.at<float>(0xb821f4)) * 256.0f) * 155.0f / 256.0f);
        const int alpha = static_cast<int>(198.0L - flicker * 25.0L);
        v.x = -m.at<float>(0xb47ce0) * gs;
        v.y = (px - m.at<float>(0xb47ce4)) * gs;
        v.z = (py - m.at<float>(0xb47ce8)) * gs;
        v.rhw = 0.5f;
        const uint32_t a = static_cast<uint32_t>(alpha + 0xe7) << 24;
        v.diffuse = m.at<int32_t>(0xba139c) != 0 ? (a | static_cast<uint32_t>(bright) << 16)
                                                 : (((static_cast<uint32_t>(bright) << 8 | static_cast<uint32_t>(bright)) << 8) | a);
        v.u = u;
        v.v = vv;
    };
    const auto S = [](long double a) { return static_cast<long double>(std::sin(static_cast<double>(a))); };
    const auto C = [](long double a) { return static_cast<long double>(std::cos(static_cast<double>(a))); };
    TLVertex v[3];
    corner(v[0], S(clock / 9.0L / 5.0L) * 2 + m.at<float>(0xba13a0), C(clock / 9.0L / 5.0L + 129.0L) * 3.0L + m.at<float>(0xba13ac),
           S(clock / 8.0L + 4.0L), 0, 0);
    corner(v[1], S(clock / 7.0L / 5.0L + 0.4L) * 2.2L + m.at<float>(0xba13a4), C(clock / 7.0L / 5.0L + 0.1L) * 3.4L + m.at<float>(0xba13b0),
           S(clock / 9.0L + 8.0L), 0, 1);
    corner(v[2], S(clock / 8.0L / 5.0L + 50.0L) * 1.2L + m.at<float>(0xba13a8), C(clock / 8.0L / 5.0L + 0.3L) * 2.4L + m.at<float>(0xba13b4),
           S(clock / 10.0L), 1, 1);
    m.at<int32_t>(0xb82254) = m.at<int32_t>(0xb82254) + 1 + game_.crt.rand() % 3;
    clip_and_draw_triangles(v, 3, 1, bermuda_);
}

void Starmap::clip_and_draw_triangles(const TLVertex* in, int n, int mode, TextureRecord* tex)
{
    scene_.clip_and_draw_triangles(in, n, mode, tex);
}

// DrawLine3D (0x5abda0). Mode 1 moves both points by the map origin and scale. The
// colour's RGB fades with g_Starmap_ZoomOutLevel (mode 1: times the level while it is
// below 1; mode 2: times 1 - level while it is above 0). Both ends to view space; when
// one is behind the near plane it is moved onto it (the second end's 2.0 step back
// is lost to the copy after it, as in the original), both are pulled 0.0001 nearer,
// and to the screen: a shaft (nyilszar.bmp) `width` to each side that stops 10 pixels
// short of b, and a head (nyilhegy.bmp) 2.5 widths to each side ending at b. Additive
// with the colour times its alpha (DrawTexturedTriangles_Blend mode 1), Z tested at
// 0.5, not written. Nothing when both ends are behind the camera.
void Starmap::draw_line_3d(const float a[3], const float b[3], uint32_t colour, float width, int mode)
{
    Memory& m = game_.mem;
    float p[3] = {a[0], a[1], a[2]}, q[3] = {b[0], b[1], b[2]};
    if (mode == 1) {
        const float sc = m.at<float>(0xb776a4);
        const float o[3] = {m.at<float>(0xb47ce0), m.at<float>(0xb47ce4), m.at<float>(0xb47ce8)};
        for (int k = 0; k < 3; k++) {
            p[k] = (p[k] - o[k]) * sc;
            q[k] = (q[k] - o[k]) * sc;
        }
    }
    float vp[3], vq[3];
    scene_.to_view(p, vp);
    scene_.to_view(q, vq);
    const float level = m.at<float>(0x70bcbc); // g_Starmap_ZoomOutLevel
    const auto fade = [&](float k) {
        const uint32_t r = static_cast<uint32_t>(ftol(static_cast<float>((colour >> 16) & 0xff) * k));
        const uint32_t al = static_cast<uint32_t>(ftol(static_cast<float>(colour >> 24)));
        const uint32_t g = static_cast<uint32_t>(ftol(static_cast<float>((colour >> 8) & 0xff) * k));
        const uint32_t bl = static_cast<uint32_t>(ftol(static_cast<float>(colour & 0xff) * k));
        colour = (((r | al << 8) << 8 | g) << 8) | bl;
    };
    if (mode == 2) {
        if (0.0f < level)
            fade(1.0f - level);
    } else if (mode == 1 && level < 1.0f)
        fade(level);
    if (!(vp[2] < 0.0f) && !(vq[2] < 0.0f))
        return;
    const float near = -(scene_.near_z * 1.05f); // g_NearClipPlane = -g_Render_NearClipDist
    const auto lerp = [&](const float* s, const float* e, float* out) { // Vertex_LerpToNearPlane
        const float t = (near - s[2]) / (e[2] - s[2]);
        out[0] = (e[0] - s[0]) * t + s[0];
        out[1] = (e[1] - s[1]) * t + s[1];
        out[2] = near;
    };
    float o[3];
    if (vp[2] <= 0.0f) {
        if (0.0f < vq[2]) {
            lerp(vp, vq, o);
            vq[0] = o[0], vq[1] = o[1], vq[2] = o[2]; // (the - 2.0 is overwritten)
        }
    } else {
        lerp(vp, vq, o);
        vp[0] = o[0], vp[1] = o[1], vp[2] = o[2] - 2.0f;
    }
    vp[2] = static_cast<float>(vp[2] - 0.0001);
    vq[2] = static_cast<float>(vq[2] - 0.0001);
    const auto screen = [&](const float* v, float& sx, float& sy) { // WorldToScreen
        const float f = scene_.focal / v[2];
        sx = -f * v[0] + scene_.half_w;
        sy = -f * v[1] + scene_.half_h;
    };
    float a2[2], b2[2];
    screen(vp, a2[0], a2[1]);
    screen(vq, b2[0], b2[1]);
    draw_arrow_2d(a2, b2, colour, width);
}

void Starmap::load_arrow_textures()
{
    // Starmap_LoadArrowTextures: the arrow's head and shaft, from the texture folder set
    arrow_head_ = assets_.load_texture("nyilhegy.bmp");
    arrow_shaft_ = assets_.load_texture("nyilszar.bmp");
}

void Starmap::draw_arrow_2d(const float a[2], const float b[2], uint32_t colour, float width)
{
    // DrawArrow2D (0x5ab9e0), and DrawLine3D's tail: a shaft and a head from a to b on
    // the screen, `width` wide, added to the screen
    const float x1 = a[0], y1 = a[1], x2 = b[0], y2 = b[1];
    const float dx = x2 - x1, dy = y2 - y1;
    const float len = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
    const float px = -((dy / len) * width), py = (dx / len) * width;
    const float fx = (dx / len) * 10.0f, fy = (dy / len) * 10.0f;
    // mode 1 of DrawTexturedTriangles_Blend: the colour times its alpha, alpha 255
    const uint32_t al = colour >> 24;
    const uint32_t c = 0xff000000u | ((((colour >> 16) & 0xff) * al >> 8) << 16) | ((((colour >> 8) & 0xff) * al >> 8) << 8) |
                       ((colour & 0xff) * al >> 8);
    const auto vert = [&](float x, float y, float u, float v) {
        TLVertex t;
        t.x = x;
        t.y = y;
        t.z = 0.5f;
        t.rhw = 0.5f;
        t.diffuse = c;
        t.u = u;
        t.v = v;
        return t;
    };
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = true;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = false;
    const TLVertex shaft[6] = {vert(x1 - px, y1 - py, 0, 0),           vert(x1 + px, y1 + py, 1, 0),
                               vert(x2 - px - fx, y2 - py - fy, 0, 1), vert(x2 - px - fx, y2 - py - fy, 0, 1),
                               vert(x2 + px - fx, y2 + py - fy, 1, 1), vert(x1 + px, y1 + py, 1, 0)};
    scene_.dev().draw(rs, arrow_shaft_ && arrow_shaft_->loaded ? &arrow_shaft_->tex : nullptr, shaft, 6);
    const TLVertex head[3] = {vert(x2, y2, 0.5f, 1), vert(x2 + px * 2.5f - fx, y2 + py * 2.5f - fy, 0, 0),
                              vert(x2 - px * 2.5f - fx, y2 - py * 2.5f - fy, 1, 0)};
    scene_.dev().draw(rs, arrow_head_ && arrow_head_->loaded ? &arrow_head_->tex : nullptr, head, 3);
}

// Starmap_Tick (0x5c7120) on the starmap (g_CurrentViewMode 2): the drifting clouds,
// the clocks, the panels, the build panel's close, InitGameVariables after a glide.
// Not ported: the wormholes' effects (Starmap_UpdateWormholeEffects: the effect
// list's emitters, swirls and glows; wormholes come only from the Kra'hen story 239)
// and the speech bubbles' sound.
void Starmap::tick()
{
    // Starmap_Tick (0x5c7120)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (I(0x99c008) != 2)
        return;
    I(0xb82248)++; // g_Starmap_GridSweepTimer
    // Starmap_DriftClouds, then Starmap_UpdateWormholeEffects (not ported), while
    // no switch is under way
    if (!B(0x990a61) && !B(0x96e40c)) // g_ViewSwitchPending, g_UI_AnimInProgress
        drift_clouds();
    // the speech queue's delays counted down every 10th tick (no sound yet)
    I(0xb822a0)++; // g_Starmap_SpeechTick
    if ((B(0xb821e8) && B(0xb821e6) && B(0xb821e4)) || (B(0x96f4f0) && (!B(0x99c580) || B(0xad2bb0)) && B(0xb821db)) || B(0xb800a1)) {
        prims_.set_update(kFleetPanels);
        F(0xad6b14) = static_cast<float>(static_cast<double>(F(0xad6b14)) + 0.01); // g_FleetPanel_CursorModelSpin
    }
    prims_.set_update(kStarmapPanels);
    F(0xb82218) += 0.006666667f; // g_Starmap_PlanetSpinClock
    F(0xb776a0) += 0.0002f;      // g_Starmap_SlowClock
    F(0xb821f8) += 1.0f;         // g_Starmap_AnimClock
    // the build panel shuts when the selection is not the player's planet
    const int player = I(0x6d2c68);
    if ((B(0x9965bc) || (B(0xb821d8) && B(0x70b730))) &&
        (I(0x999f5c) != 1 || (m.at<uint8_t>(planet(I(0x982960)) + 0x20) != player && !B(0x99c68c)))) {
        B(0xb821d8) = 1;
        B(0x70b730) = 0;
        I(0xb82244) = 0x11;
        B(0x9965bc) = 0;
        B(0x9903b4) = 1;
    }
    // the transfer shuts when a ground war starts on the planet
    if (B(0x96f4f0) && m.at<uint8_t>(planet(I(0x982960)) + 0x64) && I(0xb821da)) {
        if (B(0xb4a014)) {
            F(0xb7bb64) = F(0xb47cf0);
            F(0xaffde8) = F(0xb15e4c);
            F(0xb0d8cc) = F(0xb10510);
            B(0xb821e9) = 1;
            I(0xb0e25c) = 8;
            F(0xb47cf0) = F(0xb80b70);
            F(0xad4214) = F(0xb101e4);
            F(0xb80b5c) = F(0xad2bbc);
            B(0xb4a014) = 0;
            B(0x9903b4) = 1;
            // PlayClickSound(5)
        }
        transfer_close();
    }
    // the deferred InitGameVariables, once nothing moves
    if (B(0x9903b4) && !B(0x990a60) && !B(0xb821e9) && !B(0xb821d8) && !I(0xad3f10)) {
        init_game_variables(game_);
        B(0x9903b4) = 0;
    }
    // the radial menu opens or shuts over 50 ticks
    if (I(0xb82238) == 1) {
        F(0xb82224) += 1.0f;
        if (50.0f < F(0xb82224))
            F(0xb82224) = 50.0f;
    } else if (I(0xb82238) == 2) {
        F(0xb82224) -= 1.0f;
        if (F(0xb82224) < 0.0f)
            F(0xb82224) = 0.0f;
    }
    if (I(0xad3848) > 0) // g_Starmap_OrderMessageTimer
        I(0xad3848)--;
}

// Starmap_UpdateCameraKeys (0x5b87b0): zoom (numpad + / -, held or 20 ticks of = / -)
// by (640 - zoom) / 50 a tick within 2..580, rotation 0.02 a tick (arrows left /
// right, kept in 0..6.283), tilt 0.00628318 a tick (arrows up / down) within
// -1.560795..-0.2.
void Starmap::camera_keys()
{
    Memory& m = game_.mem;
    float& zoom = m.at<float>(0x992c6c);
    int32_t& in_ticks = m.at<int32_t>(0xb49fd8);
    uint8_t& out_ticks = m.at<uint8_t>(0xb7bba9);
    const auto clamp_zoom = [&] {
        if (zoom <= 580.0f) {
            if (zoom < 2.0f)
                zoom = 2.0f;
        } else
            zoom = 580.0f;
    };
    if (in_ticks != 0 || out_ticks != 0) {
        if (in_ticks != 0)
            zoom = ((640.0f - zoom) / 10.0f) / 5.0f + zoom;
        else
            zoom = zoom - ((640.0f - zoom) / 10.0f) / 5.0f;
        clamp_zoom();
        if (out_ticks != 0)
            out_ticks--;
        if (in_ticks != 0)
            in_ticks--;
    }
    if (m.at<uint8_t>(0xb4a01c)) { // g_Starmap_ZoomInHeld
        zoom = ((640.0f - zoom) / 10.0f) / 5.0f + zoom;
        clamp_zoom();
    } else if (m.at<uint8_t>(0xb768b0)) { // g_Starmap_ZoomOutHeld
        zoom = zoom - ((640.0f - zoom) / 10.0f) / 5.0f;
        clamp_zoom();
    }
    float& rotation = m.at<float>(0x990b00);
    const bool left = m.at<uint8_t>(0xb7bb5c) != 0, right = m.at<uint8_t>(0xb821c8) != 0;
    if (left || right) {
        if (left)
            rotation = rotation - 0.02f;
        else
            rotation = rotation + 0.02f;
        if (rotation < 0.0f)
            rotation = rotation + 6.283f;
        rotation = static_cast<float>(std::fmod(static_cast<double>(rotation), 6.283));
    }
    float& tilt = m.at<float>(0x993f00);
    const bool up = m.at<int32_t>(0xb7fd50) != 0, down = m.at<uint8_t>(0xad4211) != 0;
    if (!up && !down)
        return;
    if (up && !down)
        tilt = tilt - 0.00628318f;
    else
        tilt = tilt + 0.00628318f;
    if (-0.2f < tilt)
        tilt = -0.2f;
    if (tilt < -1.560795f)
        tilt = -1.560795f;
}

// Starmap_EdgeScroll (0x5b4b40): the mouse at the screen's edge (no button down) moves
// the camera, speed up to 30 (the second component normalized with the first's new
// value, as the original does), eased by 5 a tick; each axis tries smaller steps until
// the camera stays within -300..300.
void Starmap::edge_scroll()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(0x99c008) != 2 || m.at<uint8_t>(0xad6b00) || m.at<uint8_t>(0xb4a014) || m.at<uint8_t>(0x96e40c) ||
        m.at<uint8_t>(0x990a61))
        return;
    const int mx = m.at<int32_t>(0xa03b7c), my = m.at<int32_t>(0xa03b78);
    int vy = 0, vx = 0;
    if (!m.at<uint8_t>(0xa03b40)) { // g_Mouse_AnyButtonDown
        if ((mx < 1 || 0x27b < mx) && my < 0x47)
            vy = ((my * 3 - 0xd2) * 10) / 0x46;
        if ((mx < 1 || 0x27b < mx) && 0x199 < my)
            vy = ((my * 3 - 0x4ce) * 10) / 0x46;
        if ((my < 1 || 0x1d9 < my) && mx < 0x47)
            vx = ((mx * 3 - 0xd2) * 10) / 0x46;
        if ((my < 1 || 0x1d9 < my) && 0x239 < mx)
            vx = ((mx * 3 - 0x6ae) * 10) / 0x46;
        if (mx < 1)
            vx = -30;
        if (0x27b < mx)
            vx = 30;
        if (my < 1)
            vy = -30;
        if (0x1d9 < my)
            vy = 30;
    }
    const int yy = vy * vy;
    if (vx * vx + yy != 0)
        vx = ftol(static_cast<double>(vx * 30) / std::sqrt(static_cast<double>(static_cast<float>(vx) * static_cast<float>(vx) + static_cast<float>(yy))));
    if (vx * vx + yy != 0)
        vy = ftol(static_cast<double>(vy * 30) / std::sqrt(static_cast<double>(static_cast<float>(vx) * static_cast<float>(vx) + static_cast<float>(yy))));
    int32_t& ex = m.at<int32_t>(0xb82280);
    int32_t& ey = m.at<int32_t>(0xb82284);
    if (ex < vx)
        ex += 5;
    if (vx < ex)
        ex -= 5;
    if (ey < vy)
        ey += 5;
    if (vy < ey)
        ey -= 5;
    if (ex == 0 && ey == 0)
        return;
    float& cx = m.at<float>(0x990a5c);
    float& cy = m.at<float>(0x993a24);
    const float zoom = m.at<float>(0x992c6c), rot = m.at<float>(0x990b00);
    float ly = static_cast<float>(ey) / 5.0f;
    float lx = static_cast<float>(ex) / 5.0f;
    const auto inside = [&] { return cx <= 300.0f && -300.0f <= cx && cy <= 300.0f && -300.0f <= cy; };
    while (std::fabs(lx) > 0.0f) {
        const float sx = cx, sy = cy;
        const float a = static_cast<float>(std::cos(static_cast<double>(rot))) * lx;
        const float b = static_cast<float>(std::sin(static_cast<double>(rot)) * static_cast<double>(lx));
        cx = cx - static_cast<float>(((600.0f - zoom) * a) / 600.0f * 0.85);
        cy = cy - static_cast<float>(((600.0f - zoom) * b) / 600.0f * 0.85);
        if (inside())
            break;
        cx = sx;
        cy = sy;
        lx = static_cast<float>(static_cast<double>(lx) - std::fabs(static_cast<double>(lx)) / static_cast<double>(lx));
    }
    while (std::fabs(ly) > 0.0f) {
        const float sx = cx, sy = cy;
        const float a = static_cast<float>(-(std::sin(static_cast<double>(rot)) * static_cast<double>(ly)));
        const float b = static_cast<float>(std::cos(static_cast<double>(rot)) * static_cast<double>(ly));
        cx = cx - static_cast<float>(((600.0f - zoom) * a) / 600.0f * 0.85);
        cy = cy - static_cast<float>(((600.0f - zoom) * b) / 600.0f * 0.85);
        if (inside())
            return;
        cx = sx;
        cy = sy;
        ly = static_cast<float>(static_cast<double>(ly) - std::fabs(static_cast<double>(ly)) / static_cast<double>(ly));
    }
}

// Starmap_HandleInput (0x5b7c50)(key, character, down), Windows virtual-key codes:
// - the camera: numpad + (0x6b) / - (0x6d) zoom while held, arrows rotate (0x25,
//   0x27) and tilt (0x26, 0x28); the characters '=' and '-' zoom for 20 ticks. With
//   the fleet panel open the arrows move its cursor instead (2 a row).
// - the scenario editor's arrows move the current planet by 5;
// - Page Up / Page Down: the previous / next own planet (Shift: any known one) or
//   own fleet. The fleets wrap at g_MaxPlanets_Global, not the fleet count (a bug
//   kept; past the fleet table's end a slot counts as not the player's).
// - the cheat's Home (the current planet's production copied to every idle own
//   planet, command 0x1a) and End (the building slots emptied), and 'l' (+10000
//   people);
// - 'c': colonize the current planet (command 0x16).
void Starmap::key(int vk, int ch, bool down)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cursor = I(0xb821f0), scroll = I(0x9965b8);
    int selected = I(0xb821ec);
    bool panel_keys = false;
    if (!B(0xad6b00) && !B(0xb4a014)) {
        if (!B(0xb821e8)) {
            switch (vk) {
            case 0x6b:
                B(0xb4a01c) = down;
                I(0xb49fd8) = 0;
                break;
            case 0x6d:
                B(0xb768b0) = down;
                B(0xb7bba9) = 0;
                break;
            case 0x25: B(0xb7bb5c) = down; break;
            case 0x27: B(0xb821c8) = down; break;
            case 0x26: I(0xb7fd50) = down; break;
            case 0x28: B(0xad4211) = down; break;
            default: break;
            }
            if (ch == '=') {
                if (!B(0xb4a01c))
                    I(0xb49fd8) = down ? 20 : 0;
            } else if (ch == '-' && !B(0xb768b0))
                B(0xb7bba9) = down ? 20 : 0;
        } else
            panel_keys = true;
    } else if (B(0xb821e8))
        panel_keys = true;
    if (panel_keys && down) { // LAB_005b7d64: the fleet panel's cursor
        if (vk == 0x26)
            I(0xb821f0) -= 2;
        else if (vk == 0x28)
            I(0xb821f0) += 2;
        else if (vk == 0x25)
            I(0xb821f0) -= 1;
        else if (vk == 0x27)
            I(0xb821f0) += 1;
        if (I(0xb82214) <= I(0xb821f0))
            I(0xb821f0) = I(0xb82214) - 1;
        if (I(0xb821f0) < 0)
            I(0xb821f0) = 0;
        if (I(0xb821f0) < I(0x9965b8))
            I(0x9965b8) -= 2;
        if (I(0x9965b8) + 8 <= I(0xb821f0))
            I(0x9965b8) += 2;
        if (cursor != I(0xb821f0) || scroll != I(0x9965b8)) {
            // the cursor's group model is made again (the fleet panel's models: not
            // yet)
            selected = I(0xb821f0);
        }
    }
    I(0xb821ec) = selected; // g_FleetPanel_SelectedGroup
    int cur = I(0x982960);
    if (I(0x9a3054) != 0 && down) { // g_Debug_ScenarioEdit: the planet moved
        B(0xb7bb5c) = 0;
        B(0xb821c8) = 0;
        I(0xb7fd50) = 0;
        B(0xad4211) = 0;
        const uint32_t p = planet(cur);
        if (vk == 0x26)
            F(p + 0x1c) = F(p + 0x1c) - 5.0f;
        else if (vk == 0x28)
            F(p + 0x1c) = F(p + 0x1c) + 5.0f;
        else if (vk == 0x25)
            F(p + 0x18) = F(p + 0x18) + 5.0f;
        else if (vk == 0x27)
            F(p + 0x18) = F(p + 0x18) - 5.0f;
    }
    const bool shift = B(0x98fff4);
    int player = I(0x6d2c68);
    if (B(0xbca343)) // g_Tutorial_StarmapDisabled
        return;
    const int max_planets = I(0x6d2cf4);
    const auto lists_shut = [&] {
        return !B(0xb800a0) && !B(0xb49fe1) && !B(0xb80140) && !B(0xb7bb69) && !I(0xad3f10) && !B(0xb821e8) &&
               !B(0x96f4f0);
    };
    const auto own_fleet = [&](int f) {
        return f >= 0 && static_cast<std::size_t>(f) < game_.fleets.size() && game_.fleet(f)[0x15] == player;
    };
    // the camera's glide to the new planet (LAB_005b85f4)
    const auto planet_chosen = [&](int old) {
        if (B(0xad6b00)) {
            F(0xb80d7c) = F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4);
            F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4) = 0;
        }
        (void)old;
        I(0x999f5c) = 1;
        refresh_production_preview();
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        I(0xb80754) = 0;
        I(0xad5bc4) = 0;
        F(0xad4214) = F(0x990b00);
        const float y = m.at<float>(planet(I(0x982960)) + 0x1c);
        F(0xaffde8) = m.at<float>(planet(I(0x982960)) + 0x18);
        F(0xb0d8cc) = -y;
        F(0xb47cf0) = F(0x992c6c);
        F(0xb80b5c) = F(0x993f00);
        refresh_current_planet_ui(game_);
        cur = I(0x982960);
    };
    // the glide to the new fleet (LAB_005b8243)
    const auto fleet_chosen = [&] {
        uint8_t* C = game_.fleet(I(0x990c24));
        const float y = field<float>(C, 0x34);
        F(0xaffde8) = field<float>(C, 0x30);
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        I(0x999f5c) = 2;
        F(0xb47cf0) = F(0x992c6c);
        F(0xb0d8cc) = -y;
        F(0xad4214) = F(0x990b00);
        F(0xb80b5c) = F(0x993f00);
        refresh_current_planet_ui(game_);
        cur = I(0x982960);
    };
    const auto fleets_allowed = [&] {
        return I(0x999f5c) == 2 && lists_shut() && I(0x96e3c0 + static_cast<uint32_t>(player) * 4) >= 1 && down;
    };
    const auto planet_known = [&](int p) {
        return m.at<int16_t>(planet(p) + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || B(0x99c68c);
    };
    const bool planets_allowed = lists_shut() && (I(0x99c5d4 + static_cast<uint32_t>(player) * 4) > 0 || shift) && down;
    if (vk == 0x21) { // Page Up
        if (I(0x999f5c) == 1 && planets_allowed) {
            if (B(0xad6b00))
                F(0xad556c + static_cast<uint32_t>(cur) * 4) = F(0xb80d7c);
            I(0x992ccc) = 0; // g_SelectedUnit_Index
            int i = max_planets - 2 + cur;
            for (;;) {
                I(0x982960) = i % max_planets + 1;
                const int p = I(0x982960);
                if ((!shift && m.at<uint8_t>(planet(p) + 0x20) != player) || !planet_known(p))
                    i = max_planets - 2 + p;
                else
                    break;
            }
            planet_chosen(cur);
        } else if (I(0x999f5c) != 1 && fleets_allowed()) {
            do
                I(0x990c24) = (I(0x990c24) - 2 + max_planets) % max_planets + 1;
            while (!own_fleet(I(0x990c24)));
            fleet_chosen();
        }
    } else if (vk == 0x22) { // Page Down
        if (I(0x999f5c) == 1) {
            if (planets_allowed) {
                if (B(0xad6b00))
                    F(0xad556c + static_cast<uint32_t>(cur) * 4) = F(0xb80d7c);
                I(0x992ccc) = 0;
                for (;;) {
                    I(0x982960) = (max_planets + I(0x982960)) % max_planets + 1;
                    const int p = I(0x982960);
                    if (!shift && m.at<uint8_t>(planet(p) + 0x20) != player)
                        continue;
                    if (planet_known(p))
                        break;
                }
                planet_chosen(cur);
            }
        } else if (fleets_allowed()) {
            do
                I(0x990c24) = (I(0x990c24) + max_planets) % max_planets + 1;
            while (!own_fleet(I(0x990c24)));
            fleet_chosen();
        }
    }
    // LAB_005b827e: the cheat's keys
    player = I(0x6d2c68);
    if (B(0x99c68c)) {
        if (vk == 0x24 && down && m.at<uint8_t>(planet(cur) + 0x20) == player) {
            for (int p = 1; p <= max_planets; p++) {
                const uint32_t r = planet(p);
                if (m.at<uint8_t>(r + 0x20) == player && p != cur && m.at<int16_t>(r + 0x78) == 0 &&
                    m.at<int16_t>(r + 0x80) == 0) {
                    // the current planet's 0x40 bytes of production (+0x78), each queue's
                    // work set to its design's full work, the source planet's own
                    // redirect (the low byte of the last word) cleared when it is this one
                    std::vector<uint8_t> prod(0x40);
                    for (uint32_t k = 0; k < 0x40; k++)
                        prod[k] = m.at<uint8_t>(planet(cur) + 0x78 + k);
                    const auto design_work = [&](int16_t d) {
                        return field<int32_t>(design(player, d), 0x20);
                    };
                    int16_t d0, d1;
                    std::memcpy(&d0, &prod[0], 2);
                    std::memcpy(&d1, &prod[8], 2);
                    if (d0 > 0) {
                        const int32_t w = design_work(d0);
                        std::memcpy(&prod[0x28], &w, 4);
                    }
                    if (d1 > 0) {
                        const int32_t w = design_work(d1);
                        std::memcpy(&prod[0x2c], &w, 4);
                    }
                    if (prod[0x34] == p)
                        prod[0x34] = 0;
                    CommandArg planet_arg(p);
                    CommandArg prod_arg(0);
                    prod_arg.bytes = prod;
                    sync_multiplayer_state(game_, 0x1a, player, {planet_arg, prod_arg});
                    cur = I(0x982960);
                    player = I(0x6d2c68);
                }
            }
        }
        if (B(0x99c68c) && vk == 0x23) {
            if (!down)
                return;
            if (m.at<uint8_t>(planet(cur) + 0x20))
                B(0x99e2d0 + static_cast<uint32_t>(cur)) = 0; // g_Planet_BuildingSlotsUsed
        }
    }
    if (down) {
        if (ch == 'c' && I(0x999f5c) == 1 && m.at<uint8_t>(planet(cur) + 0x20) == 0 && !B(0xb15e48) &&
            I(0x99c434 + static_cast<uint32_t>(player) * 4) > 0 && !can_colonize_planet(game_, player, cur) &&
            !planet_has_info_tag(game_, I(0x982960), static_cast<int>(0xffffdf6c))) {
            sync_multiplayer_state(game_, 0x16, I(0x6d2c68), {I(0x982960), 1});
            B(0xb15e48) = 1;
            cur = I(0x982960);
        }
        if (ch == 'l' && I(0x999f5c) == 1 && m.at<uint8_t>(planet(cur) + 0x20) && B(0x99c68c))
            m.at<int32_t>(0x96f548 + static_cast<uint32_t>(cur) * 0x188) += 10000; // g_Planet_Population
    }
}

void Starmap::enter()
{
    Memory& m = game_.mem;
    // (from the space battle screen its objects are removed first: that screen is not
    // ported)
    if (m.at<int32_t>(0xb82264) == 0xb || m.at<uint8_t>(0xb8226e)) // g_Starmap_QueuedView, g_Starmap_OverlayFlag
        m.at<int32_t>(0xad2570) = m.at<int32_t>(0x96e328);          // g_SpaceBattle_ViewBefore = g_SetUpViewMode
    else
        m.at<int32_t>(0xad2570) = 2;
    m.at<int32_t>(0xb821e0) = 0; // g_NewFleetCreationCounter
    for (uint32_t i = 0; i < 8; i++)
        m.at<int32_t>(0xb49ff0 + i * 4) = -1; // g_TankInfo_RowModel
    m.at<uint8_t>(0xad6af8) = 0;   // g_TankInfo_ModelsActive
    m.at<int32_t>(0xb4a018) = -1;  // g_TankInfo_SelectedModel
    m.at<uint8_t>(0xb800a1) = 0;   // g_TankInfo_Open
    m.at<int32_t>(0xb80754) = 0;   // g_TankInfo_Scroll
    m.at<int32_t>(0xad5bc4) = 0;   // g_TankInfo_Selected
    m.at<uint8_t>(0xb768b0) = 0;   // g_Starmap_ZoomOutHeld
    m.at<uint8_t>(0xb4a01c) = 0;   // g_Starmap_ZoomInHeld
    m.at<uint8_t>(0xb7bba9) = 0;   // g_Starmap_ZoomOutTicks
    m.at<int32_t>(0xb49fd8) = 0;   // g_Starmap_ZoomInTicks
    m.at<int32_t>(0xb7fd50) = 0;   // g_Starmap_TiltUpKeyHeld
    m.at<uint8_t>(0xad4211) = 0;   // g_Starmap_TiltDownKeyHeld
    m.at<uint8_t>(0xb7bb5c) = 0;   // g_Starmap_RotateLeftHeld
    m.at<uint8_t>(0xb821c8) = 0;   // g_Starmap_RotateRightHeld
    // Tutorial_SignalEvent(0x1a): no tutorial is running in the port's games
    m.at<uint8_t>(0xb8226d) = 0;   // g_Starmap_InitCleared_Unused
    m.at<uint8_t>(0x9903b4) = 1;   // g_Game_InitializationComplete
    m.at<uint8_t>(0x990a60) = 1;   // g_Starmap_HoldDeferredInit
    // (the mouse is put back on the screen when outside 1..0x27b x 1..0x1d9: the
    // port's window has no such edge)
    // Music_PlayNextGameTrack(0, 0): no sound yet
    m.at<int32_t>(0xb80728) = 0;   // g_Starmap_OverlayObject
    m.at<int32_t>(0xb80730) = 0;   // g_Starmap_ProductionCallbackObject
    m.at<uint32_t>(0x99c694) = 0x70b450; // g_CurrentScreen_SpriteTable = g_StarmapUI_SpriteTable
    m.at<int32_t>(0x96df68) = 0xc; // g_Screen_EnterValue_Unused
    // UIImage_Load(0x1c..0x1f): the port loads UI images when first drawn
    set_click_mask(game_, assets_, 0x1f); // UI_SetClickMask(0x1f)
    const int sw = m.at<int32_t>(0x830794), sh = m.at<int32_t>(0x830790); // g_ScreenWidth / Height
    m.at<int32_t>(0x993a30) = 0; // g_Viewport_Left
    m.at<int32_t>(0x993a60) = 0; // g_Viewport_Top
    m.at<uint8_t>(0xb49fe0) = 0; // g_Starmap_ShipModelShown
    m.at<uint8_t>(0xb0e258) = 0; // g_Starmap_TankModelShown
    m.at<uint8_t>(0xad6b08) = 0; // g_Starmap_ShipModelCreate
    m.at<int32_t>(0x993a2c) = (sw * 0x27f - 0x27f) / 0x27f; // g_Viewport_Right
    m.at<uint8_t>(0xb7bba8) = 0; // g_Starmap_TankModelCreate
    m.at<uint8_t>(0xb7bb70) = 0; // g_Starmap_ShipModelRemove
    m.at<uint8_t>(0xad3e90) = 0; // g_Starmap_TankModelRemove
    m.at<int32_t>(0x993a5c) = (sh * 0x1df - 0x1df) / 0x1df; // g_Viewport_Bottom
    m.at<int32_t>(0x99c430) = 0; // g_Starmap_FleetOrder
    m.at<int32_t>(0x993f2c) = m.at<int32_t>(0x993a2c) + 1; // g_Viewport_Width
    m.at<int32_t>(0x993f10) = m.at<int32_t>(0x993a5c) + 1; // g_Viewport_Height
    m.at<uint32_t>(0xad9234) = 0x42c80000; // g_Starmap_TankModelSavedMatrix (100.0)
    m.at<uint32_t>(0xb101c0) = 0x42c80000; // g_Starmap_ShipModelSavedMatrix
    m.at<uint8_t>(0xad45c4) = 0; // g_Starmap_RedirectPicking
    m.at<uint8_t>(0x9965bc) = 0; // g_Starmap_BuildPanelOpen
    m.at<uint8_t>(0xb4a014) = 0; // g_Starmap_PanelCameraMoved
    m.at<int32_t>(0xb82244) = 0; // g_Starmap_BuildPanelFrame
    m.at<uint8_t>(0x96f4f0) = 0; // g_Transfer_Open
    m.at<uint8_t>(0xb821da) = 0; // g_Transfer_ModelsReady
    m.at<uint8_t>(0xb821dc) = 0; // g_Transfer_GroupsChanged
    m.at<uint8_t>(0xb821dd) = 0; // g_Transfer_Regroup
    m.at<uint8_t>(0xb821db) = 0; // g_Transfer_GroupsBuilt
    m.at<uint8_t>(0x98fffc) = 0; // g_StarmapPopup_DesignListOpen
    m.at<int32_t>(0x982d20) = 0; // g_Transfer_RowCount
    m.at<uint8_t>(0xb821e8) = 0; // g_FleetPanel_Open
    m.at<uint8_t>(0xb821e4) = 0; // g_FleetPanel_ModelsReady
    m.at<uint8_t>(0xb821e7) = 0; // g_FleetPanel_GroupsChanged
    m.at<uint8_t>(0xb821e5) = 0; // g_FleetPanel_Recount
    m.at<uint8_t>(0xb821e6) = 0; // g_FleetPanel_GroupsBuilt
    m.at<uint8_t>(0xb82261) = 0; // g_Starmap_TwinklePhase's second byte
    m.at<int32_t>(0xad9228) = 0; // g_Starmap_JoinFleetTarget
    m.at<uint8_t>(0xb15e48) = 0; // g_UI_ColonizationFleetActive
    m.at<uint8_t>(0xb7bb78) = 0; // g_UI_TerraformProjectActive
    m.at<uint8_t>(0xb47540) = 0; // g_Starmap_MenuOpen
    m.at<uint8_t>(0xb821d8) = 0; // g_Starmap_BuildPanelAnimating
    m.at<uint8_t>(0xad6b00) = 0; // g_Starmap_PlanetCloseUp
    m.at<uint8_t>(0xad3f10) = 0; // g_Starmap_CloseUpAnimating
    m.at<uint8_t>(0xb80141) = 1; // g_UI_RefreshNeeded
    init();                      // Starmap_Initialize3D
    for (uint32_t a : {0xb800a0u, 0xb49fe1u, 0xb80140u, 0xb7bb69u, 0xb7bb68u, 0xb01d38u, 0xad4210u})
        m.at<uint8_t>(a) = 0; // the tax, auto-build, priority, orbit unit, planet, fleet unit and tank stack lists
    init_game_variables(game_);
    m.at<uint8_t>(0x9903b4) = 0;  // g_Game_InitializationComplete
    m.at<uint8_t>(0x990a60) = 0;  // g_Starmap_HoldDeferredInit
    m.at<int32_t>(0x70b448) = -1; // g_Starmap_ProductionPressedPart
    m.at<int32_t>(0x6ea100) = 0x640; // g_Render_LodThreshold
    // Debug_ClearProfilerCounters, Starmap_LoadFleetFlagModel, the planet globe model
    // (bolygo1.xvb), InfoUI_LoadPlanetTextures and the tank models: not ported (their
    // panels are not)
    m.at<float>(0xb18578) = 1.0f; // g_Starmap_ZoomFade
    prims_.set_reset(0xb80158);   // UIPanelSet_Reset(g_FleetPanel_Panels)
    prims_.set_reset(kStarmapPanels);
    m.at<uint8_t>(0xb80758) = 0; // g_FleetPanel_CursorModelShown
    m.at<int32_t>(0xad6b14) = 0; // g_FleetPanel_CursorModelSpin
    m.at<int32_t>(0xb7bb7c) = 0; // g_Starmap_OverlayLineCount_Unused
    // the race's start speech (SOUNDS\START\fajNstart.WAV): no sound yet
}

void Starmap::enter2()
{
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0x6f; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0x1f; // g_UI_MaskResource
    const auto t = [&](int a, int b, int c) { return game_.text.get(a, b, c).c_str(); };
    create_ui_element(game_, 0x1, 0xf, 0x0, 0x14, 0x280, 0x1b8, t(2, 1, 1), 1, 1);
    create_ui_element(game_, 0x2, 0x10, 0x0, 0x14, 0x280, 0x1b8, t(2, 1, 2), 0, 1);
    create_ui_element(game_, 0x3, 0x11, 0x0, 0x14, 0x280, 0x1b8, t(2, 1, 3), 0, 1);
    create_ui_element(game_, 0x4, 0x12, 0x0, 0x14, 0x280, 0x1b8, t(2, 1, 4), 1, 1);
    create_ui_element(game_, 0x5, 0xb, 0xd4, 0x179, 0x28, 0x20, t(2, 1, 5), 0, 1);
    create_ui_element(game_, 0x6, 0xc, 0xd4, 0x179, 0x28, 0x20, t(2, 1, 6), 0, 1);
    create_ui_element(game_, 0x7, 0xd, 0x105, 0x16f, 0x76, 0x53, t(2, 1, 7), 0, 1);
    create_ui_element(game_, 0x8, 0x0, 0x0, 0x1a8, 0xa6, 0x38, t(2, 1, 8), 0, 1);
    create_ui_element(game_, 0x9, 0x0, 0x1bd, 0x17c, 0xa4, 0x3c, t(2, 1, 9), 0, 1);
    create_ui_element(game_, 0xa, 0x0, 0xae, 0x1b0, 0x2c, 0x2c, t(2, 1, 10), 1, 1);
    create_ui_element(game_, 0xb, 0x0, 0x1a6, 0x1b0, 0x2c, 0x2c, t(2, 1, 11), 1, 1);
    create_ui_element(game_, 0xc, 0x0, 0xfe, 0x25, 0x16, 0x25, t(2, 1, 12), 1, 1);
    create_ui_element(game_, 0xd, 0x0, 0x16b, 0x25, 0x16, 0x25, t(2, 1, 13), 1, 1);
    create_ui_element(game_, 0xe, 0x0, 0x99, 0xa4, 0x15, 0x18, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0xf, 0x0, 0x99, 0xee, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x10, 0x0, 0x99, 0x125, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x11, 0x0, 0x99, 0x15d, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x12, 0x0, 0x1d4, 0xa4, 0x15, 0x18, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x13, 0x0, 0x1d4, 0xee, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x14, 0x0, 0x1d4, 0x125, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x15, 0x0, 0x1d4, 0x15d, 0x15, 0x15, t(2, 1, 14), 1, 1);
    create_ui_element(game_, 0x16, 0x0, 0x1d5, 0x86, 0x13, 0xd, t(2, 1, 15), 1, 1);
    create_ui_element(game_, 0x17, 0x0, 0x1d5, 0xd0, 0x13, 0xe, t(2, 1, 15), 1, 1);
    create_ui_element(game_, 0x18, 0x0, 0x1d5, 0x107, 0x13, 0xe, t(2, 1, 15), 1, 1);
    create_ui_element(game_, 0x19, 0x0, 0x1d5, 0x13e, 0x13, 0xe, t(2, 1, 15), 1, 1);
    create_ui_element(game_, 0x1a, 0x0, 0x87, 0x84, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x1b, 0x0, 0x87, 0xcd, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x1c, 0x0, 0x87, 0x103, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x1d, 0x0, 0x87, 0x13a, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x1e, 0x0, 0x1c2, 0x84, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x1f, 0x0, 0x1c2, 0xcd, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x20, 0x0, 0x1c2, 0x103, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x21, 0x0, 0x1c2, 0x13a, 0x1c, 0x33, t(2, 1, 16), 0, 1);
    create_ui_element(game_, 0x22, 0x0, 0xa3, 0x84, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x23, 0x0, 0xa3, 0xcd, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x24, 0x0, 0xa3, 0x103, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x25, 0x0, 0xa3, 0x13a, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x26, 0x0, 0x1de, 0x84, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x27, 0x0, 0x1de, 0xcd, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x28, 0x0, 0x1de, 0x103, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x29, 0x0, 0x1de, 0x13a, 0x1c, 0x33, t(2, 1, 17), 0, 1);
    create_ui_element(game_, 0x2a, 0x0, 0xb, 0x7d, 0x78, 0x3c, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x2b, 0x0, 0xb, 0xce, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x2c, 0x0, 0xb, 0x105, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x2d, 0x0, 0xb, 0x13c, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x2e, 0x0, 0x1ff, 0x7d, 0x78, 0x3c, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x2f, 0x0, 0x1ff, 0xce, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x30, 0x0, 0x1ff, 0x105, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x31, 0x0, 0x1ff, 0x13c, 0x78, 0x32, t(2, 1, 18), 0, 1);
    create_ui_element(game_, 0x32, 0x0, 0x114, 0x20, 0x57, 0x2f, t(2, 1, 19), 0, 1);
    create_ui_element(game_, 0x33, 0x0, 0x0, 0x50, 0xc3, 0x124, "", 0, 0);
    create_ui_element(game_, 0x34, 0x0, 0x1bd, 0x50, 0xc3, 0x124, "", 0, 0);
    create_ui_element(game_, 0x35, 0x0, 0x0, 0x0, 0x280, 0x1e0, "", 0, 0);
    create_ui_element(game_, 0x36, 0x0, 0x0, 0x0, 0x280, 0x1e0, t(2, 1, 20), 1, 1);
    create_ui_element(game_, 0x43, 0x0, 0x1c, 0x3c, 0x7c, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x44, 0x0, 0x152, 0x3c, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x45, 0x0, 0x98, 0x3c, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x46, 0x0, 0x1e7, 0x3c, 0x79, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x47, 0x0, 0x1c, 0x82, 0x7c, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x48, 0x0, 0x152, 0x82, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x49, 0x0, 0x98, 0x82, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4a, 0x0, 0x1e7, 0x82, 0x79, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4b, 0x0, 0x1c, 0xc8, 0x7c, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4c, 0x0, 0x152, 0xc8, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4d, 0x0, 0x98, 0xc8, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4e, 0x0, 0x1e7, 0xc8, 0x79, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x4f, 0x0, 0x1c, 0x10e, 0x7c, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x50, 0x0, 0x152, 0x10e, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x51, 0x0, 0x98, 0x10e, 0x8b, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x52, 0x0, 0x1e7, 0x10e, 0x79, 0x46, t(2, 1, 21), 0, 1);
    create_ui_element(game_, 0x53, 0x0, 0x33, 0x65, 0x3d, 0x21, t(2, 1, 22), 1, 1);
    create_ui_element(game_, 0x54, 0x0, 0x33, 0x87, 0x3d, 0x21, t(2, 1, 23), 1, 1);
    create_ui_element(game_, 0x55, 0x0, 0x210, 0x65, 0x3d, 0x21, t(2, 1, 22), 1, 1);
    create_ui_element(game_, 0x56, 0x0, 0x210, 0x87, 0x3d, 0x21, t(2, 1, 23), 1, 1);
    create_ui_element(game_, 0x57, 0x0, 0x133, 0x1e, 0x1a, 0x149, t(2, 1, 24), 0, 1);
    create_ui_element(game_, 0x58, 0x0, 0x18, 0x18, 0x139, 0x153, "", 0, 0);
    create_ui_element(game_, 0x59, 0x0, 0x0, 0x0, 0x280, 0x1e0, "", 1, 0);
    create_ui_element(game_, 0x5a, 0x0, 0x190, 0x121, 0x64, 0x10, t(2, 1, 25), 0, 1);
    create_ui_element(game_, 0x5b, 0x0, 0x1fa, 0x121, 0x1e, 0x10, t(2, 1, 26), 1, 1);
    create_ui_element(game_, 0x5c, 0x0, 0x21e, 0x121, 0x14, 0x10, t(2, 1, 27), 1, 1);
    create_ui_element(game_, 0x5d, 0x0, 0x238, 0x121, 0x14, 0x10, t(2, 1, 28), 1, 1);
    create_ui_element(game_, 0x5e, 0x0, 0x190, 0x137, 0x64, 0x10, t(2, 1, 29), 0, 1);
    create_ui_element(game_, 0x5f, 0x0, 0x1fa, 0x137, 0x1e, 0x10, t(2, 1, 30), 1, 1);
    create_ui_element(game_, 0x60, 0x0, 0x190, 0x14d, 0x64, 0x10, t(2, 1, 31), 0, 1);
    create_ui_element(game_, 0x61, 0x0, 0x1fa, 0x14d, 0x1e, 0x10, t(2, 1, 32), 1, 1);
    create_ui_element(game_, 0x62, 0x0, 0x21e, 0x14d, 0x14, 0x10, t(2, 1, 33), 1, 1);
    create_ui_element(game_, 0x63, 0x0, 0x238, 0x14d, 0x14, 0x10, t(2, 1, 34), 1, 1);
    create_ui_element(game_, 0x64, 0x0, 0x140, 0x22, 0x12c, 0x144, "", 1, 0);
    create_ui_element(game_, 0x65, 0x0, 0x0, 0x28, 0x64, 0x14, "Space base 1", 0, 1);
    create_ui_element(game_, 0x66, 0x0, 0x0, 0x46, 0x64, 0x14, "Space base 2", 0, 1);
    create_ui_element(game_, 0x67, 0x0, 0x0, 0x64, 0x64, 0x14, "Space base 3", 0, 1);
    create_ui_element(game_, 0x68, 0x0, 0x0, 0x82, 0x64, 0x14, "Space base 4", 0, 1);
    create_ui_element(game_, 0x69, 0x0, 0x0, 0xa0, 0x64, 0x14, "Space base 5", 0, 1);
    create_ui_element(game_, 0x6a, 0x0, 0x0, 0xbe, 0x64, 0x14, "Space base 6", 0, 1);
    create_ui_element(game_, 0x6b, 0x0, 0x0, 0xdc, 0x64, 0x14, "Space base 7", 0, 1);
    create_ui_element(game_, 0x6c, 0x0, 0x0, 0xfa, 0x64, 0x14, "Space base 8", 0, 1);
    create_ui_element(game_, 0x6d, 0x0, 0x0, 0x118, 0x64, 0x14, "Space base 9", 0, 1);
    create_ui_element(game_, 0x6e, 0x0, 0x0, 0x136, 0x64, 0x14, "Space base 10", 0, 1);
    create_ui_element(game_, 0x6f, 0x0, 0x0, 0x0, 0x280, 0x1e0, "", 0, 0);

}

void Starmap::enter3()
{
    // StarmapUI_UpdateCommands (0x5b6b00): which of the starmap's elements are on this
    // frame, the radial menu's four commands, the panels' rows and the cursor's shape
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const auto str = [&](int n) { return game_.text.get(2, 1, n); };
    disable_ui_element_range(game_, 1, I(0xa03b84));
    if (B(0xbca343)) { // g_Tutorial_StarmapDisabled
        if (B(0xad6b00) || B(0xb4a014)) // g_Starmap_PlanetCloseUp, g_Starmap_PanelCameraMoved
            return;
        hide_ui_element_range(game_, 1, 7);
        return;
    }
    const int view = I(0x999f5c);   // g_Starmap_CurrentViewMode: 1 a planet, 2 a fleet
    const int fleet = I(0x990c24);  // g_Starmap_CurrentFleet
    const int cur_planet = I(0x982960);
    const uint32_t P = planet(cur_planet);
    // the own planet in a fleet's reach (20)
    int near_planet = 0;
    if (view == 2) {
        near_planet = find_nearest_planet_to_fleet(game_, fleet, 20.0f, true, true);
        if (near_planet > 0 && m.at<uint8_t>(planet(near_planet) + 0x20) != static_cast<uint8_t>(I(0x6d2c68)))
            near_planet = 0;
    }
    radar_update_empire_ranges(game_);
    I(0xb7fd58) = 0; // g_Starmap_MenuCommands (the radial menu's four slots)
    I(0xb7fd5c) = 0;
    I(0xb7fd60) = 0;
    I(0xb7fd64) = 0;
    B(0xb80d78) = 0; // g_Starmap_TransferButtonShown
    B(0xad2bb8) = 0; // g_Starmap_ProductionButtonShown
    I(0xad9228) = 0; // g_Starmap_JoinFleetTarget
    const auto own_fleet = [&] { return game_.fleet(I(0x990c24))[0x15] == static_cast<uint8_t>(I(0x6d2c68)); };
    // element 8's tooltip: what the selection is, and (single player) "  " + the
    // centring hint, cut at 50 characters
    // (the gotos come to: a fleet's line gets the hint when it is the player's, a
    // planet's when not in close-up; never in a network game)
    std::string tip;
    bool hint = false;
    if (view == 1) {
        tip = str(B(0xad6b00) ? 0x2a : 0x29);
        hint = !B(0xad6b00) && !B(0x99c582);
    }
    if (view == 2) {
        uint8_t* F = game_.fleet(fleet);
        if (B(0xb821e8)) // g_FleetPanel_Open
            tip = str(0x2b);
        else if (F[0x15] == static_cast<uint8_t>(I(0x6d2c68)))
            tip = str(B(0x96f4f0) ? 0x2c : (F[0x52] & 1) ? 0x2e : 0x2d); // g_Transfer_Open
        hint = own_fleet() && !B(0x99c582);
    }
    if (hint) {
        tip += "  " + str(0x2f);
        if (tip.size() > 50)
            tip.resize(50);
    }
    set_ui_element_text(game_, 8, tip.c_str());
    bool element9 = true;
    if (!B(0xad6b00)) {
        if (!B(0xb4a014))
            hide_ui_element_range(game_, 1, 7);
        if (!B(0xad6b00) && !B(0x9965bc) && !B(0x96f4f0) && !B(0xb821e8) && (!B(0xb821d8) || !B(0x70b730)) && !B(0xb800a1))
            element9 = false; // (build panel, transfer, fleet panel, its opening, tank info)
    }
    enable_ui_element(game_, 9, element9);
    const int player = I(0x6d2c68);
    if (view == 1) {
        if (m.at<uint8_t>(P + 0x20) == player || B(0x99c68c)) {
            B(0xad2bb8) = 1;
            const int f = find_nearest_fleet_to_planet(game_, cur_planet, 20.0f, true, false, false, true, 0);
            if (f > 0 && m.at<uint8_t>(P + 0x64) == 0) // g_Planet_GroundWarOn
                B(0xb80d78) = 1;
        }
    }
    if (view == 2) {
        uint8_t* F = game_.fleet(fleet);
        if (F[0x15] == player && near_planet > 0 && (F[0x52] & 1) == 0)
            B(0xb80d78) = 1;
    }
    if (B(0xb821d8) && B(0x70b730)) // the build panel opening
        set_ui_element_text(game_, 9, str(0x23).c_str());
    if (!B(0x9965bc)) {
        if (!B(0x96f4f0)) {
            if (!B(0xb821e8)) {
                if (!B(0xb800a1)) {
                    hide_ui_element(game_, 8);
                    int fl = fleet;
                    if (view == 1) {
                        I(0xb7fd5c) = 4;
                        const uint8_t owner = m.at<uint8_t>(P + 0x20);
                        if (owner == player)
                            I(0xb7fd64) = 9;
                        if (owner != player) {
                            const uint8_t terraform = B(0xb7bb78); // g_UI_TerraformProjectActive
                            if ((player != 7 || m.at<uint8_t>(P + 0xcb) != 0) && m.at<uint8_t>(P + 0xc4 + static_cast<uint32_t>(player)) < 1 &&
                                !terraform && m.at<uint8_t>(0x983da9 + static_cast<uint32_t>(player)) == 5)
                                I(0xb7fd58) = 5;
                            if (((player == 7 && m.at<uint8_t>(P + 0xcb) == 0) || m.at<uint8_t>(P + 0xc4 + static_cast<uint32_t>(player)) < 2) &&
                                !terraform && m.at<uint8_t>(0x983ebd + static_cast<uint32_t>(player)) == 5)
                                I(0xb7fd58) = 6;
                            if (owner != 0 && owner != player && owner <= 8 && I(0xba13dc) != 0) { // g_Story_GigabombReady
                                // Story_IsPlanetUnmapped (0x5d5af4): not in the story's planet map
                                int k = 1;
                                while (k <= I(0xba27e8) && m.at<uint8_t>(0xb84fbc + static_cast<uint32_t>(k) * 8) != cur_planet)
                                    k++;
                                if (k > I(0xba27e8))
                                    I(0xb7fd60) = 0x12;
                            }
                        }
                        if (owner == 0) {
                            if (!B(0xb15e48) && (I(0x99c434 + static_cast<uint32_t>(player) * 4) > 0 || I(0x990ab4 + static_cast<uint32_t>(player) * 4) > 0)) {
                                // (a colonizer already on its way, or tag -0x2094: none)
                                if (!can_colonize_planet(game_, player, cur_planet) && !planet_has_info_tag(game_, I(0x982960), -0x2094)) {
                                    if (I(0x99c434 + static_cast<uint32_t>(player) * 4) > 0) // colonizers
                                        I(0xb7fd64) = 8;
                                    if (I(0x990ab4 + static_cast<uint32_t>(player) * 4) > 0) // terraformers
                                        I(0xb7fd60) = 7;
                                }
                            }
                        } else if (owner == player) {
                            I(0xb7fd58) = 2;
                            I(0xb7fd60) = 3;
                        }
                        fl = I(0x990c24);
                    } else {
                        uint8_t* F = game_.fleet(fleet);
                        if (F[0x15] == player) {
                            if (field<int32_t>(F, 0x54) > 1)
                                I(0xb7fd58) = 0xd;
                            // the nearest other own fleet within 20 (|dx| + |dy|): join
                            int best = 0x14;
                            for (int f = 1; f <= I(0x993a58); f++) {
                                uint8_t* G = game_.fleet(f);
                                if (G[0x15] == player && (G[0x52] & 1) == 0 && fleet != f) {
                                    uint8_t* C = game_.fleet(I(0x990c24));
                                    const double dx = std::fabs(static_cast<double>(field<float>(game_.fleet(fleet), 0x30) - field<float>(G, 0x30)));
                                    const double dy = std::fabs(static_cast<double>(field<float>(C, 0x34) - field<float>(G, 0x34)));
                                    const int d = static_cast<int>(dy + dx);
                                    if (d < best) {
                                        I(0xad9228) = f;
                                        best = d;
                                    }
                                }
                            }
                            if (near_planet > 0)
                                I(0xb7fd60) = 1;
                            if (I(0xad9228) > 0)
                                I(0xb7fd5c) = 0xe;
                            if (game_.fleet(fleet)[0x53] & 0x20)
                                I(0xb7fd60) = 0x11;
                        } else if (I(0xba13c8) != 0 && F[0x15] == 9 && field<int16_t>(F, 0x16) >= 10000 && field<int16_t>(F, 0x16) < 11000) {
                            // the virus fleet in the player's radar over its infected target
                            const int target = static_cast<int>(field<float>(F, 0x44));
                            const int radar = radar_update_empire_ranges(game_);
                            uint8_t* C = game_.fleet(I(0x990c24));
                            const uint32_t T = planet(target);
                            if (field<int16_t>(C, 0x40) == 1 && field<int16_t>(C, 0x42) == 1 && m.at<int16_t>(T + 0xb8) > 0) {
                                const float dx = field<float>(C, 0x30) - m.at<float>(T + 0x18);
                                const float dy = field<float>(C, 0x34) - m.at<float>(T + 0x1c);
                                const float r = m.at<float>(0x6d3ad8 + static_cast<uint32_t>(radar) * 4); // g_RadarLevel_Range
                                if (dx * dx + dy * dy < r * r)
                                    I(0xb7fd58) = 0x10;
                            }
                        }
                        // a fleet in a battle: no splitting, joining or landing
                        if (game_.fleet(I(0x990c24))[0x52] & 1) {
                            if (I(0xb7fd58) == 0xd)
                                I(0xb7fd58) = 0;
                            if (I(0xb7fd5c) == 0xe)
                                I(0xb7fd5c) = 0;
                            if (I(0xb7fd60) == 1)
                                I(0xb7fd60) = 0;
                        }
                        fl = I(0x990c24);
                    }
                    // a redirect being picked blinks its command; an order of a fleet not
                    // the player's is dropped
                    if (view == 1) {
                        if (I(0xad45c4) > 0) { // g_Starmap_RedirectPicking
                            if (m.at<uint8_t>(P + 0x20) == player) {
                                if (B(0x99c55c))
                                    I(0xb7fd5c) = 3;
                            } else
                                I(0xad45c4) = 0;
                        }
                    } else if (I(0x99c430) > 0 && game_.fleet(fl)[0x15] != player) // g_Starmap_FleetOrder
                        I(0x99c430) = 0;
                    enable_ui_element(game_, 0x35, !B(0xad6b00));
                    if (B(0xad6b00)) {
                        // the close-up: the orbit's units listed (elements 0x65..)
                        if (m.at<uint8_t>(planet(I(0x982960)) + 0x20) == player)
                            hide_ui_element_range(game_, 0x5a, 99);
                        hide_ui_element(game_, 0x64);
                        hide_ui_element(game_, 0x6f);
                        set_ui_element_text(game_, 9, str(0x28).c_str());
                        const uint32_t Q = planet(I(0x982960));
                        const int orbit = m.at<int32_t>(Q + 0x114); // g_Planet_OrbitCount
                        hide_ui_element_range(game_, 0x65, orbit + 100);
                        for (int i = 1; i <= m.at<int32_t>(planet(I(0x982960)) + 0x114); i++) {
                            const int unit = m.at<int16_t>(planet(I(0x982960)) + 0xfe + static_cast<uint32_t>(i) * 2);
                            set_ui_element_text(game_, i + 100, design_name(player, unit).c_str());
                        }
                    }
                } else {
                    // the tank info panel: its rows
                    hide_ui_element(game_, 8);
                    int rows = I(0xb80094) - I(0xb80754);
                    if (rows >= 9)
                        rows = 8;
                    else if (rows < 0)
                        rows = 0;
                    hide_ui_element_range(game_, 0x43, rows * 2 + 0x42);
                    for (int i = 1; i < 0x10; i += 2)
                        show_ui_element(game_, i + 0x43);
                    hide_ui_element_range(game_, 0x57, 0x59);
                    update_ui_element_position(game_, 0x58, 0x18, 0x18, 0x139, 0x153);
                    set_ui_element_text(game_, 9, str(0x28).c_str());
                    for (int i = 0; i < 0x10; i++)
                        set_ui_element_text(game_, i + 0x43, str(0x27).c_str());
                }
            } else {
                // the fleet panel: its groups
                hide_ui_element(game_, 8);
                int rows = I(0xb82214);
                if (rows > 8)
                    rows = 8;
                hide_ui_element_range(game_, 0x43, rows * 2 + 0x42);
                for (int i = 1; i < 0x10; i += 2)
                    show_ui_element(game_, i + 0x43);
                hide_ui_element_range(game_, 0x57, 0x59);
                update_ui_element_position(game_, 0x58, 0x18, 0x18, 0x139, 0x153);
                set_ui_element_text(game_, 9, str(0x26).c_str());
                for (int i = 0; i < 0x10; i++)
                    set_ui_element_text(game_, i + 0x43, str(0x27).c_str());
            }
        } else {
            // the transfer panel
            hide_ui_element(game_, 8);
            int rows = I(0x982d20);
            if (rows > 8)
                rows = 8;
            hide_ui_element_range(game_, 0x43, rows * 2 + 0x42);
            hide_ui_element_range(game_, 0x57, 0x59);
            update_ui_element_position(game_, 0x58, 0x18, 0x18, 0x250, 0x153);
            set_ui_element_text(game_, 9, str(0x24).c_str());
            for (int i = 0; i < 0x10; i++)
                set_ui_element_text(game_, i + 0x43, str(0x25).c_str());
        }
    } else {
        // the build panel: the production slots in use
        hide_ui_element(game_, 8);
        hide_ui_element_range(game_, 0xc, 0x36);
        for (int e = 0x1a; e - 0x1a <= 3; e++)
            if (m.at<int16_t>(0x96f564 + static_cast<uint32_t>(I(0x982960)) * 0x188 + static_cast<uint32_t>(e) * 2) == 0) {
                show_ui_element(game_, e - 0xc);
                show_ui_element(game_, e);
                show_ui_element(game_, e + 8);
            }
        for (int e = 0x1e; e - 0x1e <= 3; e++)
            if (m.at<int16_t>(0x96f564 + static_cast<uint32_t>(I(0x982960)) * 0x188 + static_cast<uint32_t>(e) * 2) == 0) {
                show_ui_element(game_, e - 0xc);
                show_ui_element(game_, e);
                show_ui_element(game_, e + 8);
                show_ui_element(game_, e - 8);
            }
        set_ui_element_text(game_, 9, str(0x23).c_str());
    }
    if (B(0xb80d78))
        hide_ui_element(game_, 0xa);
    if (B(0xad2bb8))
        hide_ui_element(game_, 0xb);
    // the cursor over the map (element 0x35): 5 over an object, 6 (Alt: 2) for an
    // attack, 2 for a move; picking a redirect target 6, 7 over an own planet
    if (I(0x990394) == 0x35) {
        const float mx = static_cast<float>(I(0x6e175c)), my = static_cast<float>(I(0x6e1760));
        int kind = 0;
        int obj;
        if (!B(0x9965bc))
            obj = pick_object_at(mx, my, 1.0f, I(0x999f5c) != 2 ? -I(0x982960) : I(0x990c24), &kind, false, false);
        else
            obj = pick_own_planet(mx, my, 1.0f, &kind);
        const int v = I(0x999f5c);
        bool done = false;
        if (kind < 1) {
            if (v == 2) {
                if (game_.fleet(I(0x990c24))[0x15] == player)
                    I(0xa08920) = 2;
                done = true;
            }
        } else {
            I(0xa08920) = 5;
            if (v == 2) {
                uint8_t* C = game_.fleet(I(0x990c24));
                done = true;
                if (C[0x15] == player) {
                    bool attack = false;
                    if (kind == 2)
                        attack = game_.fleet(obj)[0x15] != player;
                    else if (kind == 1 && m.at<uint8_t>(planet(obj) + 0x20) != player) {
                        if (m.at<uint8_t>(planet(obj) + 0x20) == 0 || field<int32_t>(C, 0x5c) == 0)
                            I(0xa08920) = 2;
                        else
                            attack = true;
                    }
                    if (attack)
                        I(0xa08920) = B(0x982d2d) ? 2 : 6;
                }
            }
        }
        if (!done && v == 1 && I(0xad45c4) > 0) {
            I(0xa08920) = 6;
            if (kind == 1 && m.at<uint8_t>(planet(obj) + 0x20) == player)
                I(0xa08920) = 7;
        }
    }
    if (B(0xbc8198)) // g_TutorialWaitClickFlag
        disable_ui_element_range(game_, 0x5a, 99);
}

// Starmap_PickOwnPlanet (0x5a55e0)(x, y, scale, &kind): the player's known planet
// nearest the screen point within max(225, (zoom / 20)^2 x scale^2) squared; kind 1
// when found, else 0 and 0.
int Starmap::pick_own_planet(float x, float y, float scale, int* kind)
{
    Memory& m = game_.mem;
    const float zoom = m.at<float>(0x992c6c);
    const float s2 = (zoom / 20.0f) * (zoom / 20.0f) * scale * scale;
    float best = 225.0f;
    if (225.0f < s2)
        best = s2;
    const int player = m.at<int32_t>(0x6d2c68);
    int found = -1;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
        const uint32_t Q = planet(p);
        if (m.at<uint8_t>(Q + 0x20) != player)
            continue;
        if (!(m.at<int16_t>(Q + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || m.at<uint8_t>(0x99c68c)))
            continue;
        float sx, sy;
        map_to_screen(m.at<float>(Q + 0x18), m.at<float>(Q + 0x1c), sx, sy);
        const float d = (y - sy) * (y - sy) + (x - sx) * (x - sx);
        if (d < best) {
            found = p;
            best = d;
        }
    }
    if (found != -1) {
        *kind = 1;
        return found;
    }
    *kind = 0;
    return 0;
}

// SpaceBattle_ScaleScene (0x58ccf0)(f)'s starmap part: the galaxy core's scale and
// place, the planets' and their clouds' scales, and the points of the starmap's
// sprite sets (Sprites0..10 and PlanetSprites0..7: place, +0x10 and the size +0x14)
// times f.
void Starmap::battle_scale(float f)
{
    Memory& m = game_.mem;
    Scene::multiply_scale(core_, f, f, f);
    if (core_)
        for (float& c : core_->pos)
            c *= f;
    const int n = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    for (int i = 0; i < n && i < static_cast<int>(planets_.size()); i++) {
        Scene::multiply_scale(planets_[static_cast<std::size_t>(i)], f, f, f);
        Scene::multiply_scale(clouds_[static_cast<std::size_t>(i)], f, f, f);
        Scene::multiply_scale(clouds2_[static_cast<std::size_t>(i)], f, f, f);
    }
    const auto sets = [&](uint32_t from, uint32_t to) {
        for (uint32_t rec = from; rec + 0x10 < to; rec += 0x38) {
            const int count = set_count(m, rec);
            uint32_t p = set_points(m, rec);
            for (int k = 0; k < count; k++, p += 0x4c)
                for (uint32_t a : {0u, 4u, 8u, 0x14u, 0x10u})
                    m.at<float>(p + a) = f * m.at<float>(p + a);
        }
    };
    sets(kStarmapSprites, 0xaecf28);
    sets(kPlanetSprites, 0xb80d48);
}

// SpaceBattle_ShiftScene (0x58d4b0)(d)'s starmap part: the starmap's sprite points
// and the galaxy core moved by -d (the wormholes' swirl and glow lists are not ported).
void Starmap::battle_shift(const float d[3])
{
    Memory& m = game_.mem;
    const auto sets = [&](uint32_t from, uint32_t to) {
        for (uint32_t rec = from; rec + 0x10 < to; rec += 0x38) {
            const int count = set_count(m, rec);
            uint32_t p = set_points(m, rec);
            for (int k = 0; k < count; k++, p += 0x4c)
                for (uint32_t a = 0; a < 3; a++)
                    m.at<float>(p + a * 4) = m.at<float>(p + a * 4) - d[a];
        }
    };
    sets(kStarmapSprites, 0xaecf28);
    sets(kPlanetSprites, 0xb80d48);
    if (core_)
        for (int a = 0; a < 3; a++)
            core_->pos[a] -= d[a] / 1024.0f;
}

// SpaceBattle_UpdateStarmapScene (0x582720): g_Starmap_GridSweepStep on, the radar
// outline, g_Starmap_ZoomOutLevel = log(zoom / g_Starmap_GlobalScale) / 3 + 0.4 within
// 0..1 (at 0 the particle and selection objects hidden, g_Starmap_ZoomedInHide), then
// Starmap_Update3D, Starmap_TwinkleStars, Starmap_PulsePlanetSprites. Not ported: the
// selection ring's 40 points (set 3), the globe and flag, the pad lights and the overlay
// fade.
void Starmap::battle_update_scene(float zoom)
{
    Memory& m = game_.mem;
    m.at<float>(0xb821fc) = m.at<float>(0xb821fc) + 1.0f; // g_Starmap_GridSweepStep
    radar_build_outline();
    float level = static_cast<float>(std::log(static_cast<double>(zoom / m.at<float>(0xb776a4))) / 3.0 + 0.4);
    if (level > 1.0f)
        level = 1.0f;
    else if (level < 0.0f)
        level = 0.0f;
    m.at<float>(0x70bcbc) = level;
    m.at<uint8_t>(0xb8226c) = level == 0.0f;
    if (particles_)
        particles_->hidden = level == 0.0f;
    if (selection_)
        selection_->hidden = level == 0.0f;
    update_3d();
    twinkle_stars();
    pulse_planet_sprites();
}

void Starmap::leave()
{
    Memory& m = game_.mem;
    for (uint32_t a : {0xb800a0u, 0xb49fe1u, 0xb80140u, 0xb7bb69u, 0xb7bb68u, 0xb01d38u, 0xad4210u, 0x98fffcu})
        m.at<uint8_t>(a) = 0; // every list closed
    m.at<int32_t>(0xb4a010) = -1; // g_Starmap_WormholeTexture (set 8 times over)
    m.at<uint8_t>(0xad6af8) = 0;  // g_TankInfo_ModelsActive
    m.at<int32_t>(0xb4a018) = -1; // g_TankInfo_SelectedModel
    // the planet close-up's zoom back out, and the rest: not ported (the close-up
    // cannot be opened yet)
    // Starmap_Exit (0x5adf40)'s pictures for the next screen: for the options, the
    // messages or the help, the map as it is (g_Starmap_DrawingForCapture) into UI
    // image 0x35; for any screen but the colony, the map with the transition's parts
    // hidden (g_UI_TransitionActive) into 0x34 (the research screen's background)
    const int view = m.at<int32_t>(0x99c008);
    if (view == 0xd || view == 10 || view == 1) {
        m.at<uint8_t>(0xad2bb0) = 1;
        m.at<uint8_t>(0x99c580) = 0;
        draw();
        assets_.capture_screen_to_image(2);
    }
    if (view != 0xb) {
        m.at<uint8_t>(0xad2bb0) = 0;
        m.at<uint8_t>(0x99c580) = 1;
        draw();
        assets_.capture_screen_to_image(1);
    }
    m.at<uint8_t>(0xad2bb0) = 0;
    m.at<uint8_t>(0x99c580) = 0;
}

// Starmap_PickObjectAt (0x5a4a40)(x, y, scale, current, &kind, skip_current, enemies):
// the fleets and known planets within max(zoom / 20, 15)^2 x scale^2 (squared, in
// 640x480 units) of (x, y), at most 10, ranked by key (fleets: (own x 10,000 + +0x54)
// x 10,000 + number; planets 1); the planets measured at their map point (not where
// their orbit has them). With a current object (fleet > 0, planet < 0) near enough,
// the next lower key is taken, so clicking again cycles; else the first candidate
// within 1.1 x the nearest distance in rank order. kind: 1 planet, 2 fleet.
int Starmap::pick_object_at(float x, float y, float scale, int current, int* kind, bool skip_current, bool enemies)
{
    Memory& m = game_.mem;
    const float zoom = m.at<float>(0x992c6c);
    float r2 = (zoom / 20.0f) * (zoom / 20.0f);
    if (r2 <= 225.0f)
        r2 = 225.0f;
    const float limit = r2 * scale * scale;
    float nearest = limit;
    int n = 0;
    int type[12] = {}, id[12] = {}, key[12] = {};
    const int player = m.at<int32_t>(0x6d2c68);
    const bool seer = m.at<int32_t>(0xba3400) != 0, cheat = m.at<uint8_t>(0x99c68c) != 0;
    const int count = m.at<int32_t>(0x993a58);
    const auto dist = [&](float px, float py) {
        float sx, sy;
        map_to_screen(px, py, sx, sy);
        return (y - sy) * (y - sy) + (x - sx) * (x - sx);
    };
    for (int f = 1; f <= count; f++) {
        uint8_t* F = game_.fleet(f);
        const uint8_t o = F[0x15];
        if (o == 0xff || (skip_current && m.at<int32_t>(0x990c24) == f) || (enemies && (o == player || (F[0x53] & 2))))
            continue;
        if (!((F[player + 0x19] != 0 && (F[0x18] & 1) == 0) || (F[0x53] & 1) || seer || cheat))
            continue;
        const float d = dist(field<float>(F, 0x30), field<float>(F, 0x34));
        if (d < nearest)
            nearest = d;
        if (d < limit && n < 10) {
            n++;
            type[n] = 2;
            id[n] = f;
            key[n] = ((o == player ? 10000 : 0) + field<int32_t>(F, 0x54)) * 10000 + f;
        }
    }
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    for (int p = 1; p <= max_planets; p++) {
        const uint32_t P = planet(p);
        const uint8_t o = m.at<uint8_t>(P + 0x20);
        if (enemies && !(o != player && o != 0 && m.at<uint8_t>(P + 0x20 + 0x9c) == 0))
            continue;
        if (!(m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || cheat))
            continue;
        const float d = dist(m.at<float>(P + 0x18), m.at<float>(P + 0x1c));
        if (d < nearest)
            nearest = d;
        if (d < limit && n < 10) {
            n++;
            type[n] = 1;
            id[n] = p;
            key[n] = 1;
        }
    }
    // sort by key, highest first
    for (int a = 1; a <= n; a++)
        for (int b = a; b <= n; b++)
            if (key[a] < key[b]) {
                std::swap(type[a], type[b]);
                std::swap(id[a], id[b]);
                std::swap(key[a], key[b]);
            }
    int cur_key = 900000000;
    if (current < 0)
        cur_key = 1;
    if (current > 0) {
        uint8_t* F = game_.fleet(current);
        cur_key = ((F[0x15] == player ? 10000 : 0) + field<int32_t>(F, 0x54)) * 10000 + current;
    }
    float cur_d = 0;
    if (current < 0) {
        const uint32_t P = planet(-current);
        cur_d = dist(m.at<float>(P + 0x18), m.at<float>(P + 0x1c));
    }
    if (current > 0) {
        uint8_t* F = game_.fleet(current);
        cur_d = dist(field<float>(F, 0x30), field<float>(F, 0x34));
    }
    if (limit < cur_d)
        cur_key = 900000000;
    int chosen = 0, best = 0;
    for (int a = 1; a <= n; a++)
        if (key[a] < cur_key && best < key[a]) {
            best = key[a];
            chosen = a;
        }
    if (chosen == 0) {
        int top = 0;
        for (int a = 1; a <= n; a++)
            if (top < key[a]) {
                float d;
                if (type[a] == 1) {
                    const uint32_t P = planet(id[a]);
                    d = dist(m.at<float>(P + 0x18), m.at<float>(P + 0x1c));
                } else {
                    uint8_t* F = game_.fleet(id[a]);
                    d = dist(field<float>(F, 0x30), field<float>(F, 0x34));
                }
                if (d < nearest * 1.1f) {
                    top = key[a];
                    chosen = a;
                }
            }
    }
    if (chosen) {
        *kind = type[chosen];
        return id[chosen];
    }
    *kind = 0;
    return 0;
}

} // namespace ig2::ui
