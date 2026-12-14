# FANAHCOM — the FPGA hybrid computer

**Design, 2026-12-14. Approved by the user with the start of stage 1 (D1, D3, D4 as proposed); the audio output (3.4) added at the user's request.**

Dr. Andreas Eppinger

## 1. What FANAHCOM is

FANAHCOM (the H stands for *hybrid*) puts a digital computer beside the
analog computer FANACOM, on one Digilent Arty Z7-20, the way the classic
hybrid installations paired an analog machine with a digital one: the digital
side sets the analog machine up, starts and stops its runs, reads its results
and decides what to do next.

It combines two existing projects:

| Part | Comes from | Version taken |
|---|---|---|
| The analog machine: the engine (16 integrators, 32 summers, …, 1 µs frame at 200 MHz), the outside world, the board support, the IDE | FANACOM | 1.3.1 (the Arty Z7-20 part; the MAX1000 entry board stays in FANACOM) |
| The digital computer: two independent 32-bit Forth cores HF32 with FPU and divider, mailboxes, locks, shared RAM, the peripherals (PWM, UART, SPI, I2C, DDS, tone, pattern generator), the Forth app | ZYNQ-DualCore-FORTH32 | 4.2.1 |

Both projects stay as they are and keep their own releases. FANAHCOM is a new
project with its own repository.

**What the digital side does with the analog machine** (the goal):

- writes values into the patch: potentiometer coefficients and *digital
  inputs* (new patch elements D0 … D7, section 3.2), which take effect in
  the next frame;
- runs it: IC, OP, HOLD, REP and single runs with their times;
- reads it: any element's value, the integrator states, peaks, overload
  flags, comparator outputs, run and frame counters;
- so that a program can sweep a parameter, solve a boundary-value problem by
  shooting (run, compare the end value, correct the initial condition, run
  again), optimise, log, or control an analog plant model digitally.

## 2. Starting point

Both designs use the same board, the ARM's bare-metal firmware as the host
link, and the programmable logic for the real work:

| | FANACOM 1.3.1 | ZYNQ-DualCore-FORTH32 4.2.1 |
|---|---|---|
| Logic (measured) | about 8,200 LUTs, 58 block RAMs, 20 DSP48 | about 13,400 LUTs, 74 block RAMs, 21 DSP48 |
| Clocks | engine 200 MHz, AXI 100 MHz | cores 50 MHz, pattern generator 200 MHz |
| Registers for the ARM | 0x43C00000, M_AXI_GP0 | 0x43C00000, M_AXI_GP0 |
| Host link | USB serial, 4,000,000 baud, binary frames (0xA5 …) | USB serial, 115,200 baud, text lines (protocol 3) |
| QSPI flash | boot image; startup patch from 0xF00000 (up to 1 MB) | boot image; saved source at 0xFD0000 (core 1) and 0xFE0000 (core 0) |
| Board parts | shield IO0 … IO7, XADC A0 … A8, SW0/SW1, BTN0 … BTN3, LD0 … LD3 (lamps), LD4/LD5 | shield pins with an owner table, XADC words, LD0 … LD3 (LED words), pins 42 … 47 |

The Zynq-7020 has 53,200 LUTs, 140 block RAMs and 220 DSP48 slices. Together:
about 21,600 LUTs (41 %), 41 DSP48 (19 %) and **132 block RAMs (94 %)**.

## 3. Architecture

```
PC: IDE ──┐                 ┌── Forth app
          │  USB serial     │
          └──── ARM core 0: one firmware, both protocols ────┐
                      │ AXI (0x43C00000 FANACOM, 0x43D00000 Forth)
   ┌──────────────────┴──────────────────────────────────────┐
   │ FANACOM engine (200 MHz)  ◄── hybrid link ──►  HF32 core 0, core 1 (50 MHz) │
   │ outside world, board support                    peripherals, pin owners      │
   └─────────────────────────────────────────────────────────┘
```

### 3.1 The hybrid link

The Forth cores reach the analog machine through a register block on their
I/O bus (in the free range above the peripherals). Behind it, a second host
port into the FANACOM wrapper, next to the ARM's: the same write path the
board's keys and analog inputs use already (a slot write, taken between
frames), and the same read path the ARM uses for values, states and flags.
The block crosses from 50 MHz to 200 MHz with a handshake; a write takes
effect in the next 1 µs frame, a read returns within one frame.

