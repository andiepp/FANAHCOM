// FANAHCOM - the Digilent Pmod I2S2 on header JA (design/pmod-i2s2.md): a CS4344 stereo D/A (line
// out) and a CS5343 stereo A/D (line in, jumper JP1 in SLV), both slaves of this block.
//
// Clocks by integer division of the engine's clock (200 MHz), no clock of their own:
//   rate 0: LRCK = clk / 4096 = 48.828 kHz, MCLK = 256 Fs = 12.5 MHz (single speed), SCLK = 64 Fs
//   rate 1: LRCK = clk / 2048 = 97.656 kHz, MCLK = 256 Fs = 25 MHz (double speed), SCLK = 64 Fs
// I2S: LRCK low = left; LRCK and data change on SCLK's falling edge, MSB first one SCLK after the
// LRCK edge; 24 data bits in a 32-bit slot. The A/D changes SDOUT 20 to 70 ns after SCLK's rising
// edge (measured on the board); its SDOUT is sampled through two flip-flops 45 ns after the next
// falling edge at the pin, the middle between two changes at both rates: the bit of SCLK cycle p
// is taken in cycle p + 1 (the pins lag the counter by PIN_LAG clocks: this block's output
// register and the I/O block's).
//
// Line out: each channel plays the patch's value while its map is on (lo_on), averaged over the
// sample period (a box filter at 25 MHz: 512 or 256 terms), otherwise the oldest pair of the
// output FIFO (silence when it is empty). Line in: every pair goes out on in_v (for the patch's
// value slots) and into the input FIFO (for the Forth cores). FIFOs: 64 pairs each, LUT RAM.
`timescale 1ns / 1ps
`default_nettype none

