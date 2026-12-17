// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Emotes on the page, as the app has them (gui/src/qml/controls/EmoteView.qml, EmotePicker.qml,
// EmoteWheel.qml and StreamHud.qml): one emote drawn at a moment of its motion (emotemotion.js), the
// layer on the game picture that plays them at the players' names and over the picture, the
// controller's wheel while Create is held, the picker of the stream menu, and their sounds. The free
// pack's pictures and sounds are the page's own; a premium pack's come in its signed file from the looks
// server once needed (emotepacks.js). The phone and TV apps show the same through hud.html.

import { el } from './dom.js';
import { CHIP_SECONDS, EMOTE_PACKS, EMOTE_SECONDS, allPacks, bitsEdged, chipFrame, emoteFrame, emoteOf, floatFrame, packOf } from './emotemotion.js';
import { emotePicture, emoteSound, onEmotePacks, wantEmotePack } from './emotepacks.js';

const SVG = 'http://www.w3.org/2000/svg';
/** The bits' drawings, on a 24 x 24 grid (EmoteView.qml's). */
const PATHS = {
  spark: 'M12 0 Q13.8 10.2 24 12 Q13.8 13.8 12 24 Q10.2 13.8 0 12 Q10.2 10.2 12 0 Z',
  heart: 'M12 21 C6 17 1 13 1 8 C1 4.5 3.7 2 7 2 C9.2 2 11 3.2 12 5 C13 3.2 14.8 2 17 2 C20.3 2 23 4.5 23 8 C23 13 18 17 12 21 Z',
  tear: 'M12 1 C15 6 19 10 19 14 A7 7 0 0 1 5 14 C5 10 9 6 12 1 Z',
  zig: 'M2 12 L7 5 L12 19 L17 5 L22 12',
  puff: 'M5 17 C1 17 1 11 5 11 C5 6 11 4 13 8 C15 4 22 6 20 11 C24 11 24 17 20 17 Z',
  zee: 'M5 5 H19 L5 19 H19',
};
const BITS = 16;

/** An emote's picture: the free pack's file, or a premium pack's once it is here ('' until then). */
export function emoteUrl(pack, id) {
  return emotePicture(pack, id);
}

function alpha(hex, a) {
  const m = /^#([0-9a-f]{6})$/i.exec(hex || '');
  if (!m) return `rgba(255,255,255,${a})`;
  const n = parseInt(m[1], 16);
  return `rgba(${(n >> 16) & 255},${(n >> 8) & 255},${n & 255},${a})`;
}

/** One emote at a moment of its motion: its picture, and the bits that fly off it. */
export class EmoteView {
  constructor(size = 96) {
    this.size = size;
    this.pack = '';
    this.id = '';
    this.seed = 0;
    this.el = el('div', 'emote');
    this.behind = el('div', 'emote-bits');
    this.img = el('img', 'emote-picture');
    this.img.alt = '';
    this.img.draggable = false;
    this.front = el('div', 'emote-bits');
    this.el.append(this.behind, this.img, this.front);
    this.bits = [];
    for (let i = 0; i < BITS * 2; i++) {
      const b = el('div', 'emote-bit');
      const svg = document.createElementNS(SVG, 'svg');
      svg.setAttribute('viewBox', '0 0 24 24');
      const edge = document.createElementNS(SVG, 'path');
      const fill = document.createElementNS(SVG, 'path');
      edge.setAttribute('stroke-linecap', 'round');
      edge.setAttribute('stroke-linejoin', 'round');
      fill.setAttribute('stroke-linecap', 'round');
      fill.setAttribute('stroke-linejoin', 'round');
      svg.append(edge, fill);
      b.append(svg);
      b.hidden = true;
      (i < BITS ? this.behind : this.front).append(b);
      this.bits.push({ el: b, svg, edge, fill, kind: '' });
    }
    this.setSize(size);
  }

