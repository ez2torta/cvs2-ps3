#!/bin/sh
# Compila el binario de PC que ejecuta el juego sin dibujar y verifica el decodificador rapido de texturas contra el lento.
# Uso: scripts/build_texchk.sh && CVS2_TEXCHK=1 scripts/dk ./build/cvs2_texchk   (volcado en cvs2_bench/log segun plat_log)
set -e
cd "$(dirname "$0")/.." || exit 1
[ -f build/emit_c/src/fn_001.o ] || { echo "faltan objetos: ejecuta scripts/build_pc.sh" >&2; exit 1; }
scripts/dk sh -c "gcc -O1 -std=gnu99 -fno-strict-aliasing -DCVS2_GS_RSX \
  -Ibuild/emit_c/include -Iinclude \
  -Wno-unused-variable -Wno-unused-label -Wno-unused-function -Wno-unused-but-set-variable -Wno-missing-field-initializers \
  -DCVS2_ROOT='\"/src\"' \
  -o build/cvs2_texchk build/emit_c/src/*.o plat/pc/main.c plat/pc/plat.c plat/pc/gsr_texchk.c plat/dma.c plat/adxf.c plat/pad.c plat/cd.c plat/flnative.c plat/gs_soft.c plat/gs_hle.c plat/snd.c plat/snd_hle.c build/vu1bench/vu1.c ps3/vu1bench/stubs.c -Ips3/vu1bench -Ibuild/vu1bench -lm -lpthread"
