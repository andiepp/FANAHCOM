# FANAHCOM — DC-coupled analog in and out with the PmodAD1 and the PmodDA2

**Design approved 2026-12-17 (the user: "Build as proposed"): D1 … D7 as proposed (section 10).
Built the same day: RTL, simulation T1 … T3, IDE, Forth words, firmware 2.3; section 11 says what was
built and how it differs from the proposal. Board tests T4 … T10 passed the same day (section 11).**

Dr. Andreas Eppinger

## 1. What it adds

The Pmod I2S2 (design/pmod-i2s2.md) carries audio only: both its line in and its line out are
AC-coupled, and anything below some tens of hertz is lost. An analog computer's values are
mostly slow or static. Two small Digilent modules give FANAHCOM DC-coupled converters:

| Module | Chips | Does |
|---|---|---|
| **PmodAD1** | 2 × Analog Devices AD7476A, 12-bit A/D, SPI | two inputs, 0 … VCC (3.3 V), up to 1 MS/s each |
| **PmodDA2** | 2 × TI DAC121S101, 12-bit D/A, SPI | two outputs, 0 … VCC (3.3 V), rail-to-rail buffer, 8 µs settling |

Both are 6-pin modules. The user has put them in the **lower rows** of two 12-pin headers:
the PmodAD1 in **JA7 … JA12** and the PmodDA2 in **JB7 … JB12**. The **upper rows** (JA1 … 4,
JB1 … 4) stay with the Forth pattern generator.

With this design:

- **the analog machine** gets four new patch elements: `AD0`, `AD1` (sources, like the analog
  inputs A0 … A8) and `DA0`, `DA1` (sinks with one input, like AUD and LO0/LO1). At 1 MS/s the
  A/D delivers a fresh sample for every 1 µs frame;
- **the Forth cores** get words to read the inputs (the latest value, or a decimated stream
  through a FIFO) and to set the outputs;
- **a loopback** of two wires (DA2 channel A to AD1 input 0, B to 1, plus GND) connects both
  for tests, now down to DC.

