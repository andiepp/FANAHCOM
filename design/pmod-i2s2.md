# FANAHCOM — stereo line in and line out with the Pmod I2S2

**Design, 2026-12-14. Approved: the user decided D7 … D10 as proposed and started the work
("start the Pmod I2S2 support", after release 1.0); D11 taken as proposed (section 11). Built and
tested on the board 2026-12-14 (section 12); D8 changed by the user for the double rate.**

Dr. Andreas Eppinger

## 1. What it adds

The Arty Z7-20 has one mono audio output (design 3.4) and no audio input. The Digilent Pmod I2S2
gives FANAHCOM real stereo audio in both directions:

| Part | Chip | Jack | Does |
|---|---|---|---|
| Line out | Cirrus CS4344, stereo 24-bit D/A | green | up to 200 kHz sample rate |
| Line in | Cirrus CS5343, stereo 24-bit A/D | blue | up to 108 kHz (double speed only as a slave) |

The module sits on Pmod header **JA**; its line out is looped back to its line in with a 3.5 mm
stereo cable. With this design:

- **the analog machine** gets four new patch elements: *line in L* and *line in R* (sources,
  engine inputs, like an analog input) and *line out L* and *line out R* (sinks with one input,
  like the audio output AUD). A patch can filter, modulate or analyse a real audio signal, and play
  its result in stereo;
- **the Forth cores** get words for samples: read a stereo pair from line in, write one to line
  out, at the converters' rate;
- **the loopback cable** connects both, for tests and for experiments (a patch's output measured
  by Forth, Forth's signal processed by a patch).

Sources: Digilent's reference manual for the Pmod I2S2 (rev. A) and its schematic (doc 500-379,
rev. A.0). The Cirrus datasheets of the CS4344 and the CS5343 are not in the project yet; the
points that need them are marked *(Cirrus)* and collected in section 8.

## 2. The module

**Pins** (Digilent's pinout; the FPGA pins from `hybrid/pins.xdc`, where JA is the pattern
generator's channels 0..7 today):

| JA pin | Signal | Direction (FPGA) | FPGA pin | Today |
|---|---|---|---|---|
| 1 | D/A MCLK | out | Y18 | pattern channel 0 |
| 2 | D/A LRCK | out | Y19 | channel 1 |
| 3 | D/A SCLK | out | Y16 | channel 2 |
| 4 | D/A SDIN | out | Y17 | channel 3 |
| 7 | A/D MCLK | out | U18 | channel 4 |
| 8 | A/D LRCK | out (slave mode) | U19 | channel 5 |
| 9 | A/D SCLK | out (slave mode) | W18 | channel 6 |
| 10 | A/D SDOUT | **in** | W19 | channel 7 |
| 5, 11 / 6, 12 | GND / 3.3 V | | | |

The A/D's SDOUT reaches pin 10 through a buffer (NC7SZ126) that drives the pin all the time.

**Jumper JP1** (MST/SLV) selects whether the CS5343 makes its own LRCK and SCLK (master) or takes
them from the board (slave). This design runs both converters as slaves, from one time base, so
**JP1 must be in SLV**. In MST the CS5343 drives JA8 and JA9 against the FPGA's outputs.
Digilent: do not move it while the module is powered.

**Protocol.** I2S: MSB first, the first bit one SCLK after the LRCK edge, LRCK low for the left
channel, data changed on SCLK's falling edge and valid on its rising edge. With SCLK = 64 × Fs, each
channel has a 32-bit slot: 24 data bits, then 8 bits of zero.

**Analog side of the module** (schematic): line out through 470 Ω and 2.7 nF (a low-pass at about
125 kHz) and a 3.3 µF coupling capacitor; line in through 1 µF, 5.1 kΩ and 180 pF. **Both are
AC-coupled**, and the CS5343 also removes DC digitally *(Cirrus)*. The module carries audio, not
the analog machine's slow or DC values: anything below some tens of hertz is lost. For slow signals
the XADC inputs and the shield DACs stay the right path.

## 3. Clocks and sample rates

### 3.1 Proposed: integer division from the engine's 200 MHz

| Signal | Divider from 200 MHz | Frequency | Ratio |
|---|---|---|---|
| MCLK, normal rate | 16 | 12.5 MHz | |
| LRCK, normal rate | 4096 | **48.828125 kHz** | MCLK/LRCK = 256: single speed for both chips |
| SCLK, normal rate | 64 | 3.125 MHz | 64 × Fs |
| MCLK, double rate | 8 | 25 MHz | |
| LRCK, double rate | 2048 | **97.65625 kHz** | MCLK/LRCK = 256: double speed for both chips |
| SCLK, double rate | 32 | 6.25 MHz | 64 × Fs |

256× is in both datasheets' tables at both speeds (the CS5343 as a slave, DS687: 256× single
speed at 4 … 54 kHz and double speed at 86 … 108 kHz; the CS4344, DS613: 256× double speed at
96 kHz with 24.576 MHz). The CS4344 is given SCLK, so its internal SCLK mode is not used.
97.66 kHz is 1.7 % above 96 kHz and below the CS5343's 108 kHz.

