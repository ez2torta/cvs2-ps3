#!/usr/bin/env python3
"""Un pantallazo de la vista de entrenamiento (franja de lectura, medidor, barra de ventaja y cajas) sobre el juego, hecho en x86 con el mismo
codigo de dibujo que la app de la PS3 (ps3/wasm_port/train_view.h), sin consola.

    python3 tools/lab/view.py tools/lab/configs/kyo_cammy.json --p1 5MK --dist 90 --frame 13 --out build/lab/view --dummy 2

--p1/--p2: nombre de un movimiento de la config (--p2 por omision no hace nada); --frame: frame (desde el inicio del guion) del pantallazo;
--dummy: 0 mando, 1 quieto, 2 guarda de pie, 3 guarda agachado (se aplica a P2)."""
import argparse, json, os, subprocess, sys, zlib, struct

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def ppm_to_png(src, dst, crop=None):
    d = open(src, "rb").read()
    parts = d.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    px = parts[3]
    y0, y1 = crop if crop else (0, h)
    raw = b"".join(b"\0" + px[y * w * 3:(y + 1) * w * 3] for y in range(y0, y1))
    def ch(t, b):
        c = struct.pack(">I", len(b)) + t + b
        return c + struct.pack(">I", zlib.crc32(t + b))
    open(dst, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, y1 - y0, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("config")
    ap.add_argument("--p1", required=True)
    ap.add_argument("--p2", default=None)
    ap.add_argument("--dist", type=int, default=90)
    ap.add_argument("--frame", type=int, default=13)
    ap.add_argument("--dummy", type=int, default=0)
    ap.add_argument("--out", required=True)
    ap.add_argument("--name", default="view")
    a = ap.parse_args()
    cfg = json.load(open(a.config))
    out = os.path.abspath(a.out)
    os.makedirs(os.path.join(out, "traces"), exist_ok=True)
    s1 = ".*4 " + cfg["moves1"][a.p1]
    s2 = (".*4 " + cfg["moves2"][a.p2]) if a.p2 else ".*200"
    frames = a.frame + 10
    open(os.path.join(out, "jobs.tsv"), "w").write("\t".join([a.name, str(a.dist), str(frames), s1, s2, "view=%d" % a.frame]) + "\n")
    env = dict(os.environ, CVS2_LAB="run", CVS2_LAB_JOBS=os.path.join(out, "jobs.tsv"), CVS2_LAB_OUT=os.path.join(out, "traces"), CVS2_LAB_PAR="1",
               CVS2_LAB_FORCE="%d:%d,%d:%d" % (cfg["p1"]["char"], cfg["p1"]["groove"], cfg["p2"]["char"], cfg["p2"]["groove"]), CVS2_TRAIN_DUMMY=str(a.dummy))
    r = subprocess.run([os.path.join(ROOT, "build", "gib", "cvs2_w2c"), os.path.join(ROOT, "arcade", "SNKGD_SL.BIN"), "1"], env=env, capture_output=True, text=True, cwd=out)
    ppm = os.path.join(out, "traces", a.name + "_view.ppm")
    if not os.path.exists(ppm):
        sys.exit("no salio el pantallazo:\n" + r.stderr[-1500:])
    png = os.path.join(out, a.name + ".png")
    ppm_to_png(ppm, png)
    os.remove(ppm)
    print(png)


if __name__ == "__main__":
    main()
