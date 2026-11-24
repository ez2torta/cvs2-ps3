# Cadena de arranque y maquina de estados de pantalla

Documenta lo aprendido al perseguir el bucle de titulo (2026-11-22).  Objetivo:
llegar a una partida 3D para poder medir VU1/GS reales.

## Resumen

Con la capa CD/DVD sobre la ISO del usuario, el HLE de tarjeta de memoria y el
arreglo de `ADXF_ReadNw`, el juego **sale** de la comprobacion de tarjeta
(estado 1), entra en el estado 2, carga datos reales del disco y **llega a
ejecutar VU1** (`mscal=300555`), algo que antes no ocurria nunca.  Ahora mismo
se queda en un bucle de `flTransSS`/`check_cache` a partir del frame ~3 121.

## El `work` principal

`gp` = `0x003f7c70`.  `gp-22272` (`0x3f2570`) es un **puntero** al struct de
trabajo del juego (normalmente `0x49d370`).

| offset | uso |
|---|---|
| `+0` | 1 = sistema listo |
| `+1` | **estado de pantalla** (indice de la tabla de `MainInit`) |
| `+2` | **paso del auto-load** (indice de `auto_load00..07`) |
| `+3` | 1 = primera entrada del paso (no reiniciar contadores) |
| `+4` | contador de frames del paso |
| `+8` | temporizador u16 del paso (p. ej. el de "pulsa START") |
| `+74`,`+75`,`+76` | flags de menu/demo |
| `+80` | sub-estado del paso |

### Tablas de despacho

| direccion | contenido |
|---|---|
| `0x3f17f8` | `MainGame`: `{game_root_init, game_root_main, ...}` |
| `0x3f1800` | `MainInit`: `[0]=init_system [1]=init_exit [6]=type00_move` |
| `0x39a530` | `game_root_main`: `initialize, select_main, game_main, ...` |
| `0x3bb490` | `auto_load00..07` (paso del auto-load) |

### `auto_load01..07`

- `auto_load01` → `Vms_check_unit` (**comprobacion de tarjeta de memoria**).
  Si la tarjeta existe salta a `auto_load02`; si no, se queda mostrando el
  mensaje y reintentando.
- `auto_load05` es el "pulsa START": lee el *flanco* de los dos pads
  (`0x49d5d4` y `0x49d5e8`, campo `+4` del struct de teclas de `CS_IORead`)
  y con `mascara 0xcff0` decide avanzar al estado `0x10`.

## Pad: la cadena completa funciona

Verificado con `CVS2_PAD_CHAIN=1` (imprime `src`, tabla de pads y struct de
teclas cada frame).  Recorrido real del dato:

```
scePadRead (HLE, activo-bajo)          -> 0x45f850 + 4*pad
PADRead_for_PS2  0x136420              -> 0x45f260 + 12*pad
tarPADRead       0x1362f0              -> 0x45f6e0 + 0x34*pad   (bits 0..3 y 16..)
mlPADGetALL      0x2d8df0              -> 0x54abd0 + 0x88*pad
flupdate_pad_button_data 0x2d95a0      -> copia + detecta flancos
CS_IORead        0x13bcd0              -> 0x49d5d0 + 0x14*pad
```

Mapa empirico (pulsando un boton cada 60 frames y leyendo `0x54abd8`):

| boton | bit que ve el juego |
|---|---|
| UP | `0x0001` |
| DOWN | `0x0002` |
| LEFT | `0x0004` |
| RIGHT | `0x0008` |
| CROSS | `0x0010` |
| CIRCLE | `0x0020` |
| TRIANGLE | `0x0200` |
| SQUARE | `0x0100` |
| L1 | `0x0400` |
| R1 | `0x0800` |
| SELECT | `0x4000` |
| START | `0x8000` |

`0x49d5d0+0` = teclas actuales, `+2` = anteriores, `+4` = **flanco de bajada
nueva pulsacion** (lo que usa el "pulsa START"), `+6` = flanco de soltar.

