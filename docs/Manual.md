# FANAHCOM — the FPGA hybrid computer

**User manual, version 1.0**

Dr. Andreas Eppinger

## 1. What FANAHCOM is

FANAHCOM (the H stands for *hybrid*) puts a digital computer beside an analog
computer on one Digilent Arty Z7-20, the way the classic hybrid installations
paired an analog machine with a digital one: the digital side sets the analog
machine up, starts and stops its runs, reads its results and decides what to do
next.

| Part | What it is |
|---|---|
| The analog machine | FANACOM's engine in the FPGA: 16 integrators, 32 summers, potentiometers, multipliers, function generators, comparators, a 1 µs frame (1 MHz), fixed point, the same numbers to the bit as the IDE's SIM. Patched on the IDE's panel with the classic symbols. |
| The digital computer | Two 32-bit Forth cores (HF32, with floating point and a divider) in the FPGA, at 50 MHz, beside the engine: each with its own dictionary and terminal, mailboxes, locks, shared RAM and the peripherals (PWM, UART, SPI, I2C, DDS, tone, pattern generator). |
| The hybrid link | The cores' path into the engine: a Forth program writes digital inputs and potentiometers and reads values, states, peaks, comparators and the frame counter, between two frames. |
| The ARM | One firmware on ARM core 0: the USB serial link for the IDE and for both Forth terminals, the startup patch, the Forth cores' saved sources. |
| On the PC | The IDE (panel, SIM, scope), its **Forth window** (both cores' terminals, editor, dictionary, stacks, help) and its **Python window** (scripts with the package `fanahcom`). |

What a program does with the analog machine:

- sweep a parameter and collect a result per run (section 7.1);
- solve a boundary value problem by shooting: run, compare the end value,
  correct the start, run again (7.2);
- control an analog plant digitally, the controller in Forth inside the FPGA or
  in Python on the PC (7.3);
- optimise, log, or drive the machine from a notebook.

Forth runs *inside* the logic, 50 million instructions a second, next to the
engine; Python runs on the PC with numpy and matplotlib and reaches the machine
through the IDE. Both use the names on the IDE's panel: `0.25e D0 d!` in Forth,
`b.d["D0"] = 0.25` in Python.

## 2. What you need

- A **Digilent Arty Z7-20** (Zynq-7020) and its micro-USB cable (PROG/UART).
- A PC with **Windows 10 or 11** (64 bit) for the IDE; it brings its own .NET runtime.
- To write the boot image into the board's flash once: **AMD Vitis 2023.2** (free
  of charge; only its programming tool is used).
