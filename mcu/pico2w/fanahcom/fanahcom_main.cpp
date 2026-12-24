// FANAHCOM on the Raspberry Pi Pico 2 W (RP2350, 2 x Cortex-M33 at 150 MHz; design/pico2w-results.md), steps 2
// to 5: the analog engine, FANACOM's protocol on USB, the outside world and the startup patch; the Forth core is
// forth.cpp, WiFi is wifi.cpp.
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
//   0x0A startup patch  1 begin: length 4 | 2 data: offset 4, bytes (in order) | 3 commit: CRC-32 4 | 4 clear |
//                       5 info -> stored 1, length 4, CRC-32 4 | 6 run it now
//   0x0B names          0 load: table (into the Forth core's NAMES) | 1 store: table (with the startup patch) |
//                       2 clear the stored table (forth.cpp)
//   0x0C WiFi           0 status -> state 1, dBm 1, address 4, port 2, SSID | 1 set: SSID length 1, SSID, password |
//                       2 forget; 1 and 2 only over USB (wifi.cpp)
//
// The outside world (the Arty wrapper's registers 0xF000 ...): the ADC converts A0 ... A2 without a pause, a DMA
// channel keeps the latest results in RAM, core 1 writes them into their slots before a frame and sets the
// comparator pins after it. The scope outputs A ... D are PWM, set in a timer interrupt of core 0.
//
// The wrapper level in the hello says what the firmware has: 1.0 the engine, 2.0 the outside world and the startup
// patch, 2.1 the Forth core. The stream (2.2) is not built.

#include "fanahcom.h"
#include <CoreMutex.h>
#include <USB.h>
#include <tusb.h>
#include <hardware/adc.h>
#include <hardware/dma.h>
#include <hardware/pwm.h>
#include "src/machine.h"
extern "C" {
#include "src/link.h"                    // C, shared with the Arty (no C++ guard of its own)
}

#define FIRMWARE      0x00040003u     // the Pico 2 W's firmware 4.3 (FIRMWARE_VERSION)
#define WRAPPER_LEVEL 0x00020001u     // ... and the Forth core (HardwareImage.TeensyForthVersion)
#define PROFILE       3               // BoardInfo.Pico2WProfile
#define MAX_PAYLOAD   LINK_MAX_PAYLOAD
#define MIN_PERIOD    75u             // clocks, 0.5 µs, as the Teensy's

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

// ---- the outside world ----

#define INPUTS          3                      // A0 ... A2 on GP26 ... GP28 (GP29 belongs to the wireless chip)
#define OUTPUT_PIN      2                      // the scope outputs A ... D on GP2 ... GP5: PWM slices 1 and 2
#define COMPARATOR_PIN  6                      // C1 ... C4 on GP6 ... GP9
#define PWM_BITS        10                     // 146.5 kHz at 150 MHz
#define OUTPUT_US       10                     // the outputs' update
#define OUTPUT_SLICE    11                     // its timer: a PWM slice without pins on this chip

// The ADC takes A0, A1, A2 and its temperature sensor in turn (four, so the DMA's ring wraps with them), 500 kS/s:
// 125 kS/s each. The channel starts itself again; its count wraps on a multiple of 65,536 rounds.
#define ADC_CHANNELS    4
#define ADC_SENSOR      4                      // on this chip, the RP2350A; the package's own constant is the larger chip's (8)
#define ADC_TRANSFERS   (ADC_CHANNELS * 65536u * 1023u)
static volatile uint16_t adc_ring[ADC_CHANNELS] __attribute__((aligned(8)));
static int adc_dma;

