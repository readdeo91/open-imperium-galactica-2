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

- the top bar, the minimap, the fleet names and the date: the date and speed show in
  the window title for now;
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

## The starmap overlay and the UI boxes (2026-12-14)

Starmap_DrawOverlay (0x5bcf10) had never been decompiled. It and its helpers have now
been decompiled with Ghidra, with ig2source's names applied, in a headless project at
`run/vectors/ghidra/` (`analyzeHeadless ... -process ig2nt.exe -noanalysis -postScript`).

- **The overlay** (`Starmap::draw_overlay`) is the overlay object's callback, as in
  Starmap_Initialize3D. It draws the fleet icons, which the milestone-1 build wrongly
  hung on the fleet callback object (that object's callback is Starmap_FleetCallback,
  the fleet panel). It then queues into UI layer 1:
  - in the planet close-up past its zoom, the big panel and the owner's build rows;
  - the panel at the bottom left;
  - the dark box behind the camera pad.
  It also sets g_Starmap_MenuIconsShown, and from 0x5a4000 the path-dash clock and the
  set 6 count reset.
- **The UI boxes** (`ui/uiprim.cpp`):
  - AddUIPrimitive (0x49ae20), UI_FillRoundedRect, UI_DrawRoundedRectOutline and
    UI_DrawPanel;
  - UIPanel_Draw (0x4a25a0), with g_UIPanel_Effects 1: the fill is textured, moved by
    the panel's offsets, and a hovered panel starts its flash;
  - UIPanelSet_Reset and UIPanelSet_Update. Starmap_Tick runs the update every UI
    tick. It keeps the int-read-as-float glow kind and draws from the game's rand(),
    as the original does;
  - UIPrim_DrawLayer (0x49a420) for layers 1 to 3, the scene objects placed where
    Starmap_Initialize3D adds them. The fill texture is g_LastLoadedTextureID
    (`textures\design_screen\dt.bmp`). Each vertex's alpha is turned over (255 - a),
    as DrawTexturedTriangles_Cull does.
- **Core** (`starmap_mark_seen_wormholes`, `core/starmap_sim.cpp`): from 0x5a4000. When
  the player sees a wormhole end's fleet, the end's flag is set and the fleet is always
  shown. The simulation reads those flags, so this screen code changes the game. The
  checker still reaches tick 161,998; it does not run screen code.


## Text (2026-12-14)

- **DrawText** (0x46e620, `ui/text.cpp`), ported from the disassembly. Ghidra's output
  is unreadable here because of the function's 36 KB stack frame.
  - Arguments: text, x, y, length, font 1..4, flags, colour 1..42.
  - Glyphs come from the charset UI image (54), using its top-left 256 x 256 as
    g_DrawText_FontTexture.
  - The character map is built once from g_Font_GlyphOrder (the Hungarian order for
    g_Language 4); characters not in it are glyph 0x4c.
  - Sizes come from the per-font tables at 0x6d2c7c..0x6d2ce0.
  - Alignment is flags & 3. Flag 8 clips whole characters to the viewport; the
    viewport's top and bottom are scaled by the width, as in the original.
  - Colour comes from g_ColourTable (or g_DrawText_Rgb), scaled by
    g_ColorIntensityMultiplier.
  - It draws additively (ONE / ONE), point sampled. Positions are converted to
    pixels per character with the original's truncations.
  - g_Render_HalfTexelFix is left at 0. The original sets it from a test of the
    Direct3D device, and its result on the reference machine is not known.
- **Starmap_DrawPlanetNames** (0x5a3b00): the names of planets the player knows:
  - centred, below the map point by sqrt(zoom / 5), in font 1, colour 15 + owner;
  - fading beyond zoom 590;
  - a blinking planet pulses with g_UI_Pulse300;
  - an attacked planet gets sprite 4's frames.
  Then a line each way for each wormhole whose two ends the player has seen.
- **The fleet order message** at (6, 412), faded by g_Starmap_OrderMessageTimer, which
  Starmap_Tick counts down. Nothing in the port writes the message yet: the order menu
  that does is not ported, so this has not been seen on screen.
- The main loop now keeps g_CurrentTickCount (GetTickCount). Game_DrawFrame's
  g_UI_Pulse300 and SetupViewport's g_Viewport_* (the whole screen) are kept too.

## The starmap's lines (2026-12-14)

- **DrawLine3D** (0x5abda0, `Starmap::draw_line_3d`):
  - Mode 1 moves the points by the map origin and scale.
  - The RGB fades with g_Starmap_ZoomOutLevel; alpha stays.
  - An end behind the near plane is moved onto it (Vertex_LerpToNearPlane). The
    original's lost "- 2.0" in one branch is kept: the copy after it overwrites it.
  - Both ends are pulled 0.0001 nearer, then projected to the screen.
  - It draws a shaft quad (nyilszar.bmp) and a head triangle (nyilhegy.bmp).
  - Additive, with the colour premultiplied by its alpha (DrawTexturedTriangles_Blend
    mode 1). Z is tested at 0.5 and not written.
- **0x5a3f40**: the player's planets' redirect lines (+0xac) to their target planets.
- **0x5a4000**: each visible fleet's order line to its target (point, planet or
  fleet): red for an attack order, else grey-blue.
  - The current fleet's waypoints get dashed lines, with the dash clock moving every
    second frame.
  - The line's end is a local the original never resets: a fleet whose target kind is
    none of 0..2, and the first waypoint segment, start from whatever it held last.
    The port keeps it in a member, so the same happens.
  - It still clears set 6's count and marks the wormhole fleets.
- Checked in screenshots of the saves in `run/game/Saves`: order arrows and redirect
  lines show. Waypoints and wormhole lines were in none of them, so those are unseen.

## The top bar (2026-12-14)

- **The mouse elements** (`ui/elements`): CreateUIElement, SetUIElementText,
  Enable/Hide/ShowUIElement, HideUIElementRange, UI_DisableElementRange and
  UI_FindElementAtMouse.
  - They work on the original's table in the memory image (0xa03b98, by id).
  - HideUIElement enables an element and ShowUIElement disables it. The port keeps
    these swapped meanings, as the original's code has them.
  - There are no click masks yet, so mask elements never hit.
- **TopBar_CreateUIElements** runs after the game loads (as
  InitializeGameSimulation_Alt does). **TopBar_UpdateButtons** runs every frame.
- **The main loop's hit test** sets g_UI_HoverElementID / g_UI_HoverElement on every
  mouse event.
  - A press on elements 2..5 is a time button (`top_bar_time_button`).
  - The map takes clicks only where no element is. That is a stand-in until
    Starmap_HandleMouse is ported.
- **The starmap's status objects**, in their places in Starmap_Initialize3D:
  - UI_DrawStatusIcons draws the screen-list and research buttons, with the research
    button's three states.
  - UI_DrawStatusTexts calls:
    - StatusBar_Draw: the timed status message, else the scrolling notification,
      clipped to the status line's viewport;
    - TopBar_Draw: the time buttons with the one in use lit, the bar, the money, the
      date, and with the cheat the budget pools and limits;
    - the blinking story or tanks message;
    - the no-planets warning.
- **Kept or noted:**
  - StatusBar_Draw's copy of the scrolling line is not ended in the original, and it
    starts one byte before its spaces. The port ends the copy and reads a space there.
  - Not yet: the drop-down lists (TopBar_HandleMenus, TopBar_DrawMenuTexts,
    MessageList_DrawLines), StatusBar_Tick (nothing fills the notification line
    yet), text editing in the bar, and the network game's speed line.
- Checked in screenshots of save14 and save3 (with the cheat). The clicks were not
  tried in a window.

## The notifications in the core (2026-12-14)

- New `core/notify`:
  - AddGameMessage and AddGameMessage_TwoParams: the numbered line of
    text\uzenet.txt from column 5, with %1 and %2 filled in.
  - String_CreateLocalized and String_FixHungarianArticles: for g_Language 4, the
    0x95 / 0xB0 markers become "a" or "az" before a vowel. When a marker has fewer
    than two characters after it, the original cuts the text there; the port does the
    same.
  - ShowNotification: the 10-line message list, and the status bar queue with its
    urgent ordering, duplicate check and cut-short rules.
- Every core call site that was stubbed now makes the original's call, with the
  original's arguments read from the disassembly where Ghidra lost them:
  - research, planets, diplomacy, the starmap (fleet sighted, ambush), economy
    (revolts, satellites, colony lost, yearly taxes and trade), espionage (the spy
    fates, the sabotage results, the spy reports), battles (invasion results and space
    battle results);
  - grwar.cpp (a planet lost or taken) and empires.cpp (an empire defeated). These two
    files are being worked on by another session; each change is the one line that
    replaces the stub.
- Checked: the checker still reaches tick 161,998. At the tick-160,800 snapshot the
  message list (0xa9d608..) matches the original line for line. The snapshot
  difference fell from 200,579 to 200,511 bytes.

## The notification ticker (2026-12-14)

- **StatusBar_Tick** (`TopBar::status_bar_tick`) runs on the main loop's 10 ms UI
  tick below screen 14, after Starmap_Tick, as in the original's list:
  - A timed status message is shown for 300 ticks.
  - Otherwise, when the line on show has scrolled past, the next queued notification
    starts at -53 and takes over the urgent flag. Its speed is
    sqrt((length + 53) * 0.0146), and its centre is -(53 - length) / 2.
  - The line slows to the centre (speed at least 0.02), stands for 400 ticks, then
    leaves to the left, speeding up.
  - It doesn't run while a story message waits on a screen that shows that message
    instead.
- The spoken version of each line (SOUNDS\SCROLL_HUMAN/BRUTAL_<id>.WAV) is not
  played: the port has no sound yet.
- **Also fixed on the way:**
  - g_ScreenWidth / g_ScreenHeight were never set (0 in the exe), so the status
    line's viewport was empty. The app now sets them from the screen size every
    frame.
  - g_Language now comes from the mounted language folder (core, game.cpp), so a
    Hungarian install gets the article fixing and the Hungarian glyph order.
- `IG2_NOTIFY=<id>` (debugging) queues uzenet.txt line <id>, urgent, with "TEST" for
  %1.
- Checked: with IG2_NOTIFY=5 on save14, the line scrolls in, stands centred pulsing
  red, and leaves; the accented letters draw.

## The main loop and the screen switch (2026-12-14)

- **WinMain's loop** (`app/mainloop.cpp`, from InitializeApplication 0x4c17a0) is
  ported with its gotos:
  - the idle loop and its mouse-event tests;
  - the held-button loop;
  - the switch: g_RequestedViewMode, g_ViewSwitchPending, g_UI_AnimInProgress;
  - each screen's leave hook, then its three enter steps and its frame handler.
- **The window procedure** (0x4becf0) takes SDL's events as window messages. The
  mouse is in 640x480 units, keys are virtual-key codes, and text comes as cp1250
  WM_CHARs. It keeps the original's 20-entry key queue, the button snapshot, Esc's
  rules per screen, and the Shift/Ctrl/Alt flags.
- **Mouse_UpdateState** (0x4dfc50) sets the edge flags.
- **MainGameLoop_Update** (0x4c1140):
  - the starmap's pending switch, the 500 ms clamps, and the diplomacy/spy/trade locks;
  - the 10 ms UI tick: Input_HandleKeys with the F-keys, Space/P, 1-3, O, M and V, then
    every screen's tick and StatusBar_Tick, the camera keys and the edge scroll;
  - the 50 ms game tick, through the core.
