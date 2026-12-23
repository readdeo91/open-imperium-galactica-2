// The main menu (view 15). See main_menu.h.
#include "core/tutorial.h"
#include "ui/main_menu.h"

#include "core/endgame.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/scenario.h"
#include "core/session.h"
#include "core/x87vec.h"
#include "core/archive.h"
#include "core/text.h"
#include "ui/assets.h"
#include "ui/uibox.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/text.h"
#include "ui/textedit.h"
#include "ui/options.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <ctime>

namespace ig2::ui {

namespace {

// the program's views and switches
constexpr uint32_t kView = 0x99c008, kSetUp = 0x96e328, kUIAnim = 0x96e40c, kPending = 0x990a61;
constexpr uint32_t kInitialView = 0x710650;   // g_Startup_InitialViewMode
constexpr uint32_t kOptionsReturn = 0x990b04; // g_OptionsUI_ReturnView
constexpr uint32_t kMQC = 0x96f28c;           // g_Multiplayer_MessageQueueCount
constexpr uint32_t kDemo = 0x99c68e, kDebug = 0x99c68c;
constexpr uint32_t kHoverID = 0x993e68, kHover = 0x990394;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78, kAnyPressed = 0xa03b3b, kLeftDown = 0xa03b6a;
constexpr uint32_t kCursorShape = 0xa08920, kInMouseLoop = 0xa03b74;
constexpr uint32_t kScreenW = 0x830794, kScreenH = 0x830790;
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10;
constexpr uint32_t kLastRender = 0x99c554, kCurRender = 0x99c558, kTickCount = 0x99c550;
constexpr uint32_t kPaused = 0x999f58; // g_IsGameSimulationPaused
// the text edit (g_TextEdit_*)
constexpr uint32_t kEditActive = 0x96e31c, kEditField = 0x99658c, kEditBuffer = 0x996964, kEditCursor = 0x993a18,
                   kEditMaxLen = 0x990064, kEditX = 0x992ce0, kEditY = 0x992ce4, kEditFont = 0x993e64,
                   kEditColour = 0x990c18, kEditReplace = 0x9828ec;
constexpr uint32_t kPlayerName = 0x6de420; // g_PlayerName
constexpr uint32_t kScoreName = 0x6de484;  // g_HighScore_EnteredName ("Player")

// the menu's state (g_MainMenu_*)
constexpr uint32_t kClock = 0x9b6e04, kSceneFade = 0x9d135c, kSceneFadeStep = 0x6de580, kSceneDrawn = 0x9a331c;
constexpr uint32_t kZoom = 0x9d367c, kZoomTarget = 0x9d1978, kIdleTicks = 0x9d19e0;
constexpr uint32_t kLastMouseX = 0x9d34c4, kLastMouseY = 0x9d34c0;
constexpr uint32_t kLeaving = 0x9a331d, kLeaveCountdown = 0x9a3400;
constexpr uint32_t kTopLevel = 0x9d19b0, kSingleMenu = 0x9d2265, kMultiMenu = 0x9d0eac, kTutorialMenu = 0x9a3408;
constexpr uint32_t kOpenTutorialMenu = 0xbca340, kCampaignScreen = 0x9d3438, kCampaignClosing = 0x9d3598;
constexpr uint32_t kScenarioPanel = 0x9a30f0, kPanelAnim = 0x9a326c, kPanelClosing = 0x9a34f8;
constexpr uint32_t kPicFade = 0x9b6d78, kPicFadeTarget = 0x9d3684, kShownScenario = 0x9b6e00,
                   kSelectedScenario = 0x9a32b4;
constexpr uint32_t kDebugQuickJoin = 0x9a32b0, kStartTutorial = 0x9d1974, kTutorialNumber = 0x9d34b4,
                   kStartScenario = 0x9d34bc;
constexpr uint32_t kJoinPanel = 0x9d1374, kEditingPlayerName = 0x9d2fd0, kEditingScoreName = 0x9d2264,
                   kNetErrorShown = 0x9d36b8, kEditingIRC = 0x9d22f4;
constexpr uint32_t kRingItems = 0x9d2300, kRingItemCount = 0x9d19d0, kHoverItem = 0x9d35ec;
constexpr uint32_t kHoverRace = 0x9a3478, kOpenFrame = 0x9a34fc, kCampaignOpened = 0x9d36b1, kEmblemAnim = 0x9d34b0,
                   kEmblemAnimTarget = 0x9a34a0, kEmblemCircleAngle = 0x9d0ebc, kCampaignRace = 0x9d13a4,
                   kRaceChosen = 0x9d3439, kBackToRaces = 0x9d1358, kCampaignStarting = 0x9d36b0,
                   kDifficultyChoice = 0x9d197c;
constexpr uint32_t kIntroText = 0x9d1a88, kIntroCursor = 0x9d1370, kIntroQueue = 0x9d0ec0, kIntroQueueLen = 0x9d3680,
                   kEmpireInfoText = 0x9d2418;
constexpr uint32_t kShowFlags = 0x6de4f0, kShowMeteors = 0x6de4f1;
constexpr uint32_t kMeteorX = 0x9a34c8, kMeteorSpin = 0x9a3418, kMeteorSpeed = 0x9d3670, kMeteorSoundPlayed = 0x9d3430,
                   kMeteorFarZ = 0x6de4e8, kMeteorFadedInZ = 0x6de4ec, kMeteorRespawnTicks = 0x9a3474,
                   kRespawnNow = 0x9d3784;
constexpr uint32_t kFlagX = 0x9d33b0, kFlagStart = 0x9d34c8, kFlagEnd = 0x9d35f0, kFlagStep = 0x9b6d80,
                   kFlagFadeIn = 0x9d1984, kFlagSoundPlayed = 0x9d1350, kFlagBank = 0x9a34a4, kFlagRolls = 0x9d3690,
                   kFlagSpins = 0x9d1a7c, kFlagRestartTicks = 0x9d36b4;
constexpr uint32_t kCameraSpriteSets = 0x9d3788;
constexpr uint32_t kMPConnectFade = 0x9d1980, kMPLobbyFade = 0x9d34b8; // g_MPConnectUI_ / g_MPLobbyUI_OpenFade
constexpr uint32_t kPanels = 0x9d13a8; // g_MainMenuUI_Panels
constexpr uint32_t kListCount = 0xa9d4f8, kListBuilt = 0xa9d4cc; // g_ScenarioList_Count, _Built
constexpr uint32_t kScroll = 0x9d0eb8, kShowScores = 0x9a34c4;  // g_MainMenu_ScenarioScroll, _ShowScores
constexpr uint32_t kSkRace = 0x9d34a0, kSkPlayers = 0x9d3434, kSkDifficulty = 0x9d0ea8, kSkPlanets = 0x9d1a78,
                   kSkTech = 0x9a3318, kSkMoney = 0x9d0eb4, kSkPopulation = 0x9d0eb0; // g_Skirmish_*
constexpr uint32_t kSkMoneyValues = 0x6ddd60, kSkPlanetCounts = 0x6ddd78; // {10000 .. 500000}, {20 .. 99}
constexpr uint32_t kHoverLocked = 0xa03b6c, kBox2Snap = 0x934de8, kIntensity = 0x6ca1f0, kLanguage = 0x6d2c60;
constexpr uint32_t kDifficultyNames = 0x9a3370, kTechNames = 0x9d2284, kPopulationNames = 0x9a3320; // 20 bytes each
constexpr uint32_t kUIImageName = 0x6ca208; // g_UIImage_FileName, 0x118 bytes an image

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the sprite sets (record, points, number of points): MainMenu_BuildScene
struct SpriteSet {
    uint32_t rec, pts;
    int n;
};
constexpr SpriteSet kSets[10] = {
    {0x9b6e08, 0x9b6e40, 350}, {0x9bd630, 0x9bd668, 350}, {0x9c3e58, 0x9c3e90, 350}, {0x9ca680, 0x9ca6b8, 150},
    {0x9d2fd8, 0x9d3010, 1},   {0x9d3064, 0x9d309c, 1},   {0x9d30f0, 0x9d3128, 1},   {0x9a3500, 0x9a3538, 350},
    {0x9a9d28, 0x9a9d60, 175}, {0x9b0550, 0x9b0588, 175},
};

const char* const kTopFiles[6] = {"_credits.bmp", "_exitus!.bmp", "_loadgam.bmp", "_multipl.bmp", "_singlep.bmp", "_tutoria.bmp"};
const char* const kSingleFiles[3] = {"__camp.bmp", "__scenar.bmp", "__back.bmp"};
const char* const kMultiFiles[4] = {"___irc.bmp", "___local.bmp", "___inet.bmp", "__back.bmp"};
const char* const kDifficultyFiles[3] = {"fokozatok/easy.bmp", "fokozatok/hard.bmp", "fokozatok/normal.bmp"};
const char* const kTutorialFiles[6] = {"tutorial/part1.bmp", "tutorial/part2.bmp", "tutorial/part3.bmp",
                                       "tutorial/part4.bmp", "tutorial/part5.bmp", "__back.bmp"};

// CreateViewMatrix (0x404c60)(direction, roll, out): the rotation that looks along d
// with the roll; as Scene::draw_sprite_sets has it
void create_view_matrix(const float d[3], float roll, float out[9])
{
    const float cr = std::cos(roll), sr = std::sin(roll);
    float a[3] = {-cr * d[2], sr * d[2], cr * d[0] - sr * d[1]};
    float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (l != 0.0f)
        for (float& v : a)
            v /= l;
    float b[3] = {a[2] * d[1] - a[1] * d[2], a[0] * d[2] - a[2] * d[0], a[1] * d[0] - a[0] * d[1]};
    l = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (l != 0.0f)
        for (float& v : b)
            v /= l;
    const float m[9] = {-d[0], -b[0], -a[0], -d[1], -b[1], -a[1], -d[2], -b[2], -a[2]};
    std::memcpy(out, m, sizeof m);
}

} // namespace

// ---- the scene ----

void MainMenu::fill_box_cloud(uint32_t pts, int n, float r, float g, float b, int alpha, float x0, float y0, float z0,
                              float step)
{
    // MainMenu_FillBoxCloud (0x4c50b0): points on a 100-step grid from (x0, y0, z0),
    // size 1, grey-ish colours; seeded from the time, then again with 400
    Memory& m = game_.mem;
    auto& crt = game_.crt;
    crt.srand(static_cast<uint32_t>(std::time(nullptr)));
    crt.srand(400);
    for (int i = 0; i < n; i++) {
        const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
        m.at<float>(p) = static_cast<float>(crt.rand() % 100) * step + x0;
        m.at<float>(p + 4) = static_cast<float>(crt.rand() % 100) * step + y0;
        m.at<float>(p + 8) = static_cast<float>(crt.rand() % 100) * step + z0;
        m.at<float>(p + 0x14) = 1.0f;
        const uint32_t cr = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * r));
        const uint32_t cg = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * g));
        const uint32_t cb = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * b));
        m.at<uint32_t>(p + 0xc) = ((cr | static_cast<uint32_t>(alpha) << 8) << 8 | cg) << 8 | cb;
    }
}

void MainMenu::fill_spiral_cloud(uint32_t pts, int n, float r, float g, float b, int alpha, float x0, float y0,
                                 float z0, float scale)
{
    // MainMenu_FillSpiralCloud (0x4c53e0): a point on one of two crossing bars (rand's
    // low bit, with MSVC's sign test), turned by an angle that grows with its distance
    // from the middle (the spiral), thinner away from it; size 25..39
    Memory& m = game_.mem;
    auto& crt = game_.crt;
    for (int i = 0; i < n; i++) {
        const uint32_t p = pts + static_cast<uint32_t>(i) * 0x4c;
        const int k = crt.rand() & static_cast<int>(0x80000001u);
        const bool even = k >= 0 ? k == 0 : ((static_cast<uint32_t>(k) - 1) | 0xfffffffeu) == 0xffffffffu;
        const float kx = even ? 1.0f : 0.0f, ky = even ? 0.0f : 1.0f;
        const int thick = crt.rand();
        int r1 = crt.rand(), r2 = crt.rand();
        const float a = (static_cast<float>(r1 % 600 - 300) * kx + static_cast<float>(r2 % 50)) - 25.0f;
        r1 = crt.rand();
        r2 = crt.rand();
        const float c = (static_cast<float>(r1 % 600 - 300) * ky + static_cast<float>(r2 % 50)) - 25.0f;
        const double d = static_cast<double>(a * a + c * c);
        const float dist = static_cast<float>(std::sqrt(d) / 100.0);
        const double rel = std::sqrt(d) / std::sqrt(180000.0);
        const float x = static_cast<float>(((1.0 - rel) + 0.3) * static_cast<float>(thick % 30 - 15));
        const int span = ftol(dist * 100.0f);
        const int j = span < 1 ? 0 : crt.rand() % span;
        const float ang = static_cast<float>((static_cast<double>(j) / 100.0 - dist / 2.0f) / 2.5 + dist);
        const double ca = std::cos(static_cast<double>(ang)), sa = std::sin(static_cast<double>(ang));
        const float y = static_cast<float>(ca * a - sa * c);
        const float z = static_cast<float>(sa * a + ca * c);
        m.at<float>(p) = x * scale + x0;
        m.at<float>(p + 4) = y * scale + y0;
        m.at<float>(p + 8) = z * scale + z0;
        m.at<float>(p + 0x14) = static_cast<float>(crt.rand() % 15 + 25);
        const uint32_t cr = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 20 + 235) * r));
        const uint32_t cg = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 20 + 235) * g));
        const uint32_t cb = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 20 + 235) * b));
        m.at<uint32_t>(p + 0xc) = ((cr | static_cast<uint32_t>(alpha) << 8) << 8 | cg) << 8 | cb;
    }
}

void MainMenu::start_flag_flight(int i)
{
    // MainMenu_StartFlagFlight (0x4c4c70): shown one time in six; from a random place
    // far ahead to 3000 behind the camera, at 2.0..6.9 / 8000 of the way a tick
    Memory& m = game_.mem;
    auto& crt = game_.crt;
    const uint32_t i16 = static_cast<uint32_t>(i) * 0x10;
    Scene::set_hidden(flags_[i], crt.rand() % 6 != 0);
    float e[9], t[9];
    rotation_from_euler(scene_.angles[0], scene_.angles[1], scene_.angles[2], e);
    x87::transpose(e, t);
    const float* o = scene_.offset;
    m.at<float>(kFlagBank + static_cast<uint32_t>(i) * 4) = 0.0f;
    const float cx = o[0] * t[0] + o[1] * t[1] + o[2] * t[2] + scene_.pivot[0];
    const float cy = o[0] * t[3] + o[1] * t[4] + o[2] * t[5] + scene_.pivot[1];
    const float cz = o[0] * t[6] + o[1] * t[7] + o[2] * t[8] + scene_.pivot[2];
    float* start = &m.at<float>(kFlagStart + i16);
    float* end = &m.at<float>(kFlagEnd + i16);
    float* pos = &m.at<float>(kFlagX + i16);
    float* step = &m.at<float>(kFlagStep + i16);
    start[0] = static_cast<float>(crt.rand() % 3000 - 1000);
    start[1] = static_cast<float>(crt.rand() % 3000 - 1500);
    start[2] = static_cast<float>(crt.rand() % 2000 - 9000);
    end[0] = cx;
    end[1] = cy;
    end[2] = cz + 3000.0f;
    pos[0] = start[0];
    pos[1] = start[1];
    pos[2] = start[2];
    m.at<float>(kFlagFadeIn + static_cast<uint32_t>(i) * 4) = 1.0f;
    const float f = static_cast<float>(crt.rand() % 50) / 10.0f + 2.0f;
    m.at<uint8_t>(kFlagSoundPlayed + static_cast<uint32_t>(i)) = 0;
    for (int k = 0; k < 3; k++)
        step[k] = ((end[k] - start[k]) * f) / 8000.0f;
}

