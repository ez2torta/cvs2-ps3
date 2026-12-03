# Kyo (K) contra Cammy (C): resumen del laboratorio

Generado por `tools/lab/summary.py` desde `results.csv` (15692 experimentos, config `2764f5b0ff`). Los frames son pasos del juego a ~60 por segundo; las distancias son unidades del juego entre los centros de los dos luchadores. Todo es determinista y reproducible.

## Resumen

- Mejor normal de Kyo por distancia contra las 12 normales de Cammy: pegados (40-60): **2LP** (+0.34); cerca (70-90): **2LK** (+0.40); media (100-120): **2MP** (+0.29); media-larga (130-150): **2HK** (+0.42); lejos (160-190): **2HK** (+0.43).
- El Spiral Arrow de Cammy no se guarda de pie: de pie recibe el golpe en 48 de 48 pruebas; agachado lo guarda y Cammy queda en -10 frames (mediana): se puede castigar.
- Ventana de JD de Kyo: se obtiene pulsando atras entre 0 y 5 frames antes del contacto (0 = el mismo frame); antes sale guardia normal, despues recibe el golpe.
- Detalle y limites abajo; cada numero se puede rastrear a filas de `results.csv`.

## A. Frame data medida de Kyo (familia `reach`)

Startup = numero del primer frame con caja de ataque (el primero del movimiento es 1). Ventaja: mediana en hit / en guardia, positivo = favorable a Kyo; `KD` = lo lanza al aire. Alcance: rango de distancias (centro a centro) donde conecta contra un rival parado / que guarda.

| Jugada | Startup | Active | Recovery | Adv. hit | Adv. guardia | Alcance (hit) | Alcance (guardia) | Dano |
|---|---|---|---|---|---|---|---|---|
| 5LP | 3 | 3 | 4 | +4 | +4 | 30-90 | 30-80 | 338 |
| 5MP | 3 | 7 | 8 | -3 | -3 | 30-110 | 30-100 | 859 |
| 5HP | 7 | 4 | 13 | +2 | +2 | 30-110 | 30-100 | 1400 |
| 5LK | 4 | 2 | 8 | +0 | +0 | 30-120 | 30-110 | 500 |
| 5MK | 4 | 2 | 12 | -1 | -1 | 30-120 | 30-110 | 942 |
| 5HK | 4 | 4 | 16 | -3 | -3 | 30-135 | 30-125 | 1259 |
| 2LP | 3 | 2 | 5 | +5 | +5 | 30-90 | 30-80 | 300 |
| 2MP | 4 | 4 | 6 | +6 | +6 | 30-95 | 30-85 | 800 |
| 2HP | 5 | 5 | 22 | -8 | -8 | 30-105 | 30-95 | 1200 |
| 2LK | 3 | 2 | 5 | +5 | - | 30-95 | - | 200 |
| 2MK | 7 | 7 | 12 | -3 | - | 30-140 | - | 900 |
| 2HK | 7 | 3 | 17 | KD | - | 30-130 | - | 1300 |
| 236LP | - | 0 | - | -3 | -3 | 30-160 | 30-145 | 500 |
| 236HP | 17 | 2 | 25 | -8 | -8 | 30-175 | 30-155 | 700 |
| 623LP | 4 | 6 | 0 | KD | -24 | 30-100 | 30-85 | 1000 |
| 623HP | 4 | 7 | 0 | KD | -40 | 30-105 | 30-90 | 1900 |

## A2. Frame data medida de Cammy (corrida con los lados al reves)

