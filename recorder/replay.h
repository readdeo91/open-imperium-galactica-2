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
 *   - opens the screens the recording had open, between the same two ticks (colony
 *     screens a little early), since the simulation updates the colony scene and
 *     opening a screen can change simulation state;
 *   - replaces the commands of every step with the recorded ones (commands from the
 *     player's own clicks are dropped while the script lasts).
 * The run is recorded as usual, so `ig2rec.py diff` can compare it with the original.
 */
#ifndef IG2REC_REPLAY_H
#define IG2REC_REPLAY_H

#include <stdint.h>

#define RPL_MAGIC "IG2RPL01"
#define RPL_VERSION 1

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
    uint16_t pad;
} RplTick;
#pragma pack(pop)

typedef void (*ReplayNoteFn)(const char *text);

/* Loads the script; returns 0 and reports through note on failure. */
int replay_load(const char *path, ReplayNoteFn note);
int replay_loaded(void);
int replay_running(void);

/* Hook points; tick is the recorder's count of Net_AdvanceStep calls so far. */
void replay_on_init_random_table(uint32_t *seed_arg);
void replay_on_game_start(uint32_t kind, uint32_t arg, uint32_t save_size, uint32_t save_hash, uint32_t tick);
void replay_on_frame_start(void);
void replay_on_tick_start(uint32_t tick);
void replay_on_step(uint32_t tick); /* Net_AdvanceStep entry, after the tick count went up */
void replay_on_step_done(void);     /* the tick pass's Net_AdvanceStep has returned */
void replay_on_send_data(uint32_t tick);
/* 1 while a replay is switching screens (requested or running): the recorder
   then keeps the main loop from running ticks, so none runs with a half-built screen. */
int replay_switching(void);

#endif