*As built:* the design first kept MCLK at 12.5 MHz at both rates (128× at the double rate). On the
board the double rate's loopback came back at exactly half the level; the cause turned out to be
the A/D's sampling point (section 7), but 128× is not a 24-bit ratio of the CS4344 in its tables,
so the double rate now uses 25 MHz (÷8): MCLK/LRCK = 256 at both rates, still without a new
clock.

Why this way:

- **no new clock.** All codec logic runs in the engine's 200 MHz domain with clock enables, like
  the sigma-delta outputs (25 MHz enable) and the LEDs. MCLK, LRCK and SCLK are data outputs from
  flip-flops in the I/O blocks. No MMCM, no clock crossing, no new constraints beyond false paths
  on the pins;
- **no jitter of its own**: an integer divider has only the PS clock's jitter, unlike a fractional
  divider (a phase accumulator at 200 MHz would add up to 5 ns of jitter to MCLK);
- the sample rates are not the standard 48 / 96 kHz, which does not matter here: FANAHCOM does not
  exchange audio files at a fixed rate, and the engine's 1 µs frames are not tied to the samples
  anyway. Forth's words report the exact rate (`line-rate`).

One sample period is 4096 clocks = 20.48 engine frames (normal rate) or 10.24 frames (double).
Samples and frames are not aligned; nothing needs them to be.

### 3.2 Alternative: exact standard rates from an MMCM

The build uses no MMCM yet (the Zynq-7020 has four). From the 200 MHz FCLK1:

| MCLK | Rates | MMCM (DIVCLK, CLKFBOUT_MULT_F, CLKOUT0_DIVIDE_F) | VCO | Error |
|---|---|---|---|---|
| 12.288 MHz | 48 kHz (256×), 96 kHz (128×) | 5, 24.000, 78.125 | 960 MHz | 0 |
| 11.2896 MHz | 44.1 kHz, 88.2 kHz | 9, 31.625, 62.250 | 702.8 MHz | 0.25 ppm |

Cost: one MMCM, a new clock domain for the serial interface, a clock crossing for the samples
(small, like the existing handshakes), two more clocks for the timing analysis. A third way, the
PS's free FCLK3 (IO PLL 1000 MHz over two 6-bit dividers), gives no standard rate (1000/81 =
12.346 MHz, +0.47 %) and has no advantage over 3.1.

## 4. Who owns the module

Proposed (D7 = both): one codec block, in the analog machine's wrapper (`fanacom_top.v`, beside
the audio output), runs the clocks and both serial interfaces whenever it has JA. Its inputs and
outputs are shared by these rules:

| Part | Rule |
|---|---|
| **JA** (the header) | The owner register 0xF060, new bit 13: 0 (after reset) the codec, 1 the Forth pattern generator's channels 0..7. While the codec has JA, the pattern generator's JA channels do not reach the pins; JB (channels 8..15) is unaffected. While the pattern generator has JA, the codec's clocks stop and JA10 is an input as for any disabled channel. |
| **Line in L, R** | Both sides read them, as both read the switches and buttons: a patch through its line-in elements, Forth through its FIFO. |
| **Line out L** and **line out R**, each | The patch while it has that line-out element (its map is on), otherwise Forth's FIFO; the same rule as the jack (design 3.4). A patch with only *line out L* leaves R to Forth. |
| **The rate** | One for both sides: written by whoever needs it (the IDE from the patch, Forth with `line-rate!`); the last write wins. A change restarts the converters (a few ms of silence *(Cirrus)*). |
| **The FIFOs between the two Forth cores** | The peripheral owner table, new unit 13 (*line*): `line-open` takes it, `line-close` and a core's restart release it, as for the tone generator (11) and the pattern generator (12). Reading the input FIFO takes the samples out, so only one core may. |

