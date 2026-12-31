import { $, $$, h, s, hint, chosen, choose, shareLink } from './shared/ui.js';
import { placePicker, zonedToDate, dateToZoned, clock, loadCities, nearestCity } from './shared/places.js';
import { readSatellites, identify, compass, brightnessWords, project, useNative } from './engine.js';

for (const box of $$('[data-options]')) {
  const { name, options, value = '' } = box.dataset;
  box.append(...options.split('|').map((o) => {
    const i = o.indexOf(':'), v = o.slice(0, i);
    return h('label', {}, h('input', { type: 'radio', name, value: v, checked: v === value }), h('span', {}, o.slice(i + 1)));
  }));
}

let place = null;
const status = $('#status'), when = $('#when');
const zone = () => place?.tz || Intl.DateTimeFormat().resolvedOptions().timeZone;
const picker = placePicker($('#place'), (p) => { place = p; });
const setNow = () => { when.value = dateToZoned(new Date(), zone()); };
$('#now').addEventListener('click', setNow);
setNow();

// Orbits: use the saved day closest to the sighting.
const days = fetch('data/index.json').then((r) => { if (!r.ok) throw new Error(); return r.json(); }).then((d) => d.days);
days.then((list) => {
  $('#data-age').textContent = `Orbits last updated ${new Date(list[0].fetched).toLocaleString(undefined, { dateStyle: 'medium', timeStyle: 'short' })}.`;
}).catch(() => { $('#data-age').textContent = 'Satellite orbits are not available right now. Planets and stars still work.'; });

// The WebAssembly propagator loads alongside the orbits; without it satellite.js does the work.
const native = useNative();
const loaded = new Map();
async function orbitsFor(time) {
  const list = await days;
  await native;
  const day = list.reduce((a, b) => (Math.abs(Date.parse(b.fetched) - time) < Math.abs(Date.parse(a.fetched) - time) ? b : a));
  if (!loaded.has(day.file)) {
    const r = await fetch('data/' + day.file);
    if (!r.ok) throw new Error('orbit file missing');
    loaded.set(day.file, await r.json().then((d) => readSatellites(d.sats, d.fetched)));
  }
  return { sats: loaded.get(day.file), gapDays: Math.abs(Date.parse(day.fetched) - time) / 86400000 };
}

$('#form').addEventListener('submit', async (e) => {
  e.preventDefault();
  if (!place) { status.textContent = 'Pick a place from the list first.'; $('#place input').focus(); return; }
  const az = chosen('az');
  const q = {
    lat: place.lat, lon: place.lon, time: +zonedToDate(when.value, zone()), sure: chosen('sure'),
    az: az === '' ? null : +az, height: chosen('height'), motion: chosen('motion'), look: chosen('look'),
  };
  const go = $('#go');
  go.disabled = true; status.textContent = 'Checking every orbit...';
  await new Promise((ok) => setTimeout(ok, 30)); // let the message paint
  try {
    let orbits = null;
    try { orbits = await orbitsFor(q.time); } catch { /* handled in show() */ }
    show(identify(orbits?.sats || [], q), q, orbits);
    status.textContent = '';
    if (innerWidth < 860) $('#out').scrollIntoView({ behavior: 'smooth' });
  } catch (err) {
    console.error(err);
    status.textContent = 'Something went wrong while checking. Reload the page and try again.';
  }
  go.disabled = false;
});

const LEVEL = { strong: 'Strong match', possible: 'Possible', weak: 'Weak' };
const title = (r) => ({ 'ISS (ZARYA)': 'International Space Station', 'CSS (TIANHE)': 'Tiangong space station', HST: 'Hubble Space Telescope' }[r.name] || r.name);

