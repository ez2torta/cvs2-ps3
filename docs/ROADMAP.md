# Hoja de ruta detallada (Fases 1 a 5)

Cada tarea tiene: **Objetivo**, **Pasos**, **Entrada/Salida** (archivos), **Aceptación** (cómo se sabe que está
hecha) y **Si falla**. Los números de tarea son estables: se citan desde commits e issues.
Convención: `UP` = carpeta de upstream fijada (`upstream/`, ver `UPSTREAM.md`). Todo comando se ejecuta desde la raíz de este repo.

Prerrequisitos de entorno (se comprueban con `scripts/setup.sh`):
- Docker con las imágenes `ghcr.io/pspdev/pspdev:latest` (solo para reproducir el build de PSP) y `ps3dev-latest:latest` (todo lo demás).
- `UP/fs/SLUS_202.46` con md5 `c3d7795d6609aa66d6c39deb45e6cfdd` (NTSC-U v1.01) y `UP/fs/PS2/AFS0?.AFS`. No se versionan.
- **Todo se compila y prueba dentro de Docker** con `scripts/dk <comando>`, que usa `ps3dev-latest` (ppu-gcc 7.2.0, spu-gcc, gcc x86 13.3, python3, make) y monta el repo en `/src`.
  Los builds de PS3 son `scripts/dk make ...` y las pruebas de PC son `scripts/dk gcc ...`. En el host solo se usa python3 (3.10 o superior) para `tools/phase0/`.
  Convención heredada de `NotDC-PS3`: hacer `clean` al cambiar de imagen, porque mezclar `.o` de toolchains distintos enlaza y falla en hardware.

Estimaciones: en días de trabajo efectivo de una persona. Son del primer análisis, no promesas.

## Estado (2026-11-21)

| Tarea | Estado | Evidencia |
|---|---|---|
| 1.0 | hecho | `baseline/SHA256SUMS` |
| 1.1 | hecho (medida en PPU pendiente) | `docs/adr/0001-endianness.md`, `ps3/bench/endian.c` |
| 1.2 | hecho | `tests/ref/{r5900_ref,test_ref,smoke}.py` |
| 1.3 | hecho | `scripts/check_refactor.sh` (salida byte a byte) |
| 1.4 | hecho | `docs/adr/0002-backend.md` |
| 1.5 | en curso: subconjunto entero + LQ/SQ 128 bits | `ps3/backend_c.py`, `tests/difftest.py` (100x1000, 0 fallos) |
| 1.6 | hecho | `ps3/emit_c.py` + `docs/data/emit_c.md` (13 105 funciones, 0 fallos, 63 s) |
| 1.7 | en curso: arranque x86 con AFS y DMA | `plat/pc/`, `plat/dma.c`, `plat/adxf.c`, `docs/data/phase1_fixes.md` |
| 1.8 | lógica PASA (2,497 ms/frame con DMA); VU1 interprete PPU no viable | `docs/data/gate1.md` |

---

## Fase 1: núcleo traductor y compuerta de viabilidad (~5 a 7 semanas)

### 1.0 Reproducir el build de PSP y fijar la línea base (1 día)
- **Objetivo:** tener un `game.S` de referencia y poder comprobar que cualquier refactor lo deja idéntico.
- **Pasos:**
  1. `scripts/setup.sh` comprueba entorno y enlaza `upstream/`.
  2. `scripts/build_psp_baseline.sh` corre el build de PSP de upstream en Docker y copia `build/game.S`,
     `build/gamedata.S`, `build/recomp_report.txt` a `baseline/` con sus sha256 en `baseline/SHA256SUMS`.
- **Aceptación:** `cd baseline && sha256sum -c SHA256SUMS` pasa. El conteo de `recomp_report.txt` coincide con
  `docs/data/recomp_report_r16.txt` (13105 emitidas, 188 bad, 609 hle).
- **Si falla:** revisar versión de gcc/python y que se usó `fs/SLUS_202.46` correcto.

