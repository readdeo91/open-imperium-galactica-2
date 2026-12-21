#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"

#include <cmath>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

} // namespace

void UIPrims::add(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale, float su,
                  float sv, float ou, float ov)
{
    if (prims_.size() >= 500)
        return;
    Prim p;
    p.x = static_cast<float>(x);
    p.y = static_cast<float>(y);
    p.w = static_cast<float>(w);
    p.h = static_cast<float>(h);
    p.colour = ((static_cast<uint32_t>(a) << 8 | r) << 8 | g) << 8 | b;
    p.layer = game_.mem.at<uint8_t>(0x6d1718); // g_UIPrim_Layer
    p.bordered = false;
    p.su = su, p.sv = sv, p.ou = ou, p.ov = ov;
    p.no_scale = no_scale;
    prims_.push_back(p);
}

void UIPrims::fill_rounded(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale,
                           float su, float sv, float ou, float ov)
{
    const int bottom = y - 1 + h; // from the unscaled box (scaled ones only come with noScale)
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 639;
        y = ((dev_.height() - 1) * y) / 479;
        w = ((dev_.width() - 1) * w) / 639;
        h = ((dev_.height() - 1) * h) / 479;
    }
    add(x + 4, y + 1, w - 8, 1, r, g, b, a, true, su, sv, ou, ov);
    add(x + 2, y + 2, w - 4, 2, r, g, b, a, true, su, sv, ou, ov);
    add(x + 1, y + 4, w - 2, h - 8, r, g, b, a, true, su, sv, ou, ov);
    add(x + 2, bottom - 3, w - 4, 2, r, g, b, a, true, su, sv, ou, ov);
    add(x + 4, bottom - 1, w - 8, 1, r, g, b, a, true, su, sv, ou, ov);
}

void UIPrims::outline_rounded(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale,
                              float su, float sv, float ou, float ov)
{
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 639;
        y = ((dev_.height() - 1) * y) / 479;
        w = ((dev_.width() - 1) * w) / 639;
        h = ((dev_.height() - 1) * h) / 479;
    }
    const int right = x - 1 + w, bottom = y - 1 + h;
    const auto box = [&](int bx, int by, int bw, int bh) { add(bx, by, bw, bh, r, g, b, a, true, su, sv, ou, ov); };
    box(x + 4, y, w - 8, 1);
    box(x + 4, bottom, w - 8, 1);
    box(x, y + 4, 1, h - 8);
    box(right, y + 4, 1, h - 8);
    box(x + 2, y + 1, 2, 1);
    box(right - 3, y + 1, 2, 1);
    box(x + 2, bottom - 1, 2, 1);
    box(right - 3, bottom - 1, 2, 1);
    box(x + 1, y + 2, 1, 2);
    box(x + 1, bottom - 3, 1, 2);
    box(right - 1, y + 2, 1, 2);
    box(right - 1, bottom - 3, 1, 2);
}

void UIPrims::panel(int x, int y, int w, int h, uint32_t fr, uint32_t fg, uint32_t fb, int fa, uint32_t orr,
                    uint32_t og, uint32_t ob, int oa, bool no_scale, float su, float sv, float ou, float ov)
{
    if (!no_scale) {
        x = ((dev_.width() - 1) * x) / 639;
        y = ((dev_.height() - 1) * y) / 479;
        w = ((dev_.width() - 1) * w) / 639;
        h = ((dev_.height() - 1) * h) / 479;
    }
    fill_rounded(x, y, w, h, fr, fg, fb, fa, true, su, sv, ou, ov);
    outline_rounded(x, y, w, h, orr, og, ob, oa, true, 0, 0, 0, 0);
}

