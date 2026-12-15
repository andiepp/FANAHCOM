# FANAHCOM on the PYNQ-Z2 (route A built and flashed, 2026-12-15)

The TUL PYNQ-Z2 carries the same Zynq-7020 (xc7z020clg400-1) as the Arty Z7-20, and most of its
PL pins are wired the same way: TUL laid it out after the Arty. This note lists what differs,
the two ways to bring FANAHCOM onto it, and the decisions that are still open.

State of the board when it arrived: a microSD card with a PYNQ Linux image (most likely
PYNQ 3.0.1, the image kept on G:), Ethernet on the home network (it answers as `pynq`, with SSH
and Jupyter on port 9090), its USB UART is the FTDI with serial `1234-TUL`, and a Pmod I2S2 on
Pmod A.

## 1. What is the same

| Part | Arty Z7-20 | PYNQ-Z2 |
|---|---|---|
| LEDs LD0..LD3, RGB LD4/LD5, BTN0..3, SW0/1 | R14 P14 N16 M14, ... | the same pins |
| Shield IO0..IO13, A0..A5 (digital), SPI header, SCL/SDA | T14 ... N17, Y11 ... U10 | the same pins |
| A0..A5 as analog inputs | VAUX 1, 9, 6, 15, 5, 13 through a 3.3 V divider | the same pins and divider |
| Pmod JA, JB | Y18 ... W19, W14 ... W13 | the same pins |
| PS: UART0 on MIO 14/15, QSPI, SD on MIO 40..47, Ethernet | | the same; DDR and MIO come from the board preset |
| PL clocks | FCLK0..2 from the PS | the same; the design uses no board oscillator |

So the analog machine, both Forth cores, the pattern generator and the Pmod I2S2 on JA move over
with no RTL change. The flash layout (sources 0xE00000/0xE10000, names 0xE20000, startup patch
0xF00000) fits the PYNQ-Z2's 16 MB QSPI flash (to be confirmed over JTAG).

## 2. What differs

| FANAHCOM part | Arty Z7-20 | PYNQ-Z2 | Consequence |
|---|---|---|---|
| Pins 26..41 (`ck_ioh`) | inner shield row IO26..IO41 | no such row; 14 of the 16 FPGA pins reach the Raspberry Pi header | pins 28..41 stay usable on the RPi header (table below); 26 (U5) and 27 (V5) are dropped |
| Pin 26, U5 | IO26 | the ADAU1761 codec's MCLK | must not be driven: left out of the PYNQ-Z2 constraints |
| Analog A6/A7, A8/A9, A10/A11 (VAUX 12, 0, 8) | pairs on the shield, 0..1 V | not on the shield: F19/F20, C20/B20, B19/A20 are plain RPi header GPIO | inputs 6..8 not available; the dedicated VP/VN pair on header J5 could stand in for one (0..1 V) |
| Audio out (`aud`): R18 AUD_PWM, T17 AUD_SD | PWM into a low-pass filter and amplifier | R18 and T17 are the codec's BCLK and WCLK | no PWM audio; left out. The ADAU1761 (line in, headphone out) could replace it later, but needs I2C set-up from the ARM |
| Pmod JA | free | its 8 pins are shared with the RPi header; RPi pins 3, 5, 27, 28 have pull-ups | nothing may sit on the RPi header while the Pmod I2S2 is on JA; JA10 (the A/D's SDOUT) and JA9, JA3, JA4 carry a pull-up: check the board tests' noise and the SDOUT timing |
| Boot | JP4: JTAG / QSPI / SD | JP1: JTAG / QSPI / SD | the same flashing procedure, with JP1 |

Pins 26..41 on the PYNQ-Z2 (from the user manual 1.1, table 22, which corrected the RPi pin map;
to be checked against the schematic before anything is wired):

| FANAHCOM pin | 28 | 29 | 30 | 31 | 32 | 33 | 34 | 35 | 36 | 37 | 38 | 39 | 40 | 41 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| FPGA pin | V6 | U7 | V7 | U8 | V8 | V10 | W10 | W6 | Y6 | Y7 | W8 | Y8 | W9 | Y9 |
| RPi header pin | 8 | 11 | 13 | 15 | 19 | 21 | 23 | 16 | 10 | 18 | 33 | 35 | 37 | 40 |

## 3. Two ways onto the board

### Route A: the same bare-metal FANAHCOM, flashed into the QSPI flash

A board variant of the existing build: `build_hw.tcl` takes the board (arty-z7-20 or pynq-z2),
uses the board preset `tul.com.tw:pynq-z2:part0:1.0`, a PYNQ-Z2 constraints file (section 2),
and ties off what the board lacks (pins 26/27, inputs 6..8, the audio pins). The firmware reports
the board's name, the IDE shows it and marks A6..A8 and the audio output as absent. Boot image and
flashing as on the Arty, with JP1 for JP4.

- The microSD card is not touched: JP1 on QSPI boots FANAHCOM, JP1 on SD boots PYNQ Linux.
- The IDE, the Forth window and the Python package work unchanged over the USB UART at 4 Mbaud.
- Effort: small (a build variant, a new bitstream, a flash, the board tests in hybrid/board).

### Route B: stage 7 (design section 5, option C) on the PYNQ Linux image

The PYNQ image answers the open "PetaLinux or Buildroot" question: Linux, Python 3, numpy, SSH
and Jupyter are already on the card. The same PL design (from route A, with its `.hwh`) is loaded
from Linux with `pynq.Overlay`, which also sets the FCLKs.

- The firmware's servers (the 4 Mbaud multiplexer, the Forth bridge, the stored Forth sources
  and names, the startup patch, the stream) become a Linux program on the ARM that reaches the
  registers through `/dev/mem` or UIO and serves the IDE over TCP on the LAN. The IDE and the
  PC Python package need a network transport beside the serial one.
