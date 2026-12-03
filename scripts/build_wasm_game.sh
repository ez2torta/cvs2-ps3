#!/bin/sh
# cvs2.wasm -> C (wasm2c) -> x86 binary that runs the arcade game headless. Run from the repo root.
B=build/gib; W2=/src/build/wasmtools/wabt/share/wabt/wasm2c; WABT=/src/build/wasmtools/wabt
# the same runtime options as the PS3's (ps3/wasm_port/ps3_app_inner.sh, docs/PLAN-OPTIM-PPU.md): no stack depth counter,
# the fixed memory (CVS2_FIXEDMEM= empty builds it as before)
FIXMEM=${CVS2_FIXEDMEM-134217728}; MEMDEF=${FIXMEM:+-DCVS2_FIXEDMEM=$FIXMEM}
DK_IMAGE=${DK_IMAGE:-mayo2853/ps3dev-latest:latest} scripts/dk sh -ec "
cd /src/$B && rm -rf w2c && mkdir w2c && $WABT/bin/wasm2c cvs2.wasm -n cvs2 --num-outputs=24 -o w2c/cvs2.c
python3 /src/ps3/wasm_port/patch_w2c.py w2c/cvs2-impl.h
cp $W2/wasm-rt-mem-impl.c $W2/wasm-rt-mem-impl-helper.inc w2c/
python3 /src/ps3/wasm_port/patch_w2c.py --mem w2c/wasm-rt-mem-impl.c w2c/wasm-rt-mem-impl-helper.inc
python3 /src/ps3/wasm_port/gen_stubs.py w2c/cvs2.h /src/ps3/wasm_port/mine.txt > w2c/stubs.c
cd w2c && sed -i 's/^static \\(.*w2c_cvs2_\\)/\\1/' cvs2_*.c && for f in cvs2_*.c stubs.c /src/ps3/wasm_port/harness.c /src/ps3/wasm_port/rdx.c /src/ps3/wasm_port/rdx_view.c /src/ps3/wasm_port/ui.c $W2/wasm-rt-impl.c wasm-rt-mem-impl.c; do echo \$f; done | xargs -P8 -I{} sh -c 'gcc -std=gnu99 -O2 -D_GNU_SOURCE -DWASM_RT_USE_MMAP=0 -DWASM_RT_TRAP_HANDLER=cvs2_trap -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -DWASM_RT_MEMCHECK_BOUNDS_CHECK=1 $MEMDEF -DWASM_RT_GROW_FAILED_HANDLER=cvs2_grow_failed -I. -I/src/ps3/wasm_port -I$WABT/include -I$W2 -c {} -o \$(basename {}).o' 
gcc -rdynamic *.o -lm -o ../cvs2_w2c && ls -la ../cvs2_w2c"
