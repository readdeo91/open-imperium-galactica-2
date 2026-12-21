#include "ui/info.h"

#include "ui/assets.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/starmap.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/x87vec.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

// the info screen's globals (misc.c's names)
constexpr uint32_t kOpened = 0x967144;      // g_InfoUI_Opened
constexpr uint32_t kClosing = 0x96d8c0;     // g_InfoUI_Closing
constexpr uint32_t kOpenFrame = 0x96daf8;   // g_InfoUI_OpenFrame
constexpr uint32_t kOpenFrameEnd = 0x6d2124; // g_InfoUI_OpenFrameEnd (45)
constexpr uint32_t kPlayOpening = 0x6d2120; // g_InfoUI_PlayOpening
constexpr uint32_t kSceneDrawn = 0x96def0;  // g_InfoUI_SceneDrawn
constexpr uint32_t kShowCharts = 0x962080;  // g_InfoUI_ShowCharts
constexpr uint32_t kShowScenario = 0x96b614; // g_InfoUI_ShowScenarioText
constexpr uint32_t kTaxOpen = 0x96d8c1, kAutoOpen = 0x962078, kPrioOpen = 0x966b70; // the lists
constexpr uint32_t kListX = 0x6d2118, kListY = 0x6d211c, kListHover = 0x96b64c;
constexpr uint32_t kRelease = 0x961ff8;     // g_InfoUI_BudgetReleaseAnim
constexpr uint32_t kGlow = 0x96de60;        // g_InfoUI_GlowPhase
constexpr uint32_t kSlide = 0x966594;       // g_InfoUI_PanelSlide
constexpr uint32_t kLightClock = 0x967148;  // g_InfoUI_LightClock
constexpr uint32_t kShine = 0x962040, kShineSpeed = 0x96de68; // g_InfoUI_ChartShine[10], speeds
constexpr uint32_t kSelAsset = 0x96b620;    // g_InfoUI_SelectedAsset
constexpr uint32_t kScroll = 0x96714c;      // g_InfoUI_AssetListScroll
constexpr uint32_t kAssetOpen = 0x96dafc;   // g_InfoUI_AssetOpen
constexpr uint32_t kOpenRow = 0x962074;     // g_InfoUI_OpenRow
constexpr uint32_t kSelID = 0x96b610, kSelKind = 0x96de98;
constexpr uint32_t kDetailScroll = 0x96d8b0, kDetailLines = 0x96dea8;
constexpr uint32_t kReturning = 0x96de5c;   // g_InfoUI_RowReturning
constexpr uint32_t kScrolled = 0x967145, kScrolledDown = 0x96db60;
constexpr uint32_t kPressedButton = 0x96de90, kPressStart = 0x96deb4, kPressBottomed = 0x96db04, kPressDepth = 0x966b64;
constexpr uint32_t kStat = 0x96b628;        // g_InfoUI_SelectedStat
constexpr uint32_t kDragging = 0x96db61;    // g_InfoUI_BudgetDragging
constexpr uint32_t kBudgetX = 0x96b61c, kBudgetY = 0x96b618; // g_InfoUI_BudgetPointX / Y
constexpr uint32_t kDescLines = 0x966590, kDescScroll = 0x96db00;
constexpr uint32_t kAssetEmpire = 0x96de9c; // g_AssetList_EmpireID
constexpr uint32_t kTotal = 0x96b624;       // g_AssetList_TotalCount
constexpr uint32_t kSpareSet = 0x966598, kPanelSet = 0x966b78; // g_InfoUI_SparePanels_Unused, g_InfoUI_Panels
constexpr uint32_t kRow = 0x96db68;         // g_InfoUI_RowPlanetObj: the rows' records
constexpr uint32_t kButton = 0x96d8d0;      // g_InfoUI_EmpireButton: the buttons' records
constexpr uint32_t kButtonPaths = 0x6d21ac; // g_InfoUI_ButtonPaths: 4 sub-object numbers each
constexpr uint32_t kButtonSubObj = 0x6d2128; // g_InfoUI_EmpireButtonSubObj[8]
// a row's record: its lights' flag, matrices, spin and places
constexpr uint32_t kRowLightOn = 0x1c, kRowPlanetMatrix = 0x28, kRowFleetMatrix = 0x4c, kRowSpin = 0x70;
constexpr uint32_t kRowPos = 0x74, kRowHome = 0x80, kRowFront = 0x8c, kRowTarget = 0x98, kRowStep = 0xa4;

constexpr uint32_t kPlayer = 0x6d2c68, kViewMode = 0x99c008, kInitDone = 0x9903b4;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78;
constexpr uint32_t kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kHover = 0x990394, kHoverLocked = 0xa03b6c;
constexpr uint32_t kDebugOld = 0x96df30; // g_Debug_InfoOld
constexpr uint32_t kDemo = 0x99c68e;     // g_DemoMode

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

uint32_t row_rec(int row) { return kRow + static_cast<uint32_t>(row) * 0xb0; }

} // namespace

int Info::add_ambient(Handle h, uint32_t colour)
{
    // Light_AddAmbient: a removed light's slot is taken again (the original's lights
    // are records of the screen's globals)
    if (!h)
        return -1;
    for (std::size_t i = 0; i < h->lights.size(); i++)
        if (h->lights[i].type == -1) {
            h->lights[i] = Light{};
            h->lights[i].type = 0;
            h->lights[i].colour = colour;
            return static_cast<int>(i);
        }
    return scene_.add_light(h, 0, colour, nullptr);
}

void Info::set_light_colour(Handle h, int light, uint32_t colour)
{
    if (h && light >= 0 && light < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(light)].colour = colour; // Light_SetColour
}

void Info::remove_light(Handle h, int& light)
{
    if (h && light >= 0 && light < static_cast<int>(h->lights.size()))
        h->lights[static_cast<std::size_t>(light)].type = -1; // Light_Remove
    light = -1;
}

Handle Info::button_object(int button)
{
    // the background's object path of a button: 2 or 4 sub-object numbers
    // (GetSubObject's walk of g_InfoUI_ButtonPaths[button])
    Memory& m = game_.mem;
    const uint32_t p = kButtonPaths + static_cast<uint32_t>(button) * 0x10;
    Handle h = Scene::sub_object(Scene::sub_object(root_, m.at<int32_t>(p)), m.at<int32_t>(p + 4));
    if (m.at<int32_t>(p + 8) != -1)
        h = Scene::sub_object(Scene::sub_object(h, m.at<int32_t>(p + 8)), m.at<int32_t>(p + 0xc));
    return h;
}

void Info::get_asset_list()
{
    // Empire_GetAssetList (0x4ab7a0): the empire's planets, then its fleets (not those
    // with flag 0x20), that the player knows (its own all; the tutorial shows all)
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kAssetEmpire), player = m.at<int32_t>(kPlayer);
    const bool tutorial = m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198); // g_TutorialEventActive, WaitClickFlag
    assets_list_.clear();
    const int planets = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    for (int p = 1; p <= planets; p++) {
        const uint32_t P = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
        if (m.at<uint8_t>(P + 0x20) == e &&
            (e == player || m.at<int16_t>(0x96f780 + static_cast<uint32_t>(player) * 2 + static_cast<uint32_t>(p - 1) * 0x188) > 0 ||
             tutorial)) {
            assets_list_.push_back(0);
            assets_list_.push_back(p);
        }
    }
    const int fleets = m.at<int32_t>(0x993a58); // g_FleetCount
    for (int f = 1; f <= fleets; f++) {
        const uint8_t* F = game_.fleet(f);
        if (F[0x15] == e && !(F[0x52] & 0x20) && (e == player || F[0x19 + player] != 0 || tutorial)) {
            assets_list_.push_back(1);
            assets_list_.push_back(f);
        }
    }
    m.at<int32_t>(kTotal) = static_cast<int32_t>(assets_list_.size() / 2);
}

void Info::list_top_problems(int planet)
{
    // Planet_ListTopProblems (0x4ab9c0): the planet's problems 1..19 above 99999 (all
    // with the cheat), the four worst into g_Planet_TopProblems[1..4] (0x96db0c), worst
    // first; the count in g_Planet_TopProblemCount (0x96deac). Entry 0 is set to 0; the
    // entries past the count keep what they held.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const uint32_t P = 0x96f520 + static_cast<uint32_t>(planet) * 0x188;
    const auto level = [&](int k) { return I(P + 0x118 + static_cast<uint32_t>(k) * 4); };
    const auto top = [&](int i) -> int32_t& { return I(0x96db08 + static_cast<uint32_t>(i) * 4); };
    int32_t& count = I(0x96deac);
    count = 0;
    top(0) = 0;
    int end = 0; // the original's pointer: &top[count] while it is below &top[4]
    for (int k = 1; k <= 0x13; k++) {
        const int lvl = level(k);
        if (!(99999 < lvl || m.at<uint8_t>(0x99c68c)))
            continue;
        int j = count;
        if (0 < count) {
            int p = count;
            do {
                if (lvl <= level(top(p)))
                    break;
                j--;
                p--;
            } while (0 < j);
        }
        if (j + 1 < 5) {
            if (end < 4) {
                count++;
                end++;
            }
            if (j + 2 <= count) {
                int n = count - (j + 2) + 1;
                int q = end;
                do {
                    top(q) = top(q - 1);
                    q--;
                } while (--n != 0);
            }
            top(j + 1) = k;
        }
    }
}

