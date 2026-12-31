// See fmath.h. The constants and polynomial coefficients below are the fdlibm
// ones (Copyright (C) 1993 by Sun Microsystems, Inc. Permission to use, copy,
// modify, and distribute this software is freely granted, provided that this
// notice is preserved.)
#include "fmath.h"

#include <stdint.h>

namespace fm {
#ifdef SGP4_JS_MATH

extern "C" {
__attribute__((import_module("math"), import_name("sin"))) double js_sin(double);
__attribute__((import_module("math"), import_name("cos"))) double js_cos(double);
__attribute__((import_module("math"), import_name("cbrt"))) double js_cbrt(double);
__attribute__((import_module("math"), import_name("atan"))) double js_atan(double);
__attribute__((import_module("math"), import_name("atan2"))) double js_atan2(double, double);
__attribute__((import_module("math"), import_name("asin"))) double js_asin(double);
__attribute__((import_module("math"), import_name("acos"))) double js_acos(double);
__attribute__((import_module("math"), import_name("log"))) double js_log(double);
__attribute__((import_module("math"), import_name("exp"))) double js_exp(double);
__attribute__((import_module("math"), import_name("pow"))) double js_pow(double, double);
__attribute__((import_module("math"), import_name("fmod"))) double js_fmod(double, double);
}
double sin(double x) { return js_sin(x); }
double cos(double x) { return js_cos(x); }
void sincos(double x, double* s, double* c) {
  *s = js_sin(x);
  *c = js_cos(x);
}
double cbrt(double x) { return js_cbrt(x); }
double atan(double x) { return js_atan(x); }
double atan2(double y, double x) { return js_atan2(y, x); }
double asin(double x) { return js_asin(x); }
double acos(double x) { return js_acos(x); }
double log(double x) { return js_log(x); }
double exp(double x) { return js_exp(x); }
double pow(double x, double y) { return js_pow(x, y); }
double fmod(double x, double y) { return js_fmod(x, y); }

#else

namespace {

inline uint64_t bits(double x) { return __builtin_bit_cast(uint64_t, x); }
inline double from_bits(uint64_t u) { return __builtin_bit_cast(double, u); }
inline int32_t high_word(double x) { return (int32_t)(bits(x) >> 32); }
inline double with_high_word(double x, uint32_t hi) {
  return from_bits((bits(x) & 0xffffffffULL) | ((uint64_t)hi << 32));
}

// ---- sin and cos -----------------------------------------------------------

const double S1 = -1.66666666666666324348e-01, S2 = 8.33333333332248946124e-03,
             S3 = -1.98412698298579493134e-04, S4 = 2.75573137070700676789e-06,
             S5 = -2.50507602534068634195e-08, S6 = 1.58969099521155010221e-10;
const double C1 = 4.16666666666666019037e-02, C2 = -1.38888888888741095749e-03,
             C3 = 2.48015872894767294178e-05, C4 = -2.75573143513906633035e-07,
             C5 = 2.08757232129817482790e-09, C6 = -1.13596475577881948265e-11;

// sin(x + y) for |x| <= pi/4, y the tail of x. iy == 0 means y is zero.
inline double kernel_sin(double x, double y, int iy) {
  double z = x * x, v = z * x;
  double r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
  if (iy == 0) return x + v * (S1 + z * r);
  return x - ((z * (0.5 * y - v * r) - y) - v * S1);
}

// cos(x + y) for |x| <= pi/4.
inline double kernel_cos(double x, double y) {
  double z = x * x, w = z * z;
  double r = z * (C1 + z * (C2 + z * C3)) + w * w * (C4 + z * (C5 + z * C6));
  double hz = 0.5 * z;
  w = 1.0 - hz;
  return w + (((1.0 - w) - hz) + (z * r - x * y));
}

const double invpio2 = 6.36619772367581382433e-01, pio2_1 = 1.57079632673412561417e+00,
             pio2_1t = 6.07710050650619224932e-11, pio2_2 = 6.07710050630396597660e-11,
             pio2_2t = 2.02226624879595063154e-21, pio2_3 = 2.02226624871116645580e-21,
             pio2_3t = 8.47842766036889956997e-32;
const double TWO_PI = 6.28318530717958647693;

// x = n*pi/2 + y[0] + y[1] with |y[0] + y[1]| <= pi/4. Returns n.
// Cody and Waite with a 3 x 33 bit pi/2, as in fdlibm's medium case. Good to
// full precision for |x| < 2^19 * pi/2 (about 823000 radians). SGP4 angles stay
// far below that for any epoch offset this page uses; beyond it the argument is
// first folded with fmod, which costs accuracy but stays finite.
int rem_pio2(double x, double* y) {
  double t = fabs(x);
  if (t > 823549.0) {
    t = fmod(t, TWO_PI);
    x = x < 0 ? -t : t;
  }
  int32_t hx = high_word(x), ix = hx & 0x7fffffff;
  int n = (int)(t * invpio2 + 0.5);
  double fn = (double)n;
  double r = t - fn * pio2_1;
  double w = fn * pio2_1t;
  int j = ix >> 20;
  y[0] = r - w;
  int i = j - ((high_word(y[0]) >> 20) & 0x7ff);
  if (i > 16) {
    double tt = r;
    w = fn * pio2_2;
    r = tt - w;
    w = fn * pio2_2t - ((tt - r) - w);
    y[0] = r - w;
    i = j - ((high_word(y[0]) >> 20) & 0x7ff);
    if (i > 49) {
      tt = r;
      w = fn * pio2_3;
      r = tt - w;
      w = fn * pio2_3t - ((tt - r) - w);
      y[0] = r - w;
    }
  }
  y[1] = (r - y[0]) - w;
  if (hx < 0) {
    y[0] = -y[0];
    y[1] = -y[1];
    return -n;
  }
  return n;
}

// ---- atan -------------------------------------------------------------------

const double atanhi[] = {4.63647609000806093515e-01, 7.85398163397448278999e-01,
                         9.82793723247329054082e-01, 1.57079632679489655800e+00};
const double atanlo[] = {2.26987774529616870924e-17, 3.06161699786838301793e-17,
                         1.39033110312309984516e-17, 6.12323399573676603587e-17};
const double aT[] = {3.33333333333329318027e-01,  -1.99999999998764832476e-01,
                     1.42857142725034663711e-01,  -1.11111104054623557880e-01,
                     9.09088713343650656196e-02,  -7.69187620504482999495e-02,
                     6.66107313738753120669e-02,  -5.83357013379057348645e-02,
                     4.97687799461593236017e-02,  -3.65315727442169155270e-02,
                     1.62858201153657823623e-02};

const double PI = 3.1415926535897931160e+00, PI_LO = 1.2246467991473531772e-16,
             PI_O_2 = 1.5707963267948965580e+00, PI_O_4 = 7.8539816339744827900e-01;

// ---- log and exp ------------------------------------------------------------

const double ln2_hi = 6.93147180369123816490e-01, ln2_lo = 1.90821492927058770002e-10,
             two54 = 1.80143985094819840000e+16;
const double Lg1 = 6.666666666666735130e-01, Lg2 = 3.999999999940941908e-01,
             Lg3 = 2.857142874366239149e-01, Lg4 = 2.222219843214978396e-01,
             Lg5 = 1.818357216161805012e-01, Lg6 = 1.531383769920937332e-01,
             Lg7 = 1.479819860511658591e-01;

const double halF[2] = {0.5, -0.5};
const double o_threshold = 7.09782712893383973096e+02, u_threshold = -7.45133219101941108420e+02;
const double ln2HI[2] = {6.93147180369123816490e-01, -6.93147180369123816490e-01};
const double ln2LO[2] = {1.90821492927058770002e-10, -1.90821492927058770002e-10};
const double invln2 = 1.44269504088896338700e+00;
const double P1 = 1.66666666666666019037e-01, P2 = -2.77777777770155933842e-03,
             P3 = 6.61375632143793436117e-05, P4 = -1.65339022054652515390e-06,
             P5 = 4.13813679705723846039e-08;

inline double scalbn_int(double y, int k) {
  // Multiply by 2^k for -1074 < k < 1024 without overflow in the intermediate.
  if (k > 1023) {
    y *= from_bits(0x7fe0000000000000ULL);  // 2^1023
    k -= 1023;
  } else if (k < -1022) {
    y *= from_bits(0x0010000000000000ULL) * from_bits(0x4340000000000000ULL);  // 2^-1022 * 2^53
    k += 1022 - 53;
    if (k < -1022) {
      y *= from_bits(0x0010000000000000ULL) * from_bits(0x4340000000000000ULL);
      k += 1022 - 53;
      if (k < -1022) k = -1022;
    }
  }
  return y * from_bits((uint64_t)(0x3ff + k) << 52);
}

}  // namespace

double sin(double x) {
  int32_t ix = high_word(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return kernel_sin(x, 0.0, 0);
  if (ix >= 0x7ff00000) return x - x;
  double y[2];
  switch (rem_pio2(x, y) & 3) {
    case 0: return kernel_sin(y[0], y[1], 1);
    case 1: return kernel_cos(y[0], y[1]);
    case 2: return -kernel_sin(y[0], y[1], 1);
    default: return -kernel_cos(y[0], y[1]);
  }
}

double cos(double x) {
  int32_t ix = high_word(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) return kernel_cos(x, 0.0);
  if (ix >= 0x7ff00000) return x - x;
  double y[2];
  switch (rem_pio2(x, y) & 3) {
    case 0: return kernel_cos(y[0], y[1]);
    case 1: return -kernel_sin(y[0], y[1], 1);
    case 2: return -kernel_cos(y[0], y[1]);
    default: return kernel_sin(y[0], y[1], 1);
  }
}

void sincos(double x, double* s, double* c) {
  int32_t ix = high_word(x) & 0x7fffffff;
  if (ix <= 0x3fe921fb) {
    *s = kernel_sin(x, 0.0, 0);
    *c = kernel_cos(x, 0.0);
    return;
  }
  if (ix >= 0x7ff00000) {
    *s = *c = x - x;
    return;
  }
  double y[2];
  int n = rem_pio2(x, y);
  double sn = kernel_sin(y[0], y[1], 1), cs = kernel_cos(y[0], y[1]);
  switch (n & 3) {
    case 0: *s = sn; *c = cs; break;
    case 1: *s = cs; *c = -sn; break;
    case 2: *s = -sn; *c = -cs; break;
    default: *s = -cs; *c = sn; break;
  }
}

// Cube root, after FreeBSD's s_cbrt.c (Sun Microsystems, 1993): a bit-level
// first guess, a polynomial to 23 bits, then one Newton step.
double cbrt(double x) {
  const uint32_t B1 = 715094163, B2 = 696219795;
  const double P0 = 1.87595182427177009643, P1 = -1.88497979543377169875,
               P2 = 1.621429720105354466140, P3 = -0.758397934778766047437,
               P4 = 0.145996192886612446982;
  uint64_t u = bits(x);
  uint32_t hx = (uint32_t)(u >> 32) & 0x7fffffff, sign = (uint32_t)(u >> 32) & 0x80000000;
  if (hx >= 0x7ff00000) return x + x;
  double t;
  if (hx < 0x00100000) {
    if ((hx | (uint32_t)u) == 0) return x;
    t = x * from_bits(0x4350000000000000ULL);  // 2^54
    uint32_t high = (uint32_t)(bits(t) >> 32) & 0x7fffffff;
    t = from_bits((uint64_t)(sign | (high / 3 + B2)) << 32);
  } else {
    t = from_bits((uint64_t)(sign | (hx / 3 + B1)) << 32);
  }
  double r = (t * t) * (t / x);
  t = t * ((P0 + r * (P1 + r * P2)) + ((r * r) * r) * (P3 + r * P4));
  t = from_bits((bits(t) + 0x80000000ULL) & 0xffffffffc0000000ULL);
  double s = t * t;
  r = x / s;
  double w = t + t;
  r = (r - t) / (w + r);
  return t + t * r;
}

double atan(double x) {
  int32_t hx = high_word(x), ix = hx & 0x7fffffff;
  int id;
  if (ix >= 0x44100000) {  // |x| >= 2^66
    if (x != x) return x + x;
    return hx > 0 ? atanhi[3] + atanlo[3] : -atanhi[3] - atanlo[3];
  }
  if (ix < 0x3fdc0000) {           // |x| < 0.4375
    if (ix < 0x3e400000) return x;  // |x| < 2^-27
    id = -1;
  } else {
    x = fabs(x);
    if (ix < 0x3ff30000) {    // |x| < 1.1875
      if (ix < 0x3fe60000) {  // 7/16 <= |x| < 11/16
        id = 0;
        x = (2.0 * x - 1.0) / (2.0 + x);
      } else {  // 11/16 <= |x| < 19/16
        id = 1;
        x = (x - 1.0) / (x + 1.0);
      }
    } else if (ix < 0x40038000) {  // |x| < 2.4375
      id = 2;
      x = (x - 1.5) / (1.0 + 1.5 * x);
    } else {  // 2.4375 <= |x| < 2^66
      id = 3;
      x = -1.0 / x;
    }
  }
  double z = x * x, w = z * z;
  double s1 = z * (aT[0] + w * (aT[2] + w * (aT[4] + w * (aT[6] + w * (aT[8] + w * aT[10])))));
  double s2 = w * (aT[1] + w * (aT[3] + w * (aT[5] + w * (aT[7] + w * aT[9]))));
  if (id < 0) return x - x * (s1 + s2);
  z = atanhi[id] - ((x * (s1 + s2) - atanlo[id]) - x);
  return hx < 0 ? -z : z;
}

double atan2(double y, double x) {
  if (x != x || y != y) return x + y;
  uint64_t ux = bits(x), uy = bits(y);
  int32_t hx = (int32_t)(ux >> 32), ix = hx & 0x7fffffff;
  int32_t hy = (int32_t)(uy >> 32), iy = hy & 0x7fffffff;
  uint32_t lx = (uint32_t)ux, ly = (uint32_t)uy;
  if (x == 1.0) return atan(y);
  int m = ((hy >> 31) & 1) | ((hx >> 30) & 2);  // 2*sign(x) + sign(y)
  if ((iy | ly) == 0) {                          // y == 0
    switch (m) {
      case 0:
      case 1: return y;
      case 2: return PI;
      default: return -PI;
    }
  }
  if ((ix | lx) == 0) return hy < 0 ? -PI_O_2 : PI_O_2;
  if (ix == 0x7ff00000) {
    if (iy == 0x7ff00000) {
      switch (m) {
        case 0: return PI_O_4;
        case 1: return -PI_O_4;
        case 2: return 3.0 * PI_O_4;
        default: return -3.0 * PI_O_4;
      }
    }
    switch (m) {
      case 0: return 0.0;
      case 1: return -0.0;
      case 2: return PI;
      default: return -PI;
    }
  }
  if (iy == 0x7ff00000) return hy < 0 ? -PI_O_2 : PI_O_2;
  int k = (iy - ix) >> 20;
  double z;
  if (k > 60) {
    z = PI_O_2 + 0.5 * PI_LO;
    m &= 1;
  } else if (hx < 0 && k < -60) {
    z = 0.0;
  } else {
    z = atan(fabs(y / x));
  }
  switch (m) {
    case 0: return z;
    case 1: return -z;
    case 2: return PI - (z - PI_LO);
    default: return (z - PI_LO) - PI;
  }
}

double asin(double x) { return atan2(x, sqrt((1.0 - x) * (1.0 + x))); }
double acos(double x) { return atan2(sqrt((1.0 - x) * (1.0 + x)), x); }

double log(double x) {
  uint64_t u = bits(x);
  int32_t hx = (int32_t)(u >> 32);
  uint32_t lx = (uint32_t)u;
  int k = 0;
  if (hx < 0x00100000) {  // x < 2^-1022
    if (((hx & 0x7fffffff) | lx) == 0) return -two54 / 0.0;
    if (hx < 0) return (x - x) / 0.0;
    k -= 54;
    x *= two54;
    hx = high_word(x);
  }
  if (hx >= 0x7ff00000) return x + x;
  k += (hx >> 20) - 1023;
  hx &= 0x000fffff;
  int32_t i = (hx + 0x95f64) & 0x100000;
  x = with_high_word(x, (uint32_t)(hx | (i ^ 0x3ff00000)));
  k += (i >> 20);
  double f = x - 1.0;
  double dk;
  if ((0x000fffff & (2 + hx)) < 3) {  // -2^-20 <= f < 2^-20
    if (f == 0.0) {
      if (k == 0) return 0.0;
      dk = (double)k;
      return dk * ln2_hi + dk * ln2_lo;
    }
    double R = f * f * (0.5 - 0.33333333333333333 * f);
    if (k == 0) return f - R;
    dk = (double)k;
    return dk * ln2_hi - ((R - dk * ln2_lo) - f);
  }
  double s = f / (2.0 + f);
  dk = (double)k;
  double z = s * s;
  i = hx - 0x6147a;
  double w = z * z;
  int32_t j = 0x6b851 - hx;
  double t1 = w * (Lg2 + w * (Lg4 + w * Lg6));
  double t2 = z * (Lg1 + w * (Lg3 + w * (Lg5 + w * Lg7)));
  i |= j;
  double R = t2 + t1;
  if (i > 0) {
    double hfsq = 0.5 * f * f;
    if (k == 0) return f - (hfsq - s * (hfsq + R));
    return dk * ln2_hi - ((hfsq - (s * (hfsq + R) + dk * ln2_lo)) - f);
  }
  if (k == 0) return f - s * (f - R);
  return dk * ln2_hi - ((s * (f - R) - dk * ln2_lo) - f);
}

double exp(double x) {
  int32_t hx = high_word(x);
  int xsb = (hx >> 31) & 1;
  hx &= 0x7fffffff;
  double hi = 0.0, lo = 0.0;
  int k = 0;
  if (hx >= 0x40862E42) {  // |x| >= 709.78...
    if (hx >= 0x7ff00000) {
      if (x != x) return x + x;
      return xsb == 0 ? x : 0.0;
    }
    if (x > o_threshold) return from_bits(0x7ff0000000000000ULL);
    if (x < u_threshold) return 0.0;
  }
  if (hx > 0x3fd62e42) {    // |x| > 0.5 ln2
    if (hx < 0x3FF0A2B2) {  // |x| < 1.5 ln2
      hi = x - ln2HI[xsb];
      lo = ln2LO[xsb];
      k = 1 - xsb - xsb;
    } else {
      k = (int)(invln2 * x + halF[xsb]);
      double t = k;
      hi = x - t * ln2HI[0];
      lo = t * ln2LO[0];
    }
    x = hi - lo;
  } else if (hx < 0x3e300000) {  // |x| < 2^-28
    return 1.0 + x;
  }
  double t = x * x;
  double c = x - t * (P1 + t * (P2 + t * (P3 + t * (P4 + t * P5))));
  if (k == 0) return 1.0 - ((x * c) / (c - 2.0) - x);
  double y = 1.0 - ((lo - (x * c) / (2.0 - c)) - hi);
  return scalbn_int(y, k);
}

double pow(double x, double y) {
  if (y == 0.0) return 1.0;
  if (x == 1.0) return 1.0;
  if (x != x || y != y) return x + y;
  if (x < 0.0) {
    // defined only for integer y; SGP4 reaches this with pow(tsi, 4) for orbits
    // whose perigee is below the surface
    if (trunc(y) != y) return (x - x) / 0.0;
    double r = pow(-x, y);
    double half = 0.5 * y;
    return trunc(half) == half || fabs(y) >= 9007199254740992.0 ? r : -r;
  }
  if (x == 0.0) return y > 0 ? 0.0 : from_bits(0x7ff0000000000000ULL);
  // x^(2/3), the semi-major axis from the mean motion, twice per propagation
  if (fabs(y) == 2.0 / 3.0) {
    double c = cbrt(x);
    return y > 0 ? c * c : 1.0 / (c * c);
  }
  // Integer and half-integer exponents (SGP4 uses 4, 3.5 and 1.5) by repeated
  // squaring, which keeps the error to a couple of ulp; exp(y log x) would
  // carry the rounding of y log x into the result.
  double ay = fabs(y);
  if (ay <= 64.0 && trunc(2.0 * ay) == 2.0 * ay) {
    int k = (int)ay;
    double r = 1.0, b = x;
    for (int e = k; e; e >>= 1) {
      if (e & 1) r *= b;
      b *= b;
    }
    if (ay != (double)k) r *= sqrt(x);
    return y < 0 ? 1.0 / r : r;
  }
  return exp(y * log(x));
}

double fmod(double x, double y) {
  uint64_t uxi = bits(x), uyi = bits(y);
  int ex = (int)(uxi >> 52 & 0x7ff), ey = (int)(uyi >> 52 & 0x7ff);
  uint64_t sx = uxi >> 63;
  uint64_t i;
  if ((uyi << 1) == 0 || (uyi << 1) > (0x7ffULL << 53) || ex == 0x7ff) return (x * y) / (x * y);
  if ((uxi << 1) <= (uyi << 1)) {
    if ((uxi << 1) == (uyi << 1)) return 0.0 * x;
    return x;
  }
  if (!ex) {
    for (i = uxi << 12; i >> 63 == 0; ex--, i <<= 1) {}
    uxi <<= -ex + 1;
  } else {
    uxi &= ~0ULL >> 12;
    uxi |= 1ULL << 52;
  }
  if (!ey) {
    for (i = uyi << 12; i >> 63 == 0; ey--, i <<= 1) {}
    uyi <<= -ey + 1;
  } else {
    uyi &= ~0ULL >> 12;
    uyi |= 1ULL << 52;
  }
  for (; ex > ey; ex--) {
    i = uxi - uyi;
    if (i >> 63 == 0) {
      if (i == 0) return 0.0 * x;
      uxi = i;
    }
    uxi <<= 1;
  }
  i = uxi - uyi;
  if (i >> 63 == 0) {
    if (i == 0) return 0.0 * x;
    uxi = i;
  }
  for (; uxi >> 52 == 0; uxi <<= 1, ex--) {}
  if (ex > 0) {
    uxi -= 1ULL << 52;
    uxi |= (uint64_t)ex << 52;
  } else {
    uxi >>= -ex + 1;
  }
  uxi |= sx << 63;
  return from_bits(uxi);
}

#endif  // SGP4_JS_MATH

}  // namespace fm
