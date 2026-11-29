# Compilar

Hace falta Linux con **Docker**, `git`, `curl`, `tar`, `unzip` y `python3` en el host. El toolchain de PS3 está en una imagen de Docker (`mayo2853/ps3dev-latest:latest`, ppu-gcc 7.2.0 con PSL1GHT); `scripts/dk` ejecuta comandos dentro de ella con el repositorio montado en `/src`. Para otra imagen: `DK_IMAGE=...`.

```sh
scripts/setup_naomi.sh                    # 1. wasi-sdk, wabt, cmake, ninja (build/wasmtools) y gibletto/cvs2-naomi-dc en el commit fijado con ps3/naomi/upstream.patch aplicado (build/gib/repo)
scripts/dk sh /src/ps3/naomi/wcfg.sh      # 2. configura y compila el juego a wasm
scripts/dk sh /src/ps3/naomi/wlink.sh     # 3. enlaza build/gib/cvs2.wasm
scripts/release.sh --pkg                  # 4. app de PS3 (wasm2c + RSX + menu) y build/release/cvs2_arcade.pkg
```

Salidas de `release.sh` en `build/release/`: `cvs2_arcade.pkg` (instalable), `game_full.bin` (el juego completo para `patch.bin`), `patch.bin` (delta desde la release anterior, solo útil si la consola tiene exactamente esa), `history/NNN.self`.

Si cambias `ps3/wasm_port/wasm_host.c` hay que repetir el paso 3 antes de `release.sh`.

## Pruebas en PC (sin consola)
```sh
scripts/dk sh -c 'cd /src && gcc -Wall -Ips3/wasm_port tests/input_test.c ps3/wasm_port/input.c -o build/input_test && build/input_test'
scripts/dk sh -c 'cd /src && W=ps3/wasm_port && gcc -O1 -I$W tests/menu_shot.c $W/menu.c $W/ui.c $W/cfg.c $W/input.c $W/frame.c -o build/menu_shot && build/menu_shot build/menutest build/menutest'
scripts/build_wasm_game.sh                # el juego completo en x86 (harness), necesita tu SNKGD_SL.BIN en build/prof/arcade/ o arcade/
```
`MENU_SEQ` en `tests/menu_shot.c` define las teclas del mando simulado; las capturas del menú salen como `menu_NN.ppm`.

## Nota sobre el código de gibletto
`ps3/naomi/upstream.patch` son nuestros cambios sobre su árbol (wasm: corrutinas, división por cero, sonido, host, etc.). Al ser AGPL-3.0, esos cambios se publican aquí; no se modifica su árbol en otro sitio.
