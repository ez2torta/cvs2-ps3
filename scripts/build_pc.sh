#!/bin/sh
# Tarea 1.7: emite el programa completo, lo enlaza con la plataforma x86 y
# lo ejecuta con un limite de tiempo para ver hasta donde llega el arranque.
set -e
cd "$(dirname "$0")/.." || exit 1
FILES=${FILES:-100}
TIMEOUT=${TIMEOUT:-20}
python3 ps3/emit_c.py --files "$FILES"
# CVS2_DIAG_TRANS=1: parche de diagnostico para saltar la transicion rota
if [ "$CVS2_DIAG_TRANS" = "1" ]; then sh scripts/diag_trans.sh; fi
scripts/dk make -C build/emit_c -j4 >/dev/null
scripts/dk sh -c "gcc -O1 -std=gnu99 -fno-strict-aliasing \
  -Ibuild/emit_c/include -Iinclude \
  -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
  -Wno-unused-but-set-variable -Wno-missing-field-initializers \
  -DCVS2_ROOT='\"/src\"' \
  -o build/cvs2_pc build/emit_c/src/*.o plat/pc/main.c plat/pc/plat.c plat/dma.c plat/adxf.c plat/pad.c plat/cd.c plat/flnative.c plat/gs_soft.c plat/gs_hle.c plat/snd.c plat/snd_hle.c build/vu1bench/vu1.c ps3/vu1bench/stubs.c -Ips3/vu1bench -Ibuild/vu1bench -lm -lpthread"
echo "binario: build/cvs2_pc"
echo "ejecutando con timeout ${TIMEOUT}s ..."
scripts/dk timeout "$TIMEOUT" ./build/cvs2_pc
