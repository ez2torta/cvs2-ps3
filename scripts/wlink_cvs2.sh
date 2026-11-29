#!/bin/sh
# link the arcade program + host layers + wasm front end into one wasm module (inside the ps3dev container)
SDK=/src/build/wasmtools/sdk; W=/src/build/gib/wbuild; G=$W/gen/arc; R=/src/build/gib/repo
cd $W || exit 1
$SDK/bin/clang --target=wasm32-wasip1 -O2 -std=gnu17 -fwrapv -fno-strict-aliasing -fsigned-char -w -DCVS2_WASM -DCVS2_RAM_BASE=0x00800000 -DCVS2_RAM_SIZE=0x02000000 \
  -I$R/include -I$R/ports/port/include -I$R/ports/port/render -I$R/ports/port/include -I$R/ports/port/snd -c /src/ps3/wasm_port/wasm_host.c -o /tmp/wasm_host.o || exit 1
SB=$(find CMakeFiles/cvs2_span_begin.dir -name '*.obj'); SE=$(find CMakeFiles/cvs2_span_end.dir -name '*.obj')
tr -d '"' < $G/game_objects.rsp > /tmp/go.txt
tr -d '"' < $G/gen_objects.rsp > /tmp/gen.txt
OBJS="$SB $(cat /tmp/go.txt) $(cat /tmp/gen.txt) $SE $(find CMakeFiles/cvs2_port.dir CMakeFiles/cvs2_lib.dir CMakeFiles/cvs2_sys.dir -name '*.obj') /tmp/wasm_host.o"
$SDK/bin/clang --target=wasm32-wasip1 -mexec-model=reactor -o /src/build/gib/cvs2.wasm $OBJS \
  -Wl,--allow-undefined -Wl,--no-gc-sections -Wl,--wrap=lz_unpack16 -Wl,--wrap=rd_gpu_mesh_make -Wl,--wrap=rd_gpu_mesh_free -Wl,--wrap=rd_gpu_mesh_room -Wl,--allow-multiple-definition \
  -Wl,-z,stack-size=1048576 -Wl,--global-base=43515904 -Wl,--initial-memory=${CVS2_MEM:-117440512} -Wl,--max-memory=${CVS2_MEMMAX:-268435456} \
  -Wl,--export=__stack_pointer -Wl,--export=malloc -Wl,--export=free -Wl,--export=memory -Wl,--export-table 2>&1 | head -40
ls -la /src/build/gib/cvs2.wasm