FANACOM's own model does not change: the engine still computes the same table,
bit-exact with SIM. The digital side only writes slots that the patch gave it
and reads what the ARM can read.

The registers (HYBRID builds only, both cores share them; the locks decide who uses the link):

| Address   | Store                                | Fetch                      |
|-----------|--------------------------------------|----------------------------|
| `$1002C0` | engine address [15:0]                | the address                |
| `$1002C4` | data, low word                       | the low word               |
| `$1002C8` | data, high word: starts the write    | the high word              |
| `$1002CC` | starts a read of the address         | bit 0: busy                |
| `$1002D0` | —                                    | the read's answer, low     |
| `$1002D4` | —                                    | the read's answer, high    |

Engine addresses are FANACOM's (`HardwareImage`): a value slot at `0x00nn`, the mode at `0x0100`,
frames at `0x0105`, states at `0x031n`; `0xF0xx` reaches the outside world's registers, and a read
of `0xF031` takes the stream's oldest sample, all four channels at once. A start while busy is
ignored, so a program waits for 0 at `$1002CC` first. On the analog side the ARM's transfers go
first; during a reset every request is answered without effect, so a program never waits for ever.

### 3.2 Digital inputs and the name table

- **Digital inputs D0 … D7:** new patch elements, sources like the analog
  inputs, whose value the Forth cores write (Q2.30, ±1.25 MU). In SIM the IDE
  sets them by hand, as it does an analog input's.
- **Potentiometers** stay the IDE's; a Forth program may turn one that the
  patch marks as *digital* (a check box in the parameter dialog), so the IDE
  and Forth never fight over the same coefficient. The engine's two banks
  keep a turn glitch-free.
- **The name table:** when the IDE loads a patch, the board learns which
  slot, coefficient and gain belong to each name (D0, P3, I1, C2). Forth
  then works with names, never with the compiled table:
  `0.25e D0 d!`  `P3 0.4e pot!`  `I1 @state`  `run-single`  `C1 @cmp`.

### 3.3 Words (first set)

| Word | Does |
|---|---|
| `ic` `op` `hold` | the mode, as the front panel's keys |
| `rep` `single` ( f-ic f-op -- ) | a repetitive or single run with IC and OP times in seconds |
| `done?` ( -- flag ) | the single run has ended (HOLD) |
| `d!` ( f n -- ) | digital input Dn in MU |
| `pot!` ( f n -- ) | potentiometer Pn (a digital one) to f |
| `@value` `@state` `@peak` ( n -- f ) | an element's value, an integrator's state, a peak, by name |
| `@cmp` ( n -- flag ) | comparator Cn's decision |
| `overload?` ( -- flag ) | any overload in the last run |
| `frames` ( -- d ) | the frame counter |

Either core can use them; the board's existing locks decide who drives the
machine when both want to.

### 3.4 The audio output

The Arty Z7-20 has one mono audio output: AUD_PWM into a 4th-order low-pass
filter (about 17 kHz) and the amplifier on the 3.5 mm jack, switched on by
AUD_SD. There is no audio input. Both sides can use it:

- **The analog machine:** a new patch element *audio output* (AUD) with one
  input, like an LED: its value, ±1 MU for the full swing, is played on the
  jack, a new sample in every frame (up to 1 MHz, far above the filter). The
  wrapper keeps the last value written into the element's slot, as it does for
  the LEDs, and turns it into a first-order sigma-delta bit stream at 25 MHz.
  An oscillator patch can be heard, a filter patch can be listened to, the
  machine can make sound.
- **The Forth cores:** the tone generator and its words (`tone`, `wave`,
  `volume`, `beep`) as in ZYNQ-DualCore-FORTH32.

The jack belongs to the patch while it has an audio output element, otherwise
to the Forth tone generator.

Register (engine address, read and written like the LED maps):

| Address | Write | Read |
|---|---|---|
| 0xF058 | [7:0] the value slot it plays, [8] on | [8:0] as written, [31:16] the code (0..65535 for −1..+1 MU) |

### 3.5 The serial port and the firmware (stage 3)

