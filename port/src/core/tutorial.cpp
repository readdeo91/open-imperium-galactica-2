#include "core/tutorial.h"

#include "core/diplomacy.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/session.h"
#include "core/trade.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <strings.h>

namespace ig2 {

int tutorial_count_player_tanks(Game& game);
bool Parser_num(char c);

namespace {

// the tutorial's globals (names from ig2source names.csv)
constexpr uint32_t kEventActive = 0xbc806c;   // g_TutorialEventActive
constexpr uint32_t kClickFlag = 0xbc8198;     // g_TutorialWaitClickFlag
constexpr uint32_t kPulseRising = 0x71a3e0;   // g_TutorialUI_PulseRising
constexpr uint32_t kActive = 0x71a3e1;        // g_Tutorial_ActiveFlag
constexpr uint32_t kPulse = 0xbc9664;         // g_TutorialUI_PulseLevel
constexpr uint32_t kShipSellOff = 0xbca331;   // g_Tutorial_ShipSellDisabled
constexpr uint32_t kSmallOff = 0xbc8048;      // g_Tutorial_SmallTextWindowOff
constexpr uint32_t kPos = 0xbc9688;           // g_TutorialScriptCurrentPos
constexpr uint32_t kEnd = 0xbc81a0;           // g_TutorialScriptEnd
constexpr uint32_t kTimeUnused = 0xbca2b4;    // g_Tutorial_TimeSeconds_Unused
constexpr uint32_t kElapsedUnused = 0xbc8608; // g_Tutorial_ElapsedSeconds_Unused
constexpr uint32_t kStartTime = 0xbc8320;     // g_Tutorial_StartTime
constexpr uint32_t kStartTick = 0xbc8194;     // g_Tutorial_StartTick
constexpr uint32_t kWaitCounter = 0xbc81b0;   // g_Tutorial_WaitCounter
constexpr uint32_t kRestart = 0xbc85f8;       // g_TutorialRestartFlag
constexpr uint32_t kQueueLen = 0xbc8188;      // g_Tutorial_TypeQueueLength
constexpr uint32_t kQueue = 0xbc96a0;         // g_Tutorial_TypeQueue
constexpr uint32_t kScrollPos = 0xbc833c;     // g_TutorialUI_ScrollPos (signed byte)
constexpr uint32_t kStepX = 0xbc819c, kStepY = 0xbc81a8;     // g_TutorialUI_BoxStepX/Y
constexpr uint32_t kBoxX = 0xbc8054, kBoxY = 0xbc8050;       // g_TutorialUI_BoxX/Y
constexpr uint32_t kTargetX = 0xbca25c, kTargetY = 0xbca258; // g_TutorialUI_BoxTargetX/Y
constexpr uint32_t kMoveTicks = 0xbca34c;     // g_TutorialUI_BoxMoveTicks
constexpr uint32_t kAccum = 0xbc85e4, kStep = 0xbc85e8, kSpeed = 0xbc8190; // g_Tutorial_TypeAccum/Step/Speed
constexpr uint32_t kCounter = 0xbc8064;       // g_TutorialCounter
constexpr uint32_t kWaitAtlepes = 0xbc9686, kWaitMouse = 0xbc9687, kWaitScreen = 0xbca270, kWaitScreenId = 0xbca260;
constexpr uint32_t kWaitText = 0xbc832d, kWaitBattle = 0xbca328, kWaitSound = 0xbca332, kWaitEvent = 0xbca2b8;
constexpr uint32_t kWaitTicks = 0xbc8324;     // g_TutorialWaitTicks
constexpr uint32_t kSplitOff = 0xbca325, kProductionOff = 0xbca326, kNewSpiesOff = 0xbca327, kDemolishOff = 0xbca330;
constexpr uint32_t kStarmapOff = 0xbca343, kColonyOff = 0xbca344, kExitOff = 0xbca345;
constexpr uint32_t kSpeechIndex = 0xbc8328, kSpeechSize = 0xbc8220;
constexpr uint32_t kLastFrameTick = 0xbc860c, kFrame = 0xbca334, kFrameCount = 0xbc8060;
constexpr uint32_t kBuildingOff = 0xbca274;   // g_Tutorial_BuildingDisabled[0x3c]
constexpr uint32_t kScreenLocked = 0xbc968c;  // g_UI_ScreenLocked[0x14]
constexpr uint32_t kScroll = 0xbc8354;        // g_TutorialUI_ScrollBuffer: 8 rows of 40 (char, colour)
constexpr uint32_t kOverrunOff = 0xbca338;    // g_Tutorial_OverrunDisabled
constexpr uint32_t kSavedAI = 0xbc805c, kAIDisabled = 0x9a301c;
constexpr uint32_t kGrOverrun = 0x9a3014, kSavedGr = 0xbc804c, kSpOverrun = 0x9a3010, kSavedSp = 0xbc965c;
constexpr uint32_t kAutoGround = 0x9a300c, kSavedAutoGround = 0xbca264, kAutoSpace = 0x9a3008, kSavedAutoSpace = 0xbc81ac;
constexpr uint32_t kDuck = 0xa9e18c;          // g_Music_DuckTarget
constexpr uint32_t kOnlySpy = 0x71a3dc;       // g_Tutorial_OnlySpyMission
constexpr uint32_t kMainName = 0xbca2c0, kTargetName = 0xbca350; // g_Tutorial_TargetNameBuffer, g_TutorialTargetName
constexpr uint32_t kDemoMode = 0x99c68e;
constexpr uint32_t kColour = 0xbc9660, kHighlight = 0xbc8058, kInput = 0xbc9668; // TypeColour, TypeHighlight, InputBuffer
constexpr uint32_t kTextLen = 0xbca33c, kTypeText = 0xbc8620, kTexture = 0xbc9620, kScriptName = 0xbc8340;
constexpr uint32_t kModelKind = 0xbc9658, kBoomGrow = 0xbc8068, kBoxHold = 0xbc818c, kBoxSlide = 0xbc81b4; // g_DemoMode_*
constexpr uint32_t kPlanetsAtWait = 0xbca26c, kKnownAtWait = 0xbc9654, kTanksAtWait = 0xbc8614;
constexpr uint32_t kLog = 0xbc8224;           // g_LatestTutorialCommands: 5 rows of 0x32
constexpr uint32_t kRecording = 0xbca324, kTick = 0xbca2b0, kTotalTick = 0x98fff0;
constexpr uint32_t kStartChapter = 0xbca32c, kScriptPointer = 0xbc8178, kWaitTimer = 0xbc81a4, kOpenMenu = 0xbca340;
constexpr uint32_t kShift = 0x98fff4, kAlt = 0x982d2d, kCtrl = 0x992c70;
constexpr uint32_t kView = 0x99c008, kRequestedView = 0x98fd50, kPlayer = 0x6d2c68, kMaxPlanets = 0x6d2cf4;
constexpr uint32_t kFleetCount = 0x993a58, kStackCount = 0x96df60, kStacks = 0x999fa0;
// the mouse
constexpr uint32_t kMouseX = 0x6e175c, kMouseY = 0x6e1760, kLastMouseX = 0xa03b7c, kLastMouseY = 0xa03b78;
constexpr uint32_t kRawAny = 0xa03b68, kRawLeft = 0xa03b6d, kRawRight = 0xa03b75;
constexpr uint32_t kAnyDown = 0xa03b40, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kAnyPressed = 0xa03b3b, kAnyReleased = 0xa03b50;
constexpr uint32_t kCursorShape = 0xa08920, kOffsetMode = 0xa03b39;
constexpr uint32_t kLeftPressX = 0xa03b44, kLeftPressY = 0xa03b3c, kRightPressX = 0xa03b60, kRightPressY = 0xa03b64;
constexpr uint32_t kQueueRead = 0x9a30a0, kQueueWrite = 0x9a30a4, kKeyType = 0x9a2f20, kKeyCode = 0x9a2f08;

uint32_t planet(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; }
uint32_t log_row(int k) { return kLog + static_cast<uint32_t>(k) * 0x32; }

std::size_t mem_strlen(const Memory& m, uint32_t a)
{
    std::size_t n = 0;
    while (m.at<char>(a + static_cast<uint32_t>(n)) != 0)
        n++;
    return n;
}
void mem_strcpy(Memory& m, uint32_t dst, uint32_t src)
{
    const std::size_t n = mem_strlen(m, src) + 1; // forward, as the original's rep movs
    for (std::size_t i = 0; i < n; i++)
        m.at<char>(dst + static_cast<uint32_t>(i)) = m.at<char>(src + static_cast<uint32_t>(i));
}
void mem_put(Memory& m, uint32_t dst, const std::string& s)
{
    std::memcpy(m.ptr(dst, static_cast<uint32_t>(s.size() + 1)), s.c_str(), s.size() + 1);
}
void mem_cat(Memory& m, uint32_t dst, const std::string& s) { mem_put(m, dst + static_cast<uint32_t>(mem_strlen(m, dst)), s); }

// a command's echo into the five rows of g_LatestTutorialCommands (shown with
// g_TutorialCounter): the rows move down one, the text into the first
void echo(Memory& m, const std::string& s)
{
    for (int k = 4; k >= 1; k--)
        mem_strcpy(m, log_row(k), log_row(k - 1));
    mem_put(m, kLog, s);
}

// Starmap_ReleaseCameraKeys (0x5ac6a0), Input_ClearKeyQueue, ColonyCam_ReleaseKeys
void release(Memory& m)
{
    m.at<uint8_t>(0xb768b0) = 0;  // g_Starmap_ZoomOutHeld
    m.at<uint8_t>(0xb4a01c) = 0;  // g_Starmap_ZoomInHeld
    m.at<uint8_t>(0xb7bba9) = 0;  // g_Starmap_ZoomOutTicks
    m.at<int32_t>(0xb49fd8) = 0;  // g_Starmap_ZoomInTicks
    m.at<int32_t>(0xb7fd50) = 0;  // g_Starmap_TiltUpKeyHeld
    m.at<uint8_t>(0xad4211) = 0;  // g_Starmap_TiltDownKeyHeld
    m.at<uint8_t>(0xb7bb5c) = 0;  // g_Starmap_RotateLeftHeld
    m.at<uint8_t>(0xb821c8) = 0;  // g_Starmap_RotateRightHeld
    m.at<int32_t>(kQueueRead) = m.at<int32_t>(kQueueWrite);
    m.at<uint32_t>(0x830438) = 0; // g_ColonyCam_ArrowKeys (4 bytes)
    m.at<uint16_t>(0x83043c) = 0; // g_ColonyCam_ZoomKeys (2 bytes)
}

// the player's wait ends (the count events, the 15 s wait)
void end_wait(Memory& m)
{
    release(m);
    m.at<uint8_t>(kClickFlag) = 0;
    m.at<uint8_t>(kEventActive) = 1;
    m.at<uint8_t>(kShift) = 0;
}

// SetEmpireFocus (0x5b50e0): the starmap camera glides to (x, -y)
void set_empire_focus(Memory& m, float x, float y)
{
    m.at<float>(0xaffde8) = x;  // g_Starmap_CameraTargetX
    m.at<uint8_t>(0xb821e9) = 1; // g_Starmap_CameraGliding
    m.at<float>(0xb0d8cc) = -y; // g_Starmap_CameraTargetY
    m.at<int32_t>(0xb0e25c) = 8; // g_Starmap_CameraGlideTicks
    m.at<float>(0xb47cf0) = m.at<float>(0x992c6c); // g_Starmap_ZoomTarget = g_Starmap_Zoom
    m.at<float>(0xad4214) = m.at<float>(0x990b00); // g_Starmap_RotationTarget = g_Starmap_Rotation
    m.at<float>(0xb80b5c) = m.at<float>(0x993f00); // g_Starmap_TiltTarget = g_Starmap_Tilt
}

void select_fleet(Game& game, int f)
{
    auto& m = game.mem;
    m.at<int32_t>(0x990c24) = f; // g_Starmap_CurrentFleet
    m.at<int32_t>(0x999f5c) = 2; // g_Starmap_CurrentViewMode
    m.at<uint8_t>(0xb80141) = 1; // g_UI_RefreshNeeded
    float x, y;
    std::memcpy(&x, game.fleet(f) + 0x30, 4);
    std::memcpy(&y, game.fleet(f) + 0x34, 4);
    set_empire_focus(m, x, y);
}

void select_planet(Game& game, int p)
{
    auto& m = game.mem;
    m.at<int32_t>(0x982960) = p; // g_CurrentPlanetID
    m.at<int32_t>(0x999f5c) = 1;
    m.at<uint8_t>(0xb80141) = 1;
    set_empire_focus(m, m.at<float>(planet(p) + 0x18), m.at<float>(planet(p) + 0x1c));
}

int16_t& knowledge(Memory& m, int p, int empire)
{
    return m.at<int16_t>(planet(p) + 0xd8 + static_cast<uint32_t>(empire) * 2);
}

// AddMarketItem (0x64d4b0): empire 1's design 3, dated today, onto the market under
// item 5's name, at half its price
void add_market_item(Game& game)
{
    auto& m = game.mem;
    uint8_t* d = game.design(1, 3);
    auto put = [&](uint32_t off, int32_t v) { std::memcpy(d + off, &v, 4); };
    put(0x6c, 5);
    d[0x70] = 0;
    put(0x74, m.at<int32_t>(0x990458)); // g_Game_CurrentYear
    put(0x78, m.at<int32_t>(0x993284)); // g_Game_CurrentMonth
    put(0x7c, m.at<int32_t>(0x993f08)); // g_Game_CurrentDay
    int32_t& count = m.at<int32_t>(0xba4978); // g_Market_SlotCount
    int k = 0;
    for (; k < count; k++)
        if (m.at<int16_t>(0x99ca9e + static_cast<uint32_t>(k) * 0x84) < 1) // g_MarketSlot_Kind
            break;
    if (k >= count) {
        if (count >= 0x28)
            return;
        k = count;
        count++;
    }
    const uint32_t slot = 0x99ca88 + static_cast<uint32_t>(k) * 0x84; // g_MarketSlots
    std::memcpy(m.ptr(slot, 0x84), d, 0x84);
    mem_strcpy(m, slot, 0x98329c); // g_Item_Name_Item5
    int32_t& price = m.at<int32_t>(slot + 0x24); // g_MarketSlot_Price
    price = static_cast<int32_t>(static_cast<double>(price) * 0.5);
}

// ---- the script's text ----

class Parser {
public:
    Parser(Game& game, int pos) : g(game), m(game.mem), pos(pos) {}
    int run();

private:
    Game& g;
    Memory& m;
    int pos;
    int ebp = 0;

