// The spies screen (view 7): the player's agents on a turning carousel (their faces on
// the places of spybck2a), the selected agent's details and skills on the left, the
// order being given (the mission, the empire, its targets, the days, the chance, the
// cost) or the agent's mission on the right, and the reports of finished missions in
// place of the order. The original's code is SpyUI_ (misc.c ≈ 140760-144400) and
// ProcessSpyUIAction (spy.c); its state is the original's globals in the game's memory
// image. The orders go to the core as the original's commands 0x47-0x4c.
//
// Not ported: the sounds, the face animations (anim\fejek\*.ani on the circle) and the
// demo mode.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <cstdint>
#include <functional>
#include <string>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

class Assets;
class Draw2D;
class Text;
class TopBar;
class UIPrims;
struct TextureRecord;

class Spies : public Screen {
public:
    Spies(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // SpyUI_Enter (0x593c90)
    void enter2() override; // SpyUI_CreateElements (0x595940)
    void enter3() override; // SpyUI_Refresh (0x596050)
    void frame() override;  // ProcessSpyUIAction (0x594090)
    void draw() override;   // SpyUI_Draw (0x59b1b0)
    void leave() override;  // SpyUI_Close (0x593ee0)
    void tick() override;   // SpyUI_Tick (0x59ef80)
    void key(int vk, int ch, bool down) override; // SpyUI_HandleArrowKeys (0x593b40)

    std::function<void()> update_game_logic, draw_frame;

private:
    // the helpers the original repeats inline
    int16_t state(int slot);       // g_Spy_State of the player's agent
    void reset_order(bool active, bool changed); // the order and the lists cleared
    int rebuild_carousel();        // g_SpyUI_CarouselSpies from the agents; the selected one's place (-1)
    void show_report();            // the first report shown (g_SpyUI_ShownReportType)
    void drop_report();            // the first report removed from the queue
    void skip_empty_slots();       // the selected agent moved off empty slots, up then down
    float mission_cost(int m, int level); // a mission's cost (training: the level's) x the race's factor
    int hire_cost();               // the report's agent's price (rank x factor x 3000)
    bool reorder_offered();        // the report's "again" button's test (Refresh, Draw, DrawInfo)
    void set_status_message(const std::string& text); // SetStatusMessage

    // the scene (spies_draw.cpp)
    void initialize_scene();       // SpyUI_InitializeScene (0x592770)
    void update_scene();           // SpyUI_UpdateScene (0x592f20)
    void update_agent_carousel();  // SpyUI_UpdateAgentCarousel (0x591e30)
    void turn_carousel_to_selected(); // SpyUI_TurnCarouselToSelected (0x592510)
    void place_screen_pos(Handle h); // GetObjectProperties x 1024, WorldToScreen, over 639 / (width - 1)
    void remove_place_lights();    // Light_Remove of the places' lights
    void draw_reports();           // SpyUI_DrawReports (0x596ca0)
    void draw_names();             // the agents' names under the places (0x591680)
    void draw_info();              // SpyUI_DrawInfo (0x596d20)
    void draw_report_texts();      // DrawInfo's report part
    void draw_action_menu();       // SpyUI_DrawActionMenu (0x59a830)
    void remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2, the screen's objects
    std::string mission_name(int m);
    std::string empire_name(int e); // g_Empire_RaceNames_Array
    std::string training_level_text(int level); // g_SpyUI_TrainingLevelText
    std::string target_kind_text(int kind);     // g_SpyUI_TargetKindText

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    Handle overlay_[8]; // the tint quad, the layers, the status icons and texts
    Handle background_, child0_, bg2a_, bg2b_, circle_; // g_SpyUI_BackgroundObj, Child0, Background2a/2b, CircleObj
    Handle place_obj_[12];   // g_SpyUI_PlaceObj: the face of each place
    Handle status_icon_[12]; // g_SpyUI_StatusIconObj
    Handle reports_object_, scene_object_, action_menu_object_;
    int place_light_[12] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    int ambient_light_ = -1, white_light_ = -1, orange_light_ = -1, blue_light_ = -1;
    TextureRecord* race_textures_[16] = {};   // g_SpyUI_RaceAgentTextures
    TextureRecord* status_textures_[35] = {}; // g_SpyUI_StatusTextures
    std::string training_text_[5]; // SpyUI_Enter's text(7, 6, 1..5)
    std::string kind_text_[5];      // text(7, 6, 6..10)
};

} // namespace ig2::ui
