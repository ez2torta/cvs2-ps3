# Why WebAssembly? / ¿Por qué WebAssembly?

[English](#english) · [Español](#español)

## English

**Short version:** the game's source (gibletto's decompilation, about 283,000 lines of C) assumes a 32-bit, little-endian machine. The PS3 is 64-bit and big-endian. Compiling it to WebAssembly (wasm32) and converting that to C with `wasm2c` gives the code exactly the machine it expects, without touching it, and the result drew the same pixels as the native PC build.

### The problem
- The code stores 4-byte pointers inside its structures and reads its data as little-endian numbers.
- `ppu-gcc` on the PS3 makes 8-byte pointers and big-endian numbers: structures change size and data reads backwards.

### The options
| Option | Verdict |
|---|---|
| Translate the board's SH-4 binary to PowerPC | Real, but it means writing a translator: a project of its own. |
| Rewrite the C for 32-bit pointers and big-endian | Rejected: 283k lines, subtle bugs, and gibletto's later fixes could not be merged. |
| Keep the earlier PS2/PSP line | Did not reach 60 fps (the PS2's VU1 was the limit). |
| An emulator | Not wanted. |
| **wasm32 → wasm2c → ppu-gcc** | **Chosen.** |

### Why it works
- wasm32 has 4-byte pointers and one linear memory: what the code expects. `wasm2c` turns the module into plain C where every pointer is an offset into one block.
- `wasm2c` built with `WABT_BIG_ENDIAN` swaps the bytes on every load and store; the game does not notice.
- The tools (wasi-sdk, wabt) are standard; no translator of our own.
- Our changes to gibletto's code are one patch of about 566 lines (`ps3/naomi/upstream.patch`), so his later fixes can be applied again.

### What was measured
- On PC, the wasm module's screenshots are identical, pixel for pixel, to the native build's (six frames up to the Ryu vs. Sakura fight).
- wasm2c runs 1.0 to 1.7 times the native time. On the PS3 the game costs about 5.5 ms per frame in ordinary stages and 11-12 ms in China, inside the 16.7 ms of a frame.

### What it costs
- Every memory access goes through a byte swap and a bounds check. That is a real cost, and why China is the heaviest stage.
- In China, 65-80 % of the game's time is spent turning and lighting 3D models on the CPU. Moving that to the RSX is planned and experimental (`docs/PLAN-GPU-TL.md`).
- The module's memory is fixed at 112 MB, which is tight next to the rest of the PS3's buffers.
- The build depends on pinned versions of wasi-sdk and wabt.

### A side effect
The same module is portable: it could run in a browser (it needs a host for the ROM, coroutines, graphics, sound and input). That would be a separate project.

## Español

**Versión corta:** el código del juego (la decompilación de gibletto, unas 283.000 líneas de C) asume una máquina de 32 bits y little-endian. La PS3 es de 64 bits y big-endian. Compilarlo a WebAssembly (wasm32) y convertirlo a C con `wasm2c` le da al código justo la máquina que espera, sin tocarlo, y el resultado dibujó los mismos píxeles que la versión nativa de PC.

### El problema
- El código guarda punteros de 4 bytes dentro de sus estructuras y lee sus datos como números little-endian.
- `ppu-gcc` en la PS3 hace punteros de 8 bytes y números big-endian: las estructuras cambian de tamaño y los datos se leen al revés.

### Las opciones
| Opción | Veredicto |
|---|---|
| Traducir el binario SH-4 de la placa a PowerPC | Real, pero hay que escribir un traductor: un proyecto aparte. |
| Reescribir el C para punteros de 32 bits y big-endian | Descartada: 283.000 líneas, errores sutiles, y no se podrían integrar las correcciones futuras de gibletto. |
| Seguir con la línea anterior de PS2/PSP | No llegaba a 60 fps (el límite era el VU1 de la PS2). |
| Un emulador | No se quería. |
| **wasm32 → wasm2c → ppu-gcc** | **Elegida.** |

### Por qué funciona
- wasm32 tiene punteros de 4 bytes y una sola memoria lineal: lo que el código espera. `wasm2c` convierte el módulo en C normal donde cada puntero es un desplazamiento dentro de un bloque.
- `wasm2c` compilado con `WABT_BIG_ENDIAN` invierte el orden de bytes en cada lectura y escritura; el juego no lo nota.
- Las herramientas (wasi-sdk, wabt) son estándar; no hay un traductor propio.
- Nuestros cambios al código de gibletto caben en un parche de unas 566 líneas (`ps3/naomi/upstream.patch`), así que sus correcciones se pueden volver a aplicar.

### Qué se midió
- En PC, las capturas del módulo wasm son idénticas, píxel a píxel, a las del ejecutable nativo (seis frames hasta el combate Ryu vs. Sakura).
- wasm2c tarda entre 1,0 y 1,7 veces el tiempo del nativo. En la PS3 el juego cuesta unos 5,5 ms por frame en stages normales y 11-12 ms en China, dentro de los 16,7 ms de un frame.

### Qué cuesta
- Cada acceso a memoria pasa por un cambio de orden de bytes y una comprobación de límites. Es un costo real, y por eso China es el stage más pesado.
- En China, el 65-80 % del tiempo del juego se va en calcular e iluminar modelos 3D en la CPU. Pasarlo al RSX está planeado y es experimental (`docs/PLAN-GPU-TL.md`).
- La memoria del módulo es fija, de 112 MB, y queda justa junto al resto de buffers de la PS3.
- La compilación depende de versiones fijas de wasi-sdk y wabt.

### Un efecto lateral
El mismo módulo es portable: podría correr en un navegador (necesita un anfitrión para el ROM, las corrutinas, los gráficos, el sonido y los controles). Sería un proyecto aparte.
