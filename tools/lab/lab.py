#!/usr/bin/env python3
"""Laboratorio de interacciones de CvS2 (Naomi): lee un JSON de experimentos, corre el runner sin ventana
(build/gib/cvs2_w2c con CVS2_LAB=run) y escribe results.csv.  Ver docs/PLAN-LAB-INTERACCIONES.md.

    python3 tools/lab/lab.py run tools/lab/configs/kyo_cammy.json --out build/lab/kyo_cammy
    python3 tools/lab/summary.py build/lab/kyo_cammy/results.csv

Cada experimento es un trabajo del runner: un fork del combate ya vivo, los dos luchadores colocados a una distancia, y un
guion de inputs por jugador (notacion numpad, ver ps3/wasm_port/lab.inc.c).  El runner escribe una traza por frame; este
programa la analiza con labtrace.py.  Todo es determinista: la misma config da el mismo CSV (se guarda su hash)."""
import argparse
import concurrent.futures as cf
import csv
import hashlib
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import labtrace as T  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
BIN = os.path.join(ROOT, "build", "gib", "cvs2_w2c")
ROM = os.path.join(ROOT, "arcade", "SNKGD_SL.BIN")

COLUMNS = [
    "exp_id", "config_hash", "family", "experiment",
    "p1_char", "p1_groove", "p2_char", "p2_groove",
    "distance", "side", "p1_move", "p2_move", "offset",
    "winner", "outcome", "p1_result", "p2_result", "contact_frame",
    "p1_startup", "p1_active", "p1_recovery", "p2_startup",
    "advantage_p1", "advantage_p2", "dmg_p1_dealt", "dmg_p2_dealt", "stun_p1", "stun_p2", "knockdown_p1", "knockdown_p2", "p1_sp_frame", "p2_sp_frame",
    "p1_vit_end", "p2_vit_end", "p1_x_end", "p2_x_end",
]


def lead(n):
    return ".*%d " % n if n > 0 else ""


def expand(cfg):
    """config -> lista de trabajos {id, dist, frames, s1, s2, opts, meta}"""
    jobs = []
    lead_f = cfg.get("lead", 4)
    frames = cfg.get("frames", 100)
    m1, m2 = cfg["moves1"], cfg["moves2"]
    n = 0

    def add(fam, exp, dist, s1, s2, p1m, p2m, offset, frames_=None, opts=""):
        nonlocal n
        n += 1
        jobs.append({"id": "e%06d" % n, "dist": dist, "frames": frames_ or frames, "s1": s1, "s2": s2, "opts": opts,
                     "meta": {"family": fam, "experiment": exp, "distance": dist, "p1_move": p1m, "p2_move": p2m, "offset": offset,
                              "side": "p1_left"}})

    for ex in cfg["experiments"]:
        fam, name = ex["family"], ex.get("name", ex["family"])
        dists = ex["distances"] if isinstance(ex["distances"], list) else list(range(*ex["distances"]))
        if fam == "contest":
            # cada movimiento de P1 contra cada uno de P2; P2 empieza `offset` frames despues de P1 (puede ser negativo)
            for d in dists:
                for a in ex["moves1"]:
                    for b in ex["moves2"]:
                        for off in ex.get("offsets", [0]):
                            l1, l2 = lead_f + max(0, -off), lead_f + max(0, off)
                            add(fam, name, d, lead(l1) + m1[a], lead(l2) + m2[b], a, b, off)
        elif fam == "reach":
            # un movimiento de P1 contra un P2 que no hace nada ("stand") o que guarda ("block"), por distancia fina
            for d in dists:
                for a in ex["moves1"]:
                    for r in ex.get("p2", ["stand", "block"]):
                        s2 = {"stand": ".*%d" % frames, "block": "4*%d" % frames, "crouch_block": "1*%d" % frames}[r]
                        add(fam, name, d, lead(lead_f) + m1[a], s2, a, r, 0)
        elif fam == "pressure":
            # P2 ataca (con su cadena o especial) y P1 responde con cada opcion tras un retraso
            for d in dists:
                for a in ex["moves2"]:
                    for r in ex["responses1"]:
                        for dl in ex.get("delays", [0]):
                            add(fam, name, d, lead(lead_f + dl) + m1[r], lead(lead_f) + m2[a], r, a, dl)
        elif fam == "jd_sweep":
            # P2 ataca; P1 toca la palanca hacia atras (o el input dado) en cada frame de una ventana, para medir cual da guard,
            # JD o parry.  `tap` es el input de P1 (por defecto "4*1"); offsets = frames desde el inicio del ataque de P2
            for d in dists:
                for a in ex["moves2"]:
                    for off in ex["offsets"]:
                        tap = ex.get("tap", "4*60")
                        s1 = lead(lead_f + off) + tap if lead_f + off >= 0 else tap
                        add(fam, name, d, s1 + " .*60", lead(lead_f) + m2[a] + " .*60", ex.get("label", "tap"), a, off)
        elif fam == "guard_sweep":
            # al reves de jd_sweep: ataca P1 y P2 mantiene el input dado desde `offset` frames despues del inicio del ataque; mide la
            # ventana de la guardia normal (con P2 sin JD) o del JD/parry si P2 los tiene
            for d in dists:
                for a in ex["moves1"]:
                    for off in ex["offsets"]:
                        tap = ex.get("tap", "4*60")
                        s2 = lead(lead_f + off) + tap if lead_f + off >= 0 else tap
                        add(fam, name, d, lead(lead_f) + m1[a] + " .*60", s2 + " .*60", a, ex.get("label", "tap"), off)
        else:
            raise SystemExit("familia desconocida: %s" % fam)
    return jobs


