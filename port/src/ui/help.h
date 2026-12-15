// The help screen (view 1): the topics of help\helpmain.txt in a list on the left,
// with the chosen topic's subtopics under it; the topic's text (help\<file>, read
// from HELP.DAT) word-wrapped at 69 columns with its <C>olour, <F>ont and <P>icture
// tags, scrolled by the two buttons and the scroll bar. Two glowing panels open over
// the screen it came from (the capture, UI image 0x35). The original's code is
// HelpUI_ (misc.c ≈ 56060-57900); its state is the original's globals in the game's
// memory image.
//
// Not ported: the opening's laser boxes and sparks (UI_DrawLaserBox, UISpark_Draw).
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

class Help : public Screen {
public:
    Help(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // HelpUI_EnterScreen (0x4a4860)
    void enter2() override; // HelpUI_CreateControls (0x4a4de0): the screen's UI elements
    void enter3() override; // HelpUI_NoOp (0x4a4fd0)
    void frame() override;  // HelpUI_Frame (0x4a4ca0)
    void draw() override;   // HelpUI_Draw (0x4a5f40)
    void leave() override;  // HelpUI_LeaveScreen (0x4a4bc0)
    void tick() override;   // HelpUI_Tick (0x4a4fe0)

    // UpdateGameLogic and Game_DrawFrame, for the closing animation's loop (and the
    // original's UpdateGameLogic every 10 bytes of helpmain.txt)
    std::function<void()> update_game_logic, draw_frame;

private:
    int read_file(const std::string& path, int max, uint32_t out); // FileBuffer_ReadWhole
    void load_topic();               // the topic's text, pictures and line table (EnterScreen's and a click's)
    void wrap_line(const char* src, uint32_t out, int at, bool new_line); // HelpUI_WrapLine (0x4a3920)
    int load_topic_text(const std::string& path, int max, uint32_t out); // HelpUI_LoadTopicText (0x4a3cd0)
    void build_line_table();         // HelpUI_BuildLineTable (0x4a3fc0)
    void parse_tag_at(int pos);      // HelpUI_ParseTagAt (0x4a4140)
    int picture_id(const std::string& name); // the <P> name's UI image (0x23 + its index), or the last one
    void draw_pictures_above(int first); // HelpUI_DrawPicturesAbove (0x4a42c0)
    void draw_visible_pictures(int first); // HelpUI_DrawVisiblePictures (0x4a4460)
    void draw_picture(int id, int x, int y); // UIImage_DrawToBackBuffer (0x4984c0)
    void load_topic_pictures();      // HelpUI_LoadTopicPictures (0x4a46a0)
    void build_scene();              // HelpUI_BuildScene (0x4a36c0)
    void draw_panels();              // HelpUI_DrawPanels (0x4a52e0)
    void draw_scrollbar();           // HelpUI_DrawScrollbar (0x4a5090)
    void render_callback();          // HelpUI_RenderCallback (0x4a5580)
    void remove_overlay_objects();   // UI_CleanupGlobalObjects1 / 2, the screen's objects

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    bool built_ = false;
    Handle overlay_[8];   // the tint quad, the status icons, the layers, the status texts
    Handle panels_object_, render_object_, empty_object_; // g_HelpUI_PanelsObject, RenderObject, EmptyObject
    int last_picture_ = -1; // the pictures' stack slot (kept when a name is not found)
};

} // namespace ig2::ui