void Info::load_row_models(int empire)
{
    // InfoUI_LoadRowModels (0x4a6f90): each row's planet (vector\info\bolygo_<row>.xvb,
    // 0.029) and flag (vector\spacewar\flag<empire>0.xvb, 0.025), turned upright, at
    // (-310, 40 + 59 row, -650), hidden; a random spin (1..10) / 100 + 0.01
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    Model* world = scene_.world_model();
    for (int row = 0; row < 4; row++) {
        const uint32_t r = row_rec(row);
        const int y = 0x28 + 0x3b * row;
        assets_.vector_folder = "vector\\info\\";
        assets_.texture_folder = "textures\\info\\";
        char name[64];
        std::snprintf(name, sizeof name, "bolygo_%d.xvb", row);
        Row& R = rows_[row];
        R.planet = scene_.create_scaled(scene_.load_model(name), world, 0.029f);
        Scene::set_world(R.planet, false);
        Scene::set_rotation(R.planet, 1.5708f, 0, 0);
        for (uint32_t k = 0; k < 3; k++) {
            const float v = k == 0 ? -310.0f : k == 1 ? static_cast<float>(y) : -650.0f;
            F(r + kRowHome + k * 4) = v;
            F(r + kRowPos + k * 4) = v;
            F(r + kRowTarget + k * 4) = v;
        }
        Scene::set_position(R.planet, F(r + kRowHome), F(r + kRowHome + 4), F(r + kRowHome + 8));
        Scene::set_hidden(R.planet, true);
        assets_.vector_folder = "vector\\spacewar\\";
        assets_.texture_folder = "textures\\spacewar\\";
        std::snprintf(name, sizeof name, "flag%d0.xvb", empire);
        R.fleet = scene_.create_scaled(scene_.load_model(name), world, 0.025f);
        Scene::set_world(R.fleet, false);
        Scene::set_rotation(R.fleet, 1.5708f, 0, 0);
        Scene::set_position(R.fleet, F(r + kRowHome), F(r + kRowHome + 4), F(r + kRowHome + 8));
        Scene::set_hidden(R.fleet, true);
        const int rnd = game_.crt.rand();
        F(r + kRowSpin) = static_cast<float>((static_cast<double>(static_cast<float>(rnd % 10)) + 1.0) / 100.0 + 0.01);
        std::memcpy(&m.at<float>(r + kRowPlanetMatrix), R.planet->rot, 36); // GetObjectMatrix
        std::memcpy(&m.at<float>(r + kRowFleetMatrix), R.fleet->rot, 36);
        m.at<uint8_t>(r + kRowLightOn) = 0;
        R.light = -1;
    }
    assets_.vector_folder = "vector\\info\\";
    assets_.texture_folder = "textures\\info\\";
}

void Info::build_scene()
{
    // InfoUI_BuildScene (0x4a7490)
    Memory& m = game_.mem;
    assets_.clear_texture_cache();
    scene_.reset();
    assets_.texture_folder = "textures\\design\\screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddTintQuadObject (its rectangle is never set)
    // g_UnusedVec (30, 25, -210); the viewport is the whole screen; the camera at
    // (0, 0, 600) looking down -z
    scene_.near_z = 0.1f; // g_Render_NearZ
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f;
    scene_.half_w = (static_cast<float>(scene_.dev().width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(scene_.dev().height() - 1) * 240.0f) / 479.0f;
    const Handle top = scene_.world_object();
    ambient_light_ = scene_.add_light(top, 0, 0x1e1e1e, nullptr);
    {
        const float v[3] = {0, 0, -10.0f};
        grey_light_ = scene_.add_light(top, 1, 0x9e9e9e, v);
    }
    overlay_[1] = scene_.create_empty(world); // g_InfoUI_EmptyObject (InfoUI_EmptyCallback: nothing)
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    scene_.lod_threshold = 2400.0f; // g_Render_LodThreshold
    assets_.vector_folder = "vector\\info\\";
    assets_.texture_folder = "textures\\info\\";
    root_ = scene_.create_scaled(scene_.load_model("info.xvb"), world, 1.22f);
    Scene::set_world(root_, false);
    Scene::set_rotation(root_, 1.5708f, 0, 0);
    Scene::force_on(root_, 0x200);
    Scene::set_position(root_, 0, 15.0f, -650.0f);
    square_ = scene_.create_scaled(scene_.load_model("negyzet1.xvb"), world, 0.031f);
    Scene::set_world(square_, false);
    Scene::force_on(square_, 0x200);
    Scene::force_off(square_, 8);
    Scene::force_off(square_, 4);
    Scene::force_off(square_, 2);
    Scene::set_position(square_, 0, 15.0f, -650.0f);
    Scene::set_hidden(square_, true);
    hexagon_ = scene_.create_scaled(scene_.load_model("hszog0.xvb"), world, 0.03f);
    Scene::set_world(hexagon_, false);
    Scene::set_position(hexagon_, 0, 0, -2650.0f);
    assets_.texture_folder = "textures\\diplomac\\";
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t p = m.at<uint32_t>(0x6d2148 + i * 4); // g_InfoUI_DiplomacyTextureFiles
        diplomacy_textures_[i] = assets_.load_texture(mem_cstr(m, p, 64));
    }
    assets_.texture_folder = "textures\\info\\";
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t p = m.at<uint32_t>(0x6d218c + i * 4); // g_InfoUI_ButtonTextureFiles
        button_textures_[i] = assets_.load_texture(mem_cstr(m, p, 64));
    }
    // the empire buttons: background 3 / the button's object / 1 / 0, with its race's
    // texture ((&g_InfoUI_SelectedStat)[race]: the diplomacy textures less one); both
    // nearly clear, the group (/ 1) hidden
    for (int e = 1; e <= 8; e++) {
        const Handle sub2 = Scene::sub_object(Scene::sub_object(root_, 3), m.at<int32_t>(kButtonSubObj + static_cast<uint32_t>(e - 1) * 4));
        const Handle sub = Scene::sub_object(sub2, 1);
        const Handle b = Scene::sub_object(sub, 0);
        buttons_[e].obj = b;
        buttons_[e].sel_light = -1;
        buttons_[e].light = -1;
        const int race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e)); // g_Empire_Race
        Scene::set_texture(b, race >= 1 && race <= 8 ? diplomacy_textures_[race - 1] : nullptr);
        Scene::force_on(sub, 0x40000);
        Scene::set_transparency(sub, 0.01f);
        Scene::set_transparency(b, 0.01f);
        Scene::set_hidden(sub, true);
    }
    {
        const Handle sub = Scene::sub_object(root_, 1);
        for (int i : {0x12, 0x13, 0xe, 0x11, 0x10, 0xf})
            Scene::set_hidden(Scene::sub_object(sub, i), true);
    }
    load_row_models(1);
    overlay_[3] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[3]->callback = [this] { top_bar_.draw_status_icons(); };
    lists_object_ = scene_.create_empty(world);
    lists_object_->callback = [this] { draw_lists(); };
    {
        const float v[3] = {200.0f, 0, -650.0f};
        orange_light_ = scene_.add_light(root_, 1, 0x7f5d00, v);
        blue_light_ = scene_.add_light(top, 1, 0x4e7f, v);
    }
    m.at<int32_t>(kPressedButton) = -1;
    m.at<uint8_t>(kPressStart) = 0;
    m.at<uint8_t>(kPressBottomed) = 0;
    assets_.texture_folder = "textures\\starmap\\";
    for (uint32_t i = 0; i < 9; i++) {
        const uint32_t p = m.at<uint32_t>(0x6d2168 + i * 4); // g_InfoUI_PlanetTextureFiles
        planet_textures_[i] = assets_.load_texture(mem_cstr(m, p, 64));
    }
    for (uint32_t e = 0; e < 9; e++) { // the buttons' light flags
        m.at<uint8_t>(kButton + e * 0x3c + 8) = 0;
        m.at<uint8_t>(kButton + e * 0x3c + 9) = 0;
        m.at<uint8_t>(kButton + e * 0x3c + 10) = 0;
    }
    overlay_[4] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[4]->callback = [this] { prims_.draw_layer(2); };
    texts_object_ = scene_.create_empty(world);
    texts_object_->callback = [this] { draw_texts(); };
    overlay_[5] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[5]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[6] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[6]->callback = [this] { prims_.draw_layer(3); };
    built_ = true;
}

