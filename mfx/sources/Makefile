# MFX Screen and MFX Acoustic Screen for the MOD Dwarf — one source, two bundles.
#
#   make            both bundles (aarch64), each checked: ports, ABI, build tag
#   make check      the descriptors against the source, without building
#   make test       unit tests, on this machine
#   make archives   mfx-screen.tar.gz and mfx-acoustic-screen.tar.gz, ready for the Dwarf
#
# The descriptors (.ttl) and the web interfaces (modgui/) of the two bundles are
# those of the builds installed on the Dwarf on 2026-12-23 (MFX BUILD77, MFX
# Acoustic BUILD32): they are the reference, the source is written to them.

CROSS   = aarch64-linux-gnu-gcc
# -Wno-format-truncation: the firmware's label and value fields are 8 and 12
# characters wide; snprintf cutting a word to its field is what is wanted.
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation \
          -Wno-stringop-truncation -Werror -Isrc
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/mfx.c src/tuner_core.c src/tuner_screen.c
HDR     = $(wildcard src/*.h) $(wildcard src/*.inc)

E = mfx-screen.lv2
A = mfx-acoustic-screen.lv2

all: check $(E)/mfx-screen.so $(A)/mfx-acoustic-screen.so

$(E)/mfx-screen.so: $(SRC) $(HDR)
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ MFX_BUILD

$(A)/mfx-acoustic-screen.so: $(SRC) $(HDR)
	$(CROSS) $(CFLAGS) -DMFX_ACOUSTIC $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ MFXA_BUILD

src/mfx-icons.h: tools/make_icons.py $(wildcard tools/icons/*.pbm)
	python3 tools/make_icons.py

check:
	@python3 tools/check_ports.py $(E)/mfx-screen.ttl $(A)/mfx-acoustic-screen.ttl

test:
	@mkdir -p test/out
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -Isrc -o test/out/test_ui test/test_ui.c
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -Isrc -o test/out/test_tuner_screen test/test_tuner_screen.c src/tuner_screen.c
	@test/out/test_ui && test/out/test_tuner_screen

archives: all
	cp src/LICENSE-SPLICE $(E)/ && cp src/LICENSE-SPLICE $(A)/
	tar czf mfx-screen.tar.gz $(E)
	tar czf mfx-acoustic-screen.tar.gz $(A)
	@tar tzf mfx-screen.tar.gz | head -20

clean:
	rm -rf $(E)/mfx-screen.so $(A)/mfx-acoustic-screen.so test/out mfx-screen.tar.gz mfx-acoustic-screen.tar.gz

.PHONY: all check test archives clean
