# Correcciones de backend y captura DMA (2026-11-22)

Trabajo de cierre de 1.7 y preparación de 1.8/2.1. Dos fallos del backend C
explicaban casi todo el comportamiento errático del arranque x86 y PS3.

## 1. La reubicación de hardware no llegaba al backend C

El frontend reubica las bases de hardware del guest (`lui 0x1000/0x1200/0x7000`)
a páginas falsas (`0x0418xxxx`, `0x041Axxxx`, scratchpad en `0x00010000`)
escribiendo la palabra de instrucción `i.w`. El backend C emite los `lui` desde
`i.imm`, que se quedaba con el valor original. Resultado: el código C seguía
usando `0x70000000`/`0x1000xxxx` en vez de las direcciones reubicadas.

- `ps3/frontend/frontend.py`: `remap_hw` actualiza también `i.imm`.
- Efecto visible: `flPS2GIFSetDma` construía la cadena en `0x70000000` en vez
  de `0x00010000`, y las etiquetas DMA no se podían recorrer.
- El backend Allegrex no cambia (`scripts/check_refactor.sh` sigue idéntico).

## 2. Los GPR del R5900 son de 128 bits, no parejas

`LQ/SQ` (opcodes 0x1e/0x1f) mueven 128 bits del **mismo** registro. El backend C
(y el intérprete de referencia) modelaban la mitad alta como `r[rt+1]`, con lo
que cada `SQ`/`LQ` corrompía el registro siguiente.

Caso concreto que colgaba el juego: `flPS2GetSystemMemoryHandle` guarda `s1` en
la pila con `sq s1,16(sp)`, lo sustituye por el tamaño pedido y en el epílogo
hace `lq s1,16(sp)` seguido de `lq s0,0(sp)`. Como el `sq s0` del delay slot
había guardado `s1 = tamaño`, el `lq s0` restauraba `s1=0x80000`. El llamante
(`flPS2SystemTmpBuffInit`) escribía los handles en `0x803e8` en vez de
`0x45f1b8`: buffers temporales nulos, cadenas VIF construidas en la dirección 0
y `ExpandFont` leyendo basura (bucle infinito en el frame 61).

- `rh[32]` guarda la mitad alta de cada GPR.
- `setreg()` escribe los 64 bits bajos y extiende el signo a los altos.
- `LQ/SQ` usan `rh[rt]`; ya no tocan `rt+1`.
- Actualizados `tests/ref/r5900_ref.py` y `tests/difftest.py`; difftest sigue
  pasando (100 funciones × 300 estados, 0 fallos).

Tras el arreglo el arranque x86 pasa de quedarse en el frame 61 a **17 941
frames en 12 s**, con AFS reales cargados.

## 3. Colas DMA reales (nuevo `plat/dma.c`)

El juego no dibuja por `sceDmaSend`: usa `flPS2DmaAddQueue` y vuelca la cola en
`flPS2DmaWait`. Se sustituyen ambas por versiones nativas mínimas y se recorre
la cadena como VIF1/GIF, contando el trabajo real:

- etiquetas DMA, incluidas las de scratchpad (`0xf0000000` → `0x00010000`);
- comandos VIF1 (DIRECT/STROW/STMASK/MPG/UNPACK/MSCAL);
- paquetes GIF (NLOOP/FLG/NREG y registros).

Medida en x86 con el bucle de título (frames 1..17 700):

| Canal | Envíos/frame | Bytes/frame | Palabras VIF/frame | GIF qwords/frame |
|---|---|---|---|---|
| VIF1 (1) | ~166 | ~600 | ~483 | — |
| GIF (2) | 1 | ~190 | — | ~12 |

No aparecen `MPG`, `MSCAL` ni `UNPACK` en este bucle: el título/menús usan
paquetes GIF ya transformados. Para medir VU1 hay que llegar a una escena 3D o
preparar un banco con los microprogramas reales del juego.

## 4. ADXF sobre ficheros reales (nuevo `plat/adxf.c`)

Se implementa la capa ADXF (particiones AFS, handles, lectura por sectores)
sobre `plat_file_*`, como `upstream/src/adxf.c`. El arranque x86 abre
`AFS00..03` y lee las tablas (38/67/518/17 ficheros respectivamente).

`scripts/dk` ahora pasa las variables `CVS2_*` al contenedor y monta los
directorios de los AFS enlazados fuera del repo.

## 5. La PS3 necesitaba 128 MB de RAM de guest (v10)

Con la cola DMA ya procesada, la v9 se quedaba en el frame 1 dentro de
`flPS2DmaWait`. El juego coloca su pool de memoria en `0x06a00040` (106 MB) y
los buffers temporales llegan hasta ~`0x076fa040` (119 MB). El benchmark de
PS3 solo reservaba 64 MB (`GUEST_RAM=0x04000000`), asi que esas direcciones
caian fuera de la RAM y el recorrido de la cadena leia basura.

- `ps3/bench_ps3/Makefile`: `GUEST_RAM=0x08000000` (128 MB).
- Pila del guest en `0x07f00000` y argv en `0x07e00000`.
- La logica del juego no cambia; solo se le da la memoria que ya usaba en x86.

## Pendiente

- El bucle actual no llega a una partida: falta entrada/IOP real (pad por SIF)
  y/o un camino directo a una escena 3D.
- Medir VU1 con microcódigo real y GS con volumen representativo antes de dar
  por cerrada la compuerta de 1.8.
- El `plat/ps3` todavía no lee AFS ni tiene 128 MB de RAM de guest; ambos hacen
  falta para repetir esto en hardware.