| Jugada | Startup | Active | Recovery | Adv. hit | Adv. guardia | Alcance (hit) | Alcance (guardia) | Dano |
|---|---|---|---|---|---|---|---|---|
| 5LP | 3 | 2 | 4 | +4 | +4 | 30-100 | 30-90 | 233 |
| 5MP | 4 | 3 | 12 | +5 | +5 | 30-120 | 30-110 | 763 |
| 5HP | 3 | 3 | 7 | +9 | +9 | 30-105 | 30-100 | 1031 |
| 5LK | 3 | 5 | 4 | +2 | +0 | 30-85 | 30-80 | 350 |
| 5MK | 5 | 1 | 12 | +1 | +1 | 30-140 | 30-130 | 800 |
| 5HK | 6 | 8 | 11 | -4 | -4 | 30-145 | 30-135 | 1079 |
| 2LP | 3 | 4 | 4 | +4 | +4 | 30-90 | 30-80 | 200 |
| 2MP | 4 | 3 | 6 | +7 | +7 | 30-95 | 30-90 | 700 |
| 2HP | 6 | 6 | 9 | +4 | +4 | 30-110 | 30-105 | 1000 |
| 2LK | 4 | 3 | 6 | +3 | - | 30-90 | - | 200 |
| 2MK | 4 | 5 | 10 | +1 | - | 30-125 | - | 700 |
| 2HK | 8 | 5 | 19 | KD | - | 30-130 | - | 1000 |
| 236LK | 7 | 19 | 14 | KD | - | 30-200 | - | 1126 |
| 236HK | 7 | 19 | 18 | KD | - | 30-200 | - | 1377 |

## B. Que boton le gana a cual (familia `contest`)

Cada celda es el puntaje de la jugada de Kyo (fila) contra la de Cammy (columna), promediado sobre las distancias de cada tramo y sobre los desfases de inicio (-4 a +4 frames). +1.00 = siempre gana Kyo, -1.00 = siempre gana Cammy, 0 = nadie hace danio o se compensan. Solo cuentan los casos donde alguien conecta, asi que 0.00 puede significar "no llegan".

**Distancia cerca (40-70)**

| Kyo \ Cammy | 2HK | 2HP | 2LK | 2LP | 2MK | 2MP | 5HK | 5HP | 5LK | 5LP | 5MK | 5MP |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 2HK | +0.20 | -0.20 | -0.60 | -0.80 | -0.60 | -0.60 | -0.45 | -0.80 | -0.70 | +0.60 | -0.50 | -0.30 |
| 2HP | +0.60 | +0.20 | -0.20 | -0.40 | -0.20 | -0.20 | +0.15 | -0.40 | -0.40 | -0.55 | +0.25 | -0.20 |
| 2LK | +1.00 | +0.60 | +0.20 | +0.00 | +0.20 | +0.20 | +0.55 | +0.00 | +0.10 | +0.60 | +0.45 | +0.30 |
| 2LP | +1.00 | +0.60 | +0.20 | +0.00 | +0.20 | +0.20 | +0.55 | +0.00 | +0.10 | +0.60 | +0.55 | +0.30 |
| 2MK | +0.40 | +0.30 | -0.60 | -0.60 | -0.60 | -0.60 | -0.25 | -0.60 | -0.60 | +0.60 | -0.05 | -0.60 |
| 2MP | +0.80 | +0.40 | +0.00 | -0.20 | +0.00 | +0.00 | +0.35 | -0.20 | -0.10 | +0.60 | +0.40 | +0.15 |
| 5HK | +0.80 | +0.40 | +0.00 | -0.20 | +0.00 | +0.00 | +0.35 | -0.20 | -0.10 | -0.30 | +0.40 | +0.00 |
| 5HP | -1.00 | -0.65 | -1.00 | -1.00 | -1.00 | -1.00 | -0.80 | -0.85 | -0.70 | -0.90 | -0.30 | -0.60 |
| 5LK | +0.45 | +0.35 | -0.05 | -0.25 | -0.05 | -0.05 | +0.30 | -0.25 | -0.15 | -0.35 | +0.40 | -0.05 |
| 5LP | -0.60 | +0.00 | -0.60 | -0.60 | -0.60 | -0.60 | +0.20 | +0.10 | +0.20 | +0.00 | +0.55 | +0.30 |
| 5MK | -0.70 | +0.15 | -0.25 | -0.40 | -0.40 | -0.25 | +0.15 | -0.35 | -0.25 | -0.45 | +0.10 | -0.15 |
| 5MP | +0.60 | +0.55 | +0.00 | -0.15 | +0.00 | +0.00 | +0.50 | -0.05 | +0.05 | -0.15 | +0.45 | +0.15 |

