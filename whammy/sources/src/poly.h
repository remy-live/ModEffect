/* Stage Whammy -- the POLY engine (Engine = Poly).
 *
 * A C port of the pitch shifter of the TONE3000 plugin (MIT licence, see LICENSE-TONE3000.txt;
 * https://github.com/tone-3000/tone3000-plugin, plugin/src/PitchShift.cpp): a correlation-spliced
 * delay line. One read tap runs through a ring at the pitch ratio; when it reaches the end of its
 * range it jumps to where the recent waveform best matches (normalised cross-correlation, scored as
 * damage per splice over the length of the jump) and the two taps crossfade. A pick attack brings the
 * tap straight back to the freshest end, so attacks come out a few ms late wherever the tap had
 * drifted. Exact pitch, holds chords; not zero latency, which is why GRAIN stays the default.
 *
 * What the port leaves out, and why:
 *   - stereo, the tonality crossover and the Buffer knob: mono, pure shift, the 20 ms buffer;
 *   - the power blend and its priming: the whammy has its own fades (engine state in whammy.c) and
 *     its ring is always fed, so an engage has real history and the tap simply starts at the floor;
 *   - libm: exp() and cos() are short series here (libc only on the Dwarf);
 *   - the recent floor and ceiling of the onset detector are worked out once per 1 ms cell instead
 *     of once per sample (they only change when a cell is committed or an attack rewrites them).
 * The Mix of the original is the whammy's Dry: the dry it blends in is the input held by the floor.
 */
#ifndef WHAMMY_POLY_H
#define WHAMMY_POLY_H

#define PL_HIST       50          /* 1 ms energy cells kept for the detector */
#define PL_HIST_SKIP  5           /* the attack itself is not its own reference */

typedef struct {
    /* the ring, mirrored (every sample written twice, `size` apart) so that any window ending at a
       sample is contiguous memory; it is both the audio ring and the one the search runs on */
    float*  buf;
    int     mask, size;
    float*  ref;                  /* the tap's recent waveform, copied when a search starts */
    double  ref_xx;
    int64_t written;              /* samples written so far; the newest is written - 1 */
    double  sr;
    double  ratio;

    /* geometry, in samples */
    int     d_min, d_max, corr_len;
    int     fade_len, fade_max_len, fade_min_len, fade_lo, fade_hi, onset_fade_len;
    int     onset_span, refractory, cell_len, coarse_step, search_lead, search_lead_now;

    /* the two taps and the crossfade between them */
    double  ra, rb;
    int     fading;
    double  fade, fade_inc, fade_ncc;

    /* the lag search, spread over the samples of its lead */
    struct {
        int     active, ready;
        int     lo, hi, next, per_sample;
        int     best_delay;
        double  best_score, best_ncc;
        int64_t now0, a0;
        int64_t result_jump;
    } search;

    /* onset detector: first-order high-pass, 2 ms energy smoother, 1 ms min/max cells */
    double  hp_a, hp_z1, hp_z2, smooth_a, e_hf;
    float   min_hist[PL_HIST], max_hist[PL_HIST];
    double  min_acc, max_acc;
    double  recent_min, recent_max;       /* over the cells kept, as of cell `recent_cell` */
    int64_t last_onset;
    int64_t recent_cell;
} Poly;

/* e^x without libm: halve x until it is small, a thirteen-term series, square back */
static double pl_exp(double x)
{
    int halvings = 0;
    double t, s;
    while (x > 0.5 || x < -0.5) { x *= 0.5; ++halvings; }
    t = x; s = 1.0 + x;
    for (int k = 2; k <= 13; ++k) { t *= x / (double)k; s += t; }
    while (halvings-- > 0) s *= s;
    return s;
}

/* The longest drift fade and the search lead this ratio allows. An upshift tap gains on the write
   head, so one cycle spends buffer on the fade that lands the tap, the next search's lead and the
   fade after it; where that would leave less than half the buffer to land in, they shrink together. */
