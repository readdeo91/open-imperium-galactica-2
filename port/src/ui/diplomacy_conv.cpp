// The diplomacy screen's conversation: DiplomacyUI_HandleConversation (0x489d10), the
// conversation object's callback in the render. It draws the menus of what to say (pass
// 1 of DiploMenu_Draw), composes the sentences shown, sends the player's offers and
// answers (commands 0x3e, 0x3f, 0x40) and writes the empires' names under their balls.
//
// Its blocks, in the original's order:
//   A  the player speaks (menu 0, or menu 20 in an exchange's second stage)
//   B  the empire takes no calls but the one menu 44 offers
//   C  the proposal composed: menu 40 sends it or takes it back
//   D  (network) a message waiting for its answer: menu 46 takes it back
//   E  a counter-offer arrived: menu 42 accepts or rejects it
//   F  a message from the empire: the answer menus 42 / 43 / 47 (48 when it asks for an
//      invention the receiver does not know)
//   G  the restored menus (g_DiplomaticEvents_RestoreMenus_NeverSet: never set)
//   H  an answer arrived: menu 47 closes it
// then the names (0x48e374).
#include "ui/diplomacy.h"

#include "ui/diplomacy_globals.h"
#include "ui/outbox.h"
#include "ui/text.h"

#include "core/diplomacy.h"
#include "core/game.h"
#include "core/memory.h"

#include <cstdio>
#include <string>

namespace ig2::ui {

using namespace diplomacy;

void Diplomacy::hover_reset(int n, int items)
{
    // the pattern each menu with submenus repeats (0x489e80 for menu 0): outside the
    // menu (not on a press alone) its choice is cleared; a press over it clears the
    // hover and the choice of the submenus of `items`'s items (PlayClickSound: no
    // sound). For menu 20 the original goes through menu 21's items.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const bool pressed = m.at<uint8_t>(kPressed) != 0, released = m.at<uint8_t>(kReleased) != 0;
    if (released || !pressed) {
        if (!menu_mouse_over(n))
            I(menu(n) + kMSelected) = -1;
        if (!pressed)
            return;
    }
    if (!menu_mouse_over(n))
        return;
    for (int k = 0; k < I(menu(items) + kMCount); k++) {
        const int sub = I(item(items, k) + kItSub);
        if (-1 < sub) {
            I(menu(sub) + kMHover) = -1;
            I(menu(sub) + kMSelected) = -1;
        }
    }
}

void Diplomacy::unselect_outside(int n)
{
    // the pattern the one-row menus repeat: outside the menu on a release, or with no
    // press, its choice is cleared
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kReleased) && !menu_mouse_over(n))
        m.at<int32_t>(menu(n) + kMSelected) = -1;
    if (!m.at<uint8_t>(kPressed) && !menu_mouse_over(n))
        m.at<int32_t>(menu(n) + kMSelected) = -1;
}

bool Diplomacy::press_on(int n, int k)
{
    // a press over menu n with its item k hovered (PlayClickSound: no sound)
    Memory& m = game_.mem;
    return m.at<uint8_t>(kPressed) && menu_mouse_over(n) && m.at<int32_t>(menu(n) + kMHover) == k;
}

bool Diplomacy::click_item(int n, bool skip)
{
    // the mouse held over menu n's hovered item: that item is the action and its
    // submenu opens (with `skip`, not on the frame after a click elsewhere unless it is
    // a press: g_DiploConv_SkipClick)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int hover = I(menu(n) + kMHover);
    if (hover == -1 || !B(kLeftDown) || !menu_mouse_over(n))
        return false;
    if (skip) {
        if (B(kSkipClick) && !B(kPressed))
            return true;
        B(kSkipClick) = 0;
    }
    I(kAction) = hover;
    I(kActionSubmenu) = I(item(n, hover) + kItSub);
    I(menu(I(kActionSubmenu)) + kMOpen) = 1;
    return true;
}

void Diplomacy::item_line(uint32_t buf, int kind, int v, int hostage_empire, bool hostage)
{
    // an item of the message received, into buf (block F); the money goes through
    // g_DiploOffer_Text (_itoa there), the planet and the invention without a deal word
    switch (kind) {
    case 0:
        put(kOfferText, std::to_string(v), 100);
        cat(kOfferText, cstr(deal_word(6), 0x41), 100);
        put(buf, cstr(kOfferText, 100), 0x100);
        break;
    case 2:
        put(buf, cstr(planet_rec(v), 0x20), 0x100);
        break;
    case 3:
        put(buf, cstr(kItems + static_cast<uint32_t>(v) * 0x114, 0x40), 0x100);
        break;
    case 6:
        put(buf, cstr(deal_word(2), 0x41) + empire_race_name(v), 0x100);
        break;
    case 5:
        put(buf, cstr(deal_word(1), 0x41) + empire_race_name(v), 0x100);
        break;
    case 4:
        if (hostage) {
            put(buf, cstr(deal_word(3), 0x41), 0x100);
            format_hostage_name(hostage_empire, v);
            cat(buf, cstr(kHostageName, 0x100), 0x100);
        }
        break;
    case 1:
        put(buf, cstr(deal_word(12), 0x41) + empire_race_name(v), 0x100);
        break;
    }
}

