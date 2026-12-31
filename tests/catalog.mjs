// Orbit records for tests and benchmarks, in the row format of data/*.json
// (engine.js COLUMNS plus the "visual" flag).
import { gstime } from '../shared/vendor/satellite.js';

const D = Math.PI / 180;

/**
 * A circular orbit that passes straight over a place at a time, built only from
 * the geometry of the orbit, so the search is tested end to end.
 */
export function overhead({ lat, lon, time, inc = 53, perDay = 15.6, name, id, rev = 100, lagSec = 0, launch = '2026-250' }) {
  const u = Math.asin(Math.sin(lat * D) / Math.sin(inc * D));
  const dl = Math.atan2(Math.cos(inc * D) * Math.sin(u), Math.cos(u));
  const lst = gstime(new Date(time)) + lon * D;
  const raan = (((lst - dl) / D) % 360 + 360) % 360, arg = ((u / D - lagSec * perDay * 360 / 86400) % 360 + 360) % 360;
  return [name, launch + 'A', new Date(time).toISOString().replace('Z', ''), perDay, 0.0001, inc, raan, 0, arg, id, rev, 0, 0, 0, 0];
}

// Small deterministic generator (mulberry32), so every run builds the same catalogue.
function random(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/**
 * About `size` objects shaped like the CelesTrak groups the page downloads
 * (starlink, last-30-days, stations, visual): mostly working Starlinks in their
 * shells, a few fresh Starlink trains, other low orbits, and some geostationary,
 * transfer, Molniya and navigation orbits. Epochs fall in the two days before `fetched`.
 */
export function syntheticCatalog({ size = 10000, fetched = Date.UTC(2026, 11, 27), seed = 7 } = {}) {
  const rnd = random(seed), pick = (a) => a[Math.floor(rnd() * a.length)], between = (a, b) => a + (b - a) * rnd();
  const rows = [];
  let id = 40000;
  const epoch = () => new Date(fetched - rnd() * 2 * 86400000).toISOString().replace('Z', '').replace(/\.(\d{3})$/, (m, ms) => `.${ms}${String(Math.floor(rnd() * 1000)).padStart(3, '0')}`);
  const add = (name, launch, perDay, ecc, inc, raan, argp, ma, bstar, visual = 0) =>
    rows.push([name, launch, epoch(), perDay, ecc, inc, raan, argp, ma, id++, Math.floor(between(100, 40000)), bstar, 0, 0, visual]);

  add('ISS (ZARYA)', '1998-067A', 15.4995, 0.0004, 51.64, between(0, 360), between(0, 360), between(0, 360), 2.4e-4, 1);
  rows.at(-1)[9] = 25544;
  add('CSS (TIANHE)', '2021-035A', 15.61, 0.0005, 41.47, between(0, 360), between(0, 360), between(0, 360), 3e-4, 1);
  rows.at(-1)[9] = 48274;
  add('HST', '1990-037B', 15.27, 0.0002, 28.47, between(0, 360), between(0, 360), between(0, 360), 4e-5, 1);
  rows.at(-1)[9] = 20580;

  const deep = Math.round(size * 0.015), trains = 20, perTrain = 24, other = Math.round(size * 0.08);
  const working = size - rows.length - deep - trains * perTrain - other;

  const shells = [[53.05, 15.06], [43, 15.1], [70, 15.0], [97.6, 15.1], [53.2, 15.12]];
  for (let i = 0; i < working; i++) {
    const [inc, perDay] = pick(shells), y = 2020 + Math.floor(rnd() * 6);
    add(`STARLINK-${1000 + i}`, `${y}-${String(1 + Math.floor(rnd() * 220)).padStart(3, '0')}A`, perDay + between(-0.02, 0.02), between(0.0001, 0.0003),
      inc, between(0, 360), between(0, 360), between(0, 360), between(1e-4, 6e-4));
  }
  for (let k = 0; k < trains; k++) {
    // a launch from the last few weeks: one plane, satellites strung out along it
    const launch = `2026-${280 + k * 3}`, raan = between(0, 360), inc = pick([43, 53.1, 97.6]), perDay = between(15.5, 15.95), lead = between(0, 360);
    for (let j = 0; j < perTrain; j++) add(`STARLINK-${20000 + k * perTrain + j}`, `${launch}${String.fromCharCode(65 + (j % 26))}`, perDay, 0.0002, inc, raan, 90, lead - j * 0.35, 8e-4);
  }
  for (let i = 0; i < other; i++) {
    add(`OBJECT ${i}`, `${2000 + Math.floor(rnd() * 27)}-${String(1 + Math.floor(rnd() * 200)).padStart(3, '0')}B`, between(12.5, 16.2),
      between(0, 0.02), between(0, 100), between(0, 360), between(0, 360), between(0, 360), between(0, 8e-4), rnd() < 0.05 ? 1 : 0);
  }
  for (let i = 0; i < deep; i++) {
    const kind = i % 4, launch = `2026-${String(250 + (i % 90)).padStart(3, '0')}C`;
    if (kind === 0) add(`GEO ${i}`, launch, between(1.0025, 1.003), between(0, 0.001), between(0, 3), between(0, 360), between(0, 360), between(0, 360), 0);
    else if (kind === 1) add(`GTO R/B ${i}`, launch, between(2.2, 2.4), between(0.71, 0.74), between(5, 28), between(0, 360), between(0, 360), between(0, 360), between(1e-4, 1e-3));
    else if (kind === 2) add(`MOLNIYA ${i}`, launch, between(2.004, 2.008), between(0.68, 0.74), 63.4, between(0, 360), 270, between(0, 360), between(0, 2e-4));
    else add(`NAVSTAR ${i}`, launch, between(2.0052, 2.0058), between(0.001, 0.02), 55, between(0, 360), between(0, 360), between(0, 360), 0);
  }
  return rows;
}
