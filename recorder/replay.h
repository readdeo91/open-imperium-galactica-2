/* Replayer: feeds a recording back into the original game.
 *
 * tools/ig2rec.py script REC -o FILE turns a recording into a replay script. With
 * IG2REPLAY=FILE set, the recorder DLL also:
 *   - gives InitRandomTable the recorded seed until the first tick (new games);
 *   - starts at the game start the script names (a new single-player game, or loading
 *     the same save slot, whose file must have the recorded size and hash);
 *   - at the start of every simulation tick gives the tick the recorded pause flag,
 *     speed, screen, colony planet and start-up/animation flags, and puts the screen's
 *     own values back when the tick reaches Net_AdvanceStep (before the commands),
 *     unless the simulation changed them;
 *   - opens the screens the recording had open, between the same two ticks, since the simulation updates the colony scene and
 *     opening a screen can change simulation state;
 *   - replaces the commands of every step with the recorded ones (commands from the
 *     player's own clicks are dropped while the script lasts);
 *   - runs the recorded main-loop passes (frames, then the tick) before every tick,
 *     and holds ticks during screen switches (replay_on_main_loop_clock);
 *   - gives a tick the recorded state of every random stream that screen code drew
 *     from before it, and the simulation state screen code wrote before it (screens
 *     are not driven by the player's clicks in a replay);
 *   - ignores the player's own mouse and keyboard (the recorder drops those messages),
 *     and hands the game the recorded mouse messages of the screens where clicks
 *     change simulation state without a command, at the screen frame the recording
 *     read them (RplInput).
 * The run is recorded as usual, so `ig2rec.py diff` can compare it with the original.
 */
#ifndef IG2REC_REPLAY_H
#define IG2REC_REPLAY_H

#include <stdint.h>

#define RPL_MAGIC "IG2RPL01"
#define RPL_VERSION 15

#pragma pack(push, 1)
typedef struct {
    char magic[8];
    uint32_t version;
    uint32_t start_kind; /* START_* */
    uint32_t start_arg;  /* START_LOAD: save slot */
    uint32_t save_size;  /* START_LOAD: the save file the recording loaded */
    uint32_t save_hash;
    uint32_t has_seed;   /* new game: force this seed */
    uint32_t seed;
    uint32_t n_ticks;
} RplHeader;

typedef struct {
    uint8_t has_gates; /* 0: the recording has no TICK_START for this tick */
    uint8_t paused;
    uint8_t init_complete;
    uint8_t anim;
    int32_t view_mode;
    int32_t current_planet;
    int32_t speed;
    uint16_t cmd_len; /* command bytes that follow */
    uint16_t frames;  /* screen frames (10 ms UI steps) the recording ran before this tick (version 2) */
    uint8_t n_streams; /* RplStream entries that follow the command bytes (version 3) */
    uint16_t n_writes; /* RplWrite entries that follow the streams (version 4) */
    uint16_t ui_frame; /* the player's key or click changed pause/speed to this tick's values
                          in this screen frame before it (1 = the first); RPL_NO_UI_FRAME if not
                          (version 5) */
    uint8_t n_inputs;  /* RplInput entries that follow the writes (version 6) */
    uint8_t n_frame_rands; /* uint32 rand() states that follow the inputs, one per screen
                              frame before this tick (version 10): the original's drawing
                              calls rand() between frames and a replay's does not (it
                              leaves the state as it found it), so each frame starts from
                              the recorded state instead. Slot 1 f5 play, 2026-12-11: a
                              projectile hit at tick 125,086 in the replay where the
                              original's unit picked a target. */
    uint16_t n_held; /* RplHeld entries, each followed by its bytes, after the passes
                        (version 12): ground state the recording's tick left, put back at
                        the step (record.h, RecHeld) */
    uint16_t n_passes; /* RplPass entries after the frame rand() states (version 14): the
                          recording's main-loop passes from the one after the last tick's
                          to the one that ran this tick; 0 when the recording's group was
                          not whole (the replayer then paces the tick itself) */
    uint32_t ms; /* the recording's game clock at this tick start (version 15; 0: not
                    recorded). The replay's clock follows it (replay_clock_follow):
                    screens keep times as floats, so their absolute value matters. The
                    space battle's exit glide stores the clock in a float (64 ms steps
                    at 2^29 ms) and ended up to two ticks apart in two replays that
                    started their clocks from real time (slot 2, tick 88,975). */
} RplTick;
/* One main-loop pass of the recording (record.h, RecPass): the frames it ran, then the
   ticks. Screen code runs per frame (the colony scene update clears unit flags,
   advances landing drops, recomputes +0x150) and per pass, so a replay that grouped
   the same frames into other passes ran that code on the other side of a step (slot 6,
   2026-12-12: 8 ticks of 7,284 left other ground state, and one run drew differently
   at tick 4,345). The replayer runs these passes as recorded. */
