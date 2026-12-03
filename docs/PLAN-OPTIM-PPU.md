# Plan: optimizaciones del port nativo para la PPU (wasm2c + RSX)

Fecha: 2026-11-29. Relacionado: `docs/PLAN-NAOMI-NATIVE.md` (compuerta G2: 60 fps sostenidos en combate).

## Punto de partida (medido en consola, `build/ps3logs/cvs2_rsx.txt`, combate en torno al frame 47-48k)

| Parte | ms/frame |
|---|---|
| juego (wasm2c) | 8,4-9,8 |
| `rdx_build` | 4,7-5,4 (pre 0,8 + sort 0,1 + tex 1,7 + tri 2,4) |
| sonido (AICA dentro de wasm) | 3,0-3,4 |
| envío al GPU | 0,5 |
| **total** | **~17-19 ms → 52-58 fps** (faltan 1-3 ms para 60) |

Estado del código al empezar este plan: la versión 0.3 de gibletto está fusionada en `build/gib/repo` (los parches wasm
aplicaron sin conflicto). El ritmo de arcade (59,79 fps, `cvs2_set_rate` + `rate.txt`) está en `wasm_host.c` y
`app_ps3.c`. Nada de esto está commiteado ni probado en consola.

## Hallazgos

1. **El contador de profundidad de pila de wasm2c sigue activo.** Los scripts pasan `-DWASM_RT_USE_STACK_DEPTH_COUNT=0`,
   pero esa macro no existe: la de wasm-rt.h es `WASM_RT_STACK_DEPTH_COUNT`. Con `WABT_BIG_ENDIAN` se activa siempre, así que
   cada función del juego hace `++` + comparación al entrar y `--` al salir sobre una variable TLS (en el desensamblado:
   `ld r9,0(r2); add r9,r9,r13; lwz; addi; stw` tras cada llamada).
2. **Cada acceso a memoria lee `mem->size`, compara y luego lee `mem->data`** (en `cvs2_10.c.o` hay 1.082 `cmpld`). wasm2c
   ya cachea la base en cada función (`wasm_rt_local_memory_base`), pero no la usa en big-endian sin mmap
   (`WASM_RT_USE_LOCAL_MEMORY_BASE_SIZE_FOR_THIS_MODULE` = 0). Tampoco serviría tal cual: sin mmap, `realloc` puede mover
   la memoria cuando crece.
3. **Posible bug con la memoria en crecimiento (sin confirmar que ocurra).** La memoria sí crece (`wasm_rt_grow_memory` en
   `cvs2_20.c`: el malloc de wasi-libc). Con `WABT_BIG_ENDIAN`, `expand_data_allocation` hace
   `memmove(new_data + new_size - old_size, new_data, old_size)` y pone a cero el *principio*, pensado para la memoria
   invertida. `patch_w2c.py` ya la dejó en orden little-endian, así que si la memoria creciera en la PS3, **todo su
   contenido se desplazaría**. Empieza con 112 MB; no sabemos si llega a crecer. Hay que medirlo (el paso 2 lo registra).
   Si crece, podría tener relación con los stages sin texturas (`docs/PLAN-CAUSA-TEXTURAS-STAGE.md`).

## Paso 0: la memoria que crece sin parar (caché de ROM) — causa probable de los stages sin texturas

**Medido en x86** (binario actual, sin recompilar; VmSize del proceso: con `WASM_RT_USE_MMAP=0`, cada `memory.grow` es un
`realloc` visible):

| frame | VmSize | lecturas de ROM |
|---|---|---|
| 24.000 | 142 MB | ~500 |
| 63.000 | 146 MB (empieza a crecer) | ~710 |
| 261.000 | 174 MB | 1.113 |
| 666.000 | 192 MB (sigue subiendo) | — |

En una prueba de 300k frames, VmSize se quedó quieto exactamente mientras no hubo lecturas de ROM nuevas (frames
232k-293k).

**Causa:** `naomi_gd.c` guarda cada bloque de 64 KB que lee y no suelta ninguno mientras no se pase de
`naomi_rom_cache_bytes`, que vale por defecto `192u << 20` (*"the whole image, on the PC"*). La imagen pesa 152 MB. Solo
el front end de la 3DS ajusta ese límite; `wasm_host.c` no lo toca, así que la caché acaba ocupando la imagen entera dentro
de la memoria wasm. No es una fuga en sentido estricto, pero en la práctica actúa como una.

