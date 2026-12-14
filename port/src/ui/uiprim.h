// The 2D primitive queue of the screens (AddUIPrimitive 0x49ae20, UIPrim_DrawLayer
// 0x49a420) and what queues into it: the rounded boxes (UI_FillRoundedRect 0x499350,
// UI_DrawRoundedRectOutline 0x499560, UI_DrawPanel 0x4998e0) and the panel sets'
// glowing panels (UIPanel_Draw 0x4a25a0, UIPanelSet_Reset 0x4a2950,
// UIPanelSet_Update 0x4a29f0).
//
// The queue is the screens' own; the panel sets are the original's globals in the
// game's memory image (their animation draws from the game's rand(), as the
// original's does).
#pragma once

#include "ui/assets.h"
#include "ui/device.h"

#include <cstdint>
#include <vector>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class UIPrims {
public:
    UIPrims(Game& game, Device& dev) : game_(game), dev_(dev) {}

    // g_LastLoadedTextureID: the texture the queue's boxes are filled with (each
    // screen's set-up loads one, the starmap textures\design_screen\dt.bmp)
    TextureRecord* fill_texture = nullptr;

    // AddUIPrimitive(x, y, w, h, r, g, b, a, noScale, scale u, scale v, offset u,
    // offset v): a box of the current layer (g_UIPrim_Layer 0x6d1718), at most 500.
    // The colour is ((a << 8 | r) << 8 | g) << 8 | b.
    void add(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale, float su = 0,
             float sv = 0, float ou = 0, float ov = 0);
    // UI_FillRoundedRect and UI_DrawRoundedRectOutline: the box as 5 and 12 boxes.
    void fill_rounded(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale, float su,
                      float sv, float ou, float ov);
    void outline_rounded(int x, int y, int w, int h, uint32_t r, uint32_t g, uint32_t b, int a, bool no_scale, float su,
                         float sv, float ou, float ov);
    // UI_DrawPanel(x, y, w, h, fill r g b a, outline r g b a, noScale, texture u v u v)
    void panel(int x, int y, int w, int h, uint32_t fr, uint32_t fg, uint32_t fb, int fa, uint32_t orr, uint32_t og,
               uint32_t ob, int oa, bool no_scale, float su = 0, float sv = 0, float ou = 0, float ov = 0);

    struct Colour {
        float r, g, b, a;
    };
    // UIPanel_Draw(index, panel set, x, y, w, h, noScale, fill, outline, scale u, v).
    void set_panel(int index, uint32_t set, float x, float y, float w, float h, bool no_scale, Colour fill,
                   Colour outline, float su, float sv);
    void set_reset(uint32_t set);  // UIPanelSet_Reset
    void set_update(uint32_t set); // UIPanelSet_Update

    // UIPrim_DrawLayer(layer): the layer's boxes, filled with fill_texture; the
    // queue is emptied after layer 3 (and after every layer on screens above 11).
    void draw_layer(int layer);

    // DrawPolygon (0x4a1360)(x, y, w, h, r, g, b, a, .., t, .., kind): a panel's effect
    // lines in 640 x 480 units, drawn at once (additive): kind 0 a band of lines
    // sweeping down at t; 1 a cross hair walking round the box; 2 the box's edges
    // stretched over the screen; 3 the corners closing in; 4 the edges flying in; 5
    // the box growing from the last one. Only with g_UIPanel_Effects, and not when r,
    // g and b are all below 2. The other colour arguments are not read.
    void draw_polygon(int x, int y, int w, int h, int r, int g, int b, int a, float t, int kind);

private:
    struct Prim {
        float x, y, w, h;
        uint32_t colour;
        uint8_t layer;
        bool bordered;
        float su, sv, ou, ov;
        bool no_scale;
    };
    void add_triangle(int x1, int y1, int x2, int y2, int x3, int y3, uint32_t colour, float su, float sv, float ou,
                      float ov, bool no_scale);
    Game& game_;
    Device& dev_;
    std::vector<Prim> prims_;
    std::vector<TLVertex> tris_; // g_UIPrim_TriVerts
};

} // namespace ig2::ui
