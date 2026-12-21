// The research screen's draw: ResearchUI_Draw and its scene callbacks.
#include "ui/research.h"

#include "ui/device.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/laserbox.h"
#include "ui/starmap.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uibox.h"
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

constexpr uint32_t kItem = 0x982d38;
uint32_t item(int i) { return kItem + static_cast<uint32_t>(i) * 0x114; }

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); }

// the transparency the screen sets: below 0.0001 none, above 0.99 all
float clamp_t(float t)
{
    if (t < 0.0001f)
        t = 0.0f;
    return 0.99f < t ? 1.0f : t;
}


} // namespace

void Research::place_items_on_ball()
{
    // ResearchUI_PlaceItemsOnBall (0x4f3410): each item at its place on the turned
    // ball (pushed out by sin(page angle) x 5 while the page changes), or, while it is
    // selected, flown towards (its fly target, -1000) and grown up to 4 times; the
    // items behind the ball fade (and, a bug kept, every item is faded again for each)
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float* M = ball_->rot;
    for (int k = 0; k < 16; k++) {
        Item& it = items_[k];
        const uint32_t ki = static_cast<uint32_t>(k) * 4;
        if (!it.created)
            continue;
        const float bx = F(0xa1202c + ki), by = F(0xa12070 + ki), bz = F(0xa11fe8 + ki);
        const float angle = F(0xa2d5bc);
        const float x = static_cast<float>(std::sin(static_cast<double>(angle)) * 5.0 + 1.0) * (M[0] * bx + M[1] * by + M[2] * bz);
        const float y = static_cast<float>(std::sin(static_cast<double>(angle)) * 5.0 + 1.0) * (M[3] * bx + M[4] * by + M[5] * bz);
        const float z = static_cast<float>(std::sin(static_cast<double>(angle)) * 5.0 + 1.0) * (M[6] * bx + M[7] * by + M[8] * bz);
        const float f1 = angle / F(0x6e8a38);
        for (Item& o : items_) {
            if (!o.created)
                continue;
            const float oz = o.h->pos[2] * 1024.0f;
            float t;
            if (oz <= -950.0f)
                t = -1050.0f <= oz ? ((oz + 950.0f) * -1.0f) / 100.0f : 1.0f;
            else
                t = 0.01f;
            t += f1;
            if (1.0f < t)
                t = 1.0f;
            set_children_hidden(o.h, 0.99f < t);
            Scene::set_transparency(o.h, clamp_t(t));
        }
        const float p = F(0xa2cb98 + ki); // g_Research3DObjectAnimProgress
        if (p == 0.0f) {
            Scene::set_scale(it.h, F(0xa2d4f0 + ki), F(0xa2d578 + ki), F(0xa2d534 + ki));
            Scene::set_position(it.h, x, y - 35.0f, z - 950.0f);
        } else {
            const float f = p / 700.0f, g = 1.0f - f;
            const float tx = F(0xa124f4 + ki), ty = F(0xa12538 + ki);
            const float s = f * 4.0f;
            Scene::set_scale(it.h, s * F(0xa2d4f0 + ki), s * F(0xa2d578 + ki), s * F(0xa2d534 + ki));
            Scene::set_position(it.h, x * g + f * tx, (y - 35.0f) * g + f * ty, f * -1000.0f + (z - 950.0f) * g);
        }
    }
}

bool Research::pick_item_under_mouse()
{
    // ResearchUI_PickItemUnderMouse (0x4f2c80): with the page still, an item within 30
    // of the mouse (and not behind the ball, not selected) shows its name in element
    // 0x11; a click on it selects it
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (m.at<float>(0xa2d5bc) != m.at<float>(0xa2d638))
        return false;
    bool found = false;
    const float W = static_cast<float>(scene_.dev().width()), H = static_cast<float>(scene_.dev().height());
    for (int k = 1; k <= 16; k++) {
        Item& it = items_[k - 1];
        if (!it.created || !it.shown)
            continue;
        // GetObjectProperties: an object placed in view space is at its own position;
        // WorldToScreen
        const float* v = it.h->pos;
        const float f = scene_.focal / v[2];
        float sx = -f * v[0] + scene_.half_w, sy = -f * v[1] + scene_.half_h;
        const float z = v[2] * 1024.0f;
        sx = (sx * 639.0f) / (W - 1.0f);
        sy = (sy * 479.0f) / (H - 1.0f);
        const auto dist = [&] {
            const float dy = sy - static_cast<float>(I(0xa03b78)), dx = sx - static_cast<float>(I(0xa03b7c));
            return std::sqrt(static_cast<double>(dx * dx + dy * dy));
        };
        const int32_t state = I(0xa2cb28 + static_cast<uint32_t>(k) * 4);
        if (30.0 <= dist() || z <= -1050.0f || state != 0) {
            if (!found) {
                bool any = false;
                for (int j = 1; j <= 16; j++)
                    if (items_[j - 1].shown && I(0xa2cb28 + static_cast<uint32_t>(j) * 4) != 0)
                        any = true;
                if (!any)
                    show_ui_element(game_, 0x11);
            }
        } else {
            create_ui_element(game_, 0x11, 0, I(0xa03b7c) - 0xf, I(0xa03b78) - 0xf, 0x1e, 0x1e,
                              mem_cstr(m, item(it.tech + 1), 0x40).c_str(), 0, 1);
            hide_ui_element(game_, 0x11);
            I(0xa08920) = 1; // g_Mouse_CursorShape
            found = true;
        }
        if (dist() < 30.0 && m.at<uint8_t>(0xa03b3b) && m.at<uint8_t>(0xa03b6a)) {
            // (PlayClickSound: no sound yet)
            select_item(k);
            return true;
        }
    }
    return false;
}

