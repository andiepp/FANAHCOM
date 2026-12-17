// FANAHCOM - the Digilent PmodAD1 (2 x AD7476A, 12-bit A/D) on header JA's lower row and the
// PmodDA2 (2 x DAC121S101, 12-bit D/A) on JB's lower row (design/pmod-ad1-da2.md).
//
// One cycle for both modules, by integer division of the engine's clock (200 MHz), no clock of its own:
//   rate 0: SCK = clk / 10 = 20 MHz, one conversion and one D/A update every 200 clocks = 1 MS/s
//   rate 1: SCK = clk / 20 = 10 MHz, every 400 clocks = 500 kS/s
// The cycle is 40 half periods u (H = 5 or 10 clocks each), counted at the pins:
//   u 0 .. 33   CS (A/D) and SYNC (D/A) low; u 34 .. 39 high (150 / 300 ns)
//   SCK/SCLK    high, low in u = 2, 4, .. 32: falling edge k (0 .. 15) at the start of u = 2k + 2
//   A/D         bit j (0 .. 15: 4 leading zeros, then 12 bits MSB first) comes out at CS's falling
//               edge (j = 0) or falling edge j - 1; it is taken POINT clocks after that edge at the
//               pin (through two flip-flops), POINT set by the bus (0 .. 31, after reset 10 = 50 ns)
//   D/A         bit k (MSB first: 0, 0, PD1, PD0, 12 data bits) is set at the rising edge before
//               falling edge k (bit 0 with SYNC), taken by the DAC on falling edge k
// The pins lag this block's counter by PIN_LAG clocks (its output register and the I/O block's in the
// pattern generator): the counter t is pin time, the outputs are worked out for t + PIN_LAG.
//
// The A/D samples go out on ad_v (for the patch's value slots) and, every DECIM-th one, into a FIFO of
// 256 pairs (for the Forth cores). The D/A sends, for each channel, the patch's value while its map
// is on, otherwise the code the Forth side last wrote (2048 = 1.65 V after reset).
//
// Registers (engine addresses 0xF070 + ra, the wrapper decodes 0xF07x):
//   0x0 A/D control  write: [0] rate, [8:4] point, [12] = 1 empty the FIFO and clear lost,
//                           [31:16] FIFO decimation (0: off)
//                    read:  [0] rate, [8:4] point, [9] running, [18:10] FIFO pairs, [24] lost
//   0x1 + c AD map   write: [7:0] value slot, [8] on, [9] unipolar   read: [9:0], [27:16] latest code
//   0x3 FIFO pair    read:  [11:0] AD0, [27:16] AD1, [31] a pair was there (pop takes it out)
//   0x4 samples      read:  conversions since reset
//   0x5 errors       read:  [15:0] AD0, [31:16] AD1: conversions whose leading zeros were not zero
//   0x8 D/A control  write: [0] power down (high impedance)   read: [0], [9] running
//   0x9 + c DA map   write: [7:0] the value slot it plays, [8] on, [9] unipolar
//                    read:  [9:0] as written, [27:16] the code it sends
//   0xB + c DA value write: [11:0] the Forth side's code   read: [11:0]
`timescale 1ns / 1ps
`default_nettype none

