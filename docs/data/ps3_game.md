# Version jugable para PS3 (`cvs2_ps3.pkg`)

Generar (una vez `build_ps3_bench.sh` ha dejado los objetos del guest):

    sh scripts/build_ps3_bench.sh      # regenera emit_c + objetos (solo si cambia el guest)
    sh scripts/build_ps3_game.sh       # -> build/ps3_game/cvs2_ps3.pkg

Mismo `TITLE_ID` que el bench (`CVS2BEN01`): instalar el pkg **sustituye** al bench y
reutiliza los datos ya copiados a `/dev_hdd0/game/CVS2BEN01/USRDIR/PS2/...`.

## Que hace

- GS por software (`plat/gs_soft.c`, con `-DCVS2_GS_ON`) sobre la PPU.
- `plat/ps3/rsx_front.c`: video RSX/gcm, 720p si la TV lo admite, doble buffer con flip
  en vsync; la imagen 640x448 se escala (vecino mas proximo) a la altura completa,
  centrada y con barras negras. Mando con libio (`ioPadGetData`), puertos 0 y 1.
- Sin limite de frames; se sale con el boton PS (`SYSUTIL_EXIT_GAME`).
- Watchdog de bloqueo a 180 s (en el bench son 20 s).
- Log en `/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt`; cada 120 flips escribe
  `rsx: N presentados, X fps medios` (sirve para saber la velocidad real).

## Mando

| PS3            | Funcion PS2 |
|----------------|-------------|
| D-pad          | cruceta     |
| Cruz / Circulo / Cuadrado / Triangulo | X / O / cuadrado / triangulo |
| L1 R1 L2 R2    | L1 R1 L2 R2 |
| Start / Select | Start / Select |

Segundo mando = jugador 2 (Start de P2 en la pantalla de titulo -> "new challenger").

## Estado conocido

- Rendimiento sin medir en PS3 real: es todo software en la PPU (logica + VU1 recompilado +
  rasterizador). El fps medio sale en el log.
- Sin audio.
- Sin tarjeta de memoria (no se guarda).
