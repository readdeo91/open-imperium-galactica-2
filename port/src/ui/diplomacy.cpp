// The diplomacy screen: entering and leaving, the tick, the texts (the strings, the
// hostages' names, the deal's items, the composed sentences), the deal's line and
// values, and the messages sent. The menus are diplomacy_menus.cpp, the conversation
// diplomacy_conv.cpp, the scene and the drawing diplomacy_draw.cpp.
#include "ui/diplomacy.h"

#include "ui/assets.h"
#include "ui/diplomacy_globals.h"
#include "ui/outbox.h"
#include "ui/scene.h"
#include "ui/uiprim.h"

#include "core/diplomacy.h"
#include "core/game.h"
#include "core/memory.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <string>

namespace ig2::ui {

using namespace diplomacy;

namespace {

std::string fmt03(int v) // sprintf("%03d")
{
    char b[16];
    std::snprintf(b, sizeof b, "%03d", v);
    return b;
}

} // namespace

// ---- the helpers ----

std::string Diplomacy::race_name(int r) { return game_.text.get(0x11, 1, r + 5); }        // g_RaceName[r]
std::string Diplomacy::empire_race_name(int e) { return game_.text.get(0x11, 1, e + 0x21); } // g_Empire_RaceNames_Array[e]
std::string Diplomacy::cstr(uint32_t addr, std::size_t max) { return mem_cstr(game_.mem, addr, max); }

void Diplomacy::put(uint32_t addr, const std::string& s, std::size_t max)
{
    // strcpy (the port stops at the buffer's size)
    const std::size_t n = std::min(s.size(), max - 1);
    uint8_t* p = game_.mem.ptr(addr, static_cast<uint32_t>(n + 1));
    std::memcpy(p, s.data(), n);
    p[n] = 0;
}

void Diplomacy::cat(uint32_t addr, const std::string& s, std::size_t max) { put(addr, cstr(addr, max) + s, max); }

int Diplomacy::event_id(int ev)
{
    // g_DiplomaticEvents_ID_Array[ev], or -1 for no event (as the original tests it)
    return ev == -1 ? -1 : game_.mem.at<int32_t>(event_rec(ev));
}

int Diplomacy::relationship(int e1, int e2, int mode, int request, bool forced)
{
    // GetDiplomaticRelationship (0x47d9c0): the core's
    return diplomacy_relationship(game_, e1, e2, mode, request, forced);
}

// ---- the texts ----

void Diplomacy::load_text_strings()
{
    // Diplomacy_LoadTextStrings (at the game's start in the original: LoadGameTextFiles)
    for (int i = 1; i <= 5; i++) {
        put(kHostageFormats + static_cast<uint32_t>(i - 1) * 0x23, game_.text.get(6, 2, i), 0x23);
        put(kHostageLifeTexts + static_cast<uint32_t>(i - 1) * 0x23, game_.text.get(6, 3, i), 0x23);
    }
    for (int i = 1; i <= 13; i++)
        put(deal_word(i), game_.text.get(6, 4, i), 0x41);
    for (int i = 1; i <= 6; i++) {
        put(kStatusNames + static_cast<uint32_t>(i - 1) * 0x19, game_.text.get(6, 5, i), 0x19);
        put(kActionNames + static_cast<uint32_t>(i - 1) * 0x14, game_.text.get(6, 6, i), 0x14);
    }
    // g_InventionGroupNames (0xa11d76, 12 of 0x1e): LoadInventionGroupNames (0x4f7610),
    // the next call of LoadGameTextFiles, from text 4/3 lines 1..12; the menus' rows 3..14
    for (int i = 1; i <= 12; i++)
        put(kInventionGroupNames + static_cast<uint32_t>(i - 1) * 0x1e, game_.text.get(4, 3, i), 0x1e);
}

void Diplomacy::format_hostage_name(int e, int kind)
{
    // Diplomacy_FormatHostageName (e, kind) into g_Diplo_HostageName: the format of the
    // kind with the race's name (g_RaceName indexed by the empire, as in the original);
    // the cat (4) and the parrot (5) have their names first
    Memory& m = game_.mem;
    char buf[0x200];
    const std::string f = cstr(kHostageFormats + static_cast<uint32_t>(kind - 1) * 0x23, 0x23);
    std::snprintf(buf, sizeof buf, f.c_str(), race_name(e).c_str());
    if (kind == 4 || kind == 5) {
        const uint32_t names = kind == 4 ? kCatNames : kParrotNames;
        put(kHostageName, cstr(m.at<uint32_t>(names + static_cast<uint32_t>(e) * 4), 0x40) + buf, 0x100);
    } else if (1 <= kind && kind <= 3) {
        put(kHostageName, buf, 0x100);
    }
}

void Diplomacy::format_event_items(int e, int cat_, int k1, int v1, int k2, int v2)
{
    // Diplomacy_FormatEventItems: the deal's two items (g_Diplo_EventItemText1 / 2) for
    // the sentences
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(kPlayer);
    put(kItemText1, "", 100);
    put(kItemText2, "", 100);
    if ((cat_ == 0 && k1 == 7) || (cat_ == 6 && k1 == 6))
        put(kItemText1, race_name(v1), 100);
    const auto item_text = [&](int k, int v, int hostage_empire) -> std::string {
        switch (k) {
        case 0:
            return std::to_string(v) + cstr(deal_word(6), 0x41);
        case 1:
            return cstr(deal_word(12), 0x41) + race_name(v);
        case 2:
            return cstr(deal_word(4), 0x41) + cstr(planet_rec(v), 0x20);
        case 3:
            return cstr(deal_word(5), 0x41) + cstr(kItems + static_cast<uint32_t>(v) * 0x114, 0x40);
        case 4:
            format_hostage_name(hostage_empire, v);
            return cstr(deal_word(3), 0x41) + cstr(kHostageName, 0x100);
        case 5:
            return cstr(deal_word(1), 0x41) + race_name(v);
        case 6:
            return cstr(deal_word(2), 0x41) + race_name(v);
        }
        return {};
    };
    if (cat_ == 1 || cat_ == 2 || cat_ == 3) {
        const std::string t = item_text(k1, v1, player);
        if (0 <= k1 && k1 <= 6)
            put(kItemText1, t, 100);
    }
    if (cat_ == 1) {
        const std::string t = item_text(k2, v2, e);
        if (0 <= k2 && k2 <= 6)
            put(kItemText2, t, 100);
    }
    if (cat_ == 3 && k1 == 4) {
        format_hostage_name(e, v1);
        put(kItemText1, cstr(deal_word(3), 0x41) + cstr(kHostageName, 0x100), 100);
    }
}

void Diplomacy::compose(int file, uint32_t out, int a, int b, int c, int d, const std::string& p7, const std::string& p8,
                        const std::string& p9, bool p10, int p11)
{
    // DiploText_Compose (0x484640): a sentence of the text file chosen by its key
    // "#aaa/bbb[/ccc][/ddd]" (one of the key's entries at random, or by p11 / 10001),
    // its "- " lines joined, #1# #2# #3# put in, wrapped into 5 lines of 100 bytes
    // under 70 columns, the line count at +500
    Memory& m = game_.mem;
    m.at<uint8_t>(kTextLookupFlag) = 1;
    char* o = reinterpret_cast<char*>(m.ptr(out, 504));
    std::memset(o, 0, 500);
    // the fourth file (diplomac\viszontv.eng) is never loaded: the original reads a null
    // buffer there; the port takes it as empty (the "radio" sentences)
    static const std::vector<uint8_t> none(0x32, 0);
    const std::vector<uint8_t>& f = 0 <= file && file < 3 ? files_[file] : none;
    const int size = 0 <= file && file < 3 ? m.at<int32_t>(kTextSizes + static_cast<uint32_t>(file) * 4) : 0;
    const char* buf = reinterpret_cast<const char*>(f.data());
    const auto at = [&](int i) -> char { return 0 <= i && i < static_cast<int>(f.size()) ? buf[i] : '\0'; };
    const auto match = [&](int i, const std::string& key) {
        for (std::size_t k = 0; k < key.size(); k++)
            if (at(i + static_cast<int>(k)) != key[k])
                return false;
        return true;
    };
    const std::string sa = fmt03(a), sb = fmt03(b), sc = fmt03(c), sd = fmt03(d);
    std::string key = "#" + sa + "/" + sb;
    if (c != -1)
        key += "/" + sc.substr(0, 3);
    if (d != -1)
        key += "/" + sd.substr(0, 3);
    // count the entries
    int pos = 0, count = 0;
    for (;;) {
        while (!match(pos, key) && pos < size)
            pos++;
        if (!match(pos, key))
            break;
        count++;
        pos++;
    }
    if (count == 0) {
        if (p10) {
            if (15 < key.size())
                key[15] = '2'; // the fourth number's last digit made a 2
            pos = 0;
            while (!match(pos, key) && pos < size)
                pos++;
        }
        if (pos == size) {
            if (p10) {
                key = "A" + sc + "/" + sd;
                pos = 0;
                while (!match(pos, key) && pos < size)
                    pos++;
            }
            if (size - 1 <= pos) {
                // a storm or a sabotage: no sentence
                const bool radio = (game_.crt.rand() & 1) == 0;
                put(out, cstr(radio ? kRadioText1 : kSabotageText1), 100);
                put(out + 100, cstr(radio ? kRadioText2 : kSabotageText2), 100);
                put(out + 200, cstr(radio ? kRadioText3 : kSabotageText3), 100);
                m.at<int32_t>(text_count(out)) = 3;
                return;
            }
        }
    } else {
        pos = 0;
        int pick = count < 1 ? 0 : game_.crt.rand() % count;
        if (p11 != -1)
            pick = ftol(static_cast<float>(count) * static_cast<float>(p11) / 10001.0f);
        int seen = -1;
        if (pick != -1)
            do {
                while (!match(pos, key) && pos < size)
                    pos++;
                if (!match(pos, key))
                    break; // (the original walks on forever)
                seen++;
                pos++;
            } while (seen != pick);
    }
    // to the sentence's first "- " line
    while (at(pos) != '-' && pos < size)
        pos++;
    m.at<int32_t>(text_count(out)) = 0;
    std::string joined;
    while (at(pos) == '-') {
        int n = 2;
        for (char ch = at(pos + 2); ch != '\r' && ch != '\0'; ch = at(pos + n)) {
            joined += ch;
            n++;
        }
        pos += n + 2; // (past the "\r\n")
        joined += ' ';
    }
    // #1# #2# #3# put in (an empty one leaves the '#'), 500 of the source's places
    std::string text;
    {
        std::size_t i = 0;
        int used = 0;
        do {
            if (joined.size() <= i)
                break;
            const auto is = [&](const char* tag) { return joined.compare(i, 3, tag) == 0; };
            if (is("#1#") && !p7.empty()) {
                text += p7;
            } else if (is("#2#") && !p8.empty()) {
                text += p8;
            } else if (is("#3#") && !p9.empty()) {
                text += p9;
            } else {
                text += joined[i];
                used++;
                i++;
                continue;
            }
            used += 3;
            i += 3;
        } while (used < 500);
    }
    // the wrap: words while the line stays under 70 columns; the last word is dropped
    // when it would start a line (the original's); the port stops at 5 lines (the
    // original writes on past the text)
    const auto tc = [&](int i) -> char { return 0 <= i && i < static_cast<int>(text.size()) ? text[static_cast<std::size_t>(i)] : '\0'; };
    int p = 0, w = 0, line = 0;
    bool done = false;
    do {
        if (499 < p + w || tc(p + w) == '\0')
            break;
        int col = 0, acc = 0;
        w = 0;
        while (tc(p + w) != '\0' && tc(p + w) != ' ')
            w++;
        int len = w;
        if (tc(p + w) == '\0')
            done = true;
        while (len < 0x46) {
            int n = w + 1;
            acc += n;
            for (; 0 < n; n--) {
                if (tc(p) == '\0') {
                    done = true;
                } else if (line < 5) {
                    o[col + line * 100] = tc(p);
                    o[col + line * 100 + 1] = '\0';
                }
                col++;
                p++;
                m.at<int32_t>(text_count(out)) = line + 1;
            }
            w = 0;
            while (tc(p + w) != '\0' && tc(p + w) != ' ')
                w++;
            len = w + acc;
        }
        line++;
        if (5 <= line)
            break;
    } while (!done);
}

// ---- the deal ----

void Diplomacy::reset_menus()
{
    // DiplomacyUI_ResetMenus: g_DiploMenu_LineText, the deal's item as a line
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto sel_text = [&](int n) { return cstr(item(n, I(menu(n) + kMSelected)) + kItText, 0x34); };
    const auto sel_value = [&](int n) { return I(item(n, I(menu(n) + kMSelected)) + kItValue); };
    put(kLineText, "", 100);
    const int as = I(kActiveSub);
    std::string t;
    if (as == 0x33 && sel_value(0x15) == 100)
        t = cstr(deal_word(1), 0x41) + sel_text(0x33);
    else if (as == 0x34 && sel_value(0x15) == 200)
        t = cstr(deal_word(2), 0x41) + cstr(deal_word(10), 0x41);
    else if (as == 0x17)
        t = cstr(deal_word(3), 0x41) + sel_text(0x17);
    else if (as == 0x18)
        t = cstr(deal_word(4), 0x41) + sel_text(0x18);
    else if (as == 0x3d)
        t = cstr(deal_word(12), 0x41) + sel_text(0x3d);
    else if (0x18 < as && as < 0x25)
        t = cstr(deal_word(5), 0x41) + sel_text(as);
    else if (as != -1)
        t = sel_text(as);
    put(kLineText, t, 100);
}

void Diplomacy::set_from_menu()
{
    // DiploOffer_SetFromMenu: g_DiploOffer_Kind / Value from the open menu (what the
    // player asks for in an exchange)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto sel_value = [&](int n) { return I(item(n, I(menu(n) + kMSelected)) + kItValue); };
    static const int money[6] = {10000, 20000, 50000, 100000, 200000, 400000};
    const int as = I(kActiveSub);
    if (as == 0x16) {
        I(kOfferKind) = 0;
        const int s = I(menu(0x16) + kMSelected);
        if (0 <= s && s < 6)
            I(kOfferMoney) = money[s];
        cat(kOfferText, cstr(deal_word(6), 0x41), 100);
        I(kOfferValue) = I(kOfferMoney);
    } else if (as == 0x18) {
        I(kOfferKind) = 2;
        I(kOfferValue) = sel_value(0x18);
    } else {
        if (0x18 < as && as < 0x25) {
            I(kOfferKind) = 3;
            I(kOfferValue) = sel_value(as);
        }
        if (as == 0x33) {
            I(kOfferKind) = 5;
            I(kOfferValue) = sel_value(0x33);
        } else if (as == 0x34) {
            I(kOfferKind) = 6;
            I(kOfferValue) = I(kPlayer);
        } else if (as == 0x17) {
            I(kOfferKind) = 4;
            I(kOfferValue) = sel_value(0x17);
        } else if (as == 0x3d) {
            I(kOfferKind) = 1;
            I(kOfferValue) = sel_value(0x3d);
        }
    }
}

void Diplomacy::set_money_from_menu()
{
    // DiploOffer_SetMoneyFromMenu: the sum of the open money menu as the offer's text
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    static const int money[6] = {10000, 20000, 50000, 100000, 200000, 400000};
    const int as = I(kActiveSub);
    const int s = as < 0 ? -1 : I(menu(as) + kMSelected);
    if (0 <= s && s < 6)
        I(kOfferMoney) = money[s];
    put(kOfferText, std::to_string(I(kOfferMoney)), 100); // _itoa
    cat(kOfferText, cstr(deal_word(6), 0x41), 100);
}

bool Diplomacy::asked_tech_is_finished()
{
    // DiploEvent_AskedTechIsFinished: false when the message asks for an invention its
    // receiver does not know yet
    Memory& m = game_.mem;
    const uint32_t r = event_rec(m.at<int32_t>(kCurrentEvent));
    const int cat_ = m.at<int32_t>(r + kEvMsgCategory), to = m.at<int32_t>(r + kEvMsgTo);
    const auto unknown = [&](int item_) { return m.at<uint8_t>(item_status(item_, to)) != 5; };
    return !((cat_ == 2 && m.at<int32_t>(r + kEvMsgKind1) == 3 && unknown(m.at<int32_t>(r + kEvMsgValue1))) ||
             (cat_ == 1 && m.at<int32_t>(r + kEvMsgKind2) == 3 && unknown(m.at<int32_t>(r + kEvMsgValue2))));
}

void Diplomacy::send_offer(int from, int to, int flag, int cat_, int k1, int v1, int k2, int v2, int p5, int variant)
{
    // Diplomacy_SendOfferCommand: g_Diplomacy_LastMessage (13 dwords) as command 0x3e
    Memory& m = game_.mem;
    const uint32_t l = kLastMessage;
    m.at<uint8_t>(l) = static_cast<uint8_t>(flag);
    m.at<int32_t>(l + 4) = m.at<int32_t>(kClock);
    m.at<int32_t>(l + 8) = from;
    m.at<int32_t>(l + 0xc) = to;
    m.at<int32_t>(l + 0x10) = cat_;
    m.at<int32_t>(l + 0x14) = k1;
    m.at<int32_t>(l + 0x18) = v1;
    m.at<int32_t>(l + 0x1c) = k2;
    m.at<int32_t>(l + 0x20) = v2;
    m.at<int32_t>(l + 0x24) = p5;
    m.at<uint8_t>(l + 0x28) = 0;
    m.at<int32_t>(l + 0x2c) = variant;
    const uint8_t* p = m.ptr(l, 0x34);
    sync_multiplayer_state(game_, 0x3e, from, {CommandArg(std::vector<uint8_t>(p, p + 0x34))});
    // GameLog("Diplomacy message sent to %d"): no log
}

void Diplomacy::send_reply(int replier, int to, int counter, int accepted, int answers, int cat_, int k1, int v1, int k2,
                           int v2, int p5, int variant)
{
    // Diplomacy_SendReplyCommand: g_Diplomacy_LastReply (12 dwords) as command 0x3f
    Memory& m = game_.mem;
    const uint32_t l = kLastReply;
    m.at<int32_t>(l) = replier;
    m.at<int32_t>(l + 4) = to;
    m.at<int32_t>(l + 8) = cat_;
    m.at<int32_t>(l + 0xc) = m.at<int32_t>(kClock);
    m.at<uint8_t>(l + 0x10) = static_cast<uint8_t>(counter);
    m.at<uint8_t>(l + 0x11) = static_cast<uint8_t>(answers);
    m.at<uint8_t>(l + 0x12) = static_cast<uint8_t>(accepted);
    m.at<int32_t>(l + 0x14) = k1;
    m.at<int32_t>(l + 0x18) = v1;
    m.at<int32_t>(l + 0x1c) = k2;
    m.at<int32_t>(l + 0x20) = v2;
    m.at<int32_t>(l + 0x24) = p5;
    m.at<int32_t>(l + 0x2c) = variant;
    const uint8_t* p = m.ptr(l, 0x30);
    sync_multiplayer_state(game_, 0x3f, replier, {CommandArg(std::vector<uint8_t>(p, p + 0x30))});
}

// ---- the screen ----

void Diplomacy::enter()
{
    // DiplomacyUI_EnterScreen (0x489220)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    load_text_strings();
    B(kSceneDrawn) = 0;
    B(kTextLookupFlag) = 0;
    for (int k = 0; k < 10; k++)
        I(kRowFade + static_cast<uint32_t>(k) * 4) = -10 * k;
    // the three text files (g_DiplomacyTextFiles), each with 0x32 zero bytes after it
    static const char* const names[3] = {"diplomac/ajanlat.eng", "diplomac/ajanlat.eng", "diplomac/valaszok.eng"};
    for (int i = 0; i < 3; i++) {
        files_[i] = assets_.read(names[i]);
        I(kTextSizes + static_cast<uint32_t>(i) * 4) = static_cast<int32_t>(files_[i].size());
        files_[i].resize(files_[i].size() + 0x32, 0);
    }
    I(kDrawQueueCount) = 0;
    const int came = I(kSetUpViewMode);
    B(kPlayOpening) = came == 10 || came == 1 || came == 0xd ? 0 : B(kOpeningOption);
    m.at<uint32_t>(kSpriteTableCurrent) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(kTextLineCount) = 1;
    I(kEnterValue) = 0; // g_Screen_EnterValue_Unused
    setup_base_menus();
    setup_menus();
    setup_partner_menus();
    I(kCurrentEvent) = -1;
    I(kSaved6c81cc) = -1;
    I(kActionSubmenu) = -1;
    I(kAction) = -1;
    I(kActiveSub) = -1;
    I(kSavedActiveSub) = -1;
    B(kOpened) = B(kPlayOpening) == 0;
    I(kExchangeStage) = 0;
    B(kProposalReady) = 0;
    B(kBusy) = 0;
    F(kLightClock) = 0;
    F(kIdleAnim) = 0;
    F(kInfoPanelFade) = 0;
    F(kWidePanelFade) = 0;
    F(kTextPanelFade) = 0;
    F(kTubeFrame) = 30.0f;
    I(kTubeSpin) = 0;
    F(kTubeAngle) = 0;
    B(kWidePanelShown) = 0;
    B(kTextPanelShown) = 0;
    B(kClosing) = 0;
    if (B(kOpened)) {
        F(kBackgroundY) = 0;
        F(kEventFade) = 0;
    } else {
        F(kBackgroundY) = 29.0f;
        F(kEventFade) = 1.0f;
    }
    B(kInitComplete) = !B(kOpened);
    build_scene();
    // (the sounds, Tutorial_SignalEvent(0x28) and the demo mode: not ported)
    built_ = true;
}

void Diplomacy::enter2()
{
    // DiplomacyUI_EnterStep2: no UI elements (the screen's own menus)
    Memory& m = game_.mem;
    m.at<int32_t>(kMaskResource) = 0;
    m.at<int32_t>(kElementCount) = 0;
}

void Diplomacy::frame()
{
    // DiplomacyUI_Frame
    game_.mem.at<int32_t>(kShown) = game_.mem.at<int32_t>(kNumEvents);
}

void Diplomacy::draw()
{
    // DiplomacyUI_Draw (0x48f220): UpdateScene (again from the scene object's callback),
    // AnimateScene (the render), then the menus queued in the render drawn (pass 2)
    Memory& m = game_.mem;
    if (!built_)
        return;
    m.at<int32_t>(kShown) = m.at<int32_t>(kNumEvents);
    update_scene();
    animate_scene();
    m.at<int32_t>(kDrawPass) = 2;
    for (int i = 0; i < m.at<int32_t>(kDrawQueueCount); i++)
        menu_draw(m.at<int32_t>(kDrawQueue + static_cast<uint32_t>(i) * 4));
}

void Diplomacy::leave()
{
    // DiplomacyUI_LeaveScreen: with the opening animation on, the screen closes (drawn and
    // the game run until the progress is back at 0, seen twice) before the view changes
    // to anything but the messages (10), the help (1) or the options (13); for those the
    // screen is drawn once more and kept as their background
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kPlayOpening) = B(kOpeningOption);
    B(kInitComplete) = 1;
    const int view = I(kViewMode);
    const bool kept = view == 10 || view == 1 || view == 0xd;
    if (B(kOpeningOption) && !kept) {
        I(kViewMode) = 6;
        B(kClosing) = 1;
        const Handle sub = Scene::sub_object(background_, 1);
        for (int k : {0, 1, 2, 3, 7, 6, 5, 4})
            Scene::set_hidden(Scene::sub_object(sub, k), false);
        Scene::set_hidden(tube_, true);
        Scene::set_rotation(sub, 0, 0, 0);
        // (PlaySoundEffectFile: no sound yet)
        bool seen = false;
        for (;;) {
            if (m.at<float>(kProgress) == 0.0f) {
                if (seen)
                    break;
                seen = true;
            }
            B(kDrawForced) = 1;
            if (draw_frame)
                draw_frame();
            if (update_game_logic)
                update_game_logic();
            B(kDrawForced) = 0;
            if (!draw_frame || !update_game_logic)
                break;
        }
        I(kViewMode) = view;
    }
    if (kept) {
        B(kTransitionActive) = 1;
        draw();
        assets_.capture_screen_to_image(2);
        B(kTransitionActive) = 0;
    }
    for (auto& f : files_) // the text buffers freed
        f.clear();
    for (Event& e : events_) {
        remove_light(e.square, e.current, &e.current_on);
        remove_light(e.square, e.glow, &e.glow_on);
        remove_light(e.ball, e.red, &e.red_on);
        remove_light(e.ball, e.blue, &e.blue_on);
        remove_light(e.ball, e.green, &e.green_on);
    }
    B(kOpened) = 0;
    B(kInitComplete) = 0;
    // the port: the lights on the world object go (the original's go with the scene)
    const Handle top = scene_.world_object();
    for (int* l : {&ambient_light_, &white_light_, &orange_light_, &blue_light_}) {
        if (top && *l >= 0 && *l < static_cast<int>(top->lights.size()))
            top->lights[static_cast<std::size_t>(*l)].type = -1;
        *l = -1;
    }
    remove_overlay_objects();
    built_ = false;
}