void Info::remove_overlay_objects()
{
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(lists_object_);
    Scene::unregister(texts_object_);
}

void Info::enter()
{
    // InfoUI_EnterScreen (0x4ade50)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    I(0x96dee0) = 1; // g_InfoOld_SelectedRow
    I(0x96dedc) = 2; // g_InfoOld_SelectedColumn
    B(kInitDone) = 1;
    B(kAssetOpen) = 0;
    B(kShowScenario) = 0;
    B(kShowCharts) = 1;
    B(kReturning) = 0;
    I(0x96db5c) = 0; // g_InfoUI_ChartOffset_AlwaysZero
    build_scene();
    I(kAssetEmpire) = I(kPlayer);
    get_asset_list();
    F(0x966b68) = static_cast<float>(I(kBudgetX)); // g_InfoUI_BudgetMarkX_Unused
    I(kStat) = 0;
    F(0x966b6c) = static_cast<float>(I(kBudgetY));
    Scene::set_position(hexagon_, static_cast<float>(static_cast<double>(static_cast<float>(I(kBudgetX))) * 4.5 - 1438.0),
                        static_cast<float>(static_cast<double>(static_cast<float>(I(kBudgetY))) * 4.5 - 1050.0), -2650.0f);
    F(kGlow) = 0.0f;
    const int setup = I(0x96e328); // g_SetUpViewMode: the view it came from
    if (setup == 10 || setup == 1 || setup == 0xd)
        B(kPlayOpening) = 0;
    else
        B(kPlayOpening) = B(0x6d2c64); // g_Option_KellKinyitasDefault
    // g_InfoUI_EnteredFromView5_NeverRead
    B(0x96dee8) = (I(0x9f3d04) == 5 && setup == 10) || (setup == 1 && I(0x941d80) == 5) || (setup == 0xd && I(0x990b04) == 5);
    B(kOpened) = B(kPlayOpening) == 0;
    B(kTaxOpen) = 0;
    B(kAutoOpen) = 0;
    B(kPrioOpen) = 0;
    I(kListHover) = -1;
    F(kSlide) = 0.0f;
    B(kClosing) = 0;
    F(kOpenFrame) = 0.0f;
    B(kSceneDrawn) = 0;
    B(kShowScenario) = 0;
    if (B(kOpened)) {
        F(kOpenFrame) = 45.0f;
        F(kSlide) = 100.0f;
    }
    B(kScrolled) = 0;
    for (uint32_t i = 0; i < 10; i++) {
        F(kShine + i * 4) = 0.0f;
        F(kShineSpeed + i * 4) = static_cast<float>(game_.crt.rand() % 400 + 200);
    }
    prims_.set_reset(kSpareSet);
    prims_.set_reset(kPanelSet);
    if (B(kDemo))
        game_.not_ported("info screen: the demo mode (DemoMode_ShowModel)");
    init_game_variables(game_);
    B(kDragging) = 0;
    B(kInitDone) = B(kPlayOpening);
    F(kRelease) = 100.0f;
}

void Info::enter2()
{
    // InfoUI_EnterStep2 (0x4af9b0)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kDebugOld))
        game_.not_ported("info screen: the old info screen (g_Debug_InfoOld)");
    m.at<int32_t>(0xa03b84) = 0x25; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0;    // g_UI_MaskResource
    const auto t = [&](int c) { return game_.text.get(9, 1, c).c_str(); };
    int n = 1;
    for (uint32_t i = 0; i < 8; i++, n++) // the empire buttons, with the race names (g_RaceName_Array)
        create_ui_element(game_, n, 0, m.at<int32_t>(0x6d20d8 + i * 4) - 2, 0x30, 0x32, 0x4f,
                          game_.text.get(0x11, 1, static_cast<int>(i) + 6).c_str(), 0, 1);
    int rows = 0;
    if (n < 0xd) {
        rows = 0xd - n;
        for (int y = 0xf9; n < 0xd; n++, y += 0x38) // the four rows
            create_ui_element(game_, n, 0, 0x3c, y, 200, 0x35, t(1), 0, 1);
    }
    create_ui_element(game_, n, 0, 0x3c, 0xf9, 200, rows * 0x38, t(2), 0, 1); // 0xd: the details (close)
    create_ui_element(game_, n + 1, 0, 0x24c, 0x1ae, 0x2d, 0x14, t(3), 0, 1); // 0xe: the charts
    create_ui_element(game_, n + 2, 0, 0x15e, 0x1ae, 0x2d, 0x14, t(4), 0, 1); // 0xf: the scenario
    const int stat_y[5] = {0x11b, 0x136, 0x151, 0x16c, 0x187};
    for (int i = 0; i < 5; i++) // 0x10..0x19: the statistics
        create_ui_element(game_, n + 3 + i, 0, 0x15e, stat_y[i], 0x2d, 0x14, t(5 + i), 0, 1);
    for (int i = 0; i < 5; i++)
        create_ui_element(game_, n + 8 + i, 0, 0x24c, stat_y[i], 0x2d, 0x14, t(10 + i), 0, 1);
    create_ui_element(game_, n + 0xd, 0, 0x87, 0x162, 100, 0xd, t(0xf), 0, 1); // 0x1a..0x1c: tax, autobuild, priority
    create_ui_element(game_, n + 0xe, 0, 0x87, 0x170, 100, 0xd, t(0x10), 0, 1);
    create_ui_element(game_, n + 0xf, 0, 0x87, 0x17e, 100, 0xd, t(0x11), 0, 1);
    {
        // 0x1d: the budget triangle, (0x10a, ftol((s + 50) - s), 0x66, ftol(s + 50 - ((s + 50) - s) + 10))
        const double s = std::sqrt(2700.0);
        const double top = (s + 50.0) - s;
        const int h = ftol((s + 50.0) - top + 10.0);
        create_ui_element(game_, n + 0x10, 0, 0x10a, ftol(top), 0x66, h, t(0x12), 0, 1);
    }
    create_ui_element(game_, n + 0x11, 0, 0x122, 0xf7, 0x12, 0x13, t(0x13), 0, 1); // 0x1e, 0x1f: the list up, down
    create_ui_element(game_, n + 0x12, 0, 0x122, 0x1c2, 0x12, 0x13, t(0x14), 0, 1);
    create_ui_element(game_, n + 0x13, 0, 0x118, 0xd1, 100, 8, game_.text.get(0x11, 6, 0x25).c_str(), 0, 1); // 0x20: the money limit (g_MoneyShareTooltips)
    const int shown = m.at<int32_t>(kTotal) < 4 ? m.at<int32_t>(kTotal) : 4;
    create_ui_element(game_, n + 0x14, 0, 0, 0xf9, 0x37, shown * 0x38, t(0x15), 0, 1); // 0x21: the row models
    create_ui_element(game_, n + 0x15, 0, 0x122, 0x10a, 0x12, 0xcb, t(0x16), 0, 1); // 0x22: the scroll bar
    create_ui_element(game_, n + 0x16, 0, 0x26d, 0x112, 0x12, 0x13, t(0x17), 0, 1); // 0x23, 0x24: the description up, down
    create_ui_element(game_, n + 0x17, 0, 0x26d, 0x1af, 0x12, 0x13, t(0x18), 0, 1);
    create_ui_element(game_, n + 0x18, 0, 0x3c, 0xf9, 200, rows * 0x38, t(0x19), 0, 1); // 0x25: the details (back)
}