def run_runner(cfg, jobs, outdir, par):
    os.makedirs(outdir, exist_ok=True)
    tdir = os.path.join(outdir, "traces")
    os.makedirs(tdir, exist_ok=True)
    jf = os.path.join(outdir, "jobs.tsv")
    with open(jf, "w") as f:
        for j in jobs:
            f.write("\t".join([j["id"], str(j["dist"]), str(j["frames"]), j["s1"], j["s2"], j["opts"]]) + "\n")
    env = dict(os.environ, CVS2_LAB="run", CVS2_LAB_JOBS=jf, CVS2_LAB_OUT=tdir, CVS2_LAB_PAR=str(par),
               CVS2_LAB_FORCE="%d:%d,%d:%d" % (cfg["p1"]["char"], cfg["p1"]["groove"], cfg["p2"]["char"], cfg["p2"]["groove"]))
    r = subprocess.run([BIN, ROM, "1"], env=env, capture_output=True, text=True, cwd=outdir)
    sys.stderr.write("".join(l + "\n" for l in r.stderr.splitlines() if l.startswith(("lab", "train"))))
    if r.returncode not in (0, 1):
        sys.exit("el runner fallo (rc=%d):\n%s" % (r.returncode, r.stderr[-2000:]))
    return tdir


def winner_of(s, rows):
    """quien gano el intercambio: quien causo danio primero. 'none' si nadie hizo danio (whiff, guardia, JD)."""
    d1, d2 = s["dmg_p1_dealt"], s["dmg_p2_dealt"]
    if d1 and d2:
        t1 = next((r["f"] for r in rows if r["p2_vit"] < rows[0]["p2_vit"]), 10 ** 9)
        t2 = next((r["f"] for r in rows if r["p1_vit"] < rows[0]["p1_vit"]), 10 ** 9)
        if abs(t1 - t2) <= 1:
            return "trade"
        return "p1" if t1 < t2 else "p2"
    if d1:
        return "p1"
    if d2:
        return "p2"
    return "none"


def outcome_of(s, win):
    r1, r2 = s["p1_result"], s["p2_result"]
    if win == "trade":
        return "trade"
    if win in ("p1", "p2"):
        loser_resp = r1 if win == "p1" else r2
        return "%s_%s" % (win, "counter" if loser_resp == "counter" else "hit")
    if r1 in ("blocked", "jd", "parry"):
        return "p1_" + r1
    if r2 in ("blocked", "jd", "parry"):
        return "p2_" + r2
    return "neutral"


def analyze_one(args):
    job, tdir, cfg, chash = args
    path = os.path.join(tdir, job["id"] + ".csv")
    rows = T.load(path)
    s = T.summarize(rows)
    win = winner_of(s, rows)
    m = job["meta"]
    row = {
        "exp_id": job["id"], "config_hash": chash, "family": m["family"], "experiment": m["experiment"],
        "p1_char": cfg["p1"].get("name", cfg["p1"]["char"]), "p1_groove": cfg["p1"]["groove"],
        "p2_char": cfg["p2"].get("name", cfg["p2"]["char"]), "p2_groove": cfg["p2"]["groove"],
        "distance": m["distance"], "side": m["side"], "p1_move": m["p1_move"], "p2_move": m["p2_move"], "offset": m["offset"],
        "winner": win, "outcome": outcome_of(s, win),
        "p1_result": s["p1_result"] or "", "p2_result": s["p2_result"] or "", "contact_frame": s["contact_frame"] if s["contact_frame"] is not None else "",
        "p1_startup": _n(s["p1_startup"]), "p1_active": _n(s["p1_active"]), "p1_recovery": _n(s["p1_recovery"]), "p2_startup": _n(s["p2_startup"]),
        "advantage_p1": _n(s["advantage_p1"]), "advantage_p2": _n(s["advantage_p2"]),
        "dmg_p1_dealt": s["dmg_p1_dealt"], "dmg_p2_dealt": s["dmg_p2_dealt"], "stun_p1": s["stun_p1"], "stun_p2": s["stun_p2"],
        "knockdown_p1": s["knockdown_p1"], "knockdown_p2": s["knockdown_p2"],
        "p1_sp_frame": _n(s["p1_sp_frame"]), "p2_sp_frame": _n(s["p2_sp_frame"]),
        "p1_vit_end": rows[-1]["p1_vit"], "p2_vit_end": rows[-1]["p2_vit"], "p1_x_end": rows[-1]["p1_x"], "p2_x_end": rows[-1]["p2_x"],
    }
    return row


def _n(v):
    return "" if v is None else v


def cmd_run(a):
    cfg = json.load(open(a.config))
    chash = hashlib.sha1(json.dumps(cfg, sort_keys=True).encode()).hexdigest()[:10]
    jobs = expand(cfg)
    print("%d experimentos (config %s)" % (len(jobs), chash))
    out = os.path.abspath(a.out)
    tdir = run_runner(cfg, jobs, out, a.par)
    rows = []
    work = [(j, tdir, cfg, chash) for j in jobs]
    with cf.ProcessPoolExecutor(max_workers=a.par) as ex:
        for r in ex.map(analyze_one, work, chunksize=64):
            rows.append(r)
    with open(os.path.join(out, "results.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=COLUMNS)
        w.writeheader()
        w.writerows(rows)
    with open(os.path.join(out, "config.json"), "w") as f:
        json.dump(cfg, f, indent=1)
    if not a.keep_traces:
        for j in jobs:
            try:
                os.remove(os.path.join(tdir, j["id"] + ".csv"))
            except OSError:
                pass
    print("results.csv: %d filas en %s" % (len(rows), out))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("config")
    r.add_argument("--out", required=True)
    r.add_argument("--par", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    r.add_argument("--keep-traces", action="store_true")
    r.set_defaults(fn=cmd_run)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
