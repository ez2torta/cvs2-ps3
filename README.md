# CvS2-PS3

Port a PlayStation 3 (con HEN) de la recompilación estática de Capcom vs. SNK 2 (versión PSP de upstream `cvs2src`).
Meta: **60 fps sostenidos o se cancela.** Estado: **Fase 0 completada; Fase 1 en curso (1.0-1.4 y 1.6 hechos, 1.5 parcial, 1.7 arrancando en x86).**
Detalle y números en `docs/PHASE1-STATUS.md`.

Este repo no contiene el código de PSP ni datos del juego. Hace falta tu propio disco (NTSC-U, SLUS-20246).

## Requisitos

- Docker y la imagen `ps3dev-latest:latest` (ppu-gcc 7.2.0 + gcc x86 + python3).
  Todo se compila y se ejecuta dentro de ella con `scripts/dk`; no hace falta
  toolchain en el host.
- Una copia **legal y propia** del disco: `Capcom vs. SNK 2 - Mark of the
  Millennium 2001 (USA)`, SLUS-20246.  El repo no incluye ni incluirá nunca el
  ELF, los AFS, la ISO, el C generado ni microcódigo VU1; ver `LICENSE`.
- El árbol de PSP `cvs2src` enlazado como `upstream/` (`scripts/setup.sh`).
- La ISO del disco, indicada con `CVS2_ISO=/ruta/al/juego.iso`.  `scripts/dk`
  monta su directorio en el contenedor (soporta rutas con espacios).

## Diagnóstico (variables de entorno)

| variable | efecto |
|---|---|
| `CVS2_ISO=...` | imagen ISO9660 del disco (capa CD/DVD, `plat/cd.c`) |
| `CVS2_INPUT=fichero` | guion de entrada (`upstream/notes/input_*.txt`) |
| `CVS2_PROF=1` | histograma de entradas por función del guest |
| `CVS2_DUMP=addr[:len][,addr[:len]]` | volcado de memoria del guest |
| `CVS2_PAD_CHAIN=1` | estado de la cadena de pad (cada frame y al cambiar) |
| `CVS2_MC=card` | simular tarjeta de memoria presente |
| `CVS2_TRACE_FN=addr` | traza de llamadas a una función |
| `CVS2_NO_DMA=1` | desactiva el recorrido de cadenas DMA |

## Por dónde empezar

1. `docs/PHASE1-STATUS.md`: qué hay hecho de la Fase 1, números y qué falta.
2. `docs/PHASE0-REPORT.md`: qué se encontró y qué no se pudo medir.
3. `docs/ROADMAP.md`: las tareas siguientes, con pasos y criterios de aceptación.
4. `docs/PLAN.md`: plan general, riesgos y compuertas de viabilidad.
5. `docs/UPSTREAM.md`: cómo enlazar y actualizar el código de PSP.

## Compilar y probar: siempre con Docker

    scripts/dk make -C ps3              # build de PS3 (ppu-gcc 7.2.0, imagen ps3dev-latest)
    scripts/dk gcc -O2 -o build/t t.c   # prueba x86 en el mismo contenedor

La imagen `ps3dev-latest:latest` es la misma que usa `NotDC-PS3` en esta máquina.

## Primer comando

    scripts/setup.sh /ruta/a/cvs2src      # comprueba el entorno y enlaza upstream/
    scripts/build_psp_baseline.sh         # tarea 1.0: línea base del build de PSP

## Fase 1: comprobaciones

    scripts/check_refactor.sh             # 1.3: game.S identico a baseline
    python3 tests/ref/test_ref.py         # 1.2: pruebas del interprete
    python3 tests/ref/smoke.py            # 1.2: 100 funciones sin Unsupported
    python3 tests/difftest.py --limit 100 --states 1000   # 1.5: interprete vs C
    scripts/build_emit_c.sh               # 1.6: emite todo a C y compila/enlaza en x86
    scripts/build_pc.sh                   # 1.7: carga el ELF y arranca el guest en x86
    scripts/build_ps3_bench.sh            # 1.8: benchmark de la PPU + .pkg para PS3

    # arranque en x86 con la ISO real:
    export CVS2_ISO="/ruta/al/juego.iso"
    CVS2_INPUT=upstream/notes/input_to_match.txt scripts/dk ./build/cvs2_pc

## Estructura

    docs/            informes, plan, hoja de ruta, decisiones (adr/)
    docs/data/       salidas generadas y notas (inventario, superficies sce*, boot_chain)
    tools/phase0/    scripts reproducibles de la Fase 0 (solo lectura sobre upstream)
    scripts/         comprobación de entorno, línea base y regresión del refactor
    baseline/        game.S de referencia y sha256 (tarea 1.0)
    upstream/        (enlace, ignorado por git) código de PSP fijado
    ps3/frontend/    frontend del recompilador + backend Allegrex de referencia
    ps3/backend_c.py backend C de validacion (tarea 1.5)
    ps3/emit_c.py    emision completa a C y compilacion x86 (tarea 1.6)
    ps3/emit/        runtime.h del programa C completo
    plat/pc/         cargador ELF, HLE generico y plataforma x86 (1.7)
    plat/cd.c        capa CD/DVD ISO9660 sobre la ISO del usuario
    plat/adxf.c      particiones AFS (tabla de ficheros)
    plat/ps3/        plataforma PS3 del benchmark (1.8)
    ps3/bench_ps3/   benchmark PPU y empaquetado .pkg (1.8)
    include/         plat.h y gfx.h
    ps3/bench/       micro-benchmark de orden de bytes para la PPU
    tests/ref/       interprete R5900 de referencia y runtime C del difftest
    tests/difftest.py compara interprete y backend C

## Regenerar los datos de la Fase 0

    python3 -I tools/phase0/inventory.py upstream docs/data/inventory.md
    sh tools/phase0/sce_surface.sh upstream > docs/data/sce_surface.md