void Info::enter3()
{
    // InfoUI_UpdateControlVisibility (0x4b02a0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    if (B(kDebugOld))
        return;
    const auto t = [&](int c) { return game_.text.get(9, 1, c).c_str(); };
    show_ui_element(game_, 0xd);
    const int sel = I(kSelAsset);
    const bool own_planet = B(kAssetOpen) && sel >= 0 && sel * 2 < static_cast<int>(assets_list_.size()) &&
                            assets_list_[static_cast<std::size_t>(sel) * 2] == 0 && I(kAssetEmpire) == I(kPlayer);
    if (!own_planet)
        disable_ui_element_range(game_, 0x1a, 0x1c);
    else
        hide_ui_element_range(game_, 0x1a, 0x1c);
    if (!B(kAssetOpen)) {
        show_ui_element(game_, 0x25);
        for (int i = 0; i < 4; i++) {
            if (I(kScroll) + i < I(kTotal))
                hide_ui_element(game_, i + 9);
            else
                show_ui_element(game_, i + 9);
        }
    } else {
        hide_ui_element(game_, 0x25);
        disable_ui_element_range(game_, 9, 0xc);
    }
    const int player = I(kPlayer);
    for (int e = 1; e < 9; e++) {
        if (!B(0x99c620 + static_cast<uint32_t>(e)) || !B(0x96e78c + static_cast<uint32_t>(e + player * 0x13))) // g_EmpireActiveFlags, g_EmpireDiscoveryMatrix
            show_ui_element(game_, e);
        else
            hide_ui_element(game_, e);
    }
    if (!B(kShowCharts))
        disable_ui_element_range(game_, 0x10, 0x19);
    else
        hide_ui_element_range(game_, 0x10, 0x19);
    if (!B(kShowCharts)) {
        show_ui_element(game_, 0xf);
        create_ui_element(game_, 0xe, 0, 0x15e, 0x1ae, 0x2d, 0x14, t(3), 0, 1);
        hide_ui_element(game_, 0x23);
        hide_ui_element(game_, 0x24);
    } else {
        create_ui_element(game_, 0xe, 0, 0x24c, 0x1ae, 0x2d, 0x14, t(3), 0, 1);
        create_ui_element(game_, 0xf, 0, 0x15e, 0x1ae, 0x2d, 0x14, t(0x1a), 0, 1);
        hide_ui_element(game_, 0xf);
        show_ui_element(game_, 0x23);
        show_ui_element(game_, 0x24);
    }
    if (I(0x9d37f8) == 0) { // g_Scenario_DescriptionText
        show_ui_element(game_, 0xe);
        show_ui_element(game_, 0xf);
    }
    if (I(kAssetEmpire) == player)
        hide_ui_element(game_, 0x20);
    else
        show_ui_element(game_, 0x20);
    const int shown = (I(kTotal) < 4 ? I(kTotal) : 4) * 0x38;
    show_ui_element(game_, 0x21);
    if (B(kAssetOpen)) {
        show_ui_element(game_, 0x21);
        return;
    }
    create_ui_element(game_, 0x21, 0, 0, 0xf9, 0x37, shown, t(0x15), 0, 1);
    if (B(kAssetOpen) || !B(kOpened)) {
        show_ui_element(game_, 0x21);
        return;
    }
    if (!B(0x990a61) && !B(0x96e40c)) { // g_ViewSwitchPending, g_UI_AnimInProgress
        if (is_mouse_over_row_model()) {
            create_ui_element(game_, 0x21, 0, 0, 0xf9, 0x37, shown, t(0x15), 0, 1);
            hide_ui_element(game_, 0x21);
            return;
        }
        create_ui_element(game_, 0x21, 0, 0, 0xf9, 0x37, shown, t(0x1b), 0, 1);
    }
    hide_ui_element(game_, 0x21);
}

bool Info::is_mouse_over_row_model()
{
    // InfoUI_IsMouseOverRowModel (0x4a81f0): a row's model within (30 (W - 1) / 639)
    // of the mouse. The planet is compared in 640 x 480 units; the fleet, a bug kept,
    // in screen pixels, and a hit on it ends the search with false.
    Memory& m = game_.mem;
    const int W = scene_.dev().width(), H = scene_.dev().height();
    const float box = static_cast<float>((W * 0x1e - 0x1e) / 0x27f);
    const float mx = static_cast<float>(m.at<int32_t>(kMouseX)), my = static_cast<float>(m.at<int32_t>(kMouseY));
    for (int row = 0; row < 4; row++) {
        const int a = m.at<int32_t>(kScroll) + row;
        if (m.at<int32_t>(kTotal) <= a)
            break;
        const int kind = assets_list_[static_cast<std::size_t>(a) * 2];
        const Handle h = kind == 0 ? rows_[row].planet : rows_[row].fleet;
        if ((kind != 0 && kind != 1) || !h)
            continue;
        const float* v = h->pos; // GetObjectPosition_Fast; WorldToScreen
        const float f = scene_.focal / v[2];
        float sx = -f * v[0] + scene_.half_w, sy = -f * v[1] + scene_.half_h;
        if (kind == 0) {
            sx = (sx * 639.0f) / static_cast<float>(W - 1);
            sy = (sy * 479.0f) / static_cast<float>(H - 1);
        }
        if (sx - box < mx && mx < box + sx && sy - box < my && my < box + sy)
            return kind == 0;
    }
    return false;
}

bool Info::object_clicked_near(Handle h, int w, int hh, bool left)
{
    // Object_ClickedNear (0x4a80a0)(object, w, h, left): a press of that button within
    // (w, h) of the object's place on the screen (640 x 480 units)
    Memory& m = game_.mem;
    if (!h)
        return false;
    const int W = scene_.dev().width(), H = scene_.dev().height();
    const float* v = h->pos;
    const float f = scene_.focal / v[2];
    const float sx = ((-f * v[0] + scene_.half_w) * 639.0f) / static_cast<float>(W - 1);
    const float sy = ((-f * v[1] + scene_.half_h) * 479.0f) / static_cast<float>(H - 1);
    const bool button = left ? m.at<uint8_t>(kLeftDown) : m.at<uint8_t>(kRightDown);
    if (!m.at<uint8_t>(kPressed) || !button)
        return false;
    const float mx = static_cast<float>(m.at<int32_t>(kMouseX)), my = static_cast<float>(m.at<int32_t>(kMouseY));
    return sx - static_cast<float>(w) < mx && mx < static_cast<float>(w) + sx && sy - static_cast<float>(hh) < my &&
           my < static_cast<float>(hh) + sy;
}

void Info::handle_row_model_clicks()
{
    // InfoUI_HandleRowModelClicks (0x4a8440): a left click on a row's planet opens the
    // starmap on it, a right click its colony; a left click on a fleet the starmap on
    // the fleet. The camera glides (SetEmpireFocus) to the current planet, a bug kept,
    // not to the clicked one.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (m.at<uint8_t>(kDebugOld) || m.at<uint8_t>(kAssetOpen))
        return;
    const auto focus = [&](float x, float y) { // SetEmpireFocus (0x5a0ec0 area, misc.c 155548)
        m.at<float>(0xaffde8) = x;  // g_Starmap_CameraTargetX
        m.at<uint8_t>(0xb821e9) = 1; // g_Starmap_CameraGliding
        m.at<float>(0xb0d8cc) = -y; // g_Starmap_CameraTargetY
        I(0xb0e25c) = 8;            // g_Starmap_CameraGlideTicks
        m.at<float>(0xb47cf0) = m.at<float>(0x992c6c); // the zoom, rotation and tilt targets
        m.at<float>(0xad4214) = m.at<float>(0x990b00);
        m.at<float>(0xb80b5c) = m.at<float>(0x993f00);
    };
    for (int row = 0; row < 4; row++) {
        const int a = I(kScroll) + row;
        if (I(kTotal) <= a)
            return;
        const int kind = assets_list_[static_cast<std::size_t>(a) * 2];
        const int id = assets_list_[static_cast<std::size_t>(a) * 2 + 1];
        if (kind == 0) {
            if (object_clicked_near(rows_[row].planet, 0x14, 0x14, true)) {
                I(0x98fd50) = 2; // g_RequestedViewMode
                I(0x999f5c) = 1; // g_Starmap_CurrentViewMode
                I(0x96df64) = id; // g_Starmap_TargetPlanetID
                const uint32_t P = 0x96f520 + static_cast<uint32_t>(I(0x982960)) * 0x188;
                focus(m.at<float>(P + 0x18), m.at<float>(P + 0x1c));
            }
            if (object_clicked_near(rows_[row].planet, 0x14, 0x14, false)) {
                I(0x98fd50) = 3;
                I(0x999f5c) = 1;
                I(0x96df64) = id;
            }
        } else if (kind == 1 && object_clicked_near(rows_[row].fleet, 0x14, 0x14, true)) {
            I(0x98fd50) = 2;
            I(0x999f5c) = 2;
            m.at<uint8_t>(0x824a60) = 1; // g_UI_RefreshNeeded
            I(0x990c24) = id; // g_Starmap_CurrentFleet
            const uint8_t* F = game_.fleet(id);
            float x, y;
            std::memcpy(&x, F + 0x30, 4);
            std::memcpy(&y, F + 0x34, 4);
            focus(x, y);
        }
    }
}

