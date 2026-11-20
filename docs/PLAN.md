# Plan: port de Capcom vs. SNK 2 (PSP recompilado) a PS3

Estado: borrador de planificación. Nada de esto está implementado ni probado todavía.
Las estimaciones de tiempo son aproximadas y se deben revisar al terminar la Fase 0.

## 1. Punto de partida

- Fuente: `extracted/cvs2src` (r16). Recompilación estática de SLUS-20246 (NTSC-U) a un módulo de PSP.
- `tools/recomp.py` (1198 líneas) traduce R5900 a ensamblador Allegrex. Es MIPS a MIPS: muchas instrucciones pasan
  como `.word` crudo, y los registros de 64/128 bits se emulan con "palabras sombra" relativas a `$gp`.
- `tools/vurec.py` (404 líneas) traduce los microprogramas de VU1 a C.
- El runtime en `src/` emula DMA/VIF/GS/VU1 sobre el GE de la PSP y sustituye audio, pad, memcard y kernel.
- Toolchain PS3 disponible: imagen Docker `ps3dev-latest` (PSL1GHT, `make_self`, `sprxlinker`).
- Referencia de homebrew PS3 propio: `/media/sda1/Games/NotDC-PS3` (empaquetado `.pkg`, RSX, pad, audio).
- Build de PSP funcionando: `listo/` (-O2 + PGO). Variantes de audio en `listo_O1/` y `listo_O/` (sin PGO).

## 2. Objetivo y alcance

| Nivel | Descripción | Criterio de éxito |
|---|---|---|
| A. Prueba de concepto | Arranca en PC x86 y luego en PS3, video por software, sin audio | Se ve el logo de Capcom y el menú |
| B. Jugable | Pad, memcard, audio básico, ~30 fps | Se completa un combate |
| C. Pulido | RSX para el GS, audio fiel, 60 fps | Paridad razonable con la versión de PSP |

Fuera de alcance: emular PS2 de forma general, y distribuir el juego o sus datos. Hace falta el disco propio.

## 3. Decisiones de arquitectura

1. **Emitir C portable en lugar de ensamblador PPC.** Se puede probar en x86, depurar con herramientas normales y
   reusar el mismo backend para otras plataformas. Coste: binario más grande y más lento que un traductor PPC directo.
   Se reconsidera un backend PPC64 solo si la Fase 3 no llega al rendimiento mínimo.
2. **Memoria del guest como bloque único.** Todo acceso pasa por una macro que aplica la base y el intercambio de bytes.
3. **Orden de bytes.** El EE es little-endian y la PPU big-endian. Se resuelve en un solo punto, la capa de
   acceso a memoria (`lwbrx`/`stwbrx` en PPC, `__builtin_bswap` en C genérico). Los datos del juego no se convierten
   en disco.
4. **Reutilizar el análisis del recompilador.** `decode`, `build_cfg`, `forward`/`backward` y la vivacidad no
   dependen de Allegrex. Solo se reemplaza la emisión (`xl`, `xl0`, `emit_unit_branch`, `emit`).
5. **Registros de 128 bits.** Se representan como estructura de 4 x u32 en la memoria de contexto, sin trucos de `$gp`.
6. **Gráficos.** Primero un rasterizador por software que escriba al framebuffer. RSX solo después, porque
   `gs.c` (2600 líneas) está escrito sobre `sceGu`.

## 4. Fases

### Fase 0: investigación (3 a 5 días)

- [ ] Inventario completo de instrucciones R5900 usadas en `fs/SLUS_202.46` (incluye MMI y COP2/VU0).
- [ ] Separar en `recomp.py` qué es análisis y qué es emisión. Marcar cada dependencia de MIPS32.
- [ ] Mapear todas las HLE de `src/hle_list.txt` y el uso de syscalls y `sce*` en `src/*.c`.
- [ ] Listar los accesos a memoria con aliasing de regiones (`region_shift`, `remap_hw`, accesos "uncached").
- [ ] Medir: tamaño de código recompilado, memoria del guest requerida (EE 32 MB, VRAM 4 MB) frente a los 256 MB de la PS3.
- Entregable: documento de hallazgos y estimación revisada.

### Fase 1: emisor C y prueba en x86 (2 a 3 semanas)

- [ ] Crear `tools/recomp_c.py` que reutilice el análisis y emita C.
- [ ] Prototipo con una función (`ps2__d_ulltod`) y verificación por comparación de estado de registros.
- [ ] Capa de memoria con intercambio de bytes y pruebas unitarias.
- [ ] Emitir el programa completo y compilar en x86 (puede tardar y pesar mucho; se divide en unidades).
- [ ] Arranque en PC con la capa de runtime mínima (log por consola, sin gráficos).
- Criterio: llega a los mismos puntos de arranque que el build de PSP en PPSSPP (usar los logs `rt_boot`).

### Fase 2: gráficos por software y entrada (2 a 3 semanas)

- [ ] Portar la emulación de DMA/VIF/GS de `gs.c` a un backend de framebuffer por software.
- [ ] Revisar `vu1.c` y la salida de `vurec.py` para orden de bytes y dependencias de VFPU (usar el camino C, sin `-DVU_VFPU`).
- [ ] Comparar capturas con las de PPSSPP.
- Criterio: logo y menú correctos en una ventana de PC.

