#!/bin/sh
# Version jugable para PS3: GS por software + video RSX + mando.
# Reutiliza los objetos generados del bench (ejecuta antes build_ps3_bench.sh una vez).
#   sh scripts/build_ps3_game.sh   ->  build/ps3_game/cvs2_ps3.pkg
set -e
cd "$(dirname "$0")/.." || exit 1
[ -f build/ps3_bench/guest.S ] || { echo "falta build/ps3_bench: ejecuta scripts/build_ps3_bench.sh" >&2; exit 1; }
scripts/dk make -C ps3/bench_ps3 GAME=1 -j"${JOBS:-4}" pkg
ls -lh build/ps3_game/cvs2_ps3.pkg
