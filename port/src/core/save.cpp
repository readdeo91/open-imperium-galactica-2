#include "core/save.h"

#include "core/game.h"

#include <system_error>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2 {
namespace {

constexpr char kMagic[8] = {'I', 'G', '2', 'P', 'S', 'A', 'V', 0};

// Little-endian fields, as the port only runs on little-endian machines (x86-64,
// ARM64); a length goes before every list and string.
class Writer {
public:
    explicit Writer(const std::filesystem::path& file) : out_(file, std::ios::binary | std::ios::trunc)
    {
        if (!out_)
            throw std::runtime_error("cannot write the save " + file.string());
    }
    void bytes(const void* p, std::size_t n) { out_.write(static_cast<const char*>(p), static_cast<std::streamsize>(n)); }
    void u32(uint32_t v) { bytes(&v, 4); }
    void i32(int32_t v) { bytes(&v, 4); }
    void str(const std::string& s)
    {
        u32(static_cast<uint32_t>(s.size()));
        bytes(s.data(), s.size());
    }
    template <class T> void vec(const std::vector<T>& v) // T: plain bytes (integers, std::array)
    {
        u32(static_cast<uint32_t>(v.size()));
        bytes(v.data(), v.size() * sizeof(T));
    }
    void strings(const std::vector<std::string>& v)
    {
        u32(static_cast<uint32_t>(v.size()));
        for (const auto& s : v)
            str(s);
    }
    void finish(const std::filesystem::path& file)
    {
        out_.close();
        if (!out_)
            throw std::runtime_error("cannot write the save " + file.string());
    }

private:
    std::ofstream out_;
};

class Reader {
public:
    explicit Reader(const std::filesystem::path& file) : in_(file, std::ios::binary), name_(file.string())
    {
        if (!in_)
            throw std::runtime_error("cannot read the save " + name_);
    }
    void bytes(void* p, std::size_t n)
    {
        in_.read(static_cast<char*>(p), static_cast<std::streamsize>(n));
        if (!in_)
            throw std::runtime_error("the save " + name_ + " is cut short");
    }
    uint32_t u32()
    {
        uint32_t v = 0;
        bytes(&v, 4);
        return v;
    }
    int32_t i32()
    {
        int32_t v = 0;
        bytes(&v, 4);
        return v;
    }
    // A count read from the file, refused when it cannot be right (a damaged file
    // would otherwise ask for gigabytes).
    std::size_t count(std::size_t limit)
    {
        const uint32_t n = u32();
        if (n > limit)
            throw std::runtime_error("the save " + name_ + " is damaged");
        return n;
    }
    std::string str()
    {
        std::string s(count(1u << 24), '\0');
        bytes(s.data(), s.size());
        return s;
    }
    template <class T> std::vector<T> vec()
    {
        std::vector<T> v(count((1u << 28) / sizeof(T)));
        bytes(v.data(), v.size() * sizeof(T));
        return v;
    }
    std::vector<std::string> strings()
    {
        std::vector<std::string> v(count(1u << 20));
        for (auto& s : v)
            s = str();
        return v;
    }

private:
    std::ifstream in_;
    std::string name_;
};

// The memory image (5.7 MB, most of it zero) as runs: zeros, then literal bytes.
void write_image(Writer& w, const Memory& m)
{
    const auto& b = m.bytes();
    w.u32(static_cast<uint32_t>(b.size()));
    std::size_t i = 0;
    while (i < b.size()) {
        std::size_t z = i;
        while (z < b.size() && b[z] == 0)
            z++;
        // a literal run ends at 16 zeros in a row (shorter gaps are cheaper inline)
        std::size_t l = z, zeros = 0;
        while (l < b.size() && zeros < 16) {
            zeros = b[l] == 0 ? zeros + 1 : 0;
            l++;
        }
        if (zeros == 16)
            l -= 16;
        w.u32(static_cast<uint32_t>(z - i));
        w.u32(static_cast<uint32_t>(l - z));
        w.bytes(b.data() + z, l - z);
        i = l;
    }
}

void read_image(Reader& r, Memory& m)
{
    const std::size_t size = r.u32();
    if (size != m.bytes().size())
        throw std::runtime_error("the save's memory image is not this build's size");
    uint8_t* p = m.ptr(Memory::kBase, static_cast<uint32_t>(size));
    std::size_t i = 0;
    while (i < size) {
        const std::size_t zeros = r.u32();
        const std::size_t lit = r.u32();
        if (zeros > size - i || lit > size - i - zeros)
            throw std::runtime_error("the save's memory image is damaged");
        std::memset(p + i, 0, zeros);
        r.bytes(p + i + zeros, lit);
        i += zeros + lit;
    }
}

// The header: magic, version, title, date (g_Game_CurrentYear, _Month, _Day).
SaveInfo read_header(Reader& r, const std::filesystem::path& file)
{
    char magic[sizeof kMagic];
    r.bytes(magic, sizeof magic);
    if (std::memcmp(magic, kMagic, sizeof magic) != 0)
        throw std::runtime_error(file.string() + " is not a save of this port");
    if (const uint32_t v = r.u32(); v != kSaveVersion)
        throw std::runtime_error(file.string() + ": save format " + std::to_string(v) + ", this build reads " +
                                 std::to_string(kSaveVersion));
    SaveInfo info;
    info.title = r.str();
    info.year = r.i32();
    info.month = r.i32();
    info.day = r.i32();
    return info;
}

} // namespace