static void pl_fade_range(Poly* p)
{
    const double drift = p->ratio > 1.0 ? p->ratio - 1.0 : 1.0 - p->ratio;
    double hi = p->fade_max_len;
    double lead = p->search_lead;
    int floor_ = p->fade_min_len;
    if (p->ratio > 1.0) {
        const double by_range = (double)(p->d_max - p->d_min) / (6.0 * drift);
        double cost, budget;
        if (by_range < hi) hi = by_range;
        if (hi < (double)p->fade_min_len) hi = (double)p->fade_min_len;
        cost = drift * (2.0 * hi + lead + 4.0) + 6.0;
        budget = p->d_max * 0.5;
        if (cost > budget) {
            const double scale = budget / cost;
            hi *= scale;
            lead *= scale;
            floor_ = 8;
        }
    }
    p->fade_hi = (int)hi > floor_ ? (int)hi : floor_;
    p->fade_lo = p->fade_len < p->fade_hi ? p->fade_len : p->fade_hi;
    p->search_lead_now = (int)lead > 1 ? (int)lead : 1;
}

/* everything but the geometry: an empty ring, the tap at the floor, a detector with no past */
static void pl_reset(Poly* p)
{
    memset(p->buf, 0, (size_t)p->size * 2 * sizeof(float));
    p->written = 0;
    p->hp_z1 = p->hp_z2 = 0.0;
    p->e_hf = 0.0;
    for (int i = 0; i < PL_HIST; ++i) { p->min_hist[i] = 1e9f; p->max_hist[i] = 0.0f; }
    p->min_acc = 1e9; p->max_acc = 0.0;
    p->recent_min = 1e9; p->recent_max = 0.0;
    p->last_onset = -(1 << 30);
    p->recent_cell = -1;
    p->fading = 0;
    p->ra = p->rb = (double)(-(int64_t)p->d_min);
    p->search.active = p->search.ready = 0;
}

/* 0 when memory is short: the plugin then runs with GRAIN only */
static int pl_init(Poly* p, double sr)
{
    int max_corr, reach, size = 1;
    memset(p, 0, sizeof *p);
    p->sr = sr;
    p->ratio = 1.0;
    p->fade_len = (int)(sr * 30.0 * 0.001);      if (p->fade_len < 8) p->fade_len = 8;
    p->fade_max_len = (int)(sr * 120.0 * 0.001); if (p->fade_max_len < p->fade_len) p->fade_max_len = p->fade_len;
    p->fade_min_len = (int)(sr * 6.0 * 0.001);   if (p->fade_min_len < 8) p->fade_min_len = 8;
    p->onset_fade_len = (int)(sr * 2.0 * 0.001); if (p->onset_fade_len < 8) p->onset_fade_len = 8;
    p->onset_span = (int)(sr * 4.0 * 0.001);
    p->refractory = (int)(sr * 40.0 * 0.001);
    p->search_lead = p->onset_span > 0 ? p->onset_span : 1;
    p->cell_len = (int)(sr * 0.001);             if (p->cell_len < 1) p->cell_len = 1;
    p->coarse_step = (int)(sr / 12000.0 + 0.5);  if (p->coarse_step < 1) p->coarse_step = 1;
    p->hp_a = pl_exp(-2.0 * 3.14159265358979323846 * 600.0 / sr);
    p->smooth_a = pl_exp(-1.0 / (sr * 2.0 * 0.001));
    max_corr = (int)(sr * 25.0 * 0.001);
    reach = (int)(sr * 60.0 * 0.001) + max_corr + p->fade_max_len + 2 * p->search_lead + 64;
    while (size < reach) size <<= 1;
    p->mask = size - 1; p->size = size;
    p->buf = (float*)calloc((size_t)size * 2, sizeof(float));
    p->ref = (float*)calloc((size_t)max_corr, sizeof(float));
    if (!p->buf || !p->ref) { free(p->buf); free(p->ref); p->buf = p->ref = NULL; return 0; }
    p->d_min = (int)(sr * 2.0 * 0.001);
    p->d_max = (int)(sr * 20.0 * 0.001);
    p->corr_len = max_corr < p->d_max ? max_corr : p->d_max;
    pl_fade_range(p);
    return 1;
}

