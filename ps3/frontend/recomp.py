#!/usr/bin/env python3
"""Punto de entrada del recompilador del port (backend Allegrex de referencia).

Uso: python3 ps3/frontend/recomp.py <elf> <outdir> <hle_list>

Genera game.S, gamedata.S, gamedata.bin, gameorder_emitted.txt y
recomp_report.txt con el mismo formato que upstream r16. Se usa para
comprobar que la separacion frontend/backend no cambia la salida
(scripts/check_refactor.sh) y como frontend de los backends de PS3.
"""
import sys, os

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from frontend import load_hle
from layout import D_A, D_B, GP_NEW, SHADOW
from ps2elf import Elf
from recomp_allegrex import RecompAllegrex


def _default_gameorder():
    # repo/ps3/frontend/recomp.py -> repo/upstream/tools/pgo/gameorder.txt
    root = os.path.dirname(os.path.dirname(HERE))
    p = os.path.join(root, 'upstream', 'tools', 'pgo', 'gameorder.txt')
    return p if os.path.exists(p) else None


def main():
    if len(sys.argv) < 4:
        sys.stderr.write(__doc__)
        return 2
    elfp, outdir, hlelist = sys.argv[1], sys.argv[2], sys.argv[3]
    if 'GAMEORDER' not in os.environ:
        g = _default_gameorder()
        if g:
            os.environ['GAMEORDER'] = g
    hle = load_hle(hlelist)
    e = Elf(elfp)
    r = RecompAllegrex(e, hle)
    r.finish_decode()
    r.analyze()
    stats, stubs = r.emit(os.path.join(outdir, 'game.S'), os.path.join(outdir, 'gamedata.S'))
    with open(os.path.join(outdir, 'recomp_report.txt'), 'w') as fo:
        fo.write('stats %s\n' % dict(stats))
        if getattr(r, 'order_note', None):
            fo.write('ORDER %s\n' % r.order_note)
        fo.write('layout D_A=%08x D_B=%08x gp=%08x shadow=%08x\n' % (D_A, D_B, GP_NEW, SHADOW))
        for h in r.hwlog:
            fo.write('HW %s\n' % h)
        for h in r.warn:
            fo.write('WARN %s\n' % h)
        for nm, f in stubs:
            fo.write('STUB %-40s %08x %s\n' % (nm, f.a, 'hle' if f.hle else f.bad))
        for f in r.funcs:
            if not f.bad and not f.hle and (f.nI or f.rW or f.pW or f.nR):
                fo.write('WIDE %-40s pW=%x nI=%x rW=%x nR=%x\n' % (f.name, f.pW, f.nI, f.rW, f.nR))
    print(dict(stats))
    return 0


if __name__ == '__main__':
    sys.exit(main())
