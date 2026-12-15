// FANAHCOM - test T1 of design/pmod-i2s2.md: the codec block fanahcom_i2s2 against a model of the
// Pmod I2S2's two chips at its pins: an I2S receiver for the CS4344 (checks the clocks' ratios, the
// one-SCLK delay, MSB first, the zero bits) and an I2S transmitter for the CS5343 (a slave: it
// puts out the bit of SCLK cycle k TD ns after that cycle's rising edge at the pin; measured on the
// board: TD 20 to 70 ns; the codec reads it up to TD 120 ns at the double rate). Both rates; FIFO
// playback, line in, the FIFOs' flags, the patch's line out through the box filter, clamping, stop and restart.
// Run: analog\fpga\sim\run_i2s2.ps1 [-Td <ns>] (prints PASS or the failures).
`timescale 1ns / 1ps

module tb_i2s2;
`ifndef TD
    localparam real TD = 40.0;            // the A/D's delay from SCLK's rising edge to its next bit
`else
    localparam real TD = `TD;
`endif
    reg clk = 0;
    always #2.5 clk = ~clk;               // 200 MHz

    reg         rst = 1, run = 0;
    reg         ctl_we = 0;
    reg  [1:0]  ctl_d = 0;
    wire [6:0]  pin_o;
    reg         sdout = 0;
    wire        in_v;
    wire [23:0] in_l, in_r;
    reg  [1:0]  lo_on = 0, lo_we = 0;
    reg  [31:0] lo_val = 0;
    reg         pop = 0, push = 0;
    wire [63:0] in_pair;
    reg  [63:0] out_pair = 0;
    wire [31:0] status;
    wire [15:0] play_l, play_r;

    fanahcom_i2s2 #(.SETTLE_BITS(2)) dut (
        .clk(clk), .rst(rst), .run(run), .ctl_we(ctl_we), .ctl_d(ctl_d), .pin_o(pin_o), .sdout(sdout),
        .in_v(in_v), .in_l(in_l), .in_r(in_r), .lo_on(lo_on), .lo_we(lo_we), .lo_val(lo_val),
        .pop(pop), .in_pair(in_pair), .push(push), .out_pair(out_pair), .status(status),
        .play_l(play_l), .play_r(play_r));

    // the I/O blocks' registers: the pins one clock after pin_o
    reg [6:0] ja = 0;
    always @(posedge clk) ja <= pin_o;
    wire da_mclk = ja[0], da_lrck = ja[1], da_sclk = ja[2], da_sdin = ja[3];
    wire ad_mclk = ja[4], ad_lrck = ja[5], ad_sclk = ja[6];

    integer errors = 0;
    task fail(input [8*120-1:0] msg); begin errors = errors + 1; $display("FAIL %0t: %0s", $time, msg); end endtask

    // ---- the CS4344 model: bits on SCLK's rising edge ----------------------------------------------
    integer da_k = 0;                     // rising edges since the LRCK change
    reg     da_lr_prev = 0;
    reg [23:0] da_w = 0, da_lw = 0;
    reg [23:0] dac_l [0:4095], dac_r [0:4095];
    integer dac_n = 0;
    integer zero_bad = 0;
    always @(posedge da_sclk) begin
        if (da_lrck != da_lr_prev) da_k = 0; else da_k = da_k + 1;
        da_lr_prev = da_lrck;
        if (da_k >= 1 && da_k <= 24) da_w = {da_w[22:0], da_sdin};
        else if (da_sdin !== 1'b0) zero_bad = zero_bad + 1;
        if (da_k == 25) begin
            if (!da_lrck) da_lw = da_w;
            else begin
                dac_l[dac_n % 4096] = da_lw;
                dac_r[dac_n % 4096] = da_w;
                dac_n = dac_n + 1;
            end
        end
    end

    // ---- the CS5343 model: the next bit after SCLK's rising edge; pair n carries its number ---------
    function [23:0] adc_word(input integer n, input integer ch);
        reg [31:0] h;
        begin
            h = n[11:0] * 32'h9E3779B1 + ch * 32'h7F4A7C15;
            adc_word = {h[31:20], n[11:0] ^ (ch ? 12'hFFF : 12'h000)};
        end
    endfunction
    integer ad_k = 0, ad_n = 0;
    reg     ad_lr_prev = 0;
    reg [23:0] ad_w = 0;
    always @(posedge ad_sclk) begin       // rising edge k of a slot: its bit follows (MSB at k = 1)
        if (ad_lrck != ad_lr_prev) begin
            ad_k = 0;
            if (!ad_lrck) ad_n = ad_n + 1;    // a new pair
            ad_w = adc_word(ad_n, ad_lrck);
        end else ad_k = ad_k + 1;
        ad_lr_prev = ad_lrck;
        sdout <= #(TD) (ad_k >= 1 && ad_k <= 24) ? ad_w[24 - ad_k] : 1'b0;
    end

    // ---- line in as the codec saw it ------------------------------------------------------------------
    reg [23:0] li_l [0:4095], li_r [0:4095];
    integer li_n = 0;
    always @(posedge clk) if (in_v) begin li_l[li_n % 4096] = in_l; li_r[li_n % 4096] = in_r; li_n = li_n + 1; end

    // ---- clock checks: periods measured at the pins ----------------------------------------------------
    realtime t_m = 0, t_s = 0, t_l = 0, p_m = 0, p_s = 0, p_l = 0;
    always @(posedge da_mclk) begin p_m = $realtime - t_m; t_m = $realtime; end
    always @(posedge da_sclk) begin p_s = $realtime - t_s; t_s = $realtime; end
    always @(posedge da_lrck) begin p_l = $realtime - t_l; t_l = $realtime; end
    integer same_bad = 0;
    always @(posedge clk) if (run && (ad_mclk !== da_mclk || ad_lrck !== da_lrck || ad_sclk !== da_sclk)) same_bad = same_bad + 1;

    // ---- helpers ---------------------------------------------------------------------------------------
    task ctl(input [1:0] d); begin @(negedge clk); ctl_d = d; ctl_we = 1; @(negedge clk); ctl_we = 0; @(negedge clk); end endtask   // status: a clock late
    task frames(input integer n); integer f; begin for (f = 0; f < n; f = f + 1) @(posedge dut.last); @(negedge clk); end endtask
    task push_pair(input [23:0] l, input [23:0] r);
        begin @(negedge clk); out_pair = {r, 8'h11, l, 8'h22}; push = 1; @(negedge clk); push = 0; end
    endtask
    task set_lo(input integer ch, input [31:0] v);
        begin @(negedge clk); lo_val = v; lo_we = ch == 0 ? 2'b01 : 2'b10; @(negedge clk); lo_we = 0; end
    endtask
    task wait_cnt(input integer c); begin @(posedge clk); while (dut.cnt != c) @(posedge clk); @(negedge clk); end endtask

    // FIFO playback: n pairs pushed, found in order at the D/A, silence after them
    task check_playback(input integer n, input integer seed);
        integer k, start, base, found;
        reg [23:0] l, r;
        begin
            start = dac_n;
            for (k = 0; k < n; k = k + 1) begin
                l = (seed + k) * 24'h3B9AC7 ^ 24'h800001;  r = ~((seed + k) * 24'h1F35A3);
                push_pair(l, r);
            end
            frames(n + 4);
            found = -1;
            l = seed * 24'h3B9AC7 ^ 24'h800001;            // 24 bits, as sent
            for (k = start; k < dac_n && found < 0; k = k + 1)
                if (dac_l[k % 4096] == l) found = k;
            if (found < 0) fail("playback: first pair not at the D/A");
            else begin
                for (k = 0; k < n; k = k + 1) begin
                    l = (seed + k) * 24'h3B9AC7 ^ 24'h800001;  r = ~((seed + k) * 24'h1F35A3);
                    if (dac_l[(found + k) % 4096] !== l || dac_r[(found + k) % 4096] !== r) begin
                        fail("playback: pair differs");
                        $display("  pair %0d: got %h %h, sent %h %h", k, dac_l[(found + k) % 4096], dac_r[(found + k) % 4096], l, r);
                    end
                end
                if (dac_l[(found + n) % 4096] !== 0 || dac_r[(found + n) % 4096] !== 0) fail("playback: no silence after the pairs");
            end
            if (!status[25]) fail("playback: missing flag not set after the FIFO ran empty");
        end
    endtask

    // line in: consecutive pairs, each the A/D's word for its number
    task check_line_in(input integer m);
        integer k, start, n0;
        begin
            start = li_n;
            frames(m + 2);
            if (li_n - start < m) fail("line in: too few pairs");
            for (k = start; k < li_n; k = k + 1) begin
                n0 = li_l[k % 4096][11:0];
                if (li_l[k % 4096] !== adc_word(n0, 0) || li_r[k % 4096] !== adc_word(n0, 1)) begin
                    fail("line in: pair differs from the A/D's");
                    $display("  %h %h for n %0d: %h %h", li_l[k % 4096], li_r[k % 4096], n0, adc_word(n0, 0), adc_word(n0, 1));
                end
                if (k > start && li_l[k % 4096][11:0] != li_l[(k - 1) % 4096][11:0] + 12'd1) fail("line in: a pair missing");
            end
        end
    endtask

    task check_clocks(input integer period);   // clocks per LRCK period
        begin
            frames(2);
            if (p_m != period * 5.0 / 256) begin fail("MCLK period"); $display("  %0t", p_m); end
            if (p_s != period * 5.0 / 64) begin fail("SCLK period"); $display("  %0t", p_s); end
            if (p_l != period * 5.0) begin fail("LRCK period"); $display("  %0t", p_l); end
        end
    endtask

    // FIFO read-out: the input pairs in in_pair's format, in order, then empty
    task check_in_fifo;
        integer k, c;
        reg [63:0] q;
        begin
            ctl({1'b1, dut.rate});       // empty both
            frames(10);
            c = status[15:9];
            if (c < 9 || c > 11) begin fail("input FIFO level after 10 frames"); $display("  %0d", c); end
            for (k = 0; k < c; k = k + 1) begin
                @(negedge clk); q = in_pair; pop = 1; @(negedge clk); pop = 0;
                if (q[0] !== 1'b1 || q[7:1] !== 0 || q[39:32] !== 0) fail("in_pair format");
                if (q[31:8] !== adc_word(q[19:8], 0) || q[63:40] !== adc_word(q[19:8], 1)) fail("in_pair data");
            end
            @(negedge clk);
            if (status[15:9] > 1) fail("input FIFO not emptied");
            frames(70);
            if (status[15:9] != 64) fail("input FIFO not full after 70 frames");
            if (!status[24]) fail("lost flag not set");
            ctl({1'b1, dut.rate});
            if (status[24] || status[15:9] != 0) fail("clear did not clear");
        end
    endtask

    task check_dropped;
        integer k;
        begin
            ctl({1'b1, dut.rate});
            for (k = 0; k < 70; k = k + 1) push_pair(k + 1, k + 1);
            if (!status[26]) fail("dropped flag not set");
            if (status[22:16] < 62) fail("output FIFO not full");
            frames(70);
            ctl({1'b1, dut.rate});
        end
    endtask

    // the patch's line out: L averaged over each period, R from the FIFO
    task check_box(input integer period);
        integer k, start, hits;
        begin
            lo_on = 2'b01;
            set_lo(0, 32'h20000000);                        // +0.5 MU
            frames(2);
            start = dac_n;
            for (k = 0; k < 6; k = k + 1) begin            // +0.5 MU first half, -0.25 MU second half
                wait_cnt(period / 2 - 4);  set_lo(0, 32'hF0000000);
                wait_cnt(period - 4);      set_lo(0, 32'h20000000);
            end
            push_pair(24'h123456, 24'h654321);
            frames(4);
            hits = 0;
            for (k = start; k < dac_n; k = k + 1) if (dac_l[k % 4096] == 24'h100000) hits = hits + 1;
            if (hits < 4) begin fail("box filter: average of two halves"); $display("  %0d hits", hits); end
            hits = 0;
            for (k = start; k < dac_n; k = k + 1) if (dac_r[k % 4096] == 24'h654321) hits = hits + 1;
            if (hits != 1) fail("box filter: R from the FIFO beside L from the patch");
            set_lo(0, 32'h60000000);  frames(3);           // +1.5 MU: clamped
            if (dac_l[(dac_n - 1) % 4096] !== 24'h7FFFFF) fail("clamp +");
            set_lo(0, 32'hA0000000);  frames(3);           // -1.5 MU
            if (dac_l[(dac_n - 1) % 4096] !== 24'h800000) fail("clamp -");
            set_lo(0, 32'h0ABCDE80);  frames(3);           // constant: exact
            if (dac_l[(dac_n - 1) % 4096] !== 24'h1579BD) begin fail("constant"); $display("  %h", dac_l[(dac_n - 1) % 4096]); end
            if (play_l !== 16'h1579) fail("play_l");
            lo_on = 2'b00;
            ctl({1'b1, dut.rate});
        end
    endtask

    initial begin
        repeat (10) @(negedge clk);
        rst = 0;
        repeat (10) @(negedge clk);
        if (pin_o !== 0) fail("pins not quiet before run");
        run = 1;
        frames(6);
        if (!status[8]) fail("not running after settling");
        $display("rate 0");
        check_clocks(4096);
        check_line_in(20);
        check_in_fifo;
        check_playback(12, 5);
        ctl(2'b10);
        check_dropped;
        check_box(4096);

        $display("rate 1");
        ctl(2'b01);
        if (status[8]) fail("still running right after a rate change");
        frames(6);
        if (!status[8] || !status[0]) fail("rate 1 not running");
        check_clocks(2048);
        check_line_in(20);
        check_in_fifo;
        check_playback(12, 77);
        ctl(2'b11);
        check_box(2048);

        $display("stop");
        run = 0;
        repeat (20) @(negedge clk);
        if (pin_o !== 0 || status[8]) fail("pins or running after stop");
        run = 1;
        frames(6);
        check_line_in(5);

        if (zero_bad) begin fail("SDIN not 0 outside the 24 data bits"); $display("  %0d", zero_bad); end
        if (same_bad) fail("the two chips' clocks differ");
        if (errors == 0) $display("PASS (TD %0.1f ns)", TD);
        else $display("FAILED: %0d", errors);
        $finish;
    end
    initial begin #120ms; $display("FAILED: timeout"); $finish; end
endmodule
