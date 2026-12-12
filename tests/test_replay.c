/* Drives recorder/replay.c on 32-bit Linux the way the recorder's hooks do, with
 * the game's globals mapped at their real addresses, and prints what the game
 * would see each tick. tests/test_ig2rec.py builds the script from a recording and
 * checks the output against it.
 *
 *   test_replay SCRIPT KIND SLOT SAVE_SIZE SAVE_HASH
 *
 * Per tick prints:  tick C: | pass runs F frames T ticks [| key MSG WPARAM LPARAM | pass runs ...] | forced view V planet P speed S paused A init I
 *                   anim N | in step ... | after ... | [switching: | pass runs ...] | queued LEN cmd HEX
 * "pass runs" is what MainGameLoop_Update would run after the replayer set its timers.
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

/* ---- the recorder's clock (ig2rec.c) ---- */

static uint32_t followed_ms;

void replay_clock_follow(uint32_t ms)
{
    followed_ms = ms;
}

static char held[512]; /* the pass clocks the replayer set, printed after the tick's line */
static int held_n;

uint32_t replay_clock_hold(uint32_t ms)
{
    held_n += sprintf(held + held_n, " %u", ms);
    return ms;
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

/* MainGameLoop_Update's two loops after the replayer set their timers: how many
   screen frames and ticks the pass would run. */
static char *pace(char *p, uint32_t frames_done, uint32_t tick)
{
    uint32_t now = 100000;
    int before = held_n;
    replay_on_main_loop_clock(now, frames_done, tick);
    if (held_n != before) /* the replayer set the clock to the recorded pass's */
        now = (uint32_t)strtoul(strrchr(held, ' ') + 1, 0, 10);
    int frames = 0, ticks = 0;
    for (int32_t d = (int32_t)(now - (uint32_t)I32(G_UI_CurrentRenderTick)); d > 10; d -= 10)
        frames++;
    for (int32_t d = (int32_t)(now - (uint32_t)I32(G_UI_LastRenderTick)); d > 50; d -= 50)
        ticks++;
    return p + sprintf(p, " | pass runs %d frames %d ticks", frames, ticks);
}

static char *show(char *p)
{
    return p + sprintf(p, "view %d planet %d speed %d paused %d init %d anim %d", I32(G_CurrentViewMode),
                       I32(G_CurrentPlanetID), I32(G_Game_SimulationSpeedMultiplier), U8(G_Game_Paused),
                       U8(G_Game_InitializationComplete), U8(G_UI_AnimInProgress));
}

/* The game's heap, for held arrays whose length changed */
void *__cdecl fake_new(uint32_t size) { return malloc(size); }
void __cdecl fake_free(void *p) { free(p); }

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
    /* and the C library's rand() state (G_CRT_Holdrand) */
    void *crt = mmap((void *)0x71c000, 0x1000, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (crt != (void *)0x71c000) {
        printf("cannot map the C library's globals\n");
        return 1;
    }
    /* and the planets' ground state, with one unit on planet 3 (8 members) */
    void *ground = mmap((void *)0x788000, 0x800000 - 0x788000, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (ground != (void *)0x788000) {
        printf("cannot map the planets' ground state\n");
        return 1;
    }
    {
        uint32_t planet = G_PlanetGround + 3 * PLANET_GROUND_STRIDE, unit = 0x7f9100;
        I32(planet + 0x180) = 1;
        U32(planet + 0x188) = 0x7f9000; /* active flags */
        U8(0x7f9000) = 1;
        U32(planet + 0x330) = 0x7f9010; /* unit pointers */
        U32(0x7f9010) = unit;
        U32(unit + 0x154) = 0x7f9400; /* member hit points */
        I32(unit + 0x190) = 8;
    }
    if (!replay_load(argv[1], note))
        return 1;

    /* The screen's own values: the replay must hand these back after every tick. */
    I32(G_CurrentViewMode) = 7;
    I32(G_CurrentPlanetID) = 99;
    I32(G_Game_SimulationSpeedMultiplier) = 2;
    I32(G_BattleSpeedMultiplier) = 7; /* the screen's own value, put back after every tick */
    U8(G_Game_Paused) = 1;
    U8(G_Multiplayer_GameActiveFlag) = 1;

    uint32_t seed = 12345;
    replay_on_init_random_table(&seed);
    printf("seed %u\n", seed);

    uint32_t tick = 40; /* ticks the recorder counted before the game start */
    replay_on_game_start((uint32_t)strtoul(argv[2], 0, 0), (uint32_t)strtoul(argv[3], 0, 0),
                         (uint32_t)strtoul(argv[4], 0, 0), (uint32_t)strtoul(argv[5], 0, 0), tick);
    for (int c = 1; c <= 8; c++) {
        /* Built up and printed whole, so notes from the hooks land on their own lines. */
        static char line[4096];
        char *p = line + sprintf(line, "tick %d:", c);
        p = pace(p, 1, tick); /* the pass reads the clock; one of the recording's 3 frames already ran */
        uint32_t m, wp, lp, m2, wp2, lp2;
        while (replay_take_input(0, &m, &wp, &lp)) { /* the message loop peeks, then takes it */
            if (!replay_take_input(1, &m2, &wp2, &lp2) || m2 != m || wp2 != wp || lp2 != lp)
                p += sprintf(p, " | peek and take differ");
            p += sprintf(p, " | key %x %x %x", m, wp, lp);
            if (replay_take_input(0, &m2, &wp2, &lp2)) { /* read in the same pass in the recording */
                p += sprintf(p, " | same pass");
                continue;
            }
            p = pace(p, 1, tick);
        }
        replay_on_frame_start(1, tick);
        replay_on_tick_start(tick);
        p += sprintf(p, " | forced ");
        p = show(p);
        p += sprintf(p, " battle %d rng3 %x rng4 %x rng12 %x", I32(G_BattleSpeedMultiplier),
                     U32(G_RandomTable + 12), U32(G_RandomTable + 16), U32(G_RandomTable + 48));
        if (c == 3)
            U8(G_Game_Paused) = 1; /* the simulation pauses the game itself (a story event) */
        tick++;
        replay_on_step(tick);
        { /* the game allocates a ground object in every step: the first gets the recorded bytes */
            static uint8_t obj[0x290];
            memset(obj, 0, sizeof obj);
            replay_new_object(NEW_OBJ_TANK, tick, obj, sizeof obj);
            if (obj[0] || obj[0x24c])
                p += sprintf(p, " | new object %02x %02x rand %x", obj[0], obj[0x24c], U32(G_CRT_Holdrand));
        }
        if (U32(0x7f9400)) { /* held member hit points put back */
            p += sprintf(p, " | held members %x %x", U32(0x7f9400), U32(0x7f9404));
            U32(0x7f9400) = 0;
        }
        { /* the game reads a guard post past its units: the recording's values, once */
            uint32_t x, y, ok;
            if (replay_stray_read(tick, STRAY_GUARD_POST, 0x01010101, &x, &y, &ok))
                p += sprintf(p, " | guard post read %x %x ok %u", x, y, ok);
        }
        I16(G_Multiplayer_DataLength) = 5; /* commands the screens queued */
        added_len = 0;
        replay_on_send_data(tick);
        int16_t queued = I16(G_Multiplayer_DataLength);
        p = show(p + sprintf(p, " | in step "));
        replay_on_step_done();
        p = show(p + sprintf(p, " | after "));
        p += sprintf(p, " battle %d", I32(G_BattleSpeedMultiplier));
        if (I32(G_RequestedViewMode) > 0) { /* a switch is waiting: the pass runs nothing */
            p += sprintf(p, " | switching:");
            p = pace(p, 0, tick);
        }
        p += sprintf(p, " | queued %d cmd ", queued);
        for (uint32_t i = 0; i < added_len; i++)
            p += sprintf(p, "%02x", added[i]);
        p = switch_screens(p);
        printf("%s\n", line);
        if (followed_ms)
            printf("clock %d: %u\n", c, followed_ms);
        followed_ms = 0;
        if (held_n)
            printf("pass clocks %d:%s\n", c, held);
        held_n = 0;
        held[0] = 0;
        if (c == 3)
            U8(G_Game_Paused) = 1;
    }
    return 0;
}
