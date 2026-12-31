// Works out what was visible in the sky from a place at a time, and how well
// each object fits what the person describes. No DOM code in here.
import { json2satrec, propagate, gstime, eciToEcf, ecfToLookAngles } from './shared/vendor/satellite.js';
import * as A from './shared/vendor/astronomy.js';
import { sunVector } from './shared/sun.js';
import { loadSgp4, elementsOf, jday } from './shared/sgp4-native.js';

const D = Math.PI / 180, RE = 6378.137;
const mod = (x, n) => ((x % n) + n) % n;
export const COMPASS = ['north', 'northeast', 'east', 'southeast', 'south', 'southwest', 'west', 'northwest'];
export const compass = (az) => COMPASS[Math.round(mod(az, 360) / 45) % 8];

// Column order of one row in data/*.json, written by scripts/fetch-orbits.mjs
export const COLUMNS = ['OBJECT_NAME', 'OBJECT_ID', 'EPOCH', 'MEAN_MOTION', 'ECCENTRICITY', 'INCLINATION', 'RA_OF_ASC_NODE',
  'ARG_OF_PERICENTER', 'MEAN_ANOMALY', 'NORAD_CAT_ID', 'REV_AT_EPOCH', 'BSTAR', 'MEAN_MOTION_DOT', 'MEAN_MOTION_DDOT'];

/**
 * Days since launch, from launch numbers such as 2026-181. The revolution counter would be
 * simpler, but it restarts on some old Starlinks, which made them look brand new.
 */
function launchAges(rows, fetched) {
  const split = (id) => [+id.slice(0, 4), +id.slice(5, 8)];
  const [year, last] = rows.map((r) => split(r[1])).reduce((a, b) => (b[0] > a[0] || (b[0] === a[0] && b[1] > a[1]) ? b : a), [0, 0]);
  const start = Date.UTC(year, 0, 1), sofar = Math.max(1, (fetched - start) / 86400000);
  const perDay = sofar > 45 ? last / sofar : 0.85; // too few launches in January to measure
  return (id) => { const [y, n] = split(id); return sofar + (year - y) * 365.25 - Math.min(365, n / perDay); };
}

let wasm = null;
const CATALOG = Symbol('WebAssembly catalogue');

/**
 * Loads the WebAssembly propagator (shared/sgp4.wasm). Afterwards readSatellites
 * sets catalogues up in it and identify runs its hot loops there. Resolves to
 * true when it is in use; never rejects, since satellite.js remains the fallback.
 */
export async function useNative(source) {
  try { wasm = await loadSgp4(source); } catch { wasm = null; }
  return !!wasm;
}
/** True when these satellites will be propagated in WebAssembly. */
export const isNative = (sats) => !!sats[CATALOG];

const toOmm = (row) => Object.fromEntries(COLUMNS.map((c, i) => [c, row[i]]));
const satrecOf = (o) => json2satrec({ ...o, EPHEMERIS_TYPE: 0, CLASSIFICATION_TYPE: 'U', ELEMENT_SET_NO: 999 });
const describe = (o, row, age) => ({ name: o.OBJECT_NAME, id: +o.NORAD_CAT_ID, launch: o.OBJECT_ID.slice(0, 8), perDay: +o.MEAN_MOTION,
  daysUp: age(o.OBJECT_ID), bright: row[14] === 1 });

/** options.native: a loaded propagator, or null to use satellite.js only. Defaults to the one useNative loaded. */
export function readSatellites(rows, fetched = Date.now(), { native = wasm } = {}) {
  const age = launchAges(rows, +new Date(fetched));
  if (native) {
    try { return readNative(rows, age, native); } catch { /* fall back to satellite.js */ }
  }
  const out = [];
  for (const row of rows) {
    const o = toOmm(row), rec = satrecOf(o);
    if (rec.error) continue;
    out.push({ rec, ...describe(o, row, age) });
  }
  return out;
}

