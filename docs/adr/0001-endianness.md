# ADR 0001: modelo de memoria y orden de bytes

- Estado: aceptado (2026-11-20)
- Tarea: `ROADMAP.md` 1.1
- Decisores: port a PS3
- Reemplaza a: nada

## Contexto

El EE del PS2 es little-endian; la PPU de la PS3 es big-endian. El port no convierte los datos del juego en disco
(requisito del plan §3.3), así que en RAM de PS3 los bytes del guest siguen en orden little-endian. Todo acceso
nativo a esa RAM (runtime y código recompilado) debe hacer el intercambio.

Restricciones que descartan soluciones simples:

1. **Accesos de distinto tamaño al mismo dato.** `pad.c` lee `u16_`, `gs.c` mezcla `u8_`, `u32_` y `memcpy`, `vu1.c`
   usa `u32_` y `memcpy`. Convertir el guest entero a big-endian al cargar rompe cualquier dato leído como byte y
   como palabra.
2. **DMA copia bloques crudos.** `gs.c`/`vu1.c` pasan paquetes GIF/VIF a `memcpy` y a buffers del GE. El contenido
   tiene que estar en el mismo orden que espera el guest.
3. **Datos cargados tal cual.** AFS, ELF e `incbin` de `gamedata.S` se copian sin tocar; la tabla de relocs se
   aplica sobre bytes little-endian.
4. **El recompilador ya emite accesos de 32/64/128 bits.** Las palabras sombra de Allegrex desaparecen en el backend
   PPC64, pero el orden de bytes sigue siendo responsabilidad de la capa de memoria.

## Decisión

**Opción A: el guest permanece little-endian en RAM y todo acceso pasa por accesores.**

- La RAM del guest es un bloque `uint8_t *` alineado a 16 bytes (una o dos regiones, según el layout del ELF).
- El runtime nativo **no** desreferencia punteros del guest directamente. Usa:
  - `g_rd8/g_rd16/g_rd32/g_rd64`, `g_wr8/...` (definidos en `ps3/include/guest.h`).
  - En PPU: `lbz`, `lhbrx`, `lwbrx`, `ldbrx` y sus stores (`sthbrx`, `stwbrx`, `stdbrx`). El compilador no genera
    `lhbrx/sthbrx` solo, así que la capa de memoria usa inline asm o builtins.
  - En x86 (validación): `__builtin_bswap16/32/64`; en x86 el orden ya es little-endian, así que las macros pueden
    ser acceso directo.
- Las copias de bloques que deban conservar la semántica del guest (`memcpy` de paquetes, texturas, AFS) se hacen
  con `g_copy` (copia byte a byte o `memcpy` de bytes: el orden no cambia porque es una copia de bytes).
- Los punteros del guest que el runtime necesite pasar a funciones nativas se convierten con `G_PTR(a)` y se
  desreferencian **solo** con los accesores. Para DMA/GE que exija un búfer contiguo se usa `g_copy` a un búfer
  temporal alineado.
- El código recompilado usa las mismas macros. Un `lw` del R5900 se convierte en `g_rd32(addr)`, no en
  `*(uint32_t *)addr`.

### API mínima (`ps3/include/guest.h`)

```c
uint8_t  g_rd8 (uint32_t a);
uint16_t g_rd16(uint32_t a);
uint32_t g_rd32(uint32_t a);
uint64_t g_rd64(uint32_t a);
void     g_wr8 (uint32_t a, uint8_t  v);
void     g_wr16(uint32_t a, uint16_t v);
void     g_wr32(uint32_t a, uint32_t v);
void     g_wr64(uint32_t a, uint64_t v);
void     g_copy(void *dst, uint32_t src, size_t n);   /* bytes, sin swap */
void     g_copy_to_guest(uint32_t dst, const void *src, size_t n);
```

Los accesos de 128 bits (`LQ/SQ`) se hacen con dos `g_rd64`/`g_wr64`, o con VMX y una permutación de bytes
(`lvx` + `vperm` con máscara invertida) cuando el perfil lo justifique.

## Alternativas descartadas

