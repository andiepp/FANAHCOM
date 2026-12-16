// FANAHCOM on the Teensy 4.1 (design/mcu-port.md, stages 2 to 5): the analog engine and FANACOM's protocol on
// USB; the Forth core beside it is forth.cpp.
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
//   0x08 stream         most samples 2 (0: all that fit) -> lost in the FIFO 2 (0), lost in the ring 2, count 2,
//                       count x sample 8 (A, B, C, D: 16 bits each)
//   0x09 stream start   decimation 4 (0: off)      empties the ring
//   0x0A startup patch  1 begin: length 4 | 2 data: offset 4, bytes | 3 commit: CRC-32 4 | 4 clear |
//                       5 info -> stored 1, length 4, CRC-32 4 | 6 run it now (as the Arty's analog.c)
//   0x0B names          0 load: table (into the Forth core's NAMES) | 1 store: table (with the startup patch) |
//                       2 clear the stored table (forth.cpp)
//
// The outside world (design/mcu-port.md 7, the Arty wrapper's registers 0xF000 ...): A0 ... A8 on the two
// ADCs, converted in their own timer interrupt below the frame's (the inputs whose map is on, in turn) and
// written into their slots between two frames; the comparator pins set after each frame; the scope outputs
// A ... D as PWM. The startup patch is a file in the program flash
// (LittleFS), run at power-up; the flash is written with the interrupts off, so frames pause while the IDE
// stores a patch.
//
// The stream: the register machine takes the sample after every decimation-th OP frame (as the Arty's
// wrapper) and the frame interrupt puts it into a ring: 8 MB in the PSRAM when one is fitted, else 64 KB in
// RAM (8,192 samples). The board support package (design/mcu-port.md 7): the Teensy's own LED (pin 13) is
// the lamp LED0 at LED map 0, its brightness by PWM; no switches or buttons.
//
// The wrapper level in the hello says what the firmware has: 1.0 the engine, 2.0 the outside world and the
// startup patch, 2.1 the Forth core, 2.2 the board support and the stream (the Teensy's own levels:
// HardwareImage.TeensyForthVersion, TeensyBoardVersion; the Arty's 3.x levels mean more).

#include "fanahcom.h"
#include "src/machine.h"
extern "C" {
#include "src/link.h"                    // C, shared with the Arty (no C++ guard of its own)
}

#define FIRMWARE      0x00030001u     // the Teensy's firmware 3.1 (3.0: stages 2 to 4)
#define WRAPPER_LEVEL 0x00020002u     // ... Forth, the board support and the stream (HardwareImage.TeensyBoardVersion)
#define PROFILE       2               // BoardInfo.Teensy41Profile
#define MAX_PAYLOAD   LINK_MAX_PAYLOAD
#define PIT_HZ        24000000u       // the PIT's clock (the 24 MHz oscillator, as Teensyduino sets PERCLK)

// ---- the pins (design/mcu-port.md 7): free of I2S (7, 8, 20, 21, 23), SPI (11 ... 13) and I2C (18, 19) ----
static const uint8_t input_pin[M_INPUTS] = { 14, 15, 16, 17, 22, 24, 25, 40, 41 };   // A0 ... A8
static const uint8_t input_adc[M_INPUTS] = { 1, 1, 1, 2, 2, 1, 1, 2, 2 };           // 24, 25 only on ADC1
static const uint8_t input_ch[M_INPUTS]  = { 7, 8, 12, 11, 13, 1, 2, 9, 10 };        // the ADC channel
static const uint8_t output_pin[4] = { 2, 3, 4, 5 };                                 // scope outputs A ... D
#define LED_PIN 13                                 // the Teensy's own LED: the lamp LED0 (SPI's SCK, when SPI comes)
static const uint8_t comparator_pin[M_PINS] = { 28, 29, 30, 31 };                   // the Arty's IO4 ... IO7
#define PWM_HZ   146484.375f          // 10 bits at 150 MHz
#define PWM_BITS 10

