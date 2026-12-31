// The WebAssembly propagator (shared/sgp4.wasm, built from native/) against
// satellite.js, which stays the reference and the fallback.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { json2satrec, propagate, gstime, eciToEcf, ecfToLookAngles } from '../shared/vendor/satellite.js';
import { loadSgp4, elementsOf, jday } from '../shared/sgp4-native.js';
import { readSatellites, identify, isNative, useNative, COLUMNS } from '../engine.js';
import { overhead, syntheticCatalog } from './catalog.mjs';

const lib = await loadSgp4();
const D = Math.PI / 180;
const omm = (row) => Object.fromEntries(COLUMNS.map((c, i) => [c, row[i]]));
const satrec = (o) => json2satrec({ ...o, EPHEMERIS_TYPE: 0, CLASSIFICATION_TYPE: 'U', ELEMENT_SET_NO: 999 });

// name, launch, epoch, rev/day, e, inclination, node, perigee, mean anomaly, id, rev, B*, ndot, nddot, visual
const SAMPLE = [
  ['ISS (ZARYA)', '1998-067A', '2026-12-27T06:12:34.567890', 15.49812345, 0.0004123, 51.6412, 123.4567, 45.678, 314.15, 25544, 48000, 2.1e-4, 1e-4, 0, 1],
  ['STARLINK-31337', '2024-101A', '2026-12-26T18:00:01.000123', 15.06391, 0.0001421, 53.0541, 301.2, 87.1, 273.0, 59000, 9000, 3.3e-4, 2e-5, 0, 0],
  ['STARLINK-35000', '2026-296B', '2026-12-26T22:41:07.250000', 15.89, 0.0003, 43.0, 12.5, 90.0, 180.0, 66000, 40, 9e-4, 5e-4, 0, 0],
  ['NOAA 19', '2009-005A', '2026-12-27T01:02:03.456789', 14.1302, 0.0013, 99.19, 250.0, 120.0, 240.0, 33591, 92000, 1.1e-4, 0, 0, 0],
  ['MOLNIYA 1-93', '2004-005A', '2026-12-26T21:00:00.123456', 2.00634, 0.7213, 63.41, 200.1, 270.5, 12.3, 28163, 15000, 1e-4, 0, 0, 0],
  ['INTELSAT 40E', '2023-052A', '2026-12-27T00:00:00.000000', 1.00271, 0.0002, 0.05, 85.0, 150.0, 210.0, 56174, 1300, 0, 0, 0, 0],
  ['GTO R/B', '2026-288B', '2026-12-25T12:00:00.000000', 2.27, 0.73, 27.0, 10.0, 178.0, 5.0, 66500, 30, 5e-4, 0, 0, 0],
  ['NAVSTAR 81', '2018-109A', '2026-12-26T09:30:00.000000', 2.00561, 0.0031, 55.2, 177.0, 190.0, 170.0, 43873, 6000, 0, 0, 0, 0],
  ['RETROGRADE GEO', '1990-001A', '2026-12-26T12:00:00.000000', 1.0027, 0.0005, 179.95, 40.0, 10.0, 20.0, 20001, 100, 0, 0, 0, 0],
  ['LOW PERIGEE', '2026-300A', '2026-12-27T03:00:00.000000', 16.1, 0.012, 51.6, 60.0, 30.0, 300.0, 66600, 5, 2.5e-3, 0, 0, 0],
];

test('positions match satellite.js to well under a metre for three days either side of the epoch', () => {
  const cat = lib.catalog(new Float64Array(SAMPLE.map(omm).flatMap(elementsOf)));
  const recs = SAMPLE.map((r) => satrec(omm(r)));
  assert.deepEqual([...cat.errors], recs.map((r) => r.error));
  let worstR = 0, worstV = 0, compared = 0;
  const t0 = Date.parse('2026-12-27T00:00:00Z');
  for (let m = -3 * 1440; m <= 3 * 1440; m += 17) {
    const date = new Date(t0 + m * 60000), { out, err } = cat.propagate(jday(date));
    recs.forEach((rec, i) => {
      const pv = propagate(rec, date);
      assert.equal(!pv, err[i] !== 0, `${SAMPLE[i][0]} at ${m} min: same success`);
      if (!pv) return;
      const p = pv.position, v = pv.velocity, o = out.subarray(6 * i, 6 * i + 6);
      worstR = Math.max(worstR, Math.hypot(p.x - o[0], p.y - o[1], p.z - o[2]));
      worstV = Math.max(worstV, Math.hypot(v.x - o[3], v.y - o[4], v.z - o[5]));
      compared++;
    });
  }
  assert.ok(compared > 4000, `compared ${compared}`);
  assert.ok(worstR < 1e-3, `worst position difference ${worstR} km`);
  assert.ok(worstV < 1e-6, `worst velocity difference ${worstV} km/s`);
});