function readNative(rows, age, native) {
  const omm = rows.map(toOmm), elements = new Float64Array(rows.length * 8);
  omm.forEach((o, i) => elements.set(elementsOf(o), i * 8));
  const cat = native.catalog(elements), out = [];
  omm.forEach((o, ix) => {
    if (cat.errors[ix]) return; // the same orbits satellite.js rejects at their epoch
    const sat = { ...describe(o, rows[ix], age), ix };
    // The satellite.js record is only built if something asks for it (lookAt, or the fallback).
    Object.defineProperty(sat, 'rec', { configurable: true, enumerable: true,
      get() { const rec = satrecOf(o); Object.defineProperty(this, 'rec', { value: rec, enumerable: true }); return rec; } });
    out.push(sat);
  });
  Object.defineProperty(out, CATALOG, { value: cat });
  return out;
}

export function isSunlit(p, sun) {
  const along = p.x * sun.x + p.y * sun.y + p.z * sun.z;
  if (along > 0) return true;
  return Math.hypot(p.x - along * sun.x, p.y - along * sun.y, p.z - along * sun.z) > RE;
}

export function lookAt(rec, date, observer) {
  const pv = propagate(rec, date);
  if (!pv || !pv.position || Number.isNaN(pv.position.x)) return null;
  const a = ecfToLookAngles(observer, eciToEcf(pv.position, gstime(date)));
  return { az: mod(a.azimuth / D, 360), el: a.elevation / D, range: a.rangeSat, eci: pv.position };
}

// Rough brightness at 1000 km, half lit. Lower is brighter.
function standardMagnitude(sat) {
  if (sat.id === 25544) return -1.8;          // International Space Station
  if (sat.id === 48274) return -0.3;          // Tiangong
  if (/BLUEBIRD|BLUEWALKER/.test(sat.name)) return 1.5;
  if (sat.id === 20580) return 2.2;           // Hubble
  if (sat.bright) return 3.8;                 // CelesTrak list of the brightest objects
  if (isStarlink(sat)) return isFresh(sat) ? 5 : 7;
  return 6;
}
const isStarlink = (sat) => sat.name.startsWith('STARLINK');
/** Recently launched: the period when Starlinks fly as a visible line. */
const isFresh = (sat) => sat.daysUp < (sat.perDay > 15.4 ? 110 : 45);
/** Settled between 480 and 570 km. Above 15.4 orbits a day it is still climbing, or coming down. */
const isWorking = (sat) => isStarlink(sat) && !isFresh(sat) && sat.perDay <= 15.4;

function apparentMagnitude(sat, look, sun, up) {
  // Phase angle at the satellite between the Sun and the observer.
  const c = Math.max(-1, Math.min(1, (sun.x * up.x + sun.y * up.y + sun.z * up.z)));
  const phase = Math.acos(c);
  const lit = Math.max(0.02, Math.sin(phase) + (Math.PI - phase) * Math.cos(phase));
  return standardMagnitude(sat) - 15 + 5 * Math.log10(look.range) - 2.5 * Math.log10(lit);
}

function observerEci(observer, date) {
  const th = gstime(date) + observer.longitude, f = 1 / 298.257, e2 = f * (2 - f), s = Math.sin(observer.latitude);
  const N = RE / Math.sqrt(1 - e2 * s * s);
  return { x: N * Math.cos(observer.latitude) * Math.cos(th), y: N * Math.cos(observer.latitude) * Math.sin(th), z: N * (1 - e2) * s };
}

/** One point of a pass, or null when the object is below 8 degrees or in the Earth's shadow. */
function passPoint(sat, t, k, observer, sky) {
  if (!k || k.el < 8 || !isSunlit(k.eci, sky.sun)) return null;
  const o = observerEci(observer, new Date(t));
  const v = { x: (o.x - k.eci.x) / k.range, y: (o.y - k.eci.y) / k.range, z: (o.z - k.eci.z) / k.range };
  return { t, az: k.az, el: k.el, range: k.range, mag: apparentMagnitude(sat, k, sky.sun, v) };
}
const passTimes = (t0, halfMs, stepMs = 15000) => {
  const times = [];
  for (let t = t0 - halfMs; t <= t0 + halfMs; t += stepMs) times.push(t);
  return times;
};

