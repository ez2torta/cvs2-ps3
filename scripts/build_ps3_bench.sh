#!/bin/sh
# Compuerta 1.8: compila el benchmark de logica para PS3 (PPU) y genera EBOOT.BIN.
set -e
cd "$(dirname "$0")/.." || exit 1
python3 ps3/emit_c.py --files 100
# banco VU1: copia vu1.c y usa el microcodigo real del juego (dato del usuario)
mkdir -p build/vu1bench
cp upstream/src/vu1.c build/vu1bench/vu1.c
cp ps3/vu1bench/rt.h ps3/vu1bench/stubs.c build/vu1bench/
python3 scripts/gen_vu1_code.py   # vu1code.inc + vu1prog.inc (nativo)
# CVS2_DIAG_TRANS=1: parche de diagnostico para saltar la transicion rota
if [ "$CVS2_DIAG_TRANS" = "1" ]; then sh scripts/diag_trans.sh; fi
python3 ps3/bench_ps3/mkguest.py
scripts/dk make -C ps3/bench_ps3 -j"${JOBS:-4}" self
ls -lh build/ps3_bench/bench.elf build/ps3_bench/EBOOT.BIN
