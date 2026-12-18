// The program's start-up files (InitializeApplication 0x4c1700): ig2.ini, written by
// the original's setup (Global_Init_Step1 0x466620), and the developers' init/config
// (ParseConfigFile 0x524eb0, GetConfigString 0x5ae4d0).
#pragma once

#include "core/memory.h"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace ig2 {

// init/config: key=value lines (MAXCONFIGSTR 30). No file: an empty table.
struct InitConfig {
    std::vector<std::pair<std::string, std::string>> entries;
    void load(const std::filesystem::path& file);
    // GetConfigString: the first key equal without regard to case, else the default
    std::string get(const std::string& key, const std::string& def) const;
};

// Global_Init_Step1: ig2.ini's five values at their fixed columns into the g_Config_*
// globals. False when the file is missing (the original then offers setup.exe and
// quits). A sampling rate other than 44100, 22050 or 11025 throws (the original's
// "corrupted config file" assertion).
bool read_ig2_ini(Memory& m, const std::filesystem::path& file);

} // namespace ig2