    int end() const { return m.at<int32_t>(kEnd); }
    // the buffer is malloc(size + 100): the reads past the end see the padding
    char at(int i) const
    {
        const auto& s = g.tutorial_script;
        return i >= 0 && static_cast<std::size_t>(i) < s.size() ? static_cast<char>(s[static_cast<std::size_t>(i)]) : 0;
    }
    bool tag(const char* t) const
    {
        const std::size_t n = std::strlen(t);
        std::string s;
        for (std::size_t i = 0; i < n; i++)
            s += at(pos + ebp + static_cast<int>(i));
        return strncasecmp(s.c_str(), t, n) == 0;
    }
    // the common ending: on to the '>' (bounded by the end)
    int close()
    {
        while (pos + ebp < end() && at(pos + ebp) != '>')
            ebp++;
        return ebp;
    }
    static bool num(char c) { return (c >= '0' && c <= '9') || c == '.' || c == '-'; }
    // the number argument: from the tag on, past what is not a number (no bound), the
    // number's characters into g_TutorialUI_InputBuffer; `skip` numbers passed first
    int number(int skip = 0)
    {
        int i = pos + ebp;
        const int limit = static_cast<int>(g.tutorial_script.size());
        for (int k = 0; k < skip; k++) {
            while (i < limit && !num(at(i)))
                i++;
            while (i < limit && num(at(i)))
                i++;
        }
        while (i < limit && !num(at(i)))
            i++;
        std::string s;
        while (i < limit && num(at(i)))
            s += at(i++);
        mem_put(m, kInput, s);
        return std::atoi(s.c_str());
    }
    std::string input() const { return mem_cstr(m, kInput, 0x40); }
    // a quoted argument: on to the '"', then the characters up to the closing '"'.
    // A line break inside: `crlf` readers step over it and fill the buffer again from
    // its start; the others never get past it (the original loops forever: the port
    // stops there).
    std::string quoted(char* buf, bool crlf)
    {
        while (pos + ebp < end() && at(pos + ebp) != '"')
            ebp++;
        while (pos + ebp + 1 < end() && at(pos + ebp + 1) != '"') {
            int k = 0;
            while (pos + ebp + 1 < end()) {
                const char c = at(pos + ebp + 1);
                if (c == '"' || c == '\r')
                    break;
                buf[k] = c;
                buf[k + 1] = 0;
                k++;
                ebp++;
            }
            if (at(pos + ebp + 1) == '\r') {
                if (!crlf) {
                    g.not_ported("ParseTutorialScript: a line break inside a quoted name (the original loops forever)");
                    break;
                }
                ebp += 2;
            }
        }
        return buf;
    }
    std::string quoted(bool crlf)
    {
        std::array<char, 300> b{};
        return quoted(b.data(), crlf);
    }
    int player() const { return m.at<int32_t>(kPlayer); }
    int max_planets() const { return m.at<int32_t>(kMaxPlanets); }
    int flag(uint32_t a, uint8_t v, const char* text)
    {
        echo(m, text);
        m.at<uint8_t>(a) = v;
        return close();
    }
    int typeset();
    int wait_for_event();
    int give_fleet(bool killer);
};

int Parser::typeset()
{
    // <TYPE "..."> : two line breaks, then the text into the typing queue; a CR LF is
    // a space (and the character after it is taken as it is, even a '"'), LF a space
    echo(m, "TYPE ...");
    while (pos + ebp < end() && at(pos + ebp) != '"')
        ebp++;
    int32_t& len = m.at<int32_t>(kQueueLen);
    m.at<char>(kQueue + static_cast<uint32_t>(len++)) = '\r';
    m.at<char>(kQueue + static_cast<uint32_t>(len++)) = '\r';
    int n = 0;
    m.at<int32_t>(kTextLen) = 0;
    if (pos + ebp + 1 < end()) {
        do {
            char c = at(pos + ebp + 1);
            if (c == '"')
                break;
            while (c == '\r') {
                c = at(pos + ebp + 3);
                ebp += 2;
                m.at<char>(kQueue + static_cast<uint32_t>(len++)) = ' ';
                m.at<char>(kTypeText + static_cast<uint32_t>(n++)) = ' ';
            }
            c = at(pos + ebp + 1);
            m.at<char>(kQueue + static_cast<uint32_t>(len)) = c == '\n' ? ' ' : c;
            len++;
            m.at<char>(kTypeText + static_cast<uint32_t>(n++)) = c;
            ebp++;
        } while (pos + ebp + 1 < end());
        m.at<int32_t>(kTextLen) = n;
    }
    m.at<int32_t>(kColour) = 1;
    m.at<uint8_t>(kHighlight) = 0;
    // the speed follows the speech's length (none in the port: 15)
    if (m.at<int32_t>(kSpeechSize) == 0)
        m.at<float>(kSpeed) = 15.0f;
    else
        m.at<float>(kSpeed) = static_cast<float>(static_cast<double>(static_cast<float>(m.at<int32_t>(kTextLen))) /
                                                 static_cast<double>(static_cast<float>(m.at<int32_t>(kSpeechSize))) * 8000.0);
    m.at<float>(kAccum) = 0.0f;
    return close();
}

int Parser::wait_for_event()
{
    echo(m, "WAITING FOR AN EVENT");
    std::array<char, 100> b{};
    const std::string name = quoted(b.data(), false);
    static const struct {
        const char* name;
        int event;
    } kEvents[] = {
        {"colonizeaplanet", 2}, {"exploreaplanet", 1}, {"renameplanet", 3}, {"renamefleet", 4}, {"splitfleet", 5},
        {"producedestroyer", 6}, {"gotocolony", 7}, {"click on tank turret 1.0", 8}, {"research laser 2.0", 9},
        {"research heavy destroyer", 10}, {"equip laser 2.0", 0xb}, {"designdestroyer", 0xc},
        {"make friends in diplomacy", 0xd}, {"disable empire 6 in diplomacy", 0xe}, {"send a spy for information", 0xf},
        {"send a spy for counter intell", 0x10}, {"attack darkon empire", 0x11}, {"press i in spacewar", 0x12},
        {"build a small house", 0x13}, {"build a spaceship factory", 0x17}, {"build a tank factory", 0x18},
        {"build a fusion plant", 0x14}, {"movefleet", 0x15}, {"exitfromplanetinfo", 0x16}, {"build 3 tanks", 0x19},
        {"gotostarmap", 0x1a}, {"press pageupordown", 0x1b}, {"gotonomaincolony", 0x1c}, {"build a police", 0x1d},
        {"transfer tanks", 0x1e}, {"attack any empire", 0x1f}, {"win in spacebattle", 0x20},
        {"win in groundbattle", 0x21}, {"15masodperc", 0x22}, {"build a ship research", 0x23}, {"changetax", 0x24},
        {"changeautobuild", 0x25}, {"buildtradeport", 0x26}, {"buydestroyer", 0x27}, {"changetodiplomacy", 0x28},
        {"buildfoodfactory", 0x29}, {"exchangedipl", 0x2a}, {"sendsattoplanet", 0x2b},
    };
    bool found = false;
    for (const auto& e : kEvents)
        if (strcasecmp(name.c_str(), e.name) == 0) {
            m.at<int32_t>(kWaitEvent) = e.event;
            if (e.event == 9) // the laser's research is made ready (status 3)
                m.at<uint8_t>(0x9840e5 + static_cast<uint32_t>(player())) = 3;
            if (e.event == 0x22)
                m.at<int32_t>(kWaitTicks) = 0x640;
            found = true;
            break;
        }
    (void)found; // GameAssert("Unkown Event In Tutorial!!"): a log line
    // every planet of the player: +0x186 (g_Planet_RevoltLock) set
    for (int p = 1; p <= max_planets(); p++)
        if (m.at<uint8_t>(planet(p) + 0x20) == player())
            m.at<uint8_t>(planet(p) + 0x186) = 1;
    m.at<uint8_t>(kActive) = 1;
    if (m.at<uint8_t>(kEventActive)) {
        m.at<uint8_t>(kClickFlag) = 1;
        m.at<uint8_t>(kEventActive) = 0;
        m.at<int32_t>(kQueueRead) = m.at<int32_t>(kQueueWrite); // Input_ClearKeyQueue
        m.at<uint8_t>(kShift) = 0;
    }
    int known = 0, owned = 0;
    for (int p = 1; p <= max_planets(); p++)
        if (knowledge(m, p, player()) == 1)
            known++;
    m.at<int32_t>(kKnownAtWait) = known;
    for (int p = 1; p <= max_planets(); p++)
        if (m.at<uint8_t>(planet(p) + 0x20) == player())
            owned++;
    m.at<int32_t>(kPlanetsAtWait) = owned;
    m.at<int32_t>(kTanksAtWait) = tutorial_count_player_tanks(g);
    return close();
}

int Parser::give_fleet(bool killer)
{
    // the player's last planet but the galaxy's last (the loop stops one short; with
    // none the original's planet is uninitialised: the port takes 0)
    int p = 0;
    for (int i = 1; i < max_planets(); i++)
        if (m.at<uint8_t>(planet(i) + 0x20) == player())
            p = i;
    const float x = m.at<float>(planet(p) + 0x18) + 20.0f, y = m.at<float>(planet(p) + 0x1c) - 20.0f;
    if (!killer) {
        echo(m, "GIVE A KOLONIZALO FLEET");
        const int f = create_new_fleet(g, "Colonization", player(), 0, x, y, 0.0f);
        fleet_add_one_unit(g, f, 4);
        select_fleet(g, f);
        return close();
    }
    echo(m, "GIVE A BIG FLEET");
    const int n = number();
    if (n != player()) {
        const int f = create_new_fleet(g, "Unbeatable", n, 0, static_cast<float>((6 - n) * 20), 300.0f, 0.0f);
        for (int k = 0; k < 100; k++)
            fleet_add_one_unit(g, f, 0x2b);
        return close();
    }
    const int f = create_new_fleet(g, "Terminator", player(), 0, x, y, 0.0f);
    add_unit_to_fleet(g, f, 2, 0x19);
    for (int k = 0; k < 3; k++)
        fleet_add_one_unit(g, f, 3);
    fleet_add_one_unit(g, f, 6);
    select_fleet(g, f);
    for (int i = 1; i < max_planets(); i++)
        if (m.at<uint8_t>(planet(i) + 0x20) == 6)
            knowledge(m, i, player()) = 1;
    return close();
}

int Parser::run()
{
    // on to the next '<' (or a "/*" comment, skipped to its "*/" and on)
    int i = 0;
    const auto fail = [&] {
        clear_tutorial_data(g, true);
        g.not_ported("GameAssert: Incorrectly terminated tutorial file!");
        return 0;
    };
    if (pos < end())
        for (;;) {
            const char c = at(pos + i);
            if (c == '<' || (c == '/' && at(pos + i + 1) == '*'))
                break;
            i++;
            if (end() <= pos + i)
                break;
        }
    if (pos + i == end())
        return fail();
    while (at(pos + i) == '/' && at(pos + i + 1) == '*') {
        if (pos + i < end())
            while (pos + i + 1 - 1 < end() && !(at(pos + i) == '*' && at(pos + i + 1) == '/'))
                i++;
        if (pos + i == end())
            return fail();
        while (pos + i < end() && at(pos + i) != '<' && !(at(pos + i) == '/' && at(pos + i + 1) == '*'))
            i++;
        if (pos + i == end())
            return fail();
    }
    ebp = i + 1;
    const int P = player();

    if (tag("AT")) {
        const int x = number();
        std::string text = "AT  XPOS: " + input();
        const int y = number(1);
        text += "  YPOS: " + input();
        echo(m, text);
        m.at<int32_t>(kTargetX) = x;
        m.at<int32_t>(kTargetY) = y;
        const auto step = [&](uint32_t target, uint32_t box) {
            const int d = static_cast<int>(static_cast<double>(static_cast<float>(m.at<int32_t>(target))) -
                                           static_cast<double>(m.at<float>(box)));
            return static_cast<float>(static_cast<double>(std::abs(d)) / 40.0);
        };
        m.at<float>(kStepX) = step(kTargetX, kBoxX);
        m.at<float>(kStepY) = step(kTargetY, kBoxY);
        return close();
    }
    if (tag("END")) {
        echo(m, "END");
        clear_tutorial_data(g, true);
        ui_show_notice(g, "Tutorial END.", 7);
        return ebp;
    }
    if (tag("RETURNTOMAINMENU")) {
        echo(m, "RETURN TO MAIN MENU");
        clear_tutorial_data(g, true);
        m.at<int32_t>(kRequestedView) = 0xf;
        return ebp;
    }
    if (tag("SEEKCHAPTER")) {
        echo(m, "SEEKING FOR THE DEFAULT CHAPTER");
        const std::string s = "Chapter " + std::to_string(m.at<int32_t>(kStartChapter));
        while (pos + ebp < end()) {
            std::string here;
            for (std::size_t k = 0; k < s.size(); k++)
                here += at(pos + ebp + static_cast<int>(k));
            if (std::strncmp(here.c_str(), s.c_str(), s.size()) == 0)
                break;
            ebp++;
        }
        return close();
    }
    if (tag("QUIT")) {
        echo(m, "QUIT FROM GAME");
        clear_tutorial_data(g, true);
        g.not_ported("ParseTutorialScript QUIT: the program's exit");
        return close();
    }
    if (tag("KURVAANYAD")) {
        echo(m, "BAZMEG");
        g.not_ported("ParseTutorialScript KURVAANYAD: ColonyUI_OpenInfoPanel");
        return close();
    }
    if (tag("TYPE"))
        return typeset();
    if (tag("TIME")) {
        echo(m, "TIME");
        number();
        const int s = number(1); // both atoi calls read the second number
        m.at<int32_t>(kTimeUnused) = s + s * 60;
        return close();
    }
    if (tag("PLAYWAV")) {
        // TutorialVoice_Exists (a speech still playing: the tag again next tick) is
        // always false: the speech is not ported
        echo(m, "PLAY WAV ");
        while (pos + ebp < end() && at(pos + ebp) != '"')
            ebp++;
        std::string name;
        while (pos + ebp + 1 < end() && at(pos + ebp + 1) != '"')
            name += at(pos + ebp + 1), ebp++;
        // data/mfx/tutorial/<name>: its size sets the typing's speed
        std::error_code ec;
        const auto size = std::filesystem::file_size(g.game_dir / "Data" / "mfx" / "tutorial" / name, ec);
        m.at<int32_t>(kSpeechSize) = ec ? 0 : static_cast<int32_t>(size);
        m.at<int32_t>(0x6eff20) = 0x3c; // g_Option_SoundVolume: 100 for Speech_PlayFile, then 60
        g.not_ported("ParseTutorialScript PLAYWAV: Speech_PlayFile (the tutorial's speech)");
        mem_cat(m, kLog, "'");
        mem_cat(m, kLog, name);
        mem_cat(m, kLog, "'");
        return close();
    }
    if (tag("COUNT")) {
        m.at<int32_t>(kWaitCounter) = number();
        echo(m, "WAIT FOR COUNTER " + input());
        return close();
    }
    if (tag("GIVE MONEY")) {
        echo(m, "GIVING THE PLAYER SOME MONEY");
        add_empire_money(g, P, 0, static_cast<double>(number()));
        return close();
    }
    if (tag("DISABLE HAJOELADAS"))
        return flag(kShipSellOff, 1, "DISABLE HAJOELADAS");
    if (tag("DISABLE OVERRUN")) {
        echo(m, "DISABLE OVERRUN");
        m.at<uint8_t>(kOverrunOff) = 1;
        m.at<int32_t>(kSavedSp) = m.at<int32_t>(kSpOverrun);
        m.at<int32_t>(kSpOverrun) = 1;
        m.at<int32_t>(kSavedGr) = m.at<int32_t>(kGrOverrun);
        m.at<int32_t>(kSavedAutoSpace) = m.at<int32_t>(kAutoSpace);
        m.at<int32_t>(kGrOverrun) = 1;
        m.at<int32_t>(kSavedAutoGround) = m.at<int32_t>(kAutoGround);
        m.at<int32_t>(kAutoSpace) = 0;
        m.at<int32_t>(kAutoGround) = 0;
        return close();
    }
    if (tag("DISABLE STARMAP"))
        return flag(kStarmapOff, 1, "DISABLE STARMAP DOLGAI");
    if (tag("ENABLE STARMAP"))
        return flag(kStarmapOff, 0, "ENABLE STARMAP DOLGAI");
    if (tag("DOUBLEGOMB ON")) {
        echo(m, "ENABLE DOUBLE BUTTON");
        if (g.research_toggle_double_money)
            g.research_toggle_double_money();
        else
            g.not_ported("ParseTutorialScript DOUBLEGOMB ON: ResearchUI_ToggleDoubleMoney");
        return close();
    }
    if (tag("DOUBLEGOMB OFF")) {
        echo(m, "DISABLE DOUBLE BUTTON");
        return close();
    }
    if (tag("DISABLE COLONY"))
        return flag(kColonyOff, 1, "DISABLE COLONY DOLGAI");
    if (tag("ENABLE COLONY"))
        return flag(kColonyOff, 0, "ENABLE COLONY DOLGAI");
    if (tag("DISABLE EXITGOMB"))
        return flag(kExitOff, 1, "DISABLE EXITGOMB");
    if (tag("ENABLE EXITGOMB"))
        return flag(kExitOff, 0, "ENABLE EXITGOMB");
    if (tag("DISABLE AI")) {
        echo(m, "DISABLE AI");
        m.at<int32_t>(kAIDisabled) = 1;
        return close();
    }
    if (tag("ENABLE AI")) {
        echo(m, "ENABLE AI");
        m.at<int32_t>(kAIDisabled) = 0;
        return close();
    }
    if (tag("DISABLE ROMBOLAS"))
        return flag(kDemolishOff, 1, "DISABLE ROMBOLAS");
    if (tag("ENABLE ROMBOLAS"))
        return flag(kDemolishOff, 0, "ENABLE ROMBOLAS");
    if (tag("DISABLE SPLITFLEET"))
        return flag(kSplitOff, 1, "DISABLE SPLIT");
    if (tag("ENABLE SPLITFLEET"))
        return flag(kSplitOff, 0, "ENABLE SPLIT");
    if (tag("DISABLE PRODUCTION"))
        return flag(kProductionOff, 1, "DISABLE PRODUCTION");
    if (tag("ENABLE PRODUCTION"))
        return flag(kProductionOff, 0, "ENABLE PRODUCTION");
    if (tag("DISABLE SCREEN")) {
        const int n = number();
        m.at<uint8_t>(kScreenLocked + static_cast<uint32_t>(n)) = 1;
        echo(m, "DISABLE SCREEN " + input());
        return close();
    }
    if (tag("ENABLE SCREEN")) {
        const int n = number();
        m.at<uint8_t>(kScreenLocked + static_cast<uint32_t>(n)) = 0;
        echo(m, "ENABLE SCREEN " + input());
        return close();
    }
    if (tag("DISABLE ALL SCREENS")) {
        echo(m, "DISABLE ALL SCREENS");
        for (int n = 0; n < 0x14; n++)
            if (n != 0xd)
                m.at<uint8_t>(kScreenLocked + static_cast<uint32_t>(n)) = 1;
        return close();
    }
    if (tag("CENTERFLEET")) {
        echo(m, "CENTER SCREEN TO A FLEET");
        for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++)
            if (g.fleet(f)[0x15] == P) {
                select_fleet(g, f);
                break;
            }
        return close();
    }
    if (tag("FIND FLEET")) {
        echo(m, "FIND A FLEET");
        const std::string name = quoted(false);
        for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++)
            if (g.fleet(f)[0x15] == P && std::strcmp(reinterpret_cast<const char*>(g.fleet(f)), name.c_str()) == 0) {
                select_fleet(g, f);
                break;
            }
        return close();
    }
    if (tag("FIND PLANET")) {
        echo(m, "FIND A PLANET");
        const std::string name = quoted(false);
        for (int p = 1; p <= max_planets(); p++)
            if (m.at<uint8_t>(planet(p) + 0x20) == P && mem_cstr(m, planet(p), 0x18) == name) {
                select_planet(g, p);
                break;
            }
        return close();
    }
    if (tag("SHOW PLANET")) {
        echo(m, "SHOW PLANET");
        const std::string name = quoted(false);
        for (int p = 1; p <= max_planets(); p++)
            if (mem_cstr(m, planet(p), 0x18) == name) {
                knowledge(m, p, P) = 1;
                break;
            }
        return close();
    }
    if (tag("CENTERPLANET")) {
        echo(m, "CENTER SCREEN TO A PLANET");
        for (int p = 1; p <= max_planets(); p++)
            if (m.at<uint8_t>(planet(p) + 0x20) == P) {
                select_planet(g, p);
                break;
            }
        return close();
    }
    if (tag("CENTERUNCOLONISEDPLANET")) {
        echo(m, "CENTER SCREEN TO AN UNCOLONISED PLANET");
        for (int p = 1; p <= max_planets(); p++)
            if (knowledge(m, p, P) == 1 && m.at<uint8_t>(planet(p) + 0x20) == 0) {
                select_planet(g, p);
                break;
            }
        return close();
    }
    if (tag("ENABLE INVENTION") || tag("DISABLE INVENTION")) {
        const bool on = tag("ENABLE INVENTION");
        const int n = number();
        const uint32_t item = 0x982d38 + static_cast<uint32_t>(n) * 0x114;
        m.at<uint8_t>(item + 0x45 + static_cast<uint32_t>(P)) = on ? 5 : 1; // the item's research status
        echo(m, (on ? "INSTANT RESEARCH OF " : "UNDO RESEARCH OF ") + mem_cstr(m, item, 0x40));
        return close();
    }
    if (tag("ENABLE BUILDING")) {
        m.at<uint8_t>(kBuildingOff + static_cast<uint32_t>(number())) = 0;
        echo(m, "ENABLE BUILDING " + input());
        return close();
    }
    if (tag("DISABLE BUILDING")) {
        m.at<uint8_t>(kBuildingOff + static_cast<uint32_t>(number())) = 1;
        echo(m, "DISABLE BUILDING " + input());
        return close();
    }
    if (tag("DISABLE ALL BUILDINGS")) {
        echo(m, "ENABLE BUILDINGS"); // the echo says ENABLE
        std::memset(m.ptr(kBuildingOff, 0x3c), 1, 0x3c);
        return close();
    }
    if (tag("ENABLE ALL BUILDINGS")) {
        echo(m, "ENABLE ALL BUILDINGS");
        std::memset(m.ptr(kBuildingOff, 0x3c), 0, 0x3c);
        return close();
    }
    if (tag("DISABLE AUTOBUILD")) {
        echo(m, "DISABLE AUTOBUILD");
        for (int p = 1; p <= max_planets(); p++)
            m.at<uint8_t>(planet(p) + 0x6c) = 0;
        return close();
    }
    if (tag("DISABLE TRADERS")) {
        echo(m, "DISABLE TRADERS");
        for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++)
            if (g.fleet(f)[0x15] == 9) {
                g.fleet(f)[0x18] |= 1;
                const int16_t story = 0x29a;
                std::memcpy(g.fleet(f) + 0x16, &story, 2);
            }
        return close();
    }
    if (tag("ENABLE TRADERS")) {
        echo(m, "ENABLE TRADERS");
        for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++)
            if (g.fleet(f)[0x15] == 9)
                g.fleet(f)[0x18] &= 0xfe;
        return close();
    }
    if (tag("PLAYMOUSE")) {
        const std::string file = quoted(true);
        // TutorialRec_LoadMouse: tutorial/<script>/<file>: the frame count, then per
        // frame x, y and the buttons (12 bytes), the keys' flag and with it 20 bytes of keys
        const std::string path = "tutorial/" + mem_cstr(m, kScriptName, 0x40) + file;
        auto data = g.data.read(path);
        if (!data)
            throw std::runtime_error("TutorialRec_LoadMouse: " + path + " not found");
        const auto& d = *data;
        std::size_t r = 0;
        const auto take = [&](void* out, std::size_t n) {
            if (r + n > d.size())
                throw std::runtime_error("TutorialRec_LoadMouse: " + path + " is short");
            std::memcpy(out, d.data() + r, n);
            r += n;
        };
        int32_t frames = 0;
        take(&frames, 4);
        m.at<int32_t>(kFrameCount) = frames;
        g.tutorial_mouse.assign(static_cast<std::size_t>(frames * 9 + 0x12) * 4, 0);
        for (int k = 0; k < frames; k++) {
            uint8_t* rec = g.tutorial_mouse.data() + static_cast<std::size_t>(k) * 0x24;
            take(rec, 12);
            take(rec + 0x20, 1);
            if (rec[0x20] == 1)
                take(rec + 0xc, 20);
        }
        m.at<uint8_t>(kRawLeft) = 0;
        m.at<uint8_t>(kRawRight) = 0;
        m.at<uint8_t>(kRawAny) = 0;
        m.at<int32_t>(kFrame) = 0;
        echo(m, "PLAY MOUSE: " + file);
        return close();
    }
    if (tag("SET MAIN BOLYGONEV")) {
        const std::string name = quoted(reinterpret_cast<char*>(m.ptr(kMainName, 0x90)), true);
        echo(m, "SETTING MAIN BOLYGO NAME TO: " + name);
        return close();
    }
    if (tag("WAITFORMOUSE"))
        return flag(kWaitMouse, 1, "WAITING FOR MOUSE MOVE TO END");
    if (tag("WAITFORSCREEN")) {
        echo(m, "WAITING FOR A SCREEN");
        m.at<uint8_t>(kWaitScreen) = 1;
        m.at<int32_t>(kWaitScreenId) = number();
        return close();
    }
    if (tag("WAITFORBATTLE")) {
        echo(m, "WAITING FOR BATTLE TO BEGIN");
        m.at<uint8_t>(kWaitBattle) = 1;
        // every fleet of the player without tanks gets two of design 9
        for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++) {
            if (g.fleet(f)[0x15] != P)
                continue;
            bool tanks = false;
            for (int s = 0; s < m.at<int32_t>(kStackCount); s++) {
                const uint32_t S = kStacks + static_cast<uint32_t>(s) * 8;
                const int16_t d = m.at<int16_t>(S + 2);
                if (m.at<int16_t>(S) == f && d != 0x7fff && g.design(P, d)[0x36] == 0)
                    tanks = true;
            }
            if (!tanks)
                add_unit_to_fleet(g, f, 9, 2);
        }
        return close();
    }
    if (tag("WAITFORTEXT"))
        return flag(kWaitText, 1, "WAITING FOR TEXT TO BE TYPED OUT");
    if (tag("WAITFOREVENT"))
        return wait_for_event();
    if (tag("LOADSCENARIO")) {
        // the main menu has loaded tutorial<n>.scn already: nothing is done
        echo(m, "LOADING A SCENARIO");
        while (pos + ebp < end() && at(pos + ebp) != '"')
            ebp++;
        return close();
    }
    if (tag("LOADSAVEGAME")) {
        echo(m, "LOADING A SAVED GAME");
        g.not_ported("ParseTutorialScript LOADSAVEGAME (ProcessGameSaveLoad of tutorial/saved)");
        return close();
    }
    if (tag("GAMESPEED")) {
        echo(m, "SET GAMESPEED");
        const int n = number();
        if (n == 0)
            set_game_paused(g, true, false);
        else {
            set_game_speed(g, n, false); // the force argument is a leftover register
            set_game_paused(g, false, false);
        }
        return close();
    }
    if (tag("CHAPTER")) {
        echo(m, "NEW CHAPTER");
        return close();
    }
    if (tag("WAITFORATLEPES"))
        return flag(kWaitAtlepes, 1, "WAITING FOR ATLEPES TO COMPLETE");
    if (tag("DIPLOMACY EXPLORE EMPIRE")) {
        echo(m, "EXPLORE EMPIRE IN DIPLOMACY");
        const int n = number();
        diplomacy_on_empire_met(g, n, true);
        m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player() * 19 + n)) = 1; // g_EmpireDiscoveryMatrix
        return close();
    }
    if (tag("EXPLORE EMPIRE")) {
        echo(m, "EXPLORE EMPIRE IN DIPLOMACY");
        const int n = number();
        m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(player() * 19 + n)) = 1;
        return close();
    }
    if (tag("GIVE KILLER FLEET"))
        return give_fleet(true);
    if (tag("GIVE KOLONIZALO FLEET"))
        return give_fleet(false);
    if (tag("PAUSE")) {
        echo(m, "PAUSE");
        set_game_paused(g, true, false);
        return close();
    }
    if (tag("UNPAUSE")) {
        echo(m, "UNPAUSE");
        set_game_paused(g, false, false);
        return close();
    }
    if (tag("IRRITATEME")) {
        echo(m, "MAKE AN EMPIRE IRRITATING ME");
        g.not_ported("ParseTutorialScript IRRITATEME: TriggerDiplomaticEvent_Simple(6, player, 4, -1)");
        return close();
    }
    if (tag("SPY MISSION")) {
        echo(m, "ONLY THIS MISSION WILL BE AVAILABLE");
        m.at<int32_t>(kOnlySpy) = number();
        return close();
    }
    if (tag("ADD DESTROYERS TO TRADE")) {
        echo(m, "ADD DESTROYERS TO TRADE");
        for (int k = 0; k < 4; k++)
            add_market_item(g);
        return close();
    }
    if (tag("DISABLE NEW SPIES"))
        return flag(kNewSpiesOff, 1, "MAKE AN EMPIRE IRRITATING ME"); // the echo of IRRITATEME
    if (tag("DISABLE TEXTWINDOW"))
        return flag(kSmallOff, 1, "DISABLE SMALL TEXTWINDOW");
    if (tag("GOTO SCREEN")) {
        echo(m, "GOING TO AN ANOTHER SCREEN");
        m.at<int32_t>(kRequestedView) = number();
        return close();
    }
    if (tag("SEND MESSAGE")) {
        echo(m, "SENDING A MESSAGE");
        number();
        g.not_ported("ParseTutorialScript SEND MESSAGE: Story_NewMessage");
        return close();
    }
    if (tag("RESTART"))
        return flag(kRestart, 1, "RESTARTING...");
    if (tag("TEXTURE")) {
        const std::string name = quoted(reinterpret_cast<char*>(m.ptr(kTexture, 0x40)), false);
        echo(m, "TEXTURE CHANGE");
        return close();
    }
    g.not_ported("GameAssert: Unknown tutorial command found!");
    clear_tutorial_data(g, true);
    return ebp - 1;
}

