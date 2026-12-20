// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A look's whole set at once in the shop's banner (shopview.js), as the desktop's LookShowcase.qml draws it and
// as this week's look's window shows it (weekshow.js): its controller skin large in the look's light, playing by
// itself; its emotes round it like stickers, one after another playing; your arrival with its entrance; you with
// its nameplate; each named with a small word. Each piece only where the look has it. The left part (free) is
// the banner's words'; on a narrow shop only the skin and its emotes. A preview shows; it never grants.

import { el } from './dom.js';
import { demoPad } from './padshapes.js';
import { SkinPadView } from './skinpad.js';
import { EmoteView } from './emotes.js';
import { entranceFrame } from './entrancemotion.js';
import { drawEntrance } from './entrancedraw.js';
import { entranceArt } from './entrancefiles.js';
import { plateFrame, plateName } from './plateview.js';
import { onSetPieces, setPieces, wantSetPieces } from './weekshow.js';

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

/** #rrggbb with an alpha. */
function rgba(hex, a) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16);
  return `rgba(${v(0)}, ${v(1)}, ${v(2)}, ${a})`;
}

/** The look's colour a little lighter, for its small words. */
function light(hex) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => Math.round(parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16) * 0.7 + 255 * 0.3);
  return `rgb(${v(0)}, ${v(1)}, ${v(2)})`;
}

const callout = (text) => el('div', 'ss-callout', text);

export class SetShow {
  /**
   * @param {object} look {id, accent} (the list's colours' accent)
   * @param {object} o
   * @param {Promise<object|null>} o.skin the look's skin, read (GiftSource.skin()), or null
   * @param {{name: string, picture: string}} o.me your name and picture (an address, or '')
   * @param {number} o.free the share of the width the banner's words take
   */
  constructor(look, o) {
    this.look = look;
    this.o = o;
    this.accent = look.accent || '#8c52ff';
    this.pieces = setPieces(look.id);
    this.t = 0;
    this.el = el('div', 'set-show');
    this.el.setAttribute('aria-hidden', 'true');
    this.el.style.setProperty('--accent-light', light(this.accent));
    this.glow = el('div', 'ss-glow');
    this.canvas = el('canvas', 'ss-entrance');
    this.entranceWord = callout('');
    this.skinBox = el('div', 'ss-skin');
    this.skinWord = callout('');
    this.skinWord.hidden = true;
    this.emoteBox = el('div', 'ss-emotes');
    this.emoteWord = callout('');
    this.you = el('div', 'ss-you');
    this.avatar = el('div', 'ss-avatar');
    this.youName = el('span', 'ss-you-name', o.me.name || 'You');
    const row = el('div', 'ss-you-row');
    row.append(this.avatar, this.youName);
    this.you.append(callout('Nameplate'), row);
    this.el.append(this.glow, this.canvas, this.entranceWord, this.you, this.skinBox, this.skinWord, this.emoteBox, this.emoteWord);
    this.drawPieces();
    this.picture = null;
    if (o.me.picture) {
      const img = new Image();
      img.src = o.me.picture;
      this.picture = img;
    }
    o.skin.then((skin) => {
      if (!skin || !this.el.isConnected && this.stopped) return;
      this.skin = skin;
      this.skinWord.textContent = `Controller skin · ${skin.name || ''}`.replace(/ · $/, '');
      this.layout();
    });
    wantSetPieces(look.id);
    this.stopPieces = onSetPieces(() => {
      const now = setPieces(look.id);
      if (now.pack === this.pieces.pack && now.entrance === this.pieces.entrance && now.plate === this.pieces.plate) return;
      this.pieces = now;
      this.drawPieces();
      this.layout();
    });
  }

