# Plan: conversión nativa de CvS2 arcade (Naomi) a PS3

Estado: borrador del 2026-11-26. Lo medido está marcado como **medido**; todo lo demás es hipótesis o trabajo pendiente.
Este plan no sustituye a `docs/PLAN.md` (línea PS2, que sigue viva) hasta que pase la compuerta G1.

## 1. Por qué otra línea

La línea PS2 llega a Groove Select en PS3 real pero no sostiene 60 fps en el combate. El cuello de botella medido es VU1:
el intérprete en la PPU cuesta **214,7 ns por instrucción** (~7 veces más que x86) y el presupuesto de 6 ms solo da
~27.900 instrucciones VU1 por frame (`docs/data/vu1bench.md`).

El repo `gibletto/cvs2-naomi-dc` (AGPL-3.0) es una **decompilación** del arcade Naomi (JP GDL-0007A y US GDL-0008) y de
la versión Dreamcast japonesa. No hay VU1 ni GS: la salida es una lista de polígonos para el PowerVR2. Sus puertos
(PC, 3DS, PSP, MiSTer) comparten `ports/port`. Referencias de rendimiento que da su propia documentación: la 3DS New
juega a velocidad completa y la PSP llega a 58-59 fps a 333 MHz (solo la versión Dreamcast).

Objetivo: **60 fps sostenidos en combate, juego nativo (no emulador)**, con el arcade japonés primero y el americano después.

## 2. Qué se sabe y qué no

| Hecho | Estado |
|---|---|
| El arcade JP compila en x86-32 y llega a un combate con la imagen descifrada (Ryu vs Sakura, ~frame 3600) | **medido** (2026-11-26) |
| `SNKGD_SL.BIN` JP y US se descifran con la PIC de MAME y coinciden con los SHA-1 publicados | **medido** |
| Los 282 `.c` del arcade compilan a wasm32 (clang, wasi-sdk 34); 9.195 funciones, 189 imports; wasm2c da 729 k líneas de C | **medido** |
| Ese C compila con ppu-gcc 7.2 (`-std=gnu99 -DWABT_BIG_ENDIAN=1 -DWASM_RT_USE_MMAP=0`): 6,6 MB de texto | **medido** |
| wasm2c frente a nativo en x86, sumas idénticas en los 4 núcleos (tabla en 2.1) | **medido** |
| Coste de wasm2c frente a nativo **en la PPU** | **pendiente** (paquete listo, falta ejecutarlo en la consola) |
| Coste de un frame de lógica de combate en x86 nativo | pendiente (hay que medirlo; ver F0) |
| Que el juego completo funcione bajo wasm2c | **no probado**: falta todo el lado host |
| Que 60 fps sean alcanzables en PPU + SPE | **desconocido** |

### 2.1 Microbenchmark (`scripts/build_wasm_bench.sh`, `ps3/wasm_bench/`)

Cuatro núcleos: `lz` (descompresor de sprites del puerto, código real), `trig` (`nlArcTan2`/`nlSin`/`nlCos` del puerto,
código real), `xform` (1024 vértices × matriz 4x4, sintético) y `walk` (512 nodos con punteros, sintético). Cada uno se
compila nativo y por clang → wasm2c → gcc; se comparan sumas de control. Tres variantes: nativo, wasm2c con comprobación de
límites y wasm2c sin ella.

x86 (medido, máquina compartida, ruido de ±20 %), ns por repetición:

| núcleo | nativo | wasm2c | sin límites |
|---|---|---|---|
| lz 4096 B | ~4.200-5.200 | ~5.200 (×1,0-1,2) | ~3.900 (×0,75) |
| trig | ~102 | ~100 (×1,0) | ~100 (×1,0) |
| xform | ~2.400-2.700 | ~4.200 (×1,6-1,7) | ~3.600 (×1,3) |
| walk | ~2.600-2.800 | ~3.800-4.100 (×1,4-1,6) | ~3.200 (×1,2) |

Lectura provisional: en x86 wasm2c cuesta entre 1× y 1,7× el nativo; el nativo de x86 autovectoriza `xform`, cosa que
en la PPU (`-mno-altivec`) no pasa. **Esto no vale para la PPU**: la PPU es en orden y los costes de acceso a memoria
y de intercambio de bytes pueden pesar mucho más. Resultado de PPU: ver `build/wasm_bench/cvs2_wasm_bench.pkg`, que escribe
`wbench.txt` en `/dev_hdd0/game/CVS2WB001/USRDIR/` y en `/dev_hdd0/tmp/`.

