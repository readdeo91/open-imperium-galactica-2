/* ig2rec: records what the original Imperium Galactica 2 does, tick by tick.
 *
 * Built as a stand-in binkw32.dll: every Bink export is forwarded to the real
 * DLL (renamed binkw32_real.dll in the working game folder), and DllMain hooks
 * the game before its first instruction runs. The hooks only read memory, except
 * when a replay script is given (see replay.h).
 *
 * Environment (Wine passes the Unix environment through):
 *   IG2REC_OUT             output file (default recordings\ig2rec-<date>-<time>.bin)
 *   IG2REC_SNAPSHOT_EVERY  ticks between raw .data snapshots (default 6000, 0 = only at game start)
 *   IG2REC_SNAPSHOT_OFFSET added to the tick before IG2REC_SNAPSHOT_EVERY applies: a replay
 *                          from a save takes its snapshots (and IG2REC_STATE's side effects)
 *                          on the recording's ticks (offset = the save's tick - 1)
 *   IG2REC_RNG             0 = do not log random draws
 *   IG2REC_DISABLE         1 = forward Bink only, record nothing
 *   IG2REPLAY              replay script to play back (tools/ig2rec.py script)
 *   IG2REPLAY_SPEED        with a replay: run the game's clock this many times faster (default 1)
 *   IG2REC_AUTOPLAY_INPUT  1 = with autoplay: keep mouse and keyboard input (default: dropped)
 *   IG2REC_FLIP_MS         with IG2REC_SPEED: real ms between screen updates (default 50)
 *   IG2REC_AUTOPLAY        1 = with `demomode`: the computer plays all 18 empires, no demo script
 *   IG2REC_WAR             1 = with autoplay: every pair of major empires starts at war, has
 *                          met, and knows every planet (for recordings with battles; autoplay_start)
 *   IG2REC_DIFFICULTY      1-4: the new game's difficulty, set when its session draws its seed
 *                          (before the set-up reads it; for checks of each difficulty's start)
 *   IG2REC_SPEED           without a replay: run the clock this many times faster (games nobody
 *                          plays, e.g. demomode); also lets several run at once
 *   IG2REC_SCREEN          0 = do not record what screens write between ticks
 *   IG2REC_STATE           1 = with each snapshot also the game's save blocks (REC_STATE)
 *                          and what a save leaves out (loss lists, proximity grids), so a
 *                          checker can start from any snapshot
 *   IG2REC_INPUT           0 = do not record window messages (the player's input)
 *   IG2REC_HEAP_EVERY      ticks between heap object hashes (default 10; 0 = off)
 *   IG2REC_STACK_FILL      bytes of unused stack zeroed at each tick and frame start
 *                          (default 0; debugging)
 *   IG2REC_COPY_FROM, _TO  raw heap object copies at every tick in this range (debugging)
 *   IG2REC_BATTLE_FROM, _TO  the space battle's record, objects, fighter wings and shots at
 *                          every tick in this range (HEAP_BATTLE*, debugging)
 *   IG2REC_BATTLE          0 = do not copy space battles by themselves (default 1: while a
 *                          space battle runs, its objects, wings and shots at every tick
 *                          start whose battle step is new, its record at its first step and
 *                          every 64th; HEAP_BATTLE*)
 *   IG2REC_BATTLE_MB       what IG2REC_BATTLE may write in all (default 2048)
 *   IG2REC_SHOTS           0 = no pictures of the screen (default 1: one when a screen has
 *                          settled after a switch and one after a click or key, REC_SHOT)
 *   IG2REC_SHOT_DELAY      flips to wait before a picture (default 10)
 *   IG2REC_SHOT_INPUT      0 = no pictures after clicks and keys
 *   IG2REC_SHOT_EVERY_MS   also a picture this often (default 0: never)
 *   IG2REC_SHOT_MB         what pictures may take in all (default 2048)
 *   IG2REC_SOUND           0 = do not record calls of the sound functions (REC_SOUND)
 *   IG2REC_STACK_TICK, IG2REC_STACK_CALLER  note the call stack of GetRandom calls from
 *                          that caller (decimal address) in that tick (debugging)
 */
#include "hook.h"
#include "ig2.h"
#include "record.h"
#include "profile.h"
#include "replay.h"
#include "win32.h"

#define PAGE_SIZE 4096u
#define DATA_LEN (IG2_DATA_END - IG2_DATA_START)
#define PAGE_COUNT ((DATA_LEN + PAGE_SIZE - 1) / PAGE_SIZE)
#define FLUSH_EVERY_TICKS 200u

static CRITICAL_SECTION g_lock;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static RecWriter g_w;
static uint8_t g_buf[1u << 20];
static uint32_t g_page_hash[PAGE_COUNT];
static RecPage g_changed[PAGE_COUNT];
static uint32_t g_tick;
static uint32_t g_snapshot_every = 6000;
static uint32_t g_snapshot_offset; /* IG2REC_SNAPSHOT_OFFSET */
static uint32_t g_copy_from, g_copy_to; /* IG2REC_COPY_FROM, IG2REC_COPY_TO */
static uint32_t g_battle_from, g_battle_to; /* IG2REC_BATTLE_FROM, IG2REC_BATTLE_TO */
static int g_battle_auto = 1;                 /* IG2REC_BATTLE */
static uint64_t g_battle_budget;              /* IG2REC_BATTLE_MB, in bytes */
static uint64_t g_battle_written;
static uint32_t g_battle_last, g_battle_last_step; /* the battle and step copied last */
static int g_snapshot_pending = 1;
static int g_log_rng = 1;
static int g_first_tick = 1;
static uint16_t g_phase = PHASE_OTHER;
static uint32_t g_frames; /* screen frames since the last tick start */
static void check_screen_state(void);
static uint32_t g_heap_every = 10, g_heap_valid; /* format 5 heap hashing, see write_heap */
static int g_held_valid; /* write_held: 0 = write all ground state at the next tick */
static uint32_t g_pass_frames, g_pass_ticks; /* in the current main-loop pass */
static uint32_t g_vclock; /* the game clock during a replay (virtual_clock) */
static int g_vclock_on;
static uint8_t g_file_chunk[65536];
static int g_log_screen = 1, g_log_input = 1;
static uint32_t *g_shadow;   /* .data as the last tick's step left it */
static int g_shadow_valid;
static uint8_t g_runs[1u << 16]; /* one REC_SCREEN_WRITES record's runs */

/* The game's clock; replays can run it faster (see speed_up_clock). */
static uint32_t g_speed = 1, g_clock_base;
static uint32_t g_clock_last; /* the latest time fast_tick_count handed out */
static uint32_t g_clock_start; /* what fast_tick_count starts from */

/* Real milliseconds since speed_up_clock, from QueryPerformanceCounter. Not from
   GetTickCount: under Wine 11 its shared tick count froze for 20-50 s at a time
   during fast replays, and a reading taken before a freeze could come back after
   newer ones (the clock went back by up to 26 s). Either way the main loop sat
   waiting for its clock. */
static uint64_t g_qpc_base;
static uint32_t g_qpc_per_ms; /* 0: fall back to GetTickCount */

static uint32_t real_elapsed_ms(void)
{
    if (!g_qpc_per_ms)
        return GetTickCount() - g_clock_base;
    uint64_t now;
    QueryPerformanceCounter(&now);
    uint64_t d = now - g_qpc_base;
    uint32_t hi = (uint32_t)(d >> 32), lo = (uint32_t)d, q, rem;
    hi %= g_qpc_per_ms; /* the quotient's high word is dropped: ms wrap at 2^32 like GetTickCount */
    __asm__("divl %4" : "=a"(q), "=d"(rem) : "a"(lo), "d"(hi), "rm"(g_qpc_per_ms));
    (void)rem;
    return q;
}

/* The game's clock in a replay: real time since speed_up_clock times g_speed,
   never going back. Any thread may call it (the game's GetTickCount import).
   When MainGameLoop_Update reads it, the replayer also sets the loop's timers
   (replay_on_main_loop_clock), so the pass runs the recorded number of screen
   frames and then one tick, and nothing while a screen switch is under way. */

static void flush_to_disk(void);

/* While a replay runs, the game's clock does not follow real time: it is 10 ms a
   screen frame the replay ran (see virtual_clock for reads between frames). The recorder's own records read it without moving it
   (game_ms). Screen code decides
   things from clock differences (the colony build button takes a press released
   within 301 ms as a click), and real time made two replays of the same script
   diverge at different ticks (93,977 and 93,987 of slot 2). The pacing in
   replay_on_main_loop_clock works with any clock value. */
static uint32_t g_total_frames, g_main_thread, g_vclock_base, g_gap_reads;

static uint32_t virtual_clock(uint32_t real, uint32_t caller)
{
    if (!g_vclock_on) {
        g_vclock_on = 1;
        g_vclock = real;
        g_vclock_base = real - 10 * g_total_frames;
    }
    if (g_main_thread && GetCurrentThreadId() == g_main_thread) {
        uint32_t f = g_vclock_base + 10 * g_total_frames;
        /* Reads move it only 1 ms per 1,000 in a row without a frame, which ends a
           busy wait on the clock: any read that moved it changed what the screens
           timed (the space battle's camera glide and exit), and how many reads ran
           depended on when Wine's own messages and timers came (slot 2's battle
           exits moved by up to two ticks between runs). The main loop's own read,
           once a pass, does not count. */
        if ((int32_t)(f - g_vclock) > 0)
            g_vclock = f;
        else if (caller != SITE_MainLoopClockRead && ++g_gap_reads % 1000 == 0)
            g_vclock++;
    }
    return g_vclock;
}

static void note_now(const char *text);

/* The replayer at each tick start (script version 15): the recording's clock then.
   Frames go on adding 10 ms from here. */
void replay_clock_follow(uint32_t ms)
{
    static int told;
    if (!g_vclock_on) {
        g_vclock_on = 1;
        g_vclock = ms;
    }
    if (!told && (int32_t)(g_vclock - ms) > 1000) {
        told = 1;
        note_now("replay: the clock is already past the recording's; it waits for it");
    }
    g_vclock_base = ms - 10 * g_total_frames;
    if ((int32_t)(ms - g_vclock) > 0)
        g_vclock = ms;
}

/* The replayer at a recorded pass (version 15): the clock stays at ms through the
   pass's frames, its tick and its drawing, as the original's barely moved within a
   pass. If the recorded passes stop (a replay's own screen switch), frames move it
   again after 64 of them. */
uint32_t replay_clock_hold(uint32_t ms)
{
    if (!g_vclock_on) {
        g_vclock_on = 1;
        g_vclock = ms;
    }
    if ((int32_t)(ms - g_vclock) > 0)
        g_vclock = ms;
    g_vclock_base = g_vclock - 10 * g_total_frames - 10 * 64;
    return g_vclock;
}

/* Autoplay (IG2REC_AUTOPLAY, see autoplay_start): nobody plays, so like a replay the
   window is held active (the game runs its screens and ticks at full pace only while
   its window is active, and in a headless compositor nothing gives it the focus) and
   input messages are dropped, unless IG2REC_AUTOPLAY_INPUT=1: then someone is watching,
   and the window, focus and input behave as in a normal game (the recording holds the
   input like any player's). */
static int g_autoplay_drop_input;

static uint32_t WINAPI fast_tick_count(void)
{
    uint32_t t = g_clock_start + real_elapsed_ms() * g_speed;
    uint32_t last = __atomic_load_n(&g_clock_last, __ATOMIC_RELAXED);
    while ((int32_t)(t - last) > 0) {
        if (__atomic_compare_exchange_n(&g_clock_last, &last, t, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            last = t;
            break;
        }
    }
    if (replay_running())
        last = virtual_clock(last, (uint32_t)(uintptr_t)__builtin_return_address(0));
    if ((uint32_t)(uintptr_t)__builtin_return_address(0) == SITE_MainLoopClockRead) {
        replay_on_main_loop_clock(last, g_frames, g_tick);
        if (g_vclock_on && replay_running())
            last = g_vclock; /* the replayer may have set it to the recording's pass */
        if (replay_running() || g_autoplay_drop_input)
            U8(G_Window_Active) = 1; /* see on_main_wnd_proc */
        if (replay_gave_up()) {
            flush_to_disk(); /* the replayer's note says why */
            ExitProcess(3);
        }
    }
    return last;
}

/* The game clock's time for the recorder's own records. During a replay it reads the
   virtual clock without moving it: logging a stray message (Wine makes up mouse
   moves at screen switches) advanced it by 1 ms, a different amount in each run. */
static uint32_t game_ms(void)
{
    if (g_vclock_on)
        return g_vclock;
    return g_speed > 1 ? fast_tick_count() : GetTickCount();
}

/* ---- small helpers (no C runtime) ---- */

void *memset(void *dst, int c, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n--)
        *d++ = (uint8_t)c;
    return dst;
}

void *memcpy(void *dst, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

static uint32_t str_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

static char *put_str(char *p, const char *s)
{
    while (*s)
        *p++ = *s++;
    return p;
}

static char *put_dec(char *p, uint32_t v, int width)
{
    char tmp[10];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n < width)
        tmp[n++] = '0';
    while (n)
        *p++ = tmp[--n];
    return p;
}

static char *put_hex(char *p, uint32_t v)
{
    for (int i = 7; i >= 0; i--)
        *p++ = "0123456789abcdef"[(v >> (i * 4)) & 15];
    return p;
}

static int env_int(const char *name, int fallback)
{
    char buf[16];
    uint32_t n = GetEnvironmentVariableA(name, buf, sizeof buf);
    if (n == 0 || n >= sizeof buf)
        return fallback;
    int v = 0;
    for (uint32_t i = 0; i < n && buf[i] >= '0' && buf[i] <= '9'; i++)
        v = v * 10 + (buf[i] - '0');
    return v;
}

/* ---- output ---- */

/* The output stops growing at IG2REC_MAX_MB (default 8192): an hour and a half of
   play takes under 1 GB, and a game stuck without ticks (a replay that stalled while
   the screens went on drawing) wrote 60 GB. */
static uint64_t g_bytes_written, g_max_bytes = 8192ull << 20;
static int g_output_full;

static void file_sink(void *ctx, const void *data, uint32_t len)
{
    uint32_t written;
    (void)ctx;
    if (g_file == INVALID_HANDLE_VALUE || g_output_full)
        return;
    if (g_bytes_written + len > g_max_bytes) {
        static const char text[] = "recorder: the output reached IG2REC_MAX_MB; nothing more is recorded";
        uint8_t head[8] = {REC_NOTE, 0, 0, 0, sizeof text - 1, 0, 0, 0};
        g_output_full = 1;
        WriteFile(g_file, head, sizeof head, &written, 0);
        WriteFile(g_file, text, sizeof text - 1, &written, 0);
        if (replay_running()) { /* a replay that long is stuck: end it */
            FlushFileBuffers(g_file);
            ExitProcess(4);
        }
        return;
    }
    WriteFile(g_file, data, len, &written, 0);
    g_bytes_written += len;
}

static void flush_to_disk(void)
{
    rec_flush(&g_w);
    if (g_file != INVALID_HANDLE_VALUE)
        FlushFileBuffers(g_file);
}

static void note(const char *text)
{
    rec_write(&g_w, REC_NOTE, text, str_len(text), 0, 0);
}

/* Replayer notes reach the disk at once: a replay that stalls is killed from
   outside, and its last note says why. */
static void note_now(const char *text)
{
    note(text);
    flush_to_disk();
}

/* Copies of the saves written during the recording go to a folder beside it:
   recordings\NAME.bin -> recordings\NAME-saves\ (made on the first save). */
static char g_save_dir[280];

static void set_save_dir(const char *rec_path)
{
    uint32_t len = str_len(rec_path), dot = len;
    for (uint32_t i = len; i > 0; i--) {
        if (rec_path[i - 1] == '.') {
            dot = i - 1;
            break;
        }
        if (rec_path[i - 1] == '\\' || rec_path[i - 1] == '/')
            break;
    }
    if (dot + 8 >= sizeof g_save_dir)
        return;
    char *q = g_save_dir;
    for (uint32_t i = 0; i < dot; i++)
        *q++ = rec_path[i];
    *put_str(q, "-saves") = 0;
}

