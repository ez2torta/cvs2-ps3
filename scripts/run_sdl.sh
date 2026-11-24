#!/bin/sh
# Ejecuta build/cvs2_sdl con ventana.  Con DISPLAY (escritorio) la abre en tu pantalla;
# sin DISPLAY usa Xvfb (sirve para pruebas; las capturas salen con CVS2_SHOT_EVERY).
# Teclado: flechas, Z=X, X=O, A=cuadrado, S=triangulo, Enter=Start, Q/W=L1/R1, F=velocidad, Esc=salir.
cd "$(dirname "$0")/.." || exit 1
export CVS2_NOSCRIPT=${CVS2_NOSCRIPT:-1}
if [ -n "$DISPLAY" ] && [ -d /tmp/.X11-unix ]; then
  DK_IMAGE=cvs2-sdl DK_EXTRA="-e DISPLAY=$DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix" exec scripts/dk ./build/cvs2_sdl "$@"
fi
DK_IMAGE=cvs2-sdl exec scripts/dk xvfb-run -a -s "-screen 0 1280x720x24" ./build/cvs2_sdl "$@"
