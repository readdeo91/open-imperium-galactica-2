// The messages screen's text engine: the message's files (uzenetek\msgNNNN.txt, the
// menu of steps and answers, and uzenetek\txtNNNN.txt, the blocks of text), the
// blocks added to the text on show (g_MessageText, wrapped at 0x36 columns, with
// "|C" speaker marks and "~x" styles), and the answers. misc.c ≈ 79800-81470.
#include "ui/messages.h"

#include "core/campaign.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/notify.h"
#include "core/story.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

constexpr uint32_t kMenu = 0x9e09b4, kMenuLen = 0x6e051c; // g_MessageUI_MenuText
constexpr uint32_t kBody = 0x9f62e8, kBodyLen = 0x6e0520; // g_MessageUI_BodyText
constexpr uint32_t kText = 0x9f8c98, kTextLen = 0x6defd4; // g_MessageText
constexpr uint32_t kReadPos = 0x9f3ac4;                   // g_MessageText_ReadPos
constexpr uint32_t kLineInLen = 0x9f8a14, kLineOutLen = 0x9f8a20;
constexpr uint32_t kExpanded = 0x9f8c24; // g_MessageText_Expanded
constexpr uint32_t kOpenIndex = 0x9f3af8; // g_StoryMsg_OpenIndex
constexpr uint32_t kStory = 0x9dd468;     // g_StoryMsg_ID, 0x88 a message
constexpr uint32_t kParams = 0x9dd478;    // g_StoryMsg_ParamText: 0x14 a parameter
constexpr uint32_t kReceiver = 0x9f8bf0;  // g_MessageUI_MessageReceiverID
constexpr uint32_t kStatus = 0x9f89fc;    // g_MessageUI_MessageStatus
constexpr uint32_t kAnswer = 0x9f8a80;    // g_MsgAnswer_Number: 0x5c an answer, its text 0x50 before
constexpr uint32_t kAnswerCount = 0x9f3af0;
constexpr uint32_t kSpeaker = 0x9f3af4;   // g_MsgBlock_Speaker
constexpr uint32_t kMapId = 0x9e30dc;     // g_MsgBlock_MapId

int c_atoi(const Memory& m, uint32_t a, int max)
{
    return crt_atoi(mem_cstr(m, a, max).c_str());
}

} // namespace

int Messages::msg_index_of(int id)
{
    const Memory& m = game_.mem;
    const int n = m.at<int32_t>(0x9f3abc); // g_MsgIndex_Count
    int i = 0;
    while (i < n && m.at<int32_t>(0x9e3100 + static_cast<uint32_t>(i) * 0x44) != id) // g_MsgIndex_ID
        i++;
    return i;
}

int Messages::style_colour(char c)
{
    // a "~x" style: x a digit, or a letter of g_MessageText_StyleLetters ("spkfzv ",
    // its space the end: a letter not there takes the space's place); its colour from
    // g_MessageText_StyleColours, -1 the blink (2 or 6)
    const Memory& m = game_.mem;
    int k;
    if (std::isdigit(static_cast<unsigned char>(c))) {
        k = c - '0';
    } else {
        k = 0;
        char l = m.at<char>(0x6defcc);
        if (l != ' ') {
            while (l != c) {
                l = m.at<char>(0x6defcd + static_cast<uint32_t>(k));
                k++;
                if (l == ' ')
                    break;
            }
        }
    }
    int colour = m.at<int32_t>(0x6defb0 + static_cast<uint32_t>(k) * 4);
    if (colour == -1)
        colour = m.at<uint8_t>(0x99c55d) ? 2 : 6; // g_UI_Blink200
    return colour;
}

