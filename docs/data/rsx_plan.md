# Plan: GS sobre RSX y sonido

Estado (2026-11-25): el backend RSX (`plat/ps3/gs_rsx.c`, hooks en `plat/gs_soft.c`, shaders NV40 a mano en
`plat/ps3/shaders/`) compila y enlaza pero **no se ha visto funcionar**: en la primera prueba en la PS3 fallo
la reserva de memoria (`gsr: sin memoria (texturas/z)`), asi que el juego corrio entero con el rasterizador por
software. Eso explica que "vuelva a ser lentisimo" en pantallas pesadas (p. ej. Groove Point ranking): no es
un cambio de renderer tras ADX; el RSX nunca llego a activarse. `cvs2_sw.txt` en el USRDIR fuerza el modo software.

Banco de pruebas: la PS3 real. RPCS3 con Vulkan (llvmpipe) no cabe en los ~3,9 GB libres del servidor
(OOM a 3,5 y 4,2 GB), asi que `scripts/rpcs3_gfx.sh` sirve solo si se libera memoria. `ps3/rsxtest` valido
en hardware: clear, shaders, vertices en RSX, textura A8R8G8B8 lineal, flip.

Lecciones: `cgcomp -a` solo ensambla vertex programs con `!!VP2.0` y atributos con nombre (`vertex.position`,
`vertex.color`, `vertex.texcoord[n]`); con otra sintaxis genera un .vpo vacio sin avisar.

## Fase 1 - Que el RSX arranque (siguiente)
1. Diagnosticar la reserva fallida (el log ya distingue anillo de texturas / z / z de pantalla / scratch).
   Hipotesis: memoria local RSX disponible para `rsxMemalign` menor de lo esperado, o `memalign` de 4 MB en
   memoria principal. Reducir anillo de texturas (se prueban 64/32/16/8 MB) y buffers 1024x512.
2. Ver `gsr:` en `cvs2_bench.txt`: prims, lotes, texturas nuevas/reutilizadas, ms de decodificacion, drops.
3. Comparar capturas con la salida de PC (mismo frame) para menus, logos, seleccion de grupo, combate.

## Fase 2 - Correccion visual
- Lineas y puntos (quad fino), perspectiva (q != 1: pasar s,t,q y dividir en el fp), highlight (TFX 2/3).
- Framebuffer de 16 bits (CT16/CT16S) y 24 bits; fba; pabe.
- Render-to-texture / framebuffer como textura (efectos de fundido): la superficie RSX ya es una textura lineal,
  falta enlazar `tbp == fbp` en `tex_lookup`.
- Lectura de vuelta de la superficie para copias locales (TRXDIR=2) y CLUT desde framebuffer.
- Wrap REPEAT en texturas lineales (puede requerir texturas swizzled o replicar coordenadas).
- Sprites de personajes: tiles que el juego sube a VRAM cada frame -> medir coste de decodificacion; si pesa,
  decodificar en SPU (`docs/data/spu_raster.md` describe el uso de SPU) o por rectangulo usado (bbox de UV).

## Fase 3 - Rendimiento
- Lotes: ordenar/fusionar estados, evitar recargar programas/texturas iguales.
- Texturas: cache persistente con LRU en vez de anillo; decodificar solo el rectangulo de UV usado.
- Con la GS en GPU, lo que queda es la CPU: recompilado del EE (`logic`), VU1 (`vu1`) y `present`.
  Siguientes candidatos: VU1 en SPU, kicks GIF por lotes.

## Fase 4 - Sonido
Estado (2026-11-25): **implementado y verificado en PC; pendiente de probar en la PS3.**
Upstream (`upstream/src/snd.c`, `adx.c`, `tsnd.c`) ya habia hecho el reversing: no se emula el IOP/SPU2, se hace HLE
a nivel de libreria. Se portaron a plataforma portable:
- `plat/snd.c`: mezclador a 48 kHz (bloques de 1024), stream ADX (decodificador ADPCM de 4 bits, bucles), 48 voces
  VAG con pitch/volumen/release. Tres hilos: mezclador (reloj de audio), stream y el juego (solo encola, con
  barreras `lwsync` en PPU). Salida: `cellAudio` en PS3 (cola de eventos, 8 bloques de 256 muestras float);
  en PC, WAV si `CVS2_WAV=ruta`.
