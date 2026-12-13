// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The card after a good session, as the app shows it (gui/src/qml/SupportNotice.qml): half an hour or
// more with somebody, at most once in 30 days and never to a supporter, once the page is back at its
// join card. Who played and for how long, that ControlTogether is free, and the ways to help side by
// side, each its own colour: a supporter, a controller skin, a gift for a friend; or Ko-fi once.

import { padBadge } from './friends/padbadge.js';
import { padOf } from './friends/pad.js';
import { button, el } from './dom.js';

export const KEY_SUPPORT_SHOWN = 'psrpt.supportNoticeShown';
/** At least this long together, and this long between two cards. */
export const SUPPORT_MIN_MS = 30 * 60 * 1000;
export const SUPPORT_EVERY_MS = 30 * 24 * 3600 * 1000;
export const KOFI = 'https://ko-fi.com/crypto90';
export const KOFI_SHOP = 'https://ko-fi.com/crypto90/shop';

/** Whether the card may show now: not in the last 30 days, never to a supporter. */
export function supportNoticeDue(storage, supporter, now = Date.now()) {
  if (supporter) return false;
  let last = 0;
  try {
    last = Number(storage.getItem(KEY_SUPPORT_SHOWN)) || 0;
  } catch (e) {
    last = 0;
  }
  return !last || now - last >= SUPPORT_EVERY_MS;
}

export function supportNoticeShown(storage, now = Date.now()) {
  try {
    storage.setItem(KEY_SUPPORT_SHOWN, String(now));
  } catch (e) {
    // A browser that keeps nothing: it may show again after the next long session
  }
}

/** How long a session lasted and who was in it, gathered while it runs (the list goes with it). */
export class SessionTally {
  constructor() {
    this.running = false;
    this.startedAt = 0;
    this.people = [];
  }

  start(now = Date.now()) {
    this.running = true;
    this.startedAt = now;
    this.people = [];
  }

  /**
   * The others as the session lists them now: [{name, avatarUrl}], with their controller as last
   * seen where they have one (pad: friends/pad.js; skin: its file read, for a skin); each name once.
   */
  see(players) {
    if (!this.running) return;
    for (const p of players || []) {
      if (!p || p.you || !p.name) continue;
      let at = this.people.findIndex((q) => q.name === p.name);
      if (at < 0) at = this.people.push({ name: p.name, avatarUrl: p.avatarUrl || '' }) - 1;
      else if (!this.people[at].avatarUrl && p.avatarUrl) this.people[at] = { ...this.people[at], avatarUrl: p.avatarUrl };
      const pad = padOf(p.pad);
      if (pad) this.people[at] = { ...this.people[at], pad, skin: pad.kind === 'skin' ? p.skin || null : null };
      if (p.plate) this.people[at] = { ...this.people[at], plate: p.plate };
    }
  }

  /** The session over: {minutes, people} when it was long enough and somebody was there, else null. */
  end(now = Date.now()) {
    if (!this.running) return null;
    const ms = now - this.startedAt;
    const people = this.people;
    this.running = false;
    this.startedAt = 0;
    this.people = [];
    return ms >= SUPPORT_MIN_MS && people.length > 0 ? { minutes: Math.floor(ms / 60000), people } : null;
  }
}

export function names(people) {
  const n = (people || []).map((p) => p.name || '').filter((s) => s.length > 0);
  if (n.length === 0) return '';
  if (n.length > 4) return `${n.slice(0, 3).join(', ')} and ${n.length - 3} others`;
  if (n.length === 1) return n[0];
  return `${n.slice(0, -1).join(', ')} and ${n[n.length - 1]}`;
}

export function giftLine(people) {
  const n = (people || []).map((p) => p.name || '').filter((s) => s.length > 0);
  if (n.length === 0) return 'A skin or a look for a friend';
  if (n.length === 1) return `A skin or a look for ${n[0]}`;
  const k = Math.min(n.length, 3);
  return `A skin or a look for ${n.slice(0, k - 1).join(', ')} or ${n[k - 1]}`;
}

export function duration(minutes) {
  return minutes >= 60 ? `${Math.floor(minutes / 60)} h ${minutes % 60} min` : `${Math.max(1, minutes)} min`;
}

/** The app's line icons (gui/res/ui/heart.svg, gamepad.svg, gift.svg), in the tile's own colour. */
const ICONS = {
  heart: '<svg viewBox="0 0 24 24" width="18" height="18" fill="currentColor" aria-hidden="true"><path d="M12 20.5s-7.6-4.6-9.3-9.4A4.9 4.9 0 0 1 12 6.7a4.9 4.9 0 0 1 9.3 4.4c-1.7 4.8-9.3 9.4-9.3 9.4z"/></svg>',
  gamepad: '<svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M7 7h10a5 5 0 0 1 4.9 6l-.8 4a2.6 2.6 0 0 1-4.6 1.1L14.8 16H9.2l-1.7 2.1A2.6 2.6 0 0 1 2.9 17l-.8-4A5 5 0 0 1 7 7z"/><path d="M8 10.5v3M6.5 12h3"/><path d="M15.5 11h.01M17.5 13h.01"/></svg>',
  gift: '<svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="3" y="8" width="18" height="5" rx="1.5"/><path d="M5 13v6.5A1.5 1.5 0 0 0 6.5 21h11a1.5 1.5 0 0 0 1.5-1.5V13"/><path d="M12 8v13"/><path d="M12 8C10.5 4.5 7.2 3.6 6.4 5.4 5.6 7.2 8.8 8 12 8z"/><path d="M12 8c1.5-3.5 4.8-4.4 5.6-2.6.8 1.8-2.4 2.6-5.6 2.6z"/></svg>',
};

