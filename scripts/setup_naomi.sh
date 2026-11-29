#!/bin/sh
# Prepares build/ for the Naomi native port from a clean clone: the wasm toolchain (wasi-sdk 34, wabt 1.0.42, cmake 3.31.6,
# ninja 1.12.1) and gibletto's cvs2-naomi-dc at the commit this port was made against, with ps3/naomi/upstream.patch applied.
# Run from the repo root (host: needs curl, tar, unzip, git). Then: docs/BUILD.md.
set -e
cd "$(dirname "$0")/.."
UPSTREAM=https://github.com/gibletto/cvs2-naomi-dc.git
COMMIT=a805a676f18d33135a68c74daef7ce24de09a479      # "Capcom vs. SNK 2 0.3"
T=build/wasmtools; mkdir -p $T build/gib
get() {     # get <dir> <url> <strip>
    [ -d "$T/$1" ] && [ -n "$(ls -A $T/$1 2>/dev/null)" ] && { echo "$1: ya esta"; return; }
    mkdir -p "$T/$1"; echo "descargando $1..."
    curl -fL --retry 3 -o "$T/$1.tar.gz" "$2" && tar -xzf "$T/$1.tar.gz" -C "$T/$1" --strip-components=1 && rm "$T/$1.tar.gz"
}
get sdk   https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-34/wasi-sdk-34.0-x86_64-linux.tar.gz
get wabt  https://github.com/WebAssembly/wabt/releases/download/1.0.42/wabt-1.0.42-linux-x64.tar.gz
get cmake https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-linux-x86_64.tar.gz
if [ ! -x $T/ninja/ninja ]; then
    mkdir -p $T/ninja; curl -fL --retry 3 -o $T/ninja.zip https://github.com/ninja-build/ninja/releases/download/v1.12.1/ninja-linux.zip
    unzip -oq $T/ninja.zip -d $T/ninja && rm $T/ninja.zip && chmod +x $T/ninja/ninja
fi
if [ ! -d build/gib/repo/.git ]; then
    git clone "$UPSTREAM" build/gib/repo
fi
cd build/gib/repo
git checkout -q $COMMIT
if git apply --check ../../../ps3/naomi/upstream.patch 2>/dev/null; then
    git apply ../../../ps3/naomi/upstream.patch && echo "parche aplicado"
else
    echo "el parche ya esta aplicado (o el arbol tiene cambios): se deja como esta"
fi
echo "listo: ahora docs/BUILD.md (wcfg.sh, wlink.sh, release.sh)"