One program on ARM core 0 (`hybrid/sw`) does what both firmwares did: it carries FANACOM's
messages to the engine, keeps the stream and the startup patch, loads and runs the two Forth
cores, keeps their terminals and saved sources. One USB serial port, 4,000,000 baud 8N1.

**PC to board.** A byte 0xA5 starts a FANACOM message (format and commands as FANACOM's
firmware 1.1) when three things hold: the Forth side is between two requests (no SOH line or
store payload under way), the byte before it was below 0x80, ended a message or a request, or
came more than 50 ms earlier, and the next byte is one of FANACOM's commands (0x01 … 0x0A).
Otherwise both bytes are Forth terminal input. Text in UTF-8 never has 0xA5 after a byte below
0x80, so a Forth source passes through whole. Everything else is the Forth terminal with its
SOH requests, as in ZYNQ-DualCore-FORTH32 (protocol 3, both cores, `mux`). Received bytes go
into a 64 KB ring under the UART's interrupt, so nothing is lost while the program is busy.

**Board to PC.** FANACOM's answers go out whole, between two pieces of Forth output, never
inside a doubled byte or a core marker. Forth's own 0xA5 bytes go out doubled, as its SOH bytes
already do. A client reads: 0xA5 0xA5 is one Forth byte 0xA5, 0xA5 and a byte 0x81 … 0x8B is an
answer (0x8B: FANAHCOM's name table, stage 4), anything else is Forth output. FANACOM's IDE 1.3.1
skips everything up to a 0xA5, so it works unchanged as long as Forth prints no 0xA5; FANAHCOM's IDE
splits the port (HybridStream, stage 4).

**One program at a time.** A serial port on the PC belongs to one program. In FANAHCOM that is
the IDE (D6): it owns the port and carries the Forth and Python windows' traffic, so they never
compete for it. A stand-alone Forth app or Python program can still open the port when the IDE
is closed.

**Versions.** The firmware is 2.0, continuing FANACOM's ARM program (1.1): FANACOM's hello
reports 2.0, Forth's `version` request `firmware fanahcom 2.0`, protocol 3, two cores. The
ZYNQ-DualCore-FORTH32 firmware's second binary protocol is left out: its messages start with
0xA_, which is now FANACOM's.

**Flash** (QSPI, 16 MB): BOOT.bin from 0, the Forth sources at 0xE00000 (core 0) and 0xE10000
(core 1), the startup patch at 0xF00000 (1 MB). At power-up the startup patch runs first, then
both cores start, each with its saved source (autostart; BTN3 held skips it).

### 3.6 Names, digital inputs and potentiometers in detail (stage 4)

**Digital inputs.** A new element kind on the panel, *Digital input*, D0 … D7 (Arty Z7 only), a
square symbol beside the analog input's round one, in the rack the modules *Digital input* and
*4 digital inputs* (plate FORTH INPUTS; the fixed row has no room left). The compiler makes each one an engine input (a value slot), as it
does an analog input, a switch or a button. In SIM, and on a board without Forth, the IDE sets it by
hand. On FANAHCOM the IDE writes its panel setting when it loads a patch; after that only Forth
writes it.

**Digital potentiometers.** The parameter dialog's check box *digital (set by Forth)*, saved with
the patch. A digital potentiometer is always compiled as an element of its own (as a probed one),
never folded into another coefficient, and so is a potentiometer that feeds one directly; its
setting then sits in exactly one term word, as setting × 1: a Forth `pot!`
rewrites that one 64-bit word, which the engine takes between two frames. The IDE leaves the word
alone after loading. Loading a patch, or a change of its structure, sets digital inputs and digital
potentiometers to the panel's values again; Forth sets them anew.

**The name table.** The IDE builds it with every load (and every bank switch) and sends it with
command 0x0B, op 0; the ARM writes it into the RAM of every running core (the kernel's buffer
`names`, 8 KB, address `FORTH_NAMES_ADDR` from the kernel build) while that core is paused, so a
program never sees half a table, and keeps it for a core that starts later. Storing the startup
patch also stores its table, built for bank 0 (op 1: flash 0xE20000, header "FNAM", length, CRC-32);
clearing the startup patch clears it (op 2 alone too). At power-up a core gets the stored table, when
a startup patch is stored, after its kernel image and before its saved source runs. Format, 32-bit
cells, little-endian: a header (magic "NAMS", entries, frame time as a float, a load count) and per
element eight cells: its name packed into a cell (up to four characters, the first in the low byte),
its kind (the engine's ElementKind, + 0x100 for a digital potentiometer), its slot (−1: none), its
unit (an integrator's or generator's; a comparator's pin, through which its decision is read; −1:
none), for a digital potentiometer the engine address of its term word and the word's two halves
without the coefficient, and a spare cell. 255 elements fit.

**Names in Forth.** A word that is not in the dictionary and looks like an element's name (one to
three capital letters, then digits, four characters at most: `D0`, `P3`, `I12`, `BTN1`) is that
name: it is packed into a cell, as a literal in a definition. The words look it up in the table when
they run, so a program keeps working when the IDE loads another patch with the same names, and
fails with the name and `?` when a name is not in the patch. Names come before numbers: in `hex`, a
number that looks like a name needs its `$`.

**The machine's lock.** Both cores share the one link; every word takes lock 7 around its
link transfers (`engine!` `engine@`). Programs keep locks 0 … 6.

**Words as built** (the Forth manual, section 5.26): `ic op hold`, `rep single` ( F: ic op ), `done?`,
`frames` ( -- d ), `frame-time`, `overload?` (since the run started), `d!` and `pot!` ( x -- ) ( F: r -- ),
`@value @state @peak` ( x -- ) ( F: -- r ), `@cmp` ( x -- f ), `.names`, and `engine!` ( lo hi a -- )
`engine@` ( a -- lo hi ) for any engine register. `done?`: `single` notes the frame count at which the
run ends (now + IC + OP frames); done when the counter has passed it and the mode is HOLD.

**The Forth window** (D6): the IDE's Machine menu opens the dual-core Forth app's window inside the
IDE's process, on the IDE's port. On a FANAHCOM board (hello: wrapper 3.3, firmware 2.0) the IDE reads
the port through a splitter (HybridStream): answers to the link, A5 A5 back to one 0xA5, everything else
to the Forth window; both sides' writes go out whole. The window keeps its own skin and styles, out of
the IDE's windows, and its own preferences.

**Coefficients.** `pot!` writes round(f × 2^20) into the term's 25 bits (FANACOM's coefficient
format, halves rounded up), f clamped to 0 … 1; FANACOM's compiler gives the same for the same
setting, so the engine stays bit-exact with SIM.

