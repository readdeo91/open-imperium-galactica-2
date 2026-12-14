// The info screen (view 9): the empire's console in 3D (vector\info\info.xvb) with
// the eight empire buttons, the list of an empire's planets and fleets (four rows,
// each with its spinning planet or flag model), a planet's or fleet's details, the
// history charts, the scenario's description, the budget triangle and the money
// limit. The original's code is InfoUI_ (misc.c ≈ 58050-63500, info.cpp). Its
// state is the original's globals in the game's memory image; the scene's objects
// are the port's handles.
//
// Not ported: the old info screen (g_Debug_InfoOld), the demo mode, the sounds, and
// the empire buttons' effect polygons (DrawPolygon, from never-set inputs).
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <cstdint>
#include <functional>
#include <vector>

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
struct TLVertex;

class Info : public Screen {
public:
    Info(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // InfoUI_EnterScreen (0x4ade50)
    void enter2() override; // InfoUI_EnterStep2 (0x4af9b0): the screen's UI elements
    void enter3() override; // InfoUI_UpdateControlVisibility (0x4b02a0): which of them are on
    void frame() override;  // InfoUI_Frame (0x4ae3c0)
    void draw() override;   // InfoUI_Draw (0x4b1110)
    void leave() override;  // InfoUI_LeaveScreen (0x4ae080)
    void tick() override;   // InfoUI_Tick (0x4b1160)

    // the info tags' texts (InfoStr_GetText) are the starmap's
    void set_starmap(Starmap* s) { starmap_ = s; }
    // UpdateGameLogic and Game_DrawFrame, for the closing animation's loop
    std::function<void()> update_game_logic, draw_frame;

private:
    // one of the four rows (g_InfoUI_RowPlanetObj 0x96db68, 0xb0 bytes each); the
    // matrices, the spin, the positions and the light's flag are in the image
    struct Row {
        Handle planet; // +0: bolygo_<row>.xvb
        Handle fleet;  // +8: flag<empire>0.xvb
        int light = -1; // +0x10: the planet's ambient light
    };
    // an empire button's record (g_InfoUI_EmpireButton 0x96d8d0, 0x3c bytes each)
    struct EmpireButton {
        Handle obj;          // +0: the button (background 3 / table / 1 / 0)
        int sel_light = -1;  // +0xc: the selection's ambient light
        int light = -1;      // +0x18: the attitude's ambient light
    };

    void build_scene();             // InfoUI_BuildScene (0x4a7490)
    void load_row_models(int empire); // InfoUI_LoadRowModels (0x4a6f90)
    void remove_overlay_objects();  // UI_CleanupGlobalObjects1 / 2
    void get_asset_list();          // Empire_GetAssetList (0x4ab7a0)
    void update_scene();            // InfoUI_UpdateScene (0x4a8ab0)
    void place_row_models();        // InfoUI_PlaceRowModels (0x4a85c0)
    void spin_row_models();         // InfoUI_SpinRowModels (0x4a8860)
    void shift_row_rotations(bool down); // InfoUI_ShiftRowRotations (0x4a88e0)
    void handle_row_model_clicks(); // InfoUI_HandleRowModelClicks (0x4a8440)
    bool object_clicked_near(Handle h, int w, int h_, bool left); // Object_ClickedNear (0x4a80a0)
    bool is_mouse_over_row_model(); // InfoUI_IsMouseOverRowModel (0x4a81f0)
    void fade_opening_parts();      // InfoUI_FadeOpeningParts (0x4a7df0)
    void press_button_model(int button, int depth); // InfoUI_PressButtonModel (0x4a7ba0)
    void highlight_stat_button();   // InfoUI_HighlightStatButton (0x4a6730)
    void update_empire_lights();    // InfoUI_UpdateEmpireLights (0x4a6a30)
    Handle button_object(int button); // the button path's object (g_InfoUI_ButtonPaths 0x6d21ac)
    void budget_drag(bool& go_on);  // InfoUI_Frame's element 0x1d: the budget triangle
    void list_top_problems(int planet); // Planet_ListTopProblems (0x4ab9c0)
    // Light_AddAmbient / Light_SetColour / Light_Remove on an object's lights (a
    // removed light's slot is taken again)
    int add_ambient(Handle h, uint32_t colour);
    static void set_light_colour(Handle h, int light, uint32_t colour);
    static void remove_light(Handle h, int& light);

    // the draws (info_draw.cpp)
    void draw_panels();             // InfoUI_DrawPanels (0x4a9960)
    void draw_lists();              // InfoUI_DrawLists (0x4b0890), the lists object's callback
    void draw_texts();              // InfoUI_DrawTexts (0x4b08f0), the texts object's callback
    void draw_asset_list(int x, int y);   // InfoUI_DrawAssetList (0x4adab0)
    void draw_planet_row(int x, int y, int planet);   // InfoUI_DrawPlanetRow (0x4abaa0)
    void draw_fleet_header(int x, int y, int fleet);  // InfoUI_DrawFleetHeader (0x4ac800)
    void draw_planet_details(int x, int y, int planet); // InfoUI_DrawPlanetDetails (0x4ad0a0)
    void draw_fleet_details(int x, int y, int fleet);   // InfoUI_DrawFleetDetails (0x4ac0f0)
    void draw_empire_list(int x, int y);  // InfoUI_DrawEmpireList (0x4adce0)
    void draw_description_log();    // InfoUI_DrawDescriptionLog (0x4ae2a0)
    void draw_chart(int stat);      // InfoUI_DrawChart (0x4aad10)
    void draw_empire_summary();     // InfoUI_DrawEmpireSummary (0x4a8f70)
    void draw_lines();              // InfoUI_DrawLines (0x4aa1c0)
    void draw_money_limit_slider(); // InfoUI_DrawMoneyLimitSlider (0x4b0680)
    void draw_budget_percentages(); // InfoUI_DrawBudgetPercentages (0x4a9480)
    // Line2D_AddToList (0x4a8e00): a line in 640 x 480 units into the list
    void add_line(std::vector<TLVertex>& list, int x1, int y1, uint32_t c1, int x2, int y2, uint32_t c2);
    // DrawVertexArray (0x4fe4c0)(list, n, z, additive): the lines, no texture
    void draw_vertex_array(const std::vector<TLVertex>& list, bool z, bool additive);
    // DrawLine_TableColour (0x4988e0) with DrawLine (0x46d2a0): a line in colour
    // table entry `colour` scaled by g_ColorIntensityMultiplier, alpha `alpha`, blended
    void draw_line_table(int x1, int y1, int x2, int y2, int colour, int alpha);
    void text(const std::string& s, int x, int y, int len, int font, int flags, int colour);

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;
    Starmap* starmap_ = nullptr;

    Handle root_;    // g_InfoUI_BackgroundObj: info.xvb
    Handle square_;  // g_InfoUI_SquareObj: negyzet1.xvb
    Handle hexagon_; // g_InfoUI_HexagonObj: hszog0.xvb
    Row rows_[4];
    EmpireButton buttons_[9]; // 1..8
    int ambient_light_ = -1, grey_light_ = -1, blue_light_ = -1; // on the world object
    int orange_light_ = -1;   // on the background
    Handle overlay_[8]; // the tint quad, the empty, layers 1..3, the status icons and texts
    Handle lists_object_, texts_object_;
    TextureRecord* diplomacy_textures_[8] = {}; // g_InfoUI_DiplomacyTextures (0x96b62c)
    TextureRecord* button_textures_[8] = {};    // g_InfoUI_ButtonTextures (0x96200c)
    TextureRecord* planet_textures_[9] = {};    // g_InfoUI_PlanetTextures (0x96deb8)
    std::vector<int32_t> assets_list_;          // g_AssetList_ArrayPtr: (kind, id) pairs
    bool built_ = false;
};

} // namespace ig2::ui
