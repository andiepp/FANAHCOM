# FANAHCOM: Vitis (classic, XSCT) build of the ARM program (design 3.5). Compiles the Forth kernel
# first, so the program embeds the current image (hybrid/build/forth_image.h).
# Usage (from the FANAHCOM folder, after hybrid/build_hw.tcl):  xsct hybrid/sw/build_sw.tcl [pynq-z2]
# Output: hybrid/build/sw/fanahcom_app/Release/fanahcom_app.elf; for the PYNQ-Z2 under
# hybrid/build/pynq-z2/ instead (the hardware from build_hw.tcl -tclargs pynq-z2).

set here  [file dirname [file normalize [info script]]]
set root  [file dirname [file dirname $here]]
set board [expr {$argc > 0 ? [lindex $argv 0] : "arty-z7-20"}]
switch -- $board {
    arty-z7-20 { set build [file join $root hybrid build];         set board_id 0 }
    pynq-z2    { set build [file join $root hybrid build pynq-z2]; set board_id 1 }
    default    { error "unknown board $board: arty-z7-20 or pynq-z2" }
}
set xsa   [file join $build hw fanahcom.xsa]
set ws    [file join $build sw]

if {![file exists $xsa]} {
    error "missing $xsa, run hybrid/build_hw.tcl first"
}

puts [exec python [file join $root forth tools hf32.py] build [file join $root forth forth kernel.fs] \
    -o [file join $build forth]]

file delete -force $ws
file mkdir $ws
setws $ws

platform create -name fanahcom_pf -hw $xsa -proc ps7_cortexa9_0 -os standalone
platform generate

app create -name fanahcom_app -platform fanahcom_pf -domain standalone_domain \
    -template {Empty Application(C)} -lang c
importsources -name fanahcom_app -path [file join $here src]
app config -name fanahcom_app -set build-config release
app config -name fanahcom_app -add include-path $build
# the board's ID in the hello and the version answer (analog.h)
app config -name fanahcom_app -add define-compiler-symbols FANAHCOM_BOARD=$board_id
app build -name fanahcom_app

set elf [file join $ws fanahcom_app Release fanahcom_app.elf]
if {![file exists $elf]} {
    error "the build produced no ELF"
}
puts "BUILD: wrote $elf"