// the text box's rows move up one; the last row empty (spaces of colour 1)
void scroll(Memory& m)
{
    for (uint32_t a = kScroll; a < 0xbc8584; a += 0x50)
        for (uint32_t i = 0; i < 0x50; i++)
            m.at<uint8_t>(a + i) = m.at<uint8_t>(a + i + 0x50);
    for (uint32_t a = 0xbc8585; a < 0xbc85d5; a += 2) {
        m.at<uint8_t>(a - 1) = ' ';
        m.at<uint8_t>(a) = 1;
    }
}

// the typing queue's first character off
void pop(Memory& m)
{
    int32_t& len = m.at<int32_t>(kQueueLen);
    len--;
    for (int i = 0; i < len; i++)
        m.at<char>(kQueue + static_cast<uint32_t>(i)) = m.at<char>(kQueue + static_cast<uint32_t>(i) + 1);
}

// one character of the queue into the text box (a word that does not fit goes to a
// new row; "#C<n>#" sets the colour, "#V...#" the pulsing highlight)
void type_one(Game& game)
{
    auto& m = game.mem;
    int32_t& len = m.at<int32_t>(kQueueLen);
    int8_t& col = m.at<int8_t>(kScrollPos);
    const auto Q = [&](int i) { return m.at<char>(kQueue + static_cast<uint32_t>(i)); };
    while (Q(0) == '\r') {
        if (len < 1)
            return;
        pop(m);
        col = 0;
        scroll(m);
    }
    if (len < 1)
        return;
    // the word's length (the '#' codes left out, in their odd way)
    int count = 0;
    for (int i = 0; Q(i) != ' ' && Q(i) != '\r' && i < len; i++) {
        const char next = Q(i + 1);
        if (next != '#' && (Q(i) != '#' || Q(i + 2) != '#'))
            count++;
        if (next == ' ' || next == '\r')
            break;
    }
    if (0x28 - col < count) {
        col = 0;
        scroll(m);
    }
    while (Q(0) == ' ' && col == 0 && len > 0)
        pop(m);
    while (Q(0) == '#') {
        for (;;) {
            if (len < 1)
                return;
            if (Q(0) != '#')
                goto emit;
            if (Q(1) == 'C') {
                pop(m);
                int i = 0;
                while (!Parser_num(Q(i)))
                    i++;
                std::string s;
                while (Parser_num(Q(i)))
                    s += Q(i++);
                mem_put(m, kInput, s);
                m.at<int32_t>(kColour) = std::atoi(s.c_str());
                while (Q(0) != '#') {
                    if (len < 1)
                        goto emit;
                    pop(m);
                }
                if (len > 0) {
                    pop(m);
                    if (Q(0) != '#')
                        goto emit;
                }
            }
            if (Q(1) == 'V')
                break;
            if (Q(1) != 'C') {
                game.not_ported("Tutorial_Update: a '#' code other than C or V (the original loops forever)");
                return;
            }
        }
        if (len > 0) {
            pop(m);
            if (Q(0) != '#') {
                do {
                    if (len < 1)
                        break;
                    pop(m);
                } while (Q(0) != '#');
            }
            if (len > 0)
                pop(m);
        }
        m.at<uint8_t>(kHighlight) = 1;
    }
emit:
    if (len > 0) {
        const uint32_t cell = 0xbc8584 + static_cast<uint32_t>(col) * 2; // g_TutorialUI_ScrollBuffer_LastRow
        m.at<char>(cell) = Q(0);
        m.at<uint8_t>(cell + 1) = static_cast<uint8_t>(m.at<uint8_t>(kHighlight) * 0x40 + m.at<int32_t>(kColour));
        pop(m);
        col++;
    }
}

} // namespace

