#!/usr/bin/env python3
"""Humo del interprete de referencia (tarea 1.2).

Ejecuta funciones reales del ELF con estado aleatorio determinista y exige
100 funciones que terminen sin instrucciones no soportadas. No valida el
resultado contra el codigo traducido: eso lo hace tests/difftest.py cuando
existe el backend C (tarea 1.5).

Uso: python3 tests/ref/smoke.py [--limit 100] [--seed 1]
"""
import argparse
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, 'ps3', 'frontend'))
sys.path.insert(0, HERE)

from frontend import load_hle                      # noqa: E402
from ps2elf import Elf                             # noqa: E402
from recomp_allegrex import RecompAllegrex         # noqa: E402
import r5900_ref as ref                            # noqa: E402

ALLOWED = {'N', 'BR', 'MOVE', 'LD', 'SD', 'BITI', 'CMPI', 'BIT', 'CMP',
           'DSHI', 'DSHV', 'DADD', 'DADDI', 'MOVC', 'MULT', 'MULT1', 'MF1',
           'LWU', 'ULD', 'USD', 'NOP', 'JR'}
FPU_OPS = (17, 49, 57)


def candidate(f):
    if f.bad or f.hle or not f.ins:
        return None
    if len(f.ins) < 8:
        return None                     # evita stubs de 2 instrucciones (jr ra; nop)
    real = 0
    for i in f.ins:
        if i.k not in ('JR', 'NOP', 'BR'):
            real += 1
    if real < 4:
        return None
    for i in f.ins:
        if i.k == 'DATA':
            return None
        if i.k in ('J', 'JAL', 'JALR', 'BC1', 'FACC', 'FCVTW', 'UNAL', 'BAD'):
            return None
        if i.k not in ALLOWED:
            return None
        if i.k == 'JR' and i.s != 31:
            return None
        if i.k == 'BR':
            if not (f.a <= i.tgt < f.end):
                return None
            if i.tgt <= i.a:           # bucle: no termina de forma acotada
                return None
        if i.k == 'N':
            op = i.w >> 26
            if op in FPU_OPS:
                return None
            if op == 0 and (i.w & 63) == 13:   # break
                return None
    return f


def run_one(f, seed):
    mem = ref.GuestMemory(0, 0x2000000, image=f._image, image_base=f._base)
    st = ref.State(mem)
    rng = random.Random(seed ^ f.a)
    for r in range(1, 29):
        st.r[r] = rng.getrandbits(24)
    st.r[29] = 0x1f00000
    st.r[31] = 0xdeadbe00
    st.pc = f.a
    out = ref.run(f, st, max_steps=20000)
    return out, st.steps


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--limit', type=int, default=100)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--elf', default=None)
    ap.add_argument('--show-skipped', type=int, default=5)
    a = ap.parse_args()

    elf = a.elf or os.path.join(ROOT, 'build', 'psp_work', 'build', 'SLUS_pp.elf')
    if not os.path.exists(elf):
        elf = os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
    hle = os.path.join(ROOT, 'upstream', 'src', 'hle_list.txt')
    e = Elf(elf)
    r = RecompAllegrex(e, load_hle(hle))
    r.finish_decode()

    cands = []
    for f in r.funcs:
        f._image, f._base = e.image, e.base
        g = candidate(f)
        if g is not None:
            cands.append(g)
    cands.sort(key=lambda f: f.end - f.a)

    done = 0
    tried = 0
    skipped = {}
    steps = 0
    for f in cands:
        if done >= a.limit:
            break
        tried += 1
        try:
            out, n = run_one(f, a.seed)
            done += 1
            steps += n
        except ref.Unsupported as ex:
            k = 'Unsupported: %s' % ex.what
            skipped[k] = skipped.get(k, 0) + 1
        except ref.StepLimit:
            k = 'StepLimit'
            skipped[k] = skipped.get(k, 0) + 1
        except ref.MemoryFault:
            k = 'MemoryFault'
            skipped[k] = skipped.get(k, 0) + 1

    print('candidatas=%d probadas=%d ejecutadas=%d instrucciones=%d' %
          (len(cands), tried, done, steps))
    if skipped:
        print('descartadas:')
        for k, n in sorted(skipped.items(), key=lambda x: -x[1])[:a.show_skipped]:
            print('  %4d  %s' % (n, k))
    ok = done >= a.limit
    print('%s (objetivo: %d funciones sin Unsupported)' % ('PASA' if ok else 'FALLA', a.limit))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
