/* Writes small synthetic recordings with recorder/record.c, so the Python
 * reader is tested against the real C writer and struct layouts.
 *
 *   test_record --sizes          print sizeof() of every record struct
 *   test_record OUT VARIANT      VARIANT: base, rng, cmd, page, ticks, truncated, chain, replay
 */
#include "record.h"
#include "replay.h"

#include <stdio.h>
#include <string.h>

#define DATA_START 0x10000u
#define PAGES 3u
#define PAGE 4096u

static FILE *out;
static uint8_t data[PAGES * PAGE];
static uint32_t page_hash[PAGES];
static int chain_mode;
static uint32_t chain_state[REC_RNG_STREAMS];

static uint32_t lcg(uint32_t s)
{
    uint32_t x = s * 0x343fdu + 0x269ec3u;
    return x >> 11 | x << 21;
}

static void sink(void *ctx, const void *p, uint32_t n)
{
    (void)ctx;
    fwrite(p, 1, n, out);
}

static void tick(RecWriter *w, uint32_t t, int first, int snapshot)
{
    RecTickHead h;
    RecPage changed[PAGES];
    uint32_t n = 0;
    memset(&h, 0, sizeof h);
    h.tick = t;
    h.net_step = 10 + (int32_t)t;
    h.game_clock = 1000 + (int32_t)t;
    h.view_mode = 2;
    h.speed = 1;
    h.game_day = 3;
    h.sim_ticks = (int32_t)t;
    h.game_active = 1;
    for (int i = 0; i < REC_RNG_STREAMS; i++)
        h.rng[i] = chain_mode ? chain_state[i] : 0x1000u * (uint32_t)i + t;
    for (uint32_t p = 0; p < PAGES; p++) {
        uint32_t hash = rec_hash_words((const uint32_t *)(data + p * PAGE), PAGE / 4);
        if (first || hash != page_hash[p]) {
            page_hash[p] = hash;
            changed[n].page = p;
            changed[n].hash = hash;
            n++;
        }
    }
    h.data_hash = rec_hash_words(page_hash, PAGES);
    h.n_changed = n;
    rec_write(w, REC_TICK, &h, sizeof h, changed, n * (uint32_t)sizeof(RecPage));
    if (snapshot) {
        RecSnapshotHead s = {t, DATA_START, sizeof data};
        rec_write(w, REC_SNAPSHOT, &s, sizeof s, data, sizeof data);
    }
}

static void rng(RecWriter *w, uint8_t stream, uint32_t caller, int32_t line)
{
    RecRng e = {RNG_GET_RANDOM, stream, 0, 0, 99, 0x12345678u, caller, 0x6e0000u, line};
    rec_write(w, REC_RNG, &e, sizeof e, 0, 0);
}

/* A draw on stream 2 that starts from state, as the hooks record it. */
static void chain_draw(RecWriter *w, uint32_t state)
{
    RecRng e = {RNG_GET_RANDOM, 2, 0, 0, 9, state, 0x4d0000u, 0, 1};
    rec_write(w, REC_RNG, &e, sizeof e, 0, 0);
    chain_state[2] = lcg(state);
}

static void commands(RecWriter *w, int32_t step, uint8_t arg)
{
    /* cmd 0x27 empire 1 with one 2-byte argument, then the 0 terminator */
    uint8_t buf[] = {0x27, 0, 1, 0, 2, 0, arg, 0, 0, 0};
    RecCommandsHead h = {step, step, 1, sizeof buf, step};
    rec_write(w, REC_COMMANDS, &h, sizeof h, buf, sizeof buf);
}