static ac_machine_t mach;
static uint8_t tx[MAX_PAYLOAD + 8];
static uint32_t period_set;            // the period the PIT runs, in processor clocks (0: stopped)

static inline uint32_t cycles() { return ARM_DWT_CYCCNT; }

// ---- the outside world ----

struct adc_t {
    volatile uint32_t *hc0, *hs, *r0;
    uint8_t list[M_INPUTS], n, cur;
};
static adc_t adcs[2] = { { &ADC1_HC0, &ADC1_HS, &ADC1_R0, {}, 0, 0 }, { &ADC2_HC0, &ADC2_HS, &ADC2_R0, {}, 0, 0 } };
static volatile uint32_t *pin_set[M_PINS], *pin_clear[M_PINS];
static uint32_t pin_mask[M_PINS];

// The ADCs have their own timer (GPT2, every ADC_US) below the frame's priority: a frame always comes first,
// and a conversion lands between two frames. Each ADC takes its inputs in turn, those whose map is on.
#define ADC_US        5
#define ADC_PRIORITY  64

static inline int next_on(const adc_t *a, int from)
{
    for (int k = 1; k <= a->n; k++) {
        int c = (from + k) % a->n;
        if (mach.input_map[a->list[c]] & 0x100)
            return c;
    }
    return -1;
}

static inline void adc_one(adc_t *a)
{
    if (!(*a->hs & ADC_HS_COCO0)) {
        if (a->cur >= 0x80) {                      // idle: start when an input is on
            int c = next_on(a, a->n - 1);
            if (c >= 0) {
                a->cur = (uint8_t)c;
                *a->hc0 = input_ch[a->list[c]];
            }
        }
        return;
    }
    uint32_t r = *a->r0;
    m_input(&mach, a->list[a->cur], (uint16_t)(r << 4));
    int c = next_on(a, a->cur);
    if (c < 0) {
        a->cur = 0x80;                             // no input on: the ADC rests
        return;
    }
    a->cur = (uint8_t)c;
    *a->hc0 = input_ch[a->list[c]];
}

static void adc_isr()
{
    GPT2_SR = GPT_SR_OF1;
    adc_one(&adcs[0]);
    adc_one(&adcs[1]);
    asm volatile("dsb");
}

// a GPIO write costs about 25 clocks: only the pins that change
static uint8_t pin_state[M_PINS];

static inline void pins_out()
{
    for (int k = 0; k < M_PINS; k++) {
        uint8_t v = (uint8_t)m_pin(&mach, k);
        if (v != pin_state[k]) {
            pin_state[k] = v;
            *(v ? pin_set[k] : pin_clear[k]) = pin_mask[k];
        }
    }
}

