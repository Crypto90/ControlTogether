// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The controller outside the game: before joining, in the windows of the page, on the
// question when leaving and on the card when a session has ended, the controller moves
// through the page as it moves through the app's pages. The app turns a controller into
// keys for that (gui/src/qmlcontroller.cpp): the D-pad or the left stick are the arrow keys
// (a held direction repeats), Cross is Return, Circle is Escape, Options is the Menu key,
// which joins on the app's Join page. Here the same steps move the focus to the closest
// control in that direction, press it, or go back.
//
// The stream menu has its own way through it (menu.js padInput), the game the rest.

import { BTN } from './proto.js';

/** The stick counts from this far out, as the app's controller in its menus. */
export const STICK_FAR = 30000;
/** A held direction repeats after this long, then every REPEAT_MS, at most REPEAT_MAX times. */
export const REPEAT_FIRST_MS = 250;
export const REPEAT_MS = 80;
export const REPEAT_MAX = 50;

/**
 * What the controller says to the page, one reading after another, as the app's controller
 * gives keys: a direction once when it is pressed and again while it is held, the buttons once
 * when they go down. What is held when it starts does nothing.
 */
export class PadKeys {
  constructor() {
    this.prev = 0;
    this.dir = '';
    this.next = 0;
    this.repeats = 0;
    this.started = false;
  }

  /** Everything held from now on counts as held already (a window opened by a press, say). */
  settle() {
    this.started = false;
  }

  /**
   * @param {number} buttons the controller's buttons (P.BTN bits)
   * @param {number} lx @param {number} ly the left stick, -32768..32767
   * @param {number} now milliseconds
   * @returns {{move: ''|'up'|'down'|'left'|'right', press: boolean, back: boolean, menu: boolean}}
   */
  step(buttons, lx, ly, now) {
    let dir = '';
    if ((buttons & BTN.DpadUp) || ly < -STICK_FAR) dir = 'up';
    else if ((buttons & BTN.DpadDown) || ly > STICK_FAR) dir = 'down';
    else if ((buttons & BTN.DpadLeft) || lx < -STICK_FAR) dir = 'left';
    else if ((buttons & BTN.DpadRight) || lx > STICK_FAR) dir = 'right';
    const out = { move: '', press: false, back: false, menu: false };
    if (!this.started) {
      this.started = true;
      this.prev = buttons;
      this.dir = dir;
      this.next = now + REPEAT_FIRST_MS;
      this.repeats = 0;
      return out;
    }
    const pressed = buttons & ~this.prev;
    this.prev = buttons;
    if (!dir) this.dir = '';
    else if (dir !== this.dir) {
      this.dir = dir;
      this.next = now + REPEAT_FIRST_MS;
      this.repeats = 0;
      out.move = dir;
    } else if (now >= this.next && this.repeats < REPEAT_MAX) {
      this.next = now + REPEAT_MS;
      this.repeats++;
      out.move = dir;
    }
    out.press = (pressed & BTN.Cross) !== 0;
    out.back = (pressed & BTN.Circle) !== 0;
    out.menu = (pressed & BTN.Options) !== 0;
    return out;
  }
}

/** How close two rows (or columns) must be to count as one, in pixels. */
const SAME_LINE = 16;

/**
 * Of `items` ({rect} with left, top, width, height), the one the focus goes to from `from`
 * (a rect) in the direction `dir`, as the app's pages go row by row: up and down to the next
 * row that way, and in it to what is closest to the side; left and right to what is beside it on
 * the same row first, otherwise the closest that way. -1 when nothing lies that way.
 */
export function nearestIndex(from, items, dir) {
  const fx = from.left + from.width / 2;
  const fy = from.top + from.height / 2;
  const fromBottom = from.top + from.height;
  const found = [];
  items.forEach((item, i) => {
    const r = item.rect;
    if (!r || (!r.width && !r.height)) return;
    const cx = r.left + r.width / 2;
    const cy = r.top + r.height / 2;
    if (dir === 'up' || dir === 'down') {
      // Beside each other on one line is not above or below
      if (dir === 'down' ? r.top < fy || cy <= fy : r.top + r.height > fy || cy >= fy) return;
      const edge = Math.max(0, dir === 'down' ? r.top - fromBottom : from.top - (r.top + r.height));
      found.push({ i, edge, side: Math.abs(cx - fx) });
    } else {
      if (dir === 'right' ? r.left < fx || cx <= fx : r.left + r.width > fx || cx >= fx) return;
      const along = Math.abs(cx - fx);
      const gap = Math.max(0, r.top - fromBottom, from.top - (r.top + r.height));
      found.push({ i, along, gap });
    }
  });
  if (!found.length) return -1;
  if (dir === 'up' || dir === 'down') {
    const nearest = Math.min(...found.map((f) => f.edge));
    const row = found.filter((f) => f.edge <= nearest + SAME_LINE);
    return row.reduce((a, b) => (b.side < a.side ? b : a)).i;
  }
  const beside = found.filter((f) => f.gap === 0);
  if (beside.length) return beside.reduce((a, b) => (b.along < a.along ? b : a)).i;
  return found.reduce((a, b) => (b.along + 2 * b.gap < a.along + 2 * a.gap ? b : a)).i;
}

const FOCUSABLE = 'button, a[href], input, select, textarea, [tabindex]:not([tabindex="-1"])';