bool Parser_num(char c) { return (c >= '0' && c <= '9') || c == '.' || c == '-'; }

void ui_show_notice(Game& game, const std::string& text, int colour)
{
    auto& m = game.mem;
    // only the first characters are compared: an empty text always scrolls the board,
    // a text scrolls it unless the last line is empty
    if (text.empty() || !game.notice_lines[7].empty()) {
        for (int i = 0; i < 7; i++) {
            game.notice_lines[static_cast<std::size_t>(i)] = game.notice_lines[static_cast<std::size_t>(i) + 1];
            m.at<int32_t>(0xb768b8 + static_cast<uint32_t>(i) * 4) = m.at<int32_t>(0xb768bc + static_cast<uint32_t>(i) * 4);
        }
        m.at<int32_t>(0xb8220c) = 0; // g_Notice_ScrollPixels
    }
    game.notice_lines[7] = text;
    m.at<int32_t>(0xb82208) = m.at<int32_t>(0x99c550); // g_Notice_ScrollTime = g_CurrentTickCount
    m.at<int32_t>(0xb768d4) = colour;                  // g_Notice_Colour7
}

void tutorial_release_input(Game& game) { release(game.mem); }

int tutorial_count_player_tanks(Game& game)
{
    // the player's fleets' stacks (one each), then every planet's ground units that
    // are not buildings or the like, whoever owns them (no owner test)
    auto& m = game.mem;
    int n = 0;
    for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++) {
        if (game.fleet(f)[0x15] != m.at<int32_t>(kPlayer))
            continue;
        for (int s = 0; s < m.at<int32_t>(kStackCount); s++) {
            const uint32_t S = kStacks + static_cast<uint32_t>(s) * 8;
            if (m.at<int16_t>(S) == f && m.at<int16_t>(S + 2) != 0x7fff)
                n++;
        }
    }
    for (int p = 1; p <= m.at<int32_t>(kMaxPlanets); p++)
        for (int i = 0; i < m.at<int32_t>(grwar_battle(p) + 0x180); i++)
            if (GroundUnit* u = grwar_unit(game, p, i)) // a used slot (with no object the original reads a stale pointer)
                if ((u->get<uint32_t>(0x188) & 0x4028000) == 0)
                    n += u->get<int32_t>(400);
    return n;
}

