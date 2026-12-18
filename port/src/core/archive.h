// The game's data archives (Data/*.dat) and how it finds a file in them.
//
// An archive is the entries' bytes, then a directory: per entry the name (NUL
// terminated) and five u32 (offset, flag, packed size, size, crc), then the
// archive's folder tag (NUL terminated, e.g. "TEXT"), the entry count and the
// directory's size. An entry whose packed size differs from its size is zlib data.
//
// Lookup (ResolveFilePath, file.c 498): every '/' made '\' first, then "folder\name" (split at the last separator,
// so "colony\gen_maps\0.map" is folder "colony\gen_maps") means the entry `name` in an
// archive tagged `folder`; case does not matter. Archives are mounted in the order
// of Data_MountAllPatches (misc.c ~50305): data\, data\<language>\, data\patch,
// data\patch1..9. Each goes to the front of the list and a lookup takes the first
// that has the file, so later mounts override earlier ones.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ig2 {

class Archive {
public:
    // Reads the directory; throws std::runtime_error on a malformed file.
    explicit Archive(std::filesystem::path path);

    const std::string& tag() const { return tag_; }
    const std::filesystem::path& path() const { return path_; }
    bool has(const std::string& name) const { return find(name) >= 0; }
    std::optional<std::vector<uint8_t>> read(const std::string& name) const;
    std::vector<std::string> names() const;

private:
    struct Entry {
        std::string name;
        uint32_t offset, flag, packed, size, crc;
    };
    int find(const std::string& name) const;

    std::filesystem::path path_;
    std::string tag_;
    std::vector<Entry> entries_;
};

class DataFiles {
public:
    // Mounts the game folder's archives as the original does. `language` is the
    // folder under Data (e.g. "HUN"); empty = the original's "none": the first of
    // ENG, FRA, GER, HUN, ITA, SPA whose text.dat exists.
    void mount_game(const std::filesystem::path& game_dir, std::string language = {});
    // Mounts every *.dat of one folder (sorted by name, case ignored).
    void mount_dir(const std::filesystem::path& dir);
    void mount(const std::filesystem::path& archive);

    // "folder\name" or "folder/name".
    std::optional<std::vector<uint8_t>> read(const std::string& path) const;
    // Archive_EnumReset / Archive_EnumNext (0x493dc0 / 0x493dd0)(tag): the names in
    // every archive tagged `tag` (case ignored), front of the list (the last mounted)
    // first, each archive's entries in its directory's order.
    std::vector<std::string> enum_names(const std::string& tag) const;

    const std::string& language() const { return language_; }

private:
    std::vector<Archive> mounted_; // back = front of the original's list
    std::string language_;
};

std::string lower_ascii(std::string s);

} // namespace ig2