void Info::place_row_models()
{
    // InfoUI_PlaceRowModels (0x4a85c0): the rows' models hidden, then those of the
    // shown assets placed, turned and textured; while a row is open the others fade
    // out as it moves (and it fades a little itself)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    if (!m.at<uint8_t>(kOpened))
        return;
    for (Row& R : rows_) {
        Scene::set_hidden(R.planet, true);
        Scene::set_hidden(R.fleet, true);
    }
    if (m.at<uint8_t>(kDebugOld) || m.at<uint8_t>(kClosing))
        return;
    const bool open = m.at<uint8_t>(kAssetOpen) != 0;
    const int open_row = I(kOpenRow);
    const auto fade = [&](uint32_t r) -> float {
        const float home = F(r + kRowHome), target = F(r + kRowTarget), pos = F(r + kRowPos), front = F(r + kRowFront);
        if (home < target)
            return static_cast<float>((static_cast<double>(pos) - home) / (static_cast<double>(target) - home));
        if (target == home)
            return static_cast<float>(1.0 - (static_cast<double>(front) - pos) / (static_cast<double>(front) - home));
        return 0.0f;
    };
    for (int row = 0; row < 4; row++) {
        const int a = I(kScroll) + row;
        if (I(kTotal) <= a)
            return;
        const uint32_t r = row_rec(row);
        float t = 0.0f;
        if (row == open_row) {
            if (open) {
                t = static_cast<float>(fade(r) - 0.3);
                if (t < 0.01f)
                    t = 0.01f;
            }
        } else if (open) {
            t = fade(row_rec(open_row));
        }
        const int kind = assets_list_[static_cast<std::size_t>(a) * 2];
        Handle h;
        if (kind == 0) {
            h = rows_[row].planet;
            std::memcpy(h->rot, &m.at<float>(r + kRowPlanetMatrix), 36); // Object_SetRotationMatrix
            if (!open || a == I(kSelAsset) || t < 0.99f) {
                Scene::set_hidden(h, false);
                const int id = assets_list_[static_cast<std::size_t>(a) * 2 + 1];
                const int surface = m.at<uint8_t>(0x96f520 + static_cast<uint32_t>(id) * 0x188 + 0x22);
                Scene::set_texture(Scene::sub_object(h, 0), surface >= 1 && surface <= 9 ? planet_textures_[surface - 1] : nullptr);
            }
        } else if (kind == 1) {
            h = rows_[row].fleet;
            std::memcpy(h->rot, &m.at<float>(r + kRowFleetMatrix), 36);
            if (!open || a == I(kSelAsset) || t < 0.99f)
                Scene::set_hidden(h, false);
        } else {
            continue;
        }
        Scene::set_transparency(h, t);
        Scene::set_position(h, F(r + kRowPos), F(r + kRowPos + 4), F(r + kRowPos + 8));
    }
}

void Info::spin_row_models()
{
    // InfoUI_SpinRowModels (0x4a8860): each shown row's planet or flag matrix turned by
    // its spin / 8 (ComposeRotationMatrix in place)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kDebugOld) || m.at<uint8_t>(kClosing))
        return;
    for (int row = 0; row < 4; row++) {
        const int a = m.at<int32_t>(kScroll) + row;
        if (m.at<int32_t>(kTotal) <= a)
            return;
        const int kind = assets_list_[static_cast<std::size_t>(a) * 2];
        const uint32_t r = row_rec(row);
        if (kind != 0 && kind != 1)
            continue;
        float* mat = &m.at<float>(r + (kind == 0 ? kRowPlanetMatrix : kRowFleetMatrix));
        float in[9], out[9];
        std::memcpy(in, mat, sizeof in);
        compose_rotation(in, out, m.at<float>(r + kRowSpin) / 8.0f, 0.0f);
        std::memcpy(mat, out, sizeof out);
    }
}

void Info::shift_row_rotations(bool down)
{
    // InfoUI_ShiftRowRotations (0x4a88e0): the rows' matrices and spins move with the
    // list's scroll (up: each row takes the one above's, the first the last's; down:
    // the one below's, the last the first's)
    Memory& m = game_.mem;
    const auto copy = [&](int to, int from) {
        const uint32_t t = row_rec(to), f = row_rec(from);
        std::memmove(&m.at<float>(t + kRowPlanetMatrix), &m.at<float>(f + kRowPlanetMatrix), 36);
        std::memmove(&m.at<float>(t + kRowFleetMatrix), &m.at<float>(f + kRowFleetMatrix), 36);
        m.at<float>(t + kRowSpin) = m.at<float>(f + kRowSpin);
    };
    const int keep = down ? 0 : 3;
    float pm[9], fm[9];
    std::memcpy(pm, &m.at<float>(row_rec(keep) + kRowPlanetMatrix), 36);
    std::memcpy(fm, &m.at<float>(row_rec(keep) + kRowFleetMatrix), 36);
    const float spin = m.at<float>(row_rec(keep) + kRowSpin);
    if (!down) {
        for (int i = 3; i > 0; i--)
            copy(i, i - 1);
    } else {
        for (int i = 0; i < 3; i++)
            copy(i, i + 1);
    }
    const uint32_t t = row_rec(down ? 3 : 0);
    std::memcpy(&m.at<float>(t + kRowPlanetMatrix), pm, 36);
    std::memcpy(&m.at<float>(t + kRowFleetMatrix), fm, 36);
    m.at<float>(t + kRowSpin) = spin;
}

void Info::fade_opening_parts()
{
    // InfoUI_FadeOpeningParts (0x4a7df0): the background's objects 1 / 10..13 / 0 fade
    // in over the opening's last 15 frames (0.7 before, 1 after: hidden above 0.99)
    Memory& m = game_.mem;
    const float f = m.at<float>(kOpenFrame), end = m.at<float>(kOpenFrameEnd);
    float v;
    if (end - 15.0f <= f)
        v = f < end ? static_cast<float>(((f - 30.0) / 15.0) / 3.3333 + 0.7) : 1.0f;
    else
        v = 0.7f;
    for (int i = 10; i <= 13; i++) {
        const Handle h = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 1), i), 0);
        if (v <= 0.99f) {
            Scene::set_hidden(h, false);
            Scene::set_transparency(h, v);
        } else {
            Scene::set_hidden(h, true);
        }
    }
}

void Info::press_button_model(int button, int depth)
{
    // InfoUI_PressButtonModel (0x4a7ba0): the button's z is its rest z (a table) plus
    // depth x 3; button 13 (the list down) goes the other way
    static const float base[19] = {594.882f, 363.387f, 133.056f,  -98.439f,  -321.221f, -638.109f, 668.1f,
                                   407.482f, 148.175f, -112.444f, -363.252f, -720.005f, 907.497f,  -817.299f,
                                   -638.109f, -638.109f, -638.109f, 720.23f,  -703.135f};
    const Handle h = button_object(button);
    if (!h || button < 0 || button > 18)
        return;
    const float x = h->pos[0] * 1024.0f, y = h->pos[1] * 1024.0f;
    const float z = button == 0xd ? -817.299f - static_cast<float>(depth * 3) : static_cast<float>(depth * 3) + base[button];
    Scene::set_position(h, x, y, z);
}

void Info::highlight_stat_button()
{
    // InfoUI_HighlightStatButton (0x4a6730): the square over the chosen statistic's
    // button (buttons 0..4, 6..10 for statistics 0..9), shown unless the scenario text
    // is, glowing; button 11 hidden
    Memory& m = game_.mem;
    int b = m.at<int32_t>(kStat);
    if (4 < b)
        b++;
    const Handle h = button_object(b);
    if (!h)
        return;
    const float x = h->pos[0] * 1024.0f, y = h->pos[1] * 1024.0f, z = h->pos[2] * 1024.0f; // GetObjectProperties
    Scene::set_hidden(square_, m.at<uint8_t>(kShowScenario) != 0);
    Scene::set_position(square_, x - 1.0f, y - 3.0f, z);
    Scene::set_transparency(square_, static_cast<float>((std::sin(static_cast<double>(m.at<float>(kGlow))) + 1.0) / 4.0));
    Scene::set_hidden(button_object(11), true);
}

