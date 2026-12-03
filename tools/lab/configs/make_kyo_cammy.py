#!/usr/bin/env python3
"""Genera kyo_cammy.json (Kyo K-groove, P1, contra Cammy C-groove, P2) y cammy_kyo.json (los lados al reves, para el alcance
de Cammy).  Los inputs de los especiales se identificaron probando candidatos en el runner (pl_sp_kind != 0 y dano);
los nombres son solo el input.  Uso: python3 tools/lab/configs/make_kyo_cammy.py tools/lab/configs"""
import json
import os
import sys

NORMALS = {}
for _pre, _tag in (("", "5"), ("2", "2")):
    for _b in ("LP", "MP", "HP", "LK", "MK", "HK"):
        NORMALS[_tag + _b] = _pre + _b + "*1"
N12 = list(NORMALS)

KYO = dict(NORMALS)
KYO.update({
    "236LP": "2 3 6LP*2", "236HP": "2 3 6HP*2", "623LP": "6 2 3LP*2", "623HP": "6 2 3HP*2",
    "fdash": "6 5 6*2", "bdash": "4 5 4*2", "jump_in": "9*2 .*10 HK*1",
    "block": "4*60", "crouch_block": "1*60", "stand": ".*60", "jd_hold": "4*60",
})
CAMMY = dict(NORMALS)
CAMMY.update({
    "236LK": "2 3 6LK*2", "236HK": "2 3 6HK*2", "jump_in": "9*2 .*10 HK*1", "fdash": "6 5 6*2",
})
# normal -> Spiral Arrow. El motion se entra w frames despues del golpe. Medido (cancel_check.json): con w=0 o 1 sale antes del
# contacto en varias normales (cancel en whiff); con w=3 es un cancel real despues del contacto en 5LP 2LP 5MP 2MP 2MK 5MK 5HP,
# y no hay cancel en 5HK 2HP 2HK.  Por eso las cadenas del piloto usan w=3.
for _n in ("5LP", "2LP", "5MP", "2MP", "5MK", "2MK", "5HP"):
    CAMMY["%s>236HK" % _n] = "%s .*3 2 3 6HK*2" % NORMALS[_n]

CAMMY_ATTACKS = ["5MK", "2MK", "5HP", "2HP", "5HK", "2HK", "5MP", "2MP", "236LK", "236HK", "5HP>236HK", "2MK>236HK", "5MK>236HK", "2MP>236HK", "5LP>236HK"]
KYO_RESP = ["block", "crouch_block", "stand", "5LP", "2LP", "5MK", "623HP", "bdash", "fdash"]


def cfg(p1, p2, m1, m2, experiments, name):
    return {"name": name, "p1": p1, "p2": p2, "frames": 100, "lead": 4, "moves1": m1, "moves2": m2, "experiments": experiments}


def main(out):
    kyo = {"char": 16, "groove": 5, "name": "Kyo"}
    cam = {"char": 12, "groove": 0, "name": "Cammy"}
    exps = [
        {"family": "reach", "name": "kyo_reach", "moves1": N12 + ["236LP", "236HP", "623LP", "623HP"], "distances": list(range(30, 205, 5)), "p2": ["stand", "block"]},
        {"family": "contest", "name": "normals", "moves1": N12, "moves2": N12, "distances": list(range(40, 190, 10)), "offsets": [-4, -2, 0, 2, 4]},
        {"family": "pressure", "name": "cammy_pressure", "moves2": CAMMY_ATTACKS, "responses1": KYO_RESP, "distances": [60, 80, 100, 120, 140, 160], "delays": [0, 2, 4, 6]},
        {"family": "jd_sweep", "name": "jd_window", "moves2": ["5MK", "2MK", "5HP", "2HP", "5HK", "236HK"], "distances": [70, 90], "offsets": list(range(-3, 16)), "tap": "4*60", "label": "jd_hold"},
        {"family": "jd_sweep", "name": "jd_window_crouch", "moves2": ["2MK", "2HK"], "distances": [70, 90], "offsets": list(range(-3, 16)), "tap": "1*60", "label": "crouch_hold"},
        # la guardia normal de Cammy (C-groove, sin JD): hasta que frame antes del golpe hay que mantener atras
        {"family": "guard_sweep", "name": "guard_window_cammy", "moves1": ["5MK", "5HP", "2MK", "2HP", "5HK", "5LP"], "distances": [70, 90], "offsets": list(range(-3, 16)), "tap": "4*60", "label": "back_hold"},
    ]
    json.dump(cfg(kyo, cam, KYO, CAMMY, exps, "kyo_cammy"), open(os.path.join(out, "kyo_cammy.json"), "w"), indent=1)
    cm = {}
    for k in ("5HP", "5MK", "5HK", "2MP", "2MK", "2HP", "2HK", "5MP", "5LP", "2LP"):
        for w in range(0, 9):
            cm["%s>SA_w%d" % (k, w)] = NORMALS[k] + (" .*%d" % w if w else "") + " 2 3 6HK*2"
    json.dump(cfg(cam, kyo, cm, KYO, [{"family": "reach", "name": "cancel", "moves1": list(cm), "distances": [55], "p2": ["stand"]}], "cancel_check"),
              open(os.path.join(out, "cancel_check.json"), "w"), indent=1)
    exps2 = [{"family": "reach", "name": "cammy_reach", "moves1": N12 + ["236LK", "236HK"], "distances": list(range(30, 205, 5)), "p2": ["stand", "block"]}]
    json.dump(cfg(cam, kyo, CAMMY, KYO, exps2, "cammy_kyo"), open(os.path.join(out, "cammy_kyo.json"), "w"), indent=1)


main(sys.argv[1] if len(sys.argv) > 1 else ".")
