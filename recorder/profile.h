/* Sampling profiler for the game's main thread (IG2REC_PROFILE=FILE).
 *
 * A thread of its own pauses the main thread about once a millisecond, reads its
 * EIP and the values on its stack that point into ig2nt.exe's code (return
 * addresses, plus some stale ones), and appends the sample to FILE:
 *   u32 n, u32 eip, n x u32 code addresses from the stack (innermost first)
 * The first entry is {0xffffffff, address of profile_start} (where the DLL is).
 * tools/profile.py names them. Used to find where replays spend their time. */
#ifndef IG2REC_PROFILE_H
#define IG2REC_PROFILE_H

/* Call from DllMain on the main thread; does nothing if path is empty. */
void profile_start(const char *path);

#endif