## 3. Arquitectura propuesta

```
 SNKGD_SL.BIN (descifrado, HDD/USB)
        |
 +------v----------------------------------------------+      PPU
 | juego + capas nl/naomi  (C -> wasm32 -> wasm2c -> C) |  hilo de lógica (corrutina del juego)
 | memoria = un bloque de 32 MB+, little-endian en wasm |
 +------+----------------+----------------+-------------+
        | listas rd      | sonido (AICA)  | pad / eeprom / VMU
 +------v------+  +------v------+  +------v------+
 | render RSX  |  | cellAudio   |  | PSL1GHT pad |
 | (hilo PPU)  |  | (SPE opc.)  |  |             |
 +------+------+  +-------------+  +-------------+
        | descodificación de texturas, hash, vértices -> SPE (como NotDC)
```

Decisiones:

1. **Frontera wasm.** Juego, `nl/`, `naomi/` (placa) y la lógica del sonido van dentro del módulo wasm, porque comparten
   estructuras por puntero. Fuera quedan: lista de dibujo (`rd`), muestras de audio, entrada, lectura del disco y guardado.
   Hay que fijar esa frontera en F1 porque decide cuánta traducción de punteros hace falta.
2. **Punteros de 32 bits y big-endian**: los resuelve wasm (memoria lineal de 32 bits, accesos con intercambio de bytes
   en `WABT_BIG_ENDIAN`). Ningún dato del juego se convierte en disco.
3. **Llamadas indirectas.** wasm exige firmas exactas en `call_indirect`; el juego castea punteros a función. Hay que
   desactivar esa comprobación en el runtime de wasm2c (la PPU llama igual que lo haría el código nativo) o usar un paso
   `fpcast-emu`. Sin eso el juego trapea.
4. **Corrutina del juego.** El juego corre como corrutina del host (`port/sys/coro_*.c`). Con wasm2c hay dos pilas (la de C
   y `__stack_pointer` en memoria lineal): al cambiar de corrutina hay que cambiar ambas. Alternativa: hilo PPU con
   traspaso por semáforos.
5. **RAM base.** `CVS2_RAM_BASE` del juego debe quedar en la memoria lineal (p. ej. 0x04000000, 32 MB) sin solapar el
   rango 0x0C000000-0x0E000000 que el CMake prohíbe.
6. **Reparto de trabajo** (copiado del patrón de NotDC-PS3, leído en `ps3/ps3_spe*.h`): la PPU lleva lógica y orquestación;
   las SPE, lo repetitivo y vectorial (decodificación y hash de texturas, construcción de vértices, mezcla de audio).
   Se decide con perfiles, no antes.

## 4. Fases y compuertas

### F0: medir antes de invertir (en curso)
- [x] Entorno: wasi-sdk 34 y wabt 1.0.42 en `build/wasmtools`; imagen `cvs2-linux-i386` para el build nativo de referencia.
- [x] Microbenchmark listo (`build/wasm_bench/cvs2_wasm_bench.pkg`, 1,1 MB).
- [ ] Ejecutarlo en la PS3 y anotar la tabla (el FTP de 192.168.1.110 no respondía al intentar subirlo).
- [ ] Medir la lógica de un frame de combate en x86 nativo (tiempo de `game` frente a `draw`; `F3` del PC o `CVS2_FRAMELOG`).
- **Compuerta G0:** wasm2c con límites ≤ 2,5× el nativo en `lz` y `walk` **y** estimación de lógica por frame en PPU
  ≤ 8 ms (= tiempo nativo x86 × factor PPU/x86 medido en los núcleos). Si no, se vuelve a la línea PS2 o se estudia un
  traductor SH-4 → PPC directo.

### F1: el módulo wasm completo en PC
- Compilar a wasm32 el programa arcade con las mismas opciones que el CMake de gibletto (`-fwrapv`, `-fno-strict-aliasing`,
  `-fsigned-char`, FMAC, etc.). Parchear los prototipos que wasm-ld convierte en stubs trampa (`strcpy` con 3 argumentos en
  `vms.c`, `pls24_set`, `jd_ef_set`; puede haber más al enlazar con el host).
