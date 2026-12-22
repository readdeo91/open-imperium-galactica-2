# The port of Imperium Galactica 2: a 64-bit C++20 program with SDL3.
# ig2core is the game itself without screen or sound (the simulation), checked
# tick by tick against recordings of the original (see ../README.md).
cmake_minimum_required(VERSION 3.25)
project(ig2port LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/W4 /WX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror -fno-strict-aliasing)
endif()

add_library(ig2core
    src/core/random.cpp
    src/core/galaxy.cpp
    src/core/archive.cpp
    src/core/text.cpp
    src/core/story.cpp
    src/core/story_lib.cpp
    src/core/story_scripts.cpp
    src/core/story_scripts_begin.cpp
    src/core/story_scripts_rnd.cpp
    src/core/story_scripts_brnd.cpp
    src/core/story_scripts_fable.cpp
    src/core/story_scripts_scen.cpp
    src/core/story_scripts_line.cpp
    src/core/story_scripts_elem.cpp
    src/core/story_scripts_own.cpp
    src/core/story_world.cpp
    src/core/memory.cpp
    src/core/game.cpp
    src/core/textparser.cpp
    src/core/tutorial.cpp
    src/core/console.cpp
    src/core/colony.cpp
    src/core/planets.cpp
    src/core/buildings.cpp
    src/core/spies.cpp
    src/core/empires.cpp
    src/core/endgame.cpp
    src/core/scenario.cpp
    src/core/session.cpp
    src/core/startup.cpp
    src/core/campaign.cpp
    src/core/designs.cpp
    src/core/research.cpp
    src/core/colonies.cpp
    src/core/ui_init.cpp
    src/core/diplomacy.cpp
    src/core/messages.cpp
    src/core/infotext.cpp
    src/core/fleets.cpp
    src/core/ai.cpp
    src/core/ai_daily.cpp
    src/core/ai_strategy.cpp
    src/core/economy.cpp
    src/core/espionage.cpp
    src/core/notify.cpp
    src/core/tick.cpp
    src/core/save.cpp
    src/core/original_save.cpp
    src/core/trade.cpp
    src/core/grwar.cpp
    src/core/bolt.cpp
    src/core/spacewar.cpp
    src/core/starmap_sim.cpp
    src/core/battles.cpp
    src/core/charts.cpp
    src/core/commands.cpp
)
target_include_directories(ig2core PUBLIC src)
find_package(ZLIB REQUIRED)
target_link_libraries(ig2core PUBLIC ZLIB::ZLIB)

# The game program (a window for now). Needs SDL3; without it only the core and
# the tests are built.
find_package(SDL3 CONFIG)
if(SDL3_FOUND)
    # The screens (src/ui): the original's Direct3D drawing on OpenGL 2.1.
    find_package(OpenGL REQUIRED)
    add_library(ig2ui
        src/ui/bmp.cpp
        src/ui/device.cpp
        src/ui/assets.cpp
        src/ui/scene.cpp
        src/ui/draw2d.cpp
        src/ui/starmap.cpp
        src/ui/colony.cpp
        src/ui/colony_ui.cpp
        src/ui/colony_draw.cpp
        src/ui/colony_war.cpp
        src/ui/colony_keys.cpp
        src/ui/research.cpp
        src/ui/research_draw.cpp
        src/ui/design.cpp
        src/ui/design_draw.cpp
        src/ui/spies.cpp
        src/ui/spies_draw.cpp
        src/ui/diplomacy.cpp
        src/ui/diplomacy_menus.cpp
        src/ui/diplomacy_conv.cpp
        src/ui/diplomacy_draw.cpp
        src/ui/space_battle.cpp
        src/ui/space_battle_mouse.cpp
        src/ui/trade.cpp
        src/ui/trade_draw.cpp
        src/ui/help.cpp
        src/ui/main_menu.cpp
        src/ui/options_screen.cpp
        src/ui/info.cpp
        src/ui/info_draw.cpp
        src/ui/messages.cpp
        src/ui/messages_text.cpp
        src/ui/messages_map.cpp
        src/ui/starmap_mouse.cpp
        src/ui/uiprim.cpp
        src/ui/uibox.cpp
        src/ui/laserbox.cpp
        src/ui/text.cpp
        src/ui/elements.cpp
        src/ui/topbar.cpp
        src/ui/screen.cpp
        src/ui/placeholder.cpp
        src/ui/outbox.cpp
        src/ui/options.cpp
        src/ui/textedit.cpp
    )
    target_include_directories(ig2ui PUBLIC src)
    target_link_libraries(ig2ui PUBLIC ig2core SDL3::SDL3 OpenGL::GL)
    add_executable(ig2 src/app/main.cpp src/app/mainloop.cpp)
    target_link_libraries(ig2 PRIVATE ig2ui)
else()
    message(STATUS "SDL3 not found: building the core and tests only")
endif()

enable_testing()
add_executable(test_random tests/test_random.cpp)
target_link_libraries(test_random PRIVATE ig2core)
add_test(NAME random COMMAND test_random)
add_executable(test_galaxy tests/test_galaxy.cpp)
target_link_libraries(test_galaxy PRIVATE ig2core)
add_test(NAME galaxy COMMAND test_galaxy)

# Checks the generator against the draws of a recording (tools/ig2rec.py rng-vectors).
add_executable(rng_check tools/rng_check.cpp)
target_link_libraries(rng_check PRIVATE ig2core)

# Checks a new game's set-up against a recording (tools/ig2rec.py setup-vectors).
add_executable(setup_check tools/setup_check.cpp)
target_link_libraries(setup_check PRIVATE ig2core)

# Runs each story script from a recorded state, for crashes (tools/story_check.cpp).
add_executable(story_check tools/story_check.cpp)
target_link_libraries(story_check PRIVATE ig2core)

# Converts the original's saves to the port's (tools/convert_save.cpp).
add_executable(convert_save tools/convert_save.cpp)
target_link_libraries(convert_save PRIVATE ig2core)

# Lists where two of the port's saves differ (tools/save_compare.cpp).
add_executable(save_compare tools/save_compare.cpp)
target_link_libraries(save_compare PRIVATE ig2core)
