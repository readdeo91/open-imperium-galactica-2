#include "ui/laserbox.h"

#include "core/game.h"
#include "ui/assets.h"
#include "ui/device.h"
#include "ui/draw2d.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

constexpr uint32_t kSparks = 0x8e60e8, kSparksEnd = 0x8f1c68; // g_UISpark_X .. (1500 of 0x20 bytes)
constexpr uint32_t kOriginX = 0x8f6e78, kOriginY = 0x8f6e74; // g_UILaserBox_OriginX / Y

void spawn10(Game& game, Device& dev, float x, float y, int r, int g, int b)
{
    // UISpark_Spawn10 (0x49b8f0)(x, y in screen pixels, r, g, b): the first 10 free
    // sparks get the point in 640 x 480 units, the colour and a speed of
    // (rand() % 50 / 5 - 2.5) / 3 each way
    Memory& m = game.mem;
    const float sx = static_cast<float>(static_cast<double>(x) * 639.0 / static_cast<float>(dev.width() - 1));
    const float sy = static_cast<float>(static_cast<double>(y) * 479.0 / static_cast<float>(dev.height() - 1));
    int left = 10;
    for (uint32_t s = kSparks; s < kSparksEnd; s += 0x20) {
        if (m.at<uint8_t>(s + 0x1c))
            continue;
        m.at<float>(s) = sx;
        m.at<float>(s + 4) = sy;
        m.at<int32_t>(s + 0x10) = r;
        m.at<int32_t>(s + 0x14) = g;
        m.at<int32_t>(s + 0x18) = b;
        m.at<float>(s + 8) = static_cast<float>((static_cast<double>(game.crt.rand() % 50) / 5.0 - 2.5) / 3.0);
        m.at<float>(s + 0xc) = static_cast<float>((static_cast<double>(game.crt.rand() % 50) / 5.0 - 2.5) / 3.0);
        m.at<uint8_t>(s + 0x1c) = 1;
        if (--left == 0)
            return;
    }
}

// DrawFadingHLine (0x49ba00)(y, x of the corner, x of the moving point, r, g, b, all in
// screen pixels): dots (DrawPixel: an additive DrawDot) from the moving point to the
// corner in 640 x 480 units, each 2 darker
void fading_hline(Draw2D& draw, Device& dev, int y, int x_corner, int x_from, int r, int g, int b)
{
    const int to = (x_corner * 0x27f) / (dev.width() - 1);
    int x = (x_from * 0x27f) / (dev.width() - 1);
    const int yy = (y * 0x1df) / (dev.height() - 1);
    if (x == to)
        return;
    const int d = to - x;
    const int step = d / (d < 0 ? -d : d);
    do {
        draw.dot(x, yy, static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b), true);
        r -= 2;
        g -= 2;
        b -= 2;
        if (r < 0)
            r = 0;
        if (g < 0)
            g = 0;
        if (b < 0)
            b = 0;
        x += step;
    } while (x != to);
}

// DrawFadingVLine (0x49bad0)(x, y of the corner, y of the moving point, r, g, b): the
// same down a column; the moving point's y is turned into 640 x 480 units with the
// width (639 / (W - 1)), a bug kept
void fading_vline(Draw2D& draw, Device& dev, int x, int y_corner, int y_from, int r, int g, int b)
{
    int y = (y_from * 0x27f) / (dev.width() - 1);
    const int to = (y_corner * 0x1df) / (dev.height() - 1);
    if (y == to)
        return;
    const int xx = (x * 0x27f) / (dev.width() - 1);
    const int d = to - y;
    const int step = d / (d < 0 ? -d : d);
    do {
        draw.dot(xx, y, static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b), true);
        r -= 2;
        g -= 2;
        b -= 2;
        if (r < 0)
            r = 0;
        if (g < 0)
            g = 0;
        if (b < 0)
            b = 0;
        y += step;
    } while (y != to);
}

TLVertex vertex(float x, float y, uint32_t colour, float u, float v)
{
    TLVertex t;
    t.x = x;
    t.y = y;
    t.z = 0.5f;
    t.rhw = 0.5f;
    t.diffuse = colour;
    t.u = u;
    t.v = v;
    return t;
}

} // namespace

