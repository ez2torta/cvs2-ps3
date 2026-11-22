#!/usr/bin/env python3
"""Genera el banco VU1 de la tarea 2.3.

Lee los programas Vu1Code_* del ELF del usuario (via upstream/tools/vurec.py)
y escribe dos cosas en build/:

  vu1code.inc  palabras (lo,hi) de cada programa + un kernel plano, con la
               direccion PS2 de cada uno y si tiene traduccion nativa.
  vu1prog.inc  la traduccion nativa de vurec.py (C escalar) de los programas
               que soporta, incluido el kernel plano.  Es el mismo traductor
               que usa el build de PSP con VU_VFPU; aqui se compila el camino
               escalar en la PPU.

El resultado es dato del juego: se genera en build/ y no se versiona.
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

# direccion PS2 sintetica del kernel plano (no colisiona con los programas)
FLAT_SRC = 0x3f0000


def build_flat(progs):
    """kernel plano: el programa mas largo con ramas/E sustituidos por NOP."""
    big_name, big_mem, _ = max(progs, key=lambda p: max(p[1]) + 1)
    flat = []
    for pc in range(min(2048, max(big_mem) + 1)):
        lo, hi = big_mem.get(pc, (0, 0))
        if ((lo >> 25) & 0x7f) in BR:
            lo = hi = 0
        hi &= ~0x40000000
        flat.append((lo, hi))
    flat.append((0, 0x40000000))
    flat.append((0, 0))          # ranura de retardo del E (vurec la necesita)
    return big_name, flat


def translate(name, mem, chunks):
    """devuelve el C de vurec.py o None si el programa no es traducible.

    Se corrige el contador de instrucciones: vurec usa `c - cycle`, pero las
    instrucciones DIV/SQRT hacen `cycle = c` y el conteo se queda corto.  Se
    lleva un contador local `ic` que se suma una sola vez al salir."""
    try:
        g = vurec.Gen(name, mem, chunks)
        code = g.generate()
    except vurec.Unsupported:
        return None
    code = code.replace('u32_ c = cycle; int hzr = -1;',
                        'u32_ c = cycle; u32_ ic = 0; int hzr = -1;')
    code = code.replace('c++; TRI(', 'c++; ic++; TRI(')
    code = code.replace('vu1_st.instr += c - cycle;', 'vu1_st.instr += ic;')
    return code


def checksum(mem):
    h = 0
    for pc in sorted(mem):
        lo, hi = mem[pc]
        h = ((h * 31) ^ lo) & 0xffffffff
        h = ((h * 31) ^ hi) & 0xffffffff
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--elf', default=os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46'))
    ap.add_argument('--code', default=os.path.join(ROOT, 'build', 'vu1bench', 'vu1code.inc'))
    ap.add_argument('--progs', default=os.path.join(ROOT, 'build', 'vu1bench', 'vu1prog.inc'))
    a = ap.parse_args()

    elf = a.elf
    if not os.path.exists(elf):
        elf = os.path.join(ROOT, 'build', 'psp_work', 'build', 'SLUS_pp.elf')
    e = Elf(elf)
    progs = vurec.load_programs(e)
    big_name, flat = build_flat(progs)
    flat_mem = {pc: w for pc, w in enumerate(flat)}
    flat_name = 'FLAT_' + big_name

    blobs = []          # (name, n, src, native)
    trans = []          # (name, mem, src, n)
    skipped = []

    for name, mem, chunks in progs:
        n = min(2048, max(mem) + 1)
        src = chunks[0][1]
        code = translate(name, mem, chunks)
        blobs.append((name, n, src, 1 if code else 0))
        if code:
            trans.append((name, mem, src, code))
        else:
            skipped.append(name)

    flat_code = translate(flat_name, flat_mem, [(0, FLAT_SRC, len(flat))])
    blobs.append((flat_name, len(flat), FLAT_SRC, 1 if flat_code else 0))
    if flat_code:
        trans.append((flat_name, flat_mem, FLAT_SRC, flat_code))
    else:
        skipped.append(flat_name)

    os.makedirs(os.path.dirname(a.code), exist_ok=True)
    with open(a.code, 'w') as f:
        f.write('/* generado por scripts/gen_vu1_code.py: microcodigo VU1 del juego */\n')
        for name, n, src, native in blobs:
            mem = next(m for nm, m, _c in progs if nm == name) if name != flat_name else flat_mem
            arr = name.replace('Vu1Code_', 'p').replace('FLAT_', 'pf_')
            f.write('static const uint32_t vu1_%s_w[] = {\n' % arr)
            for pc in range(n):
                lo, hi = mem.get(pc, (0, 0))
                f.write('0x%08x,0x%08x,' % (lo, hi))
                if pc % 4 == 3:
                    f.write('\n')
            f.write('\n};\n')
        f.write('\nstruct vu1_blob { const char *name; int n; const uint32_t *w;'
                ' uint32_t src; int native; };\n')
        f.write('static const struct vu1_blob vu1_blobs[] = {\n')
        for name, n, src, native in blobs:
            arr = name.replace('Vu1Code_', 'p').replace('FLAT_', 'pf_')
            f.write('  { "%s", %d, vu1_%s_w, 0x%06xu, %d },\n' % (name, n, arr, src, native))
        f.write('};\n')
        f.write('#define NVU1BLOBS %d\n' % len(blobs))

    with open(a.progs, 'w') as f:
        f.write('/* generated by upstream/tools/vurec.py via scripts/gen_vu1_code.py */\n')
        table = []
        for name, mem, src, code in trans:
            f.write(code + '\n')
            lo, hi = min(mem), max(mem)
            table.append('    { 0x%06x, vuprog_%06x, %d, %d, 0x%08xu, "%s" },'
                         % (src, src, lo, hi - lo + 1, checksum(mem), name))
        f.write('static struct vuprog { u32_ src; int (*fn)(int); int first, count; u32_ sum;'
                ' const char *name; int state, segs; u32_ seg_src[8]; int seg_n[8];'
                ' u32_ prof_us, prof_runs, prof_instr; int direct; } vuprogs[] = {\n')
        f.write('\n'.join(table) + '\n};\n')

    print('vu1bench: %d programas + kernel plano de %d instrucciones'
          % (len(progs), len(flat)))
    print('vu1bench: %d traducciones nativas, %d solo interprete: %s'
          % (len(trans), len(skipped), ', '.join(skipped) if skipped else '-'))
    print('vu1bench: escrito %s y %s' % (a.code, a.progs))


if __name__ == '__main__':
    main()
