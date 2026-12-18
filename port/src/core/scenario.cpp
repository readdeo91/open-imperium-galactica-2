#include "core/scenario.h"

#include "core/ai.h"
#include "core/buildings.h"
#include "core/campaign.h"
#include "core/designs.h"
#include "core/diplomacy.h"
#include "core/economy.h"
#include "core/empires.h"
#include "core/espionage.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/startup.h"
#include "core/galaxy.h"
#include "core/colonies.h"
#include "core/grwar.h"
#include "core/research.h"
#include "core/session.h"
#include "core/story.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <strings.h>

namespace ig2 {

namespace {

constexpr uint32_t kMaxPlanets = 0x6d2cf4;      // g_MaxPlanets_Global
constexpr uint32_t kScenarioPlanets = 0x993f04; // g_ScenarioNumPlanets
constexpr uint32_t kFleetCount = 0x993a58;      // g_FleetCount
constexpr uint32_t kFleetCapacity = 0x993144;   // g_Fleets_Capacity
constexpr uint32_t kNumDesigns = 0x9828f0;      // g_EmpireNumUnitDesigns (+ empire * 4)
constexpr uint32_t kSpyCount = 0x99036c;        // g_Empire_SpySlotCount (+ empire * 4)
constexpr uint32_t kSpyRecords = 0x993f30;      // g_Spy_Records (empire * 0x3dc + slot * 0x4c)
constexpr uint32_t kBuildingCount = 0x99dfac;   // g_Planet_BuildingCount
constexpr uint32_t kSlotsUsed = 0x99e2d0;       // g_Planet_BuildingSlotsUsed
constexpr uint32_t kSlotsAlloc = 0x99e5f4;      // g_Planet_BuildingSlotsAlloc
constexpr uint32_t kRelations = 0;              // (the matrix fields are absolute)

// MSVC's isspace for the chars the files hold (a high byte is not a blank)
bool blank(char c)
{
    const auto u = static_cast<unsigned char>(c);
    return u < 0x80 && (u == ' ' || (u >= '\t' && u <= '\r'));
}
bool digit(char c) { return c >= '0' && c <= '9'; }

enum class W { Global, Planet, Spy, Research, Design, Building, Fleet, Relation };

// One key with plain stores: `count` values (1-based index i, address + i * stride)
// of type b/w/d (int), f (float), D (a double from a float), read as Int or Float.
// bit >= 0: the value's low bit goes to that bit of the byte.
struct Field {
    const char* key;
    bool keep_check;
    W where;
    uint32_t addr;
    char type;
    int count;
    int stride;
    int bit;
    char reader;
};

#define BIT -1
const Field kFields[] = {
#include "core/scenario_fields.inc"
};
#undef BIT

// the bits of the flag bytes (building +0x19, fleet +0x18, +0x52, +0x53)
int field_bit(const char* key)
{
    static const std::pair<const char*, int> bits[] = {
        {"eAktiv", 0},          {"eRepair", 1},         {"eTooDamaged", 2},      {"eNincsAram", 3},
        {"eMaffia", 4},         {"fHidden", 0},         {"fEltunes", 1},         {"fSpecVirus", 2},
        {"fSpecKolonizalo", 3}, {"fSpecTerraformalo", 4}, {"fSpecAtiranyitott", 5}, {"fKellSzolniFelfedezeskor", 6},
        {"fVillogas", 7},       {"fMindigLathato", 0},  {"fBarat", 1},           {"fWormhole", 2},
        {"fNeveLatszik", 3},    {"fCloaking", 4},       {"fSpecWormholeDeploy", 5}, {"fMeteor", 6},
    };
    for (const auto& [k, b] : bits)
        if (std::strcmp(k, key) == 0)
            return b;
    return -1;
}

struct Loader {
    Game& game;
    Memory& m;
    bool keep;
    std::string rest; // the line after the matched key
    int line_no = 0;
    int spy_empire = 0, spy_slot = 0;
    int design_empire = 0, design_index = 0;
    int item = 0;     // TALALMANY's counter
    int building = 0; // the planet's last building
    int row = 0, col = 0;
    bool redesign = false;
    bool failed = false;

    int planet() const { return m.at<int32_t>(kMaxPlanets); }
    int fleet_count() const { return m.at<int32_t>(kFleetCount); }

    void skip()
    {
        std::size_t i = 0;
        while (i < rest.size() && (blank(rest[i]) || rest[i] == ','))
            i++;
        rest.erase(0, i);
    }
    // Scenario_ReadInt (0x52c28d) / Scenario_ReadShort (0x52c545)
    bool read_int(int& v, int def = 0)
    {
        skip();
        std::size_t n = 0;
        while (n < rest.size() && (digit(rest[n]) || rest[n] == '-'))
            n++;
        if (n == 0) {
            v = def;
            return false;
        }
        v = crt_atoi(rest.c_str());
        rest.erase(0, n);
        return true;
    }
    // Scenario_ReadFloat (0x52c6a4)
    bool read_float(float& v)
    {
        skip();
        std::size_t n = 0;
        while (n < rest.size() && (digit(rest[n]) || rest[n] == '.' || rest[n] == '-'))
            n++;
        if (n == 0) {
            v = 0.0f;
            return false;
        }
        v = static_cast<float>(std::atof(rest.c_str()));
        rest.erase(0, n);
        return true;
    }
    int int_or_0()
    {
        int v;
        read_int(v);
        return v;
    }

    bool error(const char* what)
    {
        game.scenario_load_error = "Error in line " + std::to_string(line_no) + ": " + what;
        failed = true;
        return true;
    }

    // strncpy(dst, rest, n) and, with fix, dst[n - 1] = 0 when the rest is n long or more
    void copy_name(uint8_t* dst, std::size_t n, bool fix)
    {
        const char* s = rest.c_str();
        std::strncpy(reinterpret_cast<char*>(dst), s, n);
        if (fix && std::strlen(s) >= n)
            dst[n - 1] = 0;
    }