void Research::animate_selected_item()
{
    // ResearchUI_AnimateSelectedItem (0x4f3840): the selected item flies out (80 a
    // frame up to 700) and turns with a drag; one let go flies back
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    for (int k = 0; k < 16; k++) {
        if (!items_[k].shown)
            continue;
        const uint32_t ki = static_cast<uint32_t>(k) * 4;
        int32_t& state = m.at<int32_t>(0xa2cb2c + ki);
        float& p = F(0xa2cb98 + ki);
        if (state == 1) {
            if (p < 700.0f) {
                p += 80.0f;
                if (700.0f < p)
                    p = 700.0f;
            }
            if (m.at<uint8_t>(0xa12168))
                F(0xa120bc + ki) = static_cast<float>(m.at<int32_t>(0xa12578) - m.at<int32_t>(0xa03b7c)) / 100.0f;
        }
        if (state == -1 && 0.0f < p) {
            p -= 80.0f;
            if (p <= 0.0f) {
                p = 0.0f;
                state = 0;
            }
        }
    }
}

void Research::draw_spark_rays(float x, float y)
{
    // ResearchUI_DrawSparkRays (0x4f4650)(x, y, 0.1): ten arrows round the point, each
    // fading in and out with its life (g_ResearchUI_SparkLife), turning with
    // g_ResearchUI_SparkTurn; spread out while g_ResearchUI_SparkSpread
    Memory& m = game_.mem;
    const float W1 = static_cast<float>(scene_.dev().width() - 1), H1 = static_cast<float>(scene_.dev().height() - 1);
    const float cx = (W1 * x) / 639.0f, cy = (H1 * y) / 479.0f;
    for (int i = 0; i < 10; i++) {
        const float life = m.at<float>(0xa11d28 + static_cast<uint32_t>(i) * 4);
        if (!(life < 100.0f))
            continue;
        float spread = (50.0f < life ? life - 50.0f : 0.0f) / 12.0f;
        if (spread == -1.0f)
            continue;
        float alpha;
        if (50.0f < life)
            alpha = static_cast<float>((50.0f - (life - 50.0f)) * 2.56);
        else if (20.0f < life)
            alpha = 128.0f;
        else {
            alpha = static_cast<float>(life * 6.4);
            if (!(0.0f < alpha))
                alpha = 0.001f;
        }
        const int a = ftol(alpha);
        const double ang = (static_cast<float>(i) / 10.0f) * 6.283 + (m.at<float>(0xa2d5c8) / 500.0) * 6.283;
        const float dx = (W1 * static_cast<float>(std::sin(ang) * 20.0)) / 639.0f;
        const float dy = (H1 * static_cast<float>(std::cos(ang) * 20.0)) / 479.0f;
        if (!m.at<uint8_t>(0xa2d65c))
            spread = 0.0f;
        const float from[2] = {dx * (spread + 1.5f) + cx, dy * (spread + 1.5f) + cy};
        const float to[2] = {(spread + 1.0f) * dx + cx, (spread + 1.0f) * dy + cy};
        if (starmap_)
            starmap_->draw_arrow_2d(from, to, static_cast<uint32_t>(a) << 24 | 0x5f5f73, 2.0f);
    }
}

void Research::draw_opening()
{
    // ResearchUI_DrawOpening (0x4f9b40): while the lab opens, the panels' laser boxes
    // and the sparks
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0xa2cb8c) || !m.at<uint8_t>(0xa2d4e4))
        return;
    const float f = m.at<float>(0xa12580) / 60.0f;
    if (f != 1.0f && f != 0.0f && !m.at<uint8_t>(0xa2d5c5)) {
        // the left panel's from the top left corner, the right one's from the top
        // right, in (0, 0x70, 0xe3)
        m.at<int32_t>(0x8f6e78) = 0; // g_UILaserBox_OriginX
        m.at<int32_t>(0x8f6e74) = 0;
        ui_laser_box(game_, draw_, assets_, m.at<int32_t>(0xa11fd8), static_cast<int>(m.at<float>(0xa11fe0)), m.at<int32_t>(0xa11fa8),
                     static_cast<int>(m.at<float>(0xa11fdc)), 0, 0x70, 0xe3, f);
        m.at<int32_t>(0x8f6e78) = 0x27f;
        m.at<int32_t>(0x8f6e74) = 0;
        ui_laser_box(game_, draw_, assets_, m.at<int32_t>(0xa11d54), static_cast<int>(m.at<float>(0xa11ee4)), m.at<int32_t>(0xa11f9c),
                     static_cast<int>(m.at<float>(0xa11ee0)), 0, 0x70, 0xe3, f);
    }
    if (m.at<float>(0xa12580) != 60.0f)
        ui_spark_draw(game_, draw_);
}

