#!/bin/sh
# Reenlaza la plataforma x86 sin regenerar ni recompilar el codigo del guest.
# Requiere haber ejecutado antes scripts/build_pc.sh.
set -e
cd "$(dirname "$0")/.." || exit 1
[ -f build/emit_c/src/fn_001.o ] || { echo "faltan objetos: ejecuta scripts/build_pc.sh" >&2; exit 1; }
TIMEOUT=${TIMEOUT:-15}
scripts/dk sh -c "gcc -O1 -std=gnu99 -fno-strict-aliasing \
  -Ibuild/emit_c/include -Iinclude \
  -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
  -Wno-unused-but-set-variable -Wno-missing-field-initializers \
  -DCVS2_ROOT='\"/src\"' \
  -o build/cvs2_pc build/emit_c/src/*.o plat/pc/main.c plat/pc/plat.c plat/dma.c plat/adxf.c plat/pad.c plat/cd.c plat/flnative.c plat/gs_soft.c plat/gs_hle.c plat/snd.c plat/snd_hle.c build/vu1bench/vu1.c ps3/vu1bench/stubs.c -Ips3/vu1bench -Ibuild/vu1bench -lm $EXTRA_LD"
scripts/dk sh -c "CVS2_ALARM=1 timeout $TIMEOUT ./build/cvs2_pc"
