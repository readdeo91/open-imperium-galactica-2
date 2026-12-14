#include "core/notify.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/text.h"

#include <cstdlib>
#include <cstring>

namespace ig2 {

namespace {
constexpr uint32_t kQueue0 = 0xa9d8c8;   // g_StatusBar_Queue0 (entry k at + k * 0x40)
constexpr uint32_t kQueueCount = 0xa9dc54; // g_StatusBar_QueueCount
constexpr uint32_t kBarText = 0xa9dc5c;  // g_StatusBar_Text
constexpr uint32_t kLines0 = 0xa9d608;   // g_MessageList_Lines (entry k at + k * 0x40)
constexpr uint32_t kLineCount = 0xa9dc58; // g_MessageList_Count

// the uzenet.txt line numbered id, from column 5; false when there is none
bool message_line(Game& game, int id, std::string& out)
{
    const auto bytes = game.data.read("text\\uzenet.txt"); // TextFile_Open adds "text\"
    if (!bytes)
        return false;
    const auto lines = split_text_lines(*bytes);
    if (lines.empty())
        return false;
    // read until a line's number is the id or the file ends; then test the last line read
    std::size_t i = 0;
    while (std::atoi(lines[i].c_str()) != id && i + 1 < lines.size())
        i++;
    if (std::atoi(lines[i].c_str()) != id)
        return false;
    out = lines[i].size() > 5 ? lines[i].substr(5) : std::string();
    return true;
}

void fill(std::string& s, const char* mark, const std::string& p)
{
    const auto at = s.find(mark);
    if (at != std::string::npos)
        s = s.substr(0, at) + p + s.substr(at + 2);
}

// String_FixHungarianArticles (0x526570): each 0x95 (then each 0xb0) marks where the
// article "a" becomes "az": the marker goes, and when the first character after it
// (past spaces, and '~' with the character after it) is not one of the consonants
// "BCDFGHJKLMNPQRSTVWXYZbcdfghjklmnpqrstvwxyz", 'z' (for 0xb0 'Z') takes its place.
// A marker with fewer than two characters after the skipped ones cuts the text there
// (the original assigns the part before it and skips the rest), as in the original.
std::string fix_hungarian_articles(std::string s)
{
    static const std::string consonants = "BCDFGHJKLMNPQRSTVWXYZbcdfghjklmnpqrstvwxyz";
    for (;;) {
        auto pos = s.find('\x95');
        if (pos == std::string::npos)
            pos = s.find('\xb0');
        if (pos == std::string::npos)
            return s;
        std::string r = s.substr(0, pos);
        const std::size_t len = s.size();
        std::size_t i = pos + 1;
        while (i + 1 < len && (s[i] == ' ' || s[i] == '~')) {
            if (s[i] == '~')
                i++;
            i++;
        }
        if (i + 1 < len) {
            if (consonants.find(s[i]) == std::string::npos)
                r += s[pos] != '\x95' ? 'Z' : 'z';
            r += s.substr(pos + 1);
        }
        s = r;
    }
}

void localise(Game& game, std::string& s)
{
    // String_CreateLocalized (0x466540): for g_Language 4 String_FixHungarianArticles
    if (game.mem.at<int32_t>(0x6d2c60) == 4)
        s = fix_hungarian_articles(s);
}
} // namespace

std::string string_create_localized(const Game& game, const std::string& text)
{
    std::string s = text;
    if (game.mem.at<int32_t>(0x6d2c60) == 4)
        s = fix_hungarian_articles(s);
    return s;
}

std::string mem_string(const Game& game, uint32_t address)
{
    std::string s;
    for (uint32_t a = address;; a++) {
        const char c = game.mem.at<char>(a);
        if (!c)
            break;
        s.push_back(c);
    }
    return s;
}

std::string planet_name(const Game& game, int planet)
{
    return mem_string(game, 0x96f520 + static_cast<uint32_t>(planet) * 0x188); // g_PlanetNames_Array
}

std::string item_name(const Game& game, int item)
{
    return mem_string(game, 0x982d38 + static_cast<uint32_t>(item) * 0x114); // g_Item_Name
}

std::string race_name(const Game& game, int empire)
{
    return game.text.get(0x11, 1, empire + 0x21);
}

void add_game_message(Game& game, int id, const std::string& p1, bool urgent, bool now)
{
    std::string s;
    if (!message_line(game, id, s))
        return;
    fill(s, "%1", p1);
    localise(game, s);
    show_notification(game, s, id, urgent, now);
}

void add_game_message2(Game& game, int id, const std::string& p1, const std::string& p2, bool urgent, bool now)
{
    std::string s;
    if (!message_line(game, id, s))
        return;
    fill(s, "%1", p1);
    fill(s, "%2", p2);
    localise(game, s);
    show_notification(game, s, id, urgent, now);
}

void show_notification(Game& game, const std::string& in, int id, bool urgent, bool now)
{
    Memory& m = game.mem;
    if (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198)) // g_TutorialEventActive, g_TutorialWaitClickFlag
        return;
    // strncpy(60), then the 54th byte cleared when the text is longer than 53
    std::string text = in.substr(0, in.find('\0'));
    if (text.size() > 0x35)
        text.resize(0x35);
    const auto put = [&](uint32_t a, const std::string& s) {
        std::memcpy(m.ptr(a, static_cast<uint32_t>(s.size() + 1)), s.c_str(), s.size() + 1);
    };
    const auto move = [&](uint32_t to, uint32_t from) {
        std::memmove(m.ptr(to, 0x40), m.ptr(from, 0x40), 0x40);
    };
    // the message list
    int32_t& lines = m.at<int32_t>(kLineCount);
    if (lines > 9) {
        lines--;
        for (int k = 1; k <= lines; k++)
            move(kLines0 + static_cast<uint32_t>(k) * 0x40, kLines0 + static_cast<uint32_t>(k + 1) * 0x40);
    }
    lines++;
    const uint32_t line = kLines0 + static_cast<uint32_t>(lines) * 0x40;
    put(line, text);
    m.at<uint8_t>(line + 0x3c) = urgent; // g_MessageList_Lines_Urgent_Unused
    // the status bar's queue
    int32_t& count = m.at<int32_t>(kQueueCount);
    bool dup = mem_string(game, kBarText) == text;
    for (int k = 1; k <= count; k++)
        if (mem_string(game, kQueue0 + static_cast<uint32_t>(k) * 0x40) == text)
            dup = true;
    if (dup)
        return;
    if (urgent && count == 10)
        count = 9;
    else if (count > 9)
        return;
    const int new_count = count + 1;
    int slot = new_count;
    if (urgent && count > 0) {
        int k = count;
        do {
            const uint32_t e = kQueue0 + static_cast<uint32_t>(k) * 0x40;
            if (m.at<uint8_t>(e + 0x3c))
                break;
            move(e + 0x40, e);
            slot = k;
            k--;
            count = k;
        } while (k > 0);
    }
    const uint32_t e = kQueue0 + static_cast<uint32_t>(slot) * 0x40;
    count = new_count;
    put(e, text);
    m.at<uint8_t>(e + 0x3c) = urgent;  // g_StatusBar_Queue0_Urgent
    m.at<int32_t>(e + 0x38) = id;      // the message id
    if (!m.at<uint8_t>(0xa9db88) && urgent) // g_StatusBar_TextUrgent
        m.at<char>(kBarText) = 0;
    if (now)
        m.at<char>(kBarText) = 0;
}

} // namespace ig2