void ui_laser_box(Game& game, Draw2D& draw, Assets& assets, int x, int y, int w, int h, int r, int g, int b, float t)
{
    // UI_DrawLaserBox (0x49bba0)
    Memory& m = game.mem;
    Device& dev = draw.device();
    const int W1 = dev.width() - 1, H1 = dev.height() - 1;
    const int X = (W1 * x) / 0x27f, Wd = (W1 * w) / 0x27f;
    const int Hd = (H1 * h) / 0x1df, Y = (H1 * y) / 0x1df;
    const int ox = (W1 * m.at<int32_t>(kOriginX)) / 0x27f, oy = (H1 * m.at<int32_t>(kOriginY)) / 0x1df;
    int fade = 0;
    if (t < 0.1)
        fade = ftol((0.1 - static_cast<double>(t)) * 2550.0);
    if (0.9 < t)
        fade = ftol((0.1 - (1.0 - static_cast<double>(t))) * 2550.0);
    const uint32_t alpha = static_cast<uint32_t>(0xff - fade) << 8; // shifted on with the colour
    // the four moving points: the top edge's to the right, the bottom's to the left,
    // the left's up, the right's down
    const float fx = static_cast<float>(X), fy = static_cast<float>(Y), fw = static_cast<float>(Wd);
    const float top_x = static_cast<float>(static_cast<double>(fw) * t + fx);
    const int X2 = X + Wd, Y2 = Y + Hd;
    const float fx2 = static_cast<float>(X2), fy2 = static_cast<float>(Y2);
    const float inv = static_cast<float>(1.0 - static_cast<double>(t));
    const float bottom_x = static_cast<float>(static_cast<double>(inv) * fw + fx);
    const float fh = static_cast<float>(Hd);
    const float left_y = static_cast<float>(static_cast<double>(fh) * inv + fy);
    const float right_y = static_cast<float>(static_cast<double>(fh) * t + fy);
    const int top = ftol(top_x);
    fading_hline(draw, dev, Y, X, top, r, g, b);
    const int bottom = ftol(bottom_x);
    fading_hline(draw, dev, Y2, X2, bottom, r, g, b);
    const int left = ftol(left_y);
    fading_vline(draw, dev, X, Y2, left, r, g, b);
    const int right = ftol(right_y);
    fading_vline(draw, dev, X2, Y, right, r, g, b);
    // the beams: from the origin, from one pixel left of it and from one pixel above
    // it to the four points; the first in the colour / 5 + rand() % 15, the others in
    // half of that
    const uint32_t jr = static_cast<uint32_t>(r / 5 + game.crt.rand() % 0xf);
    const uint32_t jg = static_cast<uint32_t>(g / 5 + game.crt.rand() % 0xf);
    const uint32_t jb = static_cast<uint32_t>(b / 5 + game.crt.rand() % 0xf);
    const uint32_t c1 = ((alpha | jr) << 8 | jg) << 8 | jb;
    const uint32_t c2 = ((static_cast<uint32_t>(static_cast<int>(jr) / 2) | alpha) << 8 |
                         static_cast<uint32_t>(static_cast<int>(jg) / 2))
                            << 8 |
                        static_cast<uint32_t>(static_cast<int>(jb) / 2);
    const float ends[4][2] = {{top_x, fy}, {bottom_x, fy2}, {fx, left_y}, {fx2, right_y}};
    const float from[3][2] = {{static_cast<float>(ox), static_cast<float>(oy)},
                              {static_cast<float>(ox - 1), static_cast<float>(oy)},
                              {static_cast<float>(ox), static_cast<float>(oy - 1)}};
    std::vector<TLVertex> beams;
    for (int k = 0; k < 3; k++)
        for (const auto& e : ends) {
            const uint32_t c = k == 0 ? c1 : c2;
            TLVertex a = vertex(from[k][0], from[k][1], c, 0, 0), z = vertex(e[0], e[1], c, 0, 0);
            a.z = z.z = 1.0f;
            beams.push_back(a);
            beams.push_back(z);
        }
    // DrawVertexArray (0x4fe4c0)(list, 12 lines, no z, additive)
    RenderState lines;
    lines.blend = true;
    lines.src = kOne;
    lines.dst = kOne;
    lines.z_enable = false;
    lines.z_write = false;
    dev.draw_lines(lines, nullptr, beams.data(), static_cast<int>(beams.size()));
    // SetSurfacePalette(g_LaserCutterTexture): laservago.bmp, loaded with the layer
    // objects (UI_AddLayer1Object) from textures\starmap\ .
    const std::string folder = assets.texture_folder;
    assets.texture_folder = "textures\\starmap\\";
    TextureRecord* tex = assets.load_texture("laservago.bmp");
    assets.texture_folder = folder;
    // at each point 10 sparks in the colour, then the flare: a quad of
    // (rand() % 10 + 15) / 1.5 pixels to each side in the colour and one of
    // (rand() % 10 + 5) / 1.5 in white, both faded, through DrawTexturedTriangles_Blend
    // mode 1 (the colour times its alpha, additive, Z tested at 0.5 and not written)
    const uint32_t ca = static_cast<uint32_t>(0xff - fade);
    const uint32_t coloured = ((alpha | static_cast<uint32_t>(r)) << 8 | static_cast<uint32_t>(g)) << 8 | static_cast<uint32_t>(b);
    const uint32_t white = ca << 24 | 0xffffff;
    const auto premultiply = [](uint32_t c) {
        const uint32_t a = c >> 24;
        return 0xff000000u | ((((c >> 16) & 0xff) * a >> 8) << 16) | ((((c >> 8) & 0xff) * a >> 8) << 8) |
               ((c & 0xff) * a >> 8);
    };
    RenderState flare;
    flare.blend = true;
    flare.src = kOne;
    flare.dst = kOne;
    flare.z_enable = true;
    flare.z_write = false;
    flare.linear = true;
    flare.clamp = false;
    const int points[4][2] = {{top, Y}, {bottom, Y2}, {X, left}, {X2, right}};
    for (const auto& p : points) {
        spawn10(game, dev, static_cast<float>(p[0]), static_cast<float>(p[1]), r, g, b);
        const int k = game.crt.rand() % 10;
        const int a = ftol(static_cast<double>(k + 15) / 1.5);
        const int s = ftol(static_cast<double>(k + 5) / 1.5);
        TLVertex v[12];
        const auto quad = [&](TLVertex* q, int d, uint32_t c) {
            const float l = static_cast<float>(p[0] - d), tp = static_cast<float>(p[1] - d);
            const float rt = static_cast<float>(d + p[0]), bt = static_cast<float>(d + p[1]);
            c = premultiply(c);
            q[0] = vertex(l, tp, c, 0, 0);
            q[1] = vertex(rt, tp, c, 1, 0);
            q[2] = vertex(rt, bt, c, 1, 1);
            q[3] = vertex(l, tp, c, 0, 0);
            q[4] = vertex(l, bt, c, 0, 1);
            q[5] = vertex(rt, bt, c, 1, 1);
        };
        quad(v, a, coloured);
        quad(v + 6, s, white);
        dev.draw(flare, tex && tex->loaded ? &tex->tex : nullptr, v, 12);
    }
}

void ui_spark_draw(Game& game, Draw2D& draw)
{
    // UISpark_Draw (0x49b690)
    Memory& m = game.mem;
    for (uint32_t s = kSparks; s < kSparksEnd; s += 0x20) {
        if (!m.at<uint8_t>(s + 0x1c))
            continue;
        const float x = m.at<float>(s), y = m.at<float>(s + 4);
        const int32_t r = m.at<int32_t>(s + 0x10), g = m.at<int32_t>(s + 0x14), b = m.at<int32_t>(s + 0x18);
        const auto half = [](int32_t c) { return static_cast<uint32_t>(c >> 1); };
        // the middle in the colour's low bytes, the four round it in half the colour
        draw.dot(ftol(x), ftol(y), static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b), true);
        draw.dot(ftol(static_cast<double>(x) + 1.0), ftol(y), half(r), half(g), half(b), true);
        draw.dot(ftol(x), ftol(static_cast<double>(y) + 1.0), half(r), half(g), half(b), true);
        draw.dot(ftol(static_cast<double>(x) - 1.0), ftol(y), half(r), half(g), half(b), true);
        draw.dot(ftol(x), ftol(static_cast<double>(y) - 1.0), half(r), half(g), half(b), true);
    }
}

} // namespace ig2::ui