void MainMenu::create_ring_items()
{
    // MainMenu_CreateRingItems (0x4c5740): ten korke1 rings (0.7) with their szrke0..9
    // labels (0.3) in view space, see-through 0.3, unlit
    Memory& m = game_.mem;
    Model* world = scene_.world_model();
    for (int i = 0; i < 10; i++) {
        const uint32_t rec = kRingItems + static_cast<uint32_t>(i) * 0x1c;
        const float x = m.at<float>(rec + 0x10), y = m.at<float>(rec + 0x14), z = m.at<float>(rec + 0x18);
        const auto setup = [&](Handle h) {
            Scene::set_position(h, x, y, z);
            Scene::set_world(h, false);
            Scene::set_transparency(h, 0.3f);
            Scene::force_off(h, 8);
            Scene::force_off(h, 4);
            Scene::force_off(h, 2);
            Scene::force_on(h, 0x20);
            Scene::set_lit(h, false);
        };
        rings_[i] = scene_.create_scaled(scene_.load_model("korke1.xvb"), world, 0.7f);
        setup(rings_[i]);
        std::string label = "szrke0.xvb";
        label[5] = static_cast<char>('0' + i);
        labels_[i] = scene_.create_scaled(scene_.load_model(label), world, 0.3f);
        setup(labels_[i]);
    }
}

void MainMenu::build_scene()
{
    // MainMenu_BuildScene (0x4c5980)
    Memory& m = game_.mem;
    auto& crt = game_.crt;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const double clk = F(kClock);
    scene_.offset[0] = static_cast<float>((std::cos(clk / 50.0) + 1.0) * 100.0);
    scene_.offset[1] = static_cast<float>(std::sin(clk / 82.0) * 200.0);
    scene_.offset[2] = static_cast<float>(std::sin(clk / 165.0 + 1.57075) * 1000.0 + 1500.0);
    F(kMPConnectFade) = 1.0f; // g_MPConnectUI_OpenFade
    scene_.angles[0] = static_cast<float>(std::cos(clk / 150.0 + 3.1415) / 3.0 + 0.2);
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : overlay_)
        h = {};
    panels_object_ = texts_object_ = net_error_object_ = {};
    background_ = {};
    assets_.texture_folder = "textures\\design\\screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    assets_.texture_folder = "textures\\main\\";
    assets_.vector_folder = "vector\\main\\";
    Model* world = scene_.world_model();
    const auto loading = [&](const char* name) {
        Handle h = scene_.create_scaled(scene_.load_model(name), world, 0.21f);
        Scene::set_position(h, 0, 0, -900.0f);
        Scene::set_world(h, false);
        Scene::force_off(h, 2);
        Scene::force_off(h, 4);
        Scene::force_off(h, 8);
        Scene::force_on(h, 0x200);
        Scene::set_lit(h, false);
        Scene::set_rotation(h, 0, 0, 0);
        Scene::set_hidden(h, true);
        return h;
    };
    loadi1_ = loading("loadi1.xvb");
    loadi2_ = loading("loadi2.xvb");
    for (int i = 0; i < 3; i++)
        load_textures_[i] = assets_.load_texture("load" + std::to_string(i + 1) + ".bmp");
    I(kLastMouseX) = I(kMouseX);
    I(kLastMouseY) = I(kMouseY);
    galaxy_ = scene_.create_scaled(scene_.load_model("galaxy.xvb"), world, 0.6f);
    Scene::set_transparency(galaxy_, 0.5f);
    Scene::force_off(galaxy_, 8);
    Scene::force_off(galaxy_, 4);
    Scene::force_on(galaxy_, 0x20);
    Scene::set_lit(galaxy_, false);

    // the sprite sets: each an empty object carrying its one set record, size 100
    const auto set = [&](int k, const char* texture) {
        const SpriteSet& s = kSets[k];
        sprites_[k] = scene_.create_empty(world);
        sprites_[k]->sprite_sets = s.rec; // SetObjectProperties(object, set, 1)
        sprites_[k]->sprite_set_count = 1;
        m.at<uint32_t>(s.rec) = s.pts;
        m.at<int32_t>(s.rec + 0x10) = s.n;
        m.at<uint8_t>(s.rec + 0xc) = 0;
        m.at<uint32_t>(s.rec + 4) = texture ? scene_.texture_id(assets_.load_texture(texture)) : 0;
        m.at<float>(s.rec + 0x14) = 100.0f;
    };
    set(0, "n2.bmp");
    fill_spiral_cloud(kSets[0].pts, 350, 0.1f, 0.1f, 0.1f, 200, 0, 0, 0, 1.4f);
    set(1, "felho2.bmp");
    fill_spiral_cloud(kSets[1].pts, 350, 1.0f, 1.0f, 1.0f, 100, 0, 0, 0, 2.0f);
    set(2, "n2.bmp");
    fill_spiral_cloud(kSets[2].pts, 350, 0.5f, 0.7f, 1.0f, 200, 0, 0, 0, 3.0f);
    set(3, "n2.bmp");
    fill_spiral_cloud(kSets[3].pts, 150, 0.5f, 0.7f, 1.0f, 200, 0, 0, 0, 0.8f);
    const auto one = [&](int k, const char* texture, float x, float y, float z, float size, uint32_t colour) {
        set(k, texture);
        const uint32_t p = kSets[k].pts;
        F(p) = x;
        F(p + 4) = y;
        F(p + 8) = z;
        F(p + 0x14) = size;
        m.at<uint32_t>(p + 0xc) = colour;
    };
    one(4, "texcsor.bmp", -400.0f, -400.0f, -100.0f, 1350.0f, 0x64ffffff);
    one(5, "galaxy_1.bmp", -500.0f, 1500.0f, -3000.0f, 300.0f, 0x8cffffff);
    one(6, "galaxy_1.bmp", -900.0f, 1900.0f, -3000.0f, 200.0f, 0x8cffffff);
    I(kCameraSpriteSets) = 2;
    set(7, nullptr);
    fill_box_cloud(kSets[7].pts, 350, 0.5f, 0.5f, 0.5f, 0, -1000.0f, -800.0f, -1800.0f, 30.0f);
    const auto grid = [&](int k) {
        crt.srand(400);
        for (int i = 0; i < kSets[k].n; i++) {
            const uint32_t p = kSets[k].pts + static_cast<uint32_t>(i) * 0x4c;
            F(p) = static_cast<float>(crt.rand() % 150) * 30.0f - 1000.0f;
            F(p + 4) = static_cast<float>(crt.rand() % 150) * 30.0f - 800.0f;
            F(p + 8) = static_cast<float>(crt.rand() % 150) * 30.0f - 1800.0f;
            F(p + 0x14) = static_cast<float>(crt.rand() % 30 + 30);
            m.at<uint32_t>(p + 0xc) = 0x32787878; // 1.4462891e-08 as written
        }
    };
    set(8, "torpedo.bmp");
    grid(8);
    set(9, "n2.bmp");
    grid(9);

    // the meteors: smaller and slower spin for the later ones, far ahead
    std::shared_ptr<Model> meteor = scene_.load_model("meteor.xvb");
    for (int i = 0; i < 3; i++) {
        const uint32_t i16 = static_cast<uint32_t>(i) * 0x10;
        float s = ((3.0f / (static_cast<float>(i) + 0.5f)) / 3.0f) * 1.5f;
        if (s <= 0.0f)
            s = 0.1f;
        meteors_[i] = scene_.create_scaled(meteor, world, (static_cast<float>(crt.rand() % 3) / 10.0f + 0.5f) * s);
        Scene::set_world(meteors_[i], false);
        F(kMeteorX + i16) = static_cast<float>(crt.rand() % 5000 - 5000);
        F(kMeteorX + i16 + 4) = static_cast<float>(crt.rand() % 5000 - 5000);
        const int n = ftol(-F(kMeteorFarZ));
        F(kMeteorX + i16 + 8) = static_cast<float>(-(n < 1 ? 0 : crt.rand() % n));
        F(kMeteorSpin + i16) = (static_cast<float>(crt.rand() % 10) / 55.0f) / s;
        F(kMeteorSpin + i16 + 4) = (static_cast<float>(crt.rand() % 10) / 55.0f) / s;
        const int rz = crt.rand();
        B(kMeteorSoundPlayed + static_cast<uint32_t>(i)) = 0;
        F(kMeteorSpeed + static_cast<uint32_t>(i) * 4) = 25.0f;
        F(kMeteorSpin + i16 + 8) = (static_cast<float>(rz % 10) / 55.0f) / s;
    }

    // the eight races' flags, each with its light
    assets_.texture_folder = "textures\\spacewar\\";
    assets_.vector_folder = "vector\\spacewar\\";
    for (int i = 0; i < 8; i++) {
        std::string name = "flag50.xvb";
        name[4] = static_cast<char>('0' + i + 1);
        m.at<float>(kFlagBank + static_cast<uint32_t>(i) * 4) = 0.0f;
        flags_[i] = scene_.create_scaled(scene_.load_model(name), world, 0.5f);
        Scene::set_world(flags_[i], false);
        start_flag_flight(i);
        B(kFlagRolls + static_cast<uint32_t>(i)) = i + 1 == 3 ? 1 : 0;
        B(kFlagSpins + static_cast<uint32_t>(i)) = i + 1 == 2 ? 1 : 0;
        const float dir[3] = {-1000.0f, 0.0f, 2000.0f};
        flag_lights_[i] = Scene::add_light(flags_[i], 1, 0x323238, dir); // g_MainMenu_FlagLight
    }

    assets_.texture_folder = "textures\\main\\";
    assets_.vector_folder = "vector\\main\\";
    F(kZoom) = 10.0f;
    F(kZoomTarget) = 1.0f;
    build_campaign_screen();
    I(kHoverRace) = -1;
    F(kOpenFrame) = 0.0f;
    B(kCampaignOpened) = 0;
    F(kEmblemAnim) = 0.0f;
    F(kEmblemAnimTarget) = 100.0f;
    F(kEmblemCircleAngle) = 2.5f;
    I(kCampaignRace) = -1;
    B(kRaceChosen) = 0;
    B(kBackToRaces) = 0;
    B(kCampaignStarting) = 0;
    Scene::set_hidden(background_, false);
    for (int i = 3; i < 9; i++)
        Scene::set_hidden(Scene::sub_object(background_, i), false);
    I(kDifficultyChoice) = 0;
    reset_emblems();
    create_ring_items();
    const auto textures = [&](const char* const* files, int n, TextureRecord** out) {
        for (int i = 0; i < n; i++)
            out[i] = assets_.load_texture(files[i]);
    };
    assets_.texture_folder = "textures\\main\\eng\\unselected\\";
    textures(kTopFiles, 6, top_);
    textures(kSingleFiles, 3, single_);
    textures(kMultiFiles, 4, multi_);
    textures(kDifficultyFiles, 3, difficulty_);
    textures(kTutorialFiles, 6, tutorial_);
    assets_.texture_folder = "textures\\main\\eng\\selected\\";
    textures(kTopFiles, 6, top_sel_);
    textures(kSingleFiles, 3, single_sel_);
    textures(kMultiFiles, 4, multi_sel_);
    textures(kDifficultyFiles, 3, difficulty_sel_);
    textures(kTutorialFiles, 6, tutorial_sel_);
    assets_.texture_folder = "textures\\main\\";
    assets_.vector_folder = "vector\\main\\";
    // the lobby's eight korke rings (hidden here; ring 0's callback draws the lobby's
    // players in view 0xe: not ported)
    for (int i = 0; i < 8; i++) {
        korke_[i] = scene_.create_scaled(scene_.load_model("korke1.xvb"), world, 0.027f);
        Scene::set_world(korke_[i], false);
        if (i < 4)
            Scene::set_position(korke_[i], -220.0f, static_cast<float>(i * 94 - 150), -500.0f);
        else
            Scene::set_position(korke_[i], 225.0f, static_cast<float>(i * 94 - 526), -500.0f);
        Scene::force_on(korke_[i], 8);
        Scene::set_hidden(korke_[i], true);
    }
    // g_UnusedVec (30, 25, -210)
    scene_.near_z = 0.05f;
    scene_.lod_threshold = 3600.0f;
    I(kVpLeft) = 0;
    I(kVpRight) = (I(kScreenW) * 0x27f - 0x27f) / 0x27f;
    I(kVpTop) = 0;
    I(kVpBottom) = (I(kScreenH) * 0x1df - 0x1df) / 0x1df;
    I(kVpWidth) = I(kVpRight) + 1;
    I(kVpHeight) = I(kVpBottom) + 1;
    scene_.angles[0] = scene_.angles[1] = scene_.angles[2] = 0.0f;
    scene_.half_w = (static_cast<float>(I(kScreenW) - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(I(kScreenH) - 1) * 240.0f) / 479.0f;
    const float d1[3] = {200.0f, -1000.0f, 500.0f}, d2[3] = {0.0f, 1400.0f, 500.0f};
    light1_ = Scene::add_light(scene_.world_object(), 1, 0xc86464, d1); // g_MainMenu_Light
    light2_ = Scene::add_light(scene_.world_object(), 1, 0x829cff, d2); // g_MainMenu_Light2
    I(kRingItemCount) = 6;
    assets_.texture_folder = "textures\\";
    assets_.vector_folder = "vector\\";
    built_ = true;
}

void MainMenu::remove_objects()
{
    // UI_CleanupGlobalObjects1 / 2 and the menu's own overlay objects
    for (Handle& h : overlay_)
        if (h.model)
            Scene::unregister(h);
    for (Handle* h : {&panels_object_, &texts_object_, &net_error_object_})
        if (h->model)
            Scene::unregister(*h);
    overlays_ = false;
}

// ---- the scenario list ----

void MainMenu::free_scenario_list()
{
    // ScenarioList_Free (0x52c198): only a built list
    Memory& m = game_.mem;
    if (m.at<int32_t>(kListBuilt) == 0)
        return;
    m.at<int32_t>(kListBuilt) = 0;
    scenarios_.clear();
    m.at<int32_t>(kListCount) = 0;
}

void MainMenu::build_scenario_list()
{
    // ScenarioList_Build (0x52be4c): once until freed. Every archive entry tagged
    // "scenario" whose name holds ".dsc" past its first character (the language
    // folder's archive first: its file wins), then the Skirmish entry at the top
    // (titled from text 19/5/1 unless the language is the fourth, Hungarian, where
    // it keeps "Skirmish"). The original's list has room for 1000.
    Memory& m = game_.mem;
    if (m.at<int32_t>(kListBuilt) != 0)
        return;
    m.at<int32_t>(kListBuilt) = 1;
    scenarios_.clear();
    m.at<int32_t>(kListCount) = 0;
    for (const std::string& n : game_.data.enum_names("scenario")) {
        const auto pos = n.find(".dsc");
        if (pos != std::string::npos && 0 < pos)
            add_scenario_file("scenario\\" + n);
    }
    Scenario sk;
    sk.skirmish = 1;
    sk.title = "Skirmish";
    if (m.at<int32_t>(kLanguage) != 4)
        sk.title = game_.text.get(0x13, 5, 1);
    sk.picture = "..\\scenario\\pic\\spwar\\c30068.bmp";
    scenarios_.insert(scenarios_.begin(), sk);
    m.at<int32_t>(kListCount) = static_cast<int32_t>(scenarios_.size());
}

