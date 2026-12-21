// The info screen's draws: the panels, the lines, the lists, the details, the chart
// and the texts (InfoUI_Draw* of the original, misc.c ≈ 59450-63250).
#include "ui/info.h"

#include "ui/device.h"
#include "ui/starmap.h"
#include "ui/text.h"
#include "ui/uibox.h"
#include "ui/uiprim.h"

#include "core/ai_daily.h"
#include "core/charts.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/starmap_sim.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

constexpr uint32_t kOpened = 0x967144, kClosing = 0x96d8c0, kOpenFrame = 0x96daf8, kOpenFrameEnd = 0x6d2124;
constexpr uint32_t kShowCharts = 0x962080, kShowScenario = 0x96b614;
constexpr uint32_t kTaxOpen = 0x96d8c1, kAutoOpen = 0x962078, kPrioOpen = 0x966b70;
constexpr uint32_t kListX = 0x6d2118, kListY = 0x6d211c, kListHover = 0x96b64c;
constexpr uint32_t kRelease = 0x961ff8, kGlow = 0x96de60, kSlide = 0x966594, kShine = 0x962040;
constexpr uint32_t kSelAsset = 0x96b620, kScroll = 0x96714c, kAssetOpen = 0x96dafc;
constexpr uint32_t kDetailScroll = 0x96d8b0, kDetailLines = 0x96dea8, kDescScroll = 0x96db00;
constexpr uint32_t kBudgetX = 0x96b61c, kBudgetY = 0x96b618;
constexpr uint32_t kAssetEmpire = 0x96de9c, kTotal = 0x96b624, kPanelSet = 0x966b78;
constexpr uint32_t kPlayer = 0x6d2c68, kCheat = 0x99c68c, kMult = 0x6ca1f0, kLayer = 0x6d1718;
constexpr uint32_t kTick = 0x98fff0; // g_GameTotalTickCount
constexpr uint32_t kTopProblems = 0x96db08, kTopCount = 0x96deac; // g_Planet_TopProblems, count

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); }
uint32_t planet(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; }

std::string cstr(const uint8_t* p, std::size_t n)
{
    std::string r;
    for (std::size_t i = 0; i < n && p[i]; i++)
        r += static_cast<char>(p[i]);
    return r;
}

template <typename... A> std::string fmt(const std::string& f, A... a)
{
    char buf[0x200];
    std::snprintf(buf, sizeof buf, f.c_str(), a...);
    return buf;
}

} // namespace

void Info::text(const std::string& s, int x, int y, int len, int font, int flags, int colour)
{
    text_.draw(s.c_str(), x, y, len, font, flags, colour); // DrawText (DrawFormattedText is the same)
}

void Info::add_line(std::vector<TLVertex>& list, int x1, int y1, uint32_t c1, int x2, int y2, uint32_t c2)
{
    // Line2D_AddToList (0x4a8e00): the ends scaled from 640 x 480, z 1, rhw 0.5
    const int W = scene_.dev().width() - 1, H = scene_.dev().height() - 1;
    TLVertex a, b;
    a.x = static_cast<float>((W * x1) / 0x27f);
    a.y = static_cast<float>((H * y1) / 0x1df);
    a.z = 1.0f;
    a.rhw = 0.5f;
    a.diffuse = c1;
    b.x = static_cast<float>((W * x2) / 0x27f);
    b.y = static_cast<float>((H * y2) / 0x1df);
    b.z = 1.0f;
    b.rhw = 0.5f;
    b.diffuse = c2;
    list.push_back(a);
    list.push_back(b);
}

void Info::draw_vertex_array(const std::vector<TLVertex>& list, bool z, bool additive)
{
    // DrawVertexArray (0x4fe4c0)(list, lines, z, additive): a line list, no texture, no
    // Z writes; additive is ONE / ONE, else SRCALPHA / INVSRCALPHA
    if (list.empty())
        return;
    RenderState rs;
    rs.blend = true;
    rs.src = additive ? kOne : kSrcAlpha;
    rs.dst = additive ? kOne : kInvSrcAlpha;
    rs.z_enable = z;
    rs.z_write = false;
    scene_.dev().draw_lines(rs, nullptr, list.data(), static_cast<int>(list.size()));
}

void Info::draw_line_table(int x1, int y1, int x2, int y2, int colour, int alpha)
{
    // DrawLine_TableColour (0x4988e0): the colour table's entry times
    // g_ColorIntensityMultiplier / 100, then DrawLine (0x46d2a0): scaled from 640 x 480,
    // SRCALPHA / INVSRCALPHA, Z off
    Memory& m = game_.mem;
    const int k = m.at<int32_t>(kMult);
    const uint32_t c = 0x6bb328 + static_cast<uint32_t>(colour) * 4;
    const uint32_t r = static_cast<uint32_t>((m.at<uint8_t>(c) * k) / 100) & 0xff;
    const uint32_t g = static_cast<uint32_t>((m.at<uint8_t>(c + 1) * k) / 100) & 0xff;
    const uint32_t b = static_cast<uint32_t>((m.at<uint8_t>(c + 2) * k) / 100) & 0xff;
    const uint32_t argb = (static_cast<uint32_t>(alpha) & 0xff) << 24 | r << 16 | g << 8 | b;
    const int W = scene_.dev().width() - 1, H = scene_.dev().height() - 1;
    TLVertex v[2];
    v[0].x = static_cast<float>((W * x1) / 0x27f);
    v[0].y = static_cast<float>((H * y1) / 0x1df);
    v[1].x = static_cast<float>((W * x2) / 0x27f);
    v[1].y = static_cast<float>((H * y2) / 0x1df);
    for (TLVertex& t : v) {
        t.z = 0.0f;
        t.rhw = 1.0f;
        t.diffuse = argb;
    }
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    scene_.dev().draw_lines(rs, nullptr, v, 2);
}

