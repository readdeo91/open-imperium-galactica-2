// The colony screen's UI elements and mouse: ColonyUI_EnterStep2 (its elements),
// ColonyUI_EnterStep3 (which are on, the cursor), ColonyUI_Frame (a click on one)
// and Colony_GetObjectIDAtMousePosition (the scene's click), with the placement
// model of Colony_UpdateScene.
#include "ui/colony.h"

#include "ui/elements.h"
#include "ui/outbox.h"

#include "core/buildings.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

constexpr float kHalfPi = 1.57075f; // 0x3fc90e56

// the hover element numbers' ids (number + 0x1e), as UI_FindElementAtMouse gives them
constexpr int kSceneElement = 0x13 + 0x1e;

} // namespace

int Colony::group_count()
{
    const uint32_t pd = static_cast<uint32_t>(game_.mem.at<int32_t>(0x982960)) * 0x8ec;
    return game_.mem.at<int32_t>(0x788ad4 + pd); // g_GrBattle_GroupCount_Base
}

GroundUnit* Colony::group(int i)
{
    const int cur = game_.mem.at<int32_t>(0x982960);
    if (cur < 1 || i < 0)
        return nullptr;
    auto& units = game_.ground_units.at(static_cast<std::size_t>(cur - 1));
    if (static_cast<std::size_t>(i) >= units.used.size() || !units.used[static_cast<std::size_t>(i)])
        return nullptr;
    return units.units[static_cast<std::size_t>(i)].get();
}

bool Colony::selection_is_one_buildings_turrets()
{
    int building = -1;
    for (int i = 0; i < group_count(); i++) {
        GroundUnit* g = group(i);
        if (!g)
            continue;
        const uint32_t f = g->get<uint32_t>(0x188);
        if ((f & 2) || (f & 0x40000000) || (g->raw[0x18c] & 4) || !(f & 8))
            continue;
        if (!(f & 0x4000000) || (building != -1 && building != g->get<int32_t>(0x238)))
            return false;
        building = g->get<int32_t>(0x238);
    }
    return building != -1;
}

void Colony::set_status_message(const char* text)
{
    // PlayClickSound(6): not ported (sound)
    Memory& m = game_.mem;
    m.at<int32_t>(0xa9dd24) = 0; // g_StatusMessage_Ticks
    const std::size_t n = std::strlen(text);
    std::memcpy(m.ptr(0xa9db8c, static_cast<uint32_t>(n + 1)), text, n + 1); // g_StatusMessageBuffer
}

void Colony::enter2()
{
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0x1f; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0;    // g_UI_MaskResource
    const auto t = [&](int c) { return game_.text.get(3, 1, c).c_str(); };
    create_ui_element(game_, 0x1, 0, 0xb3, 0x1bb, 0x1f, 0x1f, t(1), 1, 1);   // repair
    create_ui_element(game_, 0x2, 0, 0xd4, 0x1bb, 0x1f, 0x1f, t(2), 1, 1);   // demolish
    create_ui_element(game_, 0x3, 0, 0x1b8, 0x14, 0xb9, 0x97, "", 1, 0);     // the selection's panel
    create_ui_element(game_, 0x4, 0, 0, 0x1a8, 0xa6, 0x38, t(3), 0, 1);      // the planet's name
    create_ui_element(game_, 0x5, 0, 0x20a, 0x16a, 100, 100, t(4), 0, 1);    // the minimap
    create_ui_element(game_, 0x6, 0, 0x19, 0x27, 0x91, 99, t(5), 0, 1);      // the build list
    create_ui_element(game_, 0x7, 0, 0x10, 0x14, 0xa3, 0x7c, "", 0, 0);
    create_ui_element(game_, 0x8, 0, 0x1b8, 0x87, 0x3c, 0x19, t(6), 1, 1);
    create_ui_element(game_, 0x9, 0, 0x17c, 0x46, 0xb4, 100, "", 0, 0);
    create_ui_element(game_, 0xa, 0, 0x1bb, 0x1bb, 0x1f, 0x1f, t(7), 1, 1);
    create_ui_element(game_, 0xb, 0, 0x158, 0x1bb, 0x1f, 0x1f, t(8), 1, 1);  // air strike
    create_ui_element(game_, 0xc, 0, 0x179, 0x1bb, 0x1f, 0x1f, t(9), 1, 1);  // laser strike
    create_ui_element(game_, 0xd, 0, 0xf5, 0x1bb, 0x1f, 0x1f, t(10), 1, 1);
    create_ui_element(game_, 0xe, 0, 0x116, 0x1bb, 0x1f, 0x1f, t(0xb), 1, 1);
    create_ui_element(game_, 0xf, 0, 0xd4, 0x1bb, 0x1f, 0x1f, t(0xc), 1, 1);  // mines
    create_ui_element(game_, 0x10, 0, 0x19a, 0x1bb, 0x1f, 0x1f, t(0xd), 1, 1); // retreat
    create_ui_element(game_, 0x11, 0, 0xf5, 0x1bb, 0x1f, 0x1f, t(0xe), 1, 1);  // off / on
    create_ui_element(game_, 0x12, 0, 0x137, 0x1bb, 0x1f, 0x1f, t(0xf), 1, 1); // stop
    create_ui_element(game_, 0x13, 0, 0, 0x14, 0x280, 0x1cc, "", 0, 0);         // the scene
    create_ui_element(game_, 0x14, 0, 400, 0x121, 100, 0x10, t(0x10), 0, 1);    // tax
    create_ui_element(game_, 0x15, 0, 0x1fa, 0x121, 0x1e, 0x10, t(0x11), 1, 1);
    create_ui_element(game_, 0x16, 0, 0x21e, 0x121, 0x14, 0x10, t(0x12), 1, 1);
    create_ui_element(game_, 0x17, 0, 0x238, 0x121, 0x14, 0x10, t(0x13), 1, 1);
    create_ui_element(game_, 0x18, 0, 400, 0x137, 100, 0x10, t(0x14), 0, 1);   // auto-build
    create_ui_element(game_, 0x19, 0, 0x1fa, 0x137, 0x1e, 0x10, t(0x15), 1, 1);
    create_ui_element(game_, 0x1a, 0, 400, 0x14d, 100, 0x10, t(0x16), 0, 1);   // priority
    create_ui_element(game_, 0x1b, 0, 0x1fa, 0x14d, 0x1e, 0x10, t(0x17), 1, 1);
    create_ui_element(game_, 0x1c, 0, 0x21e, 0x14d, 0x14, 0x10, t(0x18), 1, 1);
    create_ui_element(game_, 0x1d, 0, 0x238, 0x14d, 0x14, 0x10, t(0x19), 1, 1);
    create_ui_element(game_, 0x1e, 0, 0x140, 0x22, 300, 0x144, "", 1, 0);      // the info panel
    create_ui_element(game_, 0x1f, 0, 0, 0, 0x280, 0x1e0, t(0x1a), 1, 1);
}

