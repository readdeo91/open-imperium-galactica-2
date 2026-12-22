/* Addresses in ig2nt.exe (Imperium Galactica 2, PE timestamp 0x3F563B54,
 * image base 0x400000, no relocations). Names follow the ig2source project
 * (names/names.csv); see its docs/network-and-saves.md for the lockstep model. */
#ifndef IG2REC_IG2_H
#define IG2REC_IG2_H

#define IG2_IMAGE_BASE 0x400000u
#define IG2_TIMESTAMP 0x3F563B54u

/* .data: VirtualAddress 0x294000, VirtualSize 0x593380 */
#define IG2_DATA_START 0x694000u

/* InitRandomTable's return address in InitializeGameSession (the new game's seed) */
#define IG2_CALLER_SESSION_SEED 0x4bfdefu

/* Draw buffers in .data that every screen frame refills: vertex arrays and the
   starmap's sprite point sets (0x4c bytes a point; colour and size animate). The
   recorder leaves them out of its screen writes, which would otherwise be ~97% of
   the data. Sorted, [lo, hi). */
#define IG2_DRAW_BUFFERS                                                                             \
    {0x8f6e90u, 0x90e590u},     /* g_UIPrim_TriVerts: 3000 vertices of 32 bytes */                   \
        {0xa2df78u, 0xa688f8u}, /* g_RenderVertexBuffer: 7500 vertices of 32 bytes */                \
        {0xad3f18u, 0xad4210u}, /* g_Starmap_Sprites7Points: 10 points */                            \
        {0xad5bf8u, 0xad67d8u}, /* g_Starmap_Sprites3Points: 40 points */                            \
        {0xad9258u, 0xaebb38u}, /* g_Starmap_Sprites2Points: 1000 points */                          \
        {0xaed508u, 0xaffde8u}, /* g_Starmap_Sprites6Points: 1000 points */                          \
        {0xb10518u, 0xb15e28u}, /* g_Starmap_Sprites10Points: 300 points */                          \
        {0xb18f10u, 0xb47540u}, /* g_Starmap_Sprites0Points: 2500 points */                          \
        {0xb58a88u, 0xb76588u}, /* g_Starmap_PlanetSpritePoints: 8 sets of 200 */                    \
        {0xb77ce8u, 0xb79c14u}, /* g_Starmap_Sprites9Points: 105 points */                           \
        {0xb79c18u, 0xb7bb44u}, /* g_Starmap_Sprites8Points: 105 points */
#define IG2_DATA_END 0xC27380u

/* Functions that are hooked */
#define FN_GetRandom 0x525170u                   /* (stream, lo, hi, __FILE__, __LINE__) */
#define FN_Random_Range 0x525110u                /* (stream, lo, hi), no log line */
#define FN_InitRandomTable 0x5250d0u             /* (seed): srand + fill g_RandomTable */
#define FN_Net_AdvanceStep 0x4e7f40u             /* end of every simulation tick */
#define FN_Multiplayer_ProcessGameData 0x4e6c30u /* thiscall (full-data obj; record*) */
#define FN_SingleStartGame 0x4e8d30u
#define FN_MultiStartGame 0x4e8af0u
#define FN_ProcessGameSaveLoad 0x529e3cu         /* (slot, name, mode): mode 1 = load, 2 = save */
#define FN_Multiplayer_SendData 0x4e60a0u        /* (step): sends the commands buffered for a step */
#define FN_Multiplayer_AddDataToBuffer 0x4e5ef0u /* thiscall (record; size, data), ret 8; not hooked */