Nota: mantener START desde el frame 0 consume el flanco antes de que exista la
pantalla; hay que pulsarlo cuando el juego ya dibuja el titulo.

## Tarjeta de memoria (HLE)

`plat/pc/plat.c` responde a `sceMc*`:

- por defecto **no hay tarjeta**: `sceMcGetInfo` → `-1`, el resto `-1`;
- `CVS2_MC=card` simula tarjeta presente;
- `sceMcSync` → 1 (completado) y escribe el resultado en `*result`.

Antes el HLE devolvia 0 a todo, el juego creia tener tarjeta y se quedaba
esperando una respuesta asincrona que nunca llegaba.

## Capa CD/DVD (`plat/cd.c`)

El DVCI no abre el filelist por el sistema de ficheros: llama a

```
sceCdSearchFile(&CdlFILE, "\\PS2\\0FLIST.DIR;1")
sceCdRead(lsn, sectores, buf, modo)
```

`plat/cd.c` es un lector ISO9660 sobre la ISO original (`CVS2_ISO` o
`upstream/fs/disc.iso`), con cache de nombres.  Normaliza mayusculas/minusculas,
`\` → `/`, quita `;1` y prefijos de dispositivo, y si el juego no da la ruta
busca el nombre base recursivamente.

Resultado en el arranque:

```
[cd] \PS2\0FLIST.DIR;1 -> lba=2688 size=44
[cd] \PS2\AFS00.AFS;1  -> lba=2689  size=93315072
[cd] \PS2\AFS01.AFS;1  -> lba=48253 size=26599424
[cd] \PS2\AFS02.AFS;1  -> lba=61241 size=95610880
[cd] \PS2\AFS03.AFS;1  -> lba=107926 size=931840
[guest] DVCI: "%s" found.  (x4)
[guest] DVCI: Total %d files.
```

`scripts/dk` monta el directorio de `CVS2_ISO` en el contenedor y ahora
entrecomilla los montajes (las rutas del usuario tienen espacios).

## `Meltw` no era el problema: era `ADXF_ReadNw`

`Meltw` (`0x19fcb0`) es un decodificador RLE de 16 bits: lee una palabra de
control cada 16 items, y si el bit esta puesto lee un comando; termina cuando
`comando == 0` y la palabra siguiente vale `0`.  Si el origen es todo ceros
**nunca termina**, y eso era exactamente lo que pasaba.

Depurando con `CVS2_DUMP_FRAME` se vio que `arena + 0x670000` (`0xcf06c0`)
estaba a **cero** hasta el frame 780, justo antes del cuelgue.  El motivo:

```c
/* plat/adxf.c, ADXF_ReadNw (antes) */
uint32_t off = h->base + h->pos * 2048u;
int n = (int)((h->pos + nsct) * 2048u > h->size
              ? h->size - off            /* <-- resta la base DOS veces */
              : nsct * 2048u);