    uint8_t* bytes(const Field& f, int i)
    {
        const uint32_t off = static_cast<uint32_t>(i * f.stride);
        switch (f.where) {
        case W::Global:
            return m.ptr(f.addr + off, 8);
        case W::Planet:
            return m.ptr(f.addr + static_cast<uint32_t>(planet()) * 0x188 + off, 8);
        case W::Spy:
            return m.ptr(f.addr + static_cast<uint32_t>(spy_empire * 0x3dc + spy_slot * 0x4c) + off, 8);
        case W::Research:
            return m.ptr(f.addr + static_cast<uint32_t>(item * 0x114) + off, 8);
        case W::Relation:
            return m.ptr(kRelations + f.addr + static_cast<uint32_t>(row * 0x2d2 + col * 0x26) + off, 8);
        case W::Design:
            return game.design(design_empire, design_index) + f.addr + off;
        case W::Building:
            return game.buildings.at(static_cast<std::size_t>(planet())).at(static_cast<std::size_t>(building)).raw.data() +
                   f.addr + off;
        case W::Fleet:
            return game.fleet(fleet_count()) + f.addr + off;
        }
        return nullptr;
    }

    void store(const Field& f)
    {
        const int bit = field_bit(f.key);
        for (int k = 0; k < f.count; k++) {
            const int i = f.count > 1 ? k + 1 : 0;
            int iv = 0;
            float fv = 0.0f;
            if (f.reader == 'F')
                read_float(fv);
            else
                read_int(iv);
            uint8_t* p = bytes(f, i);
            if (bit >= 0) {
                *p = static_cast<uint8_t>((*p & ~(1u << bit)) | ((static_cast<unsigned>(iv) & 1u) << bit));
                continue;
            }
            switch (f.type) {
            case 'b': *p = static_cast<uint8_t>(iv); break;
            case 'w': { const auto v = static_cast<int16_t>(iv); std::memcpy(p, &v, 2); break; }
            case 'd': std::memcpy(p, &iv, 4); break;
            case 'f': std::memcpy(p, &fv, 4); break;
            case 'D': { const double v = fv; std::memcpy(p, &v, 8); break; }
            }
        }
    }

    void grow_fleets()
    {
        if (fleet_count() >= m.at<int32_t>(kFleetCapacity))
            game.resize_fleets(m.at<int32_t>(kFleetCapacity) + 100);
    }

