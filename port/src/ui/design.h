// The design screen (view 5): the player's unit designs, a list on the left, the
// chassis model in the middle with its pods, the slot list on the right; designs are
// made, changed, given new versions and sold here. Its state is the original's
// globals (g_DesignUI_*) in the game's memory image; the scene's objects and lights
// are the port's handles.
#pragma once

#include "ui/scene.h"
#include "ui/screen.h"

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

class Design : public Screen {
public:
    Design(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // DesignUI_EnterScreen (0x476980)
    void enter2() override; // DesignUI_EnterStep2 (0x479440): the screen's UI elements
    void enter3() override; // DesignUI_EnterStep3 (0x4798e0): which of them are on
    void frame() override;  // DesignUI_Frame (0x477bb0)
    void draw() override;   // DesignUI_Draw (0x47c610)
    void leave() override;  // DesignUI_LeaveScreen (0x476c90)
    void tick() override;   // DesignUI_Tick (0x47d420)
    void key(int vk, int ch, bool down) override; // DesignUI_OnKey (0x477710)

    // Input_HandleKeys' Enter and Escape in the design screen's text edit
    void end_name_edit(); // DesignUI_EndNameEdit (0x479dd0)
    void cancel_edit();   // DesignUI_CancelEdit (0x477a60)
    void rebuild_list() { if (built_) build_design_list(); } // the commands' DesignUI_BuildDesignList

    std::function<void()> update_game_logic, draw_frame;

private:
    static constexpr int kModels = 25; // g_DesignUI_ChassisModels: 0x138-byte records (24 walked)
    static constexpr int kCarousel = 40;

    uint8_t* shown_design();  // the edit copy while editing, else the selected design
    uint8_t* player_design(int index); // g_EmpireUnitDesigns[player] + index * 0x84
    bool any_item_fits(int slot, int min_status); // Design_ItemFitsSlot for any item 1..0xc0
    int slot_count(int race, int model);          // the chassis' slots with a type
    int slot_capacity(const uint8_t* d, int slot); // the slot's capacity, at most the item's MaxPerSlot
    bool ui_element_visible(int n);               // IsUIElementVisible (0x4e0280)
    void start_name_edit();                       // the design name's text edit (field 0x33)
    void finish_edit(bool replace);               // the "done" path: command 0x33
    void remove_pod_mark();                       // Light_Remove(g_DesignUI_PodMark)
    void clear_edit_state();                      // Editing off, the pod mark gone

    void build_design_list();      // DesignUI_BuildDesignList (0x479cb0)
    void start_new_version();      // DesignUI_StartNewVersion (0x477510)
    void load_scene();             // DesignUI_LoadScene (0x473ef0)
    void load_chassis_model(int model); // DesignUI_LoadChassisModel (0x471d40)
    void unload_chassis_models();  // DesignUI_UnloadChassisModels (0x471a20)
    void add_overlay_objects();    // the status icons, the callbacks and the UI layers
    void remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2 and the callbacks
    void update_pods(int race, int model); // DesignUI_UpdatePods (0x471b30)
    void colour_pod(int model, int pod, Handle h, bool dim, float level, bool selected); // DesignUI_ColourPod (0x471740)
    void update_pod_visibility(int race);  // DesignUI_UpdatePodVisibility (0x473340)
    void update_pod_picking(int race);     // DesignUI_UpdatePodPicking (0x473500)
    void update_button_textures();         // DesignUI_UpdateButtonTextures (0x472070)
    void show_carousel_tooltip(int i);     // DesignUI_ShowCarouselTooltip (0x472210)
    void fit_carousel_item();              // DesignUI_FitCarouselItem (0x472420)
    void update_carousel_hover();          // DesignUI_UpdateCarouselHover (0x472590)
    void load_carousel_models();           // DesignUI_LoadCarouselModels (0x4727c0)
    void unload_carousel_models();         // the carousel's loaded models unregistered
    void update_item_carousel();           // DesignUI_UpdateItemCarousel (0x472c70)
    bool is_right_press_on_model();        // DesignUI_IsRightPressOnModel (0x4744b0)
    void update_scene();                   // DesignUI_UpdateScene (0x474610)
    void draw_texts();                     // DesignUI_DrawTexts (0x479f00)
    void draw_menus();                     // DesignUI_DrawMenus (0x47bff0)
    void button_anim(int button, float frame); // a button's model to the frame
    bool carousel_screen_pos(Handle h, float& sx, float& sy); // Camera_WorldToScreen of an item, 640 units
    std::string sell_text();               // "sell: value"
    std::string new_version_line();        // the new version's cost line

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    std::vector<int> list_; // g_DesignUI_List: index 1.. the listed designs
    Handle background_;     // g_DesignUI_BackgroundObj: desbck.xvb
    Handle child0_;         // g_DesignUI_BackgroundChild0
    Handle models_[kModels];   // g_DesignUI_ChassisModels
    float model_matrix_[kModels][9] = {}; // g_DesignUI_ChassisModels_Matrix
    struct PodLight {
        Handle h;
        int light = -1;
    };
    PodLight pod_lights_[kModels][0x1a]; // g_DesignUI_ChassisModels_PodObjects
    struct CarouselItem {
        Handle h;      // +8
        int light = -1; // +0x14
    };
    CarouselItem carousel_[kCarousel];
    Handle selected_pod_; // g_DesignUI_SelectedPodObject
    Handle overlay_[5];
    Handle texts_object_, menus_object_;
    int ambient_light_ = -1, main_light_ = -1, orange_light_ = -1, blue_light_ = -1;
    TextureRecord* panel_tex_[3] = {nullptr, nullptr, nullptr}; // g_DesignPanel1..3Texture
    TextureRecord* button_tex_[6] = {}; // the textures set on the 6 buttons (g_DesignUI_ButtonMaterials)
};

} // namespace ig2::ui
