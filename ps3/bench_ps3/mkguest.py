#!/usr/bin/env python3
"""Genera build/ps3_bench/guest.bin y guest.S a partir de SLUS_202.46.

Se usa la seccion `main` del ELF (codigo + datos inicializados). El resto de
la memoria del guest queda a cero, como en el cargador de x86.
"""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'ps3', 'frontend'))
from ps2elf import Elf  # noqa: E402


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'build', 'ps3_bench')
    os.makedirs(out, exist_ok=True)
    e = Elf(src)
    with open(os.path.join(out, 'guest.bin'), 'wb') as f:
        f.write(e.image)
    with open(os.path.join(out, 'guest.S'), 'w') as f:
        f.write('.section .rodata\n.align 6\n'
                '.global guest_image_start\nguest_image_start:\n'
                '.incbin "../../build/ps3_bench/guest.bin"\n'
                '.global guest_image_end\nguest_image_end:\n')
    entry = 0
    for a, sz, t, b, sh, n in e.syms:
        if n == 'main' and t == 2 and b == 1:
            entry = a
            break
    print('guest: base=%08x size=%08x memsz=%08x entry(main)=%08x' %
          (e.base, len(e.image), e.memsz, entry))
    return 0


if __name__ == '__main__':
    sys.exit(main())
