#!/usr/bin/env python3
"""Analisis de las trazas del lab (una fila por frame, los dos luchadores): clasificacion de cada frame, frame data de
un movimiento, resultado de una interaccion y ventaja.  Sin dependencias fuera de la libreria estandar.

Estados por frame (la capa comun del training mode, training_internals.md seccion 4.2):
  FREE   puede empezar cualquier cosa (parado, agachado, caminando, pose de guardia)
  MOVE   en un movimiento propio (ataque, especial, roll, etc.)
  AIR    en el aire sin ataque
  HIT    en hit stun          GUARD  en guard stun        HELD  agarrado o agarrando
  KD     derribado / KO       OTHER  intro, pose de victoria, etc.
Los numeros de routine salen de pl_nml.c (routine_1: 0 libre, 1 golpeado, 2 agarra, 3 agarrado, 4 gana, 6 KO, 7 entrada;
routine_2 con routine_1 = 0: 0 parado, 1 agacharse/levantarse, 2 caminar, 3 salto, 4 agachado, 5 ataque, 6 guardia, 7+ propios)."""
import csv

FREE_R2 = (0, 1, 2, 4, 6)


def load(path):
    rows = []
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            rows.append({k: int(v, 16) if k in ("inp1", "inp2") else int(v) for k, v in r.items()})
    return rows


def frozen(r, p):
    """el luchador esta quieto por hit-stop (el golpe acaba de conectar)"""
    return r["p%d_stop" % p] > 0 or r["p%d_stop2" % p] > 0


def state(r, p):
    q = "p%d_" % p
    r1, r2 = r[q + "r1"], r[q + "r2"]
    if r[q + "kd"] and r[q + "vit"] < 0:
        return "KD"
    if r1 == 1:
        # el golpe lo recibe en guardia: guard_flag lo marca el juego (guard_flag, +192)
        return "GUARD" if r[q + "guardf"] else "HIT"
    if r1 in (2, 3):
        return "HELD"
    if r1 == 6:
        return "KD"
    if r1 != 0:
        return "OTHER"
    if r[q + "air"] or r2 == 3:
        return "AIR" if r2 not in (5,) and r[q + "atk"] == 0 else "MOVE"
    if r2 in FREE_R2:
        return "FREE"
    return "MOVE"


def states(rows, p):
    return [state(r, p) for r in rows]


def frame_data(rows, p, start=0):
    """startup/active/recovery del primer movimiento de p desde el frame `start`.
    startup = numero (desde 1) del primer paso con caja de ataque; active = pasos con caja; recovery = pasos hasta
    volver a FREE despues del ultimo activo. El hit-stop no cuenta (seccion 4.2 del markdown)."""
    st = states(rows, p)
    q = "p%d_" % p
    i = start
    while i < len(rows) and st[i] != "MOVE":
        i += 1
    if i >= len(rows):
        return None
    total = startup = active = last_active = 0
    first = None
    j = i
    while j < len(rows) and st[j] == "MOVE":
        if not frozen(rows[j], p):
            total += 1
            if rows[j][q + "atk"]:
                if first is None:
                    first = total
                    startup = total
                active += 1
                last_active = total
        j += 1
    if first is None:
        return {"start_f": rows[i]["f"], "startup": None, "active": 0, "recovery": None, "total": total, "end_f": rows[j - 1]["f"] if j else None}
    return {"start_f": rows[i]["f"], "startup": startup, "active": active, "recovery": total - last_active, "total": total,
            "end_f": rows[min(j, len(rows) - 1)]["f"]}


def hit_value(r, a):
    """lo que el juego dice del golpe de a (1 o 2): el del cuerpo (att_hit_ok) o el de su proyectil (shot_hit_ok)"""
    v = r["p%d_hit" % a]
    return v if v else r["p%d_shot" % a]


def first_contact(rows):
    """primer frame con contacto: quien pega a quien. Devuelve (frame, quien) con quien en {'p1','p2','trade'} o None"""
    for r in rows:
        a = hit_value(r, 1) != 0
        b = hit_value(r, 2) != 0
        if a and b:
            return r["f"], "trade"
        if a:
            return r["f"], "p1"
        if b:
            return r["f"], "p2"
    return None


