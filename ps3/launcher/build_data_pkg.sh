#!/bin/sh
# inside the ps3dev container: a PRIVATE pkg = the launcher pkg + your own SNKGD_SL.BIN in USRDIR (for your own consoles).
# Never publish its output: it contains the game. Needs build/release/lpkg (run build_inner.sh first) and arcade/SNKGD_SL.BIN.
set -e
P=/usr/local/ps3dev; export PS3DEV=$P
R=/src/build/release
rm -rf $R/dpkg && cp -r $R/lpkg $R/dpkg
cp /src/arcade/SNKGD_SL.BIN $R/dpkg/USRDIR/SNKGD_SL.BIN
$P/bin/pkg --contentid UP0001-CVS2NAT01_00-0000000000000000 $R/dpkg/ $R/PRIVADO_cvs2_arcade_con_juego.pkg >/dev/null
rm -rf $R/dpkg
ls -la $R/PRIVADO_cvs2_arcade_con_juego.pkg
