# CvS2 Naomi for PS3 — v0.3

**Capcom vs. SNK 2 Millionaire Fighting 2001** (Naomi arcade, Japan) running natively on the PS3 (HEN/CFW), at the board's own 59.79 fps. Not an emulator.

> **This release does not include the game.** You need your own copy of the Naomi image `SNKGD_SL.BIN` (GDL-0007A, 159,383,552 bytes). Capcom and SNK own the game. See `README.md` → "Where SNKGD_SL.BIN comes from".

## What's new since v0.2

- **Start menu** (before the game loads): checks your ROM, shows two screenshots of *your own* game on the main screen, and lets you pick the controls.
- **Independent 1P / 2P controls**: each player has their own profile, pad, sticks and hotkeys. Factory profiles plus your own named ones. Each stick turns on separately (default: left only), dead zone 0–90 %. L1/L2 are normal buttons. No turbo.
- **The menu from inside the game**: hold **SELECT** for 1.5 s. Profiles and pads apply at once. It also has **Exit game**.
- **Screen options**: original 4:3 or stretched, optional side frame (built-in art or your own `marco.png`), optional 2x internal resolution, video output 480p / 720p / 1080p / automatic.
- **XMB (PS button) fixes**: with the XMB open over the start menu the app keeps flipping a still picture instead of rescaling 1080p every frame, which made the XMB crawl. The still picture is `pausa.png` in `USRDIR` (or the side-frame art if it is missing). `xmb.txt` sets the milliseconds between flips if you want to tune it.
- **XMB background** (`PIC1.PNG`): original art, shown when the game is selected in the XMB.
- **Autoplay is off by default**: the game no longer presses START by itself and no longer captures anything on its own. The menu's screenshots are saved once, only if you turn on *Opciones → Pasar solas las pantallas iniciales* and press PLAY.

## Install

1. PS3 with HEN or CFW. Install `cvs2_arcade.pkg` (XMB → Game → Install Package Files). **CvS2 Naomi Arcade JP** appears.
2. Put your `SNKGD_SL.BIN` in `/dev_hdd0/tmp/`, `/dev_hdd0/game/CVS2NAT01/USRDIR/` or a USB drive (`/dev_usb000/`).
3. Open the game. The first start applies the full game and takes a little longer.

Already installed? Rename `game_full.bin` to `patch.bin` and copy it by FTP to `/dev_hdd0/game/CVS2NAT01/USRDIR/`; it is applied at the next start. Details: `docs/PLAYING.md`.

## Known issues

- Pressing the **PS button** while in the start menu still makes the XMB flicker. It only affects the XMB while the menu is open; gameplay is not affected. The PS button during a match is not specially handled.
- Some stages (reported in Aomori and London on earlier builds) loaded without textures on the console. A fix (smaller ROM cache) is included but has **not been confirmed** on hardware.
- Experimental: 3D models on the RSX (Advanced options) are off by default and little tested.
- The heaviest stage (China) runs at about 58–60 fps.

## Files

| file | what it is |
|---|---|
| `cvs2_arcade.pkg` | the installable package (launcher + game build 49). No game data inside |
| `game_full.bin` | the whole game build, to update an existing install by FTP (rename to `patch.bin`) |
| `SHA256SUMS` | checksums of the two files above |

```
8345872221c3306efffc86ba40c99292a3da84b4215e29d2e362849e39d405f0  cvs2_arcade.pkg
9530e0418d922d02ffa9b44f4a725479fc949b4f17a756bc0ec5be8106dc46ad  game_full.bin
```

## License and source

AGPL-3.0. The game code is gibletto's decompilation, [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc) at commit `a805a676f18d33135a68c74daef7ce24de09a479` ("Capcom vs. SNK 2 0.3"), also AGPL-3.0. The corresponding source of this release is this repository at the tag `ps3-v0.3` plus that commit (`scripts/setup_naomi.sh` fetches it and applies `ps3/naomi/upstream.patch`). Third parties and credits: `THIRD_PARTY.md`.

Port by **Tortita / ONTortita**. Inspiration: **Rukus**.

---

# CvS2 Naomi para PS3 — v0.3 (español)

