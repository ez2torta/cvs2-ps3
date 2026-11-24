# Benchmark PS3 de la compuerta 1.8. Compilar dentro de ps3dev-latest:
#   scripts/dk make -C ps3/bench_ps3 -j4
#   scripts/dk make -C ps3/bench_ps3 self
ROOT := ../..
PS3DEV ?= /usr/local/ps3dev
CC := $(PS3DEV)/ppu/bin/ppu-gcc
SPRXLINK := $(PS3DEV)/bin/sprxlinker
FSELF := $(PS3DEV)/bin/fself
MAKE_SELF_NPDRM := $(PS3DEV)/bin/make_self_npdrm
SFO := $(PS3DEV)/bin/sfo
PKG := $(PS3DEV)/bin/pkg
TITLE := CvS2 PS3 Bench
# Icono propio si existe; si no, el generico del SDK
BENCH_ICON := $(if $(wildcard $(ROOT)/ps3/bench_ps3/ICON0.png),$(ROOT)/ps3/bench_ps3/ICON0.png,$(PS3DEV)/bin/ICON0.PNG)
TITLE_ID := CVS2BEN01
CONTENT_ID := UP0001-$(TITLE_ID)_00-0000000000000000

CFLAGS := $(EXTRA_CFLAGS) -O2 -mcpu=cell -mhard-float -mno-altivec -fno-strict-aliasing \
          -Wall -Wno-unused-variable -Wno-unused-label -Wno-unused-function \
          -Wno-unused-but-set-variable -Wno-missing-field-initializers \
          -I$(ROOT) -I$(ROOT)/build/emit_c/include -I$(PS3DEV)/ppu/include -I$(PS3DEV)/portlibs/ppu/include -I$(ROOT)/include \
          -I$(ROOT)/plat/ps3 -I$(ROOT)/ps3/bench_ps3 -I$(ROOT)/ps3/vu1bench -I$(ROOT)/build/vu1bench \
          -DCVS2_HW_PAGE -DGUEST_RAM=0x08000000u -DHW_SIZE=0x200000u
LDFLAGS := -Wl,--no-multi-toc -L$(PS3DEV)/ppu/lib
LIBS := -lsysmodule -lsysutil -lrt -lm

GEN := $(ROOT)/build/emit_c/src
SRC := $(wildcard $(GEN)/fn_*.c) $(GEN)/dispatch.c $(GEN)/hle.c $(GEN)/runtime.c \
       $(ROOT)/plat/ps3/plat.c $(ROOT)/plat/dma.c $(ROOT)/plat/adxf.c $(ROOT)/plat/pad.c $(ROOT)/plat/cd.c $(ROOT)/plat/flnative.c $(ROOT)/plat/gs_soft.c $(ROOT)/plat/gs_hle.c \
       $(ROOT)/ps3/bench_ps3/main.c \
       $(ROOT)/build/vu1bench/vu1.c $(ROOT)/build/vu1bench/stubs.c $(ROOT)/ps3/vu1bench/run.c
OBJ := $(patsubst $(ROOT)/%.c,$(ROOT)/build/ps3_bench/obj/%.o,$(SRC)) \
       $(ROOT)/build/ps3_bench/guest.o
ELF := $(ROOT)/build/ps3_bench/bench.elf

.PHONY: all self pkg probe clean
all: $(ELF)

$(ROOT)/build/ps3_bench/obj/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	@echo "CC $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(ROOT)/build/ps3_bench/guest.o: $(ROOT)/build/ps3_bench/guest.S
	@mkdir -p $(dir $@)
	@echo "AS $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJ)
	@echo "LD $@"
	@$(CC) $(LDFLAGS) $(OBJ) $(LIBS) -o $@

self: $(ELF)
	$(SPRXLINK) $(ELF)
	$(FSELF) $(ELF) $(ROOT)/build/ps3_bench/EBOOT.BIN
	@ls -lh $(ROOT)/build/ps3_bench/EBOOT.BIN

pkg: $(ELF)
	$(SPRXLINK) $(ELF)
	@rm -rf $(ROOT)/build/ps3_bench/pkg
	@mkdir -p $(ROOT)/build/ps3_bench/pkg/USRDIR
	$(MAKE_SELF_NPDRM) $(ELF) $(ROOT)/build/ps3_bench/pkg/USRDIR/EBOOT.BIN $(CONTENT_ID)
	$(FSELF) $(ELF) $(ROOT)/build/ps3_bench/pkg/USRDIR/RELOAD.SELF
	$(SFO) --title "$(TITLE)" --appid "$(TITLE_ID)" -f $(PS3DEV)/bin/sfo.xml $(ROOT)/build/ps3_bench/pkg/PARAM.SFO
	@cp $(BENCH_ICON) $(ROOT)/build/ps3_bench/pkg/ICON0.PNG
	$(PKG) --contentid $(CONTENT_ID) $(ROOT)/build/ps3_bench/pkg/ $(ROOT)/build/ps3_bench/cvs2_bench.pkg
	@ls -lh $(ROOT)/build/ps3_bench/cvs2_bench.pkg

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