- For Python scripts: **Python 3.9 or later with numpy** (matplotlib for the
  examples' plots).
- Optional, to bring signals in and out: the analog inputs A0 … A8 and the outputs
  IO0 … IO3 on the shield header, the audio jack.

The release on GitHub has three files: the board archive (`FANAHCOM-Board-1.0.zip`),
the IDE (`FANAHCOM-IDE-1.0-win-x64.zip`, with the Python package and the examples)
and this manual.

## 3. Putting FANAHCOM onto the board

The board starts FANAHCOM from its QSPI flash. The boot image `BOOT.bin` holds the
FPGA design (the analog machine, the two Forth cores, the hybrid link) and the ARM
program. It is written once:

1. Set jumper **JP4 to JTAG**, connect the PROG/UART USB port, switch the board on.
2. In PowerShell, in the unpacked board archive, run `.\program_flash.ps1`
   (with `-Vitis <Vitis folder>\bin` if it does not find the tools). It erases,
   writes and verifies the flash in about 2 to 3 minutes.
3. Set **JP4 to QSPI** and switch the board off and on.

This replaces what the flash held before (a FANACOM or a Forth image, for
example); the flash areas of the saved Forth sources and the startup patch are
left alone.

**At power-up** the analog machine waits in IC (green LED LD0) with nothing
loaded, or loads and starts its stored startup patch; then each Forth core starts,
and runs its saved source if it has one with autostart on. A startup patch carries
its names, so a saved Forth source that runs the machine finds them.

| Flash area | What |
|---|---|
| from 0 | the boot image (about 4.3 MB) |
| 0xE00000, 0xE10000 | the saved Forth sources of core 0 and core 1 |
| 0xE20000 | the startup patch's names (for the Forth cores) |
| 0xF00000 | the startup patch |

## 4. The IDE

Unpack the IDE archive into a folder of your choice and start `FANAHCOM.exe`.
There is no installer. **Machine → Board on COM…** connects the IDE to the board;
it recognises FANAHCOM by its hello (firmware 2.0) and shows *BOARD* in the
machine display. Everything about the panel, the elements, the scope and the runs
is in the IDE's manual (F1 in the IDE); FANAHCOM adds:

- **Digital inputs** D0 … D7 (palette *Digital input (Forth)*, rack modules
  *Digital input* and *4 digital inputs*) and **digital potentiometers** (the
  parameter dialog's check box *digital: set by Forth*): values a Forth or Python
  program sets. The IDE loads them with the patch; after that they belong to the
  program, and turning them on the panel no longer changes the board.
- **Machine → Forth window**: the Forth environment of both cores inside the IDE,
  on the IDE's serial port (IDE manual, section 9.9).
- **Machine → Python window**: scripts in your Python installation, with the
  package `fanahcom` (IDE manual, section 9.10).
- **Examples → FANAHCOM: …**: the three patches of section 7.

The IDE owns the board's serial port and carries the Forth window's and the
scripts' traffic, so none of them competes for it. The port runs at 4,000,000
baud; the board sends the IDE's answers and the Forth cores' text over it
together.

## 5. Forth on the analog machine

The Forth window's *Manual* button opens the Forth manual (the language, both
cores, the peripherals); its section 5.26 has the machine's words. In short:

| Word | What it does |
|---|---|
| `.names` | the elements of the patch the IDE loaded |
| `0.25e D0 d!` | digital input D0 to 0.25 MU (−1 … +1) |
| `0.6e P1 pot!` | digital potentiometer P1 to 0.6 (0 … 1), rounded as the IDE rounds |
| `ic` `op` `hold` | the modes |
| `0.001e 0.2e single` | a single run: IC 1 ms, OP 0.2 s, then HOLD; `done?` tells when it has ended |
| `0.01e 1e rep` | repetitive runs |
| `I1 @value` `I1 @state` `S1 @peak` `C1 @cmp` | an element's value, an integrator's output at full resolution, a peak, a comparator's decision |
| `overload?` `frames` `frame-time` | any overload in the run, the frame counter, the frame time |
| `engine!` `engine@` | any register of the machine (64-bit words) |

A **name** is one to three capital letters and digits (`D0`, `P3`, `I12`): a word
that is not in the dictionary and looks like one is that name. The words look it
up in the name table the IDE sends with every patch, so a program keeps working
when the IDE loads another patch with the same names, and stops with the name and
`?` when the patch has none. Names come before numbers: in `hex`, a number such as
`A0` needs its `$`.

Both cores can run the machine; the words take lock 7 around their transfers.
While a program runs the machine, leave the IDE's run keys alone: both drive the
same machine.

## 6. Python

```python
from fanahcom import Board

b = Board.connect()                  # the running IDE: its SIM, or the board it is connected to
b.load("sweep.acpatch")              # a patch file, shown and applied in IC
b.pot["P2"] = 0.25                   # a potentiometer (a digital one, written as pot! writes it)
r = b.single(ic=0.001, op=0.2)       # a single run; returns when the machine holds
print(r.peak["S1"], r.overload)
x = r.capture["S1"]                  # the scope's channel as a numpy array, r.capture.t the time
```

A script runs in your own Python installation, not inside the IDE. The IDE serves
scripts on a local connection (127.0.0.1 only, with a token), so the panel shows
what a script sets, and the IDE compiles the patch exactly as for the panel. The
Python window starts a script with that connection in its environment; a script
from a terminal or a notebook finds the running IDE by a file in your user folder.
With no IDE running, `Board.connect()` starts the IDE's program without a window
on the board's port, for that script only; `Board.connect(sim=True)` gives a SIM
of its own.

The calls are listed in the IDE's manual (section 9.10) and in the package's
README. Settings keep the panel's limits; a refused request raises
`FanahcomError` with the reason (`X9 is not on the panel`).

## 7. Examples

Each example is a patch (in the IDE's *Examples* menu and as a file in the
`examples` folder) with a Forth program (`.fs`, typed or loaded into the Forth
window) and a Python script (`.py`, opened in the Python window) that do the same.
For Forth: load the patch in the IDE, connected to the board, then send the
program from the Forth window's editor. The results below were measured on the
board; SIM gives the same.

### 7.1 Parameter sweep: the damping of a step response

`sweep.acpatch`, `sweep.fs`, `sweep.py`. A second-order system
ẍ + 2ζω·ẋ + ω²·x = ω²·x∞ steps from rest to x∞ = 0.4 at ω = 2π·10/s. The digital
potentiometer P2 is 2ζω/100 = 0.4π·ζ; the program sets ζ from 0.05 to 0.75, runs a
single run of 0.2 s each time, and divides S1's peak by x∞: the overshoot, against
the theory 1 + exp(−πζ/√(1−ζ²)).

| ζ | x_max / x∞ (board) | theory |
|---|---|---|
| 0.05 | 1.854474 | 1.854468 |
| 0.20 | 1.526624 | 1.526621 |
| 0.40 | 1.253826 | 1.253827 |
| 0.60 | 1.094777 | 1.094780 |
| 0.75 | 1.028373 | 1.028375 |

Fifteen runs take about 4 s; the difference stays below 1e-5. The Python script
plots both curves.

### 7.2 Shooting method: a pendulum to 135°

`shooting.acpatch`, `shoot.fs`, `shoot.py`. The pendulum θ̈ = −(g/L)·sin θ,
g/L = (2π/s)², starts at θ = 0; which start velocity brings it to 135° at
t = 0.4 s? With θ = π·X, the digital input D0 is V(0) = Ẋ(0)/10. The program
halves the interval of D0 twenty times, a single run of 0.4 s per shot, and keeps
the half where S1 ends above or below X = 0.75.

| | V(0) | X(0.4 s) |
|---|---|---|
| Forth, board | 0.3698683 | 0.7500007 |
| Python, board | 0.369868 | 0.750001 |
| Runge-Kutta in Python (the same problem, numerically) | 0.369869 | 0.75 |

Above V(0) = 0.4 the pendulum goes over the top. The Python script plots every
shot.

### 7.3 Controlled plant: a PI controller

`plant.acpatch`, `control.fs`, `control.py`. The plant is two lags in series,
G(s) = 1/((s+1)(2s+1)), on the analog machine; the digital input D0 is its control
value u, I2 its output y, D1 shows the set point on the scope. The controller
u = 2·e + 1·∫e (e = w − y, |u| ≤ 1) cancels the slow lag: the closed loop is
s² + s + 1, 16 % overshoot. The program steps the set point w to 0.5 and runs 10 s
of OP.

| Controller | Steps | y after 10 s | Overshoot |
|---|---|---|---|
| Forth on the board (every 10 ms) | 1000 | 0.5017 | 14.9 % |
| Python through the IDE (about every 50 ms) | about 200 | 0.503 | about 21 % |

The Forth controller runs inside the FPGA next to the plant and comes close to
the continuous one (the limit |u| ≤ 1 at the start takes a little of the
overshoot). Python samples less often and reads values up to a few tens of
milliseconds old, which adds lag. Without a controller, the patch's D0 = 0.5 gives
the plant's open-loop step response.

## 8. Sharing the board

| Part | Who uses it |
|---|---|
| Engine registers | The IDE (through the ARM) and the Forth cores (hybrid link), between two frames; the Forth words take lock 7. |
| LEDs LD0 … LD3, LD4/LD5, shield IO0 … IO7 | The analog machine after reset (lamps, outputs, comparator pins). An owner register (engine address 0xF060) gives them to the Forth cores: bits 3..0 LD3 … LD0, 7..4 IO3 … IO0, 11..8 IO7 … IO4, 12 LD4/LD5, for example `$F 0 $F060 engine!` for LD0 … LD3. A pin the analog machine drives counts as taken in the Forth pin table; Forth can still read it. |
| XADC (A0 … A8, temperature, supplies) | One converter for both: the analog machine reads the inputs, the Forth cores get every result too (the inputs about 50 kS/s each). |
| Audio jack | The Forth cores' tone generator (`tone`, `wave`, `volume`, `beep`). The engine's audio output register (0xF058) plays a value slot instead while it is on. |
| Switches, buttons | Both read them. |
| Pmod JA, JB | The Forth cores (pattern generator, peripherals). |
| USB serial port | One port for both, 4,000,000 baud: the IDE's messages and the Forth terminals; the IDE carries the Forth and Python windows. |

## 9. Building from the sources

The repository has three parts: `analog` (the analog machine and the IDE, from
FANACOM 1.3.1), `forth` (the Forth cores and the Forth app, from
ZYNQ-DualCore-FORTH32 4.2.1) and `hybrid` (what joins them). The README lists the
steps:

- the IDE: .NET 10 SDK, `dotnet build analog/ide/AnalogComputer.Ide -c Release`;
- the Forth kernel: Python 3, `forth/tools/hf32.py`;
- the FPGA design: AMD Vivado 2023.2, `hybrid/build_hw.tcl` (about half an hour; the
  200 MHz engine meets timing with a few picoseconds to spare);
- the ARM program and the boot image: AMD Vitis 2023.2, `hybrid/sw/build_sw.tcl`
  and `hybrid/sw/build_boot.ps1`;
- the tests: the IDE's and engine's unit tests, the firmware's PC tests, the hybrid
  link and the Forth words against the engine's RTL (`hybrid/sim`), the Forth
  regression, the Python package's tests (on the SIM, and on the board with
  `FANAHCOM_TEST_PORT`).

## 10. Versions and limits

| | Version |
|---|---|
| FANAHCOM | 1.0 |
| Firmware (ARM program) | 2.0, continuing FANACOM's numbering; the hello says wrapper 3.3, firmware 2.0 |
| IDE | 1.0 |
| Python package `fanahcom` | 1.0.0 |
| Analog machine | FANACOM 1.3.1 (Arty Z7-20), with the hybrid link |
| Forth | ZYNQ-DualCore-FORTH32 4.2.1, with the machine's words |

Limits of this version:

- FANAHCOM is for the Arty Z7-20. The IDE still drives a MAX1000 entry board that
  runs FANACOM, without Forth and digital inputs.
- A script's fast loop suits digital inputs and digital potentiometers (one word
  each); any other setting gives the board the whole panel again, a few times a
  second at most.
- A Forth input line is at most about 80 characters.
- The engine's audio output has no patch element in the IDE yet.

---

FANAHCOM is an original design. Its look follows the general style of classic
analog computers; no manufacturer's names, marks or panel layouts are copied.
Arty and Zynq are trademarks of their owners.
