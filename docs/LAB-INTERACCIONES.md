# Laboratorio de interacciones de CvS2 (Naomi)

Un runner sin ventana que prueba miles de combinaciones "jugada de P1 contra respuesta de P2" a distintas distancias, mide el
resultado de cada una y lo escribe en un CSV; un segundo paso lo resume. Sirve para estudiar un matchup con datos del propio
juego en vez de a ojo. El diseño y las decisiones estan en `PLAN-LAB-INTERACCIONES.md`; los resultados del piloto
(Kyo K-groove contra Cammy C-groove) en `docs/lab/kyo_cammy/summary.md`.

## Como se usa

```sh
scripts/build_wasm_game.sh                      # una vez (o al cambiar ps3/wasm_port/lab.inc.c): build/gib/cvs2_w2c
scripts/lab_pilot.sh                            # el piloto completo, ~4 min, deja todo en docs/lab/
# o a mano:
python3 tools/lab/lab.py run tools/lab/configs/kyo_cammy.json --out build/lab/kyo_cammy
python3 tools/lab/summary.py build/lab/kyo_cammy --reach2 build/lab/cammy_kyo --cancel build/lab/cancel_check
```

Necesita `arcade/SNKGD_SL.BIN` (la imagen Naomi JP, ver README) y Python 3 (solo libreria estandar). El binario corre en x86 sin
Docker; Docker solo hace falta para compilarlo.

## Como funciona

1. `cvs2_w2c` (el mismo juego que corre en la PS3, compilado a x86 por wasm2c) arranca **una vez** con `CVS2_LAB=run`: mete monedas,
   pulsa start de los dos lados, confirma la seleccion y, justo antes de que se cargue el combate, escribe en `PLAYER_WORK`
   los personajes y grooves pedidos (`CVS2_LAB_FORCE=16:5,12:0` = personaje 16 con groove 5 contra personaje 12 con groove 0).
2. Cuando el round esta vivo (`Sys->fight_stop == 0` y los dos libres) hace un `fork()` **por experimento**. El hijo es una copia
   exacta del estado, asi que no hace falta ningun savestate. Coloca a los luchadores a la distancia pedida, corre los guiones de
   inputs y escribe una traza CSV por frame (posicion, rutinas, vida, hit-stop, caja de ataque activa, guardia, stun...).
3. `lab.py` analiza cada traza con `labtrace.py` (clasifica los frames, mide startup/active/recovery y ventaja, decide quien gano)
   y escribe `results.csv`: una fila por experimento. `summary.py` agrega ese CSV.

Los offsets de `PLAYER_WORK` y `SYSTEM_WORK` se generan de los comentarios de la decompilacion
(`tools/lab/gen_offsets.py` -> `ps3/wasm_port/lab_offsets.h`); no hay direcciones escritas a mano.

## Replicabilidad

- **Determinista**: el reloj del juego sigue los frames y el RNG arranca igual en cada fork. Comprobado: dos corridas de 840
  experimentos dieron `results.csv` identicos byte a byte.
- Cada fila lleva `config_hash` (SHA-1 del JSON de la config). La config + la imagen del ROM definen el resultado.
- Los datos publicados son medidas (numeros), no datos del juego.

## Definir experimentos

Un JSON (ver `tools/lab/configs/*.json`, generados por `make_kyo_cammy.py`): personajes y grooves, `moves1`/`moves2` (nombre -> guion de
inputs) y una lista de experimentos de estas familias:

| Familia | Que hace | Para que sirve |
|---|---|---|
| `reach` | un movimiento de P1 contra un P2 parado / que guarda, por distancia | frame data y alcance |
| `contest` | cada movimiento de P1 contra cada uno de P2, con desfase de inicio | que boton le gana a cual |
| `pressure` | P2 ataca, P1 responde con cada opcion y retraso | como responder a una presion |
| `jd_sweep` | P2 ataca, P1 empieza a mantener un input en cada frame de una ventana | ventana de JD / parry |
| `guard_sweep` | P1 ataca, P2 mantiene un input desde cada frame | ventana de la guardia normal |

**Guiones de inputs** (palabras separadas por espacios; ver `lab.inc.c`): `2 3 6HP` = un cuarto de circulo y puño fuerte; `4*60` = atras 60 frames;
`.*20` = neutro 20 frames; `2MK*1` = agachado + patada media un frame. El `6` es siempre "hacia el rival". Botones `LP MP HP LK MK HK`.