- Python on the board uses the same `fanahcom` API, through MMIO instead of the serial link.
- To check first: whether the image's Linux XADC driver (PS-XADC, IIO) reprograms the XADC that
  the PL scanner uses; the PS UART is the Linux console, so there is no 4 Mbaud link; timing of
  the stream from user space.
- Effort: large.

## 4. Recommendation and open decisions

Route A first, route B as stage 7 on top of it: route A gives a second FANAHCOM board quickly,
changes nothing on the Arty build, and its bitstream is the one route B loads from Linux.

| | Decision | Status |
|---|---|---|
| P1 | Route A first, B later; or B directly; or A only | **decided by the user 2026-12-15: route A** (built, tested, flashed); B stays stage 7 |
| P2 | Pins 26..41: the RPi header mapping above, or not available on the PYNQ-Z2 | default taken: 28..41 on the RPi header; 26 and 27 do not exist (forth_system `BOARD = 1` masks them) |
| P3 | Analog input 6 on VP/VN (J5), or inputs 6..8 absent | default taken: inputs 6..8 stay XADC pairs, now on the RPi header (24/22, 12/32, 36/38), unprotected, 0..1 V; VP/VN unused |
| P4 | Audio: none on the PYNQ-Z2, or the ADAU1761 codec as a later step | default taken: none (no `aud` port in the PYNQ-Z2 build) |

## 5. As built (2026-12-15)

- `forth/rtl/forth_system.v`: parameter `BOARD` (0 Arty, 1 PYNQ-Z2); on the PYNQ-Z2 pins 26 and
  27 are left out of `PIN_EXISTS`, so they are never driven and read 0.
- `hybrid/pins-pynq-z2.xdc`: pins.xdc with the differences of section 2 (no `aud`, U5 without
  pull-up).