FLASHMEM
static void outside_init()
{
    analogReadResolution(12);
    analogReadAveraging(1);
    // faster than the core's setting (the asynchronous clock / 2, long sample: about 10 µs a conversion): the
    // clock undivided and the short sample time, 9 + 25 clocks; fine for a buffered source
    const uint32_t keep = ~(uint32_t)(ADC_CFG_ADIV(3) | ADC_CFG_ADLSMP | ADC_CFG_ADSTS(3));
    ADC1_CFG = (ADC1_CFG & keep) | ADC_CFG_ADIV(0) | ADC_CFG_ADSTS(3);
    ADC2_CFG = (ADC2_CFG & keep) | ADC_CFG_ADIV(0) | ADC_CFG_ADSTS(3);
    for (int n = 0; n < M_INPUTS; n++) {
        analogRead(input_pin[n]);                 // the pad as an analog input (its keeper off)
        adc_t *a = &adcs[input_adc[n] - 1];
        a->list[a->n++] = (uint8_t)n;
    }
    for (int k = 0; k < 2; k++)
        adcs[k].cur = 0x80;                       // idle until an input is on
    CCM_CCGR0 |= CCM_CCGR0_GPT2_BUS(CCM_CCGR_ON) | CCM_CCGR0_GPT2_SERIAL(CCM_CCGR_ON);
    GPT2_CR = 0;
    GPT2_PR = 0;
    GPT2_SR = 0x3F;
    GPT2_IR = GPT_IR_OF1IE;
    GPT2_OCR1 = PIT_HZ / 1000000 * ADC_US - 1;    // the peripheral clock, 24 MHz
    GPT2_CR = GPT_CR_EN | GPT_CR_CLKSRC(1);
    attachInterruptVector(IRQ_GPT2, adc_isr);
    NVIC_SET_PRIORITY(IRQ_GPT2, ADC_PRIORITY);
    NVIC_ENABLE_IRQ(IRQ_GPT2);
    for (int k = 0; k < M_PINS; k++) {
        pinMode(comparator_pin[k], OUTPUT);
        digitalWriteFast(comparator_pin[k], LOW);
        pin_set[k] = portSetRegister(comparator_pin[k]);
        pin_clear[k] = portClearRegister(comparator_pin[k]);
        pin_mask[k] = digitalPinToBitMask(comparator_pin[k]);
    }
    analogWriteResolution(PWM_BITS);
    for (int c = 0; c < 4; c++) {
        analogWriteFrequency(output_pin[c], PWM_HZ);
        analogWrite(output_pin[c], 1 << (PWM_BITS - 1));
    }
    analogWriteFrequency(LED_PIN, PWM_HZ);
    analogWrite(LED_PIN, 0);
}

// the scope outputs follow their channels' codes, about every 10 µs; the LED its map's, every 1 ms
static void outputs_poll()
{
    static uint32_t last, led_last;
    static int led_was = -1;
    if (cycles() - last < F_CPU_ACTUAL / 100000)
        return;
    last = cycles();
    for (int c = 0; c < 4; c++)
        analogWrite(output_pin[c], m_dac(&mach, c) >> (16 - PWM_BITS));
    if (last - led_last >= F_CPU_ACTUAL / 1000) {
        led_last = last;
        int led = m_led(&mach, 0) >> (16 - PWM_BITS);
        if (led != led_was) {                      // a PWM write only when it changes
            analogWrite(LED_PIN, led);
            led_was = led;
        }
    }
}

// ---- the stream: the frames' samples into the ring (one writer, the frame interrupt; one reader, the loop) ----

#define RING_RAM   8192u                           // samples, 64 KB in RAM without a PSRAM
#define RING_PSRAM (1u << 20)                      // samples, the whole 8 MB PSRAM: 26 s at 40 kS/s, as the Arty's

extern "C" uint8_t external_psram_size;            // MB, from the Teensy's start-up (0: none fitted)
static uint64_t *ring;
static uint32_t ring_size;                         // a power of 2
static volatile uint32_t ring_in, ring_out, ring_lost;

static void stream_push(uint64_t s)
{
    uint32_t in = ring_in;
    if (in - ring_out < ring_size) {
        ring[in & (ring_size - 1)] = s;
        ring_in = in + 1;
    } else if (ring_lost != 0xFFFF) {
        ring_lost++;
    }
}

uint32_t stream_samples() { return ring_size; }
bool stream_in_psram() { return ring_size == RING_PSRAM; }

FLASHMEM
static void stream_init()
{
    if (external_psram_size >= 8)
        ring = (uint64_t *)extmem_malloc(RING_PSRAM * sizeof(uint64_t)), ring_size = RING_PSRAM;
    if (!ring)
        ring = (uint64_t *)malloc(RING_RAM * sizeof(uint64_t)), ring_size = RING_RAM;
    m_stream_push = stream_push;
}

// a new decimation (0: off); the ring empties
static void stream_start(uint32_t decimation)
{
    noInterrupts();
    m_write(&mach, M_STREAM, decimation);
    ring_in = ring_out = ring_lost = 0;
    interrupts();
}

// ---- frames ----

static uint32_t period_ticks = 12;     // the period in PIT ticks
static volatile bool gap_set;          // the PIT holds a late frame's longer gap (frame_isr)

