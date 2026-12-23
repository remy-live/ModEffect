BUILD  ?= 1
DATE   := $(shell date +%Y%m%d)
TAG    := FINISHER_BUILD$(BUILD)_AARCH64_$(DATE)
CC_ARM := aarch64-linux-gnu-gcc
CFLAGS := -std=c99 -O3 -ffp-contract=fast -fno-math-errno -fPIC -shared -DNDEBUG -fvisibility=hidden -Wl,--no-undefined -Wl,-O1 -s -Wno-format-truncation -I.

all: finisher.lv2/finisher.so

finisher.lv2/finisher.so: plugin.c control-input-port-change-request.h
	$(CC_ARM) $(CFLAGS) -DBUILD_TAG='"$(TAG)"' -o $@ plugin.c
	./check_abi.sh $@
	grep -ao 'BUILD_TAG=[A-Z0-9_]*' $@

check: bench fuzz
	./bench && ./fuzz

bench: bench.c plugin.c
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -I. -o $@ bench.c plugin.c -lm
fuzz: fuzz.c plugin.c
	gcc -std=c99 -O1 -g -fsanitize=address,undefined -I. -o $@ fuzz.c plugin.c -lm

dist: all
	rapper -i turtle -c finisher.lv2/manifest.ttl && rapper -i turtle -c finisher.lv2/finisher.ttl
	tar czf finisher-BUILD$(BUILD)-aarch64.tar.gz finisher.lv2
	tar czf finisher-BUILD$(BUILD)-sources.tar.gz plugin.c bench.c fuzz.c cost.c control-input-port-change-request.h mod-hmi.h check_abi.sh Makefile finisher.lv2/manifest.ttl finisher.lv2/finisher.ttl finisher.lv2/modgui

clean:
	rm -f finisher.lv2/finisher.so bench fuzz *.tar.gz
