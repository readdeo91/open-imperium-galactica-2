// convert_save: turns saves of the original game (saves\save<N>.sav) into the port's
// own saves, so that a game saved in the original goes on in the port.
//
//   convert_save GAME_DIR SAVE.sav [OUT.ig2save]   one save (OUT: SAVE with .ig2save)
//   convert_save GAME_DIR --info SAVE.sav...       only the headers
//
// GAME_DIR is the original's folder (ig2nt.exe and its data files): the load runs the
// original's new-session set-up first, which reads them. See port/README.md (Saves).
#include "core/game.h"
#include "core/original_save.h"
#include "core/save.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>

namespace {

void print_info(const std::filesystem::path& file)
{
    const ig2::OriginalSaveInfo i = ig2::read_original_save_info(file);
    std::printf("%s: \"%s\", format %d, %d-%02d-%02d, game clock %d", file.string().c_str(), i.name.c_str(), i.version,
                i.year, i.month, i.day, i.clock);
    if (i.version > 100)
        std::printf(", player empire %d, campaign race %d", i.player, i.race);
    std::printf("%s\n", i.compressed ? "" : " (not compressed)");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: %s GAME_DIR SAVE.sav [OUT.ig2save]\n"
                     "       %s GAME_DIR --info SAVE.sav...\n",
                     argv[0], argv[0]);
        return 2;
    }
    try {
        if (std::strcmp(argv[2], "--info") == 0) {
            for (int i = 3; i < argc; i++)
                print_info(argv[i]);
            return 0;
        }
        const std::filesystem::path in = argv[2];
        std::filesystem::path out = argc > 3 ? std::filesystem::path(argv[3]) : in;
        if (argc <= 3)
            out.replace_extension(".ig2save");
        const ig2::OriginalSaveInfo info = ig2::read_original_save_info(in);
        auto game = std::make_unique<ig2::Game>();
        game->open_game_dir(argv[1]);
        ig2::load_original_save(*game, in);
        ig2::save_game(*game, out, info.name);
        print_info(in);
        std::printf("written to %s\n", out.string().c_str());
        for (const auto& w : game->missing)
            std::printf("  not ported (skipped while loading): %s\n", w.c_str());
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