module fanahcom_pmodad #(
    parameter integer PIN_LAG = 2
) (
    input  wire        clk,
    input  wire        rst,
    input  wire        ad_run,            // JA7..10 are the A/D's
    input  wire        da_run,            // JB7..10 are the D/A's
    input  wire        io_we,             // a write of 0xF07x
    input  wire [3:0]  io_a,
    input  wire [31:0] io_d,
    input  wire [3:0]  ra,                // the read address's low nibble (0xF070 + ra)
    output reg  [31:0] rword,             // its register (combinational)
    input  wire        pop,               // take the oldest FIFO pair (after reading 0xF073)
    output wire [31:0] pair,              // the oldest pair, as 0xF073 reads
    output reg         ad_cs = 1'b1,      // JA7
    output reg         ad_sck = 1'b1,     // JA10
    input  wire        ad_d0,             // JA8 (asynchronous)
    input  wire        ad_d1,             // JA9
    output reg         da_sync = 1'b1,    // JB7
    output reg         da_dina = 1'b0,    // JB8
    output reg         da_dinb = 1'b0,    // JB9
    output reg         da_sclk = 1'b1,    // JB10
    output reg         ad_v = 1'b0,       // a new pair of samples (one clock)
    output reg  [11:0] ad_code0 = 12'd0,
    output reg  [11:0] ad_code1 = 12'd0,
    output reg  [1:0]  ad_on = 2'd0,      // the patch's maps
    output reg  [1:0]  ad_uni = 2'd0,
    output wire [7:0]  ad_slot0,
    output wire [7:0]  ad_slot1,
    input  wire        l_we,              // an engine slot was written (results and host writes)
    input  wire [7:0]  l_addr,
    input  wire [31:0] l_val
);
    // ---- control ------------------------------------------------------------------------------------
    reg        rate = 1'b0;
    reg        rate_w = 1'b0;            // as written: taken at the end of a cycle, so no clock edge is cut short
    reg  [4:0] point = 5'd10;
    reg [15:0] decim = 16'd0, dleft = 16'd0;
    reg        lost = 1'b0;
    reg        pd = 1'b0;
    reg  [7:0] as [0:1];
    reg  [7:0] ds [0:1];
    reg  [1:0] da_on = 2'd0, da_uni = 2'd0;
    reg [11:0] fcode [0:1];               // the Forth side's codes
    reg [11:0] pcode [0:1];               // the patch's
    assign ad_slot0 = as[0];
    assign ad_slot1 = as[1];
    wire [11:0] send0 = da_on[0] ? pcode[0] : fcode[0];
    wire [11:0] send1 = da_on[1] ? pcode[1] : fcode[1];

    // ---- the cycle: t at the pins, tq = t + PIN_LAG for the outputs ---------------------------------
    wire [3:0] hmax = rate ? 4'd9 : 4'd4;  // H - 1
    reg  [8:0] t = 9'd0;
    reg  [3:0] tsub = 4'd0;               // t mod H
    reg  [5:0] tu = 6'd0;                 // t / H
    reg  [3:0] qsub = PIN_LAG;            // the same for tq
    reg  [5:0] qu = 6'd0;
    wire       t_end = tu == 6'd39 && tsub == hmax;
    wire       q_end = qu == 6'd39 && qsub == hmax;

    // ---- the D/A's frame and the outputs --------------------------------------------------------------
    reg [15:0] w0 = 16'd0, w1 = 16'd0;    // this cycle's words
    wire [3:0] kq = qu == 6'd0 ? 4'd0 : qu[4:1] - (qu[0] ? 4'd0 : 4'd1);   // (qu - 1) / 2 for qu >= 1
    always @(posedge clk) begin
        if (q_end) begin                  // the next output time is u = 0: a new frame
            w0 <= {2'b00, pd, pd, send0};
            w1 <= {2'b00, pd, pd, send1};
        end
        ad_cs   <= !(qu < 6'd34);
        da_sync <= !(qu < 6'd34);
        ad_sck  <= !(qu >= 6'd2 && qu <= 6'd32 && !qu[0]);
        da_sclk <= !(qu >= 6'd2 && qu <= 6'd32 && !qu[0]);
        da_dina <= qu < 6'd33 ? w0[4'd15 - kq] : 1'b0;
        da_dinb <= qu < 6'd33 ? w1[4'd15 - kq] : 1'b0;
        if (rst) begin
            ad_cs <= 1'b1;  da_sync <= 1'b1;  ad_sck <= 1'b1;  da_sclk <= 1'b1;
            da_dina <= 1'b0;  da_dinb <= 1'b0;  w0 <= 16'd0;  w1 <= 16'd0;
        end
    end
    always @(posedge clk) begin
        if (tsub == hmax) begin tsub <= 4'd0; tu <= t_end ? 6'd0 : tu + 6'd1; end
        else tsub <= tsub + 4'd1;
        if (qsub == hmax) begin qsub <= 4'd0; qu <= q_end ? 6'd0 : qu + 6'd1; end
        else qsub <= qsub + 4'd1;
        t <= t_end ? 9'd0 : t + 9'd1;
        if (t_end)
            rate <= rate_w;               // the outputs are PIN_LAG clocks into the next cycle, all idle
        if (rst) begin
            t <= 9'd0;  tsub <= 4'd0;  tu <= 6'd0;  qsub <= PIN_LAG;  qu <= 6'd0;  rate <= 1'b0;
        end
    end

    // ---- the A/D's data: two flip-flops, then taken at 2jH + point + 1 ------------------------------
    (* ASYNC_REG = "TRUE" *) reg [1:0] d0s = 2'b00, d1s = 2'b00;
    reg  [8:0]  st = 9'd11;               // the next sampling time
    reg  [4:0]  j = 5'd0;                 // the next bit
    reg  [15:0] sh0 = 16'd0, sh1 = 16'd0;
    reg  [31:0] count = 32'd0;
    reg  [15:0] err0 = 16'd0, err1 = 16'd0;
    reg         run_q = 1'b0;
    wire [8:0]  two_h = rate ? 9'd20 : 9'd10;
    reg         fifo_push = 1'b0;
    reg  [23:0] fifo_d = 24'd0;
    always @(posedge clk) begin
        d0s <= {d0s[0], ad_d0};
        d1s <= {d1s[0], ad_d1};
        ad_v <= 1'b0;
        fifo_push <= 1'b0;
        run_q <= ad_run;
        if (t_end) begin
            j  <= 5'd0;
            st <= {4'd0, point} + 9'd1;   // d0s[1] in cycle t holds the pin of about t - 1
            if (run_q && j == 5'd16) begin
                ad_code0 <= sh0[11:0];
                ad_code1 <= sh1[11:0];
                ad_v     <= 1'b1;
                count    <= count + 32'd1;
                if (sh0[15:12] != 4'd0 && err0 != 16'hFFFF) err0 <= err0 + 16'd1;
                if (sh1[15:12] != 4'd0 && err1 != 16'hFFFF) err1 <= err1 + 16'd1;
                if (decim != 16'd0) begin
                    if (dleft == 16'd0) begin
                        dleft     <= decim - 16'd1;
                        fifo_push <= 1'b1;
                        fifo_d    <= {sh1[11:0], sh0[11:0]};
                    end else
                        dleft <= dleft - 16'd1;
                end
            end
        end else if (j < 5'd16 && t == st) begin
            sh0 <= {sh0[14:0], d0s[1]};
            sh1 <= {sh1[14:0], d1s[1]};
            j   <= j + 5'd1;
            st  <= st + two_h;
        end
        if (io_we && io_a == 4'h0)
            dleft <= 16'd0;               // the first sample after a write goes into the FIFO
        if (rst) begin
            j <= 5'd0;  st <= 9'd11;  count <= 32'd0;  err0 <= 16'd0;  err1 <= 16'd0;  dleft <= 16'd0;
            ad_code0 <= 12'd0;  ad_code1 <= 12'd0;
        end
    end

    // ---- the FIFO: 256 pairs, LUT RAM ---------------------------------------------------------------
    (* ram_style = "distributed" *) reg [23:0] mem [0:255];
    reg  [8:0]  wp = 9'd0, rp = 9'd0;
    wire [8:0]  fc = wp - rp;
    reg  [31:0] pair_q = 32'd0;
    assign pair = pair_q;
    always @(posedge clk) begin
        if (fifo_push && !fc[8])
            mem[wp[7:0]] <= fifo_d;
        pair_q <= fc == 9'd0 ? 32'd0 : {1'b1, 3'd0, mem[rp[7:0]][23:12], 4'd0, mem[rp[7:0]][11:0]};
    end
    always @(posedge clk) begin
        if (fifo_push) begin
            if (fc[8]) lost <= 1'b1;
            else       wp <= wp + 9'd1;
        end
        if (pop && fc != 9'd0)
            rp <= rp + 9'd1;
        if (io_we && io_a == 4'h0) begin
            rate_w <= io_d[0];
            point  <= io_d[8:4];
            decim <= io_d[31:16];
            if (io_d[12]) begin wp <= 9'd0; rp <= 9'd0; lost <= 1'b0; end
        end
        if (rst) begin
            rate_w <= 1'b0;  point <= 5'd10;  decim <= 16'd0;  wp <= 9'd0;  rp <= 9'd0;  lost <= 1'b0;
        end
    end

    // ---- maps and the D/A's codes ---------------------------------------------------------------------
    // the patch's value: three registered stages (200 MHz): scale with rounding, clamp, store
    reg         s1_we = 1'b0, s2_we = 1'b0, s3_we = 1'b0;
    reg  [7:0]  s1_a = 8'd0, s2_a = 8'd0, s3_a = 8'd0;
    reg  [11:0] s3_b = 12'd0, s3_u = 12'd0;   // both ranges' codes, clamped
    reg  [31:0] s1_v = 32'd0;
    reg  signed [13:0] s2_b = 14'sd0;     // value / 2^19, rounded
    reg  signed [14:0] s2_u = 15'sd0;     // value / 2^18, rounded
    wire signed [32:0] vb = $signed({s1_v[31], s1_v}) + 33'sd262144;
    wire signed [32:0] vu = $signed({s1_v[31], s1_v}) + 33'sd131072;
    wire signed [14:0] b2 = $signed(s2_b) + 15'sd2048;
    wire [11:0] cb = b2 < 15'sd0 ? 12'd0 : b2 > 15'sd4095 ? 12'd4095 : b2[11:0];
    wire [11:0] cu = s2_u < 15'sd0 ? 12'd0 : s2_u > 15'sd4095 ? 12'd4095 : s2_u[11:0];
    integer c;
    always @(posedge clk) begin
        s1_we <= l_we;  s1_a <= l_addr;  s1_v <= l_val;
        s2_we <= s1_we; s2_a <= s1_a;
        s2_b  <= vb[32:19];
        s2_u  <= vu[32:18];
        s3_we <= s2_we; s3_a <= s2_a;
        s3_b  <= cb;
        s3_u  <= cu;
        for (c = 0; c < 2; c = c + 1) begin
            if (s3_we && da_on[c] && s3_a == ds[c])
                pcode[c] <= da_uni[c] ? s3_u : s3_b;
            if (io_we && io_a == 4'h9 + c) begin
                ds[c]     <= io_d[7:0];
                da_on[c]  <= io_d[8];
                da_uni[c] <= io_d[9];
                pcode[c]  <= io_d[9] ? 12'd0 : 12'd2048;
            end
            if (io_we && io_a == 4'hB + c)
                fcode[c] <= io_d[11:0];
            if (io_we && io_a == 4'h1 + c) begin
                as[c]     <= io_d[7:0];
                ad_on[c]  <= io_d[8];
                ad_uni[c] <= io_d[9];
            end
        end
        if (io_we && io_a == 4'h8)
            pd <= io_d[0];
        if (rst) begin
            pd <= 1'b0;  da_on <= 2'd0;  da_uni <= 2'd0;  ad_on <= 2'd0;  ad_uni <= 2'd0;
            for (c = 0; c < 2; c = c + 1) begin
                ds[c] <= 8'd0;  as[c] <= 8'd0;  fcode[c] <= 12'd2048;  pcode[c] <= 12'd2048;
            end
        end
    end

    // ---- reads ----------------------------------------------------------------------------------------
    always @(*) begin
        case (ra)
            4'h0: rword = {7'd0, lost, 5'd0, fc, run_q, point, 3'd0, rate_w};
            4'h1: rword = {4'd0, ad_code0, 6'd0, ad_uni[0], ad_on[0], as[0]};
            4'h2: rword = {4'd0, ad_code1, 6'd0, ad_uni[1], ad_on[1], as[1]};
            4'h3: rword = pair_q;
            4'h4: rword = count;
            4'h5: rword = {err1, err0};
            4'h8: rword = {22'd0, da_run, 8'd0, pd};
            4'h9: rword = {4'd0, send0, 6'd0, da_uni[0], da_on[0], ds[0]};
            4'hA: rword = {4'd0, send1, 6'd0, da_uni[1], da_on[1], ds[1]};
            4'hB: rword = {20'd0, fcode[0]};
            4'hC: rword = {20'd0, fcode[1]};
            default: rword = 32'd0;
        endcase
    end
endmodule

`default_nettype wire
