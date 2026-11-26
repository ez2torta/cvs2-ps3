# Sonda wasm2c sobre la decompilación Naomi/DC (2026-11-26)

Objetivo: comprobar si el C del arcade japonés (GDL-0007A, repo gibletto/cvs2-naomi-dc) puede pasar por
clang (wasm32) -> wasm2c -> ppu-gcc, para resolver punteros de 32 bits y big-endian en la PPU.

## Referencia nativa (x86-32, render por software, imagen descifrada)
- `SNKGD_SL.BIN` (JP) arranca, pasa ranking, selección de personaje y llega a un combate (Ryu vs Sakura, ~frame 3600
  con `CVS2_PRESS=1000:start,1500:b1,...`).

## Compuertas superadas
| paso | resultado |
|---|---|
| clang wasm32 (wasi-sdk 34) sobre los 282 .c del arcade | compilan todos; `hit.c` y `pl_com.c` necesitan `-Wno-incompatible-function-pointer-types` |
| wasm-ld | 9195 funciones, 189 imports (API nl*/nla*/sy*/s3l* + libc), 1,8 MB; 3 desajustes de prototipo |
| wasm2c 1.0.42 `--num-outputs=16` | 729 k líneas / 32 MB de C |
| ppu-gcc 7.2 `-std=gnu99 -DWABT_BIG_ENDIAN=1 -DWASM_RT_USE_MMAP=0` | 16 archivos compilan; 6,6 MB de texto |

## Peligros encontrados
1. wasm exige firmas exactas en `call_indirect`; el juego castea punteros a función. Hay que quitar la comprobación de tipo
   del runtime de wasm2c (o usar fpcast-emu) o trapea.
2. Prototipos inconsistentes que wasm-ld convierte en stubs que trapean: `strcpy` con 3 args (`vms.c:1530`),
   `pls24_set` (pl24/shl36_ef), `jd_ef_set` (hit/jd_ef). Hay que parchearlos.
3. ppu-gcc 7.2: los ids de tipo de wasm2c (`const char* const`) no son constantes de inicialización; se parchea la macro en `game-impl.h`.
4. Con `-std=gnu11` wasm-rt.h exige pthread (no disponible en PSL1GHT): usar `-std=gnu99`.

## Lo que falta para llegar a un combate en wasm
Todo el lado host: el arcade enlaza el juego con `gen_host.py`/ELF nativo (datos en sitio, `span_begin/end`, tablas de la imagen con
direcciones nativas -> índices de tabla wasm), la capa nl/naomi/rd/snd compilada también a wasm o con traducción de punteros,
corrutina del juego (pila de wasm2c + `__stack_pointer`) y backend RSX. No medido: rendimiento de wasm2c en PPU.
