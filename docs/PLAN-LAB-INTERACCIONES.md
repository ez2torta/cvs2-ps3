# Plan: training mode y laboratorio de interacciones para CvS2 Naomi

Estado (2026-12-02): **fases 0 a 4 hechas** para el matchup piloto; la fase 5 (overlay en la PS3) hecha y verificada en la consola (releases 58 a 61). Como se usa y
lo que se midio: `LAB-INTERACCIONES.md`; resultados: `docs/lab/kyo_cammy/summary.md`. Este documento queda como registro del diseño:
lo que se vio en el código fuente está marcado como **leído**; las desviaciones del plan estan en la seccion 12.

Referencia de diseño: `training_internals.md` (training mode de SFA3 en cps2-recomp). La capa común (frame data,
input display, combos, dummy, conversión de cajas a píxeles) se reutiliza. Lo que cambia es la descripción del juego
y los hooks.

## 1. Objetivo

1. **Training mode** con frame data, hitboxes, input display, combo readout y dummy.
2. **Laboratorio de interacciones**: un runner sin ventana que prueba muchas combinaciones (jugada de P1 contra
   respuesta de P2, a una distancia dada), mide el resultado de cada una y escribe un CSV. Un segundo paso resume el CSV
   en "qué conviene hacer en este matchup".

El lab va primero. Necesita la misma medición de frame data y de cajas que el training, así que se construye sobre la
misma capa. El overlay en la PS3 viene después.

## 2. Dónde corre cada cosa

| Pieza | Dónde | Por qué |
|---|---|---|
| Lab (experimentos en masa) | `cvs2_w2c` en x86, sin ventana (`ps3/wasm_port/harness.c`) | Corre más rápido que tiempo real y se pueden lanzar muchos procesos en paralelo |
| Training con overlay | PS3 (y SDL en PC para probarlo) | Es lo que se juega |
| Lógica común | C, un solo código para las dos | Lo mismo que mide el lab es lo que muestra el overlay |

**Leído**: el harness ya expone `cvs2_input(p1, p2, coin)` y `cvs2_frame()`, y tiene un guion de pulsaciones
(`CVS2_PRESS`). No hay overlay ni lectura de memoria del juego todavía.

## 3. El juego es el decompilado, no una RAM desconocida

El mapa de memoria sale de `build/gib/repo/include/pl_work.h` (`PLAYER_WORK`, con offsets y comentarios). Ya trae:
`hit_stop`, `hit_stop2`, `att_hit_ok`, `guard_flag`, `counter_hit`, `combo_dm_cnt`, `stun_point`, `guard_point`,
`dm_rl`, `routine_0..3` y los campos de just defend (`jd_nml`, `jd_sit`, `jd_jmp` y sus `_ng`).

Dos opciones para leer eso desde el lab:

- **A (recomendada)**: leer la memoria lineal de la instancia wasm desde el harness, con las direcciones de los
  símbolos del `.wasm`. No toca el juego, el riesgo es bajo.
- **B**: añadir *hooks* al C del juego (como los de la sección 1.2 del markdown). Hace falta solo para observar
  eventos que no dejan huella en el estado (p. ej. el instante exacto de un golpe). Se deja para cuando A no alcance.

**Pendiente**: ubicar la dirección de los dos `PLAYER_WORK` (P1 y P2 en punta) y la de las cajas de golpe. Se hace
leyendo `src/work.c`, `src/hit.c` y la tabla de símbolos.

## 4. Estados "puede actuar" en CvS2

El markdown ya avisa que `canAct` debe reflejar lo que el juego considera libre. Para CvS2 la lista incluye:

- parado, agachado, caminando (como en SFA3);
- dash / run, roll y parry: hay que revisar cuáles cuentan como libres;
- **just defend** (aporte del usuario): sus campos son `jd_nml` / `jd_sit` / `jd_jmp` (frames en que el JD está
  listo) y `jd_*_ng` (frames hasta poder reintentar). **Leído**: en `pl_sub.c:1437` el JD se abre al pulsar "atrás"
  desde neutro y pone `jd_nml = 8`; los contadores bajan en `pl_nml.c:680`.
- **Parry** (P-groove, `blocking_ok`): **leído** en `pl_sub.c:1371` (`blocking_ck`). Adelante (o abajo, o adelante en
  el aire) desde neutro abre una ventana `block_nml` / `block_sit` / `block_jmp` de **6 frames**, con **24 frames**
  hasta poder reintentar (`block_*_ng`). Si sueltas la dirección, la ventana se alarga (+5 en el suelo, +3 en el
  aire). Tras un parry, `auto_block_timer = 6`.
