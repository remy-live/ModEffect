# TRIO ECRAN BUILD38 — sources

Régénérer les descripteurs : `python3 gen_ttl.py && python3 gen_gui.py`

Dwarf (aarch64) :

    aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG \
      -fvisibility=hidden -fno-math-errno -Wl,--no-undefined -Wl,-O1 -s -I. -Iinclude \
      trio.c -o trio.so
    sh check_abi.sh trio.so && python3 check_ports.py && python3 check_gui.py

Bancs (ordinateur) :

    gcc -std=c99 -O1 -g -fsanitize=address,undefined -I. -Iinclude bench.c trio.c -o bench && ./bench
    gcc -std=c99 -O1 -g -fsanitize=address,undefined -I. -Iinclude scrbench.c -o scrbench && ./scrbench /tmp/ecrans

Bundle : `trio-ecran.lv2/` = trio.so + trio.ttl + manifest.ttl + modgui.ttl + modgui/
