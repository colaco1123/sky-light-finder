// Batch interface: the functions engine.js calls through WebAssembly.
//
// A catalogue is initialised once into an array of Satrec in linear memory.
// Each call then propagates every satellite (or a chosen subset over a series
// of times) and writes plain double arrays that JavaScript reads directly, so
// there is one boundary crossing per batch instead of one per satellite.
//
// Times are passed as UTC Julian dates computed in JavaScript with the same
// formula satellite.js uses, so tsince matches the JavaScript path bit for bit.
#include "batch.h"

#include "fmath.h"
#include "heap.h"
#include "sgp4.h"

#ifdef __wasm__
extern "C" unsigned char __heap_base;
namespace {
void* wasm_grow(size_t bytes) {
  static bool first = true;
  const size_t page = 65536;
  if (first) {
    // the rest of the initial memory, after the stack and static data
    first = false;
    size_t start = reinterpret_cast<size_t>(&__heap_base);
    size_t end = __builtin_wasm_memory_size(0) * page;
    if (end > start + bytes) return reinterpret_cast<void*>(start);
  }
  size_t pages = (bytes + page - 1) / page;
  long old = __builtin_wasm_memory_grow(0, pages);
  if (old < 0) return nullptr;
  return reinterpret_cast<void*>(static_cast<size_t>(old) * page);
}
heap::GrowFn const kGrow = wasm_grow;
}  // namespace
#else
#include <stdlib.h>
namespace {
void* native_grow(size_t bytes) { return malloc(bytes); }
heap::GrowFn const kGrow = native_grow;
}  // namespace
#endif

namespace {

void ensure_heap() {
  static bool installed = false;
  if (!installed) {
    heap::set_grow(kGrow);
    installed = true;
  }
}

const double kMinutesPerDay = 1440.0;

}  // namespace

extern "C" {

void* sgp4_alloc(uint32_t bytes) {
  ensure_heap();
  return heap::alloc(bytes);
}

void sgp4_free(void* p) { heap::release(p); }

uint32_t sgp4_satrec_size(void) { return sizeof(sgp4::Satrec); }

int32_t sgp4_init(const double* el, int32_t n, sgp4::Satrec* recs, int32_t* err) {
  int32_t ok = 0;
  for (int32_t i = 0; i < n; i++) {
    const double* e = el + 8 * i;
    sgp4::Elements in = {e[0], e[1], e[2], e[3], e[4], e[5], e[6], e[7]};
    err[i] = sgp4::init(in, recs[i]);
    if (err[i] == 0) ok++;
  }
  return ok;
}

void sgp4_propagate(sgp4::Satrec* recs, int32_t n, double jd, double* out, int32_t* err) {
  sgp4::State s;
  for (int32_t i = 0; i < n; i++) {
    double tsince = (jd - recs[i].jdsatepoch) * kMinutesPerDay;
    err[i] = sgp4::propagate(recs[i], tsince, s);
    double* o = out + 6 * i;
    if (err[i]) {
      for (int k = 0; k < 6; k++) o[k] = __builtin_nan("");
      continue;
    }
    o[0] = s.r[0];
    o[1] = s.r[1];
    o[2] = s.r[2];
    o[3] = s.v[0];
    o[4] = s.v[1];
    o[5] = s.v[2];
  }
}

void sgp4_look(sgp4::Satrec* recs, int32_t n, double jd, double lat, double lon, double height,
               double* out, int32_t* err) {
  sgp4::Site site;
  sgp4::make_site(lat, lon, height, site);
  double sg, cg;
  fm::sincos(sgp4::gstime(jd), &sg, &cg);
  sgp4::State s;
  for (int32_t i = 0; i < n; i++) {
    double tsince = (jd - recs[i].jdsatepoch) * kMinutesPerDay;
    err[i] = sgp4::propagate(recs[i], tsince, s);
    double* o = out + 6 * i;
    if (err[i]) {
      for (int k = 0; k < 6; k++) o[k] = __builtin_nan("");
      continue;
    }
    o[0] = s.r[0];
    o[1] = s.r[1];
    o[2] = s.r[2];
    sgp4::look(site, s.r, sg, cg, o[3], o[4], o[5]);
  }
}

void sgp4_track(sgp4::Satrec* recs, const int32_t* idx, int32_t m, const double* jds,
                int32_t steps, double lat, double lon, double height, double* out, int32_t* err) {
  sgp4::Site site;
  sgp4::make_site(lat, lon, height, site);
  sgp4::State s;
  // The sidereal angle depends only on the time, so it is worked out once per step.
  // Stack space is small, so do it in blocks of 64 steps.
  double sg[64], cg[64];
  for (int32_t k0 = 0; k0 < steps; k0 += 64) {
    int32_t kn = steps - k0 < 64 ? steps - k0 : 64;
    for (int32_t k = 0; k < kn; k++) fm::sincos(sgp4::gstime(jds[k0 + k]), &sg[k], &cg[k]);
    for (int32_t j = 0; j < m; j++) {
      sgp4::Satrec& rec = recs[idx[j]];
      for (int32_t k = 0; k < kn; k++) {
        int32_t slot = j * steps + k0 + k;
        double tsince = (jds[k0 + k] - rec.jdsatepoch) * kMinutesPerDay;
        int32_t e = sgp4::propagate(rec, tsince, s);
        err[slot] = e;
        double* o = out + 6 * slot;
        if (e) {
          for (int c = 0; c < 6; c++) o[c] = __builtin_nan("");
          continue;
        }
        o[0] = s.r[0];
        o[1] = s.r[1];
        o[2] = s.r[2];
        sgp4::look(site, s.r, sg[k], cg[k], o[3], o[4], o[5]);
      }
    }
  }
}

double sgp4_gstime(double jd) { return sgp4::gstime(jd); }

}  // extern "C"
