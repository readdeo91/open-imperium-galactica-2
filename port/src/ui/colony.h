// The colony screen (view 3): a planet's surface in 3D, its buildings, and (in a
// ground battle) the units. The original's code is ColonyUI_ (the screen's steps and
// panels), ColonyView_ / Colony_ (the 3D scene) and colony3d.c
// (InitializeColony3DScene). Ported so far: entering the screen and building the
// scene (the background, the terrain and its lakes, the buildings, the sun, the
// weather's random set-up), the camera and its mouse drag, and the draw.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include "core/buildings.h"
#include "core/grwar.h"

#include <array>
#include <map>
#include <memory>
#include <string>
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

class Colony : public Screen {
public:
    Colony(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // ColonyUI_EnterScreen (0x4561d0)
    void enter2() override; // ColonyUI_EnterStep2 (0x45b4d0): the screen's UI elements
    void enter3() override; // ColonyUI_EnterStep3 (0x45b890): which of them are on
    void frame() override;  // ColonyUI_Frame (0x456c30): a mouse event on an element
    void key(int vk, int ch, bool down) override; // Colony_HandleInput (0x458410)
    void draw() override;  // ColonyUI_Draw (0x45ed00)
    void leave() override; // CleanupPlanet (0x456ae0)
    // Colony_UpdateSelectionKind and ColonyView_Tick (0x45f2a0), every UI tick
    void tick() override;
    // the starmap's planet panel and selection lines, which the info panel draws
    void set_starmap(Starmap* s) { starmap_ = s; }

private:
    void init_scene();          // InitializeColony3DScene (0x448530)
    void load_planet_weather(); // Colony_LoadPlanetWeather (0x445600)
    void weather_init_snow();   // Weather_InitSnow (0x444db0)
    void update_lighting();     // Colony_UpdateLighting (0x44b9f0)
    void weather_update_snow(); // Weather_UpdateSnow (0x4446d0)
    void weather_update_rain(); // Weather_UpdateRainAndLightning (0x4449f0)
    void draw_rain();           // Weather_DrawRain (0x445290)
    void build_roads();         // Colony_BuildRoads (0x444210)
    void update_lakes();        // UpdateColonyVisuals (0x44f7d0)
    void building_centre(int slot, bool odd, float& px, float& py);
    void find_building_top(int index, float& x, float& y, float& z); // Colony_FindBuildingTop (0x43fb20)
    void init_building_effects(int slot);                             // ColonyView_InitBuildingEffects (0x44afb0)
    void create_status_markers(int index);                            // ColonyView_CreateStatusMarkers (0x43ff40)
    void animate_building_markers(int index);                         // ColonyView_AnimateBuildingMarkers (0x440110)
    void update_buildings(bool visible);                              // Colony_UpdateScene's building loop
    void construction_update_blocks(int slot, int level);             // Construction_UpdateBlocks (0x432de0)
    struct Block;
    void init_block_grids();                                          // BuildingModel_InitBlockGrids (0x442020)
    int construction_find_or_add(int cx, int cy, int slot);           // ConstructionBlocks_FindOrAdd (0x433060)
    void construction_set_level(Block& b, int slot, int level, int cx, int cy); // ConstructionBlock_SetLevel (0x432c20)
    void construction_remove_slot(int slot);                          // (0x433000)
    void construction_step_topple(Block& b);                          // ConstructionBlock_StepTopple (0x433460)
    void construction_tick();                                         // ConstructionBlocks_Tick (0x4332b0)
    void building_finished(int slot);                                 // Building_FinishConstruction's view part
    void add_building(int slot);                                      // ColonyView_AddBuilding (0x44b2f0)
    void remove_building(int slot, int type, int x, int y);           // ColonyView_RemoveBuilding (0x44b830)
    void clear_occupancy(int x, int y, int w, int h, bool clear_border); // ColonyGrid_ClearFootprint (0x4445c0)
    void apply_building_tags(Model* model);
    static void recalc_normals(XvMesh& mesh); // Mesh_RecalcNormals (0x4064f0)
    void add_road_piece(int line, int from, int to, int column); // Colony_AddRoadPiece (0x443d90)
    void update_scene();        // Colony_UpdateScene (0x44f9e0), so far its camera and render
    // GetTerrainHeight (0x443c00)(x, y, planet - 1): over the gathered vertices of the
    // object being placed (those within the top 0.5 % of its height range), the
    // highest terrain height under one less the vertex's own height
    float terrain_height_under(const std::vector<Scene::GatherVertex>& verts, float x, float y, int planet_index);
    // ColonyGrid_MarkOccupancyFootprint (0x4444d0): ColonyGrid_MarkFootprint on
    // g_Colony_OccupancyGrid (0x77f5b0)
    void mark_occupancy(int x, int y, int w, int h, bool mark_border);
    // the current planet's ground groups (g_PlanetData +0x180 count, +0x188 used,
    // +0x330 pointers): null for an unused slot
    int group_count();
    GroundUnit* group(int i);
    // UpdateGroundWarObjects (0x4188b0): a ground unit's models (the tank's body and
    // gun, a turret's gun, a mine; the selection grid, the manipulation sign, the
    // carrier). Also the core's Game::ground_war_objects.
    void update_ground_war_objects(GroundUnit& u);
    // GrWar_UpdateSelectionVisuals (0x41a4b0): the unit's models placed, turned, shown
    // and faded for this frame (Colony_UpdateScene, for each unit)
    void update_selection_visuals(GroundUnit& u);
    // ColonyEffects_Load's models for the units (racs2, akna, manipulated, hordozo)
    // and the textures of their overlay (friend, enemy, nyilak, epuletkij)
    void load_war_models();
    // UnitGroup_DrawSelectedOverlay (0x419c30): a selected unit's ground quad, its
    // target's marker, its count of tanks and the retreat text
    void draw_selected_overlay(GroundUnit& u);
    void draw_ground_quad(GroundUnit& u);   // UnitGroup_DrawGroundQuad (0x41c030)
    void draw_target_marker(GroundUnit& u); // UnitGroup_DrawTargetMarker (0x41c310)
    // UnregisterObject on +0x160 and +0x168 of a group the core has removed (the
    // original does it in GrWar_RemoveOneTank while the screen is up), and
    // UnregisterPlanetObjects (0x40e8b0) on leaving
    void drop_removed_group_objects();
    void unregister_planet_objects();
    // GetFleetOwnerID (0x408900)(battle): the selected live groups are all turrets of
    // one building (and there is one)
    bool selection_is_one_buildings_turrets();
    // Colony_DrawSelectionInfo's kind 1 for ground units (0x4649d0's second half)
    void draw_unit_selection_info(int x, int y);
    // Colony_GetSelectionItemShown (0x4312f0): the equipment item shown for the selection
    int selection_item_shown();
    // Colony_GetObjectIDAtMousePosition (0x44a730)(x, y): the ground units' click and
    // orders; returns the building slot under the mouse (0 for none)
    int object_at_mouse(float x, float y);
    // SelectUnitTarget (0x4197a0), GrWar_CheckCoordinateCollision (0x413ca0)
    int select_unit_target(float x, float y);
    bool unit_hit(const GroundUnit& g, float x, float y);
    bool unit_screen_place(const GroundUnit& g, float out[3]);
    // Colony_FindPlacementSpot (0x441b80)(&x, &y): the nearest free spot of the
    // building being placed on g_Colony_OccupancyGrid, the live groups' cells taken
    bool find_placement_spot(int& x, int& y);
    // Colony_UpdateScene's placement model: made, removed and moved to the spot
    void update_placement();
    // the draw callbacks (colony_draw.cpp)
    void draw_hud();            // Colony_DrawHud (0x45cb30)
    void draw_info_panel();     // Colony_DrawInfoPanel (0x45d810)
    void draw_selection_info(int x, int y); // Colony_DrawSelectionInfo (0x4649d0)
    void draw_placement_info(); // Colony_DrawPlacementInfo (0x45e140)
    void draw_build_list();     // Colony_DrawBuildList (0x45e7c0)
    void draw_building_names(); // Colony_DrawBuildingNames (0x44a390)
    void draw_selection_highlight(); // Colony_DrawSelectionHighlight (0x4429f0)
    void draw_minimap();        // Colony_DrawMinimap (0x44bce0)
    void draw_confirm(bool repair); // Colony_DrawDemolishConfirm / Colony_DrawRepairConfirm
    void demolish_confirm_click();  // Colony_DemolishConfirmClick
    void sprite(int id, int frame, bool blend); // Sprite_DrawFrame on the colony's table
    int selected_slot();
    BuildingRecord bld(int slot); // the current planet's building slot (a copy) // g_SelectedUnit_Index, or the first selected group's +0x238
    // Camera_ScreenToWorld (0x4fca40): a 640x480 point's ray cut with x = height
    void screen_to_ground(float sx, float sy, float height, float out[3]);
    // SetStatusMessage (0x55b760)
    void set_status_message(const char* text);
    // LoadUnitModelXVB (0x4038d0) with Model_GetOrLoad's cache: one model a name
    std::shared_ptr<Model> unit_model(const std::string& name);

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;
    Starmap* starmap_ = nullptr;

    std::shared_ptr<Model> world_frame_, panel_frame_, overlay_frame_, object_frame_, effect_frame_, preview_frame_;
    Handle world_root_, panel_root_, overlay_root_, object_root_, effect_root_, preview_root_;
    Handle background_, terrain_, sun_, sun_sprite_;
    Handle snow_; // g_Weather_SnowObject (0x779750)
    std::vector<Handle> roads_; // g_Colony_RoadObjects (0x8304ec), g_Colony_RoadCount
    Handle lakes_[2];           // g_ColonyLake_Layer1 (0x827f18), g_ColonyLake_Layer2 (0x827f30)
    // the lights Colony_UpdateLighting and the lightning recolour: g_ColonyLight_WorldAmbient,
    // g_ColonyLight_BackgroundAmbient, g_ColonyLight_Sun_OrWinnerKnown, g_Colony_LightningLight
    int world_ambient_light_ = -1, background_light_ = -1, sun_light_ = -1, lightning_light_ = -1;
    std::vector<Handle> buildings_; // g_pPlanetObjectDataArray (0x98 bytes a building slot)
    // the rest of each slot's record: the lightning, ember and cross markers (+8, +0x10,
    // +0x18), the three places of ColonyView_InitBuildingEffects (+0x20, +0x30, +0x40)
    // and the scaffolding's level (+0x50, -1 at first)
    struct SlotView {
        Handle markers[3];
        float points[3][3] = {};
        int level = -1;
    };
    std::vector<SlotView> slot_views_;
    // a scaffolding block (0x44 bytes): its object, the height (+8), place (+0xc, +0x10),
    // slot (+0x14), level (+0x18), cell (+0x1c, +0x20), finishing (+0x24), toppling
    // (+0x25), delay (+0x28), axis (+0x2c), angle (+0x3c) and its speed (+0x40)
    struct Block {
        Handle obj;
        float top = 0, x = 0, y = 0;
        int slot = -1, level = -1, cx = 0, cy = 0;
        bool finishing = false, toppling = false;
        int delay = 0;
        float axis[3] = {};
        float angle = 0, speed = 0;
    };
    std::vector<std::unique_ptr<Block>> blocks_; // g_Construction_Blocks (0x824ff8)
    std::shared_ptr<Model> stands_[10];          // the stand models (0x824fd0)
    std::map<std::string, std::shared_ptr<Model>> unit_models_;
    TextureRecord* selected_texture_ = nullptr; // g_SelectedTexture_ID: epkij.bmp
    TextureRecord* footprint_texture_ = nullptr; // the planet record's +0x15c: hazalap.bmp
    std::map<int, std::vector<Scene::Particle>> smoke_; // by planet
    TextureRecord* smoke_texture_ = nullptr;      // ColonyEffects_Load's +0x1cc: g_Str_RedCloud_BMP2
    TextureRecord* landz_textures_[14] = {};      // ColonyEffects_LoadLandZTextures: landz1..14.bmp
    // g_ColonyGround_Records' +0x38 / +0x70 lists, per planet (ColonyGround_GenerateOutline)
    std::map<int, std::array<std::vector<TLVertex>, 14>> landing_zone_;
    // Colony_DrawRedFootprint (0x41bc80)
    void draw_red_footprint(int x, int y, int w, int h);
    // Colony_DrawPlacementGrid (0x44d290): the placement grid
    void draw_placement_grid();
    // Colony_DrawBattleAndFlare (0x45cac0), g_Colony_BattleDrawObject's callback
    void draw_battle_and_flare();
    void draw_unit_and_path_marks(GroundUnit& u); // UnitGroup_DrawModelAndPathMarks (0x41b440)
    void draw_unit_shadow(GroundUnit& u);         // GrWar_DrawUnitModel (0x41b800)
    TextureRecord* shadow_textures_[5] = {}; // ColonyEffects_Load's +0x120..+0x130
    void mark_sun_pixel();                                             // Colony_MarkSunPixel (0x43eff0)
    void draw_lens_flare(float x, float y, int alpha, float size);     // Colony_DrawLensFlare (0x43f140)
    void draw_flare_sprite(float x, float y, int alpha, float size, TextureRecord* tex); // Colony_DrawFlareSprite
    TextureRecord* flare_textures_[8] = {}; // ColonyEffects_Load's +0x160..+0x17c: lens/flare, sec1..sec7.bmp
    // the battles' +0x1bc effect lists (g_ColonyFx_Cloud2List): the damaged units' smoke
    void add_smoke(const GroundSmoke& e); // CreateVisualEffect (0x428f70)
    void update_smoke();                  // GrWar_UpdateEffects' (0x420400..) part
    void draw_effect_lists();             // Colony_DrawEffectLists (0x40a450)
    // ColonyGround_GenerateOutline (0x40b010) and Colony_DrawHud's landing zone
    void build_landing_zone();
    void draw_landing_zone();
    // the planet record's +0x14c..+0x158 (g_PlanetData_ConfigPtr1..4): friend.bmp,
    // enemy.bmp, nyilak.bmp, epuletkij.bmp
    TextureRecord* overlay_textures_[4] = {};
    // the planet object data's +0x94 per building (a target marker drawn this frame)
    std::vector<uint8_t> building_marked_;
    bool built_ = false;
    PodDraws pod_draws_; // live: GrWar_UpdateEffects draws its own
    Handle placement_;          // g_Colony_PlacementModel
    int placement_light_ = -1;  // g_ColonyLight_PlacementAmbient
    TextureRecord* bg_texture_ = nullptr; // the buildings' _B_ / _C_ parts' texture
    // the ground units' objects (the original's +0x160 body, +0x168 gun, +0x170 grid,
    // +0x178 manipulation sign, +0x270 carrier, in the unit)
    struct GroupObjects {
        Handle body, gun, grid, sign, carrier;
    };
    std::map<const GroundUnit*, GroupObjects> group_objects_;
    // the planet's record +0x194, +0x198, +0x19c, +0x1a4 (g_PlanetData_Transformation1..4)
    std::shared_ptr<Model> war_grid_, war_mine_, war_sign_, war_carrier_;
    std::map<std::string, std::shared_ptr<Model>> war_models_; // LoadModelXVB's cache, by folder
};

} // namespace ig2::ui