- Sustituir `gen_host.py` (usa `nm`/`objcopy` nativos): colocar los datos del programa, las tablas de la imagen que apuntan
  a funciones (en wasm son índices de tabla) y los `span_begin/span_end` que usan para reiniciar.
- Host mínimo en PC (x86, wasm2c) con render por software y entrada por script.
- **Criterio:** mismas capturas (`CVS2_SHOT`, hashes por frame) que el build nativo hasta el combate.
- **Estado (2026-11-26): HECHO y verificado.** Las capturas de los frames 1800, 2400, 2800, 3200, 3600 y 4000 del build nativo coinciden pixel a pixel (0 píxeles distintos) con las del wasm2c; el contador `presented` nativo va un frame por delante del índice del arnés (nativo N = wasm N-1). El programa arcade JP corre como módulo wasm vía wasm2c en
  x86 y llega al combate Ryu vs Sakura (frame 3600 con el mismo guion de botones); la pantalla es correcta a ojo. Lógica
  del juego sin render: ~0,3 ms/frame en x86 (wasm2c `-O1`, 4000 frames en 1,3 s con el arranque de docker incluido).
  Archivos:
  `ps3/wasm_port/{wasm_host.c,harness.c,gen_stubs.py,patch_w2c.py,upstream.patch,upstream_new/}`, `scripts/build_wasm_game.sh`.
  Parches al upstream: prototipos (`jd_ef_set`, `pls24_set`, `nl*Matrix`, `nlInitLibrary`...), direcciones SH-4 crudas en
  `system.c` (`file_ram_tbl & 0x0ffffffc`, bucle de medición) envueltas en `RAM_ADRS`, `sys_font_thd/sys_spr_thd` como
  direcciones, imagen servida por import (`host_rom_read`).

### F2: wasm2c en PS3, sin gráficos
- **Estado (2026-11-26): paquete construido, sin probar en consola.** `scripts/build_wasm_game_ps3.sh` genera `build/gib/cvs2_arcade_w2c.pkg` (12 MB). Corre 3700 frames de lógica con el guion de botones y registra ms/frame en `/dev_hdd0/tmp/cvs2_w2c.txt`. Necesita `SNKGD_SL.BIN` en un USB (`/dev_usb000/`) o en `/dev_hdd0/game/CVS2NAT01/USRDIR/`. Coroutinas con hilos PPU y semáforos.
- Build PSL1GHT con `WABT_BIG_ENDIAN`, lectura de `SNKGD_SL.BIN` descifrado desde HDD/USB (el descifrado se hace en PC con
  `tools/cvs2rom.py`-equivalente; DES en la consola es opcional).
- Corrutina o hilo del juego en PPU; bucle de 59,94 Hz; log por FTP como en la línea PS2.
- **Criterio:** llega a un combate en la consola y los hashes de estado coinciden con PC. Medir ms/frame de lógica.
- **Compuerta G1:** lógica ≤ 8 ms/frame en combate en PS3 real. Si pasa, esta línea pasa a ser la principal.

### F3: render RSX
- **Estado (2026-11-26): paquete construido, sin probar en consola.** `scripts/build_wasm_app_ps3.sh` -> `build/gib/cvs2_arcade_rsx.pkg`.
  Mitad CPU portable (`ps3/wasm_port/rdx.c`: lee `RD_FRAME` de la memoria wasm, ordena la lista translúcida de lejos a cerca,
  decodifica texturas a ARGB8 con caché por arena, niebla por vértice, vértices en clip space con w=1/z para UV con perspectiva)
  y mitad GPU (`rd_rsx.c`: 5 fragment programs NV40 en asm, `rdx_view.c` rasteriza en x86 lo mismo que recibiría la GPU y
  se parece a la salida de `rd_soft` salvo filtrado de bordes). App en `app_ps3.c`: pad, autoplay hasta el combate, capturas
  `shot_N_{soft,rt,disp}.ppm` y log `cvs2_rsx.txt` en `/dev_hdd0/game/CVS2NAT01/USRDIR/` y `/dev_hdd0/tmp/`.
  Pendiente: mipmaps, TABLE2 de niebla, texturas swizzled (ahora lineales), `rd_gpu` (T&L en GPU), cortes de translúcidos.