test('deep space objects stay matched ten days out (the oldest orbits the page keeps)', () => {
  const deep = SAMPLE.filter((r) => r[3] < 6.4);
  const cat = lib.catalog(new Float64Array(deep.map(omm).flatMap(elementsOf)));
  const recs = deep.map((r) => satrec(omm(r)));
  let worst = 0;
  // Out and back again exercises the cached resonance integrator in both directions.
  for (const m of [14400, 7200, 100, -50, -14400, -720, 13000]) {
    const date = new Date(Date.parse('2026-12-27T00:00:00Z') + m * 60000), { out } = cat.propagate(jday(date));
    recs.forEach((rec, i) => {
      const p = propagate(rec, date).position;
      worst = Math.max(worst, Math.hypot(p.x - out[6 * i], p.y - out[6 * i + 1], p.z - out[6 * i + 2]));
    });
  }
  assert.ok(worst < 1e-3, `worst ${worst} km`);
});

test('azimuth, elevation and range match satellite.js', () => {
  const cat = lib.catalog(new Float64Array(SAMPLE.map(omm).flatMap(elementsOf)));
  const recs = SAMPLE.map((r) => satrec(omm(r)));
  const observer = { latitude: 18.53 * D, longitude: 73.85 * D, height: 0.56 };
  for (const iso of ['2026-12-27T13:15:00Z', '2026-12-28T02:00:00.250Z']) {
    const date = new Date(iso), { out, err } = cat.look(jday(date), observer.latitude, observer.longitude, observer.height);
    assert.ok(Math.abs(cat.lib.ex.sgp4_gstime(jday(date)) - gstime(date)) < 1e-12);
    recs.forEach((rec, i) => {
      const pv = propagate(rec, date);
      if (!pv) return assert.notEqual(err[i], 0);
      const a = ecfToLookAngles(observer, eciToEcf(pv.position, gstime(date)));
      const o = out.subarray(6 * i, 6 * i + 6);
      assert.ok(Math.abs(a.azimuth - o[3]) < 1e-9 && Math.abs(a.elevation - o[4]) < 1e-9 && Math.abs(a.rangeSat - o[5]) < 1e-6, SAMPLE[i][0]);
    });
  }
});

test('orbits satellite.js rejects at their epoch are rejected too', () => {
  const bad = [
    [...SAMPLE[0].slice(0, 4), 1.2, ...SAMPLE[0].slice(5)],      // eccentricity above 1
    [...SAMPLE[0].slice(0, 3), 17.5, 0.0, ...SAMPLE[0].slice(5)], // below the Earth's surface
  ];
  for (const row of bad) {
    const rec = satrec(omm(row)), cat = lib.catalog(new Float64Array(elementsOf(omm(row))));
    assert.ok(rec.error !== 0);
    assert.equal(cat.errors[0], rec.error);
  }
  const rows = [...bad, SAMPLE[0]];
  assert.deepEqual(readSatellites(rows, Date.UTC(2026, 11, 27), { native: lib }).map((s) => s.name),
    readSatellites(rows, Date.UTC(2026, 11, 27), { native: null }).map((s) => s.name));
});

const near = (a, b, tol, msg) => assert.ok(Math.abs(a - b) <= tol * Math.max(1, Math.abs(b)), `${msg}: ${a} vs ${b}`);
function sameAnswer(a, b, label) {
  assert.equal(a.sunAlt, b.sunAlt);
  assert.equal(a.faint, b.faint, `${label}: faint Starlinks`);
  assert.deepEqual(a.results.map((r) => [r.kind, r.name, r.id, r.count, r.level]), b.results.map((r) => [r.kind, r.name, r.id, r.count, r.level]), `${label}: ranking`);
  a.results.forEach((r, i) => {
    const s = b.results[i];
    near(r.score, s.score, 1e-9, `${label} ${r.name} score`);
    near(r.mag, s.mag, 1e-9, `${label} ${r.name} brightness`);
    assert.deepEqual(r.points.map((p) => p.t), s.points.map((p) => p.t), `${label} ${r.name} pass times`);
    r.points.forEach((p, k) => { near(p.az, s.points[k].az, 1e-8, `${label} az`); near(p.el, s.points[k].el, 1e-8, `${label} el`); });
  });
  assert.deepEqual(a.matches.map((m) => m.name), b.matches.map((m) => m.name));
}

const pune = { lat: 18.53, lon: 73.85 }, dusk = Date.UTC(2026, 11, 27, 13, 15);
const ask = (more) => ({ ...pune, time: dusk, az: null, height: '', motion: '', look: '', sure: 'about', ...more });
const iss = () => overhead({ ...pune, time: dusk, name: 'ISS (ZARYA)', id: 25544, rev: 50000 });

