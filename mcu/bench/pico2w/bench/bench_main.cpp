// bench_main.cpp: the benchmark on the Raspberry Pi Pico 2 W (RP2350, 2 x Cortex-M33), after the Teensy 4.1's
// (mcu/bench/teensy41). Core 1 computes the analog engine's frames and nothing else, its interrupts off;
// core 0 runs the HF32 simulator and USB. Results go out on USB serial as lines; run.ps1 reads them.
//
// The sources in src/ are copied there by build.ps1 (engine, simulator, tables, kernel image, input).

#include <Arduino.h>
#include "src/engine.h"
#include "src/bench_tables.h"
#include "src/check_script.h"
#include "src/expect.h"
#include "src/hf32sim.h"
#include "src/forth_image.h"
#include "src/forth_input.h"

#define DEMCR  (*(volatile uint32_t *)0xE000EDFC)
#define DWT_CR (*(volatile uint32_t *)0xE0001000)
#define DWT_CC (*(volatile uint32_t *)0xE0001004)

static ac_engine_t eng;
static int32_t fn_ram[AC_MAX_FUNCTIONS][1025];     // the live table's functions, out of the flash
static hf32_t core0;
static hf32_shared_t shared;

static inline uint32_t cycles() { return DWT_CC; }

struct stat_t { uint32_t min, max, n; uint64_t sum; };
static void st_reset(stat_t &s) { s.min = 0xFFFFFFFF; s.max = 0; s.sum = 0; s.n = 0; }
static void st_add(stat_t &s, uint32_t c) { if (c < s.min) s.min = c; if (c > s.max) s.max = c; s.sum += c; s.n++; }

// ---- core 1 ----

enum { JOB_NONE, JOB_COST, JOB_CHECK, JOB_PACE };
static volatile uint32_t job, job_stop;
static int job_case;
static uint32_t job_period;
static stat_t ic, op, hold, pace;
static uint32_t check_sum, pace_late, pace_jitter;

static void load_case(int c)
{
    start_table(&eng, &bench_cases[c].table);
    for (int k = 0; k < bench_cases[c].table.nfunctions; k++) {
        memcpy(fn_ram[k], eng.own.functions[k], sizeof fn_ram[k]);
        eng.own.functions[k] = fn_ram[k];
    }
}

static void __no_inline_not_in_flash_func(timed_frames)(int n, stat_t &s)
{
    st_reset(s);
    for (int f = 0; f < n; f++) {
        uint32_t a = cycles();
        ac_frame(&eng);
        st_add(s, cycles() - a);
    }
}

// A frame every job_period clocks. Late: not finished when the next one is due.
static void __no_inline_not_in_flash_func(paced_frames)()
{
    st_reset(pace);
    pace_late = pace_jitter = 0;
    uint32_t due = cycles() + job_period;
    while (!job_stop) {
        while ((int32_t)(cycles() - due) < 0) {
        }
        uint32_t a = cycles();
        ac_frame(&eng);
        uint32_t b = cycles();
        st_add(pace, b - a);
        if (a - due > pace_jitter) pace_jitter = a - due;
        due += job_period;
        if ((int32_t)(b - due) >= 0) {
            pace_late++;
            due = b + job_period;
        }
    }
}

void setup1()
{
    DEMCR |= 1u << 24;
    DWT_CR |= 1;
}

void loop1()
{
    if (!job)
        return;
    __dmb();
    noInterrupts();
    load_case(job_case);
    if (job == JOB_COST) {
        ac_set_mode(&eng, AC_IC);
        timed_frames(10, ic);
        ac_set_mode(&eng, AC_OP);
        timed_frames(5000, op);
        ac_set_mode(&eng, AC_HOLD);
        timed_frames(200, hold);
    } else if (job == JOB_CHECK) {
        check_sum = check_run(&eng, bench_cases[job_case].table.nslots);
    } else {
        ac_set_mode(&eng, AC_OP);
        paced_frames();
    }
    interrupts();
    __dmb();
    job = JOB_NONE;
}

// ---- core 0 ----

static void start_job(int j, int c) { job_case = c; job_stop = 0; __dmb(); job = j; }
static void wait_job() { while (job) delay(1); __dmb(); }

static void line(const char *fmt, ...)
{
    char s[240];
    va_list v;
    va_start(v, fmt);
    vsnprintf(s, sizeof s, fmt, v);
    va_end(v);
    Serial.println(s);
}

static uint32_t op_avg[BENCH_CASES];