- **Game_DrawFrame** (0x4b9f20): the blink flags and pulses, the tooltip's timing and
  text, the sprite clip (with the original's height-for-width bug), the version text,
  and the screen's third enter step and its draw.
- **Screens** (`ui/screen.h`) are the original's per-view calls. The starmap is split
  into Starmap_Enter, Starmap_CreateUIElements (its 99 elements),
  StarmapUI_UpdateCommands (the first part), a stand-in for Starmap_HandleMouse, and
  Starmap_Exit. Every other view is a placeholder (`ui/placeholder.cpp`) that names
  the view; Esc and F2 lead back.
- **Click masks:** UI_SetClickMask reads `screen\` RAW files, and
  find_ui_element_at_mouse hits mask elements.
- The app sets SingleStartGame's flags and runs the command line's "load" path.
- **Fixed on the way:**
  - Starmap_Initialize3D's colour loops ran one record too far. The original's bound
    is on the count field (+0x10), and entering the starmap a second time crashed on
    it.
  - The sprite sets' texture numbers now go with the scene, so they don't go stale
    across entries.
  - InitGameVariables now runs at a camera glide's end.
- **Port-side differences:**
  - The window keeps drawing when it loses focus.
  - The cursor counts as centred while it is outside the window.
  - GetTickCount is the program's time plus an hour.
  - UI images load when first drawn.
  - The system cursor stands in for MOUSE.BMP.
- `IG2_INPUT` (debugging) plays scripted window messages at given frames and can
  write shots (see `app/mainloop.h`).
- Checked with IG2_INPUT on save14:
  - F4 → placeholder → F2 → starmap, twice;
  - Esc → options placeholder → Esc → back;
  - a click on the pause button pauses and the '3' key sets speed 3;
  - the starmap re-enters cleanly.
- The core was not changed.

## StarmapUI_UpdateCommands (2026-12-14)

- `Starmap::enter3` is now the whole of StarmapUI_UpdateCommands (0x5b6b00):
  - the selection's tooltip line (element 8) and the panel title (element 9);
  - the radial menu's four commands (g_Starmap_MenuCommands..4) for a planet (build,
    satellites, the gigabomb, colonize / terraform) and for a fleet (split, join the
    nearest own fleet within 20, land, the story's commands, the virus fleet);
  - the build, transfer, fleet-panel and tank-info panels' rows;
  - the close-up's orbit list;
  - the transfer and production buttons;
  - the cursor shape over the map.
- New: Starmap_PickOwnPlanet (0x5a55e0), UpdateUIElementPosition (0x4e0190), and
  Story_IsPlanetUnmapped (0x5d5af4) inline.
- HideUIElement / ShowUIElement arguments that Ghidra lost are read from the
  disassembly.
- Core: `can_colonize_planet` (CanColonizePlanet 0x51f160) is now a free function.
  The checker still reaches tick 161,998.

## Starmap_HandleMouse, part 1: the map and the camera pad (2026-12-14)

- `ui/starmap_mouse.cpp` ports Starmap_HandleMouse (0x5af320) up to the panels:
  - **the camera pad:** fit the known planets (Starmap_FitCameraToKnownPlanets), turn,
    the default view (UpdateStarmapBounds), zoom, tilt, and the minimap jump;
  - **a left click on the map:** the object there is selected and the radial menu
    opens (g_Starmap_MenuOpen, its position, its animation);
  - **a right click** (or a left click while picking): the fleet's order as command
    0x15 (Fleet_SetOrder):
    - a move to a point, a planet or a fleet;
    - an attack (Ctrl, or an enemy target);
    - waypoints (Shift; on the fleet itself, clearing them);
    - Alt for a point;
    - the order's message line;
  - **a planet's right click:** the production redirect (command 0x400);
  - **the menu:** the command under the mouse while it is open; on release, the
    command chosen;
  - the transfer and production buttons (commands 1 and 2).
- **Commands reach the simulation** the original's way (`ui/outbox.cpp`):
  SyncMultiplayerState appends to the outgoing buffer, and the main loop hands the
  buffer to the core's net_step_commands at the next game tick.
- **Camera_ScreenToWorld** (0x4fca40) is ported on the port's scene. The port's world
  x axis (the map's normal) points the other way from the original's, so the
  original's guard (any step in x above -0.01 becomes -0.01: a bug kept) is applied
  in the original's frame.
- **Starmap_RefreshProductionPreview** (0x5c9bc0) is ported. It sets the model flags;
  the models themselves are not made yet.
- **Not yet:** the production panel, the planet list, the close-up's buttons, and the
  execution of the menu's commands (named in `game.missing`). The click sounds and
  race speech are marked where they belong.
- Checked on save14: a right click at (320, 300) gave the current fleet a move order
  to the map point under the mouse. The order line is drawn to exactly that point,
  and the "Mozgás: űrbe" message shows.

## The starmap's commands, Starmap_Tick and the radial menu's icons (2026-12-14)

- **The menu's commands** (Starmap_HandleMouse from 0x5b16d0):
  - 1, the transfer: opens between the fleet and its nearest planet (or the planet and
    its nearest own fleet) and stops the fleet (command 0x15 with zeros), or closes
    it (Transfer_Close 0x5ade20, with the camera's glide back);
  - 2, the build panel: opens or shuts;
  - 3, the production redirect: picking on or off;
  - 4: the colony screen;
  - 5 / 6: a satellite or spy satellite (command 0x18);
  - 7 / 8: terraform or colonize (command 0x16);
  - 9: the tank info;
  - 0xd, split: a new fleet (command 0x14) and the panel's camera glide;
  - 0xe, join: the transfer between two fleets, both stopped.
  - The cheat and story commands 0x10 to 0x12 are logged as not ported.
  - The panels these open are not drawn yet.
- **Starmap_Tick (0x5c7120)** is now whole except the clouds, wormholes and speech:
  - the fleet panel set's update;
  - the build panel shuts off a foreign planet;
  - a ground war closes the transfer;
  - the deferred InitGameVariables waits for the camera, the build panel and the
    close-up;
  - the radial menu's 50-tick animation.
- **Starmap_FleetCallback (0x5bee60)**, first part: the radial menu's icons, sprite 9 at
  g_Starmap_MenuIconX/Y. Checked on save14: a held left click on a fleet shows its
  icon next to the cursor once the menu is 30 ticks open.

## Starmap_HandleInput (2026-12-14)

`Starmap::key` is now the whole of Starmap_HandleInput (0x5b7c50):
- **the camera keys;** with the fleet panel open, the arrows move its cursor
  instead (the cursor's group model is not made yet);
- **the scenario editor's planet nudge;**
- **Page Up / Page Down** step through the player's planets (Shift: every known planet)
  or fleets, and the camera glides there. The fleet step wraps at
  g_MaxPlanets_Global, not at the fleet count (a bug kept). A slot past the fleet
  table counts as not the player's. RefreshCurrentPlanetUI is named in
  `game.missing`.
- **the cheat's keys:**
  - Home: the production copied to every idle planet, command 0x1a;
  - End: the building slots;
  - 'l': +10000 people;
- **'c':** colonizes the current planet (command 0x16).

Checked on save14: Page Down goes from fleet 30 to 39, then wraps to 19. Page Up goes
from 30 to 29.

## The build panel's frame (2026-12-14)

- **Starmap_ProductionCallback (0x5bd930)** is ported, decoded from the disassembly
  because Ghidra loses the panel calls' arguments:
  - the build panel's opening and shutting slide: panels 6..13 in from the edges,
    two title panels growing, the side panels on a sine;
  - the open panel's ten glowing panels;
  - the popups' boxes: the tax, auto-build and priority lists, the orbit unit's
    "-Sell %s" line (text 0x11/5/0x2d, Unit_GetSellValue), and the planet list
    sized from its lines;
  - g_Starmap_SidePanelSlide, from the fleet panel's camera glide;
  - the bottom-right panel, which follows g_Starmap_BottomPanelTarget a pixel a
    frame;
  - the tank info's panel.
  Its sin and cos run on the x87's extended precision, as in the original.
- **Starmap_UpdateSceneObjects** now runs the build panel's animation: 12 frames
  opening, then the queues' models asked for with their progress; shutting from
  0x11 to 0x1e. The frame model is not made yet.
- `IG2_VERBOSE` also lists the shown UI elements at exit.
- Checked on save14: planet 16 selected (Page Down) and the production button
  (element 11, at 422, 432) clicked. The panel slides in and stays open.
- **Not yet:** the panel's texts, buttons and models (PlanetInfo_DrawTexts, the
  production part of Starmap_HandleMouse).

## The selection's info box (2026-12-14)

- **SelectionInfo_Draw (0x5bafd0)** fills the box at the bottom left:
  - **a fleet:** its name, race and order, its ships, tanks and capacity (shorter
    forms past 19 characters), and its speed. These are shown by ownership, the
    cheat and the player's radar level (radar_update_empire_ranges, the core's).
  - **a planet:** its name, the production percent and growth rate at the left, the
    satellite level, its race and population; and for the player's own, its
    problems in turn every 30 ticks and what it builds (the ship and the tank in
    turn).
- **Starmap_BuildPlanetProblemList (0x5b9db0)** is ported.
- **Starmap_FleetCallback** now also draws:
  - the fleet's state icon;
  - the transfer and production buttons (sprite 9), sinking with the space
    battle's entry;
  - the blinking redirect icon.
- **The name tables** LoadGameTextFiles fills (g_Empire_RaceNames_Array,
  g_MoraleBandNames, g_ProblemNames) are not in the port's memory. They are read from
  their texts (0x11/1 from 0x22, 0x11/4 from 0x29 and from 0x15), and race 0 is
  empty. The order message's empire name is fixed the same way.
- Checked on save14: fleet 30 shows "Conqueror", its race, "Mozgás: űrbe", its
  units and its speed. Planet Nebulae 1 shows its owner, population and satellite
  level. The player's Centaury 3 shows its morale.

## The build panel's texts (2026-12-14)

- **Starmap_FleetCallback's build panel part (from 0x5bf8c2)** is ported, decoded
  from the disassembly:
  - the planet's name;
  - each line's capacity and title;
  - the four queue slots: the design, the count (times 5 for +0x36 designs, less
    what is built), and the price;
  - the progress bars, which also set the production models' progress;
  - the design list's box.
- **DrawColoredBox (0x46d750)** is in `Draw2D::colored_box`.
- Checked on save14: planet 16 (Centaury 3) shows its name and "Kapacitás: NINCS" on
  both lines. It has no shipyard.

## The build panel's buttons and the popup lists (2026-12-14)

- **Starmap_HandleMouse from LAB_005af747** is ported for the build panel. All the
  queue changes go out as command 0x1d:
  - the previous / next own planet;
  - the count buttons, which repeat while held;
  - clearing a slot;
  - the tank line's load toggle;
  - the design slots: hold to open the design list, let go on a design to queue it.
- **Not ported yet:** the planet list button (0x32) and the close-up's exit. They
  are logged as not ported.
- **Starmap_PlanetCallback (0x5c0100)** draws the popup lists' items:
  - the design list;
  - the tax levels, autobuild modes and priorities (texts 17/5/22.., 30.., 42..);
  - the orbit unit's sell line;
  - the planet list.
  The fleet panel's and tank info's unit menus are not drawn yet.
- **Design records:** the core keeps them in `Game::unit_designs`; the 0x990a00 slots
  only mark the heap arrays. The front end's reads of designs went through those
  slots and now use `Starmap::design()`. This fixed a crash when opening the design
  list.
- Checked on save14: the design list opened on planet 16's first ship slot, and
  "Romboló" was queued with count 1, its price and the progress bar.

## The planet close-up, and the info box's clicks (2026-12-14)

- **Close-up in and out** are ported: Starmap_HandleMouse 0x5b226e (in) and
  LAB_005af77a (out). Both run whole game-loop frames inside the click, as the
  original does. `MainLoop` lends the starmap UpdateGameLogic and Game_DrawFrame for
  this (`Starmap::update_game_logic` / `draw_frame`).
- **The first part of LAB_005b204e** is ported, the info box (element 8):
  - **Planet view:** let go on the box (or command 0xf) for the close-up; a
    right-click for the colony screen, with the tutorial's check.
  - **Fleet view:** let go to open the fleet panel, with the camera gliding to the
    fleet; a right-click splits the fleet (command 0x14). Either way, the fleet panel
    or the transfer shuts first.
  - **Renaming** (both buttons held) needs the text edit, which is not ported, so it
    is logged.
- **In the close-up**, the build panel's buttons now go on working after the exit
  check, as in the original.
- Checked on save14: planet 16's close-up zoomed in, with its info panel frame; a
  click on the box zoomed back out to the starmap.

## The close-up's planet panel (2026-12-14)

- **PlanetInfo_DrawTexts (0x5b9e90)** is ported. It fades in with the zoom and
  draws:
  - the name and surface;
  - the owner and race, each with growth when seen;
  - population, morale, income, workers and energy (shown red when short);
  - tanks;
  - the cycling info tag;
  - the problems;
  - the tax, autobuild and priority rows.
- **Original quirks kept:**
  - Empire 7 always counts as seeing a planet, because of the way the satellite
    check is written.
  - An unowned planet's growth uses the player's race.
- **InfoStr_GetText (0x524170)** is in `Starmap::info_str_text`. Row 0 and missing
  ids give "-".
- Checked on save14: planet 16's close-up shows the full panel (Centaury 3, Füves
  50% Gyártás, ... "17% Magas adók").

## The rest of HandleMouse's panels part (2026-12-14)

- **From LAB_005b2c3a:**
  - Element 9 shuts the build panel (the tutorial can keep it), and the transfer or
    the fleet panel, gliding the camera back.
  - The close-up panel's buttons send command 0x19. These are the "all", "-" and
    "+" buttons, and the tax, autobuild and priority lists, which open while held
    and set the item they are let go on.
  - The orbit's units (elements 0x65..0x6e) open their sell line while held, and
    sell on release (command 0x17).
  - In the fleet view, a fleet the player may not see gives way to the first own
    fleet, else to the first seen one, else to the planet view.
  - The rotation is wrapped into 0..6.283.
- **Not yet:** the fleet panel's and tank info's rows and buttons (0x43..0x57), which
  need the fleet panel's groups. They are logged as not ported.
- Checked on save14: in planet 16's close-up the tax list opened; letting go on
  "Magas" set the tax.

## StarmapUI_Draw's missing parts (2026-12-14)

- **The close-up keeps the camera on the planet** as it moves round its orbit
  (zoom 599), as StarmapUI_Draw (0x5c0d30) does each frame.
- **The transfer recount** (`Starmap::transfer_recount`) is ported:
  - each design's ships and tanks on the two sides (g_Transfer_DesignCountA / B,
    kept in the starmap because they are screen state);
  - the row count;
  - the regroup flag when the fleets' contents change.
- **The fleet panel's recount flag** is set when the player's fleets change.

## The transfer panel's models (2026-12-14)

- **Starmap_UpdateSceneObjects' transfer part** (`Starmap::transfer_models`) is ported:
  - the regroup check;
  - the groups (records of 0x10 bytes from 0xb76a20), rebuilt each frame while the
    transfer is open;
  - two copies of each group's chassis model, loaded from its folder, with the ship
    size digit and the tank texture by the current fleet's owner;
  - the callback objects re-created after the models, so the panel draws over them
    (layer 1 and the status icons stay, as in the original's starmap);
  - each frame, the 8 groups from the scroll shown spinning in two pairs of columns,
    with a side that has no units faded to 0.75.
- New scene calls: RotateObjectLocal, Object_SetTransparency, SubObject_Hide / Show,
  SetObjectProperty_E0, SetObjectTexture, UnregisterObject.
- **Fix in Object_CreateScaled:** the port multiplied in the model's largest S / 1024.
  The original only uses the ratios S / max S. Every model loaded until now had a
  largest S of 1024, so nothing else changes.

## The transfer panel's texts (2026-12-14)

- **Starmap_FleetCallback's transfer part** (`Starmap::transfer_texts`, from
  0x5bf14a) is ported:
  - the two sides' names;
  - each fleet's tanks (FleetPanel_DrawTankCount 0x5a0900), or the planet's;
  - each row's name and the two sides' counts, in the row kind's colour (tanks in
    colour 6 when that fleet's tanks are full);
  - the row count.
- The three flags the original clears there each frame (g_Transfer_Recount,
  g_FleetContentsChanged, g_UI_PlayerFleetsChanged) are now cleared too. Before
  this, nothing in the port cleared them.

## The transfer panel's rows (2026-12-14)

- **Starmap_HandleMouse from 0x5b340c** (`Starmap::transfer_rows_mouse`) is ported.
  Holding a row's side moves its units to the other side as command 0x1c:
  - one at the first tick, then (ticks - 7) / 8 + 1 at a time from the 8th tick;
  - a right click moves all of them;
  - in the empire screen's starmap between two fleets, each plain ship is a row of
    its own.
- **The transfer's scroll bar** (element 0x57) is ported, rounded up to an even row.
- The side counting is shared with StarmapUI_Draw's recount
  (`transfer_count_sides`).
- Tried on save14: planet 42's transfer, minelayer tanks from the planet into the
  fleet, stopping at the fleet's room.

## The minimap (2026-12-14)

- **Starmap_DrawMinimap (0x5c1210)** is ported (`Starmap::draw_minimap`), drawn at
  the end of the planet callback as in the original:
  - every fleet seen as a 2 x 1 box and every known planet as a 2 x 2 box, in their
    owners' colours;
  - the selection blinks, and everything fades with the space battle's entry;
  - the view's outline is four lines clipped to the minimap box.
- **Kept from the original:** Camera_ScreenToWorld is given pixel coordinates, which
  it scales again. So at sizes other than 640x480 the outline is too large.
- New drawing calls: DrawBox (0x46dee0, alpha-blended) and DrawLine2D (0x498a50).
  DrawLine2D keeps its bug of scaling y1 by the width. Also new: a line-list draw in
  the device.

## The transfer panel's frames (2026-12-14)

- **The transfer's panel frames** from Starmap_UpdateSceneObjects are now drawn
  (`Starmap::panel_frames`):
  - the two columns and the four title bars;
  - the scroll bar's track and thumb, in g_FleetPanel_Panels.
- The fleet panel's layout, from FleetPanel_UpdateModels, is in the same function,
  ready for the fleet panel.

## The fleet panel (2026-12-14)

- **FleetPanel_BuildDesignGroups (0x5a5b80)** is ported (`fleet_build_groups`):
  - the current fleet's units are grouped by design, then its tank stacks;
  - the groups are sorted as FleetPanel_CompareGroups (0x5a5af0) does: by kind,
    small craft last, then by design number.
- **FleetPanel_UpdateModels (0x5a5e20)** is ported (`fleet_panel_models`):
  - the recount, the changed-groups teardown and the group models;
  - the cursor model, at twice the group's scale;
  - the eight spinning models from the scroll, and the panel frames.
- The unit model loading is now shared with the transfer (`place_unit_model`).
- **FleetPanel_DrawGroups (0x5a6c70)** is ported (`fleet_panel_texts`), drawn after
  the minimap:
  - the fleet's name, each group's design name and count, and the fleet's tanks;
  - the selected design's slots and item counts, its type, armour, firepower, speed
    and tank room.
  - **Not yet:** the selected row's box (DrawUIBox_Type2).
- **Starmap_HandleMouse's fleet panel rows** are ported: a click picks the row and
  sets the cursor model.
  - Its per-frame turn in Starmap_UpdateSceneObjects is ported.
  - The fleet panel's scroll bar (element 0x57) is ported.
  - **Not yet:** the unit menu (sell, scrap: commands 0x34 and 0x35, which the core
    does not have yet).
- **Fixes:**
  - g_FleetPanel_ModelsReady (0xb821e4) is a byte. The port wrote it as an int, which
    also cleared the three flags after it; this kept the panel's models from showing.
  - An object's matrix is rotation × scale, as SetObjectRotation's
    Matrix3x3Multiply(scale, rotation) gives. The port had scale × rotation, which
    applied a non-uniform scale after the rotation. This made tanks (chassis S of
    580 x 1119 x 262) stand tall; ships scale uniformly, so they did not show it.
  - Model_LoadXVFile's re-fit (0x50c790) is modelled for scenes whose largest S is
    not 1024: they are sized by their largest bounds extent. The centring is still
    not modelled.
- Tried on save14: fleet 30's panel, its five groups, and picking the battleship
  row.

## The tank info panel (2026-12-14)

- **g_Starmap_TankModels** are loaded at the starmap's start (Starmap_Enter): the five
  tank chassis from the colony's folders.
- **TankInfo_UpdateModels (0x5a9d30)** with TankInfo_ShowRowModel (0x5a9410) and
  TankInfo_ShowSelectedModel (0x5a9800) is ported (`tank_info_models`):
  - the planet's tank stacks, eight from the scroll, each with its chassis model;
  - the selected stack's model at 0.1;
  - textures in the **player's** colours (the original uses the player, not the
    planet's owner);
  - g_TankInfo_RowCount is 0 when the scroll is past the stacks.
- **TankInfo_DrawPanels (0x5a8a40)** is ported, through `panel_frames(2, ...)`.
- **TankInfo_DrawList (0x5a9b70)** with TankInfo_DrawDetails (0x5a8f10) is ported.
  The speed is ftol(+0x3c) as it is, unlike the fleet panel's ×100.
- **Starmap_HandleMouse's tank info rows and scroll bar** are ported.
  - **Not yet:** the stack menu (sell, upgrade).
- **Fix:** the radial menu's tooltips (g_Starmap_CommandTooltips) are read from the
  texts 0x11/6/n. The port read the pointer table, which LoadGameTextFiles fills
  and the port does not, and crashed on the tank info command.
- Tried on save14: planet 52's tank info and picking its second stack.

## Core: command 0x35 and CancelDesignProcess (2026-12-14)

- **CancelDesignProcess (0x476770)** is ported to the core
  (`cancel_design_process`, designs.cpp): a replaced design's ships and tanks take
  the replacement.
  - **Not ported:** GrWar_SwitchGroupsToDesign for a planet's tanks. It is named in
    game.missing.
- **Command 0x35 (slot, holder)** in ProcessDesignMessages is ported: the units are
  refitted to the replacement design.
  - The cost is twice (units × the new price − their value), at least 0.
  - The refit happens if the empire has the money, or the cost is 0.
  - It sets g_UI_PlayerFleetsChanged.
  The fleet panel's unit menu and the tank info's stack menu send this command.
- The checker still reaches tick 161,998.

## The fleet panel's unit menu and the tank info's stack menu (2026-12-14)

- **Holding the button on a row opens the menu.** It covers the fleet panel's groups
  and the tank info's stacks.
  - It needs the player's fleet or planet, or the cheat. The fleet panel also needs
    g_Tutorial_ShipSellDisabled to be clear.
  - The menu is placed at the mouse +14, -6 and moved left when it runs past the
    screen.
  - The row under the mouse is lit.
  - Ported from Starmap_HandleMouse 0x5b2cc3 and 0x5b3073.
- **Releasing on a row sends a command.**
  - Selling is command 0x34 (design, 2, the fleet or -planet).
  - The refit is command 0x35 (design, the fleet or -planet).
  - A story design in the fleet panel sends story event 0x19 instead.
  - In the stack menu, a story design and a refit the player can't pay for do
    nothing.
- **The texts** are 0x11/3/0x1c..0x1f.
  - The fleet menu uses FleetPanel_GetUnitActionText, FleetPanel_GetSpecialSellText
    (s_story.txt) and FleetPanel_CanDoUnitAction.
  - The stack menu uses TankStackMenu_GetRowText.
  - Each menu's width comes from its longest row.
  - A row that can't be done is drawn in colour 1. In the fleet menu, selling ships
    can't be done when their tank capacity exceeds the fleet's spare tank capacity.
  - The box is drawn on layer 2 (Starmap_FleetCallback 0x5bff31).
- **Unit_GetSellDivisor (0x4763b0)** is ported for these menus.
- **Checked on save14:**
  - The battleship row's menu is shown in colour 1.
  - Selling the 2 Mega tank1 tanks from the fleet removed the group.
  - Selling the 95 Mega tanks on planet 52 paid $712,500.

## The planet list popup (2026-12-14)

- **Holding element 0x32** (the production panel's planet name) opens the list of
  the player's planets. Ported from Starmap_HandleMouse 0x5b0d4e.
  - It has columns of at most 32 rows.
  - A column is as wide as the longest name plus the longest "NN%-design" line.
  - The list opens at the mouse (+12, +6) and is kept on the screen.
  - The planet under the mouse is lit.
- **Releasing on a planet:**
  - It becomes the current planet.
  - The camera glides to it at the current zoom. The view is saved first unless a
    panel already moved the camera, and g_Starmap_PanelCameraMoved is cleared.
  - The production preview is refreshed.
- **Checked on save14:** releasing on Magellan 8 from Trantor 5's panel moved the
  panel and the camera there.

## The text edit: renaming planets and fleets (2026-12-14)

- **Starting an edit.** Both buttons on element 8 start editing a name. Ported from
  Starmap_HandleMouse 0x5b2140 and 0x5b28a5.
  - The planet's name is field 0x15, at most 15 characters, in colour 0x22.
  - The player's fleet's name is field 0x16, at most 19 characters. The fleet is
    marked renamed (+0x53 | 8).
  - The old name is saved at 0x990b18 for Escape.
  - The first key replaces the name.
- **Representing the buffer.** g_TextEdit_Buffer holds a pointer. A fleet's name is
  written as 0xf0000000 + fleet × 0x80, because the port keeps g_Fleets outside the
  original's memory. `ui::text_edit_buffer` resolves it.
- **Keys** (Input_HandleKeys 0x4bdc40):
  - Backspace, Delete, Home, End, Left and Right work as the original does, including
    its handling of a text that is to be replaced.
  - Typed characters are inserted at the cursor. Field 0x98 accepts only letters,
    digits and '_'.
  - **Enter on the starmap:** signals the tutorial (4 for a fleet's name, 3 for a
    planet's) and ends the edit. On the colony screen it just ends the edit.
  - **Escape on the starmap:** puts the old name back.
  - The other screens' fields and the console are named in game.missing.
- **Drawing** (Starmap_FleetCallback 0x5bf057): the replace box, the text and the
  blinking cursor bar.
- **Checked on save14:** renaming fleet 30 from "Conqueror" by typing A, b, Left, c
  and Enter gives "Acb".

## The selection ring's and wormhole marks' sweeps (2026-12-14)

- **The selection ring (set 3, 40 sprites)**, ported from Starmap_UpdateSceneObjects
  0x5aad04:
  - **Alpha:**
    - 255 − a, where a is 255 normally, or 255 − t² × 255 in a close-up zoomed past
      the return zoom.
    - While the camera glides after a panel: 0xe1 − 23 × ticks.
    - With the fleet panel open: 0x40.
  - **Every third tick** the sweep steps:
    - Two sprites, 20 apart, get size 2.
    - The others shrink by 0.2, down to 0.5.
    - The colour is yellow, or light blue on the planet view.
    - Sizes are scaled by sqrt(focal × 0.3 / (600 − zoom)).
  - **Its place:**
    - Starmap_Update3D moves it by the current planet's map place on the planet view
      while g_UI_RefreshNeeded is set.
    - On the fleet view it moves by the current fleet's +0x30 / +0x34 every frame.
    - The original never calls Starmap_BuildSelectionRing, so the ring is never laid
      out as a circle. The port keeps that.
- **The wormhole marks (set 6)** pulse in groups of ten: g_Starmap_ListSweepStep runs
  0..9.
  - The marks whose index % 10 equals it get size 2.5.
  - The others shrink by 0.3, down to 1.2.

## The build panel's model and the queues' preview models (2026-12-14)

- **Keyframed models** (Render_DrawObject 0x5050e0, XV_LoadScene's keyframes):
  - The loader keeps the keyframes after a scene's objects: per frame, per object,
    21 floats (a 3x3 matrix with scale, a rotation, a position).
  - An object set to a frame (Object_SetAnimFrame 0x404960: frame x 256), or one
    under such an object, is drawn from its scene's keys when the scene has frames.
    Frame >> 8 and the next are mixed by (frame & 0xff) / 256; past the last, the
    last is held.
  - The key's matrix takes the place of the object's own. Its position moves the
    object by the key's position less the first frame's.
- **The build panel's model** (Starmap_Initialize3D): gyartas.xvb at 0.6336 in view
  space at (0, -50, -600), with a dim ambient light.
  - It is created in the original's order: the unit model group, the panel model,
    the production callback object, then the camera pad.
  - Starmap_UpdateSceneObjects shows it at g_Starmap_BuildPanelFrame (0..0x1e: the
    parts fly in and out) and hides it at frame 0 and during a screen change.
  - **Its parts** (Starmap_LoadProductionParts 0x5a0620): the 8 x 4 objects named
    "GroupNN", found by LoadModel_ByName (0x405ea0: depth first, the name
    contained, case ignored).
    - The pressed part (g_Starmap_ProductionPressedPart) goes 40 back for one drawn
      frame.
    - **A bug kept:** the parts are sub-scenes, not meshes. So the material copies,
      and Starmap_UpdateProductionPanel's texture swaps for the repeat and
      load-into-fleet flags (gyart_gr*.bmp), change nothing.
- **The preview models** (Starmap_UpdateProductionPanel 0x5a7710), asked for by the
  panel's opening and by Starmap_RefreshProductionPreview:
  - The queue design's chassis model, twice under the unit group: a fade-in at
    z -1600 and a fade-out at -1595.
    - The ship is at 0.375 at (-540, -350). The tank is at 0.28 at (540, -350).
    - A tank chassis has its kind's texture in the planet owner's colour.
    - **A bug kept:** a spacewar ship's fifth letter is g_Empire_Race[design +0x40]
      + '0'.
  - Each frame both turn 0.05 about (0, cos -0.5, sin -0.5). They cross-fade by the
    queue's progress, held in 0.05..0.95.
  - Removing one saves its turn for the next. 100.0 marks "none saved".
  - A ship queue with no design leaves the create flag set (the original logs
    "Valami szivas volt a PrShipAdd-dal").
- **Checked on save14:** opening the build panel on Trantor 5 flies the parts in. The
  Mega tank preview turns in the upper right.

## The radar outline and rings (2026-12-14)

- **Radar_BuildOutline** (0x5bcd20), called each frame from StarmapUI_Draw:
  - It lists each empire's allies (diplomacy relation 5, and itself) and calls
    Radar_UpdateEmpireRanges.
  - **Planet circles:** for each of the player's allies in turn, each planet of
    radar level 1 that ally owns, at its owner's range for the level.
    - **A bug kept:** planets of level 3 and up are added whoever owns them, once per
      ally.
  - **Fleet circles:** the player's fleets (not +0x52 & 0x20), and the story's radar
    fleet (not +0x18 & 1), that have a range (+0x7c).
- **Radar_AddOutlineCircle** (0x5bc9e0): up to 400 circles, each with 16, 24 or 32
  outline points (at most 4000), by radius.
- **Radar_UpdateOutline** (0x5bc0e0):
  - **Overlaps:** points inside another circle are struck off. A circle wholly
    inside a bigger one is covered.
  - **Arc sweep:** planet circles of equal radius give arcs. With more than two arcs,
    the sweep runs round them, and a full turn covers the circle.
    - **A bug kept:** the sweep's start is picked by always comparing against the
      last arc.
  - **Sprite set 2:** the points left, at most 999. Planets' are red, fleets' blue,
    faded by the zoom-out level.
  - **The zoom fade:** 1 up to zoom 580, falling to 0 at 590.
  - **The ring models:** each planet circle's ring is shown and faded. The fleet
    circles take the fleet rings in turn, placed and sized. The unused fleet rings
    are hidden.
- **The ring models** (Starmap_Initialize3D, with g_Option_RadarRange):
  - 400 rings: rrange.xvb at 0.0495 for each planet, then rrang2.xvb at 0.0295.
  - Each is turned 90 degrees, faded to 0.1, unlit and hidden, with flag 0x10 on
    and 8 off.
  - Starmap_Update3D now calls Radar_UpdateEmpireRanges first. It places each
    planet's ring at the planet's map point, sized by the owner's range.
- **A difference:** past the 400 rings the original writes on into the memory after
  them; the port wraps the index.
- **Checked on save14:** red planet coverage and blue fleet rings, each with its
  dotted outline.

## Drifting clouds, the planet sprites' pulse, the pad's glow state (2026-12-14)

- **Starmap_DriftClouds** (0x5a1190), from Starmap_Tick while no switch is under way:
  - Every 5th tick of g_Starmap_CloudClock, each cloud sprite of sets 8 and 9 drifts.
  - x, y, z and size move by sines and cosines of the clock. Each cloud's periods
    grow with its number.
- **Starmap_PulsePlanetSprites** (0x5a8670), each frame after the stars' twinkle:
  - **Known planets** (or all, with the cheat): the sprite's size becomes
    (sin(g_Starmap_AnimClock / 4 / 13 + i) / 2.5 + size) × g_Starmap_GlobalScale.
  - **Every planet's sprite** is set to white, including the colour it returns to.
- **The pad's glow state:** a mouse release sets g_CameraPad_GlowState to 2.
  - Only the space battle's SpaceBattleUI_Tick animates the glow itself.

## The story triangle (Starmap_ObjectCallback)

- `Starmap::object_callback` ports Starmap_ObjectCallback (0x5a2400), the starmap's callback object. While g_Story_TriangleActive is set and no space battle is coming in:
  - the triangle's three corners wander about their story map points by sines of g_Starmap_ObjectCallbackClock;
  - it is yellow, or red with g_Story_TriangleRed, dimmed as the battle comes in;
  - bermuda.bmp is drawn across it, additive;
  - the clock then steps 1 + rand() % 3 on the shared CRT stream.
- `Starmap::clip_and_draw_triangles` ports ClipAndDrawTriangles (0x4ff9f0): view transform, near-plane clipping (Vertex_LerpToNearPlane with its 16.16 colour lerp), projection with g_Render_DepthEpsilon, and blend modes 1–3.
  - Bug kept: kept and cut triangles take the first triangle's indices, so only a single triangle comes out right. That is all the original ever passes.
- Not verified on screen: no save at hand has the story triangle active.

## Wormhole sprites (set 7)

- `Starmap::sync_wormhole_sprites` ports Starmap_SyncWormholeSprites (0x5a2890), called from the starmap's init as in the original:
  - two points per wormhole (wormholes count from 1), at its two ends;
  - size 0, coloured from the record's RGB bytes (+0x18..+0x1a);
  - the count is 2 x g_WormholeCount;
  - wormhole.bmp as the set's texture, its flag cleared.
- The size-0 points draw nothing; the visible wormhole effect is particles.
- Still deferred: the particles.
  - The emitter list: four per wormhole, rebuilt from the records on load (ProcessSaveData) and by Wormhole_Create.
  - WormholeEmitter_Tick, Starmap_UpdateWormholeEffects, the swirl and glow lists and DrawParticleSystem (the particles object's callback 0x59fae0).
  - Why: only campaign story scripts create wormholes, and the port has none of them, so no reachable game state has a wormhole yet.
  - Note for later: the emitters and glows call rand() on the shared stream, so they must be ported before campaigns are.

## Orbit base models in the close-up

- **Starmap_LoadOrbitBaseModels (0x59fee0)** is ported as `Starmap::load_orbit_base_models`, called from the starmap init where the original calls it.
  - It loads ten orbit slots, each with three models: ur_kurbazis, ur_urbazis and ur_nehezur, from vector\talalmanyok\.
  - Each model is at 0.04 scale, in view space, turned 1.57075 about x, and hidden.
- **Starmap_UpdateOrbitModels (0x59fb00)** is ported as `Starmap::update_orbit_models`, called at the end of Starmap_UpdateSceneObjects.
  - It hides all thirty models, and sets flag 0x40 on elements 0x65..0x6e.
  - In the planet view's close-up of one of the player's planets, each orbit unit shows its model (design +0x48 - 0x4d), fading in from zoom 580 to 600.
  - The model goes round at (sin a·b·150 − 180, cos a·b·150 − 75, −700) and turns 0.01 about y.
  - Above zoom 580, each unit gets an 80×80 element at its screen point, with the design's name as the tooltip.
  - The "<text 2/5> %d" line the original formats there is never used, so it is left out.
- **New in the scene:** `Scene::add_rotation` (AddObjectRotation 0x404550).
- Checked on save23, planet 51 (Nebulae 4, one orbit unit): the base shows in front of the planet in the close-up.

## The selection box (DrawUIBox_Type2) and UIBox_Tick

- `ui/uibox.{h,cpp}` is new. It holds:
  - **UIBox_Tick (0x4a2c40)**, run in the main loop's UI tick where the original runs it. It includes UISpark_Tick (0x49b800), which moves the 1500 sparks.
    - On a view change, boxes 2–4 reset.
    - Each box's fade angle moves 0.05 a tick towards its target; on arriving, the box takes its new place.
    - g_UIBox_PulsePhase steps 0.02 a tick.
  - **DrawUIBox_Type2 (0x49dcf0)**, drawn with DrawRotoSprite (0x4fdce0).
    - The box slides to a new place unless g_UIBox2_Snap is set.
    - It is widened by sin(fade).
    - It has a row per pixel, fading in and out at both ends, in the colour × (1 − sin) / 2.
    - It has an outline of 18 pieces, each pulsing with the phase.
    - It is drawn additive, untextured, with Z off.
  - The geometry was taken from the disassembly with a small symbolic trace, because the decompile of this function is unreadable.
  - Quirk kept: DrawRotoSprite gives each rectangle's second corner the first colour. That is what makes the rows fade out at both ends.
- **The fleet panel's selected group row** is now boxed: (x + 0x27, y + 0x79, 0x78, 0xd), colour 0x22.
- **RefreshCurrentPlanetUI**: the next/previous object keys in Starmap_HandleInput now call the existing port of it, instead of logging it as not ported.
- Checked on save14: fleet 30's panel, with the selected Cirkáló row boxed.

## The top bar's lists and the overlay panels

- **TopBar_HandleMenus** (0x5594f0) runs each main loop pass after the time buttons (TopBar::handle_menus).
  - Element 6, the screen list:
    - A press with the right button goes to the starmap.
    - Holding the left button opens the list at the mouse − 0x81. Items 11 and 12 are left out.
    - Letting go on an item asks for its screen, unless that screen is locked or already on show. The tutorial's wait 0x1c planet-name check is kept.
  - Element 7, the messages:
    - Holding the right button keeps the message list open.
    - A left click asks for the messages screen when story messages are waiting, under the original's conditions.
  - Element 8, research:
    - While held, it lists the researchable items in the three columns of their groups (g_TopBar_ResearchColumnOfGroup).
    - Letting go on an item starts it with command 0x2a. Letting go on the stop button stops it with command 0x29.
    - ResearchUI_GoToTech is logged as not ported until the research screen exists.
- **TopBar_DrawMenuTexts** (0x558de0) and **MessageList_DrawLines** (0x55aec0) draw the lists' texts.
  - The screen keys come from the exe's table. The names come from texts 0x12/6, and the research column titles from 0x11/3/0x27...
  - The research money line keeps the original's float arithmetic and its doubling for double research.
- **UI_DrawOverlayPanels** (0x55a0f0), called from the starmap's draw, draws:
  - the tooltip's box, which the tooltip text had been missing until now;
  - the open lists' boxes;
  - the three boxes behind the bar's money, date and message texts.
  - The tutorial text box is left out.
- Checked:
  - save14: the screen list with Kolónia lit under the mouse, and the message list held open.
  - save5: the research list while researching, with the progress line, the Állj (stop) button and the money line.
  - save1: the research list, with the hovered item picked; it is drawn unlit because the labs are short.
  - save14 has no researchable item, so its list stays shut, as in the original.

## The console line in the top bar

- **Opening it.** Input_HandleKeys' Enter and ` cases open the console line (field 1, g_Console_Line) in debug mode or a network game, below view 13.
  - It starts from g_Console_Prefill or g_Console_PrefillBacktick.
  - Settings: 0x34 characters at (0x112, 6), font 2, colour 3.
  - Enter also clears g_MainMenu_NetErrorShown on view 15, as in the original.
- **Drawing it.** TopBar_Draw now draws the edited line, and its blinking cursor through DrawColoredBox_Thunk, which passes its arguments straight on.
- **Not ported.** Running a line (Console_ProcessCommand) is still logged as not ported.
- **IG2_DEBUG** sets g_DebugMode, for testing.
- **Checked** on save14 with IG2_DEBUG: pressing ` and typing "ab" shows the text in the bar.

## The colony screen (view 3), part 1: the scene and the camera

- **ColonyUI_EnterScreen** (0x4561d0) in `ui/colony.cpp`:
  - the screen's resets, Tutorial_SignalEvent(7), and the cursor pulled 2 % towards the centre when it is on the screen's edge;
  - the surface's picture becomes UI image 1 (g_UIImage1_FileName);
  - the ambient sounds' rand() calls (no sound yet), UIPanelSet_Reset on the colony's panels;
  - the camera from the planet's data, the glide to the next building (g_PlanetData_GlideOnEnter);
  - SyncMultiplayerState(0x26), InitGameVariables.
- **InitializeColony3DScene** (0x448530):
  - Colony_LoadPlanetWeather; the six frames and roots, the lights, the background (stretched, turned, 3000 behind) and fogalap.xvb;
  - the terrain from vector\colony\terrainobj\ with its surface type's textures, its parts by name ("tt", "fak", "tavak" lakes, "lava", "VIZ") on every level of detail;
  - the terrain's scale from its gathered vertices (g_ColonyTerrain_MeshMaxX), the planet's size, the occupancy grid (g_Colony_OccupancyGrid);
  - the buildings: CreateUnitObject at their size, their _A_/_B_/_C_/+r parts, placed on the ground by GetTerrainHeight over their gathered vertices, their footprint on the occupancy grid; the building's height goes into its record (+0x14) as in the original;
  - Weather_InitSnow (the flakes' sprite set and its exact rand() order), the two rain drop arrays, the 0x10000 jammer bytes;
  - the UI layers and the status texts and icons on the colony's frames.
- **ColonyUI_Draw** (0x45ed00): the boxes behind the panels, the panel set's glowing panels, the mouse buttons as the colony sees them, then **Colony_UpdateScene**'s camera (0x44f9e0): the turn with both buttons, glide and ease, the clamp to ±3800, the earthquake's two rand() a frame, the camera behind the pivot kept within 3900 (Point_ClampAlongLineAndShift) and above the ground, and the draw.
- **The UI tick**: Colony_UpdateSelectionKind (with UIPanelSet_Update) and ColonyView_Tick: the banner, the lens flare's size, g_GameTime_Frames, the build marker's ping-pong, the camera keys' velocities, the ambient sounds' rand() calls, and GrWar_UpdateEffects.
- **CleanupPlanet**, in part: g_CurrentPlanetID back to g_SelectedPlanetID.
- **Scene**: Model_GetNextSubObject, CreateUnitObject, the vertex gathering (StartObjectIteration), the colony's LOD threshold.
- **Core** (small, separate):
  - `colony_grid_from_surface` takes the grid to fill (the colony view fills g_Colony_OccupancyGrid);
  - GrWar_UpdateEffects is its own function (`grwar_update_effects`), and `PodDraws::live` makes the pods' draws live from game.rng, with the rising pod's six stream-0 draws; the checker keeps its recorded draws. Until now the front end never moved the landing pods.
- **Not ported yet** (logged or noted in the code): the units of a ground battle (UpdateGroundWarObjects), the roads, the building effects and markers, the sun's sprites and lighting, the weather's motion, the lakes' waves, the mouse picking, the panels' texts and buttons, building and the other commands.
- **Checked** on save14 (F3): the colony with its buildings standing on the ground, the panels, and turning the camera with both buttons.

## The colony screen, part 2: its UI elements, clicks, picking and placement

- **ColonyUI_EnterStep2** (0x45b4d0) in `ui/colony_ui.cpp`: the screen's 31 UI elements with their tooltips (text 3/1/n).
- **ColonyUI_EnterStep3** (0x45b890): which elements are on, by the planet's owner, the ground war, the info panel and the selected groups; GetFleetOwnerID (a selection of one building's turrets selects that building); the planet name's tooltip (3/3/n); the cursor shape over the scene (g_Mouse_CursorShape). The stop button follows the asm, not the decompile (on when a selected group moves or attacks, 0x500).
- **ColonyUI_Frame** (0x456c30): repair and demolish (their confirm flags), deselect, the planet's name (rename with both buttons, the info panel on a left release, back to the starmap on a right release with the original's conditions), the minimap's glide, the build list (its columns of researched buildings, the hover, a quick click, placing), the command buttons (300, 0x27, the strikes' aiming, detonate 0x12d, mines 0x134 with a one-byte argument, retreat 0x12f, building off/on 0x132, stop 0x25), the scene's click (a drag selection, selecting a building, building one with 0x1f and its sound's rand(), the "can't build here" status message), and the info panel's tax, auto-build and priority lists (0x19).
- **Colony_GetObjectIDAtMousePosition** (0x44a730): the ground groups' selection and right-click orders (attack 0x24, move 0x22, shift-move 0x23) as the original changes them; a click on a finished turret building selects its turrets. Returns the building slot under the mouse.
- **Colony_UpdateScene**: g_Colony_OwnObjectSelected; the placement model (made with its _A_/_B_/_C_ parts, removed, moved to Colony_FindPlacementSpot's spot on the ground, its ambient light 0xff when the spot is taken); the mouse's point and cell from the render's pick; the building under the mouse (g_Colony_MouseBuildingIdx0).
- **Scene**:
  - Scene_Render's pick (Pick_TestTriangles32): the nearest drawn triangle of an object with flag 0x80 under the mouse, its world point and the hit object's parents.
  - **Camera_LookAt** (0x5054c0): the colony renders with Scene_Render's look-at flag (the eye at g_View_Offset looking at g_View_Pivot), not the Euler camera. Until now its view was only right by chance at the start; moving the camera north showed nothing.
- **Core** (small, separate): `colony_grid_find_free` and the new `colony_grid_area_blocked` take the grid (Colony_FindPlacementSpot and ColonyGrid_IsAreaBlocked search g_Colony_OccupancyGrid).
- **Not ported yet**: clicking or hovering a ground unit (GrWar_CheckCoordinateCollision, SelectUnitTarget: the units' objects are not drawn yet), the landing pods' clicks, PlayRaceSpeech (sound; it draws one rand() when a speech is due), the selection's preview model, and the panels' drawing (info, selection, build list, HUD).
- **Checked** on save14 (F3): the colony centred on start, the minimap's glide north and south, clicks on a building; the checker still reaches tick 161,998.

## The colony screen, part 3: its HUD, build list, placement and info panel draws

The draw callbacks ColonyUI_Draw registers on the scene's empty objects, in `ui/colony_draw.cpp`:

- **Colony_DrawHud** (0x45cb30): the building names (Colony_DrawBuildingNames: the mafia's own names, faded from 2300 to 2800 away), the selection's square (Colony_DrawSelectionHighlight, with its two rand() calls), the self-destruct panels, the list panels (build list after 300 ms, tax, auto-build, priority), the HUD sprites (0xd, the radar 0x1c or the jammed flicker 0x1f), the minimap (Colony_DrawMinimap: the buildings' boxes, the view's corners on the ground through Camera_ScreenToWorld, clipped to the minimap), and the ground battle's sprites (retreat, strikes with their charge bars, the working building 0x2b's sprite).
- **Colony_DrawPlacementInfo** (0x45e140): the building to place (name, price, energy, workers and its animation strip), the demolish and repair confirm panels, and the repair's "yes" (command 0x133, the sound's rand()); Colony_DemolishConfirmClick (command 0x20).
- **Colony_DrawBuildList** (0x45e7c0): the self-destruct countdown, the planet name's text field, the build list (group headers, researched buildings in columns of 16, counts, colours for no builder, tutorial-disabled and hover), the tax, auto-build and priority lists, the confirm questions (Colony_DrawDemolishConfirm, Colony_DrawRepairConfirm with its cost), and the "selected" line.
- **Colony_DrawInfoPanel** (0x45d810): the take-over banner (single player), the workers and energy balance, the demolish / repair / on-off sprites of the selected building, then the starmap's Starmap_BuildPlanetProblemList, PlanetInfo_DrawTexts and SelectionInfo_Draw (now public on the starmap and shared).
- **Colony_DrawSelectionInfo** (0x4649d0): a selected building's lines (its name or mafia name, the damage bar, working with its efficiency and output by kind with the 5000 / 7000 info-tag cases, idle, or being built with its progress bar); a selection of one building's turrets shows that building; editing the planet's name with a selection ends the edit.
- **Scene**: ClipAndDrawTriangles moved from the starmap into the scene, shared.
- **Not ported yet** (logged): the battle and lens flare callback (Colony_DrawBattleAndFlare), the placement footprint (Colony_DrawPlacementGrid), the red footprints of a spied planet, g_ColonyViewData's triangles, the groups' minimap dots and selection overlays, the rain, the network banners, the ground groups' selection lines, and the preview pass.
- **Checked** on save14 (F3): the building names, the minimap's view lines, the build list opened from its button, the placement panel, a selected building's buttons.

## The research screen (view 4)

`ui/research.{h,cpp}` and `ui/research_draw.cpp` port the research screen (ResearchUI_, misc.c ≈ 94300–99100). Its state is the original's globals in the image.

- **ResearchUI_EnterScreen** (0x4f70e0), **BuildScene** (0x4f3bb0), **BuildPageScene** (0x4f20d0):
  - the lab (vector\research\screen\resbck.xvb) and the ball (focilabda.xvb);
  - the start / stop / fast-research faces and the lights (ambient, directional, the moving orange and blue);
  - the overlay objects in the original's order;
  - the page's 16 items from the page's model tables, including the race's ship models, the buildings on pages 6–9 and the generic models on page 11, each with its random turn (game_.crt.rand());
  - the wheel's tables and each page's last item moved on to one that can be seen.
- **EnterStep2 / EnterStep3** (0x4f9230 / 0x4f9740): the 25 UI elements with tooltips 4/1/n, and which of them are on (start / stop, the active research, the labs' labels).
- **ResearchUI_Frame** (0x4f8c90), **HandleInput** (0x4f7f70), **GoToTech** (0x4f8930):
  - the wheel pages 1–5 (TurnWheelToPage, RotateOptionTables, the five wheel buttons recreated) and pages 6–12 with their buttons and spark points;
  - start / stop (command 0x2a / 0x29) and fast research (0x2b);
  - the texts shown at once;
  - the arrows over the list and Page Up / Page Down in the original's page order. Page Down follows the asm (its own key-down only), not the decompile's inverted test.
- **ResearchUI_Tick** (0x4fac10): the sparks, the items' turn, the pulse and light clocks, the opening and closing frames, the labs' fades, the page angle.
- **ResearchUI_Draw** (0x4f4990):
  - the page change (out, rebuilt, in), the items placed on the turned ball (PlaceItemsOnBall, with its re-fade of every item for each one);
  - picking an item under the mouse (its name as element 0x11), the selected item flying out and turning with a drag;
  - the opening (the ball falling in, the lab parts flying in) and the closing;
  - the wheel's turn and the buttons pressed and released (PressButtonModel);
  - the panels, the labs needed by the selected item, the door, the background picture 0x34, and the ball's drag.
- **DrawPage** (0x4f9c50): the spark rays (DrawSparkRays, with the starmap's DrawArrow2D), the item's three info lines typed out, the prerequisites line, the page's list with percentages and the selection box, the labs needed and had, the active research (name, cost, days, pulsing) and the selected item's days and cost.
- **ResearchUI_LeaveScreen** (0x4f7670): with the opening animation on, the lab closes (the frame drawn and the game run until it is shut) before any view but 10, 1 and 13.
- **Top bar**: the research list's ResearchUI_GoToTech now turns the research screen to the item.
- **Starmap**: Starmap_LoadArrowTextures and DrawArrow2D (0x5ab9e0) are public; DrawLine3D's tail is DrawArrow2D.
- **Scene**:
  - Object_Create (0x403ef0) and Object_CreateEmpty reuse the parent's first free slot (no model and hidden, as UnregisterObject leaves it), as the original does; the draw order follows.
  - Scene::sub_object of an empty handle gives an empty handle.
- **Assets**: clear_texture_cache also clears the model cache. The cached models' materials pointed at the freed texture records, so the starmap drew with freed textures after the colony or research screen (white clouds, a bare minimap frame).
- **Not ported yet** (logged): the opening's laser boxes (UI_DrawLaserBox) and sparks (UISpark_Draw), the panels' effect polygons (inputs never set), the demo mode's model, and the sounds.
- **Checked** on save14:
  - F4 opens the lab with the opening animation, the texts and list;
  - Page Down and the arrows change page and item;
  - F2 closes the lab and the starmap draws as before.
- **Not checked** against the original: the ball. It is additive (Racsszin.bmp is one blue texel) and writes Z like everything under the root (0x1000f), so the items behind its surface are hidden. That follows the original's flags, but no picture of the original has confirmed it.

## The messages screen (view 10)

`ui/messages.{h,cpp}` and `ui/messages_text.cpp` port the messages screen (MessagesUI_ / MessageUI_ / MessageText_, misc.c ≈ 78590–83300). Its state is the original's globals in the image.

- **MessagesUI_EnterScreen** (0x4d53f0), **BuildScene** (0x4d1dd0):
  - the console (vector\messages\messbck.xvb) opening over the screen before, and the finalinter.bmp overlay;
  - the open message set from g_CurrentMessageID (the original's bug kept: the open index is the message's id).
- **EnterStep2 / EnterStep3** (0x4d68a0 / 0x4d6bd0): the UI elements and which of them are on.
- **The text engine** (`messages_text.cpp`):
  - MessageUI_LoadMessageFiles (0x4d4dc0): the txt / msg files of the message from uzenetek.dat;
  - MessageText_AddBlock (0x4d4bb0), MsgBlock_ParseHeader (0x4d4970), AddLine (0x4d3230), CopyLine (0x4d3740), ExpandParams (0x4d30e0, the #n# parameters), GetStyleAtLine (0x4d4ae0): the blocks, the word wrap at 0x36 letters, the "~x" styles;
  - MessageUI_LoadAnswers (0x4d41e0): the menu's steps and answers.
- **OpenMessage** (0x4d4e90), **ChooseAnswer** (0x4d6090), **UpdateAnswerHover** (0x4d6270), **Frame** (0x4d6410), **HandleKey** (0x4d9740), **Tick** (0x4d9400):
  - the list's four rows and its arrows;
  - a click on the text types the rest at once;
  - a single answer is taken by itself when the typing ends;
  - the answer's reply is added and typed.
  - The original's bug is kept: Viewed is marked at index StoryCount.
- **MessagesUI_Draw** (0x4d2180), **DrawTexts** (0x4d8510), **DrawOverlay** (0x4d82d0), **DrawMap** (0x4d9350):
  - the button's push, the camera;
  - the background picture 0x35 faded in, and 0x36 while a message is open;
  - the list rows with dates, the outline box, the answers, the typing with its cursor;
  - the cheat texts, the alien sound line;
  - the map's cheat numbers (the map itself is not ported).
- **MessagesUI_LeaveScreen** (0x4d5ee0): the console's closing loop.
- **Core**:
  - `story.{h,cpp}`: Story_OnMessageAnswered (0x5dd3c5), Story_OnMessageStep (0x5dd430) and Story_OnMessageViewed (0x5dd457), with its growing id / value arrays at 0xb83600 / 0xb83604.
  - `notify.{h,cpp}`: String_CreateLocalized (0x466540).
- **Captures** (UI_CaptureScreenToImage, 0x4f1a00): `Assets::capture_screen_to_image(n)` makes UI image 0x33+n from the screen drawn so far.
  - Starmap_Exit (0x5adf40) draws the map for capture: into 0x35 (g_Starmap_DrawingForCapture) before the options, messages and help; into 0x34 (g_UI_TransitionActive) before any screen but the colony.
  - CleanupPlanet draws the colony into 0x35 before those three screens.
  - The research screen's leave makes 0x34.
- **Draw2D::fullscreen** (UIImage_DrawFullscreen, 0x496fe0): the picture drawn at the screen's size in screen pixels, not scaled from 640×480. The captured pictures are the screen's size, so the messages and research backgrounds now line up.
- **Debugging**: `IG2_STORYMSG=3,27` (main.cpp) puts story messages of those message index records into the loaded game, dated now. No save in run/game has story messages.
- **Not ported** (logged): the videos (Bink: the talk, wait and end animations), the voices and sounds, a block's animation files (MessageAnims_GetBlockFiles), the demo mode.
- **Checked** on save14 with IG2_STORYMSG:
  - `m` opens the console over the starmap;
  - a row opens its message and the text is typed;
  - a click types the rest;
  - message 21 takes its single answer itself and adds the reply;
  - message 91 lists three answers, shows the hovered one, and adds the reply to the chosen one.
- The checker still reaches tick 161,998.

## The info screen (view 9)

`ui/info.{h,cpp}` and `ui/info_draw.cpp` port the info screen (InfoUI_, misc.c ≈ 58050–63500). Its state is the original's globals in the image; the scene's objects are the port's handles.

- **InfoUI_EnterScreen** (0x4ade50), **BuildScene** (0x4a7490), **LoadRowModels** (0x4a6f90):
  - the console (vector\info\info.xvb) with its opening, the highlight square, and the budget hexagon;
  - the eight empire buttons with their races' textures;
  - each row's planet (bolygo_<row>.xvb) and fleet flag (vector\spacewar\flag<empire>0.xvb), spinning.
- **EnterStep2 / UpdateControlVisibility** (0x4af9b0 / 0x4b02a0): the 37 UI elements and which of them are on.
- **Frame** (0x4ae3c0):
  - the empire shown;
  - a row opened, its model flying to the front, and back again;
  - the chart's statistic, the charts / scenario switch;
  - the tax, autobuild and priority press-and-hold lists (command 0x19);
  - the budget triangle (command 0x5b, three doubles; `CommandArg(double)` added) and the money limit (0x5c);
  - the list and the description scrolling, and the scroll bar.
- **Tick** (0x4b1160): the rows' moves and spins, the opening and the scenario text's fade, the panel sets, the chart lights.
- **Draw** (0x4b1110), **UpdateScene** (0x4a8ab0):
  - PlaceRowModels, ShiftRowRotations, HandleRowModelClicks (a planet opens the starmap or the colony, a fleet the starmap; the camera glides to the current planet, the original's bug kept);
  - FadeOpeningParts, PressButtonModel, HighlightStatButton, UpdateEmpireLights.
- **The draws** (`info_draw.cpp`):
  - DrawPanels, DrawLines (the rules, the empire names' underlines, the budget's release triangles);
  - DrawAssetList, DrawPlanetRow, DrawFleetHeader, DrawPlanetDetails, DrawFleetDetails, with their tickers;
  - DrawEmpireList, DrawDescriptionLog, DrawChart (the smoothed charts with their running lights);
  - DrawEmpireSummary, DrawMoneyLimitSlider, DrawBudgetPercentages;
  - the lists' texts.
- **The original's bugs kept**:
  - the row ticker restarts with the current planet, not the row's;
  - the fleet details' scroll counts lines but does not move them;
  - the description log reads back from line 184;
  - IsMouseOverRowModel compares a fleet in screen pixels;
  - the cheat's "Yours:" reads past the charts.
- **Shared**: ComposeRotationMatrix moved from research_draw.cpp to `ui/scene.{h,cpp}` (`compose_rotation`).
- **Not ported** (logged): the empire buttons' effect polygons (DrawPolygon, which the spare panel set's values can turn on), the old info screen (g_Debug_InfoOld), the demo mode, the sounds.
- The race pictures: BuildScene hides each button's group (background 3 / table / 1), and UpdateScene shows it for the empires the player has met (g_EmpireDiscoveryMatrix).
- **Checked** on save14:
  - F9 opens the console;
  - the rows show the planets with their population and morale tickers;
  - a row opens its details;
  - another empire's button shows its fleet with its flag model;
  - the charts are drawn.
- No core change.

## The design screen (view 5)

- `ui/design.{h,cpp}`, `ui/design_draw.cpp`, `ui/design_globals.h`. The screen's state stays in the original's globals (g_DesignUI_*). The C++ side holds only the design list, the scene's objects and the lights.
- **Ported**:
  - EnterScreen / Step2 / Step3, LeaveScreen (the closing loop and the capture), Frame, OnKey, Tick;
  - EndNameEdit and CancelEdit, called from Input_HandleKeys' Enter and Escape in view 5;
  - BuildDesignList, StartNewVersion;
  - LoadScene, LoadChassisModel, UnloadChassisModels;
  - the pods: UpdatePods, ColourPod, UpdatePodVisibility, UpdatePodPicking;
  - UpdateButtonTextures;
  - the item carousel: LoadCarouselModels, UpdateItemCarousel, UpdateCarouselHover, ShowCarouselTooltip, FitCarouselItem;
  - IsRightPressOnModel, UpdateScene (the panels, the button presses, the model drag and spin, the DrawPolygon lines), Draw (the list's scroll bar);
  - DrawTexts (decoded from the asm: there is no decompile), DrawMenus.
- **Commands**: 0x33 (a design kept) and 0x34 (units sold) go through sync_multiplayer_state, and the core's design_commands acts on them.
- **The original's bugs kept**:
  - the slot type's name is read from the wanted model's layout;
  - the pods' and the carousel's screen points are scaled by the width on both axes;
  - the carousel's point is the stored position x 16384 through the camera, not where the item is drawn;
  - FitCarouselItem recalculates the selected design's stats every frame of the fly-in;
  - the tooltip element 0x55 is hidden and shown again in the same frame.
- **Core**: `Game::design_list_rebuild` is set by the front end. The design commands call it for DesignUI_BuildDesignList when the player's design screen is up; before, that call was logged as not ported.
- **Scene**: `Object::drawn` (+0xc0, the object's view-space place as last drawn) is set in draw_model. This is an approximation: the original's writer was not found.
- **uibox**: DrawUIBox_Type3 (`draw_ui_box_type3`) shares DrawUIBox_Type2's body with its own globals and no snap.
- **uiprim**: DrawPolygon (`draw_polygon`).
- **Not ported** (logged): UI_DrawLaserBox and UISpark_Draw (the opening's panel outlines and sparks), DrawBoxOutline_NoCorners (the carousel hover's row), the demo mode, the sounds.
- **Checked** on save14:
  - F5 opens the screen, with the list, the values, the slots and the chassis model;
  - r makes a copy: edit mode, the OK / cancel / auto-design / empty buttons, the pods lit, the name's edit;
  - Escape drops the edit;
  - setup_check still stops at tick 161998.

## The trade screen (view 8)

- `ui/trade.{h,cpp}`, `ui/trade_draw.cpp`, `ui/trade_globals.h`. The screen's state stays in the original's globals (g_TradeUI_*, the market's g_MarketSlots). The C++ side holds only the scene's objects and lights.
- **Ported**:
  - EnterScreen, HandleTradeUISelection (the elements), HandleTradeUIScroll (which are on), LeaveScreen (the closing loop and the capture), HandleInput, HandleTradeUIKeyboardInput, Tick;
  - the lists: CountOffers, DrawOfferRows, DrawScrollBar, the Select{Ship,Tank}OfferRow pair, Find{Next,Previous}AvailableMarketItem, UpdateShownOffer;
  - the destination planet list (DrawPlanetList, RefreshTradeUI) and the pod list (DrawTradeUITooltip);
  - BuildScene, UpdateScene (the opening, the lights, the ticker's panel, the goods, the tint), UpdateTradeUIForItem, UpdateTradeUIObjectPosition;
  - HandleTradeUIMouseInput (the offer's details);
  - DrawTicker, QueueTickerText;
  - Draw, DrawTexts (the orders in their viewport).
- **Commands**: buying is command 0x51 with the 0x98-byte order (g_TradeMessageData_Buffer) through sync_multiplayer_state. The core's trade code acts on it. A hull-5 buy signals tutorial event 0x27.
- **The original's bugs kept**:
  - the item lines of the details move by −d where the rest moves by +d;
  - the preview's two panels take their x from stale stack slots: 1 − alpha, and the last OpenFrame / 50;
  - Find{Next,Previous} scroll by only one row;
  - a list switch keeps the old row number and clamps it to the new list's count;
  - the preview stays up after its offer is sold out (the selection is gone).
- **Not ported**: the sounds. An unknown chassis (> 0x19) loads no model; the original reads an uninitialised name.
- **Core**: no changes.
- **Checked** on save14:
  - F8 opens the screen with both lists;
  - a click selects an offer: the model slides in with its details; + and the keys work;
  - holding Cél lists the trade planets, and releasing it sets the destination and the delivery time;
  - OK buys: the money drops, the offer leaves the market, the order shows in the orders panel;
  - leaving and coming back plays the closing and opening animations.

## The help screen (view 1)

- `ui/help.{h,cpp}`. The state stays in the original's globals (g_HelpUI_*): the topic records, the wrapped text, the line table and the picture names. The C++ side holds only the overlay objects.
- **Ported**:
  - EnterScreen (the return view past messages and options, the opening, helpmain.txt's `<TOPIC>` and `<SUBTOPIC>` entries), CreateControls, Frame (the scroll buttons, dragging the scroll bar, Back), Tick, LeaveScreen (the closing loop);
  - the text: LoadTopicText (the `*`, `+` and `-` line marks), WrapLine (69 columns), BuildLineTable, ParseTagAt (`<C>`, `<F>`, `<P>`, `<SUBTOPIC>`);
  - the pictures: LoadTopicPictures (UI images 0x23 on, from `..\help\`), DrawPicturesAbove, DrawVisiblePictures, and UIImage_BltRect's clipping to the viewport;
  - BuildScene, DrawPanels, DrawScrollbar, RenderCallback (the topic and subtopic lists and their clicks, the text with its tags), Draw (the tinted capture, the panels' effect lines).
- The CRT static initialisers that set g_HelpUI_TopicRowStep, SubtopicRowStep and SubtopicX (0x4a3680, 0x4a36a0, 0x4a36b0) don't run in the port. EnterScreen sets the three instead.
- **The original's bugs kept**:
  - the topic panel's effect lines take the scroll bar panel's brightness;
  - DrawVisiblePictures places a picture one line low (it sums the heights from the second shown line up to its own);
  - a subtopic near the end backs up by the topic panel's height, not the text's.
- **Not ported**: the opening's laser boxes and sparks (UI_DrawLaserBox, UISpark_Draw).
- **Core**: no changes.
- **Checked** on save14:
  - F1 opens the screen over the tinted starmap;
  - clicking topics opens their text with colours, fonts and pictures, and shows their subtopics;
  - the scroll-down button scrolls to the end, and the pictures above the first line are clipped to the text;
  - Back returns to the starmap.

## The options screen (view 13)

- `ui/options_screen.{h,cpp}`; the switch table's helpers in `ui/options.{h,cpp}`. The state stays in the original's globals (g_OptionsUI_*, g_OptionSwitches_*, g_SaveSlots): the sliders, the 24 slot headers, the 16 switch records.
- **Ported**:
  - EnterScreen (the return view past help and messages, the slider records with their "- " labels, the slot headers, the scene's overlay objects, the tab's sliders), EnterStep2 and EnterStep3 (the elements, the tutorial's extra one), Frame (quit and its confirmation by Save, the save name's text edit, load, the slot list, dragging the sliders, Back, the tabs, the graphics presets), Tick (now called from the 10 ms tick like the original's), Draw (the tinted capture), LeaveScreen (the closing loop, the options applied, the pause restored);
  - DrawPanels (each button's panel opening at its stage of the opening, the slot list's effect line, the flashes, the slider tracks, the tabs, the presets), DrawTexts (the sliders' texts and bars, the buttons, the slot list, the tabs, the presets, the name being edited), DrawSwitches (a click steps the value and makes the preset custom);
  - SaveNamedGame and CancelSaveName, from Input_HandleKeys' Enter and Escape in view 13's text edit;
  - InitializeScriptEngine's switch labels, Options_ReadSwitchValues, Options_UpdateSwitchEnabled, and Options_SaveTableToRegistry's options (`options_set_defaults` now reads the switches).
- **The saves**:
  - a slot shows the port's `save<N>.ig2save` in `--save-dir` when there is one, else the original's `Saves\save<N>.sav` in the game folder;
  - Save writes `save<N>.ig2save` into `--save-dir` (the port writes no original saves); without `--save-dir` it reports "not ported" and writes nothing;
  - Load starts the program again on the slot's file (with the same game folder and `--save-dir`, without `IG2_INPUT`), since a Game can't be swapped under the screens. ProcessGameSaveLoad's tail (SetGameSpeed, the start view, the IsPlanetOccupiedByPlayer loop that sets the requested colony view) is not replicated: the fresh start does its own set-up.
- **The original's bugs kept**:
  - SaveNamedGame's branch for return view 11 sits inside `< 11` and can never run;
  - in the tutorial, the second quit panel reuses panel index 2;
  - the quit panel's stage reaches 102 at the end of the opening; at exactly 66 it keeps the save panel's stage.
- **Not ported**: the opening's laser boxes and sparks, the sounds and the volumes' effect, the gamma ramp, the registry (the settings last until the program ends), the load's race video (taken as played), the main menu's and the network game's paths, the tutorial voice.
- **Core**: no changes.
- **Checked** on save14:
  - Escape opens the screen over the tinted starmap with the graphics tab, the switches and presets, and the slot list (the original's saves);
  - the sound and game tabs switch, and a switch click toggles its value;
  - a slot click selects it, Save opens the name edit (typing replaces the name), Enter writes `save4.ig2save` and goes back to the starmap;
  - Load on that slot starts the program again on it.

## The spies screen (view 7)

- `ui/spies.{h,cpp}` (the screen's logic), `ui/spies_draw.cpp` (the scene and the drawing), `ui/spies_globals.h` (the original's globals' addresses). The state stays in the original's globals (g_SpyUI_*, g_Spy_Records, the report queue).
- **Ported**:
  - SpyUI_Enter, CreateElements, Refresh, Close (the closing loop), Tick, HandleArrowKeys, and ProcessSpyUIAction: a new order, fire with its confirmation, call back, send (command 0x49), cancel, the mission, empire and target lists (open on a press, pick on the release), the training levels, the reports' buttons (again, OK, hire, the double agent's choices), the skill points, the dragging of the carousel;
  - SpyUI_InitializeScene, UpdateScene, UpdateAgentCarousel (the twelve places, their fade, the status icons with the mission's timer, a click on a face), TurnCarouselToSelected;
  - SpyUI_Draw (the lists' and the buttons' panels), DrawReports and the agents' names, DrawInfo (every report type's texts, the agent, the skills, the order with its days, chance and cost, the agent's mission), DrawActionMenu.
- **The original's bugs kept**: the target list of chassis takes only those whose small byte is 0, with no cheat override; the type 7 mission report shows item P2 (the register's value); the "+" for the skills shows only in states 1 to 3.
- **Guarded where the original reads out of bounds**: the selected agent with no place (the original reads place -1); a target list with no rows (the original divides by zero).
- **Not ported**: the sounds, the face animations on the circle (anim\\fejek\\*.ani), the demo mode, the text slope (the port's text does not slant).
- **Core**:
  - `estimate_spy_evade_chance` in `core/espionage.{h,cpp}` (EstimateSpyEvadeChance, 0x59e5c0), for the order's chance;
  - `get_spy_mission_chance` in `core/ai_daily.{h,cpp}`, a wrapper of the AI's GetSpyMissionChance (0x59e860).
  - The checker still reaches tick 161,998.
- **Checked** on save14:
  - the screen list opens the screen with its opening; the reports show one after another and OK drops each;
  - the carousel turns to a clicked face and centres it; the status icons show the mission timer;
  - the mission list, the empire list and the planet list pick on release; the order shows the days, the chance and the cost;
  - send puts the agent on its mission (100 days), and the countdown runs on after leaving and reopening the screen.

## The diplomacy screen (view 6)

- **Files**: `ui/diplomacy.{h,cpp}` (the texts, the offers and answers), `ui/diplomacy_menus.cpp` (the 66 pop-up menus: DiplomacyUI_SetupBaseMenus, SetupMenus, SetupPartnerMenus, FillOfferMenus, BuildSpecialsMenu, DiploMenu_Draw, DrawSubmenu, PlaceSubmenu), `ui/diplomacy_conv.cpp` (DiplomacyUI_HandleConversation, 0x489d10), `ui/diplomacy_draw.cpp` (BuildScene, UpdateScene, AnimateScene, UpdateEventSquares, ClickEventObject), `ui/diplomacy_globals.h` (the original's globals in the memory image).
- **Covers**:
  - the opening and closing (the background, the tube, the empires' balls with their race squares and lights), the chosen empire's information panel, the event squares;
  - the menus: hover, held clicks that open the submenus, release to pick; the menus' rows built from the game (the inventions by group, the planets, the empires, the hostages, the specials);
  - DiploText_Compose's sentences from diplomac\*.eng, the offer's line, "send now" / "cancel", the two-stage exchange ("offer X for Y"), money from the menu;
  - offers (command 0x3e), answers (0x3f) and taking back (0x40) through the core; the answers shown and dropped with OK.
- **The original's quirks kept**: the stage-1 hover reset checks menu 20 but clears the submenus of menu 21's items; GetDiplomaticRelationship's argument orders (the player's request in block A, the answers' (ID, player, 3, …) in blocks E and F); case 5 of the send with TmpValue = OfferKind = OfferValue = 0; with no event chosen the event record before the first is read (event_rec(-1)).
- **Filled per screen**: Diplomacy_LoadTextStrings' tables and g_InventionGroupNames (LoadInventionGroupNames, 0x4f7610: text 4/3), which LoadGameTextFiles fills at the start in the original.
- **Not ported**: the sounds, the heads' animations (anim\fejek\*.ani); the circle (kor.xvb) they play on stays hidden, as its texture would show only the file's placeholder picture; the tutorial's signal, the demo mode.
- **Core**: `diplomacy_relationship` in `core/diplomacy.{h,cpp}` (GetDiplomaticRelationship, 0x47d9c0), and the comment on its categories 1–4 corrected. The checker still reaches tick 161,998.
- **Checked** on save14: F6 opens the screen with its opening; OK drops the pending answer; "Negotiate" and "Talk about something" open their submenus while held; releasing on an item composes the sentence; "Cancel" takes it back; "Send now" sends it and the empire's answer shows; "Offer something for something" lists money, info, planets and the twelve invention groups, and picking an invention goes to the exchange's second stage.

## The space battle screen (view 11)

- **Files**: `ui/space_battle.{h,cpp}`; the battle group in `ui/starmap.{h,cpp}` (g_SpaceBattle_SceneGroupObject under the world, with Starmap::battle_scale, battle_shift and battle_update_scene for SpaceBattle_ScaleScene, ShiftScene and UpdateStarmapScene); `ui/scene.{h,cpp}` (world-space lines, `set_rotation_matrix`, `multiply_scale`, `model_id`, sprite sets that draw a model per point, `draw_lines_3d`).
- **Covers**:
  - SpaceBattle_EnterView (0x569f30): the locks, the detour through the starmap when the battle is not entered from it, the scene;
  - SpaceBattle_SetupScene (0x5764c0): the starmap's camera kept, the origin shift, the group, the wings' models, the planet with its two cloud layers, each object's model (CreateObjectModel, with its ambient light), the 40 debris, the shot types' objects (ShotEffects_LoadModels), the five effect sprite sets and their textures, the 1000 background stars (srand(0x66)), the grid, the camera's start turn (GetOwnerCentre);
  - the glide in from the starmap (StartCameraGlide, StepCameraGlide with EaseInOutQuad and the log-scale distance) and the scale 2500 at its end; the glide out (StartLeaving, scale 0.0004) and LeaveView's two calls, FreeScene, and space_battle_finish for an ended battle;
  - SpaceBattle_UpdateCamera (the draw camera following at 0.85), SpaceBattle_Draw (the look-at render, near plane at a sixth of the distance, the retreat and formation texts faded with the glide), TwinkleStars, BuildGridLines (including its first record left unwritten), SpaceBattleUI_Tick (the camera kept over the grid, the buttons' fades, the formations through the core's space_battle_apply_formation, space_battle_update_status every 6 ticks).
- **Fix in mainloop.cpp**: g_InUpdateLoopFlag (0x9a30c0) cleared after the update loop, as the original does.
- **Core** (small, separate): `space_battle_setup_scene_state`, `space_battle_scale_scene`, `space_battle_free_scene_state` and `space_battle_add_object_lines` in `core/spacewar.{h,cpp}`: the simulation's parts of SetupScene, ScaleScene and FreeScene, split out so the screen calls the core's code. None of it runs during a simulation step.
- **Not ported**: the panels and buttons, the HUD and line overlay callbacks (SpaceBattle_DrawHud, DrawLineOverlay, DrawProjectileMarkers), the selection models and rings, the battle editor, the network game's end, the sounds and music. (The mouse, keys, focus glide and shot camera: see the next section.)
- **Checked** on check98240: the battle opens with the glide from the starmap down to the battle, the planet and its clouds, the grid, the ships and the debris; the quick check from s178800 gives 12002 simulation steps, 0 with differences.

## The space battle's mouse, keys, focus glide and shot camera

- **Files**: `ui/space_battle_mouse.cpp` (new), with `ui/space_battle.{h,cpp}`; one declaration in `core/spacewar.h` (`toggle_ship_selection`, already in `spacewar.cpp`).
- **Covers**:
  - SpaceBattle_CreateUIElements (0x56a440): the 0x2e elements over mask 0x1f (the minimap, the weapon and formation buttons, the switches, the camera pad, the battle's view), 2..0x23 disabled until the panels enable them.
  - SpaceBattleUI_Frame (0x56a300) and SpaceBattleUI_HandleClicks (0x588510): each of the ten battles made current in turn; the mouse's buttons and place into the battle record; the minimap moves the look point; the camera pad (overview from above and at an angle, turn, zoom, tilt, with g_CameraPad_Glow); the fighters' panel (the attack slider, the three switches, Auto); the unit panel's focus button and drag; the weapon buttons (choosing the weapon cursor, command 0x44f for the weapon mask, retreat's confirmation, the formation's choice and start).
  - SpaceBattle_HandleMouse (0x58c0a0), after the render: the mouse's point on the battle's plane (Camera_ScreenToWorld), the box selection (with the selection before it kept for the right button and for shift), the height drag (StartHeightDrag), the camera's turn with a held button, left clicks (ClickSelect, ToggleShipSelection in the core, ToggleDefenceSelection with its slip: with nothing selected it selects object k, a ship) and right clicks (OrderAtCursor: commands 0x70 move, 0x71 attack a ship, 0x73 attack a defence, 0x74 a defence's target, 0x44e special weapon fire).
  - SpaceBattle_UpdateHoverAndBox (0x58b560): the box's four lines (DrawLine_TableColour, colour 7) and the selection from it; otherwise the object under the mouse (+0x1d20, kind +0x1d24) and the cursor's mode (select or attack).
  - SpaceBattle_HandleKey (0x56b290): C the shot camera, G the grid, A every own ship (SelectAllOwn), 1..9 a group (SelectGroup) or with Ctrl its key (AssignGroupKey), the arrows and the keypad's + and -, Scroll Lock's unread flag; with the cheats on, U and R (retreat, 0x72).
  - The focus glide: ToggleFocusCamera (0x58fa20), StartCameraGlide's focus branch, StepCameraGlide's following of the focus (GetFocusCentre, 0x58aba0) and its leave when none of them is selected any more, ReverseCameraGlide (0x58a1f0), the panel glide's fade (+0x200c).
  - The shot camera (SpaceBattle_UpdateCamera's part and the draw's): the eye on the first live shot, glided to and then held; the core's shot sprites already hide that shot.
- **The original's own behaviour, kept**:
  - The glide sets the view's half width (g_ScreenWidthHalf, +0x2010) to a literal 320 (160 when focused), so above 640 wide the battle's centre is left of the screen's middle; the picking uses the same value.
  - The press point (g_Mouse_LeftPressX / Y) is the previous frame's mouse, as in the window procedure, so a scripted move and press in one frame start from the old place.
  - The shift box counts every own defence, kept or not.
- **Port detail**: the port's world x points the other way from the original's (as on the starmap), so the battle's Camera_ScreenToWorld applies the -0.01 guard with x mirrored, like `Starmap::screen_to_world`.
- **Not ported**: the battle editor's keys (EditorMode is never set without the editor), the cheats Q (SetupScene again) and Backspace (RemoveShipFromSpaceBattle) (both `not_ported`), the click sounds and the race's spoken answers (only g_LastCombatSpeechTick moves), the panels' draw (the buttons' elements stay where CreateUIElements puts them until it is ported).
- **Checked** on check98240 with IG2_INPUT (inputs after frame 5800: the battle starts later when minimized): the hover finds own (select) and enemy (attack) ships; a box over the screen selects the own ship in view; a right click sends 0x70 inside the battle's box; A, 1 and the arrows; C switches to the shot camera and back.

## The ground battle's units (the colony view)

- **Files**: `ui/colony_war.cpp` (new), with hooks in `ui/colony.{h,cpp}`.
- **Covers**:
  - ColonyEffects_Load (0x40ba60), only the models the units use: racs2.xvb (the selection grid), akna.xvb (the mine), manipulated.xvb (the manipulation sign), hordozo.xvb (the carrier).
  - UpdateGroundWarObjects (0x4188b0), for each used unit when the colony scene is built, and through the core when a unit is added while the colony is shown:
    - a mine: akna.xvb at its cell's middle on the ground (GetTerrainHeight);
    - a tank: the chassis's model from its folder (by the chassis record's +0x34), with the owner's texture (at most 10), GrWar_UpdateUnitPosition and the ambient light;
    - the tank's gun (the design's first weapon, else the second one; the two special cases 0x11 and 0x12 with their fixed scales);
    - a turret's gun;
    - a unit being built of the player's, half transparent;
    - the selection grid, the manipulation sign and the carrier.
  - GrWar_UpdateSelectionVisuals (0x41a4b0), each frame for each used unit, from Colony_UpdateScene:
    - the bob;
    - the planet's visibility byte, recomputed and restored afterwards;
    - an enemy's hidden mine;
    - the advanced radar;
    - the turns;
    - GrWar_SetMoveTarget;
    - the speed factor (+0x150);
    - the body and gun matrices and places (the drop offset when +0x278 bit 8 is set);
    - the pulse of a unit being built;
    - the grid's and the sign's fade and turn;
    - the carrier;
    - the hides for dead and unseen units.
  - UnregisterPlanetObjects when the colony view closes.
  - GrWar_RemoveOneTank's unregistering of the body and gun: the screen sees, each frame, which units the core removed. The grid, the sign and the carrier stay, as in the original.
- **Writes to the game state**: like the original, these functions write the unit's own fields (+0x188 flags, +0x1d4..+0x1dc, +0x150, +0x40 matrix, +0x284) and briefly the planet's visibility byte. They run only in view 3, which the checker never enters.
- **Core** (small, separate):
  - `Game::ground_war_objects`: a std::function, like design_list_rebuild. AddTurretToPlanet, GrWar_PlaceMine and AddTankToPlanet call it in place of their not_ported (three one-line edits in `core/grwar.cpp`). The colony screen sets it while it is built.
  - `grwar_update_unit_position` and `grwar_set_move_target`: wrappers in `core/grwar.{h,cpp}` that let the screen call the core's GrWar_UpdateUnitPosition and GrWar_SetMoveTarget.
- **Folders**: the original's folder strings use '/', which the data files' names don't. The screen turns them into '\\'.
- **Not ported**:
  - the shadows (GrWar_DrawUnitModel draws rand());
  - the path marks;
  - the projectiles and effects;
  - the HUD (GrWar_RenderHUD);
  - the groups' selection overlay;
  - the minimap's unit dots;
  - the camera following a unit;
  - the mouse orders.
- **Checked**:
  - On check98240's planet 52 (F3, then the minimap): 20 of the player's tanks on the ground, with the owner's camouflage and their guns.
  - The quick check from s178800 gives 12002 simulation steps, 0 with differences.
  - The full check from s1200 gives 120294 simulation steps, 0 with differences, and no fleet record differences.

## The colony screen's keys and its leave (CleanupPlanet)

- **Files**: `ui/colony_keys.cpp` (new), `ui/colony.cpp` (leave), `core/archive.cpp`.
- **Colony_HandleInput (0x458410)**, the colony screen's part of Global_HandleInput:
  - 4..9: select a numbered set, with Ctrl remember the selection as it (+0x108 + key);
  - the camera's held keys: numpad + and - (g_ColonyCam_ZoomKeys, which the camera already read but nothing set), the arrows (g_ColonyCam_ArrowKeys);
  - i: the information panel; s: the selected tanks stop (GrWar_StopSelectedTanks, command 0x25);
  - e: the selected building switched off or on (command 0x132); Shift+Delete: it is demolished (command 0x20, with the blast sound's rand());
  - Page Down / Page Up: the next or previous of the player's planets (Shift: any known one), locked as the F-keys are;
  - a: every placed tank of the player's selected; c: the next camera preset (the fourth follows the selected unit);
  - End: the building names on or off (Options_ReadSwitchValues; the registry write is not ported);
  - r with the cheat: retreat (command 0x12f).
  - Not ported: the other cheat keys (logged), PlayClickSound and PlayRaceSpeech.
- **CleanupPlanet (0x456ae0)**, the screen's leave, now in the original's order:
  - g_CurrentPlanetID is g_SelectedPlanetID while it runs and comes back at the end. Before, the port left it at the old planet, so Page Up / Down showed the same colony again.
  - g_ColonyViewData's lists cleared, g_Colony_PreviewModel, g_PreviousViewMode, the folders reset;
  - g_Planet_IsUnderInvasion from GrWar_GetWinner, command 0x26 with -1;
  - the camera (centre, zoom, pitch, yaw) kept in the planet's record for the next visit.
- **ResolveFilePath's separators** (`core/archive.cpp`): every '/' becomes '\' before the lookup, as in the original. The exe's folder strings are written "vector/colony/"; the ground units' tank models failed to load without it.
- **Traced, not a bug**: after F2 from the colony on check98240, F3 seemed to do nothing. A space battle at the planet starts around frame 540 and the game switches to the battle view (11), where the F-keys are locked, as in the original.
- **Debugging**: IG2_MINIMIZED starts the window minimized; shots still render.
- **Checked**: quick 12002 steps and full 120294 steps, 0 with differences, no fleet differences. On check98240 (minimized): c changes the camera preset; Page Down twice and Page Up move between the player's colonies; the tanks still load.

## The ground units' overlay on the colony screen

- **Files**: `ui/colony_war.cpp`, `ui/colony_draw.cpp`, `ui/draw2d.cpp`; core: `core/grwar.cpp`, `core/grwar.h`, `core/game.h`.
- **UnitGroup_DrawSelectedOverlay (0x419c30)**, for each selected unit, from GrWar_InitializeBattleEnd:
  - the ground quad (UnitGroup_DrawGroundQuad 0x41c030): friend.bmp under the player's units, enemy.bmp under the others';
  - the target's marker (UnitGroup_DrawTargetMarker 0x41c310): nyilak.bmp on a unit, epuletkij.bmp on a building, once a frame each;
  - the count of tanks alive (above one) and the retreat text over the unit;
  - +0xe8 halved each frame it is drawn, as the original does.
  - The two textures pairs are ColonyEffects_Load's (+0x14c..+0x158 of the planet record), loaded with the units' models.
  - Fixed: GrWar_InitializeBattleEnd clears every unit's +0x124 (and the buildings' marks) before any overlay. The port had cleared and drawn in one loop.
- **The minimap's unit dots** (Colony_DrawMinimap): green for the player's, red for the others', the selected pulsing. Draw2D::dot is DrawDot (0x46ce90); its triangle is moved a quarter pixel, so it lights the same single pixel under OpenGL's pixel centres.
- **UnitGroup_UpdateSmokeAndPulse (0x41cd80)**, in the core's GrWar_UpdateEffects, every 5th frame on the colony screen, for every planet's live units:
  - a unit below half its first member's hit points on the planet shown puts out two puffs of smoke. That is 18 rand() calls from the CRT stream the simulation also uses, so it is in the core.
  - The puffs go to the screen through Game::ground_war_smoke. Drawing them is logged as not ported.
  - a selected unit's quad and marker shrink in from the selection's 300, then pulse (+0xec..+0x100).
- **Colony_DrawSelectionInfo, kind 1** (ground units, not one building's turrets):
  - one unit: its design's name (a turret's or mine's text instead), the chassis at the bottom, the owner's race, the health bar, the orders' lines;
  - several: their count and the first one's owner;
  - then the equipment shown in turn, a new one every 120 frames (Colony_GetSelectionItemShown 0x4312f0).
- **Checked**: quick 12002 steps and full 120294 steps, 0 with differences, no fleet differences. On check98240, after a: the rings shrink in and pulse, the counts show over the tanks, the minimap has green dots, the box reads "20 kiválasztva".

## Clicking a ground unit

- **Files**: `ui/colony_ui.cpp`, `ui/colony.h`.
- **SelectUnitTarget (0x4197a0)**: of the live units under the mouse that are the player's or an ally's, the nearest on screen. It compares the mouse in 640x480 units against screen pixels, as the original does. The orders and selection that use it were already ported.
- **GrWar_CheckCoordinateCollision (0x413ca0)**: a circle of 35 units projected, at least 10 pixels. Both mouse coordinates are scaled by the screen's width (the original's slip). Wall turrets (designs 0xa1..0xa4) and hidden units are never hit.
- A world object's drawn place (Object::drawn) is in the scene's own units. The hit test uses it as it is; multiplying by 1024 would make every radius the 10-pixel minimum.
- **Checked** on check98240: after a, a click on one tank selects it alone, and the box shows "Mega tank", the owner, the health bar, the range and the chassis.

## The colony camera following a unit

- **File**: `ui/colony.cpp` (the camera, grwar.c 0x451000 onward).
- With g_ColonyCam_Follow on (c's fourth preset), the camera sits 90 units above and 130 behind the first selected live unit. It turns toward the unit's heading by at most 0.025 a frame (g_ColonyCam_FollowAngle). The free camera is skipped.
- With no unit selected, the follow switches off.
- **Port difference**: where every selected unit is in a pod or not placed, the original reads past the unit list. The port leaves the camera where it was.
- **Checked** on check98240: a, a click on a tank, then c three times puts the camera behind that tank.

## The landing pods' clicks

- **File**: `ui/colony_ui.cpp` (Colony_GetObjectIDAtMousePosition 0x44a730).
- When the player has units waiting in orbit over another's planet:
  - **a left click on a landed unit of the player's** at the mouse's cell opens it (GrWar_SetSelectedUnitID 0x42d790: +0x278's landing bits, +0x188 bit 2 cleared);
  - **a left click on another's unit** goes on to the right button's part;
  - **a left click on an empty cell** lands the first waiting unit there (the core's grwar_land_unit, GrWar_SetCameraTarget).
- **A right click** lands every waiting unit near the cell (the core's grwar_land_troops, UpdatePlanetViewPosition).
- **Not exercised**: none of the saves at hand has the player's units waiting to land.
- **The waiting unit's design name** (Colony_DrawPlacementInfo 0x45e4a0..0x45e576, from the disassembly): with a unit of the player's waiting to land, the first waiting unit's design name is drawn at (0x2c, 0x8d). The second loop drops the owner test, so this unit can be another empire's, as in the original. Not exercised either.

## A spied planet's red footprints

- **Files**: `ui/colony_draw.cpp`, `ui/colony.cpp`, `ui/colony.h`.
- **Colony_DrawRedFootprint (0x41bc80)**, called from Colony_DrawHud on another's planet that the player has not taken or allied with:
  - each building's footprint is two triangles of hazalap.bmp (ColonyEffects_Load's +0x15c), 0x29 units a cell;
  - they sit 15 below the ground at the building's cell (at 0 beyond cell 800), in colour 0x80ff0000, mode 1.
- **Checked** with the condition forced on for a moment on the player's own colony (check98240), then reverted: the footprints sit under every building. No save at hand opens a spied planet.

## The placement grid

- **Files**: `ui/colony_draw.cpp`, `ui/scene.cpp`, `ui/scene.h`, `ui/colony.h`.
- **Colony_DrawPlacementGrid (0x44d290)**, from Colony_DrawHud while a building is being placed, unless the mouse is off the ground:
  - the cells around the mouse's cell (the building's cells plus one on each side; odd sizes shift half a cell) each get a square 10 below the ground, red (0x80be0000) where g_Colony_OccupancyGrid is taken, grey (0x8082889b) where free;
  - the live units' cells count as taken for the time (+8, then -8, as Colony_FindPlacementSpot does);
  - the place found (g_Colony_PlaceSpotX / Y) is outlined 1 below the ground in 0x80e6e600, a line a cell, the far edges first.
- **Scene::draw_line_3d** is Draw3DLine (0x4fe6b0): a view-space line cut at the near plane, alpha blended, Z tested and written. g_Render_LineZOffset is never set, so it is 0.
- **Checked** on check98240: a click on the build list, then the mouse over the ground, shows the grid, red over the tank factory's cells.

## The landing zone's outline

- **Files**: `ui/colony_draw.cpp`, `ui/colony.cpp`, `ui/colony.h`.
- **Colony_DrawHud (0x45cb9b..0x45cc3a)**: on another's planet, while one of the units there waits in orbit (+0x18b bit 8), the planet's ground record's 14 lists are built if they are not (+0xa8) and drawn, each with its landzN.bmp, a triangle at a time, mode 3.
- **ColonyGround_GenerateOutline (0x40b010; its log calls it GrWar::GenerateKorvonal)** builds them:
  - the proximity grid is built if it is missing (the core's colony_build_proximity_map), as in the original;
  - every cell (4..191 each way) near a building or taken (g_Colony_OccupancyGrid) gets its eight neighbours' test as a mask; a cell with all eight is skipped; the switch's table (48 masks) gives the edge piece 1-14, and other masks are logged and skipped;
  - **ColonyGround_AddCellQuad** adds the cell's quad (41.78 wide, 3 below the ground, colour 0x80ff0000) to that piece's list. Its corners' heights are read at the wrong corners, as in the original.
- **The port** keeps the lists in the front end, per planet. The core's retreat and the colony's closing clear +0xa8, so they are rebuilt next time.
- **Checked** with the condition forced on for one run on the player's colony (check98240), then reverted: a red outline runs around the town, 11 cells out. No save at hand has units waiting over another's planet.

## The damaged units' smoke

- **Files**: `ui/colony_war.cpp`, `ui/colony.cpp`, `ui/colony.h`, `ui/scene.cpp`, `ui/scene.h`.
- **CreateVisualEffect (0x428f70)**: the core's UnitGroup_UpdateSmokeAndPulse hands each puff (its 9 rand() calls stay in the core) to Game::ground_war_smoke. The front end puts it on the planet's +0x1bc effect list (g_ColonyFx_Cloud2List, kind 3) with the original's tests: views 3, 2, 15, 13; the list's planet; owned, allied (+0x8b1) or seen (+0xa4) unless a network battle is on there.
- **GrWar_UpdateEffects' list part (0x420400..0x420582)**, after the core's grwar_update_effects, in view 3 every 5th frame:
  - the smoke fades by 15 a step (4 past 190) and goes past 240;
  - it moves by its speed, which keeps 0.97 of itself, and grows by 0.5;
  - past 190 each colour moves a fifth of the way to the average, truncated;
  - a dropped particle takes the last one's place, which is looked at next.
  This part draws no rand() for smoke. The other kinds of that list (buildings' effects) are not made in the port.
- **Colony_DrawEffectLists (0x40a450)**, the effect frame's callback (as ColonyEffects_Load registers it), draws the list unless g_UI_AnimInProgress, with **Scene::draw_particle_system** (DrawParticleSystem 0x501af0):
  - each particle is a screen-facing square of size x 2, not cut at the near plane;
  - its colour is darkened by the fade;
  - its texture frame is clamped to the texture's;
  - the list's mode (+0xc, 0 here) picks added, darkening or alpha-blended drawing.
  The texture is rcloud.bmp (ColonyEffects_Load's +0x1cc).
- **CleanupPlanet** drops the lists.
- **Checked** with every unit puffing smoke for one run (check98240), then reverted: fiery puffs rise and fade over the tanks. No save at hand has damaged units on the screen.

## The units' shadows and path marks

- **Files**: `ui/colony_war.cpp`, `ui/colony.cpp`, `ui/colony.h`.
- **Colony_DrawBattleAndFlare (0x45cac0)** is now g_Colony_BattleDrawObject's callback. It runs:
  - **GrWar_DrawBattle (0x42d380)**: each used group that is not gone nor a mine or turret, with its tank base's shadow texture (ColonyEffects_Load's +0x120..+0x130: kerekes, kozepes, lebego, mega, aknarako.bmp; the base's GameAssert kept); then the projectiles (the core makes none: not_ported if any); then the line queue (g_LineQueue, drawn with Draw3DLine and emptied).
  - The wreck markers' draw (0x439cf0) and the lens flare are reported not ported: the core keeps only the markers' fades.
- **UnitGroup_DrawModelAndPathMarks (0x41b440)**:
  - With the battle record's +0x8eb set, the shadow is drawn when the shadows option and g_Render_ShadowMapSupported are on and the player can see the planet. Seeing means a network battle there, or satellite level 2 or more (empire 7 only with +0xab), or owning it, or being allied there. This differs from CreateVisualEffect's test; both are kept as they are.
  - For the player's selected group, a cross is drawn under each waypoint left: 10 below the ground, arms 6 + 3 sin(tick / 10), colour 0x808288be. The core keeps no waypoints (it throws on a list), so the crosses are never drawn yet.
- **GrWar_DrawUnitModel (0x41b800)**, read from the disassembly:
  - two triangles at the unit's height − 2, a square of half side g_GlobalFloatArray_1[base] around the unit's place plus g_GlobalFloatArray_2[base];
  - the uv corners turn with the heading;
  - grey 255, or for a landing pod from its height (0 at −200 or below, and the square grows by (255 − g) / 4 and moves with the pod);
  - drawn with ClipAndDrawTriangles mode 2 (darkening);
  - each triangle first adds 1 + rand() % 3 to g_ParticleEffect_Counter (the CRT stream, as in the original).
- **Checked** on check98240: soft dark shadows under the tanks.

## The lens flare

- **Files**: `ui/colony_war.cpp`, `ui/colony.cpp`, `ui/colony.h`, `ui/device.cpp`, `ui/device.h`.
- **Colony_MarkSunPixel (0x43eff0)**, g_Colony_SunObject's callback, in clear weather:
  - the sun (−2000, −6000, −6000) goes into view space and, in front, onto the screen (WorldToScreen, screen pixels);
  - inside −10..650 x −10..490 a red DrawDot_Opaque is drawn there, else both coordinates are −1. The bounds are 640 units compared with pixels; that mismatch is the original's and is kept.
- **Colony_DrawLensFlare (0x43f140)**, from Colony_DrawBattleAndFlare in clear weather:
  - it reads that pixel back with **Device::read_pixel** (ReadScreenPixel 0x4986f0: red in the low byte). An uncovered red dot sets g_Colony_LensFlareStep to 1, else −1;
  - the size starts at, and is capped to, 160; above 1 it draws flare.bmp at the sun and sec1..sec7 along the line through the screen centre, at the original's distances and sizes;
  - the alpha is ftol(size / 160 x 255). The alpha argument goes unused, as in the original.
- **Colony_DrawFlareSprite (0x43ee00)**: a square of `size` to each side (the size not scaled to the screen), at z 1/65536, drawn with DrawTexturedTriangles_Blend mode 1 (colour times alpha, added).
- Textures: ColonyEffects_Load's +0x160..+0x17c, lens/flare.bmp and lens/sec1..7.bmp.
- **Checked** on check98240 by forcing the flare to (150, 90) and the step to 1 for one run, then reverted: the flare and its sections drew across the screen centre. With the save's camera the sun is off screen.

## The weather and the colony's lights

- **Files**: `ui/colony.cpp`, `ui/colony.h`, `ui/colony_draw.cpp`, `ui/scene.cpp`, `ui/scene.h`.
- Colony_UpdateScene now calls the four updates it skipped, in the original's order:
  - **Colony_UpdateLighting (0x44b9f0)**, each frame:
    - the world's ambient becomes 0x1e1e1e, the background's 0x323232 and the sun's directional 0xc8c8c8, pointing along (2, 2, 2). These replace the start-up values (0x969696, black, white along (10, 10, −10)) from the first frame on, as in the original, so the colony is darker and lit from another side than before;
    - the sun's and aura's points (g_Colony_SunSprite, g_Colony_SunAuraSprite) are placed 4500 out, coloured and sized 1000 and 2000. Their object now gets the two sprite sets (SetObjectProperties at start-up);
    - the six never-read temporaries are written;
    - not ported: Render_SetFogColor (the port draws no fog), and the leading Camera_ApplyViewGlobals and the trailing Camera_WorldToView, whose result is never read.
  - **Weather_UpdateSnow (0x4446d0)**: while it snows, the flakes' count follows sin(frames / 600) between 0 and 1000. Each flake moves; one below the ground is rolled anew as at start-up. The snow object follows the camera's centre.
  - **Weather_UpdateRainAndLightning (0x4449f0)**:
    - each drop moves, and one below the ground is rolled anew and falls at (50, 17, 0);
    - with lightning, one frame in 400 flashes the lightning light to 0x806060, else black. A flash also rolls its thunder sound's rand(); the sound itself is not played.
  - Weather_UpdateRain2_Unused: its count is never written, so it is left out.
- **Weather_DrawRain (0x445290)**, from Colony_DrawInfoPanel (which first sets the screen halves to (width − 1) / 2 and (height − 1) / 2, as the original's viewport reset does):
  - each drop is a line 25 down and 8.5 along, through the camera, drawn when its top is in front;
  - it fades from 0x10 to 0x80 alpha, pale blue, or green on a planet with info tag 0x776.
- **Scene::draw_line_3d_gradient** (Draw3DLine_Gradient 0x4fe920) is Draw3DLine with a colour at each end, the colours lerped at the near plane, and Z not written. **Scene::set_light_colour** is Light_SetColour.
- **Checked** on check98240 by forcing the planet's weather to rain, then to snow, for one run each, then reverted. The rain's streaks and the flakes drew over the colony.

## The quarter turn's constant

- **Files**: `ui/space_battle.cpp`, `ui/colony_war.cpp`, `ui/starmap.cpp`, `ui/starmap_mouse.cpp`.
- The original's quarter turn is always the float 0x3fc90e56 (1.57075). ig2nt.exe holds neither the exact float π/2 (0x3fc90fdb) nor the double, and its only fldpi instructions are in the C runtime.
- The space battle's and the ground battle's kHalfPi, and the starmap's eight set_rotation calls, used 1.5707963. They now use 1.57075.
- The radar outline's step (Radar_AddOutlineCircle) now spells out the original's double 1.5707963285 (0x67f440). Its results for k = 2, 3 and 4 are unchanged.

## The roads

- **Files**: `ui/colony.cpp`, `ui/colony.h`.
- **Colony_BuildRoads (0x444210)** runs at the end of the colony's set-up, and in Colony_UpdateScene when g_Colony_RoadsDirty is set and the planet has no ground war on. It needs the roads option (g_Option_Roads, on by default).
  - The old pieces are unregistered. UnloadModel_ByName of ut0..9.xvb has nothing to do: the port keeps no model cache.
  - **Rows**: every run of more than 3 cells of 0x20 or more in g_Colony_OccupancyGrid (the buildings' borders) gets a piece. Each end is pulled in by one where the cells above and below it are borders too. Off-grid reads at the grid's edges are as in the original.
  - **Columns**: every run of border cells that a row's piece has not marked (bit 8) gets a piece, with no length limit.
  - Then bit 8 is cleared everywhere.
- **Colony_AddRoadPiece (0x443d90)**:
  - a run longer than 9 is cut into pieces of at most 9. A row's piece marks its cells with bit 8 (unless bit 0x80 is set);
  - ut<n>.xvb is placed under the object frame, scaled by the table at 0x6aeab4 (n = the length; entry 0 is g_Colony_LensFlareStep, as in the original) and turned a quarter (a row's also a quarter about x);
  - it stands 2.5 below Colony_GetTerrainHeight at the run's middle, which is taken as 0 past cell 200. It casts shadows with the shadows option.
- **Checked** on check98240: the roads fill the gaps between the buildings, with their dashed edges lined up.

## The lakes' waves

- **Files**: `ui/colony.cpp`, `ui/colony.h`.
- **The set-up**: the colony's set-up keeps the two layers of the last "tavak" lake it finds, as the original's Mesh_GetVertices calls do (g_ColonyLake_Layer1 0x827f18, g_ColonyLake_Layer2 0x827f30).
- **UpdateColonyVisuals (0x44f7d0)** runs each frame from the scene update, except on a "v...6" surface (the surface record's +9 and +0xd):
  - stream 12 of the random table is set to 0 for the call and put back after, so each vertex draws the same phase every frame. The port draws from a local copy and leaves the real stream alone, which gives the same result;
  - the first layer's vertices are set to sin(frames / d + r) / 36 high and the second's to cos(frames / d + 2r) / 36. Here d is 60 (120 on surface 4) and r is GetRandom(12, 0, 10000);
  - each layer's normals are rebuilt by Mesh_RecalcNormals (0x4064f0, ported as Colony::recalc_normals). Each face's unit normal is averaged into its vertices. A vertex no face uses gets (1, 0, 0);
  - each layer's transparency is set to (camera pitch / 1.57075 + 1) / 1.5.
- **Checked**: check98240's colony is a "v6" surface, so its lakes stay still, as in the original. With the check forced off, the heights moved within ±1/36 frame to frame, the normals followed them and the transparency followed the pitch. The hack was then removed.

## The buildings' construction and markers

- **Files**: `ui/colony.cpp`, `ui/colony.h`, `ui/scene.cpp`, `ui/scene.h`, and in the core `core/colony.cpp` and `core/colony.h` (`ray_triangle_intersection` is no longer file-local, so the scene's ray pick can use it; no behaviour change).
- **The scene**:
  - Object +0x104, the cut (`Object::cut`): with flag 0x1000000, a mesh's triangles are clipped to the part at world x ≥ the cut, as Triangle_CutAtWorldX (0x5138b0) does. Children inherit it.
  - `Scene::set_uniform_scale` (Object_SetUniformScale 0x404270).
  - `Scene::ray_pick` (Scene_RayPickTopModel 0x511e80, Model_RayPick 0x507c50): the nearest hit of a segment on the triangles of objects with flag 0x100000. Objects without 0x10000 are first tested against their bounding sphere.
  - The world object gets flag 0x10000, as in InitializeGlobalObjectPools (0x403630). Without it the bounding-sphere test dropped the far buildings.
- **The set-up**, for each building:
  - ColonyView_InitBuildingEffects (0x44afb0): three ray-picked points on it, kept in the slot (the chimneys' smoke itself is not ported);
  - ColonyView_CreateStatusMarkers (0x43ff40): the lightning, ember and cross ("villam.xvb", "ember.xvb", "kereszt.xvb") over its top. Colony_FindBuildingTop (0x43fb20) finds the top with five vertical rays;
  - the scaffolding level is set to −1.
- **Colony_UpdateScene (0x44f9e0)**, in the original's order:
  - after the lakes: the network battle's deselect. On a battle planet of another empire where the player has no units, the groups lose bit 8 (but not those with 0x40000000);
  - after the roads: the shadow map is marked invalid when it is dirty;
  - then each building:
    - while it is being built, it rises from the ground by the share done: the type's build time × 50, ÷ 1.5 for race 4; the cut is height − done × size × 2.1 + size. Construction_UpdateBlocks is called when the level done × 10 goes up; it is still a stub;
    - once built, a switched-off building (bit 0x10) fades in and out;
    - then ColonyView_AnimateBuildingMarkers (0x440110), and the building is shown or hidden with the planet's visibility. The roads follow that visibility too (g_Colony_RoadsShown);
  - g_Colony_ObjectsSelected (0x830420, a byte) is set when some group is selected. The right-click orders read it, but until now nothing set it. The screen's reset now writes it as a byte.
- **Checked** on check98240 by forcing the flags (lightning, ember and cross on different buildings) and putting the main building halfway through construction: the markers spin and swell over the roofs, and the building is cut at its height. The hack was then removed. The core checks still report 0 differences (s1200: 120294 steps; s178800: 12002 steps).

## The construction scaffolding

- **Files**: `ui/colony.cpp`, `ui/colony.h`, and in the core `core/game.h` and `core/economy.cpp`. The core gets a new hook, `Game::building_finished`. Building_FinishConstruction calls it instead of not_ported when the front end has set it. setup_check leaves it unset, so the checks run as before.
- **BuildingModel_InitBlockGrids (0x442020)**, at the colony's set-up: each building type's model record gets its 10 × 10 byte grid of scaffolding heights (g_BuildingModel_BlockGrids 0x6a7f14, 100 bytes a type) in +0x60. g_BuildingModel_MaxBlockLevel is filled too, though nothing reads it.
- **ColonyUI_LoadStandModels (0x433120)**: the ten stand models, "allvany1.xvb" to "allvany10.xvb".
- **Construction_UpdateBlocks (0x432de0)**, called by the scene update when a building's level (done × 10) goes up:
  - for each cell of the footprint (half a cell further for an odd size), it finds or adds the block (ConstructionBlocks_FindOrAdd 0x433060);
  - it sets the block to the level, but no higher than the grid allows there (ConstructionBlock_SetLevel 0x432c20). The block's object is made again from that level's stand model, at g_ConstructionBlock_LevelScale × 0.038, unlit, on the cell's centre at the building's height plus the type's size.
- **ConstructionBlocks_Tick (0x4332b0)**, every 5th frame in ColonyView_Tick:
  - the blocks are shown when the planet is seen, as the buildings are;
  - with g_Construction_AnyBlockFinishing (0x825000) set, the finishing blocks topple (ConstructionBlock_StepTopple 0x433460). On its first step a block takes the axis away from its building's cell and draws **rand() % 30** steps of delay from the shared CRT, as the original does. It then tips by an angle that grows 0.005 more each step, fades out past 45°, and goes once it passes a quarter turn.
- **Building_FinishConstruction (0x433680)**'s view part, through the hook:
  - the building is lit again (0x40 off) and its blocks are marked finishing;
  - its "_A_", "_B_", "_C_" and "+r" parts are redone as at the set-up (now shared as `apply_building_tags`);
  - the shadow map is marked dirty.
- **CleanupPlanet** drops the blocks and the hook.
- **Checked** on check98240:
  - with three buildings forced under construction, the stands rise over their footprints, stepped by the type's grid;
  - with the main building's time left forced to 2, the core finished it, the hook ran, and the stands fell away from the building's centre one by one, each after its random delay;
  - the hacks were then removed;
  - the core checks report 0 differences (s1200: 120294 steps; s178800: 12002 steps).

## A new building on the colony screen

- **Files**: `ui/colony.cpp`, `ui/colony.h`, `ui/scene.cpp`, `ui/scene.h`, and in the core `core/game.h` and `core/buildings.cpp`.
- **The hook**: Planet_AddBuilding now calls a new core hook, `Game::building_added`, under the original's condition: the colony view (mode 3) of the planet, with no screen animation running. Before, the core left only a comment there. setup_check leaves the hook unset.
- **ColonyView_AddBuilding (0x44b2f0)**:
  - the slot table grows to the planet's slots;
  - the building's object is new, or, when the placement model was just placed (g_Colony_ReusePreviewModel), it is the placement model itself. That model's ambient light is removed with the new `Scene::remove_light` (Light_Remove 0x405ae0). The placement's own handle is kept, as in the original;
  - the object goes at the terrain's height under it (its vertices gathered with 0x400, as at the set-up), and its footprint is marked;
  - its record's +0x14 gets that height − 1. The set-up keeps the height itself; both are as in the original;
  - the roads are marked dirty;
  - the effects, the markers and the scaffolding level are set up as at the set-up, and the shadow map is marked dirty.
- **Checked** on check98240 by calling Planet_AddBuilding from a temporary hack: an unbuilt hospital appeared cut to the ground, and a built apartment block appeared standing, with the roads rebuilt to it. The hack was then removed. The core checks report 0 differences.

## A building removed on the colony screen

- **Files**: `ui/colony.cpp`, `ui/colony.h`, and in the core `core/game.h` and `core/espionage.cpp`.
- **Why**: until now, a building demolished, sabotaged or destroyed while its colony screen was open left its model standing (the core only logged not_ported).
- **The core** (RemoveBuildingFromPlanet's call of ColonyView_RemoveBuilding):
  - BuildingBlast_Construct (0x437030)'s rand() calls are now drawn when the building has its object (the core's stand-in for that is still the record's type) and the screen isn't changing (g_UI_AnimInProgress, g_ViewSwitchPending). That is 73 draws (CreateVisualEffect, then 24 DrawParticle of three draws each), plus 2 more in each DrawParticle while the planet's battle +0x334 is not 0, as the core already counts for GrWar_DamageTarget's own blast. So a building destroyed in battle on screen now draws both blasts, as in the original.
  - The step and snapshot checks cannot see this: they report the same results with or without the draws, so the count follows the disassembly alone.
  - A new hook, `Game::building_removed(slot, type, x, y)`, gets the cell as two ftol values, as the original's call does.
- **ColonyView_RemoveBuilding (0x44b830)**:
  - a placement under way is dropped (g_Colony_Placing off, g_Colony_PlacementModelRemove on);
  - when the slot has its object, the object goes. In the original the blast takes the object over and sinks it; that animation is not ported, so the object is unregistered at once;
  - the footprint is cleared (ColonyGrid_ClearFootprint 0x4445c0);
  - the roads are marked dirty unless the planet *before* this one has a ground war (g_Planet_GroundWarOn_PrevPlanet 0x96f3fc, as the original reads it);
  - the slot's scaffolding is set to topple, its three markers are dropped, and the shadow map is marked dirty.
- **Checked** on check98240 by removing the main building through RemoveBuildingFromPlanet from a temporary hack, while it stood under construction: the building and its slab went, the roads were redone, its scaffolding toppled, and the panel went back to the planet's info. The hack was then removed. The core checks report 0 differences.
- **Still not drawn**: the wreck markers a removal leaves (g_Colony_EffectObjectList, drawn by 0x439cf0 as a textured, fading quad at the building's or unit's place, with two rand() calls per draw). The core keeps only each marker's fade, not its place, size or dirt texture, so drawing them needs those added to `Game::colony_wrecks` at its three call sites.

## The space battle's panels, selection models and overlays

- **Files**: `ui/space_battle.{h,cpp}`, `ui/space_battle_mouse.cpp`, `ui/starmap.{h,cpp}` (two hooks and the selection model's group), `ui/scene.{h,cpp}` (flag 0x2000000), `ui/draw2d.{h,cpp}` (`colored_rect`). No core file changed.
- **Covers**:
  - The weapon buttons and the screen part of UpdateStatus: the buttons' models and their state each frame.
  - The retreat confirmation: its input and its draw.
  - The marker fades. The original overwrites +0x190, which the core reads, and the port does the same.
  - The selection rings and markers: lap.xvb, one ring per object and two markers.
  - The selection model's group in Starmap_Initialize3D.
  - SpaceBattle_PickSelectionModel and UpdateSelectionModel: the turning model in the corner for the selected ship's class, or the gun's building. They also set the cursor's shape (g_Mouse_CursorShape 0xa08920); the shapes themselves are not drawn.
  - SpaceBattle_UpdateHeightMarker: the height line and the marker under the mouse, snapped to the collision grid's cells.
  - SpaceBattle_DrawUnitPanel, through the starmap's fleet callback (`Starmap::battle_unit_panel`): the panel's texts, the hit points with DrawHealthBar, the reload band and the weapons.
  - SpaceBattle_DrawSelectionInfo, at the start of the starmap's selection info (`Starmap::battle_selection_info`): the counts and the strengths, with K and M units, and the attack slider (DrawColoredRect 0x46e2c0, now `Draw2D::colored_rect`).
  - SpaceBattle_DrawProjectileMarkers (0x56df60), the callback of the planet's second cloud layer: each gun's corner brackets, or a circle of 12 lines.
  - SpaceBattle_DrawLineOverlay (0x56fe50), the callback of a new empty object in the world (+0x1c60). It draws the view's outline on the minimap, the minimap's box, the objects' dots, and the fade to black at the battle's end. The outline's four corners are kept in 0xabe5b0 while the battle is being left. The object is dropped in FreeScene.
  - Scene flag 0x2000000: no near clip.
- **The original's own behaviour, kept**:
  - The minimap's corners are scaled about the screen's corner, not the box's middle.
  - The minimap box (DrawRotoSprite) and the end fade (DrawTexturedTriangles_Cull) are given screen pixels, not 640x480 units. On a larger screen the box is out of place, and the fade covers only the top-left 640x480 pixels.
  - The outline uses 94 and the x span for both of its axes. The dots use 67 and the y span for theirs.
  - The weapon buttons' icons draw black. This follows the original's light rules: 0x40000 is inherited by the sub-object, there are no lights, and flag 1 lights the icon to black. It was not compared with the original game.
- **Port detail**: the end fade's texture is whatever was loaded last (g_LastLoadedTextureID). The port draws it untextured, since the colour (0x010101) is nearly black.
- **A possible core follow-up, not touched**: the core resets +0x68 every time. The original does it only inside `if (+0x1f7c)`.
- **Not ported**:
  - SpaceBattle_DrawHud (0x56e510), the callback of the five effect sets;
  - the unnamed virtual calls at 0x56e420, likely sounds;
  - the 20 karika rings, which are hidden and never shown;
  - the battle editor, and the cheats Q and Backspace.
- **Checked** on check98240 with IG2_INPUT and IG2_MINIMIZED=1:
  - the weapon buttons and the unit's panel draw;
  - the minimap overlay draws the view's outline in the minimap and the objects' dots there;
  - the box appears at (274, 388) in screen pixels, mid-screen at 1024x768, as the original's unscaled coordinates put it;
  - a gun's marker draws over the planet;
  - the selection model, the height marker and the selection info were not seen on screen in these runs.

## The space battle's HUD

- **Files**: `ui/space_battle_mouse.cpp`, `ui/space_battle.{h,cpp}`, `ui/starmap.h` (DrawLine3D is now public). No core file changed.
- **Covers**:
  - SpaceBattle_DrawHud (0x56e510), the callback of the five effect sets' object (+0x1bd0). Its colours use the zoom level, and g_ColorIntensityMultiplier follows the glide while it draws.
  - The guns: two bars each (the building's hit points), the four corner brackets while one is being built, and a red cross with +0x94. These are additive, with szar.bmp, and Z off.
  - The ships and the other objects: the same bars from the hit points and a third bar while the shields are down, the brackets (own or other), and the cross. Each is sized by the model's projected radius, and Z is tested.
  - A selected object's texts: its group's count, its index in the editor, and text 0x1d with +0x1d5.
  - The own ships' way points as arrows (DrawLine3D mode 2), in the editor or while a formation is being chosen.
  - DrawRotoSprite (0x4fdce0) as `SpaceBattle::draw_roto_sprite`: the corner order, the colour and depth swap between the corners, and the rotated texture with v0.v set.
- **The original's own behaviour, kept**:
  - The way points are built as (z, x, y) from the cells.
  - The distance check compares a way point with the ship's unscaled place.
  - When an arrow is skipped, the next one starts from the unscaled point.
  - The texts' size offset is whatever size the bars, brackets or cross left. With none of them drawn, it is GetObjectProperties' third value (the object's +0xd4), which is set to 0 when the object is made; no other writer was found, so the port uses 0.
- **Port detail**: the original draws each object's texts inside the loop and the list after it. The port draws the list first. Both are additive, so only the order of the additions changes.
- **SpaceBattle_DrawCombatEffects (0x56e420)**, ported 2026-12-21: the lightning bolts (0x65ac70: a Hermite curve through the points, as a textured strip by 0x500240 with villam.bmp, and a flare at the end by 0x500a30 with flare.bmp, all added to the screen).
- **Not ported**: the effect objects of the list +0x2de4 (their virtual draws). The core keeps no such objects.

## The mouse cursor

- **Files**: `app/mainloop.{h,cpp}`, `app/main.cpp`. No core file changed.
- **Covers**: Game_DrawFrame's cursor (0x4b9f20).
  - When no screen set a shape (g_Mouse_CursorShape −1), the flags of the UI element under the mouse are used (g_Mouse_CursorElement, g_UIElementsByID_Flags). A value outside 0..9 becomes 0.
  - MOUSE.BMP (UI image 0x5b) is a grid of 20×20 cells. The column is the shape and the row is (g_Mouse_CursorAnimCounter / 5) % 40.
  - Shapes 0 and 1 hang from the mouse; the others are centred on it (the original's 12-entry offset table).
  - The cursor is drawn with black keyed out, then the shape is reset to −1. The previous draw position is kept in the two unused globals, as in the original.
- **Port detail**: the system cursor is hidden (SDL_HideCursor), as the game draws its own.
- **Checked**: on the starmap, where the map element gives the four-arrow shape.

## Starting without a save

- **Files**: `app/main.cpp`, `app/mainloop.{h,cpp}`. No core file changed.
- **Covers**: WinMain's start without "load" on the command line: `ig2 GAME_DIR` with no save opens view 15 (the main menu) on a game that is not set up yet. The SingleStartGame-like globals and the two SetGameSpeed calls of the "load" path run only when a save was loaded; g_InUpdateLoopFlag is zeroed in both cases.

## Starting a new game (the core's part)

- **Files**: `core/session.{h,cpp}`, `core/game.{h,cpp}` (`Game::game_dir`, set by open_game_dir).
- **Covers**:
  - InitializeGameSession (0x4bfc00) as `initialize_game_session(seed, mode, race, difficulty)`: the part before InitRandomTable (the scenario's name and start ticks, the screen locks, the race and difficulty, the battle counts, InfoUI_ClearDescriptionLog and InfoUI_ResetChartHistory, the campaign's player empire), then the existing `initialize_game_session_from_seed`.
  - SingleStartGame (0x4e8d30), Debug_LoadInitFile (0x4cb2f0, `init\init` in the game folder) and Skirmish_StartGame (0x4cadf0).
- **The original's own behaviour, kept**:
  - Debug_LoadInitFile trims trailing bytes below ' ' as signed chars, so bytes 0x80 and up are trimmed too.
  - Skirmish_StartGame copies each race name into 11-byte slots; a longer name runs into the next slot (and is written over by it).
  - Difficulty 3 becomes 4.
- **Not ported**: the config's "campaign" and "Difficulty" (GetConfigString; taken as 0, which gives the free game's defaults and keeps the current difficulty).
- **Checked**: a headless skirmish (player empire 1, 3 computer players, 60 planets, 50,000 money) runs 3,000 steps with nothing logged as not ported. Skirmish_StartGame takes the planet count and the money themselves, not the panel's indexes: 2 planets stops InitializeEmpires ("an empire without a planet").

## The main menu (view 15)

- **Files**: `ui/main_menu.{h,cpp}` (new); `app/main.cpp`, `app/mainloop.{h,cpp}`, `ui/options_screen.{h,cpp}`. No core file changed.
- **Covers**:
  - MainMenu_BuildScene (0x4c5980):
    - the camera, the loading halves loadi1/loadi2 and their three pictures, the galaxy;
    - the ten sprite sets: the four spiral clouds (MainMenu_FillSpiralCloud 0x4c53e0), texcsor, the two far galaxies, the grid cloud (MainMenu_FillBoxCloud 0x4c50b0) and the two srand(400) grids;
    - the three meteors, the eight flags with their lights (MainMenu_StartFlagFlight 0x4c4c70), the ring items (MainMenu_CreateRingItems 0x4c5740), the label textures, the lobby's korke rings and the two scene lights.
  - MainMenu_UpdateScene (0x4c6c00):
    - the camera's drift and the leaving fly-off;
    - the clouds' colours and turns, the meteors' fade-in, the flags' heading (CreateViewMatrix) and roll;
    - the ring items circling at the zoom; the hit tests and the elements over the labels (top level, single, multiplayer and tutorial menus);
    - the hovered label's selected texture, the hovered race's intro queue, the loading halves closing in, the render.
  - MenuScreens_Update (0x4d04d0), run every 10 ms UI tick:
    - the scenario panel's opening and closing;
    - the clock, the meteors' and flags' flight, push-aside and respawn;
    - the idle zoom-out after 3,000 still ticks; the zoom toward its target (the ring count set at zoom 5);
    - the scene's fade, the leaving countdown and the scenario picture's fade.
  - MainMenuUI_EnterScreen, EnterStep2 (the 0x27 elements), EnterStep3, Frame, OnKey, LeaveScreen (the fly-off loop drawn and run until the countdown ends; the lights removed unless going to the lobby, the IRC screen or the options), Draw.
  - MainMenu_GoBack (Escape), MainMenu_CancelTextEdit and MainMenu_ConfirmTextEdit (the player's name: trimmed, an empty one keeps the edit open).
  - MainMenuUI_DrawPanels and DrawTexts for the player's name panel (the multiplayer ring asks for the name first).
  - The Load ring (Frame 0x25): SingleStartGame, then the options screen (view 13) with g_Multiplayer_MessageQueueCount set. The options screen now keeps the menu's scene and draws it behind itself (MainMenu_UpdateScene); its "from the main menu" path is no longer logged as not ported.
  - The Exit ring (Frame 0x26) ends the program (`MainLoop::request_exit`).
- **The original's own behaviour, kept**:
  - The meteors' respawn counter is a local copy: once one meteor respawns, the others in the same tick wait for the next 50 ticks.
  - The flags' heading matrix is set even while a flag is hidden.
  - The two srand(400) grids use the same numbers, so their points are the same.
  - FillBoxCloud seeds from the time, then seeds again with 400 (the time is never used).
  - The scene draws with view 2 changed to 15 around the render.
- **Not ported**:
  - the campaign screen (MainMenu_BuildCampaignScreen, the emblems, the race intro, StartCampaign), the tutorials (Tutorial_StartGame: the tutorial rings do nothing), the credits video;
  - the network (the IRC, local and join rings, the net error, the join panel), the high score's name;
  - the intro videos, the sounds and music, DemoMode.
- **Port details**:
  - The scene is also built when the menu is entered from the options screen with no scene yet (a program started on that screen).
  - The `IG2_VERBOSE` exit dump no longer reads fleet 0 when there are no fleets.
- **Checked** (`ig2 GAME_DIR`, Hungarian data):
  - the scene fades in and the six rings fly in to zoom 1; after 3,000 still ticks the menu zooms out to 4;
  - the Single-player ring opens its three rings; the Multiplayer ring opens the name panel, and Escape goes back to the top level;
  - the Load ring opens the options screen over the moving menu scene, with the save list.

## The scenario panel and the Skirmish start

- **Files**: `ui/main_menu.{h,cpp}`; `core/archive.{h,cpp}` (`DataFiles::enum_names`); `core/game.cpp` (Resource_LoadStrings).
- **Covers**:
  - ScenarioList_Build (0x52be4c), ScenarioList_AddFile (0x52b5ff), ScenarioList_Free (0x52c198):
    - every `scenario\*.dsc` in the archives (Archive_EnumReset / EnumNext: the language folder's archive first, so its file wins a name both have);
    - the .dsc lines `title`, `pic`, `desc` (ten at most), `difficulty`, `race`; the entries in order of difficulty, then title (strcmp);
    - the Skirmish entry at the top, titled from text 19/5/1 except in the fourth language (Hungarian), where it stays "Skirmish".
  - Scenario_LoadHighScores' defaults: `text\fabscr.txt`, lines `scenario/name:score`, kept x 50 and shown / 50.
  - MainMenu_OpenScenarioList (0x4ca530): the Scenarios ring (Frame 0x20) opens the panel on the first entry; the race faces are UI images 0x41..0x48.
  - MainMenuUI_Frame's scenario elements (0x15 start, 0x16 back, 0x17 the list, 0x18..0x26 the Skirmish arrows, 0x1c the scroll bar, 0x27 the scores button) and EnterStep3's switches for them.
  - MainMenuUI_DrawPanels' panels for the net error, join, high-score name and IRC panels and the scenario panel (with the Skirmish settings faded with the picture, the scroll bar, the picture sliding in on layer 1).
  - MainMenuUI_DrawTexts' scenario part: the captions, the list, the title, the difficulty, the race's face and name, the description, the high scores, the Skirmish values, the selection box (DrawUIBox_Type2).
  - MenuScreens_Update: the entry's picture (UI image 0x3e) is loaded when the picture's fade reaches 0.
  - MainMenuUI_LeaveScreen: the loading picture by the race (3 and 5 have their own), then the Skirmish game: Skirmish_StartGame(race, players, 1, tech, the planet count, the money, difficulty, population); the list is freed on every way out.
  - Resource_LoadStrings (0x4c2e60) at the program's start: the difficulty, technology and population names (text 15/4, 15/5, 15/6) into their 20-byte slots.
- **The original's own behaviour, kept**:
  - The scores button (0x27) toggles on every frame handler call while it is hovered, without a button check.
  - The Skirmish entry's difficulty is 0, so its "difficulty" caption reads the 20 bytes before the first difficulty name.
  - Resource_LoadStrings copies without a bound: a longer name runs into the next slot.
  - The start button's CD check (PlaySpecificCDEntryVideo) is taken as passed.
- **Not ported**:
  - the .dsc scenarios' start (Scenario_StartSinglePlayer: Scenario_LoadFile was never decompiled), logged as not ported (ported since: see "The scenario, campaign and tutorial starts");
  - the registry's high scores (the defaults are always used); the arrows' click sound.
- **Port details**:
  - An eleventh fabscr.txt score for one scenario is dropped (the original would write past the ten).
  - The .dsc's tenth-plus `desc` line is dropped where the original asserts.
- **Checked** (`ig2 GAME_DIR`, Hungarian data):
  - Single player, then Scenarios ("Küldetések"): the panel with Skirmish and the ten scenarios, the Skirmish settings (4 players, Normal, 60 planets, $ 50000);
  - picking "Kémkedés" shows its picture, the Shinari face, the description and the scores button;
  - START on Skirmish flies off and starts the game: the starmap with $50000.

## Saving without --save-dir

- **Files**: `app/main.cpp`, `ui/options_screen.cpp`.
- **Change**: the save folder defaults to the game's Saves folder (`GAME_DIR/Saves`), so the options screen saves without `--save-dir` (it was logged as not ported). The port's save<N>.ig2save sits beside the original's save<N>.sav and the slot list reads it first.
- **Checked**: from save1.sav, Escape, slot 16, Save, the name "pt", Enter: `Saves/save16.ig2save` written and the slot listed as "pt 2327 3 12". The main menu's Load ring, slot 1, Load starts the program again on save1.sav (the starmap, $500000).

## Program start: ig2.ini, init/config and the switches

- **Files**: `core/startup.{h,cpp}` (new), `core/game.{h,cpp}`, `app/main.cpp`, `port/CMakeLists.txt`.
- **Change**: InitializeApplication's start-up files.
  - `read_ig2_ini` is Global_Init_Step1: each value is read from its fixed column up to the `\r`, into g_Config_DisplayDriver, ScreenWidth/Height/BPP (String_SkipToNthNumber), SoundDevice, SamplingRateText/SamplingRate and AnimQuality (`H` sets g_Config_AnimQualityHigh). A rate other than 44100, 22050 or 11025 throws (the original's corrupted-config error). Without ig2.ini the program prints the original's message and stops (the original offers setup.exe). The values are only stored: the port's window, sound and videos do not read them.
  - `Game::open_game_dir` reads `init/config` (ParseConfigFile, at most 30 entries) into `Game::init_config` and sets startscreen, debugmode (the debug block 0x9a2ff8..+0x70 cleared after it), nolog (default 1), singlelog and loglevel. `lang` picks g_Language and the language folder: "none" (the default) searches for text.dat as before, and an unknown name leaves 7, as the original's loop does.
  - `app/main.cpp` takes the original's switches: `load<N>` loads slot N, the port's save<N>.ig2save first and then Saves/save<N>.sav (the last switch counts; N < 1 is ignored), and `demomode` sets g_DemoMode.
  - Not ported: the single-copy window check and `profile` (a change to the developers' /program/ig2).
- **Original difference**: the original copies the ig2.ini values without a limit. The port stops at each 100-byte array's end.
- **Checked**:
  - `ig2 run/game LOAD3` opens save3.sav on the starmap.
  - A game folder whose init/config says `debugmode=1` and `startscreen=3` opens the colony screen with the version text.
  - setup_check `--state freegame/s1200`: 120,294 steps to tick 198,000, none with differences.

## The options' registry as a file

- **Files**: `core/startup.{h,cpp}` (`Registry`), `core/game.h`, `ui/options.{h,cpp}`, `app/main.cpp`, `app/mainloop.cpp`, `ui/colony_keys.cpp`, `ui/main_menu.cpp`, `ui/options_screen.cpp`.
- **Change**: the original keeps its options in the registry (HKLM Software\Digital Reality\Imperium..., all string values). The port keeps them in `GAME_DIR/ig2port-registry.txt`, one `name=value` line each, with the original's value names (names match without regard to case). Each write saves the file.
  - At start-up `options_load_from_registry` (Options_LoadFromRegistry 0x4eae40) runs after the defaults. It reads Sound Volume, Music Volume, Gamma Correction, Graphics Detail, Save slot, OptionsMelyikMod (the options tab), OptionsGfxDetail (the preset), Player name and IRC Address (strncpy 0x32). Then it reads the 16 switches by their names at +0x100 of each record (Options_LoadSwitchesFromRegistry: the switch's value and its option, with GrNoOverrun and SpNoOverrun inverted), sets g_BuildingRes_Applied and calls Options_UpdateSwitchEnabled.
  - `options_save_to_registry` (Options_SaveToRegistry 0x4eaa30) writes the same values and then the switch table. It runs when the window closes (WM_DESTROY), on the colony screen's End key and when the main menu's player-name edit is confirmed.
  - `options_apply_switch_table` (Options_SaveTableToRegistry) now also writes each switch's value (WriteConfigInt, "%d").
  - Not ported: UpdateMultiplayerRegistry_Internal (the network's values).
- **Checked**: a file with `Gamma Correction=80`, `OptionsKellArnyek=0` and `Player name=Tester`: the options screen shows shadows off ("Kolónia: Árnyékok KI"). After Escape twice and the window closing, the file holds every value: the loaded ones unchanged, the rest at their defaults.

## The scenario, campaign and tutorial starts (2026-12-18)

- **Files**: `core/scenario.{h,cpp}`, `core/scenario_fields.inc` (new), `core/game.h`, `core/session.{h,cpp}`, `ui/main_menu.cpp`, `CMakeLists.txt`.
- **Change**:
  - `scenario_load_file` is Scenario_LoadFile (0x52c817, decompiled headless in ig2source a38ce30):
    - with keep 0 the reset before the file;
    - the lines in the original's key order, with the prefix-and-space match and the keep check (the plain keys from the generated table `scenario_fields.inc`, the others by hand);
    - the planet, spy, research, relation, design, building and fleet records;
    - "Error in line N: ..." in `game.scenario_load_error`;
    - the steps after the file: the turrets, InitializeEmpireResources, the spy loop with its bug, the research clean-up, Research_UpdateUnlocks, RecalculateEmpireEconomy, the `tervredesign` refit and rename, Planets_RelocateAllBuildings (0x521070, ported) and Story_StartTimer.
  - `scenario_start_single_player` is Scenario_StartSinglePlayer (0x4cab10):
    - the empires (empire 17 race 2);
    - InitializeGameSession(time, 1), then the .scn;
    - the discovered empires are met;
    - the fixed starmap view of the planets;
    - speed 1, paused;
    - items 89, 124 and 159 reset, and item 147's second prerequisite set to 7.
  - The main menu's scenario start then runs Scenario_JoinDescription (0x4ca210) and InfoUI_AddScenarioDescription (0x4ab380):
    - the header and the wrapped text go into the info screen's description log, with the original's count/write mismatch kept;
    - g_Scenario_StartTicks and g_Scenario_FileName are set.
  - `main_menu_start_campaign` is MainMenu_StartCampaign (0x4c3ef0). `initialize_campaign` is InitializeCampaign's campaign part:
    - the story, from the config's storyline, else the registry's Fable<race>, else GetRandom;
    - the map, from storymap, else GetRandom;
    - `scenario\<map>.scn` with keep 1;
    - story variables 4001..4003 and g_ScriptVar_LastLoadID;
    - the random mirroring of the map;
    - the required story planets;
    - the player's starting buildings;
    - Galaxy_NameStarSystems;
    - the Krahen and Solarian protection flags.
  - `tutorial_start_game` is Tutorial_StartGame (0x4cb800) with Tutorial_LoadScenario (`tutorial/scn/tutorial<n>.scn`). The tutorial menu's five rings now set g_MainMenu_StartTutorial and the number, as the original does (they did nothing before).
- **Not ported**:
  - Story_Start: the "story" key, the campaign's storyline, init's story;
  - Tutorial_StartScript;
  - the campaign intro videos;
  - the campaign screen, so the campaign start can't be reached from the menu yet.
- **Checked**:
  - Headless:
    - the twelve scenario\*.scn files start, with planet, fleet and building counts equal to the files' lines;
    - the five tutorial maps start;
    - the campaign starts for the three races with two seeds each (story, map, mirrored coordinates, player 1/3/5).
  - On screen (`ig2 GAME_DIR`): Single player, Scenarios, Kémkedés, START flies off to the starmap (Shinari Köztársaság, 2333, Aurora).
  - Not on screen: the tutorial rings. The menu's clock follows real-time ticks, so the ring positions differ between IG2_INPUT runs and a click can't be aimed.
  - There is no recording of these starts (see to-trace).
  - `setup_check` on freegame s1200: 0 steps with differences.

## The campaign screen (2026-12-18)

The main menu's campaign ring (element 0xd, id 0x2b) opens the campaign screen, in
`ui/main_menu.cpp`:
- MainMenu_BuildCampaignScreen (kezdo_.xvb at 0.61, its directional light, the three
  emblem lights), MainMenu_SaveEmblemHomes and MainMenu_ResetEmblems;
- MainMenu_PlaceEmblem and MainMenu_UpdateRaceEmblems: the background's opening
  frames, then the emblems from their places to the turning circle, each with its
  160 x 160 element (0xe..0x10). A race picked moves to the middle and the others
  out; the campaign starting, it flies to the camera; closing, all go home;
- LoadEmpireInfoText (text\fajinfo.txt, "Empire 01".."03"), MainMenu_TypeRaceIntro
  and MainMenu_DrawRaceIntro: the hovered race's intro typed into five lines of
  font 4, with the cursor box;
- MenuScreens_Update's campaign part: the hovered emblem's lift, the circle's turn,
  the animation's ends (the screen closes, back to the races, the race forgotten);
- MainMenuUI_Frame: the ring opens the screen; a race (0x2c..0x2e) brings the
  difficulty rings (UpdateScene's elements 0x11..0x13); a difficulty (0x2f..0x31)
  starts the campaign (MainMenu_StartCampaign once the emblem has arrived);
- MainMenu_GoBack: back from the difficulties to the races, or the screen closes;
- leaving the menu removes the campaign light while g_MainMenu_CampaignLightOn is
  set (the ring clears it, so after the screen is opened the light is not removed:
  kept).

The race's intro video (PlaySpecificCDEntryVideo, CD entry 2, 3 or 4) is Bink and not
ported; the port goes on as if it played. Checked on screen: the human campaign starts
from the menu (Exterior 1, 2327, Normál). No recording covers it (see to-trace).

## The openings' laser boxes and sparks (2026-12-18)

New `ui/laserbox.cpp`, shared by the screens that open with laser boxes:
- UI_DrawLaserBox (0x49bba0): the box in 640 x 480 units cut at stage t. Four points
  run along the edges (the top one right, the right one down, the bottom one left, the
  left one up). Each has a fading line behind it: DrawFadingHLine and DrawFadingVLine,
  dots 2 darker each step. DrawFadingVLine turns the moving y into 640 x 480 units with
  the width; the bug is kept.
- The beams: 12 additive lines from the origin (g_UILaserBox_OriginX / Y), from one
  pixel left of it and from one pixel above it. Their colour is the colour / 5 plus
  rand() % 15 (three rand() calls), halved for the second and third sets.
- At each point: UISpark_Spawn10 (10 sparks, two rand() each) and a flare. The flare
  is laservago.bmp, two quads of (rand() % 10 + 15) / 1.5 and + 5 pixels, in the colour
  and in white, drawn with DrawTexturedTriangles_Blend mode 1.
- The box fades in below t 0.1 and out above 0.9.
- UISpark_Draw (0x49b690): each active spark as five additive dots (DrawPixel is
  DrawDot), the middle one in its colour, the four round it in half of it.
- The callers, from the asm (only help's is decompiled):
  - research: ResearchUI_DrawOpening, two boxes in (0, 0x70, 0xe3).
  - design: DesignUI_DrawTexts' end, five boxes in 0x4c grey from the four corners and
    the top's middle.
  - help: HelpUI_RenderCallback, two boxes. Its sparks are drawn whenever the progress
    is not 0, also once fully open; the earlier stub had the boxes' condition.
  - options: OptionsUI_DrawPanels, the load, save and quit buttons (and the tutorial's
    second button), the slot list and the main panel, each at its stage, in
    (0x3c, 0x50, 0xfa). Its sparks are drawn every frame.
- The MP connect screen's and the lobby's boxes belong to the network screens, which
  are not ported.
- DrawBoxOutline_NoCorners (0x498fd0) on the design screen: the carousel item's row
  under the mouse, colour 3. The info screen's three calls are in the old info screen
  (g_Debug_InfoOld), which is not ported.
- The effect polygons (DrawPolygon, with g_UIPanel_Effects):
  - research (end of ResearchUI_Draw): one on each side panel, kind 0, alpha
    (1 - fade) * 50 + 205. Their clock g_ResearchUI_PanelEffectInput_NeverSet is never
    set, so t is 0. The two echoes (kind from 0xa2d038 / 0xa2d03c, t 1 - fade) need
    fades that are never set either.
  - info (InfoUI_UpdateEmpireLights): the empire buttons' two polygons (kinds 0 and 3)
    at the button's drawn place, as on the diplomacy screen. They only show while the
    empire's ring value (0x96668c.., in the unused panel set) is above 0.
- `setup_check` on freegame s1200: 0 steps with differences (the boxes draw from the
  game's rand(), only while a screen opens).

## Winning and losing, and the high scores (2026-12-18)

New `core/endgame.cpp`:
- Net_ExitToMainScreen (0x4e8fa0): a single game clears the session's flags
  (g_Net_SessionOpen, g_Multiplayer_GameActiveFlag, which a single game sets too, the
  desync, tutorial and net-wait flags). The network game's sockets are not ported.
- Game_Win (0x522160): with a game on, the session ends, the main menu is asked for
  (view 0xf), and a .dsc scenario's time (g_Game_Clock - g_Scenario_StartTicks)
  that makes the high scores sets g_HighScore_Pending and g_HighScore_Time. The race's
  win videos are logged as not ported.
- The player's defeat (HandleEmpireDefeat): the session ends and the main menu is asked
  for. The lose videos are logged as not ported.
- Game_CheckVictory calls Game_Win where it used to stop the port (the last empire, and
  only allies left).
- The high scores in the registry file: "<scenario>point00".."09", "name00".."09" and
  "<scenario>crc" (Checksum_XorBytesIntoRing over the scores' bytes and the names'
  characters). Without all ten or with a wrong crc, fabscr.txt's defaults are used
  (Scenario_LoadHighScores). Also HighScore_Qualifies and HighScore_Add.

The main menu (`ui/main_menu.cpp`):
- MainMenuUI_EnterScreen with a pending high score opens the scenario's list and the
  name edit (field 0x99, g_HighScore_EnteredName, the player's name to start with).
- MainMenuUI_DrawTexts draws the time (string 0xf/3/3 with the ticks / 50), the
  caption, the name and the cursor.
- MainMenu_ConfirmTextEdit trims the name, adds the score and reads the scenario's
  scores again.
- The scenario list reads its scores through Scenario_LoadHighScores (registry first).

The options screen's quit to the main menu now ends the session too
(Net_ExitToMainScreen). ClearTutorialData is logged when a tutorial runs.

IG2_INPUT has a debugging action `frame:win:<scenario>`. Checked on screen: a win of
"intruders" from slot 14 shows the name panel, and the name goes into the third place.
The test's registry lines were removed afterwards. `setup_check` on freegame s1200:
0 steps with differences.

## The message's map (2026-12-18)

New `ui/messages_map.cpp`: the star map of a message block with a `#NNNN` number.
- RenderMessageUI (0x4d6db0), from MessageText_AddBlock, builds the picture:
  - screen\mesmap.bmp is stretched onto a black bitmap of the map's size;
  - the radar areas are filled: the player's fleets (and g_Story_RadarFleet) in blue
    0x2f, the player's known planets in red 0x2f (their blue cleared), the planet's
    range from g_Empire_RadarRangeByLevel by its radar level (+0x6e);
  - the rings: 12 points round each planet's area and 8 round each fleet's, set to 0x78
    where at most one area covers the pixel;
  - the colours are added (FinalizeScreenRender, saturating);
  - the known planets and the visible fleets are dotted in their owner's colour
    (g_MapDot_PlanetShape 4x4, g_MapDot_FleetShape 3x3; half colour where the shape
    has 1) at g_ColorIntensityMultiplier, all of them with the cheats. The marked ones
    are left out.
  - A starmap point (x, y) is at ((300 - x) * W / 600, (y + 300) * H / 600) on the
    map (x mirrored).
- Message_GetMapMarkers (0x63b7c6): the 55 map numbers' story planets (up to three)
  and the one story fleet (Story_ResolveFleet 0x4da for map 0x4d9).
- MessagesUI_DrawMap (0x4d9350): the bitmap at g_MessagesUI_MapX/Y (a BitBlt: point
  sampled, opaque) and MessagesUI_DrawMapMarkers (0x4d7ec0): the marked planets and
  fleets as additive dots at g_UI_Pulse300's strength (g_ColorIntensityMultiplier back
  to 100 afterwards).