void Messages::load_message_files()
{
    // MessageUI_LoadMessageFiles (0x4d4dc0): ReadEncryptedTextFile of both (-1 for a
    // file not there); each gets a "\r\n" when it does not end with '\n'
    Memory& m = game_.mem;
    const int id = m.at<int32_t>(kStory + static_cast<uint32_t>(m.at<int32_t>(kOpenIndex)) * 0x88);
    m.at<int32_t>(kReceiver) = id;
    m.at<uint8_t>(0x9f3adc) = 0;
    m.at<uint8_t>(0x9f62e4) = 0;
    char name[32];
    const auto load = [&](const char* fmt, uint32_t name_at, uint32_t buffer, uint32_t len_at) {
        std::snprintf(name, sizeof name, fmt, id);
        for (std::size_t i = 0; i <= std::strlen(name); i++)
            m.at<char>(name_at + static_cast<uint32_t>(i)) = name[i];
        int len = -1;
        if (auto b = game_.data.read(name)) {
            len = static_cast<int>(b->size());
            for (std::size_t i = 0; i < b->size(); i++)
                m.at<uint8_t>(buffer + static_cast<uint32_t>(i)) = (*b)[i];
        }
        if (m.at<char>(buffer + static_cast<uint32_t>(len - 1)) != '\n') {
            m.at<char>(buffer + static_cast<uint32_t>(len)) = '\r';
            m.at<char>(buffer + static_cast<uint32_t>(len + 1)) = '\n';
            len += 2;
        }
        m.at<int32_t>(len_at) = len;
    };
    load("uzenetek/msg%04d.txt", 0x9f3ac8, kMenu, kMenuLen); // g_MessageUI_MenuFileName
    load("uzenetek/txt%04d.txt", 0x9f62d0, kBody, kBodyLen); // g_MessageUI_BodyFileName
}

int Messages::find_menu_step(int step)
{
    // the menu's line starting "%02d" of the step: the position after its line end
    // (and after the empty lines that follow); the search restarts at each line
    // (counting "\r" as two characters)
    Memory& m = game_.mem;
    const int len = m.at<int32_t>(kMenuLen);
    const auto menu = [&](int i) { return m.at<char>(kMenu + static_cast<uint32_t>(i)); };
    char key[12];
    std::snprintf(key, sizeof key, "%02d", step);
    int found = -1, line = 0, p = 0;
    if (0 < len) {
        do {
            if (found != -1)
                break;
            if (menu(p) == key[0] && menu(p + 1) == key[1]) { // _strncmp(.., 2)
                for (;;) {
                    while (p < len && menu(p) != '\r')
                        p++;
                    found = p + 2;
                    m.at<int32_t>(kStatus) = step;
                    if (!(found < len && menu(p + 2) == '\r'))
                        break;
                    p = found;
                }
            }
            line++;
            p = 0;
            int k = 0;
            if (line != 0) {
                do {
                    if (len <= p)
                        break;
                    if (menu(p) == '\r') {
                        k++;
                        p += 2;
                    } else {
                        p++;
                    }
                } while (k != line);
            }
        } while (p < len);
    }
    return found;
}

void Messages::copy_line(uint32_t src, uint32_t dst)
{
    // MessageText_CopyLine (0x4d3740): up to and with the '\n'; "#n#" becomes the
    // message's parameter n (and the character after it is copied with no test)
    Memory& m = game_.mem;
    const uint32_t open = static_cast<uint32_t>(m.at<int32_t>(kOpenIndex));
    int i = 0, o = 0;
    char c = m.at<char>(src);
    for (;;) {
        if (c == '\n') {
            m.at<char>(dst + static_cast<uint32_t>(o)) = m.at<char>(src + static_cast<uint32_t>(i));
            m.at<int32_t>(kLineOutLen) = o + 1;
            m.at<int32_t>(kLineInLen) = i + 1;
            return;
        }
        if (m.at<char>(src + static_cast<uint32_t>(i)) == '#' && m.at<char>(src + static_cast<uint32_t>(i + 2)) == '#') {
            const char k = m.at<char>(src + static_cast<uint32_t>(i + 1));
            i += 3;
            const uint32_t p = kParams + open * 0x88 + static_cast<uint32_t>(k - '0') * 0x14;
            const std::string s = mem_cstr(m, p, 0x100);
            for (std::size_t j = 0; j <= s.size(); j++)
                m.at<char>(dst + static_cast<uint32_t>(o) + static_cast<uint32_t>(j)) = j < s.size() ? s[j] : 0;
            o += static_cast<int>(s.size());
        }
        m.at<char>(dst + static_cast<uint32_t>(o)) = m.at<char>(src + static_cast<uint32_t>(i));
        i++;
        o++;
        c = m.at<char>(src + static_cast<uint32_t>(i));
    }
}

