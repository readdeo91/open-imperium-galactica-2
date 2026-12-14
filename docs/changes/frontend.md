# The game program's front end (port/src/ui, port/src/app)

`build/port/ig2` is the playable program around ig2core. It uses SDL3 and OpenGL 2.1,
and it draws the original's own Direct3D work: the original transforms and lights every
vertex itself and hands Direct3D screen-space vertices, so the port does the same and
OpenGL only rasterizes them (`ui/device.cpp`). Every ported function names the original
and its address, and keeps its bugs.

    ig2 GAME_DIR SAVE [--save-dir DIR]

- SAVE is an original save (`.sav`, `load_original_save`) or a port save (`.ig2save`,
  `load_game`). Older `run/converted/*.ig2save` files are refused as damaged; convert
  them again with this build's `convert_save`.
- With `--save-dir` the half-year autosave goes there; without it nothing is written.
- Debugging switches: `IG2_SHOT=FILE.bmp:N` writes frame N and quits. `IG2_VERBOSE`
  prints the camera and the clock. `IG2_CHEAT` sets g_CheatMode, which shows every
  planet and fleet and also changes the game.

## Milestone 1: the starmap (2026-12-14)

What it covers:

- **Loading.** The program loads the save, sets the options, then sets the starmap
  view (g_CurrentViewMode 2).
  - The options come from `Options_SetDefaults` (0x4ea8a0), in `ui/options.cpp`.
    Options are not game state (to-trace item 20), and the port has no registry.
- **Time.** MainGameLoop_Update's timing (0x4c1140):
  - a UI tick every 10 ms and a game tick every 50 ms, each catching up at most 500 ms;
  - each game tick runs `tick_pass`, then `sim_tick` (or `paused_tick` when paused,
    initializing or animating), then `net_step_commands` with no commands.
  - If the core throws, time stops and the error goes to the console; the screen goes on.
- **Speed and pause.** The top bar's time buttons (single player, in
  InitializeApplication 0x4c17a0) call `set_game_paused` and `set_game_speed`. Until the
  top bar is drawn they are keys: Space pauses, 1 2 3 set the speed.
- **The 3D scene** (`ui/scene.cpp`): models, objects and flags as Render_DrawObject
  (0x5050e0) uses them, lights, levels of detail, sprite sets (ProcessDrawCommands),
  and the camera (Camera_SetEuler, Scene_RenderView 0x510fd0).
- **Files** (`ui/assets.cpp`, `ui/bmp.cpp`): `.xv` models, `.bmp`/`.bmt`/`.bmf` textures
  (TextureRecord_LoadFile), and the UI image table (0x6ca208).
- **The starmap** (`ui/starmap.cpp`):
  - **Starmap_Initialize3D** (0x5a2910): lights, the galaxy core (gomb), planet models
    b00..b70 by surface, cloud shells, planet sprites n1..n8, the orbit table, the
    camera pad (kezel) and its lights, and sprite sets 0..10.
  - **Starmap_GenerateStarsAndClouds** (0x5a13f0): `srand(1)` on the game's CRT state,
    as the original does, with every draw of the original. It keeps the overlapping
    loops and the set 10 colour bug (points 30..299 end up black).
  - **Starmap_LightClouds** (0x5a0e40) and **Starmap_TwinkleStars** (0x5a8400).
  - **Starmap_Update3D** (0x5a3680): orbits, and planets the player does not know are
    hidden.
  - From **Starmap_UpdateSceneObjects** (0x5a9f20): the view, planet and cloud spin,
    the pad lights, the set sizes, and the camera glide.
  - **Starmap_Tick** (0x5c7120): the clocks.
  - **Starmap_UpdateCameraKeys** (0x5b87b0) and the camera keys of
    Starmap_HandleInput: arrows, numpad + and -, = and -.
  - **Starmap_EdgeScroll** (0x5b4b40), keeping its bug: the second axis is normalised
    with the first axis's new value.
  - **Starmap_DrawFleetIcons** (0x5a43b0), using STAR_PL.BMP through
    Sprite_DrawFrameClippedBlend and DrawTiledBackground (`ui/draw2d.cpp`).
  - **Starmap_PickObjectAt** (0x5a4a40): a left click selects a fleet or a planet
    (g_Starmap_CurrentViewMode, g_CurrentPlanetID, g_Starmap_CurrentFleet), as
    Starmap_HandleMouse does. Clicking again cycles through what lies under the mouse.
- **Port-side difference.** The original runs full screen, so its cursor is always on
  the screen. In a window, the cursor counts as being at the centre until the mouse
  moves in, and again after it leaves. Without this, the (0, 0) start position made
  the map scroll to the top left.

Not yet drawn or run:

- the bottom panels (Starmap_DrawOverlay 0x5bcf10, never decompiled), the top bar, the
  minimap, and text (planet and fleet names, the date): the date and speed show in the
  window title for now;
- the selection markers (sets 3 and 6), the radial menu a click opens, and
  Starmap_RefreshProductionPreview;
- radar range rings, wormholes (set 7), drifting clouds, Starmap_PulsePlanetSprites,
  the pad's glow, the production model, space battle groups and the story triangle;
  Starmap_ObjectCallback calls `rand()`, so leaving it out matters once a story
  triangle is active;
- InitGameVariables after a camera glide (named in `game.missing`);
- sound, the main menu, and every other screen.

Not checked against the original side by side: the lighting table, which is
approximated as Lambert (see `ui/scene.cpp`).

The core was not changed for this milestone.