- Backend para las listas `rd` (el de gibletto usa OpenGL de función fija; aquí RSX con los shaders ya hechos para el GS
  como punto de partida): z de 24 bits, mezcla y texturas paletizadas del PVR2.
- Reutilizar `plat/ps3/rsx_front.c` y la captura L3+R3.
- **Criterio:** capturas iguales a PC en pantallas de menú, selección y combate.

### F4: audio
- AICA/driver de sonido del arcade en modo C nativo (`snd_drv.c`, "mode 3": sonidos hasta ~1 ms antes) → `cellAudio`.
  Confirmar primero que el arcade lo usa sin emular el ARM7.
- Opcional: mezcla en SPE.

### F5: rendimiento
- Decidir con perfiles: quitar comprobaciones de límites (memoria potencia de 2 con máscara), `-O2`/`-O3` por módulo, orden de
  funciones calientes, SPE para texturas/vértices/audio, PGO si hay herramienta.
- **Compuerta G2:** 60 fps sostenidos en un combate completo de 99 s en consola real.

### F6: producto
- Guardado (EEPROM y backup de la placa) en `/dev_hdd0`, menú de test/servicio, coin y free play, ajustes, `.pkg` y versión US.
- Revisar la licencia (ver riesgos).

## 5. Riesgos

| Riesgo | Efecto | Mitigación |
|---|---|---|
| wasm2c es lento en la PPU (en orden) | no hay 60 fps | G0 y G1 antes de seguir; opciones: sin límites, SPE, traductor SH-4 → PPC |
| Llamadas indirectas con firma distinta | trampas en ejecución | desactivar la comprobación en el runtime o `fpcast-emu` |
| Prototipos sucios no vistos aún | trampas al llegar a esa ruta | parchear al enlazar; ejecutar en PC con trampas visibles |
| Tamaño y tiempo de compilación (729 k líneas, 16 archivos; ~minutos con ppu-gcc) | iteración lenta | dividir con `--num-outputs`, compilar en paralelo, caché de objetos |
| Maquinaria del repo upstream muy atada a ELF nativo (`gen_host.py`, spans, tablas con direcciones) | trabajo en F1 mayor del previsto | es la estimación más incierta; medir en F1 con un subconjunto |
| Licencia AGPL-3.0 del código upstream | un derivado queda bajo AGPL | decidir antes de publicar; no copiar código a este repo sin decidirlo |
| Datos de usuario (imágenes, BIOS, PIC) | no se pueden redistribuir | siguen fuera del repo (`arcade/` en `.gitignore`) |
| Diferencias con la placa real (FMAC, floats, división por cero → 0) | desincronía | las opciones de compilación de upstream ya las cubren; comparar hashes contra el build nativo |

## 6. Qué se reutiliza de la línea PS2

Capa PS3 (arranque, RSX, `cellAudio`, pad, empaquetado `.pkg`), `scripts/dk`, flujo de captura y log por FTP, backend RSX del
z de 24 bits, y la arquitectura de memoria de un solo bloque con intercambio de bytes en un único punto (ADR 0001).

## 7. Decisiones abiertas

1. ¿Frontera wasm solo con el juego, o juego + `nl` + `naomi`? (se decide en F1)
2. ¿Corrutina propia o hilo PPU para el juego?
3. ¿Se mantiene la línea PS2 en paralelo hasta G1?
4. ¿Qué hacer con la licencia si se usa código de upstream?

## 8. Reproducir lo hecho

```sh
# entorno de wasm (una vez): wasi-sdk 34 y wabt 1.0.42 sueltos en build/wasmtools; clang corre dentro del contenedor
export DK_IMAGE=mayo2853/ps3dev-latest:latest
scripts/build_wasm_bench.sh x86   # compila y ejecuta el microbenchmark en x86
scripts/build_wasm_bench.sh ps3   # genera build/wasm_bench/cvs2_wasm_bench.pkg (title CVS2WB001)
```

Sonda previa del juego completo: `docs/data/wasm2c_probe.md`. Datos arcade del usuario: `arcade/` (ignorado por git).

