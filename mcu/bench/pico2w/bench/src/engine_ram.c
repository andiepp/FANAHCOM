/* The C engine (engine.c, copied as engine_c.h) with its frame code and sine table in RAM: core 1 must
   not wait for the flash, and must go on while the flash is written. */
#include "engine.h"
#include <string.h>
#define AC_SINE_STORAGE static __attribute__((section(".data.ac_sine")))   /* else gcc sees it is never written: flash */
#define RAM(f) __attribute__((section(".time_critical." f)))
void ac_frame(ac_engine_t *e) RAM("ac_frame");
int64_t ac_mul_shr34(int64_t a, int64_t b) RAM("ac_mul");
static int next_mode(ac_engine_t *e) RAM("ac_next");
static void pass_ic(ac_engine_t *e) RAM("ac_ic");
static void pass_algebraic(ac_engine_t *e) RAM("ac_alg");
static void pass_semi_implicit(ac_engine_t *e) RAM("ac_op");

/* the library's memset is in the flash; a run's first frame clears the lamps and peaks with it */
static void *ram_memset(void *d, int v, size_t n) RAM("ac_memset") __attribute__((noinline, optimize("no-tree-loop-distribute-patterns")));
static void *ram_memset(void *d, int v, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    uint32_t w = (uint8_t)v * 0x01010101u;
    for (; n && ((uintptr_t)p & 3); n--)
        *p++ = (uint8_t)v;
    for (; n >= 4; n -= 4, p += 4)
        *(uint32_t *)(void *)p = w;
    while (n--)
        *p++ = (uint8_t)v;
    return d;
}
#define memset ram_memset
#include "engine_c.h"