    // The keys with more than plain stores. Returns false when the key is not one of
    // them; `handled` false: keep skipped the key (the rest goes on down the chain).
    bool special(const std::string& key, bool& handled);
};

bool Loader::special(const std::string& key, bool& handled)
{
    handled = true;
    const auto k = [&](const char* s) { return key == s; };
    const bool skip_keep = keep; // for the keys with the keep check
    if (k("Title") || k("ColonyXStart") || k("ColonyYStart") || k("ColonyZoom") || k("ColonyPitch") ||
        k("ColonyRotate") || k("rNeeded") || k("rKutatasSzint") || k("rKutatasMoney") || k("rKutatasIdo"))
        return true; // nothing read
    if (k("EN")) {
        if (skip_keep)
            return handled = false, true;
        m.at<int32_t>(0x6d2c68) = int_or_0(); // g_Player_EmpireID
        return true;
    }
    if (k("Money")) {
        if (skip_keep)
            return handled = false, true;
        for (int i = 1; i <= 18; i++) {
            float v;
            read_float(v);
            m.at<double>(0x99c010 + static_cast<uint32_t>(i) * 8) = v; // g_Empire_Money
        }
        return true;
    }
    if (k("BirodalomIsmeri")) {
        if (skip_keep)
            return handled = false, true;
        const int r = int_or_0();
        for (int j = 1; j <= 18; j++)
            m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(j + r * 0x13)) = static_cast<uint8_t>(int_or_0()); // g_EmpireDiscoveryMatrix
        return true;
    }
    if (k("LaborSzint")) {
        if (skip_keep)
            return handled = false, true;
        const int e = int_or_0();
        for (int i = 1; i <= 3; i++)
            m.at<int32_t>(0x6da99c + static_cast<uint32_t>(i * 4 + e * 0x10)) = int_or_0(); // g_Empire_LabCounts_Minus1
        return true;
    }
    if (k("SPY")) {
        if (skip_keep)
            return handled = false, true;
        const int e = int_or_0();
        int32_t& count = m.at<int32_t>(kSpyCount + static_cast<uint32_t>(e) * 4);
        count++;
        spy_slot = count;
        spy_empire = e;
        std::memset(m.ptr(kSpyRecords + static_cast<uint32_t>(e * 0x3dc + spy_slot * 0x4c), 0x4c), 0, 0x4c);
        return true;
    }
    if (k("sNev")) {
        if (skip_keep)
            return handled = false, true;
        copy_name(m.ptr(kSpyRecords + static_cast<uint32_t>(spy_empire * 0x3dc + spy_slot * 0x4c), 15), 15, true);
        return true;
    }
    if (k("TALALMANY")) {
        if (skip_keep)
            return handled = false, true;
        item++;
        return true;
    }
    if (k("rKemkedeshezIsmeri")) {
        if (skip_keep)
            return handled = false, true;
        const int r = int_or_0();
        for (int i = 1; i <= 8; i++)
            m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(i + item * 0x114 + r * 9)) = static_cast<uint8_t>(int_or_0()); // g_Empire_ResearchKnowledge_Array
        return true;
    }
    if (k("TERV")) {
        if (skip_keep)
            return handled = false, true;
        const int e = int_or_0();
        design_empire = e;
        int32_t& n = m.at<int32_t>(kNumDesigns + static_cast<uint32_t>(e) * 4);
        n++;
        design_index = n;
        unit_designs_resize_arrays(game);
        return true;
    }
    if (k("tNev")) {
        if (skip_keep)
            return handled = false, true;
        copy_name(game.design(design_empire, design_index), 0x15, true);
        return true;
    }
    if (k("vSet")) {
        const int a = int_or_0(), b = int_or_0();
        story_set_var(m, a, b); // Story_SetVar (0x5d9391)
        return true;
    }
    if (k("szStart")) {
        // Story_StartTimer (0x5d90f9)(id, days): StoryTimer_FindOrAdd (300 at most) and
        // the ticks left = days * 50 (the log lines are not kept)
        const int id = int_or_0(), days = int_or_0();
        int32_t& count = m.at<int32_t>(0xba248c); // g_StoryTimer_Count
        int t = 1;
        while (t <= count && m.at<int32_t>(0xba0a10 + static_cast<uint32_t>(t) * 8) != id) // g_StoryTimer_ID
            t++;
        if (t > count)
            t = count < 300 ? ++count : 0;
        if (t >= 1) {
            m.at<int32_t>(0xba0a14 + static_cast<uint32_t>(t) * 8) = days * 0x32; // g_StoryTimer_TicksLeft
            m.at<int32_t>(0xba0a10 + static_cast<uint32_t>(t) * 8) = id;
        }
        m.at<uint32_t>(0xba24c0) = t < 1; // g_Story_LookupFailed
        return true;
    }
    if (k("story")) {
        int_or_0();
        game.not_ported("Story_Start (a scenario's story script)");
        return true;
    }
    if (k("planet")) {
        int32_t& p = m.at<int32_t>(kMaxPlanets);
        p++;
        m.at<int32_t>(kScenarioPlanets)++;
        m.at<int32_t>(kBuildingCount + static_cast<uint32_t>(p) * 4) = 0;
        m.at<int32_t>(kSlotsUsed + static_cast<uint32_t>(p) * 4) = 0;
        std::memset(m.ptr(0x96f520 + static_cast<uint32_t>(p) * 0x188, 0x188), 0, 0x188);
        return true;
    }
    if (k("pazon")) {
        int id;
        if (!read_int(id))
            return error("Insufficent parameter");
        story_add_planet_id(m, planet(), id); // Story_AddPlanetID (0x5d8b22)
        return true;
    }
    if (k("pnev")) {
        copy_name(m.ptr(0x96f520 + static_cast<uint32_t>(planet()) * 0x188, 0x14), 0x14, false);
        return true;
    }
    if (k("pTank")) {
        int design, count;
        if (!read_int(design))
            return error("Insufficent parameter");
        read_int(count, 1);
        add_unit_to_fleet(game, -planet(), design, count); // AddUnitToFleet (0x51e8b0)
        return true;
    }
    if (k("BUILDING")) {
        const int p = planet();
        if (p == 0)
            throw std::runtime_error("Scenario_LoadFile: GameAssert (line 0x652): BUILDING before a planet");
        int32_t& used = m.at<int32_t>(kSlotsUsed + static_cast<uint32_t>(p) * 4);
        int32_t& alloc = m.at<int32_t>(kSlotsAlloc + static_cast<uint32_t>(p) * 4);
        if (used >= alloc)
            planet_buildings_resize(game, p, alloc + 0x14);
        used++;
        int32_t& count = m.at<int32_t>(kBuildingCount + static_cast<uint32_t>(p) * 4);
        count++;
        building = count;
        BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(building));
        b.raw.fill(0);
        b.raw[0xa] = static_cast<uint8_t>(p);
        return true;
    }
    if (k("Fleet")) {
        if (skip_keep)
            return handled = false, true;
        const int n = fleet_count();
        if (n != 0) {
            const uint8_t* f = game.fleet(n);
            if (f[0x15] != 0xff && field<int32_t>(const_cast<uint8_t*>(f), 0x54) == 0 && !((f[0x53] >> 2) & 1) &&
                !((f[0x53] >> 6) & 1))
                return error("Last fleet empty");
        }
        float x, y;
        int owner;
        if (!read_float(x) || !read_float(y) || !read_int(owner))
            return error("Insufficent parameter");
        grow_fleets();
        m.at<int32_t>(0x96e3c0 + static_cast<uint32_t>(owner) * 4)++; // g_Empire_FleetCount
        const int f = ++m.at<int32_t>(kFleetCount);
        uint8_t* r = game.fleet(f);
        std::memset(r, 0, 0x80);
        r[0x15] = static_cast<uint8_t>(owner);
        std::memcpy(r + 0x30, &x, 4);
        std::memcpy(r + 0x34, &y, 4);
        std::strcpy(reinterpret_cast<char*>(r), default_fleet_name(game).c_str()); // g_DefaultFleetName
        return true;
    }
    if (k("DUMMYFLEET")) {
        if (skip_keep)
            return handled = false, true;
        grow_fleets();
        const int f = ++m.at<int32_t>(kFleetCount);
        game.fleet(f)[0x15] = 0xff; // (the record is not cleared)
        return true;
    }
    if (k("fAzon")) {
        if (skip_keep)
            return handled = false, true;
        int v;
        const bool ok = read_int(v);
        field<int16_t>(game.fleet(fleet_count()), 0x16) = static_cast<int16_t>(v);
        if (!ok)
            return error("Insufficent parameter");
        return true;
    }
    if (k("fNev")) {
        if (skip_keep)
            return handled = false, true;
        copy_name(game.fleet(fleet_count()), 0x15, true);
        return true;
    }
    if (k("fTank")) {
        if (skip_keep)
            return handled = false, true;
        int design, count;
        if (!read_int(design))
            return error("Insufficent parameter");
        read_int(count, 1);
        add_unit_to_fleet(game, fleet_count(), design, count);
        return true;
    }
    if (k("fShip")) {
        if (skip_keep)
            return handled = false, true;
        int design, count;
        if (!read_int(design))
            return error("Insufficent parameter");
        read_int(count, 1);
        // the traders' (owner 9) standard ship becomes their own design 8
        if (game.fleet(fleet_count())[0x15] == 9 && design == 0x2b)
            design = 8;
        for (int i = 0; i < count; i++)
            fleet_add_one_unit(game, fleet_count(), design); // Fleet_AddOneUnit (0x51e2e0)
        return true;
    }
    if (k("VISZONY")) {
        if (skip_keep)
            return handled = false, true;
        row = int_or_0();
        col = int_or_0();
        return true;
    }
    if (k("Diplomaciatiltas") || k("tradetiltas") || k("spytiltas") || k("tervredesign") ||
        k("ViszonyNemValtozhat")) {
        if (skip_keep)
            return handled = false, true;
        if (k("spytiltas"))
            m.at<uint8_t>(0x9965b2) = 0; // g_Feature_EspionageEnabled
        else if (k("tervredesign"))
            redesign = true;
        else if (k("ViszonyNemValtozhat"))
            m.at<int32_t>(0xba1448) = 1; // g_DiplomacyProcessingActive
        else
            m.at<uint8_t>(0x9965b3) = 0; // g_Feature_DiplomacyEnabled (trade too)
        return true;
    }
    if (k("Nehezseg")) {
        if (skip_keep)
            return handled = false, true;
        int v;
        if (!read_int(v))
            return error("Insufficent parameter");
        m.at<int32_t>(0x712668) = v; // g_Difficulty
        return true;
    }
    return false;
}

