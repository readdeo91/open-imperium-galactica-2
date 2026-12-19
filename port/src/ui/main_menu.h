// The main menu (view 15): the drifting space scene (the galaxy, the star clouds, the
// meteors and the race flags flying past) and the ring of menu items circling in it:
// the top level (credits, exit, load, multiplayer, single player, tutorial), the
// single player menu (campaign, scenario, back), the multiplayer menu and the
// tutorial menu. A ring item is clicked by its label's place on the screen (a hit
// test in the scene's draw) or through a UI element placed over it; the frame
// handler takes the elements. Leaving, the scene flies off and the loading picture
// closes in before the game starts. The original's code is MainMenuUI_* and
// MainMenu_* (misc.c ≈ 72440-78560); its state is the original's globals in the
// game's memory image.
//
// Not ported: the intro videos and credits.bik, the fly-by sounds and the music, the
// CD checks (taken as passed), the network (the join panel, IRC, lobby), the debug
// game, the campaign's race intro videos, the tutorial's script.
//
// The scenario panel (single player, Scenarios) lists the Skirmish entry and the
// scenario\*.dsc files (ScenarioList_Build); when the menu is left, the Skirmish
// entry's settings start a free game through Skirmish_StartGame and a scenario starts
// through Scenario_StartSinglePlayer (core/scenario.h). The tutorial rings start the
// tutorial's map; the campaign start runs when g_MainMenu_CampaignStarting is set.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <cstdint>
#include <functional>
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
struct TextureRecord;

