// Small DOM helpers shared by all four tools.
export const $ = (s, root = document) => root.querySelector(s);
export const $$ = (s, root = document) => [...root.querySelectorAll(s)];

const SVG = 'http://www.w3.org/2000/svg';
function build(node, attrs, kids) {
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v == null || v === false) continue;
    if (k.startsWith('on')) node.addEventListener(k.slice(2), v);
    else node.setAttribute(k, v === true ? '' : v);
  }
  node.append(...kids.flat().filter((x) => x != null && x !== false));
  return node;
}
// Text is always added as text nodes, so names from data can never become markup.
export const h = (tag, attrs, ...kids) => build(document.createElement(tag), attrs, kids);
export const s = (tag, attrs, ...kids) => build(document.createElementNS(SVG, tag), attrs, kids);

export const chosen = (name) => $(`input[name="${name}"]:checked`)?.value ?? '';
export const choose = (name, value) => {
  const n = $$(`input[name="${name}"]`).find((x) => x.value === value);
  if (n) n.checked = true;
};

export function store(key, value) {
  try {
    if (value === undefined) return JSON.parse(localStorage.getItem(key));
    localStorage.setItem(key, JSON.stringify(value));
    return true;
  } catch { return value === undefined ? null : false; }
}

let tip;
/** Tooltip for a chart mark, on hover, touch and keyboard focus. */
export function hint(node, text) {
  node.setAttribute('tabindex', '0');
  node.setAttribute('role', 'img');
  node.setAttribute('aria-label', text);
  const show = (x, y) => {
    tip ??= document.body.appendChild(h('div', { class: 'tip', 'aria-hidden': 'true' }));
    tip.hidden = false; tip.textContent = text;
    const b = tip.getBoundingClientRect();
    tip.style.left = Math.max(6, Math.min(innerWidth - b.width - 6, x - b.width / 2)) + 'px';
    tip.style.top = Math.max(6, y - b.height - 12) + 'px';
  };
  const hide = () => { if (tip) tip.hidden = true; };
  node.addEventListener('pointermove', (e) => show(e.clientX, e.clientY));
  node.addEventListener('pointerleave', hide);
  node.addEventListener('focus', () => { const b = node.getBoundingClientRect(); show(b.left + b.width / 2, b.top); });
  node.addEventListener('blur', hide);
  return node;
}

export async function shareLink(url, title, status) {
  try {
    if (navigator.share) { await navigator.share({ title, url }); return; }
    await navigator.clipboard.writeText(url);
    status.textContent = 'Link copied.';
  } catch (e) {
    if (e?.name !== 'AbortError') status.replaceChildren('Copy this link: ', h('a', { href: url }, url));
  }
}