int Research::days_left(int tech)
{
    // DrawPage's days: the points a day ((the labs above the item's needs + 5) / 5,
    // doubled with fast research, in a single-player game times (story bonus + 100) /
    // 100), at most what is left, at least 1; what is left over that, / 50
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(0x6d2c68);
    const uint32_t r = item(tech);
    const uint32_t labs = 0x6da9a0 + static_cast<uint32_t>(e) * 16;
    const auto above = [&](int have, int need) { return have - need > 0 ? have - need : 0; };
    const int ship = (m.at<uint8_t>(r + 0x31) != 0) * above(m.at<int32_t>(labs), m.at<uint8_t>(r + 0x31));
    const int tank = (m.at<uint8_t>(r + 0x32) != 0) * above(m.at<int32_t>(labs + 4), m.at<uint8_t>(r + 0x32));
    const int bld = (m.at<uint8_t>(r + 0x33) != 0) * above(m.at<int32_t>(labs + 8), m.at<uint8_t>(r + 0x33));
    int v = ftol((static_cast<double>(ship) + static_cast<double>(bld) + static_cast<double>(tank) + 5.0) / 5.0);
    if (m.at<uint8_t>(0x99c0a8 + static_cast<uint32_t>(e)))
        v *= 2;
    if (!m.at<uint8_t>(0x99c582)) // g_IsNetworkGame
        v = ftol((static_cast<double>(m.at<int32_t>(0xba1404)) + 100.0) / 100.0 * static_cast<double>(v));
    const float rate = static_cast<float>(v);
    const uint8_t race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e));
    const float left = static_cast<float>(m.at<int32_t>(r + 0x38)) * m.at<float>(0x6bd09c + race * 4u) -
                       static_cast<float>(m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(e) * 4));
    int per = ftol(rate < left ? rate : left);
    if (per < 1)
        per = 1;
    return (ftol(left) / per) / 50;
}

