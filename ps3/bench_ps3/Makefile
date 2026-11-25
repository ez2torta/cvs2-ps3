# Benchmark PS3 de la compuerta 1.8. Compilar dentro de ps3dev-latest:
#   scripts/dk make -C ps3/bench_ps3 -j4
#   scripts/dk make -C ps3/bench_ps3 self
.DEFAULT_GOAL := all
ROOT := ../..
PS3DEV ?= /usr/local/ps3dev
CC := $(PS3DEV)/ppu/bin/ppu-gcc
SPRXLINK := $(PS3DEV)/bin/sprxlinker
FSELF := $(PS3DEV)/bin/fself
MAKE_SELF_NPDRM := $(PS3DEV)/bin/make_self_npdrm
SFO := $(PS3DEV)/bin/sfo
PKG := $(PS3DEV)/bin/pkg
# GAME=1: version jugable (GS por software + video RSX + mando) con el mismo
# TITLE_ID, para reutilizar los datos ya copiados al USRDIR.
GAME ?= 0
ifeq ($(GAME),1)
TITLE := CvS2 PS3
OUT := $(ROOT)/build/ps3_game
else
TITLE := CvS2 PS3 Bench
OUT := $(ROOT)/build/ps3_bench
endif
# Icono propio si existe; si no, el generico del SDK
BENCH_ICON := $(if $(wildcard $(ROOT)/ps3/bench_ps3/ICON0.png),$(ROOT)/ps3/bench_ps3/ICON0.png,$(PS3DEV)/bin/ICON0.PNG)
TITLE_ID := CVS2BEN01
CONTENT_ID := UP0001-$(TITLE_ID)_00-0000000000000000

CFLAGS := $(EXTRA_CFLAGS) -O2 -mcpu=cell -mhard-float -mno-altivec -fno-strict-aliasing \
          -Wall -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
          -Wno-unused-but-set-variable -Wno-missing-field-initializers \
          -I$(ROOT) -I$(ROOT)/build/emit_c/include -I$(PS3DEV)/ppu/include -I$(PS3DEV)/portlibs/ppu/include -I$(ROOT)/include \
          -I$(ROOT)/plat/ps3 -I$(ROOT)/ps3/bench_ps3 -I$(ROOT)/ps3/vu1bench -I$(ROOT)/build/vu1bench \
          $(if $(filter 1,$(GAME)),-DCVS2_GS_ON -DCVS2_GAME -DCVS2_GS_RSX -I$(OUT)/shaders,) -DCVS2_HW_PAGE -DGUEST_RAM=0x08000000u -DHW_SIZE=0x200000u
LDFLAGS := -Wl,--no-multi-toc -L$(PS3DEV)/ppu/lib
LIBS := $(if $(filter 1,$(GAME)),-lrsx -lgcm_sys -lio ,)-laudio -lsysmodule -lsysutil -lrt -lm

GEN := $(ROOT)/build/emit_c/src
SRC := $(wildcard $(GEN)/fn_*.c) $(GEN)/dispatch.c $(GEN)/hle.c $(GEN)/runtime.c \
       $(ROOT)/plat/ps3/plat.c $(ROOT)/plat/dma.c $(ROOT)/plat/adxf.c $(ROOT)/plat/pad.c $(ROOT)/plat/cd.c $(ROOT)/plat/flnative.c $(ROOT)/plat/gs_soft.c $(ROOT)/plat/gs_hle.c $(ROOT)/plat/snd.c $(ROOT)/plat/snd_hle.c \
       $(if $(filter 1,$(GAME)),$(ROOT)/ps3/bench_ps3/game_main.c $(ROOT)/plat/ps3/rsx_front.c $(ROOT)/plat/ps3/gs_rsx.c,$(ROOT)/ps3/bench_ps3/main.c) \
       $(ROOT)/build/vu1bench/vu1.c $(ROOT)/build/vu1bench/stubs.c $(ROOT)/ps3/vu1bench/run.c
# El codigo generado del guest no depende de GAME: se reutilizan los .o del
# bench (build/ps3_bench/obj) para no recompilar 200 ficheros.
GENSRC := $(wildcard $(GEN)/fn_*.c) $(GEN)/dispatch.c $(GEN)/hle.c $(GEN)/runtime.c
OTHSRC := $(filter-out $(GENSRC),$(SRC))
OBJ := $(patsubst $(ROOT)/%.c,$(ROOT)/build/ps3_bench/obj/%.o,$(GENSRC)) \
       $(patsubst $(ROOT)/%.c,$(OUT)/obj/%.o,$(OTHSRC)) \
       $(ROOT)/build/ps3_bench/guest.o
ELF := $(OUT)/$(if $(filter 1,$(GAME)),game.elf,bench.elf)