The IDE, as with the other parts of the owner register (design 4), leaves bit 13 at 0 and never
gives the line outputs away explicitly: a patch without line-out elements simply leaves them to
Forth.

**Why the codec sits on the analog side.** The engine is where the samples are needed every
frame; the outside world there already has slot maps, the engine's write queue and the 200 MHz
clock the dividers need. The Forth cores reach the 0xF0xx registers through the hybrid link
(design 3.1) without any new Forth hardware (D10 has the alternative).

## 5. The analog machine: patch elements and registers

### 5.1 Elements

| Element | Name | Kind | Value |
|---|---|---|---|
| Line in L, R | `LI0`, `LI1` | source (engine input, a value slot), like an analog input | the sample × 2^−23 MU: ±1 MU = the A/D's full scale; Q2.30 = sample24 << 7 |
| Line out L, R | `LO0`, `LO1` | sink with one input, like AUD | ±1 MU = the D/A's full scale, clamped beyond; sample24 = Q2.30 >> 7 |

The names follow the rule of design 3.6 (capital letters, then digits). In the rack: a module
*Line in/out* (plate PMOD I2S2) with the four elements, Arty Z7 only. In SIM, line in is set by hand
as an analog input is; line out is silent in SIM (a PC sound output can come later).
SIM stays bit-exact: the elements are an engine input and a slot map, nothing in the engine changes.

**Line in.** With every new pair (every 20.48 frames), the wrapper writes each mapped channel's
sample into its value slot through the engine's queue, as it writes the XADC results and the
switches: the latest result wins a write still waiting. Between two samples the slot holds its
value (a zero-order hold at Fs).

**Line out.** The wrapper keeps the last value written into the element's slot (results and host
writes), as for AUD and the LEDs. Proposed (D11): it averages that value over the sample period
(a box filter: the held value summed at the 25 MHz enable, 512 terms at the normal rate, 256 at
double, then shifted, no divider), so a patch's 1 MHz output is not just picked every 20th frame.
The box filter's first zero sits at Fs, so it suppresses the worst aliases; the CS4344's own
interpolation filter and the module's RC do the rest. Without it (simpler) every frequency the
patch makes above Fs/2 folds back into the audio band.

### 5.2 Registers (engine addresses, outside world)

Free today: everything above 0xF060 (and 0xF059 … 0xF05F). Proposed block 0xF068 … 0xF06E, and one bit in 0xF060:

| Address | Write | Read |
|---|---|---|
| 0xF060 | bit 13: JA to the Forth pattern generator (0: the codec) | [13:0] as written |
| 0xF068 codec | [0] rate (0: 48.828 kHz, 1: 97.656 kHz), [1] = 1: empty both FIFOs and clear the flags | [0] rate, [8] running (has JA, converters settled), [15:9] input pairs waiting (0 … 64), [22:16] output pairs waiting, [24] an input pair was lost (FIFO full), [25] an output pair was missing (FIFO empty, silence sent), [26] an output pair was dropped (FIFO full) |
| 0xF069 line in L map | [7:0] value slot, [8] on | [8:0] as written, [31:16] the latest sample's upper 16 bits |
| 0xF06A line in R map | as L | as L |
| 0xF06B line out L map | [7:0] the value slot it plays, [8] on | [8:0] as written, [31:16] the code it plays, upper 16 bits |
| 0xF06C line out R map | as L | as L |
| 0xF06D input pair | — | 64 bits, takes the oldest pair out of the FIFO: low word L, high word R, each 24 bits left-justified in [31:8]; bit 0 of the low word: 1 = a pair was there (0: FIFO empty, all zero) |
| 0xF06E output pair | 64 bits: low word L, high word R, as read; into the FIFO (full: dropped, flag [26] of 0xF068) | — |

Left-justified samples are 32-bit fractions (±2^31 = full scale): a Forth word gets the integer
with `8 arshift`, a float with one multiplication.

Two small changes in the wrapper that this needs:

- **64-bit writes into the outside world.** Today a write of 0xF0xx carries only the low word
  (`io_d <= lo`). 0xF06E needs both; the ARM's high-word write and the link's `lk_d` already carry
  them, so `io_d` grows to 64 bits.
- **A 64-bit read besides 0xF031.** 0xF06D is read the way 0xF031 is (all 64 bits at once, one
  pop), in the same branch of the read logic.

**FIFOs**: 64 pairs each way (1.3 ms at the normal rate), 48 bits wide, in distributed RAM (LUT
RAM), **no block RAM**. They cover the gaps when the link is busy with the ARM's transfers (which
go first) or the other core holds lock 7.

