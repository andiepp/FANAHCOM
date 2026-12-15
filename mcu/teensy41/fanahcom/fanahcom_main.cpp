// FANAHCOM on the Teensy 4.1 (design/mcu-port.md, stage 2): the analog engine and FANACOM's protocol on USB.
//
// The C engine (mcu/engine) behind the Arty's register map (machine.c, SoftwareImage's table words); the
// frames in the PIT's interrupt at the highest priority, exact to its 24 MHz clock; FANACOM's messages
// (0xA5, command, length, payload, CRC-16) on the USB serial port, split by hybrid/sw/src/link.c as on
// the Arty. Commands as the Arty's analog.c:
//
//   0x01 hello          -> "FANA", wrapper level, engine clock Hz (the processor's), firmware version,
//                          capture samples (2), largest payload (2), profile (1: 2, the Teensy 4.1), board (1: 0)
//   0x02 write          n x (address 2, data 8)
//   0x03 read           n x (address 2)            -> n x data 8
//   0x04 read block     address 2, count 2         -> count x low word 4
//   0x05 reset engine
//   0x06 write block    address 2, then n x data 4
//   0x07 read ranges    n x (address 2, count 2)   -> the low words of every range
//
// Not yet (stages 3 to 5): the outside world, the startup patch (0x0A), the stream (0x08, 0x09), the Forth
// core and its name table (0x0B); those commands answer "unknown". The wrapper level in the hello says what
// the firmware has: 1.0 the engine only.

#include <Arduino.h>
#include "src/machine.h"
extern "C" {
#include "src/link.h"                    // C, shared with the Arty (no C++ guard of its own)
}

#define FIRMWARE      0x00030000u     // the Teensy's firmware line 3.0
#define WRAPPER_LEVEL 0x00010000u     // the engine only (the outside world from 2.0)
#define PROFILE       2               // BoardInfo.Teensy41Profile
#define MAX_PAYLOAD   LINK_MAX_PAYLOAD
#define PIT_HZ        24000000u       // the PIT's clock (the 24 MHz oscillator, as Teensyduino sets PERCLK)

enum { OK = 0, BAD_CRC = 1, UNKNOWN = 2, BAD_LENGTH = 3, BAD_ADDRESS = 4 };

static ac_machine_t mach;
static uint8_t tx[MAX_PAYLOAD + 8];
static uint32_t period_set;            // the period the PIT runs, in processor clocks (0: stopped)

static inline uint32_t cycles() { return ARM_DWT_CYCCNT; }

// ---- frames ----

static void frame_isr()
{
    PIT_TFLG0 = 1;
    uint32_t a = cycles();
    m_frame(&mach);
    uint32_t c = cycles() - a;
    mach.last_clocks = c;
    if (c > mach.max_clocks)
        mach.max_clocks = c;
    if (PIT_TFLG0)                     // the next period began before this frame ended
        mach.late++;
    asm volatile("dsb");
}

static void timer_set(uint32_t clocks)
{
    PIT_TCTRL0 = 0;
    PIT_TFLG0 = 1;
    period_set = clocks;
    if (clocks == 0)
        return;
    uint64_t ticks = (uint64_t)clocks * PIT_HZ / F_CPU_ACTUAL;
    if (ticks < 12)
        ticks = 12;                     // 0.5 µs: below it the loop would starve
    PIT_LDVAL0 = (uint32_t)ticks - 1;
    PIT_TCTRL0 = PIT_TCTRL_TIE | PIT_TCTRL_TEN;
}

// one register write, between two frames
static void write_reg(uint32_t a, uint64_t d)
{
    noInterrupts();
    m_write(&mach, a, d);
    uint32_t p = mach.period;
    interrupts();
    if (a == M_PERIOD && p != period_set)
        timer_set(p);
}

static uint64_t read_reg(uint32_t a)
{
    noInterrupts();
    uint64_t d = m_read(&mach, a);
    interrupts();
    return d;
}

// frames for the Step register (period 0)
static void run_steps()
{
    while (mach.steps && mach.period == 0) {
        noInterrupts();
        mach.steps--;
        uint32_t a = cycles();
        m_frame(&mach);
        uint32_t c = cycles() - a;
        mach.last_clocks = c;
        if (c > mach.max_clocks)
            mach.max_clocks = c;
        interrupts();
    }
}

static void reset_engine()
{
    timer_set(0);
    noInterrupts();
    m_init(&mach);
    interrupts();
}

// ---- messages ----

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int k = 0; k < 4; k++) p[k] = (uint8_t)(v >> 8 * k); }

static void send(uint8_t cmd, uint32_t n)      // the payload is in tx + 4, n bytes
{
    tx[0] = LINK_SOF;
    tx[1] = cmd | 0x80;
    put16(tx + 2, (uint16_t)n);
    put16(tx + 4 + n, link_crc16(tx + 1, n + 3));
    Serial.write(tx, n + 6);
    Serial.send_now();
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
        put32(o + 8, F_CPU_ACTUAL);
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

// no Forth core yet: terminal bytes are dropped, and the link is always between two requests
static void forth_byte(uint8_t) {}
static int forth_idle() { return 1; }

static const struct link_ops ops = { forth_byte, forth_idle, message, answer };

// micros() in 64 bits: the link's pauses stay right past 71 minutes
static uint64_t now_us()
{
    static uint32_t last;
    static uint64_t high;
    uint32_t t = micros();
    if (t < last)
        high += 1ull << 32;
    last = t;
    return high | t;
}

void setup()
{
    m_init(&mach);
    CCM_CCGR1 |= CCM_CCGR1_PIT(CCM_CCGR_ON);
    PIT_MCR = 0;
    PIT_TCTRL0 = 0;
    attachInterruptVector(IRQ_PIT, frame_isr);
    NVIC_SET_PRIORITY(IRQ_PIT, 0);
    NVIC_ENABLE_IRQ(IRQ_PIT);
    link_init(&ops, 50000);                        // 50 ms (link.h)
    Serial.begin(115200);                          // USB: the rate is ignored
}

void loop()
{
    static uint8_t buf[512];
    int n = Serial.available();
    if (n > 0) {
        if (n > (int)sizeof buf)
            n = sizeof buf;
        n = Serial.readBytes((char *)buf, n);
        uint64_t t = now_us();
        for (int i = 0; i < n; i++)
            link_byte(buf[i], t);
    }
    link_poll(now_us());
    run_steps();
}