**En la PS3** (sumando `rom: N lecturas, X MB` del log): la caché llevaba 42 MB en el frame 40.080, el frame del parón
(17,8 fps) y de los stages blancos. Es el mismo umbral en el que x86 empieza a crecer: el heap llena los 112 MB iniciales
y pide `memory.grow`. En la PS3, el `realloc` de un bloque de 112 MB casi seguro falla (~213 MB de memoria de usuario).
Entonces fallan los `host_try_malloc` de texturas de `nl_tex.c` ("no memory ... not drawn") y esas texturas no se dibujan.
gibletto arregló esto mismo en la 3DS (0.0.2: *"Stages no longer come out white when memory runs short"*), pero con
`naomi_rom_room`/`naomi_rom_trim` bajo `#ifdef __3DS__`, que el build wasm no compila. Si el `realloc` llegara a
funcionar, el hallazgo 3 (el `memmove` big-endian) corrompería la memoria.

**Arreglo:**
- `wasm_host.c`: `naomi_rom_cache_bytes = 32 MB` antes de `naomi_init`. Lo que no es caché ocupa unos 69 MB (112 − 43),
  así que el total queda en ~100 MB: por debajo de los 112 MB iniciales, sin crecer nunca y dentro de los 128 MB fijos del
  paso 2. Cuando la caché se llena, suelta el bloque usado hace más tiempo (LRU, `let_go`), y un fallo de caché es una
  lectura de 64 KB del disco duro (el log ya mide `rom ... ms`).
- **El mensaje de error tampoco se veía:** `fd_write` (`harness.c`), por donde sale `host_log` del juego, leía los
  punteros y longitudes de la memoria wasm (little-endian) sin byte-swap en la PPU. En la PS3, cualquier `host_log`
  apuntaba a una dirección absurda. Se corrige con el swap en big-endian, y en la app se copia además a `cvs2_rsx.txt`,
  para que mensajes como "textures: no memory" queden en el log por FTP.

**Verificación:** en x86, VmSize debe quedarse plano durante 300k+ frames, y las capturas de los frames de antes deben
salir iguales (la caché solo cambia cuándo se lee la ROM, no lo que se lee). En la PS3: la línea `memoria wasm` no debe
crecer y Aomori/London deben salir con texturas. Si un stage sigue blanco, el log dirá ahora por qué.

## Paso 1: quitar el contador de pila

- En `ps3/wasm_port/ps3_app_inner.sh` (PS3) y `scripts/build_wasm_game.sh` (x86, para validar con la misma
  configuración): sustituir `-DWASM_RT_USE_STACK_DEPTH_COUNT=0` por
  `-DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -DWASM_RT_MEMCHECK_BOUNDS_CHECK=1`.
- **Trampa:** sin el contador, wasm-rt.h considera disponibles las *guard pages* y las elige por defecto (necesitan mmap y
  un manejador de señales, que en la PS3 no hay). `WASM_RT_MEMCHECK_BOUNDS_CHECK=1` mantiene la comprobación explícita.
- Coste: un desbordamiento de la pila nativa ya no daría trap, sino un cuelgue. Las corrutinas son hilos PPU con su
  propia pila, y ningún código nuestro usa `wasm_rt_call_stack_depth`.

## Paso 2: memoria wasm fija de 128 MB en .bss, con máscara en vez de comparación

Con `CVS2_FIXEDMEM=134217728` en el entorno de `patch_w2c.py`:

- `cvs2-impl.h`: `extern uint8_t cvs2_wasm_mem[];` y `MEM_ADDR` / `MEM_ADDR_MEMOP` pasan a `&cvs2_wasm_mem[addr]`: una
  dirección constante (entrada del TOC), sin cargas que dependan de `instance`. `MEMCHECK_DEFAULT32` pasa a
  `a &= 0x07FFFFFF` (es la opción `CVS2_NOBOUNDS`, que ya existía). Un acceso fuera de rango cae dentro de la memoria en
  vez de dar trap; el array lleva 16 bytes de margen para el último acceso de 8 bytes.
- Una copia parcheada de `wasm-rt-mem-impl.c` y de `wasm-rt-mem-impl-helper.inc` en el directorio de build (las de wabt no
  se tocan):
  - `wasm_rt_allocate_memory` apunta `data` a `cvs2_wasm_mem` (aborta si lo inicial no cabe);
  - `expand_data_allocation` no mueve nada: pone a cero lo nuevo y devuelve error si se pasa de 128 MB. **Esto elimina
    también el bug del hallazgo 3**;
  - `wasm_rt_free_memory` no hace `free` de un array estático.
  - Solo para la memoria normal (`WASM_RT_MEM_OPS`); la compartida queda como está (el módulo no la usa).
