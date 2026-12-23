#!/usr/bin/env python3
"""Programmatic port check: continuity, unique symbols/names, defaults in bounds,
descriptor count == N_PORTS in the C source, symbol order == C enum order."""
import re, subprocess, sys, os
src = open('src/mfx.c').read()
enum_body = src[src.index('enum {'):src.index('N_PORTS')]
n_ports = len(re.findall(r'^\s+P_[A-Z0-9_]+(?: = 0)?,', enum_body, re.M))
info = subprocess.run(['lv2info', 'http://remy-live.github.io/lv2/mfx'], capture_output=True, text=True,
                      env=dict(os.environ, LV2_PATH=os.getcwd())).stdout
ports = re.split(r'\n\s+Port (\d+):', info)
expected = ["in","out","nav","select","drive_on","fuzz_on","chorus_on","delay_on","xfade","hold",
            "drive","drive_tone","drive_level","drive_type","fuzz","fuzz_tone","fuzz_level",
            "chorus_rate","chorus_depth","chorus_mix","delay_time","delay_feedback","delay_mix","delay_tail","gate",
            "validate","delay_time_out","solo_on","solo_body","solo_sustain","solo_level","trem_on","trem_depth","trem_shape","trem_div","enc1","enc2","enc3","delay_div","delay_tone","drive_menu","fuzz_menu","chorus_menu","delay_menu","solo_menu","trem_menu","delay_wow","pair_mode","tuner_ref","octave_on","octave_mix","octave_tone","octave_split","octave_menu","cpu_us","cpu_show","amp_on","amp_gain","amp_mid","amp_level","amp_bass","amp_treble","amp_presence","amp_voice","amp_cab","amp_master","amp_bright","enc4","enc5","enc6","amp_gate","drive_gate","fuzz_gate","reverb_on","reverb_decay","reverb_damping","reverb_mix","reverb_ratio","reverb_tone","reverb_shimmer","reverb_menu","reverb_level","chain_drive","chain_fuzz","chain_chorus","chain_delay","chain_solo","chain_trem","chain_octave","chain_amp","chain_reverb","chain_on_drive","chain_on_fuzz","chain_on_chorus","chain_on_delay","chain_on_solo","chain_on_trem","chain_on_octave","chain_on_amp","chain_on_reverb","drive_gate_db","fuzz_gate_db","amp_gate_db","screen_nav","loop_cut","follow_drive","follow_fuzz","follow_chorus","follow_delay","follow_solo","follow_trem","follow_octave","follow_amp","follow_reverb","octave_voice","octave_pad","octave_volume","tap","page2","chorus_level","delay_level","trem_level","scene","scene1_mask","scene2_mask","scene3_mask","scene4_mask","scene1_amp","scene2_amp","scene3_amp","scene4_amp","scene1_tempo","scene2_tempo","scene3_tempo","scene4_tempo"]
fail = 0
seen_sym, seen_name = set(), set()
idx = 0
for k in range(1, len(ports), 2):
    i, body = int(ports[k]), ports[k+1]
    if i != idx: print("index gap at", i); fail += 1
    idx += 1
    sym = re.search(r'Symbol:\s+(\S+)', body).group(1)
    name = re.search(r'Name:\s+(.*)', body).group(1).strip()
    if sym in seen_sym: print("dup symbol", sym); fail += 1
    if name in seen_name: print("dup name", name); fail += 1
    seen_sym.add(sym); seen_name.add(name)
    if i < len(expected) and sym != expected[i]: print("port", i, "symbol", sym, "expected", expected[i]); fail += 1
    m = {k2: float(v) for k2, v in re.findall(r'(Minimum|Maximum|Default):\s+([-\d.e]+)', body)}
    if 'Default' in m and not (m['Minimum'] <= m['Default'] <= m['Maximum']):
        print("default out of bounds on", sym, m); fail += 1
if idx != n_ports: print("port count", idx, "!= N_PORTS", n_ports); fail += 1
print("ports:", idx, "N_PORTS:", n_ports, "->", "FAIL" if fail else "OK")
sys.exit(1 if fail else 0)

# the SELECT encoder must reach every cursor position
import re as _re
_c = open('src/mfx.c').read()
_nfx = len(_re.search(r'enum \{ FX_DRIVE = 0,([^}]*)N_FX \}', _c).group(1).split(','))
_extra = int(_re.search(r'#define N_SLOT\s+\(N_FX \+ (\d+)\)', _c).group(1))
_ttl = open('mfx.lv2/mfx.ttl').read()
_mx = int(_re.search(r'lv2:symbol "select"[^]]*?lv2:maximum (\d+)', _ttl, _re.S).group(1))
if _mx != _nfx + _extra:
    raise SystemExit("select reaches %d positions, the cursor has %d" % (_mx, _nfx + _extra))
print("select: %d positions -> OK" % _mx)
