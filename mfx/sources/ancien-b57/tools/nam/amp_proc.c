/* the MFX amp as a filter: floats in on stdin, floats out on stdout.
   argv: voice gain master mid bass treble presence bright level cab m0..m24 */
#include "../../src/mfx.c"
int main(int argc, char **argv)
{
    if (argc < 11 + AMP_MATCH_N + 3 * AMP_XB_N) return 1;
    tanh_build();
    const int v = atoi(argv[1]);
    for (int k = 0; k < AMP_MATCH_N; ++k) AMP_MATCH[v][k] = (float)atof(argv[11 + k]);
    for (int k = 0; k < 3 * AMP_XB_N; ++k) AMP_XB[v][k / 3][k % 3] = (float)atof(argv[11 + AMP_MATCH_N + k]);
    static AmpBlock a; amp_init(&a, 48000.0f);
    const float gain = atof(argv[2]), master = atof(argv[3]), mid = atof(argv[4]);
    const float bass = atof(argv[5]), treble = atof(argv[6]), pres = atof(argv[7]);
    const float bright = atof(argv[8]), level = atof(argv[9]); const int cab = atoi(argv[10]);
    amp_update(&a, v, cab, gain, bass, mid, treble, pres, level, master, bright, 0.0f);
    static float buf[1 << 16];
    size_t n;
    while ((n = fread(buf, sizeof(float), 1 << 16, stdin)) > 0) {
        for (size_t i = 0; i < n; ++i) buf[i] = amp_run(&a, buf[i]);
        fwrite(buf, sizeof(float), n, stdout);
    }
    return 0;
}
