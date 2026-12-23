# gui_add_files.tcl - add the FPGA sources to an open Vivado GUI project (part xc7a35tcpg236-1).
# In the Vivado Tcl Console:
#   source C:/path/to/neumann/verification/soc_level/Test_fpga/gui_add_files.tcl
# Adds exactly the synthesis file list (synth/neumann_soc_synth.f) plus the Basys 3 top and pins.
# Files are referenced in place, not copied.
set root [file normalize [file join [file dirname [info script]] .. .. ..]]

set srcs {}
set incs {}
set f [open $root/synth/neumann_soc_synth.f]
foreach line [split [read $f] "\n"] {
  set line [string trim $line]
  if {[string match "+incdir+*" $line]} {
    lappend incs $root/[string range $line 8 end]
  } elseif {$line ne "" && ![string match "//*" $line]} {
    lappend srcs $root/$line
  }
}
close $f

add_files $srcs
add_files $root/verification/soc_level/Test_fpga/fpga_top.sv
add_files -fileset constrs_1 $root/verification/soc_level/Test_fpga/basys3.xdc
set_property file_type SystemVerilog [get_files -of_objects [get_filesets sources_1] *.v]
set_property include_dirs $incs [get_filesets sources_1]
set_property top fpga_top [get_filesets sources_1]
update_compile_order -fileset sources_1
puts "added [llength $srcs] RTL files + fpga_top.sv + basys3.xdc, top = fpga_top"
