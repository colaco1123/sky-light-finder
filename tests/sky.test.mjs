import test from 'node:test';
import assert from 'node:assert/strict';
import { twoline2satrec, propagate, gstime } from '../shared/vendor/satellite.js';
import * as A from '../shared/vendor/astronomy.js';
import { readSatellites, isSunlit, identify, lookAt, fixedLights, sunAltitude, project, compass, angle } from '../engine.js';
import { sunVector } from '../shared/sun.js';
import { zonedToDate, dateToZoned, searchCities, parseCoordinates, nearestCity } from '../shared/places.js';
import { readFileSync } from 'node:fs';

const near = (a, b, tol, msg) => assert.ok(Math.abs(a - b) <= tol, `${msg || ''} got ${a}, wanted ${b}`);

test('orbit maths matches the published SGP4 verification case (Vallado 2006, satellite 00005)', () => {
  const rec = twoline2satrec('1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753',
    '2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667');
  const epoch = Date.UTC(2000, 0, 1) + (179.78495062 - 1) * 86400000;
  const at = (min) => propagate(rec, new Date(epoch + min * 60000)).position;
  const a = at(0), b = at(360);
  near(a.x, 7022.46529, 0.01); near(a.y, -1400.08297, 0.01); near(a.z, 0.03995, 0.01);
  near(b.x, -7154.0312, 0.01); near(b.y, -3783.17683, 0.01); near(b.z, -3536.19412, 0.01);
});

test('the simple Sun vector agrees with astronomy-engine', () => {
  for (const d of ['2026-03-20T12:00Z', '2026-06-21T03:00Z', '2026-12-27T18:00Z']) {
    const date = new Date(d), v = sunVector(date), eq = A.Equator('Sun', date, new A.Observer(0, 0, 0), true, false);
    near(Math.asin(v.z) * 180 / Math.PI, eq.dec, 0.05, d);
  }
});

test('Earth shadow', () => {
  const sun = { x: 1, y: 0, z: 0 };
  assert.equal(isSunlit({ x: 7000, y: 0, z: 0 }, sun), true);
  assert.equal(isSunlit({ x: -7000, y: 0, z: 0 }, sun), false);
  assert.equal(isSunlit({ x: -2000, y: 7000, z: 0 }, sun), true);
});

// Builds a circular orbit that passes straight over a place at a time, using only the
// geometry of the orbit, so the search is tested end to end.
const D = Math.PI / 180;
function overhead({ lat, lon, time, inc = 53, perDay = 15.6, name, id, rev = 100, lagSec = 0, launch = '2026-250' }) {
  const u = Math.asin(Math.sin(lat * D) / Math.sin(inc * D));
  const dl = Math.atan2(Math.cos(inc * D) * Math.sin(u), Math.cos(u));
  const lst = gstime(new Date(time)) + lon * D;
  const raan = (((lst - dl) / D) % 360 + 360) % 360, arg = ((u / D - lagSec * perDay * 360 / 86400) % 360 + 360) % 360;
  return [name, launch + 'A', new Date(time).toISOString().replace('Z', ''), perDay, 0.0001, inc, raan, 0, arg, id, rev, 0, 0, 0, 0];
}
const pune = { lat: 18.53, lon: 73.85 };
const dusk = Date.UTC(2026, 11, 27, 13, 15); // 18:45 in Pune, Sun about 9 degrees down

test('test orbit really is overhead', () => {
  const [sat] = readSatellites([overhead({ ...pune, time: dusk, name: 'ISS (ZARYA)', id: 25544 })]);
  const k = lookAt(sat.rec, new Date(dusk), { latitude: pune.lat * D, longitude: pune.lon * D, height: 0 });
  assert.ok(k.el > 85, `elevation ${k.el}`);
  near(sunAltitude(new Date(dusk), pune.lat, pune.lon), -9, 2);
});

const ask = (more) => ({ ...pune, time: dusk, az: null, height: '', motion: '', look: '', sure: 'about', ...more });
const iss = () => overhead({ ...pune, time: dusk, name: 'ISS (ZARYA)', id: 25544, rev: 50000 });

test('a bright steady light overhead is the space station', () => {
  const r = identify(readSatellites([iss()]), ask({ height: 'high', motion: 'steady', look: 'one' }));
  assert.equal(r.matches[0].name, 'ISS (ZARYA)');
  assert.equal(r.matches[0].level, 'strong');
});

test('the same pass is not offered in daylight, at midnight, or an hour later', () => {
  const noon = Date.UTC(2026, 11, 27, 7, 0), midnight = Date.UTC(2026, 11, 27, 19, 0);
  for (const t of [noon, midnight]) {
    const sats = readSatellites([overhead({ ...pune, time: t, name: 'ISS (ZARYA)', id: 25544 })]);
    const r = identify(sats, ask({ time: t, height: 'high', motion: 'steady' }));
    assert.ok(!r.matches.some((m) => m.kind === 'satellite'), new Date(t).toISOString());
  }
  const late = identify(readSatellites([iss()]), ask({ time: dusk + 3600e3, height: 'high', motion: 'steady' }));
  assert.ok(!late.matches.some((m) => m.kind === 'satellite'));
});