/* Places inside MainGameLoop_Update (single instructions, both join points) */
#define FN_GrWar_SetCameraTarget 0x42d7c0u  /* thiscall (planet ground data; cell x, cell y, empire): a click lands the next waiting unit */
#define FN_UpdatePlanetViewPosition 0x42d950u /* thiscall (planet ground data; cell x, cell y, empire, all): a right-click lands the waiting troops */
#define SITE_TickStart 0x4c1441u  /* every 50 ms simulation tick, before it reads its gates */
#define SITE_FlipCall 0x470a2fu    /* Screen_Flip: push eax; mov ecx,[eax]; call [ecx+0x2c] (IDirectDrawSurface::Flip) */
#define SITE_ScreenFlipStart 0x470a26u /* Screen_Flip after D3D_EndScene: mov eax,[g_pPrimarySurface] */
#define G_pBackBufferSurface 0x8307b4u /* IDirectDrawSurface4 * */
/* Sound functions (entries; IG2REC_SOUND) */
#define FN_PlayMusicTrack 0x522220u
#define FN_PlaySoundEffect 0x55dea0u
#define FN_StopAllMusic 0x55e360u
#define FN_PlayWavFile 0x55e520u
#define FN_PlaySoundEffectFile 0x55e760u
#define FN_PlayClickSound 0x55f080u
#define FN_SoundEffect_Stop 0x55f840u
#define FN_MessageVoice_Stop 0x560960u
#define FN_MessageVoice_Play 0x560c50u
#define FN_StartSoundBufferPlayback 0x562500u
#define FN_PlayRaceSpeech 0x56c1e0u
#define FN_SoundFile_Play 0x56c820u
#define FN_Speech_PlayFile 0x56c8a0u
#define FN_SpaceBattle_EmitExplosionFlash 0x5721f0u
#define SITE_FrameStart 0x4c1281u /* every 10 ms screen frame */
#define SITE_StepDone 0x4c16c0u   /* right after the tick pass's Net_AdvanceStep returns */
#define SITE_FatalMessage 0x523096u /* Log_Write's fatal path: call [MessageBoxA] ("...Generate exception?") */
#define G_FatalMessageText 0xa9ac30u /* the message that box shows */
#define IAT_GetTickCount 0x67e19cu  /* the game's import slot for GetTickCount (all 48 uses go through it) */
#define IAT_GetMessageA 0x67e1f8u
#define IAT_PeekMessageA 0x67e1fcu
#define IAT_FindWindowA 0x67e214u  /* used once: start-up quits if a game window already exists */
#define FN_SyncMultiplayerState 0x4e5fd0u /* (short type, empire, size, data, ..., 0): queue a command */
#define IG2_CODE_START 0x401000u
#define IG2_CODE_END 0x67e000u

/* Inline generator steps: each is `mov eax, 0x343fd` with the old state in EDX,
   inside a function with an EBP frame. */
#define SITE_ResolveRevolt_S1 0x521988u   /* stream 1 */
#define SITE_ResolveRevolt_S8a 0x521a9du  /* stream 8 */
#define SITE_ResolveRevolt_S8b 0x521bd3u  /* stream 8 */
#define SITE_TryInfectVirus_S8a 0x52477du /* stream 8 */
#define SITE_TryInfectVirus_S8b 0x524889u /* stream 8 */
#define SITE_WeightedPick 0x5253aau       /* stream in ESI */
#define G_PseudoRandom_State2 0x98fd54u   /* Random_WeightedPick's running total */

