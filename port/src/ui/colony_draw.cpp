// The colony screen's draw callbacks (ColonyUI_Draw registers them on the scene's
// empty objects): Colony_DrawHud (0x45cb30), Colony_DrawPlacementInfo (0x45e140) and
// Colony_DrawBuildList (0x45e7c0), with what they call. The ground battle's parts
// are ported where they are plain reads; the rest says not ported.
#include "ui/colony.h"

#include "ui/draw2d.h"
#include "ui/outbox.h"
#include "ui/starmap.h"
#include "ui/text.h"
#include "ui/textedit.h"
#include "ui/uiprim.h"

#include "core/buildings.h"
#include "core/designs.h"
#include "core/ai_daily.h"
#include "core/economy.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

constexpr uint32_t kColonySprites = 0x6a2d70; // g_ColonyUI_SpriteTable
constexpr uint32_t kItemName = 0x982d38;      // g_Item_Name (0x114 an item)

} // namespace

void Colony::sprite(int id, int frame, bool blend)
{
    // Sprite_DrawFrame (0x497490) and Sprite_DrawFirstFrame(NoBlend): the frame at the
    // sprite's own place (+8, +0xc) of the screen's table (ids from 1000: the shared)
    Memory& m = game_.mem;
    const uint32_t r = id < 1000 ? kColonySprites + static_cast<uint32_t>(id) * 0x38
                                 : 0x6d2d08u + static_cast<uint32_t>(id - 1000) * 0x38;
    const auto f = [&](int k) { return m.at<int32_t>(r + static_cast<uint32_t>(k) * 4); };
    // Sprite_DrawFirstFrame (frame 1) takes the record's own place (+0, +4) without
    // the division: the build panel's frame (12) and the minimap's (13) have 0 frames
    // a row. Another frame of such a record would fault (a division by 0).
    if (frame == 1) {
        draw_.tiled(f(9), f(0), f(1), f(2), f(3), f(4), f(5), blend);
        return;
    }
    if (f(8) == 0)
        return;
    draw_.tiled(f(9), ((frame - 1) % f(8)) * f(6) + f(0), ((frame - 1) / f(8)) * f(7) + f(1), f(2), f(3), f(4), f(5),
                blend);
}

BuildingRecord Colony::bld(int slot)
{
    // the current planet's building slot (g_Planet_Buildings); zeros past the list
    const int cur = game_.mem.at<int32_t>(0x982960);
    const auto& list = game_.buildings.at(static_cast<std::size_t>(cur));
    if (slot < 0 || static_cast<std::size_t>(slot) >= list.size())
        return {};
    return list[static_cast<std::size_t>(slot)];
}

int Colony::selected_slot()
{
    // g_SelectedUnit_Index, or (below 1) the first selected group's building (+0x238)
    int idx = game_.mem.at<int32_t>(0x992ccc);
    if (idx < 1)
        for (int i = 0; i < group_count(); i++)
            if (const GroundUnit* g = group(i); g && (g->raw[0x188] & 8)) {
                idx = g->get<int32_t>(0x238);
                break;
            }
    return idx;
}

void Colony::screen_to_ground(float sx, float sy, float height, float out[3])
{
    // Camera_ScreenToWorld (0x4fca40)(screen point, x, out): the ray through the 640x480
    // point (view points at depth 1 and 10, by the transposed view rotation plus
    // g_Camera_*, the look-at camera's eye; g_View_Translate* are 0) cut with the
    // plane x = height. The ray's x step is kept at -0.01 or below.
    const float W = static_cast<float>(scene_.dev().width()), H = static_cast<float>(scene_.dev().height());
    const float* R = scene_.view_rot;
    const float* eye = scene_.offset;
    const float a = ((W - 1.0f) * sx) / 639.0f - scene_.half_w;
    const float b = ((H - 1.0f) * sy) / 479.0f - scene_.half_h;
    const float n[3] = {a / -scene_.focal, b / -scene_.focal, 1.0f};
    const float k = scene_.focal / -10.0f;
    const float f[3] = {a / k, b / k, 10.0f};
    float pn[3], pf[3];
    for (int i = 0; i < 3; i++) {
        pn[i] = R[i] * n[0] + R[3 + i] * n[1] + R[6 + i] * n[2] + eye[i];
        pf[i] = R[i] * f[0] + R[3 + i] * f[1] + R[6 + i] * f[2] + eye[i];
    }
    float dx = pf[0] - pn[0];
    if (-0.01f < dx)
        dx = -0.01f;
    const float t = dx / (height - pn[0]);
    out[0] = height;
    out[1] = (pf[1] - pn[1]) / t + pn[1];
    out[2] = (pf[2] - pn[2]) / t + pn[2];
}

void Colony::draw_building_names()
{
    // Colony_DrawBuildingNames (0x44a390): with the option on and the planet seen, each
    // building's name (a mafia building's own, for +0x19 bit 4) at its place, faded
    // from 2300 to 2800 away, centred 4 left of the point
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec;
    if (!m.at<uint8_t>(0x808e90) || !m.at<uint8_t>(0x78923f + pd))
        return;
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90); // g_PlanetWidth / Height
    int32_t& intensity = m.at<int32_t>(0x6ca1f0);
    for (int slot = 1; slot <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(cur) * 4); slot++) {
        const BuildingRecord b = bld(slot);
        const uint8_t type = b.type();
        if (!type)
            continue;
        const uint8_t item = m.at<uint8_t>(0x6a2288 + type * 0x24u); // g_BuildingTypeData
        std::string name;
        const int mafia = item - 0x51;
        if ((b.get<uint8_t>(0x19) & 0x10) && mafia >= 1 && mafia <= 0x3f)
            name = mem_cstr(m, m.at<uint32_t>(0x7faa28 + static_cast<uint32_t>(mafia) * 4), 0x100);
        else
            name = mem_cstr(m, kItemName + item * 0x114u, 0x45);
        const float odd_x = std::fmod(static_cast<double>(m.at<int32_t>(0x6ad124 + type * 0x6cu)), 2.0) != 0 ? 1.0f : 0.0f;
        const float odd_y = std::fmod(static_cast<double>(m.at<int32_t>(0x6ad128 + type * 0x6cu)), 2.0) != 0 ? 1.0f : 0.0f;
        const float p[3] = {b.get<float>(0x14),
                            -((W * (((odd_x * 0.5f + b.get<float>(0xc)) / 2.0f) / 99.0f) * 100.0f) / 99.0f - W / 2.0f),
                            (H * (((odd_y * -0.5f + b.get<float>(0x10)) / 2.0f) / 99.0f) * 100.0f) / 99.0f - H / 2.0f};
        float v[3];
        scene_.to_view(p, v); // Camera_WorldToView
        if (!(v[2] < 0.0f))
            continue;
        // WorldToScreen, then to 640x480
        const float k = -(scene_.focal / v[2]);
        float sx = scene_.half_w + v[0] * k, sy = scene_.half_h + v[1] * k;
        sx = (sx * 639.0f) / static_cast<float>(scene_.dev().width() - 1);
        sy = (sy * 479.0f) / static_cast<float>(scene_.dev().height() - 1);
        if (-2300.0f < v[2])
            intensity = 100;
        if (v[2] < -2800.0f)
            intensity = 0;
        if (v[2] <= -2300.0f && -2800.0f <= v[2])
            intensity = static_cast<int32_t>(((v[2] + 2300.0f) / 500.0 + 1.0) * 100.0);
        if (intensity != 0)
            text_.draw(name.c_str(), static_cast<int>(sx - 4.0f), static_cast<int>(sy), static_cast<int>(name.size()), 2,
                       0xf, 2);
        intensity = 100;
    }
}