### 1.1 Decidir el modelo de memoria y orden de bytes (3 días) **[decisión de diseño]**
- **Objetivo:** fijar cómo se representa la RAM del guest en PS3 antes de escribir ningún backend.
- **Opciones a evaluar:**
  - **A. Guest en little-endian + accesores.** Cada carga/almacenamiento del guest usa `lwbrx/stwbrx/lhbrx/ldbrx`
    (PPC) o `__builtin_bswapNN` (C). Los datos cargados (AFS, ELF) se copian sin tocar. El runtime nativo debe usar
    macros `G_RD32(a)`, `G_WR32(a,v)` en lugar de punteros directos.
  - **B. Guest en big-endian.** Convertir al cargar. No sirve con accesos de byte y palabra mezclados al mismo dato
    ni con DMA que copia bloques crudos: se descarta salvo que el estudio demuestre lo contrario.
- **Pasos:** escribir `docs/adr/0001-endianness.md` con la decisión, una tabla de sitios afectados (de
  `docs/data/` y de grep sobre `UP/src/*.c`), y un micro-benchmark en la PPU de 64 MB de lecturas con `lwbrx` frente a `lwz`.
- **Aceptación:** ADR aprobado. **Recomendación inicial: A.**
- **Si falla:** si el micro-benchmark muestra que `lwbrx` es demasiado lento (>2x), valorar B con soporte de bloques.

### 1.2 Marco de pruebas diferenciales (5 días)
- **Objetivo:** poder decir "esta función traducida da el mismo resultado que la original".
- **Pasos:**
  1. Escribir `tests/ref/r5900_ref.py`: intérprete de referencia en Python de las clases de instrucción de
     `docs/data/inventory.md` (empezando por N, BR, MOVE, LD/SD, JAL/JR, BITI, CMP).
  2. Escribir `tests/difftest.py`: para una función dada (por nombre del ELF), generar N estados aleatorios de
     registros y memoria, correr el intérprete y el código traducido, comparar registros y memoria escrita.
  3. Registrar llamadas a funciones stub (`sceVu0*`) para saber si se ejecutan (pendiente del informe de Fase 0).
- **Aceptación:** el intérprete de referencia ejecuta 100 funciones sin instrucciones no soportadas. Para cada
  instrucción no soportada hay un test que falla con mensaje claro.
- **Si falla:** si el intérprete se vuelve enorme (>3000 líneas), limitar la cobertura a las funciones de la lista caliente.

### 1.3 Refactor frontend/backend de `recomp.py` (7 días)
- **Objetivo:** que el backend de PS3 sea un archivo nuevo y no rompa con cambios de upstream.
- **Pasos:**
  1. Copiar `UP/tools/recomp.py` y `ps2elf.py` a `ps3/frontend/`. Dividir según la tabla de `PHASE0-REPORT.md` §3:
     `frontend.py` (líneas 1 a 533 de upstream, parametrizadas), `backend_allegrex.py` (534 a 1173).
  2. `backend_allegrex.py` debe producir **exactamente** el `game.S` de `baseline/`.
  3. Definir en `frontend` una interfaz de backend: `begin(func)`, `insn(i, ctx)`, `branch(unit, ctx)`, `end(func)`.
- **Aceptación:** `scripts/check_refactor.sh` compara sha256 de `game.S` y `gamedata.S` con la línea base: idénticos.
- **Si falla:** si un cambio de orden cambia la salida, restaurar y documentar el motivo en el commit.
- **Después:** abrir PR a upstream con este refactor sin cambio funcional. La respuesta del autor decide si la
  Ruta A o B de `PLAN.md` §9 es la vigente.

### 1.4 Decidir el backend principal (2 días) **[decisión de diseño]**
- **Objetivo:** elegir entre C portable y PPC64 directo como backend de producción.
- **Criterio:** el PPC64 requiere 64-bit nativos (R5900 también), sin palabras sombra; la PPU tiene VMX para 128 bits.
  El C es más fácil de depurar pero más lento. **Recomendación inicial: PPC64 como producción, C como validación.**
- **Aceptación:** `docs/adr/0002-backend.md` con tabla de costes y decisión.