/* normalised cross-correlation of the reference with the corr_len samples of the ring ending at b */
static double pl_ncc_at(const Poly* p, int64_t b)
{
    const float* y = p->buf + ((int)((uint32_t)b & (uint32_t)p->mask) + p->size - p->corr_len);
    const float* x = p->ref;
    /* eight sums side by side: float sums cannot be reordered by the compiler, this is what lets
       the loop run in lanes */
    float xy[8] = { 0 }, yy[8] = { 0 };
    double sxy = 0.0, syy = 0.0;
    int i = 0;
    for (; i + 8 <= p->corr_len; i += 8)
        for (int k = 0; k < 8; ++k) {
            xy[k] += x[i + k] * y[i + k];
            yy[k] += y[i + k] * y[i + k];
        }
    for (; i < p->corr_len; ++i) {
        xy[0] += x[i] * y[i];
        yy[0] += y[i] * y[i];
    }
    for (int k = 0; k < 8; ++k) {
        sxy += xy[k];
        syy += yy[k];
    }
    return sxy / (sqrt(p->ref_xx * syy) + 1e-9);
}

/* one candidate delay, scored as damage per splice over the samples the jump buys: a long jump
   with a good match beats a short perfect one */
static void pl_consider(Poly* p, int d)
{
    const double cur = (double)(p->search.now0 - p->search.a0);
    double jump = cur - (double)d, ncc, s;
    if (jump < 0.0) jump = -jump;
    if (jump < 1.0) jump = 1.0;
    ncc = pl_ncc_at(p, p->search.now0 - d);
    s = -(1.0 - ncc) / jump;
    if (s > p->search.best_score) {
        p->search.best_score = s;
        p->search.best_delay = d;
        p->search.best_ncc = ncc;
    }
}

/* start scoring the delays lo..hi against the tap's waveform as it is now, spread over `lead`
   samples (0: all at once, for the re-sync on an attack) */
static void pl_begin_search(Poly* p, int lo, int hi, int lead)
{
    const float* x;
    int candidates;
    if (hi < lo) hi = lo;
    p->search.active = 1; p->search.ready = 0;
    p->search.now0 = p->written - 1;
    p->search.a0 = (int64_t)floor(p->ra);
    p->search.lo = lo; p->search.hi = hi; p->search.next = lo;
    p->search.best_score = -1e9;
    p->search.best_delay = lo;
    x = p->buf + ((int)((uint32_t)p->search.a0 & (uint32_t)p->mask) + p->size - p->corr_len);
    memcpy(p->ref, x, (size_t)p->corr_len * sizeof(float));
    p->ref_xx = 0.0;
    for (int i = 0; i < p->corr_len; ++i) p->ref_xx += (double)x[i] * x[i];
    candidates = (hi - lo) / p->coarse_step + 1;
    p->search.per_sample = lead > 0 ? (candidates + lead - 1) / lead : candidates;
}

/* scores up to `count` coarse candidates; after the last one, refines to the sample around the best
   and publishes the jump */
static void pl_step_search(Poly* p, int count)
{
    while (count-- > 0 && p->search.next <= p->search.hi) {
        pl_consider(p, p->search.next);
        p->search.next += p->coarse_step;
    }
    if (p->search.next > p->search.hi) {
        if (p->coarse_step > 1) {
            const int c = p->search.best_delay;
            int d = c - p->coarse_step + 1, last = c + p->coarse_step - 1;
            if (d < p->search.lo) d = p->search.lo;
            if (last > p->search.hi) last = p->search.hi;
            for (; d <= last; ++d) if (d != c) pl_consider(p, d);
        }
        p->search.result_jump = (p->search.now0 - p->search.best_delay) - p->search.a0;
        p->search.active = 0;
        p->search.ready = 1;
    }
}

/* crossfade to the tap position ra + jump, the one the search just found, over n samples. A plan
   whose destination is ahead of the write head or off the ring is dropped: the next sample plans afresh. */
