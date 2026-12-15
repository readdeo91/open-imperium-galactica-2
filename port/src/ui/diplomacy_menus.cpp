// The diplomacy screen's menus (DiploMenu_*): 66 pop-up menus in the game's memory
// image (0x1ba8 bytes each from 0x834938: 110 items of 0x40 bytes, then the count,
// the colours, the font, the place, the hovered and the chosen item, the gap and
// whether it is open). Filled by SetupBaseMenus, SetupMenus, SetupPartnerMenus,
// FillOfferMenus and BuildSpecialsMenu, placed by PlaceSubmenu, drawn by Draw (pass 1
// queues and draws the panel, pass 2 the texts) and DrawSubmenu.
#include "ui/diplomacy.h"

#include "ui/diplomacy_globals.h"
#include "ui/text.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"

#include <cmath>
#include <algorithm>
#include <cstring>
#include <string>

namespace ig2::ui {

using namespace diplomacy;

namespace {

int columns(int count, int max_rows)
{
    // ftol(ceil((double)count / MaxRows))
    return static_cast<int>(std::ceil(static_cast<double>(count) / static_cast<double>(max_rows)));
}

} // namespace

void Diplomacy::menu_set_item(int n, int k, const std::string& text, int sub, int value)
{
    put(item(n, k) + kItText, text, 0x34);
    game_.mem.at<int32_t>(item(n, k) + kItSub) = sub;
    game_.mem.at<int32_t>(item(n, k) + kItValue) = value;
}

int Diplomacy::max_item_len(int n)
{
    // the longest item text of the menu (strlen; none for a count below 1)
    int len = 0;
    const int count = game_.mem.at<int32_t>(menu(n) + kMCount);
    for (int k = 0; k < count; k++)
        len = std::max(len, static_cast<int>(cstr(item(n, k) + kItText, 0x40).size()));
    return len;
}

// ---- the filling ----

void Diplomacy::setup_base_menus()
{
    // DiplomacyUI_SetupBaseMenus (0x484ef0)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int dx = I(kDefaultX), dy = I(kDefaultY);
    const auto look = [&](int n, int x, int y, int gap, int font, int open) {
        I(menu(n) + kMX) = x;
        I(menu(n) + kMY) = y;
        I(menu(n) + kMGap) = gap;
        I(menu(n) + kMFont) = font;
        I(menu(n) + kMHoverColour) = 0x22;
        I(menu(n) + kMColour) = 2;
        I(menu(n) + kMOpen) = open;
    };
    const auto action = [&](int k) { return cstr(kActionNames + static_cast<uint32_t>(k) * 0x14, 0x14); };
    // menu 0: the actions (item 1's text is never set: the second copy goes to item 2)
    put(item(0, 0), action(0), 0x34);
    put(item(0, 2), action(1), 0x34);
    put(item(0, 2), action(2), 0x34);
    put(item(0, 3), action(3), 0x34);
    put(item(0, 4), action(4), 0x34);
    put(item(0, 5), action(5), 0x34);
    I(item(0, 2) + kItSub) = 1;
    I(item(0, 4) + kItSub) = 1;
    look(0, dx, dy, 6, 3, 1);
    I(item(0, 0) + kItSub) = 0x29;
    I(item(0, 1) + kItSub) = 0x13;
    I(item(0, 3) + kItSub) = 0x15;
    I(item(0, 5) + kItSub) = -1;
    I(menu(0) + kMCount) = 6;
    look(1, 0xa8, 0x15e, 4, 2, 0);
    I(item(1, 0) + kItSub) = 2;
    I(item(1, 2) + kItSub) = 4;
    look(2, 0x109, 0x121, 4, 2, 0);
    look(3, 0x109, 0x12d, 4, 2, 0);
    look(4, 0x109, 0x139, 4, 2, 0);
    const auto t7 = [&](int i) { return game_.text.get(6, 7, i); };
    // 40: send / take back
    menu_set_item(40, 0, t7(1), -1, I(item(40, 0) + kItValue));
    menu_set_item(40, 1, t7(2), -1, I(item(40, 1) + kItValue));
    look(40, dx, dy, 6, 3, 1);
    I(menu(40) + kMCount) = 2;
    look(41, dx, dy, 4, 2, 0);
    look(19, dx, dy, 4, 2, 0);
    // 42: yes / no
    menu_set_item(42, 0, t7(3), -1, I(item(42, 0) + kItValue));
    menu_set_item(42, 1, t7(4), -1, I(item(42, 1) + kItValue));
    look(42, dx, dy, 6, 3, 1);
    I(menu(42) + kMCount) = 2;
    // 43: yes / no / the counter-offer (its count 2: the third item is never shown)
    menu_set_item(43, 0, t7(3), -1, I(item(43, 0) + kItValue));
    menu_set_item(43, 1, t7(4), -1, I(item(43, 1) + kItValue));
    menu_set_item(43, 2, t7(5), 0x15, I(item(43, 2) + kItValue));
    look(43, dx, dy, 6, 3, 1);
    I(menu(43) + kMCount) = 2;
    // 44: the first action alone (the calls blocked)
    menu_set_item(44, 0, action(0), 0x29, I(item(44, 0) + kItValue));
    look(44, dx, dy, 6, 3, 1);
    I(menu(44) + kMCount) = 1;
    for (int n : {46, 47, 48}) {
        menu_set_item(n, 0, t7(n - 40), -1, I(item(n, 0) + kItValue));
        look(n, dx, dy, 6, 3, 1);
        I(menu(n) + kMCount) = 1;
    }
    for (int n : {49, 62, 63, 64, 65, 60, 61, 51, 52})
        look(n, dx, dy, 4, 2, 1);
    // 50 (the specials): no place set here
    I(menu(50) + kMGap) = 4;
    I(menu(50) + kMHoverColour) = 0x22;
    I(menu(50) + kMFont) = 2;
    I(menu(50) + kMColour) = 2;
    I(menu(50) + kMOpen) = 1;
}

void Diplomacy::setup_menus()
{
    // DiplomacyUI_SetupMenus: 20 (the exchange: what is asked, cancel) and 21 (what is
    // asked: the money, the empire, the planet, the inventions' groups), 22-24 closed
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto t10 = [&](int i) { return game_.text.get(6, 10, i); };
    I(menu(20) + kMHoverColour) = 0x22;
    I(menu(21) + kMHoverColour) = 0x22;
    I(item(20, 0) + kItSub) = 0x15;
    I(item(20, 1) + kItSub) = -1;
    I(menu(20) + kMColour) = 2;
    I(menu(20) + kMFont) = 3;
    I(menu(20) + kMX) = I(kDefaultX);
    I(menu(20) + kMY) = I(kDefaultY);
    I(menu(20) + kMGap) = 6;
    I(menu(20) + kMOpen) = 1;
    I(menu(20) + kMCount) = 2;
    put(item(20, 0), t10(5), 0x34);
    put(item(20, 1), t10(6), 0x34);
    I(menu(21) + kMX) = 0xa8;
    I(menu(21) + kMY) = 0x15e;
    I(menu(21) + kMGap) = 4;
    I(menu(21) + kMFont) = 2;
    I(menu(21) + kMColour) = 2;
    I(menu(21) + kMOpen) = 0;
    put(item(21, 0), t10(1), 0x34);
    put(item(21, 2), t10(3), 0x34);
    I(item(21, 0) + kItSub) = 0x16;
    I(item(21, 2) + kItSub) = 0x18;
    for (int g = 0; g < 12; g++) {
        put(item(21, 3 + g), cstr(kInventionGroupNames + static_cast<uint32_t>(g) * 0x1e, 0x1e), 0x34);
        I(item(21, 3 + g) + kItSub) = 0x19 + g;
    }
    for (int n : {22, 23, 24}) {
        I(menu(n) + kMFont) = 2;
        I(menu(n) + kMColour) = 2;
        I(menu(n) + kMGap) = 4;
    }
    put(item(21, 1), t10(4), 0x34);
    I(item(21, 1) + kItSub) = 0x3d;
    I(item(21, 1) + kItValue) = 300;
    I(menu(21) + kMCount) = 0xf;
    for (int n : {22, 23, 24}) {
        I(menu(n) + kMHoverColour) = 0x22;
        I(menu(n) + kMOpen) = 0;
    }
}

void Diplomacy::setup_partner_menus()
{
    // DiplomacyUI_SetupPartnerMenus: the menus that depend on the empire spoken to
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int player = I(kPlayer);
    const int cur = I(kCurrentEvent);
    const int id = event_id(cur);
    const auto t = [&](int g, int i) { return game_.text.get(6, g, i); };
    for (int i = 0; i < 6; i++)
        put(item(0, i), t(6, i + 1), 0x34);
    I(menu(0) + kMCount) = 6;
    // (the event's empire -1: the matrix read one pair before the player's row)
    int rel = B(relation(player, id));
    if (I(kOverride1) != -1)
        rel = I(kOverride1);
    int trade = 0;
    if (-1 < cur && B(trade_agreement(player, id)) != 0)
        trade = 1;
    // 41: the relations offered
    const auto set41 = [&](int k, int text, int value, int sub = -1) { menu_set_item(41, k, t(8, text), sub, value); };
    switch (rel) {
    case 0:
        I(menu(41) + kMCount) = 0;
        break;
    case 1:
        set41(0, 1, 0);
        set41(1, 2, 1);
        I(menu(41) + kMCount) = 2;
        break;
    case 2:
        set41(0, 2, 1);
        I(menu(41) + kMCount) = 1;
        break;
    case 3:
        set41(0, 3, 2);
        set41(1, 4, 3);
        set41(2, 5, 7, 0x3f);
        I(menu(41) + kMCount) = 3;
        break;
    case 4:
        set41(0, 3, 2);
        set41(1, 6, 4);
        set41(2, 7, 5);
        set41(3, 5, 7, 0x3f);
        set41(4, 8, 8);
        I(menu(41) + kMCount) = 5 - trade;
        break;
    case 5:
        set41(0, 3, 2);
        set41(1, 9, 6);
        set41(2, 5, 7, 0x3f);
        set41(3, 8, 8);
        I(menu(41) + kMCount) = 4 - trade;
        break;
    }
    menu_place_submenu(0x29, 0);
    // 19: the requests
    const auto set19 = [&](int k, int text, int value, int sub = -1) { menu_set_item(19, k, t(9, text), sub, value); };
    switch (rel) {
    case 0:
        I(menu(19) + kMCount) = 0;
        break;
    case 1:
        set19(0, 1, 0);
        set19(1, 2, 1);
        set19(2, 3, 4);
        I(menu(19) + kMCount) = 3;
        break;
    case 2:
        set19(0, 1, 0);
        set19(1, 2, 1);
        set19(2, 4, 3);
        set19(3, 5, 6, 0x31);
        set19(4, 3, 4);
        I(menu(19) + kMCount) = 5;
        break;
    case 3:
        set19(0, 6, 2);
        set19(1, 4, 3);
        set19(2, 5, 6, 0x31);
        set19(3, 3, 4);
        set19(4, 2, 1);
        I(menu(19) + kMCount) = 5;
        break;
    case 4:
        set19(0, 6, 2);
        set19(1, 4, 3);
        set19(2, 5, 6, 0x31);
        set19(3, 7, 9);
        I(menu(19) + kMCount) = 4;
        break;
    case 5: {
        // the birthday's wishes in the empire's birthday month, once
        const bool birthday = cur != -1 && I(kBirthdayMonth + static_cast<uint32_t>(id) * 4) == I(kMonth) &&
                              B(kBirthdaySent + static_cast<uint32_t>(id)) == 0;
        set19(0, 6, 2);
        set19(1, 4, 3);
        set19(2, 8, 6, 0x31);
        if (birthday)
            set19(3, 9, 8);
        I(menu(19) + kMCount) = (birthday ? 1 : 0) + 3;
        break;
    }
    }
    menu_place_submenu(0x13, 0);
    // 1: what is offered
    put(item(1, 0), t(10, 1), 0x34);
    put(item(1, 2), t(10, 3), 0x34);
    for (int g = 0; g < 12; g++) {
        put(item(1, 3 + g), cstr(kInventionGroupNames + static_cast<uint32_t>(g) * 0x1e, 0x1e), 0x34);
        I(item(1, 3 + g) + kItSub) = 5 + g;
    }
    put(item(1, 1), t(10, 4), 0x34);
    I(item(1, 1) + kItSub) = 0x3c;
    I(item(1, 1) + kItValue) = 300;
    I(menu(1) + kMCount) = 0xf;
    menu_place_submenu(1, 0);
    // 2: the money
    static const char* const money[6] = {"10.000 ", "20.000 ", "50.000 ", "100.000 ", "200.000 ", "400.000 "};
    for (int k = 0; k < 6; k++)
        menu_set_item(2, k, std::string(money[k]) + cstr(deal_word(13), 0x41), -1, k);
    I(menu(2) + kMCount) = 6;
    menu_place_submenu(2, 1);
    // 3: the hostage the player holds of the empire
    I(menu(3) + kMCount) = -1;
    if (-1 < cur && 0 < I(kHostageKind + static_cast<uint32_t>(id) * 4) &&
        I(kHostageHolder + static_cast<uint32_t>(id) * 4) == player) {
        format_hostage_name(id, I(kHostageKind + static_cast<uint32_t>(id) * 4));
        put(item(3, 0), cstr(kHostageName, 0x100), 0x34);
        I(menu(3) + kMCount) = 1;
    }
    I(item(3, 0) + kItSub) = -1;
    menu_place_submenu(3, 1);
    // 4: the player's planets
    int n = 0;
    for (int p = 1; p < I(kMaxPlanets) + 1; p++)
        if (B(planet_rec(p) + 0x20) == player) {
            put(item(4, n), cstr(planet_rec(p), 0x14), 0x15); // strncpy 0x14
            I(item(4, n) + kItValue) = p;
            I(item(4, n) + kItSub) = -1;
            n++;
        }
    I(menu(4) + kMCount) = n;
    menu_place_submenu(4, 1);
    // 5-16: the inventions the player knows and the empire does not, by group
    for (int g = 0; g < 12; g++) {
        const int mn = 5 + g;
        I(menu(mn) + kMX) = 0x109;
        I(menu(mn) + kMGap) = 4;
        I(menu(mn) + kMFont) = 2;
        I(menu(mn) + kMHoverColour) = 0x22;
        I(menu(mn) + kMColour) = 2;
        I(menu(mn) + kMOpen) = 0;
        int c = 0;
        for (int j = 0; j < 16; j++) {
            const int it = g * 16 + j + 1;
            if (B(item_status(it, player)) == 5 && B(research_knowledge(it, player, id)) == 0) {
                put(item(mn, c), cstr(kItems + static_cast<uint32_t>(it) * 0x114, 0x10), 0x11); // strncpy 0x10
                I(item(mn, c) + kItValue) = it;
                I(item(mn, c) + kItSub) = -1;
                c++;
            }
        }
        I(menu(mn) + kMCount) = c;
        menu_place_submenu(mn, 1);
    }
    // the empires: the events' (not the current one, active) and the race-5 empires
    const auto fill = [&](int mn, auto&& event_ok, auto&& race5_ok, bool skip_cur = true) {
        int c = 0;
        for (int i = 0; i < I(kNumEvents); i++) {
            if (skip_cur && i == cur)
                continue;
            const int e = event_id(i);
            if (B(kActive + static_cast<uint32_t>(e)) == 0 || !event_ok(e))
                continue;
            menu_set_item(mn, c, empire_race_name(e), -1, e);
            c++;
        }
        for (int e = 1; e < 9; e++)
            if (B(kRace + static_cast<uint32_t>(e)) == 5 && e != player && B(kActive + static_cast<uint32_t>(e)) != 0 &&
                race5_ok(e)) {
                menu_set_item(mn, c, empire_race_name(e), -1, e);
                c++;
            }
        I(menu(mn) + kMCount) = c;
    };
    const auto known = [&](int a, int b) { return B(kDiscovery + static_cast<uint32_t>(a * 0x13 + b)) != 0; };
    const auto rel_of = [&](int a, int b) { return B(relation(a, b)); };
    fill(0x31, [](int) { return true; }, [&](int e) { return known(player, e); });
    menu_place_submenu(0x31, 1);
    fill(0x41, [&](int e) { return rel_of(id, e) != 1; }, [&](int e) { return known(id, e) && rel_of(id, e) != 1; });
    menu_place_submenu(0x41, 1);
    fill(0x3e, [&](int e) { return rel_of(player, e) != 1; },
         [&](int e) { return known(player, e) && rel_of(player, e) != 1; });
    menu_place_submenu(0x3e, 1);
    fill(0x3f, [&](int e) { return rel_of(player, e) != 1 && rel_of(id, e) != 1; },
         [&](int e) { return known(id, e) && known(player, e) && rel_of(player, e) != 1 && rel_of(id, e) != 1; });
    menu_place_submenu(0x3f, 1);
    fill(0x40, [&](int e) { return rel_of(player, e) != 1 && rel_of(id, e) == 1; },
         [&](int e) { return known(id, e) && known(player, e) && rel_of(player, e) != 1 && rel_of(id, e) == 1; });
    menu_place_submenu(0x40, 1);
    // 51: the events' empires only
    fill(0x33, [](int) { return true; }, [](int) { return false; });
    menu_place_submenu(0x33, 0x15);
    // 60: the player, then the empires with a planet the player knows
    const auto owns_known = [&](int e) {
        for (int p = 1; p <= I(kMaxPlanets); p++)
            if (B(planet_rec(p) + 0x20) == e && 0 < m.at<int16_t>(planet_known(p, player)))
                return true;
        return false;
    };
    {
        menu_set_item(0x3c, 0, empire_race_name(player), -1, player);
        int c = 1;
        for (int i = 0; i < I(kNumEvents); i++) {
            if (i == cur)
                continue;
            const int e = event_id(i);
            if (B(kActive + static_cast<uint32_t>(e)) == 0 || !owns_known(e))
                continue;
            menu_set_item(0x3c, c, empire_race_name(e), -1, e);
            c++;
        }
        for (int e = 1; e < 9; e++)
            if (B(kRace + static_cast<uint32_t>(e)) == 5 && e != player && B(kActive + static_cast<uint32_t>(e)) != 0 &&
                known(player, e) && owns_known(e)) {
                menu_set_item(0x3c, c, empire_race_name(e), -1, e);
                c++;
            }
        I(menu(0x3c) + kMCount) = c;
    }
    menu_place_submenu(0x3c, 1);
    // 61: every event's empire (the current one too), and the race-5 empires known
    fill(0x3d, [](int) { return true; }, [&](int e) { return known(player, e); }, false);
    menu_place_submenu(0x3d, 0x15);
    // 52: the player's own empire, with an alliance (1) or ... (4)
    I(menu(0x34) + kMCount) = 0;
    if (cur != -1 && (rel_of(player, id) == 1 || rel_of(player, id) == 4)) {
        menu_set_item(0x34, 0, empire_race_name(player), -1, player);
        I(menu(0x34) + kMCount) = 1;
    }
    menu_place_submenu(0x34, 1);
}

void Diplomacy::fill_offer_menus()
{
    // DiplomacyUI_FillOfferMenus: what the player asks for (22 the money, 23 the
    // player's hostage the empire holds, 24 the empire's planets the player knows,
    // 25-36 the empire's inventions the player has not)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int player = I(kPlayer);
    const int cur = I(kCurrentEvent);
    static const char* const money[5] = {"10.000 ", "20.000 ", "50.000 ", "100.000 ", "200.000 "};
    // (item 5 keeps its text: the original copies five; the list of six has the
    // 400.000 of before)
    for (int k = 0; k < 5; k++)
        put(item(22, k), money[k], 0x34);
    for (int k = 0; k < 6; k++) {
        cat(item(22, k), cstr(deal_word(11), 0x41), 0x34);
        I(item(22, k) + kItValue) = k;
        I(item(22, k) + kItSub) = -1;
    }
    I(menu(22) + kMCount) = 6;
    menu_place_submenu(0x16, 0x15);
    I(menu(23) + kMCount) = -1;
    if (-1 < cur && 0 < I(kHostageKind + static_cast<uint32_t>(player) * 4) &&
        I(kHostageHolder + static_cast<uint32_t>(player) * 4) == event_id(cur)) {
        format_hostage_name(player, I(kHostageKind + static_cast<uint32_t>(player) * 4));
        put(item(23, 0), cstr(kHostageName, 0x100), 0x34);
        I(menu(23) + kMCount) = 1;
    }
    I(item(23, 0) + kItSub) = -1;
    menu_place_submenu(0x17, 0x15);
    int n = 0;
    if (cur != -1)
        for (int p = 1; p < I(kMaxPlanets) + 1; p++)
            if (B(planet_rec(p) + 0x20) == event_id(cur) && m.at<int16_t>(planet_known(p, player)) != 0) {
                put(item(24, n), cstr(planet_rec(p), 0x14), 0x15);
                I(item(24, n) + kItValue) = p;
                I(item(24, n) + kItSub) = -1;
                n++;
            }
    I(menu(24) + kMCount) = n;
    menu_place_submenu(0x18, 0x15);
    for (int g = 0; g < 12; g++) {
        const int mn = 0x19 + g;
        I(menu(mn) + kMFont) = 2;
        I(menu(mn) + kMX) = 0x109;
        // (Y: an uninitialised local of the original, set by the placing below)
        I(menu(mn) + kMGap) = 4;
        I(menu(mn) + kMHoverColour) = 0x22;
        I(menu(mn) + kMColour) = 2;
        I(menu(mn) + kMOpen) = 0;
        int c = 0;
        for (int j = 0; j < 16; j++) {
            const int it = g * 16 + j + 1;
            if (B(item_status(it, player)) != 5 && B(research_knowledge(it, player, event_id(cur))) != 0) {
                put(item(mn, c), cstr(kItems + static_cast<uint32_t>(it) * 0x114, 0x10), 0x11);
                I(item(mn, c) + kItValue) = it;
                I(item(mn, c) + kItSub) = -1;
                c++;
            }
        }
        I(menu(mn) + kMCount) = c;
        menu_place_submenu(mn, 0x15);
    }
}

void Diplomacy::build_specials_menu()
{
    // DiploMenu_BuildSpecialsMenu: menu 50, the special negotiations offered by the
    // empire spoken to (one of 2 000 000 money for the 0x217b one, unaffordable: shown
    // disabled)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int cur = I(kCurrentEvent);
    int c = 0;
    if (cur != -1)
        for (int k = 0; k < I(kSpecialActiveCount); k++) {
            const uint32_t r = kSpecialActive + static_cast<uint32_t>(k) * 0xc;
            const int id = I(r), empire = I(r + 4), index = I(r + 8);
            if (id == 0 || empire != event_id(cur))
                continue;
            put(item(50, c), cstr(kSpecialTitle + static_cast<uint32_t>(index) * 0x48, 0x14), 0x15);
            I(item(50, c) + kItValue) = index;
            I(item(50, c) + kItSub) = -1;
            m.at<uint8_t>(item(50, c) + kItDisabled) = 0;
            if (id == 0x217b && m.at<double>(kMoney + static_cast<uint32_t>(I(kPlayer)) * 8) < 2000000.0)
                m.at<uint8_t>(item(50, c) + kItDisabled) = 1;
            c++;
        }
    I(item(0, 5) + kItSub) = 0x32;
    I(menu(50) + kMCount) = c;
    menu_place_submenu(0x32, 0);
}

// ---- the primitives ----

void Diplomacy::menu_place_submenu(int c, int p)
{
    // DiploMenu_PlaceSubmenu: c right of p's columns, at the row of p's item that opens
    // it (or at the row of c's column count), moved up to stay on the screen
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int max_rows = I(kMaxRows), gap = I(kColumnGap);
    const int len = max_item_len(p);
    const int cols_p = columns(I(menu(p) + kMCount), max_rows);
    const int cols_c = columns(I(menu(c) + kMCount), max_rows);
    const int fp = I(menu(p) + kMFont), fc = I(menu(c) + kMFont);
    I(menu(c) + kMX) = (I(kFontW + static_cast<uint32_t>(fp) * 4) * len + gap) * cols_p + I(menu(p) + kMX) - gap + 5;
    int row = cols_c;
    for (int k = 0; k < I(menu(p) + kMCount); k++)
        if (I(item(p, k) + kItSub) == c)
            row = k;
    const int y = (I(kFontH + static_cast<uint32_t>(fp) * 4) + I(menu(p) + kMGap)) * row + I(menu(p) + kMY);
    I(menu(c) + kMY) = y;
    int rows = I(menu(c) + kMCount);
    if (max_rows < rows)
        rows = (rows + cols_c) / cols_c;
    const int h = (I(kFontH + static_cast<uint32_t>(fc) * 4) + I(menu(c) + kMGap)) * rows;
    if (0x1e0 < h + 0x1f + y)
        I(menu(c) + kMY) = 0x1c1 - h;
}

bool Diplomacy::menu_mouse_over(int n)
{
    // DiploMenu_IsMouseOver: the mouse over one of the menu's rows (moves the menu up to
    // stay on the screen, as the original)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (n == -1)
        return false;
    const int count = I(menu(n) + kMCount);
    if (count < 1)
        return false;
    const int max_rows = I(kMaxRows);
    const int cols = columns(count, max_rows);
    int rows = count;
    if (max_rows < rows)
        rows = (rows + cols) / cols;
    const int font = I(menu(n) + kMFont), gap = I(menu(n) + kMGap);
    const int ch = I(kFontH + static_cast<uint32_t>(font) * 4);
    const int h = (ch + gap) * rows;
    if (0x1e0 < h + 0x1f + I(menu(n) + kMY))
        I(menu(n) + kMY) = 0x1c1 - h;
    const int w = I(kFontW + static_cast<uint32_t>(font) * 4) * max_item_len(n) + I(kColumnGap);
    const int mx = I(kMouseX), my = I(kMouseY), x = I(menu(n) + kMX), y = I(menu(n) + kMY);
    bool over = false;
    for (int r = 0; r < rows; r++)
        if (x - 5 <= mx && mx < w * cols - I(kColumnGap) + 1 + x) {
            const int ry = (gap + ch) * r;
            if (ry - gap / 2 + y <= my && my < gap / 2 + ry + y + ch)
                over = true;
        }
    return over;
}

void Diplomacy::menu_draw(int n)
{
    // DiploMenu_Draw (0x4885a0): pass 1 (from the conversation, in the render) finds the
    // hovered item, draws the menu's panel and queues the menu; pass 2 (after the
    // render) draws the texts. An item whose submenu is one of the lists and empty, or
    // a disabled special, is drawn in colour 1. The rows fade in with g_DiploMenu_RowFade.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int saved_intensity = I(kIntensity);
    const int pass = I(kDrawPass);
    int hovered = -1;
    if (n != -1 && 0 < I(menu(n) + kMCount)) {
        const int max_rows = I(kMaxRows), cgap = I(kColumnGap);
        const int y0 = I(menu(n) + kMY);
        const int font = I(menu(n) + kMFont);
        const int ch = I(kFontH + static_cast<uint32_t>(font) * 4), cw = I(kFontW + static_cast<uint32_t>(font) * 4);
        const int x0 = I(menu(n) + kMX), gap = I(menu(n) + kMGap);
        const int cols = columns(I(menu(n) + kMCount), max_rows);
        if (1 < cols && (B(kStaticGuard) & 1) == 0) {
            B(kStaticGuard) |= 1;
            I(kColumnsNeverRead) = cols;
        }
        int rows = I(menu(n) + kMCount), per_col, last;
        if (max_rows < rows) {
            per_col = (rows + cols) / cols;
            last = rows - (cols - 1) * per_col;
            rows = per_col;
        } else {
            per_col = max_rows;
            last = rows;
        }
        const int h = (ch + gap) * rows;
        if (0x1e0 < h + 0x1f + y0)
            I(menu(n) + kMY) += 0x1c1 - h - y0;
        const int y = I(menu(n) + kMY);
        if (I(menu(n) + kMOpen) == 1) {
            const int len = max_item_len(n);
            const int colw = cw * len + cgap;
            const int mx = I(kMouseX), my = I(kMouseY);
            const auto greyed = [&](int k, int sub) {
                return ((10 < k && k < 0x10) || sub == 0x32 || (3 < sub && sub < 0xd) || (0x17 < sub && sub < 0x21) ||
                        sub == 3 || sub == 0x17 || sub == 0x41 || sub == 0x3e || sub == 0x3f || sub == 0x40 ||
                        sub == 0x34 || sub == 0x31) &&
                       I(menu(sub) + kMCount) < 1;
            };
            for (int col = 0; col < cols; col++) {
                const int in_col = col == cols - 1 && last != 0 ? last : rows;
                int k = col * per_col;
                const int x = col * colw + x0;
                for (int r = 0; r < in_col; r++, k++) {
                    const uint32_t fade = kRowFade + static_cast<uint32_t>(r) * 4;
                    if (fade < kRowFadeEnd)
                        I(kIntensity) = std::max(0, I(fade));
                    else
                        I(kIntensity) = 100;
                    const int sub = I(item(n, k) + kItSub);
                    const int ry = (ch + gap) * r;
                    const bool in_x = !(mx < x - 4 || (col + 1) * colw - 4 + x0 <= mx);
                    const bool in_y = !(my < ry - gap / 2 + y || gap / 2 + ry + y + ch <= my);
                    const bool chosen_away = I(menu(n) + kMSelected) == k && !menu_mouse_over(n);
                    int colour;
                    if ((in_x && in_y) || chosen_away) {
                        // hovered (or chosen, the mouse away): every menu's hovered item
                        // becomes its chosen one (the original also walks a 67th
                        // "menu" past the last, at 0x8a8420)
                        if (n != 0 || B(kHoverLocked) == 0) {
                            for (int j = 0; j <= kMenus; j++) {
                                const uint32_t hv = menu(j) + kMHover;
                                if (I(hv) != -1) {
                                    I(hv + 4) = I(hv);
                                    I(hv) = -1;
                                }
                            }
                            hovered = k;
                        }
                        if (B(kPressed) != 0 && n == 0)
                            B(kHoverLocked) = 1;
                        colour = I(menu(n) + kMHoverColour);
                        if (n == 0 && B(kHoverLocked) != 0 && I(menu(0) + kMHover) != k && menu_mouse_over(n))
                            colour = I(menu(0) + kMColour);
                    } else {
                        colour = I(menu(n) + kMColour);
                        if (n == 0 && B(kHoverLocked) != 0 && I(menu(0) + kMHover) == k)
                            colour = I(menu(0) + kMHoverColour);
                    }
                    if (greyed(k, sub))
                        colour = 1;
                    if (n == 0x32 && B(item(0x32, k) + kItDisabled) != 0)
                        colour = 1;
                    if (pass == 2) {
                        const std::string t = cstr(item(n, k) + kItText, 0x40);
                        text_.draw(t.c_str(), x, (ch + gap) * r + y, static_cast<int>(t.size()), font, 4, colour);
                    }
                    if (n == 0x32 && B(item(0x32, k) + kItDisabled) != 0)
                        hovered = -1;
                }
            }
            if (pass != 1) {
                I(kIntensity) = saved_intensity;
                return;
            }
            prims_.panel(x0 - 4, y - 4, colw * cols - cgap + 7, (ch + gap) * rows + 5, 0, 0x36, 0x5a, 100, 0, 0x5a,
                         0x82, 0x1e, false, 0.005f, 0.005f, 0, 0);
        }
    }
    if (pass != 1) {
        I(kIntensity) = saved_intensity;
        return;
    }
    I(kDrawQueue + static_cast<uint32_t>(I(kDrawQueueCount)) * 4) = n;
    I(kDrawQueueCount)++;
    I(kIntensity) = saved_intensity;
    if (n == 0 && B(kHoverLocked) != 0) {
        I(menu(0) + kMHover) = I(menu(0) + kMSelected);
        return;
    }
    if (n != -1)
        I(menu(n) + kMHover) = hovered;
}

void Diplomacy::menu_draw_submenu(int p, int s)
{
    // DiploMenu_DrawSubmenu: with the mouse over p, every menu's choice is cleared (not
    // in an exchange's stage 1, nor p's with the hover locked); s, while open (a release
    // closes it), is drawn at the row of p's hovered item, and its hovered item's
    // submenu beside it (that one, hovered, becomes g_DiploMenu_ActiveSub)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const bool over = menu_mouse_over(p);
    const uint8_t locked = B(kHoverLocked);
    const int stage = I(kExchangeStage);
    if (over)
        for (int j = 0; j <= kMenus; j++) // (to 0x8a8624: a 67th "menu" too)
            if (stage != 1 && (p != j || locked == 0))
                I(menu(j) + kMSelected) = -1;
    if (s < 0 || I(menu(s) + kMOpen) != 1)
        return;
    if (B(kReleased) != 0)
        I(menu(s) + kMOpen) = 0;
    if (I(menu(s) + kMOpen) != 1 || I(menu(p) + kMHover) == -1)
        return;
    I(menu(s) + kMY) = I(menu(p) + kMY) + I(menu(p) + kMHover) * 0x12;
    menu_draw(s);
    I(kActiveSub) = -1;
    const int hs = I(menu(s) + kMHover);
    const int next = hs == -1 ? I(item(s, -1) + kItSub) : I(item(s, hs) + kItSub);
    I(kNextSub) = next;
    if (hs != -1 && -1 < next) {
        I(menu(next) + kMHover) = -1;
        I(menu(next) + kMSelected) = -1;
        I(menu(next) + kMOpen) = 1;
        menu_draw(next);
        if (I(menu(I(kNextSub)) + kMHover) != -1)
            I(kActiveSub) = I(kNextSub);
    }
}

} // namespace ig2::ui
