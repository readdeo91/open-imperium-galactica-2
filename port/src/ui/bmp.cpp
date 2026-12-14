#include "ui/bmp.h"

#include <cstring>

namespace ig2::ui {

namespace {

uint32_t u32(const std::vector<uint8_t>& b, std::size_t p)
{
    uint32_t v = 0;
    std::memcpy(&v, b.data() + p, 4);
    return v;
}
uint16_t u16(const std::vector<uint8_t>& b, std::size_t p)
{
    uint16_t v = 0;
    std::memcpy(&v, b.data() + p, 2);
    return v;
}

} // namespace

std::optional<Image> decode_bmp(const std::vector<uint8_t>& b)
{
    if (b.size() < 54 || b[0] != 'B' || b[1] != 'M')
        return std::nullopt;
    const uint32_t bits_at = u32(b, 10);
    const uint32_t hdr = u32(b, 14);
    if (hdr < 40)
        return std::nullopt;
    const int32_t w = static_cast<int32_t>(u32(b, 18));
    int32_t h = static_cast<int32_t>(u32(b, 22));
    const uint16_t bpp = u16(b, 28);
    const uint32_t compression = u32(b, 30);
    uint32_t colours = u32(b, 46);
    const bool top_down = h < 0;
    if (top_down)
        h = -h;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || (compression != 0 && compression != 3))
        return std::nullopt;
    if (bpp == 8 && colours == 0)
        colours = 256;
    const std::size_t pal_at = 14 + hdr;
    const std::size_t stride = ((static_cast<std::size_t>(w) * bpp + 31) / 32) * 4;
    if (bits_at + stride * static_cast<std::size_t>(h) > b.size())
        return std::nullopt;
    // 16-bit: 5-5-5 unless the masks (BI_BITFIELDS) say 5-6-5
    bool rgb565 = false;
    if (bpp == 16 && compression == 3 && b.size() >= pal_at + 12)
        rgb565 = u32(b, pal_at + 4) == 0x7e0;
    Image im;
    im.w = w;
    im.h = h;
    im.rgba.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 255);
    for (int y = 0; y < h; y++) {
        const std::size_t row = bits_at + stride * static_cast<std::size_t>(top_down ? y : h - 1 - y);
        for (int x = 0; x < w; x++) {
            uint8_t* o = im.px(x, y);
            switch (bpp) {
            case 8: {
                const uint8_t i = b[row + static_cast<std::size_t>(x)];
                const std::size_t p = pal_at + static_cast<std::size_t>(i) * 4;
                if (i < colours && p + 3 <= b.size()) {
                    o[0] = b[p + 2];
                    o[1] = b[p + 1];
                    o[2] = b[p];
                } else
                    o[0] = o[1] = o[2] = 0;
                break;
            }
            case 16: {
                const uint16_t v = u16(b, row + static_cast<std::size_t>(x) * 2);
                if (rgb565) {
                    o[0] = static_cast<uint8_t>(((v >> 11) & 31) * 255 / 31);
                    o[1] = static_cast<uint8_t>(((v >> 5) & 63) * 255 / 63);
                } else {
                    o[0] = static_cast<uint8_t>(((v >> 10) & 31) * 255 / 31);
                    o[1] = static_cast<uint8_t>(((v >> 5) & 31) * 255 / 31);
                }
                o[2] = static_cast<uint8_t>((v & 31) * 255 / 31);
                break;
            }
            case 24:
            case 32: {
                const std::size_t p = row + static_cast<std::size_t>(x) * (bpp / 8);
                o[0] = b[p + 2];
                o[1] = b[p + 1];
                o[2] = b[p];
                break;
            }
            default:
                return std::nullopt;
            }
        }
    }
    return im;
}

} // namespace ig2::ui
