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
| 1.6 Emision completa en C y x86 | pendiente | Bloqueada por soporte de llamadas/JAL/JALR/J, HLE y FPU/MMI completos |
| 1.7 Capa `plat_*` y runtime en PC | pendiente | |
| 1.8 Compuerta de viabilidad | pendiente | Requiere PS3 real o RPCS3 |

## Numeros medidos

- Refactor: la salida del backend Allegrex extraido es identica a `baseline/` (sha256 de los tres archivos).
  `recomp_report.txt`: `{'emitted': 13105, 'lines': 669597, 'ins': 590264, 'hle': 609, 'bad': 188, 'moved': 497}`.
- Interprete: 6 pruebas unitarias (aritmetica de 32/64 bits con extension de signo, movimientos, LWL/LWR, LD/SD,
  LQ/SQ, ramas con delay slot y "likely", no soportadas con mensaje claro).
- Humo: 570 funciones candidatas sin llamadas ni bucles; 100 ejecutadas (717 instrucciones) sin `Unsupported`.
- Difftest: 100 funciones x 1000 estados = 100 000 ejecuciones comparadas contra el C emitido, **0 fallos**.
  Se descartan las que acceden fuera de los 2 MB del bloque de prueba (129) y las que no son emitibles.
- Backend C: cubre clases N, BR, MOVE, BIT/BITI, CMP/CMPI, MOVC, DSHI/DSHV, DADD/DADDI, MULT/MULTU/MULT1/DIV/DIVU,
  MF1, LD/SD (32 y LQ/SQ), LWU, ULD/USD, LWL/LWR/SWL/SWR. Semantica de `HI/LO` con extension de signo como PCSX2.

## Gaps conocidos (lo que falta para 1.6)

1. **Llamadas**: `JAL`, `JALR`, `J` y `JR` indirectos. Hace falta una tabla de funciones y un despachador
   (`fn_<addr>()`) y decidir como se representan las HLE.
2. **FPU**: `FACC` (add.s/sub.s/mul.s/div.s/sqrt.s y variantes), `FCVTW`, `BC1`, `lwc1/swc1`, `mfc1/mtc1/cfc1/ctc1`.
   En el recompilado hay 15 357 instrucciones COP1 y 12 158 `lwc1`, 10 611 `swc1`.
3. **MMI** mas alla de `MULT1/MF1`: el decodificador de upstream ya marca como `BAD` casi todo `0x1c`; los que
   quedan son HLE/stub, pero hay que verificar la lista de 188 stubs.
4. **HLE**: 609 funciones nativas de `src/`, 100 funciones `sce*` (ver `docs/data/sce_surface.md`).
5. **Difftest**: las funciones con bucles se emiten pero no se difftestean (no terminan de forma acotada); hay que
   anadir un limite de pasos y estados con memoria inicial distinta. Las 129 descartadas por `BADMEM` se pueden
   reducir con un bloque de memoria mayor o con registros aleatorios de 16 bits.

## Siguiente paso concreto

1. Backend C: soportar `JAL/JALR/J/JR` con tabla de funciones (sin HLE todavia) y emitir todas las funciones
   alcanzables; compilar en x86 (tarea 1.6).
2. Completar FPU en interprete y backend C para cubrir las funciones que hoy se descartan.
3. Definir `include/plat.h`/`gfx.h` y arrancar el runtime x86 (tarea 1.7); sin eso no hay compuerta 1.8.
