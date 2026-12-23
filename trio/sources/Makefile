# TRIO ECRAN for the MOD Dwarf — percussion at the foot four ways (hit, sequencer,
# rhythms, favourites), one drawn screen.
#
#   make            the bundle (aarch64), checked: ports, ABI, build tag
#   make check      the descriptor against the source, without building
#   make test       unit tests, on this machine
#   make archive    trio-ecran.tar.gz, ready for the Dwarf
#
# The descriptor (trio.ttl) and the web interface (modgui/) are those of the build
# installed on the Dwarf on 2026-12-23 (TRIO ECRAN BUILD47): they are the reference,
# the source is written to them. The scripts that used to generate them (build 38)
# are in ancien-b38/, for the record: they do not make the descriptor of today.

CROSS   = aarch64-linux-gnu-gcc
# -Wno-format-truncation: a word cut to the width of its field is what is wanted.
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation \
          -Wno-stringop-truncation -Werror -Isrc
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/trio.c
HDR     = $(wildcard src/*.h src/lv2/*.h)
B       = trio-ecran.lv2

all: check $(B)/trio.so

$(B)/trio.so: $(SRC) $(HDR)
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ TRIOECRAN_BUILD

check:
	@python3 tools/check_ports.py $(B)/trio.ttl
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -Wno-stringop-truncation -Werror -Isrc -Itest -o test/out/test_trio test/test_trio.c
	@test/out/test_trio

archive: all
	tar czf trio-ecran.tar.gz $(B)
	@tar tzf trio-ecran.tar.gz

clean:
	rm -rf $(B)/trio.so test/out trio-ecran.tar.gz

.PHONY: all check test archive clean
