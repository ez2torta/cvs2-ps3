# Plan: buscar la causa de los stages sin texturas y del parón de ~20 s

## Estado al 2026-12-03

- **Causa más probable: H3 (memoria), con el mecanismo identificado en `docs/PLAN-OPTIM-PPU.md`, paso 0.** La caché de ROM
  de `naomi_gd.c` guardaba hasta 192 MB dentro de la memoria wasm; en la PS3 llevaba 42 MB en el frame del parón, el heap
  pedía `memory.grow`, no había memoria y fallaban los `malloc` de texturas. Arreglo (desde la v0.3): caché de 32 MB en
  `wasm_host.c` y memoria wasm fija de 128 MB.
- **Verificado en x86 (build 73, el mismo módulo que la PS3):** 300.000 frames de demo (~83 h de juego) con la memoria wasm
  plana en 112 MB, 0 crecimientos rechazados y ningún aviso de memoria; en los frames del fallo (38.701 y 39.901) carga 81-82
  texturas de 16 bits, como antes. Antes del arreglo, x86 pedía 124 MB en el mismo punto.
- **Verificado en la consola (2026-12-03, build 73, modelos 3D en el RSX): CERRADO.** Demo sin tocar el mando hasta el frame
  51.480 (~14 min): memoria wasm plana en 112 MB, 0 crecimientos rechazados, 0 avisos de memoria, 0 bloques lentos (el peor,
  7,4 ms de juego; antes 167 ms), 0 fallos de textura y 0 mallas fallidas. En el stage de los frames 38.400-39.600 la PS3 carga
  41-45 texturas de 16 bits (antes 0; x86 53-56) y a la vista ningún escenario salió blanco. La caché leyó 40,7 MB del disco
  hasta el frame 40.000 y ninguno después. H1 descartada: los CRC de los dos tramos del ROM en la consola coinciden.
  Los conteos por formato no calzan exactos con x86 (en 30.600-31.800 la PS3 usa ~31 texturas de formato 0 donde x86 usa
  formato 1, con totales parecidos): el demo no es idéntico frame a frame entre las dos máquinas; no es el patrón del bug.
  Log: `build/ps3logs/prueba_stage_2026-12-03/cvs2_rsx.txt` (no versionado).

### Protocolo de prueba en la consola (~15 minutos, casi todo esperando)

1. Instalar la build (v0.4-exp o posterior). En `USRDIR/` crear `debug.txt` (vacío) para las líneas `rdx` cada 600 frames.
   Opciones → «Pasar solas las pantallas iniciales» **apagado** y sin sesión de entrenamiento activa.
2. JUGAR y **no tocar el mando**: el juego queda en el demo, igual que la referencia de x86. Esperar ~13 minutos (frame
   ~48.000; a 59,79 fps, 40.000 frames son 11 min).
3. Bajar `/dev_hdd0/game/CVS2NAT01/USRDIR/cvs2_rsx.txt` por FTP y correr
   `python3 tools/stage_check.py cvs2_rsx.txt`. Compara con `docs/data/stage_tex_ref_x86.csv` y marca: memoria que crece,
   crecimientos rechazados, bloques lentos (el parón), avisos de memoria del juego y frames con el stage sin texturas.
4. H1 de paso, por FTP (CRC de los dos tramos que lee la carga del stage; ver H1 abajo, la ruta es la del ROM que diga
   `imagen:` en el log).
5. Vistazo rápido opcional: ENTRENAMIENTO con escenario 0 (Japón, festival de linternas: probablemente Aomori, por las carrozas) y 4 (Inglaterra, calle del bus: probablemente London). No reproduce
   la memoria llena de una sesión larga, pero confirma que el stage se dibuja.

Si `stage_check.py` no marca nada: bug cerrado (H3). Si marca stage sin texturas **con** la memoria plana y sin rechazos:
H3 queda descartada y siguen H1 (CRC) y H2.

Estado al 2026-11-27 (fin de la sesión; la PS3 apagada). Todo lo de abajo son teorías y pruebas
preparadas; nada se ha confirmado en la consola salvo lo marcado como **evidencia**.

## 1. El síntoma

En el demo en bucle, al cargar algunos stages (Aomori, London) pasan dos cosas, a veces juntas:

1. **Parón de ~20 s**: durante unos 120 frames el juego tarda ~167 ms por frame (lo normal es 2–10 ms). Mismo frame
   (38400) en dos corridas distintas con la misma versión: es determinista. En otra corrida cayó en el 30480 (London).
2. **Stage sin texturas**: los sprites se ven bien; el fondo 3D y el suelo salen blancos y sobreexpuestos, a veces con
   un rectángulo blanco donde falta una textura.

También hubo corridas donde las texturas "murieron" **sin** parón detectado.

## 2. Evidencia

