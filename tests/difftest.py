#!/usr/bin/env python3
"""Difftest interprete de referencia <-> backend C (tareas 1.2 y 1.5).

Para cada funcion candidata:
  1. emite C con ps3/backend_c.py,
  2. lo compila y ejecuta con N estados deterministas (splitmix64),
  3. ejecuta el mismo estado en el interprete de tests/ref/r5900_ref.py,
  4. compara registros, HI/LO y el diario de escrituras de memoria.

El binario C se compila dentro de Docker con scripts/dk (gcc x86), igual
que el resto de pruebas del repo.

Uso: python3 tests/difftest.py [--limit 100] [--states 20] [--seed 1]
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'ps3', 'frontend'))
sys.path.insert(0, os.path.join(ROOT, 'ps3'))
sys.path.insert(0, os.path.join(HERE, 'ref'))

from frontend import load_hle                      # noqa: E402
from ps2elf import Elf                             # noqa: E402
from recomp_allegrex import RecompAllegrex         # noqa: E402
import backend_c                                   # noqa: E402
import r5900_ref as ref                            # noqa: E402
import smoke                                       # noqa: E402

MASK64 = ref.MASK64
C1 = 0x9E3779B97F4A7C15
C2 = 0xBF58476D1CE4E5B9
C3 = 0x94D049BB133111EB
C4 = 0xD1B54A32D192ED03
MEMSZ = 0x200000


def smix(s):
    s = (s + C1) & MASK64
    z = s
    z = ((z ^ (z >> 30)) * C2) & MASK64
    z = ((z ^ (z >> 27)) * C3) & MASK64
    return s, (z ^ (z >> 31)) & MASK64


def state_seed(base, addr, k):
    s = (base ^ ((addr * C2) & MASK64) ^ ((k * C4) & MASK64)) & MASK64
    return smix(s)[1]


def mem_pattern():
    return bytes(((i * 2654435761) >> 13) & 0xff for i in range(MEMSZ))


RUNNER = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "c_runtime.h"

uint8_t *M; int mem_bad; int jov; int jcount;
uint32_t jaddr[8192]; uint32_t jval_lo[8192]; uint32_t jval_hi[8192]; uint8_t jsz[8192];
uint64_t r[32], rh[32], hi, lo, hi1, lo1;
uint32_t fpr[32], facc[2], fcr31;
int cc;

static inline void setreg(int n, uint64_t v)
{
    if (!n) return;
    r[n] = v;
    rh[n] = (uint64_t)((int64_t)v >> 63);
}

@FN@

static uint64_t smix(uint64_t *s)
{
    uint64_t z;
    *s += 0x9E3779B97F4A7C15ULL;
    z = *s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static uint64_t state_seed(uint64_t base, uint32_t addr, int k)
{
    uint64_t s = base ^ ((uint64_t)addr * 0xBF58476D1CE4E5B9ULL) ^ ((uint64_t)k * 0xD1B54A32D192ED03ULL);
    return smix(&s);
}

static void set_state(uint64_t seed)
{
    uint64_t s = seed;
    for (int i = 0; i < 32; i++) r[i] = rh[i] = 0;
    for (int i = 1; i < 29; i++) r[i] = smix(&s) & 0xfffffULL;
    r[29] = 0x100000ULL;
    r[31] = 0xdeadbe00ULL;
    hi = lo = hi1 = lo1 = 0;
}

static void dump(void)
{
    printf("S");
    for (int i = 1; i < 32; i++) printf(" %016llx", (unsigned long long)r[i]);
    printf(" %016llx %016llx %016llx %016llx %d\n",
           (unsigned long long)hi, (unsigned long long)lo,
           (unsigned long long)hi1, (unsigned long long)lo1, jcount);
    for (int j = 0; j < jcount; j++) {
        uint64_t v = ((uint64_t)jval_hi[j] << 32) | jval_lo[j];
        printf("W %08x %u %016llx\n", jaddr[j], (unsigned)jsz[j], (unsigned long long)v);
    }
}

int main(int argc, char **argv)
{
    static uint8_t mem[MEMSZ];
    uint64_t base;
    int n, i;
    if (argc < 3) return 2;
    base = strtoull(argv[1], NULL, 0);
    n = atoi(argv[2]);
    for (i = 0; i < (int)MEMSZ; i++) mem[i] = (uint8_t)(((uint32_t)i * 2654435761u) >> 13);
    M = mem;
    for (i = 0; i < n; i++) {
        set_state(state_seed(base, (uint32_t)0x@ADDR@, i));
        jcount = 0; jov = 0; mem_bad = 0;
        run();
        if (mem_bad) { printf("BADMEM\n"); return 3; }
        if (jov)    { printf("JOV\n"); return 4; }
        dump();
    }
    return 0;
}
'''


def build_source(f, code):
    return (RUNNER.replace('@FN@', code)
                  .replace('@ADDR@', '%08x' % f.a))


def c_final_lines(txt):
    blocks = []
    cur = None
    for line in txt.splitlines():
        if line.startswith('S '):
            if cur is not None:
                blocks.append(cur)
            cur = [line]
        elif line.startswith('W ') and cur is not None:
            cur.append(line)
    if cur is not None:
        blocks.append(cur)
    return blocks


def py_lines(f, seed, states, mem):
    out = []
    for k in range(states):
        st = ref.State(mem)
        s = state_seed(seed, f.a, k)
        for r in range(1, 29):
            s, v = smix(s)
            st.r[r] = v & 0xfffff
        st.r[29] = 0x100000
        st.r[31] = 0xdeadbe00
        st.mem.log.clear()
        ref.run(f, st, max_steps=20000)
        st.r[0] = 0
        line = ['S'] + ['%016x' % st.r[i] for i in range(1, 32)]
        line += ['%016x' % st.hi, '%016x' % st.lo, '%016x' % st.hi1, '%016x' % st.lo1,
                 '%d' % len(st.mem.log)]
        out.append([' '.join(line)])
        for a, sz, v in st.mem.log:
            out[-1].append('W %08x %d %016x' % (a, sz, v))
    return out


def run_one(f, code, states, seed, dk, keep):
    d = os.path.join(ROOT, 'build', 'difftest', 'fn_%08x' % f.a)
    os.makedirs(d, exist_ok=True)
    src = os.path.join(d, 't.c')
    with open(src, 'w') as fo:
        fo.write(build_source(f, code))
    rel = os.path.relpath(d, ROOT)
    cmd = "%s gcc -O1 -std=gnu99 -Wall -Wno-unused-function -I tests/ref -o %s/run %s/t.c && %s/run %d %d" % (
        dk, rel, rel, rel, seed, states)
    p = subprocess.run(['sh', '-c', cmd], cwd=ROOT, capture_output=True, text=True)
    if p.returncode == 3:
        return 'skip', 'BADMEM (fuera de MEMSZ)'
    if p.returncode == 4:
        return 'skip', 'diario de escrituras lleno'
    if p.returncode != 0:
        return 'fail', 'compilacion/ejecucion:\n' + (p.stderr or p.stdout)[-2000:]
    cblocks = c_final_lines(p.stdout)
    mem = ref.GuestMemory(0, MEMSZ)
    mem.m[:] = mem_pattern()
    try:
        pblocks = py_lines(f, seed, states, mem)
    except ref.MemoryFault as e:
        return 'skip', 'MemoryFault: %s' % e
    except ref.Unsupported as e:
        return 'fail', 'Unsupported: %s' % e
    except ref.StepLimit as e:
        return 'fail', 'StepLimit: %s' % e
    if len(cblocks) != len(pblocks):
        return 'fail', 'estados C=%d Python=%d' % (len(cblocks), len(pblocks))
    for k, (a, b) in enumerate(zip(cblocks, pblocks)):
        if a != b:
            for la, lb in zip(a, b):
                if la != lb:
                    return 'fail', 'estado %d:\n  C : %s\n  py: %s' % (k, la, lb)
            return 'fail', 'estado %d: distinto numero de lineas' % k
    if not keep:
        pass
    return 'ok', ''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--limit', type=int, default=100)
    ap.add_argument('--states', type=int, default=20)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--elf', default=None)
    ap.add_argument('--keep', action='store_true')
    ap.add_argument('--addr', type=lambda x: int(x, 0), default=None, help='solo esta funcion')
    a = ap.parse_args()

    elf = a.elf or os.path.join(ROOT, 'build', 'psp_work', 'build', 'SLUS_pp.elf')
    if not os.path.exists(elf):
        elf = os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
    e = Elf(elf)
    r = RecompAllegrex(e, load_hle(os.path.join(ROOT, 'upstream', 'src', 'hle_list.txt')))
    r.finish_decode()

    dk = os.path.join(ROOT, 'scripts', 'dk')
    ok = skipped = failed = 0
    reasons = {}
    cands = []
    for f in r.funcs:
        f._image, f._base = e.image, e.base
        if a.addr is not None and f.a != a.addr:
            continue
        g = smoke.candidate(f)
        if g is not None:
            cands.append(g)
    cands.sort(key=lambda f: f.end - f.a)

    for f in cands:
        if ok >= a.limit:
            break
        try:
            code = backend_c.emit_function(f)
        except backend_c.UnsupportedC as ex:
            reasons['emision: %s' % ex] = reasons.get('emision: %s' % ex, 0) + 1
            skipped += 1
            continue
        res, msg = run_one(f, code, a.states, a.seed, dk, a.keep)
        if res == 'ok':
            ok += 1
            if ok % 10 == 0:
                print('  ... %d funciones ok' % ok)
        elif res == 'skip':
            skipped += 1
            reasons['skip: %s' % msg] = reasons.get('skip: %s' % msg, 0) + 1
        else:
            failed += 1
            print('FALLA %s (%08x)\n%s' % (f.name, f.a, msg))
            if failed >= 3:
                break

    print('ok=%d fallos=%d descartadas=%d (estados=%d)' % (ok, failed, skipped, a.states))
    for k, n in sorted(reasons.items(), key=lambda x: -x[1])[:8]:
        print('  %4d  %s' % (n, k))
    good = failed == 0 and ok >= a.limit
    print('PASA' if good else 'FALLA')
    return 0 if good else 1


if __name__ == '__main__':
    sys.exit(main())
