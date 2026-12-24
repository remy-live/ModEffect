# Finisher pour le MOD Dwarf — la fin de chaîne : deux voies (A, B), six routages, une page dessinée.
#
#   make            le bundle (aarch64), vérifié : ports, ABI, étiquette de build
#   make check      le descripteur contre le source, sans compiler
#   make test       les tests, sur cette machine, sous les sanitizers
#   make archive    finisher.tar.gz, prêt pour le Dwarf
#   make sub        Finisher Sub (build/finishersub.lv2, finishersub.tar.gz) : le même source sans les pieds,
#                   pour une sous-page ; son descripteur et sa page web sont fabriqués ici à partir de ceux de
#                   Finisher (mêmes ports), jamais recopiés à la main
#
# Le descripteur (finisher.ttl) et l'interface web (modgui/) sont ceux du build installé sur le Dwarf le
# 2026-12-23 (Finisher BUILD14) : ils sont la référence, le source est écrit pour eux.

BUILD   = 16
CROSS   = aarch64-linux-gnu-gcc
# -Wno-format-truncation : un mot coupé à la largeur de sa case, c'est ce qu'on veut.
CFLAGS  = -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
          -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation \
          -Wno-stringop-truncation -Werror -Isrc \
          -DBUILD_TAG='"$(TAG)_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)"'
TAG     = FINISHER
LDFLAGS = -Wl,--no-undefined -Wl,-O1 -s
SRC     = src/finisher.c
HDR     = $(wildcard src/*.h)
B       = finisher.lv2
SUB     = build/finishersub.lv2
SUBDEF  = -DFIN_FEET=0 -DFIN_ID='"finishersub"'
TESTCC  = gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format-truncation -Wno-stringop-truncation -Werror -Isrc -Itest

all: check $(B)/finisher.so

$(B)/finisher.so: $(SRC) $(HDR) Makefile
	$(CROSS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)
	@tools/check_abi.sh $@ FINISHER_BUILD

check:
	@python3 tools/check_ports.py $(B)/finisher.ttl
	@tools/check_shared.sh

test:
	@mkdir -p test/out
	$(TESTCC) -o test/out/test_finisher test/test_finisher.c -lm
	@test/out/test_finisher
	$(TESTCC) $(SUBDEF) -o test/out/test_finishersub test/test_finishersub.c -lm
	@test/out/test_finishersub

archive: all
	tar czf finisher.tar.gz $(B)
	@tar tzf finisher.tar.gz

sub: TAG = FINISHERSUB
sub: check $(SRC) $(HDR) Makefile
	rm -rf $(SUB) && mkdir -p $(SUB)/modgui
	sed 's/finisher/finishersub/g; s/"FINISHER"/"FINISHER SUB"/' $(B)/manifest.ttl > $(SUB)/manifest.ttl
	sed 's/finisher/finishersub/g; s/doap:name "Finisher"/doap:name "Finisher Sub"/; s/"FINISHER SCREEN"/"FINISHER SUB"/' $(B)/finisher.ttl > $(SUB)/finishersub.ttl
	for f in $(B)/modgui/*; do n=$$(basename $$f | sed 's/finisher/finishersub/'); \
	  case $$f in *.png) cp $$f $(SUB)/modgui/$$n ;; \
	  *) sed 's/finisher/finishersub/g; s/>FINISHER</>FINISHER SUB</; s/the FINISHER SCREEN widget/the FINISHER SUB widget/; s/placeholder="FINISHER"/placeholder="FINISHER SUB"/; /x-help/s/SCREEN ENC 1-3 to the three encoders and SCREEN SW 1-2 to the two footswitches\..*<\/div>/SCREEN ENC 1-3 to the three encoders; no footswitch is needed. ENC 1 walks one ring: ROUTE, IN 1, IN 2, OUT 1, OUT 2, MATCH, then the TONE rows. ENC 2 sets what ENC 1 points at. ENC 3 = MAGIC, and SAVE on the STORE row.<\/div>/' $$f > $(SUB)/modgui/$$n ;; esac; done
	$(CROSS) $(CFLAGS) $(SUBDEF) $(LDFLAGS) -o $(SUB)/finishersub.so $(SRC)
	@tools/check_abi.sh $(SUB)/finishersub.so FINISHERSUB_BUILD
	@python3 tools/check_ports.py $(SUB)/finishersub.ttl
	cd build && COPYFILE_DISABLE=1 tar czf ../finishersub.tar.gz --owner=0 --group=0 finishersub.lv2
	@tar tzf finishersub.tar.gz

clean:
	rm -rf $(B)/finisher.so build test/out finisher.tar.gz finishersub.tar.gz

.PHONY: all check test archive sub clean