namespace {

void check_count_events(Game& game)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(kClickFlag))
        return;
    const int P = m.at<int32_t>(kPlayer);
    if (m.at<int32_t>(kWaitEvent) == 2) {
        int owned = 0;
        for (int p = 1; p <= m.at<int32_t>(kMaxPlanets); p++)
            if (m.at<uint8_t>(planet(p) + 0x20) == P)
                owned++;
        if (m.at<int32_t>(kPlanetsAtWait) < owned) {
            m.at<int32_t>(kWaitEvent) = 0;
            end_wait(m);
        }
    }
    // the tanks in the player's "Assault fleet"
    int assault = 0;
    for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++) {
        if (game.fleet(f)[0x15] != P || strcasecmp(reinterpret_cast<const char*>(game.fleet(f)), "Assault fleet") != 0)
            continue;
        for (int s = 0; s < m.at<int32_t>(kStackCount); s++) {
            const uint32_t S = kStacks + static_cast<uint32_t>(s) * 8;
            const int16_t d = m.at<int16_t>(S + 2);
            if (m.at<int16_t>(S) == f && d != 0x7fff && game.design(P, d)[0x36] == 0)
                assault += m.at<int32_t>(S + 4);
        }
    }
    if (m.at<int32_t>(kWaitEvent) == 0x19 && m.at<int32_t>(kTanksAtWait) + 3 <= tutorial_count_player_tanks(game)) {
        m.at<int32_t>(kWaitEvent) = 0;
        if (m.at<uint8_t>(kClickFlag))
            end_wait(m);
    }
    if (3 < assault && m.at<int32_t>(kWaitEvent) == 0x1e) {
        m.at<int32_t>(kWaitEvent) = 0;
        if (m.at<uint8_t>(kClickFlag))
            end_wait(m);
    }
}

} // namespace

