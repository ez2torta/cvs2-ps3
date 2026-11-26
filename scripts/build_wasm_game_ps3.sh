#!/bin/sh
# cvs2.wasm -> wasm2c -> PS3 package (build/gib/cvs2_arcade_w2c.pkg) that runs the arcade game's logic headless and
# logs ms/frame. Needs build/gib/cvs2.wasm (build/gib/wlink.sh). Run from the repo root.
DK_IMAGE=${DK_IMAGE:-mayo2853/ps3dev-latest:latest} scripts/dk sh /src/ps3/wasm_port/ps3_inner.sh
