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
| 1.7 Capa `plat_*` y runtime en PC | pendiente | Bloqueada ya solo por el runtime/HLE, no por la emision |
| 1.8 Compuerta de viabilidad | pendiente | Requiere PS3 real o RPCS3 |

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

1. **ABI de HLE**: `guest_call` llega al envoltorio `fn_<addr>`, pero este llama a `hle_<nombre>()`
   sin pasar argumentos. Hay que generar envoltorios tipados que lean `r[4..7]`, la pila y `fpr`,
   y devuelvan `r[2]/r[3]/fpr[0]`.
2. **Arranque**: `main()` del binario de 1.6 está vacío. Falta cargar `SLUS_202.46` y los AFS en
   la memoria del guest, fijar `$sp/$gp`, llamar a la entrada y sustituir los 100 `sce*`.
3. **Fallthrough entre funciones**: si una función no termina en `JR`, la emisión actual retorna
   en `f.end`. Hay que agrupar esas funciones o replicar el `gameorder` de PSP.
4. **JAL a etiqueta local**: se emite como salto, sin pila de retorno. Hay que contarlo y, si
   aparece, modelarlo.
5. **Difftest**: las funciones con bucles o llamadas se emiten pero no se difftestean todavía.
   Las 129 descartadas por `BADMEM` se reducen ampliando el bloque o los registros aleatorios.
6. **FPU del interprete**: el backend C ya emite FPU, pero `tests/ref/r5900_ref.py` aún no la
   interpreta, así que el difftest no cubre esas funciones.

## Siguiente paso concreto

Tarea 1.7: `include/plat.h` + `include/gfx.h`, cargador del ELF/AFS, `main()` que llama a la
entrada del guest, HLE con ABI real y `plat_*` en x86. El objetivo es llegar al mismo `rt_boot`
que el build de PSP, con `gfx_stub` (sin dibujar).