static void pl_start_fade(Poly* p, int n)
{
    const double rb = p->ra + (double)p->search.result_jump;
    const double dest = (double)(p->written - 1) - rb;
    double ncc = p->search.best_ncc;
    p->search.ready = 0;
    if (dest < 2.0 || dest > (double)p->size - 8.0) return;
    if (n < 8) n = 8;
    if (ncc < 0.0) ncc = 0.0; else if (ncc > 1.0) ncc = 1.0;
    p->rb = rb;                               /* ra's fraction is kept: the splice is a whole-sample lag */
    p->fading = 1;
    p->fade = 0.0;
    p->fade_inc = 1.0 / (double)n;
    p->fade_ncc = ncc;
}

/* how long a drift splice fades: short when the lag matched well, longer as the match worsens,
   within `room` */
static int pl_fade_for(const Poly* p, double room)
{
    double t = (0.95 - p->search.best_ncc) / 0.35, len;
    if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;
    len = (double)p->fade_lo + t * (double)(p->fade_hi - p->fade_lo);
    return (int)(len < room ? len : room);
}

/* four-point Hermite read of the ring at a fractional position */
static inline float pl_read(const Poly* p, double pos)
{
    const int64_t i = (int64_t)floor(pos);
    const float t = (float)(pos - (double)i);
    const uint32_t m = (uint32_t)p->mask;
    const float xm1 = p->buf[(uint32_t)(i - 1) & m], x0 = p->buf[(uint32_t)i & m];
    const float x1 = p->buf[(uint32_t)(i + 1) & m], x2 = p->buf[(uint32_t)(i + 2) & m];
    const float c = 0.5f * (x1 - xm1);
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + 0.5f * (x2 - x0);
    const float b = w + a;
    return ((a * t - b) * t + c) * t + x0;
}

/* One sample in: the ring and the attack detector are fed whatever the engine does (so an engage
   always finds history). Returns 1 on a pick attack. */
static inline int pl_feed(Poly* p, float x)
{
    const int64_t now = p->written++;
    const uint32_t k = (uint32_t)now & (uint32_t)p->mask;
    const double xd = (double)x;
    const double hp = xd - p->hp_z1 + p->hp_a * p->hp_z2;
    const int64_t cell = now / p->cell_len;
    p->buf[k] = x;
    p->buf[k + (uint32_t)p->size] = x;
    p->hp_z1 = xd; p->hp_z2 = hp;
    p->e_hf = p->smooth_a * p->e_hf + (1.0 - p->smooth_a) * hp * hp;
    if (now % p->cell_len == 0 && now > 0) {              /* commit the finished cell */
        const int prev = (int)((cell - 1) % PL_HIST);
        p->min_hist[prev] = (float)p->min_acc;
        p->max_hist[prev] = (float)p->max_acc;
        p->min_acc = 1e9; p->max_acc = 0.0;
    }
    if (p->e_hf < p->min_acc) p->min_acc = p->e_hf;
    if (p->e_hf > p->max_acc) p->max_acc = p->e_hf;
    if (cell != p->recent_cell) {
        double lo = 1e9, hi = 0.0;
        p->recent_cell = cell;
        for (int back = PL_HIST_SKIP; back < PL_HIST; ++back) {
            const int c = (int)((cell - back + 4 * PL_HIST) % PL_HIST);
            if ((double)p->min_hist[c] < lo) lo = (double)p->min_hist[c];
            if ((double)p->max_hist[c] > hi) hi = (double)p->max_hist[c];
        }
        p->recent_min = lo; p->recent_max = hi;
    }
    return p->e_hf > 1e-7 && p->e_hf > p->recent_min * 7.94 && p->e_hf > p->recent_max * 3.98;
}

/* The shifted sample for the one just fed (`onset` is what pl_feed returned), mixed with the dry held
   by the floor: dry 0 is the pure shift. */