def result_of_contact(rows, attacker):
    """que paso con el golpe del atacante ('p1' o 'p2'): hit / blocked / jd / parry / counter, y el frame.
    Lo que el juego deja (medido): att_hit_ok del atacante vale 1 si el golpe conecta y -1 si lo guardan; el defensor marca
    guard_flag (+192) al guardar y block_flag (+1dc) = 1 tras un parry, -1 tras un Just Defend."""
    a = 1 if attacker == "p1" else 2
    d = 3 - a
    for k, r in enumerate(rows):
        v = hit_value(r, a)
        if v == 0:
            continue
        win = rows[k:k + 6]
        # Just Defend: el defensor pasa a routine_2 = 18 sin hit/guard stun (r1 = 0) y el juego le devuelve vida (jd_set);
        # block_flag = -1 solo dura un frame (bonus.c lo borra), por eso se mira la pose
        if any(rr["p%d_blk" % d] == -1 or (rr["p%d_r1" % d] == 0 and rr["p%d_r2" % d] == 18 and not rr["p%d_guardf" % d]) for rr in win):
            return "jd", r["f"]
        # parry: el golpe del atacante queda en att_hit_ok = -2 (hit.c:3067), el defensor en routine_2 = 13 y el atacante
        # congelado (hit_stop2 ~16 frames)
        if v == -2 or any(rr["p%d_blk" % d] == 1 for rr in win):
            return "parry", r["f"]
        if v < 0 or any(rr["p%d_guardf" % d] for rr in win):
            return "blocked", r["f"]
        if any(rr["p%d_ch" % a] for rr in win):
            return "counter", r["f"]
        return "hit", r["f"]
    return None, None


def first_free_after(rows, st, p, frame0):
    for k, r in enumerate(rows):
        if r["f"] >= frame0 and st[k] == "FREE":
            return r["f"]
    return None


def advantage(rows, attacker):
    """ventaja del atacante tras el contacto (seccion 4.3 del markdown): frames desde que el atacante queda libre hasta
    que el defensor queda libre. Positivo = favorable al atacante. None si alguno no vuelve a FREE (derribo)."""
    a = 1 if attacker == "p1" else 2
    d = 3 - a
    res, f0 = result_of_contact(rows, attacker)
    if res is None:
        return None
    sa, sd = states(rows, a), states(rows, d)
    # el defensor debe haber pasado por HIT/GUARD despues del contacto
    k0 = next((k for k, r in enumerate(rows) if r["f"] >= f0), 0)
    hit_k = next((k for k in range(k0, len(rows)) if sd[k] in ("HIT", "GUARD", "KD", "HELD")), None)
    if res in ("jd", "parry"):   # ni JD ni parry dejan stun: el defensor esta en su pose (MOVE) hasta que vuelve a FREE
        hit_k = k0
    if hit_k is None:
        return None
    if any(sd[k] == "KD" for k in range(hit_k, len(rows))) and not any(sd[k] == "FREE" for k in range(hit_k, len(rows))):
        return None
    if any(sd[k] == "HIT" and rows[k]["p%d_air" % d] for k in range(hit_k, len(rows))):
        return None          # lanzado al aire / derribado: la ventaja no se mide en frames
    fd = next((rows[k]["f"] for k in range(hit_k, len(rows)) if sd[k] == "FREE"), None)
    # el atacante queda libre despues del contacto
    fa = next((rows[k]["f"] for k in range(k0, len(rows)) if sa[k] == "FREE"), None)
    if fa is None or fd is None:
        return None
    return fd - fa


def damage(rows, victim):
    q = "p%d_vit" % victim
    return max(0, rows[0][q] - min(r[q] for r in rows))


def distance(rows, k=0):
    return abs(rows[k]["p1_x"] - rows[k]["p2_x"])


def summarize(rows):
    """todo lo que el CSV de resultados necesita de una traza"""
    fc = first_contact(rows)
    out = {"contact_frame": fc[0] if fc else None, "contact_by": fc[1] if fc else "none"}
    fd1 = frame_data(rows, 1)
    out["p1_startup"] = fd1["startup"] if fd1 else None
    out["p1_active"] = fd1["active"] if fd1 else None
    out["p1_recovery"] = fd1["recovery"] if fd1 else None
    fd2 = frame_data(rows, 2)
    out["p2_startup"] = fd2["startup"] if fd2 else None
    res1, f1 = result_of_contact(rows, "p1")
    res2, f2 = result_of_contact(rows, "p2")
    out["p1_result"] = res1
    out["p2_result"] = res2
    out["advantage_p1"] = advantage(rows, "p1") if res1 else None
    out["advantage_p2"] = advantage(rows, "p2") if res2 else None
    out["dmg_p1_dealt"] = damage(rows, 2)
    out["dmg_p2_dealt"] = damage(rows, 1)
    out["stun_p2"] = max(r["p2_stun"] for r in rows)
    out["stun_p1"] = max(r["p1_stun"] for r in rows)
    for q in (1, 2):
        # primer frame en un especial (routine_2 7: el Spiral Arrow de Cammy, los especiales de Kyo): sirve para distinguir un cancel
        # despues del contacto de un especial que sale antes (cancel en whiff)
        out["p%d_sp_frame" % q] = next((r["f"] for r in rows if r["p%d_r1" % q] == 0 and r["p%d_r2" % q] in (7, 8)), None)
    out["knockdown_p2"] = int(any(state(r, 2) in ("HIT", "KD") and r["p2_air"] for r in rows))
    out["knockdown_p1"] = int(any(state(r, 1) in ("HIT", "KD") and r["p1_air"] for r in rows))
    return out
