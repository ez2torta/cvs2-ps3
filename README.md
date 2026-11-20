# CvS2-PS3

Port a PlayStation 3 (con HEN) de la recompilación estática de Capcom vs. SNK 2 (versión PSP de upstream `cvs2src`).
Meta: **60 fps sostenidos o se cancela.** Estado: **Fase 0 completada, Fase 1 sin empezar.**

Este repo no contiene el código de PSP ni datos del juego. Hace falta tu propio disco (NTSC-U, SLUS-20246).

## Por dónde empezar

1. `docs/PHASE0-REPORT.md`: qué se encontró y qué no se pudo medir.
2. `docs/ROADMAP.md`: las tareas siguientes, con pasos y criterios de aceptación.
3. `docs/PLAN.md`: plan general, riesgos y compuertas de viabilidad.
4. `docs/UPSTREAM.md`: cómo enlazar y actualizar el código de PSP.

## Compilar y probar: siempre con Docker

    scripts/dk make -C ps3              # build de PS3 (ppu-gcc 7.2.0, imagen ps3dev-latest)
    scripts/dk gcc -O2 -o build/t t.c   # prueba x86 en el mismo contenedor

La imagen `ps3dev-latest:latest` es la misma que usa `NotDC-PS3` en esta máquina.

## Primer comando

    scripts/setup.sh /ruta/a/cvs2src      # comprueba el entorno y enlaza upstream/
    scripts/build_psp_baseline.sh         # tarea 1.0: línea base del build de PSP

## Estructura

    docs/            informes, plan, hoja de ruta, decisiones (adr/)
    docs/data/       salidas generadas de la Fase 0 (inventario, superficie sce*)
    tools/phase0/    scripts reproducibles de la Fase 0 (solo lectura sobre upstream)
    scripts/         comprobación de entorno y línea base
    baseline/        (se crea en 1.0) game.S de referencia y sha256
    upstream/        (enlace, ignorado por git) código de PSP fijado
    ps3/, plat/, tests/   (se crean a partir de la Fase 1)

## Regenerar los datos de la Fase 0

    python3 -I tools/phase0/inventory.py upstream docs/data/inventory.md
    sh tools/phase0/sce_surface.sh upstream > docs/data/sce_surface.md