void MainMenu::add_scenario_file(const std::string& path)
{
    // ScenarioList_AddFile (0x52b5ff)(path): the .scn file beside the .dsc, the name
    // (the file's name without folder or extension; a name already listed is
    // dropped), the high scores, then the .dsc's lines "key value" (';' a comment):
    // title, pic (under ..\scenario\), desc (ten at most), difficulty, race. The entry
    // goes in by difficulty, then title (strcmp).
    Scenario e;
    const auto dot = path.find('.');
    e.file = path.substr(0, dot) + ".scn";
    e.name = path.substr(0, dot);
    for (auto s = e.name.find('\\'); s != std::string::npos; s = e.name.find('\\'))
        e.name = e.name.substr(s + 1);
    for (const Scenario& o : scenarios_)
        if (strcasecmp(e.name.c_str(), o.name.c_str()) == 0)
            return;
    {
        HighScores h; // Scenario_LoadHighScores
        load_high_scores(game_, e.name, h);
        for (int k = 0; k < 10; k++) {
            e.scores[k] = h.scores[k];
            e.score_names[k] = h.names[k];
        }
    }
    int desc = 0;
    if (auto bytes = game_.data.read(path))
        for (const std::string& line : split_text_lines(*bytes)) {
            const auto sp = line.find(' ');
            if (sp == std::string::npos || line[0] == ';')
                continue;
            const std::string key = line.substr(0, sp), value = line.substr(sp + 1);
            if (strcasecmp(key.c_str(), "title") == 0)
                e.title = value;
            else if (strcasecmp(key.c_str(), "pic") == 0)
                e.picture = "..\\scenario\\" + value;
            else if (strcasecmp(key.c_str(), "desc") == 0) {
                if (desc < 10) // GameAssert "desc_mut<10"
                    e.desc[desc++] = value;
            } else if (strcasecmp(key.c_str(), "difficulty") == 0)
                e.difficulty = std::atoi(value.c_str());
            else if (strcasecmp(key.c_str(), "race") == 0)
                e.race = std::atoi(value.c_str());
        }
    std::size_t i = 0;
    while (i < scenarios_.size() &&
           (scenarios_[i].difficulty < e.difficulty ||
            (e.difficulty == scenarios_[i].difficulty && std::strcmp(e.title.c_str(), scenarios_[i].title.c_str()) > 0)))
        i++;
    scenarios_.insert(scenarios_.begin() + static_cast<std::ptrdiff_t>(i), std::move(e));
    game_.mem.at<int32_t>(kListCount) = static_cast<int32_t>(scenarios_.size());
}

void MainMenu::set_scenario_picture(int i)
{
    // UIImage_SetName(0x3e, the entry's picture), UIImage_Unload, UIImage_Load (the
    // port loads on first use)
    char* entry = reinterpret_cast<char*>(game_.mem.ptr(kUIImageName + 0x3eu * 0x118, 0x100));
    std::strncpy(entry, scenarios_[static_cast<std::size_t>(i)].picture.c_str(), 0xff);
    assets_.unload_ui_image(0x3e);
}

void MainMenu::skirmish_defaults(int i)
{
    // the Skirmish entry picked: its race, three computer empires, the rest the middle
    Memory& m = game_.mem;
    m.at<int32_t>(kSkRace) = scenarios_[static_cast<std::size_t>(i)].race;
    m.at<int32_t>(kSkPlayers) = 3;
    m.at<int32_t>(kSkDifficulty) = 2;
    m.at<int32_t>(kSkPlanets) = 2;
    m.at<int32_t>(kSkTech) = 2;
    m.at<int32_t>(kSkMoney) = 2;
    m.at<int32_t>(kSkPopulation) = 2;
}

void MainMenu::open_scenario_list(const std::string& name)
{
    // MainMenu_OpenScenarioList (0x4ca530)(name): the panel opens on the first entry,
    // or (a high score's scenario) on the named one with its scores. The race faces
    // are UI images 0x41..0x48.
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    B(kScenarioPanel) = 1;
    for (int id = 0x41; id < 0x49; id++) {
        char* entry = reinterpret_cast<char*>(m.ptr(kUIImageName + static_cast<uint32_t>(id) * 0x118, 0x100));
        std::snprintf(entry, 0x100, "../textures/main/fejek3/%dA.bmp", id - 0x40);
        assets_.unload_ui_image(id);
    }
    F(kZoomTarget) = 6.0f;
    F(kPanelAnim) = 0.0f;
    const int count = I(kListCount);
    if (name.empty()) {
        I(kSelectedScenario) = I(kShownScenario) = I(kScroll) = 0;
        B(kShowScores) = 0;
        if (0 < count)
            set_scenario_picture(0);
    } else
        for (int i = 0; i < count; i++)
            if (strcasecmp(name.c_str(), scenarios_[static_cast<std::size_t>(i)].name.c_str()) == 0) {
                int sc = i;
                if (count < i + 0x17)
                    sc = count - 0x17;
                I(kScroll) = sc < 0 ? 0 : sc;
                B(kShowScores) = 1;
                I(kSelectedScenario) = I(kShownScenario) = i;
                set_scenario_picture(i);
            }
    B(kPanelClosing) = 0;
    B(kSingleMenu) = 0;
    F(kPicFadeTarget) = 100.0f;
    F(kPicFade) = 0.0f;
    if (0 < count && 0 < scenarios_[static_cast<std::size_t>(I(kSelectedScenario))].skirmish)
        skirmish_defaults(I(kSelectedScenario));
}

// ---- entering and leaving ----

void MainMenu::enter()
{
    // MainMenuUI_EnterScreen (0x4ca700). The intro videos, LoadEmpireInfoText,
    // DemoMode_StartGame, the fly-by sounds, the music and the autojoin file are not
    // ported.
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    prims_.set_reset(kPanels); // UIPanelSet_Reset
    build_scenario_list();
    if (I(kListCount) > 0 && I(kSelectedScenario) < I(kListCount))
        set_scenario_picture(I(kSelectedScenario));
    load_empire_info_text();
    if (B(kDemo))
        game_.not_ported("DemoMode_StartGame");
    B(kTutorialMenu) = B(kOpenTutorialMenu) != 0;
    B(kSingleMenu) = B(kMultiMenu) = B(kCampaignScreen) = B(kCampaignClosing) = 0;
    B(kScenarioPanel) = B(kPanelClosing) = B(kLeaving) = B(kDebugQuickJoin) = 0;
    B(kStartTutorial) = B(kStartScenario) = 0;
    if (B(kTutorialMenu))
        B(kOpenTutorialMenu) = 0;
    B(kTopLevel) = !B(kTutorialMenu);
    F(kMPConnectFade) = 1.0f;     // g_MPConnectUI_OpenFade
    F(kMPLobbyFade) = 1.0f;
    m.at<uint32_t>(0x99c694) = 0x6de588; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 0xb;            // g_Screen_EnterValue_Unused
    B(kMQC) = 0;
    B(0x99ca7c) = 0;              // g_NewGame_GalaxyBuilt
    B(kJoinPanel) = B(kEditingIRC) = B(kEditingPlayerName) = B(kEditingScoreName) = B(kNetErrorShown) = 0;
    set_game_speed(game_, 1, true);
    const int setup = I(kSetUp);
    if (setup == 0x10 || setup == 0xe || (setup == 0xd && I(kOptionsReturn) == 0xf)) {
        F(kZoom) = 10.0f;
        F(kZoomTarget) = 1.0f;
        I(kIdleTicks) = 0;
        if (setup == 0x10 || setup == 0xe) {
            B(kTopLevel) = 0;
            B(kSingleMenu) = 0;
            B(kMultiMenu) = 1;
        }
    }
    if (!built_ || !(setup == 0x10 || setup == 0xe || (setup == 0xd && I(kOptionsReturn) == 0xf))) {
        // (the port also builds the scene when it has none: a program started on the
        // options screen)
        build_scene();
        F(kClock) = 0.0f;
        F(kSceneFade) = 0.0f;
        I(kFlagRestartTicks) = 0;
        I(kMeteorRespawnTicks) = 0;
        B(kSceneDrawn) = 0;
    }
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[0]->callback = [this] { top_bar_.draw_status_icons(); };
    overlay_[1] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[1]->callback = [this] { prims_.draw_layer(1); };
    panels_object_ = scene_.create_empty(world);
    panels_object_->callback = [this] { draw_panels(); };
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[2]->callback = [this] { prims_.draw_layer(2); };
    texts_object_ = scene_.create_empty(world);
    texts_object_->callback = [this] { draw_texts(); };
    net_error_object_ = scene_.create_empty(world);
    net_error_object_->callback = [this] { draw_net_error(); };
    overlay_[3] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[3]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[4] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[4]->callback = [this] { prims_.draw_layer(3); };
    overlays_ = true;
    F(kPicFade) = 0.0f;
    F(kPicFadeTarget) = 100.0f;
    if (I(0x99ec40) != 0) { // g_HighScore_Pending
        // a won scenario's time made the high scores: its list opens and the name (the
        // player's to start with) is edited in field 0x99
        B(kTopLevel) = 0;
        open_scenario_list(mem_cstr(m, 0x996594, 0x1e)); // g_Scenario_FileName
        char* name = reinterpret_cast<char*>(m.ptr(kScoreName, 0x40));
        const std::string player = mem_cstr(m, kPlayerName, 0x32);
        B(kEditingScoreName) = 1;
        B(kEditActive) = 1;
        std::memcpy(name, player.c_str(), player.size() + 1);
        I(kEditField) = 0x99;
        m.at<uint32_t>(kEditBuffer) = kScoreName;
        I(kEditCursor) = static_cast<int32_t>(std::strlen(name));
        I(kEditMaxLen) = 0x14;
        I(kEditX) = 0x91;
        I(kEditY) = 0xdf;
        I(kEditFont) = 3;
        I(kEditColour) = 2;
        B(kEditReplace) = 0;
    }
    B(kAnyPressed) = 0;
}

void MainMenu::enter2()
{
    // MainMenuUI_EnterStep2 (0x4cc390): the edit panels' buttons (9..0xb), the name
    // panel (0xc), the whole screen (0xd), the scenario panel's buttons, list, race,
    // players, difficulty, planets, tech, money, population, scroll bar and scores
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0x27; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0;    // g_UI_MaskResource
    const auto t = [&](int n) { return game_.text.get(0xf, 1, n); };
    struct E {
        int n, x, y, w, h, tip, type;
    };
    static constexpr E kElements[] = {
        {9, 0x7b, 0xf0, 0x78, 0xc, 1, 0},       {10, 0x107, 0xf0, 0x78, 0xc, 1, 0},
        {0xb, 0x193, 0xf0, 0x78, 0xc, 1, 0},     {0xc, 0x92, 0xa8, 0x15b, 0x5b, 2, 0},
        {0xd, 0, 0, 0x280, 0x1e0, 3, 1},         {0x15, 0x1ae, 0x1b6, 0x57, 0x22, 4, 1},
        {0x16, 0x20b, 0x1b6, 0x57, 0x22, 5, 1},  {0x17, 0x1b3, 0x41, 0xa8, 0x163, 6, 1},
        {0x18, 0x27, 0x198, 0x21, 0xf, 7, 1},    {0x19, 0x4c, 0x198, 0x21, 0xf, 8, 1},
        {0x1a, 0x27, 0x1be, 0x21, 0xf, 9, 1},    {0x1b, 0x4c, 0x1be, 0x21, 0xf, 10, 1},
        {0x1c, 0x267, 0x40, 0xe, 0x16c, 0xb, 0}, {0x1d, 0x72, 0x1be, 0x21, 0xf, 0xc, 1},
        {0x1e, 0x97, 0x1be, 0x21, 0xf, 0xd, 1},  {0x1f, 0xbd, 0x1be, 0x21, 0xf, 0xe, 1},
        {0x20, 0xe2, 0x1be, 0x21, 0xf, 0xf, 1},  {0x21, 0x108, 0x1be, 0x21, 0xf, 0x10, 1},
        {0x22, 0x12d, 0x1be, 0x21, 0xf, 0x11, 1}, {0x23, 0x153, 0x1be, 0x21, 0xf, 0x12, 1},
        {0x24, 0x178, 0x1be, 0x21, 0xf, 0x13, 1}, {0x25, 0x72, 0x186, 0x21, 0xf, 0x14, 1},
        {0x26, 0x97, 0x186, 0x21, 0xf, 0x15, 1}, {0x27, 300, 0x1be, 0x6e, 0x13, 0x16, 1},
    };
    for (const E& e : kElements)
        create_ui_element(game_, e.n, 0, e.x, e.y, e.w, e.h, t(e.tip).c_str(), static_cast<uint8_t>(e.type), 1);
}

void MainMenu::enter3()
{
    // MainMenuUI_EnterStep3 (0x4cca60): which elements are on
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!B(kJoinPanel) && !B(kEditingPlayerName) && !B(kEditingScoreName) && !B(kNetErrorShown) && !B(kEditingIRC))
        disable_ui_element_range(game_, 9, 0xb);
    else
        for (int n = 9; n <= 0xb; n++)
            show_ui_element(game_, n); // (no info socket: the buttons off)
    if (B(kScenarioPanel) && F(kPanelAnim) > 99.0f)
        hide_ui_element_range(game_, 0x15, 0x17);
    else
        disable_ui_element_range(game_, 0x15, 0x17);
    disable_ui_element_range(game_, 1, 8);
    show_ui_element(game_, 0xc);
    show_ui_element(game_, 0xd);
    disable_ui_element_range(game_, 0xe, 0x14);
    // the Skirmish controls while the Skirmish entry is shown and its picture in;
    // otherwise the scores button (0x27)
    const int count = I(kListCount);
    const bool full = F(kPicFade) == 100.0f;
    if (!B(kScenarioPanel) || count < 1 || scenarios_[static_cast<std::size_t>(I(kShownScenario))].skirmish < 1 ||
        !full) {
        disable_ui_element_range(game_, 0x18, 0x1b);
        disable_ui_element_range(game_, 0x1d, 0x26);
        hide_ui_element(game_, 0x27);
    } else {
        hide_ui_element_range(game_, 0x18, 0x1b);
        hide_ui_element_range(game_, 0x1d, 0x26);
        show_ui_element(game_, 0x27);
    }
    enable_ui_element(game_, 0x1c, B(kScenarioPanel) && count >= 1 && full);
    if (B(kEditingScoreName))
        disable_ui_element_range(game_, 0x15, 0x27);
}

