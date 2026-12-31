// SGP4/SDP4, see sgp4.h. Variable names follow Vallado's reference code.
// Where satellite.js groups a sum differently from that code, the
// satellite.js grouping is used so that rounding matches the JavaScript path.
#include "sgp4.h"

#include "fmath.h"

namespace sgp4 {
namespace {

using fm::atan2;
using fm::cos;
using fm::fabs;
using fm::fmod;
using fm::pow;
using fm::sin;
using fm::sqrt;

const double pi = 3.141592653589793;
const double twopi = pi * 2;
const double deg2rad = pi / 180;
const double mu = 398600.8;          // WGS-72, km^3/s^2
const double radiusearthkm = 6378.135;
const double xke = 60.0 / sqrt(radiusearthkm * radiusearthkm * radiusearthkm / mu);
const double vkmpersec = radiusearthkm * xke / 60.0;
const double j2 = 0.001082616;
const double j3 = -0.00000253881;
const double j4 = -0.00000165597;
const double j3oj2 = j3 / j2;
const double x2o3 = 2.0 / 3.0;

// ---- deep space helpers ----------------------------------------------------

struct Dscom {
  double snodm, cnodm, sinim, cosim, sinomm, cosomm, day, em, emsq, gam, rtemsq;
  double s1, s2, s3, s4, s5, s6, s7, ss1, ss2, ss3, ss4, ss5, ss6, ss7;
  double sz1, sz2, sz3, sz11, sz12, sz13, sz21, sz22, sz23, sz31, sz32, sz33;
  double nm, z1, z2, z3, z11, z12, z13, z21, z22, z23, z31, z32, z33;
};

// Lunar and solar terms that depend only on the epoch.
void dscom(double epoch, double ep, double argpp, double tc, double inclp, double nodep, double np,
           Satrec& rec, Dscom& o) {
  const double zes = 0.01675, zel = 0.0549, c1ss = 2.9864797e-6, c1l = 4.7968065e-7,
               zsinis = 0.39785416, zcosis = 0.91744867, zcosgs = 0.1945905,
               zsings = -0.98088458;

  o.nm = np;
  o.em = ep;
  fm::sincos(nodep, &o.snodm, &o.cnodm);
  fm::sincos(argpp, &o.sinomm, &o.cosomm);
  fm::sincos(inclp, &o.sinim, &o.cosim);
  o.emsq = o.em * o.em;
  double betasq = 1.0 - o.emsq;
  o.rtemsq = sqrt(betasq);

  rec.peo = 0.0;
  rec.pinco = 0.0;
  rec.plo = 0.0;
  rec.pgho = 0.0;
  rec.pho = 0.0;
  o.day = epoch + 18261.5 + tc / 1440.0;
  double xnodce = fmod(4.523602 - 9.2422029e-4 * o.day, twopi);
  double stem, ctem;
  fm::sincos(xnodce, &stem, &ctem);
  double zcosil = 0.91375164 - 0.03568096 * ctem;
  double zsinil = sqrt(1.0 - zcosil * zcosil);
  double zsinhl = 0.089683511 * stem / zsinil;
  double zcoshl = sqrt(1.0 - zsinhl * zsinhl);
  o.gam = 5.8351514 + 0.001944368 * o.day;
  double zx = 0.39785416 * stem / zsinil;
  double zy = zcoshl * ctem + 0.91744867 * zsinhl * stem;
  zx = atan2(zx, zy);
  zx += o.gam - xnodce;
  double zsingl, zcosgl;
  fm::sincos(zx, &zsingl, &zcosgl);

  double zcosg = zcosgs, zsing = zsings, zcosi = zcosis, zsini = zsinis;
  double zcosh = o.cnodm, zsinh = o.snodm, cc = c1ss;
  double xnoi = 1.0 / o.nm;

  for (int lsflg = 1; lsflg <= 2; lsflg++) {
    double a1 = zcosg * zcosh + zsing * zcosi * zsinh;
    double a3 = -zsing * zcosh + zcosg * zcosi * zsinh;
    double a7 = -zcosg * zsinh + zsing * zcosi * zcosh;
    double a8 = zsing * zsini;
    double a9 = zsing * zsinh + zcosg * zcosi * zcosh;
    double a10 = zcosg * zsini;
    double a2 = o.cosim * a7 + o.sinim * a8;
    double a4 = o.cosim * a9 + o.sinim * a10;
    double a5 = -o.sinim * a7 + o.cosim * a8;
    double a6 = -o.sinim * a9 + o.cosim * a10;

    double x1 = a1 * o.cosomm + a2 * o.sinomm;
    double x2 = a3 * o.cosomm + a4 * o.sinomm;
    double x3 = -a1 * o.sinomm + a2 * o.cosomm;
    double x4 = -a3 * o.sinomm + a4 * o.cosomm;
    double x5 = a5 * o.sinomm;
    double x6 = a6 * o.sinomm;
    double x7 = a5 * o.cosomm;
    double x8 = a6 * o.cosomm;

    o.z31 = 12.0 * x1 * x1 - 3.0 * x3 * x3;
    o.z32 = 24.0 * x1 * x2 - 6.0 * x3 * x4;
    o.z33 = 12.0 * x2 * x2 - 3.0 * x4 * x4;
    o.z1 = 3.0 * (a1 * a1 + a2 * a2) + o.z31 * o.emsq;
    o.z2 = 6.0 * (a1 * a3 + a2 * a4) + o.z32 * o.emsq;
    o.z3 = 3.0 * (a3 * a3 + a4 * a4) + o.z33 * o.emsq;
    o.z11 = -6.0 * a1 * a5 + o.emsq * (-24.0 * x1 * x7 - 6.0 * x3 * x5);
    o.z12 = -6.0 * (a1 * a6 + a3 * a5) +
            o.emsq * (-24.0 * (x2 * x7 + x1 * x8) + -6.0 * (x3 * x6 + x4 * x5));
    o.z13 = -6.0 * a3 * a6 + o.emsq * (-24.0 * x2 * x8 - 6.0 * x4 * x6);
    o.z21 = 6.0 * a2 * a5 + o.emsq * (24.0 * x1 * x5 - 6.0 * x3 * x7);
    o.z22 = 6.0 * (a4 * a5 + a2 * a6) +
            o.emsq * (24.0 * (x2 * x5 + x1 * x6) - 6.0 * (x4 * x7 + x3 * x8));
    o.z23 = 6.0 * a4 * a6 + o.emsq * (24.0 * x2 * x6 - 6.0 * x4 * x8);
    o.z1 = o.z1 + o.z1 + betasq * o.z31;
    o.z2 = o.z2 + o.z2 + betasq * o.z32;
    o.z3 = o.z3 + o.z3 + betasq * o.z33;
    o.s3 = cc * xnoi;
    o.s2 = -0.5 * o.s3 / o.rtemsq;
    o.s4 = o.s3 * o.rtemsq;
    o.s1 = -15.0 * o.em * o.s4;
    o.s5 = x1 * x3 + x2 * x4;
    o.s6 = x2 * x3 + x1 * x4;
    o.s7 = x2 * x4 - x1 * x3;

    if (lsflg == 1) {
      o.ss1 = o.s1;
      o.ss2 = o.s2;
      o.ss3 = o.s3;
      o.ss4 = o.s4;
      o.ss5 = o.s5;
      o.ss6 = o.s6;
      o.ss7 = o.s7;
      o.sz1 = o.z1;
      o.sz2 = o.z2;
      o.sz3 = o.z3;
      o.sz11 = o.z11;
      o.sz12 = o.z12;
      o.sz13 = o.z13;
      o.sz21 = o.z21;
      o.sz22 = o.z22;
      o.sz23 = o.z23;
      o.sz31 = o.z31;
      o.sz32 = o.z32;
      o.sz33 = o.z33;
      zcosg = zcosgl;
      zsing = zsingl;
      zcosi = zcosil;
      zsini = zsinil;
      zcosh = zcoshl * o.cnodm + zsinhl * o.snodm;
      zsinh = o.snodm * zcoshl - o.cnodm * zsinhl;
      cc = c1l;
    }
  }

  rec.zmol = fmod(4.7199672 + (0.2299715 * o.day - o.gam), twopi);
  rec.zmos = fmod(6.2565837 + 0.017201977 * o.day, twopi);

  rec.se2 = 2.0 * o.ss1 * o.ss6;
  rec.se3 = 2.0 * o.ss1 * o.ss7;
  rec.si2 = 2.0 * o.ss2 * o.sz12;
  rec.si3 = 2.0 * o.ss2 * (o.sz13 - o.sz11);
  rec.sl2 = -2.0 * o.ss3 * o.sz2;
  rec.sl3 = -2.0 * o.ss3 * (o.sz3 - o.sz1);
  rec.sl4 = -2.0 * o.ss3 * (-21.0 - 9.0 * o.emsq) * zes;
  rec.sgh2 = 2.0 * o.ss4 * o.sz32;
  rec.sgh3 = 2.0 * o.ss4 * (o.sz33 - o.sz31);
  rec.sgh4 = -18.0 * o.ss4 * zes;
  rec.sh2 = -2.0 * o.ss2 * o.sz22;
  rec.sh3 = -2.0 * o.ss2 * (o.sz23 - o.sz21);
  rec.ee2 = 2.0 * o.s1 * o.s6;
  rec.e3 = 2.0 * o.s1 * o.s7;
  rec.xi2 = 2.0 * o.s2 * o.z12;
  rec.xi3 = 2.0 * o.s2 * (o.z13 - o.z11);
  rec.xl2 = -2.0 * o.s3 * o.z2;
  rec.xl3 = -2.0 * o.s3 * (o.z3 - o.z1);
  rec.xl4 = -2.0 * o.s3 * (-21.0 - 9.0 * o.emsq) * zel;
  rec.xgh2 = 2.0 * o.s4 * o.z32;
  rec.xgh3 = 2.0 * o.s4 * (o.z33 - o.z31);
  rec.xgh4 = -18.0 * o.s4 * zel;
  rec.xh2 = -2.0 * o.s2 * o.z22;
  rec.xh3 = -2.0 * o.s2 * (o.z23 - o.z21);
}

// Long period periodics from the Sun and Moon. init: true during sgp4init.
void dpper(const Satrec& rec, double t, bool init, double& ep, double& inclp, double& nodep,
           double& argpp, double& mp) {
  const double zns = 1.19459e-5, zes = 0.01675, znl = 1.5835218e-4, zel = 0.0549;

  double zm = init ? rec.zmos : rec.zmos + zns * t;
  double zf = zm + 2.0 * zes * sin(zm);
  double sinzf, coszf;
  fm::sincos(zf, &sinzf, &coszf);
  double f2 = 0.5 * sinzf * sinzf - 0.25;
  double f3 = -0.5 * sinzf * coszf;
  double ses = rec.se2 * f2 + rec.se3 * f3;
  double sis = rec.si2 * f2 + rec.si3 * f3;
  double sls = rec.sl2 * f2 + rec.sl3 * f3 + rec.sl4 * sinzf;
  double sghs = rec.sgh2 * f2 + rec.sgh3 * f3 + rec.sgh4 * sinzf;
  double shs = rec.sh2 * f2 + rec.sh3 * f3;

  zm = init ? rec.zmol : rec.zmol + znl * t;
  zf = zm + 2.0 * zel * sin(zm);
  fm::sincos(zf, &sinzf, &coszf);
  f2 = 0.5 * sinzf * sinzf - 0.25;
  f3 = -0.5 * sinzf * coszf;
  double sel = rec.ee2 * f2 + rec.e3 * f3;
  double sil = rec.xi2 * f2 + rec.xi3 * f3;
  double sll = rec.xl2 * f2 + rec.xl3 * f3 + rec.xl4 * sinzf;
  double sghl = rec.xgh2 * f2 + rec.xgh3 * f3 + rec.xgh4 * sinzf;
  double shll = rec.xh2 * f2 + rec.xh3 * f3;

  double pe = ses + sel;
  double pinc = sis + sil;
  double pl = sls + sll;
  double pgh = sghs + sghl;
  double ph = shs + shll;

  if (init) return;

  pe -= rec.peo;
  pinc -= rec.pinco;
  pl -= rec.plo;
  pgh -= rec.pgho;
  ph -= rec.pho;
  inclp += pinc;
  ep += pe;
  double sinip, cosip;
  fm::sincos(inclp, &sinip, &cosip);

  if (inclp >= 0.2) {
    ph /= sinip;
    pgh -= cosip * ph;
    argpp += pgh;
    nodep += ph;
    mp += pl;
  } else {
    // Lyddane modification for low inclinations
    double sinop, cosop;
    fm::sincos(nodep, &sinop, &cosop);
    double alfdp = sinip * sinop;
    double betdp = sinip * cosop;
    double dalf = ph * cosop + pinc * cosip * sinop;
    double dbet = -ph * sinop + pinc * cosip * cosop;
    alfdp += dalf;
    betdp += dbet;
    nodep = fmod(nodep, twopi);
    // the "a" (AFSPC) mode would wrap nodep into [0, 2 pi) here; "i" does not
    double xls = mp + argpp + cosip * nodep;
    double dls = pl + pgh - pinc * nodep * sinip;
    xls += dls;
    double xnoh = nodep;
    nodep = atan2(alfdp, betdp);
    if (fabs(xnoh - nodep) > pi) {
      if (nodep < xnoh)
        nodep += twopi;
      else
        nodep -= twopi;
    }
    mp += pl;
    argpp = xls - mp - cosip * nodep;
  }
}

struct Dsinit {
  double em, argpm, inclm, mm, nm, nodem, dndt;
};

// Deep space secular rates and resonance terms.
void dsinit(double tc, double xpidot, double eccsq, const Dscom& c, Satrec& rec, Dsinit& io) {
  const double q22 = 1.7891679e-6, q31 = 2.1460748e-6, q33 = 2.2123015e-7,
               root22 = 1.7891679e-6, root44 = 7.3636953e-9, root54 = 2.1765803e-9,
               rptim = 4.37526908801129966e-3, root32 = 3.7393792e-7, root52 = 1.1428639e-7,
               znl = 1.5835218e-4, zns = 1.19459e-5;
  const double t = 0.0;  // dsinit is only called at the epoch
  double emsq = c.emsq;
  double cosim = c.cosim, sinim = c.sinim;

  rec.irez = 0;
  if (io.nm < 0.0052359877 && io.nm > 0.0034906585) rec.irez = 1;
  if (io.nm >= 8.26e-3 && io.nm <= 9.24e-3 && io.em >= 0.5) rec.irez = 2;

  double ses = c.ss1 * zns * c.ss5;
  double sis = c.ss2 * zns * (c.sz11 + c.sz13);
  double sls = -zns * c.ss3 * (c.sz1 + c.sz3 - 14.0 - 6.0 * emsq);
  double sghs = c.ss4 * zns * (c.sz31 + c.sz33 - 6.0);
  double shs = -zns * c.ss2 * (c.sz21 + c.sz23);
  if (io.inclm < 5.2359877e-2 || io.inclm > pi - 5.2359877e-2) shs = 0.0;
  if (sinim != 0.0) shs /= sinim;
  double sgs = sghs - cosim * shs;

  rec.dedt = ses + c.s1 * znl * c.s5;
  rec.didt = sis + c.s2 * znl * (c.z11 + c.z13);
  rec.dmdt = sls - znl * c.s3 * (c.z1 + c.z3 - 14.0 - 6.0 * emsq);
  double sghl = c.s4 * znl * (c.z31 + c.z33 - 6.0);
  double shll = -znl * c.s2 * (c.z21 + c.z23);
  if (io.inclm < 5.2359877e-2 || io.inclm > pi - 5.2359877e-2) shll = 0.0;
  rec.domdt = sgs + sghl;
  rec.dnodt = shs;
  if (sinim != 0.0) {
    rec.domdt -= cosim / sinim * shll;
    rec.dnodt += shll / sinim;
  }

  io.dndt = 0.0;
  double theta = fmod(rec.gsto + tc * rptim, twopi);
  io.em += rec.dedt * t;
  io.inclm += rec.didt * t;
  io.argpm += rec.domdt * t;
  io.nodem += rec.dnodt * t;
  io.mm += rec.dmdt * t;

  if (rec.irez != 0) {
    double aonv = pow(io.nm / xke, x2o3);

    if (rec.irez == 2) {
      // geopotential resonance for 12 hour orbits
      double cosisq = cosim * cosim;
      double emo = io.em;
      double em = rec.ecco;
      double emsqo = emsq;
      emsq = eccsq;
      double eoc = em * emsq;
      double g201 = -0.306 - (em - 0.64) * 0.44;
      double g211, g310, g322, g410, g422, g520, g533, g521, g532;
      if (em <= 0.65) {
        g211 = 3.616 - 13.247 * em + 16.29 * emsq;
        g310 = -19.302 + 117.39 * em - 228.419 * emsq + 156.591 * eoc;
        g322 = -18.9068 + 109.7927 * em - 214.6334 * emsq + 146.5816 * eoc;
        g410 = -41.122 + 242.694 * em - 471.094 * emsq + 313.953 * eoc;
        g422 = -146.407 + 841.88 * em - 1629.014 * emsq + 1083.435 * eoc;
        g520 = -532.114 + 3017.977 * em - 5740.032 * emsq + 3708.276 * eoc;
      } else {
        g211 = -72.099 + 331.819 * em - 508.738 * emsq + 266.724 * eoc;
        g310 = -346.844 + 1582.851 * em - 2415.925 * emsq + 1246.113 * eoc;
        g322 = -342.585 + 1554.908 * em - 2366.899 * emsq + 1215.972 * eoc;
        g410 = -1052.797 + 4758.686 * em - 7193.992 * emsq + 3651.957 * eoc;
        g422 = -3581.69 + 16178.11 * em - 24462.77 * emsq + 12422.52 * eoc;
        if (em > 0.715)
          g520 = -5149.66 + 29936.92 * em - 54087.36 * emsq + 31324.56 * eoc;
        else
          g520 = 1464.74 - 4664.75 * em + 3763.64 * emsq;
      }
      if (em < 0.7) {
        g533 = -919.2277 + 4988.61 * em - 9064.77 * emsq + 5542.21 * eoc;
        g521 = -822.71072 + 4568.6173 * em - 8491.4146 * emsq + 5337.524 * eoc;
        g532 = -853.666 + 4690.25 * em - 8624.77 * emsq + 5341.4 * eoc;
      } else {
        g533 = -37995.78 + 161616.52 * em - 229838.2 * emsq + 109377.94 * eoc;
        g521 = -51752.104 + 218913.95 * em - 309468.16 * emsq + 146349.42 * eoc;
        g532 = -40023.88 + 170470.89 * em - 242699.48 * emsq + 115605.82 * eoc;
      }

      double sini2 = sinim * sinim;
      double f220 = 0.75 * (1.0 + 2.0 * cosim + cosisq);
      double f221 = 1.5 * sini2;
      double f321 = 1.875 * sinim * (1.0 - 2.0 * cosim - 3.0 * cosisq);
      double f322 = -1.875 * sinim * (1.0 + 2.0 * cosim - 3.0 * cosisq);
      double f441 = 35.0 * sini2 * f220;
      double f442 = 39.375 * sini2 * sini2;
      double f522 = 9.84375 * sinim *
                    (sini2 * (1.0 - 2.0 * cosim - 5.0 * cosisq) +
                     0.33333333 * (-2.0 + 4.0 * cosim + 6.0 * cosisq));
      double f523 = sinim * (4.92187512 * sini2 * (-2.0 - 4.0 * cosim + 10.0 * cosisq) +
                             6.56250012 * (1.0 + 2.0 * cosim - 3.0 * cosisq));
      double f542 = 29.53125 * sinim *
                    (2.0 - 8.0 * cosim + cosisq * (-12.0 + 8.0 * cosim + 10.0 * cosisq));
      double f543 = 29.53125 * sinim *
                    (-2.0 - 8.0 * cosim + cosisq * (12.0 + 8.0 * cosim - 10.0 * cosisq));

      double xno2 = io.nm * io.nm;
      double ainv2 = aonv * aonv;
      double temp1 = 3.0 * xno2 * ainv2;
      double temp = temp1 * root22;
      rec.d2201 = temp * f220 * g201;
      rec.d2211 = temp * f221 * g211;
      temp1 *= aonv;
      temp = temp1 * root32;
      rec.d3210 = temp * f321 * g310;
      rec.d3222 = temp * f322 * g322;
      temp1 *= aonv;
      temp = 2.0 * temp1 * root44;
      rec.d4410 = temp * f441 * g410;
      rec.d4422 = temp * f442 * g422;
      temp1 *= aonv;
      temp = temp1 * root52;
      rec.d5220 = temp * f522 * g520;
      rec.d5232 = temp * f523 * g532;
      temp = 2.0 * temp1 * root54;
      rec.d5421 = temp * f542 * g521;
      rec.d5433 = temp * f543 * g533;
      rec.xlamo = fmod(rec.mo + rec.nodeo + rec.nodeo - (theta + theta), twopi);
      rec.xfact = rec.mdot + rec.dmdt + 2.0 * (rec.nodedot + rec.dnodt - rptim) - rec.no;
      io.em = emo;
      emsq = emsqo;
      (void)em;
    }

    if (rec.irez == 1) {
      // synchronous resonance terms
      double g200 = 1.0 + emsq * (-2.5 + 0.8125 * emsq);
      double g310 = 1.0 + 2.0 * emsq;
      double g300 = 1.0 + emsq * (-6.0 + 6.60937 * emsq);
      double f220 = 0.75 * (1.0 + cosim) * (1.0 + cosim);
      double f311 = 0.9375 * sinim * sinim * (1.0 + 3.0 * cosim) - 0.75 * (1.0 + cosim);
      double f330 = 1.0 + cosim;
      f330 = 1.875 * f330 * f330 * f330;
      rec.del1 = 3.0 * io.nm * io.nm * aonv * aonv;
      rec.del2 = 2.0 * rec.del1 * f220 * g200 * q22;
      rec.del3 = 3.0 * rec.del1 * f330 * g300 * q33 * aonv;
      rec.del1 = rec.del1 * f311 * g310 * q31 * aonv;
      rec.xlamo = fmod(rec.mo + rec.nodeo + rec.argpo - theta, twopi);
      rec.xfact = rec.mdot + xpidot + rec.dmdt + rec.domdt + rec.dnodt - (rec.no + rptim);
    }

    rec.xli = rec.xlamo;
    rec.xni = rec.no;
    rec.atime = 0.0;
    io.nm = rec.no + io.dndt;
  }
}

// Deep space secular effects and the resonance integrator.
void dspace(Satrec& rec, double t, double tc, double& em, double& argpm, double& inclm, double& mm,
            double& nodem, double& nm) {
  const double fasx2 = 0.13130908, fasx4 = 2.8843198, fasx6 = 0.37448087, g22 = 5.7686396,
               g32 = 0.95240898, g44 = 1.8014998, g52 = 1.050833, g54 = 4.4108898,
               rptim = 4.37526908801129966e-3, stepp = 720.0, stepn = -720.0, step2 = 259200.0;

  double dndt = 0.0, ft = 0.0;
  double theta = fmod(rec.gsto + tc * rptim, twopi);
  em += rec.dedt * t;
  inclm += rec.didt * t;
  argpm += rec.domdt * t;
  nodem += rec.dnodt * t;
  mm += rec.dmdt * t;

  if (rec.irez == 0) return;

  // Restart the integrator from the epoch when the cached state is behind t.
  if (rec.atime == 0.0 || t * rec.atime <= 0.0 || fabs(t) < fabs(rec.atime)) {
    rec.atime = 0.0;
    rec.xni = rec.no;
    rec.xli = rec.xlamo;
  }
  double delt = t > 0.0 ? stepp : stepn;

  double xndt, xldot, xnddt;
  for (;;) {
    if (rec.irez != 2) {
      xndt = rec.del1 * sin(rec.xli - fasx2) + rec.del2 * sin(2.0 * (rec.xli - fasx4)) +
             rec.del3 * sin(3.0 * (rec.xli - fasx6));
      xldot = rec.xni + rec.xfact;
      xnddt = rec.del1 * cos(rec.xli - fasx2) + 2.0 * rec.del2 * cos(2.0 * (rec.xli - fasx4)) +
              3.0 * rec.del3 * cos(3.0 * (rec.xli - fasx6));
      xnddt *= xldot;
    } else {
      double xomi = rec.argpo + rec.argpdot * rec.atime;
      double x2omi = xomi + xomi;
      double x2li = rec.xli + rec.xli;
      xndt = rec.d2201 * sin(x2omi + rec.xli - g22) + rec.d2211 * sin(rec.xli - g22) +
             rec.d3210 * sin(xomi + rec.xli - g32) + rec.d3222 * sin(-xomi + rec.xli - g32) +
             rec.d4410 * sin(x2omi + x2li - g44) + rec.d4422 * sin(x2li - g44) +
             rec.d5220 * sin(xomi + rec.xli - g52) + rec.d5232 * sin(-xomi + rec.xli - g52) +
             rec.d5421 * sin(xomi + x2li - g54) + rec.d5433 * sin(-xomi + x2li - g54);
      xldot = rec.xni + rec.xfact;
      xnddt = rec.d2201 * cos(x2omi + rec.xli - g22) + rec.d2211 * cos(rec.xli - g22) +
              rec.d3210 * cos(xomi + rec.xli - g32) + rec.d3222 * cos(-xomi + rec.xli - g32) +
              rec.d5220 * cos(xomi + rec.xli - g52) + rec.d5232 * cos(-xomi + rec.xli - g52) +
              2.0 * (rec.d4410 * cos(x2omi + x2li - g44) + rec.d4422 * cos(x2li - g44) +
                     rec.d5421 * cos(xomi + x2li - g54) + rec.d5433 * cos(-xomi + x2li - g54));
      xnddt *= xldot;
    }
    if (fabs(t - rec.atime) >= stepp) {
      rec.xli += xldot * delt + xndt * step2;
      rec.xni += xndt * delt + xnddt * step2;
      rec.atime += delt;
    } else {
      ft = t - rec.atime;
      break;
    }
  }

  nm = rec.xni + xndt * ft + xnddt * ft * ft * 0.5;
  double xl = rec.xli + xldot * ft + xndt * ft * ft * 0.5;
  if (rec.irez != 1) {
    mm = xl - 2.0 * nodem + 2.0 * theta;
    dndt = nm - rec.no;
  } else {
    mm = xl - nodem - argpm + theta;
    dndt = nm - rec.no;
  }
  nm = rec.no + dndt;
}

struct Initl {
  double ao, con42, cosio, cosio2, eccsq, omeosq, posq, rp, rteosq, sinio;
};

void initl(double epoch, Satrec& rec, Initl& o) {
  o.eccsq = rec.ecco * rec.ecco;
  o.omeosq = 1.0 - o.eccsq;
  o.rteosq = sqrt(o.omeosq);
  o.cosio = cos(rec.inclo);
  o.cosio2 = o.cosio * o.cosio;

  // un-Kozai the mean motion
  double ak = pow(xke / rec.no, x2o3);
  double d1 = 0.75 * j2 * (3.0 * o.cosio2 - 1.0) / (o.rteosq * o.omeosq);
  double del = d1 / (ak * ak);
  double adel = ak * (1.0 - del * del - del * (1.0 / 3.0 + 134.0 * del * del / 81.0));
  del = d1 / (adel * adel);
  rec.no /= 1.0 + del;

  o.ao = pow(xke / rec.no, x2o3);
  o.sinio = sin(rec.inclo);
  double po = o.ao * o.omeosq;
  o.con42 = 1.0 - 5.0 * o.cosio2;
  rec.con41 = -o.con42 - o.cosio2 - o.cosio2;
  o.posq = po * po;
  o.rp = o.ao * (1.0 - rec.ecco);
  rec.gsto = gstime(epoch + 2433281.5);
}

}  // namespace

double gstime(double jdut1) {
  double tut1 = (jdut1 - 2451545.0) / 36525.0;
  double temp = -6.2e-6 * tut1 * tut1 * tut1 + 0.093104 * tut1 * tut1 +
                (876600.0 * 3600.0 + 8640184.812866) * tut1 + 67310.54841;  // seconds
  temp = fmod(temp * deg2rad / 240.0, twopi);  // 360/86400 = 1/240, to rad
  if (temp < 0.0) temp += twopi;
  return temp;
}

int32_t init(const Elements& el, Satrec& rec) {
  const double temp4 = 1.5e-12;
  double epoch = el.jdsatepoch - 2433281.5;

  // Zero everything, as satellite.js does before initialising.
  unsigned char* p = reinterpret_cast<unsigned char*>(&rec);
  for (unsigned i = 0; i < sizeof(Satrec); i++) p[i] = 0;

  rec.jdsatepoch = el.jdsatepoch;
  rec.bstar = el.bstar;
  rec.ecco = el.ecco;
  rec.argpo = el.argpo;
  rec.inclo = el.inclo;
  rec.mo = el.mo;
  rec.no = el.no_kozai;
  rec.nodeo = el.nodeo;

  const double ss = 78.0 / radiusearthkm + 1.0;
  const double qzms2ttemp = (120.0 - 78.0) / radiusearthkm;
  const double qzms2t = qzms2ttemp * qzms2ttemp * qzms2ttemp * qzms2ttemp;

  Initl il;
  initl(epoch, rec, il);
  rec.error = kOk;

  if (il.omeosq >= 0.0 || rec.no >= 0.0) {
    rec.isimp = 0;
    if (il.rp < 220.0 / radiusearthkm + 1.0) rec.isimp = 1;
    double sfour = ss;
    double qzms24 = qzms2t;
    double perige = (il.rp - 1.0) * radiusearthkm;

    // For perigees below 156 km, s and qoms2t are altered.
    if (perige < 156.0) {
      sfour = perige - 78.0;
      if (perige < 98.0) sfour = 20.0;
      double qzms24temp = (120.0 - sfour) / radiusearthkm;
      qzms24 = qzms24temp * qzms24temp * qzms24temp * qzms24temp;
      sfour = sfour / radiusearthkm + 1.0;
    }
    double pinvsq = 1.0 / il.posq;

    double tsi = 1.0 / (il.ao - sfour);
    rec.eta = il.ao * rec.ecco * tsi;
    double etasq = rec.eta * rec.eta;
    double eeta = rec.ecco * rec.eta;
    double psisq = fabs(1.0 - etasq);
    double coef = qzms24 * pow(tsi, 4.0);
    double coef1 = coef / pow(psisq, 3.5);
    double cc2 = coef1 * rec.no *
                 (il.ao * (1.0 + 1.5 * etasq + eeta * (4.0 + etasq)) +
                  0.375 * j2 * tsi / psisq * rec.con41 * (8.0 + 3.0 * etasq * (8.0 + etasq)));
    rec.cc1 = rec.bstar * cc2;
    double cc3 = 0.0;
    if (rec.ecco > 1.0e-4) cc3 = -2.0 * coef * tsi * j3oj2 * rec.no * il.sinio / rec.ecco;
    rec.x1mth2 = 1.0 - il.cosio2;
    rec.cc4 = 2.0 * rec.no * coef1 * il.ao * il.omeosq *
              (rec.eta * (2.0 + 0.5 * etasq) + rec.ecco * (0.5 + 2.0 * etasq) -
               j2 * tsi / (il.ao * psisq) *
                   (-3.0 * rec.con41 * (1.0 - 2.0 * eeta + etasq * (1.5 - 0.5 * eeta)) +
                    0.75 * rec.x1mth2 * (2.0 * etasq - eeta * (1.0 + etasq)) *
                        cos(2.0 * rec.argpo)));
    rec.cc5 = 2.0 * coef1 * il.ao * il.omeosq * (1.0 + 2.75 * (etasq + eeta) + eeta * etasq);
    double cosio4 = il.cosio2 * il.cosio2;
    double temp1 = 1.5 * j2 * pinvsq * rec.no;
    double temp2 = 0.5 * temp1 * j2 * pinvsq;
    double temp3 = -0.46875 * j4 * pinvsq * pinvsq * rec.no;
    rec.mdot = rec.no + 0.5 * temp1 * il.rteosq * rec.con41 +
               0.0625 * temp2 * il.rteosq * (13.0 - 78.0 * il.cosio2 + 137.0 * cosio4);
    rec.argpdot = -0.5 * temp1 * il.con42 +
                  0.0625 * temp2 * (7.0 - 114.0 * il.cosio2 + 395.0 * cosio4) +
                  temp3 * (3.0 - 36.0 * il.cosio2 + 49.0 * cosio4);
    double xhdot1 = -temp1 * il.cosio;
    rec.nodedot = xhdot1 + (0.5 * temp2 * (4.0 - 19.0 * il.cosio2) +
                            2.0 * temp3 * (3.0 - 7.0 * il.cosio2)) *
                               il.cosio;
    double xpidot = rec.argpdot + rec.nodedot;
    rec.omgcof = rec.bstar * cc3 * cos(rec.argpo);
    rec.xmcof = 0.0;
    if (rec.ecco > 1.0e-4) rec.xmcof = -x2o3 * coef * rec.bstar / eeta;
    rec.nodecf = 3.5 * il.omeosq * xhdot1 * rec.cc1;
    rec.t2cof = 1.5 * rec.cc1;
    if (fabs(il.cosio + 1.0) > 1.5e-12)
      rec.xlcof = -0.25 * j3oj2 * il.sinio * (3.0 + 5.0 * il.cosio) / (1.0 + il.cosio);
    else
      rec.xlcof = -0.25 * j3oj2 * il.sinio * (3.0 + 5.0 * il.cosio) / temp4;
    rec.aycof = -0.5 * j3oj2 * il.sinio;
    double delmotemp = 1.0 + rec.eta * cos(rec.mo);
    rec.delmo = delmotemp * delmotemp * delmotemp;
    rec.sinmao = sin(rec.mo);
    rec.x7thm1 = 7.0 * il.cosio2 - 1.0;

    // Deep space for periods of 225 minutes or more.
    if (2.0 * pi / rec.no >= 225.0) {
      rec.deep = 1;
      rec.isimp = 1;
      double tc = 0.0;
      double inclm = rec.inclo;

      Dscom c;
      dscom(epoch, rec.ecco, rec.argpo, tc, rec.inclo, rec.nodeo, rec.no, rec, c);

      // dpper is a no-op at initialisation (its corrections start at t != 0).
      dpper(rec, 0.0, true, rec.ecco, rec.inclo, rec.nodeo, rec.argpo, rec.mo);

      Dsinit io;
      io.em = c.em;
      io.argpm = 0.0;
      io.inclm = inclm;
      io.mm = 0.0;
      io.nm = c.nm;
      io.nodem = 0.0;
      dsinit(tc, xpidot, il.eccsq, c, rec, io);
    }

    // Higher order drag terms, not used for simplified (low perigee) orbits.
    if (rec.isimp != 1) {
      double cc1sq = rec.cc1 * rec.cc1;
      rec.d2 = 4.0 * il.ao * tsi * cc1sq;
      double temp = rec.d2 * tsi * rec.cc1 / 3.0;
      rec.d3 = (17.0 * il.ao + sfour) * temp;
      rec.d4 = 0.5 * temp * il.ao * tsi * (221.0 * il.ao + 31.0 * sfour) * rec.cc1;
      rec.t3cof = rec.d2 + 2.0 * cc1sq;
      rec.t4cof = 0.25 * (3.0 * rec.d3 + rec.cc1 * (12.0 * rec.d2 + 10.0 * cc1sq));
      rec.t5cof = 0.2 * (3.0 * rec.d4 + 12.0 * rec.cc1 * rec.d3 + 6.0 * rec.d2 * rec.d2 +
                         15.0 * cc1sq * (2.0 * rec.d2 + cc1sq));
    }
  }

  State s;
  rec.error = propagate(rec, 0.0, s);
  return rec.error;
}

int32_t propagate(Satrec& rec, double tsince, State& out) {
  const double temp4 = 1.5e-12;
  double t = tsince;
  rec.error = kOk;

  // secular gravity and atmospheric drag
  double xmdf = rec.mo + rec.mdot * t;
  double argpdf = rec.argpo + rec.argpdot * t;
  double nodedf = rec.nodeo + rec.nodedot * t;
  double argpm = argpdf;
  double mm = xmdf;
  double t2 = t * t;
  double nodem = nodedf + rec.nodecf * t2;
  double tempa = 1.0 - rec.cc1 * t;
  double tempe = rec.bstar * rec.cc4 * t;
  double templ = rec.t2cof * t2;

  if (rec.isimp != 1) {
    double delomg = rec.omgcof * t;
    double delmtemp = 1.0 + rec.eta * cos(xmdf);
    double delm = rec.xmcof * (delmtemp * delmtemp * delmtemp - rec.delmo);
    double temp = delomg + delm;
    mm = xmdf + temp;
    argpm = argpdf - temp;
    double t3 = t2 * t;
    double t4 = t3 * t;
    tempa = tempa - rec.d2 * t2 - rec.d3 * t3 - rec.d4 * t4;
    tempe += rec.bstar * rec.cc5 * (sin(mm) - rec.sinmao);
    templ = templ + rec.t3cof * t3 + t4 * (rec.t4cof + t * rec.t5cof);
  }

  double nm = rec.no;
  double em = rec.ecco;
  double inclm = rec.inclo;
  if (rec.deep) dspace(rec, t, t, em, argpm, inclm, mm, nodem, nm);

  if (nm <= 0.0) return rec.error = kMeanMotion;

  double am = pow(xke / nm, x2o3) * tempa * tempa;
  nm = xke / pow(am, 1.5);
  em -= tempe;

  if (em >= 1.0 || em < -0.001) return rec.error = kMeanEccentricity;
  if (em < 1.0e-6) em = 1.0e-6;
  mm += rec.no * templ;
  double xlm = mm + argpm + nodem;
  nodem = fmod(nodem, twopi);
  argpm = fmod(argpm, twopi);
  xlm = fmod(xlm, twopi);
  mm = fmod(xlm - argpm - nodem, twopi);

  double sinim, cosim;
  fm::sincos(inclm, &sinim, &cosim);

  // lunar-solar periodics
  double ep = em;
  double xincp = inclm;
  double argpp = argpm;
  double nodep = nodem;
  double mp = mm;
  double sinip = sinim;
  double cosip = cosim;
  if (rec.deep) {
    dpper(rec, t, false, ep, xincp, nodep, argpp, mp);
    if (xincp < 0.0) {
      xincp = -xincp;
      nodep += pi;
      argpp -= pi;
    }
    if (ep < 0.0 || ep > 1.0) return rec.error = kPerturbedEccentricity;
    fm::sincos(xincp, &sinip, &cosip);
    rec.aycof = -0.5 * j3oj2 * sinip;
    if (fabs(cosip + 1.0) > 1.5e-12)
      rec.xlcof = -0.25 * j3oj2 * sinip * (3.0 + 5.0 * cosip) / (1.0 + cosip);
    else
      rec.xlcof = -0.25 * j3oj2 * sinip * (3.0 + 5.0 * cosip) / temp4;
  }

  // long period periodics
  double sinargpp, cosargpp;
  fm::sincos(argpp, &sinargpp, &cosargpp);
  double axnl = ep * cosargpp;
  double temp = 1.0 / (am * (1.0 - ep * ep));
  double aynl = ep * sinargpp + temp * rec.aycof;
  double xl = mp + argpp + nodep + temp * rec.xlcof * axnl;

  // Kepler's equation
  double u = fmod(xl - nodep, twopi);
  double eo1 = u;
  double tem5 = 9999.9;
  int ktr = 1;
  double sineo1 = 0.0, coseo1 = 0.0;
  while (fabs(tem5) >= 1.0e-12 && ktr <= 10) {
    fm::sincos(eo1, &sineo1, &coseo1);
    tem5 = 1.0 - coseo1 * axnl - sineo1 * aynl;
    tem5 = (u - aynl * coseo1 + axnl * sineo1 - eo1) / tem5;
    if (fabs(tem5) >= 0.95) tem5 = tem5 > 0.0 ? 0.95 : -0.95;
    eo1 += tem5;
    ktr++;
  }

  // short period preliminary quantities
  double ecose = axnl * coseo1 + aynl * sineo1;
  double esine = axnl * sineo1 - aynl * coseo1;
  double el2 = axnl * axnl + aynl * aynl;
  double pl = am * (1.0 - el2);
  if (pl < 0.0) return rec.error = kSemiLatusRectum;

  double rl = am * (1.0 - ecose);
  double rdotl = sqrt(am) * esine / rl;
  double rvdotl = sqrt(pl) / rl;
  double betal = sqrt(1.0 - el2);
  temp = esine / (1.0 + betal);
  double sinu = am / rl * (sineo1 - aynl - axnl * temp);
  double cosu = am / rl * (coseo1 - axnl + aynl * temp);
  double su = atan2(sinu, cosu);
  double sin2u = (cosu + cosu) * sinu;
  double cos2u = 1.0 - 2.0 * sinu * sinu;
  temp = 1.0 / pl;
  double temp1 = 0.5 * j2 * temp;
  double temp2 = temp1 * temp;

  if (rec.deep) {
    double cosisq = cosip * cosip;
    rec.con41 = 3.0 * cosisq - 1.0;
    rec.x1mth2 = 1.0 - cosisq;
    rec.x7thm1 = 7.0 * cosisq - 1.0;
  }

  double mrt = rl * (1.0 - 1.5 * temp2 * betal * rec.con41) + 0.5 * temp1 * rec.x1mth2 * cos2u;
  if (mrt < 1.0) return rec.error = kDecayed;

  su -= 0.25 * temp2 * rec.x7thm1 * sin2u;
  double xnode = nodep + 1.5 * temp2 * cosip * sin2u;
  double xinc = xincp + 1.5 * temp2 * cosip * sinip * cos2u;
  double mvt = rdotl - nm * temp1 * rec.x1mth2 * sin2u / xke;
  double rvdot = rvdotl + nm * temp1 * (rec.x1mth2 * cos2u + 1.5 * rec.con41) / xke;

  // orientation vectors
  double sinsu, cossu, snod, cnod, sini, cosi;
  fm::sincos(su, &sinsu, &cossu);
  fm::sincos(xnode, &snod, &cnod);
  fm::sincos(xinc, &sini, &cosi);
  double xmx = -snod * cosi;
  double xmy = cnod * cosi;
  double ux = xmx * sinsu + cnod * cossu;
  double uy = xmy * sinsu + snod * cossu;
  double uz = sini * sinsu;
  double vx = xmx * cossu - cnod * sinsu;
  double vy = xmy * cossu - snod * sinsu;
  double vz = sini * cossu;

  out.r[0] = mrt * ux * radiusearthkm;
  out.r[1] = mrt * uy * radiusearthkm;
  out.r[2] = mrt * uz * radiusearthkm;
  out.v[0] = (mvt * ux + rvdot * vx) * vkmpersec;
  out.v[1] = (mvt * uy + rvdot * vy) * vkmpersec;
  out.v[2] = (mvt * uz + rvdot * vz) * vkmpersec;
  return kOk;
}

void make_site(double lat, double lon, double height, Site& s) {
  const double a = 6378.137, b = 6356.7523142;
  const double f = (a - b) / a;
  const double e2 = 2 * f - f * f;
  s.lat = lat;
  s.lon = lon;
  s.height = height;
  fm::sincos(lat, &s.slat, &s.clat);
  fm::sincos(lon, &s.slon, &s.clon);
  double normal = a / sqrt(1 - e2 * (s.slat * s.slat));
  s.x = (normal + height) * s.clat * s.clon;
  s.y = (normal + height) * s.clat * s.slon;
  s.z = (normal * (1 - e2) + height) * s.slat;
}

void look(const Site& s, const double r[3], double sg, double cg, double& az, double& el,
          double& range) {
  // TEME (treated as ECI) to earth fixed
  double xe = r[0] * cg + r[1] * sg;
  double ye = r[0] * -sg + r[1] * cg;
  double ze = r[2];
  double rx = xe - s.x, ry = ye - s.y, rz = ze - s.z;
  double top_s = s.slat * s.clon * rx + s.slat * s.slon * ry - s.clat * rz;
  double top_e = -s.slon * rx + s.clon * ry;
  double top_z = s.clat * s.clon * rx + s.clat * s.slon * ry + s.slat * rz;
  range = sqrt(top_s * top_s + top_e * top_e + top_z * top_z);
  el = fm::asin(top_z / range);
  az = atan2(-top_e, top_s) + pi;
}

}  // namespace sgp4
