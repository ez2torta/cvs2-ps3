#!/bin/sh
# Corre el piloto completo del laboratorio (Kyo K-groove contra Cammy C-groove) y deja resultados en docs/lab/.
# Necesita build/gib/cvs2_w2c (scripts/build_wasm_game.sh) y arcade/SNKGD_SL.BIN.  Dura unos 4 minutos.
set -e
cd "$(dirname "$0")/.."
python3 tools/lab/gen_offsets.py build/gib/repo/include/pl_work.h build/gib/repo/include/system.h ps3/wasm_port/lab_offsets.h
python3 tools/lab/configs/make_kyo_cammy.py tools/lab/configs
for c in kyo_cammy cammy_kyo cancel_check parry_check; do
  extra=""; [ "$c" = cancel_check ] && extra="--keep-traces"
  python3 tools/lab/lab.py run tools/lab/configs/$c.json --out build/lab/$c $extra
done
python3 tools/lab/summary.py build/lab/kyo_cammy --reach2 build/lab/cammy_kyo --cancel build/lab/cancel_check
for c in kyo_cammy cammy_kyo cancel_check parry_check; do
  mkdir -p docs/lab/$c
  cp build/lab/$c/results.csv build/lab/$c/config.json docs/lab/$c/
done
cp build/lab/kyo_cammy/summary.csv build/lab/kyo_cammy/summary.md docs/lab/kyo_cammy/
echo "listo: docs/lab/kyo_cammy/summary.md"
