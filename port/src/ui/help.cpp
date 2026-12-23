// The help screen (HelpUI_*): entering and leaving, the topics file, the topic
// text's word wrap and tags, the panels, the scroll bar, the topic list and the text.
#include "ui/help.h"

#include "ui/assets.h"
#include "ui/draw2d.h"
#include "ui/elements.h"
#include "ui/laserbox.h"
#include "ui/text.h"
#include "ui/topbar.h"
#include "ui/uiprim.h"

#include "core/game.h"
#include "core/memory.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

// the screen's state (g_HelpUI_*)
constexpr uint32_t kOpenProgressMax = 0x6d1f48, kPlayOpening = 0x6d1f4c, kWrapColumns = 0x6d1f50;
constexpr uint32_t kScrollbarTop = 0x6d1f54, kTopicListY = 0x6d1f60, kTopicListX = 0x6d1f64;
constexpr uint32_t kTopic = 0x6d1f74, kTextBottom = 0x6d1f78, kTextTop = 0x6d1f7c, kLineGap = 0x6d1f80;
constexpr uint32_t kSubtopic = 0x6d1f84, kSubtopicLine = 0x6d1f88;
constexpr uint32_t kTopicPanelX = 0x6d1f8c, kTopicPanelY = 0x6d1f90, kTopicPanelW = 0x6d1f94, kTopicPanelH = 0x6d1f98;
constexpr uint32_t kTextPanelX = 0x6d1f9c, kTextPanelY = 0x6d1fa0, kTextPanelW = 0x6d1fa4, kTextPanelH = 0x6d1fa8;
constexpr uint32_t kTextClipLeft = 0x6d1fac, kTextClipTop = 0x6d1fb0, kTextClipRight = 0x6d1fb4, kTextClipBottom = 0x6d1fb8;
constexpr uint32_t kSpriteTable = 0x6d1fc0;
constexpr uint32_t kTagFound = 0x934df4, kTopicRowY = 0x934df8, kCanScrollDown = 0x934dfc, kTagWasColour = 0x934e00;
constexpr uint32_t kTopicRowStep = 0x934e04, kThumbY = 0x934e0c, kTopicPath = 0x934e28;
constexpr uint32_t kClosing = 0x934e5a, kFullyOpen = 0x934e5b, kMainBuffer = 0x934e5c;
constexpr uint32_t kLineColumn = 0x935a14, kTopicCount = 0x935a18, kText = 0x935a1c;
constexpr uint32_t kThumbHeight = 0x941d6c, kOpenProgress = 0x941d70, kWrapOutLen = 0x941d74, kWrapInLen = 0x941d78;
constexpr uint32_t kSubtopicX = 0x941d7c, kReturnView = 0x941d80, kTagLength = 0x941d84, kPanels = 0x941d88;
constexpr uint32_t kPanelBright = 0x941ef0; // g_HelpUI_Panels +0x168: each panel's brightness
constexpr uint32_t kFlash = 0x942168, kFlashKind = 0x9421e0, kPanelsTime = 0x942260;
constexpr uint32_t kCurColour = 0x942354, kLineTable = 0x942358; // 0x14 a line: colour, font, start, picture, height
constexpr uint32_t kPictureNames = 0x95a9f8, kCurFont = 0x95aedc, kSceneDrawn = 0x95aee0, kSubtopicBaseY = 0x95aee4;
constexpr uint32_t kTagPicture = 0x95aee8, kTagWasFont = 0x95aeec, kFirstLine = 0x95aef0, kPictureCount = 0x95aef4;
constexpr uint32_t kTopics = 0x95aef8; // 0x5a4 a topic: the name, +0x32 the file, +0x134 the name's length,
// +0x138 lines, +0x13c the text's length, +0x140 subtopics, +0x144 their names (0x38 each), +0x178 their lengths
constexpr uint32_t kLinesDrawn = 0x961fc8, kThumbLength = 0x961fcc, kThumbOffset = 0x961fd0, kLineDone = 0x961fd4;
constexpr uint32_t kThumbDragging = 0x961fd8, kSubtopicRowStep = 0x961fdc, kEnterFlag = 0x961fe0, kLastTopic = 0x961fe4;
constexpr uint32_t kThumbGlow = 0x961fe8;
// the game's
constexpr uint32_t kViewMode = 0x99c008, kSetUpViewMode = 0x96e328, kInitDone = 0x9903b4, kUIAnim = 0x96e40c;
constexpr uint32_t kOpeningOption = 0x6d2c64, kMessagesReturnView = 0x9f3d04, kOptionsReturnView = 0x990b04;
constexpr uint32_t kMouseX = 0xa03b7c, kMouseY = 0xa03b78, kPressed = 0xa03b3b, kReleased = 0xa03b50, kLeftDown = 0xa03b6a;
constexpr uint32_t kHover = 0x990394, kHoverID = 0x993e68, kHoverLocked = 0xa03b6c;
constexpr uint32_t kCharWidth = 0x6d2c7c, kCharHeight = 0x6d2c90, kCharHeight2 = 0x6d2c98;
constexpr uint32_t kVpLeft = 0x993a30, kVpRight = 0x993a2c, kVpTop = 0x993a60, kVpBottom = 0x993a5c;
constexpr uint32_t kVpWidth = 0x993f2c, kVpHeight = 0x993f10;
constexpr uint32_t kScreenW = 0x830794, kScreenH = 0x830790;

uint32_t topic_rec(int t) { return kTopics + static_cast<uint32_t>(t) * 0x5a4; }
uint32_t line_rec(int l) { return kLineTable + static_cast<uint32_t>(l) * 0x14; }

} // namespace

// ---- the files ----

int Help::read_file(const std::string& path, int, uint32_t out)
{
    // FileBuffer_ReadWhole (0x4a3880): the whole file into the buffer; its size
    const std::vector<uint8_t> f = assets_.read(path);
    if (!f.empty())
        std::memcpy(game_.mem.ptr(out, static_cast<uint32_t>(f.size())), f.data(), f.size());
    return static_cast<int>(f.size());
}