- **JD** (K-groove, `just_defence_ok`): **leído** en `pl_sub.c:1431` (`jd_sw_set`). Atrás desde neutro abre una
  ventana `jd_nml` de **8 frames**; abajo+atrás abre `jd_sit`; el salto usa `jd_jmp`. Al soltar atrás, los tres
  reintentos se bloquean 8 frames (`jd_*_ng`). La decisión de si el golpe es JD está en `hit.c:~2195` (`jd_ok_ck`).
- **Hipótesis del usuario, sin confirmar**: JD y parry se pueden hacer un frame antes de lo que se puede guardar normal.
  El código da el *tamaño* de cada ventana, pero no dice por sí solo en qué frame exacto se evalúa cada una respecto al
  guard normal. Se mide con un experimento del lab: mismo golpe, P2 pulsa en cada frame de una ventana, y se registra
  en cuál se obtiene guard normal, JD o parry. El resultado va al CSV de ventanas (sección 7).
- El juego trae su propio dummy de entrenamiento con guardia automática (`auto_block_timer`, `auto_jd_timer`,
  `dummy_guard` 4 a 7). Es útil como referencia: si el lab y esa lógica discrepan, hay que entender por qué.

Cada groove cambia esto (`just_defence_ok`, `gc_attack_ok`, `gc_roll_ok`, `air_guard_ok`), así que el CSV siempre
registra el groove de cada jugador.

## 5. Fases

### Fase 0: banco de pruebas (sin lógica de lab todavía)
1. Reproducir el arranque por script hasta un combate (`CVS2_PRESS`) en `cvs2_w2c` y fijar la semilla del RNG.
2. Leer `PLAYER_WORK` de P1 y P2 cada frame y volcarlo a un log.
3. **Salida**: log legible de posición, vida, rutina y `hit_stop` para un combate corto.

### Fase 1: estado inicial reproducible
1. Arrancar una vez hasta el inicio del round y, para cada experimento, **hacer `fork()` del proceso**: el hijo es una
   copia exacta del estado y no necesita guardar ni restaurar nada a mano. Hace de savestate.
2. Colocar a los jugadores (distancia, lado) escribiendo posiciones tras el fork, como hace "Start over" del markdown.
3. **Riesgo**: que el RNG o el audio del juego rompan la reproducibilidad. Se prueba corriendo el mismo experimento 20
   veces y comparando hashes del estado. Si falla, se fija el RNG o se desactiva el sonido en el lab.

### Fase 2: medición (la capa común del markdown)
1. `StepView` de CvS2 a partir de `PLAYER_WORK` (sección 4.1 del markdown).
2. `Classify` y ventaja (secciones 4.2 y 4.3), sin cambios.
3. Cajas de golpe, hurt y push (sección 5 del markdown): formato por descubrir en `hit.c` / `hit_work.c`.
4. **Validación**: startup/active/recovery de 3-4 movimientos de frame data conocida. Si no coincide, no se sigue.

### Fase 3: el lab
1. Definición de experimentos en un archivo (sección 6).
2. Runner: por cada experimento, fork, colocar, aplicar los scripts de inputs de P1 y P2, correr N frames, medir.
3. Salida: `results.csv` (una fila por experimento) y `windows.csv` (ventanas de input).
4. Paralelo: varios procesos, cada uno con su propio fork.

### Fase 4: resumen
Un script de Python que lee `results.csv` y produce `summary.csv` y un markdown con las conclusiones (sección 8).

### Fase 5: training mode en PS3
Overlay (cajas, frame meter, input display) sobre el render del RSX, dummy por reescritura de inputs. Recién aquí se
tocan los hooks del lado de la PS3. **No se detalla todavía**: depende de lo que enseñe el lab.

## 6. Definición de un experimento

Archivo YAML (o JSON), uno por matchup, para que cualquiera lo reproduzca:

