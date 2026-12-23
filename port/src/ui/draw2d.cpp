#include "ui/draw2d.h"

#include <algorithm>

#include "core/memory.h"

namespace ig2::ui {

void Draw2D::tiled(int image, int sx, int sy, int dx, int dy, int w, int h, bool blend, uint32_t colour)
{
    Assets::UIImage* u = assets_.ui_image(mem_, image);
    if (!u || !u->img.w || !u->img.h || w <= 0 || h <= 0)
        return;
    const Texture& t = blend ? u->keyed : u->opaque;
    // 640x480 units to screen pixels (g_Render_ScreenScale)
    const float kx = static_cast<float>(dev_.width()) / 640.0f, ky = static_cast<float>(dev_.height()) / 480.0f;
    const float x0 = static_cast<float>(static_cast<int>(static_cast<float>(dx) * kx));
    const float y0 = static_cast<float>(static_cast<int>(static_cast<float>(dy) * ky));
    const float x1 = static_cast<float>(static_cast<int>(static_cast<float>(dx + w) * kx));
    const float y1 = static_cast<float>(static_cast<int>(static_cast<float>(dy + h) * ky));
    const float iw = static_cast<float>(u->img.w), ih = static_cast<float>(u->img.h);
    const float u0 = static_cast<float>(sx) / iw, v0 = static_cast<float>(sy) / ih;
    const float u1 = static_cast<float>(sx + w) / iw, v1 = static_cast<float>(sy + h) / ih;
    TLVertex q[4];
    for (auto& v : q) {
        v.z = 0.5f;
        v.rhw = 0.5f;
        v.diffuse = colour;
    }
    q[0].x = x0, q[0].y = y0, q[0].u = u0, q[0].v = v0;
    q[1].x = x1, q[1].y = y0, q[1].u = u1, q[1].v = v0;
    q[2].x = x1, q[2].y = y1, q[2].u = u1, q[2].v = v1;
    q[3].x = x0, q[3].y = y1, q[3].u = u0, q[3].v = v1;
    const TLVertex tri[6] = {q[0], q[1], q[2], q[0], q[2], q[3]};
    RenderState rs;
    rs.blend = blend;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = true;
    dev_.draw(rs, &t, tri, 6);
}

void Draw2D::fullscreen(int image, uint32_t colour)
{
    Assets::UIImage* u = assets_.ui_image(mem_, image);
    if (!u || !u->img.w || !u->img.h)
        return;
    const int w = std::min(dev_.width(), u->img.w), h = std::min(dev_.height(), u->img.h);
    const float iw = static_cast<float>(u->img.w), ih = static_cast<float>(u->img.h);
    TLVertex q[4];
    for (auto& v : q) {
        v.z = 0.5f;
        v.rhw = 0.5f;
        v.diffuse = colour;
    }
    const float x1 = static_cast<float>(w), y1 = static_cast<float>(h);
    const float u1 = static_cast<float>(w) / iw, v1 = static_cast<float>(h) / ih;
    q[0].x = 0, q[0].y = 0, q[0].u = 0, q[0].v = 0;
    q[1].x = x1, q[1].y = 0, q[1].u = u1, q[1].v = 0;
    q[2].x = x1, q[2].y = y1, q[2].u = u1, q[2].v = v1;
    q[3].x = 0, q[3].y = y1, q[3].u = 0, q[3].v = v1;
    const TLVertex tri[6] = {q[0], q[1], q[2], q[0], q[2], q[3]};
    RenderState rs;
    rs.blend = false;
    rs.z_enable = false;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = true;
    dev_.draw(rs, &u->opaque, tri, 6);
}

void Draw2D::sprite_frame(uint32_t table, int id, int frame, int x, int y)
{
    const uint32_t r = id < 1000 ? table + static_cast<uint32_t>(id) * 0x38 : 0x6d2d08u + static_cast<uint32_t>(id - 1000) * 0x38;
    const auto f = [&](int k) { return mem_.at<int32_t>(r + static_cast<uint32_t>(k) * 4); };
    // frame 1 is the record's own place (+0, +4), also with 0 frames a row
    // (Sprite_DrawFirstFrameAt); another frame of such a record would fault
    const int per_row = f(8);
    if (per_row == 0 && frame != 1)
        return;
    const int sx = frame == 1 ? f(0) : ((frame - 1) % per_row) * f(6) + f(0);
    const int sy = frame == 1 ? f(1) : ((frame - 1) / per_row) * f(7) + f(1);
    int x1 = f(4) - 1 + x, y1 = f(5) - 1 + y;
    // the viewport in 640x480 units: left * 639 / (W - 1), ...
    const int l = view_left, t = view_top, rr = view_right, b = view_bottom;
    if (x1 < l || x > rr || y1 < t || y > b)
        return;
    const int image = f(9);
    if (x >= l && x1 <= rr && y >= t && y1 <= b) {
        tiled(image, sx, sy, x, y, f(4), f(5), true);
        return;
    }
    const int cx = x < l ? l : x, cy = y < t ? t : y;
    if (rr < x1)
        x1 = rr;
    if (b < y1)
        y1 = b;
    tiled(image, cx - x + sx, cy - y + sy, cx, cy, x1 - cx + 1, y1 - cy + 1, true);
}

void Draw2D::colored_box(int x, int y, int w, int h, int colour, bool no_scale)
{
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 0x27f;
        y = ((dev_.height() - 1) * y) / 0x1df;
        w = ((dev_.width() - 1) * w) / 0x27f;
        h = ((dev_.height() - 1) * h) / 0x1df;
    }
    const int k = mem_.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    const uint32_t c = static_cast<uint32_t>(colour) * 4;
    const uint32_t r = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb328 + c)) * k / 100) & 0xff;
    const uint32_t g = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb329 + c)) * k / 100);
    const uint32_t b = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb32a + c)) * k / 100);
    const uint32_t argb = ((((0xffu << 8) | r) << 8 | g) << 8) | b;
    TLVertex q[4];
    for (auto& v : q) {
        v.z = 0.5f;
        v.rhw = 0.5f;
        v.diffuse = argb;
    }
    const float x0 = static_cast<float>(x), y0 = static_cast<float>(y);
    const float x1 = static_cast<float>(x + w), y1 = static_cast<float>(y + h);
    q[0].x = x0, q[0].y = y0;
    q[1].x = x1, q[1].y = y0;
    q[2].x = x0, q[2].y = y1;
    q[3].x = x1, q[3].y = y1;
    // the indices 0 1 2, 1 2 3
    const TLVertex tri[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
    RenderState rs;
    rs.blend = false;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    dev_.draw(rs, nullptr, tri, 6);
}

