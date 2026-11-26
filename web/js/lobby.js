// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The lobby for "Just talk" (nobody shares a game), as the app shows it (qml/scenes/SceneLobby.qml):
// everybody as tiles with their webcam or picture, name, mic and who talks, up to 16 people with
// the host (17 in a 0.8.0 host's room). All alike in a grid, who talks big, or one person big with
// the others in a strip beside, from the same layouts (lobbylayout.js). A click or a tap on
// somebody shows them big, another click or Escape (Circle) shows everybody; the switch in the
// head chooses the layout. All of it is this browser's own.
//
// It is laid out as the app's: on a 1920-wide canvas scaled to the window, never below half,
// so that it reads the same in a small window. The page has no looks: the app's own colours.

import { button, el } from './dom.js';
import { lobbyPlaces, nextSpeaker } from './lobbylayout.js';
import { icon } from './menu.js';
import { moveIn } from './padnav.js';

const LAYOUT_KEY = 'psrpt.lobbyLayout';
const LAYOUTS = [
  ['grid', 'Grid'],
  ['talker', 'Who talks'],
  ['one', 'One person'],
];
const HINTS = {
  grid: 'Everybody alike. Click someone to see them big.',
  talker: 'Who talks is big. Click someone to keep them big.',
  one: 'One person big. Click them again or press Esc for everybody.',
};

function stored() {
  try {
    const v = localStorage.getItem(LAYOUT_KEY);
    return v === 'talker' ? 'talker' : 'grid';
  } catch (e) {
    return 'grid';
  }
}

function store(v) {
  try {
    localStorage.setItem(LAYOUT_KEY, v);
  } catch (e) {
    // Without storage it lasts as long as the page
  }
}

/** A small drawing of a layout, as the app's switch has it. */
function glyph(id) {
  if (id === 'talker') return icon('mic', 20, 'plobby-glyph');
  const g = el('span', 'plobby-glyph boxes');
  const boxes = id === 'grid' ? [[0, 0, 10, 7], [12, 0, 10, 7], [0, 9, 10, 7], [12, 9, 10, 7]] : [[0, 0, 14, 16], [16, 0, 6, 7], [16, 9, 6, 7]];
  for (const [x, y, w, h] of boxes) {
    const b = el('i');
    b.style.cssText = `left:${x}px;top:${y}px;width:${w}px;height:${h}px`;
    g.append(b);
  }
  return g;
}

export class Lobby {
  /** @param {HTMLElement} root fills the game picture */
  constructor(root) {
    this.root = root;
    this.players = [];
    this.yourSlot = -1;
    this.talking = new Set();
    this.camUrls = new Map();
    this.base = stored();
    this.focus = -1;
    this.speaker = { slot: -1, since: 0 };
    this.tiles = new Map();
    this.noteTimer = 0;

    root.classList.add('plobby');
    root.hidden = true;
    this.canvas = el('div', 'plobby-canvas');
    root.append(this.canvas);

    const head = el('div', 'plobby-head');
    const logo = el('img', 'plobby-logo');
    logo.src = 'img/logo.svg';
    logo.alt = '';
    const titles = el('div', 'plobby-titles');
    this.title = el('div', 'plobby-t', 'Just chatting');
    this.sub = el('div', 'plobby-s');
    titles.append(this.title, this.sub);
    this.voice = el('div', 'plobby-voice');
    this.voiceText = el('span');
    this.voice.append(el('span', 'plobby-dot'), this.voiceText);
    const choose = el('div', 'plobby-choose');
    this.switch = el('div', 'plobby-switch');
    this.switch.setAttribute('role', 'radiogroup');
    this.switch.setAttribute('aria-label', 'Layout');
    this.switch.dataset.padAcross = '';
    this.choices = LAYOUTS.map(([id, label]) => {
      const b = button('plobby-choice', '', () => this.choose(id));
      b.setAttribute('role', 'radio');
      b.append(glyph(id), el('span', '', label));
      b.dataset.id = id;
      this.switch.append(b);
      return b;
    });
    this.hint = el('div', 'plobby-hint');
    choose.append(this.switch, this.hint);
    head.append(logo, titles, el('div', 'plobby-grow'), this.voice, choose);

    this.stage = el('div', 'plobby-tiles');
    // A row of its own, which the people get back once it has gone
    this.note = el('div', 'plobby-note');
    this.note.hidden = true;
    this.canvas.append(head, this.stage, this.note);

    root.addEventListener('keydown', (e) => this.key(e));
    this.resizer = typeof ResizeObserver === 'function' ? new ResizeObserver(() => this.fit()) : null;
    if (this.resizer) this.resizer.observe(root);
    this.stageResizer = typeof ResizeObserver === 'function' ? new ResizeObserver(() => this.layout(false)) : null;
    if (this.stageResizer) this.stageResizer.observe(this.stage);
    window.addEventListener('resize', () => this.fit());
    this.showChoice();
  }

  get shown() {
    return !this.root.hidden;
  }