// The keys in the original's order (the chain of tests)
const char* const kKeys[] = {
    "Title", "EN", "Money", "Ev", "Honap", "Nap", "Ido", "ProgramMode", "ProgramDifficulty", "ProgramSebesseg",
    "ProgramPlayers", "ProgramPlayers2", "ProgramMachines", "ProgramGalaxyShape", "PlayerKi", "PlayerFaj",
    "BirodalomIsmeri", "RandSeed", "CsaladtagElrabolvaKi", "CsaladtagElrabolvaKiAltal", "AktPlanet", "AktFleet",
    "StarmapMode", "StarmapXStart", "StarmapYStart", "StarmapRotate", "StarmapPitch", "StarmapZoom",
    "StarmapPlanetKering", "KutatasSurgos", "ResearchAktFejlesztett", "ResearchTerulet", "ResearchMezo",
    "ResearchTalalmany", "LaborSzint", "DesignTervSorszam", "AktTervMutato", "ColonyXStart", "ColonyYStart",
    "ColonyZoom", "ColonyPitch", "ColonyRotate", "BirodalomEro", "BirodalomHanyBolygo", "BirodalomEl",
    "BirodalomVisszaSzamlalas", "SPY", "sNev", "sStatusz", "sFaj", "sKep", "sUjonnanJelentkezett", "sKinekKettosKem",
    "sKuldetes", "sCelFaj", "sCel", "sCel2", "sIdo", "sIdoHatra", "sIdoElkapasEllenorzes", "sTudas", "sSzetoszthato",
    "sXP", "sRang", "sIsmerik", "TALALMANY", "rProjectAllapot", "rKutatasAktIdo", "rNeededNullazva",
    "rKemkedeshezIsmeri", "TERV", "tNev", "tTipus", "tEredetiTulaj", "tLathato", "tNemLehetModositani",
    "tEltuntetniHaNincs", "tUpgradeMire", "tGyartasIdo", "tAr", "tMaxTank", "tEro", "tHP", "tKolonizalo",
    "tTerraformalo", "tVadasz", "tUrbazis", "tUrbazisMozgathato", "tSatellite", "tSebesseg", "tAlap",
    "tAlapTalalmany", "tHanyPod", "tPodTalalmany", "tPodDarab", "tRadar", "tFleetCloaking", "tKamuDarab",
    "tKamuKills", "tKamuBeadasiEv", "tKamuBeadasiHonap", "tKamuBeadasiNap", "rNeeded", "rKutatasSzint",
    "rKutatasMoney", "rKutatasIdo", "vSet", "szStart", "story", "planet", "pazon", "pnev", "px", "py", "pTulaj",
    "pFaj", "pFelszin", "pMap", "pGazdagsag", "pLakossag", "pLakossagUtolsoValtozas", "pHangulat", "pAdo",
    "pAktGDP", "pOldGDP", "pAktTax", "pOldTax", "pAramTermeles", "pAramIgeny", "pEmberIgeny", "pTechLevel",
    "pEconomyType", "pAutoBuildOsszegyultPrioritas", "pAutoBuild", "pPrioritas", "pRadarRange",
    "pTermelesKapacitas0", "pTermelesKapacitas1", "pVirusIdo", "pVillogas", "pKellSzolniFelfedezeskor", "pBarat",
    "pMuholdak", "pFelderites", "pSpBase", "pSpBaseHany", "pProblemak", "pSpecials", "pMoralCSokkentoBarkacs",
    "pMoralCSokkentoBarkacsSebesseg", "szin", "bolygomeret", "csillagmeret", "SpinSpeed", "Yaw", "Dist", "Speed",
    "pTank", "BUILDING", "eTipus", "eTulaj", "eDamage", "eEpIdo", "ex", "ey", "ez", "eModosito", "eAktiv", "eRepair",
    "eTooDamaged", "eNincsAram", "eMaffia", "eMennyiEnergy", "eMennyiEmber", "eMennyireMukodik", "Fleet",
    "DUMMYFLEET", "fAzon", "fNev", "fAzonosito", "fHidden", "fEltunes", "fLathato", "fHovaVonulVissza", "fSebesseg",
    "fAbszolutSebesseg", "fMozgasTipus", "fCelTipus", "fCelX", "fCelY", "fSpecVirus", "fSpecKolonizalo",
    "fSpecTerraformalo", "fSpecAtiranyitott", "fKellSzolniFelfedezeskor", "fVillogas", "fMindigLathato", "fBarat",
    "fWormhole", "fNeveLatszik", "fCloaking", "fSpecWormholeDeploy", "fMeteor", "fRadar", "fTank", "fShip",
    "VISZONY", "vMegbizhatatlan", "vLebukottKemek", "vRegiHaboruk", "vStoryViszony", "vDiplomViszony",
    "vDiplomTulSokszorZavartal", "vEroviszony", "vSzovetsegiRendszer", "vTavolsag", "vViszony", "vTradeAgreement",
    "vSzovetsegiAllapot", "Diplomaciatiltas", "tradetiltas", "spytiltas", "tervredesign", "ViszonyNemValtozhat",
    "Nehezseg",
};