void clear_tutorial_data(Game& game, bool duck_off)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(kEventActive) && !m.at<uint8_t>(kClickFlag))
        return;
    game.tutorial_script.clear();
    game.tutorial_mouse.clear();
    m.at<uint8_t>(kEventActive) = 0;
    // Sound_StopOneShots: no sound
    m.at<char>(kQueue) = 0;
    m.at<uint8_t>(kNewSpiesOff) = 0;
    std::memset(m.ptr(kBuildingOff, 0x3c), 0, 0x3c);
    m.at<int32_t>(kOnlySpy) = -1;
    m.at<uint8_t>(kWaitBattle) = 0;
    mem_strcpy(m, kMainName, kTargetName);
    m.at<uint8_t>(kSplitOff) = 0;
    m.at<uint8_t>(kProductionOff) = 0;
    m.at<uint8_t>(kDemolishOff) = 0;
    m.at<uint8_t>(kClickFlag) = 0;
    m.at<uint8_t>(kExitOff) = 0;
    m.at<uint8_t>(kStarmapOff) = 0;
    m.at<uint8_t>(kColonyOff) = 0;
    m.at<uint8_t>(kShipSellOff) = 0;
    m.at<uint8_t>(kDemoMode) = 0;
    if (m.at<uint8_t>(kOverrunOff)) {
        m.at<int32_t>(kGrOverrun) = m.at<int32_t>(kSavedGr);
        m.at<uint8_t>(kOverrunOff) = 0;
        m.at<int32_t>(kSpOverrun) = m.at<int32_t>(kSavedSp);
        m.at<int32_t>(kAutoGround) = m.at<int32_t>(kSavedAutoGround);
        m.at<int32_t>(kAutoSpace) = m.at<int32_t>(kSavedAutoSpace);
    }
    if (duck_off)
        m.at<int32_t>(kDuck) = 0;
    m.at<int32_t>(kAIDisabled) = m.at<int32_t>(kSavedAI);
}

