#include "core/original_save.h"

#include "core/ai.h"
#include "core/buildings.h"
#include "core/designs.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/grwar.h"
#include "core/session.h"
#include "core/story.h"

#include <zlib.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace ig2 {
namespace {

// The original's highest save format (0x6a); it reads 0x52 on.
constexpr int32_t kNewestFormat = 0x6a, kOldestFormat = 0x52;

// ReadWriteSaveData (0x526bd0) in mode 1. In a compressed save every block is its
// length (4 bytes, which must be what the reader asks for: the original asserts it)
// and then its bytes; in an uncompressed one only the bytes. A block of no bytes is
// neither read nor written.
class Blocks {
public:
    Blocks(std::vector<uint8_t> data, bool framed, std::string name)
        : d_(std::move(data)), framed_(framed), name_(std::move(name))
    {
    }

    void read(void* dst, int32_t n)
    {
        if (n < 1)
            return;
        // IG2_SAVE_BLOCKS=1 lists every block: its number (from 0, the format's
        // block), where it starts and its length, and the address of one read
        // straight into the memory image.
        static const bool trace = std::getenv("IG2_SAVE_BLOCKS") != nullptr;
        if (trace)
            std::fprintf(stderr, "block %zu at %zu: %d bytes%s\n", index_, pos_, n, to_addr_);
        index_++;
        if (framed_) {
            uint32_t len = 0;
            take(&len, 4);
            if (len != static_cast<uint32_t>(n))
                throw std::runtime_error(name_ + ": a block of " + std::to_string(len) + " bytes at " +
                                         std::to_string(pos_ - 4) + " where the game reads " + std::to_string(n) +
                                         " (save.cpp line 0x41, \"ujh. Hossz\")");
        }
        take(dst, static_cast<std::size_t>(n));
    }
    // A block straight into the memory image.
    void to(Memory& m, uint32_t addr, int32_t n)
    {
        if (n < 1)
            return;
        std::snprintf(to_addr_, sizeof to_addr_, " to 0x%x", addr);
        read(m.ptr(addr, static_cast<uint32_t>(n)), n);
        to_addr_[0] = 0;
    }
    int32_t i32()
    {
        int32_t v = 0;
        read(&v, 4);
        return v;
    }
    std::vector<uint8_t> bytes(int32_t n)
    {
        std::vector<uint8_t> v(n > 0 ? static_cast<std::size_t>(n) : 0);
        read(v.data(), n);
        return v;
    }
    std::string text(int32_t n)
    {
        std::string s(n > 0 ? static_cast<std::size_t>(n) : 0, '\0');
        read(s.data(), n);
        return s;
    }
    std::size_t pos() const { return pos_; }
    std::size_t size() const { return d_.size(); }

private:
    void take(void* dst, std::size_t n)
    {
        if (n > d_.size() - pos_)
            throw std::runtime_error(name_ + " is cut short");
        std::memcpy(dst, d_.data() + pos_, n);
        pos_ += n;
    }
    std::vector<uint8_t> d_;
    std::size_t pos_ = 0;
    std::size_t index_ = 0;
    char to_addr_[24] = "";
    bool framed_;
    std::string name_;
};

std::vector<uint8_t> read_file(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read " + file.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

// The header (ProcessGameSaveLoad, read with g_Save_IsCompressed 0: no lengths);
// returns where the game data starts.
std::size_t parse_header(const std::vector<uint8_t>& f, OriginalSaveInfo& info, const std::string& name)
{
    std::size_t at = 0;
    const auto take = [&](void* dst, std::size_t n) {
        if (n > f.size() - at)
            throw std::runtime_error(name + " is cut short");
        std::memcpy(dst, f.data() + at, n);
        at += n;
    };
    const auto i32 = [&] {
        int32_t v = 0;
        take(&v, 4);
        return v;
    };
    char tag[9], save_name[0x1f];
    take(tag, sizeof tag);
    take(save_name, sizeof save_name);
    info.tag.assign(tag, strnlen(tag, sizeof tag));
    info.name.assign(save_name, strnlen(save_name, sizeof save_name));
    if (info.tag.rfind("VERS", 0) != 0)
        throw std::runtime_error(name + " is not a save of Imperium Galactica II");
    info.version = i32();
    if (info.version > kNewestFormat || info.version < kOldestFormat)
        throw std::runtime_error(name + ": save format " + std::to_string(info.version) +
                                 "; the game reads 82 to 106 (\"Save game version mismatch\")");
    info.year = i32();
    info.month = i32();
    info.day = i32();
    info.clock = i32();
    info.start_day = i32();
    if (info.version > 100) {
        info.player = i32();
        info.race = i32();
    }
    // atoi of the tag from its 5th character: "0002" is 2, a compressed save
    info.compressed = std::atoi(info.tag.c_str() + 4) == 2;
    if (info.compressed) {
        int32_t cs = i32(), ds = i32();
        info.compressed_size = static_cast<uint32_t>(cs);
        info.data_size = static_cast<uint32_t>(ds);
    }
    return at;
}

// GrWar_SerializeUnitGroup (0x42e620) in mode 1, thiscall on a ground unit (group):
// which fields the save has depends on the format and on whether the unit is a
// fortress turret (flag 0x4000000 at +0x188: it keeps fewer).
void read_ground_unit(Game& game, Blocks& b, GroundUnit& u, int32_t version, int32_t planet_id)
{
    const auto rd = [&](std::size_t off, int32_t n) { b.read(u.raw.data() + off, n); };
    const auto flags = [&] { return u.get<uint32_t>(0x188); };
    u.raw[0x125] = 0;
    const bool before_55 = version < 0x55;
    if (!before_55)
        rd(0x188, 4);
    const bool no_turret_flag = before_55 || !(flags() & 0x4000000);
    if (version < 0x4c) {
        u.set<int32_t>(0x10c, 0);
        u.raw[0x104] = 0;
    } else {
        rd(0x10c, 4);
        if (no_turret_flag)
            rd(0x104, 1);
    }
    for (std::size_t o : {0x1b0u, 0x1b4u, 0x23cu, 0x14u, 0xe8u, 0x158u, 0x15cu})
        rd(o, 4);
    if (version < 0x55)
        rd(0x188, 4);
    const bool full = !(flags() & 0x4000000) || version < 0x54; // not a fortress turret
    rd(0x190, 4); // member count
    rd(0x194, 4);
    rd(0x198, 4);
    if (full)
        rd(0x19c, 4); // (the saving game's pointer; replaced below)
    if (version < 0x57) {
        u.set<uint32_t>(0x108, 0x40200000); // 2.5
        u.set<uint32_t>(0x110, 0x3e19999a); // 0.15
        u.set<uint32_t>(0x114, 0x3e99999a); // 0.3
        u.set<uint32_t>(0x118, 0);
    } else if (full) {
        for (std::size_t o : {0x108u, 0x110u, 0x114u, 0x118u})
            rd(o, 4);
    }
    rd(0x1a0, 4);
    rd(0x1a4, 4);
    if (full)
        for (std::size_t o : {0x1a8u, 0x1acu, 0x1b8u, 0x1ccu})
            rd(o, 4);
    rd(0x1d0, 4); // the weapons it has (bits 0..13)
    if (full)
        for (std::size_t o : {0x1e0u, 0x1e4u, 0x1e8u, 0x1ecu})
            rd(o, 4);
    rd(0xc, 4);
    rd(0x10, 4);
    if (full)
        rd(0x12c, 4);
    rd(0x18, 4);
    if (full)
        for (std::size_t o : {0x150u, 0x98u, 0x9cu})
            rd(o, 4);
    rd(0x148, 4);
    if (version < 0x66)
        u.set<int32_t>(0x11c, 1);
    else
        rd(0x11c, 4);
    if (u.get<int32_t>(0x11c) < 0 || u.get<int32_t>(0x11c) > 2)
        u.set<int32_t>(0x11c, 1);
    if (version < 0x5f)
        u.set<int32_t>(0x288, 0);
    else if (full)
        rd(0x288, 4);
    if (version < 0x56)
        u.set<int32_t>(0x120, 3);
    else if (full)
        rd(0x120, 4);
    // Two per-weapon arrays of 14 (from +0xa8 and from +0x1f0); from format 0x55 only
    // the weapons the unit has, in this order of the bits of +0x1d0.
    static constexpr std::size_t kWeaponA[14] = {0xa8, 0xc8, 0xb4, 0xd8, 0xb0, 0xdc, 0xd0,
                                                 0xd4, 0xb8, 0xbc, 0xc0, 0xc4, 0xcc, 0xac};
    static constexpr std::size_t kWeaponB[14] = {0x1f0, 0x210, 0x1fc, 0x220, 0x1f8, 0x224, 0x218,
                                                 0x21c, 0x200, 0x204, 0x208, 0x20c, 0x214, 0x1f4};
    const auto weapons = [&](std::size_t base, const std::size_t (&order)[14]) {
        if (version < 0x51) {
            int32_t v = 0;
            b.read(&v, 4);
            for (std::size_t i = 0; i < 14; i++)
                u.set<int32_t>(base + i * 4, v);
        } else if (version < 0x55) {
            for (std::size_t i = 0; i < 14; i++)
                rd(base + i * 4, 4);
        } else {
            for (int bit = 0; bit < 14; bit++)
                if (u.get<uint32_t>(0x1d0) & (1u << bit))
                    rd(order[bit], 4);
        }
    };
    weapons(0xa8, kWeaponA);
    if (full)
        rd(0xe0, 4);
    rd(0xe4, 4);
    if (full)
        rd(0x1c0, 4);
    for (std::size_t o : {0x1c4u, 0x228u, 0x1c8u, 0x1d4u, 0x1d8u, 0x1dcu})
        rd(o, 4);
    weapons(0x1f0, kWeaponB);
    rd(0x1c, 0x24);
    rd(0x244, 4);
    rd(0x248, 4);
    // the members' hit points (+0x154) and their second list (+0x19c): malloc(count * 4)
    const int32_t members = u.get<int32_t>(0x190);
    u.list154.assign(members > 0 ? static_cast<std::size_t>(members) : 0, 0);
    b.read(u.list154.data(), members * 4);
    u.list19c.assign(members > 0 ? static_cast<std::size_t>(members) : 0, 0);
    b.read(u.list19c.data(), members * 4);
    u.set<uint32_t>(0x154, 0x48454150u); // heap (malloc(0) too gives a block)
    u.set<uint32_t>(0x19c, 0x48454150u);
    rd(0x18c, 4);
    if (full)
        rd(0x138, 4);
    rd(0x146, 1);
    rd(0x13c, 10);
    if (full)
        rd(0x240, 4);
    rd(0x24c, 4);
    if (full) {
        rd(0x250, 1);
        rd(0x254, 4);
        rd(0x258, 4);
    }
    rd(0x25c, 4);
    rd(0x260, 4);
    rd(0x238, 4);
    if (full)
        rd(0x264, 0x18);
    rd(0x130, 1);
    rd(0x134, 4);
    u.set<int32_t>(0x280, planet_id);
    // a fortress or turret building's unit: half the building's width past +0x148
    const int32_t slot = u.get<int32_t>(0x23c);
    if (slot < 0 && slot != 10000 && (flags() & 0x100)) {
        const int type = game.buildings.at(static_cast<std::size_t>(planet_id)).at(static_cast<std::size_t>(-slot)).type();
        u.set<float>(0x14c, static_cast<float>(g::BuildingModel_CellsX(game.mem, type) / 2) + u.get<float>(0x148));
    }
    u.set<uint32_t>(0xe0, 0x3f266666); // 0.65
}

// SaveGroundWarState (0x42de10) in mode 1, thiscall on a planet's ground battle record
// (CleanupPlanetData has emptied it).
void read_ground_war_state(Game& game, Blocks& b, int planet, int32_t version)
{
    auto& m = game.mem;
    const uint32_t r = grwar_battle(planet);
    m.at<uint8_t>(r + 0x8cc) = 0;
    if (version > 0x52) {
        b.to(m, r + 0x8c8, 4);
        b.to(m, r + 0x8cc, 4);
    }
    b.to(m, r + 0x18, 4);
    if (version < 100)
        m.at<int32_t>(r + 0x148) = -1;
    else
        b.to(m, r + 0x148, 4);
    if (m.at<int32_t>(r + 0x18) > 99999)
        throw std::runtime_error("the save is damaged (GrWar.cpp line 0x2c7c: GroupMaxSize)");
    b.to(m, r + 0x180, 4);
    if (m.at<int32_t>(r + 0x180) > 99999)
        throw std::runtime_error("the save is damaged (GrWar.cpp line 0x2c80: TankCount)");
    b.to(m, r + 0xe0, 4);
    b.to(m, r + 0xe4, 4);
    b.to(m, r + 0xe8, 4);
    b.to(m, r + 0x190, 1);
    b.to(m, r + 0x1ec, 0x140);
    b.to(m, r + 0x32c, 1);
    b.to(m, r + 0x184, 1);
    for (uint32_t o : {0x18cu, 0x1a8u, 0x1acu, 0x1b0u, 0x1b4u, 0x1b8u, 0x334u, 0x338u})
        b.to(m, r + o, 4);
    b.to(m, r + 0x33c, 0x4c0);
    b.to(m, r + 0x7fc, 0x90);
    b.to(m, r + 0x88c, 1);
    b.to(m, r + 0x88d, 0x12);
    b.to(m, r + 0x89f, 0x12);
    // The colony battle's shots and attack effects: an array of pointers (malloc(count *
    // 4), a block even for none) and an object per non-null one. The +0xd4 shots keep
    // only +8..+0x34 (+0x34 is 1 before format 0x57).
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    const auto objects = [&](std::vector<std::vector<uint8_t>>& list, uint32_t ptr, uint32_t count_at, std::size_t size) {
        const int32_t n = m.at<int32_t>(r + count_at);
        const std::vector<uint8_t> ptrs = b.bytes(n * 4);
        list.assign(n > 0 ? static_cast<std::size_t>(n) : 0, {});
        for (std::size_t k = 0; k < list.size(); k++) {
            uint32_t p = 0;
            std::memcpy(&p, &ptrs[k * 4], 4);
            if (p == 0)
                continue;
            list[k].assign(size, 0);
            if (ptr == 0xd4) {
                for (std::size_t off = 8; off <= 0x30; off += 4)
                    b.read(&list[k][off], 4);
                if (version < 0x57)
                    list[k][0x34] = 1;
                else
                    b.read(&list[k][0x34], 1);
            } else {
                b.read(list[k].data(), static_cast<int32_t>(size));
            }
        }
        game.heap_pointer(r + ptr, true);
    };
    objects(g.shots_d4, 0xd4, 0xe0, 0x38);
    objects(g.shots_dc, 0xdc, 0xe4, 0x38);
    objects(g.effects_d8, 0xd8, 0xe8, 0x44);

    const int32_t count = m.at<int32_t>(r + 0x180);
    g.used = b.bytes(count);                     // +0x188
    b.bytes(count * 4);                          // +0x330: the saving game's pointers
    g.units.clear();
    g.units.resize(count > 0 ? static_cast<std::size_t>(count) : 0);
    game.heap_pointer(r + 0x188, true);
    game.heap_pointer(r + 0x330, true);
    const int32_t planet_id = m.at<int32_t>(r + 0x18c);
    for (int32_t i = 0; i < count; i++) {
        if (!g.used[static_cast<std::size_t>(i)])
            continue; // (the original keeps the saving game's pointer here)
        auto u = new_ground_unit(game);
        read_ground_unit(game, b, *u, version, planet_id);
        g.units[static_cast<std::size_t>(i)] = std::move(u);
    }
    if (version > 0x4e) {
        b.to(m, r + 0x8d0, 4);
        b.to(m, r + 0x8d4, 4);
    }
}

// A story list of (id, value) pairs: count, then id and value per entry. The original
// grows two heap arrays by one per entry; their pointers are set from the first.
void read_story_pairs(Game& game, Blocks& b, std::vector<std::pair<int32_t, int32_t>>& list, uint32_t count_addr,
                      uint32_t ids_addr, uint32_t values_addr)
{
    auto& m = game.mem;
    list.clear();
    m.at<int32_t>(count_addr) = 0;
    game.heap_pointer(ids_addr, false);
    game.heap_pointer(values_addr, false);
    const int32_t n = b.i32();
    for (int32_t i = 0; i < n; i++) {
        const int32_t id = b.i32();
        const int32_t value = b.i32();
        list.emplace_back(id, value);
        m.at<int32_t>(count_addr) = static_cast<int32_t>(list.size());
        game.heap_pointer(ids_addr, true);
        game.heap_pointer(values_addr, true);
    }
}

// ProcessSaveData (0x526f1b) in mode 1 (a file: g_Save_NetSnapshot is 0).
void read_save_data(Game& game, Blocks& b)
{
    auto& m = game.mem;
    const int32_t version = b.i32();
    if (version > kNewestFormat || version < kOldestFormat)
        throw std::runtime_error("save format " + std::to_string(version) + "; the game reads 82 to 106");
    b.to(m, 0x990458, 4); // g_Game_CurrentYear
    b.to(m, 0x993284, 4); // g_Game_CurrentMonth
    b.to(m, 0x993f08, 4); // g_Game_CurrentDay
    b.to(m, 0x993a14, 4); // g_Game_Clock
    if (version > 0x68)
        b.to(m, 0x993f0c, 4); // g_Game_SimTickCount
    b.to(m, 0x96e44c, 4);     // g_GameStartDay
    b.to(m, 0x712668, 4);     // g_Difficulty
    b.to(m, 0x99660c, 4);     // g_SimTickCount
    if (version > 0x5b) {
        b.to(m, 0x996608, 4);    // g_Scenario_StartTicks
        b.to(m, 0x996594, 0x1e); // g_Scenario_FileName
    }

    // ProcessVersionSpecificSaveData: the diplomacy events
    b.to(m, 0x8aa638, 0xf50); // g_DiplomaticEvents_ID_Array
    b.to(m, 0x83452c, 0x4c);  // g_Diplo_EmpireRandA_Unused
    b.to(m, 0x8a771c, 0x4c);  // g_Diplo_EmpireRandB_Unused
    b.to(m, 0x8a9710, 0x4c);  // g_Diplo_BirthdayMonth
    b.to(m, 0x8a7798, 0x4c);  // g_Diplo_EmpireRandC_Unused
    b.to(m, 0x8a9d10, 0x4c);  // g_Diplo_EmperorAge
    b.to(m, 0x8a9d60, 0x13);  // g_Diplo_BirthdaySent
    b.to(m, 0x8a6c98, 0x34);  // g_Diplomacy_LastMessage
    b.to(m, 0x8a94e8, 0x30);  // g_Diplomacy_LastReply
    b.to(m, 0x8a7700, 4);     // g_DiploSpecialActive_Count (twice)
    b.to(m, 0x8a7700, 4);
    if (version < 0x60)
        b.i32(); // a field older formats had
    b.to(m, 0x6c81c8, 4);    // g_CurrentDiplomaticEventIndex
    b.to(m, 0x6c81cc, 4);    // g_Diplomacy_SavedDword_6c81cc_NeverRead
    b.to(m, 0x834918, 4);    // g_DiplomacyUI_ShownEventCount
    b.to(m, 0x833ad8, 0x960); // g_DiploSpecialActive_Id
    b.to(m, 0x834504, 4);    // g_NumDiplomaticEvents

    b.to(m, 0x9965b3, 1); // g_Feature_DiplomacyEnabled
    b.to(m, 0x98fd60, 1); // g_Feature_TradeEnabled
    b.to(m, 0x9965b2, 1); // g_Feature_EspionageEnabled

    // ProcessUIStateSaveData: the info screen
    for (uint32_t a : {0x96b628u, 0x96db5cu, 0x96b61cu, 0x96b618u, 0x96d8b0u, 0x96dea8u})
        b.to(m, a, 4); // selected stat, chart offset, budget point x/y, detail scroll and lines
    b.to(m, 0x962080, 1); // g_InfoUI_ShowCharts
    b.to(m, 0x96b614, 1); // g_InfoUI_ShowScenarioText
    b.to(m, 0x96dafc, 1); // g_InfoUI_AssetOpen
    for (uint32_t a : {0x966590u, 0x96de94u, 0x96de9cu, 0x96b620u, 0x96714cu, 0x96b624u, 0x96db00u})
        b.to(m, a, 4); // description lines/count, asset list empire, selected asset, scrolls, total
    b.to(m, 0x967150, 0x44c0); // g_InfoUI_ChartHistory
    b.to(m, 0x9620d0, 0x44c0); // g_InfoUI_ChartSmoothed
    b.to(m, 0x96b650, 0x2260); // g_InfoUI_DescriptionLog

    if (version < 0x62)
        std::memset(m.ptr(0x962084, 0x48), 0, 0x48); // g_Empire_BattlesWon
    else
        b.to(m, 0x962084, 0x48);
    // ProcessEmpireSaveData: the research screen's wheel
    b.to(m, 0x6e8044, 4);    // g_ResearchUI_WheelFrontPage
    b.to(m, 0x6e8084, 0x34); // g_ResearchUI_PageLastItem

    // story messages and the message screen
    b.to(m, 0x9dd468, 0x3520); // g_StoryMsg_ID ...
    if (version < 0x5b) {
        std::memset(m.ptr(0x9f601c, 400), 0, 400); // g_StoryMsg_SenderEmpire
    } else if (version < 99) {
        std::memset(m.ptr(0x9f601c, 400), 0, 400);
        b.to(m, 0x9f601c, 4);
    } else {
        b.to(m, 0x9f601c, 400);
    }
    b.to(m, 0x9f3d28, 0x20d0); // g_StoryMsg_AnswerCount ...
    for (uint32_t a : {0x9f8c10u, 0x9f5e00u, 0x9f6004u, 0x9f3d20u})
        b.to(m, a, 4); // g_MessageUI_CurrentMessageID, LastMessageID, MessageCount, MaxMessageCount
    b.to(m, 0x9f8a1c, 1); // g_MessageUI_IsActive
    for (uint32_t a : {0x9f3ae0u, 0x9f3afcu, 0x9f62c8u, 0x9f8bf0u, 0x9f3af8u, 0x9f89fcu})
        b.to(m, a, 4); // display time, category, sender, receiver, g_StoryMsg_OpenIndex, status
    b.to(m, 0x9e09a4, 1); // g_MessageUI_MessageTextPtr (one byte)
    for (uint32_t a : {0x9f8c18u, 0x9e09a0u, 0x9e09a8u, 0x9f6018u, 0x9e30d4u, 0x9f8c14u, 0x9e30d0u})
        b.to(m, a, 4); // g_StoryMsg_NewIndex, timestamp, g_StoryMsg_Count, list scroll, group, priority, flags
    b.to(m, 0x9f8ba0, 0x50); // g_StoryMsg_DisabledAnswers
    b.to(m, 0x9f8a18, 4);    // g_StoryMsg_DisabledAnswerCount
    b.to(m, 0x9f3abc, 4);    // g_MsgIndex_Count
    b.to(m, 0xa9dc54, 4);    // g_StatusBar_QueueCount
    b.to(m, 0xa9dc58, 4);    // g_MessageList_Count
    b.to(m, 0xa9d8c8, (m.at<int32_t>(0xa9dc54) + 1) * 0x40); // g_StatusBar_Queue0
    b.to(m, 0xa9d608, (m.at<int32_t>(0xa9dc58) + 1) * 0x40); // g_MessageList_Lines

    // the story's running missions: (id, data) pairs, in the list of id & 0xff
    for (auto& list : game.story_lists.missions)
        list.clear();
    for (uint32_t i = 0; i < 0x100; i++) {
        m.at<int32_t>(0xba27f8 + i * 0xc) = 0; // g_MissionCounts
        game.heap_pointer(0xba27f0 + i * 0xc, false); // g_MissionLookupTable
        game.heap_pointer(0xba27f4 + i * 0xc, false); // g_MissionDataPtrs
    }
    const int32_t missions = b.i32();
    for (int32_t k = 0; k < missions; k++) {
        const int32_t id = b.i32();
        const int32_t data = b.i32();
        const uint32_t slot = static_cast<uint32_t>(id) & 0xff;
        auto& list = game.story_lists.missions[slot];
        list.emplace_back(id, data);
        m.at<int32_t>(0xba27f8 + slot * 0xc) = static_cast<int32_t>(list.size());
        game.heap_pointer(0xba27f0 + slot * 0xc, true);
        game.heap_pointer(0xba27f4 + slot * 0xc, true);
    }
    read_story_pairs(game, b, game.story_lists.history, 0xba4268, 0xba4260, 0xba4264); // g_StoryHistory*
    if (version > 0x5c)
        read_story_pairs(game, b, game.story_lists.pending, 0xb84fa0, 0xb84f98, 0xb84f9c); // g_StoryPending_*
    if (version > 0x67)
        read_story_pairs(game, b, game.story_lists.viewed, 0xb83608, 0xb83600, 0xb83604); // g_StoryMsg_Viewed*
    b.to(m, 0xba4374, 4); // g_StoryEndAction_Count
    b.to(m, 0xba3414, m.at<int32_t>(0xba4374) * 0xc); // g_StoryEndAction_Type ...
    b.to(m, 0xb835ec, 4);     // g_StoryEventLog_Flags
    b.to(m, 0xba1398, 0x128); // g_Story_TriangleActive ... (the game configuration)
    b.to(m, 0x712664, 4);     // g_SelectedRaceIndex
    b.to(m, 0xba3400, 4);     // g_Story_SeerShowsAllFleets
    b.to(m, 0xba27e8, 4);     // g_Story_PlanetIDMapCount
    b.to(m, 0xb84fb8, m.at<int32_t>(0xba27e8) * 8 + 8); // g_Story_PlanetIDMap
    b.to(m, 0xba248c, 4);     // g_StoryTimer_Count
    b.to(m, 0xba0a10, m.at<int32_t>(0xba248c) * 8 + 8); // g_StoryTimer_ID
    b.to(m, 0xba33f0, 4);     // g_StoryFlag_Count
    b.to(m, 0xb83610, m.at<int32_t>(0xba33f0) * 8 + 8); // g_StoryFlag_ID
    b.to(m, 0xba249c, 4);     // g_StoryVar_Count
    b.to(m, 0xba14d0, m.at<int32_t>(0xba249c) * 8 + 8); // g_StoryVar_ID
    b.to(m, 0xb85928, 4);     // g_Story_Dword_b85928_NeverRead

    // the notice board's eight lines (CStrings) and colours
    for (uint32_t i = 0; i < 8; i++) {
        const int32_t len = b.i32();
        game.notice_lines[i] = b.text(len);
        b.to(m, 0xb768b8 + i * 4, 4); // g_Notice_Colours
    }
    b.to(m, 0xb82208, 4); // g_Notice_ScrollTime
    b.to(m, 0xb8220c, 4); // g_Notice_ScrollPixels
    // the info lines shown (g_GameInfo_Active, 0xc bytes each)
    b.to(m, 0xa9d46c, 4); // g_GameInfo_ActiveCount
    const int32_t active = m.at<int32_t>(0xa9d46c);
    if (active >= m.at<int32_t>(0xa9d470)) // g_GameInfo_ActiveMax
        throw std::runtime_error("the save is damaged (save.cpp line 0x1ad: GameInfoMut < GameInfoAlloc)");
    game.game_info_active.assign(active > 0 ? static_cast<std::size_t>(active) : 0, {});
    for (auto& e : game.game_info_active) {
        const int32_t len = b.i32();
        e.text = b.text(len);
        e.id = b.i32();
        e.value = b.i32();
    }

    b.to(m, 0x6d2c68, 4); // g_Player_EmpireID
    m.at<int32_t>(0x96f518) = m.at<int32_t>(0x6d2c68); // g_CurrentPlayerEmpireID_Copy
    b.to(m, 0x99c010, 0x98);  // g_Empire_Money (doubles, 0..18)
    b.to(m, 0x982990, 0x390); // g_Empire_BudgetPools
    b.to(m, 0x9932e0, 0x390); // g_Empire_MoneyLimits
    b.to(m, 0x96df78, 0x390); // g_Empire_BudgetPercent
    b.to(m, 0x999bc8, 0x390); // g_Empire_BudgetShares
    for (uint32_t a : {0x990060u, 0x9965b4u, 0x999f60u, 0x6d2cf8u, 0x6d2cfcu, 0x993ea8u, 0x993a28u})
        b.to(m, a, 4); // g_ProgramMode, g_Starmap_Flags, g_NetGame_SpeedSetting, g_MajorEmpireCount,
                       // g_EmpireCount, g_ProgramMachines, g_PlanetTextureSettings
    if (version > 0x69) {
        b.to(m, 0x999b74, 4); // g_NetGame_ManualBattles
        b.to(m, 0x982988, 4); // g_NetGame_HostOnlySpeed
    }
    b.to(m, 0x992d34, 0x13);  // g_EmpireControllerType_Array
    b.to(m, 0x96e438, 0x13);  // g_Empire_Race
    b.to(m, 0x990c28, 0xd1);  // g_Empire_PlayerNames
    b.to(m, 0x99c588, 0x4c);  // g_EmpireMilitaryStrength_Array
    b.to(m, 0x993974, 0x4c);  // g_Empire_FleetDefenceTotal
    b.to(m, 0x99c5d4, 0x4c);  // g_EmpirePlanetCount
    b.to(m, 0x99c620, 0x13);  // g_EmpireActiveFlags
    b.to(m, 0x99c634, 0x4c);  // g_Empire_NoPlanetDaysLeft
    b.to(m, 0x96e78c, 0x169); // g_EmpireDiscoveryMatrix
    b.to(m, 0x99045c, 0x5a4); // g_Diplomacy_PeaceDaysLeft
    b.to(m, 0xa03ae8, 0x4c);  // g_AI_WarState
    b.to(m, 0x9939c4, 4);     // g_EmpireGlobalStatusFlags
    b.to(m, 0x996590, 4);     // g_Save_EmpireResearchStatus_Base
    b.to(m, 0x993eac, 0x54);  // g_RandomTable
    b.to(m, 0x992c74, 0x4c);  // g_Empire_PopPointsTotal
    b.to(m, 0x999b78, 0x4c);  // g_Empire_TaxIncomeTotal
    b.to(m, 0x990008, 0x4c);  // g_EmpireResearchFocus
    b.to(m, 0x992ce8, 0x4c);  // g_Empire_TraderIncome
    b.to(m, 0x99bef0, 0x4c);  // g_EmpireGroundUnitData
    b.to(m, 0x99c0c0, 0x4c);  // g_EmpireBuildingData

    // spies
    b.to(m, 0x992cc4, 4); // g_SpyReport_Count
    b.to(m, 0x96e8f8, (m.at<int32_t>(0x992cc4) + 1) * 0x30); // g_SpyReport_Type
    b.to(m, 0x99036c, 0x24); // g_Empire_SpySlotCount (0..8)
    for (uint32_t e = 1; e < 9; e++)
        b.to(m, 0x993f30 + e * 0x3dc, (m.at<int32_t>(0x99036c + e * 4) + 1) * 0x4c); // g_Spy_Records
    b.to(m, 0x9965e4, 0x24);  // g_Empire_SpyLimit
    b.to(m, 0x96f4f4, 0x24);  // g_Empire_SpiesHired
    b.to(m, 0x96e410, 0x24);  // g_Empire_SpyCentreCount
    b.to(m, 0x990cfc, 0x1c44); // g_Empire_PlanetSpyCentres
    b.to(m, 0x9965c0, 0x24);  // g_Empire_HostageKind
    b.to(m, 0x9961f8, 0x24);  // g_Empire_HostageHolder
    b.to(m, 0x6d3180, 0x360); // g_SpyMission_Offered

    // fleets: the count, then the records (the list grown to count + 100 first)
    b.to(m, 0x993a58, 4); // g_FleetCount
    const int32_t fleets = m.at<int32_t>(0x993a58);
    game.resize_fleets(fleets + 100);
    b.read(game.fleets.data(), (fleets + 1) * 0x80);
    b.to(m, 0x96e3c0, 0x4c); // g_Empire_FleetCount
    // (a text field open on the fleet's name would be pointed at the new record: screen)
    b.to(m, 0x990004, 4); // g_FleetUnitCount
    const int32_t units = m.at<int32_t>(0x990004);
    game.resize_fleet_units(units + 100);
    b.read(game.fleet_units.data(), (units + 1) * 6);
    b.to(m, 0x96df60, 4); // g_TankStackCount
    b.to(m, 0x999fa0, m.at<int32_t>(0x96df60) * 8 + 8); // g_TankStacks_Owner
    b.to(m, 0x99c434, 0x4c); // g_EmpireTotalColonizers
    b.to(m, 0x990ab4, 0x4c); // g_EmpireTotalTerraformers
    b.to(m, 0x990b14, 4);    // g_WormholeCount
    b.to(m, 0x99c4a0, 0xa8); // g_Wormhole_X1 ...
    // (then the wormholes' particle emitters for the starmap: screen)
    b.to(m, 0x9930cc, 4); // g_FleetWaypointCount
    if (const int32_t n = m.at<int32_t>(0x9930cc); n != 0) {
        m.at<int32_t>(0x99ca78) = n + 100; // g_FleetWaypointAlloc
        game.fleet_waypoints.assign(static_cast<std::size_t>(n + 100), {});
        game.heap_pointer(0x99ca74, true); // g_FleetWaypoints
        b.read(game.fleet_waypoints.data(), (n + 1) * 0xc);
    }

    // planets
    b.to(m, 0x6d2cf4, 4); // g_MaxPlanets_Global
    b.to(m, 0x993f04, 4); // g_ScenarioNumPlanets
    b.to(m, 0x96f520, (m.at<int32_t>(0x6d2cf4) + 1) * 0x188); // g_PlanetNames_Array (the records)
    b.to(m, 0x992944, 0x324); // g_Planet_LastNearestFleet_NeverRead
    b.to(m, 0x996620, 0x324); // g_Planet_RevoltCounter
    b.to(m, 0x96e468, 0x324); // g_Planet_DefenceFirepower
    b.to(m, 0x99c10c, 0x324); // g_Planet_FortressStrength
    if (version > 0x58)
        b.to(m, 0x996968, 0x324); // g_Planet_GunStrength
    b.to(m, 0x992d48, 0x324); // g_Planet_RepairRate
    if (version > 0x5d)
        b.to(m, 0x99621c, 0x324); // g_Planet_TargetMorale
    for (uint32_t a : {0x982960u, 0x990c24u, 0x999f5cu, 0x990a5cu, 0x993a24u, 0x990b00u, 0x993f00u, 0x992c6cu, 0x993148u})
        b.to(m, a, 4); // current planet and fleet, starmap view mode, camera x/y, rotation, tilt, zoom,
                       // g_StarmapSimulationTime

    // research: per item 1..192 each empire's status, progress, acquired flag, the costs
    // and the knowledge per empire pair
    for (uint32_t i = 1; i < 0xc1; i++) {
        const uint32_t o = i * 0x114;
        b.to(m, 0x982d7d + o, 0x13); // g_EmpireResearchStatus_Base
        b.to(m, 0x982d90 + o, 0x4c); // g_ResearchProgressArray
        b.to(m, 0x982ddc + o, 0x13); // g_Item_ResearchAcquired
        b.to(m, 0x982d64 + o, 4);    // g_ResearchTimeCost
        b.to(m, 0x982d68 + o, 4);    // g_ResearchMoneyCost
        b.to(m, 0x982d6c + o, 4);    // g_Item_ResearchCost
        b.to(m, 0x982d70 + o, 4);    // g_Item_ResearchPoints
        b.to(m, 0x982df8 + o, 0x51); // g_Empire_ResearchKnowledge_Array
    }
    b.to(m, 0x99c0a8, 0x13);  // g_ResearchProjectStatuses
    b.to(m, 0x9930d0, 0x4c);  // g_EmpireActiveResearchID
    b.to(m, 0x99bf3c, 4);     // g_ResearchUI_Page
    b.to(m, 0x993a1c, 4);     // g_ResearchUI_PageItem
    b.to(m, 0x992c68, 4);     // g_Research_SelectedTechIndex
    b.to(m, 0x6da99c, 0x130); // g_Empire_LabCounts_Minus1
    b.to(m, 0x9901fc, 0x130); // g_DiplomacyMessageHistory
    b.to(m, 0x98fd5c, 4);     // g_Research_TreeUnlockedFlag
    b.to(m, 0x982d34, 4);     // g_DesignUI_ListPos

    // unit designs (each empire's list grown to its count + 10 first) and the market
    b.to(m, 0x9828f0, 0x4c); // g_EmpireNumUnitDesigns (0..18)
    unit_designs_resize_arrays(game);
    for (uint32_t e = 1; e < 0x13; e++)
        b.read(game.unit_designs.at(e).data(), (m.at<int32_t>(0x9828f0 + e * 4) + 1) * 0x84);
    b.to(m, 0xba4978, 4); // g_Market_SlotCount
    b.to(m, 0x99ca88, m.at<int32_t>(0xba4978) * 0x84); // g_MarketSlots
    b.to(m, 0xba4830, 0x4c); // g_TradeRecordCounts
    for (uint32_t e = 1; e < 0x13; e++)
        b.to(m, 0xba4b38 + e * 0x1db0, m.at<int32_t>(0xba4830 + e * 4) * 0x98); // g_TradeRecords
    b.to(m, 0xba4998, 4); // g_LastTradeUpdateDay

    // buildings: each planet's list resized to the saved allocation, then read
    int32_t alloc[201];
    std::memcpy(alloc, m.ptr(0x99e5f4, sizeof alloc), sizeof alloc); // g_Planet_BuildingSlotsAlloc
    b.to(m, 0x96e330, 4);     // g_Colony_PlaceBuildingType
    b.to(m, 0x99dfac, 0x324); // g_Planet_BuildingCount
    b.to(m, 0x99e2d0, 0x324); // g_Planet_BuildingSlotsUsed
    b.read(alloc, sizeof alloc);
    for (int p = 1; p < 0xc9; p++) {
        planet_buildings_resize(game, p, alloc[p]);
        const auto raw = b.bytes((g::Planet_BuildingSlotsAlloc(m, p) + 1) * 0x20);
        auto& list = game.buildings.at(static_cast<std::size_t>(p));
        for (std::size_t k = 0; k * 0x20 < raw.size(); k++)
            std::memcpy(list.at(k).raw.data(), raw.data() + k * 0x20, 0x20);
    }
    // ground battles: each planet's record emptied, then read
    for (int i = 0; i < 200; i++) {
        cleanup_planet_data(game, i);
        read_ground_war_state(game, b, i + 1, version);
    }
    for (uint32_t a : {0x98fd4cu, 0x96e324u, 0x9961ecu, 0x982d24u, 0x96df70u})
        b.to(m, a, 4); // the colony camera: centre x/y, yaw, pitch, zoom

    // diplomacy and the computer players
    b.to(m, 0x9fc150, 0x3596); // g_DiplomacyMatrix_SpyGrievance ...
    if (version > 0x57)
        b.to(m, 0x9fc00c, 0x144); // g_Diplomacy_DaysSinceAIMessage
    b.to(m, 0x9fbbbc, 0x3b6);  // g_AI_DesignTarget_Primary
    b.to(m, 0xa01674, 0x3b6);  // g_AI_DesignTarget_Secondary
    b.to(m, 0x9fb450, 0x76c);  // g_AI_TargetFleets
    b.to(m, 0x9ff794, 0x4c);   // g_AI_MainPlanet
    b.to(m, 0xa01590, 0x4c);   // g_AI_MainFleet
    b.to(m, 0xa01a2c, 0x20bb); // g_AI_SectorGrid
    b.to(m, 0x9ff780, 1);      // g_AI_GlobalFlags, one byte and then all 0x13 again
    b.to(m, 0x9ff780, 0x13);
    b.to(m, 0xa015dc, 0x4c);   // g_AI_ColonizeSkipPlanet
    b.to(m, 0xa01628, 0x4c);   // g_AI_MilitaryStrategy
    b.to(m, 0x9fbf74, 0x4c);   // g_AI_EconomicStrategy
    if (version > 0x66)
        b.to(m, 0xa01544, 0x4c); // g_AI_RedesignTimer
    if (version > 0x60) {
        b.to(m, 0x9ff7e0, 0x1d64); // g_AI_ProdPlan
        b.to(m, 0x9ff6e8, 0x4c);   // g_AI_HomeX
        b.to(m, 0x9ff734, 0x4c);   // g_AI_HomeY
    }

    m.at<int32_t>(0x9a3060) = story_get_var(m, 0xfa3); // g_Campaign_CurrentStoryID
    m.at<int32_t>(0x9a3064) = story_get_var(m, 0xfa2); // g_ScriptVar_LastLoadID
    m.at<int32_t>(0x993f04) = m.at<int32_t>(0x6d2cf4); // g_ScenarioNumPlanets = g_MaxPlanets_Global
    if (m.at<float>(0x992c6c) > 580.0f) // g_Starmap_Zoom
        m.at<float>(0x992c6c) = 580.0f;
}

} // namespace

OriginalSaveInfo read_original_save_info(const std::filesystem::path& file)
{
    OriginalSaveInfo info;
    parse_header(read_file(file), info, file.string());
    return info;
}

void read_original_save(Game& game, const std::filesystem::path& file)
{
    auto& m = game.mem;
    const std::vector<uint8_t> f = read_file(file);
    OriginalSaveInfo info;
    std::size_t at = parse_header(f, info, file.string());
    // the header's values go to their globals as it is read
    m.at<int32_t>(0x990458) = info.year;      // g_Game_CurrentYear
    m.at<int32_t>(0x993284) = info.month;     // g_Game_CurrentMonth
    m.at<int32_t>(0x993f08) = info.day;       // g_Game_CurrentDay
    m.at<int32_t>(0x993a14) = info.clock;     // g_Game_Clock
    m.at<int32_t>(0x96e44c) = info.start_day; // g_GameStartDay
    if (info.version > 100) {
        m.at<int32_t>(0x6d2c68) = info.player; // g_Player_EmpireID
        m.at<int32_t>(0x712664) = info.race;   // g_SelectedRaceIndex
    }
    std::vector<uint8_t> data;
    if (info.compressed) {
        // DecompressData: zlib's uncompress (zlib 1.0.4 in the game)
        if (info.compressed_size > f.size() - at)
            throw std::runtime_error(file.string() + " is cut short");
        data.resize(info.data_size);
        uLongf size = info.data_size;
        if (uncompress(data.data(), &size, f.data() + at, info.compressed_size) != Z_OK)
            throw std::runtime_error(file.string() + ": the game data does not unpack (save.cpp line 0x39e, \"error\")");
        data.resize(size);
        m.at<uint32_t>(0xa9d4dc) = info.compressed_size;     // g_CompressedData_Size
        m.at<uint32_t>(0xa9d4f0) = static_cast<uint32_t>(size); // g_Save_BufferSize
    } else {
        data.assign(f.begin() + static_cast<std::ptrdiff_t>(at), f.end());
    }
    m.at<uint8_t>(0x9903b4) = 1;  // g_Game_InitializationComplete
    m.at<int32_t>(0xa9d4e4) = 0;  // g_Save_NetSnapshot
    Blocks blocks(std::move(data), info.compressed, file.string());
    read_save_data(game, blocks);
    // (what follows the last block is the rest of the saving game's buffer: it grows by
    // 10,000 bytes and the block, and the whole of it is compressed)
    if (info.compressed)
        m.at<uint32_t>(0xa9d4c4) = static_cast<uint32_t>(blocks.pos()); // g_Save_BufferOffset
    m.at<uint32_t>(0xa9d4d8) = 0; // g_CompressedData_Buffer (freed)
    m.at<uint32_t>(0xa9d4ec) = 0; // g_Save_BufferPtr (freed)
    m.at<int32_t>(0xa9d4e0) = 0;  // g_Save_IsCompressed
    m.at<uint8_t>(0x6d32e0) = 0;  // g_GameInitFlag
    // (InitGameVariables catches up the screen's frame timers)
    m.at<uint8_t>(0x9903b4) = 0;  // g_Game_InitializationComplete
    cleanup_game_resources(game);
}

void load_original_save(Game& game, const std::filesystem::path& file)
{
    read_original_save_info(file); // a file that is no save fails before anything changes
    // InitializeGameSession(0, 5, 0, 0): its part before InitRandomTable sets only what
    // the save brings again (date, race choice, difficulty) or screen state; the seed is
    // its first argument, 0.
    initialize_game_session_from_seed(game, 0, 5);
    read_original_save(game, file);
}

void save_write_effects(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= 200; p++) {
        const uint32_t b = grwar_battle(p);
        m.at<uint8_t>(b + 0x8cc) = 0;
        const int planet_id = m.at<int32_t>(b + 0x18c);
        const int n = m.at<int32_t>(b + 0x180);
        auto& pg = game.ground_units.at(static_cast<std::size_t>(p - 1));
        for (int i = 0; i < n; i++) {
            const auto k = static_cast<std::size_t>(i);
            if (!pg.used.at(k))
                continue;
            if (!pg.units.at(k))
                throw std::logic_error("the recorder's save: a used ground group slot without its object");
            GroundUnit& u = *pg.units[k];
            u.raw[0x125] = 0;
            u.set<int32_t>(0x280, planet_id);
            const int32_t slot = u.get<int32_t>(0x23c);
            if (slot < 0 && slot != 10000 && (u.get<uint32_t>(0x188) & 0x100)) {
                const int type = game.buildings.at(static_cast<std::size_t>(planet_id)).at(static_cast<std::size_t>(-slot)).type();
                u.set<float>(0x14c, static_cast<float>(g::BuildingModel_CellsX(m, type) / 2) + u.get<float>(0x148));
            }
            u.set<uint32_t>(0xe0, 0x3f266666); // 0.65
        }
    }
}