### 1.5 Backend C de validación (7 días)
- **Objetivo:** salida en C que compile en x86 y permita difftest.
- **Pasos:** `ps3/backend_c.py` emite una función C por función del juego. Registros como `uint64_t r[32]`, 128 bits
  como `struct {uint64_t lo, hi;}`. Memoria vía macros de 1.1. Empezar solo por las funciones de la lista
  `UP/tools/pgo/hotorder.txt` y crecer.
- **Aceptación:** difftest pasa para el 100 % de las funciones emitidas, con 1000 estados aleatorios cada una.
- **Si falla:** tratar las instrucciones fallidas por clase (ramas "likely", LQ/SQ, MULT1) una a una, con un test por clase.

### 1.6 Emisión del programa completo en C y compilación en x86 (5 días)
- **Pasos:** emitir todo, partir en ~100 archivos `.c`, compilar en paralelo, medir tiempo y tamaño.
- **Aceptación:** compila sin errores. Se registran tiempo de compilación, tamaño del binario y líneas totales en `docs/data/`.
- **Si falla:** si compilar tarda demasiado (>1 h), partir más o pasar a PPC64 directo antes de seguir.

### 1.7 Capa de plataforma `plat_*` y runtime mínimo en PC (7 días)
- **Objetivo:** que el juego "arranque" en x86 hasta la pantalla de Capcom.
- **Pasos:** definir `include/plat.h` (hilos, semáforos, tiempo, archivos, memoria) y `include/gfx.h` (ver 2.1).
  Implementación x86 con SDL2 en `plat/pc/`. Sustituir las 100 funciones `sce*` de `docs/data/sce_surface.md`,
  empezando por `sceKernel*` e `sceIo*`.
- **Aceptación:** log de arranque igual al de upstream hasta el mismo punto (`rt_boot`). Capturas comparadas con PPSSPP.

### 1.8 Compuerta de viabilidad (4 días) **[go / no-go]**
- **Objetivo:** medir si 60 fps es posible antes de seguir invirtiendo.
- **Pasos:**
  1. Compilar el backend C con `scripts/dk make` (ppu-gcc 7.2.0) para PPU. Ejecutar el benchmark (`UP/src/bench.c` como base) en PS3 real.
  2. Medir tiempos por frame de la lógica del juego, VU1 y emulación GS (sin dibujar).
  3. Rellenar `docs/data/gate1.md` con tiempos reales.
- **Umbrales (hipótesis iniciales):** lógica <8 ms, VU1+GS <6 ms, margen 2 ms sobre 16,6 ms.
- **Decisión:** si se cumplen, seguir. Si no: emitir PPC64 (tarea 1.4) y repetir la medida. Si tampoco, **cancelar** y documentarlo.

---

## Fase 2: gráficos y entrada en PC (~3 a 4 semanas)

### 2.1 Interfaz `gfx_*` y partición de `gs.c` (7 días)
- Separar en `gs.c` de upstream la lógica de decodificación de la de dibujo (las llamadas `sceGu*`: 38 funciones).
  Definir `gfx.h` con las operaciones mínimas: `gfx_set_texture`, `gfx_draw_tris`, `gfx_set_blend`, `gfx_set_depth`, `gfx_flip`...
- **Aceptación:** con backend `gfx_stub` (no dibuja) el juego sigue su flujo. El backend PSP original sigue produciendo la misma imagen.

### 2.2 Backend de dibujo por software para PC (7 días)
- Rasterizador sencillo con SDL2 para validar correctitud, no velocidad.
- **Aceptación:** logo de Capcom, menú principal y un combate visibles. Comparar capturas con las de PPSSPP (`tools/cmpshots.py`, de upstream).

### 2.3 Revisión de VU1 y orden de bytes (5 días)
- Revisar `vu1.c` y la salida de `vurec.py` con los accesores de 1.1. Usar el camino C (`-DVU_VFPU` desactivado).
- **Aceptación:** `tests/vu1_diff.py` compara vértices de salida con los del build de PSP para los mismos paquetes.

