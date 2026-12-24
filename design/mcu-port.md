# FANAHCOM on a microcontroller: Teensy 4.1

**Design draft, 2026-12-15. Decided by the user 2026-12-15: the microcontroller design is built
on the Teensy 4.1, with one Forth core (M0, M1, M3). The other decisions in section 10 are
proposals. Stage 1 (the benchmark) was measured 2026-12-15: design/mcu-results.md; its figures replace
the estimates of 4.2 and 5.3.**

Dr. Andreas Eppinger

## 1. Purpose

FANAHCOM runs on a Zynq: the analog machine is a fixed pipeline in the programmable logic, the two
HF32 Forth cores are logic too, and the ARM only carries the host link. This draft brings FANAHCOM
to the **PJRC Teensy 4.1** (NXP i.MX RT1062, one Cortex-M7 at 600 MHz), where all of it becomes
software: the analog engine and **one** HF32 Forth core.

What must stay the same:

- the number formats and the element order, so the IDE's SIM stays **bit-exact** with the board;
- the PC side: the IDE, its Forth and Python windows, the package `fanahcom`, the patch files;
- the host protocol (0xA5 messages, the Forth terminal, SOH requests, design 3.5), so the IDE needs
  a new board profile and no new link;
- the Forth kernel and its words (`engine!`, `@value`, `d!`, `pot!`, …), so the examples' `.fs`
  programs run unchanged.

What cannot stay the same:

- a frame of 1 µs for any patch up to the whole machine. A software engine works through the table
  one term after the other, like the MAX1000's serial engine (FANACOM design 4.12), so the frame
  depends on the patch (decision D8 of FANACOM, already in the IDE);
- the second Forth core (5.4).

## 2. The board, and why this one

| | Teensy 4.1 | Pico W (considered) | Pico 2 W (considered) |
|---|---|---|---|
| Processor | i.MX RT1062, 1× Cortex-M7, 600 MHz, dual issue | RP2040, 2× Cortex-M0+, 133 MHz | RP2350, 2× Cortex-M33, 150 MHz |
| Floating point | hardware, single and double | none (routines in the boot ROM) | hardware, single |
| 32 × 32 → 64-bit multiply | 1 clock (SMULL, SMLAL) | none (MULS keeps the low 32 bits) | yes (DSP extension) |
| RAM | 1 MB (512 KB tightly coupled, single cycle), pads for 8 or 16 MB PSRAM | 264 KB | 520 KB |
| Flash | 8 MB, microSD slot (4-bit SDIO) | 2 MB | 4 MB |
| PC link | USB High Speed, 480 Mbit/s | USB Full Speed, 12 Mbit/s | USB Full Speed, 12 Mbit/s |
| Network | 10/100 Ethernet PHY (MagJack kit) | WiFi 2.4 GHz, Bluetooth 5.2 | WiFi 2.4 GHz, Bluetooth 5.2 |
| Analog inputs | 2 × 12-bit ADC, 18 pins | 3 pins | 3 pins |
| Timed pins | eFlexPWM, quad timers, FlexIO | 8 PIO state machines, 16 PWM | 12 PIO state machines, 24 PWM |
| Audio | 2 × SAI (I2S) with MCLK | I2S through PIO | I2S through PIO |
| I/O pins | 55 | 26 | 26 |
| Debugging | no SWD access (the bootloader chip owns it) | SWD | SWD |
| Estimated typical frame (4.2) | 1 … 2 µs | 25 … 40 µs | 6 … 10 µs |

The Teensy 4.1 is the only one of the three that keeps the whole machine at a few µs, has the RAM
for the capture and the Forth core without compromise, and the analog inputs for A0 … A8. The Pico
boards were compared and are not pursued (decision M1).

## 3. What moves where

