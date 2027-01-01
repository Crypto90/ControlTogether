// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream menu, laid over the dimmed game picture: the connection and the two
// ways out along the top, Play Together in a panel at the side, and sound, picture,
// the controller and the overlays in a dock along the bottom. A port of the app's
// gui/src/qml/StreamMenuContent.qml and PlayTogetherBar.qml: the same pieces in the
// same places, with the same sizes and colours (css/game.css). What a browser cannot
// do is left out (the console's microphone, the renderer's presets but HQ + spatial,
// the host's own parts of the panel); what only a browser has sits in the dock where the app has
// those: the controller (controls on the screen, rumble, DualSense, the keyboard),
// full screen and the numbers of the connection.

import { splitMentions } from './chatmarks.js';
import { EmotePicker } from './emotes.js';
import { RUMBLE_NAMES } from './controllers.js';
import { button, el } from './dom.js';
import { BTN, CONTROLLER_XBOX } from './proto.js';
import { VERSION } from './version.js';
import { PICTURE_CHOICES, pictureWords } from './picture.js';

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

/** The Quality menu's choices, named as in the app's (StreamMenuContent.qml). */
const QUALITY_NAMES = { default: 'Default', spatial: 'HQ + spatial' };

/** One colour per place in the session, the same as in the big chat. */
const SLOT_COLORS = ['#b18cff', '#00f2ff', '#34d399', '#f472b6', '#fbbf24', '#60a5fa', '#fb923c', '#a3e635', '#e879f9'];

/**
 * Rumble strength, the app's six steps (Controllers → Rumble strength), as the app's stream menu
 * lists them under Controller: "Rumble off" … "Rumble very strong".
 */
const RUMBLE = RUMBLE_NAMES.map((name, level) => [level, `Rumble ${name.toLowerCase()}`]);

/**
 * A message's text in the panel's chat: links, and "@Name" of somebody in the session marked as
 * in the big chat, as the app's panel marks them (chattext::Html).
 */
function appendMessage(parent, text, names) {
  const s = String(text ?? '');
  const marked = (part) => {
    for (const piece of splitMentions(part, names)) {
      if (piece.name) parent.append(el('span', 'cv-at', piece.text));
      else parent.append(piece.text);
    }
  };
  const pattern = /https?:\/\/[^\s<>"']+/g;
  let last = 0;
  for (const match of s.matchAll(pattern)) {
    // What ends a sentence is not part of the address, as in the app
    const address = match[0].replace(/[.,;:!?)\]}]+$/, '');
    if (!address.includes('://') || address.endsWith('://')) continue;
    if (match.index > last) marked(s.slice(last, match.index));
    const a = el('a', '', address);
    a.href = address;
    a.target = '_blank';
    a.rel = 'noopener noreferrer';
    parent.append(a);
    last = match.index + address.length;
  }
  if (last < s.length) marked(s.slice(last));
}

/** What this browser sends of its webcam, by the index the page keeps. */

/** "1:24", "1:02:05" */
function musicTime(ms) {
  const s = Math.max(0, Math.floor(ms / 1000));
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
  const two = (n) => (n < 10 ? '0' : '') + n;
  return h > 0 ? `${h}:${two(m)}:${two(r)}` : `${m}:${two(r)}`;
}

/**
 * The app's line icons (gui/res/ui), as stroke width and drawing; the last few
 * are drawn the same way for what only the page has.
 */
const ICONS = {
  mic: [2, '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/>'],
  'mic-off': [2, '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3M3 3l18 18"/>'],
  headphones: [2, '<path d="M3 18v-6a9 9 0 0 1 18 0v6"/><rect x="3" y="14" width="4" height="7" rx="1.5"/><rect x="17" y="14" width="4" height="7" rx="1.5"/>'],
  speaker: [2, '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12"/>'],
  'speaker-off': [2, '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="m17 9 4 6M21 9l-4 6"/>'],
  // gui/res/ui/music.svg
  music: [2, '<path d="M9 17.5V6.5l10-2.5v11.5"/><path d="M9 10l10-2.5"/><circle cx="6.5" cy="17.5" r="2.5"/><circle cx="16.5" cy="15.5" r="2.5"/>'],
  camera: [2, '<rect x="2" y="6" width="14" height="12" rx="2.5"/><path d="m16 10 6-3v10l-6-3"/>'],
  leave: [2.3, '<path d="M15 4h3a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-3M10 17l5-5-5-5M15 12H3"/>'],
  chat: [2, '<path d="M4 5h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H9l-5 4V6a1 1 0 0 1 1-1z"/>'],
  send: [2.2, '<path d="M4 12 20 4l-6 16-3-7z"/><path d="m11 13 9-9"/>'],
  minus: [3, '<path d="M5 12h14"/>'],
  plus: [3, '<path d="M12 5v14M5 12h14"/>'],
  layers: [2, '<path d="m12 3 9 5-9 5-9-5z"/><path d="m3 13 9 5 9-5"/>'],
  monitor: [2, '<rect x="2.5" y="4" width="19" height="13" rx="2"/><path d="M8 21h8M12 17v4"/>'],
  sliders: [2, '<path d="M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1"/><circle cx="15" cy="6" r="2"/><circle cx="9" cy="12" r="2"/><circle cx="17" cy="18" r="2"/>'],
  'chevron-down': [2.4, '<path d="m6 9 6 6 6-6"/>'],
  check: [3.2, '<path d="M20 6 9 17l-5-5"/>'],
  gamepad: [1.9, '<path d="M7 7h10a5 5 0 0 1 4.9 6l-.8 4a2.6 2.6 0 0 1-4.6 1.1L14.8 16H9.2l-1.7 2.1A2.6 2.6 0 0 1 2.9 17l-.8-4A5 5 0 0 1 7 7z"/><path d="M8 10.5v3M6.5 12h3"/><path d="M15.5 11h.01M17.5 13h.01"/>'],
  // gui/res/ui/clip.svg
  clip: [2, '<circle cx="6" cy="6.5" r="2.8"/><circle cx="6" cy="17.5" r="2.8"/><path d="M8.4 8 20 17M8.4 16 20 7"/>'],
  broadcast: [2, '<circle cx="12" cy="12" r="2.4"/><path d="M7.8 16.2a6 6 0 0 1 0-8.4M16.2 7.8a6 6 0 0 1 0 8.4M4.9 19.1a10 10 0 0 1 0-14.2M19.1 4.9a10 10 0 0 1 0 14.2"/>'],
  eye: [2, '<path d="M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>'],
  fullscreen: [2, '<path d="M8 3H5a2 2 0 0 0-2 2v3M16 3h3a2 2 0 0 1 2 2v3M8 21H5a2 2 0 0 1-2-2v-3M16 21h3a2 2 0 0 0 2-2v-3"/>'],
  stats: [2, '<path d="M4 20h16M7 16v-5M12 16V6M17 16v-8"/>'],
  wifi: [2, '<path d="M2 8.5a15 15 0 0 1 20 0"/><path d="M5 12a10.5 10.5 0 0 1 14 0"/><path d="M8.5 15.5a5.5 5.5 0 0 1 7 0"/><circle cx="12" cy="19" r="1"/>'],
  keyboard: [2, '<rect x="2" y="6" width="20" height="12" rx="2.5"/><path d="M6 10h.01M10 10h.01M14 10h.01M18 10h.01M7 14h10"/>'],
  close: [2.4, '<path d="M6 6l12 12M18 6 6 18"/>'],
  moon: [2, '<path d="M20 14.5A8 8 0 1 1 9.5 4a6.5 6.5 0 0 0 10.5 10.5z"/>'],
  info: [2, '<circle cx="12" cy="12" r="9"/><path d="M12 11v6M12 7.5v.01"/>'],
  play: [0, '<path d="M7 4.5v15l12-7.5z" fill="currentColor"/>'],
  pause: [0, '<rect x="6" y="4.5" width="4.2" height="15" rx="1.2" fill="currentColor"/><rect x="13.8" y="4.5" width="4.2" height="15" rx="1.2" fill="currentColor"/>'],
  // The room's music: the one before, as the app's skip-back.svg
  'skip-back': [0, '<path d="M19 5.5v13L9.5 12z" fill="currentColor"/><rect x="4.8" y="5.5" width="3.2" height="13" rx="1" fill="currentColor"/>'],
  // Next player, as the app's skip.svg
  skip: [0, '<path d="M5 5.5v13l9.5-6.5z" fill="currentColor"/><rect x="16" y="5.5" width="3.2" height="13" rx="1" fill="currentColor"/>'],
  touch: [2, '<rect x="6" y="2" width="12" height="20" rx="2.5"/><path d="M11 18h2"/>'],
  // Circle on a PlayStation controller: what goes back to the game
  circle: [2.4, '<circle cx="12" cy="12" r="7"/>'],
  // For friends (js/friends/panel.js), as the app's
  people: [2, '<circle cx="9" cy="8" r="3.5"/><path d="M2.5 20a6.5 6.5 0 0 1 13 0"/><path d="M16 4.6a3.5 3.5 0 0 1 0 6.8M18 14.4a6.5 6.5 0 0 1 3.5 5.6"/>'],
  link: [2.2, '<path d="M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1"/><path d="M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1"/>'],
  copy: [2.3, '<rect x="9" y="9" width="12" height="12" rx="2.5"/><path d="M5 15V5.5A2.5 2.5 0 0 1 7.5 3H15"/>'],
  // The viewer queue's line (js/companion/more.js)
  queue: [2, '<path d="M4 6h10M4 12h10M4 18h7"/><path d="M18 9v8M15 14l3 3 3-3"/>'],
  deck: [2, '<rect x="4" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1.6"/>'],
  palette: [2, '<path d="M12 3.5a8.5 8.5 0 1 0 0 17c1.5 0 2-1 1.7-2.1-.4-1.5.4-2.7 2-2.7h1.8a3 3 0 0 0 3-3C20.5 7.5 16.7 3.5 12 3.5z"/><path d="M8 11v.01M11 7.5v.01M15.5 8.5v.01"/>'],
  clock: [2, '<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>'],
  back: [2.4, '<path d="M19 12H5M11 18l-6-6 6-6"/>'],
  more: [0, '<circle cx="5" cy="12" r="1.8" fill="currentColor"/><circle cx="12" cy="12" r="1.8" fill="currentColor"/><circle cx="19" cy="12" r="1.8" fill="currentColor"/>'],
  block: [2, '<circle cx="12" cy="12" r="9"/><path d="m5.6 5.6 12.8 12.8"/>'],
  shield: [2, '<path d="M12 3 4.5 6v6c0 4.4 3.2 8.2 7.5 9 4.3-.8 7.5-4.6 7.5-9V6z"/>'],
  lock: [2, '<rect x="4.5" y="11" width="15" height="10" rx="2.5"/><path d="M8 11V7.5a4 4 0 0 1 8 0V11"/>'],
  enter: [2, '<path d="M15 3h3a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2h-3"/><path d="M10 17l5-5-5-5"/><path d="M15 12H3"/>'],
  refresh: [2.3, '<path d="M20 11a8 8 0 0 0-14.9-3M4 4v4h4"/><path d="M4 13a8 8 0 0 0 14.9 3M20 20v-4h-4"/>'],
  download: [2, '<path d="M12 4v11M7 10l5 5 5-5M5 20h14"/>'],
  // gui/res/ui/heart.svg, as a line (a supporter's)
  heart: [2, '<path d="M12 20.5s-7.6-4.6-9.3-9.4A4.9 4.9 0 0 1 12 6.7a4.9 4.9 0 0 1 9.3 4.4c-1.7 4.8-9.3 9.4-9.3 9.4z"/>'],
  upload: [2, '<path d="M12 15V4M7 9l5-5 5 5M5 20h14"/>'],
  calendar: [2, '<rect x="3" y="5" width="18" height="16" rx="3"/><path d="M3 10h18"/><path d="M8 3v4"/><path d="M16 3v4"/>'],
  gift: [2, '<rect x="3" y="8" width="18" height="5" rx="1.5"/><path d="M5 13v6.5A1.5 1.5 0 0 0 6.5 21h11a1.5 1.5 0 0 0 1.5-1.5V13"/><path d="M12 8v13"/><path d="M12 8C10.5 4.5 7.2 3.6 6.4 5.4 5.6 7.2 8.8 8 12 8z"/><path d="M12 8c1.5-3.5 4.8-4.4 5.6-2.6.8 1.8-2.4 2.6-5.6 2.6z"/>'],
  reply: [2.2, '<path d="M9 14 4 9l5-5"/><path d="M4 9h10.5a5.5 5.5 0 0 1 0 11H11"/>'],
  trash: [2, '<path d="M4 7h16M10 11v6M14 11v6"/><path d="M6 7l1 12a2 2 0 0 0 2 2h6a2 2 0 0 0 2-2l1-12"/><path d="M9 7V4h6v3"/>'],
  alert: [2, '<path d="M10.3 4.2 2.6 17.6A2 2 0 0 0 4.3 20.6h15.4a2 2 0 0 0 1.7-3L13.7 4.2a2 2 0 0 0-3.4 0z"/><path d="M12 9.5v4.5M12 17.2h.01"/>'],
  help: [2, '<circle cx="12" cy="12" r="9"/><path d="M9.6 9.3a2.5 2.5 0 0 1 4.9.8c0 1.7-2.5 2.3-2.5 3.9M12 17h.01"/>'],
  // gui/res/ui/phone.svg, tablet.svg, pencil.svg, external.svg
  phone: [2, '<rect x="6.5" y="2.5" width="11" height="19" rx="2.5"/><path d="M11 18.2h2"/>'],
  tablet: [2, '<rect x="4" y="2.5" width="16" height="19" rx="2.5"/><path d="M10.5 18.2h3"/>'],
  pencil: [2, '<path d="M4 20h4L19 9l-4-4L4 16z"/><path d="m13.5 6.5 4 4"/>'],
  external: [2, '<path d="M14 4h6v6M20 4l-9 9M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5"/>'],
  bellOff: [2, '<path d="M8.7 3.9A6 6 0 0 1 18 9c0 3.2.8 5.3 1.6 6.6M17 17H4.5c1-1.4 1.5-3.5 1.5-8 0-.6.1-1.2.2-1.7"/><path d="M10.3 21a1.9 1.9 0 0 0 3.4 0"/><path d="m3 3 18 18"/>'],
};

