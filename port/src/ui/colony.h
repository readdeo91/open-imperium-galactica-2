// The colony screen (view 3): a planet's surface in 3D, its buildings, and (in a
// ground battle) the units. The original's code is ColonyUI_ (the screen's steps and
// panels), ColonyView_ / Colony_ (the 3D scene) and colony3d.c
// (InitializeColony3DScene). Ported so far: entering the screen and building the
// scene (the background, the terrain and its lakes, the buildings, the sun, the
// weather's random set-up), the camera and its mouse drag, and the draw.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include "core/grwar.h"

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
class Text;
class TopBar;
class UIPrims;

class Colony : public Screen {
public:
    Colony(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override; // ColonyUI_EnterScreen (0x4561d0)
    void draw() override;  // ColonyUI_Draw (0x45ed00)
    void leave() override; // CleanupPlanet (0x44c2a0), in part
    // Colony_UpdateSelectionKind and ColonyView_Tick (0x45f2a0), every UI tick
    void tick() override;

private:
    void init_scene();          // InitializeColony3DScene (0x448530)
    void load_planet_weather(); // Colony_LoadPlanetWeather (0x445600)
    void weather_init_snow();   // Weather_InitSnow (0x444db0)
    void update_scene();        // Colony_UpdateScene (0x44f9e0), so far its camera and render
    // GetTerrainHeight (0x443c00)(x, y, planet - 1): over the gathered vertices of the
    // object being placed (those within the top 0.5 % of its height range), the
    // highest terrain height under one less the vertex's own height
    float terrain_height_under(const std::vector<Scene::GatherVertex>& verts, float x, float y, int planet_index);
    // ColonyGrid_MarkOccupancyFootprint (0x4444d0): ColonyGrid_MarkFootprint on
    // g_Colony_OccupancyGrid (0x77f5b0)
    void mark_occupancy(int x, int y, int w, int h, bool mark_border);
    // LoadUnitModelXVB (0x4038d0) with Model_GetOrLoad's cache: one model a name
    std::shared_ptr<Model> unit_model(const std::string& name);

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    std::shared_ptr<Model> world_frame_, panel_frame_, overlay_frame_, object_frame_, effect_frame_, preview_frame_;
    Handle world_root_, panel_root_, overlay_root_, object_root_, effect_root_, preview_root_;
    Handle background_, terrain_, sun_, sun_sprite_;
    std::vector<Handle> buildings_; // g_pPlanetObjectDataArray (0x98 bytes a building slot)
    std::map<std::string, std::shared_ptr<Model>> unit_models_;
    TextureRecord* selected_texture_ = nullptr; // g_SelectedTexture_ID: epkij.bmp
    bool built_ = false;
    PodDraws pod_draws_; // live: GrWar_UpdateEffects draws its own
};

} // namespace ig2::ui
