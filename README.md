# FANAHCOM — the FPGA hybrid computer

**FANAHCOM** (the H stands for *hybrid*) puts a digital computer beside an analog
computer on one Digilent Arty Z7-20 (Zynq-7020), as the classic hybrid installations
paired an analog machine with a digital one:

- **the analog machine**: FANACOM's engine in the FPGA, patched on a panel with the
  classic symbols (16 integrators, 32 summers, potentiometers, multipliers, function
  generators, comparators; a 1 µs frame; the IDE's SIM gives the same numbers to the bit);
- **the digital computer**: two 32-bit Forth cores with floating point (HF32, 50 MHz)
  in the same FPGA, with a *hybrid link* into the engine: a Forth program sets digital
  inputs and potentiometers, starts runs and reads values between two frames;
- **stereo line in and line out** with a Digilent Pmod I2S2 on header JA (24 bit, 48.828 or
  97.656 kHz): patch elements for the analog machine, sample words for the Forth cores;
- **DC-coupled analog in and out** with a Digilent PmodAD1 and PmodDA2 in the lower rows of JA
  and JB (2 + 2 channels, 12 bit, 1 MS/s, 0 … 3.3 V): the A/D inputs AD0, AD1 and the D/A
  outputs DA0, DA1 in a patch, `ad@` and `da!` in Forth; the upper rows stay with the Forth
  pattern generator;
- **on the PC**: the IDE with its Forth window and a Python window, and the package
  `fanahcom` for Python scripts, notebooks and numpy.

```forth
.names                           \ the patch the IDE loaded: D0 I1 P2 S1 …
0.6e P2 pot!  0.25e D0 d!        \ a digital potentiometer, a digital input
0.001e 0.2e single               \ IC 1 ms, OP 0.2 s, then HOLD
: wait  begin done? until ;  wait  S1 @peak f.
```

```python
from fanahcom import Board
b = Board.connect()              # the running IDE: SIM or the board
b.load("examples/sweep.acpatch")
b.pot["P2"] = 0.25
r = b.single(ic=0.001, op=0.2)
print(r.peak["S1"], r.capture["S1"][:5])
```

<p align="center">
  <img src="docs/images/readme/hero.png" width="100%" alt="The FANAHCOM IDE running a parameter sweep, with the Forth window of the two cores in front">
</p>

<table>
  <tr>
    <td width="50%" align="center"><img src="docs/images/readme/forth-window.png" alt="The Forth window: editor, the two cores’ terminals, stacks and dictionary"><br><sub>The Forth window: editor, the two cores’ terminals, stacks and dictionary</sub></td>
    <td width="50%" align="center"><img src="docs/images/readme/pattern.png" alt="The pattern generator’s editor in the Forth window"><br><sub>The pattern generator’s editor in the Forth window</sub></td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/images/readme/line-rack.png" alt="Line in through a 1 kHz filter to line out, on the rack with the Pmod I2S2’s plates"><br><sub>Line in through a 1 kHz filter to line out, on the rack with the Pmod I2S2’s plates</sub></td>
    <td width="50%" align="center"><img src="docs/images/readme/pmod-rack.png" alt="An integrator in a loop through the PmodDA2 and the PmodAD1, on the rack with their plates"><br><sub>An integrator in a loop through the PmodDA2 and the PmodAD1, on the rack with their plates</sub></td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/images/readme/lorenz.png" alt="The Lorenz attractor on the analog machine"><br><sub>The Lorenz attractor on the analog machine</sub></td>
    <td width="50%"></td>
  </tr>
  <tr>
    <td width="50%" align="center"><img src="docs/images/readme/teensy-lorenz.png" alt="The Lorenz attractor computed in real time on a Teensy 4.1"><br><sub>The Lorenz attractor computed in real time on a Teensy 4.1</sub></td>
    <td width="50%" align="center"><img src="docs/images/readme/teensy-sweep.png" alt="The parameter sweep run by the Teensy 4.1’s Forth core"><br><sub>The parameter sweep run by the Teensy 4.1’s Forth core</sub></td>
  </tr>
</table>

## Download

The [releases page](https://github.com/andiepp/FANAHCOM/releases) has:

- **FANAHCOM-Board-1.4.4.zip**: the boot image for the Arty Z7-20's flash and the script that
  writes it (AMD Vitis 2023.2 needed for that, free of charge);
- **FANAHCOM-Board-PYNQ-Z2-1.4.4.zip**: the same for a TUL **PYNQ-Z2** (the same Zynq-7020; no PWM
  audio, no analog inputs A6 … A11, manual section 2.3);
- **FANAHCOM-Board-Teensy41-1.4.4.zip**: the firmware for a PJRC **Teensy 4.1**, written with the
  Teensy Loader (manual section 11.2);
- **FANAHCOM-Board-Pico2W-1.4.4.zip**: the firmware for a **Raspberry Pi Pico 2 W**, copied onto the
  board like onto a USB stick (manual sections 2.6 and 11.3);
- **FANAHCOM-IDE-1.4.4-win-x64.zip**: the IDE for Windows 10/11 (64 bit, no installation, its
  own .NET runtime), with the Python package, the examples and the manual;
- **FANAHCOM-Manual-1.4.4.pdf**: the user manual.

On the **Teensy 4.1** (one Cortex-M7 at 600 MHz) FANAHCOM runs in software: the same analog
machine, bit for bit, in frames of 2 … 20 µs, and one Forth core in a simulator of the HF32
with the same kernel; no line in and out, no Pmod converters, and the board's LED is its only element of its own.
The examples' Forth programs run on it unchanged.

On the **Raspberry Pi Pico 2 W** (two Cortex-M33 at 150 MHz) it runs in software too: one core
computes the same analog machine, bit for bit, in frames of 5 … 100 µs, the other has one Forth core,
USB and **WiFi**: the IDE reaches the board without a cable. Three analog inputs, four scope outputs
as PWM and four comparator pins; no switches, LEDs, Pmod converters or stream.

## Examples

`examples/` has three problems, each as a patch with a Forth program and a Python script that
do the same (manual, chapter 21), and `line-filter.acpatch`, line in through a 1 kHz filter
to line out (manual, section 10.5):

| Example | Forth | Python | Result on the board |
|---|---|---|---|
| Parameter sweep: the overshoot of a step response against the damping | `sweep.fs` | `sweep.py` | within 1e-5 of 1 + exp(−πζ/√(1−ζ²)) |
| Shooting method: the start velocity that brings a pendulum to 135° at 0.4 s | `shoot.fs` | `shoot.py` | V(0) = 0.369868, as a Runge-Kutta solution |
| Controlled plant: a PI controller for two lags in series | `control.fs` (every 10 ms) | `control.py` (about every 50 ms) | 14.9 % and about 21 % overshoot (16 % continuous) |

## The repository

| Folder | What |
|---|---|
| `analog` | the analog machine and the IDE, from FANACOM 1.3.1 (with 1.4's MAX1000 accelerometer): engine library and tests, IDE, FPGA engine, the IDE's manual |
| `forth` | the Forth cores, the kernel, the Forth app (the IDE's Forth window) and its manual, from ZYNQ-DualCore-FORTH32 4.2.1 |
| `hybrid` | what joins them: the FPGA top level and pins, the ARM firmware, the hybrid link's tests, tools, the board tests of line in and out and of the PmodAD1/DA2 (`hybrid/board`) |
| `python` | the package `fanahcom` and its tests |
| `examples` | the examples |
| `mcu` | the ports in software: the engine in C, the HF32 simulator, the firmware for the Teensy 4.1 (`mcu/teensy41`) and the Pico 2 W (`mcu/pico2w`) |
| `design` | the design and its decisions (`design.md`; line in and out: `pmod-i2s2.md`; the PmodAD1/DA2: `pmod-ad1-da2.md`; the Teensy 4.1: `mcu-port.md`, `mcu-results.md`; the Pico 2 W: `pico2w-results.md`) |
| `docs` | the user manual |

## Building

From the repository's folder, with the tools on the PATH (or their folders given to the scripts):

1. **The IDE** (.NET 10 SDK): `dotnet build analog/ide/AnalogComputer.Ide -c Release`.
2. **The FPGA design** (AMD Vivado 2023.2, about half an hour):
   `vivado -mode batch -nojournal -nolog -source hybrid/build_hw.tcl`.
3. **The ARM program** (AMD Vitis 2023.2; compiles the Forth kernel with Python 3 first):
   `xsct hybrid/sw/build_sw.tcl`, then the boot image: `.\hybrid\sw\build_boot.ps1`.
4. **Into the board's flash** (jumper JP4 on JTAG): `.\hybrid\sw\program_flash.ps1`, then JP4 on
   QSPI and switch the board off and on.
5. **The manuals**: `python tools/Build-Manual.py` (the user manual, docs/Manual.pdf; needs the
   Python package `reportlab`), `python analog/tools/Build-Manual.py` (the IDE's own) and
   `python forth/tools/manual_pdf.py` (the Forth window's); these two need the Python package
   `markdown` and Microsoft Edge.
6. **The Teensy 4.1's firmware** (arduino-cli with PJRC's Teensy platform 1.62; builds the Forth
   kernel with Python 3 first): `.\mcu\teensy41\build.ps1 -Cli <arduino-cli> [-Port COMx]`.
7. **The Pico 2 W's firmware** (arduino-cli with the package arduino-pico 6.5.0; the Forth kernel as
   above): `.\mcu\pico2w\build.ps1 -Cli <arduino-cli> [-Drive <X:>]`, X: the board's drive in BOOTSEL mode;
   for a release with `-Clean`.
8. **The release archives**: `.\tools\Make-Release.ps1`.

## Tests

| What | How |
|---|---|
| Engine and IDE logic | `dotnet test analog/engine/AnalogComputer.Engine.Tests`, `dotnet test analog/ide/AnalogComputer.Panel.Tests`, `FANAHCOM.exe --selftest result.txt` |
| Firmware parts on the PC | `.\hybrid\sw\test\run_tests.ps1` |
| The hybrid link and the Forth words against the engine's RTL | `.\hybrid\sim\run_link_test.ps1` and `-Test names` (Vivado's simulator, about 15 minutes each) |
| Line in and out | `.\analog\fpga\sim\run_i2s2.ps1` (the codec block against a model of the chips), `.\hybrid\sim\run_line_test.ps1` (Forth's samples through the whole design, looped back) |
| The PmodAD1 and PmodDA2 | `.\analog\fpga\sim\run_pmodad.ps1` (the block against models of both chips), `.\hybrid\sim\run_pmodad_test.ps1` (the Forth words through the whole design, D/A looped to A/D) |
| The Forth cores | `forth/sim/run_regress.ps1`, `run_dual.ps1`, `run_periph.ps1` (RTL against the instruction set simulator) |
| The Python package | `python -m unittest discover -s python/tests` (on the SIM; with `FANAHCOM_TEST_PORT` set to the board's serial port also on the board) |
| On the board | `dotnet run --project hybrid/tools/HybridCheck -- <port>` (the machine's Forth words through the IDE's own board code), `-- --forth <port> <patch> <program.fs>` (a Forth program; `hybrid/board` has the line in and out tests, with a cable from line out to line in, and the PmodAD1/DA2 tests, with wires from the DA2's outputs to the AD1's inputs) |

## Licence

MIT, see [LICENSE](LICENSE). Dr. Andreas Eppinger.
