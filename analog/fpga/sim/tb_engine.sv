// Unit testbench of the engine (design 7): replays the vector files of tools/RtlVectors and compares
// every frame with the C# model, bit for bit: values, mode, run frames, overload lamps, peaks,
// integrator states and generator phases. The file list is vectors/vectors.lst (run directory).
// With +define+AXI the same checks go through the AXI4-Lite wrapper fanacom_top (design 4.9).
// With +define+SERIAL they run on the entry board's serial engine ac_serial (design 4.12), which also
// has every frame's clocks checked (K in the vector file).
`timescale 1ns / 1ps

module tb_engine;
    logic clk = 1'b0, rst = 1'b1;
    always #2.5 clk = ~clk;                   // 200 MHz

    logic        wr_valid = 1'b0, wr_ready;
    logic [15:0] wr_addr = '0;
    logic [63:0] wr_data = '0;
    logic        rd_en = 1'b0, rd_valid;
    logic [15:0] rd_addr = '0;
    logic [63:0] rd_data;
    logic        idle, frame_done;

    int errors, total_errors, frames_checked, max_clocks, sum_clocks, captures, k_clocks;
    logic [1:0]  mode_o;
    logic        ovl_o;
    int slots;
    logic [63:0] buffer [0:4095];
    // FANAHCOM's audio check: slot values, their codes, the sigma-delta's ones in 65536 steps
    logic [31:0] au_val [0:2] = '{32'h20000000, 32'hE0000000, 32'h60000000};
    logic [15:0] au_code [0:2] = '{16'hC000, 16'h4000, 16'hFFFF};
    int          au_ones [0:2] = '{49152, 16384, 65535};

`ifdef AXI
    logic [19:0] awaddr = '0, araddr = '0;
    logic [31:0] wdata = '0, rdata;
    logic        awvalid = 1'b0, wvalid = 1'b0, arvalid = 1'b0, awready, wready, bvalid, arready, rvalid;
    logic [3:0]  led, dac, cmp;
    logic [1:0]  sw = 2'b00;
    logic [3:0]  btn = 4'b0000;
    logic [5:0]  rgb;
    logic [1:0]  bresp, rresp;
    logic [1:0]  aud;                  // FANAHCOM
    logic [12:0] owners;
    logic [15:0] pm_sel, pm_o, pm_t;   // FANAHCOM: the Pmod channels the analog side drives
    wire  [6:0]  i2s_o = pm_o[6:0];    // the Pmod I2S2's pins
    logic        i2s_sd = 0;           // line out looped back to line in, as with the cable: SDIN taken at SCLK's
    always @(posedge i2s_o[2]) i2s_sd <= i2s_o[3];   // rising edge, when the A/D puts out its bit
    // the PmodAD1 and PmodDA2 (design/pmod-ad1-da2.md, T2) through the pattern generator's I/O registers,
    // DA2 channel A looped to AD1 input 0, B to 1: the A/D converts what the D/A put out last
    logic [15:0] pm_q = 16'hFFFF;
    always @(posedge clk) pm_q <= pm_o;
    wire         p_cs = pm_q[4], p_sck = pm_q[7], p_sync = pm_q[12], p_dina = pm_q[13], p_dinb = pm_q[14], p_sclk = pm_q[15];
    logic [15:0] da_sa = 0, da_sb = 0, da_a = 0, da_b = 0, ad_w0 = 0, ad_w1 = 0;
    int          da_n = 0, ad_n = 0;
    logic        ad_d0 = 0, ad_d1 = 0;
    always @(negedge p_sync) da_n = 0;
    always @(negedge p_sclk) if (!p_sync) begin
        da_sa = {da_sa[14:0], p_dina};  da_sb = {da_sb[14:0], p_dinb};
        if (++da_n == 16) begin da_a = da_sa; da_b = da_sb; end
    end
    always @(negedge p_cs) begin
        ad_w0 = {4'd0, da_a[11:0]};  ad_w1 = {4'd0, da_b[11:0]};  ad_n = 0;
        #30 begin ad_d0 = ad_w0[15]; ad_d1 = ad_w1[15]; end
    end
    always @(negedge p_sck) if (!p_cs) begin
        ad_n++;
        #30 if (ad_n < 16) begin ad_d0 = ad_w0[15 - ad_n]; ad_d1 = ad_w1[15 - ad_n]; end
    end
    wire  [15:0] pm_i = {8'd0, i2s_sd, ad_d1, ad_d0, 5'd0};

    fanacom_top #(.DEBOUNCE(40), .REFRESH_BITS(12), .I2S_SETTLE(2)) dut (
        .s_axi_aclk(clk), .s_axi_aresetn(!rst),
        .s_axi_awaddr(awaddr), .s_axi_awprot(3'd0), .s_axi_awvalid(awvalid), .s_axi_awready(awready),
        .s_axi_wdata(wdata), .s_axi_wstrb(4'hF), .s_axi_wvalid(wvalid), .s_axi_wready(wready),
        .s_axi_bresp(bresp), .s_axi_bvalid(bvalid), .s_axi_bready(1'b1),
        .s_axi_araddr(araddr), .s_axi_arprot(3'd0), .s_axi_arvalid(arvalid), .s_axi_arready(arready),
        .s_axi_rdata(rdata), .s_axi_rresp(rresp), .s_axi_rvalid(rvalid), .s_axi_rready(1'b1),
        .led(led), .an_p(9'd0), .an_n(9'd0), .dac(dac), .cmp(cmp), .sw(sw), .btn(btn), .rgb(rgb),
        .aud(aud), .owners(owners), .pm_sel(pm_sel), .pm_o(pm_o), .pm_t(pm_t), .pm_i(pm_i),
        .xb_req(), .xb_a(), .xb_d(), .xb_ack(1'b0),
        .lk_req(1'b0), .lk_addr(16'd0), .lk_wdata(64'd0), .lk_we(1'b0), .lk_ack(), .lk_rdata());

    // AXI4-Lite transfers as the PS makes them; every task starts and ends 1 ns after a clock edge
    task automatic axi_write(input logic [19:0] a, input logic [31:0] d);
        bit aw_done = 0, b_done = 0, hs_aw, hs_b;
        int guard = 0;
        awaddr = a;  wdata = d;  awvalid = 1'b1;  wvalid = 1'b1;
        while (!(aw_done && b_done)) begin
            if (++guard == 2000) begin $display("AXI write %h hangs: aw_done %0d b_done %0d", a, aw_done, b_done); $finish; end
            hs_aw = awvalid && awready && wready;
            hs_b  = bvalid;
            @(posedge clk); #1;
            if (hs_aw) begin awvalid = 1'b0;  wvalid = 1'b0;  aw_done = 1; end
            if (hs_b) b_done = 1;
        end
    endtask

    task automatic axi_read(input logic [19:0] a, output logic [31:0] d);
        bit ar_done = 0, r_done = 0, hs_ar, hs_r;
        int guard = 0;
        araddr = a;  arvalid = 1'b1;
        while (!(ar_done && r_done)) begin
            if (++guard == 2000) begin $display("AXI read %h hangs: ar_done %0d r_done %0d", a, ar_done, r_done); $finish; end
            hs_ar = arvalid && arready;
            hs_r  = rvalid;
            if (hs_r) d = rdata;
            @(posedge clk); #1;
            if (hs_ar) begin arvalid = 1'b0;  ar_done = 1; end
            if (hs_r) r_done = 1;
        end
    endtask

    task automatic push(input logic [15:0] a, input logic [63:0] d);
        axi_write({1'b0, a, 3'b000}, d[31:0]);
        axi_write({1'b0, a, 3'b100}, d[63:32]);
    endtask

    task automatic read_one(input logic [15:0] a, output logic [63:0] d);
        axi_read({1'b0, a, 3'b000}, d[31:0]);
        axi_read({1'b0, a, 3'b100}, d[63:32]);
    endtask

    task automatic read_block(input logic [15:0] base, input int n);   // low words only
        for (int k = 0; k < n; k++) begin
            buffer[k][63:32] = '0;
            axi_read({1'b0, base + 16'(k), 3'b000}, buffer[k][31:0]);
        end
    endtask

    task automatic wait_idle();
        logic [63:0] s;
        int guard = 0;
        do begin
            read_one(16'h0300, s);
            if (++guard == 2000) begin $display("wait_idle hangs: status %h", s); $finish; end
        end while (!s[4]);
    endtask
`else
    logic [127:0] chan_o;
    logic        chan_v_o, chan_op_o;
    logic        cmp_v_o, cmp_dec_o;
    logic [7:0]  cmp_slot_o;
    logic        slot_we_o;
    logic [7:0]  slot_addr_o;
    logic [31:0] slot_val_o;
`ifdef SERIAL
    ac_serial dut (.*);
`else
    ac_engine dut (.*);
`endif

    task automatic push(input logic [15:0] a, input logic [63:0] d);
        wr_addr = a;  wr_data = d;  wr_valid = 1'b1;
        do @(posedge clk); while (!wr_ready);
        #1 wr_valid = 1'b0;
    endtask

    // n consecutive reads from base into buffer, one a clock
    task automatic read_block(input logic [15:0] base, input int n);
        for (int k = 0; k < n + 2; k++) begin
            rd_en = k < n;
            rd_addr = base + 16'(k);
            @(posedge clk);
            #1;
            if (k >= 1 && rd_valid) buffer[k - 1] = rd_data;
        end
        rd_en = 1'b0;
        @(posedge clk); #1;
        buffer[n - 1] = rd_valid ? rd_data : buffer[n - 1];
    endtask

    function automatic logic [63:0] read_one_result();
        return buffer[0];
    endfunction

    task automatic read_one(input logic [15:0] a, output logic [63:0] d);
        rd_en = 1'b1;  rd_addr = a;
        @(posedge clk); #1 rd_en = 1'b0;
        @(posedge clk); #1;
        d = rd_data;
    endtask

    task automatic wait_idle();
        do begin @(posedge clk); #1; end while (!idle);
    endtask
`endif

    task automatic fail(input string what);
        errors++;
        if (errors <= 20) $display("  MISMATCH %s", what);
    endtask

    initial begin
        int lst, fd, code, n_files;
        string file, cmd, line, title;
        logic [63:0] d, expect64;
        int mode, frames, run_frames, any_ovl, unit;
        logic [31:0] expect32;

        lst = $fopen("vectors/vectors.lst", "r");
        if (lst == 0) begin $display("no vectors/vectors.lst"); $finish; end
        total_errors = 0;
        n_files = 0;
        while ($fgets(file, lst) > 0) begin
            if (file.len() < 2) continue;
            if (file[file.len() - 1] == "\n") file = file.substr(0, file.len() - 2);
            if (file[file.len() - 1] == "\r") file = file.substr(0, file.len() - 2);
            fd = $fopen(file, "r");
            if (fd == 0) begin $display("cannot open %s", file); total_errors++; continue; end
            n_files++;

            // a fresh machine for every file
            rst = 1'b1;
            repeat (4) @(posedge clk);
            #1 rst = 1'b0;
            errors = 0;  frames_checked = 0;  max_clocks = 0;  sum_clocks = 0;  captures = 0;  title = file;  k_clocks = -1;

            while ($fscanf(fd, "%s", cmd) == 1) begin
                if (cmd == "#") begin
                    void'($fgets(line, fd));
                    title = line.substr(1, line.len() - 2);
                end else if (cmd == "N") begin
                    code = $fscanf(fd, "%d", slots);
                end else if (cmd == "K") begin
                    code = $fscanf(fd, "%d", k_clocks);
                end else if (cmd == "W") begin
                    logic [15:0] a;
                    code = $fscanf(fd, "%h %h", a, d);
                    push(a, d);
                end else if (cmd == "F") begin
                    code = $fscanf(fd, "%d %d %d %d", mode, frames, run_frames, any_ovl);
                    push(16'h0105, 64'd1);                       // one frame
                    wait_idle();
                    frames_checked++;
                    read_one(16'h0300, d);
                    if (d[1:0] != 2'(mode)) fail($sformatf("frame %0d: mode %0d, model %0d", frames, d[1:0], mode));
                    if (d[2] != any_ovl[0]) fail($sformatf("frame %0d: any overload %0d, model %0d", frames, d[2], any_ovl));
                    read_one(16'h0301, d);
                    if (d[31:0] != 32'(frames)) fail($sformatf("frame count %0d, model %0d", d[31:0], frames));
                    read_one(16'h0302, d);
                    if (d[31:0] != 32'(run_frames)) fail($sformatf("frame %0d: run frames %0d, model %0d", frames, d[31:0], run_frames));
                    read_one(16'h0303, d);
                    if (int'(d[31:0]) > max_clocks) max_clocks = d[31:0];
                    if (k_clocks >= 0 && int'(d[31:0]) != k_clocks) fail($sformatf("frame %0d: %0d clocks, SerialImage %0d", frames, d[31:0], k_clocks));
                    sum_clocks += d[31:0];
                    read_block(16'h0000, slots);
                    for (int s = 0; s < slots; s++) begin
                        code = $fscanf(fd, "%h", expect32);
                        if (buffer[s][31:0] !== expect32)
                            fail($sformatf("frame %0d slot %0d: %h, model %h", frames, s, buffer[s][31:0], expect32));
                    end
                end else if (cmd == "P") begin
                    read_block(16'h0100, slots);
                    for (int s = 0; s < slots; s++) begin
                        code = $fscanf(fd, "%h", expect32);
                        if (buffer[s][31:0] !== expect32)
                            fail($sformatf("after frame %0d: peak of slot %0d %h, model %h", frames, s, buffer[s][31:0], expect32));
                    end
                end else if (cmd == "O") begin
                    read_block(16'h0200, 8);
                    for (int k = 0; k < 8; k++) begin
                        code = $fscanf(fd, "%h", expect32);
                        if (buffer[k][31:0] !== expect32)
                            fail($sformatf("after frame %0d: overload word %0d %h, model %h", frames, k, buffer[k][31:0], expect32));
                    end
                end else if (cmd == "S" || cmd == "G") begin
                    code = $fscanf(fd, "%d %h", unit, expect64);
                    read_one(cmd == "S" ? 16'h0310 + 16'(unit) : 16'h0320 + 16'(unit), d);
                    if (d !== expect64)
                        fail($sformatf("after frame %0d: %s%0d state %h, model %h", frames, cmd == "S" ? "I" : "G", unit, d, expect64));
                end else if (cmd == "C") begin
                    int cstate, ccount, ctrig, cto;
                    code = $fscanf(fd, "%d %d %d %d", cstate, ccount, ctrig, cto);
                    read_one(16'h0306, d);
                    if (d[17:16] != 2'(cstate) || d[12:0] != 13'(ccount) || (ccount > 0 && d[18] != cto[0]))
                        fail($sformatf("after frame %0d: capture state %0d count %0d timeout %0d, model %0d %0d %0d", frames, d[17:16], d[12:0], d[18], cstate, ccount, cto));
                    read_one(16'h0307, d);
                    if (ccount > 0 && d[31:0] != 32'(ctrig))
                        fail($sformatf("after frame %0d: capture trigger at run frame %0d, model %0d", frames, d[31:0], ctrig));
                    for (int c = 0; c < 4; c++) begin
                        if (ccount > 0) read_block(16'h8000 + 16'(c * 16'h1000), ccount);
                        for (int i = 0; i < ccount; i++) begin
                            code = $fscanf(fd, "%h", expect32);
                            if (buffer[i][31:0] !== expect32)
                                fail($sformatf("after frame %0d: capture channel %0d sample %0d %h, model %h", frames, c, i, buffer[i][31:0], expect32));
                        end
                    end
                    captures++;
                end else if (cmd == "END") begin
                    break;
                end
            end
            $fclose(fd);
            $display("%s %-45s frames %5d  clocks per frame max %4d mean %6.1f  captures %0d  mismatches %0d",
                     errors == 0 ? "PASS" : "FAIL", title, frames_checked, max_clocks,
                     frames_checked == 0 ? 0.0 : real'(sum_clocks) / frames_checked, captures, errors);
            total_errors += errors;
        end
        $fclose(lst);

        // the frame clock, on the machine the last file left: the longest frame so far, then timed frames
        begin
            logic [63:0] f0, f1, l0, l1;
            errors = 0;
            read_one(16'h0304, d);
            if (int'(d[31:0]) != max_clocks) fail($sformatf("longest frame %0d, the frames read %0d", d[31:0], max_clocks));
            read_one(16'h0301, f0);  read_one(16'h0305, l0);
            push(16'h0104, 64'(max_clocks + 40));                  // a period the frames fit into
            repeat (20 * (max_clocks + 40) + 10) @(posedge clk);
            #1 read_one(16'h0301, f1);  read_one(16'h0305, l1);
            if (f1 - f0 < 19 || f1 - f0 > 21 || l1 != l0)
                fail($sformatf("period %0d: %0d frames in 20 periods, %0d late", max_clocks + 40, f1 - f0, l1 - l0));
            push(16'h0104, 64'(max_clocks / 2));                    // too short: every period late
            repeat (20 * (max_clocks / 2)) @(posedge clk);
            #1 read_one(16'h0301, f0);  read_one(16'h0305, l0);
            if (f0 - f1 < 8 || f0 - f1 > 12 || l0 - l1 < 8)
                fail($sformatf("period %0d: %0d frames in 20 periods, %0d late", max_clocks / 2, f0 - f1, l0 - l1));
            push(16'h0104, 64'd0);                                  // back to step mode
            wait_idle();
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "Frame clock (timed frames, late count)", errors);
            total_errors += errors;
        end

`ifdef AXI
        // the outside world (4.10), on the machine the last file left, in step mode. The XADC stand-in
        // gives input n the result 0x1000 (n + 1) + 0x0123.
        begin
            logic [63:0] v, r;
            int sa, sb, ones, cs, cd, seen;
            errors = 0;
            sa = slots;  sb = slots + 1;                           // slots no element writes
            push(16'hF002, {32'd0, 16'h8000, 7'd0, 1'b1, 8'(sa)}); // A2 -> sa, zero code mid-range
            push(16'hF000, {32'd0, 16'hFFFF, 7'd0, 1'b1, 8'(sb)}); // A0 -> sb, zero code 0xFFFF: clamped
            repeat (2000) @(posedge clk);
            #1 wait_idle();
            read_one(16'(sa), v);
            if (v[31:0] != 32'((12579 - 32768) <<< 15)) fail($sformatf("A2 into slot %0d: %h", sa, v[31:0]));
            read_one(16'(sb), v);
            if (v[31:0] != 32'(-40960 <<< 15)) fail($sformatf("A0 clamped into slot %0d: %h", sb, v[31:0]));
            read_one(16'hF002, r);
            if (r[15:0] != 16'h3123 || r[31:16] == 0 || r[63:32] != 0) fail($sformatf("input register A2: %h", r));
            read_one(16'hF009, r);
            if (r != 0) fail($sformatf("no input 9: %h", r));

            // DAC: channels A and B on the two slots, one frame, the codes as 0.8 x value
            push(16'h010A, {32'd0, 16'd0, 8'(sb), 8'(sa)});
            push(16'h0105, 64'd1);
            wait_idle();
            repeat (10) @(posedge clk);
            #1;
            for (int c = 0; c < 2; c++) begin
                longint x, s, q, code;
                read_one(16'(c == 0 ? sa : sb), v);
                x = longint'(signed'(v[31:0]));
                s = (x - (x >>> 2)) + ((x >>> 4) - (x >>> 6)) + (x >>> 8);
                q = s >>> 15;
                code = q > 32767 ? 65535 : q < -32767 ? 1 : q + 32768;
                read_one(16'hF020 + 16'(c), r);
                if (r[31:0] != 32'(code)) fail($sformatf("DAC %0d: code %0d, expected %0d", c, r[31:0], code));
                if (c == 0) cs = int'(code);
            end
            // its sigma-delta: ones in 65536 updates at 25 MHz = the code
            ones = 0;
            repeat (65536) begin
                repeat (8) @(posedge clk);
                ones += dac[0];
            end
            #1;
            if (ones < cs - 1 || ones > cs + 1) fail($sformatf("DAC A: %0d ones in 65536, code %0d", ones, cs));

            // comparator pin: the first comparator a frame decides, then its pin after the next frame
            seen = 0;
            fork
                begin
                    push(16'h0105, 64'd1);
                    wait_idle();
                end
                forever begin
                    @(posedge clk);
                    if (dut.engine.cmp_v_o && !seen) begin seen = 1;  cs = dut.engine.cmp_slot_o; end
                end
            join_any
            disable fork;
            if (seen) begin
                push(16'hF011, {32'd0, 23'd0, 1'b1, 8'(cs)});        // pin IO5 follows it
                cd = -1;
                fork
                    begin
                        push(16'h0105, 64'd1);
                        wait_idle();
                    end
                    forever begin
                        @(posedge clk);
                        if (dut.engine.cmp_v_o && dut.engine.cmp_slot_o == 8'(cs)) cd = dut.engine.cmp_dec_o;
                    end
                join_any
                disable fork;
                repeat (5) @(posedge clk);
                #1 read_one(16'hF011, r);
                if (cd < 0 || cmp[1] !== 1'(cd) || r[16] !== 1'(cd) || r[8:0] != {1'b1, 8'(cs)})
                    fail($sformatf("comparator pin on slot %0d: pin %b, register %h, decision %0d", cs, cmp[1], r, cd));
                if (cmp[0] !== 1'b0 || cmp[2] !== 1'b0) fail("pins that are off must stay low");
            end
            push(16'hF000, 64'd0);  push(16'hF002, 64'd0);  push(16'hF011, 64'd0);
            $display("%s %-45s mismatches %0d%s", errors == 0 ? "PASS" : "FAIL", "Outside world (inputs, DAC, comparator pin)", errors,
                     seen ? "" : " (no comparator in the last patch)");
            total_errors += errors;
        end

        // the board support package (6.11): SW1 and BTN2 into two free slots, LD4 r and LD5 g showing slots
        begin
            logic [63:0] v, r;
            int sa, sb, sc, on0, on4;
            errors = 0;
            sa = slots;  sb = slots + 1;  sc = slots + 2;
            push(16'hF041, {32'd0, 22'd0, 1'b1, 1'b1, 8'(sa)});   // SW1 -> sa, off value -1
            push(16'hF044, {32'd0, 22'd0, 1'b0, 1'b1, 8'(sb)});   // BTN2 -> sb, off value 0
            repeat (200) @(posedge clk);
            #1 wait_idle();
            read_one(16'(sa), v);
            if (v[31:0] != 32'hC0000000) fail($sformatf("SW1 off: slot %0d %h, expected -1", sa, v[31:0]));
            read_one(16'(sb), v);
            if (v[31:0] != 32'h00000000) fail($sformatf("BTN2 released: slot %0d %h, expected 0", sb, v[31:0]));
            // a bounce shorter than the debounce time changes nothing
            repeat (5) begin
                btn[2] = 1'b1;  repeat (10) @(posedge clk);
                btn[2] = 1'b0;  repeat (10) @(posedge clk);
            end
            repeat (200) @(posedge clk);
            #1 read_one(16'(sb), v);
            if (v[31:0] != 32'h00000000) fail($sformatf("BTN2 bounce: slot %0d %h", sb, v[31:0]));
            sw[1] = 1'b1;  btn[2] = 1'b1;
            repeat (300) @(posedge clk);
            #1 wait_idle();
            read_one(16'(sa), v);
            if (v[31:0] != 32'h40000000) fail($sformatf("SW1 on: slot %0d %h, expected +1", sa, v[31:0]));
            read_one(16'(sb), v);
            if (v[31:0] != 32'h40000000) fail($sformatf("BTN2 pressed: slot %0d %h, expected +1", sb, v[31:0]));
            read_one(16'hF041, r);
            if (r[31:0] != {15'd0, 1'b1, 6'd0, 1'b1, 1'b1, 8'(sa)}) fail($sformatf("SW1 register: %h", r[31:0]));
            btn[2] = 1'b0;
            repeat (300) @(posedge clk);
            #1 wait_idle();
            read_one(16'(sb), v);
            if (v[31:0] != 32'h00000000) fail($sformatf("BTN2 released again: slot %0d %h", sb, v[31:0]));

            // LEDs: LD4 r on SW1's slot (+1: full, rewritten every 4096 clocks), LD5 g on sc written with 0.5
            push(16'hF050, {32'd0, 23'd0, 1'b1, 8'(sa)});
            push(16'hF054, {32'd0, 23'd0, 1'b1, 8'(sc)});
            push(16'(sc), 64'h20000000);
            repeat (6000) @(posedge clk);
            #1 read_one(16'hF050, r);
            if (r[31:16] != 16'hFFFF || r[8:0] != {1'b1, 8'(sa)}) fail($sformatf("LD4 r register: %h", r[31:0]));
            read_one(16'hF054, r);
            if (r[31:16] != 16'h8000) fail($sformatf("LD5 g register: %h, expected code 8000", r[31:0]));
            on0 = 0;  on4 = 0;
            repeat (65536) begin
                repeat (8) @(posedge clk);
                on0 += rgb[0];  on4 += rgb[4];
                if (rgb[1] || rgb[2] || rgb[3] || rgb[5]) begin fail("an LED that is off shines"); break; end
            end
            #1;
            if (on0 < 16382 || on0 > 16384) fail($sformatf("LD4 r: %0d ones in 65536, expected 16383 (a quarter)", on0));
            if (on4 < 8191 || on4 > 8193) fail($sformatf("LD5 g: %0d ones in 65536, expected 8192", on4));
            push(16'(sc), 64'hE0000000);                           // -0.5: dark
            repeat (50) @(posedge clk);
            #1 read_one(16'hF054, r);
            if (r[31:16] != 16'd0) fail($sformatf("LD5 g below 0: code %h", r[31:16]));
            sw[1] = 1'b0;
            push(16'hF041, 64'd0);  push(16'hF044, 64'd0);  push(16'hF050, 64'd0);  push(16'hF054, 64'd0);
            repeat (100) @(posedge clk);
            #1;
            if (rgb != 6'd0) fail($sformatf("LEDs off: %b", rgb));
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "Board support (switches, buttons, LEDs)", errors);
            total_errors += errors;
        end
        // the stream (4.11): channels on slots 0..3, OP, decimation 3, ten frames one by one; then the
        // FIFO holds the frames 1, 4, 7, 10, 16 bits of each channel (value >> 16)
        begin
            logic [63:0] v, r;
            logic [15:0] expect_s [0:3][0:3];
            int n;
            errors = 0;
            push(16'h010A, 64'h03020100);
            push(16'h0100, 64'd1);                                  // OP
            push(16'hF030, 64'd3);
            n = 0;
            for (int f = 0; f < 10; f++) begin
                push(16'h0105, 64'd1);
                wait_idle();
                repeat (10) @(posedge clk);
                #1;
                if (f % 3 == 0) begin
                    for (int c = 0; c < 4; c++) begin
                        read_one(16'(c), v);
                        expect_s[n][c] = v[31:16];
                    end
                    n++;
                end
            end
            read_one(16'hF030, r);
            if (r[12:0] != 13'(n) || r[31:16] != 0) fail($sformatf("stream status %h, expected %0d samples, none lost", r[31:0], n));
            for (int k = 0; k < n; k++) begin
                read_one(16'hF031, r);
                if (r != {expect_s[k][3], expect_s[k][2], expect_s[k][1], expect_s[k][0]})
                    fail($sformatf("stream sample %0d: %h, expected %h %h %h %h", k, r, expect_s[k][3], expect_s[k][2], expect_s[k][1], expect_s[k][0]));
            end
            read_one(16'hF030, r);
            if (r[12:0] != 0) fail($sformatf("stream not empty after %0d reads: %h", n, r[31:0]));
            push(16'hF030, 64'd0);                                  // off: no samples
            push(16'h0105, 64'd2);
            wait_idle();
            repeat (10) @(posedge clk);
            #1 read_one(16'hF030, r);
            if (r[31:0] != 0) fail($sformatf("stream off still takes samples: %h", r[31:0]));
            push(16'h0100, 64'd0);                                  // IC
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "Stream (FIFO of OP frames, decimation)", errors);
            total_errors += errors;
        end
        // FANAHCOM (design 3.4, 4): the audio output on a slot no element writes (+0.5 MU: three quarters of the bits,
        // -0.5: a quarter, +1.5: clipped), AUD_SD while it is on; the owner register
        begin
            logic [63:0] r;
            int ones;
            errors = 0;
            push(16'hF058, {32'd0, 23'd0, 1'b1, 8'(slots + 3)});
            foreach (au_val[i]) begin
                push(16'(slots + 3), {32'd0, au_val[i]});
                repeat (50) @(posedge clk);
                #1 read_one(16'hF058, r);
                if (r[31:0] != {au_code[i], 7'd0, 1'b1, 8'(slots + 3)}) fail($sformatf("audio register %h, expected code %h", r[31:0], au_code[i]));
                ones = 0;
                repeat (65536) begin
                    repeat (8) @(posedge clk);
                    ones += aud[0];
                    if (!aud[1]) begin fail("AUD_SD off while the audio output is on"); break; end
                end
                #1;
                if (ones < au_ones[i] - 1 || ones > au_ones[i] + 1) fail($sformatf("audio %h: %0d ones in 65536, expected %0d", au_val[i], ones, au_ones[i]));
            end
            push(16'hF058, 64'd0);
            repeat (50) @(posedge clk);
            #1;
            if (aud != 2'b00) fail($sformatf("audio off: %b", aud));
            push(16'hF060, 64'h1ABC);
            #1 read_one(16'hF060, r);
            if (r[31:0] != 32'h1ABC || owners != 13'h1ABC) fail($sformatf("owner register %h, port %h", r[31:0], owners));
            push(16'hF060, 64'hFFFFFFFF);
            #1 read_one(16'hF060, r);
            if (r[31:0] != 32'hFFFF || pm_sel != 16'h0000) fail($sformatf("owner register %h, expected FFFF; Pmod channels %h", r[31:0], pm_sel));
            push(16'hF060, 64'd0);
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "FANAHCOM: audio output, owner register", errors);
            total_errors += errors;
        end
        // FANAHCOM, Pmod I2S2 (design/pmod-i2s2.md, T2): line out looped back to line in in logic. The FIFOs
        // through 0xF06E and 0xF06D; a slot played on line out L, line in L written into another slot; R from
        // the FIFO beside L from the patch; bit 13 of the owners stops the codec; the rate
        begin
            logic [63:0] r;
            logic [63:0] got [0:15];
            int n, hit, w;
            errors = 0;
            w = 0;
            push(16'hF060, 64'h4000);                               // JA: the Pmod I2S2 (wrapper 3.5)
            #1 if (pm_sel != 16'hF0FF || pm_t != 16'h0080) fail($sformatf("I2S2 on JA: channels %h, inputs %h", pm_sel, pm_t));
            do begin repeat (1000) @(posedge clk); #1 read_one(16'hF068, r); w++; end while (!r[8] && w < 200);
            if (!r[8] || r[0]) fail($sformatf("codec not running at rate 0: %h", r[31:0]));
            push(16'hF068, 64'h2);                                  // empty the FIFOs
            for (int k = 0; k < 8; k++)
                push(16'hF06E, {24'(32'h10000 * k + 32'h0A5A5), 8'h00, 24'(32'h800001 + 32'h11111 * k), 8'h00});
            #1 read_one(16'hF068, r);
            if (r[22:16] > 8 || r[22:16] < 7) fail($sformatf("output FIFO level %h", r[31:0]));
            repeat (12 * 4096) @(posedge clk);                      // 12 sample periods
            #1 read_one(16'hF068, r);
            if (r[22:16] != 0 || !r[25]) fail($sformatf("output FIFO not played out or no missing flag: %h", r[31:0]));
            n = r[15:9];
            hit = -1;
            for (int k = 0; k < n; k++) begin
                read_one(16'hF06D, r);
                if (r[0] != 1'b1) fail($sformatf("input pair %0d without its bit 0: %h", k, r));
                if (hit < 0 && r[31:8] == 24'h800001) hit = 0;
                if (hit >= 0 && hit < 8) begin
                    if (r[31:8] != 24'(32'h800001 + 32'h11111 * hit) || r[63:40] != 24'(32'h10000 * hit + 32'h0A5A5))
                        fail($sformatf("looped pair %0d: %h", hit, r));
                    hit++;
                end
            end
            if (hit != 8) fail($sformatf("looped pairs found: %0d of 8", hit < 0 ? 0 : hit));
            read_one(16'hF06D, r);
            if (r != 0) fail($sformatf("empty input FIFO reads %h", r));
            // the patch: slot +3 on line out L, line in L into slot +4; R from the FIFO
            push(16'hF06B, {32'd0, 23'd0, 1'b1, 8'(slots + 3)});
            push(16'hF069, {32'd0, 23'd0, 1'b1, 8'(slots + 4)});
            push(16'(slots + 3), {32'd0, 32'h10000000});            // +0.25 MU
            repeat (2 * 4096) @(posedge clk);                       // the box filter: a whole period of it
            push(16'hF068, 64'h2);
            for (int k = 0; k < 4; k++) push(16'hF06E, {24'h0BCDEF, 8'h00, 24'h777777, 8'h00});
            repeat (8 * 4096) @(posedge clk);
            #1 read_one(16'(slots + 4), r);
            if (r[31:0] != 32'h10000000) fail($sformatf("line in L's slot %h, expected 10000000", r[31:0]));
            read_one(16'hF069, r);
            if (r[31:0] != {16'h2000, 7'd0, 1'b1, 8'(slots + 4)}) fail($sformatf("line in L register %h", r[31:0]));
            read_one(16'hF06B, r);
            if (r[31:0] != {16'h2000, 7'd0, 1'b1, 8'(slots + 3)}) fail($sformatf("line out L register %h", r[31:0]));
            hit = 0;
            n = 0;
            read_one(16'hF068, r);
            n = r[15:9];
            for (int k = 0; k < n; k++) begin
                read_one(16'hF06D, r);
                if (r[63:40] == 24'h0BCDEF) begin
                    hit++;
                    if (r[31:8] != 24'h200000) fail($sformatf("L beside the FIFO's R: %h", r));
                end
            end
            if (hit != 4) fail($sformatf("R from the FIFO beside L from the patch: %0d of 4", hit));
            push(16'hF069, 64'd0);
            push(16'hF06B, 64'd0);
            // bit 13: JA to the pattern generator, the codec stops; back: it runs again
            push(16'hF060, 64'h2000);
            repeat (100) @(posedge clk);
            #1 read_one(16'hF068, r);
            if (r[8] || i2s_o != 0 || pm_sel[7:0] != 0) fail($sformatf("codec with JA given away: %h, pins %b", r[31:0], i2s_o));
            push(16'hF060, 64'h4000);
            push(16'hF068, 64'h1);                                  // rate 1
            w = 0;
            do begin repeat (1000) @(posedge clk); #1 read_one(16'hF068, r); w++; end while (!r[8] && w < 200);
            if (!r[8] || !r[0]) fail($sformatf("codec not running at rate 1: %h", r[31:0]));
            push(16'hF068, 64'h3);                                  // empty the FIFOs, keep rate 1
            push(16'hF06E, {24'h123456, 8'h00, 24'h654321, 8'h00});
            repeat (6 * 2048) @(posedge clk);
            hit = 0;
            #1 read_one(16'hF068, r);                               // off the edge, as every AXI read
            n = r[15:9];
            for (int k = 0; k < n; k++) begin
                read_one(16'hF06D, r);
                if (r[31:8] == 24'h654321 && r[63:40] == 24'h123456) hit++;
                else if (r[63:1] != 0) $display("  rate 1: pair %0d of %0d: %h", k, n, r);
            end
            if (hit != 1) fail($sformatf("rate 1: looped pair found %0d times in %0d pairs", hit, n));
            push(16'hF068, 64'h2);                                  // back to rate 0
            push(16'hF060, 64'd0);                                  // JA: the PmodAD1 again
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "FANAHCOM: Pmod I2S2 (T2)", errors);
            total_errors += errors;
        end
        // FANAHCOM, PmodAD1 + PmodDA2 (design/pmod-ad1-da2.md, T2): DA2 looped to AD1 in logic. The Forth side's
        // codes; the patch's DA0 (bipolar) and DA1 (unipolar) played and read back into slots through AD0, AD1;
        // the FIFO; a map off; JA and JB given to the pattern generator
        begin
            logic [63:0] r, r2;
            errors = 0;
            #1 if (pm_sel != 16'hF0F0 || pm_t != 16'h0060) fail($sformatf("AD1/DA2 after reset: channels %h, inputs %h", pm_sel, pm_t));
            push(16'hF07B, 64'h555);
            push(16'hF07C, 64'hAAA);
            repeat (800) @(posedge clk);
            #1 read_one(16'hF071, r);
            read_one(16'hF072, r2);
            if (r[27:16] != 12'h555 || r2[27:16] != 12'hAAA) fail($sformatf("Forth codes looped: AD0 %h, AD1 %h", r[31:0], r2[31:0]));
            push(16'hF079, {32'd0, 22'd0, 2'b01, 8'(slots + 3)});   // DA0: slot +3, bipolar
            push(16'hF071, {32'd0, 22'd0, 2'b01, 8'(slots + 4)});   // AD0: slot +4, bipolar
            push(16'hF07A, {32'd0, 22'd0, 2'b11, 8'(slots + 5)});   // DA1: slot +5, unipolar
            push(16'hF072, {32'd0, 22'd0, 2'b11, 8'(slots + 6)});   // AD1: slot +6, unipolar
            push(16'(slots + 3), {32'd0, 32'h20000000});            // +0.5 MU
            push(16'(slots + 5), {32'd0, 32'h10000000});            // +0.25 MU
            repeat (800) @(posedge clk);
            #1 read_one(16'(slots + 4), r);
            read_one(16'(slots + 6), r2);
            if (r[31:0] != 32'h20000000 || r2[31:0] != 32'h10000000) fail($sformatf("patch looped: AD0 %h, AD1 %h", r[31:0], r2[31:0]));
            read_one(16'hF079, r);
            if (r[31:0] != {4'd0, 12'd3072, 6'd0, 2'b01, 8'(slots + 3)}) fail($sformatf("DA0 register %h", r[31:0]));
            push(16'(slots + 3), {32'd0, 32'hE0000000});            // -0.5 MU
            repeat (800) @(posedge clk);
            #1 read_one(16'(slots + 4), r);
            if (r[31:0] != 32'hE0000000) fail($sformatf("patch looped, -0.5 MU: AD0 %h", r[31:0]));
            // the FIFO through the ARM's reads: every sample, emptied
            push(16'hF070, {32'd0, 16'd1, 3'd0, 1'b1, 3'd0, 5'd10, 4'd0});
            repeat (4000) @(posedge clk);
            #1 read_one(16'hF070, r);
            if (r[18:10] < 15 || r[18:10] > 21 || r[24] || !r[9]) fail($sformatf("A/D FIFO after 20 us: %h", r[31:0]));
            for (int k = 0; k < 4; k++) begin
                read_one(16'hF073, r);
                if (r[31:0] != {1'b1, 3'd0, 12'd1024, 4'd0, 12'd1024}) fail($sformatf("A/D FIFO pair %0d: %h", k, r[31:0]));
            end
            push(16'hF070, {32'd0, 16'd0, 3'd0, 1'b1, 3'd0, 5'd10, 4'd0});
            read_one(16'hF074, r);
            read_one(16'hF075, r2);
            if (r[31:0] < 40 || r2[31:0] != 0) fail($sformatf("A/D samples %0d, errors %h", r[31:0], r2[31:0]));
            // DA0's map off: the Forth code again
            push(16'hF079, 64'd0);
            repeat (800) @(posedge clk);
            #1 read_one(16'hF071, r);
            if (r[27:16] != 12'h555) fail($sformatf("DA0 map off: AD0 %h", r[31:0]));
            push(16'hF071, 64'd0);  push(16'hF072, 64'd0);  push(16'hF07A, 64'd0);
            // JA, JB to the pattern generator
            push(16'hF060, 64'hA000);
            repeat (10) @(posedge clk);
            #1 read_one(16'hF070, r);
            read_one(16'hF078, r2);
            if (pm_sel != 16'h0000 || r[9] || r2[9]) fail($sformatf("JA, JB given away: channels %h, A/D %h, D/A %h", pm_sel, r[31:0], r2[31:0]));
            push(16'hF060, 64'd0);
            repeat (10) @(posedge clk);
            #1 read_one(16'hF078, r2);
            if (pm_sel != 16'hF0F0 || !r2[9]) fail($sformatf("JA, JB back: channels %h, D/A %h", pm_sel, r2[31:0]));
            $display("%s %-45s mismatches %0d", errors == 0 ? "PASS" : "FAIL", "FANAHCOM: PmodAD1 + PmodDA2 (T2)", errors);
            total_errors += errors;
        end
`endif
        $display("%s: %0d files, %0d mismatches", total_errors == 0 ? "ALL PASS" : "FAILED", n_files, total_errors);
        $finish;
    end
endmodule
