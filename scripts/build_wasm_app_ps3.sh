#!/bin/sh
# cvs2.wasm -> wasm2c + RSX back end -> build/gib/cvs2_arcade_rsx.pkg (F3). Needs build/gib/cvs2.wasm. Run from the repo root.
DK_IMAGE=${DK_IMAGE:-mayo2853/ps3dev-latest:latest} scripts/dk sh /src/ps3/wasm_port/ps3_app_inner.sh
