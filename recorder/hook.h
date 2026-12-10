/* Entry hooks for 32-bit x86 code.
 *
 * A hook replaces the first bytes of a function with a jump to a stub. The stub
 * saves all registers and flags, calls the C callback with a pointer to them,
 * restores everything, runs the replaced instructions and jumps back. The
 * callback sees the function's arguments and cannot change registers or the
 * result; the replayer may change arguments on the stack (hook_stack), which the
 * function reads afterwards.
 *
 * The replaced bytes must be whole instructions with no relative jumps or
 * calls; each HookSpec states them so a different exe is refused, not patched.
 */
#ifndef IG2REC_HOOK_H
#define IG2REC_HOOK_H

#include <stdint.h>

typedef struct {
    uint32_t eflags;
    uint32_t edi, esi, ebp, esp_at_pushad, ebx, edx, ecx, eax;
} HookRegs;

/* The stack at the function's entry: [0] = return address, [1] = first argument. */
static inline uint32_t *hook_stack(HookRegs *r)
{
    return (uint32_t *)(r + 1);
}

typedef void (__cdecl *HookFn)(HookRegs *r);

#define HOOK_MAX_BYTES 16

typedef struct {
    const char *name;
    uint32_t addr;
    uint8_t len; /* bytes replaced, at least 5 */
    uint8_t expect[HOOK_MAX_BYTES];
    HookFn fn;
} HookSpec;

#define HOOK_STUB_SIZE 64

/* 1 when the code at spec->addr is exactly spec->expect. */
int hook_matches(const HookSpec *spec);
/* Builds the stub in stub (HOOK_STUB_SIZE executable bytes) and patches the target. */
int hook_install(const HookSpec *spec, uint8_t *stub);

#endif
