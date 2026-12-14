# FANAHCOM: implements the synthesised design of build_hw.tcl with other strategies, in parallel, and
# writes the bitstream and the XSA from the best run that meets timing.
#
#   vivado -mode batch -nojournal -nolog -source hybrid/try_strategies.tcl

set here    [file dirname [file normalize [info script]]]
set out_dir [file join $here build hw]
open_project [file join $out_dir proj fanahcom.xpr]

set strategies {Performance_Explore Performance_NetDelay_high Performance_ExplorePostRoutePhysOpt}
set runs {}
set n 2
foreach s $strategies {
    set r impl_$n
    if {[llength [get_runs -quiet $r]]} { delete_runs $r }
    create_run $r -parent_run synth_1 -flow {Vivado Implementation 2023} -strategy $s
    lappend runs $r
    incr n
}
foreach r $runs { reset_run $r }
launch_runs $runs -to_step route_design -jobs 6
foreach r $runs { wait_on_run $r }

set best ""
set best_wns -1000
foreach r $runs {
    if {[get_property PROGRESS [get_runs $r]] ne "100%"} { puts "TRY: $r failed"; continue }
    set wns [get_property STATS.WNS [get_runs $r]]
    set whs [get_property STATS.WHS [get_runs $r]]
    puts "TRY: $r [get_property STRATEGY [get_runs $r]]: WNS $wns ns, WHS $whs ns"
    if {$wns >= 0 && $whs >= 0 && $wns > $best_wns} { set best $r; set best_wns $wns }
}
if {$best eq ""} { error "no strategy met timing" }
puts "TRY: best $best, WNS $best_wns ns"
launch_runs $best -to_step write_bitstream -jobs 4
wait_on_run $best
open_run $best
report_timing_summary -max_paths 10 -file [file join $out_dir timing_summary.rpt]
report_utilization -file [file join $out_dir utilization.rpt]
file copy -force [file join $out_dir proj fanahcom.runs $best system_wrapper.bit] [file join $out_dir fanahcom.bit]
write_hw_platform -fixed -include_bit -force [file join $out_dir fanahcom.xsa]
puts "BUILD: $best, wrote [file join $out_dir fanahcom.bit] and fanahcom.xsa"