// The panel set (0x5e0 bytes), by panel i of 30 (floats unless said): +0 ticks to
// the next glow, +0x78 glow ticks left, +0xf0 glow strength, +0x168 brightness,
// +0x1e0 / +0x258 texture offset u / v, +0x2d0 v drift a tick, +0x348 the glow's
// kind (an int 0 or 1, read as a float), +0x3c0 byte: hovered, +0x3e0 hover flash,
// +0x458 int: hover sound, +0x4dc / +0x554 ints cleared by each draw; +0x4d0 int: the
// hovered panel, +0x4d4 int, +0x4d8 the set's clock.
void UIPrims::set_panel(int index, uint32_t set, float x, float y, float w, float h, bool no_scale, Colour fill,
                        Colour outline, float su, float sv)
{
    if (index >= 30)
        return;
    Memory& m = game_.mem;
    const uint32_t i4 = static_cast<uint32_t>(index) * 4;
    m.at<int32_t>(set + 0x4dc + i4) = 0;
    m.at<int32_t>(set + 0x554 + i4) = 0;
    // g_UIPanel_Effects (0x6ca1f8) is 1 and never written: the boxes are filled with
    // the texture, moved by the panel's offsets (the plain path is not ported)
    const float ou = m.at<float>(set + 0x1e0 + i4), ov = m.at<float>(set + 0x258 + i4);
    int ih = ftol(h), iw = ftol(w), iy = ftol(y), ix = ftol(x);
    if (!no_scale) {
        ix = ((dev_.width() - 1) * ix) / 639;
        iy = ((dev_.height() - 1) * iy) / 479;
        iw = ((dev_.width() - 1) * iw) / 639;
        ih = ((dev_.height() - 1) * ih) / 479;
    }
    fill_rounded(ix, iy, iw, ih, static_cast<uint32_t>(ftol(fill.r)), static_cast<uint32_t>(ftol(fill.g)),
                 static_cast<uint32_t>(ftol(fill.b)), ftol(fill.a), true, su, sv, ou, ov);
    outline_rounded(ix, iy, iw, ih, static_cast<uint32_t>(ftol(outline.r)), static_cast<uint32_t>(ftol(outline.g)),
                    static_cast<uint32_t>(ftol(outline.b)), ftol(outline.a), true, 0, 0, 0, 0);
    // the mouse on the panel (no button held, or one just pressed) starts its flash
    const float mx = static_cast<float>(m.at<int32_t>(0xa03b7c)); // g_LastMouseX
    const float my = static_cast<float>(m.at<int32_t>(0xa03b78)); // g_LastMouseY
    if (!(x < mx) || !(mx < x + w) || !(y < my) || !(my < y + h))
        return;
    const bool idle = !m.at<uint8_t>(0xa03b6a) && !m.at<uint8_t>(0xa03b5d) && !m.at<uint8_t>(0xa03b50);
    if (!idle && !m.at<uint8_t>(0xa03b3b)) // g_Mouse_AnyButtonPressed
        return;
    if (m.at<int32_t>(set + 0x4d0) == index || m.at<float>(set + 0x3e0 + i4) != 0.0f)
        return;
    m.at<int32_t>(set + 0x4d0) = index;
    m.at<float>(set + 0x3e0 + i4) = 1.0f;
    m.at<int32_t>(set + 0x458 + i4) = game_.crt.rand() % 5 + 1;
    m.at<uint8_t>(set + 0x3c0 + static_cast<uint32_t>(index)) = 1;
}

void UIPrims::set_reset(uint32_t set)
{
    Memory& m = game_.mem;
    for (uint32_t i = 0; i < 30; i++) {
        const uint32_t i4 = i * 4;
        m.at<float>(set + 0x1e0 + i4) = 0;
        m.at<float>(set + 0x258 + i4) = 0;
        m.at<float>(set + 0x0 + i4) = static_cast<float>(game_.crt.rand() % 1000);
        m.at<float>(set + 0xf0 + i4) = 0;
        m.at<float>(set + 0x168 + i4) = 0;
        m.at<float>(set + 0x2d0 + i4) = static_cast<float>(game_.crt.rand() % 10 + 1) / 30.0f;
        m.at<int32_t>(set + 0x4d0) = -1;
        m.at<int32_t>(set + 0x4d4) = -1;
        m.at<uint8_t>(set + 0x3c0 + i) = 0;
        m.at<float>(set + 0x3e0 + i4) = 0;
        m.at<float>(set + 0x4d8) = 0;
    }
}

