/*
 * The register machine (machine.c) against the vectors of tools/RtlVectors --software, as
 * fpga/sim/tb_engine.sv and BoardCheck's Replay replay them: every write, every frame stepped and
 * compared (mode, counters, overload, all values), peaks, lamps, states, phases and captures.
 *
 *   machine_test <vectors.lst>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include "../machine.h"

static ac_machine_t m;
static int errors, slots;
static long frames;
static char title[256];

static void fail(const char *what)
{
    if (errors++ < 10)
        printf("  %s: %s\n", title, what);
}

static int next(FILE *f, char *tok)
{
    for (;;) {
        if (fscanf(f, "%255s", tok) != 1)
            return 0;
        if (tok[0] != '#')
            return 1;
        if (fgets(title, sizeof title, f)) {
            size_t n = strlen(title);
            while (n && (title[n - 1] == '\n' || title[n - 1] == '\r'))
                title[--n] = 0;
            memmove(title, title + 1, n);
        }
    }
}

static long num(FILE *f) { char t[256]; next(f, t); return strtol(t, 0, 10); }
static uint64_t hex(FILE *f) { char t[256]; next(f, t); return strtoull(t, 0, 16); }

static void run_steps(void)
{
    while (m.steps) {
        m.steps--;
        m_frame(&m);
    }
}

static int replay(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("cannot open %s\n", path);
        return 1;
    }
    char cmd[256], msg[256];
    m_init(&m);
    errors = 0;
    frames = 0;
    int checked = 0, captures = 0;
    snprintf(title, sizeof title, "%s", path);
    while (next(f, cmd) && strcmp(cmd, "END")) {
        if (!strcmp(cmd, "N")) {
            slots = (int)num(f);
        } else if (!strcmp(cmd, "K")) {
            num(f);
        } else if (!strcmp(cmd, "W")) {
            uint32_t a = (uint32_t)hex(f);
            m_write(&m, a, hex(f));
        } else if (!strcmp(cmd, "F")) {
            long mode = num(f);
            frames = num(f);
            long run = num(f), ovl = num(f);
            m_write(&m, M_STEP, 1);
            run_steps();
            checked++;
            uint64_t st = m_read(&m, M_READ_STATUS);
            if ((long)(st & 3) != mode) { snprintf(msg, sizeof msg, "frame %ld: mode %d, model %ld", frames, (int)(st & 3), mode); fail(msg); }
            if ((long)(st >> 2 & 1) != ovl) { snprintf(msg, sizeof msg, "frame %ld: any overload, model %ld", frames, ovl); fail(msg); }
            if ((long)m_read(&m, M_READ_FRAMES) != frames) { snprintf(msg, sizeof msg, "frame count %ld", frames); fail(msg); }
            if ((long)m_read(&m, M_READ_RUN_FRAMES) != run) { snprintf(msg, sizeof msg, "frame %ld: run frames", frames); fail(msg); }
            for (int s = 0; s < slots; s++) {
                uint32_t x = (uint32_t)hex(f), got = (uint32_t)m_read(&m, M_READ_VALUE + s);
                if (got != x) { snprintf(msg, sizeof msg, "frame %ld slot %d: %08X, model %08X", frames, s, got, x); fail(msg); }
            }
        } else if (!strcmp(cmd, "P")) {
            for (int s = 0; s < slots; s++) {
                uint32_t x = (uint32_t)hex(f), got = (uint32_t)m_read(&m, M_READ_PEAK + s);
                if (got != x) { snprintf(msg, sizeof msg, "after frame %ld: peak of slot %d %08X, model %08X", frames, s, got, x); fail(msg); }
            }
        } else if (!strcmp(cmd, "O")) {
            for (int k = 0; k < 8; k++) {
                uint32_t x = (uint32_t)hex(f), got = (uint32_t)m_read(&m, M_READ_OVERLOAD + k);
                if (got != x) { snprintf(msg, sizeof msg, "after frame %ld: overload word %d %08X, model %08X", frames, k, got, x); fail(msg); }
            }
        } else if (!strcmp(cmd, "S") || !strcmp(cmd, "G")) {
            int unit = (int)num(f);
            uint64_t x = hex(f), got = m_read(&m, (cmd[0] == 'S' ? M_READ_STATE : M_READ_PHASE) + unit);
            if (got != x) { snprintf(msg, sizeof msg, "after frame %ld: %s%d state %016" PRIX64 ", model %016" PRIX64, frames, cmd, unit, got, x); fail(msg); }
        } else if (!strcmp(cmd, "C")) {
            long state = num(f), count = num(f), trig = num(f), to = num(f);
            uint64_t st = m_read(&m, M_READ_CAP_STATUS);
            if ((long)(st >> 16 & 3) != state || (long)(st & 0x1FFF) != count || (count > 0 && (long)(st >> 18 & 1) != to)) {
                snprintf(msg, sizeof msg, "after frame %ld: capture status %" PRIX64 ", model %ld %ld %ld", frames, st, state, count, to);
                fail(msg);
            }
            if (count > 0 && (long)m_read(&m, M_READ_CAP_TRIG) != trig) { snprintf(msg, sizeof msg, "after frame %ld: capture trigger", frames); fail(msg); }
            for (int c = 0; c < 4; c++)
                for (long i = 0; i < count; i++) {
                    uint32_t x = (uint32_t)hex(f), got = (uint32_t)m_read(&m, M_READ_CAPTURE + c * 0x1000 + (uint32_t)i);
                    if (got != x) { snprintf(msg, sizeof msg, "after frame %ld: capture %d sample %ld %08X, model %08X", frames, c, i, got, x); fail(msg); }
                }
            captures++;
        } else {
            snprintf(msg, sizeof msg, "unknown line %s", cmd);
            fail(msg);
            break;
        }
    }
    fclose(f);
    printf("%s %-58s frames %5d  captures %d  mismatches %d\n", errors ? "FAIL" : "PASS", title, checked, captures, errors);
    return errors;
}

/* the outside world's registers (the Arty wrapper's): input maps, comparator pins, DAC codes */
static int outside_world(void)
{
    int bad = 0;
#define EXPECT(c, what) do { if (!(c)) { printf("  outside world: %s\n", what); bad++; } } while (0)
    m_init(&m);
    m_write(&m, M_INPUT_MAP, 5 | 0x100 | (uint64_t)M_ZERO_CODE << 16);
    m_input(&m, 0, 0xC000);
    EXPECT(m.e.values[5] == 1 << 29, "0xC000 is +0.5 MU in its slot");
    m_input(&m, 0, 0xFFFF);
    EXPECT(m.e.values[5] == 0x7FFF * 32768, "0xFFFF is the top of the range");
    EXPECT(m_read(&m, M_INPUT_MAP) == (0xFFFF | 2u << 16), "the result and two conversions read back");
    m_write(&m, M_INPUT_MAP, 5);                          /* off: the slot keeps its value */
    m_input(&m, 0, 0x8000);
    EXPECT(m.e.values[5] == 0x7FFF * 32768, "an input that is off leaves its slot alone");
    m_write(&m, M_INPUT_MAP + 1, 6 | 0x100 | 0x7000u << 16);
    m_input(&m, 1, 0x0000);
    EXPECT(m.e.values[6] == -28672 * 32768, "its own zero code");
    m_write(&m, M_VALUE + 7, 1u << 30);
    m_write(&m, M_VALUE + 8, (uint32_t)-(1 << 30));
    m_write(&m, M_CAPTURE_SLOTS, 7 | 8 << 8 | 9 << 16);
    EXPECT(m_read(&m, M_READ_DAC) == 59008 && m_read(&m, M_READ_DAC + 1) == 6528 && m_read(&m, M_READ_DAC + 2) == 32768,
           "DAC codes of +1, -1 and 0 MU (HardwareImage.DacCode)");
    m.e.decision[7] = 1;
    m_write(&m, M_PIN_MAP, 7 | 0x100);
    m_write(&m, M_PIN_MAP + 1, 7);
    EXPECT(m_read(&m, M_PIN_MAP) == (0x107 | 1u << 16) && m_read(&m, M_PIN_MAP + 1) == 7, "a pin that is on shows its comparator");
    printf("%s outside world registers, %d failures\n", bad ? "FAIL" : "PASS", bad);
    return bad;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: machine_test <vectors.lst>\n");
        return 2;
    }
    FILE *l = fopen(argv[1], "r");
    if (!l) {
        printf("cannot open %s\n", argv[1]);
        return 2;
    }
    char line[1024];
    int files = 0, total = 0;
    while (fgets(line, sizeof line, l)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = 0;
        if (!n)
            continue;
        files++;
        total += replay(line);
    }
    fclose(l);
    total += outside_world();
    printf("%s: %d files and the outside world, %d mismatches\n", total ? "FAILED" : "ALL PASS", files, total);
    return total ? 1 : 0;
}
