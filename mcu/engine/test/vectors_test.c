/*
 * The C engine against FANACOM's model on the PC: replays the vector files of mcu/tools/EngineVectors
 * and compares every frame's values, the peaks, the overload lamps and the integrator and generator
 * states, bit for bit.
 *
 *   vectors_test <vectors.lst>
 */
#include "../engine.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE (1 << 17)

static char line[LINE];
static ac_engine_t engine;

typedef struct {
    ac_table_t t;
    ac_entry_t entries[AC_MAX_ENTRIES];
    ac_term_t terms[AC_MAX_TERMS];
    int32_t fn[AC_MAX_FUNCTIONS][1025];
    const int32_t *fns[AC_MAX_FUNCTIONS];
    ac_generator_t gens[AC_MAX_GENS];
    ac_constant_t consts[AC_MAX_SLOTS];
    uint16_t inputs[AC_MAX_SLOTS];
} table_store_t;

static table_store_t store;

static int check_mul(void)
{
#if defined(__SIZEOF_INT128__)
    uint64_t x = 88172645463325252ULL;
    int bad = 0;
    for (int k = 0; k < 2000000; k++) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        int64_t a = (int64_t)x >> (x & 31);
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        int64_t b = (int64_t)x >> (x & 31);
        int64_t want = (int64_t)(((__int128)a * b + ((__int128)1 << 33)) >> 34);
        if (ac_mul_shr34(a, b) != want && bad++ < 5)
            printf("mul_shr34(%" PRId64 ", %" PRId64 ") wrong\n", a, b);
    }
    printf("mul_shr34: 2,000,000 random products, %d wrong\n", bad);
    return bad;
#else
    return 0;
#endif
}

