#include "ui/options.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/session.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace ig2::ui {

void options_set_defaults(Game& game)
{
    Memory& m = game.mem;
    m.at<int32_t>(0x6eff1c) = 100; // g_Option_MusicVolume
    m.at<int32_t>(0x6eff20) = 100; // g_Option_SoundVolume
    m.at<int32_t>(0x6ca1fc) = 0x32; // g_Option_Gamma
    m.at<int32_t>(0x6e5698) = 1;   // g_SaveSlot_Selected
    m.at<int32_t>(0x6e7960) = 1;   // g_OptionsUI_Tab
    m.at<int32_t>(0x9a300c) = 0;   // g_Debug_AutoGroundBattles
    m.at<int32_t>(0x9a3014) = 0;   // g_Debug_GrOverrunOff
    m.at<int32_t>(0x9a3008) = 0;   // g_Debug_AutoSpaceBattles
    m.at<int32_t>(0x9a3010) = 0;   // g_Debug_SpOverrunOff
    m.at<uint8_t>(0xa08d01) = 1;   // g_Option_AutoSave
    m.at<uint8_t>(0x6d2c64) = 1;   // g_Option_KellKinyitasDefault
    m.at<uint8_t>(0x808e90) = 1;   // g_Option_ShowBuildingNames
    m.at<uint8_t>(0x7f8aa9) = 1;   // g_Option_Shadows
    m.at<uint8_t>(0x824c4c) = 1;   // g_Option_Roads
    m.at<uint8_t>(0x809ab4) = 1;   // g_Option_SpecialEffects
    m.at<uint8_t>(0x8249ec) = 1;   // g_Option_Weather
    m.at<int32_t>(0xa08ccc) = 2;   // g_Option_BuildingRes
    m.at<uint8_t>(0xa08cd0) = 1;   // g_Option_HiresVectors (its low byte)
    m.at<int32_t>(0xa08cfc) = 2;   // g_Option_FogResolution
    m.at<uint8_t>(0xb47564) = 1;   // g_Option_RadarRange
    m.at<int32_t>(0x6ea198) = 2;   // g_BuildingRes_Applied
    m.at<int32_t>(0xa08cc4) = 2;   // g_Option_GfxPreset
    options_init_switch_labels(game);
    options_read_switch_values(game);
}

uint32_t option_switch(int n) { return 0x6e56a0 + static_cast<uint32_t>(n) * 0x22c; }

namespace {
constexpr int kSwitches = 16;
// the switch's registry value name (+0x100)
std::string switch_registry_name(Game& game, int n) { return mem_cstr(game.mem, option_switch(n) + 0x100, 0x100); }
}

void options_init_switch_labels(Game& game)
{
    for (int n = 0; n < kSwitches; n++) {
        const std::string t = game.text.get(0xd, 2, n + 1);
        char* label = reinterpret_cast<char*>(game.mem.ptr(option_switch(n), 0x100));
        std::strncpy(label, t.c_str(), 0xff); // strcpy: the texts are short
        label[0xff] = 0;
    }
}

void options_update_switch_enabled(Game& game)
{
    Memory& m = game.mem;
    const bool network = m.at<uint8_t>(0x99c582) != 0; // g_IsNetworkGame
    const auto value_of = [&](int id) {
        // the first switch with that id (switch 0 when none has it)
        int k = 0;
        for (int i = 0; i < kSwitches; i++)
            if (m.at<int32_t>(option_switch(i) + 0x210) == id) {
                k = i;
                break;
            }
        return m.at<int32_t>(option_switch(k) + 0x204);
    };
    for (int n = 0; n < kSwitches; n++) {
        const uint32_t r = option_switch(n);
        const int dep = m.at<int32_t>(r + 0x214);
        uint8_t& enabled = m.at<uint8_t>(r + 0x200);
        if (dep == 0)
            enabled = 1;
        else if (dep < 0)
            enabled = value_of(-dep) == 0;
        else
            enabled = value_of(dep) != 0;
        if (m.at<uint8_t>(r + 0x228) == 0 && network)
            enabled = 0;
    }
}