### Fase 3: portar a PS3 (2 a 3 semanas)

- [ ] Compilar el runtime con `ps3dev-latest` y generar un `.self`/`.pkg` siguiendo `NotDC-PS3`.
- [ ] Pad con PSL1GHT, framebuffer, lectura de los AFS desde USB o HDD.
- [ ] Hilos: PPU, y valorar SPU solo si hace falta rendimiento.
- [ ] Medir fps. Si no llega a un mínimo jugable, evaluar un backend PPC64 directo.
- Criterio: el menú corre en una PS3 real o en un emulador de PS3 con CFW/HEN.

### Fase 4: audio, memcard y estabilidad (2 a 3 semanas)

- [ ] Sustituir `snd.c`, `adx.c`, `tsnd.c` por una salida sobre el audio de PSL1GHT.
- [ ] Portar `mc.c` (memcard) a archivos en `/dev_hdd0`.
- [ ] Revisar el problema de audio "achicharrado" visto en PSP: puede ser sensible al nivel de optimización. Comprobar `-O1` y `-O2` también aquí.
- Criterio: un combate completo con sonido.

### Fase 5 (opcional): RSX y pulido (4 a 8 semanas)

- [ ] Backend gráfico sobre RSX para el GS.
- [ ] Optimización de rendimiento y de la capa de memoria.

## 5. Riesgos

| Riesgo | Impacto | Mitigación |
|---|---|---|
| Orden de bytes mal tratado en `gs.c`, `vu1.c` o paquetes DMA | Alto: bugs sutiles | Centralizar acceso a memoria; pruebas comparando con PSP |
| Rendimiento de C portable en la PPU (en orden, lenta) | Alto | Medir pronto en la Fase 3; plan B de backend PPC64 |
| Compilar millones de líneas de C | Medio | Partir en unidades, compilación paralela |
| Código que depende del mapa de memoria PSP (`D_A`, `SHADOW`) | Medio | Revisar en la Fase 0 |
| Faltan datos o herramientas de depuración en PS3 | Medio | Depurar en x86 primero; logs a fichero |
| Licencia: código y datos de Capcom | Medio | No distribuir el juego ni los AFS; usar solo disco propio. Revisar la licencia del fuente original |

## 6. Estimación

- Prueba de concepto (Fases 0 a 3): 2 a 3 meses a tiempo parcial.
- Jugable (hasta Fase 4): 3 a 4 meses.
- A 60 fps (Fase 5 con RSX obligatoria, y probablemente backend PPC64): 6 a 9 meses o más. Con la meta de
  "60 fps o nada" esta es la cifra relevante.
- Son estimaciones iniciales: se ajustan al cerrar la Fase 0.

## 7. Siguiente paso concreto

Empezar la Fase 0. Primero el inventario de instrucciones y la separación análisis/emisión en `recomp.py`,
y después el prototipo de una sola función traducida a C.

## 8. Decisiones del usuario (actualizadas)

- **Objetivo:** PS3 real con HEN. Se prueba en hardware; HEN limita el acceso al sistema (sin CFW completo),
  así que el homebrew debe correr como `.pkg` normal de PSL1GHT, como `NotDC-PS3`.
- **Rendimiento:** 60 fps o nada. Un port a 30 fps no cuenta como éxito.

### Consecuencias de "60 fps o nada"

- El rasterizador por software de la Fase 2 deja de ser un objetivo final. Solo sirve para validar corrección en PC.
  El GS debe ir por **RSX** en el build de PS3 (la Fase 5 pasa a ser obligatoria y se adelanta).
- El C portable es el plan A solo para validar. Para 60 fps probablemente haga falta un **backend PPC64 directo**
  (como el JIT de SH4 de `NotDC-PS3`). Se decide con datos, ver la compuerta siguiente.
- La PPU es en orden y lenta. Si hace falta, VU1 se mueve a una SPU.
- El juego original corre a 60 fps en un EE de 295 MHz. La PPU a 3,2 GHz tiene margen bruto, pero el overhead de
  memoria con intercambio de bytes y la emulación de GS/VU1 pueden consumirlo. No se sabe todavía.

### Compuerta de viabilidad (go / no-go)

Al final de la Fase 1 y otra vez en la Fase 3 se mide el coste por frame con un benchmark fijo (`src/bench.c` ya existe
como punto de partida):

| Medida | Umbral para seguir |
|---|---|
| Tiempo de CPU de la lógica del juego por frame (sin gráficos) | menor de 8 ms en la PPU |
| Tiempo de emulación VU1 + GS por frame | menor de 6 ms |
| Margen total | frame completo menor de 16,6 ms con 2 ms libres |

Si la compuerta de la Fase 1 falla con C portable, se pasa al backend PPC64 antes de seguir con gráficos.
Si falla también con PPC64 y VU1 en SPU, se cancela el proyecto. Es mejor saberlo en la Fase 3 que al mes seis.