void UIPrims::set_update(uint32_t set)
{
    Memory& m = game_.mem;
    m.at<float>(set + 0x4d8) = static_cast<float>(static_cast<double>(m.at<float>(set + 0x4d8)) + 0.003);
    const bool effects = m.at<uint8_t>(0x6ca1f8) != 0; // g_UIPanel_Effects
    for (uint32_t i = 0; i < 30; i++) {
        const uint32_t i4 = i * 4;
        float& flash = m.at<float>(set + 0x3e0 + i4);
        float& wait = m.at<float>(set + 0x0 + i4);
        float& glow = m.at<float>(set + 0x78 + i4);
        float& strength = m.at<float>(set + 0xf0 + i4);
        float& ou = m.at<float>(set + 0x1e0 + i4);
        float& ov = m.at<float>(set + 0x258 + i4);
        int32_t& kind = m.at<int32_t>(set + 0x348 + i4);
        if (0.0f < flash) {
            flash = static_cast<float>(static_cast<double>(flash) - 0.01);
            if (flash < 0.0f)
                flash = 0;
        }
        if (0.0f < glow) {
            if (strength < 1.0f)
                strength = static_cast<float>(static_cast<double>(strength) + 0.1);
            // +0x348 holds an int; the original compares it as a float with 0.0 and
            // with the float whose bits are 1 (1.4e-45)
            if (kind == 0)
                ov = static_cast<float>(game_.crt.rand() % 100 - 50) + ov;
            if (kind == 1)
                ou = static_cast<float>(game_.crt.rand() % 100 - 50) + ou;
        }
        if (0.0f < strength) {
            strength = static_cast<float>(static_cast<double>(strength) - 0.02);
            if (strength < 0.0f)
                strength = 0;
        }
        if (wait <= 0.0f) {
            if (glow <= 0.0f)
                wait = static_cast<float>(game_.crt.rand() % 1000 + 1000);
            else
                glow = glow - 1.0f;
        } else {
            wait = wait - 1.0f;
            if (wait == 0.0f) {
                glow = static_cast<float>(game_.crt.rand() % 50 + 50);
                kind = game_.crt.rand() % 2; // rand() is never negative
            }
        }
        ov = m.at<float>(set + 0x2d0 + i4) + ov;
        m.at<float>(set + 0x168 + i4) = static_cast<float>((effects ? 1.0 : 0.0) * static_cast<double>(strength) + 0.9);
    }
}

void UIPrims::add_triangle(int x1, int y1, int x2, int y2, int x3, int y3, uint32_t colour, float su, float sv,
                           float ou, float ov, bool no_scale)
{
    if (tris_.size() + 3 >= 3001)
        return;
    float u[3] = {0, 0, 0}, v[3] = {0, 0, 0};
    if (su != 0.0f) {
        u[0] = (static_cast<float>(x1) + ou) * su;
        v[0] = (static_cast<float>(y1) + ov) * sv;
        u[1] = (static_cast<float>(x2) + ou) * su;
        v[1] = (static_cast<float>(y2) + ov) * sv;
        u[2] = (static_cast<float>(x3) + ou) * su;
        v[2] = (static_cast<float>(y3) + ov) * sv;
    }
    if (!no_scale) {
        const int sw = dev_.width() - 1, sh = dev_.height() - 1;
        x1 = (sw * x1) / 639, x2 = (sw * x2) / 639, x3 = (sw * x3) / 639;
        y1 = (sh * y1) / 479, y2 = (sh * y2) / 479, y3 = (sh * y3) / 479;
    }
    const int xs[3] = {x1, x2, x3}, ys[3] = {y1, y2, y3};
    for (int k = 0; k < 3; k++) {
        TLVertex t;
        t.x = static_cast<float>(xs[k]);
        t.y = static_cast<float>(ys[k]);
        t.z = 1.0f;
        t.rhw = 0.5f;
        t.u = u[k];
        t.v = v[k];
        t.diffuse = colour;
        tris_.push_back(t);
    }
}

