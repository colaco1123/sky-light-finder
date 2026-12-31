// SGP4/SDP4 orbit propagation, after Vallado, Crawford, Hujsak and Kelso,
// "Revisiting Spacetrack Report #3", AIAA 2006-6753, with WGS-72 constants and
// the improved ("i") operation mode. The arithmetic follows satellite.js 7.2
// (shared/vendor/satellite.js) term by term, so both give the same positions
// to well under a millimetre.
#pragma once

#include <stdint.h>

namespace sgp4 {

enum Error : int32_t {
  kOk = 0,
  kMeanEccentricity = 1,       // mean eccentricity out of range
  kMeanMotion = 2,             // mean motion below zero
  kPerturbedEccentricity = 3,  // perturbed eccentricity out of range
  kSemiLatusRectum = 4,        // semi-latus rectum below zero
  kDecayed = 6,                // orbit has decayed (radius below one Earth radius)
};

// Orbital elements in the units SGP4 takes them.
struct Elements {
  double jdsatepoch;  // Julian date of the epoch (UTC)
  double bstar;       // drag term, 1/earth radii
  double ecco;        // eccentricity
  double argpo;       // argument of perigee, rad
  double inclo;       // inclination, rad
  double mo;          // mean anomaly, rad
  double no_kozai;    // mean motion, rad/min (Kozai convention, as in TLE/OMM data)
  double nodeo;       // right ascension of the ascending node, rad
};

struct Satrec {
  // elements, after initialisation (no is the un-Kozai'd mean motion)
  double jdsatepoch, bstar, ecco, argpo, inclo, mo, no, nodeo;
  int32_t isimp, deep, irez, error;
  // near-earth
  double aycof, con41, cc1, cc4, cc5, d2, d3, d4, delmo, eta, argpdot, omgcof, sinmao, t2cof,
      t3cof, t4cof, t5cof, x1mth2, x7thm1, mdot, nodedot, xlcof, xmcof, nodecf, gsto;
  // deep space
  double d2201, d2211, d3210, d3222, d4410, d4422, d5220, d5232, d5421, d5433, dedt, del1, del2,
      del3, didt, dmdt, dnodt, domdt, e3, ee2, peo, pgho, pho, pinco, plo, se2, se3, sgh2, sgh3,
      sgh4, sh2, sh3, si2, si3, sl2, sl3, sl4, xfact, xgh2, xgh3, xgh4, xh2, xh3, xi2, xi3, xl2,
      xl3, xl4, xlamo, zmol, zmos;
  // resonance integrator state, cached between calls as in the reference code
  double atime, xli, xni;
};

struct State {
  double r[3];  // TEME position, km
  double v[3];  // TEME velocity, km/s
};

// Initialises rec from the elements and propagates to the epoch once, as
// satellite.js does. Returns rec.error (kOk when usable).
int32_t init(const Elements& el, Satrec& rec);

// Propagates to tsince minutes from the epoch. Returns an Error; on any error
// the state is left untouched (satellite.js returns null in the same cases).
int32_t propagate(Satrec& rec, double tsince, State& out);

// Greenwich mean sidereal time (IAU 1982), radians, from a UT1 Julian date.
double gstime(double jdut1);

// Look angles from a geodetic observer (WGS-84) to a TEME position.
struct Site {
  double lat, lon, height;  // rad, rad, km
  double x, y, z;           // earth-fixed position, km
  double slat, clat, slon, clon;
};
void make_site(double lat, double lon, double height, Site& site);
// sg, cg: sine and cosine of the Greenwich sidereal angle (gstime), which
// depend only on the time and so are worked out once per time step.
// az: radians from north (satellite.js convention, atan2(-E, S) + pi), el: radians, range: km.
void look(const Site& site, const double r[3], double sg, double cg, double& az, double& el,
          double& range);

}  // namespace sgp4
