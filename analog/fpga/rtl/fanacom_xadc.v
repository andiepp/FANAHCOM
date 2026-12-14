// FANACOM - the XADC as the analog inputs A0..A8 (design 4.10), in FANAHCOM shared with the Forth
// cores (FANAHCOM design, section 4).
//
// Continuous sequence over the nine auxiliary channels the Arty Z7 brings out: A0..A5 single-ended
// (VAUX 1, 9, 6, 15, 5, 13; 0..3.3 V at the pin through the board's divider) and the pairs A6/A7,
// A8/A9, A10/A11 (VAUX 12, 0, 8; 0..1 V between the pins). Unipolar, no averaging, extended settling,
// ADCCLK = clk / 8 = 25 MHz. At every end of conversion the result is read over the DRP and handed
// out with the number of the input (0..8) it belongs to.
//
// FANAHCOM: the sequence also measures the temperature and the six supplies (averaged over 16, as the
// Forth design did), so the inputs come at about 50 kS/s each instead of 87. Between two results the
// DRP reads the 32 status registers in turn, as the Forth design's scanner did; a copy of them goes to
// the Forth side over a handshake (forth/rtl/xadc_rx.v): xb_a and xb_d are set, then xb_req toggles,
// and both hold until xb_ack has followed.
// fpga/sim/fanacom_xadc_sim.v stands in for it in FANACOM's testbench.
`timescale 1ns / 1ps

module fanacom_xadc #(
    parameter SIM_FILE = "design.txt"   // the XADC simulation model's input voltages
) (
    input  wire        clk,             // 200 MHz (DCLK)
    input  wire [8:0]  an_p,            // A0..A5, A6/A7, A8/A9, A10/A11
    input  wire [8:0]  an_n,
    output reg         s_valid = 1'b0,  // one clock: a new sample of input s_input
    output reg  [3:0]  s_input = 4'd0,
    output reg  [15:0] s_raw = 16'd0,   // the 12-bit result in [15:4]
    output reg         xb_req = 1'b0,   // FANAHCOM: status register xb_a = xb_d for the Forth side
    output reg  [4:0]  xb_a = 5'd0,
    output reg  [15:0] xb_d = 16'd0,
    input  wire        xb_ack
);
    wire [15:0] vauxp, vauxn;
    assign vauxp = {an_p[3], 1'b0, an_p[5], an_p[6], 2'b00, an_p[1], an_p[8], 1'b0, an_p[2], an_p[4], 3'b000, an_p[0], an_p[7]};
    assign vauxn = {an_n[3], 1'b0, an_n[5], an_n[6], 2'b00, an_n[1], an_n[8], 1'b0, an_n[2], an_n[4], 3'b000, an_n[0], an_n[7]};

    wire        eoc, drdy;
    wire [4:0]  channel;
    wire [15:0] dout;
    reg         den = 1'b0;
    reg  [6:0]  daddr = 7'd0;

    XADC #(
        .INIT_40(16'h1000),             // averaging 16 (only where INIT_4A/4B say so)
        .INIT_41(16'h21AF),             // continuous sequence, calibration applied, alarms off
        .INIT_42(16'h0800),             // ADCCLK = DCLK / 8, both ADCs on
        .INIT_48(16'h47E1),             // the sequence: calibration, temperature, VCCINT, VCCAUX, VCCBRAM,
                                        // VCCPINT, VCCPAUX, VCCO_DDR ...
        .INIT_49(16'hB363),             // ... and VAUX 0, 1, 5, 6, 8, 9, 12, 13, 15
        .INIT_4A(16'h47E0), .INIT_4B(16'h0000),     // the temperature and the supplies averaged
        .INIT_4C(16'h0000), .INIT_4D(16'h0000),     // unipolar
        .INIT_4E(16'h0000), .INIT_4F(16'hB363),     // extended settling on the inputs
        .SIM_DEVICE("7SERIES"),
        .SIM_MONITOR_FILE(SIM_FILE)
    ) xadc (
        .DCLK(clk), .RESET(1'b0),
        .DADDR(daddr), .DEN(den), .DI(16'h0000), .DWE(1'b0), .DO(dout), .DRDY(drdy),
        .EOC(eoc), .CHANNEL(channel), .EOS(), .BUSY(), .JTAGBUSY(), .JTAGLOCKED(), .JTAGMODIFIED(),
        .ALM(), .OT(), .MUXADDR(),
        .VAUXP(vauxp), .VAUXN(vauxn), .VP(1'b0), .VN(1'b0),
        .CONVST(1'b0), .CONVSTCLK(1'b0));

    // ---- the DRP: a result first, otherwise the next status register --------------------------------
    reg  [15:0] regs [0:31];
    reg         busy = 1'b0;          // a DRP read is under way
    reg         cur_eoc = 1'b0;       // ... for a result (else for the scan)
    reg  [4:0]  cur_ch = 5'd0;
    reg         pend = 1'b0;          // a result waits while the scan reads
    reg  [4:0]  pend_ch = 5'd0;
    reg  [4:0]  scan = 5'd0;
    reg  [12:0] start = 13'd0;        // the scan waits 4096 clocks: a DEN during the XADC's own
                                      // reset is never answered
    integer i;
    initial for (i = 0; i < 32; i = i + 1) regs[i] = 16'd0;

    always @(posedge clk) begin
        den <= 1'b0;
        s_valid <= 1'b0;
        if (!start[12])
            start <= start + 13'd1;
        if (eoc) begin
            pend    <= 1'b1;
            pend_ch <= channel;
        end
        if (!busy && (eoc || pend)) begin
            daddr   <= {2'b00, eoc ? channel : pend_ch};
            cur_ch  <= eoc ? channel : pend_ch;
            cur_eoc <= 1'b1;
            den     <= 1'b1;
            busy    <= 1'b1;
            pend    <= 1'b0;
        end else if (!busy && start[12]) begin
            daddr   <= {2'b00, scan};
            cur_ch  <= scan;
            cur_eoc <= 1'b0;
            den     <= 1'b1;
            busy    <= 1'b1;
        end
        if (drdy) begin
            busy <= 1'b0;
            regs[cur_ch] <= dout;
            if (!cur_eoc)
                scan <= scan + 5'd1;
            else begin
                s_raw   <= dout;
                s_valid <= 1'b1;
                case (cur_ch)
                    5'd17: s_input <= 4'd0;     // VAUX1  A0
                    5'd25: s_input <= 4'd1;     // VAUX9  A1
                    5'd22: s_input <= 4'd2;     // VAUX6  A2
                    5'd31: s_input <= 4'd3;     // VAUX15 A3
                    5'd21: s_input <= 4'd4;     // VAUX5  A4
                    5'd29: s_input <= 4'd5;     // VAUX13 A5
                    5'd28: s_input <= 4'd6;     // VAUX12 A6/A7
                    5'd16: s_input <= 4'd7;     // VAUX0  A8/A9
                    5'd24: s_input <= 4'd8;     // VAUX8  A10/A11
                    default: s_valid <= 1'b0;   // the calibration, temperature and supplies
                endcase
            end
        end
    end

    // ---- the copy for the Forth side: one register per handshake, in turn -----------------------
    (* ASYNC_REG = "TRUE" *) reg [1:0] ack_s = 2'b00;
    reg [4:0] xb_k = 5'd0;
    reg       xb_load = 1'b0;         // xb_a/xb_d were set last clock: toggle now
    always @(posedge clk) begin
        ack_s <= {ack_s[0], xb_ack};
        if (xb_load) begin
            xb_req  <= ~xb_req;
            xb_load <= 1'b0;
        end else if (ack_s[1] == xb_req) begin
            xb_a    <= xb_k;
            xb_d    <= regs[xb_k];
            xb_k    <= xb_k + 5'd1;
            xb_load <= 1'b1;
        end
    end
endmodule
