// FANAHCOM - test T1 of design/pmod-ad1-da2.md: the block fanahcom_pmodad against models of the
// PmodAD1's AD7476A pair and the PmodDA2's DAC121S101 pair at the pins.
//   AD7476A model: CS falling starts a conversion of the next code of a pseudo-random sequence; the
//     first leading zero comes out TD ns after CS falls, every following bit TD ns after an SCK
//     falling edge; the old bit holds TH ns after the edge, X in between; after the 16th falling edge
//     and while CS is high the line is X (three-state)
//   DAC121S101 model: checks SYNC high >= 20 ns, DIN setup 5 ns / hold 4.5 ns at every falling edge,
//     SCLK high and low >= 13 ns, 16 bits per frame, then updates its output and power-down bits
// Both rates; patch codes (bipolar, unipolar, clamping), Forth codes, the FIFO with decimation, full and
// lost, clear, power down, a stopped A/D, the sampling-point window.
// Run: analog\fpga\sim\run_pmodad.ps1 [-Td <ns>] (prints PASS or the failures).
`timescale 1ns / 1ps

module tb_pmodad;
`ifndef TD
    localparam real TD = 40.0;            // the A/D's access time after SCK's falling edge
`else
    localparam real TD = `TD;
`endif
    localparam real TH = 10.0;            // its hold time
    reg clk = 0;
    always #2.5 clk = ~clk;               // 200 MHz

    reg         rst = 1, ad_run = 0, da_run = 1;
    reg         io_we = 0;
    reg  [3:0]  io_a = 0;
    reg  [31:0] io_d = 0;
    reg  [3:0]  ra = 0;
    wire [31:0] rword, pair;
    reg         pop = 0;
    wire        cs_o, sck_o, sync_o, dina_o, dinb_o, sclk_o;
    reg         d0 = 1'bx, d1 = 1'bx;
    wire        ad_v;
    wire [11:0] code0, code1;
    wire [1:0]  ad_on, ad_uni;
    wire [7:0]  slot0, slot1;
    reg         l_we = 0;
    reg  [7:0]  l_addr = 0;
    reg  [31:0] l_val = 0;

    fanahcom_pmodad dut (
        .clk(clk), .rst(rst), .ad_run(ad_run), .da_run(da_run), .io_we(io_we), .io_a(io_a), .io_d(io_d),
        .ra(ra), .rword(rword), .pop(pop), .pair(pair),
        .ad_cs(cs_o), .ad_sck(sck_o), .ad_d0(d0), .ad_d1(d1),
        .da_sync(sync_o), .da_dina(dina_o), .da_dinb(dinb_o), .da_sclk(sclk_o),
        .ad_v(ad_v), .ad_code0(code0), .ad_code1(code1), .ad_on(ad_on), .ad_uni(ad_uni),
        .ad_slot0(slot0), .ad_slot1(slot1), .l_we(l_we), .l_addr(l_addr), .l_val(l_val));

    // the I/O blocks' registers in the pattern generator: the pins one clock after the block's outputs
    reg cs = 1, sck = 1, sync_n = 1, dina = 0, dinb = 0, sclk = 1;
    always @(posedge clk) begin
        cs <= cs_o;  sck <= sck_o;  sync_n <= sync_o;  dina <= dina_o;  dinb <= dinb_o;  sclk <= sclk_o;
    end

    integer errors = 0;
    task fail(input [8*80-1:0] what); begin errors = errors + 1; $display("FAIL %0t: %0s", $time, what); end endtask

    // ---- the AD7476A pair -----------------------------------------------------------------------------
    reg  [11:0] lfsr = 12'hACE;
    reg  [11:0] conv0 = 0, conv1 = 0;     // the codes being converted
    reg  [11:0] hist0 [0:1023];           // every conversion's codes, in order
    reg  [11:0] hist1 [0:1023];
    integer     nconv = 0;
    integer     nbit = 0;
    reg  [15:0] w0, w1;
    function [11:0] step(input [11:0] x); step = {x[10:0], x[11] ^ x[10] ^ x[9] ^ x[3]}; endfunction
    always @(negedge cs) begin
        lfsr = step(lfsr);  conv0 = lfsr;
        lfsr = step(lfsr);  conv1 = lfsr;
        hist0[nconv % 1024] = conv0;  hist1[nconv % 1024] = conv1;
        nconv = nconv + 1;
        w0 = {4'd0, conv0};  w1 = {4'd0, conv1};
        nbit = 0;
        #(TD) if (!cs) begin d0 = w0[15]; d1 = w1[15]; end
    end
    always @(posedge cs) begin d0 = 1'bx; d1 = 1'bx; end
    always @(negedge sck) if (!cs) begin : sck_fall
        integer b;
        nbit = nbit + 1;
        b = nbit;
        #(TH)      d0 = 1'bx;  d1 = 1'bx;
        #(TD - TH) if (!cs && b < 16) begin d0 = w0[15 - b]; d1 = w1[15 - b]; end
    end

    // ---- the DAC121S101 pair -------------------------------------------------------------------------
    reg  [15:0] sa = 0, sb = 0, outa = 0, outb = 0;
    integer     dbits = 0, frames = 0;
    realtime    t_sync_up = 0, t_dina = 0, t_dinb = 0, t_fall = -100, t_rise = -100, t_sync_down = 0, last_sync = 0;
    realtime    period = 0;
    always @(dina) t_dina = $realtime;
    always @(dinb) t_dinb = $realtime;
    always @(posedge sync_n) t_sync_up = $realtime;
    always @(negedge sync_n) begin
        if ($realtime - t_sync_up < 20.0 && $realtime > 100) fail("SYNC high < 20 ns");
        if (last_sync > 0) period = $realtime - last_sync;
        last_sync = $realtime;
        dbits = 0;
    end
    always @(posedge sclk) begin
        if ($realtime - t_fall < 13.0) fail("SCLK low < 13 ns");
        t_rise = $realtime;
    end
    always @(negedge sclk) begin
        if ($realtime - t_rise < 13.0 && $realtime > 100) fail("SCLK high < 13 ns");
        t_fall = $realtime;
        if (!sync_n) begin
            if ($realtime - t_dina < 5.0 || $realtime - t_dinb < 5.0) fail("DIN setup < 5 ns");
            sa = {sa[14:0], dina};  sb = {sb[14:0], dinb};
            dbits = dbits + 1;
            if (dbits == 16) begin outa = sa; outb = sb; frames = frames + 1; end
            #4.5 if ($realtime - t_dina < 4.5 || $realtime - t_dinb < 4.5) fail("DIN hold < 4.5 ns");
        end
    end

    // ---- the block's register writes, reads; the patch's slot writes ---------------------------------
    task wr(input [3:0] a, input [31:0] d); begin
        @(posedge clk) begin io_we <= 1; io_a <= a; io_d <= d; end
        @(posedge clk) io_we <= 0;
        #1;
    end endtask
    task rd(input [3:0] a, output [31:0] d); begin
        @(posedge clk) ra <= a;
        @(posedge clk) #1 d = rword;
    end endtask
    task slot(input [7:0] a, input [31:0] v); begin
        @(posedge clk) begin l_we <= 1; l_addr <= a; l_val <= v; end
        @(posedge clk) l_we <= 0;
        #1;
    end endtask
    task frames_wait(input integer n); integer f0; begin
        f0 = frames;
        wait (frames >= f0 + n);
    end endtask

    // the block's samples against the model's conversions: sample k is conversion k
    integer nsamp = 0, bad = 0;
    always @(posedge clk) if (ad_v) begin
        if (nsamp < nconv) begin
            if (code0 !== hist0[nsamp % 1024] || code1 !== hist1[nsamp % 1024]) bad = bad + 1;
        end
        nsamp = nsamp + 1;
    end

    reg [31:0] r;
    string line;
    integer i, k, k0, n0;
    reg [11:0] e0, e1;
    initial begin
        repeat (10) @(posedge clk);
        rst <= 0;
        // ---- the D/A: Forth codes after reset (2048), then set -----------------------------------------
        frames_wait(3);
        if (outa !== 16'h0800 || outb !== 16'h0800) fail("D/A after reset not 2048");
        if (period < 999.0 || period > 1001.0) fail("cycle not 1000 ns at rate 0");
        wr(4'hB, 12'h555);  wr(4'hC, 12'hAAA);
        frames_wait(3);
        if (outa !== 16'h0555 || outb !== 16'h0AAA) fail("D/A Forth codes");
        rd(4'hB, r);  if (r !== 32'h555) fail("read 0xF07B");
        // the patch's codes: bipolar, unipolar, clamping, map off again
        wr(4'h9, 32'h105);                            // DA0: slot 5, on, bipolar
        wr(4'hA, 32'h306);                            // DA1: slot 6, on, unipolar
        frames_wait(3);
        if (outa !== 16'h0800 || outb !== 16'h0000) fail("D/A patch codes after the map write");
        slot(8'd5, 32'h20000000);  slot(8'd6, 32'h20000000);      // +0.5 MU
        frames_wait(3);
        if (outa !== 16'd3072 || outb !== 16'd2048) fail("D/A +0.5 MU");
        slot(8'd5, 32'hC0000000);  slot(8'd6, 32'hC0000000);      // -1 MU
        frames_wait(3);
        if (outa !== 16'd0 || outb !== 16'd0) fail("D/A -1 MU");
        slot(8'd5, 32'h50000000);  slot(8'd6, 32'h7FFFFFFF);      // +1.25 MU, almost +2: clamped
        frames_wait(3);
        if (outa !== 16'd4095 || outb !== 16'd4095) fail("D/A clamping");
        slot(8'd5, 32'h00040000);  slot(8'd6, 32'h00020000);      // half an LSB: rounds up
        slot(8'd7, 32'h40000000);                                 // another slot: no effect
        frames_wait(3);
        if (outa !== 16'd2049 || outb !== 16'd1) fail("D/A rounding");
        rd(4'h9, r);  if (r[27:16] !== 12'd2049 || r[9:0] !== 10'h105) fail("read 0xF079");
        rd(4'h8, r);  if (r[9] !== 1'b1) fail("D/A running");
        wr(4'h9, 32'h005);                            // map off: Forth's code again
        frames_wait(3);
        if (outa !== 16'h0555) fail("D/A map off");
        wr(4'h8, 32'h1);                              // power down: PD1 PD0 = 11
        frames_wait(3);
        if (outa !== 16'h3555) fail("D/A power down");
        wr(4'h8, 32'h0);

        // ---- the A/D ----------------------------------------------------------------------------------
        frames_wait(2);
        if (ad_v) ;
        n0 = nsamp;
        if (nsamp != 0) fail("samples while the A/D is stopped");
        @(negedge cs);  #3 ad_run = 1;                // samples from the next whole conversion
        @(posedge clk);
        nsamp = nconv - 1;                                // line the comparison up with the model
        repeat (40) frames_wait(1);
        if (bad != 0) begin fail("A/D codes differ from the model"); $display("  %0d bad", bad); end
        rd(4'h5, r);  if (r !== 32'd0) begin fail("leading-zero errors"); $display("  0x%08h", r); end
        rd(4'h1, r);  if (r[27:16] !== code0) fail("read 0xF071");
        wr(4'h1, 32'h32A);                            // AD0: slot 0x2A, on, unipolar
        if (slot0 !== 8'h2A || ad_on !== 2'b01 || ad_uni !== 2'b01) fail("A/D map");
        rd(4'h4, r);  k0 = r;
        repeat (10) frames_wait(1);
        rd(4'h4, r);  if (r - k0 < 9 || r - k0 > 11) fail("sample count");

        // ---- the FIFO: every 3rd sample ---------------------------------------------------------------
        wr(4'h0, {16'd3, 3'd0, 1'b1, 3'd0, 5'd10, 3'd0, 1'b0});
        @(posedge ad_v);  k0 = nsamp;                // the first sample after the write: in the FIFO
        repeat (31) @(posedge ad_v);
        @(posedge clk);
        rd(4'h0, r);  if (r[18:10] !== 9'd11) begin fail("FIFO level"); $display("  %0d", r[18:10]); end
        for (i = 0; i < 11; i = i + 1) begin
            rd(4'h3, r);
            e0 = hist0[(k0 + 3 * i) % 1024];  e1 = hist1[(k0 + 3 * i) % 1024];
            if (r !== {1'b1, 3'd0, e1, 4'd0, e0}) begin fail("FIFO pair"); $display("  %0d: %08h, %03h %03h", i, r, e0, e1); end
            @(posedge clk) pop <= 1;  @(posedge clk) pop <= 0;  repeat (2) @(posedge clk);
        end
        rd(4'h3, r);  if (r !== 32'd0) fail("FIFO empty reads 0");
        wr(4'h0, {16'd1, 3'd0, 1'b0, 3'd0, 5'd10, 3'd0, 1'b0});     // every sample, no clear
        repeat (260) @(posedge ad_v);
        @(posedge clk);
        rd(4'h0, r);  if (r[18:10] !== 9'd256 || !r[24]) fail("FIFO full, lost");
        wr(4'h0, {16'd0, 3'd0, 1'b1, 3'd0, 5'd10, 3'd0, 1'b0});     // off, cleared
        rd(4'h0, r);  if (r[18:10] !== 9'd0 || r[24] || r[9] !== 1'b1) fail("FIFO cleared, running");

        // ---- rate 1 -----------------------------------------------------------------------------------
        wr(4'h0, {16'd0, 3'd0, 1'b0, 3'd0, 5'd10, 3'd0, 1'b1});
        @(negedge cs);  @(posedge clk);  nsamp = nconv - 1;  bad = 0;
        repeat (20) frames_wait(1);
        if (period < 1999.0 || period > 2001.0) fail("cycle not 2000 ns at rate 1");
        if (bad != 0) begin fail("A/D codes at rate 1"); $display("  %0d bad", bad); end
        if (outa !== 16'h0555 || outb !== 16'd1) fail("D/A at rate 1");
        rd(4'h5, r);  if (r !== 32'd0) fail("leading-zero errors at rate 1");

        // ---- the sampling point: where does it read right? ---------------------------------------------
        for (k = 0; k < 2; k = k + 1) begin
            line = "";
            for (i = 0; i < 32; i = i + 1) begin
                wr(4'h0, {16'd0, 3'd0, 1'b0, 3'd0, i[4:0], 3'd0, k[0]});
                frames_wait(2);  @(negedge cs);  @(posedge clk);  nsamp = nconv - 1;  bad = 0;
                frames_wait(6);
                if (bad == 0) line = {line, $sformatf(" %0d", i)};
                if (i == 10 && bad != 0) fail("the default point 10 reads wrong");
            end
            $display("rate %0d, TD %0.0f ns: points that read right:%0s", k, TD, line);
        end
        if (errors == 0) $display("PASS"); else $display("%0d FAILURES", errors);
        $finish;
    end
    initial begin #20_000_000; $display("TIMEOUT"); $finish; end
endmodule