  setSize(size) {
    this.size = size;
    this.el.style.width = size + 'px';
    this.el.style.height = size + 'px';
  }

  set(pack, id, seed = 0) {
    this.seed = seed | 0;
    if (pack === this.pack && id === this.id) return;
    this.pack = pack;
    this.id = id;
    this.picture();
  }

  /** Its picture, or none while its pack is on its way (the bits play meanwhile). */
  picture() {
    const url = emoteUrl(this.pack, this.id);
    if (this.waiting) {
      this.waiting();
      this.waiting = null;
    }
    this.img.hidden = !url;
    if (url) {
      this.img.src = url;
      return;
    }
    this.img.removeAttribute('src');
    this.waiting = onEmotePacks((id) => {
      if (id === this.pack) this.picture();
    });
    wantEmotePack(this.pack);
  }

  /** At `elapsed` seconds since it was sent; a negative time shows it at rest. */
  draw(elapsed) {
    const f = elapsed < 0 ? { x: 0, y: 0, sx: 1, sy: 1, r: 0, o: 1, fx: [] } : emoteFrame(this.pack, this.id, elapsed, this.seed);
    const s = this.size;
    this.img.style.opacity = String(Math.max(0, Math.min(1, f.o)));
    this.img.style.transform = `translate(${f.x * s}px, ${f.y * s}px) rotate(${f.r}deg) scale(${f.sx}, ${f.sy})`;
    const behind = f.fx.filter((b) => b.k === 'ring' || b.k === 'glow');
    const front = f.fx.filter((b) => b.k !== 'ring' && b.k !== 'glow');
    for (let i = 0; i < BITS; i++) {
      this.bit(this.bits[i], behind[i]);
      this.bit(this.bits[BITS + i], front[i]);
    }
  }

  bit(slot, b) {
    if (!b || b.o <= 0.01) {
      slot.el.hidden = true;
      return;
    }
    const s = this.size;
    const px = b.s * s;
    const e = slot.el;
    e.hidden = false;
    e.style.width = px + 'px';
    e.style.height = px + 'px';
    e.style.left = (s / 2 + b.x * s - px / 2) + 'px';
    e.style.top = (s / 2 + b.y * s - px / 2) + 'px';
    e.style.opacity = String(Math.max(0, Math.min(1, b.o)));
    e.style.transform = `rotate(${b.r}deg)`;
    const free = bitsEdged(this.pack);
    const path = PATHS[b.k];
    if (slot.kind !== b.k) {
      slot.kind = b.k;
      e.className = 'emote-bit emote-bit-' + b.k;
      slot.svg.style.display = path ? '' : 'none';
      if (path) {
        slot.edge.setAttribute('d', path);
        slot.fill.setAttribute('d', path);
      }
    }
    if (path) {
      const stroked = b.k === 'zig' || b.k === 'puff' || b.k === 'zee';
      const tint = b.tinted ? b.c : b.k === 'heart' ? '#ff4f7b' : b.k === 'tear' ? '#4fb8ff' : b.c;
      slot.edge.setAttribute('fill', 'none');
      slot.edge.setAttribute('stroke', free ? '#fff' : stroked ? alpha(tint, 0.35) : 'none');
      slot.edge.setAttribute('stroke-width', stroked ? '6' : '3');
      slot.fill.setAttribute('fill', stroked ? 'none' : tint);
      slot.fill.setAttribute('stroke', stroked ? tint : 'none');
      slot.fill.setAttribute('stroke-width', '2.6');
      e.style.background = '';
      e.style.border = '';
      e.style.boxShadow = '';
      return;
    }
    if (b.k === 'ring') {
      e.style.background = 'transparent';
      e.style.border = `${Math.max(2, s * 0.035)}px solid ${b.c}`;
      e.style.boxShadow = '';
    } else if (b.k === 'glow') {
      e.style.border = '';
      e.style.background = `radial-gradient(circle, ${alpha(b.c, 0.55)} 0%, ${alpha(b.c, 0)} 70%)`;
      e.style.boxShadow = '';
    } else if (b.k === 'pixel') {
      // A square pixel, sharp (Pixel Party)
      e.style.border = '';
      e.style.background = b.c;
      e.style.boxShadow = '';
    } else if (b.k === 'line') {
      e.style.background = 'transparent';
      e.style.border = '';
      e.style.boxShadow = '';
      e.style.setProperty('--line', b.c);
      e.style.setProperty('--edge', free ? '#fff' : 'transparent');
    } else {
      // A dot, an ember (a dot with a glow)
      e.style.border = b.k === 'ember' ? `${Math.max(1, px * 0.22)}px solid ${b.c}` : '';
      e.style.background = b.k === 'ember' ? '#fff3c4' : b.c;
      e.style.boxShadow = `0 0 ${px * 0.6}px ${px * 0.3}px ${alpha(b.c, 0.35)}`;
    }
  }
}

