/* Core 1 must not touch the flash: it would wait for core 0's accesses (design/pico2w-results.md, 6). A
   declaration with RAM(name) before the definition puts the function into RAM. */
#ifndef RAM_CODE_H
#define RAM_CODE_H
#include <stddef.h>
#include <stdint.h>
#define RAM(name) __attribute__((section(".time_critical." name)))

/* the library's memset is in the flash; eight words a round, for a run's first frame clears the lamps and peaks */
static void *ram_memset(void *d, int v, size_t n) RAM("ram_memset") __attribute__((noinline, unused, optimize("no-tree-loop-distribute-patterns")));
static void *ram_memset(void *d, int v, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    uint32_t w = (uint8_t)v * 0x01010101u;
    for (; n && ((uintptr_t)p & 3); n--)
        *p++ = (uint8_t)v;
#ifdef __arm__
    for (; n >= 32; n -= 32)
        __asm__ volatile("strd %1, %1, [%0], #8\n\tstrd %1, %1, [%0], #8\n\t"
                         "strd %1, %1, [%0], #8\n\tstrd %1, %1, [%0], #8" : "+r"(p) : "r"(w) : "memory");
#endif
    for (; n >= 4; n -= 4, p += 4)
        *(uint32_t *)(void *)p = w;
    while (n--)
        *p++ = (uint8_t)v;
    return d;
}

/* and its memcpy (ac_load's path, which this firmware does not use) */
static void *ram_memcpy(void *d, const void *s, size_t n) RAM("ram_memcpy") __attribute__((noinline, unused, optimize("no-tree-loop-distribute-patterns")));
static void *ram_memcpy(void *d, const void *s, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    if (!(((uintptr_t)p | (uintptr_t)q) & 3))
        for (; n >= 4; n -= 4, p += 4, q += 4)
            *(uint32_t *)(void *)p = *(const uint32_t *)(const void *)q;
    while (n--)
        *p++ = *q++;
    return d;
}
#endif