```yaml
matchup:
  p1: {char: Ryu, groove: C}
  p2: {char: Sakura, groove: P}
  stage: 0
seed: 1234
distances: [40, 60, 80, 100, 140]      # entre cuerpos, en unidades del juego
sides: [p1_left]
p1_moves:                              # jugadas de P1, como scripts de inputs por frame
  - {name: "5LP", inputs: "LP"}
  - {name: "2MK", inputs: "2+MK"}
  - {name: "236HP", inputs: "..."}
p2_responses:                          # respuestas de P2, con retraso de reacción en frames
  - {name: "block_high", inputs: "4", delay: [0, 3, 6, 9]}
  - {name: "just_defend", inputs: "5>4", delay: [-2, -1, 0, 1]}
  - {name: "reversal_dp", inputs: "623LP", delay: [0, 1, 2]}
  - {name: "jump_back", inputs: "7", delay: [0, 3]}
  - {name: "nothing", inputs: ""}
frames_after: 90
```

El runner expande la grilla (distancia × jugada × respuesta × retraso). Cada fila lleva el hash del archivo y la
versión del ROM, para que dos corridas sean comparables.

## 7. CSV de resultados

Una fila por experimento.

| Columna | Qué es |
|---|---|
| `exp_id`, `seed`, `config_hash` | identificación y reproducibilidad |
| `p1_char`, `p1_groove`, `p2_char`, `p2_groove` | el matchup |
| `distance`, `side` | situación inicial |
| `p1_move`, `p2_response`, `p2_delay` | qué se probó |
| `outcome` | `p1_hit`, `p1_blocked`, `p1_jd`, `p1_whiff`, `trade`, `p2_hit`, `p2_reversal_wins`, `neutral` |
| `first_contact_frame` | frame del primer contacto |
| `p1_startup`, `p1_active`, `p1_recovery` | medidos |
| `advantage` | ventaja en frames al terminar (positivo = favorable a P1) |
| `damage_p1_dealt`, `damage_p2_dealt` | daño |
| `counter_hit` | si fue counter hit |
| `stun_delta` | cambio de stun |
| `p1_can_punish` | P1 pudo castigar o seguir presionando (derivado) |

`windows.csv` guarda, para barridos de un solo input (por ejemplo el retraso del JD), el frame en que cada resultado
empieza y termina. Sirve para verificar la hipótesis del JD de la sección 4.

## 8. Resumen del matchup

El paso de resumen agrupa las filas por `(distance, p1_move, p2_response)` y calcula, entre otros:

- tasa de cada `outcome` y la ventaja media;
- **mejor jugada de P1 por distancia**: la de mayor ventaja esperada contra el conjunto de respuestas de P2;
- **mejor respuesta de P2 por jugada**: la que más contrarresta;
- **jugadas dominadas**: las que nunca son la mejor a ninguna distancia;
- **empates y ciclos tipo piedra-papel-tijera**: pares jugada/respuesta donde A vence a B, B vence a C y C vence a A.

Sale un `summary.csv` (con la tabla de arriba) y un `summary.md` legible. Importante: las conclusiones valen solo
contra las respuestas definidas en el experimento. No son "cómo debería jugarse el matchup" en general, y el resumen
lo dirá así.

## 9. Riesgos y decisiones abiertas

| Riesgo | Mitigación |
|---|---|
| El RNG o el audio rompen el determinismo | Probar 20 repeticiones por experimento; fijar la semilla; si hace falta, sonido apagado en el lab |
| `fork()` no cubre algún estado de la instancia (hilos de audio, setjmp del driver de sonido) | Probar temprano en la Fase 1; alternativa: reiniciar desde el arranque (más lento) |
| Que `canAct` cuente mal parry, roll o dash | Validación con frame data conocida (Fase 2) |
| Los experimentos de P2 son escritos a mano | Se documenta; el lab sugiere, no decide |
| Combinatoria grande | Se limitan los retrasos y distancias; corridas en paralelo |
| Cajas de golpe en formato desconocido | Descubrir en `hit.c` antes de la Fase 2.3; el lab funciona sin hitboxes usando solo estados |

**Decidido**: el matchup piloto es **Kyo (K-groove) contra Cammy (C-groove)**; ver la sección 11.

**Abierto**: el combate que ya llega a pantalla en las pruebas es Ryu contra Sakura, no Kyo contra Cammy. Hay que
comprobar que el arranque por script puede elegir personaje y groove (selección en `select.c`); si no, se escribe
esa parte en la Fase 0.

## 10. Entregables por fase

| Fase | Entregable | Cómo se comprueba |
|---|---|---|
| 0 | Log de `PLAYER_WORK` en un combate | Los valores cambian al mover al personaje |
| 1 | Experimento repetible por `fork()` | 20 repeticiones con el mismo hash de estado |
| 2 | Frame data medida | Coincide con valores conocidos |
| 3 | `results.csv` de un matchup | Revisable a mano en 10 filas |
| 4 | `summary.csv` y `summary.md` | Las conclusiones se pueden rastrear a filas del CSV |
| 5 | Overlay en PS3 | Prueba en consola |

