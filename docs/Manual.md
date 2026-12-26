# User Manual

FANAHCOM puts an analog computer and a digital one on a single board: an analog machine that
recomputes its patch up to a million times a second, patched on the PC with the classic symbols,
and beside it 32-bit Forth cores that set it up, start its runs and read its results, the way the
hybrid installations of the 1960s paired an analog computer with a digital one. It runs on four
platforms: in the FPGA of a Digilent Arty Z7-20 or a TUL PYNQ-Z2, or purely in software on a PJRC
Teensy 4.1 or a Raspberry Pi Pico 2 W (section 1.1). This manual covers all of it: the IDE and the analog machine, the Forth
cores and their window, Python scripts, and how the parts work together.

As of 2026-12-26, for FANAHCOM 1.4.4 with firmware 2.3 (Teensy 4.1: firmware 3.1; Pico 2 W:
firmware 4.3).

![The patch editor with the harmonic oscillator](images/editor.png)

## What FANAHCOM is

FANAHCOM (the H stands for *hybrid*) puts a digital computer beside an analog computer on one
board, the way the classic hybrid installations paired an analog machine with a
digital one: the digital side sets the analog machine up, starts and stops its runs, reads its
results and decides what to do next.

The table shows the parts on the two FPGA boards, the Arty Z7-20 and the PYNQ-Z2. The Teensy 4.1
has the same parts as programs, with one Forth core.

