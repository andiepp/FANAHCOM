#!/usr/bin/env python3
"""The C HF32 simulator against forth/tools/hf32.py (design/mcu-port.md, stage 1).

    python mcu/forth/test/run_iss_check.py <hf32_run.exe> [input names ...]

Compiles forth/forth/kernel.fs with hf32.py, runs every single-core regression input of forth/sim
through hf32.py's Machine and through the C simulator, and compares Forth's output and the final
status line (instructions, stack pointers, LEDs) byte for byte.
"""

import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'forth', 'tools'))
import hf32  # noqa: E402

BUILD = os.path.join(ROOT, 'mcu', 'build', 'iss')
TWO_CORE = ('dual', 'mail', 'own')


def main():
    exe = sys.argv[1]
    names = sys.argv[2:]
    sim = os.path.join(ROOT, 'forth', 'sim')
    if not names:
        names = sorted(f[:-4] for f in os.listdir(sim)
                       if f.endswith('.txt') and not f.startswith(TWO_CORE))
    os.makedirs(BUILD, exist_ok=True)
    comp = hf32.Compiler()
    with open(os.path.join(ROOT, 'forth', 'forth', 'kernel.fs'), encoding='ascii') as f:
        size = comp.compile(f.read())
    image = os.path.join(BUILD, 'image.bin')
    with open(image, 'wb') as f:
        f.write(bytes(comp.mem))
    print(f'kernel: {size} bytes')
    failed = 0
    for name in names:
        with open(os.path.join(sim, name + '.txt'), encoding='ascii') as f:
            rx = ''.join(line + '\r' for line in f.read().splitlines()).encode('ascii')
        rxf = os.path.join(BUILD, name + '.rx')
        with open(rxf, 'wb') as f:
            f.write(rx)
        t0 = time.time()
        m = hf32.Machine(comp.mem, rx, 0)
        m.run(50_000_000)
        want = bytes(m.tx) + (f'\n[{m.steps} instructions, dsp={m.dsp}, rsp={m.rsp}, '
                              f'fsp={m.fsp}, leds={m.leds:04b}]\n').encode('ascii')
        t1 = time.time()
        out = os.path.join(BUILD, name + '.c.out')
        subprocess.run([exe, image, rxf, out], check=True)
        t2 = time.time()
        with open(os.path.join(BUILD, name + '.py.out'), 'wb') as f:
            f.write(want)
        with open(out, 'rb') as f:
            got = f.read()
        same = got == want
        failed += not same
        where = ''
        if not same:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            where = f' (first difference at byte {k} of {len(want)})'
        print(f'{name:16} {m.steps:>10} instructions  hf32.py {t1 - t0:6.1f} s  C {t2 - t1:5.2f} s  '
              f'{"equal" if same else "DIFFER"}{where}')
    print(f'{len(names)} inputs, {failed} differ')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
