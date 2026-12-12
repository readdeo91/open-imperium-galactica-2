#include "core/memory.h"

#include <algorithm>
#include <fstream>

namespace ig2 {

static uint32_t rd32(const std::vector<uint8_t>& d, std::size_t at)
{
    if (at + 4 > d.size())
        throw std::runtime_error("ig2nt.exe: truncated header");
    return static_cast<uint32_t>(d[at]) | static_cast<uint32_t>(d[at + 1]) << 8 | static_cast<uint32_t>(d[at + 2]) << 16 |
           static_cast<uint32_t>(d[at + 3]) << 24;
}

void Memory::load_exe(const std::filesystem::path& exe)
{
    std::ifstream f(exe, std::ios::binary);
    if (!f)
        throw std::runtime_error("can't open " + exe.string());
    const std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    const uint32_t pe = rd32(d, 0x3c);
    if (rd32(d, pe) != 0x4550)
        throw std::runtime_error(exe.string() + ": not a PE file");
    // The build the port follows (exe timestamp 0x3f563b54, as the recordings).
    if (rd32(d, pe + 8) != 0x3f563b54u)
        throw std::runtime_error(exe.string() + ": not the ig2nt.exe build this port follows (timestamp 0x3f563b54)");
    const uint32_t nsec = rd32(d, pe + 4) >> 16;
    const uint32_t opt = rd32(d, pe + 20) & 0xffff;
    const uint32_t image_base = rd32(d, pe + 24 + 28);
    std::fill(bytes_.begin(), bytes_.end(), 0);
    for (uint32_t i = 0; i < nsec; i++) {
        const std::size_t s = pe + 24 + opt + i * 40;
        const uint32_t va = image_base + rd32(d, s + 12);
        const uint32_t raw_size = rd32(d, s + 16);
        const uint32_t raw_ptr = rd32(d, s + 20);
        const uint32_t vsize = rd32(d, s + 8);
        if (va < kBase || va >= kEnd)
            continue;
        const uint32_t n = std::min({raw_size, vsize, kEnd - va});
        if (raw_ptr + n > d.size())
            throw std::runtime_error(exe.string() + ": section runs past the file");
        std::memcpy(bytes_.data() + (va - kBase), d.data() + raw_ptr, n);
    }
}

void mem_strncpy(Memory& m, uint32_t dst, const char* src, std::size_t n)
{
    uint8_t* p = m.ptr(dst, static_cast<uint32_t>(n));
    std::size_t i = 0;
    for (; i < n && src[i]; i++)
        p[i] = static_cast<uint8_t>(src[i]);
    for (; i < n; i++)
        p[i] = 0; // strncpy pads with NULs; no terminator when src has n chars or more
}

void mem_strncat(Memory& m, uint32_t dst, const char* src, std::size_t n)
{
    std::size_t len = 0;
    while (*m.ptr(dst + static_cast<uint32_t>(len)))
        len++;
    std::size_t i = 0;
    for (; i < n && src[i]; i++)
        *m.ptr(dst + static_cast<uint32_t>(len + i)) = static_cast<uint8_t>(src[i]);
    *m.ptr(dst + static_cast<uint32_t>(len + i)) = 0;
}

std::string mem_cstr(const Memory& m, uint32_t addr, std::size_t max)
{
    std::string s;
    for (std::size_t i = 0; i < max; i++) {
        const char c = static_cast<char>(*m.ptr(addr + static_cast<uint32_t>(i)));
        if (!c)
            break;
        s.push_back(c);
    }
    return s;
}

} // namespace ig2
