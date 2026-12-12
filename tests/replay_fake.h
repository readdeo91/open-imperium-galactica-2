/* Declares the test stand-in for Multiplayer_AddDataToBuffer (see Makefile). */
#include <stdint.h>
__attribute__((thiscall)) void fake_add(void *record, uint32_t size, const void *data);
void *__attribute__((cdecl)) fake_new(unsigned size);
void __attribute__((cdecl)) fake_free(void *p);
