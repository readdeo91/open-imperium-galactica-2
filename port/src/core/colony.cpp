#include "core/colony.h"

#include "core/game.h"
#include "core/textparser.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace ig2 {

static void put_string(uint8_t* dst, const std::string& s)
{
    std::memcpy(dst, s.data(), s.size());
    dst[s.size()] = 0;
}

void load_colony_terrain(Game& game)
{
    auto bytes = game.data.read("colony\\TerepLeiro.txt");
    if (!bytes)
        throw std::runtime_error("colony\\TerepLeiro.txt is missing"); // the original asserts (colony3d.cpp 0x850)
    TextParser tp(std::move(*bytes));

    game.colony_backgrounds.clear();
    while (tp.find_section("hatter")) {
        ColonyBackground b;
        std::string s;
        int32_t v = 0;
        if (tp.read_string(s))
            put_string(b.raw.data(), s.substr(0, 0x1f));
        tp.next_line();
        for (int i = 0; i < 3; i++)
            if (tp.read_int(i, v))
                std::memcpy(b.raw.data() + 0x20 + 4 * i, &v, 4);
        tp.next_line();
        for (int i = 0; tp.read_int(i, v); i++)
            b.weathers.push_back(static_cast<uint8_t>(v));
        b.raw[0x2c] = static_cast<uint8_t>(b.weathers.size());
        tp.next_line();
        for (int i = 0; tp.read_int(i, v); i++)
            b.times_of_day.push_back(static_cast<uint8_t>(v));
        b.raw[0x34] = static_cast<uint8_t>(b.times_of_day.size());
        tp.next_line();
        game.colony_backgrounds.push_back(std::move(b));
    }

    tp.go_to_line(0);
    game.colony_surfaces.clear();
    while (tp.find_section("felszin")) {
        ColonySurface c;
        c.raw[0] = 0xff;
        std::string s;
        int32_t v = 0;
        float f = 0;
        if (tp.read_int(0, v))
            c.raw[0] = static_cast<uint8_t>(v);
        tp.next_line();
        for (int i = 0; tp.read_int(i, v); i++)
            c.weathers.push_back(static_cast<uint8_t>(v));
        c.raw[8] = static_cast<uint8_t>(c.weathers.size());
        tp.next_line();
        for (std::size_t off : {std::size_t{9}, std::size_t{0x27}, std::size_t{0x45}, std::size_t{0x63}}) {
            if (tp.read_string(s))
                put_string(c.raw.data() + off, s.substr(0, 0x1d));
            tp.next_line();
        }
        if (tp.read_float(0, f))
            c.set<float>(0x84, f);
        c.set<float>(0x84, c.get<float>(0x84) + 110.0f);
        tp.next_line();
        if (tp.read_string(s))
            put_string(c.raw.data() + 0x88, s.substr(0, 0x1d));
        tp.next_line();
        tp.read_string(s); // passability map name: read and dropped
        tp.next_line();
        if (tp.read_int(0, v))
            c.set<int32_t>(0x5bc, v);
        if (tp.read_int(1, v))
            c.set<int32_t>(0x5c0, v);
        tp.next_line();
        tp.read_string(s); // landing zone map name: read and dropped
        tp.next_line();
        game.colony_surfaces.push_back(std::move(c));
    }

    // colony\gen_maps\N.map: grids, a counted list and a height that replaces the
    // text file's (stored as 200 - value).
    for (std::size_t n = 0; n < game.colony_surfaces.size(); n++) {
        char name[64];
        std::snprintf(name, sizeof name, "colony\\gen_maps\\%zu.map", n);
        auto map = game.data.read(name);
        if (!map)
            continue; // the original reads nothing from a missing file
        auto& c = game.colony_surfaces[n];
        std::size_t p = 0;
        auto read = [&](std::size_t off, std::size_t len) {
            const std::size_t k = std::min(len, map->size() - std::min(p, map->size()));
            if (off + k <= c.raw.size())
                std::memcpy(c.raw.data() + off, map->data() + p, k);
            p += k;
        };
        read(0xa6, 0x28a);
        read(0x330, 0x28a);
        read(0x9c8, 0x9c4);
        read(0x138c, 5000);
        read(0x9c4, 4);
        read(0x5c4, static_cast<std::size_t>(c.get<int32_t>(0x9c4)) * 4);
        read(0x84, 4);
        c.set<float>(0x84, -(c.get<float>(0x84) - 200.0f));
    }
    g::NumColonyBackgrounds(game.mem) = static_cast<int32_t>(game.colony_backgrounds.size());
    g::NumColonySurfaces(game.mem) = static_cast<int32_t>(game.colony_surfaces.size());
}

int colony_surface_next_of_type(Game& game, int type)
{
    const int count = static_cast<int>(game.colony_surfaces.size());
    uint8_t& cursor = g::ColonySurface_TypeCursor(game.mem, type);
    int i = cursor;
    bool found = false;
    for (; i < count; i++)
        if (game.colony_surfaces[static_cast<std::size_t>(i)].type() == type) {
            found = true;
            break;
        }
    if (!found) {
        for (i = 0; i < count && game.colony_surfaces[static_cast<std::size_t>(i)].type() != type; i++) {
        }
        // (none at all: the original asserts "i<hanyterep", colony3d.cpp 0x775, and goes on)
    }
    cursor = static_cast<uint8_t>(i + 1 == count ? 0 : i + 1);
    return i == 0x3c ? 0x3f : i;
}

void planet_assign_colony_maps(Game& game)
{
    for (int t = 0; t < 8; t++)
        g::ColonySurface_TypeCursor(game.mem, t) = 0;
    const int count = g::ScenarioNumPlanets(game.mem);
    for (int p = 1; p <= count; p++)
        g::Planet_ColonyMapID(game.mem, p) =
            static_cast<uint8_t>(colony_surface_next_of_type(game, g::Planet_SurfaceType(game.mem, p) - 1));
}

} // namespace ig2
