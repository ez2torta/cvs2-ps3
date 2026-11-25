# Plan del rasterizador en SPU (SUPERADO por el plan RSX: ver docs/data/rsx_plan.md)

## Por que SPU y no RSX
- El rasterizador por software de la PPU (`plat/gs_soft.c`) es el cuello de botella en PS3
  (logo: 253 ms -> ~40 ms tras las rutas rapidas; escenas con 3D/menu siguen en ~1 s/frame).
- SPU se puede validar aqui: RPCS3 emula SPU, el juego ya vuelca PNG en el USRDIR y se compara
  contra el rasterizador de PC. RSX solo se podria probar en la consola, sin ver la pantalla.
- SDK disponible: `spu-gcc`, `libsputhread`, `sysSpuThreadGroup*`, `bin2s` (embeber el ELF SPU).
  `cgcomp` (shaders RSX) tambien existe: RSX queda para el escalado/presentacion final.

## Arquitectura
PPU (front-end, sin cambios): GIF/VIF/VU1 -> `vertex_kick` -> `emit_prim`.
En vez de rasterizar, `emit_prim` anade un registro a un lote:
  - vertices (2 o 3 `vtx_t`), tipo de primitiva,
  - indice de estado: `drawctx_t` (+ TEXA, tabla CLUT) deduplicado, solo se crea uno nuevo si cambia.
El lote se envia a las SPU y la PPU sigue con la logica. `spu_sync()` espera antes de tocar VRAM
desde la PPU: subidas de textura (TRXDIR), copia local, carga de CLUT, `gsw_get_frame`, instantanea.

SPU (6 hilos): el reparto es por pagina de framebuffer (64x32 px en CT32, 8 KB) igual que la
memoria local de la GS:
  - cada SPU toma paginas de pantalla (contador atomico), trae pagina de color y de Z por DMA,
  - recorre el lote en orden, descarta primitivas fuera de la pagina por bounding box y rasteriza,
  - cache de texturas por pagina (8 KB: CT32 64x32, PSMT8 128x64, PSMT4 128x128) en la LS,
  - escribe de vuelta color/Z.
Mismas formulas que `fragment()`; las flotantes de SPU no son IEEE (truncan), asi que se compara
con tolerancia (porcentaje de pixeles distintos) y los sprites/limpiezas deben salir exactos.

## Hitos
1. Infraestructura: ELF SPU embebido, grupo de 6 hilos, trabajo por buzon/DMA; prueba en RPCS3
   (relleno de una pagina de VRAM y comprobacion del resultado).
2. Rellenos lisos (limpiezas de color y Z) en SPU.
3. Sprites texturizados (CT32/PSMT8/PSMT4 con CLUT, bilineal, alpha test, mezcla).
4. Triangulos (interpolacion, perspectiva).
5. Lote asincrono + `spu_sync` en los puntos de acceso a VRAM; comparar PNG contra PC.
6. Optimizar (SIMD de 4 pixeles, doble buffer de DMA) y medir con el perfilador `perf` del log.

## Estado
Solo plan (este documento). Pendiente de medir en la consola el desglose real VU1 / GS tras el
cambio de contadores (`bd59f81`) antes de fijar el presupuesto.