static void frame_isr()
{
    PIT_TFLG0 = 1;
    uint32_t a = cycles();
    uint32_t f = a;
    m_frame(&mach);
    uint32_t c = cycles() - f;         // the engine's own clocks, as the Arty's ReadLastClocks
    pins_out();
    mach.last_clocks = c;
    if (c > mach.max_clocks)
        mach.max_clocks = c;
    uint32_t all = cycles() - a;
    mach.irq_last = all;
    if (all > mach.irq_max)
        mach.irq_max = all;
    if (gap_set) {                     // the last frame was late: its gap is over, the period is the period again
        PIT_LDVAL0 = period_ticks - 1; // (taken at the next reload)
        gap_set = false;
    }
    if (PIT_TFLG0) {                   // the next period began before this frame ended: the frames fall behind
        mach.late++;                   // (counted), and the next one waits at least as long as this one took,
        PIT_TCTRL0 = 0;                // so the loop, USB and the millisecond clock keep half the processor
        PIT_TFLG0 = 1;                 // however short the period. The flag set the interrupt pending in the NVIC
        asm volatile("dsb");           // while this one ran: that is cleared too, or the next frame would follow
        NVIC_CLEAR_PENDING(IRQ_PIT);   // at once, back to back
        uint32_t took = (uint32_t)((uint64_t)all * PIT_HZ / F_CPU_ACTUAL) + 1;
        PIT_LDVAL0 = (took > period_ticks ? took : period_ticks) - 1;
        gap_set = took > period_ticks;
        PIT_TCTRL0 = PIT_TCTRL_TIE | PIT_TCTRL_TEN;
    }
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
    period_ticks = (uint32_t)ticks;
    gap_set = false;
    PIT_LDVAL0 = (uint32_t)ticks - 1;
    PIT_TCTRL0 = PIT_TCTRL_TIE | PIT_TCTRL_TEN;
}

// one register write, between two frames
void write_reg(uint32_t a, uint64_t d)
{
    TRACE(3, a | 0x80000000u);
    noInterrupts();
    m_write(&mach, a, d);
    uint32_t p = mach.period;
    interrupts();
    if (a == M_PERIOD && p != period_set)
        timer_set(p);
    TRACE(3, a);
}

