// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This week's look's window in the phone, tablet and TV apps (looknotice.js), as the desktop's
// WeeklyLookNotice.qml draws it: a showcase of the look's whole set at once, as one card. The look's
// picture over the whole card (the server's public picture, never its pack), its name at the top left
// as on a poster; its controller skin large in the look's light, playing by itself; its emotes round it
// like stickers, one after another playing; your arrival with its entrance; you with its nameplate;
// each named with a small word; the line and the answers on the picture's dark end. Each piece only
// where the look has it. A preview shows; it never grants: nothing here is worn or sent.
//
// Wide (a tablet, a TV, a phone on its side) it is laid out as the desktop's; narrow (a phone held
// upright) the same pieces stand one over the other: the name, the emotes over the skin, your arrival,
// you.

import { el } from './dom.js';
import { demoPad } from './padshapes.js';
import { SkinPadView } from './skinpad.js';
import { EmoteView } from './emotes.js';
import { onEmotePacks, wantEmotePack } from './emotepacks.js';
import { allPacks } from './emotemotion.js';
import { allEntrances, entranceFrame } from './entrancemotion.js';
import { drawEntrance } from './entrancedraw.js';
import { entranceArt, onEntrances, wantEntrance } from './entrancefiles.js';
import { allPlates } from './nameplates.js';
import { plateFrame, plateName } from './plateview.js';
import { hearing } from './hearing.js';

/** The speaker's two pictures (menu.js's speaker and speaker-off). */
const SPEAKER = '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="M16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12"/>';
const SPEAKER_OFF = '<path d="M4 9v6h4l5 4V5L8 9z"/><path d="m17 9 4 6M21 9l-4 6"/>';

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

/** #rrggbb with an alpha. */
function rgba(hex, a) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16);
  return `rgba(${v(0)}, ${v(1)}, ${v(2)}, ${a})`;
}

/** The look's colour a little lighter, for its small words (as Qt.tint with white at 0.3). */
function light(hex) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => Math.round(parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16) * 0.7 + 255 * 0.3);
  return `rgb(${v(0)}, ${v(1)}, ${v(2)})`;
}

/**
 * The look's own emote pack, entrance and nameplate, where it has them. A look's emote pack and entrance
 * come as signed files (the apps know only the free pack and Pop in), named by the look's id: they are
 * known once their files are here (wantSetPieces asks for them, onSetPieces tells when they come).
 */
export function setPieces(lookId) {
  const pack = allPacks().find((p) => p.id !== 'free' && (p.look === lookId || p.id === lookId)) || null;
  const entrance = allEntrances().find((e) => e.id !== 'hello' && (e.look === lookId || e.id === lookId)) || null;
  // Its nameplate: the one the looks server lists for it (plates.json: its numbers; its pictures come as a file)
  const served = Object.entries(allPlates()).find(([id, p]) => p.look === lookId || id === lookId);
  const plate = served ? served[0] : '';
  return { pack, entrance, plate };
}

/** Asks for a look's emote pack and entrance (their files carry their pictures and motion). */
export function wantSetPieces(lookId) {
  if (!lookId) return;
  wantEmotePack(lookId);
  wantEntrance(lookId);
}

/** Told (`fn()`) when a pack or an entrance has come; returns a function to stop. */
export function onSetPieces(fn) {
  const a = onEmotePacks(() => fn());
  const b = onEntrances(() => fn());
  return () => {
    a();
    b();
  };
}

/** A small word naming a piece. */
const callout = (text) => el('div', 'ls-callout', text);

/**
 * The showcase inside `d` (a dialog.modal-card): call build() once, then set the skin when it has
 * been read, me when the app has said, and stop() when the dialog closes.
 *   look  {id, name, accent, previewUrl, preview, day}
 *   foot  the dialog's foot (note and answers), laid on the picture's dark end
 *   pieces  the look's own (setPieces(look.id)), or others to try the window with
 */
