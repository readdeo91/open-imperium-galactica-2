/* Drives recorder/replay.c on 32-bit Linux the way the recorder's hooks do, with
 * the game's globals mapped at their real addresses, and prints what the game
 * would see each tick. tests/test_ig2rec.py builds the script from a recording and
 * checks the output against it.
 *
 *   test_replay SCRIPT KIND SLOT SAVE_SIZE SAVE_HASH
 *
 * Per tick prints:  tick C: forced view V planet P speed S paused A init I anim N | in step ... | after ... |
 *                   queued LEN cmd HEX
 * "forced" is what the simulation saw, "after" what the screens see afterwards.
 */
#include "ig2.h"
#include "record.h"
#include "replay.h"
#include "win32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

/* ---- the Win32 calls replay.c makes ---- */

HANDLE WINAPI CreateFileA(const char *name, uint32_t access, uint32_t share, void *security, uint32_t disposition,
                          uint32_t flags, HANDLE templ)
{
    (void)access, (void)share, (void)security, (void)disposition, (void)flags, (void)templ;
    FILE *f = fopen(name, "rb");
    return f ? (HANDLE)f : INVALID_HANDLE_VALUE;
}

int WINAPI ReadFile(HANDLE h, void *buf, uint32_t n, uint32_t *got, void *overlapped)
{
    (void)overlapped;
    *got = (uint32_t)fread(buf, 1, n, (FILE *)h);
    return 1;
}

int WINAPI CloseHandle(HANDLE h)
{
    return fclose((FILE *)h) == 0;
}

void *WINAPI VirtualAlloc(void *addr, uint32_t size, uint32_t type, uint32_t protect)
{
    (void)addr, (void)type, (void)protect;
    return calloc(1, size);
}

/* ---- Multiplayer_AddDataToBuffer stand-in ---- */

static uint8_t added[65536];
static uint32_t added_len;

__attribute__((thiscall)) void fake_add(void *record, uint32_t size, const void *data)
{
    if (record != (void *)(uintptr_t)G_Multiplayer_DataRecord)
        printf("wrong record %p\n", record);
    memcpy(added + added_len, data, size);
    added_len += size;
    I16(G_Multiplayer_DataLength) += (int16_t)size; /* the real one appends at +4 and counts it */
}

static void note(const char *text)
{
    printf("note: %s\n", text);
}

/* The game's message loop: carries out a requested screen switch between frames. */
static char *switch_screens(char *p)
{
    if (I32(G_RequestedViewMode) > 0) {
        p += sprintf(p, " | switch to view %d planet %d", I32(G_RequestedViewMode), I32(G_Starmap_TargetPlanetID));
        I32(G_CurrentViewMode) = I32(G_RequestedViewMode);
        if (I32(G_Starmap_TargetPlanetID) > 0)
            I32(G_CurrentPlanetID) = I32(G_Starmap_TargetPlanetID);
        I32(G_RequestedViewMode) = 0;
    }
    return p;
}

static char *show(char *p)
{
    return p + sprintf(p, "view %d planet %d speed %d paused %d init %d anim %d", I32(G_CurrentViewMode),
                       I32(G_CurrentPlanetID), I32(G_Game_SimulationSpeedMultiplier), U8(G_Game_Paused),
                       U8(G_Game_InitializationComplete), U8(G_UI_AnimInProgress));
}

int main(int argc, char **argv)
{
    if (argc != 6)
        return 2;
    /* The globals live between 0x96d000 and 0xa09000. */
    void *mem = mmap((void *)0x96d000, 0xa09000 - 0x96d000, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (mem != (void *)0x96d000) {
        printf("cannot map the game's globals\n");
        return 1;
    }
    if (!replay_load(argv[1], note))
        return 1;

    /* The screen's own values: the replay must hand these back after every tick. */
    I32(G_CurrentViewMode) = 7;
    I32(G_CurrentPlanetID) = 99;
    I32(G_Game_SimulationSpeedMultiplier) = 2;
    U8(G_Game_Paused) = 1;
    U8(G_Multiplayer_GameActiveFlag) = 1;

    uint32_t seed = 12345;
    replay_on_init_random_table(&seed);
    printf("seed %u\n", seed);

    uint32_t tick = 40; /* ticks the recorder counted before the game start */
    replay_on_game_start((uint32_t)strtoul(argv[2], 0, 0), (uint32_t)strtoul(argv[3], 0, 0),
                         (uint32_t)strtoul(argv[4], 0, 0), (uint32_t)strtoul(argv[5], 0, 0), tick);
    for (int c = 1; c <= 8; c++) {
        replay_on_frame_start();
        replay_on_tick_start(tick);
        /* Built up and printed whole, so notes from the hooks land on their own lines. */
        static char line[4096];
        char *p = line + sprintf(line, "tick %d: forced ", c);
        p = show(p);
        if (c == 3)
            U8(G_Game_Paused) = 1; /* the simulation pauses the game itself (a story event) */
        tick++;
        replay_on_step(tick);
        I16(G_Multiplayer_DataLength) = 5; /* commands the screens queued */
        added_len = 0;
        replay_on_send_data(tick);
        int16_t queued = I16(G_Multiplayer_DataLength);
        p = show(p + sprintf(p, " | in step "));
        replay_on_step_done();
        p = show(p + sprintf(p, " | after "));
        p += sprintf(p, " | queued %d cmd ", queued);
        for (uint32_t i = 0; i < added_len; i++)
            p += sprintf(p, "%02x", added[i]);
        p = switch_screens(p);
        printf("%s\n", line);
        if (c == 3)
            U8(G_Game_Paused) = 1;
    }
    return 0;
}
