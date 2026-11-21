# Fase 1: estado y evidencias (2026-11-21)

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
| 1.5 Backend C de validacion | **en curso** | `ps3/backend_c.py` (+ `tests/ref/c_runtime.h`, `tests/difftest.py`): subconjunto entero, 100 funciones x 1000 estados, 0 fallos |
| 1.6 Emision completa en C y x86 | **hecho** | `ps3/emit_c.py`: 13 105 funciones, 1 831 513 lineas, 100 archivos; compila y enlaza en 63 s (`docs/data/emit_c.md`) |
| 1.7 Capa `plat_*` y runtime en PC | **en curso: arranque funcionando** | `include/plat.h`, `include/gfx.h`, `plat/pc/`; `scripts/build_pc.sh`; 3 M llamadas, 3 871 frames, 57 HLE, salida limpia (`docs/data/pc_boot.md`) |
| 1.8 Compuerta de viabilidad | **paquete listo; medición pendiente** | `ps3/bench_ps3/`, `scripts/build_ps3_bench.sh`, `build/ps3_bench/cvs2_bench.pkg`; ver `docs/data/gate1.md` |

## Numeros medidos

- Refactor: la salida del backend Allegrex extraido es identica a `baseline/` (sha256 de los tres archivos).
  `recomp_report.txt`: `{'emitted': 13105, 'lines': 669597, 'ins': 590264, 'hle': 609, 'bad': 188, 'moved': 497}`.
- Interprete: 6 pruebas unitarias (aritmetica de 32/64 bits con extension de signo, movimientos, LWL/LWR, LD/SD,
  LQ/SQ, ramas con delay slot y "likely", no soportadas con mensaje claro).
- Humo: 570 funciones candidatas sin llamadas ni bucles; 100 ejecutadas (717 instrucciones) sin `Unsupported`.
- Difftest: 100 funciones x 1000 estados = 100 000 ejecuciones comparadas contra el C emitido, **0 fallos**.
  Se descartan las que acceden fuera de los 2 MB del bloque de prueba (129) y las que no son emitibles.
- Backend C: cubre clases N, BR, BC1, MOVE, BIT/BITI, CMP/CMPI, MOVC, DSHI/DSHV, DADD/DADDI,
  MULT/MULTU/MULT1/DIV/DIVU, MF1, LD/SD (32 y LQ/SQ), LWU, ULD/USD, LWL/LWR/SWL/SWR, FPU basic
  (add/sub/mul/div/sqrt/rsqrt/madd/msub, cvt.s.w, trunc.w.s, comparaciones c.*.s, lwc1/swc1) y
  llamadas JAL/JALR/J/JR indirectos via `guest_call`.
- Emision completa (1.6): 13 105 funciones traducidas, 609 envoltorios HLE, 188 stubs,
  **0 fallos**; 1 831 513 lineas de C, 100 archivos, 63 s de compilacion+enlace con `-j4`,
  binario de 16 MB. Ver `docs/data/emit_c.md`.

## Gaps conocidos (lo que falta para 1.7)

1. **ABI de HLE**: `plat_hle_call` ya arranca el guest y lee `r[4..7]`, pero devuelve valores fijos
   para casi todo. Hay que generar envoltorios tipados y sustituirlos por las implementaciones de
   `src/*.c` (empezando por SIF, MC y ADX).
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

1. Ejecutar `cvs2_bench.pkg` en la PS3 y anotar `ms_frame` en `docs/data/gate1.md`.
2. Con ese dato: seguir con C o pasar a PPC64 (ADR 0002).
3. En paralelo, cerrar 1.7: HLE reales de SIF/MC/ADX y `gs.c` sobre `gfx_stub` para medir VU1+GS.