void Research::draw_page()
{
    // ResearchUI_DrawPage (0x4f9c50): the sparks at the page's button, the item's
    // texts typed out, the page's list, the labs needed and had, the active research
    // and the selected item's days and cost
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (I(0x6e811c) != -1 && m.at<uint8_t>(0xa2d5c5))
        draw_spark_rays(static_cast<float>(I(0x6e811c)), static_cast<float>(I(0x6e8120)));
    const int page = I(0x99bf3c);
    const int e = I(0x6d2c68);
    const auto status = [&](int tech) { return m.at<uint8_t>(item(tech) + 0x45 + static_cast<uint32_t>(e)); };
    int32_t& last = I(0x6e8084 + static_cast<uint32_t>(page) * 4);
    if (last == -1) {
        while (status(page * 0x10 - 0x10 + last) < 2 && last < 0x11)
            last++;
        if (last == 0x11)
            last = -1;
        if (last != -1) {
            I(0x992c68) = page * 0x10 - 0x10 + last;
            I(0x993a1c) = last;
        }
    }
    const bool opened = m.at<uint8_t>(0xa2d5c5);
    if (I(0x993a1c) == -1)
        return;
    if (opened)
        I(0xa2d5d0)++;
    const int sel = I(0x992c68);
    if (sel != I(0x6e804c)) {
        // the item's info lines (text\res_info.txt, LoadResearchInfoText) into the
        // three lines; each line starts typing at its start (0, -20, -40, -60)
        I(0x6e804c) = sel;
        I(0x6e8048) = last;
        const uint32_t rec = 0xa12b90 + static_cast<uint32_t>(sel) * 0x21c;
        const auto copy = [&](uint32_t to, uint32_t from) {
            const std::string s = mem_cstr(m, from, 0xb4);
            std::memcpy(&m.at<uint8_t>(to), s.c_str(), s.size() + 1);
        };
        copy(0xa2d1e8, rec);
        copy(0xa2d2a4, rec + 0xb4);
        copy(0xa2d360, rec + 0x168);
        for (uint32_t r = 0xa2d29c; r < 0xa2d58c; r += 0xbc)
            F(r) = static_cast<float>(I(r + 4));
    }
    if (!opened)
        return;
    const int cw = I(0x6d2c84), ch = I(0x6d2c98); // g_Font_CharWidth2 / Height2
    {
        // the fourth line: the prerequisites (text 4/2/1 ": " and the names, ", "
        // between), or text 4/2/2 after it when there are none
        int y = 0x1c;
        for (uint32_t r = 0xa2d29c; y < 0x50; r += 0xbc, y += 0xd) {
            std::string line = game_.text.get(4, 2, 1) + ": ";
            const uint32_t s = item(I(0x992c68));
            const uint8_t p1 = m.at<uint8_t>(s + 0x2d), p2 = m.at<uint8_t>(s + 0x2e), p3 = m.at<uint8_t>(s + 0x2f);
            for (int k = 1; k <= 3; k++) {
                const uint8_t p = m.at<uint8_t>(s + 0x2c + static_cast<uint32_t>(k));
                if (p == 0)
                    continue;
                line += mem_cstr(m, item(p), 0x40);
                if (k == 1 && p1 && (p2 || p3))
                    line += ", ";
                else if (k == 2 && p2 && p3)
                    line += ", ";
            }
            if (line == game_.text.get(4, 2, 1) + ": ")
                line += game_.text.get(4, 2, 2);
            std::memcpy(&m.at<uint8_t>(0xa2d41c), line.c_str(), std::min<std::size_t>(line.size() + 1, 0xb4));
            float& shown = F(r);
            const char* text = reinterpret_cast<const char*>(&m.at<uint8_t>(r - 0xb4));
            if (1.0f <= shown)
                text_.draw(text, 0xaf, y, ftol(shown), 2, 4, 2);
            if (shown < static_cast<float>(static_cast<long long>(std::strlen(text)))) {
                shown = static_cast<float>(shown + 1.4);
                if (0.0f < shown)
                    draw_.colored_box((ftol(shown) - 1) * cw + 0xaf, y, cw, ch, 0xc, false);
            }
        }
    }
    if (m.at<uint8_t>(0xa2cb8c)) // closing
        return;
    // the page's list: two columns of 8, each row typed out with g_ResearchUI_ListRowFade
    int picked = -1;
    for (int k = 0, yy = 6; yy < 0xa6; k++, yy += 10) {
        const int tech = page * 0x10 - 0xf + k;
        const uint8_t s = status(tech);
        if (s < 2)
            continue;
        int colour = 0;
        if (s == 5)
            colour = 2;
        if (s == 4)
            colour = 3;
        if (s == 3)
            colour = 1;
        if (s == 2)
            colour = 0x27;
        const int x = yy > 0x4c ? 0x1fb : 10;
        const int y = yy > 0x4c ? yy : yy + 0x50;
        const int w = cw * 21;
        const float fade = F(0xa12128 + static_cast<uint32_t>(k) * 4);
        if (0.0f <= fade) {
            const uint32_t r = item(tech);
            const float pts = static_cast<float>(m.at<int32_t>(r + 0x38));
            const uint8_t race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e));
            const float done = static_cast<float>(m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(e) * 4) * 100);
            const int pct = ftol(done / (pts * m.at<float>(0x6bd09c + race * 4u)) + 0.5);
            const std::string name = mem_cstr(m, r, 0x40);
            char buf[0x100];
            if (pct == 0 || pct == 100)
                std::snprintf(buf, sizeof buf, "%-16s    ", name.c_str());
            else
                std::snprintf(buf, sizeof buf, "%-16s %2d%%", name.c_str(), pct);
            text_.draw(buf, x, y, ftol(fade), 2, 4, colour);
            const unsigned n = static_cast<unsigned>(ftol(fade));
            if (static_cast<int>(n) < 0x14 && n < name.size())
                draw_.colored_box(static_cast<int>(n) * cw + x, y, cw, ch, 0xc, false);
        }
        const int mx = I(0xa03b7c), my = I(0xa03b78);
        if (x <= mx && mx < w + x && y <= my && my < ch + 3 + y) {
            I(0xa08920) = 1; // g_Mouse_CursorShape
            if (m.at<uint8_t>(0xa03b3b) && m.at<uint8_t>(0xa03b6a))
                picked = k + 1; // (PlayClickSound: no sound yet)
        }
    }
    {
        const int it = I(0x993a1c);
        const int x = it - 1 > 7 ? 0x1fb : 10;
        const int y = it - 1 > 7 ? it * 10 - 4 : it * 10 + 0x4c;
        if (picked != -1)
            select_item(picked);
        draw_ui_box_type2(game_, scene_.dev(), x - 5, y - 2, cw * 20 + 10, ch + 4, 1);
    }
    // the labs: needed (red when short) and had, for the kinds the item needs
    static const int kNeedX[3] = {33, 33, 33}, kHaveX[3] = {600, 600, 600}, kY[3] = {210, 265, 320};
    {
        const uint32_t r = item(I(0x992c68));
        const uint8_t s = status(I(0x992c68));
        for (int k = 1; k <= 3; k++) {
            const uint8_t need = m.at<uint8_t>(r + 0x30 + static_cast<uint32_t>(k));
            if (need == 0 || s < 1)
                continue;
            const int have = I(0x6da99c + static_cast<uint32_t>(k + e * 4) * 4);
            text_.draw(std::to_string(need).c_str(), kNeedX[k - 1] - 6, kY[k - 1], 3, 2, 5, have < need ? 1 : 2); // DrawInt
        }
        for (int k = 1; k <= 3; k++) {
            if (m.at<uint8_t>(item(I(0x992c68)) + 0x30 + static_cast<uint32_t>(k)) == 0)
                continue;
            const int have = I(0x6da99c + static_cast<uint32_t>(k + e * 4) * 4);
            text_.draw(std::to_string(have).c_str(), kHaveX[k - 1] - 6, kY[k - 1], 3, 2, 5, 2);
        }
    }
    // the active research, pulsing (g_ColorIntensityMultiplier)
    const int saved = I(0x6ca1f0);
    I(0x6ca1f0) = ftol((std::sin(static_cast<double>(F(0xa2cb90) * 100.0f)) + 1.0) * 20.0 + 40.0);
    const int active = I(0x9930d0 + static_cast<uint32_t>(e) * 4);
    const uint8_t race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(e));
    const auto cost = [&](int tech) {
        const uint32_t r = item(tech);
        const float full = static_cast<float>(m.at<int32_t>(r + 0x38)) * m.at<float>(0x6bd09c + race * 4u);
        int c = ftol((full - static_cast<float>(m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(e) * 4))) *
                     m.at<float>(0x6bd060 + race * 4u) * static_cast<float>(m.at<int32_t>(r + 0x34)) / full);
        if (m.at<uint8_t>(0x99c0a8 + static_cast<uint32_t>(e)))
            c *= 2;
        return c;
    };
    // sprintf's "%d%" ends in a lone '%', which prints nothing
    const auto days_text = [&](int group) {
        char buf[0x100];
        std::snprintf(buf, sizeof buf, (game_.text.get(4, 2, group) + ": %d").c_str(), 0);
        return std::string(buf);
    };
    (void)days_text;
    if (0 < active) {
        char buf[0x100];
        std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, item(active), 0x40).c_str());
        text_.draw(buf, 4, 0x1e, static_cast<int>(std::strlen(buf)), 2, 4, 0x22);
        std::snprintf(buf, sizeof buf, (game_.text.get(4, 2, 3) + ":%d").c_str(), cost(active));
        text_.draw(buf, 4, 0x2a, static_cast<int>(std::strlen(buf)), 2, 4, 0x22);
        std::snprintf(buf, sizeof buf, (game_.text.get(4, 2, 4) + ": %d").c_str(), days_left(active));
        text_.draw(buf, 4, 0x36, static_cast<int>(std::strlen(buf)), 2, 4, 0x22);
    }
    I(0x6ca1f0) = saved;
    const int tech = I(0x992c68);
    if (status(tech) < 5) {
        char buf[0x100];
        std::snprintf(buf, sizeof buf, (game_.text.get(4, 2, 5) + ": %d").c_str(), days_left(tech));
        text_.draw(buf, 0x1fb, 0xaf, static_cast<int>(std::strlen(buf)), 2, 4, 0x22);
        std::snprintf(buf, sizeof buf, (game_.text.get(4, 2, 6) + ": %d").c_str(), cost(tech));
        text_.draw(buf, 10, 0xaf, 0x10, 2, 4, 0x22);
    }
}

