# Fase 0: informe de hallazgos

Fecha: 2026-11-20. `recomp_report_r16.txt` viene del build PGO (receta del autor), con 497 funciones reordenadas ("moved"). Upstream analizado: cvs2src r16 (commit `2939829`), ver `UPSTREAM.md`.
Los números salen de scripts reproducibles (`tools/phase0/`) y de `build/recomp_report.txt` del propio upstream
(copia en `data/recomp_report_r16.txt`). Lo que es lectura mía del código y no medición se marca como **(lectura)**.
Lo que no se pudo medir se marca como **(sin medir)**.

## 1. Resumen ejecutivo

1. El recompilador es MIPS a MIPS, pero el análisis (decodificar, CFG, vivacidad) es reutilizable. La emisión (~640
   líneas de 1198) se reescribe para PS3.
2. 13105 funciones se traducen, 609 son HLE y 188 son stubs (VU0 y MMI de cadenas). Aun así LQ/SQ y MMI aparecen
   en ~78 000 instrucciones traducidas, así que el backend sí tiene que implementarlos (ver sección 2).
3. **El orden de bytes afecta también al runtime nativo**, no solo al código recompilado: `gs.c`, `pad.c`, `tsnd.c`,
   `rt.c`, `r10.c` y `vu1.c` leen la RAM del guest con punteros C directos. Esto es el mayor riesgo técnico.
4. La API de PSP a sustituir es acotada: 100 funciones `sce*`, 38 de ellas `sceGu` (todas en `gs.c`).
5. El GS no se emula con un rasterizador: `gs.c` traduce los paquetes GIF a vértices y comandos del GE de la PSP.
   Un backend RSX es una traducción análoga, no una emulación nueva. **(lectura)**
6. El rendimiento a 60 fps en PS3 **no se puede estimar sin medir** en la propia PS3. La Fase 1 define el benchmark.

## 2. Qué se recompila

Medido con `tools/phase0/inventory.py` (salida completa en `data/inventory.md`):

| | n |
|---|---|
| Funciones totales | 13902 |
| Recompiladas | 13105 |
| HLE (código nativo en `src/`) | 609 |
| Stub (upstream no las traduce) | 188 |
| Instrucciones recompiladas | 590264 |
| Líneas de ensamblador emitidas | 669597 (`build/game.S` mide 720612) |

- Las 609 HLE son sobre todo `sce*` de la SDK de PS2 (patrón `~^_?sce(?!Vu0)`) y `ADX*` (audio), más `printf`, `VSync`, etc.
  Ver `upstream/src/hle_list.txt`. En PS3 esas mismas funciones se reimplementan.
- Las 188 stubs son `sceVu0*` (macro-modo VU0, instrucciones `lqc2`/`sqc2`, opcodes 0x36/0x3e) y rutinas MMI de cadenas.
  Según `hle_list.txt` el recompilador las deja como stub automático. Los ayudantes VU0 propios del juego (capa `fl`)
  sí los reemplaza `src/flmath.c`. **Sin medir:** si el juego llama alguna `sceVu0*` en tiempo de ejecución (tarea 1.2
  lo comprueba con un log de llamadas a stubs).
- Tamaño de la imagen del juego: `memsz` 0x46b300 (4,6 MB), código hasta 0x36b048. La PS3 tiene 256 MB: no hay
  problema de memoria.

### Instrucciones que importan para el backend

Clases del decodificador de upstream (las 10 primeras cubren el 99 %):

| clase | % | comentario para PS3 |
|---|---|---|
| N (aritmética/lógica/lw/sw/imm simples) | 62,8 | se traducen casi 1:1 |
| BR (ramas) | 10,1 | incluye "likely" (delay slot anulable): hay que respetarlo |
| MOVE | 6,8 | `or rd,rs,$0` y similares |
| JAL / JR / J / JALR | 8,8 | llamadas e indirectas: ver sección 5 |
| LD / SD | 7,8 | accesos de 64 bits: en PPC64 son nativos (con intercambio de bytes) |
| BITI / BIT / CMP / CMPI / DSHI | 3,6 | |

