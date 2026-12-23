# build.tcl - Basys 3 bitstream.  From this folder:  vivado -mode batch -source build.tcl
# Output in build/: fpga_top.bit (JTAG), fpga_top.bin (QSPI flash), timing.rpt, util.rpt
cd [file normalize [file join [file dirname [info script]] .. .. ..]]
set out verification/soc_level/Test_fpga/build
file mkdir $out

set incs {}
set srcs {}
set f [open synth/neumann_soc_synth.f]
foreach line [split [read $f] "\n"] {
  set line [string trim $line]
  if {[string match "+incdir+*" $line]} {
    lappend incs [string range $line 8 end]
  } elseif {$line ne "" && ![string match "//*" $line]} {
    lappend srcs $line
  }
}
close $f

read_verilog -sv [concat $srcs verification/soc_level/Test_fpga/fpga_top.sv]
read_xdc verification/soc_level/Test_fpga/basys3.xdc
synth_design -top fpga_top -part xc7a35tcpg236-1 -include_dirs $incs
opt_design
place_design
route_design
report_timing_summary -file $out/timing.rpt
report_utilization -hierarchical -file $out/util.rpt

set wns [get_property SLACK [get_timing_paths -setup]]
set whs [get_property SLACK [get_timing_paths -hold]]
set latches [llength [get_cells -hier -quiet -filter {REF_NAME =~ LD*}]]
set brams [llength [get_cells -hier -quiet -filter {REF_NAME =~ RAMB36*}]]
puts "RESULT: setup slack $wns ns, hold slack $whs ns, latches $latches, RAMB36 $brams"
if {$wns < 0 || $whs < 0 || $latches != 0} { error "build check failed, no bitstream written" }

write_bitstream -force -bin_file $out/fpga_top.bit
