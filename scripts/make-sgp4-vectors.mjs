// Records reference outputs of satellite.js (shared/vendor/satellite.js) into a
// C++ header for the native tests, so the C++ SGP4 is checked against the
// JavaScript one without Node at test time.
// Usage: node scripts/make-sgp4-vectors.mjs [native/tests/sgp4_vectors.h]
import { writeFileSync } from 'node:fs';
import { twoline2satrec, json2satrec, propagate, gstime, eciToEcf, ecfToLookAngles } from '../shared/vendor/satellite.js';
import { jday } from '../shared/sgp4-native.js';

const out = process.argv[2] || new URL('../native/tests/sgp4_vectors.h', import.meta.url);

// Element sets covering each branch of SGP4/SDP4. The first is Vallado's
// satellite 00005 (its published positions are also checked in tests/sky.test.mjs).
const TLE = [
  ['00005 high eccentricity, near earth', '1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753',
    '2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667'],
  ['06251 low orbit with drag', '1 06251U 62025E   06176.82412014  .00008885  00000-0  12808-3 0  3985',
    '2 06251  58.0579  54.0425 0030035 139.1568 221.1854 15.56387291  6774'],
  ['28057 sun synchronous, nearly circular', '1 28057U 03049A   06177.78615833  .00000060  00000-0  35940-4 0  1836',
    '2 28057  98.4283 247.6961 0000884  88.1964 271.9322 14.35478080140550'],
  ['08195 Molniya, 12 hour resonance', '1 08195U 75081A   06176.33215444  .00000099  00000-0  11873-3 0   813',
    '2 08195  64.1586 279.0717 6877146 264.7651  20.2257  2.00491383225656'],
  ['09880 Molniya, 12 hour resonance', '1 09880U 77021A   06176.56157475  .00000421  00000-0  10000-3 0  9814',
    '2 09880  64.5968 349.3786 7069051 270.0229  16.3320  2.00813614112380'],
  ['14128 geosynchronous, 24 hour resonance', '1 14128U 83058A   06176.02844893 -.00000158  00000-0  10000-3 0  9627',
    '2 14128  11.4384  35.2134 0011562  26.4582 333.5652  0.98870114 46093'],
  ['28129 navigation, 12 hour, not resonant', '1 28129U 03058A   06175.57071136 -.00000104  00000-0  10000-3 0   459',
    '2 28129  54.7298 324.8098 0048506 266.2640  93.1663  2.00562768 18443'],
  ['11801 transfer orbit, deep space', '1 11801U          80230.29629788  .01431103  00000-0  14311-1 0    13',
    '2 11801  46.7916 230.4354 7318036  47.4722  10.4117  2.28537848    13'],
];
const omm = (name, EPOCH, MEAN_MOTION, ECCENTRICITY, INCLINATION, RA_OF_ASC_NODE, ARG_OF_PERICENTER, MEAN_ANOMALY, BSTAR) =>
  [name, { OBJECT_NAME: name, NORAD_CAT_ID: 99999, EPOCH, MEAN_MOTION, ECCENTRICITY, INCLINATION, RA_OF_ASC_NODE, ARG_OF_PERICENTER, MEAN_ANOMALY, BSTAR,
    MEAN_MOTION_DOT: 0, MEAN_MOTION_DDOT: 0, EPHEMERIS_TYPE: 0, CLASSIFICATION_TYPE: 'U', ELEMENT_SET_NO: 999 }];
const OMM = [
  omm('space station, CelesTrak OMM epoch with microseconds', '2026-12-27T06:12:34.567890', 15.49812345, 0.0004123, 51.6412, 123.4567, 45.678, 314.15, 2.1e-4),
  omm('geostationary, below 0.2 rad inclination (Lyddane branch)', '2026-12-27T00:00:00.000000', 1.00271, 0.0002, 0.05, 85, 150, 210, 0),
  omm('retrograde geostationary', '2026-12-26T12:00:00.000000', 1.0027, 0.0005, 179.95, 40, 10, 20, 0),
  omm('perigee below 220 km (simplified drag)', '2026-12-27T03:00:00.000000', 16.1, 0.012, 51.6, 60, 30, 300, 2.5e-3),
  omm('perigee below the surface (decayed at epoch)', '2026-12-27T03:00:00.000000', 17.5, 0, 51.6, 1, 2, 3, 2.1e-4),
];

