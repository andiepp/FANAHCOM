/*
 * The C HF32 simulator on the PC, as `hf32.py run` does it: the kernel image, terminal input, run until
 * the program waits at KEY with no input left (or the step limit), then Forth's output and the status line.
 *
 *   hf32_run <image.bin> <rx.bin> <out.bin> [steps]
 *
 * It runs hf32_run, the boards' fast path; compiled with -DONE_STEP hf32_step, one instruction at a time.
 */
#include "../hf32sim.h"
#include <stdio.h>
#include <stdlib.h>

static hf32_t m;
static hf32_shared_t sh;

static uint8_t *read_file(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*size ? *size : 1);
    if (fread(b, 1, *size, f) != (size_t)*size)
        *size = 0;
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: hf32_run <image.bin> <rx.bin> <out.bin> [steps]\n");
        return 2;
    }
    long isize, rsize;
    uint8_t *image = read_file(argv[1], &isize), *rx = read_file(argv[2], &rsize);
    if (!image || !rx) {
        fprintf(stderr, "cannot read the image or the input\n");
        return 2;
    }
    uint64_t max_steps = argc > 4 ? strtoull(argv[4], 0, 10) : 50000000ULL;
    hf32_shared_init(&sh);
    hf32_init(&m, &sh, image, (uint32_t)isize, 0);
    long fed = hf32_input(&m, rx, (uint32_t)rsize);
    FILE *out = fopen(argv[3], "wb");
    static uint8_t buf[4096];
    while (m.steps < max_steps) {
#ifdef ONE_STEP
        hf32_step(&m);
#else
        hf32_run(&m, 1000);                          /* ends early after I/O: nothing else changes the rings */
#endif
        if (fed < rsize && m.rx_count < HF32_RX_SIZE)
            fed += hf32_input(&m, rx + fed, (uint32_t)(rsize - fed));
        if (m.tx_count > HF32_TX_SIZE / 2)
            fwrite(buf, 1, hf32_output(&m, buf, sizeof buf), out);
        if (fed == rsize && hf32_done(&m, 2000))
            break;
    }
    uint32_t n;
    while ((n = hf32_output(&m, buf, sizeof buf)) > 0)
        fwrite(buf, 1, n, out);
    fprintf(out, "\n[%llu instructions, dsp=%u, rsp=%u, fsp=%u, leds=%u%u%u%u]\n", (unsigned long long)m.steps,
            m.dsp, m.rsp, m.fsp, (sh.leds >> 3) & 1, (sh.leds >> 2) & 1, (sh.leds >> 1) & 1, sh.leds & 1);
    fclose(out);
    return 0;
}