static inline float pl_shift(Poly* p, int onset, float dry)
{
    const int64_t now = p->written - 1;
    const double ratio = p->ratio;
    const double drift = ratio > 1.0 ? ratio - 1.0 : 1.0 - ratio;
    const double lead_drift = drift * (double)(p->search_lead_now + 4);
    const int lead_drift_i = (int)ceil(lead_drift);
    const double delay = (double)now - p->ra;
    int guard = (int)((ratio > 1.0 ? ratio - 1.0 : 0.0) * (double)p->fade_hi) + 4;
    int land_lo = p->d_min;
    float gain_a = 1.0f, gain_b = 0.0f, wet;
    if (guard < p->d_min) guard = p->d_min;
    if (ratio > 1.0) {
        land_lo = guard + (int)ceil(drift * (double)p->fade_hi) + lead_drift_i + 2;
        if (land_lo > p->d_max) land_lo = p->d_max;
    }
    if (!p->fading) {
        if (onset && now - p->last_onset > p->refractory && delay > (double)(land_lo + p->onset_span)) {
            /* an attack: the tap goes to the front of the buffer. A small search, run at once. */
            const int hi = land_lo + p->onset_span < p->d_max ? land_lo + p->onset_span : p->d_max;
            p->last_onset = now;
            pl_begin_search(p, land_lo, hi, 0);
            pl_step_search(p, p->search.per_sample);
            pl_start_fade(p, p->onset_fade_len);
            /* the attack becomes the reference: a re-trigger needs a fresh dip */
            for (int i = 0; i < PL_HIST; ++i) p->min_hist[i] = p->max_hist[i] = (float)p->e_hf;
            p->min_acc = p->max_acc = p->e_hf;
            p->recent_cell = -1;
        } else if (ratio < 1.0) {
            /* downshift: the tap falls back toward the end; the search is planned a lead early */
            if (!p->search.active && !p->search.ready && delay >= (double)p->d_max - lead_drift) {
                const int fade_drift = (int)ceil(drift * (double)p->fade_min_len);
                int lo = land_lo - lead_drift_i, land_hi = p->d_max - fade_drift - lead_drift_i - 2, hi;
                if (lo < 4) lo = 4;
                if (land_hi < p->d_min) land_hi = p->d_min;
                hi = land_hi - lead_drift_i;
                pl_begin_search(p, lo, hi > lo ? hi : lo, p->search_lead_now);
            }
            if (p->search.ready && delay >= (double)p->d_max) {
                const double dest = delay - (double)p->search.result_jump;
                pl_start_fade(p, pl_fade_for(p, ((double)p->d_max - dest - lead_drift - 2.0) / drift));
            }
        } else if (ratio > 1.0) {
            /* upshift: the tap gains on the write head toward the guard */
            if (!p->search.active && !p->search.ready && delay <= (double)guard + lead_drift)
                pl_begin_search(p, land_lo + lead_drift_i, p->d_max + lead_drift_i, p->search_lead_now);
            if (p->search.ready && delay <= (double)guard) pl_start_fade(p, pl_fade_for(p, (double)p->fade_hi));
        }
    }
    if (p->search.active) pl_step_search(p, p->search.per_sample);

    /* a raised cosine; taps that do not correlate add in power, not amplitude, so the gains are
       normalised by how well the two match and the level holds through the fade */
    if (p->fading) {
        if (p->fade > 1.0) { gain_a = 0.0f; gain_b = 1.0f; }
        else {
            const double u = (0.5 - p->fade) * 3.14159265358979323846, u2 = u * u;
            const double s = u * (1.0 + u2 * (-1.0 / 6.0 + u2 * (1.0 / 120.0 + u2 * (-1.0 / 5040.0
                           + u2 * (1.0 / 362880.0 + u2 * (-1.0 / 39916800.0))))));
            float norm;
            gain_b = (float)(0.5 - 0.5 * s);
            gain_a = 1.0f - gain_b;
            norm = sqrtf(gain_a * gain_a + gain_b * gain_b + (float)p->fade_ncc * ((gain_a + gain_a) * gain_b));
            gain_a /= norm; gain_b /= norm;
        }
        p->fade += p->fade_inc;
    }
    wet = pl_read(p, p->ra);
    if (p->fading) {
        wet = wet * gain_a + gain_b * pl_read(p, p->rb);
        if (p->fade >= 1.0) { p->ra = p->rb; p->fading = 0; }
    }
    p->ra += ratio;
    p->rb += ratio;
    return wet * (1.0f - dry) + p->buf[(uint32_t)(now - p->d_min) & (uint32_t)p->mask] * dry;
}

#endif /* WHAMMY_POLY_H */