test('a line of lights is a fresh Starlink train, reported once', () => {
  const rows = Array.from({ length: 20 }, (_, i) => overhead({ ...pune, time: dusk, name: `STARLINK-${i}`, id: 60000 + i, perDay: 15.9, lagSec: (i - 10) * 2 }));
  const r = identify(readSatellites([...rows, iss()]), ask({ height: 'high', motion: 'steady', look: 'line' }));
  assert.equal(r.matches[0].kind, 'train');
  assert.equal(r.matches[0].count, 20);
  assert.equal(r.results.filter((m) => m.kind === 'train').length, 1);
});

test('old Starlinks are counted, not listed', () => {
  const r = identify(readSatellites([overhead({ ...pune, time: dusk, name: 'STARLINK-1', id: 50000, perDay: 15.05, launch: '2023-020' })]), ask({ height: 'high' }));
  assert.equal(r.faint, 1);
  assert.ok(!r.matches.some((m) => m.kind !== 'planet' && m.kind !== 'star' && m.kind !== 'moon'));
});

test('an old Starlink coming down with a restarted revolution counter is not a train', () => {
  const rows = Array.from({ length: 8 }, (_, i) => overhead({ ...pune, time: dusk, name: `STARLINK-${i}`, id: 50000 + i, perDay: 15.8, rev: 600, launch: '2022-001', lagSec: i }));
  const latest = overhead({ lat: -30, lon: -60, time: dusk, name: 'NEWEST', id: 70000, launch: '2026-296' });
  const r = identify(readSatellites([...rows, latest], dusk), ask({ height: 'high', look: 'line' }));
  assert.ok(!r.results.some((m) => m.kind === 'train'));
});

test('ships docked to the station are not listed separately', () => {
  const ship = iss(); ship[0] = 'PROGRESS'; ship[9] = 90000;
  const r = identify(readSatellites([ship, iss()]), ask({ height: 'high', motion: 'steady', look: 'one' }));
  assert.deepEqual(r.results.filter((m) => m.kind === 'satellite').map((m) => m.name), ['ISS (ZARYA)']);
  assert.equal(r.matches[0].level, 'strong');
});

test('two equally good candidates are both only possible', () => {
  const twin = overhead({ ...pune, time: dusk, inc: 80, name: 'TWIN', id: 48274 }); // same moment, another direction
  const r = identify(readSatellites([iss(), twin]), ask({ height: 'high', motion: 'steady', look: 'one' }));
  assert.ok(r.matches.length >= 2 && r.matches.every((m) => m.level === 'possible'));
});

test('no direction and no height never gives a strong match', () => {
  assert.ok(identify(readSatellites([iss()]), ask({})).results.every((m) => m.level !== 'strong'));
});

test('a bright light that stays put is a planet or star in the right place', () => {
  const sky = fixedLights(new Date(dusk), pune.lat, pune.lon).filter((x) => x.kind === 'planet' || x.kind === 'star').sort((a, b) => a.mag - b.mag)[0];
  const r = identify([], ask({ az: Math.round(sky.best.az / 45) * 45 % 360, height: sky.best.el < 32 ? 'low' : sky.best.el < 62 ? 'middle' : 'high', motion: 'still', look: 'one' }));
  assert.equal(r.matches[0].name, sky.name);
});

test('satellites that go nowhere near the place are ignored', () => {
  const r = identify(readSatellites([overhead({ lat: -30, lon: -60, time: dusk, name: 'ISS (ZARYA)', id: 25544 })]), ask({ height: 'high' }));
  assert.ok(!r.results.some((m) => m.kind === 'satellite'));
});

test('sky chart puts east on the left and overhead in the middle', () => {
  assert.ok(project({ az: 90, el: 0 }, 100)[0] < -99);
  near(project({ az: 0, el: 0 }, 100)[1], -100, 1e-9);
  near(Math.hypot(...project({ az: 123, el: 90 }, 100)), 0, 1e-9);
  assert.equal(compass(359), 'north'); assert.equal(compass(-90), 'west');
  near(angle({ az: 0, el: 0 }, { az: 90, el: 0 }), 90, 1e-9);
});

test('clock times convert both ways, including daylight saving', () => {
  assert.equal(zonedToDate('2026-12-27T18:45', 'Asia/Kolkata').toISOString(), '2026-12-27T13:15:00.000Z');
  assert.equal(zonedToDate('2026-07-01T12:00', 'Europe/Berlin').toISOString(), '2026-07-01T10:00:00.000Z');
  assert.equal(zonedToDate('2026-01-01T12:00', 'Europe/Berlin').toISOString(), '2026-01-01T11:00:00.000Z');
  assert.equal(dateToZoned(new Date('2026-12-27T13:15:00Z'), 'Asia/Kolkata'), '2026-12-27T18:45');
});

test('place search', () => {
  const list = JSON.parse(readFileSync(new URL('../shared/cities.json', import.meta.url))).map(([name, region, country, lat, lon, tz]) => ({ name, region, country, lat, lon, tz }));
  assert.equal(searchCities(list, 'pune')[0].tz, 'Asia/Kolkata');
  assert.equal(searchCities(list, 'london united')[0].country, 'United Kingdom');
  assert.deepEqual(parseCoordinates('18.5, 73.9'), { lat: 18.5, lon: 73.9 });
  assert.equal(parseCoordinates('200, 10'), null);
  assert.equal(nearestCity(list, 18.5, 73.8).name, 'Pune');
});