**Distancia media (80-120)**

| Kyo \ Cammy | 2HK | 2HP | 2LK | 2LP | 2MK | 2MP | 5HK | 5HP | 5LK | 5LP | 5MK | 5MP |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 2HK | +0.20 | +0.28 | -0.60 | -0.80 | -0.60 | -0.60 | -0.44 | -0.60 | +0.48 | +0.76 | -0.20 | +0.60 |
| 2HP | +0.52 | +0.12 | -0.36 | -0.40 | -0.28 | -0.32 | -0.04 | -0.44 | -0.24 | -0.24 | +0.48 | -0.20 |
| 2LK | +0.92 | +0.72 | +0.04 | -0.20 | +0.12 | -0.04 | +0.08 | +0.24 | +0.08 | +0.56 | +0.52 | +0.56 |
| 2LP | +0.84 | +0.44 | -0.08 | +0.40 | -0.04 | +0.12 | +0.12 | -0.16 | -0.36 | +0.56 | +0.60 | +0.56 |
| 2MK | +0.40 | -0.20 | -0.60 | -0.52 | -0.60 | -0.60 | -0.40 | -0.60 | -0.60 | +0.76 | +0.32 | -0.60 |
| 2MP | +0.80 | +0.40 | -0.20 | +0.28 | +0.00 | +0.08 | +0.28 | -0.12 | -0.28 | +0.76 | +0.60 | +0.60 |
| 5HK | +0.60 | -0.20 | +0.20 | -0.12 | -0.20 | -0.20 | -0.40 | -0.52 | -0.60 | -0.44 | +0.00 | -0.60 |
| 5HP | -1.00 | -0.40 | -0.80 | -0.72 | -1.00 | -0.80 | -0.52 | -0.72 | -0.64 | -0.76 | -0.20 | -0.60 |
| 5LK | -0.60 | +0.20 | +0.04 | -0.12 | -0.20 | +0.04 | +0.00 | -0.40 | -0.20 | -0.40 | +0.40 | -0.20 |
| 5LP | -0.84 | -0.44 | -0.64 | -0.44 | -0.84 | -0.64 | -0.12 | +0.08 | -0.04 | +0.12 | +0.60 | +0.12 |
| 5MK | -1.00 | -0.60 | -0.60 | -0.76 | -1.00 | -1.00 | -0.60 | -0.76 | -0.40 | -0.80 | -0.20 | -0.60 |
| 5MP | -0.68 | +0.40 | -0.68 | -0.68 | -0.68 | -0.68 | +0.20 | -0.12 | +0.00 | -0.20 | +0.60 | +0.00 |

**Distancia lejos (130-190)**

| Kyo \ Cammy | 2HK | 2HP | 2LK | 2LP | 2MK | 2MP | 5HK | 5HP | 5LK | 5LP | 5MK | 5MP |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 2HK | +0.40 | +1.00 | +0.53 | +0.20 | +0.20 | +0.27 | +0.20 | +0.73 | +0.00 | +0.30 | +0.80 | +0.50 |
| 2HP | -0.43 | +0.20 | -0.13 | +0.10 | -0.70 | -0.07 | -0.57 | +0.10 | -0.03 | +0.07 | +0.13 | +0.30 |
| 2LK | -0.17 | +0.40 | +0.20 | +0.00 | +0.17 | +0.00 | -0.23 | +0.13 | +0.00 | +0.00 | +0.17 | +0.00 |
| 2LP | -0.30 | +0.03 | +0.00 | +0.00 | -0.27 | +0.10 | -0.40 | -0.13 | -0.13 | +0.00 | +0.23 | +0.13 |
| 2MK | +0.43 | +0.40 | +0.17 | +0.10 | -0.47 | -0.27 | +0.00 | +0.30 | -0.13 | +0.50 | +0.00 | -0.33 |
| 2MP | +0.00 | +0.20 | +0.00 | +0.00 | -0.13 | +0.13 | +0.07 | +0.10 | -0.17 | +0.00 | +0.53 | +0.17 |
| 5HK | +0.53 | +0.10 | +0.33 | +0.33 | +0.10 | +0.33 | -0.17 | -0.13 | -0.10 | +0.43 | +0.20 | -0.03 |
| 5HP | -0.50 | +0.07 | +0.00 | +0.00 | -0.33 | +0.00 | -0.03 | -0.50 | -0.30 | -0.20 | +0.00 | -0.03 |
| 5LK | -0.50 | -0.03 | +0.00 | +0.00 | -0.33 | +0.00 | -0.20 | +0.00 | -0.27 | -0.03 | +0.20 | -0.20 |
| 5LP | -0.30 | -0.10 | +0.00 | +0.00 | -0.33 | +0.00 | -0.67 | +0.27 | -0.13 | +0.00 | +0.10 | +0.37 |
| 5MK | -0.33 | -0.20 | +0.00 | +0.00 | -0.33 | +0.00 | -0.87 | -0.03 | -0.13 | +0.10 | -0.03 | +0.00 |
| 5MP | -0.67 | +0.50 | -0.17 | +0.00 | -0.67 | -0.17 | +0.13 | +0.50 | -0.17 | +0.07 | +0.47 | +0.47 |

