/* sub-math.h — the little mathematics a plugin needs when the binary may link libc only (no libm on the
 * Dwarf builds): logarithm, exponential, sine and cosine, square root. Double precision, written for
 * coefficient and display work (a few calls per block), not for the sample loop.
 */
#ifndef SUB_MATH_H
#define SUB_MATH_H
#include <stdint.h>
#include <string.h>

#define SM_PI 3.14159265358979323846

/* natural logarithm, x > 0 : the exponent comes out of the bits, the rest is the atanh series */
static inline double sm_log(double x)
{
    uint64_t u; int e; double m, z, z2;
    if (!(x > 0.0)) return -745.0;
    memcpy(&u, &x, 8);
    e = (int)((u >> 52) & 0x7ff);
    if (e == 0) { x *= 4503599627370496.0; memcpy(&u, &x, 8); e = (int)((u >> 52) & 0x7ff) - 52; }
    e -= 1023;
    u = (u & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL;
    memcpy(&m, &u, 8);                                     /* 1 <= m < 2 */
    if (m > 1.4142135623730951) { m *= 0.5; ++e; }         /* 0.707 < m <= 1.414 : z stays small */
    z = (m - 1.0) / (m + 1.0); z2 = z * z;
    return (double)e * 0.6931471805599453
         + 2.0 * z * (1.0 + z2 * (1.0 / 3 + z2 * (1.0 / 5 + z2 * (1.0 / 7 + z2 * (1.0 / 9 + z2 * (1.0 / 11 + z2 / 13))))));
}
/* e^x */
static inline double sm_exp(double x)
{
    int k; double r, t; uint64_t u;
    if (x > 709.0) x = 709.0;
    if (x < -708.0) return 0.0;
    k = (int)(x * 1.4426950408889634 + (x < 0 ? -0.5 : 0.5));
    r = x - (double)k * 0.6931471805599453;                /* |r| <= 0.347 */
    t = 1.0 + r * (1.0 + r * (1.0 / 2 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120 + r * (1.0 / 720 + r * (1.0 / 5040
        + r * (1.0 / 40320 + r * (1.0 / 362880 + r / 3628800)))))))));
    u = (uint64_t)(k + 1023) << 52;
    memcpy(&r, &u, 8);
    return t * r;
}
static inline double sm_sqrt(double x)
{
    double y;
    if (!(x > 0.0)) return 0.0;
    y = sm_exp(0.5 * sm_log(x));
    y = 0.5 * (y + x / y);
    return 0.5 * (y + x / y);
}
/* sine and cosine, any angle : folded to a quarter turn, then Taylor */
static inline double sm_sin_q(double x)                     /* |x| <= pi/4 */
{
    const double x2 = x * x;
    return x * (1.0 - x2 / 6 * (1.0 - x2 / 20 * (1.0 - x2 / 42 * (1.0 - x2 / 72 * (1.0 - x2 / 110 * (1.0 - x2 / 156))))));
}
static inline double sm_cos_q(double x)
{
    const double x2 = x * x;
    return 1.0 - x2 / 2 * (1.0 - x2 / 12 * (1.0 - x2 / 30 * (1.0 - x2 / 56 * (1.0 - x2 / 90 * (1.0 - x2 / 132 * (1.0 - x2 / 182))))));
}
static inline void sm_sincos(double x, double* s, double* c)
{
    double q = x * (2.0 / SM_PI), r, ss, cc;
    long long n = (long long)(q + (q < 0 ? -0.5 : 0.5));
    r = x - (double)n * (SM_PI / 2);
    ss = sm_sin_q(r); cc = sm_cos_q(r);
    switch ((int)(n & 3)) {
    case 0:  *s = ss;  *c = cc;  break;
    case 1:  *s = cc;  *c = -ss; break;
    case 2:  *s = -ss; *c = -cc; break;
    default: *s = -cc; *c = ss;  break;
    }
}
static inline double sm_db_pow(double p) { return 4.342944819032518 * sm_log(p > 1e-30 ? p : 1e-30); }   /* 10 log10(p) */
static inline double sm_from_db(double db) { return sm_exp(db * 0.1151292546497023); }                    /* 10^(db/20) */

#endif
