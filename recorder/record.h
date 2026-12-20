/* Recording file format, shared by the recorder DLL and the native tests.
 *
 * A recording is a sequence of records, little-endian, no padding:
 *
 *     u16 type   u16 flags (0)   u32 payload length   payload
 *
 * tools/ig2rec.py reads the same layout; keep the two in step and bump
 * REC_VERSION when a payload changes.
 */
#ifndef IG2REC_RECORD_H
#define IG2REC_RECORD_H

#include <stdint.h>

#define REC_MAGIC "IG2REC01"
#define REC_VERSION 11 /* 2: TICK_START records, draw phases, load starts with the save file's hash
                       3: screen writes, input messages, command origins, clock in TICK_START
                       4: FRAME_RAND (the C library's rand() state at each frame and tick start);
                          landing notes give it too
                       5: SAVE, PASS, SCREEN_STATE, HEAP; screen state in INPUT
                       6: NEW_OBJECT (a ground object's bytes as allocated)
                       7: HELD (ground state that changed in a tick)
                       8: STRAY_READ (what reads past the end of a list gave)
                       9: STATE (the game's save blocks with a snapshot, IG2REC_STATE);
                          HEAP_LOSSES and HEAP_PROXIMITY copies
                      10: HEAP_BATTLE_WINGS; every space battle copied (IG2REC_BATTLE)
                      11: SHOT (pictures of the screen), SOUND (sound function calls) */

enum {
    REC_HEADER = 1,     /* RecHeader, always first */
    REC_SEED = 2,       /* RecSeed: InitRandomTable(seed) was called */
    REC_GAME_START = 3, /* RecGameStart: SingleStartGame / MultiStartGame / a save is loaded */
    REC_COMMANDS = 4,   /* RecCommandsHead + len bytes: one machine's commands for one step */
    REC_RNG = 5,        /* RecRng: one random draw, before it changes the stream */
    REC_TICK = 6,       /* RecTickHead + n_changed RecPage: state when Net_AdvanceStep is entered */
    REC_SNAPSHOT = 7,   /* RecSnapshotHead + len bytes: raw copy of the .data section */
    REC_NOTE = 8,       /* text: a message from the recorder (errors, hook problems) */
    REC_TICK_START = 9, /* RecTickStart: the values a simulation tick is about to use */
    REC_SCREEN_WRITES = 10, /* RecScreenWritesHead + runs: .data bytes changed between ticks (version 3) */
    REC_INPUT = 11,         /* RecInput: a window message the game took from its queue (version 3) */
    REC_COMMAND_ORIGIN = 12, /* RecCommandOrigin: SyncMultiplayerState was called (version 3) */
    REC_FRAME_RAND = 13,     /* RecFrameRandHead + n u32: rand() states before a tick (version 4) */
    REC_SAVE = 14,           /* RecSave: the game wrote a save file (version 5) */
    REC_PASS = 15,           /* RecPass: one main-loop pass that did something (version 5) */
    REC_SCREEN_STATE = 16,   /* RecScreenState: the screen or a switch changed (version 5) */
    REC_HEAP = 17,           /* RecHeapHead + n RecHeapItem: heap objects that changed (version 5) */
    REC_HEAP_COPY = 18,      /* RecHeapItem + the object's bytes: a raw copy, with each snapshot (version 5) */
    REC_NEW_OBJECT = 19,     /* RecNewObject + the bytes: a ground object just allocated (version 6) */
    REC_HELD = 20,           /* RecHeld + the bytes: ground state that changed this tick (version 7) */
    REC_STRAY_READ = 21,     /* RecStrayRead: what a read past a list gave (version 8) */
    REC_STATE = 22,          /* RecStateHead + len bytes: ProcessSaveData's blocks (version 9) */
    REC_SHOT = 23,           /* RecShot + packed pixels: a picture of the screen (version 11) */
    REC_SOUND = 24           /* RecSound + text: a call of a sound function (version 11) */
};

enum { REC_FLAG_RNG = 1, REC_FLAG_HOOKED = 2 };
/* RNG_INLINE: a copy of the generator step compiled into another function
   (Planet_ResolveRevolt, Planet_TryInfectWithVirus). RNG_WEIGHTED_PICK: the step
   inside Random_WeightedPick (lo = weight, hi = running total). For both, caller is
   the return address of the function that contains the step and file_ptr is the
   address of the step itself. */
enum { RNG_GET_RANDOM = 1, RNG_RANDOM_RANGE = 2, RNG_INLINE = 3, RNG_WEIGHTED_PICK = 4 };
enum { START_SINGLE = 1, START_MULTI = 2, START_LOAD = 3 };

/* Where a draw happened (RecRng.phase): in the 10 ms screen-frame part of
   MainGameLoop_Update, in a 50 ms simulation tick, or in Net_AdvanceStep (which
   applies the step's commands) and whatever follows it. */
enum { PHASE_OTHER = 0, PHASE_FRAME = 1, PHASE_TICK = 2, PHASE_STEP = 3 };

#define REC_RNG_STREAMS 21 /* g_RandomTable[0..20] */

#pragma pack(push, 1)
typedef struct {
    char magic[8];
    uint32_t version;
    uint32_t data_start; /* first byte of the hashed range (.data) */
    uint32_t data_end;   /* one past the last byte */
    uint32_t page_size;
    uint32_t exe_timestamp; /* PE TimeDateStamp of the running exe */
    uint32_t start_ms;      /* GetTickCount at start-up */
    uint32_t snapshot_every; /* ticks between snapshots, 0 = only at game start */
    uint32_t flags;          /* REC_FLAG_* */
} RecHeader;

typedef struct {
    uint32_t seed;
    uint32_t caller; /* return address */
} RecSeed;

typedef struct {
    uint32_t kind; /* START_* */
    uint32_t caller;
    uint32_t arg;       /* first stack argument; START_LOAD: the save slot */
    uint32_t save_size; /* START_LOAD: size of saves\save<slot>.sav, else 0 (version 2) */
    uint32_t save_hash; /* START_LOAD: rec_hash_bytes of the file, else 0 (version 2) */
} RecGameStart;

typedef struct {
    int32_t obj_step; /* step of the full-data object (ECX + 0) */
    int32_t rec_step; /* step stored in the data record (+0) */
    int16_t sender;   /* empire that sent the commands */
    uint16_t len;     /* bytes of command data that follow */
    int32_t net_step; /* g_Net_Step when the data was applied */
} RecCommandsHead;

typedef struct {
    uint8_t kind; /* RNG_* */
    uint8_t stream;
    uint16_t phase; /* PHASE_* (version 2; 0 in version 1) */
    int32_t lo;
    int32_t hi;
    uint32_t state_before; /* g_RandomTable[stream] before the draw */
    uint32_t caller;       /* return address */
    uint32_t file_ptr;     /* GetRandom: address of the __FILE__ string; inline kinds: address of the step */
    int32_t line;          /* GetRandom: __LINE__, else 0 */
} RecRng;

typedef struct {
    uint32_t tick; /* recorder's own count of Net_AdvanceStep calls */
    int32_t net_step;
    int32_t game_clock;
    int32_t view_mode;
    int32_t speed;
    int32_t game_day;
    int32_t sim_ticks; /* g_Game_SimTickCount: +1 every simulated tick (named as months in ig2source) */
    uint8_t paused;
    uint8_t network;
    uint8_t space_battle;
    uint8_t ground_battle;
    uint8_t init_complete;
    uint8_t anim;
    uint8_t game_active;
    uint8_t session_open;
    uint32_t rng[REC_RNG_STREAMS];
    uint32_t data_hash; /* hash of all page hashes */
    uint32_t n_changed; /* RecPage entries that follow */
} RecTickHead;

/* Written where every simulation tick starts (before it reads any of these), so
   the replayer can give the tick the same values. */
typedef struct {
    uint32_t frames; /* screen frames since the previous tick start */
    int32_t view_mode;
    int32_t current_planet;
    int32_t speed;
    uint8_t paused;
    uint8_t init_complete;
    uint8_t anim;
    uint8_t game_active;
    uint32_t ms; /* the game's clock (GetTickCount as the game sees it) (version 3) */
} RecTickStart;

/* Everything in .data that changed between the end of a tick's step and the start
   of the next tick: what screens, input handling and drawing wrote. Followed by
   n_runs runs of {u32 offset from data_start, u16 len, len bytes (the new values)}. */
typedef struct {
    uint32_t tick; /* the writes came after this tick (recorder's tick count) */
    uint32_t n_runs;
} RecScreenWritesHead;

typedef struct {
    uint32_t offset;
    uint16_t len;
} RecScreenRun;

/* A window message the game removed from its queue (GetMessageA, or PeekMessageA
   with PM_REMOVE): all of the player's input arrives this way. */
typedef struct {
    uint32_t tick;   /* ticks so far */
    uint32_t frames; /* screen frames since the last tick start */
    uint32_t ms;     /* the game's clock when the message was taken */
    uint32_t hwnd;
    uint32_t message;
    uint32_t wparam;
    uint32_t lparam;
    uint32_t time; /* MSG.time */
    int32_t x, y;  /* MSG.pt */
    /* version 5: the screen as the message was taken */
    int32_t view;      /* g_CurrentViewMode */
    int32_t hover;     /* g_UI_HoverElement: the UI element under the mouse */
    int32_t requested; /* g_RequestedViewMode */
    uint8_t switching; /* g_ViewSwitchPending */
    uint8_t animating; /* g_UI_AnimInProgress */
    uint8_t window_active;
    uint8_t reserved;
} RecInput;

#define REC_ORIGIN_RETS 12
/* SyncMultiplayerState(type, empire, size, data, ..., 0): a command is being queued.
   ret holds the return addresses into ig2nt.exe found on the stack (the first is
   the direct caller), so the function that made the command can be named. */
typedef struct {
    uint32_t tick;
    uint16_t phase; /* PHASE_* */
    int16_t type;
    int32_t empire;
    uint32_t size; /* first data block's size */
    uint32_t ret[REC_ORIGIN_RETS];
} RecCommandOrigin;

/* Written just before each TICK_START: the C library's rand() state (g_CRT_holdrand)
   at the start of each screen frame since the previous tick start, in order, then the
   state the tick starts with (after a replay has set it). Screen code and the
   simulation share rand(); a ground unit's landing height is rand() % 500 - 1650. */
#define REC_FRAME_RAND_MAX 64 /* frames kept per tick; more are counted in n_frames only */
typedef struct {
    uint32_t tick_rand;  /* state at the tick start */
    uint16_t n_frames;   /* frames since the previous tick start */
    uint16_t n_states;   /* u32 states that follow: min(n_frames, REC_FRAME_RAND_MAX) */
} RecFrameRandHead;

/* The game wrote a save (ProcessGameSaveLoad mode 2: the player's saves, and the
   half-yearly autosave from inside a tick). The recorder copies the file to the
   recording's NAME-saves folder as t<tick>-slot<slot>.sav. A replay writes its saves
   to slot + 100 instead (file_slot), so it never overwrites the player's, and the
   diff compares their hashes with the original's: an autosave holds the whole game. */
typedef struct {
    uint32_t tick;      /* recorder tick count when the save was written */
    uint32_t slot;      /* slot the game asked for */
    uint32_t file_slot; /* saves\save<file_slot>.sav actually written */
    uint32_t size;
    uint32_t hash;      /* rec_hash_bytes of the file */
    uint32_t copied;    /* 1: copied beside the recording */
} RecSave;

/* One pass of the main loop (MainGameLoop_Update), written when the next one starts,
   and only if it ran a frame or a tick or was preceded by input messages: the game
   reads the window messages, then runs the frames and ticks its clock read allows,
   then draws. A replay can repeat the original's passes from these instead of
   inferring them from message times. */
typedef struct {
    uint32_t ms;     /* game clock at the pass start */
    uint32_t tick;   /* recorder tick count at the pass start */
    uint8_t inputs;  /* input messages taken just before the pass (capped at 255) */
    uint8_t frames;  /* screen frames it ran */
    uint8_t ticks;   /* simulation ticks it ran */
    uint8_t reserved;
} RecPass;

/* The screen state, written whenever one of its values changes (checked at every
   frame, tick and pass start): which screen, which one is requested, and whether a
   switch or a screen animation is running. */
typedef struct {
    uint32_t tick;
    uint32_t frames; /* screen frames since the last tick start */
    uint32_t ms;
    int32_t view;      /* g_CurrentViewMode */
    int32_t requested; /* g_RequestedViewMode */
    uint8_t switching; /* g_ViewSwitchPending */
    uint8_t animating; /* g_UI_AnimInProgress */
    uint16_t reserved;
} RecScreenState;

/* Game objects outside .data, hashed each tick: one item per object whose hash
   changed since the last tick (all of them in the first tick after a game start). */
enum { HEAP_FLEET = 1, HEAP_PLANET_OBJECT = 2,
       /* copies only: a planet object's member hit points (+0x154, +0x190 ints) and
          path (+0x234, +0x22c points of 8 bytes) */
       HEAP_MEMBERS = 3, HEAP_PATH = 4,
       /* copies only, with IG2REC_STATE (what a save leaves out): a planet's battle loss
          list (+0x8c4: nodes of kind, owner, type, count, next; index = node count, the
          bytes are the nodes' first 16 bytes, newest first) and its colony proximity
          grid (g_ColonyGround_Records + planet * 0xc0: +0xb4 pointer, +0xb8 built;
          200 x 200 bytes) */
       HEAP_LOSSES = 5, HEAP_PROXIMITY = 6,
       /* copies only, every tick of IG2REC_BATTLE_FROM..TO (debugging): the current
          space battle's record (0x2dec bytes; index = its step count +0xc4c), its
          objects (600 bytes each, +0xc20) and each shot type's shots (0xa8 bytes each,
          the type's +0x74; owner = shot type); also, from 2026-12-20, its fighter
          wings (0xa8 bytes each, +0xc24) and, with IG2REC_BATTLE (on by default),
          the same at each new step of every space battle */
       HEAP_BATTLE = 7, HEAP_BATTLE_OBJECTS = 8, HEAP_BATTLE_SHOTS = 9, HEAP_BATTLE_WINGS = 10 };
typedef struct {
    uint32_t tick;
    uint32_t n_items;
    uint32_t total_hash; /* over every object's hash, changed or not */
    uint32_t n_objects;  /* objects hashed */
} RecHeapHead;
typedef struct {
    uint16_t kind;  /* HEAP_* */
    uint16_t owner; /* planet for planet objects, else 0 */
    uint32_t index; /* fleet slot, or object index on the planet */
    uint32_t hash;  /* 0: gone */
} RecHeapItem;

/* IG2REC_STATE: with each snapshot the recorder runs the game's own save writer,
   ProcessSaveData(2), into a buffer of its own (g_Save_IsCompressed set, so
   ReadWriteSaveData writes `length:4 bytes` blocks to g_Save_BufferPtr; the save
   globals are put back after). The blocks are what saves\save<N>.sav holds
   decompressed, so a checker can build the game from them as from a save, then lay
   the snapshot's .data and the heap copies over it. Writing has the side effects a
   save has (the fleet and design tables re-sized to the same contents, the wormhole
   effects made again, log lines) and nothing else; it runs before the snapshot, so
   the snapshot is the state the next tick starts from. */
typedef struct {
    uint32_t tick;
    uint32_t len; /* bytes that follow */
} RecStateHead;

/* A picture of the screen (IG2REC_SHOTS): the back buffer after Game_DrawFrame's
   scene ended, just before Screen_Flip shows it. Rows are width * bpp / 8 bytes, top
   first, without the surface's padding. With SHOT_PLANAR (32-bit pixels) the low
   words of all pixels come first, then all high words; with SHOT_DELTA each word is
   XORed with the previous picture's (same size; at most 63 in a row), so what stayed
   the same is 0. Then packed by 16-bit words: a word n < 0x8000 is followed by n + 1
   words as they are, a word n >= 0x8000 by one word that stands n - 0x7fff times
   (tools/ig2rec.py shots writes them out as PNG). */
enum { SHOT_DELTA = 1, SHOT_PLANAR = 2 };
enum { SHOT_SCREEN = 1, /* a screen settled after a switch */
       SHOT_INPUT = 2,  /* after a click or a key */
       SHOT_TIMER = 3   /* IG2REC_SHOT_EVERY_MS */ };
typedef struct {
    uint32_t tick;
    uint32_t frames; /* screen frames since the last tick start */
    uint32_t ms;
    int32_t view; /* g_CurrentViewMode */
    uint16_t width, height;
    uint8_t bpp;
    uint8_t reason; /* SHOT_SCREEN, _INPUT, _TIMER */
    uint16_t flags; /* SHOT_DELTA, SHOT_PLANAR */
    uint32_t red_mask, green_mask, blue_mask; /* the surface's pixel format */
    uint32_t packed_len;                      /* bytes that follow */
} RecShot;

/* A call of one of the game's sound functions (IG2REC_SOUND), at its entry: the
   registers and the first six stack words, which hold its arguments (Ghidra's
   signatures for these are partly guessed, so all six are kept), and, if one of the
   arguments points to text (a file name), that text. */
typedef struct {
    uint32_t tick;
    uint32_t frames;
    uint32_t ms;
    uint32_t fn;  /* the function's address */
    uint32_t ret; /* its return address: who called it */
    uint32_t ecx, edx, eax;
    uint32_t args[6];
    uint8_t phase;    /* PHASE_* */
    uint8_t text_arg; /* the argument (0-5) the text that follows belongs to; 0xff none */
    uint16_t text_len;
} RecSound;

/* A planet ground object (0x290 bytes) the moment operator_new returned it, before
   its constructor ran. The constructors leave many fields unset, and the game reads
   some of them (GrWarAI_ReturnGroupToPost's guard post at +0x24c, slot 1 f5 play,
   2026-12-11), so what was in that memory decides what the units do. A replay puts
   these bytes into its own new object (replay_new_object). */
enum { NEW_OBJ_TANK = 1, NEW_OBJ_TURRET = 2, NEW_OBJ_MINE = 3, NEW_OBJ_LOADED = 4 };
typedef struct {
    uint32_t tick;  /* the recorder's tick count */
    uint8_t site;   /* NEW_OBJ_* */
    uint8_t phase;  /* PHASE_* */
    uint16_t reserved;
    uint32_t addr;
    uint32_t size;  /* bytes that follow */
    uint32_t rand;  /* the C library's rand() state then: the constructor draws the
                       object's drop height from it, and a load is not a tick, so a
                       replay does not set rand() there otherwise */
} RecNewObject;

/* Ground battles read memory the game never set and heap memory past the end of
   lists (a defender's guard post of 0x01010101 used as an index), so two runs of one
   script part however much is recorded. Every tick, at Net_AdvanceStep, the recorder
   writes each planet ground object, member hit-point array, path and building table
   whose contents changed since it last wrote them (heap addresses inside objects
   left out of the comparison), and a replay puts them back at the same point: the
   next tick starts from the original's state. A replay's own HELD records are what
   its tick computed, so comparing them with the original's checks every tick. */
/* HELD_GONE (no bytes): the object at planet/index went away; a replay forgets the
   state it holds for it. HELD_BUILDINGS: g_Planet_BuildingSlotsAlloc * 0x20 bytes. */
enum { HELD_OBJECT = 1, HELD_MEMBERS = 2, HELD_PATH = 3, HELD_BUILDINGS = 4, HELD_STREAMS = 5, HELD_GONE = 6,
       HELD_PLANET = 7 };
/* HELD_PLANET: the planet's ground record (G_PlanetGround + planet * 0x8ec) from
   HELD_PLANET_FROM to its end. A replay puts back +0x190 (battle decided) and from
   +0x334 on (unit groups' orders, AI tactics, strike charges, retreats; groups re-apply
   their order to their units every tick), but not the camera and effect lists between,
   and not words that hold a heap address in the recording. */
#define HELD_PLANET_FROM 0x18cu
#define HELD_PLANET_SIZE (PLANET_GROUND_STRIDE_BYTES - HELD_PLANET_FROM)
#define PLANET_GROUND_STRIDE_BYTES 0x8ecu
#define HELD_MAX_INDEX 1024u /* objects per planet the hold covers */
typedef struct {
    uint32_t tick;
    uint8_t kind;   /* HELD_* */
    uint8_t reserved;
    uint16_t planet;
    uint32_t index; /* object index on the planet (0 for buildings) */
    uint32_t size;  /* bytes that follow */
} RecHeld;
/* Words of a planet ground object that hold heap or stack addresses (byte offsets):
   compared and held without them. */
#define HELD_POINTER_OFFSETS {0x0u, 0x94u, 0x154u, 0x160u, 0x168u, 0x170u, 0x178u, 0x19cu, 0x234u, 0x270u}
#define HELD_POINTER_COUNT 10

/* Ground battles read memory past the end of their lists, and what is there differs
   from run to run. The recorder writes what each such read gave, and a replay hands
   the recording's value to the game instead of reading its own memory:
   STRAY_GUARD_POST: GrWarAI_ReturnGroupToPost (0x43a940) sends a group's units to
     their guard post, the unit at that index: its +0x1a0/+0x1a4 (cell) are x and y.
     Some units' post was never set (0x01010101, 0x09090909: other memory's bytes), so
     the game reads a "unit" far past the array. Also an empty slot (a freed unit).
     ok 0: the memory was not readable, and the game crashed.
   STRAY_MEMBERS: GrWar_FindEnemyInRange (0x439fe0) reads the enemy's member hit points
     with its own unit's member count and keeps only the last one; with more members
     than the enemy it reads past the enemy's array, and that value (x) weighs the
     enemy as a target. index is the enemy, y the count.
   Both are described in ig2source's docs/bugs.md (Ground battles). */
enum { STRAY_GUARD_POST = 1, STRAY_MEMBERS = 2 };
typedef struct {
    uint32_t tick;
    uint16_t site; /* STRAY_* */
    uint16_t ok;
    uint32_t index;
    uint32_t x;
    uint32_t y;
} RecStrayRead;

typedef struct {
    uint32_t page; /* page index from data_start */
    uint32_t hash;
} RecPage;

typedef struct {
    uint32_t tick;
    uint32_t start;
    uint32_t len;
} RecSnapshotHead;
#pragma pack(pop)

typedef void (*RecSinkFn)(void *ctx, const void *data, uint32_t len);

typedef struct {
    RecSinkFn sink;
    void *ctx;
    uint8_t *buf;
    uint32_t len;
    uint32_t cap;
} RecWriter;

void rec_init(RecWriter *w, RecSinkFn sink, void *ctx, uint8_t *buf, uint32_t cap);
/* Writes one record whose payload is a followed by b (either may be empty). */
void rec_write(RecWriter *w, uint16_t type, const void *a, uint32_t alen, const void *b, uint32_t blen);
void rec_flush(RecWriter *w);

/* FNV-1a over 32-bit words; used for page hashes and for the hash of all pages. */
uint32_t rec_hash_words(const uint32_t *p, uint32_t nwords);
/* FNV-1a over bytes, continuing from h (start with REC_HASH_INIT). */
#define REC_HASH_INIT 2166136261u
uint32_t rec_hash_bytes(uint32_t h, const uint8_t *p, uint32_t n);

/* Packs n 16-bit words as RecShot describes into out (n + n / 0x8000 + 1 words at
   most); returns the words written. */
uint32_t rec_pack_words(const uint16_t *w, uint32_t n, uint16_t *out);

#endif
