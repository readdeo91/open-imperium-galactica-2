// Windows bitmaps (.bmp) from the game's archives, decoded to RGBA.
//
// The original reads them with ReadBitmapFromBuffer (a DIB in memory) and hands the
// bits to StretchDIBits (textures, TextureRecord_SetSlotFromDIB) or LoadImageA (the UI
// images). Both take 8-bit palettized, 16-, 24- and 32-bit bottom-up DIBs.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace ig2::ui {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba; // w * h * 4, top row first
    uint8_t* px(int x, int y) { return rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4; }
    const uint8_t* px(int x, int y) const { return rgba.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4; }
};

// Alpha is 255 everywhere. Returns nothing when the bytes are not a bitmap it reads.
std::optional<Image> decode_bmp(const std::vector<uint8_t>& file);

} // namespace ig2::ui