void load_recorded_state(Game& game, std::vector<uint8_t> blocks, const std::vector<uint8_t>& data, uint32_t data_base,
                         const std::vector<RecordedHeapCopy>& heap)
{
    auto& m = game.mem;
    initialize_game_session_from_seed(game, 0, 5); // the lists Game keeps from files
    Blocks b(std::move(blocks), true, "the recorded state");
    read_save_data(game, b);
    std::memcpy(m.ptr(data_base, static_cast<uint32_t>(data.size())), data.data(), data.size());
    for (const auto& c : heap) {
        const auto unit = [&]() -> GroundUnit* {
            if (c.owner < 1 || c.owner > game.ground_units.size())
                return nullptr;
            auto& g = game.ground_units[c.owner - 1u];
            return c.index < g.units.size() ? g.units[c.index].get() : nullptr;
        };
        switch (c.kind) {
        case 1: // a fleet record
            if (c.index < game.fleets.size() && c.bytes.size() == 0x80)
                std::memcpy(game.fleets[c.index].data(), c.bytes.data(), 0x80);
            break;
        case 2: // a ground object: all of it, but the port's own list pointers
            if (GroundUnit* u = unit(); u && c.bytes.size() == u->raw.size()) {
                const uint32_t l154 = u->get<uint32_t>(0x154), l19c = u->get<uint32_t>(0x19c);
                std::memcpy(u->raw.data(), c.bytes.data(), c.bytes.size());
                u->set<uint32_t>(0x154, l154);
                u->set<uint32_t>(0x19c, l19c);
            } else {
                throw std::runtime_error("the recorded state: planet " + std::to_string(c.owner) + " object " +
                                         std::to_string(c.index) + " is not in the save blocks");
            }
            break;
        case 3: // its members' hit points
            if (GroundUnit* u = unit()) {
                u->list154.resize(c.bytes.size() / 4);
                std::memcpy(u->list154.data(), c.bytes.data(), u->list154.size() * 4);
            }
            break;
        case 4: // its path: not kept by the port
            break;
        case 5: { // the battle loss list (not in saves)
            if (c.owner < 1 || c.owner > game.ground_units.size())
                break;
            auto& losses = game.ground_units[c.owner - 1u].losses;
            losses.assign(c.bytes.size() / 16, {});
            std::memcpy(losses.data(), c.bytes.data(), losses.size() * 16);
            game.heap_pointer(grwar_battle(c.owner) + 0x8c4, !losses.empty());
            break;
        }
        case 6: // the colony proximity grid (not in saves)
            if (c.owner < game.proximity_grids.size()) {
                auto& grid = game.proximity_grids[c.owner];
                grid.assign(c.bytes.size(), 0);
                std::memcpy(grid.data(), c.bytes.data(), c.bytes.size());
            }
            break;
        default:
            throw std::runtime_error("the recorded state: a heap copy of unknown kind " + std::to_string(c.kind));
        }
    }
    // the heap pointers' values are the original's now (the port marks only null / not)
}

} // namespace ig2