void Draw2D::dot(int x, int y, uint32_t r, uint32_t g, uint32_t b, bool additive)
{
    const float d = 1.0f; // g_Render_DotSize (the card test's result; 1.0 on a usual card)
    TLVertex v[3];
    // Direct3D's pixel centres are on the integers, OpenGL's at + 0.5: the original's
    // triangle from (x, y) lights the pixel (x, y); a quarter pixel on, it does here too
    for (auto& t : v) {
        t.x = static_cast<float>(((dev_.width() - 1) * x) / 0x27f) + 0.25f;
        t.y = static_cast<float>(((dev_.height() - 1) * y) / 0x1df) + 0.25f;
        t.z = 0.5f;
        t.rhw = 0.5f;
        t.diffuse = (((r & 0xff) | 0xffffff00u) << 8 | (g & 0xff)) << 8 | (b & 0xff);
    }
    v[1].x += d;
    v[2].y += d;
    RenderState rs;
    rs.blend = additive;
    rs.src = additive ? kOne : kSrcAlpha;
    rs.dst = additive ? kOne : kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    dev_.draw(rs, nullptr, v, 3);
}

void Draw2D::box(int x, int y, int w, int h, int colour, int alpha, bool no_scale)
{
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 0x27f;
        y = ((dev_.height() - 1) * y) / 0x1df;
        w = ((dev_.width() - 1) * w) / 0x27f;
        h = ((dev_.height() - 1) * h) / 0x1df;
    }
    const int k = mem_.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    const uint32_t c = static_cast<uint32_t>(colour) * 4;
    const uint32_t r = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb328 + c)) * k / 100);
    const uint32_t g = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb329 + c)) * k / 100);
    const uint32_t b = static_cast<uint32_t>(static_cast<int>(mem_.at<uint8_t>(0x6bb32a + c)) * k / 100);
    const uint32_t argb = (((r | (static_cast<uint32_t>(alpha) & 0xff) << 8) << 8 | g) << 8) | b;
    TLVertex q[4];
    for (auto& v : q) {
        v.z = 0.5f;
        v.rhw = 0.5f;
        v.diffuse = argb;
    }
    const float x0 = static_cast<float>(x), y0 = static_cast<float>(y);
    const float x1 = static_cast<float>(x + w), y1 = static_cast<float>(y + h);
    q[0].x = x0, q[0].y = y0;
    q[1].x = x1, q[1].y = y0;
    q[2].x = x0, q[2].y = y1;
    q[3].x = x1, q[3].y = y1;
    const TLVertex tri[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    dev_.draw(rs, nullptr, tri, 6);
}