function reason(r, tz) {
  const where = r.best.el > 72 ? 'almost overhead' : `${Math.round(r.best.el)}° up in the ${compass(r.best.az)}`;
  if (r.kind === 'moon') return `It was ${where}.`;
  if (r.kind === 'star' || r.kind === 'planet') return `This ${r.kind} was ${where}, ${brightnessWords(r.mag)}. It stays put, apart from a slow drift over hours.`;
  const a = r.points[0], b = r.points.at(-1);
  const moving = compass(a.az) === compass(b.az) ? '' : `, heading from the ${compass(a.az)} toward the ${compass(b.az)}`;
  const time = clock(r.best.t, tz);
  if (r.kind === 'train') return `${r.count} recently launched Starlinks were ${where} at ${time}${moving}, still flying close together (about ${Math.max(1, Math.round(r.spread))}° from first to last).`;
  return `It was ${where} at ${time}, lit by the Sun${moving}. ${brightnessWords(r.mag).replace(/^./, (c) => c.toUpperCase())}.`;
}

function show(res, q, orbits) {
  const tz = zone(), hits = res.matches, top = hits[0];
  $('#empty').hidden = true; $('#result').hidden = false;
  $('#verdict').textContent = !top ? 'Nothing in orbit fits that'
    : top.level === 'strong' ? `Most likely ${title(top).replace(/^The /, 'the ').replace(/^Starlink train/, 'a Starlink train').replace(/^International/, 'the International').replace(/^(Tiangong|Hubble)/, 'the $1')}`
    : hits.length === 1 ? 'One possible match' : `${hits.length} possible matches`;

  const lines = [];
  if (!orbits) lines.push('Satellite orbits could not be loaded, so only the Moon, planets and bright stars were checked.');
  else if (orbits.gapDays > 4) lines.push(`The closest orbits on file are ${Math.round(orbits.gapDays)} days away from your sighting, so satellite times may be off.`);
  if (res.sunAlt > -4) lines.push('The sky was still bright, which hides almost every satellite.');
  if (!top) lines.push('No satellite, planet or bright star was in that spot and bright enough to notice. A plane, meteor, drone or balloon is more likely.');
  else if (q.az == null && !q.height) lines.push('Add a direction or a height to narrow this down.');
  if (res.faint) lines.push(`${res.faint} working Starlinks were also up, but at their final height they are normally too dim to notice.`);
  $('#summary').textContent = lines.join(' ');

  let picked = top;
  const buttons = hits.map((r) => h('button', { type: 'button', class: 'hit', 'aria-pressed': String(r === top), onclick: () => {
    picked = r; buttons.forEach((b, i) => b.setAttribute('aria-pressed', String(hits[i] === r))); drawSky(hits, picked, q, tz);
  } }, h('span', { class: 'level' + (r.level === 'strong' ? ' good' : '') }, LEVEL[r.level]), h('b', {}, title(r)), h('span', {}, reason(r, tz))));
  $('#hits').replaceChildren(...buttons);
  drawSky(hits, picked, q, tz);
  $('#others').replaceChildren(...others(q, !!top && top.level === 'strong'));
  history.replaceState(null, '', '#' + encode(q));
}

function others(q, solid) {
  const notes = [];
  if (q.look === 'blink') notes.push('Regular blinking, especially red or green, is nearly always a plane or a drone. Satellites do not have lights.');
  if (q.motion === 'streak') notes.push('Something that crossed the sky in a second or two was most likely a meteor. A slow, crumbling streak lasting many seconds can be space junk burning up.');
  if (q.look === 'line' && !solid) notes.push('A moving line of lights is usually Starlinks in the first few days after launch. New ones can take a day or two to appear in the orbit list, so try this again tomorrow.');
  if (!solid && q.motion === 'still') notes.push('A light that hung still can also be a plane flying straight at you, a drone, or a balloon.');
  if (!notes.length && solid) return [];
  if (!notes.length) notes.push('Planes, drones, balloons, lanterns and meteors are not in any orbit list, so rule those out too.');
  return [h('div', { class: 'note' }, ...notes.map((n) => h('p', {}, n)),
    h('p', {}, h('a', { href: 'https://fireball.amsmeteors.org/members/imo/report_intro' }, 'Report a bright meteor'), ' or ', h('a', { href: 'https://globe.adsbexchange.com/' }, 'check planes near you'), '.'))];
}

