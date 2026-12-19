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
#include "ui/screen.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Starmap : public Screen {
public:
    // UpdateGameLogic and Game_DrawFrame, for the loops the starmap runs inside a
    // click (the close-up's zoom in and out); set by the program
    std::function<void()> update_game_logic, draw_frame;
    std::function<void(int, int)> battle_unit_panel; // SpaceBattle_DrawUnitPanel_Current (set by the battle)
    std::function<void(int, int, int)> battle_selection_info; // SpaceBattle_DrawSelectionInfo_Current

    Starmap(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    // Starmap_Enter (0x5ad740): the screen's state reset, Starmap_Initialize3D.
    void enter() override;
    // Starmap_CreateUIElements (0x5b5260): elements 1..0x6f, click mask 0x1f.
    void enter2() override;
    // StarmapUI_UpdateCommands (0x5b6b00), before every draw.
    void enter3() override;
    // Starmap_HandleMouse (0x5af320), on each mouse event.
    void frame() override;
    // Starmap_Exit (0x5adf40).
    void leave() override;
    // Starmap_Tick (0x5c7120), on the 10 ms UI tick.
    void tick() override;
    // StarmapUI_Draw (0x5c0d30): Starmap_Update3D, Starmap_UpdateSceneObjects, the
    // scene drawn.
    void draw() override;
    // Starmap_HandleInput (0x5b7c50)(key, character, down): the camera keys.
    void key(int vk, int ch, bool down) override;

    // Starmap_Initialize3D (0x5a2910): the scene, from the loaded game.
    void init();
    // the UI tick's Starmap_UpdateCameraKeys (0x5b87b0) and Starmap_EdgeScroll
    // (0x5b4b40), which run whatever the view and check it themselves
    void camera_keys();
    void edge_scroll();
    // Camera_ScreenToWorld (0x4fca40)(screen point in 640x480 units, plane x, out):
    // where the eye's ray through the point meets the plane x = plane_x
    void screen_to_world(float x, float y, float plane_x, float out[3]) const;
    // the text being edited (field 2x) given up: its old text back (an inline copy in
    // Starmap_HandleMouse)
    void cancel_text_edit();
    void start_text_edit(int max_len, int colour);
    void fit_camera_to_known_planets(); // Starmap_FitCameraToKnownPlanets 0x5b4310
    void update_starmap_bounds();       // UpdateStarmapBounds 0x5b4520
    void refresh_production_preview();  // Starmap_RefreshProductionPreview 0x5c9bc0
    void production_panel_mouse(int hover); // Starmap_HandleMouse's panels (from 0x5af747)
    void starmap_commands();               // Starmap_HandleMouse's commands (from 0x5b16d0)
    void later_commands(int cmd);         // Starmap_HandleMouse's commands 5..0x12
    void save_camera_and_glide(float x, float y, bool split);
    void starmap_panels();
    void fleet_callback();
    void build_panel_texts();
    void transfer_recount();               // StarmapUI_Draw 0x5c0d30 (the transfer part)
    void transfer_models();                // Starmap_UpdateSceneObjects 0x5a9f20 (the transfer part)
    void transfer_counts_fit();
    void transfer_count_sides();
    void transfer_rows_mouse(int hover); // Starmap_HandleMouse from 0x5b340c
    void transfer_texts();
    void notice_board();
    void cheat_texts();
    void draw_minimap();                   // Starmap_DrawMinimap 0x5c1210
    void panel_frames(int kind, int rows); // 0 the fleet panel, 1 the transfer, 2 the tank info                 // Starmap_FleetCallback 0x5bee60 (the transfer part)
    int transfer_row_kind(int design);
    std::string info_str_text(int id);     // InfoStr_GetText 0x524170
    void close_up_enter();                 // Starmap_HandleMouse 0x5b226e
    void close_up_exit(int hover);         // Starmap_HandleMouse LAB_005af77a
    void planet_callback();                // Starmap_PlanetCallback 0x5c0100
    // g_EmpireUnitDesigns[empire][index]: the core keeps the arrays in
    // Game::unit_designs (the 0x990a00 slots only mark them)
    uint8_t* design(int empire, int index);
    std::string design_name(int empire, int index);              // Starmap_FleetCallback's build panel part      // Starmap_BuildPlanetProblemList 0x5b9db0
    void production_callback();            // Starmap_ProductionCallback 0x5bd930
    std::string sell_line(int unit);
    // the fleet panel's unit menu and the tank info's stack menu
    float unit_sell_divisor(int empire, int design);                  // Unit_GetSellDivisor 0x4763b0
    int refit_cost(int empire, int holder, int design);
    bool fleet_can_do_unit_action(int action, int empire, int design); // FleetPanel_CanDoUnitAction 0x5ae860
    std::string fleet_unit_action_text(int action, int empire, int design); // FleetPanel_GetUnitActionText 0x5ae960
    std::string special_sell_text(int empire, int design, bool can);  // FleetPanel_GetSpecialSellText
    int fleet_unit_menu_width();                                      // FleetPanel_UnitMenuTextWidth 0x5aebd0
    int fleet_unit_menu_rows();
    int tank_menu_stack();
    std::string tank_stack_row_text(int row, int empire, int design); // TankStackMenu_GetRowText 0x5aedf0
    int tank_stack_menu_width();                                      // TankStackMenu_LongestRow 0x5af1b0
    int tank_stack_menu_rows();
    std::string production_line(uint32_t planet_rec, int empire, int design);                 // Starmap_FleetCallback 0x5bee60 (part)                 // Starmap_HandleMouse's panels (from 0x5b204e)
    void transfer_close();                 // Transfer_Close 0x5ade20

    // the space battle screen's parts in the starmap's scene (space_battle.cpp)
    void battle_scale(float f);           // SpaceBattle_ScaleScene's starmap part
    void battle_shift(const float d[3]);  // SpaceBattle_ShiftScene's starmap part
    void battle_update_scene(float zoom); // SpaceBattle_UpdateStarmapScene (0x582720), the parts ported
    Handle galaxy_core() const { return core_; } // g_Starmap_PlanetCoreModel
    Model* battle_group() const { return battle_group_model_.get(); } // g_SpaceBattle_SceneGroup
    Handle battle_group_object() const { return battle_group_; }      // g_SpaceBattle_SceneGroupObject
    Model* sel_model_group() const { return sel_model_group_model_.get(); } // g_SpaceBattle_SelModelGroup

    // shared with the colony screen's info panel (Colony_DrawInfoPanel)
    void build_planet_problem_list();             // Starmap_BuildPlanetProblemList 0x5b9db0
    void planet_info_texts(int x, int y);         // PlanetInfo_DrawTexts 0x5b9e90
    void selection_info(int x, int y, int flags); // SelectionInfo_Draw 0x5bafd0

private:
    void generate_stars_and_clouds(); // Starmap_GenerateStarsAndClouds (0x5a13f0)
    void light_clouds(float x, float y, float z, float power, int r, int g, int b); // Starmap_LightClouds (0x5a0e40)
    void twinkle_stars();       // Starmap_TwinkleStars (0x5a8400)
    void pulse_planet_sprites(); // Starmap_PulsePlanetSprites (0x5a8670)
    void drift_clouds();         // Starmap_DriftClouds (0x5a1190)
    void update_3d();           // Starmap_Update3D (0x5a3680)
    void update_scene_objects(); // Starmap_UpdateSceneObjects (0x5a9f20), the parts ported
    void draw_overlay();        // Starmap_DrawOverlay (0x5bcf10)
    void draw_planet_names();   // Starmap_DrawPlanetNames (0x5a3b00)
    void draw_redirect_lines(); // 0x5a3f40
    void draw_fleet_paths();    // 0x5a4000
public:
    // DrawLine3D (0x5abda0): an arrow from a to b (world points, mode 1: map points
    // moved by the origin and scale), `width` wide
    void draw_line_3d(const float a[3], const float b[3], uint32_t colour, float width, int mode);
    // Starmap_LoadArrowTextures; DrawArrow2D (0x5ab9e0): an arrow between two screen
    // points (the research screen's sparks)
    void load_arrow_textures();
    void draw_arrow_2d(const float a[2], const float b[2], uint32_t colour, float width);
private:
    void draw_fleet_icons();    // Starmap_DrawFleetIcons (0x5a43b0)
    int pick_object_at(float x, float y, float scale, int current, int* kind, bool skip_current, bool enemies);
    int pick_own_planet(float x, float y, float scale, int* kind); // Starmap_PickOwnPlanet 0x5a55e0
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
    TextureRecord* bermuda_ = nullptr;     // 0xad6afc: the story triangle's (bermuda.bmp)
    void sync_wormhole_sprites(); // Starmap_SyncWormholeSprites (0x5a2890): set 7
    void object_callback(); // Starmap_ObjectCallback (0x5a2400): the story's triangle
    // ClipAndDrawTriangles (0x4ff9f0): world-space triangles through the view, clipped
    // at the near plane, drawn with blend mode 1 (additive), 2 or 3
    void clip_and_draw_triangles(const TLVertex* in, int n, int mode, TextureRecord* tex);
    // 0x5a4000's line end, a local the original never resets: a fleet whose target
    // kind is none of 0..2, and the first waypoint segment, start from whatever it
    // held last
    float path_end_[4] = {0, 0, 0, 0};
    int path_dash_ = 0; // the same function's dash counter (ebp)
    std::vector<Handle> planets_, clouds_, clouds2_;
    Handle core_; // g_Starmap_PlanetCoreModel (gomb.xvb)
    Handle selection_, particles_; // g_Starmap_SelectionObject, g_Starmap_ParticleObject
    std::shared_ptr<Model> battle_group_model_; // g_SpaceBattle_SceneGroup
    Handle battle_group_;                         // g_SpaceBattle_SceneGroupObject
    std::shared_ptr<Model> sel_model_group_model_; // g_SpaceBattle_SelModelGroup
    Handle sel_model_group_;                       // g_SpaceBattle_SelModelGroupObject
    Handle pad_;
    int pad_orange_ = -1, pad_blue_ = -1;
    // the build panel: g_Starmap_UnitModelGroup (an empty model under the world, for
    // the preview models), g_Starmap_ProductionModelObject (gyartas.xvb) and its parts
    // (g_Starmap_ProductionParts: 8 groups of 4), the textures (g_Starmap_ProductionTexture1..3)
    std::shared_ptr<Model> unit_group_;
    Handle production_model_;
    std::array<Handle, 32> production_parts_;
    TextureRecord* production_tex_[3] = {nullptr, nullptr, nullptr};
    // the queues' preview models: g_Starmap_ShipModel_FadeIn / _FadeOut and the tank's
    Handle ship_fade_in_, ship_fade_out_, tank_fade_in_, tank_fade_out_;
    void update_production_panel(); // Starmap_UpdateProductionPanel 0x5a7710
    // g_Starmap_RadarRingObjects (400, made only with g_Option_RadarRange): the
    // planets' rings (rrange.xvb), then the fleets' (rrang2.xvb)
    std::vector<Handle> radar_rings_;
    // g_Starmap_OrbitBaseObjects (0xb820d8): ten orbit slots of three models each
    // (ur_kurbazis, ur_urbazis, ur_nehezur)
    std::array<Handle, 30> orbit_bases_{};
    void load_orbit_base_models(); // Starmap_LoadOrbitBaseModels (0x59fee0)
    void update_orbit_models();    // Starmap_UpdateOrbitModels (0x59fb00)
    void radar_build_outline();  // Radar_BuildOutline 0x5bcd20
    void radar_add_circle(int owner, float x, float y, float r); // Radar_AddOutlineCircle 0x5bc9e0
    void radar_update_outline(); // Radar_UpdateOutline 0x5bc0e0
    void production_preview(bool tank);
    // g_Transfer_DesignCountA / B (heap arrays; screen state)
    std::vector<int> transfer_a_, transfer_b_;
    // per transfer group: g_Transfer_GroupObjectA / B and g_Transfer_GroupModelData
    struct TransferGroup {
        Handle a, b;
        std::shared_ptr<Model> model;
    };
    std::vector<TransferGroup> transfer_groups_;
    // g_FleetPanel_Groups (+0 design, +4 count, +8 the members: unit or tank stack
    // numbers), null when not built; the objects, models and scales per group
    struct FleetGroup {
        int design;
        std::vector<int> members;
    };
    std::vector<FleetGroup> fleet_groups_;
    bool fleet_groups_null_ = true;
    std::vector<Handle> fleet_objs_;
    std::vector<std::shared_ptr<Model>> fleet_models_;
    std::vector<float> fleet_scales_;
    Handle fleet_cursor_; // g_FleetPanel_CursorModelObject
    std::array<std::shared_ptr<Model>, 5> tank_models_; // g_Starmap_TankModels
    std::array<Handle, 8> tank_rows_;  // g_TankInfo_RowObjects
    Handle tank_selected_;             // g_TankInfo_SelectedObject
    std::vector<int> planet_tank_stacks();
    void tank_info_model(int row, int stack); // row -1: the selected model
    void tank_info_models();  // TankInfo_UpdateModels 0x5a9d30
    void tank_info_texts();   // TankInfo_DrawList 0x5a9b70
    void tank_info_rows_mouse(int hover);
    std::shared_ptr<Model> place_unit_model(int chassis, int size, Handle& h);
    void fleet_build_groups();  // FleetPanel_BuildDesignGroups 0x5a5b80
    void fleet_panel_models();  // FleetPanel_UpdateModels 0x5a5e20
    void fleet_rows_mouse(int hover);
    void fleet_tank_count(int x, int y, int f); // FleetPanel_DrawTankCount 0x5a0900
    void fleet_panel_texts();   // FleetPanel_DrawGroups 0x5a6c70
    // the callback objects the transfer re-creates after its models
    Handle fleet_cb_, layer2_, planet_cb_, texts_, layer3_;
    void add_callback_objects(); // the fleet and planet callbacks, layers 2 and 3, the status texts
};

} // namespace ig2::ui
