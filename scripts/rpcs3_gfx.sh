#!/bin/sh
# Ejecuta un RELOAD.SELF en RPCS3 CON renderer Vulkan (llvmpipe) bajo Xvfb y guarda una captura.
#   scripts/rpcs3_gfx.sh <carpeta-con-pkg/USRDIR/RELOAD.SELF> [segundos-antes-de-capturar]
# Ej.: scripts/rpcs3_gfx.sh build/rsxtest 60      -> /DATA/rpcs3/shot.png
# Usa el mismo USRDIR que rpcs3_headless.sh (CVS2BEN01). El renderer se cambia a Vulkan solo durante la
# ejecucion (config.yml se restaura al terminar); el modo --headless siempre usa Null.
set -e
SRC=${1:?carpeta con pkg/USRDIR/RELOAD.SELF}
WAIT=${2:-60}
D="$(cd "$(dirname "$0")/.." && pwd)"
U=/DATA/rpcs3/cfg/rpcs3/dev_hdd0/game/CVS2BEN01/USRDIR
CFG=/DATA/rpcs3/cfg/rpcs3/config.yml
cp "$D/$SRC/pkg/USRDIR/RELOAD.SELF" "$U/RELOAD.SELF"
rm -f "$U/rsxtest.txt" /DATA/rpcs3/shot.png
cp "$CFG" "$CFG.bak"
sed -i '0,/^  Renderer: Null/s//  Renderer: Vulkan/; s/^  Shader Mode: .*/  Shader Mode: Async Recompiler/; s/^  Resolution: 1280x720/  Resolution: ${RPCS3_RES:-1280x720}/' "$CFG"
docker rm -f rprun rpgfx >/dev/null 2>&1 || true
cat > /DATA/rpcs3/gfxrun.sh <<EOS
#!/bin/sh
cd /rp/squashfs-root
./AppRun --no-gui /rp/cfg/rpcs3/dev_hdd0/game/CVS2BEN01/USRDIR/RELOAD.SELF > /rp/gfx.out 2>&1 &
n=0
while [ \$n -lt $WAIT ] && ! grep -q "${MARK:-frame 60}" /rp/cfg/rpcs3/dev_hdd0/game/CVS2BEN01/USRDIR/rsxtest.txt 2>/dev/null; do sleep 2; n=\$((n+2)); done
sleep 6
import -window root /rp/shot.png
sleep 1
EOS
docker run -d --name rpgfx --memory 4200m --memory-swap 4200m --cpus 4 --oom-score-adj 1000 \
  -v /DATA/rpcs3:/rp \
  -v /media/sda1/Games/CvS2/extracted:/media/sda1/Games/CvS2/extracted:ro \
  -e XDG_CONFIG_HOME=/rp/cfg -e XDG_CACHE_HOME=/rp/cfg/cache -e HOME=/rp/home \
  rpcs3-run sh -c 'xvfb-run -a -s "-screen 0 1280x720x24" sh /rp/gfxrun.sh' >/dev/null
echo "esperando hasta $WAIT s; captura en /DATA/rpcs3/shot.png"