uint64_t read_reg(uint32_t a)
{
    TRACE(4, a | 0x80000000u);
    noInterrupts();
    uint64_t d = m_read(&mach, a);
    interrupts();
    TRACE(4, a);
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
        pins_out();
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
    m_init(&mach);                                 // the stream off too
    ring_in = ring_out = ring_lost = 0;
    pins_out();                                    // the maps are off: the comparator pins low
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

void answer(uint8_t cmd, uint8_t status)
{
    tx[4] = status;
    send(cmd, 1);
}

// ---- the startup patch: "FPAT", version 1, length, CRC-32 of the records, then the records (address 2,
// data 8), as on the Arty; a file in the program flash ----

#define PATCH_MAX   0x40000u          // header and records: 26,000 writes (the IDE's are a few hundred)
#define PATCH_MAGIC 0x54415046u       // "FPAT"
#define PATCH_FILE  "/patch.fpat"
#define FS_BYTES    (512u * 1024)     // the program flash's file system

LittleFS_Program fs;
bool fs_ok;
DMAMEM uint8_t patch[PATCH_MAX];
static uint32_t patch_len;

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

// the stored patch's header, when there is one
FLASHMEM
static bool patch_header(uint8_t *h)
{
    if (!fs_ok)
        return false;
    File f = fs.open(PATCH_FILE, FILE_READ);
    if (!f)
        return false;
    bool ok = f.read(h, 16) == 16 && get32(h) == PATCH_MAGIC && get32(h + 4) == 1 && get32(h + 8) <= PATCH_MAX - 16
              && get32(h + 8) % 10 == 0 && f.size() == 16 + get32(h + 8);
    f.close();
    return ok;
}

// the stored patch's writes, after an engine reset; true when there was one
FLASHMEM
static bool run_patch()
{
    uint8_t h[16];
    if (!patch_header(h))
        return false;
    uint32_t len = get32(h + 8);
    File f = fs.open(PATCH_FILE, FILE_READ);
    bool ok = f && f.read(patch, 16 + len) == 16 + len && crc32(patch + 16, len) == get32(h + 12);
    if (f)
        f.close();
    if (!ok)
        return false;
    reset_engine();
    for (uint32_t k = 0; k < len; k += 10)
        write_reg(get16(patch + 16 + k), (uint64_t)get32(patch + 22 + k) << 32 | get32(patch + 18 + k));
    return true;
}

FLASHMEM
static void startup_patch(const uint8_t *p, uint32_t n)
{
    uint8_t *o = tx + 5;
    if (n < 1) { answer(0x0A, BAD_LENGTH); return; }
    switch (p[0]) {
    case 1:                                        // begin: the records' length
        if (n != 5 || get32(p + 1) % 10 || get32(p + 1) > PATCH_MAX - 16) { answer(0x0A, BAD_LENGTH); return; }
        patch_len = get32(p + 1);
        answer(0x0A, OK);
        return;
    case 2: {                                      // data at an offset into the records
        if (n < 5) { answer(0x0A, BAD_LENGTH); return; }
        uint32_t at = get32(p + 1), k = n - 5;
        if (at + k > patch_len) { answer(0x0A, BAD_ADDRESS); return; }
        memcpy(patch + 16 + at, p + 5, k);
        answer(0x0A, OK);
        return;
    }
    case 3: {                                      // commit: write the file, read it back
        if (n != 5) { answer(0x0A, BAD_LENGTH); return; }
        uint32_t crc = crc32(patch + 16, patch_len);
        if (crc != get32(p + 1)) { answer(0x0A, BAD_CRC); return; }
        put32(patch, PATCH_MAGIC);
        put32(patch + 4, 1);
        put32(patch + 8, patch_len);
        put32(patch + 12, crc);
        uint32_t total = 16 + patch_len;
        if (!fs_ok) { answer(0x0A, FLASH_FAILED); return; }
        File f = fs.open(PATCH_FILE, FILE_WRITE_BEGIN);
        bool ok = f && f.write(patch, total) == total;
        if (f) {
            f.truncate(total);
            f.close();
        }
        if (ok) {
            File r = fs.open(PATCH_FILE, FILE_READ);
            ok = r && r.size() == total;
            for (uint32_t at = 0; ok && at < total; at += 256) {
                uint8_t back[256];
                uint32_t k = total - at < 256 ? total - at : 256;
                ok = r.read(back, k) == k && memcmp(back, patch + at, k) == 0;
            }
            if (r)
                r.close();
        }
        answer(0x0A, ok ? OK : FLASH_FAILED);
        return;
    }
    case 4:                                        // clear, and the names stored with it
        if (fs_ok && fs.exists(PATCH_FILE))
            fs.remove(PATCH_FILE);
        names_clear_stored();
        answer(0x0A, fs_ok && !fs.exists(PATCH_FILE) ? OK : FLASH_FAILED);
        return;
    case 5: {                                      // info
        uint8_t h[16];
        int stored = patch_header(h);
        o[0] = (uint8_t)stored;
        put32(o + 1, stored ? get32(h + 8) : 0);
        put32(o + 5, stored ? get32(h + 12) : 0);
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

static void message_body(uint8_t cmd, const uint8_t *p, uint32_t n);

static void message(uint8_t cmd, const uint8_t *p, uint32_t n)
{
    TRACE(2, 0x80000000u | n << 8 | cmd);
    message_body(cmd, p, n);
    TRACE(2, n << 8 | cmd);
}

static void message_body(uint8_t cmd, const uint8_t *p, uint32_t n)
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
    case 0x08: {
        if (n != 2) { answer(cmd, BAD_LENGTH); return; }
        uint32_t most = get16(p), fit = (MAX_PAYLOAD - 7) / 8, have = ring_in - ring_out;
        if (most == 0 || most > fit)
            most = fit;
        uint32_t k = have < most ? have : most;
        put16(o, 0);                               // no FIFO in front of the ring
        put16(o + 2, (uint16_t)ring_lost);
        put16(o + 4, (uint16_t)k);
        uint32_t out = ring_out;
        for (uint32_t i = 0; i < k; i++) {
            uint64_t s = ring[out++ & (ring_size - 1)];
            put32(o + 6 + 8 * i, (uint32_t)s);
            put32(o + 10 + 8 * i, (uint32_t)(s >> 32));
        }
        ring_out = out;
        tx[4] = OK;
        send(cmd, 7 + 8 * k);
        return;
    }
    case 0x09:
        if (n != 4) { answer(cmd, BAD_LENGTH); return; }
        stream_start(get32(p));
        answer(cmd, OK);
        return;
    case 0x0A:
        startup_patch(p, n);
        return;
    case 0x0B:
        names_message(p, n);
        return;
    default:
        answer(cmd, UNKNOWN);
        return;
    }
}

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

// ---- the watchdog: WDOG1, 4 s, fed by the loop ----

char crash_text[1024];

class TextPrint : public Print {                   // CrashReport into crash_text
public:
    size_t n = 0;
    size_t write(uint8_t b) override
    {
        if (n + 1 < sizeof crash_text)
            crash_text[n++] = (char)b;
        crash_text[n] = 0;
        return 1;
    }
};

FLASHMEM
static void watchdog_init()
{
    CCM_CCGR3 |= CCM_CCGR3_WDOG1(CCM_CCGR_ON);
    WDOG1_WMCR = 0;                                // no power-down counter
    WDOG1_WCR = WDOG_WCR_WDA | WDOG_WCR_SRS | WDOG_WCR_WT(7) | WDOG_WCR_WDE;   // (7 + 1) x 0.5 s
}

static inline void watchdog_feed()
{
    WDOG1_WSR = 0x5555;
    WDOG1_WSR = 0xAAAA;
}

FLASHMEM
void setup()
{
    {
        // what stopped the last run, if anything did: a fault, the watchdog, or breadcrumbs left behind
        uint32_t srsr = SRC_SRSR;
        TextPrint t;
        if (CrashReport || (srsr & SRC_SRSR_WDOG_RST_B))
            CrashReport.printTo(t);
        else
            CrashReport.clear();
    }
    watchdog_init();
    m_init(&mach);
    CCM_CCGR1 |= CCM_CCGR1_PIT(CCM_CCGR_ON);
    PIT_MCR = 0;
    PIT_TCTRL0 = 0;
    attachInterruptVector(IRQ_PIT, frame_isr);
    NVIC_SET_PRIORITY(IRQ_PIT, 0);
    NVIC_ENABLE_IRQ(IRQ_PIT);
    outside_init();
    stream_init();
    link_init(&ops, 50000);                        // 50 ms (link.h)
    Serial.begin(115200);                          // USB: the rate is ignored
    fs_ok = fs.begin(FS_BYTES);
    run_patch();                                   // a stored patch starts computing at once
    forth_setup();                                 // then the core: a saved source may use the patch
}

void loop()
{
    static uint8_t buf[512];
    watchdog_feed();
    TRACE(1, 0x80000001u);
    int n = Serial.available();
    if (n > 0) {
        if (n > (int)sizeof buf)
            n = sizeof buf;
        n = Serial.readBytes((char *)buf, n);
        uint64_t t = now_us();
        for (int i = 0; i < n; i++)
            link_byte(buf[i], t);
    }
    TRACE(1, 0x80000002u);
    link_poll(now_us());
    TRACE(1, 0x80000003u);
    run_steps();
    TRACE(1, 0x80000004u);
    outputs_poll();
    TRACE(1, 0x80000005u);
    forth_loop();
    TRACE(1, 6);
}