class MainMenu : public Screen {
public:
    // debugging (IG2_INPUT's tutorial action): as the tutorial menu's ring n (1..5) clicked
    void debug_start_tutorial(int n);
    MainMenu(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // MainMenuUI_EnterScreen (0x4ca700)
    void enter2() override; // MainMenuUI_EnterStep2 (0x4cc390): the screen's UI elements
    void enter3() override; // MainMenuUI_EnterStep3 (0x4cca60): which are on
    void frame() override;  // MainMenuUI_Frame (0x4cb990)
    void leave() override;  // MainMenuUI_LeaveScreen (0x4cb0c0)
    void tick() override;   // MenuScreens_Update (0x4d04d0)
    void draw() override;   // MainMenuUI_Draw (0x4ccc20)
    void key(int vk, int ch, bool down) override; // MainMenuUI_OnKey (0x4d1230)

    void go_back();           // MainMenu_GoBack (0x4d1280): Escape
    void cancel_text_edit();  // MainMenu_CancelTextEdit (0x4ce660): Escape in the edit
    void confirm_text_edit(); // MainMenu_ConfirmTextEdit (0x4ce6f0): Enter in the edit
    void update_scene();      // MainMenu_UpdateScene (0x4c6c00): the options screen's too

    // UpdateGameLogic and Game_DrawFrame, for the leaving animation's loop
    std::function<void()> update_game_logic, draw_frame;
    // exit(0): the exit ring
    std::function<void()> exit_program;

private:
    void build_scene();                  // MainMenu_BuildScene (0x4c5980)
    void create_ring_items();            // MainMenu_CreateRingItems (0x4c5740)
    void start_flag_flight(int i);       // MainMenu_StartFlagFlight (0x4c4c70)
    void fill_box_cloud(uint32_t pts, int n, float r, float g, float b, int alpha, float x0, float y0, float z0,
                        float step); // MainMenu_FillBoxCloud (0x4c50b0)
    void fill_spiral_cloud(uint32_t pts, int n, float r, float g, float b, int alpha, float x0, float y0, float z0,
                           float scale); // MainMenu_FillSpiralCloud (0x4c53e0)
    void ring_menus();                   // UpdateScene's menus (the hit tests and the elements)
    bool ring_screen(int item, float& sx, float& sy); // the label's place, WorldToScreen at 640 x 480
    void ring_element(int number, int item, int tooltip, float ws, float hs); // an element over a ring item
    bool ring_hit(int item, float ws, float hs);       // the mouse on a ring item's label
    void open_scenario_list(const std::string& name); // MainMenu_OpenScenarioList (0x4ca530)
    void build_scenario_list();          // ScenarioList_Build (0x52be4c)
    void add_scenario_file(const std::string& path); // ScenarioList_AddFile (0x52b5ff)
    void free_scenario_list();           // ScenarioList_Free (0x52c198)
    void set_scenario_picture(int i);    // UIImage_SetName(0x3e, the entry's picture), reloaded
    void skirmish_defaults(int i);       // the Skirmish entry picked: its race, the rest 3 / 2
    void scenario_frame();               // MainMenuUI_Frame's scenario panel part
    void draw_panels();                  // MainMenuUI_DrawPanels (0x4cebb0)
    void draw_texts();                   // MainMenuUI_DrawTexts (0x4ccc30)
    void draw_scenario_texts();          // its scenario panel part
    void draw_net_error();               // MainMenuUI_DrawNetError (0x4d0050)
    void remove_objects();
    void load_empire_info_text();        // LoadEmpireInfoText (0x4ca330)
    void build_campaign_screen();        // MainMenu_BuildCampaignScreen (0x4c4880)
    void save_emblem_homes();            // MainMenu_SaveEmblemHomes (0x4c2f60)
    void reset_emblems();                // MainMenu_ResetEmblems (0x4c30e0)
    void place_emblem(int race, float x, float y, float z, float transparency, float out[3]); // MainMenu_PlaceEmblem (0x4c3620)
    void update_race_emblems();          // MainMenu_UpdateRaceEmblems (0x4c40e0)
    void type_race_intro();              // MainMenu_TypeRaceIntro (0x4d0260)
    void draw_race_intro();              // MainMenu_DrawRaceIntro (0x4c3a30)
    void campaign_tick();                // MenuScreens_Update's campaign screen part

    // a g_ScenarioList entry (0x9c bytes): +0 title, +4 the .scn file, +8 the picture,
    // +0xc ten description lines, +0x34 difficulty, +0x38 race, +0x3c the file's name,
    // +0x40 ten high scores, +0x68 their names, +0x90 the Skirmish mark (+0x94 1, +0x98
    // 7: unused here)
    struct Scenario {
        std::string title, file, picture;
        std::string desc[10];
        int difficulty = 0, race = 1;
        std::string name;
        int scores[10] = {};
        std::string score_names[10];
        int skirmish = 0;
    };
    std::vector<Scenario> scenarios_; // g_ScenarioList (its count also at 0xa9d4f8)

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false; // the scene is the menu's (kept for the lobby and the options)
    bool overlays_ = false;
    Handle loadi1_, loadi2_, galaxy_;
    Handle sprites_[10];  // g_MainMenu_Sprites1Obj .. 10
    Handle meteors_[3];   // g_MainMenu_MeteorObj
    Handle flags_[8];     // g_MainMenu_FlagObj
    int flag_lights_[8] = {};
    Handle rings_[10], labels_[10]; // g_MainMenu_RingItems: the korke1 ring and its szrke label
    Handle korke_[8];     // g_MainMenu_KorkeRings (the lobby's; hidden here)
    Handle background_;   // g_MainMenuUI_BackgroundObj: the campaign screen's kezdo_ model
    int emblem_lights_[3] = {-1, -1, -1}; // g_MainMenu_EmblemLight .. 2 (on sub-objects 2, 0, 1)
    int campaign_light_ = -1;             // g_MainMenu_CampaignLight (on the background)
    int light1_ = -1, light2_ = -1; // g_MainMenu_Light, g_MainMenu_Light2
    Handle overlay_[5];   // the status icons, layer 1, layer 2, the status texts, layer 3
    Handle panels_object_, texts_object_, net_error_object_;
    TextureRecord* load_textures_[3] = {};
    TextureRecord* top_[6] = {};
    TextureRecord* top_sel_[6] = {};
    TextureRecord* single_[3] = {};
    TextureRecord* single_sel_[3] = {};
    TextureRecord* multi_[4] = {};
    TextureRecord* multi_sel_[4] = {};
    TextureRecord* difficulty_[3] = {};
    TextureRecord* difficulty_sel_[3] = {};
    TextureRecord* tutorial_[6] = {};
    TextureRecord* tutorial_sel_[6] = {};
};

} // namespace ig2::ui
