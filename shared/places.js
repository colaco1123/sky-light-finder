// Offline place search and time zone handling. Nothing typed here is sent anywhere.
import { h, $ } from './ui.js';

let cities;
export async function loadCities() {
  cities ??= fetch(new URL('./cities.json', import.meta.url)).then((r) => {
    if (!r.ok) throw new Error('city list missing');
    return r.json();
  }).then((rows) => rows.map(([name, region, country, lat, lon, tz]) => ({ name, region, country, lat, lon, tz })));
  return cities;
}

const plain = (t) => t.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();
export function searchCities(list, query, max = 8) {
  const words = plain(query).split(/[\s,]+/).filter(Boolean);
  if (!words.length) return [];
  const hits = [];
  for (const c of list) {
    const name = plain(c.name), all = `${name} ${plain(c.region)} ${plain(c.country)}`;
    if (words.every((w) => all.includes(w))) hits.push([name.startsWith(words[0]) ? 0 : 1, c]);
  }
  return hits.sort((a, b) => a[0] - b[0]).slice(0, max).map((x) => x[1]); // list is already sorted by population
}

export function parseCoordinates(text) {
  const m = text.trim().match(/^(-?\d+(?:\.\d+)?)\s*[, ]\s*(-?\d+(?:\.\d+)?)$/);
  if (!m) return null;
  const lat = +m[1], lon = +m[2];
  return Math.abs(lat) <= 90 && Math.abs(lon) <= 180 ? { lat, lon } : null;
}

export function nearestCity(list, lat, lon) {
  let best = null, bestD = Infinity;
  for (const c of list) {
    const dLon = ((c.lon - lon + 540) % 360) - 180;
    const d = (c.lat - lat) ** 2 + (dLon * Math.cos((lat * Math.PI) / 180)) ** 2;
    if (d < bestD) { bestD = d; best = c; }
  }
  return best;
}

function wallClock(ms, tz) {
  const p = Object.fromEntries(new Intl.DateTimeFormat('en-US', {
    timeZone: tz, hourCycle: 'h23', year: 'numeric', month: 'numeric', day: 'numeric',
    hour: 'numeric', minute: 'numeric', second: 'numeric',
  }).formatToParts(ms).map((x) => [x.type, x.value]));
  return Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute, p.second);
}
/** '2026-12-27T19:30' as read on a clock in tz, to a real Date. */
export function zonedToDate(local, tz) {
  const want = Date.parse(local + 'Z');
  let t = want;
  for (let i = 0; i < 3; i++) t += want - wallClock(t, tz);
  return new Date(t);
}
export const dateToZoned = (date, tz) => new Date(wallClock(Math.floor(date / 1000) * 1000, tz)).toISOString().slice(0, 16);
export const clock = (date, tz) => new Intl.DateTimeFormat(undefined, { timeZone: tz, hour: 'numeric', minute: '2-digit' }).format(date);

const label = (c) => [c.name, c.region, c.country].filter(Boolean).join(', ');

/** Fills `root` with a city search box and a "use my location" button. */
export function placePicker(root, onPick) {
  const id = 'place-' + Math.random().toString(36).slice(2, 7);
  const input = h('input', { id, type: 'text', autocomplete: 'off', role: 'combobox', 'aria-expanded': 'false', 'aria-controls': id + '-l', placeholder: 'City, or latitude, longitude' });
  const list = h('ul', { id: id + '-l', class: 'options', role: 'listbox', hidden: true });
  const status = h('p', { class: 'small', 'aria-live': 'polite', style: 'margin:.35rem 0 0' });
  let options = [], at = -1, place = null;

  const set = (p) => {
    place = p; input.value = p.label; close();
    status.textContent = `Times are shown for ${p.tz.replaceAll('_', ' ')}.`;
    onPick(p);
  };
  const close = () => { list.hidden = true; input.setAttribute('aria-expanded', 'false'); input.removeAttribute('aria-activedescendant'); at = -1; };
  const mark = () => {
    [...list.children].forEach((li, i) => li.setAttribute('aria-selected', String(i === at)));
    if (at >= 0) { input.setAttribute('aria-activedescendant', list.children[at].id); list.children[at].scrollIntoView({ block: 'nearest' }); }
  };
  input.addEventListener('input', async () => {
    const all = await loadCities();
    place = null; onPick(null); status.textContent = '';
    const xy = parseCoordinates(input.value);
    options = xy
      ? [{ ...xy, tz: nearestCity(all, xy.lat, xy.lon).tz, label: `${xy.lat}, ${xy.lon}` }]
      : searchCities(all, input.value).map((c) => ({ lat: c.lat, lon: c.lon, tz: c.tz, label: label(c) }));
    list.replaceChildren(...options.map((o, i) => h('li', { role: 'option', id: `${id}-${i}`, 'aria-selected': 'false', onpointerdown: (e) => { e.preventDefault(); set(o); } }, o.label)));
    if (!options.length && input.value.trim().length > 2) status.textContent = 'No match. Try a larger city nearby, or type latitude, longitude.';
    at = -1; list.hidden = !options.length; input.setAttribute('aria-expanded', String(!!options.length));
  });
  input.addEventListener('keydown', (e) => {
    if (list.hidden) return;
    if (e.key === 'ArrowDown') { at = (at + 1) % options.length; mark(); e.preventDefault(); }
    else if (e.key === 'ArrowUp') { at = (at + options.length - 1) % options.length; mark(); e.preventDefault(); }
    else if (e.key === 'Enter') { set(options[Math.max(0, at)]); e.preventDefault(); }
    else if (e.key === 'Escape') close();
  });
  input.addEventListener('blur', close);

  const locate = h('button', { type: 'button', class: 'link', onclick: () => {
    if (!navigator.geolocation) { status.textContent = 'This browser cannot share a location. Type a city instead.'; return; }
    status.textContent = 'Finding you...';
    navigator.geolocation.getCurrentPosition(
      ({ coords }) => set({ lat: +coords.latitude.toFixed(2), lon: +coords.longitude.toFixed(2), tz: Intl.DateTimeFormat().resolvedOptions().timeZone, label: 'My location' }),
      () => { status.textContent = 'Location was not shared. Type a city instead.'; },
      { timeout: 10000, maximumAge: 600000 });
  } }, 'Use my location');
  root.append(h('label', { for: id }, root.dataset.label || 'Where were you?'), h('div', { class: 'picker' }, input, list), locate, status);
  return { get: () => place, set };
}