void UIPrims::draw_layer(int layer)
{
    tris_.clear();
    for (const Prim& p : prims_) {
        if (p.layer != layer)
            continue;
        // AddUIPrimitive never sets the bordered flag (+0x15): the corner-textured
        // path is not ported
        const int x1 = ftol(p.x), y1 = ftol(p.y), x2 = ftol(p.w + p.x), y2 = ftol(p.h + p.y);
        add_triangle(x1, y1, x2, y1, x2, y2, p.colour, p.su, p.sv, p.ou, p.ov, p.no_scale);
        add_triangle(x1, y1, x1, y2, x2, y2, p.colour, p.su, p.sv, p.ou, p.ov, p.no_scale);
    }
    // DrawTexturedTriangles_Cull(..., 0): SRCALPHA / INVSRCALPHA with each vertex's
    // alpha turned over (255 - a), Z off, the texture wrapped
    for (TLVertex& t : tris_)
        t.diffuse = (t.diffuse & 0x00ffffffu) | ((255u - (t.diffuse >> 24)) << 24);
    if (!tris_.empty()) {
        RenderState rs;
        rs.blend = true;
        rs.src = kSrcAlpha;
        rs.dst = kInvSrcAlpha;
        rs.z_enable = false;
        rs.z_write = false;
        rs.linear = true;
        rs.clamp = false;
        const Texture* tex = fill_texture && fill_texture->loaded ? &fill_texture->tex : nullptr;
        dev_.draw(rs, tex, tris_.data(), static_cast<int>(tris_.size()));
    }
    const int view = game_.mem.at<int32_t>(0x99c008); // g_CurrentViewMode
    if (view < 1 || view > 11 || layer == 3)
        prims_.clear();
}