const Field* find_field(const char* key)
{
    for (const Field& f : kFields)
        if (std::strcmp(f.key, key) == 0)
            return &f;
    return nullptr;
}

void after_load(Game& game, bool redesign)
{
    auto& m = game.mem;
    // the production queues' entry ids 1..4 (both queues, planets 1..200)
    for (uint32_t p = 1; p < 0xc9; p++)
        for (uint32_t q = 0; q < 2; q++)
            for (uint32_t j = 0; j < 4; j++)
                m.at<uint8_t>(0x96f5b8 + q * 4 + j + p * 0x188) = static_cast<uint8_t>(j + 1); // g_Planet_ProductionQueue_EntryID
    // the built buildings of owned planets get their turrets
    for (int p = 1; p <= m.at<int32_t>(kMaxPlanets); p++) {
        if (g::Planet_Owner(m, p) == 0)
            continue;
        for (int s = 1; s <= m.at<int32_t>(kSlotsUsed + static_cast<uint32_t>(p) * 4); s++) {
            const BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(s));
            if (b.type() == 0 || b.get<uint16_t>(8) != 0)
                continue;
            building_add_turrets(game, b.type(), g::Planet_Owner(m, p), s, p); // Building_AddTurrets(type, 100, ...)
            reset_planet_unit_states(game, p, s);
        }
    }
    // the wormhole fleets have no owner
    for (int f = 1; f <= m.at<int32_t>(kFleetCount); f++)
        if ((game.fleet(f)[0x53] >> 2) & 1)
            game.fleet(f)[0x15] = 0xff;
    m.at<int32_t>(0x96f518) = g::Player_EmpireID(m); // g_CurrentPlayerEmpireID_Copy
    initialize_empire_resources(game, true, 0);
    // the spies' races (11 -> 4, 5 -> 7). A bug kept: the slots run while the slot is
    // at most the spy count *of the empire numbered like the slot*.
    for (int e = 1; e <= 8; e++)
        for (int s = 0; s <= m.at<int32_t>(kSpyCount + static_cast<uint32_t>(s) * 4); s++) {
            uint8_t& race = m.at<uint8_t>(0x993f42 + static_cast<uint32_t>(e * 0x3dc + s * 0x4c)); // g_Spy_Race
            if (race == 0xb)
                race = 4;
            if (race == 5)
                race = 7;
        }
    planets_relocate_all_buildings(game);
    // the items with no tech level (g_DefaultItemTable +0x45 < 1) are nobody's
    const int empires = m.at<int32_t>(0x6d2cfc); // g_EmpireCount
    for (int e = 1; e <= empires; e++)
        for (int item = 1; item <= 0xc0; item++) {
            if (m.at<uint8_t>(0x6948e5 + static_cast<uint32_t>(item * 0x114 + e)) >= 1)
                continue;
            m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item * 0x114 + e)) = 0; // g_EmpireResearchStatus_Base
            if (e <= 8)
                for (int k = 1; k <= 8; k++)
                    m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(e * 9 + k + item * 0x114)) = 0; // g_Empire_ResearchKnowledge_Array
        }
    research_update_unlocks(game);
    recalculate_empire_economy(game, false, 0);
    const bool hungarian = m.at<int32_t>(0x6d2c60) == 1; // g_Language
    const auto designs = [&](auto&& each) {
        for (int e = 1; e <= 8; e++) {
            if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) // g_EmpireActiveFlags
                continue;
            for (int d = 0x29; d <= m.at<int32_t>(kNumDesigns + static_cast<uint32_t>(e) * 4); d++)
                if (field<int16_t>(game.design(e, d), 0x16) >= 0)
                    each(e, d);
        }
    };
    const auto name_after_hull = [&](int e, int d) {
        if (hungarian)
            return;
        uint8_t* r = game.design(e, d);
        const int hull = field<int32_t>(r, 0x48);
        std::strncpy(reinterpret_cast<char*>(r), reinterpret_cast<const char*>(m.ptr(0x982d38 + static_cast<uint32_t>(hull * 0x114), 0x13)),
                     0x13); // g_Item_Name
    };
    if (redesign) {
        designs([&](int e, int d) {
            unit_design_fit_best_equipment(game, e, d, false);
            unit_design_recalc_stats(game, e, d, false, true);
            name_after_hull(e, d);
        });
        cleanup_game_resources(game);
    }
    designs(name_after_hull);
}

} // namespace

const std::string& scenario_load_error(const Game& game) { return game.scenario_load_error; }