## 4. Conflicts and how they are resolved

| Conflict | Resolution (proposed) |
|---|---|
| Block RAM 94 % | The Forth cores' RAM stays 128 KB each; FANACOM's capture stays 4,096. If routing or timing suffers, the capture goes to 2,048 samples (8 blocks less). |
| Timing | Both meet 200 MHz with little margin (+0.12 and +0.20 ns). Separate clock regions (pblocks) for the engine and the cores; the hybrid link registered on both sides. |
| One AXI address | FANACOM stays at 0x43C00000 (1 MB); the Forth block moves to 0x43D00000 (4 KB). |
| Flash map | Forth's saved sources move below the startup patch: 0xE00000 (core 0) and 0xE10000 (core 1); the startup patch keeps 0xF00000. |
| One USB serial port | The ARM serves both protocols on one port at 4 Mbaud: a byte 0xA5 starts a FANACOM frame, anything else is Forth text; Forth's own 0xA5 goes out doubled (3.5). The Forth app learns 4 Mbaud. (Alternative: Forth on a second serial port, a Pmod USB-UART.) |
| XADC | One XADC for both, run by the analog side at 200 MHz: its nine inputs (no averaging, as in FANACOM) plus the temperature and the six supplies (averaged over 16, as in the Forth design). Between two results it copies all 32 status registers, as Forth's scanner does, and hands them to the Forth side over a handshake. The inputs slow from 87 to about 50 kS/s each. |
| LD0 … LD3, LD4/LD5, IO0 … IO7 | An owner register (engine address 0xF060, below) says which side drives them; after reset the analog machine does, as in FANACOM. A pin the analog machine drives counts as taken in the Forth pin-owner table (a claim is refused); Forth can still read it. |
| Audio jack | The patch while it has an audio output element (3.4), otherwise the Forth tone generator. |
| Switches, buttons | Inputs: both sides read them. |

