## FANAHCOM on the TUL PYNQ-Z2 (design/pynq-z2.md): pins.xdc of the Arty Z7-20 with the PYNQ-Z2's
## differences. The PYNQ-Z2 shares the Arty's pins for the LEDs, buttons, switches, the Arduino shield
## (IO0..IO13, A0..A5, SPI, SCL/SDA) and Pmod JA/JB. It has no PWM audio (R18/T17 are the ADAU1761's
## BCLK/WCLK: the aud port is not built) and no inner shield row: pins 28..41 reach the Raspberry Pi
## header, pin 26 (U5) is the codec's MCLK and pin 27 (V5) is not connected; the Forth system
## (BOARD = 1) never drives either of them.

## LEDs LD0..LD3: the analog machine's lamps IC, OP, HOLD, overload, or the Forth LED words
set_property -dict { PACKAGE_PIN R14  IOSTANDARD LVCMOS33 } [get_ports { led[0] }]
set_property -dict { PACKAGE_PIN P14  IOSTANDARD LVCMOS33 } [get_ports { led[1] }]
set_property -dict { PACKAGE_PIN N16  IOSTANDARD LVCMOS33 } [get_ports { led[2] }]
set_property -dict { PACKAGE_PIN M14  IOSTANDARD LVCMOS33 } [get_ports { led[3] }]

## RGB LEDs LD4, LD5
set_property -dict { PACKAGE_PIN N15  IOSTANDARD LVCMOS33 } [get_ports { rgb[0] }]
set_property -dict { PACKAGE_PIN G17  IOSTANDARD LVCMOS33 } [get_ports { rgb[1] }]
set_property -dict { PACKAGE_PIN L15  IOSTANDARD LVCMOS33 } [get_ports { rgb[2] }]
set_property -dict { PACKAGE_PIN M15  IOSTANDARD LVCMOS33 } [get_ports { rgb[3] }]
set_property -dict { PACKAGE_PIN L14  IOSTANDARD LVCMOS33 } [get_ports { rgb[4] }]
set_property -dict { PACKAGE_PIN G14  IOSTANDARD LVCMOS33 } [get_ports { rgb[5] }]

## Buttons BTN0..BTN3 and switches SW0, SW1: both sides read them
set_property -dict { PACKAGE_PIN D19  IOSTANDARD LVCMOS33 } [get_ports { btn[0] }]
set_property -dict { PACKAGE_PIN D20  IOSTANDARD LVCMOS33 } [get_ports { btn[1] }]
set_property -dict { PACKAGE_PIN L20  IOSTANDARD LVCMOS33 } [get_ports { btn[2] }]
set_property -dict { PACKAGE_PIN L19  IOSTANDARD LVCMOS33 } [get_ports { btn[3] }]
set_property -dict { PACKAGE_PIN M20  IOSTANDARD LVCMOS33 } [get_ports { sw[0] }]
set_property -dict { PACKAGE_PIN M19  IOSTANDARD LVCMOS33 } [get_ports { sw[1] }]

## Shield IO0..IO13 (pins 0..13), with pull-ups so unconnected inputs read 1. IO0..IO3 carry the
## analog machine's sigma-delta outputs A..D, IO4..IO7 its comparator pins, while it owns them.
set_property -dict { PACKAGE_PIN T14  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[0] }]
set_property -dict { PACKAGE_PIN U12  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[1] }]
set_property -dict { PACKAGE_PIN U13  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[2] }]
set_property -dict { PACKAGE_PIN V13  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[3] }]
set_property -dict { PACKAGE_PIN V15  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[4] }]
set_property -dict { PACKAGE_PIN T15  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[5] }]
set_property -dict { PACKAGE_PIN R16  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[6] }]
set_property -dict { PACKAGE_PIN U17  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[7] }]
set_property -dict { PACKAGE_PIN V17  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[8] }]
set_property -dict { PACKAGE_PIN V18  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[9] }]
set_property -dict { PACKAGE_PIN T16  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[10] }]
set_property -dict { PACKAGE_PIN R17  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[11] }]
set_property -dict { PACKAGE_PIN P18  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[12] }]
set_property -dict { PACKAGE_PIN N17  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_io[13] }]