typedef struct {
    uint8_t frames;
    uint8_t ticks;
    uint8_t inputs; /* input messages the recording took just before it */
    int16_t ms;     /* its clock read, from the tick's start clock (version 15);
                       RPL_PASS_NO_MS if not known. The game draws once a pass, after its
                       frames and tick, and screens time things from the clock then: the
                       replay holds its clock at this value for the pass. */
} RplPass;
#define RPL_PASS_NO_MS (-32768)
#define RPL_NO_UI_FRAME 0xffffu

/* A random stream that screen code drew from since the previous tick (the spy
   screen's EstimateSpyEvadeChance makes thousands of stream 0 draws when the player
   picks a mission): the state the recording's tick started with. */
typedef struct {
    uint8_t stream;
    uint32_t state;
} RplStream;

/* Simulation state that screen code wrote before this tick (the diplomacy screen
   clears an event's flag when the player reads the AI's message, and the AI sends
   no new message to the player while it is set): len bytes follow. The script
   carries only writes to the ranges tools/ig2rec.py lists in SCREEN_SIM_RANGES. */
typedef struct {
    uint32_t addr;
    uint16_t len;
} RplWrite;
/* A recorded input message from before this tick on a screen where clicks change
   simulation state without a command (on the colony screen a right-click lands the
   troops waiting in orbit): the replay hands it to the game's message loop after
   `frame` screen frames, as the recording read it. tools/ig2rec.py's
   INJECT_MOUSE_VIEWS lists the screens. The pass after the message loop took it
   runs at most pass_frames frames (version 7): screens see the message only after
   those, and the original's passes ran 1 frame on the colony screen, 2 on the
   space battle's. 255: the pass that took it ran the rest of the frames and the
   tick, so screens saw it after the tick.
   cell_x, cell_y (version 8): on the colony screen, the map cell under the mouse in
   the recording (g_Colony_MouseCellX/Y at the next tick start); -1 elsewhere. The
   cell comes from a 3D pick that a replay does not repeat exactly (at slot 2's tick
   86,900 the same mouse position picked a point 3 units off, one row over), so troops
   that a click lands go to this cell.
   same_pass (version 9): 1 when the recording took this message in the same pass as
   the one before it (same frame, same clock reading). The game's message loop takes
   every queued message before the screens run, so the replay hands such a group over
   in one pass: at slot 2's tick 93,837 a press and the mouse move right after it came
   in one pass, and the colony screen took the press with the mouse already moved.
   has_rand, rand (version 10): when this message landed troops in the recording, the
   C library's rand() state they landed with (the recorder's landing note). The
   landing gives each unit its height from rand(), and the replay's screens call
   rand() a different number of times before it: at the slot 1 f5 play's tick 124,950
   the troops landed with another state, came down at another time, and a unit group
   formed at tick 125,135 in the original came later in the replay.
   has_point, point_x, point_y (version 10): the scene point under the mouse the
   troops landed at (g_Colony_MousePointX/Y); the replay's 3D pick gives another, and
   the units are placed from it. */
typedef struct {
    uint16_t frame;
    uint32_t message;
    uint32_t wparam;
    uint32_t lparam;
    uint8_t pass_frames;
    int16_t cell_x;
    int16_t cell_y;
    uint8_t same_pass;
    uint8_t has_rand;
    uint32_t rand;
    uint8_t has_point;
    int32_t point_x; /* g_Colony_MousePointX/Y the troops landed at (version 10) */
    int32_t point_y;
} RplInput;
#pragma pack(pop)

typedef void (*ReplayNoteFn)(const char *text);

/* Loads the script; returns 0 and reports through note on failure. */
int replay_load(const char *path, ReplayNoteFn note);
int replay_loaded(void);
int replay_running(void);

