#!/usr/bin/env python3
"""build_c.py - compile one C file for the FPGA board.

usage:  python build_c.py programs/leds.c     writes to build/: leds_iram.hex  leds_dram.hex  leds.dis
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'Test_boot_programs'))
import build                                    # same compiler, flags and start code as the boot programs


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    tc = build.find_toolchain()
    if tc is None:
        sys.exit('no RISC-V compiler found on PATH, see RUN_C_PROGRAM.md')
    name, cc, link, objcopy, objdump, nm, extra = tc
    out = os.path.join(HERE, 'build', os.path.splitext(os.path.basename(sys.argv[1]))[0])
    os.makedirs(os.path.dirname(out), exist_ok=True)
    objs = []
    for i, src in enumerate((build.START, build.STUB, sys.argv[1])):
        objs.append('%s_%d.o' % (out, i))
        build.run(cc + build.CFLAGS + extra + ['-O2', '-c', src, '-o', objs[-1]])
    elf = out + '.elf'
    link(os.path.join(build.ROOT, 'sw', 'app', 'link_app.ld'), objs, elf)
    with open(out + '.dis', 'w') as f:
        build.run([objdump, '-d', elf], stdout=f)
    for part, sections in (('iram', ('.vectors', '.text')), ('dram', ('.data',))):
        img = '%s_%s' % (out, part)
        build.run([objcopy, '-O', 'binary'] + ['--only-section=' + s for s in sections] + [elf, img + '.bin'])
        build.run([sys.executable, os.path.join(build.ROOT, 'sw', 'bin2hex.py'), img + '.bin', img + '.hex'])
        print('%s.hex  %d bytes' % (os.path.relpath(img), os.path.getsize(img + '.bin')))
    print('%s, %d bytes of DRAM left for the stack' % (name, 0x80012000 - build.symbols(nm, elf)['__bss_end']))


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as e:
        sys.exit('build failed: %s' % e)
