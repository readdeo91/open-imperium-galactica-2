/* Declares the test stand-in for Multiplayer_AddDataToBuffer (see Makefile). */
#include <stdint.h>
__attribute__((thiscall)) void fake_add(void *record, uint32_t size, const void *data);
