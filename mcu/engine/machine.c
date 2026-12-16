/*
 * The register machine: see machine.h. Register semantics as the Arty's engine (fpga/rtl, design 4.8),
 * so the same vectors (tools/RtlVectors --software) pass on the PC and on the board.
 */
#include "machine.h"
#include <string.h>

enum { CAP_OFF, CAP_ARMED, CAP_RUNNING, CAP_DONE };

void (*m_stream_push)(uint64_t sample);
enum { AT_RUN_START = 1, AT_NEXT_FRAME = 2, ON_RISING_A = 3 };

static int32_t sext25(uint64_t d) { return (int32_t)((uint32_t)(d & 0x1FFFFFF) << 7) >> 7; }

/* the entries of a bank that use an integrator unit take its gain */
static void gains_into(ac_machine_t *m, int bank, int unit)
{
    ac_bank_t *b = &m->banks[bank];
    for (int i = 0; i < AC_MAX_ENTRIES; i++)
        if (b->entries[i].kind == AC_INTEGRATOR && b->entries[i].st == unit)
            b->entries[i].gain = m->gains[bank][unit];
}

void m_init(ac_machine_t *m)
{
    memset(m, 0, sizeof *m);
    for (int b = 0; b < 2; b++)
        for (int f = 0; f < M_FUNCTIONS; f++)
            m->banks[b].functions[f] = m->functions[b][f];
    ac_engine_t *e = &m->e;
    e->mode = AC_IC;
    e->requested = AC_IC;
    e->live = &m->banks[0];
    m->cap_decimation = 1;
    m->cap_length = 1;
}

static void element(ac_machine_t *m, int bank, int i, uint64_t d)
{
    ac_entry_t *en = &m->banks[bank].entries[i];
    int unit = (int)(d >> 11) & 0xF;
    en->out = (uint16_t)(d & 0xFF);
    en->kind = (uint8_t)((d >> 8) & 7);
    en->first = (uint16_t)((d >> 15) & 0x3FF);
    en->count = (uint16_t)((d >> 25) & 0x3FF);
    en->split = (uint16_t)((d >> 35) & 0x3FF);
    en->fn = (int8_t)unit;
    en->st = (uint8_t)(en->kind == AC_GENERATOR ? M_INTEGRATORS + unit : unit);
    en->gain = en->kind == AC_INTEGRATOR ? m->gains[bank][unit] : 0;
    ac_bank_update(&m->banks[bank]);
}

static void arm(ac_machine_t *m, int mode)
{
    m->cap_mode = (uint8_t)mode;
    m->cap_state = mode == 0 ? CAP_OFF : CAP_ARMED;
    m->cap_count = 0;
    m->cap_waited = 0;
    m->cap_timed_out = 0;
}