// Two ways to move the satellites, with the same results: satellite.js one
// object at a time, or the WebAssembly module a whole batch per call.
const viaSatelliteJs = {
  at(sats, date, observer) {
    return {
      position(sat) {
        const pv = propagate(sat.rec, date);
        return !pv || !pv.position || Number.isNaN(pv.position.x) ? null : pv.position;
      },
      look: (sat) => lookAt(sat.rec, date, observer),
    };
  },
  /** The part of each pass that is above the horizon and lit by the Sun. */
  tracks(sats, observer, t0, halfMs, sky) {
    const times = passTimes(t0, halfMs);
    return sats.map((sat) => times.map((t) => passPoint(sat, t, lookAt(sat.rec, new Date(t), observer), observer, sky)).filter(Boolean));
  },
};

function viaWasm(cat) {
  const lookFrom = (out, i) => ({ az: mod(out[i + 3] / D, 360), el: out[i + 4] / D, range: out[i + 5], eci: { x: out[i], y: out[i + 1], z: out[i + 2] } });
  return {
    at(sats, date, observer) {
      const { out, err } = cat.look(jday(date), observer.latitude, observer.longitude, observer.height);
      return {
        position: (sat) => (err[sat.ix] ? null : { x: out[6 * sat.ix], y: out[6 * sat.ix + 1], z: out[6 * sat.ix + 2] }),
        look: (sat) => (err[sat.ix] ? null : lookFrom(out, 6 * sat.ix)),
      };
    },
    tracks(sats, observer, t0, halfMs, sky) {
      const times = passTimes(t0, halfMs), steps = times.length;
      if (!sats.length) return [];
      const { out, err } = cat.track(sats.map((s) => s.ix), times.map((t) => jday(new Date(t))), observer.latitude, observer.longitude, observer.height);
      return sats.map((sat, j) => {
        const pts = [];
        for (let k = 0; k < steps; k++) {
          const row = j * steps + k;
          if (err[row] || out[6 * row + 4] / D < 8) continue; // passPoint would drop it: below 8 degrees
          const p = passPoint(sat, times[k], lookFrom(out, 6 * row), observer, sky);
          if (p) pts.push(p);
        }
        return pts;
      });
    },
  };
}

const STARS = [['Sirius', 6.752, -16.72, -1.46], ['Canopus', 6.4, -52.7, -0.74], ['Alpha Centauri', 14.66, -60.83, -0.27], ['Arcturus', 14.261, 19.18, -0.05],
  ['Vega', 18.616, 38.78, 0.03], ['Capella', 5.278, 46, 0.08], ['Rigel', 5.242, -8.2, 0.13], ['Procyon', 7.655, 5.22, 0.34], ['Achernar', 1.629, -57.24, 0.46],
  ['Betelgeuse', 5.919, 7.41, 0.5], ['Altair', 19.846, 8.87, 0.76], ['Aldebaran', 4.599, 16.51, 0.86], ['Antares', 16.49, -26.43, 0.96],
  ['Spica', 13.42, -11.16, 0.97], ['Fomalhaut', 22.961, -29.62, 1.16], ['Deneb', 20.69, 45.28, 1.25]];

export function fixedLights(date, lat, lon) {
  const obs = new A.Observer(lat, lon, 0), out = [];
  const add = (name, body, mag, kind) => {
    const eq = A.Equator(body, date, obs, true, true), hz = A.Horizon(date, obs, eq.ra, eq.dec, 'normal');
    if (hz.altitude > 2) out.push({ kind, name, mag, best: { t: +date, az: hz.azimuth, el: hz.altitude }, points: [{ t: +date, az: hz.azimuth, el: hz.altitude }] });
  };
  add('The Moon', A.Body.Moon, A.Illumination(A.Body.Moon, date).mag, 'moon');
  for (const p of ['Venus', 'Jupiter', 'Mars', 'Saturn', 'Mercury']) add(p, A.Body[p], A.Illumination(A.Body[p], date).mag, 'planet');
  for (const [name, ra, dec, mag] of STARS) { A.DefineStar(A.Body.Star1, ra, dec, 100); add(name, A.Body.Star1, mag, 'star'); }
  return out;
}
export function sunAltitude(date, lat, lon) {
  const obs = new A.Observer(lat, lon, 0), eq = A.Equator(A.Body.Sun, date, obs, true, true);
  return A.Horizon(date, obs, eq.ra, eq.dec, 'normal').altitude;
}

