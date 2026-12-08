#include "hook.h"
#include "win32.h"

int hook_matches(const HookSpec *spec)
{
    const uint8_t *code = (const uint8_t *)(uintptr_t)spec->addr;
    for (uint32_t i = 0; i < spec->len; i++)
        if (code[i] != spec->expect[i])
            return 0;
    return 1;
}

static void put_rel32(uint8_t *at, uint32_t from_next, uint32_t to)
{
    uint32_t rel = to - from_next;
    at[0] = (uint8_t)rel;
    at[1] = (uint8_t)(rel >> 8);
    at[2] = (uint8_t)(rel >> 16);
    at[3] = (uint8_t)(rel >> 24);
}

int hook_install(const HookSpec *spec, uint8_t *stub)
{
    uint8_t *target = (uint8_t *)(uintptr_t)spec->addr;
    uint32_t n = 0;
    uint32_t old;

    if (spec->len < 5 || spec->len > HOOK_MAX_BYTES || !hook_matches(spec))
        return 0;

    stub[n++] = 0x60; /* pushad */
    stub[n++] = 0x9c; /* pushfd */
    stub[n++] = 0x54; /* push esp  -> HookRegs* */
    stub[n++] = 0xe8; /* call fn */
    put_rel32(stub + n, (uint32_t)(uintptr_t)(stub + n + 4), (uint32_t)(uintptr_t)spec->fn);
    n += 4;
    stub[n++] = 0x83; /* add esp, 4 */
    stub[n++] = 0xc4;
    stub[n++] = 0x04;
    stub[n++] = 0x9d; /* popfd */
    stub[n++] = 0x61; /* popad */
    for (uint32_t i = 0; i < spec->len; i++) /* the replaced instructions */
        stub[n++] = spec->expect[i];
    stub[n++] = 0xe9; /* jmp back after them */
    put_rel32(stub + n, (uint32_t)(uintptr_t)(stub + n + 4), spec->addr + spec->len);
    n += 4;

    if (!VirtualProtect(target, spec->len, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    target[0] = 0xe9;
    put_rel32(target + 1, spec->addr + 5, (uint32_t)(uintptr_t)stub);
    for (uint32_t i = 5; i < spec->len; i++)
        target[i] = 0x90; /* never reached: the stub jumps back past them */
    VirtualProtect(target, spec->len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, spec->len);
    FlushInstructionCache(GetCurrentProcess(), stub, n);
    return 1;
}