- `plat/snd_hle.c`: `ADXT_Init/Create/GetStat/StartAfs/Stop/Pause/SetOutVol/SetOutputMono` y el driver de Tamsoft
  (`SdrSendReq`: cola de ordenes en RAM del guest 0x556390; `tmsndPackLoad`: paquetes IECS con VAGs por puerto).
  Accesos a RAM del guest con `rd32/wr32` (la PPU es big-endian).
- `plat/adxf.c`: `adxf_stream_file` abre un handle propio sobre la particion AFS para el stream.
- `nosound.txt` en el directorio de trabajo desactiva el audio.

Verificacion en PC (100 s de juego): paquetes de sonido cargados (94/128 y 29/32 peticiones resueltas), musica ADX
arrancada por `ADXT_StartAfs` (AFS0 ficheros 25, 29, 13, 15...), efectos disparados con panoramica y volumen, y el
WAV de salida coincide con la decodificacion de `ffmpeg` del mismo ADX: error relativo 1,1 % en ambos canales
(redondeo), ganancia constante. Picos: 6 muestras recortadas de 9,5 millones.

Pendiente: probar en la PS3 (`snd:` en `cvs2_bench.txt` cada 120 frames: ms de audio, vacios, key-on, cola llena);
verificar bucles ADX y cortes de pista; ajustar prioridades de hilos si hay vacios; formas de onda de los efectos
no se han contrastado con una referencia (solo se oyen/registran).

## Orden propuesto
RSX arranca (F1) -> correccion visual (F2) -> rendimiento (F3). El sonido (F4) ya esta implementado y solo
falta validarlo en la consola; no se bloquea con el video.

## Resultados en la PS3 real (2026-11-25)

- **RSX activo** (primera vez): fallaba por memoria principal (buffer temporal de 4 MB + cola de comandos de 32 MB). Con `HOST_SIZE` 16 MB y buffer temporal de 2 MB (con reintento a menos) arranca. Menus ~59 fps (software: ~17). Se llega a gameplay de Arcade; hay glitches graficos.
- **Rendimiento en combate**: ~11 fps (`vu1` ~42 ms, `gs` ~22 ms, logica ~20 ms por frame). Pendiente: VU1 en PPU y decodificacion de texturas en CPU (cache de CLUT por contenido ya aplicado).
- **Audio**: efectos (VAG) suenan; el contador de `cellAudio` `readIndex` es de 64 bits (leerlo como 32 bloqueaba el mezclador). ADX: carrera entre `ADXT_Stop` y `ADXT_StartAfs` cerraba el archivo recien abierto (`fd=0`, EBADF); corregido copiando la peticion de forma coherente.
- **Mando**: `ioPadGetData` devuelve `len == 0` si no hay datos nuevos desde la ultima lectura; el juego lee varias veces por frame, asi que las direcciones duraban una sola lectura. Ahora se conserva el ultimo estado por puerto.
- **Cuelgues** (pantalla blanca + congelado en training/Ratio Match con la version anterior): `calls` fijo indicaba hilo principal bloqueado; se anadio deteccion de flip colgado (3 s) en `rsx_front.c` (`rsx: FLIP COLGADO`). En la ultima prueba no aparecio.
- **Diagnostico**: `CVS2_AUDIT=1` (PC) lista cada combinacion nueva de estado de dibujo marcando `(~)` aproximado y `(!)` no soportado; en la ruta hasta combate no hubo `(!)`.
- **Subir pkg por FTP**: los envios grandes se atascan; `build/snd/upload2.sh` sube por trozos de 1 MB con `--append` y se verifica descargando y comparando md5.
