#include "ui/options.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/session.h"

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