/** One of the line icons, in the colour of the text around it. */
export function icon(name, size, cls) {
  const [width, drawing] = ICONS[name];
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('class', 'micon' + (cls ? ' ' + cls : ''));
  svg.setAttribute('width', String(size));
  svg.setAttribute('height', String(size));
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('fill', 'none');
  svg.setAttribute('stroke', 'currentColor');
  svg.setAttribute('stroke-width', String(width));
  svg.setAttribute('stroke-linecap', 'round');
  svg.setAttribute('stroke-linejoin', 'round');
  svg.setAttribute('aria-hidden', 'true');
  svg.setAttribute('focusable', 'false');
  // A drawing of this file, never anything that came in
  svg.innerHTML = drawing;
  return svg;
}

/** A bar to drag, for the mouse: the buttons beside it are for the keys and the controller. */
function bar(min, max, step, onInput) {
  const b = el('input', 'mbar');
  b.type = 'range';
  b.min = String(min);
  b.max = String(max);
  b.step = String(step);
  b.tabIndex = -1;
  const paint = () => {
    const part = (Number(b.value) - min) / (max - min);
    b.style.setProperty('--fill', (clamp(part, 0, 1) * 100).toFixed(2) + '%');
  };
  b.addEventListener('input', () => {
    paint();
    onInput(Number(b.value));
  });
  b.set = (v) => {
    b.value = String(v);
    paint();
  };
  return b;
}

/** A player's picture as a circle, or their initial on the brand gradient. */
function face(cls, p) {
  const f = el('div', cls);
  if (p && p.avatarUrl) {
    f.style.backgroundImage = `url("${p.avatarUrl}")`;
    f.classList.add('picture');
  } else {
    f.textContent = ((p && p.name) || '?').trim().charAt(0).toUpperCase() || '?';
  }
  return f;
}

const nameOf = (p) => (p ? p.name || `Player ${p.slot + 1}` : '');

const shown = (n) => !n.hidden && n.getClientRects().length > 0;

export class StreamMenu {
  /**
   * @param {HTMLElement} root covers the game picture
   * @param {object} h what the controls do
   */
  constructor(root, h) {
    this.root = root;
    this.h = h;
    this.open = false;
    this.closing = false;
    this.players = [];
    this.talking = new Set();
    this.camUrls = new Map();
    /** slot -> {tile, cam, bars, quiet} */
    this.tiles = new Map();
    /** The last messages, newest last. */
    this.messages = [];
    this.pendingLines = new Map();
    /** The open list: {el, owner, where, fill, kind, slot}. */
    this.popup = null;
    this.voice = { voice: false, voiceOn: false, micMuted: false, deafened: false, cam: false, camOn: false, camSize: 1, pictureOff: false, pictureSwitch: false, keyMouse: false, keyMouseOn: false, desktop: false, desktopOn: false, noStreams: false };
    this.controller = { touch: false, rumble: 3, dualsense: false, dualsenseOn: false, note: '', padKind: 0 };
    this.presets = { names: [], active: 0 };
    /** The Quality menu: 'default' or 'spatial' (HQ + spatial, upscale.js), and whether this browser can. */
    this.quality = { value: 'default', supported: true };
    this.hasSound = true;
    this.hideTimer = 0;
    this.recoverTimer = 0;
    /** Where the focus was last, to find the closest control when that goes away. */
    this.lastFocus = null;
    this.layoutFrame = 0;
    /** The controller in the menu: what was held, which way it points, when that repeats. */
    this.padNav = { prev: 0, fresh: true, dir: '', next: 0 };
    /** @type {function(boolean): void} the menu has opened, or is gone again */
    this.onOpenChange = null;
    this.build();

    root.addEventListener('keydown', (e) => this.onKey(e));
    root.addEventListener('focusin', (e) => {
      if (this.popup && this.popup.el.contains(e.target)) return;
      const r = e.target.getBoundingClientRect();
      this.lastFocus = { x: r.left + r.width / 2, y: r.top + r.height / 2 };
    });
    // A click on the dimmed game or a bare part of the menu has taken the focus out of it:
    // the keys find their way back in
    window.addEventListener('keydown', (e) => {
      if (!this.open || e.defaultPrevented || (e.target !== document.body && e.target !== document.documentElement)) return;
      this.onKey(e);
    });
    // The mouse or a finger: the focus rings are for the keys and the controller
    root.addEventListener('pointerdown', () => root.classList.remove('keys'));
    this.dim.addEventListener('transitionend', (e) => {
      if (e.target === this.dim && !this.open) this.hidden();
    });
    document.addEventListener('pointerdown', (e) => {
      const p = this.popup;
      // Its own button closes it with its click
      if (p && !p.el.contains(e.target) && !p.owner.contains(e.target)) this.closePopup(false);
    }, true);
    const relayout = () => this.layoutSoon();
    window.addEventListener('resize', relayout);
    if (typeof ResizeObserver === 'function') {
      const ro = new ResizeObserver(relayout);
      for (const n of [root, this.top, this.dock]) ro.observe(n);
    }
  }

  // ------------------------------------------------------------ building