void Info::draw_panels()
{
    // InfoUI_DrawPanels (0x4a9960): from 15 frames before the opening's end, the
    // statistics panel (its width eases in and out with the frame), the rows' boxes,
    // the summary's boxes, the scroll bar and its thumb, the three list buttons of an
    // own planet, the money limit's panel, and the open list's panel on layer 2. The
    // boxes are filled with the screen's texture (g_InfoUI_PanelTexScroll_NeverSet
    // moves it, never set).
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    const float frame = F(kOpenFrame), end = F(kOpenFrameEnd);
    const float end15 = end + 15.0f;
    int ease = 0;
    float k = 0.0f;
    if (end15 <= frame)
        ease = ftol((1.0 - ((static_cast<double>(frame - end) - 15.0) / 15.0)) * 200.0);
    if (frame < end15 && end < frame)
        ease = ftol(static_cast<double>((frame - end) * 200.0f) / 15.0);
    if (frame < end && end - 15.0f <= frame) {
        const double d = 1.0 - (static_cast<double>(frame) - 30.0) / 15.0;
        ease = ftol(d * 200.0);
        k = static_cast<float>(d);
    }
    if (!(end - 15.0f <= frame))
        return;
    const float su = 0.005f;
    prims_.set_panel(0, kPanelSet, 387.0f, 271.0f, static_cast<float>(0xe2 - ease), 183.0f, false, {0, 54, 90, 100},
                     {0, 90, 130, 30}, su, su);
    const float tex = F(0x967050); // g_InfoUI_PanelTexScroll_NeverSet
    const int a = ftol((1.0 - static_cast<double>(F(kSlide)) / 100.0) * 255.0);
    for (int i = 0; i < 4; i++) {
        const int x = ftol(static_cast<double>(k + 15.0f));
        const float s20 = tex * 20.0f;
        const int y = i * 0x37 + 0xf8;
        if (!B(kAssetOpen)) {
            prims_.fill_rounded(x, y, 0x10f, 0x35, 0, 0x22, 0x32, a, false, su, su, 0, s20);
            prims_.fill_rounded(x - 8, y + 4, 10, 0x2d, 0, 0x22, 0x32, a, false, su, su, s20, s20);
            prims_.fill_rounded(x - 0xf, y + 0xe, 9, 0x19, 0, 0x22, 0x32, a, false, su, su, s20, s20);
        } else {
            prims_.fill_rounded(x, y, 0x10f, i == 3 ? 0x35 : 0x3a, 0, 0x22, 0x32, a, false, su, su, s20, 0);
            prims_.fill_rounded(x - 8, y + 4, 10, 0x2d, 0, 0x22, 0x32, a, false, su, su, s20, 0);
            prims_.fill_rounded(x - 0xf, y + 0xe, 9, 0x19, 0, 0x22, 0x32, a, false, su, su, s20, 0);
        }
    }
    {
        const float s18 = tex * 18.0f;
        prims_.fill_rounded(0x9d, 0x92, 0x14a, 0x53, 0, 0x22, 0x32, a, false, su, su, 0, s18);
        prims_.fill_rounded(0x87, 0xa1, 0x1a, 0x3e, 0, 0x22, 0x32, a, false, su, su, 0, s18);
        prims_.fill_rounded(0x1e3, 0xa1, 0x13, 0x3e, 0, 0x22, 0x32, a, false, su, su, 0, s18);
        prims_.fill_rounded(0x1f2, 0xa6, 8, 0x34, 0, 0x22, 0x32, a, false, su, su, 0, s18);
    }
    prims_.panel(0x127, 0x10b, 10, 0xb4, 0, 0x36, 0x5a, 100, 0, 0x5a, 0x82, 0x1e, false, su, su, 0, 0);
    {
        // the thumb: 4 / total of the bar, at scroll x 180 / total
        float len = 178.0f, off = 1.0f;
        if (4 < I(kTotal)) {
            const float total = static_cast<float>(I(kTotal));
            len = 4.0f / total;
            len = len * 180.0f;
            off = 180.0f / total * static_cast<float>(I(kScroll)) + 1.0f;
        }
        prims_.panel(0x128, ftol(static_cast<double>(off + 267.0f)), 8, ftol(static_cast<double>(len)), 0, 0x36, 0x5a,
                     100, 0, 0x5a, 0x82, 0x1e, false, su, su, 0, 0);
    }
    const int sel = I(kSelAsset);
    if (B(kAssetOpen) && sel >= 0 && static_cast<std::size_t>(sel) * 2 < assets_list_.size() &&
        assets_list_[static_cast<std::size_t>(sel) * 2] == 0 && I(kAssetEmpire) == I(kPlayer)) {
        for (int y : {0x162, 0x170, 0x17e})
            prims_.panel(0x85, y, 100, 0xd, 0, 0x14, 0x1e, 0x3c, 0, 0xf, 0x19, 0x1e, false, su, su, 0, 0);
    }
    const float f = 1.0f - F(kSlide) / 100.0f;
    if (I(kAssetEmpire) == I(kPlayer))
        prims_.set_panel(1, kPanelSet, 280.0f, 209.0f, 100.0f, 8.0f, false, {0, 34, 50, f * 155.0f + 100.0f},
                         {0, 60, 100, f * 225.0f + 30.0f}, su, su);
    const auto list_panel = [&](int h) {
        m.at<int32_t>(kLayer) = 2;
        prims_.panel(I(kListX) - 6, I(kListY) - 2, 0x82, h, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false, 0, 0, 0, 0);
        m.at<int32_t>(kLayer) = 1;
    };
    if (B(kTaxOpen))
        list_panel(0x6c);
    if (B(kAutoOpen))
        list_panel((m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(I(kPlayer))) != 5 ? 8 : 6) * 13 + 0x11);
    if (B(kPrioOpen))
        list_panel(0x2b);
}

