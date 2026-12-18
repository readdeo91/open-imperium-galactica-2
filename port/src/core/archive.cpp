#include "core/archive.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <zlib.h>

namespace ig2 {

std::string lower_ascii(std::string s)
{
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}

static std::vector<uint8_t> read_file(const std::filesystem::path& path)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        throw std::runtime_error("can't open " + path.string());
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

static uint32_t u32(const std::vector<uint8_t>& d, std::size_t at)
{
    if (at + 4 > d.size())
        throw std::runtime_error("archive directory runs past the end");
    return static_cast<uint32_t>(d[at]) | static_cast<uint32_t>(d[at + 1]) << 8 |
           static_cast<uint32_t>(d[at + 2]) << 16 | static_cast<uint32_t>(d[at + 3]) << 24;
}

static std::string cstr(const std::vector<uint8_t>& d, std::size_t& at)
{
    std::string s;
    while (at < d.size() && d[at])
        s.push_back(static_cast<char>(d[at++]));
    if (at >= d.size())
        throw std::runtime_error("archive name runs past the end");
    at++;
    return s;
}

Archive::Archive(std::filesystem::path path) : path_(std::move(path))
{
    const auto d = read_file(path_);
    if (d.size() < 8)
        throw std::runtime_error(path_.string() + ": too short for an archive");
    const uint32_t dirsize = u32(d, d.size() - 4);
    const uint32_t count = u32(d, d.size() - 8);
    if (dirsize > d.size())
        throw std::runtime_error(path_.string() + ": bad directory size");
    std::size_t at = d.size() - dirsize;
    for (uint32_t i = 0; i < count; i++) {
        Entry e;
        e.name = cstr(d, at);
        e.offset = u32(d, at);
        e.flag = u32(d, at + 4);
        e.packed = u32(d, at + 8);
        e.size = u32(d, at + 12);
        e.crc = u32(d, at + 16);
        at += 20;
        entries_.push_back(std::move(e));
    }
    tag_ = cstr(d, at);
}

int Archive::find(const std::string& name) const
{
    const std::string want = lower_ascii(name);
    for (std::size_t i = 0; i < entries_.size(); i++)
        if (lower_ascii(entries_[i].name) == want)
            return static_cast<int>(i);
    return -1;
}

std::vector<std::string> Archive::names() const
{
    std::vector<std::string> out;
    for (const auto& e : entries_)
        out.push_back(e.name);
    return out;
}

std::optional<std::vector<uint8_t>> Archive::read(const std::string& name) const
{
    const int i = find(name);
    if (i < 0)
        return std::nullopt;
    const Entry& e = entries_[static_cast<std::size_t>(i)];
    std::ifstream f(path_, std::ios::binary);
    std::vector<uint8_t> packed(e.packed);
    f.seekg(e.offset);
    f.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
    if (!f)
        throw std::runtime_error(path_.string() + ": can't read " + e.name);
    if (e.packed == e.size)
        return packed;
    std::vector<uint8_t> out(e.size);
    z_stream z{};
    if (inflateInit(&z) != Z_OK)
        throw std::runtime_error("inflateInit failed");
    z.next_in = packed.data();
    z.avail_in = static_cast<uInt>(packed.size());
    z.next_out = out.data();
    z.avail_out = static_cast<uInt>(out.size());
    const int r = inflate(&z, Z_FINISH);
    const uLong got = z.total_out;
    inflateEnd(&z);
    if ((r != Z_STREAM_END && r != Z_BUF_ERROR) || got != e.size)
        throw std::runtime_error(path_.string() + ": can't unpack " + e.name);
    return out;
}

void DataFiles::mount(const std::filesystem::path& archive) { mounted_.emplace_back(archive); }

void DataFiles::mount_dir(const std::filesystem::path& dir)
{
    if (!std::filesystem::is_directory(dir))
        return;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (e.is_regular_file() && lower_ascii(e.path().extension().string()) == ".dat")
            files.push_back(e.path());
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return lower_ascii(a.filename().string()) < lower_ascii(b.filename().string());
    });
    for (const auto& f : files)
        mount(f);
}

// A folder under `parent` whose name matches `name` with case ignored.
static std::filesystem::path child_nocase(const std::filesystem::path& parent, const std::string& name)
{
    if (std::filesystem::is_directory(parent))
        for (const auto& e : std::filesystem::directory_iterator(parent))
            if (lower_ascii(e.path().filename().string()) == lower_ascii(name))
                return e.path();
    return parent / name;
}

void DataFiles::mount_game(const std::filesystem::path& game_dir, std::string language)
{
    const auto data = child_nocase(game_dir, "data");
    if (language.empty()) {
        for (const char* l : {"ENG", "FRA", "GER", "HUN", "ITA", "SPA"}) {
            const auto d = child_nocase(data, l);
            if (std::filesystem::exists(child_nocase(d, "text.dat"))) {
                language = l;
                break;
            }
        }
    }
    language_ = language;
    mount_dir(data);
    if (!language.empty())
        mount_dir(child_nocase(data, language));
    mount_dir(child_nocase(data, "patch"));
    for (int i = 1; i <= 9; i++)
        mount_dir(child_nocase(data, "patch" + std::to_string(i)));
}

std::optional<std::vector<uint8_t>> DataFiles::read(const std::string& given) const
{
    // ResolveFilePath turns every '/' into '\\' first (ConvertPathSeparator): the
    // exe's folder strings are written "vector/colony/", the archives' tags
    // "vector\\COLONY"
    std::string path = given;
    for (char& c : path)
        if (c == '/')
            c = '\\';
    const auto slash = path.find_last_of("\\/"); // the original splits at the last separator
    const std::string folder = lower_ascii(slash == std::string::npos ? std::string() : path.substr(0, slash));
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    for (auto it = mounted_.rbegin(); it != mounted_.rend(); ++it)
        if (lower_ascii(it->tag()) == folder)
            if (auto d = it->read(name))
                return d;
    return std::nullopt;
}

std::vector<std::string> DataFiles::enum_names(const std::string& tag) const
{
    std::vector<std::string> out;
    const std::string t = lower_ascii(tag);
    for (auto it = mounted_.rbegin(); it != mounted_.rend(); ++it)
        if (lower_ascii(it->tag()) == t)
            for (std::string& n : it->names())
                out.push_back(std::move(n));
    return out;
}

} // namespace ig2
