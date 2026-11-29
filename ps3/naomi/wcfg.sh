#!/bin/sh
# usage: wcfg.sh <ninja args...>   (inside ps3dev container: configure + ninja for the wasm32 build)
export PATH=/src/build/wasmtools/cmake/bin:/src/build/wasmtools/ninja:$PATH
cd /src/build/gib/repo/ports || exit 1
cmake -S . -B /src/build/gib/wbuild -G Ninja -DCMAKE_TOOLCHAIN_FILE=/src/build/wasmtools/sdk/share/cmake/wasi-sdk-p1.cmake \
  -DWASI_SDK_PREFIX=/src/build/wasmtools/sdk -DCVS2_DECOMP=/src/build/gib/repo -DCVS2_US=OFF -DCVS2_DC=OFF -DCVS2_SDL3=OFF \
  -DCMAKE_OBJCOPY=/src/ps3/wasm_port/tools/wasm_objcopy -DCVS2_RAM_BASE=0x00800000 > /src/build/gib/wcfg.log 2>&1 || { tail -15 /src/build/gib/wcfg.log; exit 1; }
ninja -C /src/build/gib/wbuild -k 0 "$@" 2>&1 | grep -E "error|FAILED|warning: unknown|Linking|ninja:" | head -40