void m_write(ac_machine_t *m, uint32_t a, uint64_t d)
{
    ac_engine_t *e = &m->e;
    if (a < 0x0100) {
        e->values[a] = (int32_t)(uint32_t)d;
        return;
    }
    if (a >= M_FUNCTION && a < M_FUNCTION + 0x4000) {
        uint32_t o = a - M_FUNCTION, bank = o >> 13, fn = (o >> 11) & 3, k = o & 0x7FF;
        if (k < M_POINTS)
            m->functions[bank][fn][k] = (int32_t)(uint32_t)d;
        return;
    }
    if (a >= M_ELEMENT && a < M_ELEMENT + 0x200) {
        uint32_t o = a - M_ELEMENT;
        if ((o & 0xFF) < AC_MAX_ENTRIES)
            element(m, (int)(o >> 8), (int)(o & 0xFF), d);
        return;
    }
    if (a >= M_TERM && a < M_TERM + 0x400) {
        uint32_t o = a - M_TERM;
        ac_term_t *t = &m->banks[o >> 9].terms[o & 0x1FF];
        t->coef = sext25(d);
        t->slot = (uint16_t)((d >> 25) & 0xFF);
        return;
    }
    if (a >= M_GAIN && a < M_GAIN + 32) {
        int bank = (int)((a - M_GAIN) >> 4), unit = (int)((a - M_GAIN) & 15);
        m->gains[bank][unit] = (int64_t)d;
        gains_into(m, bank, unit);
        return;
    }
    if (a >= M_GENERATOR && a < M_GENERATOR + 32) {
        int o = (int)(a - M_GENERATOR), bank = o >> 4, g = (o >> 2) & 3, f = o & 3;
        ac_generator_t *gen = &m->banks[bank].generators[g];
        if (f == 0) gen->step = (int64_t)d;
        else if (f == 1) gen->amp = sext25(d);
        else if (f == 2) gen->wave = (uint8_t)d;
        return;
    }
    if (a >= M_INPUT_MAP && a < M_INPUT_MAP + M_INPUTS) {
        m->input_map[a - M_INPUT_MAP] = (uint32_t)d;
        return;
    }
    if (a >= M_PIN_MAP && a < M_PIN_MAP + M_PINS) {
        m->pin_map[a - M_PIN_MAP] = (uint32_t)d & 0x1FF;
        return;
    }
    if (a >= M_LED_MAP && a < M_LED_MAP + M_LEDS) {
        m->led_map[a - M_LED_MAP] = (uint32_t)d & 0x1FF;
        return;
    }
    switch (a) {
    case M_STREAM:        m->stream_decim = (uint32_t)d; m->stream_left = 0; return;   /* the next OP frame is sampled */
    case M_MODE:          if (d <= AC_HOLD) ac_set_mode(e, (int)d); return;
    case M_IC_FRAMES:     m->ic_frames = (int64_t)d; return;
    case M_OP_FRAMES:     m->op_frames = (int64_t)d; return;
    case M_START:
        if (d == 1) ac_start_repetitive(e, m->ic_frames, m->op_frames);
        else if (d == 2) ac_start_single(e, m->ic_frames, m->op_frames);
        return;
    case M_PERIOD:        m->period = (uint32_t)d; return;
    case M_STEP:          m->steps += (uint32_t)d; return;
    case M_BANK:          ac_switch(e, &m->banks[d & 1]); return;
    case M_CLEAR_STATES:
        for (int k = 0; k < M_INTEGRATORS + M_GENERATORS; k++)
            if (d >> k & 1)
                e->state[k] = 0;
        return;
    case M_ELEMENT_COUNT:
    case M_ELEMENT_COUNT + 1: {
        ac_bank_t *b = &m->banks[a - M_ELEMENT_COUNT];
        b->nentries = (uint16_t)(d > AC_MAX_ENTRIES ? AC_MAX_ENTRIES : d);
        ac_bank_update(b);
        return;
    }
    case M_CAPTURE_SLOTS:
        for (int c = 0; c < 4; c++)
            m->cap_slots[c] = (uint8_t)(d >> 8 * c);
        return;
    case M_CAPTURE_DECIM:   m->cap_decimation = d < 1 ? 1 : (int64_t)d; return;
    case M_CAPTURE_LENGTH:  m->cap_length = d < 1 ? 1 : d > M_CAPTURE_SAMPLES ? M_CAPTURE_SAMPLES : (uint32_t)d; return;
    case M_CAPTURE_TIMEOUT: m->cap_timeout = (int64_t)d; return;
    case M_CAPTURE_ARM:     arm(m, (int)(d & 3)); return;
    default: return;
    }
}

uint64_t m_read(const ac_machine_t *m, uint32_t a)
{
    const ac_engine_t *e = &m->e;
    if (a >= M_INPUT_MAP && a < M_INPUT_MAP + M_INPUTS)
        return m->input_result[a - M_INPUT_MAP] | (uint32_t)m->input_count[a - M_INPUT_MAP] << 16;
    if (a >= M_PIN_MAP && a < M_PIN_MAP + M_PINS)
        return m->pin_map[a - M_PIN_MAP] | (uint32_t)m_pin(m, (int)(a - M_PIN_MAP)) << 16;
    if (a >= M_READ_DAC && a < M_READ_DAC + 4)
        return m_dac(m, (int)(a - M_READ_DAC));
    if (a >= M_LED_MAP && a < M_LED_MAP + M_LEDS)
        return m->led_map[a - M_LED_MAP] | (uint32_t)m_led(m, (int)(a - M_LED_MAP)) << 16;
    if (a >= M_READ_CAPTURE) {
        uint32_t o = a - M_READ_CAPTURE, c = o >> 12, i = o & 0xFFF;
        return c < 4 ? m->capture[c][i] : 0;
    }
    if (a < 0x0100)
        return (uint32_t)e->values[a];
    if (a < 0x0200)
        return (uint32_t)e->peak[a - 0x0100];
    if (a < 0x0208) {
        uint32_t w = 0, base = (a - M_READ_OVERLOAD) * 32;
        for (int b = 0; b < 32; b++)
            if (e->overload[base + b])
                w |= 1u << b;
        return w;
    }
    if (a >= M_READ_STATE && a < M_READ_STATE + M_INTEGRATORS)
        return (uint64_t)e->state[a - M_READ_STATE];
    if (a >= M_READ_PHASE && a < M_READ_PHASE + M_GENERATORS)
        return (uint64_t)e->state[M_INTEGRATORS + a - M_READ_PHASE];
    switch (a) {
    case M_READ_STATUS:
        return (uint64_t)(e->mode & 3) | (uint64_t)(e->any_overload ? 4 : 0)
               | (uint64_t)(e->live == &m->banks[1] ? 8 : 0)
               | (uint64_t)(m->steps == 0 ? 16 : 0);
    case M_READ_FRAMES:     return (uint64_t)e->frames;
    case M_READ_RUN_FRAMES: return (uint64_t)e->run_frames;
    case M_READ_LAST:       return m->last_clocks;
    case M_READ_MAX:        return m->max_clocks;
    case M_READ_LATE:       return m->late;
    case M_READ_IRQ_LAST:   return m->irq_last;
    case M_READ_IRQ_MAX:    return m->irq_max;
    case M_READ_CAP_STATUS:
        return (uint64_t)(m->cap_count & 0x1FFF) | (uint64_t)m->cap_state << 16 | (uint64_t)m->cap_timed_out << 18;
    case M_READ_CAP_TRIG:   return (uint64_t)m->cap_trigger;
    default: return 0;
    }
}

