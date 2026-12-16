# FANAHCOM on the Teensy 4.1: results of stages 1 to 5

**Measured 2026-12-15 and 2026-12-16 (design/mcu-port.md, stages 1 to 5). Results for the user's review; the decisions
they suggest (section 6) are proposals.**

Dr. Andreas Eppinger

## 1. What was built

| Part | Where | What it is |
|---|---|---|
| C engine | `mcu/engine/engine.c`, `engine.h` | `Engine.cs` (FANACOM's model) line by line, semi-implicit pass only, integer arithmetic; the integrator's 128-bit product by 32-bit pieces (`ac_mul_shr34`), no compiler extension |
| Sine table | `mcu/engine/sine_table.h` | generated from `Engine.SineTable`, as `ac_sine_table.svh` |
| Vectors | `mcu/tools/EngineVectors` | the 17 examples of the IDE and 3 random patches (the third is the whole machine), each table with a script after `tools/RtlVectors` (inputs, IC, OP, turned potentiometers, HOLD, REP, a single run, a reload) and the model's results after every frame; also writes the benchmark tables |
| Engine test | `mcu/engine/test/run_tests.ps1` | builds the C engine on the PC (Vivado's MinGW gcc) and compares every frame |
| HF32 simulator | `mcu/forth/hf32sim.c`, `hf32sim.h` | `forth/tools/hf32.py`'s `Machine` line by line, with its integer float unit; the hybrid link through two callbacks |
| Simulator test | `mcu/forth/test/run_iss_check.py`, `hf32_run.c` | every single-core input of `forth/sim` through `hf32.py` and through the C simulator, output and final state compared byte for byte |
| Benchmark | `mcu/bench/teensy41` | `build.ps1` (arduino-cli with PJRC's Teensy platform 1.62.0), `run.ps1` (reads the results), the sketch |

## 2. Bit-exactness on the PC

- **Engine:** all 20 tables, 47,000 frames: every frame's values, mode, frame and run counters, overload
  flag; at 1,120 checkpoints the peaks, overload lamps and 4,424 integrator and generator states: **all
  equal**. The 128-bit product: 2,000,000 random pairs against `__int128`, 0 wrong. A deliberately
  corrupted state in a copy of a vector file is found.
- **HF32 simulator:** all 12 single-core inputs (`board31`, `divide`, `float`, `leds`, `manual_checks`,
  `manual_examples`, `patgen`, `periph`, `pwm`, `shield`, `smoke`, `xadc_stim`), 26 million instructions:
  **all equal** to `hf32.py`, output and final status (instruction count, stack pointers, LEDs).

## 3. Frame costs on the Teensy 4.1 (600 MHz, -O2)

Cycles of the cycle counter around single frames: OP over 5,000 frames, IC over 10, HOLD over 200.
The largest OP frame is the first of a run (it clears the lamps and peaks).

| # | Table | Elements | Terms | OP min / avg / max | OP µs | IC max | HOLD avg |
|---|---|---|---|---|---|---|---|
| 1 | Harmonic oscillator | 3 | 4 | 314 / 314 / 838 | 0.52 | 320 | 129 |
| 2 | Damped mass-spring system | 3 | 5 | 331 / 331 / 983 | 0.55 | 320 | 129 |
| 3 | Pendulum (sin from a function generator) | 4 | 5 | 428 / 429 / 1,094 | 0.71 | 444 | 242 |
| 4 | Van der Pol oscillator | 6 | 11 | 639 / 639 / 1,339 | 1.06 | 617 | 391 |
| 5 | Duffing oscillator | 8 | 15 | 827 / 828 / 1,563 | 1.38 | 703 | 403 |
| 6 | Lorenz attractor | 8 | 17 | 800 / 804 / 1,553 | 1.34 | 737 | 457 |
| 7 | Rössler attractor | 6 | 14 | 668 / 668 / 1,426 | 1.11 | 572 | 319 |
| 8 | Predator and prey | 5 | 10 | 504 / 504 / 1,167 | 0.84 | 531 | 295 |
| 9 | Bouncing ball | 5 | 10 | 536 / 536 / 1,235 | 0.89 | 533 | 326 |
| 10 | Heat conduction in a rod | 8 | 15 | 809 / 835 / 1,546 | 1.39 | 545 | 369 |
| 11 | Low-pass filter (signal generator) | 3 | 3 | 336 / 336 / 1,030 | 0.56 | 346 | 199 |
| 12 | Switch, lag and LED | 3 | 5 | 329 / 329 / 1,038 | 0.55 | 348 | 207 |
| 13 | Parameter sweep | 4 | 6 | 444 / 444 / 1,143 | 0.74 | 350 | 215 |
| 14 | Shooting method | 5 | 6 | 496 / 496 / 1,277 | 0.83 | 516 | 308 |
| 15 | Controlled plant | 2 | 4 | 269 / 271 / 456 | 0.45 | 163 | 57 |
| 16 | Line in through a 1 kHz filter | 4 | 6 | 388 / 391 / 1,104 | 0.65 | 424 | 273 |
| 17 | MAX1000: tilt the board | 7 | 16 | 740 / 743 / 1,488 | 1.24 | 665 | 493 |
| 18 | Random patch, gentle | 34 | 80 | 3,455 / 3,492 / 4,327 | 5.82 | 3,152 | 2,419 |
| 19 | Random patch, overloads | 34 | 77 | 3,650 / 3,733 / 4,426 | 6.22 | 3,189 | 2,516 |
| 20 | Random patch, whole machine | 74 | 267 | 8,527 / 8,590 / 9,066 | 14.32 | 8,477 | 6,310 |

**Cost model** (least squares over the 20 averages, largest error 6.3 %), in clocks at 600 MHz:

| Per frame | Per term | Summer | Integrator | Multiplier | Function | Comparator | Scale | Generator |
|---|---|---|---|---|---|---|---|---|
| 36 | 10 | 73 | 90 | 70 | 82 | 77 | 98 | 99 |

Against the estimate of mcu-port.md 4.2: a term costs 10 clocks (estimated 3), an element 70 … 100
(estimated 25). All examples compute a frame in 1.4 µs or less, so they fit a 2 µs frame (with little margin for the
largest, section 5); the whole machine needs 14.3 µs, not 3 … 5 µs.

Compiled with -O3 and link-time optimisation instead, the engine got 3 … 8 % slower (whole machine 9,164
clocks) and the Forth simulator 27 % faster; that run stopped after its fifth combined test (not
investigated). The benchmark stays at -O2.

## 4. The HF32 simulator on the board

`smoke.txt` (1,099,101 instructions) on the board: output checksum and instruction count equal to
`hf32.py` (PASS) in every run, alone and in all 19 combined runs.

| | Instructions per second |
|---|---|
| HF32 in the Arty's logic | about 50 M per core |
| C simulator alone, -O2 | **5.3 M** (206 ms), about 113 clocks per instruction |
| C simulator alone, -O3 + LTO | 6.8 M (162 ms) |
| PC (for comparison) | about 60 M |

The estimate of mcu-port.md 5.3 (15 … 30 M) was 3 … 6 times too high. Replacing a 64-bit `% 100` per
instruction (the nominal millisecond) by a counter gained only 7 %; the cost lies in the simulator's
general instruction path.

## 5. Engine and Forth together

The engine in an `IntervalTimer` interrupt of the highest priority, the simulator running `smoke.txt` in
the loop. Each table at the shortest of 2, 5, 10 µs where its average frame is below 70 % of the period.

| # | Period µs | Late frames | Frame gap (clocks) | Longest frame (of the period) | Forth ms | Forth's share |
|---|---|---|---|---|---|---|
| 1 | 2 | 0 | 1187 … 1214 | 543 (45 %) | 473 | 44 % |
| 4 | 2 | 0 | 1183 … 1217 | 886 (74 %) | 1091 | 19 % |
| 5 | 2 | 0 | 1130 … 1258 | 1,085 (90 %) | 2191 | 9 % |
| 6 | 2 | 0 | 1154 … 1238 | 1,060 (88 %) | 2089 | 10 % |
| 10 | 5 | 0 | 2986 … 3014 | 1,061 (35 %) | 347 | 59 % |
| 13 | 2 | 0 | 1187 … 1214 | 675 (56 %) | 585 | 35 % |
| 14 | 2 | 0 | 1187 … 1214 | 756 (63 %) | 757 | 27 % |
| 15 | 2 | 0 | 1186 … 1214 | 491 (41 %) | 404 | 51 % |
| 17 | 2 | 0 | 1186 … 1214 | 1,024 (85 %) | 1566 | 13 % |
| 18 | 10 | 0 | 5999 … 6001 | 3,898 (65 %) | 639 | 32 % |

(All 19 runs in `mcu/build/bench-teensy41.txt`; the whole machine had no period of 10 µs or less.)

- **No late frame** in about 7.7 million frames; the frame-to-frame spread is ±14 clocks (±23 ns) for
  most tables, ±64 clocks (±0.1 µs) when the engine uses 90 % of the period.
- **Each interrupt costs about 350 … 600 clocks** beyond the engine's own frame (case 1: 314 clocks of
  engine work leave Forth 44 %, not 74 %; case 18 about 590): `IntervalTimer`'s shared handler, entry and
  exit, and, with generators and functions, their tables read from flash through the cache.
- Forth's share at 2 µs is 9 … 51 %, that is 0.5 … 2.7 M instructions per second. The examples' Forth
  programs (a PI step every 10 ms) need far less.

## 6. What it means for the design

| Decision | Proposal after the measurements |
|---|---|
| M2 Engine | **confirmed:** the C translation is bit-exact on the PC and runs on the board. New: the MAX1000's table words cannot hold the full machine (7-bit slots, 8-bit term index, 3-bit units): stage 2 needs its own word layout, `SoftwareImage` |
| M5 Real time | **confirmed:** a timer interrupt keeps the frames exact to ±0.1 µs. Stage 2 uses its own PIT or GPT vector instead of `IntervalTimer`, and copies the sine and function tables into the tightly coupled RAM |
| 4.4 Profile | the full machine stays; frames **2, 5, 10, 20 µs** (not 1 µs); the IDE chooses with the cost model of section 3 plus the interrupt's 350 … 600 clocks and a margin. The whole machine runs at 20 µs (generators up to 5 kHz). Of the IDE's 17 examples, 11 take at most 600 clocks and fit 2 µs with room (generators up to 50 kHz); Van der Pol, Rössler, Duffing, Lorenz and the tilt example (640 … 830 clocks) ran at 2 µs without a late frame but used 74 … 90 % of the period, the heat rod (835) was tested at 5 µs: whether these get 2 or 5 µs (20 kHz) depends on the margin the IDE keeps, or on a faster engine |
| 5.3 Forth speed | 5 M instructions per second alone, about a tenth of the Arty's core; enough for the examples. A faster simulator (fewer clocks per instruction) is a stage 4 task, not a blocker |

Possible gains not tried in stage 1: the element overhead (70 … 100 clocks) with per-kind loops and
32-bit limits, which the vectors would recheck at once on the PC; the simulator's instruction path.

## 7. The board

The Teensy 4.1 ran MicroPython 1.22.2 (empty `/flash`) when it arrived; it now holds the benchmark
(`mcu/build/teensy41/bench.ino.hex`). MicroPython leaves the board in the NXP ROM loader with
`machine.bootloader()`; PJRC's loader needs one press of the program button from there.

## 8. Stage 2: engine and link on the board

| Part | Where | What it is |
|---|---|---|
| Register machine | `mcu/engine/machine.c`, `machine.h` | the Arty's register map on the C engine (design/mcu-port.md 4.5); the engine got banks and states by unit for it (`ac_bank_t`, the entries' `st`) |
| Table words | `analog/engine/AnalogComputer.Engine/SoftwareImage.cs` | `EngineKind.Software`, the cost model of section 3, `BoardProfile.Teensy41` (frames 2, 5, 10, 20 µs at 600 MHz), hello profile 2; the IDE's SIM menu has the Teensy's machine |
| Vectors | `tools/RtlVectors --software` | the RTL vectors with the Teensy's words and frames: 16 examples (the MAX1000's tilt example has no place on it), 3 random patches |
| PC test | `mcu/engine/test/run_tests.ps1` | after the engine's 47,000 frames, the register machine against those vectors |
| Firmware | `mcu/teensy41/fanahcom`, `build.ps1` | the machine, the frame interrupt on the PIT's own vector, FANACOM's commands 0x01 … 0x07 on USB through `hybrid/sw/src/link.c` |

