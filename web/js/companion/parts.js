// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the companion's pages are made of. The state changes all the time while a finger is on the screen: what is
// there stays the same element and only gets its new words, so that no press goes to a button that was just replaced.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';

/** Words, only where they changed. */
export function say(node, text) {
  if (node.textContent !== text) node.textContent = text;
}

/**
 * The rows of a list, made once each and kept: `make(item)` gives {root, …}, `update(row, item)` its words.
 */
export function rows(parent, items, keyOf, make, update) {
  const have = parent.rowsOfIt || (parent.rowsOfIt = new Map());
  const keys = new Set(items.map(keyOf));
  for (const [key, row] of have) {
    if (keys.has(key)) continue;
    row.root.remove();
    have.delete(key);
  }
  let before = parent.firstElementChild;
  for (const item of items) {
    const key = keyOf(item);
    let row = have.get(key);
    if (!row) {
      row = make(item);
      have.set(key, row);
    }
    update(row, item);
    if (row.root === before) before = before.nextElementSibling;
    else parent.insertBefore(row.root, before);
  }
}

/** A group with a title and, beside it, a few soft words. */
export function group(title, sub = '', cls = '') {
  const root = el('section', `c-group ${cls}`.trim());
  const head = el('div', 'c-head');
  const h = el('h2', '', title);
  const soft = el('span', 'c-soft', sub);
  head.append(h, soft);
  root.append(head);
  return { root, head, title: h, sub: soft };
}

/** A list in groups, in the order they come: [{id, name, items}]. */
export function groups(items, idOf, nameOf) {
  const all = new Map();
  for (const item of items) {
    const id = idOf(item) || '';
    if (!all.has(id)) all.set(id, { id, name: nameOf(item) || '', items: [] });
    all.get(id).items.push(item);
  }
  return [...all.values()];
}

/** A big button: an icon and words. */
export function big(name, text, onClick, cls = '') {
  const b = button(`c-big ${cls}`.trim(), '', onClick);
  const words = el('span', '', text);
  b.append(icon(name, 20), words);
  b.words = words;
  return b;
}

/** Another icon for a button of big(). */
export function reicon(b, name) {
  if (b.iconName === name) return;
  b.iconName = name;
  b.firstElementChild.replaceWith(icon(name, 20));
}

/**
 * A press that cannot be taken back asks first, on the button itself: a second press within four seconds does it.
 */
export function sure(b, words, question, onSure) {
  let timer = 0;
  const calm = () => {
    clearTimeout(timer);
    timer = 0;
    b.classList.remove('asking');
    say(words, b.calmWords);
  };
  b.calmWords = words.textContent;
  b.addEventListener('click', () => {
    if (timer) {
      calm();
      onSure();
      return;
    }
    b.classList.add('asking');
    say(words, typeof question === 'function' ? question() : question);
    timer = setTimeout(calm, 4000);
  });
  b.addEventListener('blur', () => { if (timer) calm(); });
  return b;
}

/** A switch with its words: `set(on)`. */
export function toggle(title, sub, onChange) {
  const root = button('c-switch', '', () => onChange(root.getAttribute('aria-checked') !== 'true'));
  root.setAttribute('role', 'switch');
  root.setAttribute('aria-checked', 'false');
  const words = el('span', 'c-words');
  const t = el('b', '', title);
  const s = el('small', '', sub);
  words.append(t, s);
  root.append(words, el('i', 'c-knob'));
  return {
    root,
    title: t,
    sub: s,
    set(on) { root.setAttribute('aria-checked', on ? 'true' : 'false'); },
  };
}

/** One of a few, side by side: `options` [value, words]. */
export function choices(label, options, onPick) {
  const root = el('div', 'c-choices');
  root.setAttribute('role', 'radiogroup');
  root.setAttribute('aria-label', label);
  const all = new Map();
  for (const [value, words, sub] of options) {
    const b = button('c-choice', '', () => onPick(value));
    b.setAttribute('role', 'radio');
    b.append(el('b', '', words));
    if (sub) b.append(el('small', '', sub));
    all.set(value, b);
    root.append(b);
  }
  return {
    root,
    set(value) { for (const [v, b] of all) b.setAttribute('aria-checked', v === value ? 'true' : 'false'); },
    show(value, yes) { all.get(value).hidden = !yes; },
  };
}

/** How loud, 0 to 100: tells while it is dragged, at most ten times a second. */
export function loudness(name, onMove) {
  const root = el('label', 'c-loud');
  const words = el('b', '', name);
  const value = el('span', 'c-soft', '');
  const bar = el('input', 'c-bar');
  bar.type = 'range';
  bar.min = '0';
  bar.max = '100';
  let held = false;
  let timer = 0;
  const paint = () => {
    bar.style.setProperty('--part', `${bar.value}%`);
    say(value, `${bar.value} %`);
  };
  const tell = () => {
    timer = 0;
    onMove(Number(bar.value));
  };
  bar.addEventListener('input', () => {
    paint();
    if (!timer) timer = setTimeout(tell, 100);
  });
  bar.addEventListener('pointerdown', () => { held = true; });
  for (const over of ['pointerup', 'pointercancel', 'blur']) bar.addEventListener(over, () => { held = false; });
  root.append(words, value, bar);
  return {
    root,
    words,
    set(v) {
      if (held || timer) return; // not away from under the finger
      bar.value = String(Math.round(v));
      paint();
    },
  };
}

/** A round picture of somebody: their initial, in a colour of their name. */
export function face(name, size = 40) {
  const f = el('span', 'c-face', (String(name || '?').trim()[0] || '?').toUpperCase());
  let n = 0;
  for (const ch of String(name || '')) n = (n * 31 + ch.codePointAt(0)) % 6;
  f.dataset.tint = String(n);
  f.style.setProperty('--size', `${size}px`);
  f.setAttribute('aria-hidden', 'true');
  return f;
}

/** "6:12", or "1:02:09" from an hour on. */
export function clock(ms) {
  const s = Math.max(0, Math.ceil(ms / 1000));
  const two = (n) => String(n).padStart(2, '0');
  const h = Math.floor(s / 3600);
  return h ? `${h}:${two(Math.floor(s / 60) % 60)}:${two(s % 60)}` : `${Math.floor(s / 60)}:${two(s % 60)}`;
}

/** "1 h 12 min", "8 min", "just now". */
export function long(seconds) {
  const m = Math.floor(seconds / 60);
  if (m < 1) return 'just now';
  return m < 60 ? `${m} min` : `${Math.floor(m / 60)} h ${m % 60} min`;
}

/** An empty page's words. */
export function nothing(name, text) {
  const root = el('div', 'c-nothing');
  root.append(icon(name, 34), el('p', '', text));
  return root;
}