void Draw2D::colored_rect(int x, int y, int w, int h, uint32_t argb, bool no_scale)
{
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 0x27f;
        y = ((dev_.height() - 1) * y) / 0x1df;
        w = ((dev_.width() - 1) * w) / 0x27f;
        h = ((dev_.height() - 1) * h) / 0x1df;
    }
    TLVertex q[4];
    for (auto& v : q) {
        v.z = 0.5f;
        v.rhw = 0.5f;
        v.diffuse = argb;
    }
    const float x0 = static_cast<float>(x), y0 = static_cast<float>(y);
    const float x1 = static_cast<float>(x + w), y1 = static_cast<float>(y + h);
    q[0].x = x0, q[0].y = y0;
    q[1].x = x1, q[1].y = y0;
    q[2].x = x0, q[2].y = y1;
    q[3].x = x1, q[3].y = y1;
    const TLVertex tri[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    dev_.draw(rs, nullptr, tri, 6);
}

void Draw2D::line(float x1, float y1, float x2, float y2, float colour, uint32_t intensity)
{
    const int ci = static_cast<int>(colour); // __ftol
    const float W = static_cast<float>(mem_.at<int32_t>(0x830794) - 1);
    const float H = static_cast<float>(mem_.at<int32_t>(0x830790) - 1);
    float a = (W * x1) / 639.0f, b = (W * y1) / 639.0f; // (y1 with the width)
    float c = (W * x2) / 639.0f, d = (H * y2) / 479.0f;
    if (c < a) {
        std::swap(a, c);
        std::swap(b, d);
    }
    const float vl = static_cast<float>(mem_.at<int32_t>(0x993a30)), vr = static_cast<float>(mem_.at<int32_t>(0x993a2c));
    const float vt = static_cast<float>(mem_.at<int32_t>(0x993a60)), vb = static_cast<float>(mem_.at<int32_t>(0x993a5c));
    if (a < vl || vr < c || b < vt || vb < b || d < vt || vb < d) {
        if (c < vl || vr < a)
            return;
        if (b < vt && d < vt)
            return;
        if (vb < b && vb < d)
            return;
        if (a < vl) {
            b = ((d - b) * (vl - a)) / (c - a) + b;
            a = vl;
        }
        if (vr < c) {
            d = ((d - b) * (vr - c)) / (c - a) + d;
            c = vr;
        }
        const int dy = static_cast<int>(b - d); // __ftol
        if (0.001 < static_cast<double>(dy < 0 ? -dy : dy)) {
            if (b < vt) {
                a = ((c - a) * (vt - b)) / (d - b) + a;
                b = vt;
            }
            if (d < vt) {
                c = ((c - a) * (vt - d)) / (d - b) + c;
                d = vt;
            }
            if (vb < b) {
                a = ((c - a) * (vb - b)) / (d - b) + a;
                b = vb;
            }
            if (vb < d) {
                c = ((c - a) * (vb - d)) / (d - b) + c;
                d = vb;
            }
        }
        if (a < vl || vr < c || b < vt || vb < b || d < vt || vb < d)
            return;
    }
    const uint32_t i = intensity & 0xff;
    const uint32_t cc = static_cast<uint32_t>(ci) * 4;
    const uint32_t r = mem_.at<uint8_t>(0x6bb328 + cc), g = mem_.at<uint8_t>(0x6bb329 + cc), bl = mem_.at<uint8_t>(0x6bb32a + cc);
    const uint32_t argb = ((((r * i) >> 8 | i << 8) << 8 | (g * i) >> 8) << 8) | (bl * i) >> 8;
    TLVertex v[2];
    v[0].x = a, v[0].y = b, v[0].z = 0, v[0].diffuse = argb;
    v[1].x = c, v[1].y = d, v[1].z = 0, v[1].diffuse = argb;
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = false;
    rs.z_write = false;
    dev_.draw_lines(rs, nullptr, v, 2);
}

} // namespace ig2::ui