- The port keeps the picture in the screen object and 1 in
  g_MessageUI_BackgroundBitmap; the original also keeps its bitmap until the next map.

IG2_INPUT has a debugging action `frame:msgmap:<number>`. Checked on screen on slot
14 (free game, so no story planets to mark): the radar areas, rings and dots draw at
(320, 326) over the messages screen.

## The tutorial's script (2026-12-19)

New `core/tutorial.{h,cpp}` (Ig2\tutorial.cpp; ig2source misc.c and tutorial.c):
- Tutorial_StartScript (0x64fb00): ClearTutorialData, `tutorial/main/script/<name>.tut`
  into `Game::tutorial_script` (the original's malloc(size + 100): 100 zero bytes after
  the end), the state's start values (the box at 398, 220; typing speed 15 / step 100).
  The main menu's tutorial rings call it with ("main", the part).
- ClearTutorialData (0x64fa20): the locks, the overrun switches and the AI switch
  restored; also from the options screen's quit.
- ParseTutorialScript (0x64fec0): every tag (AT, END, RETURNTOMAINMENU, SEEKCHAPTER,
  TYPE, COUNT, the DISABLE/ENABLE locks, the centring and finding commands, the
  waits, WAITFOREVENT's 43 events, the fleets given, ADD DESTROYERS TO TRADE with
  AddMarketItem, ...), each with its echo into g_LatestTutorialCommands.