export class WeekShow {
  constructor(d, look, foot, onClose, pieces = setPieces(look.id)) {
    this.d = d;
    this.look = look;
    this.accent = look.accent || '#00f2ff';
    this.me = { name: 'You', picture: null };
    this.skin = null;
    this.view = null;
    this.t = 0;
    this.raf = 0;
    this.last = 0;
    this.pieces = pieces;

    d.classList.add('look-show');
    d.style.setProperty('--accent', this.accent);
    d.style.setProperty('--accent-light', light(this.accent));

    // The look's picture over the whole card, and its shade
    this.back = el('div', 'ls-back');
    this.picture = el('img', 'ls-picture');
    this.picture.alt = '';
    this.picture.hidden = true;
    this.picture.addEventListener('load', () => { this.picture.hidden = false; });
    this.shade = el('div', 'ls-shade');
    this.back.append(this.picture, this.shade);

    this.hero = el('div', 'ls-hero');
    this.canvas = el('canvas', 'ls-entrance');
    this.canvas.setAttribute('aria-hidden', 'true');

    const titles = el('div', 'ls-titles');
    const kicker = el('div', 'ls-kicker', look.day ? `New this week · ${String(look.day).toUpperCase()}` : 'New this week');
    const h = el('h2', 'ls-name', look.name || '');
    h.id = 'notice-title';
    const line = el('p', 'ls-line', 'Scenes, alerts and music, with a set to match');
    titles.append(kicker, h, line);

    this.skinBox = el('div', 'ls-skin');
    this.skinWord = callout('');
    this.skinWord.hidden = true;

    // Its emotes and its entrance (drawn once their files are here)
    this.emotes = [];
    this.emoteBox = el('div', 'ls-emotes');
    this.emoteWord = callout('');
    this.entranceWord = callout('');
    this.drawPieces();

    // You, with its nameplate
    this.you = el('div', 'ls-you');
    this.you.hidden = !this.pieces.plate;
    const youWord = callout('Nameplate');
    const row = el('div', 'ls-you-row');
    this.avatar = el('div', 'ls-avatar');
    this.youName = el('span', 'ls-you-name', 'You');
    row.append(this.avatar, this.youName);
    this.you.append(youWord, row);

    const x = el('button', 'ls-x');
    x.type = 'button';
    x.setAttribute('aria-label', 'Close');
    x.textContent = '×';
    x.addEventListener('click', onClose);

    // Its music, off at first (never by itself): the same piece of it the shop's banner plays with Listen (the
    // desktop's WeeklyLookNotice.qml), one sound at a time with the previews, stopped as the window closes.
    // setMusic() gives what fetches it (looknotice.js); without, no speaker
    this.musicOf = null;
    this.audio = null;
    this.speaker = el('button', 'ls-sound');
    this.speaker.type = 'button';
    this.speaker.setAttribute('aria-label', 'Its music');
    this.speaker.addEventListener('click', () => this.toggleMusic());
    this.setPlaying(false);

    this.hero.append(this.canvas, titles, this.skinBox, this.skinWord, this.emoteBox, this.emoteWord,
      this.entranceWord, this.you, this.speaker, x);
    foot.classList.add('ls-foot');
    d.append(this.back, this.hero, foot);

    if (look.preview && look.previewUrl) this.picture.src = look.previewUrl;
    this.drawYou();
    this.resize = () => this.layout();
    window.addEventListener('resize', this.resize);
    // The look's emote pack and entrance: asked for, drawn as they come
    wantSetPieces(look.id);
    this.stopPieces = onSetPieces(() => this.piecesChanged());
  }

  /** What fetches the look's music (an object URL, or '' without): the speaker shows with it. */
  setMusic(musicOf) {
    this.musicOf = typeof musicOf === 'function' ? musicOf : null;
    this.setPlaying(false);
  }

  /** The speaker as the music is: off, coming, or playing. */
  setPlaying(on, coming = false) {
    this.speaker.hidden = !this.musicOf;
    this.speaker.classList.toggle('on', !!on);
    this.speaker.setAttribute('aria-pressed', String(!!on));
    this.speaker.title = coming ? 'Coming…' : on ? 'Stop the music' : 'Listen to its music';
    this.speaker.innerHTML = `<svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${on ? SPEAKER : SPEAKER_OFF}</svg>`;
  }

  /** Its music on, or off again (a second click). */
  async toggleMusic() {
    if (this.audio) {
      this.stopMusic();
      return;
    }
    if (!this.musicOf) return;
    hearing.stop();
    const audio = new Audio();
    this.audio = audio;
    this.setPlaying(true, true);
    const url = await this.musicOf(this.look.id).catch(() => '');
    // closed or stopped meanwhile
    if (this.audio !== audio) return;
    if (!url) {
      this.stopMusic();
      return;
    }
    audio.src = url;
    audio.volume = 0.7;
    audio.addEventListener('ended', () => this.stopMusic());
    audio.play().then(() => this.audio === audio && this.setPlaying(true), () => this.stopMusic());
  }

  stopMusic() {
    if (this.audio) this.audio.pause();
    this.audio = null;
    this.setPlaying(false);
  }