void Info::draw_lines()
{
    // InfoUI_DrawLines (0x4aa1c0): the rows' rules (dimmed with the slide, and with the
    // closing), each empire name's underline in its colour, fading to its ends, and
    // the budget triangle's release animation: six triangles shrinking from the
    // corners to the point
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    const float frame = F(kOpenFrame), end = F(kOpenFrameEnd);
    float s = static_cast<float>(static_cast<double>(F(kSlide)) / 100.0);
    if (m.at<uint8_t>(kClosing)) {
        if (frame < end && end - 15.0f <= frame)
            s = static_cast<float>(1.0 - (static_cast<double>(frame) - 30.0) / 15.0);
        if (!(end - 15.0f <= frame))
            return;
    }
    std::vector<TLVertex> list;
    const uint32_t c = ((static_cast<uint32_t>(ftol(static_cast<double>(s) * 34.0)) | 0xffff0000u) << 8) |
                       static_cast<uint32_t>(ftol(static_cast<double>(s) * 50.0));
    if (!m.at<uint8_t>(kAssetOpen)) {
        for (int y = 0xf9; y < 0x1d5; y += 0x37) {
            add_line(list, 0x1d, y, c, 0x104, y, c);
            add_line(list, 0x1d, y + 0x34, c, 0x104, y + 0x34, c);
        }
    } else {
        add_line(list, 0x1d, 0xf9, c, 0x104, 0xf9, c);
        add_line(list, 0x1d, 0x1d2, c, 0x104, 0x1d2, c);
    }
    if (F(kSlide) != 0.0f) {
        for (uint32_t i = 0; i < 8; i++) {
            const uint32_t t = 0x6bb368 + i * 4; // the colour table from entry 16
            const auto ch = [&](uint32_t b) {
                return static_cast<uint32_t>(ftol(static_cast<double>(static_cast<float>(m.at<uint8_t>(t + b)) * F(kSlide)) / 100.0));
            };
            const uint32_t col = (((ch(0) | 0xffffff00u) << 8 | ch(1)) << 8) | ch(2);
            const int x = m.at<int32_t>(0x6d20d8 + i * 4); // g_InfoUI_EmpireNameX
            add_line(list, x, 0x6b, 0xff000000u, x + 0x1b, 0x6b, col);
            add_line(list, x + 0x1b, 0x6b, col, x + 0x36, 0x6b, 0xff000000u);
        }
    }
    if (F(kRelease) != 100.0f) {
        for (int i = 0, j = 0; j < 0x30; j += 8, i++) {
            float d = F(kRelease) - static_cast<float>(j);
            if (!(0.0f <= d && d <= 50.0f))
                continue;
            d = static_cast<float>(static_cast<double>(d) / 50.0);
            const float u = 1.0f - d;
            const float bx = static_cast<float>(m.at<int32_t>(kBudgetX)) * u;
            const float by = static_cast<float>(m.at<int32_t>(kBudgetY)) * u;
            const float xa = d * 265.0f + bx, ya = d * 48.0f + by;
            const float xb = d * 376.0f + bx, yb = ya;
            const float xc = d * 320.0f + bx, yc = d * 111.0f + by;
            const float t = 1.0f - static_cast<float>(i) / 6.0f;
            const uint32_t col = ((static_cast<uint32_t>(ftol(static_cast<double>(t) * 100.0)) | 0xffff0000u) << 8) |
                                 static_cast<uint32_t>(ftol(static_cast<double>(t) * 200.0));
            const int iya = ftol(ya), ixb = ftol(xb), iyb = ftol(yb), ixa = ftol(xa);
            add_line(list, ixa, iya, col, ixb, iyb, col);
            const int iyc = ftol(yc), ixc = ftol(xc);
            add_line(list, ixb, iyb, col, ixc, iyc, col);
            add_line(list, ixc, iyc, col, ixa, iya, col);
        }
    }
    draw_vertex_array(list, false, true);
}

void Info::draw_lists()
{
    // InfoUI_DrawLists (0x4b0890)
    Memory& m = game_.mem;
    m.at<int32_t>(kMult) = 100;
    draw_asset_list(0x46, 0xf9);
    draw_description_log();
    draw_chart(m.at<int32_t>(0x96b628)); // g_InfoUI_SelectedStat
    draw_empire_summary();
    draw_lines();
    m.at<int32_t>(kMult) = 100;
    draw_money_limit_slider();
    draw_budget_percentages();
    m.at<int32_t>(kMult) = 100;
}

void Info::draw_texts()
{
    // InfoUI_DrawTexts (0x4b08f0): the empire list, and the open list's entries (the
    // one under the mouse lit)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    draw_empire_list(0x28, 0x75);
    const auto colour = [&](int i) { return i == I(kListHover) ? 6 : 3; };
    if (m.at<uint8_t>(kTaxOpen))
        for (int i = 0; i <= 7; i++) // g_TaxLevelNames
            text(game_.text.get(0x11, 5, 0x16 + i), I(kListX), I(kListY) + 3 + i * 0xd, 0x14, 2, 4, colour(i));
    if (m.at<uint8_t>(kAutoOpen)) {
        const int last = (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(I(kPlayer))) != 5 ? 2 : 0) + 6;
        for (int i = 0; i <= last; i++) // g_AutoBuildModeNames
            text(game_.text.get(0x11, 5, 0x1e + i), I(kListX), I(kListY) + 3 + i * 0xd, 0x14, 2, 4, colour(i));
    }
    if (m.at<uint8_t>(kPrioOpen))
        for (int i = 1; i <= 3; i++) // g_PlanetPriorityNames
            text(game_.text.get(0x11, 5, 0x29 + i), I(kListX), I(kListY) - 10 + i * 0xd, 0x14, 2, 4, colour(i));
    m.at<int32_t>(kMult) = ftol(static_cast<double>(m.at<float>(kSlide)));
    m.at<int32_t>(kMult) = 100;
}

void Info::draw_asset_list(int x, int y)
{
    // InfoUI_DrawAssetList (0x4adab0): the shown rows (a planet glows yellow when its
    // worst problem is above 50 or its morale is low), or the open asset's details
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    m.at<int32_t>(kMult) = ftol(static_cast<double>(m.at<float>(kSlide)));
    const auto kind_at = [&](int a) { return assets_list_[static_cast<std::size_t>(a) * 2]; };
    const auto id_at = [&](int a) { return assets_list_[static_cast<std::size_t>(a) * 2 + 1]; };
    if (!m.at<uint8_t>(kAssetOpen)) {
        for (int row = 0; row < 4; row++, y += 0x38) {
            const int a = I(kScroll) + row;
            if (I(kTotal) <= a || static_cast<std::size_t>(a) * 2 + 1 >= assets_list_.size())
                break;
            if (kind_at(a) == 0) {
                const int p = id_at(a);
                list_top_problems(p);
                const uint32_t P = planet(p);
                uint8_t& on = m.at<uint8_t>(0x96db68 + static_cast<uint32_t>(row) * 0xb0 + 0x1c); // g_InfoUI_RowLightOn
                Row& R = rows_[row];
                if (I(P + 0x118 + static_cast<uint32_t>(I(kTopProblems + 4)) * 4) / 10000 < 0x33 && 1 < I(P + 0x30) / 100) {
                    if (on) {
                        remove_light(R.planet, R.light);
                        on = 0;
                    }
                } else {
                    const uint32_t b = static_cast<uint32_t>(ftol(((std::sin(static_cast<double>(m.at<float>(kGlow))) + 1.0) * 150.0) / 2.0 + 14.0)) & 0xff;
                    const uint32_t colour = 0x0e0e00u | b;
                    if (!on) {
                        R.light = add_ambient(R.planet, colour);
                        on = 1;
                    } else {
                        set_light_colour(R.planet, R.light, colour);
                    }
                }
                draw_planet_row(x, y, id_at(a));
            }
            if (kind_at(a) == 1)
                draw_fleet_header(x, y, id_at(a));
        }
    } else {
        const int sel = I(kSelAsset);
        if (sel >= 0 && static_cast<std::size_t>(sel) * 2 + 1 < assets_list_.size()) {
            if (kind_at(sel) == 0)
                draw_planet_details(x - 9, y + 4, id_at(sel));
            if (kind_at(sel) == 1)
                draw_fleet_details(x - 9, y + 4, id_at(sel));
        }
    }
    m.at<int32_t>(kMult) = 100;
}