module fanahcom_i2s2 #(
    parameter integer SETTLE_BITS = 12,   // frames after a start or a rate change until "running"
    parameter integer PIN_LAG = 2
) (
    input  wire        clk,
    input  wire        rst,
    input  wire        run,               // the block has JA
    input  wire        ctl_we,            // a write of 0xF068: [0] rate, [1] empty the FIFOs, clear flags
    input  wire [1:0]  ctl_d,
    output reg  [6:0]  pin_o = 7'd0,      // D/A MCLK, LRCK, SCLK, SDIN; A/D MCLK, LRCK, SCLK (JA1..4, 7..9)
    input  wire        sdout,             // A/D SDOUT (JA10)
    output reg         in_v = 1'b0,       // a new line-in pair (one clock)
    output reg  [23:0] in_l = 24'd0,
    output reg  [23:0] in_r = 24'd0,
    input  wire [1:0]  lo_on,             // line out L, R: the patch's (its map is on)
    input  wire [1:0]  lo_we,             // the patch's value for L, R changed
    input  wire [31:0] lo_val,            // that value, Q2.30
    input  wire        pop,               // take the oldest input pair (after reading in_pair)
    output wire [63:0] in_pair,           // {R, 8'd0, L, 7'd0, 1}; all 0 when the FIFO is empty
    input  wire        push,              // an output pair: L in out_pair[31:8], R in [63:40]
    input  wire [63:0] out_pair,
    output wire [31:0] status,            // [0] rate [8] running [15:9] in pairs [22:16] out pairs
                                          // [24] lost [25] missing [26] dropped
    output wire [15:0] play_l,            // the codes played now, upper 16 bits
    output wire [15:0] play_r
);
    reg        rate = 1'b0;
    reg [11:0] cnt = 12'd0;               // position in the sample period (4096 or 2048 clocks)
    reg [SETTLE_BITS:0] settle = 0;       // frames since the start; the top bit: running
    wire       last = rate ? cnt[10:0] == 11'h7FF : cnt == 12'hFFF;
    wire [5:0] b   = rate ? cnt[10:5] : cnt[11:6];   // SCLK cycle in the period (0..63)
    wire [5:0] ph  = rate ? {1'b0, cnt[4:0]} : cnt[5:0];
    wire       s   = b[5];                // slot: 0 left, 1 right
    wire [4:0] p   = b[4:0];              // SCLK cycle in the slot
    // SDOUT is taken 45 ns (9 clocks) after SCLK's falling edge at the pin, 2 flip-flops later
    wire [5:0] samp = PIN_LAG + 6'd9 + 6'd2;

    // ---- the patch's line out: held value, clamped to the D/A's range; box filter -------------------
    wire [23:0] lo_s = (!lo_val[31] && lo_val[30]) ? 24'h7FFFFF :
                       (lo_val[31] && !lo_val[30]) ? 24'h800000 : lo_val[30:7];
    reg  [23:0] hv_l = 24'd0, hv_r = 24'd0;
    reg  signed [33:0] acc_l = 34'sd0, acc_r = 34'sd0;
    reg  [23:0] box_l = 24'd0, box_r = 24'd0;
    wire signed [33:0] avg_l = rate ? acc_l >>> 8 : acc_l >>> 9;
    wire signed [33:0] avg_r = rate ? acc_r >>> 8 : acc_r >>> 9;

    // ---- FIFOs ----------------------------------------------------------------------------------------
    reg  [47:0] in_mem  [0:63];
    reg  [47:0] out_mem [0:63];
    reg  [6:0]  iw = 7'd0, ir = 7'd0, ow = 7'd0, orp = 7'd0;
    wire [6:0]  ic = iw - ir, oc = ow - orp;
    reg         lost = 1'b0, missing = 1'b0, dropped = 1'b0, used = 1'b0;
    wire [47:0] iq = in_mem[ir[5:0]];
    wire [47:0] oq = out_mem[orp[5:0]];
    // the bus side gets the oldest pair and the status from registers, a clock late (200 MHz timing);
    // a read comes several clocks after the pop before it
    reg  [63:0] pair_q = 64'd0;
    reg  [31:0] status_q = 32'd0;
    always @(posedge clk) begin
        pair_q   <= ic == 7'd0 ? 64'd0 : {iq[47:24], 8'd0, iq[23:0], 7'd0, 1'b1};
        status_q <= {5'd0, dropped, missing, lost, 1'b0, oc, ic, settle[SETTLE_BITS], 7'd0, rate};
    end
    assign in_pair = pair_q;
    assign status  = status_q;

    // ---- the serial interfaces ------------------------------------------------------------------------
    reg  [23:0] tx_l = 24'd0, tx_r = 24'd0;
    reg  [23:0] rx = 24'd0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] sd_s = 2'b00;
    wire [23:0] tx = s ? tx_r : tx_l;
    assign play_l = tx_l[23:8];
    assign play_r = tx_r[23:8];

    always @(posedge clk) begin
        sd_s <= {sd_s[0], sdout};
        in_v <= 1'b0;

        // time base
        if (!run || rst) begin
            cnt <= 12'd0;
            settle <= 0;
        end else begin
            cnt <= last ? 12'd0 : cnt + 12'd1;
            if (last && !settle[SETTLE_BITS])
                settle <= settle + 1'b1;
        end
        if (ctl_we && ctl_d[0] != rate) begin
            rate <= ctl_d[0];                // a new rate restarts the converters
            cnt <= 12'd0;
            settle <= 0;
        end

        // pins: MCLK, LRCK, SCLK to both chips, SDIN for bit p-1 of the slot (24 bits, then zeros)
        if (run) begin
            pin_o[0] <= rate ? cnt[2] : cnt[3];   // MCLK 256 x Fs: 12.5 or 25 MHz (both chips'
            pin_o[1] <= s;                        // double speed at 128 x Fs halves the D/A's level)
            pin_o[2] <= rate ? cnt[4] : cnt[5];
            pin_o[3] <= (p >= 5'd1 && p <= 5'd24) ? tx[5'd24 - p] : 1'b0;
            pin_o[4] <= rate ? cnt[2] : cnt[3];
            pin_o[5] <= s;
            pin_o[6] <= rate ? cnt[4] : cnt[5];
        end else
            pin_o <= 7'd0;

        // line in: 24 bits of each slot, a pair after the right one
        if (run && ph == samp) begin
            if (p >= 5'd2 && p <= 5'd25)         // the bits of cycles 1..24
                rx <= {rx[22:0], sd_s[1]};
            else if (p == 5'd26) begin
                if (!s)
                    in_l <= rx;
                else begin
                    in_r <= rx;
                    in_v <= settle[SETTLE_BITS];
                end
            end
        end

        // the patch's values and the box filter (an enable every 8 clocks, 512 or 256 a period)
        if (lo_we[0]) hv_l <= lo_s;
        if (lo_we[1]) hv_r <= lo_s;
        if (cnt[2:0] == 3'd0) begin
            if (cnt == 12'd0) begin
                box_l <= avg_l[23:0];
                box_r <= avg_r[23:0];
                acc_l <= {{10{hv_l[23]}}, hv_l};
                acc_r <= {{10{hv_r[23]}}, hv_r};
            end else begin
                acc_l <= acc_l + {{10{hv_l[23]}}, hv_l};
                acc_r <= acc_r + {{10{hv_r[23]}}, hv_r};
            end
        end

        // a new pair to play, loaded well before its first bit (SCLK cycle 1)
        if (run && cnt == 12'd4) begin
            tx_l <= lo_on[0] ? box_l : (oc != 7'd0 ? oq[23:0] : 24'd0);
            tx_r <= lo_on[1] ? box_r : (oc != 7'd0 ? oq[47:24] : 24'd0);
            if (oc != 7'd0)
                orp <= orp + 7'd1;
            else if (used)
                missing <= 1'b1;
        end
        if (!run) begin
            tx_l <= 24'd0;
            tx_r <= 24'd0;
        end

        // the FIFOs
        if (in_v) begin
            if (ic[6]) lost <= 1'b1;
            else begin
                in_mem[iw[5:0]] <= {in_r, in_l};
                iw <= iw + 7'd1;
            end
        end
        if (pop && ic != 7'd0)
            ir <= ir + 7'd1;
        if (push) begin
            used <= 1'b1;
            if (oc[6]) dropped <= 1'b1;
            else begin
                out_mem[ow[5:0]] <= {out_pair[63:40], out_pair[31:8]};
                ow <= ow + 7'd1;
            end
        end

        if (rst || (ctl_we && ctl_d[1])) begin
            iw <= 7'd0;  ir <= 7'd0;  ow <= 7'd0;  orp <= 7'd0;
            lost <= 1'b0;  missing <= 1'b0;  dropped <= 1'b0;  used <= 1'b0;
        end
        if (rst) begin
            rate <= 1'b0;
            hv_l <= 24'd0;  hv_r <= 24'd0;
            in_l <= 24'd0;  in_r <= 24'd0;
        end
    end
endmodule

`default_nettype wire