  /** The emotes (one view each) and the words of the emotes and the entrance, for the pieces now. */
  drawPieces() {
    const pack = this.pieces.pack;
    this.emotes = pack ? pack.emotes.map((e, i) => {
      const v = new EmoteView(48);
      v.set(pack.id, e.id, i);
      v.el.classList.add('ls-emote');
      return v;
    }) : [];
    this.emoteBox.replaceChildren(...this.emotes.map((v) => v.el));
    this.emoteWord.textContent = pack ? `${pack.emotes.length} emotes` : '';
    this.emoteWord.hidden = !pack;
    this.entranceWord.textContent = this.pieces.entrance ? `Entrance · ${this.pieces.entrance.name}` : '';
    this.entranceWord.hidden = !this.pieces.entrance;
  }

  /** A pack or an entrance has come: the look's own now. */
  piecesChanged() {
    const now = setPieces(this.look.id);
    if (now.pack === this.pieces.pack && now.entrance === this.pieces.entrance) return;
    this.pieces = Object.assign({}, this.pieces, { pack: now.pack, entrance: now.entrance });
    this.drawPieces();
    this.layout();
  }

  /** Lays the pieces out for the card's width, and starts the clock. */
  start() {
    this.layout();
    if (calm()) {
      this.t = 2.2;
      this.frame();
      return;
    }
    const step = (now) => {
      this.raf = requestAnimationFrame(step);
      if (this.last && now - this.last < 30) return;
      this.t += this.last ? Math.min(0.1, (now - this.last) / 1000) : 0;
      this.last = now;
      this.frame();
    };
    this.raf = requestAnimationFrame(step);
  }

  stop() {
    cancelAnimationFrame(this.raf);
    this.raf = 0;
    this.stopMusic();
    if (this.stopPieces) this.stopPieces();
    window.removeEventListener('resize', this.resize);
    if (this.plateCanvas && this.plateCanvas.stop) this.plateCanvas.stop();
  }

  /** The look's skin, read from its file: large in front, in the look's light. */
  setSkin(found, shape) {
    if (!found) return;
    this.skin = found;
    this.shape = shape;
    this.skinWord.textContent = `Controller skin · ${found.name}`;
    this.skinWord.hidden = false;
    this.layout();
  }

  /** Your name and picture, as the app says them. */
  setMe(me) {
    this.me = { name: (me && me.name) || 'You', picture: null };
    if (me && me.avatar) {
      const img = new Image();
      img.src = me.avatar;
      this.me.picture = img;
    }
    this.drawYou();
  }

  /** The look's nameplate has come with the server's list. */
  platesChanged() {
    const plate = setPieces(this.look.id).plate;
    if (plate === this.pieces.plate) return;
    this.pieces.plate = plate;
    this.you.hidden = !plate;
    this.drawYou();
    this.layout();
  }

  drawYou() {
    this.youName.textContent = this.me.name;
    plateName(this.youName, this.pieces.plate);
    this.avatar.replaceChildren();
    if (this.me.picture) {
      const img = el('img', '');
      img.alt = '';
      img.src = this.me.picture.src;
      this.avatar.append(img);
    } else {
      this.avatar.append(el('span', 'ls-avatar-letter', (this.me.name || '?').slice(0, 1).toUpperCase()));
    }
    if (this.plateCanvas && this.plateCanvas.stop) this.plateCanvas.stop();
    this.plateCanvas = null;
    if (this.pieces.plate && this.size) {
      this.plateCanvas = plateFrame(this.pieces.plate, this.size.avatar, { always: !calm() });
      if (this.plateCanvas) this.avatar.append(this.plateCanvas);
    }
  }

