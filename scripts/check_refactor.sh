#!/bin/sh
# Tarea 1.3: comprueba que el frontend/backend extraidos producen EXACTAMENTE
# el game.S, gamedata.S y recomp_report.txt de baseline/ (r16).
#
# Usa el ELF ya parcheado por build_psp_baseline.sh (build/psp_work/build/SLUS_pp.elf),
# no vuelve a ejecutar el build de PSP. La salida se genera en un directorio
# llamado "build" para que las rutas de .incbin coincidan byte a byte.
set -e
cd "$(dirname "$0")/.." || exit 1

ELF=build/psp_work/build/SLUS_pp.elf
[ -f "$ELF" ] || { echo "falta $ELF: ejecuta antes scripts/build_psp_baseline.sh" >&2; exit 1; }
[ -f baseline/SHA256SUMS ] || { echo "falta baseline/: ejecuta antes scripts/build_psp_baseline.sh" >&2; exit 1; }
( cd baseline && sha256sum -c SHA256SUMS >/dev/null ) || { echo "baseline corrupta" >&2; exit 1; }

W=build/refactor
rm -rf "$W"
mkdir -p "$W/build"
cp "$ELF" "$W/SLUS_pp.elf"
cp upstream/src/hle_list.txt "$W/hle_list.txt"

echo "recompilando con ps3/frontend/recomp.py ..."
scripts/dk sh -c 'cd build/refactor && GAMEORDER=../../upstream/tools/pgo/gameorder.txt \
  python3 ../../ps3/frontend/recomp.py SLUS_pp.elf build hle_list.txt'

fail=0
for f in game.S gamedata.S recomp_report.txt; do
  if cmp -s "baseline/$f" "$W/build/$f"; then
    echo "ok    $f identico"
  else
    echo "FALLA $f distinto (diff en build/refactor/$f.diff)"
    diff -u "baseline/$f" "$W/build/$f" > "$W/$f.diff" || true
    fail=1
  fi
done
exit $fail
