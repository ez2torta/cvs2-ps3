#!/usr/bin/env python3
"""Genera el blob de microcodigo VU1 para el banco de 2.3.

Lee los programas Vu1Code_* del ELF del usuario (via tools/vurec.py) y escribe
un .c con las palabras (lo,hi) de cada programa.  El resultado es dato del
juego: se genera en build/ y no se versiona.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'ps3', 'frontend'))
sys.path.insert(0, os.path.join(ROOT, 'upstream', 'tools'))

from ps2elf import Elf                      # noqa: E402
import vurec                                # noqa: E402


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

    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, 'w') as f:
        f.write('/* generado por scripts/gen_vu1_code.py: microcodigo VU1 del juego */\n')
        offsets = []
        off = 0
        for name, mem, chunks in progs:
            n = min(2048, max(mem) + 1)
            offsets.append((name, n, off))
            f.write('static const uint32_t vu1_%s_w[] = {\n' % name.replace('Vu1Code_', 'p'))
            for pc in range(n):
                lo, hi = mem.get(pc, (0, 0))
                f.write('0x%08x,0x%08x,' % (lo, hi))
                if pc % 4 == 3:
                    f.write('\n')
            f.write('\n};\n')
            off += n * 2

        f.write('\nstruct vu1_blob { const char *name; int n; const uint32_t *w; };\n')
        f.write('static const struct vu1_blob vu1_blobs[] = {\n')
        for name, n, _ in offsets:
            f.write('  { "%s", %d, vu1_%s_w },\n' % (name, n, name.replace('Vu1Code_', 'p')))
        f.write('};\n')
        f.write('#define NVU1BLOBS %d\n' % len(offsets))
    print('escritos %d programas en %s' % (len(progs), a.out))


if __name__ == '__main__':
    main()