void Info::update_empire_lights()
{
    // InfoUI_UpdateEmpireLights (0x4a6a30): the chosen empire's button lit grey,
    // pulsing; the others red by the attitude values (0x966704.., inside the unused
    // panel set) or blue when the empire is gone
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const float phase = m.at<float>(0x966a70); // g_InfoUI_EmpireLightPhase_Unused
    for (int e = 1; e <= 8; e++) {
        if (B(kButton + static_cast<uint32_t>(e) * 0x3c + 8)) {
            remove_light(buttons_[e].obj, buttons_[e].sel_light);
            B(kButton + static_cast<uint32_t>(e) * 0x3c + 8) = 0;
        }
    }
    const int sel = m.at<int32_t>(kAssetEmpire);
    {
        const float s = static_cast<float>(std::sin(static_cast<double>(phase * 20.0)) * 127.0);
        const uint32_t c = static_cast<uint32_t>(ftol(s / 2.0f + 192.0f)) & 0xff;
        const uint32_t colour = c << 16 | c << 8 | c;
        if (sel >= 1 && sel <= 8) {
            EmpireButton& b = buttons_[sel];
            uint8_t& on = B(kButton + static_cast<uint32_t>(sel) * 0x3c + 8);
            if (!on) {
                b.sel_light = add_ambient(b.obj, colour);
                on = 1;
            } else {
                set_light_colour(b.obj, b.sel_light, colour);
            }
        }
    }
    for (int e = 1; e <= 8; e++) {
        if (e == sel)
            continue;
        EmpireButton& b = buttons_[e];
        uint8_t& on = B(kButton + static_cast<uint32_t>(e) * 0x3c + 9);
        uint32_t colour;
        if (!B(0x99c620 + static_cast<uint32_t>(e))) {
            colour = 0x3232c8;
        } else {
            int v = -0x59 - ftol(static_cast<double>(m.at<float>(0x966704 + static_cast<uint32_t>(e - 1) * 4) * -100.0f));
            if (v > 100)
                v = 100;
            else if (v < 0)
                v = 0;
            colour = static_cast<uint32_t>((v + 100) & 0xff) << 16 | static_cast<uint32_t>((100 - v / 2) & 0xff) << 8 |
                     static_cast<uint32_t>((100 - v) & 0xff);
        }
        if (!on) {
            b.light = add_ambient(b.obj, colour);
            on = 1;
        } else {
            set_light_colour(b.obj, b.light, colour);
        }
        // the button's effect polygons (DrawPolygon), as the diplomacy screen's, at the
        // button's drawn place (GetObjectProperties, WorldToScreen) in 640 x 480 units;
        // only while the empire's ring value (inside the unused panel set) is above 0
        if (B(0x99c620 + static_cast<uint32_t>(e)) && b.obj) {
            const float ring = m.at<float>(0x96668c + static_cast<uint32_t>(e - 1) * 4); // g_InfoUI_EmpireRing_Unused
            const float* p = b.obj->drawn;
            const float kk = -(scene_.focal / p[2]);
            const float px = kk * p[0] + scene_.half_w, py = kk * p[1] + scene_.half_h;
            const int W = scene_.dev().width(), H = scene_.dev().height();
            const float sx = static_cast<float>(static_cast<double>(px) * 639.0 / static_cast<float>(W - 1));
            const float sy = static_cast<float>(static_cast<double>(py) * 479.0 / static_cast<float>(H - 1));
            // (a sin() whose result is dropped, with the effects on)
            if (0.0f < ring && B(0x6ca1f8)) { // g_UIPanel_Effects
                const double period = 1.0 / (static_cast<double>(e) / 8.0 + 1.0);
                const float t = static_cast<float>(std::fmod(static_cast<double>(phase), period) * 2.0);
                const int x = ftol(static_cast<double>(sx) - 20.0), y = ftol(static_cast<double>(sy) - 37.0);
                prims_.draw_polygon(x, y, 0x28, 0x3c, 0, 0x36, 0x5a, 100, t, 0);
                prims_.draw_polygon(x, y, 0x28, 0x3c, 0, 0x36, 0x5a, 100, t, 3);
            }
        }
    }
}

void Info::update_scene()
{
    // InfoUI_UpdateScene (0x4a8ab0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(kSceneDrawn) = 1;
    place_row_models();
    if (B(kScrolled)) {
        shift_row_rotations(B(kScrolledDown) != 0);
        B(kScrolled) = 0;
    }
    float t = F(kOpenFrame) / F(kOpenFrameEnd);
    if (1.0f < t)
        t = 1.0f;
    Scene::set_transparency(hexagon_, 1.0f - t);
    handle_row_model_clicks();
    Scene::set_anim_frame(root_, F(kOpenFrame));
    const int player = I(kPlayer);
    for (uint32_t i = 0; i < 8; i++) {
        // GetSubObject(parent, out, index): the last lookup (/ 0) goes into SubObj2, so
        // the shown or hidden object is the group (background 3 / table / 1)
        const Handle h = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 3), m.at<int32_t>(kButtonSubObj + i * 4)), 1);
        Scene::set_hidden(h, B(0x96e78d + i + static_cast<uint32_t>(player) * 0x13) == 0); // g_EmpireDiscoveryMatrix_E0E1
    }
    {
        const double a = static_cast<double>(F(kLightClock) * 20.0f);
        float v[3] = {static_cast<float>(std::sin(a) * 300.0), static_cast<float>(std::cos(a) * 200.0), -650.0f};
        Scene::set_light_vector(root_, orange_light_, v);
        const double b = static_cast<double>(F(kLightClock)) * 20.0 + 1.57075;
        v[0] = static_cast<float>(std::sin(b) * 300.0);
        v[1] = static_cast<float>(std::cos(b) * 200.0);
        Scene::set_light_vector(scene_.world_object(), blue_light_, v);
    }
    fade_opening_parts();
    if (B(kOpened) && !B(kClosing)) {
        if (B(kPressStart)) {
            B(kPressStart) = 0;
            B(kPressBottomed) = 0;
            I(0x96d8b4) = I(kPressedButton); // g_InfoUI_LastPress_Unused
        }
        int32_t& depth = I(kPressDepth);
        if (I(kPressedButton) != -1) {
            if (!B(kPressBottomed)) {
                depth += 7;
                if (10 < depth)
                    depth = 10;
                press_button_model(I(kPressedButton), depth);
                if (depth == 10)
                    B(kPressBottomed) = 1;
            } else if (depth != 0) {
                depth -= 7;
                if (depth < 1) {
                    B(0x96de64) = 1; // g_InfoUI_PressDone_Unused
                    depth = 0;
                }
                press_button_model(I(kPressedButton), depth);
            }
        }
    }
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels
    highlight_stat_button();
    if (I(0x9d37f8) == 0) // no scenario description: button 5 shows texture 6
        Scene::set_texture(Scene::sub_object(button_object(5), 0), button_textures_[6]);
    {
        int c = ftol(static_cast<double>(F(kOpenFrame) / F(kOpenFrameEnd) * 128.0f));
        if (0x80 < c)
            c = 0x80;
        const uint32_t colour = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                                static_cast<uint32_t>(0xff - c) | 0xff000000u;
        draw_.fullscreen(0x34, colour); // UIImage_DrawFullscreen(0x34): the screen's picture under the scene
    }
    // the camera (SetupViewport in the build; again here for a resized window)
    scene_.half_w = (static_cast<float>(scene_.dev().width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(scene_.dev().height() - 1) * 240.0f) / 479.0f;
    scene_.render(false);
    update_empire_lights();
}

void Info::draw()
{
    // InfoUI_Draw (0x4b1110)
    if (!built_)
        return;
    get_asset_list();
    draw_panels();
    update_scene();
    game_.mem.at<int32_t>(0x6ca1f0) = 100; // g_ColorIntensityMultiplier
}

void Info::budget_drag(bool& go_on)
{
    // InfoUI_Frame's element 0x1d (0x4aeb64..0x4af5c6): the budget point dragged
    // inside the triangle (319, 50 + sqrt 2700) - (271.9, 50) - (366.1, 50); a press
    // outside it leaves the point; a right click puts it in the middle. The shares
    // are its distances to the three sides; command 0x5b.
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const bool pressed = B(kPressed) != 0;
    if (pressed && B(kLeftDown)) {
        B(kHoverLocked) = 1;
        B(kDragging) = 1;
    }
    const bool right = pressed && B(kRightDown);
    if (!B(kDragging) && !right) {
        go_on = false; // to the list command (LAB_004aeaac)
        return;
    }
    const double s = std::sqrt(2700.0);
    const double T = s + 50.0;
    const float U = static_cast<float>(T - s), Tf = static_cast<float>(s + 50.0);
    const float N = static_cast<float>(-(static_cast<double>(Tf) - static_cast<double>(U)));
    const int old_x = I(kBudgetX), old_y = I(kBudgetY);
    I(kBudgetX) = I(kMouseX);
    I(kBudgetY) = I(kMouseY);
    if (s + 50.0 < static_cast<double>(I(kMouseY)))
        I(kBudgetY) = ftol(s + 50.0);
    if (!((T - s) < static_cast<double>(I(kBudgetY))))
        I(kBudgetY) = ftol((T - s) + 1.0);
    const auto d1 = [&](float xf, float yf) {
        const float dx = 319.0f - xf, dy = Tf - yf;
        return static_cast<float>((static_cast<double>(dx) * N + static_cast<double>(dy) * 47.100006) /
                                  std::sqrt(static_cast<double>(N) * N + 2218.4106));
    };
    const auto d2 = [&](float xf, float yf) {
        const float dx = 319.0f - xf, dy = Tf - yf;
        return static_cast<float>((static_cast<double>(dx) * N - static_cast<double>(dy) * 47.100006) /
                                  std::sqrt(static_cast<double>(N) * N + 2218.4106));
    };
    bool outside = false;
    float xf = static_cast<float>(I(kBudgetX));
    const float yf = static_cast<float>(I(kBudgetY));
    if (d1(xf, yf) < 0.0f) {
        if (pressed || right) {
            I(kBudgetX) = old_x;
            I(kBudgetY) = old_y;
            outside = true;
        } else {
            while (d1(xf, yf) < 0.0f)
                xf = static_cast<float>(xf + 0.1);
            I(kBudgetX) = ftol(xf);
        }
    }
    xf = static_cast<float>(I(kBudgetX));
    const float yf2 = static_cast<float>(I(kBudgetY));
    if (0.0f < d2(xf, yf2)) {
        if (pressed || right) {
            I(kBudgetX) = old_x;
            I(kBudgetY) = old_y;
            B(kHoverLocked) = 0;
            B(kDragging) = 0;
            return; // on to element 0x1e (LAB_004af5c6)
        }
        while (0.0f < d2(xf, yf2))
            xf = static_cast<float>(xf - 0.1);
        I(kBudgetX) = ftol(xf);
    }
    if (outside) {
        B(kHoverLocked) = 0;
        B(kDragging) = 0;
        return;
    }
    if (right) {
        I(kBudgetX) = 319;
        I(kBudgetY) = ftol((T - s) + (s + s) / 5.6);
    }
    const float X = static_cast<float>(I(kBudgetX)), Y = static_cast<float>(I(kBudgetY));
    double a = static_cast<double>(d1(X, Y));
    double b = static_cast<double>(-d2(X, Y));
    const float N3 = -(U - U);
    double c = static_cast<double>(static_cast<float>(
        (static_cast<double>(271.9f - X) * N3 - static_cast<double>(U - Y) * 94.20001) /
        std::sqrt(static_cast<double>(N3) * N3 + 8873.643)));
    a = a / s;
    b = b / s;
    c = c / s;
    a = a / 1.25;
    b = b / 1.25;
    if (a < 0.03)
        a = 0.0;
    if (b < 0.03)
        b = 0.0;
    if (c < 0.03)
        c = 0.0;
    sync_multiplayer_state(game_, 0x5b, I(kPlayer), {CommandArg(c), CommandArg(b), CommandArg(a)});
    Scene::set_position(hexagon_, static_cast<float>(static_cast<double>(X) * 4.5 - 1438.0),
                        static_cast<float>(static_cast<double>(Y) * 4.5 - 1050.0), -2650.0f);
    m.at<float>(0x966b6c) = Y; // g_InfoUI_BudgetMarkY_Unused
    m.at<float>(0x966b68) = X;
}

