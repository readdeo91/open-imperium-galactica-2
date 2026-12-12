// The main string table (g_StringTable, 0x8aad08): text/txt01.txt .. txt19.txt.
//
// GetStringFromID(out, file, group, index) reads entry (file * 11 + group) * 52 +
// index. LoadGameTextFiles (0x494c30) loads files 01-11 and 13-19 at start-up,
// each through LoadTextResource (0x494ae0) and ParseStringForValues (file.c 322).
// Text is kept as the file's bytes (Windows-1250 for Hungarian, 1252 otherwise).
#pragma once

#include "core/archive.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ig2 {

struct ParsedLine {
    int file = 0, group = 0, index = 0; // file 0: a comment or empty line, not stored
    std::string text;
};

// ParseStringForValues on one line, with the original's quirks:
// - chars are signed, so bytes >= 0x80 count as blanks wherever the code skips
//   blanks ("< '!'"), including the trailing ones it strips;
// - after a run of '!', '*' or '#' the next char is dropped unseen (the code
//   expects a blank there);
// - a closing quote is removed only with an opening quote and more than one char
//   after it.
// The original reads on past the end of a line that stops after a number (it skips
// blanks until a non-blank, and the terminator is a blank to it); the port stops at
// the end. No shipped line does this.
ParsedLine parse_text_line(std::string_view line);

// TextFile_ReadLine: a line ends at '\r'; one '\n' after it is skipped. A file of
// bare '\n' line ends is one line. NUL bytes are dropped.
std::vector<std::string> split_text_lines(const std::vector<uint8_t>& data);

class StringTable {
public:
    static constexpr int kFiles = 20, kGroups = 11, kIndexes = 52;

    void load_game_text(const DataFiles& data);     // LoadGameTextFiles' 18 files
    bool load_file(const DataFiles& data, const std::string& name); // LoadTextResource

    // GetStringFromID. Entries never loaded are empty, like the original's
    // default-constructed strings.
    const std::string& get(int file, int group, int index) const;

private:
    // The original indexes one flat array without bounds checks; entries that fall
    // outside it here are dropped. No shipped line does this.
    std::vector<std::string> table_ = std::vector<std::string>(static_cast<std::size_t>(kFiles * kGroups * kIndexes));
};

// The keyed string table (g_StrTab_Keys / g_StrTab_Strings): s_story.txt (table 5),
// s_anims.txt (6), s_races.txt (10), s_stname.txt (0x1d) and s_design.txt (0x3b),
// loaded by StrTab_LoadFile (0x5260e0, routines.c 957) in that order from
// InitializeApplication. Key = table * 0x10000 + number.
class KeyedStrings {
public:
    // InitializeApplication's five files.
    void load_game_text(const DataFiles& data);
    // StrTab_LoadFile(table, file, first). Returns false when the file is missing.
    bool load_file(const DataFiles& data, int table, const std::string& name, bool first);
    // StrTab_GetString: the original's binary search; "" when missing.
    std::string get(int table, int number) const;
    std::size_t size() const { return keys_.size(); }

private:
    std::vector<int32_t> keys_;
    std::vector<std::string> strings_;
};

// One StrTab_LoadFile line: number < 0 means no entry (a comment or empty line).
// The quirks: trailing bytes < ' ' are cut, and chars are signed, so bytes >= 0x80
// at the end go too; no ';' comments after the text; a number not followed by '|'
// or ' ' is taken as 0 (after an assertion, routines.cpp 0x1170).
struct KeyedLine {
    int number = -1;
    std::string text;
};
KeyedLine parse_keyed_line(std::string_view line);

} // namespace ig2