/**
 * The emotes' sounds, each person's own to switch off (psrpt.emoteSounds). The phone and TV apps let
 * their web view play without a tap first.
 */
export class EmoteSounds {
  constructor(storage = globalThis.localStorage) {
    this.storage = storage;
    this.cache = new Map();
  }

  get on() {
    try {
      return this.storage.getItem('psrpt.emoteSounds') !== '0';
    } catch (e) {
      return true;
    }
  }

  set on(v) {
    try {
      this.storage.setItem('psrpt.emoteSounds', v ? '1' : '0');
    } catch (e) {
      // A browser that keeps nothing: on for this visit
    }
  }

  play(pack, id) {
    const known = packOf(pack);
    if (!this.on || !known || !known.emotes.some((e) => e.id === id)) return;
    const url = emoteSound(pack, id);
    if (!url) {
      // Its pack on its way: the sound once it is here, if that is soon enough to go with the emote
      const asked = Date.now();
      const off = onEmotePacks((p) => {
        if (p !== pack) return;
        off();
        if (Date.now() - asked < 600) this.play(pack, id);
      });
      setTimeout(off, 600);
      wantEmotePack(pack);
      return;
    }
    let base = this.cache.get(url);
    if (!base) {
      base = new Audio(url);
      base.preload = 'auto';
      this.cache.set(url, base);
    }
    // Quieter than the game: one over the other may play at once
    const a = base.paused ? base : base.cloneNode();
    a.volume = 0.55;
    a.currentTime = 0;
    const p = a.play();
    if (p && p.catch) p.catch(() => {});
  }
}

/** The packs one may send: the free one, and every pack for a supporter (the page buys none). */
/**
 * The packs this player may send: the free one, every premium one for a supporter but an earned one
 * (Kindred), and those it has the proof of.
 * @param {boolean} supporter
 * @param {string[]} [proven] pack ids with an ownership proof
 */
export function ownedPacks(supporter, proven = []) {
  // the app's own packs and the looks' that came as data (a supporter's are fetched: wantReleasedPacks())
  return allPacks().filter((p) => !p.premium || (supporter && !p.earned) || proven.includes(p.id)).map((p) => p.id);
}

/**
 * Create (Share, View) held on a controller: the eight of the pack, four on the D-pad and four on the
 * face buttons; L1 and R1 switch packs (EmoteWheel.qml).
 */