Opcodes mayores destacados (cantidad de instrucciones): `0x1c` MMI/MADD/MULT1 36470, `0x1e` LQ 22400, `0x1f` SQ 19447,
`0x31` lwc1 12158, `0x39` swc1 10611, `0x11` COP1 15357. Es decir, LQ/SQ (128 bits) y MMI no son marginales:
unas 78 000 instrucciones (13 %). La PPU tiene VMX (registros de 128 bits), que encaja con esto. **(lectura)**

## 3. Separación análisis / emisión en `recomp.py`

Por línea (`tools/recomp.py`, 1198 líneas):

| Líneas | Contenido | Para PS3 |
|---|---|---|
| 1 a 128 | constantes (`D_A`, `GP_NEW`, `SHADOW`...), `decode()` | `decode()` se reutiliza. Las constantes de layout son de PSP |
| 129 a 260 | `Recomp.__init__`, relocs, funciones, `finish_decode` (fusiones), `remap_hw` | se reutiliza. `region_shift` y `D_A/D_B` son de PSP |
| 257 a 533 | CFG, vivacidad `forward`/`backward`, `analyze` | se reutiliza el CFG. La vivacidad de "mitades altas" (`nI`, `rW`, `pW`) existe porque Allegrex es de 32 bits: en PPC64 no hace falta |
| 534 a 1173 | `xl`/`xl0`, `emit_unit_branch`, `game_order`, `emit`, helpers de `$gp`/sombra | **se reescribe** |
| 1174 a 1198 | `main` | trivial |

- Corrección de lo dicho antes: el análisis no es "gratis" del todo. Parte de él (mitades altas) está pensada para
  un destino de 32 bits. Con backend PPC64 esa parte se desactiva. Con backend C también (usa `uint64_t`).
- **Hallazgo:** un backend PPC64 es probablemente **más simple** que el de Allegrex, porque el R5900 tiene registros
  de 64 bits y la PPU también. Desaparecen las palabras sombra de `$gp`. Esto cambia la recomendación del plan: ver
  `ROADMAP.md`, tarea 1.4.

## 4. Parches del ELF (tools/pspwording.py, tilepatch.py, padpatch.py)

Solo leí las cabeceras y la estructura **(lectura)**; no los ejecuté sobre PS3.

| Parche | Líneas | Qué hace | Para PS3 |
|---|---|---|---|
| `pspwording.py` | 53 | cambia textos de memory card ("Memory Stick Duo") | cambiar los textos por los de PS3, o no aplicarlo |
| `tilepatch.py` | 35 | reemplaza bucles de `flTransSS` (en 0x121e04, 0x12217c, 0x1224ec) por una llamada nativa a 0x102280 | hay que tener esa función nativa también en PS3 |
| `padpatch.py` | 51 | reconfigura teclas para los botones de PSP | rehacer para el mando de PS3 (más botones) |

`build.sh` los encadena sobre el ELF (`SLUS_psp.elf`, `SLUS_tp.elf`, `SLUS_pp.elf`) antes del recompilador.

## 5. Accesos a memoria y regiones

- El guest no tiene un espacio plano: upstream usa dos bloques (`ps2A`, `ps2B`) con macros `PS2A(a)`/`PS2B(a)`
  (`rt.h`), partidos en `PS2_CODE_END=0x36b048` y `PS2_SPLIT=0x3efc70`. Mapeo a registros de hardware: dos páginas
  falsas en `0x04180000` (EE) y `0x041A0000` (GS) (`ps2_hw_ee`, `ps2_hw_gs`).
- `remap_hw()` reescribe 22 sitios que cargan bases de registros de hardware (`data/recomp_report_r16.txt`, líneas `HW`).
  La lógica de reescritura no depende de Allegrex y se reutiliza.
- **Orden de bytes (hallazgo principal).** El código nativo del runtime accede al guest con punteros directos. Ejemplos:
  - `pad.c`: `*(u32_ *)PS2A(addr)` en el sistema de "poke" de pruebas.
  - `gs.c`: 23 conversiones `PS2A`/`PS2B`, y `gsd_vertex()` (en `rt.h`) lee los paquetes GIF como `const u32_ *p` directamente.
  - `vu1.c`: memoria de VU1 como `u32_ vu1_mem[0x1000]`.
  En PS3 (big-endian) todo eso lee palabras invertidas. Hay dos estrategias, y la decisión es de la Fase 1
  (`ROADMAP.md`, tarea 1.1): memoria guest en little-endian con accesores, o guest en big-endian con conversión de
  datos cargados. La primera es más segura. La segunda es más rápida pero no se sostiene con accesos de byte y palabra mezclados.
