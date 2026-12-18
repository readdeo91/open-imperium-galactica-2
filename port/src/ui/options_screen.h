// The options screen (view 13): the load, save and quit buttons, the 24 save slots
// (the selected one named in a text edit to save), the three tabs (sound: the music
// and sound volume sliders; graphics: the gamma slider, the graphics switches and the
// four presets; game: the game switches) over the screen it came from (the capture,
// UI image 0x35). The original's code is OptionsUI_ (misc.c ≈ 90280-93600); its state
// is the original's globals in the game's memory image.
//
// The port's saves: a slot shows the port's save<N>.ig2save in the --save-dir folder
// when there is one, else the original's Saves\save<N>.sav in the game folder. Saving
// writes save<N>.ig2save there (the port does not write the original's format), and
// nothing without --save-dir. Loading starts the program again on the slot's file
// (load_save): a Game cannot be swapped under the screens.
//
// Not ported: the opening's laser boxes and sparks (UI_DrawLaserBox, UISpark_Draw),
// the sound (SetGlobalSoundVolume, the click), the gamma ramp, the registry (the
// settings last until the program ends), the load's race video
// (PlaySpecificCDEntryVideo), the network game's and the main menu's paths
// (MainMenu_UpdateScene, Net_ExitToMainScreen), the tutorial voice.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

#include <cstdint>
#include <filesystem>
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
struct TLVertex;

class OptionsScreen : public Screen {
public:
    OptionsScreen(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // OptionsUI_EnterScreen (0x4ed1b0)
    void enter2() override; // OptionsUI_EnterStep2 (0x4ef310): the screen's UI elements
    void enter3() override; // OptionsUI_EnterStep3 (0x4ef820): which of them are on
    void frame() override;  // OptionsUI_Frame (0x4ee250)
    void draw() override;   // OptionsUI_Draw (0x4ece90)
    void leave() override;  // OptionsUI_LeaveScreen (0x4ede20)
    void tick() override;   // OptionsUI_Tick (0x4edd90)

    // Input_HandleKeys' Enter and Escape in the save name's text edit
    void save_named_game();  // OptionsUI_SaveNamedGame (0x4efc90)
    void cancel_save_name(); // OptionsUI_CancelSaveName (0x4efd20)

    std::function<void()> update_game_logic, draw_frame;
    // MainMenu_UpdateScene: the main menu's scene behind the screen opened from it
    std::function<void()> main_menu_scene;
    // the original's saves folder's parent (Saves\save<N>.sav)
    std::filesystem::path game_dir;
    // ProcessGameSaveLoad(slot, "", 1): the program started again on the file
    std::function<void(const std::filesystem::path&)> load_save;

private:
    void read_slot_headers();            // Save_ReadSlotHeader (0x52a606) for slots 1..24
    void save_slot(int slot, const std::string& name); // ProcessGameSaveLoad(slot, name, 2)
    void return_to_view();               // back to g_OptionsUI_ReturnView (11: the starmap, queued)
    void build_scene();                  // EnterScreen's scene and overlay objects
    void remove_overlay_objects();       // UI_CleanupGlobalObjects1 / 2, the screen's objects
    void draw_panels();                  // OptionsUI_DrawPanels (0x4eb820)
    void draw_texts();                   // OptionsUI_DrawTexts (0x4efd70)
    void draw_switches();                // OptionsUI_DrawSwitches (0x4eb310)
    void apply_preset(int preset);       // the graphics presets' buttons (Frame)
    bool tutorial() const;               // in the tutorial (and not the demo)
    std::string text_edit_name();        // g_TextEdit_Buffer's text
    void add_line(std::vector<TLVertex>& list, int x1, int y1, uint32_t c1, int x2, int y2, uint32_t c2); // Line2DList_Add
    void draw_vertex_array(const std::vector<TLVertex>& list); // DrawVertexArray, additive

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    Handle overlay_[8];   // the tint quad, the status icons, the layers, the status texts
    Handle panels_object_, texts_object_, empty_object_; // g_OptionsUI_PanelsObject, TextsObject, EmptyObject
    std::filesystem::path slot_file_[25]; // the file each slot's header was read from
};

} // namespace ig2::ui
