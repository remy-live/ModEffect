/* dbench: runs one build of a plugin through a script; writes the audio
   (float32 stereo raw) and the screens (PBM) so two builds can be compared.
   usage: dbench lib.so ports.txt nports outprefix < script
   script: set i v | addr i | run secs | show symbol id w h | hide id | snap name */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dlfcn.h>
#include <lv2/core/lv2.h>
#include <lv2/urid/urid.h>
#include <lv2/atom/atom.h>
#include <lv2/atom/util.h>
#include "alabs-hmi-widgets.h"
#include "control-input-port-change-request.h"
#include "lv2-hmi.h"
#define MAXP 512
#define BL 128
#define SR 48000.0
static float ctl[MAXP]; static char kind[MAXP], dir[MAXP]; static int np;
static float* ab[MAXP]; static uint8_t* mb[MAXP];
static uint8_t fb[8][64][128]; static int fbw[8], fbh[8];
static char uris[512][200]; static int nuri;
/* state: `save path` writes what the plugin stores (key URI, type URI, size, bytes in hex, one property a line);
   `load path` gives it back */
#include "lv2/state/state.h"
#include "lv2/worker/worker.h"
/* worker: a request made in run is worked right after that block, its answer is given before the next one */
static unsigned char wq[64][256]; static uint32_t wqs[64]; static int wqn; static unsigned char rq_[64][256]; static uint32_t rqs[64]; static int rqn;
static LV2_Worker_Status w_sched(LV2_Worker_Schedule_Handle h, uint32_t size, const void* data) { if (wqn >= 64 || size > 256) return LV2_WORKER_ERR_NO_SPACE; memcpy(wq[wqn], data, size); wqs[wqn++] = size; return LV2_WORKER_SUCCESS; }
static LV2_Worker_Status w_resp(LV2_Worker_Respond_Handle h, uint32_t size, const void* data) { if (rqn >= 64 || size > 256) return LV2_WORKER_ERR_NO_SPACE; memcpy(rq_[rqn], data, size); rqs[rqn++] = size; return LV2_WORKER_SUCCESS; }
static FILE* st_out; static char st_keys[8][200]; static unsigned char st_data[8][8192]; static size_t st_size[8]; static int st_n;
static LV2_URID map(LV2_URID_Map_Handle h, const char* u) { for (int i = 0; i < nuri; ++i) if (!strcmp(uris[i], u)) return i + 1; snprintf(uris[nuri], 200, "%s", u); return ++nuri; }
static LV2_State_Status st_store(LV2_State_Handle h, uint32_t key, const void* v, size_t size, uint32_t type, uint32_t flags) {
  fprintf(st_out, "%s %s %zu ", uris[key - 1], uris[type - 1], size); for (size_t i = 0; i < size; ++i) fprintf(st_out, "%02x", ((const unsigned char*)v)[i]); fprintf(st_out, "\n"); return LV2_STATE_SUCCESS; }
static const void* st_retrieve(LV2_State_Handle h, uint32_t key, size_t* size, uint32_t* type, uint32_t* flags) {
  for (int i = 0; i < st_n; ++i) if (!strcmp(st_keys[i], uris[key - 1])) { *size = st_size[i]; *type = map(NULL, LV2_ATOM__Chunk); *flags = 3; return st_data[i]; } return NULL; }
static FILE* hlog; static long ts;
static void db(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y, uint16_t W, uint16_t H, const uint8_t* b)
{ if (getenv("DRAWLOG")) fprintf(stderr, "D %ld %u %u %u %u\n", ts, (unsigned)x, (unsigned)y, (unsigned)W, (unsigned)H); long id = (long)w; if (id < 0 || id > 7) return; int st = (W + 7) / 8;
  for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) if (y + j < 64 && x + i < 128) fb[id][y + j][x + i] = (b[j * st + i / 8] >> (7 - (i & 7))) & 1; }