Para otro matchup: copiar `make_kyo_cammy.py`, cambiar `char`/`groove` (numeros de `include/fighter.h`: Cammy 12, Kyo 16; groove 0 C, 1 A, 2 P,
3 S, 4 N, 5 K) y los guiones de movimientos. Los inputs de especiales se descubren probando candidatos en el runner y mirando
`pl_sp_kind` y el dano (asi se hizo para Kyo y Cammy).

## Columnas de `results.csv`

`exp_id, config_hash, family, experiment` identifican la fila. `p1_char, p1_groove, p2_char, p2_groove, distance, side` son la situacion;
`p1_move, p2_move, offset` lo que se probo (`offset` = frames de desfase, o retraso de la respuesta, o frame desde el que se mantiene el input).
Resultado: `winner` (quien hizo danio primero: `p1`, `p2`, `trade`, `none`), `outcome` (`p1_hit`, `p1_blocked`, `p2_jd`, `trade`, `neutral`...),
`p1_result`/`p2_result` (que paso con el golpe de cada uno: `hit`, `blocked`, `jd`, `parry`, `counter`), `contact_frame`,
`p1_startup/active/recovery`, `advantage_p1/p2` (frames, positivo = favorable al atacante; vacio si lo lanzan al aire), danos, stun, `knockdown_*`,
`p1_sp_frame/p2_sp_frame` (primer frame en un especial) y los valores finales de vida y posicion.

Convencion de `outcome`: `p2_jd` significa "el golpe de P2 fue Just Defended por P1".

## Que se midio y como se leyo cada cosa

Todo sale de campos de `PLAYER_WORK` (comentados en `build/gib/repo/include/pl_work.h`):

- **Caja de ataque activa**: `cg_adrs` apunta al frame de animacion y su byte `+9` (`atck_no`) es distinto de 0 mientras el ataque esta fuera.
- **Golpe / guardia**: `att_hit_ok` del atacante vale 1 si conecta y -1 si lo guardan; el defensor marca `guard_flag`. **Parry**: `att_hit_ok = -2`, el defensor queda en
  `routine_2 = 13` y el atacante congelado ~16 frames. **JD**: el defensor queda en `routine_2 = 18` sin stun (`block_flag = -1` dura un solo frame).
- **Libre**: `routine_1 = 0` y `routine_2` en parado, agachado, caminando, pose de guardia (0, 1, 2, 4, 6); el hit-stop (`hit_stop`, `hit_stop2`) no cuenta.

## Hallazgos del piloto (resumen; el detalle esta en `docs/lab/kyo_cammy/summary.md`)

- **Spiral Arrow** (`236K` de Cammy): no se guarda de pie; agachado se guarda y la deja en -10 a -13 frames (castigable).
- **Cancels a Spiral Arrow**: cancelan despues del contacto 5LP, 2LP, 5MP, 2MP, 2MK, 5MK y 5HP; **no** cancelan 5HK, 2HP ni 2HK.
- **Ventanas** (frames antes del contacto en que se pulsa atras): JD 0 a 5; guardia normal cualquier momento hasta el mismo frame del contacto; parry (toque adelante) 0 a 7-8.
  **La idea de que JD o parry salgan un frame antes que la guardia no se confirmo**: el limite tardio es el mismo para los tres.
- Cobertura de las normales de Kyo y Cammy: startup/active/recovery y ventaja medidos (tablas A y A2 del resumen).

## Limites

- La frame data es **medida**; no hay una tabla externa a mano para compararla. El control es la consistencia interna (la caja aparece en el frame del golpe, M > L en recovery, etc.).
- Los guiones de P2 son escritos a mano: el lab no dice "como se juega el matchup", dice cuanto valen las opciones probadas.
- Las cajas (hurtbox, pushbox) todavia no se leen; las distancias son entre centros de los luchadores.
- Los proyectiles se detectan por `shot_hit_ok` pero no tienen startup propio (no hay caja de ataque del cuerpo).
- No cubre supers, throws, jump-ins (el script existe pero no entra en las tablas), rolls ni el estado con barras llenas.

## Entrenamiento en la PS3 (fase 5)

Se maneja desde el menu, **sin reiniciar el juego**: SELECT sostenido abre el menu, `Opciones > Entrenamiento` y los cambios valen al volver
(se guardan en `config.ini`: `entr_lectura`, `entr_medidor`, `entr_vida`, `entr_super`, `entr_reloj`). Un `training.txt` vacio en `USRDIR` sigue
encendiendo la lectura al arrancar.