void Diplomacy::tick()
{
    // DiplomacyUI_Tick (0x48f270), every UI tick on the diplomacy view: the squares'
    // panels, the lights' clock, the opening and closing, the tube's turn, the rows' and
    // the panels' fades
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (I(kViewMode) != 6)
        return;
    const bool opened = B(kOpened) != 0;
    prims_.set_update(kSquarePanels);
    F(kLightClock) = static_cast<float>(static_cast<double>(F(kLightClock)) + 0.0006);
    float& p = F(kProgress);
    bool tube = true;
    if (B(kPlayOpening)) {
        if (!B(kClosing)) {
            if (!B(kOpened) && B(kSceneDrawn)) {
                p += 0.2857143f;
                if (80.0f < p)
                    p = 80.0f;
            }
        } else {
            p = static_cast<float>(static_cast<double>(p) - 0.6);
            if (p < 0.0f) {
                p = 0.0f;
                tube = false;
            }
        }
    }
    if (tube && 60.0f <= p && ftol(F(kTubeFrame)) != 30) {
        F(kTubeFrame) = static_cast<float>(static_cast<double>(F(kTubeFrame)) + 0.2);
        if (ftol(F(kTubeFrame)) == 30)
            F(kTubeAngle) = F(kTubeAngle) == 0.0f ? static_cast<float>(3.1415) : 0.0f;
    }
    if (opened)
        for (int k = 0; k < 10; k++) {
            int32_t& f = I(kRowFade + static_cast<uint32_t>(k) * 4);
            if (!B(kOpeningOption))
                f = 100;
            else if (f < 100)
                f++;
        }
    float& info = F(kInfoPanelFade);
    if (info < 127.0f && I(kCurrentEvent) != -1) {
        info += 1.6f;
        if (127.0f < info)
            info = 127.0f;
    }
    float& wide = F(kWidePanelFade);
    if (B(kWidePanelShown)) {
        wide += 16.0f;
        if (127.0f < wide)
            wide = 127.0f;
    } else {
        wide -= 1.6f;
        if (wide < 0.0f)
            wide = 0.0f;
    }
    float& txt = F(kTextPanelFade);
    if (B(kTextPanelShown)) {
        txt += 1.6f;
        if (127.0f < txt)
            txt = 127.0f;
    } else {
        txt -= 1.6f;
        if (txt < 0.0f)
            txt = 0.0f;
    }
}

} // namespace ig2::ui