Sources: the DAC121S101 datasheet (TI SNAS265J) and Digilent's PmodAD1 and PmodDA2 reference
manuals (`datasheets/`, supplied by the user; Digilent's site refuses automated readers). The
AD7476A datasheet itself could not be fetched (analog.com did not answer): its timing figures
below are from memory and marked *(ADI)*; the Digilent manual confirms the frame and that the
first leading zero comes out at CS's falling edge. The board test T5 measures the real window.

## 2. The modules and the pins

A 6-pin Pmod in the lower row has its pin 1 at pin 7 of the header. The FPGA pins are the
pattern generator's today (`hybrid/pins.xdc`). The PYNQ-Z2's JA and JB use the same FPGA pins
(`hybrid/pins-pynq-z2.xdc`), so everything here holds for both boards.

| Header pin | Module pin | PmodAD1 / PmodDA2 signal | Direction (FPGA) | FPGA pin | Today |
|---|---|---|---|---|---|
| JA7 | 1 | AD1 **CS** | out | U18 | pattern channel 4 |
| JA8 | 2 | AD1 **D0** (input 0's data) | **in** | U19 | channel 5 |
| JA9 | 3 | AD1 **D1** (input 1's data) | **in** | W18 | channel 6 |
| JA10 | 4 | AD1 **SCK** | out | W19 | channel 7 |
| JB7 | 1 | DA2 **SYNC** | out | V16 | channel 12 |
| JB8 | 2 | DA2 **DINA** | out | W16 | channel 13 |
| JB9 | 3 | DA2 **DINB** | out | V12 | channel 14 |
| JB10 | 4 | DA2 **SCLK** | out | W13 | channel 15 |
| JA1 … 4, JB1 … 4 | | pattern channels 0 … 3 and 8 … 11, as today | | | |
| 11 / 12 | 5 / 6 | GND / 3.3 V | | | |

The reference manuals confirm the pinouts: PmodAD1 J1 = 1 CS, 2 D0, 3 D1, 4 SCK, 5 GND, 6 VCC
and J2 = the analog inputs (A0 at pin 1, A1 at pin 3, GND between); PmodDA2 J1 = 1 ~SYNC,
2 DINA, 3 DINB, 4 SCLK, 5 GND, 6 VCC.

**Safety until firmware 2.3 runs.** Firmware 2.2 gives JA to the I2S2 codec after power-up, which
drives JA7 … JA9 as outputs: against the AD1's data outputs on JA8 and JA9. Until the new
firmware runs: the AD1 off the board, or `ja-pg` in Forth right after every power-up. The
DA2 on JB is safe: the pattern channels 12 … 15 are not driven unless `pg-enable` turns them on.

## 3. The converters

### 3.1 PmodAD1 (AD7476A)

- Conversion starts at CS's falling edge (the track-and-hold goes to hold); the result comes out
  MSB first on SDATA in 16 SCLK cycles: 4 leading zeros, then 12 bits, each bit put out on
  SCLK's **falling** edge, straight binary (0 = 0 V, 4095 = VDD − 1 LSB). After the 16th falling
  edge SDATA goes to three-state.
- SCLK up to 20 MHz, throughput up to 1 MS/s: 16 × 50 ns = 800 ns of conversion, then at least
  tQUIET = 50 ns with CS high before the next conversion.
- Data access after SCLK's falling edge t4 ≤ 40 ns at 3 V, data hold t7 ≥ 10 ns *(ADI)*.
- The reference is VDD: the full scale is the Pmod's 3.3 V, the Arty's 3.3 V rail.

The inputs on the module: a two-pole Sallen-Key anti-alias filter in front of each converter
(Digilent's reference manual), with its poles at about 500 kHz, half the 1 MS/s rate. The
module's SPI is specified up to 20 MHz, 16-bit frames of 4 leading zeros and 12 bits.

### 3.2 PmodDA2 (DAC121S101, TI SNAS265J)

- A write starts at SYNC's falling edge; DIN is taken on SCLK's **falling** edges; 16 bits, MSB
  first: 2 don't care, PD1 PD0 (00 = normal, 01/10 = off with 1 kΩ/100 kΩ to GND, 11 = off,
  high impedance), 12 data bits. The output changes at the 16th falling edge. SYNC high before
  the 16th edge cancels the write.
- SCLK up to 30 MHz (high and low ≥ 13 ns); data setup 5 ns, hold 4.5 ns; SYNC to SCLK's rising
  edge ≥ 0 ns; SYNC high at least 20 ns (2.7 … 3.6 V).
- Output 0 … VA, code × VA / 4096, rail-to-rail buffer (linearity specified over codes 48 …
  4047). Settling 8 µs typical (10 µs max) for a quarter-to-three-quarter step; slew rate 1 V/µs.
- **Power-on: the DAC register is 0, the output 0 V,** until the first write.
- On the module: an update rate of 1.8 MS/s is the chip's theoretical limit; the 8 µs settling
  limits the useful bandwidth to some 40 … 100 kHz. Pmods usually have series resistors of
  about 200 Ω on their signal lines, which limit fast SPI clocks: at 20 MHz and one update per
  µs this design stays far below both limits.

Both chips have the same 16-bit frame and an SPI clock the 200 MHz domain can divide exactly.

### 3.3 Timing: one 1 µs cycle for both

Proposed (D2): everything in the engine's 200 MHz domain with clock enables, as the I2S2 codec
is: no new clock, no MMCM.

| | Divider from 200 MHz | Frequency | One cycle |
|---|---|---|---|
| AD1 SCK, DA2 SCLK | 10 | **20 MHz** | 16 clocks = 800 ns, then 200 ns with CS / SYNC high |
| Sample and update rate | 200 | **1 MS/s** | = one 1 µs engine frame |
| Slow rate (fallback) | 20 / 400 | 10 MHz, **500 kS/s** | for long or loaded wires (section 7) |

The A/D's data changes 10 … 40 ns after SCK's falling edge plus the board's and the module's
delays. At 20 MHz that leaves a window of some 20 ns before the next falling edge. As for the
I2S2's A/D (the sampling-point trap of 2026-12-14), the interface does **not** fix the sampling
point in the RTL: a register field sets it in 5 ns steps (0 … 9 clocks after the falling edge at
the pin, default 9 = just before the next one), and a board test (T5) scans it. Synchronising
D0 and D1 takes two flip-flops; the field counts from the falling edge at the pin, so the
synchroniser's delay is taken out.

The DA2 is driven entirely by the FPGA: DIN changes 25 ns before the falling edge it is taken
on, far inside setup and hold.

The A/D cycle runs freely, 200 clocks long, as the XADC scan does. With 1 µs frames the frame
and the A/D have the same period from the same clock, so each frame sees one new sample at a
fixed point of the frame; with 2 µs frames two samples arrive per frame and the latest wins. The
D/A sends each channel's latest value once per cycle: with 1 µs frames, every frame's result.

## 4. Who owns the headers and the converters

### 4.1 The headers

Today bit 13 of the owner register 0xF060 switches the whole of JA between the I2S2 codec (0)
and the pattern generator (1). Proposed (D1): bits 14:13 choose JA's use, bit 15 JB's:

| 0xF060 | JA1 … 4 | JA7 … 10 | |
|---|---|---|---|
| [14:13] = 00 (after reset) | pattern channels 0 … 3 | **PmodAD1** | new default |
| [14:13] = 01 | pattern channels 0 … 3 | pattern channels 4 … 7 | = `ja-pg` today (bit 13 set) |
| [14:13] = 10 | Pmod I2S2 | Pmod I2S2 | the I2S2 as in firmware 2.2, only by choice |
| [15] = 0 (after reset) | JB1 … 4: pattern channels 8 … 11 | JB7 … 10: **PmodDA2** | new default |
| [15] = 1 | channels 8 … 11 | channels 12 … 15 | the whole of JB to the pattern generator |

`ja-pg` (bit 13) keeps its meaning. Only "the I2S2 after reset" changes, because the module now
on JA is the AD1. The I2S2 code, its IDE elements and its Forth words stay; `ja-line` selects it.

Plugging the I2S2 back in needs `ja-line` (or `ja-pg`) **before** it is plugged in. In the
default mode the AD1's CS and SCK outputs (JA7, JA10) would drive the I2S2's MCLK input and its
SDOUT buffer. The manual says so, in the same box as the JP1 warning.

The pattern generator replaces channels with the analog side's signals today for all of JA at
once (`patgen.v`: `ext_sel`, `ext_o`, `ext_t` for channels 0 … 7). It gets a 16-bit mask
instead (`ext_sel[15:0]`, `ext_o[15:0]`, `ext_t[15:0]`): 0x00F0 for the AD1, 0xF000 for the DA2,
0x00FF for the I2S2. Masked channels keep their step data; they only do not reach the pins.
The Forth board view's Pmod display shows the masked channels as "AD1" / "DA2" (as it shows the
analog machine's shield pins as taken).

### 4.2 The converters

Proposed (D4), the rules of the I2S2 (design/pmod-i2s2.md section 4):

| Part | Rule |
|---|---|
| **AD0, AD1** | Both sides read them: a patch through its elements, Forth through its words (latest value) and its FIFO. |
| **DA0, DA1**, each | The patch's while it has that element (its map is on), otherwise the value Forth last wrote (0 MU after reset). |
| **The A/D's FIFO** | Unit 14 in the peripheral owner table: `ad-open` takes it, `ad-close` and a core's restart free it. Reading takes samples out, so one core only. |
| **The rate** | One for both (whoever writes it last); the IDE leaves it at 1 MS/s. |

## 5. The analog machine: patch elements and registers

### 5.1 Elements

| Element | Name | Kind | Value |
|---|---|---|---|
| A/D input 0, 1 | `AD0`, `AD1` | source (an engine input, a value slot), like A0 … A8 | bipolar: (code − 2048) / 2048 MU; Q2.30 = (code − 2048) << 19 |
| D/A output A, B | `DA0`, `DA1` | sink with one input, like AUD and LO0 | bipolar: code = clamp(2048 + value × 2048, 0 … 4095) |

**Scaling** (D3). Bipolar, proposed as the default: **1.65 V = 0 MU, 0 V = −1 MU,
3.3 V = +1 MU**: the same as the shield inputs A0 … A5 (fanacom_top.v: ±1 MU for 0 … 3.3 V).
An analog machine's values are signed, and a loopback DA → AD is then gain 1 and offset 0 apart
from the converters' own errors (both are referred to the same 3.3 V rail). Per channel, a
**unipolar** bit: 0 V = 0 MU, 3.3 V = +1 MU (Q2.30 = code << 18; negative values give 0 V). That
suits sensors and actuators with a 0 … 3.3 V range. The bit is saved with the patch (element
property "Range: ±1 MU = 0 … 3.3 V / 0 … 1 MU = 0 … 3.3 V").

The rest follows the I2S2 elements:

- **AD0/AD1.** With every new sample (every µs) the wrapper writes each mapped channel's value
  into its slot through the engine's queue, as it writes the XADC results and the line-in
  samples (the latest wins a write still waiting). That is 2 writes per µs against a queue of
  512 that is emptied between frames: no risk of filling it.
- **DA0/DA1.** The wrapper keeps the last value written into the element's slot (results and
  host writes), as for AUD, LO0 and the LEDs, and sends it in the next cycle. No averaging (the
  I2S2's box filter, D11 there): at 1 µs frames there is exactly one value per cycle, and the
  DAC's 8 µs settling smooths more than a box filter would.
- In SIM, AD0/AD1 are set by hand as an analog input is; DA0/DA1 show their value in the DVM.
  SIM stays bit-exact: nothing in the engine changes.
- In the rack: one module *Pmod AD/DA* (plate PMOD AD1 · DA2) with the four elements, Arty Z7
  and PYNQ-Z2 only (Capacity `PmodAds = 2`, `PmodDas = 2`; MAX1000 and Teensy 0).
- The startup patch carries the maps, as for the line elements.

### 5.2 Registers (engine addresses, outside world)

Free: 0xF06F … 0xF0FF. Proposed block 0xF070 … 0xF07C:

| Address | Write | Read |
|---|---|---|
| 0xF060 | [14:13] JA's use, [15] JB's (4.1) | [15:0] as written |
| 0xF070 A/D control | [0] rate (0: 1 MS/s, 1: 500 kS/s), [7:4] sampling point (clocks after SCK's falling edge, 0 … 9), [8] = 1: empty the FIFO, clear the flag, [31:16] FIFO decimation (every n-th sample, 0: FIFO off) | [0] rate, [7:4] point, [9] running (has JA7 … 10), [18:10] pairs in the FIFO (0 … 256), [24] a pair was lost (FIFO full), [31:25] 0 |
| 0xF071 + c AD0, AD1 map | [7:0] value slot, [8] on, [9] unipolar | [9:0] as written, [27:16] the latest code |
| 0xF073 A/D FIFO pair | — | takes the oldest pair out: [11:0] AD0's code, [27:16] AD1's, [31] 1 = a pair was there |
| 0xF074 A/D sample count | — | [31:0] samples since reset (for the rate test) |
| 0xF078 D/A control | [0] = 1: send power-down (high impedance) instead of the values | [0] as written, [9] running (has JB7 … 10) |
| 0xF079 + c DA0, DA1 map | [7:0] the value slot it plays, [8] on, [9] unipolar | [9:0] as written, [27:16] the code it sends |
| 0xF07B + c DA0, DA1 Forth value | [11:0] the code to send while the map is off | [11:0] as written (2048 after reset) |

All of them are 32-bit: the 64-bit paths the I2S2 added (0xF06D/0xF06E) are not needed. The
codes are the converters' own (0 … 4095); the scaling to MU happens in the wrapper only for the
patch's slots. The FIFO holds 256 pairs (24 bits each, LUT RAM, no block RAM): 256 µs at full
rate, 0.26 s at a decimation of 1000.

Wrapper version 3.5 (ID unchanged); firmware 2.3 (the ARM passes engine addresses through and
needs no change except the version). FANACOM's `HardwareImage` gets the addresses.

## 6. The Forth cores: words

Proposed (D5): through the hybrid link (`engine!` / `engine@`, lock 7) as the line words, in
the kernel beside them.

| Word | Does |
|---|---|
| `ad@` ( ch -- u ) | the latest code of AD0 / AD1, 0 … 4095, at once (no FIFO) |
| `fad@` ( ch -- ) ( F: -- v ) | as `ad@` in MU, bipolar: −1.0 … +1.0 (2048 = 0) |
| `ad-volts` ( ch -- ) ( F: -- v ) | as `ad@` in volts, code × 3.3 / 4096 |
| `da!` ( u ch -- ) | the code for DA0 / DA1, 0 … 4095 (sent while no patch has the element) |
| `fda!` ( ch -- ) ( F: v -- ) | as `da!` from MU, bipolar, clamped |
| `da-volts!` ( ch -- ) ( F: v -- ) | as `da!` from volts |
| `ad-open` ( n -- ) | takes unit 14, empties the FIFO, every n-th sample into it (n ≥ 1: 1 MS/s / n) |
| `ad-close` ( -- ) | FIFO off, frees unit 14 |
| `ad?` ( -- n ) | pairs waiting |
| `ad-pair@` ( -- u0 u1 ) | the oldest pair, waits for one |
| `ad-rate!` ( n -- ) | 0: 1 MS/s, 1: 500 kS/s |
| `.ad` ( -- ) | rate, running, both codes and volts, FIFO level, lost flag, both D/A codes |
| `ja-ad1` `ja-pg` `ja-line` `jb-da2` `jb-pg` | the header uses of 4.1 |

Examples in the manuals' style:

```forth
: follow  begin 0 ad@ 0 da! key? until ;                 \ AD0 to DA0, as fast as the link goes
: log  100 ad-open 1000 0 do ad-pair@ . . cr loop ad-close ;   \ 10 kS/s, 1000 pairs
: ramp  4096 0 do i 0 da! 1 ms loop ;                     \ a slow staircase on DA0
```

**Budget.** One link transfer is about a frame (1 µs) plus the lock: `follow` runs at some tens
of kHz, a FIFO read at some 50 k pairs per second (the I2S2's T6 showed the cores cannot keep up
with 97.7 k pairs). Decimations below about 20 lose pairs (the `lost` flag says so). Fast work
belongs to the analog machine; Forth measures, logs and sets.

No output FIFO: the DA2 is for levels and slow curves from Forth, and for anything fast the patch
has the element. (An output FIFO can follow later, as the I2S2 has one.)

## 7. Resources and timing

| | Today (fw 2.2) | Added (estimate) |
|---|---|---|
| LUTs | about 22,000 (41 %) | about 300, of them about 50 as LUT RAM (the FIFO) |
| Flip-flops | about 16,800 | about 250 |
| Block RAMs | 132 of 140 | **0** |
| DSP48 | 41 | 0 (the scalings are shifts and an offset) |
| Clocks | FCLK0/1/2 | none new |

**Timing.** The build meets 200 MHz by a few picoseconds (+0.004 … +0.082 ns), so every risk of
the I2S2's section 7 applies again: the new block prepares its read word a clock ahead (`io_r`
gets one more input), outputs come from IOB flip-flops, the pins get false paths like the
other slow pins. JA10 changes from an input (the I2S2's SDOUT, false path today) to an output;
JA8 and JA9 become inputs with false paths and two-flop synchronisers.

**The wires.** Digilent's Pmods normally have series resistors of about 200 Ω on their signal
lines; with the module's input capacitance and the A/D's own 40 ns access time they decide
whether 20 MHz works.
If T5 finds no clean sampling point at 20 MHz, the 500 kS/s rate (10 MHz SCK) has a window of
about 60 ns. The modules sit directly in the headers, no cable.

## 8. Before the RTL

1. Into `datasheets/`: Digilent's PmodAD1 and PmodDA2 reference manuals and schematics, the
   AD7476A datasheet, the DAC121S101 datasheet (SNAS265J). The user can download them where this
   PC's tools are refused.
2. Check against them: the pinouts (2), the AD7476A's timing and frame (3.1), the anti-alias filter
   and its corner, the series resistors (7).
3. The user checks the modules' orientation: pin 1 of each module (the square pad, the
   label) at JA7 and JB7, i.e. toward the header's pin-1 end.

## 9. Test plan

**Hardware (by the user):** AD1 in JA7 … 12, DA2 in JB7 … 12; for the loopback tests two wires,
DA2 A → AD1 A0 and DA2 B → AD1 A1 (the modules' ground is common through the headers).

**In simulation:**

- **T1, the block** against models of both chips: an AD7476A model with an adjustable data delay
  (10 … 60 ns) that returns a known code sequence, a DAC121S101 model that checks SYNC/SCLK/DIN
  timing and frame bits. Both rates, every sampling point, the FIFO with decimation, full and the
  lost flag, power-down bit.
- **T2, the wrapper:** FANACOM's testbench: the maps, an AD sample in its slot through the queue
  (both scalings), a DA slot's value at the serial output, owners (map on: patch, off: Forth's
  value), header modes switching the pattern channels, the I2S2 mode unchanged. The engine's
  bit-exact vectors unchanged and passing.
- **T3, Forth through the link:** the hybrid Forth testbench: `da!`, `ad@` over the logic
  loopback of the two models, `ad-open` / `ad-pair@`.

**On the board:**

- **T4, rate:** the sample count over 10 s of the ms timer: 10,000,000 ± 1 ms worth.
- **T5, sampling point:** DA2 fixed at codes 0x555 / 0xAAA / 0x0F0 / 0xF0F, every point 0 … 9 read
  back 10,000 times: the points where all reads agree are the window; the default goes to its
  middle. At both rates.
- **T6, DC transfer:** Forth steps DA0 through 64 codes 0 … 4095 and reads AD0 (averaged): offset,
  gain, worst deviation from a line, in LSB; the same for channel 1; codes 0 and 4095 at the rails.
- **T7, noise:** DA2 at mid-scale, 100,000 samples of AD0/AD1: RMS in LSB.
- **T8, the analog machine:** a patch with an integrator ramp (or a slow oscillator, 10 Hz) into
  `DA0`, `AD0` into scope channel A beside the oscillator on B: the same curve, at DC as at 10 kHz;
  a 1 kHz square to `DA0` shows the DAC's settling and slew (8 µs, 1 V/µs) in the capture.
  A patch with `AD0` in a closed loop (an integrator that drives `DA0` until `AD0` = a pot):
  the loop through the real converters settles.
- **T9, owners and headers:** patch with `DA0` only: Forth's `da!` reaches DA1, not DA0; maps off:
  Forth has both. `ja-pg`: AD1 stops (`.ad` not running), pattern channels 4 … 7 play; `ja-ad1`
  back. Pattern channels 0 … 3 and 8 … 11 play while AD1 and DA2 run.
- **T10, regression:** FANACOM's testbenches, the Forth suites, the I2S2's T1 and T3 in simulation,
  timing at 200 MHz ≥ 0, block RAMs still 132.

## 10. Decisions for the user

| # | Question | Proposed |
|---|---|---|
| D1 | The headers' uses, and what JA is after reset | **0xF060 [14:13] for JA (AD1 + pattern 0 … 3 after reset / pattern 0 … 7 / I2S2), [15] for JB (DA2 + pattern 8 … 11 after reset / pattern 8 … 15)**; the I2S2 stays as a selectable use. Alternative: drop the I2S2 from the firmware (its elements and words then gone too) |
| D2 | Rate and clocks | **20 MHz SPI clocks by ÷10 from 200 MHz, 1 MS/s = one sample and one D/A update per 1 µs frame; 500 kS/s as a fallback rate; sampling point adjustable and measured on the board** (3.3) |
| D3 | Scaling | **bipolar by default, 1.65 V = 0 MU, 0 … 3.3 V = −1 … +1 MU (as A0 … A5), a unipolar bit per element** (0 … 3.3 V = 0 … +1 MU) |
| D4 | Who uses the converters | **both sides**, the I2S2's rules (4.2): AD read by both; each DA the patch's while it has the element, otherwise Forth's value |
| D5 | Forth | **through the link**: latest-value words, a decimated input FIFO (256 pairs), no output FIFO (6) |
| D6 | Names and boards | **`AD0` `AD1` `DA0` `DA1`, rack module *Pmod AD/DA*, Arty Z7-20 and PYNQ-Z2** |
| D7 | Order | **datasheets (8), RTL block + T1, wrapper + T2, patgen mask + glue + pins + build (timing), Forth words + T3, IDE elements + rack, flash (after asking), board tests T4 … T10, manuals; Python (`b.ad`, `b.da`) afterwards** |

## 11. As built (2026-12-17)

**Files.** `analog/fpga/rtl/fanahcom_pmodad.v` (the block: both converters, the maps, the FIFO,
the scalings), wired into `fanacom_top.v` (wrapper 3.5); `forth/rtl/patgen.v` (16-bit
`ext_sel`/`ext_o`/`ext_t` masks), `forth/rtl/forth_system.v` and `hybrid/build_hw.tcl` (the
`pm_sel`, `pm_o`, `pm_t`, `pm_i` buses between the two), `hybrid/pins*.xdc` (false paths on the
inputs JA8 … JA10). Tests: `analog/fpga/sim/tb_pmodad.sv` with `run_pmodad.ps1` (T1, models of
both chips with their timing checks), `tb_engine.sv` section *PmodAD1 + PmodDA2* (T2, through
AXI), `hybrid/sim/run_pmodad_test.ps1` (T3, Forth through the link with a DA2 → AD1 loopback
model).

**Registers as built** (differences from 5.2 in bold):

| Address | Write | Read |
|---|---|---|
| 0xF060 | [14:13] JA's use, [15] JB's | [15:0] as written (FFFF → the old bits as before) |
| 0xF070 A/D control | [0] rate, **[8:4] sampling point (clocks, 0 … 31; 10 after reset)**, **[12] = 1: empty the FIFO and clear *lost***, [31:16] decimation (0: FIFO off) | [0] rate **as written** (it takes effect at the end of the current cycle), [8:4] point, [9] running, [18:10] pairs (0 … 255), [24] lost |
| 0xF071 + c | [7:0] slot, [8] on, [9] unipolar | [9:0], [27:16] the latest code |
| 0xF073 | — | the oldest pair, [31] = 1 if there was one |
| 0xF074 | — | conversions since reset |
| **0xF075 A/D errors** | — | **[15:0] conversions of input 0 whose leading zero read 1, [31:16] input 1's** |
| 0xF078 | [0] power down | [0], [9] running |
| 0xF079 + c | [7:0] slot, [8] on, [9] unipolar; **a write sets the Forth code to 0 V (unipolar) or 1.65 V** | [9:0], [27:16] the code sent |
| 0xF07B + c | [11:0] the Forth code | [11:0] (2048 after reset) |

The FIFO holds 255 pairs (256 × 24 bits of LUT RAM, one entry kept free).

**Timing as simulated.** The sampling point counts 5 ns clocks from SCK's falling edge at the
pin (outputs and inputs each pass an IOB register; the block allows for them). With the
AD7476A's 40 ns access time (T1's model, TD 40 ns, hold 10 ns) points 8 … 11 read right at
1 MS/s and 8 … 21 at 500 kS/s; with TD 15 ns points 3 … 11. The default 10 sits inside the
20 MHz window; T5 on the board measures the real one with `ad-point!` and `ad-errors`.

**Forth.** `ad@` `fad@` `ad-volts` `da!` `fda!` `da-volts!` `ad-open` `ad-close` `ad?`
`ad-pair@` `ad-rate!` `ad-point!` `ad-count` `ad-errors` `.ad`, the header words `ja-ad1`
`ja-pg` `ja-line` `jb-da2` `jb-pg` over `(own!)` (manual section 5.28 / 16.28); unit 14.

**IDE.** Elements AD0/AD1 (`ElementKind.PmodIn`) and DA0/DA1 (`PmodOut`), appended after
`Accel` so the kinds' numbers stay; a *Range* choice per element (bipolar / unipolar, saved as
`unipolar` in the patch file); rack modules *A/D inputs AD0, AD1* (plate PMOD AD1) and *D/A
outputs DA0, DA1* (PMOD DA2) instead of one *Pmod AD/DA* module; capacities 2 + 2 on the Arty
and the PYNQ-Z2, 0 on the MAX1000 and the Teensy. The IDE writes the maps on a board with
wrapper 3.5 and never the owner register.

**Build (Arty Z7-20).** The first build missed 200 MHz by 0.067 ns (mostly the engine's own
paths, one in the D/A clamp); the clamp got a third pipeline stage, and the rebuild meets timing
with +0.037 ns setup, +0.024 ns hold slack. 22,790 LUTs (43 %), 132 of 140 block RAMs (unchanged),
41 DSPs. BOOT.bin SHA-256 751135F4…27A6.

**Board tests (2026-12-17, Arty Z7-20, firmware 2.3 flashed; wires DA2 A → AD1 A0, B → A1;
scripts `hybrid/board/pmod-*.fs` with `pmod-*.acpatch`, run by HybridCheck --forth):**

| Test | Result |
|---|---|
| T4 rate | 10,000,863 conversions in 10 s of the ms timer (1 MS/s), 5,000,492 at 500 kS/s: PASS |
| T5 sampling point | worst \|AD − DA\| over the patterns 0x555/0xAAA/0x0F0/0xF0F ≤ 4 LSB at points **5 … 14** (1 MS/s) and **5 … 24** (500 kS/s), wrong outside; the default 10 sits in the middle of the 1 MS/s window. No leading-zero errors at the default: PASS |
| T6 DC transfer | gain 0.99946 / 0.99961, offset +2.7 / +0.9 LSB, worst deviation from a line 1.45 / 1.21 LSB (codes 64 … 4032); code 4095 reads 4095 / 4094.5: PASS |
| T7 noise | 0.41 / 0.33 LSB RMS at mid-scale (20,000 reads): PASS |
| T8 machine | G1 (10 Hz, 0.8) on DA0 reads back as AD0 codes 412 … 3688 (expected 410 … 3686); a loop I1 → DA0 → wire → AD0 → I1 settles at 0.4995 MU (AD0 3072, 2.475 V; I1 0.4998): PASS |
| T9 owners, headers | with DA0 in the patch Forth's `da!` to channel 0 has no effect, DA1 plays Forth's 3000 (AD1 reads 3000); `jb-pg` stops the D/A, `ja-pg` the A/D (count stands still), `ja-ad1` / `jb-da2` restart them: PASS. Pattern channels 0 … 3 and 8 … 11 beside the converters: simulated only (T2, T3) |
| T10 regression | BoardCheck live (16 examples), io, stream, vectors (19 files) and HybridCheck: ALL PASS |

**The PYNQ-Z2 (2026-12-18, release 1.3 from its flash, the same wires and scripts):** T4
10,000,617 and 5,000,491; T5 points 7 … 15 (1 MS/s) and 7 … 25 (500 kS/s) with worst 3 LSB, so the
default 10 fits both boards; T6 gain 0.99961 / 0.99977, worst deviation 1.53 / 1.33 LSB; T7 10 of
20,000 reads off by one code on channel 0, none on channel 1; T8 codes 412 … 3687, the loop at
0.5 MU (AD0 3072); T9 as on the Arty; T10 (without the modules) ALL PASS.

AD0/AD1 show no peak in the board's snapshot, as A0 … A8 and LI0/LI1 do not: the engine keeps
peaks only for the elements it computes.

**Firmware 2.3.** The version, and a third word in the board answer's `pg` line, the owner
register, so the Forth window's board view shows the taken Pmod pins as AD1, DA2 or I2S2.
Release 1.3's boot images still name themselves 2.2 in the Forth window (the hello says 2.3);
since 1.3.1 both come from the same numbers in `analog.h`.
