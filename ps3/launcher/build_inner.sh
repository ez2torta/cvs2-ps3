#!/bin/sh
# inside the ps3dev container: the launcher's EBOOT and its pkg (with build/release/game_full.bin)
set -e
P=/usr/local/ps3dev; export PS3DEV=$P
R=/src/build/release; L=/src/ps3/launcher
mkdir -p $R/lpkg/USRDIR /src/build/launcher && cd /src/build/launcher
$P/ppu/bin/ppu-gcc -std=gnu99 -O2 -mcpu=cell -mhard-float -I$P/ppu/include -I$L $L/launcher.c $L/zstddeclib.c -L$P/ppu/lib -lsysutil -lrt -lm -o launcher.elf
$P/bin/sprxlinker launcher.elf
rm -rf $R/lpkg && mkdir -p $R/lpkg/USRDIR
$P/bin/make_self_npdrm launcher.elf $R/lpkg/USRDIR/EBOOT.BIN UP0001-CVS2NAT01_00-0000000000000000 >/dev/null
cp $R/game_full.bin $R/lpkg/USRDIR/game_full.bin
$P/bin/sfo --title 'CvS2 Naomi Arcade JP' --appid CVS2NAT01 -f $P/bin/sfo.xml $R/lpkg/PARAM.SFO
cp $L/assets/ICON0.PNG $R/lpkg/ICON0.PNG
cp $L/assets/PIC1.PNG $R/lpkg/PIC1.PNG
$P/bin/pkg --contentid UP0001-CVS2NAT01_00-0000000000000000 $R/lpkg/ $R/cvs2_arcade.pkg >/dev/null
ls -la $R/cvs2_arcade.pkg