Results, all on 2026-12-15:

| Check | Result |
|---|---|
| Engine against the model, PC | 20 files, 47,000 frames: all equal (after the bank change too) |
| Register machine against the vectors, PC | 19 files, 44,650 frames, 95 captures: all pass; a corrupted state is found |
| BoardCheck `vectors` on the board | 19 files: **all pass**, 24 s (in the first run after the upload the port failed after 12 files; the next two runs passed, see below) |
| BoardCheck `live` on the board | 16 examples in real time, captures and integrator states equal the model's, **no late frame**; 11 at 2 µs, Van der Pol, Duffing, Lorenz, Rössler and the heat rod at 5 µs |
| BoardCheck `machine` on the board | **all pass**: REP sweeps equal the model's run, three potentiometer settings, manual OP, 0.500 M frames a second at 2 µs, the switch to 5 µs |
| Unit tests | 171 (3 new for the Teensy's profile): all pass |

The first `vectors` run, right after the upload, lost the port after 12 files (Windows: "device not
functioning"); the file it stopped in passed alone, and two whole runs after it passed. Watched in the
later stages; if it comes back, the firmware's USB writes are the first suspect.

The cost model's estimate for the examples (section 3) and what the board does agree: the longest frame
`live` saw (with the first frame of a run and IC) is 690 … 1,360 clocks, below the period every time.
How much of each period the interrupt's own vector leaves to the Forth core is measured in stage 4.

## 9. Stage 3: the outside world

| Part | Where | What it is |
|---|---|---|
| Registers | `mcu/engine/machine.c`, `machine.h` | the Arty wrapper's input map, pin map and DAC codes (level 2.0); the engine keeps each comparator's decision |
| Firmware | `mcu/teensy41/fanahcom/fanahcom_main.cpp` | A0 … A8 on the two ADCs (their own 5 µs timer), the PWM scope outputs, the comparator pins, the startup patch in LittleFS (command 0x0A); pins and settings in design/mcu-port.md 7 |
| IDE | `StartupPatch.cs` | a stored patch carries the board's own table words and period (it was the Arty's) |
| BoardCheck | `io`, `patch` | the Teensy's rates, pins and messages; `patch keep`, `patch status` and `patch clear` for a real power-up |

Results, all on 2026-12-15, inputs open:

| Check | Result |
|---|---|
| Register machine, PC | 19 files and the outside world registers: all pass |
| BoardCheck `io` | **all pass**: A0 … A8 at 39.9 kS/s (ADC1) and 49.9 kS/s (ADC2), each in its slot as the Arty converts it; DAC codes +1 → 59008, −1 → 6528, C1's ±1, A0's slot; pin 28 follows C1 (high in about half the reads of a 1234.5 Hz sine), 29 … 31 low |
| BoardCheck `patch` | **all pass**: the Lorenz attractor in REP stored (710 bytes, 0.2 s) and read back, run as at power-up (output A moves), cleared |
| Real power-up | `patch keep`, a reset by upload, `patch status`: the stored patch ran on its own (about 200,000 frames a second at 5 µs, in IC), then cleared |
| BoardCheck `vectors`, `live`, `machine` | all pass again; `live` with **no late frame** in 16 examples |
| Unit tests | 172 (1 new: a stored patch with the Teensy's words): all pass |

What the stage changed on the way:

- **The core's ADC setting took about 10 µs a conversion** (the asynchronous clock halved, the long
  sample): 20 … 25 kS/s an input. With the clock undivided and the short sample, a conversion takes
  well under 5 µs.
- **Conversions in the frame interrupt cost the frames too much.** Reading a result and starting the
  next conversion took 200 … 300 clocks a frame (a peripheral access is tens of clocks); at 2 µs, three
  examples ran late in `live` and the link stopped once. The ADCs now have their own timer below the
  frame's priority, and convert only the inputs whose map is on.
- **A bank switch cleared all 256 lamps and peaks** (about 700 clocks in one frame): now only the slots
  the old bank used. The longest frame of a 2 µs example fell by about 300 clocks.
- **The comparator pins are written only when they change** (a GPIO write is about 25 clocks).
- **A late frame skips the period** it ran into (design/mcu-port.md 4.3).

The frame interrupt against the engine's own clocks, every vector table at its frame with all nine
inputs mapped (1 s, the last and the longest frame):

| Frame | Tables | Engine, last | Interrupt, last | Interrupt, longest | Period |
|---|---|---|---|---|---|
| 2 µs | 9 examples | 360 … 550 | 460 … 680 | 850 … 1,080 | 1,200 |
| 5 µs | 7 examples | 630 … 920 | 750 … 1,030 | 1,100 … 1,400 | 3,000 |
| 10 µs | 2 random patches | 3,320 | 3,440 | 3,800 | 6,000 |
| 20 µs | the whole machine | 7,760 | 7,870 | 8,200 | 12,000 |

The cost model's interrupt figure went from 350 to 450 clocks. Lotka-Volterra and the bouncing ball
move from 2 to 5 µs with it: at 2 µs they still ran one frame late in 500,000 now and then.

## 10. Stage 4: the Forth core

| Part | Where | What it is |
|---|---|---|
| Forth side | `mcu/teensy41/fanahcom/forth.cpp`, `fanahcom.h` | the HF32 simulator with the Arty's kernel image (`forth_image.h`, built by `build.ps1`), the terminal, the SOH requests, the saved source and the name table (command 0x0B) |
| Simulator | `mcu/forth/hf32sim.c`, `src/hf32_config.h` | `ms@` and `us@` from the Teensy's own clocks (`HF32_MS_NOW`, `HF32_US_NOW`); the PC build keeps the counted values |
| Watchdog | `fanahcom_main.cpp` | WDOG1, 4 s; the firmware's steps as CrashReport breadcrumbs; after a reset the terminal and the request `crash` say where it stopped |
| IDE | `BoardLink.cs`, `HardwareImage.cs` | `IsHybrid` for the Teensy from wrapper level 2.1 (`TeensyForthVersion`); the Arty's gate is unchanged |
| HybridCheck | `hybrid/tools/HybridCheck` | the patch compiled for the board it runs on (it used the Arty's frames); `--forth` shows the core's output as it comes |

The firmware's `version` answer: firmware fanahcom 3.0, protocol 3, kernel 9217 words, cell 32, float
32, cores 1, board teensy-4.1. The `board` request is refused (no board package before stage 5); a core
number other than 0 is refused. The kernel's banner still names the Arty Z7-20 (the image is the
Arty's, unchanged).

Results, all on 2026-12-16:

| Check | Result |
|---|---|
| Terminal | integers, floats, definitions, `ms@` over `1000 ms` (1,007), `words`, the stack, `mux` (marker `@0`), Ctrl-R |
| HybridCheck | **pass**: the name table, D0 and `d!`, `pot!`, a single run (I1 = -0.17), overload, `I1 d!` refused |
| Sweep | within 1e-5 of theory at every damping, as on the Arty |
| Shooting | V(0) = 0.3698683, X(0.4 s) = 0.7500007: the Arty's value |
| Plant | y = 0.5017 for a set point of 0.5 after 10 s, u = 0.4984 |
| Real power-up | startup patch, name table (D0, X1) and a saved source with autostart stored; after unplugging: the patch computing, the names there, the source fed in (`last fed`); then all cleared |
| Two-core words | `core#` 0, locks and `shared` as on the Arty; `send` fills the absent partner's mailbox (32 words, then it waits), `receive` waits until Ctrl-R (design/mcu-port.md 5.4) |
| BoardCheck `io`, `patch`, `vectors`, `live`, `machine` | all pass with the core running |
| PC | the C simulator against `hf32.py` (12 inputs equal), the register machine (19 files), 54 + 118 unit tests (1 changed: the Teensy is hybrid at 2.1) |

What the stage changed on the way:

- **A late frame did not skip its period** (stage 3's change). Clearing the timer's flag left the
  interrupt pending in the NVIC, so the next frame still followed at once. A patch compiled for the
  Arty's 2 µs ran back to back at the highest priority, and USB and the millisecond clock stopped: the
  sweep hung after the restart, and the port timed out. The interrupt now clears its pending state
  too and starts the period again. Check: the whole machine at 2 µs (about 8,000 clocks of 1,200), 63,574
  frames late in 63,576, the terminal still answering.
- **The watchdog** found it: the breadcrumbs showed the loop stuck in a register write while the frames
  ran.
- **The core's clock** was the simulator's step count (5.3 M instructions a second assumed); `ms` and
  `ms@` now use the Teensy's millisecond counter.

Memory: the kernel image (36,868 bytes, 487 words) in flash; the core's 128 KB, its input ring (64 KB),
the source buffer and the name tables in RAM2; about 8 KB of RAM1 left for the stack.

## 11. Stage 5: board support and the stream

| Part | Where | What it is |
|---|---|---|
| Register machine | `mcu/engine/machine.c`, `machine.h` | the stream's decimation (0xF030) and sample rule, the LED maps (0xF050), as the Arty's wrapper |
| Firmware 3.1 | `fanahcom_main.cpp` | commands 0x08 and 0x09, the ring (PSRAM when fitted, else 64 KB in RAM), the LED on pin 13, wrapper level 2.2; a late frame's next frame waits as long as it took |
| IDE | `BoardProfile.cs`, `BoardLink.cs`, `Board.cs`, `StartupPatch.cs`, `MainWindow.xaml.cs` | the bare Teensy's machine (no switches, buttons, RGB LEDs or line in/out; one lamp), the Teensy gates for board support and the stream, a stored patch's LED maps for the board's profile (they were the Arty's for every board), the status tooltip with the Teensy's pins |
| BoardCheck | `stream`, `keys` | the stream compiled for the board's profile (it loaded the Arty's table words); `keys` on a board without keys checks the LED alone |
| Manual | `docs/Manual.md` 11.2 | the Teensy 4.1: loading, connecting, pins, Forth on one core, the watchdog |
| Release | `tools/Make-Release.ps1` | `FANAHCOM-Board-Teensy41-<version>.zip` with `fanahcom.hex` |

Results, all on 2026-12-16 (this Teensy has no PSRAM: the ring holds 8,192 samples):

| Check | Result |
|---|---|
| BoardCheck `stream` | **all pass**: Lorenz 120,477 samples every 5 frames, harmonic oscillator 115,841 and low-pass filter 116,237 every 13 frames, each sample equal to the model, none lost, about 300 KB/s |
| BoardCheck `keys` | LED0 full (code FFFF), half (8000), dark at 0 MU |
| Overload | the whole machine at periods of 1,200 and 200 clocks: every frame late, the terminal answering, no watchdog reset |
| Firmware upload | a saved source stays in the flash through an upload |
| BoardCheck `io`, `patch`, `vectors`, `live`, `machine` | all pass; `live` 14 examples, 3 too big for the bare Teensy (the switch, line in/out, the MAX1000's accelerometer) |
| HybridCheck, sweep, shooting, plant | pass, the same numbers as in stage 4 |
| PC | engine and register machine (19 files), 54 + 118 unit tests (the Teensy's gates at 2.2, the examples it refuses), the IDE's self-test |

What the stage changed on the way:

- **The stream check stopped the board.** It loaded the Arty's table words with the Arty's period
  (200 clocks of 200 MHz), which the Teensy took as 0.5 µs. Every frame was late, and with the
  period restarted after each one the loop kept 0.5 µs in ten: the watchdog reset the board. A late
  frame's next frame now waits at least as long as the late one took, so an overload leaves the
  loop half the processor; the check compiles for the board's profile.
- **RAM1 ran out of code blocks** (32 KB each, 96 KB used): the cold code went to flash.

