// The starmap screen (g_CurrentViewMode 2): its 3D scene (star3d.cpp in the
// original: Starmap_Initialize3D, Starmap_Update3D), the per-frame scene update
// (Starmap_UpdateSceneObjects), the UI tick (Starmap_Tick), the camera keys and edge
// scrolling, the fleet icons and picking a fleet or planet with the mouse.
//
// The screen's state is the original's globals in the game's memory image, so what
// the simulation reads (the camera, the current planet and fleet, the starmap view
// mode) is where the core expects it.
#pragma once

#include "ui/draw2d.h"
#include "ui/scene.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include <vector>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Starmap {
public:
    Starmap(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    // Starmap_Initialize3D (0x5a2910): the scene, from the loaded game.
    void init();

    // The main loop's 10 ms UI tick on this screen: Starmap_Tick (0x5c7120),
    // Starmap_UpdateCameraKeys (0x5b87b0) and Starmap_EdgeScroll (0x5b4b40).
    void ui_tick();

    // One frame: Starmap_Update3D, Starmap_UpdateSceneObjects, the scene drawn.
    void draw_frame();

    // a key (Windows virtual-key code and character) down or up
    // (Starmap_HandleInput's camera keys)
    void key(int vk, int ch, bool down);
    // the mouse in 640x480 units (g_LastMouseX / Y) and its buttons
    void mouse_move(int x, int y);
    void mouse_button(bool down);
    // a left click on the map: Starmap_PickObjectAt (0x5a4a40) and the selection
    // (in Starmap_HandleMouse)
    void click(int x, int y);

private:
    void generate_stars_and_clouds(); // Starmap_GenerateStarsAndClouds (0x5a13f0)
    void light_clouds(float x, float y, float z, float power, int r, int g, int b); // Starmap_LightClouds (0x5a0e40)
    void twinkle_stars();       // Starmap_TwinkleStars (0x5a8400)
    void update_3d();           // Starmap_Update3D (0x5a3680)
    void update_scene_objects(); // Starmap_UpdateSceneObjects (0x5a9f20), the parts ported
    void draw_overlay();        // Starmap_DrawOverlay (0x5bcf10)
    void draw_planet_names();   // Starmap_DrawPlanetNames (0x5a3b00)
    void draw_redirect_lines(); // 0x5a3f40
    void draw_fleet_paths();    // 0x5a4000
    // DrawLine3D (0x5abda0): an arrow from a to b (world points, mode 1: map points
    // moved by the origin and scale), `width` wide
    void draw_line_3d(const float a[3], const float b[3], uint32_t colour, float width, int mode);
    void draw_fleet_icons();    // Starmap_DrawFleetIcons (0x5a43b0)
    void camera_keys();         // Starmap_UpdateCameraKeys
    void edge_scroll();         // Starmap_EdgeScroll
    int pick_object_at(float x, float y, float scale, int current, int* kind, bool skip_current, bool enemies);
    // WorldToScreen of a map point (0, x, y), in 640x480 units; false behind the camera
    bool map_to_screen(float x, float y, float& sx, float& sy) const;

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;
    TextureRecord* arrow_head_ = nullptr;  // g_Starmap_ArrowHeadTexture (nyilhegy.bmp)
    TextureRecord* arrow_shaft_ = nullptr; // g_Starmap_ArrowShaftTexture (nyilszar.bmp)
    // 0x5a4000's line end, a local the original never resets: a fleet whose target
    // kind is none of 0..2, and the first waypoint segment, start from whatever it
    // held last
    float path_end_[4] = {0, 0, 0, 0};
    int path_dash_ = 0; // the same function's dash counter (ebp)
    std::vector<Handle> planets_, clouds_, clouds2_;
    Handle pad_;
    int pad_orange_ = -1, pad_blue_ = -1;
    bool mouse_down_ = false;
};

} // namespace ig2::ui