SaveInfo read_save_info(const std::filesystem::path& file)
{
    Reader r(file);
    return read_header(r, file);
}

void save_game(const Game& game, const std::filesystem::path& file, const std::string& title)
{
    // the save folder is made when it is not there yet (--save-dir names a new one)
    if (file.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
    }
    Writer w(file);
    w.bytes(kMagic, sizeof kMagic);
    w.u32(kSaveVersion);
    w.str(title.substr(0, 30)); // the original keeps 30 characters (_strncpy 0x1e)
    w.i32(game.mem.at<int32_t>(0x990458)); // g_Game_CurrentYear
    w.i32(game.mem.at<int32_t>(0x993284)); // g_Game_CurrentMonth
    w.i32(game.mem.at<int32_t>(0x993f08)); // g_Game_CurrentDay
    write_image(w, game.mem);

    w.vec(game.fleets);
    w.vec(game.fleet_units);
    w.u32(static_cast<uint32_t>(game.unit_designs.size()));
    for (const auto& d : game.unit_designs)
        w.vec(d);
    w.u32(static_cast<uint32_t>(game.buildings.size()));
    for (const auto& list : game.buildings) {
        w.u32(static_cast<uint32_t>(list.size()));
        for (const auto& rec : list)
            w.bytes(rec.raw.data(), rec.raw.size());
    }

    w.u32(static_cast<uint32_t>(game.ground_units.size()));
    for (const auto& planet : game.ground_units) {
        // A removed group keeps its object (see PlanetGroundUnits), so every slot
        // with an object is saved, used or not.
        w.u32(static_cast<uint32_t>(planet.units.size()));
        for (const auto& u : planet.units) {
            w.u32(u ? 1 : 0);
            if (!u)
                continue;
            w.bytes(u->raw.data(), u->raw.size());
            w.vec(u->list154);
            w.vec(u->list19c);
            w.vec(u->waypoints);
        }
        w.vec(planet.used);
        w.vec(planet.losses);
        for (const auto* list : {&planet.shots_d4, &planet.shots_dc, &planet.effects_d8}) {
            w.u32(static_cast<uint32_t>(list->size()));
            for (const auto& o : *list)
                w.vec(o);
        }
    }
    w.u32(static_cast<uint32_t>(game.proximity_grids.size()));
    for (const auto& g : game.proximity_grids)
        w.vec(g);

    w.u32(static_cast<uint32_t>(game.colony_surfaces.size()));
    for (const auto& s : game.colony_surfaces) {
        w.bytes(s.raw.data(), s.raw.size());
        w.vec(s.weathers);
    }
    w.u32(static_cast<uint32_t>(game.colony_backgrounds.size()));
    for (const auto& b : game.colony_backgrounds) {
        w.bytes(b.raw.data(), b.raw.size());
        w.vec(b.weathers);
        w.vec(b.times_of_day);
    }

    w.vec(game.heap_slots);
    w.strings(game.mafia_names);
    w.u32(static_cast<uint32_t>(game.diplo_specials.size()));
    for (const auto& s : game.diplo_specials) {
        w.str(s.text38);
        w.str(s.text3c);
        w.strings(s.lines1);
        w.strings(s.lines2);
    }
    w.vec(game.message_animations);
    w.strings(game.info_strings);
    w.u32(static_cast<uint32_t>(game.game_info_texts.size()));
    for (const auto& [id, text] : game.game_info_texts) {
        w.i32(id);
        w.str(text);
    }
    w.u32(static_cast<uint32_t>(game.game_info_active.size()));
    for (const auto& e : game.game_info_active) {
        w.i32(e.id);
        w.str(e.text);
        w.i32(e.value);
    }
    for (const auto& s : game.notice_lines)
        w.str(s);
    w.vec(game.fleet_waypoints);
    const auto pairs = [&w](const std::vector<std::pair<int32_t, int32_t>>& v) {
        w.u32(static_cast<uint32_t>(v.size()));
        for (const auto& [a, b] : v) {
            w.i32(a);
            w.i32(b);
        }
    };
    for (const auto& list : game.story_lists.missions)
        pairs(list);
    pairs(game.story_lists.history);
    pairs(game.story_lists.pending);
    pairs(game.story_lists.viewed);
    pairs(game.story_lists.end_queue);
    pairs(game.story_lists.special);
    w.strings(game.missing);
    w.finish(file);
}