void Info::draw_planet_row(int x, int y, int p)
{
    // InfoUI_DrawPlanetRow (0x4abaa0): the name, the owner's race, the population (or,
    // unowned, the growth rate), then, of an own planet, the morale and its problems
    // in turn (every 30 ticks; a bug kept: the ticker restarts with the current
    // planet, not this one) and the production queue's head (the ship and the tank
    // queues in turn), shortened to fit
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    if (!B(kOpened) || B(kClosing))
        return;
    list_top_problems(p);
    const uint32_t P = planet(p);
    radar_update_empire_ranges(game_);
    const int player = I(kPlayer);
    const bool cheat = B(kCheat) != 0;
    const int16_t virus = m.at<int16_t>(P + 0xb8);
    if (cheat && 0 < virus)
        text(std::to_string(virus), x, y - 6, 0x13, 2, 0xc, 0x22);
    text(mem_cstr(m, P, 0x20), x, y + 3, 0x13, 2, 0xc, 0x22);
    const int owner = B(P + 0x20);
    text(owner == 0 ? std::string() : game_.text.get(0x11, 1, owner + 0x21), x, y + 0xf, 0x13, 1, 0xc, 0x23);
    if (owner == 0) {
        const int rate = I(0x6d3c50 + (static_cast<uint32_t>(B(P + 0x21)) * 9 + B(P + 0x22)) * 4); // g_RacePlanetTypeGrowthRate
        text(std::to_string(rate) + "% " + game_.text.get(0x11, 5, 0x15), x, y + 0x18, 0x13, 1, 0xc, 0x23); // g_PlanetText_PopGrow
    } else if (owner == player || (player == 7 && B(P + 0xcb) == 0) || B(P + 0xc4 + static_cast<uint32_t>(player)) || cheat) {
        text(fmt(game_.text.get(2, 3, 1) + ": %d (%+d)", I(P + 0x28), I(P + 0x2c)), x, y + 0x18, 0x13, 1, 0xc, 0x23);
    }
    if (owner != player && (!cheat || owner == 0))
        return;
    int32_t& tick = I(0x96df34);
    int32_t& line = I(0x96df38);
    int32_t& tplanet = I(0x96df3c);
    const int now = I(kTick);
    if (I(0x982960) != tplanet) { // g_CurrentPlanetID
        tick = now;
        line = 0;
        tplanet = I(0x982960);
    }
    for (int d = now - tick; 0x1d < d; d -= 0x1e) {
        tick += 0x1e;
        line++;
        if (I(kTopCount) < line)
            line = 0;
    }
    if (I(kTopCount) < line)
        line = 0;
    const int problem = I(kTopProblems + static_cast<uint32_t>(line) * 4);
    I(0x96df40) = problem; // g_InfoUI_RowTickerProblem
    std::string s;
    if (line < 1)
        s = fmt(game_.text.get(2, 3, 2) + ": %s", game_.text.get(0x11, 4, I(P + 0x30) / 100 + 0x29).c_str()); // g_MoraleBandNames
    else
        s = fmt("%d%% %s", I(P + 0x118 + static_cast<uint32_t>(problem) * 4) / 10000, game_.text.get(0x11, 4, problem + 0x15).c_str());
    text(s, x, y + 0x21, 0x13, 1, 0xc, 0x23);
    int k = -1;
    if (0 < m.at<int16_t>(P + 0x78))
        k = 0;
    if (0 < m.at<int16_t>(P + 0x80)) {
        const int half = (now / 0x1e) % 2;
        if (half == 0 || k == -1)
            k = 1;
    }
    if (k < 0)
        return;
    const uint8_t* d = game_.design(owner, m.at<int16_t>(P + 0x78 + static_cast<uint32_t>(k) * 8));
    const std::string name = cstr(d, 0x20);
    int32_t work;
    std::memcpy(&work, d + 0x20, 4);
    const int pct = 100 - (I(P + 0xa0 + static_cast<uint32_t>(k) * 4) * 100) / work;
    s = fmt("%s - %d%%", name.c_str(), pct);
    if (0x13 < s.size())
        s = fmt("%s-%d%%", name.c_str(), pct);
    if (0x13 < s.size())
        s = fmt("%s%d%%", name.c_str(), pct);
    text(s, x, y + 0x2a, 0x13, 1, 0xc, 1);
}

