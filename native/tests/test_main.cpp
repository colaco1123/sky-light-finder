// Native unit tests for the SGP4 core: the elementary functions against the
// host libm, SGP4 against vectors recorded from satellite.js, the batch
// interface, and the allocator. Run through CTest; exits non-zero on failure.
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "batch.h"
#include "fmath.h"
#include "heap.h"
#include "sgp4.h"
#include "sgp4_vectors.h"

namespace {

int g_failures = 0, g_checks = 0;

#define CHECK(cond, ...)                                     \
  do {                                                       \
    g_checks++;                                              \
    if (!(cond)) {                                           \
      g_failures++;                                          \
      std::printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
      std::printf(__VA_ARGS__);                              \
      std::printf("\n");                                     \
    }                                                        \
  } while (0)

// Deterministic uniform numbers in [lo, hi).
struct Rng {
  uint64_t s = 0x9e3779b97f4a7c15ULL;
  double next(double lo, double hi) {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return lo + (hi - lo) * (double)(s >> 11) * (1.0 / 9007199254740992.0);
  }
};

int64_t ordered(double x) {
  int64_t i;
  std::memcpy(&i, &x, 8);
  return i < 0 ? INT64_MIN - i : i;
}
// Distance in units in the last place.
int64_t ulps(double a, double b) {
  if (std::isnan(a) && std::isnan(b)) return 0;
  int64_t d = ordered(a) - ordered(b);
  return d < 0 ? -d : d;
}

template <typename F, typename G>
int64_t worst_ulps(F mine, G ref, double lo, double hi, int n) {
  Rng rng;
  int64_t worst = 0;
  for (int i = 0; i < n; i++) {
    double x = rng.next(lo, hi);
    int64_t u = ulps(mine(x), ref(x));
    if (u > worst) worst = u;
  }
  return worst;
}

void test_math() {
  const int n = 200000;
  struct Range {
    double lo, hi;
  };
  for (Range r : {Range{-0.78, 0.78}, Range{-10, 10}, Range{-5000, 5000}, Range{-8e5, 8e5}}) {
    int64_t s = worst_ulps(fm::sin, [](double x) { return std::sin(x); }, r.lo, r.hi, n);
    int64_t c = worst_ulps(fm::cos, [](double x) { return std::cos(x); }, r.lo, r.hi, n);
    std::printf("  sin/cos on [%g, %g]: worst %" PRId64 " / %" PRId64 " ulp\n", r.lo, r.hi, s, c);
    CHECK(s <= 1 && c <= 1, "sin %" PRId64 " cos %" PRId64, s, c);
  }
  {
    Rng r2;
    int bad = 0;
    for (int i = 0; i < n; i++) {
      double x = r2.next(-1e4, 1e4), sn, cs;
      fm::sincos(x, &sn, &cs);
      if (sn != fm::sin(x) || cs != fm::cos(x)) bad++;
    }
    CHECK(bad == 0, "%d sincos results differ from sin and cos", bad);
  }
  // glibc's double cbrt is itself off by up to a few ulp, so compare with the long double one
  auto cbrt_ref = [](double x) { return (double)std::cbrt((long double)x); };
  int64_t cb = worst_ulps(fm::cbrt, cbrt_ref, -1e6, 1e6, n);
  int64_t cb2 = worst_ulps(fm::cbrt, cbrt_ref, 0.5, 30, n);
  std::printf("  cbrt %" PRId64 " / %" PRId64 " ulp\n", cb, cb2);
  const int64_t cbrt_tol = sizeof(long double) > 8 ? 1 : 4;
  CHECK(cb <= cbrt_tol && cb2 <= cbrt_tol, "cbrt %" PRId64 " %" PRId64, cb, cb2);
  int64_t a = worst_ulps(fm::atan, [](double x) { return std::atan(x); }, -50, 50, n);
  CHECK(a <= 1, "atan %" PRId64, a);
  Rng rng;
  int64_t worst2 = 0;
  for (int i = 0; i < n; i++) {
    double y = rng.next(-1e4, 1e4), x = rng.next(-1e4, 1e4);
    int64_t u = ulps(fm::atan2(y, x), std::atan2(y, x));
    if (u > worst2) worst2 = u;
  }
  CHECK(worst2 <= 2, "atan2 %" PRId64, worst2);
  int64_t as = worst_ulps(fm::asin, [](double x) { return std::asin(x); }, -1, 1, n);
  int64_t ac = worst_ulps(fm::acos, [](double x) { return std::acos(x); }, -1, 1, n);
  std::printf("  atan %" PRId64 ", atan2 %" PRId64 ", asin %" PRId64 ", acos %" PRId64 " ulp\n", a, worst2, as, ac);
  CHECK(as <= 4 && ac <= 4, "asin %" PRId64 " acos %" PRId64, as, ac);
  int64_t lg = worst_ulps(fm::log, [](double x) { return std::log(x); }, 1e-6, 1e6, n);
  int64_t ex = worst_ulps(fm::exp, [](double x) { return std::exp(x); }, -700, 700, n);
  std::printf("  log %" PRId64 ", exp %" PRId64 " ulp\n", lg, ex);
  CHECK(lg <= 1 && ex <= 1, "log %" PRId64 " exp %" PRId64, lg, ex);

  // pow over the ranges SGP4 uses (bases near 1 to 20, exponents 2/3, 1.5, 3.5, 4)
  int64_t pw = 0;
  for (double y : {2.0 / 3.0, -2.0 / 3.0, 1.5, 3.5, 4.0}) {
    for (int i = 0; i < n / 5; i++) {
      double x = rng.next(0.01, 20);
      int64_t u = ulps(fm::pow(x, y), std::pow(x, y));
      if (u > pw) pw = u;
    }
  }
  std::printf("  pow %" PRId64 " ulp\n", pw);
  CHECK(pw <= 4, "pow %" PRId64, pw);
  CHECK(fm::pow(-2.0, 4.0) == 16.0 && fm::pow(-2.0, 3.0) == -8.0, "negative base");
  CHECK(std::isnan(fm::pow(-2.0, 0.5)), "negative base, fractional exponent");

  // fmod is exact
  int bad = 0;
  for (int i = 0; i < n; i++) {
    double x = rng.next(-1e6, 1e6), y = rng.next(0.1, 10);
    if (fm::fmod(x, y) != std::fmod(x, y)) bad++;
    if (fm::fmod(x, 6.283185307179586) != std::fmod(x, 6.283185307179586)) bad++;
  }
  CHECK(bad == 0, "%d fmod mismatches", bad);
  CHECK(fm::fmod(-0.0, 1.0) == 0.0 && std::signbit(fm::fmod(-0.0, 1.0)), "fmod(-0, 1)");
  CHECK(std::isnan(fm::fmod(1.0, 0.0)), "fmod by zero");
}

void test_vectors() {
  using namespace vectors;
  const int ncases = sizeof(kCases) / sizeof(kCases[0]);
  sgp4::Satrec recs[sizeof(kCases) / sizeof(kCases[0])];
  for (int c = 0; c < ncases; c++) {
    const double* e = kCases[c].el;
    sgp4::Elements el = {e[0], e[1], e[2], e[3], e[4], e[5], e[6], e[7]};
    int32_t err = sgp4::init(el, recs[c]);
    CHECK(err == kCases[c].init_error, "%s: init error %d, satellite.js %d", kCases[c].name, err, kCases[c].init_error);
  }
  double worst_r = 0, worst_v = 0;
  int compared = 0;
  for (const Vector& v : kVectors) {
    sgp4::State s;
    int32_t err = sgp4::propagate(recs[v.c], v.tsince, s);
    CHECK(err == v.error, "%s at %g min: error %d, satellite.js %d", kCases[v.c].name, v.tsince, err, v.error);
    if (err || v.error) continue;
    double dr = std::hypot(std::hypot(s.r[0] - v.r[0], s.r[1] - v.r[1]), s.r[2] - v.r[2]);
    double dv = std::hypot(std::hypot(s.v[0] - v.v[0], s.v[1] - v.v[1]), s.v[2] - v.v[2]);
    CHECK(dr < 1e-6, "%s at %g min: position off by %g km", kCases[v.c].name, v.tsince, dr);
    CHECK(dv < 1e-9, "%s at %g min: velocity off by %g km/s", kCases[v.c].name, v.tsince, dv);
    if (dr > worst_r) worst_r = dr;
    if (dv > worst_v) worst_v = dv;
    compared++;
  }
  std::printf("  %d states from %d element sets: worst %.3g mm, %.3g mm/s\n", compared, ncases,
              worst_r * 1e6, worst_v * 1e6);

  // Vallado's published values for 00005 (AIAA 2006-6753, sgp4-ver.out)
  sgp4::State s;
  sgp4::propagate(recs[0], 0.0, s);
  CHECK(std::fabs(s.r[0] - 7022.46529266) < 1e-5 && std::fabs(s.r[1] + 1400.08296755) < 1e-5 &&
            std::fabs(s.r[2] - 0.03995155) < 1e-5,
        "00005 at epoch: %.8f %.8f %.8f", s.r[0], s.r[1], s.r[2]);
  sgp4::propagate(recs[0], 360.0, s);
  CHECK(std::fabs(s.r[0] + 7154.03120202) < 1e-5 && std::fabs(s.r[1] + 3783.17682504) < 1e-5 &&
            std::fabs(s.r[2] + 3536.19412294) < 1e-5,
        "00005 at 360 min: %.8f %.8f %.8f", s.r[0], s.r[1], s.r[2]);

  for (const Sidereal& g : kSidereal) {
    double mine = sgp4::gstime(g.jd);
    CHECK(std::fabs(mine - g.gmst) < 1e-13, "gstime(%.6f) = %.17g, satellite.js %.17g", g.jd, mine, g.gmst);
  }

  // Look angles through the batch interface, the same entry point engine.js uses.
  for (const Look& l : kLooks) {
    double out[6];
    int32_t err;
    sgp4_look(&recs[l.c], 1, l.jd, kSiteLat, kSiteLon, kSiteHeight, out, &err);
    CHECK(err == 0, "%s: look error %d", kCases[l.c].name, err);
    CHECK(std::fabs(out[3] - l.az) < 1e-10 && std::fabs(out[4] - l.el) < 1e-10 && std::fabs(out[5] - l.range) < 1e-7,
          "%s: az %.12f el %.12f range %.9f, satellite.js %.12f %.12f %.9f", kCases[l.c].name, out[3], out[4], out[5],
          l.az, l.el, l.range);
  }
}

void test_batch() {
  using namespace vectors;
  const int n = sizeof(kCases) / sizeof(kCases[0]);
  double el[8 * n];
  for (int c = 0; c < n; c++) std::memcpy(el + 8 * c, kCases[c].el, sizeof(kCases[c].el));
  auto* recs = static_cast<sgp4::Satrec*>(sgp4_alloc(n * sgp4_satrec_size()));
  int32_t err[n];
  int ok = sgp4_init(el, n, recs, err);
  int expected = 0;
  for (int c = 0; c < n; c++) expected += kCases[c].init_error == 0;
  CHECK(ok == expected, "sgp4_init: %d usable, expected %d", ok, expected);

  // track() over several times must equal look() at each of those times.
  const int steps = 70;  // more than one block of 64
  double jds[steps];
  for (int k = 0; k < steps; k++) jds[k] = 2461401.5 + k * 15.0 / 86400.0;
  int32_t idx[] = {0, 3, 5, 8, 9};
  const int m = sizeof(idx) / sizeof(idx[0]);
  double* track = static_cast<double*>(sgp4_alloc(sizeof(double) * 6 * m * steps));
  int32_t* terr = static_cast<int32_t*>(sgp4_alloc(sizeof(int32_t) * m * steps));
  sgp4_track(recs, idx, m, jds, steps, kSiteLat, kSiteLon, kSiteHeight, track, terr);
  double look[6 * n];
  int32_t lerr[n];
  int mismatches = 0;
  for (int k = 0; k < steps; k++) {
    sgp4_look(recs, n, jds[k], kSiteLat, kSiteLon, kSiteHeight, look, lerr);
    for (int j = 0; j < m; j++) {
      const double* t = track + 6 * (j * steps + k);
      const double* l = look + 6 * idx[j];
      if (terr[j * steps + k] != lerr[idx[j]]) mismatches++;
      if (lerr[idx[j]] == 0 && std::memcmp(t, l, 6 * sizeof(double)) != 0) mismatches++;
    }
  }
  CHECK(mismatches == 0, "%d track/look mismatches", mismatches);

  double pv[6 * n];
  int32_t perr[n];
  sgp4_propagate(recs, n, jds[3], pv, perr);
  sgp4_look(recs, n, jds[3], kSiteLat, kSiteLon, kSiteHeight, look, lerr);
  for (int c = 0; c < n; c++) {
    CHECK(perr[c] == lerr[c], "propagate and look disagree on errors for %d", c);
    if (perr[c] == 0) CHECK(std::memcmp(pv + 6 * c, look + 6 * c, 3 * sizeof(double)) == 0, "positions differ for %d", c);
    else CHECK(std::isnan(pv[6 * c]), "failed rows are NaN");
  }
  sgp4_free(track);
  sgp4_free(terr);
  sgp4_free(recs);
}

void test_heap() {
  size_t before = heap::in_use();
  void* p[64];
  Rng rng;
  for (int round = 0; round < 50; round++) {
    for (int i = 0; i < 64; i++) {
      size_t bytes = (size_t)rng.next(1, 300000);
      p[i] = heap::alloc(bytes);
      CHECK(p[i] != nullptr && (reinterpret_cast<uintptr_t>(p[i]) & 15) == 0, "alloc %zu", bytes);
      std::memset(p[i], i, bytes < 64 ? bytes : 64);
    }
    for (int i = 0; i < 64; i++) {
      unsigned char* b = static_cast<unsigned char*>(p[i]);
      CHECK(b[0] == (unsigned char)i, "block %d overwritten", i);
    }
    for (int i = round % 2; i < 64; i += 2) heap::release(p[i]);
    for (int i = 1 - round % 2; i < 64; i += 2) heap::release(p[i]);
  }
  CHECK(heap::in_use() == before, "leaked %zu bytes", heap::in_use() - before);
  // after everything is freed, one big block must fit again without growing a lot
  void* big = heap::alloc(4 << 20);
  CHECK(big != nullptr, "big block");
  heap::release(big);
}

}  // namespace

int main() {
  sgp4_free(sgp4_alloc(16));  // installs the allocator's memory source
  std::printf("math\n");
  test_math();
  std::printf("sgp4 vectors\n");
  test_vectors();
  std::printf("batch interface\n");
  test_batch();
  std::printf("allocator\n");
  test_heap();
  std::printf("%d checks, %d failed\n", g_checks, g_failures);
  return g_failures ? 1 : 0;
}