| Opcion | Que hace |
|---|---|
| Lectura en pantalla | franja bajo las barras de vida: estado de cada luchador, `S/A/R` del movimiento, como se tomo el ultimo golpe (golpe, guardado, JD, PARRY) y `VENT P1 +n` tras cada contacto, y una barra desde el centro (verde hacia P1 si P1 esta adelante, roja hacia P2; 6 px por frame, maximo 20) |
| Medidor de frames | dos filas de 60 cajitas (P1 y P2), una por frame sin hit-stop compartido: verde arranque, rojo activo, azul recuperacion, amarillo golpeado, naranja guardia, gris aire, violeta otros, oscuro libre |
| Cajas de golpe (hitboxes) | azul = cajas de cuerpo (donde te pegan), rojo = caja del golpe activo, verde = caja de empuje. Salen de lo mismo que prueba `hit.c` (`body_box_tblN[frame_box->body_boxN]`, `hit_data_tbl[atck_no].box`, `push_box_tbl`) y se proyectan con la camara del juego: `cvs2_hitboxes` (en `wasm_host.c`) llama a `cam_matrix_set(0)` y `nlScreenPoint(x*1.625, y*2, -1)`, igual que `spr_pos_get` de los sprites. Comprobado en x86 sobre una captura (las cajas coinciden con los luchadores y la punta de la patada); en el lab, la opcion de trabajo `shot=<frame>` guarda la imagen y las cajas |
| Rival (dummy) | sustituye al mando 2: `Quieto`, `Guarda de pie` (mantiene atras) o `Guarda agachado` (abajo-atras); atras es la direccion contraria a P1. Con K groove mantener atras tambien hace JD. En x86: 5MK de Kyo contra guarda de pie = guardado, 2MK (golpe bajo) solo lo guarda el agachado |
| Vida infinita | rellena la vida de un luchador cuando queda libre (no corta los combos) |
| Barra de super llena | pone la barra en 3 niveles (144); en grooves con otra barra puede quedar a medias |
| Reloj detenido | mantiene el reloj del round en 99 (`round_time` es decimal: 98 al empezar) |

El clasificador es el del lab (`ps3/wasm_port/train.h`), asi que los numeros coinciden con `results.csv` (comprobado en x86 con `CVS2_TRAIN_TEST=1`).
En la consola se vio funcionar el dibujo con la lectura (release 49/50: franja sobre el combate real); el panel salia gris opaco por usar el shader
`P_DECA` (mezcla con la niebla y escribe alfa 0) y se cambio a `P_DEC`. **Verificado en la consola con la release 61**: franja translucida, medidor de colores y cajas de cuerpo/empuje en combate real (`docs/lab/view/ps3_pelea_release61.png`); coste 2,4 ms por frame con todo activo y 60 fps. Las cajas van en una capa de 320x240 y la franja se redibuja como maximo cada 3 frames porque la copia a la memoria de video es lo caro; las llamadas al modulo (`cvs2_hitboxes`) van antes de arrancar el hilo del sonido. **Pendiente**: la caja roja del golpe activo y los trucos aun no se vieron en la consola; el dummy no repite un golpe ni cambia segun la situacion.

### Pantallazos sin consola (x86)

`tools/lab/view.py` corre un experimento y guarda un pantallazo de **lo que se veria en la consola**: la imagen del juego con la franja de lectura, el
medidor, la barra de ventaja y las cajas, dibujados con el mismo codigo que usa la app (`ps3/wasm_port/train_view.h`). Es lo que se uso para ajustar la posicion
(la franja empieza bajo las barras de vida y el reloj, fila 100 de 480) y las etiquetas.

```sh
python3 tools/lab/view.py tools/lab/configs/kyo_cammy.json --p1 5MK --dist 90 --frame 13 --out build/lab/view --name contacto
python3 tools/lab/view.py tools/lab/configs/kyo_cammy.json --p1 5MK --dist 90 --frame 70 --out build/lab/view --name guardado --dummy 2
```

Ejemplos en `docs/lab/view/`: `contacto_5MK.png` (la caja roja del 5MK de Kyo en la punta de la patada y las azules/verdes de cuerpo y empuje, con el rival en `golpeado`) y
`guardado_5MK.png` (el rival con el dummy `guarda de pie`: medidor de P1 con arranque, activo y recuperacion, el de P2 en naranja de guardia, y `VENT P1 -1`).
Lo unico que no se comprueba asi es el pase del RSX que mezcla las capas con el alfa (la franja de lectura si se vio en la consola con las releases 49 y 50).