export class EmoteWheel {
  constructor() {
    this.el = el('div', 'emote-wheel');
    this.el.hidden = true;
    const head = el('div', 'emote-wheel-head');
    this.holdText = el('span', 'keycap small', 'Create');
    head.append(el('span', '', 'Holding'), this.holdText, el('span', '', '· press to send'));
    this.packRow = el('div', 'emote-wheel-pack');
    this.packName = el('span', 'emote-wheel-pack-name', '');
    this.packRow.append(el('span', 'keycap small', 'L1'), this.packName, el('span', 'keycap small', 'R1'));
    const sides = el('div', 'emote-wheel-sides');
    this.spots = [];
    const side = (face) => {
      const s = el('div', 'emote-wheel-side');
      const centre = el('div', face ? 'emote-wheel-face' : 'emote-wheel-dpad');
      if (face) for (let i = 0; i < 4; i++) centre.append(el('span', 'emote-wheel-dot d' + i));
      s.append(centre);
      for (let i = 0; i < 4; i++) {
        const spot = el('div', 'emote-wheel-spot p' + i);
        const view = new EmoteView(44);
        spot.append(view.el);
        let badge = null;
        if (face) {
          badge = el('span', 'emote-wheel-badge b' + i);
          spot.append(badge);
        }
        s.append(spot);
        this.spots.push({ el: spot, view, badge });
      }
      return s;
    };
    sides.append(side(false), side(true));
    this.el.append(head, this.packRow, sides);
    this.lit = -1;
  }

  /** @param {{shown: boolean, pack: string, lit: number, litAt: number, holdName: string, padKind: string, more: boolean}} w */
  update(w, now = performance.now()) {
    this.el.hidden = !w.shown;
    if (!w.shown) return;
    const pack = packOf(w.pack) || EMOTE_PACKS[0];
    this.holdText.textContent = w.holdName || 'Create';
    this.packRow.hidden = !w.more;
    this.packName.textContent = (pack.premium ? '✦ ' : '') + pack.name;
    this.packName.classList.toggle('premium', !!pack.premium);
    const symbols = w.padKind === 'xbox' ? ['Y', 'B', 'A', 'X'] : ['△', '○', '✕', '□'];
    const lit = w.lit >= 0 && now - w.litAt < 1600 ? w.lit : -1;
    this.spots.forEach((s, i) => {
      s.view.set(pack.id, pack.emotes[i].id, 0);
      s.view.draw(i === lit ? (now - w.litAt) / 1000 : -1);
      s.el.classList.toggle('lit', i === lit);
      if (s.badge) s.badge.textContent = symbols[i - 4];
    });
  }
}

/**
 * The emotes on the game picture (StreamHud.qml's): at the player's name, their picture turns into the
 * emote for a moment with a ring in its colour; over the picture it rises a little, their name under
 * it, in lanes side by side.
 */
export class EmoteLayer {
  /**
   * @param {HTMLElement} root fills the game picture
   * @param {{chipOf: function(number): (HTMLElement|null), nameOf: function(number): string}} hooks
   */
  constructor(root, hooks) {
    this.root = root;
    this.hooks = hooks;
    this.el = el('div', 'emote-layer');
    root.append(this.el);
    this.playing = [];
    this.count = 0;
    this.lanes = [0.36, 0.62, 0.48, 0.7, 0.3, 0.56, 0.42, 0.66];
    this.frame = 0;
    this.wheel = new EmoteWheel();
    this.el.append(this.wheel.el);
    this.wheelState = { shown: false };
  }

  /** Somebody's emote, ours too: {slot, id, pack, index}. Of a pack this page does not know: nothing. */
  add(e) {
    const known = emoteOf(e.pack, e.index);
    if (!known) return null;
    const now = performance.now();
    this.count++;
    const big = new EmoteView(96);
    const chip = new EmoteView(46);
    const seed = (e.id * 7919 + e.slot * 131) | 0;
    big.set(e.pack, known.emote.id, seed);
    chip.set(e.pack, known.emote.id, seed + 1);
    const fly = el('div', 'emote-fly');
    const label = el('div', 'emote-name');
    const dot = el('span', 'emote-name-dot');
    dot.style.background = known.emote.color;
    label.append(dot, el('span', '', this.hooks.nameOf(e.slot)));
    fly.append(big.el, label);
    const atChip = el('div', 'emote-chip');
    const ring = el('div', 'emote-chip-ring');
    ring.style.borderColor = known.emote.color;
    atChip.append(ring, chip.el);
    this.el.append(fly, atChip);
    this.playing.push({ e, start: now, lane: this.count % this.lanes.length, big, chip, fly, label, atChip, ring });
    while (this.playing.length > 12) this.drop(this.playing[0]);
    this.run();
    return known;
  }