## C. Distancias donde Kyo tiene ventaja (familia `contest`)

Para cada distancia, las normales de Kyo con mejor y peor puntaje contra el conjunto de normales de Cammy (media de las 12). Una distancia con puntaje positivo es una distancia donde alguna normal de Kyo gana mas de lo que pierde.

| Distancia | Mejores | Peores | Ventaja de Kyo |
|---|---|---|---|
| 40 | 2LP (+0.33), 2LK (+0.33), 5MP (+0.27) | 2HK (-0.43), 5HP (-0.92) | si |
| 50 | 2LP (+0.33), 2LK (+0.33), 5MP (+0.27) | 2HK (-0.43), 5HP (-0.87) | si |
| 60 | 2LP (+0.35), 2LK (+0.35), 5MP (+0.30) | 2HK (-0.42), 5HP (-0.80) | si |
| 70 | 2LP (+0.42), 2LK (+0.38), 2MP (+0.27) | 5HP (-0.68), 5MK (-0.77) | si |
| 80 | 2LP (+0.38), 2LK (+0.38), 2MP (+0.23) | 5HP (-0.75), 5MK (-0.77) | si |
| 90 | 2LK (+0.43), 2LP (+0.38), 2MP (+0.23) | 5HP (-0.75), 5MK (-0.77) | si |
| 100 | 2LK (+0.32), 2LP (+0.28), 2MP (+0.20) | 5HP (-0.75), 5MK (-0.77) | si |
| 110 | 2LK (+0.38), 2MP (+0.28), 2LP (+0.10) | 5MK (-0.68), 5HP (-0.68) | si |
| 120 | 2MP (+0.38), 5LK (+0.13), 2LP (+0.10) | 5HP (-0.47), 5MK (-0.48) | si |
| 130 | 2HK (+0.43), 2MP (+0.28), 2LK (+0.22) | 5MK (-0.35), 5HP (-0.43) | si |
| 140 | 2HK (+0.52), 5HK (+0.22), 2MK (+0.08) | 5LK (-0.27), 5HP (-0.48) | si |
| 150 | 2HK (+0.32), 2MK (+0.13), 5HK (+0.12) | 5MK (-0.20), 5HP (-0.30) | si |
| 160 | 2HK (+0.38), 5HK (+0.17), 2MK (+0.05) | 5MK (-0.08), 5HP (-0.13) | si |
| 170 | 2HK (+0.52), 5HK (+0.20), 5MP (+0.18) | 5MK (-0.05), 2HP (-0.10) | si |
| 180 | 2HK (+0.40), 5MP (+0.28), 5HP (+0.25) | 2LP (+0.03), 5LK (+0.00) | si |

## D. La presion de Cammy y como responder (familia `pressure`)

