# Cadena de arranque y maquina de estados de pantalla

Documenta lo aprendido al perseguir el bucle de titulo (2026-11-22).  Objetivo:
llegar a una partida 3D para poder medir VU1/GS reales.

## Resumen

Con la capa CD/DVD sobre la ISO del usuario, el HLE de tarjeta de memoria y el
arreglo de `ADXF_ReadNw`, el juego **sale** de la comprobacion de tarjeta
(estado 1), entra en el estado 2, carga datos reales del disco y **llega a
ejecutar VU1** (`mscal=34130`), algo que antes no ocurria nunca.  Ahora mismo
revienta la pila del guest en el frame ~2 221.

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

## Bloqueo actual: descenso de pila hasta desbordar

Tras ~2 221 frames la pila del guest baja de `0x08000000` y el runtime aborta
(`[sp-write]`).  En el log el `pc` es siempre `__ieee754_sqrt` (`0x110b08`)
llamado desde `sqrt` (`0x114f88`), y `sp` baja de forma monotona ~31 MB.

El perfil (`CVS2_PROF=1`) lo aclara: no es recursion, es un **bucle caliente**.

```
  3241725  __unpack_d
  1080575  00114f60   sqrt          (1,08 M llamadas en ~1 s)
  1080575  fptodp
  1080575  dptofp
  1080575  dpcmp
  1080575  __ieee754_sqrt
  1080575  isnan
  1080575  __unpack_f
   360192  plmatInit
   360191  plmatMul
```

Las 5 llamadas a `sqrt` del binario estan en `atan2`, `PADRead_for_PS2` y
**`plmatInvert`** (3 sitios).  `plmatInvert` a 360 k/s significa ~14 000
iteraciones por frame: el juego se queda dentro de un solo frame calculando
inversas de matriz con `sqrt` (que ademas pasa por el paquete `double` de
GCC 2.95: `fptodp/dptofp/dpcmp/isnan` en cada llamada) y la pila se va
corriendo ~14 bytes por iteracion hasta desbordar.

Hipotesis: la matriz que invierte contiene `NaN`/`Inf` (o el determinante es 0)
porque algun calculo previo -probablemente FPU/VU0- sale mal, y el bucle no
converge.  Siguiente paso: volcar la matriz de entrada de `plmatInvert` en el
frame donde se dispara (`CVS2_DUMP_FRAME`) y comparar con la PSP.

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
