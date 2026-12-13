#include "replay.h"
#include "ig2.h"
#include "record.h"
#include "win32.h"

typedef void(__thiscall *AddDataToBufferFn)(void *record, uint32_t size, const void *data);

#ifndef REPLAY_GAME_NEW /* the game's operator new and free (cdecl); the native test supplies its own */
#define REPLAY_GAME_NEW 0x662212u
#define REPLAY_GAME_FREE 0x6617ccu
#endif
typedef void *(__cdecl *GameNewFn)(uint32_t size);
typedef void(__cdecl *GameFreeFn)(void *p);
#ifndef REPLAY_ADD_DATA /* the native test supplies its own */
#define REPLAY_ADD_DATA FN_Multiplayer_AddDataToBuffer
#endif

static ReplayNoteFn g_note;
static uint8_t *g_script;
static const RplHeader *g_head;
static uint32_t *g_offsets; /* offset of each RplTick in g_script */
static uint32_t g_new_count, g_new_off, g_new_done; /* RplNewObject trailer, entries used */
static uint32_t g_stray_count, g_stray_off, g_stray_done; /* reads past lists, used */
static int g_stray_stopped;
static uint32_t g_stray_missed;
static int g_new_stopped;
static int g_started;
static int g_finished;
static uint32_t g_rand_after_tick; /* rand() state at the end of the last tick */
static int g_rand_saved;
static uint32_t g_start_tick; /* recorder tick count at the game start */
static uint32_t g_ticks_done;

/* Gates forced for the running tick, and the screen's own values to put back. */
static int g_forced;
static struct {
    int32_t view_mode, current_planet, speed, battle_speed;
    uint8_t paused, init_complete, anim;
} g_ui, g_set;

/* SetGameSpeed, the only writer of both, sets the battle multiplier with the
   simulation speed (single player: 1 -> 1, 4 -> 2, 16 -> 4). Ground battles and
   the colony's effect objects (Colony_TickBattleEffects) run that many times a
   tick, so it has to follow the recorded speed: a replay whose own screen had
   never changed the speed ticked one building blast where the original ticked
   four, and diverged at tick 46,246 of the slot 2 recording. */
static int32_t battle_speed_for(int32_t speed, int32_t current)
{
    switch (speed) {
    case 1: return 1;
    case 4: return 2;
    case 16: return 4;
    default: return current; /* not a single-player speed: leave it */
    }
}

static char *put_str(char *p, const char *s)
{
    while (*s)
        *p++ = *s++;
    return p;
}

static char *put_dec(char *p, uint32_t v)
{
    char tmp[10];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *p++ = tmp[--n];
    return p;
}

static void note2(const char *a, uint32_t v, const char *b)
{
    char msg[160];
    char *p = put_str(msg, "replay: ");
    p = put_str(p, a);
    p = put_dec(p, v);
    *put_str(p, b) = 0;
    g_note(msg);
}

