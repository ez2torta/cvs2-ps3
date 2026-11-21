#!/bin/sh
# Compuerta 1.8: compila el benchmark de logica para PS3 (PPU) y genera EBOOT.BIN.
set -e
cd "$(dirname "$0")/.." || exit 1
python3 ps3/emit_c.py --files 100
python3 ps3/bench_ps3/mkguest.py
scripts/dk make -C ps3/bench_ps3 -j"${JOBS:-4}" self
ls -lh build/ps3_bench/bench.elf build/ps3_bench/EBOOT.BIN