int main(int argc, char **argv)
{
    static uint8_t buf[256]; /* small, so records also go through the direct path */
    RecWriter w;
    const char *v;

    if (argc == 2 && strcmp(argv[1], "--sizes") == 0) {
        printf("RecHeader %zu\nRecSeed %zu\nRecGameStart %zu\nRecCommandsHead %zu\nRecRng %zu\n"
               "RecTickHead %zu\nRecPage %zu\nRecSnapshotHead %zu\nRecTickStart %zu\nRplHeader %zu\n"
               "RplTick %zu\nRplPass %zu\nRecScreenWritesHead %zu\nRecInput %zu\nRecCommandOrigin %zu\nRplStream %zu\nRplWrite %zu\nRplInput %zu\n"
               "RecFrameRandHead %zu\nRecSave %zu\nRecPass %zu\nRecScreenState %zu\nRecHeapHead %zu\nRecHeapItem %zu\n"
               "RecShot %zu\nRecSound %zu\n",
               sizeof(RecHeader), sizeof(RecSeed), sizeof(RecGameStart), sizeof(RecCommandsHead),
               sizeof(RecRng), sizeof(RecTickHead), sizeof(RecPage), sizeof(RecSnapshotHead),
               sizeof(RecTickStart), sizeof(RplHeader), sizeof(RplTick), sizeof(RplPass), sizeof(RecScreenWritesHead),
               sizeof(RecInput), sizeof(RecCommandOrigin), sizeof(RplStream), sizeof(RplWrite), sizeof(RplInput),
               sizeof(RecFrameRandHead), sizeof(RecSave), sizeof(RecPass), sizeof(RecScreenState),
               sizeof(RecHeapHead), sizeof(RecHeapItem), sizeof(RecShot), sizeof(RecSound));
        return 0;
    }
    if (argc != 3)
        return 2;
    v = argv[2];
    out = fopen(argv[1], "wb");
    if (!out)
        return 1;
    rec_init(&w, sink, 0, buf, sizeof buf);

    RecHeader h;
    memcpy(h.magic, REC_MAGIC, 8);
    h.version = REC_VERSION;
    h.data_start = DATA_START;
    h.data_end = DATA_START + sizeof data;
    h.page_size = PAGE;
    h.exe_timestamp = 0x3F563B54u;
    h.start_ms = 5;
    h.snapshot_every = 4;
    h.flags = REC_FLAG_RNG | REC_FLAG_HOOKED;
    rec_write(&w, REC_HEADER, &h, sizeof h, 0, 0);

    RecSeed seed = {777, 0x4c1800u};
    rec_write(&w, REC_SEED, &seed, sizeof seed, 0, 0);
    RecGameStart start = {START_SINGLE, 0x4caf60u, 0, 0, 0};
    if (strcmp(v, "replay") != 0) /* the replay variant starts with a load */
        rec_write(&w, REC_GAME_START, &start, sizeof start, 0, 0);

    if (strcmp(v, "media") == 0) { /* a picture (4 x 3, 16 bits) and a sound call */
        static const uint16_t px[12] = {1, 2, 3, 3, 3, 3, 7, 7, 8, 9, 9, 9};
        uint16_t packed[32];
        uint32_t n = rec_pack_words(px, 12, packed);
        RecShot shot = {1, 2, 300, 4, 4, 3, 16, SHOT_SCREEN, 0, 0xf800, 0x7e0, 0x1f, n * 2};
        rec_write(&w, REC_SHOT, &shot, sizeof shot, packed, n * 2);
        /* the same 2 x 3 pixels at 32 bits: low words, then high words, as a difference
           from the first picture's words */
        static const uint16_t px2[12] = {1, 0, 0, 0, 0, 0, 0xd, 0xd, 2, 2, 2, 2}; /* low words 0 2 3 3 3 3, high a a a b b b */
        n = rec_pack_words(px2, 12, packed);
        RecShot shot2 = {1, 3, 301, 4, 2, 3, 32, SHOT_INPUT, SHOT_DELTA | SHOT_PLANAR, 0xff0000, 0xff00, 0xff, n * 2};
        rec_write(&w, REC_SHOT, &shot2, sizeof shot2, packed, n * 2);
        RecSound snd = {1, 2, 310, 0x56c8a0u, 0x4d0000u, 0, 0, 0, {0x700000u, 5, 0, 0, 0, 0}, 1, 0, 8};
        rec_write(&w, REC_SOUND, &snd, sizeof snd, "test.wav", 8);
        tick(&w, 1, 1, 0);
        rec_flush(&w);
        fclose(out);
        return 0;
    }
    if (strcmp(v, "chain") == 0) {
        uint32_t s0 = 0x1234;
        chain_mode = 1;
        for (int i = 0; i < REC_RNG_STREAMS; i++)
            chain_state[i] = 0x1000u * (uint32_t)i;
        chain_draw(&w, s0);              /* first */
        chain_draw(&w, lcg(s0));         /* chained */
        uint32_t saved = chain_state[2]; /* like UpdateColonyVisuals: save, zero, draw, restore */
        chain_draw(&w, 0);               /* reset */
        chain_draw(&w, lcg(0));          /* chained */
        chain_draw(&w, saved);           /* restored */
        chain_draw(&w, 0xdeadbeefu);     /* unexplained */
        tick(&w, 1, 1, 0);
        tick(&w, 2, 0, 0);
        rec_flush(&w);
        fclose(out);
        return 0;
    }

    if (strcmp(v, "replay") == 0) {
        /* A load of slot 3, which also triggers a single-player start, then 6 ticks
           with changing start values and commands in ticks 2 and 4. */
        RecGameStart load = {START_LOAD, 0x4ca000u, 3, 108561, 0xabcdef01u};
        rec_write(&w, REC_GAME_START, &load, sizeof load, 0, 0);
        rec_write(&w, REC_GAME_START, &start, sizeof start, 0, 0);
        for (uint32_t t = 1; t <= 6; t++) {
            if (t == 2) { /* a click that queues a command, then the screen's writes */
                RecInput in = {41, 2, 1040, 0x10, 0x201, 1, 0x00640032u, 77, 50, 100, 2, 19, -1, 0, 1, 1, 0};
                rec_write(&w, REC_INPUT, &in, sizeof in, 0, 0);
                RecCommandOrigin o = {41, PHASE_FRAME, 0x3e, 1, 8, {0x4e6000u, 0x450000u}};
                rec_write(&w, REC_COMMAND_ORIGIN, &o, sizeof o, 0, 0);
                uint8_t runs[] = {0x10, 0, 0, 0, 2, 0, 0xaa, 0xbb, 0x40, 0, 0, 0, 1, 0, 0xcc};
                RecScreenWritesHead sw = {41, 2};
                rec_write(&w, REC_SCREEN_WRITES, &sw, sizeof sw, runs, sizeof runs);
            }
            if (t == 5) { /* on the colony screen: the mouse (handed to the replayed game after 1 frame), S (not) */
                /* taken 20 ms before the tick's clock read (1250): a pass before the tick's */
                RecInput e = {44, 1, 1230, 0x10, 0x200, 0, 0x010c01b9u, 0, 441, 268, 3, 19, -1, 0, 0, 1, 0};
                RecInput c = {44, 1, 1230, 0x10, 0x204, 2, 0x010c01b9u, 0, 441, 268, 3, 19, -1, 0, 0, 1, 0};
                RecInput s = {44, 2, 1240, 0x10, 0x100, 0x53, 0x1f0001u, 0, 0, 0, 3, 19, -1, 0, 0, 1, 0};
                rec_write(&w, REC_INPUT, &e, sizeof e, 0, 0);
                rec_write(&w, REC_INPUT, &c, sizeof c, 0, 0);
                rec_write(&w, REC_INPUT, &s, sizeof s, 0, 0);
            }
            if (t == 4 || t == 5) { /* screen code draws from simulation streams (and scenery) */
                RecRng s3 = {RNG_GET_RANDOM, 3, PHASE_FRAME, 0, 99, 0x111u, 0x4f0000u, 0, 7};
                RecRng s12 = {RNG_GET_RANDOM, 12, PHASE_OTHER, 0, 99, 0x222u, 0x4f0000u, 0, 8};
                RecRng s4 = {RNG_GET_RANDOM, 4, PHASE_FRAME, 0, 99, 0x333u, 0x4f0000u, 0, 9};
                rec_write(&w, REC_RNG, t == 4 ? &s3 : &s4, sizeof s3, 0, 0);
                rec_write(&w, REC_RNG, &s12, sizeof s12, 0, 0);
            }
            if (t == 3) { /* version 5: a pass, a screen switch, a save, heap objects and a copy */
                RecPass ps = {1140, 42, 1, 3, 0, 0};
                rec_write(&w, REC_PASS, &ps, sizeof ps, 0, 0);
                RecScreenState ss = {42, 1, 1145, 2, 6, 1, 0, 0};
                rec_write(&w, REC_SCREEN_STATE, &ss, sizeof ss, 0, 0);
                RecSave sv = {42, 24, 124, 181895, 0x12345678u, 1};
                rec_write(&w, REC_SAVE, &sv, sizeof sv, 0, 0);
                RecHeapItem items[2] = {{HEAP_FLEET, 0, 3, 0xaaaau}, {HEAP_PLANET_OBJECT, 29, 7, 0xbbbbu}};
                RecHeapHead hh = {42, 2, 0xcccc, 150};
                rec_write(&w, REC_HEAP, &hh, sizeof hh, items, sizeof items);
                uint8_t fleet[0x80] = {1, 2, 3};
                rec_write(&w, REC_HEAP_COPY, &items[0], sizeof items[0], fleet, sizeof fleet);
                /* version 6: a ground object as allocated, before its constructor */
                static uint8_t obj[0x290];
                for (int k = 0; k < 0x290; k++)
                    obj[k] = (uint8_t)(0xcd ^ k);
                RecNewObject no = {42, NEW_OBJ_TANK, PHASE_STEP, 0, 0x0a001000u, 0x290, 0x5eed1234u};
                rec_write(&w, REC_NEW_OBJECT, &no, sizeof no, obj, sizeof obj);
                /* version 7: a unit's member hit points the previous tick changed (written at its step) */
                uint8_t bld[0x20] = {0x2b, 0, 0, 0, 100};
                RecHeld hd = {42, HELD_MEMBERS, 0, 3, 0, sizeof bld};
                rec_write(&w, REC_HELD, &hd, sizeof hd, bld, sizeof bld);
                /* version 8: a guard post read past the units in that step */
                RecStrayRead gr = {42, STRAY_GUARD_POST, 1, 0x01010101, 0x7a, 0x7c};
                rec_write(&w, REC_STRAY_READ, &gr, sizeof gr, 0, 0);
            }
            if (t == 3) { /* version 4: rand() at each of the 3 frames, then at the tick start */
                RecFrameRandHead fh = {0x7777u, 3, 3};
                uint32_t states[3] = {0x1111u, 0x2222u, 0x3333u};
                rec_write(&w, REC_FRAME_RAND, &fh, sizeof fh, states, sizeof states);
            }
            RecTickStart ts = {3, t == 5 ? 3 : t == 3 ? 6 : 2, 10 + (int32_t)t, t >= 4 ? 16 : 1, t == 3, 0, t == 6, 1,
                               1000 + 50 * t};
            rec_write(&w, REC_TICK_START, &ts, sizeof ts, 0, 0);
            if (t == 5) { /* the tick's own draw on stream 4: its start state */
                RecRng own = {RNG_GET_RANDOM, 4, PHASE_TICK, 0, 99, 0xabcdu, 0x4f0000u, 0, 10};
                rec_write(&w, REC_RNG, &own, sizeof own, 0, 0);
            }
            tick(&w, 40 + t, t == 1, 0);
            if (t == 2 || t == 4)
                commands(&w, 10 + (int32_t)t, (uint8_t)t);
        }
        rec_flush(&w);
        fclose(out);
        return 0;
    }

    uint32_t ticks = strcmp(v, "ticks") == 0 ? 6 : 5;
    for (uint32_t t = 1; t <= ticks; t++) {
        rng(&w, 1, 0x4d0000u, 100);
        rng(&w, 3, (t == 3 && strcmp(v, "rng") == 0) ? 0x4d9999u : 0x4d0010u, 200);
        if (t == 2)
            data[100] = 1; /* page 0 changes in both */
        if (t == 4 && strcmp(v, "page") == 0)
            data[PAGE + 8] = 0xaa; /* page 1 differs from tick 4 on */
        tick(&w, t, t == 1, t == 1 || t % 4 == 0);
        if (t == 2) /* Net_AdvanceStep applies the step's commands after its TICK record */
            commands(&w, 12, strcmp(v, "cmd") == 0 ? 9 : 8);
        if (t == 4 && strcmp(v, "truncated") == 0) {
            rec_flush(&w);
            fwrite("\x06\x00\x00\x00\xff\x00\x00\x00\x01\x02", 1, 10, out); /* a cut-off tick */
            fclose(out);
            return 0;
        }
    }
    rec_flush(&w);
    fclose(out);
    return 0;
}
