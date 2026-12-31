// Loads the WebAssembly SGP4 propagator (shared/sgp4.wasm, built from native/)
// and wraps its batch functions. engine.js uses it when it loads and falls back
// to satellite.js when it does not.
//
// Everything that turns dates and orbit records into numbers is done here, in
// JavaScript, with the same operations satellite.js uses, so the WebAssembly
// path starts from bit-identical inputs.

const DEG = Math.PI / 180;
const XPDOTP = 1440 / (2 * Math.PI); // rev/day to rad/min

/** Julian date of a moment, the way satellite.js computes it from a Date. */
export function jday(date) {
  const y = date.getUTCFullYear(), mon = date.getUTCMonth() + 1;
  return julian(y, mon, date.getUTCDate(), date.getUTCHours(), date.getUTCMinutes(), date.getUTCSeconds(), date.getUTCMilliseconds());
}
function julian(y, mon, day, hr, minute, sec, ms = 0) {
  return 367 * y - Math.floor(7 * (y + Math.floor((mon + 9) / 12)) * 0.25) + Math.floor(275 * mon / 9) + day + 1721013.5
    + ((ms / 6e4 + sec / 60 + minute) / 60 + hr) / 24;
}
function days2mdhms(year, days) {
  const months = [31, year % 4 === 0 ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
  const dayofyr = Math.floor(days);
  let i = 1, inttemp = 0;
  while (dayofyr > inttemp + months[i - 1] && i < 12) { inttemp += months[i - 1]; i += 1; }
  let temp = (days - dayofyr) * 24;
  const hr = Math.floor(temp);
  temp = (temp - hr) * 60;
  const minute = Math.floor(temp);
  return { mon: i, day: dayofyr - inttemp, hr, minute, sec: (temp - minute) * 60 };
}

/**
 * The eight SGP4 inputs of one CelesTrak OMM record, in sgp4::Elements order:
 * epoch Julian date, B*, eccentricity, argument of perigee, inclination,
 * mean anomaly (rad), mean motion (rad/min), node (rad). Same steps as
 * satellite.js json2satrec, including its sub-millisecond epoch handling.
 */
export function elementsOf(o) {
  const iso = o.EPOCH.endsWith('Z') ? o.EPOCH : `${o.EPOCH}Z`;
  const d = new Date(iso);
  const frac = /\.(\d+)Z$/.exec(iso)?.[1] ?? '';
  const micro = frac.length > 3 ? +`0.${frac.slice(3)}` / 1e3 : 0;
  const year = d.getUTCFullYear();
  const days = (d.valueOf() - new Date(Date.UTC(year, 0, 1, 0, 0, 0)).valueOf()) / 864e5 + micro / 86400 + 1;
  const { mon, day, hr, minute, sec } = days2mdhms(year, days);
  return [julian(year, mon, day, hr, minute, sec), Number(o.BSTAR), Number(o.ECCENTRICITY), Number(o.ARG_OF_PERICENTER) * DEG,
    Number(o.INCLINATION) * DEG, Number(o.MEAN_ANOMALY) * DEG, Number(o.MEAN_MOTION) / XPDOTP, Number(o.RA_OF_ASC_NODE) * DEG];
}

// Only used by a build made with -DSGP4_JS_MATH, which imports these instead
// of using the C++ versions. Harmless otherwise.
const MATH = { sin: Math.sin, cos: Math.cos, atan: Math.atan, atan2: Math.atan2, asin: Math.asin, acos: Math.acos,
  log: Math.log, exp: Math.exp, pow: Math.pow, fmod: (a, b) => a % b };

async function wasmBytes(url) {
  if (url.protocol === 'file:') { // Node, for the tests and scripts
    const { readFile } = await import('node:fs/promises');
    return readFile(url);
  }
  const r = await fetch(url);
  if (!r.ok) throw new Error(`${r.status} for ${url}`);
  return r.arrayBuffer();
}

/**
 * Instantiates the module. `source` may be the module's bytes or a URL; by
 * default sgp4.wasm next to this file. Rejects if WebAssembly is unavailable.
 */
export async function loadSgp4(source = new URL('./sgp4.wasm', import.meta.url)) {
  if (typeof WebAssembly !== 'object') throw new Error('no WebAssembly');
  const bytes = source instanceof URL ? await wasmBytes(source) : source;
  const { instance } = await WebAssembly.instantiate(bytes, { math: MATH });
  return new Sgp4(instance.exports);
}

class Sgp4 {
  constructor(ex) {
    this.ex = ex;
    this.recSize = ex.sgp4_satrec_size();
    this.registry = typeof FinalizationRegistry === 'function' ? new FinalizationRegistry((p) => ex.sgp4_free(p)) : null;
  }
  alloc(bytes) {
    const p = this.ex.sgp4_alloc(bytes);
    if (!p) throw new Error('WebAssembly memory exhausted');
    return p;
  }
  /** Initialises a catalogue from rows of elementsOf() values, flattened (8 per satellite). */
  catalog(elements) { return new Catalog(this, elements); }
}

class Catalog {
  constructor(lib, elements) {
    const n = elements.length / 8, ex = lib.ex;
    this.lib = lib;
    this.n = n;
    this.recs = lib.alloc(n * lib.recSize);
    lib.registry?.register(this, this.recs);
    const el = lib.alloc(n * 64), err = lib.alloc(n * 4 || 4);
    new Float64Array(ex.memory.buffer, el, n * 8).set(elements);
    ex.sgp4_init(el, n, this.recs, err);
    /** Error code of each satellite at its epoch (0 when usable). */
    this.errors = new Int32Array(ex.memory.buffer, err, n).slice();
    ex.sgp4_free(el);
    ex.sgp4_free(err);
  }
  // Runs fn(out, err) with scratch buffers of `rows` result rows, returns copies.
  run(rows, fn) {
    const { lib } = this, ex = lib.ex;
    const out = lib.alloc(rows * 48 || 8), err = lib.alloc(rows * 4 || 4);
    try {
      fn(out, err);
      return { out: new Float64Array(ex.memory.buffer, out, rows * 6).slice(), err: new Int32Array(ex.memory.buffer, err, rows).slice() };
    } finally {
      ex.sgp4_free(out);
      ex.sgp4_free(err);
    }
  }
  /** TEME position and velocity of every satellite: out has x, y, z, vx, vy, vz per satellite. */
  propagate(jd) {
    return this.run(this.n, (out, err) => this.lib.ex.sgp4_propagate(this.recs, this.n, jd, out, err));
  }
  /** Position plus azimuth, elevation (rad) and range seen from lat, lon (rad), height (km). */
  look(jd, lat, lon, height = 0) {
    return this.run(this.n, (out, err) => this.lib.ex.sgp4_look(this.recs, this.n, jd, lat, lon, height, out, err));
  }
  /** look() for the satellites at `indices`, at every Julian date in `jds`; rows are satellite major. */
  track(indices, jds, lat, lon, height = 0) {
    const { lib } = this, ex = lib.ex, m = indices.length, steps = jds.length;
    const idx = lib.alloc(m * 4 || 4), times = lib.alloc(steps * 8 || 8);
    try {
      new Int32Array(ex.memory.buffer, idx, m).set(indices);
      new Float64Array(ex.memory.buffer, times, steps).set(jds);
      return this.run(m * steps, (out, err) => ex.sgp4_track(this.recs, idx, m, times, steps, lat, lon, height, out, err));
    } finally {
      ex.sgp4_free(idx);
      ex.sgp4_free(times);
    }
  }
}