  build() {
    const h = this.h;
    const r = this.root;
    this.dim = el('div', 'menu-dim');

    // ---------------------------------------- top: the connection, and the ways out
    this.top = el('div', 'menu-top');
    this.conn = el('div', 'mconn');
    this.dot = el('span', 'mconn-dot');
    this.where = el('span', 'mconn-where');
    this.chipRate = el('span', 'mbadge play');
    this.chipLoss = el('span', 'mbadge');
    this.chipDropped = el('span', 'mbadge bad');
    // Which picture this guest gets from the host (a host that offers a choice says so)
    this.chipPicture = el('span', 'mbadge');
    this.chipPicture.hidden = true;
    this.conn.append(this.dot, this.where, this.chipRate, this.chipLoss, this.chipDropped, this.chipPicture);

    const exits = el('div', 'mexits');
    this.resumeButton = button('mresume', '', () => this.close());
    // What also goes back: Escape, or Circle on the controller
    this.resumeKey = el('span', 'mresume-key');
    this.resumeKey.setAttribute('aria-hidden', 'true');
    this.resumeKeyKind = '';
    this.resumeButton.append(el('span', '', 'Back to game'), this.resumeKey);
    this.resumeButton.setAttribute('aria-keyshortcuts', 'Escape');
    this.leaveButton = button('mleave', '', () => h.onLeave());
    this.leaveButton.append(icon('leave', 18), el('span', '', 'Leave'));
    // Something funny happened: the last seconds as a clip (docs/clips.md), in the app's words
    this.clipButton = button('mclip', '', () => h.onClip());
    this.clipButton.append(icon('clip', 18), el('span', '', 'Save clip'));
    this.clipButton.setAttribute('aria-label', 'Save clip');
    this.clipButton.hidden = true;
    exits.append(this.resumeButton, this.leaveButton, this.clipButton);
    this.top.append(this.conn, exits);

    // ---------------------------------------- the side: Play Together
    this.panel = el('aside', 'mpanel');
    this.panel.setAttribute('aria-label', 'Play Together');
    this.scroller = el('div', 'mpanel-scroll');
    const column = el('div', 'mpanel-col');

    // The room
    const room = el('div', 'mroom');
    const roomHead = el('div', 'mroom-head');
    this.roomTitle = el('div', 'mroom-title', 'Play Together');
    this.roomLine = el('div', 'mroom-line');
    roomHead.append(this.roomTitle, this.roomLine);
    // The console sleeps and the room stays: who may, wakes it from here, as in the app
    this.asleepRow = el('div', 'masleep');
    this.asleepText = el('span', 'masleep-text');
    this.wakeButton = button('mwake', 'Wake the console', () => h.onWake());
    this.asleepRow.append(icon('moon', 22, 'masleep-icon'), this.asleepText, this.wakeButton);
    this.asleepRow.hidden = true;
    // A guest the host lets play with mouse and keyboard, and picture and sound or the controller
    // only: the app's two switches, with their lines
    this.keyMouseRow = this.switchRow('Mouse and keyboard', () => h.onKeyMouse());
    // Remote desktop, where the host lets this player control its computer: as in the app
    this.desktopRow = this.switchRow('Control the computer', () => h.onDesktop());
    this.pictureRow = this.switchRow('Picture and sound', () => h.onPicture());
    // Whether the host has shown that it made the invite (hostproof.js), as in the apps
    this.hostCheck = el('div', 'mroom-line');
    // Just talk: the lobby or the plain view, as the app's Scenes have them
    this.lobbyRow = this.switchRow('Lobby', () => h.onLobby());
    this.buildMusicNow(h);
    // Reactions: an emote at your name and over everybody's picture (the app's EmotePicker)
    this.emotePicker = new EmotePicker({
      onSend: (pack, index) => this.h.onEmote && this.h.onEmote(pack, index),
      onPack: (pack) => this.h.onEmotePack && this.h.onEmotePack(pack),
      onSounds: () => this.h.onEmoteSounds && this.h.onEmoteSounds(),
      onGet: (pack) => this.h.onEmoteGet && this.h.onEmoteGet(pack),
    });
    this.emotePicker.el.hidden = true;
    room.append(roomHead, this.emotePicker.el, this.musicNow, this.asleepRow, this.lobbyRow, this.desktopRow, this.keyMouseRow, this.pictureRow, this.hostCheck);

    // Who plays when one plays at a time: whose turn, its clock, handing on (js/turns.js)
    this.whoBox = el('div', 'mwho');
    this.whoTitle = el('div', 'mwho-title');
    this.whoClock = el('div', 'mwho-clock');
    const whoHead = el('div', 'mwho-head');
    whoHead.append(this.whoTitle, this.whoClock);
    this.whoHint = el('div', 'mwho-hint');
    this.whoEnd = button('mpill', '', () => h.onEndTurn());
    this.whoEnd.append(icon('skip', 15), el('span', '', 'End my turn'));
    this.whoPass = el('div', 'mwho-pass');
    this.whoNote = el('div', 'mwho-hint', 'The host keeps PS and Share to themselves.');
    this.whoBox.append(el('div', 'mlabel', 'Who plays'), whoHead, this.whoHint, this.whoEnd, this.whoPass, this.whoNote);
    this.whoBox.hidden = true;
    this.whoKey = '';

    // Everybody who is here
    this.playersBox = el('div', 'mplayers');
    this.playersLabel = el('div', 'mlabel', 'Players');
    this.grid = el('div', 'mtiles');
    this.playersBox.append(this.playersLabel, this.grid);
    this.playersBox.hidden = true;

    // One's own microphone, voices and webcam
    this.own = el('div', 'mown');
    this.voiceButton = this.ownSwitch(() => h.onVoice(true));
    this.micButton = this.ownSwitch(() => h.onMic());
    this.soundButton = this.ownSwitch(() => h.onVoices());
    this.camButton = this.ownSwitch(() => h.onCam());
    this.leaveVoiceButton = this.ownSwitch(() => h.onVoice(false));
    this.leaveVoiceButton.setAttribute('aria-label', 'Leave voice chat');
    this.own.append(this.voiceButton, this.micButton, this.soundButton, this.camButton, this.leaveVoiceButton);

    // The rest of voice and webcam (the others' volume, the webcam's size, being left out of
    // streams) is in the window of that name, as in the app's settings
    this.camRow = el('div', 'mcamsize');
    this.voiceSettings = button('mpill', '', () => h.onVoiceSettings());
    this.voiceSettings.append(icon('sliders', 15), el('span', '', 'Voice & webcam…'));
    // Friends: the same panel as on the start page, over the game (js/friends/panel.js), with
    // the same badge as the start page's button
    this.friendsButton = button('mpill', '', () => h.onFriends());
    this.friendsBadge = el('span', 'fr-badge');
    this.friendsBadge.hidden = true;
    this.friendsButton.append(icon('people', 15), el('span', '', 'Friends'), this.friendsBadge);
    // One's own controller, its shape and free colour (js/skinsdialog.js): for the next session, as in the app's settings
    this.skinsButton = button('mpill', '', () => h.onSkins());
    this.skinsButton.append(icon('gamepad', 15), el('span', '', 'Controller skins…'));
    // A phone, tablet or second window beside this one (js/companion/pagehost.js)
    this.companionButton = button('mpill', '', () => h.onCompanion());
    this.companionButton.append(icon('tablet', 15), el('span', '', 'Companion…'));
    // The room's music, while the host shares some: off and on for this player only (its volume,
    // and whether it makes room for the voices, are under Voice & webcam), as in the app's panel
    this.musicButton = button('mpill', '', () => h.onMusic());
    this.musicButton.musicOn = true;
    this.musicButton.musicText = el('span', '', 'Music on');
    this.musicButton.append(icon('music', 15), this.musicButton.musicText);
    this.musicButton.hidden = true;
    this.camRow.append(this.voiceSettings, this.friendsButton, this.musicButton, this.skinsButton, this.companionButton);

    // The chat: the last messages, newest at the bottom, and a field to write in
    this.chat = el('div', 'mchat');
    const chatHead = el('div', 'mchat-head');
    this.unreadPill = el('span', 'munread');
    this.unreadPill.hidden = true;
    this.openBig = button('mpill', '', () => h.onChat());
    this.openBig.append(icon('chat', 15), el('span', '', 'Open big'));
    this.openBig.setAttribute('aria-label', 'Open the chat');
    // The key for the big chat, as the app shows its own; Ctrl+T is the browser's, so Alt+T here
    const chatKey = el('span', 'mchat-key', /Mac|iPhone|iPad/.test(navigator.platform || navigator.userAgent || '') ? '⌥T' : 'Alt+T');
    chatKey.setAttribute('aria-hidden', 'true');
    this.openBig.setAttribute('aria-keyshortcuts', 'Alt+T');
    chatHead.append(el('div', 'mlabel', 'Chat'), this.unreadPill, el('div', 'mspace'), chatKey, this.openBig);
    this.chatList = el('div', 'mchat-list');
    this.chatEmpty = el('div', 'mchat-empty', 'No messages yet. Say hi!');
    this.chatLines = el('div', 'mchat-lines');
    this.chatList.append(this.chatEmpty, this.chatLines);
    const form = el('form', 'mchat-form');
    this.chatInput = el('input', 'mchat-input');
    this.chatInput.type = 'text';
    this.chatInput.maxLength = 400;
    this.chatInput.autocomplete = 'off';
    this.chatInput.spellcheck = false;
    this.chatInput.placeholder = 'Message everybody…';
    this.chatInput.setAttribute('aria-label', 'Message to everybody');
    this.sendButton = button('msend', '');
    this.sendButton.type = 'submit';
    this.sendButton.disabled = true;
    this.sendButton.setAttribute('aria-label', 'Send');
    this.sendButton.append(icon('send', 15));
    form.append(this.chatInput, this.sendButton);
    form.addEventListener('submit', (e) => {
      e.preventDefault();
      this.send();
    });
    this.chatInput.addEventListener('input', () => {
      this.sendButton.disabled = this.chatInput.value.trim().length === 0;
    });
    this.chat.append(el('div', 'mchat-rule'), chatHead, this.chatList, form);

    column.append(room, this.whoBox, this.playersBox, this.own, this.camRow, this.chat);
    this.scroller.append(column);
    this.panel.append(this.scroller);
    // A player's menu stays with the player's tile
    this.scroller.addEventListener('scroll', () => {
      if (this.popup && this.popup.kind === 'player') this.placePopup();
    }, { passive: true });

    // ---------------------------------------- bottom: sound, picture, controller, overlays
    this.dock = el('div', 'mdock');

    // Sound: the game's volume
    this.soundGroup = el('div', 'mgroup tight');
    this.volume = bar(0, 100, 1, (v) => h.onVolume(v));
    this.volumeText = el('span', 'mvalue');
    this.soundGroup.append(
      this.dockButton({ icon: 'minus', tip: 'Quieter', onClick: () => h.onVolume(clamp(Math.round(Number(this.volume.value) - 6.25), 0, 100)) }),
      this.volume,
      this.dockButton({ icon: 'plus', tip: 'Louder', onClick: () => h.onVolume(clamp(Math.round(Number(this.volume.value) + 6.25), 0, 100)) }),
      this.volumeText);
    this.soundGroup.title = 'Game volume';


    // Picture: fit, zoom or stretch
    this.pictureGroup = el('div', 'mgroup');
    this.segmented = el('div', 'mseg');
    this.segmented.setAttribute('role', 'radiogroup');
    this.segmented.setAttribute('aria-label', 'Picture');
    this.modeButtons = {};
    for (const [mode, label] of [['fit', 'Fit'], ['zoom', 'Zoom'], ['stretch', 'Stretch']]) {
      const b = button('', label, () => h.onPictureMode(mode));
      b.setAttribute('role', 'radio');
      this.modeButtons[mode] = b;
      this.segmented.append(b);
    }
    this.pictureGroup.append(this.segmented);

    // How far to zoom in, while zooming
    this.zoomGroup = el('div', 'mgroup');
    this.zoom = bar(-1, 4, 0.01, (v) => h.onZoom(v));
    this.zoomText = el('span', 'mzoom');
    this.zoomGroup.append(
      this.dockButton({ icon: 'minus', tip: 'Zoom out', onClick: () => h.onZoom(Number(this.zoom.value) - 0.1) }),
      this.zoom,
      this.dockButton({ icon: 'plus', tip: 'Zoom in', onClick: () => h.onZoom(Number(this.zoom.value) + 0.1) }),
      this.zoomText);
    this.zoomGroup.hidden = true;

    // Which picture the host sends: Auto, its console's own, or a smaller one it makes
    this.hostPictureGroup = el('div', 'mgroup');
    this.hostSeg = el('div', 'mseg');
    this.hostSeg.setAttribute('role', 'radiogroup');
    this.hostSeg.setAttribute('aria-label', 'Picture from the host');
    this.hostSeg.title = 'Picture from the host: Auto takes the original while your connection carries it';
    this.hostButtons = PICTURE_CHOICES.map((label, choice) => {
      const b = button('', label, () => h.onHostPicture(choice));
      b.setAttribute('role', 'radio');
      this.hostSeg.append(b);
      return b;
    });
    this.hostPictureGroup.append(this.hostSeg);
    this.hostPictureGroup.hidden = true;

    // Quality, the controller, and what is shown on the game picture: the app's Quality offers
    // its renderer's presets, a browser Default and HQ + spatial (FSR on this device, upscale.js)
    this.padGroup = el('div', 'mgroup');
    this.qualityButton = this.dockButton({ text: QUALITY_NAMES.default, chevron: true });
    this.qualityButton.title = 'Quality';
    this.qualityButton.addEventListener('click', () => this.openMenu(this.qualityButton, 'above', (m) => this.qualityMenu(m), { kind: 'quality' }));
    this.controllerButton = this.dockButton({ icon: 'gamepad', text: 'Controller', chevron: true });
    this.controllerButton.addEventListener('click', () => this.openMenu(this.controllerButton, 'above', (m) => this.controllerMenu(m), { kind: 'controller' }));
    this.overlaysButton = this.dockButton({ icon: 'layers', text: 'Overlays', chevron: true });
    this.overlaysButton.addEventListener('click', () => this.openMenu(this.overlaysButton, 'above', (m) => this.overlaysMenu(m), { kind: 'overlays' }));
    this.padGroup.append(this.qualityButton, this.controllerButton, this.overlaysButton);

    // How the stream is shown on this screen
    this.moreGroup = el('div', 'mgroup');
    this.fullButton = this.dockButton({ icon: 'fullscreen', tip: 'Full screen', onClick: () => h.onFullscreen() });
    // The app's "Stream statistics while playing", switched here as in the app's dock
    this.statsButton = this.dockButton({ icon: 'stats', tip: 'Stream statistics while playing', onClick: () => h.onStats() });
    // Mouse and keyboard as a controller: whether the mouse aims while playing.
    // Its keys and how it aims are under Controller → Keyboard & mouse
    this.aimButton = this.dockButton({ icon: 'keyboard', text: 'Mouse aims', onClick: () => h.onMouseAims() });
    this.aimButton.hidden = true;
    // This player's controller out of the game and off everybody's display, and back, as in the app
    this.controllerOffButton = this.dockButton({ icon: 'gamepad', text: 'Disconnect controller', onClick: () => h.onControllerOff() });
    this.controllerOffButton.hidden = true;
    // The host's SteamOS game computer to Desktop Mode and back to Game Mode, where the host lets
    // friends (the app's dock button of the same words)
    this.gcModeButton = this.dockButton({ icon: 'monitor', text: 'Desktop Mode', onClick: () => h.onGcMode() });
    this.gcModeButton.hidden = true;
    this.moreGroup.append(this.gcModeButton, this.controllerOffButton, this.aimButton, this.fullButton, this.statsButton);

    // Thin upright lines between the parts, while the dock is on one line
    this.lines = [el('div', 'mline'), el('div', 'mline'), el('div', 'mline')];
    this.sections = [[this.soundGroup], [this.pictureGroup, this.zoomGroup, this.hostPictureGroup], [this.padGroup], [this.moreGroup]];
    this.dock.append(this.soundGroup, this.lines[0], this.pictureGroup, this.zoomGroup, this.hostPictureGroup, this.lines[1],
      this.padGroup, this.lines[2], this.moreGroup);

    // Which picture, and why: right above the dock (and the line about who makes this)
    this.pictureLine = el('div', 'mpicture');
    this.pictureLine.hidden = true;

    // Who makes this, quietly above the dock, as in the app
    this.madeBy = el('div', 'mmadeby');
    const nova = el('a', '', 'GamerNova.net');
    nova.href = 'https://gamernova.net/';
    const support = el('a', 'mmadeby-support', '♥ Support');
    support.href = 'https://ko-fi.com/crypto90';
    for (const a of [nova, support]) {
      a.target = '_blank';
      a.rel = 'noopener';
      a.tabIndex = -1;
    }
    support.title = 'Buy me a coffee on Ko-fi (opens in a new tab)';
    // The version this page was made with, as the app shows its own
    this.madeBy.append(`ControlTogether ${VERSION} · powered by `, nova, ' · ', support);
    r.append(this.dim, this.top, this.panel, this.pictureLine, this.madeBy, this.dock);
    r.hidden = true;
  }