| FANAHCOM part | Arty Z7-20 | Teensy 4.1 |
|---|---|---|
| Analog engine | `ac_engine.sv`, 2 MAC lanes, 200 MHz | C engine in a timer interrupt of the highest priority |
| Forth | two HF32 cores in logic at 50 MHz | one HF32 core, simulated in C in the main loop |
| Hybrid link (`lk_*`, design 3.1) | registers between core and engine | function calls: the simulator's I/O space reaches the engine's tables |
| Firmware (`hybrid/sw`) | ARM bare metal | the same C (`link.c`, `analog.c`, the Forth part of `main.c`) on USB serial |
| Capture (4 × 4096) | block RAM | RAM |
| Stream ring (1 M samples) | DDR | 8 MB PSRAM, or a smaller ring in RAM |
| Startup patch, saved source, names | QSPI at 0xF00000, 0xE00000, 0xE20000 | files in a LittleFS on the program flash |
| Scope outputs (4 × sigma-delta) | logic at 25 MHz | PWM + RC filter |
| Analog inputs A0 … A8 | XADC, about 50 kS/s each | ADC with DMA, 9 pins |
| Line in/out (Pmod I2S2) | logic | SAI1 with MCLK |
| Linux and Python on the board (stage 7) | planned | not possible; MicroPython at most |

## 4. The software engine

### 4.1 One C model, bit-exact