  drawPieces() {
    const pack = this.pieces.pack;
    this.emotes = pack ? pack.emotes.map((e, i) => {
      const v = new EmoteView(48);
      v.set(pack.id, e.id, i);
      v.el.classList.add('ss-emote');
      return v;
    }) : [];
    this.emoteBox.replaceChildren(...this.emotes.map((v) => v.el));
    this.emoteWord.textContent = pack ? `${pack.emotes.length} emotes` : '';
    this.emoteWord.hidden = !pack;
    this.entranceWord.textContent = this.pieces.entrance ? `Entrance · ${this.pieces.entrance.name}` : '';
    this.entranceWord.hidden = !this.pieces.entrance;
    this.you.hidden = !this.pieces.plate;
    this.drawYou();
  }

  drawYou() {
    this.youName.textContent = this.o.me.name || 'You';
    plateName(this.youName, this.pieces.plate);
    this.avatar.replaceChildren();
    if (this.o.me.picture) {
      const img = el('img', '');
      img.alt = '';
      img.src = this.o.me.picture;
      this.avatar.append(img);
    } else {
      this.avatar.append(el('span', 'ss-avatar-letter', (this.o.me.name || '?').slice(0, 1).toUpperCase()));
    }
    if (this.plateCanvas && this.plateCanvas.stop) this.plateCanvas.stop();
    this.plateCanvas = null;
    if (this.pieces.plate && this.avatarSize) {
      this.plateCanvas = plateFrame(this.pieces.plate, this.avatarSize, { always: !calm() });
      if (this.plateCanvas) this.avatar.append(this.plateCanvas);
    }
  }

  /** Where everything stands, for the banner's size now. */
  layout() {
    const w = this.el.clientWidth;
    const h = this.el.clientHeight;
    if (!w || !h) return;
    const narrow = w < 640;
    this.w = w;
    this.h = h;
    this.narrow = narrow;
    const skinW = narrow ? Math.min(w * 0.36, h * 0.95) : Math.min(w * 0.25, h * 0.95);
    const cx = w * (narrow ? 0.6 : 0.765);
    const cy = h * 0.54;
    this.cx = cx;
    this.cy = cy;
    this.middle = (this.o.free || 0.4) + (0.765 - (this.o.free || 0.4)) / 2 - 0.04;
    this.glow.style.background = `radial-gradient(${skinW * 1.1}px ${skinW * 1.1}px at ${cx}px ${cy}px, ${rgba(this.accent, 0.42)}, ${rgba(this.accent, 0.1)} 55%, transparent)`;
    // the skin
    if (this.skin) {
      const factor = skinW / 807;
      if (!this.view || Math.abs(this.view.width - Math.round(807 * factor)) > 1) {
        this.view = new SkinPadView(this.skin, 'ds', factor);
        this.skinBox.replaceChildren(this.view.el);
      }
      this.skinBox.style.left = Math.round(cx - this.view.width / 2) + 'px';
      this.skinBox.style.top = Math.round(cy - this.view.height / 2) + 'px';
      this.skinWord.hidden = narrow;
      this.skinWord.style.left = Math.round(cx) + 'px';
      this.skinWord.style.top = Math.round(Math.min(h - 20, cy + this.view.height / 2 + 10)) + 'px';
    }
    // the emotes on their ring
    this.ring = { x: skinW * 0.82, y: h * 0.42 };
    const size = Math.round(h * (narrow ? 0.17 : 0.135));
    this.emotes.forEach((v, i) => {
      const s = Math.round(size * (i % 2 ? 0.88 : 1));
      v.setSize(s);
      const a = (222 + 173 * i / Math.max(1, this.emotes.length - 1)) * Math.PI / 180;
      v.x = cx + this.ring.x * Math.cos(a) - s / 2;
      v.y = cy + this.ring.y * Math.sin(a) - s / 2;
      v.r = (i % 3 - 1) * 8;
    });
    this.emoteWord.hidden = narrow || !this.pieces.pack;
    this.emoteWord.style.left = Math.round(cx) + 'px';
    this.emoteWord.style.top = Math.round(Math.max(4, cy - this.ring.y - size * 0.5 - 16)) + 'px';
    // your arrival and you, between the words and the skin
    this.u = h * 0.072;
    this.entranceWord.hidden = narrow || !this.pieces.entrance;
    this.entranceWord.style.left = Math.round(w * this.middle) + 'px';
    this.entranceWord.style.top = Math.round(h * 0.3 - this.u * 1.05 - 20) + 'px';
    const avatar = Math.round(h * 0.15);
    const changed = this.avatarSize !== avatar;
    this.avatarSize = avatar;
    this.avatar.style.width = this.avatar.style.height = avatar + 'px';
    this.youName.style.fontSize = Math.round(h * 0.058) + 'px';
    this.you.hidden = narrow || !this.pieces.plate;
    this.you.style.left = Math.round(w * this.middle) + 'px';
    if (changed) this.drawYou();
    this.frame();
  }