Wrapper version 3.4 (ID unchanged). FANACOM's `HardwareImage` gets the new addresses; the ARM's
firmware needs no change (it passes engine addresses through).

## 6. The Forth cores: words

Proposed (D10 = through the link): the words use `engine!` / `engine@` (stage 4) on 0xF068 …
0xF06E, under lock 7 as every link word does.

| Word | Does |
|---|---|
| `line-open` ( -- ) | takes unit 13, empties the FIFOs; refuses when the other core has it |
| `line-close` ( -- ) | releases unit 13 (line out goes silent: no more pairs) |
| `line-rate!` ( n -- ) | 0: 48.828 kHz, 1: 97.656 kHz |
| `line-rate` ( F: -- hz ) | the exact rate: 200e6 / 4096 or / 2048 |
| `line?` ( -- n ) | input pairs waiting |
| `line@` ( -- l r ) | the oldest input pair, waits for one; integers, ±2^23 full scale |
| `line!` ( l r -- ) | a pair into the output FIFO, waits for room |
| `fline@` ( F: -- l r ) | as `line@`, ±1.0 full scale |
| `fline!` ( F: l r -- ) | as `line!`, clamped to ±1.0 |
| `.line` ( -- ) | rate, running, FIFO levels, the lost, missing and dropped flags |

Examples, both cores' manual style:

```forth
: thru  line-open begin line@ line! key? until line-close ;   \ line in to line out
: mono  line-open begin fline@ f+ 0.5e f* fdup fline! key? until line-close ;
```

**Budget.** At 48.8 kHz a pair comes every 20.5 µs, 1,024 cycles of a 50 MHz core. One `line@`
and one `line!` are two link transfers (each up to about one frame, 1 µs, plus the lock and the
handshake): some 10 to 20 % of a core, the rest for processing. At 97.7 kHz the budget halves. A
program that does more uses the FIFOs' 1.3 ms to catch up. The analog machine is the place for
heavy per-sample work; Forth is for control, measurement, generating and logging.

The tone generator (`tone`, `wave`, `volume`, `beep`) and the board's jack are not affected.

## 7. Resources and timing

| | Today (stage 3 build) | Added (estimate) |
|---|---|---|
| LUTs | 21,996 (41 %) | about 450, of them about 130 as LUT RAM (the FIFOs) |
| Flip-flops | about 16,800 | about 350 |
| Block RAMs | 132 of 140 (94 %) | **0** |
| DSP48 | 41 | 0 (the scalings are shifts; the box filter is an adder per channel) |
| Clocks, MMCMs | FCLK0/1/2, none | none (3.1); one MMCM with 3.2 |
| Pins | JA as pattern channels 0..7 | the same eight pins, JA10 now an input when the codec has JA |

**Timing.** The build meets 200 MHz with +0.004 ns. The new logic is outside the engine (its
critical path was the capture read), in the 200 MHz domain with clock enables, and short: counters,
two 32-bit shift registers, two FIFOs, two box-filter accumulators (33 bits) at the 25 MHz enable.
The risks, and what is planned against them:

- **the read multiplexer** (`io_r`) grows by seven entries. The codec block prepares its read word
  a clock ahead (the read address is already registered, `ar_q`), so `io_r` gets one more input,
  not seven;
- **placement**: any added logic can move the engine's paths. If the slack goes negative, the
  pblocks of stage 1 (engine and cores apart), then the capture at 2,048 samples (design 4);
- **the pins**: MCLK, LRCK, SCLK and SDIN come from flip-flops in the I/O blocks (`IOB TRUE`);
  their skew (well under 1 ns) is nothing against SCLK's half period (160 ns, 80 ns at double
  rate), so the pins get false paths like the other slow pins. SDOUT is synchronised by two
  flip-flops. *As built:* the CS5343 changes SDOUT shortly after SCLK's **rising** edge (DS687:
  valid from 10 ns before to at least 40 ns after it; measured on the board: between 20 and 70 ns
  at the pins, with the buffer and the board's delays). The codec takes each bit 45 ns after the
  next falling edge at the pin, the middle between two changes at both rates; the bit of SCLK
  cycle p is read in cycle p + 1. T1 passes for an A/D delay of 20 … 100 ns. The first build
  sampled 80 ns (normal) and 40 ns (double rate) after the rising edge: right at the normal rate,
  inside the change at the double rate, where the loopback came back at half the level (one bit
  early); a second try at 20 ns after the rising edge read one bit early at both rates.

