#!/bin/sh
# Tarea 1.0: reproduce el build de PSP de upstream en Docker y guarda la línea base.
# Trabaja sobre una COPIA de upstream en build/psp_work para no tocar upstream/.
set -e
cd "$(dirname "$0")/.."
[ -f upstream/fs/SLUS_202.46 ] || { echo "falta upstream/fs/SLUS_202.46 (scripts/setup.sh)"; exit 1; }
W=build/psp_work
mkdir -p "$W" baseline
cp -a upstream/. "$W"/
# los .gcda de PGO se buscan bajo la ruta absoluta del build dentro del contenedor (/src/build)
for f in "$W"/tools/pgo/\#home\#oldman\#cvs2\#build\#*.gcda; do cp "$f" "$W/tools/pgo/#src#build#${f##*#}"; done
docker run --rm -v "$(pwd)/$W":/src -w /src ghcr.io/pspdev/pspdev:latest sh -c \
  'apk add --no-cache python3 >/dev/null; PGO=use VARIANT=VFPU EXTRA_CFLAGS=-DVU_VFPU sh ./build.sh >/dev/null'
cp "$W"/build/game.S "$W"/build/gamedata.S "$W"/build/recomp_report.txt baseline/
( cd baseline && sha256sum game.S gamedata.S recomp_report.txt > SHA256SUMS )
head -1 baseline/recomp_report.txt
echo "línea base guardada en baseline/ (SHA256SUMS)"
