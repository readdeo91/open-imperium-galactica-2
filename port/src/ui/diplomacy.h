// The diplomacy screen (view 6): the empires the player has met as balls around a
// tube (their race's square on each), the chosen one's information on the right, the
// menus of what to say to it (DiploMenu_*: 66 pop-up menus of the original), the
// sentences composed from the diplomac\*.eng texts (DiploText_Compose), and the
// answers and offers from the other empires. The original's code is DiplomacyUI_*,
// DiploMenu_*, DiploOffer_*, DiploText_Compose, Diplomacy_FormatEventItems and
// DiplomacyUI_HandleConversation (misc.c ≈ 38000-48000); its state is the original's
// globals in the game's memory image. The messages go to the core as the original's
// commands 0x3e (an offer), 0x3f (an answer) and 0x40 (taken back).
//
// Not ported: the sounds, the heads' animations (anim\fejek\*.ani on the circle), the
// tutorial's signal and the demo mode.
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

class Diplomacy : public Screen {
public:
    Diplomacy(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // DiplomacyUI_EnterScreen (0x489220)
    void enter2() override; // DiplomacyUI_EnterStep2
    void frame() override;  // DiplomacyUI_Frame
    void draw() override;   // DiplomacyUI_Draw (0x48f220)
    void leave() override;  // DiplomacyUI_LeaveScreen
    void tick() override;   // DiplomacyUI_Tick (0x48f270)

    std::function<void()> update_game_logic, draw_frame;

private:
    // the texts (diplomacy.cpp)
    void load_text_strings();                    // Diplomacy_LoadTextStrings
    void format_hostage_name(int e, int kind);   // Diplomacy_FormatHostageName
    void format_event_items(int e, int cat, int k1, int v1, int k2, int v2); // Diplomacy_FormatEventItems
    void compose(int file, uint32_t out, int a, int b, int c, int d, const std::string& p7, const std::string& p8,
                 const std::string& p9, bool p10, int p11); // DiploText_Compose (0x484640)
    void reset_menus();          // DiplomacyUI_ResetMenus: the deal's line (g_DiploMenu_LineText)
    void set_from_menu();        // DiploOffer_SetFromMenu
    void set_money_from_menu();  // DiploOffer_SetMoneyFromMenu
    bool asked_tech_is_finished(); // DiploEvent_AskedTechIsFinished
    void send_offer(int from, int to, int flag, int cat, int k1, int v1, int k2, int v2, int p5, int variant); // Diplomacy_SendOfferCommand
    void send_reply(int replier, int to, int counter, int accepted, int answers, int cat, int k1, int v1, int k2, int v2,
                    int p5, int variant); // Diplomacy_SendReplyCommand
    int relationship(int e1, int e2, int mode, int request, bool forced);
    std::string race_name(int r);        // g_RaceName
    std::string empire_race_name(int e); // g_Empire_RaceNames_Array
    std::string cstr(uint32_t addr, std::size_t max = 0x200);
    void put(uint32_t addr, const std::string& s, std::size_t max = 0x200); // strcpy
    void cat(uint32_t addr, const std::string& s, std::size_t max = 0x200); // strcat
    int event_id(int ev);                // the event's empire (-1 for none)

    // the menus (diplomacy_menus.cpp)
    void setup_base_menus();             // DiplomacyUI_SetupBaseMenus (0x484ef0)
    void setup_menus();                  // DiplomacyUI_SetupMenus
    void setup_partner_menus();          // DiplomacyUI_SetupPartnerMenus
    void fill_offer_menus();             // DiplomacyUI_FillOfferMenus
    void build_specials_menu();          // DiplomacyUI_BuildSpecialsMenu
    bool menu_mouse_over(int n);         // DiploMenu_IsMouseOver
    void menu_draw(int n);               // DiploMenu_Draw (0x4885a0)
    void menu_draw_submenu(int p, int s); // DiploMenu_DrawSubmenu
    void menu_place_submenu(int c, int p); // DiploMenu_PlaceSubmenu
    void menu_set_item(int n, int k, const std::string& text, int sub, int value = 0);
    int max_item_len(int n);

    // the conversation (diplomacy_conv.cpp)
    void handle_conversation();          // DiplomacyUI_HandleConversation (0x489d10)
    void hover_reset(int n, int items);  // the pattern its menus with submenus repeat
    void unselect_outside(int n);        // the pattern its one-row menus repeat
    bool press_on(int n, int item);      // a press over menu n on its item
    bool click_item(int n, bool skip);   // a held click on menu n's hovered item
    void item_line(uint32_t buf, int kind, int value, int hostage_empire, bool hostage); // block F's items

    // the scene (diplomacy_draw.cpp)
    void build_scene();                  // DiplomacyUI_BuildScene
    void update_scene();                 // DiplomacyUI_UpdateScene (0x48e4b0)
    void animate_scene();                // DiplomacyUI_AnimateScene
    void update_event_squares();         // DiplomacyUI_UpdateEventSquares (0x47e3f0)
    bool click_event_object(int i);      // DiplomacyUI_ClickEventObject
    void remove_red_lights();
    void remove_light(Handle h, int& light, uint8_t* flag);
    void remove_overlay_objects();

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    std::vector<uint8_t> files_[3]; // g_DiplomacyTextBuffers (the size + 0x32 zero bytes)
    Handle overlay_[8];             // the tint quad, the layers, the status icons and texts
    Handle conversation_object_, scene_object_;
    Handle background_, child0_, tube_, circle_; // g_DiplomacyUI_BackgroundObj, Child0, Tube, CircleObj
    struct Event {                  // g_DiplomacyUI_EventObjects (0x6c bytes each)
        Handle ball, square;
        int red = -1, blue = -1, green = -1; // the lights on the ball (+0x18, +0x19, +0x1a)
        int current = -1, glow = -1;         // the lights on the square (+0x68, +0x69)
        uint8_t red_on = 0, blue_on = 0, green_on = 0, current_on = 0, glow_on = 0;
    } events_[6];
    int ambient_light_ = -1, white_light_ = -1, orange_light_ = -1, blue_light_ = -1, circle_light_ = -1;
    TextureRecord* race_textures_[16] = {}; // g_DiplomacyUI_RaceTextures: 1a.bmp, 1b.bmp, ...
    std::string head_path_;   // g_Diplomacy_HeadAnimPath (anim\fejek\<race>)
    std::string loaded_head_; // Ani_GetFileName: the head animation last started (not played)
};

} // namespace ig2::ui