## 11. Matchup piloto: Kyo (K) contra Cammy (C)

### 11.1 Qué quiere sacar el usuario
- Practicar **posiciones**.
- Saber **qué botón le gana a qué botón**.
- Encontrar **distancias donde Kyo tiene ventaja**.
- Llegar a una **estrategia universal**: Cammy tiene botones muy largos y dominantes que cancelan a Spiral Arrow, así
  que Kyo debe sacar lo máximo de cada situación aunque el matchup sea desfavorable.

### 11.2 Qué le hace el groove a cada uno (a verificar leyendo los flags en ejecución)
- **Kyo, K**: tiene JD (`just_defence_ok`), roll (`gc_roll_ok`, `roll_type`) y MAX mode. El JD le da una herramienta
  contra los botones grandes de Cammy: el JD no gasta guardia y deja ventaja. Es el primer experimento.
- **Cammy, C**: cadenas (`chain_combo_ok`), supers por niveles, Alpha Counter (6+MP+MK de guardia). El lab debe
  registrar `chain_flag` para no mezclar un cancel de cadena con uno de especial.

### 11.3 Familias de experimentos (en orden)
1. **Mapa de normales**: cada normal de Kyo contra cada normal de Cammy, a distancias de 30 a 200. Para cada par:
   quién pega primero, trade, o whiff. Responde "qué botón le gana a cuál".
2. **Alcance efectivo**: por cada normal, el rango en que conecta y el rango en que **solo** conecta esa normal
   (espaciado). Son las zonas donde Kyo tiene ventaja de alcance, o donde Cammy la tiene sobre él.
3. **Cammy normal → Spiral Arrow**: para cada normal de Cammy que cancela a Spiral Arrow, qué ventaja deja en guard y a
   qué distancia es seguro / punible. Por cada una, si Kyo puede responder con JD, guard, roll, reversal o nada.
4. **JD frente a los botones de Cammy**: barrido de la ventana de JD (8 frames) contra cada normal y contra Spiral
   Arrow; ventaja con JD frente a ventaja con guard normal. Aquí se verifica también la hipótesis del frame
   adelantado.
5. **Posiciones**: neutral (ambos libres, a cada distancia) con una acción de cada lado. Responde "a esta distancia,
   ¿conviene avanzar, esperar, o pegar primero?".
6. **Plan universal**: el resumen cruza 1 a 5 y propone, por distancia, una acción base para Kyo y su respuesta a la
   acción base de Cammy. Se presenta como tabla, no como recomendación cerrada.

### 11.4 Lo que no se sabe todavía
- Los números de personaje de Kyo y Cammy (`pl_type`, de 0 a 47 en el struct; los SNK están en el segundo bloque de
  caras). Se leen del código (`chrdef.c`, tablas de personaje) antes de la Fase 0.
- Los inputs de cada movimiento (comandos de Kyo y de Cammy). Salen de `pl_main.c` y las rutinas de cada personaje; el
  lab usará inputs en notación numpad y los convertirá a bits del pad.
- Si la fuerza del dummy de Cammy (qué hace cuando no reacciona) afecta el resultado: el lab la fija a una acción
  explícita por experimento, nunca a "IA del juego".

## 12. Estado al terminar las fases 0 a 4 (2026-12-02)