void Info::draw_fleet_header(int x, int y, int f)
{
    // InfoUI_DrawFleetHeader (0x4ac800): the name, the race, the order (own fleets),
    // the ships (with a radar of 2) and the speed (3)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    const uint8_t* F = game_.fleet(f);
    const auto i32 = [&](int o) {
        int32_t v;
        std::memcpy(&v, F + o, 4);
        return v;
    };
    const auto i16 = [&](int o) {
        int16_t v;
        std::memcpy(&v, F + o, 2);
        return v;
    };
    int c = 3, c2 = 0x21;
    const int radar = radar_update_empire_ranges(game_);
    if (F[0x53] & 4) {
        c = 6;
        c2 = 6;
    } else if (F[0x53] & 0x40) {
        c = 1;
        c2 = 1;
    }
    text(cstr(F, 0x80), x, y + 3, 0x13, 2, 0xc, c);
    text(F[0x15] == 0 ? std::string() : game_.text.get(0x11, 1, F[0x15] + 0x21), x, y + 0xf, 0x13, 1, 0xc, c2);
    const bool own = F[0x15] == m.at<int32_t>(kPlayer) || m.at<uint8_t>(kCheat);
    if (own) {
        if (i16(0x40) == 0) {
            text(game_.text.get(2, 3, 3), x, y + 0x18, 0x13, 1, 0xc, c2);
        } else {
            std::string target;
            float tf;
            std::memcpy(&tf, F + 0x44, 4);
            if (i16(0x42) == 0)
                target = game_.text.get(2, 3, 4);
            if (i16(0x42) == 1)
                target = mem_cstr(m, planet(ftol(tf)), 0x20);
            if (i16(0x42) == 2)
                target = cstr(game_.fleet(ftol(tf)), 0x80);
            if (i16(0x40) == 1)
                text(fmt(game_.text.get(2, 3, 5) + ":%s", target.c_str()), x, y + 0x18, 0x13, 1, 0xc, c2);
            if (i16(0x40) == 2)
                text(fmt(game_.text.get(2, 3, 6) + ":%s", target.c_str()), x, y + 0x18, 0x13, 1, 0xc, c2);
        }
    }
    if (own || 1 < radar) {
        const int a = i32(0x54) - i32(0x58), b = i32(0x58), d = i32(0x5c), e = i32(0x78);
        std::string s = fmt(game_.text.get(2, 3, 7) + ":%d " + game_.text.get(2, 3, 8) + ":%d " + game_.text.get(2, 3, 9) + ":%d/%d", a, b, d, e);
        const std::string s10 = game_.text.get(2, 3, 10), s11 = game_.text.get(2, 3, 11), s12 = game_.text.get(2, 3, 12);
        if (0x13 < s.size())
            s = fmt(s10 + ":%d " + s11 + ":%d " + s12 + ":%d/%d", a, b, d, e);
        if (0x13 < s.size())
            s = fmt(s10 + ":%d " + s11 + ":%d " + s12 + ":%d", a, b, d);
        text(s, x, y + 0x21, 0x13, 1, 0xc, c2);
    }
    if (own || 2 < radar) {
        float speed;
        std::memcpy(&speed, F + 0x38, 4);
        text(fmt(game_.text.get(2, 3, 13) + ": %d", ftol(static_cast<double>(speed * 100.0f) + 0.5)), x, y + 0x2a, 0x13, 1, 0xc, c2);
    }
}

void Info::draw_fleet_details(int x, int y, int f)
{
    // InfoUI_DrawFleetDetails (0x4ac0f0): the name; the ships and the room (radar 2);
    // the speed (radar 3); of an own fleet its power, order and units: the ship
    // designs (each once, counted) and the tank designs (counted by their stacks).
    // The unit lines start on the label's line; a bug kept: the scroll moves the
    // count of lines, not which are shown.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    const int radar = radar_update_empire_ranges(game_);
    const uint8_t* F = game_.fleet(f);
    const auto i32 = [&](int o) {
        int32_t v;
        std::memcpy(&v, F + o, 4);
        return v;
    };
    const auto i16 = [&](int o) {
        int16_t v;
        std::memcpy(&v, F + o, 2);
        return v;
    };
    const auto label = [&](int n, int ly) { text(game_.text.get(9, 2, n), x, ly, 0xc, 2, 4, 1); };
    const auto value = [&](int v, int ly) { text(std::to_string(v), x + 0x4c, ly, 10, 2, 4, 2); }; // DrawInt
    label(1, y);
    text(cstr(F, 0x80), x + 0x4c, y, 0x14, 2, 4, 2);
    const int player = I(kPlayer);
    const bool cheat = m.at<uint8_t>(kCheat) != 0;
    int dy = 0xd;
    if (F[0x15] == player || cheat || 1 < radar) {
        label(2, y + 0xd);
        value(i32(0x54), y + 0xd);
        label(3, y + 0x1a);
        value(i32(0x5c), y + 0x1a);
        dy = 0x27;
    }
    if (F[0x15] == player || cheat || 2 < radar) {
        float speed;
        std::memcpy(&speed, F + 0x38, 4);
        label(4, y + dy);
        value(ftol(static_cast<double>(speed * 100.0f) + 0.5), y + dy);
        dy += 0xd;
    }
    if (F[0x15] != player)
        return;
    label(5, y + dy);
    value(fleet_get_space_power(game_, f), y + dy);
    dy += 0xd;
    if (i16(0x40) != 0) {
        std::string s;
        float tf;
        std::memcpy(&tf, F + 0x44, 4);
        if (i16(0x42) == 0)
            s = game_.text.get(9, 2, 8);
        if (i16(0x42) == 1)
            s = fmt(game_.text.get(9, 2, 9), mem_cstr(m, planet(ftol(tf)), 0x20).c_str());
        if (i16(0x42) == 2)
            s = fmt(game_.text.get(9, 2, 10), cstr(game_.fleet(ftol(tf)), 0x80).c_str());
        label(6, y + dy);
        text(s, x + 0x4c, y + dy, 0x1e, 2, 4, 2);
        dy += 0xd;
    }
    label(7, y + dy);
    // the ship designs of the fleet, each once, with their counts
    std::vector<int> designs, counts;
    const int units = I(0x990004); // g_FleetUnitCount
    for (int u = 1; u <= units; u++) {
        int16_t uf, ud;
        std::memcpy(&uf, game_.fleet_unit(u), 2);
        std::memcpy(&ud, game_.fleet_unit(u) + 2, 2);
        if (uf != f || ud == 0x7fff)
            continue;
        bool seen = false;
        for (int d : designs)
            seen = seen || d == ud;
        if (!seen)
            designs.push_back(ud);
    }
    const std::size_t ships = designs.size();
    for (std::size_t i = 0; i < ships; i++) {
        int n = 0;
        for (int u = 1; u <= units; u++) {
            int16_t uf, ud;
            std::memcpy(&uf, game_.fleet_unit(u), 2);
            std::memcpy(&ud, game_.fleet_unit(u) + 2, 2);
            if (uf == f && ud != 0x7fff && ud == designs[i])
                n++;
        }
        counts.push_back(n);
    }
    // then the tank designs of its stacks (each once among the tanks), with the
    // stacks' sizes summed
    const int stacks = I(0x96df60); // g_TankStackCount
    for (int s = 1; s <= stacks; s++) {
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        const int16_t d = m.at<int16_t>(S + 2);
        if (m.at<int16_t>(S) != f || d == 0x7fff)
            continue;
        bool seen = false;
        for (std::size_t i = ships; i < designs.size(); i++)
            seen = seen || designs[i] == d;
        if (!seen)
            designs.push_back(d);
    }
    for (std::size_t i = ships; i < designs.size(); i++) {
        int n = 0;
        for (int s = 1; s <= stacks; s++) {
            const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
            if (m.at<int16_t>(S) == f && m.at<int16_t>(S + 2) != 0x7fff && m.at<int16_t>(S + 2) == designs[i])
                n += m.at<int32_t>(S + 4);
        }
        counts.push_back(n);
    }
    const int n = static_cast<int>(designs.size());
    const int ae = I(kAssetEmpire);
    for (int i = 0, ly = y + dy; i < 9 && I(kDetailScroll) + i < n; i++, ly += 0xd)
        text(fmt("%s (%d)", cstr(game_.design(ae, designs[static_cast<std::size_t>(i)]), 0x20).c_str(),
                 counts[static_cast<std::size_t>(i)]),
             x + 0x4c, ly, 0x18, 2, 4, 2);
    m.at<int32_t>(kDetailLines) = n;
}