const HEIGHT = { low: 20, middle: 45, high: 78 };
const SURE = { exact: 2, about: 5, rough: 15 };
const bell = (x, sigma) => Math.exp(-0.5 * (x / sigma) ** 2);

function pointFit(p, q, sigmaMin) {
  let f = bell((p.t - q.time) / 60000, sigmaMin);
  if (q.az != null) {
    const gap = Math.abs(mod(p.az - q.az + 180, 360) - 180);
    f *= bell(gap * Math.min(1, Math.cos(p.el * D) * 1.25), 32); // directions blur near the top of the sky
  }
  if (q.height) f *= bell(p.el - HEIGHT[q.height], 17);
  return f;
}
const seen = (mag) => Math.max(0.03, Math.min(1, 1 - (mag - 0.5) * 0.14));

/**
 * q: { time: ms, lat, lon, az: degrees or null, height, motion, look, sure }
 * motion: 'steady' | 'still' | 'streak' | ''   look: 'one' | 'line' | 'blink' | ''
 */
export function identify(sats, q) {
  if (sats[CATALOG]) {
    try { return search(sats, q, viaWasm(sats[CATALOG])); } catch (e) { console.warn('WebAssembly propagation failed, using satellite.js', e); }
  }
  return search(sats, q, viaSatelliteJs);
}