void UIPrims::draw_polygon(int x, int y, int w, int h, int r, int g, int b, int a, float t, int kind)
{
    // DrawPolygon (0x4a1360)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x6ca1f8) == 0) // g_UIPanel_Effects
        return;
    if (r < 2 && g < 2 && b < 2)
        return;
    const float strength = kind == 0 ? 10.0f : t; // checked against 0.8 at the end
    const int SW = dev_.width(), SH = dev_.height();
    const int X = ((SW - 1) * x) / 0x27f, Y = ((SH - 1) * y) / 0x1df;
    const int Wd = ((SW - 1) * w) / 0x27f, Hd = ((SH - 1) * h) / 0x1df;
    const float fw = static_cast<float>(Wd), fh = static_cast<float>(Hd);
    std::vector<TLVertex> list;
    // UpdatePhysics (0x4a0eb0): a line's two ends (truncated to whole pixels), z -1,
    // rhw 0.5
    auto line = [&](float x1, float y1, uint32_t c1, float x2, float y2, uint32_t c2) {
        TLVertex u, v;
        u.x = static_cast<float>(ftol(x1));
        u.y = static_cast<float>(ftol(y1));
        u.z = -1.0f;
        u.rhw = 0.5f;
        u.diffuse = c1;
        v.x = static_cast<float>(ftol(x2));
        v.y = static_cast<float>(ftol(y2));
        v.z = -1.0f;
        v.rhw = 0.5f;
        v.diffuse = c2;
        list.push_back(u);
        list.push_back(v);
    };
    auto argb = [&](int rr, int gg, int bb) {
        return ((static_cast<uint32_t>(a) << 8 | static_cast<uint32_t>(rr)) << 8 | static_cast<uint32_t>(gg)) << 8 |
               static_cast<uint32_t>(bb);
    };
    const float full_w = static_cast<float>((SW * 0x27f - 0x27f) / 0x27f);
    const float full_h = static_cast<float>((SH * 0x1df - 0x1df) / 0x1df);
    const uint8_t blink = m.at<uint8_t>(0x99c55d); // g_UI_Blink200
    float& cx0 = m.at<float>(0x8d60b8); // g_DrawPolygon_CornerX .. _3, CornerY .. _3
    float& cx1 = m.at<float>(0x8d60bc);
    float& cx2 = m.at<float>(0x8d60c0);
    float& cx3 = m.at<float>(0x8d60c4);
    float& cy0 = m.at<float>(0x8d60c8);
    float& cy1 = m.at<float>(0x8d60cc);
    float& cy2 = m.at<float>(0x8d60d0);
    float& cy3 = m.at<float>(0x8d60d4);
    switch (kind) {
    case 0:
        // every 4th row: lit within 0.1 of t, fading at the top and bottom tenth; the
        // line fades in over its first and out over its last sixth
        for (float i = 0; i < fh; i += 4.0f) {
            float f;
            const float d = static_cast<float>(std::fabs(static_cast<double>(t - i / fh)));
            if (d < 0.1f) {
                f = (0.1f - d) / 0.1f;
                const float edge = fh * 0.1f;
                if (i < edge)
                    f = f / (edge / i);
                if (fh - edge < i)
                    f = ((fh - i) / edge) * f;
            } else {
                f = 0;
            }
            if (!(f < 0.1)) {
                const uint32_t c = argb(ftol(static_cast<float>(r) * f / 2.0f), ftol(static_cast<float>(g) * f / 2.0f),
                                        ftol(static_cast<float>(b) * f / 2.0f));
                const uint32_t clear = static_cast<uint32_t>(a) << 24;
                const int sixth = Wd / 6;
                const float yy = static_cast<float>(Y) + i;
                const int x1 = sixth + X;
                line(static_cast<float>(X), yy, clear, static_cast<float>(x1), yy, c);
                const float x2 = static_cast<float>((X - sixth) + Wd);
                line(static_cast<float>(x1), yy, c, x2, yy, c);
                line(x2, yy, c, static_cast<float>(X + Wd), yy, clear);
            }
        }
        break;
    case 1: {
        // a point walking round the box (a quarter of t to each edge), a cross hair
        // over the screen through it and a square round it pulsing with sin(t * 31.415)
        float px, py;
        if (t < 0.25) {
            px = fw * t * 4.0f + static_cast<float>(X);
            py = static_cast<float>(Y);
        } else if (t < 0.5) {
            px = static_cast<float>(X) + fw;
            py = static_cast<float>((static_cast<double>(t) - 0.25) * fh * 4.0 + static_cast<double>(Y));
        } else if (!(t < 0.5) && t < 0.75) {
            px = static_cast<float>((static_cast<double>(static_cast<float>(X) + fw)) -
                                    (static_cast<double>(t) - 0.5) * fw * 4.0);
            py = static_cast<float>(Y) + fh;
        } else if (!(t < 0.75) && t < 1.0f) {
            px = static_cast<float>(X);
            py = static_cast<float>(static_cast<double>(static_cast<float>(Y) + fh) -
                                    (static_cast<double>(t) - 0.75) * fh * 4.0);
        } else {
            px = 0;
            py = 0;
        }
        const uint32_t c = argb(ftol(r / 1.2), ftol(g / 1.2), ftol(b / 1.2));
        const int s = ftol(std::sin(static_cast<double>(t) * 31.415000000000003) * 5.0) + 10;
        line(px, 0, c, px, full_h, c);
        line(0, py, c, full_w, py, c);
        const float fs = static_cast<float>(s);
        const float top = py - fs, left = px - fs, right = fs + px, bottom = fs + py;
        line(left, top, c, right, top, c);
        line(left, bottom, c, right, bottom, c);
        line(left, top, c, left, bottom, c);
        line(right, top, c, right, bottom, c);
        break;
    }
    case 2: {
        // the box's four edges as lines over the whole screen, moving in from 100 px
        // out by t = 0.5 (brightening), then blinking
        int rr, gg, bb, off;
        if (t < 0.5) {
            rr = ftol(static_cast<float>(r) * t * 2.0f);
            gg = ftol(static_cast<float>(g) * t * 2.0f);
            bb = ftol(static_cast<float>(b) * t * 2.0f);
            off = ftol((0.5 - static_cast<double>(t)) * 200.0);
        } else if (blink) {
            rr = r, gg = g, bb = b, off = 0;
        } else {
            rr = gg = bb = 0, off = 0;
        }
        const uint32_t c = argb(rr, gg, bb);
        float lx = static_cast<float>(X - off);
        line(lx, 0, c, lx, full_h, c);
        lx = static_cast<float>(X + off + Wd);
        line(lx, 0, c, lx, full_h, c);
        line(0, static_cast<float>(Y - off), c, full_w, static_cast<float>(Y - off), c);
        const float ly = static_cast<float>(off + Y + Hd);
        line(0, ly, c, full_w, ly, c);
        break;
    }
    case 3: {
        // the corners' 20 px marks closing in from 100 px out by t = 0.5, then
        // blinking
        const float o = t < 0.5 ? static_cast<float>((0.5 - static_cast<double>(t)) * 200.0) : 0.0f;
        cx0 = cx3 = static_cast<float>(X) - o;
        cy0 = cy1 = static_cast<float>(Y) - o;
        cx1 = cx2 = static_cast<float>(X + Wd) + o;
        cy2 = cy3 = static_cast<float>(Y + Hd) + o;
        const uint32_t c = argb(r, g, b);
        if (blink || t < 0.5) {
            line(cx0 - 20.0f, cy0, c, cx0, cy0, c);
            line(cx0, cy0 - 20.0f, c, cx0, cy0, c);
            line(cx1 + 20.0f, cy1, c, cx1, cy1, c);
            line(cx1, cy1 - 20.0f, c, cx1, cy1, c);
        }
        if (blink || t < 0.5) {
            line(cx2 + 20.0f, cy2, c, cx2, cy2, c);
            line(cx2, cy2 + 20.0f, c, cx2, cy2, c);
            line(cx3 - 20.0f, cy3, c, cx3, cy3, c);
            line(cx3, cy3 + 20.0f, c, cx3, cy3, c);
        }
        break;
    }
    case 4: {
        // each edge flying in from 300 px out by t = 0.5 (the corners' mix, doubled),
        // then blinking
        const float k = 0.5f - t;
        float lx, ty, rx, by;
        const float fx = static_cast<float>(X);
        if (!(t < 0.5)) {
            ty = static_cast<float>(Y);
            rx = static_cast<float>(X + Wd);
            by = static_cast<float>(Hd + Y);
            lx = fx;
        } else {
            lx = fx * t + static_cast<float>(X - 300) * k;
            lx = lx + lx;
            ty = static_cast<float>(Y) * t + static_cast<float>(Y - 300) * k;
            ty = ty + ty;
            rx = static_cast<float>(X + Wd) * t + static_cast<float>(X + Wd + 300) * k;
            rx = rx + rx;
            by = static_cast<float>(Hd + Y) * t + static_cast<float>(Wd + 300 + Y) * k; // the original's w
            by = by + by;
        }
        const float right_edge = static_cast<float>(X + Wd), bottom_edge = static_cast<float>(Hd + Y);
        if (blink || t < 0.5) {
            const uint32_t c = argb(r, g, b);
            line(lx, static_cast<float>(Y), c, fw + lx, static_cast<float>(Y), c);
            line(right_edge, ty, c, right_edge, fh + ty, c);
            line(rx, bottom_edge, c, rx - fw, bottom_edge, c);
            line(fx, by, c, fx, by - fh, c);
        }
        break;
    }
    case 5: {
        // the box moving and growing from the last drawn one (g_DrawPolygon_Last*)
        const int lx = m.at<int32_t>(0x934db0), ly = m.at<int32_t>(0x934db4);
        const int lw = m.at<int32_t>(0x934db8), lh = m.at<int32_t>(0x934dbc);
        const float k = 1.0f - t;
        const uint32_t c = argb(r, g, b);
        const float ty = static_cast<float>(Y) * t;
        const float top = static_cast<float>(ly) * k + ty;
        const float rt = static_cast<float>(X + Wd) * t;
        const float lt = static_cast<float>(X) * t;
        line(static_cast<float>(lx) * k + lt, top, c, static_cast<float>(lw + lx) * k + rt, top, c);
        const float bt = static_cast<float>(Hd + Y) * t;
        const float right = static_cast<float>(lw + lx) * k + rt;
        line(right, static_cast<float>(ly) * k + ty, c, right, static_cast<float>(lh + ly) * k + bt, c);
        const float bottom = static_cast<float>(lh + ly) * k + bt;
        line(static_cast<float>(lw + lx) * k + rt, bottom, c, static_cast<float>(lx) * k + lt, bottom, c);
        const float left = static_cast<float>(lx) * k + lt;
        line(left, static_cast<float>(lh + ly) * k + bt, c, left, static_cast<float>(ly) * k + ty, c);
        break;
    }
    default:
        break;
    }
    // DrawVertexArray (0x4fe4c0)(list, n, no z, additive)
    if (!list.empty()) {
        RenderState rs;
        rs.blend = true;
        rs.src = kOne;
        rs.dst = kOne;
        rs.z_enable = false;
        rs.z_write = false;
        dev_.draw_lines(rs, nullptr, list.data(), static_cast<int>(list.size()));
    }
    if (kind != 0 && 0.8 < strength) {
        m.at<int32_t>(0x934db0) = X; // g_DrawPolygon_LastX .. LastH
        m.at<int32_t>(0x934db4) = Y;
        m.at<int32_t>(0x934db8) = Wd;
        m.at<int32_t>(0x934dbc) = Hd;
    }
}

} // namespace ig2::ui
