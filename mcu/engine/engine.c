/*
 * The analog engine in C: Engine.cs (FANACOM's bit-exact model) translated line by line, semi-implicit
 * pass only. Every rounding and limit is the model's; see engine.h.
 */
#include "engine.h"
#if defined(__has_include)
#if __has_include("ac_config.h")
#include "ac_config.h"         /* a firmware's choices, e.g. AC_SINE_STORAGE */
#endif
#endif
#include "sine_table.h"
#include <string.h>

#define VF          30                          /* Formats.ValueFrac */
#define CF          20                          /* Formats.CoefFrac */
#define STATE_SHIFT 16                          /* StateFrac - ValueFrac */
#define ONE         (1LL << VF)
#define LIMIT       (ONE + (ONE >> 2))          /* 1.25 MU */
#define STATE_ONE   (1LL << 46)
#define STATE_LIMIT (STATE_ONE + (STATE_ONE >> 2))
#define COEF_HALF   (1LL << (CF - 1))
#define VALUE_HALF  (1LL << (VF - 1))
#define STATE_HALF  (1LL << (STATE_SHIFT - 1))
#define PHASE_BITS  48
#define PHASE_MASK  ((1LL << PHASE_BITS) - 1)
#define HALF_PERIOD (1LL << (PHASE_BITS - 1))
#define INTERVALS   1024

enum { SEQ_NONE, SEQ_REPETITIVE, SEQ_SINGLE };

#if defined(__GNUC__)
#define INLINE static inline __attribute__((always_inline))
#else
#define INLINE static inline
#endif

int64_t ac_mul_shr34(int64_t a, int64_t b)
{
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t al = (uint32_t)ua, ah = ua >> 32, bl = (uint32_t)ub, bh = ub >> 32;
    uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    uint64_t mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    uint64_t lo = (mid << 32) | (uint32_t)ll;
    uint64_t hi = hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
    if (a < 0) hi -= ub;                        /* two's complement product, 128 bits */
    if (b < 0) hi -= ua;
    uint64_t lo2 = lo + (1ULL << 33);
    hi += lo2 < lo;
    return (int64_t)((lo2 >> 34) | (hi << 30)); /* bits 97..34 */
}