void Info::frame()
{
    // InfoUI_Frame (0x4ae3c0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    int cmd = 0, value = 0;
    if (B(kReleased) && B(kDragging)) {
        B(kDragging) = 0;
        F(kRelease) = 0.0f;
    }
    if (B(kDebugOld))
        game_.not_ported("info screen: the old info screen's frame (g_Debug_InfoOld)");
    const auto set_row_target = [&](int row, float x, float y, float z) {
        const uint32_t r = row_rec(row);
        F(r + kRowTarget) = x;
        F(r + kRowTarget + 4) = y;
        F(r + kRowTarget + 8) = z;
        for (uint32_t k = 0; k < 3; k++)
            F(r + kRowStep + k * 4) = static_cast<float>((F(r + kRowTarget + k * 4) - F(r + kRowPos + k * 4)) / 40.0);
    };
    const auto list = [&](uint32_t open_flag, int first, int last, int command) {
        // the press-and-hold lists: shown at the mouse while the button is held, the
        // entry under the mouse taken on the release
        if (!B(open_flag) && !B(kPressed))
            return false;
        if (!B(kReleased)) {
            if (!B(open_flag)) {
                I(kListX) = I(kMouseX) + 0xc;
                I(kListY) = I(kMouseY) - 0x14;
            }
            I(kListHover) = -1;
            int y = I(kListY);
            for (int i = first; i <= last; i++, y += 0xd)
                if (I(kListX) <= I(kMouseX) && I(kMouseX) <= I(kListX) + 0x78 && y <= I(kMouseY) && I(kMouseY) < y + 0xd)
                    I(kListHover) = i;
            B(open_flag) = 1;
            B(kHoverLocked) = 1;
        }
        if (-1 < I(kListHover)) {
            // (PlayClickSound)
            cmd = command;
            value = I(kListHover);
        }
        B(open_flag) = 0;
        return true;
    };
    int hover = I(kHover);
    // 1..8: the empire shown
    if (1 <= hover && hover <= 8 && I(kAssetEmpire) != hover) {
        I(kAssetEmpire) = hover;
        I(kScroll) = 0;
        for (int row = 0; row < 4; row++) {
            Row& R = rows_[row];
            if (B(row_rec(row) + kRowLightOn)) {
                remove_light(R.planet, R.light);
                B(row_rec(row) + kRowLightOn) = 0;
            }
            Scene::unregister(R.planet);
            Scene::unregister(R.fleet);
        }
        B(kAssetOpen) = 0;
        load_row_models(I(kAssetEmpire));
        get_asset_list();
        hover = I(kHover);
    }
    // 9..12: a row opened; it flies to the front
    if (9 <= hover && hover <= 0xc && B(kPressed) && !B(kReturning)) {
        const int row = hover - 9;
        B(kAssetOpen) = 1;
        I(kSelAsset) = I(kScroll) - 9 + hover;
        I(kDetailScroll) = 0;
        const std::size_t a = static_cast<std::size_t>(I(kSelAsset)) * 2;
        I(kSelID) = a + 1 < assets_list_.size() ? assets_list_[a + 1] : 0;
        I(kSelKind) = a < assets_list_.size() ? assets_list_[a] : 0;
        I(kOpenRow) = row;
        const uint32_t r = row_rec(row);
        set_row_target(row, -43.0f, 28.0f, -150.0f);
        for (uint32_t k = 0; k < 3; k++)
            F(r + kRowFront + k * 4) = F(r + kRowTarget + k * 4);
    }
    bool goto_end = false;
    if (hover == 0xd && B(kPressed))
        B(kAssetOpen) = 0;
    if (hover == 0xe) {
        if (!B(kPressed)) {
            goto_end = true;
        } else {
            for (int i = 0; i < 6; i++)
                Scene::set_texture(Scene::sub_object(button_object(i), 0), button_textures_[i]);
            B(kShowCharts) = 1;
            B(kShowScenario) = 0;
            B(kPressStart) = 1;
            I(kPressedButton) = 0xb;
            // (PlayClickSound)
        }
    }
    bool chose_scenario = false;
    if (!goto_end && hover == 0xf) {
        if (!B(kPressed)) {
            goto_end = true;
        } else {
            for (int i = 0; i < 6; i++)
                Scene::set_texture(Scene::sub_object(button_object(i), 0), button_textures_[7]);
            B(kShowCharts) = 0;
            B(kShowScenario) = 1;
            B(kPressStart) = 1;
            I(kPressedButton) = 5;
            chose_scenario = true;
        }
    }
    if (!goto_end) {
        if (!chose_scenario && 0xe < hover && hover < 0x1a && B(kPressed)) { // 0x10..0x19: the statistic
            I(kStat) = hover - 0x10;
            B(kPressStart) = 1;
            I(kPressedButton) = 4 < I(kStat) ? hover - 0xf : I(kStat);
        }
        if (hover == 0x1a && !list(kTaxOpen, 0, 7, 8))
            goto_end = true;
    }
    if (!goto_end && hover == 0x1b) {
        const int last = (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(I(kPlayer))) != 5 ? 2 : 0) + 6;
        if (!list(kAutoOpen, 0, last, 9))
            goto_end = true;
    }
    if (!goto_end && hover == 0x1c && !list(kPrioOpen, 1, 3, 10))
        goto_end = true;
    if (!goto_end) {
        bool go_on = true;
        if (hover == 0x1d)
            budget_drag(go_on);
        if (!go_on)
            goto_end = true;
    }
    if (!goto_end) {
        if (hover == 0x1e) { // the list (or the details) up
            if (B(kPressed)) {
                if (!B(kAssetOpen)) {
                    if (0 < I(kScroll)) {
                        I(kScroll)--;
                        B(kScrolled) = 1;
                        B(kScrolledDown) = 0;
                    }
                } else if (0 < I(kDetailScroll)) {
                    I(kDetailScroll)--;
                }
            }
            B(kPressStart) = 1;
            I(kPressedButton) = 0xc;
        }
        if (hover == 0x1f) { // down
            if (B(kPressed)) {
                if (!B(kAssetOpen)) {
                    if (I(kScroll) < I(kTotal) - 4) {
                        I(kScroll)++;
                        B(kScrolled) = 1;
                        B(kScrolledDown) = 1;
                    }
                } else if (I(kDetailScroll) < I(kDetailLines) - 9) {
                    I(kDetailScroll)++;
                }
            }
            B(kPressStart) = 1;
            I(kPressedButton) = 0xd;
        }
        if (hover == 0x20) { // the money limit: exp of the slider's place, rounded
            double v = static_cast<double>(((I(kMouseX) * 5 - 0x578) * 0x14) / 100);
            if (v < 0.0)
                v = 0.0;
            else if (100.0 < v)
                v = 100.0;
            v = v * 2000.0;
            int limit = ftol(std::exp((v * 3.0) / 200000.0));
            limit = (limit / 100) * 100;
            if (15000 < limit)
                limit = (limit / 1000) * 1000;
            sync_multiplayer_state(game_, 0x5c, I(kPlayer), {CommandArg(static_cast<double>(limit))});
            B(kHoverLocked) = 1;
        }
        if (hover == 0x22) { // the scroll bar
            if (!B(kAssetOpen) && (B(kHoverLocked) || B(kPressed))) {
                if (I(kTotal) < 5) {
                    I(kScroll) = 0;
                } else {
                    const int range = I(kTotal) - 4;
                    const int thumb = 0x2d0 / I(kTotal);
                    const int span = 0xb4 - thumb;
                    I(kScroll) = (span / 2 + ((I(kMouseY) - thumb / 2) - 0x10a) * range) / span;
                    if (I(kScroll) < 0)
                        I(kScroll) = 0;
                    if (range <= I(kScroll))
                        I(kScroll) = range;
                }
                B(kHoverLocked) = 1;
            }
        } else {
            if (hover == 0x23) { // the description down
                if (0x10 < I(kDescLines) && I(kDescScroll) < I(kDescLines) - 0x10)
                    I(kDescScroll)++;
                B(kPressStart) = 1;
                I(kPressedButton) = 0x11;
                if (!B(kPressed))
                    goto_end = true;
            }
            if (!goto_end && hover == 0x24) { // up
                if (0x10 < I(kDescLines) && 0 < I(kDescScroll))
                    I(kDescScroll)--;
                B(kPressStart) = 1;
                I(kPressedButton) = 0x12;
                if (!B(kPressed))
                    goto_end = true;
            }
            if (!goto_end && hover == 0x25 && B(kPressed) && !B(kReturning)) { // the open row goes back
                B(kReturning) = 1;
                const int row = I(kOpenRow);
                const uint32_t r = row_rec(row);
                set_row_target(row, F(r + kRowHome), F(r + kRowHome + 4), F(r + kRowHome + 8));
            }
        }
    }
    // LAB_004aeaac: a list's entry chosen: command 0x19 (planet, 8 tax / 9 autobuild /
    // 10 priority, entry)
    if (cmd != 0) {
        const std::size_t a = static_cast<std::size_t>(I(kSelAsset)) * 2 + 1;
        sync_multiplayer_state(game_, 0x19, I(kPlayer),
                               {CommandArg(a < assets_list_.size() ? assets_list_[a] : 0), CommandArg(cmd), CommandArg(value)});
    }
}

