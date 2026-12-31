// Double precision elementary functions for the freestanding WebAssembly build.
//
// There is no libm in a freestanding wasm32 target, so the few functions SGP4
// needs are implemented here. sin, cos, atan, log and exp follow the classic
// fdlibm algorithms (Sun Microsystems, 1993), which is also what V8 uses for
// Math.*, so results agree with the JavaScript reference to about one ulp.
// sqrt, floor, trunc and fabs map to single WebAssembly instructions.
//
// Build with -DSGP4_JS_MATH to import the transcendental functions from the
// host's Math object instead (used only to measure the cost of that choice).
#pragma once

namespace fm {

inline double sqrt(double x) { return __builtin_sqrt(x); }
inline double floor(double x) { return __builtin_floor(x); }
inline double trunc(double x) { return __builtin_trunc(x); }
inline double fabs(double x) { return __builtin_fabs(x); }

double sin(double x);
double cos(double x);
// sin and cos of the same angle with one argument reduction.
void sincos(double x, double* s, double* c);
double cbrt(double x);
double atan(double x);
double atan2(double y, double x);
double asin(double x);
double acos(double x);
double log(double x);
double exp(double x);
// x**y as exp(y log x): within a few ulp for the moderate exponents SGP4 uses.
// A negative x works for integer y; x == 0 gives 0 or inf.
double pow(double x, double y);
// Exact IEEE remainder with the sign of x, the same as C fmod and JavaScript %.
double fmod(double x, double y);

}  // namespace fm
