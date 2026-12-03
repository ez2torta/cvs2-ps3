#!/usr/bin/env python3
"""Lee un cvs2_rsx.txt de la PS3 y dice si hubo stages sin texturas, memoria que crece o parones.

uso: python3 tools/stage_check.py cvs2_rsx.txt [referencia.csv]

Para las lineas rdx hace falta debug.txt en USRDIR (una cada 600 frames). La referencia se elige sola:
docs/data/stage_tex_ref_x86_gputl.csv si el log dice que los modelos 3D van en el RSX, si no stage_tex_ref_x86.csv
(el demo en x86 sin entrada). Solo vale para el demo sin tocar nada: sin autoplay
(Opciones -> "Pasar solas las pantallas iniciales" apagado), sin sesion de entrenamiento y sin pulsar el mando; si no, los
frames no coinciden y la comparacion fmt1 no significa nada (la memoria, los parones y los avisos si valen siempre).
Plan: docs/PLAN-CAUSA-TEXTURAS-STAGE.md.
"""
import csv
import re
import sys
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / "docs" / "data"
REF, REF_GPU = DATA / "stage_tex_ref_x86.csv", DATA / "stage_tex_ref_x86_gputl.csv"   # sin y con modelos 3D en el RSX
FMT1_REF_MIN = 40   # el x86 tiene al menos tantas texturas de 16 bits: un stage 3D cargado
FMT1_PS3_MAX = 10   # y la PS3 casi ninguna: el stage salio blanco


def load_ref(path):
    rows = [r for r in csv.reader(l for l in open(path) if not l.startswith("#"))]
    head = rows[0]
    return {int(r[0]): dict(zip(head, map(int, r))) for r in rows[1:]}


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    log = open(sys.argv[1], errors="replace").read().splitlines()
    gpu = any(l.startswith("modelos 3D en el RSX") for l in log)
    ref_path = Path(sys.argv[2]) if len(sys.argv) > 2 else REF_GPU if gpu else REF
    print(f"referencia: {ref_path.name}" + (" (el log dice: modelos 3D en el RSX)" if gpu and len(sys.argv) <= 2 else ""))
    ref = load_ref(ref_path)
    frame, mems, grows, slow, nomem, rom_mb, rdx = 0, [], 0, [], [], 0.0, []
    for line in log:
        m = re.match(r"frames (\d+): ([\d.]+) fps \| repetidos \d+ \| juego ([\d.]+) ms", line)
        if m:
            frame = int(m[1])
            if float(m[3]) > 50:
                slow.append((frame, float(m[2]), float(m[3])))
        m = re.match(r"memoria wasm: ([\d.]+) MB, crecimientos rechazados (\d+)", line)
        if m:
            mems.append((frame, float(m[1])))
            grows = max(grows, int(m[2]))
        m = re.match(r"rom: \d+ lecturas, ([\d.]+) MB", line)
        if m:
            rom_mb += float(m[1])
        if re.search(r"no memory|not drawn|sin memoria", line, re.I):
            nomem.append((frame, line.strip()))
        m = re.match(r"rdx: f=(\d+) .* fmt=([\d,]+)", line)
        if m:
            rdx.append((int(m[1]), [int(x) for x in m[2].split(",")]))

    print(f"ultimo bloque: frame {frame}; lecturas de ROM: {rom_mb:.1f} MB en total")
    if mems:
        lo, hi = min(m for _, m in mems), max(m for _, m in mems)
        print(f"memoria wasm: {lo:.1f} a {hi:.1f} MB; crecimientos rechazados {grows}"
              + ("  <-- CRECE" if hi > lo else "  (plana: bien)")
              + ("  <-- EL JUEGO PIDIO MAS MEMORIA Y NO LA HUBO" if grows else ""))
    print(f"bloques lentos (juego > 50 ms): {len(slow)}")
    for f, fps, ms in slow[:10]:
        print(f"  frame {f}: {fps} fps, juego {ms} ms")
    print(f"avisos de memoria del juego: {len(nomem)}")
    for f, l in nomem[:10]:
        print(f"  frame {f}: {l}")
    if not rdx:
        print("sin lineas rdx: pon debug.txt en USRDIR para comparar texturas")
        return
    bad = 0
    print("texturas de 16 bits (fmt1), PS3 frente a x86:")
    for f, fm in rdx:
        near = min(ref, key=lambda k: abs(k - f))
        r = ref[near]["fmt1"] if abs(near - f) <= 300 else None
        flag = ""
        if r is not None and r >= FMT1_REF_MIN and fm[1] <= FMT1_PS3_MAX:
            flag, bad = "  <-- STAGE SIN TEXTURAS", bad + 1
        print(f"  frame {f:6}: PS3 {fm[1]:4}  x86 {'-' if r is None else r:>4}{flag}")
    print("resultado:", "stages blancos en %d lineas" % bad if bad else "ningun stage sin texturas")


if __name__ == "__main__":
    main()