void Info::tick()
{
    // InfoUI_Tick (0x4b1160): runs whatever the view
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int open_row = I(kOpenRow);
    F(kGlow) = static_cast<float>(F(kGlow) + 0.04);
    const int sel = I(kSelAsset);
    const std::size_t a = static_cast<std::size_t>(sel) * 2;
    if (B(kAssetOpen) && !B(0x990a61) && !B(0x96e40c) && a + 1 < assets_list_.size() &&
        (I(kSelID) != assets_list_[a + 1] || I(kSelKind) != assets_list_[a])) {
        // the open asset changed (lost, or the list moved): the row jumps home
        B(kReturning) = 0;
        B(kAssetOpen) = 0;
        const uint32_t r = row_rec(open_row);
        for (uint32_t k = 0; k < 3; k++) {
            F(r + kRowTarget + k * 4) = F(r + kRowHome + k * 4);
            F(r + kRowPos + k * 4) = F(r + kRowTarget + k * 4);
        }
    }
    spin_row_models();
    for (int row = 0; row < 4; row++) {
        const uint32_t r = row_rec(row);
        for (uint32_t k = 0; k < 3; k++) {
            float& pos = F(r + kRowPos + k * 4);
            const float target = F(r + kRowTarget + k * 4), step = F(r + kRowStep + k * 4);
            if (pos < target) {
                const float v = pos;
                pos = step + v;
                if (target <= step + v)
                    pos = target;
            } else if (target < pos) {
                const float v = pos;
                pos = step + v;
                if (step + v <= target) {
                    if (k == 0) { // back home: the row is closed
                        B(kReturning) = 0;
                        pos = target;
                        B(kAssetOpen) = 0;
                    } else {
                        pos = target;
                    }
                }
            }
        }
    }
    if (F(kRelease) < 100.0f) {
        F(kRelease) = F(kRelease) + 1.0f;
        if (100.0f < F(kRelease))
            F(kRelease) = 100.0f;
    }
    prims_.set_update(kSpareSet);
    prims_.set_update(kPanelSet);
    for (uint32_t i = 0; i < 10; i++) {
        const int v = ftol(static_cast<double>(F(kLightClock) * F(kShineSpeed + i * 4)));
        F(kShine + i * 4) = static_cast<float>((v % 0x37) << 1) - 27.0f;
    }
    F(kLightClock) = static_cast<float>(F(kLightClock) + 0.0006);
    if (B(kOpened) && F(kSlide) < 100.0f) {
        F(kSlide) = F(kSlide) + 1.0f;
        if (100.0f < F(kSlide))
            F(kSlide) = 100.0f;
    }
    float& of = F(kOpenFrame);
    const float end = F(kOpenFrameEnd);
    bool fades = true;
    if (B(kPlayOpening) && !B(kClosing) && B(kSceneDrawn) && !B(kOpened)) {
        of = static_cast<float>(of + 0.3);
        if (of < end) {
            fades = false;
        } else {
            B(kOpened) = 1;
            of = end;
            init_game_variables(game_);
            B(kInitDone) = 0;
        }
    } else if (!B(kOpened)) {
        fades = false;
    }
    if (fades && built_) {
        // the scenario text's buttons (paths 6..11) fade in over 30 frames past the
        // end, and out again when it goes
        const auto fade_buttons = [&] {
            float t = (of - end) / 30.0f;
            if (1.0f < t)
                t = 1.0f;
            else if (t < 0.0f)
                t = 0.0f;
            for (int i = 0; i < 6; i++) {
                const Handle h = button_object(6 + i);
                Scene::set_transparency(h, t);
                if (i == 5)
                    Scene::set_hidden(h, true);
            }
        };
        if (B(kSceneDrawn) && B(kShowScenario) && of < end + 30.0f) {
            fade_buttons();
            of = static_cast<float>(of + 0.3);
            if (end + 30.0f < of)
                of = end + 30.0f;
        }
        if (B(kOpened) && B(kSceneDrawn) && !B(kShowScenario) && end < of) {
            fade_buttons();
            of = static_cast<float>(of - 0.3);
            if (of < end)
                of = end;
        }
    }
    if (B(kPlayOpening) && B(kClosing)) {
        of = static_cast<float>(of - 1.2);
        if (of < 0.0f)
            of = 0.0f;
    }
}

void Info::leave()
{
    // InfoUI_LeaveScreen (0x4ae080): with the opening on, the console closes (the
    // screen drawn and the game run until its frame is back at 0, and two frames
    // more) before the view changes, unless to the messages (10), the help (1) or
    // the options (13); for those the screen is kept as the next one's background
    // (drawn and captured twice, as the original does)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kInitDone) = 1;
    const auto capture = [&] {
        B(0x99c580) = 1; // g_UI_TransitionActive
        draw();
        assets_.capture_screen_to_image(2); // UI_CaptureScreenToImage(2)
        B(0x99c580) = 0;
    };
    const int view = I(kViewMode);
    const bool kept = view == 10 || view == 1 || view == 0xd;
    if (kept)
        capture();
    for (int row = 0; row < 4; row++) {
        if (B(row_rec(row) + kRowLightOn)) {
            remove_light(rows_[row].planet, rows_[row].light);
            B(row_rec(row) + kRowLightOn) = 0;
        }
    }
    B(kPlayOpening) = B(0x6d2c64);
    if (B(kPlayOpening) && !kept) {
        if (B(kDemo))
            game_.not_ported("info screen: the demo mode (DemoMode_ShowModel)");
        I(kViewMode) = 9;
        B(kClosing) = 1;
        int at_zero = 0;
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (at_zero == 2)
                    break;
                at_zero++;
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
        I(kViewMode) = view;
    }
    if (kept)
        capture();
    const Handle top = scene_.world_object();
    remove_light(top, ambient_light_);
    remove_light(top, grey_light_);
    remove_light(root_, orange_light_);
    remove_light(top, blue_light_);
    for (int e = 1; e <= 8; e++) {
        remove_light(buttons_[e].obj, buttons_[e].sel_light);
        remove_light(buttons_[e].obj, buttons_[e].light);
    }
    init_game_variables(game_);
    B(kSceneDrawn) = 0;
    B(kInitDone) = 0;
    B(kDragging) = 0;
    B(kOpened) = 0;
    remove_overlay_objects();
    built_ = false;
}

} // namespace ig2::ui
