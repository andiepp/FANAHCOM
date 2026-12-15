// bench_main.cpp: the stage 1 benchmark on the Teensy 4.1 (design/mcu-port.md, 11.1): the C engine's frame costs for the
// example and random tables, the HF32 simulator's speed and output, and both together with the engine in a
// timer interrupt. Results go out on USB serial as lines; mcu/bench/teensy41/run.ps1 reads them.
//
// The sources in src/ are copied there by build.ps1 (engine, simulator, tables, kernel image, input).

#include <Arduino.h>
#include "src/engine.h"
#include "src/bench_tables.h"
#include "src/hf32sim.h"
#include "src/forth_image.h"
#include "src/forth_input.h"

static ac_engine_t eng;                 // DTCM (RAM1), as the firmware would keep it
static hf32_t core0;
static hf32_shared_t shared;

static inline uint32_t cycles() { return ARM_DWT_CYCCNT; }

static void counts(const ac_table_t *t, int *k)
{
    for (int i = 0; i < 7; i++)
        k[i] = 0;
    for (int i = 0; i < t->nentries; i++)
        k[t->entries[i].kind]++;
}

static void start_table(const ac_table_t *t)
{
    ac_init(&eng, t);
    int32_t v = (int32_t)(0.37 * (1 << 30));
    for (int i = 0; i < t->ninputs; i++) {
        ac_set_input(&eng, t->inputs[i], v);
        v = (int32_t)(-0.7 * v);
    }
}

struct stat_t { uint32_t min, max; uint64_t sum; uint32_t n; };
static void st_reset(stat_t &s) { s.min = 0xFFFFFFFF; s.max = 0; s.sum = 0; s.n = 0; }
static void st_add(stat_t &s, uint32_t c) { if (c < s.min) s.min = c; if (c > s.max) s.max = c; s.sum += c; s.n++; }

static void frame_costs()
{
    Serial.println("# frame costs: case kinds(S I M F C P G) terms slots | OP min avg max | IC max | HOLD avg (cycles at F_CPU)");
    for (int c = 0; c < BENCH_CASES; c++) {
        const ac_table_t *t = &bench_cases[c].table;
        int k[7];
        counts(t, k);
        start_table(t);
        stat_t ic, op, hold;
        st_reset(ic); st_reset(op); st_reset(hold);
        ac_set_mode(&eng, AC_IC);
        for (int f = 0; f < 10; f++) {
            uint32_t a = cycles();
            ac_frame(&eng);
            st_add(ic, cycles() - a);
        }
        ac_set_mode(&eng, AC_OP);
        for (int f = 0; f < 5000; f++) {
            uint32_t a = cycles();
            ac_frame(&eng);
            st_add(op, cycles() - a);
        }
        ac_set_mode(&eng, AC_HOLD);
        for (int f = 0; f < 200; f++) {
            uint32_t a = cycles();
            ac_frame(&eng);
            st_add(hold, cycles() - a);
        }
        char line[200];
        snprintf(line, sizeof line, "COST %02d %d %d %d %d %d %d %d %d %d | %lu %lu %lu | %lu | %lu",
                 c + 1, k[AC_SUMMER], k[AC_INTEGRATOR], k[AC_MULTIPLIER], k[AC_FUNCTION], k[AC_COMPARATOR], k[AC_SCALE],
                 k[AC_GENERATOR], t->nterms, t->nslots, (unsigned long)op.min, (unsigned long)(op.sum / op.n),
                 (unsigned long)op.max, (unsigned long)ic.max, (unsigned long)(hold.sum / hold.n));
        Serial.println(line);
        Serial.print("NAME ");
        Serial.print(c + 1);
        Serial.print(' ');
        Serial.println(bench_cases[c].name);
    }
}