void Colony::enter3()
{
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    if (B(0xbca344)) { // g_Tutorial_ColonyDisabled
        disable_ui_element_range(game_, 1, I(0xa03b84));
        return;
    }
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188, pd = static_cast<uint32_t>(cur) * 0x8ec;
    const bool own = B(0x96f540 + p188) == static_cast<uint8_t>(player);
    const bool ground_war = B(0x96f584 + p188) != 0; // g_Planet_GroundWarOn
    const int self_destruct = I(0x788c88 + pd);      // g_PlanetSelfDestructTimer_Base
    auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
    const auto rec = [&](int slot) -> BuildingRecord& { return list.at(static_cast<std::size_t>(slot)); };
    enable_ui_element(game_, 8, self_destruct != -1 && own);
    enable_ui_element(game_, 9, self_destruct != -1);
    int32_t& selected = I(0x992ccc); // g_SelectedUnit_Index
    if (!B(0x808ef2) && !B(0x990a61) && !B(0x96e40c)) { // no info panel, no switch, no animation
        bool turrets = false;
        if (selection_is_one_buildings_turrets() && own) {
            turrets = true;
            int i = 0;
            for (; i < group_count(); i++)
                if (GroundUnit* g = group(i); g && (g->get<uint32_t>(0x188) & 8))
                    break;
            if (i >= group_count())
                i = 10000; // (read past the list, as the original)
            GroundUnit* g = group(i);
            selected = g ? g->get<int32_t>(0x238) : 0;
        }
        if (selected < 1 || ground_war || !own) {
            show_ui_element(game_, 1);
            show_ui_element(game_, 2);
            show_ui_element(game_, 0x11);
        } else {
            enable_ui_element(game_, 1, rec(selected).get<int32_t>(4) > 0);
            hide_ui_element(game_, 2);
            hide_ui_element(game_, 0x11);
        }
        if (!own) {
            show_ui_element(game_, 1);
            show_ui_element(game_, 2);
            show_ui_element(game_, 0x11);
        }
        if (turrets)
            selected = 0;
        else if (0 < selected && (rec(selected).get<uint8_t>(0x19) & 0x10)) {
            show_ui_element(game_, 1);
            show_ui_element(game_, 2);
            show_ui_element(game_, 0x11);
        }
        show_ui_element(game_, 3);
        hide_ui_element(game_, 5);
        hide_ui_element(game_, 0x13);
        disable_ui_element_range(game_, 0x14, 0x1f);
    } else {
        disable_ui_element_range(game_, 1, 0x13);
        if (own)
            hide_ui_element_range(game_, 0x14, 0x1d);
        else
            disable_ui_element_range(game_, 0x14, 0x1d);
        hide_ui_element_range(game_, 0x1e, 0x1f);
    }
    hide_ui_element(game_, 4);
    // the stop button: off without a selected group of the player's; on when a selected
    // group (anyone's) moves or attacks (0x500)
    {
        bool has = false;
        for (int i = 0; i < group_count() && !has; i++)
            if (GroundUnit* g = group(i)) {
                const uint32_t f = g->get<uint32_t>(0x188);
                has = !(f & 2) && (f & 8) && g->get<int32_t>(0x194) == player;
            }
        if (!has)
            show_ui_element(game_, 0x12);
        else
            for (int i = 0; i < group_count(); i++)
                if (GroundUnit* g = group(i); g && (g->get<uint32_t>(0x188) & 8) && i != 10000 &&
                                              (g->get<uint32_t>(0x188) & 0x500)) {
                    hide_ui_element(game_, 0x12);
                    break;
                }
    }
    enable_ui_element(game_, 6, own && !ground_war && !B(0x808ef2));
    enable_ui_element(game_, 7, own && !ground_war && !B(0x808ef2));
    {
        // a working (+0x19 bit 0) building of type 0x2b
        bool on = false;
        const int used = I(0x99e2d0 + static_cast<uint32_t>(cur) * 4);
        for (int slot = 1; slot <= used; slot++) {
            if (static_cast<std::size_t>(slot) >= list.size())
                break;
            if (rec(slot).type() == 0x2b && (rec(slot).get<uint8_t>(0x19) & 1)) {
                on = own;
                break;
            }
        }
        enable_ui_element(game_, 10, on);
    }
    // the strikes: on another's planet, a group of the player's that can call one
    // (+0x1d0 bit 0x20: air, 8: laser) with something left (+0x288)
    const auto any_group = [&](auto pred) {
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && pred(*g))
                return true;
        return false;
    };
    const bool planet_owned =
        B(0x96f540 + static_cast<uint32_t>(I(0x788ae0 + pd)) * 0x188) == static_cast<uint8_t>(player); // g_PlanetData_ArrayBase
    for (const auto& [element, bit] : {std::pair<int, uint8_t>{0xb, 0x20}, {0xc, 8}})
        enable_ui_element(game_, element, !planet_owned && any_group([&, bit = bit](const GroundUnit& g) {
                                              return !(g.get<uint32_t>(0x188) & 2) && (g.raw[0x1d0] & bit) &&
                                                     g.get<int32_t>(0x194) == player && 0 < g.get<int32_t>(0x288);
                                          }));
    show_ui_element(game_, 3);
    for (const auto& [element, bit] : {std::pair<int, uint8_t>{0xd, 0x40}, {0xe, 0x80}, {0xf, 0x10}})
        enable_ui_element(game_, element, any_group([&, bit = bit](const GroundUnit& g) {
                              return (g.get<uint32_t>(0x188) & 8) && g.get<int32_t>(0x194) == player && (g.raw[0x1d0] & bit);
                          }));
    enable_ui_element(game_, 0x10, !own && ground_war);
    // the planet name's tooltip
    {
        char buf[0x50] = {};
        const auto copy = [&](const std::string& s) { std::snprintf(buf, sizeof buf, "%s", s.c_str()); };
        copy(mem_cstr(m, 0x83057c, 0x50)); // g_UI_GlobalFlag_57c (overwritten below either way)
        if (I(0x809ac0) == 0) { // g_Colony_SelectionKind
            copy(game_.text.get(3, 3, B(0x808ef2) ? 2 : 1));
            if (!B(0x99c582)) { // not a network game
                std::strncat(buf, game_.text.get(3, 3, 3).c_str(), 0x46);
                buf[0x46] = 0;
            }
        } else
            copy(game_.text.get(3, 3, 1));
        set_ui_element_text(game_, 4, buf);
    }
    if (B(0xbca330)) // g_Tutorial_DemolishDisabled
        show_ui_element(game_, 2);
    // the cursor over the scene (g_Mouse_CursorShape)
    const int at = find_ui_element_at_mouse(game_);
    int32_t& cursor = I(0xa08920);
    const int mouse_object = I(0x824be0), mouse_building = I(0x6aeaa0);
    const bool alt = B(0x982d2d), ctrl = B(0x992c70);
    if (!B(0x990a61) && !B(0x96e40c) && at == kSceneElement) {
        if (!B(0x8249e0)) { // g_Colony_OwnObjectSelected
            if (mouse_building != -1)
                cursor = 5;
            if (mouse_object != -1)
                cursor = 5;
            if (B(0x750800)) // placing
                cursor = 3;
        } else {
            bool done = false;
            if (mouse_object == -1) {
                if (mouse_building == -1) {
                    cursor = 2;
                    done = true;
                } else if (!own) {
                    cursor = alt ? 2 : 6;
                    done = true;
                }
            } else {
                if (mouse_building != -1)
                    done = true;
                else if (GroundUnit* g = group(mouse_object); g && g->get<int32_t>(0x194) != player) {
                    cursor = alt ? 2 : 6;
                    done = true;
                }
            }
            if (!done)
                cursor = ctrl ? 6 : 5;
        }
    }
    if ((I(0x83041c) == 1 || I(0x83041c) == 2) && at == kSceneElement) // a strike being aimed
        cursor = 7;
    if (I(0x99ec70) != 0 && I(0x99ec74) == cur && B(0x99c582) && !own && !B(0x789205 + static_cast<uint32_t>(player) + pd))
        for (int e : {0xb, 0xc, 0xd, 0xe, 0xf, 0x10})
            show_ui_element(game_, e);
}

