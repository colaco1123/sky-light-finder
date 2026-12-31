// C interface exported from the WebAssembly module (and linked by the native tests).
#pragma once

#include <stdint.h>

#include "sgp4.h"

extern "C" {

// Memory for the arrays below. Returns nullptr when memory runs out.
void* sgp4_alloc(uint32_t bytes);
void sgp4_free(void* p);
uint32_t sgp4_satrec_size(void);

// el: n rows of 8 doubles, in the order of sgp4::Elements. Writes n records and
// n error codes (the error at the epoch). Returns the number without error.
int32_t sgp4_init(const double* el, int32_t n, sgp4::Satrec* recs, int32_t* err);

// All n satellites at UTC Julian date jd. out: 6 doubles per satellite
// (TEME x, y, z in km, vx, vy, vz in km/s); NaN where err != 0.
void sgp4_propagate(sgp4::Satrec* recs, int32_t n, double jd, double* out, int32_t* err);

// As sgp4_propagate, plus the view from a geodetic observer (lat, lon in rad,
// height in km). out: x, y, z (km), azimuth (rad), elevation (rad), range (km).
void sgp4_look(sgp4::Satrec* recs, int32_t n, double jd, double lat, double lon, double height,
               double* out, int32_t* err);

// The satellites idx[0..m) at each of steps Julian dates. out holds m*steps
// rows in the layout of sgp4_look, satellite major; err holds m*steps codes.
void sgp4_track(sgp4::Satrec* recs, const int32_t* idx, int32_t m, const double* jds,
                int32_t steps, double lat, double lon, double height, double* out, int32_t* err);

double sgp4_gstime(double jd);
}