Owner register 0xF060 (write and read; 0 after reset): bits 3..0 give LD3 … LD0
to the Forth cores, 7..4 IO3 … IO0 (the DACs A … D), 11..8 IO7 … IO4 (the
comparator pins), bit 12 LD4 and LD5. The IDE will give away what a patch does
not use (stage 4).

## 5. A Python interface

Yes, the ARM can give FANAHCOM a Python interface. There are three ways, from
small to large:

| | A. Python on the PC | B. MicroPython on ARM core 1 | C. Linux and Python 3 on the ARM |
|---|---|---|---|
| What | A Python package (`fanahcom`) that speaks the board's serial protocol: patch, run, read, the same names as the Forth words | MicroPython bare metal on the ARM's second core (core 0 keeps the firmware), a REPL on a second serial port or over the multiplexed one | Embedded Linux (PetaLinux or Buildroot) on both ARM cores, CPython with numpy, SSH and Jupyter over the Arty's Ethernet; the firmware's servers become Linux programs |
| Python | full CPython on the PC, numpy, matplotlib, Jupyter | MicroPython only (no numpy) | full CPython on the board |
| Without a PC | no | yes | yes |
| Board changes | none | a second program on core 1, shared memory with core 0 | everything on the ARM: boot from microSD, drivers for the FPGA registers (UIO), the stream and the startup patch moved into Linux |
| Effort | small | medium to large (no MicroPython port for the Zynq-7000 is ready to use; its board layer has to be written) | large (a Linux build host, a working microSD card: the 256 MB card earlier failed at boot) |
| Gains | — | — | Ethernet: separate TCP ports for the IDE, the Forth app and Python, no serial bottleneck |

Real time is not a question of the language: the engine runs its frames in the
logic, so Python, like Forth, steers runs and reads results and never times a
frame. What Forth has over Python is that it runs *inside* the logic at 50 MHz
with nothing in between; Python always goes through the ARM.

**Decided (D2): A first, C later.** A is part of the first release: it is
small, gives the full Python ecosystem at once, and fixes the API (names,
words, runs). C follows as a later stage, with the same API running on the
board, for Python without a PC. B is not pursued.

The API is therefore written once for both: on the PC it travels over the
serial link, on the board (C) it will call the same register interface
directly. Its first set mirrors the Forth words of 3.3:

```python
from fanahcom import Board
b = Board.connect()                 # the board's serial port, found by its hello
b.load("oscillator.acpatch")        # a patch from the IDE, with its name table
b.d["D0"] = 0.25                    # a digital input, in MU
b.pot["P3"] = 0.4                   # a digital potentiometer
r = b.single(ic=0.01, op=1.0)       # a single run; returns when it is in HOLD
x = r.capture["A"]                  # the scope channels as numpy arrays
print(b.state["I1"], b.cmp["C1"], b.overload)
```

### 5.1 As built (stage 5)