void Diplomacy::handle_conversation()
{
    // DiplomacyUI_HandleConversation (0x489d10)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto sel = [&](int n) { return I(menu(n) + kMSelected); };
    const auto sel_value = [&](int n) { return I(item(n, sel(n)) + kItValue); };
    const auto sel_text = [&](int n) { return cstr(item(n, sel(n)) + kItText, 0x34); };
    const auto dw = [&](int n) { return cstr(deal_word(n), 0x41); };
    const int player = I(kPlayer);
    static const int money[6] = {10000, 20000, 50000, 100000, 200000, 400000};

    // Render_NoOp
    if (I(kCurrentEvent) != -1) {
        I(kVariant) = 0;
        I(kVariantMirror) = 0;
        if (I(kOverride2) != -1) {
            I(kVariant) = I(kOverride2);
            I(kVariantMirror) = I(kOverride2);
        }
    }
    if (B(kReleased))
        B(kHoverLocked) = 0;
    B(kOfferTextShown) = 0;
    I(kShown) = I(kNumEvents);
    B(kCounterTextShown) = 0;
    B(kOfferText2Shown) = 0;
    B(kBottomText2Shown) = 0;
    B(kAnswerTextShown) = 0;
    I(kDrawPass) = 1;
    I(kDrawQueueCount) = 0;
    B(kTextPanelShown) = 0;
    B(kWidePanelShown) = 0;
    if (!B(kOpened))
        return;

    if (!B(kClosing)) {
        build_specials_menu();
        I(menu(21) + kMCount) = 0xf;
        B(kBusy) = 0;
        const int clock = I(kClock);
        // an event open to the player's words: no message, answer or counter-offer
        // pending, and 250 clock ticks (50 while the tutorial waits) since the last
        // one sent
        const auto open_to_words = [&](int cur) {
            const uint32_t r = event_rec(cur);
            return !B(r + kEvFlag) && !B(r + kEvAwaiting) &&
                   I(r + kEvLastSent) + B(kTutorialWait) * -200 + 0xfa < clock && !B(r + kEvReplyArrived) &&
                   !B(r + kEvCounterArrived);
        };

        // ---- block A: the player speaks ----
        int cur = I(kCurrentEvent);
        if (cur != -1 && open_to_words(cur) && !B(event_rec(cur) + kEvCallsBlocked)) {
            if (I(kExchangeStage) != 0) {
                // the exchange's second stage: what the player wants in return (menu 20:
                // "I want..." with menu 21's items, "back")
                if (!B(kProposalReady) && I(kExchangeStage) == 1) {
                    I(menu(21) + kMCount) = 0xf;
                    menu_draw(0x14);
                    menu_place_submenu(0x41, 0x15);
                    hover_reset(0x14, 0x15);
                    if (I(menu(20) + kMHover) == 0 && B(kLeftDown) && menu_mouse_over(0x14)) {
                        I(kAction) = 0;
                        I(kActionSubmenu) = I(item(20, 0) + kItSub);
                        I(menu(I(kActionSubmenu)) + kMOpen) = 1;
                    }
                    if (I(kAction) == 0) {
                        menu_place_submenu(0x15, 0x14);
                        fill_offer_menus();
                        menu_place_submenu(0x15, 0x14);
                        menu_place_submenu(0x33, I(kActionSubmenu));
                        menu_place_submenu(0x3d, I(kActionSubmenu));
                        menu_place_submenu(0x34, I(kActionSubmenu));
                        menu_draw_submenu(0x14, I(kActionSubmenu));
                    }
                    if (I(menu(20) + kMHover) == 1) {
                        if (B(kPressed)) {
                            I(kActionSubmenu) = -1;
                            I(kAction) = -1;
                            I(kActiveSub) = -1;
                            B(kSkipClick) = 1;
                            I(kExchangeStage) = 0;
                        }
                    } else if (I(menu(20) + kMHover) == 0 && B(kReleased) && I(kActiveSub) != -1) {
                        I(kExchangeStage) = 0;
                        const int id = event_id(I(kCurrentEvent));
                        put(kRaceBuf, race_name(B(kRace + static_cast<uint32_t>(id))), 0x40);
                        reset_menus();
                        compose(0, kOfferText1, 1, 0, I(event_rec(I(kCurrentEvent)) + kEvVariant), -1, cstr(kRaceBuf, 0x40),
                                cstr(kLineText, 100), "", false, -1);
                        B(kExchangeDone) = 1;
                        B(kProposalReady) = 1;
                    }
                    B(kBusy) = 1;
                }
            } else if (!B(kProposalReady)) {
                // menu 0: the six actions
                menu_draw(0);
                hover_reset(0, 0);
                if (!click_item(0, true) && menu_mouse_over(0) && !B(kReleased))
                    I(kAction) = -1;
                const int as = I(kActionSubmenu);
                const auto leaf_hovered = [&] {
                    const int h = I(menu(I(kActionSubmenu)) + kMHover);
                    return h != -1 && I(item(I(kActionSubmenu), h) + kItSub) == -1;
                };
                switch (I(kAction)) {
                case 0: // a treaty
                    setup_partner_menus();
                    menu_place_submenu(0x3f, as);
                    menu_draw_submenu(0, I(kActionSubmenu));
                    if (leaf_hovered())
                        I(kActiveSub) = 0;
                    break;
                case 1: // a request
                    setup_partner_menus();
                    menu_place_submenu(0x40, as);
                    menu_place_submenu(0x31, 0x13);
                    menu_draw_submenu(0, I(kActionSubmenu));
                    if (leaf_hovered())
                        I(kActiveSub) = 0;
                    break;
                case 2: // an exchange
                    setup_partner_menus();
                    menu_draw_submenu(0, as);
                    I(kSavedActiveSub) = I(kActiveSub);
                    menu_place_submenu(0x3e, I(kActionSubmenu));
                    menu_place_submenu(0x41, I(kActionSubmenu));
                    menu_place_submenu(0x33, I(kActionSubmenu));
                    menu_place_submenu(0x3c, I(kActionSubmenu));
                    menu_place_submenu(0x34, I(kActionSubmenu));
                    break;
                case 3: // a demand
                    fill_offer_menus();
                    menu_place_submenu(0x15, 0);
                    menu_place_submenu(0x33, as);
                    menu_place_submenu(0x3d, as);
                    menu_place_submenu(0x34, as);
                    menu_draw_submenu(0, as);
                    break;
                case 4: // a gift
                    setup_partner_menus();
                    menu_draw_submenu(0, as);
                    menu_place_submenu(0x3e, I(kActionSubmenu));
                    menu_place_submenu(0x3c, I(kActionSubmenu));
                    menu_place_submenu(0x34, I(kActionSubmenu));
                    break;
                case 5: // the special negotiations
                    setup_partner_menus();
                    menu_draw_submenu(0, as);
                    if (-1 < I(menu(I(kActionSubmenu)) + kMHover))
                        I(kActiveSub) = I(menu(I(kActionSubmenu)) + kMHover);
                    break;
                }
                if (B(kReleased) && I(kActiveSub) != -1) {
                    // the choice made: the proposal's sentence
                    const int id = event_id(I(kCurrentEvent));
                    put(kRaceBuf, race_name(B(kRace + static_cast<uint32_t>(id))), 0x40);
                    const int h0 = I(menu(0) + kMHover);
                    I(kVariant) = h0 == 0 || h0 == 1 ? relationship(player, id, 2, 0, false)
                                                     : relationship(player, id, 2, 3, false);
                    I(event_rec(I(kCurrentEvent)) + kEvVariant) = I(kVariant);
                    const std::string race = cstr(kRaceBuf, 0x40);
                    const int variant = I(kVariant);
                    bool ready = true;
                    switch (h0) {
                    case 0: {
                        const int k = sel_value(0x29);
                        if (k == 7) {
                            put(kLineText, race_name(sel_value(I(kActiveSub))), 100);
                            compose(0, kOfferText1, 0, 7, variant, -1, race, cstr(kLineText, 100), "", false, -1);
                        } else if (0 <= k && k <= 8) {
                            compose(0, kOfferText1, 0, k, variant, -1, race, "", "", false, -1);
                        }
                        break;
                    }
                    case 1: {
                        const int k = sel_value(0x13);
                        if (k == 6) {
                            put(kLineText, race_name(B(kRace + static_cast<uint32_t>(sel_value(0x31)))), 100);
                            compose(0, kOfferText1, 6, 6, variant, -1, race, cstr(kLineText, 100), "", false, -1);
                        } else if (k == 8) {
                            char b[16];
                            std::snprintf(b, sizeof b, "%d.", I(kEmperorAge + static_cast<uint32_t>(id) * 4));
                            put(kAgeBuf, b, 0x10);
                            compose(0, kOfferText1, 6, 8, variant, -1, race, cstr(kAgeBuf, 0x10), "", false, -1);
                        } else if ((0 <= k && k <= 4) || k == 9) {
                            compose(0, kOfferText1, 6, k, variant, -1, race, "", "", false, -1);
                        }
                        break;
                    }
                    case 2: {
                        // the exchange's first stage done: menu 20's first item says what
                        // is given ("I give ... for:")
                        const uint32_t t0 = item(20, 0) + kItText;
                        put(t0, game_.text.get(6, 10, 8) + " ", 0x34);
                        const int a = I(kActiveSub);
                        const int v1 = I(item(1, sel(1)) + kItValue);
                        std::string part;
                        if (a == 2) {
                            set_money_from_menu();
                            part = cstr(kOfferText, 100);
                        } else if (a == 0x3e || a == 0x41) {
                            if (v1 == 100) {
                                put(kBuf8a9794, dw(1) + sel_text(a == 0x41 ? 0x41 : 0x3e), 0x100);
                                part = cstr(kBuf8a9794, 0x100);
                            }
                        } else if (a == 0x34) {
                            if (v1 == 200) {
                                put(kBuf8a9794, dw(2) + dw(10), 0x100);
                                part = cstr(kBuf8a9794, 0x100);
                            }
                        } else if (a == 3) {
                            // the original's bug: the hostage's line is built, but what is
                            // added is the hostage's life text (0x8a9f70, left as it was
                            // for no hostage)
                            put(kBuf8a9794, dw(3) + sel_text(3), 0x100);
                            const int kind = I(kHostageKind + static_cast<uint32_t>(id) * 4);
                            if (1 <= kind && kind <= 5)
                                put(kBuf8a9f70, cstr(kHostageLifeTexts + static_cast<uint32_t>(kind - 1) * 0x23, 0x23), 0x64);
                            part = cstr(kBuf8a9f70, 0x64);
                        } else if (a == 4) {
                            put(kBuf8a9794, dw(4) + sel_text(4), 0x100);
                            part = cstr(kBuf8a9794, 0x100);
                        } else if (a == 0x3c) {
                            put(kBuf8a9794, dw(12) + sel_text(0x3c), 0x100);
                            part = cstr(kBuf8a9794, 0x100);
                        } else if (5 <= a && a <= 0x10) {
                            put(kBuf8a9794, dw(5) + sel_text(a), 0x100);
                            part = cstr(kBuf8a9794, 0x100);
                        }
                        cat(t0, part, 0x34);
                        cat(t0, " " + game_.text.get(6, 10, 7), 0x34);
                        menu_place_submenu(0x15, 0x14);
                        I(kExchangeStage) = 1;
                        I(menu(21) + kMOpen) = 0;
                        B(kBusy) = 1;
                        ready = false;
                        break;
                    }
                    case 3:
                        reset_menus();
                        compose(0, kOfferText1, 2, 0, variant, -1, race, cstr(kLineText, 100), "", false, -1);
                        break;
                    case 4: {
                        put(kLineText, "", 100);
                        const int a = I(kActiveSub);
                        const int v1 = I(item(1, sel(1)) + kItValue);
                        if (a == 2) {
                            set_money_from_menu();
                            cat(kLineText, cstr(kOfferText, 100), 100);
                        } else if (a == 0x41 || a == 0x3e) {
                            if (v1 == 100)
                                put(kLineText, dw(1) + sel_text(a), 100);
                        } else if (a == 0x34) {
                            if (v1 == 200)
                                put(kLineText, dw(2) + dw(10), 100);
                        } else if (a == 3) {
                            put(kLineText, dw(3) + sel_text(3), 100);
                        } else if (a == 4) {
                            put(kLineText, dw(4) + sel_text(4), 100);
                        } else if (a == 0x3c) {
                            put(kLineText, dw(12) + sel_text(0x3c), 100);
                        } else if (5 <= a && a <= 0x10) {
                            put(kLineText, dw(5) + sel_text(a), 100);
                        }
                        compose(0, kOfferText1, 3, 0, variant, -1, race, cstr(kLineText, 100), "", false, -1);
                        break;
                    }
                    case 5: {
                        B(kProposalReady) = 1;
                        const int k = I(item(50, I(kActiveSub)) + kItValue);
                        std::string l1, l2;
                        if (0 <= k && k < static_cast<int>(game_.diplo_specials.size())) {
                            l1 = game_.diplo_specials[static_cast<std::size_t>(k)].text38;
                            l2 = game_.diplo_specials[static_cast<std::size_t>(k)].text3c;
                        }
                        put(kOfferText1, l1, 100);
                        put(kOfferText1 + 100, l2, 100);
                        I(text_count(kOfferText1)) = 2;
                        B(kBusy) = 1;
                        ready = false;
                        break;
                    }
                    default:
                        B(kBusy) = 1;
                        ready = false;
                    }
                    if (ready) {
                        B(kProposalReady) = 1;
                        B(kBusy) = 1;
                    }
                }
            }
        }

        // ---- block B: the empire takes no calls but menu 44's ----
        cur = I(kCurrentEvent);
        if (cur != -1 && open_to_words(cur) && B(event_rec(cur) + kEvCallsBlocked) && I(kExchangeStage) == 0 &&
            !B(kProposalReady)) {
            menu_draw(0x2c);
            hover_reset(0x2c, 0x2c);
            click_item(0x2c, true);
            if (I(kAction) == 0) {
                menu_draw_submenu(0x2c, I(kActionSubmenu));
                if (I(menu(I(kActionSubmenu)) + kMHover) != -1)
                    I(kActiveSub) = 0;
            }
            if (B(kReleased) && I(kActiveSub) != -1 && I(menu(0x2c) + kMHover) == 0) {
                // (g_DiplomacyUI_CircleObj + 8 and the variant as they were)
                const std::string race = cstr(kRaceBuf, 0x40);
                const int k = sel_value(0x29);
                if (k == 7) {
                    put(kLineText, race_name(sel_value(I(kActiveSub))), 100);
                    compose(0, kOfferText1, 0, 7, I(kVariant), -1, race, cstr(kLineText, 100), "", false, -1);
                } else if (0 <= k && k <= 6) {
                    compose(0, kOfferText1, 0, k, I(kVariant), -1, race, "", "", false, -1);
                }
                B(kProposalReady) = 1;
                B(kBusy) = 1;
            }
        }

        // ---- block C: the proposal composed, menu 40 sends it or takes it back ----
        // (with no event chosen the original reads the slot before the first)
        cur = I(kCurrentEvent);
        if (B(kProposalReady) && !B(event_rec(cur) + kEvFlag) && !B(event_rec(cur) + kEvReplyArrived) && !B(kBusy)) {
            B(kWidePanelShown) = 1;
            B(kOfferTextShown) = 1;
            menu_draw(0x28);
            unselect_outside(0x28);
            if (press_on(0x28, 0) && I(kAction) != -1) {
                const uint32_t r = event_rec(cur);
                B(kProposalReady) = 0;
                B(r + kEvSent) = 1;
                B(r + kEvAwaiting) = 1;
                I(r + kEvLastSent) = clock;
                if (B(kExchangeDone))
                    I(kAction) = 2;
                const int id = event_id(cur);
                const int variant = I(r + kEvVariant);
                int32_t& kind = I(kTmpKind);
                int32_t& value = I(kTmpValue);
                const auto money_of = [&](int n) {
                    const int s = sel(n);
                    if (0 <= s && s < 6)
                        I(kOfferMoney) = money[s];
                    return I(kOfferMoney);
                };
                const int v1 = I(item(1, sel(1)) + kItValue);
                switch (I(kAction)) {
                case 0: { // a treaty
                    I(kTmp834468) = sel_value(0x29);
                    const int t = I(kTmp834468);
                    send_offer(player, id, 1, 0, t, t == 7 ? sel_value(0x3f) : -1, -1, -1, -1, variant);
                    break;
                }
                case 1: // a request
                    kind = sel_value(0x13);
                    I(kTmp834468) = kind;
                    if (kind == 8)
                        B(kBirthdaySent + static_cast<uint32_t>(id)) = 1;
                    value = -1;
                    if (kind == 6)
                        value = sel_value(0x31);
                    send_offer(player, id, 1, 6, kind, value, -1, -1, -1, variant);
                    break;
                case 2: { // an exchange: what is given (saved at the first stage), what is asked
                    const int a = I(kSavedActiveSub);
                    if (a == 2) {
                        kind = 0;
                        value = money_of(2);
                    } else if (a == 4) {
                        kind = 2;
                        value = sel_value(4);
                    } else {
                        if (4 < a && a < 0x11) {
                            kind = 3;
                            value = sel_value(a);
                        }
                        if (a == 0x41) {
                            if (v1 == 100) {
                                kind = 5;
                                value = sel_value(0x41);
                            }
                        } else if (a == 0x3e) {
                            if (v1 == 100) {
                                kind = 5;
                                value = sel_value(0x3e);
                            }
                        } else if (a == 0x34) {
                            if (v1 == 200) {
                                kind = 6;
                                value = player;
                            }
                        } else if (a == 3) {
                            kind = 4;
                            value = sel_value(3);
                        } else if (a == 0x3c) {
                            kind = 1;
                            value = sel_value(0x3c);
                        }
                    }
                    set_from_menu();
                    send_offer(player, id, 0, 1, kind, value, I(kOfferKind), I(kOfferValue), -1, variant);
                    break;
                }
                case 3: { // a demand
                    const int a = I(kActiveSub);
                    if (a == 0x16) {
                        kind = 0;
                        money_of(0x16);
                        cat(kOfferText, dw(6), 100);
                        value = I(kOfferMoney);
                    } else if (a == 0x18) {
                        kind = 2;
                        value = sel_value(0x18);
                    } else {
                        if (0x18 < a && a < 0x25) {
                            kind = 3;
                            value = sel_value(a);
                        }
                        if (a == 0x33) {
                            kind = 5;
                            value = sel_value(0x33);
                        } else if (a == 0x34) {
                            kind = 6;
                            value = sel_value(0x34);
                        } else if (a == 0x17) {
                            kind = 4;
                            value = sel_value(0x17);
                        } else if (a == 0x3d) {
                            kind = 1;
                            value = sel_value(0x3d);
                        }
                    }
                    I(kOfferKind) = -1;
                    I(kOfferValue) = -1;
                    send_offer(player, id, 0, 2, kind, value, -1, -1, -1, variant);
                    break;
                }
                case 4: { // a gift
                    const int a = I(kActiveSub);
                    if (a == 2) {
                        set_money_from_menu();
                        kind = 0;
                        value = I(kOfferMoney);
                    }
                    if (a == 4) {
                        kind = 2;
                        value = sel_value(4);
                    } else {
                        if (4 < a && a < 0x11) {
                            kind = 3;
                            value = sel_value(a);
                        }
                        if (a == 0x41) {
                            if (v1 == 100) {
                                kind = 5;
                                value = sel_value(0x41);
                            }
                        } else if (a == 0x3e) {
                            if (v1 == 100) {
                                kind = 5;
                                value = sel_value(0x3e);
                            }
                        } else if (a == 0x34) {
                            if (v1 == 200) {
                                kind = 6;
                                value = sel_value(0x34);
                            }
                        } else if (a == 3) {
                            kind = 4;
                            value = sel_value(3);
                        } else if (a == 0x3c) {
                            kind = 1;
                            value = sel_value(0x3c);
                        }
                    }
                    send_offer(player, id, 0, 3, kind, value, I(kOfferKind), I(kOfferValue), -1, variant);
                    break;
                }
                case 5: // a special negotiation (GameLog "Predata1=   %d": no log)
                    kind = sel_value(I(kActionSubmenu));
                    value = 0;
                    I(kOfferKind) = 0;
                    I(kOfferValue) = 0;
                    send_offer(player, id, 0, 4, kind, 0, 0, 0, -1, variant);
                    break;
                }
                B(kSkipClick) = 1;
                I(kActionSubmenu) = -1;
                I(kAction) = -1;
                B(kProposalReady) = 0;
            }
            if (press_on(0x28, 1)) { // taken back
                B(kProposalReady) = 0;
                I(kActionSubmenu) = -1;
                I(kAction) = -1;
                I(kActiveSub) = -1;
                B(kSkipClick) = 1;
            }
            B(kBusy) = 1;
        }

        const auto closed = [&] { // the menus closed after an answer
            I(kActionSubmenu) = -1;
            I(kAction) = -1;
            I(kActiveSub) = -1;
            B(kSkipClick) = 1;
        };

        // ---- block D: (network) the message sent taken back ----
        cur = I(kCurrentEvent);
        if (cur != -1) {
            const uint32_t r = event_rec(cur);
            if (B(r + kEvAwaiting) && !B(r + kEvFlag) && !B(r + kEvReplyArrived) && B(kNetwork) &&
                !B(r + kEvCounterArrived)) {
                menu_draw(0x2e);
                unselect_outside(0x2e);
                if (!B(kSkipClick) || B(kReleased)) {
                    B(kSkipClick) = 0;
                    if (press_on(0x2e, 0)) {
                        // GameLog "Cancel Last Message sent to   %d": no log
                        sync_multiplayer_state(game_, 0x40, player, {event_id(cur)});
                        B(kExchangeDone) = 0;
                        closed();
                        B(r + kEvAwaiting) = 0;
                        B(r + kEvSent) = 0;
                    }
                }
            }
        }

        // ---- block E: a counter-offer ----
        cur = I(kCurrentEvent);
        if (cur != -1) {
            const uint32_t r = event_rec(cur);
            if (B(r + kEvCounterArrived) && !B(r + kEvFlag) && !B(r + kEvReplyArrived) && !B(kBusy)) {
                menu_draw(0x2a);
                unselect_outside(0x2a);
                const int id = event_id(cur);
                format_event_items(id, I(r + kEvCCategory), I(r + kEvCKind1), I(r + kEvCValue1), I(r + kEvCKind2),
                                   I(r + kEvCValue2));
                compose(3, kCounterText, 0, 0, -1, -1, race_name(id), cstr(kItemText1, 100), cstr(kItemText2, 100), false,
                        -1);
                B(kCounterTextShown) = 1;
                B(kTextPanelShown) = 1;
                for (int k = 0; k < 2; k++)
                    if (press_on(0x2a, k)) { // accepted (0) or rejected (1)
                        const int rel = relationship(id, player, 3, I(r + kEvCCategory), k == 0);
                        send_reply(player, id, 0, k == 0, 1, I(r + kEvCCategory), I(r + kEvCKind1), I(r + kEvCValue1),
                                   I(r + kEvCKind2), I(r + kEvCValue2), I(r + kEvCParam5), rel);
                        closed();
                        B(r + kEvCounterArrived) = 0;
                    }
            }
        }

        // ---- block F: a message from the empire ----
        cur = I(kCurrentEvent);
        uint32_t r = event_rec(cur);
        if (B(r + kEvFlag) && !B(r + kEvReplyArrived) && !B(r + kEvRestoreMenus)) {
            B(kProposalReady) = 0;
            int& answer_menu = I(kOtherStrengthMenu);
            answer_menu = 0x2a;
            put(kBuf8a9994, "", 0x100);
            const int k1 = I(r + kEvMsgKind1), v1 = I(r + kEvMsgValue1);
            const int k2 = I(r + kEvMsgKind2), v2 = I(r + kEvMsgValue2);
            const int variant = I(r + kEvMsgVariant), last = I(r + kEvMsgLast);
            const std::string me = race_name(player);
            const auto buf1 = [&] { return cstr(kBuf8a9994, 0x100); };
            char b[0x40];
            switch (I(r + kEvMsgCategory)) {
            case 0: // a treaty offered
                if (k1 == 2 || k1 == 4 || k1 == 6)
                    answer_menu = 0x2f;
                if (k1 == 7) {
                    std::snprintf(b, sizeof b, "%s", race_name(v1).c_str());
                    put(kBuf8a9994, b, 0x100);
                }
                compose(1, kOfferText2, 0, k1, variant, -1, me, buf1(), "", false, last);
                break;
            case 1: // an exchange offered
                answer_menu = 0x2b;
                item_line(kBuf8a9994, k1, v1, I(r + kEvMsgTo), true);
                item_line(kBuf8a9a98, k2, v2, I(r + kEvMsgFrom), true);
                compose(1, kOfferText2, 1, 0, variant, -1, me, buf1(), cstr(kBuf8a9a98, 0x100), false, last);
                break;
            case 2: // a demand
                item_line(kBuf8a9994, k1, v1, I(r + kEvMsgTo), true);
                compose(1, kOfferText2, 2, 0, variant, -1, me, buf1(), "", false, last);
                break;
            case 3: // a gift
                item_line(kBuf8a9994, k1, v1, 0, false);
                compose(1, kOfferText2, 3, 0, variant, -1, me, buf1(), "", false, last);
                break;
            case 6: // a request
                if (k1 == 0 || k1 == 1 || k1 == 2 || k1 == 3 || k1 == 4 || k1 == 6 || k1 == 8 || k1 == 9)
                    answer_menu = 0x2f;
                if (k1 == 8) {
                    std::snprintf(b, sizeof b, "%d.", I(kEmperorAge + static_cast<uint32_t>(player) * 4));
                    put(kBuf8a9994, b, 0x100);
                } else if (k1 == 6) {
                    std::snprintf(b, sizeof b, "%s", empire_race_name(v1).c_str());
                    put(kBuf8a9994, b, 0x100);
                }
                compose(1, kOfferText2, 6, k1, variant, -1, me, buf1(), "", false, last);
                break;
            default:
                break;
            }
            B(kOfferText2Shown) = 1;
            B(kTextPanelShown) = 1;
            const int id = event_id(cur);
            const int msg_cat = I(r + kEvMsgCategory);
            const auto reply = [&](int accepted, int rel) {
                send_reply(player, id, 0, accepted, 0, msg_cat, k1, v1, k2, v2, I(r + kEvMsgParam5), rel);
            };
            if (!asked_tech_is_finished()) {
                // the invention asked for is not known yet: only "OK" (menu 48)
                menu_draw(0x30);
                unselect_outside(0x30);
                if (press_on(0x30, 0)) {
                    B(kSkipClick) = 1;
                    B(r + kEvFlag) = 0;
                    B(kExchangeDone) = 0;
                    reply(0, relationship(id, player, 3, msg_cat, false));
                }
            } else {
                const int am = answer_menu;
                menu_draw(am);
                hover_reset(am, am);
                click_item(am, false);
                if (I(kAction) == 2) {
                    menu_place_submenu(0x15, am);
                    fill_offer_menus();
                    menu_place_submenu(0x31, I(kActionSubmenu));
                    menu_place_submenu(0x33, I(kActionSubmenu));
                    menu_place_submenu(0x34, I(kActionSubmenu));
                    menu_place_submenu(0x3d, I(kActionSubmenu));
                    menu_draw_submenu(am, I(kActionSubmenu));
                }
                for (int k = 0; k < 2; k++)
                    if (I(menu(am) + kMHover) == k && B(kPressed) && menu_mouse_over(am)) { // accepted / rejected
                        closed();
                        B(r + kEvFlag) = 0;
                        B(kExchangeDone) = 0;
                        reply(k == 0, relationship(id, player, 3, msg_cat, k == 0));
                    }
            }
        }

        // ---- block G: the restored menus (never: the flag is never set) ----
        cur = I(kCurrentEvent);
        r = event_rec(cur);
        if (B(r + kEvRestoreMenus) && !B(kBusy)) {
            I(menu(21) + kMSelected) = I(r + kEvSavedMenu21Item);
            I(kActiveSub) = I(r + kEvSavedActiveSub);
            reset_menus();
            set_from_menu();
            B(kBottomText2Shown) = 1;
            B(kWidePanelShown) = 1;
            put(kBottomText2, dw(8) + cstr(kLineText, 100) + "...", 100);
            put(kBottomText2 + 100, dw(9), 100);
            I(text_count(kBottomText2)) = 2;
            menu_draw(0x28);
            unselect_outside(0x28);
            if (press_on(0x28, 0)) {
                closed();
                B(kExchangeDone) = 0;
                B(r + kEvFlag) = 0;
                I(r + kEvMsgValue1) = I(r + kEvMsgValue2);
                I(r + kEvMsgKind1) = I(r + kEvMsgKind2);
                // (the arguments after the kind not decoded: the offer's, as the menus set it)
                send_reply(player, event_id(cur), 1, 1, 0, I(r + kEvMsgCategory), I(r + kEvMsgKind2),
                           I(r + kEvMsgValue2), I(kOfferKind), I(kOfferValue), I(r + kEvMsgParam5), 0);
                B(r + kEvRestoreMenus) = 0;
            }
            if (press_on(0x28, 1)) {
                closed();
                B(r + kEvRestoreMenus) = 0;
            }
            B(kBusy) = 1;
        }

        // ---- block H: an answer arrived ----
        cur = I(kCurrentEvent);
        r = event_rec(cur);
        if (B(r + kEvReplyArrived)) {
            put(kRaceBuf, race_name(B(kRace + static_cast<uint32_t>(player))), 0x40);
            const int rcat = I(r + kEvRCategory);
            if (rcat == 4) {
                // a special negotiation's answer: its lines
                const int k = I(r + kEvRKind1), v = I(r + kEvRValue1);
                std::string l1, l2;
                if (0 <= k && k < static_cast<int>(game_.diplo_specials.size())) {
                    const auto& sp = game_.diplo_specials[static_cast<std::size_t>(k)];
                    if (0 <= v && v < static_cast<int>(sp.lines1.size())) {
                        l1 = sp.lines1[static_cast<std::size_t>(v)];
                        l2 = sp.lines2[static_cast<std::size_t>(v)];
                    }
                }
                put(kAnswerText, l1, 100);
                put(kAnswerText + 100, l2, 100);
                I(text_count(kAnswerText)) = 2;
            } else {
                const int b = rcat == 2 || rcat == 1 || rcat == 3 ? 0 : I(r + kEvRKind1);
                format_event_items(event_id(cur), rcat, I(r + kEvRKind1), I(r + kEvRValue1), I(r + kEvRKind2),
                                   I(r + kEvRValue2));
                compose(2, kAnswerText, rcat, b, B(r + kEvRAccepted), I(r + kEvRVariant), race_name(player),
                        cstr(kItemText1, 100), cstr(kItemText2, 100), true, I(r + kEvRRand));
            }
            B(kAnswerTextShown) = 1;
            B(kTextPanelShown) = 1;
            menu_draw(0x2f);
            unselect_outside(0x2f);
            if (press_on(0x2f, 0)) {
                B(kExchangeDone) = 0;
                closed();
                B(r + kEvReplyArrived) = 0;
            }
        }
    }

    // ---- the names under the balls (0x48e374) ----
    if (B(kOpened) && !B(kClosing))
        for (int i = 0; i < 6; i++) {
            if (I(kShown) <= i)
                continue;
            int32_t& intensity = I(kIntensity);
            if (i < 10) {
                intensity = I(kRowFade + static_cast<uint32_t>(i) * 4);
                if (intensity < 0)
                    intensity = 0;
            } else {
                intensity = 100;
            }
            const float y = F(kEventPosY + static_cast<uint32_t>(i) * 0x10);
            text_.draw(empire_race_name(event_id(i)).c_str(), I(kEventNameX + static_cast<uint32_t>(i) * 4),
                       ftol(static_cast<double>(y) + 275.0), 0x14, I(kEventNameFont), 7, I(kEventNameFont + 8));
            intensity = 100;
        }
}

} // namespace ig2::ui
