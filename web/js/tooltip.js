// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's tooltips in the app's look (gui/src/qml/ControlTogetherStyle/ToolTip.qml): what a
// button or another element says in its title, shown after a moment above it (below where the
// window has no room above) as a small dark violet card instead of the browser's own grey one.
// The title moves into data-tip as soon as the pointer comes, so the browser shows none of its own;
// an aria-label keeps the name for screen readers where the element has no words of its own. A
// title the page sets again later is taken the next time. Keyboard focus shows it too; touch
// screens show none, as they show no titles.

const DELAY_MS = 500;
const GAP = 8;
const MARGIN = 10;

let card = null;
let pending = null; // the element the pointer or the keyboard is on
let shownFor = null; // the element the card explains
let timer = 0;

/** The words for `el`: its title, taken into data-tip, or what was taken before. */
export function tipText(el) {
  const title = el.getAttribute('title');
  if (title) {
    if (!el.hasAttribute('aria-label') && !el.textContent.trim()) el.setAttribute('aria-label', title);
    el.setAttribute('data-tip', title);
    el.removeAttribute('title');
  }
  return el.getAttribute('data-tip') || '';
}

/**
 * Where the card goes for an element at `r` (getBoundingClientRect), the card being `w` by `h` in a
 * `vw` by `vh` window: above, centred, inside the window; below where above has no room.
 */
export function tipPlace(r, w, h, vw, vh) {
  const x = Math.max(MARGIN, Math.min(vw - MARGIN - w, r.left + r.width / 2 - w / 2));
  let y = r.top - GAP - h;
  let below = false;
  if (y < MARGIN) {
    y = r.bottom + GAP;
    below = true;
    if (y + h > vh - MARGIN) y = Math.max(MARGIN, vh - MARGIN - h);
  }
  return { x: Math.round(x), y: Math.round(y), below };
}

function theCard() {
  if (!card) {
    card = document.createElement('div');
    card.className = 'ct-tip';
    card.setAttribute('role', 'tooltip');
    document.body.appendChild(card);
  }
  return card;
}

function show(el) {
  const text = tipText(el);
  if (!text || !el.isConnected) return;
  const c = theCard();
  c.textContent = text;
  c.classList.remove('shown', 'multi');
  c.style.display = 'block';
  // More than one line reads better from the left
  if (c.offsetHeight > 44) c.classList.add('multi');
  shownFor = el;
  place(el, c);
  // The next frame fades it in from where it was put
  requestAnimationFrame(() => {
    if (shownFor === el) c.classList.add('shown');
  });
  follow(el, c, null);
}

/** Puts the card at its element; returns where the element was. */
function place(el, c) {
  const r = el.getBoundingClientRect();
  const p = tipPlace(r, c.offsetWidth, c.offsetHeight,
    document.documentElement.clientWidth, document.documentElement.clientHeight);
  c.style.left = `${p.x}px`;
  c.style.top = `${p.y}px`;
  c.classList.toggle('below', p.below);
  return r;
}

/** Stays with its element while the page moves under it (a list that grows above, a panel that opens). */
function follow(el, c, last) {
  if (shownFor !== el) return;
  const r = el.getBoundingClientRect();
  if (!el.isConnected || (!r.width && !r.height)) {
    hide();
    return;
  }
  if (last && (r.left !== last.left || r.top !== last.top || r.width !== last.width || r.height !== last.height)) place(el, c);
  requestAnimationFrame(() => follow(el, c, r));
}

function hide() {
  clearTimeout(timer);
  timer = 0;
  shownFor = null;
  if (card) {
    card.classList.remove('shown');
    card.style.display = 'none';
  }
}

function aim(el) {
  if (el === pending) return;
  hide();
  pending = el;
  if (!el) return;
  tipText(el); // now, so the browser's own never shows
  timer = setTimeout(() => {
    if (pending === el) show(el);
  }, DELAY_MS);
}

function tipOf(node) {
  return node instanceof Element ? node.closest('[title], [data-tip]') : null;
}

/** Once, when the page starts. */
export function installTooltips() {
  document.addEventListener('pointerover', (e) => {
    if (e.pointerType === 'touch') return;
    aim(tipOf(e.target));
  }, true);
  document.addEventListener('pointerout', (e) => {
    if (!e.relatedTarget) aim(null); // out of the window
  }, true);
  document.addEventListener('focusin', (e) => {
    const el = tipOf(e.target);
    if (el && el.matches(':focus-visible')) aim(el);
  }, true);
  document.addEventListener('focusout', () => aim(null), true);
  for (const type of ['pointerdown', 'wheel', 'scroll']) {
    document.addEventListener(type, () => {
      hide();
      pending = null;
    }, { capture: true, passive: true });
  }
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') hide();
  }, true);
  window.addEventListener('blur', () => aim(null));
}
