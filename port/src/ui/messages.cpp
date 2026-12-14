#include "ui/messages.h"

#include "ui/assets.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/messages.h"
#include "core/session.h"
#include "core/story.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

// the messages globals (misc.c's names)
constexpr uint32_t kOpenFrame = 0x9f62cc;   // g_MessagesUI_OpenFrame (float)
constexpr uint32_t kOpened = 0x9fb3e1;      // g_MessagesUI_Opened
constexpr uint32_t kClosing = 0x9fb3e0;     // g_MessagesUI_Closing
constexpr uint32_t kShown = 0x9fb3e2;       // g_MessagesUI_MessageShown
constexpr uint32_t kSceneDrawn = 0x9fb3e3;  // g_MessagesUI_SceneDrawn
constexpr uint32_t kPlayOpening = 0x6e058c; // g_MessagesUI_PlayOpening
constexpr uint32_t kReturnView = 0x9f3d04;  // g_MessagesUI_ReturnView
constexpr uint32_t kSavedPause = 0x9f8c1c;  // g_MessagesUI_SavedPause
constexpr uint32_t kClickCooldown = 0x9f8a0c;
constexpr uint32_t kButtonClicked = 0x9f3aef, kClickedButton = 0x9e0988, kAnimButton = 0x9f8a10;
constexpr uint32_t kButtonReturning = 0x9e098c, kButtonPush = 0x9f6008;
constexpr uint32_t kVideoPhase = 0x9f8a00;  // g_MessagesUI_VideoPhase
constexpr uint32_t kAlienSoundOn = 0x9f5df8, kVoicePending = 0x9f600c;
constexpr uint32_t kTalkVideo = 0x9f5e04, kVoiceFile = 0x9f3b00;
constexpr uint32_t kHoverAnswer = 0x9f61ac;
constexpr uint32_t kListBoxX = 0x9fb3dc, kListBoxW = 0x6e0548, kListBoxY = 0x6e054c, kListBoxH = 0x6e0550;
constexpr uint32_t kAnswerBoxX = 0x6e0554, kAnswerBoxY = 0x6e0558, kAnswerBoxW = 0x6e055c, kAnswerBoxH = 0x6e0560;
constexpr uint32_t kTextBoxX = 0x6e057c, kTextBoxY = 0x6e0580;
constexpr uint32_t kUVMin = 0x6e05f4, kUVMax = 0x6e05f8; // g_MessagesUI_OverlayUVMin / Max

constexpr uint32_t kStory = 0x9dd468;   // g_StoryMsg_ID: 0x88 a message (+4 done, +5 viewed, +0xc time)
constexpr uint32_t kStoryCount = 0x9e09a8;
constexpr uint32_t kOpenIndex = 0x9f3af8;
constexpr uint32_t kAnswerCountSt = 0x9f3d28, kAnswersSt = 0x9f3d2c; // g_StoryMsg_AnswerCount / Answers: 0x54 a message
constexpr uint32_t kSenderEmpire = 0x9f601c;

constexpr uint32_t kListScroll = 0x9f6018;   // g_MessageUI_ListScroll
constexpr uint32_t kLastShown = 0x9f3d08;    // g_MessageUI_LastDisplayedMessageID (the row)
constexpr uint32_t kCurrentId = 0x9f8c10;    // g_MessageUI_CurrentMessageID
constexpr uint32_t kLastId = 0x9f5e00;       // g_MessageUI_LastMessageID
constexpr uint32_t kMsgCount = 0x9f6004, kMaxMsgCount = 0x9f3d20;
constexpr uint32_t kGroupId = 0x9e30d4;      // g_MessageUI_MessageGroupID
constexpr uint32_t kPriority = 0x9f8c14;     // g_MessageUI_MessagePriority
constexpr uint32_t kSender = 0x9f62c8;       // g_MessageUI_MessageSenderID
constexpr uint32_t kFlags = 0x9e30d0;        // g_MessageUI_MessageFlags
constexpr uint32_t kDisplayTime = 0x9f3ae0;  // g_MessageUI_MessageDisplayTime
constexpr uint32_t kCategory = 0x9f3afc;     // g_MessageUI_MessageCategory
constexpr uint32_t kAnimComplete = 0x9e30c4; // g_MessageUI_AnimationCompleteFlag
constexpr uint32_t kAnimInProgress = 0x9fb3b0; // g_MessageUI_AnimationInProgress
constexpr uint32_t kDisplayEnabled = 0x9fb3bc, kIsActive = 0x9f8a1c;
constexpr uint32_t kScrollEffect = 0x9f8a28; // g_MessageUI_ScrollEffectEnabled
constexpr uint32_t kReplayStep = 0x9fb3c0;
constexpr uint32_t kReceiver = 0x9f8bf0;

constexpr uint32_t kText = 0x9f8c98, kTextLen = 0x6defd4, kTyped = 0x9f3d18, kLinesScrolled = 0x9f3ac0;
constexpr uint32_t kReadPos = 0x9f3ac4, kTypeRate = 0x6defd8, kTypeAcc = 0x9f8c20;
constexpr uint32_t kLastTick = 0x9f8a24, kFrameTick = 0x9f8a08;
constexpr uint32_t kRightSkipped = 0x9fb3b8, kEndAfterTyping = 0x9fb3bd, kTalkPending = 0x9f3add;
constexpr uint32_t kRow = 0x9f3ae8, kCol = 0x9f3ae4, kPos = 0x9f8a04, kColour = 0x6e0578;

constexpr uint32_t kAnswer = 0x9f8a80, kAnswerCount = 0x9f3af0, kSelected = 0x9f3d1c; // 0x5c an answer

constexpr uint32_t kViewMode = 0x99c008, kSetUpView = 0x96e328, kInitDone = 0x9903b4, kUIAnim = 0x96e40c;
constexpr uint32_t kHover = 0x990394, kCheat = 0x99c68c, kDebug = 0x99c68d, kDemo = 0x99c68e, kBlink = 0x99c55d;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78, kPressed = 0xa03b3b, kLeft = 0xa03b6a, kRight = 0xa03b5d;
constexpr uint32_t kTickCount = 0x99c550; // g_CurrentTickCount: the port's CRT_clock

int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

uint32_t story(int i) { return kStory + static_cast<uint32_t>(i) * 0x88; }

} // namespace

void Messages::stop_voice()
{
    // MessageVoice_Stop; the alien sounds stopped (no sound in the port)
    Memory& m = game_.mem;
    m.at<uint8_t>(kAlienSoundOn) = 0;
    m.at<uint8_t>(kVoicePending) = 0;
}

void Messages::play_alien_sound()
{
    // MessagesUI_PlayAlienSound (0x4d2620): a pirate's or trader's talk (for the
    // empires 1, 3, 5), or a "misc" talk of another empire, plays its race's alien
    // sound (alienhangok\..., no sound in the port) and sets the blinking line
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const std::string talk = mem_cstr(m, kTalkVideo, 0x100);
    int sound = -1;
    if (player == 1 || player == 3 || player == 5) {
        if (talk.find("pirate") != std::string::npos)
            sound = 10;
        if (talk.find("trader") != std::string::npos)
            sound = 9;
    }
    const int sender = m.at<int32_t>(kSenderEmpire + static_cast<uint32_t>(m.at<int32_t>(kOpenIndex)) * 4);
    if (talk.find("misc") != std::string::npos && player != sender - 1)
        sound = sender - 1;
    if (m.at<int32_t>(0x9fb3c8) != 0) // g_MessagesUI_AlienSoundOverride
        sound = m.at<int32_t>(0x9fb3c8);
    m.at<uint8_t>(kAlienSoundOn) = 0;
    if (sound != -1)
        m.at<uint8_t>(kAlienSoundOn) = 1;
}

