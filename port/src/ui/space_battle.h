// The space battle screen (view 11): the battle's scene inside the starmap's (the
// group g_SpaceBattle_SceneGroup under the world, its objects' models, the planet, the
// debris, the wings' and the shots' sprites, the background stars, the grid and the
// ships' lines), the camera's glide in from the starmap and back out, the camera, and
// the draw. The original's code is SpaceBattle_* and SpaceBattleUI_* (misc.c ≈
// 125700-139300); its state is the battle record's (+0xc5c.. the camera, +0x1d8c..
// the glide) and the original's globals in the game's memory image. The simulation's
// parts of the screen's functions are the core's (space_battle_setup_scene_state,
// space_battle_scale_scene, space_battle_free_scene_state, space_battle_leave_view,
// space_battle_update_status, space_battle_apply_formation).
//
// Not ported yet: the panels (the weapon and formation buttons, the selection's
// information, the unit panel, the height marker, the retreat confirmation), the
// mouse and keys (selection, orders, camera moves: SpaceBattle_HandleMouse,
// SpaceBattleUI_HandleClicks, SpaceBattle_HandleKey), the HUD and line overlay
// callbacks, the selection models, the shot camera, the sounds and the music.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <array>
#include <map>
#include <string>
#include <cstdint>
#include <memory>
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
class Starmap;
struct TextureRecord;

class SpaceBattle : public Screen {
public:
    SpaceBattle(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }
    void set_starmap(Starmap* s) { starmap_ = s; }

    void enter() override; // SpaceBattle_EnterView (0x569f30)
    void frame() override; // SpaceBattleUI_Frame: SpaceBattleUI_HandleClicks per battle
    void draw() override;  // SpaceBattle_Draw (0x582ee0)
    void leave() override; // SpaceBattle_LeaveView (0x56a1b0)
    void tick() override;  // SpaceBattleUI_TickIfShown: SpaceBattleUI_Tick (0x581a40)

private:
    uint32_t battle() const; // g_pCurrentSpaceBattleData
    void setup_scene();                 // SpaceBattle_SetupScene (0x5764c0)
    void create_object_model(int k);    // SpaceBattle_CreateObjectModel (0x5718b0)
    void place_object_model(int k);     // SpaceBattle_PlaceObjectModel (0x570cf0), the scene's part
    void free_scene();                  // SpaceBattle_FreeScene (0x58a890)
    void scale_scene(float f);          // SpaceBattle_ScaleScene (0x58ccf0)
    void shift_scene(const float d[3]); // SpaceBattle_ShiftScene (0x58d4b0)
    void build_grid_lines();            // SpaceBattle_BuildGridLines (0x585d70)
    void start_camera_glide();          // SpaceBattle_StartCameraGlide (0x58aea0)
    void step_camera_glide();           // SpaceBattle_StepCameraGlide (0x58a2c0)
    void update_camera();               // SpaceBattle_UpdateCamera (0x5815f0)
    void start_leaving();               // SpaceBattle_StartLeaving (0x58d690)
    void twinkle_stars();               // SpaceBattle_TwinkleStars (0x56dd80)
    void load_shot_models();            // ShotEffects_LoadModels

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;
    Starmap* starmap_ = nullptr;

    bool built_ = false;
    // the battle's handles (the original keeps them in the battle record, +0x16d8..,
    // and in each object's +0x34): here in the screen
    std::shared_ptr<Model> objects_model_; // +0x1c70: the objects' empty model (object +0x1c68)
    Handle objects_parent_;
    std::vector<Handle> objects_;          // each object's model (+0x34)
    std::vector<int> object_lights_;       // its ambient light (+0x228), -1 for none
    Handle planet_, cloud_, cloud2_;       // +0x16ec, +0x16dc, +0x16e4
    Handle hud_, lines_;                   // +0x1bd0 (the five effect sets), +0x1be0 (the lines)
    std::array<Handle, 4> wing_sets_{};    // +0x1c40..+0x1c58
    std::array<Handle, 40> debris_{};      // +0x2058, 0x1c apart
    std::vector<Handle> shot_types_;       // each shot type's object (the type record's +0x34)
    std::array<std::shared_ptr<Model>, 4> wing_models_; // +0x15e4.. (the vad models)
    std::map<std::string, std::shared_ptr<Model>> unit_models_; // LoadUnitModelXVB's cache
    TextureRecord* szar_ = nullptr;        // +0x16d4 (szar.bmp)
};

} // namespace ig2::ui