## 9. El código fuente de PSP va a cambiar: cómo se mantiene el port

Requisito del usuario: lo que importa es el port a PS3, y el fuente de PSP seguirá evolucionando. El plan de las
secciones 3 y 4 no lo cubría bien: asumía partir de r16 y modificarlo. Esta sección lo corrige.

### Regla base: el port es una capa aparte, no un fork

- El fuente de PSP se trata como **dependencia externa**, fijada a un commit (hoy r16, `2939829`) en `upstream/`
  (submódulo git o copia con el hash anotado). No se edita ahí.
- Todo lo de PS3 vive en un árbol propio (`ps3/`): backend del recompilador, runtime de plataforma, build.
- Subir de versión = cambiar el hash, ejecutar el script de actualización y corregir lo que falle. Nunca fusionar a mano.

### Dónde pega el cambio de upstream (medido en r16)

| Zona | Acoplamiento a PSP | Cómo se aísla |
|---|---|---|
| `src/gs.c` (2600 líneas) | 137 llamadas `sce*` (`sceGu`...), la mayor | Interfaz `gfx_*`: la lógica del GS (decodificar, estado) queda compartida y solo el dibujo cambia por plataforma |
| `src/rt.c` | 62 | Interfaz `plat_*` (hilos, tiempo, archivos, memoria) |
| `snd.c`, `mc.c`, `pad.c`, `adxf.c`, `crash.c` | 8 a 25 cada uno | Interfaces `plat_audio`, `plat_save`, `plat_pad`, `plat_file` |
| `tools/recomp.py` | Emisión Allegrex mezclada con análisis | Ver abajo: es la zona más frágil |
| Parches de ELF (`pspwording.py`, `tilepatch.py`, `padpatch.py`) | Operan sobre el ELF del PS2 | Probablemente reutilizables tal cual, hay que comprobarlo en la Fase 0 |

En total son 100 funciones `sce*` distintas en `src/` (medido en la Fase 0, ver `docs/data/sce_surface.md`). Es el tamaño de la capa de plataforma a implementar.

### Estrategia por componente

1. **Recompilador (lo más delicado).** El autor cambia `recomp.py` con frecuencia, porque es donde optimiza.
   - Meta: separar `recomp.py` en frontend (decodificar, CFG, vivacidad) y backend (emisión), **dentro de upstream**.
   - Ruta A (mejor): proponer esa refactorización al autor como PR pequeño, sin cambio funcional, verificable porque la
     salida `game.S` debe quedar idéntica byte a byte (el autor ya garantiza builds reproducibles, ver `BUILD.md`).
     Si la acepta, el backend PS3 es un archivo nuevo que consume el frontend y no se rompe con sus cambios.
   - Ruta B (si no acepta): copiar el frontend a `ps3/` con un script que extraiga las funciones por nombre desde el hash
     fijado, y un test que avise si el frontend de upstream cambia de comportamiento (comparar `game.S` generado).
2. **Runtime.** Se parte `gs.c`, `snd.c` etc. en núcleo compartido y llamadas de plataforma. Igual que arriba: lo ideal
   es proponerlo a upstream; si no, el núcleo se sincroniza con un script y se reaplican solo los cambios de plataforma.
3. **Datos de decisión.** `tools/pgo/` y los archivos de layout son del build de PSP y no se usan en PS3.

### Mecanismo de actualización

- `ps3/update.sh <hash>`: baja el commit, regenera el recompilado, compila y corre los tests. Falla con un diff claro.
- **Tests de regresión** (los de x86 de la Fase 1 sirven): comparar el estado de registros y el volcado de VRAM contra
  PSP/PPSSPP para un conjunto fijo de frames (las `notes/input_*.txt` de upstream ya definen entradas reproducibles).
- Cambios en `src/` de upstream que añadan llamadas `sce*` nuevas rompen la compilación de PS3 de forma visible:
  la lista de funciones sin implementar es la lista de trabajo pendiente.
- Anotar en `ps3/UPSTREAM.md` el hash soportado y las diferencias conocidas.

### Cambios al plan por esto

- **Fase 0:** añadir la medición de qué parte de cada archivo de `src/` es lógica y cuál es API de PSP, y comprobar
  si los parches de ELF se reutilizan.
- **Fase 1:** antes de escribir el emisor C, hacer la refactorización frontend/backend de `recomp.py` y probar que
  `game.S` queda idéntico. Es el primer entregable y es útil aunque el port a PS3 no siguiera adelante.
- **Fase 2 y 3:** la capa `plat_*`/`gfx_*` se define primero, con la implementación x86 y la de PS3 detrás.
- **Contactar al autor deja de ser opcional.** Es la forma más barata de que el port no se rompa en cada revisión.

### Riesgo restante

Si upstream cambia el diseño de fondo (por ejemplo, el modelo de registros sombra o el mapa de memoria), el backend PS3
se rehace en parte aunque haya capas. Con las capas el coste se acota, pero no desaparece. Se acepta.

## 10. Preguntas abiertas

- ¿Se contacta al autor original para coordinar y evitar duplicar trabajo?
- ¿Se acepta cancelar si la compuerta de viabilidad falla?