static LV2_ControlInputPort_Change_Status rq(LV2_ControlInputPort_Change_Request_Handle h, uint32_t i, float v) { if (i < (uint32_t)np) ctl[i] = v; if (hlog) fprintf(hlog, "req %u %.3f @%.4f\n", i, v, ts / SR); return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS; }

static void sl(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off) { if (hlog) { fprintf(hlog, "led %ld %d %d %d", (long)a, (int)c, on, off); if (getenv("LEDTIME") || getenv("HMITIME")) fprintf(hlog, " @%.4f", ts / SR); fprintf(hlog, "\n"); } }
static void sb(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int b) { if (hlog) { fprintf(hlog, "ledb %ld %d %d", (long)a, (int)c, b); if (getenv("LEDTIME") || getenv("HMITIME")) fprintf(hlog, " @%.4f", ts / SR); fprintf(hlog, "\n"); } }
static void tm(void) { if (getenv("HMITIME")) fprintf(hlog, " @%.4f", ts / SR); fprintf(hlog, "\n"); }
static void sla(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t) { if (hlog) { fprintf(hlog, "label %ld %s", (long)a, t); tm(); } }
static void sva(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t) { if (hlog) { fprintf(hlog, "value %ld %s", (long)a, t); tm(); } }
static void sun(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t) { if (hlog) { fprintf(hlog, "unit %ld %s", (long)a, t); tm(); } }
static void si(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float v) { if (hlog) { fprintf(hlog, "ind %ld %.3f", (long)a, v); tm(); } }
static void sp(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style s, const char* t, const char* m) { if (hlog) { fprintf(hlog, "popup %ld %s|%s", (long)a, t, m); tm(); } }
static unsigned rnd = 777; static float fr(void) { rnd = rnd * 1664525u + 1013904223u; return ((rnd >> 8) & 0xFFFF) / 32768.0f - 1.0f; }

#define KS 1024
static float ks[3][KS]; static int kl[3], kp[3];
static float gtr(void) { static const float f[4][3] = {{110, 164.8f, 220}, {146.8f, 220, 293.7f}, {98, 146.8f, 196}, {130.8f, 196, 261.6f}};
  long n = ts % 24000; int c = (int)(ts / 24000) % 4; float o = 0;
  for (int s = 0; s < 3; ++s) { if (n == s * 500) { kl[s] = (int)(SR / f[c][s]); for (int j = 0; j < kl[s]; ++j) ks[s][j] = 0.3f * fr(); kp[s] = 0; }
    if (kl[s]) { int p = kp[s], q = (p + 1) % kl[s]; float v = ks[s][p]; ks[s][p] = 0.497f * (ks[s][p] + ks[s][q]); kp[s] = q; o += v; } }
  return 0.5f * o; }
static float vox(void) { double t = ts / SR; double ph = fmod(t, 1.0); float e = ph < 0.7 ? (float)fmin(1, ph / 0.03) * (float)fmin(1, (0.7 - ph) / 0.05) : 0;
  return 0.2f * e * (float)(sin(2 * M_PI * 196 * t) + 0.5 * sin(2 * M_PI * 392 * t) + 0.25 * sin(2 * M_PI * 588 * t)); }
/* a sung line for the voice plugins: notes of a scale with vibrato, breaths of noise between them, a faint hiss all along */
static float sung(void) { static const float nt[8] = {196, 220, 246.9f, 261.6f, 293.7f, 261.6f, 220, 174.6f}; static double ph;
  double t = ts / SR; int k = (int)(t / 0.6) % 8; double u = fmod(t, 0.6);
  float e = u < 0.45 ? (float)fmin(1, u / 0.02) * (float)fmin(1, (0.45 - u) / 0.06) : 0;
  double f = nt[k] * (1.0 + 0.006 * sin(2 * M_PI * 5.5 * t)); ph += f / SR; if (ph > 1) ph -= 1;
  float v = 0; for (int hn = 1; hn <= 8; ++hn) v += (float)sin(2 * M_PI * hn * ph) / (hn * (hn == 3 ? 0.5f : 1.0f));
  float br = (u > 0.5 && u < 0.56) ? 0.02f * fr() : 0; float lv = 0.25f * (0.6f + 0.4f * (float)sin(2 * M_PI * 0.23 * t));
  return lv * e * v * 0.5f + br + 0.0004f * fr(); }