void Help::wrap_line(const char* src, uint32_t out_addr, int at, bool new_line)
{
    // HelpUI_WrapLine (0x4a3920): the words of the line (up to its '\n', its '\r'
    // kept on the last word) appended to the text at `at`, a line break before a word
    // that would pass g_HelpUI_WrapColumns. The column is counted back to the last
    // line break ('<' and '>' count -1); a word's width counts '~' as -1. A '-' line
    // (new_line false) is joined to the line before: its line break (two of them, if
    // the line before was empty) taken away and a space put before the first word.
    Memory& m = game_.mem;
    char* out = reinterpret_cast<char*>(m.ptr(out_addr, 0x10000));
    const auto W = [&](int p, const char* s) { std::strcpy(out + p, s); };
    int pos = at;
    bool first = true;
    if (!new_line && out[pos - 1] == '\r') {
        out[pos - 1] = 0;
        first = false;
        pos--;
        if (out[pos - 1] == '\r') {
            out[pos - 1] = 0;
            pos--;
        }
    }
    int col = 0;
    for (int i = pos - 1; i >= 0 && out[i] != '\r'; i--)
        col += (out[i] == '<' || out[i] == '>') ? -1 : 1;
    std::string line;
    int in = 0;
    for (char c = src[0]; c != '\n'; c = src[++in])
        line += c;
    const auto width = [](const std::string& w) {
        int n = 0;
        for (char c : w)
            n += c == '~' ? -1 : 1;
        return n;
    };
    for (;;) {
        std::size_t i = 0;
        while (i < line.size() && line[i] == ' ')
            i++;
        std::string word;
        while (i < line.size() && line[i] != ' ')
            word += line[i++];
        const char stop = i < line.size() ? line[i] : 0;
        line.erase(0, i);
        if (m.at<int32_t>(kWrapColumns) < width(word) + 1 + col) {
            W(pos, "\r");
            pos++;
            W(pos, word.c_str());
            col = width(word);
        } else {
            if (!first) {
                W(pos, " ");
                col++;
                pos++;
            } else {
                first = false;
            }
            W(pos, word.c_str());
            col += width(word);
        }
        pos += static_cast<int>(word.size());
        if (stop == 0) {
            m.at<int32_t>(kWrapOutLen) = pos - at;
            m.at<int32_t>(kWrapInLen) = in + 1;
            return;
        }
    }
}

int Help::load_topic_text(const std::string& path, int, uint32_t out_addr)
{
    // HelpUI_LoadTopicText (0x4a3cd0): each line starts with its mark: '*' copied as it
    // is, '+' word-wrapped on a new line, '-' joined to the line before; a bare mark
    // is an empty line. Stops at the first line with no mark. The text's length.
    Memory& m = game_.mem;
    std::vector<uint8_t> f = assets_.read(path);
    const int n = static_cast<int>(f.size());
    f.resize(100000, 0); // malloc(100000)
    const char* b = reinterpret_cast<const char*>(f.data());
    char* out = reinterpret_cast<char*>(m.ptr(out_addr, 0x10000));
    int o = 0, i = 0;
    for (;;) {
        const char c = b[i];
        if (c != '-' && c != '+' && (c != '*' || n < 1))
            return o;
        if (c == '*') {
            if (b[i + 1] == '\r') {
                out[o] = '\r';
                m.at<int32_t>(kWrapOutLen) = 1;
                m.at<int32_t>(kWrapInLen) = 3;
                o++;
                i += 3;
            } else {
                i += 2;
                int k = 0;
                for (char d = b[i]; d != '\n'; d = b[i + ++k])
                    out[o + k] = d;
                m.at<int32_t>(kWrapOutLen) = k;
                m.at<int32_t>(kWrapInLen) = k + 1;
                o += k;
                i += k + 1;
            }
            continue;
        }
        if (b[i + 1] == '\r') {
            out[o] = '\r';
            m.at<int32_t>(kWrapOutLen) = 1;
            m.at<int32_t>(kWrapInLen) = 3;
            o++;
            i += 3;
            continue;
        }
        wrap_line(b + i + 2, out_addr, o, c != '-');
        o += m.at<int32_t>(kWrapOutLen);
        i += 2 + m.at<int32_t>(kWrapInLen);
    }
}

void Help::build_line_table()
{
    // HelpUI_BuildLineTable (0x4a3fc0): each line's colour and font (the last <C> /
    // <F> from the text's start up to the line's start, 1 when none), start, height
    // (the font's height and the gap), and whether it has a <P> picture. Line 0 is
    // colour 1, font 1, start 0 (its height and picture flag are not set here).
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
    const uint32_t rec = topic_rec(I(kTopic));
    I(line_rec(0)) = 1;
    I(line_rec(0) + 4) = 1;
    I(line_rec(0) + 8) = 0;
    const int lines = I(rec + 0x138);
    int start = 0;
    const auto last_tag = [&](char tag) {
        int v = 1;
        for (int i = 0; i < start; i++) {
            if (t[i] == '<' && t[i + 1] == tag) {
                v = t[i + 2] - '0';
                if (t[i + 3] != '>') {
                    i++;
                    v = t[i + 2] - '0' + v * 10;
                }
                i += 3;
            }
        }
        return v;
    };
    for (int l = 1; l < lines; l++) {
        int n = 0;
        if (t[start] != '\r') {
            int p = start;
            do {
                if (I(rec + 0x13c) <= p)
                    break;
                n++;
                p++;
            } while (t[n + start] != '\r');
        }
        start += 1 + n;
        const uint32_t r = line_rec(l);
        I(r) = last_tag('C');
        I(r + 4) = last_tag('F');
        I(r + 8) = start;
        I(r + 0x10) = I(kCharHeight + static_cast<uint32_t>(I(r + 4)) * 4) + I(kLineGap);
    }
    for (int l = 0; l < lines; l++) {
        const char* p = t + I(line_rec(l) + 8);
        bool found = false;
        while (*p != '\r' && !found) {
            if (p[0] == '<' && p[1] == 'P') {
                I(line_rec(l) + 0xc) = 1;
                found = true;
            }
            p++;
        }
    }
}

