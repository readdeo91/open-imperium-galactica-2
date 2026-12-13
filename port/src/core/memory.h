// The game's state, kept in the original's data layout.
//
// While the port is being built, the game's global state lives in one image of the
// original's .rdata and .data sections (0x67e000-0xc27380), at the original's
// addresses. Every global has a typed accessor at its address (core/globals.h). This
// keeps each ported function's reads and writes the original's, and lets every
// step be checked byte for byte against the recorder's .data snapshots, with
// differences reported by symbol. Once everything matches, the layout can give way
// to plain structs.
//
// The image starts as the original exe's initialized data (Memory::load_exe), so
// constant tables are exactly the original's; the rest is zero, like the original's
// uninitialized data. Heap objects do not live here.
//
// Fields are accessed through references into the image. Some are unaligned (as in
// the original); the build uses -fno-strict-aliasing.
#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ig2 {

class Memory {
public:
    static constexpr uint32_t kBase = 0x67e000; // .rdata
    static constexpr uint32_t kData = 0x694000; // .data
    static constexpr uint32_t kEnd = 0xc27380;  // end of .data (with uninitialized data)

    Memory() : bytes_(kEnd - kBase, 0) {}

    // Copies the initialized bytes of .rdata and .data from the original exe.
    // Throws when the file is not the expected ig2nt.exe build.
    void load_exe(const std::filesystem::path& exe);

    bool contains(uint32_t addr, uint32_t size = 1) const { return addr >= kBase && addr + size <= kEnd && addr + size >= addr; }

    template <class T> T& at(uint32_t addr) { return *reinterpret_cast<T*>(ptr(addr, sizeof(T))); }
    template <class T> const T& at(uint32_t addr) const { return *reinterpret_cast<const T*>(ptr(addr, sizeof(T))); }
    uint8_t* ptr(uint32_t addr, uint32_t size = 1) { return const_cast<uint8_t*>(std::as_const(*this).ptr(addr, size)); }
    const uint8_t* ptr(uint32_t addr, uint32_t size = 1) const
    {
        if (contains(addr, size))
            return bytes_.data() + (addr - kBase);
        if (addr >= kHeapBase)
            return heap_ptr(addr, size);
        throw std::out_of_range("game memory access outside the data image: " + std::to_string(addr));
    }
    const std::vector<uint8_t>& bytes() const { return bytes_; }

    // The heap arena: blocks the original allocates with malloc and keeps pointers to
    // in game data (battle records, their object arrays and lists). Each block gets a
    // 32-bit address from kHeapBase on, so the original's pointer arithmetic and
    // field offsets carry over; at() and ptr() reach into them. New blocks are zeroed
    // (the original's malloc leaves garbage that its callers overwrite).
    static constexpr uint32_t kHeapBase = 0x20000000;
    uint32_t alloc(uint32_t size);
    uint32_t realloc(uint32_t addr, uint32_t size); // CRT realloc: addr 0 allocates
    void free(uint32_t addr);                       // addr 0: nothing
    std::size_t heap_blocks() const { return heap_.size(); }

private:
    const uint8_t* heap_ptr(uint32_t addr, uint32_t size) const;
    std::vector<uint8_t> bytes_;
    std::map<uint32_t, std::vector<uint8_t>> heap_;
    uint32_t heap_next_ = kHeapBase;
};

// A global of type T at address A.
// A field of a record kept outside the image (fleets, designs, ...): the
// original's layout, read and written in place.
template <class T> T& field(uint8_t* record, std::size_t offset) { return *reinterpret_cast<T*>(record + offset); }

template <class T> struct Var {
    uint32_t addr;
    T& operator()(Memory& m) const { return m.at<T>(addr); }
    const T& operator()(const Memory& m) const { return m.at<T>(addr); }
};

// An array of T from address A (element i at A + i * sizeof(T), or a given stride).
template <class T, uint32_t Stride = sizeof(T)> struct Arr {
    uint32_t addr;
    T& operator()(Memory& m, int i) const { return m.at<T>(addr + static_cast<uint32_t>(i) * Stride); }
    const T& operator()(const Memory& m, int i) const { return m.at<T>(addr + static_cast<uint32_t>(i) * Stride); }
};

// strncpy / strncat as the original's C runtime does them, in the image.
void mem_strncpy(Memory& m, uint32_t dst, const char* src, std::size_t n);
void mem_strncat(Memory& m, uint32_t dst, const char* src, std::size_t n);
std::string mem_cstr(const Memory& m, uint32_t addr, std::size_t max);

} // namespace ig2