Cammy ataca con cada jugada y Kyo responde con cada opcion (empieza `retraso` frames despues). La tabla muestra, por ataque, que paso en promedio cuando Kyo guarda y la mejor respuesta de Kyo por tramo de distancia (puntaje de Kyo).

| Ataque de Cammy | Kyo mantiene atras (o abajo-atras si es bajo): guardia / JD / recibe | Adv. de Cammy tras guardia | tras JD | tras hit | Mejor respuesta 60-80 | 100-120 | 140-160 |
|---|---|---|---|---|---|---|---|
| 236HK (agachado) | 22 / 2 / 0 | -13 | -14 | - | 623HP (+1.00) | 623HP (+1.00) | 623HP (+0.50) |
| 236LK (agachado) | 22 / 2 / 0 | -10 | -18 | - | 623HP (+1.00) | 623HP (+1.00) | 623HP (+0.62) |
| 2HK (agachado) | 8 / 8 / 0 | -4 | -9 | - | 623HP (+0.50) | 623HP (+0.50) | 623HP (+1.00) |
| 2HP | 0 / 9 / 3 | - | +0 | +4 | 623HP (+0.00) | 623HP (+0.50) | 623HP (+1.00) |
| 2MK (agachado) | 0 / 8 / 8 | - | -3 | +1 | crouch_block (-0.50) | crouch_block (-0.50) | 623HP (+1.00) |
| 2MK>236HK (agachado) | 0 / 8 / 8 | - | -14 | - | 623HP (-0.50) | 623HP (-0.50) | 623HP (+1.00) |
| 2MP (agachado) | 0 / 7 / 4 | - | +2 | +7 | crouch_block (-0.50) | 623HP (+0.75) | 623HP (+0.12) |
| 2MP>236HK (agachado) | 0 / 7 / 4 | - | -14 | - | 623HP (-0.50) | 623HP (+0.75) | 623HP (+0.12) |
| 5HK | 3 / 15 / 2 | -4 | -8 | -4 | 623HP (+0.00) | 623HP (+0.50) | 623HP (+0.75) |
| 5HP | 0 / 7 / 5 | - | +3 | +8 | crouch_block (-0.50) | 623HP (+0.50) | 623HP (+0.88) |
| 5HP>236HK | 0 / 7 / 5 | - | +3 | +8 | 623HP (-0.50) | 623HP (+0.50) | 623HP (+0.88) |
| 5LP>236HK | 0 / 6 / 6 | - | - | - | 2LP (+0.00) | 623HP (+0.12) | 623HP (+0.25) |
| 5MK | 4 / 15 / 1 | +1 | -2 | +1 | 623HP (+0.25) | 623HP (+0.50) | 623HP (+0.75) |
| 5MK>236HK | 4 / 15 / 1 | +1 | -2 | +1 | 623HP (+0.25) | 623HP (+0.50) | 623HP (+0.75) |
| 5MP | 0 / 8 / 8 | - | +1 | +5 | 2LP (-0.25) | 2LP (+0.00) | 623HP (+0.75) |

Una ventaja negativa de Cammy tras guardia o JD significa que Kyo puede castigar o pasar a atacar. Las respuestas se prueban con retrasos 0/2/4/6 frames, asi que una respuesta tardia puede perder aunque sea buena; el puntaje solo cuenta quien hace danio primero. Las normales de Cammy que son bajas (`2MK`, `2HK`, `2HP`) no se guardan de pie: por eso su columna de guardia es 0 y hay que usar `crouch_block`.

## E. Ventanas de JD y de guardia (familias `jd_sweep` y `guard_sweep`)

El defensor empieza a mantener atras `offset` frames despues del inicio del ataque; el contacto ocurre en el frame `contacto`. `frames antes` = contacto - (4 + offset) = cuantos frames antes del contacto se pulso atras (0 = en el mismo frame del contacto, negativo = despues). Resultado: B = guardia normal, J = just defend, H = recibe el golpe, P = parry.

**JD de Kyo (mantiene atras, K-groove) contra el ataque de Cammy**