/* Globals read at every tick */
#define G_RandomTable 0x993eacu /* u32[21] */
#define G_Net_Step 0xa08970u
#define G_Game_Clock 0x993a14u
#define G_CurrentViewMode 0x99c008u
#define G_Game_SimulationSpeedMultiplier 0x98ffc4u
#define G_BattleSpeedMultiplier 0x96e434u        /* int: ground battles and colony effects run this many times a tick */
#define G_Game_CurrentDay 0x993f08u
#define G_GameTotalMonths 0x993f0cu
#define G_Game_Paused 0x990cf9u                /* byte */
#define G_IsNetworkGame 0x99c582u              /* byte */
#define G_Net_SpaceBattleActive 0x99ec48u      /* int */
#define G_Net_GroundBattleActive 0x99ec70u     /* int */
#define G_Game_InitializationComplete 0x9903b4u /* byte */
#define G_UI_AnimInProgress 0x96e40cu          /* byte */
#define G_Multiplayer_GameActiveFlag 0x99c581u /* byte */
#define G_DebugMode 0x99c68du /* byte: init/config debugmode=; lets the console run commands */
#define G_Player_EmpireID 0x6d2c68u /* int */
#define FN_CompleteResearch 0x4faf80u /* (empire, item), cdecl: what finishing an invention does */
#define FN_Planet_ChangeOwner 0x521190u /* (planet, owner), cdecl */
#define FN_Planet_Colonize 0x5b9760u /* (planet, owner, race, built, full, rmin, rmax), cdecl */
#define G_MaxPlanets_Global 0x6d2cf4u /* int: highest planet id */
#define G_Empire_Race 0x96e438u /* byte per empire */
#define G_PlanetOwnerIDs 0x96f540u /* byte, planet record stride 0x188 */
#define G_PlanetXCoordinates 0x96f538u /* float, same stride; -300 for a removed planet */
#define FN_Console_ProcessCommand 0x4ba740u /* (char *line), cdecl */
#define FN_ProcessGameSaveLoad 0x529e3cu /* (slot, char *name, 2 = save), cdecl */
#define G_Net_SessionOpen 0x99c583u            /* byte */
#define G_CurrentPlanetID 0x982960u            /* int: planet shown by the colony screen */
#define G_RequestedViewMode 0x98fd50u          /* int: screen to switch to; the message loop does it */
#define G_Starmap_TargetPlanetID 0x96df64u     /* int: planet the switch makes current (if > 0) */
#define G_ViewSwitchPending 0x990a61u          /* byte: a switch is running its leave/enter handlers */
#define G_SetUpViewMode 0x96e328u              /* int: the screen that is actually built */
#define G_CurrentTickCount 0x99c550u           /* int: the main loop's GetTickCount reading */
#define G_UI_LastRenderTick 0x99c554u          /* int: clock time up to which ticks have run (50 ms steps) */
#define G_Window_Main_Handle 0x8307acu      /* HWND of the game window */
/* 1 while the game window is active (the window procedure's WM_ACTIVATE sets it; on
   activation it also makes the window topmost and clears the held keys and mouse
   buttons). The main loop calls Game_DrawFrame, where the screens handle input, only
   while it is 1. g_Window_IsActive in ig2source (was g_Network_IsEnabled). */
#define G_Window_Active 0x9961f4u
#define G_CRT_Holdrand 0x71c160u /* the C library's rand() state (srand(time(0)) at start-up) */
#define FN_MainWndProc 0x4becf0u /* stdcall (hwnd, message, wparam, lparam) */
#define FN_Game_DrawFrame 0x4b9f20u   /* draws the screen; the main loop calls it once a pass */
#define G_Difficulty 0x712668u  /* g_Difficulty: 1 easy .. 4 */
#define SITE_SessionDone 0x4c10fau  /* InitializeGameSession, after its last call (Empire_DailyUpdate) */
#define SITE_DrawFrameExit 0x4ba680u  /* Game_DrawFrame's only way out (its early return jumps here) */
/* Right after operator_new(0x290) returns a planet ground object (EAX), before the
   constructor: `mov esi,eax; add esp,4; cmp esi,ebx` at each. */
#define SITE_NewTank 0x40c345u   /* AddTankToPlanet */
#define SITE_NewTurret 0x40d0e1u /* AddTurretToPlanet */
#define SITE_NewMine 0x429292u   /* GrWar_PlaceMine */
#define SITE_NewLoaded 0x42e379u /* SaveGroundWarState, loading a save */
#define G_UI_CurrentRenderTick 0x99c558u       /* int: clock time up to which screen frames have run (10 ms steps) */
#define SITE_MainLoopClockRead 0x4c11aeu       /* MainGameLoop_Update: return address of its GetTickCount call */
#define G_Multiplayer_DataRecord 0xa089d0u     /* outgoing commands {+0 step, +4 short len, +6 sender, +8 data, +0xc capacity} */
#define G_Multiplayer_DataLength 0xa089d4u     /* short */

