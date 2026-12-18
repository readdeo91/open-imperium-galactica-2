#include "core/startup.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <strings.h>

namespace ig2 {

void InitConfig::load(const std::filesystem::path& file)
{
    // ParseConfigFile: fgets of at most 499 characters; the control characters at the
    // end cut off (not the first: a line of one character keeps it); a line without
    // '=' is skipped; the 31st entry asserts (MAXCONFIGSTR)
    std::FILE* f = std::fopen(file.string().c_str(), "r");
    if (!f)
        return;
    char line[500];
    while (std::fgets(line, sizeof line, f)) {
        std::size_t n = std::char_traits<char>::length(line) + 1; // the original counts the NUL
        while (n - 1 != 0 && static_cast<signed char>(line[n - 1]) < ' ') {
            line[n - 1] = 0;
            n--;
        }
        std::size_t eq = 0;
        while (line[eq] && line[eq] != '=')
            eq++;
        if (!line[eq])
            continue;
        line[eq] = 0;
        entries.emplace_back(line, line + eq + 1);
        if (entries.size() > 0x1d) {
            std::fclose(f);
            throw std::runtime_error("init/config: more than 30 entries (MAXCONFIGSTR)");
        }
    }
    std::fclose(f);
}

std::string InitConfig::get(const std::string& key, const std::string& def) const
{
    for (const auto& [k, v] : entries)
        if (strcasecmp(k.c_str(), key.c_str()) == 0)
            return v;
    return def;
}

void Registry::load()
{
    values.clear();
    if (file.empty())
        return;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq != std::string::npos)
            values.emplace_back(line.substr(0, eq), line.substr(eq + 1));
    }
}

bool Registry::read(const std::string& name, std::string& out) const
{
    for (const auto& [k, v] : values)
        if (strcasecmp(k.c_str(), name.c_str()) == 0) {
            out = v.substr(0, 0xff); // the original's 256-byte buffer
            return true;
        }
    return false;
}

void Registry::write(const std::string& name, const std::string& value)
{
    if (file.empty())
        return;
    bool found = false;
    for (auto& [k, v] : values)
        if (strcasecmp(k.c_str(), name.c_str()) == 0) {
            v = value;
            found = true;
        }
    if (!found)
        values.emplace_back(name, value);
    std::ofstream out(file, std::ios::trunc);
    for (const auto& [k, v] : values)
        out << k << '=' << v << '\n';
}

namespace {

// String_SkipToNthNumber (0x6584e0): past the first number's start, skip n numbers
// (digits, '.' and '-'), then atoi of the next
int nth_number(const char* s, int n)
{
    auto num = [](char c) { return (c >= '0' && c <= '9') || c == '.' || c == '-'; };
    int i = 0;
    while (s[i] && !num(s[i]))
        i++;
    for (; n != 0; n--) {
        while (num(s[i]))
            i++;
        while (s[i] && !num(s[i]))
            i++;
    }
    std::string digits;
    while (num(s[i]))
        digits += s[i++];
    return std::atoi(digits.c_str());
}

} // namespace

bool read_ig2_ini(Memory& m, const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return false;
    std::vector<char> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const int size = static_cast<int>(buf.size());
    buf.push_back(0); // (the original's buffer has no NUL: its number reads run on)
    const char* p = buf.data();
    // each value: from its column to the '\r'; the next key's column counts from there
    // ("Display driver = " 0x11, "\r\nVideo mode = " +0xf, "\r\nSound driver = "
    // +0x11, "\r\nSampling rate = " +0x12, "\r\nAnimation quality = " +0x16)
    auto copy = [&](int from, uint32_t to, int cap) {
        int n = 0;
        for (int i = from; i < size && p[i] != '\r'; i++, n++)
            if (n < cap)
                m.at<char>(to + static_cast<uint32_t>(n)) = p[i];
        // (the original copies without a limit: a value over 99 characters runs into
        // the next global; the port stops at the 100-byte array's end)
        m.at<char>(to + static_cast<uint32_t>(n < cap ? n : cap)) = 0;
        return n;
    };
    const int driver = copy(0x11, 0x830664, 0x63); // g_Config_DisplayDriver
    const int mode = driver + 0x20;
    const char* mode_text = size > mode ? p + mode : "";
    m.at<int32_t>(0x830658) = nth_number(mode_text, 0); // g_Config_ScreenWidth
    m.at<int32_t>(0x83065c) = nth_number(mode_text, 1); // g_Config_ScreenHeight
    m.at<int32_t>(0x83058c) = nth_number(mode_text, 2); // g_Config_ScreenBPP
    int mode_len = 0;
    for (int i = mode; i < size && p[i] != '\r'; i++)
        mode_len++;
    const int sound = driver + 0x31 + mode_len;
    const int sound_len = copy(sound, 0x8305f4, 0x63); // g_Config_SoundDevice
    const int rate = sound + 0x12 + sound_len;
    const int rate_len = copy(rate, 0x830590, 0x63); // g_Config_SamplingRateText
    const int hz = std::atoi(reinterpret_cast<const char*>(m.ptr(0x830590, 1)));
    m.at<int32_t>(0x830588) = hz; // g_Config_SamplingRate
    if (hz != 44100 && hz != 22050 && hz != 11025)
        throw std::runtime_error("ig2.ini: the sampling rate is not 44100, 22050 or 11025 (the corrupted config file error)");
    const int anim = rate + rate_len + 0x16;
    copy(anim, 0x8306c8, 0x63); // g_Config_AnimQuality
    m.at<uint8_t>(0x6e17f0) = m.at<char>(0x8306c8) == 'H'; // g_Config_AnimQualityHigh: the h_ videos
    return true;
}

} // namespace ig2
