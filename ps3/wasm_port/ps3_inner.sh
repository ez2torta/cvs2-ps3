#!/bin/sh
# runs inside the ps3dev container
set -e
P=/usr/local/ps3dev; export PS3DEV=$P
W2=/src/build/wasmtools/wabt/share/wabt/wasm2c; WABT=/src/build/wasmtools/wabt
cd /src/build/gib && rm -rf w2cp && mkdir w2cp
$WABT/bin/wasm2c cvs2.wasm -n cvs2 --num-outputs=24 -o w2cp/cvs2.c
python3 /src/ps3/wasm_port/patch_w2c.py w2cp/cvs2-impl.h
python3 /src/ps3/wasm_port/gen_stubs.py w2cp/cvs2.h /src/ps3/wasm_port/mine.txt > w2cp/stubs.c
cd w2cp
cat > cc.sh <<EOS
#!/bin/sh
exec $P/ppu/bin/ppu-gcc -std=gnu99 -O2 -mcpu=cell -mhard-float -mno-altivec -ffp-contract=off -fno-strict-aliasing -DWABT_BIG_ENDIAN=1 -DWASM_RT_USE_MMAP=0 -DWASM_RT_TRAP_HANDLER=cvs2_trap -DWASM_RT_USE_STACK_DEPTH_COUNT=0 -include /src/ps3/wasm_bench/stub_ps3/sigjmp_shim.h -I/src/ps3/wasm_bench/stub_ps3 -I. -I$WABT/include -I$W2 -I$P/ppu/include -c "\$1" -o "\$(basename \$1).o"
EOS
chmod +x cc.sh
ls cvs2_*.c | grep -v impl > list.txt; echo stubs.c >> list.txt; echo /src/ps3/wasm_port/harness.c >> list.txt; echo $W2/wasm-rt-impl.c >> list.txt; echo $W2/wasm-rt-mem-impl.c >> list.txt
xargs -P8 -n1 ./cc.sh < list.txt
$P/ppu/bin/ppu-gcc *.o -L$P/ppu/lib -lsysmodule -lsysutil -lrt -lm -o ../cvs2_w2c_ps3.elf
cd .. && ls -la cvs2_w2c_ps3.elf && $P/bin/sprxlinker cvs2_w2c_ps3.elf && rm -rf pkgg && mkdir -p pkgg/USRDIR
$P/bin/make_self_npdrm cvs2_w2c_ps3.elf pkgg/USRDIR/EBOOT.BIN UP0001-CVS2NAT01_00-0000000000000000
$P/bin/fself cvs2_w2c_ps3.elf pkgg/USRDIR/RELOAD.SELF
$P/bin/sfo --title 'CvS2 Naomi (headless)' --appid CVS2NAT01 -f $P/bin/sfo.xml pkgg/PARAM.SFO
cp $P/bin/ICON0.PNG pkgg/ICON0.PNG
$P/bin/pkg --contentid UP0001-CVS2NAT01_00-0000000000000000 pkgg/ cvs2_arcade_w2c.pkg
ls -la cvs2_arcade_w2c.pkg
