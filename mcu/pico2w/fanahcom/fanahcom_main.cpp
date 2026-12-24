// FANAHCOM on the Raspberry Pi Pico 2 W (RP2350, 2 x Cortex-M33 at 150 MHz; design/pico2w-results.md), step 2:
// the analog engine and FANACOM's protocol on USB.
//
// Core 1 computes the frames of the C engine (mcu/engine) behind the Arty's register map (machine.c,
// SoftwareImage's table words), its interrupts off, paced by its cycle counter; all it runs is in RAM.
// Core 0 has USB and the messages (0xA5, command, length, payload, CRC-16), split by hybrid/sw/src/link.c.
// Commands as the Teensy's (mcu/teensy41):
//
//   0x01 hello          -> "FANA", wrapper level, engine clock Hz (the processor's), firmware version,
//                          capture samples (2), largest payload (2), profile (1: 3, the Pico 2 W), board (1: 0)
//   0x02 write          n x (address 2, data 8)
//   0x03 read           n x (address 2)            -> n x data 8
//   0x04 read block     address 2, count 2         -> count x low word 4
//   0x05 reset engine
//   0x06 write block    address 2, then n x data 4
//   0x07 read ranges    n x (address 2, count 2)   -> the low words of every range
//
// The wrapper level in the hello says what the firmware has: 1.0 the engine. The outside world and the startup
// patch (2.0), the Forth core (2.1) and the stream (2.2) come with the next steps.

#include <Arduino.h>
#include <CoreMutex.h>
#include <USB.h>
#include <tusb.h>
#include "src/machine.h"
extern "C" {
#include "src/link.h"                    // C, shared with the Arty (no C++ guard of its own)
}

#define FIRMWARE      0x00040000u     // the Pico 2 W's firmware 4.0
#define WRAPPER_LEVEL 0x00010000u     // the engine only
#define PROFILE       3               // BoardInfo.Pico2WProfile
#define MAX_PAYLOAD   LINK_MAX_PAYLOAD
#define MIN_PERIOD    75u             // clocks, 0.5 µs, as the Teensy's

enum { OK = 0, UNKNOWN = 2, BAD_LENGTH = 3, BAD_ADDRESS = 4 };   // FANACOM's status codes (analog.c)

#define DEMCR  (*(volatile uint32_t *)0xE000EDFC)
#define DWT_CR (*(volatile uint32_t *)0xE0001000)
#define DWT_CC (*(volatile uint32_t *)0xE0001004)

static ac_machine_t mach;
static uint8_t tx[MAX_PAYLOAD + 8];

// ---- the frame lock: a frame, or one register access of core 0 between two frames ----

static uint32_t frame_lock;

static inline bool __attribute__((always_inline)) lock_try()
{
    uint32_t was, failed;
    do {
        asm volatile("ldrex %0, [%1]" : "=&r"(was) : "r"(&frame_lock) : "memory");
        if (was) {
            asm volatile("clrex");
            return false;
        }
        asm volatile("strex %0, %2, [%1]" : "=&r"(failed) : "r"(&frame_lock), "r"(1) : "memory");
    } while (failed);
    asm volatile("dmb" : : : "memory");
    return true;
}

static inline void __attribute__((always_inline)) lock_free()
{
    asm volatile("dmb" : : : "memory");
    *(volatile uint32_t *)&frame_lock = 0;
}

// ---- core 1: the frames ----

// one frame, the lock held; its clocks: the engine and the capture, as the Teensy's
static inline void __attribute__((always_inline)) one_frame()
{
    uint32_t a = DWT_CC;
    m_frame(&mach);
    uint32_t c = DWT_CC - a;
    mach.last_clocks = c;
    if (c > mach.max_clocks)
        mach.max_clocks = c;
}