uint32_t Messages::expand_params(uint32_t text, uint32_t message)
{
    // MessageText_ExpandParams (0x4d30e0): "#n#" becomes the message's parameter n;
    // one set to "#=#" gives "(~verror~s)" (and a LogError)
    Memory& m = game_.mem;
    const auto t = [&](int i) { return m.at<char>(text + static_cast<uint32_t>(i)); };
    std::string out;
    const auto put = [&] {
        for (std::size_t j = 0; j <= out.size(); j++)
            m.at<char>(kExpanded + static_cast<uint32_t>(j)) = j < out.size() ? out[j] : 0;
    };
    m.at<char>(kExpanded) = 0;
    if (t(0) == 0)
        return kExpanded;
    int i = 0;
    for (;;) {
        if (t(i + 1) == 0 || t(i + 2) == 0 || t(i) != '#' || t(i + 2) != '#') {
            out.push_back(t(i));
        } else {
            const uint32_t p = message + 0x10 + static_cast<uint32_t>(t(i + 1) - '0') * 0x14;
            const std::string s = mem_cstr(m, p, 0x100);
            out += s == "#=#" ? std::string("(~verror~s)") : s;
            i += 2;
        }
        put();
        i++;
        if (t(i) == 0)
            return kExpanded;
    }
}

void Messages::parse_header(int pos)
{
    // MsgBlock_ParseHeader (0x4d4970): "NN DDDD SS WW #map": the block's number,
    // four unused digits, the speed and the speaker (TE: the talking sender, EN: the
    // player); "#" and a number at column 14: the message's map
    Memory& m = game_.mem;
    const uint32_t b = kBody + static_cast<uint32_t>(pos);
    m.at<int32_t>(0x9fb3d0)++; // g_MsgBlock_ParseCount
    m.at<uint8_t>(0x9f6016) = 0;
    m.at<uint8_t>(0x9e099c) = 0;
    m.at<uint8_t>(0x9f3aee) = 0;
    m.at<uint8_t>(0x9f3d02) = 0;
    m.at<int32_t>(kMapId) = 0;
    const auto strncpy_mem = [&](uint32_t dst, uint32_t src, int n) {
        bool end = false;
        for (int i = 0; i < n; i++) {
            const char c = end ? 0 : m.at<char>(src + static_cast<uint32_t>(i));
            if (c == 0)
                end = true;
            m.at<char>(dst + static_cast<uint32_t>(i)) = c;
        }
    };
    strncpy_mem(0x9f6014, b, 2);     // g_MsgBlock_NumberStr
    strncpy_mem(0x9e0998, b + 3, 4); // g_MsgBlock_DigitsStr
    strncpy_mem(0x9f3aec, b + 8, 2); // g_MsgBlock_SpeedStr
    strncpy_mem(0x9f3d00, b + 11, 2); // g_MsgBlock_SpeakerStr
    if (m.at<char>(b + 14) == '#')
        m.at<int32_t>(kMapId) = c_atoi(m, b + 15, 0x40);
    m.at<int32_t>(0x9f6010) = c_atoi(m, 0x9f6014, 3); // g_MsgBlock_Number
    m.at<int32_t>(0x9e09b0) = c_atoi(m, 0x9e0998, 5); // g_MsgBlock_UnusedDigits
    int32_t& speed = m.at<int32_t>(0x9f8c88);          // g_MsgBlock_Speed
    speed = c_atoi(m, 0x9f3aec, 3);
    if (m.at<int32_t>(0x9fb3c4) != 0) // g_MsgBlock_SpeedOverride
        speed = m.at<int32_t>(0x9fb3c4);
    const char s0 = m.at<char>(0x9f3d00), s1 = m.at<char>(0x9f3d01);
    if (s0 == 'T' && s1 == 'E') {
        // MessageAnims_GetBlockFiles(receiver, number, talk video, wait video, voice,
        // loop voice): the files from the message animations' text
        game_.not_ported("messages screen: a block's animation files (MessageAnims_GetBlockFiles)");
        m.at<uint8_t>(0x9f3add) = 1; // g_MsgBlock_TalkAnimPending
    }
    m.at<float>(0x6defd8) = static_cast<float>(speed) / m.at<float>(0x6def60); // TypeRate = speed / SpeedDivisor
    m.at<int32_t>(kSpeaker) = (s0 == 'E' && s1 == 'N') ? 1 : 2;
}

