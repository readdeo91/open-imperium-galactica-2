# Front end roadmap

What is left to build for a playable front end (`port/src/app`, `port/src/ui`), in
the order that gets to a playable game soonest. `docs/changes/frontend.md` records
what each step did once it is done.

## Rules for every step

- **Port the original's code exactly.** Follow its logic exactly, bugs included. Name
  the original function and its address in a comment.
- **Screen state lives in the memory image.** It stays in the original's globals, so
  the simulation reads what it expects.
- **Use the core's code.** Where the screen does something the simulation also does,
  call the core's version instead of writing a second one.
- **Port missing core paths in the core.** When a screen reaches a path the core
  doesn't have, port it there, in a small commit of its own. Then run the checker: it
  must still reach tick 161,998.
- **Sources:** ig2source (`src/*.c`, `names/names.csv`, `docs/`). Where Ghidra's
  output is unreadable, decompile headless (`tools/ghidra/`) or read the disassembly.
- **Check every step on screen:** take `IG2_SHOT` screenshots. Where it helps, compare
  with the original running through `tools/run.sh` (check `ps` first that it isn't
  already running).

Sizes below are the original's machine code in bytes (from the name table). They are
a rough guide to the work involved.

## Where it stands (2026-12-15)

- **Done:**
  - The program around the screens: the view switch, the input pass, click masks,
    tooltips.
  - The starmap: the scene, camera, time and speeds, fleets and planets, the lines,
    the panels, the minimap, most of Starmap_HandleMouse and Starmap_HandleInput.
  - The top bar, its drop-down lists, the console line, and the notification ticker.
  - Every in-game screen of Phase 4: colony, research, messages, info, design,
    diplomacy, spies, trade, options, help. Each has its own "not ported" list in
    `docs/changes/frontend.md`.
  - The game's own mouse cursor (MOUSE.BMP).
  - The space battle's scene, glide, camera and draw; its mouse, keys, orders, focus
    glide and shot camera, panels, selection models, overlay and HUD (no combat effects yet).
  - The ground battle's units in the colony view (no HUD, effects or orders yet).
- **Not started:** everything outside the game (Phase 6), sound (Phase 7), network
  (Phase 8).
- **Checker:** the full check from s1200 still gives 120294 steps, 0 with
  differences, and no fleet record differences (2026-12-15, at 54ed649).

## Bugs to fix and things to trace

- [x] **The colony can't be reopened from the starmap.** Traced: not a bug. A space
      battle at the planet starts and the original switches to the battle view, where
      the F-keys are locked.
- [x] **Page Up / Down showed the same colony.** Colony::leave didn't restore
      g_CurrentPlanetID at the end, as CleanupPlanet does. Fixed, with the rest of
      CleanupPlanet (the camera kept in the planet record, command 0x26, ...).
- [x] **The colony's zoom keys.** Colony_HandleInput (0x458410) is ported
      (`ui/colony_keys.cpp`); its cheat keys are logged as not ported.
- [x] **Folder strings in the game's memory use '/'.** ResolveFilePath turns them
      into '\\'; `core/archive.cpp` now does the same, for every path.
- [ ] **A save with a live ground battle.** The units were checked only with the
      player's idle tanks on check98240's planet 52. Still unseen: mines, turrets,
      enemy units, units being built (the pulse), the drop with the carrier, units
      removed during the battle, the selection grid and the manipulation sign.
- [ ] **The space battle on other saves.** It was checked only on check98240.
- [ ] **A save with the story triangle** (Starmap_ObjectCallback), and one with
      waypoint dashes and wormhole lines (see Phase 0).
- [ ] **Delete `run/headbuild`**, the build of 2cec86b used to compare the colony
      re-entry (after asking).

## Phase 0: loose ends

- [x] Fix the stale header comment of `Starmap::draw_overlay` (`ui/starmap.cpp`,
      around line 660). It still says the planet names and the lines are "not yet".
