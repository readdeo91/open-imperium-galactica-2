/* Addresses in ig2nt.exe (Imperium Galactica 2, PE timestamp 0x3F563B54,
 * image base 0x400000, no relocations). Names follow the ig2source project
 * (names/names.csv); see its docs/network-and-saves.md for the lockstep model. */
#ifndef IG2REC_IG2_H
#define IG2REC_IG2_H

#define IG2_IMAGE_BASE 0x400000u
#define IG2_TIMESTAMP 0x3F563B54u

/* .data: VirtualAddress 0x294000, VirtualSize 0x593380 */
#define IG2_DATA_START 0x694000u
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
#define SITE_TickStart 0x4c1441u  /* every 50 ms simulation tick, before it reads its gates */
#define SITE_FrameStart 0x4c1281u /* every 10 ms screen frame */
#define SITE_StepDone 0x4c16c0u   /* right after the tick pass's Net_AdvanceStep returns */
#define SITE_FatalMessage 0x523096u /* Log_Write's fatal path: call [MessageBoxA] ("...Generate exception?") */
#define G_FatalMessageText 0xa9ac30u /* the message that box shows */
#define IAT_GetTickCount 0x67e19cu  /* the game's import slot for GetTickCount (all 48 uses go through it) */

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
#define G_Game_CurrentDay 0x993f08u
#define G_GameTotalMonths 0x993f0cu
#define G_Game_Paused 0x990cf9u                /* byte */
#define G_IsNetworkGame 0x99c582u              /* byte */
#define G_Net_SpaceBattleActive 0x99ec48u      /* int */
#define G_Net_GroundBattleActive 0x99ec70u     /* int */
#define G_Game_InitializationComplete 0x9903b4u /* byte */
#define G_UI_AnimInProgress 0x96e40cu          /* byte */
#define G_Multiplayer_GameActiveFlag 0x99c581u /* byte */
#define G_Net_SessionOpen 0x99c583u            /* byte */
#define G_CurrentPlanetID 0x982960u            /* int: planet shown by the colony screen */
#define G_RequestedViewMode 0x98fd50u          /* int: screen to switch to; the message loop does it */
#define G_Starmap_TargetPlanetID 0x96df64u     /* int: planet the switch makes current (if > 0) */
#define G_ViewSwitchPending 0x990a61u          /* byte: a switch is running its leave/enter handlers */
#define G_SetUpViewMode 0x96e328u              /* int: the screen that is actually built */
#define G_Multiplayer_DataRecord 0xa089d0u     /* outgoing commands {+0 step, +4 short len, +6 sender, +8 data, +0xc capacity} */
#define G_Multiplayer_DataLength 0xa089d4u     /* short */

#define I32(addr) (*(volatile int32_t *)(uintptr_t)(addr))
#define U32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define U8(addr) (*(volatile uint8_t *)(uintptr_t)(addr))
#define I16(addr) (*(volatile int16_t *)(uintptr_t)(addr))

#endif
