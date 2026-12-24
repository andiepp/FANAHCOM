# FANAHCOM on the Raspberry Pi Pico 2 W: results of steps 1 and 2

**Measured 2026-12-24. Results for the user's review; sections 1 to 7 are step 1, the benchmark; section 8 is step 2, the engine and the
USB link.** The Pico 2 W
was set aside in design/mcu-port.md (decision M1) on estimates; the user took it up
again on 2026-12-24.

Dr. Andreas Eppinger

## 1. What was measured

`mcu/bench/pico2w`: the Teensy's benchmark on the RP2350 (2 x Cortex-M33, 150 MHz, chip version 2), built with
arduino-pico 6.5.0, `-O2`. The C engine and the HF32 simulator are the Teensy's, unchanged.

- **Core 1 computes the analog frames and nothing else**, its interrupts off, paced by the cycle counter.
- **Core 0 runs the Forth simulator** and USB.
- All of core 1's code and data, and the simulator's instruction path, are in RAM.

## 2. Bit-exactness

A checksum over every value after every frame (10 IC, 2,000 OP, 50 HOLD, 200 of a repetitive run) for all 20
tables, against the same engine on the PC: **all 20 equal**. The PC engine was checked again the same day against
the model's vectors (19 files, 44,650 frames, 0 mismatches). The Forth simulator's output and instruction count
equal `hf32.py` in every run.

## 3. Frame costs, and the engine beside Forth

"Paced" is the shortest of 5, 10, 20, 50, 100, 200 µs whose period the average frame fills to at most 80 %, with
the Forth simulator running on core 0 for 1.3 s.