void options_read_switch_values(Game& game)
{
    Memory& m = game.mem;
    for (int n = 0; n < kSwitches; n++) {
        const uint32_t r = option_switch(n);
        int32_t v;
        switch (m.at<int32_t>(r + 0x210)) {
        case 0x65: v = m.at<uint8_t>(0xa08d01); break;           // g_Option_AutoSave
        case 0x66: v = m.at<int32_t>(0x9a300c); break;           // g_Debug_AutoGroundBattles
        case 0x67: v = m.at<int32_t>(0x9a3014) == 0; break;      // g_Debug_GrOverrunOff
        case 0x68: v = m.at<int32_t>(0x9a3008); break;           // g_Debug_AutoSpaceBattles
        case 0x69: v = m.at<int32_t>(0x9a3010) == 0; break;      // g_Debug_SpOverrunOff
        case 0xc9: v = m.at<uint8_t>(0x6d2c64); break;           // g_Option_KellKinyitasDefault
        case 0xca: v = m.at<uint8_t>(0x808e90); break;           // g_Option_ShowBuildingNames
        case 0xcb: v = m.at<uint8_t>(0x7f8aa9); break;           // g_Option_Shadows
        case 0xcc: v = m.at<uint8_t>(0x824c4c); break;           // g_Option_Roads
        case 0xcd: v = m.at<uint8_t>(0x809ab4); break;           // g_Option_SpecialEffects
        case 0xce: v = m.at<uint8_t>(0x8249ec); break;           // g_Option_Weather
        case 0xcf: v = m.at<int32_t>(0xa08ccc); break;           // g_Option_BuildingRes
        case 0xd0: v = m.at<uint8_t>(0xa08cd0); break;           // g_Option_HiresVectors
        case 0xd1: v = m.at<int32_t>(0xa08cfc); break;           // g_Option_FogResolution
        case 0xd2: v = m.at<uint8_t>(0xb47564); break;           // g_Option_RadarRange
        case 0xd3: v = m.at<uint8_t>(0xa9ac0b); break;           // g_Option_LowResTextures
        default: continue;
        }
        m.at<int32_t>(r + 0x204) = v;
    }
    options_update_switch_enabled(game);
}

void options_apply_switch_table(Game& game)
{
    Memory& m = game.mem;
    for (int n = 0; n < kSwitches; n++) {
        const uint32_t r = option_switch(n);
        const int32_t v = m.at<int32_t>(r + 0x204);
        const uint8_t b = static_cast<uint8_t>(v);
        switch (m.at<int32_t>(r + 0x210)) {
        case 0x65: m.at<uint8_t>(0xa08d01) = b; break;
        case 0x66: m.at<int32_t>(0x9a300c) = b; break;
        case 0x67: m.at<int32_t>(0x9a3014) = b == 0; break;
        case 0x68: m.at<int32_t>(0x9a3008) = b; break;
        case 0x69: m.at<int32_t>(0x9a3010) = b == 0; break;
        case 0xc9: m.at<uint8_t>(0x6d2c64) = b; break;
        case 0xca: m.at<uint8_t>(0x808e90) = b; break;
        case 0xcb: m.at<uint8_t>(0x7f8aa9) = b; break;
        case 0xcc: m.at<uint8_t>(0x824c4c) = b; break;
        case 0xcd: m.at<uint8_t>(0x809ab4) = b; break;
        case 0xce: m.at<uint8_t>(0x8249ec) = b; break;
        case 0xcf:
            m.at<int32_t>(0x6ea198) = v; // g_BuildingRes_Applied
            m.at<int32_t>(0xa08ccc) = v;
            break;
        case 0xd0: m.at<uint8_t>(0xa08cd0) = b; break;
        case 0xd1: m.at<int32_t>(0xa08cfc) = v; break;
        case 0xd2: m.at<uint8_t>(0xb47564) = b; break;
        case 0xd3: m.at<uint8_t>(0xa9ac0b) = b; break;
        default: break;
        }
        // WriteConfigInt: the value under the switch's name ("%d": the byte, or the int
        // for the building and fog resolutions; 0x67 and 0x69 the switch, not the
        // inverted global)
        const int32_t id = m.at<int32_t>(r + 0x210);
        if ((id >= 0x65 && id <= 0x69) || (id >= 0xc9 && id <= 0xd3))
            game.registry.write(switch_registry_name(game, n), std::to_string(id == 0xcf || id == 0xd1 ? v : b));
    }
    options_update_switch_enabled(game);
}