void Info::draw_planet_details(int x, int y, int p)
{
    // InfoUI_DrawPlanetDetails (0x4ad0a0): the name and type; the population (seen);
    // the morale, tax, workers and energy (own); the tanks (radar 2); the tax,
    // autobuild and priority (own); the planet's info tags in turn (every 30 ticks)
    // and its problems (own)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    if (!B(kOpened) || B(kClosing))
        return;
    list_top_problems(p);
    const uint32_t P = planet(p);
    const int lx = x + 10, vx = x + 0x50;
    const auto label = [&](int n, int ly, int len) { text(game_.text.get(2, 2, n), lx, ly, len, 2, 4, 1); };
    label(1, y, 8);
    text(mem_cstr(m, P, 0x20), vx, y, 0x1a, 2, 4, 3);
    label(2, y + 0xd, 0xb);
    {
        const int pct = planet_get_production_percent(game_, p);
        text(fmt("%s (%d%% %s)", game_.text.get(0x11, 5, B(P + 0x22)).c_str(), pct, game_.text.get(0x11, 5, 0x14).c_str()), vx,
             y + 0xd, 0x1a, 2, 4, 0x21); // g_PlanetTypeNames, g_PlanetText_Production
    }
    const int player = I(kPlayer);
    const bool cheat = B(kCheat) != 0;
    const int owner = B(P + 0x20);
    const int sat = B(P + 0xc4 + static_cast<uint32_t>(player));
    int dy = 0x1a;
    if (owner != 0 && (owner == player || (player == 7 && B(P + 0xcb) == 0) || sat != 0 || cheat)) {
        label(5, y + 0x1a, 0xb);
        text(fmt("%d (%+d)", I(P + 0x28), I(P + 0x2c)), vx, y + 0x1a, 0x1a, 2, 4, 0x21);
        dy = 0x27;
    }
    if (owner != 0 && (owner == player || cheat)) {
        label(6, y + dy, 0xb);
        text(game_.text.get(0x11, 4, I(P + 0x30) / 100 + 0x29), vx, y + dy, 0x1a, 2, 4, 0x21);
        label(7, y + dy + 0xd, 0xb);
        text(std::to_string(I(P + 0x44)), vx, y + dy + 0xd, 0x1a, 2, 4, 0x21);
        int c = I(P + 0x50) <= I(P + 0x28) ? 0x21 : 6; // the workers short: colour 6
        label(8, y + dy + 0x1a, 0xb);
        text(std::to_string(I(P + 0x28)), vx, y + dy + 0x1a, 0x1a, 2, 4, c);
        text(game_.text.get(2, 2, 9), x + 0x73, y + dy + 0x1a, 0xb, 2, 4, 1);
        text(std::to_string(I(P + 0x50)), x + 0xa8, y + dy + 0x1a, 0x1a, 2, 4, c);
        c = I(P + 0x4c) <= I(P + 0x48) ? 0x21 : 6;
        label(10, y + dy + 0x27, 0xb);
        text(std::to_string(I(P + 0x48)), vx, y + dy + 0x27, 0x1a, 2, 4, c);
        text(game_.text.get(2, 2, 0xb), x + 0x73, y + dy + 0x27, 0xb, 2, 4, 1);
        text(std::to_string(I(P + 0x4c)), x + 0xa8, y + dy + 0x27, 0x1a, 2, 4, c);
        dy += 0x34;
    }
    if (owner != 0 && (owner == player || ((player != 7 || B(P + 0xcb) != 0) && 1 < sat) || cheat)) {
        label(0xc, y + dy, 0xb);
        text(std::to_string(I(P + 0x58)), vx, y + dy, 0xb, 2, 4, 0x21);
        dy += 0xd;
    }
    if (owner != 0 && (owner == player || cheat)) {
        label(0xf, y + dy, 0x20);
        label(0x10, y + dy + 0xd, 0x20);
        label(0x11, y + dy + 0x1a, 0x20);
        text(game_.text.get(0x11, 5, 0x16 + B(P + 0x34)), vx, y + dy, 0x10, 2, 4, 0x21);        // g_TaxLevelNames
        text(game_.text.get(0x11, 5, 0x1e + B(P + 0x6c)), vx, y + dy + 0xd, 0x10, 2, 4, 0x21);  // g_AutoBuildModeNames
        text(game_.text.get(0x11, 5, 0x29 + B(P + 0x6d)), vx, y + dy + 0x1a, 0x10, 2, 4, 0x21); // g_PlanetPriorityNames
        dy += 0x27;
    }
    label(0xd, y + dy, 0xb);
    int32_t& ttick = I(0x96df44);
    int32_t& slot = I(0x6d22dc);
    int32_t& tplanet = I(0x96df48);
    const auto tag = [&](int s) { return m.at<int16_t>(P + 0x168 + static_cast<uint32_t>(s) * 2); };
    if (p != tplanet) {
        ttick = I(kTick);
        slot = 1;
        tplanet = p;
    }
    for (int d = I(kTick) - ttick; 0x1d < d; d -= 0x1e) {
        ttick += 0x1e;
        int s = slot;
        do
            s = s % 5 + 1;
        while (tag(s) == 0 && s != slot);
        slot = s;
    }
    if (tag(slot) != 0 && starmap_)
        text(starmap_->info_str_text(tag(slot)), vx, y + dy, 0x1a, 2, 4, 6); // InfoStr_GetText
    if (owner != 0 && (owner == player || cheat)) {
        int ly = y + dy + 0xd;
        label(0xe, ly, 0xb);
        for (int i = 1; i <= I(kTopCount); i++, ly += 0xd) {
            const int k = I(kTopProblems + static_cast<uint32_t>(i) * 4);
            text(std::to_string(I(P + 0x118 + static_cast<uint32_t>(k) * 4) / 10000), vx, ly, 2, 2, 6, 6); // DrawInt
            text("%", x + 0x5d, ly, 1, 2, 4, 6);
            text(game_.text.get(0x11, 4, k + 0x15), x + 0x6a, ly, 0x20, 2, 4, 0x21);
        }
    }
}

