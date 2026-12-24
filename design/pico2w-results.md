# FANAHCOM on the Raspberry Pi Pico 2 W: results of steps 1 to 4

**Measured 2026-12-24. Results for the user's review; sections 1 to 7 are step 1, the benchmark; section 8 is step 2, the engine and the
USB link; section 9 is step 3, the outside world and the startup patch; section 10 is step 4, the Forth core.** The Pico 2 W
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

## 9. Step 3: the outside world and the startup patch

Firmware 4.1, wrapper level 2.0. The registers are the Arty's and the Teensy's (`0xF000`, `0xF010`, `0xF020`,
command 0x0A), so the IDE needed only the pins' names and the frame cost.

| Part | Pins | How |
|---|---|---|
| Analog inputs A0 ... A2 | GP26 ... GP28, 0 ... 3.3 V = -1 ... +1, 1.65 V = 0 | the ADC converts without a pause, 125 kS/s an input, 12 bits; DMA keeps the latest results in RAM, core 1 takes them before each frame. **Never more than 3.3 V, nothing negative** |
| Scope outputs A ... D | GP2 ... GP5 (**physical pins 4 ... 7**), PWM 146.5 kHz, 10 bits | set every 10 µs by core 0; needs an RC filter, 1 kΩ and 100 nF for signals of some 100 Hz; 1.65 V = 0, 1.32 V per unit |
| Comparators C1 ... C4 | GP6 ... GP9, 0 / 3.3 V | set by core 1 after each frame |
| Startup patch | flash at 0x3D0000, 64 KB, up to 6,144 writes | runs straight from the flash, without a RAM buffer (saves the 64 KB section 8 worried about); the header is written last, so half a patch is none |

While the flash is erased or written, the frames go on (core 1 is in RAM); USB and the scope outputs pause for each
sector.

Results, all on 2026-12-24:

| Check | Result |
|---|---|
| BoardCheck `io` | **all pass**: three inputs at 124.7 kS/s, their slots, the DAC codes, GP6 following C1; nothing wired. *The inputs were wrong all the same, see section 10* |
| BoardCheck `patch`, `patch keep`, restart, `patch status` | **all pass**: the stored Lorenz patch runs by itself after a restart |
| Large and wrong patches (a script) | 6,144 writes stored in 0.55 s and read back, 194,356 frames meanwhile, none late; wrong CRC, gaps, wrong lengths refused |
| BoardCheck `live`, `machine`, `vectors` | **all pass** as in step 2 |
| BoardCheck `starts` (new) | 14 examples, twice a thousand run starts each, capture armed all the time: **no late frame**, the longest at least 85 clocks below what the IDE counts |
| Output A on an oscilloscope, the signal generator at 200 Hz on channel A | **works**: the PWM at the pin follows the signal; a filter of 1 kΩ and 100 nF gives a cleaner sine than 10 nF (calculated ripple 0.06 against 0.56 Vpp; cut-off 1.6 against 16 kHz) |

What the step found:

- **One clean run proves little.** `live` starts each example once and passed, but a run's first frame is its longest,
  and over a thousand starts Duffing had 6 late frames, Lorenz and heat conduction one each. Hence the check `starts`.
- **Waiting for the lock** cost a frame up to some 130 clocks. Core 1 now takes the lock 150 clocks before the frame is
  due.
- **`-O3` for the engine** makes the frames shorter, but at first it made run starts up to 1,000 clocks longer: the
  compiler turned the clearing loops into calls of `memset`, in the flash. `build.ps1` checked a list of names and did
  not see it. It now follows every call from core 1's loop and stops at the first one into the flash.
- **Inputs and pins cost frame time**: about 50 clocks an input, 60 for the pins. The IDE counts them; a patch
  without them pays nothing.

Open: no voltage was applied to the inputs; the outputs B ... D and the comparator pins were not measured, and output
A's levels not read off; the restart was a reset over USB, not the
power switched off and on. RAM: 230 KB used.

## 10. Step 4: the Forth core

