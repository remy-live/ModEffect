# Balance for the MOD Dwarf — a page of level meters for a sub-page: three lanes, no footswitch.
#
#   make            the bundle (aarch64), checked: ports, shared headers, ABI, build tag
#   make check      the descriptor against the source, without compiling
#   make test       the tests, on this machine, under the sanitizers
#   make archive    balance.tar.gz, ready for the Dwarf

BUILD   = 1
CROSS   = aarch64-linux-gnu-gcc
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Werror -Isrc \
          -DBUILD_TAG='"BALANCE_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)"'
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/balance.c
HDR     = $(wildcard src/*.h)
B       = balance.lv2

all: check $(B)/balance.so

$(B)/balance.so: $(SRC) $(HDR) Makefile
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ BALANCE_BUILD

check:
	@python3 tools/check_ports.py $(B)/balance.ttl $(SRC)
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -Werror -Isrc -Itest -o test/out/test_balance test/test_balance.c -lm
	@test/out/test_balance

archive: all
	COPYFILE_DISABLE=1 tar czf balance.tar.gz --owner=0 --group=0 $(B)
	@tar tzf balance.tar.gz

clean:
	rm -rf $(B)/balance.so test/out balance.tar.gz

.PHONY: all check test archive clean