/* CaptureModel.AfterFrame */
static void capture(ac_machine_t *m)
{
    const ac_engine_t *e = &m->e;
    if (e->mode != AC_OP)
        return;
    int32_t v[4];
    for (int c = 0; c < 4; c++)
        v[c] = e->values[m->cap_slots[c]];
    if (m->stream_decim) {                         /* the stream (fanacom_top.v): every decimation-th OP frame */
        if (m->stream_left == 0) {
            m->stream_left = m->stream_decim - 1;
            if (m_stream_push)
                m_stream_push((uint64_t)((uint32_t)v[0] >> 16) | (uint64_t)((uint32_t)v[1] >> 16) << 16
                              | (uint64_t)((uint32_t)v[2] >> 16) << 32 | (uint64_t)((uint32_t)v[3] >> 16) << 48);
        } else {
            m->stream_left--;
        }
    }
    if (m->cap_state == CAP_ARMED) {
        int edge = m->cap_prev_valid && m->cap_prev_a < 0 && v[0] >= 0;
        int timeout = m->cap_timeout != 0 && m->cap_waited >= m->cap_timeout;
        int trigger = m->cap_mode == AT_RUN_START ? e->run_frames == 1
                    : m->cap_mode == AT_NEXT_FRAME ? 1
                    : m->cap_mode == ON_RISING_A ? edge || timeout : 0;
        if (trigger) {
            m->cap_state = CAP_RUNNING;
            m->cap_phase = 0;
            m->cap_count = 0;
            m->cap_trigger = e->run_frames;
            m->cap_timed_out = (uint8_t)(m->cap_mode == ON_RISING_A && !edge);
        } else {
            m->cap_waited++;
        }
    }
    if (m->cap_state == CAP_RUNNING) {
        if (m->cap_phase == 0) {
            for (int c = 0; c < 4; c++)
                m->capture[c][m->cap_count] = (uint32_t)v[c];
            if (++m->cap_count == m->cap_length)
                m->cap_state = CAP_DONE;
        }
        m->cap_phase = m->cap_phase + 1 == m->cap_decimation ? 0 : m->cap_phase + 1;
    }
    m->cap_prev_a = v[0];
    m->cap_prev_valid = 1;
}

void m_frame(ac_machine_t *m)
{
    ac_frame(&m->e);
    capture(m);
}

void m_input(ac_machine_t *m, int n, uint16_t result)
{
    m->input_result[n] = result;
    m->input_count[n]++;
    uint32_t map = m->input_map[n];
    if (map & 0x100) {
        int32_t v = (int32_t)result - (int32_t)(map >> 16);
        if (v > 40960) v = 40960;
        if (v < -40960) v = -40960;
        m->e.values[map & 0xFF] = v * 32768;
    }
}

int m_pin(const ac_machine_t *m, int k)
{
    uint32_t map = m->pin_map[k];
    return (map & 0x100) ? m->e.decision[map & 0xFF] : 0;
}

uint16_t m_dac(const ac_machine_t *m, int c)
{
    int64_t x = m->e.values[m->cap_slots[c]];
    int64_t s = (x - (x >> 2)) + ((x >> 4) - (x >> 6)) + (x >> 8);
    int64_t q = s >> 15;
    return (uint16_t)(q > 32767 ? 65535 : q < -32767 ? 1 : q + 32768);
}

uint16_t m_led(const ac_machine_t *m, int j)
{
    uint32_t map = m->led_map[j];
    if (!(map & 0x100))
        return 0;
    int32_t v = m->e.values[map & 0xFF];
    return (uint16_t)(v < 0 ? 0 : v >= 1 << 30 ? 65535 : v >> 14);
}
