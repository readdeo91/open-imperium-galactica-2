#include "core/game.h"

namespace ig2 {

static std::filesystem::path find_nocase(const std::filesystem::path& dir, const std::string& name)
{
    if (std::filesystem::is_directory(dir))
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (lower_ascii(e.path().filename().string()) == lower_ascii(name))
                return e.path();
    return dir / name;
}

void Game::open_game_dir(const std::filesystem::path& dir)
{
    mem.load_exe(find_nocase(dir, "ig2nt.exe"));
    data.mount_game(dir);
    text.load_game_text(data);
    keyed.load_game_text(data);
    load_colony_terrain(*this);
}

} // namespace ig2
