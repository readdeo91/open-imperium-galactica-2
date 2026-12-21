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
    void set_starmap(Starmap* s);

    void enter() override; // SpaceBattle_EnterView (0x569f30)
    void enter2() override; // SpaceBattle_CreateUIElements (0x56a440)
    void key(int vk, int ch, bool down) override; // SpaceBattle_HandleKey (0x56b290)
    void frame() override; // SpaceBattleUI_Frame (0x56a300): SpaceBattleUI_HandleClicks per battle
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
    void update_weapon_buttons();       // SpaceBattle_UpdateWeaponButtons (0x582b00)
    void update_status_panel(uint32_t b); // SpaceBattle_UpdateStatus (0x58d7b0), the screen's part
    void retreat_confirm_input();       // SpaceBattle_Draw's part: the retreat confirmation's release
    void draw_retreat_confirm();        // SpaceBattle_DrawRetreatConfirm (0x56dac0)
    void update_marker_fades(uint32_t b, int dt); // SpaceBattle_UpdateMarkerFades (0x58b2f0)
    void pick_selection_model(uint32_t b); // SpaceBattle_PickSelectionModel (0x576410)
    void update_selection_model();      // SpaceBattle_UpdateSelectionModel (0x5706e0)
    void update_height_marker(uint32_t b); // SpaceBattle_UpdateHeightMarker (0x58a8b0)
    void draw_unit_panel(int x, int y);  // SpaceBattle_DrawUnitPanel (0x58f0a0)
    void draw_selection_info(int x, int y, int flags); // SpaceBattle_DrawSelectionInfo (0x58e410)
    void health_bar(int value, int max, int x, int y, int w, int alpha); // DrawHealthBar (0x408660)
    void draw_gun_markers();               // SpaceBattle_DrawProjectileMarkers (0x56df60)
    void draw_line_overlay();              // SpaceBattle_DrawLineOverlay (0x56fe50)
    void draw_hud();                       // SpaceBattle_DrawHud (0x56e510)
    // DrawRotoSprite (0x4fdce0)(list, texture, count, Z, additive): each entry two
    // corners (x, y, z, rhw, colour, specular, u, v), drawn as a quad
    void draw_roto_sprite(const std::vector<std::array<TLVertex, 2>>& list, TextureRecord* tex, bool z, bool additive);
    void draw_combat_effects();
    void draw_bolt(uint32_t bolt);
    // The textured strip through points (0x500240), `width` wide on the screen by depth
    void draw_bolt_strip(const std::vector<std::array<float, 3>>& points, const std::vector<uint32_t>& colours, float width,
                         float repeats, float slide);
    // the mouse (space_battle_mouse.cpp), each on the battle given
    void handle_clicks(uint32_t b);        // SpaceBattleUI_HandleClicks (0x588510)
    void handle_mouse(uint32_t b);         // SpaceBattle_HandleMouse (0x58c0a0)
    void update_hover_and_box(uint32_t b); // SpaceBattle_UpdateHoverAndBox (0x58b560)
    void click_select(uint32_t b);         // SpaceBattle_ClickSelect (0x589de0)
    void order_at_cursor(uint32_t b);      // SpaceBattle_OrderAtCursor (0x589500)
    void start_height_drag(uint32_t b);    // SpaceBattle_StartHeightDrag (0x58a160)
    void toggle_focus_camera(uint32_t b);  // SpaceBattle_ToggleFocusCamera (0x58fa20)
    void reverse_camera_glide(uint32_t b); // SpaceBattle_ReverseCameraGlide (0x58a1f0)
    bool get_focus_centre(uint32_t b, float* centre, float* distance); // SpaceBattle_GetFocusCentre (0x58aba0)
    void toggle_defence_selection(uint32_t b, int k); // SpaceBattle_ToggleDefenceSelection
    void clear_selection(uint32_t b);
    void select_all_own(uint32_t b);          // SpaceBattle_SelectAllOwn (0x5876d0)
    void select_group(uint32_t b, int group); // SpaceBattle_SelectGroup (0x58c810)
    void screen_to_world(float x, float y, float plane_x, float out[3]) const; // Camera_ScreenToWorld (0x4fca40)
    bool object_screen_place(uint32_t b, int k, float out[3]) const;
    void defence_screen_place(uint32_t d, float out[3]) const;
    void draw_line_table(int x1, int y1, int x2, int y2, int colour, int alpha); // DrawLine_TableColour (0x4988e0)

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
    Handle overlay_;                       // +0x1c60 (in the world): SpaceBattle_DrawLineOverlay
    std::array<Handle, 4> wing_sets_{};    // +0x1c40..+0x1c58
    std::array<Handle, 40> debris_{};      // +0x2058, 0x1c apart
    std::array<std::array<Handle, 3>, 10> buttons_{}; // +0x24b8, 0x94 apart: icon, clock, "no"
    std::vector<Handle> rings_;            // each object's selection ring (+0x3c)
    std::array<Handle, 2> markers_{};      // +0x1be8 the height marker, +0x1bf0
    Handle sel_model_;                     // g_SpaceBattle_SelModelObj
    float sel_matrix_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; // g_SpaceBattle_SelModelMatrix
    std::vector<Handle> shot_types_;       // each shot type's object (the type record's +0x34)
    std::array<std::shared_ptr<Model>, 4> wing_models_; // +0x15e4.. (the vad models)
    std::map<std::string, std::shared_ptr<Model>> unit_models_; // LoadUnitModelXVB's cache
    TextureRecord* lightning_ = nullptr;   // g_LightningTexture (villam.bmp)
    TextureRecord* flare_ = nullptr;       // g_FlareTexture (flare.bmp)
    TextureRecord* szar_ = nullptr;        // +0x16d4 (szar.bmp)
};

} // namespace ig2::ui
