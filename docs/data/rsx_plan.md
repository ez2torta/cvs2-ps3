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

## Fase 4 - Sonido (hoy el juego no suena)
Estado: `plat/adxf.c` atiende los ficheros ADX (apertura/lectura) pero no hay salida de audio; la PS2 saca el
sonido por SPU2 via IOP (`sceSd*`, SIF RPC), y la musica/voces por streams ADX.
1. Inventario: que `sceSd*`/`sceSif*` llama el juego y con que argumentos (log HLE, como se hizo con GS/pad).
2. Musica ADX: decodificar ADX (ADPCM de 4 bits con filtro de prediccion, bloques de 18 bytes) en un hilo PPU y
   enviarlo a `cellAudio` a 48 kHz estereo (PSL1GHT `audioInit`/`audioPortOpen`, bloques de 256 muestras).
   Es el hito con mas retorno: la musica y las voces de los personajes.
3. Efectos (SPU2): emular voces (VAG/ADPCM en RAM de SPU2 de 2 MB, pitch, volumen, ADSR basico) y mezclar en un
   hilo de audio (o en SPU). Interfaz minima: `sceSdSetParam`, `sceSdSetAddr`, `sceSdSetSwitch`, transferencias
   DMA a la RAM de sonido.
4. Sincronia: reloj de audio como referencia para los streams (evitar deriva con el ritmo del juego), y
   comportamiento ante frames lentos (no cortar el audio).
5. Pruebas: tono de prueba en la PS3 (como `rsxtest`) antes de enganchar el juego; luego registros de
   voces activas en `cvs2_bench.txt`.

## Orden propuesto
RSX arranca (F1) -> musica ADX (F4.1-4.2, independiente del video) -> correccion visual (F2) -> efectos SPU2
(F4.3) -> rendimiento (F3). El sonido y el video no se bloquean entre si.