INLINE int64_t clamp64(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The live bank's terms come in as a parameter: a byte store (a lamp, a decision) may alias anything in
   C, so through e->live the compiler would fetch the bank pointer again after each one. */
INLINE int64_t term_value(const ac_engine_t *e, const ac_term_t *terms, int t)
{
    const ac_term_t *x = &terms[t];
    return ((int64_t)e->values[x->slot] * x->coef + COEF_HALF) >> CF;
}

INLINE int64_t sum(const ac_engine_t *e, const ac_term_t *terms, int first, int count)
{
    const ac_term_t *x = &terms[first], *end = x + count;
    const int32_t *v = e->values;
    int64_t s = 0;
    for (; x < end; x++)
        s += ((int64_t)v[x->slot] * x->coef + COEF_HALF) >> CF;
    return s;
}

INLINE void set(ac_engine_t *e, int slot, int64_t raw)
{
    if (raw > ONE || raw < -ONE) {
        e->overload[slot] = 1;
        e->any_overload = 1;
    }
    int32_t v = (int32_t)clamp64(raw, -LIMIT, LIMIT);
    e->values[slot] = v;
    int32_t a = v < 0 ? -v : v;
    if (a > e->peak[slot])
        e->peak[slot] = a;
}

INLINE int64_t limit_state(ac_engine_t *e, int64_t s, int slot)
{
    if (s > STATE_ONE || s < -STATE_ONE) {
        e->overload[slot] = 1;
        e->any_overload = 1;
    }
    return clamp64(s, -STATE_LIMIT, STATE_LIMIT);
}

INLINE void output(ac_engine_t *e, int st, int slot)
{
    set(e, slot, -((e->state[st] + STATE_HALF) >> STATE_SHIFT));
}

INLINE int64_t interpolate(int64_t phase)
{
    int64_t index = phase >> (PHASE_BITS - 10);
    int64_t frac = (phase >> (PHASE_BITS - 32)) & 0x3FFFFF;
    int64_t y0 = ac_sine[index], y1 = ac_sine[index + 1];
    return y0 + (((y1 - y0) * frac + (1LL << 21)) >> 22);
}

INLINE int64_t wave(int w, int64_t phase)
{
    if (w == AC_SINE) return interpolate(phase);
    if (w == AC_RAMP) return (phase >> (PHASE_BITS - 1 - VF)) - ONE;
    return phase < HALF_PERIOD ? ONE : -ONE;
}

INLINE int64_t lookup(const int32_t *points, int64_t x)
{
    x = clamp64(x, -ONE, ONE);
    const int shift = VF + 1 - 10;
    int64_t u = x + ONE;
    int64_t index = u >> shift;
    if (index > INTERVALS - 1) index = INTERVALS - 1;
    int64_t frac = u - (index << shift);
    int64_t y0 = points[index], y1 = points[index + 1];
    return y0 + (((y1 - y0) * frac + (1LL << (shift - 1))) >> shift);
}

INLINE void evaluate(ac_engine_t *e, const ac_bank_t *bank, const ac_term_t *terms, const ac_entry_t *en)
{
    switch (en->kind) {
    case AC_SUMMER:
        set(e, en->out, -sum(e, terms, en->first, en->count));
        break;
    case AC_SCALE:
        set(e, en->out, term_value(e, terms, en->first));
        break;
    case AC_MULTIPLIER: {
        int64_t a = clamp64(term_value(e, terms, en->first), -LIMIT, LIMIT);
        int64_t b = clamp64(term_value(e, terms, en->first + 1), -LIMIT, LIMIT);
        set(e, en->out, (a * b + VALUE_HALF) >> VF);
        break;
    }
    case AC_FUNCTION:
        set(e, en->out, lookup(bank->functions[en->fn], term_value(e, terms, en->first)));
        break;
    case AC_GENERATOR: {
        const ac_generator_t *g = &bank->generators[en->fn];
        set(e, en->out, (wave(g->wave, e->state[en->st]) * g->amp + COEF_HALF) >> CF);
        break;
    }
    case AC_COMPARATOR: {
        int64_t c = sum(e, terms, en->first + 2, en->count - 2);
        e->decision[en->out] = c >= 0;
        set(e, en->out, term_value(e, terms, c >= 0 ? en->first : en->first + 1));
        break;
    }
    }
}

static void pass_ic(ac_engine_t *e)
{
    const ac_bank_t *b = e->live;
    const ac_term_t *terms = b->terms;
    const ac_entry_t *en = b->entries, *end = en + b->nentries;
    for (int k = 0; k < b->ngen_entries; k++)
        e->state[b->entries[b->gen_entries[k]].st] = 0;
    for (; en < end; en++) {
        if (en->kind == AC_INTEGRATOR) {
            int64_t ic = sum(e, terms, en->first, en->split);
            e->state[en->st] = limit_state(e, (int64_t)((uint64_t)ic << STATE_SHIFT), en->out);
            output(e, en->st, en->out);
        } else {
            evaluate(e, b, terms, en);
        }
    }
}

static void pass_algebraic(ac_engine_t *e)
{
    const ac_bank_t *b = e->live;
    const ac_term_t *terms = b->terms;
    const ac_entry_t *en = b->entries, *end = en + b->nentries;
    for (; en < end; en++)
        if (en->kind != AC_INTEGRATOR)
            evaluate(e, b, terms, en);
}

static void pass_semi_implicit(ac_engine_t *e)
{
    const ac_bank_t *b = e->live;
    for (int k = 0; k < b->ngen_entries; k++) {
        const ac_entry_t *g = &b->entries[b->gen_entries[k]];
        e->state[g->st] = (e->state[g->st] + b->generators[g->fn].step) & PHASE_MASK;
    }
    const ac_term_t *terms = b->terms;
    const ac_entry_t *en = b->entries, *end = en + b->nentries;
    for (; en < end; en++) {
        if (en->kind == AC_INTEGRATOR) {
            int64_t s = sum(e, terms, en->first + en->split, en->count - en->split);
            e->state[en->st] = limit_state(e, e->state[en->st] + ac_mul_shr34(s, en->gain), en->out);
            output(e, en->st, en->out);
        } else {
            evaluate(e, b, terms, en);
        }
    }
}

static void install(ac_engine_t *e, const ac_table_t *t, int carry)
{
    /* values by slot and states by entry carry over (exact for the same table; the IDE keeps names in place) */
    ac_bank_t *b = &e->own;
    for (int i = 0; i < t->nentries; i++) {
        int keep = carry && i < b->nentries && b->entries[i].kind == t->entries[i].kind
                   && (t->entries[i].kind == AC_INTEGRATOR || t->entries[i].kind == AC_GENERATOR);
        if (!keep)
            e->state[i] = 0;
    }
    if (carry) {
        for (int s = t->nslots; s < AC_MAX_SLOTS; s++)
            e->values[s] = 0;
    } else {
        memset(e->values, 0, sizeof e->values);
    }
    e->table = t;
    e->live = b;
    b->nentries = t->nentries;
    b->nterms = t->nterms;
    memcpy(b->entries, t->entries, t->nentries * sizeof *t->entries);
    for (int i = 0; i < t->nentries; i++)
        b->entries[i].st = (uint8_t)i;
    memcpy(b->terms, t->terms, t->nterms * sizeof *t->terms);
    for (int k = 0; k < t->nfunctions; k++)
        b->functions[k] = t->functions[k];
    memcpy(b->generators, t->generators, t->ngenerators * sizeof *t->generators);
    ac_bank_update(b);
    b->nslots = t->nslots;
    memset(e->overload, 0, sizeof e->overload);
    memset(e->peak, 0, sizeof e->peak);
    e->any_overload = 0;
    e->lamps_end = b->nslots;
    for (int k = 0; k < t->nconstants; k++)
        e->values[t->constants[k].slot] = t->constants[k].value;
}

void ac_init(ac_engine_t *e, const ac_table_t *t)
{
    memset(e, 0, sizeof *e);
    e->mode = AC_IC;
    e->requested = AC_IC;
    e->sequence = SEQ_NONE;
    install(e, t, 0);
}

void ac_load(ac_engine_t *e, const ac_table_t *t) { e->pending = t; }

void ac_set_coefficients(ac_engine_t *e, const int32_t *c, int count)
{
    for (int i = 0; i < count && i < e->live->nterms; i++)
        e->live->terms[i].coef = c[i];
}

void ac_bank_update(ac_bank_t *b)
{
    b->ngen_entries = 0;
    b->nslots = 0;
    for (int i = 0; i < b->nentries; i++) {
        if (b->entries[i].kind == AC_GENERATOR && b->ngen_entries < AC_MAX_GENS)
            b->gen_entries[b->ngen_entries++] = (uint16_t)i;
        if (b->entries[i].out >= b->nslots)
            b->nslots = (uint16_t)(b->entries[i].out + 1);
    }
}

void ac_switch(ac_engine_t *e, ac_bank_t *b) { e->next_bank = b; }

void ac_set_mode(ac_engine_t *e, int mode)
{
    e->sequence = SEQ_NONE;
    e->requested = (uint8_t)mode;
}

static void start_sequence(ac_engine_t *e, int s, int64_t ic, int64_t op)
{
    if (ic < 1 || op < 1)
        return;
    e->sequence = (uint8_t)s;
    e->ic_frames = ic;
    e->op_frames = op;
    e->phase = AC_IC;
    e->phase_left = ic;
}

void ac_start_repetitive(ac_engine_t *e, int64_t ic, int64_t op) { start_sequence(e, SEQ_REPETITIVE, ic, op); }
void ac_start_single(ac_engine_t *e, int64_t ic, int64_t op) { start_sequence(e, SEQ_SINGLE, ic, op); }

void ac_set_input(ac_engine_t *e, int slot, int32_t raw)
{
    e->values[slot] = (int32_t)clamp64(raw, -LIMIT, LIMIT);
}

static int next_mode(ac_engine_t *e)
{
    if (e->sequence == SEQ_NONE)
        return e->requested;
    if (e->phase_left == 0) {
        if (e->phase == AC_IC) {
            e->phase = AC_OP;
            e->phase_left = e->op_frames;
        } else if (e->sequence == SEQ_REPETITIVE) {
            e->phase = AC_IC;
            e->phase_left = e->ic_frames;
        } else {
            e->sequence = SEQ_NONE;
            e->requested = AC_HOLD;
            return AC_HOLD;
        }
    }
    e->phase_left--;
    return e->phase;
}

void ac_frame(ac_engine_t *e)
{
    if (e->pending) {
        install(e, e->pending, 1);
        e->pending = 0;
    }
    if (e->next_bank) {
        /* only the slots a live bank wrote can be lit: a whole clear would cost a 2 µs frame 700 clocks */
        uint16_t end = e->live->nslots > e->lamps_end ? e->live->nslots : e->lamps_end;
        memset(e->overload, 0, end * sizeof e->overload[0]);
        memset(e->peak, 0, end * sizeof e->peak[0]);
        e->live = e->next_bank;
        e->next_bank = 0;
        e->lamps_end = e->live->nslots;
        e->any_overload = 0;
    }
    int m = next_mode(e);
    if (m == AC_OP && e->mode != AC_OP && e->mode != AC_HOLD) {
        /* a new run starts: overload lamps and peaks show this run only (slots past nslots stay 0) */
        memset(e->overload, 0, e->live->nslots * sizeof e->overload[0]);
        memset(e->peak, 0, e->live->nslots * sizeof e->peak[0]);
        e->any_overload = 0;
        e->run_frames = 0;
    }
    e->mode = (uint8_t)m;
    if (m == AC_IC) {
        pass_ic(e);
    } else if (m == AC_HOLD) {
        pass_algebraic(e);
    } else {
        pass_semi_implicit(e);
        e->run_frames++;
    }
    e->frames++;
}
