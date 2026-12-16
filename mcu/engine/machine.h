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
#define M_INPUTS          9               /* A0..A8 */
#define M_PINS            4               /* comparator pins (the Arty's IO4..IO7) */
#define M_ZERO_CODE       0x8000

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
#define M_READ_IRQ_LAST   0x0308          /* the Teensy's own: the whole frame interrupt's clocks (inputs, frame, pins) */
#define M_READ_IRQ_MAX    0x0309
#define M_READ_STATE      0x0310
#define M_READ_PHASE      0x0320
#define M_READ_CAPTURE    0x8000

/* the outside world (the Arty wrapper's, design 4.10) */
#define M_INPUT_MAP       0xF000          /* + n: write [7:0] slot, [8] on, [31:16] zero code; read [15:0] result, [31:16] count */
#define M_PIN_MAP         0xF010          /* + k: write [7:0] a comparator's output slot, [8] on; read [8:0], [16] the pin */
#define M_READ_DAC        0xF020          /* + c: [15:0] the output code of the capture's channel c */
#define M_STREAM          0xF030          /* write: decimation (OP frames per sample, 0: off); the firmware empties its ring */
#define M_LED_MAP         0xF050          /* + j: write [7:0] the slot it shows, [8] on; read [8:0], [31:16] its code */
#define M_LEDS            6               /* the Arty's LD4 r, g, b, LD5 r, g, b; the Teensy 4.1 uses LED map 0 */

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
    uint32_t irq_last, irq_max;   /* the firmware's frame interrupt, everything in it */

    /* the capture (CaptureModel) */
    uint8_t cap_slots[4];
    uint8_t cap_mode, cap_state, cap_timed_out, cap_prev_valid;
    uint32_t cap_count, cap_length;
    int64_t cap_decimation, cap_timeout, cap_phase, cap_waited, cap_trigger;
    int32_t cap_prev_a;
    uint32_t capture[4][M_CAPTURE_SAMPLES];

    /* the outside world: the firmware converts, the machine keeps the maps and the results */
    uint32_t input_map[M_INPUTS];
    uint16_t input_result[M_INPUTS];
    uint16_t input_count[M_INPUTS];
    uint32_t pin_map[M_PINS];

    /* the stream (the Arty wrapper's 0xF030): every decimation-th OP frame, the four channels */
    uint32_t stream_decim, stream_left;

    /* the board support package's LEDs (0xF050) */
    uint32_t led_map[M_LEDS];
} ac_machine_t;

/* The stream's samples go here as they come (the firmware's ring; NULL: none). A sample is the four
 * capture channels after an OP frame, 16 bits each (value >> 16): A in [15:0], B [31:16], C, D above,
 * as the Arty's FIFO keeps them. Not part of the machine, so m_init keeps it. */
extern void (*m_stream_push)(uint64_t sample);

/* A fresh machine: no table, IC, step mode, the capture off (the Arty's engine reset). */
void m_init(ac_machine_t *m);
void m_write(ac_machine_t *m, uint32_t address, uint64_t data);
uint64_t m_read(const ac_machine_t *m, uint32_t address);
/* One frame and the capture after it. */
void m_frame(ac_machine_t *m);

/* A conversion of input n (16 bits, 0x8000 the middle): into its slot when its map is on (between frames). */
void m_input(ac_machine_t *m, int n, uint16_t result);
/* Comparator pin k: its comparator's last decision, 0 when off. */
int m_pin(const ac_machine_t *m, int k);
/* The output code of channel c (A..D): its capture slot's value, -1.25..+1.25 MU on 1..65535 (HardwareImage.DacCode). */
uint16_t m_dac(const ac_machine_t *m, int c);
/* LED map j's brightness: its slot's value, 0 at 0 MU and below, 65535 from +1 MU (HardwareImage.LedCode); 0 when off. */
uint16_t m_led(const ac_machine_t *m, int j);

#ifdef __cplusplus
}
#endif

#endif
