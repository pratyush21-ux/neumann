# Run any C file on the FPGA board

```
your .c file  ->  build_c.py  ->  build/<name>_iram.hex, <name>_dram.hex  ->  run_fpga.py --load  ->  board
```

First program the board and set the switches as in [`README.md`](README.md) (SW15 up, SW14 down).
The bitstream stays the same for every program.

## 1. Install a RISC-V compiler (once)

`build_c.py` uses the first one it finds: `riscv64-unknown-elf-gcc`, `riscv32-unknown-elf-gcc`,
`riscv-none-elf-gcc`, or clang with ld.lld.

- **Windows:** download the `win32-x64` zip of *xPack GNU RISC-V Embedded GCC*
  (https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases), unzip it, add its `bin`
  folder to `PATH`, and open a new cmd window. Check: `riscv-none-elf-gcc --version`
- **Ubuntu:** `sudo apt install gcc-riscv64-unknown-elf`

## 2. Write the program

Start from [`programs/leds.c`](programs/leds.c), which makes LD0-LD7 follow SW0-SW7. Every program needs:

| Part | Why |
|---|---|
| `#include "soc.h"` | register names (GPIO, UART, CLINT, ...), from `sw/app/soc.h` |
| `uint32_t c_trap(uint32_t cause, uint32_t epc)` | called on an illegal instruction, bus error or interrupt; the link fails without it |
| `int main(void)` | called by `sw/app/start.S` after it sets the stack and clears `.bss` |

The return value of `main()` is written to `SIG_STATUS` (`0x8001_0000`); then the CPU stops.

Limits:

- Code and constants: 16 KB (IRAM). Data and stack: 8 KB (DRAM).
- One `.c` file. No `printf`, `malloc` or other C library functions.
- No `float`. `*`, `/` and `%` work on integers, in software, so they are slow.
- The clock is 50 MHz and `CLINT_MTIME` counts it: 50 000 counts = 1 ms.

## 3. Compile

From this folder:
```
python build_c.py programs/leds.c
```
It writes to `build/`: `leds_iram.hex` (code), `leds_dram.hex` (start values of data, may be empty)
and `leds.dis` (address, hex and assembly of every instruction).

## 4. Load and start

```
python run_fpga.py --port COM4 --load build/leds
```
Give the name **without** `_iram.hex`. Press the centre button, let go, then press Enter. Expected:
```
loaded and started build/leds
```
Move SW0-SW7: the LED above each switch follows it.

After a reset or power off, load the program again.

## 5. Read a result back

Let the program write its answer to a fixed address, for example in `main()`:
```c
REG32(0x80011C00) = 1234;
```
Then read that address from the PC with `rd(0x80011C00)`, see [`RUN_ASM_HEX.md`](RUN_ASM_HEX.md).

## If it fails

| What you see | What to do |
|---|---|
| `no RISC-V compiler found` | step 1; open a new cmd window after changing `PATH` |
| `undefined reference to c_trap` | add the `c_trap` function |
| `region IRAM overflowed` or `region DRAM overflowed` | the program is too big, see the limits |
| `No such file ... _iram.hex` | wrong `--load` path; it is relative to the folder you are in |
| loads but does nothing | read `SIG_STATUS` with `rd(0x80010000)`: `0xBAD0F00x` means a trap with cause `x` (with the `c_trap` of `leds.c`) |