static void open_output(void)
{
    char path[260];
    uint32_t n = GetEnvironmentVariableA("IG2REC_OUT", path, sizeof path);
    if (n == 0 || n >= sizeof path) {
        SYSTEMTIME t;
        char *p = path;
        GetLocalTime(&t);
        CreateDirectoryA("recordings", 0);
        p = put_str(p, "recordings\\ig2rec-");
        p = put_dec(p, t.year, 4);
        p = put_dec(p, t.month, 2);
        p = put_dec(p, t.day, 2);
        *p++ = '-';
        p = put_dec(p, t.hour, 2);
        p = put_dec(p, t.minute, 2);
        p = put_dec(p, t.second, 2);
        p = put_str(p, ".bin");
        *p = 0;
    }
    /* Never overwrite: after a crash the game restarts itself with the same
       environment, and the crashed run's recording must survive. Taken names get
       -2 ... -99 before the extension. */
    g_file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    if (g_file == INVALID_HANDLE_VALUE) {
        char alt[280];
        uint32_t len = str_len(path), dot = len;
        for (uint32_t i = len; i > 0; i--) {
            if (path[i - 1] == '.') {
                dot = i - 1;
                break;
            }
            if (path[i - 1] == '\\' || path[i - 1] == '/')
                break;
        }
        for (uint32_t k = 2; k < 100 && g_file == INVALID_HANDLE_VALUE; k++) {
            char *q = alt;
            for (uint32_t i = 0; i < dot; i++)
                *q++ = path[i];
            *q++ = '-';
            q = put_dec(q, k, k < 10 ? 1 : 2);
            for (uint32_t i = dot; i < len; i++)
                *q++ = path[i];
            *q = 0;
            g_file = CreateFileA(alt, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
            if (g_file != INVALID_HANDLE_VALUE)
                set_save_dir(alt);
        }
    } else {
        set_save_dir(path);
    }
}

/* ---- state capture ---- */

static void write_snapshot(void)
{
    RecSnapshotHead h = {g_tick, IG2_DATA_START, DATA_LEN};
    rec_write(&g_w, REC_SNAPSHOT, &h, sizeof h, (const void *)(uintptr_t)IG2_DATA_START, DATA_LEN);
}

static void write_tick(void)
{
    RecTickHead h;
    const uint32_t *data = (const uint32_t *)(uintptr_t)IG2_DATA_START;
    uint32_t n = 0;

    h.tick = g_tick;
    h.net_step = I32(G_Net_Step);
    h.game_clock = I32(G_Game_Clock);
    h.view_mode = I32(G_CurrentViewMode);
    h.speed = I32(G_Game_SimulationSpeedMultiplier);
    h.game_day = I32(G_Game_CurrentDay);
    h.sim_ticks = I32(G_GameTotalMonths);
    h.paused = U8(G_Game_Paused);
    h.network = U8(G_IsNetworkGame);
    h.space_battle = I32(G_Net_SpaceBattleActive) != 0;
    h.ground_battle = I32(G_Net_GroundBattleActive) != 0;
    h.init_complete = U8(G_Game_InitializationComplete);
    h.anim = U8(G_UI_AnimInProgress);
    h.game_active = U8(G_Multiplayer_GameActiveFlag);
    h.session_open = U8(G_Net_SessionOpen);
    for (int i = 0; i < REC_RNG_STREAMS; i++)
        h.rng[i] = U32(G_RandomTable + 4u * i);

    for (uint32_t page = 0; page < PAGE_COUNT; page++) {
        uint32_t words = PAGE_SIZE / 4;
        if (page == PAGE_COUNT - 1 && (DATA_LEN % PAGE_SIZE) != 0)
            words = (DATA_LEN % PAGE_SIZE) / 4;
        uint32_t hash = rec_hash_words(data + page * (PAGE_SIZE / 4), words);
        if (g_first_tick || hash != g_page_hash[page]) {
            g_page_hash[page] = hash;
            g_changed[n].page = page;
            g_changed[n].hash = hash;
            n++;
        }
    }
    g_first_tick = 0;
    h.data_hash = rec_hash_words(g_page_hash, PAGE_COUNT);
    h.n_changed = n;
    rec_write(&g_w, REC_TICK, &h, sizeof h, g_changed, n * (uint32_t)sizeof(RecPage));
}

/* ---- screen writes ----
   After each tick's step the recorder copies .data; at the next tick start it
   records every byte that differs: what screen frames, input handling and drawing
   wrote in between (in single player some player actions write game state there
   directly, besides queueing a command). Runs are word-aligned; gaps of one
   unchanged word are merged into the run. The draw buffers in IG2_DRAW_BUFFERS are
   left out. */
static const uint32_t g_draw_buffers[][2] = {IG2_DRAW_BUFFERS};
#define N_DRAW_BUFFERS (sizeof g_draw_buffers / sizeof g_draw_buffers[0])

static void take_shadow(void)
{
    if (!g_shadow)
        return;
    const uint32_t *d = (const uint32_t *)(uintptr_t)IG2_DATA_START;
    for (uint32_t i = 0; i < DATA_LEN / 4; i++)
        g_shadow[i] = d[i];
    g_shadow_valid = 1;
}

static void write_screen_writes(void)
{
    if (!g_shadow || !g_shadow_valid)
        return;
    const uint32_t *d = (const uint32_t *)(uintptr_t)IG2_DATA_START;
    const uint32_t n = DATA_LEN / 4;
    RecScreenWritesHead h = {g_tick, 0};
    uint32_t used = 0, skip = 0;
    for (uint32_t i = 0; i < n;) {
        /* words up to limit can be compared; skip past draw buffers */
        uint32_t limit = n;
        while (skip < N_DRAW_BUFFERS && i >= (g_draw_buffers[skip][1] - IG2_DATA_START) / 4)
            skip++;
        if (skip < N_DRAW_BUFFERS) {
            uint32_t lo = (g_draw_buffers[skip][0] - IG2_DATA_START) / 4;
            if (i >= lo) {
                i = (g_draw_buffers[skip][1] - IG2_DATA_START) / 4;
                continue;
            }
            limit = lo;
        }
        if (d[i] == g_shadow[i]) {
            i++;
            continue;
        }
        uint32_t j = i + 1;
        while (j < limit && j - i < 0x3fff &&
               (d[j] != g_shadow[j] || (j + 1 < limit && d[j + 1] != g_shadow[j + 1])))
            j++;
        uint32_t bytes = (j - i) * 4;
        if (used + sizeof(RecScreenRun) + bytes > sizeof g_runs) {
            rec_write(&g_w, REC_SCREEN_WRITES, &h, sizeof h, g_runs, used);
            h.n_runs = 0;
            used = 0;
        }
        RecScreenRun run = {i * 4, (uint16_t)bytes};
        memcpy(g_runs + used, &run, sizeof run);
        used += sizeof run;
        for (uint32_t k = i; k < j; k++) {
            g_shadow[k] = d[k];
            memcpy(g_runs + used, &d[k], 4);
            used += 4;
        }
        h.n_runs++;
        i = j;
    }
    if (h.n_runs)
        rec_write(&g_w, REC_SCREEN_WRITES, &h, sizeof h, g_runs, used);
}

/* ---- input ----
   All of the player's input reaches the game as window messages; the game's import
   slots for GetMessageA and PeekMessageA point here instead. */
typedef int(WINAPI *GetMessageFn)(void *msg, HANDLE hwnd, uint32_t first, uint32_t last);
typedef int(WINAPI *PeekMessageFn)(void *msg, HANDLE hwnd, uint32_t first, uint32_t last, uint32_t remove);
static GetMessageFn g_real_get_message;
static PeekMessageFn g_real_peek_message;

static uint32_t g_pass_inputs; /* messages taken since the last pass started */

static void shot_after_input(void);

static void log_input(const uint32_t *m)
{
    RecInput e = {g_tick, g_frames, game_ms(), m[0], m[1], m[2], m[3], m[4], (int32_t)m[5], (int32_t)m[6],
                  I32(G_CurrentViewMode), I32(G_UI_HoverElement), I32(G_RequestedViewMode),
                  U8(G_ViewSwitchPending), U8(G_UI_AnimInProgress), U8(G_Window_Active), 0};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_INPUT, &e, sizeof e, 0, 0);
    if (m[1] == 0x101 || m[1] == 0x202 || m[1] == 0x205) /* WM_KEYUP, WM_LBUTTONUP, WM_RBUTTONUP */
        shot_after_input();
    if (g_pass_inputs < 255)
        g_pass_inputs++;
    LeaveCriticalSection(&g_lock);
}

/* While a replay runs, the player's own mouse and keyboard must not reach the game:
   clicks cannot send commands (the replayer drops those) but they can still scroll
   the map, open screens or pick things on them. The game reads input only from
   window messages, so they are turned into WM_NULL. */
static void drop_player_input(uint32_t *m)
{
    uint32_t id = m[1];
    if ((replay_running() || g_autoplay_drop_input) && ((id >= 0x100 && id <= 0x109) || (id >= 0x200 && id <= 0x20e)))
        m[1] = 0; /* WM_KEYDOWN..WM_UNICHAR, WM_MOUSEMOVE..WM_MOUSEHWHEEL -> WM_NULL */
}

/* A recorded input message the replay hands to the game now (replay_take_input), for a call
   that asks for any message of the game window. */
static int recorded_input(uint32_t *m, HANDLE hwnd, uint32_t first, uint32_t last, int remove)
{
    if ((hwnd && (uint32_t)(uintptr_t)hwnd != U32(G_Window_Main_Handle)) || first || last)
        return 0;
    if (!replay_take_input(remove, &m[1], &m[2], &m[3]))
        return 0;
    m[0] = U32(G_Window_Main_Handle);
    m[4] = m[5] = m[6] = 0; /* time, point */
    if (remove && g_log_input)
        log_input(m);
    return 1;
}

/* 1 for the player's own mouse or keyboard message while a replay runs. Such a
   message is taken off the queue and the game never sees it (not even as WM_NULL):
   an extra message made an extra pass of the main loop, and during a screen switch
   every pass runs a frame (2026-12-12: a replay ran 4 frames before a tick where
   its recording ran 3, and landing troops fell one frame further). */
static int player_input_in_replay(const uint32_t *m)
{
    uint32_t id = m[1];
    return (replay_running() || g_autoplay_drop_input) && ((id >= 0x100 && id <= 0x109) || (id >= 0x200 && id <= 0x20e));
}

static int WINAPI my_get_message(void *msg, HANDLE hwnd, uint32_t first, uint32_t last)
{
    for (;;) {
        if (recorded_input((uint32_t *)msg, hwnd, first, last, 1))
            return 1;
        int r = g_real_get_message(msg, hwnd, first, last);
        if (r != -1 && player_input_in_replay((const uint32_t *)msg))
            continue;
        if (r != -1 && g_log_input)
            log_input((const uint32_t *)msg);
        if (r != -1)
            drop_player_input((uint32_t *)msg);
        return r;
    }
}

/* During a fast replay: let PeekMessageA through only every g_peek_every_ms of real
   time, otherwise report an empty queue. The main loop checks the queue on every
   pass, and under Wine each check is a round trip to wineserver: that was 75% of
   a replay's time. */
static uint32_t g_peek_every_ms, g_last_peek;

static int WINAPI my_peek_message(void *msg, HANDLE hwnd, uint32_t first, uint32_t last, uint32_t remove)
{
    if (recorded_input((uint32_t *)msg, hwnd, first, last, remove & 1))
        return 1;
    if (g_peek_every_ms && !replay_needs_messages()) {
        uint32_t now = real_elapsed_ms();
        if (now - g_last_peek < g_peek_every_ms)
            return 0;
        g_last_peek = now;
    }
    int r;
    for (;;) {
        r = g_real_peek_message(msg, hwnd, first, last, remove);
        if (!r || !player_input_in_replay((const uint32_t *)msg))
            break;
        if (!(remove & 1)) { /* only looked at: take it off the queue */
            uint32_t id = ((const uint32_t *)msg)[1];
            g_real_peek_message(msg, hwnd, id, id, remove | 1);
        }
    }
    if (r && (remove & 1) && g_log_input) /* PM_REMOVE */
        log_input((const uint32_t *)msg);
    if (r)
        drop_player_input((uint32_t *)msg);
    return r;
}

/* Points an import slot of ig2nt.exe at fn; returns the old target, or 0 if the slot
   does not hold a resolved import (an address outside the exe). */
static uint32_t patch_import(uint32_t slot_addr, const void *fn)
{
    uint32_t *slot = (uint32_t *)(uintptr_t)slot_addr, old_prot, target = *slot;
    if (target >= 0x400000u && target < IG2_DATA_END)
        return 0;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old_prot))
        return 0;
    *slot = (uint32_t)(uintptr_t)fn;
    VirtualProtect(slot, 4, old_prot, &old_prot);
    return target;
}

/* The game's start-up quits quietly when FindWindowA finds another game window. A
   replay finds none, so several replays can run at once in one Wine prefix. */
static HANDLE WINAPI my_find_window(const char *cls, const char *title)
{
    (void)cls;
    (void)title;
    return 0;
}

/* ---- hook callbacks (run on the game's thread, before the hooked function) ---- */

static uint32_t rng_state(int32_t stream)
{
    uint32_t addr = G_RandomTable + 4u * (uint32_t)stream;
    if (addr < IG2_DATA_START || addr + 4 > IG2_DATA_END)
        return 0;
    return U32(addr);
}

/* IG2REC_STACK_TICK, IG2REC_STACK_CALLER (decimal): a note with the call stack of
   every GetRandom made from that caller in that tick, to see which path made a draw. */
static uint32_t g_stack_tick, g_stack_caller;
static char *put_stack(char *p, uint32_t esp);