const cases = [
  ...TLE.map(([name, l1, l2]) => [name, twoline2satrec(l1, l2)]),
  ...OMM.map(([name, o]) => [name, json2satrec(o)]),
];

const num = (x) => (Number.isFinite(x) ? (Object.is(x, -0) ? '-0.0' : x.toPrecision(17)) : 'NAN');
const lines = [];
const vectors = [], looks = [], sidereal = [];
const site = { latitude: 18.53 * Math.PI / 180, longitude: 73.85 * Math.PI / 180, height: 0.56 };

cases.forEach(([name, rec], ci) => {
  for (const k of ['jdsatepoch', 'bstar', 'ecco', 'argpo', 'inclo', 'mo', 'nokozai', 'nodeo']) {
    if (!Number.isFinite(rec[k])) throw new Error(`${name}: ${k} did not parse`);
  }
  lines.push(`  {${JSON.stringify(name)}, ${rec.error}, {${['jdsatepoch', 'bstar', 'ecco', 'argpo', 'inclo', 'mo', 'nokozai', 'nodeo'].map((k) => num(rec[k])).join(', ')}}},`);
  const epochMs = Math.round((rec.jdsatepoch - 2440587.5) * 86400000);
  const deep = 2 * Math.PI / rec.no >= 225;
  const minutes = ci === 0 ? [0, 360, 720, 1080, 1440, 1800, 2160, 2520, 2880, 3240, 3600, 3960, 4320]
    : [-4320, -1440, -720, -1, 0, 1, 360, 720, 1440, 2880, 4320, ...(deep ? [14400, -14400, 7777] : [])];
  for (const m of minutes) {
    const date = new Date(epochMs + m * 60000);
    const tsince = (jday(date) - rec.jdsatepoch) * 1440; // what satellite.js computes inside propagate
    const pv = propagate(rec, date);
    const r = pv ? pv.position : { x: NaN, y: NaN, z: NaN }, v = pv ? pv.velocity : { x: NaN, y: NaN, z: NaN };
    vectors.push(`  {${ci}, ${num(tsince)}, ${pv ? 0 : rec.error}, {${num(r.x)}, ${num(r.y)}, ${num(r.z)}}, {${num(v.x)}, ${num(v.y)}, ${num(v.z)}}},`);
    if (pv && (m === 360 || m === -720)) {
      const a = ecfToLookAngles(site, eciToEcf(pv.position, gstime(date)));
      looks.push(`  {${ci}, ${num(jday(date))}, ${num(a.azimuth)}, ${num(a.elevation)}, ${num(a.rangeSat)}},`);
    }
  }
});
for (const iso of ['2000-01-01T12:00:00Z', '2006-06-25T19:47:56.123Z', '2026-12-27T13:15:00Z', '2027-03-01T00:00:00.999Z']) {
  const d = new Date(iso);
  sidereal.push(`  {${num(jday(d))}, ${num(gstime(d))}},`);
}

const header = `// Written by scripts/make-sgp4-vectors.mjs from satellite.js 7.2.0 output. Do not edit.
#pragma once

namespace vectors {

struct Case {
  const char* name;
  int init_error;  // satellite.js satrec.error after initialisation
  double el[8];    // jdsatepoch, bstar, ecco, argpo, inclo, mo, no (Kozai, rad/min), nodeo
};
struct Vector {
  int c;          // index into kCases
  double tsince;  // minutes from epoch
  int error;      // 0, or the satellite.js error code when propagate returned null
  double r[3], v[3];
};
struct Look {
  int c;
  double jd, az, el, range;  // seen from 18.53 N, 73.85 E, 0.56 km
};
struct Sidereal {
  double jd, gmst;
};

const double kSiteLat = ${num(site.latitude)}, kSiteLon = ${num(site.longitude)}, kSiteHeight = ${num(site.height)};

const Case kCases[] = {
${lines.join('\n')}
};
const Vector kVectors[] = {
${vectors.join('\n')}
};
const Look kLooks[] = {
${looks.join('\n')}
};
const Sidereal kSidereal[] = {
${sidereal.join('\n')}
};

}  // namespace vectors
`;
writeFileSync(out, header);
console.log(`${cases.length} cases, ${vectors.length} states, ${looks.length} look angles written to ${out instanceof URL ? out.pathname : out}`);
