#include "ui/uibox.h"

#include "core/game.h"
#include "ui/device.h"

#include <cmath>
#include <cstdlib>
#include <vector>

namespace ig2::ui {

namespace {

int ftol(long double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// one entry of DrawRotoSprite's list (the "UpdatePhysics" 0x49daf0 helper writes it):
// two corners, each with its colour
struct RotoRect {
    int x1, y1;
    uint32_t c1;
    int x2, y2;
    uint32_t c2;
};

// 0x49daf0: the corners truncated to integers
void add_rect(std::vector<RotoRect>& out, float x1, float y1, uint32_t c1, float x2, float y2, uint32_t c2)
{
    out.push_back({ftol(x1), ftol(y1), c1, ftol(x2), ftol(y2), c2});
}

// DrawRotoSprite (0x4fdce0)(list, no texture, count, Z off, additive): each entry a
// rectangle between its corners, the second corner's x side in the first colour and
// the first corner's x side in the second; unculled, Z neither tested nor written;
// additive, each colour times 255 less its alpha / 256, alpha 255.
void draw_roto_sprite(Device& dev, const std::vector<RotoRect>& rects)
{
    std::vector<TLVertex> v;
    v.reserve(rects.size() * 6);
    const auto add = [](uint32_t c) {
        const uint32_t k = 0xff - (c >> 24);
        return 0xff000000u | ((((c >> 16) & 0xff) * k >> 8) << 16) | ((((c >> 8) & 0xff) * k >> 8) << 8) | ((c & 0xff) * k >> 8);
    };
    for (const RotoRect& r : rects) {
        TLVertex q[4];
        const auto set = [](TLVertex& t, int x, int y, uint32_t c, float vv) {
            t.x = static_cast<float>(x);
            t.y = static_cast<float>(y);
            t.z = 0.5f;
            t.rhw = 0.5f;
            t.diffuse = c;
            t.u = 0;
            t.v = vv;
        };
        set(q[0], r.x2, r.y1, add(r.c1), 0);
        set(q[1], r.x2, r.y2, add(r.c1), 1);
        set(q[2], r.x1, r.y1, add(r.c2), 0);
        set(q[3], r.x1, r.y2, add(r.c2), 1);
        for (int i : {0, 1, 2, 1, 2, 3})
            v.push_back(q[i]);
    }
    if (v.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = false;
    rs.z_write = false;
    dev.draw(rs, nullptr, v.data(), static_cast<int>(v.size()));
}

// one box's fade (UIBox_Tick): angle, target, shown x/y/w/h, target x/y/w/h
void box_fade(Memory& m, uint32_t angle, uint32_t target, const uint32_t shown[4], const uint32_t to[4])
{
    float& a = m.at<float>(angle);
    float& t = m.at<float>(target);
    const auto take = [&] {
        a = t;
        for (int k = 0; k < 4; k++)
            m.at<int32_t>(shown[k]) = m.at<int32_t>(to[k]);
        t = 0.0f;
    };
    if (a < t) {
        a = static_cast<float>(a + 0.05);
        if (!(a < t))
            take();
    } else if (a > t) {
        a = static_cast<float>(a - 0.05);
        if (!(a > t))
            a = t;
    } else {
        a = static_cast<float>(m.at<int32_t>(shown[0]) != 0);
        if (a != 0.0f)
            take();
    }
}

} // namespace

void ui_box_tick(Game& game)
{
    Memory& m = game.mem;
    // UISpark_Tick (0x49b800): 1500 sparks of 0x20 bytes from 0x8e60e8 (x, y, vx, vy,
    // then r, g, b as ints and the active byte): moved, slowed 0.93 (vy then + 0.04),
    // each colour 3 darker (not below 0); out when the colours add to under 50 or it
    // leaves 1..638 x 1..478
    for (uint32_t s = 0x8e60e8; s < 0x8f1c68; s += 0x20) {
        if (!m.at<uint8_t>(s + 0x1c))
            continue;
        float& x = m.at<float>(s);
        float& y = m.at<float>(s + 4);
        float& vx = m.at<float>(s + 8);
        float& vy = m.at<float>(s + 0xc);
        x = x + vx;
        y = y + vy;
        for (uint32_t k = 0x10; k <= 0x18; k += 4)
            m.at<int32_t>(s + k) -= 3;
        vx = static_cast<float>(vx * 0.93);
        vy = static_cast<float>(static_cast<float>(vy * 0.93) + 0.04);
        for (uint32_t k = 0x10; k <= 0x18; k += 4)
            if (m.at<int32_t>(s + k) < 0)
                m.at<int32_t>(s + k) = 0;
        if (m.at<int32_t>(s + 0x10) + m.at<int32_t>(s + 0x18) + m.at<int32_t>(s + 0x14) < 0x32)
            m.at<uint8_t>(s + 0x1c) = 0;
        if (x < 1.0f || 638.0f < x || y < 1.0f || 478.0f < y)
            m.at<uint8_t>(s + 0x1c) = 0;
    }
    if (m.at<int32_t>(0x6d1740) != m.at<int32_t>(0x99c008)) { // g_UIBox_LastViewMode, g_CurrentViewMode
        m.at<int32_t>(0x6d1740) = m.at<int32_t>(0x99c008);
        for (uint32_t a : {0x934dc4u, 0x934dc8u, 0x934dccu, 0x934dd0u, 0x934dd4u, 0x934dd8u}) // shown x, y
            m.at<int32_t>(a) = 0;
        for (uint32_t a : {0x6d171cu, 0x6d1720u, 0x6d1724u, 0x6d1728u, 0x6d172cu, 0x6d1730u}) // shown w, h
            m.at<int32_t>(a) = 1;
        for (uint32_t a : {0x8b60b0u, 0x8b60b4u, 0x8f6e88u, 0x8f6e7cu, 0x8e60e4u, 0x8e60e0u, 0x90e5ecu, 0x90e59cu, 0x8f1c68u,
                           0x8f1c6cu, 0x934d90u, 0x934b8cu}) // the targets
            m.at<int32_t>(a) = 0;
    }
    static const uint32_t shown2[4] = {0x934dc4, 0x934dc8, 0x6d171c, 0x6d1720}, to2[4] = {0x8b60b0, 0x8b60b4, 0x8f6e88, 0x8f6e7c};
    static const uint32_t shown3[4] = {0x934dcc, 0x934dd0, 0x6d1724, 0x6d1728}, to3[4] = {0x8e60e4, 0x8e60e0, 0x90e5ec, 0x90e59c};
    static const uint32_t shown4[4] = {0x934dd4, 0x934dd8, 0x6d172c, 0x6d1730}, to4[4] = {0x8f1c68, 0x8f1c6c, 0x934d90, 0x934b8c};
    box_fade(m, 0x934ddc, 0x6d1734, shown2, to2);
    box_fade(m, 0x934de0, 0x6d1738, shown3, to3);
    box_fade(m, 0x934de4, 0x6d173c, shown4, to4);
    m.at<float>(0x934dac) = static_cast<float>(m.at<float>(0x934dac) + 0.02); // g_UIBox_PulsePhase
}

// DrawUIBox_Type2 (0x49dcf0). The place goes to screen pixels ((width - 1) x x / 639,
// (height - 1) x y / 479). A new place becomes the target; it is taken at once with
// g_UIBox2_Snap, else the fade target is set to 1.57075 (UIBox_Tick moves the box
// there when the fade gets there). Nothing while the shown box is 1 x 1. Else, with s
// = sin(fade angle) and f = 1 - s, the box (shown x, y - 1, w, h + 1) is widened to
// w' = (s + 1) w about a third of the way in (x' = x - w' s / 3) and drawn:
// - a row a pixel: from x' to x' + w'/10 fading in, flat to x' + w' - w'/10, fading
//   out to x' + w', in the colour (g_ColourTable times g_ColorIntensityMultiplier /
//   100) times f / 2 and (1 - |half - row| / half);
// - an outline of 18 pieces (the top and bottom in quarters, the sides, the cut
//   corners), piece k pulsing fmod((sin(g_UIBox_PulsePhase + k x 6.283 / 18) + 1) / 2,
//   1) times f in the colour.
namespace {
// a box's globals: target x, y, w, h; shown x, y, w, h; fade angle and its target
struct BoxGlobals {
    uint32_t tx, ty, tw, th, sx, sy, sw, sh, fade, fade_target;
};
constexpr BoxGlobals kBox2{0x8b60b0, 0x8b60b4, 0x8f6e88, 0x8f6e7c, 0x934dc4, 0x934dc8, 0x6d171c, 0x6d1720, 0x934ddc, 0x6d1734};
constexpr BoxGlobals kBox3{0x8e60e4, 0x8e60e0, 0x90e5ec, 0x90e59c, 0x934dcc, 0x934dd0, 0x6d1724, 0x6d1728, 0x934de0, 0x6d1738};

void draw_ui_box(Game& game, Device& dev, int x, int y, int w, int h, int colour, const BoxGlobals& g, bool with_snap)
{
    Memory& m = game.mem;
    const int sw = dev.width() - 1, sh = dev.height() - 1;
    const int tx = sw * x / 0x27f, ty = sh * y / 0x1df, tw = sw * w / 0x27f, th = sh * h / 0x1df;
    if (tx != m.at<int32_t>(g.tx) || ty != m.at<int32_t>(g.ty) || tw != m.at<int32_t>(g.tw) || th != m.at<int32_t>(g.th)) {
        m.at<int32_t>(g.tx) = tx;
        m.at<int32_t>(g.ty) = ty;
        m.at<int32_t>(g.tw) = tw;
        m.at<int32_t>(g.th) = th;
        if (with_snap && m.at<uint8_t>(0x934de8)) { // g_UIBox2_Snap
            m.at<int32_t>(g.sx) = tx;
            m.at<int32_t>(g.sy) = ty;
            m.at<int32_t>(g.sw) = tw;
            m.at<int32_t>(g.sh) = th;
        } else
            m.at<uint32_t>(g.fade_target) = 0x3fc90e56; // 1.57075
    }
    if (with_snap)
        m.at<uint8_t>(0x934de8) = 0;
    if (m.at<int32_t>(g.sw) == 1 && m.at<int32_t>(g.sh) == 1)
        return;
    const int bx = m.at<int32_t>(g.sx), by = m.at<int32_t>(g.sy) - 1;
    const int bw = m.at<int32_t>(g.sw), bh = m.at<int32_t>(g.sh) + 1;
    const float f = static_cast<float>(1.0 - std::sin(static_cast<double>(m.at<float>(g.fade))));
    const int k100 = m.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    const uint32_t ce = 0x6bb328 + static_cast<uint32_t>(colour) * 4;
    const float R = static_cast<float>(static_cast<int>(m.at<uint8_t>(ce) * static_cast<uint32_t>(k100)) / 100);
    const float G = static_cast<float>(static_cast<int>(m.at<uint8_t>(ce + 1) * static_cast<uint32_t>(k100)) / 100);
    const float B = static_cast<float>(static_cast<int>(((m.at<uint32_t>(ce) >> 16) & 0xff) * static_cast<uint32_t>(k100)) / 100);
    const float s = 1.0f - f;
    const int wd = ftol(static_cast<long double>(s + 1.0f) * static_cast<float>(bw));
    const int xd = ftol(static_cast<long double>(bx) - static_cast<long double>(static_cast<float>(wd)) * s / 3.0L);
    std::vector<RotoRect> rects;
    if (bh > 0) {
        const double half = static_cast<double>(bh) / 2.0;
        const int e = ftol(static_cast<double>(wd) / 10.0);
        const float fy = static_cast<float>(by), fy1 = fy + 1.0f;
        for (int i = 0; i < bh; i++) {
            const int d = std::abs(ftol(half - static_cast<double>(i)));
            const float t = static_cast<float>((1.0 - static_cast<double>(d) / half) * f);
            const uint32_t rb = static_cast<uint8_t>(ftol(static_cast<long double>(t) * R / 2.0f));
            const uint32_t gb = static_cast<uint8_t>(ftol(static_cast<long double>(t) * G / 2.0f));
            const uint32_t bb = static_cast<uint8_t>(ftol(static_cast<long double>(t) * B / 2.0f));
            const uint32_t c = (rb << 8 | gb) << 8 | bb;
            const float fi = static_cast<float>(i);
            const float y1 = fy + fi, y2 = fy1 + fi;
            add_rect(rects, static_cast<float>(xd), y1, c, static_cast<float>(xd + e), y2, 0);
            add_rect(rects, static_cast<float>(static_cast<double>(xd + e) + 0.01), y1, c, static_cast<float>(xd - e + wd), y2, c);
            add_rect(rects, static_cast<float>(static_cast<double>(xd - e + wd) + 0.01), y1, 0, static_cast<float>(xd + wd), y2, c);
        }
    }
    static const double kPhase[18] = {0.0,
                                      0.34905555555555556,
                                      0.6981111111111111,
                                      1.0471666666666666,
                                      1.3962222222222223,
                                      1.745277777777778,
                                      2.094333333333333,
                                      2.4433888888888893,
                                      2.7924444444444445,
                                      3.1415,
                                      3.490555555555556,
                                      3.8396111111111115,
                                      4.188666666666666,
                                      4.537722222222222,
                                      4.8867777777777786,
                                      5.235833333333334,
                                      5.584888888888889,
                                      5.933944444444444};
    const auto pulse = [&](int k) {
        const double a = static_cast<double>(m.at<float>(0x934dac)) + kPhase[k];
        const float p = static_cast<float>(std::fmod((std::sin(a) + 1.0) / 2.0, 1.0) * f);
        const uint32_t rb = static_cast<uint8_t>(ftol(static_cast<long double>(p) * R));
        const uint32_t gb = static_cast<uint8_t>(ftol(static_cast<long double>(p) * G));
        const uint32_t bb = static_cast<uint8_t>(ftol(static_cast<long double>(p) * B));
        return (rb << 8 | gb) << 8 | bb;
    };
    const int q = wd - 8, q1 = q * 3 / 4, qh = q / 2, q4 = q / 4;
    const int p = xd, r2 = xd + wd - 1, b2 = by + bh - 1;
    const int seg[18][4] = {
        {q1 + p + 4, by, p + wd - 4, by + 1},    {qh + p + 4, by, q1 + p + 4, by + 1}, {q4 + p + 4, by, qh + p + 4, by + 1},
        {p + 4, by, q4 + p + 4, by + 1},         {p + 4, by + 1, p + 2, by + 2},       {p + 1, by + 2, p + 2, by + 3},
        {p, by + 3, p + 1, by + bh - 3},         {p + 1, b2 - 2, p + 2, b2 - 1},       {p + 4, b2 - 1, p + 2, b2},
        {p + 4, b2, q4 + p + 4, b2 + 1},         {q4 + p + 4, b2, qh + p + 4, b2 + 1}, {qh + p + 4, b2, q1 + p + 4, b2 + 1},
        {q1 + p + 4, b2, p + wd - 4, b2 + 1},    {r2 - 3, b2 - 1, r2 - 1, b2},         {r2 - 1, b2 - 2, r2, b2 - 1},
        {r2, by + 3, r2 + 1, by + bh - 3},       {r2 - 1, by + 2, r2, by + 3},         {r2 - 3, by + 1, r2 - 1, by + 2}};
    for (int k = 0; k < 18; k++) {
        const uint32_t c = pulse(k);
        add_rect(rects, static_cast<float>(seg[k][0]), static_cast<float>(seg[k][1]), c, static_cast<float>(seg[k][2]),
                 static_cast<float>(seg[k][3]), c);
    }
    draw_roto_sprite(dev, rects);
}

} // namespace

void draw_ui_box_type2(Game& game, Device& dev, int x, int y, int w, int h, int colour)
{
    draw_ui_box(game, dev, x, y, w, h, colour, kBox2, true);
}

void draw_ui_box_type3(Game& game, Device& dev, int x, int y, int w, int h, int colour)
{
    // DrawUIBox_Type3 (0x49ef20): DrawUIBox_Type2's code on box 3's globals, without
    // the snap
    draw_ui_box(game, dev, x, y, w, h, colour, kBox3, false);
}

} // namespace ig2::ui
