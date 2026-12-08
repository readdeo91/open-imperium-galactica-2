#include "profile.h"

#include "ig2.h"
#include "win32.h"

#define THREAD_SUSPEND_RESUME 0x0002u
#define THREAD_GET_CONTEXT 0x0008u
#define THREAD_QUERY_INFORMATION 0x0040u
#define CONTEXT_CONTROL 0x00010001u
#define CTX_EIP 0xb8 /* offsets in the x86 CONTEXT */
#define CTX_ESP 0xc4
#define STACK_WORDS 2048 /* 8 KB of stack scanned per sample */
#define MAX_ADDRS 32

static HANDLE g_main, g_out;
static uint32_t g_stack_top; /* the main thread's stack base (TEB+4) */
static uint32_t g_buf[16384];
static uint32_t g_used;
static __attribute__((aligned(16))) uint8_t g_ctx[0x2cc + 16];

static void out_flush(void)
{
    uint32_t written;
    WriteFile(g_out, g_buf, g_used * 4, &written, 0);
    g_used = 0;
}

static int in_code(uint32_t v)
{
    return v >= IG2_CODE_START && v < IG2_CODE_END;
}

static uint32_t WINAPI sampler(void *arg)
{
    (void)arg;
    for (;;) {
        Sleep(1);
        if (SuspendThread(g_main) == (uint32_t)-1)
            continue;
        *(uint32_t *)g_ctx = CONTEXT_CONTROL;
        if (!GetThreadContext(g_main, g_ctx)) {
            ResumeThread(g_main);
            continue;
        }
        uint32_t eip = *(uint32_t *)(g_ctx + CTX_EIP);
        const uint32_t *sp = (const uint32_t *)(uintptr_t) * (uint32_t *)(g_ctx + CTX_ESP);
        if (g_used + 2 + MAX_ADDRS > sizeof g_buf / 4) {
            ResumeThread(g_main);
            out_flush();
            continue;
        }
        uint32_t head = g_used, n = 0;
        g_buf[g_used + 1] = eip;
        g_used += 2;
        /* The main thread is paused, so its stack stays put; scan up to its top. */
        uint32_t words = (g_stack_top - (uint32_t)(uintptr_t)sp) / 4;
        if (words > STACK_WORDS)
            words = STACK_WORDS;
        for (uint32_t i = 0; i < words && n < MAX_ADDRS; i++) {
            uint32_t v = sp[i];
            if (in_code(v)) {
                g_buf[g_used++] = v;
                n++;
            }
        }
        g_buf[head] = n;
        ResumeThread(g_main);
    }
    return 0;
}

void profile_start(const char *path)
{
    if (!path || !path[0])
        return;
    __asm__ volatile("movl %%fs:4, %0" : "=r"(g_stack_top));
    g_main = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0,
                        GetCurrentThreadId());
    g_out = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (!g_main || g_out == INVALID_HANDLE_VALUE)
        return;
    /* first entry: n = 0xffffffff and an address in this DLL, to tell its samples apart */
    g_buf[0] = 0xffffffffu;
    g_buf[1] = (uint32_t)(uintptr_t)profile_start;
    g_used = 2;
    CreateThread(0, 0, sampler, 0, 0, 0);
}