void Help::parse_tag_at(int pos)
{
    // HelpUI_ParseTagAt (0x4a4140): <Cn> / <Cnn> the colour, <Fn> the font, <Pname> a
    // picture (its UI image), <SUBTOPIC> length 7. Any '<' is a tag; an unknown one
    // keeps the last tag's length.
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000)) + pos;
    I(kTagWasColour) = 0;
    I(kTagWasFont) = 0;
    if (t[0] != '<')
        return;
    const char c = t[1];
    if (c == 'C') {
        I(kCurColour) = t[2] - '0';
        I(kTagLength) = 1;
        if (t[3] != '>') {
            I(kTagLength) = 2;
            I(kCurColour) = t[3] - '0' + I(kCurColour) * 10;
        }
        I(kTagWasColour) = 1;
    }
    if (c == 'F') {
        I(kCurFont) = t[2] - '0';
        I(kTagLength) = 1;
        if (t[3] != '>') {
            I(kTagLength) = 2;
            I(kCurFont) = t[3] - '0' + I(kCurFont) * 10;
        }
        I(kTagWasFont) = 1;
    }
    if (c == 'P') {
        I(kTagLength) = 0;
        std::string name;
        for (int i = 2; t[i] != '>'; i++) {
            name += t[i];
            I(kTagLength)++;
        }
        for (int i = 0; i < I(kPictureCount); i++)
            if (name == mem_cstr(m, kPictureNames + static_cast<uint32_t>(i) * 0x32, 0x32))
                I(kTagPicture) = i + 0x23;
    }
    if (t[1] == 'S' && t[3] == 'B' && t[5] == 'O')
        I(kTagLength) = 7;
    I(kTagFound) = 1;
}

int Help::picture_id(const std::string& name)
{
    Memory& m = game_.mem;
    for (int i = 0; i < m.at<int32_t>(kPictureCount); i++)
        if (name == mem_cstr(m, kPictureNames + static_cast<uint32_t>(i) * 0x32, 0x32))
            last_picture_ = i + 0x23;
    return last_picture_;
}

void Help::draw_picture(int id, int x, int y)
{
    // UIImage_DrawToBackBuffer (0x4984c0): the whole picture blitted to the back
    // buffer at (x, y), unscaled (the port draws it in 640x480 units, scaled)
    if (id < 0)
        return;
    Assets::UIImage* u = assets_.ui_image(game_.mem, id);
    if (!u || u->img.w <= 0)
        return;
    // UIImage_BltRect (0x4982c0): clipped to the viewport (in 640x480 units); nothing
    // when the picture is wholly outside it
    Memory& m = game_.mem;
    const int sw = m.at<int32_t>(kScreenW), sh = m.at<int32_t>(kScreenH);
    const int l = (m.at<int32_t>(kVpLeft) * 0x27f) / (sw - 1), r = (m.at<int32_t>(kVpRight) * 0x27f) / (sw - 1);
    const int t = (m.at<int32_t>(kVpTop) * 0x1df) / (sh - 1), b = (m.at<int32_t>(kVpBottom) * 0x1df) / (sh - 1);
    const int w = u->img.w, h = u->img.h;
    if (x + w - 1 < l || r < x || y + h - 1 < t || b < y)
        return;
    const int x0 = std::max(x, l), y0 = std::max(y, t), x1 = std::min(x + w - 1, r), y1 = std::min(y + h - 1, b);
    draw_.tiled(id, x0 - x, y0 - y, x0, y0, x1 - x0 + 1, y1 - y0 + 1, false);
}

void Help::draw_pictures_above(int first)
{
    // HelpUI_DrawPicturesAbove (0x4a42c0): the pictures of the lines above the first
    // shown one, at the text's top less the lines' heights between (when that is
    // under the picture's height (UIImage_RestoreIfLost returns its surface's height): the part still showing)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
    for (int l = 0; l < first; l++) {
        if (I(line_rec(l) + 0xc) != 1)
            continue;
        int p = I(line_rec(l) + 8);
        int col = 0;
        while (t[p] != '\r') {
            if (t[p + 1] == 'P' && t[p] == '<') {
                std::string name;
                int skip = 3;
                for (int i = 2; t[p + i] != '>'; i++) {
                    name += t[p + i];
                    skip++;
                }
                const int id = picture_id(name);
                int up = 0;
                for (int k = l; k < first; k++)
                    up += I(line_rec(k) + 0x10);
                Assets::UIImage* u = id > 0 ? assets_.ui_image(m, id) : nullptr;
                const int restored = (u && u->img.w > 0) ? u->img.h : 0; // UIImage_RestoreIfLost: the height
                if (up < restored)
                    draw_picture(id, I(kCharWidth + static_cast<uint32_t>(I(line_rec(l) + 4)) * 4) * col + 0xb2, I(kTextTop) - up);
                p += skip;
                col--;
            }
            p++;
            col++;
        }
    }
}

