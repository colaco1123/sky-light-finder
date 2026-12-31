// Times identify() with satellite.js and with the WebAssembly propagator on the
// same catalogue, and checks how far apart their positions are.
//
//   node scripts/bench-identify.mjs [--size 10000] [--runs 7] [--jsmath build/sgp4-jsmath.wasm]
//
// The catalogue is synthetic (tests/catalog.mjs), shaped like the CelesTrak groups
// the page downloads, so the numbers can be reproduced offline. --jsmath also
// times a build made with -DSGP4_JS_MATH, which imports Math.sin etc. from
// JavaScript instead of using the C++ versions.
import { readFile } from 'node:fs/promises';
import { performance } from 'node:perf_hooks';
import { propagate } from '../shared/vendor/satellite.js';
import { loadSgp4, jday, elementsOf } from '../shared/sgp4-native.js';
import { readSatellites, identify, COLUMNS } from '../engine.js';
import { syntheticCatalog } from '../tests/catalog.mjs';

const arg = (name, fallback) => { const i = process.argv.indexOf(`--${name}`); return i > 0 ? process.argv[i + 1] : fallback; };
const size = +arg('size', 10000), runs = +arg('runs', 7), jsmath = arg('jsmath', null);
const fetched = Date.UTC(2026, 11, 27);
const rows = syntheticCatalog({ size, fetched });

const median = (xs) => { const s = [...xs].sort((a, b) => a - b); return s[s.length >> 1]; };
function time(fn, n = runs) {
  fn(); // warm up
  const t = [];
  for (let i = 0; i < n; i++) { const a = performance.now(); fn(); t.push(performance.now() - a); }
  return median(t);
}

const queries = [
  { lat: 18.53, lon: 73.85, time: Date.UTC(2026, 11, 27, 13, 30), az: 270, height: 'middle', motion: 'steady', look: 'one', sure: 'about' },
  { lat: 51.5, lon: -0.12, time: Date.UTC(2026, 11, 27, 17, 0), az: null, height: '', motion: '', look: 'line', sure: 'rough' },
  { lat: -33.9, lon: 151.2, time: Date.UTC(2026, 11, 27, 9, 45), az: 0, height: 'high', motion: 'steady', look: '', sure: 'exact' },
  { lat: 40.7, lon: -74.0, time: Date.UTC(2026, 11, 28, 23, 10), az: 135, height: 'low', motion: '', look: 'one', sure: 'rough' },
];

const builds = [['satellite.js', null], ['WebAssembly', await loadSgp4()]];
if (jsmath) builds.push(['WebAssembly, Math imported', await loadSgp4(await readFile(jsmath))]);

console.log(`node ${process.version}, ${rows.length} objects, median of ${runs} runs after one warm-up\n`);
const lists = builds.map(([, lib]) => readSatellites(rows, fetched, { native: lib }));
const fixed = time(() => queries.forEach((q) => identify([], q)));

const elements = new Float64Array(rows.flatMap((row) => elementsOf(Object.fromEntries(COLUMNS.map((c, i) => [c, row[i]])))));
const step = new Date(queries[0].time), stepJd = jday(step);
const table = [];
builds.forEach(([name, lib], b) => {
  const sats = lists[b];
  const read = time(() => readSatellites(rows, fetched, { native: lib }), 3);
  const perQuery = queries.map((q) => time(() => identify(sats, q)));
  // One time step for the whole catalogue, the first thing identify does.
  const cat = lib && lib.catalog(elements);
  const all = lib ? time(() => cat.propagate(stepJd)) : time(() => { for (const s of sats) propagate(s.rec, step); });
  table.push({ name, read, perQuery, total: perQuery.reduce((a, c) => a + c, 0), all, cat });
});

const ms = (x) => x.toFixed(1).padStart(8);
console.log('                                   ' + queries.map((_, i) => `  query ${i + 1}`).join('') + '     total   one step, all objects');
for (const r of table) console.log(`identify, ${r.name.padEnd(25)}${r.perQuery.map(ms).join('  ')}  ${ms(r.total)}  ${ms(r.all)}`);
console.log(`\nidentify with no satellites (Moon, planets, stars only): ${fixed.toFixed(1)} ms for all ${queries.length} queries`);
for (const r of table.slice(1)) {
  console.log(`${r.name}: identify ${(table[0].total / r.total).toFixed(1)}x faster in total, ` +
    `${((table[0].total - fixed) / (r.total - fixed)).toFixed(1)}x on the satellite part; one propagation step ${(table[0].all / r.all).toFixed(1)}x faster`);
}
for (const r of table) console.log(`readSatellites, ${r.name}: ${r.read.toFixed(1)} ms`);

// Agreement: every object, every 3 hours, three days either side of the fetch time.
const cat = table[1].cat; // indexed like the rows, as sat.ix is
let worst = 0, n = 0;
for (let h = -72; h <= 72; h += 3) {
  const date = new Date(fetched + h * 3600e3), { out, err } = cat.propagate(jday(date));
  for (const s of lists[1]) {
    const pv = propagate(s.rec, date), i = 6 * s.ix;
    if (!pv || err[s.ix]) continue;
    worst = Math.max(worst, Math.hypot(pv.position.x - out[i], pv.position.y - out[i + 1], pv.position.z - out[i + 2]));
    n++;
  }
}
console.log(`\nlargest position difference from satellite.js: ${(worst * 1e6).toFixed(3)} mm over ${n} positions (+-3 days, every 3 h)`);
