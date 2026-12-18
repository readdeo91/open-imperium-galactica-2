// The research screen (view 4): the lab in 3D (vector\research_screen\resbck.xvb),
// a ball (focilabda.xvb) carrying the page's sixteen items, the page wheel, the
// start / stop and fast-research buttons, the item list and the texts. The
// original's code is ResearchUI_ (misc.c ≈ 94300-99100). Its state is the
// original's globals in the game's memory image; the scene's objects are the
// port's handles.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <functional>
#include <memory>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Assets;
class Draw2D;
class Starmap;
class Text;
class TopBar;
class UIPrims;

class Research : public Screen {
public:
    Research(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // ResearchUI_EnterScreen (0x4f70e0)
    void enter2() override; // ResearchUI_EnterStep2 (0x4f9230): the screen's UI elements
    void enter3() override; // ResearchUI_EnterStep3 (0x4f9740): which of them are on
    void frame() override;  // ResearchUI_Frame (0x4f8c90)
    void draw() override;   // ResearchUI_Draw (0x4f4990)
    void leave() override;  // ResearchUI_LeaveScreen (0x4f7670)
    void tick() override;   // ResearchUI_Tick (0x4fac10)
    void key(int vk, int ch, bool down) override; // ResearchUI_HandleInput (0x4f7f70)

    // the arrows (Starmap_LoadArrowTextures, DrawArrow2D) are the starmap's
    void set_starmap(Starmap* s) { starmap_ = s; }
    // UpdateGameLogic and Game_DrawFrame, for the closing animation's loop
    std::function<void()> update_game_logic, draw_frame;

    // ResearchUI_GoToTech (0x4f8930)(tech): the page and item of a tech
    void go_to_tech(int tech);
    void toggle_double_money();          // ResearchUI_ToggleDoubleMoney (0x4f79f0); the tutorial's <DOUBLEGOMB ON>

private:
    // one of g_Research3DObjects (0xa121f4, 0x30 bytes each): the page's items
    struct Item {
        Handle h;                // +0: the object
        int light = -1;          // +8: its ambient light (Light_AddAmbient's handle)
        bool shown = false;      // +0x20
        bool light_on = false;   // +0x21
        bool created = false;    // +0x22
        int tech = 0;            // +0x24: page * 16 - 17 + item (the item record less one)
        int status = 0;          // +0x28: set to 0 and never changed
    };

    void build_scene();            // ResearchUI_BuildScene (0x4f3bb0)
    void build_page_scene(int page); // ResearchUI_BuildPageScene (0x4f20d0)
    void add_overlay_objects();    // the status icons, the callbacks and the UI layers
    void remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2 and the callbacks
    void read_button_base_z();     // the 6 buttons' z (g_ResearchUI_ButtonBaseZ_Index100)
    void place_items_on_ball();    // ResearchUI_PlaceItemsOnBall (0x4f3410)
    bool pick_item_under_mouse();  // ResearchUI_PickItemUnderMouse (0x4f2c80)
    void animate_selected_item();  // ResearchUI_AnimateSelectedItem (0x4f3840)
    void select_item(int item);    // ResearchUI_SelectItem (0x4f2b50)
    void press_button_model(int button, int depth); // ResearchUI_PressButtonModel (0x4f4280)
    void set_press_base_z(int button);              // ResearchUI_SetPressBaseZ (0x4f4260)
    void set_start_stop_button(bool on); // ResearchUI_SetStartStopButtonOn / Off (0x4f45a0 / 0x4f4530)
    void rotate_option_tables(int n);    // ResearchUI_RotateOptionTables (0x4f6c80)
    void turn_wheel_to_page(int page);   // ResearchUI_TurnWheelToPage (0x4f6de0)
    void update_item_lights();           // ResearchUI_UpdateItemLights (0x4f31b0)
    void toggle_research();              // ResearchUI_ToggleResearch (0x4f78b0)
    void open_wheel_page(int page);      // the frame's pages 1..5: the wheel turned to it
    void open_page(int page);            // ResearchUI_OpenPage6..10 (0x4f7b70 ...) and the pages 11, 12
    void set_children_hidden(Handle h, bool hidden); // over the object's model's objects
    bool can_start(int tech);            // researchable, and the labs are there
    // the draw callbacks (research_draw.cpp)
    void draw_opening(); // ResearchUI_DrawOpening (0x4f9b40)
    void draw_page();    // ResearchUI_DrawPage (0x4f9c50)
    void draw_spark_rays(float x, float y); // ResearchUI_DrawSparkRays (0x4f4650)
    // the days left of a tech for the empire at this rate (DrawPage's sums)
    int days_left(int tech);

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;
    Starmap* starmap_ = nullptr;

    Handle root_;    // g_Research3DRootObject: resbck.xvb
    Handle ball_;    // g_ResearchUI_BallObj: focilabda.xvb
    Handle child14_; // g_ResearchUI_BackgroundChild14: the root's object 14
    Item items_[16];
    int orange_light_ = -1, blue_light_ = -1; // on the world object
    Handle opening_object_, page_object_, empty_object_; // the three callbacks' objects
    Handle overlay_[6]; // the status icons, layers 1..3 and the status texts
    TextureRecord* start_texture_ = nullptr;         // fejl_start.bmp
    TextureRecord* stop_texture_ = nullptr;          // fejl_stop.bmp
    TextureRecord* empty_texture_ = nullptr;         // fejl_emp.bmp
    TextureRecord* double_active_texture_ = nullptr; // fejl_double_a.bmp
    TextureRecord* double_texture_ = nullptr;        // fejl_double.bmp
    bool built_ = false;
};

} // namespace ig2::ui
