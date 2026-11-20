#!/bin/sh
# Fase 0: superficie de API de PSP usada por el runtime de upstream.
# Uso: tools/phase0/sce_surface.sh <ruta-upstream>   (escribe en stdout)
set -e
U="$1"; [ -d "$U/src" ] || { echo "uso: $0 <ruta-upstream>" >&2; exit 1; }
cd "$U"
echo "# Llamadas sce* por archivo de src/ (generado)"
echo
echo "| archivo | llamadas sce* | funciones distintas |"
echo "|---|---|---|"
for f in src/*.c; do
  n=$(grep -c -E '\bsce[A-Z]' "$f" || true)
  d=$(grep -o -E '\bsce[A-Za-z0-9]+' "$f" | sort -u | wc -l)
  [ "$n" -gt 0 ] && echo "$n|$f|$d"
done | sort -t'|' -k1 -n -r | awk -F'|' '{printf "| %s | %s | %s |\n",$2,$1,$3}'
echo
echo "## Familias (prefijo) y funciones distintas"
echo
grep -o -h -E '\bsce[A-Za-z0-9]+' src/*.c | sort -u > /tmp/.sce_all.$$
total=$(wc -l < /tmp/.sce_all.$$)
echo "Total de funciones sce* distintas: $total"
echo
sed -E 's/^(sce[A-Z][a-z]+).*/\1/' /tmp/.sce_all.$$ | sort | uniq -c | sort -rn | awk '{printf "- %s: %s\n",$2,$1}'
echo
echo "## Lista completa"
echo
echo '```'
cat /tmp/.sce_all.$$
echo '```'
rm -f /tmp/.sce_all.$$