  /** A button of the dock: an icon, or a word with an icon, 36 px high. */
  dockButton({ icon: name, text, tip, chevron, onClick }) {
    const b = button('mdbtn' + (text !== undefined ? ' text' : ''), '', onClick);
    if (name) b.append(icon(name, text !== undefined ? 15 : 17));
    if (text !== undefined) {
      b.label = el('span', 'mdbtn-text', text);
      b.append(b.label);
    }
    if (chevron) {
      b.append(icon('chevron-down', 14, 'chev'));
      b.setAttribute('aria-haspopup', 'menu');
      b.setAttribute('aria-expanded', 'false');
    }
    if (tip) {
      b.title = tip;
      b.setAttribute('aria-label', tip);
    }
    return b;
  }

  /** One of one's own switches: an icon over a word. */
  /** One of the app's switch rows: what it is, a line saying what happens, and the switch. */
  switchRow(title, onToggle) {
    const r = el('label', 'mtoggle');
    const text = el('span', 'mtoggle-text');
    const line = el('small', '');
    text.append(el('b', '', title), line);
    const input = el('input', 'switch');
    input.type = 'checkbox';
    input.setAttribute('role', 'switch');
    input.setAttribute('aria-label', title);
    input.addEventListener('change', () => onToggle());
    r.append(text, input);
    r.input = input;
    r.set = (on, words) => {
      input.checked = on;
      line.textContent = words;
      input.setAttribute('aria-description', words);
    };
    r.hidden = true;
    return r;
  }

  ownSwitch(onClick) {
    const b = button('mown-btn', '', onClick);
    b.drawn = '';
    b.set = (name, text, tone) => {
      const key = [name, text, tone].join('|');
      if (key === b.drawn) return;
      b.drawn = key;
      b.replaceChildren(icon(name, 18), el('span', '', text));
      b.dataset.tone = tone || '';
    };
    return b;
  }

  // ------------------------------------------------------------ opening and closing

  /** @param {boolean} [byKeys] opened with the keys or the controller: the focus ring shows */
  toggle(byKeys) {
    if (this.open) this.close();
    else this.show(byKeys);
  }

  show(byKeys = false) {
    if (this.open) return;
    this.open = true;
    this.closing = false;
    clearTimeout(this.hideTimer);
    this.root.hidden = false;
    this.root.classList.toggle('keys', !!byKeys);
    this.padNav.fresh = true;
    this.lastFocus = null;
    if (this.onOpenChange) this.onOpenChange(true);
    this.layout();
    // The next frame, so that it slides instead of jumping
    void this.root.offsetHeight;
    this.root.classList.add('open');
    this.resumeButton.focus({ preventScroll: true });
  }

  close() {
    if (!this.open) return;
    this.open = false;
    this.closing = true;
    this.closePopup(false);
    this.root.classList.remove('open');
    if (document.activeElement && this.root.contains(document.activeElement)) document.activeElement.blur();
    // Without a transition (a hidden tab, reduced motion) nothing would ever say it is gone
    clearTimeout(this.hideTimer);
    this.hideTimer = setTimeout(() => this.hidden(), 260);
  }

  hidden() {
    if (this.open || !this.closing) return;
    clearTimeout(this.hideTimer);
    this.closing = false;
    this.root.hidden = true;
    if (this.onOpenChange) this.onOpenChange(false);
  }

  // ------------------------------------------------------------ where things go

  layoutSoon() {
    if (this.layoutFrame || this.root.hidden) return;
    this.layoutFrame = requestAnimationFrame(() => {
      this.layoutFrame = 0;
      this.layout();
    });
  }

  /**
   * Wide (800 px and more): the panel at the right, top bar and dock in the width left of it.
   * Narrower: the panel takes the whole width between the top bar and the dock. A window too
   * low for that (a phone on its side) has all three below each other, and the menu scrolls:
   * nothing is ever out of reach.
   */
  layout() {
    if (this.root.hidden) return;
    const r = this.root;
    const W = r.clientWidth;
    const H = r.clientHeight;
    r.classList.remove('stacked');
    r.classList.toggle('narrow', W < 800);
    this.fitConnection();
    this.panel.style.top = '';
    this.panel.style.height = '';
    this.dockLines(W < 800 ? W - 52 : W - 68 - this.panel.offsetWidth);
    // The line about who makes this sits right above the dock, however many lines that has
    r.style.setProperty('--m-dock-height', this.dock.offsetHeight + 'px');

    let stacked = false;
    if (W < 800) {
      const top = this.top.offsetTop + this.top.offsetHeight + 12;
      // Room for the line about the picture between the panel and the dock
      const bottom = this.dock.offsetTop - 12 - (this.pictureLine.hidden ? 0 : this.pictureLine.offsetHeight + 6);
      if (bottom - top < 200) stacked = true;
      else {
        this.panel.style.top = top + 'px';
        this.panel.style.height = (bottom - top) + 'px';
      }
    } else if (this.top.offsetHeight + this.dock.offsetHeight + 44 > H) {
      // The top bar and the dock would run into each other
      stacked = true;
    }
    if (stacked) {
      r.classList.add('narrow', 'stacked');
      this.fitConnection();
      this.dockLines(W - 52);
    } else {
      r.scrollTop = 0;
    }
    if (this.popup) this.placePopup();
  }

  /** The dock on one line has thin lines between its parts; wrapped, it has none. */
  dockLines(room) {
    const has = this.sections.map((s) => s.some((g) => !g.hidden));
    let width = 0;
    let items = 0;
    for (const g of this.sections.flat()) {
      if (g.hidden) continue;
      width += g.offsetWidth;
      items++;
    }
    // A line goes before a part when one is shown before it
    const wanted = this.lines.map((_, i) => has[i + 1] && has.slice(0, i + 1).some(Boolean));
    const lines = wanted.filter(Boolean).length;
    const wrapped = width + lines * 3 + (items + lines - 1) * 6 > room + 0.5;
    this.lines.forEach((l, i) => {
      l.hidden = wrapped || !wanted[i];
    });
  }

  // ------------------------------------------------------------ keys and controller
  //
  // The focus moves along one chain: Back to game, the panel from top to bottom, the dock
  // from left to right. Leave is to the right of Back to game only, so that the way out
  // is never one key away by accident. Up and Left go back along the chain, Down and Right
  // on; Return presses; Escape or Circle closes an open list, otherwise the menu.

  onKey(e) {
    if (e.key === 'Escape') {
      e.preventDefault();
      e.stopPropagation();
      this.root.classList.add('keys');
      this.back();
      return;
    }
    if (e.key === 'Tab' || e.key === 'Enter') {
      this.root.classList.add('keys');
      return;
    }
    const dir = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' }[e.key];
    if (!dir || e.altKey || e.ctrlKey || e.metaKey) return;
    if (this.move(dir)) e.preventDefault();
  }

  /** The chain the keys move along, as it is shown right now. */
  chain() {
    const pick = (box) => Array.from(box.querySelectorAll('button, input:not([type="range"])'))
      .filter((n) => !n.disabled && n.tabIndex >= 0 && shown(n));
    return [this.resumeButton, ...pick(this.panel), ...pick(this.dock)];
  }

  focus(n) {
    if (!n) return;
    n.focus({ preventScroll: true });
    this.ensureVisible(n);
  }

  /** Scrolls the panel, or the whole menu where it scrolls, so that what just got the focus can be seen. */
  ensureVisible(n) {
    const s = this.root.classList.contains('stacked') ? this.root : this.scroller;
    if (!s.contains(n) || s.scrollHeight <= s.clientHeight) return;
    const sr = s.getBoundingClientRect();
    const nr = n.getBoundingClientRect();
    const top = nr.top - sr.top + s.scrollTop - 12;
    const bottom = nr.bottom - sr.top + s.scrollTop + 12;
    if (top < s.scrollTop) s.scrollTop = Math.max(0, top);
    else if (bottom > s.scrollTop + s.clientHeight) s.scrollTop = bottom - s.clientHeight;
  }

  /** @returns {boolean} whether the key did something here */
  move(dir) {
    this.root.classList.add('keys');
    const from = document.activeElement;
    // A list is open: up and down go through it
    if (this.popup) {
      const entries = Array.from(this.popup.el.querySelectorAll('.mentry:not(:disabled)'));
      if (!entries.length || (dir !== 'up' && dir !== 'down')) return true;
      const i = entries.indexOf(from);
      const next = i < 0 ? 0 : clamp(i + (dir === 'down' ? 1 : -1), 0, entries.length - 1);
      entries[next].focus({ preventScroll: true });
      return true;
    }
    if (!from || from === document.body || !this.root.contains(from) || !shown(from)) {
      this.focus(this.closest() || this.resumeButton);
      return true;
    }
    // Writing: left and right move in the text
    if (from === this.chatInput && (dir === 'left' || dir === 'right')) return false;
    // Fit, Zoom, Stretch (and Auto, Original, Smaller): left and right go from one to the next first
    if ((from.parentElement === this.segmented || from.parentElement === this.hostSeg) && (dir === 'left' || dir === 'right')) {
      const beside = dir === 'left' ? from.previousElementSibling : from.nextElementSibling;
      if (beside) {
        this.focus(beside);
        return true;
      }
    }
    if (from === this.resumeButton || from === this.leaveButton) {
      if (dir === 'right' && from === this.resumeButton) this.focus(this.leaveButton);
      else if (dir === 'left' && from === this.leaveButton) this.focus(this.resumeButton);
      else if (dir === 'down') this.focus(this.chain()[1]);
      return true;
    }
    const chain = this.chain();
    const i = chain.indexOf(from);
    if (i < 0) {
      this.focus(this.resumeButton);
      return true;
    }
    const next = chain[i + (dir === 'down' || dir === 'right' ? 1 : -1)];
    if (next) this.focus(next);
    return true;
  }

  /** What is closest to where the focus was last: where it goes when that went away. */
  closest() {
    const at = this.lastFocus;
    if (!at) return null;
    let best = null;
    let bestDistance = Infinity;
    for (const n of this.chain()) {
      const r = n.getBoundingClientRect();
      const d = (r.left + r.width / 2 - at.x) ** 2 + (r.top + r.height / 2 - at.y) ** 2;
      if (d < bestDistance) {
        best = n;
        bestDistance = d;
      }
    }
    return best;
  }