static void __no_inline_not_in_flash_func(frames)()
{
    uint32_t period = 0, due = 0;
    for (;;) {
        if (period && (int32_t)(DWT_CC - due) < 0) {
            // wait for the frame's time; a period written meanwhile counts from now
            if (*(volatile uint32_t *)&mach.period == period)
                continue;
        } else if (!period && !*(volatile uint32_t *)&mach.period && !*(volatile uint32_t *)&mach.steps) {
            continue;
        }
        if (!lock_try())
            continue;
        uint32_t now = DWT_CC;
        if (mach.period != period) {                   // the frame clock starts, stops or changes
            period = mach.period;
            due = now + (period < MIN_PERIOD ? MIN_PERIOD : period);
        } else if (period) {
            uint32_t gap = period < MIN_PERIOD ? MIN_PERIOD : period;
            one_frame();
            uint32_t end = DWT_CC, all = end - due;    // from the time it was due: a wait for the lock counts
            mach.irq_last = all;
            if (all > mach.irq_max)
                mach.irq_max = all;
            due += gap;
            if ((int32_t)(end - due) >= 0) {           // late: counted, and the next one waits at least as long
                mach.late++;                           // as this one took, so core 0 gets at the registers
                uint32_t took = end - now;
                due = end + (took > gap ? took : gap);
            }
        } else if (mach.steps) {
            mach.steps--;                              // seen only with the lock: 0 means the frame is done
            one_frame();
        }
        lock_free();
    }
}

void setup1()
{
    DEMCR |= 1u << 24;                                 // this core's cycle counter
    DWT_CR |= 1;
    noInterrupts();
    frames();
}

void loop1() {}

// ---- core 0: the registers ----

// A write to the bank that does not compute cannot disturb a frame: no lock (a new table loads while the old
// one runs). Everything else lands between two frames.
static bool __no_inline_not_in_flash_func(other_bank)(uint32_t a)
{
    uint32_t bank;
    if (a >= M_FUNCTION && a < M_FUNCTION + 0x4000) bank = (a - M_FUNCTION) >> 13;
    else if (a >= M_ELEMENT && a < M_ELEMENT + 0x200) bank = (a - M_ELEMENT) >> 8;
    else if (a >= M_TERM && a < M_TERM + 0x400) bank = (a - M_TERM) >> 9;
    else if (a >= M_GAIN && a < M_GAIN + 32) bank = (a - M_GAIN) >> 4;
    else if (a >= M_GENERATOR && a < M_GENERATOR + 32) bank = (a - M_GENERATOR) >> 4;
    else if (a == M_ELEMENT_COUNT || a == M_ELEMENT_COUNT + 1) bank = a - M_ELEMENT_COUNT;
    else return false;
    if (*(ac_bank_t *volatile *)&mach.e.next_bank)     // a switch is due: which one is live changes any moment
        return false;
    asm volatile("dmb" : : : "memory");
    return *(ac_bank_t *volatile *)&mach.e.live != &mach.banks[bank];
}

// The lock is held with this core's interrupts off, a few hundred clocks at most; waiting for a frame to end
// leaves them on.
static inline void __attribute__((always_inline)) take()
{
    for (;;) {
        noInterrupts();
        if (lock_try())
            return;
        interrupts();
    }
}

static inline void __attribute__((always_inline)) give()
{
    lock_free();
    interrupts();
}

static void __no_inline_not_in_flash_func(write_reg)(uint32_t a, uint64_t d)
{
    if (other_bank(a)) {
        m_write(&mach, a, d);
        asm volatile("dmb" : : : "memory");
        return;
    }
    take();
    m_write(&mach, a, d);
    give();
}

// The status registers and states (0x0300 ... 0x03FF) hold 64-bit words, and the status says whether a frame is
// done: with the lock. The rest are single words, read as they are.
static uint64_t __no_inline_not_in_flash_func(read_reg)(uint32_t a)
{
    if ((a & 0xFF00) != 0x0300)
        return m_read(&mach, a);
    take();
    uint64_t d = m_read(&mach, a);
    give();
    return d;
}

static void reset_engine()
{
    // m_init clears 120 KB: this core's interrupts (USB) stay on meanwhile
    write_reg(M_PERIOD, 0);
    while (!lock_try()) {
    }
    m_init(&mach);
    lock_free();
}

// ---- messages ----

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int k = 0; k < 4; k++) p[k] = (uint8_t)(v >> 8 * k); }

// The IDE does not raise DTR. Without it Serial.write gives up when its FIFO is full, and TinyUSB overwrites what
// waits in the FIFO: never more goes in than is free. A PC that takes nothing for a second loses the rest.
static void usb_write(const uint8_t *p, uint32_t n)
{
    CoreMutex m(&USB.mutex, false);
    if (!m)
        return;
    uint32_t last = millis();
    while (n) {
        uint32_t k = tud_cdc_write_available();
        k = k ? tud_cdc_write(p, n < k ? n : k) : 0;
        tud_cdc_write_flush();
        tud_task();
        if (k) {
            p += k;
            n -= k;
            last = millis();
        } else if (millis() - last > 1000) {
            return;
        }
    }
}

