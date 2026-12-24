# Anti-Larsen for the MOD Dwarf — a feedback catcher for a sub-page: two lanes, no footswitch.
#
#   make            the bundle (aarch64), checked: ports, shared headers, ABI, build tag
#   make check      the descriptor against the source, without compiling
#   make test       the tests, on this machine, under the sanitizers
#   make archive    antilarsen.tar.gz, ready for the Dwarf

BUILD   = 1
CROSS   = aarch64-linux-gnu-gcc
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Werror -Isrc \
          -DBUILD_TAG='"ANTILARSEN_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)"'
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/antilarsen.c
HDR     = $(wildcard src/*.h)
B       = antilarsen.lv2

all: check $(B)/antilarsen.so

$(B)/antilarsen.so: $(SRC) $(HDR) Makefile
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ ANTILARSEN_BUILD

check:
	@python3 tools/check_ports.py $(B)/antilarsen.ttl $(SRC)
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -Werror -Isrc -Itest -o test/out/test_antilarsen test/test_antilarsen.c -lm
	@test/out/test_antilarsen

archive: all
	COPYFILE_DISABLE=1 tar czf antilarsen.tar.gz --owner=0 --group=0 $(B)
	@tar tzf antilarsen.tar.gz

clean:
	rm -rf $(B)/antilarsen.so test/out antilarsen.tar.gz

.PHONY: all check test archive clean