void MainMenu::leave()
{
    // MainMenuUI_LeaveScreen (0x4cb0c0): unless to the lobby, the IRC screen or the
    // options, the scene flies off and the loading picture closes in (the game drawn
    // and run until the countdown ends)
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(kDemo) || !built_)
        return;
    int view = I(kView);
    if (!B(kDebugQuickJoin) && view != 0xe && view != 0x10 && view != 0xd) {
        // the loading picture (g_MainMenu_LoadTextures): the second for race 3, the
        // third for race 5 (a scenario's race, the Skirmish race, or the campaign's
        // 1 / 2); otherwise the first
        int pic = 0;
        if (!B(kCampaignStarting)) {
            if (B(kStartScenario)) {
                const Scenario& e = scenarios_[static_cast<std::size_t>(I(kSelectedScenario))];
                const int race = e.skirmish == 0 ? e.race : I(kSkRace);
                if (e.skirmish == 0 || race != 1)
                    pic = race == 3 ? 1 : race == 5 ? 2 : 0;
            }
        } else if (I(kCampaignRace) == 1)
            pic = 1;
        else if (I(kCampaignRace) == 2)
            pic = 2;
        Scene::set_texture(Scene::sub_object(loadi1_, 0), load_textures_[pic]);
        B(kLeaving) = 1;
        F(kLeaveCountdown) = 100.0f;
        I(kView) = 0xf;
        do {
            I(kCursorShape) = -2;
            B(0x99c574) = 1; // g_DrawFrame_Forced
            F(kZoomTarget) = 6.0f;
            if (draw_frame)
                draw_frame();
            if (update_game_logic)
                update_game_logic();
            B(0x99c574) = 0;
            if (!draw_frame || !update_game_logic)
                break;
        } while (0.0f < F(kLeaveCountdown));
        B(kLeaving) = 0;
        I(kView) = view;
    }
    B(kDebugQuickJoin) = 0;
    view = I(kView);
    if (view != 0xe && view != 0x10 && view != 0xd) {
        Scene::remove_light(scene_.world_object(), light1_);
        Scene::remove_light(scene_.world_object(), light2_);
        for (int i = 0; i < 8; i++)
            Scene::remove_light(flags_[i], flag_lights_[i]);
        if (m.at<uint8_t>(0x9d1975)) { // g_MainMenu_CampaignLightOn
            Scene::remove_light(background_, campaign_light_);
            m.at<uint8_t>(0x9d1975) = 0;
        }
        built_ = false;
    }
    remove_objects();
    // the starts: the campaign (MainMenu_StartCampaign), the tutorial's map
    // (Tutorial_StartGame, then Tutorial_StartScript("main", the part)), a .dsc scenario
    // (Scenario_StartSinglePlayer, its description into the info log), the Skirmish
    // entry a free game. The list is freed on every way out.
    if (B(kCampaignStarting))
        main_menu_start_campaign(game_);
    else if (B(kStartTutorial)) {
        B(kStartTutorial) = 0;
        F(kZoomTarget) = 6.0f;
        tutorial_start_game(game_, I(kTutorialNumber));
        tutorial_start_script(game_, "main", I(kTutorialNumber));
    } else if (B(kStartScenario) && I(kListCount) > 0) {
        const Scenario& e = scenarios_[static_cast<std::size_t>(I(kSelectedScenario))];
        if (e.skirmish == 0) {
            scenario_start_single_player(game_, e.file);
            scenario_join_description(game_, e.desc);
            info_add_scenario_description(game_, game_.scenario_description, 2, "", "");
            I(0x996608) = I(0x993a14); // g_Scenario_StartTicks = g_Game_Clock
            // strcpy(g_Scenario_FileName, the entry's name)
            std::memcpy(m.ptr(0x996594, static_cast<uint32_t>(e.name.size() + 1)), e.name.c_str(), e.name.size() + 1);
        } else
            skirmish_start_game(game_, I(kSkRace), I(kSkPlayers), e.skirmish, I(kSkTech),
                                I(kSkPlanetCounts + static_cast<uint32_t>(I(kSkPlanets)) * 4),
                                I(kSkMoneyValues + static_cast<uint32_t>(I(kSkMoney)) * 4), I(kSkDifficulty),
                                I(kSkPopulation));
    }
    free_scenario_list();
}

// ---- the mouse and the keys ----

void MainMenu::frame()
{
    // MainMenuUI_Frame (0x4cb990)
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int id = I(kHoverID);
    if (id == 0x2b) {
        // the campaign screen opens
        F(kZoomTarget) = 6.0f;
        B(kCampaignScreen) = 1;
        I(kHoverRace) = -1;
        F(kOpenFrame) = 0.0f;
        B(kCampaignOpened) = 0;
        F(kEmblemAnim) = 0.0f;
        F(kEmblemAnimTarget) = 100.0f;
        F(kEmblemCircleAngle) = 2.5f;
        I(kCampaignRace) = -1;
        B(kRaceChosen) = 0;
        B(kBackToRaces) = 0;
        B(kCampaignStarting) = 0;
        Scene::set_hidden(background_, false);
        for (int i = 3; i < 9; i++)
            Scene::set_hidden(Scene::sub_object(background_, i), false);
        I(kDifficultyChoice) = 0;
        reset_emblems();
        B(0x9d1975) = 0; // g_MainMenu_CampaignLightOn: the light stays, not removed on leaving (kept)
    }
    if (id == 0x1f)
        game_.not_ported("MainMenu_StartDebugGame");
    if (id == 0x2a) {
        B(kTutorialMenu) = 1;
        B(kTopLevel) = 0;
        F(kZoomTarget) = 5.0f;
        return;
    }
    if (id == 0x20)
        open_scenario_list("");
    if (id == 0x21 || id == 0x22 || id == 0x23 || id == 0x24)
        game_.not_ported("MainMenuUI_Frame: the network");
    if (id == 0x25) {
        // the load game ring: a game started for the options screen to load into
        single_start_game(game_);
        F(kZoomTarget) = 6.0f;
        set_game_speed(game_, 1, false);
        const int t = I(kTickCount);
        B(kPaused) = 1;
        B(kMQC) = 1;
        I(kView) = 0xd;
        B(kUIAnim) = 1;
        B(kInMouseLoop) = 1;
        I(kLastRender) = (t / 0x32) * 0x32;
        I(kCurRender) = I(kLastRender);
    }
    if (id == 0x26 && exit_program)
        exit_program(); // exit(0)
    // 0x27..0x29 (the join panel's servers): not ported
    if (id == 0x2b)
        B(kJoinPanel) = 0; // and Multiplayer_CloseInfoSocket(1): no socket in the port
    if (0x2b < id && id < 0x2f && B(kAnyPressed)) {
        // a race picked: the difficulty rings
        I(kCampaignRace) = id - 0x2c;
        B(kRaceChosen) = 1;
        F(kEmblemAnimTarget) = 0.0f;
        I(kRingItemCount) = 3;
        F(kZoomTarget) = 1.3f;
    }
    if (0x2e < id && id < 0x33 && B(kAnyPressed)) {
        // a difficulty picked: the race's intro video (CD entry 2, 3 or 4; Bink, not
        // ported: taken as played), then the campaign starts
        game_.not_ported("PlaySpecificCDEntryVideo: the campaign race's intro");
        B(kCampaignStarting) = 1;
        I(kDifficultyChoice) = id - 0x2f;
        B(kRaceChosen) = 0;
        F(kZoomTarget) = 5.0f;
        F(kEmblemAnimTarget) = 100.0f;
    }
    scenario_frame();
}

void MainMenu::scenario_frame()
{
    // MainMenuUI_Frame's scenario panel (by element number, g_UI_HoverElement): start,
    // back, the list, the Skirmish settings' arrows, the scroll bar and the scores
    // button. The arrows' click sound (PlayClickSound) is not ported. An arrow or a
    // button not pressed ends the frame handler.
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int el = I(kHover);
    const bool pressed = B(kAnyPressed) != 0;
    if (el == 0x15) {
        // start: PlaySpecificCDEntryVideo(1), the CD check, taken as passed
        if (!pressed || I(kListCount) < 1)
            return;
        F(kZoomTarget) = 6.0f;
        I(kView) = 2;
        B(kUIAnim) = 1;
        B(kPanelClosing) = 1;
        B(kStartScenario) = 1;
        F(kPicFadeTarget) = 0.0f;
    }
    if (el == 0x16) {
        if (pressed) {
            F(kPicFadeTarget) = 0.0f;
            B(kPanelClosing) = 1;
            I(kRingItemCount) = 3;
        }
        return;
    }
    if (el == 0x17) {
        if (!pressed)
            return;
        int row = (I(kMouseY) - 0x41) / 0xf; // g_LastMouseY
        if (row < 0)
            row = 0;
        else if (0x16 < row)
            row = 0x16;
        row += I(kScroll);
        if (row < I(kListCount) && I(kSelectedScenario) != row) {
            I(kSelectedScenario) = row;
            const Scenario& e = scenarios_[static_cast<std::size_t>(row)];
            if (0 < e.skirmish)
                B(kShowScores) = 0;
            if (0 < I(kListCount) && 0 < e.skirmish)
                skirmish_defaults(row);
            if (F(kPicFade) != 0.0f)
                F(kPicFadeTarget) = 0.0f;
        }
        return;
    }
    // the arrows: down / up within their range
    const auto arrow = [&](int down, int up, uint32_t value, int lo, int hi) {
        if (el == down || el == up) {
            if (!pressed)
                return true;
            int32_t& v = I(value);
            if (el == down && lo < v)
                v--;
            if (el == up && v < hi)
                v++;
        }
        return false;
    };
    if (arrow(0x18, 0x19, kSkRace, 1, 8) || arrow(0x1a, 0x1b, kSkPlayers, 1, 7))
        return;
    if (el == 0x1c) {
        // the scroll bar, dragged: the mouse's row of the 364-pixel track, the list
        // centred on it
        if (pressed || B(kHoverLocked)) {
            const float y = static_cast<float>(I(kMouseY));
            int sc = ftol((y - 64.0) / 364.0 * static_cast<double>(static_cast<float>(I(kListCount))) - 11.5);
            if (sc < 0)
                sc = 0;
            if (I(kListCount) < sc + 0x17)
                sc = I(kListCount) - 0x17;
            if (sc < 0)
                sc = 0;
            I(kScroll) = sc;
            B(kHoverLocked) = 1;
            B(kBox2Snap) = 1; // g_UIBox2_Snap
        }
        return;
    }
    if (arrow(0x1d, 0x1e, kSkDifficulty, 1, 4) || arrow(0x1f, 0x20, kSkPlanets, 0, 4) ||
        arrow(0x21, 0x22, kSkTech, 0, 3) || arrow(0x23, 0x24, kSkMoney, 0, 5) ||
        arrow(0x25, 0x26, kSkPopulation, 0, 3))
        return;
    if (el == 0x27)
        B(kShowScores) = B(kShowScores) == 0; // no button check: toggled every frame on it
}

void MainMenu::key(int vk, int, bool down)
{
    // MainMenuUI_OnKey (0x4d1230): in debug mode Enter starts the debug game
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kDebug) && vk == 0xd && down && !m.at<uint8_t>(kNetErrorShown))
        game_.not_ported("MainMenu_StartDebugGame");
}

void MainMenu::go_back()
{
    // MainMenu_GoBack (0x4d1280): Escape
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(kScenarioPanel) && !B(kPanelClosing)) {
        B(kPanelClosing) = 1;
        F(kPicFadeTarget) = 0.0f;
        I(kRingItemCount) = 3;
    } else if (B(kNetErrorShown)) {
        B(kNetErrorShown) = 0;
    } else if (B(kJoinPanel) || B(kEditingIRC)) {
        F(kZoomTarget) = 1.0f;
        I(kIdleTicks) = 0;
    } else if (!B(kCampaignScreen)) {
        if (F(kZoom) == 1.0f || B(kEditingPlayerName)) {
            F(kZoomTarget) = 5.0f;
            I(kIdleTicks) = 0;
            B(kTopLevel) = 1;
            B(kSingleMenu) = B(kMultiMenu) = B(kTutorialMenu) = 0;
        }
    } else if (!B(kCampaignClosing) && !B(kBackToRaces) && B(kCampaignOpened) && !B(kCampaignStarting) &&
               F(kEmblemAnim) == F(kEmblemAnimTarget)) {
        if (B(kRaceChosen)) {
            B(kRaceChosen) = 0;
            B(kBackToRaces) = 1;
            F(kZoomTarget) = 6.0f;
            F(kEmblemAnimTarget) = 100.0f;
        } else {
            F(kEmblemAnimTarget) = 0.0f;
            F(kZoomTarget) = 5.0f;
            B(kCampaignClosing) = 1;
        }
    }
}

void MainMenu::cancel_text_edit()
{
    // MainMenu_CancelTextEdit (0x4ce660): the player's name edit ends (and the
    // multiplayer menu goes back); the IRC address and the join panel: not ported
    Memory& m = game_.mem;
    const int field = m.at<int32_t>(kEditField);
    if (field == 0x98) {
        m.at<uint8_t>(kEditActive) = 0;
        m.at<uint8_t>(kEditingPlayerName) = 0;
        if (m.at<uint8_t>(kMultiMenu))
            go_back();
    } else if (field == 0x9a || field == 0x97)
        game_.not_ported("MainMenu_CancelTextEdit: the network");
}

void MainMenu::confirm_text_edit()
{
    // MainMenu_ConfirmTextEdit (0x4ce6f0): the player's name, trimmed (trailing, then
    // leading spaces); an empty one keeps the edit open
    Memory& m = game_.mem;
    const int field = m.at<int32_t>(kEditField);
    if (field == 0x98) {
        char* name = reinterpret_cast<char*>(&m.at<uint8_t>(kPlayerName));
        int n = static_cast<int>(std::strlen(name));
        while (n > 0 && name[n - 1] == ' ')
            name[--n] = 0;
        int s = 0;
        while (name[s] == ' ')
            s++;
        if (s > 0)
            std::memmove(name, name + s, static_cast<std::size_t>(n - s + 1));
        m.at<int32_t>(kEditCursor) = static_cast<int32_t>(std::strlen(text_edit_buffer(game_)));
        if (name[0] == 0)
            return;
        m.at<uint8_t>(kEditActive) = 0;
        m.at<uint8_t>(kEditingPlayerName) = 0;
        options_save_to_registry(game_);
    } else if (field == 0x99) {
        // the high score's name, trimmed the same way; then HighScore_Add and the
        // selected scenario's scores read again
        char* name = reinterpret_cast<char*>(&m.at<uint8_t>(kScoreName));
        int n = static_cast<int>(std::strlen(name));
        while (n > 0 && name[n - 1] == ' ')
            name[--n] = 0;
        int s = 0;
        while (name[s] == ' ')
            s++;
        if (s > 0)
            std::memmove(name, name + s, static_cast<std::size_t>(n - s + 1));
        m.at<int32_t>(kEditCursor) = static_cast<int32_t>(std::strlen(text_edit_buffer(game_)));
        if (name[0] == 0)
            return;
        m.at<uint8_t>(kEditActive) = 0;
        m.at<uint8_t>(kEditingScoreName) = 0;
        high_score_add(game_, mem_cstr(m, 0x996594, 0x1e), name, m.at<int32_t>(0x99ec44)); // g_HighScore_Time
        const int sel = m.at<int32_t>(kSelectedScenario);
        if (sel >= 0 && sel < static_cast<int>(scenarios_.size())) {
            Scenario& e = scenarios_[static_cast<std::size_t>(sel)];
            HighScores h;
            load_high_scores(game_, mem_cstr(m, 0x996594, 0x1e), h);
            for (int k = 0; k < 10; k++) {
                e.scores[k] = h.scores[k];
                e.score_names[k] = h.names[k];
            }
        }
    } else
        game_.not_ported("MainMenu_ConfirmTextEdit: the network");
}

// ---- the tick ----