## F4 — sonido (HECHO en PC, sin probar en PS3)
- `snd/` entra en el módulo wasm; `setjmp/longjmp` de `snd_drv.c` pasan a `host_try/host_throw` (el anfitrión guarda los puntos de salto y restaura `__stack_pointer`).
- Exports `cvs2_snd_frame` / `cvs2_snd_ptr` (~736 muestras estéreo a 44100 Hz por frame).
- Verificado en x86: el audio del wasm es idéntico muestra a muestra al del build nativo (5 885 762 muestras, 0 diferencias, 4000 frames).
- PS3: `app_ps3.c` remuestrea 44100→48000 con ajuste suave según el llenado del anillo y lo entrega por cellAudio en un hilo; el log (`cvs2_rsx.txt`) cada 120 frames muestra ms de sonido, llenado del anillo, underruns y overruns.

## Empaquetado y actualizaciones
- El pkg (`build/release/cvs2_arcade.pkg`, ~2,4 MB) contiene solo el lanzador (`ps3/launcher/launcher.c`) y `game_full.bin` (juego completo comprimido con zstd).
- Al iniciar, el lanzador crea/actualiza `USRDIR/game.self` y lo ejecuta con `sysProcessExitSpawn2`.
- Cada versión nueva: `scripts/release.sh` genera `build/release/patch.bin` (delta zstd `--patch-from`, ~80 KB frente a 10 MB). Se sube por FTP a `/dev_hdd0/game/CVS2NAT01/USRDIR/` (o un USB en `/cvs2/`); se aplica y se borra al siguiente arranque. Verifica CRC; conserva `game.prev.self`; `rollback.txt` arranca la anterior.
- Probado en x86 (full + delta). Sin probar en consola: `sysProcessExitSpawn2` con fself.
- Si no hay FTP: el patch puede ir en un USB (`/cvs2/patch.bin`), sin instalar pkg.

## F5 (preparación): memoria con máscara en vez de comprobación de límites
- `CVS2_NOBOUNDS=1` en `patch_w2c.py` cambia la comprobación de cada load/store (comparar y saltar) por `addr &= 0x07FFFFFF` (una AND). Requiere memoria fija de 128 MB: enlazar con `CVS2_MEM=134217728 CVS2_MEMMAX=134217728 build/gib/wlink.sh` (por defecto 112 MB, con máximo de 256 MB).
- Verificado en x86: el audio de 4000 frames es idéntico al nativo. El beneficio en la PPU (en orden) no está medido; hay que probarlo en consola.
- Riesgo: 128 MB de wasm + arenas de texturas de 2×40 MB en los 256 MB de la PS3. Si el log muestra falta de memoria, no usarlo.
- Un acceso fuera de rango ya no da trampa: da un valor envuelto.

## Resultados en consola real (2026-11-27)
Primera vez en una PS3 con HEN. La app es "CvS2 Naomi Native" (`CVS2NAT01`); el pkg headless es `CVS2NAT02`.

**Resuelto**
- **El arranque colgaba en `cvs2_init`** (1 lectura de ROM y nada más). Causa: en big-endian wasm2c guarda la memoria invertida byte a byte (`data_end - addr - n`) y el código del anfitrión (ROM, sonido, listas de render, guardado) asumía el orden normal. Arreglo en `patch_w2c.py`: imagen en orden little-endian y bswap en cada load/store (una instrucción lwbrx/stwbrx). Tras eso `cvs2_init` tarda 0,7 s.
- El lanzador, las actualizaciones por `patch.bin` (zstd delta), `stage.txt` (parar el arranque en una etapa 1-5), `trace.txt` (latido de `cvs2_init`) y la inicialización del render RSX funcionan.
- El juego corre a ~60 fps en atracción y menús; el audio suena (cellAudio 48 kHz).

**Hallazgos de render (RSX)**
- Herramientas de depuración en el mando: L1 cicla modos (1 sin niebla, 2 sin z, 4 sin mezcla, 8 solo programa plano, 16 solo textura, 32 factor de niebla, 64 color de niebla, 128 color base, 256 textura+offset); L2 hace un barrido de 10 modos con captura al final de cada uno; L3+R3 captura. Los nombres de captura llevan el modo (`shot_<frame>_d<modo>_*.ppm`).
- Textura sola y textura+offset salen idénticas al render del juego, con sprites. El paso final de niebla (`LRP` o `ADD`+`MAD` con `fragment.texcoord[3]`) producía `niebla * (1 + color)`, que veló la imagen aun con el factor de niebla en 0 (modo 32). Causa no aclarada. Por ahora **la niebla está quitada de los shaders**; hay que reintroducirla de otra forma (p. ej. calculada en CPU por vértice).
- Con mezcla (blend) activa los sprites de los personajes desaparecían; sin mezcla aparecían con cajas negras (las partes transparentes). Por comprobar tras quitar la niebla.
- Pantalla negra en menús y ranking: se dibujan casi todo con mezcla.

