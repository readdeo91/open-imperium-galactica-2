// The screens' text: DrawText (0x46e620), the charset UI image (54) drawn glyph by
// glyph as textured quads.
#pragma once

#include "ui/assets.h"
#include "ui/device.h"

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Text {
public:
    Text(Game& game, Device& dev, Assets& assets) : game_(game), dev_(dev), assets_(assets) {}

    // DrawText(text, x, y, length, font, flags, colour), in 640x480 units:
    // - length: the characters drawn (0: the text's length); 200 or more draws nothing;
    // - font 1..4: the glyph tables g_Font_CharWidth .. g_Font_GlyphsPerRow (0x6d2c7c..);
    // - flags: & 3 is the alignment (0 left from x; 1 centred in a field of `length`
    //   characters; 2 right-aligned in it; 3 centred on x), 4 draws nothing for an
    //   empty text, 8 clips whole characters to the viewport (g_Viewport_*);
    // - colour 1..42: g_ColourTable (0x6bb328), unless g_DrawText_UseRgb asks for
    //   g_DrawText_Rgb; scaled by g_ColorIntensityMultiplier / 100 (0 draws nothing).
    // Additive (ONE / ONE), point sampled, the texture clamped, Z off.
    void draw(const char* text, int x, int y, int length, int font, int flags, int colour);

private:
    Game& game_;
    Device& dev_;
    Assets& assets_;
    Texture font_; // g_DrawText_FontTexture: the charset's top-left 256 x 256
    bool font_made_ = false;
};

} // namespace ig2::ui