test('identify gives the same ranked answers either way on the hand-made passes', () => {
  const train = Array.from({ length: 20 }, (_, i) => overhead({ ...pune, time: dusk, name: `STARLINK-${i}`, id: 60000 + i, perDay: 15.9, lagSec: (i - 10) * 2 }));
  const ship = iss(); ship[0] = 'PROGRESS'; ship[9] = 90000;
  const cases = [
    ['station', [iss()], ask({ height: 'high', motion: 'steady', look: 'one' })],
    ['train', [...train, iss()], ask({ height: 'high', motion: 'steady', look: 'line' })],
    ['old starlink', [overhead({ ...pune, time: dusk, name: 'STARLINK-1', id: 50000, perDay: 15.05, launch: '2023-020' })], ask({ height: 'high' })],
    ['docked', [ship, iss()], ask({ height: 'high', motion: 'steady', look: 'one' })],
    ['twins', [iss(), overhead({ ...pune, time: dusk, inc: 80, name: 'TWIN', id: 48274 })], ask({ height: 'high', motion: 'steady', look: 'one' })],
    ['far away', [overhead({ lat: -30, lon: -60, time: dusk, name: 'ISS (ZARYA)', id: 25544 })], ask({ height: 'high' })],
    ['an hour later', [iss()], ask({ time: dusk + 3600e3, height: 'high', motion: 'steady' })],
    ['nothing', [], ask({ az: 90, height: 'low', motion: 'still', look: 'one' })],
  ];
  for (const [label, rows, q] of cases) {
    const wasm = readSatellites(rows, dusk, { native: lib }), js = readSatellites(rows, dusk, { native: null });
    assert.ok(isNative(wasm) && !isNative(js));
    sameAnswer(identify(wasm, q), identify(js, q), label);
  }
});

test('identify gives the same ranked answers either way on a 3000 object catalogue', () => {
  const fetched = Date.UTC(2026, 11, 27), rows = syntheticCatalog({ size: 3000, fetched, seed: 11 });
  const wasm = readSatellites(rows, fetched, { native: lib }), js = readSatellites(rows, fetched, { native: null });
  assert.equal(wasm.length, js.length);
  const queries = [
    { lat: 18.53, lon: 73.85, time: Date.UTC(2026, 11, 27, 13, 30), az: 270, height: 'middle', motion: 'steady', look: 'one', sure: 'about' },
    { lat: 51.5, lon: -0.12, time: Date.UTC(2026, 11, 27, 17, 0), az: null, height: '', motion: '', look: 'line', sure: 'rough' },
    { lat: -33.9, lon: 151.2, time: Date.UTC(2026, 11, 27, 9, 45), az: 0, height: 'high', motion: 'steady', look: '', sure: 'exact' },
    { lat: 40.7, lon: -74.0, time: Date.UTC(2026, 11, 29, 23, 10), az: 135, height: 'low', motion: '', look: 'one', sure: 'rough' },
  ];
  let found = 0;
  for (const q of queries) {
    const a = identify(wasm, q), b = identify(js, q);
    found += b.results.filter((r) => r.kind !== 'star' && r.kind !== 'planet' && r.kind !== 'moon').length;
    sameAnswer(a, b, new Date(q.time).toISOString());
  }
  assert.ok(found > 10, `the queries should find satellites (found ${found})`);
});

test('without WebAssembly everything still works through satellite.js', async () => {
  assert.equal(await useNative(new Uint8Array([0, 1, 2, 3])), false);
  const sats = readSatellites([iss()], dusk);
  assert.equal(isNative(sats), false);
  assert.equal(identify(sats, ask({ height: 'high', motion: 'steady', look: 'one' })).matches[0].name, 'ISS (ZARYA)');
  assert.equal(await useNative(), true);
  assert.equal(isNative(readSatellites([iss()], dusk)), true);
  assert.equal(await useNative(new URL('./missing.wasm', import.meta.url)), false);
});

test('a satellite list built in WebAssembly still offers satellite.js records', () => {
  const [sat] = readSatellites([SAMPLE[0]], dusk, { native: lib });
  assert.equal(typeof sat.rec.no, 'number');
  assert.ok(propagate(sat.rec, new Date(dusk)).position);
});

test('the committed module exports the batch interface and nothing else', () => {
  const mod = new WebAssembly.Module(readFileSync(new URL('../shared/sgp4.wasm', import.meta.url)));
  assert.deepEqual(WebAssembly.Module.imports(mod), []);
  assert.deepEqual(WebAssembly.Module.exports(mod).map((e) => e.name).sort(),
    ['memory', 'sgp4_alloc', 'sgp4_free', 'sgp4_gstime', 'sgp4_init', 'sgp4_look', 'sgp4_propagate', 'sgp4_satrec_size', 'sgp4_track']);
});