**Capcom vs. SNK 2 Millionaire Fighting 2001** (arcade Naomi, Japón) corriendo de forma nativa en PS3 (HEN/CFW), a los 59,79 fps de la placa. No es un emulador.

> **Esta release no incluye el juego.** Necesitas tu propia copia de la imagen Naomi `SNKGD_SL.BIN` (GDL-0007A, 159.383.552 bytes). Capcom y SNK son dueños del juego. Mira `README.es.md` → «De dónde sale el SNKGD_SL.BIN».

## Novedades desde la v0.2

- **Menú de arranque**: comprueba tu ROM, muestra dos capturas de *tu propio* juego y deja elegir los controles.
- **Controles independientes de 1P y 2P**: perfil, mando, sticks y atajos propios. Perfiles de fábrica y tuyos con nombre. Cada stick se activa por separado (de fábrica solo el izquierdo), zona muerta 0–90 %. L1/L2 son botones normales. Sin turbo.
- **El menú desde dentro del juego**: mantén **SELECT** 1,5 s. Perfiles y mandos se aplican al instante. Incluye **Salir del juego**.
- **Opciones de pantalla**: 4:3 original o estirada, marco lateral opcional (arte propio o tu `marco.png`), resolución interna 2x opcional, salida de video 480p / 720p / 1080p / automática.
- **Arreglos del botón PS (XMB)**: con el XMB abierto sobre el menú, la app sigue haciendo flip de una imagen fija en vez de reescalar 1080p en cada cuadro, que dejaba el XMB muy lento. La imagen es `pausa.png` en `USRDIR` (o el arte del marco si falta). `xmb.txt` fija los milisegundos entre flips si quieres ajustarlo.
- **Fondo del XMB** (`PIC1.PNG`): arte original, se ve al seleccionar el juego en el XMB.
- **Autoplay apagado de fábrica**: el juego ya no pulsa START solo ni captura nada por su cuenta. Las capturas del menú se guardan una vez, solo si activas *Opciones → Pasar solas las pantallas iniciales* y pulsas JUGAR.

## Instalar

1. PS3 con HEN o CFW. Instala `cvs2_arcade.pkg` (XMB → Juego → Instalar archivos de paquete). Aparece **CvS2 Naomi Arcade JP**.
2. Pon tu `SNKGD_SL.BIN` en `/dev_hdd0/tmp/`, `/dev_hdd0/game/CVS2NAT01/USRDIR/` o un USB (`/dev_usb000/`).
3. Abre el juego. El primer arranque aplica el juego completo y tarda un poco más.

¿Ya lo tienes instalado? Renombra `game_full.bin` a `patch.bin` y cópialo por FTP a `/dev_hdd0/game/CVS2NAT01/USRDIR/`; se aplica al siguiente arranque. Detalles: `docs/PLAYING.md`.

## Problemas conocidos

- Al pulsar el **botón PS** en el menú de arranque el XMB todavía parpadea. Solo afecta al XMB mientras el menú está abierto; no afecta al juego. El botón PS durante una pelea no tiene tratamiento especial.
- Algunos stages (vistos en Aomori y London en builds anteriores) cargaban sin texturas en la consola. Se incluye un arreglo (caché de ROM más pequeña) que **no está confirmado** en hardware.
- Experimental: los modelos 3D en el RSX (Opciones avanzadas) vienen apagados y están poco probados.
- El stage más pesado (China) corre a unos 58–60 fps.

## Archivos

`cvs2_arcade.pkg` (el paquete instalable, sin datos del juego), `game_full.bin` (el juego completo para actualizar por FTP) y `SHA256SUMS` (las sumas de los dos).

## Licencia y código fuente

AGPL-3.0. El código del juego es la decompilación de gibletto, [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc) en el commit `a805a676f18d33135a68c74daef7ce24de09a479` («Capcom vs. SNK 2 0.3»), también AGPL-3.0. El código fuente correspondiente de esta release es este repositorio en la etiqueta `ps3-v0.3` más ese commit (`scripts/setup_naomi.sh` lo descarga y aplica `ps3/naomi/upstream.patch`). Terceros y créditos: `THIRD_PARTY.md`.

Port de **Tortita / ONTortita**. Inspiración: **Rukus**.