  /** Where everything stands, for the card's width now. */
  layout() {
    const w = this.d.clientWidth;
    if (!w) return;
    const wide = w >= 560;
    const h = Math.round(wide ? w * 0.62 : w * 1.62);
    this.wide = wide;
    this.w = w;
    this.h = h;
    this.hero.style.height = h + 'px';
    this.d.classList.toggle('ls-wide', wide);

    // Wide as the desktop's; upright the skin in the middle, the emotes over it, you under it
    const L = wide
      ? { sx: 0.66, sy: 0.56, sw: 0.4, rx: 0.27, ry: 0.4, a0: 222, a1: 395, es: 0.07, ex: 0.245, ey: 0.5, eu: 0.085 * h / w }
      : { sx: 0.5, sy: 0.49, sw: 0.56, rx: 0.42, ry: 0.17, a0: 196, a1: 344, es: 0.1, ex: 0.5, ey: 0.77, eu: 0.085 };
    this.L = L;
    const avatar = Math.round(wide ? h * 0.15 : w * 0.15);
    const changed = !this.size || this.size.avatar !== avatar;
    this.size = { avatar };
    this.avatar.style.width = this.avatar.style.height = avatar + 'px';
    this.youName.style.fontSize = Math.round(wide ? h * 0.06 : w * 0.065) + 'px';
    this.d.style.setProperty('--name-size', Math.round(wide ? h * 0.13 : w * 0.12) + 'px');
    if (changed) this.drawYou();

    // The skin, its middle at (sx, sy)
    const cx = w * L.sx;
    const cy = h * L.sy;
    this.cx = cx;
    this.cy = cy;
    if (this.skin) {
      const factor = (w * L.sw) / 807;
      if (!this.view || Math.abs(this.view.width - Math.round(807 * factor)) > 1) {
        this.view = new SkinPadView(this.skin.skin, this.shape, factor);
        this.skinBox.replaceChildren(this.view.el);
      }
      this.skinBox.style.left = Math.round(cx - this.view.width / 2) + 'px';
      this.skinBox.style.top = Math.round(cy - this.view.height / 2) + 'px';
      this.skinWord.style.top = Math.round(cy + this.view.height / 2 + 12) + 'px';
      this.skinWord.style.left = Math.round(cx) + 'px';
    }

    // The emotes on their ring
    const n = this.emotes.length;
    const size = Math.round(w * L.es);
    this.emotes.forEach((v, i) => {
      const s = Math.round(size * (i % 2 ? 0.88 : 1));
      v.setSize(s);
      const a = (L.a0 + (L.a1 - L.a0) * i / Math.max(1, n - 1)) * Math.PI / 180;
      v.x = cx + w * L.rx * Math.cos(a) - s / 2;
      v.y = cy + h * L.ry * Math.sin(a) - s / 2;
      v.r = (i % 3 - 1) * 8;
    });
    this.emoteWord.style.left = Math.round(cx) + 'px';
    this.emoteWord.style.top = Math.round(cy - h * L.ry - size * 0.5 - 22) + 'px';

    // Your arrival, and you
    const u = Math.round(w * L.eu);
    this.u = u;
    this.entranceWord.style.left = wide ? '24px' : Math.round(w * L.ex) + 'px';
    this.entranceWord.classList.toggle('ls-left', wide);
    this.entranceWord.style.top = Math.round(h * L.ey - u * 1.05 - 20) + 'px';

    // The shade: dark from the left and at the top left (every picture's own words are there), the
    // look's light where the skin stands, dark toward the card's end
    const full = this.d.clientHeight || h + 90;
    const sxp = (cx / w) * 100;
    const syp = (cy / full) * 100;
    const dark = 'rgba(6, 5, 14,';
    this.shade.style.background = [
      `radial-gradient(${w * 0.36}px ${w * 0.36}px at ${sxp}% ${syp}%, ${rgba(this.accent, 0.4)}, ${rgba(this.accent, 0.1)} 55%, transparent)`,
      `linear-gradient(180deg, transparent ${(h * 0.66 / full) * 100}%, ${dark} 0.6) ${(h / full) * 100}%, ${dark} 0.9) 100%)`,
      `radial-gradient(${w * 0.6}px ${w * 0.6}px at 24% ${(h * 0.2 / full) * 100}%, ${dark} 0.98), ${dark} 0.95) 75%, transparent)`,
      wide ? `linear-gradient(90deg, ${dark} 0.92), ${dark} 0.72) 42%, ${dark} 0.35) 75%, ${dark} 0.2))`
        : `linear-gradient(180deg, ${dark} 0.74), ${dark} 0.52) 30%, ${dark} 0.64) 60%, ${dark} 0.82))`,
    ].join(', ');
    this.frame();
  }

  /** One moment: the skin playing, the emotes bobbing and one of them playing, your arrival. */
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
    if (!e || !w || !h) return;
    ctx.scale(dpr, dpr);
    // played, held a while, gone, and again
    const p = this.t % 6.4;
    const elapsed = p < 2.2 ? p : p < 5.4 ? 2.2 : Math.min(3.8, 2.2 + (p - 5.4) * 1.6);
    const name = this.me.name || 'You';
    drawEntrance(ctx, entranceFrame(e.id, elapsed, 0, name, this.accent), {
      w, h, u: this.u, atX: this.L.ex, atY: this.L.ey, name, picture: this.me.picture, pixelArt: e.id === 'pixel',
      art: (piece) => entranceArt(e.id, piece),
    });
  }
}
