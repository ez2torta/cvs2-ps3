#!/bin/sh
# Ejecuta el bench PS3 en RPCS3 sin pantalla (para iterar sin la consola real).
# Requisitos (una sola vez, en /DATA/rpcs3):
#   - AppImage de RPCS3 extraido en /DATA/rpcs3/squashfs-root (./rpcs3.AppImage --appimage-extract)
#   - firmware instalado (PS3UPDAT.PUP) y cvs2_bench.pkg instalado (--installpkg)
#   - imagen:  docker build -t rpcs3-run tools/rpcs3
# Claves aprendidas:
#   * usar --headless (fuerza renderer Null); con el renderer Vulkan por software
#     la RAM sube a >3 GB aunque el programa sea trivial.
#   * arrancar RELOAD.SELF (fake-self); EBOOT.BIN es NPDRM y RPCS3 no lo abre.
#   * la ruta va ANTES de --headless.
#   * limitar memoria del contenedor: la maquina tiene 7 GB compartidos.
# Con el bench real consume ~600 MB y llega a 4000+ frames en ~1 min.
set -e
U=/DATA/rpcs3/cfg/rpcs3/dev_hdd0/game/CVS2BEN01/USRDIR
cp "$(dirname "$0")/../${RPCS3_PKGDIR:-build/ps3_bench}/pkg/USRDIR/RELOAD.SELF" "$U/RELOAD.SELF"
rm -f "$U/cvs2_bench.txt"
docker rm -f rprun >/dev/null 2>&1 || true
docker run -d --name rprun --memory 3g --memory-swap 3g --cpus 4 --oom-score-adj 1000 \
  -v /DATA/rpcs3:/rp \
  -v /media/sda1/Games/CvS2/extracted:/media/sda1/Games/CvS2/extracted:ro \
  -v "/media/sda1/Games/CvS2/Capcom vs. SNK 2 - Mark of the Millennium 2001 (USA)":"/media/sda1/Games/CvS2/Capcom vs. SNK 2 - Mark of the Millennium 2001 (USA)":ro \
  -e XDG_CONFIG_HOME=/rp/cfg -e XDG_CACHE_HOME=/rp/cfg/cache -e HOME=/rp/home -e QT_QPA_PLATFORM=offscreen \
  rpcs3-run sh -c 'cd /rp/squashfs-root; ./AppRun /rp/cfg/rpcs3/dev_hdd0/game/CVS2BEN01/USRDIR/RELOAD.SELF --headless > /rp/run.out 2>&1'
echo "log: $U/cvs2_bench.txt"