```

`off` es absoluto dentro del AFS (`base + pos*2048`) pero `h->size` es el
tamaño del fichero, asi que `size - off` sale negativo para cualquier fichero
con `base` grande.  Resultado: `plat_file_read(..., n<0)` no leia nada y **las
54 lecturas ADXF del arranque devolvian 0 bytes**.  Todas las texturas, el
microcodigo VU1 y los flujos de `Meltw` estaban a cero.

Corregido: lo que queda por leer es `size - pos*2048`.

```c
uint32_t rel    = h->pos * 2048u;
uint32_t remain = (rel < h->size) ? h->size - rel : 0;
int      n      = (int)(want > remain ? remain : want);
```

Efecto inmediato: las 54 lecturas devuelven `got == n`, y **VU1 empieza a
ejecutarse** en el informe de DMA:

```
mpg=1893/422024w mscal=34130 unpack(v4_32=34240 ...) direct=894310
```

Es decir, 1 893 subidas de microcodigo (422 024 palabras, ~844 KB) y 34 130
`MSCAL` entre los frames ~62 y ~700 (unas 53 llamadas a VU1 por frame).  El
juego llega a la escena 3D; antes de este arreglo no ejecutaba VU1 nunca.

## Bug del emisor: `jal` a la propia funcion (recursion) [corregido]

El desbordamiento de pila no era del juego: era `ps3/backend_c.py`.

```mips
0x137da0: jal 0x137d60      ; plInitPostureHierarchy se llama a si misma
```

El backend traducia cualquier `J/JAL` cuyo destino cae dentro de la misma
funcion a `goto L<tgt>`.  Para un salto es correcto, pero para un `jal` a la
**propia entrada** es una llamada recursiva: el `goto` reejecuta el prólogo
(`addiu sp, sp, -0x30`) sin restaurar `$sp` ni volver por `$ra`.

Efecto medido: `plInitPostureHierarchy` recorría el árbol de huesos del modelo
perdiendo 0x30 (48) bytes de pila por nivel; `plat_leak` lo detectaba
(`00137d60 delta -48`) pero sólo hay 125 anomalías porque la función no llegaba
a retornar.  Al final, `sp` bajaba de `0x08000000` y el runtime abortaba en el
frame ~2 221.

Corregido: si el `jal` apunta a `f.a` se emite `guest_call(f.a)` y se sigue en
`$ra` (`goto L<jal+8>`).  El difftest 1.5 sigue en 100/100.

### Efecto del arreglo

| | antes | después |
|---|---|---|
| frames | 2 221 (desborde) | 3 121+ (sin desborde) |
| pila | bajaba ~31 MB | estable (`sp=09effa70`) |
| `mscal` | 34 130 | **300 555** |
| `mpg` | 1 893 / 422 024 w | **34 594 / 7 520 194 w** |

## Bloqueo actual: `flTransSS` con un flujo de sprites vacio

Cadena: `cptrans_sub` (`0x13df90`) / `cptrans_shd` (`0x13ede0`) →
`flMeltTrans` (`0x1452f0`) → `flTransSS` (`0x1219d0`).

`flTransSS` toma la base del flujo de un **global**, no de un argumento:

```
0x121bfc  lw s1, -32624(gp)     ; base = *(u32*)(gp-32624) = *(u32*)0x003efd00
```

En la partida esa base vale `0x013666c0` y **esa zona esta a cero y nadie
escribe en ella** (comprobado con `CVS2_WATCH=13666c0 CVS2_WATCH_SIZE=0x1000`:
0 escrituras desde que se vigila tambien `wr16`).

El recuento del bucle sale de `rd16(base + *(u32*)(base + idx*4))`:

```
[cc3] base=013666c0 idx=128 count=0
```

Con `count = 0` el bucle `while (--n != 0)` se convierte en **2^32 vueltas**
(no es infinito: a ~1,8 M iteraciones/s son ~40 minutos).  Eso explica por que
el juego "se queda" justo despues del melt, con `check_cache` a 14,5 M/s y
`plat_frames` clavado.

Estado: falta encontrar quien deberia rellenar `0x13666c0` (el flujo de sprites
de la transicion).  Nada en el codigo traducido escribe en esa direccion, asi
que o el puntero `this+16` es de otro objeto, o la transicion depende de algo
que no emulamos (VU0/GS) y el flujo se queda vacio.

Nota: el MISMO caso sirve de comprobacion cruzada; si se rellena el buffer,
`count` sera > 0 y el bucle durara lo normal.

## Herramientas de diagnostico anadidas

| variable | efecto |
|---|---|
| `CVS2_PROF=1` | histograma de entradas por funcion, top 400 al terminar |
| `CVS2_DUMP=addr[:len][,addr[:len]]` | volcado de memoria del guest |
| `CVS2_PAD_CHAIN=1` | estado de la cadena de pad cada frame (y al cambiar) |
| `CVS2_MC=card` | simular tarjeta de memoria presente |
| `CVS2_IO=1` | traza de aperturas y lecturas ADXF (offset, sectores, buffer) |
| `CVS2_DUMP_FRAME=N` | volcado de memoria en el frame N |
| `CVS2_ISO=...` | imagen ISO9660 del disco |

## Como reproducir

```
export CVS2_ISO="/ruta/al/juego.iso"
scripts/dk sh -c "gcc -O1 -std=gnu99 -fno-strict-aliasing -Ibuild/emit_c/include \
  -Iinclude -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
  -Wno-unused-but-set-variable -Wno-missing-field-initializers \
  -DCVS2_ROOT='\"/src\"' -o build/cvs2_pc build/emit_c/src/*.o plat/pc/*.c \
  plat/dma.c plat/adxf.c plat/pad.c plat/cd.c -lm"
CVS2_INPUT=upstream/notes/input_to_match.txt scripts/dk ./build/cvs2_pc
```

## flTransSS: la tabla llega vacia (nota 2026-11-23, bench v31)

- En PS3 el "cuelgue" del frame 3146 no es un cuelgue: la tabla de la transicion
  (base 0x013666c0) esta a cero, asi que flTransSS llama al LZSS (fn_00122cd0) con
  r5 == r6 (rango vacio). El bucle es do-while y da la vuelta a 2^32 bytes: en x86
  tarda segundos, en la PPU mas de los 20 s del watchdog.
- scripts/diag_trans.sh (CVS2_DIAG_TRANS=1) ahora tambien sale del LZSS si r6 <= r5.
  Sigue siendo diagnostico, no el port.
- Sin resolver: quien debe escribir 0x013666c0. Ningun wr16/wr32 del guest toca esa
  zona (CVS2_WATCH=013666c0), asi que lo rellena una lectura HLE (ADXF/CD) o un wr8.
  Justo antes (frame 3143) el juego abre pt=1 fl=2 (452416 B) y fl=3 (495616 B):
  candidatos. Siguiente paso: ejecutar el PC con CVS2_IO=1 hasta el frame 3143 y
  ver a que buf van esas lecturas.
- v32 (con el LZSS parcheado) esta compilado en build/ps3_bench/cvs2_bench.pkg pero
  no se pudo subir: la PS3 estaba apagada.

## RESUELTO (2026-11-24): causa real del bloqueo de flTransSS

No era una tabla de transicion sin cargar.  Eran dos fallos del port:

1. **`SCRATCH` era NULL en PS3** (`ps3/bench_ps3/main.c` no lo inicializaba; el main
   de PC si).  El LZSS de flTransSS descomprime a la scratchpad (0x70000000, global
   `gp-32624`), asi que en la consola cada acceso iba a la direccion 0 del host.
2. **Las rutinas fl* escritas a mano en VU0/MMI estaban sustituidas por HLE vacio**:
   `plat_hle_call` ignoraba todo nombre que empezara por `fl`.  Afectaba a
   `flMemcpy`, `flmatMul`, `flmatMul33`, `flvecApplyMat(33)`, `flvecNormalize`,
   `flvecOuterProduct`, `flSqrt` y `apply_mat` (PC y PS3).  Ahora estan en
   `plat/flnative.c` (mismas formulas que `upstream/src/flmath.c` y `rt.c`).

Con ambos arreglos el bench de PS3 corre 8000 frames en RPCS3 sin el parche
`CVS2_DIAG_TRANS` (fault=0).  `scripts/diag_trans.sh` ya no hace falta.
Las notas anteriores de esta seccion (flujo 0x013666c0, ADXF pt=1 fl=2/3) eran
pistas falsas.  Receta de RPCS3: `scripts/rpcs3_headless.sh`.
