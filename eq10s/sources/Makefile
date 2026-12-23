# eq10s -- cross build for the MOD Dwarf (aarch64), plus the native bench.
#
# make            build the bundle for the Dwarf
# make check      refuse a binary the Dwarf's glibc cannot resolve
# make bench      build and run the native test bench with sanitizers

# Delivery is ONE archive, aarch64 only. An armhf archive holds a folder of the
# same name and once ended up installed instead (wrong ELF class, plugin gone).
CROSS  ?= aarch64-linux-gnu-
CC     := $(CROSS)gcc
BUNDLE := eq10s.lv2
SO     := $(BUNDLE)/eq10s.so
ARM    ?= arm-linux-gnueabihf-

CFLAGS  := -std=c99 -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
           -ffast-math -fno-math-errno
LDFLAGS := -shared -s -Wl,--no-undefined -Wl,-z,defs

all: $(SO)

$(SO): $(BUNDLE)/plugin.c $(BUNDLE)/lv2-hmi.h $(BUNDLE)/curve-widget.h \
       $(BUNDLE)/alabs-hmi-widgets.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(BUNDLE)/plugin.c
	@echo "-- no libm allowed on this machine:"
	@! $(CROSS)readelf -d $@ | grep -q 'libm\.so' || (echo "   FAIL: links libm"; false)

check: $(SO)
	./check_abi.sh $(SO)
	@echo "-- turtle syntax (a manifest that parses while the descriptor does"
	@echo "   not gives a plugin listed with no ports: 'Error adding effect')"
	rapper -i turtle -c $(BUNDLE)/manifest.ttl
	rapper -i turtle -c $(BUNDLE)/eq10s.ttl
	rapper -i turtle -c $(BUNDLE)/presets.ttl
	rapper -i turtle -c $(BUNDLE)/modgui.ttl

dist: $(SO)
	rm -rf build && mkdir -p build/$(BUNDLE)
	cp $(BUNDLE)/eq10s.ttl $(BUNDLE)/manifest.ttl $(BUNDLE)/presets.ttl \
	   $(BUNDLE)/modgui.ttl $(SO) build/$(BUNDLE)/
	cp -r $(BUNDLE)/modgui build/$(BUNDLE)/modgui
	@test "$$(od -An -tx1 -N1 -j4 build/$(BUNDLE)/eq10s.so | tr -d ' ')" = 02 \
	  || (echo "FAIL: not a 64-bit binary"; false)
	cd build && COPYFILE_DISABLE=1 tar czf ../eq10s-aarch64.tar.gz --owner=0 --group=0 $(BUNDLE)
	@ls -l eq10s-aarch64.tar.gz

bench:
	gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined -I$(BUNDLE) \
	    -o /tmp/eq10s-bench-bin tools/test_eq10s.c -lm
	/tmp/eq10s-bench-bin

clean:
	rm -rf $(SO) /tmp/eq10s-bench-bin build eq10-*.tar.gz eq10-*_tar.gz

.PHONY: all check bench dist clean