/** What the controller can reach in `scope`: seen, not switched off, not out of reach. */
export function reachable(scope) {
  if (!scope) return [];
  return Array.from(scope.querySelectorAll(FOCUSABLE)).filter((n) => {
    if (n.disabled || n.tabIndex < 0 || n.closest('[inert], [hidden]')) return false;
    if (n.type === 'hidden' || (n.type === 'file')) return false;
    const r = n.getBoundingClientRect();
    if (!r.width && !r.height) return false;
    const style = getComputedStyle(n);
    return style.visibility !== 'hidden' && style.display !== 'none';
  });
}

/** The focus goes to `n`, with the ring, and the page scrolls to it where needed. */
export function focusWithRing(n) {
  if (!n) return;
  document.documentElement.classList.add('pad-nav');
  n.focus({ preventScroll: true });
  try {
    n.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  } catch (e) {
    n.scrollIntoView(false);
  }
}

/**
 * Whether `n` stands in a row of controls side by side (data-pad-across: the public rooms'
 * search, language, console, order and Filters), where left and right go from one to the next
 * as in a toolbar, and a list there takes its next entry with Cross. Not in a window of the page.
 */
export function across(n) {
  return !!(n && n.closest && n.closest('[data-pad-across]') && !n.closest('dialog'));
}

/**
 * One step of the controller in `scope`. `start` is where the focus goes when nothing in the
 * scope has it. Returns whether the step was taken.
 */
export function moveIn(scope, dir, start) {
  const all = reachable(scope);
  if (!all.length) return false;
  const now = document.activeElement;
  if (!now || now === document.body || !scope.contains(now) || !all.includes(now)) {
    focusWithRing(start && all.includes(start) ? start : all[0]);
    return true;
  }
  // A value on a line and a list to choose from: left and right change them, as the arrow keys do
  // (in a row of controls side by side they go on to the next one)
  if ((dir === 'left' || dir === 'right') && !across(now) && changeValue(now, dir === 'right' ? 1 : -1)) return true;
  const others = all.filter((n) => n !== now);
  const at = nearestIndex(now.getBoundingClientRect(), others.map((n) => ({ rect: n.getBoundingClientRect() })), dir);
  if (at >= 0) focusWithRing(others[at]);
  else document.documentElement.classList.add('pad-nav');
  return true;
}

/**
 * A slider one step on, or the next entry of a list; false for anything else.
 * @param {boolean} [wrap] after the last entry of a list comes the first again
 */
export function changeValue(n, by, wrap = false) {
  if (n.tagName === 'INPUT' && n.type === 'range') {
    const step = Number(n.step) || 1;
    const min = Number(n.min);
    const max = Number(n.max);
    const v = Math.max(min, Math.min(max, Number(n.value) + by * step));
    if (v === Number(n.value)) return true;
    n.value = String(v);
    n.dispatchEvent(new Event('input', { bubbles: true }));
    n.dispatchEvent(new Event('change', { bubbles: true }));
    return true;
  }
  if (n.tagName === 'SELECT') {
    const options = Array.from(n.options).filter((o) => !o.disabled);
    const i = options.findIndex((o) => o.selected);
    const next = options[wrap ? (i + by + options.length) % options.length : Math.max(0, Math.min(options.length - 1, i + by))];
    if (!next || next.selected) return true;
    n.value = next.value;
    n.dispatchEvent(new Event('input', { bubbles: true }));
    n.dispatchEvent(new Event('change', { bubbles: true }));
    return true;
  }
  return false;
}

/** Cross: presses what has the focus, as Return does in the app. */
export function pressFocused(scope) {
  const n = document.activeElement;
  if (!n || n === document.body || (scope && !scope.contains(n))) return false;
  document.documentElement.classList.add('pad-nav');
  if (n.tagName === 'INPUT' && (n.type === 'checkbox' || n.type === 'radio')) {
    n.click();
    return true;
  }
  // A list in a row of controls: its next entry, round and round
  if (n.tagName === 'SELECT' && across(n)) {
    changeValue(n, 1, true);
    return true;
  }
  if (n.tagName === 'INPUT' && n.type === 'text' && n.form) {
    // Return in a field sends its form, as the app's fields do
    n.form.requestSubmit();
    return true;
  }
  if (n.tagName === 'BUTTON' || n.tagName === 'A' || n.getAttribute('role') === 'button') {
    n.click();
    return true;
  }
  return false;
}

/**
 * Circle: what Escape does where the focus is. Returns whether something took it (a list
 * that closed, a question that went away).
 */
export function escapeFocused() {
  const target = document.activeElement && document.activeElement !== document.body ? document.activeElement : document;
  const e = new KeyboardEvent('keydown', { key: 'Escape', code: 'Escape', bubbles: true, cancelable: true });
  target.dispatchEvent(e);
  return e.defaultPrevented;
}

/** The window of the page in front of everything else, or null. */
export function topDialog() {
  const open = Array.from(document.querySelectorAll('dialog[open]'));
  return open.length ? open[open.length - 1] : null;
}

/** Closes a window of the page as Escape would, unless it says no. */
export function cancelDialog(d) {
  const e = new Event('cancel', { cancelable: true });
  d.dispatchEvent(e);
  if (!e.defaultPrevented && d.open) d.close();
}