| Ataque | Distancia | Contacto (frame) | Guardia normal: frames antes | JD: frames antes | Parry: frames antes | Recibe golpe: frames antes |
|---|---|---|---|---|---|---|
| 236HK | 70 | 15 | - | - | - | -4..14 |
| 236HK | 90 | 15 | - | - | - | -4..14 |
| 2HP | 70 | 9 | 6..8 | 0..5 | - | -10..-1 |
| 2HP | 90 | 9 | 6..8 | 0..5 | - | -10..-1 |
| 2MK | 70 | 7 | - | - | - | -12..6 |
| 2MK | 90 | 7 | - | - | - | -12..6 |
| 5HK | 70 | 8 | 6..7 | 0..5 | - | -11..-1 |
| 5HK | 90 | 10 | 6..9 | 0..5 | - | -9..-1 |
| 5HP | 70 | 6 | 5..5 | 0..4 | - | -13..-1 |
| 5HP | 90 | 8 | 6..7 | 0..5 | - | -11..-1 |
| 5MK | 70 | 10 | 6..9 | 0..5 | - | -9..-1 |
| 5MK | 90 | 10 | 6..9 | 0..5 | - | -9..-1 |

**JD agachado de Kyo (mantiene abajo, K-groove) contra los ataques bajos de Cammy**

| Ataque | Distancia | Contacto (frame) | Guardia normal: frames antes | JD: frames antes | Parry: frames antes | Recibe golpe: frames antes |
|---|---|---|---|---|---|---|
| 2HK | 70 | 11 | 5..10 | 0..4 | - | -8..-1 |
| 2HK | 90 | 11 | 5..10 | 0..4 | - | -8..-1 |
| 2MK | 70 | 7 | 5..6 | 0..4 | - | -12..-1 |
| 2MK | 90 | 7 | 5..6 | 0..4 | - | -12..-1 |

**guardia normal de Cammy (mantiene atras, C-groove, sin JD) contra el ataque de Kyo**

| Ataque | Distancia | Contacto (frame) | Guardia normal: frames antes | JD: frames antes | Parry: frames antes | Recibe golpe: frames antes |
|---|---|---|---|---|---|---|
| 2HP | 70 | 8 | 0..7 | - | - | -11..-1 |
| 2HP | 90 | 8 | 0..7 | - | - | -11..-1 |
| 2MK | 70 | 10 | - | - | - | -9..9 |
| 2MK | 90 | 10 | - | - | - | -9..9 |
| 5HK | 70 | 10 | 3..9 | - | - | -9..2 |
| 5HK | 90 | 10 | 0..9 | - | - | -9..-1 |
| 5HP | 70 | 10 | 0..9 | - | - | -9..-1 |
| 5HP | 90 | 10 | 0..9 | - | - | -9..-1 |
| 5LP | 70 | 6 | 0..5 | - | - | -13..-1 |
| 5LP | 90 | 6 | 0..3 | - | - | -13..-1 |
| 5MK | 70 | 10 | 0..9 | - | - | -9..-1 |
| 5MK | 90 | 10 | 0..9 | - | - | -9..-1 |

**Parry** (corrida `parry_check`: el mismo personaje con P-groove, toque de adelante de 1 frame)

| Ataque | Distancia | Contacto (frame) | Parry: frames antes | Recibe golpe: frames antes |
|---|---|---|---|---|
| 2HP | 70 | 9 | 0..7 | -10..8 |
| 2HP | 90 | 9 | 0..7 | -10..8 |
| 5HK | 70 | 8 | 0..7 | -11..-1 |
| 5HK | 90 | 10 | 0..7 | -9..9 |
| 5HP | 70 | 6 | 0..5 | -13..-1 |
| 5HP | 90 | 8 | 0..7 | -11..-1 |
| 5MK | 70 | 10 | 0..8 | -9..9 |
| 5MK | 90 | 10 | 0..7 | -9..9 |