- Tutorial_Update (0x6554f0): the pulse, the 15 s wait, the box's glide, the script
  run until a wait holds, the typing ('#C<n>#' colour, '#V...#' highlight, the word
  wrap at 40).
- Tutorial_CheckCountEvents, Tutorial_CountPlayerTanks, UI_ShowNotice.
- Tutorial_RecordOrReplayInput's replay and Input_PopKeyEvent's tutorial branch
  (TutorialRec_LoadMouse's 0x24-byte frames); SetCursorPos is left out.
- TutorialUI_DrawTextBox (the top bar's layer 3 panel) and TutorialUI_DrawText (after
  the screen's draw in GameDrawFrame): the characters, the pulsing highlight through
  the intensity 0x6ca1f0, the cursor box, the counter and command log.
- Tutorial_SignalEvent now releases the camera keys, the key queue and the colony
  camera's keys (Starmap_ReleaseCameraKeys, Input_ClearKeyQueue,
  ColonyCam_ReleaseKeys); the ground war's win (event 0x21) no longer throws; the
  radar's tutorial planet name (string 2,4,6, then event 1).
- `<DOUBLEGOMB ON>` calls the research screen's ResearchUI_ToggleDoubleMoney through
  `Game::research_toggle_double_money`.
- IG2_INPUT's `frame:tutorial:<part>` starts a tutorial part as its ring would (the
  rings move with real time, so a click can't be aimed).
- Not ported (logged): the speech (PLAYWAV's Speech_PlayFile; with no speech
  TutorialVoice_Exists is false), LOADSAVEGAME, QUIT, SEND MESSAGE, IRRITATEME,
  KURVAANYAD, the recorder, the music's duck target. The original's endless loops (a
  '#' code other than C or V in a TYPE text; a line break inside a quoted name of
  WAITFOREVENT, FIND FLEET, FIND PLANET, SHOW PLANET, TEXTURE) are logged and stopped.
- `setup_check` on freegame s1200: 0 steps with differences.
- **Checked on screen:** IG2_INPUT `300:tutorial:1`: the menu zooms out (about 7,000
  frames minimized), tutorial1.scn's starmap, the box at 395, 220 typing chapter 1's
  first text at the speech's pace. The game folder has only the HUN data, so the
  script is the Hungarian one (as the original would load); font 2 has no glyph for
  'Ü' (a box).
- The demo mode (DemoMode_StartGame) plays tutorial/main/script/demo.tut, which
  neither script archive holds: it stays not ported.

## The starmap's story commands (2026-12-19)

`ui/starmap_mouse.cpp`, Starmap_ExecuteCommand's last three:
- 0x10 (single player): the selected fleet is sent (Fleet_SetOrder 1, 1) to a planet
  with an owner picked by Random_WeightedPick(0, 1) (stream 0) over the planets.
- 0x11 (single player): the selected fleet's first unit of design 0x1c fires
  Story_TriggerSpecialEvent(0x11, fleet) and is removed.
- 0x12: Story_TriggerSpecialEvent(0x12, the current planet).
Not on screen: only story fleets offer the commands.

## The cheat console's commands (2026-12-19)

`core/console.cpp`: Console_ProcessCommand 0x4ba740, called on Enter in the console
line (field 1) when g_Console_Line is not empty. In a network game it goes to
not_ported (/clearlog, /kick, /kill and the chat). Otherwise, with g_DebugMode or
g_CheatMode set, the commands are tried in the original's order with its compares:
_strcmpi for whole words, strnicmp with the lengths the original pushes. Some lengths
are shorter than the word: "kil" kills empire atoi(p+4); "des" means dest, so
"destroy" and "desynch" never get past it; "dmea", "ddip", "dkem".

Ported:
- debug, m, kill, armageddon, vo1/vo2, over, r, ismerkedes, megismer, ctut, ms;
- the switches (dirany, infoold, asteroids, dmouse, tradecheat, the d* toggles,
  shadow, ut, arnyek, idojaras, specfx, radarrange, alltankinv, dbox, dmeasure);
- xchg, jump, dsz, ddip, dkem, seten, setgfx, dcol, ddelp, ddelf, dres, dlakossag,
  dgazd, dgo, dfinish, dfelejt, dgenciv.

The switches' notices are the original's texts in colour 7. The int switches (but
dscenario and dspeed) show (value == 0), so dai shows "AI: 0" when it turns the AI
off. dsz shows its five words in colours 7, 3, 6, 2 and 8. GameLog's lines are not
kept.

To not_ported:
- story, s, win, sm, dest, dcounter, tervcolor (the story scripts);
- skirmish (WriteConfigInt);
- csekk, keccs (the file reports);
- saveterv, saveallterv;
- spweditor, spwload, spwsave (the space battle editor);
- zold (UIColour_BuildRamps after the swap);
- kozepre;
- savetut, mp2 (the tutorial recorder);
- mc, mcm (the memory manager);
- anim (videos);
- exception;
- r2, dmulti, dgy, desynch, allweapons, destroy (network or battle syncs);
- dfelszin, depuletek, ddesnev, dnames, dregen, dgenmil (the galaxy or colonies rebuilt);
- seten's DesignUI_SelectFirstListed and ProcessAIAgents (the race swap itself is done).

Checked on screen (IG2_DEBUG, save14):
- "m 5000" adds the money in the top bar.
- "dai" shows "AI: 0" on the notice board.
- "dsz" shows its five words in their colours.
A tutorial game can't be used: the original reads no keys of the player while a
tutorial plays (Input_PopKeyEvent).

## The notice board and the game info lines (2026-12-19)

`ui/starmap.cpp` Starmap::notice_board, Starmap_FleetCallback from 0x5bf68f, after the
transfer panel's texts:
- Outside a network game the board scrolls one pixel each time g_CurrentTickCount
  passes g_Notice_ScrollTime + 100. At 10 pixels an empty notice (colour 3) moves the
  lines up.
- The game info lines (g_GameInfo_Active) at (0x14, 0x28 + 10 i), in their value as
  the colour.
- UI_ShowNotice's 8 lines under them, clipped to a viewport from the first line down,
  with the top line fading by the scroll.
Checked on screen with the console's notices. The scroll was not seen: save14 is
paused, and the tick count stands still.

## Planet_ChangeOwner's front-end parts (2026-12-19)

`core/planets.cpp`. When the planet changing hands is the current one:
- With the build panel open, it shuts as on the starmap (frame 0x11, animating). The
  rotation and tilt targets go back to the saved ones. Starmap_RestorePanelCamera
  runs when the panel moved the camera, without its click sound. The production
  models are removed.
- While placing a building on its colony view, the placement model is removed
  (g_Colony_PlacementModelRemove).
- On its colony view, the build, tax, auto-build and priority lists close.
- RefreshCurrentPlanetUI runs through Game::refresh_current_planet_ui, which
  app/main.cpp sets.
Only the virus cure still throws. Not seen on screen: no save takes the planet that
is open.

## The starmap's cheat texts (2026-12-19)

`ui/starmap.cpp` Starmap::cheat_texts, Starmap_DrawOverlay from 0x5bd2f5 (read from
the asm; Ghidra has no function there). In cheat mode, while the overlay is shown:
- a selected planet's virus time;
- Story_GetFleetLevel and g_Difficulty;
- the story and load ids;
- the mission ids of the 256 lists;
- the story history's ids;
- the running story timers (id : ticks / 50).
Story_GetFleetLevel (0x5d2f82) is computed in place. It has no other caller in the
port yet.
Checked on screen on save12 (IG2_CHEAT): "1 4", "s680 m560", the mission and history
lines and four timers, in colours 2, 6, 3, 7 and 3.

## The cheat profiler grid (2026-12-19)

`app/mainloop.cpp`: Debug_DrawProfilerGrid 0x657ef0, after the mouse cursor, in cheat
mode with g_Debug_Measure (the 0 key). It draws four columns of 20 over
g_Debug_ProfilerCounters. Nothing in the exe counts into them, so the grid is the
numbers 1..80 and a "100" at 1 (counter 0, set to 1 by the draw itself). Checked on
screen on save14 (IG2_CHEAT, key 0).

## The fleet icons' names, cheat line and mark (2026-12-19)

`ui/starmap.cpp` `draw_fleet_icons` (Starmap_DrawFleetIcons 0x5a43b0), from the asm:
- **The icon's place was swapped.** Sprite_DrawFrameClippedBlend's third argument is
  x, and the asm pushes ftol(sx - 14) there and ftol(sy - 10) as y. The +0x52 bit 5
  icon gets (sx - 7, sy - 5). The port had (x - 10, y - 14) and (x - 5, y - 7).
- **The names:** a +0x53 bit 3 fleet's name (only the player's in a network game,
  unless the cheat is on) at (sx + 1, sy + 10) in colour 0, then at (sx + 1, sy + 9) in
  colour 15 + owner. Font 1, flags 0xf, 20 characters.
