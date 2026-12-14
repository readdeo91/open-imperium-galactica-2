// The animated selection boxes of the screens: UIBox_Tick (0x4a2c40, with
// UISpark_Tick 0x49b800) and DrawUIBox_Type2 (0x49dcf0, drawn with DrawRotoSprite
// 0x4fdce0). Their state is the original's globals in the game's memory image.
#pragma once

#include <cstdint>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Device;

// UIBox_Tick (0x4a2c40), once a UI tick whatever the view: the sparks move; on a view
// change boxes 2..4 are reset (shown at 0, 0, 1 x 1, no target); each box's fade
// angle moves 0.05 towards its target and, on reaching it, the box takes its target
// place; g_UIBox_PulsePhase += 0.02.
void ui_box_tick(Game& game);

// DrawUIBox_Type2 (0x49dcf0)(x, y, w, h, colour index), in 640 x 480 units: the box
// slides to a new place (or snaps, g_UIBox2_Snap) and is drawn there at once.
void draw_ui_box_type2(Game& game, Device& dev, int x, int y, int w, int h, int colour);
// DrawUIBox_Type3 (0x49ef20): the same on box 3's globals (g_UIBox3_*), without the snap.
void draw_ui_box_type3(Game& game, Device& dev, int x, int y, int w, int h, int colour);

} // namespace ig2::ui