The package does not speak the serial protocol itself: **the IDE's code does**, and the package
talks to it. A Python copy of the patch compiler, the board's write rules and the capture would
duplicate FANACOM's C# and drift from it; this way a script loads the same `.acpatch` files, and on
the board it gets the same writes as the panel (two banks, FANAHCOM's Forth-owned elements).

- **The local connection** (`analog/ide/AnalogComputer.Panel/Scripting.cs`): TCP on 127.0.0.1, a
  random port and a 128-bit token, one JSON object per line. A client says
  `{"op":"hello","token":…}` first; then requests with an `id`, answered by `{"id","ok","result"}`
  or `{"id","ok":false,"error"}`. Requests: `info`, `load` (path), `set`/`get` (name, value),
  `mode` (ic, op, hold), `run` (kind single or rep, `ic_time`, `op_time`, wait), `wait`, `read`
  (names), `capture`, `scope` (channels, window). A change waits until the machine's picture shows
  it (two snapshots newer than the one before); a single run is over when its frames have passed
  and the machine holds, then its sweep follows.
- **Two hosts** of that service: the IDE (everything on its window's thread; the panel shows what a
  script sets; a patch with unsaved changes by the user is not replaced) publishes its port and
  token in `FANAHCOM\script-server.json` under the user's local application data, deleted when it
  closes; the **windowless host**, `FANAHCOM.exe --serve [--board PORT] --info FILE`, the SIM or the
  board without a window for one script, ending with its last client. That is how the package
  "opens the serial port itself when no IDE runs" (D6).
- On FANAHCOM a script's digital input or digital potentiometer is written as Forth's `d!` and
  `pot!` write it (`Board.SetDigital`: the slot, or the term word with the compiler's coefficient),
  since the panel leaves them to Forth after the load (3.6).
- **The package** (`python/fanahcom`, version 0.5.0, numpy; pyserial only to find the Arty by its
  USB id 0403:6010): `Board.connect()` takes the IDE that started the script (environment
  `FANAHCOM_SERVER` and `FANAHCOM_TOKEN`), else the running IDE, else the windowless host on the
  board; `sim=True` a SIM of its own, `port=` the board on that port. The calls follow the sketch
  above; `r.capture` is the scope's sweep (channels by element name, `t`).
- **The Python window** (`PythonWindow.cs`, *Machine → Python window*, Arty Z7 profile): editor,
  Run/Stop, output; the interpreter is `python.exe` on the PATH or the one chosen (kept in
  `python-preferences.txt` beside the Forth preferences); the package is copied beside the IDE
  (`python\fanahcom`) and comes first on the script's `PYTHONPATH`.

## 6. Decisions

| # | Question | State |
|---|---|---|
| D0 | Name and place | **decided by the user 2026-12-14:** a new project FANAHCOM, combining FANACOM and ZYNQ-DualCore-FORTH32 |
| D1 | How the sources come in | **taken as proposed 2026-12-14:** copies of both at their releases (FANACOM v1.3.1, ZYNQ-DualCore-FORTH32 v4.2.1, by `git archive`), fresh history, so FANAHCOM can change both without touching the originals |
| D2 | Python | **decided by the user 2026-12-14: A first, C later** (section 5): the PC package `fanahcom` in the first release; Linux and Python 3 on the board as a later stage, with the same API |
| D3 | Host link | **taken as proposed 2026-12-14:** one serial port at 4 Mbaud, both protocols multiplexed (section 4) |
| D4 | Digital inputs and potentiometers | **taken as proposed 2026-12-14:** D0 … D7, plus potentiometers marked digital (3.2) |
| D5 | Repository | **decided by the user 2026-12-14:** public GitHub repository andiepp/FANAHCOM, MIT licence for all of it, release 1.0 (firmware 2.0), the IDE renamed to FANAHCOM (`FANAHCOM.exe`, version 1.0) |
| D6 | Forth and Python on the PC | **decided by the user 2026-12-14:** the FORTH32 environment (editor, terminals of both cores, words, stacks, help) and a Python scripting environment open as separate windows from the FANAHCOM IDE, for the Arty Z7 only (not the MAX1000 board). The IDE owns the serial port and serves both windows. The Python window runs its scripts in an external CPython installation (decided 2026-12-14) with the package `fanahcom`, which talks to the IDE over a local connection on the PC, or opens the serial port itself when no IDE runs; numpy, matplotlib and Jupyter as usual |

## 7. Stages

1. **Combined logic:** both designs in one Vivado project, the new address
   map, pblocks, timing at 200 MHz; the existing testbenches of both (the
   engine's bit-exact vectors, the cores' RTL = ISS) unchanged and passing.
   *Done 2026-12-14* (`hybrid/build_hw.tcl`): 21,393 LUTs, 16,434 flip-flops, 132 block RAMs (94 %),
   41 DSP48; setup slack +0.028 ns at 200 MHz, +2.56 ns at 50 MHz, +3.62 ns at 100 MHz, hold +0.036 ns,
   without pblocks. The first build missed by 0.043 ns on the engine's capture read: synthesis
   sign-extended it through the flip-flops' reset pins; `extract_reset = "no"` on `rd_data`
   (`ac_engine.sv`) puts it on the D inputs, same function. Other implementation strategies and extra
   physical optimisation had not helped (`hybrid/try_strategies.tcl`, `hybrid/close_timing.tcl`).
   Checks on the merged sources: the engine's vectors and the AXI wrapper (FANACOM's testbench, plus
   the audio output and the owner register) all pass; the Forth regression RTL = ISS except
   `manual_examples`, which differs identically in ZYNQ-DualCore-FORTH32 4.2.1 itself (the RTL's
   `arshift`), so not from this merge; the two-core and peripheral testbenches pass;
   `hybrid/sim/run_forth_hybrid.ps1` runs the Forth testbench with HYBRID = 1: `shield.txt`
   RTL = ISS through the shared XADC, and `hybrid_pins.txt` shows the analog machine's levels on
   IO0 … IO3 and its pins refused to `claim`, `output` and `high`. Not on the board yet (stage 3
   brings the firmware).
2. **Hybrid link** in RTL, its testbench: a Forth program writes D0 and reads
   an integrator, against the FANACOM model.
   *Done 2026-12-14*: the registers above (`forth/rtl/forth_system.v`, `lk_*`) and a second host
   port in `analog/fpga/rtl/fanacom_top.v` (version 3.3), wired in `hybrid/build_hw.tcl`.
   `hybrid/sim/run_link_test.ps1`: `hybrid/tools/LinkVectors` builds the patch D0 → I1 → I2 with
   FANACOM's compiler and writes a Forth program that loads it through the link only, sets D0 = 0.25,
   runs 2 IC and 100 OP frames, reads both states, both values and the frame count, sets D0 = −0.5
   between two frames, runs 50 more and reads again, then writes and reads the owner register; the
   Forth testbench with the real engine (`run_forth_hybrid.ps1`) prints 12 numbers, all equal to the
   model's, bit for bit (15 minutes of simulation). FANACOM's own testbenches still pass. The rebuild
   meets timing: setup slack +0.005 ns at 200 MHz, +3.29 ns at 50 MHz, +1.73 ns at 100 MHz, hold
   +0.035 ns; 21,669 LUTs, 16,787 flip-flops, 132 block RAMs, 41 DSP48. The 200 MHz margin is thin:
   stage 3 may need the pblocks of stage 1.
3. **One firmware** on the ARM: both protocols on one port, the flash map,
   the startup patch and the saved sources.
   *Done 2026-12-14* (3.5): `hybrid/sw/src` = `main.c` (the Forth firmware:
   cores, terminals, SOH requests, saved sources; its second binary protocol left out; 0xA5 doubled on output;
   received bytes in a ring under the UART's interrupt), `analog.c` (FANACOM's firmware 1.1 as a
   part, answers whole through `port_message`), `link.c` (the incoming bytes split, no board
   headers), `flash.c` (FANACOM's driver; map in `flash.h`). `hybrid/sw/test/run_tests.ps1` builds
   `link.c` on the PC (Vivado's MinGW): 16 checks pass (text, UTF-8 with 0xA5, a lone 0xA5, 100
   messages back to back, wrong CRC and length, payloads with message bytes, a message cut short,
   the largest message). `hybrid/sw/build_sw.tcl` (Vitis, release, no warnings: 108 KB code, 10 MB
   buffers), `build_boot.ps1` (BOOT.bin 4.26 MB, below 0xE00000), `program_flash.ps1`. The
   bitstream with the `arshift` fix (ZYNQ-DualCore-FORTH32 53a370b, copied into `forth/`) meets
   timing at +0.004 ns (200 MHz), hold +0.030 ns, 21,996 LUTs. Flashed 2026-12-14 (QSPI boot), on
   the board through the one port: FANACOM's hello (wrapper 3.3, firmware 2.0), Forth's `version`
   (`fanahcom 2.0`, two cores), terminal input, Forth text and an engine read in one write split
   right, Forth's `165 emit` arrives as one 0xA5; from Forth through the hybrid link: the frame
   counter, the owner register written and seen by the analog side; pin IO0 reads owner 31; a saved
   source with autostart fed at `restart`; a startup patch stored, run, cleared. Both flash areas
   are empty again. With the fix, FANAHCOM's Forth copy (HYBRID logic in) passes all three suites:
   regression 9 inputs, 0 differ (`manual_examples` all 141 lines), both cores RTL = ISS,
   peripherals 563 checks, 0 failed.
4. **IDE and Forth:** digital inputs, digital potentiometers, the name table;
   the Forth words of 3.3 in the kernel, the ISS and the help; the FORTH32
   environment as a window of the IDE (D6), on the IDE's port at 4 Mbaud,
   Arty Z7 only. **Done 2026-12-14** (as built: 3.5, 3.6). Checks: panel tests 92, engine tests 54
   (with `HybridStream`), Forth app tests 77, firmware PC tests 18, the IDE's self-test with the
   Forth window built inside it; `hybrid/sim/run_link_test.ps1 -Test names` (Forth words through
   the link on the engine RTL = FANACOM's model, 9 checks); Forth regression 9 inputs, 0 differ,
   both cores RTL = ISS, peripherals 563 checks. On the board, `hybrid/tools/HybridCheck` drives it
   through the IDE's own `Board`: the name table loaded by the IDE (`.names` D0 I1 P1 R1), D0 at
   the panel's value, `d!`, `pot!` and `single` give I1 = -0.17 as computed, the panel's turn of a
   digital potentiometer leaves Forth's value alone, unknown names and the wrong kind refused. Two
   faults found on the board and fixed: the ARM could write a core's RAM only while it was held,
   not paused (`forth_system.v`, `hf32_node.v`); `@state` gave the integral, not the output. Timing
   +0.004 ns at 200 MHz, hold +0.034 ns. Not yet tried on the board: the stored names at power-up
   and core 1's copy of the table.
5. **Python:** the package `fanahcom` (D2): load, digital inputs and
   potentiometers, runs, reads and captures as numpy arrays; the Python
   window of the IDE (D6) that runs scripts with it in an external CPython,
   the package reaching the board through the IDE's local connection (or the
   serial port without the IDE); tests against SIM's model and the board.
   **Done 2026-12-14** (as built: 5.1). Checks: panel tests 95 (3 of the script service: a run
   through the requests, refusals, the server's token), engine tests 54, the IDE's self-test,
   `FANAHCOM.exe --pythontest python/tests/ide_script.py` (the Python window runs a script through
   the IDE's own connection, the package from beside the IDE: I1 = -0.17, 2000 samples); the
   package's tests `python -m unittest discover -s python/tests`: 8 on the SIM, and with the board
   (FANAHCOM firmware 2.0 of stage 4) the same 8 on the board plus one that runs three single runs
   on board and SIM and compares them (end values within 1e-6, sweeps within 2e-3): 17 pass.
   Not tried: the IDE connected to the board with a script (the same service; the board's part is
   the windowless host's), Jupyter.
6. **On the board:** examples that use the link (a parameter sweep, a shooting
   method, a controlled plant) in Forth and in Python, the manual, a release.
   **Done 2026-12-14.** `examples/`: `sweep`, `shooting`, `plant` (patches, also in the IDE's
   Examples menu), each with a Forth program and a Python script. On the board: the sweep within
   1e-5 of 1 + exp(-pi z/sqrt(1-z^2)) (Forth and Python, as the SIM); the shooting method V(0) =
   0.3698683 (Forth), 0.369868 (Python), Runge-Kutta 0.369869; the PI controller 14.9 % overshoot
   in Forth every 10 ms, about 21 % in Python every 50 ms (16.3 % continuous). Found on the board:
   a fast script loop starved the board's poll, because each setting gave the board the whole
   panel; digital inputs and digital potentiometers now go as one word (`Board.SetDigital`).
   `python/tests/test_examples.py` runs the three Python examples on the SIM;
   `hybrid/tools/HybridCheck --forth` types a Forth program into core 0 and prints its output.
   FANAHCOM's manual `docs/Manual.md` (PDF by `tools/Build-Manual.py`), the README, MIT licence;
   the copies of FANACOM and the Forth lost what concerns only their own releases (the stand-alone
   Forth firmware, app binary, release scripts, changelog) and the passages about them.
   `tools/Make-Release.ps1` makes FANAHCOM-IDE-1.0-win-x64.zip (single-file
   `FANAHCOM.exe` with the package and the examples beside it), FANAHCOM-Board-1.0.zip (BOOT.bin
   SHA-256 D4F8AFE6…, the image flashed in stage 4) and the manual. The published IDE passes its
   self-test and the Python test; the package beside it finds the IDE by itself.
7. **Later (D2, C):** Linux and Python 3 on the ARM (microSD boot, Ethernet,
   Jupyter), the same `fanahcom` API on the board.