**Glue and the pattern generator.** The pattern generator drives its pins through tristates that
synthesis carries through the hierarchy to the pads (`patgen.v`: `pins[g] = pin_t[g] ? 1'bz : …`).
To switch JA between it and the codec, its levels and enables for channels 0..7 come out as two
plain buses, and the glue (`hybrid/rtl/fanahcom_glue.v`) picks by bit 13 of the owner register;
the block design's port `pmod` (output, 16 bits) is split into JB (as now) and JA (in/out).

## 8. Points to check in the Cirrus datasheets

1. Full-scale levels: the CS4344's output and the CS5343's input, in V at VA = 3.3 V. If the D/A's
   full scale is larger than the A/D's, the loopback clips before ±1 MU and the tests work at
   −6 dBFS; the loopback gain is their ratio.
2. The largest MCLK and the speed-mode limits (12.5 MHz is used at both rates).
3. The CS5343's delay from SCLK to SDOUT (section 7).
4. The CS5343's high-pass filter (corner frequency; can it be switched off? probably not on this
   chip).
5. The digital filters' group delay of both chips (the loopback's latency, expected well below
   1 ms) and the settling time after power-up or a rate change (for `running`).

Digilent's resource centre links both datasheets; they belong in `datasheets/`.

## 9. Test plan with the loopback cable

**T0, hardware (by the user):** JP1 in SLV; the module on JA with pin 1 at pin 1; the cable from
line out (green) to line in (blue). Until the codec is in the bitstream, Forth's pattern generator
must not enable JA's channels with the module plugged in: `$FFFF pg-enable` (the manual's example)
drives JA10 against the module's SDOUT buffer and JA1 … 9 into the converters; `$FF00 pg-enable`
(JB only) is safe.

**In simulation (before any bitstream):**

- **T1, the codec block** against a model of the two chips (an I2S receiver that checks the
  alignment and an I2S transmitter fed from it, i.e. the loopback in logic): both rates, 24-bit
  values with their sign, L/R order, the one-SCLK delay, FIFO full and empty with their flags, the
  rate switch.
- **T2, the wrapper**: FANACOM's testbench, extended like it was for the audio output and the owner
  register: the maps 0xF069 … 0xF06C, a line-in sample into its slot through the queue, a line-out
  slot's value at the serial output (with and without the box filter), the owner rules (map on: the
  patch; off: the FIFO), 64-bit writes and reads, bit 13 switching JA. The engine's bit-exact
  vectors unchanged and passing.
- **T3, Forth through the link**: the Forth testbench with the real wrapper (`run_forth_hybrid.ps1`
  as in stage 2): `line-open`, write 16 pairs, read them back through the logic loopback, compare.

**On the board:**

- **T4, clocks and rate without instruments:** `.line` shows running; Forth counts pairs taken
  from the FIFO over 10 s of the ms timer: 488,281 ± 1 at the normal rate, 976,562 ± 1 at double.
- **T5, silence:** line out silent; line in: offset (expected 0, high-pass) and noise, RMS in dBFS,
  per channel.
- **T6, gain, latency, crosstalk:** Forth writes a 1 kHz sine at −6 dBFS to L and silence to R;
  reads back: the amplitude (loopback gain, compared with section 8, point 1), the latency in
  samples (from a single click: one pair of +0.5, then zeros), R's level (crosstalk), the harmonics
  at 2 and 3 kHz (Goertzel, in Forth). Then the same on R.
- **T7, frequency response:** a sweep from 10 Hz to 0.45 × Fs in third octaves, at both rates:
  flat in the band, the low end set by the coupling and the high-pass, the top by the chips'
  filters.
- **T8, the analog machine:** a patch with a 1 kHz oscillator (two integrators) into `LO0`, and
  `LI0` into scope channel A beside the oscillator on B: the capture shows the sine coming back
  with the gain and delay of T6. The same oscillator on AUD at the same time (both outputs at once).
  A second patch: `LI0` through a band-pass of summers and integrators to `LO1`, Forth playing a
  sweep on L and measuring R: the patch's filter curve measured by Forth.
- **T9, owners:** a patch with `LO0` only: Forth's writes reach R but not L; the patch's own maps
  off: Forth has both again. Line in read by the patch and by Forth at once. Bit 13 = 1:
  the codec stops (`.line`: not running), the pattern generator's JA channels play (Forth's board
  view), JB unchanged; back to 0: the codec runs again.