- [x] Try the time buttons with the mouse in a live window. Done (2026-12-19) with
      IG2_INPUT's move/down/up on save14: play runs the clock, and the fastest button lights
      up with its tooltip and moves the date on.
- [ ] Look at the waypoint dashes and wormhole lines on screen. No save has shown
      them yet, so a save with them needs to be made or found.
- [ ] grwar.cpp and empires.cpp each carry a one-line notification change. Merge
      them with the other session's work on those files when it lands.

## Phase 1: the program around the screens

Nothing past the starmap can work until the main loop switches screens as the
original's does.

- [x] **The frame dispatcher.** Port Game_DrawFrame 0x4b9f20 (1.9 KB) and the screen
      switch in MainGameLoop_Update 0x4c1140 (1.5 KB):
  - g_RequestedViewMode → g_CurrentViewMode;
  - g_ViewSwitchPending and g_UI_AnimInProgress;
  - each screen's enter and leave hooks and its `_EnterStep3`;
  - View_LoadUIImages / View_UnloadUIImages;
  - the overlay screens' return views (help, messages, options).

  The view numbers are in ig2source `docs/debug.md` ("View numbers").
- [x] **The input pass.** Input_HandleKeys (7 KB): the F-keys and screen keys, Esc,
      Pause, +/-.
  - Mouse_UpdateState, as a port of the original's snapshot and edge flags, in place
    of the app's direct SDL handling.
  - The held-button loop and g_UI_HoverLocked, from the main loop's input pass.
- [x] **Click masks.** g_UI_MaskResource / g_UI_MaskPixels, so that
      `find_ui_element_at_mouse` hits mask elements. Many screens are mostly mask
      elements.
- [x] **The mouse cursor.** MOUSE.BMP, with the shape and animation rules in
      ig2source `docs/rendering.md`.
- [x] **Tooltips.** The element tooltip text and its timing.
- [x] **The rest of the frame:** the cheat profiler grid (Debug_DrawProfilerGrid,
      cheat mode only; done 2026-12-19). The version text and the three blink flags
      are done.
- [x] **Program start (InitializeApplication, 5 KB):** ig2.ini (Global_Init_Step1:
      the five values at their columns into g_Config_*, the sampling-rate check; missing:
      the program stops), init/config (startscreen, debugmode, nolog, singlelog,
      loglevel, lang: g_Language and the language folder), the `load<N>` and `demomode`
      switches (core/startup.cpp, app/main.cpp), the options' registry key as the file
      GAME_DIR/ig2port-registry.txt (Options_LoadFromRegistry at start-up,
      Options_SaveToRegistry at exit, the End key and the player name,
      Options_SaveTableToRegistry when the options screen applies its switches). Not
      ported: the single-copy check, `profile`, the network's registry values.

Done when the app can move between the starmap and an empty placeholder for any
other view and back, through the original's switch.

## Phase 2: a playable starmap

