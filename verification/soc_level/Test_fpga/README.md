# Test_fpga — run the boot programs on a real FPGA board (Digilent Basys 3)

The neumann SoC is built for the Basys 3 (XC7A35T) at 50 MHz. The PC loads each program over
the debug UART, starts it, and compares the results with the golden files of
`../Test_boot_programs`. This is the `dbg` boot of that suite, on hardware instead of in simulation.

## The 7 tests

| Test | What it checks |
|---|---|
| `link` | HALT, STATUS, RESUME; write and read back two words each in IRAM and DRAM |
| `gcd`, `sort`, `crc32`, `sieve`, `mathx`, `rtos` | the program is loaded (every word read back), started through the mailbox `0x8001_0004`, must end with `SIG_STATUS = 0xC0DE0001`, and every result must match golden. `rtos` is FreeRTOS |

`link` also runs before each program.

## Files

| File | What it is |
|---|---|
| `fpga_top.sv` | board top: 100 MHz to 50 MHz clock, reset button, pins, `CLK_GATING = 0`, `DBG_CLKS_PER_BIT = 434` |
| `basys3.xdc` | pin locations and clocks |
| `gui_add_files.tcl` | adds the right source files to a Vivado GUI project |
| `build.tcl` | the same build without the GUI, one command |
| `run_fpga.py` | runs the 7 tests from the PC, or loads your own program (`--load`) |
| `build_c.py`, `programs/leds.c` | compile one C file for the board; small example |
| [`RUN_C_PROGRAM.md`](RUN_C_PROGRAM.md) | how to run any `.c` file on the board |
| [`RUN_ASM_HEX.md`](RUN_ASM_HEX.md) | how to load assembly / hex code by hand, line by line |

The SoC RTL is not changed. The file list is `synth/neumann_soc_synth.f`, without the
`NEUMANN_GF28_*` defines, so Vivado maps the memories to block RAM by itself (no Block Memory
Generator needed).

## You need

- Basys 3 and a micro-USB **data** cable
- Vivado (used here: 2024.2) with Artix-7 support and the Digilent Basys 3 board files
- Python 3.8 or newer, and `pip install pyserial`

The 7 tests need no RISC-V compiler: the programs come from `../Test_boot_programs/prebuilt/`.

## Step 1 — build the bitstream in the Vivado GUI

1. **Create Project** → RTL Project, no sources yet → Boards → **Basys 3** (part
   `xc7a35tcpg236-1`). Put the project in `Test_fpga/build/`; git ignores that folder.
2. In the **Tcl Console**, with your own path:
   ```
   source C:/path/to/neumann/verification/soc_level/Test_fpga/gui_add_files.tcl
   ```
   Expected: `added 50 RTL files + fpga_top.sv + basys3.xdc, top = fpga_top`.
   Do not use *Add Directories* on the repo: it also adds the empty simulation boot ROM, and the
   chip then does not boot. `mux3`, `mux4`, `mux5` listed beside `fpga_top` are unused and harmless.
3. **Generate Bitstream** → Yes to run synthesis and implementation.
4. **Open Implemented Design** and check:
   - *Report Timing Summary*: WNS and WHS are 0 or more
   - Tcl Console, `report_utilization`: `Register as Latch` is 0, Block RAM is 6 or 7

Without the GUI, from this folder: `vivado -mode batch -source build.tcl`. It makes
`build/fpga_top.bit` and stops with an error if timing fails or there is a latch.

## Step 2 — program the board

1. Connect the USB cable, power switch on.
2. **Open Hardware Manager** → Open Target → Auto Connect.
3. Right-click `xc7a35t_0` → **Program Device** → `<project>.runs/impl_1/fpga_top.bit`.
   The DONE LED lights.

The FPGA loses the design at power off. Program it again after unplugging the cable.

## Step 3 — run the tests

1. Switches: **SW15 up, SW14 down** (debug boot).
2. Find the COM port: the line with `VID:PID=0403:6010`.
   ```
   python -m serial.tools.list_ports -v
   ```
3. From this folder:
   ```
   python run_fpga.py --port COM4 link     # link only
   python run_fpga.py --port COM4 gcd      # one program
   python run_fpga.py --port COM4          # all 7
   ```
4. Before each test the script asks for a reset: press the **centre button**, let go, then press Enter.

Pass = every line says `PASS` and the script ends with `PASSED 7 / 7`.

| Board | Use |
|---|---|
| SW15, SW14 | boot mode, `gpio_i[31:30]` |
| centre button | reset |
| LD15 | core halted by debug |
| SW0-SW7, LD0-LD7 | `gpio_i[7:0]`, `gpio_o[15:8]` (used by `programs/leds.c`, not by the 7 tests) |
| JA1, JA2 | application UART RX, TX, 3.3 V (not used by these tests) |

## If it fails

| What you see | What to do |
|---|---|
| `could not open port` | wrong COM number, or another program has the port open |
| no `0403:6010` port | Device Manager → USB Serial Converter B → Advanced → tick *Load VCP*, plug the board in again |
| `got 0 of ... reply bytes` | usually a reset during loading. Press the **centre** button *before* Enter, not after, and run it again. If it stays: check DONE is lit and SW15 / SW14 |
| `Write timeout` | USB problem on the PC side: other cable or port, and Hardware Manager → right-click `localhost` → *Close Server* |

## Results

Basys 3, Vivado 2024.2, Windows PC, 2026-12-23:

| Item | Result |
|---|---|
| Tests | **7 / 7 PASS** (`link`, `gcd`, `sort`, `crc32`, `sieve`, `mathx`, `rtos`) |
| Timing at 50 MHz | WNS +1.522 ns, WHS +0.035 ns, 0 failing endpoints |
| Size | 4701 LUT (22.6 %), 3588 FF (8.6 %), 7 RAMB36, 0 latches |
| Debug UART | 3000 word writes and 3000 reads, 0 errors |

The first full run gave 5 / 7 because of an operator mistake: a wrong button was pressed at the
reset prompt for `gcd` and `sort`. A reset that comes after Enter, while the program loads, gives
the same two messages in simulation. The next run, with the same bitstream, gave 7 / 7.

## Not covered

- GF28 SRAM macros, clock-gating cells (`CLK_GATING = 0` here) and chip timing: these need
  gate-level simulation and STA.
- SPI flash and SD card boot, the application UART, SPI and external interrupts.
