#!/bin/sh
# Capturas PNG de la maqueta del menú (menu-preview.html) con el Chromium de la imagen de Playwright (Docker).
# Uso: docs/mockups/shots.sh   -> docs/mockups/png/<idioma>_<salida>_<pantalla>[_<sel>].jpg (y la galería index.html los usa)
set -e
cd "$(dirname "$0")"
FD=/DATA/AppData/nextcloud/var/www/html/core/fonts       # Noto Sans Bold, la misma fuente que tools/make_font.py
IMG=${PW_IMAGE:-mcr.microsoft.com/playwright:v1.64.1-noble}
rm -f png/*.png png/*.jpg
# idioma salida pantalla [elemento elegido]
cat > png/list.txt <<'EOF'
es 720p home
es 720p training
es 720p picker
es 720p view 1
es 720p pause_tr 1
es 720p pause_ar
es 720p controls
es 720p options
es 720p restart
es 720p keyboard
en 720p home
en 720p training
en 720p pause_tr 1
en 720p options
pt 720p home
pt 720p training
pt 720p pause_tr 1
pt 720p options
es 1080p training
es 480p169 training
es 480p43 home
es 480p43 training
es 480p43 picker
es 480p43 pause_tr 1
es 480p43 options
es 480i training
EOF
docker run --rm -v "$PWD":/m -v "$FD":"$FD":ro "$IMG" sh -c '
C=$(ls -d /ms-playwright/chromium_headless_shell-*/chrome-headless-shell-linux64/chrome-headless-shell | head -1)
while read lang out scr sel; do
  case $out in 1080p) w=1920 h=1080;; 720p) w=1280 h=720;; 480p169) w=854 h=480;; *) w=640 h=480;; esac
  name=${lang}_${out}_${scr}${sel:+_$sel}
  $C --no-sandbox --hide-scrollbars --virtual-time-budget=3000 --window-size=$w,$h --screenshot=/m/png/$name.png \
    "file:///m/menu-preview.html?screen=$scr&lang=$lang&out=$out&shot=1${sel:+&sel=$sel}" >/dev/null 2>&1
  echo $name
done < /m/png/list.txt'
rm -f png/list.txt
# a JPG (calidad 88): una décima parte del tamaño
python3 -c 'import os,sys
from PIL import Image
for f in os.listdir("png"):
    if f.endswith(".png"): Image.open("png/"+f).convert("RGB").save("png/"+f[:-4]+".jpg", quality=88, optimize=True); os.remove("png/"+f)'