void Research::draw()
{
    // ResearchUI_Draw (0x4f4990)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    float& rot_x = F(0xa11fd0);
    float& rot_y = F(0xa11fd4);
    rot_x = rot_x * 0.8f;
    rot_y = rot_y * 0.8f;
    const bool released = B(0xa03b50);
    if (released && B(0xa12168))
        B(0xa12168) = 0;
    float& of = F(0xa12580); // g_ResearchUI_OpenFrame
    Scene::set_anim_frame(root_, of);
    const int page = I(0x99bf3c);
    int phase = I(0x6e8a44);
    B(0xa2d4e4) = 1; // g_ResearchUI_SceneDrawn
    float& angle = F(0xa2d5bc);
    const float min_angle = F(0xa2d638), max_angle = F(0x6e8a38);
    if (I(0x6e8a40) != page) {
        const bool was_still = phase == 0;
        B(0xa2d65c) = 0;
        for (uint32_t i = 0; i < 10; i++)
            F(0xa11d28 + i * 4) = 100000.0f;
        if (was_still) {
            phase = 1;
            I(0x6e8a44) = 1;
            angle = min_angle;
        } else if (phase == -1) {
            phase = 1;
            I(0x6e8a44) = 1;
        }
    }
    I(0x6e8a40) = page;
    const bool closing = B(0xa2cb8c);
    if (B(0xa2d5c5) || closing) {
        bool skip = false;
        if (phase == 1 && max_angle < angle) {
            angle = max_angle;
            // (UpdateObjectProperties_Recursive: the port's render works the matrices out)
            if (!closing) {
                // (15 of the 16 items' states and progress: item 16 keeps its own)
                for (uint32_t i = 0; i < 15; i++) {
                    I(0xa2cb2c + i * 4) = 0;
                    F(0xa2cb98 + i * 4) = 0.0f;
                }
                build_page_scene(I(0x99bf3c));
                update_item_lights();
                const float a = angle / max_angle;
                I(0x6e8a44) = -1;
                for (Item& it : items_) {
                    if (!it.created)
                        continue;
                    const float z = it.h->pos[2] * 1024.0f;
                    float t;
                    if (z <= -950.0f)
                        t = -1050.0f <= z ? ((z + 950.0f) * -1.0f) / 100.0f : 1.0f;
                    else
                        t = 0.01f;
                    t += a;
                    if (1.0f < t)
                        t = 1.0f;
                    set_children_hidden(it.h, !(t <= 0.99f));
                    Scene::set_transparency(it.h, clamp_t(t));
                }
                place_items_on_ball();
                phase = I(0x6e8a44);
                skip = true;
            }
            if (!skip) {
                for (Item& it : items_)
                    if (it.shown && it.created) {
                        Scene::set_hidden(it.h, true);
                        it.shown = false;
                    }
                phase = I(0x6e8a44);
            }
        }
        bool tail = true;
        if (!B(0xa2d5c5)) {
            if (!closing)
                tail = false;
        } else if (!closing) {
            for (uint32_t i = 0; i < 16; i++) {
                float& f = F(0xa12128 + i * 4); // g_ResearchUI_ListRowFade
                if (f < 20.0f)
                    f = static_cast<float>(f + 1.8);
            }
        }
        if (tail) {
            if (phase == -1) {
                angle = static_cast<float>(angle - 0.15);
                if (angle <= min_angle) {
                    angle = min_angle;
                    I(0x6e8a44) = 0;
                    phase = 0;
                    const int it = I(0x993a1c);
                    if (it != 0 && it != -1) {
                        select_item(it);
                        phase = I(0x6e8a44);
                    }
                }
            }
            if (B(0xa2d5c5) && phase == 0)
                update_item_lights();
        }
    }
    float& idle = F(0xa2d648); // g_ResearchUI_IdleAnimFrame
    if (of == 60.0f) {
        idle += 0.25f;
        if (10.0f <= idle)
            idle = 0.0f;
    }
    Scene::set_anim_frame(child14_, idle + of);
    if (!B(0xa2d5c5)) {
        if (60.0f <= of && !closing) {
            B(0xa2d5c5) = 1;
            B(0x9903b4) = 0;
            read_button_base_z();
        }
        if (of < 30.0f) {
            Scene::set_hidden(ball_, true);
            Scene::set_transparency(child14_, clamp_t(1.35f - (of + of) / 60.0f));
        } else {
            Scene::set_hidden(ball_, false);
            const float t = (60.0f - of) * 200.0f;
            const double d = static_cast<double>(t / 1000.0f);
            const float l = t / 2000.0f;
            const float z = -950.0f - t / 10.0f;
            const float y = static_cast<float>(std::cos(d) * 150.0 * l - 35.0);
            const float x = static_cast<float>(std::sin(d) * 200.0 * l);
            Scene::set_position(ball_, x, y, z);
            Scene::set_transparency(ball_, clamp_t(static_cast<float>(t / 12000.0f - 0.6)));
            Scene::set_rotation(ball_, static_cast<float>(std::sin(d)), 0, 0);
            float out[9];
            compose_rotation(ball_->rot, out, 0.002f, 0.0f);
            std::memcpy(ball_->rot, out, sizeof out); // Object_SetRotationMatrix
            Scene::set_transparency(child14_, 0.0f);
        }
    }
    // the camera: at (0, 0, 600) looking down -z, the screen's centre a little low
    for (int k = 0; k < 3; k++) {
        scene_.pivot[k] = 0;
        scene_.offset[k] = 0;
        scene_.angles[k] = 0;
    }
    scene_.offset[2] = 600.0f;
    scene_.half_w = (static_cast<float>(scene_.dev().width() - 1) * 320.0f) / 639.0f;
    scene_.half_h = (static_cast<float>(scene_.dev().height() - 1) * 250.0f) / 479.0f;
    uint8_t& press_start = B(0xa2d655);
    uint8_t& press_done = B(0xa12125);
    int32_t& depth = I(0xa2d640); // g_ResearchUI_PressDepth
    const int32_t pressed = I(0x6e8a48);
    if (press_start)
        press_done = 0;
    if (B(0xa2d5c5)) {
        const Handle wheel = Scene::sub_object(root_, 0xd);
        B(0xa2d654) = 0;
        float& frame = F(0xa2d64c);
        if (frame != F(0xa2d650) && depth == 0 && press_done && I(0x6e8a44) != 1) {
            if (!B(0xa12127)) {
                frame += 2.0f;
                if (frame == 50.0f)
                    frame = 0.0f;
            } else {
                frame -= 2.0f;
                if (frame == -2.0f)
                    frame = 48.0f;
            }
            B(0xa2d654) = 1;
            Scene::set_anim_frame(wheel, frame + 70.0f);
        }
    }
    bool enable = I(0x6e8a44) == 0;
    if (B(0xa2d654))
        enable = false;
    if (!press_done && pressed != 0xc9)
        enable = false;
    if (!B(0xa2d5c5) || closing)
        enable = false;
    for (int el = 5; el <= 0x10; el++)
        enable_ui_element(game_, el, enable);
    uint8_t& bottomed = B(0xa2d644); // g_ResearchUI_PressBottomed
    if (60.0f <= of) {
        if (press_start) {
            press_start = 0;
            if (pressed == 0xc9) {
                const Handle face = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 0xf), 1), 0);
                if (!B(0xa12124)) {
                    Scene::set_texture(face, double_texture_);
                    bottomed = 1;
                } else {
                    Scene::set_texture(face, double_active_texture_);
                    bottomed = 0;
                }
            } else {
                bottomed = 0;
            }
            I(0x6e8a50) = pressed; // g_ResearchUI_LastPress_Unused
        }
        if (pressed != -1) {
            if (!bottomed) {
                depth += 7;
                if (10 < depth)
                    depth = 10;
                press_button_model(pressed, depth);
                if (depth == 10 && pressed != 0xc9)
                    bottomed = 1;
            } else if (depth != 0) {
                depth -= 7;
                if (depth < 1) {
                    press_done = 1;
                    depth = 0;
                }
                press_button_model(pressed, depth);
            }
        }
    }
    float& root_y = F(0xa2d5c0);
    root_y = (1.0f - of / 60.0f) * 26.0f + 3.0f;
    Scene::set_position(root_, 0, static_cast<float>(ftol(root_y)), -650.0f);
    // (g_ResearchUI_MouseLight_Unused is never set)
    if (B(0x6e8a3c)) { // g_ResearchUI_FadeButton_Unused (set in the data): the button 0's face pulses
        const Handle face = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 0xf), 0), 0);
        Scene::set_transparency(face, clamp_t(F(0xa120b0)));
    }
    const int mx = I(0xa03b7c), my = I(0xa03b78);
    const auto near_ball = [&] {
        const float bx = ball_->pos[0] + 320.0f, by = ball_->pos[1] + 240.0f;
        const float dy = by - static_cast<float>(my), dx = bx - static_cast<float>(mx);
        return std::sqrt(static_cast<double>(dy * dy + dx * dx)) < 160.0 && B(0xa03b3b) && B(0xa03b5d);
    };
    if (B(0xa2d5c5) && near_ball()) {
        I(0xa12578) = mx;
        I(0xa1257c) = my;
        B(0xa11ee8) = 1; // g_ResearchUI_BallPressed_Unused
    }
    float l2c, l28;
    if (!closing) {
        l2c = 1.0f;
        l28 = (of / 60.0f + of / 60.0f) - 1.0f;
    } else {
        l28 = 1.0f;
        l2c = (of / 60.0f + of / 60.0f) - 1.0f;
    }
    I(0xa11fa8) = 0x87; // g_ResearchUI_LeftPanelW
    I(0xa11f9c) = 0x87; // RightPanelW
    F(0xa11ee4) = 124.0f - l2c * 43.0f; // PanelY
    I(0xa11fd8) = 3;    // LeftPanelX
    I(0xa11d54) = 500;  // RightPanelX
    F(0xa11ee0) = l2c * 106.0f; // PanelHeight
    F(0xa11fdc) = F(0xa11ee0);  // LeftPanelHeight
    F(0xa11fe0) = F(0xa11ee4);  // LeftPanelY
    if (30.0f < of) {
        const float out_a = (1.0f - l28) * 205.0f + 50.0f;
        const float fill_a = (1.0f - l28) * 150.0f + 105.0f;
        const auto b = [&](int i) { return F(0xa2cd48 + static_cast<uint32_t>(i) * 4); };
        const auto panel = [&](int i, float x, float y, float w, float h) {
            prims_.set_panel(i, 0xa2cbe0, x, y, w, h, false, {0, b(i) * 54.0f, b(i) * 90.0f, fill_a},
                             {0, b(i) * 90.0f, b(i) * 130.0f, out_a}, 0.005f, 0.005f);
        };
        const float py = F(0xa11ee4), ph = F(0xa11ee0);
        panel(0, 3.0f, py, 135.0f, ph);
        panel(1, static_cast<float>(I(0xa11d54)), py, static_cast<float>(I(0xa11f9c)), ph);
        panel(2, static_cast<float>(I(0xa11fd8) + 2), (F(0xa11fdc) + F(0xa11fe0)) - 15.0f, static_cast<float>(I(0xa11fa8) - 4),
              13.0f);
        panel(3, static_cast<float>(I(0xa11d54) + 2), (ph + py) - 15.0f, static_cast<float>(I(0xa11f9c) - 4), 13.0f);
        if (I(0x9930d0 + static_cast<uint32_t>(I(0x6d2c68)) * 4) != 0)
            panel(4, 1.0f, 26.0f, 108.0f, 42.0f);
    }
    if (B(0x6e8040)) { // the opening: the lab's parts fly in
        const Handle group = Scene::sub_object(root_, 0xf);
        const float f = 1.0f - of / 60.0f;
        Scene::set_position(group, F(0x6e8128), f * 700.0f + F(0x6e812c), f * 1400.0f + F(0x6e8130));
        const float s2 = static_cast<float>(std::sin(static_cast<double>(f + f)));
        Scene::set_rotation(group, s2 + s2, 0, 0);
        Scene::set_position(child14_, F(0xa2d628), f * 200.0f + F(0xa2d62c), F(0xa2d630) - f * 1000.0f);
        Scene::set_rotation(child14_, static_cast<float>(std::sin(static_cast<double>(f + f)) * 3.0), s2 + s2, 0);
    }
    if (of == 0.0f)
        Scene::set_hidden(Scene::sub_object(root_, 0xe), closing);
    {
        const double lc = static_cast<double>(F(0xa2cb90) * 20.0f);
        const Handle top = scene_.world_object();
        const float v1[3] = {static_cast<float>(std::sin(lc) * 300.0), static_cast<float>(std::cos(lc) * 200.0), -950.0f};
        if (orange_light_ >= 0)
            Scene::set_light_vector(top, orange_light_, v1);
        const double lc2 = static_cast<double>(F(0xa2cb90) * 20.0f + 1.57075f);
        const float v2[3] = {static_cast<float>(std::sin(lc2) * 300.0), static_cast<float>(std::cos(lc2) * 200.0), -950.0f};
        if (blue_light_ >= 0)
            Scene::set_light_vector(top, blue_light_, v2);
    }
    top_bar_.draw_overlay_panels(prims_);
    {
        // the start / stop button's face
        const Handle face = Scene::sub_object(Scene::sub_object(Scene::sub_object(root_, 0xf), 4), 0);
        const int e = I(0x6d2c68);
        if (I(0x9930d0 + static_cast<uint32_t>(e) * 4) < 1)
            Scene::set_texture(face, can_start(I(0x992c68)) ? start_texture_ : empty_texture_);
        else
            Scene::set_texture(face, stop_texture_);
    }
    {
        // the labs the item needs: building (objects 7, 2), tank (6, 1), ship (5, 0)
        const uint32_t r = item(I(0x992c68));
        struct Lab {
            uint32_t need, fade, target;
            int a, b;
        };
        static const Lab kLabs[3] = {{0x33, 0xa2cb24, 0xa2d4e0, 7, 2}, {0x32, 0xa2cb20, 0xa2d4dc, 6, 1}, {0x31, 0xa2cb1c, 0xa2d4d8, 5, 0}};
        for (const Lab& lab : kLabs) {
            const bool none = m.at<uint8_t>(r + lab.need) == 0;
            F(lab.target) = none ? 1.0f : 0.0f;
            const float fade = F(lab.fade);
            for (int o : {lab.a, lab.b}) {
                const Handle h = Scene::sub_object(root_, o);
                Scene::set_transparency(h, clamp_t(fade));
                Scene::set_anim_frame(h, of);
                if (none) {
                    Scene::force_off(h, 4);
                    if (fade == 1.0f)
                        Scene::set_hidden(h, true);
                } else {
                    Scene::force_on(h, 4);
                    if (fade != 0.0f)
                        Scene::set_hidden(h, false);
                }
            }
        }
    }
    {
        // the door (object 16): shown while the lab opens or closes; hidden by the
        // frame 20 of the opening, or when it opens back from (or closes to) the
        // diplomacy screen (9)
        const Handle door = Scene::sub_object(root_, 0x10);
        const bool opened = B(0xa2d5c5);
        if (closing || !opened)
            Scene::set_hidden(door, false);
        bool hide = false;
        if (20.0f < of) {
            if (closing && I(0xa2d620) == 9)
                hide = true;
            else if (!opened && !closing && I(0xa2d624) == 9)
                hide = true;
        } else {
            if (closing) {
                Scene::set_hidden(door, false);
                if (I(0xa2d620) == 9)
                    hide = true;
                else if (!opened && !closing && I(0xa2d624) == 9)
                    hide = true;
            } else if (!opened && I(0xa2d624) == 9) {
                hide = true;
            }
        }
        if (hide)
            Scene::set_hidden(door, true);
        if (of == 20.0f && B(0x6e8040) && !closing)
            Scene::set_hidden(door, true);
    }
    {
        const int c = ftol(of / 60.0f * 128.0f);
        const uint32_t colour = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                                static_cast<uint32_t>(0xff - c) | 0xff000000u;
        // UIImage_DrawFullscreen(0x34): the screen's picture under the scene
        draw_.fullscreen(0x34, colour);
    }
    scene_.render(false);
    if (B(0xa2d5c5) && !pick_item_under_mouse())
        animate_selected_item();
    if (released && B(0xa11ee8))
        B(0xa11ee8) = 0;
    if (B(0xa2d5c5)) {
        float out[9];
        compose_rotation(ball_->rot, out, rot_x, rot_y);
        std::memcpy(ball_->rot, out, sizeof out);
    }
    uint8_t& ball_drag = B(0xa11d50);
    if (released && ball_drag)
        ball_drag = 0;
    if (near_ball())
        ball_drag = 1;
    const bool dragging = B(0xa12168);
    bool place = false;
    if (!dragging && B(0xa2d5c5) && ball_drag) {
        const int dx = I(0xa12578) - mx, dy = I(0xa1257c) - my;
        I(0xa12578) = mx;
        I(0xa1257c) = my;
        rot_x = static_cast<float>(rot_x * 0.9 + (static_cast<float>(dx) / 30.0) * 0.1);
        rot_y = static_cast<float>(rot_y * 0.9 + (static_cast<float>(dy) / 30.0) * 0.1);
    }
    if (B(0xa2d5c5)) {
        if (!ball_drag) {
            float out[9];
            compose_rotation(ball_->rot, out, 0.002f, 0.0f);
            std::memcpy(ball_->rot, out, sizeof out);
        }
        place = B(0xa2d5c5) || closing;
    } else {
        place = closing;
    }
    if (place)
        place_items_on_ball();
    if (B(0x6ca1f8)) { // g_UIPanel_Effects
        // the two panels' effect polygons (DrawPolygon): their clock
        // (g_ResearchUI_PanelEffectInput_NeverSet) is never set, so t is 0; the two
        // echoes only with their fades, which are never set either
        const float v = 1.0f - l28;
        const int out_a = ftol(static_cast<double>(v) * 105.0 + 150.0); // the outline's alpha (not read)
        const int fill_a = ftol(static_cast<double>(v) * 50.0 + 205.0);
        (void)out_a;
        const float clock = F(0xa2d0b8);
        const auto left = [&](float t, int kind) {
            prims_.draw_polygon(I(0xa11fd8), ftol(F(0xa11fe0)), I(0xa11fa8), ftol(F(0xa11fdc)), 0, 0x36, 0x5a, fill_a, t,
                                kind);
        };
        const auto right = [&](float t, int kind) {
            prims_.draw_polygon(I(0xa11d54), ftol(F(0xa11ee4)), I(0xa11f9c), ftol(F(0xa11ee0)), 0, 0x36, 0x5a, fill_a, t,
                                kind);
        };
        left(static_cast<float>(std::fmod(static_cast<double>(clock), 1.0)), 0);
        right(static_cast<float>(std::fmod(static_cast<double>(clock / 2.0f), 1.0)), 0);
        if (F(0xa2cfc0) != 0.0f) // g_ResearchUI_PanelEcho1Fade_NeverSet
            left(1.0f - F(0xa2cfc0), I(0xa2d038));
        if (F(0xa2cfc4) != 0.0f)
            right(1.0f - F(0xa2cfc4), I(0xa2d03c));
    }
    B(0xa2d4e5) = 0; // g_ResearchUI_Resumed_Unused
}

} // namespace ig2::ui
