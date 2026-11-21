#!/bin/sh
# Tarea 1.6: emite todo el programa a C y lo compila/enlaza en x86.
# Uso: scripts/build_emit_c.sh [n_archivos] [jobs]
set -e
cd "$(dirname "$0")/.." || exit 1
FILES=${1:-100}
JOBS=${2:-4}
python3 ps3/emit_c.py --files "$FILES"
scripts/dk make -C build/emit_c -j"$JOBS" game
ls -lh build/emit_c/game
echo "informe: build/emit_c/report.txt"