void Help::draw_visible_pictures(int first)
{
    // HelpUI_DrawVisiblePictures (0x4a4460): the pictures of the shown lines at their
    // tag's column, at the text's top plus the heights of the lines from the second
    // shown one up to theirs (one line low)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
    for (int l = first; l < I(kLinesDrawn) + first; l++) {
        if (I(line_rec(l) + 0xc) != 1)
            continue;
        int p = I(line_rec(l) + 8);
        int col = 0;
        while (t[p] != '\r') {
            if (t[p + 1] == 'P' && t[p] == '<') {
                std::string name;
                int skip = 3;
                for (int i = 2; t[p + i] != '>'; i++) {
                    name += t[p + i];
                    skip++;
                }
                const int id = picture_id(name);
                int down = 0;
                for (int k = first + 1; k < l + 1; k++)
                    down += I(line_rec(k) + 0x10);
                draw_picture(id, I(kCharWidth + static_cast<uint32_t>(I(line_rec(l) + 4)) * 4) * col + 0xb2, I(kTextTop) + down);
                p += skip;
                col--;
            }
            p++;
            col++;
        }
    }
}

void Help::load_topic_pictures()
{
    // HelpUI_LoadTopicPictures (0x4a46a0): each <Pname> of the topic, as UI image 0x23
    // + its index, from ..\help\name (no limit: past 16 they take the next images)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
    int n = 0;
    I(kPictureCount) = 0;
    const int len = I(topic_rec(I(kTopic)) + 0x13c);
    for (int i = 0; i < len; i++) {
        if (t[i] == '<' && t[i + 1] == 'P') {
            char* name = reinterpret_cast<char*>(m.ptr(kPictureNames + static_cast<uint32_t>(n) * 0x32, 0x32));
            int k = 0;
            for (; t[i + 2 + k] != '>'; k++)
                name[k] = t[i + 2 + k];
            i += 2 + k;
            name[k] = 0;
            n++;
        }
        I(kPictureCount) = n;
    }
    for (int id = 0x23; id < I(kPictureCount) + 0x23; id++) {
        const std::string file = "../help/" + mem_cstr(m, kPictureNames + static_cast<uint32_t>(id - 0x23) * 0x32, 0x32);
        char* entry = reinterpret_cast<char*>(m.ptr(0x6ca208 + static_cast<uint32_t>(id) * 0x118, 0x100)); // UIImage_SetName
        std::strncpy(entry, file.c_str(), 0xff);
        assets_.unload_ui_image(id); // UIImage_Unload, UIImage_Load (the port loads on first use)
    }
}

void Help::load_topic()
{
    // the topic's file (help/ + its file name), its pictures, its lines and their table
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const uint32_t rec = topic_rec(I(kTopic));
    const std::string path = "help/" + mem_cstr(m, rec + 0x32, 0x100);
    std::memset(m.ptr(kTopicPath, 0x32), 0, 0x32);
    std::strncpy(reinterpret_cast<char*>(m.ptr(kTopicPath, 0x32)), path.c_str(), 0x31);
    I(kSubtopic) = -1;
    I(rec + 0x13c) = load_topic_text(path, 0x8000, kText);
    load_topic_pictures();
    int lines = 0;
    const char* t = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
    int i = 0;
    do {
        if (t[i] == '\r')
            lines++;
        i++;
    } while (i < I(rec + 0x13c));
    I(kFirstLine) = 0;
    I(rec + 0x138) = lines + 1;
    build_line_table();
}

// ---- entering and leaving ----

void Help::enter()
{
    // HelpUI_EnterScreen (0x4a4860): the return view (past messages and options, when
    // coming from them), the opening, helpmain.txt's <TOPICname,file> and
    // <SUBTOPICname> entries, the last topic's text
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    // the static initialisers of the row steps (0x4a3680, 0x4a36a0, 0x4a36b0)
    I(kTopicRowStep) = I(0x6d1f68) + I(0x6d1f70);
    I(kSubtopicRowStep) = I(kTopicRowStep);
    I(kSubtopicX) = I(kTopicListX) + 8;
    B(kInitDone) = 1;
    B(kSceneDrawn) = 0;
    B(kClosing) = 0;
    const int came = I(kSetUpViewMode);
    if (came != 1)
        I(kReturnView) = came;
    bool open = true;
    if (came == 10)
        I(kReturnView) = I(kMessagesReturnView);
    else if (came == 0xd)
        I(kReturnView) = I(kOptionsReturnView);
    else if (came == 1) {
        B(kPlayOpening) = 0;
        open = false;
    }
    if (open) {
        B(kPlayOpening) = B(kOpeningOption);
        if (B(kOpeningOption)) {
            B(kFullyOpen) = 0;
            F(kOpenProgress) = 0.0f;
        } else {
            open = false;
        }
    }
    if (!open) {
        B(kInitDone) = 0;
        B(kFullyOpen) = 1;
        F(kOpenProgress) = F(kOpenProgressMax);
    }
    I(kThumbLength) = 10;
    I(kThumbOffset) = 0;
    F(kThumbGlow) = 0.0f;
    B(kThumbDragging) = 0;
    m.at<uint32_t>(0x99c694) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 0;                         // g_Screen_EnterValue_Unused
    I(kEnterFlag) = 1;
    I(kTopic) = 0;
    const int size = read_file("help/helpmain.txt", 0x8000, kMainBuffer);
    const char* b = reinterpret_cast<const char*>(m.ptr(kMainBuffer, 0x8000));
    I(kTopicCount) = 0;
    for (int pos = 0; pos < size; pos++) {
        if (pos % 10 == 0 && update_game_logic)
            update_game_logic(); // UpdateGameLogic
        if (std::strncmp(b + pos, "<TOPIC", 6) != 0)
            continue;
        const int t = I(kTopicCount);
        const uint32_t rec = topic_rec(t);
        int i = 0;
        do {
            m.at<char>(rec + static_cast<uint32_t>(i)) = b[pos + 6 + i];
            i++;
        } while (b[pos + 6 + i - 1] != ',');
        const int at = pos + 6 + (i - 1) + 1;
        I(rec + 0x134) = i - 1;
        int k = 0;
        char c = b[at];
        do {
            m.at<char>(rec + 0x32 + static_cast<uint32_t>(k)) = c;
            c = b[at + 1 + k];
            k++;
        } while (c != '>');
        I(rec + 0x140) = 0;
        pos = at + 1 + k;
        for (int j = pos; (b[j] != '<' || b[j + 1] != 'T') && j < size; j++) {
            if (std::strncmp(b + j, "<SUBTOPIC", 9) != 0)
                continue;
            const int s = I(rec + 0x140);
            const uint32_t name = rec + 0x144 + static_cast<uint32_t>(s) * 0x38;
            int n = 0;
            for (char d = b[j + 9]; d != '>'; d = b[j + 9 + n]) {
                m.at<char>(name + static_cast<uint32_t>(n)) = d;
                n++;
                I(rec + 0x178 + static_cast<uint32_t>(s) * 0x38) = n;
            }
            j += 9 + n;
            I(rec + 0x140) = s + 1;
        }
        I(kTopicCount) = t + 1;
    }
    I(kTopic) = I(kLastTopic);
    load_topic();
    prims_.set_reset(kPanels); // UIPanelSet_Reset(g_HelpUI_Panels)
    build_scene();
    built_ = true;
}