static int read_table(FILE *f)
{
    memset(&store, 0, sizeof store);
    ac_table_t *t = &store.t;
    int ne = 0, nm = 0, nu = 0, ng = 0, nk = 0, ni = 0;
    while (fgets(line, LINE, f)) {
        char *p = line;
        char c = *p;
        if (c == '#')
            continue;
        if (c == 'X')
            break;
        p += 2;
        switch (c) {
        case 'T': {
            unsigned a[7];
            sscanf(p, "%u %u %u %u %u %u %u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]);
            t->nslots = a[0]; t->nentries = a[1]; t->nterms = a[2]; t->nfunctions = a[3];
            t->ngenerators = a[4]; t->nconstants = a[5]; t->ninputs = a[6];
            if (a[0] > AC_MAX_SLOTS || a[1] > AC_MAX_ENTRIES || a[2] > AC_MAX_TERMS || a[3] > AC_MAX_FUNCTIONS || a[4] > AC_MAX_GENS) {
                printf("table too big for the engine: %u slots %u entries %u terms\n", a[0], a[1], a[2]);
                return -1;
            }
            break;
        }
        case 'E': {
            int kind, out, first, count, split, fn;
            long long gain;
            sscanf(p, "%d %d %d %d %d %lld %d", &kind, &out, &first, &count, &split, &gain, &fn);
            ac_entry_t *e = &store.entries[ne++];
            e->kind = (uint8_t)kind; e->out = (uint16_t)out; e->first = (uint16_t)first;
            e->count = (uint16_t)count; e->split = (uint16_t)split; e->gain = gain; e->fn = (int8_t)fn;
            break;
        }
        case 'M': {
            int slot; long long coef;
            sscanf(p, "%d %lld", &slot, &coef);
            store.terms[nm].slot = (uint16_t)slot;
            store.terms[nm++].coef = (int32_t)coef;
            break;
        }
        case 'U': {
            for (int i = 0; i < 1025; i++)
                store.fn[nu][i] = (int32_t)strtoll(p, &p, 10);
            store.fns[nu] = store.fn[nu];
            nu++;
            break;
        }
        case 'G': {
            int w; long long step, amp;
            sscanf(p, "%d %lld %lld", &w, &step, &amp);
            store.gens[ng].wave = (uint8_t)w; store.gens[ng].step = step; store.gens[ng++].amp = (int32_t)amp;
            break;
        }
        case 'K': {
            int slot; long long v;
            sscanf(p, "%d %lld", &slot, &v);
            store.consts[nk].slot = (uint16_t)slot;
            store.consts[nk++].value = (int32_t)v;
            break;
        }
        case 'I':
            store.inputs[ni++] = (uint16_t)atoi(p);
            break;
        }
    }
    t->entries = store.entries; t->terms = store.terms; t->functions = store.fns;
    t->generators = store.gens; t->constants = store.consts; t->inputs = store.inputs;
    return ne == t->nentries && nm == t->nterms ? 0 : -1;
}

static int run_file(const char *path, long *frames_out)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("%s: cannot open\n", path);
        return 1;
    }
    char title[256] = "";
    if (fgets(line, LINE, f) && line[0] == '#') {
        strncpy(title, line + 2, sizeof title - 1);
        title[strcspn(title, "\r\n")] = 0;
    }
    if (read_table(f) != 0) {
        fclose(f);
        printf("%s: bad table\n", path);
        return 1;
    }
    ac_init(&engine, &store.t);
    static int32_t coef[AC_MAX_TERMS];
    long frames = 0, checks = 0, states = 0, bad = 0;
    while (fgets(line, LINE, f)) {
        char *p = line;
        if (!strncmp(p, "END", 3))
            break;
        if (!strncmp(p, "MODE ", 5)) {
            ac_set_mode(&engine, atoi(p + 5));
        } else if (!strncmp(p, "COEF ", 5)) {
            p += 5;
            for (int i = 0; i < store.t.nterms; i++)
                coef[i] = (int32_t)strtoll(p, &p, 10);
            ac_set_coefficients(&engine, coef, store.t.nterms);
        } else if (!strncmp(p, "REP ", 4)) {
            long long ic, op;
            sscanf(p + 4, "%lld %lld", &ic, &op);
            ac_start_repetitive(&engine, ic, op);
        } else if (!strncmp(p, "SINGLE ", 7)) {
            long long ic, op;
            sscanf(p + 7, "%lld %lld", &ic, &op);
            ac_start_single(&engine, ic, op);
        } else if (!strncmp(p, "LOAD", 4)) {
            ac_load(&engine, &store.t);
        } else if (p[0] == 'V') {
            int slot; long long v;
            sscanf(p + 2, "%d %lld", &slot, &v);
            ac_set_input(&engine, slot, (int32_t)v);
        } else if (p[0] == 'F') {
            ac_frame(&engine);
            frames++;
            p += 2;
            long mode = strtol(p, &p, 10);
            long long fr = strtoll(p, &p, 10), run = strtoll(p, &p, 10);
            long any = strtol(p, &p, 10);
            int ok = mode == engine.mode && fr == engine.frames && run == engine.run_frames && any == engine.any_overload;
            int first_bad = -1;
            for (int s = 0; s < store.t.nslots; s++) {
                uint32_t v = (uint32_t)strtoul(p, &p, 16);
                if (v != (uint32_t)engine.values[s] && first_bad < 0)
                    first_bad = s;
            }
            if (!ok || first_bad >= 0) {
                if (bad < 5)
                    printf("  frame %ld: mode %ld/%d frames %lld/%lld run %lld/%lld overload %ld/%d first slot %d\n",
                           frames, mode, engine.mode, fr, (long long)engine.frames, run, (long long)engine.run_frames,
                           any, engine.any_overload, first_bad);
                bad++;
            }
        } else if (p[0] == 'P') {
            p += 2;
            checks++;
            for (int s = 0; s < store.t.nslots; s++) {
                uint32_t v = (uint32_t)strtoul(p, &p, 16);
                if (v != (uint32_t)engine.peak[s]) {
                    if (bad < 5) printf("  frame %ld: peak of slot %d\n", frames, s);
                    bad++;
                    break;
                }
            }
        } else if (p[0] == 'O') {
            p += 2;
            for (int w = 0; w * 32 < store.t.nslots; w++) {
                uint32_t want = (uint32_t)strtoul(p, &p, 16), got = 0;
                for (int b = 0; b < 32 && w * 32 + b < store.t.nslots; b++)
                    if (engine.overload[w * 32 + b])
                        got |= 1u << b;
                if (want != got) {
                    if (bad < 5) printf("  frame %ld: overload word %d %08X/%08X\n", frames, w, want, got);
                    bad++;
                }
            }
        } else if (p[0] == 'S') {
            p += 2;
            int i = (int)strtol(p, &p, 10);
            uint64_t want = strtoull(p, &p, 16);
            states++;
            if ((uint64_t)engine.state[i] != want) {
                if (bad < 5) printf("  frame %ld: state of entry %d\n", frames, i);
                bad++;
            }
        }
    }
    fclose(f);
    printf("%s  %-40s %6ld frames %4ld checkpoints %5ld states  %s\n", path + (strlen(path) > 6 ? strlen(path) - 6 : 0), title, frames,
           checks, states, bad ? "DIFFER" : "equal");
    *frames_out += frames;
    return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: vectors_test <vectors.lst>\n");
        return 2;
    }
    int failed = check_mul() ? 1 : 0;
    FILE *l = fopen(argv[1], "r");
    if (!l) {
        fprintf(stderr, "cannot open %s\n", argv[1]);
        return 2;
    }
    char path[1024];
    int files = 0;
    long frames = 0;
    while (fgets(path, sizeof path, l)) {
        path[strcspn(path, "\r\n")] = 0;
        if (!path[0])
            continue;
        files++;
        failed += run_file(path, &frames);
    }
    fclose(l);
    printf("%d files, %ld frames: %s\n", files, frames, failed ? "FAILED" : "ALL EQUAL");
    return failed ? 1 : 0;
}