Firmware 4.2, wrapper level 2.1: one HF32 core, simulated on core 0 beside USB, with the Arty's kernel image. The
terminal, the requests, the saved source and the name table (command 0x0B) are the Teensy's (`mcu/teensy41`,
protocol 3, `cores 1`); the board calls itself `pico-2-w`. The IDE needed one menu text.

| Part | Where | On the Pico |
|---|---|---|
| Forth side | `mcu/pico2w/fanahcom/forth.cpp` | 200 µs of Forth in every pass of core 0's loop |
| Simulator | `mcu/forth/hf32sim.c`, `hf32_run` (new) | a fast path for the common instructions, in RAM |
| Input ring | `src/hf32_config.h` | 32 KB, one ring instead of the Teensy's two (68 KB); the Forth window keeps at most 16 KB waiting |
| Saved source | flash 0x3A0000, two places of 64 KB, headers at 0x3C0000 | written page by page as it arrives, read and fed from the flash; the old source stays until the new one is complete and checked |
| Stored names | flash 0x3E0000 | read from the flash |
| Word list | | sent line by line, without a 16 KB buffer |

**RAM: 420 of 524 KB**, 105 KB free. The capture keeps its 4 x 4,096 samples.

Results, all on 2026-12-24:

| Check | Result |
|---|---|
| Simulator on the PC | all 11 single-core inputs equal `hf32.py` in output and instruction count; `hf32_lockstep` (new): 9 million random instructions, `hf32_run` and `hf32_step` in the same state |
| Speed | 200,000 empty loops 3.51 s, with the fast path **1.57 s** (2.2 times faster); 65 KB of source (comments) fed in 4.5 s |
| Terminal (a script) | arithmetic, floats, `ms@`, words, stacks, doubled 0x01 and 0xA5, Ctrl-R out of an endless loop, refusals |
| Saved source | 65,461 bytes stored in 1.2 s and read back; a wrong CRC leaves the old source; autostart on, off, skipped; erase |
| Restart (reset over USB) | startup patch, 255 names and the saved source are all back; then cleared |
| HybridCheck | **pass**: names, `d!`, `pot!`, a single run (I1 = -0.17), refusals |
| Examples | sweep within 7e-5 of theory; shooting V(0) = 0.3698683, X(0.4 s) = 0.7500007, the Arty's values; plant y = 0.5017, u = 0.4984 |
| BoardCheck `starts` | 14 examples x 1,000 starts, with Forth idle and in three endless loops (memory, floats, the engine's registers): **no late frame**, at least 88 clocks below what the IDE counts |
| BoardCheck `vectors`, `live`, `machine`, `io`, `patch` | **all pass**, the first three with Forth in an endless loop |
| PC | 54 + 128 unit tests, the IDE's self-test; the Teensy's firmware compiles with the changed simulator (not run) |

What the step found:

- **Step 3's inputs were mixed up.** The package compiles for the larger RP2350B, whose temperature sensor is ADC
  channel 8; this chip's is channel 4. The ADC left the fourth conversion out, and A0, A1 and A2 took turns in each
  other's registers. Step 3 did not see it: nothing was wired, and the open pins read alike. The firmware now names
  channel 4 itself. Proved with the chip's pull resistors, one input at a time (a test build): A1 and A2 go to 0 V or
  3.2 V with their own pull only; A0 moves with its own only, but stays between 1.2 and 1.45 V.
- **A0 has a source on the user's board:** about 4 kOhm, first at 1.30 V, later moved and then steady at 1.79 V, as a
  potentiometer behaves (to be confirmed by the user). It is not output A.

As on the Teensy: the two-core words have no partner, the kernel's banner names the Arty, and Forth's own pin, LED,
PWM and serial words reach the simulator's models, not the Pico's pins.

Open: a known voltage on an input; a power-off in place of the reset. The stream (wrapper level 2.2) is not built: in manual
OP the scope shows captured sweeps.

## 11. Step 5: WiFi

Firmware 4.3, wrapper level still 2.1. Built and tested on 2026-12-24, at last in a real network: the PC
on the router's cable, the board on its WiFi (WPA2, -49 dBm).

**First the question whether WiFi delays the frames.** A test build (not kept) ran `starts`, 14 examples x 1,000 run
starts each, with Forth in an endless loop, in four states of the radio:

| Radio | Late frames | Longest frame from its due time (Duffing, of 1,500 clocks) |
|---|---|---|
| off | 0 | 1385 |
| its own network open, idle | 0 | 1386 |
| scanning without a pause (24 scans, 7 networks) | 0 | 1389 |
| handing 1,400-byte packets to the chip without a pause (10,572) | 0 | 1376 |

The driver and TCP/IP run on core 0; core 1 computes from RAM with its interrupts off. No station was in the network,
so the load is the traffic between the processor and the wireless chip. The real network, below, gave the same result.

**The link:** the bytes of the USB port over one TCP connection, port 47200, so the messages, the Forth window and the
checks are the same.

- The radio stays off until a network is stored. Command 0x0C: 0 status, 1 set, 2 forget; 1 and 2 only over USB. The
  password lies unencrypted in the flash (0x3C2000) and is never sent back.
- **No password on the connection itself:** everyone in the network can use the board. One PC at a time; bytes on USB
  end the WiFi connection, and a PC heard from in the last 3 s keeps the board.
- The board calls itself `fanahcom-pico.local`; the IDE also shows its address over USB.
- IDE: BOARD menu, *Pico 2 W by WiFi …*. BoardCheck and HybridCheck take `wifi:<address>` as the port.

| Check | Result |
|---|---|
| Settings | a network that does not exist: "not found" after some 4 s, kept over a restart, forgotten again; wrong lengths refused |
| While it searches | core 0 pauses 42 ms every 8 s (Forth and USB; the frames go on); 0.85 s once, when the radio starts |
| BoardCheck `starts`, `vectors`, `live`, `machine`, `io`, `patch` | **all pass over USB, the board searching for a network meanwhile**; no late frame |
| Forth terminal (a script) | pass |
| The IDE's network code | `machine`, `patch` and HybridCheck pass through a stand-in: a program on the PC between TCP and the board's USB port |
| PC | 76 + 128 unit tests, 18 of the splitter, the IDE's self-test |

In the real network, on the final firmware:

| Check | Result |
|---|---|
| BoardCheck `starts` over WiFi, with 1,400-byte packets sent to the board all the time | 14 examples x 1,000 starts: **no late frame** |
| `machine`, `io`, `patch`, `live`, HybridCheck, the Forth terminal script over WiFi | **all pass** |
| `vectors` | pass over USB in 40 s; over WiFi (the build before the last change) pass in 321 s: many small round trips |
| A small read | median 2.8 ms, 99 % within 12 ms (USB 0.3 and 0.6 ms) |
| Large blocks | 712 KB/s (USB about 530 KB/s) |
| Forth, 200,000 empty loops | 1.59 s, as over USB; 65 KB of source fed in 6.4 s |
| Who has the board | a second PC is refused while the first is active and replaces one silent for 3 s; USB ends the WiFi connection at once; WiFi again after 3 s without USB traffic; settings refused over WiFi |
| Restart | the board joins again by itself within seconds |

Found on the way:

- Forth was slow over WiFi at first (2.4 s for the loops, 23.6 s for the source): asking TCP for bytes takes some 90 µs,
  and every few characters left as a packet of their own. Now the loop asks once a millisecond, and Forth's output waits
  up to 4 ms for more.
- The package's `WiFi.begin`, also without blocking, waits up to 15 s for an open network or after a wrong
  password; the watchdog would restart the board again and again. The firmware starts the radio with it and joins with the
  driver's own call, which returns at once.

Release 1.4 has the same firmware 4.3, built with `-Clean` and without this PC's folder names in it. On that file: `vectors`
(19 files), `machine`, `live`, `io`, `patch`, HybridCheck and the Python package's board tests pass over USB; `starts`
(14 x 1,000, no late frame), `machine`, `live`, `io`, `patch`, HybridCheck, the Forth terminal script, the sharing rules
and the Python tests over WiFi. The Python tests now follow the board's frame time (10 µs here, not the Arty's 1 µs).

Open: a wrong password and an open network; a router that goes away and returns; a weak signal; a PC that vanishes
without closing its connection.
