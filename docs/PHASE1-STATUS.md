# Fase 1: estado y evidencias (2026-11-22)

Upstream: cvs2src r16 (`2939829`), fijado en `upstream/`. Baseline de PSP en `baseline/` verificada con
`sha256sum -c`.

## Hecho

| Tarea | Estado | Evidencia / comando |
|---|---|---|
| 1.0 Baseline del build de PSP | **hecho** | `baseline/SHA256SUMS` verifica; 13105 emitidas, 188 bad, 609 hle, 497 moved |
| 1.1 Modelo de memoria y orden de bytes | **hecho** | `docs/adr/0001-endianness.md`; `ps3/bench/endian.c` compila para PPU y x86. **Medida en PPU pendiente**: no hay hardware en este entorno |
| 1.2 Interprete de referencia y difftest | **hecho** | `tests/ref/r5900_ref.py`; `tests/ref/test_ref.py` (6/6); `tests/ref/smoke.py` (100 funciones, 0 `Unsupported`) |
| 1.3 Refactor frontend/backend de `recomp.py` | **hecho** | `ps3/frontend/{layout,frontend,backend_allegrex,ps2elf,recomp}.py`; `scripts/check_refactor.sh` reproduce `game.S`, `gamedata.S` y `recomp_report.txt` **byte a byte** |
| 1.4 Decision del backend | **hecho** | `docs/adr/0002-backend.md`: PPC64 produccion, C validacion |
| 1.5 Backend C de validacion | **en curso** | `ps3/backend_c.py` (+ `tests/ref/c_runtime.h`, `tests/difftest.py`): subconjunto entero, LQ/SQ de 128 bits, 100 funciones x 1000 estados, 0 fallos |
| 1.6 Emision completa en C y x86 | **hecho** | `ps3/emit_c.py`: 13 105 funciones, 1 831 513 lineas, 100 archivos; compila y enlaza en 63 s (`docs/data/emit_c.md`) |
| 1.7 Capa `plat_*` y runtime en PC | **en curso: arranque con AFS y DMA** | `plat/pc/`, `plat/dma.c`, `plat/adxf.c`; 17 941 frames en 12 s, AFS00..03 reales, colas VIF1/GIF recorridas (`docs/data/phase1_fixes.md`) |
| 1.8 Compuerta de viabilidad | **lógica PASA (2,497 ms con DMA); VU1 interprete PPU no viable** | v13: 300 frames, 0 fallos; `docs/data/gate1.md` |

## Numeros medidos

- Refactor: la salida del backend Allegrex extraido es identica a `baseline/` (sha256 de los tres archivos).
  `recomp_report.txt`: `{'emitted': 13105, 'lines': 669597, 'ins': 590264, 'hle': 609, 'bad': 188, 'moved': 497}`.
- Interprete: 6 pruebas unitarias (aritmetica de 32/64 bits con extension de signo, movimientos, LWL/LWR, LD/SD,
  LQ/SQ, ramas con delay slot y "likely", no soportadas con mensaje claro).
- Humo: 570 funciones candidatas sin llamadas ni bucles; 100 ejecutadas (717 instrucciones) sin `Unsupported`.
- Difftest: 100 funciones x 1000 estados = 100 000 ejecuciones comparadas contra el C emitido, **0 fallos**.
  Se descartan las que acceden fuera de los 2 MB del bloque de prueba (129) y las que no son emitibles.
- Modelo de registros: R5900 con GPR de 128 bits (`r[32]` + `rh[32]`). LQ/SQ ya no pisan `rt+1`;
  arreglado el caso de `flPS2GetSystemMemoryHandle` que dejaba a cero los buffers temporales.
  Difftest 100 funciones x 1000 estados: **0 fallos**.
- VU1: banco con los 51 microprogramas reales y un kernel plano. x86 ~30 ns/instruccion;
  **PPU 214,7 ns/instruccion** (~27 900 instrucciones por frame en 6 ms). El interprete
  de VU1 en la PPU no es viable; hay que medir `vurec` nativo o SPU.
  Ver `docs/data/vu1bench.md` y `docs/data/gate1.md`.
- Arranque x86: 17 941 frames en 12 s; antes del arreglo se quedaba en el frame 61 (ExpandFont).
  DMA medido en el bucle de titulo: ~166 cadenas VIF1/frame (~483 palabras VIF, ~38 qwords GIF) y
  1 envio GIF/frame. Sin MPG/MSCAL/UNPACK: ese bucle no usa VU1.
- Backend C: cubre clases N, BR, BC1, MOVE, BIT/BITI, CMP/CMPI, MOVC, DSHI/DSHV, DADD/DADDI,
  MULT/MULTU/MULT1/DIV/DIVU, MF1, LD/SD (32 y LQ/SQ), LWU, ULD/USD, LWL/LWR/SWL/SWR, FPU basic
  (add/sub/mul/div/sqrt/rsqrt/madd/msub, cvt.s.w, trunc.w.s, comparaciones c.*.s, lwc1/swc1) y
  llamadas JAL/JALR/J/JR indirectos via `guest_call`.
