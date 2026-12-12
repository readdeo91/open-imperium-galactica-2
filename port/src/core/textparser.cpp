#include "core/textparser.h"

#include <cstdlib>

namespace ig2 {

bool TextParser::next_line()
{
    if (!open_)
        return false;
    int p = pos_;
    while (p < size() && at(p) != '\r')
        p++;
    if (p == size())
        return false;
    pos_ = p + 2;
    line_++;
    return true;
}

bool TextParser::go_to_line(int target)
{
    if (!open_)
        return false;
    if (target != line_) {
        if (target < line_) {
            pos_ = 0;
            line_ = 0;
        }
        while (line_ != target)
            if (!next_line())
                return false;
    }
    return true;
}

bool TextParser::is_section_header(const char* name) const
{
    if (!open_)
        return false;
    int p = pos_;
    if (p < size()) {
        while (p < size() && at(p) != '[' && at(p) != '\r' && at(p) != ';')
            p++;
        if (p < size() && (at(p) == '\r' || at(p) == ';'))
            return false;
    }
    p++;
    while (p < size()) {
        const auto b = static_cast<uint8_t>(at(p));
        if (b == ']' || b == '\r')
            break;
        // (int)(signed char)name[i] against the unsigned byte: bytes >= 0x80 never match
        if (static_cast<int>(static_cast<signed char>(*name)) != static_cast<int>(b))
            return false;
        p++;
        name++;
    }
    // The original then reads the byte at the end of the buffer; a file that ends
    // inside a header line counts as a header here.
    return true;
}

bool TextParser::find_section(const char* name)
{
    if (!open_)
        return false;
    while (!is_section_header(name))
        if (!next_line())
            return false;
    return next_line();
}

// Moves p to the first char of a value on this line: a digit or '.', or stops at
// '-', '\r' or ';'. False at the end of the buffer.
bool TextParser::value_start(int& p) const
{
    while (p < size()) {
        const char c = at(p);
        if ((c >= '0' && c <= '9') || c == '.')
            break;
        if (c == '-' || c == '\r' || c == ';')
            break;
        p++;
    }
    return p != size();
}

static bool number_char(char c) { return (c > '/' && c < ':') || c == '.' || c == '-'; }

bool TextParser::read_number(int index, int32_t& out)
{
    if (!open_)
        return false;
    int p = pos_;
    if (!value_start(p) || at(p) == '\r' || at(p) == ';')
        return false;
    for (;;) {
        if (index == 0) {
            std::string tok;
            for (int q = p; number_char(at(q)); q++)
                tok.push_back(at(q));
            out = static_cast<int32_t>(std::atoi(tok.c_str()));
            return true;
        }
        while (p < size() && number_char(at(p)))
            p++;
        if (p == size() || at(p) == '\r' || at(p) == ';')
            return false;
        if (!value_start(p) || at(p) == '\r' || at(p) == ';')
            return false;
        index--;
    }
}

bool TextParser::read_int(int index, int32_t& out) { return read_number(index, out); }

bool TextParser::read_float(int index, float& out)
{
    int32_t v = 0;
    if (!read_number(index, v))
        return false;
    out = static_cast<float>(v);
    return true;
}

bool TextParser::read_string(std::string& out)
{
    if (!open_)
        return false;
    int p = pos_;
    while (p < size() && at(p) != '"' && at(p) != '\r' && at(p) != ';')
        p++;
    if (p == size() || at(p) == '\r' || at(p) == ';')
        return false;
    std::string s;
    while (++p < size() && at(p) != '"' && at(p) != '\r')
        s.push_back(at(p));
    if (p == size() || at(p) == '\r')
        return false; // the original leaves the copied chars without a terminator
    out = s;
    return true;
}

} // namespace ig2