static void frame_costs()
{
    line("# frame costs: case kinds(S I M F C P G) terms slots | OP min avg max | IC max | HOLD avg (cycles)");
    for (int c = 0; c < BENCH_CASES; c++) {
        const ac_table_t *t = &bench_cases[c].table;
        int k[7] = {};
        for (int i = 0; i < t->nentries; i++)
            k[t->entries[i].kind]++;
        start_job(JOB_COST, c);
        wait_job();
        op_avg[c] = (uint32_t)(op.sum / op.n);
        line("COST %02d %d %d %d %d %d %d %d %d %d | %lu %lu %lu | %lu | %lu",
             c + 1, k[AC_SUMMER], k[AC_INTEGRATOR], k[AC_MULTIPLIER], k[AC_FUNCTION], k[AC_COMPARATOR], k[AC_SCALE],
             k[AC_GENERATOR], t->nterms, t->nslots, (unsigned long)op.min, (unsigned long)op_avg[c],
             (unsigned long)op.max, (unsigned long)ic.max, (unsigned long)(hold.sum / hold.n));
        line("NAME %d %s", c + 1, bench_cases[c].name);
    }
}

static void exactness()
{
    int bad = 0;
    for (int c = 0; c < BENCH_CASES; c++) {
        start_job(JOB_CHECK, c);
        wait_job();
        bool ok = check_sum == bench_expect[c];
        bad += !ok;
        line("CHECK %02d %08lX expected %08lX %s", c + 1, (unsigned long)check_sum, (unsigned long)bench_expect[c], ok ? "PASS" : "FAIL");
    }
    line("CHECKS %d wrong of %d", bad, BENCH_CASES);
}

static uint32_t fnv(uint32_t h, const uint8_t *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

// The kernel with forth_input (smoke.txt), as on the PC and the Teensy.
static const char *run_forth(uint32_t *ms)
{
    hf32_shared_init(&shared);
    hf32_init(&core0, &shared, (const uint8_t *)forth_image, sizeof forth_image, 0);
    uint32_t fed = hf32_input(&core0, forth_input, FORTH_INPUT_BYTES), h = 2166136261u;
    uint8_t buf[64];
    uint32_t t0 = millis(), n;
    while (core0.steps < 5000000ULL) {
        hf32_step(&core0);
        if (fed < FORTH_INPUT_BYTES && core0.rx_count < HF32_RX_SIZE)
            fed += hf32_input(&core0, forth_input + fed, FORTH_INPUT_BYTES - fed);
        if (core0.tx_count > 32) {
            n = hf32_output(&core0, buf, sizeof buf);
            h = fnv(h, buf, n);
        }
        if (fed == FORTH_INPUT_BYTES && hf32_done(&core0, 2000))
            break;
    }
    while ((n = hf32_output(&core0, buf, sizeof buf)) > 0)
        h = fnv(h, buf, n);
    *ms = millis() - t0;
    return h == FORTH_EXPECT_FNV && core0.steps == FORTH_EXPECT_STEPS ? "PASS" : "FAIL";
}

void setup() { Serial.begin(115200); }

void loop()
{
    while (Serial.read() != 'b')       // run.ps1 starts the benchmark with 'b'
        delay(10);
    line("HELLO pico2w F_CPU %lu chip %d", (unsigned long)rp2040.f_cpu(), (int)rp2350_chip_version());
    frame_costs();
    exactness();
    uint32_t ms;
    const char *ok = run_forth(&ms);
    line("FORTH alone %lu instructions %lu ms %s", (unsigned long)core0.steps, (unsigned long)ms, ok);
    // together: every case at the shortest period its average frame fills to 80 % at most
    const uint32_t periods[] = {5, 10, 20, 50, 100, 200};
    for (int c = 0; c < BENCH_CASES; c++) {
        for (uint32_t p : periods) {
            job_period = (uint32_t)(p * (rp2040.f_cpu() / 1000000u));
            if (op_avg[c] * 10 > job_period * 8)
                continue;
            start_job(JOB_PACE, c);
            ok = run_forth(&ms);
            job_stop = 1;
            wait_job();
            line("TOGETHER %02d %lu us | frames %lu late %lu start after due max %lu dur avg %lu max %lu of %lu | forth %lu ms %s",
                 c + 1, (unsigned long)p, (unsigned long)pace.n, (unsigned long)pace_late, (unsigned long)pace_jitter,
                 (unsigned long)(pace.sum / pace.n), (unsigned long)pace.max, (unsigned long)job_period, (unsigned long)ms, ok);
            break;
        }
    }
    line("DONE");
}
