/*
 * The analog engine in C (design/mcu-port.md, section 4.1): a line-by-line translation of FANACOM's
 * bit-exact model analog/engine/AnalogComputer.Engine/Engine.cs, semi-implicit pass only. Integer
 * arithmetic only, so it gives the model's bits on any processor.
 *
 * Formats as Formats.Default: values Q2.30 (int32), coefficients Q5.20 (25 bits), integrator states
 * Q2.46 (int64), generator phase 48 bits. The table comes from the IDE's translator; the integrator
 * gains (k0 * h * 2^50) are computed there.
 */
#ifndef AC_ENGINE_H
#define AC_ENGINE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC_MAX_SLOTS     256
#define AC_MAX_ENTRIES   128
#define AC_MAX_TERMS     512
#define AC_MAX_FUNCTIONS 8
#define AC_MAX_GENS      8
#define AC_MAX_STATES    AC_MAX_ENTRIES   /* integrator and generator states, by the entries' st */

enum ac_kind { AC_SUMMER, AC_INTEGRATOR, AC_MULTIPLIER, AC_FUNCTION, AC_COMPARATOR, AC_SCALE, AC_GENERATOR };
enum ac_mode { AC_IC, AC_OP, AC_HOLD };
enum ac_wave { AC_SINE, AC_RAMP, AC_SQUARE };

/* One element in evaluation order (TableEntry). */
typedef struct {
    int64_t  gain;      /* integrators: G = k0 * h * 2^(StateFrac - ValueFrac + GainShift) */
    uint8_t  kind;      /* enum ac_kind */
    int8_t   fn;        /* function table or generator index */
    uint16_t out;       /* output slot */
    uint16_t first;     /* first term */
    uint16_t count;     /* terms */
    uint16_t split;     /* integrators: the first split terms are the IC */
    uint8_t  st;        /* integrators and generators: the state's index (the table API: the entry's;
                           the register machine: the unit's, as the Arty keeps states in its units) */
} ac_entry_t;

/* An input term: a value slot times a coefficient. */
typedef struct {
    int32_t  coef;
    uint16_t slot;
} ac_term_t;

typedef struct {
    int64_t  step;      /* phase step per OP frame, 2^48 = one period */
    int32_t  amp;       /* amplitude, coefficient format */
    uint8_t  wave;      /* enum ac_wave */
} ac_generator_t;

typedef struct {
    int32_t  value;
    uint16_t slot;
} ac_constant_t;

/* A table as the translator builds it. Function tables: 1025 points in value format each. */
typedef struct {
    uint16_t nslots, nentries, nterms, nfunctions, ngenerators, nconstants, ninputs;
    const ac_entry_t *entries;
    const ac_term_t *terms;
    const int32_t *const *functions;
    const ac_generator_t *generators;
    const ac_constant_t *constants;
    const uint16_t *inputs;
} ac_table_t;

/* A table as the engine works through it: the installed one, or a bank of the register machine. */
typedef struct {
    ac_entry_t entries[AC_MAX_ENTRIES];
    ac_term_t terms[AC_MAX_TERMS];
    const int32_t *functions[AC_MAX_FUNCTIONS];
    ac_generator_t generators[AC_MAX_GENS];
    uint16_t nslots, nentries, nterms;  /* nslots: the output slots' end (peaks and lamps cleared up to it) */
    uint16_t gen_entries[AC_MAX_GENS];
    uint16_t ngen_entries;
} ac_bank_t;

typedef struct {
    /* the table the frames compute: live; own holds one installed by ac_init / ac_load */
    ac_bank_t own;
    ac_bank_t *live;
    ac_bank_t *next_bank;               /* ac_switch: becomes live at the next frame */
    const ac_table_t *table;
    const ac_table_t *pending;

    /* the machine */
    int32_t values[AC_MAX_SLOTS];
    int32_t peak[AC_MAX_SLOTS];
    uint8_t overload[AC_MAX_SLOTS];
    uint8_t decision[AC_MAX_SLOTS];     /* a comparator's last decision (control >= 0), by its output slot */
    int64_t state[AC_MAX_STATES];
    uint8_t any_overload;
    uint16_t lamps_end;                 /* overload lamps and peaks are 0 from here on (a bank switch clears less) */

    /* modes and the sequencer */
    uint8_t mode, requested, sequence, phase;
    int64_t phase_left, ic_frames, op_frames;
    int64_t frames, run_frames;
} ac_engine_t;

void ac_init(ac_engine_t *e, const ac_table_t *t);
/* A new table, switched to at the next frame; values and states carry over. */
void ac_load(ac_engine_t *e, const ac_table_t *t);
/* New coefficients for the same table (count = nterms). */
void ac_set_coefficients(ac_engine_t *e, const int32_t *coefficients, int count);
void ac_set_mode(ac_engine_t *e, int mode);
void ac_start_repetitive(ac_engine_t *e, int64_t ic, int64_t op);
void ac_start_single(ac_engine_t *e, int64_t ic, int64_t op);
/* An analog input, raw value format (limited to +-1.25 MU). */
void ac_set_input(ac_engine_t *e, int slot, int32_t raw);
void ac_frame(ac_engine_t *e);

/* The register machine (machine.c): a bank becomes live at the next frame; its overload lamps and
   peaks start afresh, values and states stay (the Arty's bank switch). */
void ac_switch(ac_engine_t *e, ac_bank_t *b);
/* The generator list and nslots of a bank whose entries changed. */
void ac_bank_update(ac_bank_t *b);

/* (a * b + 2^33) >> 34 in 128 bits, the low 64 bits of the result (as C#'s (long)(Int128 ...)). */
int64_t ac_mul_shr34(int64_t a, int64_t b);

#ifdef __cplusplus
}
#endif

#endif
