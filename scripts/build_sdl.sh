#!/bin/sh
# Compila build/cvs2_sdl: el PC con ventana SDL2 (1280x720, teclado).  Requiere haber
# generado antes build/emit_c (scripts/build_pc.sh).  Usa la imagen docker cvs2-sdl
# (tools/sdl/Dockerfile), que se construye la primera vez.
set -e
cd "$(dirname "$0")/.." || exit 1
docker image inspect cvs2-sdl >/dev/null 2>&1 || docker build -t cvs2-sdl tools/sdl
DK_IMAGE=cvs2-sdl scripts/dk sh -c "gcc -O1 -std=gnu99 -fno-strict-aliasing \
  -Ibuild/emit_c/include -Iinclude -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
  -Wno-unused-but-set-variable -Wno-missing-field-initializers -DCVS2_ROOT='\"/src\"' \
  -o build/cvs2_sdl build/emit_c/src/*.o plat/pc/*.c plat/dma.c plat/adxf.c plat/pad.c plat/cd.c \
  plat/flnative.c plat/gs_soft.c plat/gs_hle.c plat/snd.c plat/snd_hle.c build/vu1bench/vu1.c ps3/vu1bench/stubs.c \
  -Ips3/vu1bench -Ibuild/vu1bench \$(sdl2-config --cflags --libs) -lm"
echo "binario: build/cvs2_sdl"
