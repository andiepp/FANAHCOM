// FANAHCOM - who drives the board parts both sides know (design, section 4).
//
// The owner register (the analog machine's engine address 0xF060, 0 after reset) gives parts to
// the Forth cores: bits 3..0 LD3..LD0, 7..4 IO3..IO0 (the DACs A..D), 11..8 IO7..IO4 (the
// comparator pins), bit 12 LD4 and LD5. The shield pins themselves sit in the Forth system's pin
// router (forth/rtl/forth_system.v, HYBRID = 1): ana_own says which of IO0..IO7 the analog
// machine drives, ana_out with what. The audio jack belongs to the analog machine while its audio
// output is on (AUD_SD), otherwise to the Forth tone generator. Only pins depend on this logic.
`timescale 1ns / 1ps
`default_nettype none

module fanahcom_glue (
    input  wire [12:0] owners,
    input  wire [3:0]  ana_led,     // the analog machine: lamps IC, OP, HOLD, overload
    input  wire [5:0]  ana_rgb,     // its LED colours
    input  wire [1:0]  ana_aud,     // {AUD_SD, AUD_PWM}
    input  wire [3:0]  ana_dac,     // sigma-delta outputs A..D (IO0..IO3)
    input  wire [3:0]  ana_cmp,     // comparator pins (IO4..IO7)
    input  wire [3:0]  forth_led,
    input  wire [5:0]  forth_rgb,
    input  wire [1:0]  forth_aud,
    output wire [3:0]  led,
    output wire [5:0]  rgb,
    output wire [1:0]  aud,
    output wire [7:0]  ana_own,
    output wire [7:0]  ana_out
);
    assign led     = (forth_led & owners[3:0]) | (ana_led & ~owners[3:0]);
    assign rgb     = owners[12] ? forth_rgb : ana_rgb;
    assign aud     = ana_aud[1] ? ana_aud : forth_aud;
    assign ana_own = ~owners[11:4];
    assign ana_out = {ana_cmp, ana_dac};
endmodule

`default_nettype wire
