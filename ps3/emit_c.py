#!/usr/bin/env python3
"""Emision completa en C (tarea 1.6).

Genera:
  <out>/include/runtime.h     copia de ps3/emit/runtime.h
  <out>/include/funcs.h       prototipos de las 13 902 funciones
  <out>/src/fn_XXX.c          ~100 archivos con el codigo traducido
  <out>/src/hle.c             envoltorios de HLE/stubs
  <out>/src/dispatch.c        guest_call(addr) por busqueda binaria
  <out>/src/runtime.c         globals y rt_unimpl
  <out>/Makefile              compilacion en paralelo

Las funciones que el backend C no sabe emitir se sustituyen por un stub
`rt_unimpl(addr)` y se cuentan en el informe; asi el programa completo
compila y el informe dice exactamente que falta.

Uso: python3 ps3/emit_c.py [--out build/emit_c] [--files 100]
"""
import argparse
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, 'ps3', 'frontend'))
sys.path.insert(0, os.path.join(ROOT, 'ps3'))

from frontend import load_hle                      # noqa: E402
from ps2elf import Elf                             # noqa: E402
from recomp_allegrex import RecompAllegrex         # noqa: E402
import backend_c                                   # noqa: E402


MAKEFILE = '''# generado por ps3/emit_c.py
CC ?= gcc
CFLAGS ?= -O1 -std=gnu99 -fno-strict-aliasing -Iinclude \\
          -Wno-unused-variable -Wno-unused-label -Wno-unused-function \\
          -Wno-unused-but-set-variable -Wno-missing-field-initializers
SRC := $(wildcard src/*.c)
OBJ := $(SRC:.c=.o)
all: $(OBJ)
game: $(OBJ)
\t$(CC) $(CFLAGS) -o game $(OBJ) -lm
%.o: %.c include/runtime.h include/funcs.h
\t$(CC) $(CFLAGS) -c $< -o $@
clean:
\trm -f $(OBJ) game
.PHONY: all game clean
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'emit_c'))
    ap.add_argument('--files', type=int, default=100)
    ap.add_argument('--elf', default=None)
    ap.add_argument('--hle', default=None)
    a = ap.parse_args()

    elf = a.elf or os.path.join(ROOT, 'build', 'psp_work', 'build', 'SLUS_pp.elf')
    if not os.path.exists(elf):
        elf = os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
    hle_list = a.hle or os.path.join(ROOT, 'upstream', 'src', 'hle_list.txt')
    e = Elf(elf)
    r = RecompAllegrex(e, load_hle(hle_list))
    r.finish_decode()

    out = a.out
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(os.path.join(out, 'src'))
    os.makedirs(os.path.join(out, 'include'))
    shutil.copyfile(os.path.join(ROOT, 'ps3', 'emit', 'runtime.h'),
                    os.path.join(out, 'include', 'runtime.h'))

    funcs = sorted(r.funcs, key=lambda f: f.a)
    protos = []
    wrappers = []
    hle_extern = set()
    emitted = []               # (f, code)
    stubs = []                 # (f, reason)
    stats = {'total': len(funcs), 'hle': 0, 'bad': 0, 'emitted': 0,
             'stub_backend': 0, 'lines': 0, 'bytes': 0}

    for f in funcs:
        name = 'fn_%08x' % f.a
        protos.append('void %s(void);' % name)
        if f.hle:
            stats['hle'] += 1
            nm = f.cname or ('anon_%x' % f.a)
            hle_extern.add(nm)
            wrappers.append('void %s(void) { hle_%s(); }' % (name, nm))
            continue
        if f.bad:
            stats['bad'] += 1
            wrappers.append('void %s(void) { rt_unimpl(0x%08x); }' % (name, f.a))
            continue
        try:
            code = backend_c.emit_function(f, name=name, static=False)
            emitted.append((f, code))
            stats['emitted'] += 1
            stats['lines'] += code.count('\n')
            stats['bytes'] += len(code)
        except backend_c.UnsupportedC as ex:
            stats['stub_backend'] += 1
            stubs.append((f.a, f.name, str(ex)))
            wrappers.append('void %s(void) { rt_unimpl(0x%08x); }' % (name, f.a))

    # prototipos
    with open(os.path.join(out, 'include', 'funcs.h'), 'w') as fo:
        fo.write('#ifndef CVS2_EMIT_FUNCS_H\n#define CVS2_EMIT_FUNCS_H\n')
        fo.write('#include "runtime.h"\n')
        for p in protos:
            fo.write(p + '\n')
        for nm in sorted(hle_extern):
            fo.write('extern void hle_%s(void);\n' % nm)
        fo.write('#endif\n')

    # cuerpos, repartidos en ~files archivos contiguos
    files = max(1, a.files)
    per = (len(emitted) + files - 1) // files if emitted else 1
    nfiles = 0
    for i in range(0, len(emitted), per):
        nfiles += 1
        with open(os.path.join(out, 'src', 'fn_%03d.c' % nfiles), 'w') as fo:
            fo.write('#include "runtime.h"\n#include "funcs.h"\n\n')
            for f, code in emitted[i:i + per]:
                fo.write(code + '\n')

    with open(os.path.join(out, 'src', 'hle.c'), 'w') as fo:
        fo.write('#include "runtime.h"\n#include "funcs.h"\n\n')
        for line in wrappers:
            fo.write(line + '\n')

    with open(os.path.join(out, 'src', 'hle_stubs.c'), 'w') as fo:
        fo.write('/* stubs de enlace para medir el tamano del binario (tarea 1.7\n'
                 ' * sustituye esto por las implementaciones de src/*.c) */\n')
        for nm in sorted(hle_extern):
            fo.write('void hle_%s(void) {}\n' % nm)

    with open(os.path.join(out, 'src', 'dispatch.c'), 'w') as fo:
        fo.write('#include "runtime.h"\n#include "funcs.h"\n\n')
        fo.write('struct ent { uint32_t a; void (*fn)(void); };\n')
        fo.write('static const struct ent tab[] = {\n')
        for f in funcs:
            fo.write('  { 0x%08x, fn_%08x },\n' % (f.a, f.a))
        fo.write('};\n\n')
        fo.write('void guest_call(uint32_t a)\n{\n')
        fo.write('  int lo = 0, hi = (int)(sizeof(tab)/sizeof(tab[0])) - 1;\n')
        fo.write('  while (lo <= hi) {\n')
        fo.write('    int m = (lo + hi) / 2;\n')
        fo.write('    if (tab[m].a == a) { tab[m].fn(); return; }\n')
        fo.write('    if (tab[m].a < a) lo = m + 1; else hi = m - 1;\n')
        fo.write('  }\n')
        fo.write('  rt_unimpl(a);\n')
        fo.write('}\n')

    with open(os.path.join(out, 'src', 'runtime.c'), 'w') as fo:
        fo.write('#include "runtime.h"\n\n')
        fo.write('uint8_t *M;\nint guest_fault;\n')
        fo.write('uint64_t r[32], hi, lo, hi1, lo1;\n')
        fo.write('uint32_t fpr[32], facc[2], fcr31;\nint cc;\n')
        fo.write('void rt_unimpl(uint32_t a) { (void)a; guest_fault = 1; }\n')

    with open(os.path.join(out, 'src', 'main.c'), 'w') as fo:
        fo.write('/* solo para enlazar y medir el tamano del binario */\n')
        fo.write('int main(void) { return 0; }\n')

    with open(os.path.join(out, 'Makefile'), 'w') as fo:
        fo.write(MAKEFILE)
    with open(os.path.join(out, 'report.txt'), 'w') as fo:
        fo.write('total %(total)d hle %(hle)d bad %(bad)d emitted %(emitted)d '
                 'stub_backend %(stub_backend)d lines %(lines)d bytes %(bytes)d\n' % stats)
        for addr, name, why in stubs:
            fo.write('STUB %08x %-40s %s\n' % (addr, name, why))
    with open(os.path.join(out, 'report.json'), 'w') as fo:
        json.dump({'stats': stats, 'files': nfiles,
                   'stubs': [{'addr': a, 'name': n, 'why': w} for a, n, w in stubs]},
                  fo, indent=1)

    print('total=%d hle=%d bad=%d emitidas=%d stubs_backend=%d archivos=%d lineas=%d bytes=%d' %
          (stats['total'], stats['hle'], stats['bad'], stats['emitted'],
           stats['stub_backend'], nfiles, stats['lines'], stats['bytes']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
