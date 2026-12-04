<p align="right">
  <a href="README.es.md"><img alt="Leer en español" src="https://img.shields.io/badge/Leer%20en-Espa%C3%B1ol-red?style=for-the-badge"></a>
  <a href="https://github.com/ez2torta/cvs2-ps3"><img alt="GitHub" src="https://img.shields.io/badge/GitHub-ez2torta%2Fcvs2--ps3-181717?style=for-the-badge&logo=github"></a>
</p>

# CvS2 Naomi for PS3

**Capcom vs. SNK 2 Millionaire Fighting 2001**, the **Naomi arcade (Japan)** version, running **natively** on the PlayStation 3 (with HEN/CFW) at the board's own speed (59.79 fps). This is not an emulator: the game's code (the decompilation in [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc)) is compiled to WebAssembly, then to C (wasm2c) and to PowerPC (ppu-gcc), and the RSX draws the graphics.

> Port by **Tortita / ONTortita** ([@ez2torta](https://github.com/ez2torta)). Inspiration: **Rukus** ([@Old_Man_Rukus](https://x.com/Old_Man_Rukus)). Game code: **gibletto/cvs2-naomi-dc** (AGPL-3.0). Capcom and SNK own the game.
>
> **No game data is included: you need your own copy of the Naomi image.**

## Features

- A steady 60 fps in the stages tested (the heaviest, China, runs at 58-60), with the sound in a thread of its own.
- **Start menu** before the game loads: it checks the ROM's version (the Naomi header, CAPCOM VS SNK 2, JAPAN), shows a screenshot of the game itself, and lets you pick the controls.
- **The menu inside the game too**: hold **SELECT** for 1.5 s to open it over the paused game (profiles and pads apply at once; whatever has to rebuild the picture or the sound restarts the game). It has **Exit game**.
- **Independent controls for 1P and 2P**: each has its own profile, pad, sticks and hotkeys. Factory profiles and your own named ones. Each stick (left and right) is turned on **separately** (by default only the left), with a dead zone you set (0-90 %). L1 and L2 are ordinary buttons you can assign (even several board buttons to one pad button). **No turbo.**
- Optional debug hotkeys (L3+R3 capture, detailed log), off by default.
- Screen: the original 4:3 or stretched, 16:9 and 4:3 (CRT), an optional side frame (built-in art or your own `marco.png`), an optional 2x internal resolution.
- **Video output** (Advanced options): automatic (the console's own setting; a console set to 1080p gets 720p and its scaler does the rest), 480p, 720p or 1080p. On 480p 4:3 the picture fills the screen with no side bars, as on an old console; on 16:9 the game sits in a 4:3 box with the frame at the sides.
- Experimental: 3D models turned and lit by the RSX (Advanced options).

## Install (to play)

1. A PS3 with HEN or CFW.
2. **Your own copy** of the Naomi image `SNKGD_SL.BIN` (*Capcom vs. SNK 2 Millionaire Fighting 2001*, GDL-0007A, Japan; 159,383,552 bytes). It is neither included nor linked. If you don't have it, see [where SNKGD_SL.BIN comes from](#where-snkgd_slbin-comes-from) below.
3. Download `cvs2_arcade.pkg` from [Releases](../../releases) and install it from the XMB (Game → Install Package Files).
4. Copy `SNKGD_SL.BIN` to `/dev_hdd0/tmp/`, to the game's folder (`/dev_hdd0/game/CVS2NAT01/USRDIR/`) or to a USB drive (`/dev_usb000/SNKGD_SL.BIN`).
5. Open **CvS2 Naomi Arcade JP**. The menu appears: X or START to play.

Small updates (`patch.bin`) are copied over FTP to `USRDIR/`; the launcher applies them on start-up. More in `docs/PLAYING.md` (in Spanish).

## Where SNKGD_SL.BIN comes from

The game needs the **decrypted** image of the Naomi disc. The one we use is the **GDL-0007A** disc, the Japanese *Capcom vs. SNK 2 Millionaire Fighting 2001* (MAME's `cvs2mf` set, Rev A). It is not a loose `.bin` off the web: it comes out of the CHD of MAME's set.

**The files you need** (both from your own copy of the set; neither is included or linked):

| File | Size (bytes) | SHA-1 | MD5 |
|---|---|---|---|
| `gdl-0007a.chd` (the disc, a GD-ROM) | 156,733,374 | `96b7719b463f27b4b4386c1c802127d77c006b35` | `e9e2895e76f03183fc49dfd0f3028b3d` |
| `317-5078-com.pic` (the board's PIC, holds the DES key; inside the set's zip: `cvs2gd.zip`, `cvs2.zip` or `cvs2mf.zip`) | 16,384 | `0882d0e12ca4fb81dda2268cd12724a10278c220` | `34c1a307d3d0beec836d41d23f9d9ea2` |

The CHD's internal SHA-1 (what `chdman info` shows) is `2c7969edc7ce9af1101d4803b47b321dc05503e8`. A zip's own hash depends on how it was packed: check the PIC inside it instead.

**The easy way:** the [SNKGD_SL.BIN builder](https://ez2torta.github.io/cvs2-ps3/) does it in your browser: drop the CHD and the PIC (or the set's zip) and download the image. Nothing is uploaded; the page holds nothing of the game (its source is in `web/`).

**How to get the `.BIN`** (Python 3, `pip install pycryptodome`; `tools/make_image.py` does it, using gibletto's `cvs2rom.py` and `chd.py`; `chdman` is not needed):

```sh
scripts/setup_naomi.sh                      # once: fetches gibletto's code into build/gib/repo
mkdir rom && cp gdl-0007a.chd 317-5078-com.pic rom/    # the PIC on its own, or the set's zip
python3 tools/make_image.py rom SNKGD_SL.BIN
```

It reads the `SNKGD_SL.BIN` file from the CHD's data track (a GD-ROM, ISO9660), decrypts it with the PIC's key (DES) and checks the result. When all is well it prints:

```
SNKGD_SL.BIN: 159383552 bytes, SHA-1 27186663ebae9e8c7206327ba012296b63c29568
```

The result, and the file it comes from:

| `SNKGD_SL.BIN` | Size (bytes) | SHA-1 | MD5 |
|---|---|---|---|
| **decrypted**: the one the PS3 needs | 159,383,552 | `27186663ebae9e8c7206327ba012296b63c29568` | `8f9a62fa7e5b55156dbb8370100f8e47` |
| encrypted, as the disc holds it: **does not work on the PS3** | 159,383,552 | `0c2b935ae3cfb6c85410a209fec4eab497066d84` | `3cee3da68fe3051563301d4f7a7f923a` |

SHA-256: decrypted `38fdb297f3c11a780d851c3a0b409cd57cc3f83c0a784deae1e4211e3a6feff5`, encrypted `2757a33025df13fc98a4e65abb74a4cb0f107287ce8c654d8bb83d2274a62123`. Both are the same size, so only the hash tells them apart. `make_image.py` takes either one if you leave it in `rom/` next to the PIC. To check any of these files without installing anything: `python3 tools/check_rom.py <file>` (it says which one you have). Then copy it to the PS3 as "Install" says (FTP in **binary** mode; the name exactly `SNKGD_SL.BIN`).

(The Dreamcast version's CHD, or the American set `cvs2` / GDL-0008, won't do for this version. GDL-0008's `SNKGD_SL.BIN` has the same size and header: decrypted SHA-1 `1258fc29838da2b7d1202474df2e71be9615350f`, encrypted `ce1af4eaf9add2cacfc9a0c728263d9e9c12c631`.)

## Why WebAssembly?

The short answer, the options that were weighed and what it costs: [`docs/WHY-WASM.md`](docs/WHY-WASM.md) (English and Spanish).

## Contributing

Issues and pull requests are welcome; the project is maintained when time allows. See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Build

Everything is built inside Docker; see `docs/BUILD.md` (in Spanish). In short:

```sh
scripts/setup_naomi.sh                    # the wasm toolchain, gibletto's code and our patches
scripts/dk sh /src/ps3/naomi/wcfg.sh      # compiles the game to wasm
scripts/dk sh /src/ps3/naomi/wlink.sh     # links build/gib/cvs2.wasm
scripts/release.sh --pkg                  # the PS3 app + build/release/cvs2_arcade.pkg
```

## What is in the repository

| path | what it is |
|---|---|
| `ps3/wasm_port/` | **the current port**: the wasm module's host (`wasm_host.c`), the wasm2c harness (`harness.c`), the PS3 app (`app_ps3.c`), the RSX renderer (`rdx.c`, `rd_rsx.c`, `shaders/`), controls and menu (`input.c`, `cfg.c`, `menu.c`, `ui.c`, `frame.c`) |
| `ps3/naomi/` | the patch over gibletto's code and the wasm build scripts |
| `ps3/launcher/` | the launcher (EBOOT) that applies delta patches and starts the game, and the icon |
| `scripts/` | `setup_naomi.sh`, `release.sh`, `dk` (container), and the earlier phases' scripts |
| `tests/`, `tools/` | PC tests (controls, menu, frame), generators (icon, font), `make_image.py`, the patch packer |
| `docs/` | plans and measurement notes (in Spanish); start at `docs/INDEX.md` |
| `plat/`, `include/`, `ps3/frontend/`, `ps3/emit*`, `baseline/` | **history**: the earlier attempt (static recompilation of the PS2/PSP version), dropped for the Naomi port; kept for reference |

## License

AGPL-3.0 (see `LICENSE`): the compiled game is a derivative of gibletto's code, which is AGPL-3.0, so the whole repository and the published packages are too. **The complete corresponding source of each release is this repository at its tag, plus `gibletto/cvs2-naomi-dc` at the commit named in `scripts/setup_naomi.sh`.** Third parties and credits: `THIRD_PARTY.md`.

The repository holds no ROMs, no disc images and no Capcom/SNK art. Use it only with a copy you own legally.
