#!/usr/bin/env python3
"""Fase 0: inventario del recompilador de upstream (read-only).

Uso:  python3 -I tools/phase0/inventory.py <ruta-upstream> [salida.md]
  <ruta-upstream>: carpeta con tools/recomp.py, src/hle_list.txt y fs/SLUS_202.46 (build de PSP de cvs2src).

No modifica upstream. Importa recomp.py solo para reutilizar su decodificador.
"""
import sys, os, importlib.util, collections

if len(sys.argv) < 2:
    sys.exit(__doc__)
T = os.path.abspath(sys.argv[1])
out = sys.argv[2] if len(sys.argv) > 2 else None
sys.path.insert(0, os.path.join(T, 'tools'))      # recomp.py hace 'from ps2elf import Elf'
spec = importlib.util.spec_from_file_location('recomp', os.path.join(T, 'tools/recomp.py'))
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)

hle = [l.split()[0] for l in open(os.path.join(T, 'src/hle_list.txt')) if l.strip() and not l.startswith('#')]
e = m.Elf(os.path.join(T, 'fs/SLUS_202.46'))
r = m.Recomp(e, hle)
r.finish_decode()

kinds = collections.Counter(); opmaj = collections.Counter()
n_ok = n_hle = n_bad = ins_ok = 0
bad_names = []; bad_ops = collections.Counter()
for f in r.funcs:
    if f.hle:
        n_hle += 1; continue
    if f.bad:
        n_bad += 1; bad_names.append((f.name, f.bad))
        for i in f.ins:
            op = i.w >> 26
            bad_ops[(op, (i.w & 63) if op in (0, 28, 17, 18) else None)] += 1
        continue
    n_ok += 1
    for i in f.ins:
        ins_ok += 1; kinds[i.k] += 1; opmaj[i.w >> 26] += 1

lines = []
P = lines.append
P('# Inventario del recompilador (generado)\n')
P('Entrada: `%s`  ' % os.path.join(T, 'fs/SLUS_202.46'))
P('Base 0x%x, filesz 0x%x, memsz 0x%x, CODE_END 0x%x, SPLIT 0x%x\n' % (e.base, e.filesz, e.memsz, m.CODE_END, m.SPLIT))
P('| Funciones | Cantidad |\n|---|---|')
P('| total | %d |\n| recompiladas | %d |\n| HLE (reemplazadas por código nativo) | %d |\n| no traducibles (stub) | %d |' % (len(r.funcs), n_ok, n_hle, n_bad))
P('\nInstrucciones en funciones recompiladas: %d\n' % ins_ok)
P('## Clases de instrucción (`i.k` del decodificador de upstream)\n\n| clase | n | % |\n|---|---|---|')
for k, v in kinds.most_common():
    P('| %s | %d | %.2f |' % (k, v, 100.0 * v / ins_ok))
P('\n## Opcode mayor (6 bits altos)\n\n| op | n |\n|---|---|')
for k, v in opmaj.most_common():
    P('| 0x%02x | %d |' % (k, v))
P('\n## Funciones que upstream no traduce (stub)\n')
P('Operaciones más frecuentes en ellas (op, fn): ' + ', '.join('(0x%x,%s):%d' % (a, ('%d' % b) if b is not None else '-', v) for (a, b), v in bad_ops.most_common(12)))
P('\n```')
for n, w in bad_names:
    P('%-40s %s' % (n, w))
P('```')
txt = '\n'.join(lines) + '\n'
if out:
    open(out, 'w').write(txt)
else:
    sys.stdout.write(txt)
