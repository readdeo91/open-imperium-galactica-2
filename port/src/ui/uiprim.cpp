#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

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

} // namespace ig2::ui