void Messages::play_talk_video()
{
    // MessagesUI_PlayTalkVideo (0x4d17e0): the sender's talk video (the block's, or
    // the sender race's g_Race_MessageLoopVideos) at (201, 204), its voice, and the
    // alien sound
    Memory& m = game_.mem;
    m.at<int32_t>(kVideoPhase) = 0;
    game_.not_ported("messages screen: the talk video and voice (PlayCDEntryVideo, MessageVoice_Play)");
    play_alien_sound();
    if (m.at<uint8_t>(0x6eff10) && m.at<int32_t>(0x6d2c60) == 1) // g_SoundEnabled, g_Language
        m.at<uint8_t>(kVoicePending) = 1;
}

void Messages::play_end_video()
{
    // MessagesUI_PlayEndVideo (0x4d19f0): misc\end_<race>.bik (races 1, 3, 5) or
    // misc\end_x.bik, the alien sounds stopped, messages_end_wave
    Memory& m = game_.mem;
    if (m.at<int32_t>(kVideoPhase) == 2)
        return;
    m.at<int32_t>(kVideoPhase) = 2;
    m.at<uint8_t>(kAlienSoundOn) = 0;
    game_.not_ported("messages screen: the end video (PlayCDEntryVideo)");
    m.at<int32_t>(0xa9e18c) = 0; // g_Music_DuckTarget
}

void Messages::play_wait_video()
{
    // MessagesUI_PlayWaitVideo (0x4d1b90): the sender's wait video; with no video
    // playing after it (g_IsVideoPlaying), the end video
    Memory& m = game_.mem;
    if (m.at<int32_t>(kVideoPhase) != 0)
        return;
    m.at<int32_t>(kVideoPhase) = 1;
    game_.not_ported("messages screen: the wait video (PlayCDEntryVideo)");
    m.at<uint8_t>(kAlienSoundOn) = 0;
    if (m.at<uint8_t>(0x6eff10))
        m.at<uint8_t>(kVoicePending) = 1;
    if (!m.at<uint8_t>(0xa08960)) // g_IsVideoPlaying
        play_end_video();
}

void Messages::remove_overlay_objects()
{
    for (Handle& h : overlay_)
        Scene::unregister(h);
}

void Messages::build_scene()
{
    // MessagesUI_BuildScene (0x4d1dd0)
    Memory& m = game_.mem;
    assets_.vector_folder = "vector\\messages\\";
    assets_.texture_folder = "textures\\messages\\";
    assets_.clear_texture_cache();
    scene_.reset();
    Model* world = scene_.world_model();
    scene_.create_empty(world); // UI_AddTintQuadObject (its rectangle is never set)
    root_ = scene_.create_scaled(scene_.load_model("messbck.xvb"), world, 0.9f);
    Scene::set_world(root_, false);
    Scene::set_position(root_, 33.0f, 10.0f, -650.0f);
    Scene::set_rotation(root_, 0, 0, 0);
    // g_UnusedVec (30, 25, -210); the viewport is the whole screen
    scene_.near_z = 0.1f; // g_Render_NearZ
    m.at<float>(kOpenFrame) = m.at<uint8_t>(kPlayOpening) ? 0.0f : 15.0f;
    const Handle top = scene_.world_object();
    scene_.add_light(top, 0, 0x141414, nullptr);
    {
        const float v[3] = {0, 0, -10.0f};
        scene_.add_light(top, 1, 0x808080, v);
    }
    {
        const float v[3] = {200.0f, 0, -350.0f};
        scene_.add_light(top, 1, 0x7f5d00, v);
        scene_.add_light(top, 1, 0x4e7f, v);
    }
    overlay_texture_ = assets_.load_texture("finalinter.bmp");
    assets_.vector_folder = "vector\\";
    assets_.texture_folder = "textures\\";
    overlay_[0] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[0]->callback = [this] { top_bar_.draw_status_icons(); };
    overlay_[1] = scene_.create_empty(world); // MessagesUI_EmptyCallback: nothing
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    overlay_[3] = scene_.create_empty(world);
    overlay_[3]->callback = [this] { draw_texts(); };
    overlay_[4] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[4]->callback = [this] { prims_.draw_layer(2); };
    overlay_[5] = scene_.create_empty(world);
    overlay_[5]->callback = [this] { draw_map(); };
    overlay_[6] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[6]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[7] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[7]->callback = [this] { prims_.draw_layer(3); };
}