## Pins 26..41: 26 and 27 are only placed (never driven, no pull-up on the codec's MCLK), 28..41 sit
## on the Raspberry Pi header (pins 8 11 13 15 19 21 23 16 10 18 33 35 37 40), with pull-ups
set_property -dict { PACKAGE_PIN U5   IOSTANDARD LVCMOS33 } [get_ports { ck_ioh[0] }]
set_property -dict { PACKAGE_PIN V5   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[1] }]
set_property -dict { PACKAGE_PIN V6   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[2] }]
set_property -dict { PACKAGE_PIN U7   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[3] }]
set_property -dict { PACKAGE_PIN V7   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[4] }]
set_property -dict { PACKAGE_PIN U8   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[5] }]
set_property -dict { PACKAGE_PIN V8   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[6] }]
set_property -dict { PACKAGE_PIN V10  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[7] }]
set_property -dict { PACKAGE_PIN W10  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[8] }]
set_property -dict { PACKAGE_PIN W6   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[9] }]
set_property -dict { PACKAGE_PIN Y6   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[10] }]
set_property -dict { PACKAGE_PIN Y7   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[11] }]
set_property -dict { PACKAGE_PIN W8   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[12] }]
set_property -dict { PACKAGE_PIN Y8   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[13] }]
set_property -dict { PACKAGE_PIN W9   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[14] }]
set_property -dict { PACKAGE_PIN Y9   IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_ioh[15] }]

## Shield A0..A5 as digital pins (pins 14..19), no pull-ups (they share the analog nodes)
set_property -dict { PACKAGE_PIN Y11  IOSTANDARD LVCMOS33 } [get_ports { ck_a[0] }]
set_property -dict { PACKAGE_PIN Y12  IOSTANDARD LVCMOS33 } [get_ports { ck_a[1] }]
set_property -dict { PACKAGE_PIN W11  IOSTANDARD LVCMOS33 } [get_ports { ck_a[2] }]
set_property -dict { PACKAGE_PIN V11  IOSTANDARD LVCMOS33 } [get_ports { ck_a[3] }]
set_property -dict { PACKAGE_PIN T5   IOSTANDARD LVCMOS33 } [get_ports { ck_a[4] }]
set_property -dict { PACKAGE_PIN U10  IOSTANDARD LVCMOS33 } [get_ports { ck_a[5] }]

## XADC inputs A0..A8: A0..A5 single-ended through the shield's divider; the PYNQ-Z2 has no A6..A11,
## the pairs of inputs 6..8 are Raspberry Pi header pins 24/22, 12/32 and 36/38 (0..1 V, no protection)
set_property -dict { PACKAGE_PIN E17  IOSTANDARD LVCMOS33 } [get_ports { an_p[0] }]
set_property -dict { PACKAGE_PIN D18  IOSTANDARD LVCMOS33 } [get_ports { an_n[0] }]
set_property -dict { PACKAGE_PIN E18  IOSTANDARD LVCMOS33 } [get_ports { an_p[1] }]
set_property -dict { PACKAGE_PIN E19  IOSTANDARD LVCMOS33 } [get_ports { an_n[1] }]
set_property -dict { PACKAGE_PIN K14  IOSTANDARD LVCMOS33 } [get_ports { an_p[2] }]
set_property -dict { PACKAGE_PIN J14  IOSTANDARD LVCMOS33 } [get_ports { an_n[2] }]
set_property -dict { PACKAGE_PIN K16  IOSTANDARD LVCMOS33 } [get_ports { an_p[3] }]
set_property -dict { PACKAGE_PIN J16  IOSTANDARD LVCMOS33 } [get_ports { an_n[3] }]
set_property -dict { PACKAGE_PIN J20  IOSTANDARD LVCMOS33 } [get_ports { an_p[4] }]
set_property -dict { PACKAGE_PIN H20  IOSTANDARD LVCMOS33 } [get_ports { an_n[4] }]
set_property -dict { PACKAGE_PIN G19  IOSTANDARD LVCMOS33 } [get_ports { an_p[5] }]
set_property -dict { PACKAGE_PIN G20  IOSTANDARD LVCMOS33 } [get_ports { an_n[5] }]
set_property -dict { PACKAGE_PIN F19  IOSTANDARD LVCMOS33 } [get_ports { an_p[6] }]
set_property -dict { PACKAGE_PIN F20  IOSTANDARD LVCMOS33 } [get_ports { an_n[6] }]
set_property -dict { PACKAGE_PIN C20  IOSTANDARD LVCMOS33 } [get_ports { an_p[7] }]
set_property -dict { PACKAGE_PIN B20  IOSTANDARD LVCMOS33 } [get_ports { an_n[7] }]
set_property -dict { PACKAGE_PIN B19  IOSTANDARD LVCMOS33 } [get_ports { an_p[8] }]
set_property -dict { PACKAGE_PIN A20  IOSTANDARD LVCMOS33 } [get_ports { an_n[8] }]

