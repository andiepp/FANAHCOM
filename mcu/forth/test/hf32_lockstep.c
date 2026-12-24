/*
 * hf32_run (the fast path) against hf32_step: the same random programs on two machines, the whole state compared.
 * Half of the addresses point into the RAM, some at the I/O space; the programs overwrite themselves.
 *
 *   hf32_lockstep [programs] [seed]
 */
#include "../hf32sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static hf32_t a, b;
static hf32_shared_t sa, sb;
static uint8_t image[HF32_RAM_BYTES];
static uint64_t x = 88172645463325252ULL;

static uint32_t rnd(void) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (uint32_t)(x >> 16); }

static uint32_t instruction(void)
{
    uint32_t v = rnd(), k = rnd() % 16;
    if (k < 3) return 0x80000000u | (v & 0x1FFFF);                              /* a RAM address or a number */
    if (k == 3) return 0x80000000u | 0x100000u | (v & 0x1FFF);                  /* the I/O space */
    if (k == 4) return 0x80000000u | v;
    if (k < 7) return (rnd() % 3) << 29 | (v & 0x7FFF);                         /* jump, 0branch, call */
    if (k < 13) return 0x60000000u | (v & 0x003F803Fu) | (rnd() % 27) << 22 | (rnd() % 8 == 0 ? 0x10000000u : 0);
    return 0x60000000u | v;                                                     /* with the float side, all operations */
}

int main(int argc, char **argv)
{
    long programs = argc > 1 ? atol(argv[1]) : 300;
    if (argc > 2) x ^= strtoull(argv[2], 0, 10) * 0x9E3779B97F4A7C15ULL;
    uint64_t total = 0;
    for (long p = 0; p < programs; p++) {
        for (uint32_t i = 0; i < HF32_RAM_BYTES; i += 4) {
            uint32_t v = instruction();
            memcpy(image + i, &v, 4);
        }
        memset(&sa, 0, sizeof sa); memset(&sb, 0, sizeof sb);
        hf32_shared_init(&sa); hf32_shared_init(&sb);
        hf32_init(&a, &sa, image, sizeof image, 0);
        hf32_init(&b, &sb, image, sizeof image, 0);
        uint8_t in[64];
        for (unsigned i = 0; i < sizeof in; i++) in[i] = (uint8_t)rnd();
        hf32_input(&a, in, sizeof in); hf32_input(&b, in, sizeof in);
        for (int round = 0; round < 400; round++) {
            uint32_t k = hf32_run(&a, 1 + rnd() % 200);
            for (uint32_t i = 0; i < k; i++) hf32_step(&b);
            total += k;
            a.sh = b.sh = 0;
            int same = !memcmp(&a, &b, sizeof a);
            a.sh = &sa; b.sh = &sb;
            if (!same || memcmp(&sa, &sb, sizeof sa)) {
                printf("DIFFER: program %ld, round %d, pc %x and %x, t %x and %x\n", p, round, a.pc, b.pc, a.t, b.t);
                return 1;
            }
        }
    }
    printf("%ld programs, %llu instructions: equal\n", programs, (unsigned long long)total);
    return 0;
}