void Messages::enter()
{
    // MessagesUI_EnterScreen (0x4d53f0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int w = scene_.dev().width(), h = scene_.dev().height();
    I(0x6def64) = (w * 200 - 200) / 0x27f;     // g_MessagesUI_MapX
    I(0x6def68) = (h * 0xcc - 0xcc) / 0x1df;   // MapY
    I(0x6def6c) = (w * 0x14e - 0x14e) / 0x27f; // MapWidth
    I(0x6def70) = (h * 0xbc - 0xbc) / 0x1df;   // MapHeight
    set_game_speed(game_, 1, false);
    B(kSceneDrawn) = 0;
    B(0x9fb3e4) = 0;
    B(kAlienSoundOn) = 0;
    B(kTalkPending) = 0;
    B(kAnimInProgress) = 0;
    B(0x9fb3b1) = 0; // g_MessageUI_FadeEffectEnabled
    B(kVoicePending) = 0;
    B(kButtonClicked) = 0;
    I(kClickedButton) = -1;
    I(kAnimButton) = -1;
    I(0x9fb3ac) = 0;
    I(0x9fb3c8) = 0; // g_MessagesUI_AlienSoundOverride
    // (PlayWavFile(screens\messages_screen23.wav): no sound yet)
    B(0x9f89f8) = 0;
    I(kVideoPhase) = 0;
    const int came_from = I(kSetUpView);
    if (came_from != 2 && came_from != 1)
        assets_.capture_screen_to_image(2); // UI_CaptureScreenToImage(2): the screen before
    if (came_from != 10)
        I(kReturnView) = came_from;
    if (came_from == 1)
        I(kReturnView) = I(0x941d80); // g_HelpUI_ReturnView
    else if (came_from == 0xd)
        I(kReturnView) = I(0x990b04); // g_OptionsUI_ReturnView
    B(kSavedPause) = B(0x990cf9);     // g_Game_Paused
    set_game_paused(game_, true, false);
    B(kOpened) = B(0x6d2c64) == 0; // g_Option_KellKinyitasDefault
    B(kPlayOpening) = B(0x6d2c64);
    I(0x9f5dfc) = 0; // g_MessagesUI_LightClock_Unused
    B(kInitDone) = !B(kOpened);
    B(kShown) = 0;
    B(kClosing) = 0;
    build_scene();
    built_ = true;
    I(kClickCooldown) = 0;
    I(0x99c694) = 0x6def78; // g_CurrentScreen_SpriteTable = g_MessagesUI_SpriteTable
    I(0x96df68) = 0;        // g_Screen_EnterValue_Unused
    I(kLastTick) = I(kTickCount);
    reset_message_system(game_);
    if (I(kOpenIndex) != -1)
        load_message_files();
    const int count = I(kStoryCount);
    const auto done = [&](int i) { return B(story(i) + 4); };
    const auto is_auto = [&](int id) { return B(0x9e3105 + static_cast<uint32_t>(msg_index_of(id)) * 0x44); };
    const auto is_conv = [&](int id) { return B(0x9e3104 + static_cast<uint32_t>(msg_index_of(id)) * 0x44); };
    I(0x6e04a8) = -1; // (g_Race_MessageWaitVideos[0], used here as a variable)
    B(0x9e09ac) = 0;  // g_MessagesUI_OverlayFlag_NeverSet
    bool tail = false;
    if (I(kCurrentId) == -1) {
        if (B(kIsActive)) {
            // the first message not done: the list scrolled to it
            int first = -1;
            I(0x6e04a8) = -1;
            if (I(kGroupId) == -1) {
                for (int i = 0; i < count && first == -1; i++)
                    if (!done(i)) {
                        first = I(story(i));
                        I(0x9fb3b4) = i; // g_StoryMsg_FirstNotDoneIndex
                    }
                I(0x6e04a8) = first;
                if (first != -1) {
                    const int f = I(0x9fb3b4);
                    if (count < 5 && 0 < count)
                        I(kListScroll) = 0;
                    if (4 < count) {
                        if (f + 3 < count)
                            I(kListScroll) = f;
                        if (count < f + 4)
                            I(kListScroll) = count - 4;
                    }
                }
            }
        }
        // the first automatic message not done
        I(kGroupId) = -1;
        for (int i = 0; i < count && I(kGroupId) == -1; i++)
            if (is_auto(I(story(i))) && !done(i)) {
                I(kGroupId) = I(story(i));
                I(kPriority) = i;
            }
        B(kAnimComplete) = I(kGroupId) == -1;
        tail = true;
    }
    if (!tail) {
        // a message was open when the screen was left: it goes on
        B(kShown) = 1;
        const int open = I(kOpenIndex);
        if (!is_conv(I(story(open)))) {
            I(kOpenIndex) = I(kCurrentId);
            I(kLastShown) = I(kMsgCount);
            I(kListScroll) = I(kMaxMsgCount);
            I(kSender) = 1;
            open_message();
            B(kAnimComplete) = 0;
        } else if (!done(open)) {
            // the answers so far typed out at once, the last block to type
            B(kDisplayEnabled) = 0;
            I(kAnswerCount) = 0;
            I(kTyped) = 0;
            I(kFlags) = 0;
            I(kLinesScrolled) = 0;
            I(kLastTick) = I(kTickCount);
            I(kReadPos) = 0;
            I(0x9e30d8) = 0;
            I(kTextLen) = 0;
            const uint32_t st = static_cast<uint32_t>(open) * 0x54;
            int k = 0;
            if (I(kAnswerCountSt + st) != 1 && -1 < I(kAnswerCountSt + st) - 1) {
                do {
                    add_blocks(I(kAnswersSt + st + static_cast<uint32_t>(k) * 4));
                    k++;
                } while (k < I(kAnswerCountSt + st) - 1);
            }
            I(kTyped) = I(kTextLen);
            add_blocks(I(kAnswersSt + static_cast<uint32_t>(k) * 4 + st));
            const int step = I(kDisplayTime);
            if (step != -1) {
                const int found = find_menu_step(step);
                B(kDisplayEnabled) = 0;
                B(kEndAfterTyping) = 0;
                load_answers(found);
                const int next = I(kAnswer + 4);
                if (0 < I(kAnswerCount) && I(kAnswer) == -1) {
                    I(kDisplayTime) = next;
                    load_answers(find_menu_step(next));
                }
            }
            B(kAnimComplete) = 0;
        } else {
            // a conversation done: all of it again
            B(kDisplayEnabled) = 1;
            I(kAnswerCount) = 0;
            I(kTyped) = 0;
            I(kFlags) = 0;
            I(kLinesScrolled) = 0;
            I(kLastTick) = I(kTickCount);
            I(kReadPos) = 0;
            I(0x9e30d8) = 0;
            I(kTextLen) = 0;
            const uint32_t st = static_cast<uint32_t>(open) * 0x54;
            for (int k = 0; k < I(kAnswerCountSt + st); k++)
                add_blocks(I(kAnswersSt + st + static_cast<uint32_t>(k) * 4));
            B(kAnimComplete) = 0;
        }
    }
    I(kRightSkipped) = 0;
    if (B(kDemo))
        game_.not_ported("messages screen: the demo mode (DemoMode_ShowModel)");
    // (unless opened at once, PlaySoundEffectFile(screens\messages_screen23.wav))
}

void Messages::enter2()
{
    // MessagesUI_EnterStep2 (0x4d68a0)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    m.at<int32_t>(0xa03b84) = 10; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0;  // g_UI_MaskResource
    const auto t = [&](int c) { return game_.text.get(10, 1, c).c_str(); };
    create_ui_element(game_, 1, 0, 0xa0, 0xbd, 0xd, 0x13, t(1), 0, 1);  // the list down
    create_ui_element(game_, 2, 0, 0xa0, 400, 0xd, 0x13, t(2), 0, 1);   // up
    create_ui_element(game_, 3, 0, I(kListBoxX), I(kListBoxY), I(kListBoxW), I(kListBoxH), t(3), 0, 1);
    create_ui_element(game_, 4, 0, I(kAnswerBoxX), I(kAnswerBoxY), I(kAnswerBoxW), I(kAnswerBoxH), t(4), 1, 1);
    create_ui_element(game_, 5, 0, 0xc9, 0xcc, 0x14e, 0xbc, t(5), 1, 1); // the map
    create_ui_element(game_, 6, 0, I(kTextBoxX), I(kTextBoxY), 0x14d, 0x9c, t(6), 1, 1);
    create_ui_element(game_, 7, 0, 0, 0, 0xc3, 0xb4, t(7), 1, 1); // back: around the console
    create_ui_element(game_, 8, 0, 0x24a, 0, 0x36, 0x188, t(7), 1, 1);
    create_ui_element(game_, 9, 0, 0, 0x19a, 0x8f, 0x46, t(7), 1, 1);
    create_ui_element(game_, 10, 0, 0, 0, 0x27f, 0x1df, t(7), 1, 1);
}

void Messages::enter3()
{
    // MessagesUI_EnterStep3 (0x4d6bd0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    enable_ui_element(game_, 3, B(kOpened) != 0);
    enable_ui_element(game_, 4, m.at<float>(kOpenFrame) == 30.0f);
    show_ui_element(game_, 5);
    enable_ui_element(game_, 6, m.at<float>(kOpenFrame) == 30.0f);
    // the way back (elements 7, 8, 9): not on the colony screen (11) or a planet of
    // the player's (3), nor in the options (13) with a network message or an invasion
    // waiting, unless with the cheats; and not while a message waits for an answer
    const auto back = [&] {
        const int view = I(kViewMode);
        const auto occupied = [&] { return grwar_get_winner(game_, I(0x982960)) == -1; }; // IsPlanetOccupiedByPlayer
        const auto rest = [&] { return view != 10 || (I(kAnswerCount) == 0 && B(kAnimComplete)); };
        bool locked = view == 0xb || (view == 3 && occupied());
        if (!locked && view == 0xd) {
            if (!B(0x96f28c) && !B(0x96e464)) // g_Multiplayer_MessageQueueCount, g_Planet_IsUnderInvasion
                return true;
            locked = true;
        }
        if (locked && !B(kCheat))
            return false;
        return rest();
    };
    enable_ui_element(game_, 7, back());
    enable_ui_element(game_, 8, back());
    enable_ui_element(game_, 9, back());
    show_ui_element(game_, 10);
}