int replay_load(const char *path, ReplayNoteFn note)
{
    static uint8_t chunk[4096];
    uint32_t size = 0, got, cap = 1u << 20;
    HANDLE f;

    g_note = note;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) {
        note("replay: cannot open the script named by IG2REPLAY");
        return 0;
    }
    g_script = (uint8_t *)VirtualAlloc(0, cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    while (g_script && ReadFile(f, chunk, sizeof chunk, &got, 0) && got) {
        if (size + got > cap) { /* grow by doubling; the old block is small enough to leak */
            uint8_t *bigger = (uint8_t *)VirtualAlloc(0, cap * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!bigger) {
                g_script = 0;
                break;
            }
            for (uint32_t i = 0; i < size; i++)
                bigger[i] = g_script[i];
            g_script = bigger;
            cap *= 2;
        }
        for (uint32_t i = 0; i < got; i++)
            g_script[size + i] = chunk[i];
        size += got;
    }
    CloseHandle(f);
    if (!g_script) {
        note("replay: out of memory reading the script");
        return 0;
    }

    g_head = (const RplHeader *)g_script;
    if (size < sizeof(RplHeader) || g_head->version != RPL_VERSION) {
        note("replay: not a replay script of this version");
        g_head = 0;
        return 0;
    }
    for (int i = 0; i < 8; i++) {
        if (g_head->magic[i] != RPL_MAGIC[i]) {
            note("replay: not a replay script");
            g_head = 0;
            return 0;
        }
    }
    g_offsets = (uint32_t *)VirtualAlloc(0, (g_head->n_ticks + 1) * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    uint32_t off = sizeof(RplHeader);
    for (uint32_t i = 0; g_offsets && i < g_head->n_ticks; i++) {
        if (off + sizeof(RplTick) > size)
            break;
        g_offsets[i] = off;
        const RplTick *t = (const RplTick *)(g_script + off);
        off += sizeof(RplTick) + t->cmd_len + t->n_streams * (uint32_t)sizeof(RplStream);
        for (uint32_t k = 0; k < t->n_writes && off + sizeof(RplWrite) <= size; k++)
            off += sizeof(RplWrite) + ((const RplWrite *)(g_script + off))->len;
        off += t->n_inputs * (uint32_t)sizeof(RplInput);
        off += t->n_frame_rands * 4u;
        off += t->n_passes * (uint32_t)sizeof(RplPass);
        for (uint32_t k = 0; k < t->n_held && off + sizeof(RplHeld) <= size; k++)
            off += sizeof(RplHeld) + ((const RplHeld *)(g_script + off))->size;
        if (off > size)
            break;
        if (i + 1 == g_head->n_ticks && off + 4 <= size) {
            g_new_count = *(const uint32_t *)(g_script + off);
            g_new_off = off + 4;
            uint32_t o = g_new_off;
            for (uint32_t k = 0; k < g_new_count && o + sizeof(RplNewObject) <= size; k++)
                o += sizeof(RplNewObject) + ((const RplNewObject *)(g_script + o))->size;
            if (o + 4 > size)
                break;
            g_stray_count = *(const uint32_t *)(g_script + o);
            g_stray_off = o + 4;
            if (g_stray_off + g_stray_count * sizeof(RplStrayRead) != size)
                break;
            note2("loaded a script of ", g_head->n_ticks, " ticks");
            note2("with ", g_new_count, " new ground objects");
            if (g_stray_count)
                note2("and ", g_stray_count, " reads past lists");
            return 1;
        }
    }
    if (g_head->n_ticks == 0 && off == size) {
        note("replay: the script has no ticks");
        return 1;
    }
    note("replay: the script is cut off or damaged");
    g_head = 0;
    return 0;
}

uint32_t replay_first_ms(void)
{
    for (uint32_t k = 0; g_head && k < g_head->n_ticks && k < 1000; k++) {
        const RplTick *e = (const RplTick *)(g_script + g_offsets[k]);
        if (e->has_gates && e->ms)
            return e->ms;
    }
    return 0;
}

int replay_loaded(void)
{
    return g_head != 0;
}

int replay_running(void)
{
    return g_started && !g_finished;
}

void replay_on_init_random_table(uint32_t *seed_arg)
{
    /* New games: every reseed before the first tick gets the recorded seed. */
    if (g_head && g_head->has_seed && !g_finished && g_ticks_done == 0)
        *seed_arg = g_head->seed;
}

void replay_on_game_start(uint32_t kind, uint32_t arg, uint32_t save_size, uint32_t save_hash, uint32_t tick)
{
    if (!g_head || g_started || kind != g_head->start_kind)
        return;
    if (kind == START_LOAD) {
        if (arg != g_head->start_arg) {
            note2("waiting: this load is not from slot ", g_head->start_arg, "");
            return;
        }
        if (save_size != g_head->save_size || save_hash != g_head->save_hash) {
            note2("not replaying: save slot ", arg, " is not the file the recording loaded");
            g_finished = 1;
            return;
        }
    }
    g_started = 1;
    g_start_tick = tick;
    note2("started at recorder tick ", tick, "");
    if (g_head->n_ticks == 0) {
        g_finished = 1;
        g_note("replay: finished (empty script)");
    }
}

static const RplTick *current_entry(uint32_t call)
{
    if (!replay_running() || call == 0 || call > g_head->n_ticks)
        return 0;
    return (const RplTick *)(g_script + g_offsets[call - 1]);
}

/* ---- screens ----
   The game updates the colony screen's 3D scene from simulation code whenever the
   tick's view is the colony screen of that planet (Building_FinishConstruction and
   about 130 other view checks). Forcing "colony view, planet P" into a tick while the
   replay's screen is something else reads a scene that does not exist. Screens
   also change simulation state when they open: entering the diplomacy screen
   stamps the diplomatic event records that ProcessDiplomacyAI reads later.
   So the replay opens the screens the recording had open, through the game's own
   switch (g_RequestedViewMode, as story events and starmap clicks do). The switch
   is requested in the tick before the recording shows the new screen; the message
   loop carries it out after that tick, so it lands between the same two ticks as
   in the recording. The enter and leave handlers (and image loading) call
   UpdateGameLogic, which runs ticks in the middle of a switch; in a fast replay
   that is hundreds of ticks per load, some of them with a half-built colony
   scene. So while a switch is requested or running (replay_switching) the
   recorder's fast clock keeps the main loop from running ticks until the new
   screen is built. (Stopping the clock instead hung the first switch: screen
   animations wait for the clock.) (Opening colony screens up to 60 ticks early
   instead left an open scene that the simulation, told "starmap", did not keep
   up to date: a 32x replay crashed drawing it at tick 21,028.) Only the ordinary screens are switched (starmap, colony,
   research, design, diplomacy, spy, trade, info, messages); options, menus and
   battle screens are left alone. */
#define SCREEN_LOOKAHEAD 0 /* ticks a colony screen opens early */
#define VIEW_STARMAP 2
#define VIEW_COLONY 3

static int ordinary_screen(int32_t view)
{
    return view >= VIEW_STARMAP && view <= 10;
}

/* The colony the screen should show from tick `call` on: the first colony view
   within the lookahead, while the recording stays on the starmap until then. */
static int32_t wanted_colony(uint32_t call)
{
    for (uint32_t k = 0; k <= SCREEN_LOOKAHEAD; k++) {
        const RplTick *e = current_entry(call + k);
        if (!e)
            break;
        if (!e->has_gates)
            continue;
        if (e->view_mode == VIEW_COLONY)
            return e->current_planet;
        if (e->view_mode != VIEW_STARMAP)
            break;
    }
    return 0;
}

/* Called at the start of tick `call`, with the screen's own values in place. */
static void follow_screens(uint32_t call)
{
    if (I32(G_RequestedViewMode) != 0 || U8(G_ViewSwitchPending) || U8(G_UI_AnimInProgress))
        return; /* a switch is already under way */
    int32_t view = I32(G_CurrentViewMode);
    if (!ordinary_screen(view))
        return;
    const RplTick *next = current_entry(call + 1);
    if (!next || !next->has_gates)
        return;
    int32_t want = next->view_mode, planet = 0;
    if (!ordinary_screen(want) || want == VIEW_STARMAP || want == VIEW_COLONY) {
        planet = wanted_colony(call + 1);
        want = planet > 0 ? VIEW_COLONY : VIEW_STARMAP;
    }
    if (want == VIEW_COLONY) {
        if (view == VIEW_COLONY && I32(G_CurrentPlanetID) == planet)
            return;
        I32(G_Starmap_TargetPlanetID) = planet;
        I32(G_RequestedViewMode) = VIEW_COLONY;
        note2("opening the colony screen of planet ", (uint32_t)planet, "");
    } else if (view != want) {
        I32(G_RequestedViewMode) = want;
        note2("switching to screen ", (uint32_t)want, "");
    }
}

static void restore_gates(void)
{
    if (!g_forced)
        return;
    /* Put the screen's values back unless the tick itself changed them. */
    if (I32(G_CurrentViewMode) == g_set.view_mode)
        I32(G_CurrentViewMode) = g_ui.view_mode;
    if (I32(G_CurrentPlanetID) == g_set.current_planet)
        I32(G_CurrentPlanetID) = g_ui.current_planet;
    if (I32(G_Game_SimulationSpeedMultiplier) == g_set.speed)
        I32(G_Game_SimulationSpeedMultiplier) = g_ui.speed;
    if (I32(G_BattleSpeedMultiplier) == g_set.battle_speed)
        I32(G_BattleSpeedMultiplier) = g_ui.battle_speed;
    if (U8(G_Game_Paused) == g_set.paused)
        U8(G_Game_Paused) = g_ui.paused;
    if (U8(G_Game_InitializationComplete) == g_set.init_complete)
        U8(G_Game_InitializationComplete) = g_ui.init_complete;
    if (U8(G_UI_AnimInProgress) == g_set.anim)
        U8(G_UI_AnimInProgress) = g_ui.anim;
    g_forced = 0;
}

/* Screen code reads the pause flag and speed too. The replay's screens get no keys,
   so in the frame where the player's key (or a click the replay does not hand over)
   changed them before the next tick, they get the recorded values (ui_frame). */
void replay_on_frame_start(uint32_t frames_done, uint32_t tick)
{
    restore_gates(); /* a tick that never reached Net_AdvanceStep */
    const RplTick *e = current_entry(tick + 1 - g_start_tick);
    if (!e || !e->has_gates || e->ui_frame != frames_done)
        return;
    U8(G_Game_Paused) = e->paused;
    I32(G_Game_SimulationSpeedMultiplier) = e->speed;
    I32(G_BattleSpeedMultiplier) = battle_speed_for(e->speed, I32(G_BattleSpeedMultiplier));
}

void replay_on_tick_start(uint32_t tick)
{
    restore_gates();
    if (!U8(G_Multiplayer_GameActiveFlag))
        return; /* no Net_AdvanceStep in this pass: not one of our ticks */
    const RplTick *e = current_entry(tick + 1 - g_start_tick);
    if (!e)
        return;
    follow_screens(tick + 1 - g_start_tick);
    /* Random streams the recording's screens drew from since the last tick: in a
       replay the screens do not follow the player's clicks, so the draws did not
       happen here; the tick starts from the recorded state instead. */
    const RplStream *st = (const RplStream *)((const uint8_t *)(e + 1) + e->cmd_len);
    for (uint32_t i = 0; i < e->n_streams; i++)
        if (st[i].stream < 21)
            U32(G_RandomTable + 4u * st[i].stream) = st[i].state;
    /* The C library's rand() state as the last tick left it: the replay's own screens
       call rand() as they draw, a different number of times each run, and when the
       recording's screens did not change it (no write below) the tick must start
       where the last one ended. Slot 2's space battle at tick 67,322 ended two ticks
       apart in two runs of the same script. */
    if (g_rand_saved)
        U32(G_CRT_Holdrand) = g_rand_after_tick;
    /* Simulation state the recording's screens wrote since the last tick. */
    const uint8_t *w = (const uint8_t *)(st + e->n_streams);
    for (uint32_t i = 0; i < e->n_writes; i++) {
        const RplWrite *wr = (const RplWrite *)w;
        const uint8_t *src = w + sizeof(RplWrite);
        if (wr->addr >= IG2_DATA_START && wr->addr + wr->len <= IG2_DATA_END)
            for (uint32_t k = 0; k < wr->len; k++)
                ((uint8_t *)(uintptr_t)wr->addr)[k] = src[k];
        w = src + wr->len;
    }
    if (!e->has_gates)
        return;
    if (e->ms)
        replay_clock_follow(e->ms);
    g_ui.view_mode = I32(G_CurrentViewMode);
    g_ui.current_planet = I32(G_CurrentPlanetID);
    g_ui.speed = I32(G_Game_SimulationSpeedMultiplier);
    g_ui.battle_speed = I32(G_BattleSpeedMultiplier);
    g_ui.paused = U8(G_Game_Paused);
    g_ui.init_complete = U8(G_Game_InitializationComplete);
    g_ui.anim = U8(G_UI_AnimInProgress);
    g_set.view_mode = e->view_mode;
    g_set.current_planet = e->current_planet;
    g_set.speed = e->speed;
    g_set.battle_speed = battle_speed_for(e->speed, g_ui.battle_speed);
    g_set.paused = e->paused;
    g_set.init_complete = e->init_complete;
    g_set.anim = e->anim;
    I32(G_CurrentViewMode) = g_set.view_mode;
    I32(G_CurrentPlanetID) = g_set.current_planet;
    I32(G_Game_SimulationSpeedMultiplier) = g_set.speed;
    I32(G_BattleSpeedMultiplier) = g_set.battle_speed;
    U8(G_Game_Paused) = g_set.paused;
    U8(G_Game_InitializationComplete) = g_set.init_complete;
    U8(G_UI_AnimInProgress) = g_set.anim;
    g_forced = 1;
}

/* Ground state held from the recording (RplTick.n_held): the latest bytes the
   recording wrote for every object, member array, path and building table, pointing
   into the script. All of it is put back at every step, so an object this run's tick
   changed and the recording's did not goes back too. Heap and stack addresses inside
   objects stay this run's; a member array or path whose length differs keeps this
   run's, with its count. */
static const RplInput *entry_inputs(const RplTick *e);
static const RplPass *entry_passes(const RplTick *e)
{
    return (const RplPass *)((const uint8_t *)(entry_inputs(e) + e->n_inputs) + 4u * e->n_frame_rands);
}
static uint32_t g_held_missing;
static int g_held_applied;
int replay_held_applied(void) { return g_held_applied; }
static const RplHeld *g_held_img[PLANET_GROUND_SLOTS][HELD_MAX_INDEX][3];
static const RplHeld *g_held_bld[PLANET_GROUND_SLOTS], *g_held_rec[PLANET_GROUND_SLOTS];
static uint8_t g_held_planet[PLANET_GROUND_SLOTS]; /* 1: something held there */
static int g_held_any;

static void copy_bytes(uint32_t dst, const uint8_t *src, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        ((uint8_t *)(uintptr_t)dst)[i] = src[i];
}

/* An object's bytes, without its heap and stack addresses. Its member and path
   counts are the recording's too; put_array then gives the arrays that length. */
static void put_object(const RplHeld *h, uint32_t obj)
{
    static const uint32_t skip[HELD_POINTER_COUNT] = HELD_POINTER_OFFSETS;
    uint32_t *dst = (uint32_t *)(uintptr_t)obj;
    const uint32_t *w = (const uint32_t *)(h + 1);
    for (uint32_t i = 0; i < PLANET_OBJECT_SIZE / 4; i++) {
        uint32_t off = 4u * i;
        int ptr = 0;
        for (uint32_t s = 0; s < HELD_POINTER_COUNT; s++)
            ptr |= skip[s] == off;
        if (!ptr)
            dst[i] = w[i];
    }
}

/* A member array (4 bytes each) or path (8 bytes each) the recording held. *count is
   the recording's count (put_object set it), old this run's before that. With the
   held bytes of that length they go in, into a new array of the game's own heap if
   the length changed; without them (the recording's array changed but was not
   written, or emptied) this run keeps its array and count. */
static void put_array(const RplHeld *h, uint32_t obj, uint32_t ptr_off, uint32_t count_off, uint32_t each,
                      int32_t old)
{
    int32_t n = I32(obj + count_off);
    uint32_t arr = U32(obj + ptr_off);
    if (n == old && n > 0 && h && h->size == each * (uint32_t)n && arr) {
        copy_bytes(arr, (const uint8_t *)(h + 1), h->size);
        return;
    }
    if (n == old)
        return;
    if (n <= 0) { /* the recording's emptied it: as the game does, keep the array */
        return;
    }
    if (!h || h->size != each * (uint32_t)n) {
        I32(obj + count_off) = old;
        return;
    }
    void *p = ((GameNewFn)(uintptr_t)REPLAY_GAME_NEW)(h->size);
    if (!p) {
        I32(obj + count_off) = old;
        return;
    }
    copy_bytes((uint32_t)(uintptr_t)p, (const uint8_t *)(h + 1), h->size);
    if (arr)
        ((GameFreeFn)(uintptr_t)REPLAY_GAME_FREE)((void *)(uintptr_t)arr);
    U32(obj + ptr_off) = (uint32_t)(uintptr_t)p;
}

static void apply_held(const RplTick *e)
{
    const uint8_t *p = (const uint8_t *)(entry_passes(e) + e->n_passes);
    for (uint32_t k = 0; k < e->n_held; k++) {
        const RplHeld *h = (const RplHeld *)p;
        p = (const uint8_t *)(h + 1) + h->size;
        if (h->kind == HELD_STREAMS) {
            for (uint32_t s = 0; s < 21 && 4u * s + 4 <= h->size; s++)
                U32(G_RandomTable + 4u * s) = ((const uint32_t *)(h + 1))[s];
            continue;
        }
        if (h->planet >= PLANET_GROUND_SLOTS)
            continue;
        g_held_planet[h->planet] = 1;
        g_held_any = 1;
        if (h->kind == HELD_BUILDINGS)
            g_held_bld[h->planet] = h;
        else if (h->kind == HELD_PLANET && h->size == HELD_PLANET_SIZE)
            g_held_rec[h->planet] = h;
        else if (h->index < HELD_MAX_INDEX && h->kind == HELD_GONE)
            g_held_img[h->planet][h->index][0] = g_held_img[h->planet][h->index][1] =
                g_held_img[h->planet][h->index][2] = 0;
        else if (h->index < HELD_MAX_INDEX && h->kind >= HELD_OBJECT && h->kind <= HELD_PATH)
            g_held_img[h->planet][h->index][h->kind - 1] = h;
    }
    for (uint32_t pl = 0; g_held_any && pl < PLANET_GROUND_SLOTS; pl++) {
        if (!g_held_planet[pl])
            continue;
        const RplHeld *b = g_held_bld[pl];
        uint32_t bld = U32(G_Planet_Buildings + 4u * pl);
        if (b && bld && U32(G_Planet_BuildingSlotsAlloc + 4u * pl) * 0x20u == b->size)
            copy_bytes(bld, (const uint8_t *)(b + 1), b->size);
        uint32_t base = G_PlanetGround + pl * PLANET_GROUND_STRIDE;
        if (g_held_rec[pl]) {
            const uint32_t *w = (const uint32_t *)(g_held_rec[pl] + 1);
            for (uint32_t off = HELD_PLANET_FROM; off < PLANET_GROUND_STRIDE_BYTES; off += 4) {
                uint32_t want = w[(off - HELD_PLANET_FROM) / 4], have = U32(base + off);
                if (off != 0x190 && off < 0x334)
                    continue;
                /* a heap address (a float this small the game does not use) means
                   nothing in this process: the loss list head (+0x8c4) is 0 here while
                   the recording's list exists, and putting its address back made the
                   next GrBattle_CountLoss walk the recording's heap (a crash at
                   0x413400 in a replay from a save) */
                (void)have;
                if (want >= 0x100000u && want < 0x30000000u)
                    continue;
                U32(base + off) = want;
            }
        }
        int32_t n = I32(base + 0x180);
        uint32_t flags = U32(base + 0x188), ptrs = U32(base + 0x330);
        for (uint32_t i = 0; i < HELD_MAX_INDEX; i++) {
            const RplHeld **img = g_held_img[pl][i];
            if (!img[0] && !img[1] && !img[2])
                continue;
            uint32_t obj = (flags && ptrs && (int32_t)i < n && U8(flags + i)) ? U32(ptrs + 4u * i) : 0;
            if (!obj) {
                if (g_held_missing++ < 3)
                    note2("held ground state for an object this run does not have, index ", i, "");
                continue;
            }
            int32_t old_members = I32(obj + 0x190), old_path = I32(obj + 0x22c), old_index = I32(obj + 0x230);
            if (img[0] && img[0]->size == PLANET_OBJECT_SIZE)
                put_object(img[0], obj);
            put_array(img[1], obj, 0x154, 0x190, 4, old_members);
            put_array(img[2], obj, 0x234, 0x22c, 8, old_path);
            if (I32(obj + 0x22c) == old_path && img[0] && I32(obj + 0x22c) != ((const int32_t *)(img[0] + 1))[0x22c / 4])
                I32(obj + 0x230) = old_index; /* kept this run's path: and its place on it */
        }
    }
}

void replay_on_step(uint32_t tick)
{
    /* The step's commands run with the screen's values: forcing the view and colony
       planet into them makes command handlers use screen data that does not exist
       (an assertion fails within a minute). The first replay matched the original
       in every draw and stream this way. */
    restore_gates();
    if (!replay_running())
        return;
    g_ticks_done = tick - g_start_tick;
    const RplTick *held = current_entry(g_ticks_done);
    if (held)
        apply_held(held);
    g_held_applied = held && g_held_any;
    if (g_ticks_done > g_head->n_ticks) {
        g_finished = 1;
        note2("finished after ", g_head->n_ticks, " ticks; the game goes on by itself");
    }
}

int replay_needs_messages(void)
{
    return replay_running() &&
           (I32(G_RequestedViewMode) != 0 || U8(G_ViewSwitchPending) || U8(G_UI_AnimInProgress));
}

int replay_switching(void)
{
    /* A requested switch starts only once no screen animation runs; until then the
       game goes on ticking (screen 6 animates for 26 ticks before the game's own
       switch to a colony at slot 2's tick 71,596, and waiting for it hung). */
    return replay_running() &&
           ((I32(G_RequestedViewMode) > 0 && !U8(G_UI_AnimInProgress)) || U8(G_ViewSwitchPending));
}

/* Screen frames per tick are part of what a replay must repeat: screen code runs
   in them (ColonyView_Tick ticks the colony's g_Colony_EffectList there), so a
   tick preceded by other frames than in the recording can diverge.
   MainGameLoop_Update runs screen frames while the clock is more than 10 ms past
   G_UI_CurrentRenderTick (each adds 10), then ticks while it is more than 50 ms
   past G_UI_LastRenderTick (each adds 50), after clamping both to 500 ms behind.
   Setting the two right after it reads the clock makes a pass run exactly the
   frames still owed (at most 49 a pass) and then exactly one tick.
   While a screen switch is under way no tick runs: the switch's enter and leave
   handlers call UpdateGameLogic, which would otherwise run ticks with a half-built
   screen. Frames still run then (at least one a pass), since screen transitions
   advance in them; these count towards the next tick's frames. */
#define MAX_FRAMES_PER_PASS 49
static uint32_t g_pass_call, g_pass_at, g_pass_left; /* recorded pass being followed */
static int g_pass_loaded;
static uint32_t g_timed_call, g_timed_at = 0xffffffffu; /* the recorded pass whose clock was set */

static const RplInput *entry_inputs(const RplTick *e)
{
    const uint8_t *w = (const uint8_t *)(e + 1) + e->cmd_len + e->n_streams * sizeof(RplStream);
    for (uint32_t i = 0; i < e->n_writes; i++)
        w += sizeof(RplWrite) + ((const RplWrite *)w)->len;
    return (const RplInput *)w;
}

/* Recorded input messages of the entry being worked towards: g_in_next is the first not yet
   handed over; g_in_ready while the current pass waits for the message loop. */
static uint32_t g_in_call, g_in_next;
static int g_in_ready;
static int32_t g_click_x = -1, g_click_y = -1; /* cell of the last recorded message taken */
static uint32_t g_in_taken; /* pass_frames of a message just taken, 0 if none */
static uint32_t g_click_rand, g_click_has_rand; /* rand() a taken message landed troops with */
static int32_t g_click_px, g_click_py, g_click_has_point;

static const RplInput *pending_input(uint32_t call)
{
    const RplTick *e = current_entry(call);
    if (!e)
        return 0;
    if (call != g_in_call) {
        g_in_call = call;
        g_in_next = 0;
    }
    return g_in_next < e->n_inputs ? entry_inputs(e) + g_in_next : 0;
}

int replay_take_input(int remove, uint32_t *message, uint32_t *wparam, uint32_t *lparam)
{
    if (!g_in_ready || !replay_running())
        return 0;
    const RplInput *in = pending_input(g_in_call);
    if (!in) {
        g_in_ready = 0;
        return 0;
    }
    *message = in->message;
    *wparam = in->wparam;
    *lparam = in->lparam;
    if (remove) {
        g_in_next++;
        /* the next pass's clock read decides about the next one, unless the recording
           took it in this same pass (same_pass) */
        const RplInput *next = pending_input(g_in_call);
        g_in_ready = next && next->same_pass;
        g_in_taken = in->pass_frames ? in->pass_frames : 1;
        g_click_x = in->cell_x;
        g_click_y = in->cell_y;
        g_click_has_rand = in->has_rand;
        g_click_rand = in->rand;
        g_click_has_point = in->has_point;
        g_click_px = in->point_x;
        g_click_py = in->point_y;
    }
    return 1;
}

int replay_stray_read(uint32_t tick, uint32_t site, uint32_t index, uint32_t *x, uint32_t *y, uint32_t *ok)
{
    if (!g_head || !g_started || g_finished || g_stray_stopped || g_stray_done >= g_stray_count)
        return 0;
    const RplStrayRead *e = (const RplStrayRead *)(g_script + g_stray_off) + g_stray_done;
    while (e->tick + g_start_tick < tick) { /* reads the recording made and this run did not */
        if (g_stray_missed++ < 3)
            note2("the recording read past a list where this run did not, read ", g_stray_done, "");
        if (++g_stray_done >= g_stray_count)
            return 0;
        e++;
    }
    if (e->tick + g_start_tick != tick || e->site != site || e->index != index) {
        if (g_stray_missed++ < 3)
            note2("a read past a list the recording did not make, before its read ", g_stray_done,
                  "; this run's memory is used");
        return 0;
    }
    g_stray_done++;
    *x = e->x;
    *y = e->y;
    *ok = e->ok;
    return 1;
}

void replay_new_object(uint8_t site, uint32_t tick, uint8_t *obj, uint32_t size)
{
    if (!g_head || !g_started || g_finished || g_new_stopped || g_new_done >= g_new_count)
        return;
    const RplNewObject *e = (const RplNewObject *)(g_script + g_new_off);
    /* a replay from a save: the load makes the saved ground objects (site 4), which the
       recording, that never loaded, did not; they are not the recording's to copy */
    if (site == 4 && e->site != 4)
        return;
    if (e->site != site || e->size != size) {
        note2("new ground objects part from the recording's at object ", g_new_done, "; not copying more");
        g_new_stopped = 1;
        return;
    }
    if (e->tick + g_start_tick != tick)
        note2("a new ground object in another tick than the recording's, object ", g_new_done, "");
    U32(G_CRT_Holdrand) = e->rand;
    const uint8_t *src = (const uint8_t *)(e + 1);
    for (uint32_t i = 0; i < size; i++)
        obj[i] = src[i];
    g_new_off += sizeof(RplNewObject) + e->size;
    g_new_done++;
}

int replay_frame_rand(uint32_t frame, uint32_t tick, uint32_t *state)
{
    const RplTick *e = current_entry(tick + 1 - g_start_tick);
    if (!e || frame >= e->n_frame_rands)
        return 0;
    const uint8_t *p = (const uint8_t *)(entry_inputs(e) + e->n_inputs) + 4u * frame;
    *state = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    return 1;
}

int replay_click_point(int32_t *x, int32_t *y)
{
    if (!replay_running() || !g_click_has_point)
        return 0;
    g_click_has_point = 0;
    *x = g_click_px;
    *y = g_click_py;
    return 1;
}

int replay_click_rand(uint32_t *state)
{
    if (!replay_running() || !g_click_has_rand)
        return 0;
    g_click_has_rand = 0;
    *state = g_click_rand;
    return 1;
}

int replay_click_cell(int32_t *x, int32_t *y)
{
    if (!replay_running() || g_click_x < 0 || g_click_y < 0)
        return 0;
    *x = g_click_x;
    *y = g_click_y;
    return 1;
}

/* Passes since the last tick started: a replay whose ticks stop says what the
   screens were doing. */
static uint32_t g_passes_without_tick, g_stall_tick;
#define GIVE_UP_PASSES 200000u

/* Passes after the script's last tick before the game is ended. Nothing after it is
   compared, and a recording that ends with the player quitting has no later tick: the
   game went on to the main menu and its intro video (2,000 passes took minutes there). */
#define DONE_PASSES 2u

int replay_gave_up(void)
{
    if (!replay_running())
        return 0;
    if (g_passes_without_tick >= GIVE_UP_PASSES)
        return 1;
    return g_ticks_done >= g_head->n_ticks && g_passes_without_tick >= DONE_PASSES;
}

static void note_stall(uint32_t tick)
{
    char m[200], *p = put_str(m, "replay: no tick for 20000 passes after recorder tick ");
    p = put_dec(p, tick);
    p = put_str(p, ": view ");
    p = put_dec(p, (uint32_t)I32(G_CurrentViewMode));
    p = put_str(p, " planet ");
    p = put_dec(p, (uint32_t)I32(G_CurrentPlanetID));
    p = put_str(p, " requested ");
    p = put_dec(p, (uint32_t)I32(G_RequestedViewMode));
    p = put_str(p, " target ");
    p = put_dec(p, (uint32_t)I32(G_Starmap_TargetPlanetID));
    p = put_str(p, " switch pending ");
    p = put_dec(p, U8(G_ViewSwitchPending));
    p = put_str(p, " animating ");
    p = put_dec(p, U8(G_UI_AnimInProgress));
    p = put_str(p, " paused ");
    p = put_dec(p, U8(G_Game_Paused));
    *p = 0;
    g_note(m);
}

void replay_on_main_loop_clock(uint32_t now, uint32_t frames_done, uint32_t tick)
{
    if (!replay_running())
        return;
    if (tick != g_stall_tick) {
        g_stall_tick = tick;
        g_passes_without_tick = 0;
    } else if (++g_passes_without_tick == 20000) {
        note_stall(tick);
    } else if (g_passes_without_tick == GIVE_UP_PASSES) {
        g_note("replay: no tick for 200000 passes: ending the game");
    }
    if (g_passes_without_tick == DONE_PASSES && g_ticks_done >= g_head->n_ticks)
        note2("ran all ", g_head->n_ticks, " ticks of the script: ending the game");
    const RplTick *e = current_entry(tick + 1 - g_start_tick);
    if (!e)
        return;
    uint32_t want = e->has_gates ? e->frames : 5;
    uint32_t owed = want > frames_done ? want - frames_done : 0;
    uint32_t run = owed > MAX_FRAMES_PER_PASS ? MAX_FRAMES_PER_PASS : owed;
    int tick_now = run == owed;
    /* The recording's passes for this tick (version 14), one per main-loop pass: its
       frames, then the tick in the pass that ran it. A pass that only took messages
       is skipped (the input code below makes its own). Frames this run is behind or
       ahead of the recording are made up in the tick's pass. When the passes run out
       before the tick could run (a screen switch held it), the pacing below goes on
       as without them. */
    uint32_t call = tick + 1 - g_start_tick;
    const RplPass *rp = 0;
    if (e->n_passes) {
        if (call != g_pass_call) {
            g_pass_call = call;
            g_pass_at = 0;
            g_pass_loaded = 0;
        }
        const RplPass *ps = entry_passes(e);
        while (g_pass_at < e->n_passes) {
            if (!g_pass_loaded) {
                g_pass_left = ps[g_pass_at].frames;
                g_pass_loaded = 1;
            }
            if (g_pass_left || ps[g_pass_at].ticks)
                break;
            g_pass_at++;
            g_pass_loaded = 0;
        }
        if (g_pass_at < e->n_passes) {
            rp = &ps[g_pass_at];
            /* the recording's clock at this pass (version 15), once per pass */
            if (rp->ms != RPL_PASS_NO_MS && e->has_gates && e->ms &&
                (g_timed_call != call || g_timed_at != g_pass_at)) {
                g_timed_call = call;
                g_timed_at = g_pass_at;
                now = replay_clock_hold(e->ms + (uint32_t)(int32_t)rp->ms);
            }
            /* frames this run already ran past the recording's (the first tick after a
               load counts the loading screen's) are not owed again */
            if (g_pass_left > owed)
                g_pass_left = owed;
            run = rp->ticks ? owed : g_pass_left;
            if (run > MAX_FRAMES_PER_PASS)
                run = MAX_FRAMES_PER_PASS;
            tick_now = rp->ticks && run == owed;
        }
    }
    /* A tick the recording ran during a screen animation (anim) runs during the
       replay's switch too: entering a colony for a ground battle on the player's own
       planet waits for ticks (slot 2's ticks 71,596-71,621), and holding them hung. */
    if (replay_switching() && !(e->has_gates && e->anim)) {
        tick_now = 0;
        if (run == 0)
            run = 1; /* screen transitions (sliding panels) advance only in frames */
    }
    /* The pass after the message loop took a recorded message runs the frames the
       game's passes ran in real time on that screen (pass_frames): screens see the
       message only after the pass's frames (the colony screen lands troops then).
       pass_frames 255 caps nothing: the pass runs the rest of the frames and the tick,
       as the original's did when its clock read came just before the tick's. */
    if (rp)
        g_in_taken = 0; /* the recorded passes say how many frames the next pass runs */
    if (g_in_taken) {
        if (run > g_in_taken) {
            run = g_in_taken;
            tick_now = tick_now && run == owed;
        }
        g_in_taken = 0;
    }
    /* A recorded input message due after the frames run so far: stop the frames there, and
       run nothing (no tick either) until the message loop has taken it. */
    g_in_ready = 0;
    const RplInput *in = pending_input(tick + 1 - g_start_tick);
    if (in && in->frame <= frames_done) {
        run = 0;
        tick_now = 0;
        g_in_ready = 1;
    } else if (in && in->frame - frames_done <= run) {
        run = in->frame - frames_done;
        tick_now = 0;
    }
    /* During a switch the game skips its message pump until the switch is done, and
       the switch needs frames: holding the frames for a due message left both waiting
       until one of Wine's own messages came, a different number of passes each run. */
    if (run == 0 && replay_switching() && !(e->has_gates && e->anim))
        run = 1;
    if (rp) { /* what of the recorded pass this one ran */
        g_pass_left = run >= g_pass_left ? 0 : g_pass_left - run;
        if (tick_now || (!rp->ticks && g_pass_left == 0)) {
            g_pass_at++;
            g_pass_loaded = 0;
        }
    }
    I32(G_UI_CurrentRenderTick) = (int32_t)(now - 10 * run - 1);
    I32(G_UI_LastRenderTick) = (int32_t)(now - (tick_now ? 51 : 50));
}

void replay_on_step_done(void)
{
    restore_gates(); /* nothing left to do unless Net_AdvanceStep was skipped */
    if (!replay_running())
        return;
    g_rand_after_tick = U32(G_CRT_Holdrand);
    g_rand_saved = 1;
    /* When the main loop is behind (fast replays) it runs several ticks in one
       pass, but screens switch only between passes. If a switch is waiting, end
       the pass after this tick (the loop runs ticks while the clock is more than
       50 ms ahead of G_UI_LastRenderTick), so the next tick runs with the screen
       the recording had; otherwise a tick can update a colony scene that is not
       built yet (seen at 16x: SetObjectFlags from Building_FinishConstruction). */
    if (I32(G_RequestedViewMode) > 0 || U8(G_ViewSwitchPending) || U8(G_UI_AnimInProgress))
        I32(G_UI_LastRenderTick) = I32(G_CurrentTickCount) - 50;
}

void replay_on_send_data(uint32_t tick)
{
    const RplTick *e = current_entry(tick - g_start_tick);
    if (!e)
        return;
    I16(G_Multiplayer_DataLength) = 0; /* drop whatever the screens queued */
    if (e->cmd_len)
        ((AddDataToBufferFn)(uintptr_t)REPLAY_ADD_DATA)((void *)(uintptr_t)G_Multiplayer_DataRecord,
                                                                      e->cmd_len, e + 1);
}