void planets_relocate_all_buildings(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= m.at<int32_t>(kMaxPlanets); p++) {
        if (g::Planet_Owner(m, p) == 0)
            continue;
        for (int s = 1; s <= m.at<int32_t>(kSlotsUsed + static_cast<uint32_t>(p) * 4); s++) {
            const BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(s));
            const int type = b.type();
            if (type == 0)
                continue;
            int x = static_cast<int>(b.get<float>(0xc)), y = static_cast<int>(b.get<float>(0x10));
            remove_building_from_planet(game, p, s);
            colony_find_building_spot(game, p, type, x, y);
            planet_add_building(game, p, type, true, static_cast<float>(x), static_cast<float>(y), 0);
        }
    }
}

bool scenario_load_file(Game& game, const std::string& name, bool keep)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba249c) = 0; // g_StoryVar_Count
    m.at<int32_t>(kMaxPlanets) = 0;
    m.at<int32_t>(kScenarioPlanets) = 0;
    if (!keep) {
        for (uint32_t e = 1; e <= 8; e++)
            m.at<int32_t>(kSpyCount + e * 4) = 0;
        for (uint32_t e = 1; e <= 18; e++)
            m.at<int32_t>(kNumDesigns + e * 4) = 0x28;
        for (uint32_t i = 1; i <= 18; i++)
            for (uint32_t j = 1; j <= 18; j++) {
                const uint32_t r = i * 0x2d2 + j * 0x26;
                m.at<int16_t>(0x9fc15a + r) = 0;    // Grudge
                m.at<int16_t>(0x9fc150 + r) = 0;    // SpyGrievance
                m.at<int16_t>(0x9fc152 + r) = 5000; // TreatyAffinity
                m.at<int16_t>(0x9fc154 + r) = 5000; // ScriptAdjust
                m.at<int16_t>(0x9fc156 + r) = 5000; // EffectiveTrust
                m.at<int16_t>(0x9fc158 + r) = 0;    // MessagesReceived
                m.at<int16_t>(0x9fc16c + r) = 5000; // RelativeStrength
                m.at<int16_t>(0x9fc16e + r) = 5000; // SharedViews
                m.at<int16_t>(0x9fc170 + r) = 0;    // PlanetDistance
                m.at<int16_t>(0x9fc172 + r) = 2500; // Attitude
                m.at<uint8_t>(0x9fc174 + r) = 0;    // TradeAgreement
                m.at<uint8_t>(0x9fc175 + r) = 3;    // RelationType
            }
    }
    Loader L{game, m, keep, {}};
    for (const std::string& raw : read_text_lines(game, name)) {
        L.line_no++;
        std::string line;
        for (char c : raw)
            if (c != 0)
                line.push_back(c);
        std::size_t i = 0;
        while (i < line.size() && (blank(line[i]) || line[i] == ','))
            i++;
        line.erase(0, i);
        while (!line.empty() && static_cast<signed char>(line.back()) < 0x20)
            line.pop_back();
        for (const char* key : kKeys) {
            const std::size_t n = std::strlen(key);
            if (strncasecmp(line.c_str(), key, n) != 0 || (line.size() > n && !blank(line[n])))
                continue;
            line = line.size() > n + 1 ? line.substr(n + 1) : std::string();
            L.rest = line;
            bool handled = true;
            if (!L.special(key, handled)) {
                const Field* f = find_field(key);
                if (f == nullptr)
                    throw std::logic_error(std::string("Scenario_LoadFile: no field for ") + key);
                if (f->keep_check && keep)
                    handled = false;
                else
                    L.store(*f);
            }
            if (L.failed)
                return false;
            if (handled)
                break;
            line = L.rest; // (keep: the rest goes on down the chain)
        }
    }
    after_load(game, L.redesign);
    return true;
}

void initialize_campaign(Game& game)
{
    auto& m = game.mem;
    const int race = m.at<int32_t>(0x712664); // g_SelectedRaceIndex
    const uint32_t lists = 0x712104 + static_cast<uint32_t>(race - 1) * 0x28; // g_RaceStoryList_Counts[race]
    const uint32_t maps = 0x71217c + static_cast<uint32_t>(race - 1) * 0x28;  // g_RaceStoryMap_Counts[race]
    int pos = crt_atoi(game.init_config.get("storyline", "0").c_str());
    if (pos == 0) {
        int last = 0;
        std::string v;
        if (game.registry.read("Fable" + std::to_string(race), v)) // Registry_ReadNumber
            last = crt_atoi(v.c_str());
        if (last == 0)
            pos = game.rng.draw(5, 1, m.at<int32_t>(lists)); // story.cpp line 0x50c
        else
            pos = 3 - last; // ("Last story %d -> %d")
    }
    const int32_t story = m.at<int32_t>(lists + static_cast<uint32_t>(pos) * 4);
    m.at<int32_t>(0x9a3060) = story; // g_Campaign_CurrentStoryID
    int map = crt_atoi(game.init_config.get("storymap", "0").c_str());
    if (map == 0)
        map = game.rng.draw(5, 1, m.at<int32_t>(maps)); // line 0x518
    else if (map < 1 || m.at<int32_t>(maps) < map)
        throw std::runtime_error("Assertion failed in story.cpp at line 0x51b: map>=1 && map<=StoryScenario_CAMP");
    const int32_t map_id = m.at<int32_t>(maps + static_cast<uint32_t>(map) * 4);
    const std::string file = "scenario\\" + std::to_string(map_id) + ".scn";
    if (!scenario_load_file(game, file, true))
        throw std::runtime_error("Scenario load failed in file " + file + ": " + game.scenario_load_error);
    story_set_var(m, 0xfa1, pos);
    story_set_var(m, 0xfa2, map_id);
    story_set_var(m, 0xfa3, story);
    m.at<int32_t>(0x9a3064) = map_id; // g_ScriptVar_LastLoadID
    const int flip_x = game.rng.draw(5, 0, 1); // line 0x532
    const int flip_y = game.rng.draw(5, 0, 1); // line 0x533
    // the races' story planets that must be there (0-ended lists of 40)
    static const int kNeeded[3][16] = {
        {0xb, 0x3d, 0x1f68, 0x1f69, 0x1f6a, 0x1f9b, 0x1f9c, 0x1f9d, 0x1f9e, 0x1fd6, 0x1fd7, 0x1fd8, 0x1fe0, 0x2008, 0x2170,
         0x2711},
        {0xb, 0x3d, 0x1f4a, 0x1f4b, 0x1fcc, 0x1fe0, 0x2711},
        {0x206d, 0x206e, 0x1f68, 0x1f69, 0x1f6a, 0x1fd6, 0x1fd7, 0x1fd8, 0x1fe0, 0x2080, 0x2081, 0x2082, 0x2094, 0x2711}};
    if (race < 1 || race > 3)
        throw std::runtime_error("InitializeCampaign: race out of 1..3 (the original reads past its lists)");
    for (int id : kNeeded[race - 1]) {
        if (id == 0)
            break;
        if (story_resolve_planet(game, id, 0) == 0)
            throw std::runtime_error("Assertion failed in story.cpp at line 0x53d: st_bSearch kell CAMP_1 " +
                                     std::to_string(id));
    }
    const int player = g::Player_EmpireID(m);
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++) {
        const uint32_t rec = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
        if (flip_x)
            m.at<float>(rec + 0x18) = -m.at<float>(rec + 0x18);
        if (flip_y)
            m.at<float>(rec + 0x1c) = -m.at<float>(rec + 0x1c);
        if (m.at<uint8_t>(rec + 0x20) == player) {
            place_building_on_planet(game, p, 2, true, 0);
            place_building_on_planet(game, p, 6, true, 0);
            if (race == 2) {
                place_building_on_planet(game, p, 0x32, true, 0);
                place_building_on_planet(game, p, 0x34, true, 0);
            }
        }
    }
    name_star_systems(game, g::MaxPlanets_Global(m));
    if (race == 2 || race == 1)
        m.at<int32_t>(0xba1454) = 1; // g_Campaign_ProtectKrahen
    if (race == 2 || race == 3)
        m.at<int32_t>(0xba1450) = 1; // g_Campaign_ProtectSolarians
}

