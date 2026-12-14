# FANAHCOM: more physical optimisation on the routed design of build_hw.tcl when a few 200 MHz paths
# miss by tens of picoseconds. Opens the project's implemented run, runs post-route phys_opt passes
# with different directives until timing is met, then writes the bitstream and the XSA.
#
#   vivado -mode batch -nojournal -nolog -source hybrid/close_timing.tcl

set here    [file dirname [file normalize [info script]]]
set out_dir [file join $here build hw]
open_project [file join $out_dir proj fanahcom.xpr]
open_run impl_1

proc slack {} { return [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]] }
puts "CLOSE: start, WNS [slack] ns"
foreach d {AggressiveExplore AlternateFlowWithRetiming AggressiveFanoutOpt Explore} {
    if {[slack] >= 0} break
    phys_opt_design -directive $d
    puts "CLOSE: after phys_opt $d, WNS [slack] ns"
}
if {[slack] < 0} {
    route_design -directive Explore -tns_cleanup
    puts "CLOSE: after route_design Explore, WNS [slack] ns"
    phys_opt_design -directive AggressiveExplore
    puts "CLOSE: after phys_opt AggressiveExplore, WNS [slack] ns"
}
set wns [slack]
set whs [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -hold]]
puts "BUILD: worst setup slack $wns ns, worst hold slack $whs ns"
report_timing_summary -max_paths 10 -file [file join $out_dir timing_summary.rpt]
report_utilization -file [file join $out_dir utilization.rpt]
if {$wns < 0 || $whs < 0} { error "Timing not met (WNS $wns ns, WHS $whs ns)" }
write_checkpoint -force [file join $out_dir fanahcom_routed.dcp]
write_bitstream -force [file join $out_dir fanahcom.bit]
write_hw_platform -fixed -include_bit -force [file join $out_dir fanahcom.xsa]
puts "BUILD: wrote [file join $out_dir fanahcom.bit] and fanahcom.xsa"
