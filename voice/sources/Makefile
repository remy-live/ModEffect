# Voice Screen for the MOD Dwarf — the voice strip and its effects, two drawn pages.
#
#   make            the bundle (aarch64), checked: ports, ABI, build tag
#   make check      the descriptors against the source, without building
#   make test       unit tests, on this machine
#   make archive    voice-screen.tar.gz, ready for the Dwarf
#
# The descriptors (.ttl), the presets and the web interface (modgui/) are those
# of the build installed on the Dwarf on 2026-12-23 (Voice Screen BUILD21): they
# are the reference, the source is written to them.

CROSS   = aarch64-linux-gnu-gcc
# -Wno-format-truncation: a word cut to the width of its field is what is wanted.
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation \
          -Wno-stringop-truncation -Werror -Isrc
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/voice.c
HDR     = $(wildcard src/*.h)
B       = voice-screen.lv2

all: check $(B)/voice-screen.so

$(B)/voice-screen.so: $(SRC) $(HDR)
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ VOICESCREEN_BUILD

check:
	@python3 tools/check_ports.py $(B)/voice-screen.ttl $(B)/voice-screen_stereo.ttl
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -Isrc -Itest -o test/out/test_kit test/test_kit.c
	@test/out/test_kit

archive: all
	tar czf voice-screen.tar.gz $(B)
	@tar tzf voice-screen.tar.gz

clean:
	rm -rf $(B)/voice-screen.so test/out voice-screen.tar.gz

.PHONY: all check test archive clean