  /**
   * The focus was on something that went away (a button that hid when it was pressed, a
   * player who left): it goes to whatever is closest, once the menu has caught up.
   */
  recoverSoon() {
    if (!this.open) return;
    clearTimeout(this.recoverTimer);
    this.recoverTimer = setTimeout(() => {
      if (!this.open || this.popup || !this.lastFocus) return;
      const a = document.activeElement;
      const lost = !a || a === document.body || (this.root.contains(a) && !shown(a));
      if (lost) this.focus(this.closest() || this.resumeButton);
    }, 50);
  }

  /** Escape or Circle: closes an open list, otherwise the menu. */
  back() {
    if (this.popup) this.closePopup(true, true);
    else this.close();
  }

  /** Cross: presses what has the focus. */
  activate() {
    this.root.classList.add('keys');
    const a = document.activeElement;
    if (!a || !this.root.contains(a)) this.focus(this.resumeButton);
    else if (a.tagName === 'BUTTON' && !a.disabled) a.click();
  }

  /**
   * The controller while the menu is open: the D-pad or the left stick move (and repeat
   * while held), Cross presses, Circle goes back. What is held when the menu opens does nothing.
   * @param {number} buttons @param {number} lx @param {number} ly
   */
  padInput(buttons, lx, ly) {
    const nav = this.padNav;
    const now = performance.now();
    // As the app's controller in its menus: the stick counts from far out, a held direction
    // repeats after 250 ms every 80 ms, at most 50 times, and Options closes the menu
    const far = 30000;
    let dir = '';
    if ((buttons & BTN.DpadUp) || ly < -far) dir = 'up';
    else if ((buttons & BTN.DpadDown) || ly > far) dir = 'down';
    else if ((buttons & BTN.DpadLeft) || lx < -far) dir = 'left';
    else if ((buttons & BTN.DpadRight) || lx > far) dir = 'right';
    const pressed = buttons & ~nav.prev;
    nav.prev = buttons;
    if (nav.fresh) {
      nav.fresh = false;
      nav.dir = dir;
      nav.next = now + 400;
      return;
    }
    if (!dir) nav.dir = '';
    else if (dir !== nav.dir) {
      nav.dir = dir;
      nav.next = now + 250;
      nav.repeats = 0;
      this.move(dir);
    } else if (now >= nav.next && (nav.repeats || 0) < 50) {
      nav.next = now + 80;
      nav.repeats = (nav.repeats || 0) + 1;
      this.move(dir);
    }
    if (pressed & BTN.Cross) this.activate();
    if (pressed & BTN.Circle) {
      this.root.classList.add('keys');
      this.back();
    }
    if (pressed & BTN.Options) this.close();
  }

  // ------------------------------------------------------------ lists

  /**
   * Opens a list next to `owner` where there is room: "below" it (lined up with its
   * right edge, above where there is no room below), "above" it, or "beside" it (to the
   * right if that fits, else to the left, else below). It always stays inside.
   */
  openMenu(owner, where, fill, extra = {}) {
    const again = !!this.popup && this.popup.owner === owner;
    this.closePopup(again);
    if (again) return;
    const m = el('div', 'mmenu');
    m.setAttribute('role', 'menu');
    this.popup = { el: m, owner, where, fill, ...extra };
    fill(m);
    this.root.append(m);
    owner.classList.add('menu-open');
    if (owner.hasAttribute('aria-expanded')) owner.setAttribute('aria-expanded', 'true');
    this.placePopup();
    const first = m.querySelector('.mentry:not(:disabled)');
    if (first) first.focus({ preventScroll: true });
  }

  placePopup() {
    const p = this.popup;
    if (!p) return;
    const m = p.el;
    const r = this.root.getBoundingClientRect();
    const a = p.owner.getBoundingClientRect();
    const W = r.width;
    const H = r.height;
    const w = m.offsetWidth;
    const h = m.offsetHeight;
    const ax = a.left - r.left;
    const ay = a.top - r.top;
    let x;
    let y;
    if (p.where === 'beside') {
      y = ay;
      if (ax + a.width + 8 + w <= W - 8) x = ax + a.width + 8;
      else if (ax - 8 - w >= 8) x = ax - 8 - w;
      else {
        x = ax + (a.width - w) / 2;
        y = ay + a.height + 6;
      }
    } else {
      x = ax + a.width - w;
      y = ay + a.height + 6;
      if (p.where === 'above' || (y + h > H - 8 && ay - 6 - h >= 8)) y = ay - 6 - h;
    }
    // A menu that scrolls (stacked) carries the list along with what it belongs to
    const scrolled = this.root.scrollTop;
    m.style.left = Math.round(clamp(x, 8, W - w - 8)) + 'px';
    m.style.top = Math.round(clamp(y, 8, H - h - 8) + scrolled) + 'px';
  }

  /** Draws an open list again, with the focus where it was. */
  refreshPopup() {
    const p = this.popup;
    if (!p) return;
    const before = Array.from(p.el.querySelectorAll('.mentry')).indexOf(document.activeElement);
    p.el.replaceChildren();
    p.fill(p.el);
    this.placePopup();
    const entries = p.el.querySelectorAll('.mentry');
    if (before >= 0 && entries.length) entries[Math.min(before, entries.length - 1)].focus({ preventScroll: true });
  }

  /**
   * @param {boolean} refocus the focus goes back to the list's button
   * @param {boolean} [ring] with the focus ring (Escape, Circle)
   */
  closePopup(refocus, ring = false) {
    const p = this.popup;
    if (!p) return;
    this.popup = null;
    const hadFocus = p.el.contains(document.activeElement);
    p.el.remove();
    p.owner.classList.remove('menu-open');
    if (p.owner.hasAttribute('aria-expanded')) p.owner.setAttribute('aria-expanded', 'false');
    if (ring) this.root.classList.add('keys');
    if ((refocus || hadFocus) && this.open && p.owner.isConnected && !p.owner.disabled) {
      p.owner.focus({ preventScroll: true });
    }
  }

  /** A line of a list: an icon, the text, a tick for the one that is chosen. */
  entry(m, { icon: name, text, chosen, radio, danger, onClick }) {
    const b = button('mentry' + (chosen ? ' chosen' : '') + (danger ? ' danger' : ''), '', () => {
      this.closePopup(true);
      onClick();
    });
    b.setAttribute('role', radio ? 'menuitemradio' : 'menuitem');
    if (radio) b.setAttribute('aria-checked', chosen ? 'true' : 'false');
    if (name) b.append(icon(name, 17));
    b.append(el('span', 'mentry-text', text));
    if (chosen) b.append(icon('check', 15, 'mentry-tick'));
    // Like the app's lists: what the pointer is on is the current line, for the keys too
    b.addEventListener('pointermove', () => {
      if (document.activeElement !== b) b.focus({ preventScroll: true });
    });
    m.append(b);
    return b;
  }

  menuLine(m) {
    m.append(el('div', 'mmenu-line'));
  }

  /** What can be done with one player: for a guest, only hearing them or not. */
  playerMenu(m, slot) {
    const p = this.players.find((x) => x.slot === slot);
    if (!p) return;
    const name = nameOf(p);
    const head = el('div', 'mmenu-head');
    const text = el('div', 'mmenu-who');
    // The app's line under the name, in the app's order of checks
    const noPad = p.controller === 0 ? ' · no controller connected' : '';
    let state;
    if (p.eachOwn && p.host) state = 'Host · player 1';
    else if (p.host) state = 'Host';
    else if (p.eachOwn) {
      state = p.player > 0 ? (p.mayControl ? `Player ${p.player}` : `Player ${p.player} · watching`)
        : 'Watching · no controller of their own free';
    } else if (p.onlyHost) state = 'Watching · only the host plays';
    else if (p.web) state = p.canControl ? 'From a web browser · plays along' + noPad : 'From a web browser · watching';
    else state = p.canControl ? 'Plays along' + noPad : 'Watching';
    text.append(el('div', 'mmenu-name', name), el('div', 'mmenu-state', state));
    head.append(face('mmenu-face', p), text);
    m.append(head);
    this.entry(m, {
      icon: p.mutedHere ? 'speaker' : 'speaker-off',
      text: p.mutedHere ? `Hear ${name} again` : `Mute ${name} for me`,
      onClick: () => this.h.onMutePlayer(slot, !p.mutedHere),
    });
  }

  openPlayerMenu(slot) {
    const t = this.tiles.get(slot);
    if (t) this.openMenu(t.tile, 'beside', (m) => this.playerMenu(m, slot), { kind: 'player', slot });
  }

  /**
   * The controller, as the app's Controller list: how strongly it rumbles, Controllers…, Keyboard &
   * mouse…; and what only a browser has: the controls on the screen, a DualSense opened directly.
   */
  controllerMenu(m) {
    const c = this.controller;
    if (c.note) {
      m.append(el('div', 'mmenu-note', c.note));
      this.menuLine(m);
    }
    this.entry(m, { icon: 'touch', text: 'Controls on the screen', chosen: c.touch, onClick: () => this.h.onTouch() });
    this.menuLine(m);
    for (const [level, label] of RUMBLE) {
      this.entry(m, { text: label, radio: true, chosen: Number(c.rumble) === level, onClick: () => this.h.onRumble(level) });
    }
    this.menuLine(m);
    if (c.dualsense) {
      this.entry(m, { icon: 'gamepad', text: 'DualSense…', chosen: c.dualsenseOn, onClick: () => this.h.onDualSense() });
    }
    this.entry(m, { icon: 'gamepad', text: 'Controllers…', onClick: () => this.h.onControllers() });
    this.entry(m, { icon: 'keyboard', text: 'Keyboard & mouse…', onClick: () => this.h.onKeys() });
  }

  /** Quality: as the browser shows the picture, or HQ + spatial. */
  qualityMenu(m) {
    const { value, supported } = this.quality;
    this.entry(m, { text: QUALITY_NAMES.default, radio: true, chosen: value !== 'spatial', onClick: () => this.h.onQuality('default') });
    if (supported) {
      this.entry(m, { text: QUALITY_NAMES.spatial, radio: true, chosen: value === 'spatial', onClick: () => this.h.onQuality('spatial') });
    }
    this.menuLine(m);
    m.append(el('div', 'mmenu-note', supported
      ? 'HQ + spatial makes the picture sharper where it is shown larger than it comes (AMD FidelityFX Super Resolution, on this device\'s graphics chip). It costs a little power. Off by default.'
      : 'HQ + spatial needs WebGL 2, which this browser does not have.'));
  }

  /**
   * The Quality button: what is chosen, and whether this browser shows the picture at all.
   * @param {'default'|'spatial'} value
   */
  setQuality(value, supported, hasPicture) {
    this.quality = { value: supported && value === 'spatial' ? 'spatial' : 'default', supported };
    this.qualityButton.hidden = !hasPicture;
    this.qualityButton.label.textContent = QUALITY_NAMES[this.quality.value];
    this.layoutSoon();
  }

  /** What is shown on the game picture: the saved arrangements, arranging, the options. */
  overlaysMenu(m) {
    const { names, active } = this.presets;
    names.forEach((name, i) => {
      this.entry(m, { text: name, radio: true, chosen: i === active, onClick: () => this.h.onPreset(i) });
    });
    if (names.length) this.menuLine(m);
    this.entry(m, { icon: 'layers', text: 'Arrange', onClick: () => this.h.onArrange() });
    this.entry(m, { icon: 'sliders', text: 'Options…', onClick: () => this.h.onOptions() });
    // What a guest finds beside this in the app's dock, and a browser cannot do
    this.menuLine(m);
    m.append(el('div', 'mmenu-note', 'Going live, stream scenes and alerts, the other quality presets and the display settings are in the app only.'));
  }

  // ------------------------------------------------------------ the chat

  send() {
    const text = this.chatInput.value;
    if (!text.trim()) return;
    if (this.h.onSend(text)) {
      this.chatInput.value = '';
      this.sendButton.disabled = true;
    }
  }