void MainMenu::tick()
{
    // MenuScreens_Update (0x4d04d0): the menu's clock, the meteors and the flags, the
    // idle zoom out, the zoom toward its target; in the menu the scene's fade
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto& crt = game_.crt;
    const int view = I(kView);
    bool body = false;
    if (view == 0xe)
        body = true;
    else if (view == 0x10)
        body = B(0x99f124) != 0; // g_MPConnectUI_SceneDrawn
    else if (view == 0xd)
        body = B(kMQC) != 0;
    else if (view == 0xf)
        body = B(kSceneDrawn) != 0;
    if (!built_)
        body = false;
    if (body) {
        prims_.set_update(kPanels); // UIPanelSet_Update
        if (B(kScenarioPanel)) {
            float& a = F(kPanelAnim);
            if (!B(kPanelClosing)) {
                if (a < 100.0f && 100.0f <= (a = a + 1.0f))
                    a = 100.0f;
            } else if (0.0f < a && (a = a - 1.0f) <= 0.0f) {
                B(kPanelClosing) = 0;
                a = 0.0f;
                B(kSingleMenu) = 1;
                B(kScenarioPanel) = 0;
                F(kZoomTarget) = 1.0f;
            }
        }
        if (B(kCampaignScreen))
            campaign_tick();
        // the MPConnect / MPLobby fades: not ported
        F(kClock) = F(kClock) + 0.1f;
        I(kFlagRestartTicks)++;
        I(kMeteorRespawnTicks)++;
        const bool moving = (!B(kUIAnim) && !B(kPending)) || B(kLeaving);
        if (moving) {
            int ticks = I(kMeteorRespawnTicks);
            for (int i = 0; i < 3; i++) {
                float* p = &F(kMeteorX + static_cast<uint32_t>(i) * 0x10);
                const float lim = scene_.offset[2] + 1000.0f;
                if (p[2] < lim) {
                    float k = 1.0f;
                    if (B(kLeaving))
                        k = (1.0f - F(kLeaveCountdown) / 100.0f) * 10.0f + 1.0f;
                    p[2] = k * F(kMeteorSpeed + static_cast<uint32_t>(i) * 4) + p[2];
                }
                for (int c = 0; c < 2; c++) {
                    if (p[c] - 500.0f < 0.0f && 0.0f <= p[c])
                        p[c] = p[c] + 10.0f;
                    if (0.0f < p[c] + 500.0f && p[c] < 0.0f)
                        p[c] = p[c] - 10.0f;
                }
                if (p[2] < 3000.0f && -3000.0f < p[2] && p[1] < 1500.0f && -150.0f < p[1]) {
                    if (0.0f < p[0] && p[0] < 500.0f)
                        p[0] = p[0] + 1.0f;
                    if (p[0] < 0.0f && -500.0f < p[0])
                        p[0] = p[0] - 1.0f;
                }
                if (lim < p[2] && (0x32 < ticks || B(kRespawnNow))) {
                    p[2] = F(kMeteorFarZ) - static_cast<float>(crt.rand() % 2000);
                    p[0] = static_cast<float>(crt.rand() % 3500 - 2500);
                    const int ry = crt.rand();
                    ticks = 0;
                    I(kMeteorRespawnTicks) = 0;
                    B(kMeteorSoundPlayed + static_cast<uint32_t>(i)) = 0;
                    p[1] = static_cast<float>(ry % 4500 - 2500);
                }
            }
            for (int i = 0; i < 8; i++) {
                const uint32_t i16 = static_cast<uint32_t>(i) * 0x10;
                float* p = &F(kFlagX + i16);
                float& bank = F(kFlagBank + static_cast<uint32_t>(i) * 4);
                if (p[2] < 3000.0f && -3000.0f < p[2] && p[1] < 1500.0f && -150.0f < p[1]) {
                    if (0.0f < p[0] && p[0] < 500.0f) {
                        p[0] = p[0] + 1.0f;
                        bank = bank - 0.005f;
                    }
                    if (p[0] < 0.0f && -500.0f < p[0]) {
                        p[0] = p[0] - 1.0f;
                        bank = bank + 0.005f;
                    }
                }
                if (0.0f < bank)
                    bank = bank * 0.99f;
                if (bank < 0.0f)
                    bank = bank * 0.99f;
                if (std::fabs(bank) < 0.001f)
                    bank = 0.0f;
                if (2.0f < bank)
                    bank = 2.0f;
                if (bank < -2.0f)
                    bank = -2.0f;
                if (50.0f <= std::fabs(p[2] - F(kFlagEnd + i16 + 8))) {
                    float k = 1.0f;
                    if (B(kLeaving))
                        k = (1.0f - F(kLeaveCountdown) / 100.0f) * 5.0f + 1.0f;
                    for (int c = 0; c < 3; c++)
                        p[c] = k * F(kFlagStep + i16 + static_cast<uint32_t>(c) * 4) + p[c];
                } else if (200 < I(kFlagRestartTicks) || B(kRespawnNow)) {
                    // (the decompile drops StartFlagFlight's argument: the flag's own)
                    start_flag_flight(i);
                    I(kFlagRestartTicks) = 0;
                }
                float& fade = F(kFlagFadeIn + static_cast<uint32_t>(i) * 4);
                if (fade != 0.0f) {
                    const float f = fade;
                    fade = f - 0.02f;
                    if (f - 0.02f < 0.0f)
                        fade = 0.0f;
                }
            }
        }
        if (view == 0xf && !B(kCampaignScreen)) {
            I(kIdleTicks)++;
            if (I(kMouseX) == I(kLastMouseX) && I(kMouseY) == I(kLastMouseY) && !B(kAnyPressed)) {
                if (3000 < I(kIdleTicks) && F(kZoomTarget) != 6.0f)
                    F(kZoomTarget) = 4.0f;
            } else {
                I(kIdleTicks) = 0;
                if (F(kZoomTarget) < 5.0f)
                    F(kZoomTarget) = 1.0f;
            }
        }
        I(kLastMouseX) = I(kMouseX);
        I(kLastMouseY) = I(kMouseY);
        float& zoom = F(kZoom);
        const float target = F(kZoomTarget);
        if (zoom != target && !B(kCampaignClosing)) {
            if (target < zoom) {
                zoom = zoom - 0.05f;
                if (zoom <= target)
                    zoom = target;
            } else if (zoom < target) {
                zoom = zoom + 0.05f;
                if (target <= zoom) {
                    zoom = target;
                    if (target == 5.0f) {
                        I(kRingItemCount) = B(kSingleMenu) ? 3 : (B(kMultiMenu) ? 4 : 6);
                        F(kZoomTarget) = 1.0f;
                    }
                }
            }
        }
        if (view != 0xf)
            return;
    } else if (view != 0xf)
        return;
    if (!B(kLeaving)) {
        if (F(kSceneFade) < 1.0f)
            F(kSceneFade) = F(kSceneFadeStep) + F(kSceneFade);
        if (1.0f < F(kSceneFade))
            F(kSceneFade) = 1.0f;
    } else {
        float& cd = F(kLeaveCountdown);
        bool fade = true;
        if (cd <= 0.0f || (cd = cd - 0.5f, 0.0f < cd)) {
            if (25.0f <= cd)
                fade = false;
        } else
            cd = 0.0f;
        if (fade)
            F(kSceneFade) = cd / 25.0f;
    }
    float& pic = F(kPicFade);
    const float pic_target = F(kPicFadeTarget);
    if (pic_target <= pic) {
        if (pic_target < pic && (pic = pic - 2.0f) <= pic_target) {
            pic = 0.0f;
            F(kPicFadeTarget) = 100.0f;
            I(kShownScenario) = I(kSelectedScenario);
            if (0 < I(kListCount) && I(kSelectedScenario) < I(kListCount))
                set_scenario_picture(I(kSelectedScenario));
        }
    } else if (!B(kLeaving) && !B(kPanelClosing) && pic_target <= (pic = pic + 2.0f))
        pic = 100.0f;
}

// ---- the draw ----

void MainMenu::draw()
{
    // MainMenuUI_Draw (0x4ccc20)
    if (!game_.mem.at<uint8_t>(kDemo))
        update_scene();
}

bool MainMenu::ring_screen(int item, float& sx, float& sy)
{
    // GetObjectPosition_Fast(label) x 1024, WorldToScreen, then to 640 x 480
    Memory& m = game_.mem;
    const Handle h = labels_[item];
    if (!h.model)
        return false;
    const float v[3] = {h->pos[0] * 1024.0f, h->pos[1] * 1024.0f, h->pos[2] * 1024.0f};
    const float f = scene_.focal / v[2];
    sx = -f * v[0] + scene_.half_w;
    sy = -f * v[1] + scene_.half_h;
    sx = (sx * 639.0f) / static_cast<float>(m.at<int32_t>(kScreenW) - 1);
    sy = (sy * 479.0f) / static_cast<float>(m.at<int32_t>(kScreenH) - 1);
    return true;
}

bool MainMenu::ring_hit(int item, float ws, float hs)
{
    // the mouse within the label's square; hovered, the hand cursor
    Memory& m = game_.mem;
    float sx, sy;
    if (!ring_screen(item, sx, sy))
        return false;
    const float mx = static_cast<float>(m.at<int32_t>(kMouseX));
    if (!(sx - ws <= mx && mx < ws + sx))
        return false;
    const float my = static_cast<float>(m.at<int32_t>(kMouseY));
    if (!(sy - hs <= my && my < hs + sy))
        return false;
    return true;
}

void MainMenu::ring_element(int number, int item, int tooltip, float ws, float hs)
{
    // an element over the label: its square, on; hovered, the item is
    Memory& m = game_.mem;
    float sx, sy;
    if (!ring_screen(item, sx, sy))
        return;
    const int iw = ftol(ws) * 2, ih = ftol(hs) * 2;
    create_ui_element(game_, number, 0, ftol(sx - ws), ftol(sy - hs), iw, ih,
                      game_.text.get(0xf, 1, tooltip).c_str(), 1, 1);
    hide_ui_element(game_, number); // HideUIElement: on
    if (m.at<int32_t>(kHover) == number)
        m.at<int32_t>(kHoverItem) = item;
}

void MainMenu::ring_menus()
{
    // UpdateScene's menus: the ring items' elements and hit tests
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    I(kHoverItem) = -1;
    const float ws = static_cast<float>((I(kScreenW) * 0x28 - 0x28) / 0x27f);
    const float hs = static_cast<float>((I(kScreenH) * 0x28 - 0x28) / 0x1df);
    if (I(kView) != 0xf || B(kJoinPanel) || B(kEditingPlayerName) || B(kNetErrorShown) || B(kEditingIRC))
        return;
    disable_ui_element_range(game_, 1, 0xd);
    const bool click = B(kAnyPressed) && B(kLeftDown);
    const auto hit = [&](int item) {
        if (!ring_hit(item, ws, hs))
            return false;
        I(kHoverItem) = item;
        I(kCursorShape) = 1;
        return true;
    };
    const auto back = [&] {
        B(kTopLevel) = 1;
        B(kSingleMenu) = 0;
        B(kMultiMenu) = 0;
        F(kZoomTarget) = 5.0f;
    };
    if (F(kZoom) == 1.0f) {
        if (B(kTopLevel)) {
            if (hit(0) && click)
                game_.not_ported("PlayCDEntryVideo: credits.bik"); // the credits
            ring_element(0xc, 5, 2, ws, hs);   // the tutorial (0x2a)
            ring_element(7, 2, 0x18, ws, hs);  // load game (0x25)
            ring_element(8, 1, 0x19, ws, hs);  // exit (0x26)
            if (hit(4) && click) {
                B(kTopLevel) = 0;
                B(kSingleMenu) = 1;
                F(kZoomTarget) = 5.0f;
            }
            if (hit(3) && click) {
                // multiplayer: the CD check (taken as passed), then the player's name
                // edited first
                m.at<uint32_t>(kEditBuffer) = kPlayerName;
                m.at<int32_t>(kEditCursor) = static_cast<int32_t>(std::strlen(text_edit_buffer(game_)));
                B(kTopLevel) = 0;
                B(kMultiMenu) = 1;
                F(kZoomTarget) = 5.0f;
                B(kEditingPlayerName) = 1;
                B(kEditActive) = 1;
                I(kEditField) = 0x98;
                I(kEditMaxLen) = 9;
                I(kEditX) = 0x11c;
                I(kEditY) = 0xe6;
                I(kEditFont) = 3;
                I(kEditColour) = 2;
                B(kEditReplace) = 0;
            }
        } else if (B(kSingleMenu) && !B(kCampaignScreen)) {
            ring_element(0xd, 0, 3, ws, hs);    // the campaign (0x2b)
            ring_element(2, 1, 0x1a, ws, hs);   // the scenarios (0x20)
            ring_element(1, 1, 0x1b, ws, hs);   // the debug game (0x1f), off
            show_ui_element(game_, 1);
            if (hit(2) && click)
                back();
        } else if (B(kMultiMenu)) {
            ring_element(5, 0, 0x1c, ws, hs);   // IRC (0x23)
            ring_element(4, 1, 0x1d, ws, hs);   // local (0x22)
            ring_element(6, 2, 0x1e, ws, hs);   // join (0x24)
            if (hit(3) && click)
                back();
        } else if (B(kTutorialMenu)) {
            for (int i = 0; i < 5; i++)
                if (hit(i) && click)
                    debug_start_tutorial(i + 1);
            if (hit(5) && click) {
                B(kTopLevel) = 1;
                B(kTutorialMenu) = 0;
                F(kZoomTarget) = 5.0f;
            }
        }
    } else if (F(kZoom) <= 1.333f && B(kSingleMenu) && B(kCampaignScreen)) {
        // the campaign screen's difficulty rings
        ring_element(0x11, 0, 0x1f, ws, hs);
        ring_element(0x12, 1, 0x20, ws, hs);
        ring_element(0x13, 2, 0x21, ws, hs);
        show_ui_element(game_, 0x14); // ShowUIElement: off
    }
}

