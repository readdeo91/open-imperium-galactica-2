#include "ui/text.h"

#include "core/game.h"
#include "core/memory.h"

#include <cstring>
#include <vector>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

} // namespace

void Text::draw(const char* text, int x, int y, int length, int font, int flags, int colour)
{
    Memory& m = game_.mem;
    if (colour == 0 || !text || text[0] == 0 || colour < 0 || colour > 0x2a)
        return;
    if (length == 0)
        length = static_cast<int>(std::strlen(text));
    const bool skip_empty = (flags >> 2) & 1;
    const int mult = m.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    if (mult == 0)
        return;
    font %= 8; // (the original asserts 1..4 and goes on)
    // the character map, built once (g_Font_CharMapBuilt): each character of the glyph
    // order string (g_Font_GlyphOrder, the Hungarian one for g_Language 4) is its glyph
    // number; every other character is glyph 0x4c
    if (m.at<int32_t>(0x830bc4) == 0) {
        const uint32_t order = m.at<int32_t>(0x6d2c60) == 4 ? 0x6bcc44u : 0x6bcba0u;
        m.at<int32_t>(0x830bc4) = 1;
        for (uint32_t c = 0; c < 256; c++)
            m.at<uint8_t>(0x830a64 + c) = 0x4c;
        uint8_t g = 0;
        for (uint32_t i = 0; m.at<uint8_t>(order + i) != 0; i++, g++)
            m.at<uint8_t>(0x830a64 + m.at<uint8_t>(order + i)) = g;
    }
    int n = static_cast<int>(std::strlen(text));
    if (length >= 200)
        return;
    if (skip_empty && text[0] == 0)
        return;
    const uint32_t f4 = static_cast<uint32_t>(font) * 4;
    const int cw = m.at<int32_t>(0x6d2c7c + f4), ch = m.at<int32_t>(0x6d2c90 + f4);
    const int cell_w = m.at<int32_t>(0x6d2ca4 + f4), cell_h = m.at<int32_t>(0x6d2cb8 + f4);
    const int top = m.at<int32_t>(0x6d2ccc + f4), per_row = m.at<int32_t>(0x6d2ce0 + f4);
    if (n > length)
        n = length;
    // n + 1 bytes are copied: a cut text keeps its next character (the loop below
    // stops at `length` first)
    std::vector<char> buf(static_cast<std::size_t>(n) + 1 + 200, 0);
    std::memcpy(buf.data(), text, static_cast<std::size_t>(n) + 1);
    const int align = flags & 3;
    if (align == 3) {
        x -= (cw * n) / 2;
        length = n;
    }
    if (align == 1 && n < length) {
        const int pad = ((length - n) * cw) / 2;
        m.at<int32_t>(0x830b64) = pad; // g_DrawText_Index
        x += pad;
        length = n;
    }
    if (align == 2 && n < length) {
        x += (length - n) * cw;
        length = n;
    }
    if ((flags >> 3) & 1) {
        const int sw = dev_.width() - 1;
        // the viewport in 640 units (all four by the width, as the original does)
        const int left = (m.at<int32_t>(0x993a30) * 639) / sw, right = (m.at<int32_t>(0x993a2c) * 639) / sw;
        const int vtop = (m.at<int32_t>(0x993a60) * 639) / sw, vbottom = (m.at<int32_t>(0x993a5c) * 639) / sw;
        int end = cw * length + x - 1;
        // characters left of the viewport are dropped from the front
        while (length > 0) {
            if (cw + x - 1 >= left) {
                // and those right of it from the back
                while (length > 0 && end - cw + 1 > right) {
                    buf[static_cast<std::size_t>(length)] = 0;
                    length--;
                    end -= cw;
                }
                break;
            }
            if (buf[0] != 0)
                for (int i = 0; i < length && buf[static_cast<std::size_t>(i)] != 0; i++)
                    buf[static_cast<std::size_t>(i)] = buf[static_cast<std::size_t>(i) + 1];
            x += cw;
            length--;
        }
        if (end < left || x > right || ch + y - 1 < vtop || y > vbottom)
            return;
    }
    if (!font_made_) {
        font_made_ = true;
        Assets::UIImage* u = assets_.ui_image(m, 0x54); // charset
        Image im;
        im.w = 256;
        im.h = 256;
        im.rgba.assign(256 * 256 * 4, 0);
        if (u)
            for (int yy = 0; yy < 256 && yy < u->img.h; yy++)
                for (int xx = 0; xx < 256 && xx < u->img.w; xx++)
                    std::memcpy(im.px(xx, yy), u->img.px(xx, yy), 4);
        font_ = dev_.create_texture(im);
    }
    uint32_t r, g, b;
    if (m.at<uint8_t>(0x934da5)) { // g_DrawText_UseRgb
        m.at<uint8_t>(0x934da5) = 0;
        r = m.at<uint8_t>(0x8f6e84), g = m.at<uint8_t>(0x8f6e85), b = m.at<uint8_t>(0x8f6e86);
    } else {
        const uint32_t c = static_cast<uint32_t>(colour) * 4;
        r = m.at<uint8_t>(0x6bb328 + c), g = m.at<uint8_t>(0x6bb329 + c), b = m.at<uint8_t>(0x6bb32a + c);
    }
    const auto sc = [&](uint32_t v) { return static_cast<uint32_t>(static_cast<int>(v) * mult / 100); };
    const uint32_t diffuse = (((sc(r) | 0xffffff00u) << 8 | sc(g)) << 8) | sc(b);
    const bool half_texel = m.at<uint8_t>(0xa9ac13) != 0; // g_Render_HalfTexelFix
    const float sw = static_cast<float>(dev_.width() - 1), sh = static_cast<float>(dev_.height() - 1);
    std::vector<TLVertex> v;
    std::vector<uint16_t> idx;
    int& i = m.at<int32_t>(0x830b64); // g_DrawText_Index
    for (i = 0; i < length; i++) {
        const uint8_t c = static_cast<uint8_t>(buf[static_cast<std::size_t>(i)]);
        if (c == 0)
            break;
        if (c != ' ') {
            const int glyph = m.at<uint8_t>(0x830a64 + c);
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const float w = static_cast<float>((fx + static_cast<float>(cw)) - fx);
            const float h = static_cast<float>((fy + static_cast<float>(ch)) - fy);
            // x87: the product and quotient in extended precision, stored as a float
            const auto px640 = [](float a, float s, double d) {
                return static_cast<float>(ftol(static_cast<float>(static_cast<double>(a) * s / d)));
            };
            const float wpx = px640(w, sw, 639.0), hpx = px640(h, sh, 479.0);
            const float left = px640(fx, sw, 639.0), topy = px640(fy, sh, 479.0);
            const float right = wpx + left, bottom = hpx + topy;
            float u0 = static_cast<float>((glyph % per_row) * cell_w) / 256.0f;
            float v0 = static_cast<float>((glyph / per_row) * cell_h + top) / 256.0f;
            float u1, v1;
            if (half_texel) {
                u1 = static_cast<float>(static_cast<float>(cw - 1) / (wpx - 1.0f) * wpx / 256.0f + u0);
                v1 = static_cast<float>(static_cast<float>(ch - 1) / (hpx - 1.0f) * hpx / 256.0f + v0);
                u0 = static_cast<float>(u0 + 0.001953125);
                v0 = static_cast<float>(v0 + 0.001953125);
                u1 = static_cast<float>(u1 + 0.001953125);
                v1 = static_cast<float>(v1 + 0.001953125);
            } else {
                u1 = static_cast<float>(cw) / 256.0f + u0;
                v1 = static_cast<float>(ch) / 256.0f + v0;
            }
            const uint16_t base = static_cast<uint16_t>(v.size());
            const float px[4] = {left, right, left, right}, py[4] = {topy, topy, bottom, bottom};
            const float pu[4] = {u0, u1, u0, u1}, pv[4] = {v0, v0, v1, v1};
            for (int k = 0; k < 4; k++) {
                TLVertex t;
                t.x = px[k];
                t.y = py[k];
                t.z = 0.5f;
                t.rhw = 0.5f;
                t.diffuse = diffuse;
                t.u = pu[k];
                t.v = pv[k];
                v.push_back(t);
            }
            for (int k : {0, 1, 2, 1, 2, 3})
                idx.push_back(static_cast<uint16_t>(base + k));
        }
        x += cw;
    }
    if (idx.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = false;
    rs.z_write = false;
    rs.linear = false;
    rs.clamp = true;
    dev_.draw_indexed(rs, &font_, v.data(), idx.data(), static_cast<int>(idx.size()));
}

} // namespace ig2::ui