  chatLine(m) {
    const line = el('div', 'mchat-line');
    const name = el('b', '', m.name || `Player ${m.slot + 1}`);
    name.style.color = SLOT_COLORS[m.slot % SLOT_COLORS.length];
    line.append(name, '  ');
    if (m.text) appendMessage(line, m.text, this.players.map((p) => p.name).filter(Boolean));
    else if (m.embed) {
      const a = el('a', '', m.embed.title || m.embed.url);
      a.href = m.embed.url;
      a.target = '_blank';
      a.rel = 'noopener noreferrer';
      line.append(a);
    }
    return line;
  }

  /** @param {{slot: number, name: string, text: string, embed: object|null}} m */
  addChat(m) {
    this.messages.push(m);
    const line = this.chatLine(m);
    m.line = line;
    // One's own on its way: dimmed until the host has it, as in the app
    if (m.pending) {
      line.classList.add('pending');
      this.pendingLines.set(m.id, { line, m });
    }
    this.chatLines.append(line);
    while (this.messages.length > 30) {
      this.messages.shift();
      this.chatLines.firstElementChild.remove();
    }
    this.chatEmpty.hidden = true;
  }

  /** One's own message arrived (it shows anew, as everybody's), or the host never answered. */
  chatSettled(id, failed) {
    const p = this.pendingLines.get(id);
    if (!p) return;
    this.pendingLines.delete(id);
    if (failed) {
      p.line.classList.remove('pending');
      p.line.append(el('span', 'mchat-failed', ' · not sent'));
      return;
    }
    const i = this.messages.indexOf(p.m);
    if (i >= 0) this.messages.splice(i, 1);
    p.line.remove();
    this.chatEmpty.hidden = this.messages.length > 0;
  }

  /** A message its writer deleted for everybody (the host's number): "Message deleted" in its place. */
  chatDeleted(seq) {
    const m = this.messages.find((x) => x.seq === seq);
    if (!m || !m.line) return;
    const name = m.line.querySelector('b');
    m.line.replaceChildren(...(name ? [name, '  '] : []), el('i', 'mchat-gone', 'Message deleted'));
  }

  clearChat() {
    this.pendingLines.clear();
    this.messages = [];
    this.chatLines.replaceChildren();
    this.chatEmpty.hidden = false;
  }

  /** What is new from friends (a pink number), or friends online (a green dot), as on the start page's button. */
  setFriends(news, online, tip) {
    this.friendsBadge.hidden = news <= 0 && online <= 0;
    this.friendsBadge.classList.toggle('dot', news <= 0);
    this.friendsBadge.textContent = news > 0 ? (news > 99 ? '99+' : String(news)) : '';
    this.friendsButton.title = tip;
    this.friendsButton.setAttribute('aria-label', tip);
  }

  /** New messages in the chat: how many, or "@" when one of them names this player (PlayTogetherBar). */
  /**
   * The emote picker: shown in a session with others; {owned, packId, soundsOn, holdName, controller}.
   * @param {boolean} shown
   * @param {object} [state]
   */
  /** "Save clip": there while clips are on, waiting while one is being kept. */
  /** @param {string} words how much a clip has ("30 seconds") @param {string} key the key that saves one, as it is written, or '' */
  setClips(shown, saving, words, key) {
    this.clipButton.disabled = saving;
    this.clipButton.title = `Keeps the last ${words}. ${key ? `${key}, or hold` : 'Or hold'} Create and press R3`;
    if (this.clipButton.hidden === !shown) return;
    this.clipButton.hidden = !shown;
    this.layout();
  }

  setEmotes(shown, state = {}) {
    this.emotePicker.el.hidden = !shown;
    if (shown) this.emotePicker.update(state);
  }

  setUnread(count, mention = false) {
    this.unreadPill.hidden = count <= 0;
    this.unreadPill.textContent = mention ? '@' : count > 99 ? '99+' : String(count);
    this.unreadPill.classList.toggle('mention', mention && count > 0);
  }

  // ------------------------------------------------------------ what it shows

  /**
   * The connection line.
   * @param {{connected: boolean, reconnecting: string, where: string, mbps: string, loss: number, dropped: number}} c
   */
  setConnection(c) {
    this.dot.classList.toggle('waiting', !!c.reconnecting || !c.connected);
    this.where.textContent = c.reconnecting ? c.reconnecting
      : c.connected ? `Playing at ${c.where}` : `Joining ${c.where}…`;
    this.where.title = this.where.textContent;
    this.chipRate.hidden = !c.connected;
    this.chipLoss.hidden = !c.connected;
    this.chipDropped.hidden = !c.connected || !(c.dropped > 0);
    this.chipRate.textContent = `${c.mbps} Mbps`;
    this.chipLoss.textContent = `${c.loss.toFixed(1)} % loss`;
    this.chipLoss.classList.toggle('bad', c.loss >= 1);
    this.chipDropped.textContent = `${c.dropped} dropped`;
    if (this.open) this.fitConnection();
  }

  /**
   * A narrow window (a phone) has no room for the connection's numbers beside where one
   * plays: the numbers go, last first, rather than the words.
   */
  /** As the app: the numbers stay, and where the line is too narrow its words end in "…" (CSS). */
  fitConnection() {
    for (const c of [this.chipDropped, this.chipLoss, this.chipRate]) c.classList.remove('squeezed');
  }

  /**
   * One's own switches.
   * @param {object} v {voice, voiceOn, micMuted, micStarting, deafened, cam, camOn, camStarting, camSize, pictureOff, pictureSwitch, noStreams}
   */
  setVoice(v) {
    this.voice = v;
    this.voiceButton.hidden = !v.voice || v.voiceOn;
    this.micButton.hidden = !v.voiceOn;
    this.soundButton.hidden = !v.voiceOn;
    this.leaveVoiceButton.hidden = !v.voiceOn;
    this.camButton.hidden = !v.cam;
    this.voiceButton.set('headphones', 'Join voice chat', '');
    this.micButton.set(v.micMuted ? 'mic-off' : 'mic', v.micStarting ? 'Starting…' : v.micMuted ? 'Mic muted' : 'Mic on', v.micMuted ? 'bad' : '');
    this.soundButton.set(v.deafened ? 'speaker-off' : 'headphones', v.deafened ? 'Voices off' : 'Voices on', v.deafened ? 'bad' : '');
    this.camButton.set('camera', v.camOn ? 'Webcam on' : v.camStarting ? 'Starting…' : 'Webcam off', v.camOn ? 'good' : '');
    this.leaveVoiceButton.set('leave', 'Leave voice', 'dim');
    // The app's switch "Mouse and keyboard" (a click on the picture catches the mouse here, Esc lets it go)
    this.keyMouseRow.hidden = !v.keyMouse;
    this.keyMouseRow.set(!!v.keyMouseOn, v.keyMouseOn ? `They go to the game: click the picture. Esc or ${this.menuKey || 'Ctrl+O'} lets go.`
      : 'The host lets you play with them too');
    // The app's switch "Control the computer"
    this.desktopRow.hidden = !v.desktop;
    this.desktopRow.set(!!v.desktopOn, v.desktopOn ? `Your pointer and keys go to the host's computer. ${this.menuKey || 'Ctrl+O'} brings the menu.`
      : 'The host lets you use their computer: your pointer and keys go there');
    // The app's switch "Picture and sound"
    this.pictureRow.hidden = !v.pictureSwitch;
    this.pictureRow.set(!v.pictureOff, v.pictureOff ? 'Controller only: your controller plays along, rumble too'
      : 'The game on this computer too, as the host sends it');
    this.voiceSettings.hidden = !v.voice && !v.cam;
    this.layoutSoon();
    this.recoverSoon();
  }

  /** What we know of who the host is, in words (hostproof.js hostCheckText). */
  setHostCheck(text) {
    this.hostCheck.textContent = text;
  }

  /**
   * Everybody, as tiles: by place, so that a tile stays (and keeps the focus) while its
   * player's state changes.
   * @param {object[]} players each {slot, name, you, web, host, canControl, inControl, muted, silenced, mutedHere, voice, camera, live, noStreams, avatarUrl}
   */
  setPlayers(players) {
    this.players = players;
    const tiles = new Map();
    const nodes = [];
    for (const p of players) {
      const t = this.tiles.get(p.slot) || this.makeTile(p.slot);
      this.fillTile(t, p);
      tiles.set(p.slot, t);
      nodes.push(t.tile);
    }
    this.tiles = tiles;
    const now = Array.from(this.grid.children);
    if (nodes.length !== now.length || nodes.some((n, i) => n !== now[i])) {
      const had = this.grid.contains(document.activeElement) ? document.activeElement : null;
      this.grid.replaceChildren(...nodes);
      if (had && had.isConnected && !had.disabled) had.focus({ preventScroll: true });
    }
    this.playersBox.hidden = players.length === 0;
    this.playersLabel.textContent = players.length > 1 ? 'Players · click one for more' : 'Players';

    // The line under the room's name: who hosts, how many are here
    const host = players.find((p) => p.host);
    const parts = [];
    if (host && host.name) parts.push(`Hosted by ${host.name}`);
    parts.push(players.length === 1 ? '1 player' : `${players.length} players`);
    this.roomLine.textContent = players.length ? parts.join(' · ') : '';

    this.setTalking(this.talking);
    // A player's menu stays open while their state changes, and goes when they leave
    const p = this.popup;
    if (p && p.kind === 'player') {
      const t = this.tiles.get(p.slot);
      if (!t || t.you) this.closePopup(false);
      else {
        p.owner = t.tile;
        t.tile.classList.add('menu-open');
        this.refreshPopup();
      }
    }
    this.layoutSoon();
    this.recoverSoon();
  }

  makeTile(slot) {
    const tile = button('ptile');
    const t = { tile, cam: null, bars: null, quiet: null, you: false };
    tile.addEventListener('click', () => {
      if (!t.you) this.openPlayerMenu(slot);
    });
    return t;
  }

  /** A player: their webcam, picture or initial, their name and what they do. */
  fillTile(t, p) {
    const tile = t.tile;
    const muted = !!(p.muted || p.silenced);
    t.you = !!p.you;
    // One's own tile has nothing to choose
    tile.disabled = t.you;
    tile.classList.toggle('control', !!p.inControl);
    tile.setAttribute('aria-label', nameOf(p) + (t.you ? ' (you)' : ''));
    if (!t.you) {
      tile.setAttribute('aria-haspopup', 'menu');
      tile.setAttribute('aria-description', 'Click for more');
    } else {
      tile.removeAttribute('aria-haspopup');
      tile.removeAttribute('aria-description');
    }

    const parts = [face('ptile-face', p)];
    t.cam = null;
    if (p.camera) {
      t.cam = el('img', 'ptile-cam');
      t.cam.alt = '';
      const url = this.camUrls.get(p.slot);
      if (url) t.cam.src = url;
      parts.push(t.cam);
    }
    // Live right now, host, from a browser, only watching
    const tags = el('div', 'ptile-tags');
    if (p.player > 0) tags.append(el('span', 'ptag player', `P${p.player}`));
    if (p.keyMouse) tags.append(el('span', 'ptag keymouse', 'M+K'));
    if (p.live) tags.append(el('span', 'ptag live', 'LIVE'));
    if (p.host) tags.append(el('span', 'ptag host', 'HOST'));
    if (p.runsQueue) {
      const queue = el('span', 'ptag queue', 'QUEUE');
      queue.title = 'Runs the viewer queue';
      tags.append(queue);
    }
    if (p.supporter) {
      const heart = el('span', 'ptag supporter', '♥');
      heart.title = 'Supports the project';
      tags.append(heart);
    }
    if (p.web) tags.append(el('span', 'ptag web', 'WEB'));
    if (!p.canControl) tags.append(el('span', 'ptag watching', 'WATCHING'));
    parts.push(tags);
    // Name and state along the bottom
    const foot = el('div', 'ptile-foot');
    foot.append(el('span', 'ptile-name', nameOf(p) + (t.you ? ' (you)' : '')));
    // Plays along, or only watches (the host always plays); faint while no controller is connected
    if (!p.host) {
      const noPad = p.canControl && p.controller === 0;
      const sign = icon(p.canControl ? 'gamepad' : 'eye', 14, p.canControl ? 'plays' + (noPad ? ' nopad' : '') : 'watches');
      if (noPad) {
        sign.removeAttribute('aria-hidden');
        sign.setAttribute('role', 'img');
        sign.setAttribute('aria-label', 'No controller connected');
        const title = document.createElementNS('http://www.w3.org/2000/svg', 'title');
        title.textContent = 'No controller connected';
        sign.prepend(title);
      }
      foot.append(sign);
    }
    if (muted || p.mutedHere) foot.append(el('span', 'ptile-muted', p.mutedHere && !muted ? 'MUTED HERE' : 'MUTED'));
    t.bars = null;
    t.quiet = null;
    if (p.voice && !muted && !p.mutedHere) {
      t.bars = el('span', 'ptile-bars');
      t.bars.append(el('i'), el('i'), el('i'));
      // In voice chat, quiet
      t.quiet = el('span', 'ptile-quiet');
      foot.append(t.bars, t.quiet);
    }
    parts.push(foot);
    tile.replaceChildren(...parts);
  }