**Rendimiento medido**
- Atracción/menús: 50-60 fps. En combate 23 fps: `rdx_build` ~28 ms y juego ~10 ms por frame. Es el cuello de botella de F5. Con capturas el juego se pausa (cada captura ~1 s).
- Audio: se genera por frame, así que por debajo de 60 fps suena lento y con cortes (underruns).

**Apagados de la consola**
La PS3 se apagó por sí sola en dos ocasiones al lanzar la app normal. En la primera no se había escrito ningún log (ni `launcher.txt`); en la segunda tampoco hay conclusión. Sin causa confirmada: puede ser consumo/calor, HEN o el arranque; conviene probar con la consola fría y vigilar la temperatura. Dos cuelgues anteriores se debieron al bucle de `cvs2_init`, ya corregido.

## F5: primeras optimizaciones de `rdx_build` (2026-11-27)
- Medido en x86 con temporizadores (`rdx_summary` imprime `build ms: total = pre + sort + tex + tri` y Kpx/ms por formato): el coste de `rdx_build` es casi todo la **decodificación de texturas** (en combate ~3 ms en x86, ~28 ms en la PPU); el recorrido de triángulos cuesta ~0,05 ms y la ordenación 0,02 ms.
- Los formatos de 16 bits (A1R5G5B5, R5G6B5, A4R4G4B4) dominan los píxeles decodificados, con una división por píxel en el de 565.
- Cambios: (1) las texturas de 16 bits van a la GPU **tal cual**, con cada palabra intercambiada (`RDX_NATIVE16`, solo en la app de PS3): la mitad de bytes escritos en la memoria de la GPU y sin decodificación por píxel; si la textura no usa alfa, el remap fuerza A=1. Las paletizadas siguen decodificándose a ARGB8. (2) Vértice compacto de 36 bytes (antes 80): colores como 4 bytes normalizados, sin relleno ni color de niebla. (3) Arenas de texturas de 24 MB (antes 40). (4) Sin trabajo de niebla por vértice mientras los shaders no la usen.
- Sin medir en consola: todo esto es el parche 11. Si la imagen sale mal, el sospechoso es el formato nativo (orden de bytes o remap) o el atributo de color de 4 bytes.
- Arreglo en el arnés x86: reservaba una textura con `malloc` por cada una y nunca la liberaba; en una corrida larga llenaba la memoria del PC (la causa más probable de que el PC se reiniciara). Ahora usa dos arenas por paridad de frame, como la consola.

## Hito: render RSX correcto desde el intro hasta el combate (2026-11-27, parche 12)
- Causa del negro: los shaders que combinaban dos interpolantes en una instrucción (color base + offset) daban negro en la RSX tras pasar a vértices de 36 bytes. Se arregló copiando cada interpolante a un registro temporal antes de combinarlos. Con eso se ve todo por defecto: intro, menús, selección y combate.
- Observado por el usuario: el combate va algo más lento de lo normal, según la carga del stage (mejor con los fondos giratorios de los super finish); el resto va muy bien. Tras el segundo stage del modo arcade la PS3 se colgó y hubo que reiniciarla (causa por investigar con los logs).
- Pendiente: niebla, mezcla/translúcidos (revisar), rendimiento en combate (juego ~10 ms + build 6-9 ms), el cuelgue tras el segundo stage.

## Sesion del 2026-11-27 (parches 12 a 23)
- Render RSX correcto de intro a combate; la intro ya no tiene hipo (era una captura fija mia, quitada en el parche 23).
- Cache de texturas entre frames (una arena de 40 MB vaciada solo al llenarse) y contadores nuevos en el log (ROM, guardado, corrutinas, `tex_fail`).
- Abierto: en algunos stages (Aomori, London) la PS3 carga el stage sin ~100 texturas y con un parón de ~20 s; en x86 se ve completo.
  Causa sin confirmar: ver `docs/PLAN-CAUSA-TEXTURAS-STAGE.md` (primero comprobar la ROM de la PS3 por rangos de CRC).