void MainMenu::update_scene()
{
    // MainMenu_UpdateScene (0x4c6c00): the camera drifts; the clouds, the galaxy, the
    // meteors and the flags; the ring items circle (spread by the zoom); the hit tests;
    // the labels' textures; the loading picture closing in; the scene drawn
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto& crt = game_.crt;
    if (!built_)
        return;
    B(kSceneDrawn) = 1;
    scene_.pivot[0] = scene_.pivot[1] = scene_.pivot[2] = 0.0f;
    const float c = F(kClock);
    scene_.offset[0] = static_cast<float>((std::cos(static_cast<double>(c / 50.0f)) + 1.0) * 100.0);
    scene_.offset[1] = static_cast<float>(std::sin(static_cast<double>(c / 82.0f)) * 100.0 - 100.0);
    scene_.offset[2] = static_cast<float>(std::sin(static_cast<double>(c / 165.0f) + 1.57075) * 100.0 + 2000.0);
    scene_.angles[0] = static_cast<float>(std::cos(static_cast<double>(c / 150.0f) + 3.1415) / 3.0 + 0.2);
    if (B(kLeaving)) {
        const float t = 100.0f - F(kLeaveCountdown);
        scene_.offset[2] = scene_.offset[2] - t * 30.0f;
        scene_.pivot[0] = t * 5.0f + scene_.pivot[0];
    }
    const float fade = F(kSceneFade);
    const auto dim = [&](uint32_t pts, int n) {
        for (int i = 0; i < n; i++) {
            const uint32_t r = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * fade * 0.5f));
            const uint32_t g = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * fade * 0.5f));
            const uint32_t b = static_cast<uint32_t>(ftol(static_cast<float>(crt.rand() % 127 + 128) * fade * 0.5f));
            m.at<uint32_t>(pts + static_cast<uint32_t>(i) * 0x4c + 0xc) = (r << 8 | g) << 8 | b;
        }
    };
    crt.srand(400);
    dim(kSets[7].pts, 350);
    crt.srand(400);
    for (int i = 0; i < 175; i++) {
        crt.rand();
        crt.rand();
        crt.rand();
        m.at<uint32_t>(kSets[8].pts + static_cast<uint32_t>(i) * 0x4c + 0xc) = 0;
    }
    crt.srand(400);
    dim(kSets[9].pts, 175);
    if (I(kView) == 0xf)
        disable_ui_element_range(game_, 0x11, 0x14);
    for (int i = 0; i < I(kCameraSpriteSets); i++) {
        // the two far galaxies keep their distance from the camera
        const uint32_t p = kSets[4].pts + static_cast<uint32_t>(i) * 0x8c;
        Scene::set_position(sprites_[4 + i], F(p), F(p + 4), (scene_.offset[2] / 1.2f + static_cast<float>(i / 10)) - 3000.0f);
        const uint32_t a = static_cast<uint32_t>(ftol(fade * 140.0f));
        const uint32_t w = static_cast<uint32_t>(ftol(fade * 255.0f));
        m.at<uint32_t>(p + 0xc) = ((a << 8 | w) << 8 | w) << 8 | w;
    }
    const float xaxis[3] = {1.0f, 0.0f, 0.0f};
    Scene::set_rotation(galaxy_, 0, 0, (c / -25.0f) / 2.0f);
    Scene::rotate_local(galaxy_, xaxis, 1.0471f);
    const auto cloud = [&](int k, float div, float alpha, float r, float g, float b) {
        Scene::set_rotation(sprites_[k], 0, 1.5708f, (c / div) / 4.0f);
        Scene::rotate_local(sprites_[k], xaxis, 1.0f);
        const uint32_t ca = static_cast<uint32_t>(ftol(fade * alpha)), cr = static_cast<uint32_t>(ftol(fade * r)),
                       cg = static_cast<uint32_t>(ftol(fade * g)), cb = static_cast<uint32_t>(ftol(fade * b));
        const uint32_t colour = ((ca << 8 | cr) << 8 | cg) << 8 | cb;
        for (int i = 0; i < kSets[k].n; i++)
            m.at<uint32_t>(kSets[k].pts + static_cast<uint32_t>(i) * 0x4c + 0xc) = colour;
    };
    cloud(0, -20.0f, 130.0f, 153.0f, 153.0f, 229.5f);
    cloud(1, -30.0f, 170.0f, 51.0f, 102.0f, 153.0f);
    cloud(2, -40.0f, 150.0f, 51.0f, 76.5f, 127.5f);
    cloud(3, -10.0f, 100.0f, 178.5f, 178.5f, 178.5f);

    for (int i = 0; i < 3; i++) {
        const float* p = &F(kMeteorX + static_cast<uint32_t>(i) * 0x10);
        const float* spin = &F(kMeteorSpin + static_cast<uint32_t>(i) * 0x10);
        Handle h = meteors_[i];
        if (!B(kShowMeteors)) {
            Scene::set_hidden(h, true);
            continue;
        }
        Scene::add_rotation(h, spin[0], spin[1], spin[2]);
        Scene::set_position(h, p[0], p[1], p[2]);
        const float far = F(kMeteorFarZ), faded_in = F(kMeteorFadedInZ);
        if (far < p[2]) {
            Scene::set_hidden(h, false);
            float t;
            if (faded_in <= p[2])
                t = 1.0f - fade;
            else {
                float k = (p[2] - faded_in) / (far - faded_in);
                if (k > 1.0f)
                    k = 1.0f;
                else if (k < 0.0f)
                    k = 0.0f;
                t = fade * k + (1.0f - fade);
            }
            Scene::set_transparency(h, t);
        } else
            Scene::set_hidden(h, true);
        // the fly-by sounds: not ported
    }
    for (int i = 0; i < 8; i++) {
        const uint32_t i16 = static_cast<uint32_t>(i) * 0x10;
        const float* p = &F(kFlagX + i16);
        Handle h = flags_[i];
        if (!B(kShowFlags))
            Scene::set_hidden(h, true);
        else {
            Scene::set_position(h, p[0], p[1], p[2]);
            Scene::set_transparency(h, (1.0f - fade) + fade * F(kFlagFadeIn + static_cast<uint32_t>(i) * 4));
        }
        float d[3];
        for (int k = 0; k < 3; k++)
            d[k] = F(kFlagEnd + i16 + static_cast<uint32_t>(k) * 4) - F(kFlagStart + i16 + static_cast<uint32_t>(k) * 4);
        const float l = static_cast<float>(std::sqrt(static_cast<double>(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])));
        for (float& v : d)
            v /= l;
        const uint8_t rolls = B(kFlagRolls + static_cast<uint32_t>(i));
        const float roll = rolls == 0
                               ? static_cast<float>(std::sin(static_cast<double>(F(kFlagBank + static_cast<uint32_t>(i) * 4))) + 1.57075)
                               : (static_cast<float>(rolls) * c) / 20.0f + 1.57075f;
        float a[9], b[9], out[9];
        create_view_matrix(d, roll, a);
        const float spin = (static_cast<float>(B(kFlagSpins + static_cast<uint32_t>(i))) * c) / 20.0f + 1.57075f;
        rotation_from_euler(0, 0, spin, b);
        x87::mat_mul(b, a, out);
        Scene::set_rotation_matrix(h, out);
        // the fly-by sounds: not ported
    }

    const int count = I(kRingItemCount);
    const float zoom = F(kZoom);
    for (int i = 0; i < 10; i++) {
        const uint32_t rec = kRingItems + static_cast<uint32_t>(i) * 0x1c;
        if (i < count) {
            Scene::set_hidden(rings_[i], false);
            Scene::set_hidden(labels_[i], false);
            const double a = static_cast<double>(c) / 50.0 + (6.283 / static_cast<double>(count)) * i;
            F(rec + 0x10) = static_cast<float>(std::sin(a) * zoom * 800.0);
            F(rec + 0x14) = static_cast<float>(std::cos(a) * zoom * 800.0);
            F(rec + 0x18) = -3000.0f - (zoom - 1.0f) * 400.0f;
            Scene::set_position(rings_[i], F(rec + 0x10), F(rec + 0x14), F(rec + 0x18));
            Scene::set_position(labels_[i], F(rec + 0x10), F(rec + 0x14), F(rec + 0x18));
            Scene::set_rotation(rings_[i], ((zoom - 1.0f) / 5.0f) * 3.1415f, 0,
                                c / static_cast<float>(18 + 2 * i) + (6.283f / static_cast<float>(count)) * static_cast<float>(i));
        } else {
            Scene::set_hidden(rings_[i], true);
            Scene::set_hidden(labels_[i], true);
        }
    }
    ring_menus();

    // a race hovered on the campaign screen: its intro typed out
    const int h = I(kHover);
    if (0xd < h && h < 0x11 && h - 0xe != I(kHoverRace)) {
        I(kHoverRace) = h - 0xe;
        for (uint32_t a = kIntroText; a < 0x9d2258; a += 8)
            if (m.at<char>(a) != ' ') {
                m.at<char>(a) = ' ';
                m.at<int32_t>(a + 4) = 0;
            }
        I(kIntroCursor) = 0;
        const std::string intro = mem_cstr(m, kEmpireInfoText + static_cast<uint32_t>(h - 0xe) * 1000, 1000);
        std::memcpy(&m.at<char>(kIntroQueue), intro.c_str(), intro.size() + 1);
        I(kIntroQueueLen) = static_cast<int32_t>(intro.size());
    }

    // the labels: the hovered one in its selected texture
    if (F(kZoomTarget) != 5.0f) {
        TextureRecord** normal = nullptr;
        TextureRecord** sel = nullptr;
        int n = count;
        if (B(kTopLevel)) {
            normal = top_;
            sel = top_sel_;
            n = 6;
        } else if (B(kSingleMenu)) {
            const bool difficulty = B(kRaceChosen) || B(kBackToRaces);
            normal = difficulty ? difficulty_ : single_;
            sel = difficulty ? difficulty_sel_ : single_sel_;
        } else if (B(kMultiMenu)) {
            normal = multi_;
            sel = multi_sel_;
        } else if (B(kTutorialMenu)) {
            normal = tutorial_;
            sel = tutorial_sel_;
        }
        if (normal)
            for (int i = 0; i < n; i++)
                Scene::set_texture(Scene::sub_object(labels_[i], 0), I(kHoverItem) == i ? sel[i] : normal[i]);
    }
    update_race_emblems();
    if (I(kView) == 0xf && B(kLeaving) && F(kLeaveCountdown) < 50.0f) {
        const float t = F(kLeaveCountdown) / 50.0f;
        Scene::set_hidden(loadi1_, false);
        Scene::set_hidden(loadi2_, false);
        Scene::set_transparency(loadi1_, t);
        Scene::set_transparency(loadi2_, t);
        Scene::set_position(loadi1_, 0, t * -100.0f, -1400.0f);
        Scene::set_rotation(loadi1_, 0, t * 1.57075f, 0);
        Scene::set_position(loadi2_, 0, t * 100.0f, -1400.0f);
        Scene::set_rotation(loadi2_, 0, t * -1.57075f, 0);
    }
    const int view = I(kView);
    if (view == 2)
        I(kView) = 0xf;
    scene_.render(false);
    I(kView) = view;
    draw_race_intro();
    if (B(kCampaignStarting) && F(kEmblemAnim) == 100.0f && !B(kLeaving)) {
        B(kUIAnim) = 1;
        I(kView) = I(kInitialView);
    }
}

// ---- the overlays ----

void MainMenu::draw_panels()
{
    // MainMenuUI_DrawPanels (0x4cebb0): the net error, join, player name, high score
    // name and IRC panels, then the scenario panel: the list, its buttons, the
    // description (and the picture's frame), the Skirmish settings' arrows and boxes
    // (faded with the picture), the scroll bar; then on layer 1 the scenario's picture
    // sliding in
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    m.at<int32_t>(0x6d1718) = 2; // g_UIPrim_Layer
    const auto panel = [&](int i, float x, float y, float w, float h, float fa, float oa) {
        const float b = m.at<float>(0x9d1510 + static_cast<uint32_t>(i) * 4);
        prims_.set_panel(i, kPanels, x, y, w, h, false, {0, b * 54.0f, b * 90.0f, fa}, {0, b * 90.0f, b * 130.0f, oa},
                         0.005f, 0.005f);
    };
    int n = 0;
    if (B(kNetErrorShown)) {
        panel(0, 111.0f, 163.0f, 420.0f, 98.0f, 100.0f, 30.0f);
        panel(1, 270.0f, 220.0f, 100.0f, 30.0f, 100.0f, 30.0f);
        n = 2;
    }
    if (B(kJoinPanel))
        panel(n++, 111.0f, 163.0f, 420.0f, 98.0f, 100.0f, 30.0f);
    if (B(kEditingPlayerName))
        panel(n++, 111.0f, 163.0f, 420.0f, 98.0f, 100.0f, 30.0f);
    if (B(kEditingScoreName))
        panel(n++, 60.0f, 134.0f, 330.0f, 130.0f, 100.0f, 30.0f);
    if (B(kEditingIRC)) {
        panel(n, 111.0f, 163.0f, 420.0f, 120.0f, 100.0f, 30.0f);
        panel(n + 1, 141.0f, 233.0f, 100.0f, 30.0f, 100.0f, 30.0f);
        panel(n + 2, 271.0f, 233.0f, 100.0f, 30.0f, 100.0f, 30.0f);
        panel(n + 3, 401.0f, 233.0f, 100.0f, 30.0f, 100.0f, 30.0f);
        n += 4;
    }
    if (B(kScenarioPanel)) {
        // the panel's alpha falls from 255 / 255 (fill / outline) to 100 / 30 as it opens
        float k = 1.0f - F(kPanelAnim) / 100.0f;
        float oa = k * 225.0f + 30.0f, fa = k * 155.0f + 100.0f;
        panel(n, 430.0f, 30.0f, 180.0f, 400.0f, fa, oa);     // the list
        panel(n + 1, 435.0f, 35.0f, 170.0f, 21.0f, fa, oa);  // its caption
        panel(n + 2, 435.0f, 62.0f, 170.0f, 362.0f, fa, oa); // its rows
        panel(n + 3, 430.0f, 438.0f, 87.0f, 34.0f, fa, oa);  // start
        panel(n + 4, 523.0f, 438.0f, 87.0f, 34.0f, fa, oa);  // back
        panel(n + 5, 35.0f, 30.0f, 380.0f, 27.0f, fa, oa);   // the title
        panel(n + 6, 35.0f, 340.0f, 380.0f, 130.0f, fa, oa); // the description
        if (!B(kShowScores))
            panel(n + 7, 39.0f, 345.0f, 70.0f, 60.0f, fa, oa); // the race's face
        int last = n + 8;
        if (scenarios_[static_cast<std::size_t>(I(kShownScenario))].skirmish < 1)
            panel(last, 300.0f, 446.0f, 110.0f, 19.0f, fa, oa); // the scores button
        else {
            // the Skirmish settings, faded with the picture
            k = 1.0f - (F(kPanelAnim) / 100.0f * F(kPicFade)) / 100.0f;
            oa = k * 225.0f + 30.0f;
            fa = k * 155.0f + 100.0f;
            struct P {
                float x, y, w, h;
                uint32_t value;
                int limit; // the arrow is drawn while the value is above (down) / below (up) it
                bool up;
            };
            static constexpr P kSettings[] = {
                {39, 408, 33, 15, kSkRace, 1, false},       {76, 408, 33, 15, kSkRace, 8, true},
                {39, 427, 70, 15, 0, 0, false},             {39, 446, 33, 15, kSkPlayers, 1, false},
                {76, 446, 33, 15, kSkPlayers, 7, true},     {114, 345, 70, 40, 0, 0, false},
                {114, 410, 70, 32, 0, 0, false},            {189, 410, 70, 32, 0, 0, false},
                {264, 410, 70, 32, 0, 0, false},            {339, 410, 70, 32, 0, 0, false},
                {114, 446, 33, 15, kSkDifficulty, 1, false}, {151, 446, 33, 15, kSkDifficulty, 4, true},
                {189, 446, 33, 15, kSkPlanets, 0, false},   {226, 446, 33, 15, kSkPlanets, 4, true},
                {264, 446, 33, 15, kSkTech, 0, false},      {301, 446, 33, 15, kSkTech, 3, true},
                {339, 446, 33, 15, kSkMoney, 0, false},     {376, 446, 33, 15, kSkMoney, 5, true},
                {114, 390, 33, 15, kSkPopulation, 0, false}, {151, 390, 33, 15, kSkPopulation, 3, true},
            };
            for (int q = 0; q < 20; q++) {
                const P& p = kSettings[q];
                if (p.value == 0 || (p.up ? I(p.value) < p.limit : p.limit < I(p.value)))
                    panel(n + 8 + q, p.x, p.y, p.w, p.h, fa, oa);
            }
            last = n + 0x1b;
        }
        panel(last + 1, 613.0f, 62.0f, 18.0f, 368.0f, fa, oa); // the scroll track
        // the thumb: 23 rows of the list's height, at the scroll's place
        const int count = I(kListCount);
        float h = 364.0f, f = 0.0f;
        if (count != 0) {
            h = static_cast<float>(23.00023 / static_cast<float>(count) * 364.0);
            if (364.0f < h)
                h = 364.0f;
            f = static_cast<float>((364.0f - h) *
                                   (static_cast<float>(I(kScroll)) / (static_cast<float>(count) * 1.00001 - 23.0)));
            if (f < 0.0f)
                f = 0.0f;
        }
        k = 1.0f - F(kPanelAnim) / 100.0f;
        panel(last + 2, 615.0f, f + 64.0f, 14.0f, h, k * 155.0f + 100.0f, k * 225.0f + 30.0f);
    }
    m.at<int32_t>(0x6d1718) = 1;
    if (B(kScenarioPanel) && 0 < I(kListCount)) {
        // the scenario's picture (sprite 3) slides in from the left with the fade
        const float s = static_cast<float>(std::sin((1.0f - F(kPicFade) / 100.0f) * 3.1415 / 2.0) * 460.0);
        draw_.sprite_frame(0x6de588, 3, 1, ftol(35.0f - s), 0x50);
    }
}

void MainMenu::draw_texts()
{
    // MainMenuUI_DrawTexts (0x4ccc30): the scenario panel (in the panel's fade, its
    // entry's parts in the picture's), then the high score's name edit (field 0x99) and the player's
    // name edit (field 0x98): its
    // caption, the name centred in its field and the blinking cursor box
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(kScenarioPanel))
        draw_scenario_texts();
    (void)F;
    if (m.at<uint8_t>(kEditActive) && I(kEditField) == 0x99) {
        // the high score's name: the time ("... %d ...", g_HighScore_Time / 50), the
        // caption, the name and the blinking cursor box
        char buf[256];
        std::snprintf(buf, sizeof buf, game_.text.get(0xf, 3, 3).c_str(), I(0x99ec44) / 0x32);
        text_.draw(buf, 0xe1, 0xa1, 0x28, 3, 7, 1);
        text_.draw(game_.text.get(0xf, 3, 2).c_str(), 0xe1, 0xbf, 0x28, 4, 7, 1);
        const char* b = text_edit_buffer(game_);
        const int font = I(kEditFont), x = I(kEditX), y = I(kEditY), max = I(kEditMaxLen);
        text_.draw(b, x, y, max, font, 5, I(kEditColour));
        if (m.at<uint8_t>(0x99c55d)) { // g_UI_Blink200
            const int cw = I(0x6d2c7c + static_cast<uint32_t>(font) * 4), ch = I(0x6d2c90 + static_cast<uint32_t>(font) * 4);
            const int cur = I(kEditCursor);
            if (cur < max)
                draw_.colored_box(static_cast<int>(static_cast<uint32_t>((max - static_cast<int>(std::strlen(b))) * cw) >> 1) +
                                      x + cw * cur,
                                  y, cw, ch, 1, false);
            else
                draw_.colored_box((max - 1) * cw + x, y, cw, ch, 1, false);
        }
    }
    if (!m.at<uint8_t>(kEditActive) || I(kEditField) != 0x98)
        return;
    text_.draw(game_.text.get(0xf, 3, 2).c_str(), 0x140, 0xbc, 0x28, 4, 7, 1);
    const char* b = text_edit_buffer(game_);
    const int font = I(kEditFont), x = I(kEditX), y = I(kEditY) - 9, max = I(kEditMaxLen);
    text_.draw(b, x, y, max, font, 5, I(kEditColour));
    if (m.at<uint8_t>(0x99c55d)) { // g_UI_Blink200
        const int cw = I(0x6d2c7c + static_cast<uint32_t>(font) * 4), ch = I(0x6d2c90 + static_cast<uint32_t>(font) * 4);
        const int cur = I(kEditCursor);
        if (cur < max)
            draw_.colored_box(cw * cur + x + ((max - static_cast<int>(std::strlen(b))) * cw >> 1), y, cw, ch, 1, false);
        else
            draw_.colored_box((max - 1) * cw + x, y, cw, ch, 1, false);
    }
}

