# CvS2 Naomi para PS3

**Capcom vs. SNK 2 Millionaire Fighting 2001** — la versión **arcade Naomi (Japón)** — corriendo **de forma nativa** en PlayStation 3 (con HEN/CFW), a la velocidad de la placa (59,79 fps). No es un emulador: el código del juego (la decompilación de [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc)) se compila a WebAssembly, de ahí a C (wasm2c) y a PowerPC (ppu-gcc), y el RSX dibuja los gráficos.

*English:* a native PS3 port of the Naomi (arcade, Japan) version of Capcom vs. SNK 2, built from gibletto's decompilation (wasm → wasm2c → ppu-gcc, drawn on the RSX), at the board's 59.79 fps. **No game data is included: you need your own copy of the Naomi image.**

> Port por **Tortita / ONTortita** ([@ez2torta](https://github.com/ez2torta)). Inspiración: **Rukus** ([@Old_Man_Rukus](https://x.com/Old_Man_Rukus)). Código del juego: **gibletto/cvs2-naomi-dc** (AGPL-3.0). Capcom y SNK son dueños del juego.

## Qué trae

- 60 fps sostenidos en los stages probados (el más pesado, China, ronda 58-60), sonido en un hilo propio.
- **Menú de arranque** antes de cargar el juego: confirma la versión del ROM (cabecera Naomi / CAPCOM VS SNK 2 / JAPAN), muestra una captura del propio juego y deja elegir los controles.
- **Controles independientes para 1P y 2P**: perfil, mando, sticks y atajos propios. Perfiles de fábrica y perfiles tuyos con nombre. Cada stick (izquierdo y derecho) se activa **por separado** (de fábrica solo el izquierdo) con zona muerta configurable (0-90 %). L1 y L2 son botones normales y se pueden asignar (incluso varios botones del tablero a un solo botón). **Sin turbo.**
- Atajos opcionales de depuración (captura L3+R3, registro detallado), apagados de fábrica.
- Pantalla: 4:3 original o estirada, 16:9 y 4:3 (CRT), marco lateral opcional (arte propio o tu `marco.png`), resolución interna 2x opcional.
- Experimental: modelos 3D calculados en el RSX (Opciones avanzadas).

## Instalar (para jugar)

1. Una PS3 con HEN o CFW.
2. **Tu propia copia** de la imagen Naomi `SNKGD_SL.BIN` (*Capcom vs. SNK 2 Millionaire Fighting 2001*, GDL-0007A, Japón; 159.383.552 bytes). No se incluye ni se enlaza.
3. Descarga `cvs2_arcade.pkg` de [Releases](../../releases) e instálalo desde el XMB (Juego → Instalar archivos de paquete).
4. Copia `SNKGD_SL.BIN` a `/dev_hdd0/tmp/`, a la carpeta del juego (`/dev_hdd0/game/CVS2NAT01/USRDIR/`) o a un USB (`/dev_usb000/SNKGD_SL.BIN`).
5. Abre **CvS2 Naomi Arcade JP**. Aparece el menú: X o START para jugar.

Las actualizaciones pequeñas (`patch.bin`) se copian por FTP a `USRDIR/`; el lanzador las aplica al abrir. Más detalle en `docs/PLAYING.md`.

## Compilar

Todo se compila dentro de Docker; ver `docs/BUILD.md`. Resumen:

```sh
scripts/setup_naomi.sh                    # toolchain wasm y el codigo de gibletto + nuestros parches
scripts/dk sh /src/ps3/naomi/wcfg.sh      # compila el juego a wasm
scripts/dk sh /src/ps3/naomi/wlink.sh     # enlaza build/gib/cvs2.wasm
scripts/release.sh --pkg                  # app PS3 + build/release/cvs2_arcade.pkg
```

## Qué hay en el repositorio

| ruta | qué es |
|---|---|
| `ps3/wasm_port/` | **el port actual**: anfitrión del módulo wasm (`wasm_host.c`), arnés wasm2c (`harness.c`), app de PS3 (`app_ps3.c`), render RSX (`rdx.c`, `rd_rsx.c`, `shaders/`), controles y menú (`input.c`, `cfg.c`, `menu.c`, `ui.c`, `frame.c`) |
| `ps3/naomi/` | parche sobre el código de gibletto y los scripts del build wasm |
| `ps3/launcher/` | el lanzador (EBOOT) que aplica parches delta y arranca el juego, y el ícono |
| `scripts/` | `setup_naomi.sh`, `release.sh`, `dk` (contenedor), y scripts de las fases anteriores |
| `tests/`, `tools/` | pruebas en PC (controles, menú, marco), generadores (ícono, fuente), empaquetador de parches |
| `docs/` | planes y notas de medición; empieza en `docs/INDEX.md` |
| `plat/`, `include/`, `ps3/frontend/`, `ps3/emit*`, `baseline/` | **historia**: el intento anterior (recompilación estática de la versión de PS2/PSP), que se abandonó por el port Naomi; se conserva como referencia |

## Licencia

AGPL-3.0 (ver `LICENSE`): el juego compilado es obra derivada del código de gibletto, que es AGPL-3.0, así que todo el repositorio y los paquetes publicados lo son. **El código fuente completo y correspondiente de cada release es este repositorio en su etiqueta, más `gibletto/cvs2-naomi-dc` en el commit indicado en `scripts/setup_naomi.sh`.** Terceros y atribuciones: `THIRD_PARTY.md`.

El repositorio no contiene ROMs, ni imágenes de disco, ni arte de Capcom/SNK. Úsalo solo con una copia que poseas legalmente.