- **The cheat's line:** for the current fleet in fleet view, "f/ships:" (or "(f)") and
  then " order kind tx ty", or with g_Debug_ShowFleetStrength " !+0x60! t:dist". It is
  drawn at (sx + 1, sy + 16) in colour 0 and at (sx, sy + 15) in colour 15 + owner,
  30 characters.
- **When:** the names and the cheat's line are skipped during a screen transition
  (unless capturing) and when zoomed-in hide is on.
- **The mark:** on the starmap, a +0x52 & 0x84 fleet gets sprite 6, frame
  (g_GameTick / 200) % 4 + 1, at (sx - 15, sy - 13). The mark is drawn even when
  zoomed-in hide is on.
- **Checked on screen** (save14, IG2_CHEAT): the names showed (Conqueror, Kra'hen
  flotta, ...), and so did "(30) 1 0 -9.14 115.68" under the current fleet.
- **Not ported:** Starmap_UpdateWormholeEffects. Wormholes come only from story 239,
  and the effect list is not in the port. The stale "not yet" comments in the starmap
  were cleaned up.


## The player's commands (2026-12-19)

- **Commands the front end already sent are now ported:**
  - Starmap: 0x17, 0x1a, 0x400, 0x406, 0x407 and 0x40f.
  - Colony: 0x23, 0x27, 0x12c and 0x133.
  - Space battle: 0x75.
  - The notices 0x3fc and 0x3fd.
  - The details are in [to-trace.md](to-trace.md).