`Engine.cs` (FANACOM's model, about 500 lines) is the reference: its passes (IC, HOLD, OP
semi-implicit), its rounding (`TermValue`, `Increment` with the 128-bit product, `Output`,
`Lookup`, the generators' 48-bit phase and sine interpolation) and its limits are what the RTL
does. A line-by-line C translation, `mcu/engine/engine.c`, gives the same bits on any processor,
because it uses only integer arithmetic. Only the semi-implicit pass is needed (D6 of FANACOM);
Euler and Heun stay in the C# model.

The table it reads is the one the IDE already builds (`Translator.BuildForMachine`): elements in
the model's order, each with its terms. The board receives it as the serial engine's words
(`SerialImage`: element word, term word, two banks), so the IDE's loader needs no new format; the C
engine unpacks them into arrays at a bank switch.

Checks (stage 1): the C model built on the PC with Vivado's MinGW gcc, as `hybrid/sw/test`
already does, runs the vectors of `analog/tools/RtlVectors` (the 11 examples and 3 random patches,
2,350 frames each) and must match all of them, bit for bit.

### 4.2 What a frame costs (estimate, to be measured)

The inner loop is one term: read the term word, take the slot, read the value, multiply by the
25-bit coefficient, add to a 64-bit sum. A value fits 32 bits (1.25 × 2^30 < 2^31), so on the M7 the
multiply-and-add is one SMLAL. Per element come the rounding, the limit, the overload lamp and the
peak; per integrator a 64 × 64 → 128-bit product (a few UMULL).

| | Arty | MAX1000 | Teensy 4.1 |
|---|---|---|---|
| Per term | 2 per 5 ns | 10 ns | about 3 clocks, 5 ns |
| Per element besides its terms | (pipelined) | 2 … 14 clocks | about 25 clocks, 40 ns |
| Typical example | 1 µs | 2 … 5 µs | 1 … 2 µs |
| The whole machine | 2 µs | (smaller machine) | 3 … 5 µs |

These figures were reasoned before stage 1. **Measured** (mcu-results.md, section 3): 36 clocks per
frame, 10 per term and 70 … 100 per element at 600 MHz; the examples take 0.45 … 1.4 µs, the whole
machine 14.3 µs.

What a longer frame means for the user, as on the MAX1000:

- the highest time scale falls with the frame (a stable integrator needs k0 · h small);
- the generators' limit is a tenth of the frame rate (`BoardProfile.GeneratorLimit`): 50 kHz up to
  a 2 µs frame, 20 kHz at 5 µs;
- REP sweeps of fast patches get fewer points per run.

### 4.3 Pacing and overruns

The Arty's frame is exact to the clock. The software engine must keep the frame period too, or OP
time drifts from the real time the scope and the outside world see.

A periodic timer (GPT or PIT) starts each frame in an interrupt above everything else; the
engine's code and tables sit in the tightly coupled memories (no cache, no flash wait states).
Interrupt entry is about 12 clocks (20 ns). The rest of each period goes to the Forth core, USB
and the firmware: at a 2 µs frame with 1.2 µs of engine work, they keep about 40 % of the
processor.

An engine that finishes a frame late counts an **overrun** (a new status counter in the hello's
status word). The IDE chooses frames with a margin from the cost model, so overruns should only
come from something the model misses; BoardCheck's `machine` check fails on any.

*Stage 3:* a late frame skips the period it ran into (the frames fall behind and are counted, the
loop and USB keep their time); before, the next frame followed at once, and a patch at the edge of
its frame could starve USB. The cost model's interrupt figure is 450 clocks (from 350): the whole
interrupt, with the capture and the comparator pins, measured 100 … 210 clocks beyond the engine's
own work (mcu-results.md, section 9).

*Stage 4:* the skip did not work: the interrupt stayed pending in the NVIC, so the next frame still
followed at once. The interrupt now clears that too and starts the period again (mcu-results.md,
section 10). A watchdog (4 s) resets a firmware that stops anyway and reports where it was.

### 4.4 Board profile (proposal)

A third engine kind, `EngineKind.Software`, with its own clock count (`SoftwareImage.FrameClocks`
from the stage 1 model), and the profile:

| Profile | Machine (`Capacity`) | Frames | Capture | Other |
|---|---|---|---|---|
| Teensy 4.1 | the full machine (16 integrators, 32 summers, 64 potentiometers, 8 multipliers, 4 functions, 4 comparators, 4 generators), 9 inputs, D0 … D7 | 2, 5, 10, 20 µs (after stage 1; 1 µs is out of reach) | 4 × 4096 | line in/out with a Pmod I2S2 on SAI1 |

### 4.5 Table words and register machine (stage 2)

The firmware keeps the Arty engine's register map (`HardwareImage`): values, mode, sequencer, period,
step, banks, capture, states and the read addresses are the same, so the IDE's `Board` and BoardCheck
drive the Teensy as they drive the Arty. `mcu/engine/machine.c` is that map on the C engine: a write
lands between two frames (the interrupt is off for each register write), a bank switch at the next
frame (overload lamps and peaks start afresh, values and states stay), states live in the units (I1 …
I16, G1 … G4) as on the Arty.

Only the table words are the Teensy's own (`SoftwareImage`), wide enough for the full machine:

| Address | Word |
|---|---|
| `0x1000` + bank · `0x100` + element (128) | [7:0] output slot, [10:8] kind, [14:11] unit, [24:15] first term, [34:25] terms, [44:35] split |
| `0x1800` + bank · `0x200` + term (512) | [24:0] coefficient (Q5.20), [32:25] slot |
| `0x0108` + bank | elements in the bank |
| Gains, generators, function tables | the Arty's addresses, two banks each |

The frame comes from the PIT (24 MHz) on its own vector at the highest priority; the period is counted
in the processor's clocks (600 MHz), as are `ReadLastClocks` and `ReadMaxClocks`. A frame fits when
`SoftwareImage.FrameClocks` (the cost model's work and 350 clocks for the interrupt, divided by 0.8: a
fifth of each period for the Forth core, USB and the firmware) is at most the period.

The hello says profile 2 and wrapper level 1.0 (the engine only); the level rises with the stages
(2.0 the outside world and the startup patch). Firmware line 3.0.

## 5. The Forth side

### 5.1 The HF32 simulator in C

The Forth core becomes a C version of the simulator in `forth/tools/hf32.py` (`Machine`, about
1,250 lines with the compiler; the machine itself is a few hundred). It runs the **kernel image as
the Arty's ARM loads it** (`forth_image.h`, built by `hf32.py build`), so the kernel, its words,
the saved source and the examples stay the same. A native Forth (zeptoforth, Mecrisp) would be
faster, but would need its own kernel, words and help: rejected.

Checks: the C simulator against `hf32.py` on the regression inputs (`forth/sim/*.txt`, their
`*.iss.txt` outputs), all lines equal (the two-core inputs `dual0`, `dual1`, `mail*`, `own*` left
out).

### 5.2 Floating point

The HF32 computes IEEE 754 single precision with rounding to nearest, no subnormals (flushed to
zero) and one NaN, 0x7FC00000 (Forth manual 5.15). The M7's FPU in flush-to-zero and default-NaN
mode (FPSCR FZ and DN) gives exactly this for `f+ f- f* f/ fsqrt s>f`: the simulator can use it
directly. To be confirmed in stage 1 with `float.txt`; if anything differs, the simulator uses an
integer copy of `hf32.py`'s float functions instead.

### 5.3 Speed and memory

| | HF32 on the Arty | Teensy 4.1 |
|---|---|---|
| Instructions per second | about 50 M per core, two cores | measured 5.3 M alone (estimated 15 … 30 M), 0.5 … 2.7 M beside the engine at 2 µs |
| RAM | 128 KB per core | 128 KB |

With one core, the simulator gets all the processor time the engine leaves. The examples' Forth
programs (sweep, shooting, the PI controller every 10 ms) need far less than that.

### 5.4 One core (decision M3)

The firmware has core 0 only. What that changes (*built in stage 4*):

- the `version` answer reports `cores 1`; FANAHCOM's Forth window takes that as one core (input to
  core 0, status line "one Forth core"); `restart`, `input` and `status` refuse a core other than 0;
