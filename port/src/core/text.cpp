#include "core/text.h"

#include <cstdio>

namespace ig2 {

static bool blank(char c) { return static_cast<signed char>(c) < '!'; } // NUL and bytes >= 0x80 too
static bool digit(char c) { return c > '/' && c < ':'; }

ParsedLine parse_text_line(std::string_view in)
{
    std::string s(in);
    ParsedLine out;
    // Cut a comment: the last ';' or '"' decides; a ';' after the last quote ends the text.
    for (std::size_t i = s.size(); i-- > 0;) {
        if (s[i] == ';' || s[i] == '"') {
            if (s[i] == ';')
                s.resize(i);
            break;
        }
    }
    while (!s.empty() && blank(s.back()))
        s.pop_back();

    std::size_t i = 0;
    auto at = [&](std::size_t k) { return k < s.size() ? s[k] : '\0'; };
    while (at(i) == ' ')
        i++;
    if (at(i) == ';')
        return out;
    int marks = 0;
    while (at(i) == '!' || at(i) == '*' || at(i) == '#') {
        i++;
        marks++;
    }
    if (marks) {
        i++; // the char after the marks is skipped unseen
        while (i < s.size() && blank(at(i)))
            i++;
    }
    if (at(i) == '\0')
        return out;
    auto number = [&](int& v) {
        v = 0;
        while (digit(at(i)))
            v = v * 10 + (at(i++) - '0');
    };
    auto skip_blanks = [&] {
        while (i < s.size() && blank(at(i)))
            i++;
    };
    number(out.file);
    skip_blanks();
    number(out.group);
    skip_blanks();
    number(out.index);
    if (at(i) == '|')
        i++;
    else
        skip_blanks();
    // (the original asserts here when a number is 0: file.cpp lines 0x2de-0x2e0)
    if (at(i) == '"' && s.size() - i > 1 && s.back() == '"') {
        i++;
        s.pop_back();
    }
    out.text = i < s.size() ? s.substr(i) : std::string();
    return out;
}

std::vector<std::string> split_text_lines(const std::vector<uint8_t>& d)
{
    std::vector<std::string> lines;
    std::size_t p = 0;
    while (p < d.size()) {
        std::string line;
        while (p < d.size() && d[p] != '\r') {
            if (d[p])
                line.push_back(static_cast<char>(d[p]));
            p++;
        }
        if (p < d.size())
            p++; // the '\r'
        if (p < d.size() && d[p] == '\n')
            p++;
        lines.push_back(std::move(line));
    }
    return lines;
}

bool StringTable::load_file(const DataFiles& data, const std::string& name)
{
    // TextFile_Open puts "text\" in front of a name without a folder.
    const bool has_folder = name.find_first_of("\\/") != std::string::npos;
    const auto bytes = data.read(has_folder ? name : "text\\" + name);
    if (!bytes)
        return false;
    for (const auto& l : split_text_lines(*bytes)) {
        const ParsedLine p = parse_text_line(l);
        if (p.file <= 0)
            continue;
        const long idx = (static_cast<long>(p.file) * kGroups + p.group) * kIndexes + p.index;
        if (idx >= 0 && idx < static_cast<long>(table_.size()))
            table_[static_cast<std::size_t>(idx)] = p.text;
    }
    return true;
}

void StringTable::load_game_text(const DataFiles& data)
{
    for (int f = 1; f <= 19; f++) {
        if (f == 12)
            continue; // there is no txt12.txt and the game does not ask for one
        char name[16];
        std::snprintf(name, sizeof name, "txt%02d.txt", f);
        load_file(data, name);
    }
}

const std::string& StringTable::get(int file, int group, int index) const
{
    static const std::string empty;
    const long idx = (static_cast<long>(file) * kGroups + group) * kIndexes + index;
    if (idx < 0 || idx >= static_cast<long>(table_.size()))
        return empty;
    return table_[static_cast<std::size_t>(idx)];
}

KeyedLine parse_keyed_line(std::string_view in)
{
    std::string s(in);
    KeyedLine out;
    while (!s.empty() && static_cast<signed char>(s.back()) < ' ')
        s.pop_back();
    std::size_t i = 0;
    auto at = [&](std::size_t k) { return k < s.size() ? s[k] : '\0'; };
    while (at(i) == ' ')
        i++;
    if (at(i) == ';')
        return out;
    int marks = 0;
    while (at(i) == '!' || at(i) == '*' || at(i) == '#') {
        i++;
        marks++;
    }
    if (marks)
        while (at(i) == ' ')
            i++;
    if (at(i) == '\0')
        return out;
    int n = 0;
    while (digit(at(i)))
        n = n * 10 + (at(i++) - '0');
    if (at(i) == '|')
        i++;
    else if (at(i) == ' ')
        while (at(i) == ' ')
            i++;
    else
        n = 0; // asserts (routines.cpp 0x1170), then goes on with 0
    if (at(i) == '"' && s.size() - i > 1 && s.back() == '"') {
        i++;
        s.pop_back();
    }
    out.number = n;
    out.text = i < s.size() ? s.substr(i) : std::string();
    return out;
}

bool KeyedStrings::load_file(const DataFiles& data, int table, const std::string& name, bool first)
{
    if (first) {
        keys_.clear();
        strings_.clear();
    }
    const bool has_folder = name.find_first_of("\\/") != std::string::npos;
    const auto bytes = data.read(has_folder ? name : "text\\" + name);
    if (!bytes)
        return false;
    for (const auto& l : split_text_lines(*bytes)) {
        const KeyedLine k = parse_keyed_line(l);
        if (k.number < 0)
            continue;
        // (the original asserts when keys do not rise, or past 0x3e6 entries, and
        // stores the entry anyway)
        keys_.push_back(table * 0x10000 + k.number);
        strings_.push_back(k.text);
    }
    return true;
}

void KeyedStrings::load_game_text(const DataFiles& data)
{
    load_file(data, 5, "s_story.txt", true);
    load_file(data, 6, "s_anims.txt", false);
    load_file(data, 10, "s_races.txt", false);
    load_file(data, 0x1d, "s_stname.txt", false);
    load_file(data, 0x3b, "s_design.txt", false);
}

std::string KeyedStrings::get(int table, int number) const
{
    const int32_t key = table * 0x10000 + number;
    const int count = static_cast<int>(keys_.size());
    if (count > 0 && keys_[0] == key)
        return strings_[0];
    int lo = 0, hi = count;
    if (count > 1) {
        do {
            const int mid = (hi + lo) / 2;
            int next_hi = mid;
            if (keys_[static_cast<std::size_t>(mid)] <= key) {
                next_hi = hi;
                lo = mid;
                if (key <= keys_[static_cast<std::size_t>(mid)])
                    return strings_[static_cast<std::size_t>(mid)];
            }
            hi = next_hi;
        } while (lo + 1 < hi);
    }
    return {};
}

} // namespace ig2