- **The console** sends what it sends in the original, through a new hook,
  `Game::send_command` (set by the app to `ui::sync_multiplayer_command`). This covers
  dgy's 0x40f and allweapons' 0x75 + 0x3fd.
- **Ground groups' waypoint lists** are kept, and the port's save format is now 3.
- **The self-destruct** runs to its end (DestroyColonyBuildings).
- **Checker:** freegame s1200, 120294 steps, 0 with differences.


## The story engine (2026-12-19)

- **Story pass:** UpdateStoryState's pass, its tail and the story helpers are ported
  (`core/story.cpp`).
- **Scripts:** the seven stories running in the story save (118, 179, 181, 199, 242,
  400, 401) are translated (`core/story_scripts.cpp`). Their branches that need
  helpers not ported yet throw. See [to-trace.md](to-trace.md) 19.
- **Viewed messages:** Story_OnMessageViewed keeps its list in `Game::story_lists`,
  like the others. Before, it read the heap marker of a loaded save as a pointer.
- **Save format:** 4. The end queue and the research-done queue are kept.
- **World helpers:** the story's planet, fleet, message and objective helpers are
  in `core/story_world.cpp`, ported from the asm. Stories 6, 10 and 23, the rest of
  179 (but its end) and 181's timers, Story_GiveRivalsFleets and the end actions 2, 4, 6 and 10 now
  run.