| Hecho | Fuente |
| --- | --- |
| En x86, el mismo frame (39410) se ve completo: cielo estrellado, ciudad, carrozas y suelo con textura. El render del juego y el mío (`rdx_view`) coinciden. | `wshot_39410.raw` y `rdxview_39410.raw` (x86, sin PS3) |
| En el frame equivalente, x86 tiene ~84 texturas de formato 1 (16 bits) y la PS3 tiene 0 (solo ~34–50 de 4 bits con paleta). Faltan ~100 texturas del stage. | línea `rdx:` del log de la PS3 frente a x86 |
| Las lecturas de ROM de esa carga son las mismas: 14 lecturas de 64 KB (0,875 MB), en `151060480..151584767` (8 lecturas) y `154664960..155058175` (6 lecturas). | `CVS2_ROMLOG=1` en x86; el log de la PS3 dice `rom: 14 lecturas, 0.9 MB` |
| En el bloque del parón: ROM 46 ms, guardado 6 ms, 0 corrutinas creadas, `tex_fail 0`. El tiempo se va dentro del código del juego. | log de la PS3 (parches 16–19) |
| El módulo no importa ningún reloj (solo corrutinas, ROM, guardado, `syRtcGetDate` que devuelve 0). El juego solo depende de los frames y de la entrada. | `harness.c`, funciones `w2c_env_*` |
| En x86 el juego llega al frame 39420 en 5,7 s. El pico de memoria crece con los frames y supera los 112 MB iniciales: 40k → 89 MB, 80k → 100 MB, 120k → 110 MB, 200k → 118 MB, 300k → 124 MB. | `/usr/bin/time -v` sobre `cvs2_w2c` (sin RDX) |
| La PS3 reserva 120 MB para la memoria wasm (`sonda de memoria: malloc(120 MB) = ok`). El módulo arranca con 112 MB y admite hasta 256 MB. | log de la PS3; `build/gib/wlink.sh` |
| Mi render, mi caché de texturas y la arena **no** son la causa: x86 con el mismo código dibuja bien. | comparación x86 |

Descartado: ROM lenta (ms), guardado en disco (ms), creación de corrutinas (0), `tex_fail` (0), arena llena
(pico 3 MB de 24–40 MB), capturas (eran mías: la captura fija del frame 3600 causaba el hipo de la intro), reloj
(el módulo no lo usa).

## 3. Hipótesis, de más a menos probable

### H1. La ROM de la PS3 está dañada o incompleta en esa zona
Se subió por FTP con reanudación (`-C -`); un tramo mal escrito daría datos de textura erróneos con el mismo número
de lecturas. Encaja con "faltan texturas" y, si el descompresor del juego falla y reintenta, con el parón.
- **Prueba (sin tocar el código, 2 minutos, PS3 encendida, solo FTP):**
  ```sh
  IP=192.168.1.143   # el actual
  R=ftp://$IP/dev_hdd0/tmp/SNKGD_SL.BIN
  curl -s -r 151060480-151584767 $R | python3 -c 'import sys,zlib;print("%08x"%(zlib.crc32(sys.stdin.buffer.read())&0xffffffff))'   # esperado 56d72d67
  curl -s -r 154664960-155058175 $R | python3 -c 'import sys,zlib;print("%08x"%(zlib.crc32(sys.stdin.buffer.read())&0xffffffff))'   # esperado ed332e89
  ```
  Tamaño esperado del archivo: 159383552 bytes. CRC32 completo esperado: `d8be0e96`.
- **Si no coinciden:** volver a subir la ROM (completa, sin `-C -`) y repetir. Esto sería la causa.
- **Mejora permanente:** que la app calcule el CRC32 de la ROM al arrancar y lo escriba en el log (159 MB, unos
  segundos), y avise si no coincide.

### H2. Un error de wasm2c en la PPU (big-endian) en algún camino poco usado
El descompresor del stage ejecuta mucho código con accesos no alineados, copias solapadas y operaciones de 64 bits.
Mi parche de wasm2c (imagen LE hacia delante más `bswap` en cada acceso) funciona para el resto del juego, pero un
camino raro podría dar un resultado distinto al de x86 y dejar la descompresión a medias (y lenta).
- **Prueba A (sin PS3):** compilar x86 con la misma ruta de `bswap` (`-DCVS2_SWAP`) y comparar los hashes de
  framebuffer del arnés entre la ruta normal y la `bswap`, en los frames 37000–40000. Si difieren, el fallo está en
  el parche.
- **Prueba B (PS3 encendida):** registrar en cada `host_rom_read` el CRC32 de los 64 KB leídos y, al terminar la
  carga, el CRC32 de la región de texturas del juego. Compararlo con x86 con la misma instrumentación. Si las
  entradas coinciden y las salidas no, la ejecución wasm→PPU es la culpable (H2); si las entradas ya difieren, es
  H1 o un fallo de `host_rom_read`.