| Part | What it is |
|---|---|
| The analog machine | An engine in the FPGA: 16 integrators, 32 summers, 64 potentiometers, multipliers, function generators, comparators and signal generators, recomputed every 1 µs (1 MHz) in fixed point, with the same numbers to the bit as the IDE's SIM. Patched on the IDE's panel with the classic symbols (chapters 4 … 9). |
| The digital computer | Two 32-bit Forth cores (HF32, with floating point and a divider) in the FPGA, at 50 MHz, beside the engine: each with its own dictionary and terminal; mailboxes, locks, shared memory and the peripherals (PWM, UART, SPI, I2C, DDS, tone, pattern generator) (chapters 12 … 19). |
| The hybrid link | The cores' path into the engine: a Forth program writes digital inputs and potentiometers and reads values, states, peaks, comparators and the frame counter, between two frames (chapter 12). |
| The ARM | One firmware on ARM core 0: the USB serial link for the IDE and for both Forth terminals, the startup patch, the Forth cores' saved sources. |
| On the PC | The IDE (panel, rack, SIM, scope), its **Forth window** (both cores' terminals, editor, dictionary, stacks, help; chapter 13) and its **Python window** (scripts with the package `fanahcom`; chapter 20). |

What a program does with the analog machine:

- sweep a parameter and collect a result per run (section 21.1);
- solve a boundary value problem by shooting: run, compare the end value, correct the start,
  run again (section 21.2);
- control an analog plant digitally, the controller in Forth inside the FPGA or in Python on
  the PC (section 21.3);
- optimise, log, or drive the machine from a notebook.

Forth runs *inside* the logic, 50 million instructions a second, next to the engine; Python
runs on the PC with numpy and matplotlib and reaches the machine through the IDE. Both use the
names on the IDE's panel: `0.25e D0 d!` in Forth, `b.d["D0"] = 0.25` in Python.

Inside, the analog machine is digital: fixed-point arithmetic, deterministic to the last bit.
The same patch gives exactly the same numbers in SIM and on the board, so everything except the
analog pins can be tried on the PC alone.

### The four platforms

FANAHCOM supports four boards. You need **one** of them; the IDE, the patches and the Forth and
Python windows are the same for all four.

| | Arty Z7-20 | PYNQ-Z2 | Teensy 4.1 | Pico 2 W |
|---|---|---|---|---|
| FANAHCOM runs | in the FPGA (Zynq-7020) | in the FPGA (Zynq-7020) | purely in software (Cortex-M7, 600 MHz) | purely in software (two Cortex-M33, 150 MHz) |
| Frame | 1 µs (2 µs for very large patches) | as the Arty | 2 … 20 µs, by the patch's size | 5 … 100 µs, by the patch's size |
| Forth cores | two, 50 MHz | two, 50 MHz | one, simulated | one, simulated |
| Pmod configurations | PmodAD1 and PmodDA2, or Pmod I2S2 | PmodAD1 and PmodDA2, or Pmod I2S2 | none | none |
| Link to the PC | USB | USB | USB | USB or WiFi |
| Described in | this whole manual | this whole manual, with the differences in section 2.3 | section 11.2 | section 11.3 |

Where this manual says *the Arty*, it means the PYNQ-Z2 as well, unless section 2.3 says
otherwise.

**The two Pmod configurations.** The Arty Z7-20 and the PYNQ-Z2 work without any module, with
their own analog inputs and outputs. To add converters, header JA takes **either** a PmodAD1 **or**
a Pmod I2S2, not both:

| | Converters down to DC | Audio line in and out |
|---|---|---|
| Good for | static and slow signals, control loops, up to some 40 kHz at the output | audio; it does not pass DC |
| Header JA | **PmodAD1** in the lower row: inputs AD0, AD1 | **Pmod I2S2** on the whole header: line in LI0, LI1, line out LO0, LO1 |
| Header JB | **PmodDA2** in the lower row: outputs DA0, DA1 | free; a PmodDA2 in the lower row works here too |
| To switch it on | nothing: it is on after power-up | `ja-line` in the Forth window, after every power-up and **before** the I2S2 is plugged in |
| Described in | section 10.6 | section 10.5 |

The boot image is the same for both. The PmodAD1 and the PmodDA2 are independent: either works
without the other. Never run `ja-line` with a PmodAD1 on JA, and never switch the board on with
an I2S2 on JA.

The IDE also drives a fifth board, the Trenz Electronic **MAX1000**. It is not a platform of
FANAHCOM: it runs FANACOM, the analog machine alone, without Forth (section 11.1).

### What you need

**You do not need everything listed here**, only the items for the configuration you choose. To
try the analog machine in SIM, the PC and the IDE are enough: no board, no module, no tool.

**1. Always:** a PC with **Windows 10 or 11** (64 bit). The IDE brings its own .NET runtime.

**2. One board**, with what writes FANAHCOM into its flash, once:

| Platform | Board | To write the flash |
|---|---|---|
| Arty Z7-20 | a Digilent **Arty Z7-20** (the Arty Z7-10 has a smaller FPGA and does not work) and a micro-USB cable to its PROG/UART port (J14) | **AMD Vitis 2023.2** (free of charge; only its programming tool is used; section 2.1) |
| PYNQ-Z2 | a TUL **PYNQ-Z2** and a micro-USB cable to its PROG/UART port | **AMD Vitis 2023.2**, as above (section 2.3) |
| Teensy 4.1 | a PJRC **Teensy 4.1** and a micro-USB cable | the **Teensy Loader** (free of charge; section 11.2); no Vitis |
| Pico 2 W | a Raspberry Pi **Pico 2 W** and a micro-USB cable | nothing: the firmware is copied onto the board like onto a USB stick (section 2.6) |

**3. Modules, only if you want them**, and only for the Arty Z7-20 and the PYNQ-Z2:

| Configuration | Modules |
|---|---|
| The board's own inputs and outputs | none |
| Converters down to DC | a **Digilent PmodAD1** for inputs, a **Digilent PmodDA2** for outputs, or both |
| Audio line in and out | a **Digilent Pmod I2S2**, its jumper JP1 in *SLV* |

**4. Extras, only for what they are named for:**

| For | You need |
|---|---|
| Python scripts | **Python 3.9 or later with numpy** (matplotlib for the examples' plots) |
| Looking at the scope outputs outside the PC | an oscilloscope (with XY mode for phase portraits) and an RC low-pass filter, a resistor and a capacitor, for each output used (section 10.2; on the Teensy 4.1 two in a row, section 11.2; on the Pico 2 W with 100 nF, section 11.3.5) |

For example, control experiments on a PYNQ-Z2 with real voltages take the PC, the PYNQ-Z2 with its
cable, Vitis 2023.2, a PmodAD1 and a PmodDA2: no I2S2, no Arty, no Teensy. FANAHCOM on a Teensy
takes the PC, the Teensy with its cable and the Teensy Loader.

The release on GitHub has six files. Take the IDE (`FANAHCOM-IDE-…-win-x64.zip`, with the Python
package, the examples and this manual) and the archive for **your** board:
`FANAHCOM-Board-…zip` for the Arty Z7-20 or `FANAHCOM-Board-PYNQ-Z2-…zip` for the PYNQ-Z2, each
with the boot image and the script that writes it, or `FANAHCOM-Board-Teensy41-…zip` for the
Teensy 4.1 or `FANAHCOM-Board-Pico2W-…zip` for the Pico 2 W, each with its firmware. The sixth file is
this manual as a PDF.

### About this manual

| Chapters | What they cover |
|---|---|
| 1 … 3 | FANAHCOM, putting it on the board, the first steps |
| 4 … 11 | The analog machine: how an analog computer works, the elements, the patch editor, the front panel, scaling, the rack, the board's inputs and outputs, the MAX1000, Teensy 4.1 and Pico 2 W boards |
| 12 … 19 | The Forth cores: the analog machine's words, the Forth window, the interpreter, how the Forth system works, every word of the kernel, examples, the differences from standard Forth, changing the kernel |
| 20 | Python scripts |
| 21, 22 | The hybrid examples, and how the parts share the board |
| 23 … 27 | Files and examples, keys, troubleshooting, technical data, building from the sources |

Elements are named as on the panel (I1, P3, D0). Forth words and file names are set in
`code`. MU is the machine unit, the analog machine's ±1 (section 4.1). The board's serial port
is written **COMx**: its number differs from PC to PC, and the Windows Device Manager lists it
under *Ports*.

## Putting FANAHCOM onto the board

Sections 2.1 and 2.2 describe the Arty Z7-20, section 2.3 what differs on the PYNQ-Z2. The **Raspberry Pi
Pico 2 W** is loaded as section 2.6 says, the Teensy 4.1 as section 11.2 does. Sections 2.4 and 2.5, the IDE,
are for all four boards.

An FPGA board starts FANAHCOM from its QSPI flash. The boot image `BOOT.bin` holds the FPGA design
(the analog machine, the two Forth cores, the hybrid link) and the ARM program; it is written
into the flash once, and the IDE needs no installation.

### The boot image

1. Set jumper **JP4 to JTAG**, connect the PROG/UART USB port, switch the board on.
2. In PowerShell, in the unpacked board archive, run `.\program_flash.ps1` (with
   `-Vitis <Vitis folder>\bin` if it does not find the tools). It erases, writes and
   verifies the flash in about 2 to 3 minutes and shows the steps as they go.
3. Set **JP4 to QSPI** and switch the board off and on.

This replaces what the flash held before (a FANACOM or a Forth image, for example); the flash
areas of the saved Forth sources and of the startup patch are left alone, so what was stored
there before is still there.

### At power-up

The analog machine waits in IC with nothing loaded, or loads and starts its stored startup
patch (section 10.7). Then each Forth core gets the kernel, and runs its saved source if it has
one with autostart on (section 13.8). A startup patch carries its names, so a saved Forth source
that runs the machine finds them.

The four green LEDs are the analog machine's lamps: **LD0 IC, LD1 OP, LD2 HOLD, LD3 overload**.
After booting, LD0 lights: the machine is in IC and waits. Hold **BTN3** while switching the
board on to skip the saved Forth sources (section 15.7).

| Flash area | What |
|---|---|
| from 0 | the boot image (about 4.3 MB) |
| 0xE00000, 0xE10000 | the saved Forth sources of core 0 and core 1 |
| 0xE20000 | the startup patch's names (for the Forth cores) |
| 0xF00000 | the startup patch |

### On the TUL PYNQ-Z2

The PYNQ-Z2 carries the same Zynq-7020 as the Arty Z7-20 and shares its pins for the LEDs,
buttons, switches, the Arduino shield (IO0 … IO13, A0 … A5, the SPI header, SCL and SDA) and
the Pmod headers JA and JB. FANAHCOM has a boot image of its own for it, built with the board
option `pynq-z2` (chapter 27); everything else in this manual applies, with these differences:

| Part | On the PYNQ-Z2 |
|---|---|
| Boot jumper | **JP1** instead of JP4: JTAG for writing the flash, QSPI to start FANAHCOM. On SD it starts whatever the microSD card holds (the PYNQ Linux image, for example), so the card can stay in its slot |
| Writing the flash | `.\program_flash.ps1 -Board pynq-z2` in the unpacked `FANAHCOM-Board-PYNQ-Z2-…zip`; shut down a running Linux before switching the board off |
| Analog inputs A6 … A8 | there are no pins A6 … A11 on the shield; the three pairs reach the Raspberry Pi header (pins 24/22, 12/32, 36/38) without the shield's protection: 0 … 1 V only, or leave them unused |
| Audio output | none: the board has no PWM audio amplifier (its own audio jacks belong to an ADAU1761 codec, which FANAHCOM does not use); line in and line out work with the Pmod I2S2 on JA |
| Pins 26 … 41 | no inner shield row: pins 28 … 41 are on the Raspberry Pi header (pins 8, 11, 13, 15, 19, 21, 23, 16, 10, 18, 33, 35, 37, 40); pins 26 and 27 do not exist |
| Pmod JA | its eight pins are shared with the Raspberry Pi header, which has 2.2 kΩ pull-ups on JA3, JA4, JA9 and JA10: leave the Raspberry Pi header free while something sits on JA. The Pmod I2S2 and the PmodAD1 work there as on the Arty |

The firmware tells the IDE which board it runs on (firmware 2.2 and later): the IDE's machine
display reads **BOARD PYNQ-Z2 · COMx**, and the Forth window's board view draws the PYNQ-Z2, with
pins 28 … 41 marked as Raspberry Pi header pins. The PYNQ-Z2's flash is new to FANAHCOM: it
starts with no saved Forth sources and no startup patch.

### Installing the IDE

Unpack the IDE archive into a folder of your choice and start `FANAHCOM.exe`.
There is no installer and nothing to set up; the IDE brings its own .NET
runtime. Put a shortcut on the desktop if you like.

The folder holds `FANAHCOM.exe`, this manual (`FANAHCOM-Manual.pdf`, F1 in the IDE and in
the Forth window), the examples (`examples`, chapter 23) and the Python package
(`python\fanahcom`, chapter 20). The IDE keeps its settings beside the program: the
Python interpreter it uses, the Forth window's preferences, and the file by which scripts
find the running IDE. In a folder it may not write to (Program Files, for example) it keeps
them in your user folder instead.

### Connecting the IDE

Connect the board's USB port to the PC (PROG/UART on the FPGA boards). In the IDE, open
**Machine** and choose **Board on** the board's serial port. The IDE recognises FANAHCOM
by its hello (firmware 2.0 or later), loads the patch onto the board, and the status line at
the top left shows BOARD instead of SIM; the Machine menu now also has the **Forth window**. **Machine → SIM** switches back. Both machines always get
every change, so you can switch at any time.

On the board, the scope's REP and SINGLE runs and short sweeps come from the
engine's capture unit, sampled on the engine's own frame clock. In manual OP
with sweeps of 50 ms or more, the board **streams** the four channels
continuously, up to 40,000 samples a second, so the sweeps follow each other
without a gap. The tooltip on the status line shows the samples received and
any lost.

The IDE owns the board's serial port and carries the Forth window's and the scripts'
traffic, so none of them competes for it. The port runs at 4,000,000 baud; the board sends
the IDE's answers and the Forth cores' text over it together.

If the IDE cannot connect, check that the board has booted FANAHCOM (LD0 lit on the FPGA boards)
and that no other program uses its serial port.

### Loading the Raspberry Pi Pico 2 W

The Pico 2 W needs no programming tool, only the file `fanahcom.uf2` from the release's Pico archive
(`FANAHCOM-Board-Pico2W-…zip`) and a micro-USB cable with data lines:

1. Unplug the Pico.
2. Hold its button **BOOTSEL** down, plug the USB cable in, then let the button go: a drive named
   **RP2350** appears.
3. Copy `fanahcom.uf2` onto that drive. The board restarts and runs FANAHCOM.
4. In the IDE choose **Machine → Board on** the Pico's serial port. The status line shows the Pico 2 W.

Everything else about this board is in section 11.3: the pins (11.3.4), the filter its scope outputs need
(11.3.5), WiFi (11.3.6), and what to do if something does not work (11.3.8).

## Getting started

A first hour with FANAHCOM: a patch in SIM, the same patch on the board, a few lines of Forth
and a short Python script. Each step builds on the one before, and only the first needs no
board.

### The first run in SIM

When the IDE starts, it runs SIM with an empty patch. Choose
**Examples → Harmonic oscillator**. The patch appears on the panel, and the
scope shows two sine waves: the position x (channel A, yellow) and the velocity
(channel B, blue), repeated every 3 seconds.

Now try the following:

1. Point at the potentiometer **P1** (the circle showing 0.395) and turn the
   mouse wheel. The frequency changes while the waves run.
2. Point at a cord. The voltmeter (the nixie tubes at the top right) shows its
   value.
3. Press **F8** (IC): the machine stops and sets the initial conditions.
   Press **F5** (OP): it computes. Press **F6** (REP) to repeat runs again.
4. Press **F10** for the rack: the same patch as modules with banana jacks and
   cables. **F9** returns to the patch editor.

Every example has a short explanation in the **Notes** tab below the scope.

![The patch editor with the harmonic oscillator](images/editor.png)

### The same patch on the board

1. Connect the board (FANAHCOM on it, LD0 lit) and choose **Machine → Board on COMx**. The
   status line shows BOARD: the board computes the patch now, and the scope shows its curves,
   the same as SIM's.
2. Turn **P1** again: the board takes the new setting in its next frame. The LEDs follow the
   modes: LD1 lights in OP, LD0 in IC.
3. With an oscilloscope: put an RC low-pass at the shield pins IO0 and IO1 (section 10.2) and
   look at them, channel A and channel B as voltages, 1.65 V for 0 MU. In XY mode the
   oscillator draws a circle.

### A first Forth session

Still connected, choose **Machine → Forth window**. The window shows core 0's terminal; the
kernel's banner is there, or appears after **Restart**:

```
[fanahcom] 2.3, core 0, kernel 9561 words loaded and verified

HF32 Forth on Arty Z7-20
2 3 + . 5  ok
: square dup * ;  ok
7 square . 49  ok
1e 3e f/ f. 0.3333333  ok
```

Type a line in the input line at the bottom and press Enter. Forth runs the line from left to
right and answers ` ok`; output appears on the same line as your input, as is usual in Forth.
The number in the first line is the size of the kernel image in 32-bit words. `1e` and `3e`
are floating-point numbers, `f/` divides them and `f.` prints the result (section 16.15).

The Forth words also reach the analog machine, by the names on the panel. With the harmonic
oscillator loaded:

```forth
.names              \ the elements of the patch: I1, I2, S1, P1, P2, R1
hold  S1 @value f.  \ the machine stops (LD2), x at that moment in MU
op                  \ and computes on
```

**Restart** reloads the kernel and starts Forth again: the way out of an endless loop. It also
removes all words you have defined. Chapter 12 has the machine's words, chapter 13 the window.

### A first Python script

Choose **Machine → Python window**, type this script and press **F5**:

```python
from fanahcom import Board

b = Board.connect()                  # this IDE, and the board it is connected to
b.pot["P1"] = 0.2                    # a slower oscillator
r = b.single(ic=0.001, op=3)         # a single run: IC 1 ms, OP 3 s, then HOLD
print(r.peak["S1"])                  # about 0.8: the amplitude stays
```

The panel shows the new setting of P1, as if you had turned it. The window's output pane shows
what the script prints. Chapter 20 has the package's calls.

## How an analog computer works

An analog computer solves differential equations by building them: each term is an element, each variable a cord, and the machine computes all of them at once and continuously. This chapter gives the few ideas needed to patch one.

### Machine units

Every value in the machine lies between −1 and +1 **machine unit** (MU). On a
classic machine this was ±10 V or ±100 V. A problem is **scaled** into this
range: a position of ±2 m may become x/2, a speed of ±50 m/s may become v/50.
Choosing these factors is part of programming an analog computer (chapter 8).

A value above 1 MU lights the element's **overload lamp**. Values are limited
at ±1.25 MU, as an amplifier limits at its supply voltages, so an overloaded
patch shows clipped curves.

### Inverting elements

Summers and integrators **invert**, as their operational amplifiers did. A
summer gives −(x1 + x2 + …), and an integrator gives −∫(x1 + x2 + …) dt. A
summer with one input is an **inverter**: it is the only way to change a sign.
Most patches therefore alternate integrators and inverters.

### Weights and potentiometers

Each input of a summer, integrator or comparator has a **weight** of 1 or 10.
A **coefficient potentiometer** multiplies by a setting between 0 and 1.
A coefficient of 3.5 is therefore a potentiometer at 0.35 into an input of
weight 10; a negative coefficient needs an inverter.

### Modes

| Mode | Key | What happens |
|---|---|---|
| IC (initial condition) | F8 | Integrators hold their initial value: the output is −IC. |
| OP (operate) | F5 | The machine computes. |
| HOLD | F7 | Integrators stop and keep their values; everything else keeps computing. |
| REP (repetitive operation) | F6 | IC and OP alternate automatically, with the times set under RUN TIMES. The scope shows a steady picture. |
| SINGLE | — | One run: IC, one OP period, then HOLD. |

**halt** next to the overload lamp switches to HOLD at the first overload, so
the moment of the overload stays on the screen.

### Time

The machine computes in real time: an integrator with time scale 1 integrates
over real seconds. Each integrator has a **time scale k0** of 1, 10, 100 or
1000 (right click on it), which makes it that many times faster. The **TIME
SCALE** switch on the front panel multiplies all of them (the product is at
most 1000). The signal generators keep their frequency.

The engine computes one **frame** every 1 µs. A very large patch needs more
of the engine's clocks than fit into 1 µs; the IDE then uses a 2 µs frame
for it and shows that in the status bar.

## The elements

The palette on the left (**MODULES**) shows each element type and how many
are still free, because the machine is finite, as the real ones were.
Every element carries the name of its place in the machine (I1 … I16, S1 …
S32, and so on). **F2** shows help for the selected element.

| Element | Count | Function |
|---|---|---|
| Integrator (I) | 16 | y = −(IC + k0·∫ Σ wᵢ·xᵢ dt). Four inputs and an IC jack on top. Time scale k0 = 1, 10, 100, 1000. |
| Summer / inverter (S) | 32 | y = −Σ wᵢ·xᵢ. Four inputs. |
| Potentiometer (P) | 64 | y = a·x, 0 ≤ a ≤ 1. It can be *digital*, set by Forth (chapter 12), and it can stand for a named parameter, such as *k spring* in N/m (section 6.4). |
| Multiplier (M) | 8 | y = x1·x2, not inverting. 0.5 × 0.5 = 0.25. |
| Function generator (F) | 4 | y = f(x) for x from −1 to +1, from a table of 1025 points with linear interpolation. Functions: sin(πx), cos(πx), x², \|x\|, √\|x\|, x³, tanh(3x), dead zone ±0.2, limiter ±0.5, diode (x > 0), exp(x)/e. |
| Comparator (C) | 4 | y = a if c ≥ 0, else b. The control c is the weighted sum of the bottom jacks. For limits, bounces and switching between equations. |
| Reference (R) | as needed | +1 or −1 MU. A constant is a reference through a potentiometer. |
| Analog input (A) | 9 | The board's inputs A0 … A8. In SIM: a value set with the mouse wheel. |
| Signal generator (G) | 4 | y = A·wave(2π·f·t): sine, ramp or square; f up to 50 kHz, A from 0 to 1. The phase starts at 0 in IC; HOLD stops it. |
| Switch (SW0, SW1) | 2 | The board's slide switches: +1 when on, otherwise the off value (0 or −1). Section 10.4. |
| Button (BTN0 … BTN3) | 4 | The board's push buttons: +1 while pressed, otherwise the off value (0 or −1). |
| RGB LED (LD4, LD5) | 2 | The board's RGB LEDs: inputs r, g, b from dark (0 and below) to full (+1). No output. |
| Digital input (D) | 8 | A value the Forth cores (or a script) write. In SIM: set by hand. Chapter 12. |
| Line in (LI0, LI1) | 2 | With a Pmod I2S2: line in L and R, −1 … +1 MU at full scale. In SIM: a value set by hand. Section 10.5. |
| Line out (LO0, LO1) | 2 | With a Pmod I2S2: line out L and R play their input, −1 … +1 MU at full scale. No output. |
| A/D input (AD0, AD1) | 2 | With a PmodAD1: its inputs A0 and A1, DC-coupled, 0 … 3.3 V as −1 … +1 MU (or 0 … +1 MU, unipolar). In SIM: a value set by hand. Section 10.6. |
| D/A output (DA0, DA1) | 2 | With a PmodDA2: its channels A and B play their input as 0 … 3.3 V for −1 … +1 MU (or 0 … +1 MU, unipolar). No output. |

An open input jack is 0.

## The patch editor

![Lorenz attractor: the patch, and X against Z on the scope in XY mode](images/lorenz.png)

### Placing and connecting

- **Place:** click an element in the palette, then click on the panel. Hold
  Shift to keep placing; Esc stops. A new element gets the lowest free number of
  its kind (A0, then A1 …).
- **Number:** right click on an element → **Number** gives it another free
  number of its kind, for example the analog input A5 without placing A0 … A4
  first, or LD5 instead of LD4. Its cords, settings and scope channel stay with
  it; on the rack it moves to the new number's place. Numbers other elements
  have are greyed (summers and potentiometers list only the free ones); the
  accelerometer's axes are chosen the same way, under **Axis**.
- **Connect:** drag from an output (the dot on the right of a symbol) to an
  input jack, or the other way round. A jack takes one cord; an output can feed
  any number.
- **Move a cord:** drag it out of its input jack to another jack, or drop it
  anywhere to remove it.
- **Potentiometer into a cord:** drop a potentiometer onto a cord, and it is
  placed into it.
- **Route:** cords run at right angles. Drag any segment sideways; the corners
  follow. Right click on the cord → **Automatic route** undoes it.
- **Rotate:** R turns the selected symbol 90° clockwise, Shift+R
  counter-clockwise.
- **Delete:** Del, or right click → Delete. **Ctrl+Z** and **Ctrl+Y** undo and
  redo every change, in both views.
- **Zoom:** Ctrl + mouse wheel, or the View menu.

### Settings

| What | How |
|---|---|
| Potentiometer | Mouse wheel ±0.01, Shift + wheel ±0.001 (of full scale), double click to type the value. Right click → Parameter. |
| Input weight | Right click on the cord or the input jack → Weight 1 or Weight 10. |
| Integrator time scale | Right click → Time scale k0. |
| Function | Right click on a function generator → Function. |
| Reference | Double click, or right click → +1 / −1. |
| Signal generator | Mouse wheel: frequency ±1 % (Shift ±0.1 %); double click to type it ("440", "2.5k"). Right click: waveform, frequency, amplitude. |
| Analog input (SIM) | Mouse wheel or double click: its value in SIM. |
| Switch | Click: on or off (SIM). Right click → Off value 0 or −1. |
| Button | Pressed while the mouse holds it (SIM). Right click → Off value 0 or −1. |
| Digital input (SIM) | Mouse wheel or double click, as an analog input; on the board the value is Forth's after the patch is loaded (chapter 12). |

Every change is **live**: the running machine takes it in the next frame.

### Scope channels

The scope has four channels, A (yellow), B (blue), C (pink) and D (green).
Select an element and press **A** to **D** (**1** to **4** do the same), or right click → Scope channel.
The cord takes the channel's colour.

### Named parameters

A potentiometer usually stands for something in the problem: the stiffness
of a spring, a damping, a starting height. Right click on it → **Parameter…**
gives it:

- a **name**, such as *k spring*, shown below the symbol and on the rack;
- a **unit**, such as N/m;
- a **maximum**, and optionally a **minimum**, in the parameter's units.

With a maximum, the potentiometer works at **full scale**: its dial covers
0 … maximum, and the setting is a = value / maximum. A spring of 39.48 N/m on
a potentiometer with maximum 100 N/m sets a = 0.3948. The minimum only stops
the dial (and typed values) from going lower; it does not shift the scale.

From then on the potentiometer shows its value in its own units: in the
symbol, on the rack's dial, on the voltmeter when it is on the potentiometer,
and in the tooltip, which also gives a and the range. Double click types a
value in the parameter's units; one outside the range is kept at its end.
The equations list every named parameter with its value and its setting.

Leave the maximum empty to take the range away: the potentiometer shows a
again. The machine itself only ever sees a, so a patch runs exactly the same
with or without parameters.

## The front panel

The front panel above both views holds:

- **MODE:** the keys IC, OP, HOLD, REP and SINGLE, lit in their colours.
- **RUN TIMES:** the IC and OP times of REP and SINGLE.
- **TIME SCALE:** the global factor on all integrators (click, Shift+click or
  right click to turn back, or the mouse wheel).
- **OP · OVERLOAD:** the OP lamp, the overload lamp and **halt**.
- **SCOPE:** Time or XY display, and which channels are X and Y.
- **SWEEP:** the sweep length: a fixed time, or "= OP" (the default) for one
  sweep per run.
- **DVM:** a six-digit nixie voltmeter. It shows whatever the mouse points at,
  otherwise the selected element. On a potentiometer with a named parameter
  it shows the parameter's value, its name and unit above the tubes.
- **VIEW:** PATCH (F9) and RACK (F10).

### The scope

In REP and SINGLE each run is one sweep; older runs fade out like the trace on
a persistent screen. In manual OP the sweeps run one after another: after the
first one, a sweep starts when channel A rises through zero; with channel A
off, or no zero crossing within a sweep, the sweep runs free. The top line
shows the time per division, the sweep length and the trigger.

**File → Export scope as CSV** writes the newest sweep as a table (time in
seconds, then one column per channel in MU); **Export scope as PNG** saves the
screen as a picture.

## Scaling, peaks and equations

**View → Peak values** shows the largest value of each element in the run
beside its symbol.

The **Scaling** tab does the work of rescaling. For every integrator, summer
or multiplier that overloads or stays near zero, it names a factor c that
brings its peak to about 0.8 MU, and lists the cords to change: the cords into
the element ×c, the cords it feeds ×1/c, as new potentiometer settings or
weights. Select an entry, and these cords are highlighted on the panel.

![An overloaded integrator: the Scaling tab says how to fix it](images/scaling.png)

The **Equations** tab writes out the equations of the patch, derived from the
cords: every integrator's derivative with all inversions, weights,
potentiometers and time scales. Use it to check a patch against the problem it
should solve.

![The equations of the damped mass-spring system](images/equations.png)

### A worked example: the harmonic oscillator

The problem is ẍ = −ω²·x with ω = 2π/s (1 Hz) and x(0) = 0.8.

1. **Scale.** x stays within ±0.8, but ẋ reaches ω·0.8 ≈ 5. So the machine
   computes v = ẋ/10 instead, which stays within ±0.5.
2. **Integrate twice.** Both integrators have k0 = 10. I1 gets x through the
   potentiometer P1 and gives −10·∫ P1·x dt. I2 gets I1's output and gives
   −10·∫ I1 dt. The inverter S1 turns I2's output back into x, which closes
   the loop through P1.
3. **Set the coefficient.** Since ẍ = −ω²x, the velocity is ẋ = −ω²·∫x dt,
   so I1 gives v = ẋ/10 when 10·P1 = ω²/10, that is P1 = ω²/100 = 0.395.
   Then I2 gives −10·∫ v dt = −x, and S1 gives x.
4. **Initial condition.** I2's IC jack gets x(0): reference R1 through
   P2 = 0.8. As the integrator inverts, its output starts at −0.8 = −x(0),
   and S1 at +0.8.

Open **Examples → Harmonic oscillator** and compare: the Notes tab and the
Equations tab show exactly this.

## The rack

![The rack view of the damped mass-spring system](images/rack.png)

The rack is the same patch as a machine of modules with banana jacks and
cables. A change in the rack is a change in the patch editor and the other
way round, with one undo history. The rack is saved with the patch.

### Building the rack

The rack has rows of 24 units, like the rails of a 19-inch rack. The **top
row is fixed**: the scope's four channel jacks (on the board the outputs
IO0 … IO3), the analog inputs A0 … A8 and the board's own switches, buttons
and RGB LEDs (the field **ARTY Z7**, section 10.4). Below it are the patch's rows,
and always one empty row to place into.

The drawer on the left is the **library**:

| Module | Width (units) |
|---|---|
| Integrator, 4 integrators | 1, 4 |
| Summer, 4 summers | 1, 4 |
| 4 potentiometers, 8 potentiometers (two above each other) | 2, 4 |
| Multiplier, 4 multipliers | 1, 4 |
| Function generator, comparator, signal generator | 1 each |
| 4 references | 4 |
| Digital input, 4 digital inputs | 1, 4 |
| Line in L, R; line out L, R | 1 each |

- **Place:** click a module in the library, then click on a row. It takes the
  lowest numbers that are on no module yet (a second "4 integrators" holds
  I5 … I8). Shift keeps placing; Esc stops. Each entry shows how many of
  the machine's elements are left for new modules.
- **Move:** drag a module by its plate (the coloured title strip).
- **Remove:** right click on the plate → Remove module. A module whose
  elements are in use is removed together with them and their cables, after
  asking; Undo brings it all back.

The rack never limits the patch: placing a symbol in the patch editor whose
element is on no module adds a module for it. A patch saved without a rack
(an older file, the examples) gets a compact rack made for it. **File →
New** starts from the rack of the patch that was open, with nothing in use.

### Patching on the rack

- **Jacks:** red collars are outputs (three bused jacks per module, two for a
  potentiometer; more cables stack on them), black inputs, yellow IC, and the
  scope's four channels in their trace colours.
- **Plug a cable:** drag from a jack to another one. Drag a cable out of its
  input to move it, or double click it to pull it.
- **Weight:** click the tag beside a weighted input: 1 or 10.
- **Potentiometers:** ten-turn dials with counters; the mouse wheel turns them.
  A named parameter's counter shows its value (section 6.4).
- **References:** click the switch for +1 or −1.
- **Switches and buttons** of the ARTY Z7 field: click a switch's lever to
  flip it, hold a button's cap to press it (in SIM). An LED glows in the
  colour of its inputs.
- **Voltmeter:** click a module's name to put it on the voltmeter.
- **Right click** on an element in use gives the same menu as in the patch
  editor.

An element not in use is dimmed. Plugging a cable into it puts it on the
patch, and its symbol appears in the patch editor where there is room.

## The board's inputs and outputs

This chapter is for the Arty Z7-20 and, with the differences in section 2.3, the PYNQ-Z2; the
Teensy 4.1's pins are in section 11.2, the Pico 2 W's in section 11.3.4. No module is needed for the analog inputs and the scope
outputs; header JA takes either a Pmod I2S2 (section 10.5) or a PmodAD1 (section 10.6).

The analog inputs, the shield pins IO0 … IO7, the switches, buttons and LEDs, the
PmodAD1 in the lower row of header JA and the PmodDA2 in the lower row of JB belong to the analog
machine after power-up. The Forth cores can take
the LEDs and pins from it (chapter 22); everything here describes the machine's own use.

### Analog inputs

The analog input elements A0 … A8 read the board's analog pins:

| Element | Pins | Range |
|---|---|---|
| A0 … A5 | shield pins A0 … A5 | 0 V = −1 MU, 1.65 V = 0, 3.3 V = +1 MU |
| A6, A7, A8 | the differential pairs A6/A7, A8/A9, A10/A11 | 0 … 1 V between the two pins |

Each input is converted about 42,000 times a second (the XADC also measures the chip's
temperature and supplies for the Forth cores, section 16.12). Do not apply more than
3.3 V or less than 0 V to the pins.

### Analog outputs

The four scope channels A … D are also voltages on the shield pins
**IO0 … IO3**. Each pin is a fast pulse stream (sigma-delta at 25 MHz)
whose average is the value:

| Value | Voltage after the filter |
|---|---|
| −1.25 MU | 0 V |
| −1 MU | 0.33 V |
| 0 MU | 1.65 V |
| +1 MU | 2.97 V |
| +1.25 MU | 3.3 V |

Put an RC low-pass at each pin: **1 kΩ in series and 10 nF to ground**
(corner at 16 kHz); for a cleaner trace add a second stage of 10 kΩ and 1 nF.
Connect the oscilloscope at the capacitor, its ground at the board's GND.
For a phase portrait, set the oscilloscope to XY with channels A and B, and
the IDE's scope channels accordingly. A channel that is off stays at 1.65 V.

### Comparator pins

The shield pins **IO4 … IO7** show the comparators C1 … C4: high (3.3 V) when
the comparator's control c was ≥ 0, low otherwise. Use them to trigger the
oscilloscope or to drive external logic.

### Switches, buttons and LEDs

The board's slide switches **SW0, SW1**, push buttons **BTN0 … BTN3** and RGB
LEDs **LD4, LD5** are elements of the patch, in the palette and in the rack's
ARTY Z7 field.

- A **switch** is +1 MU when on, a **button** +1 MU while pressed. Otherwise
  they give their **off value**: 0 makes them a step into a sum (a load
  switched on, a force applied); −1 makes them a control for a comparator's
  c, which is ≥ 0 only while the switch is on.
- An **RGB LED** has three inputs, r, g and b. Each colour is dark at 0 MU and
  below and shines more as its input goes up to +1 MU. Plug a variable into
  them to see it without a scope: the example *Switch, lag and LED* fades LD4
  from red to green as a first-order lag follows the switch.

In **SIM** a click flips a switch (one undo step), a button is pressed while
the mouse holds it, and the LED symbols glow in the colour of their inputs.
On the **board** the switches and buttons themselves decide: they are read on
the board (debounced, 10 ms) and go into the machine without the PC, so they
also work in a patch stored on the board (section 10.7); a click on them in the
IDE only says so. The LEDs shine on the board at a quarter of their full
current (the Arty's RGB LEDs are glaring), and the symbols show the same.
The Forth cores read the switches and buttons too; the LEDs LD0 … LD3 and LD4/LD5 can be
given to them (chapter 22).

### Line in and line out

A **Digilent Pmod I2S2** on header JA gives the board a stereo line input and a stereo line
output, for audio (it does not pass DC; for slow or static signals see section 10.6). Header JA
belongs to the PmodAD1 after power-up: before plugging the I2S2 in, give JA to the codec with
`ja-line` in the Forth window, after every power-up (and take the AD1 out; both cannot share JA).
The I2S2 has 24-bit converters at 48.828 kHz or 97.656 kHz (the engine's 200 MHz divided by 4096 or
2048, a little above 48 and 96 kHz). Full scale is ±1 MU, about 2 V peak at the jacks. Put the
module's jumper JP1 in *SLV*: the board makes the clocks.

**Line in** (LI0 left, LI1 right; palette *Line in (Pmod I2S2)*, rack module *Line in L, R*) is
a source like an analog input: each new sample is written into its value slot and held there
until the next one, about every 20 µs. Its jack on the rack is blue, as on the module. In SIM,
and on a board without the codec, it is a value set with the mouse wheel or a double click.

**Line out** (LO0, LO1; *Line out (Pmod I2S2)*, rack module *Line out L, R*) has one input and
no output. The codec plays the mean of the input's value over each sample period: the machine's
1 µs frames, filtered down to the codec's rate. A line output without a cord, or a patch
without one, leaves that side to the Forth cores (`line!`, section 16.27), so a patch can play L
while Forth plays R. The window on the rack shows what it plays, or FORTH.

The two sides work together: a patch can filter line in while a Forth program reads the same
samples (`line@`), or play line out L from the patch and R from Forth. The example
*FANAHCOM: line in through a 1 kHz filter* (`examples/line-filter.acpatch`) filters line in L
with a first-order filter at the engine's frame rate: the low-pass to LO0, the high-pass to LO1.
The rate is a Forth setting (`line-rate!`); after power-up it is 48.828 kHz.

### A/D and D/A (PmodAD1, PmodDA2)

A **Digilent PmodAD1** in the lower row of header JA (JA7 … JA12) and a **Digilent PmodDA2** in
the lower row of JB (JB7 … JB12) give the machine two analog inputs and two analog outputs that
are **DC-coupled**: unlike the line codec they reach static values, as an analog computer's
inputs and outputs should. Both are 12-bit converters at 0 … 3.3 V, converted or updated every
microsecond. The upper rows of JA and JB stay with the Forth pattern generator (channels 0 … 3
and 8 … 11).

**A/D inputs** (AD0 for the module's input A0, AD1 for A1; palette *A/D input (PmodAD1)*, rack
module *A/D inputs AD0, AD1*) are sources like the analog inputs A0 … A8, but faster: each pair of
conversions is written into their value slots every microsecond. The module has a two-pole
anti-alias filter at about 500 kHz in front of each converter.

**D/A outputs** (DA0 for channel A, DA1 for B; *D/A output (PmodDA2)*, rack module *D/A outputs
DA0, DA1*) have one input and no output. Each microsecond the value at the input goes to the
converter. Its output settles in about 8 µs, so it carries signals up to some 40 kHz well;
for faster ones use the scope outputs IO0 … IO3. A D/A output without a cord leaves its channel
to the Forth cores (`da!`, `fda!`, section 16.28). After power-up both stand at 1.65 V.

**Range.** Right click an A/D or D/A element → *Range*:

| Range | 0 V | 1.65 V | 3.3 V |
|---|---|---|---|
| Bipolar (the default) | −1 MU | 0 | +1 MU |
| Unipolar | 0 | +0.5 MU | +1 MU |

A value beyond the range is clamped at the D/A: −1.2 MU gives 0 V. The step is 1/2048 MU
(1.6 mV) bipolar, 1/4096 MU unipolar.

**The headers.** The Forth words `ja-pg` and `jb-pg` give a lower row to the pattern generator
(the converter stops), `ja-ad1` and `jb-da2` give it back, `ja-line` gives JA to a Pmod I2S2
(section 10.5). Never plug the I2S2 into JA while the AD1's use of JA is on: their outputs would
drive against each other. The IDE never changes the headers' use; the Forth window's board view
shows the taken Pmod pins as AD1, DA2 or I2S2.

A first test needs one wire, from the DA2's output A to the AD1's input A0: patch a potentiometer
to DA0 and AD0 to the scope, or in Forth `1234 0 da! 0 ad@ .` prints a code near 1234.

### Running without a PC

**Machine → Store this patch on the board** stores the current patch in the
board's flash, as it runs now: in REP, as a single run, or in OP or IC, with
its potentiometers, scope channels (the outputs IO0 … IO3) and time scale. At
every power-up the board loads it and starts it, with no PC connected.

The stored patch carries its names, so a saved Forth source that runs the machine finds
them at power-up (chapter 2).

**Machine → Clear the board's startup patch** removes it, with its names; the board then waits
in IC with nothing loaded.

## The MAX1000, the Teensy 4.1 and the Pico 2 W

Three boards smaller than the Arty Z7-20 and the PYNQ-Z2. The PJRC **Teensy 4.1** (section 11.2) and the
**Raspberry Pi Pico 2 W** (section 11.3) are FANAHCOM's third and fourth platform: the analog machine and
one Forth core, purely in software; the Pico 2 W also connects by WiFi. The Trenz
Electronic **MAX1000** is not a platform of FANAHCOM, but the IDE drives it too: it runs FANACOM,
the analog machine alone (section 11.1).

### The MAX1000 entry board

The IDE also drives a Trenz Electronic MAX1000 that
runs FANACOM (its own release, not FANAHCOM), without Forth, digital inputs or line in and out. The
MAX1000 runs FANACOM without a processor: its FPGA holds a serial engine
that works through the patch one element after the other, with the same
numbers as the Arty (bit for bit) and the same serial protocol. SIM computes
as either machine: **Machine → SIM as MAX1000** shows the small machine
without a board.

| Element | Arty Z7-20 | MAX1000 |
|---|---|---|
| Integrators | 16 | 8 |
| Summers | 32 | 16 |
| Potentiometers | 64 | 32 |
| Multipliers, function generators, comparators | 8, 4, 4 | 2, 2, 2 |
| Signal generators | 4 | 2 |
| Analog inputs | A0 … A8 | A0 … A7 |
| Frame | 1 or 2 µs | 2, 5 or 10 µs |
| Capture | 4,096 samples a channel | 1,024 samples a channel |
| Board's own | SW0, SW1, BTN0 … BTN3, LD4, LD5 | the button USER, LED0 … LED7, the accelerometer AX, AY, AZ |
| Stream, startup patch | yes | no |

**Loading.** The board's configuration is `fanacom_max1000.pof` (or
`fanacom_max1000.sof`) from the release. In the Quartus Prime Programmer,
choose the board's USB-Blaster, mode JTAG, and either

- the `.sof` file: FANACOM runs at once, until the board is switched off or
  its reset button is pressed (the flash keeps what it held), or
- the `.pof` file, ticking **Program/Configure** for CFM and UFM: FANACOM is
  then in the configuration flash and starts at every power-up. This replaces
  whatever the flash held before.

**Connecting.** **Machine → Board on** the MAX1000's serial port, as for the
Arty. The IDE reads from the board which one it is: the status line shows
BOARD MAX1000, and the palette, the rack and the frames switch to the small
machine. A patch that is too big for it shows what is missing in the status
line. Every example fits except *Switch, lag and LED* (the Arty's switch),
*FANAHCOM: parameter sweep* (a digital input) and *FANAHCOM: line in through a
1 kHz filter* (the Pmod I2S2); *MAX1000: tilt the board* in turn needs the
MAX1000's accelerometer, and SIM switches to the MAX1000 when it is opened
without a board.

**Pins** (3.3 V logic; header J1 and J2 are the two long MKR rows, J3 the
small USER I/O header, numbered as in figures 11 and 12 of the MAX1000 User Guide):

| Pins | Use |
|---|---|
| J1 pins 2 … 8 (AIN0 … AIN6) | analog inputs A0 … A6: 0 V = −1 MU, 1.65 V = 0, 3.3 V = +1 MU, each converted about 30,000 times a second |
| J3 pin 3 (AIN7) | analog input A7, the same; J3 pin 1 (AIN) and J1 pin 1 (AREF) are not used |
| J2 pins 3 … 6 (D8 … D11) | scope channels A … D, sigma-delta at 25 MHz: an RC low-pass at each, as in section 10.2 |
| J2 pins 7, 8 (D12, D13) | comparators C1, C2: high when the comparator's control c was ≥ 0 |

**Button and LEDs.** The button **USER**, the one beside the eight LEDs, is
the patch's button BTN0 (a patch with BTN0 works on both boards). The button
on the opposite side is the board's reset: it reloads the configuration flash,
so a FANACOM loaded from a `.sof` file is gone. The LEDs **LED0 … LED7** are elements of
their own, in the palette as *LED* and in the rack's MAX1000 field: one input
each, dark at 0 MU and below, full at +1 MU. While the patch leaves them free,
LED0 … LED3 are the machine's lamps: **IC, OP, HOLD and overload**.

**Accelerometer.** The MAX1000 carries a 3-axis accelerometer, an ST LIS3DH.
Its axes are the elements **AX, AY and AZ** (in the palette as *Acceleration*,
in the rack's ACCELEROMETER field): sources like the analog inputs, each with a
new reading 1,344 times a second at 12 bits. The chip's full scale is ±1 MU:
±2 g by default, so 1 g is 0.5 MU and a board lying flat gives AZ ≈ +0.5.
An axis reads +1 g when it points up: **+X** points across the board towards
the edge with the eight LEDs, **+Y** along it towards the USB connector, and
**+Z** out of the side with the components.

Right click on an axis → **Full scale** chooses ±2, 4, 8 or 16 g; it is one
setting for all three axes and is saved with the patch. The equations show
each axis with its scale, for example `AX = a_x / 2 g`. The chip's zero is
not exact (a few hundredths of a g) and its readings vary by about 5 … 13 mg
(RMS) at rest; a patch that needs an exact zero subtracts it with a
potentiometer on a reference, and one that needs a quieter value smooths it
with an integrator (a first-order lag). In SIM, and with a MAX1000
configuration older than FANACOM 1.4 (logic version 1.1), an axis is a value
set like an input's: the mouse wheel or a double click, −1 … +1.

![The example "MAX1000: tilt the board" in the rack: the ACCELEROMETER field beside the MAX1000's own](images/tilt-rack.png)

### The Teensy 4.1

The Teensy 4.1 (an NXP i.MX RT1062, one Arm Cortex-M7 at 600 MHz) runs FANAHCOM in software: the
analog machine is a program in a timer interrupt, computing with the same numbers as the Arty, bit
for bit, and **one** HF32 Forth core runs beside it in a simulator with the Arty's own Forth
kernel. The IDE, the Forth and Python windows and the examples' programs work with it as they are.

| | Arty Z7-20 | Teensy 4.1 |
|---|---|---|
| Analog machine | the full machine, in the FPGA | the full machine (16 integrators, 32 summers, …), in software |
| Frame | 1 or 2 µs, exact to the crystal | 2, 5, 10 or 20 µs, chosen from the patch's size (the whole machine needs 20 µs) |
| Forth | two HF32 cores at 50 MHz | one HF32 core, simulated: about 0.5 … 5 million instructions a second, less beside a busy patch |
| Digital inputs D0 … D7, digital potentiometers | yes | yes |
| Analog inputs, scope outputs, comparators | A0 … A8, IO0 … IO3, IO4 … IO7 | A0 … A8, four PWM outputs, four pins (below) |
| Board's own | SW0, SW1, BTN0 … BTN3, LD4, LD5 | its LED, as LED0 |
| Line in and line out | Pmod I2S2 | no |
| A/D and D/A (DC-coupled) | PmodAD1, PmodDA2 | no |
| Capture, stream, startup patch | yes | yes; the stream's buffer holds 8,192 samples (0.2 s at 40,000 a second), 1,048,576 with a PSRAM chip fitted |
| Link | USB serial, 4,000,000 baud | USB (High Speed; the baud rate is ignored) |

**Loading.** The firmware is `fanahcom.hex` from the release's Teensy archive. Start the
**Teensy Loader** (free from PJRC, also part of Teensyduino), open the file with **File → Open HEX
File**, connect the Teensy by USB and press the white button on the board: the loader writes the
firmware and restarts the Teensy. A saved Forth source and a stored startup patch stay in the
flash. If the Teensy Loader asks to press the button although FANAHCOM is running, the firmware
is not answering (see below); the button always works.

**Connecting.** **Machine → Board on** the Teensy's serial port (the Windows Device Manager lists
it under *Ports* as a USB serial device). The IDE reads from the board which one it is: the
status line shows the Teensy 4.1, and the palette, the rack and the frames switch to its machine.
**Machine → SIM as Teensy 4.1** computes the same machine on the PC. Every example fits except
*Switch, lag and LED* (the Arty's switch), *FANAHCOM: line in through a 1 kHz filter* (the Pmod
I2S2) and *MAX1000: tilt the board*. A patch whose frame cannot keep up with its period is not
stopped: the frames fall behind (they are counted), and the board keeps answering.

![The Lorenz attractor computed in real time on the Teensy 4.1: the plate names the board, its frames run at 200 kHz](images/teensy-lorenz.png)

**Pins** (3.3 V only: no pin is 5 V tolerant):

| Pins | Use |
|---|---|
| 14, 15, 16, 17, 22, 24, 25, 40, 41 | analog inputs A0 … A8: 0 V = −1 MU, 1.65 V = 0, 3.3 V = +1 MU; each input about 40,000 … 50,000 conversions a second with all nine in use, more with fewer |
| 2, 3, 4, 5 | scope channels A … D as PWM at 146.5 kHz (10 bits): −1 MU gives 0.33 V, +1 MU 2.97 V after a low-pass; use **two RC stages** at each pin (1 kΩ and 10 nF, twice), as one stage leaves a ripple of a few hundred millivolts |
| 28, 29, 30, 31 | comparators C1 … C4: high when the comparator's control c was ≥ 0 |
| 13 | the board's LED: the patch's lamp **LED0** (in the palette as *LED*), dark at 0 MU and below, full at +1 MU |

The pins for I2S (7, 8, 20, 21, 23), SPI (11 … 13) and I2C (18, 19) are kept free for later use.

**Forth on one core.** The Forth window shows *one Forth core*. Its board view draws the Teensy
with the pins the analog machine uses and their values (section 13.9). The kernel is the Arty's, so
its start-up line still reads *HF32 Forth on Arty Z7-20*. Everything of chapters 12 … 19 works, with these differences:

- The words of the analog machine (`engine!`, `@value`, `d!`, `pot!`, `ic`, `op`, `single`, …)
  and the timing words (`ms`, `ms@`, `us@`) act on the Teensy as on the Arty.
- The words for the Arty's own peripherals (LEDs and buttons, shield pins, PWM, UART, SPI, I2C,
  DDS, tone, XADC, pattern generator) run, but on the simulated core alone: they reach no pin of
  the Teensy.
- `core#` gives 0. The locks and `shared` work as on the Arty. There is no second core: `send`
  fills its mailbox (32 cells, then it waits), and `receive` waits for ever. **Ctrl+R** restarts
  the core out of any wait.
- The saved source (up to 65,520 bytes, with autostart) and the stored name table are files in
  the Teensy's flash.

![The parameter sweep (sweep.fs) run by the Teensy's Forth core: the table of the ten runs against the theory, and the runs on the scope](images/teensy-sweep.png)

**Which sections of the word reference apply.** The same holds for the Pico 2 W (section 11.3); the
sections that do not apply say so at their start, and so does the word help (F2).

| Word reference | On the Teensy 4.1 and the Pico 2 W |
|---|---|
| 16.1 … 16.9: stacks, arithmetic, logic, comparison, memory, dictionary, terminal, number base | as on the Arty |
| 16.10 Board I/O | only `ms`, `ms@` and `us@`; the words for LEDs, buttons and switches reach nothing |
| 16.11 Shield digital pins, 16.13 PWM, 16.14 Pattern generator, 16.16 Serial interfaces, 16.17 DDS and tone generator | the words run, but reach no pin |
| 16.12 Analog inputs | the words read no pin; an input of the patch is read with `A0 @value` |
| 16.15 Floating point | as on the Arty |
| 16.18 … 16.24: defining words, control structures, compiler, comments, interpreter, system variables, internal words | as on the Arty |
| 16.25 Two cores | one core: `core#` gives 0, the locks and `shared` work, `receive` waits for ever |
| 16.26 The analog machine | as on the Arty |
| 16.27 Line in and line out, 16.28 A/D and D/A | not there: no Pmod connectors |

Of the Forth examples in chapter 17, those that only compute and print work; those for LEDs, buttons,
pins, the pattern generator and two cores do nothing useful on these boards. The hybrid examples of
chapter 21 work.

**When it stops answering.** The firmware has a watchdog: if it ever stops for 4 seconds, the
Teensy restarts by itself and runs its startup patch and its saved source, as after a power-up.
Connect again with **Machine → Board on**.

### The Raspberry Pi Pico 2 W

The Raspberry Pi **Pico 2 W** is FANAHCOM's smallest platform: a board of 21 mm × 51 mm that computes
the full analog machine and one Forth core purely in software, and that the IDE reaches by USB or by
**WiFi**. This section has everything that differs from the other boards; the rest of the manual
applies as it does to the Teensy 4.1.

It needs release 1.4 or later, of the firmware and of the IDE.

#### The board at a glance

The processor, an RP2350, has two Arm Cortex-M33 cores at 150 MHz. One computes nothing but the analog
frames, with the same numbers as the Arty, bit for bit; the other has the Forth core, USB and WiFi,
so none of them delays a frame.

| | Arty Z7-20 | Pico 2 W |
|---|---|---|
| Analog machine | the full machine, in the FPGA | the full machine (16 integrators, 32 summers, …), in software |
| Frame | 1 or 2 µs | 5, 10, 20, 50 or 100 µs, chosen from the patch's size; all examples that fit run at 10 µs |
| Forth | two HF32 cores at 50 MHz | one HF32 core, simulated |
| Digital inputs D0 … D7, digital potentiometers | yes | yes |
| Analog inputs | A0 … A8 | A0 … A2 |
| Scope outputs, comparator pins | IO0 … IO3, IO4 … IO7 | four PWM outputs, four pins (section 11.3.4) |
| Switches, buttons, LEDs | yes | no |
| Pmod modules | PmodAD1, PmodDA2, Pmod I2S2 | none |
| Capture, startup patch | yes | yes |
| Stream | yes | no: in manual OP the scope shows captured sweeps |
| Link | USB serial | USB or WiFi, one PC at a time |

Every example fits except *Switch, lag and LED*, *FANAHCOM: line in through a 1 kHz filter* and
*MAX1000: tilt the board*, which need parts this board does not have. **Machine → SIM as Pico 2 W**
computes the same machine on the PC, without a board.

You need a Pico 2 W (the Pico W and the Pico 2 without W do not work with this firmware) and a
micro-USB cable **with data lines**; some charging cables have none. For signals at the pins the board
needs its two pin headers, sold with it as *Pico 2 WH* or to be soldered.

#### Loading the firmware

The firmware is one file, `fanahcom.uf2`, from the release's Pico archive. The Pico needs no programming tool: it shows up as a USB
drive, and the file is copied onto it.

1. Unplug the Pico.
2. Hold its button **BOOTSEL** down, plug the USB cable in, then let the button go. A drive named
   **RP2350** appears in the Windows Explorer.
3. Copy `fanahcom.uf2` onto that drive. The drive disappears after a few seconds: the board has
   restarted and runs FANAHCOM.

A newer version is loaded the same way. The stored WiFi network, the startup patch and the saved Forth
source stay in the flash.

**Building the file yourself.** It needs arduino-cli with the board package *Raspberry Pi Pico/RP2040/RP2350*
by Earle F. Philhower (6.5.0), and Python 3 for the Forth kernel. In the repository's folder:

```
powershell -File mcu/pico2w/build.ps1 -Cli <arduino-cli.exe>
```

The file is then `mcu/build/pico2w-fanahcom/fanahcom.ino.uf2`. With `-Drive X:`, the letter of the drive RP2350, the
script copies it onto the board as well. Chapter 27 lists how the IDE is built.

#### Connecting by USB

**Machine → Board on** the Pico's serial port (the Windows Device Manager lists it under *Ports* as a
USB serial device). The status line shows the Pico 2 W, and the palette, the rack and the frames switch
to its machine. **Machine → Forth window** opens the window with its one core.

#### The pins

All signals are at 0 … 3.3 V. **Never put more than 3.3 V or a negative voltage on a pin.** The names
GP0 … GP28 are printed on the board's underside; the *physical* pins 1 … 40 are counted from the USB
connector, down the left side and up the right side, seen from above. The two numbers differ: GP2, for
example, is physical pin 4.

| Element | Name | Physical pin | What it does |
|---|---|---|---|
| Scope channel A | GP2 | 4 | PWM at 146.5 kHz, 10 bits: needs the filter of section 11.3.5 |
| Scope channel B | GP3 | 5 | the same |
| Scope channel C | GP4 | 6 | the same |
| Scope channel D | GP5 | 7 | the same |
| Ground for the outputs | GND | 3 or 8 | the oscilloscope's ground |
| Comparator C1 | GP6 | 9 | high (3.3 V) when the comparator's control c was ≥ 0 |
| Comparator C2 | GP7 | 10 | the same |
| Comparator C3 | GP8 | 11 | the same |
| Comparator C4 | GP9 | 12 | the same |
| Analog input A0 | GP26 | 31 | 0 V = −1 MU, 1.65 V = 0, 3.3 V = +1 MU |
| Analog input A1 | GP27 | 32 | the same |
| Analog input A2 | GP28 | 34 | the same |
| Ground for the inputs | AGND | 33 | the analog ground, between A1 and A2 |

Each input is converted 125,000 times a second with 12 bits, and the patch takes the latest value at
every frame. An input with nothing connected does not read 0: it floats. A potentiometer of 10 kΩ
between 3V3(OUT), physical pin 36, and AGND, its slider on A0, makes a simple hand control over the
whole range.

#### The output filter

The scope outputs are not voltages yet but fast pulses, 146,500 a second, whose width follows the
signal: on an oscilloscope the bare pin shows a 3.3 V square wave with wobbling edges. A resistor and a
capacitor at each output you use turn the pulses into the voltage:

```
GP2 (physical pin 4) ----[ 1 kΩ ]----+---- to the oscilloscope
                                     |
                                  [ 100 nF ]
                                     |
GND (physical pin 3) ----------------+---- the oscilloscope's ground
```

| Value | Voltage after the filter |
|---|---|
| −1.25 MU | 0 V |
| −1 MU | 0.33 V |
| 0 MU | 1.65 V |
| +1 MU | 2.97 V |
| +1.25 MU | 3.3 V |

The capacitor is a choice between a smooth and a fast output (the figures are calculated):

| Capacitor, with 1 kΩ | Passes signals up to | Ripple that stays, about | Good for |
|---|---|---|---|
| 100 nF | 1.6 kHz | 0.06 V | signals up to some 100 Hz; start with this one |
| 10 nF | 16 kHz | 0.6 V | faster signals; the trace is rough |

This differs from the Arty, whose pulses are much faster and need only 10 nF (section 10.2). For a
phase portrait, set the oscilloscope to XY with a filter each at channels A and B.

**A smoother and faster output: the active filter.** An operational amplifier with two resistors and
two capacitors (a Sallen-Key low-pass of the second order) removes the ripple almost completely and
still passes faster signals than the filter above. Its output is also a low-resistance one, so a cable
or a load of a few kilohms does not change the voltage. It takes the place of the resistor and the
capacitor above, one for each output you use:

![The active output filter for one scope channel](images/pico-output-filter.png)

| Filter | Passes signals up to | Ripple that stays, about |
|---|---|---|
| 1 kΩ and 100 nF (above) | 1.6 kHz | 0.06 V |
| active filter, C1 10 nF and C2 4.7 nF | 2.3 kHz | 0.001 V |
| active filter, C1 4.7 nF and C2 2.2 nF | 5 kHz | 0.005 V |

The figures are calculated; one step of the output is 0.003 V. Notes on the parts:

- **The amplifier** must work from a single 5 V supply, accept inputs down to 0 V, drive its output
  close to both supply rails, and be fast: 10 MHz or more, as a slow one lets the pulses through. The
  MCP6024 holds four such amplifiers in one package of 14 pins, enough for the channels A to D. Its
  supply is VBUS, physical pin 40, which carries the 5 V of the USB cable, and GND; put 100 nF and
  10 µF between the two, close to the package.
- **R1 and R2**: 10 kΩ, 1 %. **C1 and C2**: 5 %, as film or C0G (NP0) ceramic capacitors; other
  ceramic types change their value with the voltage and distort the signal.
- **R3**, 100 Ω, keeps the amplifier steady when a long cable hangs at the output.
- The output stays between 0.33 V and 2.97 V for −1 to +1 MU, as in the table of voltages above; the
  amplifier neither amplifies nor shifts it.

#### WiFi

By WiFi the IDE, the Forth window and the Python window work as over the cable, and the Pico needs only
a power supply, such as a USB charger. The radio is off until a network is stored on the board, which
is done once, **over USB**. The network must be on **2.4 GHz** with **WPA2**; the PC may be on the
router's cable or on its WiFi, but in the same network.

1. Connect the Pico by USB (section 11.3.3), then choose **Machine → Pico 2 W by WiFi …**.
2. Type the network's name exactly as the router shows it, capital letters included, and its password.
   Press Enter or **Save on the board**.
3. Wait until the text at the top says *The board is in "…" at …*: this is the board's address, and
   the dialog takes it over below.
4. Click **Connect**. The USB cable can now be unplugged from the PC and go into a charger; the board
   restarts and joins the network by itself within seconds.

![The WiFi dialog, with example values](images/pico-wifi.png)

Later, **Machine → Pico 2 W by WiFi …** and **Connect** are enough: the IDE remembers the address. A
router may give the board another one some day; the name `fanahcom-pico.local` finds it in most
networks. **Forget the network**, over USB, deletes the network and its password from the board and
turns the radio off.

**Who has the board.** One PC at a time. A second one is refused while the first is active, and the USB
cable goes first: as soon as a program uses the board's serial port, the WiFi connection ends. After 3
seconds without traffic on the cable the board accepts WiFi again.

**Speed.** The analog frames are not affected: with the radio under load, no frame was late in 14,000
run starts. A single request takes about 3 ms instead of 0.3 ms over USB; the display and the Forth
window do not show the difference, a Python script with many single requests does.

**Security.** The connection has no password of its own: everyone in the network can use the board and
change what it stores, except its WiFi settings, which it takes over USB only. The board keeps the
network's password unencrypted in its flash and never sends it back, but whoever holds the board could
read it. Use it in a network you trust, and *Forget the network* before giving the board away.

#### Forth and running without a PC

The notes on *Forth on one core* in section 11.2 apply here as well: the words of the analog machine
and the timing words act on the Pico; the words for the Arty's own LEDs, pins, PWM and serial
interfaces run, but reach no pin; there is no second core. The table in section 11.2 lists which
sections of the word reference apply. The Forth window's board view draws the Pico with the pins the
analog machine uses and their values (section 13.9).

**Machine → Store this patch on the board** works as in section 10.7: the Pico then computes the patch
at every power-up, from a charger or a battery pack, with its scope outputs and comparator pins. The
saved Forth source, up to 65,520 bytes, is kept in the flash too.

If the firmware ever stops for 4 seconds, a watchdog restarts the board; connect again.

#### If something does not work

| Symptom | Cause and remedy |
|---|---|
| No drive RP2350 appears | BOOTSEL was not held down while the cable was plugged in, or the cable has no data lines. |
| No serial port after loading | Unplug the board and plug it in again without BOOTSEL. |
| The IDE has no *Pico 2 W by WiFi …* | It is older than release 1.4. |
| The scope outputs show a square wave | The filter is missing (section 11.3.5). |
| No signal at an output | Count the pins again: GP2 is physical pin 4, not 2. The scope channel must be on in the IDE. |
| A trace with a thick, rough line | The capacitor is too small: 100 nF instead of 10 nF. |
| *The board does not find "…"* | The name is misspelled (capital letters count), the network is on 5 GHz only, or it is too far away. |
| *"…" refused the board* | Probably a wrong password: type it again. |
| *the name … is unknown in this network* | The network does not pass the board's name on: use the address the dialog shows over USB. |
| *nothing at … answers* | The board has no power, or it has another address now: the dialog shows it over USB. |
| A message that the board takes one PC at a time | Another PC, or a program on the USB cable, has the board: close it there and wait 3 seconds. |

## Forth on the analog machine

Two 32-bit Forth cores sit beside the analog machine in the FPGA, and a Forth program can run
the machine: set its inputs and potentiometers, start runs, read its values. This chapter shows
how the patch and the cores meet; the Forth window is in chapter 13, the language in chapters 14
to 18, and every word of the machine in section 16.26.

### Digital inputs and digital potentiometers

**Digital inputs.** *Digital input (Forth)* in the element palette, D0 … D7, drawn square where
an analog input is round; in the rack the modules *Digital input* and *4 digital inputs*. A
digital input is a value the Forth cores write, −1 … +1 MU. In SIM it is set by hand like an
analog input (mouse wheel, double click). On the board the IDE writes the panel's value when it
loads the patch; after that the value is Forth's: `0.25e D0 d!`.

**Digital potentiometers.** In a potentiometer's *Parameter…* dialog, the check box *digital:
set by Forth (pot!)*; the symbol then shows FORTH. The board loads it with the panel's setting;
after that Forth sets it (`0.6e P1 pot!`), and turning it on the panel no longer changes the
board. Loading the patch again, or a change of its structure, gives digital inputs and
potentiometers the panel's values back. A digital potentiometer, and one that feeds it, keeps a
value slot of its own, as a probed one.

A Python script writes both the same way (`b.d["D0"] = 0.25`, chapter 20).

### Names

The Forth words know the patch by the names on the panel. A **name** is one to three capital
letters and digits, four characters at most (`D0`, `P3`, `I12`, `BTN1`): a word that is not in
the dictionary and looks like one is that name. The words look it up in the name table the IDE
sends with every patch, so a program keeps working when the IDE loads another patch with the
same names, and stops with the name and `?` when the patch has none. Names come before numbers:
in `hex`, a number such as `A0` needs its `$`. Only capital letters make a name: `d0` is not one.

*Store this patch on the board* stores the names too, so a saved Forth source finds them at
power-up.

### The words in short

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

A short program: a single run, then the integrator's output:

```forth
.names                               \ the elements of the loaded patch
0.25e D0 d!  0.6e P1 pot!            \ a digital input, a digital potentiometer
0.001e 0.002e single                 \ IC 1 ms, OP 2 ms, then HOLD
: wait  begin done? until ;  wait
I1 @state f.                         \ the integrator's output in MU, full resolution
```

### Sharing the machine

Both cores can run the machine; the words take lock 7 around their transfers, so a program keeps
locks 0 … 6. The IDE drives the same machine: while a program runs it, leave the IDE's run keys
alone. The panel's turn of a digital potentiometer stays off the board, but every other change
on the panel still reaches it. Chapter 22 lists who uses which part of the board.

## The Forth window

The Forth window is a small development environment for the two HF32 cores, inside the IDE:

- an **editor** for Forth source files, sent to Forth in whole or in part;
- a **terminal** that sends lines to Forth and shows what it prints;
- the **data stack**, the **float stack** and the **dictionary**, read from the running
  engine;
- the one **saved source** kept in the board's flash, which runs at every start;
- the **board view**: LEDs, buttons, switches, shield pins and analog inputs, live;
- five **skins**.

It is the dual-core Forth app, opened by the IDE on its own connection to the board.

![The Forth window in the Lab panel skin](images/app-lab-panel.png)

*The Lab panel skin (the picture shows the stand-alone app) after **Run all** of `forth/examples/board-tour.fs`: LD0 and LD2 lit by
`5 led!`, LD5 red and LD4 blue by `12 rgb!`, IO7 driven high, IO8 low and PWM channel 0 on
IO13; the stack holds 12, 100 and -42.*

### Opening the window

**Machine → Forth window** opens it once the IDE is connected to a FANAHCOM board (chapter 2).
The window talks to the cores through the IDE's connection: the port list at its top left shows
*FANAHCOM on COMx*, and it connects at once. The list's other entry, *SIM*, is a simulated board
for trying the language without the cores; it has no analog machine. The line beside the list
shows the firmware version and the kernel size; the terminal shows Forth's ` ok`, and the stack,
dictionary and saved-source boxes fill. The window keeps its own skin and preferences, in the
IDE's folder.

With the IDE closed, a terminal program reaches core 0 on the board's serial port:

| Setting | Value |
|---|---|
| Port | the board's USB serial port, COMx |
| Speed | 4,000,000 baud, 8 data bits, no parity, 1 stop bit, no handshake |
| Enter key | sends CR (PuTTY's default) |
| Local echo | off (Forth echoes what you type) |

**Ctrl-R** in a terminal program makes the ARM reload the kernel and restart Forth, as the
window's **Restart** does. Only one program can use the serial port at a time.

### The layout

| Area | Place | What it is for |
|---|---|---|
| Top bar | top | Port, *Connect*, firmware; **Skin**, **Board** and **Manual** (this manual as a PDF, also F1) at the right |
| **Editor** | left | *Source*: Forth source files, sent to Forth in whole or in part; *Pattern*: the pattern generator's editor (section 13.6) |
| **Terminal** | middle | Forth's output, the input line, the restarts |
| **Data stack**, **Float stack** | top right | The two stacks at the last prompt, top first |
| **Dictionary** | right | The words Forth knows, newest first |
| **Saved source (flash)** | bottom right | The program in the board's flash and its autostart |
| Board view | below | The board's I/O, live (tick **Board**) |
| Status line | bottom | The last action's result (red for an error); at the right Forth's state, bytes still queued for Forth and the starts since power-up |

The bars between the columns, and above the board view, can be dragged.

### Skins

**Skin** at the top right changes the look at once; the Forth window remembers the choice.

| Skin | Look |
|---|---|
| IDE dark | a dark code editor, blue accent |
| IDE light | the same in light colours |
| Green phosphor | a green CRT terminal: glowing text on black, all text monospaced |
| Amber | the same in amber |
| Lab panel | an instrument front panel with an LCD-like terminal; switches the board view on |

![IDE dark](images/app-ide-dark.png)

![Green phosphor](images/app-green-phosphor.png)

### The terminal

- **Output** shows what Forth printed since the Forth window connected, including the echo of each
  line it received. **Clear** empties it; Forth is not affected.
- **Input line** (the `>` at the bottom). Type a line and press **Enter**. **Up** and
  **Down** bring back earlier lines. The rules of section 14.1 apply: at most 80 characters
  per line, plain ASCII (other characters are sent as `?`).
- **Restart** reloads the kernel and starts Forth again. All words you defined are gone, and
  with autostart on, the saved source runs. **Restart clean** does the same without the
  saved source. Restart is also the way to stop a word that never returns, such as a
  `begin … again` loop or one waiting for `key`.

After each line the Forth window reads the data and float stacks; after a line that defines words
(`:`, `create`, `variable`, `constant`, …) it also reads the dictionary.

### The editor

The editor area has two tabs: **Source**, the Forth editor described here, and **Pattern**,
the pattern editor (section 13.6).

- The title shows the file's name, or *untitled.fs*, and a star while there are unsaved
  changes; the window title repeats it.
- **New**, **Open…**, **Save** (Ctrl+S) and **Save as…** work on files, usually with the
  extension `.fs`. *New*, *Open…*, *Load* and closing the Forth window ask before they discard
  unsaved changes.
- **Run line / selection**, or **F5** in the editor, sends the selected text. With nothing
  selected, it sends the line with the caret and moves the caret to the next line, so F5
  steps through a file line by line.
- **Run all** (Ctrl+F5) sends the whole text to Forth, as if it were typed. The status line
  shows the progress; long texts go in pieces as Forth reads them, so nothing is lost.
  When Forth has read everything, the Forth window reads the stack and the dictionary.

The text goes to Forth exactly as typed, so the rules of chapter 14 apply. A definition may
span several lines. An error discards the rest of its line only (section 14.4): the
following lines still run, so check the terminal after a long run. If an error interrupted a
definition, fix it and run the definition again.

### The pattern editor

*Arty Z7-20 and PYNQ-Z2 only: the Teensy 4.1 and the Pico 2 W have no pattern generator, and with them the window has no Pattern tab.*

The **Pattern** tab above the editor turns the editor area into the pattern generator's
editor (section 16.14). The column grows while it is shown; **Source** brings the Forth
editor back. A pattern is a row of **steps**: each step sets the 16 channels to high or low
for a duration, in ticks of 5 ns.

![The pattern editor with a triggered burst](images/app-pattern.png)

**The timing diagram.** One row per channel. The first column, **idle**, shows the idle
levels: what the pins carry while the generator is stopped and before the first step (drawn
dashed). Then comes one column per step. A column's header shows the step's number and
duration, and long steps get wider columns, so 5 ns and one second both stay readable. Repeats are brackets above their steps, labelled ×8 or ×∞; a wait step
has a **T** before its number; after the last step the diagram shows what follows: *end:
idle* or *↺ step n*. While a pattern plays on the board, a marker above the header shows the
step the generator is at.

- **Click a cell** to switch the channel's level in that step; **drag** across cells to
  paint that level.
- **Click a cell of the idle column** to switch the channel's idle level. The edge from the
  idle level into step 0 is drawn like any other: it is the first edge the pin makes when
  the pattern starts.
- **Click a header** to select a step; **Shift**+click selects a range. The arrow keys move
  the selection (Shift extends it), **Del** deletes, **Ins** inserts, **Ctrl+D** duplicates,
  **Ctrl+Z** undoes.

**Beside the diagram**, each channel has its **on** box (enabled: the generator drives the
pin; a channel that is not enabled is not driven) and its **name**.

Everything set here, the levels, the idle column, the trigger and what happens at the end,
reaches the board only with **Load & start** (below); **Start** replays what the board
already holds. The trigger only acts on **wait** steps: a pattern without one never waits.

**The toolbar** works on the selected steps:

| Control | What it does |
|---|---|
| **Insert**, **Duplicate**, **Delete** | A step after the selection (like the step before it), a copy of the selection after it, or remove the selection. Repeats move with their steps. |
| duration box, **Set** (or Enter) | The duration of the selected steps: `100 ns`, `2.5 us`, `1 ms`, `0.5 s`; a bare number means ns. Rounded to 5 ns; 5 ns up to 21.47 s. |
| **Wait** | The selected steps wait for the trigger: they show their levels, wait, then hold them for their duration. |
| × box, **Repeat**, **Unrepeat** | Play the selected steps this many times in all (2..65535, or *forever*); remove the repeats inside the selection. Repeats may nest four deep. |
| **Undo** | Back one change (Ctrl+Z). |
| **At the end** | *stop (idle levels)*, or *restart forever* **from step** n. |
| **Trigger** | What wait steps wait for: *software* (`pg-trig` only), BTN0..BTN3 or a shield pin, and the edge. |

**Checks.** Under the diagram the Forth window lists what the generator cannot do (red) and what
may not work as meant (yellow), as you edit:

- errors: repeats that overlap without one containing the other, two repeats ending on the
  same step, more than four nested, a wait step that also ends a repeat, a restart into the
  middle of a repeat, a last step that ends a repeat or waits when the pattern restarts
  (add a step after it), more than 4096 steps;
- warnings: a repeat or restart loop whose steps are too short to keep up (section 16.14,
  *Timing*), wait steps with the software trigger only, and channels with high levels that
  are not enabled.

**The buttons below:**

- **Load & start** sends the pattern to the board as Forth (the terminal shows it) and
  starts it. It is disabled while the pattern has errors.
- **Start** (`pg-start`) plays the loaded pattern again from step 0; **Stop** (`pg-stop`)
  sets the idle levels.
- **To editor** puts the same Forth into the source editor (after any text there), for
  example to save it in flash with *Store editor* and autostart (section 13.8). The
  generator itself forgets the pattern at power-off.

**Files.** **New**, **Open…**, **Save** and **Save as…** work on `.pattern` files (JSON).
The Forth window also opens a `.pattern` file named on its command line. Examples are in
`forth/examples/patterns`: `counter` (a 4-bit counter on channels 0..3 in 1 µs steps),
`burst` (BTN0 starts 8 clock pulses inside a frame signal) and `clock-marker` (a 1 MHz
clock with a marker pulse every 1000 cycles).

### The stacks and the dictionary

They are read from the board's memory: the ARM pauses the HF32 for a few microseconds, and
Forth then carries on where it was. **↻** reads again.

**Data stack**

- It is the stack as Forth left it at the last ` ok`, exactly what `.s` would print then,
  but top first: before each line, `quit` copies the stack into a buffer that the ARM can
  read (section 15.6). While a word runs, the box keeps showing the stack of the last prompt.
- Each item shows its position (0 is the top), its value as a 32-bit cell in signed decimal,
  and in hex with 8 digits. The line above gives the depth, or says the stack is empty.

**Float stack**

- Below the data stack, the float stack at the last ` ok` (what `f.s` would print then),
  copied by `quit` in the same way, top first. The line beside the heading gives the depth,
  or says the stack is empty.
- Each item shows its position, its value with up to 7 significant digits (`NaN`, `Inf` and
  `-Inf` as words), and its 32 bits in hex: `1e` shows as `$3F800000` (section 16.15).

**Dictionary**

- The line above the list gives the number of words and `HERE`, the next free byte
  (section 15.3).
- Each word shows its flags (`immediate`, `inline`, section 15.4) and the byte address of its
  code in hex, with 5 digits. Your own words come first.
- The box above the list shows only the words containing its text.
- **Double-click** a word to add it to the terminal's input line.

### The saved source

The flash keeps one Forth source. With **autostart** on, it is fed to Forth after the kernel
at power-up and at every restart, as if it were typed (section 15.7).

- The line under the heading shows **none**, the length in bytes and the CRC, or
  **damaged** (its check failed: store it again or erase it).
- **Store editor** writes the editor's text to the flash; a source already stored is
  replaced only after you confirm. At most 65,520 bytes. Writing takes up to about 3
  seconds, and Forth's output waits meanwhile. Storing does not run the source. It keeps
  the autostart setting of the source it replaces; a first source is stored with autostart
  on. A line end is added after the last line if it has none.
- **Load** puts the saved source into the editor, for changes or a file of its own.
- **Erase** removes the saved source after you confirm.
- **Autostart: run it at every start** switches the autostart. It can be ticked only while
  a source is stored.

A saved source should end at the prompt. One that loops for ever, or waits for `key`, holds
Forth at every start. **Hold BTN3 while switching the board on** to skip it, then switch the
autostart off or erase the source. *Restart clean* skips it too.

### The board view

Tick **Board** at the top right (the Lab panel skin ticks it for you). The view shows the
board as Forth sees it, read four times a second:

- **LEDs** LD3..LD0 (`led!`) and the **RGB** LEDs LD5 and LD4 in their colour (`rgb!`);
- **Buttons** BTN3..BTN0 and **switches** SW1, SW0, highlighted when pressed or on;
- the **shield** pins, in the order of the board's headers: upper row IO0..IO13 and A0..A5,
  lower row IO26..IO41, then SCL, SDA and the SPI header's MISO, MOSI, SCK, SS. Each pin is
  coloured by what it does: an input reading 1 or 0, an output driving 1 or 0, or a pin
  owned by a function: a PWM channel (marked `~` and the channel number) or a signal of a
  serial interface or the DDS (marked with it, for example `TX0`, `MISO1`, `SDA`, `DDS`;
  firmware 3.1). Inputs read 1 when open because of the pull-ups (section 16.11);
- the voltages on A0..A5 under their pins, and on the differential pairs A6/A7, A8/A9,
  A10/A11, the chip temperature and two supplies (section 16.12);
- which PWM channels are on, and their pins, and *tone on* while the tone generator sounds;
- at the right, the Pmod headers **JA** and **JB** with the pattern generator's 16 channels,
  each driven high, driven low, or not enabled, and the generator's state: *stopped*,
  *running · step n*, *waiting for the trigger*, *ended*, and *late* when a step ran late
  (section 16.14). With firmware that has no pattern generator the view says so instead.

The view only reads: Forth's I/O is never changed by it.

**Teensy 4.1 and Pico 2 W.** Forth's words reach no pin of these boards, so the view shows what the
analog machine does with them instead: the board from above, its USB connector at the left, every pin
with its name (on the Pico also its physical number), and in colour the pins FANAHCOM uses: the scope
outputs A … D, the comparators C1 … C4, the analog inputs and, on the Teensy, the LED. While the IDE
is connected, a scope output shows the element on that channel and its value, an analog input of the
patch its value, and a comparator of the patch *in use*; the mode is at the top right. The values are
in machine units and come from the IDE, about four times a second.

![The board view with a Pico 2 W](images/app-board-pico2w.png)

### A worked session

This session writes a small program, tries it, and makes it start with the board. The
program is a running light on LD0 to LD3:

```forth
\ lights.fs - a running light on LD0..LD3
: step ( n -- n' ) 2* dup 16 = if drop 1 then ;
: lights ( n -- ) 1 swap 0 do dup led! step 200 ms loop drop 0 led! ;
: hello ." lights ready" cr ;
hello
```

1. Click **New**, type the program into the editor, click **Save as…** and save it as
   `lights.fs`.
2. Click **Run all**. The terminal shows each line followed by ` ok`, and the last line
   prints `lights ready`. `hello`, `lights` and `step` are now the first three words in the
   dictionary.
3. Tick **Board**. In the input line, type `10 lights` and press Enter. LD0 to LD3 light one
   after the other for two seconds, on the board and in the view. Press **Up** and Enter to
   run it again.
4. Type `1 2 3`: the data stack shows `3`, `2`, `1`, top first. Type `+` and it shows `5`,
   `1`. Type `drop drop`. Type `2e fsqrt`: the float stack shows `1.414214`; `fdrop`
   empties it again.
5. Click **Store editor**. The saved-source line shows the length and CRC, and
   **Autostart** is ticked.
6. Click **Restart**. Forth starts again, and the terminal shows the banner followed by the
   saved source and `lights ready`. From now on, `lights` is there every time the board is
   switched on.
7. To remove it, untick **Autostart** (the source stays in flash) or click **Erase**.

### Two cores

*Arty Z7-20 and PYNQ-Z2 only: the Teensy 4.1 and the Pico 2 W have one core, core 0, and with them the window has no Core 1 switch.*

The board runs two Forths, **core 0** and **core 1**. The switch **Core 0 / Core 1** next to
the connection (Ctrl+1 and Ctrl+2) chooses the core the Forth window shows:

- **Per core:** the terminal and its input line, the source editor and its file, the data
  and float stacks, the dictionary and the saved source. What you type goes to the shown
  core; the other one keeps running and its output keeps arriving in its own terminal. A
  dot on a core's switch (`Core 0 •`) means it printed something while the other core was
  shown.
- **Shared:** the board view and the pattern editor, since there is only one board.
- **Restart** and **Restart clean** restart the shown core only. Its peripherals and pins
  are reset and released (section 16.25); the other core keeps running.
- The status line at the bottom shows both cores' state and how often each was started.

A terminal program on the serial port sees core 0 only (section 13.1).

### Help: every word, searchable

**Help** (beside **Manual**, or **F2**) opens a window with help on every Forth word of the
kernel. It stays open beside the Forth window while you edit and type, and needs no board. Both cores
run the same kernel, so the help is the same for both.

![The Help window: a search for mailbox finds send](images/app-help.png)

- **Find** searches the words' names, stack effects and descriptions. Several terms must all
  appear: `uart baud` finds `uart-open`, `mailbox` finds `send`. Names come first (the exact
  name, then names that start with the term), then matches in stack effects and
  descriptions; the kernel's internal words come after the ones meant for use. **Up**/**Down**
  move through the list.
- The list beside **Find** limits the words to one section of chapter 16 (Data stack,
  Floating point, Serial interfaces, Two cores, …).
- The right side shows the selected word: its stack effect, the section it comes from (numbered as in
  the Forth part's own manual: its 5.15 is section 16.15 here),
  the description, **related** words (the same table of the manual, click to go there) and
  **examples** from the manual's code.
- **F2** in the editor or the terminal's input line opens the help on the word at the cursor.
  A word you defined yourself has no help; the status line says so, and the Dictionary
  lists it (section 13.7).
- **Insert** (or Enter, or a double-click) adds the word to the input line of the core that is
  shown; **Copy** puts the word and its help on the clipboard. **Keep on top** keeps the
  window above other programs too. The window remembers its place and size.

The help is taken from the word reference (chapter 16) when the Forth window is built
(`forth/tools/make_word_help.py`), so it says what the manual says.

## Working with the interpreter

Forth reads a line, runs it word by word and answers ` ok`. This chapter has the rules for lines, words and numbers, the stack notation of the word reference, and what an error does.

### Input line

- A line holds up to 80 characters; anything longer is ignored.
- **Backspace** (or Delete) removes the last character.
- **Enter** runs the line.
- After the line, Forth prints ` ok` if it is interpreting. While you are in the middle of a
  colon definition (compiling), it prints no ` ok`. A definition may span several lines.

### Words and numbers

The input is split at spaces. Each piece is looked up in the dictionary; if it is a word, it
runs (or is compiled, inside a definition). If not, Forth tries to read it as a number. If
that fails too, it is an error.

- **Names are case-insensitive:** `DUP`, `Dup` and `dup` are the same word.
- **Names** may contain any characters except space, up to 31 characters.
- **Numbers** are read in the current `base` (10 at start-up). A word that is not an integer
  but has a decimal point or an exponent is a **floating-point number**, which goes to the
  float stack (section 16.15):

| Input | Value |
|---|---|
| `42` | 42 |
| `-42` | −42 |
| `$2A` | 42 (hex regardless of `base`) |
| `-$2A` | −42 |
| `2A` after `hex` | 42 |
| `1.5`, `-2e3`, `1e`, `.5e-2`, `3.` | the floats 1.5, −2000, 1, 0.005 and 3 (in decimal `base` only) |

Integers are 32 bits, −2147483648..2147483647 (or 0..4294967295 unsigned). Larger numbers
wrap around silently: `5000000000 .` prints `705032704` (5000000000 − 4294967296).

### Stack notation

This manual describes each word's effect on the data stack as `( before -- after )`, with
the top of the stack on the right. `( a b -- c )` means the word takes `b` (top) and `a`,
and leaves `c`. The effect on the float stack is written after `F:`, so `f>s` is
`( F: r -- ) ( -- n )`: it takes a float and leaves an integer.

| Symbol | Meaning |
|---|---|
| `n` | signed number (−2147483648..2147483647) |
| `u` | unsigned number (0..4294967295) |
| `d`, `ud` | double number, two cells: the low cell, then the high cell on top |
| `x` | any cell |
| `r` | floating-point number, on the float stack |
| `f` | flag: 0 = false, −1 = true (any non-zero counts as true) |
| `c` | character or byte (0..255) |
| `a` | byte address |
| `xt` | execution token (address of a word's code) |
| `h` | header address of a dictionary entry |

### Errors

| Message | Cause | What happens |
|---|---|---|
| `name ?` | word not found and not a number | stacks cleared, back to interpreting |
| ` stack underflow` | a word took more items than were on the stack | stacks cleared |
| ` stack overflow` | more than 20 items on the data stack | stacks cleared |
| ` float stack underflow` | a word took more floats than were on the float stack | stacks cleared |
| ` float stack overflow` | more than 20 items on the float stack | stacks cleared |
| ` bad led` | `led-on`, `led-off`, `led-toggle` or `led-mask` got a number outside 0..3 (section 16.10) | stacks cleared |
| ` bad pin` | a pin word got a number that is not a shield pin (section 16.11) | stacks cleared |
| ` bad channel` | `adc@`, `mv@` or `volts@` got a channel above 8 (section 16.12), or a PWM word a channel above 3 | stacks cleared |
| ` bad frequency` | `pwm-hz` got 0, or `pwm-khz` a number outside 1..25000 (section 16.13) | stacks cleared |
| ` too long` | a duration or period, a double number, is too large (section 16.14) | stacks cleared |

After an error, Forth discards the rest of the line, clears the data stack and the float
stack, and returns to interpreting. If the error happened inside a colon definition, that
definition stays unfinished and hidden. It cannot be called, but it still occupies memory.

The stack check runs after each word typed at the terminal, not inside definitions, and
checks both stacks. A word that pushes more than 28 items wraps the stack pointer around,
and this is reported as underflow.

## How the Forth system works

Each Forth core is a CPU of its own in the FPGA, running a kernel written in Forth; the ARM loads the kernel into each core and carries both terminals. This chapter shows the pieces, the CPU, the memory and the dictionary.

### The pieces

```
 IDE / terminal ── USB-UART ── ARM ──── AXI ──┬─ HF32 core 0 ─┬─ 128 KB RAM each: kernel + your words
   4,000,000 baud                             ├─ HF32 core 1 ─┘  32-byte receive and send FIFOs
                                              ├─ shared: 4 KB memory, mailboxes, 8 locks
                                              ├─ I/O: LEDs, buttons, switches, ms and µs counters,
                                              │       36 shield pins, PWM, UART, SPI, I2C, DDS, tone
                                              ├─ XADC: 9 analog inputs, temperature, supplies
                                              ├─ pattern generator: 16 Pmod channels, 5 ns steps
                                              └─ hybrid link ── the analog machine (200 MHz)
```

Each core runs at 50 MHz with its multiplier and floating-point unit. The ARM takes the analog
machine's messages out of the bytes from the PC (they start with 0xA5) and passes everything
else to the Forth core the input points at; its answers and the cores' output go back over the
same port.

| Part | File |
|---|---|
| HF32 CPU | `forth/rtl/hf32_cpu.v` |
| Multi-cycle unit: multiplier and floating-point unit | `forth/rtl/hf32_mcu.v` |
| A core's RAM, FIFOs, I/O, shield pins, AXI interface | `forth/rtl/forth_system.v`, `forth/rtl/fifo.v` |
| XADC results from the analog machine's converter | `forth/rtl/xadc_rx.v` |
| Pattern generator, on its own 200 MHz clock | `forth/rtl/patgen.v` |
| Forth kernel, written in Forth | `forth/forth/kernel.fs` |
| Cross-compiler and simulator | `forth/tools/hf32.py` |
| ARM program: loader, terminals, service requests, the analog machine's messages | `hybrid/sw/src/main.c`, `link.c`, `analog.c`, `flash.c` |
| The FPGA's top level, both machines | `hybrid/build_hw.tcl`, `hybrid/rtl/fanahcom_glue.v` |
| The Forth window | `forth/app/src` |

### The HF32 CPU

- **32-bit cells.** Numbers, addresses and flags are all 32 bits.
- **Three stacks in hardware**, 32 entries each. The **data stack** holds parameters. Its
  top (T) is a register, and the item below it (N) is directly available, so `+`, `swap`
  or `over` each take one clock. The **return stack** holds return addresses, loop
  indices and items moved there with `>r`. The **float stack** holds floating-point
  numbers; like the data stack, its top (FT) is a register and the item below it (FN) is
  directly available.
- **One instruction per clock** at 50 MHz, so about 50 million primitives per second.
- **A multi-cycle unit** does the multiply and the floating-point operations. The CPU waits
  while it works, so these instructions take a few clocks:

| Operation | Clocks |
|---|---|
| `*`, and the high cell of `um*` | 3 |
| `f+`, `f-` | 6 |
| `f*` | 5 |
| `f/`, `fsqrt` | 31 |
| `s>f` | 4 |
| `f>s`, `ftrunc` | 2 |

- **Five instruction types:** literal (push a number 0..2147483647), jump, conditional
  jump, call, and ALU. A single ALU instruction can also move all three stack pointers,
  store to memory (a cell, a byte or the top float) and return from a subroutine. Every
  instruction is 32 bits, one cell.
- **Fast calls and returns:** a call takes one clock. A return is usually merged into the
  last instruction of a word for free.

The instruction encoding is in `forth/docs/design.md`.

### Memory map

| Address | Content |
|---|---|
| `$00000` | jump to `cold` (start-up) |
| `$00004`–`$09003` | the kernel: about 400 words with their headers, variables and buffers, among them the name table `names` (8 KB at `$060C0`) (about 36 KB) |
| `$09004`–`$1FFFF` | free for your definitions (about 92 KB). `here` shows the next free byte |
| `$20000`–`$FFFFF` | the RAM again, repeated every 128 KB |
| `$100000`–`$1001AB` | I/O registers (see below) |

Cells are stored little-endian, low byte first. Cell addresses must be multiples of 4: `@`
and `!` ignore bits 0 and 1. There is no check for a full dictionary. Writing past `$1FFFF`
wraps around and overwrites the kernel.

The I/O registers can also be read and written directly with `@` and `!`. Register k is at
`$100000` + 4k; only address bits 8..2 select it, so the registers repeat further up.

| Address | Read | Write |
|---|---|---|
| `$100000` | next received character (removes it from the receive FIFO) | send a character |
| `$100004` | bit 0 = a character has arrived, bit 1 = room to send | – |
| `$100008` | LD0..LD3 | LD0..LD3 |
| `$10000C` | bits 0..3 = BTN0..BTN3, bits 4..5 = SW0..SW1 | – |
| `$100010` | RGB LEDs, see `rgb!` | RGB LEDs |
| `$100014` | millisecond counter, 32 bits | – |
| `$100018` | microsecond counter, 32 bits | – |
| `$100020`, `$100030`, `$100040` | shield port 0, 1, 2: pin levels | – |
| `$100024`, `$100034`, `$100044` | port 0, 1, 2: output latch | output latch |
| `$100028`, `$100038`, `$100048` | port 0, 1, 2: direction, 1 = output | direction |
| `$100080`–`$1000FC` | XADC registers 0..31 (`xadc@`) | – |
| `$100100`–`$10013C` | PWM channels 0..3 (section 16.13) | PWM registers |
| `$100180`–`$1001A8` | pattern generator (section 16.14) | pattern generator |
| `$100200`–`$10021C` | UART 0 and 1, 16 bytes each (section 16.16) | serial interfaces |
| `$100220`–`$10025C` | SPI masters 0 and 1, 32 bytes each (section 16.16) | serial interfaces |
| `$100260`–`$100268` | I2C master (section 16.16) | serial interfaces |
| `$100280`–`$100284` | DDS (section 16.17) | DDS |
| `$1002A0`–`$1002AC` | tone generator (section 16.17) | tone generator |
| `$1002C0`–`$1002D4` | the hybrid link to the analog machine (section 16.26) | the hybrid link |
| `$101000`–`$101FFF` | the shared memory (section 16.25) | the shared memory |

Sections 16.11, 16.12, 16.13 and 16.14 explain the ports, the XADC registers, the PWM registers and
the pattern generator's.

### Dictionary entries

Every word has a header followed by its code:

```
h:      link     cell: address of the previous header (0 ends the list)
h+4:    count    byte: bits 0..4 = name length, bit 5 = inline, bit 6 = hidden,
                       bit 7 = immediate
h+5:    name     the name's characters, padded to a multiple of 4
xt:     code     HF32 instructions
```

`latest` holds the address of the newest header. Searching starts there and follows the
links backwards, so a new definition with an existing name replaces the old one for
everything compiled afterwards.

- **Immediate** words run even while compiling. Examples: `if`, `;`, `."`.
- **Hidden** marks a word whose definition isn't finished yet, so it can't be found.
- **Inline** words are copied into new definitions instead of being called. The
  primitives `dup`, `+`, `@` and others are single instructions. The return-stack words
  `>r`, `r>`, `r@`, `i` and `unloop` *must* be inline: as subroutines they would
  disturb their own return address.

### What a colon definition compiles to

`: name ... ;` lays down a header and then, word by word:

| In the source | Compiled as |
|---|---|
| a primitive (`dup`, `+`, `!`, `>r`, `f+`, ...) | its instruction(s), copied inline |
| any other word | one call instruction |
| a number 0..2147483647 | one literal instruction |
| any other number | a literal and an `invert` instruction |
| a float | its 32 bits as a number (above), then a `bits>f` instruction |
| `if` / `while` / `until` | a conditional jump |
| `else` / `again` / `repeat` | a jump |
| `do` | `swap >r >r`, inline |
| `loop` / `+loop` | a call to `(loop)` / `(+loop)`, a conditional jump back, then `unloop` |
| `." text"` | a call to `(.")` followed by the text |
| `;` | a return instruction |

Example: `: square dup * ;` compiles to three instructions, 12 bytes: `dup`, `*`, return.
`: half 0.5e f* ;` compiles to four: the literal `$3F000000`, `bits>f`, `f*`, return.

The cross-compiler that builds the kernel also merges a word's final return into the last
instruction when that is free, and turns a final call into a jump. Definitions typed at the
terminal don't get these two optimizations.

### Start-up

After the ARM releases the HF32 from reset, the CPU starts at address 0, which jumps to
`cold`. `cold` sets `base` to 10 and `precision` to 7, prints the banner, switches LD0 on
and enters `quit`, the interpreter loop. `quit` copies the data stack and the float stack
for the Forth window's stack views (`snap`), reads a line (`accept-line`), interprets it
(`interpret`), prints ` ok`, and repeats.

### The saved program (autostart)

Each core can keep one Forth source in the flash (from the Forth window, section 13.8). With autostart on,
the ARM feeds it to that core right after `cold`, at power-up and at every restart, exactly as if it were typed:
the definitions are compiled and the commands run. The kernel itself is never changed, so
a faulty source cannot break the start for good:

- **Hold BTN3 while switching the board on** (until the prompt appears, about a second):
  the saved source is skipped and Forth starts with the bare kernel. The same holds at a
  restart or Ctrl-R; the Forth window also offers *Restart clean*, which skips it.
- A source that never returns to the prompt (`begin again`, waiting for `key`) blocks all
  further input; restart without autostart, then fix or erase the saved source.

At most 65,520 bytes can be saved; lines end in CR. While the flash is written (up to about
3 s) Forth's output waits.

Each source is kept in a 64 KB flash sector of its own, core 0's at `0xE00000` and core 1's at
`0xE10000`, behind a 16-byte header that starts with the magic `HF32` (`forth/docs/Protocol.md`).
At power-up the startup patch of the analog machine comes first, so a saved source that runs the
machine finds its names.

## Word reference

The kernel has about 400 words, the same on both cores. Section 16.24 lists the internal ones,
which mainly serve the interpreter, the compiler and the floating-point words; the analog
machine's words and line in and out are in sections 16.26 and 16.27. Where a word differs from standard
Forth, its entry says so.

### Data stack

| Word | Stack | Description |
|---|---|---|
| `dup` | `( x -- x x )` | Copy the top item. |
| `drop` | `( x -- )` | Remove the top item. |
| `swap` | `( x1 x2 -- x2 x1 )` | Exchange the top two items. |
| `over` | `( x1 x2 -- x1 x2 x1 )` | Copy the second item to the top. |
| `nip` | `( x1 x2 -- x2 )` | Remove the second item. |
| `tuck` | `( x1 x2 -- x2 x1 x2 )` | Copy the top item below the second. |
| `rot` | `( x1 x2 x3 -- x2 x3 x1 )` | Rotate the third item to the top. |
| `-rot` | `( x1 x2 x3 -- x3 x1 x2 )` | Rotate the top item to third place. |
| `2dup` | `( x1 x2 -- x1 x2 x1 x2 )` | Copy the top two items. |
| `2drop` | `( x1 x2 -- )` | Remove the top two items. |
| `?dup` | `( x -- x x \| 0 )` | Copy the top item only if it is not zero. |
| `depth` | `( -- n )` | Number of items on the data stack, before `depth` itself pushes. |
| `.s` | `( -- )` | Show the stack without changing it: `<3> 1 2 3`, with the depth and the top on the right. |

```
1 2 3 rot .s <3> 2 3 1  ok
```

### Return stack

The return stack holds return addresses and, inside `do` loops, the loop index and limit.
You can use it for temporary storage within one definition, but every `>r` needs a
matching `r>` before the word ends or leaves a loop.

| Word | Stack | Description |
|---|---|---|
| `>r` | `( x -- )  R: ( -- x )` | Move the top item to the return stack. |
| `r>` | `( -- x )  R: ( x -- )` | Move the top of the return stack back. |
| `r@` | `( -- x )  R: ( x -- x )` | Copy the top of the return stack. |

These three are inline. They work inside definitions; typed directly at the terminal
they would corrupt the interpreter's own return address.

### Arithmetic

All integer arithmetic is on 32 bits and wraps around without warning. For floating-point
arithmetic, see section 16.15.

| Word | Stack | Description |
|---|---|---|
| `+` | `( n1 n2 -- n3 )` | Sum. |
| `-` | `( n1 n2 -- n3 )` | Difference n1 − n2. |
| `*` | `( n1 n2 -- n3 )` | Product, low 32 bits; one instruction (hardware multiplier, 3 clocks). |
| `/` | `( n1 n2 -- n3 )` | Quotient, rounded toward zero: `-7 2 /` gives −3. |
| `mod` | `( n1 n2 -- n3 )` | Remainder, with the sign of n1: `-7 2 mod` gives −1. |
| `/mod` | `( n1 n2 -- rem quot )` | Remainder and quotient (symmetric division). |
| `u/mod` | `( u1 u2 -- rem quot )` | Unsigned division: `-7 2 u/mod` gives 1 2147483644. |
| `*/` | `( n1 n2 n3 -- n4 )` | n1 × n2 / n3 with a 64-bit intermediate product, so the product may exceed 32 bits: `100000 100000 1000 */` gives 10000000. Rounds toward zero. |
| `um*` | `( u1 u2 -- ud )` | Full 64-bit unsigned product as two cells, the high cell on top: `-1 -1 um*` gives 1 −2 (4294967294). |
| `um/mod` | `( ud u -- rem quot )` | Divide a 64-bit unsigned number by u. The quotient must fit in 32 bits (high cell < u). |
| `(um/mod)` | `( ud u -- quot )` | The divide instruction itself: the quotient; the remainder stays in the divider for `(urem)`. |
| `(urem)` | `( -- rem )` | The remainder of the last `(um/mod)`. Use it directly after it. |
| `s>d` | `( n -- d )` | Extend a number to a double number with the same value: `-5 s>d` gives −5 −1. |
| `dnegate` | `( d -- -d )` | Change the sign of a double number. |
| `1+` | `( n -- n+1 )` | Add one. |
| `1-` | `( n -- n-1 )` | Subtract one. |
| `2*` | `( n -- n*2 )` | Double. |
| `2/` | `( n -- n/2 )` | Arithmetic shift right; keeps the sign (`-8 2/` gives −4). |
| `negate` | `( n -- -n )` | Change the sign. |
| `abs` | `( n -- u )` | Absolute value. `-2147483648 abs` stays −2147483648 (as u: 2147483648). |
| `min` | `( n1 n2 -- n )` | Smaller of two signed numbers. |
| `max` | `( n1 n2 -- n )` | Larger of two signed numbers. |

Division is done by the hardware divider: `u/mod` and `um/mod` take 21 and 19 clocks
(0.4 µs). Division by zero gives no error: `u/mod` then returns −1 as the quotient and the
dividend as the remainder. `*/` and `um/mod` give a meaningless result if the quotient
doesn't fit in 32 bits (the same result as on the single-core firmware 3.x).

`*/` is the usual way to scale with fractions: `x 3320 4096 */` multiplies x by
3320/4096 without losing the high bits of the product. `um*` gets its high cell from a
dedicated CPU instruction (the high half of the hardware multiplier).

**Double numbers.** A double number takes two cells, the high cell on top. For `um*`,
`um/mod`, `s>d`, `dnegate`, `d>f` and `f>d` its value is low + high × 2^32, 64 bits. The
duration and period words of sections 16.13 and 16.14 read a double ( lo hi ) as
lo + hi × 65536 instead, as the 16-bit ZYNQ-FORTH did; see `d>ticks` in section 16.14.

### Logic and shifts

| Word | Stack | Description |
|---|---|---|
| `and` | `( x1 x2 -- x3 )` | Bitwise AND. |
| `or` | `( x1 x2 -- x3 )` | Bitwise OR. |
| `xor` | `( x1 x2 -- x3 )` | Bitwise exclusive OR. |
| `invert` | `( x -- ~x )` | Invert all bits. Also turns a true flag into false and back. |
| `lshift` | `( x u -- x' )` | Shift left by u bits; u ≥ 32 gives 0. |
| `rshift` | `( x u -- x' )` | Logical shift right by u bits (fills with 0); u ≥ 32 gives 0. |
| `arshift` | `( x u -- x' )` | Arithmetic shift right by u bits (fills with the sign bit): `-8 2 arshift` gives −2, while `-8 2 rshift` gives 1073741822. |

### Comparison

The comparison words return −1 (true) or 0 (false). `if`, `until` and `while` treat any
non-zero value as true.

| Word | Stack | Description |
|---|---|---|
| `=` | `( x1 x2 -- f )` | Equal. |
| `<>` | `( x1 x2 -- f )` | Not equal. |
| `<` | `( n1 n2 -- f )` | n1 less than n2, signed. |
| `>` | `( n1 n2 -- f )` | n1 greater than n2, signed. |
| `u<` | `( u1 u2 -- f )` | Less than, unsigned: `-1 1 u<` is false. |
| `u>` | `( u1 u2 -- f )` | Greater than, unsigned. |
| `0=` | `( x -- f )` | x is zero; also a logical NOT. |
| `0<>` | `( x -- f )` | x is not zero. |
| `0<` | `( n -- f )` | n is negative. |
| `0>` | `( n -- f )` | n is positive. |
| `within` | `( n lo hi -- f )` | lo ≤ n < hi; works for signed and unsigned ranges. |

### Memory

| Word | Stack | Description |
|---|---|---|
| `@` | `( a -- x )` | Fetch the cell at a (bits 0 and 1 of a ignored). |
| `!` | `( x a -- )` | Store x at a. |
| `c@` | `( a -- c )` | Fetch the byte at a. |
| `c!` | `( c a -- )` | Store the low byte of c at a. |
| `+!` | `( n a -- )` | Add n to the cell at a. |
| `?` | `( a -- )` | Print the cell at a, like `@ .`. |
| `cells` | `( n -- n*4 )` | Size of n cells in bytes. |
| `cell+` | `( a -- a+4 )` | Address of the next cell. |
| `aligned` | `( a -- a' )` | Round a up to a multiple of 4. |
| `cmove` | `( a1 a2 u -- )` | Copy u bytes from a1 to a2, lowest address first. |
| `fill` | `( a u c -- )` | Store the byte c in u bytes from a: `buf 8 32 fill` fills 8 bytes with spaces. |

Floats are stored with `f@` and `f!` (section 16.15).

```
variable x  5 x !  3 x +!  x ? 8  ok
```

### Dictionary space

New definitions and data are added at `here`, the next free byte.

| Word | Stack | Description |
|---|---|---|
| `here` | `( -- a )` | Address of the next free byte. |
| `allot` | `( n -- )` | Reserve n bytes at `here` (a negative n gives memory back). |
| `align` | `( -- )` | Round `here` up to a multiple of 4. |
| `,` | `( x -- )` | Align, store x at `here`, advance by one cell. |
| `c,` | `( c -- )` | Store a byte at `here`, advance by one byte. |

```
create table 1 , 2 , 4 , 8 ,
table 2 cells + ? 4  ok
```

### Terminal input and output

| Word | Stack | Description |
|---|---|---|
| `key` | `( -- c )` | Wait for a character from the terminal. |
| `key?` | `( -- f )` | True if a character is waiting (does not take it). |
| `emit` | `( c -- )` | Send a character (waits while the send FIFO is full). |
| `cr` | `( -- )` | New line (sends CR and LF). |
| `space` | `( -- )` | Send one space. |
| `spaces` | `( n -- )` | Send n spaces (nothing for n ≤ 0). |
| `zeros` | `( n -- )` | Send n zeros, the character `0` (nothing for n ≤ 0); used by `f.`. |
| `type` | `( a u -- )` | Send u characters starting at a. |
| `.` | `( n -- )` | Print a signed number in the current base, then a space. |
| `u.` | `( u -- )` | Print an unsigned number, then a space: `-1 u.` gives 4294967295. |
| `." text"` | `( -- )` | Compile only: print `text` when the definition runs. |
| `.( text)` | `( -- )` | Print `text` immediately, in a definition or at the terminal. |

Digits above 9 print as capital letters: `hex 255 .` gives `FF`.

```
: hello ." Hello, Arty!" cr ;
hello Hello, Arty!
 ok
```

### Number base

| Word | Stack | Description |
|---|---|---|
| `base` | `( -- a )` | Variable holding the base for number input and output (2..36). |
| `hex` | `( -- )` | Set the base to 16. |
| `decimal` | `( -- )` | Set the base to 10. |

`5 2 base ! . decimal` prints 5 in binary: `101`. The base applies to input as well,
so the 5 has to be typed before switching. After `2 base !`, typing `5` gives `5 ?`.
An error doesn't reset `base`; type `decimal` to get back.

Floats belong to base 10: float literals are only read while `base` is 10 (after `hex`,
`1.5` gives `1.5 ?`), and the float output words print digits and exponent in decimal
whatever the base is.

### Board I/O

*Arty Z7-20 and PYNQ-Z2 only, except `ms`, `ms@` and `us@`: on the Teensy 4.1 and the Pico 2 W the words for the LEDs, buttons and switches run, but reach nothing.*

| Word | Stack | Description |
|---|---|---|
| `led!` | `( n -- )` | Set LD0..LD3 from bits 0..3 of n (1 = on). |
| `led@` | `( -- n )` | Read back the LED state. |
| `led-on` | `( n -- )` | Switch LED n (0..3, LD0..LD3) on; the other LEDs stay as they are. |
| `led-off` | `( n -- )` | Switch LED n (0..3) off; the other LEDs stay as they are. |
| `led-toggle` | `( n -- )` | Change LED n (0..3): on becomes off, off becomes on. |
| `led-mask` | `( n -- mask )` | The bit of LED n in `led!` (1 for LD0 … 8 for LD3); ` bad led` for n outside 0..3. |
| `btn@` | `( -- n )` | Buttons: bit 0 = BTN0 … bit 3 = BTN3, 1 = pressed. Debounced (sampled every 10 ms). |
| `sw@` | `( -- n )` | Switches: bit 0 = SW0, bit 1 = SW1, 1 = on. |
| `rgb!` | `( n -- )` | RGB LEDs: bits 0/1/2 = LD4 red/green/blue, bits 3/4/5 = LD5 red/green/blue. |
| `rgb@` | `( -- n )` | Read back the RGB LED state. |
| `ms` | `( n -- )` | Wait n milliseconds (0..2147483647). |
| `ms@` | `( -- u )` | Millisecond counter, 32 bits; wraps every 2^32 ms (about 49.7 days). |
| `us@` | `( -- u )` | Microsecond counter, 32 bits; wraps every 2^32 µs (about 71.6 minutes). |

`led!` sets all four LEDs at once; `led-on`, `led-off` and `led-toggle` change one LED and
leave the others as they are. The LED numbers are the board's labels LD0..LD3, the same as
the bit numbers of `led!`. The three words switch the LED in the hardware with a single store
(the LED change register, design.md 5.3), so both cores can change their own LEDs at the same
time and neither loses a change, which `led@ … or led!` on both cores could.

The RGB LEDs run at full brightness, which is very bright; there is no dimming.

Differences of counter readings stay right across a wrap-around, as long as the interval
is shorter than the wrap time: `us@ … us@ swap -` gives the microseconds in between.

```
5 led!            \ LD0 and LD2 on
1 led-on          \ LD1 on as well: LD0, LD1 and LD2 are lit
0 led-off         \ LD0 off: LD1 and LD2 stay
led@ .            \ prints 6
: blink3 10 0 do 3 led-toggle 200 ms loop ;   \ LD3 blinks 5 times, the others stay
btn@ .            \ hold BTN1 while pressing Enter: prints 2
9 rgb!            \ LD4 red, LD5 red
```

### Shield digital pins

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but reach no pin.*

The shield connector's digital pins are numbered like their labels on the board:

| Pin numbers | Shield label | Pull-up |
|---|---|---|
| 0..13 | IO0..IO13 (outer digital header) | yes |
| 14..19 | A0..A5, the analog pins used as digital pins | no |
| 26..41 | IO26..IO41 (inner digital header) | yes |
| 42, 43 | SCL, SDA (`pin-scl`, `pin-sda`), next to AREF | resistors on the board |
| 44..47 | the SPI header's MISO, MOSI, SCK, SS (`pin-miso`, `pin-mosi`, `pin-sck`, `pin-ss`) | yes |

Every pin is an **input after start-up** and after Ctrl-R. `output` makes it drive the
level of its output latch, which starts low. A pin that a PWM channel, a serial interface
or the DDS owns (sections 16.13, 16.16, 16.17) follows that peripheral instead.

With two cores, `output` also makes the pin this core's (owner 15, section 16.16, *Pin
owners*), and `input` gives it back. `output`, `input`, `high`, `low` and `toggle` refuse a
pin the other core owns with ` pin taken`; `pin@` reads any pin.

| Word | Stack | Description |
|---|---|---|
| `output` | `( pin -- )` | Make the pin an output. |
| `input` | `( pin -- )` | Make the pin an input again. |
| `high` | `( pin -- )` | Set the pin's output latch to 1 (3.3 V when it is an output). |
| `low` | `( pin -- )` | Set the output latch to 0. |
| `toggle` | `( pin -- )` | Invert the output latch. |
| `pin!` | `( f pin -- )` | `high` if f is true, otherwise `low`. |
| `pin@` | `( pin -- f )` | Read the level at the pin: true = high. Also works on outputs, where it reads back the driven level. |
| `pin` | `( n -- mask a )` | Bit mask and port address of pin n; ` bad pin` for numbers that are not shield pins. |
| `bset` | `( mask a -- )` | Set the mask bits in the cell at a (a general helper). |
| `bclr` | `( mask a -- )` | Clear the mask bits in the cell at a. |

`high` and `low` work on inputs too: they only set the latch. Setting the level first and
then calling `output` makes the pin start at that level without a short glitch.

```
13 output  13 high          \ IO13 to 3.3 V
13 pin@ . -1  ok
13 low  13 input            \ back to an input
2 pin@ . -1  ok             \ an open input with pull-up reads high
```

**Electrical.** The pins are **3.3 V only; they are not 5 V tolerant.** On the board,
each pin has a 200 Ω series resistor. Keep the current to a few mA, which is enough for an
LED with a resistor. IO0..IO13 and IO26..IO41 have weak pull-ups (tens of kΩ). An open
input reads high, and a button between the pin and GND needs no resistor. A0..A5 have no
pull-up, because a pull-up would shift the analog readings on the same pins. As inputs,
their divider to GND pulls them low.

**Speed.** `toggle`, `high`, `low` and `pin@` take about 1 µs each, so a loop of `toggle`
makes a square wave of a few hundred kHz. Each input is synchronized to the 50 MHz clock
through two flip-flops.

**Whole ports.** The pins are bits of three 16-bit ports. Pin n is bit n mod 16 of port
n / 16. Each port has three registers, cells whose low 16 bits are used: pin levels at
`$100020 + 16p`, the output latch at `$100024 + 16p`, and the direction at `$100028 + 16p`
(1 = output). Writing whole ports changes several pins at once:

```
255 $100028 !               \ IO0..IO7 as outputs
170 $100024 !               \ IO1, IO3, IO5, IO7 high, the others low
$100020 @ 255 and .         \ read IO0..IO7 at once
```

The 16-bit ZYNQ-FORTH had these registers at `$8010`..`$8024`. Sources that use the
pin words run unchanged; sources that use the register addresses need the new ones.

### Analog inputs

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but read no pin. The analog inputs of those boards belong to the analog machine: with an input A0 in the patch, `A0 @value` reads it.*

The Zynq contains the **XADC**, a 12-bit analog-to-digital converter. It measures nine
shield inputs, the chip temperature and six supply voltages. It runs continuously in the
background: each value is an average of 16 conversions and is refreshed about every
millisecond. Reading a value takes no waiting, but after the input has changed, the
reading needs a few milliseconds to settle: wait `10 ms` before reading.

| Channel | Shield pins | Input range | `mv@` returns |
|---|---|---|---|
| 0..5 | A0..A5 | 0..3.3 V to GND | 0..3319 mV |
| 6 | A6 (+) and A7 (−) | 0..1 V, A6 above A7 | 0..999 mV |
| 7 | A8 (+) and A9 (−) | 0..1 V | 0..999 mV |
| 8 | A10 (+) and A11 (−) | 0..1 V | 0..999 mV |

| Word | Stack | Description |
|---|---|---|
| `adc@` | `( ch -- u )` | Raw result of channel 0..8: 0..4095 for 0 to full scale. ` bad channel` for other numbers. |
| `mv@` | `( ch -- mv )` | The channel's voltage in millivolts at the shield pins. |
| `volts@` | `( ch -- ) ( F: -- v )` | The channel's voltage in volts, as a float on the float stack (section 16.15). ` bad channel` for numbers above 8. |
| `temp@` | `( -- n )` | Chip temperature in tenths of a degree Celsius: 452 means 45.2 °C. |
| `ftemp@` | `( F: -- celsius )` | Chip temperature in degrees Celsius, as a float. |
| `.temp` | `( -- )` | Print the chip temperature, for example `45.2 C`. |
| `supply@` | `( reg -- mv )` | A supply voltage in millivolts, from XADC register reg (table below). |
| `xadc@` | `( reg -- u )` | Raw 12-bit result of XADC status register reg (0..31). |
| `vaux` | `( -- a )` | Table of 9 bytes: the XADC auxiliary input of each channel (used by `adc@`). |

| reg | Supply | Nominal |
|---|---|---|
| 1 | VCCINT, FPGA logic core | 1000 mV |
| 2 | VCCAUX, FPGA auxiliary | 1800 mV |
| 6 | VCCBRAM, block RAM | 1000 mV |
| 13 | VCCPINT, ARM core | 1000 mV |
| 14 | VCCPAUX, ARM auxiliary | 1800 mV |
| 15 | VCCO_DDR, DDR3 memory interface | 1500 mV |

```
.temp 44.7 C  ok
0 mv@ . 5  ok               \ A0 open
1 supply@ . 2 supply@ . 15 supply@ . 1018 1801 1489  ok
ftemp@ f. 44.66434  ok
0 volts@ f. 0.005673828  ok
```

The readings shown in this section come from an Arty Z7-20 at room temperature. Your
values will differ slightly.

`volts@` and `ftemp@` work from the same raw results as `mv@` and `temp@`, but don't round
to whole millivolts or tenths of a degree: `volts@` gives the raw result × 3.32 V / 4096 on
A0..A5 and × 1 V / 4096 on the pairs. `ftemp@` uses the XADC's temperature formula,
raw × 503.975 / 4096 − 273.15, while `temp@` uses rounded constants, so the two can differ by
a few hundredths of a degree.

**A0..A5** pass through a 2.32 kΩ / 1 kΩ divider on the board, so 3.32 V at the pin gives
the converter's full 1 V. Voltages above 3.3 V read as 3319 mV. The divider loads the
signal with about 3.3 kΩ to GND, so a source with a high impedance reads too low.

**A6..A11** form three pairs and go to the converter without a divider. Each channel
measures the + pin against the − pin, from 0 to 1 V. For a single-ended signal, connect
the − pin to GND. Keep both pins between 0 and 1 V; a negative difference reads 0.

The A0..A5 pins are also digital pins 14..19 (section 16.11). Using one as an output drives
the analog input of the same pin, which is handy as a self-test:
`14 output 14 high 10 ms 0 mv@ .` prints about 3250 on A0. Make the pin an input again
(`14 input`) before you measure an external signal on it.

**Accuracy.** The converter is calibrated automatically. The divider's 1 % resistors
and the 200 Ω series resistors add an error of a few percent on A0..A5. An open A0..A5
input reads a few mV, an open A6..A11 pair about 15 mV. The temperature is the die
temperature, typically 10–20 °C above the room.

### PWM

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but reach no pin.*

Four PWM channels, 0..3, make square waves of variable frequency and duty cycle in the
FPGA, independently of Forth: once set, a channel runs on its own, also while Forth
computes or waits for input. Each channel drives **any shield digital pin** (section 16.11).

| Word | Stack | Description |
|---|---|---|
| `pwm-pin` | `( pin ch -- )` | Route channel ch to the pin and start it. The pin becomes an output driven by the channel; ` bad pin` for numbers that are not shield pins, ` pin taken` for a pin another channel or peripheral owns (section 16.16). |
| `pwm-off` | `( ch -- )` | Stop the channel and free its pin. The pin returns to its own latch and direction (an input after start-up). |
| `pwm-hz` | `( u ch -- )` | Frequency in Hz, 1..25000000. |
| `pwm-khz` | `( u ch -- )` | Frequency in kHz, 1..25000. |
| `pwm-duty` | `( permille ch -- )` | Duty cycle in ‰ (tenths of a percent), 0..1000: 0 is always low, 1000 always high; values outside are clamped. |
| `pwm-clocks` | `( ud ch -- )` | The period directly, in 50 MHz clocks (20 ns), as a double number: low cell, then high cell, read like a duration (`d>ticks`, section 16.14). At least 2: `100000 0 0 pwm-clocks` gives 500 Hz. |
| `pwm` | `( ch -- a )` | Register address of channel ch; ` bad channel` for ch above 3. |
| `ud/u` | `( ud u -- ud' )` | Unsigned 64-bit double divided by an unsigned single, giving a double quotient. |

The order does not matter: frequency, duty and pin can be set in any order and changed at
any time. **A change takes effect at the end of the running cycle,** so a pulse is never
cut short and the frequency or duty can be swept while the channel runs. After start-up,
and after a restart, every channel is off with frequency 25 MHz and duty 0.

```
1000 0 pwm-hz  250 0 pwm-duty  13 0 pwm-pin   \ IO13: 1 kHz, 25 % high
500 0 pwm-duty                                \ now 50 %
2 1 pwm-hz  100 1 pwm-duty  12 1 pwm-pin      \ IO12: 2 Hz, 50 ms pulses
0 pwm-off  1 pwm-off
```

**Resolution.** The period is counted in clocks of 20 ns, so a frequency is exact when
50,000,000 divided by it is a whole number; otherwise the period is rounded down. The duty
cycle is set in steps of 1/65536 of the period, and the pulse is a whole number of clocks:
at 1 kHz (50,000 clocks) the duty can be set to about 0.002 %, at 1 MHz (50 clocks) only
in steps of 2 %. For a fine duty cycle, keep the frequency well below 1 MHz.

Two channels on the same pin are combined (OR). The pin's level can be read with `pin@`
like any output; a loop of `pin@` samples the waveform about every 1.5 µs.

**Checking it without an instrument.** A0 is pin 14 and also analog channel 0, so a PWM
channel on pin 14 can be read back as a voltage: the converter's averaging shows the
duty cycle as a share of the 3.3 V level, with some scatter at high frequencies.

```
100 2 pwm-khz  14 2 pwm-pin
250 2 pwm-duty  20 ms  0 mv@ . 880  ok
750 2 pwm-duty  20 ms  0 mv@ . 2413  ok
1000 2 pwm-duty 20 ms  0 mv@ . 3250  ok
2 pwm-off
```

**Registers.** Channel c is at `$100100` + 16c:

| Address | Register |
|---|---|
| +0 | period, low 16 bits (taken when the high half is written) |
| +4 | period, high 16 bits; writing it sets the period in clocks |
| +8 | duty, in 1/65536 of the period; `$FFFF` = always high |
| +12 | bit 15 = on, bits 5..0 = pin number |

### Pattern generator

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but reach no pin.*

The pattern generator plays up to 4096 **steps** on **16 digital channels** in ticks of
**5 ns**, from its own 200 MHz clock. A step sets all 16 levels for a duration of 1 tick
(5 ns) up to 4,294,967,295 ticks (21.47 s) and says what happens after it: the next step,
a repeat, a jump, a wait for a trigger, or the end. Forth loads the steps and starts it;
from then on the generator runs on its own, also while Forth computes or waits for input.
The Forth window draws patterns as a timing diagram and loads them for you (section 13.6).

**Pinout.** The channels are on the two Pmod headers **JA** (channels 0..7) and **JB**
(channels 8..15). A Pmod header has two rows of six pins. Drawn as the headers look on
the board: 3.3 V (pins 6 and 12) and GND (pins 5 and 11) at the left, pin 1 at the right
end of the upper row. The board view in the Forth window shows them the same way (section 13.9):

```
          Pmod JA                               Pmod JB
 pin    6    5    4    3    2    1        6    5    4    3    2    1
      3V3  GND  CH3  CH2  CH1  CH0      3V3  GND  CH11 CH10 CH9  CH8
      3V3  GND  CH7  CH6  CH5  CH4      3V3  GND  CH15 CH14 CH13 CH12
 pin   12   11   10    9    8    7       12   11   10    9    8    7
```

| Channel | Pmod pin | FPGA pin | | Channel | Pmod pin | FPGA pin |
|---|---|---|---|---|---|---|
| 0 | JA1 | Y18 | | 8 | JB1 | W14 |
| 1 | JA2 | Y19 | | 9 | JB2 | Y14 |
| 2 | JA3 | Y16 | | 10 | JB3 | T11 |
| 3 | JA4 | Y17 | | 11 | JB4 | T10 |
| 4 | JA7 | U18 | | 12 | JB7 | V16 |
| 5 | JA8 | U19 | | 13 | JB8 | W16 |
| 6 | JA9 | W18 | | 14 | JB9 | V12 |
| 7 | JA10 | W19 | | 15 | JB10 | W13 |

The outputs are 3.3 V CMOS (8 mA, fast edges). All channels change on the same clock edge.
A channel that is not **enabled** is not driven (high impedance), and so are all channels
after power-up and after every start of Forth. JA and JB are the board's fast Pmod headers:
their pins have no series resistors, so **an output is not protected against a short**.
Do not connect an output to GND, 3.3 V or another output. For edges of a few ns, keep the
wires short and use the GND pin of the same header.

**Words.** Durations are double numbers in ticks (low cell, then high cell), which the
first three words make from times. They stay below 2^32 ticks (21.47 s), so with these
words the high cell is always 0; it is there so that sources written for the 16-bit
ZYNQ-FORTH, whose double numbers have 16-bit halves, keep working:

| Word | Stack | Description |
|---|---|---|
| `ns` | `( u -- d )` | u nanoseconds in ticks, rounded down to 5 ns: `100 ns` = 20 ticks. |
| `us` | `( u -- d )` | u microseconds: u × 200 ticks; u up to 21474836, larger gives ` too long`. |
| `msec` | `( u -- d )` | u milliseconds: u × 200,000 ticks; u up to 21474, larger gives ` too long`. Not `ms`: that word waits (section 16.10). |
| `d>ticks` | `( d -- u )` | The ticks of a duration ( lo hi ): lo when hi is 0, otherwise lo + hi × 65536, the 16-bit style; ` too long` when lo or hi is above 65535 then. The step and PWM words use it; `us` and `msec` refuse 2^32 ticks and more themselves (`(dur)`), so their doubles never get the 16-bit reading. |
| `pg-at` | `( step -- )` | The step the next step word stores, 0..4095. |
| `pg-step` | `( levels d -- )` | Store a step: the levels (channel n = bit n) for d ticks, then the next step. |
| `pg-loop` | `( levels d target count -- )` | Store the last step of a repeat: after it, go back to step *target* until the steps *target*..this one have run *count* times in all; 0 = forever. |
| `pg-jump` | `( levels d target -- )` | Store a step that continues at step *target* after it. |
| `pg-wait` | `( levels d -- )` | Store a wait step: it shows its levels, waits for the trigger, then holds them for d ticks. |
| `pg-end` | `( levels -- )` | Store the end: the generator stops with these levels on the pins. |
| `pg-start` | `( -- )` | Play from step 0 (also while playing: start again). |
| `pg-stop` | `( -- )` | Stop; the enabled channels go to their idle levels. |
| `pg-trig` | `( -- )` | The software trigger: a waiting step goes on. |
| `pg-enable` | `( mask -- )` | Which channels the generator drives (bit n = channel n). |
| `pg-idle` | `( levels -- )` | The levels while stopped. |
| `pg-trigger` | `( source edge -- )` | What wait steps wait for. Source: a shield pin 0..41, 48..51 for BTN0..BTN3, 63 for the software trigger only. Edge: 1 rising, 2 falling, 3 both. `pg-trig` works with any source. |
| `pg-status` | `( -- u )` | The status bits, below. |
| `pg-pc` | `( -- step )` | The step playing now. |
| `pg-out@` | `( -- levels )` | The levels on the channels now. |
| `pg-sync` | `( -- )` | Wait until the generator has taken the last command or setting (about 0.1 µs). The words above that command or set it do this themselves. |

The step words refuse to store while a pattern plays: ` pattern running`, then the line
is abandoned. `pg-stop` first. The generator keeps its steps until power-off, also over a
restart of Forth (which stops it and makes all channels undriven).

**Repeats.** `pg-loop` marks the **last** step of a repeated block; the block runs from
*target* to it. A repeat needs no "begin" step, and repeats may **nest up to four deep**, as
long as they end on different steps. A fifth nested repeat does not repeat; status bit 5
shows it.

```
\ a 1 MHz clock on channel 0, a marker on channel 1 every 1000 cycles
pg-stop  3 pg-enable  0 pg-idle  0 pg-at
1 500 ns pg-step              \ 0: clock high
0 500 ns 0 999 pg-loop        \ 1: clock low; steps 0-1 play 999 times
3 500 ns pg-step              \ 2: clock and marker high
0 500 ns 0 pg-jump            \ 3: low; back to step 0, forever
pg-start
```

```
\ BTN0 starts a burst of 8 pulses on channel 0 inside a frame on channel 1
pg-stop  3 pg-enable  0 pg-idle  48 1 pg-trigger  0 pg-at
0 1 us pg-wait                \ 0: wait for BTN0, then 1 us low
3 500 ns pg-step              \ 1: clock and frame high
2 500 ns 1 8 pg-loop          \ 2: clock low; steps 1-2 play 8 times
0 2 us 0 pg-jump              \ 3: 2 us low, then wait again
pg-start
```

**Status.** `pg-status` returns:

| Bit | Value | Meaning |
|---|---|---|
| 0 | 1 | playing (also while waiting) |
| 1 | 2 | waiting for the trigger |
| 2 | 4 | ended (at a `pg-end` step) |
| 3 | 8 | a step word was refused because a pattern played (cleared by `pg-start`, `pg-stop`) |
| 4 | 16 | a step ran late (below; cleared by `pg-start`) |
| 5 | 32 | repeats nested more than four deep (cleared by `pg-start`, `pg-stop`) |
| 6 | 64 | busy: a command has not reached the generator yet |

**Timing.** Every step lasts exactly its duration, also many 5 ns steps in a row. The
generator reads its steps ahead into a 16-step buffer, one step per tick, but each jump or
repeat costs it one tick, which it makes up during longer steps. So one rule applies to
anything that repeats for long: **one pass must last at least one tick more than it has
steps**. A repeat of two 5 ns steps cannot keep up; one 5 ns step and one 10 ns step can. If
the generator falls behind, the step playing is stretched by a tick (its levels stay right)
and status bit 4 is set. The Forth window warns about such repeats before loading.

`pg-start` plays the first step about 0.1 µs later; until then the pins show the idle
levels. A trigger edge is seen 10 to 15 ns after it happens (the input is synchronized to
the 200 MHz clock), then the wait step's duration runs. Edges that come while no step is
waiting are ignored. With nothing connected, shield inputs read 1 (pull-ups), so a pin
trigger on the rising edge needs a signal.

**Checking it without an instrument.** `pg-out@`, `pg-pc` and the board view (section
13.9) show slow patterns live. The millisecond timer measures long ones:

```
: run-time ( -- ms ) ms@ pg-start begin pg-status 4 and until ms@ swap - ;
pg-stop 0 pg-at  1 1000 msec pg-step  0 pg-end  run-time .   \ 1000
```

**Registers.** At `$100180`, register r at `$100180` + 4r; the words above use them.
Details in [PatternGenerator.md](PatternGenerator.md).

| Address | Read | Write |
|---|---|---|
| `$100180` | status | bit 0 start, bit 1 stop, bit 2 software trigger |
| `$100184` | step playing | where the next step is stored |
| `$100188` | levels now | the step's levels |
| `$10018C`, `$100190` | | the step's duration, low and high 16 bits |
| `$100194` | | operation (bits 15..12: 0 step, 1 repeat, 2 jump, 3 wait, 4 end) and target step (bits 11..0) |
| `$100198` | | the repeat count; writing it stores the step and moves to the next |
| `$10019C` | enable mask | enable mask |
| `$1001A0` | idle levels | idle levels |
| `$1001A4` | trigger | trigger: bits 5..0 source, bits 9..8 edge |
| `$1001A8` | where the next step goes | – |

### Floating point

The HF32 computes with **IEEE 754 single-precision** floats in hardware: 32-bit numbers
with about 7 significant decimal digits, from about 1.2 × 10^-38 to 3.4 × 10^38 in
magnitude. Floats have a **float stack** of their own, separate from the data stack, as in
Forth 2012: `2e fsqrt` leaves 1.414214 on the float stack and nothing on the data stack.
Like the data stack, the float stack has 32 entries; at the terminal it holds at most 20
(section 14.4), and an error or `abort` empties it. Stack effects on the float stack are
written after `F:` (section 14.3).

**Float literals.** A word that is neither in the dictionary nor an integer is read as a
float if it has an optional sign, digits with at most one decimal point, and an optional
exponent: `E` or `e`, an optional sign and digits. It needs at least one digit, and either
the decimal point or the exponent.

| Input | Value |
|---|---|
| `1.5` | 1.5 |
| `-2e3` | −2000 |
| `1e` | 1 (the digits of the exponent may be left out) |
| `.5e-2` | 0.005 |
| `3.` | 3 |
| `1E10` | 10000000000 |

- Integers are tried first: `3` is the integer 3 on the data stack, `3.` and `3e` are floats.
- Float literals are read only while `base` is 10.
- The literal is rounded to the nearest float. Up to 9 significant digits are used; further
  digits are ignored. A value too large for a float becomes infinity, and one below
  1.2 × 10^-38 becomes 0.
- In a definition, a literal is compiled; the conversion happens only once, when the
  definition is compiled.

**Float stack**

| Word | Stack | Description |
|---|---|---|
| `fdup` | `( F: r -- r r )` | Copy the top float. |
| `fdrop` | `( F: r -- )` | Remove the top float. |
| `fswap` | `( F: r1 r2 -- r2 r1 )` | Exchange the top two floats. |
| `fover` | `( F: r1 r2 -- r1 r2 r1 )` | Copy the second float to the top. |
| `frot` | `( F: r1 r2 r3 -- r2 r3 r1 )` | Rotate the third float to the top. |
| `fnip` | `( F: r1 r2 -- r2 )` | Remove the second float. |
| `fdepth` | `( -- n )` | Number of floats on the float stack. |
| `f.s` | `( -- )` | Show the float stack without changing it, like `.s`: `<3> 1. 2.5 3.`. |

**Arithmetic.** The first five are single instructions of the floating-point unit; the
clocks they take are in section 15.2.

| Word | Stack | Description |
|---|---|---|
| `f+` | `( F: r1 r2 -- r3 )` | Sum. |
| `f-` | `( F: r1 r2 -- r3 )` | Difference r1 − r2. |
| `f*` | `( F: r1 r2 -- r3 )` | Product. |
| `f/` | `( F: r1 r2 -- r3 )` | Quotient r1 / r2. |
| `fsqrt` | `( F: r -- r' )` | Square root; NaN for a negative r. |
| `fnegate` | `( F: r -- -r )` | Change the sign. |
| `fabs` | `( F: r -- r' )` | Absolute value. |
| `fmin` | `( F: r1 r2 -- r3 )` | The smaller of the two. |
| `fmax` | `( F: r1 r2 -- r3 )` | The larger of the two. |
| `ftrunc` | `( F: r -- r' )` | Round toward zero to a whole number: `-2.7e ftrunc` gives −2. |
| `floor` | `( F: r -- r' )` | Round toward minus infinity: `-2.5e floor` gives −3. |
| `fround` | `( F: r -- r' )` | Round to the nearest whole number, halves to the even one: `2.5e fround` gives 2, `3.5e fround` 4. |

**Comparison.** These take floats from the float stack and leave a flag on the data stack.
A comparison with a NaN is always false, and −0 equals 0.

| Word | Stack | Description |
|---|---|---|
| `f<` | `( F: r1 r2 -- ) ( -- f )` | r1 less than r2. |
| `f=` | `( F: r1 r2 -- ) ( -- f )` | r1 equal to r2. `fdup f=` is false only for a NaN. |
| `f>` | `( F: r1 r2 -- ) ( -- f )` | r1 greater than r2. |
| `f0<` | `( F: r -- ) ( -- f )` | r is negative. |
| `f0=` | `( F: r -- ) ( -- f )` | r is zero. |
| `f0>` | `( F: r -- ) ( -- f )` | r is positive. |

**Conversion** between the two stacks:

| Word | Stack | Description |
|---|---|---|
| `s>f` | `( n -- ) ( F: -- r )` | Integer to float; exact up to 2^24 (16777216), rounded above. |
| `f>s` | `( F: r -- ) ( -- n )` | Float to integer, toward zero: `-3.99e f>s` gives −3. Values beyond the integer range give −2147483648 or 2147483647; NaN gives 0. |
| `u>f` | `( u -- ) ( F: -- r )` | Unsigned integer to float: `-1 u>f` gives 4.294967E9. |
| `f>u` | `( F: r -- ) ( -- u )` | Float to unsigned integer, toward zero, for 0 ≤ r < 2^32; a negative r gives 0. |
| `d>f` | `( d -- ) ( F: -- r )` | Double number (64 bits, section 16.3) to float. |
| `f>d` | `( F: r -- ) ( -- d )` | Float to double number, toward zero, for \|r\| < 2^63: `1e15 f>d` gives −1543503872 232830. |
| `f>bits` | `( F: r -- ) ( -- x )` | The float's 32 bits, unchanged: `1e f>bits hex u.` gives `3F800000`. |
| `bits>f` | `( x -- ) ( F: -- r )` | A float from its 32 bits: `$40490FDB bits>f f.` gives 3.141593. |
| `>float` | `( a u -- f ) ( F: -- r \| )` | Convert the string a u, written like a float literal (above). On success the float goes to the float stack and f is true; otherwise f is false and the float stack is unchanged. An empty string gives false. |
| `represent` | `( a u -- n f1 f2 ) ( F: r -- )` | Write the significant digits of r, rounded to u digits (at most 9), to the buffer at a, without sign or point. n is the decimal exponent, so that r = 0.ddd × 10^n; f1 is true if r is negative; f2 is false if r is a NaN or infinite. |

**Memory and defining words.** A float takes one cell, so the float memory words are the
cell words under the names Forth 2012 gives them; the `sf` words (single float) are the same
words again.

| Word | Stack | Description |
|---|---|---|
| `f@` | `( a -- ) ( F: -- r )` | Fetch the float at a. |
| `f!` | `( a -- ) ( F: r -- )` | Store r at a. |
| `sf@`, `sf!` | | The same as `f@` and `f!`. |
| `f,` | `( F: r -- )` | Align, store r at `here`, advance by one cell. |
| `floats`, `sfloats` | `( n -- n*4 )` | Size of n floats in bytes. |
| `float+`, `sfloat+` | `( a -- a+4 )` | Address of the next float. |
| `faligned`, `sfaligned` | `( a -- a' )` | Like `aligned`. |
| `falign`, `sfalign` | `( -- )` | Like `align`. |
| `fvariable name` | `( -- )` | Create a float variable, initially 0. `name` then pushes its address. |
| `fconstant name` | `( F: r -- )` | Create a float constant. `name` then pushes r on the float stack. |
| `fliteral` | `( F: r -- )` | Compile r as a float (immediate), like `literal`. |

```
fvariable speed  2.5e speed f!  speed f@ f. 2.5  ok
9.81e fconstant g  g 2e f* f. 19.62  ok
: rt2 [ 2e fsqrt ] fliteral ;  rt2 f. 1.414214  ok
create ftab 1e f, 2e f, 4e f,  ftab 2 floats + f@ f. 4.  ok
```

**Output**

| Word | Stack | Description |
|---|---|---|
| `f.` | `( F: r -- )` | Print r with `precision` significant digits, then a space. Fixed notation for 10^-7 ≤ \|r\| < 10^9, with trailing zeros removed and always a decimal point: `3.75`, `0.3333333`, `2.`; otherwise scientific notation, also without trailing zeros: `1.E10`, `3.4E38`. |
| `fs.` | `( F: r -- )` | Print r in scientific notation, always with `precision` digits: `3.333333E-1`. |
| `fe.` | `( F: r -- )` | Print r in engineering notation: the exponent is a multiple of 3, with 1 to 3 digits before the point: `12.34500E3`. |
| `precision` | `( -- u )` | The number of significant digits the three words print: 1..9, 7 after start-up. |
| `set-precision` | `( u -- )` | Set `precision`; numbers outside 1..9 are taken as 1 or 9. |

A NaN prints as `NaN`, the infinities as `Inf` and `-Inf`. Negative zero prints as `0.`.

```
1e 3e f/ f. 0.3333333  ok
2e fsqrt fs. 1.414214E0  ok
12345e fe. 12.34500E3  ok
123456789e f. 123456800.  ok
1e10 f. 1.E10  ok
-0.00025e f. -0.00025  ok
1e 0e f/ f. Inf  ok
9 set-precision 0.1e f. 0.100000001  ok
7 set-precision 0.1e f. 0.1  ok
```

`123456789e f.` shows two effects at once: the float nearest 123456789 is 123456792, and
7 digits print it as `123456800.`. With 9 digits, `f.`, `fs.` and `fe.` print every float so
that reading the printed text back gives the same float.

**Elementary functions.** Angles are in radians.

| Word | Stack | Description |
|---|---|---|
| `pi` | `( F: -- r )` | The float nearest π, 3.141593. |
| `fsin` | `( F: x -- r )` | Sine. |
| `fcos` | `( F: x -- r )` | Cosine. |
| `fsincos` | `( F: x -- sin cos )` | Sine and cosine, the cosine on top; faster than both separately. |
| `ftan` | `( F: x -- r )` | Tangent. |
| `fasin` | `( F: x -- r )` | Arc sine, −π/2..π/2; NaN for \|x\| > 1. |
| `facos` | `( F: x -- r )` | Arc cosine, 0..π; NaN for \|x\| > 1. |
| `fatan` | `( F: x -- r )` | Arc tangent, −π/2..π/2. |
| `fatan2` | `( F: y x -- r )` | The angle of the point (x, y), −π..π: `-1e -1e fatan2 f.` gives −2.356194. |
| `fexp` | `( F: x -- r )` | e^x; infinity above 88.72, 0 below −87.34. |
| `fln` | `( F: x -- r )` | Natural logarithm; −Inf for 0, NaN for a negative x. |
| `flog` | `( F: x -- r )` | Logarithm to base 10. |
| `falog` | `( F: x -- r )` | 10^x. |
| `flnp1` | `( F: x -- r )` | ln(1 + x), accurate also for a tiny x: `1e-5 flnp1 fs.` gives `9.999950E-6`. |
| `fexpm1` | `( F: x -- r )` | e^x − 1, accurate also for a tiny x: `1e-5 fexpm1 fs.` gives `1.000005E-5`. |
| `f**` | `( F: r1 r2 -- r3 )` | r1 to the power r2, computed as e^(r2 × ln r1): `2e 10e f**` gives 1024. A negative r1 needs a whole-number r2 (otherwise NaN); 0 to the power 0 is 1. |
| `fsinh` | `( F: x -- r )` | Hyperbolic sine. |
| `fcosh` | `( F: x -- r )` | Hyperbolic cosine. |
| `ftanh` | `( F: x -- r )` | Hyperbolic tangent. |

Each takes a few microseconds: `fatan` about 2 µs, `fsin`, `fln` and `fexp` 3 to 4 µs,
`f**` about 8 µs. Printing is slower: `f.` takes about 0.2 ms to work out its digits.

The analog words `volts@` and `ftemp@` (section 16.12) deliver their readings as floats.

**Semantics.**

- Every arithmetic operation, and every conversion to a float, rounds to the nearest float,
  and to the one with an even last bit when there is a tie.
- There are no subnormal numbers (the tiny floats below 2^-126, about 1.2 × 10^-38): as
  inputs they count as zero, and a result that small becomes zero, keeping its sign.
  `1e-30 fdup f* f.` prints `0.`.
- A result too large in magnitude becomes infinity: `1e30 fdup f* f.` prints `Inf`. A
  division by zero gives an infinity with the right sign.
- 0/0, ∞ − ∞, 0 × ∞ and the square root of a negative number give a NaN ("not a number").
  Every NaN is the same one, `$7FC00000`. It passes through every further operation.
- `f>s`, `f>u`, `f>d` and `ftrunc` round toward zero.

**Accuracy.**

- `f+`, `f-`, `f*`, `f/`, `fsqrt` and `s>f` give the exact result rounded to the nearest
  float (apart from the missing subnormals), as IEEE 754 requires.
- The conversions between text and floats (literals, `>float`, `represent`, `f.`, `fs.`,
  `fe.`) are correctly rounded too: they compute with exact products instead of repeated
  multiplication by 10, and were checked against exact decimal arithmetic on hundreds of
  random values across the whole range of normal floats, with no difference.
- The elementary functions use polynomials after the Cephes single-precision library and
  are within about 2 units in the last place (ulp) of the exact result; near a zero of
  `fsin`, `fcos` or `ftan`, the error is that small in absolute terms. The trigonometric
  functions are accurate for \|x\| up to about 10000 and lose digits beyond: `1e6 fsin` is
  wrong already in the second digit.
- `flnp1` and `fexpm1` use Kahan's forms, so they keep their digits for a tiny x, where
  `1e f+ fln` and `fexp 1e f-` would lose most of them. `f**` loses digits when r2 × ln r1
  is large, for example for r1 close to 1 and a large r2.

### Serial interfaces

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but reach no pin.*

Firmware 3.1 has two UARTs, two SPI masters and an I2C master in the FPGA. Every one of
their signals can use **any pin** (section 16.11): a peripheral that is opened owns its pins
until it is closed, and the pins' latch and direction no longer count. Opening a
peripheral on a pin that another one owns gives ` pin taken`, and nothing is claimed.

**UART** u = 0 or 1: 8 data bits, no parity, 1 stop bit, any baud rate (the divider is
50 MHz / baud), 64-byte FIFOs for sending and receiving. IO0/IO1 are the usual pins for
an Arduino shield's serial port.

| Word | Stack | Description |
|---|---|---|
| `uart-open` | `( baud tx rx u -- )` | Open UART u at the baud rate, sending on pin tx and receiving on pin rx: `115200 1 0 0 uart-open` (TX on IO1, RX on IO0). |
| `uart-close` | `( u -- )` | Close it and free its pins. |
| `uart-emit` | `( c u -- )` | Send a byte; waits while the send FIFO is full. |
| `uart-type` | `( a n u -- )` | Send a string. |
| `uart-key?` | `( u -- f )` | True if a received byte is waiting. |
| `uart-key` | `( u -- c )` | The next received byte; waits for one. |
| `uart-status` | `( u -- bits )` | Bit 2: everything sent; bit 3: a received byte was lost because the FIFO was full; bit 4: a byte had no stop bit (wrong baud rate?). Reading clears bits 3 and 4. |

```
115200 26 27 0 uart-open  115200 28 29 1 uart-open   \ wires IO26-IO29, IO28-IO27
65 0 uart-emit  1 uart-key emit A  ok
create msg 104 c, 105 c,        \ "hi"
msg 2 1 uart-type  0 uart-key emit 0 uart-key emit hi ok
```

**SPI master** s = 0 or 1: modes 0..3, 8, 16 or 32 bits per transfer, most or least
significant bit first, SCK up to 12.5 MHz. The chip select is an ordinary pin that your
program drives (`high`, `low`), because devices differ in how long it stays low. The SPI
header's pins are `pin-sck`, `pin-mosi`, `pin-miso` and `pin-ss`.

| Word | Stack | Description |
|---|---|---|
| `spi-open` | `( sck mosi miso s -- )` | Open SPI master s on these pins; mode 0, 8 bits, 1 MHz until changed. |
| `spi-close` | `( s -- )` | Close it and free its pins. |
| `spi-hz` | `( hz s -- )` | The SCK frequency: 25 MHz / an integer, at most 12.5 MHz (rounded down to the next possible one). |
| `spi-mode` | `( mode s -- )` | Mode 0..3 (bit 1 CPOL: SCK idles high; bit 0 CPHA: data taken at the second edge). |
| `spi-bits` | `( n s -- )` | 8, 16 or 32 bits per transfer. |
| `spi-lsb` | `( f s -- )` | True: least significant bit first. |
| `spi-xfer` | `( out s -- in )` | One transfer: sends out, returns what came back. |
| `spi-write` | `( a n s -- )` | Send n bytes from a (the answers are dropped). |
| `spi-read` | `( a n s -- )` | Receive n bytes into a (sending zeros). |

```
pin-sck pin-mosi pin-miso 0 spi-open  1000000 0 spi-hz
pin-ss output pin-ss high                      \ the chip select, idle high
pin-ss low $9F 0 spi-xfer drop 0 0 spi-xfer . pin-ss high   \ e.g. a flash's ID
```

**I2C master**: 100 kHz or 400 kHz (any rate up to 400 kHz), open-drain outputs, clock
stretching (a slave may hold SCL low; after about 21 ms of that, ` i2c timeout`). The
shield's **SCL** and **SDA** pins (`pin-scl`, `pin-sda`) have pull-up resistors on the
board and are the default; other pins need external pull-ups (a few kΩ to 3.3 V): the
FPGA's own pull-ups are far too weak for I2C. Addresses are 7-bit.

| Word | Stack | Description |
|---|---|---|
| `i2c-open` | `( hz -- )` | Open the I2C master on SCL and SDA: `100000 i2c-open`. First it frees the bus: 9 clocks on SCL and a stop, in case a slave was left in the middle of a read and still holds SDA (about 0.2 ms). |
| `i2c-open-pins` | `( hz scl sda -- )` | The same on other pins. |
| `i2c-close` | `( -- )` | Close it and free its pins. |
| `i2c@` | `( reg addr -- b )` | Read register reg of the device at addr: start, address+W, reg, repeated start, address+R, one byte, stop. ` no ack` if the device does not answer. |
| `i2c!` | `( b reg addr -- )` | Write b into register reg of the device at addr. |
| `i2c-scan` | `( -- )` | Print the address (in hex) of every device that answers, from $08 to $77. |
| `i2c-probe` | `( addr -- f )` | True if a device answers at addr. |
| `i2c-addr` | `( addr rw -- ack? )` | Start (or repeated start) and the address byte, rw 1 = read; true if acknowledged. |
| `i2c-start` | `( -- )` | A start condition. |
| `i2c-stop` | `( -- )` | A stop condition. |
| `i2c-write` | `( b -- ack? )` | Send a byte; true if the device acknowledged it. |
| `i2c-read` | `( ack? -- b )` | Receive a byte, then acknowledge it (true: more bytes follow) or not (false: the last one). |

```
100000 i2c-open  i2c-scan
68                              \ e.g. a DS3231 clock at $68
0 $68 i2c@ .                    \ its seconds register
```

A longer transfer is built from the low-level words, for example 6 bytes from register
$3B of a sensor at $68: `$68 0 i2c-addr drop $3B i2c-write drop $68 1 i2c-addr drop`, then
five times `-1 i2c-read` and once `0 i2c-read`, then `i2c-stop`.

**Pin owners.** `owner ( pin -- id )` shows who owns a pin: 0 nobody (the pin is GPIO),
1..4 PWM channels 0..3, 5 UART 0, 6 UART 1, 7 SPI 0, 8 SPI 1, 9 I2C, 10 the DDS, 15 an
output pin; 16 more when the other core owns it (21 = the other core's UART 0). The board
view in the Forth window labels owned pins (section 13.9).

**Peripheral owners.** A PWM channel, UART, SPI master, the I2C master, the DDS, the tone
generator and the pattern generator belong to the core that opened or started it, until it
is closed or stopped: `unit ( u -- a )` is the owner register of peripheral u (the ids
above, 11 tone, 12 pattern generator), and `unit @` is 0 (free), 1 (this core's) or 2 (the
other core's). The other core's open, close and stop words give ` in use by the other
core`; the settings words (`pwm-hz`, `spi-mode`, `uart-emit` and the like) do not check,
so leave the other core's peripherals alone. When a core restarts, its peripherals are reset and released and its pins become
inputs again; the other core keeps running.

### DDS and tone generator

*Arty Z7-20 and PYNQ-Z2 only: on the Teensy 4.1 and the Pico 2 W these words run, but reach no pin.*

**DDS** (direct digital synthesis): a square wave of any frequency on any pin, from a
32-bit phase accumulator on the pattern generator's 200 MHz clock. The frequency steps
are 0.047 Hz, and the edges lie on the 5 ns grid: at 1 MHz a period is 200 ticks, at
3 MHz it alternates between 66 and 67 ticks (5 ns of jitter), so its average is exact.
Up to a few MHz the shield pins pass the edges well.

| Word | Stack | Description |
|---|---|---|
| `dds-hz` | `( F: hz -- )` | The frequency, a float: `1000000e dds-hz`. Can change while it runs. |
| `dds-pin` | `( pin -- )` | Start it on the pin (or move it to another one). |
| `dds-off` | `( -- )` | Stop it and free the pin. |

```
32768e dds-hz 13 dds-pin        \ a 32.768 kHz clock on IO13
1e6 dds-hz                      \ now 1 MHz
dds-off
```

**Tone generator**: the board's **audio jack** (next to the USB connector, mono) with a
sine, square, triangle or sawtooth wave of 0.012 Hz to about 17 kHz, the corner of the
board's low-pass filter. A delta-sigma modulator at 50 MHz drives AUD_PWM into the filter;
the amplifier (AUD_SD) is on while there is sound. The volume moves to a new value in a
straight 2 ms ramp, so tones start and stop without clicks.

| Word | Stack | Description |
|---|---|---|
| `tone` | `( F: hz -- )` | Play the frequency: `440e tone`. Can change while it plays. |
| `tone-off` | `( -- )` | Stop (the volume ramps down in 2 ms). |
| `wave` | `( n -- )` | The waveform: `sine` (0, after start-up), `square`, `triangle` or `sawtooth`. |
| `sine`, `square`, `triangle`, `sawtooth` | `( -- n )` | The waveforms for `wave`: 0, 1, 2 and 3. |
| `volume` | `( percent -- )` | 0..100, 50 after start-up. |
| `beep` | `( ms -- ) ( F: hz -- )` | A tone for ms milliseconds: `200 880e beep`. |

```
50 volume sine wave  440e tone  1000 ms  tone-off
: scale ( -- ) 8 0 do 300 261.63e i s>f 12e f/ 2e fswap f** f* beep loop ;
```

(`scale` is a chromatic run upwards from middle C.) Headphones or a small active speaker
go in the jack; its level is line level.

### Defining words

| Word | Stack | Description |
|---|---|---|
| `: name` | `( -- )` | Start a new definition called `name` and switch to compiling. |
| `;` | `( -- )` | End the definition, make it findable, switch back to interpreting. |
| `variable name` | `( -- )` | Create a variable (one cell, initially 0). `name` then pushes its address. |
| `constant name` | `( x -- )` | Create a constant. `name` then pushes x. |
| `create name` | `( -- )` | Create a word that pushes the address of the data space following it; reserve that space with `allot`, `,` or `c,`. |
| `immediate` | `( -- )` | Make the newest word immediate: it runs during compilation instead of being compiled. |

`fvariable` and `fconstant` do the same for floats (section 16.15).

```
variable count
10 constant ten
create buffer 20 allot
: bump 1 count +! ;
```

The name of a definition can't be found until `;`. So a word can be redefined in terms
of its old version:

```
: sq dup * ;
: sq sq 1+ ;      \ the inner sq is the old one
5 sq . 26  ok
```

Use `recurse` to call the word being defined.

### Control structures

These are immediate and work **only inside colon definitions**.

| Structure | Description |
|---|---|
| `f if ... then` | Run the code if f is true. |
| `f if ... else ... then` | Choose between two branches. |
| `begin ... f until` | Repeat until f is true (runs at least once). |
| `begin ... f while ... repeat` | Repeat while f is true, test in the middle. |
| `begin ... again` | Repeat forever (leave with `exit`, or Ctrl-R from the terminal). |
| `limit start do ... loop` | Counted loop: the index runs from start to limit − 1. |
| `limit start do ... n +loop` | Like `loop`, but adds n to the index; ends when the index is ≥ limit. Counts upward only. |
| `exit` | Return from the current word immediately. |
| `recurse` | Call the word being defined. |

Words for use inside `do` loops:

| Word | Stack | Description |
|---|---|---|
| `i` | `( -- n )` | Index of the innermost loop. |
| `j` | `( -- n )` | Index of the next outer loop (in the same definition). |
| `unloop` | `( -- )` | Remove the loop parameters from the return stack. Required before `exit` inside a loop. |

`do` always runs the body at least once, and the index runs up to the limit with
wrap-around. So `0 0 do ... loop` runs 4294967296 times. There is no `?do` and no `leave`.

```
: fact ( n -- n! ) dup 1 > if dup 1- recurse * then ;
7 fact . 5040  ok
: evens 10 0 do i . 2 +loop ;
evens 0 2 4 6 8  ok
: table 3 1 do 3 1 do j i * . loop loop ;
table 1 2 2 4  ok
: find3 10 0 do i 3 = if ." found" unloop exit then loop ." none" ;
```

### Compiler and execution

| Word | Stack | Description |
|---|---|---|
| `' name` | `( -- xt )` | Execution token of `name`; **0 if not found** (standard Forth signals an error). |
| `['] name` | `( -- )` | Compile only: compile `name`'s xt as a literal. |
| `execute` | `( xt -- )` | Run the word with this execution token. `0 execute` restarts Forth through `cold`. |
| `[` | `( -- )` | Switch to interpreting inside a definition (immediate). |
| `]` | `( -- )` | Switch back to compiling. |
| `literal` | `( x -- )` | Compile x as a number (immediate). Use it with `[` and `]` to compute values at compile time. |
| `compile,` | `( xt -- )` | Compile a call to xt. |
| `state` | `( -- a )` | Variable: −1 while compiling, 0 while interpreting. |

```
: five [ 2 3 + ] literal ;  ok
five . 5  ok
' five execute . 5  ok
: shout ." loud" ; immediate
: quiet shout ;  loud ok       \ shout ran while quiet was compiled
```

### Comments

| Word | Description |
|---|---|
| `( text)` | Ignore everything up to the closing `)`. Commonly used for stack comments. |
| `\ text` | Ignore the rest of the line. |

Both work at the terminal and inside definitions. Like every Forth word, each needs a
space after it.

### Interpreter and system

| Word | Stack | Description |
|---|---|---|
| `words` | `( -- )` | List all words, newest first (internal words included). |
| `quit` | `( -- )` | Return to the interpreter loop (the data stack is kept). |
| `abort` | `( -- )` | Clear the data stack and the float stack and return to the interpreter loop. |
| `cold` | `( -- )` | Restart: decimal base, `precision` 7, banner, LD0 on, interpreter loop. Your definitions stay. |

### Variables used by the system

| Word | Content |
|---|---|
| `dp` | Dictionary pointer: the value `here` returns. |
| `latest` | Header address of the newest word. |
| `state` | Compile state (section 16.20). |
| `base` | Number base (section 16.9). |
| `tib` | Terminal input buffer (84 bytes). |
| `#tib` | Number of characters in the current input line. |
| `>in` | Parse position in `tib`. |
| `'a`, `'n` | Address and length of the name being searched by `find-name`. |
| `sbuf`, `sn` | Buffer (32 cells) and count used by `.s` and `f.s`. |
| `ssnap`, `sdepth` | The copy of the data stack `snap` makes before each line (20 cells, bottom first) and its depth, -1 while copying; the ARM reads them for the Forth window. |
| `fssnap`, `fsdepth` | The same for the float stack (20 floats, bottom first). |
| `(fprec)` | The digits `precision` returns (section 16.15). |
| `(fbuf)` | The digits `f.`, `fs.` and `fe.` get from `represent`. |
| `(fm)`, `(fx)`, `(fe)`, `(fany)`, `(fneg)` | Digits, exponent and sign of the number `>float` is reading. |
| `(rep-a)`, `(rep-u)`, `(rk)`, `(rkk)` | Buffer, digit count and decimal exponent of `represent`. |
| `(rx)`, `(tl)`, `(ta)`, `(ah)`, `(al)`, `(bh)`, `(bl)`, `(tp)`, `(te)`, `(td)`, `(tq)` | Intermediate results of the exact decimal scaling used by `>float` and `represent`. |
| `(fz)`, `(fk)`, `(fy0)` | Intermediate results of the elementary functions. |

Their names are in parentheses so that they keep out of the way of your own words.

### Internal words

These words are visible in `words` and can be used, but they mainly exist for the kernel.

**Loop and string runtime:** these are compiled by `loop`, `+loop`, `."` and `.`.

| Word | Stack | Description |
|---|---|---|
| `(loop)` | `( -- f )` | Increment the loop index; true when it reached the limit. |
| `(+loop)` | `( n -- f )` | Add n to the loop index; true when it is ≥ the limit. |
| `(.")` | `( -- )` | Print the counted string stored after the call and continue behind it. |
| `(u.)` | `( u -- )` | Print u without a trailing space. |
| `digit` | `( u -- c )` | Convert 0..35 to the character `0`..`9`, `A`..`Z`. |

**Parsing** the current input line:

| Word | Stack | Description |
|---|---|---|
| `parse-name` | `( -- a u )` | Skip spaces, return the next space-delimited word (u = 0 at end of line). |
| `parse` | `( c -- a u )` | Return the text up to character c and skip past c. |
| `more?` | `( -- f )` | True if unparsed characters remain on the line. |
| `in-char` | `( -- c )` | The character at the parse position. |
| `/string` | `( a u n -- a+n u-n )` | Remove n characters from the front of a string. |
| `upper` | `( c -- c' )` | Convert a lower-case letter to upper case. |

**Dictionary search:**

| Word | Stack | Description |
|---|---|---|
| `find-name` | `( a u -- h \| 0 )` | Find a visible word by name (case-insensitive), newest first. |
| `match?` | `( h -- f )` | True if header h is visible and matches the name in `'a`/`'n`. |
| `same?` | `( a1 a2 u -- f )` | Compare two strings of length u, case-insensitive. |
| `name>count` | `( h -- a u )` | Name string of a header. |
| `name>xt` | `( h -- xt )` | Execution token of a header. |

**Numbers:**

| Word | Stack | Description |
|---|---|---|
| `number?` | `( a u -- n f )` | Convert a string with optional `-` and `$` prefix; f is true on success. |
| `>number` | `( u1 a1 n1 -- u2 a2 n2 )` | Accumulate digits into u1 until a non-digit; returns the rest of the string. |
| `digit?` | `( c -- n f )` | Value of a digit character and whether it is valid in `base`. |
| `float?` | `( a u -- f ) ( F: -- r \| )` | Like `>float`, but only while `base` is 10; the interpreter's float literals. |

**Floating point:** the helpers of the float words in section 16.15.

| Word | Stack | Description |
|---|---|---|
| `(inf)`, `(nan)` | `( F: -- r )` | Positive infinity; the NaN `$7FC00000`. |
| `fnan?` | `( F: r -- r ) ( -- f )` | True if r is a NaN; r stays. |
| `finf?` | `( F: r -- r ) ( -- f )` | True if r is an infinity; r stays. |
| `tens` | `( -- a )` | A table of the floats 10^0..10^10, all exact. |
| `10^` | `( n -- ) ( F: -- r )` | 10^n from `tens`, for 0 ≤ n ≤ 10. |
| `2^n` | `( n -- ) ( F: -- r )` | 2^n for −126 ≤ n ≤ 127, built from its bits. |
| `(split)`, `(2prod)` | `( F: a b -- p err )` | `(2prod)` gives a × b as the rounded product p plus its exact error err (Dekker's method); `(split)` splits a float into two halves for it. |
| `(fdiv10^)`, `(fmul10^)`, `(scaled)` | | Divide, multiply or scale the number held exactly as `(rx)` + `(tl)` by a power of ten. |
| `(fdigit)`, `(digits?)`, `(fexp)`, `(fbuild)` | | The steps of `>float`: take a digit, test for digits, read the exponent, build the float from digits and exponent. |
| `(decade)`, `(updecade)`, `(round2)`, `(ipow)`, `(digits)` | | The steps of `represent`: estimate the decimal exponent, round p + err to an integer, find the digits. |
| `(fspecial)`, `(fsig)`, `(fixed)`, `(.exp)` | | The steps of `f.`, `fs.` and `fe.`: print NaN and the infinities, count the significant digits, print in fixed notation, print the exponent (in decimal). |
| `(reduce)`, `(sin)`, `(cos)` | | Reduce an angle to −π/4..π/4 and its quadrant; the sine and cosine polynomials. |
| `(f2^n)` | `( n -- ) ( F: r -- r' )` | r × 2^n, for the result of `fexp`. |
| `(f**)` | `( F: r1 r2 -- r3 )` | e^(r2 × ln r1), the core of `f**`. |

**Board I/O:**

| Word | Stack | Description |
|---|---|---|
| `(pg)` | `( levels d op count -- )` | Store one pattern step; the common part of `pg-step`, `pg-loop`, `pg-jump`, `pg-wait` and `pg-end`. |
| `d2*` | `( d -- d' )` | Double a double number. |
| `(dur)` | `( d -- d )` | ` too long` unless the high cell is 0: the check of `us` and `msec`. |

**Compiler:**

| Word | Stack | Description |
|---|---|---|
| `header` | `( a u -- )` | Lay down a header with this name and make it `latest`. |
| `flags!` | `( mask -- )` | OR mask into the count byte of `latest`. |
| `hide` | `( -- )` | Mark `latest` hidden (used by `:`). |
| `reveal` | `( -- )` | Clear the hidden flag of `latest` (used by `;`). |
| `compile-call` | `( xt -- )` | Compile a call instruction to xt. |
| `inline,` | `( xt -- )` | Copy xt's instructions up to its return into the definition. |
| `>resolve` | `( a -- )` | Patch the jump at a to point to `here` (used by `then`, `else`, `repeat`). |

**Interpreter:**

| Word | Stack | Description |
|---|---|---|
| `snap` | `( -- )` | Copy the data stack into `ssnap` and the float stack into `fssnap`, and their depths into `sdepth` and `fsdepth`, leaving the stacks as they were; `quit` runs it before each line, for the Forth window's stack views (section 13.7). |
| `accept-line` | `( -- )` | Read one line from the terminal into `tib`, with echo and backspace. |
| `interpret` | `( -- )` | Interpret or compile the rest of the line. |
| `interpret-word` | `( a u -- )` | Handle one word: execute, compile, inline, or convert as an integer or a float. |
| `?stack` | `( -- )` | Check both stacks for underflow or overflow (section 14.4). |

---

**Serial interfaces and pin owners:** the helpers of sections 16.16 and 16.17.

| Word | Stack | Description |
|---|---|---|
| `uart` | `( u -- a )` | The registers of UART u (`$100200 + 16 * u`); ` bad uart` for other numbers than 0 and 1. |
| `spi` | `( s -- a )` | The registers of SPI master s (`$100220 + 32 * s`); ` bad spi` for other numbers than 0 and 1. |
| `(owner)` | `( pin -- a )` | The pin's owner register (`$100300 + 4 * pin`, section 16.16, *Pin owners*). |
| `(mine)` | `( pin -- pin )` | ` pin taken` if the other core owns the pin. |
| `(free)` | `( pin id -- pin )` | ` pin taken` unless the pin is free, an output pin of this core, or owned by id. |
| `claim` | `( pin id -- )` | Make id the owner of the pin (` pin taken` if the other core got it first). |
| `(claim)` | `( pin id -- pin )` | `claim`, keeping the pin. |
| `release` | `( id -- )` | Free every pin id owns. |
| `cid` | `( -- a )` | The owner id while `spi-open` claims its pins. |
| `unit` | `( u -- a )` | The owner register of peripheral u (section 16.16, *Peripheral owners*). |
| `(unit)` | `( u -- )` | Take peripheral u for this core; ` in use by the other core` if the other core has it. |
| `unit-free` | `( u -- )` | Let peripheral u go. |
| `(i2c)` | `( cmd -- status )` | Give the I2C master a command and wait until it is done; ` i2c timeout` when a slave held SCL low too long. |
| `(i2c-free)` | `( -- )` | The bus recovery of `i2c-open-pins`: 9 clocks on SCL with SDA released, then a stop, with the pins as GPIO before the master takes them. |
| `(i2c-line)` | `( f pin -- )` | Release (true) or pull low (false) an I2C line as GPIO, then wait 10 µs. |
| `(i2c-wait)` | `( -- )` | Wait 10 µs. |
| `(i2c-scl)`, `(i2c-sda)` | `( -- a )` | The pins `i2c-open-pins` was given. |
| `(ack?)` | `( f -- )` | ` no ack` (after a stop) if f is false. |
| `dds-sync` | `( -- )` | Wait until the DDS took over the last change (it runs on its own clock). |

### Two cores

*Arty Z7-20 and PYNQ-Z2 only: the Teensy 4.1 and the Pico 2 W have one core. There `core#` gives 0 and the locks and `shared` work, but `send` only fills its mailbox and `receive` waits for ever.*

Both cores run the same kernel; `core#` tells a program which one it is on. Each has its own
128 KB of memory, which the other cannot reach. For working together there are:

- **Mailboxes:** a queue of 32 cells in each direction. `send` puts a cell into the other
  core's mailbox (waiting while it is full), `receive` takes the oldest cell sent to this
  core (waiting until there is one).
- **Locks:** eight, numbered 0..7. A lock is held by at most one core: `lock` waits until it
  gets it, `try-lock` tries once, `unlock` lets it go. Only the core holding a lock can
  release it; taking a lock this core already holds succeeds again (it is not counted).
- **Shared memory:** 4 KB at `shared`, the only memory both cores reach, for cells and bytes
  (`@ ! c@ c!` and the rest). What it holds is up to the programs; guard data that both
  cores change with a lock.

| Word | Stack | Description |
|---|---|---|
| `core#` | `( -- n )` | The number of this core: 0 or 1 (0 on the single-core firmware). |
| `send` | `( x -- )` | Send x to the other core; waits while its mailbox is full. |
| `receive` | `( -- x )` | The oldest cell the other core sent; waits until there is one. |
| `mail?` | `( -- f )` | True if a cell is waiting for this core. |
| `lock` | `( n -- )` | Take lock n (0..7), waiting while the other core holds it. ` bad lock` for other numbers. |
| `try-lock` | `( n -- f )` | Take lock n if it is free or already this core's: true; false if the other core holds it. |
| `unlock` | `( n -- )` | Release lock n, if this core holds it. |
| `shared` | `( -- a )` | Address of the shared memory (`$101000`). |
| `/shared` | `( -- n )` | Its size in bytes: 4096. |
| `(lock)` | `( n -- a )` | The register of lock n: reads 0 free, 1 this core's, 2 the other's. |

**Who owns what.** Pins and peripherals belong to the core that opened them (section 16.16,
*Pin owners* and *Peripheral owners*): the other core's open and close words, and its
`output input high low toggle` on those pins, refuse with ` in use by the other core` or
` pin taken`. The LEDs, the RGB LEDs and the pattern generator's registers have no owner:
`led!` writes all four LEDs at once, so when both cores use them, let one core drive them
or take a lock around it.

**Restarting one core** (the Forth window's Restart, `restart n`, Ctrl-R on its terminal) reloads that
core's kernel and runs its saved source; its mailbox is emptied, its locks are released,
and the peripherals it opened are reset and released, its pins become inputs. The other core
keeps running and keeps what it holds. Cells it had sent and the restarted core had not yet
received are lost; what is in the shared memory stays.

### The analog machine (FANAHCOM)

On FANAHCOM the two cores share the board with the analog machine. Its words run it, set its
digital inputs and potentiometers, and read its values, by the names the patch gives its elements
on the IDE's panel.

**Names.** A word that is not in the dictionary and looks like an element's name (one to three
capital letters, then digits, four characters at most: `D0`, `P3`, `I12`, `BTN1`) is that name,
packed into a cell; in a definition it is compiled as a literal. The words look a name up in the
IDE's name table when they run: a program keeps working when the IDE loads another patch with the
same names, and stops with the name and `?` when the patch has no such element. The IDE sends the
table every time it loads a patch (and with a stored startup patch, which the board loads at
power-up before the saved source runs). Names come before numbers: in `hex`, a number that looks
like a name, such as `A0`, needs its `$`. Only capital letters make a name: `d0` is not one.

**Values** are floats in machine units (MU, −1 … +1 at full scale; an overloaded element goes to
±2). **Digital inputs** D0 … D7 are the panel's elements the cores write: in the IDE they are set
with the patch, after that by `d!`. A **digital potentiometer** (the parameter dialog's check box
*digital: set by Forth*) is set by `pot!` to 0 … 1; the setting is rounded as the IDE rounds it, so
the board computes what the IDE's simulation computes. Turning it on the panel no longer changes
the board; loading the patch again gives it the panel's setting back.

**Runs.** `rep` and `single` take the IC and OP times in seconds from the float stack and start a
repetitive run or a single one; `done?` tells when a single run has ended and the machine holds.
`ic` `op` `hold` set the mode by hand, as the front panel's keys do, and stop a run.

**Sharing.** Every word takes lock 7 around its transfers, so both cores can use the machine; a
program keeps locks 0 … 6. The IDE drives the same machine: while a program runs it, leave the
IDE's run keys alone.

| Word | Stack | Description |
|---|---|---|
| `ic` | `( -- )` | Mode IC: the integrators take their initial conditions. Stops a run. |
| `op` | `( -- )` | Mode OP: the machine computes. Stops a run. |
| `hold` | `( -- )` | Mode HOLD: the machine stops where it is. Stops a run. |
| `rep` | `( F: r-ic r-op -- )` | Repetitive runs: IC for r-ic seconds, OP for r-op seconds, again and again. |
| `single` | `( F: r-ic r-op -- )` | One run: IC for r-ic seconds, OP for r-op seconds, then HOLD. |
| `done?` | `( -- f )` | True when the single run started last has ended and the machine holds. |
| `frames` | `( -- d )` | The machine's frame counter (a frame is one step of the computation). |
| `frame-time` | `( F: -- r )` | The time of one frame in seconds, as the patch sets it (1e-6 for 1 MHz). |
| `overload?` | `( -- f )` | True if an element overloaded since the last run started (or the patch was loaded). |
| `d!` | `( x -- ) ( F: r -- )` | Digital input x to r MU, clamped to −1 … +1: `0.25e D0 d!`. |
| `pot!` | `( x -- ) ( F: r -- )` | Digital potentiometer x to r, clamped to 0 … 1: `0.6e P3 pot!`. |
| `@value` | `( x -- ) ( F: -- r )` | Element x's value in MU, as computed in the last frame. Needs a value slot: ` has no value (probe it)` for a potentiometer folded into a coefficient. |
| `@state` | `( x -- ) ( F: -- r )` | Integrator x's output in MU, with the state's full resolution (the engine keeps the integral; the output is its negative, as `@value` shows it rounded). |
| `@peak` | `( x -- ) ( F: -- r )` | Element x's largest magnitude \|value\| since the last run started. |
| `@cmp` | `( x -- f )` | Comparator x's decision in the last frame: true when its control was ≥ 0. |
| `.names` | `( -- )` | List the names of the patch the IDE loaded last. |
| `engine!` | `( lo hi a -- )` | Write the 64-bit word hi:lo to engine address a (the machine's register map). |
| `engine@` | `( a -- lo hi )` | Read the 64-bit word at engine address a. |
| `names` | `( -- a )` | The name table the IDE sends (8 KB): a header, then eight cells an element. |

**Inside the words** (all of them visible in `words`):

| Word | Stack | Description |
|---|---|---|
| `name?` | `( a n -- f )` | True if the string looks like an element's name. |
| `name-step` | `( l d c -- l' d' )` | One character of `name?`: letters and digits counted. |
| `pack-name` | `( a n -- x )` | The name packed into a cell, its first character in the low byte. |
| `.name` | `( x -- )` | Print a packed name. |
| `nams` | `( -- x )` | The name table's mark, the first cell of `names`: "NAMS". |
| `?names` | `( -- )` | Stop with ` no patch from the IDE` while `names` holds no table. |
| `entry` | `( x -- a )` | The table entry of name x; stops with the name and `?` when there is none. |
| `(kind)` | `( a k -- a )` | Stop unless entry a is an element of kind k. |
| `(slot)` | `( x -- slot )` | The value slot of name x. |
| `mode!` | `( n -- )` | Set the mode: 0 IC, 1 OP, 2 HOLD. |
| `>frames` | `( -- n ) ( F: r -- )` | Seconds as a number of frames, at least 1. |
| `(run)` | `( n -- ) ( F: r-ic r-op -- )` | Start a run: 1 repetitive, 2 single. |
| `run-end` | `( -- a )` | The frame count at which the last single run ends. |
| `link-wait` | `( -- )` | Wait until the link to the machine is free. |

### Line in and line out (Pmod I2S2)

*Arty Z7-20 and PYNQ-Z2 only: the Teensy 4.1 and the Pico 2 W have no Pmod connectors.*

FANAHCOM's analog machine has a codec for a **Digilent Pmod I2S2** on header **JA** (the module's
jumper JP1 in *SLV*): a stereo A/D for line in and a stereo D/A for line out, 24 bits, at
48.828 kHz or 97.656 kHz (the 200 MHz clock divided down, so the rates are a little above the
usual 48 and 96 kHz). The cores reach it through the machine, as the words of section 16.26 do.

**Line in** goes into two queues at once: into the patch's line-in elements (LI0 left, LI1
right) and into an input FIFO of 64 pairs that `line@` reads. **Line out** plays, on each side,
the patch's line-out element when the patch has one with a cord (LO0 left, LO1 right), and
otherwise an output FIFO of 64 pairs that `line!` fills. A patch with only LO0 leaves the right
side to Forth. When the output FIFO runs dry the D/A plays 0 (and the status shows *missing*).

**Samples** are integers from −8388608 to +8388607 (24 bits, full scale ±1 MU, about 2 V peak),
or floats from −1 to +1 for `fline@` and `fline!`. `line@` waits for a pair; `line?` tells how
many are there. `line!` waits while the output FIFO is full, so a loop of `line!` runs at the
sample rate by itself.

**Sharing.** The line is unit 13 of the peripheral owners (section 16.16): `line-open` takes it
for this core and empties both FIFOs, `line-close` and a restart of the core let it go. The
codec runs whether a core has it or not; the IDE's patch keeps using it.

**Header JA** belongs to the PmodAD1 after power-up (section 16.28): give it to the codec with
`ja-line` **before** plugging the I2S2 in. Then the pattern generator's channels 0..7 do not reach
JA (JB is unaffected). `ja-pg` gives JA to the pattern generator and stops the codec. While the
module is plugged in and JA is the pattern generator's, leave channel 7 (JA10, the module's A/D
data output) off in `pg-enable`: `$FF00 pg-enable` is safe, `$FFFF pg-enable` drives against it.

| Word | Stack | Description |
|---|---|---|
| `line-open` | `( -- )` | Take the line (unit 13) and empty both FIFOs. |
| `line-close` | `( -- )` | Empty both FIFOs and let the line go. |
| `line-rate!` | `( n -- )` | The rate: 0 for 48.828 kHz, otherwise 97.656 kHz. The converters restart (a few ms of silence). |
| `line-rate` | `( F: -- r )` | The rate in Hz. |
| `line?` | `( -- n )` | The number of pairs in the input FIFO (0 … 64). |
| `line@` | `( -- l r )` | The oldest input pair, 24-bit samples; waits for one. |
| `line!` | `( l r -- )` | A pair into the output FIFO; waits while it is full. |
| `fline@` | `( F: -- r-l r-r )` | The oldest input pair as floats, −1 … +1. |
| `fline!` | `( F: r-l r-r -- )` | A pair of floats into the output FIFO, clamped to −1 … +1. |
| `.line` | `( -- )` | Show the rate, whether the codec runs, the FIFO levels, and the flags: *lost* (line in found the input FIFO full), *missing* (the D/A found the output FIFO empty), *dropped* (a patch slot write was refused). |
| `ja-pg` | `( -- )` | Header JA to the pattern generator; the codec and the A/D stop. |
| `ja-line` | `( -- )` | Header JA to the codec (all eight pins): run it before plugging an I2S2 in, never with the AD1 on JA. |

**Inside the words:**

| Word | Stack | Description |
|---|---|---|
| `line-ctl` | `( n -- )` | Write the codec's control register: bit 0 the rate, bit 1 empty the FIFOs and clear the flags. |
| `line-status` | `( -- x )` | The codec's status: bit 0 the rate, 8 running, 15..9 input FIFO level, 22..16 output FIFO level, 24 lost, 25 missing, 26 dropped. |
| `>line` | `( -- n ) ( F: r -- )` | A float as a 24-bit sample, clamped to −1 … +1. |

An echo of line in to line out, through Forth, with the left side halved:

```forth
: echo  line-open  begin line@ swap 2/ swap line! key? until  line-close ;
```

### A/D and D/A (PmodAD1, PmodDA2)

*Arty Z7-20 and PYNQ-Z2 only: the Teensy 4.1 and the Pico 2 W have no Pmod connectors.*

FANAHCOM's analog machine drives two more Digilent modules, both **DC-coupled**, so they reach
static values (0 Hz), which the I2S2's audio codec cannot: a **PmodAD1** (two 12-bit A/D
converters) on the **lower row of JA** (JA7 … JA12) and a **PmodDA2** (two 12-bit D/A
converters) on the **lower row of JB** (JB7 … JB12). The upper rows stay with the pattern
generator (channels 0 … 3 and 8 … 11). The cores reach the modules through the machine, as the
words of section 16.26 do.

**The A/D** converts both inputs every microsecond (1 MS/s; 500 kS/s with `1 ad-rate!`). Each
pair goes into the patch's A/D elements (AD0 for input A0, AD1 for A1), into `ad@`'s latest
codes and, while a core has it open, into a FIFO of 255 pairs that `ad-pair@` reads. The module
has a two-pole anti-alias filter at about 500 kHz in front of each converter.

**The D/A** plays, on each channel, the patch's D/A element when the patch has one with a cord
(DA0 is channel A, DA1 channel B), and otherwise the code that `da!` or `fda!` wrote last. Its
output settles in about 8 µs, so it carries signals up to some 40 kHz well. It starts at
1.65 V (code 2048, 0 MU) after power-up.

**Codes** are 0 … 4095 for 0 … 3.3 V. `fad@` and `fda!` use the bipolar scale of the patch
elements: −1 … +1 for 0 … 3.3 V, 0 at 1.65 V. `ad-volts` and `da-volts!` use volts.

**Sharing.** The FIFO is unit 14 of the peripheral owners (section 16.16): `ad-open` takes it for
this core, `ad-close` and a restart of the core let it go. `ad@` and `da!` need no unit; the
converters run whether a core has them or not, and the IDE's patch keeps using them.

**The headers.** After power-up JA's lower row belongs to the AD1 and JB's to the DA2. `ja-pg`
and `jb-pg` give a header's lower row to the pattern generator (channels 4 … 7 or 12 … 15) and
stop the converter; `ja-ad1` and `jb-da2` give it back. `ja-line` gives all of JA to the
Pmod I2S2 instead (section 16.27): run it **before** plugging an I2S2 into JA, because the AD1's
outputs would otherwise drive against the I2S2's.

| Word | Stack | Description |
|---|---|---|
| `ad@` | `( ch -- u )` | The latest code of A/D input `ch` (0 or 1), 0 … 4095. |
| `fad@` | `( ch -- ) ( F: -- r )` | The latest sample of input `ch` as a float, −1 … +1 (1.65 V = 0). |
| `ad-volts` | `( ch -- ) ( F: -- r )` | The latest sample of input `ch` in volts, 0 … 3.3. |
| `da!` | `( u ch -- )` | Code `u` (clamped to 0 … 4095) to D/A channel `ch` (0 or 1), unless the patch plays it. |
| `fda!` | `( ch -- ) ( F: r -- )` | A float, −1 … +1, to D/A channel `ch` (0 = 1.65 V). |
| `da-volts!` | `( ch -- ) ( F: r -- )` | A voltage, 0 … 3.3, to D/A channel `ch`. |
| `ad-open` | `( n -- )` | Take the A/D FIFO (unit 14), empty it and keep every `n`-th pair (1 … 65535). |
| `ad-close` | `( -- )` | Stop and empty the FIFO and let it go. |
| `ad?` | `( -- n )` | The number of pairs in the FIFO (0 … 255). |
| `ad-pair@` | `( -- u0 u1 )` | The oldest pair from the FIFO; waits for one. |
| `ad-rate!` | `( n -- )` | The rate: 0 for 1 MS/s, otherwise 500 kS/s. Takes effect after the current conversion; stops the FIFO, so call it before `ad-open`. |
| `ad-point!` | `( n -- )` | The sampling point of the data lines in 5 ns steps (0 … 31, 10 after power-up). Stops the FIFO. |
| `ad-count` | `( -- n )` | The number of conversions since power-up (wraps around). |
| `ad-errors` | `( -- e0 e1 )` | Conversions whose leading zero bit read as 1, per input: a missing module or a bad sampling point. |
| `.ad` | `( -- )` | Show the rate, whether the A/D runs, the sampling point, the FIFO level and *lost*, both inputs' codes and volts, whether the D/A runs and both channels' codes. |
| `ja-ad1` | `( -- )` | Header JA's lower row to the AD1 (as after power-up); the upper row stays with the pattern generator. |
| `jb-da2` | `( -- )` | Header JB's lower row to the DA2 (as after power-up). |
| `jb-pg` | `( -- )` | Header JB to the pattern generator; the D/A stops (its outputs keep their last voltage). |

`ja-pg` and `ja-line` are in section 16.27.

**Inside the words:**

| Word | Stack | Description |
|---|---|---|
| `ad-status` | `( -- x )` | The A/D's status: bit 0 the rate, 8 … 4 the sampling point, 9 running, 18 … 10 FIFO level, 24 lost. |
| `ad-ctl` | `( n flag -- )` | Write the A/D's control register: keep every `n`-th pair in the FIFO (0: none), `flag` true empties it and clears *lost*; the rate and the sampling point stay. |
| `(own!)` | `( clear set -- )` | Change the owner register (engine address $F060): clear the bits of `clear`, then set those of `set`. |

A sawtooth on D/A channel A, and input A0 copied to D/A channel B through Forth:

```forth
: saw  begin  4096 0 do  i 0 da!  64 +loop  key? until ;
: follow  begin  0 ad@ 1 da!  key? until ;
```


## Forth examples

Each example can be typed at the terminal line by line. The ones that loop until a key is
pressed stop on any key. On the Teensy 4.1 and the Pico 2 W only the examples that compute and
print work; those for LEDs, buttons, pins, the pattern generator and two cores do nothing useful there
(section 11.2). An input line holds 80 characters, so longer definitions are split
over several lines or into smaller words, as in the button counter.

### LEDs and buttons

**Count in binary on the LEDs**
```forth
: count16 16 0 do i led! 250 ms loop 0 led! ;
count16
```

**Buttons light their LEDs**
```forth
: mirror begin btn@ led! key? until key drop 0 led! ;
mirror
```

**Two LEDs blinking in turn** (one LED at a time with `led-on` and `led-toggle`)
```forth
: alternate ( -- )   \ LD0 and LD1 take turns; any key stops
  0 led! 0 led-on
  begin 0 led-toggle 1 led-toggle 300 ms key? until key drop 0 led! ;
alternate
```

**Running light, speed from the switches**
```forth
: delay sw@ 1+ 100 * ms ;
: runner begin 4 0 do 1 i lshift led! delay loop key? until key drop 0 led! ;
runner
```
SW0 and SW1 select 100, 200, 300 or 400 ms per step.

**Colour cycle on both RGB LEDs**
```forth
: colours 8 1 do i dup 3 lshift or rgb! 400 ms loop 0 rgb! ;
colours
```

**Reaction timer**
```forth
: wait-btn begin btn@ until ;
: wait-free begin btn@ 0= until ;
: react
  ." wait for the LEDs..." cr
  2000 ms 15 led! ms@
  wait-btn ms@ swap - 0 led!
  ." reaction time " . ." ms" cr
  wait-free ;
react
```

**Button counter**
```forth
variable presses
: btn0? btn@ 1 and ;
: count-press 1 presses +! presses @ led! begin btn0? 0= until ;
: counter
  0 presses !
  begin btn0? if count-press then key? until key drop
  ." BTN0 pressed " presses ? ." times" cr ;
counter
```

### Shield connector

These need no extra hardware unless stated. Pin numbers are the shield labels.

**Self-test without wires:** drive A0 as a digital pin and measure it on the analog
channel of the same pin
```forth
14 output  14 high  10 ms  0 mv@ .
14 low  10 ms  0 mv@ .  14 input
```
The first reading is about 3250 mV, the second a few mV. Driving pins 14..19 in turn
lights up channels 0..5, one at a time:
```forth
: all6 6 0 do i mv@ . loop ;
: drive dup output dup high 50 ms all6 input ;
14 drive                    \ prints 3249 5 5 5 9 5
```

**Check the chip's supplies and temperature**
```forth
: supplies 1 supply@ . 2 supply@ . 6 supply@ . 13 supply@ . 14 supply@ . ;
supplies .temp
```

**Temperature monitor:** one line per second
```forth
: thermo begin .temp cr 1000 ms key? until key drop ;
thermo
```

**Blink an LED on IO13** (LED with a 330 Ω resistor from IO13 to GND)
```forth
: blink13 13 output begin 13 toggle 250 ms key? until key drop 13 low ;
blink13
```

**A button on IO2** (push button from IO2 to GND, no resistor; the pull-up holds the pin
high until the button is pressed). LD0 shows the button.
```forth
: watch2 begin 2 pin@ 0= 1 and led! key? until key drop 0 led! ;
watch2
```

**Loopback:** connect IO0 to IO1 with a wire
```forth
0 output  0 high  1 pin@ .  0 low  1 pin@ .  0 input
```
prints `-1 0`.

**Voltmeter on A0:** prints the voltage every half second
```forth
: volts begin 0 mv@ . ." mV" cr 500 ms key? until key drop ;
volts
```

**Bar graph:** a potentiometer (ends to 3.3 V and GND, wiper to A0) lights 0 to 4 LEDs
```forth
: level ( -- n ) 0 adc@ 820 / 1 swap lshift 1- ;
: bar begin level led! 50 ms key? until key drop 0 led! ;
bar
```

### Pattern generator

These need no extra hardware: the board view (tick **Board**) shows the Pmod channels.

**A slow counter** on channels 0..3, one count every quarter second, visible in the board
view:
```forth
pg-stop  $F pg-enable  0 pg-at
: counts 16 0 do i 250 msec pg-step loop ;
counts  15 pg-at  15 250 msec 0 pg-jump  pg-start
```
Step 15 is stored again as a jump back to step 0. `pg-pc .` shows the step playing.

**A square wave of 10 MHz** on channel 0 (50 ns high, 50 ns low):
```forth
pg-stop  1 pg-enable  0 pg-at
1 50 ns pg-step  0 50 ns 0 pg-jump  pg-start
```

**Waiting for a button.** A press of BTN1 gives a 2 µs pulse on channel 8 (JB1). The
generator sees the button directly, without debouncing, so a bouncing contact can give a
few pulses:
```forth
pg-stop  $100 pg-enable  49 1 pg-trigger  0 pg-at
0 1 0 pg-wait  $100 2 us pg-step  0 1 0 0 pg-jump  pg-start
pg-status .                 \ 3: playing and waiting
```

**The example patterns** in `forth/examples/patterns` open in the Forth window's *Pattern* tab
(section 13.6): `counter`, `burst` and `clock-marker`.

### Floating point

**Degrees and radians.** The trigonometric words work in radians:
```forth
: deg ( F: degrees -- radians ) pi f* 180e f/ ;
30e deg fsin f.             \ prints 0.5
1e fatan 180e f* pi f/ f.   \ prints 45.
```

**Numerical integration** with Simpson's rule: the integral of a function from a to b in
n steps (n even). The function is passed as an execution token, so the same word
integrates any function of one float:
```forth
variable fn  fvariable x0  fvariable h
: x(i) ( i -- ) ( F: -- x ) s>f h f@ f* x0 f@ f+ ;
: f(i) ( i -- ) ( F: -- y ) x(i) fn @ execute ;
: weight ( i -- ) ( F: -- w ) 1 and if 4e else 2e then ;
: simpson ( xt n -- ) ( F: a b -- r )
  >r fn !  fover f- r@ s>f f/ h f! x0 f!
  0 f(i) r@ f(i) f+
  r@ 1 do i f(i) i weight f* f+ loop
  r> drop h f@ f* 3e f/ ;
0e pi ' fsin 100 simpson f.    \ prints 2.
: gauss ( F: x -- y ) fdup f* fnegate fexp ;
0e 3e ' gauss 100 simpson f.   \ prints 0.886207
```
The integral of e^(−x²) from 0 to 3 is 0.8862073. `x0` and `h` hold the start and the step
width, so the loop needs nothing but the index.

**Voltmeter in volts:** the average of 100 readings of A0, every half second
```forth
: avg-volts ( ch -- ) ( F: -- v ) 0e 100 0 do dup volts@ f+ loop drop 100e f/ ;
: voltmeter begin 0 avg-volts f. ." V" cr 500 ms key? until key drop ;
voltmeter
```
The loop takes well under a millisecond, while the XADC refreshes its results about every
millisecond (section 16.12), so most of the 100 readings are the same. For an average over
100 ms, add `1 ms` inside the loop.

### Two cores

**A worker on core 1.** Core 1 squares every cell it receives and sends the result back. Type
the first two lines with **Core 1** shown, the others on **Core 0**:
```forth
: worker begin receive dup * send again ;     \ core 1
worker                                        \ core 1: runs until Restart
: ask ( n -- n*n ) send receive ;             \ core 0
7 ask .  12 ask .                             \ core 0: prints 49 144
```
`worker` never returns, so core 1's terminal shows no ` ok`; **Restart** on core 1 stops it.

**A counter both cores increment.** Without the lock, both cores can read the same value
and one increment is lost. Whether that happens depends on how the two loops happen to line
up (on the board, a run without the lock may well count to 2000 anyway), which is why data
both cores change needs the lock:
```forth
: bump 1000 0 do 0 lock shared @ 1+ shared ! 0 unlock loop ;   \ on both cores
0 shared !                                                      \ core 0, before
bump                                                            \ on both, at once
shared @ .                                                      \ after both: 2000
```
To start both at the same moment, let core 0 send a cell first and core 1 begin with
`receive drop bump`.

**Each core blinks its own LED.** `led-toggle` switches one LED in the hardware, so the two
loops never undo each other's change, however they line up:
```forth
: blink ( n -- ) begin dup led-toggle 250 ms key? until key 2drop ;
0 blink                                       \ core 0: LD0
1 blink                                       \ core 1: LD1
```

**Who is running?** `core#` on each core:
```forth
: hello ." core " core# . ." here" cr ;
hello
```

## Differences from standard Forth

HF32 Forth follows the usual Forth conventions (ANS Forth / Forth 2012) where it has the
same words, with these differences:

**Behaviour**

- `'` returns 0 for an unknown word instead of signalling an error, and `0 execute`
  restarts Forth.
- `/`, `mod` and `/mod` use symmetric division, rounding toward zero (the standard allows
  this or floored division).
- `+loop` counts upward only.
- No warning when a word is redefined.
- Number overflow is not detected; values wrap around at 32 bits.
- The data stack and the float stack hold at most 20 items each at the terminal
  (section 14.4); the return stack has 32 entries.
- Compile-only words (`if`, `do`, `."`, `[']`, ...) are not checked. Typed outside a
  definition, they write stray code into the dictionary and leave junk on the stack.
- The duration and period words (sections 16.13 and 16.14) read a double number ( lo hi ) as
  lo + hi × 65536, for sources written for the 16-bit ZYNQ-FORTH; the other double-number
  words use lo + hi × 2^32.

**Floating point** (the Forth 2012 floating-point word set, with a separate float stack)

- A number with a decimal point but no exponent, like `1.5`, is a float. In standard Forth
  a float literal needs the exponent (`1.5e`), and `1.5` is usually a double-cell integer.
  Both forms work here.
- Float literals and `>float` use the first 9 significant digits and ignore the rest.
  `>float` of an empty string returns false (the standard returns true and 0).
- Floats are single precision, so `float` and `sfloat` are the same size and `sf@` is
  `f@`. There are no subnormal numbers (section 16.15), and every NaN is the same one.
- `f.` switches to scientific notation for very large and very small numbers (outside
  10^-7..10^9), where the standard asks for fixed notation; `fs.` gives that.
- `represent` writes at most 9 digits. The float output words print the exponent in the
  current `base`.

**Not implemented**

- Most double-cell words (`d+`, `m*`, `*/mod`, `#`, `<# #>`, ...); only `um*`, `um/mod`,
  `*/`, `s>d`, `dnegate`, `d>f` and `f>d` exist
- `char` and `[char]` (`[char]` exists only in the cross-compiler), `s"`, `accept`,
  `evaluate`, `source`
- `?do`, `leave`, `case`, `does>`, `postpone`, `defer`, `marker`, `forget`
- `pick`, `roll`, `2swap`, `2over`, `move`, `erase`, `see`, `dump`
- Double-precision floats (`df@`, `df!`, `dfloats`, ...), `f~`, `fvalue`, `fasinh`,
  `facosh`, `fatanh`, and the field words (`ffield:`, ...)

Most of these can be added as definitions in `forth/forth/kernel.fs` (chapter 19).

## Changing the kernel

The kernel lives in `forth/forth/kernel.fs`, written in Forth. `forth/tools/hf32.py`
cross-compiles it on the PC; the commands below run in the `forth` folder. The cross-compiler understands this subset:

- **Outside definitions:** numbers, float literals, `:`, `:inline`, `variable`,
  `fvariable`, `constant`, `fconstant`, `create`, `allot`, `,`, `f,`, `c,`, `immediate`,
  and comments.
- **Inside definitions:** primitives (always inline), calls to other words (including words
  defined further down), numbers, float literals, `if else then begin until again while
  repeat do loop +loop i unloop exit recurse ." [char] [']`, and `[op] name`, which compiles
  the opcode of primitive `name` as a number (used by the target compiler).
- `:inline name ... ;` makes a word that the target compiler copies inline.

The cross-compiler converts float literals with exact arithmetic, so the kernel's
constants, such as the coefficients of the elementary functions, are correctly rounded
whatever their number of digits.

Workflow:

**1.** Edit `forth/kernel.fs`.

**2.** Test in the instruction-set simulator. It runs the kernel and feeds it input lines
(each at most 80 characters, like typed lines):

```powershell
python tools/hf32.py run forth/kernel.fs -f sim/smoke.txt
python tools/hf32.py run forth/kernel.fs -i "1e 3e f/ f."
```

The simulator computes floats bit for bit like the floating-point unit.
`python tools/test_float_words.py` checks the float literals, `fs.` and the elementary
functions against Python on random values. `sim/manual_examples.txt` and
`sim/manual_checks.txt` hold the examples of this manual, to run the same way.

**3.** Optionally run the same input on the Verilog CPU (Vivado simulator, a few minutes):

```powershell
.\sim\run_sim.ps1
```

`.\sim\run_mcu.ps1` tests the multiplier and floating-point unit alone, against vectors
from the simulator's bit-exact model (`tools/test_fpu.py`, which first checks the model
against IEEE single precision).

**4.** Rebuild the ARM program, which compiles the kernel and embeds its image, then the boot
image, and write it into the flash (JP4 on JTAG). No new bitstream is needed. In the
repository's folder:

```powershell
xsct hybrid/sw/build_sw.tcl
.\hybrid\sw\build_boot.ps1
.\hybrid\sw\program_flash.ps1
```

`tools/hf32.py build` also writes `build/forth.map`, the address of every word.

## Python scripts

A Python script drives the machine the IDE shows, SIM or board, with the package `fanahcom`.
The script runs in your own Python installation (Python 3.9 or later with numpy), not inside
the IDE; the package talks to the IDE over a local connection on the PC (127.0.0.1 only, with a
token), so the IDE keeps the serial port, and the script, the panel and the Forth window never
compete for it. The panel shows what a script sets, and the IDE compiles the patch exactly as
for the panel.

### The Python window

*Machine → Python window* (Arty Z7 profile) opens an editor for one script, with *Run* (F5),
*Stop* (Shift+F5), *Open…*, *Save* (Ctrl+S) and the script's output below. The box *Python*
names the interpreter: the `python.exe` found on the PATH, or the one chosen with *…*; the
choice is kept. *Run* saves the script and starts it; the package installed beside the IDE comes
first on the script's path, and the script finds this IDE without any setting.

### A script

```python
from fanahcom import Board

b = Board.connect()                  # this IDE: its SIM, or the board it is connected to
b.load("sweep.acpatch")              # a patch file, shown and applied in IC
b.pot["P2"] = 0.25                   # a potentiometer (a digital one, written as pot! writes it)
r = b.single(ic=0.001, op=0.2)       # a single run; returns when the machine holds
print(r.peak["S1"], r.overload)      # a peak, and whether anything overloaded
x = r.capture["S1"]                  # the scope's channel as a numpy array, r.capture.t the time
```

A script changes the IDE's panel as you would: the values it sets show on the panel, and the IDE
saves them with the patch.

### The calls

| Call | What it does |
|---|---|
| `Board.connect()` | The IDE that started the script, else the running IDE, else the board through the IDE's program without a window (`port="…"` names the port, `sim=True` a SIM of its own) |
| `b.load(path)` | Shows and applies a patch file in IC; a patch with changes not saved in the IDE is not replaced |
| `b.names`, `b.machine`, `b.hybrid` | The elements, "SIM" or the board, a FANAHCOM board |
| `b.d[n]`, `b.pot[n]`, `b.input[n]`, `b.switch[n]`, `b.set(n, v)`, `b.get(n)` | Settings as on the panel, with its limits; on the board a digital input or digital potentiometer is written as Forth's `d!` and `pot!` write it |
| `b.ic()`, `b.op()`, `b.hold()` | The modes |
| `b.single(ic=, op=)` | A single run; returns a run with `values`, `peak`, `overloads`, `overload`, `capture` |
| `b.rep(ic=, op=)`, `b.wait(timeout)` | Repetitive operation; until the machine holds |
| `b.value[n]`, `b.state[n]`, `b.peak[n]`, `b.cmp[n]`, `b.overload` | Read now: an output, an integrator's output, a peak, a comparator (True or False), any overload |
| `b.scope(channels, window)`, `b.capture()` | The scope's channels (up to 4 names) and time base (0: the OP time); its newest sweep |

Settings keep the panel's limits; a refused request raises `FanahcomError` with the reason
(`X9 is not on the panel`). The package's README (`python/README.md`) has every call.

### Scripts outside the IDE

A script can also run from a terminal or Jupyter while the IDE is open (`pip install` the
package from the IDE's `python` folder, or put that folder on `PYTHONPATH`); it finds the
running IDE by a file the IDE keeps beside its program. With no IDE running, `Board.connect()`
starts the IDE's program without a window on the board's port, for that script only, and it ends
with the script; `Board.connect(sim=True)` gives a SIM of its own.

A script's fast loop suits digital inputs and digital potentiometers (one word each); any other
setting gives the board the whole panel again, a few times a second at most.

## Hybrid examples

Each example is a patch (in the IDE's *Examples* menu as *FANAHCOM: …* and as a file in the
`examples` folder) with a Forth program (`.fs`, typed or loaded into the Forth
window) and a Python script (`.py`, opened in the Python window) that do the same.
For Forth: load the patch in the IDE, connected to the board, then send the
program from the Forth window's editor. The results below were measured on the
board; SIM gives the same.

### Parameter sweep: the damping of a step response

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

### Shooting method: a pendulum to 135°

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

### Controlled plant: a PI controller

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

## Sharing the board

The analog machine, the two Forth cores and the IDE share one board. This table says who uses which part of it, and how a part changes hands.

| Part | Who uses it |
|---|---|
| Engine registers | The IDE (through the ARM) and the Forth cores (hybrid link), between two frames; the Forth words take lock 7. |
| LEDs LD0 … LD3, LD4/LD5, shield IO0 … IO7 | The analog machine after reset (lamps, outputs, comparator pins). An owner register (engine address 0xF060) gives them to the Forth cores: bits 3..0 LD3 … LD0, 7..4 IO3 … IO0, 11..8 IO7 … IO4, 12 LD4/LD5, for example `$F 0 $F060 engine!` for LD0 … LD3. A pin the analog machine drives counts as taken in the Forth pin table; Forth can still read it. |
| XADC (A0 … A8, temperature, supplies) | One converter for both: the analog machine reads the inputs, the Forth cores get every result too (the inputs about 42 kS/s each). |
| Audio jack | The Forth cores' tone generator (`tone`, `wave`, `volume`, `beep`). The engine's audio output register (0xF058) plays a value slot instead while it is on. |
| Switches, buttons | Both read them. |
| Pmod JA | After reset the upper row (JA1 … JA4) is the Forth pattern generator's (channels 0..3), the lower row (JA7 … JA10) the analog machine's PmodAD1 (section 10.6). The owner register's bits 14..13 choose: 00 the AD1 (`ja-ad1`), 01 all of JA to the pattern generator's channels 0..7 (`ja-pg`), 10 all of JA to the codec for a Pmod I2S2 (`ja-line`, section 10.5). |
| Pmod JB | The upper row is the Forth cores' (pattern generator channels 8..11, peripherals), the lower row the analog machine's PmodDA2 after reset; the owner register's bit 15 (`jb-pg`, back with `jb-da2`) gives it to the pattern generator's channels 12..15. |
| A/D and D/A (PmodAD1, PmodDA2) | The A/D writes the patch's AD0/AD1 and, at the same time, a FIFO one Forth core reads (`ad-open`, unit 14; `ad-pair@`); `ad@` reads the latest codes on any core. Each D/A channel plays the patch's DA0/DA1 when the patch has one with a cord, otherwise the code Forth wrote last (`da!`). |
| Line in, line out (Pmod I2S2) | Line in goes to the patch's LI0/LI1 and, at the same time, into a FIFO the Forth cores read (`line@`). Each side of line out plays the patch's LO0/LO1 when the patch has one with a cord, otherwise a FIFO the Forth cores fill (`line!`). One core at a time takes the FIFOs (`line-open`, unit 13). |
| USB serial port | One port for both, 4,000,000 baud: the IDE's messages and the Forth terminals; the IDE carries the Forth and Python windows. |

## Files and examples

Patches are saved as readable text files (`.acpatch`, JSON) with **File →
Save** and opened with **File → Open**. A patch file holds the elements,
cords and their routes, potentiometer settings and parameters, the rack,
scope channels, run times and mode, and the notes.

The **Examples** menu has:

| Example | Shows |
|---|---|
| Harmonic oscillator | Two integrators in a loop; section 8.1. |
| Damped mass-spring system | Named parameters (k in N/m, d in N·s/m); a damper to turn while it runs. |
| Pendulum | Large swings with sin from a function generator. |
| Van der Pol oscillator | A limit cycle, with a multiplier. |
| Duffing oscillator | A forced, chaotic oscillator with a signal generator. |
| Lorenz attractor | The butterfly in XY; three integrators, two multipliers. |
| Rössler attractor | Another chaotic attractor. |
| Predator and prey | Lotka-Volterra population cycles. |
| Bouncing ball | A comparator reverses the speed at the floor. |
| Heat conduction in a rod | A partial differential equation by the method of lines. |
| Low-pass filter | A signal generator through a first-order filter. |
| Switch, lag and LED | The board's switch, a first-order lag, and an RGB LED that shows it (section 10.4). |
| FANAHCOM: parameter sweep | The damping of a step response, swept by Forth or Python (section 21.1). |
| FANAHCOM: shooting method | A pendulum to 135° (section 21.2). |
| FANAHCOM: controlled plant | A PI controller in Forth or Python (section 21.3). |
| FANAHCOM: line in through a 1 kHz filter | Line in through a first-order filter to line out (section 10.5). |
| MAX1000: tilt the board | A ball rolls on a plane between two walls; the plane is the MAX1000, its slope the accelerometer's AX (chapter 11). |

The IDE's `examples` folder holds the hybrid examples as files: each patch (`.acpatch`) with its
Forth program (`.fs`) and Python script (`.py`), and `line-filter.acpatch`. The repository's
`forth/examples` has Forth sources (`board-tour.fs`, `lights.fs`, `floats.fs`) and the pattern
generator's example patterns (`patterns`, section 13.6).

![Bouncing ball: the comparator reverses the speed at the floor](images/bouncing-ball.png)

## Keys

| Key | Action |
|---|---|
| F1 | This manual |
| F2 | Help on the selected element |
| F5 / F6 / F7 / F8 | OP / REP / HOLD / IC |
| F9 / F10 | Patch editor / rack |
| A … D, or 1 … 4 | Put the selected element on scope channel A … D |
| R / Shift+R | Rotate the selected symbol right / left |
| Del | Delete the selection |
| Esc | Stop placing |
| Ctrl+N / Ctrl+O / Ctrl+S | New / open / save |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl + mouse wheel | Zoom |
| Mouse wheel / Shift + wheel | Turn a potentiometer or a generator coarse / fine |

**Help → How to patch** has a short summary of the editing.

In the **Forth window**:

| Key | Action |
|---|---|
| F1 / F2 | This manual / help on the word at the cursor |
| F5 / Ctrl+F5 | Send the line or selection / the whole editor |
| Ctrl+S | Save the source |
| Ctrl+1 / Ctrl+2 | Show core 0 / core 1 |
| Up / Down | Earlier lines in the input line |
| Ctrl-R (terminal program) | Restart the core |

In the **Python window**: F5 runs the script, Shift+F5 stops it, Ctrl+S saves it.

## Troubleshooting

The IDE's and the board's problems first, then the Forth cores'.

| Symptom | Cause and remedy |
|---|---|
| The IDE cannot connect | The board has not booted FANAHCOM (LD0 dark): check JP4 (QSPI) and the flash (chapter 2). Or another program has the board's serial port: close it. |
| The Machine menu has no *Forth window* | The IDE is not connected to a FANAHCOM board: **Machine → Board on COMx** first. A board running FANACOM has no Forth cores. |
| Turning a potentiometer does nothing on the board | It is a digital potentiometer (FORTH on its symbol): Forth sets it (chapter 12). Load the patch again to give it the panel's value. |
| The patch is too big for the board | The status line says what is missing. The MAX1000 has half the Arty's elements, the Teensy 4.1 no switches, buttons or line in and out (chapter 11), the Pico 2 W only three analog inputs (section 11.3). |
| The Teensy Loader asks to press the button | Press the white button on the Teensy: it starts the loader whatever the firmware does (section 11.2). |
| Anything with the Pico 2 W or its WiFi | Section 11.3.8. |
| A script stops with `FanahcomError` | The reason is in the message: an element not on the panel, a value outside its limits, or a patch with changes not saved in the IDE (`b.load` does not replace it). |
| A script does not find the IDE | Start it from the Python window, or let `Board.connect()` start the IDE's program without a window; a terminal needs the package from the IDE's `python` folder (chapter 20). |
| The analog outputs show a fast square wave | They are pulse streams: put the RC low-pass at each pin (section 10.2). |
| A Forth word stops with a name and `?` | The patch the IDE loaded has no element of that name, or the IDE has loaded no patch since the board started (`.names` shows the table). |
| ` no patch from the IDE` | Forth has no name table yet: load a patch in the IDE (or store one as the startup patch). |
| Forth and the IDE fight over the runs | Both drive the same machine: leave the IDE's run keys alone while a program runs it (section 12.4). |

In the **Forth cores**:

| Symptom | Cause and remedy |
|---|---|
| No banner, nothing happens | The banner came before the window connected: *Restart* (Ctrl-R in a terminal program, at 4,000,000 baud). If LD0 is dark, FANAHCOM is not running: check JP4 (QSPI) and the flash (chapter 2). |
| `VERIFY FAILED` at the start | The kernel image didn't read back correctly; the CPU stays in reset. Switch the board off and on. |
| A PWM change does not show at once | It waits for the end of the running cycle, so a channel at 1 Hz takes up to a second (section 16.13). |
| The board hangs at power-up, or misbehaves from the start | The saved source does it: switch on with BTN3 held to skip it (section 15.7). |
| Forth stops responding | A word is in an endless loop or waiting for `key`. Press any key, or Ctrl-R (*Restart* in the Forth window). |
| Your words are gone | A restart or a power cycle reloads the original kernel. Keep useful definitions in a file and run it, save it as the board's source (section 13.8), or add them to `kernel.fs`. |
| Pasting a long text into a terminal program loses characters | The ARM queues up to 64 KB for Forth, so this only happens with very large pastes; the Forth window's *Run all* sends large texts in pieces. |
| Numbers look wrong, or every number gives `?` | Check `base`: after `hex` or `2 base !`, input and output both use that base, and an error doesn't reset it. `decimal` switches back. |
| A long line gives an error near its end | Only 80 characters fit on a line; the rest is dropped, possibly in the middle of a word. Split the line. |
| A shield output doesn't change | The pin is still an input: `n output` first. Check the pin number against the board label (section 16.11). |
| An analog reading is near 3300 mV on A0..A5 without a signal | The same pin is a digital output driving high (`14 input` … `19 input`). |
| An analog reading on A6..A11 stays at 0 | The − pin is above the + pin, or the − pin is not connected to GND. |
| ` pattern running` when storing pattern steps | The generator plays: `pg-stop` first (section 16.14). the Forth window's *Load & start* does it for you. |
| The pattern plays but the Pmod pins stay undriven | The channels are not enabled: `$FF00 pg-enable` for JB (or tick them in the Forth window). Every start of Forth disables them. The lower rows of JA and JB belong to the PmodAD1 and PmodDA2 until `ja-pg` and `jb-pg` (section 16.28). |
| An A/D input reads 0 or nonsense, `ad-errors` counts up | The AD1 is not in the lower row of JA, or JA is not its: `ja-ad1`. `.ad` must show *A/D … running*. |
| A D/A output stays at 1.65 V | The patch's D/A element has no cord and Forth wrote nothing, or JB's lower row is the pattern generator's: `jb-da2`. |
| `pg-status` shows bit 4 (late), the board view *late* | A repeat or jump loop with steps too short for the generator: one pass needs at least one tick more than it has steps (section 16.14, *Timing*). |
| A wait step never goes on | The trigger source or edge is wrong, or the pin never changes (open shield inputs read 1). `pg-trig` goes on by hand. |
| A 16-bit source that writes I/O registers directly does nothing, or overwrites words | The I/O registers moved from `$8000` to `$100000` (section 15.3); `$8000` is now ordinary RAM. Use the pin, PWM and pattern words, or the new addresses. |
| A float literal gives `?` | `base` is not 10 (floats are read in decimal only), or the word has no digit, or a character that does not belong in a float (section 16.15). |
| `0.1e 0.2e f+ f.` and friends look slightly off with 9 digits | Floats have about 7 significant digits, and most decimal fractions are not exact in binary: `0.1e` is 0.100000001. Print with the default `precision` of 7. |
| A result is `NaN`, `Inf` or 0 unexpectedly | An operation outside the range: 0/0, the square root or logarithm of a negative number, an overflow beyond 3.4 × 10^38 (infinity) or a result below 1.2 × 10^-38 (zero). Every later operation passes a NaN on (section 16.15, *Semantics*). |
| ` float stack overflow`, or floats left over | Words that leave floats behind, for example a comparison expected to consume them. `f.s` shows the float stack; the Forth window shows it under the data stack. |
| `fsin` of a large angle is wrong | The argument reduction is accurate for \|x\| up to about 10000 (section 16.15, *Accuracy*). Reduce large angles yourself, in whole turns, before converting them to radians. |
| ` pin taken` | The pin belongs to another peripheral or PWM channel, or to the other core: `owner` tells which (section 16.16). Close that one first, or use another pin. |
| ` in use by the other core` | The other core opened this peripheral (section 16.16, *Peripheral owners*). |
| ` no ack` from `i2c@` or `i2c!` | No device answers at that address: check the wiring, the address (7-bit: `$68`, not `$D0`) and the pull-ups; `i2c-scan` lists what answers. |
| ` i2c timeout` | SCL stayed low for 21 ms: a slave holds it, or SCL is shorted or lacks its pull-up. |
| A UART receives garbage, or `uart-status` shows bit 4 | The baud rates differ, or TX and RX are swapped. Both sides need a common GND. |
| No sound from the audio jack | `tone` needs a float (`440e tone`, not `440 tone`); `volume` may be 0. The jack gives line level: use headphones or an active speaker. |

## Technical data

| Property | Value |
|---|---|
| Platforms | Digilent Arty Z7-20 and TUL PYNQ-Z2 (both Zynq-7020), the values below; PJRC Teensy 4.1 (in software, section 11.2); Raspberry Pi Pico 2 W (in software, section 11.3) |
| **Analog machine** | |
| Engine clock | 200 MHz (MAX1000: 100 MHz) |
| Frame | 1 µs (1 MHz), 2 µs for very large patches, exact to the crystal |
| Integration | semi-implicit (symplectic) Euler; an undamped 1 Hz oscillator keeps its amplitude within 0.24 ppm over 100 s |
| Values | 32-bit fixed point Q2.30: resolution 9.3·10⁻¹⁰ MU, limited at ±1.25 MU |
| Coefficients | Q5.20: 0 … 10, resolution 9.5·10⁻⁷ |
| Integrator states | 48 bit, Q2.46 |
| Function tables | 1025 points, linear interpolation |
| Signal generators | 48-bit phase, frequency steps of 3.6·10⁻⁹ Hz, up to 50 kHz |
| Capture | 4 channels × 4096 samples, full 32-bit values |
| Stream | 4 channels × 16 bit, up to 40,000 samples a second, continuous |
| Analog inputs | 9, 12 bit, about 42 kS/s each |
| Analog outputs | 4, sigma-delta at 25 MHz, 0 … 3.3 V for ±1.25 MU |
| Link | USB serial, 4,000,000 baud |
| Startup patch | in the QSPI flash, up to 1 MB, CRC-checked, with its names |
| Line in, line out | with a Pmod I2S2 on JA (instead of the PmodAD1): 2 + 2 channels, 24 bit, 48.828 or 97.656 kHz, ±1 MU ≈ 2 V peak |
| A/D, D/A (DC-coupled) | with a PmodAD1 on JA7 … JA12 and a PmodDA2 on JB7 … JB12: 2 + 2 channels, 12 bit, 0 … 3.3 V, 1 MS/s (A/D also 500 kS/s), D/A settling about 8 µs |
| **Forth cores** | |
| Cores | 2 × HF32, 32-bit stack machines, 50 MHz, one instruction per clock |
| Memory | 128 KB a core (about 92 KB free), 4 KB shared |
| Stacks | data, return and float stack, 32 entries each in hardware |
| Floating point | IEEE single precision in hardware: f+ 6, f* 5, f/ and fsqrt 31 clocks |
| Between the cores | mailboxes of 32 cells each way, 8 locks |
| Peripherals | 36 shield pins, 4 PWM channels, 2 UARTs, 2 SPI masters, I2C, DDS, tone generator, pattern generator (16 channels, 5 ns steps) |
| Hybrid link | 64-bit engine words between two frames, lock 7 |
| Saved sources | one per core in the QSPI flash, up to 65,520 bytes, autostart |

### Versions and limits

| | Version |
|---|---|
| FANAHCOM | 1.4.4 (1.4.3: without the active output filter of the Pico 2 W in the manual; 1.4.2: the Forth window shows the Pattern tab and the Core 1 switch with every board; 1.4.1: without the Forth window's board views of the Teensy 4.1 and the Pico 2 W; 1.4: without the scope channel keys A to D; 1.3.1: without the Pico 2 W; 1.2: without the PmodAD1 and PmodDA2; 1.1: without the PYNQ-Z2's boot image and the Teensy 4.1; 1.0: without line in and line out) |
| Firmware (ARM program) | 2.3, continuing FANACOM's numbering; the hello says wrapper 3.5, firmware 2.3 and the board (2.2: without the PmodAD1 and PmodDA2; 2.1: without the board, read as an Arty Z7-20; 2.0: without line in and line out) |
| IDE | 1.4.4 |
| Python package `fanahcom` | 1.4.4 |
| Analog machine | FANACOM 1.3.1 (Arty Z7-20), with the hybrid link; the MAX1000's accelerometer from FANACOM 1.4 |
| Teensy 4.1 firmware | 3.1: the analog machine in software, one Forth core, the stream and the board's LED; the hello says wrapper 2.2, firmware 3.1 |
| Pico 2 W firmware | 4.3: the analog machine in software, one Forth core, WiFi; the hello says wrapper 2.1, firmware 4.3 |
| Forth | ZYNQ-DualCore-FORTH32 4.2.1, with the machine's words |

Limits of this version:

- The Teensy 4.1 has one Forth core and no Pmod modules, switches or buttons (section 11.2), nor has the
  Pico 2 W, which also has no stream (section 11.3). The MAX1000, which the IDE also drives, runs FANACOM, without Forth and digital inputs (section 11.1).
- Header JA takes the PmodAD1 or the Pmod I2S2, not both at a time (section 1.1).
- A script's fast loop suits digital inputs and digital potentiometers (one word
  each); any other setting gives the board the whole panel again, a few times a
  second at most.
- A Forth input line is at most about 80 characters.
- The engine's audio output has no patch element in the IDE yet.
- At 97.656 kHz a Forth loop that writes every sample cannot keep line out's
  FIFO filled; the patch's line out and line in work at both rates.

---

FANAHCOM is an original design. Its look follows the general style of classic
analog computers; no manufacturer's names, marks or panel layouts are copied.
Arty and Zynq are trademarks of their owners.

## Building from the sources

The source is at github.com/andiepp/FANAHCOM. The repository has three parts: `analog` (the
analog machine and the IDE, from FANACOM 1.3.1, with 1.4's MAX1000 accelerometer), `forth` (the Forth cores and the Forth window,
from ZYNQ-DualCore-FORTH32 4.2.1) and `hybrid` (what joins them). The README lists the steps:

- the IDE: .NET 10 SDK, `dotnet build analog/ide/AnalogComputer.Ide -c Release`;
- the FPGA design: AMD Vivado 2023.2, `hybrid/build_hw.tcl` (about half an hour; the 200 MHz
  engine meets timing with a few picoseconds to spare);
- the ARM program and the boot image: AMD Vitis 2023.2, `hybrid/sw/build_sw.tcl` (it compiles
  the Forth kernel with Python 3 first) and `hybrid/sw/build_boot.ps1`;
- for the PYNQ-Z2 (section 2.3), the same steps with the board option: `build_hw.tcl -tclargs
  pynq-z2`, `build_sw.tcl pynq-z2`, `build_boot.ps1 -Board pynq-z2`; its files go to
  `hybrid/build/pynq-z2`;
- the Teensy 4.1's firmware: arduino-cli with PJRC's Teensy platform 1.62,
  `mcu/teensy41/build.ps1 -Cli <arduino-cli> [-Port COMx]` (it builds the Forth kernel with Python 3
  first; design/mcu-port.md describes the port);
- the Pico 2 W's firmware: section 11.3.2 (design/pico2w-results.md describes the port);
- this manual: `python tools/Build-Manual.py` (Python 3 with ReportLab);
- the tests: the IDE's and engine's unit tests, the firmware's PC tests, the hybrid link and the
  Forth words against the engine's RTL (`hybrid/sim`), the Forth regression (RTL against the
  instruction set simulator), the Python package's tests (on the SIM, and on the board with
  `FANAHCOM_TEST_PORT`).

---

FANAHCOM is an original design. Its look follows the general style of classic analog computers;
no manufacturer's names, marks or panel layouts are copied. Arty, Pmod and Zynq are trademarks of
their owners; MAX 10 and Quartus of Intel; MAX1000 of Trenz Electronic; Raspberry Pi of Raspberry Pi Ltd.