function drawSky(hits, picked, q, tz) {
  const R = 165, at = (p) => project(p, R).map((v) => +v.toFixed(1));
  const svg = s('svg', { viewBox: '-205 -195 410 390', role: 'group', 'aria-label': 'Map of the sky with the matching objects' });
  if (q.az != null) {
    const edge = (d) => at({ az: q.az + d, el: 0 }).join(' ');
    svg.append(s('path', { class: 'wedge', d: `M0 0L${edge(-22.5)}A${R} ${R} 0 0 0 ${edge(22.5)}Z` }));
  }
  for (const el of [0, 30, 60]) svg.append(s('circle', { class: 'grid-line', r: (R * (90 - el)) / 90 }));
  for (const [t, az] of [['N', 0], ['E', 90], ['S', 180], ['W', 270]]) {
    const [x, y] = project({ az, el: -9 }, R);
    svg.append(s('text', { class: 'compass', x, y: y + 5, 'text-anchor': 'middle' }, t));
  }
  for (const r of [...hits].sort((a, b) => (a === picked) - (b === picked))) {
    const g = s('g', { class: r === picked ? 'picked' : '' });
    if (r.points.length > 1) g.append(s('polyline', { class: 'track', points: r.points.map((p) => at(p).join(',')).join(' ') }));
    if (r.points.length > 1) g.append(arrow(at(r.points.at(-2)), at(r.points.at(-1)), r === picked));
    for (const p of r.dots || []) { const [x, y] = at(p); g.append(s('circle', { class: 'dot', cx: x, cy: y, r: 3 })); }
    const [x, y] = at(r.best), left = x > 40;
    const moves = r.kind === 'satellite' || r.kind === 'train';
    g.append(hint(s('circle', { class: 'dot', cx: x, cy: y, r: 6 }), `${title(r)}${moves ? ' at ' + clock(r.best.t, tz) : ''}, ${Math.round(r.best.el)}° up in the ${compass(r.best.az)}`));
    if (r === picked) g.append(s('text', { class: 'name', x: x + (left ? -11 : 11), y: y - 8, 'text-anchor': left ? 'end' : 'start' }, title(r)));
    svg.append(g);
  }
  $('#chart').replaceChildren(svg);
}
function arrow([x1, y1], [x2, y2], on) {
  const a = (Math.atan2(y2 - y1, x2 - x1) * 180) / Math.PI;
  return s('path', { d: 'M4 0L-6 -6L-6 6Z', transform: `translate(${x2} ${y2}) rotate(${a})`, fill: on ? 'var(--s1)' : 'var(--muted)' });
}

// A result can be reopened from its address. The part after # never reaches a server.
const encode = (q) => new URLSearchParams({
  lat: q.lat.toFixed(1), lon: q.lon.toFixed(1), t: new Date(q.time).toISOString().slice(0, 16), sure: q.sure,
  az: q.az ?? '', height: q.height, motion: q.motion, look: q.look,
}).toString();
$('#share').addEventListener('click', () => shareLink(location.href, 'What was that light in the sky?', $('#share-status')));

if (location.hash.length > 1) {
  const p = new URLSearchParams(location.hash.slice(1)), lat = parseFloat(p.get('lat')), lon = parseFloat(p.get('lon'));
  const t = Date.parse(p.get('t') + 'Z');
  if (Math.abs(lat) <= 90 && Math.abs(lon) <= 180 && !Number.isNaN(t)) {
    const near = nearestCity(await loadCities(), lat, lon);
    picker.set({ lat, lon, tz: near.tz, label: `Near ${near.name}, ${near.country}` });
    when.value = dateToZoned(new Date(t), near.tz);
    for (const k of ['sure', 'az', 'height', 'motion', 'look']) choose(k, p.get(k) ?? '');
    $('#form').requestSubmit();
  }
}
