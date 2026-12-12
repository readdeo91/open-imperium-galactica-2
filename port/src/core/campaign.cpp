#include "core/campaign.h"

#include "core/game.h"

#include <cstring>
#include <stdexcept>
#include <strings.h>
#include <vector>

namespace ig2 {

int crt_atoi(const char* s)
{
    while (*s == ' ' || (*s >= '\t' && *s <= '\r'))
        s++;
    const char sign = *s;
    if (*s == '-' || *s == '+')
        s++;
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10u + static_cast<uint32_t>(*s++ - '0');
    return static_cast<int>(sign == '-' ? 0u - v : v);
}

std::vector<std::string> read_text_lines(Game& game, const std::string& name)
{
    const std::string path = name.find_first_of("\\/") == std::string::npos ? "text\\" + name : name;
    const auto bytes = game.data.read(path);
    if (!bytes)
        throw std::runtime_error("data file not found: " + path);
    const auto& b = *bytes;
    std::vector<std::string> lines;
    std::size_t p = 0;
    while (p < b.size()) {
        std::string line;
        while (p < b.size() && b[p] != '\r')
            line.push_back(static_cast<char>(b[p++]));
        if (p < b.size())
            p++;
        if (p < b.size() && b[p] == '\n')
            p++;
        lines.push_back(std::move(line));
    }
    return lines;
}

namespace {

// CString operations as MFC does them.
std::string mid(const std::string& s, int from, int count)
{
    const int len = static_cast<int>(s.size());
    if (from < 0)
        from = 0;
    if (count < 0)
        count = 0;
    if (from + count > len)
        count = len - from;
    if (from > len)
        count = 0;
    return count > 0 ? s.substr(static_cast<std::size_t>(from), static_cast<std::size_t>(count)) : std::string();
}
std::string mid(const std::string& s, int from) { return mid(s, from, static_cast<int>(s.size()) - from); }
std::string left(const std::string& s, int n)
{
    if (n < 0)
        n = 0;
    if (n > static_cast<int>(s.size()))
        n = static_cast<int>(s.size());
    return s.substr(0, static_cast<std::size_t>(n));
}
// s[i] as CString::operator[] reads it: the terminator at the length
char at(const std::string& s, int i) { return i < static_cast<int>(s.size()) ? s[static_cast<std::size_t>(i)] : '\0'; }
int len(const std::string& s) { return static_cast<int>(s.size()); }
bool blank(char c) { return c == ' ' || c == '\t' || c == ','; }
int skip_blank(const std::string& s, int i)
{
    while (i < len(s) && blank(s[static_cast<std::size_t>(i)]))
        i++;
    return i;
}
int skip_word(const std::string& s, int i)
{
    while (i < len(s) && !blank(s[static_cast<std::size_t>(i)]))
        i++;
    return i;
}
int atoi_s(const std::string& s) { return crt_atoi(s.c_str()); }

void story_assert(bool ok, const char* what)
{
    if (!ok)
        throw std::runtime_error(std::string("story data: ") + what);
}

// A name -> value table of the image: {char* name, int value} pairs up to a null name.
int lookup(Memory& m, uint32_t table, const std::string& name)
{
    for (uint32_t i = 0;; i++) {
        const uint32_t p = m.at<uint32_t>(table + i * 8);
        if (!p)
            return -1;
        if (strcasecmp(name.c_str(), mem_cstr(m, p, 64).c_str()) == 0)
            return static_cast<int>(i);
    }
}

constexpr uint32_t kFleet = 0xb986d0;      // g_StoryFleet: 0x54 bytes each (story, id, design, counts[4][9])
constexpr uint32_t kFleetCount = 0xba42bc;
constexpr uint32_t kParseLevel = 0x711ff0; // g_StoryFleet_ParseLevel
constexpr uint32_t kDesign = 0xb85930;     // g_StoryDesigns_Array: 0x94 bytes each
constexpr uint32_t kNumDesigns = 0xba42c0;
constexpr uint32_t kNumAvailableDesigns = 0xba42c4;
constexpr uint32_t kColour = 0xb97a48;     // g_StoryDesignColor: id, r, g, b
constexpr uint32_t kColourCount = 0xba42cc;
constexpr uint32_t kBuilding = 0xb83ad8;   // g_StoryBuilding: story, planet, type, damage
constexpr uint32_t kBuildingCount = 0xba42d0;
constexpr uint32_t kValues = 0xba24c8;     // g_Campaign_ValuesArray: value, base
constexpr uint32_t kValuesCount = 0xba42d4;

int16_t& fleet_count(Memory& m, int fleet, int kind, int level0)
{
    return m.at<int16_t>(kFleet + 0xc + static_cast<uint32_t>(fleet) * 0x54 + static_cast<uint32_t>(kind) * 0x12 +
                         static_cast<uint32_t>(level0) * 2);
}

// ParseCampaignLine (0x5d0640): "[story/]id  design  n n n n" at the current level.
void parse_campaign_line(Memory& m, std::string s)
{
    int slash = 0;
    int i = skip_blank(s, 0);
    for (; i < len(s) && !blank(s[static_cast<std::size_t>(i)]); i++)
        if (s[static_cast<std::size_t>(i)] == '/')
            slash = i;
    i = skip_blank(s, i);
    int id, story = 0;
    if (slash == 0)
        id = atoi_s(s);
    else {
        story = atoi_s(s);
        id = story == 0 ? 0 : atoi_s(mid(s, slash + 1));
    }
    if (!(i < len(s) && id != 0))
        return;
    int32_t& count = m.at<int32_t>(kFleetCount);
    const uint32_t rec = kFleet + static_cast<uint32_t>(count) * 0x54;
    m.at<int32_t>(rec + 4) = id;
    m.at<int32_t>(rec) = story;
    s = mid(s, i);
    i = skip_word(s, 0);
    std::string token = left(s, i);
    i = skip_blank(s, i);
    s = mid(s, i);
    int design = atoi_s(token);
    if (design == 0) {
        const int k = lookup(m, 0x711ee8, token); // g_StoryFleet_UnitTypeNames
        if (k < 0) {
            bool ok = false;
            if (strncasecmp(token.c_str(), "HOSHAJO", 7) == 0) {
                token = mid(token, 7);
                for (auto& c : token)
                    if (c == '(' || c == ')' || c == '+')
                        c = ' ';
                const int n = atoi_s(token);
                if (n > 0) {
                    design = n - 8;
                    ok = true;
                }
            }
            story_assert(ok, "error in the fleet text file");
        } else {
            design = -m.at<int32_t>(0x711eec + static_cast<uint32_t>(k) * 8);
        }
    }
    m.at<int32_t>(rec + 8) = design;
    int f = 0;
    while (f < count && (m.at<int32_t>(kFleet + static_cast<uint32_t>(f) * 0x54 + 4) != id ||
                         m.at<int32_t>(kFleet + static_cast<uint32_t>(f) * 0x54 + 8) != design ||
                         m.at<int32_t>(kFleet + static_cast<uint32_t>(f) * 0x54) != story))
        f++;
    if (f == count) {
        for (int k = 0; k < 4; k++)
            for (int l = 0; l < 9; l++)
                fleet_count(m, count, k, l) = -1;
        count++;
        story_assert(count <= 399, "too many story fleets");
    }
    const int level = m.at<int32_t>(kParseLevel);
    for (int k = 0; k < 4; k++) {
        i = skip_word(s, 0);
        i = skip_blank(s, i);
        story_assert(fleet_count(m, f, k, level - 1) == -1, "story fleet given twice for a level");
        fleet_count(m, f, k, level - 1) = static_cast<int16_t>(atoi_s(s));
        s = mid(s, i);
        story_assert(k == 3 || len(s) != 0, "story fleet line too short");
    }
}

// Story_ParseDesignColorLine (0x5d2600): "[id] r g b".
void parse_design_colour_line(Memory& m, const std::string& line)
{
    std::string s = line;
    int id;
    int i = skip_blank(s, 0);
    if (at(s, 0) < '0' || at(s, 0) > '9')
        id = m.at<int32_t>(0xba42c8); // g_Campaign_ColonyDefaultValue
    else {
        id = atoi_s(mid(s, i));
        i = skip_word(s, i);
        i = skip_blank(s, i);
    }
    if (!(i < len(s) && id != 0))
        return;
    int32_t& count = m.at<int32_t>(kColourCount);
    const uint32_t rec = kColour + static_cast<uint32_t>(count) * 0x10;
    m.at<int32_t>(rec) = id;
    s = mid(s, i);
    for (uint32_t k = 0; k < 3; k++) {
        i = skip_word(s, 0);
        m.at<int32_t>(rec + 4 + k * 4) = atoi_s(left(s, i));
        i = skip_blank(s, i);
        s = mid(s, i);
    }
    count++;
    story_assert(count <= 199, "too many story design colours");
}

// ParseDesignSetup (0x5d1c30): "[id] "name" II|NN owner base item/amount ...".
void parse_design_setup(Memory& m, const std::string& line)
{
    std::string s = line;
    int id = 0;
    int i = skip_blank(s, 0);
    if (at(s, i) >= '0' && at(s, i) <= '9') {
        id = atoi_s(mid(s, i));
        i = skip_word(s, i);
        i = skip_blank(s, i);
    } else if (at(s, i) == '"') {
        id = m.at<int32_t>(kNumAvailableDesigns)++;
    }
    if (!(i < len(s) && id != 0))
        return;
    int32_t& n = m.at<int32_t>(kNumDesigns);
    const uint32_t rec = kDesign + static_cast<uint32_t>(n) * 0x94;
    m.at<int32_t>(rec) = id;
    s = mid(s, i);
    story_assert(len(s) != 0 && s[0] == '"', "design name");
    i = 1;
    while (i < len(s) && s[static_cast<std::size_t>(i)] != '"')
        i++;
    story_assert(i >= 1 && i < len(s), "design name end");
    const std::string name = mid(s, 1, i - 1);
    story_assert(len(name) <= 20, "design name too long");
    std::memcpy(m.ptr(rec + 4, static_cast<uint32_t>(name.size() + 1)), name.c_str(), name.size() + 1);
    s = mid(s, i + 1);
    s = mid(s, skip_blank(s, 0));
    story_assert(len(s) >= 3, "design line too short");
    int visible;
    if (strcasecmp(left(s, 2).c_str(), "II") == 0)
        visible = 1;
    else {
        story_assert(strcasecmp(left(s, 2).c_str(), "NN") == 0, "design visibility");
        visible = 0;
    }
    m.at<int32_t>(rec + 0x1c) = visible;
    s = mid(s, skip_blank(s, 2));
    m.at<int32_t>(rec + 0x20) = atoi_s(s); // original owner
    i = skip_blank(s, skip_word(s, 0));
    s = mid(s, i);
    i = skip_word(s, 0);
    const std::string base = left(s, i);
    int b = atoi_s(base);
    if (b == 0) {
        const int k = lookup(m, 0x711f30, base); // g_StoryDesign_BaseNames
        story_assert(k >= 0, "design base name");
        b = m.at<int32_t>(0x711f34 + static_cast<uint32_t>(k) * 8);
    }
    m.at<int32_t>(rec + 0x24) = b;
    s = mid(s, skip_blank(s, i));
    int32_t& pods = m.at<int32_t>(rec + 0x28);
    pods = 0;
    while (len(s) != 0) {
        pods++;
        story_assert(pods <= 12, "too many design pods");
        i = 0;
        while (i < len(s) && s[static_cast<std::size_t>(i)] != '/')
            i++;
        story_assert(i < len(s), "design pod without '/'");
        m.at<int32_t>(rec + 0x60 + static_cast<uint32_t>(pods) * 4) = atoi_s(left(s, i));
        do
            i++;
        while (i < len(s) && blank(s[static_cast<std::size_t>(i)]));
        s = mid(s, i);
        i = skip_word(s, 0);
        m.at<int32_t>(rec + 0x2c + static_cast<uint32_t>(pods) * 4) = atoi_s(left(s, i));
        s = mid(s, skip_blank(s, i));
    }
    n++;
    story_assert(n <= 499, "too many story designs");
}

// LoadCampaignFleetData (0x5d0d10)
void load_campaign_fleets(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(kParseLevel) = 1;
    for (const auto& line : read_text_lines(game, "fleet.txt")) {
        if (strncasecmp(line.c_str(), "level", 5) == 0) {
            m.at<int32_t>(kParseLevel) = atoi_s(mid(line, 5));
            story_assert(m.at<int32_t>(kParseLevel) >= 1 && m.at<int32_t>(kParseLevel) <= 9, "fleet level");
        } else if (len(line) != 0 && (line[0] == 'D' || line[0] == 'd'))
            parse_design_setup(m, mid(line, 1));
        else if (len(line) != 0 && (line[0] == 'C' || line[0] == 'c'))
            parse_design_colour_line(m, mid(line, 1));
        else
            parse_campaign_line(m, line);
    }
    // the levels a fleet does not give are filled in: the first and last given
    // ones are copied to levels 1 and 9, the rest interpolated (integer division)
    const int count = m.at<int32_t>(kFleetCount);
    for (int f = 0; f < count; f++)
        for (int k = 0; k < 4; k++) {
            auto c = [&](int l) -> int16_t& { return fleet_count(m, f, k, l); };
            int l = 0;
            while (l < 9 && c(l) < 0)
                l++;
            story_assert(l <= 8, "story fleet without counts");
            c(0) = c(l);
            l = 8;
            while (l >= 0 && c(l) < 0)
                l--;
            c(8) = c(l);
            int lo = 0, hi = 0;
            for (l = 0; l < 9; l++) {
                if (c(l) < 0) {
                    const int span = hi - lo, at_ = l - lo;
                    c(l) = static_cast<int16_t>((c(lo) * (span - at_) + c(hi) * at_) / span);
                } else {
                    int nx = l;
                    do
                        nx++;
                    while (nx <= 8 && c(nx) < 0);
                    lo = l;
                    hi = nx;
                }
            }
        }
}

// LoadCampaignValuesData (0x5d1560): "value  base" pairs.
void load_campaign_values(Game& game)
{
    auto& m = game.mem;
    for (std::string s : read_text_lines(game, "values.txt")) {
        int i = skip_blank(s, skip_word(s, 0));
        const int v = atoi_s(s);
        if (i < len(s) && v != 0) {
            int32_t& count = m.at<int32_t>(kValuesCount);
            m.at<int32_t>(kValues + static_cast<uint32_t>(count) * 8) = v;
            s = mid(s, i);
            i = skip_word(s, 0);
            m.at<int32_t>(kValues + 4 + static_cast<uint32_t>(count) * 8) = atoi_s(left(s, i));
            count++;
            story_assert(count <= 99, "too many story values");
        }
    }
}

// LoadCampaignBuildingData (0x5d1210): "[story/]planet  type  damage".
void load_campaign_buildings(Game& game)
{
    auto& m = game.mem;
    for (std::string s : read_text_lines(game, "building.txt")) {
        int slash = 0;
        int i = skip_blank(s, 0);
        for (; i < len(s) && !blank(s[static_cast<std::size_t>(i)]); i++)
            if (s[static_cast<std::size_t>(i)] == '/')
                slash = i;
        i = skip_blank(s, i);
        int planet, story = 0;
        if (slash == 0)
            planet = atoi_s(s);
        else {
            story = atoi_s(s);
            planet = story == 0 ? 0 : atoi_s(mid(s, slash + 1));
        }
        if (!(i < len(s) && planet != 0))
            continue;
        int32_t& count = m.at<int32_t>(kBuildingCount);
        const uint32_t rec = kBuilding + static_cast<uint32_t>(count) * 0x10;
        m.at<int32_t>(rec + 4) = planet;
        m.at<int32_t>(rec) = story;
        s = mid(s, i);
        i = skip_word(s, 0);
        const std::string type = left(s, i);
        s = mid(s, skip_blank(s, i));
        m.at<int32_t>(rec + 8) = atoi_s(type);
        story_assert(m.at<int32_t>(rec + 8) != 0, "story building type");
        i = skip_blank(s, skip_word(s, 0));
        (void)i;
        m.at<int32_t>(rec + 0xc) = atoi_s(s);
        count++;
        story_assert(count <= 299, "too many story buildings");
    }
}

// Designs_LoadTxt (0x5d2b70)
void load_designs_txt(Game& game)
{
    for (const auto& line : read_text_lines(game, "designs.txt")) {
        if (len(line) != 0 && (line[0] == 'C' || line[0] == 'c'))
            parse_design_colour_line(game.mem, mid(line, 1));
        else
            parse_design_setup(game.mem, line);
    }
}

} // namespace

void init_campaign_settings(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba4374) = 0; // g_StoryEndAction_Count
    std::memset(m.ptr(0xba3414, 0xe10), 0, 0xe10);
    m.at<int32_t>(0xba27e8) = 0; // g_Story_PlanetIDMapCount
    m.at<int32_t>(0xba248c) = 0; // g_StoryTimer_Count
    m.at<int32_t>(0xba33f0) = 0; // g_StoryFlag_Count
    m.at<int32_t>(0xba249c) = 0; // g_StoryVar_Count
    m.at<int32_t>(0xba1390) = 0; // g_Story_InitCleared_Unused
    std::memset(m.ptr(0xba1398, 0x128), 0, 0x128);
    m.at<int32_t>(kNumAvailableDesigns) = 10000;
    m.at<int32_t>(kNumDesigns) = 0;
    m.at<int32_t>(kColourCount) = 0;
    m.at<int32_t>(kFleetCount) = 0;
    m.at<int32_t>(kBuildingCount) = 0;
    m.at<int32_t>(kValuesCount) = 0;
    load_campaign_fleets(game);
    load_campaign_values(game);
    load_campaign_buildings(game);
    load_designs_txt(game);
}

} // namespace ig2