- **T10, endurance:** 10 minutes of `thru` with the IDE streaming at the same time: no lost, missing or
  dropped flag.
- **T11, regression:** FANACOM's testbenches, the Forth suites (regression, both cores,
  peripherals), timing at 200 MHz ≥ 0, block RAMs still 132.

## 10. Where it goes

Proposed: a stage of its own **after stage 4** (which is changing the kernel, the RTL, the
firmware and the IDE now), before stage 5 (Python), in this order: Cirrus datasheets into
`datasheets/`, the codec block and T1, the wrapper and T2, the glue, pins and build (timing), Forth
words and T3, the IDE's elements and rack module, the board tests T4 … T10, the manuals. The Python
package can follow with `b.line_in` / `b.line_out` in stage 5.

## 11. Decisions for the user

| # | Question | Proposed |
|---|---|---|
| D7 | Who uses the module: both sides, only the analog machine, or only the Forth cores? | **decided by the user 2026-12-14: both** (section 4): line in read by both, each line output the patch's while it has the element, otherwise Forth's |
| D8 | Clock and sample rates | **decided by the user 2026-12-14: 12.5 MHz MCLK by ÷16 from 200 MHz: 48.828 kHz and 97.656 kHz** (3.1), no new clock; **changed by the user 2026-12-14: 25 MHz (÷8) at the double rate**, MCLK/LRCK = 256 at both rates. Alternative: an MMCM for exact 48/96 kHz or 44.1/88.2 kHz (3.2) |
| D9 | Header JA: the codec's, the pattern generator's, or switchable? | **decided by the user 2026-12-14: switchable by bit 13 of 0xF060, the codec after reset** (the module stays plugged in). Alternatives: JA always the codec's (the pattern generator keeps 8 channels on JB), or the pattern generator after reset |
| D10 | How the Forth cores reach the module | **decided by the user 2026-12-14: through the hybrid link** (0xF068 … 0xF06E, lock 7), no new Forth hardware. Alternative: own registers in the Forth system at `$1002E0`… (free) with a clock crossing: faster, no lock 7, more RTL in `forth_system.v` |
| D11 | Line out from the patch: averaged over the sample period, or the last value? | **taken as proposed 2026-12-14: averaged** (a box filter, 5.1): fewer aliases from the 1 MHz frames |
| D12 | When | **started 2026-12-14, after release 1.0** (the order of section 10) |

The user's check before any of it: **JP1 in SLV**, and no `pg-enable` of JA's channels while the
module is plugged in (T0).

## 12. As built and tested (2026-12-14)

Firmware 2.1, wrapper version 3.4 (`0x00030004`), IDE elements `LI0`/`LI1` and `LO0`/`LO1` (Arty
only). Timing at 200 MHz met (WNS +0.082 ns), 132 of 140 block RAMs. Simulation: T1 (TD 20 … 100
ns), T2 (19 files, 0 mismatches), T3 pass; the Forth suites and the IDE's tests unchanged and
passing.

Board tests with the loopback cable (module with JP1 in SLV on JA, line out to line in):

| Test | 48.828 kHz | 97.656 kHz |
|---|---|---|
| T4 rate (pairs in 10 s) | 488,296 … 488,328 (one run right after power-up: 483,359) | 976,657 |
| T5 silence | mean ≈ 0, −86.5 dBFS on both channels | −74.9 dBFS (after 3 s; the first second after a rate change still carries the A/D's high-pass settling) |
| T6 loop gain | 1.128 (+1.0 dB) | as at 48.828 kHz (patch and FIFO paths 0.287 … 0.295 for 0.25 sent) |
| T6 crosstalk, H2, H3 | −65 dB, −72 dB, −90 dB | Forth's player cannot keep the FIFO filled at the double rate: not measured |
| T6 latency (click) | 23 … 24 samples (0.48 ms) | 18 samples (0.18 ms) |
| T8 line in into the patch | `LI0` 0.288 for the patch's 0.25 | 0.282 |
| T9 owners | the patch plays L, Forth plays R at once; `ja-pg` stops the codec, `ja-line` restarts it | |

The loop gain of 1.13 is the ratio of the D/A's and the A/D's full scales (DS613: 0.65 × VA;
DS687: 0.567 × VA): a full-scale line out clips the line in. T7 (frequency sweep) and T10
(endurance with the IDE streaming) are not done yet. The peaks the engine reports for `LI0` and
`LI1` stay 0: it keeps peaks for computing elements only.