void Messages::add_line(uint32_t src, uint32_t dst, int at, bool join, bool speaker2)
{
    // MessageText_AddLine (0x4d3230): a line of a block, its "#n#" parameters filled
    // in (between "~f" and "~s" for the sender's lines) and localised, word by word
    // onto the text, a "\r" before a word that would pass column 0x36 (styles take
    // no column, "|C" marks take 3 off). A "-" line (join false) goes on the line
    // before: its last one or two "\r" are taken off and a space put in.
    Memory& m = game_.mem;
    const auto d = [&](int i) -> char& { return m.at<char>(dst + static_cast<uint32_t>(i)); };
    const auto s = [&](int i) { return m.at<char>(src + static_cast<uint32_t>(i)); };
    const uint32_t open = static_cast<uint32_t>(m.at<int32_t>(kOpenIndex));
    const int start = at;
    int back = 0, col = 0;
    bool first = true;
    int i5 = at, i9 = at;
    if (!join && d(at - 1) == '\r') {
        d(at - 1) = 0;
        i5 = at - 1;
        first = false;
        i9 = i5;
        if (d(at - 2) == '\r') {
            d(i5 - 1) = 0;
            i5 = at - 2;
            first = false;
            i9 = i5;
        }
    }
    // the column the text is at: back to the last "\r"
    bool found = false;
    for (;;) {
        at = i9;
        i5--;
        if (i5 < 0)
            break;
        if (d(i5) == '\r') {
            found = true;
            break;
        }
        back++;
        if (d(i5) == '~')
            col--;
        else
            col++;
    }
    if (!found)
        back = at;
    if (d(at - back) == '|')
        col -= 3;
    std::string buf;
    int i = 0;
    for (char c = s(0); c != '\n'; c = s(i)) {
        if (s(i) == '#' && s(i + 2) == '#') {
            const char k = s(i + 1);
            const std::string p = mem_cstr(m, kParams + static_cast<uint32_t>(k - '0') * 0x14 + open * 0x88, 0x100);
            if (p == "#=#") {
                buf += "(~verror~s)"; // LogError(5, "Alias nem volt beallitva ...")
            } else {
                if (speaker2)
                    buf += "~f";
                buf += p;
                if (speaker2)
                    buf += "~s";
            }
            i += 2;
        } else {
            buf.push_back(s(i));
        }
        i++;
    }
    buf = string_create_localized(game_, buf);
    const auto width = [](const std::string& w) {
        int n = 0;
        for (char c : w)
            n += c == '~' ? -1 : 1;
        return n;
    };
    const auto put = [&](const std::string& w) {
        for (std::size_t j = 0; j <= w.size(); j++)
            d(at + static_cast<int>(j)) = j < w.size() ? w[j] : 0;
    };
    for (;;) {
        std::size_t j = 0;
        while (j < buf.size() && buf[j] == ' ')
            j++;
        std::string word;
        while (j < buf.size() && buf[j] != ' ')
            word.push_back(buf[j++]);
        const bool more = j < buf.size(); // the character that ended the word (a space, or the end)
        buf.erase(0, j);
        if (width(word) + 1 + col < 0x36) {
            if (first) {
                first = false;
            } else {
                put(" ");
                col++;
                at++;
            }
            put(word);
            col += width(word);
        } else {
            put("\r");
            at++;
            put(word);
            col = width(word);
        }
        at += static_cast<int>(word.size());
        if (!more) {
            m.at<int32_t>(kLineOutLen) = at - start;
            m.at<int32_t>(kLineInLen) = i + 1;
            return;
        }
    }
}

int Messages::add_block(int number, int from)
{
    // MessageText_AddBlock (0x4d4bb0): from `from`, the next block of the body file
    // whose line starts with the number ("%02d"); its header parsed, a "|C" mark of
    // its speaker, and its "-" / "+" lines added. Returns where the search goes on
    // (g_MessageText_ReadPos), -1 when there is none.
    Memory& m = game_.mem;
    const int len = m.at<int32_t>(kBodyLen);
    const auto body = [&](int i) { return m.at<char>(kBody + static_cast<uint32_t>(i)); };
    char key[12];
    std::snprintf(key, sizeof key, "%02d", number);
    int found = -1, p = from;
    if (p < len) {
        do {
            if (found != -1)
                break;
            if (body(p) == key[0] && body(p + 1) == key[1])
                found = p;
            int q = p;
            for (;;) {
                while (q < len && body(q) != '\r')
                    q++;
                p = q + 2;
                if (!(p < len && body(p) == '\r'))
                    break;
                q = p;
            }
        } while (p < len);
    }
    m.at<int32_t>(kReadPos) = found;
    if (found == -1)
        return -1;
    parse_header(found);
    if (m.at<int32_t>(kMapId) != 0)
        game_.not_ported("messages screen: a message's map (RenderMessageUI)");
    int32_t& tl = m.at<int32_t>(kTextLen);
    const int at = tl;
    m.at<char>(kText + static_cast<uint32_t>(at)) = '|';
    m.at<char>(kText + static_cast<uint32_t>(at + 1)) = 'C';
    m.at<char>(kText + static_cast<uint32_t>(at + 2)) = static_cast<char>(m.at<int32_t>(kSpeaker));
    int q = m.at<int32_t>(kReadPos);
    for (;;) {
        while (q < len && body(q) != '\r')
            q++;
        m.at<int32_t>(kReadPos) = q + 2;
        tl = at + 3;
        if (!(q + 2 < len && body(q + 2) == '\r'))
            break;
        q += 2;
    }
    int32_t& rp = m.at<int32_t>(kReadPos);
    for (char c = body(rp); c == '-' || c == '+'; c = body(rp)) {
        const char n = body(rp + 1);
        rp += n == '\r' || n == ' ' ? 1 : 2;
        add_line(kBody + static_cast<uint32_t>(rp), kText, tl, c != '-', m.at<int32_t>(kSpeaker) == 2);
        tl += m.at<int32_t>(kLineOutLen);
        rp += m.at<int32_t>(kLineInLen);
    }
    return rp;
}

