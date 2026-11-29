# Terceros

| qué | para qué | licencia |
|---|---|---|
| [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc) (commit a805a67, "Capcom vs. SNK 2 0.3") | el código del juego (decompilación) y las capas de placa; se compila tal cual con `ps3/naomi/upstream.patch` | AGPL-3.0 |
| [wabt](https://github.com/WebAssembly/wabt) 1.0.42 (`wasm2c`) y su runtime | wasm → C | Apache-2.0 |
| [wasi-sdk](https://github.com/WebAssembly/wasi-sdk) 34 (clang, wasi-libc) | compilar el juego a wasm | Apache-2.0 con excepciones LLVM; wasi-libc: Apache-2.0/MIT/CC0 |
| [PSL1GHT / ps3dev](https://github.com/ps3dev/PSL1GHT) | SDK de PS3 (ppu-gcc, libgcm, rsx, pad, audio) | MIT / GPL con excepción de enlace (toolchain) |
| [zstd](https://github.com/facebook/zstd) (`ps3/launcher/zstddeclib.c`) | descompresión de los parches delta | BSD-3-Clause |
| [stb_image](https://github.com/nothings/stb) (`ps3/wasm_port/stb_image.h`) | leer `marco.png` | dominio público / MIT |
| [Noto Sans](https://fonts.google.com/noto) Bold (rasterizada a `ps3/wasm_port/font_data.h`) | tipografía del menú | SIL OFL 1.1 |
| [CMake](https://cmake.org), [Ninja](https://ninja-build.org) | build del wasm | BSD-3 / Apache-2.0 |

Reconocimientos: **Rukus** ([x.com/Old_Man_Rukus](https://x.com/Old_Man_Rukus)) por la inspiración. *Capcom vs. SNK 2* es © Capcom / SNK; este proyecto no está afiliado a ellos ni distribuye su contenido.