void Info::draw_empire_list(int x, int y)
{
    // InfoUI_DrawEmpireList (0x4adce0): the discovered empires' race names over their
    // buttons, coloured by the shown empire's relation to them (the shown one boxed,
    // a gone one grey); in a network game (or with the cheat) the human players' names
    (void)x;
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    if (!B(kOpened) || B(kClosing))
        return;
    for (int i = 0; i < 8; i++) {
        const int e = i + 1;
        const uint32_t i4 = static_cast<uint32_t>(i) * 4;
        const int nx = I(0x6d20d8 + i4); // g_InfoUI_EmpireNameX
        if (B(0x96e78c + static_cast<uint32_t>(I(kPlayer) * 0x13 + e))) {
            int c = 1;
            const uint8_t rel = B(0x9fc175 + static_cast<uint32_t>(I(kAssetEmpire) * 0x13 + e) * 0x26); // g_DiplomacyMatrix_RelationType
            if (rel == 1)
                c = 6;
            if (rel == 2)
                c = 3;
            if (rel == 4)
                c = 0x29;
            if (rel == 5)
                c = 7;
            if (e == I(kAssetEmpire)) {
                c = 2;
                draw_ui_box_type2(game_, scene_.dev(), nx - 5, y - 3, 0x36, 0xc, 2);
            }
            if (!B(0x99c620 + static_cast<uint32_t>(e)))
                c = 0xc;
            text(game_.text.get(0x11, 1, i + 6), nx, y, 0x27, 2, 4, c); // g_RaceName_Array
        }
        if ((B(0x99c582) && B(0x992d34 + static_cast<uint32_t>(e)) == 1) || B(kCheat)) // g_IsNetworkGame, g_EmpireControllerType_Array
            text(mem_cstr(m, 0x990c33 + static_cast<uint32_t>(i) * 0xb, 0xb), I(0x6d20f8 + i4) - 0x28, y - 0x14, 10, 2, 5,
                 I(0xa08980) != e ? 1 : 7); // g_Empire_PlayerNames, g_Multiplayer_HostAddress
    }
}

void Info::draw_description_log()
{
    // InfoUI_DrawDescriptionLog (0x4ae2a0): the log's last 16 lines (g_InfoUI_DescriptionLog,
    // 200 lines of 0x2c bytes: the colour, then the text), typed out after the
    // opening; a bug kept: the scroll moves back from line 184, before the log's start
    // when it is past 184
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    int len = 0x21;
    m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)));
    if (!m.at<uint8_t>(kOpened)) {
        if (!m.at<uint8_t>(kShowScenario))
            return;
    } else {
        const float end = F(kOpenFrameEnd);
        if (F(kOpenFrame) < end + 15.0f)
            return;
        const double t = static_cast<double>(F(kOpenFrame) - end) - 15.0;
        len = ftol(t * 33.0 / 15.0);
        m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)) / 100.0 * static_cast<double>(ftol(t * 100.0 / 15.0)));
    }
    for (int i = 0, y = 0x113; y < 0x1c3; i++, y += 0xb) {
        const uint32_t e = 0x96d5f0 + static_cast<uint32_t>((i - m.at<int32_t>(kDescScroll)) * 0x2c);
        text(mem_cstr(m, e + 8, 0x24), 0x19a, y, len, 2, 4, m.at<int32_t>(e));
    }
    m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)));
}

void Info::draw_chart(int stat)
{
    // InfoUI_DrawChart (0x4aad10): the statistic's history (g_InfoUI_ChartSmoothed,
    // 55 samples a series, samples 4..50) for each discovered empire, scaled to the
    // tallest; a light runs along each line (g_InfoUI_ChartShine). It grows in and out
    // with the scenario text's fade.
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) { return m.at<float>(a); };
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    const float frame = F(kOpenFrame), end = F(kOpenFrameEnd), end15 = end + 15.0f;
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    if (!((frame < end15 && end < frame) || (m.at<uint8_t>(kShowCharts) && frame == end)))
        return;
    const int player = I(kPlayer);
    const auto sample = [&](int e, int i) {
        return m.at<float>(0x9620d0 + static_cast<uint32_t>(I(0x96db5c) + (e + stat * 8) * 0x37 + i) * 4);
    };
    const auto discovered = [&](int e) { return m.at<uint8_t>(0x96e78d + static_cast<uint32_t>(e + player * 0x13)) != 0; };
    float top = 0.0f;
    for (int e = 0; e < 8; e++)
        for (int i = 4; i < 0x33; i++)
            if (discovered(e) && top < sample(e, i))
                top = sample(e, i);
    float scale = top / 153.0f;
    if (scale == 0.0f)
        scale = 1.0f;
    m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)));
    int count = 0x32;
    if (frame < end15 && end < frame) {
        const double d = 1.0 - static_cast<double>(frame - end) / 15.0;
        count = ftol(d * 50.0);
        m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)) / 100.0 * static_cast<double>(ftol(d * 100.0)));
    }
    std::vector<TLVertex> list;
    for (int e = 0; e < 8; e++) {
        for (int i = 4; i < count; i++) {
            if (!discovered(e))
                continue;
            const float fi = static_cast<float>(i);
            const int x1 = ftol(static_cast<double>(fi * 4.0f + 385.0f));
            const int y1 = ftol(static_cast<double>(426.0f - sample(e, i) / scale));
            const int x2 = ftol(static_cast<double>(static_cast<float>(i + 1) * 4.0f + 385.0f));
            const int y2 = ftol(static_cast<double>(426.0f - sample(e, i + 1) / scale));
            // (the sine of the glow for the shown empire is computed and dropped)
            int d = ftol(static_cast<double>(F(kShine + static_cast<uint32_t>(e) * 4) - fi));
            d = d < 0 ? -d : d;
            float t = 1.0f - static_cast<float>(d) / 55.0f * 3.0f;
            if (static_cast<double>(t) < 0.1)
                t = 0.1f;
            else if (1.0f < t)
                t = 1.0f;
            const uint32_t c = 0x6bb368 + static_cast<uint32_t>(e) * 4;
            const auto ch = [&](uint32_t b) {
                return static_cast<uint32_t>(ftol(static_cast<double>(static_cast<float>(m.at<uint8_t>(c + b)) * t)));
            };
            const uint32_t col = (((ch(0) | 0xffffff00u) << 8 | ch(1)) << 8) | ch(2);
            add_line(list, x1, y1, col, x2, y2, col);
        }
    }
    draw_vertex_array(list, false, true);
    if (m.at<uint8_t>(kCheat)) {
        text("Peak:", 0x181, 0xf8, 8, 2, 4, 1);
        text(std::to_string(ftol(static_cast<double>(top))), 0x1a9, 0xf8, 8, 2, 4, 2); // DrawInt
        text("Yours:", 0x181, 0x105, 8, 2, 4, 1);
        // (a float read from 0x96714c on: past the charts, as the original reads it)
        text(std::to_string(ftol(static_cast<double>(m.at<float>(0x96714c + static_cast<uint32_t>((player + stat * 8) * 0x37) * 4)))),
             0x1a9, 0x105, 8, 2, 4, 2);
    }
    m.at<int32_t>(kMult) = ftol(static_cast<double>(F(kSlide)));
}

