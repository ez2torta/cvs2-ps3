#!/bin/sh
# Comprueba el entorno y enlaza upstream. Uso: scripts/setup.sh [ruta-a-cvs2src]
cd "$(dirname "$0")/.." || exit 1
ok=1
chk() { if eval "$2" >/dev/null 2>&1; then echo "ok    $1"; else echo "FALTA $1"; ok=0; fi; }

if [ -n "$1" ]; then
  [ -d "$1/src" ] || { echo "error: $1 no parece cvs2src (falta src/)" >&2; exit 1; }
  ln -sfn "$(cd "$1" && pwd)" upstream
fi

chk "docker"                                   "docker --version"
chk "imagen pspdev (build de PSP)"             "docker image inspect ghcr.io/pspdev/pspdev:latest"
chk "imagen ps3dev-latest (build de PS3)"      "docker image inspect ps3dev-latest"
chk "python3 (host, solo para tools/phase0)"  "python3 -c 'import sys; assert sys.version_info >= (3,10)'"
chk "gcc x86 dentro de ps3dev-latest (pruebas en PC)" "scripts/dk gcc --version"
chk "upstream/ enlazado"                       "test -d upstream/src"
chk "upstream/tools/recomp.py"                 "test -f upstream/tools/recomp.py"
chk "upstream/fs/SLUS_202.46"                  "test -f upstream/fs/SLUS_202.46"
if [ -f upstream/fs/SLUS_202.46 ]; then
  m=$(md5sum upstream/fs/SLUS_202.46 | cut -d' ' -f1)
  if [ "$m" = c3d7795d6609aa66d6c39deb45e6cfdd ]; then echo "ok    SLUS_202.46 md5"; else echo "FALTA SLUS_202.46 con md5 correcto (tengo $m)"; ok=0; fi
fi
chk "upstream/fs/PS2/AFS00.AFS"                "test -f upstream/fs/PS2/AFS00.AFS"
[ $ok = 1 ] && echo "entorno listo" || { echo "entorno incompleto: ver docs/ROADMAP.md (prerrequisitos)"; exit 1; }