- `-DWASM_RT_GROW_FAILED_HANDLER=cvs2_grow_failed` (solo PS3): si un malloc del juego pidiera más de 128 MB, queda en el
  log (`cvs2_rsx.txt`) en vez de fallar en silencio.
- Log del tamaño de la memoria wasm: en `app_ps3.c`, en la línea de cada 120 frames, y en `harness.c` al terminar
  (x86). Así sabremos si la memoria crece y hasta dónde.
- Riesgo: un .bss de 128 MB en el ELF (antes eran 112 MB de `calloc` en tiempo de ejecución: memoria parecida). Si el
  cargador o la memoria de usuario (~213 MB) no lo aguantan, la app no arrancará; se vuelve atrás quitando
  `CVS2_FIXEDMEM` del script.

## Verificación (cuando el usuario autorice builds)

1. x86: `scripts/build_wasm_game.sh` y luego `build/gib/cvs2_w2c arcade/SNKGD_SL.BIN 40000` en un directorio temporal.
   Mirar el tamaño final de la memoria en la salida. Comparar el hash por frame y las capturas `CVS2_SHOT` con las de
   antes del cambio (deben ser idénticas: el cambio no altera la semántica mientras no haya accesos fuera de rango).
2. PS3: `scripts/release.sh > log; echo rc=$?` (no con pipe) → `patch.bin` por FTP. Comparar `juego X ms` en
   `cvs2_rsx.txt` con la tabla de arriba, en el mismo combate de autoplay.
3. Si algo falla, cada paso se desactiva por separado: paso 1 = flags de `cc.sh`; paso 2 = la variable `CVS2_FIXEDMEM`.

## Resultados en x86 (2026-11-29, pasos 0-2 juntos)

- 300.000 frames del modo demo, comparados con el binario anterior (0.3 + ritmo de arcade): las 20 capturas (frames 900 a
  299.000) tienen **el mismo hash**.
- Memoria: el proceso nuevo se queda plano en 156,7 MB (los 128 MB fijos + el resto). La memoria wasm termina en 117,8 MB
  (1.797 páginas, 5 más que las iniciales), sin crecimientos rechazados. El anterior crecía de 142 a 174 MB en el mismo
  tramo.
- Lecturas de ROM: 1.130 → 1.585 (la caché de 32 MB vuelve a leer unos 29 MB en ~83 minutos de juego).
- Velocidad: 60.000 frames en 5,1-5,2 s frente a 7,9-8,6 s (~37 % menos). En la PPU la proporción será otra: hay que
  medirlo en consola.

## Resultados en la PS3 (2026-11-29, release 24, modo arcade, ~50.000 frames)

- Arranca con el .bss de 128 MB; `ritmo del juego: 59.79` en el log.
- Memoria wasm plana en 112 MB, 0 crecimientos rechazados; sin lecturas de ROM tras la carga; `tex_fail` 0 al final.
- Dos stages jugados sin quedarse pegado. Combate pesado: juego 5,6-6,1 ms, build 3,6-3,9 ms, 3,7-4,6 ms de margen en la
  espera del flip; 59,5-60 fps con unos 85 frames repetidos en 14 min (el pacer de 59,79).
- Antes: juego 8,4-9,8 ms, 52-58 fps. Quedan tramos de 50-52 fps al principio (menus y primeros combates, juego 11-12 ms).

## Paso 3 hecho (release 25-26): vértices con AltiVec

- `rdx.c`: el rango de 1/w se saca comparando los bits como enteros; los vértices los construye `vmx_tri` (carga con byte-swap
  directa a registros vectoriales, área, culling, profundidad y 1/w en la unidad vectorial, `stvewx` para escribir). Solo
  `rdx.c` se compila con `-maltivec`. `novmx.txt` en USRDIR vuelve a la ruta escalar; `vmxcheck.txt` compara cada triangulo
  contra la escalar (la release 25: 9,4 M de triangulos, 0 decisiones distintas, 0 colores distintos, error max 4,8e-6 en NDC).
- Sprites en blanco: el arena de texturas (40 MB) se llenaba a mitad de frame y las texturas nuevas no se dibujaban
  (`tex_full`). Ahora se vacia al empezar el frame si quedan menos de 12 MB (`RDX_HOST.room`). Release 26: `tex_full` 0,
  `tex_fail` 0, 52 vaciados del arena en ~23.000 frames, pico 29 MB.
