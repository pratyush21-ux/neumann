# Load assembly / hex code by hand, line by line

For a short program when you have the assembly and its hex code. You type every word yourself from
the Python prompt, no script and no C compiler. For anything longer use
[`RUN_C_PROGRAM.md`](RUN_C_PROGRAM.md).

First program the board and set the switches as in [`README.md`](README.md) (SW15 up, SW14 down).

## The example: 5 + 7

| Address | Hex | Assembly | Meaning |
|---|---|---|---|
| `0x80000080` | `0x00500293` | `addi x5, x0, 5` | x5 = 5 |
| `0x80000084` | `0x00700313` | `addi x6, x0, 7` | x6 = 7 |
| `0x80000088` | `0x006283B3` | `add x7, x5, x6` | x7 = x5 + x6 |
| `0x8000008C` | `0x80010537` | `lui x10, 0x80010` | x10 = `0x80010000` |
| `0x80000090` | `0x04752023` | `sw x7, 0x40(x10)` | memory[`0x80010040`] = x7 |
| `0x80000094` | `0x0000006F` | `jal x0, 0` | jump to itself: stop here |

Rules:

- The first instruction goes to `0x80000080`; each next one is 4 bytes higher.
- End with `0x0000006F`, or the CPU runs on into whatever is in memory.
- Put results in DRAM at `0x80010040` or higher. `0x80010000`-`0x8001003F` is reserved.

## 1. Open the link

Press the **centre button** and let go. The boot ROM now waits for a start address. Close other
programs that use the COM port, then type `python` in cmd and paste this, with your COM number:
```python
import serial, struct
s = serial.Serial("COM4", 115200, timeout=2)
def wr(addr, data): s.write(struct.pack("<BII", 0x41, addr, data)); return s.read(1).hex()
def rd(addr): s.write(struct.pack("<BI", 0x40, addr)); return hex(int.from_bytes(s.read(4), "little"))

```
Press Enter on the empty line until you see `>>>` again.

## 2. Write the code

Type one line, press Enter, and check the reply before the next one:
```python
wr(0x80000080, 0x00500293)
wr(0x80000084, 0x00700313)
wr(0x80000088, 0x006283B3)
wr(0x8000008C, 0x80010537)
wr(0x80000090, 0x04752023)
wr(0x80000094, 0x0000006F)
```
Every line must answer `'90'`. `'91'` is a bus error (wrong address). `''` means no reply.

Check a word by reading it back: `rd(0x80000080)` gives `'0x500293'`.

## 3. Start it and read the result

```python
wr(0x80010040, 0)
wr(0x80010004, 0x80000080)
rd(0x80010040)
```
1. clears the old result,
2. writes the start address to the mailbox `0x80010004`: the boot ROM jumps there,
3. reads the result: `'0xc'` = 12 = 5 + 7.

To run again, press the centre button and repeat these three lines. The code stays in RAM until
power off. Type `exit()` at the end to free the COM port.

## Get the hex code from your assembly

With a RISC-V GCC (see [`RUN_C_PROGRAM.md`](RUN_C_PROGRAM.md), step 1), put the assembly in `add.S`:
```
riscv-none-elf-gcc -march=rv32i -mabi=ilp32 -nostdlib -Wl,-Ttext=0x80000080 add.S -o add.elf
riscv-none-elf-objdump -d -M no-aliases,numeric add.elf
```
The first column is the address, the second the hex code. The `cannot find entry symbol _start`
warning is harmless. Keep `-march=rv32i`: with `rv32ic` some instructions are 2 bytes, and then one
line is no longer one word.

By hand, `addi x5, x0, 5` is built like this:
```
imm[11:0]     rs1    funct3  rd     opcode
000000000101  00000  000     00101  0010011   =  0x00500293
```

## What goes over the cable

115200 baud, 8N1, address and data **lowest byte first**:

| Command | Bytes sent | Reply |
|---|---|---|
| HALT / RESUME | `01` / `02` | `90` |
| STATUS | `04` | 1 byte, bit 0 = halted |
| read word | `40` + 4 address bytes | 4 data bytes |
| write word | `41` + 4 address bytes + 4 data bytes | `90`, or `91` on a bus error |

So `wr(0x80000080, 0x00500293)` sends `41 80 00 00 80 93 02 50 00`. Any serial terminal that sends
hex works too, but it must send a command in one go: after a gap of about 35 ms the debug unit drops it.

## If it fails

| What you see | What to do |
|---|---|
| Python shows `...` and does nothing | a closing `)` is missing: press Ctrl + C and type the line again |
| result stays `'0x0'` | the CPU was not waiting in the boot ROM: check SW15 / SW14, press the centre button, repeat step 3 |
| `''` instead of `'90'` | board not programmed (DONE LED off), wrong COM port, or the reset button is held |
