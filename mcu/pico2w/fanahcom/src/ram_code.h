/* Core 1 must not touch the flash: it would wait for core 0's accesses (design/pico2w-results.md, 6). A
   declaration with RAM(name) before the definition puts the function into RAM. */
#ifndef RAM_CODE_H
#define RAM_CODE_H
#include <stddef.h>
#include <stdint.h>
#define RAM(name) __attribute__((section(".time_critical." name)))

/* the library's memset is in the flash */
static void *ram_memset(void *d, int v, size_t n) RAM("ram_memset") __attribute__((noinline, unused, optimize("no-tree-loop-distribute-patterns")));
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
#endif