  drop(p) {
    p.fly.remove();
    p.atChip.remove();
    this.playing = this.playing.filter((x) => x !== p);
  }

  setWheel(w) {
    this.wheelState = w;
    this.run();
  }

  get active() {
    return this.playing.length > 0 || !!this.wheelState.shown;
  }

  run() {
    if (this.frame) return;
    const step = () => {
      this.frame = 0;
      this.draw(performance.now());
      if (this.active) this.frame = requestAnimationFrame(step);
    };
    this.frame = requestAnimationFrame(step);
  }

  clear() {
    for (const p of [...this.playing]) this.drop(p);
    this.wheelState = { shown: false };
    this.wheel.update(this.wheelState);
  }

  draw(now) {
    const box = this.root.getBoundingClientRect();
    const w = box.width;
    const h = box.height;
    const size = Math.round(Math.max(84, Math.min(150, h * 0.16)));
    for (const p of [...this.playing]) {
      const t = (now - p.start) / 1000;
      if (t >= EMOTE_SECONDS) {
        this.drop(p);
        continue;
      }
      // Over the picture
      const lift = floatFrame(t);
      p.big.setSize(size);
      p.big.draw(t);
      p.fly.style.width = size + 'px';
      p.fly.style.left = Math.round(w * this.lanes[p.lane] - size / 2) + 'px';
      p.fly.style.top = Math.round(h * 0.5 - size / 2 + lift.y * size) + 'px';
      p.fly.style.opacity = String(lift.o);
      p.fly.style.transform = `scale(${lift.s})`;
      p.label.style.opacity = String(lift.label);
      // At the name: on the player's picture, where the display shows it
      const chipEl = t < CHIP_SECONDS ? this.hooks.chipOf(p.e.slot) : null;
      const r = chipEl ? chipEl.getBoundingClientRect() : null;
      if (!r || !r.width) {
        p.atChip.hidden = true;
        continue;
      }
      const c = chipFrame(t);
      const chipSize = Math.round(r.width * 1.35);
      p.atChip.hidden = false;
      p.chip.setSize(chipSize);
      p.chip.draw(t);
      p.atChip.style.width = chipSize + 'px';
      p.atChip.style.height = chipSize + 'px';
      p.atChip.style.left = Math.round(r.left - box.left + r.width / 2 - chipSize / 2) + 'px';
      p.atChip.style.top = Math.round(r.top - box.top + r.height / 2 - chipSize / 2 + c.y * chipSize) + 'px';
      p.atChip.style.opacity = String(c.o);
      p.atChip.style.transform = `scale(${c.s})`;
      p.ring.style.opacity = String(c.ring);
      p.ring.style.width = p.ring.style.height = (r.width + 6) + 'px';
    }
    this.wheel.update(this.wheelState, now);
  }
}

/**
 * The emotes in the stream menu (EmotePicker.qml): the packs as tabs, a row of eight (keys 1 to 8),
 * whether their sounds play, how to send one from a controller. A pack this player does not have shows
 * its emotes to try (they play on their tile, for nobody else) with where to get it.
 */
