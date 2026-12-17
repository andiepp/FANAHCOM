# FANAHCOM on the Arty Z7-20 (design, sections 3 and 4): the Zynq PS (board preset), the analog
# machine (analog/fpga/rtl/fanacom_top.v) and the two Forth cores (forth/rtl/forth_system.v with
# HYBRID = 1) on M_AXI_GP0, and the glue that shares the board parts (hybrid/rtl/fanahcom_glue.v).
#
#   FCLK0 100 MHz  the AXI side of the PS
#   FCLK1 200 MHz  the engine, the Forth pattern generator and DDS
#   FCLK2  50 MHz  the Forth cores
#
#   0x43C00000 (1 MB)  the analog machine, as in FANACOM
#   0x43D00000 (4 KB)  the Forth cores
#
#   vivado -mode batch -nojournal -nolog -source hybrid/build_hw.tcl [-tclargs pynq-z2]
# Output: hybrid/build/hw/fanahcom.bit and fanahcom.xsa; for the TUL PYNQ-Z2 (design/pynq-z2.md)
# hybrid/build/pynq-z2/hw/ instead.

set board      [expr {$argc > 0 ? [lindex $argv 0] : "arty-z7-20"}]
set part       xc7z020clg400-1
set axi_mhz    100
set engine_mhz 200
set forth_mhz  50
set ana_base   0x43C00000
set forth_base 0x43D00000
set here       [file dirname [file normalize [info script]]]
set root       [file dirname $here]
set ana_rtl    [file join $root analog fpga rtl]
set forth_rtl  [file join $root forth rtl]
switch -- $board {
    arty-z7-20 {
        set board_part digilentinc.com:arty-z7-20:part0:1.1
        set board_id   0
        set pins       pins.xdc
        set out_dir    [file join $here build hw]
    }
    pynq-z2 {
        set board_part tul.com.tw:pynq-z2:part0:1.0
        set board_id   1
        set pins       pins-pynq-z2.xdc
        set out_dir    [file join $here build pynq-z2 hw]
    }
    default { error "unknown board $board: arty-z7-20 or pynq-z2" }
}
puts "BUILD: FANAHCOM for the $board"

file mkdir $out_dir
create_project fanahcom [file join $out_dir proj] -part $part -force
set_property board_part $board_part [current_project]
add_files -norecurse [list [file join $ana_rtl fanacom_top.v] [file join $ana_rtl fanacom_xadc.v] \
    [file join $ana_rtl fanahcom_i2s2.v] \
    [file join $ana_rtl fanahcom_pmodad.v] \
    [file join $ana_rtl ac_engine.sv] [file join $ana_rtl ac_sine_table.svh]]
set_property file_type {Verilog Header} [get_files ac_sine_table.svh]
add_files -norecurse [glob [file join $forth_rtl *.v]]
add_files -norecurse [file join $here rtl fanahcom_glue.v]
set_property include_dirs $ana_rtl [current_fileset]
add_files -fileset constrs_1 -norecurse [file join $here $pins]
update_compile_order -fileset sources_1

create_bd_design system

create_bd_cell -type ip -vlnv xilinx.com:ip:processing_system7 ps7
apply_bd_automation -rule xilinx.com:bd_rule:processing_system7 \
    -config {make_external "FIXED_IO, DDR" apply_board_preset "1" Master "Disable" Slave "Disable"} \
    [get_bd_cells ps7]
set_property -dict [list \
    CONFIG.PCW_FPGA0_PERIPHERAL_FREQMHZ $axi_mhz \
    CONFIG.PCW_EN_CLK1_PORT 1 \
    CONFIG.PCW_FPGA1_PERIPHERAL_FREQMHZ $engine_mhz \
    CONFIG.PCW_EN_CLK2_PORT 1 \
    CONFIG.PCW_FPGA2_PERIPHERAL_FREQMHZ $forth_mhz \
    CONFIG.PCW_USE_M_AXI_GP0 1] [get_bd_cells ps7]

create_bd_cell -type module -reference fanacom_top fanacom
set_property CONFIG.CLK_HZ [expr {$engine_mhz * 1000000}] [get_bd_cells fanacom]
create_bd_cell -type module -reference forth_system forth
set_property -dict [list CONFIG.CLK_HZ [expr {$forth_mhz * 1000000}] CONFIG.HYBRID 1 CONFIG.BOARD $board_id] \
    [get_bd_cells forth]