### H3. La memoria se agota en la PS3 (el heap del juego crece con los bucles del demo)
**Evidencia en x86:** el pico crece de forma sostenida con los frames (ver la tabla) y pasa de los 112 MB iniciales
tras unos 120k frames. Es crecimiento lento (más contenido tocado, o una fuga pequeña en el juego), pero en una
máquina de 256 MB sin swap un `malloc` que falla en la carga del stage dejaría texturas sin cargar, y una búsqueda
de hueco en un heap fragmentado podría explicar el parón. La PS3 reparte la memoria entre los 120 MB de wasm,
el heap de la PPU y los hilos. Si la hipótesis es cierta, debería empeorar con las horas.
Contra: x86 usa solo ~89 MB en el frame 38400, por debajo de los 112 MB, así que ahí aún no haría falta crecer. Por
eso la dejo detrás de H1 y H2.
- **Prueba (PS3 encendida):** añadir al log de cada bloque de 120 frames: memoria de usuario libre
  (`sys_memory_get_user_memory_size`), `mallinfo()` de la PPU, tamaño actual de la memoria wasm y el pico de la
  arena. Si la memoria libre baja de forma monótona, hay fuga en la app o el heap del juego se acerca al límite.
- **Prueba (sin PS3):** en x86, forzar que `memory.grow` falle por encima de unos 120 MB y ver si el stage
  pierde texturas.

### H4. Una dependencia de la entrada o de los datos guardados
La PS3 tiene `eeprom.bin` y `backup.bin` persistidos de sesiones anteriores y lee el mando; x86 usa un guardado
nuevo y ninguna entrada. El demo es determinista (mismo frame de parón en dos corridas), así que el efecto, si
existe, no es aleatorio.
- **Prueba (sin PS3):** correr x86 con una copia de los `eeprom.bin` y `backup.bin` de la PS3 (están en
  `build/ps3logs/` solo si se bajan; ya hay copias en la consola) y ver si cambia la carga del stage.

### H5. Condición de carrera entre corrutinas (hilos) y el hilo principal
Las corrutinas son hilos con semáforos. Los contadores muestran 0 creaciones y 240 cambios por bloque, así que el
patrón es estable. Una carrera en un cambio concreto sería raro y daría fallos no deterministas, que no es lo que
vemos. Probabilidad baja.

## 4. Ideas de limpieza y de ahorro de memoria (teoría, sin tocar la PS3)

- **Medir antes de limpiar.** Sin saber si hay fuga, un reinicio periódico solo escondería el problema. Primero,
  H3: registrar memoria libre cada 120 frames.
- **Reinicio suave si el stage carga sin texturas.** Detectar en `rdx_build` "polígonos 3D dibujados y 0 texturas de
  16 bits" tras la carga, y reiniciar el juego (`_initialize` otra vez) o saltar el demo. Es una muleta; solo tiene
  sentido si H1–H3 resultan no arreglables.
- **Fuga en la app.** Revisar `fopen` sin `fclose`, los buffers de las capturas (usan `malloc` por fila) y los
  hilos de audio. Los contadores de corrutinas ya descartan fugas de hilos.
- **Memoria del juego.** El `.wasm` exporta `malloc`/`free`; se puede añadir una función de estadísticas del heap
  (`mallinfo`) para ver fragmentación y fugas del propio juego, y compararlas con x86.
- **Más holgura.** Bajar la arena de texturas de 40 MB a 24 MB si no hace falta, y no mantener copias de ROM en
  memoria.

## 5. Optimización de rendimiento (para cuando funcione la carga)

- La caché de texturas entre frames (parche 23, sin medir aún): la construcción debería bajar de ~9 ms a ~5 ms.
- Después: solapar `rdx_build` con el siguiente frame del juego en el segundo hilo de la PPU. El juego ya tiene
  listas de dibujo dobles (el upstream lo usa en `CVS2_PIPE`), pero hay que cuidar la paleta y la memoria de
  texturas, que el juego modifica mientras se construye. Alternativa: mover la decodificación a las SPU.
- Audio: se vacía el buffer cuando los fps bajan de 60; mejora sola al llegar a 60.

## 6. Orden de la próxima sesión (≈30 minutos con la PS3)

1. **H1 por FTP** (2 min): CRC de los dos rangos y del tamaño. Si falla, resubir la ROM y volver a probar el demo.
2. Aplicar el parche pendiente (23) y vigilar el log; con eso confirmar que ya no hay hipo en la intro.
3. Añadir al log memoria libre, `mallinfo`, tamaño wasm y los CRC de `host_rom_read` (H2/H3). Sacar un parche, dejar
   correr el demo hasta el siguiente stage roto y comparar con x86.
4. En paralelo, sin la consola: pruebas A y de `memory.grow` en x86.
5. Con la causa: arreglo y verificación con capturas (`shot.txt` y las automáticas tras una parada larga de 30
   frames).

## 7. Herramientas que ya existen

- `shot.txt` en `USRDIR` por FTP: 4 capturas (soft, rt, disp) separadas 10 frames, sin tocar el mando.
- Capturas automáticas: 30 frames seguidos de más de 100 ms de juego disparan 2 capturas 300 frames después.
- Log por bloque de 120 frames: fps, juego, build, flip, audio, ROM, corrutinas, `tex_fail`, guardado.
- x86: `build/gib/cvs2_w2c <rom> <frames>` con `CVS2_RDX=1 CVS2_RDXVIEW=1 CVS2_SHOT=n,m` y `CVS2_ROMLOG=1`.
  Ejecutar en un directorio temporal (crea `eeprom.bin` y `backup.bin`).
- Copias de lo bajado de la PS3 al cerrar la sesión: `build/ps3logs/` (git la ignora).