void Messages::open_message()
{
    // MessagesUI_OpenMessage (0x4d4e90): the message of the row clicked
    // (g_MessageUI_ListScroll + g_MessageUI_LastDisplayedMessageID) opened: a plain
    // message is typed out whole; a conversation starts at its step 0 (or the step its
    // first answer leads to when that answer is "-1")
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    B(kShown) = 1;
    B(kVoiceFile) = 0;
    I(kRightSkipped) = 0;
    B(kTalkVideo) = 0;
    B(kTalkPending) = 0;
    I(kOpenIndex) = I(kListScroll) + I(kLastShown);
    load_message_files();
    const auto mark_end = [&](uint32_t buffer, uint32_t len_at) {
        const int len = I(len_at);
        m.at<char>(buffer + static_cast<uint32_t>(len)) = '\r';
        m.at<char>(buffer + static_cast<uint32_t>(len + 1)) = '\n';
    };
    I(kTyped) = 0;
    mark_end(0x9f62e8, 0x6e0520);
    mark_end(0x9e09b4, 0x6e051c);
    // (the typing sound: SoundEffect_Stop / PlayClickSound / Mute(7))
    I(kFlags) = 0;
    I(kLinesScrolled) = 0;
    I(kReadPos) = 0;
    I(0x9e30d8) = 0;
    B(kAnimComplete) = 0;
    I(kTextLen) = -1;
    const int open = I(kOpenIndex);
    const uint32_t st = static_cast<uint32_t>(open) * 0x54;
    const int idx = msg_index_of(I(story(open)));
    int viewed;
    if (!B(0x9e3104 + static_cast<uint32_t>(idx) * 0x44)) { // g_MsgIndex_IsConversation
        I(kLastId) = open;
        B(kDisplayEnabled) = 1;
        I(kCurrentId) = I(story(open));
        I(kMsgCount) = I(kLastShown);
        I(kMaxMsgCount) = I(kListScroll);
        I(kAnswerCount) = 0;
        I(kTextLen) = 0;
        add_blocks(1);
        const int o = I(kOpenIndex);
        B(story(o) + 4) = 1;
        if (B(story(o) + 5)) {
            I(kLastTick) = I(kTickCount);
            I(kFrameTick) = I(kTickCount);
            return;
        }
        B(story(o) + 5) = 1;
        viewed = I(story(o));
    } else {
        I(kLastId) = open;
        I(kCurrentId) = I(story(open));
        I(kMsgCount) = I(kLastShown);
        I(kMaxMsgCount) = I(kListScroll);
        if (!B(story(open) + 4))
            I(kAnswerCountSt + st) = 0;
        else
            I(kReplayStep) = 0;
        I(kDisplayTime) = 0;
        int found = find_menu_step(0);
        I(kTextLen) = 0;
        B(kDisplayEnabled) = 0;
        B(kEndAfterTyping) = 0;
        B(0x9e09ac) = 0;
        load_answers(found);
        const int next = I(kAnswer + 4), number = I(kAnswer);
        if (0 < I(kAnswerCount)) {
            if (number == -1) {
                I(kDisplayTime) = next;
                found = find_menu_step(next);
            } else {
                const int o = I(kOpenIndex);
                if (!B(story(o) + 4)) {
                    const uint32_t so = static_cast<uint32_t>(o) * 0x54;
                    I(kAnswersSt + so + static_cast<uint32_t>(I(kAnswerCountSt + so)) * 4) = number;
                    I(kAnswerCountSt + so)++;
                }
                add_blocks(number);
                const int step = I(kAnswer + 4);
                I(kDisplayTime) = step;
                found = find_menu_step(step);
            }
            load_answers(found);
        }
        const int o = I(kOpenIndex);
        if (B(story(o) + 5)) {
            I(kLastTick) = I(kTickCount);
            I(kFrameTick) = I(kTickCount);
            return;
        }
        B(story(I(kStoryCount)) + 5) = 1; // (the original marks the record at the count, not the one open)
        viewed = I(story(o));
    }
    story_on_message_viewed(game_, viewed);
    I(kLastTick) = I(kTickCount);
    I(kFrameTick) = I(kTickCount);
}

void Messages::choose_answer()
{
    // MessagesUI_ChooseAnswer (0x4d6090): with an answer chosen (category 1) and not
    // disabled: the story is told (once), the answer's blocks added, and its next step
    // read (none: the text ends after typing)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (I(kCategory) != 1)
        return;
    const uint32_t a = kAnswer + static_cast<uint32_t>(I(kSelected)) * 0x5c;
    if (B(a + 8))
        return;
    I(kCategory) = 0;
    const int open = I(kOpenIndex);
    if (!B(story(open) + 4)) {
        story_on_message_answered(game_, I(kReceiver), I(a));
        const uint32_t so = static_cast<uint32_t>(I(kOpenIndex)) * 0x54;
        const uint32_t sel = kAnswer + static_cast<uint32_t>(I(kSelected)) * 0x5c;
        I(kAnswersSt + so + static_cast<uint32_t>(I(kAnswerCountSt + so)) * 4) = I(sel);
        I(kAnswerCountSt + so)++;
    }
    add_blocks(I(kAnswer + static_cast<uint32_t>(I(kSelected)) * 0x5c));
    B(kEndAfterTyping) = 0;
    const int step = I(kAnswer + 4 + static_cast<uint32_t>(I(kSelected)) * 0x5c);
    if (step != -1) {
        I(kDisplayTime) = step;
        load_answers(find_menu_step(step));
        B(kAnimComplete) = 0;
        return;
    }
    I(kDisplayTime) = -1;
    I(kAnswerCount) = 0;
    B(kEndAfterTyping) = 1;
    B(kAnimComplete) = 0;
}

void Messages::update_answer_hover()
{
    // MessagesUI_UpdateAnswerHover (0x4d6270): the answer under the mouse (the box in
    // quarters); a lone answer is taken at once; in a conversation done, the answers
    // given before are replayed one by one
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    I(kHoverAnswer) = -1;
    const int count = I(kAnswerCount);
    const int open = I(kOpenIndex);
    if (!B(story(open) + 4)) {
        if (count == 1 && B(kAnimComplete)) {
            I(kCategory) = 1;
            I(kSelected) = 0;
            I(kHoverAnswer) = 0;
            choose_answer();
            return;
        }
        const int x = I(kMouseX), y = I(kMouseY);
        const int bx = I(kAnswerBoxX), by = I(kAnswerBoxY), bh = I(kAnswerBoxH);
        if (bx <= x && x < I(kAnswerBoxW) + bx) {
            const int d = y - by, q = bh / 4;
            if (d <= q && by <= y && 0 < count)
                I(kHoverAnswer) = 0;
            if (q < d && d <= bh / 2 && 1 < count)
                I(kHoverAnswer) = 1;
            if (bh / 2 < d && d <= q * 3 && 2 < count)
                I(kHoverAnswer) = 2;
            if (q * 3 < d && 3 < count)
                I(kHoverAnswer) = 3;
        }
    } else if (B(kAnimComplete) && 0 < count) {
        I(kReplayStep)++;
        const int want = I(kAnswersSt + static_cast<uint32_t>(open) * 0x54 + static_cast<uint32_t>(I(kReplayStep)) * 4);
        for (int i = 0; i < count; i++) {
            if (I(kAnswer + static_cast<uint32_t>(i) * 0x5c) == want) {
                I(kCategory) = 1;
                I(kSelected) = i;
                I(kHoverAnswer) = i;
                choose_answer();
                return;
            }
        }
    }
}