  /** @param {Set<number>} talking */
  /**
   * Who plays when one plays at a time (turns.js whoPlays()), or null: nothing to say.
   * Called again while a turn's clock runs; only what changed is drawn again.
   */
  setWhoPlays(w) {
    const key = JSON.stringify(w && { ...w, passTo: (w.passTo || []).map((p) => [p.slot, p.name, p.avatarUrl || '']) });
    if (key === this.whoKey) return;
    const layout = !!this.whoKey !== !!key || !w || !this.lastWho || this.lastWho.one !== w.one
      || (this.lastWho.passTo || []).length !== (w.passTo || []).length || this.lastWho.endTurn !== w.endTurn;
    this.whoKey = key;
    this.lastWho = w;
    this.whoBox.hidden = !w;
    if (!w) {
      if (layout) this.layoutSoon();
      return;
    }
    for (const n of Array.from(this.whoBox.children).slice(0, 3)) n.hidden = !w.one;
    this.whoTitle.textContent = w.title || '';
    this.whoTitle.classList.toggle('yours', !!w.youHold);
    this.whoClock.textContent = w.clock || '';
    this.whoClock.hidden = !w.clock;
    this.whoClock.className = 'mwho-clock' + (w.tone ? ' ' + w.tone : '');
    this.whoHint.textContent = w.hint || '';
    this.whoHint.hidden = !w.one || !w.hint;
    this.whoEnd.hidden = !w.endTurn;
    const chips = (w.passTo || []).map((p) => {
      const chip = button('mwho-chip', '', () => this.h.onPassControl(p.slot));
      chip.append(face('mwho-face', p), el('span', '', nameOf(p) + (p.host ? ' (host)' : '')));
      chip.setAttribute('aria-label', `Hand the controller to ${nameOf(p)}`);
      return chip;
    });
    this.whoPass.replaceChildren(...chips);
    this.whoPass.hidden = chips.length === 0;
    this.whoNote.hidden = !w.noSystem;
    if (layout) this.layoutSoon();
  }

  setTalking(talking) {
    this.talking = talking;
    for (const [slot, t] of this.tiles) {
      const on = talking.has(slot);
      t.tile.classList.toggle('talking', on);
      if (t.bars) {
        t.bars.hidden = !on;
        t.quiet.hidden = on;
      }
    }
  }

  setCamFrame(slot, url) {
    if (url) this.camUrls.set(slot, url);
    else this.camUrls.delete(slot);
    const t = this.tiles.get(slot);
    if (t && t.cam && url) t.cam.src = url;
  }

  /** @param {number} volume 0..100 @param {number} voices 0..100 */
  setSound(volume, voices, hasSound) {
    this.hasSound = hasSound;
    this.soundGroup.hidden = !hasSound;
    this.volume.set(volume);
    this.volumeText.textContent = Math.round(volume) + ' %';
    this.layoutSoon();
  }

  /**
   * What the room's music is now, as the app's room panel shows it (NowPlaying.qml): the cover on
   * a wash of its colours, title, artist and album, how far it is, and the controls where the
   * host lets guests use them.
   */
  buildMusicNow(h) {
    const box = el('div', 'mnow');
    box.hidden = true;
    this.musicNow = box;
    this.musicWash = el('div', 'mnow-wash');
    const head = el('div', 'mnow-head');
    this.musicCover = el('div', 'mnow-cover');
    const text = el('div', 'mnow-text');
    const kicker = el('div', 'mnow-kicker');
    this.musicKicker = el('span', '', 'Now playing');
    this.musicCount = el('span', 'mnow-count');
    const bars = el('span', 'mnow-bars');
    for (let i = 0; i < 4; i++) bars.append(el('i'));
    kicker.append(this.musicKicker, this.musicCount, bars);
    this.musicTitle = el('div', 'mnow-title');
    this.musicLine = el('div', 'mnow-line');
    text.append(kicker, this.musicTitle, this.musicLine);
    head.append(this.musicCover, text);
    // How far the track is; where the host lets guests, they move it along
    this.musicProgress = el('div', 'mnow-progress');
    this.musicTrackBar = el('div', 'mnow-bar');
    this.musicFill = el('div', 'mnow-fill');
    this.musicKnob = el('div', 'mnow-knob');
    this.musicTrackBar.append(this.musicFill, this.musicKnob);
    const times = el('div', 'mnow-times');
    this.musicAt = el('span');
    this.musicLength = el('span');
    times.append(this.musicAt, this.musicLength);
    this.musicProgress.append(this.musicTrackBar, times);
    const seekAt = (event) => {
      const r = this.musicTrackBar.getBoundingClientRect();
      return Math.max(0, Math.min(1, (event.clientX - r.left) / Math.max(1, r.width)));
    };
    this.musicTrackBar.addEventListener('pointerdown', (event) => {
      if (!this.musicCanControl || !this.musicState || !this.musicState.durationMs) return;
      this.musicTrackBar.setPointerCapture(event.pointerId);
      this.musicDragging = seekAt(event);
      this.drawMusicTime();
    });
    this.musicTrackBar.addEventListener('pointermove', (event) => {
      if (this.musicDragging === null) return;
      this.musicDragging = seekAt(event);
      this.drawMusicTime();
    });
    const release = (event, go) => {
      if (this.musicDragging === null) return;
      const at = seekAt(event);
      this.musicDragging = null;
      if (go && this.musicState) h.onMusicSeek(at * this.musicState.durationMs);
      this.drawMusicTime();
    };
    this.musicTrackBar.addEventListener('pointerup', (event) => release(event, true));
    this.musicTrackBar.addEventListener('pointercancel', (event) => release(event, false));
    this.musicDragging = null;
    // The controls, where the host lets guests
    this.musicControls = el('div', 'mnow-controls');
    this.musicPrev = button('mnow-small', '', () => h.onMusicPrevious());
    this.musicPrev.setAttribute('aria-label', 'Previous');
    this.musicPrev.append(icon('skip-back', 15));
    this.musicPlay = button('mnow-play', '', () => h.onMusicToggle());
    this.musicNext = button('mnow-small', '', () => h.onMusicNext());
    this.musicNext.setAttribute('aria-label', 'Next');
    this.musicNext.append(icon('skip', 15));
    this.musicControls.append(this.musicPrev, this.musicPlay, this.musicNext);
    // What comes next, and choosing from it where the host lets us
    this.musicHead = head;
    this.musicUpNext = el('div', 'mnow-next');
    const nextHead = el('div', 'mnow-next-head');
    this.musicNextAll = button('mnow-next-all', '', () => {
      this.musicShowAll = !this.musicShowAll;
      if (this.musicState) this.drawUpNext(this.musicState);
    });
    nextHead.append(el('span', '', 'Up next'), this.musicNextAll);
    this.musicNextList = el('div', 'mnow-next-list');
    this.musicUpNext.append(nextHead, this.musicNextList);
    this.musicShowAll = false;
    this.musicChoose = (index, next) => h.onMusicChoose(index, next);
    // The host's Spotify Jam
    this.musicJam = el('div', 'mnow-jam');
    const jamDot = el('span', 'mnow-jam-dot');
    jamDot.append(icon('music', 14));
    const jamText = el('div', 'mnow-jam-text');
    jamText.append(el('b', '', 'Spotify Jam'), el('span', '', 'Listen along in Spotify, on your own account'));
    this.musicJamButton = button('mpill', '', () => {
      if (this.musicState && this.musicState.jam) window.open(this.musicState.jam, '_blank', 'noopener');
    });
    this.musicJamButton.append(icon('link', 15), el('span', '', 'Join the Jam'));
    this.musicJam.append(jamDot, jamText, this.musicJamButton);
    box.append(this.musicWash, head, this.musicProgress, this.musicControls, this.musicUpNext, this.musicJam);
    this.musicState = null;
    this.musicCanControl = false;
    this.musicTimer = 0;
  }

  /**
   * @param {?object} m what plays (proto.js readMusicNow, with `at`: when its position was, in
   *   performance.now() ms, and `coverUrl`), or null for none
   * @param {boolean} canControl the host lets guests play, pause, skip and seek
   */
  setMusicNow(m, canControl) {
    const box = this.musicNow;
    const shown = !!m && (m.kind > 0 || !!m.jam);
    box.hidden = !shown;
    this.musicState = shown ? m : null;
    this.musicCanControl = shown && !!canControl && m.kind === 2;
    clearInterval(this.musicTimer);
    this.musicTimer = 0;
    if (!shown) return;
    const cover = m.coverUrl || '';
    if (box.dataset.cover !== cover) {
      box.dataset.cover = cover;
      this.musicWash.style.backgroundImage = cover ? `url("${cover}")` : '';
      this.musicCover.replaceChildren();
      if (cover) {
        const img = el('img');
        img.src = cover;
        img.alt = '';
        this.musicCover.append(img);
      } else {
        this.musicCover.append(icon('music', 22));
      }
    }
    box.classList.toggle('no-cover', !cover);
    box.classList.toggle('playing', !!m.playing);
    const files = m.kind === 2;
    this.musicKicker.textContent = (files ? 'Now playing' : 'Music from a program') + (m.djName ? ` · ${m.djName}` : '');
    this.musicCount.textContent = files && m.count > 1 ? `${m.index} of ${m.count}` : '';
    this.musicTitle.textContent = m.title || 'Music';
    this.musicLine.textContent = files ? [m.artist, m.album].filter((t) => t).join(' · ')
      : m.djName ? `The sound of a program on ${m.djName}'s computer` : "The sound of a program on the host's computer";
    this.musicLine.hidden = !this.musicLine.textContent;
    this.musicProgress.hidden = !files || !m.durationMs;
    this.musicProgress.classList.toggle('seekable', this.musicCanControl);
    this.musicControls.hidden = !this.musicCanControl;
    this.musicPlay.replaceChildren(icon(m.playing ? 'pause' : 'play', 18));
    this.musicPlay.setAttribute('aria-label', m.playing ? 'Pause' : 'Play');
    // Only the jam: no song of the room's own
    this.musicHead.hidden = !m.kind;
    if (!m.kind) {
      this.musicProgress.hidden = true;
      this.musicControls.hidden = true;
    }
    this.drawUpNext(m);
    this.musicJam.hidden = !m.jam;
    this.drawMusicTime();
    if (files && m.playing && m.durationMs) this.musicTimer = setInterval(() => this.drawMusicTime(), 250);
  }

