/* Runs recorder/hook.c on 32-bit Linux against functions that start with the
 * same bytes as the hooked game functions, and checks that a hooked function
 * still returns the same result, keeps every register, and that the callback
 * sees its arguments. Built with clang -m32 (see Makefile). */
#include "hook.h"
#include "win32.h"

#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* ---- the Win32 calls hook.c makes ---- */

int WINAPI VirtualProtect(void *addr, uint32_t size, uint32_t protect, uint32_t *old)
{
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t start = (uintptr_t)addr & ~(uintptr_t)(page - 1);
    uintptr_t end = ((uintptr_t)addr + size + page - 1) & ~(uintptr_t)(page - 1);
    (void)protect;
    *old = 0;
    return mprotect((void *)start, end - start, PROT_READ | PROT_WRITE | PROT_EXEC) == 0;
}

int WINAPI FlushInstructionCache(HANDLE process, const void *addr, uint32_t size)
{
    (void)process, (void)addr, (void)size;
    return 1;
}

HANDLE WINAPI GetCurrentProcess(void)
{
    return 0;
}

/* ---- functions with the game's prologues ---- */

/* cdecl like GetRandom: push ebp; mov ebp,esp; sub esp,0xc8 -> a*100 + b - c */
int fake_get_random(int a, int b, int c);
/* thiscall like Multiplayer_ProcessGameData: push ebx/ebp/esi/edi; mov edi,[esp+0x14]
   -> [ecx] * 1000 + [arg], ret 4 */
__asm__(".text\n"
        ".globl fake_get_random\n"
        "fake_get_random:\n"
        ".byte 0x55, 0x8b, 0xec, 0x81, 0xec, 0xc8, 0x00, 0x00, 0x00\n"
        "  movl 8(%ebp), %eax\n"
        "  imull $100, %eax, %eax\n"
        "  addl 12(%ebp), %eax\n"
        "  subl 16(%ebp), %eax\n"
        "  movl %ebp, %esp\n"
        "  popl %ebp\n"
        "  ret\n"
        ".globl fake_process_game_data\n"
        "fake_process_game_data:\n"
        ".byte 0x53, 0x55, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x14\n"
        "  movl (%ecx), %eax\n"
        "  imull $1000, %eax, %eax\n"
        "  addl (%edi), %eax\n"
        "  popl %edi\n"
        "  popl %esi\n"
        "  popl %ebp\n"
        "  popl %ebx\n"
        "  ret $4\n");

/* Calls fake_process_game_data as thiscall and checks that ebx/esi/edi/ebp survive. */
int call_thiscall(int *obj, int *arg, int *regs_ok);
__asm__(".text\n"
        ".globl call_thiscall\n"
        "call_thiscall:\n"
        "  pushl %ebx\n"
        "  pushl %esi\n"
        "  pushl %edi\n"
        "  pushl %ebp\n"
        "  movl $0x11111111, %ebx\n"
        "  movl $0x22222222, %esi\n"
        "  movl $0x33333333, %edi\n"
        "  movl 20(%esp), %ecx\n" /* obj */
        "  movl 24(%esp), %eax\n" /* arg */
        "  movl $0x44444444, %ebp\n"
        "  pushl %eax\n"
        "  call fake_process_game_data\n"
        "  xorl %edx, %edx\n"
        "  cmpl $0x11111111, %ebx\n"
        "  jne 1f\n"
        "  cmpl $0x22222222, %esi\n"
        "  jne 1f\n"
        "  cmpl $0x33333333, %edi\n"
        "  jne 1f\n"
        "  cmpl $0x44444444, %ebp\n"
        "  jne 1f\n"
        "  incl %edx\n"
        "1:\n"
        "  popl %ebp\n"
        "  popl %edi\n"
        "  popl %esi\n"
        "  popl %ebx\n"
        "  movl 12(%esp), %ecx\n" /* regs_ok */
        "  movl %edx, (%ecx)\n"
        "  ret\n");

void fake_process_game_data(void);

/* ---- callbacks ---- */

static int seen_calls;
static uint32_t seen_args[3];
static uint32_t seen_ecx, seen_arg;

static void __cdecl on_get_random(HookRegs *r)
{
    uint32_t *s = hook_stack(r);
    seen_calls++;
    seen_args[0] = s[1];
    seen_args[1] = s[2];
    seen_args[2] = s[3];
}

static void __cdecl on_process(HookRegs *r)
{
    seen_calls++;
    seen_ecx = r->ecx;
    seen_arg = hook_stack(r)[1];
}

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    uint8_t *stubs = mmap(0, 2 * HOOK_STUB_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    HookSpec get_random = {"fake_get_random", (uint32_t)(uintptr_t)fake_get_random, 9,
                           {0x55, 0x8b, 0xec, 0x81, 0xec, 0xc8, 0x00, 0x00, 0x00}, on_get_random};
    HookSpec process = {"fake_process_game_data", (uint32_t)(uintptr_t)fake_process_game_data, 8,
                        {0x53, 0x55, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x14}, on_process};
    HookSpec wrong = {"wrong bytes", (uint32_t)(uintptr_t)fake_get_random, 5,
                      {0x90, 0x90, 0x90, 0x90, 0x90}, on_get_random};
    int obj = 7, arg = 42, regs_ok = 0;

    CHECK(stubs != MAP_FAILED);
    CHECK(fake_get_random(3, 20, 1) == 319);
    CHECK(hook_matches(&get_random));
    CHECK(!hook_matches(&wrong));
    CHECK(!hook_install(&wrong, stubs));

    CHECK(hook_install(&get_random, stubs));
    CHECK(!hook_matches(&get_random)); /* now starts with the jump */
    CHECK(fake_get_random(3, 20, 1) == 319);
    CHECK(seen_calls == 1);
    CHECK(seen_args[0] == 3 && seen_args[1] == 20 && seen_args[2] == 1);
    CHECK(fake_get_random(-2, 5, 5) == -200);
    CHECK(seen_calls == 2);

    CHECK(hook_install(&process, stubs + HOOK_STUB_SIZE));
    CHECK(call_thiscall(&obj, &arg, &regs_ok) == 7042);
    CHECK(regs_ok == 1);
    CHECK(seen_calls == 3);
    CHECK(seen_ecx == (uint32_t)(uintptr_t)&obj);
    CHECK(seen_arg == (uint32_t)(uintptr_t)&arg);

    printf(failures ? "hook tests FAILED\n" : "hook tests passed\n");
    return failures != 0;
}