- **Message reads:** the checker now replays story message reads.
  - `tools/ig2rec.py` writes each record's done and viewed bytes (+4, +5) as screen
    writes.
  - `setup_check` calls Story_OnMessageViewed when +5 goes to 1.
  - The checker also replays message answers: `tools/ig2rec.py` writes the
    answer lists, and `setup_check` calls Story_OnMessageAnswered for each answer
    added. The story's draws on the screen wait for the answers, which make them.
  - `IG2_WATCH_INT=addr,...` prints the named ints as they change.
  - `U planet slot x y z` lines (and `IG2_UNITS=FILE` with `U tick ...`): where the
    colony screen put a ground group; the checker takes its height.
  - `IG2_FLEETDIFF=1` lists both sides' fleet slots (owner, name) at a snapshot
    whose fleet records differ.
- **Checkers:**
  - slot12 s1200, from a tick-vectors file regenerated with the landing clicks and
    message reads and answers, and `IG2_UNITS` (the colony screen's group
    heights, `ig2rec.py unit-heights`): every step matches to tick 73,251, 10 ticks
    into the recording's last battle (the virus, a failed story check's catch, stories
    102, 150, 403, 816, 820, stories 22, 134, 170, 501, 680, 806, 821 and 854, the
    spy screen's draw for a caught spy, story 22's arrival target, SetSpecialEmpireStatus,
    StoryCheckSpyCaught, CountAvailableMissions and Research_SetStatus ported).
  - freegame s1200: 120294 steps, 0 with differences.