static uint32_t fnv(uint32_t h, const uint8_t *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

// The kernel with forth_input (smoke.txt), as on the PC; returns the output's checksum.
static volatile uint32_t forth_steps;
static uint32_t run_forth(uint32_t *out_bytes, uint32_t *elapsed)
{
    hf32_shared_init(&shared);
    hf32_init(&core0, &shared, (const uint8_t *)forth_image, sizeof forth_image, 0);
    uint32_t fed = hf32_input(&core0, forth_input, FORTH_INPUT_BYTES), h = 2166136261u, bytes = 0;
    uint8_t buf[64];
    uint32_t t0 = millis();
    while (core0.steps < 50000000ULL) {
        hf32_step(&core0);
        if (fed < FORTH_INPUT_BYTES && core0.rx_count < HF32_RX_SIZE)
            fed += hf32_input(&core0, forth_input + fed, FORTH_INPUT_BYTES - fed);
        if (core0.tx_count > 32) {
            uint32_t n = hf32_output(&core0, buf, sizeof buf);
            h = fnv(h, buf, n);
            bytes += n;
        }
        if (fed == FORTH_INPUT_BYTES && hf32_done(&core0, 2000))
            break;
    }
    uint32_t n;
    while ((n = hf32_output(&core0, buf, sizeof buf)) > 0) {
        h = fnv(h, buf, n);
        bytes += n;
    }
    *elapsed = millis() - t0;
    *out_bytes = bytes;
    forth_steps = (uint32_t)core0.steps;
    return h;
}

static void forth_alone()
{
    uint32_t bytes, ms;
    uint32_t h = run_forth(&bytes, &ms);
    char line[160];
    snprintf(line, sizeof line, "FORTH alone %lu instructions %lu ms %lu bytes checksum %08lX expected %lu %08lX %s",
             (unsigned long)forth_steps, (unsigned long)ms, (unsigned long)bytes, (unsigned long)h,
             (unsigned long)FORTH_EXPECT_STEPS, (unsigned long)FORTH_EXPECT_FNV,
             h == FORTH_EXPECT_FNV && forth_steps == FORTH_EXPECT_STEPS ? "PASS" : "FAIL");
    Serial.println(line);
}

// The engine in a timer interrupt every period, the simulator in the loop.
static IntervalTimer frame_timer;
static volatile uint32_t isr_n, isr_late, isr_max_dur, isr_last, isr_max_gap, isr_min_gap;
static uint32_t isr_period;

static void frame_isr()
{
    uint32_t a = cycles();
    if (isr_n) {
        uint32_t gap = a - isr_last;
        if (gap > isr_max_gap) isr_max_gap = gap;
        if (gap < isr_min_gap) isr_min_gap = gap;
        if (gap > isr_period + isr_period / 10) isr_late++;
    }
    isr_last = a;
    ac_frame(&eng);
    uint32_t d = cycles() - a;
    if (d > isr_max_dur) isr_max_dur = d;
    isr_n++;
}

static void together(int c, float period_us)
{
    const ac_table_t *t = &bench_cases[c].table;
    start_table(t);
    ac_set_mode(&eng, AC_OP);
    isr_n = isr_late = isr_max_dur = isr_max_gap = 0;
    isr_min_gap = 0xFFFFFFFF;
    isr_period = (uint32_t)(period_us * (F_CPU_ACTUAL / 1e6f));
    frame_timer.priority(0);
    frame_timer.begin(frame_isr, period_us);
    uint32_t bytes, ms;
    uint32_t h = run_forth(&bytes, &ms);
    frame_timer.end();
    char line[220];
    snprintf(line, sizeof line, "TOGETHER %02d %.1f us | frames %lu late %lu gap %lu..%lu dur max %lu | forth %lu instructions %lu ms %s",
             c + 1, period_us, (unsigned long)isr_n, (unsigned long)isr_late, (unsigned long)isr_min_gap,
             (unsigned long)isr_max_gap, (unsigned long)isr_max_dur, (unsigned long)forth_steps, (unsigned long)ms,
             h == FORTH_EXPECT_FNV && forth_steps == FORTH_EXPECT_STEPS ? "PASS" : "FAIL");
    Serial.println(line);
}

static uint32_t op_avg(int c)
{
    start_table(&bench_cases[c].table);
    ac_set_mode(&eng, AC_OP);
    uint32_t a = cycles();
    for (int f = 0; f < 1000; f++)
        ac_frame(&eng);
    return (cycles() - a) / 1000;
}

void setup()
{
    Serial.begin(115200);
    while (!Serial && millis() < 5000) {
    }
}

void loop()
{
    while (Serial.read() != 'b')       // run.ps1 starts the benchmark with 'b'
        delay(10);
    char line[120];
    snprintf(line, sizeof line, "HELLO teensy41 F_CPU %lu", (unsigned long)F_CPU_ACTUAL);
    Serial.println(line);
    frame_costs();
    forth_alone();
    // together: every case whose frame fits 70 % of the period, at 2, 5 and 10 us
    const float periods[] = {2.0f, 5.0f, 10.0f};
    for (int c = 0; c < BENCH_CASES; c++) {
        uint32_t avg = op_avg(c);
        for (float p : periods) {
            if (avg < 0.7f * p * (F_CPU_ACTUAL / 1e6f)) {
                together(c, p);
                break;
            }
        }
    }
    Serial.println("DONE");
}
