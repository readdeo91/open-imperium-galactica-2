// The section parser of the data files (TextParser_*, Ini_IsSectionHeader):
// colony\TerepLeiro.txt and other "[section]" files with comma-separated values.
//
// Its quirks, kept:
// - lines end at '\r' and the next line starts 2 bytes later (CR LF assumed);
// - a section header matches when the text after '[' (up to ']' or the line end)
//   is a prefix of the wanted name, or the line has '[' but no ']';
// - read_float parses with atoi: "1.5" reads as 1;
// - a value is the run of digits, '.' and '-' (the original copies it into a 32-byte
//   buffer without a bound).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ig2 {

class TextParser {
public:
    explicit TextParser(std::vector<uint8_t> data) : buf_(std::move(data)), open_(true) {}

    bool find_section(const char* name);      // TextParser_FindSection: on success, at the line after the header
    bool next_line();                         // TextParser_NextLine
    bool go_to_line(int line);                // TextParser_GoToLine
    bool read_int(int index, int32_t& out);   // TextParser_ReadInt: the index-th value of the line
    bool read_float(int index, float& out);   // TextParser_ReadFloat (atoi)
    bool read_string(std::string& out);       // TextParser_ReadString: between the first quotes
    int line() const { return line_; }

private:
    bool is_section_header(const char* name) const;
    bool value_start(int& p) const;
    bool read_number(int index, int32_t& out);
    char at(int p) const { return p >= 0 && p < static_cast<int>(buf_.size()) ? static_cast<char>(buf_[static_cast<std::size_t>(p)]) : '\0'; }
    int size() const { return static_cast<int>(buf_.size()); }

    std::vector<uint8_t> buf_;
    bool open_ = false;
    int pos_ = 0;
    int line_ = 0;
};

} // namespace ig2
