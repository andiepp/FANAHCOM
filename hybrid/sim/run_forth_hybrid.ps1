# Runs the Forth cores' RTL testbench (forth/sim/tb_forth.v) with the Forth system as FANAHCOM
# builds it (HYBRID = 1): the analog machine drives IO0..IO3 (levels 1, 0, 1, 0) and runs the one
# XADC (analog/fpga/rtl/fanacom_xadc.v, with forth/sim/xadc_stim.txt), whose registers reach the
# Forth side over the handshake (forth/rtl/xadc_rx.v). The testbench is made from tb_forth.v here,
# so it stays the same as the Forth project's.
# Usage (from the FANAHCOM folder): .\hybrid\sim\run_forth_hybrid.ps1 [-InputFile forth\sim\shield.txt]
param(
    [string]$InputFile = 'forth\sim\shield.txt',
    [string]$Vivado
)
$ErrorActionPreference = 'Stop'
if (-not $Vivado) {
    $Vivado = @($env:XILINX_VIVADO) + (Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Xilinx\Vivado\2023.2' }) |
        Where-Object { $_ -and (Test-Path (Join-Path $_ 'bin\xvlog.bat')) } | ForEach-Object { Join-Path $_ 'bin' } | Select-Object -First 1
    if (-not $Vivado) { throw 'Vivado 2023.2 not found: pass -Vivado <Vivado folder>\bin' }
}
$root  = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$forth = Join-Path $root 'forth'
$out   = Join-Path $root 'hybrid\build\sim'
$img   = Join-Path $root 'hybrid\build\forth'
New-Item -ItemType Directory -Force $out, (Split-Path $img) | Out-Null

python (Join-Path $forth 'tools\hf32.py') build (Join-Path $forth 'forth\kernel.fs') -o $img
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Copy-Item "$img.hex" (Join-Path $out 'forth.hex')
Copy-Item (Join-Path $root $InputFile) (Join-Path $out 'input.txt')
Remove-Item (Join-Path $out 'input1.txt'), (Join-Path $out 'core1.txt') -ErrorAction SilentlyContinue
Copy-Item (Join-Path $forth 'sim\xadc_stim.txt') (Join-Path $out 'xadc_stim.txt')
$latest = (Select-String -Path "$($img)_image.h" -Pattern 'FORTH_LATEST_ADDR 0x(\w+)').Matches[0].Groups[1].Value
Set-Content -Encoding ascii (Join-Path $out 'latest.hex') $latest

# the testbench: tb_forth.v with the hybrid ports and the analog machine's XADC
$tb = [IO.File]::ReadAllText((Join-Path $forth 'sim\tb_forth.v')).Replace("`r`n", "`n")
$edits = @(
    @('forth_system #(.CLK_HZ(100_000)) dut (', 'forth_system #(.CLK_HZ(100_000), .HYBRID(1)) dut ('),
    @('.pg_clk(pg_clk), .pmod(pmod)', ".pg_clk(pg_clk), .pmod(pmod),`n        .ana_own(8'h0F), .ana_out(8'h05), .xb_req(xb_req), .xb_a(xb_a), .xb_d(xb_d), .xb_ack(xb_ack),`n        .lk_req(lk_req), .lk_addr(lk_addr), .lk_wdata(lk_wdata), .lk_we(lk_we), .lk_ack(lk_ack), .lk_rdata(lk_rdata),`n        .pm_sel(pm_sel_w), .pm_o(pm_o_w), .pm_t(pm_t_w), .pm_i(pm_i_w)"),
    @('    // ms timer every 100 clocks', "    wire xb_req, xb_ack;               // FANAHCOM: the analog machine's XADC registers and the link`n    wire [4:0] xb_a;`n    wire [15:0] xb_d;`n    wire lk_req, lk_we, lk_ack;`n    wire [15:0] lk_addr;`n    wire [63:0] lk_wdata, lk_rdata;`n    wire [15:0] pm_sel_w, pm_o_w, pm_t_w, pm_i_w;   // FANAHCOM: the analog side's Pmod channels`n    reg lo_sd = 1'b0;                  // the Pmod I2S2: line out looped to line in; the A/D puts out its bit at SCLK's rising edge`n    always @(posedge pmod[2]) lo_sd <= pmod[3];`n    assign pmod[7] = pm_sel_w[7] && pm_t_w[7] ? lo_sd : 1'bz;`n    // the PmodAD1 and PmodDA2 (design/pmod-ad1-da2.md, T3): DA2 channel A looped to AD1 input 0, B to 1`n    reg [15:0] da_sa = 0, da_sb = 0, da_a = 0, da_b = 0, ad_w0 = 0, ad_w1 = 0;`n    integer da_n = 0, ad_n = 0;`n    reg ad_d0 = 1'b0, ad_d1 = 1'b0;`n    always @(negedge pmod[12]) da_n = 0;`n    always @(negedge pmod[15]) if (!pmod[12]) begin`n        da_sa = {da_sa[14:0], pmod[13]};  da_sb = {da_sb[14:0], pmod[14]};  da_n = da_n + 1;`n        if (da_n == 16) begin da_a = da_sa; da_b = da_sb; end`n    end`n    always @(negedge pmod[4]) begin`n        ad_w0 = {4'd0, da_a[11:0]};  ad_w1 = {4'd0, da_b[11:0]};  ad_n = 0;`n        #30 begin ad_d0 = ad_w0[15]; ad_d1 = ad_w1[15]; end`n    end`n    always @(negedge pmod[7]) if (!pmod[4] && pm_sel_w[5] && pm_t_w[5]) begin`n        ad_n = ad_n + 1;`n        #30 if (ad_n < 16) begin ad_d0 = ad_w0[15 - ad_n]; ad_d1 = ad_w1[15 - ad_n]; end`n    end`n    assign pmod[5] = pm_sel_w[5] && pm_t_w[5] ? ad_d0 : 1'bz;`n    assign pmod[6] = pm_sel_w[6] && pm_t_w[6] ? ad_d1 : 1'bz;`n`n    // ms timer every 100 clocks"),
    @('    // TB drives on the falling edge', "    // FANAHCOM: the analog machine at the engine clock, its AXI side idle: only the link drives it`n    fanacom_top #(.CLK_HZ(200_000_000), .I2S_SETTLE(2)) ana (`n        .s_axi_aclk(pg_clk), .s_axi_aresetn(aresetn),`n        .s_axi_awaddr(20'd0), .s_axi_awprot(3'd0), .s_axi_awvalid(1'b0), .s_axi_awready(),`n        .s_axi_wdata(32'd0), .s_axi_wstrb(4'hF), .s_axi_wvalid(1'b0), .s_axi_wready(),`n        .s_axi_bresp(), .s_axi_bvalid(), .s_axi_bready(1'b1),`n        .s_axi_araddr(20'd0), .s_axi_arprot(3'd0), .s_axi_arvalid(1'b0), .s_axi_arready(),`n        .s_axi_rdata(), .s_axi_rresp(), .s_axi_rvalid(), .s_axi_rready(1'b1),`n        .led(), .an_p(9'd0), .an_n(9'd0), .dac(), .cmp(), .sw(2'b00), .btn(4'b0000), .rgb(),`n        .aud(), .owners(), .pm_sel(pm_sel_w), .pm_o(pm_o_w), .pm_t(pm_t_w), .pm_i(pm_i_w),`n        .xb_req(xb_req), .xb_a(xb_a), .xb_d(xb_d), .xb_ack(xb_ack),`n        .lk_req(lk_req), .lk_addr(lk_addr), .lk_wdata(lk_wdata), .lk_we(lk_we), .lk_ack(lk_ack), .lk_rdata(lk_rdata));`n    defparam ana.adc.SIM_FILE = `"xadc_stim.txt`";`n`n    // TB drives on the falling edge")
)
foreach ($e in $edits) {
    if (([regex]::Matches($tb, [regex]::Escape($e[0]))).Count -ne 1) { throw "tb_forth.v changed: '$($e[0])' not found once" }
    $tb = $tb.Replace($e[0], $e[1])
}
$tbFile = Join-Path $out 'tb_forth_hybrid.v'
[IO.File]::WriteAllText($tbFile, $tb)

$ana = Join-Path $root 'analog\fpga\rtl'
$rtl = @(Get-ChildItem (Join-Path $forth 'rtl') -Filter *.v | ForEach-Object FullName) +
       (Join-Path $ana 'fanacom_xadc.v') + (Join-Path $ana 'fanacom_top.v') + (Join-Path $ana 'fanahcom_i2s2.v') + (Join-Path $ana 'fanahcom_pmodad.v')
$glbl = Join-Path (Split-Path $Vivado -Parent) 'data\verilog\src\glbl.v'

Push-Location $out
try {
    Remove-Item -Recurse -Force xsim.dir -ErrorAction SilentlyContinue
    & "$Vivado\xvlog.bat" -nolog -sv -i $ana (Join-Path $ana 'ac_engine.sv') | Select-String 'ERROR'
    & "$Vivado\xvlog.bat" -nolog $rtl $tbFile $glbl | Select-String 'ERROR|WARNING'
    & "$Vivado\xelab.bat" -nolog -debug off -timescale 1ns/1ps -L unisims_ver tb glbl -s tb_snap | Select-String 'ERROR'
    & "$Vivado\xsim.bat" tb_snap -nolog -R |
        Where-Object { $_ -notmatch '^(INFO|\*\*\*\*|Vivado Simulator|Time resolution|  \*\*|source |# |ECHO|WARNING: file input1\.txt)' }
}
finally {
    Pop-Location
}
