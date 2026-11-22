#!/usr/bin/env python3
"""Genera el blob de microcodigo VU1 para el banco de 2.3.

Lee los programas Vu1Code_* del ELF del usuario (via tools/vurec.py) y escribe
un .c con las palabras (lo,hi) de cada programa y un kernel plano para medir
el coste por instruccion.  El resultado es dato del juego: se genera en build/
y no se versiona.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'upstream', 'tools'))

from ps2elf import Elf                      # noqa: E402
import vurec                                # noqa: E402

BR = (0x20, 0x21, 0x24, 0x25, 0x28, 0x29, 0x2c, 0x2d, 0x2e, 0x2f)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--elf', default=os.path.join(ROOT, 'build', 'psp_work', 'build', 'SLUS_pp.elf'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'vu1bench', 'vu1code.inc'))
    a = ap.parse_args()
    elf = a.elf
    if not os.path.exists(elf):
        elf = os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
    e = Elf(elf)
    progs = vurec.load_programs(e)

    # kernel plano: el programa mas largo con ramas/E sustituidos por NOP
    big_name, big_mem, _ = max(progs, key=lambda p: max(p[1]) + 1)
    flat = []
    for pc in range(min(2048, max(big_mem) + 1)):
        lo, hi = big_mem.get(pc, (0, 0))
        if ((lo >> 25) & 0x7f) in BR:
            lo = hi = 0
        hi &= ~0x40000000
        flat.append((lo, hi))
    flat.append((0, 0x40000000))

    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'w') as f:
        f.write('/* generado por scripts/gen_vu1_code.py: microcodigo VU1 del juego */\n')
        entries = []
        for name, mem, chunks in progs:
            n = min(2048, max(mem) + 1)
            arr = name.replace('Vu1Code_', 'p')
            f.write('static const uint32_t vu1_%s_w[] = {\n' % arr)
            for pc in range(n):
                lo, hi = mem.get(pc, (0, 0))
                f.write('0x%08x,0x%08x,' % (lo, hi))
                if pc % 4 == 3:
                    f.write('\n')
            f.write('\n};\n')
            entries.append((name, n, arr))
        f.write('static const uint32_t vu1_flat_w[] = {\n')
        for pc, (lo, hi) in enumerate(flat):
            f.write('0x%08x,0x%08x,' % (lo, hi))
            if pc % 4 == 3:
                f.write('\n')
        f.write('\n};\n')
        f.write('\nstruct vu1_blob { const char *name; int n; const uint32_t *w; };\n')
        f.write('static const struct vu1_blob vu1_blobs[] = {\n')
        for name, n, arr in entries:
            f.write('  { "%s", %d, vu1_%s_w },\n' % (name, n, arr))
        f.write('  { "FLAT_%s", %d, vu1_flat_w },\n' % (big_name, len(flat)))
        f.write('};\n')
        f.write('#define NVU1BLOBS %d\n' % (len(entries) + 1))
    print('escritos %d programas + kernel plano de %d en %s' % (len(progs), len(flat), a.out))


if __name__ == '__main__':
    main()
