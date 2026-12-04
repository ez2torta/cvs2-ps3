# Documentación

## El port actual (Naomi nativo)
- `PLAN-NAOMI-NATIVE.md` — por qué y cómo: decompilación de gibletto → wasm → wasm2c → PS3.
- `PLAN-OPTIM-PPU.md` — optimización en la PPU (memoria, AltiVec, sonido en hilo) con las mediciones de cada release.
- `PLAN-GPU-TL.md` — modelos 3D transformados e iluminados en el RSX (experimental).
- `PLAN-LAUNCHER-MENU.md` — el menú de arranque, controles por jugador, perfiles, marco, resolución 2x.
- `PLAN-MENU-I18N.md` — rehacer el menú: por qué va lento (medido), respuesta rápida, estructura nueva, i18n (es, en, pt), diseño 720p para todas las salidas (1080p a 480i), RSX e imágenes.
- `ESTUDIO-USABILIDAD-MENU.md` — revisión de usabilidad de todos los menús (sobre todo el entrenamiento): mapa, pulsaciones por tarea, hallazgos y estructura propuesta.
- `PLAN-CAUSA-TEXTURAS-STAGE.md` — el bug de texturas en stages y su causa.
- `LAB-INTERACCIONES.md` — el laboratorio de interacciones (runner sin ventana, CSV de resultados, resumen del matchup); `PLAN-LAB-INTERACCIONES.md` su diseño; `docs/lab/` los resultados del piloto Kyo contra Cammy.
- `BUILD.md` — compilar desde cero. `PLAYING.md` — instalar y usar. `RELEASING.md` — publicar una versión.
- `UPSTREAM.md` — cómo se relaciona con el código de gibletto.

## Historia (el intento anterior: recompilar la versión de PS2/PSP)
`PLAN.md`, `ROADMAP.md`, `PHASE0-REPORT.md`, `PHASE1-STATUS.md`, `adr/` y `data/` documentan esa vía, que se abandonó cuando se encontró la decompilación Naomi. Se conservan porque explican decisiones y mediciones (RSX, VU1, SPU, endianness); no describen el producto actual. Las capturas de pantalla de esas pruebas se quitaron del repositorio (son del juego).