void Messages::frame()
{
    // MessagesUI_Frame (0x4d6410)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int hover = I(kHover);
    const bool pressed = B(kPressed);
    const bool can_click = I(kGroupId) == -1 && I(kClickCooldown) == 5 && pressed;
    if (hover == 2) {
        // the button at the list's foot (its object 3): the list scrolls back
        if (can_click) {
            B(kButtonClicked) = 1;
            I(kClickedButton) = 3;
            I(kClickCooldown) = 0;
            if (0 < I(kListScroll)) {
                I(kListScroll)--;
                if (I(kLastShown) != -1) {
                    if (I(kLastShown) < 3)
                        I(kLastShown)++;
                    else
                        I(kLastShown) = -1;
                }
            }
        }
    } else if (hover == 1 && can_click) {
        // the button at the list's head (its object 0): the list scrolls on
        B(kButtonClicked) = 1;
        I(kClickedButton) = 0;
        I(kClickCooldown) = 0;
        if (I(kListScroll) + 4 < I(kStoryCount)) {
            I(kListScroll)++;
            if (I(kLastShown) != -1) {
                if (I(kLastShown) < 1)
                    I(kLastShown) = -1;
                else
                    I(kLastShown)--;
            }
        }
    }
    // a click on the text: the rest typed at once (the right button: and the speed
    // changes of the text skipped)
    const int mx = I(kMouseX), my = I(kMouseY);
    if (0xb9 < mx && mx < 0x201 && 0 < my && my < 0xa8 && pressed) {
        if (B(kLeft)) {
            m.at<float>(kTypeRate) = 0.001f;
            stop_voice();
        }
        if (B(kRight)) {
            m.at<float>(kTypeRate) = 0.001f;
            I(kRightSkipped) = 1;
            stop_voice();
        }
    }
    if (hover == 3) {
        // a row of the list: its message opened
        if (I(kCurrentId) == -1 && B(kDisplayEnabled) && I(kGroupId) == -1 && pressed) {
            const int d = my - I(kListBoxY), h = I(kListBoxH), q = h / 4, count = I(kStoryCount);
            int hit = -1;
            I(kSender) = -1;
            if (d <= q && 3 < count) {
                hit = 1;
                I(kLastShown) = 3;
                I(kSender) = 1;
            }
            if (q < d && d <= h / 2 && 2 < count) {
                hit = 1;
                I(kLastShown) = 2;
                I(kSender) = 1;
            }
            if (h / 2 < d && d <= q * 3 && 1 < count) {
                hit = 1;
                I(kLastShown) = 1;
                I(kSender) = 1;
            }
            if (q * 3 < d && 0 < count) {
                hit = 1;
                I(kLastShown) = 0;
                I(kSender) = 1;
            }
            if (count < I(kLastShown))
                I(kLastShown) = -1;
            if (hit == 1) {
                stop_voice();
                open_message();
            }
        }
    } else if (hover == 4) {
        // an answer
        if (B(kAnimComplete) == 1) {
            const int d = my - I(kAnswerBoxY), h = I(kAnswerBoxH), q = h / 4, count = I(kAnswerCount);
            if (d <= q && 0 < count) {
                I(kSelected) = 0;
                I(kCategory) = 1;
            }
            if (q < d && d <= h / 2 && 1 < count) {
                I(kSelected) = 1;
                I(kCategory) = 1;
            }
            if (h / 2 < d && d <= q * 3 && 2 < count) {
                I(kSelected) = 2;
                I(kCategory) = 1;
            }
            if (q * 3 < d && 3 < count) {
                I(kSelected) = 3;
                I(kCategory) = 1;
                choose_answer();
                return;
            }
        }
    } else if (hover == 7 || hover == 8 || hover == 9 || hover == 10) {
        // around the console: back to the screen before
        B(kUIAnim) = 1;
        I(kViewMode) = I(kReturnView);
    }
    choose_answer();
}

void Messages::key(int vk, int ch, bool down)
{
    // MessagesUI_HandleKey (0x4d9740)(key, character): 'a', 'b', ... choose the
    // answers; with the cheats s / a / q / w move the overlay's texture coordinates
    (void)vk;
    (void)down;
    Memory& m = game_.mem;
    if (!built_ || ch == 0)
        return;
    const int i = ch - 'a';
    if (m.at<uint8_t>(kAnimComplete) == 1 && -1 < i && i < m.at<int32_t>(kAnswerCount)) {
        m.at<int32_t>(kCategory) = 1;
        m.at<int32_t>(kSelected) = i;
        choose_answer();
    }
    if (m.at<uint8_t>(kCheat)) {
        float& lo = m.at<float>(kUVMin);
        float& hi = m.at<float>(kUVMax);
        if (ch == 's')
            lo = static_cast<float>(lo + 0.0005);
        else if (ch == 'a')
            lo = static_cast<float>(lo - 0.0005);
        else if (ch == 'q')
            hi = static_cast<float>(hi - 0.0005);
        else if (ch == 'w')
            hi = static_cast<float>(hi + 0.0005);
    }
}

void Messages::tick()
{
    // MessagesUI_Tick (0x4d9400)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    float& of = m.at<float>(kOpenFrame);
    if (I(kViewMode) != 10 || !built_)
        return;
    if (B(kOpened)) {
        if (I(kClickCooldown) < 5)
            I(kClickCooldown)++;
        I(kScrollEffect)++;
        if (10 < I(kScrollEffect)) {
            // the voice over (an .mp2 or .mfx) done: the wait video, or the end
            // (MessageVoice_IsPlaying: no voice plays in the port)
            const std::string voice = mem_cstr(m, kVoiceFile, 0x40);
            if (B(0x6eff10) && I(0x6d2c60) == 1 && B(kVoicePending) && I(kVideoPhase) == 0 &&
                (voice.find("mp2") != std::string::npos || voice.find("mfx") != std::string::npos) && I(kCurrentId) != -1) {
                if (!B(0x9e3104 + static_cast<uint32_t>(msg_index_of(I(story(I(kOpenIndex))))) * 0x44))
                    play_end_video();
                else
                    play_wait_video();
            }
            // an automatic message not done opens by itself
            if (I(kSender) == -1 || (I(kFlags) == 1 && B(kDisplayEnabled))) {
                const int count = I(kStoryCount);
                I(kGroupId) = -1;
                for (int i = 0; i < count && I(kGroupId) == -1; i++)
                    if (B(0x9e3105 + static_cast<uint32_t>(msg_index_of(I(story(i)))) * 0x44) && !B(story(i) + 4)) {
                        I(kGroupId) = I(story(i));
                        I(kPriority) = i;
                    }
                if (I(kGroupId) != -1) {
                    I(kSender) = 1;
                    const int p = I(kPriority);
                    if (count < 5 && 0 < count) {
                        I(kListScroll) = 0;
                        I(kLastShown) = p;
                    }
                    if (4 < count) {
                        if (p + 3 < count) {
                            I(kLastShown) = 0;
                            I(kListScroll) = p;
                        }
                        if (count < p + 4) {
                            I(kListScroll) = count - 4;
                            I(kLastShown) = (p - count) + 4;
                        }
                    }
                    open_message();
                }
            }
            I(kScrollEffect) = 0;
            if (I(kViewMode) != 10)
                return;
        }
    }
    if (B(kPlayOpening) && !B(kClosing) && B(kSceneDrawn) && of < 15.0f) {
        of = static_cast<float>(of + 0.33333334f);
        if (15.0f < of)
            of = 15.0f;
    }
    if (B(kOpened) && B(kShown) && !B(kClosing) && of < 30.0f) {
        of = static_cast<float>(of + 0.33333334f);
        if (30.0f <= of) {
            of = 30.0f;
            B(kAnimInProgress) = 1;
        }
    }
    if (B(kPlayOpening) && B(kClosing)) {
        of = static_cast<float>(of - 0.6);
        if (of < 0.0f)
            of = 0.0f;
    }
}

