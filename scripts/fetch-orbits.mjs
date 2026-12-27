// Downloads today's orbits from CelesTrak and keeps the last ten days, so an
// older sighting is checked against orbits from its own day.
// Usage: node scripts/fetch-orbits.mjs <output folder> [address of the live data folder]
import { mkdir, writeFile } from 'node:fs/promises';
import { COLUMNS } from '../engine.js';

const [out, live] = process.argv.slice(2);
const KEEP = 10;
await mkdir(out, { recursive: true });

export function parseCsv(text) {
  const [head, ...lines] = text.trim().split(/\r?\n/).map((l) => l.split(','));
  if (!head.includes('NORAD_CAT_ID')) throw new Error('unexpected answer: ' + text.slice(0, 120));
  return lines.map((l) => Object.fromEntries(head.map((k, i) => [k, l[i]])));
}
async function get(url, tries = 3) {
  for (let i = 1; ; i++) {
    try {
      const r = await fetch(url, { signal: AbortSignal.timeout(60000) });
      if (!r.ok) throw Object.assign(new Error(`${r.status} for ${url}`), { status: r.status });
      return r;
    } catch (e) {
      if (i >= tries || (e.status >= 400 && e.status < 500)) throw e; // never hammer a server that said no
      await new Promise((ok) => setTimeout(ok, 15000 * i));
    }
  }
}

// Days already published on the live site.
let days = [];
if (live) {
  try {
    const index = await (await get(`${live}/index.json`, 1)).json();
    for (const d of index.days.slice(0, KEEP)) {
      if (!/^\d{4}-\d{2}-\d{2}\.json$/.test(d.file)) continue;
      try { await writeFile(`${out}/${d.file}`, await (await get(`${live}/${d.file}`, 2)).text()); days.push(d); }
      catch (e) { console.warn('skipped', d.file, e.message); }
    }
  } catch (e) { console.warn('no earlier days found:', e.message); }
}

const age = days[0] ? Date.now() - Date.parse(days[0].fetched) : Infinity;
if (age > 6 * 3600e3) {
  try {
    const sats = new Map();
    for (const group of ['starlink', 'last-30-days', 'stations', 'visual']) {
      const rows = parseCsv(await (await get(`https://celestrak.org/NORAD/elements/gp.php?GROUP=${group}&FORMAT=csv`)).text());
      console.log(group, rows.length);
      for (const r of rows) {
        const row = COLUMNS.map((c) => (/NAME|OBJECT_ID|EPOCH$/.test(c) && c !== 'REV_AT_EPOCH' ? r[c] : +r[c]));
        const visual = group === 'visual' || sats.get(r.NORAD_CAT_ID)?.[14] === 1;
        sats.set(r.NORAD_CAT_ID, [...row, visual ? 1 : 0]);
      }
    }
    const now = new Date().toISOString(), file = now.slice(0, 10) + '.json';
    await writeFile(`${out}/${file}`, JSON.stringify({ fetched: now, source: 'CelesTrak', sats: [...sats.values()] }));
    days = [{ file, fetched: now }, ...days.filter((d) => d.file !== file)];
  } catch (e) {
    if (!days.length) throw e;
    console.warn('::warning::Orbit download failed, keeping earlier days.', e.message);
  }
} else console.log('Latest orbits are recent enough, not downloading again.');
await writeFile(`${out}/index.json`, JSON.stringify({ days: days.slice(0, KEEP) }));
console.log('days available:', days.length);