void tutorial_start_game(Game& game, int number)
{
    auto& m = game.mem;
    m.at<int32_t>(0x990060) = 0; // g_ProgramMode
    single_start_game(game);
    set_game_speed(game, 1, false);
    m.at<int32_t>(0x993ea8) = 1;    // g_ProgramMachines
    m.at<int32_t>(0x6d2cf8) = 8;    // g_MajorEmpireCount
    m.at<int32_t>(0x6d2cfc) = 0x12; // g_EmpireCount
    for (int i = 1; i <= 0x12; i++) {
        m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(i)) = 2; // a computer
        int r = i;
        if (i == 0xf || i == 0x11 || i == 0x12)
            r = 1;
        else if (i == 0x10)
            r = 3;
        m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(i)) = static_cast<uint8_t>(r); // g_Empire_Race
        const std::string name = game.text.get(0x11, 1, r + 5); // strcpy of g_RaceName[race]
        std::memcpy(m.ptr(0x990c28 + static_cast<uint32_t>(i) * 0xb, static_cast<uint32_t>(name.size() + 1)),
                    name.c_str(), name.size() + 1);
    }
    m.at<int32_t>(0x6d2c68) = 1; // g_Player_EmpireID
    m.at<uint8_t>(0x992d35) = 1; // empire 1: the player
    debug_load_init_file(game);
    initialize_game_session(game, game.wall_clock(), 1, 0, 0);
    // Tutorial_LoadScenario (0x64f1d0)
    const std::string file = "tutorial/scn/tutorial" + std::to_string(number) + ".scn";
    if (!scenario_load_file(game, file, false))
        throw std::runtime_error("Scenario load failed: " + game.scenario_load_error);
    if (m.at<int32_t>(0x9a3038) != 0) // g_Debug_StoryStartSignal
        game.not_ported("Story_Start (init's story)");
    m.at<uint8_t>(0x999f58) = 1; // g_IsGameSimulationPaused (the render ticks: the caller's)
}

void scenario_join_description(Game& game, const std::string (&desc)[10])
{
    std::string text;
    for (const std::string& d : desc) {
        if (d.empty())
            continue;
        text += d;
        if (text.back() != ' ')
            text += ' ';
    }
    game.scenario_description = text;
    game.heap_pointer(0x9d37f8, true); // g_Scenario_DescriptionText
}