  start() {
    this.stopped = false;
    this.layout();
    this.resize = () => this.layout();
    window.addEventListener('resize', this.resize);
    if (calm()) {
      this.t = 2.2;
      this.frame();
      return;
    }
    let last = 0;
    const step = (now) => {
      if (this.stopped) return;
      // scrolled away (the shop's banner): no frames until it shows again (seen())
      if (this.away) {
        this.raf = 0;
        last = 0;
        return;
      }
      this.raf = requestAnimationFrame(step);
      if (last && now - last < 30) return;
      this.t += last ? Math.min(0.1, (now - last) / 1000) : 0;
      last = now;
      if (!this.w) this.layout();
      this.frame();
    };
    this.step = step;
    this.raf = requestAnimationFrame(step);
  }

  /** Whether it is on the screen: it moves only then (the shop's banner scrolled past stands still). */
  seen(on) {
    this.away = !on;
    if (on && !this.stopped && this.step && !this.raf) this.raf = requestAnimationFrame(this.step);
  }

  stop() {
    this.stopped = true;
    cancelAnimationFrame(this.raf);
    if (this.stopPieces) this.stopPieces();
    if (this.resize) window.removeEventListener('resize', this.resize);
    if (this.plateCanvas && this.plateCanvas.stop) this.plateCanvas.stop();
  }

  frame() {
    const t = this.t;
    if (this.view) {
      const p = demoPad(t + 3);
      this.view.update({ buttons: p.b, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry });
      this.skinBox.style.transform = `translateY(${(4 * Math.sin(t * 1.1)).toFixed(1)}px) rotate(${(-5 + 1.5 * Math.sin(t * 0.7)).toFixed(2)}deg)`;
    }
    const n = this.emotes.length;
    const alive = n ? Math.floor(t / 1.1) % n : -1;
    this.emotes.forEach((v, i) => {
      v.draw(i === alive ? t % 1.1 : -1);
      const bob = 4 * Math.sin(t * 1.4 + i * 1.7);
      v.el.style.transform = `translate(${(v.x || 0).toFixed(1)}px, ${((v.y || 0) + bob).toFixed(1)}px) rotate(${v.r || 0}deg)`;
    });
    this.drawEntrance();
  }

  drawEntrance() {
    const c = this.canvas;
    const e = this.pieces.entrance;
    const w = this.w || 0;
    const h = this.h || 0;
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
      c.width = Math.round(w * dpr);
      c.height = Math.round(h * dpr);
      c.style.width = w + 'px';
      c.style.height = h + 'px';
    }
    const ctx = c.getContext('2d');
    if (!ctx) return;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, c.width, c.height);
    if (!e || !w || !h || this.narrow) return;
    ctx.scale(dpr, dpr);
    // played, held a while, gone, and again
    const p = this.t % 6.4;
    const elapsed = p < 2.2 ? p : p < 5.4 ? 2.2 : Math.min(3.8, 2.2 + (p - 5.4) * 1.6);
    const name = this.o.me.name || 'You';
    drawEntrance(ctx, entranceFrame(e.id, elapsed, 0, name, this.accent), {
      w, h, u: this.u, atX: this.middle, atY: 0.3, name, picture: this.picture, pixelArt: e.id === 'pixel',
      art: (piece) => entranceArt(e.id, piece),
    });
  }
}