function initials(name) {
  return String(name || '?').trim().slice(0, 1).toUpperCase() || '?';
}

/**
 * The card: `minutes` and `people` of the session, and what each way opens (`onSkins`, `onGift`; Ko-fi
 * in a new tab by itself). Arrows move between the ways and the answers, as a controller does.
 */
export function openSupportNotice({ minutes, people, onSkins, onGift, onNight = null, source = null,
  open = (url) => window.open(url, '_blank', 'noopener') }) {
  const d = el('dialog', 'dialog modal-card support-notice s-medium');
  d.setAttribute('aria-labelledby', 'support-title');
  d.setAttribute('aria-describedby', 'support-text');

  const badge = el('div', 'modal-badge app');
  const logo = el('img', '');
  logo.src = 'img/logo.svg';
  logo.alt = '';
  badge.append(logo);
  const titles = el('div', 'modal-titles');
  const who = names(people);
  const h = el('h2', '', 'Hope you had a good time together');
  h.id = 'support-title';
  titles.append(el('div', 'modal-kicker', who ? `${duration(minutes)} with ${who}` : duration(minutes)), h);
  const head = el('div', 'modal-head');
  head.append(badge, titles);

  // Who was there: their pictures side by side, a little over each other; with their controllers
  // (padbadge.js: a skin the session had, or a free colour), a little apart, each controller in front
  const faces = el('div', 'support-faces');
  const pads = (people || []).some((p) => p.pad);
  faces.classList.toggle('pads', pads);
  for (const p of (people || []).slice(0, 5)) {
    const face = el('span', 'support-face');
    face.title = p.name;
    if (p.avatarUrl) {
      const img = el('img', '');
      img.alt = '';
      img.src = p.avatarUrl;
      img.addEventListener('error', () => {
        img.remove();
        face.textContent = initials(p.name);
      });
      face.append(img);
    } else face.textContent = initials(p.name);
    if (!pads) {
      faces.append(face);
      continue;
    }
    const who = el('span', 'support-who');
    who.append(face);
    if (p.pad) who.append(padBadge(source, p.pad, 38, p.skin || null));
    faces.append(who);
  }

  const text = el('p', '', 'Free and without ads, and it stays that way. Every bit of support keeps it going, once or every month:');
  text.id = 'support-text';

  const close = (how) => d.close(how);
  const ways = el('div', 'support-ways');
  const tiles = [
    { cls: 'w-supporter', icon: 'heart', title: 'Supporter', line: '4 € a month, everything included', go: () => { open(KOFI); close('kofi'); } },
    { cls: 'w-skin', icon: 'gamepad', title: 'A controller skin', line: 'From 3 €, yours for good', go: () => { close('skins'); if (onSkins) onSkins(); else open(KOFI_SHOP); } },
    { cls: 'w-gift', icon: 'gift', title: 'A gift', line: giftLine(people), go: () => { close('gift'); if (onGift) onGift(); } },
  ].map((t) => {
    const b = button(`support-way ${t.cls}`, '', t.go);
    const icon = el('span', 'support-way-icon');
    icon.innerHTML = ICONS[t.icon]; // the fixed icons above, never text from anybody
    b.append(icon, el('span', 'support-way-title', t.title), el('span', 'support-way-line', t.line));
    return b;
  });
  ways.append(...tiles);

  const body = el('div', 'modal-body');
  if (faces.childElementCount) body.append(faces);
  body.append(text, ways);

  // The evening's pictures (gamenight.js), where there are some
  if (onNight) {
    const night = button('ghost small support-night', 'See your game night', () => {
      close('night');
      onNight();
    });
    body.append(night);
  }

  const no = button('modal-btn secondary', 'Not now', () => close('no'));
  const yes = button('modal-btn primary', 'Open Ko-fi', () => { open(KOFI); close('kofi'); });
  const foot = el('div', 'modal-foot');
  foot.append(no, yes);
  d.append(head, body, foot);

  // Arrows between the ways and the answers; Enter gives the one in focus (buttons do that by themselves)
  const answers = [no, yes];
  d.addEventListener('keydown', (e) => {
    e.stopPropagation();
    const at = tiles.indexOf(document.activeElement);
    const ans = answers.indexOf(document.activeElement);
    if (e.key === 'ArrowUp' && ans >= 0) tiles[0].focus();
    else if (e.key === 'ArrowDown' && at >= 0) yes.focus();
    else if (e.key === 'ArrowLeft' && at > 0) tiles[at - 1].focus();
    else if (e.key === 'ArrowRight' && at >= 0 && at < tiles.length - 1) tiles[at + 1].focus();
    else if (e.key === 'ArrowLeft' && ans > 0) answers[ans - 1].focus();
    else if (e.key === 'ArrowRight' && ans >= 0 && ans < answers.length - 1) answers[ans + 1].focus();
    else return;
    e.preventDefault();
  });
  d.addEventListener('cancel', (e) => {
    // Escape is Not now
    e.preventDefault();
    close('no');
  });
  d.addEventListener('close', () => d.remove());
  document.body.append(d);
  d.showModal();
  yes.focus();
  return d;
}
