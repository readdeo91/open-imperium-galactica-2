// The 2D drawing of the screens: pictures of the UI image table drawn as textured
// quads (DrawTiledBackground 0x5103e0) and the sprite tables' frames
// (Sprite_DrawFrameClippedBlend 0x497970). Coordinates are the original's 640x480
// units, scaled to the screen.
#pragma once

#include "ui/assets.h"
#include "ui/device.h"

#include <cstdint>

namespace ig2 {
class Memory;
}

namespace ig2::ui {

class Draw2D {
public:
    Draw2D(Device& dev, Assets& assets, Memory& mem) : dev_(dev), assets_(assets), mem_(mem) {}
    Device& device() { return dev_; }

    // DrawTiledBackground(image, sx, sy, dx, dy, w, h, _, blend, colour): the w x h
    // rectangle at (sx, sy) of UI image `image` to (dx, dy). Z off; with blend the
    // texture's black is keyed out and it is alpha-blended (SRCALPHA / INVSRCALPHA);
    // `colour` is the vertices' diffuse colour. The original cuts the picture into
    // 64x64 textures; one quad over the whole picture draws the same pixels.
    void tiled(int image, int sx, int sy, int dx, int dy, int w, int h, bool blend, uint32_t colour = 0xffffffff);

    // UIImage_DrawFullscreen (0x496fe0)(image, colour): DrawTiledBackground of the
    // screen's size (g_ScreenWidth x g_ScreenHeight) in screen pixels (not scaled
    // from 640x480), where the picture has tiles. (The original draws nothing for a
    // picture not loaded; the port loads pictures on first use.) The captured
    // screens (UI_CaptureScreenToImage) are the screen's size.
    void fullscreen(int image, uint32_t colour);

    // Sprite_DrawFrameClippedBlend(id, frame, x, y): frame `frame` (from 1) of sprite
    // `id` of the screen's sprite table `table` (ids from 1000 on: the shared table,
    // g_SharedSpriteTable 0x6d2d08). Table records (0x38 bytes): +0 x, +4 y of the first
    // frame, +0x10 width, +0x14 height, +0x18 / +0x1c step to the next frame across /
    // down, +0x20 frames a row, +0x24 UI image. Clipped to the viewport, blended.
    void sprite_frame(uint32_t table, int id, int frame, int x, int y);

    // DrawColoredBox (0x46d750)(x, y, w, h, colour, noScale): a solid quad in colour
    // table entry `colour` scaled by g_ColorIntensityMultiplier, Z off, no texture
    // (the blend state is set but blending is off). Without noScale the box is in
    // 640x480 units, scaled with (W - 1) / 639 and (H - 1) / 479.
    void colored_box(int x, int y, int w, int h, int colour, bool no_scale);

    // DrawBox (0x46dee0)(x, y, w, h, colour, alpha, noScale): as DrawColoredBox but
    // alpha-blended (SRCALPHA / INVSRCALPHA) with `alpha`.
    void box(int x, int y, int w, int h, int colour, int alpha, bool no_scale);

    // DrawColoredRect (0x46e2c0)(x, y, w, h, argb, unused, noScale): a quad in the colour
    // `argb` as it is, alpha-blended (SRCALPHA / INVSRCALPHA), Z off, no texture;
    // without noScale in 640x480 units
    void colored_rect(int x, int y, int w, int h, uint32_t argb, bool no_scale);

    // DrawLine2D (0x498a50)(x1, y1, x2, y2, colour, intensity): a line in 640x480 units
    // (x1, x2 and, a bug kept, y1 scaled with (W - 1) / 639; y2 with (H - 1) / 479),
    // clipped to g_Viewport_*, colour table entry ftol(colour) times intensity / 256
    // with intensity as alpha, additive (ONE / ONE), Z off.
    void line(float x1, float y1, float x2, float y2, float colour, uint32_t intensity);

    // DrawDot (0x46ce90)(x, y, r, g, b, additive): a triangle of g_Render_DotSize at
    // (x, y) in 640x480 units (scaled with (W - 1) / 639, (H - 1) / 479), opaque
    // colour (r, g, b), Z off, no texture; additive (ONE / ONE) when `additive`.
    // DrawDot_Opaque is the call with additive 0.
    void dot(int x, int y, uint32_t r, uint32_t g, uint32_t b, bool additive);

    // the viewport (g_Viewport_Left..Bottom) in screen pixels; the whole screen here
    int view_left = 0, view_top = 0, view_right = 639, view_bottom = 479;

private:
    Device& dev_;
    Assets& assets_;
    Memory& mem_;
};

} // namespace ig2::ui