export class EmotePicker {
  /**
   * @param {{onSend: function(string, number): void, onPack: function(string): void, onSounds: function(): void, onGet: function(string): void,
   *   onShop?: function(string): void}} hooks  onShop: the app's shop has the packs one does not have ("" for all of
   *   them): then "More packs" opens it; without it they are tried here
   */
  constructor(hooks) {
    this.hooks = hooks;
    this.owned = ['free'];
    /** Showing the packs one does not have, to try them ("More packs"). */
    this.browsing = false;
    this.packId = 'free';
    this.soundsOn = true;
    this.holdName = 'Create';
    this.controller = false;
    this.el = el('div', 'emote-picker');
    const head = el('div', 'emote-picker-head');
    head.append(el('div', 'mlabel', 'React'));
    // The pack shown, by name (its tab shows it by a picture)
    this.packName = el('span', 'emote-picker-name');
    this.sound = el('button', 'emote-picker-sound');
    this.sound.type = 'button';
    this.sound.addEventListener('click', () => this.hooks.onSounds());
    head.append(this.packName, this.sound);
    // The packs as tabs, each shown by one of its pictures (as an emoji keyboard's groups): eight in a
    // row, as wide as the emotes below; more go on to a second row
    this.tabs = el('div', 'emote-picker-tabs');
    this.row = el('div', 'emote-picker-row');
    this.tiles = [];
    for (let i = 0; i < 8; i++) {
      const tile = el('button', 'emote-picker-tile');
      tile.type = 'button';
      const view = new EmoteView(30);
      const key = el('span', 'emote-picker-key', String(i + 1));
      tile.append(view.el, key);
      tile.addEventListener('click', () => this.press(i));
      this.row.append(tile);
      this.tiles.push({ el: tile, view, key, playing: -1 });
    }
    this.hint = el('div', 'emote-picker-hint');
    this.get = el('div', 'emote-picker-get');
    const words = el('div', 'emote-picker-get-words');
    this.getTitle = el('div', 'emote-picker-get-title', 'Try them here');
    this.getLine = el('div', 'emote-picker-get-line', '');
    words.append(this.getTitle, this.getLine);
    this.getButton = el('button', 'pill small', 'Get it');
    this.getButton.type = 'button';
    this.getButton.addEventListener('click', () => this.hooks.onGet(this.packId));
    this.get.append(words, this.getButton);
    // More packs: the packs one does not have, each by a picture and its name, to try
    this.others = el('div', 'emote-picker-others');
    this.el.append(head, this.tabs, this.others, this.row, this.hint, this.get);
    this.frame = 0;
    this.update({});
    // A pack's tab gets its picture once the pack is here
    onEmotePacks(() => this.update({}));
  }

  get pack() {
    return packOf(this.packId) || EMOTE_PACKS[0];
  }

  get mine() {
    return this.owned.includes(this.pack.id);
  }

  press(i) {
    if (this.mine) {
      this.hooks.onSend(this.pack.id, i);
      return;
    }
    // Not owned: it plays on its tile, for nobody else
    this.tiles.forEach((t) => (t.playing = -1));
    this.tiles[i].playing = performance.now();
    this.animate();
  }

  animate() {
    if (this.frame) return;
    const step = () => {
      this.frame = 0;
      const now = performance.now();
      let more = false;
      for (const t of this.tiles) {
        if (t.playing < 0) continue;
        const s = (now - t.playing) / 1000;
        if (s > 1.6) {
          t.playing = -1;
          t.view.draw(-1);
        } else {
          t.view.draw(s);
          more = true;
        }
      }
      if (more) this.frame = requestAnimationFrame(step);
    };
    this.frame = requestAnimationFrame(step);
  }