void MainMenu::draw_scenario_texts()
{
    // MainMenuUI_DrawTexts' scenario panel. The intensity multiplier
    // (g_ColorIntensityMultiplier) is the panel's fade (iA) for the frame's texts and
    // the picture's fade times it (iP) for the entry's.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const auto t = [&](int n) { return game_.text.get(0xf, 2, n); };
    const auto cs = [&](uint32_t a) { return mem_cstr(m, a, 0x100); };
    const int saved = I(kIntensity);
    const int ia = ftol(F(kPanelAnim));
    const int ip = ftol(F(kPicFade) * F(kPanelAnim) / 100.0f);
    I(kIntensity) = ia;
    const int count = I(kListCount);
    const int hover = I(kHover);
    int race = 1;
    if (0 < count) {
        const Scenario& e = scenarios_[static_cast<std::size_t>(I(kShownScenario))];
        const float tf = static_cast<float>(static_cast<double>(ip) / 100.0);
        race = 0 < e.skirmish ? I(kSkRace) : e.race;
        if (!B(kShowScores)) {
            // the race's face (the sprite table's picture of the race) grows in
            const int wh = ftol(tf * 64.0);
            const double d = (1.0f - tf) * 32.0;
            draw_.tiled(I(0x6de654 + static_cast<uint32_t>(race) * 0x38), ftol(d), ftol(d), ftol(d + 42.0),
                        ftol(d + 340.0), wh, wh, true);
        }
    }
    text_.draw((t(1) + ":").c_str(), 0x1b8, 0x28, 0x1e, 3, 4, 1);
    text_.draw(t(2).c_str(), 0x1d9, 0x1c1, 7, 3, 7, hover == 0x15 ? 2 : 1);
    text_.draw(t(3).c_str(), 0x236, 0x1c1, 7, 3, 7, hover == 0x16 ? 2 : 1);
    for (int i = I(kScroll); i < count && i < I(kScroll) + 0x17; i++) {
        const Scenario& e = scenarios_[static_cast<std::size_t>(i)];
        int colour = 0 < e.skirmish ? 0x25 : 0x22;
        if (i == I(kSelectedScenario))
            colour = 2;
        text_.draw(e.title.c_str(), 0x1b9, (i - I(kScroll)) * 0xf + 0x46, static_cast<int>(e.title.size()), 2, 4,
                   colour);
    }
    text_.draw((t(4) + ":").c_str(), 0x28, 0x28, 0x1e, 2, 4, 0x25);
    char buf[256];
    if (0 < count) {
        const Scenario& e = scenarios_[static_cast<std::size_t>(I(kShownScenario))];
        I(kIntensity) = ip;
        text_.draw(e.title.c_str(), 100, 0x28, 0x1e, 2, 4, 0x22);
        if (!B(kShowScores))
            text_.draw(game_.text.get(0x11, 1, race + 5).c_str(), 0x2c, 0x18c, 10, 1, 5, 0x22); // g_RaceName[race]
        if (e.skirmish < 1) {
            I(kIntensity) = ia;
            text_.draw(t(B(kShowScores) ? 0xe : 0xd).c_str(), 0x163, 0x1c4, 0x1e, 2, 7, hover == 0x27 ? 2 : 0x25);
        } else {
            // the arrows; only one of a pair lit (the earlier element wins)
            const auto arrows = [&](int down, int up, uint32_t value, int lo, int hi, int xl, int xr, int y) {
                if (lo < I(value))
                    text_.draw("<-", xl, y, 5, 2, 5, hover == down ? 2 : 1);
                if (I(value) < hi)
                    text_.draw("->", xr, y, 5, 2, 5, hover == up && hover != down ? 2 : 1);
            };
            arrows(0x18, 0x19, kSkRace, 1, 8, 0x29, 0x4e, 0x19c);
            arrows(0x1a, 0x1b, kSkPlayers, 1, 7, 0x29, 0x4e, 0x1c2);
            arrows(0x1d, 0x1e, kSkDifficulty, 1, 4, 0x74, 0x99, 0x1c2);
            arrows(0x1f, 0x20, kSkPlanets, 0, 4, 0xbf, 0xe4, 0x1c2);
            arrows(0x21, 0x22, kSkTech, 0, 3, 0x10a, 0x12f, 0x1c2);
            arrows(0x23, 0x24, kSkMoney, 0, 5, 0x155, 0x17a, 0x1c2);
            arrows(0x25, 0x26, kSkPopulation, 0, 3, 0x74, 0x99, 0x18b);
            std::snprintf(buf, sizeof buf, t(5).c_str(), I(kSkPlayers) + 1);
            text_.draw(buf, 0x2c, 0x1b1, 10, 1, 5, 0x22);
            std::snprintf(buf, sizeof buf, "%s",
                          cs(kDifficultyNames + static_cast<uint32_t>(I(kSkDifficulty)) * 0x14).c_str());
            text_.draw(buf, 0x77, 0x1b1, 10, 1, 5, 0x22);
            text_.draw(t(6).c_str(), 0x77, 0x1a1, 10, 1, 5, 0x25);
            std::snprintf(buf, sizeof buf, t(7).c_str(), I(kSkPlanetCounts + static_cast<uint32_t>(I(kSkPlanets)) * 4));
            text_.draw(buf, 0xc2, 0x1b1, 10, 1, 5, 0x22);
            text_.draw((t(8) + ":").c_str(), 0xc2, 0x1a1, 10, 1, 5, 0x25);
            std::snprintf(buf, sizeof buf, t(9).c_str(),
                          cs(kTechNames + static_cast<uint32_t>(I(kSkTech)) * 0x14).c_str());
            text_.draw(buf, 0x10d, 0x1b1, 10, 1, 5, 0x22);
            text_.draw((t(10) + ":").c_str(), 0x10d, 0x1a1, 10, 1, 5, 0x25);
            std::snprintf(buf, sizeof buf, "$ %d", I(kSkMoneyValues + static_cast<uint32_t>(I(kSkMoney)) * 4));
            text_.draw(buf, 0x158, 0x1b1, 10, 1, 5, 0x22);
            text_.draw((t(0xb) + ":").c_str(), 0x158, 0x1a1, 10, 1, 5, 0x25);
            std::snprintf(buf, sizeof buf, "%s",
                          cs(kPopulationNames + static_cast<uint32_t>(I(kSkPopulation)) * 0x14).c_str());
            text_.draw(buf, 0x77, 0x170, 10, 1, 5, 0x22);
            text_.draw((t(0xc) + ":").c_str(), 0x77, 0x160, 10, 1, 5, 0x25);
        }
        I(kIntensity) = ia;
    }
    text_.draw((t(6) + ":").c_str(), 0xfa, 0x28, 0x1e, 2, 4, 0x25);
    if (0 < count) {
        const Scenario& e = scenarios_[static_cast<std::size_t>(I(kShownScenario))];
        I(kIntensity) = ip;
        text_.draw(cs(kDifficultyNames + static_cast<uint32_t>(e.difficulty) * 0x14).c_str(), 0x143, 0x28, 0x1e, 2, 4,
                   0x22);
        I(kIntensity) = ia;
        if (!B(kShowScores) || 0 < e.skirmish) {
            // the description's ten lines: the first five beside the face (and all of the
            // Skirmish entry's)
            for (int k = 0; k < 10; k++) {
                I(kIntensity) = ip;
                const int x = (k < 5 || 0 < e.skirmish) ? 0x48 : 0;
                if (!e.desc[k].empty())
                    text_.draw(e.desc[k].c_str(), x + 0x2a, 0x15a + k * 0xd, static_cast<int>(e.desc[k].size()), 2,
                               4, 0x22);
                I(kIntensity) = ia;
            }
        } else {
            // the high scores in two columns of five
            I(kIntensity) = ip;
            std::snprintf(buf, sizeof buf, t(0xf).c_str(), e.title.c_str());
            text_.draw(buf, 0x2d, 0x15a, 0x32, 3, 4, 1);
            for (int k = 0; k < 10; k++) {
                std::snprintf(buf, sizeof buf, "%02d.", k + 1);
                const int x = k < 5 ? 0x2d : 0xe1;
                const int y = (k < 5 ? k : k - 5) * 0xd + 0x19 + 0x15a;
                text_.draw(buf, x, y, 5, 2, 4, 0x22);
                if (e.scores[k] < 1)
                    text_.draw(game_.text.get(0xf, 2, 0x11).c_str(), x + 0x16, y, 10, 2, 4, 1);
                else {
                    text_.draw(e.score_names[k].c_str(), x + 0x16, y, 0x14, 2, 4, 2);
                    const std::string f = "%6d " + t(0x10);
                    std::snprintf(buf, sizeof buf, f.c_str(), e.scores[k] / 0x32);
                    text_.draw(buf, x + 0x5c, y, 0xc, 2, 4, 2);
                }
            }
            I(kIntensity) = ia;
        }
    }
    const int row = I(kSelectedScenario) - I(kScroll);
    if (0 < count && -1 < row && row < 0x17)
        draw_ui_box_type2(game_, scene_.dev(), 0x1b5, row * 0xf + 0x43, 0xa5, 0xf, 0x22);
    I(kIntensity) = saved;
}

void MainMenu::draw_net_error()
{
    // MainMenuUI_DrawNetError (0x4d0050): the network (not ported)
}


// ---- the campaign screen ----

namespace {

constexpr uint32_t kEmblemHome = 0x9d19e8;      // g_MainMenu_EmblemHome: 9 x (x, y, z, -), 0x10 apart
constexpr uint32_t kEmblemHomesSaved = 0x9d378c;
constexpr uint32_t kEmblemLift = 0x9d22f8, kEmblemLiftTarget = 0x9d368c;
constexpr uint32_t kEmblemPlace = 0x6de550;     // g_MainMenu_EmblemPlace (X, Y, Z): 3 x 0x10, data
constexpr uint32_t kCampaignLightOn = 0x9d1975, kIntroTypeTicks = 0x9d37fc;
constexpr uint32_t kFontW4 = 0x6d2c8c, kFontH4 = 0x6d2ca0;
constexpr int kHomeSubs[9] = {2, 9, 10, 0, 0xb, 0xc, 1, 0xd, 0xe}; // the races' emblem sub-objects, 3 each

} // namespace

void MainMenu::load_empire_info_text()
{
    // LoadEmpireInfoText (0x4ca330): text\fajinfo.txt; for "Empire 01" .. "03" the text
    // between the first two quotes after it goes to g_EmpireInfoText + k * 1000 (no
    // terminator written: the memory's own zeros end it). A name not found leaves the
    // search at the previous entry's place.
    Memory& m = game_.mem;
    const auto bytes = game_.data.read("text\\fajinfo.txt");
    if (!bytes)
        return;
    const std::vector<uint8_t>& b = *bytes;
    const int size = static_cast<int>(b.size());
    int prev = size;
    for (int k = 0; k < 3; k++) {
        char name[16];
        std::snprintf(name, sizeof name, "Empire %02d", k + 1);
        const int n = static_cast<int>(std::strlen(name));
        int at = prev;
        for (int i = 0; i < size - n; i++)
            if (std::memcmp(b.data() + i, name, static_cast<std::size_t>(n)) == 0) {
                at = i;
                break;
            }
        // the first quote from there (none: the name's place); the text after it up to
        // the next quote
        int q = at;
        for (int i = at; i < size - 1; i++)
            if (b[static_cast<std::size_t>(i)] == '"') {
                q = i;
                break;
            }
        int r = q + 1;
        uint32_t out = kEmpireInfoText + static_cast<uint32_t>(k) * 1000;
        while (r < size && b[static_cast<std::size_t>(r)] != '"')
            m.at<uint8_t>(out++) = b[static_cast<std::size_t>(r++)];
        prev = q + 1;
    }
}

void MainMenu::save_emblem_homes()
{
    // MainMenu_SaveEmblemHomes (0x4c2f60): once a run, the emblems' places (x 1024)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kEmblemHomesSaved))
        return;
    m.at<uint8_t>(kEmblemHomesSaved) = 1;
    for (int k = 0; k < 9; k++) {
        const Handle h = Scene::sub_object(background_, kHomeSubs[k]);
        float* home = &m.at<float>(kEmblemHome + static_cast<uint32_t>(k) * 0x10);
        for (int c = 0; c < 3; c++)
            home[c] = h ? h->pos[c] * 1024.0f : 0.0f;
    }
}

void MainMenu::reset_emblems()
{
    // MainMenu_ResetEmblems (0x4c30e0): the emblems home, opaque, unrotated
    Memory& m = game_.mem;
    for (int k = 0; k < 9; k++) {
        const Handle h = Scene::sub_object(background_, kHomeSubs[k]);
        const float* home = &m.at<float>(kEmblemHome + static_cast<uint32_t>(k) * 0x10);
        Scene::set_position(h, home[0], home[1], home[2]);
        Scene::set_transparency(h, 0.0f);
        Scene::set_rotation(h, 0, 0, 0);
    }
}

void MainMenu::build_campaign_screen()
{
    // MainMenu_BuildCampaignScreen (0x4c4880): kezdo_ (0.61) under the world at z -800,
    // in view space, flag 2 forced off, a directional light 0xdcc8c8 along -z; the three
    // races' emblems (sub-objects 2, 0, 1) each with an ambient 0x646464 light and flag
    // 0x40000 forced on; hidden; the emblems' homes saved
    Memory& m = game_.mem;
    assets_.texture_folder = "textures\\main\\";
    assets_.vector_folder = "vector\\main\\";
    background_ = scene_.create_scaled(scene_.load_model("kezdo_.xvb"), scene_.world_model(), 0.61f);
    Scene::set_position(background_, 0, 0, -800.0f);
    Scene::set_world(background_, false);
    Scene::force_off(background_, 2);
    const float dir[3] = {0, 0, -1000.0f};
    campaign_light_ = Scene::add_light(background_, 1, 0xdcc8c8, dir);
    m.at<uint8_t>(kCampaignLightOn) = 1;
    Scene::set_hidden(background_, true);
    const int subs[3] = {2, 0, 1};
    for (int i = 0; i < 3; i++) {
        const Handle h = Scene::sub_object(background_, subs[i]);
        emblem_lights_[i] = Scene::add_light(h, 0, 0x646464, nullptr);
        Scene::force_on(h, 0x40000);
    }
    Scene::set_hidden(background_, true);
    save_emblem_homes();
}

