/* The few Win32 declarations the recorder needs. The build has no Windows SDK
 * and no C runtime; the import library comes from kernel32.def. */
#ifndef IG2REC_WIN32_H
#define IG2REC_WIN32_H

#include <stdint.h>

#define WINAPI __stdcall
#ifdef _WIN32
#define IMPORT __declspec(dllimport)
#else /* native hook tests (32-bit Linux) supply their own versions */
#define IMPORT
#endif

typedef void *HANDLE;
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1u
#define FILE_SHARE_WRITE 2u
#define CREATE_NEW 1u
#define CREATE_ALWAYS 2u
#define OPEN_EXISTING 3u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define MEM_COMMIT 0x1000u
#define MEM_RESERVE 0x2000u
#define PAGE_READWRITE 0x04u
#define PAGE_EXECUTE_READWRITE 0x40u

#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1

typedef struct {
    uint32_t debug_info, lock_count, recursion_count, owning_thread, lock_semaphore, spin_count;
} CRITICAL_SECTION;

typedef struct {
    uint16_t year, month, day_of_week, day, hour, minute, second, milliseconds;
} SYSTEMTIME;

typedef long(WINAPI *VectoredHandler)(void *exception_pointers);
IMPORT void *WINAPI AddVectoredExceptionHandler(uint32_t first, VectoredHandler handler);
IMPORT int WINAPI CloseHandle(HANDLE h);
IMPORT int WINAPI CreateDirectoryA(const char *path, void *security);
IMPORT HANDLE WINAPI CreateFileA(const char *name, uint32_t access, uint32_t share, void *security,
                                 uint32_t disposition, uint32_t flags, HANDLE templ);
IMPORT void WINAPI DeleteCriticalSection(CRITICAL_SECTION *cs);
IMPORT int WINAPI DisableThreadLibraryCalls(HANDLE module);
IMPORT void WINAPI EnterCriticalSection(CRITICAL_SECTION *cs);
IMPORT int WINAPI FlushFileBuffers(HANDLE h);
IMPORT void WINAPI ExitProcess(uint32_t code);
IMPORT int WINAPI FlushInstructionCache(HANDLE process, const void *addr, uint32_t size);
IMPORT HANDLE WINAPI GetCurrentProcess(void);
IMPORT uint32_t WINAPI GetEnvironmentVariableA(const char *name, char *buf, uint32_t size);
IMPORT void WINAPI GetLocalTime(SYSTEMTIME *t);
IMPORT HANDLE WINAPI GetModuleHandleA(const char *name);
IMPORT uint32_t WINAPI GetTickCount(void);
IMPORT void WINAPI InitializeCriticalSection(CRITICAL_SECTION *cs);
IMPORT void WINAPI LeaveCriticalSection(CRITICAL_SECTION *cs);
IMPORT void *WINAPI VirtualAlloc(void *addr, uint32_t size, uint32_t type, uint32_t protect);
IMPORT int WINAPI ReadFile(HANDLE h, void *buf, uint32_t n, uint32_t *read, void *overlapped);
IMPORT int WINAPI VirtualProtect(void *addr, uint32_t size, uint32_t protect, uint32_t *old);
typedef struct {
    uint32_t base, allocation_base, allocation_protect, region_size, state, protect, type;
} MEMORY_BASIC_INFORMATION;
IMPORT uint32_t WINAPI VirtualQuery(const void *addr, MEMORY_BASIC_INFORMATION *info, uint32_t size);
typedef uint32_t(WINAPI *ThreadProc)(void *arg);
IMPORT HANDLE WINAPI CreateThread(void *security, uint32_t stack, ThreadProc fn, void *arg, uint32_t flags,
                                  uint32_t *id);
IMPORT uint32_t WINAPI GetCurrentThreadId(void);
IMPORT int WINAPI GetThreadContext(HANDLE thread, void *context);
IMPORT HANDLE WINAPI OpenThread(uint32_t access, int inherit, uint32_t id);
IMPORT int WINAPI QueryPerformanceCounter(uint64_t *count);
IMPORT int WINAPI QueryPerformanceFrequency(uint64_t *freq);
IMPORT uint32_t WINAPI ResumeThread(HANDLE thread);
IMPORT void WINAPI Sleep(uint32_t ms);
IMPORT uint32_t WINAPI SuspendThread(HANDLE thread);
IMPORT int WINAPI WriteFile(HANDLE h, const void *buf, uint32_t n, uint32_t *written, void *overlapped);

#endif