- Datos de VU1: `vurec.py` genera C a partir de los microprogramas; es un candidato a reutilizar, pero emite
  accesos de memoria que hay que revisar por endianness.

## 6. API de PSP a sustituir

De `data/sce_surface.md` (generado por `tools/phase0/sce_surface.sh`):

| Familia | funciones distintas | Archivo principal |
|---|---|---|
| sceGu | 38 | gs.c |
| sceKernel | 26 | rt.c |
| sceIo | 15 | mc.c, adxf.c, rt.c |
| sceDisplay | 4 | gs.c |
| scePower | 3 | rt.c |
| sceCtrl | 3 | pad.c |
| sceAudio | 3 | snd.c |
| sceSif, scePad, sceGs | 2 cada una | rt.c, pad.c |
| sceRtc, sceGe | 1 cada una | |
| **Total** | **100** | |

Nota: la primera estimación del plan decía 157. Estaba mal: se había contado la misma función en varios archivos.

Otras dependencias de PSP fuera de `sce*`:
- `src/crt.S`, `src/fast.S`: ensamblador Allegrex (VFPU en `fast.S`, 18 apariciones).
- `rt_fpu_thread_init()` usa `ctc1 $0,$31` (desactivar excepciones FPU). En PPU el equivalente es `mtfsfi`/`fesetenv`.
- `vu1.c` tiene 169 apariciones de VFPU, pero el camino VFPU es opcional (`-DVU_VFPU`). El camino en C existe.
- Linker script propio (`tools/cvs2_prx.ld`) y formato PRX: en PS3 se sustituye por ELF/SELF de PSL1GHT.
- El pipeline de PGO y orden de funciones (`tools/pgo/`: 202 funciones "calientes" en `hotorder.txt`) es de PSP.
  La lista de 202 funciones calientes **sí es útil**: son los candidatos a optimizar a mano en PS3.

## 7. Qué se encontró sobre el GS

`gs.c` (2600 líneas) no rasteriza: decodifica paquetes GIF, aplica estado del GS (texturas, alfa, z) y emite vértices al GE
(`gsd_vertex`, `gsd_strip`, `gs_g3_draw`, listas de comandos de `sceGu`). Incluye atajos específicos (`zmap` para
mapear la profundidad de PS2 al rango de 16 bits del GE, `dbl8` para el alfa de PS2 de 0 a 0x80). **(lectura)**
Un backend RSX sustituye el "destino" (`sceGu*` por llamadas de RSX/libgcm). El núcleo de decodificación
se comparte. Los atajos de profundidad y alfa hay que revisarlos para RSX (rangos distintos).

## 8. Qué NO se pudo medir

- **Rendimiento real de PSP.** No hay datos de fps/tiempos de upstream en el árbol (`notes/evidence/` no existe hasta
  ejecutar `run.sh`). Medir requiere PPSSPPHeadless con los parches de upstream (`tools/ppsspp_*.patch`, no incluidos).
- **Rendimiento de la PPU** con cualquiera de los backends. Ver tarea 1.8 del roadmap.
- **Tiempo de compilación de la salida en C** (millones de líneas). Se mide en la tarea 1.6.
- **Reutilización real de `vurec.py`** y de los parches ELF: leído, no probado.

## 9. Cambios al plan por la Fase 0

1. La estimación de llamadas `sce*` baja de 157 a 100.
2. El backend PPC64 pasa a ser el candidato principal (menos código que el de Allegrex), y el backend C queda para
   validación en x86 (tarea 1.5/1.6 del roadmap).
3. El orden de bytes es una decisión de diseño que hay que fijar antes de escribir ningún backend (tarea 1.1).
4. La lista de 202 funciones calientes de upstream se usa como lista de optimización.
5. Compuerta de viabilidad: sin cambios, pero las cifras se confirman en la tarea 1.8.

La estimación global de 6 a 9 meses no cambia con estos datos.