| # | Table | Elements | Terms | OP avg, clocks | OP µs | Teensy µs | Paced | Longest frame, clocks | Late |
|---|---|---|---|---|---|---|---|---|---|
| 1 | Harmonic oscillator | 3 | 4 | 437 | 2.9 | 0.52 | 5 µs | 542 (72 %) | 0 |
| 2 | Damped mass-spring system | 3 | 5 | 455 | 3.0 | 0.55 | 5 µs | 560 (75 %) | 0 |
| 3 | Pendulum (sin from a function generator) | 4 | 5 | 548 | 3.7 | 0.71 | 5 µs | 664 (89 %) | 0 |
| 4 | Van der Pol oscillator | 6 | 11 | 761 | 5.1 | 1.06 | 10 µs | 898 (60 %) | 0 |
| 5 | Duffing oscillator (forced, chaotic) | 8 | 15 | 1,043 | 7.0 | 1.38 | 10 µs | 1,202 (80 %) | 0 |
| 6 | Lorenz attractor | 8 | 17 | 1,003 | 6.7 | 1.34 | 10 µs | 1,156 (77 %) | 0 |
| 7 | Rössler attractor | 6 | 14 | 840 | 5.6 | 1.11 | 10 µs | 981 (65 %) | 0 |
| 8 | Predator and prey (Lotka-Volterra) | 5 | 10 | 653 | 4.4 | 0.84 | 10 µs | 781 (52 %) | 0 |
| 9 | Bouncing ball (comparator) | 5 | 10 | 649 | 4.3 | 0.89 | 10 µs | 791 (53 %) | 0 |
| 10 | Heat conduction in a rod | 8 | 15 | 1,056 | 7.0 | 1.39 | 10 µs | 1,217 (81 %) | 0 |
| 11 | Low-pass filter (signal generator) | 3 | 3 | 435 | 2.9 | 0.56 | 5 µs | 538 (72 %) | 0 |
| 12 | Switch, lag and LED (the board's own) | 3 | 5 | 418 | 2.8 | 0.55 | 5 µs | 535 (71 %) | 0 |
| 13 | parameter sweep (damping of a step response) | 4 | 6 | 528 | 3.5 | 0.74 | 5 µs | 642 (86 %) | 0 |
| 14 | shooting method (pendulum to 135°) | 5 | 6 | 625 | 4.2 | 0.82 | 10 µs | 756 (50 %) | 0 |
| 15 | controlled plant (PI controller in Forth or Python) | 2 | 4 | 391 | 2.6 | 0.45 | 5 µs | 494 (66 %) | 0 |
| 16 | line in through a 1 kHz filter (Pmod I2S2) | 4 | 6 | 498 | 3.3 | 0.65 | 5 µs | 619 (83 %) | 0 |
| 17 | MAX1000: tilt the board | 7 | 16 | 883 | 5.9 | 1.24 | 10 µs | 1,053 (70 %) | 0 |
| 18 | Random patch, gentle | 34 | 80 | 4,030 | 26.9 | 5.82 | 50 µs | 4,445 (59 %) | 0 |
| 19 | Random patch, overloads | 34 | 77 | 4,035 | 26.9 | 6.22 | 50 µs | 4,388 (59 %) | 0 |
| 20 | Random patch, whole machine | 74 | 267 | 10,002 | 66.7 | 14.32 | 100 µs | 10,629 (71 %) | 0 |

- **No late frame in 3.3 million**; a frame starts at most 12 clocks (80 ns) after it is due.
- Forth beside it costs the engine 1 … 5 % (both cores use the same RAM).
- `-O3` makes the engine 1 … 4 % faster and Forth no faster; also no late frame.

**Cost model** (least squares over the 20 relative errors, largest 2.4 %), in clocks at 150 MHz:

| Per frame | Per term | Summer | Integrator | Multiplier | Function | Comparator | Scale | Generator |
|---|---|---|---|---|---|---|---|---|
| 97 | 16.5 | 63 | 110 | 61 | 84 | 52 | 48 | 115 |

## 4. Forth

| | Instructions per second |
|---|---|
| Alone | 0.92 M (1,160,404 in 1,260 ms), about 163 clocks per instruction |
| Beside the engine, any table | 0.89 M |
| Teensy 4.1 beside its engine at 2 µs | 0.5 … 2.7 M, falling as the patch grows |

## 5. What it means

- The estimate before the benchmark (4 … 12 µs for the examples, 75 … 115 µs for the whole machine) was too
  high: 2.6 … 7.0 µs and 67 µs.
- **Proposed frames: 5, 10, 20, 50, 100 µs.** Generators then reach 20, 10, 5, 2 and 1 kHz.
- **Not in these figures:** the inputs, the capture, the stream, the comparator pins and the register machine.
  On the Teensy they took 100 … 210 clocks a frame. The largest examples leave about 280 clocks of a 10 µs
  frame, the pendulum 86 of a 5 µs frame: some examples will move up one frame. Step 2 measures it.

## 6. What the first run showed

The first build had late frames (up to 167 in 256,000) and frames up to 8 µs late. The compiler had put the
pacing loop, the sine table and `memset` in the flash, where core 1 waits for core 0's flash accesses.
**Core 1 must not touch the flash**: functions need `__no_inline_not_in_flash_func` (without "no inline" gcc moves
them back), tables an explicit RAM section. To be checked in the firmware's symbol list at every build.

## 7. Open

- **WiFi** is untested: its RAM, and whether its traffic disturbs core 1.
- **RAM:** the Teensy firmware's buffers and tables are about 740 KB, the Pico has 520 KB. The startup patch's
  buffer (256 KB) must shrink; smaller and shared buffers give an estimated 430 KB. *Too low: see section 8.*
- Three analog inputs (GP26 … GP28); the board's LED is on the wireless chip, without PWM from the processor.

## 8. Step 2: engine and USB link on the board

| Part | Where | What it is |
|---|---|---|
| Firmware 4.0 | `mcu/pico2w/fanahcom`, `build.ps1` | the register machine of the Teensy (`mcu/engine/machine.c`, unchanged), FANACOM's commands 0x01 … 0x07 on USB; wrapper level 1.0, hello profile 3 |
| Core 1 | `frames()` | the frames, paced by the cycle counter, interrupts off, all code and tables in RAM; `build.ps1` reads the symbol list and stops when one of them is in flash |
| Core 0 | `loop()` | USB, the link splitter (`hybrid/sw/src/link.c`), the registers |
| Between them | the frame lock | a frame, or one register access. Writes to the bank that does not compute, and reads of single words, need no lock |
| Messages | `src/link_config.h` | at most 8,192 bytes (the Teensy: 65,000); the IDE takes the size from the hello |
| IDE | `BoardProfile.Pico2W`, `SoftwareCost` | the cost model is per board now (the Teensy's figures are unchanged); the hello, the board's name, SIM as Pico 2 W in the machine menu |

The bare board's machine: the full one with three analog inputs, without switches, buttons, LEDs, line in/out and
Pmod converters. At level 1.0 the inputs are values the IDE sets.

Results, all on 2026-12-24:

| Check | Result |
|---|---|
| BoardCheck `vectors` | 19 files, 44,650 frames, 95 captures: **all pass**, 27 s |
| BoardCheck `live` | 14 examples in real time, captures and states equal the model's, **no late frame**; 3 need parts the board does not have (a switch, line in/out, RGB LEDs) |
| BoardCheck `machine` | **all pass**: REP sweeps equal the model's run, three potentiometer settings, manual OP, the 10 µs frame |
| PC reading and writing without a pause | no late frame: the smallest example at 700 clocks, the whole machine at 11,000; 116 registers in 1.1 ms (longest 2.0 ms) |
| Overload | the whole machine at 200 clocks: every frame late, the link answering as fast as before |
| PC | 54 + 127 unit tests (2 new), the link's 18 checks, the engine's and register machine's vectors; the Teensy's firmware compiles with the changed `link.h` (not run on a Teensy) |

**All 14 examples run at 10 µs.** Beyond the engine's own work the longest frame, the first of a run, takes up to
343 clocks for the capture and for clearing lamps and peaks. The profile counts 400 clocks and leaves 3 %. 5 µs stays
for very small patches (about 330 clocks of engine work: an integrator and a summer).

What the step changed on the way:

- **Late frames at 5 µs.** With 250 clocks of overhead the IDE gave three examples 5 µs, and the first frame of
  each run was late. The cost model was corrected, not the check.
- **Long answers were lost.** The IDE does not raise DTR; then the package's `Serial.write` gives up when its
  buffer is full, and TinyUSB overwrites what still waits in it. The firmware writes only what is free.

**RAM, corrected.** The firmware uses 226 KB, about 60 KB of it the package's network stack (linked in on this board
even without WiFi). With the Forth core (146 KB) and the buffers planned in section 7 (about 145 KB) that makes some
517 KB of 524 KB, without heap and stack: too much. To decide before step 4: run the startup patch and the saved
source straight from the flash without a 64 KB buffer, a capture of 4 × 2,048 samples (saves 32 KB), a smaller stream.
