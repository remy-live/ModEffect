# MFX — build for the MOD Dwarf (aarch64) and a native test bench.
CROSS   = aarch64-linux-gnu-gcc
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Isrc
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s

BUNDLE  = mfx.lv2
SRC     = src/mfx.c src/tuner_core.c src/tuner_screen.c

all: $(BUNDLE)/mfx.so

$(BUNDLE)/mfx.so: $(SRC) src/lv2-hmi.h src/mfx-screen.h src/mfx-screen-types.h
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@grep -ao 'MFX_BUILD[0-9]*_AARCH64_[0-9]*' $@ || (echo "BUILD_TAG missing"; exit 1)
	@./check_abi.sh $@

native: test/mfx_native.so
test/mfx_native.so: $(SRC)
	gcc -std=c99 -O2 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Isrc -fno-math-errno -Wl,--no-undefined -o $@ $(SRC)

bench: test/bench
test/bench: test/bench.c $(SRC)
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wno-unused-parameter -Isrc -fno-math-errno -o $@ test/bench.c src/tuner_core.c src/tuner_screen.c -lm

scrbench: test/scrbench
test/scrbench: test/scrbench.c test/scrbench_head.inc $(SRC) src/mfx-screen.h src/mfx-screen-types.h
	gcc -std=c99 -D_POSIX_C_SOURCE=199309L -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wno-unused-parameter -Isrc -fno-math-errno -o $@ test/scrbench.c src/tuner_core.c src/tuner_screen.c -lm

gui:
	python3 tools/gen_preview.py
	python3 tools/gen_gui.py

archive: all gui
	rm -f mfx.tar.gz
	tar czf mfx.tar.gz $(BUNDLE)
	@tar tzf mfx.tar.gz

clean:
	rm -f $(BUNDLE)/mfx.so test/bench test/mfx_native.so mfx.tar.gz
# MFX Acoustic: the same source, compiled with -DMFX_ACOUSTIC, its descriptor
# generated from MFX's by tools/make_acoustic.py
ABUNDLE = mfx-acoustic.lv2
acoustic: $(ABUNDLE)/mfx-acoustic.so
$(ABUNDLE)/mfx-acoustic.so: $(SRC) src/lv2-hmi.h mfx.lv2/mfx.ttl tools/make_acoustic.py
	python3 tools/make_acoustic.py
	$(CROSS) $(CFLAGS) -DMFX_ACOUSTIC $(LDFLAGS) -o $@ $(SRC)
	@grep -ao 'MFXA_BUILD[0-9]*_AARCH64_[0-9]*' $@ || (echo "BUILD_TAG missing"; exit 1)
	@./check_abi.sh $@

acoustic-archive: acoustic
	cp mfx.lv2/modgui/screenshot.png mfx.lv2/modgui/thumbnail.png $(ABUNDLE)/modgui/
	MFX_FLAVOR=acoustic python3 tools/gen_gui.py
	rm -f mfx-acoustic.tar.gz
	tar czf mfx-acoustic.tar.gz $(ABUNDLE)
	@tar tzf mfx-acoustic.tar.gz

.PHONY: all native bench scrbench archive clean gui acoustic acoustic-archive

# the "screen" editions: same code, own URI/bundle/binary/CSS prefix, installed NEXT TO the old ones
screen: archive acoustic-archive
	MFX_SCREEN=1 python3 tools/gen_gui.py
	MFX_SCREEN=1 MFX_FLAVOR=acoustic python3 tools/gen_gui.py
	python3 tools/make_screen.py
	python3 tools/gen_gui.py
	MFX_FLAVOR=acoustic python3 tools/gen_gui.py
	$(CROSS) $(CFLAGS) -DMFX_SCREEN_ED -DMFX_URI='"http://remy-live.github.io/lv2/mfx-screen"' -DMFX_HELLO='"MFX SCR"' $(LDFLAGS) -o mfx-screen.lv2/mfx-screen.so $(SRC)
	$(CROSS) $(CFLAGS) -DMFX_ACOUSTIC -DMFX_SCREEN_ED -DMFX_URI='"http://remy-live.github.io/lv2/mfx-acoustic-screen"' -DMFX_HELLO='"MFXA SCR"' $(LDFLAGS) -o mfx-acoustic-screen.lv2/mfx-acoustic-screen.so $(SRC)
	@./check_abi.sh mfx-screen.lv2/mfx-screen.so
	@./check_abi.sh mfx-acoustic-screen.lv2/mfx-acoustic-screen.so
	@grep -ao 'remy-live.github.io/lv2/mfx-screen' mfx-screen.lv2/mfx-screen.so | head -1
	@grep -ao 'remy-live.github.io/lv2/mfx-acoustic-screen' mfx-acoustic-screen.lv2/mfx-acoustic-screen.so | head -1
	rm -f mfx-screen.tar.gz mfx-acoustic-screen.tar.gz
	tar czf mfx-screen.tar.gz mfx-screen.lv2
	tar czf mfx-acoustic-screen.tar.gz mfx-acoustic-screen.lv2
	@tar tzf mfx-screen.tar.gz; tar tzf mfx-acoustic-screen.tar.gz
.PHONY: screen