| Opción | Por qué no |
|---|---|
| B. Convertir el guest a big-endian al cargar | Rompe accesos de byte y palabra mezclados, DMA de bloques y tablas con `memcpy`; el propio informe de Fase 0 lo señala. |
| C. Dejar el guest en LE y usar punteros directos, aceptando el intercambio implícito | La PPU no intercambia: leería palabras invertidas. Es exactamente el bug que hay que evitar. |
| D. Emular el EE con un intérprete y datos ya convertidos | Fuera de alcance y mucho más lento. |

## Sitios afectados (medidos en upstream r16)

Búsqueda: `grep -n 'PS2[AB](' upstream/src/*` y revisión de los `u32_ *` del runtime.

| Archivo | Accesos `PS2A/PS2B` | Qué hace | Acción |
|---|---:|---|---|
| `src/gs.c` | 23 | estado del GS y del juego (`GPW`, `r14_retrieve`, colas DMA, matrices, tablas de estado) | accesores; `memcpy` de paquetes vía `g_copy` |
| `src/pad.c` | 3 | poke de pruebas y configuración de teclas | `g_rd16`/`g_wr16` |
| `src/r10.c` | 1 | puntero de tabla del juego | `g_rd32` para el puntero |
| `src/rt.c` | 2 | estado de DMA y celda de arranque | `g_rd32`/`g_wr32` |
| `src/tsnd.c` | 2 | cola de sonido y tabla de tonos | accesores |
| `src/vu1.c` | 1 | `PSP2PS2A` (conversión de dirección, no acceso) | sin cambio |
| `src/rt.h` | 3 | macros `PS2A`, `PS2B`, `PSP2PS2A`; `gsd_vertex()` lee `const u32_ *p` | `gsd_vertex` pasa a `g_rd32(p + k)` |
| `src/vu1.c` (`vu1_mem`) | — | 16 KB de memoria VU1 como `u32_[]` | se mantiene como palabras nativas; se convierte al entrar/salir del guest con `g_copy` + swap explícito |
| `src/crash.c` | 10 | volcados de registros y pila (solo diagnóstico) | accesores o se deja como está en el build de debug |
| `tools/vurec.py` | — | genera C con accesos a memoria VU1 | revisar en 2.3; los datos de entrada se leen con `g_rd32` |

No hay que tocar `src/bench.c` ni `src/crash.c` para la compuerta: son instrumentación, no lógica del juego.

## Micro-benchmark

`ps3/bench/endian.c` mide, sobre 64 MB:

1. lectura con `lwz` (referencia big-endian nativa),
2. lectura con `lwbrx` (accesor de 32 bits),
3. lectura con `lwz` + `__builtin_bswap32` (alternativa portable),
4. escritura `stwz` frente a `stwbrx`.

Mide con `mftb` (timebase de la PS3, 79,8 MHz). Se ejecuta con:

```sh
scripts/dk sh -c 'ppu-gcc -O2 -m64 -o build/endian ps3/bench/endian.c && ls -l build/endian'
# en PS3 (o RPCS3 con el .self del bench):
# ./endian
```

También compila en x86 (`scripts/dk gcc -O2 -o build/endian_x86 ps3/bench/endian.c`) para comprobar que el
código de medición es correcto; allí el resultado no es representativo (x86 es little-endian).

### Criterio de aceptación y resultados

- Aceptación: `lwbrx` no debe ser más de **2x** más lento que `lwz` en lecturas alineadas y secuenciales.
- Estado: **pendiente de medir en hardware**. No hay PS3 accesible desde este entorno; el binario y el procedimiento
  quedan listos. Si el resultado supera 2x, se revisa esta ADR antes de escribir el backend (se evaluaría B con
  soporte de bloques, o mantener A y optimizar con VMX/`ldbrx`).

## Consecuencias

- **Positivas:** corrección independiente del tamaño del acceso; una sola capa donde auditar el orden de bytes;
  los datos del disco no se convierten; el mismo código de guest sirve para x86 (donde los accesores son gratis).
- **Negativas:** coste por acceso en PPU. Se mitiga con `lhbrx/lwbrx/ldbrx`, con la lista de 202 funciones
  calientes y, si hace falta, con VMX para 128 bits. La compuerta de la Fase 1 (tarea 1.8) decide si el coste es
  aceptable.
- **Regla de revisión:** cualquier `*(u32_ *)PS2A(...)` o `*(u32_ *)PS2B(...)` nuevo en upstream es un bug de
  orden de bytes en PS3. `scripts/check_endian.sh` (se añade en la Fase 1.7) los lista.