- `hybrid/build_hw.tcl -tclargs pynq-z2`, `hybrid/sw/build_sw.tcl pynq-z2`,
  `hybrid/sw/build_boot.ps1 -Board pynq-z2`, `hybrid/sw/program_flash.ps1 -Board pynq-z2`;
  outputs in `hybrid/build/pynq-z2/`. Without the board option everything builds the Arty as
  before: the Arty rebuilt with the new scripts gave the same bitstream as fw 2.1 (only the
  header's build date differs).
- `hybrid/sw/run_jtag.tcl [pynq-z2]`: loads a build over JTAG and starts it, without touching
  the flash (boot jumper on JTAG); the PYNQ-Z2 was tested this way before it was flashed.
- Implementation: WNS +0.011 ns, WHS +0.044 ns, 132 of 140 BRAM (as on the Arty). The TUL board
  preset brings four critical warnings about negative DDR DQS-to-clock delays (PSU-1 … PSU-4);
  they come with TUL's preset values and the DDR works.
- The firmware is unchanged (2.1); its QSPI driver works with the PYNQ-Z2's flash, a Spansion
  S25FL128S (16 MB, 64 KB sectors) like the Arty's.
- Boot image: BOOT.bin 4,280,904 bytes, SHA-256 0B35B8C8...C0B7; written into the PYNQ-Z2's
  flash 2026-12-15 (what TUL had there is gone).

Board results, Pmod I2S2 on JA with a stereo loopback cable, first loaded over JTAG, then
repeated after booting from the flash:

| Test | PYNQ-Z2 | Arty Z7-20 |
|---|---|---|
| HybridCheck | PASS | PASS |
| T4 pairs in 10 s | 484,318 / 976,656 | 483,359 … 488,328 / 976,657 |
| T5 silence at 48.828 kHz | −87.1 dBFS | −86.5 dBFS |
| T6 latency (click) | 23 / 18 samples | 23 … 24 / 18 |
| T6 crosstalk | −87 dB | −65 dB |
| Loop gain, steady (0.1 s slices over 5 s) | 1.118 ± 0.004 | 1.128 |
| Loop gain 254 Hz … 8.1 kHz | 0.95 … 1.10 | – |
| T9 patch on L, Forth on R | both come back | both come back |

Notes from the tests:
- T6 must run with a patch that has no line-out element: `line-gen.acpatch` owns L through LO0,
  so Forth's writes to L are (rightly) ignored.
- The D/A needs tens of milliseconds after `line-open` before it plays at full level. T6
  averages over its first second, so its gain varied from 0.39 to 1.02 between runs, and its
  H2/H3 (−56 / −73 dB) include that start; measured in slices the gain is steady. To compare
  with the Arty in the same way.
- T5 at 97.656 kHz right after the rate change reads −41.8 dBFS, which is the A/D's DC offset
  (−0.008) still settling; the Arty's −74.9 dBFS was measured after 3 s.
- T9's returned amplitudes (L 0.03, R 0.28) are lower than the steady gain predicts; not looked
  into yet.
- The first loopback cable lost the left channel entirely; a new one fixed it. With a strange
  result on line in, try another cable first.

The IDE on the PYNQ-Z2 (installed 1.1.0, booted from the flash): the Python package's board
tests through the IDE's windowless host pass (9 of 9, the board bit-exact with the SIM); in the
window, *Board on COM17* connects (BOARD · COM17 · 1 MHz), the Lorenz example runs in REP and
draws the attractor, the line filter runs; the hosted Forth window reaches both cores
(fanahcom 2.1, `.names` lists the patch's names). Its board view is still the Arty's drawing
and title ("ARTY Z7-20"); pins 26 and 27 show as inputs at 0, as masked; 28..41 read 1 (pull-ups).
Firmware 2.1 did not tell the IDE which board it runs on.

**Board ID (firmware 2.2, 2026-12-15):** `build_sw.tcl` defines `FANAHCOM_BOARD` (0 Arty, 1
PYNQ-Z2; analog.h `BOARD_NAME`). The hello answer gains two bytes, profile 0 and the board; the
Forth `version` answer gains a line `board pynq-z2` / `board arty-z7-20`. Older firmware has
neither and is read as an Arty; older IDEs skip both. The IDE's machine display reads
"BOARD PYNQ-Z2 · COMx" (the Arty keeps "BOARD · COMx"), its tooltip names the board; the Forth
window's board view is titled "PYNQ-Z2 · HF32 FORTH", leaves out pins 26/27, marks 28..41 "RPi"
and labels the analog pairs by their RPi pins. Verified on the PYNQ-Z2 (JTAG load with
`run_jtag.tcl`, HybridCheck PASS, both labels seen in the IDE) and flashed: BOOT.bin SHA-256
754E585D...0237. The Arty's boot image is still 2.1 until it is rebuilt and tested on the Arty.
The Forth kernel's banner still says "HF32 Forth on Arty Z7-20" on both boards.

Not tried yet: the RPi header pins 28..41 with something wired, the shield's analog inputs
A0..A5 with a known voltage.

A0's 1.23 V and 1.36 V (read twice in the board view, pin 14 at 1, A1..A5 at 0.01 V) came from
the PWM low-pass filter shield that was on the board then and has since been removed: A0 has
only its 2.32 k + 1 k divider to ground, so 1.3 V needs a source of about 0.4 mA, and nothing
in the FPGA can drive pin 14 except Forth. Without the shield (2026-12-15): A0 4..8 mV and
pin 14 at 0 over a minute of readings (30 x 200), also with Lorenz running in the IDE; Forth
driving pin 14 high reads 3.299 V and back to 7 mV within 50 ms once released.
