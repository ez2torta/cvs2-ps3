# CvS2 Naomi for PS3 — v0.4 experimental

> ⚠️ **Experimental pre-release.** New features from the development branch, lightly tested on one console. If you want the stable build, use v0.3.

> **This release does not include the game.** You need your own copy of the Naomi image `SNKGD_SL.BIN` (GDL-0007A, 159,383,552 bytes). Capcom and SNK own the game. See `README.md` → "Where SNKGD_SL.BIN comes from".

## What's new since v0.3

- **Training mode** (start menu → ENTRENAMIENTO): a 1v1 session with the characters, grooves, ratio and stage you choose. On-screen readout (state, startup/active/recovery, frame advantage), frame meter, hitboxes, a data table (life, stun, guard, combos), a dummy (still, standing guard, crouching guard, or played by pad 2), infinite life, full super bar and frozen clock. Only active in the training session.
- **3D models on the RSX** (Advanced options): measured on hardware in China, 10–12 ms per frame drops to 4.3–5.5 ms. The face-culling bug that hid one-sided models (HUD frame and portraits, stage signs) is fixed.
- **ROM check in the start menu**: besides the Naomi header, it now checks the exact size of `SNKGD_SL.BIN` and says what is wrong ("Tamaño X bytes, se esperan 159383552" or "Cabecera no reconocida: ¿cifrado u otro juego?"). The log `cvs2_rsx.txt` records which file was loaded and its size.

## Install

1. PS3 with HEN or CFW (HEN has to be enabled after each power-on). Install `cvs2_arcade.pkg` (XMB → Game → Install Package Files). **CvS2 Naomi Arcade JP** appears. The pkg alone is enough: it holds the launcher and the whole game.
2. Put your `SNKGD_SL.BIN` in `/dev_hdd0/tmp/`, `/dev_hdd0/game/CVS2NAT01/USRDIR/` or a USB drive (`/dev_usb000/`).
3. Open the game. The first start applies the full game and takes a little longer.

Already installed? Rename `game_full.bin` to `patch.bin` and copy it by FTP to `/dev_hdd0/game/CVS2NAT01/USRDIR/`; it is applied at the next start.

## The game does not start? Check your SNKGD_SL.BIN

The file must be the **decrypted** GDL-0007A image (MAME set `cvs2mf`), produced by `python3 tools/make_image.py rom SNKGD_SL.BIN`:

| | |
|---|---|
| size | `159383552` bytes |
| SHA-1 | `27186663ebae9e8c7206327ba012296b63c29568` |
| MD5 | `8f9a62fa7e5b55156dbb8370100f8e47` |
| SHA-256 | `38fdb297f3c11a780d851c3a0b409cd57cc3f83c0a784deae1e4211e3a6feff5` |
| CRC32 | `d8be0e96` |

Common causes:

- **Encrypted file**: taken straight from the GD-ROM/CHD without the PIC decryption. The size may match but the hashes do not.
- **Another version**: other Naomi discs of CvS2 (e.g. GDL-0008) carry the same header, so the menu's header check passes, but only GDL-0007A is supported. Dreamcast and PS2 images do not work.
- **FTP in ASCII mode** or a cut transfer: the size changes. Use binary mode.
- **Name and place**: exactly `SNKGD_SL.BIN` (on the HDD upper/lower case matters). The app takes the **first** one it finds, in this order: `/dev_usb000/`, `/dev_usb001/`, `/dev_hdd0/game/CVS2NAT01/USRDIR/`, `/dev_hdd0/tmp/`, `/dev_hdd0/`. An old copy on a plugged-in USB drive wins over a good one on the HDD.
- **Logs**: `/dev_hdd0/tmp/cvs2_rsx.txt` (line `imagen: ...` says which file and how many bytes) and `USRDIR/launcher.txt`. Attach both when you report a problem.

## Known issues

- Training mode and the 3D models on the RSX have been tested on one console and a few stages only.
- Pressing the **PS button** in the start menu can still make the XMB flicker.
- Stages without textures (reported in Aomori and London on older builds): fix not confirmed on hardware.

## Files

| file | what it is |
|---|---|
| `cvs2_arcade.pkg` | the installable package (launcher + game build 73). No game data inside |
| `game_full.bin` | the whole game build, to update an existing install by FTP (rename to `patch.bin`) |
| `SHA256SUMS` | checksums of the two files above |

```
de334ec76e16d0fb14570406f2423d2c8b3e75e63463df527d83a0afe71f9f2b  cvs2_arcade.pkg
abe39dc88472c464f033ec11984d39573eeabb4c37cc62ca66c9fe3e5970b189  game_full.bin
```

## License and source

AGPL-3.0. The game code is gibletto's decompilation, [gibletto/cvs2-naomi-dc](https://github.com/gibletto/cvs2-naomi-dc) at commit `a805a676f18d33135a68c74daef7ce24de09a479` ("Capcom vs. SNK 2 0.3"), also AGPL-3.0. The corresponding source of this release is this repository at the tag `ps3-v0.4-exp` plus that commit (`scripts/setup_naomi.sh` fetches it and applies `ps3/naomi/upstream.patch`). Third parties and credits: `THIRD_PARTY.md`.

Port by **Tortita / ONTortita**. Inspiration: **Rukus**.
