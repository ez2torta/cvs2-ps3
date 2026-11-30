# Contributing / Contribuir

Issues and pull requests are welcome. The maintainer (Tortita) looks at them when time allows, so replies can be slow.
Issues y pull requests son bienvenidos; el mantenedor los revisa cuando tiene tiempo, así que la respuesta puede tardar.

## Before you open a PR / Antes de abrir un PR

1. Build it: `scripts/setup_naomi.sh`, then `scripts/release.sh` (see `docs/BUILD.md`, in Spanish; the README has the short version). / Compílalo así.
2. If you change the controls or the menu, run the PC tests: `tests/input_test.c`, `tests/menu_shot.c` (`docs/BUILD.md`).
3. If it touches the game's speed or graphics, test it on a real PS3 and say which stage, the video output and what `cvs2_rsx.txt` shows (fps, "juego" ms).
4. Keep a PR to one thing. Say what it changes and how you checked it.

## Rules / Reglas

- **Never add game data**: no ROMs, no disc images, no Capcom/SNK art. PRs that include them are closed.
- Code is AGPL-3.0; by sending a PR you agree to license it that way. Changes to gibletto's code go in `ps3/naomi/upstream.patch`, not in a copy of his tree.
- Comments in the code are in English; the docs are mostly Spanish. Either language is fine in issues and PRs.

## Reporting a bug / Reportar un fallo

Use the issue template. The most useful thing is `cvs2_rsx.txt` from `/dev_hdd0/game/CVS2NAT01/USRDIR/` (turn on *Depuración* in the Advanced options first for the detailed log), and `launcher.txt` if the game doesn't start.
