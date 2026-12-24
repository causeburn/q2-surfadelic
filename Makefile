# make            the Q2 package, dist/q2-surfadelic.zip      (run tools/sysroot.sh once first)
# make check      the PC build against the mockup, then the package's layout if CHECK_APP is set
SYSROOT ?= $(HOME)/.cache/q2/surfadelic-sysroot
CC ?= cc
Q2_CC ?= clang
Q2_LD ?= ld.lld
B ?= build
WARN = -Wall -Wextra -Werror
Q2_FLAGS = --target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -nostdinc \
	-isystem $(shell $(Q2_CC) -print-resource-dir)/include -isystem /usr/mipsel-linux-gnu/include -isystem $(SYSROOT)/include
Q2_LDFLAGS = -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 \
	-z noexecstack --hash-style=sysv --build-id=none -s
GAME = sim draw scene ui synth
OBJ = $(patsubst %,$(B)/q2/%.o,$(GAME) audio main crt-q2 art)
CARD = $(B)/card/.surfadelic
LIB = $(SYSROOT)/lib

all: dist/q2-surfadelic.zip
$(B)/q2/%.o: src/%.c $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(Q2_CC) $(Q2_FLAGS) -O3 -ffast-math -fno-finite-math-only $(WARN) -std=gnu11 -c $< -o $@
$(B)/q2/art.o: src/art.S assets/art.bin
	@mkdir -p $(@D)
	$(Q2_CC) $(Q2_FLAGS) -c $< -o $@
$(CARD)/q2-surfadelic: $(OBJ)
	@mkdir -p $(@D)
	$(Q2_LD) $(Q2_LDFLAGS) -o $@ $^ $(LIB)/libc.so.6 $(LIB)/libm.so.6 $(LIB)/libpthread.so.0 \
		$(firstword $(wildcard $(LIB)/libasound.so.2 $(SYSROOT)/usr/lib/libasound.so.2)) $(LIB)/libgcc_s.so.1 $(LIB)/ld-linux-mipsn8.so.1
dist/q2-surfadelic.zip: $(CARD)/q2-surfadelic q2app assets/music.mp3 LICENSE $(wildcard assets/icon*.png) assets/pane.png
	cp q2app assets/music.mp3 assets/icon.png assets/icon-40.png assets/pane.png $(CARD)/
	cp LICENSE $(CARD)/LICENSE.txt
	@mkdir -p dist && rm -f $@
	cd $(B)/card && zip -q -X -r $(abspath $@) .surfadelic
$(B)/host: tests/host.c $(patsubst %,src/%.c,$(GAME)) src/art.S assets/art.bin $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(CC) -std=gnu11 -O2 $(WARN) $(HOST_FLAGS) -o $@ tests/host.c $(patsubst %,src/%.c,$(GAME)) src/art.S -lm
check: $(B)/host
	node tests/compare.mjs $(B)/host $(B)
	$(if $(CHECK_APP),python3 $(CHECK_APP) q2-surfadelic dist/q2-surfadelic.zip)
# the pretend panel for tests/play.py
shim: $(B)/shim.so
$(B)/shim.so: tests/shim.c
	@mkdir -p $(@D)
	$(Q2_CC) $(Q2_FLAGS) -O2 -fPIC -c $< -o $(B)/shim.o
	$(Q2_LD) -m elf32ltsmip -shared --hash-style=sysv -z noexecstack -o $@ $(B)/shim.o $(LIB)/libc.so.6 $(LIB)/libdl.so.2
clean:
	rm -rf $(B)
.PHONY: all check shim clean
