// The screens' opening effect: the laser boxes (UI_DrawLaserBox 0x49bba0) with their
// fading edges (DrawFadingHLine 0x49ba00, DrawFadingVLine 0x49bad0) and the sparks
// they throw (UISpark_Spawn10 0x49b8f0, UISpark_Draw 0x49b690; UISpark_Tick is
// ui_box_tick's). The sparks are the original's 1500 records in the game's memory
// image (0x8e60e8, 0x20 bytes: x, y, vx, vy as floats in 640 x 480 units, r, g, b as
// ints, the active byte); the boxes draw from the game's rand().
#pragma once

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Assets;
class Draw2D;

// UI_DrawLaserBox(x, y, w, h, r, g, b, t): the box (640 x 480 units) being cut at
// stage t (0..1) from the laser's origin (g_UILaserBox_OriginX / Y 0x8f6e78 /
// 0x8f6e74): four points run along the edges (the top one right, the right one down,
// the bottom one left, the left one up), each with a fading line behind it, three
// beams from the origin (a line list, additive, the colour jittered by rand() % 15),
// a flare (laservago.bmp, additive) and 10 sparks. It fades in below t 0.1 and out
// above 0.9.
void ui_laser_box(Game& game, Draw2D& draw, Assets& assets, int x, int y, int w, int h, int r, int g, int b, float t);

// UISpark_Draw: each active spark as five additive dots, the middle one in its colour
// and the four round it (right, below, left, above) in half of it.
void ui_spark_draw(Game& game, Draw2D& draw);

} // namespace ig2::ui