  /** "grid", "talker" or "one". */
  get mode() {
    return this.focus >= 0 && this.players.some((p) => p.slot === this.focus) ? 'one' : this.base;
  }

  get bigSlot() {
    const m = this.mode;
    if (m === 'one') return this.focus;
    if (m !== 'talker') return -1;
    if (this.speaker.slot >= 0) return this.speaker.slot;
    // Until somebody talked: the host, else the first of the others
    const others = this.players.filter((p) => p.slot !== this.yourSlot);
    const host = others.find((p) => p.host);
    return host ? host.slot : (others[0] || this.players[0] || { slot: -1 }).slot;
  }

  /** @param {boolean} on @param {string} [note] a word for a moment at its foot */
  show(on, note) {
    if (on === this.shown) return;
    this.root.hidden = !on;
    if (!on) {
      clearTimeout(this.noteTimer);
      return;
    }
    this.fit();
    if (note) {
      this.note.textContent = note;
      this.note.hidden = false;
      this.note.classList.remove('gone');
      clearTimeout(this.noteTimer);
      this.noteTimer = setTimeout(() => {
        this.note.classList.add('gone');
        // Once it has faded, the people move into the room it leaves
        this.noteTimer = setTimeout(() => {
          this.moving();
          this.note.hidden = true;
        }, 420);
      }, 6000);
    }
  }

  /** The host's name, for "Hosted by …". */
  setHost(name) {
    this.sub.textContent = name ? `Hosted by ${name}` : '';
    this.sub.hidden = !name;
  }

  /**
   * Everybody in the session.
   * @param {object[]} players each {slot, name, host, avatarUrl, camera, muted, silenced, live}
   * @param {number} yourSlot
   */
  setPlayers(players, yourSlot) {
    this.players = players.slice(0, 17);
    this.yourSlot = yourSlot;
    const voice = this.players.filter((p) => p.voice).length;
    this.voiceText.textContent = `${voice} in voice chat`;
    this.voice.hidden = voice === 0;
    const here = new Set(this.players.map((p) => p.slot));
    if (this.focus >= 0 && !here.has(this.focus)) this.focus = -1;
    for (const p of this.players) {
      let t = this.tiles.get(p.slot);
      if (!t) {
        t = this.makeTile(p.slot);
        this.tiles.set(p.slot, t);
      }
      t.update(p);
    }
    for (const [slot, t] of this.tiles) {
      if (here.has(slot)) continue;
      this.tiles.delete(slot);
      t.el.classList.add('gone');
      setTimeout(() => t.el.remove(), 320);
    }
    this.layout(true);
  }

  /** @param {Set<number>} talking the places of those who are heard right now */
  setTalking(talking) {
    this.talking = talking;
    for (const [slot, t] of this.tiles) t.talk(talking.has(slot));
    const others = this.players.filter((p) => p.slot !== this.yourSlot).map((p) => p.slot);
    const before = this.speaker.slot;
    this.speaker = nextSpeaker(this.speaker, [...talking].filter((s) => s !== this.yourSlot), others, performance.now());
    if (this.speaker.slot !== before && this.mode === 'talker') this.layout(true);
  }

  /** The newest picture of a player's webcam; an empty address takes it away. */
  setCamFrame(slot, url) {
    if (url) this.camUrls.set(slot, url);
    else this.camUrls.delete(slot);
    const t = this.tiles.get(slot);
    if (t) t.cam(url);
  }

  /** "grid", "talker" or "one" (who talks now, else the host, else the first of the others). */
  choose(id) {
    if (id === 'one') {
      const others = this.players.filter((p) => p.slot !== this.yourSlot);
      const host = others.find((p) => p.host);
      this.focus = this.speaker.slot >= 0 ? this.speaker.slot : (host || others[0] || this.players[0] || { slot: -1 }).slot;
    } else {
      this.focus = -1;
      this.base = id;
      store(id);
    }
    this.layout(true);
  }

  /** A click or a tap on somebody: big, or everybody again when they already are. */
  activate(slot) {
    this.focus = this.mode === 'one' && this.focus === slot ? -1 : slot;
    this.layout(true);
  }

  /** Escape or Circle: from one person to the layout chosen, from Who talks to the grid; false when there is nothing to go back from. */
  back() {
    if (this.mode === 'one') {
      this.focus = -1;
    } else if (this.base === 'talker') {
      this.base = 'grid';
      store('grid');
    } else {
      return false;
    }
    this.layout(true);
    return true;
  }

  /** Where a controller starts in it. */
  startFocus() {
    const big = this.tiles.get(this.bigSlot);
    if (big) return big.el;
    const first = this.players[0] && this.tiles.get(this.players[0].slot);
    return first ? first.el : null;
  }

  key(e) {
    const dirs = { ArrowLeft: 'left', ArrowRight: 'right', ArrowUp: 'up', ArrowDown: 'down' };
    if (dirs[e.key]) {
      e.preventDefault();
      moveIn(this.root, dirs[e.key], this.startFocus());
    } else if (e.key === 'Escape' && this.back()) {
      e.preventDefault();
      e.stopPropagation();
    }
  }

