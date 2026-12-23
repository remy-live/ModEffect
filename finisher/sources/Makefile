# Finisher pour le MOD Dwarf — la fin de chaîne : deux voies (A, B), six routages, une page dessinée.
#
#   make            le bundle (aarch64), vérifié : ports, ABI, étiquette de build
#   make check      le descripteur contre le source, sans compiler
#   make test       les tests, sur cette machine, sous les sanitizers
#   make archive    finisher.tar.gz, prêt pour le Dwarf
#
# Le descripteur (finisher.ttl) et l'interface web (modgui/) sont ceux du build installé sur le Dwarf le
# 2026-12-23 (Finisher BUILD14) : ils sont la référence, le source est écrit pour eux.

BUILD   = 15
CROSS   = aarch64-linux-gnu-gcc
# -Wno-format-truncation : un mot coupé à la largeur de sa case, c'est ce qu'on veut.
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation \
          -Wno-stringop-truncation -Werror -Isrc \
          -DBUILD_TAG='"FINISHER_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)"'
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/finisher.c
HDR     = $(wildcard src/*.h)
B       = finisher.lv2

all: check $(B)/finisher.so

$(B)/finisher.so: $(SRC) $(HDR) Makefile
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ FINISHER_BUILD

check:
	@python3 tools/check_ports.py $(B)/finisher.ttl
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -Wno-stringop-truncation -Werror -Isrc -Itest -o test/out/test_finisher test/test_finisher.c -lm
	@test/out/test_finisher

archive: all
	tar czf finisher.tar.gz $(B)
	@tar tzf finisher.tar.gz

clean:
	rm -rf $(B)/finisher.so test/out finisher.tar.gz

.PHONY: all check test archive clean