void options_load_from_registry(Game& game)
{
    Memory& m = game.mem;
    std::string v;
    auto number = [&](const char* name, uint32_t to) {
        if (game.registry.read(name, v))
            m.at<int32_t>(to) = std::atoi(v.c_str());
    };
    number("Sound Volume", 0x6eff20);     // g_Option_SoundVolume
    number("Music Volume", 0x6eff1c);     // g_Option_MusicVolume
    number("Gamma Correction", 0x6ca1fc); // g_Option_Gamma
    number("Graphics Detail", 0x6ca1f4);  // g_Option_GraphicsDetail
    number("Save slot", 0x6e5698);        // g_SaveSlot_Selected
    number("OptionsMelyikMod", 0x6e7960); // g_OptionsUI_Tab
    number("OptionsGfxDetail", 0xa08cc4); // g_Option_GfxPreset
    // strncpy of 0x32 (Registry_ReadString for the IRC address the same)
    if (game.registry.read("Player name", v))
        std::strncpy(reinterpret_cast<char*>(m.ptr(0x6de420, 0x32)), v.c_str(), 0x32); // g_PlayerName
    if (game.registry.read("IRC Address", v))
        std::strncpy(reinterpret_cast<char*>(m.ptr(0x9d36bc, 0x32)), v.c_str(), 0x32); // g_IRC_Address
    // Options_LoadSwitchesFromRegistry (0x4e9d30): per id, each switch of it whose name
    // has a value takes it (+0x204), and the option the last such value
    for (int id : {0x65, 0x66, 0x67, 0x68, 0x69, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf, 0xd0, 0xd1, 0xd2, 0xd3}) {
        bool found = false;
        int32_t value = 0;
        for (int n = 0; n < kSwitches; n++) {
            const uint32_t r = option_switch(n);
            if (m.at<int32_t>(r + 0x210) != id)
                continue;
            found = game.registry.read(switch_registry_name(game, n), v); // Registry_ReadNumber
            if (found) {
                value = std::atoi(v.c_str());
                m.at<int32_t>(r + 0x204) = value;
            }
        }
        if (!found)
            continue;
        const uint8_t b = static_cast<uint8_t>(value);
        switch (id) {
        case 0x65: m.at<uint8_t>(0xa08d01) = b; break;       // g_Option_AutoSave
        case 0x66: m.at<int32_t>(0x9a300c) = b; break;       // g_Debug_AutoGroundBattles
        case 0x67: m.at<int32_t>(0x9a3014) = b == 0; break;  // g_Debug_GrOverrunOff
        case 0x68: m.at<int32_t>(0x9a3008) = b; break;       // g_Debug_AutoSpaceBattles
        case 0x69: m.at<int32_t>(0x9a3010) = b == 0; break;  // g_Debug_SpOverrunOff
        case 0xc9: m.at<uint8_t>(0x6d2c64) = b; break;
        case 0xca: m.at<uint8_t>(0x808e90) = b; break;
        case 0xcb: m.at<uint8_t>(0x7f8aa9) = b; break;
        case 0xcc: m.at<uint8_t>(0x824c4c) = b; break;
        case 0xcd: m.at<uint8_t>(0x809ab4) = b; break;
        case 0xce: m.at<uint8_t>(0x8249ec) = b; break;
        case 0xcf: m.at<int32_t>(0xa08ccc) = value; break;   // g_Option_BuildingRes
        case 0xd0: m.at<uint8_t>(0xa08cd0) = b; break;
        case 0xd1: m.at<int32_t>(0xa08cfc) = value; break;   // g_Option_FogResolution
        case 0xd2: m.at<uint8_t>(0xb47564) = b; break;
        case 0xd3: m.at<uint8_t>(0xa9ac0b) = b; break;
        default: break;
        }
    }
    m.at<int32_t>(0x6ea198) = m.at<int32_t>(0xa08ccc); // g_BuildingRes_Applied
    options_update_switch_enabled(game);
}

void options_save_to_registry(Game& game)
{
    Memory& m = game.mem;
    auto number = [&](const char* name, uint32_t from) { game.registry.write(name, std::to_string(m.at<int32_t>(from))); };
    number("Sound Volume", 0x6eff20);
    number("Music Volume", 0x6eff1c);
    number("Gamma Correction", 0x6ca1fc);
    number("Graphics Detail", 0x6ca1f4);
    number("Save slot", 0x6e5698);
    number("OptionsMelyikMod", 0x6e7960);
    number("OptionsGfxDetail", 0xa08cc4);
    game.registry.write("Player name", mem_cstr(m, 0x6de420, 0x32));
    game.registry.write("IRC Address", mem_cstr(m, 0x9d36bc, 0x32));
    options_apply_switch_table(game); // Options_SaveTableToRegistry
    // (UpdateMultiplayerRegistry_Internal: the network's values, not ported)
}

void top_bar_time_button(Game& game, int element)
{
    Memory& m = game.mem;
    if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame: SyncMultiplayerState 0x406 / 0x407 (not ported)
        return;
    const int view = m.at<int32_t>(0x99c008); // g_CurrentViewMode
    if (view == 10 || view >= 0xd || m.at<int32_t>(0x99c690) != 0) // g_SpaceBattle_SpeedLocked
        return;
    if (element == 2) {
        set_game_paused(game, m.at<uint8_t>(0x990cf9) == 0, false); // g_Game_Paused
        return;
    }
    if (element < 3 || element > 5)
        return;
    if (m.at<uint8_t>(0x990cf9) != 0 || m.at<int32_t>(0x99bf40) != element - 2) { // g_GameSpeed_Setting
        // PlayClickSound(10): no sound yet
        set_game_speed(game, element - 2, false);
        set_game_paused(game, false, false);
    }
}

} // namespace ig2::ui
