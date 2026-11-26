#!/bin/sh
# Microbenchmark wasm2c: nucleos (codigo real de nl_math/nl_lz + sinteticos) nativos y por wasm2c.
# Uso: DK_IMAGE=... scripts/build_wasm_bench.sh [x86|ps3]   (x86 compila y ejecuta; ps3 genera el .pkg)
# Necesita: build/wasmtools (wasi-sdk + wabt) y el clon de la decompilacion en build/gib/repo (solo para copiar 2 funciones).
set -e
cd "$(dirname "$0")/.." || exit 1
T=${1:-x86}
B=build/wasm_bench; G=build/gib/repo; SDK=/src/build/wasmtools/sdk; WABT=/src/build/wasmtools/wabt
mkdir -p $B/gen
cp $G/ports/port/nl/nl_math.c $B/gen/nl_math.c
sed -n 56,82p $G/ports/port/nl/nl_lz.c > $B/gen/unpack.inc
scripts/dk sh -ec "
cd /src
$SDK/bin/clang --target=wasm32-unknown-unknown -O2 -ffp-contract=off -fno-builtin -nostdlib -I/src/ps3/wasm_bench/stub -I/src/$B/gen \
  -I/src/$B/gen -c ps3/wasm_bench/kernels.c -o $B/kernels.o -Wno-incompatible-function-pointer-types
$SDK/bin/wasm-ld --no-entry --export-all --no-gc-sections -z stack-size=65536 --global-base=65536 --initial-memory=1048576 --max-memory=1048576 -o $B/kernels.wasm $B/kernels.o
$WABT/bin/wasm2c $B/kernels.wasm -n kernels -o $B/kernels_w2c.c
ls -la $B/kernels.wasm $B/kernels_w2c.c
"
# --- nativo + runtime wasm2c (x86 o PPU), con y sin comprobacion de limites ---
W2=/src/build/wasmtools/wabt/share/wabt/wasm2c
scripts/dk sh -ec "$WABT/bin/wasm2c /src/$B/kernels.wasm -n kernelsn -o /src/$B/kernelsn_w2c.c"
# variante sin comprobacion: MEMCHECK vacios en el C generado (la memoria es la 0 por defecto)
python3 - <<PY
s=open("$B/kernelsn_w2c.c").read()
k="#if WASM_RT_MEMCHECK_GUARD_PAGES\n#define MEMCHECK_DEFAULT32"
a=s.index(k)
s=s[:a]+"#if 1\n"+s[a+len("#if WASM_RT_MEMCHECK_GUARD_PAGES\n"):]
open("$B/kernelsn_w2c.c","w").write(s)
PY
INC="-I/src/ps3/wasm_bench/stub_ps3 -I/src/ps3/wasm_bench/stub -I/src/$B/gen -I/src/$B -I$WABT/include -I$W2"
SRCS="/src/ps3/wasm_bench/main.c /src/ps3/wasm_bench/kernels.c /src/$B/kernels_w2c.c /src/$B/kernelsn_w2c.c $W2/wasm-rt-impl.c $W2/wasm-rt-mem-impl.c"
if [ "$T" = x86 ]; then
  scripts/dk sh -ec "cd /src/$B && gcc -std=gnu99 -O2 -ffp-contract=off -DWASM_RT_USE_MMAP=0 $INC $SRCS -lm -o wb_x86 && ./wb_x86 | grep -v '^\\['"
else
  scripts/dk sh -ec "cd /src/$B && P=/usr/local/ps3dev; export PS3DEV=\$P
    \$P/ppu/bin/ppu-gcc -std=gnu99 -O2 -mcpu=cell -mhard-float -mno-altivec -ffp-contract=off -fno-strict-aliasing -DWABT_BIG_ENDIAN=1 -DWASM_RT_USE_MMAP=0 -include /src/ps3/wasm_bench/stub_ps3/sigjmp_shim.h \
      $INC -I\$P/ppu/include $SRCS -L\$P/ppu/lib -lsysmodule -lsysutil -lrt -lm -o wb_ps3.elf 2>&1 | grep -E 'error|undefined' | head
    ls -la wb_ps3.elf && \$P/bin/sprxlinker wb_ps3.elf && rm -rf pkg && mkdir -p pkg/USRDIR &&
    \$P/bin/make_self_npdrm wb_ps3.elf pkg/USRDIR/EBOOT.BIN UP0001-CVS2WB001_00-0000000000000000 &&
    \$P/bin/fself wb_ps3.elf pkg/USRDIR/RELOAD.SELF &&
    \$P/bin/sfo --title 'CvS2 wasm2c bench' --appid CVS2WB001 -f \$P/bin/sfo.xml pkg/PARAM.SFO && cp \$P/bin/ICON0.PNG pkg/ICON0.PNG &&
    \$P/bin/pkg --contentid UP0001-CVS2WB001_00-0000000000000000 pkg/ cvs2_wasm_bench.pkg && ls -la cvs2_wasm_bench.pkg"
fi
