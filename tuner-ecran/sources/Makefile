# dwarf-tuner

BUNDLE  = dwarf-tuner-screen.lv2
BUILD   = 18
TAG     = TUNERECRAN_BUILD$(BUILD)_AARCH64_$(shell date +%Y%m%d)
DWARF   = root@192.168.51.1
CC_ARM  = aarch64-linux-gnu-gcc

# Point this at your LV2 headers if they are not on the default include path.
LV2_INC ?=

# no -lm on purpose: libm on this toolchain pulls symbols the Dwarf's
# older glibc cannot resolve. The maths lives in tuner_core.c.
ARM_FLAGS = -std=c99 -O3 -ffp-contract=fast -fno-math-errno -fPIC -shared \
            -DNDEBUG -fvisibility=hidden -Wl,--no-undefined -Wl,-O1 -s \
            -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-stringop-truncation -Werror \
            -DTUNER_BUILD_TAG='"$(TAG)"'
HOST_FLAGS = -std=c99 -O1 -g -Wall -Wextra -Wno-format-truncation -D_GNU_SOURCE
KIT = remy-ui.h stage-fonts.h stage-kit.h

.PHONY: all test san check abi gui plugin archive install verify clean unstick

all: check gui test plugin abi

# ---- desktop bench, simulated screen ----
test: test_tuner scrbench
	./test_tuner
	./scrbench

scrbench: scrbench.c dwarf-tuner.c tuner_core.c tuner_screen.c tuner_core.h tuner_screen.h tsc_font.inc $(KIT)
	gcc $(HOST_FLAGS) -fsanitize=address,undefined -I. dwarf-tuner.c tuner_core.c tuner_screen.c scrbench.c -o $@ -lm

test_tuner: tuner_core.c test_tuner.c tuner_core.h
	gcc $(HOST_FLAGS) tuner_core.c test_tuner.c -o $@ -lm

san: tuner_core.c test_tuner.c tuner_core.h
	gcc $(HOST_FLAGS) -fsanitize=address,undefined \
	    tuner_core.c test_tuner.c -o test_san -lm
	./test_san

check:
	python3 check_ports.py | tail -1
	./check_shared.sh
	@grep -q 'B$(BUILD)<' $(BUNDLE)/modgui/icon-dwarf-tuner.html || { echo "the web icon does not say B$(BUILD)"; exit 1; }

abi:
	./check_abi.sh

gui:
	python3 check_gui.py

# ---- cross build ----
plugin: $(BUNDLE)/dwarf-tuner-screen.so

$(BUNDLE)/dwarf-tuner-screen.so: dwarf-tuner.c tuner_core.c tuner_core.h tuner_screen.c tuner_screen.h tsc_font.inc lv2-hmi.h alabs-hmi-widgets.h $(KIT) Makefile
	$(CC_ARM) $(ARM_FLAGS) $(LV2_INC) -I. dwarf-tuner.c tuner_core.c tuner_screen.c -o $@
	@./check_abi.sh $@
	@echo "local  build tag: `grep -ao 'TUNERECRAN_BUILD[0-9A-Z_]*' $@ | head -1`"

# ---- deployment: always through an archive ----
archive: all
	tar czf tuner-ecran.tar.gz --exclude='*.pkl' $(BUNDLE)

install: plugin
	@echo "If a previous version is loaded, REMOVE THE BLOCK FROM THE"
	@echo "PEDALBOARD FIRST. That is the step one forgets."
	@echo -n "shipping: " ; grep -ao 'TUNERECRAN_BUILD[0-9A-Z_]*' $(BUNDLE)/dwarf-tuner-screen.so | head -1
	tar czf - $(BUNDLE) | ssh $(DWARF) 'rm -rf /root/.lv2/$(BUNDLE) && tar xzf - -C /root/.lv2 && sync'
	ssh $(DWARF) 'systemctl restart mod-ui'
	@$(MAKE) --no-print-directory verify

verify:
	@echo -n "on the Dwarf: "
	@ssh $(DWARF) "grep -ao 'TUNERECRAN_BUILD[0-9A-Z_]*' /root/.lv2/$(BUNDLE)/dwarf-tuner-screen.so | head -1"
	@echo -n "here:         "
	@grep -ao 'TUNERECRAN_BUILD[0-9A-Z_]*' $(BUNDLE)/dwarf-tuner-screen.so | head -1

# use when the machine is stuck
unstick:
	ssh $(DWARF) 'rm -rf /root/.lv2/$(BUNDLE) ; reboot'

clean:
	rm -f test_tuner test_san scrbench tuner-ecran.tar.gz $(BUNDLE)/dwarf-tuner-screen.so
