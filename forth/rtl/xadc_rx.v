// FANAHCOM: the Forth side's copy of the XADC's status registers 0x00..0x1F when the
// analog machine runs the one XADC (analog/fpga/rtl/fanacom_xadc.v). That module scans
// the registers at 200 MHz and hands them over one at a time: it sets xb_a and xb_d, then
// toggles xb_req, and keeps both until xb_ack has followed. Here xb_req is synchronised,
// the register written and xb_ack toggled back. Same read ports as rtl/xadc_scan.v.

`default_nettype none

module xadc_rx (
    input  wire        clk,
    input  wire        xb_req,       // toggles: xb_a and xb_d hold a new register
    input  wire [4:0]  xb_a,
    input  wire [15:0] xb_d,
    output reg         xb_ack = 1'b0,
    input  wire [4:0]  raddr,
    output wire [15:0] rdata,
    input  wire [4:0]  raddr2,       // second read port, for the ARM
    output wire [15:0] rdata2
);

    reg [15:0] regs [0:31];
    (* ASYNC_REG = "TRUE" *) reg [1:0] req_s = 2'b00;

    integer i;
    initial for (i = 0; i < 32; i = i + 1) regs[i] = 16'd0;

    always @(posedge clk) begin
        req_s <= {req_s[0], xb_req};
        if (req_s[1] != xb_ack) begin
            regs[xb_a] <= xb_d;          // stable since before xb_req toggled
            xb_ack     <= req_s[1];
        end
    end

    assign rdata  = regs[raddr];
    assign rdata2 = regs[raddr2];

endmodule

`default_nettype wire
