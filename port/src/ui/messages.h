// The messages screen (view 10): the story's messages, the console in 3D
// (vector\messages\messbck.xvb) opening over the screen it came from, the list of
// the messages (four rows), the message typed out letter by letter, and the answers
// to choose from. The original's code is MessagesUI_ / MessageUI_ / MessageText_
// (misc.c ≈ 78590-83300). Its state is the original's globals in the game's memory
// image; the scene's objects are the port's handles.
//
// Not ported: the videos (Bink: the sender's talk, wait and end animations) and the
// voices and sounds; the animation files of a message block
// (MessageAnims_GetBlockFiles).
#pragma once

#include "ui/bmp.h"
#include "ui/device.h"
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

class Messages : public Screen {
public:
    Messages(Game& game, Scene& scene, Assets& assets, Draw2D& draw, UIPrims& prims, Text& text, TopBar& top_bar)
        : game_(game), scene_(scene), assets_(assets), draw_(draw), prims_(prims), text_(text), top_bar_(top_bar)
    {
    }

    void enter() override;  // MessagesUI_EnterScreen (0x4d53f0)
    void enter2() override; // MessagesUI_EnterStep2 (0x4d68a0): the screen's UI elements
    void enter3() override; // MessagesUI_EnterStep3 (0x4d6bd0): which of them are on
    void frame() override;  // MessagesUI_Frame (0x4d6410)
    void draw() override;   // MessagesUI_Draw (0x4d2180)
    void leave() override;  // MessagesUI_LeaveScreen (0x4d5ee0)
    void tick() override;   // MessagesUI_Tick (0x4d9400)

    // debugging (IG2_INPUT's msgmap): g_MsgBlock_MapId = map, and RenderMessageUI
    void debug_show_map(int map);
    void key(int vk, int ch, bool down) override; // MessagesUI_HandleKey (0x4d9740)

    // UpdateGameLogic and Game_DrawFrame, for the closing animation's loop
    std::function<void()> update_game_logic, draw_frame;

private:
    void build_scene();          // MessagesUI_BuildScene (0x4d1dd0)
    void remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2
    void open_message();         // MessagesUI_OpenMessage (0x4d4e90)
    void choose_answer();        // MessagesUI_ChooseAnswer (0x4d6090)
    void update_answer_hover();  // MessagesUI_UpdateAnswerHover (0x4d6270)
    void draw_texts();           // MessagesUI_DrawTexts (0x4d8510)
    void draw_map();             // MessagesUI_DrawMap (0x4d9350)
    void draw_overlay();         // MessagesUI_DrawOverlay (0x4d82d0)
    // the videos' state (the videos themselves are not ported)
    void play_talk_video();      // MessagesUI_PlayTalkVideo (0x4d17e0)
    void play_end_video();       // MessagesUI_PlayEndVideo (0x4d19f0)
    void play_wait_video();      // MessagesUI_PlayWaitVideo (0x4d1b90)
    void play_alien_sound();     // MessagesUI_PlayAlienSound (0x4d2620)
    void stop_voice();           // MessageVoice_Stop, the alien sounds stopped, no voice pending

    // the text engine (messages_text.cpp)
    void load_message_files();   // MessageUI_LoadMessageFiles (0x4d4dc0)
    void load_answers(int pos);  // MessageUI_LoadAnswers (0x4d41e0)
    int add_block(int number, int from); // MessageText_AddBlock (0x4d4bb0): the next search start, or -1
    void add_blocks(int number);          // the loop over add_block from 0 until -1
    void parse_header(int pos);           // MsgBlock_ParseHeader (0x4d4970)
    void add_line(uint32_t src, uint32_t dst, int at, bool join, bool speaker2); // MessageText_AddLine (0x4d3230)
    void copy_line(uint32_t src, uint32_t dst); // MessageText_CopyLine (0x4d3740)
    uint32_t expand_params(uint32_t text, uint32_t message); // MessageText_ExpandParams (0x4d30e0)
    int style_at_line(int line);          // MessageText_GetStyleAtLine (0x4d4ae0)
    int style_colour(char c);             // a "~x" style's colour (the blink for -1)
    // the menu file's line that starts with the step "%02d": the line after it (and
    // its empty lines); -1 for none. Sets g_MessageUI_MessageStatus to the step when
    // found (the loop the original repeats in place).
    int find_menu_step(int step);
    int msg_index_of(int id); // the index record of a message id (the count when none)

    // the message's map (messages_map.cpp)
    void render_map(int map);          // RenderMessageUI (0x4d6db0)
    void draw_map_markers(int map);    // MessagesUI_DrawMapMarkers (0x4d7ec0)

    Game& game_;
    Scene& scene_;
    Assets& assets_;
    Draw2D& draw_;
    UIPrims& prims_;
    Text& text_;
    TopBar& top_bar_;

    Handle root_; // g_MessagesUI_BackgroundObj: messbck.xvb
    Handle overlay_[8];
    TextureRecord* overlay_texture_ = nullptr; // g_MessagesUI_OverlayTexture: finalinter.bmp
    bool built_ = false;
    // g_MessageUI_BackgroundBitmap's picture (kept until the next map, as the
    // original's bitmap is) and its texture, made again when the picture changed
    Image map_image_;
    Texture map_texture_;
    bool map_dirty_ = false;
};

} // namespace ig2::ui