void Messages::add_blocks(int number)
{
    // the callers' loop: every block with the number, in order
    int p = 0;
    do
        p = add_block(number, p);
    while (p != -1);
}

void Messages::load_answers(int pos)
{
    // MessageUI_LoadAnswers (0x4d41e0): the story is told of the step
    // (Story_OnMessageStep, which may set g_StoryMsg_DisabledAnswers); then the "-"
    // lines from `pos`: "- NN SS text": the answer's number, its next step and its
    // text (CopyLine); an answer the story disabled is marked
    Memory& m = game_.mem;
    const int len = m.at<int32_t>(kMenuLen);
    const auto menu = [&](int i) { return m.at<char>(kMenu + static_cast<uint32_t>(i)); };
    int n = 0;
    m.at<int32_t>(0x9f8a18) = 0; // g_StoryMsg_DisabledAnswerCount
    story_on_message_step(game_, m.at<int32_t>(kReceiver), m.at<int32_t>(kStatus));
    if (menu(pos) != '-') {
        m.at<int32_t>(kAnswerCount) = 0;
        return;
    }
    uint32_t rec = kAnswer;
    int q;
    do {
        const char num[3] = {menu(pos + 2), menu(pos + 3), 0};
        const char next[3] = {menu(pos + 5), menu(pos + 6), 0};
        uint8_t disabled = 0;
        for (int j = 0; j < m.at<int32_t>(0x9f8a18); j++)
            if (crt_atoi(num) == m.at<int32_t>(0x9f8ba0 + static_cast<uint32_t>(j) * 4)) // g_StoryMsg_DisabledAnswers
                disabled = 1;
        m.at<uint8_t>(rec + 8) = disabled;
        m.at<int32_t>(rec) = crt_atoi(num);
        m.at<int32_t>(rec + 4) = crt_atoi(next);
        copy_line(kMenu + static_cast<uint32_t>(pos + 8), rec - 0x50);
        n++;
        rec += 0x5c;
        for (;;) {
            q = pos;
            while (q < len && menu(q) != '\r')
                q++;
            pos = q + 2;
            if (!(pos < len && menu(q + 2) == '\r'))
                break;
        }
    } while (menu(q + 2) == '-');
    m.at<int32_t>(kAnswerCount) = n;
}

int Messages::style_at_line(int line)
{
    // MessageText_GetStyleAtLine (0x4d4ae0): the colour at the start of a line: the
    // last "|C" or "~x" of the lines before it (each line found again from the start,
    // a "\r" counted as two characters)
    Memory& m = game_.mem;
    const int len = m.at<int32_t>(kTextLen);
    const auto t = [&](int i) { return m.at<char>(kText + static_cast<uint32_t>(i)); };
    int colour = 1;
    for (int l = 0; l < line; l++) {
        int p = 0, k = 0;
        if (l != 0) {
            do {
                if (len <= p)
                    break;
                if (t(p) == '\r') {
                    k++;
                    p += 2;
                } else {
                    p++;
                }
            } while (k != l);
        }
        if (t(p) != '\r') {
            int q = p + 1;
            char c;
            do {
                if (t(q - 1) == '|')
                    colour = t(q + 1);
                if (t(q - 1) == '~')
                    colour = style_colour(t(q));
                c = t(q);
                q++;
            } while (c != '\r');
        }
    }
    return colour;
}

} // namespace ig2::ui