  // ------------------------------------------------------------ placing

  /** The canvas: 1920 wide as the app's scenes, scaled to the window, never below half. */
  fit() {
    const w = this.root.clientWidth;
    const h = this.root.clientHeight;
    if (!w || !h) return;
    const fit = Math.max(0.5, Math.min(w / 1920, h / 1080));
    this.canvas.style.width = `${w / fit}px`;
    this.canvas.style.height = `${h / fit}px`;
    this.canvas.style.transform = `scale(${fit})`;
    this.canvas.classList.toggle('compact', h / fit < 900 || w / fit < 1500);
    // A narrow one (a phone, a window standing upright): the layout switch on a line of its own
    this.canvas.classList.toggle('narrow', w / fit < 1250);
    this.layout(false);
  }

  /** For a moment the tiles move to new places instead of jumping there. */
  moving() {
    this.stage.classList.add('moving');
    clearTimeout(this.movingTimer);
    this.movingTimer = setTimeout(() => this.stage.classList.remove('moving'), 420);
  }

  layout(animated) {
    this.showChoice();
    if (!this.shown) return;
    const width = this.stage.clientWidth;
    const height = this.stage.clientHeight;
    const gap = this.players.length > 9 ? 18 : (this.canvas.classList.contains('compact') ? 20 : 28);
    const places = lobbyPlaces(this.players.map((p) => p.slot), width, height, this.mode, this.bigSlot, gap);
    if (animated) this.moving();
    for (const [slot, t] of this.tiles) {
      const r = places[slot];
      if (r) t.place(r);
    }
  }

  showChoice() {
    const m = this.mode;
    for (const b of this.choices) {
      const on = b.dataset.id === m;
      b.classList.toggle('chosen', on);
      b.setAttribute('aria-checked', on ? 'true' : 'false');
    }
    this.hint.textContent = HINTS[m];
  }

  // ------------------------------------------------------------ a tile

  makeTile(slot) {
    const b = button('plobby-tile new', '', () => this.activate(slot));
    b.dataset.slot = slot;
    const face = el('div', 'plobby-face');
    const cam = el('img', 'plobby-cam');
    cam.alt = '';
    cam.hidden = true;
    const pic = el('div', 'plobby-avatar');
    const plate = el('div', 'plobby-plate');
    const mic = el('span', 'plobby-mic');
    const name = el('span', 'plobby-name');
    const tag = el('span', 'plobby-tag');
    plate.append(mic, name, tag);
    face.append(cam, pic);
    b.append(face, plate);
    this.stage.append(b);
    // In place first, then in sight: it fades in where it belongs
    requestAnimationFrame(() => requestAnimationFrame(() => b.classList.remove('new')));
    let drawn = '';
    const lobby = this;
    return {
      el: b,
      update(p) {
        const key = JSON.stringify([p.name, p.avatarUrl, p.camera, p.host, p.live, p.muted || p.silenced]);
        if (key === drawn) return;
        drawn = key;
        const label = p.name || `Player ${slot + 1}`;
        b.setAttribute('aria-label', label);
        name.textContent = label;
        pic.style.backgroundImage = p.avatarUrl ? `url("${p.avatarUrl}")` : '';
        pic.classList.toggle('picture', !!p.avatarUrl);
        pic.textContent = p.avatarUrl ? '' : (label.trim().charAt(0).toUpperCase() || '?');
        tag.textContent = p.live ? 'LIVE' : (p.host ? 'HOST' : '');
        tag.hidden = !p.live && !p.host;
        tag.classList.toggle('live', !!p.live);
        const muted = !!(p.muted || p.silenced);
        mic.replaceChildren(icon(muted ? 'mic-off' : 'mic', 22));
        b.classList.toggle('muted', muted);
        if (!p.camera) this.cam('');
        else if (lobby.camUrls.has(slot)) this.cam(lobby.camUrls.get(slot));
      },
      cam(url) {
        if (url) cam.src = url;
        cam.hidden = !url;
        pic.hidden = !!url;
      },
      talk(on) {
        b.classList.toggle('talking', on);
      },
      place(r) {
        const plate = Math.max(26, Math.min(r.big ? 64 : 54, r.h * 0.16));
        b.style.left = `${r.x}px`;
        b.style.top = `${r.y}px`;
        b.style.width = `${r.w}px`;
        b.style.height = `${r.h}px`;
        b.style.setProperty('--plate', `${plate}px`);
        b.style.setProperty('--r', `${Math.max(10, Math.min(28, Math.min(r.w, r.h) * 0.09))}px`);
        b.style.setProperty('--av', `${Math.max(28, Math.min(r.big ? 280 : 200, r.h * (r.big ? 0.46 : 0.5), r.w * 0.6))}px`);
        b.classList.toggle('big', !!r.big);
        b.classList.toggle('small', r.w <= 150);
      },
    };
  }
}