create_bd_cell -type module -reference fanahcom_glue glue

create_bd_cell -type ip -vlnv xilinx.com:ip:axi_interconnect axi_ic
set_property CONFIG.NUM_MI 2 [get_bd_cells axi_ic]
create_bd_cell -type ip -vlnv xilinx.com:ip:proc_sys_reset rst_axi
create_bd_cell -type ip -vlnv xilinx.com:ip:proc_sys_reset rst_engine
create_bd_cell -type ip -vlnv xilinx.com:ip:proc_sys_reset rst_forth

set clk_axi    [get_bd_pins ps7/FCLK_CLK0]
set clk_engine [get_bd_pins ps7/FCLK_CLK1]
set clk_forth  [get_bd_pins ps7/FCLK_CLK2]
connect_bd_net $clk_axi [get_bd_pins ps7/M_AXI_GP0_ACLK] [get_bd_pins axi_ic/ACLK] [get_bd_pins axi_ic/S00_ACLK] \
    [get_bd_pins rst_axi/slowest_sync_clk]
connect_bd_net $clk_engine [get_bd_pins axi_ic/M00_ACLK] [get_bd_pins fanacom/s_axi_aclk] \
    [get_bd_pins rst_engine/slowest_sync_clk] [get_bd_pins forth/pg_clk]
connect_bd_net $clk_forth [get_bd_pins axi_ic/M01_ACLK] [get_bd_pins forth/s_axi_aclk] \
    [get_bd_pins rst_forth/slowest_sync_clk]
connect_bd_net [get_bd_pins ps7/FCLK_RESET0_N] [get_bd_pins rst_axi/ext_reset_in] \
    [get_bd_pins rst_engine/ext_reset_in] [get_bd_pins rst_forth/ext_reset_in]
connect_bd_net [get_bd_pins rst_axi/interconnect_aresetn] [get_bd_pins axi_ic/ARESETN]
connect_bd_net [get_bd_pins rst_axi/peripheral_aresetn] [get_bd_pins axi_ic/S00_ARESETN]
connect_bd_net [get_bd_pins rst_engine/peripheral_aresetn] [get_bd_pins axi_ic/M00_ARESETN] [get_bd_pins fanacom/s_axi_aresetn]
connect_bd_net [get_bd_pins rst_forth/peripheral_aresetn] [get_bd_pins axi_ic/M01_ARESETN] [get_bd_pins forth/s_axi_aresetn]
connect_bd_intf_net [get_bd_intf_pins ps7/M_AXI_GP0] [get_bd_intf_pins axi_ic/S00_AXI]
connect_bd_intf_net [get_bd_intf_pins axi_ic/M00_AXI] [get_bd_intf_pins fanacom/s_axi]
connect_bd_intf_net [get_bd_intf_pins axi_ic/M01_AXI] [get_bd_intf_pins forth/s_axi]

assign_bd_address
foreach seg [get_bd_addr_segs -of_objects [get_bd_addr_spaces ps7/Data]] {
    if {[string match *fanacom* $seg]} {
        set_property offset $ana_base $seg
        set_property range 1M $seg
    } else {
        set_property offset $forth_base $seg
        set_property range 4K $seg
    }
}