void Colony::draw_selection_highlight()
{
    // Colony_DrawSelectionHighlight (0x41c8b0): the selected building's square of
    // epkij.bmp (two triangles, mode 3, alpha g_GlobalRender_Intensity) 20 below its
    // top; each triangle first adds 1 + rand() % 3 to g_ParticleEffect_Counter4
    Memory& m = game_.mem;
    const int idx = m.at<int32_t>(0x992ccc);
    if (idx == 0)
        return;
    const BuildingRecord b = bld(idx);
    const uint32_t type = b.type();
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const int ix = static_cast<int>(b.get<float>(0xc)), iy = static_cast<int>(b.get<float>(0x10));
    const int cx = m.at<int32_t>(0x6ad124 + type * 0x6c), cy = m.at<int32_t>(0x6ad128 + type * 0x6c);
    const float odd_x = std::fmod(static_cast<double>(cx), 2.0) != 0 ? 1.0f : 0.0f;
    const float odd_y = std::fmod(static_cast<double>(cy), 2.0) != 0 ? 1.0f : 0.0f;
    const float x = -(((((static_cast<float>(ix) + odd_x * 0.5f) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
    const float y = ((((static_cast<float>(iy) + odd_y * -0.5f) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f;
    const float scale = m.at<float>(0x6ad134 + type * 0x6c); // g_UnitConfig_FloatArray_1
    const float decay = m.at<float>(0x6ad0f0);                // g_Effect_DecayTimer
    const float hx = static_cast<float>(cx * 0x28) * scale + decay + decay;
    const float hy = static_cast<float>(cy * 0x28) * scale + decay + decay;
    const float h = b.get<float>(0x14) + (m.at<float>(0x6a7e20 + type * 4) - 20.0f);
    const uint32_t colour = static_cast<uint32_t>(m.at<int32_t>(0x830474)) << 24 | 0xffffff;
    const auto vert = [&](float px, float py, float u, float v) {
        TLVertex t{};
        t.x = h;
        t.y = px;
        t.z = py;
        t.rhw = 0.5f;
        t.diffuse = colour;
        t.u = u;
        t.v = v;
        return t;
    };
    int32_t& counter = m.at<int32_t>(0x830478);
    const TLVertex a[3] = {vert(x - hx, hy + y, 0, 1), vert(hx + x, hy + y, 1, 1), vert(hx + x, y - hy, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(a, 3, 3, selected_texture_);
    const TLVertex c[3] = {vert(x - hx, hy + y, 0, 1), vert(x - hx, y - hy, 0, 0), vert(hx + x, y - hy, 1, 0)};
    counter = counter + 1 + game_.crt.rand() % 3;
    scene_.clip_and_draw_triangles(c, 3, 3, selected_texture_);
}

void Colony::build_landing_zone()
{
    // ColonyGround_GenerateOutline (0x40b010; its log calls it
    // GrWar::GenerateKorvonal, "outline"), on the planet's g_ColonyGround_Records
    // entry: the proximity grid is built if missing; the old lists are dropped; then
    // every cell (4..191, 4..191) that is near a building or taken
    // (g_Colony_OccupancyGrid) gets its eight neighbours' same test as a mask (1 up,
    // 2 up-left, 4 left, 8 down-left, 0x10 down, 0x20 down-right, 0x40 right, 0x80
    // up-right); a cell with all eight is inside and skipped; the switch turns the
    // mask into an edge piece 1-14 (others are logged and skipped), and the cell's
    // quad goes into that piece's list (ColonyGround_AddCellQuad)
    static constexpr int8_t kPiece[256] = {
         0,  0,  0,  0,  0,  0,  0,  6,  0,  0,  0,  0,  0,  0,  0,  6,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  8,  0,  8,  7,
         0,  0,  0,  0,  0,  0,  0,  6,  0,  0,  0,  0,  0,  0,  0,  6,
         0,  0,  0,  0,  0,  0,  0,  6,  0,  0,  0,  0,  8,  0,  0,  7,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
         2,  0,  2,  2,  0,  0,  0, 13,  2,  0,  2,  0,  1,  0,  1,  9,
         0,  0,  0,  0,  0,  0,  0,  6,  0,  0,  0,  0,  0,  0,  0,  6,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  8,  0,  0,  7,
         0,  0,  0,  0,  0,  0,  0,  6,  0,  0,  0,  0,  0,  0,  0,  0,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  7,
         0,  4,  0,  4,  0,  0,  0,  5,  0,  4,  0,  0,  0,  4,  0,  5,
         0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  8, 14,  0, 12,
         0,  4,  0,  0,  0,  0,  0,  5,  0,  0,  0,  0,  0,  0,  0,  5,
         2,  3,  2,  3,  0,  0,  0, 11,  2,  3,  0,  3,  1, 10,  1,  0};
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    const uint32_t rec = 0x76cac0 + static_cast<uint32_t>(cur) * 0xc0;
    if (!m.at<uint8_t>(rec + 0xb8))
        colony_build_proximity_map(game_, cur);
    auto& lists = landing_zone_[cur];
    for (auto& l : lists)
        l.clear();
    const auto& near = game_.proximity_grids.at(static_cast<std::size_t>(cur));
    const auto test = [&](int k) {
        return near[static_cast<std::size_t>(k)] != 0 || m.at<uint8_t>(0x77f5b0 + static_cast<uint32_t>(k)) != 0;
    };
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const auto ground = [&](float gx, float gy) {
        if (200.0f < gx || 200.0f < gy)
            return 0.0f;
        return colony_get_terrain_height(game_, gx, gy, cur - 1);
    };
    for (int x = 4; x < 0xc0; x++)
        for (int y = 4; y < 0xc0; y++) {
            const int k = y * 200 + x;
            if (!test(k))
                continue;
            const int mask = (test(k - 200) ? 1 : 0) | (test(k - 201) ? 2 : 0) | (test(k - 1) ? 4 : 0) |
                             (test(k + 199) ? 8 : 0) | (test(k + 200) ? 0x10 : 0) | (test(k + 201) ? 0x20 : 0) |
                             (test(k + 1) ? 0x40 : 0) | (test(k - 199) ? 0x80 : 0);
            if (mask == 0xff)
                continue;
            const int piece = kPiece[mask];
            if (!piece) {
                std::fprintf(stderr, "GrWar::GenerateKorvonal: %d\n", mask); // LogError(5, ...)
                continue;
            }
            // ColonyGround_AddCellQuad (0x40b8a0..): a quad 41.78 wide at the cell's
            // middle, 3 below the ground; its corners' heights are taken at the wrong
            // corners, as in the original
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            const float mx = -(((((fx + 0.5f) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f);
            const float my = ((((fy + 0.5f) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f;
            const float x0 = mx - 20.89f, y0 = my - 20.89f, x1 = mx + 20.89f, y1 = my + 20.89f;
            const float h_a = ground(static_cast<float>(x + 1) / 4.0f, fy / 4.0f) - 3.0f;
            const float h_b = ground(fx / 4.0f, fy / 4.0f) - 3.0f;
            const float h_c = ground(fx / 4.0f, static_cast<float>(y + 1) / 4.0f) - 3.0f;
            const float h_d = ground(static_cast<float>(x + 1) / 4.0f, static_cast<float>(y + 1) / 4.0f) - 3.0f;
            const auto vert = [](float h, float px, float py, float u, float v) {
                TLVertex t{};
                t.x = h;
                t.y = px;
                t.z = py;
                t.rhw = 0.5f;
                t.diffuse = 0x80ff0000u;
                t.u = u;
                t.v = v;
                return t;
            };
            auto& l = lists[static_cast<std::size_t>(piece - 1)];
            l.push_back(vert(h_a, x0, y0, 0.015f, 0.015f));
            l.push_back(vert(h_b, x1, y0, 0.985f, 0.015f));
            l.push_back(vert(h_d, x0, y1, 0.015f, 0.985f));
            l.push_back(vert(h_c, x1, y1, 0.985f, 0.985f));
            l.push_back(vert(h_b, x1, y0, 0.985f, 0.015f));
            l.push_back(vert(h_d, x0, y1, 0.015f, 0.985f));
        }
    m.at<uint8_t>(rec + 0xa8) = 1;
}

void Colony::draw_landing_zone()
{
    // Colony_DrawHud (0x45cbc5..0x45cc3a), on another's planet while a unit there is
    // waiting in orbit (+0x18b bit 8): the area around the buildings and the taken
    // cells, outlined (built once, see build_landing_zone); each of the 14 edge pieces
    // with its landzN.bmp, a triangle at a time, mode 3
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960);
    if (!m.at<uint8_t>(0x76cac0 + static_cast<uint32_t>(cur) * 0xc0 + 0xa8) || !landing_zone_.count(cur))
        build_landing_zone();
    const auto& lists = landing_zone_[cur];
    for (std::size_t k = 0; k < 14; k++)
        for (std::size_t i = 0; i + 3 <= lists[k].size(); i += 3)
            scene_.clip_and_draw_triangles(&lists[k][i], 3, 3, landz_textures_[k]);
}

void Colony::draw_placement_grid()
{
    // Colony_DrawPlacementGrid (0x44d290): while placing a building, unless
    // the mouse is off the ground: the cells around the mouse's cell, the building's
    // footprint and one more on each side, each cell's square 10 below the ground, red
    // (0x80be0000) where g_Colony_OccupancyGrid is taken, grey (0x8082889b) where free;
    // the live units' cells counted taken for the time (+8, then -8); then the place
    // found (g_Colony_PlaceSpotX / Y)'s outline 1 below the ground (0x80e6e600)
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x8249f8)) // g_Colony_MouseCellInvalid
        return;
    const int type = m.at<int32_t>(0x96e330); // g_Colony_PlaceBuildingType
    const int cells_x = m.at<int32_t>(0x6ad124 + static_cast<uint32_t>(type) * 0x6c);
    const int cells_y = m.at<int32_t>(0x6ad128 + static_cast<uint32_t>(type) * 0x6c);
    const int cur = m.at<int32_t>(0x982960);
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const float odd_x = std::fmod(static_cast<double>(cells_x), 2.0) != 0 ? 0.5f : 0.0f;
    const float odd_y = std::fmod(static_cast<double>(cells_y), 2.0) != 0 ? -0.5f : 0.0f;
    const double half_x = static_cast<double>(cells_x + 2) / 2.0, half_y = static_cast<double>(cells_y + 2) / 2.0;
    // a cell corner's view-space place, `below` under the ground there (0 beyond cell 800)
    const auto corner = [&](float x, float y, float below, float out[3]) {
        float ground = 0.0f;
        const float gx = x / 4.0f, gy = y / 4.0f;
        if (!(200.0f < gx) && !(200.0f < gy))
            ground = colony_get_terrain_height(game_, gx, gy, cur - 1);
        const float p[3] = {ground - below, -((((x / 2.0f) / 99.0f) * 100.0f * W) / 99.0f - W / 2.0f),
                            (((y / 2.0f) / 99.0f) * 100.0f * H) / 99.0f - H / 2.0f};
        scene_.to_view(p, out); // Camera_WorldToView
    };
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
    {
        const double mx = m.at<int32_t>(0x6aea98), my = m.at<int32_t>(0x6aea9c); // g_Colony_MouseCellX / Y
        const float x0 = static_cast<float>((mx - half_x) + odd_x), x1 = static_cast<float>(odd_x + half_x + mx);
        const float y0 = static_cast<float>((my - half_y) + odd_y), y1 = static_cast<float>(odd_y + half_y + my);
        float a[3], b[3];
        for (int xi = static_cast<int>(x0); static_cast<float>(xi) < x1; xi++)
            for (int yi = static_cast<int>(y0); static_cast<float>(yi) < y1; yi++) {
                const float fx = static_cast<float>(xi), fy = static_cast<float>(yi);
                const uint8_t taken = m.at<uint8_t>(static_cast<uint32_t>(static_cast<int64_t>(0x77f5b0) + yi * 200 + xi));
                const uint32_t colour = taken ? 0x80be0000u : 0x8082889bu;
                // (x, y) to (x+1, y), (x, y) to (x, y+1), (x+1, y+1) to (x, y+1),
                // (x+1, y+1) to (x+1, y)
                corner(fx, fy, 10.0f, a);
                corner(fx + 1.0f, fy, 10.0f, b);
                scene_.draw_line_3d(a, b, colour);
                corner(fx, fy + 1.0f, 10.0f, b);
                scene_.draw_line_3d(a, b, colour);
                corner(fx + 1.0f, fy + 1.0f, 10.0f, a);
                scene_.draw_line_3d(a, b, colour);
                corner(fx + 1.0f, fy, 10.0f, b);
                scene_.draw_line_3d(a, b, colour);
            }
    }
    {
        // the place found: its two edges along x (the far one first), then the two
        // along y (the far one first), a line a cell; each edge's loops run once
        const double sx = m.at<int32_t>(0x827efc), sy = m.at<int32_t>(0x825fa4);
        const float x0 = static_cast<float>((sx - half_x) + odd_x), x1 = static_cast<float>(odd_x + sx + half_x);
        const float y0 = static_cast<float>((sy - half_y) + odd_y), y1 = static_cast<float>(odd_y + sy + half_y);
        const uint32_t colour = 0x80e6e600u;
        float a[3], b[3];
        for (const float y : {y1, y0})
            for (float x = x0; x < x1; x += 1.0f) {
                corner(x, y, 1.0f, a);
                corner(x + 1.0f, y, 1.0f, b);
                scene_.draw_line_3d(a, b, colour);
            }
        for (const float x : {x1, x0})
            for (float y = y0; y < y1;) {
                corner(x, y, 1.0f, a);
                y += 1.0f;
                corner(x, y, 1.0f, b);
                scene_.draw_line_3d(a, b, colour);
            }
    }
    mark(-8);
}

void Colony::draw_red_footprint(int x, int y, int w, int h)
{
    // Colony_DrawRedFootprint (0x41bc80)(cell x, cell y, cells wide, cells deep): two
    // triangles of 0x29 units a cell, 15 below the ground at the cell (0 beyond cell
    // 800), colour 0x80ff0000, mode 1
    Memory& m = game_.mem;
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    const float odd_x = std::fmod(static_cast<double>(w), 2.0) != 0 ? 1.0f : 0.0f;
    const float odd_y = std::fmod(static_cast<double>(h), 2.0) != 0 ? 1.0f : 0.0f;
    const float cx = -((((((static_cast<float>(x) + odd_x * 0.5f) / 2.0f) / 99.0f) * 100.0f * W) / 99.0f) - W / 2.0f);
    const float cy = (((((static_cast<float>(y) + odd_y * -0.5f) / 2.0f) / 99.0f) * 100.0f * H) / 99.0f) - H / 2.0f;
    const float hw = static_cast<float>((w * 0x29) / 2), hh = static_cast<float>((h * 0x29) / 2);
    const float gx = static_cast<float>(static_cast<double>(x) / 4.0), gy = static_cast<float>(static_cast<double>(y) / 4.0);
    float ground = 0.0f;
    if (gx <= 200.0f && gy <= 200.0f)
        ground = colony_get_terrain_height(game_, gx, gy, m.at<int32_t>(0x982960) - 1);
    ground -= 15.0f;
    const auto vert = [&](float px, float py, float u, float v) {
        TLVertex t{};
        t.x = ground;
        t.y = px;
        t.z = py;
        t.rhw = 0.5f;
        t.diffuse = 0x80ff0000u;
        t.u = u;
        t.v = v;
        return t;
    };
    const float x0 = cx - hw, x1 = hw + cx, y1 = hh + cy, y0 = cy - hh;
    const TLVertex a[3] = {vert(x0, y1, 0, 1), vert(x1, y1, 1, 1), vert(x1, y0, 1, 0)};
    scene_.clip_and_draw_triangles(a, 3, 1, footprint_texture_);
    const TLVertex c[3] = {vert(x0, y1, 0, 1), vert(x0, y0, 0, 0), vert(x1, y0, 1, 0)};
    scene_.clip_and_draw_triangles(c, 3, 1, footprint_texture_);
}

void Colony::draw_minimap()
{
    // Colony_DrawMinimap (0x44bce0): the buildings as 2x2 boxes (colour 2 for +0x19
    // bit 0, else 1; the selected one pulsing), the groups as dots, unless an enemy
    // group with +0x188 bit 0x80000 is on the ground and the player has no advanced
    // radar; then the view's four corners on the ground (x = 0) as lines, clipped to
    // the minimap
    Memory& m = game_.mem;
    const int cur = m.at<int32_t>(0x982960), player = m.at<int32_t>(0x6d2c68);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec, p188 = static_cast<uint32_t>(cur) * 0x188;
    bool jammed = false;
    for (int i = 0; i < group_count(); i++) {
        const GroundUnit* g = group(i);
        if (!g)
            continue;
        const uint32_t f = g->get<uint32_t>(0x188);
        if (!(f & 2) && (f & 0x80000) && g->get<int32_t>(0x194) != player) {
            jammed = !m.at<uint8_t>(0x78922c + static_cast<uint32_t>(player) + pd);
            break;
        }
    }
    int32_t& intensity = m.at<int32_t>(0x6ca1f0);
    for (int slot = 1; slot <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(cur) * 4); slot++) {
        const BuildingRecord b = bld(slot);
        const uint8_t type = b.type();
        if (!type || !(b.get<int16_t>(8) != 0 || type < 0x20 || type > 0x23))
            continue;
        if (slot == selected_slot())
            intensity = m.at<int32_t>(0x993164); // g_UI_Pulse100
        if (!jammed)
            draw_.colored_box(static_cast<int>(b.get<float>(0xc) / 2.0f + 522.0f),
                              static_cast<int>(b.get<float>(0x10) / 2.0f + 362.0f), 2, 2,
                              (b.get<uint8_t>(0x19) & 1) ? 2 : 1, false);
        intensity = 100;
    }
    const bool seen = (m.at<int32_t>(0x99ec70) != 0 && cur == m.at<int32_t>(0x99ec74)) ||
                      ((player != 7 || m.at<uint8_t>(0x96f5eb + p188)) &&
                       m.at<uint8_t>(0x96f5e4 + static_cast<uint32_t>(player) + p188) == 2) ||
                      m.at<uint8_t>(0x96f540 + p188) == static_cast<uint8_t>(player) ||
                      m.at<uint8_t>(0x789205 + static_cast<uint32_t>(player) + pd);
    if (seen)
        for (int i = 0; i < group_count(); i++) {
            const GroundUnit* g = group(i);
            if (!g)
                continue;
            const uint32_t f = g->get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x40000000) || (g->raw[0x18c] & 4))
                continue;
            if (f & 8) // selected: pulsing
                intensity = m.at<int32_t>(0x993164);
            if (!jammed) {
                // the player's green, the others' red
                const int v = (intensity * 0xff) / 100;
                const bool own = g->get<uint32_t>(0x194) == static_cast<uint32_t>(player);
                draw_.dot(g->get<int32_t>(0x1a0) / 2 + 0x20a, g->get<int32_t>(0x1a4) / 2 + 0x16a,
                          static_cast<uint32_t>(own ? 0 : v), static_cast<uint32_t>(own ? v : 0), 0, false);
            }
            intensity = 100;
        }
    float c[4][3];
    screen_to_ground(0.0f, 20.0f, 0.0f, c[0]);
    screen_to_ground(640.0f, 20.0f, 0.0f, c[1]);
    screen_to_ground(0.0f, 480.0f, 0.0f, c[2]);
    screen_to_ground(640.0f, 480.0f, 0.0f, c[3]);
    const float W = m.at<float>(0x6aea8c), H = m.at<float>(0x6aea90);
    float sx[4], sy[4];
    for (int k = 0; k < 4; k++) {
        const float mx = 49.0f - (((W / 2.0f + c[k][1]) / W) * 50.0f * 49.0f) / 50.0f;
        const float my = (((H / 2.0f + c[k][2]) / H) * 50.0f * 49.0f) / 50.0f;
        sx[k] = mx + mx + 522.0f;
        sy[k] = my + my + 362.0f;
    }
    const int SW = scene_.dev().width(), SH = scene_.dev().height();
    draw_.view_left = (SW * 0x20a - 0x20a) / 0x27f;
    draw_.view_right = (SW * 0x26d - 0x26d) / 0x27f;
    draw_.view_top = (SH * 0x16a - 0x16a) / 0x1df;
    draw_.view_bottom = (SH * 0x1cd - 0x1cd) / 0x1df;
    draw_.line(sx[0], sy[0], sx[1], sy[1], 1.0f, 0xff);
    draw_.line(sx[0], sy[0], sx[2], sy[2], 1.0f, 0xff);
    draw_.line(sx[3], sy[3], sx[2], sy[2], 1.0f, 0xff);
    draw_.line(sx[3], sy[3], sx[1], sy[1], 1.0f, 0xff);
    draw_.view_left = 0;
    draw_.view_top = 0;
    draw_.view_right = (SW * 0x27f - 0x27f) / 0x27f;
    draw_.view_bottom = (SH * 0x1df - 0x1df) / 0x1df;
}

void Colony::draw_hud()
{
    // Colony_DrawHud (0x45cb30)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960), player = I(0x6d2c68);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec, p188 = static_cast<uint32_t>(cur) * 0x188;
    const uint32_t up = static_cast<uint32_t>(player);
    const bool owner = B(0x96f540 + p188) == static_cast<uint8_t>(player);
    draw_building_names();
    if (!owner)
        for (int i = 0; i < group_count(); i++)
            if (const GroundUnit* g = group(i); g && (g->raw[0x18b] & 8)) {
                draw_landing_zone();
                break;
            }
    if (B(0x750800)) // g_Colony_Placing
        draw_placement_grid();
    const bool net_battle = I(0x99ec70) != 0 && cur == I(0x99ec74);
    bool shown = net_battle;
    if (!owner && !B(0x789205 + up + pd))
        shown = false;
    shown = shown || !B(0x99c582); // or not a network game
    if (!net_battle && (player != 7 || B(0x96f5eb + p188)) && B(0x96f5e4 + p188 + up) == 0 && !owner &&
        !B(0x789205 + pd + up)) {
        // each building's footprint in red, hazalap.bmp (the planet record's +0x15c)
        for (int slot = 1; slot <= I(0x99e2d0 + static_cast<uint32_t>(cur) * 4); slot++) {
            const BuildingRecord b = bld(slot);
            const uint32_t type = b.type();
            if (!type)
                continue;
            draw_red_footprint(static_cast<int>(b.get<float>(0xc)), static_cast<int>(b.get<float>(0x10)),
                               I(0x6ad124 + type * 0x6c), I(0x6ad128 + type * 0x6c));
        }
    }
    draw_selection_highlight();
    // GrWar_InitializeBattleEnd (its name is the decompiler's guess): the groups'
    // +0x124 cleared, the buildings' object data +0x94, then each live group's
    // selection overlay
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i))
            g->raw[0x124] = 0;
    {
        const int used = I(0x99e2d0 + static_cast<uint32_t>(cur) * 4);
        building_marked_.resize(static_cast<std::size_t>(used > 0 ? used : 0));
        for (int slot = 1; slot <= used; slot++)
            if (bld(slot).type())
                building_marked_[static_cast<std::size_t>(slot - 1)] = 0;
    }
    for (int i = 0; i < group_count(); i++)
        if (GroundUnit* g = group(i); g && !(g->raw[0x188] & 2))
            draw_selected_overlay(*g);
    int32_t& layer = I(0x6d1718); // g_UIPrim_Layer
    if (I(0x788c88 + pd) != -1) { // the self-destruct countdown
        layer = 2;
        prims_.panel(0x17c, 0x46, 0xb4, 100, 0, 0x14, 0x1e, 0x3c, 0, 0xf, 0x19, 0x1e, false);
        if (owner)
            prims_.panel(0x1b8, 0x87, 0x3c, 0x19, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    const int lx = I(0x6a7df0), ly = I(0x6a7df4);
    if (B(0x7f8ab0) && 300u < static_cast<uint32_t>(I(0x99c550) - I(0x830510))) { // the build list, 300 ms on
        layer = 2;
        prims_.panel(lx - 6, ly - 2, I(0x6a7df8) * 0x78 + 3, I(0x6a7dfc) * 0xd + 0x12, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    if (B(0x824a58)) {
        layer = 2;
        prims_.panel(lx - 6, ly - 2, 0x82, 0x6c, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    if (B(0x779758)) {
        layer = 2;
        // (a byte sum: (race != 5 ? 2 : 0) * 13 + 0x5f)
        prims_.panel(lx - 6, ly - 2, 0x82, static_cast<uint8_t>((B(0x96e438 + up) != 5 ? 2 : 0) * 13 + 0x5f), 0, 10, 0,
                     0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    if (B(0x824fc0)) {
        layer = 2;
        prims_.panel(lx - 6, ly - 2, 0x82, 0x2b, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    sprite(0xd, 1, true);
    // the radar: jammed (an enemy group with bit 0x80000, no advanced radar) it flickers
    bool radar = true;
    for (int i = 0; i < group_count(); i++) {
        const GroundUnit* g = group(i);
        if (!g)
            continue;
        const uint32_t f = g->get<uint32_t>(0x188);
        if (!(f & 2) && (f & 0x80000) && g->get<int32_t>(0x194) != player) {
            if (!B(0x78922c + up + pd)) {
                int32_t& n = I(0x830524);
                n++;
                sprite(0x1f, n % 4 + 1, true);
                radar = false;
            }
            break;
        }
    }
    if (radar)
        sprite(0x1c, 1, false);
    // (its argument, advanced radar or the owner, is never read)
    draw_minimap();
    const auto any_group = [&](auto pred) {
        for (int i = 0; i < group_count(); i++)
            if (const GroundUnit* g = group(i); g && pred(*g))
                return true;
        return false;
    };
    const auto own_selected = [&](const GroundUnit& g) {
        return (g.raw[0x188] & 8) && g.get<int32_t>(0x194) == player;
    };
    if (shown) {
        if (B(0x96f584 + p188) && !owner) {
            const uint8_t retreat = B(0x7891f2 + pd + up); // g_PlanetEmpireRetreatStatus
            sprite(0x1b, retreat + 1, true);
            if (retreat)
                text_.draw(game_.text.get(3, 2, 3).c_str(), 0xdc, 0x28, 0x46, 2, 4, 2);
            if (any_group([&](const GroundUnit& g) { return (g.raw[0x18b] & 8) && g.get<int32_t>(0x194) == player; }))
                text_.draw(game_.text.get(3, 2, 4).c_str(), 0xdc, 0x32, 0x46, 2, 4, 2);
        }
        if (any_group([&](const GroundUnit& g) { return own_selected(g) && (g.raw[0x1d0] & 0x40); }))
            sprite(0x18, 1, true);
        if (any_group([&](const GroundUnit& g) { return own_selected(g) && (g.raw[0x1d0] & 0x80); }))
            sprite(0x19, 1, true);
    }
    // a live selected group of the player's: any selected group with +0x188 & 0x500
    if (any_group([&](const GroundUnit& g) { return !(g.raw[0x188] & 2) && own_selected(g); }) &&
        any_group([&](const GroundUnit& g) { return (g.raw[0x188] & 8) && (g.get<uint32_t>(0x188) & 0x500); }))
        sprite(0x1e, 1, true);
    if (shown) {
        if (any_group([&](const GroundUnit& g) { return own_selected(g) && (g.raw[0x1d0] & 0x10); })) {
            int still = 0, moving = 0;
            for (int i = 0; i < group_count(); i++)
                if (const GroundUnit* g = group(i); g && own_selected(*g) && (g->raw[0x1d0] & 0x10)) {
                    if (g->raw[0x250] == 0)
                        still = 1;
                    else
                        moving = 1;
                }
            sprite(0x1a, still + moving * 2, true);
        }
        for (int slot = 1; slot <= I(0x99e2d0 + static_cast<uint32_t>(cur) * 4); slot++) {
            const BuildingRecord b = bld(slot);
            if (b.type() == '+' && (b.get<uint8_t>(0x19) & 1)) {
                if (owner)
                    sprite(0x13, 1, true);
                break;
            }
        }
    }
    const bool planet_owner = B(0x96f540 + static_cast<uint32_t>(I(0x788ae0 + pd)) * 0x188) == static_cast<uint8_t>(player);
    const auto strike = [&](int bit) {
        return any_group([&](const GroundUnit& g) {
            return !(g.raw[0x188] & 2) && (g.raw[0x1d0] & bit) && g.get<int32_t>(0x194) == player && g.get<int32_t>(0x288) > 0;
        });
    };
    if (!planet_owner && strike(0x20)) {
        sprite(0x14, (I(0x83041c) == 1) + 1, true);
        draw_.colored_box(0x158, 0x1ab, 0x1f, 5, 6, false);
        draw_.colored_box(0x158, 0x1ab, static_cast<int>(I(0x789148 + pd + up * 8) * 31.0 / 200.0), 5, 7, false);
    }
    if (shown && !planet_owner && strike(8)) {
        sprite(0x15, (I(0x83041c) == 2) + 1, true);
        draw_.colored_box(0x179, 0x1ab, 0x1f, 5, 6, false);
        draw_.colored_box(0x179, 0x1ab, static_cast<int>(I(0x78914c + up * 8 + pd) * 31.0 / 200.0), 5, 7, false);
    }
}

void Colony::demolish_confirm_click()
{
    // Colony_DemolishConfirmClick (0x455ae0): on "yes" the selected building is
    // demolished (command 0x20), the selection dropped, a blast sound (rand() & 3)
    Memory& m = game_.mem;
    const int mx = m.at<int32_t>(0xa03b7c), my = m.at<int32_t>(0xa03b78);
    const int chars = m.at<int32_t>(0x6aeaa8);
    if (mx >= 0xf0 && mx < chars * 6 + 0xef && my > 0x1b1 && my < 0x1bf) {
        const int idx = selected_slot();
        const int cur = m.at<int32_t>(0x982960);
        if (idx != 0 &&
            bld(idx).type()) {
            sync_multiplayer_state(game_, 0x20, m.at<int32_t>(0x6d2c68), {cur, idx});
            m.at<int32_t>(0x760810) = idx; // g_Colony_DemolishedUnit_NeverRead
            m.at<int32_t>(0x992ccc) = 0;
            (void)game_.crt.rand(); // PlaySoundEffectFile(groundwar\Buildingblast1..4)
        }
    }
    m.at<uint8_t>(0x809acc) = 0;
}

void Colony::draw_confirm(bool repair)
{
    // Colony_DrawDemolishConfirm (0x440530) and Colony_DrawRepairConfirm (0x4407b0):
    // the question (the repair's with its cost, hit points lost x the type's price /
    // its hit points), "yes" and "no" lit under the mouse
    Memory& m = game_.mem;
    const std::string q = game_.text.get(3, 4, repair ? 4 : 1);
    std::string cost;
    const int chars = static_cast<int>(q.size()) + 2; // (the length with its terminator, plus one)
    const int mx = m.at<int32_t>(0xa03b7c), my = m.at<int32_t>(0xa03b78);
    int x0, right;
    if (repair) {
        const int idx = selected_slot();
        const BuildingRecord b = bld(idx);
        const uint32_t type = b.type();
        const uint8_t item = m.at<uint8_t>(0x6a2288 + type * 0x24);
        const float lost = static_cast<float>(b.get<int32_t>(4)); // (as the original: +4 itself)
        const float price = static_cast<float>(m.at<int32_t>(kItemName + 0x14 + item * 0x114u));
        const float hp = static_cast<float>(m.at<int32_t>(0x6a2290 + type * 0x24));
        cost = game_.text.get(3, 4, 5) + std::to_string(static_cast<int>(lost * price / hp));
        m.at<int32_t>(0x6aeaac) = chars;
        x0 = 0xde;
        right = (chars - 1 + 0x70 + chars * 2) * 2;
    } else {
        m.at<int32_t>(0x6aeaa8) = chars;
        x0 = 0xef;
        right = chars * 6 + 0xef;
    }
    int hover = 0;
    if (mx >= x0 + 1 && mx < right) {
        if (my > 0x1b1 && my < 0x1bf)
            hover = 1;
        if (my > 0x1bf && my < 0x1cd)
            hover = 2;
    }
    if (repair) {
        text_.draw(q.c_str(), x0, 0x19b, chars, 2, 5, 2);
        text_.draw(cost.c_str(), x0, 0x1a7, chars, 2, 5, 2);
    } else {
        text_.draw(q.c_str(), x0, 0x1a7, chars, 2, 5, 2);
    }
    const int cx = chars * 3 + x0;
    text_.draw(game_.text.get(3, 4, 2).c_str(), cx, 0x1b3, chars, 3, 7, hover == 1 ? 2 : 1);
    text_.draw(game_.text.get(3, 4, 3).c_str(), cx, 0x1c1, chars, 3, 7, hover == 2 ? 2 : 1);
}

void Colony::draw_placement_info()
{
    // Colony_DrawPlacementInfo (0x45e140)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960), player = I(0x6d2c68);
    const uint32_t p188 = static_cast<uint32_t>(cur) * 0x188;
    if (B(0x83050c))
        game_.not_ported("colony: the ground battle's statistics (ShowGroundBattleStatistics)");
    const bool own = B(0x96f540 + p188) == static_cast<uint8_t>(player) && !B(0x96f584 + p188);
    const auto chosen = [&](const GroundUnit& g) {
        return (g.get<uint32_t>(0x188) & 0x8000000) && (player == -1 || g.get<int32_t>(0x194) == player);
    };
    bool panel = own;
    for (int i = 0; i < group_count() && !panel; i++)
        if (const GroundUnit* g = group(i); g && chosen(*g))
            panel = true;
    if (panel)
        sprite(0xc, 1, true);
    if (own) {
        const int type = I(0x96e330); // g_Colony_PlaceBuildingType
        const uint8_t item = B(0x6a2288 + static_cast<uint32_t>(type) * 0x24);
        text_.draw(mem_cstr(m, kItemName + item * 0x114u, 0x45).c_str(), 0x36, 0x8d, 0x10, 2, 5, 0x25);
        const std::string price = mem_cstr(m, 0x6ba9b0, 4) + std::to_string(item_get_price(game_, player, item));
        text_.draw(price.c_str(), 0xa0, 0x3d, 7, 2, 4, 0x25);
        const std::string energy = mem_cstr(m, 0x6ba9b4, 4) + std::to_string(I(0x6a2294 + static_cast<uint32_t>(type) * 0x24));
        text_.draw(energy.c_str(), 0xa0, 0x5c, 7, 2, 4, 0x25);
        const std::string workers = mem_cstr(m, 0x6ba9b8, 4) + std::to_string(I(0x6a2298 + static_cast<uint32_t>(type) * 0x24));
        text_.draw(workers.c_str(), 0xa0, 0x7b, 7, 2, 4, 0x25);
        int frame, x;
        if (I(0x6aeaf0) < 0) { // g_PingPongAnimFrame
            const int c = I(0x830508); // g_CombatEndAnimCounter
            frame = c % 8;
            x = (c / 8) * 0x5b + 0x9e;
        } else {
            frame = I(0x6aeaf0) + 8;
            x = 0x20a;
        }
        draw_.tiled(0x11, x, frame * 0x17, 0x3b, 0x94, 0x5b, 0x17, false); // UIImage_DrawRect
    }
    // with a unit of the player's waiting to land, the design name of the first waiting
    // unit (of any owner: the second loop drops the owner test)
    bool waiting = false;
    for (int i = 0; i < group_count() && !waiting; i++)
        if (const GroundUnit* g = group(i); g && chosen(*g))
            waiting = true;
    for (int i = 0; i < group_count() && waiting; i++)
        if (const GroundUnit* g = group(i); g && (g->get<uint32_t>(0x188) & 0x8000000)) {
            const uint8_t* d = unit_design(game_, g->get<int32_t>(0x194), g->get<int32_t>(0x15c));
            const std::string name(reinterpret_cast<const char*>(d), strnlen(reinterpret_cast<const char*>(d), 0x84));
            text_.draw(name.c_str(), 0x2c, 0x8d, 0x14, 2, 5, 2); // DrawText
            break;
        }
    int32_t& layer = I(0x6d1718);
    const bool left = B(0xa03b6a);
    if (!left && B(0x809acc))
        demolish_confirm_click();
    if (left || !B(0x809acc)) {
        if (B(0x809acc)) {
            layer = 2;
            prims_.panel(0xef, 0x1a4, I(0x6aeaa8) * 6, 0x2c, 0, 0x14, 0x1e, 0x3c, 0, 0xf, 0x19, 0x1e, false);
            layer = 1;
        }
        if (left) {
            if (B(0x77f5ad)) {
                layer = 2;
                prims_.panel(0xde, 0x198, I(0x6aeaac) * 6, 0x38, 0, 0x14, 0x1e, 0x3c, 0, 0xf, 0x19, 0x1e, false);
                layer = 1;
            }
            return;
        }
    }
    if (!B(0x77f5ad))
        return;
    const int mx = I(0xa03b7c), my = I(0xa03b78);
    if (mx > 0xde && mx < (I(0x6aeaac) * 3 + 0x6f) * 2 && my > 0x1b1 && my < 0x1bf) {
        const int idx = selected_slot();
        if (bld(idx).type())
            sync_multiplayer_state(game_, 0x133, player, {cur, idx});
        (void)game_.crt.rand(); // PlaySoundEffectFile(colony\Build_Building1 or 2)
    }
    B(0x77f5ad) = 0;
}

void Colony::draw_build_list()
{
    // Colony_DrawBuildList (0x45e7c0)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960), player = I(0x6d2c68);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec, up = static_cast<uint32_t>(player);
    if (const int t = I(0x788c88 + pd); t != -1) { // Colony_DrawSelfDestructCountdown
        text_.draw(game_.text.get(3, 5, 1).c_str(), 0x19f, 0x4e, 0x12, 2, 5, 2);
        text_.draw(game_.text.get(3, 5, 2).c_str(), 400, 0x5a, 0x12, 3, 5, 2);
        text_.draw(std::to_string(t / 0x14).c_str(), 0x1c2, 0x70, 3, 4, 5, 6); // DrawInt
        if (B(0x96f540 + static_cast<uint32_t>(cur) * 0x188) == static_cast<uint8_t>(player))
            text_.draw(game_.text.get(3, 5, 3).c_str(), 0x1c4, 0x8f, 6, 2, 5, 2);
    }
    if (B(0x96e31c) && I(0x99658c) == 0x1f) // the planet's name edited
        draw_text_edit(game_, draw_, text_);
    const int lx = I(0x6a7df0), ly = I(0x6a7df4);
    const int hover = I(0x824a00); // g_Colony_BuildListHoverItem
    const bool race5 = B(0x96e438 + up) == 5;
    if (B(0x7f8ab0) && 300u < static_cast<uint32_t>(I(0x99c550) - I(0x830510))) {
        int counts[0x38] = {};
        for (int slot = 1; slot <= I(0x99e2d0 + static_cast<uint32_t>(cur) * 4); slot++)
            counts[bld(slot).type()]++;
        for (int k = 0; k < 4; k++) // g_BuildingGroupNames
            text_.draw(game_.text.get(0x11, 3, 0x23 + k).c_str(), (k + 1) * 0x78 - 0x42 + lx, ly + 3, 0x12, 2, 7, 6);
        int row = 0;
        for (int item = 0x51; item <= 0x90; item++) {
            if (item % 16 == 1)
                row = 0;
            const uint32_t ui = static_cast<uint32_t>(item) * 0x114;
            if (B(0x982d7d + up + ui) != 5 ||
                (race5 && (item == 0x69 || item == 0x81 || item == 0x82 || item == 0x83)))
                continue;
            int colour = 3;
            if (count_units_of_type_on_planet(game_, cur, 1, true) == 0 && item != 0x51)
                colour = 1;
            const uint8_t btype = B(0x982d5f + ui); // g_Item_BuildingType
            if (B(0xbca274 + btype))               // g_Tutorial_BuildingDisabled
                colour = 0xc;
            if (item == hover)
                colour = 6;
            const int col = (item - 0x51) / 16 * 0x78;
            if (counts[btype] > 0)
                text_.draw(std::to_string(counts[btype]).c_str(), lx + col, ly + row * 0xd + 0x12, 2, 1, 7, 0xc); // DrawInt
            text_.draw(mem_cstr(m, kItemName + ui, 0x45).c_str(), lx + 8 + col, ly + row * 0xd + 0x11, 0x12, 2, 4, colour);
            row++;
        }
    }
    if (B(0x824a58)) // the tax levels
        for (int k = 0; k < 8; k++)
            text_.draw(game_.text.get(0x11, 5, 22 + k).c_str(), lx, k * 0xd + 3 + ly, 0x14, 2, 4, k == hover ? 6 : 3);
    if (B(0x779758)) // the auto-build modes
        for (int k = 0; k <= (race5 ? 0 : 2) + 6; k++)
            text_.draw(game_.text.get(0x11, 5, 30 + k).c_str(), lx, ly + 3 + k * 0xd, 0x14, 2, 4, k == hover ? 6 : 3);
    if (B(0x824fc0)) // the priorities 1..3
        for (int k = 1; k <= 3; k++)
            text_.draw(game_.text.get(0x11, 5, 41 + k).c_str(), lx, k * 0xd - 10 + ly, 0x14, 2, 4, k == hover ? 6 : 3);
    if (B(0x809acc))
        draw_confirm(false);
    if (B(0x77f5ad))
        draw_confirm(true);
    if (I(0xba13d8) == cur) // g_Temp_SelectedID_or_InvalidID
        text_.draw(game_.text.get(3, 2, 7).c_str(), 0xdc, 0x46, 0x82, 2, 0, 2);
}

} // namespace ig2::ui

namespace ig2::ui {

void Colony::draw_info_panel()
{
    // Colony_DrawInfoPanel (0x45d810)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(0x982960), player = I(0x6d2c68);
    const uint32_t pd = static_cast<uint32_t>(cur) * 0x8ec, p188 = static_cast<uint32_t>(cur) * 0x188;
    // the viewport set to the whole screen, the screen's halves from it
    {
        Device& dev = scene_.dev();
        scene_.half_w = static_cast<float>((dev.width() - 1) / 2);
        scene_.half_h = static_cast<float>((dev.height() - 1) / 2);
    }
    draw_rain();
    // (the second rain's drops, g_Weather_Rain2Count_Unused, are never made)
    const int saved = I(0x6ca1f0);
    const auto race = [&](int e) { return e == 0 ? std::string() : game_.text.get(0x11, 1, e + 0x21); };
    const std::string pname = mem_cstr(m, 0x96f520 + p188, 0x188);
    if (B(0x83044c)) { // g_GrWar_BannerShown: who took the planet, fading in
        int k = ((900 - I(0x830450)) * -10 + 9000) / 5;
        if (100 < k)
            k = 100;
        I(0x6ca1f0) = (I(0x6ca1f0) * k) / 100;
        const int owner = B(0x96f540 + p188);
        char buf[0x100];
        bool line = false;
        if (B(0x99c582)) {
            game_.not_ported("colony: the network game's versus banner");
        } else if (owner == player) {
            const int fleet = I(0x788c8c + pd); // the planet's fleet
            const uint8_t by = game_.fleet(fleet)[0x15];
            if (by != 0 && by <= 0xf) {
                std::snprintf(buf, sizeof buf, game_.text.get(3, 2, 5).c_str(), race(by).c_str(), pname.c_str());
                line = true;
            }
        } else if (owner != 0 && owner <= 0xf) {
            if (I(0x6d2c60) == 4) // g_Language
                std::snprintf(buf, sizeof buf, game_.text.get(3, 2, 6).c_str(), race(owner).c_str(), pname.c_str());
            else
                std::snprintf(buf, sizeof buf, game_.text.get(3, 2, 6).c_str(), pname.c_str(), race(owner).c_str());
            line = true;
        }
        if (line)
            text_.draw(buf, 200, 0x1e, 0x46, 2, 4, 2);
    }
    I(0x6ca1f0) = saved;
    const bool own = B(0x96f540 + p188) == static_cast<uint8_t>(player) && !B(0x96f584 + p188);
    if (own) {
        char buf[0x40];
        const int pop = I(0x96f548 + p188), need = I(0x96f570 + p188);
        std::snprintf(buf, sizeof buf, mem_cstr(m, 0x6ba9a0, 8).c_str(), pop - need);
        text_.draw(buf, 4, 0x196, 10, 3, 5, pop < need ? 6 : 1);
        const int made = I(0x96f568 + p188), used = I(0x96f56c + p188);
        std::snprintf(buf, sizeof buf, mem_cstr(m, 0x6ba9a8, 8).c_str(), made - used);
        text_.draw(buf, 0x57, 0x196, 10, 3, 5, made < used ? 6 : 1);
    }
    // turrets of one building selected: the building stands in for the selection
    bool from_group = false;
    if (selection_is_one_buildings_turrets() && !B(0x990a61) && !B(0x96e40c) &&
        B(0x96f540 + p188) == static_cast<uint8_t>(player)) {
        from_group = true;
        for (int i = 0; i < group_count(); i++)
            if (const GroundUnit* g = group(i); g && (g->raw[0x188] & 8)) {
                I(0x992ccc) = g->get<int32_t>(0x238);
                break;
            }
    }
    if (const int sel = I(0x992ccc); sel > 0) {
        const BuildingRecord b = bld(sel);
        const bool mine = !B(0x96f584 + p188) && B(0x96f540 + p188) == static_cast<uint8_t>(player);
        if (mine && b.get<int32_t>(4) > 0 && !(b.raw[0x19] & 0x10))
            sprite(1, 1, true);
        if (mine && !(b.raw[0x19] & 0x10)) {
            sprite(2, 1, true);
            sprite(0x1d, ((b.raw[0x19] & 0x20) >> 5) + 1, true);
        }
    }
    if (from_group)
        I(0x992ccc) = 0;
    if (!starmap_)
        return;
    starmap_->build_planet_problem_list();
    I(0x999f5c) = 1; // g_Starmap_CurrentViewMode
    if (B(0x808ef2))
        starmap_->planet_info_texts(0x140, 0x22);
    // SelectionInfo_Draw(0x32, 0x1a8, 0): in the colony with a selection, its own lines
    if (I(0x99c008) == 3 && I(0x809ac0) != 0) // g_CurrentViewMode, g_Colony_SelectionKind
        draw_selection_info(0x32, 0x1a8);
    else
        starmap_->selection_info(0x32, 0x1a8, 0);
    // (then the viewport and the screen halves go to the preview's box, 27..169 x
    // 40..136, for the preview pass, which is not ported)
}

void Colony::draw_selection_info(int x, int y)
{
    // Colony_DrawSelectionInfo (0x4649d0)(x, y): the selection's lines in the box at
    // the bottom left. Editing the planet's name with a selection ends the edit, the
    // name back from its copy (0x990b18).
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int kind = I(0x809ac0);
    bool building = kind == 2;
    if (B(0x96e31c) && I(0x99658c) == 0x1f) {
        if (kind == 1 || kind == 2) {
            B(0x96e31c) = 0;
            const std::string saved = mem_cstr(m, 0x990b18, 0x100);
            std::memcpy(text_edit_buffer(game_), saved.c_str(), saved.size() + 1);
        } else {
            building = false;
        }
    }
    if (building) {
        const int sel = I(0x992ccc);
        if (sel < 1)
            return;
        const BuildingRecord b = bld(sel);
        const uint32_t t = 0x6a2288 + static_cast<uint32_t>(b.type()) * 0x24; // g_BuildingTypeData
        const uint8_t item = B(t);
        const int mafia = item - 0x51;
        if ((b.raw[0x19] & 0x10) && mafia >= 1 && mafia <= 0x3f)
            text_.draw(mem_cstr(m, m.at<uint32_t>(0x7faa28 + static_cast<uint32_t>(mafia) * 4), 0x100).c_str(), x, y + 3, 0x13,
                       2, 0xc, 0x22);
        else
            text_.draw(mem_cstr(m, kItemName + item * 0x114u, 0x45).c_str(), x, y + 3, 0x13, 2, 0xc, 0x22);
        // a bar: 48 wide, colour 7 above half, 3 above a quarter, else 6
        const auto bar = [&](int bx, int by, float frac) {
            draw_.box(bx, by, 0x32, 5, 0, 0xff, false);
            const int colour = frac <= 0.5f ? (frac <= 0.25f ? 6 : 3) : 7;
            draw_.box(bx + 1, by + 1, static_cast<int>(frac * 48.0f), 3, colour, 0xff, false);
        };
        const int hp = m.at<int32_t>(t + 8); // g_BuildingType_HitPoints
        bar(x + 0x30, y + 0x18, static_cast<float>(hp - b.get<int32_t>(4)) / static_cast<float>(hp));
        text_.draw(game_.text.get(3, 2, 0xb).c_str(), x, y + 0x18, 0x13, 1, 0xc, 0x23);
        const uint8_t produces = B(t + 1);
        if (!(b.raw[0x19] & 1)) {
            if (b.get<int16_t>(8) == 0) {
                text_.draw(game_.text.get(3, 2, 0xe).c_str(), x, y + 0xf, 0x13, 1, 0xc, 0x23);
                if (produces)
                    text_.draw(game_.text.get(3, 2, 0xf).c_str(), x, y + 0x21, 0x13, 1, 0xc, 0x23);
            } else { // being built
                text_.draw(game_.text.get(3, 2, 0x10).c_str(), x, y + 0xf, 0x13, 1, 0xc, 0x23);
                text_.draw(game_.text.get(3, 2, 0x11).c_str(), x, y + 0x21, 0x13, 1, 0xc, 0x23);
                const int total = m.at<int32_t>(t + 4);
                bar(x + 0x30, y + 0x21,
                    static_cast<float>(total - b.get<uint16_t>(8) / 0x32) / static_cast<float>(total));
            }
        } else {
            // working: "efficiency" (its "%" cut) and the building's efficiency
            const std::string label = game_.text.get(3, 2, 0xc);
            std::string shown = label;
            if (!shown.empty() && shown.back() == '%')
                shown.pop_back();
            text_.draw(shown.c_str(), x, y + 0xf, 0, 1, 0xc, 0x23);
            const int v = b.get<int16_t>(0x1e) * 100;
            const int eff = (v + ((v >> 31) & 0xff)) >> 8;
            const std::string pct = std::to_string(eff) + mem_cstr(m, eff == 100 ? 0x6bb13c : 0x6bb138, 4);
            text_.draw(pct.c_str(), x + static_cast<int>(label.size()) * 6, y + 0xf, 4, 1, 0xe, eff == 100 ? 0x23 : 6);
            if (produces) {
                const std::string what = game_.text.get(3, 2, 0xd);
                text_.draw(what.c_str(), x, y + 0x21, 0xf, 1, 0xc, 0x23);
                const int raw = b.raw[0x18] * m.at<int32_t>(t + 0x14) * b.get<int16_t>(0x1e);
                int out = (raw + ((raw >> 31) & 0xff)) >> 8;
                if (produces == 3)
                    out = (planet_get_production_percent(game_, I(0x982960)) * out) / 100;
                if (b.type() == 6 && planet_has_info_tag(game_, I(0x982960), -0x215c))
                    out = 5000;
                if (b.type() == 7 && planet_has_info_tag(game_, I(0x982960), -0x215c))
                    out = 7000;
                const uint32_t icons[4] = {0x830584, 0x6bb140, 0x6bb144, 0x6bb148};
                char buf[100];
                std::snprintf(buf, sizeof buf, "%s%d", mem_cstr(m, icons[produces & 3], 4).c_str(), out);
                text_.draw(buf, x + static_cast<int>(what.size()) * 6, y + 0x20, 7, 2, 0xc, 0x23);
            }
        }
    }
    if (I(0x809ac0) == 1) {
        if (selection_is_one_buildings_turrets()) {
            // the turrets' building in their place
            I(0x809ac0) = 2;
            for (int i = 0; i < group_count(); i++)
                if (const GroundUnit* g = group(i); g && (g->raw[0x188] & 8)) {
                    I(0x992ccc) = g->get<int32_t>(0x238);
                    break;
                }
            draw_selection_info(x, y);
            I(0x809ac0) = 1;
            I(0x992ccc) = 0;
        } else {
            draw_unit_selection_info(x, y);
        }
    }
}

int Colony::selection_item_shown()
{
    // Colony_GetSelectionItemShown (0x4312f0): the selected units'
    // +0x1d0 bits counted (bit 4 never: the index skips it), and one of the bits found
    // shown in turn, a new one every 120 frames: its equipment item (0 for none). An
    // index above 0x11 leaves the caller's variable as it was (uninitialised there);
    // 0 here.
    Memory& m = game_.mem;
    int counts[32] = {};
    for (int i = 0; i < group_count(); i++) {
        const GroundUnit* g = group(i);
        if (!g || !(g->raw[0x188] & 8))
            continue;
        const uint32_t bits = g->get<uint32_t>(0x1d0);
        uint32_t bit = 1;
        for (int k = 0; k < 0x1f; k++) {
            if (bit & bits)
                counts[k]++;
            bit *= 2;
            if (bit == 0x10) {
                k++;
                bit = 0x20;
            }
        }
    }
    int found[32];
    int n = 0;
    for (int k = 0; k < 0x20; k++)
        if (counts[k])
            found[n++] = k;
    if (n == 0)
        return 0;
    const int t = static_cast<int>(m.at<float>(0x830440)) / 0x78; // g_GameTime_Frames
    static const int items[0x12] = {0xa6, 0xa3, 0xa8, 0x9d, 0x95, 0x9c, 0x9a, 0x9b, 0xa1,
                                    0xa2, 0xa4, 0xa5, 0xa9, 0xa7, 0xaa, 0xab, 0xac, 0xad};
    const int k = found[t % n];
    return k <= 0x11 ? items[k] : 0;
}

void Colony::draw_unit_selection_info(int x, int y)
{
    // Colony_DrawSelectionInfo (0x4649d0), kind 1 (ground units), the units not one
    // building's turrets: for one unit its name, owner, health and orders, for more
    // their count; then the equipment shown in turn
    Memory& m = game_.mem;
    int count = 0;
    GroundUnit* first = nullptr;
    for (int i = 0; i < group_count(); i++) {
        GroundUnit* g = group(i);
        if (!g || !(g->raw[0x188] & 8))
            continue;
        if (!first)
            first = g;
        if (!(g->get<uint32_t>(0x188) & 2))
            count++;
    }
    const auto fmt = [](const std::string& f, int v) {
        char buf[200];
        std::snprintf(buf, sizeof buf, f.c_str(), v);
        return std::string(buf);
    };
    std::string last;
    if (count == 1 && first) {
        GroundUnit& u = *first;
        const uint32_t f = u.get<uint32_t>(0x188);
        const int owner = u.get<int32_t>(0x194);
        if (f & 0x4000000) {
            text_.draw(game_.text.get(3, 2, 0x12).c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf); // a turret
        } else if (!(f & 0x20000)) {
            // the design's name, and the chassis's at the bottom (left as it was for a
            // chassis above 4; the port draws nothing then)
            const int chassis = u.get<int32_t>(0x134);
            const uint8_t* d = unit_design(game_, u.get<int32_t>(0x198), u.get<int32_t>(0x15c));
            const std::string name(reinterpret_cast<const char*>(d), strnlen(reinterpret_cast<const char*>(d), 0x84));
            text_.draw(name.c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf);
            if (chassis >= 0 && chassis <= 4)
                text_.draw(game_.text.get(3, 2, 0x17 + chassis).c_str(), 9, 0x1d1, 7, 1, 0xd, 1);
        } else {
            // a mine, by its kind
            const uint32_t k = u.get<uint32_t>(0x1d0);
            if (k & 0x4000)
                text_.draw(game_.text.get(3, 2, 0x13).c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf);
            if (k & 0x8000)
                text_.draw(game_.text.get(3, 2, 0x14).c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf);
            if (k & 0x100)
                text_.draw(game_.text.get(3, 2, 0x15).c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf);
            if (k & 2)
                text_.draw(game_.text.get(3, 2, 0x16).c_str(), x, y + 3, 0x13, 2, 0xc, owner + 0xf);
        }
        text_.draw(game_.text.get(0x11, 1, owner + 0x21).c_str(), x, y + 0xf, 0x13, 1, 0xc, owner + 0xf); // g_Empire_RaceNames_Array
        text_.draw(game_.text.get(3, 2, 0x1c).c_str(), x, y + 0x18, 0xf, 1, 0xc, 0x23);
        // the first member's hit points of +0x158
        const float hp = static_cast<float>(u.list154.empty() ? 0 : u.list154[0]);
        const float frac = hp / static_cast<float>(u.get<int32_t>(0x158));
        draw_.box(x + 0x30, y + 0x18, 0x32, 5, 0, 0xff, false);
        const int colour = frac <= 0.5f ? (frac <= 0.25f ? 6 : 3) : 7;
        draw_.box(x + 0x31, y + 0x19, static_cast<int>(frac * 48.0f), 3, colour, 0xff, false);
        if (!(f & 0x20000)) {
            int v = static_cast<int>(u.get<float>(0x148));
            if (v == 1)
                v = 0;
            text_.draw(fmt(game_.text.get(3, 2, 0x1d), v).c_str(), x, y + 0x21, 0x13, 1, 0xc, 0x23);
            const uint32_t k = u.get<uint32_t>(0x1d0);
            if (k & 0x10)
                text_.draw(fmt(game_.text.get(3, 2, 0x1e), u.get<int32_t>(0x120)).c_str(), x + 0x40, y + 0x21, 0x13, 1, 0xc, 0x23);
            if (k & 0x20)
                text_.draw(fmt(game_.text.get(3, 2, 0x1f), u.get<int32_t>(0x288)).c_str(), x + 0x40, y + 0x21, 0x13, 1, 0xc, 0x23);
            if (k & 8)
                text_.draw(fmt(game_.text.get(3, 2, 0x20), u.get<int32_t>(0x288)).c_str(), x + 0x40, y + 0x21, 0x13, 1, 0xc, 0x23);
        }
        const int item = selection_item_shown();
        if (item == 0)
            return;
        char buf[200];
        std::snprintf(buf, sizeof buf, mem_cstr(m, 0x6bb154, 4).c_str(), mem_cstr(m, kItemName + static_cast<uint32_t>(item) * 0x114, 0x45).c_str());
        last = buf;
    } else {
        // the count, the first selected one's owner
        text_.draw(fmt(game_.text.get(3, 2, 0x21), count).c_str(), x, y + 6, 0x13, 1, 0xc, 0x23);
        if (first)
            text_.draw(game_.text.get(0x11, 1, first->get<int32_t>(0x194) + 0x21).c_str(), x, y + 0xf, 0x13, 1, 0xc,
                       first->get<int32_t>(0x194) + 0xf);
        const int item = selection_item_shown();
        char buf[200];
        std::snprintf(buf, sizeof buf, mem_cstr(m, 0x6bb158, 4).c_str(), mem_cstr(m, kItemName + static_cast<uint32_t>(item) * 0x114, 0x45).c_str());
        last = buf;
    }
    text_.draw(last.c_str(), x, y + 0x2a, 0x14, 1, 0xc, 0x23);
}

} // namespace ig2::ui