**Lectura sobre la hipotesis "JD y parry salen un frame antes que la guardia"** (calculada de las tablas de arriba): 
el limite tardio (cuantos frames antes del contacto, como minimo, hay que haber pulsado atras) es 0 para la guardia normal y 0 para el JD; el limite temprano es 5 frames antes para el JD (pulsar antes da guardia normal, no JD).
Es decir, **no hay un frame de ventaja del JD sobre la guardia por el lado tardio**: pulsar en el mismo frame del contacto funciona para los dos y un frame despues ya no funciona para ninguno. Lo que el JD tiene es una ventana corta pegada al contacto.

## G. Cancels de Cammy a Spiral Arrow (familia `reach`, corrida `cancel_check`)

La normal se entra y el motion `236HK` se completa `w` frames despues, contra un rival parado a distancia 55. `C` = el especial sale **despues** del contacto de la normal (cancel real); `W` = sale antes del contacto (cancel en el vacio); `N` = no sale (solo la normal). El numero es el dano total en centenas.

| Normal | w=0 | w=1 | w=2 | w=3 | w=4 | w=5 | w=6 | w=7 | w=8 |
|---|---|---|---|---|---|---|---|---|---|
| 2HK | W16 | W16 | N10 | N10 | N10 | N10 | N10 | N10 | N10 |
| 2HP | W16 | W16 | N10 | N10 | N10 | N10 | N10 | N10 | N10 |
| 2LP | C15 | C15 | C15 | C15 | C15 | C15 | C15 | C15 | N2 |
| 2MK | W16 | C20 | C20 | C20 | C20 | C20 | C20 | C20 | N7 |
| 2MP | W16 | C20 | C20 | C20 | C20 | C20 | C20 | C20 | N7 |
| 5HK | W16 | W16 | N12 | N12 | N12 | N12 | N12 | N12 | N12 |
| 5HP | C23 | C23 | C23 | C23 | C23 | C23 | C23 | C23 | C23 |
| 5LP | C15 | C15 | C15 | C15 | C15 | C15 | C15 | C15 | C15 |
| 5MK | W16 | W16 | C21 | C21 | C21 | C21 | C21 | C21 | C21 |
| 5MP | W16 | C20 | C20 | C20 | C20 | C20 | C20 | C20 | C20 |

Cancelan a Spiral Arrow despues del contacto: 2LP, 2MK, 2MP, 5HP, 5LP, 5MK, 5MP. No cancelan: 2HK, 2HP, 5HK.

## F. Estrategia base para Kyo (cruza B, C, D y E)

Tabla derivada, no una receta: por tramo de distancia, las mejores normales de Kyo contra el conjunto de normales de Cammy y las jugadas de Cammy que mas puntaje tienen contra ti. Solo es valida mientras Cammy elija entre las jugadas probadas.

| Distancia | Usa (puntaje de Kyo) | Respeta (puntaje de Cammy) |
|---|---|---|
| pegados (40-60) | 2LP (+0.34), 2LK (+0.34), 5MP (+0.28) | 2LP (+0.35), 5HP (+0.28), 2MK (+0.22) |
| cerca (70-90) | 2LK (+0.40), 2LP (+0.39), 2MP (+0.24) | 2LP (+0.51), 2MP (+0.40), 2LK (+0.38) |
| media (100-120) | 2MP (+0.29), 2LK (+0.23), 2LP (+0.16) | 2MK (+0.48), 2MP (+0.37), 2LK (+0.34) |
| media-larga (130-150) | 2HK (+0.42), 5HK (+0.17), 2MP (+0.11) | 2MK (+0.56), 5HK (+0.35), 2HK (+0.34) |
| lejos (160-190) | 2HK (+0.43), 5HK (+0.16), 5MP (+0.15) | 5HK (+0.11), 2MP (+0.05), 2LP (+0.03) |

## Limites de estas mediciones

- Solo normales, algunos especiales y un conjunto fijo de respuestas; el juego real tiene mas opciones (supers, throws, jump-ins, rolls).
- La frame data es **medida** con la convencion del markdown de referencia (no hay tabla externa para compararla); la consistencia interna es el unico control.
- Las distancias son entre centros; las cajas reales (hurtbox/pushbox) no se leen todavia (Fase 2.3 del plan).
- El estado inicial es el comienzo del round con vida y barras por defecto; con super o max mode los resultados cambian.
