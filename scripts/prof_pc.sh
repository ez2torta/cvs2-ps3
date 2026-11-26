#!/bin/sh
# Perfil (gprof) del camino completo sin GPU, en PC: scripts/prof_pc.sh [frame_final]  -> build/prof/flat.txt
set -e
cd "$(dirname "$0")/.." || exit 1
N=${1:-4500}
mkdir -p build/prof
scripts/dk sh -c "gcc -O2 -pg -std=gnu99 -fno-strict-aliasing -DCVS2_GS_RSX \
  -Ibuild/emit_c/include -Iinclude -Wno-unused-variable -Wno-unused-label -Wno-unused-function -Wno-unused-but-set-variable -Wno-missing-field-initializers \
  -DCVS2_ROOT='\"/src\"' -o build/prof/cvs2_prof build/emit_c/src/*.o plat/pc/main.c plat/pc/plat.c plat/pc/gsr_null.c plat/dma.c plat/adxf.c plat/pad.c plat/cd.c plat/flnative.c plat/gs_soft.c plat/gs_hle.c plat/snd.c plat/snd_hle.c build/vu1bench/vu1.c ps3/vu1bench/stubs.c -Ips3/vu1bench -Ibuild/vu1bench -lm -lpthread"
scripts/dk sh -c "cd build/prof && CVS2_STOP_FRAME=$N CVS2_SHOT_EVERY=0 CVS2_ROOT_DIR=/src ./cvs2_prof > run.log 2>&1; gprof -b -p ./cvs2_prof gmon.out > flat.txt 2>/dev/null; head -30 flat.txt"