# shaders del backend RSX (ensamblador NV40 -> cgcomp -> cabecera C)
ifeq ($(GAME),1)
SHDDIR := $(ROOT)/plat/ps3/shaders
SHD := $(OUT)/shaders
SHDH := $(SHD)/gs_vp.h $(patsubst %,$(SHD)/fp_%.h,flat mod_tcc mod_notcc dec_tcc dec_notcc)
$(SHD)/%.vpo: $(SHDDIR)/%.asm
	@mkdir -p $(SHD); $(PS3DEV)/bin/cgcomp -a -v $< $@
$(SHD)/%.fpo: $(SHDDIR)/%.asm
	@mkdir -p $(SHD); $(PS3DEV)/bin/cgcomp -a -f $< $@
$(SHD)/gs_vp.h: $(SHD)/gs_vp.vpo
	python3 $(ROOT)/ps3/rsxtest/bin2h.py $< gs_vp_vpo > $@
$(SHD)/fp_%.h: $(SHD)/fp_%.fpo
	python3 $(ROOT)/ps3/rsxtest/bin2h.py $< fp_$*_fpo > $@
$(OUT)/obj/plat/ps3/gs_rsx.o: $(SHDH)
endif

.PHONY: all self pkg probe clean
all: $(ELF)

$(ROOT)/build/ps3_bench/obj/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	@echo "CC $<"
	@$(CC) $(CFLAGS) -c $< -o $@

ifneq ($(OUT),$(ROOT)/build/ps3_bench)
$(OUT)/obj/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	@echo "CC $<"
	@$(CC) $(CFLAGS) -c $< -o $@
endif

$(ROOT)/build/ps3_bench/guest.o: $(ROOT)/build/ps3_bench/guest.S
	@mkdir -p $(dir $@)
	@echo "AS $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJ)
	@echo "LD $@"
	@$(CC) $(LDFLAGS) $(OBJ) $(LIBS) -o $@

self: $(ELF)
	$(SPRXLINK) $(ELF)
	$(FSELF) $(ELF) $(OUT)/EBOOT.BIN
	@ls -lh $(OUT)/EBOOT.BIN

pkg: $(ELF)
	$(SPRXLINK) $(ELF)
	@rm -rf $(OUT)/pkg
	@mkdir -p $(OUT)/pkg/USRDIR
	$(MAKE_SELF_NPDRM) $(ELF) $(OUT)/pkg/USRDIR/EBOOT.BIN $(CONTENT_ID)
	$(FSELF) $(ELF) $(OUT)/pkg/USRDIR/RELOAD.SELF
	$(SFO) --title "$(TITLE)" --appid "$(TITLE_ID)" -f $(PS3DEV)/bin/sfo.xml $(OUT)/pkg/PARAM.SFO
	@cp $(BENCH_ICON) $(OUT)/pkg/ICON0.PNG
	$(PKG) --contentid $(CONTENT_ID) $(OUT)/pkg/ $(OUT)/$(if $(filter 1,$(GAME)),cvs2_ps3.pkg,cvs2_bench.pkg)
	@ls -lh $(OUT)/$(if $(filter 1,$(GAME)),cvs2_ps3.pkg,cvs2_bench.pkg)

PROBE_ELF := $(ROOT)/build/ps3_bench/probe.elf
probe: $(PROBE_ELF)

$(PROBE_ELF): $(ROOT)/ps3/bench_ps3/probe.c
	@mkdir -p $(ROOT)/build/ps3_bench
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS) -lsysmodule -lsysutil -lrt -lm

probe-pkg: $(PROBE_ELF)
	$(SPRXLINK) $(PROBE_ELF)
	@rm -rf $(ROOT)/build/ps3_bench/probe_pkg
	@mkdir -p $(ROOT)/build/ps3_bench/probe_pkg/USRDIR
	$(MAKE_SELF_NPDRM) $(PROBE_ELF) $(ROOT)/build/ps3_bench/probe_pkg/USRDIR/EBOOT.BIN UP0001-CVS2PRO01_00-0000000000000000
	$(FSELF) $(PROBE_ELF) $(ROOT)/build/ps3_bench/probe_pkg/USRDIR/RELOAD.SELF
	$(SFO) --title "CvS2 Probe" --appid "CVS2PRO01" -f $(PS3DEV)/bin/sfo.xml $(ROOT)/build/ps3_bench/probe_pkg/PARAM.SFO
	@cp $(PS3DEV)/bin/ICON0.PNG $(ROOT)/build/ps3_bench/probe_pkg/ICON0.PNG
	$(PKG) --contentid UP0001-CVS2PRO01_00-0000000000000000 $(ROOT)/build/ps3_bench/probe_pkg/ $(ROOT)/build/ps3_bench/cvs2_probe.pkg
	@ls -lh $(ROOT)/build/ps3_bench/cvs2_probe.pkg

clean:
	rm -rf $(ROOT)/build/ps3_bench