  /** @param {{owned?: string[], packId?: string, soundsOn?: boolean, holdName?: string, controller?: boolean}} s */
  update(s) {
    Object.assign(this, Object.fromEntries(Object.entries(s).filter(([, v]) => v !== undefined)));
    // one's own packs as tabs (the free one and those that came as data: each asked for, so that it comes), then
    // "More packs"
    for (const id of this.owned) wantEmotePack(id);
    wantEmotePack(this.packId);
    const all = allPacks();
    const own = all.filter((p) => this.owned.includes(p.id));
    const others = all.filter((p) => !this.owned.includes(p.id));
    const picture = (p) => {
      // its picture once the pack is here: it is fetched the first time the picker shows it
      wantEmotePack(p.id);
      const img = el('img');
      const url = emoteUrl(p.id, p.emotes[0].id);
      if (url) img.src = url;
      img.hidden = !url;
      img.alt = '';
      img.draggable = false;
      return img;
    };
    const tabs = own.map((p) => {
      const tab = el('button', 'emote-picker-tab' + (!this.browsing && p.id === this.pack.id ? ' chosen' : ''));
      tab.type = 'button';
      tab.title = p.name;
      tab.setAttribute('aria-label', p.name);
      tab.append(picture(p));
      tab.addEventListener('click', () => {
        this.tiles.forEach((t) => (t.playing = -1));
        this.browsing = false;
        this.hooks.onPack(p.id);
      });
      return tab;
    });
    if (others.length || this.hooks.onShop) {
      const more = el('button', 'emote-picker-tab more' + (this.browsing || !this.mine ? ' chosen' : ''), '✦ More');
      more.type = 'button';
      more.title = this.hooks.onShop ? 'More emote packs in the shop' : 'More emote packs · try them';
      more.setAttribute('aria-label', 'More packs');
      more.addEventListener('click', () => {
        this.tiles.forEach((t) => (t.playing = -1));
        if (this.hooks.onShop) {
          this.hooks.onShop('');
          return;
        }
        this.browsing = true;
        this.update({});
      });
      tabs.push(more);
    }
    this.tabs.replaceChildren(...tabs);
    this.others.hidden = !this.browsing;
    this.others.replaceChildren(...(this.browsing ? others : []).map((p) => {
      const b = el('button', 'emote-picker-other');
      b.type = 'button';
      b.title = `${p.name} · try it`;
      b.append(picture(p), el('span', '', p.name));
      b.addEventListener('click', () => {
        this.browsing = false;
        this.hooks.onPack(p.id);
      });
      return b;
    }));
    if (this.browsing) this.packName.replaceChildren('More packs');
    else this.packName.replaceChildren(...(this.pack.premium ? [el('span', 'emote-picker-star', '✦'), ' '] : []), this.pack.name);
    this.row.hidden = this.browsing;
    this.sound.classList.toggle('off', !this.soundsOn);
    this.sound.title = this.soundsOn ? 'Emote sounds on · click to mute them for you' : 'Emote sounds off · click to hear them';
    this.sound.setAttribute('aria-label', this.soundsOn ? 'Emote sounds on' : 'Emote sounds off');
    const pack = this.pack;
    this.tiles.forEach((t, i) => {
      t.view.set(pack.id, pack.emotes[i].id);
      t.view.draw(-1);
      t.key.hidden = !this.mine;
      t.el.classList.toggle('try', !this.mine);
      t.el.title = this.mine ? `${pack.emotes[i].name} · key ${i + 1}` : `${pack.emotes[i].name} · try it`;
      t.el.setAttribute('aria-label', pack.emotes[i].name);
    });
    this.hint.hidden = !this.mine || this.browsing;
    this.hint.innerHTML = '';
    const b = (t) => el('b', '', t);
    if (this.controller) this.hint.append('Keys ', b('1'), '–', b('8'), ' · on a controller hold ', b(this.holdName), ', then the D-pad or a face button');
    else this.hint.append('Keys ', b('1'), '–', b('8'), ' send one');
    this.get.hidden = this.mine || this.browsing;
    // Kindred is earned, never sold: three friends who come and play with you
    this.getLine.textContent = pack.earned
      ? `${pack.name} is earned: bring three friends who come and play with you, then everybody sees yours`
      : `${pack.name} is for supporters on the page, or in the app on Ko-fi: then everybody sees yours`;
    this.getButton.textContent = pack.earned ? 'Bring 3 friends' : 'Get it';
  }
}