- Emision completa (1.6): 13 105 funciones traducidas, 609 envoltorios HLE, 188 stubs,
  **0 fallos**; 1 831 513 lineas de C, 100 archivos, 63 s de compilacion+enlace con `-j4`,
  binario de 16 MB. Ver `docs/data/emit_c.md`.

## Gaps conocidos (lo que falta para 1.7)

1. **ABI de HLE**: `plat_hle_call` ya arranca el guest y lee `r[4..7]`, pero devuelve valores fijos
   para casi todo. ADXF ya es real; faltan SIF/MC/pad/audio y la entrada (el juego no llega a una
   partida, se queda en el bucle de titulo).
2. **Arranque**: `main()` ya carga el ELF, fija `$sp/$gp`, llama a `ps2_main` y ejecuta millones de
   llamadas (`docs/data/pc_boot.md`). Falta comparar el log con PSP y compilar `gs.c` para dibujar.
3. **Fallthrough entre funciones**: resuelto en 1.7 llamando a la funcion siguiente en `f.end`
   (1 317 funciones). Queda validar el orden con `gameorder.txt`.
4. **JAL a etiqueta local**: 7 casos en todo el binario; se emiten como salto y no se modela el
   retorno a `pc+8`. Hay que decidir si aparecen en ejecucion real.
5. **Difftest**: las funciones con bucles o llamadas se emiten pero no se difftestean todavía.
   Las 129 descartadas por `BADMEM` se reducen ampliando el bloque o los registros aleatorios.
6. **FPU del interprete**: el backend C ya emite FPU, pero `tests/ref/r5900_ref.py` aún no la
   interpreta, así que el difftest no cubre esas funciones.

## Siguiente paso concreto

1. Medir VU1: portar `vu1.c` sobre `gfx_stub` y ejecutarlo con los microprogramas reales
   (MPG) o llegar a una escena 3D; el bucle de titulo actual no ejecuta VU1.
2. Medir GS con volumen representativo; con ese dato decidir C vs PPC64/SPU.
3. Cerrar 1.7: pad/SIF/MC y ampliar la RAM de guest de PS3 (los buffers del juego piden ~108 MB).

## Avance 2026-11-22: cadena de arranque

Se documento la maquina de estados y se desbloquearon dos pasos del arranque
(ver `docs/data/boot_chain.md`):

- **Pad**: la cadena `scePadRead` -> `PADRead_for_PS2` -> `tarPADRead` ->
  `mlPADGetALL` -> `CS_IORead` funciona; mapa de bits por boton verificado.
- **Tarjeta de memoria**: el HLE devolvia 0 a todo, el juego creia tener
  tarjeta y esperaba una respuesta asincrona; ahora `sceMcGetInfo` -> `-1`
  por defecto (`CVS2_MC=card` simula tarjeta).  El estado de pantalla pasa de
  1 a 2.
- **CD/DVD** (`plat/cd.c`): lector ISO9660 sobre la ISO del usuario.  El DVCI
  ya encuentra `\PS2\0FLIST.DIR;1` y las cuatro particiones AFS.
- **ADXF**: `ADXF_ReadNw` restaba la base del AFS dos veces y calculaba una
  longitud negativa; **las 54 lecturas del arranque devolvian 0 bytes**.  Ahora
  devuelven todo, y como consecuencia **VU1 se ejecuta**: `mpg=1893/422024w
  mscal=34130`, ~53 `MSCAL`/frame entre los frames 62 y 700.
- **Bug del emisor corregido**: un `jal` a la propia funcion (recursion, p. ej.
  `plInitPostureHierarchy`) se emitia como `goto` al inicio, reejecutando el
  prologo y perdiendo `$sp` en cada nivel.  Ahora se emite `guest_call(self)`.
  El difftest 1.5 sigue 100/100.
- **Efecto**: sin desborde de pila, frames 2 221 -> 3 121+, y VU1 sube a
  `mscal=300555`, `mpg=34594/7520194w`.
- **Bloqueo actual**: `flTransSS` recibe un flujo de sprites a cero
  (`0x013666c0`, nadie escribe ahi); con `count=0` su `while (--n)` da 2^32
  vueltas (unas 40 min de emulacion, no un cuelgue infinito).
- **PS3**: v16 incluye ADXF + CD/DVD reales (ver `docs/data/ps3_run.md`).
- **Diagnostico**: `CVS2_PROF`, `CVS2_DUMP`, `CVS2_PAD_CHAIN`, `CVS2_MC`,
  `CVS2_ISO`.