- [x] **Starmap_HandleMouse** 0x5af320 (20 KB, the biggest single piece; done in
      `ui/starmap_mouse.cpp`, with the fleet panel's, tank info's and transfer's rows):
  - selecting, the radial menu, and orders (move, attack, waypoints, redirect);
  - zoom with the pad buttons;
  - the minimap clicks.

  It replaces the stand-in `Starmap::click`. The orders go through the core's
  Fleet_SetOrder and the commands queue.
- [x] **Starmap_HandleInput** 0x5b7c50 (3 KB): the rest of the starmap's keys
      (`Starmap::key`).
- [x] **The fleet panel** (Starmap_FleetCallback 0x5bee60, 5 KB, and set 0xb80158's
      update). **The planet panel** (Starmap_PlanetCallback 0x5c0100, 3 KB).
  - Done: the transfer panel; the fleet panel's groups, models, texts and rows; the
    tank info's models, list and rows; the unit and stack menus
    (commands 0x34 and 0x35).
  - Also done: the selected row's box (DrawUIBox_Type2 0x49dcf0, with UIBox_Tick).
  - Also done: the notice board and the game info lines (2026-12-19).
  - Also done (2026-12-19): the fleet icons' names (+0x53 bit 3), the cheat's line
    under the current fleet, and the +0x52 bits 2, 7 mark (sprite 6). The icons were
    drawn at (x - 10, y - 14) and (x - 5, y - 7); the asm has (x - 14, y - 10) and
    (x - 7, y - 5). Fixed.
- [x] **The minimap** (Starmap_DrawMinimap 0x5c1210, 2.6 KB).
- [x] **Selection markers** (sprite sets 3 and 6), and
      Starmap_RefreshProductionPreview with the production model (gyartas.xvb,
      keyframed, and Starmap_UpdateProductionPanel's preview models).
- [x] **The remaining visuals** (what is left is blocked or belongs to another phase):
  - ~~radar range rings~~ (done: Radar_BuildOutline, the outline sprites and the ring
    models);
  - ~~wormhole sprites (set 7, Starmap_SyncWormholeSprites)~~ (done). The wormhole
    particles (emitters, swirl and glow lists, DrawParticleSystem) wait for the
    campaign: only story scripts make wormholes. They call `rand()`, so they must be in
    before campaigns are;
  - ~~drifting clouds, Starmap_PulsePlanetSprites and the pad's glow~~ (done);
  - ~~orbit-base models (Starmap_LoadOrbitBaseModels)~~ (done);
  - space-battle groups (g_SpaceBattle_SceneGroupObject): made by SpaceBattle_SetupScene, so they belong to Phase 5.
- [x] **Starmap_ObjectCallback** (the story triangle), with ClipAndDrawTriangles.
      Not yet seen on screen: no save has the triangle.
- [x] **The cheat's texts** in Starmap_DrawOverlay. Done (2026-12-19), checked on save12.
- [x] **InitGameVariables after a camera glide.** It is named in `game.missing`.

Done when a game can be played on the starmap alone: fleets moved, planets attacked,
invasions run (simulated), time passed.

## Phase 3: the rest of the top bar

- [x] **The drop-down lists:**
  - TopBar_HandleMenus 0x5594f0: the screen list (element 6), the message list
    (element 7) and the research list (element 8);
  - TopBar_DrawMenuTexts 0x558de0 and MessageList_DrawLines 0x55aec0.

  The screen list is the main way to reach the other screens, so it needs Phase 1.
  Done; ResearchUI_GoToTech (the research screen's page) waits for the research
  screen in Phase 4.
- [x] **Text editing in the bar.** The g_TextEdit_* fields with field 1, and the
      cursor box (DrawColoredBox_Thunk). Done: the console line opens with Enter or `
      in debug mode (IG2_DEBUG) or a network game. Console_ProcessCommand is in
      `core/console.cpp` (2026-12-19); the commands that need the story scripts, the
      editors, the memory manager, the tutorial recorder or the network go to
      not_ported.
- [x] **UI_DrawOverlayPanels** 0x55a0f0: the panels drawn over every screen
      (tooltip, drop-down boxes, the tutorial text box). Done and called from the
      starmap; each later screen calls it from its draw. The tutorial text box waits
      for the tutorial.

## Phase 4: the other screens

Ordered by how much a game needs them. Each screen is a full port: enter and leave,
tick, draw, mouse and keys, and its own UI images.

| order | view | screen | functions (bytes) | notes |
|---|---|---|---|---|
| 1 | 3 | colony | ColonyView_ 23 K, ColonyUI_ 14 K, Colony_ 66 K, colony3d.c | building, the 3D colony scene; the core has `colony.cpp`. The ground battle is drawn here (Phase 5). |
| 2 | 4 | research | ResearchUI_ 30 K | **done**; 3D research scene (UpdateResearch3DScene_Internal), the scrn01ki in/out animations |
| 3 | 10 | messages | MessagesUI_ 18 K | **done** (not the videos); the message's map; the message list and the story conversations; needs the story text and animations (anim.c) |
| 4 | 9 | info | InfoUI_ 43 K | **done**; charts; the core has `charts.cpp` and `infotext.cpp` |
| 5 | 5 | design | DesignUI_ 33 K | **done** (not the demo mode); ship and tank designs; the core has `designs.cpp` |
| 6 | 6 | diplomacy | DiplomacyUI_ 47 K | **done** (not the sounds, the heads' animations on the circle, the tutorial's signal, the demo mode); the empires' balls, the 66 menus, the composed sentences, offers and answers (commands 0x3e-0x40), the exchanges |
| 7 | 7 | spies | SpyUI_ 34 K | **done** (not the sounds, the face animations on the circle, the demo mode); the agents' carousel, the orders (commands 0x47-0x4c), the reports, hiring, the skills |
| 8 | 8 | trade | TradeUI_ 13 K | **done** (not the sounds); the market, the preview, buying (command 0x51), the orders, the ticker |
| 9 | 13 | options | OptionsUI_ 17 K | **done** (not the sound, the gamma ramp, the registry); the switches, sliders, presets, the 24 save slots: save into --save-dir, load by starting again |
| 10 | 1 | help | HelpUI_ 11 K | **done**; HELP.DAT topics, the word wrap, tags, pictures, the scroll bar |

Still missing on the colony screen, apart from the ground battle: the chimneys' smoke,
BuildingBlast_Construct's visuals (the storm model, the sinking building, the particles and the explosion lights),
g_ColonyViewData's triangles, the fog (Render_SetFogColor and the fog base's colours).
The fog is a device feature, not a colony one. The original turns D3D fog on for most
materials (render state 0x1c, with specular 0x1d and the fog colour 0x22) and writes a
fog factor into each vertex's specular alpha: the lower of g_Render_FogTable[depth]
(Render_BuildFogTable from Render_SetFogRange) and the vertex's own value, or the
object's byte +0x17 for some objects (misc.c 102190). The port's Device ignores
`TLVertex::specular`. In GL 1.x it could be done with glFogCoordPointer (linear, start
0, end 1, coordinate 1 - alpha / 255). The specular colour, which D3D adds to the
texel, would need a second pass or a combiner. It touches every 3D screen, so it needs
the original's screenshots to check against. Done since: the weather (the rain,
the snow's drift, the lightning), Colony_UpdateLighting's lights and sun, the roads, the lakes' waves
(UpdateColonyVisuals), the buildings' rise while built and their markers, the scaffolding and its fall, ColonyView_AddBuilding and ColonyView_RemoveBuilding.

Shared by several screens: the demo mode (DemoMode_ShowModel), the videos and voices on
the messages screen. Done since: the openings' laser boxes and sparks (UI_DrawLaserBox,
UISpark_Draw) on the research, design, help and options screens, and DrawPolygon's
effect polygons on the info and research screens; the message's map (RenderMessageUI,
the markers).

Done for each screen when it is reachable from the top bar, it looks like the
original's in screenshots, and its actions change the game through the core.

## Phase 5: the battles

This is shared with the core work on `spacewar.cpp`, `grwar.cpp` and
`grwar_engine.inc`. Agree with that session first: they are being changed there.

- [x] **The space battle screen** (view 11): the scene, the glide in and out, the
      camera, the draw and the tick (`ui/space_battle.{h,cpp}`).
  - Done since: the mouse and keys (selection, box, orders, camera moves, groups),
    the focus glide and the shot camera (`ui/space_battle_mouse.cpp`).
  - Done since: the weapon buttons, the unit's and the selection's panels, the height
    marker, the retreat confirmation, the selection rings and models, the guns'
    markers and the minimap's line overlay.
  - Done since: the HUD callback (SpaceBattle_DrawHud: bars, brackets, crosses,
    the selection's texts, the way point arrows) and DrawRotoSprite.
  - Still to port: the combat effects (SpaceBattle_DrawCombatEffects, the +0x2de4
    effect objects), the battle editor, the sounds and music.
- [ ] **The ground battle** (in the colony view). GrWar 115 K.
  - Done: the units' models and their per-frame placement (UpdateGroundWarObjects,
    GrWar_UpdateSelectionVisuals, UnregisterPlanetObjects; `ui/colony_war.cpp`); the
    keys (Colony_HandleInput); the selection overlay (UnitGroup_DrawSelectedOverlay:
    ground quad, target marker, counts); the selection lines (Colony_DrawSelectionInfo,
    kind 1); the minimap's unit dots; UnitGroup_UpdateSmokeAndPulse (in the core);
    clicking a unit (SelectUnitTarget, GrWar_CheckCoordinateCollision); the camera
    following a unit; the landing pods' clicks and the waiting unit's design name (not exercised:
    no save has them); a spied planet's red footprints; the placement grid (UpdateGroundWar); the landing zone's outline (ProcessObjectPoolUpdates); the damaged units' smoke (the +0x1bc effect list, DrawParticleSystem); the units' shadows and path marks (Colony_DrawBattleAndFlare, GrWar_DrawBattle, UnitGroup_DrawModelAndPathMarks, GrWar_DrawUnitModel); the lens flare (Colony_MarkSunPixel, Colony_DrawLensFlare).
  - Still to port, on the screen:
    - the projectiles and effects (the battle's +0 effect list and the other kinds
      of the +0x1bc list); the wreck markers' draw (0x439cf0: the core keeps only
      their fades, not their places, sizes and textures);
    - the HUD (GrWar_RenderHUD: the effects' and projectiles' objects);
    - the battle's statistics (ShowGroundBattleStatistics: a cheat-only debug popup,
      g_Colony_CheatShowBattleStats), the network versus banner.
  - The core lacks the waypoint lists, the effects and projectiles
    (Colony_TickBattleEffects), the colony self-destruct, and GrWar_TrimObjectLists'
    colony list.

## Phase 6: outside the game

- [~] **The main menu** (view 15, MainMenuUI_ 14 K). ig2source
      `docs/main-menu.md`. Done: the scene, the rings and their menus, the idle zoom,
      the fly-off, the player's name panel, Load (into the options screen) and Exit,
      the scenario panel (the list, the descriptions, the high scores, the Skirmish
      settings), the Skirmish and .dsc scenario starts, the tutorial rings (the
      tutorial's map starts), the campaign screen (the race emblems, the race
      intros typed out, the difficulty rings) and the campaign's start
      (MainMenu_StartCampaign), the high score's name after a won scenario
      (HighScore_Add, the registry's scores). Left: the credits, the network rings,
      the race intro videos (Bink).
- [~] **New game setup** (start.c). ig2source `docs/game-setup.md`. The core's
      `session.cpp` / `galaxy.cpp` set the game up. Done: the Skirmish game from the
      scenario panel (Skirmish_StartGame); the .scn reader (`core/scenario.cpp`:
      Scenario_LoadFile) and the .dsc scenarios' start (Scenario_StartSinglePlayer,
      the description into the info log); the campaign's set-up (MainMenu_StartCampaign,
      InitializeCampaign); the tutorial maps (Tutorial_StartGame). Left: Story_Start
      (the scenarios' and the campaign's story scripts).
- [x] **Load and save screens** (save.c, Save* 102 K, Load* 16 K). The options
      screen's 24 slots: the port's save<N>.ig2save in the save folder (--save-dir, or
      by default the game's Saves folder) before the original's save<N>.sav; saving
      writes the port's format; loading starts the program again on the file (also
      from the main menu's Load ring). Not ported: writing the original's .sav format,
      the registry's slot data.
- [ ] **The videos** (Mpeg 20 K): the intro and story films. They need an MPEG-1
      decoder, either a port of the original's or a library. Decide which.
- [x] **The tutorial** (Tutorial_ 5 K, tutorial.c): `core/tutorial.cpp`. The maps
      start (Tutorial_StartGame), the script plays (Tutorial_StartScript "main", every
      tag of ParseTutorialScript), Tutorial_Update, the count events, the recorded
      mouse and keys, the text box (TutorialUI_DrawTextBox, TutorialUI_DrawText) and
      Tutorial_SignalEvent's release. Left: the speech (Speech_PlayFile,
      TutorialVoice_*), LOADSAVEGAME, QUIT, SEND MESSAGE, IRRITATEME, KURVAANYAD
      (ColonyUI_OpenInfoPanel), the recorder (TutorialRec_*), the music's ducking.
      The demo mode can't run: its demo.tut is in no archive.
- [ ] **The story's presentation:** the conversations, animations and timed events.
  - It depends on the core's story scripts. UpdateStoryState lists several "not
    ported" paths (the scripts, the virus check, the research queue).
- [x] **Winning and losing:** Game_Win and the player's defeat end the session
      (Net_ExitToMainScreen) and go to the main menu; a won .dsc scenario's time that
      makes the high scores asks for the name there. The win and lose videos (Bink)
      are not played. Checked on screen with IG2_INPUT's `win` action.

## Phase 7: sound

- [ ] **The sound and music layer** (Sound* 9 K, Music_, sound.c, speech.c) on SDL3
      audio. ig2source `docs/sound.md`.
- [ ] **What each screen plays:** click sounds (PlayClickSound), the notifications'
      spoken lines (SOUNDS\SCROLL_HUMAN/BRUTAL_<id>.WAV), music tracks and ducking,
      and the race start speech.

## Phase 8: network (optional)

- [ ] **The lobby** (view 14, MPLobby 9 K), **connect** (view 16, MPConnect 6 K), and
      SyncMultiplayerState for the time buttons.
- [ ] The core's network paths: Desync_HostBattleCheck, network ground battles, and
      network defeat.

Only if a network game is wanted at all.

## Core work the front end will run into

These are the core's own gaps that block screens. Each is ported in the core when its
screen needs it.

- Planet_ChangeOwner's virus cure (Planet_CureVirus, info tag 100): planets.cpp
  throws. Its front-end parts are in: the build panel shut, the colony's placement
  and lists, RefreshCurrentPlanetUI (2026-12-19).
- Story_Start 0x195 in Game_CheckVictory (the last rival): empires.cpp throws. It
  waits for the story engine. Game_Win is done.
- The story scripts (StoryScript_story_01/02 and others), StoryMsg_RemoveExpired,
  Story_TickTimers' earthquake end, and the story mission lookup tables.
- Ground units in ClearAllPlanetCombatStates, and UpdateGlobalCombatStatus' ground
  war winners.
- FireSpecialWeapon for a computer player.
- Planet_AddBuilding's Story_GetVar.

## Port-side differences to keep in mind

- **Windowed.** The original runs full screen at a fixed mode. The port's window can
  be resized: g_ScreenWidth/Height follow it every frame, and the cursor counts as
  centred while it is outside the window.
- **No registry.** The options are defaults (`ui/options.cpp`) until a settings file
  stands in for Options_LoadFromRegistry.
- **Debugging switches:** IG2_SHOT, IG2_INPUT (with `frame:win:<scenario>`, or
  `frame:win:-`, a Game_Win as if that scenario had started at tick 1, and
  `frame:msgmap:<number>`, the messages screen's map of that number), IG2_CHEAT, IG2_NOTIFY, IG2_VERBOSE and IG2_MINIMIZED (the window starts minimized; shots still render).

## Suggested milestones

1. **Phases 0 and 1.** Screens switch; cursor, tooltips and click masks work.
2. **Phase 2 and the screen list from Phase 3.** A game playable on the starmap.
3. **Colony, research, messages and info.** A game playable without cheats.
4. **The rest of Phase 4, and the battles.** A complete single-player game.
5. **Main menu, setup, load/save, sound, then videos and the tutorial.** The whole
   program.
