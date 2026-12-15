/*
 * The register machine (design/mcu-port.md 4.5): the Arty engine's register map (FANACOM's
 * HardwareImage) on the C engine, with the Teensy 4.1's table words (SoftwareImage). Everything the
 * board's protocol writes and reads goes through m_write and m_read; frames come from m_frame, in
 * the firmware from a timer interrupt (Period) or for the Step register. No board headers: the PC
 * test (test/machine_test.c) replays the vectors through it.
 */
#ifndef AC_MACHINE_H
#define AC_MACHINE_H

#include "engine.h"

#ifdef __cplusplus
extern "C" {
#endif

#define M_INTEGRATORS     16
#define M_GENERATORS      4
#define M_FUNCTIONS       4
#define M_POINTS          1025
#define M_CAPTURE_SAMPLES 4096

/* write addresses (HardwareImage, SoftwareImage) */
#define M_VALUE           0x0000
#define M_MODE            0x0100
#define M_IC_FRAMES       0x0101
#define M_OP_FRAMES       0x0102
#define M_START           0x0103
#define M_PERIOD          0x0104
#define M_STEP            0x0105
#define M_BANK            0x0106
#define M_CLEAR_STATES    0x0107
#define M_ELEMENT_COUNT   0x0108
#define M_CAPTURE_SLOTS   0x010A
#define M_CAPTURE_DECIM   0x010B
#define M_CAPTURE_LENGTH  0x010C
#define M_CAPTURE_ARM     0x010D
#define M_CAPTURE_TIMEOUT 0x010E
#define M_GAIN            0x0200
#define M_GENERATOR       0x0240
#define M_ELEMENT         0x1000
#define M_TERM            0x1800
#define M_FUNCTION        0x4000

/* read addresses */
#define M_READ_VALUE      0x0000
#define M_READ_PEAK       0x0100
#define M_READ_OVERLOAD   0x0200
#define M_READ_STATUS     0x0300
#define M_READ_FRAMES     0x0301
#define M_READ_RUN_FRAMES 0x0302
#define M_READ_LAST       0x0303
#define M_READ_MAX        0x0304
#define M_READ_LATE       0x0305
#define M_READ_CAP_STATUS 0x0306
#define M_READ_CAP_TRIG   0x0307
#define M_READ_STATE      0x0310
#define M_READ_PHASE      0x0320
#define M_READ_CAPTURE    0x8000

typedef struct {
    ac_engine_t e;
    ac_bank_t banks[2];
    int64_t gains[2][M_INTEGRATORS];
    int32_t functions[2][M_FUNCTIONS][M_POINTS];

    /* the sequencer's registers */
    int64_t ic_frames, op_frames;

    /* pacing: the firmware runs the frames, the machine keeps the registers */
    uint32_t period;              /* clocks per frame, 0: frames only on Step */
    uint32_t steps;               /* frames still to compute for Step */
    uint32_t last_clocks, max_clocks, late;

    /* the capture (CaptureModel) */
    uint8_t cap_slots[4];
    uint8_t cap_mode, cap_state, cap_timed_out, cap_prev_valid;
    uint32_t cap_count, cap_length;
    int64_t cap_decimation, cap_timeout, cap_phase, cap_waited, cap_trigger;
    int32_t cap_prev_a;
    uint32_t capture[4][M_CAPTURE_SAMPLES];
} ac_machine_t;

/* A fresh machine: no table, IC, step mode, the capture off (the Arty's engine reset). */
void m_init(ac_machine_t *m);
void m_write(ac_machine_t *m, uint32_t address, uint64_t data);
uint64_t m_read(const ac_machine_t *m, uint32_t address);
/* One frame and the capture after it. */
void m_frame(ac_machine_t *m);

#ifdef __cplusplus
}
#endif

#endif
