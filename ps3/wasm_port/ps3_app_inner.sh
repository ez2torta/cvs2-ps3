#!/bin/sh
# runs inside the ps3dev container
set -e
P=/usr/local/ps3dev; export PS3DEV=$P
W2=/src/build/wasmtools/wabt/share/wabt/wasm2c; WABT=/src/build/wasmtools/wabt
cd /src/build/gib && rm -rf w2cr && mkdir w2cr
$WABT/bin/wasm2c cvs2.wasm -n cvs2 --num-outputs=24 -o w2cr/cvs2.c
python3 /src/ps3/wasm_port/patch_w2c.py w2cr/cvs2-impl.h
# the memory runtime, copied and patched for the fixed memory (docs/PLAN-OPTIM-PPU.md, step 2); CVS2_FIXEDMEM= (empty) builds it as before
cp $W2/wasm-rt-mem-impl.c $W2/wasm-rt-mem-impl-helper.inc w2cr/
python3 /src/ps3/wasm_port/patch_w2c.py --mem w2cr/wasm-rt-mem-impl.c w2cr/wasm-rt-mem-impl-helper.inc
FIXMEM=${CVS2_FIXEDMEM-134217728}; MEMDEF=${FIXMEM:+-DCVS2_FIXEDMEM=$FIXMEM}
python3 /src/ps3/wasm_port/gen_stubs.py w2cr/cvs2.h /src/ps3/wasm_port/mine.txt > w2cr/stubs.c
cd w2cr
for v in rx_vp rx_vp_tl; do $P/bin/cgcomp -a -v /src/ps3/wasm_port/shaders/$v.asm $v.vpo; python3 /src/ps3/rsxtest/bin2h.py $v.vpo ${v}_vpo > $v.h; done
for v in rx_fp_flat rx_fp_dec rx_fp_mod rx_fp_moda rx_fp_deca rx_fp_dbga rx_fp_dbgb rx_fp_dbgc rx_fp_dbgd rx_fp_dbge; do $P/bin/cgcomp -a -f /src/ps3/wasm_port/shaders/$v.asm $v.fpo; python3 /src/ps3/rsxtest/bin2h.py $v.fpo ${v}_fpo > $v.h; done
cat > cc.sh <<EOS
#!/bin/sh
exec $P/ppu/bin/ppu-gcc -std=gnu99 -O2 -mcpu=cell -mhard-float -mno-altivec -ffp-contract=off -fno-strict-aliasing -DWABT_BIG_ENDIAN=1 -DWASM_RT_USE_MMAP=0 -DWASM_RT_TRAP_HANDLER=cvs2_trap -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -DWASM_RT_MEMCHECK_BOUNDS_CHECK=1 $MEMDEF -DWASM_RT_GROW_FAILED_HANDLER=cvs2_grow_failed -DCVS2_APP -DRDX_NATIVE16 -I/src/ps3/wasm_port -I. -include /src/ps3/wasm_bench/stub_ps3/sigjmp_shim.h -I/src/ps3/wasm_bench/stub_ps3 -I. -I$WABT/include -I$W2 -I$P/ppu/include -c "\$1" -o "\$(basename \$1).o"
EOS
chmod +x cc.sh
ls cvs2_*.c | grep -v impl > list.txt; echo stubs.c >> list.txt; echo /src/ps3/wasm_port/harness.c >> list.txt; echo /src/ps3/wasm_port/rd_rsx.c >> list.txt; echo /src/ps3/wasm_port/input.c >> list.txt; echo /src/ps3/wasm_port/menu.c >> list.txt; echo /src/ps3/wasm_port/ui.c >> list.txt; echo /src/ps3/wasm_port/cfg.c >> list.txt; echo /src/ps3/wasm_port/frame.c >> list.txt; echo $W2/wasm-rt-impl.c >> list.txt; echo wasm-rt-mem-impl.c >> list.txt
xargs -P8 -n1 ./cc.sh < list.txt
# rdx.c alone with the vector unit on (step 3 of docs/PLAN-OPTIM-PPU.md); the wasm2c code stays -mno-altivec
sed 's/-mno-altivec/-maltivec/' cc.sh > cc_vmx.sh; chmod +x cc_vmx.sh; ./cc_vmx.sh /src/ps3/wasm_port/rdx.c
$P/ppu/bin/ppu-gcc *.o -L$P/ppu/lib -lrsx -lgcm_sys -lsysutil -lio -laudio -lsysmodule -lrt -lm -o ../cvs2_rsx_ps3.elf
cd .. && ls -la cvs2_rsx_ps3.elf && $P/bin/sprxlinker cvs2_rsx_ps3.elf && rm -rf pkgg && mkdir -p pkgg/USRDIR
$P/bin/make_self_npdrm cvs2_rsx_ps3.elf pkgg/USRDIR/EBOOT.BIN UP0001-CVS2NAT01_00-0000000000000000
$P/bin/fself cvs2_rsx_ps3.elf pkgg/USRDIR/RELOAD.SELF
$P/bin/sfo --title 'CvS2 Naomi Native' --appid CVS2NAT01 -f $P/bin/sfo.xml pkgg/PARAM.SFO
cp /src/ps3/launcher/assets/ICON0.PNG pkgg/ICON0.PNG
$P/bin/pkg --contentid UP0001-CVS2NAT01_00-0000000000000000 pkgg/ cvs2_arcade_rsx.pkg
ls -la cvs2_arcade_rsx.pkg