static void inputs_init()
{
    adc_init();
    for (int n = 0; n < INPUTS; n++)
        adc_gpio_init(26 + n);
    adc_set_temp_sensor_enabled(true);
    adc_select_input(0);
    adc_set_round_robin(1u << 0 | 1u << 1 | 1u << 2 | 1u << ADC_SENSOR);
    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv(0);
    adc_dma = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(adc_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_ring(&c, true, 3);          // 8 bytes
    channel_config_set_dreq(&c, DREQ_ADC);
    dma_channel_configure(adc_dma, &c, adc_ring, &adc_hw->fifo,
                          dma_encode_transfer_count_with_self_trigger(ADC_TRANSFERS), true);
    adc_run(true);
}

// an input's register: [15:0] the result, [31:16] its count
static uint32_t input_reg(int n)
{
    uint32_t left = dma_channel_hw_addr(adc_dma)->transfer_count & DMA_CH0_TRANS_COUNT_COUNT_BITS;
    return (uint32_t)adc_ring[n] << 4 | (ADC_TRANSFERS - left) / ADC_CHANNELS << 16;
}

static void __no_inline_not_in_flash_func(outputs_isr)()
{
    pwm_hw->intr = 1u << OUTPUT_SLICE;
    for (int s = 0; s < 2; s++) {
        uint32_t a = m_dac(&mach, 2 * s) >> (16 - PWM_BITS), b = m_dac(&mach, 2 * s + 1) >> (16 - PWM_BITS);
        pwm_hw->slice[OUTPUT_PIN / 2 + s].cc = b << 16 | a;
    }
}

static void outputs_init()
{
    for (int k = 0; k < M_PINS; k++) {
        gpio_init(COMPARATOR_PIN + k);
        gpio_set_dir(COMPARATOR_PIN + k, GPIO_OUT);
    }
    for (int s = 0; s < 2; s++) {
        pwm_set_wrap(OUTPUT_PIN / 2 + s, (1u << PWM_BITS) - 1);
        pwm_set_both_levels(OUTPUT_PIN / 2 + s, 1u << (PWM_BITS - 1), 1u << (PWM_BITS - 1));
        pwm_set_enabled(OUTPUT_PIN / 2 + s, true);
    }
    for (int c = 0; c < 4; c++)
        gpio_set_function(OUTPUT_PIN + c, GPIO_FUNC_PWM);
    pwm_set_wrap(OUTPUT_SLICE, rp2040.f_cpu() / 1000000 * OUTPUT_US - 1);
    pwm_clear_irq(OUTPUT_SLICE);
    pwm_set_irq_enabled(OUTPUT_SLICE, true);
    irq_set_exclusive_handler(PWM_IRQ_WRAP_0, outputs_isr);
    irq_set_priority(PWM_IRQ_WRAP_0, 0x40);        // above USB's: the outputs do not wait for messages
    irq_set_enabled(PWM_IRQ_WRAP_0, true);
    pwm_set_enabled(OUTPUT_SLICE, true);
}

// Most patches use no input or pin: then a frame only looks at the maps. Unrolled, the loops cost core 1 less.
static inline void __attribute__((always_inline)) inputs_in()
{
    if (!((mach.input_map[0] | mach.input_map[1] | mach.input_map[2]) & 0x100))
        return;
#pragma GCC unroll 3
    for (int n = 0; n < INPUTS; n++)
        if (mach.input_map[n] & 0x100)
            m_input(&mach, n, (uint16_t)(adc_ring[n] << 4));
}

static inline void __attribute__((always_inline)) pins_out()
{
    static uint32_t was;
    uint32_t v = 0;
    if (!(was | ((mach.pin_map[0] | mach.pin_map[1] | mach.pin_map[2] | mach.pin_map[3]) & 0x100)))
        return;
#pragma GCC unroll 4
    for (int k = 0; k < M_PINS; k++) {
        uint32_t map = mach.pin_map[k];
        if ((map & 0x100) && mach.e.decision[map & 0xFF])
            v |= 1u << (COMPARATOR_PIN + k);
    }
    sio_hw->gpio_togl = v ^ was;
    was = v;
}

// ---- core 1: the frames ----

// one frame, the lock held; its clocks: the engine and the capture, as the Teensy's (irq_last has the rest too)
static inline void __attribute__((always_inline)) one_frame()
{
    inputs_in();
    uint32_t a = DWT_CC;
    m_frame(&mach);
    uint32_t c = DWT_CC - a;
    pins_out();
    mach.last_clocks = c;
    if (c > mach.max_clocks)
        mach.max_clocks = c;
}

// The lock is taken LEAD clocks before the frame is due, so a register access of core 0 (up to some 130 clocks) does
// not delay it; but not sooner than REST after the last frame, or a patch that fills its period would keep core 0 out.
#define LEAD 150
#define REST 60

static void __no_inline_not_in_flash_func(frames)()
{
    uint32_t period = 0, due = 0, from = 0;        // from: when to try for the lock
    for (;;) {
        if (period && (int32_t)(DWT_CC - from) < 0) {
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
            from = due;
        } else if (period) {
            uint32_t gap = period < MIN_PERIOD ? MIN_PERIOD : period;
            while ((int32_t)(DWT_CC - due) < 0) {
            }
            now = DWT_CC;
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
            from = (int32_t)(due - LEAD - (end + REST)) > 0 ? due - LEAD : end + REST;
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

void __no_inline_not_in_flash_func(write_reg)(uint32_t a, uint64_t d)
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
uint64_t __no_inline_not_in_flash_func(read_reg)(uint32_t a)
{
    if (a >= M_INPUT_MAP && a < M_INPUT_MAP + INPUTS)
        return input_reg((int)(a - M_INPUT_MAP));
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

static uint32_t usb_room()
{
    CoreMutex m(&USB.mutex, false);
    if (!m)
        return 0;
    tud_task();
    return tud_cdc_write_available();
}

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

uint32_t port_room() { return wifi_open() ? wifi_room() : usb_room(); }
uint32_t port_patience() { return wifi_open() ? 3000 : 100; }

void port_write(const uint8_t *p, uint32_t n)
{
    if (wifi_open())
        wifi_write(p, n);
    else
        usb_write(p, n);
}

static void send(uint8_t cmd, uint32_t n)      // the payload is in tx + 4, n bytes
{
    tx[0] = LINK_SOF;
    tx[1] = cmd | 0x80;
    put16(tx + 2, (uint16_t)n);
    put16(tx + 4 + n, link_crc16(tx + 1, n + 3));
    port_write(tx, n + 6);
}

void answer(uint8_t cmd, uint8_t status)
{
    tx[4] = status;
    send(cmd, 1);
}

// ---- the startup patch: "FPAT", version 1, length, CRC-32 of the records, then the records (address 2, data 8),
// as on the Arty, straight in the flash near its end: the header in a sector of its own, written last, so a patch
// that did not arrive whole is none. The records go in as they come, a page at a time, and run from the flash.
//
// Core 1 runs from RAM, so the frames go on while a sector is erased or written; core 0 waits with its interrupts
// off (about 50 ms a sector: USB and the scope outputs pause). Not through LittleFS or EEPROM: those stop core 1
// by an interrupt, which it has off. ----

#define PATCH_MAX   (0x10000u - FLASH_SECTOR_SIZE)   // records: 6,144 writes, more than the whole machine needs
#define PATCH_MAGIC 0x54415046u                // "FPAT"

static const uint8_t *const patch_head = (const uint8_t *)(XIP_BASE + PATCH_FLASH);
static const uint8_t *const patch_records = (const uint8_t *)(XIP_BASE + PATCH_FLASH + FLASH_SECTOR_SIZE);
static uint32_t patch_len, patch_got;
static bool patch_open;                        // between begin and commit
static uint8_t patch_page[FLASH_PAGE_SIZE];

uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
    }
    return ~c;
}

void flash_erase(uint32_t at)
{
    noInterrupts();
    flash_range_erase(at, FLASH_SECTOR_SIZE);
    interrupts();
    rp2040.wdt_reset();
}

void flash_page(uint32_t at, const uint8_t *page)
{
    noInterrupts();
    flash_range_program(at, page, FLASH_PAGE_SIZE);
    interrupts();
}

bool patch_stored()
{
    uint32_t len = get32(patch_head + 8);
    return get32(patch_head) == PATCH_MAGIC && get32(patch_head + 4) == 1 && len <= PATCH_MAX && len % 10 == 0
           && crc32(patch_records, len) == get32(patch_head + 12);
}

static void patch_clear()
{
    if (get32(patch_head) != 0xFFFFFFFFu)
        flash_erase(PATCH_FLASH);
}

// the page that patch_got ends or has filled
static void patch_flush(uint32_t page_at)
{
    uint32_t at = PATCH_FLASH + FLASH_SECTOR_SIZE + page_at;
    if (at % FLASH_SECTOR_SIZE == 0)
        flash_erase(at);
    flash_page(at, patch_page);
    memset(patch_page, 0xFF, sizeof patch_page);
}

static bool run_patch()
{
    if (!patch_stored())
        return false;
    uint32_t len = get32(patch_head + 8);
    reset_engine();
    for (const uint8_t *r = patch_records; r < patch_records + len; r += 10)
        write_reg(get16(r), (uint64_t)get32(r + 6) << 32 | get32(r + 2));
    return true;
}

static void startup_patch(const uint8_t *p, uint32_t n)
{
    uint8_t *o = tx + 5;
    if (n < 1) { answer(0x0A, BAD_LENGTH); return; }
    switch (p[0]) {
    case 1:                                        // begin: the records' length; the old patch goes
        if (n != 5 || get32(p + 1) % 10 || get32(p + 1) > PATCH_MAX) { answer(0x0A, BAD_LENGTH); return; }
        patch_clear();
        patch_len = get32(p + 1);
        patch_got = 0;
        patch_open = true;
        memset(patch_page, 0xFF, sizeof patch_page);
        answer(0x0A, OK);
        return;
    case 2: {                                      // data, one piece after the other
        if (n < 5) { answer(0x0A, BAD_LENGTH); return; }
        uint32_t k = n - 5;
        if (!patch_open || get32(p + 1) != patch_got || k > patch_len - patch_got) { answer(0x0A, BAD_ADDRESS); return; }
        for (p += 5; k; ) {
            uint32_t in = patch_got % FLASH_PAGE_SIZE, take = FLASH_PAGE_SIZE - in;
            if (take > k)
                take = k;
            memcpy(patch_page + in, p, take);
            p += take;
            k -= take;
            patch_got += take;
            if (patch_got % FLASH_PAGE_SIZE == 0)
                patch_flush(patch_got - FLASH_PAGE_SIZE);
        }
        answer(0x0A, OK);
        return;
    }
    case 3: {                                      // commit: what the flash holds must have the PC's CRC
        if (n != 5) { answer(0x0A, BAD_LENGTH); return; }
        if (!patch_open || patch_got != patch_len) { answer(0x0A, BAD_ADDRESS); return; }
        patch_open = false;
        if (patch_got % FLASH_PAGE_SIZE)
            patch_flush(patch_got - patch_got % FLASH_PAGE_SIZE);
        uint32_t crc = get32(p + 1);
        if (crc32(patch_records, patch_len) != crc) { answer(0x0A, BAD_CRC); return; }
        put32(patch_page, PATCH_MAGIC);
        put32(patch_page + 4, 1);
        put32(patch_page + 8, patch_len);
        put32(patch_page + 12, crc);
        flash_page(PATCH_FLASH, patch_page);
        answer(0x0A, patch_stored() ? OK : FLASH_FAILED);
        return;
    }
    case 4:                                        // clear, and the names stored with it
        patch_open = false;
        patch_clear();
        names_clear_stored();
        answer(0x0A, patch_stored() ? FLASH_FAILED : OK);
        return;
    case 5: {                                      // info
        bool stored = patch_stored();
        o[0] = stored;
        put32(o + 1, stored ? get32(patch_head + 8) : 0);
        put32(o + 5, stored ? get32(patch_head + 12) : 0);
        tx[4] = OK;
        send(0x0A, 10);
        return;
    }
    case 6:                                        // run the stored patch now, as at power-up
        answer(0x0A, run_patch() ? OK : FLASH_FAILED);
        return;
    default:
        answer(0x0A, UNKNOWN);
        return;
    }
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
    case 0x0A:
        startup_patch(p, n);
        return;
    case 0x0B:
        names_message(p, n);
        return;
    case 0x0C:
        if (n < 1) { answer(cmd, BAD_LENGTH); return; }
        if (p[0] == 0) {
            tx[4] = OK;
            send(cmd, 1 + wifi_status(o));
        } else if (p[0] > 2) {
            answer(cmd, UNKNOWN);
        } else if (wifi_open()) {
            answer(cmd, USB_ONLY);
        } else {
            answer(cmd, p[0] == 1 ? wifi_set(p + 1, n - 1) : wifi_forget());
        }
        return;
    default:
        answer(cmd, UNKNOWN);
        return;
    }
}

static const struct link_ops ops = { forth_byte, forth_idle, message, answer };

// A pause that ends a message under way: 50 ms (link.h); over WiFi a lost packet takes longer to come again.
void port_opened() { link_init(&ops, wifi_open() ? 1500000 : 50000); }

void setup()
{
    m_init(&mach);
    inputs_init();
    outputs_init();
    run_patch();                                   // a stored patch starts computing at once
    forth_setup();                                 // then the core: a saved source may use the patch
    port_opened();
    Serial.begin(115200);                          // USB: the rate is ignored
    wifi_setup();
    rp2040.wdt_begin(4000);                        // fed by the loop
}

void loop()
{
    static uint8_t buf[512];
    static uint32_t usb_heard;
    static bool usb_used, was_wifi;
    rp2040.wdt_reset();
    uint32_t n = 0;
    {
        CoreMutex m(&USB.mutex, false);            // Serial.read takes the mutex and polls USB for every byte
        if (m) {
            tud_task();
            n = tud_cdc_read(buf, sizeof buf);
        }
    }
    if (n) {
        usb_heard = millis();
        usb_used = true;
        wifi_close();                              // the cable has the board
    } else if (usb_used && millis() - usb_heard > BUSY_MS) {
        usb_used = false;
    }
    if (was_wifi && !wifi_open())
        port_opened();                             // back to USB
    was_wifi = wifi_open();
    if (!n)
        n = wifi_read(buf, sizeof buf);
    uint64_t t = time_us_64();
    for (uint32_t i = 0; i < n; i++)
        link_byte(buf[i], t);
    link_poll(time_us_64());
    forth_loop();
    wifi_loop(usb_used);
}