## The colony screen's unit under the mouse, and reused scene slots (2026-12-21)

- **The bug the user saw:** with a Heavy Fortress under construction, every click on
  the colony screen selected one of its turrets. Its turrets exist from placement
  ("not placed yet", +0x18c flag 4), their guns are hidden, and a hidden object's
  drawn place (+0xc0) is never written: the gun keeps what its scene slot held. The
  mouse tests do not leave unplaced turrets out ([ig2source bugs.md](../../../ig2source/docs/bugs.md#colony)).
- `Scene::add_object` (Object_Create) keeps a reused slot's drawn place, as the
  original does; a new slot starts at 0 (the original's is heap garbage).
- `g_Colony_MouseObject` is now set (Colony_UpdateScene's loop over the groups with
  `unit_hit`, GrWar_CheckCoordinateCollision); it was -1 always. It picks the cursor
  shape.
- Checked: freegame s1200: 120294 steps, 0 with differences. Not checked on screen.

## The simulation's own commands: the player's empty fleets, cancelled offers (2026-12-23)

- **The bug:** in a game the port plays by itself, the player's emptied fleets never
  went away. `Fleet_RemoveUnit` and `Starmap_UpdateSimulation` delete a computer
  player's empty fleet at once, but a human's only by command 0x1b, which they send
  (`SyncMultiplayerState(0x1b, player, 4, &fleet, 0)`) and which runs at the next step,
  in single player too. The port logged those sends as not ported.
- **Files:** `core/game.h` (`Game::send_ints`), `core/fleets.{h,cpp}`
  (`transfer_shows`), `core/ai_daily.cpp`, `core/starmap_sim.cpp`, `core/diplomacy.cpp`.
- **Change:** the three sends of the simulation go to `Game::send_command` (the front
  end's outbox): 0x1b from both places, and 0x41 (the event's sender, +0x38) from
  `Diplomacy_DailyUpdate` when a waiting offer no longer applies (asm 0x48ff7b). Both
  0x1b sends skip a fleet the transfer window shows (view 2, `g_Transfer_Open`, either
  side; asm 0x5c6826), which the port did not check; `Transfer_Close` deletes that
  one. Without `send_command` (the checks) nothing is sent: their commands come from
  the recording, these included.
- **Checked:** freegame s1200: 120294 steps, 0 with differences. Not checked on screen.

## The ground battle's particles (2026-12-23)

- **The gap:** a blast on a colony screen (a group or building destroyed, a detonation,
  a pod exploding on landing, the self-destruct's end) calls `DrawParticle`
  (0x4287e0) 16 or 24 times, which puts kind 7 effects in the battle's +0xd8 list
  while the self-destruct timer (+0x334, -1 when none) is not 0. The port only
  skipped their rand() calls, so its effect list lacked them: later shots took other
  slots than the original's, and the list was trimmed shorter.
- **Files:** `core/grwar.{h,cpp}` (`grwar_draw_particles`, `grwar_update_effects`,
  the eight call sites), `core/espionage.cpp` (`BuildingBlast_Construct`'s blast).
- **Change:** `grwar_draw_particles(planet, n, scale)` makes the three rand() of each
  particle's velocity (vy, vx: rand() % 60 / 10 - 3; vz: rand() % 30 / 10 - 4; divided
  by 1.5, by 1.2 for a detonation's own blast, not at all for a building's) and the
  record: velocity, kind 7, attacker 10000, and the two rand() of its 3D object. The
  position stays 0: only the screen reads it. `grwar_update_effects` now runs the
  original's particle loop (asm 0x420f65) every even frame while a colony screen is
  shown, for every planet after its arrivals: the life (+0x2c, never set, so 0) is
  counted down, the particle moves, falls (vz + 0.05), ages by 0.01 once vz > 0
  (+0x3c) and goes past 1.0; on the planet's own screen three rand() for its smoke.
  The screen is the checker's view (`Game::screen_view`) when it has one.
- **Fixed on the way:** `DestroyColonyBuildings` skipped 46 rand() (15 particles);
  it makes 16 (49 rand(), asm 0x409287..0x409e86).
- **Checked:** freegame s1200, slot12 s1200, campaign2 s0: 0 with differences. The
  battles' effect counts (+0xe8) at freegame's 166 snapshots now match the original's
  except 30 counts during battles, off by 1 to 8 (before: planet 1 at tick 198,000 had 1 against
  the original's 20, and with particles that were never freed, 1,265). The checker
  runs a gap's screen frames together under the tick's view, which may account for
  the rest. Not checked on screen.

## The text-loaded design and item names (2026-12-23)

`LoadGameTextFiles` (0x494c30) copies texts into two data tables after loading
them, with `strncpy` (cut at n bytes, the rest zeros), asm 0x49549a..0x4955fe:

- the 47 default unit designs' names, text 17/7/1..47, 0x14 bytes at
  `g_DefaultUnitDesigns` (0x6d41f8, 0x84 apart);
- item 0's name, text 17/7/1, and items 1..192's, texts 17/8..17/11 (48 lines each),
  0x10 bytes at `g_DefaultItemTable` (0x6948a0, 0x114 apart).

The port's text loader did not make these copies, so a game the port starts kept the
exe's English names ("-NONE-", "-Fighter"). `StartNewGame` copies the item table into
`g_Item_Name` (0x982d38). `Game::open_game_dir` now makes the copies. All 240 names
match the original's start-up snapshot (`war4/setup.txt.before`) byte for byte. The
checkers start from snapshots, so they are unchanged (freegame s1200: 120294 steps, 0
with differences). to-trace 22 is updated: what is left of the start-up difference is
screen and runtime state.

## A planet's ground groups when a design is cancelled or sold (2026-12-23)

Two calls into the ground battle that the design code named as not ported:

- `CancelDesignProcess` (0x476770) with a planet as the holder switches the planet's
  ground groups of the cancelled design to the replacement as well:
  `GrWar_SwitchGroupsToDesign` (0x439f30)(owner, from, to) on the planet's battle.
  Every group of the owner's with design `from`, unless its flags have 0x4000000 or
  0x20000, takes `to` and has its weapons set again (`UpdatePlanetObjectProperties`).
- `Design_DeleteUnits` (0x51f710): after `Tanks_Remove` takes a planet's stack of the
  design, `GrWar_DeleteUnitEntry` (0x427510, just `GrWar_RemoveOneTank` on the planet's
  battle) runs once for each of its tanks, as the planet's owner's (asm
  0x51f88a..0x51f8ca). The original's log line before each is not ported.

No recording has either path yet; the checkers are unchanged (freegame s1200, slot12
and campaign2: 0 with differences).

## The heap state against the original's saves (2026-12-23)

`setup_check` has `IG2_SAVED=PREFIX`: at each snapshot tick T with a
`PREFIX<T>.blocks` (the save the recorder had the original write just before that
snapshot, `IG2REC_STATE`), it loads that save into a second game and compares what
the `.data` snapshots cannot show: every empire's unit designs (count, then designs
1..count byte for byte), the fleets and fleet units, each planet's building records
(1..used), the mission, history, pending and viewed story lists, the info lines
shown, the notice board and the fleet waypoints (0..count). `IG2_SAVED_ALL=1` lists
every differing building record, not just the first.

Run on freegame from s1200 (`IG2_SAVED=$R/vectors/freegame/s`), it found free
building slots whose damage (+4) was 50000 above the original's, or 30000, 70000 or
100000 above. `DistributeDamageToGroup` (0x40f7d0, not 0x40f7f0) ends by setting the
building's damage to its hit points less its turrets' first members' hit points. When
the loss of the last turret removed the building in the same call, the slot is free by
then, and the original reads the type again (asm 0x40fb1b): type 0, 10000 hit points.
The port used the fortress type it read at the start. The port now reads the type
again. A new building sets its own damage, so the leftover was never read. Now all of
it matches at the five snapshots: 1027 designs, 39 fleets, 124 fleet units and 2510
building records at the last. This settles to-trace 12.

## The panels' texture and frames, the cursor, a stopped clock (2026-12-23)

Three reports from playing the port:

- **The blue boxes had no texture.** Every screen's set-up loads the boxes' fill,
  `dt.bmp`, from the design screen's texture folder. The original's string is
  `textures/design/screen/` (nine copies in the exe; the archive is
  `textures_design_screen.dat`, its names `textures\design\screen\...`). The starmap,
  colony, diplomacy, options, main menu and help screens had `textures\design_screen\`,
  found nothing, and drew the boxes in their plain colour. The help screen's vector
  folder had the same slip.
- **The colony's build panel and minimap had no frame.** `Sprite_DrawFirstFrame`
  (0x497370) and `Sprite_DrawFirstFrameAt` draw a sprite record's own place (+0, +4)
  without `Sprite_DrawFrame`'s division by the frames a row (+0x20). The colony's
  records 12 (the build panel's frame, 223 x 153 of image 17) and 13 (the minimap's
  frame) have 0 frames a row. The port's sprite helpers (colony, top bar,
  `Draw2D::sprite_frame`) gave up on any record of 0 frames a row; frame 1 now takes
  the record's place directly. Another frame of such a record still draws nothing (the
  original would divide by 0).
- **The cursor left the window,** so the edge scrolling of the starmap and the colony
  hardly worked. `InitializeApplication` clips the cursor to `g_Mouse_ClipRect`,
  (0, 0)..(637, 475) of the screen. The port sets that part of the letterboxed screen
  as the window's mouse rect (`SDL_SetWindowMouseRect`) at each frame it changes; SDL
  lets the cursor go while the window does not have the focus.
- **The clock stopped after a ship lab was placed.** A scripted run (a save, F3, the
  lab from the build list, a click on the ground, top speed for a game week) builds
  and finishes it with the clock running, so the cause is still open. When the
  simulation throws, the window title now gives the reason, and `stopped.txt` (the
  reason) and `stopped.ig2save` (the state then) go into the save folder.

## The stopped clock was the autosave; the radar fields' streaks (2026-12-23)

- **The clock stopped on the autosave.** The new `stopped.txt` gave the reason: "cannot
  write the save .../port-saves/save24.ig2save". The game was started with
  `--save-dir` naming a folder that did not exist. The autosave on the 1st of every
  sixth month threw, and the main loop stopped the simulation. The earlier stop
  after the ship lab was very likely the same autosave: the lab was nothing to do
  with it. `save_game` now makes the save's folder when it is missing. The autosave
  (port-side) tells a failed write on the console and the game goes on.
- **The radar fields were streaked.** The starmap's radar rings (`rrange.xvb`,
  `rrang2.xvb`) overlap at nearly the same depth, faded and added. The port asked for
  a 24-bit depth buffer, and the rings' depths came out unevenly against each other,
  in streaks. `InitializeDisplayMode`'s EnumZBufferFormats callback (0x46bf10) copies
  the first format and stops at the first 16-bit one, so the original draws with a
  16-bit z-buffer. The port now asks for 16 bits. That took the streaks away, but the
  overlaps were then twice as bright.
- **The radar fields as one even area.** A screenshot of the original shows the union
  of the fields in one colour. `Render_DrawObject` (0x506cdb) has a second pass for a
  mesh with flag 0x10, which the rings have (forced on). The clipped draw leaves all
  the mesh's points in `g_RenderVertexBuffer` (0xa2df78) and their count in 0xa2dc20
  (the running index of `RenderClippedTriangles_Type3`, across every batch). The pass
  draws them once more, untextured, in 0xff000000, with ZWRITEENABLE on, each depth x
  0.95 and the rhw 1 less that. Additive, it shows nothing, but a later ring over the
  same place fails the depth test. The port's `draw_mesh` now does the same over all
  the mesh's batches. The ring meshes' faces carry material words 0, 110 and 0x3f80,
  which split them into several batches in the port, so the pass has to cover all of
  them.
