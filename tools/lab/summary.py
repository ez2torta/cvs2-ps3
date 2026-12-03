#!/usr/bin/env python3
"""Resume results.csv del lab en summary.csv (largo, una fila por jugada x respuesta x distancia) y summary.md (legible).

    python3 tools/lab/summary.py build/lab/kyo_cammy [--reach2 build/lab/cammy_kyo]

Todo numero sale de filas de results.csv; el .md dice de que familia viene cada tabla.  Las conclusiones valen solo contra las
respuestas que el experimento probo (no son "como se juega el matchup" en general).
Puntaje de una jugada de P1 contra una de P2 = (veces que gana P1 - veces que gana P2) / n; 'gana' = causa danio primero;
un trade (mismo frame) y un intercambio sin danio (whiff, guardia, JD) no suman a ninguno."""
import argparse
import csv
import os
import statistics
from collections import defaultdict


def load(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def num(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def mean(xs):
    xs = [x for x in xs if x is not None]
    return sum(xs) / len(xs) if xs else None


def fmt(x, nd=1, sign=False):
    if x is None:
        return "-"
    return ("%+.*f" if sign else "%.*f") % (nd, x)


def score(rows):
    n = len(rows)
    if not n:
        return None
    p1 = sum(1 for r in rows if r["winner"] == "p1")
    p2 = sum(1 for r in rows if r["winner"] == "p2")
    return (p1 - p2) / n


def md_table(head, body):
    out = ["| " + " | ".join(head) + " |", "|" + "|".join("---" for _ in head) + "|"]
    for r in body:
        out.append("| " + " | ".join(str(c) for c in r) + " |")
    return "\n".join(out)


def write_summary_csv(rows, path):
    g = defaultdict(list)
    for r in rows:
        g[(r["family"], r["experiment"], r["p1_move"], r["p2_move"], int(r["distance"]))].append(r)
    cols = ["family", "experiment", "p1_move", "p2_move", "distance", "n", "p1_wins", "p2_wins", "trades", "none", "score_p1",
            "mean_adv_p1", "mean_adv_p2", "mean_dmg_p1", "mean_dmg_p2", "top_outcome"]
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(cols)
        for k, rs in sorted(g.items()):
            wins = defaultdict(int)
            for r in rs:
                wins[r["winner"]] += 1
            outs = defaultdict(int)
            for r in rs:
                outs[r["outcome"]] += 1
            top = max(outs.items(), key=lambda kv: kv[1])[0]
            w.writerow(list(k) + [len(rs), wins["p1"], wins["p2"], wins["trade"], wins["none"], "%.3f" % score(rs),
                                  fmt(mean([num(r["advantage_p1"]) for r in rs]), 2), fmt(mean([num(r["advantage_p2"]) for r in rs]), 2),
                                  fmt(mean([num(r["dmg_p1_dealt"]) for r in rs]), 0), fmt(mean([num(r["dmg_p2_dealt"]) for r in rs]), 0), top])


def frame_data_table(rows, side):
    """startup/active/recovery y ventaja de cada movimiento del lado `side` (1 = P1) desde la familia reach"""
    g = defaultdict(list)
    for r in rows:
        if r["family"] == "reach":
            g[r["p1_move"]].append(r)
    body = []
    for mv, rs in g.items():
        hits = [r for r in rs if r["p2_move"] == "stand" and r["p1_result"] in ("hit", "counter")]
        blocks = [r for r in rs if r["p2_move"] == "block" and r["p1_result"] == "blocked"]
        if not hits and not blocks:
            continue
        ref = (hits or blocks)[0]
        d_hit = sorted(int(r["distance"]) for r in hits)
        d_blk = sorted(int(r["distance"]) for r in blocks)
        adv_h = [num(r["advantage_p1"]) for r in hits if r["advantage_p1"] != ""]
        adv_b = [num(r["advantage_p1"]) for r in blocks if r["advantage_p1"] != ""]
        kd = any(r["knockdown_p2"] == "1" for r in hits)
        body.append([mv, ref["p1_startup"] or "-", ref["p1_active"] or "-", ref["p1_recovery"] or "-",
                     ("KD" if kd else fmt(statistics.median(adv_h), 0, True) if adv_h else "-"),
                     fmt(statistics.median(adv_b), 0, True) if adv_b else "-",
                     "%d-%d" % (d_hit[0], d_hit[-1]) if d_hit else "-", "%d-%d" % (d_blk[0], d_blk[-1]) if d_blk else "-",
                     fmt(mean([num(r["dmg_p1_dealt"]) for r in hits]), 0) if hits else "-"])
    return body


def best_by_distance(rows, bins):
    """por distancia: la normal de P1 con mejor puntaje contra todas las normales de P2 (familia contest)"""
    c = [r for r in rows if r["family"] == "contest"]
    by = defaultdict(lambda: defaultdict(list))
    for r in c:
        by[int(r["distance"])][r["p1_move"]].append(r)
    out = []
    for d in sorted(by):
        sc = sorted(((score(rs), m) for m, rs in by[d].items()), reverse=True)
        out.append((d, sc))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--cancel", default=None, help="directorio de la corrida cancel_check (normal -> especial con hueco de w frames)")
    ap.add_argument("--reach2", default=None, help="directorio de la corrida con los lados al reves (alcance de P2)")
    a = ap.parse_args()
    rows = load(os.path.join(a.dir, "results.csv"))
    write_summary_csv(rows, os.path.join(a.dir, "summary.csv"))
    p1, p2 = rows[0]["p1_char"], rows[0]["p2_char"]
    g1, g2 = rows[0]["p1_groove"], rows[0]["p2_groove"]
    gname = {"0": "C", "1": "A", "2": "P", "3": "S", "4": "N", "5": "K"}
    L = []
    L.append("# %s (%s) contra %s (%s): resumen del laboratorio" % (p1, gname.get(g1, g1), p2, gname.get(g2, g2)))
    L.append("")
    L.append("Generado por `tools/lab/summary.py` desde `results.csv` (%d experimentos, config `%s`). Los frames son pasos del juego a ~60 por segundo; "
             "las distancias son unidades del juego entre los centros de los dos luchadores. Todo es determinista y reproducible." % (len(rows), rows[0]["config_hash"]))
    L.append("")

    # ---------------- resumen ejecutivo (calculado)
    L.append("## Resumen")
    L.append("")
    cc = [r for r in rows if r["family"] == "contest"]
    if cc:
        bins = ((40, 60, "pegados"), (70, 90, "cerca"), (100, 120, "media"), (130, 150, "media-larga"), (160, 190, "lejos"))
        parts = []
        for lo, hi, nm in bins:
            mine = defaultdict(list)
            for r in cc:
                if lo <= int(r["distance"]) <= hi:
                    mine[r["p1_move"]].append(r)
            best = max(((score(rs), m) for m, rs in mine.items()))
            parts.append("%s (%d-%d): **%s** (%s)" % (nm, lo, hi, best[1], fmt(best[0], 2, True)))
        L.append("- Mejor normal de %s por distancia contra las 12 normales de %s: " % (p1, p2) + "; ".join(parts) + ".")
    prr = [r for r in rows if r["family"] == "pressure"]
    if prr:
        sa = [r for r in prr if r["p2_move"] in ("236LK", "236HK") and r["p1_move"] == "crouch_block" and r["p2_result"] == "blocked" and r["advantage_p2"] != ""]
        sa_stand = [r for r in prr if r["p2_move"] in ("236LK", "236HK") and r["p1_move"] == "block"]
        if sa:
            L.append("- El Spiral Arrow de %s %s: de pie recibe el golpe en %d de %d pruebas; agachado lo guarda y %s queda en %s frames (mediana): se puede castigar." %
                     (p2, "no se guarda de pie" if all(r["p2_result"] in ("hit", "counter") for r in sa_stand) else "se guarda mejor agachado", sum(1 for r in sa_stand if r["p2_result"] in ("hit", "counter")), len(sa_stand), p2,
                      fmt(statistics.median([num(r["advantage_p2"]) for r in sa]), 0, True)))
    jw = [r for r in rows if r["experiment"] == "jd_window" and r["p2_result"] == "jd"]
    if jw:
        by = defaultdict(list)
        for r in jw:
            by[(r["p2_move"], r["distance"])].append(int(r["contact_frame"]) - (4 + int(r["offset"])))
        lo_ = min(min(v) for v in by.values())
        hi_ = max(max(v) for v in by.values())
        L.append("- Ventana de JD de %s: se obtiene pulsando atras entre %d y %d frames antes del contacto (0 = el mismo frame); antes sale guardia normal, despues recibe el golpe." % (p1, lo_, hi_))
    L.append("- Detalle y limites abajo; cada numero se puede rastrear a filas de `results.csv`.")
    L.append("")

    # ---------------- A. frame data de P1
    L.append("## A. Frame data medida de %s (familia `reach`)" % p1)
    L.append("")
    L.append("Startup = numero del primer frame con caja de ataque (el primero del movimiento es 1). Ventaja: mediana en hit / en guardia, positivo = favorable a %s; `KD` = lo lanza al aire. "
             "Alcance: rango de distancias (centro a centro) donde conecta contra un rival parado / que guarda." % p1)
    L.append("")
    body = frame_data_table([r for r in rows if r["experiment"].endswith("reach")], 1)
    L.append(md_table(["Jugada", "Startup", "Active", "Recovery", "Adv. hit", "Adv. guardia", "Alcance (hit)", "Alcance (guardia)", "Dano"], body))
    L.append("")
    if a.reach2:
        r2 = load(os.path.join(a.reach2, "results.csv"))
        L.append("## A2. Frame data medida de %s (corrida con los lados al reves)" % p2)
        L.append("")
        L.append(md_table(["Jugada", "Startup", "Active", "Recovery", "Adv. hit", "Adv. guardia", "Alcance (hit)", "Alcance (guardia)", "Dano"], frame_data_table(r2, 1)))
        L.append("")

    # ---------------- B. quien le gana a quien
    c = [r for r in rows if r["family"] == "contest"]
    if c:
        L.append("## B. Que boton le gana a cual (familia `contest`)")
        L.append("")
        L.append("Cada celda es el puntaje de la jugada de %s (fila) contra la de %s (columna), promediado sobre las distancias de cada tramo y sobre los desfases de inicio "
                 "(-4 a +4 frames). +1.00 = siempre gana %s, -1.00 = siempre gana %s, 0 = nadie hace danio o se compensan. "
                 "Solo cuentan los casos donde alguien conecta, asi que 0.00 puede significar \"no llegan\"." % (p1, p2, p1, p2))
        L.append("")
        m1 = sorted({r["p1_move"] for r in c}, key=lambda s: (s[0], s[1:]))
        m2 = sorted({r["p2_move"] for r in c}, key=lambda s: (s[0], s[1:]))
        for lo, hi, name in ((40, 70, "cerca (40-70)"), (80, 120, "media (80-120)"), (130, 190, "lejos (130-190)")):
            L.append("**Distancia %s**" % name)
            L.append("")
            body = []
            for a1 in m1:
                row = [a1]
                for b1 in m2:
                    rs = [r for r in c if r["p1_move"] == a1 and r["p2_move"] == b1 and lo <= int(r["distance"]) <= hi]
                    row.append(fmt(score(rs), 2, True))
                body.append(row)
            L.append(md_table(["%s \\ %s" % (p1, p2)] + m2, body))
            L.append("")

    # ---------------- C. mejor normal por distancia
    if c:
        L.append("## C. Distancias donde %s tiene ventaja (familia `contest`)" % p1)
        L.append("")
        L.append("Para cada distancia, las normales de %s con mejor y peor puntaje contra el conjunto de normales de %s (media de las 12). "
                 "Una distancia con puntaje positivo es una distancia donde alguna normal de %s gana mas de lo que pierde." % (p1, p2, p1))
        L.append("")
        body = []
        for d, sc in best_by_distance(rows, None):
            top = [(s, m) for s, m in sc if s is not None][:3]
            bot = [(s, m) for s, m in sc if s is not None][-2:]
            body.append([d, ", ".join("%s (%s)" % (m, fmt(s, 2, True)) for s, m in top), ", ".join("%s (%s)" % (m, fmt(s, 2, True)) for s, m in bot),
                         "si" if top and top[0][0] and top[0][0] > 0 else "no"])
        L.append(md_table(["Distancia", "Mejores", "Peores", "Ventaja de %s" % p1], body))
        L.append("")

    # ---------------- D. presion de P2
    pr = [r for r in rows if r["family"] == "pressure"]
    if pr:
        L.append("## D. La presion de %s y como responder (familia `pressure`)" % p2)
        L.append("")
        L.append("%s ataca con cada jugada y %s responde con cada opcion (empieza `retraso` frames despues). La tabla muestra, por ataque, "
                 "que paso en promedio cuando %s guarda y la mejor respuesta de %s por tramo de distancia (puntaje de %s)." % (p2, p1, p1, p1, p1))
        L.append("")
        atk = sorted({r["p2_move"] for r in pr})
        body = []
        for at in atk:
            stances = {}
            for st_ in ("block", "crouch_block"):
                rs_ = [r for r in pr if r["p2_move"] == at and r["p1_move"] == st_]
                stances[st_] = (sum(1 for r in rs_ if r["p2_result"] in ("blocked", "jd")), rs_)
            stance = max(stances, key=lambda k: stances[k][0])
            blk_all = stances[stance][1]
            nb = sum(1 for r in blk_all if r["p2_result"] == "blocked")
            nj = sum(1 for r in blk_all if r["p2_result"] == "jd")
            nh = sum(1 for r in blk_all if r["p2_result"] in ("hit", "counter"))
            adv_b = [num(r["advantage_p2"]) for r in blk_all if r["p2_result"] == "blocked" and r["advantage_p2"] != ""]
            adv_j = [num(r["advantage_p2"]) for r in blk_all if r["p2_result"] == "jd" and r["advantage_p2"] != ""]
            hit = [r for r in pr if r["p2_move"] == at and r["p1_move"] == "stand" and r["p2_result"] in ("hit", "counter")]
            adv_h = [num(r["advantage_p2"]) for r in hit if r["advantage_p2"] != ""]
            best = []
            for lo, hi in ((60, 80), (100, 120), (140, 160)):
                cand = []
                for resp in sorted({r["p1_move"] for r in pr}):
                    rs = [r for r in pr if r["p2_move"] == at and r["p1_move"] == resp and lo <= int(r["distance"]) <= hi]
                    sc = score(rs)      # P1 es la respuesta: mayor puntaje = mejor respuesta
                    if sc is not None:
                        cand.append((sc, resp))
                cand.sort(reverse=True)
                best.append("%s (%s)" % (cand[0][1], fmt(cand[0][0], 2, True)) if cand else "-")
            body.append([at + (" (agachado)" if stance == "crouch_block" else ""), "%d / %d / %d" % (nb, nj, nh),
                         fmt(statistics.median(adv_b), 0, True) if adv_b else "-", fmt(statistics.median(adv_j), 0, True) if adv_j else "-",
                         fmt(statistics.median(adv_h), 0, True) if adv_h else "-"] + best)
        L.append(md_table(["Ataque de %s" % p2, "%s mantiene atras (o abajo-atras si es bajo): guardia / JD / recibe" % p1, "Adv. de %s tras guardia" % p2, "tras JD", "tras hit", "Mejor respuesta 60-80", "100-120", "140-160"], body))
        L.append("")
        L.append("Una ventaja negativa de %s tras guardia o JD significa que %s puede castigar o pasar a atacar. Las respuestas se prueban con retrasos 0/2/4/6 "
                 "frames, asi que una respuesta tardia puede perder aunque sea buena; el puntaje solo cuenta quien hace danio primero. "
                 "Las normales de %s que son bajas (`2MK`, `2HK`, `2HP`) no se guardan de pie: por eso su columna de guardia es 0 y hay que usar `crouch_block`." % (p2, p1, p2))
        L.append("")

    # ---------------- E. ventanas de JD / guardia / parry
    def window(exp, key_move, result_col):
        t = defaultdict(dict)
        for r in rows:
            if r["experiment"] == exp:
                t[(r[key_move], int(r["distance"]))][int(r["offset"])] = (r[result_col] or "-", r["contact_frame"])
        return t

    sections = [("jd_window", "p2_move", "p2_result", "JD de %s (mantiene atras, K-groove) contra el ataque de %s" % (p1, p2)),
                ("jd_window_crouch", "p2_move", "p2_result", "JD agachado de %s (mantiene abajo, K-groove) contra los ataques bajos de %s" % (p1, p2)),
                ("guard_window_cammy", "p1_move", "p1_result", "guardia normal de %s (mantiene atras, C-groove, sin JD) contra el ataque de %s" % (p2, p1))]
    L.append("## E. Ventanas de JD y de guardia (familias `jd_sweep` y `guard_sweep`)")
    L.append("")
    L.append("El defensor empieza a mantener atras `offset` frames despues del inicio del ataque; el contacto ocurre en el frame `contacto`. "
             "`frames antes` = contacto - (4 + offset) = cuantos frames antes del contacto se pulso atras (0 = en el mismo frame del contacto, "
             "negativo = despues). Resultado: B = guardia normal, J = just defend, H = recibe el golpe, P = parry.")
    L.append("")
    summary_rows = []
    for exp, key, res, title in sections:
        t = window(exp, key, res)
        if not t:
            continue
        L.append("**%s**" % title)
        L.append("")
        body = []
        for (mv, d), v in sorted(t.items()):
            ab = {"blocked": "B", "jd": "J", "hit": "H", "counter": "H", "parry": "P", "-": "-"}
            contact = next((int(c_) for (_, c_) in v.values() if c_ != ""), None)
            if contact is None:
                continue
            by_res = defaultdict(list)
            for off, (rs, cf) in v.items():
                by_res[ab.get(rs, rs)].append(contact - (4 + off))
            def rng(k):
                xs = by_res.get(k)
                return "%d..%d" % (min(xs), max(xs)) if xs else "-"
            body.append([mv, d, contact, rng("B"), rng("J"), rng("P"), rng("H")])
            summary_rows.append((exp, mv, d, contact, rng("B"), rng("J"), rng("H")))
        L.append(md_table(["Ataque", "Distancia", "Contacto (frame)", "Guardia normal: frames antes", "JD: frames antes", "Parry: frames antes", "Recibe golpe: frames antes"], body))
        L.append("")
    pc = os.path.join(a.dir, "..", "parry_check", "results.csv")
    if os.path.exists(pc):
        pr_rows = load(pc)
        t = defaultdict(dict)
        for r in pr_rows:
            if r["experiment"] == "parry_window":
                t[(r["p2_move"], int(r["distance"]))][int(r["offset"])] = (r["p2_result"] or "-", r["contact_frame"])
        if t:
            L.append("**Parry** (corrida `parry_check`: el mismo personaje con P-groove, toque de adelante de 1 frame)")
            L.append("")
            body = []
            for (mv, d), v in sorted(t.items()):
                contact = next((int(c_) for (_, c_) in v.values() if c_ != ""), None)
                if contact is None:
                    continue
                par = [contact - (4 + o) for o, (rs, _) in v.items() if rs == "parry"]
                hit = [contact - (4 + o) for o, (rs, _) in v.items() if rs in ("hit", "counter")]
                body.append([mv, d, contact, "%d..%d" % (min(par), max(par)) if par else "-", "%d..%d" % (min(hit), max(hit)) if hit else "-"])
            L.append(md_table(["Ataque", "Distancia", "Contacto (frame)", "Parry: frames antes", "Recibe golpe: frames antes"], body))
            L.append("")
    # lectura de la hipotesis, calculada de las tablas (no escrita a mano)
    def span(sec_rows, col):
        vals = []
        for rr in sec_rows:
            if rr[col] != "-":
                lo, hi = rr[col].split("..")
                vals.append((int(lo), int(hi)))
        return vals
    late = {}
    early = {}
    for name, rowsx, colb, colj in (("guardia", [x for x in summary_rows if x[0] in ("guard_window_cammy",)], 4, 5),
                                    ("JD", [x for x in summary_rows if x[0] in ("jd_window",)], 5, 5)):
        # x = (exp, mv, d, contact, rngB, rngJ, rngH)
        sp = []
        for x in rowsx:
            r_ = x[colb]
            if r_ != "-":
                lo, hi = r_.split("..")
                sp.append((int(lo), int(hi)))
        if sp:
            late[name] = min(lo for lo, _ in sp)
            early[name] = max(hi for _, hi in sp)
    par = []
    if os.path.exists(pc):
        for rr in body_parry if False else []:
            pass
    L.append("**Lectura sobre la hipotesis \"JD y parry salen un frame antes que la guardia\"** (calculada de las tablas de arriba): ")
    if "guardia" in late and "JD" in late:
        L.append("el limite tardio (cuantos frames antes del contacto, como minimo, hay que haber pulsado atras) es %d para la guardia normal y %d para el JD; "
                 "el limite temprano es %d frames antes para el JD (pulsar antes da guardia normal, no JD)." % (late["guardia"], late["JD"], early["JD"]))
        if late["guardia"] == late["JD"]:
            L.append("Es decir, **no hay un frame de ventaja del JD sobre la guardia por el lado tardio**: pulsar en el mismo frame del contacto funciona para los dos "
                     "y un frame despues ya no funciona para ninguno. Lo que el JD tiene es una ventana corta pegada al contacto.")
        else:
            L.append("Diferencia por el lado tardio: %d frames (guardia - JD)." % (late["guardia"] - late["JD"]))
    L.append("")

    # ---------------- G. cancels
    if a.cancel and os.path.exists(os.path.join(a.cancel, "results.csv")):
        cr = load(os.path.join(a.cancel, "results.csv"))
        tab = defaultdict(dict)
        for r in cr:
            nm, w = r["p1_move"].split(">SA_w")
            cf = num(r["contact_frame"])
            sp = num(r["p1_sp_frame"])
            if sp is None:
                kind = "no"
            elif cf is not None and sp > cf:
                kind = "cancel"
            else:
                kind = "whiff"
            tab[nm][int(w)] = (kind, num(r["dmg_p1_dealt"]))
        cp = cr[0]["p1_char"]
        L.append("## G. Cancels de %s a Spiral Arrow (familia `reach`, corrida `cancel_check`)" % cp)
        L.append("")
        L.append("La normal se entra y el motion `236HK` se completa `w` frames despues, contra un rival parado a distancia 55. `C` = el especial sale **despues** del contacto de la "
                 "normal (cancel real); `W` = sale antes del contacto (cancel en el vacio); `N` = no sale (solo la normal). El numero es el dano total en centenas.")
        L.append("")
        ws = sorted({w for v in tab.values() for w in v})
        body = []
        for nm in sorted(tab, key=lambda x: (x[0], x[1:])):
            row = [nm]
            for w in ws:
                kind, dmg = tab[nm].get(w, ("no", None))
                row.append("%s%s" % ({"cancel": "C", "whiff": "W", "no": "N"}[kind], "%d" % (dmg // 100) if dmg is not None else ""))
            body.append(row)
        L.append(md_table(["Normal"] + ["w=%d" % w for w in ws], body))
        L.append("")
        canc = sorted(nm for nm, v in tab.items() if any(k == "cancel" for k, _ in v.values()))
        nocanc = sorted(nm for nm, v in tab.items() if not any(k == "cancel" for k, _ in v.values()))
        L.append("Cancelan a Spiral Arrow despues del contacto: %s. No cancelan: %s." % (", ".join(canc) or "-", ", ".join(nocanc) or "-"))
        L.append("")

    # ---------------- F. estrategia
    if c:
        L.append("## F. Estrategia base para %s (cruza B, C, D y E)" % p1)
        L.append("")
        L.append("Tabla derivada, no una receta: por tramo de distancia, las mejores normales de %s contra el conjunto de normales de %s y las jugadas de %s que mas puntaje "
                 "tienen contra ti. Solo es valida mientras %s elija entre las jugadas probadas." % (p1, p2, p2, p2))
        L.append("")
        body = []
        for lo, hi, name in ((40, 60, "pegados (40-60)"), (70, 90, "cerca (70-90)"), (100, 120, "media (100-120)"), (130, 150, "media-larga (130-150)"), (160, 190, "lejos (160-190)")):
            mine = defaultdict(list)
            theirs = defaultdict(list)
            for r in c:
                if lo <= int(r["distance"]) <= hi:
                    mine[r["p1_move"]].append(r)
                    theirs[r["p2_move"]].append(r)
            best = sorted(((score(rs), m) for m, rs in mine.items()), reverse=True)[:3]
            danger = sorted(((score(rs), m) for m, rs in theirs.items()))[:3]   # score es de P1: lo mas negativo = lo mejor de P2
            body.append([name, ", ".join("%s (%s)" % (m, fmt(s, 2, True)) for s, m in best),
                         ", ".join("%s (%s)" % (m, fmt(-s, 2, True)) for s, m in danger)])
        L.append(md_table(["Distancia", "Usa (puntaje de %s)" % p1, "Respeta (puntaje de %s)" % p2], body))
        L.append("")
    L.append("## Limites de estas mediciones")
    L.append("")
    L.append("- Solo normales, algunos especiales y un conjunto fijo de respuestas; el juego real tiene mas opciones (supers, throws, jump-ins, rolls).")
    L.append("- La frame data es **medida** con la convencion del markdown de referencia (no hay tabla externa para compararla); la consistencia interna es el unico control.")
    L.append("- Las distancias son entre centros; las cajas reales (hurtbox/pushbox) no se leen todavia (Fase 2.3 del plan).")
    L.append("- El estado inicial es el comienzo del round con vida y barras por defecto; con super o max mode los resultados cambian.")
    path = os.path.join(a.dir, "summary.md")
    open(path, "w").write("\n".join(L) + "\n")
    print("summary.csv, summary.md en", a.dir)


main()