bool Colony::find_placement_spot(int& x, int& y)
{
    Memory& m = game_.mem;
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(m.at<int32_t>(0x96e330)) * 0x6c; // g_BuildingModel_File
    const int w = m.at<int32_t>(bm + 0x58), h = m.at<int32_t>(bm + 0x5c);
    const auto mark = [&](int d) {
        for (int i = 0; i < group_count(); i++) {
            GroundUnit* g = group(i);
            if (!g)
                continue;
            const uint32_t f = g->get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x40000000) || (g->raw[0x18c] & 4))
                continue;
            uint8_t& c = m.at<uint8_t>(
                static_cast<uint32_t>(static_cast<int64_t>(0x77f5b0) + g->get<int32_t>(0x1a4) * 200 + g->get<int32_t>(0x1a0)));
            c = static_cast<uint8_t>(c + d);
        }
    };
    mark(8);
    const bool found = colony_grid_find_free(game_, x, y, x, y, w, h, 0x77f5b0);
    mark(-8);
    return found;
}

void Colony::update_placement()
{
    // Colony_UpdateScene (0x44f9e0): the placement model's removal, creation and move
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    uint8_t& create = B(0x808ed4); // g_Colony_PlacementModelCreate
    uint8_t& remove = B(0x824a60); // g_Colony_PlacementModelRemove
    if (!create) {
        if (remove) {
            if (placement_)
                Scene::unregister(placement_);
            placement_ = {};
            placement_light_ = -1;
            remove = 0;
        }
    } else if (remove) {
        create = 0;
        remove = 0;
    }
    // (the selection's preview model, Colony_TypeModel: not ported)
    const int type = I(0x96e330); // g_Colony_PlaceBuildingType
    const uint32_t bm = 0x6ad0cc + static_cast<uint32_t>(type) * 0x6c;
    if (create) {
        if (!remove) {
            const std::shared_ptr<Model> model = unit_model(mem_cstr(m, bm, 0x50));
            placement_ = scene_.create_unit(model, object_frame_.get(), (F(bm + 0x50) / 1024.0f) / 1000.0f);
            Scene::force_off(placement_, 0x10000);
            for (Model* lod = model.get(); lod; lod = Scene::next_level(lod)) {
                for (int i = Scene::next_sub_object(lod, "_A_", 0); i != -1; i = Scene::next_sub_object(lod, "_A_", i + 1)) {
                    Scene::set_transparency(Handle{lod, i}, 0.6f);
                    Scene::force_on(Handle{lod, i}, 8);
                }
                for (int i = Scene::next_sub_object(lod, "_B_", 0); i != -1; i = Scene::next_sub_object(lod, "_B_", i + 1)) {
                    Scene::set_texture(Handle{lod, i}, bg_texture_);
                    Scene::force_on(Handle{lod, i}, 0xc000);
                }
                for (int i = Scene::next_sub_object(lod, "_C_", 0); i != -1; i = Scene::next_sub_object(lod, "_C_", i + 1)) {
                    Scene::set_texture(Handle{lod, i}, bg_texture_);
                    Scene::force_on(Handle{lod, i}, 0xc000);
                    Scene::set_transparency(Handle{lod, i}, 0.6f);
                    Scene::force_on(Handle{lod, i}, 8);
                }
            }
            Scene::set_rotation(placement_, 0, kHalfPi, 0);
            if (type == 10) {
                Scene::force_on(placement_, 0x100);
                Scene::force_off(placement_, 1);
                Scene::force_on(placement_, 0x200);
            }
            placement_light_ = Scene::add_light(placement_, 0, 0, nullptr); // Light_AddAmbient (black)
            create = 0;
        } else {
            create = 0;
            remove = 0;
        }
    }
    if (!B(0x750800) || !placement_) // g_Colony_Placing
        return;
    if (B(0x8249f8)) { // g_Colony_MouseCellInvalid
        Scene::set_hidden(placement_, true);
        return;
    }
    Scene::set_hidden(placement_, false);
    Scene::force_on(placement_, 0x400);
    Scene::set_position(placement_, 0, 0, 0);
    const auto verts = scene_.gather_vertices(); // StartObjectIteration
    Scene::force_off(placement_, 0x400);
    Scene::set_transparency(placement_, 0.5f);
    const float W = F(0x6aea8c), H = F(0x6aea90);
    const float mx = static_cast<float>(I(0x8304c4)), my = static_cast<float>(I(0x8304c8)); // g_Colony_MousePoint
    int x = ftol(std::floor(static_cast<double>(((((W / 2.0f - mx) * 99.0f) / W) / 100.0f) * 198.0f)));
    int y = ftol(std::floor(static_cast<double>(((((H / 2.0f + my) * 99.0f) / H) / 100.0f) * 198.0f)));
    if (!find_placement_spot(x, y)) {
        B(0x8249f8) = 1;
        Scene::set_hidden(placement_, true);
        B(0x6aea94) = 0; // g_Colony_PlaceSpotFree
    }
    I(0x825fa4) = y; // g_Colony_PlaceSpotY
    I(0x827efc) = x; // g_Colony_PlaceSpotX
    const int cells_x = I(bm + 0x58), cells_y = I(bm + 0x5c);
    const float odd_x = std::fmod(static_cast<double>(cells_x), 2.0) != 0.0 ? 0.5f : 0.0f;
    const int odd_y = std::fmod(static_cast<double>(cells_y), 2.0) != 0.0 ? 1 : 0;
    const float hx = static_cast<float>(cells_x + 2) / 2.0f;
    const double hy = static_cast<double>(cells_y + 2) / 2.0;
    // the footprint's two corners in the world, their middle the model's place
    const float fx = static_cast<float>(x), fy = static_cast<float>(y), fhy = static_cast<float>(hy);
    const float oy = static_cast<float>(odd_y) * -0.5f;
    const auto wx = [&](float v) { return -((((v / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f); };
    const auto wy = [&](float v) { return (((v / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f; };
    const float a = wx((fx - hx) + odd_x), b = wy((fy - fhy) + oy);
    const float c = wx(odd_x + hx + fx), d = wy(oy + fhy + fy);
    const float py = (c + a) / 2.0f, pz = (d + b) / 2.0f;
    const float h = terrain_height_under(verts, py, pz, I(0x982960) - 1);
    Scene::set_position(placement_, h - 1.0f, py, pz);
    // the spot's colour: black when free, 0xff when taken
    const bool blocked = colony_grid_area_blocked(game_, x, y, cells_x, cells_y, 0x77f5b0);
    if (placement_light_ >= 0 && static_cast<std::size_t>(placement_light_) < placement_->lights.size())
        placement_->lights[static_cast<std::size_t>(placement_light_)].colour = blocked ? 0xffu : 0u;
    B(0x6aea94) = !blocked;
}

bool Colony::unit_screen_place(const GroundUnit& g, float out[3])
{
    // GetObjectProperties on the body (+0x160) or a turret's gun (+0x168), then
    // WorldToScreen (screen pixels; out[2] the camera's z). False where the original
    // reads nothing (a turret without a gun: it keeps what was there before)
    auto it = group_objects_.find(const_cast<GroundUnit*>(&g));
    if (it == group_objects_.end())
        return false;
    const bool turret = g.get<uint32_t>(0x188) & 0x4000000;
    Handle h = turret ? (g.raw[0x130] ? it->second.gun : Handle{}) : it->second.body;
    if (!h)
        return false;
    // (a world object's drawn place is in the scene's own units already)
    const float* p = h->drawn;
    const float k = -(scene_.focal / p[2]);
    out[0] = k * p[0] + scene_.half_w;
    out[1] = k * p[1] + scene_.half_h;
    out[2] = p[2];
    return true;
}

bool Colony::unit_hit(const GroundUnit& g, float x, float y)
{
    // GrWar_CheckCoordinateCollision (0x413ca0): (x, y) in 640x480 units within the
    // unit's circle on screen, 35 world units projected, at least 10 pixels. Both
    // coordinates are scaled by the screen's width (the original's slip). A wall
    // turret (designs 0xa1..0xa4) and a hidden unit are never hit.
    const uint32_t f = g.get<uint32_t>(0x188);
    const int design = g.get<int32_t>(0x15c);
    if ((f & 0x4000000) && 0xa0 < design && design < 0xa5)
        return false;
    if (f & 0x20)
        return false;
    float s[3];
    if (!unit_screen_place(g, s))
        return false; // the original's uninitialised place: the port says no hit
    const float w1 = static_cast<float>(scene_.dev().width() - 1);
    float r = -((scene_.focal * 35.0f) / s[2]); // Camera_ProjectCoord(35, z)
    if (r < 10.0f)
        r = 10.0f;
    const float dy = (w1 * y) / 639.0f - s[1];
    const float dx = (w1 * x) / 639.0f - s[0];
    return dy * dy + dx * dx < r * r;
}

int Colony::select_unit_target(float x, float y)
{
    // SelectUnitTarget (0x4197a0): of the live units hit at (x, y) that are the
    // player's or an ally's on this planet (the planet record's +0x8b1 + empire), the
    // one whose screen place is nearest (x, y): the mouse in 640x480 units against
    // screen pixels, as the original compares them. -1 for none.
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const int player = m.at<int32_t>(0x6d2c68);
    const uint32_t rec = 0x788954 + static_cast<uint32_t>(cur) * 0x8ec;
    int hits[100];
    int n = 0;
    for (int i = 0; i < group_count(); i++) {
        GroundUnit* g = group(i);
        if (!g || (g->get<uint32_t>(0x188) & 2) || !unit_hit(*g, x, y))
            continue;
        if (g->get<int32_t>(0x194) != player && !m.at<uint8_t>(rec + 0x8b1 + static_cast<uint32_t>(player)))
            continue;
        if (n > 99)
            break; // GameAssert "hanyjovan 100"
        hits[n++] = i;
    }
    float best = 1e15f;
    int found = -1;
    float s[3] = {0, 0, 0}; // kept from one unit to the next, as the original's stack is
    for (int k = 0; k < n; k++) {
        unit_screen_place(*group(hits[k]), s);
        const float d = (y - s[1]) * (y - s[1]) + (x - s[0]) * (x - s[0]);
        if (d < best) {
            found = hits[k];
            best = d;
        }
    }
    return found;
}

int Colony::object_at_mouse(float x, float y)
{
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188;
    const bool own = B(0x96f540 + p188) == static_cast<uint8_t>(player);
    const auto live = [](const GroundUnit& g) {
        const uint32_t f = g.get<uint32_t>(0x188);
        return !(f & 2) && !(f & 0x40000000) && !(g.raw[0x18c] & 4);
    };
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i); g && live(*g))
            g->raw[0x146] = static_cast<uint8_t>((g->get<uint32_t>(0x188) >> 3) & 1);
    // a group of the player's in a landing pod (+0x18b bit 3): the pods' orders
    const auto pod_group = [&]() {
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && (g->raw[0x18b] & 8) && (player == -1 || g->get<int32_t>(0x194) == player))
                return true;
        return false;
    };
    const int mcx = I(0x6aea98), mcy = I(0x6aea9c); // g_Colony_MouseCellX / Y
    if (B(0xa03b6a) && pod_group() && !own) {
        // a left click with pods on another's planet: a landed unit of the player's on
        // the mouse's cell is opened (GrWar_SetSelectedUnitID 0x42d790); another's there
        // lets the click go on to the right button's part; an empty cell lands the
        // first waiting unit there (GrWar_SetCameraTarget, in the core)
        bool other = false;
        for (int i = 0; i < group_count(); i++) {
            GroundUnit* g = group(i);
            if (!g || (g->get<uint32_t>(0x188) & 0x8000000) || g->get<int32_t>(0x1a0) != mcx || g->get<int32_t>(0x1a4) != mcy)
                continue;
            if (g->get<int32_t>(0x194) != player) {
                other = true;
                break;
            }
            const uint32_t f = g->get<uint32_t>(0x278);
            if (f & 1) {
                const uint32_t v = (f & 2) ? ((f & 0xffffffefu) | 8) : (f & 0xffffffe7u);
                g->set<uint32_t>(0x278, v | 0x20);
                g->set<uint32_t>(0x188, g->get<uint32_t>(0x188) & 0xfffffffdu);
            }
            B(0xa03b74) = 1; // g_Mouse_InUpdateLoop
            return 0;
        }
        if (!other) {
            grwar_land_unit(game_, cur, mcx, mcy, player);
            B(0xa03b74) = 1;
            return 0;
        }
    }
    if (B(0xa03b5d) && pod_group()) {
        // a right click: every waiting unit lands near the cell (UpdatePlanetViewPosition)
        grwar_land_troops(game_, cur, mcx, mcy, player, false);
        B(0xa03b74) = 1;
        return 0;
    }
    const int dx = I(0xa03b7c) - I(0x824bbc), dy = I(0xa03b78) - I(0x824bd0);
    const bool dragged = B(0x777028) && std::abs(dx) + std::abs(dy) >= 0x10; // g_Colony_DragSelecting
    int target = -1;
    if (!dragged) {
        target = select_unit_target(x, y);
    }
    int slot = I(0x6aeaa0) + 1; // g_Colony_MouseBuildingIdx0
    const bool alt = B(0x982d2d), ctrl = B(0x992c70), shift = B(0x98fff4);
    const int cell_x = mcx, cell_y = mcy;
    const bool cell_ok = !B(0x8249f8);
    if (B(0x830420) && B(0xa03b5d)) { // groups selected, a right click: an order
        if (B(0xa03b3b)) {
            const auto selected_send = [&](int type, std::initializer_list<int> extra) {
                for (int i = 0; i < group_count(); i++) {
                    GroundUnit* g = group(i);
                    if (!g)
                        continue;
                    const uint32_t f = g->get<uint32_t>(0x188);
                    if ((f & 2) || !(f & 8) || g->get<int32_t>(0x194) != player || (f & 4))
                        continue;
                    if (type == 0x24)
                        sync_multiplayer_state(game_, 0x24, player, {cur, i, *extra.begin()});
                    else
                        sync_multiplayer_state(game_, 0x22, player, {cur, i, *extra.begin(), *(extra.begin() + 1)});
                }
            };
            // GrWar_InitializeCombatTarget (0x41a3e0)(target) and
            // GrWar_OrderSelectedTanksMove (0x418ab0)(x, y); their PlayRaceSpeech (one
            // rand() when the speech is due): not ported (sound)
            if (GroundUnit* tg = group(target); target != -1 && tg && (tg->get<int32_t>(0x194) != player || ctrl)) {
                if (!alt) {
                    selected_send(0x24, {target});
                    return 0;
                }
                if (cell_ok && !ctrl)
                    selected_send(0x22, {cell_x, cell_y});
                return 0;
            }
            if (slot != 0 && (!own || ctrl)) {
                if (!alt) {
                    selected_send(0x24, {-slot});
                    return 0;
                }
                if (cell_ok && !ctrl)
                    selected_send(0x22, {cell_x, cell_y});
                return 0;
            }
            if (!shift) {
                if (cell_ok && !ctrl) {
                    selected_send(0x22, {cell_x, cell_y});
                    return 0;
                }
            } else {
                for (int i = 0; i < group_count(); i++) {
                    GroundUnit* g = group(i);
                    if (!g)
                        continue;
                    const uint32_t f = g->get<uint32_t>(0x188);
                    if (!(f & 2) && (f & 8))
                        sync_multiplayer_state(game_, 0x23, g->get<int32_t>(0x194),
                                               {I(0x788ae0 + static_cast<uint32_t>(cur) * 0x8ec), i, cell_x, cell_y});
                }
            }
        }
        return 0;
    }
    if (!shift && !dragged) {
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && i != target && !(g->get<uint32_t>(0x188) & 0x40000000))
                g->set<uint32_t>(0x188, g->get<uint32_t>(0x188) & ~8u);
    }
    const auto select = [&](GroundUnit& g) {
        const uint32_t f = g.get<uint32_t>(0x188);
        if (!(f & 8)) {
            g.set<uint32_t>(0xec, 0x43960000); // 300.0
            g.set<int32_t>(0xf4, -1);
            g.set<int32_t>(0xf0, 0);
        }
        g.set<uint32_t>(0x188, f | 8);
        I(0x830424) = g.get<int32_t>(0x194); // g_Colony_SelectionOwner
    };
    if (target != -1) {
        GroundUnit* g = group(target);
        if (!g)
            return 0;
        if (g->get<int32_t>(0x194) == player && (I(0x830424) == player || !B(0x830420))) {
            if (!(g->get<uint32_t>(0x188) & 0x40000000))
                select(*g);
        } else if (!shift && !(g->get<uint32_t>(0x188) & 0x40000000))
            select(*g);
        return 0;
    }
    if (I(0x992ccc) != 0) {
        int n = 0;
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && !(g->get<uint32_t>(0x188) & 2) && (g->get<uint32_t>(0x188) & 8))
                n++;
        if (group_count() > 0 && n != 0)
            I(0x992ccc) = 0;
    }
    if (slot != 0) {
        const BuildingRecord& rec = game_.buildings.at(static_cast<std::size_t>(cur)).at(static_cast<std::size_t>(slot));
        if (rec.type() >= 0x20 && rec.type() <= 0x23 && rec.get<int16_t>(8) == 0) {
            // a finished turret building: its turrets selected instead
            for (int i = 0; i < group_count(); i++) {
                GroundUnit* g = group(i);
                if (!g || !live(*g))
                    continue;
                const uint32_t f = g->get<uint32_t>(0x188);
                if ((f & 0x4000000) && g->get<int32_t>(0x238) == slot && !(f & 0x40000000))
                    select(*g);
            }
            slot = 0;
        }
    }
    return slot;
}

void Colony::frame()
{
    // ColonyUI_Frame (0x456c30)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    const int hover = I(0x990394); // g_UI_HoverElement
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188, pd = static_cast<uint32_t>(cur) * 0x8ec;
    const int mx = I(0xa03b7c), my = I(0xa03b78);
    uint8_t& placing = B(0x750800);
    uint8_t& remove = B(0x824a60);
    uint8_t& create = B(0x808ed4);
    int32_t& selected = I(0x992ccc);
    int32_t& list_hover = I(0x824a00); // g_Colony_BuildListHoverItem
    const bool pressed = B(0xa03b3b), released = B(0xa03b50), left = B(0xa03b6a), right = B(0xa03b5d);
    auto& buildings = game_.buildings.at(static_cast<std::size_t>(cur));
    const auto item_type = [&](int item) { return B(static_cast<uint32_t>(0x982d5f + item * 0x114)); }; // g_Item_BuildingType
    const auto tutorial_off = [&](int type) { return B(static_cast<uint32_t>(0xbca274 + type)) != 0; };
    const auto stop_placing = [&] {
        if (placing)
            remove = 1;
        placing = 0;
    };
    bool skip = false; // LAB_00458022
    if (hover == 1) {
        B(0x77f5ad) = 1; // g_Colony_RepairConfirmOpen
        stop_placing();
    } else if (hover == 2) {
        if (static_cast<std::size_t>(selected) < buildings.size() &&
            !(buildings[static_cast<std::size_t>(selected)].get<uint8_t>(0x19) & 0x10) && !B(0xbc8198)) {
            B(0x809acc) = 1; // g_Colony_DemolishConfirmOpen
            stop_placing();
        }
    } else {
        if (hover == 3) {
            selected = 0;
            stop_placing();
            // PlayClickSound(0)
        }
        if (hover == 4) {
            if (released || (left && right)) {
                if (left && right) {
                    if (I(0x809ac0) == 0) { // rename the planet
                        B(0x96e31c) = 1;     // g_TextEdit_Active
                        I(0x99658c) = 0x1f;  // g_TextEdit_FieldID
                        I(0x990064) = 0xf;   // MaxLen
                        I(0x992ce0) = 0x32;  // X
                        I(0x992ce4) = 0x1ab; // Y
                        I(0x993e64) = 2;     // Font
                        const uint32_t name = 0x96f520 + p188;
                        m.at<uint32_t>(0x996964) = name; // g_TextEdit_Buffer
                        I(0x990c18) = 0x22;              // Color
                        I(0x993a18) = static_cast<int32_t>(mem_cstr(m, name, 0x188).size());
                        B(0x9828ec) = 1; // ReplaceOnType
                    }
                    B(0xa03b74) = 1;
                } else if (B(0xa08924)) { // a left release: the info panel on or off
                    if (!B(0x808ef2)) {
                        B(0x808ef2) = 1;
                        selected = 0;
                        stop_placing();
                    } else
                        B(0x808ef2) = 0;
                } else if (!B(0xbc968e)) { // a right release: back to the starmap
                    // (in a running battle only with the cheats on; not while the
                    // messages screen waits for an answer)
                    const int view = I(0x99c008);
                    enum { Cheat, Check, Go, Stay } path;
                    if (view == 0xb || (view == 3 && grwar_get_winner(game_, cur) == -1))
                        path = Cheat; // LAB_0045722f
                    else if (view != 0xd)
                        path = Check; // LAB_00457239
                    else if (B(0x96f28c) || B(0x96e464)) // g_Multiplayer_MessageQueueCount, g_Planet_IsUnderInvasion
                        path = Cheat;
                    else
                        path = Go;
                    if (path == Cheat)
                        path = B(0x99c68c) ? Check : Stay; // g_CheatMode
                    if (path == Check && view == 10 && (I(0x9f3af0) != 0 || !B(0x9e30c4)))
                        path = Stay;
                    if (path != Stay)
                        I(0x98fd50) = 2; // g_RequestedViewMode
                }
            }
        } else {
            if (hover == 5) { // the minimap: glide there
                B(0x830428) = 1;
                F(0x7fa9f8) = 10.0f;
                F(0x779744) = ((static_cast<float>(0x23c - mx) / 50.0f) * F(0x6aea8c)) / 2.0f;
                F(0x77973c) = ((static_cast<float>(0x19c - my) / 50.0f) * F(0x6aea90)) / 2.0f;
                // PlayClickSound(0) on a press
                B(0xa03b6c) = 1; // g_UI_HoverLocked
            }
            if (hover == 6) {
                if ((!B(0x7f8ab0) && !pressed) || I(0x830514) != 0)
                    skip = true;
                else {
                    if (pressed)
                        I(0x830510) = I(0x99c550); // g_ColonyUI_BuildPressTime = GetTickCount()
                    if (!released) {
                        // the list open: 4 columns of 16 items (0x51..0x90) the player has
                        // (research status 5), the Antarians' four left out
                        if (!B(0x7f8ab0)) {
                            I(0x6a7df0) = mx + 0xc;
                            I(0x6a7df4) = my - 0x11;
                            B(0x7f8ab0) = 1;
                        }
                        const bool race5 = B(0x96e438 + static_cast<uint32_t>(player)) == 5;
                        const auto shown = [&](int item) {
                            return B(static_cast<uint32_t>(0x982d7d + player + item * 0x114)) == 5 && 0x50 < item && item < 0x91 &&
                                   (!race5 || (item != 0x69 && item != 0x81 && item != 0x82 && item != 0x83));
                        };
                        int row = 0;
                        I(0x6a7dfc) = 0; // rows
                        for (int item = 0x51; item < 0x91; item++) {
                            if (item % 16 == 1)
                                row = 0;
                            if (shown(item))
                                row++;
                            if (I(0x6a7dfc) < row)
                                I(0x6a7dfc) = row;
                        }
                        I(0x6a7df8) = 4; // columns
                        if (0x280 < I(0x6a7df0) + 0x1dd)
                            I(0x6a7df0) = 0xa3;
                        list_hover = -1;
                        row = 0;
                        for (int item = 0x51; item < 0x91; item++) {
                            if (item % 16 == 1)
                                row = 0;
                            if (!shown(item))
                                continue;
                            const int x0 = I(0x6a7df0) + ((item - 0x51) / 16) * 0x78;
                            const int y0 = I(0x6a7df4) + row * 0xd;
                            if (x0 <= mx && mx <= x0 + 0x72 && y0 + 0xe <= my && my < y0 + 0x1b && !tutorial_off(item_type(item)) &&
                                (count_units_of_type_on_planet(game_, cur, 1, true) != 0 || item == 0x51)) {
                                list_hover = item;
                                if (placing) {
                                    placing = 0;
                                    remove = 1;
                                }
                            }
                            row++;
                        }
                        B(0xa03b6c) = 1;
                    } else {
                        // released: a quick click (under 301 ms) picks item 0 (none)
                        if (static_cast<uint32_t>(I(0x99c550) - I(0x830510)) < 0x12d)
                            list_hover = 0;
                        if (!tutorial_off(item_type(list_hover)) &&
                            (count_units_of_type_on_planet(game_, cur, 1, true) != 0 || list_hover == 0x51 ||
                             (I(0x96e330) == 1 && list_hover == -1))) {
                            if (0 < list_hover) {
                                I(0x96e330) = item_type(list_hover); // g_Colony_PlaceBuildingType
                                if (placing)
                                    remove = 1;
                                placing = 1;
                                create = 1;
                                B(0x7f8ab0) = 0;
                                goto after_list;
                            }
                            if (!placing)
                                create = 1;
                            else
                                remove = 1;
                            placing = !placing;
                        }
                        B(0x7f8ab0) = 0;
                    }
                }
            }
        after_list:
            if (!skip) {
                if (hover == 8) {
                    sync_multiplayer_state(game_, 300, player, {cur});
                }
                if (hover == 10) {
                    sync_multiplayer_state(game_, 0x27, player, {cur});
                }
                if (hover == 0xb) {
                    if (I(0x789148 + static_cast<uint32_t>(player) * 8 + pd) != 200) // g_GrWar_AirStrikeCharge
                        skip = true;
                    else
                        I(0x83041c) = I(0x83041c) != 1; // g_UI_RefreshTimer: aiming the air strike
                }
            }
            if (!skip && hover == 0xc) {
                if (I(0x78914c + static_cast<uint32_t>(player) * 8 + pd) != 300) // g_GrWar_LaserStrikeCharge
                    skip = true;
                else
                    I(0x83041c) = I(0x83041c) != 2 ? 2 : 0;
            }
            if (!skip && (hover == 0xd || hover == 0xe) && !released) {
                // GrWar_SendDetonate (0x41d2c0)(player, kind): the selected groups of the
                // player's that can (+0x1d0 bit 0x40, 0x80); PlayRaceSpeech: not ported
                const int kind = hover - 0xd;
                for (int i = 0; i < group_count(); i++)
                    if (GroundUnit* g = group(i); g && (g->get<uint32_t>(0x188) & 8) && g->get<int32_t>(0x194) == player &&
                                                  (g->raw[0x1d0] & (kind == 0 ? 0x40 : 0x80)))
                        sync_multiplayer_state(game_, 0x12d, player, {I(0x788ae0 + pd), i, kind});
            }
            if (!skip && hover == 0xf) {
                if (released)
                    skip = true;
                else {
                    // the mines: on for all when none lays them, else off
                    bool laying = false, idle = false;
                    const auto mine_group = [&](GroundUnit& g) {
                        return (g.get<uint32_t>(0x188) & 8) && g.get<int32_t>(0x194) == player && (g.raw[0x1d0] & 0x10);
                    };
                    for (int i = 0; i < group_count(); i++)
                        if (GroundUnit* g = group(i); g && mine_group(*g))
                            (g->raw[0x250] ? laying : idle) = true;
                    const int state = (idle ? 1 : 0) + (laying ? 2 : 0);
                    if (state >= 1 && state <= 3) {
                        const uint8_t on = state == 1 ? 1 : 0;
                        for (int i = 0; i < group_count(); i++)
                            if (GroundUnit* g = group(i); g && mine_group(*g))
                                sync_multiplayer_state(game_, 0x134, player, {I(0x788ae0 + pd), i, CommandArg::Byte{on}});
                    }
                }
            }
            if (!skip && hover == 0x10) {
                if (released || B(0xbc8198))
                    skip = true;
                else {
                    bool all = true;
                    for (int i = 0; i < group_count(); i++)
                        if (GroundUnit* g = group(i);
                            g && ((g->get<uint32_t>(0x188) & 0x8000000) || !(g->raw[0x278] & 1)))
                            all = false;
                    if (group_count() > 0 && !all)
                        skip = true;
                    else
                        sync_multiplayer_state(game_, 0x12f, player, {cur}); // retreat
                }
            }
            if (!skip && hover == 0x11) {
                if (released || B(0xbc8198))
                    skip = true;
                else if (selected == 0) {
                    for (int i = 0; i < group_count(); i++) {
                        GroundUnit* g = group(i);
                        if (!g || !(g->get<uint32_t>(0x188) & 8))
                            continue;
                        if (i != 10000 && (g->get<uint32_t>(0x188) & 0x4000000))
                            sync_multiplayer_state(game_, 0x132, player, {cur, g->get<int32_t>(0x238)});
                        break;
                    }
                } else
                    sync_multiplayer_state(game_, 0x132, player, {cur, selected}); // a building off or on
            }
            if (!skip && hover == 0x12) {
                if (released)
                    skip = true;
                else
                    // GrWar_StopSelectedTanks (0x418b30)
                    for (int i = 0; i < group_count(); i++)
                        if (GroundUnit* g = group(i)) {
                            const uint32_t f = g->get<uint32_t>(0x188);
                            if (!(f & 2) && (f & 8) && g->get<int32_t>(0x194) == player && !(f & 4))
                                sync_multiplayer_state(game_, 0x25, player, {I(0x788ae0 + pd), i});
                        }
            }
            if (!skip && hover == 0x13 && !B(0x990a61) && !B(0x96e40c)) {
                int32_t& strike = I(0x83041c);
                if ((strike == 1 || strike == 2) && released) {
                    sync_multiplayer_state(game_, 0x130, player, {cur, I(0x6aea98), I(0x6aea9c), static_cast<float>(strike - 1)});
                    strike = 0;
                } else if (strike == 0) {
                    if (!released) {
                        if (!placing && left && !right && !B(0x777028)) {
                            B(0x777028) = 1; // a drag selection starts
                            I(0x824bbc) = mx;
                            I(0x824bd0) = my;
                        }
                        const int object = object_at_mouse(static_cast<float>(mx), static_cast<float>(my));
                        if (!placing) {
                            if (B(0x96f540 + p188) == static_cast<uint8_t>(player) ||
                                B(0x789205 + static_cast<uint32_t>(player) + pd)) {
                                if (selected != object)
                                    I(0x830504) = 0x43fa0000; // g_Colony_SelectValue_NeverRead
                                if (!right) {
                                    selected = object;
                                    if (0 < object) {
                                        B(0xa03b74) = 1;
                                        B(0x821df8) = 0; // g_IsUIInitialized
                                        I(0x96e330) = buildings.at(static_cast<std::size_t>(object)).type();
                                    }
                                }
                            }
                            B(0xa03b6c) = 1;
                        } else if (!right) {
                            if (I(0x96e330) == 1 || count_units_of_type_on_planet(game_, cur, 1, true) != 0) {
                                if (!B(0x6aea94) || B(0x8249f8)) {
                                    // "can't build here": the building's name
                                    const uint8_t item = B(0x6a2288 + static_cast<uint32_t>(I(0x96e330)) * 0x24); // g_BuildingTypeData
                                    char buf[100];
                                    std::snprintf(buf, sizeof buf, game_.text.get(3, 2, 2).c_str(),
                                                  mem_cstr(m, 0x982d38 + item * 0x114u, 0x40).c_str());
                                    set_status_message(buf);
                                    B(0xa03b74) = 1;
                                    B(0xa03b6c) = 1;
                                } else {
                                    // PlaySoundEffectFile(Build_Building1 or 2): the rand() kept
                                    (void)game_.crt.rand();
                                    I(0x830514)++; // g_Game_CurrentTickCount: a build on its way
                                    sync_multiplayer_state(game_, 0x1f, player, {cur, I(0x96e330), I(0x827efc), I(0x825fa4)});
                                    B(0x821df8) = 1;
                                    placing = 0;
                                    B(0xa03b74) = 1;
                                    B(0x77f5ac) = 1; // g_Colony_ReusePreviewModel
                                    B(0xa03b6c) = 1;
                                }
                            } else {
                                set_status_message(game_.text.get(3, 2, 1).c_str()); // no builder
                                B(0xa03b6c) = 1;
                            }
                        } else {
                            placing = 0;
                            remove = 1;
                            B(0xa03b6c) = 1;
                        }
                    } else {
                        B(0x777028) = 0;
                        if (B(0x81f6d8)) {
                            // the first selected group's speech (PlayRaceSpeech): not ported
                        }
                    }
                }
            }
        }
    }
    // LAB_00458022: the info panel's lists (tax, auto-build, priority) and buttons
    B(0x81f6d8) = left; // g_ColonyUI_LeftButtonLastFrame
    int what = 0, value = 0;
    if (hover == 0x16) {
        tutorial_signal_event(game_, 0x24);
        what = 1;
    }
    if (hover == 0x17) {
        tutorial_signal_event(game_, 0x24);
        what = 2;
    }
    if (hover == 0x1c)
        what = 3;
    if (hover == 0x1d)
        what = 4;
    if (hover == 0x15)
        what = 5;
    if (hover == 0x19)
        what = 6;
    if (hover == 0x1b)
        what = 7;
    int32_t& lx = I(0x6a7df0);
    int32_t& ly = I(0x6a7df4);
    const auto hover_rows = [&](int first, int last) {
        list_hover = -1;
        int y = ly;
        for (int k = first; k <= last; k++, y += 0xd)
            if (lx <= mx && mx <= lx + 0x78 && y <= my && my < y + 0xd)
                list_hover = k;
    };
    bool lock = false;
    if (hover == 0x14) { // the tax list
        if (B(0x824a58) || pressed) {
            if (released) {
                if (-1 < list_hover) {
                    what = 8;
                    value = list_hover;
                    tutorial_signal_event(game_, 0x24);
                }
                B(0x824a58) = 0;
            } else {
                if (!B(0x824a58)) {
                    lx = mx + 0xc;
                    ly = my - 0x14;
                }
                hover_rows(0, 7);
                B(0x824a58) = 1;
                lock = true;
            }
        }
    } else if (hover == 0x18) { // the auto-build list
        if (B(0x779758) || pressed) {
            if (!released) {
                if (!B(0x779758)) {
                    lx = mx + 0xc;
                    ly = my - 0x14;
                }
                hover_rows(0, (B(0x96e438 + static_cast<uint32_t>(player)) != 5 ? 2 : 0) + 6);
                B(0x779758) = 1;
                lock = true;
            } else {
                if (-1 < list_hover) {
                    what = 9;
                    value = list_hover;
                    tutorial_signal_event(game_, 0x25);
                }
                B(0x779758) = 0;
            }
        }
    } else if (hover == 0x1a) { // the priority list
        if (B(0x824fc0) || pressed) {
            if (released) {
                if (-1 < list_hover) {
                    what = 10;
                    value = list_hover;
                }
                B(0x824fc0) = 0;
            } else {
                if (!B(0x824fc0)) {
                    lx = mx + 0xc;
                    ly = my - 0x14;
                }
                hover_rows(1, 3);
                B(0x824fc0) = 1;
                lock = true;
            }
        }
    }
    if (lock)
        B(0xa03b6c) = 1;
    if (what != 0)
        sync_multiplayer_state(game_, 0x19, player, {cur, what, value});
    if (hover == 0x1f)
        B(0x808ef2) = 0;
}

} // namespace ig2::ui