| Fase | Resultado |
|---|---|
| 0 Banco de pruebas | Hecha. `cvs2_lab_addr` exporta las direcciones de `pl_work` y `sys_work`; offsets generados de los comentarios de la decompilacion |
| 1 Estado inicial | Hecha con `fork()`. Dos corridas del piloto completo (15.692 experimentos) dan `results.csv` identicos byte a byte |
| 2 Medicion | Hecha: startup/active/recovery, ventaja, resultado del golpe (hit, guardia, JD, parry, counter). **No** se leen las cajas (hurtbox/pushbox): la caja de ataque se detecta por el byte `atck_no` del frame |
| 3 El lab | Hecha: familias `reach`, `contest`, `pressure`, `jd_sweep`, `guard_sweep` |
| 4 Resumen | Hecha: `summary.csv` y `summary.md` |
| 5 Overlay PS3 | Hecha y verificada en x86, que es lo que se pidio con la consola apagada: `train.h` (clasificador del lab; reproduce el CSV), `train_view.h` (dibujo compartido con la app) y `tools/lab/view.py`, que compone pantallazos de lo que se veria (cajas, franja, medidor, barra de ventaja, dummy; ejemplos en `docs/lab/view/`). Menu `Opciones > Entrenamiento` en vivo, cheats y dummy; prueba de estres en x86 con todo activo desde el arranque sin colgarse. **Verificado en la consola (2026-12-02, release 61)**: el pase de mezcla del RSX con el alfa funciona para la franja translucida, el medidor de colores y las cajas (`docs/lab/view/ps3_pelea_release61.png`). Hallazgos del hardware: (1) las llamadas al modulo wasm desde la app no pueden ocurrir mientras corre el hilo del sonido (comparten el puntero de la pila): `trn_pre` va antes de `snd_kick`; esa carrera colgaba el juego al pelear; (2) la copia a la memoria de video es lo caro: la capa de cajas pasa a 320x240 y copia solo las filas que cambian, la franja se redibuja como maximo cada 3 frames; coste medido del entrenamiento 2,4 ms por frame (de 5 a 9 antes), el juego sostiene 60 fps |

Desviaciones del plan:
- Las configs son **JSON**, no YAML (no hay PyYAML en la maquina y el lab usa solo la libreria estandar).
- El selector de personaje no se maneja con inputs: se escribe `team_pl_type`, `groove`, `snk_groove` y `team_order` de `PLAYER_WORK` justo antes de que se
  cargue el combate (`CVS2_LAB_FORCE`). `team_pl_type` es el personaje a secas (Kyo 16, Cammy 12); el groove SNK lo marca `snk_groove`.
- `canAct` se definio por `routine_1/routine_2` (libre = parado, agachado, caminando, pose de guardia); el roll de K-groove no se identifico y no entra.
- El menu de training del juego **no** esta en el build Naomi (`TRAINING_WORK` esta bajo `TARGET_DC`); la logica de guardia automatica (`dummy_guard`, `auto_jd_timer`) si esta en el codigo compartido, pero el lab no la usa.
- Los especiales se identificaron probando candidatos de input y mirando `pl_sp_kind` y el dano; los nombres son solo el input.
- Hipotesis del JD / parry un frame antes: **no confirmada** (ver `LAB-INTERACCIONES.md`).

## 13. Peticiones del usuario tras ver la lectura en la consola (2026-12-02)

"Se ve mas o menos bien": activar y desactivar desde el menu sin reiniciar, algunos cheats, ver las hitboxes si se puede, el medidor de frames con
sus colores y cajitas, y que sea mas grafico.

| Pedido | Estado |
|---|---|
| Interruptores en el menu, en vivo | Hecho (`Opciones > Entrenamiento`, `cfg.tr_*`); verificado en x86 (pantallazos de `tools/lab/view.py`) |
| Cheats | Vida infinita (al quedar libre), barra de super, reloj detenido; verificado en x86 con `CVS2_TRAIN_CHEATS=1`: tras un 5HP de Kyo la vida de Cammy baja de 13600 a 12200 y vuelve a 13600 al quedar libre, la barra de super de P1 pasa de 0 a 144; el reloj se escribe en `round_time` (decimal, 98 al empezar) sin comprobar su efecto en pantalla |
| Medidor de frames con colores y cajitas | Hecho (60 cajitas por jugador); verificado en x86 (pantallazos de `tools/lab/view.py`) |
| Hitboxes | Hecho: cajas de cuerpo, de golpe y de empuje desde los datos del juego, proyectadas con su camara; correctas en x86 sobre una captura; verificado en x86 sobre pantallazos; la mezcla RSX verificada en la consola con la release 61 (la capa es de 320x240) |
| Mas grafico | Primer paso con el medidor; barras de ventaja y vista de las cajas quedan para despues |
| Dummy y barra de ventaja | Hechos (release 55): dummy quieto / guarda de pie / guarda agachado, comprobado en x86; barra de ventaja en la franja; verificado en x86 (pantallazos de `tools/lab/view.py`) |

Criterio de cierre acordado con el usuario (2026-12-02, consola apagada): "hacer las simulaciones todo en x86 sacando pantallazos". Con ese criterio las fases 0 a 5 y los
pedidos de la seccion 13 estan cerrados. El pase de mezcla con alfa del RSX para el medidor y las cajas quedo verificado en la consola con la release 61 (captura en `docs/lab/view/ps3_pelea_release61.png`).
