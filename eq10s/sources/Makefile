# eq10s -- cross build for the MOD Dwarf (aarch64), plus the native bench.
#
# make            build the bundle for the Dwarf
# make check      refuse a binary the Dwarf's glibc cannot resolve
# make bench      build and run the native test benches with sanitizers
# make sub        EQ10 SUB, the edition for a sub-page (no footswitch): build/eq10sub.lv2, eq10sub.tar.gz

# Delivery is ONE archive, aarch64 only. An armhf archive holds a folder of the
# same name and once ended up installed instead (wrong ELF class, plugin gone).
CROSS  ?= aarch64-linux-gnu-
CC     := $(CROSS)gcc
BUNDLE := eq10s.lv2
SO     := $(BUNDLE)/eq10s.so
ARM    ?= arm-linux-gnueabihf-

BUILD := 37
DAY     := $(shell date +%Y%m%d)
CFLAGS  := -std=c99 -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
           -ffast-math -fno-math-errno
TAG      = -DEQ_BUILD_TAG='"EQ10S_BUILD$(BUILD)_AARCH64_$(DAY)"'
# the edition for a sub-page: no footswitch (see the top of plugin.c). Its bundle is MADE from eq10s.lv2.
SUB     := build/eq10sub.lv2
SUBTAG   = -DEQ_FEET=0 -DEQ_ID='"eq10sub"' -DEQ_BUILD_TAG='"EQ10SUB_BUILD$(BUILD)_AARCH64_$(DAY)"'
LDFLAGS := -shared -s -Wl,--no-undefined -Wl,-z,defs

all: $(SO)

$(SO): $(BUNDLE)/plugin.c $(wildcard $(BUNDLE)/*.h)
	$(CC) $(CFLAGS) $(TAG) $(LDFLAGS) -o $@ $(BUNDLE)/plugin.c
	@echo "-- no libm allowed on this machine:"
	@! $(CROSS)readelf -d $@ | grep -q 'libm\.so' || (echo "   FAIL: links libm"; false)

check: $(SO)
	./check_abi.sh $(SO)
	python3 tools/check_ttl.py $(BUNDLE)

dist: $(SO)
	rm -rf build/$(BUNDLE) && mkdir -p build/$(BUNDLE)
	cp $(BUNDLE)/eq10s.ttl $(BUNDLE)/manifest.ttl $(BUNDLE)/presets.ttl \
	   $(BUNDLE)/modgui.ttl $(SO) build/$(BUNDLE)/
	cp -r $(BUNDLE)/modgui build/$(BUNDLE)/modgui
	@test "$$(od -An -tx1 -N1 -j4 build/$(BUNDLE)/eq10s.so | tr -d ' ')" = 02 \
	  || (echo "FAIL: not a 64-bit binary"; false)
	cd build && COPYFILE_DISABLE=1 tar czf ../eq10s-aarch64.tar.gz --owner=0 --group=0 $(BUNDLE)
	@ls -l eq10s-aarch64.tar.gz

# EQ10 SUB: the descriptor and the web page are EQ10S's, renamed; the binary is plugin.c without feet
sub: $(BUNDLE)/plugin.c $(wildcard $(BUNDLE)/*.h)
	rm -rf $(SUB) && mkdir -p $(SUB)
	for f in manifest.ttl presets.ttl modgui.ttl; do sed 's/eq10s/eq10sub/g; s/"EQ10S"/"EQ10SUB"/' $(BUNDLE)/$$f > $(SUB)/$$f; done
	sed 's/eq10s/eq10sub/g; s/"EQ10 Screen"/"EQ10 Sub"/; s/"EQ10S"/"EQ10SUB"/; s/"EQ10 SCREEN"/"EQ10 SUB"/' $(BUNDLE)/eq10s.ttl > $(SUB)/eq10sub.ttl
	cp -r $(BUNDLE)/modgui $(SUB)/modgui
	sed -i 's/EQ10S/EQ10 SUB/g' $(SUB)/modgui/icon-eq10.html $(SUB)/modgui/settings.html
	$(CC) $(CFLAGS) $(SUBTAG) $(LDFLAGS) -o $(SUB)/eq10sub.so $(BUNDLE)/plugin.c
	./check_abi.sh $(SUB)/eq10sub.so
	python3 tools/check_ttl.py $(SUB)
	cd build && COPYFILE_DISABLE=1 tar czf ../eq10sub.tar.gz --owner=0 --group=0 eq10sub.lv2
	@tar tzf eq10sub.tar.gz | head -3

bench:
	gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined -I$(BUNDLE) \
	    -o /tmp/eq10s-bench-bin tools/test_eq10s.c -lm
	/tmp/eq10s-bench-bin
	gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined -I$(BUNDLE) -DEQ_FEET=0 -DEQ_ID='"eq10sub"' \
	    -o /tmp/eq10sub-bench-bin tools/test_eq10sub.c -lm
	/tmp/eq10sub-bench-bin
	gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined -I$(BUNDLE) \
	    -o /tmp/eq10s-learn-bin tools/test_learn.c -lm
	/tmp/eq10s-learn-bin
	gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined -I$(BUNDLE) -DEQ_FEET=0 -DEQ_ID='"eq10sub"' \
	    -o /tmp/eq10sub-learn-bin tools/test_learn.c -lm
	/tmp/eq10sub-learn-bin

clean:
	rm -rf $(SO) /tmp/eq10s-bench-bin build eq10-*.tar.gz eq10-*_tar.gz

.PHONY: all check bench dist sub clean