void Help::leave()
{
    // HelpUI_LeaveScreen (0x4a4bc0): with the opening on, the panels close (the screen
    // drawn and the game run until the opening is back at 0, seen three times) before
    // the view changes
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int view = I(kViewMode);
    B(kInitDone) = 1;
    if (B(kPlayOpening)) {
        I(kViewMode) = 1;
        B(kClosing) = 1;
        int seen = 0;
        for (;;) {
            if (m.at<float>(kOpenProgress) == 0.0f) {
                if (seen == 2)
                    break;
                seen++;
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
    }
    B(kClosing) = 0;
    B(kFullyOpen) = 0;
    B(kInitDone) = 0;
    I(kViewMode) = view;
    remove_overlay_objects();
    built_ = false;
}

// ---- the UI elements ----

void Help::enter2()
{
    // HelpUI_CreateControls (0x4a4de0): the scroll up and down buttons, the topic list,
    // the scroll bar, the text, the back button
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 6; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0; // g_UI_MaskResource
    const auto t = [&](int n) { return game_.text.get(1, 1, n); };
    create_ui_element(game_, 1, 0, 0x262, 0x2d, 0x1b, 0x17, t(1).c_str(), 0, 1);
    create_ui_element(game_, 2, 0, 0x262, 0x199, 0x1b, 0x17, t(2).c_str(), 0, 1);
    create_ui_element(game_, 3, 0, 0x11, 0x2c, 0x8b, 0x166, t(3).c_str(), 0, 1);
    create_ui_element(game_, 4, 0, 0x262, 0x2d, 0x16, 0x183, t(4).c_str(), 0, 1);
    create_ui_element(game_, 5, 0, 0xab, 0x2e, 0x1aa, 0x17e, t(5).c_str(), 1, 1);
    create_ui_element(game_, 6, 0, 0x18, 0x191, 0x7a, 0x19, t(6).c_str(), 1, 1);
    disable_ui_element_range(game_, 1, 2);
}

void Help::enter3()
{
    // HelpUI_NoOp (0x4a4fd0)
}

// ---- the mouse ----

void Help::frame()
{
    // HelpUI_Frame (0x4a4ca0): up and down a line, the scroll bar dragged, back
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const uint32_t rec = topic_rec(I(kTopic));
    const int id = I(kHoverID);
    if (id == 0x1f) {
        if (0 < I(kFirstLine)) {
            I(kSubtopicLine) = -1;
            I(kFirstLine)--;
        }
    } else if (id == 0x20) {
        if (I(kFirstLine) < I(rec + 0x138) && I(kCanScrollDown) == 1) {
            I(kSubtopicLine) = -1;
            I(kFirstLine)++;
        }
    } else if (id == 0x22) {
        B(kHoverLocked) = 1;
        if (B(kPressed))
            B(kThumbDragging) = 1;
        I(kSubtopic) = -1;
        if (B(kThumbDragging)) {
            const int lines = I(rec + 0x138);
            if (lines < 0x25) {
                I(kFirstLine) = 0;
            } else {
                const int range = lines - 0x24;
                const int thumb = 0x339c / lines;
                const int track = 0x16f - thumb;
                I(kFirstLine) = (track / 2 + ((I(kMouseY) - thumb / 2) - 0x42) * range) / track;
                if (I(kFirstLine) < 0)
                    I(kFirstLine) = 0;
                if (range <= I(kFirstLine))
                    I(kFirstLine) = range;
            }
        }
    }
    if (I(kHover) == 6) {
        I(kUIAnim) = 1; // g_UI_AnimInProgress
        I(kViewMode) = I(kReturnView);
    }
}

// ---- the tick ----

void Help::tick()
{
    // HelpUI_Tick (0x4a4fe0): the panels' glow; the opening (2 a tick) and closing
    // (2.6 a tick)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (m.at<int32_t>(kViewMode) != 1)
        return;
    prims_.set_update(kPanels); // UIPanelSet_Update(g_HelpUI_Panels)
    if (!B(kPlayOpening))
        return;
    float& p = F(kOpenProgress);
    if (!B(kClosing)) {
        if (B(kSceneDrawn) && !B(kFullyOpen)) {
            p = static_cast<float>(static_cast<double>(p) + 2.0);
            if (F(kOpenProgressMax) < p) {
                B(kFullyOpen) = 1;
                p = F(kOpenProgressMax);
            }
        }
    } else {
        p = static_cast<float>(static_cast<double>(p) - 2.6);
        if (p < 0.0f)
            p = 0.0f;
    }
}

// ---- the scene ----

void Help::build_scene()
{
    // HelpUI_BuildScene (0x4a36c0): no models, only the overlay objects; the folders
    // are left at vector\design\screen\ and textures\design\screen\ (as the original)
    Memory& m = game_.mem;
    assets_.clear_texture_cache();
    scene_.reset(); // InitializeModelCache
    for (Handle& h : overlay_)
        h = {};
    panels_object_ = render_object_ = empty_object_ = {};
    assets_.vector_folder = "vector\\design\\screen\\";
    assets_.texture_folder = "textures\\design\\screen\\";
    prims_.fill_texture = assets_.load_texture("dt.bmp"); // g_LastLoadedTextureID
    Model* world = scene_.world_model();
    overlay_[0] = scene_.create_empty(world); // UI_AddTintQuadObject
    // g_UnusedVec (30, 25, -210)
    scene_.near_z = 0.1f; // g_Render_NearZ
    m.at<int32_t>(kVpLeft) = 0;
    m.at<int32_t>(kVpRight) = (m.at<int32_t>(kScreenW) * 0x27f - 0x27f) / 0x27f;
    m.at<int32_t>(kVpTop) = 0;
    m.at<int32_t>(kVpBottom) = (m.at<int32_t>(kScreenH) * 0x1df - 0x1df) / 0x1df;
    m.at<int32_t>(kVpWidth) = m.at<int32_t>(kVpRight) + 1;
    m.at<int32_t>(kVpHeight) = m.at<int32_t>(kVpBottom) + 1;
    overlay_[1] = scene_.create_empty(world); // UI_AddStatusIconsObject
    overlay_[1]->callback = [this] { top_bar_.draw_status_icons(); };
    panels_object_ = scene_.create_empty(world);
    panels_object_->callback = [this] { draw_panels(); };
    overlay_[2] = scene_.create_empty(world); // UI_AddLayer1Object
    overlay_[2]->callback = [this] { prims_.draw_layer(1); };
    render_object_ = scene_.create_empty(world);
    render_object_->callback = [this] { render_callback(); };
    overlay_[3] = scene_.create_empty(world); // UI_AddLayer2Object
    overlay_[3]->callback = [this] { prims_.draw_layer(2); };
    empty_object_ = scene_.create_empty(world); // HelpUI_EmptyCallback
    overlay_[4] = scene_.create_empty(world); // UI_AttachStatusTextOverlay
    overlay_[4]->callback = [this] { top_bar_.draw_status_texts(); };
    overlay_[5] = scene_.create_empty(world); // UI_AddLayer3Object
    overlay_[5]->callback = [this] { prims_.draw_layer(3); };
}

void Help::remove_overlay_objects()
{
    for (Handle& h : overlay_)
        Scene::unregister(h);
    Scene::unregister(panels_object_);
    Scene::unregister(render_object_);
    Scene::unregister(empty_object_);
}

// ---- the drawing ----

void Help::draw_panels()
{
    // HelpUI_DrawPanels (0x4a52e0): the text's panel, the scroll bar's (once the
    // opening is past 0.2), the topics' and the back button's, faded in with the
    // opening; then the scroll bar
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float p = F(kOpenProgress) / F(kOpenProgressMax);
    const float k = 1.0f - p;
    I(0x8f6e78) = 0x27f; // g_UILaserBox_OriginX
    I(0x8f6e74) = 0x1df; // g_UILaserBox_OriginY
    const float out_a = k * 225.0f + 30.0f, fill_a = k * 155.0f + 100.0f;
    const auto panel = [&](int n, float x, float y, float w, float h) {
        const float b = F(kPanelBright + static_cast<uint32_t>(n) * 4);
        prims_.set_panel(n, kPanels, x, y, w, h, false, {0, b * 54.0f, b * 90.0f, fill_a}, {0, b * 90.0f, b * 130.0f, out_a},
                         0.005f, 0.005f); // 0x3ba3d70a
    };
    const auto fi = [](int v) { return static_cast<float>(v); };
    panel(0, fi(I(kTextPanelX)), fi(I(kTextPanelY)), fi(I(kTextPanelW)), fi(I(kTextPanelH)));
    if (0.2 < static_cast<double>(p))
        panel(1, 612.0f, fi(I(kScrollbarTop) - 1), 16.0f, 386.0f);
    panel(2, fi(I(kTopicPanelX)), fi(I(kTopicPanelY)), fi(I(kTopicPanelW)), fi(I(kTopicPanelH)));
    panel(3, 24.0f, 401.0f, 122.0f, 25.0f);
    draw_scrollbar();
}

void Help::draw_scrollbar()
{
    // HelpUI_DrawScrollbar (0x4a5090): the thumb grows or shrinks 20 and moves 15 (135
    // while dragged) a frame toward its place, and glows while dragged
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float k = 1.0f - F(kOpenProgress) / F(kOpenProgressMax);
    const int lines = I(topic_rec(I(kTopic)) + 0x138);
    int len, off;
    if (lines < 0x25) {
        len = 0x183;
        off = 0;
    } else {
        len = 0x366c / lines;
        off = ((0x183 - len) * I(kFirstLine)) / (lines - 0x24);
    }
    int32_t& tl = I(kThumbLength);
    if (tl < len) {
        tl += 0x14;
        if (len < tl)
            tl = len;
    } else if (len < tl) {
        tl -= 0x14;
        if (tl < len)
            tl = len;
    }
    int32_t& to = I(kThumbOffset);
    const int drag = m.at<uint8_t>(kThumbDragging);
    if (to < off) {
        to += 0xf + drag * 0x78;
        if (off < to)
            to = off;
    } else if (off < to) {
        to += drag * -0x78 - 0xf;
        if (to < off)
            to = off;
    }
    float& glow = F(kThumbGlow);
    if (!drag) {
        if (0.0f < glow) {
            glow = static_cast<float>(static_cast<double>(glow) - 0.1);
            if (glow < 0.0f)
                glow = 0.0f;
        }
    } else if (glow < 1.0f) {
        glow = static_cast<float>(static_cast<double>(glow) + 0.1);
        if (1.0f < glow)
            glow = 1.0f;
    }
    int h = tl;
    const int top = I(kScrollbarTop);
    if (0x1c5 < top + tl - 4 + to)
        h = (0x1c9 - top) - to;
    const int y = top + to;
    I(kThumbY) = y;
    I(kThumbHeight) = h - 3;
    const float g = glow * 12.0f;
    prims_.panel(0x265, y, 0xe, h - 3, static_cast<uint32_t>(ftol(g)), static_cast<uint32_t>(ftol(g + 54.0f)),
                 static_cast<uint32_t>(ftol(g + 90.0f)), ftol(k * 155.0f + 100.0f), static_cast<uint32_t>(ftol(g)),
                 static_cast<uint32_t>(ftol(g + 90.0f)), static_cast<uint32_t>(ftol(g + 130.0f)), ftol(k * 225.0f + 30.0f), false);
}

void Help::render_callback()
{
    // HelpUI_RenderCallback (0x4a5580): once open, in the text's viewport: the title,
    // the topics (a click opens one), the open topic's subtopics (a click scrolls to
    // it), the text from the first line with its tags, the pictures
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float p = F(kOpenProgress) / F(kOpenProgressMax);
    // the text panel's laser box from the bottom right corner, the topics' from the
    // top left, in 0x4c grey; the sparks from the first frame on (also once open)
    I(0x8f6e78) = 0x27f; // g_UILaserBox_OriginX
    I(0x8f6e74) = 0x1df;
    if (p != 1.0f && p != 0.0f)
        ui_laser_box(game_, draw_, assets_, I(kTextPanelX), I(kTextPanelY), I(kTextPanelW), I(kTextPanelH), 0x4c, 0x4c, 0x4c, p);
    I(0x8f6e78) = 0;
    I(0x8f6e74) = 0;
    if (p != 1.0f && p != 0.0f)
        ui_laser_box(game_, draw_, assets_, I(kTopicPanelX), I(kTopicPanelY), I(kTopicPanelW), I(kTopicPanelH), 0x4c, 0x4c, 0x4c, p);
    if (p != 0.0f)
        ui_spark_draw(game_, draw_);
    if (!B(kFullyOpen) || B(kClosing))
        return;
    const int sw = I(kScreenW), sh = I(kScreenH);
    I(kVpLeft) = ((sw - 1) * I(kTextClipLeft)) / 0x27f;
    I(kVpRight) = ((sw - 1) * I(kTextClipRight)) / 0x27f;
    I(kVpTop) = ((sh - 1) * I(kTextClipTop)) / 0x1df;
    I(kVpBottom) = ((sh - 1) * I(kTextClipBottom)) / 0x1df;
    I(kVpWidth) = I(kVpRight) - I(kVpLeft) + 1;
    I(kVpHeight) = I(kVpBottom) - I(kVpTop) + 1;
    text_.draw(game_.text.get(1, 2, 1).c_str(), 0x52, 0x19a, 10, 2, 7, 2);
    const int mx = I(kMouseX), my = I(kMouseY), lx = I(kTopicListX), ch2 = I(kCharHeight2);
    const auto over = [&](int y) { return lx <= mx && mx <= lx + 0x76 && y - 3 < my && my <= ch2 + 4 + y; };
    const auto clicked = [&](int y) { return over(y) && B(kLeftDown) && !B(kHoverLocked) && B(kPressed); };
    const auto height = [&](int l) { return I(line_rec(l) + 0x10); };
    I(kTopicRowY) = I(kTopicListY);
    for (int t = 0; t < I(kTopicCount); t++) {
        const int y = I(kTopicRowY);
        const uint32_t trec = topic_rec(t);
        if (clicked(y)) {
            I(kTopic) = t;
            I(kLastTopic) = t;
            load_topic();
        }
        const std::string name = mem_cstr(m, trec, 0x32);
        if (t == I(kTopic)) {
            text_.draw(name.c_str(), lx, y, I(trec + 0x134), 2, 4, 2);
            I(kTopicRowY) += I(kTopicRowStep);
            I(kSubtopicBaseY) = I(kTopicRowY);
            const uint32_t rec = topic_rec(I(kTopic));
            for (int s = 0; s < I(rec + 0x140); s++) {
                if (clicked(I(kTopicRowY))) {
                    // the line of the subtopic's <SUBTOPIC> mark; a subtopic near the end
                    // puts the last panel's height of lines on screen (the topic panel's
                    // height, not the text's)
                    int found = -1, line = 0, at = -1;
                    const int lines = I(rec + 0x138);
                    const char* text = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
                    I(kSubtopic) = s;
                    bool hit = false;
                    if (lines != 0) {
                        do {
                            if (found == s) {
                                hit = true;
                                break;
                            }
                            const char* q = text + I(line_rec(line) + 8);
                            for (char c = *q; c != '\r' && found != s; c = *++q) {
                                if (std::strncmp(q, "<SUBTOPIC>", 10) == 0) {
                                    q += 9;
                                    found++;
                                }
                            }
                            line++;
                        } while (line != lines);
                    }
                    if (hit || found == s)
                        at = line - 1;
                    int sum = 0;
                    for (int l = at; l < lines; l++)
                        sum += height(l);
                    I(kSubtopicLine) = at;
                    if (sum < I(kTopicPanelH)) {
                        I(kSubtopicLine) = lines - 1;
                        for (;;) {
                            sum = 0;
                            for (int l = I(kSubtopicLine); l < lines; l++)
                                sum += height(l);
                            if (I(kTopicPanelH) <= sum || I(kSubtopicLine) < 1)
                                break;
                            I(kSubtopicLine)--;
                        }
                    }
                }
                const uint32_t sname = rec + 0x144 + static_cast<uint32_t>(s) * 0x38;
                const int colour = (s == I(kSubtopic) || (over(I(kTopicRowY)) && !B(kHoverLocked))) ? 0x25 : 1;
                text_.draw(mem_cstr(m, sname, 0x34).c_str(), I(kSubtopicX), I(kSubtopicRowStep) * s + I(kSubtopicBaseY),
                           I(rec + 0x178 + static_cast<uint32_t>(s) * 0x38), 2, 4, colour);
                I(kTopicRowY) += I(kTopicRowStep);
            }
        } else {
            I(kTopicRowY) += I(kTopicRowStep);
            const int colour = (over(y) && !B(kHoverLocked)) ? 2 : 0x22;
            text_.draw(name.c_str(), lx, y, I(trec + 0x134), 2, 4, colour);
        }
    }
    bool more = true;
    if (I(kTopic) != -1) {
        const uint32_t rec = topic_rec(I(kTopic));
        int l = I(kFirstLine);
        if (I(kSubtopicLine) != -1 && I(kSubtopic) != -1)
            l = I(kSubtopicLine);
        I(kCurColour) = I(line_rec(l));
        I(kCurFont) = I(line_rec(l) + 4);
        I(kCanScrollDown) = 0;
        I(kLinesDrawn) = 0;
        I(kFirstLine) = l;
        const char* text = reinterpret_cast<const char*>(m.ptr(kText, 0x10000));
        int y = I(kTextTop);
        bool ended = false;
        if (I(kTextTop) < I(kTextBottom)) {
            do {
                if (I(rec + 0x138) - 1 <= l) {
                    if (y < I(kTextBottom))
                        ended = true;
                    break;
                }
                I(kLineDone) = 0;
                I(kLineColumn) = 0;
                int pos = I(line_rec(l) + 8);
                do {
                    I(kTagFound) = 0;
                    I(kTagPicture) = -1;
                    parse_tag_at(pos);
                    if (I(kTagFound) == 1)
                        pos += 3 + I(kTagLength);
                    int n = 0, e = pos;
                    for (char c = text[pos]; c != '\r' && c != '<' && e < I(rec + 0x13c); c = text[++e])
                        n++;
                    if (text[e] == '\r')
                        I(kLineDone) = 1;
                    if (n != 0) {
                        const int font = I(kCurFont);
                        const std::string s(text + pos, static_cast<std::size_t>(n));
                        text_.draw(s.c_str(), I(kCharWidth + static_cast<uint32_t>(font) * 4) * I(kLineColumn) + 0xb2, y, n, font, 4,
                                   I(kCurColour));
                        pos += n;
                        I(kLineColumn) += n;
                    }
                } while (I(kLineDone) != 1);
                l++;
                y += I(kCharHeight + static_cast<uint32_t>(I(kCurFont)) * 4) + I(kLineGap);
                I(kLinesDrawn)++;
            } while (y < I(kTextBottom));
        }
        if (!ended)
            I(kCanScrollDown) = 1;
        more = !ended;
    }
    (void)more;
    draw_pictures_above(I(kFirstLine));
    draw_visible_pictures(I(kFirstLine));
    I(kVpLeft) = 0;
    I(kVpTop) = 0;
    I(kVpRight) = (sw * 0x27f - 0x27f) / 0x27f;
    I(kVpBottom) = (sh * 0x1df - 0x1df) / 0x1df;
    I(kVpWidth) = I(kVpRight) + 1;
    I(kVpHeight) = I(kVpBottom) + 1;
}

void Help::draw()
{
    // HelpUI_Draw (0x4a5f40): the screen it came from (the capture) tinted with the
    // opening, the scene (its objects draw the panels, the lists and the text), the
    // panels' effect lines. (The topic panel's lines take the scroll bar panel's
    // brightness: the original reads 0x941ef4 for both.)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!built_)
        return;
    const float k = 1.0f - F(kOpenProgress) / F(kOpenProgressMax);
    B(kSceneDrawn) = 1;
    if (B(kReleased))
        B(kThumbDragging) = 0;
    top_bar_.draw_overlay_panels(prims_); // UI_DrawOverlayPanels(1 - progress)
    int c = ftol(F(kOpenProgress) / F(kOpenProgressMax) * 128.0f);
    if (0x80 < c)
        c = 0x80;
    const uint32_t tint = (static_cast<uint32_t>(-(c + 1)) << 16) | (static_cast<uint32_t>(0xff - c) << 8) |
                          static_cast<uint32_t>(0xff - c) | 0xff000000u;
    draw_.fullscreen(0x35, tint); // UIImage_DrawFullscreen(0x35)
    scene_.render(false);
    if (!B(0x6ca1f8) || B(kClosing)) // g_UIPanel_Effects
        return;
    const int fill_a = ftol(k * 155.0f + 100.0f);
    const float t = static_cast<float>(std::fmod(static_cast<double>(F(kPanelsTime)), 1.0));
    const auto bright = [&](int n) { return F(kPanelBright + static_cast<uint32_t>(n) * 4); };
    const auto line = [&](int n, int x, int y, int w, int h, float tt, int kind) {
        prims_.draw_polygon(x, y, w, h, 0, ftol(bright(n) * 54.0f), ftol(bright(n) * 90.0f), fill_a, tt, kind);
    };
    line(0, I(kTextPanelX), I(kTextPanelY), I(kTextPanelW), I(kTextPanelH), t, 0);
    line(1, I(kTopicPanelX), I(kTopicPanelY), I(kTopicPanelW), I(kTopicPanelH), t, 0);
    if (F(kFlash) != 0.0f)
        line(0, I(kTextPanelX), I(kTextPanelY), I(kTextPanelW), I(kTextPanelH), 1.0f - F(kFlash), I(kFlashKind));
    if (F(kFlash + 4) != 0.0f)
        line(1, I(kTopicPanelX), I(kTopicPanelY), I(kTopicPanelW), I(kTopicPanelH), 1.0f - F(kFlash + 4), I(kFlashKind + 4));
}

} // namespace ig2::ui