#define I32(addr) (*(volatile int32_t *)(uintptr_t)(addr))
#define U32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define U8(addr) (*(volatile uint8_t *)(uintptr_t)(addr))
#define I16(addr) (*(volatile int16_t *)(uintptr_t)(addr))

/* Heap objects (format 5, REC_HEAP). g_Fleets points at a malloc'd table of 101
   fleets of 0x80 bytes (InitGameVariables: malloc(0x3280)). Each planet has ground
   data in .data at G_PlanetGround + planet * 0x8ec: +0x180 object count, +0x188
   pointer to the objects' active flags (bytes), +0x330 pointer to the object pointers;
   each object (building, tank, unit group) is 0x290 bytes (operator new(0x290)). */
#define G_Fleets_Ptr 0x999b70u
#define FLEET_SLOTS 101u
#define FLEET_SIZE 0x80u
#define G_PlanetGround 0x788954u
#define PLANET_GROUND_STRIDE 0x8ecu
#define PLANET_GROUND_SLOTS 200u
#define G_ColonyGround_Records 0x76cac0u /* 0xc0 per planet: +0xb4 proximity grid, +0xb8 built */
#define FN_Colony_GetPreviewModel 0x43f940u     /* (): the mesh the selection preview shows */
#define FN_Colony_UpdatePreviewObject 0x44f670u /* (): makes the colony selection preview */
#define SITE_ColonyScene_UpdatePreview 0x44faa9u /* Colony_UpdateScene's call to it */
#define FN_FindResource 0x403700u               /* (mesh): the loaded resource holding it, or 0 */
#define G_Colony_SelectionKind 0x809ac0u        /* 0 the planet, 1 a ground group, 2 a building */
#define FN_ProcessSaveData 0x526f1bu     /* (mode): the save's blocks; 2 = write */
#define G_GameInfo_ActiveMax 0xa9d470u   /* 100 once a session is set up, 0 in the main menu */
#define G_Save_BufferOffset 0xa9d4c4u
#define G_Save_IsCompressed 0xa9d4e0u
#define G_Save_NetSnapshot 0xa9d4e4u
#define G_Save_BufferPtr 0xa9d4ecu
#define G_Save_BufferSize 0xa9d4f0u
#define SITE_GuardPostRead 0x43a9d5u /* GrWarAI_ReturnGroupToPost: mov eax,[ecx+eax*4]; the post's cell */
#define SITE_VectorNormalize 0x401c60u /* debug trace */
#define SITE_Matrix3x3Multiply 0x401750u /* debug trace */
#define SITE_TerrainFit 0x408e20u /* TransformCoordinate_ViewToGrid: sub esp,0xb4 (debug trace) */
#define SITE_SpaceBattleGlide 0x58a2c0u /* SpaceBattle_StepCameraGlide (debug notes) */
#define SITE_HeapAllocBlock 0x661873u /* the CRT's block allocator, called only by __nh_malloc (0x661847) */
#define SITE_HeapAllocReturn 0x661857u /* in __nh_malloc: test eax,eax after that call */
#define SITE_SpaceBattle_OrderMove 0x579870u /* thiscall (battle; 4 args), ret 0x10 */
#define SITE_SpaceBattle_OrderMoveBody 0x579875u /* after mov al,[g_SpaceBattle_EditorMode] */
#define SpaceBattle_ObjectsOffset 0xc20u /* battle +0xc20: the object list, null once cleared */
#define SITE_EnemyMembersRead 0x43a0d6u /* GrWar_FindEnemyInRange: cdq; idiv esi after the member loop */
#define G_Planet_Buildings 0x99e918u          /* u32 per planet: its building table (0x20 bytes each) */
#define G_Planet_BuildingSlotsAlloc 0x99e5f4u /* u32 per planet: highest slot index n (entries 0..n, n + 2 allocated) */
#define PLANET_OBJECT_SIZE 0x290u
#define SITE_MainLoopPass 0x4c1147u /* MainGameLoop_Update, after Socket_PollAll: a pass starts */
#define G_UI_HoverElement 0x990394u /* int: the UI element under the mouse */

#endif