  /** Up next: three, or all; Play next and Play now where we may choose. */
  drawUpNext(m) {
    const list = m.upNext || [];
    this.musicUpNext.hidden = !list.length;
    if (!list.length) return;
    this.musicNextAll.hidden = list.length <= 3;
    this.musicNextAll.textContent = this.musicShowAll ? 'Fewer' : `All ${list.length}`;
    this.musicNextList.classList.toggle('all', this.musicShowAll);
    const rows = (this.musicShowAll ? list : list.slice(0, 3)).map((e) => {
      const row = el('div', 'mnow-next-row');
      const text = el('span', 'mnow-next-title', e.title + (e.artist ? '  ·  ' + e.artist : ''));
      row.append(el('span', 'mnow-next-no', String(e.index + 1)), text, el('span', 'mnow-next-len', e.durationMs ? musicTime(e.durationMs) : ''));
      if (m.mayChoose) {
        const later = button('mnow-small', '', () => this.musicChoose(e.index, true));
        later.setAttribute('aria-label', 'Play next');
        later.title = 'Play next';
        later.append(icon('skip', 13));
        const now = button('mnow-small', '', () => this.musicChoose(e.index, false));
        now.setAttribute('aria-label', 'Play now');
        now.title = 'Play now';
        now.append(icon('play', 13));
        row.append(later, now);
      }
      return row;
    });
    this.musicNextList.replaceChildren(...rows);
  }

  /** Where the track is: counted on from what the host said while it plays. */
  musicPosition() {
    const m = this.musicState;
    if (!m) return 0;
    const at = m.positionMs + (m.playing ? Math.max(0, performance.now() - m.at) : 0);
    return m.durationMs ? Math.min(m.durationMs, at) : at;
  }

  drawMusicTime() {
    const m = this.musicState;
    if (!m || !m.durationMs) return;
    const pos = this.musicDragging !== null ? this.musicDragging * m.durationMs : this.musicPosition();
    const part = Math.max(0, Math.min(1, pos / m.durationMs));
    this.musicFill.style.width = (part * 100).toFixed(2) + '%';
    this.musicKnob.style.left = (part * 100).toFixed(2) + '%';
    this.musicAt.textContent = musicTime(pos);
    this.musicLength.textContent = musicTime(m.durationMs);
  }

  /**
   * The dock's Music.
   * @param {boolean} shown the host shares music, and this browser plays sound
   * @param {boolean} on this player hears it (not switched off here, and a volume above 0)
   */
  setMusic(shown, on, mayPlay = false) {
    const b = this.musicButton;
    const was = !b.hidden;
    b.hidden = !shown;
    // Where the host lets us play our own music: a menu, as the app's Music…
    b.mayPlay = !!mayPlay;
    b.setAttribute('aria-pressed', on ? 'true' : 'false');
    const look = mayPlay || on;
    if (b.musicOn !== look) b.replaceChild(icon(look ? 'music' : 'speaker-off', 15), b.firstChild);
    b.musicOn = look;
    b.musicText.textContent = mayPlay ? 'Music…' : on ? 'Music on' : 'Music off';
    b.setAttribute('aria-label', mayPlay ? 'Music: play your own to the room, or hear the room\'s'
      : on ? "Switch the room's music off" : "Switch the room's music on");
    if (was !== shown) this.recoverSoon();
  }

  /**
   * The Music menu of a guest the host lets play their own music to the room.
   * @param {{tab: boolean, hear: boolean, playing: boolean}} o a tab's sound can be shared here,
   *   the room's music is heard, our own plays
   */
  openMusicMenu(o) {
    this.openMenu(this.musicButton, 'above', (m) => {
      this.entry(m, { icon: 'music', text: 'Play music files…', onClick: () => this.h.onOwnFiles() });
      if (o.tab) this.entry(m, { icon: 'link', text: "Share a tab's sound (Spotify, YouTube Music)…", onClick: () => this.h.onOwnTab() });
      this.entry(m, { icon: o.hear ? 'music' : 'speaker-off', text: "Hear the room's music", chosen: o.hear, onClick: () => this.h.onMusicHear() });
      if (o.playing) this.entry(m, { icon: 'speaker-off', text: 'Stop playing your music', onClick: () => this.h.onOwnStop() });
    }, { kind: 'music' });
  }

  /**
   * The dock's Desktop Mode / Game Mode: the host's game computer, where the host lets friends switch it.
   * @param {number} mode 1 it is in Game Mode, 2 in Desktop Mode, 0 not for this player
   * @param {number} switching it goes from one mode to the other (1, 2), or its desktop asks (3)
   */
  setGcMode(mode, switching) {
    const b = this.gcModeButton;
    const was = !b.hidden;
    const shown = mode === 1 || mode === 2;
    b.hidden = !shown;
    if (shown) {
      const text = mode === 1 ? 'Desktop Mode' : 'Game Mode';
      if (b.gcMode !== mode) {
        b.label = el('span', 'mdbtn-text', text);
        b.replaceChildren(icon(mode === 1 ? 'monitor' : 'gamepad', 15), b.label);
        b.gcMode = mode;
      }
      b.setAttribute('aria-label', mode === 1 ? 'Switch the game computer to Desktop Mode' : 'Switch the game computer to Game Mode');
      b.title = b.getAttribute('aria-label');
      // Not while it goes from one mode to the other; from its desktop's question, back to Game Mode
      b.disabled = switching === 1 || switching === 2;
    }
    if (was !== shown) this.recoverSoon();
  }

  /**
   * The console sleeps and the room stays, as the app's panel says it.
   * @param {{asleep: boolean, mayWake: boolean, waking: boolean}} s
   */
  setAsleep(s) {
    this.asleepRow.hidden = !s.asleep;
    this.asleepText.textContent = s.waking ? 'Waking the console…'
      : s.mayWake ? 'The console is asleep. Wake it to play on.' : 'The console is asleep. The host can wake it.';
    this.wakeButton.hidden = !s.mayWake || s.waking;
    this.layoutSoon();
  }

  /**
   * Just talk (nobody shares a game): the switch between the lobby and the plain view.
   * @param {boolean} talk @param {boolean} on
   */
  setLobby(talk, on) {
    this.lobbyRow.hidden = !talk;
    this.lobbyRow.set(on, on ? 'Everybody as tiles. Click someone to see them big.'
      : 'The plain view: voices, webcams and the chat.');
    this.layoutSoon();
  }

  /** What opens the menu, for the lines that name it. */
  setMenuKey(text) {
    this.menuKey = text;
  }

  /**
   * Which picture this guest gets from the host, and why (the app's words, picture.js).
   * @param {object|null} p what the host said last (proto.js readPicture); null: a host without a choice
   * @param {number} choice what this guest asks for: P.PICTURE_AUTO, _ORIGINAL, _SMALLER
   */
  setHostPicture(p, choice) {
    const w = pictureWords(p);
    this.chipPicture.hidden = !p;
    this.chipPicture.textContent = w.badge;
    this.chipPicture.title = w.line;
    this.chipPicture.classList.toggle('wait', w.smaller);
    this.hostPictureGroup.hidden = !p || !w.offered;
    this.hostButtons.forEach((b, i) => {
      b.classList.toggle('chosen', i === choice);
      b.setAttribute('aria-checked', i === choice ? 'true' : 'false');
    });
    this.pictureLine.hidden = !p;
    this.pictureLine.textContent = w.line;
    this.pictureLine.title = w.line;
    this.layoutSoon();
    this.recoverSoon();
  }

  /** @param {'fit'|'zoom'|'stretch'} mode @param {number} zoom -1..4 */
  /**
   * @param {boolean} hasPicture this browser shows the picture now
   * @param {boolean} [canPicture] it can show pictures at all: Fit, Zoom and Stretch stay, as in
   *   the app, also while only the controller plays along
   */
  setPicture(mode, zoom, full, stats, hasPicture, canPicture = hasPicture) {
    this.pictureGroup.hidden = !canPicture;
    this.fullButton.hidden = !hasPicture;
    this.statsButton.hidden = !hasPicture;
    this.moreGroup.hidden = !hasPicture && this.aimButton.hidden && this.controllerOffButton.hidden;
    for (const [m, b] of Object.entries(this.modeButtons)) {
      b.classList.toggle('chosen', m === mode);
      b.setAttribute('aria-checked', m === mode ? 'true' : 'false');
    }
    this.zoomGroup.hidden = !hasPicture || mode !== 'zoom';
    this.zoom.set(zoom);
    this.zoomText.textContent = zoom === -1 ? 'No black bars' : (zoom >= 0 ? zoom + 1 : zoom).toFixed(2) + ' ×';
    this.fullButton.classList.toggle('checked', !!full);
    this.fullButton.setAttribute('aria-pressed', full ? 'true' : 'false');
    this.fullButton.title = full ? 'Leave full screen' : 'Full screen';
    // stats: the statistics' level (js/statsline.js), stepped through by the button as in the app
    this.statsButton.classList.toggle('checked', !!stats);
    this.statsButton.setAttribute('aria-pressed', stats ? 'true' : 'false');
    this.statsButton.title = stats === 1 ? 'Stream statistics: compact (next: detailed)'
      : stats === 2 ? 'Stream statistics: detailed (next: off)' : 'Stream statistics (next: compact)';
    this.layoutSoon();
    this.recoverSoon();
  }

  /**
   * "Mouse aims" in the dock, as in the app.
   * @param {boolean} shown the keyboard plays and this browser can catch the mouse
   * @param {boolean} on
   * @param {string} key what is written on the key that catches the mouse and lets it go; "" for none
   */
  setMouseAim(shown, on, key) {
    this.aimButton.hidden = !shown;
    this.moreGroup.hidden = this.fullButton.hidden && this.aimButton.hidden && this.controllerOffButton.hidden;
    this.aimButton.classList.toggle('checked', !!on);
    this.aimButton.setAttribute('aria-pressed', on ? 'true' : 'false');
    this.aimButton.title = !on ? 'Aim with the mouse and walk with the keys, as in a game on a computer'
      : key ? `While you play, the mouse is caught and aims. ${key} lets it go and catches it again.`
        : 'While you play, the mouse is caught and aims. This menu lets it go.';
    this.layoutSoon();
  }

  /**
   * "Disconnect controller" in the dock, as in the app: while it is off, the game gets nothing from
   * this player's controller, keys or the controls on the screen, and nobody sees a controller for them.
   * @param {boolean} shown in a session
   * @param {boolean} off disconnected now
   */
  setControllerOff(shown, off) {
    const b = this.controllerOffButton;
    b.hidden = !shown;
    this.moreGroup.hidden = this.fullButton.hidden && this.aimButton.hidden && b.hidden;
    b.label.textContent = off ? 'Connect controller' : 'Disconnect controller';
    b.title = off ? 'Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play.'
      : 'Your controller stops playing and leaves everybody\'s display, until you connect it again.';
    b.setAttribute('aria-label', b.title);
    this.layoutSoon();
  }

  /** @param {object} c {touch, rumble (0..5), dualsense, dualsenseOn, note, padKind} */
  setController(c) {
    const before = this.controller;
    this.controller = c;
    // Back to game says what else goes back: Escape, or the controller's own button
    const kind = !c.padKind ? 'esc' : c.padKind === CONTROLLER_XBOX ? 'b' : 'circle';
    if (kind !== this.resumeKeyKind) {
      this.resumeKeyKind = kind;
      this.resumeKey.classList.toggle('glyph', kind !== 'esc');
      if (kind === 'circle') this.resumeKey.replaceChildren(icon('circle', 14));
      else this.resumeKey.textContent = kind === 'b' ? 'B' : 'Esc';
    }
    const p = this.popup;
    if (p && p.kind === 'controller' && JSON.stringify(before) !== JSON.stringify(c)) this.refreshPopup();
  }

  /** @param {string[]} names @param {number} active */
  setPresets(names, active) {
    this.presets = { names: names.slice(), active };
    if (this.popup && this.popup.kind === 'overlays') this.refreshPopup();
  }
}