void Messages::leave()
{
    // MessagesUI_LeaveScreen (0x4d5ee0): with the opening on, the console closes (the
    // screen drawn and the game run until its frame is back at 0) before the view
    // changes
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    I(0x9e30dc) = 0; // g_MsgBlock_MapId
    B(kInitDone) = 1;
    // (the typing sound and the voice stopped, the alien sounds stopped)
    B(kAlienSoundOn) = 0;
    B(kVoicePending) = 0;
    m.at<int32_t>(0xa9e18c) = 0; // g_Music_DuckTarget
    // (CloseVideo)
    const Handle lid = Scene::sub_object(Scene::sub_object(root_, 5), 0);
    Scene::set_hidden(lid, false);
    Scene::set_anim_frame(lid, m.at<float>(kOpenFrame));
    const int view = I(kViewMode);
    if (B(kPlayOpening)) {
        if (B(kDemo))
            game_.not_ported("messages screen: the demo mode (DemoMode_ShowModel)");
        I(kViewMode) = 10;
        B(kClosing) = 1;
        // (PlaySoundEffectFile(screens\messages_scrn23ki.wav))
        bool at_zero = false;
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (at_zero)
                    break;
                at_zero = true;
            }
            B(0x99c574) = 1; // g_DrawFrame_Forced
            if (draw_frame)
                draw_frame();
            if (update_game_logic)
                update_game_logic();
            B(0x99c574) = 0;
            if (!draw_frame || !update_game_logic)
                break;
        }
    }
    I(kViewMode) = view;
    set_game_paused(game_, B(kSavedPause) != 0, false);
    // (RegisterGameSound(screens\messages_screen23.wav))
    B(kOpened) = 0;
    B(kInitDone) = 0;
    remove_overlay_objects();
    built_ = false;
}

void Messages::draw_overlay()
{
    // MessagesUI_DrawOverlay (0x4d82d0): finalinter.bmp over the video's place (201,
    // 204, 332 x 188), alpha 0x19, its texture coordinates g_MessagesUI_OverlayUVMin
    // .. Max (DrawTexturedTriangles_Blend mode 0: SRCALPHA / INVSRCALPHA, Z tested,
    // not written)
    Memory& m = game_.mem;
    const int w = scene_.dev().width(), h = scene_.dev().height();
    const int x = (w * 0xc9 - 0xc9) / 0x27f;
    const int y = ((m.at<int32_t>(0x9fb3f4) + 0xcc) * (h - 1)) / 0x1df; // g_MessagesUI_OverlayY_NeverSet
    const float x0 = static_cast<float>(x), y0 = static_cast<float>(y);
    const float x1 = static_cast<float>((w * 0x14c - 0x14c) / 0x27f + x);
    const float y1 = static_cast<float>((h * 0xbc - 0xbc) / 0x1df + y);
    const float lo = m.at<float>(kUVMin), hi = m.at<float>(kUVMax);
    TLVertex v[6];
    const float pts[6][4] = {{x0, y0, lo, lo}, {x1, y0, hi, lo}, {x1, y1, hi, hi}, {x0, y0, lo, lo}, {x0, y1, lo, hi}, {x1, y1, hi, hi}};
    for (int i = 0; i < 6; i++) {
        v[i].x = pts[i][0];
        v[i].y = pts[i][1];
        v[i].z = 1.0f / 65536.0f; // 0x37800000
        v[i].rhw = 0.5f;
        v[i].diffuse = 0x19ffffff;
        v[i].u = pts[i][2];
        v[i].v = pts[i][3];
    }
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = true;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = false;
    scene_.dev().draw(rs, overlay_texture_ && overlay_texture_->loaded ? &overlay_texture_->tex : nullptr, v, 6);
}

void Messages::draw_map()
{
    // MessagesUI_DrawMap (0x4d9350): with the cheats, the map's numbers; the map
    // itself (g_MessageUI_BackgroundBitmap, made by RenderMessageUI) is not ported
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kCheat)) {
        text_.draw(std::to_string(m.at<int32_t>(0x9e30dc)).c_str(), 10, 0xf, 5, 2, 0, 2);  // g_MsgBlock_MapId
        text_.draw(std::to_string(m.at<int32_t>(0x9fb3cc)).c_str(), 10, 0x19, 5, 2, 0, 7); // g_MessageUI_FrameCounter
        text_.draw(std::to_string(m.at<int32_t>(0x9fb3d0)).c_str(), 10, 0x23, 5, 2, 0, 6); // g_MsgBlock_ParseCount
    }
    if (m.at<int32_t>(0x9e30dc) != 0 && m.at<uint32_t>(0x9fb3ec) != 0)
        game_.not_ported("messages screen: the message's map (DDCopyBitmapAt, MessagesUI_DrawMapMarkers)");
}