void tutorial_start_script(Game& game, const std::string& name, int chapter)
{
    auto& m = game.mem;
    clear_tutorial_data(game, true);
    mem_put(m, kScriptName, name + "/");
    m.at<int32_t>(kStartChapter) = chapter;
    const std::string path = "tutorial/main/script/" + name + ".tut";
    auto data = game.data.read(path);
    if (!data)
        throw std::runtime_error("Tutorial_StartScript: " + path + " not found");
    m.at<int32_t>(kEnd) = static_cast<int32_t>(data->size());
    game.tutorial_script = std::move(*data);
    game.tutorial_script.resize(game.tutorial_script.size() + 100, 0); // malloc(size + 100)
    m.at<uint8_t>(kEventActive) = 1;
    m.at<uint8_t>(kSmallOff) = 0;
    m.at<int32_t>(kPos) = 0;
    m.at<int32_t>(kTimeUnused) = 0;
    m.at<int32_t>(kWaitCounter) = 0;
    m.at<int32_t>(kElapsedUnused) = 0;
    m.at<uint8_t>(kRestart) = 0;
    m.at<int32_t>(kPulse) = 0;
    m.at<uint8_t>(kPulseRising) = 1;
    m.at<float>(kBoxX) = 398.0f;
    m.at<float>(kBoxY) = 220.0f;
    m.at<int32_t>(kTargetX) = 0x18e;
    m.at<int32_t>(kTargetY) = 0xdc;
    m.at<int32_t>(kQueueLen) = 0;
    m.at<int8_t>(kScrollPos) = 0;
    m.at<float>(kStepX) = 0.0f;
    m.at<float>(kStepY) = 0.0f;
    m.at<float>(kAccum) = 0.0f;
    m.at<float>(kStep) = 100.0f;
    m.at<float>(kSpeed) = 15.0f;
    m.at<int32_t>(kStartTime) = static_cast<int32_t>(game.wall_clock());
    m.at<int32_t>(kLastFrameTick) = -1;
    m.at<int32_t>(kFrame) = -1;
    m.at<int32_t>(kStartTick) = m.at<int32_t>(kTotalTick);
    m.at<uint8_t>(kCounter) = 0;
    m.at<uint8_t>(kActive) = 1;
    m.at<uint8_t>(kWaitAtlepes) = 0;
    m.at<uint8_t>(kWaitScreen) = 0;
    m.at<int32_t>(kWaitScreenId) = 0;
    m.at<uint8_t>(kClickFlag) = 0;
    m.at<uint8_t>(kSplitOff) = 0;
    m.at<uint8_t>(kProductionOff) = 0;
    m.at<uint8_t>(kStarmapOff) = 0;
    m.at<uint8_t>(kColonyOff) = 0;
    m.at<uint8_t>(kOpenMenu) = 1; // g_MainMenu_OpenTutorialMenu
    m.at<int32_t>(kWaitEvent) = 0;
    m.at<int32_t>(kSpeechIndex) = 0;
    m.at<int32_t>(kScriptPointer) = 0;
    m.at<uint8_t>(kShipSellOff) = 1;
    m.at<int32_t>(kWaitTimer) = 0;
    m.at<uint8_t>(kExitOff) = 0;
    m.at<uint8_t>(kLeftDown) = 0;
    m.at<uint8_t>(kRightDown) = 0;
    m.at<uint8_t>(kRawLeft) = 0;
    m.at<uint8_t>(kRawRight) = 0;
    m.at<uint8_t>(kAnyPressed) = 0;
    m.at<uint8_t>(kAnyReleased) = 0;
    m.at<uint8_t>(kWaitMouse) = 0;
    m.at<uint8_t>(kWaitText) = 0;
    m.at<uint8_t>(kNewSpiesOff) = 0;
    m.at<uint8_t>(kWaitBattle) = 0;
    m.at<uint8_t>(kOverrunOff) = 0;
    m.at<int32_t>(kSpeechSize) = 0;
    m.at<int32_t>(kSavedAI) = m.at<int32_t>(kAIDisabled);
    // g_Music_DuckTarget = ftol(g_Option_MusicVolume * 0.x): the music is not ported
    m.at<char>(kQueue) = 0;
    for (uint32_t b = 1; b < 0x3c; b++)
        m.at<uint8_t>(kBuildingOff + b) = 0;
    for (uint32_t a = kScroll; a < 0xbc85d4; a += 2) {
        m.at<uint8_t>(a) = ' ';
        m.at<uint8_t>(a + 1) = 1;
    }
}

