# Stage Whammy for the MOD Dwarf — a pitch bend under the foot: seven buttons, two engines, a drawn page.
#
#   make            the bundle (aarch64), checked: ports, shared headers, web page, ABI, build tag
#   make check      the descriptor and the web page against the source, without compiling
#   make test       the tests, on this machine, under the sanitizers
#   make archive    stage-whammy.tar.gz, ready for the Dwarf
#
# The descriptor (whammy.ttl) and the web page (modgui/) are those of the build installed on the Dwarf on
# 2026-12-23 (Stage Whammy BUILD20): they are the reference, the source is written for them.

BUILD   = 21
CROSS   = aarch64-linux-gnu-gcc
# no -lm: sqrt, floor and ceil become instructions; everything else is written out (poly.h has its own exp)
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Werror -Isrc \
          -DBUILD_TAG='"STAGE_WHAMMY_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)"'
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/whammy.c
HDR     = $(wildcard src/*.h)
B       = stage-whammy.lv2
TESTCC  = gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter \
          -Wno-unused-function -Wno-format-truncation -Werror -Isrc

all: check $(B)/whammy.so

$(B)/whammy.so: $(SRC) $(HDR) Makefile
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ STAGE_WHAMMY_BUILD

check:
	@python3 tools/check_ports.py $(B)/whammy.ttl
	@tools/check_shared.sh
	@python3 tools/check_gui.py | tail -1
	@grep -q '>B$(BUILD)<' $(B)/modgui/icon.html || { echo "the web icon does not say B$(BUILD)"; exit 1; }

test:
	@mkdir -p test/out
	$(TESTCC) -o test/out/test_bench test/test_bench.c $(SRC) -lm
	@test/out/test_bench

archive: all
	tar czf stage-whammy.tar.gz --exclude='*.pkl' $(B)
	@tar tzf stage-whammy.tar.gz

clean:
	rm -rf $(B)/whammy.so test/out stage-whammy.tar.gz

.PHONY: all check test archive clean
