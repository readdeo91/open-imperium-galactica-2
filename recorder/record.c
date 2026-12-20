/* Buffered record writer. No C runtime calls, so the same file builds into the
 * recorder DLL (no CRT) and into the native tests. */
#include "record.h"

static void copy_bytes(uint8_t *dst, const uint8_t *src, uint32_t n)
{
    while (n--)
        *dst++ = *src++;
}

void rec_init(RecWriter *w, RecSinkFn sink, void *ctx, uint8_t *buf, uint32_t cap)
{
    w->sink = sink;
    w->ctx = ctx;
    w->buf = buf;
    w->len = 0;
    w->cap = cap;
}

void rec_flush(RecWriter *w)
{
    if (w->len) {
        w->sink(w->ctx, w->buf, w->len);
        w->len = 0;
    }
}

static void put(RecWriter *w, const void *p, uint32_t n)
{
    if (n > w->cap - w->len) {
        rec_flush(w);
        if (n > w->cap) { /* bigger than the buffer: write it straight through */
            w->sink(w->ctx, p, n);
            return;
        }
    }
    copy_bytes(w->buf + w->len, (const uint8_t *)p, n);
    w->len += n;
}

void rec_write(RecWriter *w, uint16_t type, const void *a, uint32_t alen, const void *b, uint32_t blen)
{
    uint8_t head[8];
    uint32_t total = alen + blen;
    head[0] = (uint8_t)type;
    head[1] = (uint8_t)(type >> 8);
    head[2] = 0;
    head[3] = 0;
    head[4] = (uint8_t)total;
    head[5] = (uint8_t)(total >> 8);
    head[6] = (uint8_t)(total >> 16);
    head[7] = (uint8_t)(total >> 24);
    put(w, head, 8);
    if (alen)
        put(w, a, alen);
    if (blen)
        put(w, b, blen);
}

uint32_t rec_hash_words(const uint32_t *p, uint32_t nwords)
{
    uint32_t h = 2166136261u;
    while (nwords--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

uint32_t rec_hash_bytes(uint32_t h, const uint8_t *p, uint32_t n)
{
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

/* Packs n words as RecShot says; returns the words written. */
uint32_t rec_pack_words(const uint16_t *w, uint32_t n, uint16_t *out)
{
    uint32_t i = 0, o = 0, lit = 0, lit_at = 0;
    while (i < n) {
        uint32_t run = 1;
        while (i + run < n && run < 0x8000u && w[i + run] == w[i])
            run++;
        if (run >= 3) {
            if (lit) {
                out[lit_at] = (uint16_t)(lit - 1);
                lit = 0;
            }
            out[o++] = (uint16_t)(0x7fffu + run);
            out[o++] = w[i];
            i += run;
        } else {
            if (!lit)
                lit_at = o++;
            out[o++] = w[i++];
            if (++lit == 0x8000u) {
                out[lit_at] = 0x7fff;
                lit = 0;
            }
        }
    }
    if (lit)
        out[lit_at] = (uint16_t)(lit - 1);
    return o;
}