## Pins 42..47: SCL, SDA (pull-ups on the board), the SPI header's MISO, MOSI, SCK, SS
set_property -dict { PACKAGE_PIN P16  IOSTANDARD LVCMOS33 } [get_ports { ck_x[0] }]
set_property -dict { PACKAGE_PIN P15  IOSTANDARD LVCMOS33 } [get_ports { ck_x[1] }]
set_property -dict { PACKAGE_PIN W15  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_x[2] }]
set_property -dict { PACKAGE_PIN T12  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_x[3] }]
set_property -dict { PACKAGE_PIN H15  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_x[4] }]
set_property -dict { PACKAGE_PIN F16  IOSTANDARD LVCMOS33 PULLUP true } [get_ports { ck_x[5] }]

## Pattern generator: channels 0..7 on Pmod JA, 8..15 on JB, fast edges
set_property -dict { PACKAGE_PIN Y18  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[0] }]
set_property -dict { PACKAGE_PIN Y19  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[1] }]
set_property -dict { PACKAGE_PIN Y16  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[2] }]
set_property -dict { PACKAGE_PIN Y17  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[3] }]
set_property -dict { PACKAGE_PIN U18  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[4] }]
set_property -dict { PACKAGE_PIN U19  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[5] }]
set_property -dict { PACKAGE_PIN W18  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[6] }]
set_property -dict { PACKAGE_PIN W19  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[7] }]
set_property -dict { PACKAGE_PIN W14  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[8] }]
set_property -dict { PACKAGE_PIN Y14  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[9] }]
set_property -dict { PACKAGE_PIN T11  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[10] }]
set_property -dict { PACKAGE_PIN T10  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[11] }]
set_property -dict { PACKAGE_PIN V16  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[12] }]
set_property -dict { PACKAGE_PIN W16  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[13] }]
set_property -dict { PACKAGE_PIN V12  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[14] }]
set_property -dict { PACKAGE_PIN W13  IOSTANDARD LVCMOS33 SLEW FAST DRIVE 8 } [get_ports { pmod[15] }]
## Pmod I2S2 on JA (design/pmod-i2s2.md): JA10 is the A/D's SDOUT, synchronised by two flip-flops.
## JA's pins are shared with the Raspberry Pi header, which pulls JA3, JA4, JA9 and JA10 up.
## PmodAD1 on JA7..10 (design/pmod-ad1-da2.md): JA8, JA9 its data, synchronised the same way
set_false_path -from [get_ports { pmod[5] pmod[6] pmod[7] }]

## Human-facing and software-timed I/O: no I/O timing
set_false_path -from [get_ports { btn[*] sw[*] ck_io[*] ck_a[*] ck_ioh[*] ck_x[*] }]
set_false_path -to   [get_ports { led[*] rgb[*] ck_io[*] ck_a[*] ck_ioh[*] ck_x[*] }]

## Clocks: FCLK0 100 MHz (AXI), FCLK1 200 MHz (engine, pattern generator, DDS), FCLK2 50 MHz (the
## Forth cores). Between FCLK1 and FCLK2 only synchronised handshakes and quasi-static registers
## cross (the pattern generator's, the XADC copy, the owner register): keep their data paths short
## instead of timing them as related clocks. The AXI interconnect constrains its own crossings.
set_max_delay -datapath_only -from [get_clocks clk_fpga_2] -to [get_clocks clk_fpga_1] 5.0
set_max_delay -datapath_only -from [get_clocks clk_fpga_1] -to [get_clocks clk_fpga_2] 5.0