/* Hook points; tick is the recorder's count of Net_AdvanceStep calls so far. */
void replay_on_init_random_table(uint32_t *seed_arg);
void replay_on_game_start(uint32_t kind, uint32_t arg, uint32_t save_size, uint32_t save_hash, uint32_t tick);
/* A screen frame starts; frames_done counts it (frames since the last tick start). */
void replay_on_frame_start(uint32_t frames_done, uint32_t tick);
void replay_on_tick_start(uint32_t tick);
void replay_on_step(uint32_t tick); /* Net_AdvanceStep entry, after the tick count went up */
void replay_on_step_done(void);     /* the tick pass's Net_AdvanceStep has returned */
void replay_on_send_data(uint32_t tick);
/* 1 while a replay is switching screens (requested or running): no tick then runs,
   so none runs with a half-built screen. */
int replay_switching(void);
/* Provided by the recorder (ig2rec.c): from now on the replay's game clock reads ms
   at this point and goes on 10 ms a screen frame; it never goes back (if it is
   already past ms it waits for the frames to catch up). */
void replay_clock_follow(uint32_t ms);
/* The recording's clock at the script's first tick that has it; 0 if none. */
uint32_t replay_first_ms(void);
/* Provided by the recorder: hold the replay's clock at ms (never going back) for the
   pass that starts now; returns the clock. */
uint32_t replay_clock_hold(uint32_t ms);
/* The main loop has just read the clock (MainGameLoop_Update): sets its two
   timers so that this pass runs the screen frames still owed before the next
   recorded tick, then that tick if none are left. frames_done: screen frames
   since the last tick start; tick: the recorder's tick count. */
void replay_on_main_loop_clock(uint32_t now, uint32_t frames_done, uint32_t tick);
/* The message hooks ask for a recorded input message that is due now (the pass ran no frames
   so that the message loop can take it): returns 1 and fills message, wparam and
   lparam; remove takes it (GetMessageA, or PeekMessageA with PM_REMOVE). */
int replay_take_input(int remove, uint32_t *message, uint32_t *wparam, uint32_t *lparam);
/* The recorded colony map cell of the last recorded message taken (cell_x, cell_y):
   returns 0 when there is none. */
int replay_click_cell(int32_t *x, int32_t *y);
int replay_click_rand(uint32_t *state); /* once per landing message taken */
int replay_click_point(int32_t *x, int32_t *y);
/* After the ticks (version 11): u32 count, then count RplNewObject entries, each
   followed by its bytes: every planet ground object the recording allocated after
   the script's game start, in order. */
#pragma pack(push, 1)
typedef struct {
    uint32_t tick; /* the recording's tick count, relative to the script's start */
    uint8_t site;  /* NEW_OBJ_* */
    uint16_t size;
    uint32_t rand; /* rand() state: the replayer sets it (the constructor draws from it) */
} RplNewObject;
#pragma pack(pop)
#pragma pack(push, 1)
typedef struct {
    uint8_t kind; /* HELD_* */
    uint16_t planet;
    uint16_t index;
    uint16_t size;
} RplHeld;
#pragma pack(pop)
/* At a new ground object: copies the next recorded object's bytes into it when its
   site matches (the fields its constructor leaves unset then hold what the original's
   had); notes and stops at the first mismatch. */
/* After the new ground objects (version 13): u32 count, then RplStrayRead entries,
   record.h's RecStrayRead reads in order. */
typedef struct {
    uint32_t tick; /* as RplNewObject.tick */
    uint16_t site;
    uint16_t ok;
    uint32_t index;
    uint32_t x, y;
} RplStrayRead;
/* 1 with the recording's values when the replay has the next read past a list for
   this tick, site and index (the replay's own memory is not read then) */
int replay_stray_read(uint32_t tick, uint32_t site, uint32_t index, uint32_t *x, uint32_t *y, uint32_t *ok);
/* 1 when the last step put held ground state back */
int replay_held_applied(void);
void replay_new_object(uint8_t site, uint32_t tick, uint8_t *obj, uint32_t size);
int replay_frame_rand(uint32_t frame, uint32_t tick, uint32_t *state); /* frame: 0-based since the tick */
/* 1 once a replay has run 200,000 passes without a tick: it will not tick again, and
   the recorder ends the game rather than record the screens for ever. */
int replay_gave_up(void);
/* 1 while a screen switch or animation runs: the game carries those out through its own
   window messages, so the recorder must not hold back PeekMessage then (how many passes
   a switch took followed real time, and each pass moves the replay's clock). */
int replay_needs_messages(void);

#endif