# the board parts (design, section 4); the PYNQ-Z2 has no PWM audio output
set outs [expr {$board_id == 1 ? {led rgb} : {led rgb aud}}]
foreach {port dir msb} {led O 3  rgb O 5  aud O 1  btn I 3  sw I 1  an_p I 8  an_n I 8
                        ck_io IO 13  ck_a IO 5  ck_ioh IO 15  ck_x IO 5  pmod IO 15} {
    if {$port eq "aud" && $board_id == 1} { continue }
    create_bd_port -dir $dir -from $msb -to 0 $port
}
connect_bd_net [get_bd_ports btn] [get_bd_pins fanacom/btn] [get_bd_pins forth/btn]
connect_bd_net [get_bd_ports sw]  [get_bd_pins fanacom/sw]  [get_bd_pins forth/sw]
foreach p {an_p an_n} { connect_bd_net [get_bd_ports $p] [get_bd_pins fanacom/$p] }
foreach p {ck_io ck_a ck_ioh ck_x pmod} { connect_bd_net [get_bd_ports $p] [get_bd_pins forth/$p] }
foreach p $outs { connect_bd_net [get_bd_ports $p] [get_bd_pins glue/$p] }
foreach {from to} {fanacom/owners glue/owners  fanacom/led glue/ana_led  fanacom/rgb glue/ana_rgb
                   fanacom/aud glue/ana_aud  fanacom/dac glue/ana_dac  fanacom/cmp glue/ana_cmp
                   forth/led glue/forth_led  forth/rgb glue/forth_rgb  forth/aud glue/forth_aud
                   glue/ana_own forth/ana_own  glue/ana_out forth/ana_out
                   fanacom/xb_req forth/xb_req  fanacom/xb_a forth/xb_a  fanacom/xb_d forth/xb_d
                   forth/xb_ack fanacom/xb_ack
                   fanacom/pm_sel forth/pm_sel  fanacom/pm_o forth/pm_o  fanacom/pm_t forth/pm_t  forth/pm_i fanacom/pm_i
                   forth/lk_req fanacom/lk_req  forth/lk_addr fanacom/lk_addr  forth/lk_wdata fanacom/lk_wdata
                   forth/lk_we fanacom/lk_we  fanacom/lk_ack forth/lk_ack  fanacom/lk_rdata forth/lk_rdata} {
    connect_bd_net [get_bd_pins $from] [get_bd_pins $to]
}
# the Forth system's own XADC inputs are not used beside the analog machine (HYBRID = 1)
create_bd_cell -type ip -vlnv xilinx.com:ip:xlconstant zero6
set_property -dict [list CONFIG.CONST_WIDTH 6 CONFIG.CONST_VAL 0] [get_bd_cells zero6]
create_bd_cell -type ip -vlnv xilinx.com:ip:xlconstant zero3
set_property -dict [list CONFIG.CONST_WIDTH 3 CONFIG.CONST_VAL 0] [get_bd_cells zero3]
connect_bd_net [get_bd_pins zero6/dout] [get_bd_pins forth/an_p] [get_bd_pins forth/an_n]
connect_bd_net [get_bd_pins zero3/dout] [get_bd_pins forth/ad_p] [get_bd_pins forth/ad_n]

validate_bd_design
save_bd_design

# Global synthesis: out-of-context synthesis of forth_system would turn the shield pins' tri-state
# drivers into plain logic (Synth 8-5799) instead of I/O buffers
set_property synth_checkpoint_mode None [get_files system.bd]

add_files -norecurse [make_wrapper -files [get_files system.bd] -top]
set_property top system_wrapper [current_fileset]

# the engine met 200 MHz with these directives in FANACOM
set_property STEPS.PLACE_DESIGN.ARGS.DIRECTIVE ExtraTimingOpt [get_runs impl_1]
set_property STEPS.PHYS_OPT_DESIGN.IS_ENABLED true [get_runs impl_1]
set_property STEPS.PHYS_OPT_DESIGN.ARGS.DIRECTIVE AggressiveExplore [get_runs impl_1]
set_property STEPS.ROUTE_DESIGN.ARGS.DIRECTIVE AggressiveExplore [get_runs impl_1]
set_property STEPS.POST_ROUTE_PHYS_OPT_DESIGN.IS_ENABLED true [get_runs impl_1]
set_property STEPS.POST_ROUTE_PHYS_OPT_DESIGN.ARGS.DIRECTIVE AggressiveExplore [get_runs impl_1]

launch_runs impl_1 -to_step write_bitstream -jobs 4
wait_on_run impl_1

if {[get_property PROGRESS [get_runs impl_1]] ne "100%"} {
    error "Implementation failed, see [file join $out_dir proj fanahcom.runs impl_1]"
}

open_run impl_1
set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
set whs [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -hold]]
puts "BUILD: worst setup slack $wns ns, worst hold slack $whs ns"
report_utilization    -file [file join $out_dir utilization.rpt]
report_timing_summary -max_paths 10 -file [file join $out_dir timing_summary.rpt]
report_clock_interaction -file [file join $out_dir clock_interaction.rpt]
if {$wns < 0 || $whs < 0} {
    error "Timing not met (WNS $wns ns, WHS $whs ns), see [file join $out_dir timing_summary.rpt]"
}

file copy -force [file join $out_dir proj fanahcom.runs impl_1 system_wrapper.bit] [file join $out_dir fanahcom.bit]
write_hw_platform -fixed -include_bit -force [file join $out_dir fanahcom.xsa]
puts "BUILD: wrote [file join $out_dir fanahcom.bit] and fanahcom.xsa"
