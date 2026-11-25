# make -C ps3/rsxtest [pkg]  (dentro de ps3dev-latest, via scripts/dk)
ROOT := ../..
PS3DEV ?= /usr/local/ps3dev
CC := $(PS3DEV)/ppu/bin/ppu-gcc
OUT := $(ROOT)/build/rsxtest
CFLAGS := -O2 -mcpu=cell -mhard-float -Wall -I$(PS3DEV)/ppu/include -I$(PS3DEV)/portlibs/ppu/include -I$(OUT)
LIBS := -lrsx -lgcm_sys -lsysutil -lio -lsysmodule -lrt -lm
CONTENT_ID := UP0001-CVS2BEN01_00-0000000000000000

all: $(OUT)/rsxtest.elf
$(OUT)/%.vpo: %.asm
	@mkdir -p $(OUT); $(PS3DEV)/bin/cgcomp -a -v $< $@
$(OUT)/%.fpo: %.asm
	@mkdir -p $(OUT); $(PS3DEV)/bin/cgcomp -a -f $< $@
$(OUT)/tri_vp.h: $(OUT)/tri_vp.vpo
	python3 $(ROOT)/ps3/rsxtest/bin2h.py $< tri_vp_vpo > $@
$(OUT)/tri_fp.h: $(OUT)/tri_fp.fpo
	python3 $(ROOT)/ps3/rsxtest/bin2h.py $< tri_fp_fpo > $@
$(OUT)/tri_vp.vpo: tri_vp.asm
$(OUT)/tri_fp.fpo: tri_fp.asm
$(OUT)/rsxtest.elf: main.c $(OUT)/tri_vp.h $(OUT)/tri_fp.h
	$(CC) $(CFLAGS) main.c -o $@ -Wl,--no-multi-toc -L$(PS3DEV)/ppu/lib $(LIBS)
pkg: $(OUT)/rsxtest.elf
	$(PS3DEV)/bin/sprxlinker $<
	@rm -rf $(OUT)/pkg; mkdir -p $(OUT)/pkg/USRDIR
	$(PS3DEV)/bin/fself $< $(OUT)/pkg/USRDIR/RELOAD.SELF
	$(PS3DEV)/bin/make_self_npdrm $< $(OUT)/pkg/USRDIR/EBOOT.BIN $(CONTENT_ID)
	$(PS3DEV)/bin/sfo --title "RSX test" --appid "CVS2BEN01" -f $(PS3DEV)/bin/sfo.xml $(OUT)/pkg/PARAM.SFO
	cp $(PS3DEV)/bin/ICON0.PNG $(OUT)/pkg/ICON0.PNG
	$(PS3DEV)/bin/pkg --contentid $(CONTENT_ID) $(OUT)/pkg/ $(OUT)/rsxtest.pkg