### 2.4 Entrada y guardado (3 días)
- `pad.c`: mapear teclado/mando de PC al reporte DualShock. `mc.c`: guardado en carpeta local.
- **Aceptación:** se juega un combate completo con teclado.

---

## Fase 3: PS3 con HEN (~4 a 5 semanas)

### 3.1 Esqueleto de aplicación PS3 (5 días)
- Proyecto con PSL1GHT (compilado con `scripts/dk make`, imagen `ps3dev-latest`) usando como modelo `/media/sda1/Games/NotDC-PS3` (Makefile, `sfo.xml`, `ICON0.PNG`, `.pkg`).
- **Aceptación:** `.pkg` instala con HEN y abre una pantalla de prueba con el mando.

### 3.2 Plataforma PS3 (`plat/ps3/`) (7 días)
- Hilos (`sys_ppu_thread`), semáforos, tiempo, archivos desde USB y HDD (`/dev_hdd0/`, `/dev_usb000/`).
- **Aceptación:** el juego lee los AFS y llega al mismo punto de arranque que en PC.

### 3.3 Gráficos PS3 por framebuffer (5 días)
- Llevar el rasterizador de 2.2 al framebuffer de PS3. **Solo para validar**; no es el objetivo final.
- **Aceptación:** menú visible en PS3 real.

### 3.4 Segunda medición de viabilidad (3 días) **[go / no-go]**
- Repetir 1.8 en hardware con el runtime completo. Si el backend elegido no alcanza el presupuesto, cambiar de backend o cancelar.

---

## Fase 4: audio y estabilidad (~3 semanas)

### 4.1 Audio (10 días)
- Sustituir `snd.c`, `adx.c`, `tsnd.c` por salida con `audio` de PSL1GHT. Tener en cuenta que en PSP el audio se vio sensible
  al nivel de optimización (ver el hilo con el autor): conservar la mezcla con tiempos fijos por bloque y no depender del hilo del juego.
- **Aceptación:** una partida con música y voces sin cortes durante 10 min.

### 4.2 Guardado y estabilidad (5 días)
- `mc.c` a `/dev_hdd0/`. Pruebas de larga duración (1 h), pruebas de entrada con `notes/input_*.txt`.
- **Aceptación:** sin cuelgues ni fugas en 1 h de juego.

---

## Fase 5: RSX y 60 fps (~6 a 10 semanas)

### 5.1 Backend RSX (libgcm) para `gfx_*` (20 días)
- Vértices, texturas con swizzle, mezcla y profundidad con los rangos de PS2 (`zmap`, `dbl8` de upstream hay que revisarlos).
- **Aceptación:** misma imagen que el rasterizador de referencia (diferencia por píxel con umbral).

### 5.2 Optimización guiada por perfil (15 días)
- Perfilar con los contadores de la PPU. Reescribir a mano las funciones de `hotorder.txt` si hace falta. Mover VU1 a SPU si compensa.
- **Aceptación:** 60 fps sostenidos en una partida completa, medidos con contador de frames de 5 min.

---

## Mantenimiento: actualizar upstream (tarea recurrente)

1. `scripts/update_upstream.sh <hash>` (ver `UPSTREAM.md`): cambia el pin, regenera `game.S` y compila.
2. Si el sha256 de `game.S` cambia, `scripts/check_refactor.sh` falla y muestra la diferencia.
3. Las nuevas llamadas `sce*` sin implementar aparecen como errores de enlace: esa lista es el trabajo pendiente.
4. Correr los difftests de 1.2 y las capturas de 2.2. Anotar el hash soportado en `UPSTREAM.md`.

## Resumen de dependencias entre tareas

```
1.0 -> 1.3 -> 1.4 -> 1.5 -> 1.6 -> 1.7 -> 1.8 (gate)
1.1 -> 1.2 -> 1.5            1.7 -> 2.1 -> 2.2 -> 2.3 -> 2.4
                              2.4 -> 3.1 -> 3.2 -> 3.3 -> 3.4 (gate) -> 4.1 -> 4.2 -> 5.1 -> 5.2
```