static void send(uint8_t cmd, uint32_t n)      // the payload is in tx + 4, n bytes
{
    tx[0] = LINK_SOF;
    tx[1] = cmd | 0x80;
    put16(tx + 2, (uint16_t)n);
    put16(tx + 4 + n, link_crc16(tx + 1, n + 3));
    usb_write(tx, n + 6);
}

static void answer(uint8_t cmd, uint8_t status)
{
    tx[4] = status;
    send(cmd, 1);
}

static void message(uint8_t cmd, const uint8_t *p, uint32_t n)
{
    uint8_t *o = tx + 5;
    switch (cmd) {
    case 0x01:
        put32(o, 0x46414E41u);                     // "FANA"
        put32(o + 4, WRAPPER_LEVEL);
        put32(o + 8, rp2040.f_cpu());
        put32(o + 12, FIRMWARE);
        put16(o + 16, M_CAPTURE_SAMPLES);
        put16(o + 18, MAX_PAYLOAD);
        o[20] = PROFILE;
        o[21] = 0;
        tx[4] = OK;
        send(cmd, 23);
        return;
    case 0x02:
        if (n % 10) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n; k += 10)
            write_reg(get16(p + k), (uint64_t)get32(p + k + 6) << 32 | get32(p + k + 2));
        answer(cmd, OK);
        return;
    case 0x03:
        if (n % 2 || n / 2 * 8 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n / 2; k++) {
            uint64_t d = read_reg(get16(p + 2 * k));
            put32(o + 8 * k, (uint32_t)d);
            put32(o + 8 * k + 4, (uint32_t)(d >> 32));
        }
        tx[4] = OK;
        send(cmd, n / 2 * 8 + 1);
        return;
    case 0x04: {
        if (n != 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t a = get16(p), count = get16(p + 2);
        if (count * 4 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
        for (uint32_t k = 0; k < count; k++)
            put32(o + 4 * k, (uint32_t)read_reg(a + k));
        tx[4] = OK;
        send(cmd, count * 4 + 1);
        return;
    }
    case 0x05:
        reset_engine();
        answer(cmd, OK);
        return;
    case 0x06: {
        if (n < 2 || (n - 2) % 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t a = get16(p), count = (n - 2) / 4;
        if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
        for (uint32_t k = 0; k < count; k++)
            write_reg(a + k, get32(p + 2 + 4 * k));
        answer(cmd, OK);
        return;
    }
    case 0x07: {
        if (n % 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t total = 0;
        for (uint32_t k = 0; k < n; k += 4) {
            uint32_t a = get16(p + k), count = get16(p + k + 2);
            if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
            total += count;
        }
        if (total * 4 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n; k += 4) {
            uint32_t a = get16(p + k), count = get16(p + k + 2);
            for (uint32_t i = 0; i < count; i++, o += 4)
                put32(o, (uint32_t)read_reg(a + i));
        }
        tx[4] = OK;
        send(cmd, total * 4 + 1);
        return;
    }
    default:
        answer(cmd, UNKNOWN);
        return;
    }
}

static void forth_byte(uint8_t) {}                 // no Forth core yet
static int forth_idle() { return 1; }

static const struct link_ops ops = { forth_byte, forth_idle, message, answer };

void setup()
{
    m_init(&mach);
    link_init(&ops, 50000);                        // 50 ms (link.h)
    Serial.begin(115200);                          // USB: the rate is ignored
    rp2040.wdt_begin(4000);                        // fed by the loop
}

void loop()
{
    static uint8_t buf[512];
    rp2040.wdt_reset();
    uint32_t n = 0;
    {
        CoreMutex m(&USB.mutex, false);            // Serial.read takes the mutex and polls USB for every byte
        if (m) {
            tud_task();
            n = tud_cdc_read(buf, sizeof buf);
        }
    }
    uint64_t t = time_us_64();
    for (uint32_t i = 0; i < n; i++)
        link_byte(buf[i], t);
    link_poll(time_us_64());
}