void Messages::draw()
{
    // MessagesUI_Draw (0x4d2180)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    float& of = m.at<float>(kOpenFrame);
    if (!B(kOpened) && 15.0f <= of) {
        B(kOpened) = 1;
        B(kInitDone) = 0;
    }
    Scene::set_anim_frame(root_, of);
    int anim = I(kAnimButton);
    B(kSceneDrawn) = 1;
    if (B(kOpened) && !B(kClosing)) {
        // the list's buttons (objects 0 and 3) pushed in and back
        if (B(kButtonClicked)) {
            B(kButtonClicked) = 0;
            B(kButtonReturning) = 0;
            if (I(kAnimButton) != -1) {
                const Handle b = Scene::sub_object(Scene::sub_object(root_, I(kAnimButton)), 0);
                if (b && (anim == 0 || anim == 3))
                    Scene::set_position(b, b->pos[0] * 1024.0f, b->pos[1] * 1024.0f, anim == 0 ? -34.16870880126953f : -310.7129211425781f);
            }
            I(kAnimButton) = I(kClickedButton);
        }
        anim = I(kAnimButton);
        if (I(kClickedButton) != -1) {
            int32_t& push = I(kButtonPush);
            if (!B(kButtonReturning)) {
                push += 7;
                if (push < 0xb) {
                    if (push == 10)
                        B(kButtonReturning) = 1;
                } else {
                    push = 10;
                    B(kButtonReturning) = 1;
                }
            } else if (push != 0) {
                push -= 7;
                if (push < 0)
                    push = 0;
            }
            const float f = static_cast<float>(push);
            const Handle b = Scene::sub_object(Scene::sub_object(root_, anim), 0);
            if (b && (anim == 0 || anim == 3)) {
                const float z = anim == 0 ? static_cast<float>(f * 0.3 - 34.16870912) : static_cast<float>((f + f) - 310.7129344);
                Scene::set_position(b, b->pos[0] * 1024.0f, b->pos[1] * 1024.0f, z);
            }
        }
    }
    // the camera: at (0, 0, 600) looking down -z
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f;
    scene_.half_w = (static_cast<float>(scene_.dev().width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(scene_.dev().height() - 1) * 240.0f) / 479.0f;
    bool panels = false, full = false;
    if (of == 30.0f) {
        if (!B(kAnimInProgress)) {
            if (!B(kClosing)) {
                // open: the console as captured (UI image 0x36), the texts over it
                Scene::set_hidden(root_, true);
                top_bar_.draw_overlay_panels(prims_);
                draw_.fullscreen(0x36, 0xffffffff); // UIImage_DrawFullscreen(0x36)
                scene_.render(false);
                return;
            }
            panels = true;
        }
        full = true;
    } else if (!B(kAnimInProgress)) {
        panels = true;
    }
    (void)full;
    if (panels)
        top_bar_.draw_overlay_panels(prims_);
    const int c = 15.0f <= of ? 0xc3 : ftol(static_cast<double>(of / 15.0f * 195.0f));
    Scene::set_hidden(root_, false);
    Scene::set_transparency(Scene::sub_object(Scene::sub_object(root_, 1), 6), 0.4f);
    Scene::set_transparency(Scene::sub_object(Scene::sub_object(root_, 2), 7), 0.4f);
    Scene::set_transparency(Scene::sub_object(Scene::sub_object(root_, 4), 0), 0.4f);
    {
        const uint32_t colour = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                                static_cast<uint32_t>(0xff - c) | 0xff000000u;
        // UIImage_DrawFullscreen(0x35): the screen before, darkened as the console opens
        draw_.fullscreen(0x35, colour);
    }
    scene_.render(false);
    if (B(kAnimInProgress)) {
        assets_.capture_screen_to_image(3); // UI_CaptureScreenToImage(3)
        B(kAnimInProgress) = 0;
    }
}

void Messages::draw_texts()
{
    // MessagesUI_DrawTexts (0x4d8510): the list's rows, the answers, the message typed
    // out (the letters due by the clock added), the cursor; the cheats' numbers and
    // the alien sound's line
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto cw = [&](int font) { return I(0x6d2c7c + static_cast<uint32_t>(font) * 4); }; // g_Font_CharWidth
    const auto ch = [&](int font) { return I(0x6d2c90 + static_cast<uint32_t>(font) * 4); }; // g_Font_CharHeight
    const auto mtext = [&](uint32_t a) { return mem_cstr(m, a, 0x400); };
    if (B(kAnimInProgress))
        return;
    const float of = F(kOpenFrame);
    if (B(kOpened)) {
        if (!B(kClosing) && of == 30.0f) {
            // the lid (object 5's 0) hidden; the video served (ServiceVideo: not ported)
            const Handle lid = Scene::sub_object(Scene::sub_object(root_, 5), 0);
            Scene::set_hidden(lid, true);
            Scene::set_anim_frame(lid, of);
            draw_overlay();
        }
        if (B(kOpened) && !B(kClosing)) {
            const int count = I(kStoryCount);
            if (0 < count) {
                // the list: four rows from the bottom (row 3 the message at the scroll)
                int row = 0;
                int idx = I(kListScroll) + 3;
                if (count < 4) {
                    idx = I(kListScroll) - 1 + count;
                    row = 4 - count;
                }
                const int x = I(0x6e0540);
                const int font = I(0x6e0538), dcol = I(0x6e052c);
                for (; -1 < idx && row <= 3; idx--, row++) {
                    const uint32_t r = story(idx);
                    const int y = I(0x6e0544) - (3 - row) * 0x2d;
                    const int colour = B(r + 4) ? I(0x6e0528) : I(0x6e0534);
                    const uint32_t ix = 0x9e3100 + static_cast<uint32_t>(msg_index_of(I(r))) * 0x44;
                    text_.draw(mtext(expand_params(ix + 7, r)).c_str(), x, y, 0x13, I(0x6e053c), 4, colour);
                    const int t = I(r + 0xc);
                    const int months = (t / 0x5dc) % 0xc + 1; // Time_TicksToMonths
                    const int y2 = y + 0xd;
                    text_.draw(std::to_string(t / 18000).c_str(), x, y2, 4, font, 4, dcol); // Time_TicksToYears
                    text_.draw(std::to_string(months).c_str(), x + cw(font) * 5, y2, 2, font, 4, dcol);
                    text_.draw(std::to_string((t / 0x32) % 0x1e + 1).c_str(), (months / 10 + 7) * cw(font) + x, y2, 2, font, 4,
                               dcol); // Time_TicksToDays
                    text_.draw(".", x + cw(font) * 4, y2, 1, font, 4, dcol);
                    text_.draw(".", (months / 10 + 6) * cw(font) + x, y2, 1, font, 4, dcol);
                    text_.draw(mtext(expand_params(ix + 0x1b, r)).c_str(), x, y + 0x17, 0x14, font, 4, dcol);
                    text_.draw(mtext(expand_params(ix + 0x2f, r)).c_str(), x, y + 0x20, 0x14, font, 4, dcol);
                    if (I(kOpenIndex) == (I(kListScroll) - row) + 3 &&
                        (!B(kAnimComplete) || (!B(kDisplayEnabled) && I(kSender) == 1))) {
                        // DrawBoxOutline_NoCorners(x + 1, row's y - 1, w - 2, 0x2b, 0x26)
                        const int bx = I(kListBoxX) + 1, by = row * 0x2d + I(kListBoxY) - 1, bw = I(kListBoxW) - 2;
                        draw_.colored_box(bx + 1, by, bw - 2, 1, 0x26, false);
                        draw_.colored_box(bx + 1, by + 0x2a, bw - 2, 1, 0x26, false);
                        draw_.colored_box(bx, by + 1, 1, 0x29, 0x26, false);
                        draw_.colored_box(bx + bw - 1, by + 1, 1, 0x29, 0x26, false);
                    }
                }
            }
            // the answers (the hover updated first, which may choose one)
            if (of == 30.0f && !B(kClosing)) {
                update_answer_hover();
                if (!B(story(I(kOpenIndex)) + 4) && I(kAnswerCount) != 0 && B(kAnimComplete) == 1) {
                    const int font = I(0x6e0564);
                    for (int i = 0; i < I(kAnswerCount); i++) {
                        const uint32_t a = 0x9f8a30 + static_cast<uint32_t>(i) * 0x5c;
                        if (I(a + 0x50) == -1)
                            continue;
                        int len = 0;
                        while (m.at<char>(a + static_cast<uint32_t>(len)) != '\r' && len != 0x50)
                            len++;
                        int colour;
                        if (B(a + 0x58))
                            colour = I(0x6e0570);
                        else
                            colour = I(kHoverAnswer) == i ? I(0x6e056c) : I(0x6e0568);
                        text_.draw(mtext(a).c_str(), I(0x6e0588) + I(kAnswerBoxX),
                                   (ch(font) + I(0x6e0584)) * i + I(0x6e0584) + I(kAnswerBoxY), len, font, 4, colour);
                    }
                }
            }
        }
    }
    if (I(kTextLen) != -1 && of == 30.0f && !B(kClosing)) {
        // the message: from the first line on show, styles and speaker marks read as
        // they come, up to the letters typed; at most 13 lines (more scroll it)
        const int font = I(0x6e0574), padx = I(0x6e0588), pady = I(0x6e0584);
        const auto t = [&](int i) { return m.at<char>(kText + static_cast<uint32_t>(i)); };
        const auto tx = [&] { return cw(font) * I(kCol) + I(kTextBoxX) + padx; };
        const auto ty = [&] { return (ch(font) + pady) * I(kRow) + I(kTextBoxY) + pady; };
        int32_t& row = I(kRow);
        int32_t& col = I(kCol);
        int32_t& pos = I(kPos);
        int32_t& colour = I(kColour);
        row = 0;
        col = 0;
        int i, c;
        if (I(kLinesScrolled) == 0) {
            i = 0;
            pos = 0;
            c = colour;
        } else {
            c = style_at_line(I(kLinesScrolled));
            i = 0;
            int n = 0;
            if (I(kLinesScrolled) != 0) {
                do {
                    if (I(kTextLen) <= i)
                        break;
                    if (t(i) == '\r') {
                        n++;
                        i += 2;
                    } else {
                        i++;
                    }
                } while (n != I(kLinesScrolled));
            }
            i--;
            colour = c;
            pos = i;
        }
        if (row < 0xd) {
            for (;;) {
                if (I(kTyped) <= i || I(kTextLen) <= i)
                    break;
                if (t(i) == '|') {
                    if (t(i + 1) == 'C') {
                        c = t(i + 2);
                        colour = c;
                    }
                    i += 3;
                    pos = i;
                }
                char cc = t(i);
                while (cc == '~' && t(i + 1) != 0) {
                    colour = style_colour(t(i + 1));
                    cc = t(pos + 2);
                    i = pos + 2;
                    c = colour;
                    pos = i;
                }
                int len = 0;
                if (t(i) != '\r') {
                    int n = 0, j = i;
                    for (;;) {
                        if (I(kTextLen) <= j || I(kTyped) <= j)
                            break;
                        n++;
                        const char nx = t(j + 1);
                        j++;
                        if (nx == '\r')
                            break;
                    }
                    len = n;
                }
                if (i + len == I(kTextLen))
                    len = -1;
                if (i + len == I(kTyped))
                    len = -1;
                if (t(i) == '\r') {
                    col = 0;
                    int j;
                    do {
                        j = i;
                        if (t(i + 1) == '\n')
                            j = i + 1;
                        i = j + 1;
                        row++;
                        if (0xc < row)
                            I(kLinesScrolled)++;
                    } while (t(j + 1) == '\r');
                    pos = i;
                }
                int n = len;
                if (0 < len) {
                    int k = 0;
                    do {
                        int run = 0;
                        bool tilde = false;
                        bool style = t(k + i) == '~';
                        if (!style) {
                            for (;;) {
                                if (len <= run + k)
                                    break;
                                if (t(k + run + i + 1) == '~')
                                    tilde = true;
                                run++;
                                if (t(k + i + run) == '~')
                                    break;
                            }
                            if (run == 0) {
                                style = true;
                            } else {
                                text_.draw(mtext(kText + static_cast<uint32_t>(i + k)).c_str(), tx(), ty(), run, font, 4, colour);
                                k += run;
                                col += run;
                                n = len;
                                if (tilde) {
                                    i = pos;
                                    style = true;
                                }
                            }
                        }
                        if (style) {
                            k += 2;
                            colour = style_colour(t(k + i - 1));
                        }
                        c = colour;
                        i = pos;
                    } while (k < n);
                    i += n;
                    pos = i;
                }
                if (n == -1) {
                    if (B(kTalkPending) && c == 2) {
                        play_talk_video();
                        B(kTalkPending) = 0;
                        c = colour;
                        i = pos;
                    }
                    text_.draw(mtext(kText + static_cast<uint32_t>(i)).c_str(), tx(), ty(), 1, font, 4, c);
                    i = pos + 1;
                    col++;
                    c = colour;
                    pos = i;
                }
                if (0xc < row)
                    break;
            }
        }
        // the letters due: one each g_MessageText_TypeRate seconds of CRT_clock
        I(kFrameTick) = I(kTickCount);
        F(kTypeAcc) = static_cast<float>(I(kFrameTick) - I(kLastTick)) / 1000.0f + F(kTypeAcc);
        if (F(kTypeRate) < F(kTypeAcc)) {
            do {
                if (I(kTyped) < I(kTextLen)) {
                    I(kTyped)++;
                    // (the typing sound: PlayClickSound_IfIdle(7), muted for a space)
                    if (B(0x9e09ac) && t(I(kTyped)) == '|' && I(kRightSkipped) == 0)
                        F(kTypeRate) = static_cast<float>(I(0x9f8c88)) / F(0x6def60);
                    B(kAnimComplete) = 0;
                } else {
                    if (B(kAnimComplete) != 1 && I(kVideoPhase) == 0)
                        play_wait_video();
                    B(kAnimComplete) = 1;
                    I(kFlags) = 1;
                    const int open = I(kOpenIndex);
                    if (!B(0x9e3104 + static_cast<uint32_t>(msg_index_of(I(story(open)))) * 0x44)) {
                        play_end_video();
                        I(kCurrentId) = -1;
                        I(kLastId) = -1;
                    }
                    if (B(kEndAfterTyping)) {
                        play_end_video();
                        B(kDisplayEnabled) = 1;
                        I(kCurrentId) = -1;
                        I(kLastId) = -1;
                        I(kDisplayTime) = -1;
                        I(kSender) = -1;
                        B(story(open) + 4) = 1;
                    }
                    F(kTypeRate) = 0.4f;
                    B(kIsActive) = B(kDisplayEnabled);
                }
                F(kTypeAcc) = F(kTypeAcc) - F(kTypeRate);
            } while (F(kTypeRate) < F(kTypeAcc));
        }
        if (0xc < row)
            row = 0xc;
        I(kLastTick) = I(kFrameTick);
        if ((0 < I(kAnswerCount) || B(kAnimComplete) != 1) && B(kBlink))
            draw_.colored_box(tx(), ty(), cw(font), ch(font), 8, false); // the cursor
    }
    if (B(kCheat) || B(kDebug)) {
        text_.draw("Selected message", 1, 0x3c, 0x14, 3, 4, 6);
        text_.draw(std::to_string(I(story(I(kOpenIndex)))).c_str(), 0x87, 0x3c, 0x14, 3, 4, 6);
        text_.draw(std::to_string(I(kTyped)).c_str(), 0x82, 0x50, 0x14, 3, 4, 6);
        text_.draw(std::to_string(I(kPos)).c_str(), 0x82, 100, 0x14, 3, 4, 6);
        char buf[256];
        if (I(0x9fb3c4) == 0) // g_MsgBlock_SpeedOverride
            std::snprintf(buf, sizeof buf, "Message speed: %s", mem_cstr(m, 0x9f3aec, 3).c_str());
        else
            std::snprintf(buf, sizeof buf, "Over.: %d, Ered.: %s", I(0x9fb3c4), mem_cstr(m, 0x9f3aec, 3).c_str());
        text_.draw(buf, 1, 0x46, 0x50, 3, 4, 0x22);
    }
    if (B(kAlienSoundOn))
        text_.draw(game_.text.get(0x13, 4, 1).c_str(), 1, 0x28, 0x14, 3, 4, B(kBlink) ? 0x25 : 1);
}

} // namespace ig2::ui