void Info::draw_empire_summary()
{
    // InfoUI_DrawEmpireSummary (0x4a8f70): the race; of the player's empire its
    // research and ground figures and the last month's tax; the known planets and
    // fleets
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    const int e = I(kAssetEmpire), player = I(kPlayer);
    const auto g = [&](int n) { return game_.text.get(9, 3, n); };
    text(g(2) + ":", 0xb4, 0x96, 10, 2, 4, 1);
    text(e == 0 ? std::string() : game_.text.get(0x11, 1, e + 0x21), 0xf0, 0x96, 0x14, 2, 4, 2);
    const int planets = I(0x6d2cf4);
    if (e == player) {
        int tax = 0;
        for (int p = 1; p <= planets; p++)
            if (m.at<uint8_t>(planet(p) + 0x20) == e)
                tax += I(planet(p) + 0x44);
        text(g(3) + ":", 0xb4, 0xb4, 10, 2, 4, 1);
        std::string s = fmt(g(6) + ": %d - " + g(7) + ", %d - " + g(8), I(0x990008 + static_cast<uint32_t>(e) * 4),
                            I(0x99bef0 + static_cast<uint32_t>(e) * 4)); // g_EmpireResearchFocus, g_EmpireGroundUnitData
        text(s, 0xf0, 0xb4, static_cast<int>(s.size()), 2, 4, 2);
        s = fmt(g(4) + ": %d", tax);
        text(s, 0xf0, 0xc3, static_cast<int>(s.size()), 2, 4, 2);
    }
    const bool tutorial = m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198);
    int np = 0, nf = 0;
    for (int p = 1; p <= planets; p++)
        if (m.at<uint8_t>(planet(p) + 0x20) == e &&
            (0 < m.at<int16_t>(0x96f780 + static_cast<uint32_t>(player) * 2 + static_cast<uint32_t>(p - 1) * 0x188) || tutorial))
            np++;
    const int fleets = I(0x993a58);
    for (int f = 1; f <= fleets; f++) {
        const uint8_t* F = game_.fleet(f);
        if (F[0x15] == e && (F[0x19 + player] || tutorial))
            nf++;
    }
    const std::string s = fmt(g(9), np, nf);
    text(g(5) + ":", 0xb4, 0xa5, 10, 2, 4, 1);
    text(s, 0xf0, 0xa5, static_cast<int>(s.size()), 2, 4, 2);
}

void Info::draw_money_limit_slider()
{
    // InfoUI_DrawMoneyLimitSlider (0x4b0680): the player's money limit and its slider
    // (a log scale), only for the player's empire
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing) || m.at<int32_t>(kAssetEmpire) != m.at<int32_t>(kPlayer))
        return;
    const double limit = m.at<double>(0x9932e0 + static_cast<uint32_t>(m.at<int32_t>(kPlayer)) * 0x30); // g_Empire_MoneyLimits
    const int v = ftol(limit);
    text(game_.text.get(9, 3, 1) + ":", 0xb4, 0xd2, 0x12, 2, 4, 1);
    text("$" + std::to_string(v), 0x182, 0xd2, 8, 2, 4, 2);
    const int pos = ftol(std::log(limit / 10500.0 + 1.0) / 3.0 * 200000.0);
    for (int i = 1; i < 0x61; i += 2) {
        const int c = i < ((pos / 2000) * 100) / 100 ? 0x25 : 0xc;
        const int e = (i == 1 || i == 0x5f) ? 2 : 0;
        draw_line_table(i + 0x11a, e + 0xd2, i + 0x11a, 0xd7 - e, c, 0xff);
    }
}

void Info::draw_budget_percentages()
{
    // InfoUI_DrawBudgetPercentages (0x4a9480): the three shares of the budget (the
    // values pulse while the triangle's release animation runs)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(kOpened) || m.at<uint8_t>(kClosing))
        return;
    text(game_.text.get(9, 3, 10), 0x122, 0x7f, 0x14, 1, 4, 2);
    text(game_.text.get(9, 3, 11), 0x10d, 0x28, 0x14, 1, 4, 2);
    text(game_.text.get(9, 3, 12), 0x145, 0x28, 0x14, 1, 4, 2);
    const uint32_t s = 0x999bd0 + static_cast<uint32_t>(m.at<int32_t>(kPlayer)) * 0x30;
    const auto pct = [&](uint32_t o) { return std::to_string(ftol(m.at<double>(s + o) * 100.0)) + "%"; };
    const std::string a = pct(0), b = pct(8), c = pct(0x10);
    if (m.at<float>(kRelease) != 100.0f)
        m.at<int32_t>(kMult) = m.at<int32_t>(0x99314c); // g_UI_Pulse300
    text(a, 0x136, 0x76, 5, 1, 4, 2);
    text(b, 0xf3, 0x28, 0x14, 1, 4, 2);
    text(c, 0x17c, 0x28, 0x14, 1, 4, 2);
    m.at<int32_t>(kMult) = 100;
}

} // namespace ig2::ui