void tutorial_update(Game& game)
{
    auto& m = game.mem;
    if (m.at<int32_t>(kView) == 0xd && !m.at<uint8_t>(kDemoMode))
        return;
    int32_t& pulse = m.at<int32_t>(kPulse);
    if (!m.at<uint8_t>(kPulseRising)) {
        if (--pulse < 0x1f) {
            m.at<uint8_t>(kPulseRising) = 1;
            pulse = 0x1e;
        }
    } else if (99 < ++pulse) {
        m.at<uint8_t>(kPulseRising) = 0;
        pulse = 100;
    }
    int32_t& wait = m.at<int32_t>(kWaitTicks);
    if (wait >= 1 && --wait == 0 && m.at<int32_t>(kWaitEvent) == 0x22) {
        m.at<int32_t>(kWaitEvent) = 0;
        if (m.at<uint8_t>(kClickFlag))
            end_wait(m);
        else if (!m.at<uint8_t>(kEventActive))
            return;
    } else if (!m.at<uint8_t>(kClickFlag) && !m.at<uint8_t>(kEventActive))
        return;
    // the box glides to its place, a step every sixth tick
    if (5 < ++m.at<int32_t>(kMoveTicks)) {
        m.at<int32_t>(kMoveTicks) = 0;
        const auto glide = [&](uint32_t box, uint32_t target, uint32_t step) {
            float& b = m.at<float>(box);
            const float t = static_cast<float>(m.at<int32_t>(target));
            if (b < t && (b = m.at<float>(step) + b, t < b))
                b = t;
            if (t < b && (b = b - m.at<float>(step), b < t))
                b = t;
        };
        glide(kBoxX, kTargetX, kStepX);
        glide(kBoxY, kTargetY, kStepY);
    }
    if (!m.at<uint8_t>(kEventActive)) {
        if (m.at<uint8_t>(kClickFlag))
            check_count_events(game);
        return;
    }
    if (m.at<uint8_t>(kDemoMode)) {
        if (m.at<int32_t>(kModelKind) == 1) {
            float& grow = m.at<float>(kBoomGrow);
            if (grow < 20.0f && (grow = static_cast<float>(static_cast<double>(grow) + 0.08), 20.0f <= grow)) {
                grow = 20.0f;
                m.at<int32_t>(kModelKind) = 3;
            }
            m.at<int32_t>(kBoxHold) = 0;
        } else if (m.at<int32_t>(kModelKind) == 2) {
            float& slide = m.at<float>(kBoxSlide);
            if (0.0f < slide && (slide = static_cast<float>(static_cast<double>(slide) - 0.2), slide <= 0.0f))
                slide = 0.0f;
        }
    }
    m.at<int32_t>(kElapsedUnused) = static_cast<int32_t>(game.wall_clock()) - m.at<int32_t>(kStartTime);
    m.at<uint8_t>(kWaitSound) = 0;
    // the script runs on until a wait holds it
    while (m.at<int32_t>(kPos) < m.at<int32_t>(kEnd)) {
        if (m.at<int32_t>(kTotalTick) - m.at<int32_t>(kStartTick) < m.at<int32_t>(kWaitCounter) || !m.at<uint8_t>(kEventActive))
            break;
        if (m.at<uint8_t>(kWaitMouse) && m.at<int32_t>(kFrame) < m.at<int32_t>(kFrameCount) && m.at<int32_t>(kFrame) != -1)
            break;
        m.at<uint8_t>(kWaitMouse) = 0;
        if (m.at<uint8_t>(kWaitAtlepes) && (m.at<uint8_t>(0x96e40c) || m.at<uint8_t>(0x990a61))) // g_UI_AnimInProgress, g_ViewSwitchPending
            break;
        m.at<uint8_t>(kWaitAtlepes) = 0;
        if (m.at<uint8_t>(kWaitScreen) && m.at<int32_t>(kView) != m.at<int32_t>(kWaitScreenId))
            break;
        m.at<uint8_t>(kWaitScreen) = 0;
        if (m.at<uint8_t>(kWaitText) && 0 < m.at<int32_t>(kQueueLen))
            break;
        m.at<uint8_t>(kWaitText) = 0;
        if (m.at<uint8_t>(kWaitBattle) || m.at<uint8_t>(kWaitSound))
            break;
        m.at<int32_t>(kElapsedUnused) = static_cast<int32_t>(game.wall_clock()) - m.at<int32_t>(kStartTime);
        Parser parser(game, m.at<int32_t>(kPos));
        const int step = parser.run();
        m.at<int32_t>(kPos) += step;
        if (m.at<uint8_t>(kRestart)) {
            m.at<uint8_t>(kRestart) = 0;
            m.at<int32_t>(kPos) = 0;
        }
    }
    // the typing: a character when the accumulator passes the step
    float& accum = m.at<float>(kAccum);
    accum = m.at<float>(kSpeed) + accum;
    if (m.at<float>(kStep) < accum) {
        accum = accum - m.at<float>(kStep);
        type_one(game);
        if (m.at<int8_t>(kScrollPos) == 0x28) {
            m.at<int8_t>(kScrollPos) = 0;
            scroll(m);
        }
    }
}

void tutorial_record_or_replay_input(Game& game)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(kRecording) && !m.at<uint8_t>(kEventActive))
        return;
    const int view = m.at<int32_t>(kView);
    if (view != 0xd && m.at<int32_t>(kLastFrameTick) != m.at<int32_t>(kTick)) {
        if (!m.at<uint8_t>(kRecording) || 49999 < m.at<int32_t>(kFrame)) {
            m.at<uint8_t>(kRawLeft) = 0;
            m.at<uint8_t>(kRawRight) = 0;
            m.at<uint8_t>(kRawAny) = 0;
        } else
            m.at<int32_t>(kFrame)++;
        if (m.at<uint8_t>(kEventActive) && m.at<int32_t>(kFrame) < m.at<int32_t>(kFrameCount) && m.at<int32_t>(kFrame) != -1)
            m.at<int32_t>(kFrame)++;
        m.at<int32_t>(kLastFrameTick) = m.at<int32_t>(kTick);
    }
    if (m.at<uint8_t>(kRecording))
        game.not_ported("Tutorial_RecordOrReplayInput: the tutorial's recorder");
    if (!m.at<uint8_t>(kEventActive) || view == 0xd)
        return;
    const int frame = m.at<int32_t>(kFrame);
    if (frame == m.at<int32_t>(kFrameCount) || frame == -1) {
        m.at<int32_t>(kLastMouseX) = 0x140;
        m.at<int32_t>(kLastMouseY) = 200;
        m.at<uint8_t>(kRightDown) = 0;
        m.at<uint8_t>(kLeftDown) = 0;
        m.at<uint8_t>(kAnyDown) = 0;
        m.at<int32_t>(kCursorShape) = -2;
        return;
    }
    const uint8_t* rec = game.tutorial_mouse.data() + static_cast<std::size_t>(frame) * 0x24;
    int32_t x, y;
    std::memcpy(&x, rec, 4);
    std::memcpy(&y, rec + 4, 4);
    m.at<uint8_t>(kRawAny) = rec[8];
    m.at<uint8_t>(kRawRight) = rec[10];
    m.at<uint8_t>(kRawLeft) = rec[9];
    if (rec[9]) {
        m.at<int32_t>(kLeftPressX) = m.at<int32_t>(kLastMouseX);
        m.at<int32_t>(kLeftPressY) = m.at<int32_t>(kLastMouseY);
    }
    if (rec[10]) {
        m.at<int32_t>(kRightPressX) = m.at<int32_t>(kLastMouseX);
        m.at<int32_t>(kRightPressY) = m.at<int32_t>(kLastMouseY);
    }
    m.at<uint8_t>(kAlt) = rec[0xb] & 1;
    m.at<uint8_t>(kShift) = rec[0xb] >> 1 & 1;
    m.at<uint8_t>(kCtrl) = rec[0xb] >> 2 & 1;
    m.at<int32_t>(kMouseX) = x;
    m.at<int32_t>(kMouseY) = y;
    if (m.at<uint8_t>(kOffsetMode)) {
        m.at<int32_t>(kMouseX) = x - 100;
        m.at<int32_t>(kMouseY) = y - 100;
    }
    // SetCursorPos(x, y): the port leaves the system's cursor alone
}

bool tutorial_pop_key_event(Game& game)
{
    auto& m = game.mem;
    const int frame = m.at<int32_t>(kFrame);
    if (frame == -1 || game.tutorial_mouse.empty())
        return false;
    uint8_t* rec = game.tutorial_mouse.data() + static_cast<std::size_t>(frame) * 0x24;
    if (!rec[0x20])
        return false;
    for (int i = 0; i < 4; i++) {
        int32_t code;
        std::memcpy(&code, rec + 0x10 + i * 4, 4);
        if (code != 0) {
            m.at<uint8_t>(kKeyType) = rec[0xc + i];
            m.at<int32_t>(kKeyCode) = code;
            std::memset(rec + 0x10 + i * 4, 0, 4);
            return true;
        }
    }
    return false;
}

} // namespace ig2