static double tone_f, tone_a;   /* `tone hz amplitude`: a steady sine added to every input (a howl) */
int main(int argc, char** argv)
{
  void* lib = dlopen(argv[1], RTLD_NOW); if (!lib) { fprintf(stderr, "%s\n", dlerror()); return 1; }
  const LV2_Descriptor* d = ((const LV2_Descriptor * (*)(uint32_t))dlsym(lib, "lv2_descriptor"))(getenv("IDX") ? (uint32_t)atoi(getenv("IDX")) : 0);
  int lim = atoi(argv[3]); char path[300]; const int sing = getenv("SING") != NULL;
  FILE* pf = fopen(argv[2], "r"); int ix; char k, dd; float df;
  while (fscanf(pf, "%d %c %c %f %*s", &ix, &k, &dd, &df) == 4) if (ix < lim) { kind[ix] = k; dir[ix] = dd; ctl[ix] = df; if (ix + 1 > np) np = ix + 1; }
  static LV2_URID_Map um = { NULL, map }; static ALABS_HMI_WidgetDraw wd; wd.size = sizeof wd; wd.draw_bitmap = db;
  static LV2_HMI_WidgetControl hw; hw.size = sizeof hw; hw.set_led_with_blink = sl; hw.set_led_with_brightness = sb; hw.set_label = sla; hw.set_value = sva; hw.set_unit = sun; hw.set_indicator = si; hw.popup_message = sp;
  static LV2_ControlInputPort_Change_Request kx = { NULL, rq };
  LV2_Feature f0 = { LV2_URID__map, &um }, f1 = { ALABS_HMI__WidgetDraw, &wd }, f2 = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &kx }, f3 = { LV2_HMI__WidgetControl, &hw };
  static LV2_Worker_Schedule ws = { NULL, w_sched }; LV2_Feature f4 = { LV2_WORKER__schedule, &ws };
  const LV2_Feature* fs[] = { &f0, &f1, &f2, &f3, &f4, NULL };
  LV2_Handle h = d->instantiate(d, SR, getenv("BUNDLE") ? getenv("BUNDLE") : "/tmp", fs); if (!h) { fprintf(stderr, "instantiate failed\n"); return 1; }
  for (int p = 0; p < np; ++p) {
    if (kind[p] == 'a' || kind[p] == 'v') { ab[p] = calloc(BL, 4); d->connect_port(h, p, ab[p]); }
    else if (kind[p] == 'm') { mb[p] = calloc(1, 16384); d->connect_port(h, p, mb[p]); }
    else d->connect_port(h, p, &ctl[p]); }
  if (d->activate) d->activate(h);
  const LV2_HMI_PluginNotification* pn = d->extension_data(LV2_HMI__PluginNotification);
  const ALABS_HMI_WidgetNotification* wn = d->extension_data(ALABS_HMI__WidgetNotification);
  const LV2_Worker_Interface* wi = d->extension_data(LV2_WORKER__interface);
  snprintf(path, 300, "%s.raw", argv[4]); FILE* au = fopen(path, "wb");
  snprintf(path, 300, "%s.cv", argv[4]); FILE* cv = fopen(path, "wb");
  snprintf(path, 300, "%s.hmi", argv[4]); hlog = fopen(path, "w");
  const LV2_URID seq = map(NULL, LV2_ATOM__Sequence), midi_urid = map(NULL, "http://lv2plug.in/ns/ext/midi#MidiEvent");
  double ramp_T = 0, clk_bpm = 0, clk_next = 0; long ramp_n = 0; int clk_send = 0;
  char line[300], cmd[40], a1[100];
  while (fgets(line, 300, stdin)) {
    if (sscanf(line, "%39s", cmd) != 1 || cmd[0] == '#') continue;
    if (!strcmp(cmd, "tone")) { sscanf(line, "%*s %lf %lf", &tone_f, &tone_a); }
    /* ramp period_s : the CV inputs get a 0-10 V ramp of that period (a looper's position); 0 = nothing */
    else if (!strcmp(cmd, "ramp")) { sscanf(line, "%*s %lf", &ramp_T); ramp_n = 0; }
    /* clock bpm : the MIDI inputs get a start then 24 ticks a quarter note; 0 = a stop, then nothing */
    else if (!strcmp(cmd, "clock")) { double b = 0; sscanf(line, "%*s %lf", &b); if (b > 0) { if (clk_bpm <= 0) clk_send = 0xFA; clk_bpm = b; clk_next = 0; } else { if (clk_bpm > 0 && b == 0) clk_send = 0xFC; clk_bpm = 0; } }   /* a negative tempo: the ticks cease, no stop is sent */
    else if (!strcmp(cmd, "set")) { int i; float v; sscanf(line, "%*s %d %f", &i, &v); if (i < np) ctl[i] = v; }
    else if (!strcmp(cmd, "addr")) { int i; sscanf(line, "%*s %d", &i); static LV2_HMI_AddressingInfo inf; inf.caps = getenv("CAPS") ? atoi(getenv("CAPS")) : 0;   /* what the control says it can show (LED 1, label 2, value 4, unit 8, gauge 16); 0, as the Dwarf sends it, is read as "everything" */ inf.label = "X"; inf.max = 1; inf.steps = 201; if (pn && i < np) pn->addressed(h, i, (LV2_HMI_Addressing)(long)(1000 + i), &inf); }
    else if (!strcmp(cmd, "show")) { long id; int w, hh; sscanf(line, "%*s %99s %ld %d %d", a1, &id, &w, &hh); ALABS_HMI_WidgetArea ar; ar.size = sizeof ar; ar.width = w; ar.height = hh; ar.pixelFormat = 0; fbw[id] = w; fbh[id] = hh; memset(fb[id], 0, sizeof fb[id]); if (wn) wn->widget_shown(h, a1, (ALABS_HMI_Widget)id, &ar); }
    else if (!strcmp(cmd, "save")) { sscanf(line, "%*s %99s", a1); const LV2_State_Interface* si = d->extension_data(LV2_STATE__interface); st_out = fopen(a1, "w"); if (si && st_out) si->save(h, st_store, NULL, 3, NULL); if (st_out) fclose(st_out); }
    else if (!strcmp(cmd, "load")) { sscanf(line, "%*s %99s", a1); const LV2_State_Interface* si = d->extension_data(LV2_STATE__interface); FILE* f = fopen(a1, "r"); st_n = 0; static char big[20000]; char ty[200];
      while (f && st_n < 8 && fscanf(f, "%199s %199s %zu %19999s", st_keys[st_n], ty, &st_size[st_n], big) == 4) { for (size_t i = 0; i < st_size[st_n] && i < 8192; ++i) { unsigned v; sscanf(big + 2 * i, "%2x", &v); st_data[st_n][i] = (unsigned char)v; } ++st_n; }
      if (f) fclose(f); if (si) si->restore(h, st_retrieve, NULL, 0, NULL); }
    else if (!strcmp(cmd, "hide")) { long id; sscanf(line, "%*s %ld", &id); if (wn) wn->widget_hidden(h, (ALABS_HMI_Widget)id); }
    else if (!strcmp(cmd, "snap")) { sscanf(line, "%*s %99s", a1); for (int id = 0; id < 8; ++id) if (fbw[id]) { snprintf(path, 300, "%s.%s.%d.pbm", argv[4], a1, id); FILE* o = fopen(path, "w"); fprintf(o, "P1\n%d %d\n", fbw[id], fbh[id]); for (int y = 0; y < fbh[id]; ++y) { for (int x = 0; x < fbw[id]; ++x) fputc(fb[id][y][x] ? '1' : '0', o); fputc('\n', o); } fclose(o); }
      if (hlog) fprintf(hlog, "--- snap %s @%ld\n", a1, ts); if (getenv("TRACE")) fprintf(stderr, "S %s\n", a1); }
    else if (!strcmp(cmd, "run")) { double s; sscanf(line, "%*s %lf", &s); long nb = (long)(s * SR / BL + 0.5);
      for (long b = 0; b < nb; ++b) {
        for (int j = 0; j < BL; ++j) { float g = gtr(), v = vox(), sv = sing ? sung() : 0; int n = 0; for (int p = 0; p < np; ++p) if (kind[p] == 'a' && dir[p] == 'i') ab[p][j] = (sing ? sv : (n++ == 0) ? g : v) + (float)(tone_a * sin(2 * M_PI * tone_f * ts / SR)); ++ts; }
        for (int p = 0; p < np; ++p) if (kind[p] == 'v' && dir[p] == 'i') for (int j = 0; j < BL; ++j) ab[p][j] = ramp_T > 0 ? (float)(10.0 * fmod((ramp_n + j) / (ramp_T * SR), 1.0)) : 0.0f;
        ramp_n += BL;
        for (int p = 0; p < np; ++p) if (mb[p]) { LV2_Atom_Sequence* q = (LV2_Atom_Sequence*)mb[p]; if (dir[p] == 'i') { q->atom.type = seq; q->atom.size = sizeof(LV2_Atom_Sequence_Body);
            /* the clock of this block: a start or a stop first, then the ticks that fall in it */
            uint8_t* at = (uint8_t*)(q + 1); double nx = clk_next; int snd = clk_send;
            for (;;) { int byte = 0; long fr = 0;
              if (snd) { byte = snd; snd = 0; } else if (clk_bpm > 0 && nx < BL) { byte = 0xF8; fr = (long)nx; nx += SR * 60.0 / (clk_bpm * 24.0); } else break;
              LV2_Atom_Event* e = (LV2_Atom_Event*)at; e->time.frames = fr; e->body.size = 1; e->body.type = midi_urid; ((uint8_t*)(e + 1))[0] = (uint8_t)byte;
              at += 24; q->atom.size += 24; }
          } else { q->atom.type = 0; q->atom.size = 16384 - sizeof(LV2_Atom); } }
        clk_send = 0; if (clk_bpm > 0) { while (clk_next < BL) clk_next += SR * 60.0 / (clk_bpm * 24.0); clk_next -= BL; }
        if (wi) { for (int i = 0; i < rqn; ++i) wi->work_response(h, rqs[i], rq_[i]); rqn = 0; }
        d->run(h, BL);
        if (wi) { if (wi->end_run) wi->end_run(h); int n = wqn; wqn = 0; for (int i = 0; i < n; ++i) wi->work(h, w_resp, NULL, wqs[i], wq[i]); }
        for (int p = 0; p < np; ++p) if (mb[p] && dir[p] == 'o') { LV2_Atom_Sequence* q = (LV2_Atom_Sequence*)mb[p];
          LV2_ATOM_SEQUENCE_FOREACH(q, ev) { const uint8_t* m = (const uint8_t*)(ev + 1); if (hlog) fprintf(hlog, "midi%d %02X %d %d @%.4f+%ld\n", p, m[0], m[1], m[2], ts / SR, (long)ev->time.frames); } }
        for (int j = 0; j < BL; ++j) for (int p = 0; p < np; ++p) if (kind[p] == 'a' && dir[p] == 'o') fwrite(&ab[p][j], 4, 1, au);
        for (int p = 0; p < np; ++p) if (kind[p] == 'v' && dir[p] == 'o') fwrite(&ab[p][BL - 1], 4, 1, cv);
        for (int p = 0; p < np; ++p) if (kind[p] == 'c' && dir[p] == 'o') fwrite(&ctl[p], 4, 1, cv);
      } }
  }
  fclose(au); fclose(cv); fclose(hlog); return 0;
}