void load_game(Game& game, const std::filesystem::path& file)
{
    Reader r(file);
    read_header(r, file);
    read_image(r, game.mem);

    game.fleets = r.vec<std::array<uint8_t, 0x80>>();
    game.fleet_units = r.vec<std::array<uint8_t, 6>>();
    game.unit_designs.resize(r.count(64));
    for (auto& d : game.unit_designs)
        d = r.vec<std::array<uint8_t, 0x84>>();
    game.buildings.resize(r.count(1024));
    for (auto& list : game.buildings) {
        list.resize(r.count(1u << 16));
        for (auto& rec : list)
            r.bytes(rec.raw.data(), rec.raw.size());
    }

    game.ground_units.resize(r.count(1024));
    for (auto& planet : game.ground_units) {
        planet.units.clear();
        planet.units.resize(r.count(1u << 20));
        for (auto& u : planet.units) {
            if (r.u32() == 0)
                continue;
            u = std::make_unique<GroundUnit>();
            r.bytes(u->raw.data(), u->raw.size());
            u->list154 = r.vec<int32_t>();
            u->list19c = r.vec<int32_t>();
            u->waypoints = r.vec<std::array<int32_t, 2>>();
        }
        planet.used = r.vec<uint8_t>();
        planet.losses = r.vec<std::array<int32_t, 4>>();
        for (auto* list : {&planet.shots_d4, &planet.shots_dc, &planet.effects_d8}) {
            list->resize(r.count(1u << 20));
            for (auto& o : *list)
                o = r.vec<uint8_t>();
        }
    }
    game.proximity_grids.resize(r.count(1024));
    for (auto& g : game.proximity_grids)
        g = r.vec<int8_t>();

    game.colony_surfaces.resize(r.count(1u << 12));
    for (auto& s : game.colony_surfaces) {
        r.bytes(s.raw.data(), s.raw.size());
        s.weathers = r.vec<uint8_t>();
    }
    game.colony_backgrounds.resize(r.count(1u << 12));
    for (auto& b : game.colony_backgrounds) {
        r.bytes(b.raw.data(), b.raw.size());
        b.weathers = r.vec<uint8_t>();
        b.times_of_day = r.vec<uint8_t>();
    }

    game.heap_slots = r.vec<uint32_t>();
    game.mafia_names = r.strings();
    game.diplo_specials.resize(r.count(1u << 16));
    for (auto& s : game.diplo_specials) {
        s.text38 = r.str();
        s.text3c = r.str();
        s.lines1 = r.strings();
        s.lines2 = r.strings();
    }
    game.message_animations = r.vec<uint8_t>();
    game.info_strings = r.strings();
    game.game_info_texts.resize(r.count(1u << 20));
    for (auto& [id, text] : game.game_info_texts) {
        id = r.i32();
        text = r.str();
    }
    game.game_info_active.resize(r.count(1u << 16));
    for (auto& e : game.game_info_active) {
        e.id = r.i32();
        e.text = r.str();
        e.value = r.i32();
    }
    for (auto& s : game.notice_lines)
        s = r.str();
    game.fleet_waypoints = r.vec<std::array<uint8_t, 0xc>>();
    const auto pairs = [&r](std::vector<std::pair<int32_t, int32_t>>& v) {
        v.resize(r.count(1u << 20));
        for (auto& [a, b] : v) {
            a = r.i32();
            b = r.i32();
        }
    };
    for (auto& list : game.story_lists.missions)
        pairs(list);
    pairs(game.story_lists.history);
    pairs(game.story_lists.pending);
    pairs(game.story_lists.viewed);
    pairs(game.story_lists.end_queue);
    pairs(game.story_lists.special);
    game.missing = r.strings();
}

} // namespace ig2