void info_add_scenario_description(Game& game, const std::string& text, int colour, const std::string& one,
                                   const std::string& two)
{
    auto& m = game.mem;
    constexpr uint32_t kLog = 0x96b650, kLast = 0x96d884; // g_InfoUI_DescriptionLog, its last line
    int32_t& lines = m.at<int32_t>(0x966590);            // g_InfoUI_DescriptionLines
    const auto scroll = [&] {
        std::memmove(m.ptr(kLog, 0x2234), m.ptr(kLog + 0x2c, 0x2234), 0x2234);
    };
    const auto put_text = [&](uint32_t at, const std::string& s, std::size_t n) {
        char* d = reinterpret_cast<char*>(m.ptr(at, static_cast<uint32_t>(n + 1)));
        std::memcpy(d, s.data(), n);
        d[n] = 0;
    };
    // sprintf(buffer, GetStringFromID(9, 3, 13) + ":") (the text as the format)
    const std::string header = game.text.get(9, 3, 0xd) + ":";
    scroll();
    if (lines < 200)
        lines++;
    put_text(kLast + 8, std::string(), 0); // g_Str_Empty_96df50
    scroll();
    if (lines < 200)
        lines++;
    put_text(kLast + 8, header, header.size());
    m.at<int32_t>(kLast) = 1; // the header's colour
    std::string s;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '#' && i + 1 < text.size() + 1 && (text.c_str()[i + 1] == '1' || text.c_str()[i + 1] == '2')) {
            s += text[i + 1] == '1' ? one : two;
            i += 2;
        } else {
            s += text[i++];
        }
    }
    // the wrap: an end 33 chars on, back to a blank (or the text's end)
    const auto line_end = [&](std::size_t start) {
        std::size_t end = start + 0x21;
        while (true) {
            if (end <= s.size() && (s.size() <= end || s[end] == ' '))
                return end;
            if (end <= start)
                return end;
            end--;
        }
    };
    int count = 0;
    for (std::size_t start = 0; !s.empty();) {
        const std::size_t end = line_end(start);
        if (end == start)
            throw std::runtime_error("Error: a word in StarLog is long"); // GameAssert
        count++;
        if (s.size() <= end)
            break;
        start = end; // (counted from the blank)
    }
    for (int i = 0; i < count; i++)
        scroll();
    if (!s.empty()) {
        uint32_t k = 0;
        for (std::size_t start = 0;;) {
            std::size_t end = line_end(start);
            if (end == start)
                throw std::runtime_error("Error: a word in StarLog is long"); // GameAssert
            if (end < s.size() && s[end] == ' ')
                end++;
            const uint32_t at = 0x96d8b8 + k - static_cast<uint32_t>(count) * 0x2c; // g_InfoUI_SubObj: the line after the last
            put_text(at, s.substr(start), end - start);
            m.at<int32_t>(at - 8) = colour;
            if (lines < 200)
                lines++;
            k += 0x2c;
            if (s.size() <= end)
                break;
            start = end;
        }
    }
    m.at<int32_t>(0x96de94)++;    // g_InfoUI_DescriptionCount
    m.at<int32_t>(0x96db00) = 0;  // g_InfoUI_DescriptionScroll
}

void scenario_start_single_player(Game& game, const std::string& file)
{
    // Scenario_StartSinglePlayer (0x4cab10)
    auto& m = game.mem;
    m.at<int32_t>(0x990060) = 0; // g_ProgramMode
    single_start_game(game);
    set_game_speed(game, 1, false);
    m.at<int32_t>(0x993ea8) = 1;    // g_ProgramMachines
    m.at<int32_t>(0x6d2cf8) = 8;    // g_MajorEmpireCount
    m.at<int32_t>(0x6d2cfc) = 0x12; // g_EmpireCount
    for (int i = 1; i <= 0x12; i++) {
        m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(i)) = 2; // a computer
        int r = i;
        if (i == 0xf)
            r = 1;
        else if (i == 0x10)
            r = 3;
        else if (i == 0x11)
            r = 2; // (Skirmish_StartGame: 1)
        else if (i == 0x12)
            r = 1;
        m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(i)) = static_cast<uint8_t>(r); // g_Empire_Race
        // strcpy(g_Empire_PlayerNames[i] (11 bytes each), g_RaceName[race])
        const std::string name = game.text.get(0x11, 1, r + 5);
        std::memcpy(m.ptr(0x990c28 + static_cast<uint32_t>(i) * 0xb, static_cast<uint32_t>(name.size() + 1)),
                    name.c_str(), name.size() + 1);
    }
    m.at<uint8_t>(0x992d35) = 1;  // empire 1 is the player's
    m.at<int32_t>(0x6d2c68) = 1;  // g_Player_EmpireID
    debug_load_init_file(game);
    initialize_game_session(game, game.wall_clock(), 1, 0, 0);
    if (!scenario_load_file(game, file, false))
        throw std::runtime_error("Scenario load failed" + game.scenario_load_error); // GameAssert
    for (int e = 1; e <= 8; e++)
        if (m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(e + g::Player_EmpireID(m) * 0x13))) // g_EmpireDiscoveryMatrix
            diplomacy_on_empire_met(game, e, false);
    // the scenario's planets' starmap view values (g_PlanetVisualData, 0x8ec each)
    for (int i = 0; i < m.at<int32_t>(kScenarioPlanets); i++) {
        const uint32_t a = 0x7893ec + static_cast<uint32_t>(i) * 0x8ec;
        m.at<uint32_t>(a - 4) = 0xc4016383;
        m.at<uint32_t>(a) = 0x43f9ebeb;
        m.at<uint32_t>(a + 4) = 0xc4898000;
        m.at<uint32_t>(a + 8) = 0xbf490e56;
        m.at<uint32_t>(a + 0xc) = 0;
        m.at<int32_t>(a - 0x64) = -1;
    }
    set_game_speed(game, 1, false);
    m.at<uint8_t>(0x999f58) = 1; // g_IsGameSimulationPaused
    // (the render ticks from GetTickCount: the caller's)
    const int empires = m.at<int32_t>(0x6d2cfc), majors = m.at<int32_t>(0x6d2cf8);
    for (int e = 1; e <= empires; e++) {
        // items 89, 124 and 159: the research status cleared (g_EmpireResearchStatus_Base)
        // and, for the major empires, what the other majors know of them
        m.at<uint8_t>(0x988d71 + static_cast<uint32_t>(e)) = 0;
        m.at<uint8_t>(0x98b32d + static_cast<uint32_t>(e)) = 0;
        m.at<uint8_t>(0x98d8e9 + static_cast<uint32_t>(e)) = 0;
        m.at<uint8_t>(0x98cbe2) = 7; // g_Item_Prerequisite2_Item147
        if (e <= majors)
            for (int a = 1; a <= majors; a++) {
                const uint32_t base = 0x98b3b1 + static_cast<uint32_t>((e - 1) * 9 + a);
                m.at<uint8_t>(base - 0x25bc) = 0;
                m.at<uint8_t>(base) = 0;
                m.at<uint8_t>(base + 0x25bc) = 0;
            }
    }
}

} // namespace ig2
