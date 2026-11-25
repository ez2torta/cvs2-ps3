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

    # Imagen del guest: el ejecutable original con SOLO tilepatch de upstream
    # (los bucles de copia de tiles pasan a la llamada sceDmaDebug, que
    # plat/flnative.c implementa).  SLUS_pp.elf (wording + padpatch) no sirve:
    # cambia la tabla de teclas y los textos para PSP.
    elf = a.elf
    if not elf:
        orig = os.path.join(ROOT, 'upstream', 'fs', 'SLUS_202.46')
        tp = os.path.join(ROOT, 'build', 'SLUS_tp.elf')
        tool = os.path.join(ROOT, 'upstream', 'tools', 'tilepatch.py')
        if os.path.exists(tool) and os.path.exists(orig):
            import subprocess
            subprocess.check_call([sys.executable, tool, orig, tp], stdout=subprocess.DEVNULL)
            elf = tp
        else:
            elf = orig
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
    addrset = set(g.a for g in funcs)
    protos = []
    wrappers = []
    emitted = []               # (f, code)
    stubs = []                 # (f, reason)
    stats = {'total': len(funcs), 'hle': 0, 'bad': 0, 'emitted': 0,
             'stub_backend': 0, 'lines': 0, 'bytes': 0}

    for f in funcs:
        name = 'fn_%08x' % f.a
        protos.append('void %s(void);' % name)
        if f.name in ('AddIntcHandler', 'AddIntcHandler2'):
            code = ('void %s(void) { plat_set_intc((int)r[4], (uint32_t)r[5]); r[2] = r[4]; }\n' % name)
            emitted.append((f, code)); stats['emitted'] += 1; stats['lines'] += 1; stats['bytes'] += len(code)
            continue
        if f.name == 'RemoveIntcHandler':
            code = ('void %s(void) { if ((int)r[4] == 2) plat_set_intc(2, 0); r[2] = 0; }\n' % name)
            emitted.append((f, code)); stats['emitted'] += 1; stats['lines'] += 1; stats['bytes'] += len(code)
            continue
        if f.name == 'flPS2DmaAddQueue':
            code = ('void %s(void) { dma_add_queue((uint32_t)r[4], (uint32_t)r[5]); r[2] = 0; }\n' % name)
            emitted.append((f, code))
            stats['emitted'] += 1
            stats['lines'] += code.count('\n')
            stats['bytes'] += len(code)
            continue
        if f.hle:
            stats['hle'] += 1
            nm = f.cname or ('anon_%x' % f.a)
            wrappers.append('void %s(void) { plat_hle_call("%s", 0x%08x); }' % (name, nm, f.a))
            continue
        if f.bad:
            stats['bad'] += 1
            wrappers.append('void %s(void) { plat_unimpl(0x%08x); }' % (name, f.a))
            continue
        if f.name == 'flPS2DmaWait':
            code = ('void %s(void) { dma_flush(); wr32(0x45ed84u, 0); wr32(0x45edb4u, 0); r[2] = 1; }\n' % name)
            emitted.append((f, code))
            stats['emitted'] += 1
            stats['lines'] += code.count('\n')
            stats['bytes'] += len(code)
            continue
        nxt = f.end if f.end in addrset else 0
        try:
            code = backend_c.emit_function(f, name=name, static=False, fallthrough=nxt)
            emitted.append((f, code))
            stats['emitted'] += 1
            stats['lines'] += code.count('\n')
            stats['bytes'] += len(code)
        except backend_c.UnsupportedC as ex:
            stats['stub_backend'] += 1
            stubs.append((f.a, f.name, str(ex)))
            wrappers.append('void %s(void) { plat_unimpl(0x%08x); }' % (name, f.a))

    # prototipos
    with open(os.path.join(out, 'include', 'funcs.h'), 'w') as fo:
        fo.write('#ifndef CVS2_EMIT_FUNCS_H\n#define CVS2_EMIT_FUNCS_H\n')
        fo.write('#include "runtime.h"\n')
        for p in protos:
            fo.write(p + '\n')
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

    with open(os.path.join(out, 'src', 'dispatch.c'), 'w') as fo:
        fo.write('#include "runtime.h"\n#include "funcs.h"\n\n')
        fo.write('struct ent { uint32_t a; void (*fn)(void); };\n')
        fo.write('static const struct ent tab[] = {\n')
        for f in funcs:
            fo.write('  { 0x%08x, fn_%08x },\n' % (f.a, f.a))
        fo.write('};\n\n')
        fo.write('void guest_call(uint32_t a)\n{\n')
        fo.write('  static int depth;\n')
        fo.write('  guest_calls++;\n')
        fo.write('  if (plat_max_calls && guest_calls > plat_max_calls) plat_stop();\n')
        fo.write('  depth++;\n')
        fo.write('  if (depth > 3000) plat_deep(a, depth);\n')
        fo.write('  int lo = 0, hi = (int)(sizeof(tab)/sizeof(tab[0])) - 1;\n')
        fo.write('  while (lo <= hi) {\n')
        fo.write('    int m = (lo + hi) / 2;\n')
        fo.write('    if (tab[m].a == a) {\n')
        fo.write('      if (r[29] < 0x08000000ull || r[29] > 0x0a000000ull) plat_bad_sp(a);\n')
        fo.write('      { uint64_t sp0 = r[29]; tab[m].fn();\n')
        fo.write('        if (r[29] != sp0) plat_leak(a, sp0, r[29]); }\n')
        fo.write('      depth--;\n')
        fo.write('      if (r[29] < 0x08000000ull || r[29] > 0x0a000000ull) plat_bad_sp(a);\n')
        fo.write('      return; }\n')
        fo.write('    if (tab[m].a < a) lo = m + 1; else hi = m - 1;\n')
        fo.write('  }\n')
        fo.write('  depth--;\n')
        fo.write('  rt_unimpl(a);\n')
        fo.write('}\n')

    with open(os.path.join(out, 'src', 'runtime.c'), 'w') as fo:
        fo.write('#include "runtime.h"\n\n')
        fo.write('uint8_t *M;\nuint8_t *HW;\nuint8_t *SCRATCH;\nuint32_t plat_watch_addr;\nuint32_t plat_watch_size;\nint guest_fault;\nuint64_t guest_calls;\nuint64_t plat_max_calls;\n')
        fo.write('uint64_t r[32], rh[32], hi, lo, hi1, lo1;\n')
        fo.write('uint32_t fpr[32], facc[2], fcr31;\nint cc;\n')
        fo.write('__attribute__((weak)) void plat_hle_call(const char *n, uint32_t a) '
                 '{ (void)n; (void)a; r[2] = 0; }\n')
        fo.write('__attribute__((weak)) void plat_unimpl(uint32_t a) { (void)a; guest_fault = 1; }\n')
        fo.write('__attribute__((weak)) void plat_bad_sp(uint32_t a) { (void)a; }\n')
        fo.write('__attribute__((weak)) void plat_check_sp(uint32_t a) { (void)a; }\n')
        fo.write('__attribute__((weak)) void plat_sp_note(uint32_t a, uint64_t v) { (void)a; (void)v; }\n')
        fo.write('__attribute__((weak)) void plat_deep(uint32_t a, int d) { (void)a; (void)d; }\n')
        fo.write('__attribute__((weak)) void plat_leak(uint32_t a, uint64_t b, uint64_t c) { (void)a; (void)b; (void)c; }\n')
        fo.write('__attribute__((weak)) void plat_ret_pc(uint32_t p) { (void)p; }\n')
        fo.write('__attribute__((weak)) void plat_pc(uint32_t p) { (void)p; }\n')
        fo.write('__attribute__((weak)) void plat_stop(void) { }\n')
        fo.write('__attribute__((weak)) void plat_frame(void) { }\n')
        fo.write('void rt_unimpl(uint32_t a) { plat_unimpl(a); }\n')

    with open(os.path.join(out, 'src', 'main.c'), 'w') as fo:
        fo.write('/* solo para enlazar y medir el tamano del binario */\n')
        fo.write('__attribute__((weak)) int main(void) { return 0; }\n')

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
