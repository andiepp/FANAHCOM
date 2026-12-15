# FANAHCOM: loads a build over JTAG and starts it, without touching the flash (a test before
# program_flash.ps1). The board's boot jumper on JTAG (JP4 on the Arty Z7, JP1 on the PYNQ-Z2), then
# switch the board off and on. Until the next power cycle the board runs this build.
# Usage (from the FANAHCOM folder, after build_hw.tcl and build_sw.tcl):  xsct hybrid/sw/run_jtag.tcl [pynq-z2]

set here  [file dirname [file normalize [info script]]]
set root  [file dirname [file dirname $here]]
set board [expr {$argc > 0 ? [lindex $argv 0] : "arty-z7-20"}]
switch -- $board {
    arty-z7-20 { set build [file join $root hybrid build] }
    pynq-z2    { set build [file join $root hybrid build pynq-z2] }
    default    { error "unknown board $board: arty-z7-20 or pynq-z2" }
}
set bit  [file join $build hw fanahcom.bit]
set init [file join $build sw fanahcom_pf hw ps7_init.tcl]
set elf  [file join $build sw fanahcom_app Release fanahcom_app.elf]
foreach f [list $bit $init $elf] {
    if {![file exists $f]} { error "missing $f, build hw and sw first" }
}

connect
puts [jtag targets]
targets -set -nocase -filter {name =~ "APU*"}
rst -system
after 1000
targets -set -nocase -filter {name =~ "xc7z020*"}
fpga -file $bit
targets -set -nocase -filter {name =~ "APU*"}
source $init
ps7_init
ps7_post_config
targets -set -nocase -filter {name =~ "*A9*#0"}
rst -processor
dow $elf
con
puts "LOAD: $board running [file tail $elf]"
disconnect