static void __cdecl on_get_random(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    if (g_stack_tick && g_tick == g_stack_tick && s[0] == g_stack_caller) {
        static char m[700];
        char *p = put_str(m, "draw stack: caller ");
        p = put_hex(p, s[0]);
        p = put_str(p, " in tick ");
        p = put_dec(p, g_tick, 1);
        p = put_str(p, "; stack:");
        p = put_stack(p, (uint32_t)(uintptr_t)(s + 1));
        *p = 0;
        EnterCriticalSection(&g_lock);
        note(m);
        LeaveCriticalSection(&g_lock);
    }
    if (!g_log_rng)
        return;
    RecRng e = {RNG_GET_RANDOM, (uint8_t)s[1], g_phase, (int32_t)s[2], (int32_t)s[3],
                rng_state((int32_t)s[1]), s[0], s[4], (int32_t)s[5]};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_RNG, &e, sizeof e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_random_range(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    if (!g_log_rng)
        return;
    RecRng e = {RNG_RANDOM_RANGE, (uint8_t)s[1], g_phase, (int32_t)s[2], (int32_t)s[3],
                rng_state((int32_t)s[1]), s[0], 0, 0};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_RNG, &e, sizeof e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

/* At an inline step: EDX = old state, EBP = frame of the containing function. */
static void inline_step(HookRegs *r, uint8_t kind, uint32_t stream, uint32_t site, int32_t lo, int32_t hi)
{
    if (!g_log_rng)
        return;
    RecRng e = {kind, (uint8_t)stream, g_phase, lo, hi, r->edx, *(const uint32_t *)(uintptr_t)(r->ebp + 4), site, 0};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_RNG, &e, sizeof e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_revolt_s1(HookRegs *r) { inline_step(r, RNG_INLINE, 1, SITE_ResolveRevolt_S1, 0, 0); }
static void __cdecl on_revolt_s8a(HookRegs *r) { inline_step(r, RNG_INLINE, 8, SITE_ResolveRevolt_S8a, 0, 0); }
static void __cdecl on_revolt_s8b(HookRegs *r) { inline_step(r, RNG_INLINE, 8, SITE_ResolveRevolt_S8b, 0, 0); }
static void __cdecl on_virus_s8a(HookRegs *r) { inline_step(r, RNG_INLINE, 8, SITE_TryInfectVirus_S8a, 0, 0); }
static void __cdecl on_virus_s8b(HookRegs *r) { inline_step(r, RNG_INLINE, 8, SITE_TryInfectVirus_S8b, 0, 0); }

static void __cdecl on_weighted_pick(HookRegs *r)
{
    /* Random_WeightedPick(stream, weight): weight at [EBP+0xc], stream in ESI */
    inline_step(r, RNG_WEIGHTED_PICK, r->esi, SITE_WeightedPick, *(const int32_t *)(uintptr_t)(r->ebp + 0xc),
                I32(G_PseudoRandom_State2));
}

static void write_snapshot(void);

static void __cdecl on_init_random_table(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    replay_on_init_random_table(&s[1]); /* may change the argument */
    RecSeed e = {s[1], s[0]};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_SEED, &e, sizeof e, 0, 0);
    /* InitializeGameSession's seed: a snapshot of the state the new game's set-up
       starts from (the port's set-up is checked from it to the first tick's) */
    if (s[0] == IG2_CALLER_SESSION_SEED) {
        int difficulty = env_int("IG2REC_DIFFICULTY", 0);
        if (difficulty >= 1 && difficulty <= 4)
            U32(G_Difficulty) = (uint32_t)difficulty;
        write_snapshot();
    }
    LeaveCriticalSection(&g_lock);
}

/* InitializeGameSession is done: a snapshot of the new game before its first tick */
static void __cdecl on_session_done(HookRegs *r)
{
    (void)r;
    EnterCriticalSection(&g_lock);
    write_snapshot();
    LeaveCriticalSection(&g_lock);
}

static void game_start(uint32_t kind, uint32_t caller, uint32_t arg, uint32_t save_size, uint32_t save_hash)
{
    RecGameStart e = {kind, caller, arg, save_size, save_hash};
    /* the game set-up's draws are no screen frame's or tick's, whichever ran last */
    g_phase = PHASE_OTHER;
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_GAME_START, &e, sizeof e, 0, 0);
    g_snapshot_pending = 1;
    g_shadow_valid = 0; /* a new game or a load is not a screen write */
    g_heap_valid = 0;   /* all objects again in the next heap record */
    g_held_valid = 0;   /* and all ground state in the next tick */
    replay_on_game_start(kind, arg, save_size, save_hash, g_tick);
    flush_to_disk();
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_single_start(HookRegs *r) { game_start(START_SINGLE, hook_stack(r)[0], hook_stack(r)[1], 0, 0); }
static void __cdecl on_multi_start(HookRegs *r) { game_start(START_MULTI, hook_stack(r)[0], hook_stack(r)[1], 0, 0); }

/* Size and hash of saves\save<slot>.sav, read before the game opens it. */
static void hash_save_file(uint32_t slot, uint32_t *size, uint32_t *hash)
{
    char path[64];
    char *p = put_dec(put_str(path, "saves\\save"), slot, 1);
    uint32_t got;
    HANDLE f;
    *put_str(p, ".sav") = 0;
    *size = 0;
    *hash = REC_HASH_INIT;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    while (ReadFile(f, g_file_chunk, sizeof g_file_chunk, &got, 0) && got) {
        *hash = rec_hash_bytes(*hash, g_file_chunk, got);
        *size += got;
    }
    CloseHandle(f);
}

/* A save the game is writing (slot asked for, slot written; 0 slot: none). Handled at
   the next frame or tick start, once ProcessGameSaveLoad has closed the file. */
static uint32_t g_save_slot, g_save_file_slot, g_save_pending;
#define REPLAY_SAVE_SLOT_OFFSET 100u

static void copy_and_record_save(void)
{
    char src[64], dst[340];
    char *p = put_dec(put_str(src, "saves\\save"), g_save_file_slot, 1);
    *put_str(p, ".sav") = 0;
    RecSave e = {g_tick, g_save_slot, g_save_file_slot, 0, REC_HASH_INIT, 0};
    HANDLE in = CreateFileA(src, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, 0);
    HANDLE out = INVALID_HANDLE_VALUE;
    if (g_save_dir[0] && in != INVALID_HANDLE_VALUE) {
        CreateDirectoryA(g_save_dir, 0);
        p = put_str(dst, g_save_dir);
        p = put_dec(put_str(p, "\\t"), g_tick, 1);
        p = put_dec(put_str(p, "-slot"), g_save_slot, 1);
        *put_str(p, ".sav") = 0;
        out = CreateFileA(dst, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    }
    /* The game opens a save without truncating it (open flags 0x8102, an original bug
       kept), so a save shorter than the file's last one leaves that one's tail behind.
       The save itself ends after its compressed data: version 0x6a at 40, the
       compressed size at 72, the data from 80. Only that part is hashed and counted;
       the copy is the whole file. */
    uint32_t got, put, ok = out != INVALID_HANDLE_VALUE, pos = 0, end = 0xffffffffu;
    if (in != INVALID_HANDLE_VALUE) {
        while (ReadFile(in, g_file_chunk, sizeof g_file_chunk, &got, 0) && got) {
            if (pos == 0 && got >= 80 && *(uint32_t *)(g_file_chunk + 40) == 0x6a)
                end = 80 + *(uint32_t *)(g_file_chunk + 72);
            uint32_t use = pos >= end ? 0 : end - pos < got ? end - pos : got;
            e.hash = rec_hash_bytes(e.hash, g_file_chunk, use);
            e.size += use;
            pos += got;
            if (ok && !(WriteFile(out, g_file_chunk, got, &put, 0) && put == got))
                ok = 0;
        }
        CloseHandle(in);
    }
    if (out != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(out);
        CloseHandle(out);
    }
    e.copied = ok;
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_SAVE, &e, sizeof e, 0, 0);
    flush_to_disk();
    LeaveCriticalSection(&g_lock);
}

static void save_done(void)
{
    if (g_save_pending) {
        g_save_pending = 0;
        copy_and_record_save();
    }
}

static void __cdecl on_save_load(HookRegs *r)
{
    /* ProcessGameSaveLoad(slot, name, mode): mode 2 writes saves\save<slot>.sav; only
       loads (mode 1) start a game */
    uint32_t *s = hook_stack(r);
    uint32_t size, hash;
    if (s[3] == 2) {
        save_done(); /* a previous one not handled yet */
        g_save_slot = s[1];
        if (replay_running())
            s[1] += REPLAY_SAVE_SLOT_OFFSET; /* never overwrite the player's saves */
        g_save_file_slot = s[1];
        g_save_pending = 1;
        return;
    }
    if (s[3] != 1)
        return;
    hash_save_file(s[1], &size, &hash);
    game_start(START_LOAD, s[0], s[1], size, hash);
}

static void __cdecl on_send_data(HookRegs *r)
{
    (void)r;
    replay_on_send_data(g_tick);
}


/* rand() state at each frame start since the last tick start (REC_FRAME_RAND) */
static uint32_t g_frame_rand[REC_FRAME_RAND_MAX], g_frame_rand_n;

/* IG2REC_STACK_FILL (bytes, default 0): at every tick and screen frame start, zero
   that much unused stack below the hook. Game code leaves locals unset (a planet
   object's +0x94 holds a stack address); this was a test of whether stack leftovers
   made two replays of one script part. They still parted (2026-12-11), earlier, so it
   is off. */
static int32_t g_stack_fill;

static __attribute__((noinline)) void fill_stack(void)
{
    if (g_stack_fill <= 0)
        return;
    volatile uint32_t here = 0;
    uint32_t top = ((uint32_t)(uintptr_t)&here - 1024u) & ~3u, limit; /* below this function's frame */
    __asm__ volatile("movl %%fs:8, %0" : "=r"(limit)); /* the lowest committed stack address */
    uint32_t low = top - (uint32_t)g_stack_fill;
    if (low < limit + 4096u)
        low = limit + 4096u;
    for (uint32_t a = top; a > low; a -= 4)
        *(volatile uint32_t *)(uintptr_t)(a - 4) = 0;
    (void)here;
}

static void note_fpu_control(const char *where);
static void note_dropped_orders(void);
static uint32_t g_trace_from, g_trace_to;
/* Debugging, with IG2REC_TRACE_FROM/TO: a note naming the place (frame start, drawing,
   tick start, step) where any planet 92 unit's matrix +0x40..+0x60 changed. */
/* Debugging, with IG2REC_TRACE_TICKS (up to 16 ticks, comma separated): during each
   listed tick and the one before it, a "field:" note for every change to a ground
   object's +0x150, +0x188, +0x264, +0x268, +0x26c, +0x284 (planets 80..95) or a ground
   record's +0x8d4, naming the place it was seen (frame start, drawing, tick start,
   step) with the old and new value. */
static int plausible_ptr(uint32_t p);
static uint32_t g_trace_ticks[16], g_n_trace_ticks;
#define FW_FIRST 80u
#define FW_PLANETS 16u
#define FW_OBJECTS 128u
static const uint16_t g_fw_offs[] = {0x150, 0x188, 0x264, 0x268, 0x26c, 0x284};
#define FW_N (sizeof g_fw_offs / sizeof g_fw_offs[0])
static uint32_t g_fw_last[FW_PLANETS][FW_OBJECTS][FW_N + 1], g_fw_rec[FW_PLANETS];
static uint8_t g_fw_have[FW_PLANETS][FW_OBJECTS], g_fw_rec_have[FW_PLANETS];

static void field_note(const char *where, uint32_t pl, int32_t idx, uint32_t off, uint32_t was, uint32_t now)
{
    static char m[160];
    char *p = put_str(m, "field: ");
    p = put_str(p, where);
    p = put_str(p, " tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, " planet ");
    p = put_dec(p, pl, 1);
    if (idx >= 0) {
        p = put_str(p, " unit ");
        p = put_dec(p, (uint32_t)idx, 1);
    } else {
        p = put_str(p, " record");
    }
    p = put_str(p, " +");
    p = put_hex(p, off);
    p = put_str(p, " ");
    p = put_hex(p, was);
    p = put_str(p, " -> ");
    p = put_hex(p, now);
    *p = 0;
    note(m);
}

static void watch_fields(const char *where)
{
    int on = 0;
    for (uint32_t k = 0; k < g_n_trace_ticks; k++)
        on |= g_tick + 1 >= g_trace_ticks[k] && g_tick <= g_trace_ticks[k];
    if (!on)
        return;
    for (uint32_t q = 0; q < FW_PLANETS; q++) {
        uint32_t pl = FW_FIRST + q, rec = G_PlanetGround + pl * PLANET_GROUND_STRIDE_BYTES;
        uint32_t v = U32(rec + 0x8d4);
        if (g_fw_rec_have[q] && v != g_fw_rec[q])
            field_note(where, pl, -1, 0x8d4, g_fw_rec[q], v);
        g_fw_rec[q] = v;
        g_fw_rec_have[q] = 1;
        int32_t n = I32(rec + 0x180);
        uint32_t arr = U32(rec + 0x330), flags = U32(rec + 0x188);
        for (uint32_t i = 0; i < FW_OBJECTS; i++) {
            uint32_t obj = (plausible_ptr(arr) && plausible_ptr(flags) && (int32_t)i < n && U8(flags + i)) ? U32(arr + 4 * i) : 0;
            if (!plausible_ptr(obj)) {
                g_fw_have[q][i] = 0;
                continue;
            }
            uint32_t *last = g_fw_last[q][i];
            if (g_fw_have[q][i] && last[FW_N] == obj)
                for (uint32_t f = 0; f < FW_N; f++)
                    if (U32(obj + g_fw_offs[f]) != last[f])
                        field_note(where, pl, (int32_t)i, g_fw_offs[f], last[f], U32(obj + g_fw_offs[f]));
            for (uint32_t f = 0; f < FW_N; f++)
                last[f] = U32(obj + g_fw_offs[f]);
            last[FW_N] = obj;
            g_fw_have[q][i] = 1;
        }
    }
}

static void watch_mats(const char *where)
{
    watch_fields(where);
    static uint32_t last;
    if (!g_trace_to || g_tick < g_trace_from || g_tick > g_trace_to)
        return;
    uint32_t rec = G_PlanetGround + 92u * PLANET_GROUND_STRIDE_BYTES;
    uint32_t n = U32(rec + 0x180), arr = U32(rec + 0x330), flags = U32(rec + 0x188), h = 2166136261u;
    for (uint32_t i = 0; arr && flags && i < n && i < 1024; i++) {
        if (!U8(flags + i))
            continue;
        uint32_t u = U32(arr + i * 4);
        for (uint32_t k = 0x40; k < 0x64; k += 4)
            h = (h ^ U32(u + k)) * 16777619u;
    }
    if (h == last)
        return;
    last = h;
    static char m[96];
    char *p = put_str(m, "mats: changed by ");
    p = put_str(p, where);
    p = put_str(p, " tick ");
    p = put_dec(p, g_tick, 1);
    *p = 0;
    note(m);
}
static void __cdecl on_frame_start(HookRegs *r)
{
    watch_mats("frame start");
    note_fpu_control("frame");
    fill_stack();
    (void)r;
    uint32_t fr;
    if (replay_frame_rand(g_frame_rand_n, g_tick, &fr)) /* RplTick.n_frame_rands */
        U32(G_CRT_Holdrand) = fr;
    if (g_frame_rand_n < REC_FRAME_RAND_MAX)
        g_frame_rand[g_frame_rand_n] = U32(G_CRT_Holdrand);
    if (g_frame_rand_n < 0xffff)
        g_frame_rand_n++;
    save_done();
    g_pass_frames++;
    check_screen_state();
    g_phase = PHASE_FRAME;
    g_frames++;
    g_total_frames++;
    g_gap_reads = 0;
    if (!g_main_thread)
        g_main_thread = GetCurrentThreadId();
    replay_on_frame_start(g_frames, g_tick);
}

/* The colony screen lands troops waiting in orbit where the player clicks (single
   player, no command): a note says when, so a replay can be checked against it. */
static void landing_note(HookRegs *r, const char *what, int all)
{
    const uint32_t *s = hook_stack(r);
    char m[200], *p = put_str(m, what);
    p = put_str(p, ": planet ");
    p = put_dec(p, U32(r->ecx + 0x18c), 0);
    p = put_str(p, " cell ");
    p = put_dec(p, s[1], 0);
    p = put_str(p, ",");
    p = put_dec(p, s[2], 0);
    p = put_str(p, " empire ");
    p = put_dec(p, s[3], 0);
    if (all)
        p = put_str(p, (s[4] & 0xff) ? " (all units)" : " (waiting units)");
    p = put_str(p, " in tick ");
    p = put_dec(p, g_tick, 0);
    p = put_str(p, " after ");
    p = put_dec(p, g_frames, 0);
    p = put_str(p, " frames; mouse ");
    p = put_dec(p, U32(0x6e175cu), 0); /* g_MouseX */
    p = put_str(p, ",");
    p = put_dec(p, U32(0x6e1760u), 0); /* g_MouseY */
    p = put_str(p, " scene point ");
    p = put_dec(p, U32(0x8304c4u) + 100000u, 0); /* g_Colony_MousePointX, +100000 */
    p = put_str(p, ",");
    p = put_dec(p, U32(0x8304c8u) + 100000u, 0);
    p = put_str(p, " rand ");
    p = put_hex(p, U32(G_CRT_Holdrand));
    *p = 0;
    note(m);
}

/* A replay lands troops on the cell the recording's mouse was over (RplInput). */
static void use_recorded_cell(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    int32_t x, y;
    uint32_t rs;
    if (replay_click_rand(&rs)) /* the units' heights come from rand() (RplInput) */
        U32(G_CRT_Holdrand) = rs;
    int32_t px, py;
    if (replay_click_point(&px, &py)) { /* g_Colony_MousePointX/Y */
        U32(0x8304c4u) = (uint32_t)px;
        U32(0x8304c8u) = (uint32_t)py;
    }
    if (!replay_click_cell(&x, &y) || (s[1] == (uint32_t)x && s[2] == (uint32_t)y))
        return;
    char m[120], *p = put_str(m, "replay: the click's cell is ");
    p = put_dec(p, (uint32_t)x, 0);
    p = put_str(p, ",");
    p = put_dec(p, (uint32_t)y, 0);
    p = put_str(p, " as recorded (the replay's pick gave ");
    p = put_dec(p, s[1], 0);
    p = put_str(p, ",");
    p = put_dec(p, s[2], 0);
    p = put_str(p, ")");
    *p = 0;
    note(m);
    s[1] = (uint32_t)x;
    s[2] = (uint32_t)y;
}

static void __cdecl on_set_camera_target(HookRegs *r)
{
    use_recorded_cell(r);
    landing_note(r, "colony click lands a unit", 0);
}

/* A replay keeps the game window active whatever has the focus: the recording's
   was (the screens handle input only then), and a replay that lost the focus at tick
   704 ran its screens differently from there on and diverged at 67,036 (a space
   battle ending at another time). WM_ACTIVATE becomes WM_NULL for the window
   procedure, which would otherwise also clear held mouse buttons and make the window
   topmost. */
static void __cdecl on_main_wnd_proc(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    if ((replay_running() || g_autoplay_drop_input) && s[2] == 6 /* WM_ACTIVATE */)
        s[2] = 0;
}

/* Drawing calls the C library's rand() (particles, twinkling stars), and a replay draws
   once a pass, a different number of passes each run: the rand() state that screen
   frames then used (a landing ground unit's height is rand() % 500 - 1650) differed
   between runs, and slot 2's ground battle at tick 93,973 went two ways. During a
   replay drawing leaves the rand() state as it found it. */
static uint32_t g_draw_depth, g_draw_rand;

static void __cdecl on_draw_frame(HookRegs *r)
{
    watch_mats("drawing (before)");
    (void)r;
    if (replay_running() && g_draw_depth++ == 0) {
        g_draw_rand = U32(G_CRT_Holdrand);
    }
}

static void __cdecl on_draw_frame_exit(HookRegs *r)
{
    watch_mats("drawing");
    (void)r;
    if (g_draw_depth && --g_draw_depth == 0) {
        U32(G_CRT_Holdrand) = g_draw_rand;
    }
}

static void __cdecl on_update_planet_view(HookRegs *r)
{
    use_recorded_cell(r);
    landing_note(r, "colony right-click lands troops", 1);
}

static void __cdecl on_fatal_message(HookRegs *r)
{
    /* The game is about to ask "Generate exception?" (Yes crashes it, and it then
       restarts itself from slot 23). Keep the message, on disk, first. */
    static char text[512];
    const char *m = (const char *)(uintptr_t)G_FatalMessageText;
    char *p = put_str(text, "game: ");
    (void)r;
    while (*m && p < text + sizeof text - 1)
        *p++ = *m++;
    *p = 0;
    EnterCriticalSection(&g_lock);
    note(text);
    flush_to_disk();
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_sync_state(HookRegs *r)
{
    const uint32_t *s = hook_stack(r);
    RecCommandOrigin e;
    memset(&e, 0, sizeof e);
    e.tick = g_tick;
    e.phase = g_phase;
    e.type = (int16_t)s[1];
    e.empire = (int32_t)s[2];
    e.size = s[3];
    for (uint32_t i = 0, n = 0; i < 128 && n < REC_ORIGIN_RETS; i++)
        if (s[i] >= IG2_CODE_START && s[i] < IG2_CODE_END)
            e.ret[n++] = s[i];
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_COMMAND_ORIGIN, &e, sizeof e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_step_done(HookRegs *r)
{
    watch_mats("step done");
    (void)r;
    g_phase = PHASE_OTHER; /* the step and its commands are done */
    replay_on_step_done();
    EnterCriticalSection(&g_lock);
    take_shadow();
    LeaveCriticalSection(&g_lock);
}

/* IG2REC_CONSOLE: at the start of tick IG2REC_CONSOLE_TICK (default 2) of a game,
   run these console commands (separated by ';', as typed after Enter with debug mode
   on: cheats.md), then save to slot IG2REC_CONSOLE_SAVE as IG2REC_CONSOLE_NAME and
   end the game. The game's own code does the work, so a cheat does everything it
   does in play (the research cheat also adds designs for new chassis). */
static char g_console[512], g_console_name[32], g_msg_console[300];
static uint32_t g_console_tick, g_console_slot, g_console_ticks;

static uint32_t g_call_args[8]; /* fn, then up to 7 arguments: absolute addresses, unaffected by the pushes */

static void call_cdecl7(uint32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g)
{
    g_call_args[0] = fn;
    g_call_args[1] = a;
    g_call_args[2] = b;
    g_call_args[3] = c;
    g_call_args[4] = d;
    g_call_args[5] = e;
    g_call_args[6] = f;
    g_call_args[7] = g;
    __asm__ volatile("mov %%esp, %%esi\n\t"
                     "push %c0+28\n\tpush %c0+24\n\tpush %c0+20\n\tpush %c0+16\n\t"
                     "push %c0+12\n\tpush %c0+8\n\tpush %c0+4\n\t"
                     "call *%c0\n\t"
                     "mov %%esi, %%esp"
                     : : "i"(g_call_args) : "eax", "ecx", "edx", "esi", "memory", "cc");
}

static void call_cdecl(uint32_t fn, uint32_t a, uint32_t b, uint32_t c)
{
    call_cdecl7(fn, a, b, c, 0, 0, 0, 0);
}

/* "colonize free": every planet on the map with no owner becomes the player's colony,
   as a colony ship's landing does (Planet_ChangeOwner, then Planet_Colonize), but with
   the Colony Hub already built, as the dcol cheat does. */
static void colonize_free(void)
{
    uint32_t me = U32(G_Player_EmpireID), race = U8(G_Empire_Race + me), n = 0;
    for (uint32_t p = 1; p <= U32(G_MaxPlanets_Global); p++) {
        if (U8(G_PlanetOwnerIDs + p * 0x188) ||
            U32(G_PlanetXCoordinates + p * 0x188) == 0xc3960000u) /* -300.0f */
            continue;
        call_cdecl(FN_Planet_ChangeOwner, p, me, 0);
        call_cdecl7(FN_Planet_Colonize, p, me, race, 1, 0, 0, 0);
        n++;
    }
    char *m = put_str(g_msg_console, "console: colonized ");
    *put_dec(m, n, 1) = 0;
    note(g_msg_console);
}

static void run_console(void)
{
    static char line[256];
    U8(G_DebugMode) = 1;
    char *p = g_console;
    while (*p) {
        uint32_t n = 0;
        while (*p && *p != ';' && n < sizeof line - 1)
            line[n++] = *p++;
        line[n] = 0;
        if (*p == ';')
            p++;
        if (!n)
            continue;
        char *m = put_str(g_msg_console, "console: ");
        *put_str(m, line) = 0;
        note(g_msg_console);
        /* "complete N": not a game command. Finishes item N for the player the way
           research does (CompleteResearch); the `r` cheat skips items whose AI
           priority for the race is 99. */
        if (n == 13 && line[0] == 'c' && line[1] == 'o' && line[2] == 'l' && line[3] == 'o' && line[4] == 'n' &&
            line[5] == 'i' && line[6] == 'z' && line[7] == 'e' && line[8] == ' ' && line[9] == 'f' && line[10] == 'r' &&
            line[11] == 'e' && line[12] == 'e') {
            colonize_free();
        } else if (n > 9 && line[0] == 'c' && line[1] == 'o' && line[2] == 'm' && line[3] == 'p' &&
            line[4] == 'l' && line[5] == 'e' && line[6] == 't' && line[7] == 'e' && line[8] == ' ') {
            uint32_t item = 0;
            for (char *q = line + 9; *q >= '0' && *q <= '9'; q++)
                item = item * 10 + (uint32_t)(*q - '0');
            call_cdecl(FN_CompleteResearch, U32(G_Player_EmpireID), item, 0);
        } else {
            call_cdecl(FN_Console_ProcessCommand, (uint32_t)(uintptr_t)line, 0, 0);
        }
    }
    if (g_console_slot) {
        call_cdecl(FN_ProcessGameSaveLoad, g_console_slot, (uint32_t)(uintptr_t)g_console_name, 2);
        note("console: saved; ending the game");
        flush_to_disk();
        ExitProcess(0);
    }
}

static void __cdecl on_tick_start(HookRegs *r)
{
    if (g_console[0] && U8(G_Multiplayer_GameActiveFlag) && ++g_console_ticks == g_console_tick) {
        run_console();
        g_console[0] = 0;
    }
    watch_mats("tick start");
    (void)r;
    fill_stack();
    save_done();
    g_pass_ticks++;
    check_screen_state();
    EnterCriticalSection(&g_lock);
    write_screen_writes();        /* before the replay touches anything */
    replay_on_tick_start(g_tick); /* may set the values recorded below */
    /* and what the replay wrote over them: a script made from this recording must
       write it too (2026-12-12: a replay of a replay lost the colony camera values its
       own script set, and landing troops started falling a tick later) */
    if (replay_running())
        write_screen_writes();
    if (U8(G_Multiplayer_GameActiveFlag)) {
        RecFrameRandHead fh = {U32(G_CRT_Holdrand), (uint16_t)g_frame_rand_n,
                               (uint16_t)(g_frame_rand_n < REC_FRAME_RAND_MAX ? g_frame_rand_n : REC_FRAME_RAND_MAX)};
        rec_write(&g_w, REC_FRAME_RAND, &fh, sizeof fh, g_frame_rand, fh.n_states * 4u);
        RecTickStart e = {g_frames,
                          I32(G_CurrentViewMode),
                          I32(G_CurrentPlanetID),
                          I32(G_Game_SimulationSpeedMultiplier),
                          U8(G_Game_Paused),
                          U8(G_Game_InitializationComplete),
                          U8(G_UI_AnimInProgress),
                          1,
                          game_ms()};
        rec_write(&g_w, REC_TICK_START, &e, sizeof e, 0, 0);
        g_frames = 0;
    }
    g_frame_rand_n = 0;
    g_phase = PHASE_TICK;
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_process_game_data(HookRegs *r)
{
    /* thiscall: ECX = full-data object (step at +0); stack arg = data record
       {+0 step, +4 short length, +6 short sender, +8 data pointer}. */
    uint32_t *s = hook_stack(r);
    const uint8_t *rec = (const uint8_t *)(uintptr_t)s[1];
    RecCommandsHead h;
    int16_t len;
    const void *data;

    if (!rec)
        return;
    len = *(const int16_t *)(rec + 4);
    data = *(const void *const *)(rec + 8);
    if (len < 0 || !data)
        len = 0;
    h.obj_step = r->ecx ? *(const int32_t *)(uintptr_t)r->ecx : 0;
    h.rec_step = *(const int32_t *)rec;
    h.sender = *(const int16_t *)(rec + 6);
    h.len = (uint16_t)len;
    h.net_step = I32(G_Net_Step);
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_COMMANDS, &h, sizeof h, data, (uint32_t)len);
    LeaveCriticalSection(&g_lock);
}

/* Autoplay (see autoplay_start): set when the demo game has started; g_DemoMode
   (0x99c68e) is cleared at the end of the first tick the starmap is set up in. */
static int g_autoplay_clear_demo;

/* ---- passes and screen state (format 5) ---- */

static uint32_t g_pass_open, g_pass_ms, g_pass_tick, g_pass_in;

/* The previous pass, if it did anything (called with g_lock held). */
static void end_pass(void)
{
    if (g_pass_open && (g_pass_frames || g_pass_ticks || g_pass_in)) {
        RecPass e = {g_pass_ms, g_pass_tick, (uint8_t)g_pass_in, (uint8_t)(g_pass_frames < 255 ? g_pass_frames : 255),
                     (uint8_t)(g_pass_ticks < 255 ? g_pass_ticks : 255), 0};
        rec_write(&g_w, REC_PASS, &e, sizeof e, 0, 0);
    }
}

static int32_t g_ss_view = -99, g_ss_requested = -99;
static int g_ss_switching = -1, g_ss_animating = -1;

static void check_screen_state(void)
{
    int32_t view = I32(G_CurrentViewMode), req = I32(G_RequestedViewMode);
    int sw = U8(G_ViewSwitchPending), an = U8(G_UI_AnimInProgress);
    if (view == g_ss_view && req == g_ss_requested && sw == g_ss_switching && an == g_ss_animating)
        return;
    g_ss_view = view;
    g_ss_requested = req;
    g_ss_switching = sw;
    g_ss_animating = an;
    RecScreenState e = {g_tick, g_frames, game_ms(), view, req, (uint8_t)sw, (uint8_t)an, 0};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_SCREEN_STATE, &e, sizeof e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

static void __cdecl on_main_loop_pass(HookRegs *r)
{
    watch_mats("pass start");
    (void)r;
    EnterCriticalSection(&g_lock);
    end_pass();
    g_pass_open = 1;
    g_pass_ms = game_ms();
    g_pass_tick = g_tick;
    g_pass_frames = g_pass_ticks = 0;
    g_pass_in = g_pass_inputs;
    g_pass_inputs = 0;
    LeaveCriticalSection(&g_lock);
    check_screen_state();
}

/* ---- heap objects (format 5) ----
   Every IG2REC_HEAP_EVERY ticks (default 10; 0 = off) the fleets and every planet's
   ground objects are hashed; the objects whose hash changed are written (REC_HEAP).
   Each snapshot also gets a raw copy of them (REC_HEAP_COPY). They hold pointers to
   3D objects and screen-side fields too, so two runs' hashes can differ where the
   simulation does not: the copies show which fields. */

static uint32_t g_fleet_hash[FLEET_SLOTS];
#define HEAP_MAX_OBJECTS 1024u /* per planet */
static uint32_t *g_obj_hash; /* PLANET_GROUND_SLOTS * HEAP_MAX_OBJECTS, 0 = none */
#define HEAP_ITEMS_PER_RECORD 4096u
static RecHeapItem g_heap_items[HEAP_ITEMS_PER_RECORD];

static int plausible_ptr(uint32_t p)
{
    return p >= 0x10000u && p < 0x7fff0000u;
}

/* Calls fn for every live object: kind, owner, index, address, size. */
typedef void (*HeapFn)(uint16_t kind, uint16_t owner, uint32_t index, uint32_t addr, uint32_t size);

static void for_each_heap_object(HeapFn fn)
{
    uint32_t fleets = U32(G_Fleets_Ptr);
    if (plausible_ptr(fleets))
        for (uint32_t i = 0; i < FLEET_SLOTS; i++)
            fn(HEAP_FLEET, 0, i, fleets + i * FLEET_SIZE, FLEET_SIZE);
    for (uint32_t pl = 0; pl < PLANET_GROUND_SLOTS; pl++) {
        uint32_t base = G_PlanetGround + pl * PLANET_GROUND_STRIDE;
        int32_t n = I32(base + 0x180);
        uint32_t flags = U32(base + 0x188), ptrs = U32(base + 0x330);
        if (n <= 0 || n > (int32_t)HEAP_MAX_OBJECTS || !plausible_ptr(flags) || !plausible_ptr(ptrs))
            continue;
        for (uint32_t i = 0; i < (uint32_t)n; i++) {
            uint32_t obj = U32(ptrs + i * 4);
            if (U8(flags + i) && plausible_ptr(obj))
                fn(HEAP_PLANET_OBJECT, (uint16_t)pl, i, obj, PLANET_OBJECT_SIZE);
        }
    }
}

static uint32_t g_heap_n_items, g_heap_total, g_heap_objects;
static uint8_t g_obj_seen[PLANET_GROUND_SLOTS][HEAP_MAX_OBJECTS];

static void heap_flush_items(void)
{
    if (!g_heap_n_items)
        return;
    RecHeapHead h = {g_tick, g_heap_n_items, 0, 0};
    rec_write(&g_w, REC_HEAP, &h, sizeof h, g_heap_items, g_heap_n_items * (uint32_t)sizeof(RecHeapItem));
    g_heap_n_items = 0;
}

static void heap_item(uint16_t kind, uint16_t owner, uint32_t index, uint32_t hash)
{
    RecHeapItem it = {kind, owner, index, hash};
    g_heap_items[g_heap_n_items++] = it;
    if (g_heap_n_items == HEAP_ITEMS_PER_RECORD)
        heap_flush_items();
}

static void hash_one(uint16_t kind, uint16_t owner, uint32_t index, uint32_t addr, uint32_t size)
{
    uint32_t h = rec_hash_words((const uint32_t *)(uintptr_t)addr, size / 4);
    if (!h)
        h = 1; /* 0 means gone */
    uint32_t *slot = kind == HEAP_FLEET ? &g_fleet_hash[index] : &g_obj_hash[owner * HEAP_MAX_OBJECTS + index];
    if (kind == HEAP_PLANET_OBJECT)
        g_obj_seen[owner][index] = 1;
    g_heap_total = g_heap_total * 31u + h;
    g_heap_objects++;
    if (!g_heap_valid || *slot != h)
        heap_item(kind, owner, index, h);
    *slot = h;
}

/* A note whenever the x87 control word (precision, rounding) differs from the last
   one seen: Direct3D sets single precision unless told not to, and the simulation's
   floats round differently with it. */
static void note_fpu_control(const char *where)
{
    static uint16_t last = 0xffff;
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    if (cw == last)
        return;
    last = cw;
    static char m[96];
    char *p = put_str(m, "fpu: control word ");
    p = put_hex(p, cw);
    p = put_str(p, " at the ");
    p = put_str(p, where);
    p = put_str(p, " of tick ");
    p = put_dec(p, g_tick, 1);
    *p = 0;
    note(m);
}

/* ---- held ground state (format 7; RecHeld) ---- */
static const uint32_t g_held_ptr_offsets[HELD_POINTER_COUNT] = HELD_POINTER_OFFSETS;
static uint32_t *g_held_hash; /* PLANET_GROUND_SLOTS * HEAP_MAX_OBJECTS * 3: object, members, path */
static uint32_t g_held_bld_hash[PLANET_GROUND_SLOTS], g_held_planet_hash[PLANET_GROUND_SLOTS];

static uint32_t held_object_hash(uint32_t obj)
{
    static uint32_t w[PLANET_OBJECT_SIZE / 4];
    const uint32_t *src = (const uint32_t *)(uintptr_t)obj;
    for (uint32_t i = 0; i < PLANET_OBJECT_SIZE / 4; i++)
        w[i] = src[i];
    for (uint32_t k = 0; k < HELD_POINTER_COUNT; k++)
        w[g_held_ptr_offsets[k] / 4] = 0;
    uint32_t h = rec_hash_words(w, PLANET_OBJECT_SIZE / 4);
    return h ? h : 1;
}

static int g_held_quiet; /* rehash only: the state a replay just put back */

static void held_write(uint8_t kind, uint16_t planet, uint32_t index, uint32_t addr, uint32_t size)
{
    if (g_held_quiet)
        return;
    RecHeld e = {g_tick, kind, 0, planet, index, size};
    rec_write(&g_w, REC_HELD, &e, sizeof e, (const void *)(uintptr_t)addr, size);
}

static void held_part(uint32_t *slot, uint8_t kind, uint16_t pl, uint32_t i, uint32_t addr, uint32_t size)
{
    uint32_t h = rec_hash_words((const uint32_t *)(uintptr_t)addr, size / 4) ^ size;
    if (!h)
        h = 1;
    if (*slot != h || !g_held_valid)
        held_write(kind, pl, i, addr, size);
    *slot = h;
}

/* With g_lock held, after the tick's record. */
static void write_held(void)
{
    if (!g_heap_every || !U8(G_Multiplayer_GameActiveFlag))
        return;
    if (!g_held_hash) {
        g_held_hash = (uint32_t *)VirtualAlloc(0, PLANET_GROUND_SLOTS * HEAP_MAX_OBJECTS * 12, 0x3000, 4);
        if (!g_held_hash)
            return;
    }
    for (uint32_t pl = 0; pl < PLANET_GROUND_SLOTS; pl++) {
        uint32_t base = G_PlanetGround + pl * PLANET_GROUND_STRIDE;
        int32_t n = I32(base + 0x180);
        uint32_t flags = U32(base + 0x188), ptrs = U32(base + 0x330);
        if (n > 0 && n <= (int32_t)HELD_MAX_INDEX && plausible_ptr(flags) && plausible_ptr(ptrs)) {
            for (uint32_t i = 0; i < (uint32_t)n; i++) {
                uint32_t obj = U32(ptrs + i * 4);
                uint32_t *slot = &g_held_hash[(pl * HEAP_MAX_OBJECTS + i) * 3];
                if (!U8(flags + i) || !plausible_ptr(obj)) {
                    if (slot[0] && g_held_valid)
                        held_write(HELD_GONE, (uint16_t)pl, i, 0, 0);
                    slot[0] = slot[1] = slot[2] = 0;
                    continue;
                }
                uint32_t h = held_object_hash(obj);
                if (slot[0] != h || !g_held_valid)
                    held_write(HELD_OBJECT, (uint16_t)pl, i, obj, PLANET_OBJECT_SIZE);
                slot[0] = h;
                uint32_t members = U32(obj + 0x154), path = U32(obj + 0x234);
                int32_t nm = I32(obj + 0x190), np = I32(obj + 0x22c);
                if (plausible_ptr(members) && nm > 0 && nm <= 64)
                    held_part(&slot[1], HELD_MEMBERS, (uint16_t)pl, i, members, 4u * (uint32_t)nm);
                if (plausible_ptr(path) && np > 0 && np <= 4096)
                    held_part(&slot[2], HELD_PATH, (uint16_t)pl, i, path, 8u * (uint32_t)np);
            }
        }
        if (n > 0)
            held_part(&g_held_planet_hash[pl], HELD_PLANET, (uint16_t)pl, 0, base + HELD_PLANET_FROM, HELD_PLANET_SIZE);
        /* The building table: g_Planet_BuildingSlotsAlloc entries of 0x20 bytes (the
           resize sets it to the new count; the save code's (alloc + 1) * 0x20 reads one
           entry past the end). Ground units read it: GrWar_FindTarget skips turrets
           whose building is down. */
        uint32_t bld = U32(G_Planet_Buildings + 4u * pl), slots = U32(G_Planet_BuildingSlotsAlloc + 4u * pl);
        if (plausible_ptr(bld) && slots > 0 && slots <= 1024)
            held_part(&g_held_bld_hash[pl], HELD_BUILDINGS, (uint16_t)pl, 0, bld, slots * 0x20u);
    }
    g_held_valid = 1;
}

/* With g_lock held, after the tick's record. */
static void write_heap(void)
{
    if (!g_heap_every || g_tick % g_heap_every || !U8(G_Multiplayer_GameActiveFlag))
        return;
    if (!g_obj_hash) {
        g_obj_hash = (uint32_t *)VirtualAlloc(0, PLANET_GROUND_SLOTS * HEAP_MAX_OBJECTS * 4, 0x3000, 4);
        if (!g_obj_hash)
            return;
    }
    memset(g_obj_seen, 0, sizeof g_obj_seen);
    g_heap_total = 0;
    g_heap_objects = 0;
    g_heap_n_items = 0;
    for_each_heap_object(hash_one);
    /* objects that went away */
    for (uint32_t pl = 0; pl < PLANET_GROUND_SLOTS; pl++)
        for (uint32_t i = 0; i < HEAP_MAX_OBJECTS; i++)
            if (g_obj_hash[pl * HEAP_MAX_OBJECTS + i] && !g_obj_seen[pl][i]) {
                g_obj_hash[pl * HEAP_MAX_OBJECTS + i] = 0;
                if (g_heap_valid)
                    heap_item(HEAP_PLANET_OBJECT, (uint16_t)pl, i, 0);
            }
    RecHeapHead h = {g_tick, g_heap_n_items, g_heap_total, g_heap_objects};
    rec_write(&g_w, REC_HEAP, &h, sizeof h, g_heap_items, g_heap_n_items * (uint32_t)sizeof(RecHeapItem));
    g_heap_n_items = 0;
    g_heap_valid = 1;
}

static void copy_one(uint16_t kind, uint16_t owner, uint32_t index, uint32_t addr, uint32_t size)
{
    RecHeapItem it = {kind, owner, index, 0};
    rec_write(&g_w, REC_HEAP_COPY, &it, sizeof it, (const void *)(uintptr_t)addr, size);
    if (kind != HEAP_PLANET_OBJECT)
        return;
    uint32_t members = U32(addr + 0x154), path = U32(addr + 0x234);
    int32_t n_members = I32(addr + 0x190), n_path = I32(addr + 0x22c);
    if (plausible_ptr(members) && n_members > 0 && n_members <= 64) {
        RecHeapItem m = {HEAP_MEMBERS, owner, index, 0};
        rec_write(&g_w, REC_HEAP_COPY, &m, sizeof m, (const void *)(uintptr_t)members, 4u * (uint32_t)n_members);
    }
    if (plausible_ptr(path) && n_path > 0 && n_path <= 4096) {
        RecHeapItem pa = {HEAP_PATH, owner, index, 0};
        rec_write(&g_w, REC_HEAP_COPY, &pa, sizeof pa, (const void *)(uintptr_t)path, 8u * (uint32_t)n_path);
    }
}

/* IG2REC_STATE: what a save leaves out, with each snapshot (HEAP_LOSSES,
   HEAP_PROXIMITY). */
static int g_state;
static uint32_t g_loss_buf[4 * 1024];

static void write_unsaved_copies(void)
{
    for (uint32_t pl = 0; pl <= PLANET_GROUND_SLOTS; pl++) {
        if (pl < PLANET_GROUND_SLOTS) {
            uint32_t node = U32(G_PlanetGround + pl * PLANET_GROUND_STRIDE + 0x8c4), n = 0;
            while (plausible_ptr(node) && n < 1024) {
                for (uint32_t k = 0; k < 4; k++)
                    g_loss_buf[n * 4 + k] = U32(node + k * 4);
                n++;
                node = U32(node + 16);
            }
            if (n) {
                RecHeapItem it = {HEAP_LOSSES, (uint16_t)pl, n, 0};
                rec_write(&g_w, REC_HEAP_COPY, &it, sizeof it, g_loss_buf, n * 16);
            }
        }
        uint32_t rec = G_ColonyGround_Records + pl * 0xc0, grid = U32(rec + 0xb4);
        if (U8(rec + 0xb8) && plausible_ptr(grid)) {
            RecHeapItem it = {HEAP_PROXIMITY, (uint16_t)pl, 0, 0};
            rec_write(&g_w, REC_HEAP_COPY, &it, sizeof it, (const void *)(uintptr_t)grid, 40000);
        }
    }
}

/* With g_lock held, with each snapshot. */
static int readable(uint32_t addr, uint32_t n);

/* The current space battle (g_pCurrentSpaceBattleData, 0x6f1490): its objects, its
   fighter wings (+0xc24, 0xa8 each, count +0xc2c) and the shots of every shot type
   (HEAP_BATTLE_OBJECTS, _WINGS, _SHOTS), and with `record` its record (HEAP_BATTLE).
   Returns the bytes written. */
static uint32_t write_battle_copies(int record)
{
    uint32_t battle = U32(0x6f1490), bytes = 0;
    if (!readable(battle, 0x2dec))
        return 0;
    uint32_t step = U32(battle + 0xc4c);
    if (record) {
        copy_one(HEAP_BATTLE, 0, step, battle, 0x2dec);
        bytes += 0x2dec;
    }
    uint32_t objs = U32(battle + 0xc20);
    int32_t n = I32(battle + 0xc28);
    if (n > 0 && n < 4096 && readable(objs, 600u * (uint32_t)n)) {
        copy_one(HEAP_BATTLE_OBJECTS, 0, step, objs, 600u * (uint32_t)n);
        bytes += 600u * (uint32_t)n;
    }
    uint32_t wings = U32(battle + 0xc24);
    int32_t nw = I32(battle + 0xc2c);
    if (nw > 0 && nw < 4096 && readable(wings, 0xa8u * (uint32_t)nw)) {
        copy_one(HEAP_BATTLE_WINGS, 0, step, wings, 0xa8u * (uint32_t)nw);
        bytes += 0xa8u * (uint32_t)nw;
    }
    for (uint32_t t = 0, type = 0x7020e0; type < 0x7033a0; type += 0x78, t++) {
        uint32_t shots = U32(type + 0x74);
        int32_t c = I32(type + 0x14);
        if (U8(type) && c > 0 && c < 65536 && readable(shots, 0xa8u * (uint32_t)c)) {
            copy_one(HEAP_BATTLE_SHOTS, (uint16_t)t, step, shots, 0xa8u * (uint32_t)c);
            bytes += 0xa8u * (uint32_t)c;
        }
    }
    return bytes;
}

/* IG2REC_BATTLE: while the current space battle runs (its +0x1f7e; G_Net_SpaceBattleActive
   is set in network games only), a copy at each
   tick start whose battle step is new, so a battle's every step is there however
   many screen ticks it takes; the record at its first step and every 64th. Stops
   for good at IG2REC_BATTLE_MB. */
static void write_battle_auto(void)
{
    if (!g_battle_auto || !U8(G_Multiplayer_GameActiveFlag))
        return;
    uint32_t battle = U32(0x6f1490);
    if (!readable(battle, 0x2dec) || !U8(battle + 0x1f7e))
        return;
    uint32_t step = U32(battle + 0xc4c);
    int first = battle != g_battle_last || step < g_battle_last_step;
    if (!first && step == g_battle_last_step)
        return;
    g_battle_last = battle;
    g_battle_last_step = step;
    if (first) {
        char m[80], *p = put_str(m, "space battle: copies from step ");
        p = put_dec(p, step, 1);
        p = put_str(p, ", tick ");
        *put_dec(p, g_tick, 1) = 0;
        note(m);
    }
    g_battle_written += write_battle_copies(first || step % 64 == 0);
    if (g_battle_written >= g_battle_budget) {
        note("space battle: IG2REC_BATTLE_MB reached; no more battle copies");
        g_battle_auto = 0;
    }
}

static void write_heap_copies(void)
{
    if (g_heap_every && U8(G_Multiplayer_GameActiveFlag))
        for_each_heap_object(copy_one);
    if (g_state && U8(G_Multiplayer_GameActiveFlag))
        write_unsaved_copies();
}

/* IG2REC_STATE: the game's save blocks (REC_STATE, see record.h), before each
   snapshot. */
#define STATE_BUF_SIZE (64u << 20)
static uint8_t *g_state_buf;

static void write_state(void)
{
    /* not before a session is set up (InitializeGameSession): the main menu's tick has
       the active flag, but ProcessSaveData's assert GameInfoMut<GameInfoAlloc is 0 < 0
       there and stops the game */
    if (!g_state || !U8(G_Multiplayer_GameActiveFlag) || !U32(G_GameInfo_ActiveMax))
        return;
    if (!g_state_buf) {
        g_state_buf = (uint8_t *)VirtualAlloc(0, STATE_BUF_SIZE, 0x3000, 4);
        if (!g_state_buf) {
            note("state: no buffer; IG2REC_STATE off");
            g_state = 0;
            return;
        }
    }
    uint32_t compressed = U32(G_Save_IsCompressed), ptr = U32(G_Save_BufferPtr), size = U32(G_Save_BufferSize),
             offset = U32(G_Save_BufferOffset), net = U32(G_Save_NetSnapshot);
    U32(G_Save_IsCompressed) = 1;
    U32(G_Save_BufferPtr) = (uint32_t)(uintptr_t)g_state_buf;
    U32(G_Save_BufferSize) = STATE_BUF_SIZE; /* never grows: ReadWriteSaveData would free it */
    U32(G_Save_BufferOffset) = 0;
    U32(G_Save_NetSnapshot) = 0;
    call_cdecl(FN_ProcessSaveData, 2, 0, 0);
    uint32_t len = U32(G_Save_BufferOffset);
    U32(G_Save_IsCompressed) = compressed;
    U32(G_Save_BufferPtr) = ptr;
    U32(G_Save_BufferSize) = size;
    U32(G_Save_BufferOffset) = offset;
    U32(G_Save_NetSnapshot) = net;
    if (len > STATE_BUF_SIZE) {
        note("state: the blocks overran the buffer; IG2REC_STATE off");
        g_state = 0;
        return;
    }
    RecStateHead h = {g_tick, len};
    rec_write(&g_w, REC_STATE, &h, sizeof h, g_state_buf, len);
}

static void __cdecl on_net_advance_step(HookRegs *r)
{
    (void)r;
    if (g_autoplay_clear_demo && U32(G_SetUpViewMode) == 2) {
        U8(0x99c68eu) = 0;
        g_autoplay_clear_demo = 0;
        note("autoplay: the starmap is set up; demo mode off, an ordinary game from here");
    }
    EnterCriticalSection(&g_lock);
    g_tick++;
    g_phase = PHASE_STEP;
    write_tick();           /* the values the tick ran with, as in the original */
    write_heap();
    watch_mats("step (before)");
    note_fpu_control("step");
    note_dropped_orders();
    write_held();           /* the ground state this run's tick left */
    replay_on_step(g_tick); /* then the screen gets its own values back (and held state) */
    if (replay_held_applied()) { /* compare the next tick with what was put back */
        g_held_quiet = 1;
        write_held();
        g_held_quiet = 0;
    }
    if (g_snapshot_pending || (g_snapshot_every && (g_tick + g_snapshot_offset) % g_snapshot_every == 0)) {
        /* first: its side effects are part of what the next tick starts from; with an
           offset (a replay from a save) only on the recording's own snapshot ticks */
        if (!g_snapshot_offset || (g_snapshot_every && (g_tick + g_snapshot_offset) % g_snapshot_every == 0))
            write_state();
        write_snapshot();
        write_heap_copies();
        g_snapshot_pending = 0;
        flush_to_disk();
    } else if (g_tick % FLUSH_EVERY_TICKS == 0) {
        flush_to_disk();
    }
    if (g_copy_from && g_tick >= g_copy_from && g_tick <= g_copy_to)
        write_heap_copies(); /* IG2REC_COPY_FROM..TO: every tick, to find a field */
    if (g_battle_from && g_tick >= g_battle_from && g_tick <= g_battle_to)
        write_battle_copies(1); /* IG2REC_BATTLE_FROM..TO: every tick, the space battle */
    else
        write_battle_auto(); /* IG2REC_BATTLE: each new step of a running space battle */
    LeaveCriticalSection(&g_lock);
}

/* ---- installation ---- */

static void new_object(uint8_t site, uint32_t addr)
{
    if (!addr)
        return;
    replay_new_object(site, g_tick, (uint8_t *)(uintptr_t)addr, PLANET_OBJECT_SIZE);
    RecNewObject e = {g_tick, site, g_phase, 0, addr, PLANET_OBJECT_SIZE, U32(G_CRT_Holdrand)};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_NEW_OBJECT, &e, sizeof e, (const void *)(uintptr_t)addr, PLANET_OBJECT_SIZE);
    LeaveCriticalSection(&g_lock);
}
static void __cdecl on_new_tank(HookRegs *r) { new_object(NEW_OBJ_TANK, r->eax); }
static void __cdecl on_new_turret(HookRegs *r) { new_object(NEW_OBJ_TURRET, r->eax); }
static void __cdecl on_new_mine(HookRegs *r) { new_object(NEW_OBJ_MINE, r->eax); }
static void __cdecl on_new_loaded(HookRegs *r) { new_object(NEW_OBJ_LOADED, r->eax); }

static int readable(uint32_t addr, uint32_t n)
{
    MEMORY_BASIC_INFORMATION mi;
    if (addr < 0x10000u || addr + n < addr)
        return 0;
    if (VirtualQuery((const void *)(uintptr_t)addr, &mi, sizeof mi) != sizeof mi)
        return 0;
    return mi.state == 0x1000 && (mi.protect & 0xee) && !(mi.protect & 0x101) && addr + n <= mi.base + mi.region_size;
}

/* Two of the game's bugs make runs that play alike differ (ig2source docs/bugs.md);
   both recordings and replays remove them, so a replay can match its recording:
   - Leftover memory: the game uses fields of fresh heap blocks it never set (unset
     guard posts, particle records written into saves). Every block malloc and
     operator new hand out is zeroed first. calloc, realloc's grown tail, HeapAlloc
     called directly and the stack are not covered.
   - A move order for a space battle without objects: SpaceBattle_OrderMove reads the
     ship through the battle's object list, null once InitSpaceBattleData cleared it,
     and crashes. Such an order is dropped (counted, and noted at the next step). */
static volatile uint32_t g_dropped_orders;

void zero_block_thunk(void);
/* Returned to by the block allocator in place of __nh_malloc: eax = the block (or 0),
   [esp] = the size asked for (the caller pops it). Goes on at SITE_HeapAllocReturn. */
__asm__(".text\n"
        "_zero_block_thunk:\n"
        "  testl %eax, %eax\n"
        "  jz 1f\n"
        "  pushl %edi\n"
        "  pushl %ecx\n"
        "  pushl %eax\n"
        "  movl 12(%esp), %ecx\n"
        "  movl %eax, %edi\n"
        "  xorl %eax, %eax\n"
        "  cld\n"
        "  rep stosb\n"
        "  popl %eax\n"
        "  popl %ecx\n"
        "  popl %edi\n"
        "1:\n"
        "  pushl $0x661857\n"
        "  retl\n");

static void __cdecl on_heap_alloc(HookRegs *r)
{
    uint32_t *st = hook_stack(r);
    if (st[0] == SITE_HeapAllocReturn)
        st[0] = (uint32_t)(uintptr_t)zero_block_thunk;
}

void order_move_thunk(void);
/* Replaces SpaceBattle_OrderMove's first instruction (mov al,[0xad2564]); ecx = battle. */
__asm__(".text\n"
        "_order_move_thunk:\n"
        "  cmpl $0, 0xc20(%ecx)\n"
        "  jne 1f\n"
        "  lock incl _g_dropped_orders\n"
        "  retl $0x10\n"
        "1:\n"
        "  movb 0xad2564, %al\n"
        "  pushl $0x579875\n"
        "  retl\n");

static int guard_order_move(void)
{
    static const uint8_t expect[5] = {0xa0, 0x64, 0x25, 0xad, 0x00};
    uint8_t *site = (uint8_t *)(uintptr_t)SITE_SpaceBattle_OrderMove;
    uint32_t old;
    for (uint32_t i = 0; i < sizeof expect; i++)
        if (site[i] != expect[i])
            return 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    uint32_t rel = (uint32_t)(uintptr_t)order_move_thunk - (SITE_SpaceBattle_OrderMove + 5);
    site[0] = 0xe9;
    memcpy(site + 1, &rel, 4);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return 1;
}

static void note_dropped_orders(void)
{
    static uint32_t noted;
    uint32_t n = g_dropped_orders;
    if (n == noted)
        return;
    static char m[96];
    char *p = put_str(m, "space battle: dropped ");
    p = put_dec(p, n - noted, 1);
    p = put_str(p, " move order(s) for a battle without objects, tick ");
    p = put_dec(p, g_tick, 1);
    *p = 0;
    noted = n;
    note(m);
}

/* Debugging (IG2REC_TRACE_FROM / IG2REC_TRACE_TO, ticks): a note at every call of
   the terrain fit TransformCoordinate_ViewToGrid (0x408e20, from
   GrWar_UpdateUnitPosition) with its arguments, the x87 control word, the pass phase,
   the unit, the matrix it is about to overwrite, and a hash of the height grid used. */

uint32_t g_fit_ret; /* read by fit_exit_thunk */
static uint32_t g_fit_out;
void fit_exit_thunk(void);
__attribute__((used)) static void __cdecl on_terrain_fit_exit(void)
{
    watch_mats("a fit");
    static char m[200];
    char *p = put_str(m, "fit out: tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, " m");
    for (uint32_t i = 0; i < 9; i++) {
        p = put_str(p, " ");
        p = put_hex(p, U32(g_fit_out + i * 4));
    }
    *p = 0;
    note(m);
}
/* Returned to by the terrain fit when traced: logs its result, then goes back. */
__asm__(".text\n"
        "_fit_exit_thunk:\n"
        "  pushl %eax\n"
        "  pushal\n"
        "  calll _on_terrain_fit_exit\n"
        "  popal\n"
        "  movl _g_fit_ret, %eax\n"
        "  xchgl %eax, (%esp)\n"
        "  retl\n");

/* Debugging: a planet 92 unit whose matrix +0x40..+0x63 holds address a, or -1. */
static int32_t unit_mat_at(uint32_t a)
{
    uint32_t rec = G_PlanetGround + 92u * PLANET_GROUND_STRIDE_BYTES;
    uint32_t n = U32(rec + 0x180), arr = U32(rec + 0x330), flags = U32(rec + 0x188);
    for (uint32_t i = 0; arr && flags && i < n && i < 1024; i++)
        if (U8(flags + i) && a >= U32(arr + i * 4) + 0x40 && a < U32(arr + i * 4) + 0x64)
            return (int32_t)i;
    return -1;
}

static void note_mat_write(const char *what, uint32_t ret, uint32_t a)
{
    if (!g_trace_to || g_tick < g_trace_from || g_tick > g_trace_to)
        return;
    int32_t u = unit_mat_at(a);
    if (u < 0)
        return;
    static char m[120];
    char *p = put_str(m, "matw: ");
    p = put_str(p, what);
    p = put_str(p, " tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, " unit ");
    p = put_dec(p, (uint32_t)u, 1);
    p = put_str(p, " at +");
    p = put_hex(p, a - U32(U32(G_PlanetGround + 92u * PLANET_GROUND_STRIDE_BYTES + 0x330) + 4u * (uint32_t)u));
    p = put_str(p, " from ");
    p = put_hex(p, ret);
    *p = 0;
    note(m);
}

static void __cdecl on_vec_normalize(HookRegs *r)
{
    uint32_t *st = hook_stack(r);
    note_mat_write("normalize", st[0], st[1]);
}

static void __cdecl on_mat_multiply(HookRegs *r)
{
    uint32_t *st = hook_stack(r);
    note_mat_write("multiply", st[0], st[3]);
}

/* IG2REC_TRACE_FROM/TO: each screen frame of a space battle's leaving glide, the
   clock values it works from (the glide ends when the float clock is 4,000 ms past
   its float start). */
static void __cdecl on_battle_glide(HookRegs *r)
{
    if (!g_trace_to || g_tick < g_trace_from || g_tick > g_trace_to)
        return;
    uint32_t b = r->ecx;
    if (!U8(b + 0x2008) || !U8(b + 0x1d8e))
        return;
    static char m[200];
    char *p = put_str(m, "glide: tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, " frame ");
    p = put_dec(p, g_total_frames, 1);
    p = put_str(p, " clock ");
    p = put_dec(p, g_vclock, 1);
    p = put_str(p, " last draw ");
    p = put_dec(p, U32(b + 0x1de0), 1);
    p = put_str(p, " start ");
    p = put_hex(p, U32(b + 0x1d9c));
    *p = 0;
    note(m);
}

static void __cdecl on_terrain_fit(HookRegs *r)
{
    watch_mats("before a fit");
    if (!g_trace_to || g_tick < g_trace_from || g_tick > g_trace_to)
        return;
    uint32_t *st = hook_stack(r);
    uint32_t planet = st[4] + 1, out = st[5], unit = out - 0x40, index = 0xffff;
    if (planet < 200) {
        uint32_t rec = G_PlanetGround + planet * PLANET_GROUND_STRIDE_BYTES;
        uint32_t n = U32(rec + 0x180), arr = U32(rec + 0x330);
        for (uint32_t i = 0; arr && i < n && i < 1024; i++)
            if (U32(arr + i * 4) == unit) { index = i; break; }
    }
    uint16_t cw;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    uint32_t grid = 0, h = 0;
    if (planet < 200 && U32(0x8249d4u)) {
        grid = U32(0x8249d4u) + 0x5c4u + U8(0x96f6cbu + (planet - 1) * 0x188u) * 0x2714u + 0xdc8u;
        if (readable(grid, 5000))
            for (uint32_t i = 0; i < 5000; i += 4)
                h = (h ^ U32(grid + i)) * 16777619u;
    }
    static char m[300];
    char *p = put_str(m, "fit: tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, " phase ");
    p = put_dec(p, g_phase, 1);
    p = put_str(p, " cw ");
    p = put_hex(p, cw);
    p = put_str(p, " planet ");
    p = put_dec(p, planet, 1);
    p = put_str(p, " unit ");
    p = put_dec(p, index, 1);
    p = put_str(p, " x ");
    p = put_hex(p, st[1]);
    p = put_str(p, " y ");
    p = put_hex(p, st[2]);
    p = put_str(p, " a ");
    p = put_hex(p, st[3]);
    p = put_str(p, " grid ");
    p = put_hex(p, h);
    p = put_str(p, " base ");
    p = put_hex(p, planet < 200 && U32(0x8249d4u) ? U32(U32(0x8249d4u) + 0x84u + U8(0x96f6cbu + (planet - 1) * 0x188u) * 0x2714u) : 0);
    p = put_str(p, " size ");
    p = put_hex(p, U32(0x6aea8cu));
    p = put_str(p, " ");
    p = put_hex(p, U32(0x6aea90u));
    p = put_str(p, " m");
    for (uint32_t i = 0; i < 9; i++) {
        p = put_str(p, " ");
        p = put_hex(p, U32(out + i * 4));
    }
    *p = 0;
    note(m);
    g_fit_out = out;
    g_fit_ret = st[0];
    st[0] = (uint32_t)(uintptr_t)fit_exit_thunk;
}

static void write_stray(const RecStrayRead *e)
{
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_STRAY_READ, e, sizeof *e, 0, 0);
    LeaveCriticalSection(&g_lock);
}

/* STRAY_GUARD_POST: at 0x43a9d5 eax is the guard post, ecx the unit pointer array,
   ebp the planet's ground record. */
static void __cdecl on_guard_read(HookRegs *r)
{
    static uint32_t fake[PLANET_OBJECT_SIZE / 4], cell;
    uint32_t idx = r->eax, arr = r->ecx, planet = r->ebp;
    uint32_t n = U32(planet + 0x180), flags = U32(planet + 0x188);
    if (idx < n && flags && U8(flags + idx))
        return; /* a live unit: nothing left to chance */
    RecStrayRead e = {g_tick, STRAY_GUARD_POST, 0, idx, 0, 0};
    uint32_t ok;
    if (replay_stray_read(g_tick, STRAY_GUARD_POST, idx, &e.x, &e.y, &ok) && ok) {
        e.ok = 1;
        fake[0x1a0 / 4] = e.x;
        fake[0x1a4 / 4] = e.y;
        cell = (uint32_t)(uintptr_t)fake;
        r->ecx = (uint32_t)(uintptr_t)&cell - idx * 4u; /* [ecx + eax*4] is cell */
    } else {
        uint32_t at = arr + idx * 4u;
        if (readable(at, 4)) {
            uint32_t p = U32(at);
            if (readable(p + 0x1a0, 8)) {
                e.x = U32(p + 0x1a0);
                e.y = U32(p + 0x1a4);
                e.ok = 1;
            }
        }
    }
    write_stray(&e);
}

/* STRAY_MEMBERS: at 0x43a0d6 eax is the last member value read, esi the count read,
   ebp the enemy, ebx its index. */
static void __cdecl on_members_read(HookRegs *r)
{
    uint32_t enemy = r->ebp, count = r->esi;
    if (count <= U32(enemy + 0x190))
        return; /* inside the enemy's array */
    RecStrayRead e = {g_tick, STRAY_MEMBERS, 1, r->ebx, r->eax, count};
    uint32_t x, y, ok;
    if (replay_stray_read(g_tick, STRAY_MEMBERS, r->ebx, &x, &y, &ok) && ok && y == count)
        r->eax = e.x = x;
    write_stray(&e);
}

/* ---- pictures of the screen (IG2REC_SHOTS, format 11) ----
   At Screen_Flip, after the frame is drawn and before it is shown: when a screen has
   settled (IG2REC_SHOT_DELAY flips after the view changed and its switch and
   animations ended), IG2REC_SHOT_DELAY flips after a click or a key (at most one a
   second), and every IG2REC_SHOT_EVERY_MS, the back buffer is locked and copied
   (REC_SHOT). Stops for good at IG2REC_SHOT_MB. */
static int g_shots = 1, g_shot_input = 1;
static uint32_t g_shot_delay = 10, g_shot_every_ms;
static uint64_t g_shot_budget, g_shot_written;
static int32_t g_shot_view = -99;
static uint32_t g_shot_reason, g_shot_countdown, g_shot_last_ms, g_shot_input_ms;
static uint16_t *g_shot_raw, *g_shot_prev, *g_shot_packed;
static uint32_t g_shot_prev_w, g_shot_prev_h, g_shot_prev_bpp, g_shot_chain;
#define SHOT_BUF_BYTES (8u << 20) /* each buffer: up to 2048 x 1024 x 32 bits */

typedef int32_t(__stdcall *SurfLockFn)(uint32_t self, void *rect, uint8_t *desc, uint32_t flags, void *event);
typedef int32_t(__stdcall *SurfUnlockFn)(uint32_t self, void *rect);

static void take_shot(uint32_t reason)
{
    uint32_t surf = U32(G_pBackBufferSurface);
    if (!readable(surf, 4) || !readable(U32(surf), 0x84))
        return;
    if (!g_shot_raw) {
        g_shot_raw = (uint16_t *)VirtualAlloc(0, 3 * SHOT_BUF_BYTES + 0x10000, 0x3000, 4);
        if (!g_shot_raw) {
            note("shots: no buffer; IG2REC_SHOTS off");
            g_shots = 0;
            return;
        }
        g_shot_prev = g_shot_raw + SHOT_BUF_BYTES / 2;
        g_shot_packed = g_shot_prev + SHOT_BUF_BYTES / 2;
    }
    uint32_t vt = U32(surf);
    uint8_t desc[0x7c];
    memset(desc, 0, sizeof desc);
    *(uint32_t *)desc = sizeof desc;
    /* DDLOCK_WAIT | DDLOCK_READONLY */
    if (((SurfLockFn)(uintptr_t)U32(vt + 0x64))(surf, 0, desc, 0x11, 0) != 0)
        return;
    uint32_t h = *(uint32_t *)(desc + 8), w = *(uint32_t *)(desc + 0xc);
    int32_t pitch = *(int32_t *)(desc + 0x10);
    const uint8_t *bits = *(const uint8_t *const *)(desc + 0x24);
    uint32_t bpp = *(uint32_t *)(desc + 0x54);
    uint32_t n = w * h * (bpp / 16); /* words */
    int ok = bits && (bpp == 16 || bpp == 32) && w && h && w <= 4096 && h <= 4096 && n * 2 <= SHOT_BUF_BYTES;
    if (ok && bpp == 16)
        for (uint32_t y = 0; y < h; y++)
            memcpy(g_shot_raw + y * w, bits + (int32_t)y * pitch, w * 2);
    else if (ok) /* the low words of all pixels, then the high words */
        for (uint32_t y = 0, half = w * h; y < h; y++) {
            const uint16_t *src = (const uint16_t *)(bits + (int32_t)y * pitch);
            for (uint32_t x = 0; x < w; x++) {
                g_shot_raw[y * w + x] = src[2 * x];
                g_shot_raw[half + y * w + x] = src[2 * x + 1];
            }
        }
    ((SurfUnlockFn)(uintptr_t)U32(vt + 0x80))(surf, 0);
    if (!ok)
        return;
    uint16_t flags = bpp == 32 ? SHOT_PLANAR : 0;
    if (w == g_shot_prev_w && h == g_shot_prev_h && bpp == g_shot_prev_bpp && g_shot_chain < 63) {
        flags |= SHOT_DELTA; /* XOR with the previous picture: what stayed is 0 */
        for (uint32_t i = 0; i < n; i++) {
            uint16_t v = g_shot_raw[i];
            g_shot_raw[i] = (uint16_t)(v ^ g_shot_prev[i]);
            g_shot_prev[i] = v;
        }
        g_shot_chain++;
    } else {
        memcpy(g_shot_prev, g_shot_raw, n * 2);
        g_shot_prev_w = w;
        g_shot_prev_h = h;
        g_shot_prev_bpp = bpp;
        g_shot_chain = 0;
    }
    uint32_t words = rec_pack_words(g_shot_raw, n, g_shot_packed);
    RecShot e = {g_tick, g_frames, game_ms(), I32(G_CurrentViewMode), (uint16_t)w, (uint16_t)h, (uint8_t)bpp,
                 (uint8_t)reason, flags, *(uint32_t *)(desc + 0x58), *(uint32_t *)(desc + 0x5c),
                 *(uint32_t *)(desc + 0x60), words * 2};
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_SHOT, &e, sizeof e, g_shot_packed, words * 2);
    LeaveCriticalSection(&g_lock);
    g_shot_written += sizeof e + words * 2;
    if (g_shot_written >= g_shot_budget) {
        note("shots: IG2REC_SHOT_MB reached; no more pictures");
        g_shots = 0;
    }
}

/* log_input: a click or a key was let go */
static void shot_after_input(void)
{
    uint32_t now = game_ms();
    if (!g_shots || !g_shot_input || g_shot_reason || now - g_shot_input_ms < 1000)
        return;
    g_shot_input_ms = now;
    g_shot_reason = SHOT_INPUT;
    g_shot_countdown = g_shot_delay;
}

static void __cdecl on_screen_flip(HookRegs *r)
{
    (void)r;
    if (!g_shots)
        return;
    int32_t view = I32(G_CurrentViewMode);
    uint32_t now = game_ms();
    if (view != g_shot_view) {
        g_shot_view = view;
        g_shot_reason = SHOT_SCREEN;
        g_shot_countdown = g_shot_delay;
    }
    if (!g_shot_reason && g_shot_every_ms && now - g_shot_last_ms >= g_shot_every_ms) {
        g_shot_reason = SHOT_TIMER;
        g_shot_countdown = 0;
    }
    if (!g_shot_reason)
        return;
    if (g_shot_reason == SHOT_SCREEN && (U8(G_ViewSwitchPending) || U8(G_UI_AnimInProgress)))
        g_shot_countdown = g_shot_delay; /* not settled yet */
    else if (g_shot_countdown)
        g_shot_countdown--;
    else {
        uint32_t reason = g_shot_reason;
        g_shot_reason = 0;
        g_shot_last_ms = now;
        take_shot(reason);
    }
}

/* ---- sound function calls (IG2REC_SOUND, format 11) ---- */
static int g_log_sound = 1;

/* the length of the text at addr if it looks like a name (3..127 printable
   characters and a 0), else 0 */
static uint32_t text_at(uint32_t addr)
{
    if (addr < 0x10000u || !readable(addr, 1))
        return 0;
    uint32_t page_left = 0x1000u - (addr & 0xfffu);
    for (uint32_t i = 0; i < 128; i++) {
        if (i == page_left && !readable(addr + i, 1))
            return 0;
        uint8_t c = U8(addr + i);
        if (!c)
            return i >= 3 ? i : 0;
        if (c < 0x20 || c > 0x7e)
            return 0;
    }
    return 0;
}

static void log_sound(uint32_t fn, HookRegs *r)
{
    if (!g_log_sound)
        return;
    const uint32_t *st = hook_stack(r);
    RecSound e = {g_tick, g_frames, game_ms(), fn, st[0], r->ecx, r->edx, r->eax,
                  {st[1], st[2], st[3], st[4], st[5], st[6]}, (uint8_t)g_phase, 0xff, 0};
    uint32_t len = 0;
    for (uint8_t k = 0; k < 6 && !len; k++)
        if ((len = text_at(e.args[k])) != 0) {
            e.text_arg = k;
            e.text_len = (uint16_t)len;
        }
    EnterCriticalSection(&g_lock);
    rec_write(&g_w, REC_SOUND, &e, sizeof e, len ? (const void *)(uintptr_t)e.args[e.text_arg] : 0, len);
    LeaveCriticalSection(&g_lock);
}
#define SOUND_HOOK(name) \
    static void __cdecl on_##name(HookRegs *r) { log_sound(FN_##name, r); }
SOUND_HOOK(PlayMusicTrack)
SOUND_HOOK(PlaySoundEffect)
SOUND_HOOK(StopAllMusic)
SOUND_HOOK(PlayWavFile)
SOUND_HOOK(PlaySoundEffectFile)
SOUND_HOOK(PlayClickSound)
SOUND_HOOK(SoundEffect_Stop)
SOUND_HOOK(MessageVoice_Stop)
SOUND_HOOK(MessageVoice_Play)
SOUND_HOOK(StartSoundBufferPlayback)
SOUND_HOOK(PlayRaceSpeech)
SOUND_HOOK(SoundFile_Play)
SOUND_HOOK(Speech_PlayFile)
SOUND_HOOK(SpaceBattle_EmitExplosionFlash)
#undef SOUND_HOOK

static const HookSpec g_hooks[] = {
    {"GetRandom", FN_GetRandom, 9, {0x55, 0x8b, 0xec, 0x81, 0xec, 0xc8, 0x00, 0x00, 0x00}, on_get_random},
    {"Random_Range", FN_Random_Range, 6, {0x55, 0x8b, 0xec, 0x8b, 0x4d, 0x08}, on_random_range},
    {"InitRandomTable", FN_InitRandomTable, 5, {0x8b, 0x44, 0x24, 0x04, 0x56}, on_init_random_table},
    {"session done", SITE_SessionDone, 5, {0x8b, 0x4c, 0x24, 0x2c, 0x5f}, on_session_done}, /* mov ecx,[esp+2c]; pop edi */
    {"Net_AdvanceStep", FN_Net_AdvanceStep, 6, {0x64, 0xa1, 0x00, 0x00, 0x00, 0x00}, on_net_advance_step},
    {"Multiplayer_ProcessGameData", FN_Multiplayer_ProcessGameData, 8,
     {0x53, 0x55, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x14}, on_process_game_data},
    {"SingleStartGame", FN_SingleStartGame, 7, {0x6a, 0xff, 0x68, 0x15, 0x53, 0x67, 0x00}, on_single_start},
    {"MultiStartGame", FN_MultiStartGame, 5, {0x53, 0x8a, 0x5c, 0x24, 0x08}, on_multi_start},
    {"ProcessGameSaveLoad", FN_ProcessGameSaveLoad, 9, {0x55, 0x8b, 0xec, 0x81, 0xec, 0x14, 0x01, 0x00, 0x00},
     on_save_load},
    {"Multiplayer_SendData", FN_Multiplayer_SendData, 5, {0xa0, 0x82, 0xc5, 0x99, 0x00}, on_send_data},
    {"tick start", SITE_TickStart, 6, {0x8b, 0x15, 0x54, 0xc5, 0x99, 0x00}, on_tick_start},
    {"frame start", SITE_FrameStart, 6, {0x01, 0x3d, 0x58, 0xc5, 0x99, 0x00}, on_frame_start},
    {"main loop pass", SITE_MainLoopPass, 5, {0xa1, 0xb4, 0x89, 0xa0, 0x00}, on_main_loop_pass},
    {"step done", SITE_StepDone, 5, {0xa0, 0x34, 0x8c, 0xa0, 0x00}, on_step_done},
    {"SyncMultiplayerState", FN_SyncMultiplayerState, 6, {0x51, 0xa0, 0x81, 0xc5, 0x99, 0x00}, on_sync_state},
    {"fatal message", SITE_FatalMessage, 6, {0xff, 0x15, 0xc8, 0xe1, 0x67, 0x00}, on_fatal_message},
    {"GrWar_SetCameraTarget", FN_GrWar_SetCameraTarget, 5, {0x53, 0x55, 0x8b, 0xe9, 0x56}, on_set_camera_target},
    {"UpdatePlanetViewPosition", FN_UpdatePlanetViewPosition, 8, {0x83, 0xec, 0x08, 0xb8, 0x0b, 0x00, 0x00, 0x00},
     on_update_planet_view},
    {"MainWndProc", FN_MainWndProc, 5, {0x8b, 0x54, 0x24, 0x10, 0x53}, on_main_wnd_proc},
    {"Game_DrawFrame", FN_Game_DrawFrame, 6, {0x64, 0xa1, 0x00, 0x00, 0x00, 0x00}, on_draw_frame},
    {"Game_DrawFrame exit", SITE_DrawFrameExit, 5, {0x8b, 0x4c, 0x24, 0x48, 0x5d}, on_draw_frame_exit},
#define NEW_OBJ_SITE {0x8b, 0xf0, 0x83, 0xc4, 0x04, 0x3b, 0xf3} /* mov esi,eax; add esp,4; cmp esi,ebx */
    {"new tank", SITE_NewTank, 7, NEW_OBJ_SITE, on_new_tank},
    {"new turret", SITE_NewTurret, 7, NEW_OBJ_SITE, on_new_turret},
    {"new mine", SITE_NewMine, 7, NEW_OBJ_SITE, on_new_mine},
    {"new loaded ground object", SITE_NewLoaded, 7, NEW_OBJ_SITE, on_new_loaded},
    {"vector normalize", SITE_VectorNormalize, 8, {0x83, 0xec, 0x08, 0x56, 0x8b, 0x74, 0x24, 0x10}, on_vec_normalize},
    {"matrix multiply", SITE_Matrix3x3Multiply, 8, {0x8b, 0x44, 0x24, 0x04, 0x8b, 0x4c, 0x24, 0x08}, on_mat_multiply},
    {"terrain fit", SITE_TerrainFit, 6, {0x81, 0xec, 0xb4, 0x00, 0x00, 0x00}, on_terrain_fit},
    {"battle glide", SITE_SpaceBattleGlide, 6, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8}, on_battle_glide},
    {"heap block", SITE_HeapAllocBlock, 5, {0xa1, 0x68, 0x73, 0xc2, 0x00}, on_heap_alloc},
    {"enemy members read", SITE_EnemyMembersRead, 9, {0x99, 0xf7, 0xfe, 0x8b, 0x97, 0xa0, 0x01, 0x00, 0x00},
     on_members_read},
    {"guard post read", SITE_GuardPostRead, 15,
     {0x8b, 0x04, 0x81, 0x8b, 0x88, 0xa4, 0x01, 0x00, 0x00, 0x8b, 0x90, 0xa0, 0x01, 0x00, 0x00}, on_guard_read},
#undef NEW_OBJ_SITE
#define LCG_STEP {0xb8, 0xfd, 0x43, 0x03, 0x00} /* mov eax, 0x343fd */
    {"Planet_ResolveRevolt step 1", SITE_ResolveRevolt_S1, 5, LCG_STEP, on_revolt_s1},
    {"Planet_ResolveRevolt step 2", SITE_ResolveRevolt_S8a, 5, LCG_STEP, on_revolt_s8a},
    {"Planet_ResolveRevolt step 3", SITE_ResolveRevolt_S8b, 5, LCG_STEP, on_revolt_s8b},
    {"Planet_TryInfectWithVirus step 1", SITE_TryInfectVirus_S8a, 5, LCG_STEP, on_virus_s8a},
    {"Planet_TryInfectWithVirus step 2", SITE_TryInfectVirus_S8b, 5, LCG_STEP, on_virus_s8b},
    {"Random_WeightedPick step", SITE_WeightedPick, 5, LCG_STEP, on_weighted_pick},
#undef LCG_STEP
    {"Screen_Flip", SITE_ScreenFlipStart, 5, {0xa1, 0xb8, 0x07, 0x83, 0x00}, on_screen_flip},
#define PROLOGUE_ALIGN {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8} /* push ebp; mov ebp,esp; and esp,-8 */
#define SOUND_ON {0xa0, 0x10, 0xff, 0x6e, 0x00}            /* mov al,[g_SoundEnabled] */
    {"PlayMusicTrack", FN_PlayMusicTrack, 5, {0x56, 0x8b, 0x74, 0x24, 0x08}, on_PlayMusicTrack},
    {"PlaySoundEffect", FN_PlaySoundEffect, 6, PROLOGUE_ALIGN, on_PlaySoundEffect},
    {"StopAllMusic", FN_StopAllMusic, 5, {0xa0, 0x11, 0xff, 0x6e, 0x00}, on_StopAllMusic},
    {"PlayWavFile", FN_PlayWavFile, 5, SOUND_ON, on_PlayWavFile},
    {"PlaySoundEffectFile", FN_PlaySoundEffectFile, 6, PROLOGUE_ALIGN, on_PlaySoundEffectFile},
    {"PlayClickSound", FN_PlayClickSound, 6, {0x8b, 0x4c, 0x24, 0x04, 0x6a, 0x00}, on_PlayClickSound},
    {"SoundEffect_Stop", FN_SoundEffect_Stop, 5, SOUND_ON, on_SoundEffect_Stop},
    {"MessageVoice_Stop", FN_MessageVoice_Stop, 6, {0x51, 0xa1, 0x60, 0x2c, 0x6d, 0x00}, on_MessageVoice_Stop},
    {"MessageVoice_Play", FN_MessageVoice_Play, 10, {0x8b, 0x54, 0x24, 0x04, 0x81, 0xec, 0xfc, 0x03, 0x00, 0x00},
     on_MessageVoice_Play},
    {"StartSoundBufferPlayback", FN_StartSoundBufferPlayback, 5, {0x8b, 0x44, 0x24, 0x04, 0x56},
     on_StartSoundBufferPlayback},
    {"PlayRaceSpeech", FN_PlayRaceSpeech, 7, {0x8b, 0x54, 0x24, 0x04, 0x83, 0xec, 0x08}, on_PlayRaceSpeech},
    {"SoundFile_Play", FN_SoundFile_Play, 5, {0xa0, 0xd9, 0xf6, 0x81, 0x00}, on_SoundFile_Play},
    {"Speech_PlayFile", FN_Speech_PlayFile, 5, {0xa0, 0xd9, 0xf6, 0x81, 0x00}, on_Speech_PlayFile},
    {"SpaceBattle_EmitExplosionFlash", FN_SpaceBattle_EmitExplosionFlash, 5, {0x83, 0xec, 0x20, 0x53, 0x55}, on_SpaceBattle_EmitExplosionFlash},
#undef PROLOGUE_ALIGN
#undef SOUND_ON
};
#define HOOK_COUNT (sizeof g_hooks / sizeof g_hooks[0])

static uint32_t exe_timestamp(void)
{
    const uint8_t *base = (const uint8_t *)GetModuleHandleA(0);
    if ((uint32_t)(uintptr_t)base != IG2_IMAGE_BASE || base[0] != 'M' || base[1] != 'Z')
        return 0;
    const uint8_t *pe = base + *(const uint32_t *)(base + 0x3c);
    if (pe[0] != 'P' || pe[1] != 'E')
        return 0;
    return *(const uint32_t *)(pe + 8);
}

/* ---- crashes ---- */

/* The return addresses into ig2nt.exe's code found on the stack from esp up to the
   thread's stack base, each once, at most 40 (crash notes, IG2REC_STACK_TICK). */
static char *put_stack(char *p, uint32_t esp)
{
    const uint32_t *sp = (const uint32_t *)(uintptr_t)esp;
    uint32_t top; /* the thread's stack base, from its TEB: functions with big local
                     buffers (DrawText) put their return address far above esp */
    __asm__ volatile("movl %%fs:4, %0" : "=r"(top));
    int words = top > esp ? (int)((top - esp) / 4) : 96;
    uint32_t found[40]; /* each address once: stale frames in big buffers repeat */
    for (int i = 0, shown = 0; i < words && i < 16384 && shown < 40; i++) {
        uint32_t v = sp[i];
        const uint8_t *c = (const uint8_t *)(uintptr_t)v;
        /* inside ig2nt.exe's code, just after a call (e8 rel32, or ff /2 of 2, 3, 6
           or 7 bytes): the rest is data that only looks like an address */
        if (v >= 0x401006u && v < 0x67e000u &&
            (c[-5] == 0xe8 || (c[-2] == 0xff && (c[-1] & 0x38) == 0x10) ||
             (c[-3] == 0xff && (c[-2] & 0x38) == 0x10) || (c[-6] == 0xff && (c[-5] & 0x38) == 0x10) ||
             (c[-7] == 0xff && (c[-6] & 0x38) == 0x10))) {
            int k = 0;
            while (k < shown && found[k] != v)
                k++;
            if (k < shown)
                continue;
            found[shown++] = v;
            *p++ = ' ';
            p = put_hex(p, v);
        }
    }
    return p;
}

/* Notes the first few access violations and breakpoints (the game's assertion
   "Generate exception?" ends in int3) with the faulting address and the return
   addresses found on the stack, so a crash can be traced to its callers. The
   game's own handlers still run afterwards, except in a replay or an unattended
   autoplay game, which end on an access violation (see below). */
static long WINAPI on_exception(void *pointers)
{
    static uint32_t count;
    static char text[700];
    const uint32_t *rec = ((const uint32_t *const *)pointers)[0];
    const uint8_t *ctx = ((const uint8_t *const *)pointers)[1];
    uint32_t code = rec[0];
    if ((code != 0xc0000005u && code != 0x80000003u) || count >= 8)
        return 0; /* EXCEPTION_CONTINUE_SEARCH */
    count++;
    uint32_t eip = *(const uint32_t *)(ctx + 0xb8), esp = *(const uint32_t *)(ctx + 0xc4);
    char *p = put_str(text, "exception ");
    p = put_hex(p, code);
    p = put_str(p, " at ");
    p = put_hex(p, eip);
    if (code == 0xc0000005u) {
        p = put_str(p, rec[5] ? " writing " : " reading ");
        p = put_hex(p, rec[6]);
    }
    p = put_str(p, " in tick ");
    p = put_dec(p, g_tick, 1);
    p = put_str(p, "; stack:");
    p = put_stack(p, esp);
    *p = 0;
    EnterCriticalSection(&g_lock);
    note(text);
    flush_to_disk();
    LeaveCriticalSection(&g_lock);
    /* Nobody is at the keyboard in a replay or an unattended autoplay game: an access
       violation there ends in Wine's "unhandled exception" dialog, which waits for a
       click. End the game here instead (exit code 5), the note already on disk. */
    if (code == 0xc0000005u && (replay_running() || g_autoplay_drop_input))
        ExitProcess(5);
    return 0;
}

/* ---- fast replays ----
   The main loop runs one simulation tick per 50 ms of GetTickCount (and screen
   frames per 10 ms). A replay does not need real time, so the game's import slot
   for GetTickCount can point at a clock that runs g_speed times faster: ticks then
   come g_speed times as often, each still doing exactly what the script says. */
static int speed_up_clock(uint32_t speed)
{
    uint32_t *slot = (uint32_t *)(uintptr_t)IAT_GetTickCount, old;
    if (*slot != (uint32_t)(uintptr_t)GetTickCount)
        return 0; /* not (yet) the loader's GetTickCount: leave it alone */
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return 0;
    uint64_t freq;
    if (QueryPerformanceFrequency(&freq) && freq >= 1000 && (freq / 1000) >> 32 == 0 && QueryPerformanceCounter(&g_qpc_base))
        g_qpc_per_ms = (uint32_t)(freq / 1000);
    g_clock_base = g_clock_last = g_clock_start = GetTickCount();
    g_speed = speed;
    *slot = (uint32_t)(uintptr_t)fast_tick_count;
    VirtualProtect(slot, 4, old, &old);
    return 1;
}

/* Screen_Flip puts each finished frame on screen; under Wine that is most of a
   fast replay's time, and the main loop flips on every pass. During a replay the
   flip call goes through flip_thunk, which lets a flip through only every
   g_flip_every_ms of real time and otherwise reports DD_OK. Drawing still happens;
   only presenting is skipped, which the simulation never sees. */
static uint32_t g_flip_every_ms, g_last_flip;

__attribute__((used)) static int __cdecl flip_wanted(void)
{
    uint32_t now = real_elapsed_ms();
    if (now - g_last_flip < g_flip_every_ms)
        return 0;
    g_last_flip = now;
    return 1;
}

void flip_thunk(void);
/* Called in place of `push eax; mov ecx,[eax]; call [ecx+0x2c]` with Flip's other
   two arguments on the stack; eax = the surface. Returns like Flip (pops 8 bytes). */
__asm__(".text\n"
        "_flip_thunk:\n"
        "  pushl %eax\n"
        "  calll _flip_wanted\n"
        "  testl %eax, %eax\n"
        "  popl %eax\n"
        "  jz 1f\n"
        "  pushl 8(%esp)\n" /* flags */
        "  pushl 8(%esp)\n" /* target surface */
        "  pushl %eax\n"
        "  movl (%eax), %ecx\n"
        "  calll *0x2c(%ecx)\n"
        "  retl $8\n"
        "1:\n"
        "  xorl %eax, %eax\n"
        "  retl $8\n");

static int throttle_flips(uint32_t every_ms)
{
    static const uint8_t expect[6] = {0x50, 0x8b, 0x08, 0xff, 0x51, 0x2c};
    uint8_t *site = (uint8_t *)(uintptr_t)SITE_FlipCall;
    uint32_t old;
    for (uint32_t i = 0; i < sizeof expect; i++)
        if (site[i] != expect[i])
            return 0;
    if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    g_flip_every_ms = every_ms;
    uint32_t rel = (uint32_t)(uintptr_t)flip_thunk - (SITE_FlipCall + 5);
    site[0] = 0xe8;
    memcpy(site + 1, &rel, 4);
    site[5] = 0x90;
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    return 1;
}

/* Demo mode with nobody playing (IG2REC_AUTOPLAY=1 with the `demomode` switch).
   DemoMode_StartGame sets up 18 empires, the computer playing all but empire 1, starts
   the session (as the quick start, see quick_start_mode), and ends by starting the tutorial script demo.tut, which the retail game does not ship
   (the game stops on "File not found"). That last call is redirected to
   autoplay_start: it hands empire 1 to the computer too (the AI runs every empire whose
   controller is not 1, mi.c), starts no script, opens the starmap (the script would
   have chosen the screens; without it the game stays on the main menu). Once the
   starmap is set up, the tick hook clears g_DemoMode, with which screens load the
   demo's own models (vector\demo\, also not shipped); the main menu's own set-up
   and leave handlers still need it until then. From there it is an ordinary
   single-player game the computer plays. One more original bug needs a nudge: the
   18-empire start creates no fleets, and the starmap still reads fleet slot 1 (see
   autoplay_start). It has to come after
   InitializeGameSession, which asserts exactly one human player when it ends; empire 1
   was therefore set up as the player's empire (start-up bonuses for the difficulty).
   Nothing else changes. */
#define SITE_DemoStartScript 0x4ca1a7u   /* call Tutorial_StartScript("demo", 0) */
#define FN_Tutorial_StartScript 0x64f300u
#define G_EmpireController_1 0x992d35u   /* g_EmpireControllerType_Array[1] */
#define G_FleetCount_Autoplay 0x993a58u  /* g_FleetCount */
#define G_Fleets_Autoplay 0x999b70u      /* g_Fleets: 0x80-byte records, slot 0 unused */
#define G_MajorEmpireCount_Autoplay 0x6d2cf8u   /* g_MajorEmpireCount */
#define G_DiplomacyRelation_Autoplay 0x9fc175u  /* g_DiplomacyMatrix_RelationType */
#define G_EmpireDiscovery_Autoplay 0x96e78cu    /* g_EmpireDiscoveryMatrix: byte a * 19 + b */
#define G_MaxPlanets_Autoplay 0x6d2cf4u         /* g_MaxPlanets_Global */
#define G_PlanetRecords_Autoplay 0x96f520u      /* planet records, 0x188 bytes */

static int __cdecl autoplay_start(uint32_t a, uint32_t b)
{
    (void)a; (void)b;
    U8(G_EmpireController_1) = 2;
    g_autoplay_clear_demo = 1;       /* g_DemoMode off once the starmap is set up */
    if (U32(G_FleetCount_Autoplay) == 0) {
        /* No empire has a fleet yet, but the starmap's flag model always looks at fleet 1
           (Starmap_UpdateGlobeAndFlag), whose slot is uninitialised heap; its "owner" picks
           a race, and race 0 asserts (star3d.cpp 628), which ends the game. Mark the slot
           as a removed fleet would be; the first fleet built overwrites it. */
        uint32_t f1 = U32(G_Fleets_Autoplay) + 0x80;
        U8(f1 + 0x15) = 0xff;
        U8(f1 + 0x53) = 0x44;
    }
    if (env_int("IG2REC_WAR", 0)) {
        /* Every pair of major empires at war (g_DiplomacyMatrix_RelationType, 0x26-byte
           records from 0x9fc150 + 0x25, a * 19 + b), so that a computer-played game has
           battles. The port's checker does the same (IG2_AUTOPLAY_WAR). */
        int n = I32(G_MajorEmpireCount_Autoplay);
        for (int a = 1; a <= n; a++)
            for (int b = 1; b <= n; b++)
                if (a != b) {
                    U8(G_DiplomacyRelation_Autoplay + (uint32_t)(a * 19 + b) * 0x26u) = 1;
                    U8(G_EmpireDiscovery_Autoplay + (uint32_t)(a * 19 + b)) = 1;
                }
        /* and every major empire knows every planet (planet +0xd8 + empire * 2, what
           radar sets to 1): the computer only attacks planets and fleets it knows, and
           in demo-mode games the empires hardly explore */
        for (int p = 1; p <= I32(G_MaxPlanets_Autoplay); p++)
            for (int a = 1; a <= n; a++)
                I16(G_PlanetRecords_Autoplay + (uint32_t)p * 0x188u + 0xd8u + (uint32_t)a * 2u) = 1;
        note("autoplay: every pair of major empires starts at war and has met, every planet known (IG2REC_WAR)");
    }
    U32(G_RequestedViewMode) = 2;    /* the starmap, through the main loop's screen switch */
    return 0;
}

/* DemoMode_ShowModel (0x64e280) shows a model from vector\demo\ when g_DemoMode is set;
   Starmap_Enter calls it once on the way into the first starmap, before the flag can
   be cleared. With autoplay its first byte becomes `ret` (it takes no arguments). */
#define FN_DemoMode_ShowModel 0x64e280u
static const uint8_t g_show_model_bytes[] = {0x81, 0xec, 0xd8, 0x00, 0x00, 0x00, 0xb0, 0xc8};

static int make_ret(uint32_t fn, const uint8_t *expect, uint32_t n)
{
    uint8_t *p = (uint8_t *)(uintptr_t)fn;
    uint32_t old;
    for (uint32_t i = 0; i < n; i++)
        if (p[i] != expect[i])
            return 0;
    if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    p[0] = 0xc3;
    VirtualProtect(p, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 1);
    return 1;
}

/* DemoMode_StartGame calls InitializeGameSession(seed, 4, 0, 0). Mode 4 builds an empty
   galaxy: no empire owns a planet or a fleet (the demo script, not shipped, set the
   scene). Mode 0 with no race is the game's own quick start (main.c: it becomes mode 3,
   7 computer players, 80 planets, 50,000 money each, as the debug start's
   MainMenu_StartDebugGame does). The `push 4` becomes `push 0`. */
#define SITE_DemoSessionMode 0x4ca156u   /* 6a 04: push 4 (gameMode) */

static int quick_start_mode(void)
{
    uint8_t *p = (uint8_t *)(uintptr_t)SITE_DemoSessionMode;
    uint32_t old;
    if (p[0] != 0x6a || p[1] != 0x04 || !VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    p[1] = 0x00;
    VirtualProtect(p, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 2);
    return 1;
}

static int redirect_call(uint32_t site, uint32_t expected_target, const void *to)
{
    uint8_t *p = (uint8_t *)(uintptr_t)site;
    uint32_t rel, old;
    memcpy(&rel, p + 1, 4);
    if (p[0] != 0xe8 || site + 5 + rel != expected_target)
        return 0;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    rel = (uint32_t)(uintptr_t)to - (site + 5);
    memcpy(p + 1, &rel, 4);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return 1;
}

/* ---- replays: the colony selection preview ----
   A replay opens a colony screen one tick ahead of the recording (replay.c), so its
   scene can be built while the planet's ground groups still carry the selection
   flag (+0x188 & 8) with model pointers into a scene whose meshes are not in the
   resource list yet. Colony_UpdatePreviewObject then hands FindResource's 0 to
   Object_CreateScaled, which reads through it (slot 12 play, 2026-12-13: tick 35,226,
   planet 66; the original reached the preview a tick later, with its meshes loaded).
   The preview is drawn only; during a replay it waits for a frame where its mesh is
   loaded. */
typedef uint32_t(__cdecl *GameFn0)(void);
typedef uint32_t(__cdecl *GameFn1)(uint32_t);

static void __cdecl replay_update_preview(void)
{
    if (U32(G_Colony_SelectionKind) != 0) {
        uint32_t mesh = ((GameFn0)(uintptr_t)FN_Colony_GetPreviewModel)();
        if (mesh && !((GameFn1)(uintptr_t)FN_FindResource)(mesh))
            return;
    }
    ((GameFn0)(uintptr_t)FN_Colony_UpdatePreviewObject)();
}

/* ---- watchdog ----
   A diverged replay can loop for ever inside one tick (SimulateGroundBattle, slot 1
   play, 2026-12-11), where the pass-count stall check in replay.c never runs. With
   nobody at the keyboard (a replay, an unattended autoplay game), a thread ends the
   game when neither the tick nor the frame count has moved for WATCHDOG_S seconds. */
#define WATCHDOG_S 180u

static uint32_t WINAPI watchdog(void *arg)
{
    (void)arg;
    uint32_t last_tick = g_tick, last_frames = g_frames, still = 0;
    for (;;) {
        Sleep(5000);
        if (g_tick != last_tick || g_frames != last_frames) {
            last_tick = g_tick;
            last_frames = g_frames;
            still = 0;
            continue;
        }
        if ((still += 5) < WATCHDOG_S)
            continue;
        char m[120], *p = put_str(m, "watchdog: no tick or frame for 180 s in tick ");
        p = put_dec(p, g_tick, 1);
        p = put_str(p, ": ending the game");
        *p = 0;
        EnterCriticalSection(&g_lock);
        note(m);
        flush_to_disk();
        LeaveCriticalSection(&g_lock);
        ExitProcess(6);
    }
}

static void start(void)
{
    RecHeader h;
    char msg[200];
    int ok = 1;
    uint32_t timestamp = exe_timestamp();

    g_snapshot_every = (uint32_t)env_int("IG2REC_SNAPSHOT_EVERY", (int)g_snapshot_every);
    g_snapshot_offset = (uint32_t)env_int("IG2REC_SNAPSHOT_OFFSET", 0);
    g_state = env_int("IG2REC_STATE", 0);
    g_stack_fill = env_int("IG2REC_STACK_FILL", 0);
    g_copy_from = (uint32_t)env_int("IG2REC_COPY_FROM", 0);
    g_copy_to = (uint32_t)env_int("IG2REC_COPY_TO", 0);
    g_battle_from = (uint32_t)env_int("IG2REC_BATTLE_FROM", 0);
    g_battle_to = (uint32_t)env_int("IG2REC_BATTLE_TO", 0);
    g_battle_auto = env_int("IG2REC_BATTLE", 1);
    g_battle_budget = (uint64_t)(uint32_t)env_int("IG2REC_BATTLE_MB", 2048) << 20;
    g_heap_every = (uint32_t)env_int("IG2REC_HEAP_EVERY", (int)g_heap_every);
    g_stack_tick = (uint32_t)env_int("IG2REC_STACK_TICK", 0);
    g_trace_from = (uint32_t)env_int("IG2REC_TRACE_FROM", 0);
    if (GetEnvironmentVariableA("IG2REC_CONSOLE", g_console, sizeof g_console) >= sizeof g_console)
        g_console[0] = 0;
    g_console_tick = (uint32_t)env_int("IG2REC_CONSOLE_TICK", 2);
    g_console_slot = (uint32_t)env_int("IG2REC_CONSOLE_SAVE", 0);
    if (!GetEnvironmentVariableA("IG2REC_CONSOLE_NAME", g_console_name, sizeof g_console_name) ||
        g_console_name[sizeof g_console_name - 1])
        *put_str(g_console_name, "console") = 0;
    g_trace_to = (uint32_t)env_int("IG2REC_TRACE_TO", 0);
    {
        char buf[200];
        uint32_t n = GetEnvironmentVariableA("IG2REC_TRACE_TICKS", buf, sizeof buf), v = 0, any = 0;
        for (uint32_t i = 0; n && n < sizeof buf && i <= n; i++) {
            if (i < n && buf[i] >= '0' && buf[i] <= '9') {
                v = v * 10 + (uint32_t)(buf[i] - '0');
                any = 1;
            } else {
                if (any && g_n_trace_ticks < 16)
                    g_trace_ticks[g_n_trace_ticks++] = v;
                v = any = 0;
            }
        }
    }
    g_stack_caller = (uint32_t)env_int("IG2REC_STACK_CALLER", 0);
    g_max_bytes = (uint64_t)(uint32_t)env_int("IG2REC_MAX_MB", 8192) << 20;
    g_log_rng = env_int("IG2REC_RNG", 1) != 0;
    g_log_screen = env_int("IG2REC_SCREEN", 1) != 0;
    g_log_input = env_int("IG2REC_INPUT", 1) != 0;
    g_shots = env_int("IG2REC_SHOTS", 1) != 0;
    g_shot_input = env_int("IG2REC_SHOT_INPUT", 1) != 0;
    g_shot_delay = (uint32_t)env_int("IG2REC_SHOT_DELAY", 10);
    g_shot_every_ms = (uint32_t)env_int("IG2REC_SHOT_EVERY_MS", 0);
    g_shot_budget = (uint64_t)(uint32_t)env_int("IG2REC_SHOT_MB", 2048) << 20;
    g_log_sound = env_int("IG2REC_SOUND", 1) != 0;

    open_output();
    rec_init(&g_w, file_sink, 0, g_buf, sizeof g_buf);
    {
        char path[260];
        uint32_t n = GetEnvironmentVariableA("IG2REC_PROFILE", path, sizeof path);
        if (n > 0 && n < sizeof path)
            profile_start(path);
    }

    memcpy(h.magic, REC_MAGIC, 8);
    h.version = REC_VERSION;
    h.data_start = IG2_DATA_START;
    h.data_end = IG2_DATA_END;
    h.page_size = PAGE_SIZE;
    h.exe_timestamp = timestamp;
    h.start_ms = GetTickCount();
    h.snapshot_every = g_snapshot_every;
    h.flags = g_log_rng ? REC_FLAG_RNG : 0;

    if (timestamp != IG2_TIMESTAMP) {
        char *p = put_str(msg, "not the expected ig2nt.exe (PE timestamp ");
        p = put_hex(p, timestamp);
        *put_str(p, "): no hooks installed") = 0;
        ok = 0;
    } else {
        for (uint32_t i = 0; i < HOOK_COUNT; i++) {
            if (!hook_matches(&g_hooks[i])) {
                char *p = put_str(msg, "unexpected code at ");
                p = put_str(p, g_hooks[i].name);
                p = put_str(p, " 0x");
                p = put_hex(p, g_hooks[i].addr);
                *put_str(p, ": no hooks installed") = 0;
                ok = 0;
                break;
            }
        }
    }

    if (ok) {
        uint8_t *stubs = (uint8_t *)VirtualAlloc(0, HOOK_STUB_SIZE * HOOK_COUNT, MEM_COMMIT | MEM_RESERVE,
                                                 PAGE_EXECUTE_READWRITE);
        if (!stubs) {
            *put_str(msg, "VirtualAlloc failed: no hooks installed") = 0;
            ok = 0;
        } else {
            for (uint32_t i = 0; i < HOOK_COUNT && ok; i++) {
                if (!hook_install(&g_hooks[i], stubs + i * HOOK_STUB_SIZE)) {
                    char *p = put_str(msg, "failed to patch ");
                    *put_str(p, g_hooks[i].name) = 0;
                    ok = 0; /* earlier hooks stay: they are complete and harmless */
                }
            }
        }
    }
    if (ok) {
        h.flags |= REC_FLAG_HOOKED;
        if (!guard_order_move())
            note("space battle: SpaceBattle_OrderMove was not as expected; move orders are not guarded");
        AddVectoredExceptionHandler(1, on_exception);
        if (g_log_screen)
            g_shadow = (uint32_t *)VirtualAlloc(0, DATA_LEN, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        /* also used by replays (see my_peek_message), so patched even without input logging */
        g_real_get_message = (GetMessageFn)(uintptr_t)patch_import(IAT_GetMessageA, (const void *)my_get_message);
        g_real_peek_message = (PeekMessageFn)(uintptr_t)patch_import(IAT_PeekMessageA, (const void *)my_peek_message);
    }

    rec_write(&g_w, REC_HEADER, &h, sizeof h, 0, 0);
    if (ok && (!g_real_get_message || !g_real_peek_message))
        note("input: the GetMessageA/PeekMessageA import slots were not as expected; some input is not recorded");
    if (ok && g_log_screen && !g_shadow)
        note("screen writes: VirtualAlloc failed; not recorded");
    if (!ok) {
        note(msg);
    } else {
        char script[260];
        uint32_t n = GetEnvironmentVariableA("IG2REPLAY", script, sizeof script);
        if (n && n < sizeof script && !replay_load(script, note_now)) {
            /* A replay was asked for: the game must not run on as an ordinary game
               (2026-12-12: an old script was refused and the game played on its own). */
            note_now("replay: the script could not be used: ending the game");
            flush_to_disk();
            ExitProcess(7);
        }
        if (n && n < sizeof script) {
            CreateThread(0, 0, watchdog, 0, 0, 0);
            int speed = env_int("IG2REPLAY_SPEED", 1);
            if (!patch_import(IAT_FindWindowA, (const void *)my_find_window))
                note("replay: the FindWindowA import slot was not as expected; a second game "
                     "running at the same time will make this one quit");
            /* The replay's clock is installed at any speed: it also paces screen
               frames and ticks as recorded (replay_on_main_loop_clock). */
            if (speed < 1 || speed > 64)
                speed = 1;
            {
                char *p;
                if (speed_up_clock((uint32_t)speed)) {
                    /* The replay's clock follows the recording's from the first tick
                       on (replay_clock_follow) and never goes back: until then it runs
                       an hour of game time behind that tick's. */
                    uint32_t first = replay_first_ms();
                    if (first)
                        g_clock_start = g_clock_last = first - 3600000u;
                    p = put_str(msg, "replay: the game's clock runs ");
                    p = put_dec(p, (uint32_t)speed, 1);
                    *put_str(p, " times as fast as real time") = 0;
                } else {
                    *put_str(msg, "replay: cannot take over the clock (GetTickCount import slot not as expected); "
                                  "screen frames per tick will not follow the recording") = 0;
                }
                note(msg);
            }
            if (!redirect_call(SITE_ColonyScene_UpdatePreview, FN_Colony_UpdatePreviewObject,
                               (const void *)replay_update_preview))
                note("replay: Colony_UpdateScene's preview call is not as expected; not changed");
            int flip = env_int("IG2REPLAY_FLIP_MS", 50);
            if (flip > 0) {
                char *p = put_str(msg, "replay: ");
                if (throttle_flips((uint32_t)flip)) {
                    p = put_str(p, "the screen is updated every ");
                    *put_str(put_dec(p, (uint32_t)flip, 1), " ms") = 0;
                } else {
                    *put_str(p, "cannot throttle Screen_Flip (bytes not as expected)") = 0;
                }
                note(msg);
            }
            int peek = env_int("IG2REPLAY_PEEK_MS", 0);
            if (peek > 0 && g_real_peek_message) {
                g_peek_every_ms = (uint32_t)peek;
                char *p = put_str(msg, "replay: window messages checked every ");
                *put_str(put_dec(p, (uint32_t)peek, 1), " ms") = 0;
                note(msg);
            }
        } else if (env_int("IG2REC_AUTOPLAY", 0) &&
                   !(redirect_call(SITE_DemoStartScript, FN_Tutorial_StartScript, (const void *)autoplay_start) &&
                     make_ret(FN_DemoMode_ShowModel, g_show_model_bytes, sizeof g_show_model_bytes) &&
                     quick_start_mode())) {
            note("autoplay: DemoMode_StartGame's bytes are not as expected; not changed");
        } else if (env_int("IG2REC_AUTOPLAY", 0)) {
            g_autoplay_drop_input = !env_int("IG2REC_AUTOPLAY_INPUT", 0);
            if (g_autoplay_drop_input)
                CreateThread(0, 0, watchdog, 0, 0, 0);
        }
        if (!replay_loaded() && env_int("IG2REC_SPEED", 1) > 1) {
            /* A recording nobody plays (demo mode: every empire is the computer's) can run
               its clock faster too; with a player at the keyboard this would make the game
               unplayable. Several such games may run at once. */
            int speed = env_int("IG2REC_SPEED", 1);
            char *p;
            if (speed > 64)
                speed = 64;
            patch_import(IAT_FindWindowA, (const void *)my_find_window);
            p = put_str(msg, "recording: the game's clock runs ");
            if (speed_up_clock((uint32_t)speed))
                *put_str(put_str(put_dec(p, (uint32_t)speed, 1), " times as fast as real time"), "") = 0;
            else
                *put_str(msg, "recording: cannot take over the clock (GetTickCount import slot not as expected)") = 0;
            note(msg);
            int flip = env_int("IG2REC_FLIP_MS", 50);
            if (flip > 0 && throttle_flips((uint32_t)flip)) {
                p = put_str(msg, "recording: the screen is updated every ");
                *put_str(put_dec(p, (uint32_t)flip, 1), " ms") = 0;
                note(msg);
            }
        }
    }
    flush_to_disk();
}

int WINAPI DllMainCRTStartup(HANDLE module, uint32_t reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        InitializeCriticalSection(&g_lock);
        if (env_int("IG2REC_DISABLE", 0) == 0)
            start();
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_file != INVALID_HANDLE_VALUE) {
            EnterCriticalSection(&g_lock);
            flush_to_disk();
            CloseHandle(g_file);
            g_file = INVALID_HANDLE_VALUE;
            LeaveCriticalSection(&g_lock);
        }
    }
    return 1;
}