- Resultado en consola (2 jugadores, release 26): 59,5 fps de media, 60 fps en combate; build 1,3-2,2 ms (antes 3,6-5,4).

## Paso 5 hecho (release 27): el sonido en su hilo

- `app_ps3.c`: `snd_job` (cvs2_snd_frame + audio_push) corre en un hilo PPU justo despues de `cvs2_frame`, mientras el principal hace
  `rdx_build` y `rdg_draw`; `snd_join` espera antes de volver a llamar al modulo (comparten sus globales: el puntero de la pila
  sombra). Mismas llamadas en el mismo orden: el sonido sale igual. `novsnd.txt` vuelve al hilo unico.
- China (combate contra la CPU): 57,6-60 fps (antes 54-58). La espera del principal es ~0, pero los dos hilos comparten el nucleo:
  el sonido pasa de 2,2 a 3,0 ms y `build` de 3,0 a 4,1 ms. Suma: juego 11,5-12 + build 4,1 + envio 0,7 ~ 16,8 ms (limite 16,7).
- Los `underruns` de audio suben solo en los tramos por debajo de 59,79 fps (el juego produce menos audio del que se consume).

## Donde se va el tiempo en China (perfil en x86, `CVS2_PROF=a:b` en el harness)

Frames de la demo con el mismo patron que China (juego 5 veces mas caro que en reposo: ventanas 70.800-72.600 y 77.400-78.900):

| funcion (modulo wasm) | pesado | ligero |
|---|---|---|
| `primitive` (nl_obj.c: transforma y ilumina los vertices de un modelo 3D) | 45-46 % | 33 % |
| `rd_strip` (rd.c: tiras a triangulos de la lista del frame) | 19-23 % | 15 % |
| `triangle` (nl_obj.c: triangulos recortados) | 1-14 % | 20 % |
| resto (char_disp, draw, unpack_again, lz16...) | <3 % cada una | |

Es siempre lo mismo: la transformacion e iluminacion de modelos en la CPU; en China hay mas modelos. En la PPU cada carga de float del
modulo es `lwbrx` + `stw` + `lfs` y cada almacenamiento `stfs` + `lwz` + `stwbrx` (un load-hit-store por acceso: en `primitive`, 259
`lfs` frente a 122 `lwbrx`), lo que encarece justo este codigo.

Probado y descartado: `rd_cull_early` (la biblioteca descarta antes de iluminar los triangulos fuera de pantalla; export
`cvs2_set_cull_early`). Las capturas salen iguales (mismo hash), pero en x86 no gana (4 % mas rapido en una ventana, 8 % mas lento en
otra). Queda como interruptor, apagado.

Palanca real: `rd_gpu_tl` (la biblioteca entrega los modelos como mallas y el RSX los transforma e ilumina, como hacen la PSP, la 3DS
y la MiSTer). Hay que implementar `rd_gpu_mesh_make/free`, `rd_gpu_put`, `rd_gpu_group` (mallas en VRAM, matriz por modelo, vertex
program con luz y niebla, pasadas para los translucidos). Es un trabajo grande y con riesgo de diferencias visuales.

## Pasos siguientes (no incluidos en esta tanda)

3. (hecho, arriba) `rdx_build` sin stalls *load-hit-store*: rango de z con enteros; `depth_of` y la proyección al vertex program; culling
   en el RSX. Objetivo: tri + pre de 3,2 ms a menos de 1 ms.
4. Texturas con paleta (fmt5) como índice B8 + paleta de 256×1 resuelta en el fragment program (4 veces menos bytes
   escritos en VRAM, sin decodificar por píxel). Objetivo: tex de 1,7 ms a unos 0,4 ms.
5. (hecho, arriba) Sonido fuera del hilo del juego: `ports/port/snd` compilado nativo (cuidado con el big-endian) en el segundo hilo de la
   PPU o en una SPE (gibletto ya lo separa con `snd_set_defer` en PSP, 3DS y MiSTer).

## Modelos 3D en la GPU, medido en la consola (2026-12-02)

El camino `rd_gpu_tl` (docs/PLAN-GPU-TL.md) funciona en la PS3 con el culling de caras invertido: en China el juego baja de 10-12 ms a 4,3-5,5 ms por frame y se sostienen 60 fps con el entrenamiento activo. Ver el resultado en PLAN-GPU-TL.md.