function search(sats, q, mover) {
  const date = new Date(q.time), observer = { latitude: q.lat * D, longitude: q.lon * D, height: 0 };
  const sigma = SURE[q.sure] || 5, half = Math.max(4, sigma * 1.6) * 60000;
  const sun = sunVector(date), sunAlt = sunAltitude(date, q.lat, q.lon), sky = { sun };
  const dark = Math.max(0.02, Math.min(1, (-sunAlt - 2) / 5));
  const o = observerEci(observer, date), oLen = Math.hypot(o.x, o.y, o.z);
  const results = [], trains = new Map();
  let faint = 0;

  // Everything at the asked moment first, to drop what is nowhere near.
  const now = mover.at(sats, date, observer), near = [];
  for (const sat of sats) {
    const p = now.position(sat);
    if (!p) continue;
    const r = Math.hypot(p.x, p.y, p.z);
    const gap = Math.acos(Math.max(-1, Math.min(1, (p.x * o.x + p.y * o.y + p.z * o.z) / r / oLen)));
    const reach = Math.acos(Math.min(1, RE / r)) + sat.perDay * 2 * Math.PI * (half / 86400000) + 0.05;
    if (gap > reach) continue;
    if (isWorking(sat)) {
      const k = now.look(sat);
      if (k && k.el > 15 && isSunlit(k.eci, sun)) faint++;
      continue; // in its working orbit, normally too dim to notice
    }
    near.push(sat);
  }
  // Then the whole pass of the rest.
  const passes = mover.tracks(near, observer, q.time, half, sky);
  near.forEach((sat, j) => {
    const points = passes[j];
    if (!points.length) return;
    const item = { sat, points };
    if (isStarlink(sat) && isFresh(sat)) { if (!trains.has(sat.launch)) trains.set(sat.launch, []); trains.get(sat.launch).push(item); }
    else results.push({ kind: 'satellite', name: sat.name, id: sat.id, points });
  });

  for (const [launch, items] of trains) {
    // Follow the member nearest the asked time, and count how many are up together with it.
    let lead = null, leadFit = -1;
    for (const it of items) for (const p of it.points) { const f = pointFit(p, q, sigma); if (f > leadFit) { leadFit = f; lead = { it, p }; } }
    const together = items.map((it) => it.points.find((p) => p.t === lead.p.t)).filter(Boolean)
      .filter((p) => angle(p, lead.p) < 45);
    if (together.length >= 4) {
      const spread = Math.max(...together.map((a) => Math.max(...together.map((b) => angle(a, b)))));
      results.push({ kind: 'train', name: 'Starlink train', launch, count: together.length, spread, dots: together, points: lead.it.points });
    } else results.push({ kind: 'satellite', name: lead.it.sat.name, id: lead.it.sat.id, points: lead.it.points });
  }

  for (const r of results) {
    r.best = r.points.reduce((a, b) => (pointFit(b, q, sigma) > pointFit(a, q, sigma) ? b : a));
    r.mag = Math.min(...r.points.map((p) => p.mag)) - (r.kind === 'train' ? 1.5 : 0);
    r.score = pointFit(r.best, q, sigma) * seen(r.mag) * dark
      * ({ steady: 1, still: 0.04, streak: 0.12, '': 0.9 })[q.motion || '']
      * (r.kind === 'train' ? ({ line: 1.25, one: 0.45, blink: 0.1, '': 1 }) : ({ line: 0.12, one: 1, blink: 0.2, '': 0.95 }))[q.look || ''];
  }
  for (const r of fixedLights(date, q.lat, q.lon)) {
    const day = r.kind === 'moon' ? 1 : r.name === 'Venus' ? Math.max(0.15, dark) : dark;
    r.score = pointFit({ ...r.best, t: q.time }, q, sigma) * seen(r.mag) * day * (r.kind === 'star' ? 0.7 : r.kind === 'moon' ? 0.5 : 1)
      * ({ still: 1, steady: 0.05, streak: 0.02, '': 0.7 })[q.motion || '']
      * ({ one: 1, line: 0.03, blink: r.kind === 'star' && r.best.el < 30 ? 0.35 : 0.08, '': 0.95 })[q.look || ''];
    results.push(r);
  }
  mergeDocked(results);
  results.sort((a, b) => b.score - a.score);
  // With no direction or height given, everything overhead fits equally, so never call it strong.
  const vague = q.az == null && !q.height;
  // Two objects that fit about equally well mean neither can be singled out.
  const tied = results.length > 1 && results[1].score > 0.8 * results[0].score;
  for (const r of results) r.level = r === results[0] && r.score > 0.5 && !vague && !tied ? 'strong' : r.score > 0.17 ? 'possible' : 'weak';
  return { sunAlt, faint, results, matches: results.filter((r) => r.level !== 'weak').slice(0, 5) };
}

/** Modules and docked ships are listed one by one but are a single light, so keep the brightest. */
function mergeDocked(results) {
  const together = (a, b) => [a.points[0], a.points.at(-1)].every((p) => { const q = b.points.find((x) => x.t === p.t); return q && angle(p, q) < 0.5; });
  const ships = results.filter((r) => r.kind === 'satellite').sort((a, b) => a.mag - b.mag), kept = [];
  for (const r of ships) {
    if (kept.some((k) => together(r, k))) results.splice(results.indexOf(r), 1);
    else kept.push(r);
  }
}

export function angle(a, b) {
  const c = Math.sin(a.el * D) * Math.sin(b.el * D) + Math.cos(a.el * D) * Math.cos(b.el * D) * Math.cos((a.az - b.az) * D);
  return Math.acos(Math.max(-1, Math.min(1, c))) / D;
}
export function brightnessWords(m) {
  if (m < -3) return 'brighter than any star';
  if (m < -0.5) return 'as bright as the brightest stars or more';
  if (m < 1.5) return 'as bright as a bright star';
  if (m < 3.2) return 'easy to see in a town';
  if (m < 4.8) return 'faint, needs a fairly dark sky';
  return 'very faint, needs a dark sky';
}
/** Zenith centred chart, drawn as you see it lying on your back: east is on the left. */
export const project = (p, r) => { const d = (r * (90 - p.el)) / 90; return [-d * Math.sin(p.az * D), -d * Math.cos(p.az * D)]; };