- the kernel's two-core words keep the Arty's meaning, without a partner: `core#` reads 0; the eight
  locks and the 4 KB `shared` work as on the Arty; `send` fills the other core's mailbox (32 words,
  then it waits for room that never comes); `receive` waits for mail that never comes. Ctrl-R
  restarts the core out of either. The proposal of an error instead of a wait was dropped: it would
  change the Arty's kernel, which both boards share;
- core 1's saved source and its copy of the name table go away; the flash keeps one source;
- the hybrid link has one user, so its lock (lock 7) is never contended.

### 5.5 The core's I/O space

The kernel reaches everything at 0x100000 and above. The simulator maps:

- the hybrid link ($1002C0 … $1002D4, design 3.1) and the name table to the C engine: a write
  waits for the next frame boundary, as the engine's write queue does;
- the terminal, timer and locks to their C models;
- LEDs, PWM, the UART, SPI, I2C, tone and DDS to the Teensy's own peripherals where they exist, pin
  numbers through a board table; the rest answers "not on this board" (the owner table refuses the
  pin), as the PYNQ-Z2 does for its missing pins.

The pattern generator (200 MHz logic) has no software equivalent and is left out.

## 6. Host link and firmware

The firmware's parts move over nearly as they are:

- `link.c` (splitting the incoming bytes) and its PC tests, unchanged;
- `analog.c` (FANACOM's commands 0x01 … 0x0B), with the register writes going to the C engine
  instead of AXI;
- from `main.c`: the Forth terminal, the SOH requests, the saved source; loading the core becomes
  copying the image into the simulator's RAM.

The link is USB serial; the baud rate the IDE sets is ignored. The Teensy's High Speed USB reaches
several MB/s, far above the Arty's 4 Mbaud (400 KB/s), so the IDE's polling and stream work as they
are. The hello reports the board's profile byte (as the MAX1000 does) and its own firmware version
line (3.0).

The Ethernet port is not part of this draft; it could carry the same byte stream over TCP later.

*Stage 4:* the Forth side is `forth.cpp` beside `fanahcom_main.cpp`. The wrapper level is 2.1: the IDE
treats the Teensy as hybrid from there (the Arty's gate, wrapper 3.3 with firmware 2.0, is unchanged).

*Stage 5:* firmware 3.1, wrapper level 2.2 (`HardwareImage.TeensyBoardVersion`): the board support
and the stream (`BoardInfo.HasBoardSupport`, `CanStream` with a Teensy branch each). The `board`
request stays refused: it reports the Arty's shield, which the Teensy does not have. Cold code (the
requests, the messages, the set-up) is in flash (FLASHMEM): RAM1 gives code in 32 KB blocks, and a
fourth block would take the stack's room.

## 7. The outside world

*Built in stage 3* (mcu-results.md, section 9). The registers are the Arty wrapper's from level 2.0
(input map 0xF000, pin map 0xF010, the DAC codes 0xF020), so the IDE and BoardCheck treat the Teensy as
they treat the Arty; the hello reports wrapper level 2.0.

| Part | Teensy 4.1 |
|---|---|
| Analog inputs | A0 … A8 on pins 14, 15, 16, 17, 22, 24, 25, 40, 41; 0 … 3.3 V, 1.65 V = 0 MU, 0 V = −1 MU, 3.3 V = +1 MU, as the Arty's A0 … A8 (the 12-bit result shifted to 16 bits, the same conversion into Q2.30). A0 … A2, A5, A6 on ADC1, A3, A4, A7, A8 on ADC2 |
| Conversion | each ADC on its own timer (GPT2, every 5 µs, below the frame's priority), the inputs whose map is on in turn: 40 kS/s an input on ADC1, 50 kS/s on ADC2 with all nine on; fewer inputs, more each. The ADC clock undivided, the short sample time (the core's setting took about 10 µs a conversion); fine for a buffered source |
| Scope outputs A … D | PWM on pins 2, 3, 4, 5, 146.5 kHz, 10 bits (the Arty's 16-bit DAC code, shifted), updated every 10 µs; +1 MU gives 2.97 V, −1 MU 0.33 V after a second-order RC filter (not on the board) |
| Comparator pins C1 … C4 | pins 28, 29, 30, 31, set after each frame: high while the comparator's control was ≥ 0 |
| D0 … D7 | written by the Forth core, so they come with stage 4 |
| Startup patch | a file in the program flash (LittleFS, 512 KB beside the firmware), the Arty's command 0x0A and format (`FPAT`, CRC-32); run at power-up before the link starts. Storing a patch pauses the frames for a moment (the flash is written with interrupts off) |
| Keys and LEDs (board support) | *stage 5, the bare board (M6):* the Teensy's LED on pin 13 is the lamp LED0 at LED map 0 (0xF050), its brightness by PWM; no switches, buttons or RGB LEDs, so the profile has none |
| Line in/out | *left out in stage 5 (decided by the user 2026-12-16):* it stays the Arty's; the pins of a later Pmod I2S2 on SAI1 (7, 8, 20, 21, 23) stay free, as do SPI (11 … 13; the LED shares 13) and I2C (18, 19) |
| Stream | *stage 5:* the Arty wrapper's rule (every decimation-th OP frame, the four channels' bits 31:16) in the register machine; the frame interrupt fills a ring that command 0x08 empties: 1,048,576 samples in a PSRAM when one is fitted, else 8,192 in RAM (detected at start-up; the `version` answer's line `stream`) |

All pins are 3.3 V and not 5 V tolerant. A carrier board with the RC filters, the input dividers,
two switches, four buttons and two RGB LEDs would give the Teensy the Arty's board support
(`BoardSupport.cs`); the user chose the bare board for now (M6).

## 8. Memory and flash

| | Teensy 4.1 |
|---|---|
| Engine tables, two banks | about 16 KB |
| Capture | 64 KB |
| Forth core | 128 KB |
| Receive ring (now 64 KB) | 64 KB |
| USB, stacks | about 32 KB |
| Stream ring | 8 MB in PSRAM, or 256 KB in RAM |
| **Sum / available** | **about 300 KB of 1 MB** (+ PSRAM) |

Flash: the startup patch (up to 1 MB on the Arty, a few KB in practice), the saved source (64 KB)
and the name table as files in the 8 MB beside the program.

## 9. What stays the Arty's

- A 1 µs frame for the whole machine, exact to the clock.
- The second Forth core.
- The pattern generator at 200 MHz.
- Line in/out at 97.7 kHz.
- Stage 7: Linux, CPython, Jupyter on the board.

## 10. Decisions

| # | Question | State |
|---|---|---|
| M0 | Board | **decided by the user 2026-12-15:** Teensy 4.1 |
| M1 | Which boards | **decided by the user 2026-12-15:** the Teensy 4.1 only; the Pico W and Pico 2 W were compared (section 2) and are not pursued. *2026-12-24: the user took up the Pico 2 W again; benchmark in design/pico2w-results.md* |
| M2 | Engine | proposal, confirmed by stage 1: a C translation of `Engine.cs` (semi-implicit pass only), bit-exact; `EngineKind.Software` with the measured cost model; its own table words (`SoftwareImage`), as the serial engine's cannot hold the full machine |
| M3 | Forth | **decided by the user 2026-12-15:** one Forth core; proposal for the form: the HF32 simulator in C running the unchanged kernel image (5.1, 5.4) |
| M4 | Host link | proposal: USB serial with the multiplexed protocol of design 3.5; firmware line 3.0; Ethernet later |
| M5 | Real time | proposal, confirmed by stage 1 (no late frame in 7.6 million, ±0.1 µs): the engine in the highest timer interrupt, on its own PIT vector (stage 2); overruns counted and reported (`ReadLate`) |
| M6 | Carrier board | **decided by the user 2026-12-16:** the bare Teensy; its own LED is the only board element (LED0); line in/out left out |
| M7 | Where it lives | proposal: in this repository: `mcu/engine` (the C model), `mcu/forth` (the simulator), `mcu/teensy41` (firmware); the profile in `BoardProfile.cs` |
| M8 | Python on the board | proposal: not in this port; the PC package `fanahcom` works through the IDE as now |

## 11. Stages

Each stage is confirmed by the user before it starts.

1. **Benchmark.** *Measured 2026-12-15: design/mcu-results.md.* The C engine (`mcu/engine`), bit-exact with the vectors on the PC; the C HF32
   simulator, equal to `hf32.py` on the single-core regression inputs. On the Teensy: the cycle
   counter around frames of the 11 examples and of a whole-machine patch, the frame-to-frame
   spread, the simulator's instructions per second with and without the engine running, the float
   check. Result: `design/mcu-results.md` with the measured cost model, the profile of 4.4
   corrected, and decisions M2 and M5 confirmed or changed.
2. **Engine and link.** *Done 2026-12-15: design/mcu-results.md, section 8.* Firmware with the C engine, pacing, capture, the protocol on USB;
   `EngineKind.Software` and the profile in the IDE; BoardCheck `vectors`, `live`, `machine` on the
   board.
3. **Outside world.** *Done 2026-12-15: design/mcu-results.md, section 9.* Analog inputs, scope outputs, comparator pins, the startup patch in
   flash; BoardCheck `io`, `patch`. D0 … D7 moved to stage 4: the Forth core writes them.
4. **Forth.** *Done 2026-12-16: design/mcu-results.md, section 10.* The simulated core in the firmware, D0 … D7, the hybrid link and the name table, the terminal,
   the saved source, the two-core words (5.4); HybridCheck and the three examples (sweep, shooting,
   plant) on the board.
5. **Board support, stream**, the manual chapter, a release with the Teensy's firmware file. *Built
   2026-12-16: design/mcu-results.md, section 11.* Line in/out left out (the user's choice).

## 12. Risks

- **The cost estimate is wrong by a factor.** Stage 1 exists to find out before anything else is
  built; if the Teensy needs more than 5 µs for typical patches, its profile becomes the MAX1000's.
- **Engine and Forth share the one processor core.** A long engine frame leaves the Forth core
  little time; the shooting and PI examples (Forth every 10 ms) must still keep their timing.
- **USB interrupts delay the engine** if their priority is set wrong; the overrun counter shows it.
- **The two-core words** may wait for a partner that never answers, unless the kernel checks the
  core count (5.4).
- **No debugger on the Teensy.** Faults are found with the PC build of the same C code first, then
  by trace output on a second UART.