void MainMenu::place_emblem(int race, float x, float y, float z, float transparency, float out[3])
{
    // MainMenu_PlaceEmblem (0x4c3620): a race's three emblem parts at (x, y + lift, z),
    // the first 100 nearer; see-through `transparency`, hidden from 0.99999 up; race 0's
    // with flag 4 forced off. `out`: the last part's place as last drawn
    // (GetObjectProperties); another race leaves it as it was.
    Memory& m = game_.mem;
    if (race < 0 || race > 2)
        return;
    const float lift = m.at<float>(kEmblemLift);
    Handle h;
    for (int k = 0; k < 3; k++) {
        h = Scene::sub_object(background_, kHomeSubs[race * 3 + k]);
        if (race == 0)
            Scene::force_off(h, 4);
        Scene::set_position(h, x, lift + y, k == 0 ? z + 100.0f : z);
        Scene::set_transparency(h, transparency);
        Scene::set_hidden(h, !(static_cast<double>(transparency) <= 0.99999));
    }
    for (int c = 0; c < 3; c++)
        out[c] = h ? h->drawn[c] : 0.0f;
}

void MainMenu::update_race_emblems()
{
    // MainMenu_UpdateRaceEmblems (0x4c40e0), in the menu: the race elements (0xe..0x10)
    // off; the background shown on the campaign screen (the hovered race's light white,
    // the others 0x646464). While it opens the background plays its opening frames;
    // opened, the rings (3..8) are hidden, the emblems' rings turn and the emblems move:
    // the race chosen (or going back to the races) to the circle's middle and the
    // others out; the campaign starting, the race toward the camera; closing, back
    // home; else from their places to the circle, where each gets its element.
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (I(kView) != 0xf)
        return;
    disable_ui_element_range(game_, 0xe, 0x10);
    if (!background_)
        return;
    if (!B(kCampaignScreen)) {
        Scene::set_hidden(background_, true);
        return;
    }
    Scene::set_hidden(background_, false);
    const int subs[3] = {2, 0, 1};
    for (int i = 0; i < 3; i++)
        Scene::set_light_colour(Scene::sub_object(background_, subs[i]), emblem_lights_[i],
                                i == I(kHoverRace) ? 0xffffffu : 0x646464u);
    if (!B(kCampaignOpened)) {
        Scene::set_anim_frame(background_, F(kOpenFrame));
        return;
    }
    Scene::force_off(background_, 2);
    for (int i = 3; i < 9; i++)
        Scene::set_hidden(Scene::sub_object(background_, i), true);
    const float turn = 0.02f;
    Scene::add_rotation(Scene::sub_object(background_, 9), 0, 0, turn);
    Scene::add_rotation(Scene::sub_object(background_, 10), 0, 0, -turn);
    Scene::add_rotation(Scene::sub_object(background_, 0xb), 0, 0, turn);
    Scene::add_rotation(Scene::sub_object(background_, 0xc), 0, 0, -turn);
    Scene::add_rotation(Scene::sub_object(background_, 0xd), 0, 0, -turn);
    Scene::add_rotation(Scene::sub_object(background_, 0xe), 0, 0, turn);
    const auto place = [&](int i, int c) { return m.at<float>(kEmblemPlace + static_cast<uint32_t>(i) * 0x10 + c * 4); };
    const auto angle = [&](int i) {
        return static_cast<double>(F(kEmblemCircleAngle)) + static_cast<double>(i) / 3.0 * 6.283;
    };
    float drawn[3];
    if (B(kRaceChosen) || B(kBackToRaces)) {
        // The races not chosen take the z of the race placed before them; before the
        // chosen one that is the stack's colour word 0x??ffffff (its top byte not set:
        // the port takes 0)
        uint32_t garbage = 0x00ffffffu;
        float z;
        std::memcpy(&z, &garbage, 4);
        for (int i = 0; i < 3; i++) {
            const float a = static_cast<float>(static_cast<double>(F(kEmblemAnim)) / 100.0);
            const float oma = 1.0f - a;
            if (i == I(kCampaignRace)) {
                const float x = static_cast<float>(std::sin(angle(i)) * a * 230.0);
                const float y = static_cast<float>(std::cos(angle(i)) * a * 230.0);
                z = static_cast<float>((std::sin(static_cast<double>(oma) * 3.1415) * 800.0 + 700.0) * oma +
                                       static_cast<double>(a) * place(i, 2));
                place_emblem(i, x, y, z, 0.001f, drawn);
            } else {
                const float sn = static_cast<float>(std::sin(angle(i)) * 230.0);
                const float cs = static_cast<float>(std::cos(angle(i)) * 230.0);
                const float k = static_cast<float>(static_cast<double>(oma) * 5.0 + a);
                place_emblem(i, k * sn, k * cs, z, oma, drawn);
            }
        }
        return;
    }
    if (B(kCampaignStarting)) {
        const float a = static_cast<float>(static_cast<double>(F(kEmblemAnim)) / 100.0);
        const float oma = 1.0f - a;
        const float z = static_cast<float>(static_cast<double>(oma) * 700.0 + static_cast<double>(a) * 1400.0);
        place_emblem(I(kCampaignRace), 0, 0, z, a, drawn);
        return;
    }
    if (B(kCampaignClosing)) {
        for (int i = 0; i < 3; i++) {
            const float a = static_cast<float>(static_cast<double>(F(kEmblemAnim)) / 100.0);
            const float oma = 1.0f - a;
            const float sn = static_cast<float>(std::sin(angle(i)) * 230.0);
            const float cs = static_cast<float>(std::cos(angle(i)) * 230.0);
            const float x = static_cast<float>(static_cast<double>(oma) * sn * 1.5 + static_cast<double>(a) * sn);
            const float y = static_cast<float>(static_cast<double>(oma) * cs * 1.5 + static_cast<double>(a) * cs);
            const float z = static_cast<float>((std::sin(static_cast<double>(oma) * 3.1415) * 800.0 + 900.0) * oma +
                                               static_cast<double>(a) * place(i, 2));
            place_emblem(i, x, y, z, oma, drawn);
        }
        return;
    }
    for (int i = 0; i < 3; i++) {
        const float a = static_cast<float>(static_cast<double>(F(kEmblemAnim)) / 100.0);
        const float oma = 1.0f - a;
        const float x = static_cast<float>(static_cast<double>(oma) * place(i, 0) + std::sin(angle(i)) * 230.0 * a);
        const float y = static_cast<float>(static_cast<double>(oma) * place(i, 1) + std::cos(angle(i)) * a * 230.0);
        place_emblem(i, x, y, place(i, 2), 0.001f, drawn);
        // WorldToScreen of the place drawn, to 640 x 480: the race's 160 x 160 element
        const float f = scene_.focal / drawn[2];
        float sx = -f * drawn[0] + scene_.half_w;
        float sy = -f * drawn[1] + scene_.half_h;
        if (0.999 < static_cast<double>(a)) {
            sx = static_cast<float>(static_cast<double>(sx) * 639.0 / static_cast<float>(I(kScreenW) - 1));
            sy = static_cast<float>(static_cast<double>(sy) * 479.0 / static_cast<float>(I(kScreenH) - 1));
            create_ui_element(game_, i + 0xe, 0, ftol(static_cast<double>(sx) - 80.0),
                              ftol(static_cast<double>(sy) - 80.0), 0xa0, 0xa0, game_.text.get(0xf, 1, 0x17).c_str(), 0,
                              1);
            hide_ui_element(game_, i + 0xe); // HideUIElement: on
        }
    }
}

void MainMenu::type_race_intro()
{
    // MainMenu_TypeRaceIntro (0x4d0260): the glow of the typed characters fades to 0.5;
    // every second tick (not while closing) one character of the queue is typed into
    // the last of the five 50-cell lines: '\r' starts a new line, a word that does not
    // fit starts one too, spaces at a line's start are dropped; a full line scrolls the
    // lines up.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto cell = [&](int line, int j) { return kIntroText + static_cast<uint32_t>(line * 50 + j) * 8; };
    auto Q = [&](int i) -> char& { return m.at<char>(kIntroQueue + static_cast<uint32_t>(i)); };
    const auto scroll = [&] {
        for (int line = 0; line < 4; line++)
            for (int j = 0; j < 50; j++) {
                m.at<uint32_t>(cell(line, j)) = m.at<uint32_t>(cell(line + 1, j));
                m.at<uint32_t>(cell(line, j) + 4) = m.at<uint32_t>(cell(line + 1, j) + 4);
            }
        for (int j = 0; j < 50; j++) {
            m.at<char>(cell(4, j)) = ' ';
            m.at<uint32_t>(cell(4, j) + 4) = 0;
        }
    };
    const auto shift = [&](int n) {
        for (int k = 0; k < n; k++)
            Q(k) = Q(k + 1);
    };
    if (!m.at<uint8_t>(kCampaignClosing))
        I(kIntroTypeTicks)++;
    for (int line = 0; line < 5; line++)
        for (int j = 0; j < 50; j++) {
            float& g = m.at<float>(cell(line, j) + 4);
            if (m.at<char>(cell(line, j)) != ' ' && 0.5 < static_cast<double>(g))
                g = static_cast<float>(static_cast<double>(g) - 0.05);
        }
    if (I(kIntroTypeTicks) <= 1)
        return;
    I(kIntroTypeTicks) = 0;
    char c = Q(0);
    int cur = I(kIntroCursor);
    int len = I(kIntroQueueLen);
    bool skip = false;
    while (c == '\r') {
        if (len < 1) {
            skip = true;
            break;
        }
        shift(len - 1);
        c = Q(0);
        len--;
        cur = 0;
        I(kIntroCursor) = 0;
        I(kIntroQueueLen) = len;
        scroll();
    }
    if (!skip && 0 < len) {
        // the word's length: '#' pairs (colour codes) not counted
        int count = 0;
        for (int i = 0; c != ' ' && c != '\r' && i < len; i++) {
            c = Q(i + 1);
            if (c != '#' && (Q(i) != '#' || Q(i + 2) != '#'))
                count++;
        }
        char c9 = Q(0);
        if (50 - cur < count) {
            cur = 0;
            I(kIntroCursor) = 0;
            scroll();
        }
        int n = len;
        while (c9 == ' ' && (n--, cur == 0)) {
            if (len < 1)
                return;
            shift(n);
            c9 = Q(0);
            len--;
            I(kIntroQueueLen) = len;
        }
        if (0 < len) {
            I(kIntroQueueLen) = len - 1;
            m.at<char>(cell(4, cur)) = c9;
            m.at<float>(cell(4, cur) + 4) = 1.0f;
            shift(I(kIntroQueueLen));
            cur++;
            I(kIntroCursor) = cur;
        }
    }
    if (cur == 50) {
        I(kIntroCursor) = 0;
        scroll();
    }
}

void MainMenu::draw_race_intro()
{
    // MainMenu_DrawRaceIntro (0x4c3a30): the hovered race's intro, five lines of font 4
    // each centred on its last character, rising as the last line fills; each character
    // in its glow (times the emblems' animation while closing or once a race is
    // chosen); then, while typing (or blinking when done), the cursor box after the
    // last character typed, unless that was a space
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(kCampaignScreen) || I(kHoverRace) == -1 || B(kCampaignStarting))
        return;
    const int h = I(kFontH4), w = I(kFontW4);
    const int y0 = ftol(410.0 - static_cast<double>(static_cast<float>(I(kIntroCursor))) / 50.0 *
                                   static_cast<double>(static_cast<float>(h + 2)));
    const int x0 = (0x280 - w * 50) / 2;
    int centre = 0;
    for (int line = 0; line < 5; line++) {
        const uint32_t row = kIntroText + static_cast<uint32_t>(line) * 400;
        int last = 0;
        for (int j = 0; j < 50; j++)
            if (m.at<char>(row + static_cast<uint32_t>(j) * 8) != ' ')
                last = j;
        centre = ((49 - last) * w) / 2;
        for (int j = 0; j < 50; j++) {
            const uint32_t c = row + static_cast<uint32_t>(j) * 8;
            if (m.at<char>(c) == ' ')
                continue;
            I(kIntensity) = ftol(static_cast<double>(m.at<float>(c + 4)) * 100.0);
            if (B(kCampaignClosing) || B(kRaceChosen))
                I(kIntensity) = ftol(static_cast<double>(F(kEmblemAnim)) / 100.0 * static_cast<double>(I(kIntensity)));
            const char ch[2] = {m.at<char>(c), 0};
            text_.draw(ch, w * j + centre + x0, (h + 2) * line + y0, 1, 4, 4, 2);
            I(kIntensity) = 100;
        }
    }
    const int cur = I(kIntroCursor);
    if (I(kIntroQueueLen) == 0) {
        if (!B(0x99c55d)) // g_UI_Blink200
            return;
    } else if (m.at<char>(0x9d20c0 + static_cast<uint32_t>(cur) * 8) == ' ')
        return;
    if (B(kCampaignClosing) || B(kRaceChosen))
        return;
    draw_.colored_box(w * cur + centre + x0, y0 + h * 4 + 8, w / 2, h, 2, false); // DrawColoredBox_Thunk
}

void MainMenu::campaign_tick()
{
    // MenuScreens_Update's campaign screen: the hovered race's emblem lifts (and its
    // intro types); opened, the circle turns and the emblems' animation runs to its
    // target (closing: the screen ends; opening: back to the races, or the race
    // forgotten unless the campaign starts); the background's opening frames to 90
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    F(kEmblemLiftTarget) = 0.0f;
    if (I(kHoverRace) != -1) {
        type_race_intro();
        if (!B(kRaceChosen))
            F(kEmblemLiftTarget) = -50.0f;
    }
    float& lift = F(kEmblemLift);
    const float target = F(kEmblemLiftTarget);
    if (target <= lift) {
        if (target < lift && (lift = static_cast<float>(static_cast<double>(lift) - 0.3)) < target)
            lift = target;
    } else {
        lift = static_cast<float>(static_cast<double>(lift) + 0.3);
        if (target < lift)
            lift = target;
    }
    bool skip = false;
    if (B(kCampaignOpened)) {
        F(kEmblemCircleAngle) = static_cast<float>(static_cast<double>(F(kEmblemCircleAngle)) + 0.001);
        float& a = F(kEmblemAnim);
        if (F(kEmblemAnimTarget) < a && (a = static_cast<float>(static_cast<double>(a) - 0.6)) <= F(kEmblemAnimTarget)) {
            a = F(kEmblemAnimTarget);
            if (!B(kCampaignClosing))
                skip = true;
            else {
                B(kCampaignScreen) = 0;
                B(kCampaignClosing) = 0;
                reset_emblems();
                I(kRingItemCount) = 3;
                F(kZoomTarget) = 1.0f;
            }
        }
        if (!skip && a < F(kEmblemAnimTarget) &&
            F(kEmblemAnimTarget) <= (a = static_cast<float>(static_cast<double>(a) + 1.0))) {
            a = F(kEmblemAnimTarget);
            if (B(kBackToRaces)) {
                B(kBackToRaces) = 0;
                I(kRingItemCount) = 3;
            }
            if (!B(kCampaignStarting))
                I(kCampaignRace) = -1;
        }
    }
    float& open = F(kOpenFrame);
    if (open < 90.0f && 90.0 <= (open = static_cast<float>(static_cast<double>(open) + 0.3))) {
        open = 90.0f;
        B(kCampaignOpened) = 1;
    }
}

} // namespace ig2::ui

namespace ig2::ui {

void MainMenu::debug_start_tutorial(int n)
{
    Memory& m = game_.mem;
    // the tutorial: TutorialMenu cleared, the zoom out, the start screen,
    // g_MainMenu_StartTutorial with the tutorial's number (started on the way out)
    m.at<uint8_t>(kTutorialMenu) = 0;
    m.at<float>(kZoomTarget) = 6.0f;
    m.at<int32_t>(kView) = m.at<int32_t>(0x710650); // g_Startup_InitialViewMode
    m.at<uint8_t>(kUIAnim) = 1;
    m.at<uint8_t>(kStartTutorial) = 1;
    m.at<int32_t>(kTutorialNumber) = n;
}

} // namespace ig2::ui
