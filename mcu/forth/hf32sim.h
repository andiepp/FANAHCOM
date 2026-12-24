/*
 * The HF32 Forth core as a C simulator (design/mcu-port.md, section 5): a translation of the
 * instruction-set simulator in forth/tools/hf32.py (class Machine and its float functions), which
 * mirrors rtl/hf32_cpu.v and rtl/hf32_mcu.v bit for bit. It runs the kernel image the ARM of the
 * Arty loads (forth_image.h).
 *
 * The board I/O is the ISS's: simple models of the pins, PWM, UARTs, SPI, I2C, DDS, tone, the
 * mailboxes, locks and shared RAM; the hybrid link goes through two callbacks (link_store,
 * link_load), by default a register file, as the ISS's.
 */
#ifndef HF32SIM_H
#define HF32SIM_H

#include <stdint.h>

/* A board build sets its sizes (HF32_RX_SIZE, HF32_TX_SIZE, HF32_LINK_REGS) in hf32_config.h beside it, and
   may give the timer real time: HF32_MS_NOW() and HF32_US_NOW() for ms@ and us@ (else 100 and 50 instructions). */
#if defined(__has_include)
#if __has_include("hf32_config.h")
#include "hf32_config.h"
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define HF32_RAM_BYTES 131072u
#define HF32_IO_BASE   0x100000u
#ifndef HF32_RX_SIZE
#define HF32_RX_SIZE   4096u          /* terminal input ring */
#endif
#ifndef HF32_TX_SIZE
#define HF32_TX_SIZE   65536u         /* terminal output ring */
#endif

typedef struct hf32_shared hf32_shared_t;

/* What the two cores share beyond their own terminal (the ISS's class Shared and board state). */
struct hf32_shared {
    uint32_t mail[2][32];
    uint8_t  mail_head[2], mail_count[2];
    int8_t   locks[8];                /* holding core, -1 none */
    uint8_t  shm[4096];
    int8_t   pin_core[48];            /* owner core, -1 none */
    uint8_t  pin_id[48];
    int8_t   units[16];
    /* board state */
    uint32_t leds, rgb;
    uint64_t pin_out, pin_dir;
    uint32_t pwm[4][4];               /* period low as written, period, duty, control */
    uint8_t  uart_rx[2][256];
    uint16_t uart_head[2], uart_count[2];
    uint32_t uart_regs[2][4];
    uint32_t spi_regs[2][8];
    uint32_t i2c_regs[4];
    uint32_t dds_regs[2];
    uint32_t tone_regs[4];
    /* the hybrid link: engine store of (lo, hi) at addr, engine load of addr */
    void (*link_store)(void *ctx, uint32_t addr, uint32_t lo, uint32_t hi);
    void (*link_load)(void *ctx, uint32_t addr, uint32_t *lo, uint32_t *hi);
    void *link_ctx;
};

typedef struct {
    uint8_t  mem[HF32_RAM_BYTES];
    uint32_t pc, t, ft;
    uint32_t dsp, rsp, fsp;
    uint32_t ds[32], rs[32], fs[32];
    uint32_t urem;
    uint32_t core;
    hf32_shared_t *sh;
    uint32_t buttons, ms;
    uint64_t steps, idle_reads;
    uint32_t ms_count;                /* instructions since the last ms tick (steps % 100 without a division) */
    uint32_t xadc[32];
    uint32_t link[5];                 /* address, low, high, answer low, high */
    /* terminal */
    uint8_t  rx[HF32_RX_SIZE];
    uint32_t rx_head, rx_count;
    uint8_t  tx[HF32_TX_SIZE];
    uint32_t tx_head, tx_count;
} hf32_t;

void hf32_shared_init(hf32_shared_t *sh);
/* image: the kernel's RAM image (bytes, at most HF32_RAM_BYTES); the rest of RAM is zero. */
void hf32_init(hf32_t *m, hf32_shared_t *sh, const uint8_t *image, uint32_t bytes, uint32_t core);
void hf32_step(hf32_t *m);
/* Up to count instructions, the same as so many hf32_step, faster: returns how many. It ends early after an
   instruction that may have reached the I/O space, so a caller can look at the terminal's rings. */
uint32_t hf32_run(hf32_t *m, uint32_t count);
/* Terminal input: returns the bytes taken. */
uint32_t hf32_input(hf32_t *m, const uint8_t *data, uint32_t n);
/* Terminal output: takes up to max bytes. */
uint32_t hf32_output(hf32_t *m, uint8_t *data, uint32_t max);
/* All input consumed and the program polled an empty input idle_limit times (waiting at KEY). */
int hf32_done(const hf32_t *m, uint64_t idle_limit);

/* The float unit, exposed for tests. */
uint32_t hf32_f_add(uint32_t a, uint32_t b, int sub);
uint32_t hf32_f_mul(uint32_t a, uint32_t b);
uint32_t hf32_f_div(uint32_t a, uint32_t b);
uint32_t hf32_f_sqrt(uint32_t a);

#ifdef __cplusplus
}
#endif

#endif
