#!/bin/sh
# Builds the PS3 app and makes what is sent to the console. Run from the repo root.
#   scripts/release.sh            a new build: build/release/patch.bin (a small delta from the last release)
#   scripts/release.sh --pkg      also build/release/cvs2_arcade.pkg (the launcher + the whole game; install it once)
# Sent by FTP to /dev_hdd0/game/CVS2NAT01/USRDIR/ (or a USB stick's /cvs2/): patch.bin. The launcher applies it at the
# next start and deletes it. Logs and captures of the game are in the same folder.
set -e
R=build/release; mkdir -p $R/history
export DK_IMAGE=${DK_IMAGE:-mayo2853/ps3dev-latest:latest}
scripts/build_wasm_app_ps3.sh >/dev/null
N=$(( $(cat $R/counter 2>/dev/null || echo 0) + 1 ))
S=$R/history/$(printf %03d $N).self
cp build/gib/pkgg/USRDIR/RELOAD.SELF $S
echo $N > $R/counter
python3 tools/mkpatch.py full $S $R/game_full.bin
PREV=$R/history/$(printf %03d $((N-1))).self
rm -f $R/patch.bin
if [ -f $PREV ]; then python3 tools/mkpatch.py delta $PREV $S $R/patch.bin; fi
if [ "$1" = "--pkg" ] || [ ! -f $R/cvs2_arcade.pkg ]; then scripts/dk sh /src/ps3/launcher/build_inner.sh; fi
echo "release $N ready in $R/"
