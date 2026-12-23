#!/usr/bin/env python3
"""run_fpga.py - load and check the boot test programs on the FPGA over the debug UART.

needs:  pip install pyserial;  switches SW15 = 1, SW14 = 0 (debug boot)
usage:  python run_fpga.py link          debug link check only
        python run_fpga.py gcd           link check, then one program
        python run_fpga.py               all 7 tests: link + 6 programs
        python run_fpga.py --load build/leds   load and start your own program, see RUN_C_PROGRAM.md
        ... --port COM4                  USB-UART of the Basys 3 (Linux default: /dev/ttyUSB1)
"""
import argparse, os, struct, sys, time
import serial

T = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Test_boot_programs')
PROGRAMS = ['gcd', 'sort', 'crc32', 'sieve', 'mathx', 'rtos']
IRAM, DRAM = 0x80000000, 0x80010000
SIG_STATUS, MAILBOX, DATA = DRAM, DRAM + 0x4, DRAM + 0x40
RESULT_N, RESULTS = DRAM + 0x1BFC, DRAM + 0x1C00
ENTRY, PASS = IRAM + 0x80, 0xC0DE0001


class Error(Exception):
    pass


def cmd(ser, data, nreply):
    ser.write(data)
    r = ser.read(nreply)
    if len(r) != nreply:
        raise Error('command %02x: got %d of %d reply bytes' % (data[0], len(r), nreply))
    return r


def ack(ser, data):
    r = cmd(ser, data, 1)[0]
    if r != 0x90:
        raise Error('command %s: reply %02x, expected 90' % (data.hex(), r))


def wmem(ser, addr, val):
    ack(ser, struct.pack('<BII', 0x41, addr, val))


def rmem(ser, addr):
    return struct.unpack('<I', cmd(ser, struct.pack('<BI', 0x40, addr), 4))[0]


def write_check(ser, addr, val):
    wmem(ser, addr, val)
    got = rmem(ser, addr)
    if got != val:
        raise Error('memory %08x: wrote %08x, read %08x' % (addr, val, got))


def words(*path):
    with open(os.path.join(T, *path)) as f:
        return [int(x, 16) for x in f.read().split()]


def reset(ser):
    input('Press the centre button (reset) on the board, then Enter: ')
    time.sleep(0.1)                        # > 36 ms: debug unit drops a half-sent command
    ser.reset_input_buffer()


def link_test(ser):
    ack(ser, b'\x01')                      # HALT
    if not cmd(ser, b'\x04', 1)[0] & 1:
        raise Error('STATUS: core did not halt')
    for v in (0x12345678, 0xEDCBA987):
        write_check(ser, IRAM, v)
        write_check(ser, DATA, v)
    ack(ser, b'\x02')                      # RESUME
    if cmd(ser, b'\x04', 1)[0] & 1:
        raise Error('STATUS: core did not resume')


def load(ser, path):
    iram, dram = words(path + '_iram.hex'), words(path + '_dram.hex')
    wmem(ser, SIG_STATUS, 0)               # RAM keeps its contents over reset: drop an old PASS
    for base, img in ((IRAM, iram), (DATA, dram)):
        for i, w in enumerate(img):
            write_check(ser, base + 4 * i, w)
    wmem(ser, MAILBOX, ENTRY)              # the boot ROM jumps to the program


def run(ser, name):
    golden = words('golden', name + '.golden')
    load(ser, os.path.join(T, 'prebuilt', name))
    end = time.time() + 60
    while (status := rmem(ser, SIG_STATUS)) == 0 and time.time() < end:
        time.sleep(0.1)
    if status != PASS:
        raise Error('SIG_STATUS %08x, expected %08x' % (status, PASS))
    n = rmem(ser, RESULT_N)
    if n != len(golden):
        raise Error('%d results, golden has %d' % (n, len(golden)))
    for i, g in enumerate(golden):
        r = rmem(ser, RESULTS + 4 * i)
        if r != g:
            raise Error('result %d: got %08x, golden %08x' % (i, r, g))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('tests', nargs='*', help='link ' + ' '.join(PROGRAMS))
    ap.add_argument('--port', default='/dev/ttyUSB1')
    ap.add_argument('--load', metavar='PATH', help='load PATH_iram.hex + PATH_dram.hex and start it, no result check')
    a = ap.parse_args()
    tests = a.tests or ['link'] + PROGRAMS
    bad = [t for t in tests if t not in ['link'] + PROGRAMS]
    if bad:
        ap.error('unknown test: ' + ' '.join(bad))
    ser = serial.Serial(a.port, 115200, timeout=2)
    if 'ttyUSB' in a.port:
        ser.set_low_latency_mode(True)     # FTDI default waits up to 16 ms per reply
    if a.load:
        reset(ser)
        try:
            link_test(ser)
            load(ser, os.path.abspath(a.load))
        except Error as e:
            sys.exit('FAIL  %s' % e)
        print('loaded and started ' + a.load)
        return
    failed = 0
    for t in tests:
        reset(ser)
        try:
            link_test(ser)
            if t != 'link':
                run(ser, t)
            print('%-6s PASS' % t)
        except Error as e:
            failed += 1
            print('%-6s FAIL  %s' % (t, e))
    print('PASSED %d / %d' % (len(tests) - failed, len(tests)))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
