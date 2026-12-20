// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The look in use on a stage, its whole set, on Settings › Stream scenes in the phone, tablet and TV
// apps (livesettings.html), as the desktop's LookSetStage.qml and LookSetPieces.qml show it: the look's
// picture as a screen standing on the stage's floor, its controller skin standing beside it and
// playing by itself, you as everybody sees you with it (your picture in its nameplate, your name in its
// colours, its emotes rising from you), its entrance playing over the screen as the look comes on, and
// under it the set's pieces named, "coming" where the look has none yet. A preview shows; it never
// grants: nothing here is worn or sent.

import { el } from '../dom.js';
import { demoPad, shapeOfKind } from '../padshapes.js';
import { SkinPadView } from '../skinpad.js';
import { readSkinBody } from '../skinrender.js';
import { EmoteView } from '../emotes.js';
import { entranceFrame, ENTRANCE_SECONDS } from '../entrancemotion.js';
import { drawEntrance } from '../entrancedraw.js';
import { entranceArt } from '../entrancefiles.js';
import { plateFrame, plateName } from '../plateview.js';
import { onSetPieces, setPieces, wantSetPieces } from '../weekshow.js';
import { lookCall } from './lookstore.js';
import { skinOfLook } from './lookpacks.js';
import { setMe, wantSetFiles } from './setfiles.js';

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

/** The controller the skin stands on: the shape chosen under Controller skins, else the one held, else the PS5's. */
async function padShape() {
  const r = await lookCall('shape', {}, 5000);
  if (r && ['ds', 'ds4', 'xb'].includes(r.shape)) return r.shape;
  const kinds = r && Array.isArray(r.held) ? r.held.map((k) => Number(k) || 3) : [];
  const held = kinds.includes(1) ? 1 : kinds.length ? kinds[0] : 0;
  return held ? shapeOfKind(held) : 'ds';
}

/**
 * The stage and the set's pieces under it. `look()` gives the look in use ({id, name, colors,
 * previewUrl}) or null for the app's own; `skins()` the skins' list (the looks' own: family "look");
 * `listed(id)` the look as the project's list has it ({kofi, shopUrl, earned}) or null.
 * update() when the look may have changed.
 */
export class SetStage {
  constructor({ look, skins, listed = () => null }) {
    this.look = look;
    this.skins = skins;
    this.listed = listed;
    this.id = null;
    this.me = { name: 'You', picture: null };
    this.view = null;
    this.raf = 0;
    this.started = 0;

    this.el = el('div', 'ss-wrap');
    this.stage = el('div', 'ss-stage');
    this.screen = el('div', 'ss-screen');
    this.picture = el('img', 'ss-picture');
    this.picture.alt = '';
    this.picture.hidden = true;
    this.picture.addEventListener('load', () => { this.picture.hidden = false; });
    this.canvas = el('canvas', 'ss-entrance');
    this.canvas.setAttribute('aria-hidden', 'true');
    this.screen.append(this.picture, this.canvas);

    this.you = el('div', 'ss-you');
    this.avatar = el('div', 'ss-avatar');
    this.youName = el('span', 'ss-you-name', 'You');
    this.emote = new EmoteView(64);
    this.emote.el.classList.add('ss-emote');
    this.you.append(this.avatar, this.youName, this.emote.el);

    this.skinBox = el('div', 'ss-skin');
    this.status = el('div', 'ss-status');
    this.statusDot = el('span', 'ss-status-dot');
    this.statusText = el('span', '', '');
    this.status.append(this.statusDot, this.statusText);

    this.stage.append(this.screen, this.you, this.skinBox, this.status);
    this.piecesHead = el('div', 'ss-pieces-head', "In this look's set");
    this.pieces = el('div', 'ss-pieces');
    // Use the whole set: what of it is one's own, in use at once (each stays changeable on its own)
    this.use = el('div', 'ss-use');
    const useText = el('div', 'ss-use-text');
    this.useTitle = el('div', 'ss-use-title', 'Use the whole set');
    this.useLine = el('div', 'ss-use-line', '');
    useText.append(this.useTitle, this.useLine);
    this.useButton = el('button', 'ss-use-button', 'Use the set');
    this.useButton.type = 'button';
    this.useButton.addEventListener('click', () => this.useSet());
    // The look's Ko-fi item: the full set, or each missing piece on its own
    this.getButton = el('button', 'ss-get-button', 'Get the full set');
    this.getButton.type = 'button';
    this.getButton.hidden = true;
    this.getButton.addEventListener('click', () => {
      const l = this.listed(this.id) || {};
      if (l.kofi) lookCall('open', { url: l.shopUrl || `https://ko-fi.com/s/${encodeURIComponent(l.kofi)}` });
    });
    const buttons = el('div', 'ss-use-buttons');
    buttons.append(this.getButton, this.useButton);
    this.use.append(useText, buttons);
    this.use.hidden = true;
    this.el.append(this.stage, this.piecesHead, this.pieces, this.use);

    this.stopTold = wantSetFiles((what) => {
      if (what === 'me') this.setMe(setMe());
      else {
        this.id = null;
        this.update();
      }
    });
    if (setMe()) this.setMe(setMe());
    this.resize = () => this.layout();
    window.addEventListener('resize', this.resize);
    this.update();
  }

  setMe(me) {
    this.me = { name: (me && me.name) || 'You', picture: null };
    if (me && me.avatar) {
      const img = new Image();
      img.src = me.avatar;
      this.me.picture = img;
    }
    this.drawYou();
  }

  /** The look in use now: its pieces, its picture, its skin; its entrance plays as it comes on. */
  update() {
    const look = this.look();
    const id = look ? look.id : '';
    if (id === this.id) {
      // The skins' list came after the look: its skin now
      if (id && !this.skin && this.skinAsked !== id) this.loadSkin(id);
      return;
    }
    this.id = id;
    this.el.hidden = !id;
    if (!id) {
      this.stop();
      return;
    }
    this.accent = (look.colors || {}).accent || '#00f2ff';
    this.el.style.setProperty('--accent', this.accent);
    this.screen.style.background = (look.colors || {}).ground || '#0c0a1d';
    this.statusText.textContent = `${look.name} · in use`;
    this.set = setPieces(id);
    // Its emote pack and entrance come as files: asked for, drawn as they come
    wantSetPieces(id);
    if (!this.stopPieces) this.stopPieces = onSetPieces(() => this.piecesChanged());
    this.picture.hidden = true;
    if (look.previewUrl) this.picture.src = look.previewUrl;
    else this.picture.removeAttribute('src');
    this.view = null;
    this.skinBox.replaceChildren();
    this.skin = null;
    this.skinAsked = '';
    this.drawYou();
    this.drawPieces(null);
    this.state = null;
    this.drawUse();
    this.loadSkin(id);
    this.askState();
    this.started = performance.now();
    this.emotesFrom = this.started;
    this.layout();
    this.start();
  }

  /** A pack or an entrance has come: the look's own now. */
  piecesChanged() {
    if (!this.id) return;
    const now = setPieces(this.id);
    if (now.pack === this.set.pack && now.entrance === this.set.entrance) return;
    this.set = Object.assign({}, this.set, { pack: now.pack, entrance: now.entrance });
    this.drawYou();
    this.drawPieces(this.skin ? this.skin.name : null);
    this.askState();
    this.layout();
  }

  async loadSkin(id) {
    const listed = this.listed(id);
    const s = skinOfLook(this.skins(), listed ? [Object.assign({ id }, listed)] : [], id);
    if (!s) return;
    this.skinAsked = id;
    const [f, shape] = await Promise.all([lookCall('skinFile', { id: s.id, version: s.version }, 60000), padShape()]);
    const read = f && f.ok ? await readSkinBody(bytes(f.data)) : null;
    if (!read || !read.skin || this.id !== id) return;
    this.skin = { name: s.name, skin: read.skin, shape };
    this.skinEntry = s;
    this.drawPieces(s.name);
    this.askState();
    this.layout();
  }

  drawYou() {
    const plate = this.set ? this.set.plate : '';
    this.you.hidden = !this.set || (!plate && !this.set.pack);
    this.youName.textContent = this.me.name;
    plateName(this.youName, plate);
    this.avatar.replaceChildren();
    if (this.me.picture) {
      const img = el('img', '');
      img.alt = '';
      img.src = this.me.picture.src;
      this.avatar.append(img);
    } else {
      this.avatar.append(el('span', 'ss-avatar-letter', (this.me.name || '?').slice(0, 1).toUpperCase()));
    }
    if (this.plateCanvas && this.plateCanvas.stop) this.plateCanvas.stop();
    this.plateCanvas = null;
    if (plate && this.avatarSize) {
      this.plateCanvas = plateFrame(plate, this.avatarSize, { always: !calm() });
      if (this.plateCanvas) this.avatar.append(this.plateCanvas);
    }
  }

  /** The set's pieces, named: ✓ where the look has it, ▶ what plays here, "coming" where it has none yet. */
  drawPieces(skinName) {
    const s = this.set || {};
    const list = [
      { label: 'Scenes, alerts and music', has: true },
      { label: skinName ? `Controller skin: ${skinName}` : 'Controller skin', has: !!skinName },
      { label: 'Nameplate', has: !!s.plate },
      { label: s.pack ? (s.pack.emotes.length === 1 ? '1 emote' : `${s.pack.emotes.length} emotes`) : 'Emotes', has: !!s.pack, play: 'emote' },
      { label: s.entrance ? `Entrance: ${s.entrance.name}` : 'Entrance', has: !!s.entrance, play: 'entrance' },
    ];
    this.pieces.replaceChildren(...list.map((p) => {
      const chip = el(p.play && p.has ? 'button' : 'span', `ss-piece${p.has ? '' : ' coming'}`,
        (p.has ? (p.play ? '▶ ' : '✓ ') : '') + p.label + (p.has ? '' : ' · coming'));
      if (p.play && p.has) {
        chip.type = 'button';
        chip.addEventListener('click', () => {
          // Plays it again: the entrance from its start, the next emote now
          const now = performance.now();
          if (p.play === 'entrance') this.started = now;
          else this.emotesFrom = now - 1000 - 4000 * (Math.max(0, Math.floor(((now - this.emotesFrom) / 1000 - 1) / 4)) + 1);
        });
      }
      return chip;
    }));
  }

  /** What the app is asked about the set's pieces: their ids (the skin's with its version). */
  setArgs() {
    const s = this.set || {};
    const listed = this.listed(this.id);
    const k = this.skinEntry || skinOfLook(this.skins(), listed ? [Object.assign({ id: this.id }, listed)] : [], this.id);
    return { skin: k ? k.id : '', version: k ? Number(k.version) || 0 : 0, skinEarned: !!(k && k.earned),
      plate: s.plate || '', pack: s.pack ? s.pack.id : '' };
  }

  /** Whether each piece is one's own and in use (the app knows: proofs, the supporter key, what is chosen). */
  async askState() {
    const id = this.id;
    const r = await lookCall('setState', this.setArgs(), 10000);
    if (this.id !== id) return;
    this.state = r && r.ok ? r : null;
    this.drawUse();
  }

  async useSet() {
    const id = this.id;
    this.useButton.disabled = true;
    const r = await lookCall('useSet', this.setArgs(), 10000);
    if (this.id !== id) return;
    this.state = r && r.ok ? r : this.state;
    this.drawUse(!!(r && r.ok));
  }

  /** Use the whole set: its title, a line saying what it puts on and what is not one's own yet, the button. */
  drawUse(justUsed = false) {
    const look = this.look();
    const st = this.state;
    const s = this.set || {};
    const pieces = [
      { key: 'skin', has: !!this.setArgs().skin, name: 'controller skin' },
      { key: 'plate', has: !!s.plate, name: 'nameplate' },
      { key: 'pack', has: !!s.pack, name: 'emotes' },
    ].filter((p) => p.has);
    if (!look || !st || !pieces.length) {
      this.use.hidden = true;
      return;
    }
    const owned = pieces.filter((p) => st[p.key] && st[p.key].owned);
    const notOwned = pieces.filter((p) => !(st[p.key] && st[p.key].owned));
    const toUse = owned.filter((p) => !st[p.key].inUse);
    const list = (xs) => (xs.length < 2 ? xs.map((p) => p.name).join('') : `${xs.slice(0, -1).map((p) => p.name).join(', ')} and ${xs[xs.length - 1].name}`);
    this.use.hidden = false;
    let line = `${look.name}'s ${list(pieces)} at once, with its look. Each stays changeable on its own.`;
    const l = this.listed(this.id) || {};
    if (notOwned.length) line += ` Not yours yet: the ${list(notOwned)}.`;
    if (!owned.length) line = `${look.name}'s ${list(pieces)} aren't yours yet: they come with the look's set.`;
    // Kindred: earned with friends, never sold
    if (notOwned.length && l.earned) line += " They're earned, never sold: bring 3 friends (Friends › Bring your friends).";
    this.useLine.textContent = line;
    this.getButton.hidden = !(notOwned.length && !l.earned && l.kofi);
    this.useButton.disabled = !toUse.length;
    this.useButton.textContent = toUse.length ? 'Use the set' : owned.length ? (justUsed ? 'Done' : 'In use') : 'Not yours yet';
  }

  /** Where everything stands, for the stage's width now (LookSetStage.qml's measures). */
  layout() {
    const w = this.stage.clientWidth;
    if (!w) return;
    const h = Math.round(Math.max(260, Math.min(400, w * 0.46)));
    this.stage.style.height = h + 'px';
    const sh = Math.round(h - h * 0.19 - 20);
    const sw = Math.min(w - 24, Math.round((sh - 4) * 16 / 9) + 4);
    const shh = Math.round((sw - 4) * 9 / 16) + 4;
    const sx = Math.round((w - sw) / 2);
    const sy = Math.round(h * 0.11);
    Object.assign(this.screen.style, { left: sx + 'px', top: sy + 'px', width: sw + 'px', height: shh + 'px' });
    this.stage.style.setProperty('--floor', `${sy + shh + 4}px`);
    this.stage.style.setProperty('--floor-w', `${sw * 0.62 * 2}px`);
    this.sw = sw - 4;
    this.sh = shh - 4;

    const u = h / 400;
    const avatar = Math.round(44 * u);
    if (avatar !== this.avatarSize) {
      this.avatarSize = avatar;
      this.drawYou();
    }
    this.avatar.style.width = this.avatar.style.height = avatar + 'px';
    this.youName.style.fontSize = Math.round(17 * u) + 'px';
    Object.assign(this.you.style, {
      left: Math.max(14, sx - 46 * u) + 'px',
      top: Math.round(sy + shh - 64 * u + 18 * u) + 'px',
      height: Math.round(64 * u) + 'px',
      padding: `0 ${Math.round(16 * u)}px 0 ${Math.round(12 * u)}px`,
      gap: Math.round(14 * u) + 'px',
    });
    this.emote.setSize(Math.round(84 * u));
    this.emote.el.style.left = Math.round(12 * u + avatar / 2 - 42 * u) + 'px';
    this.emote.el.style.top = Math.round(-84 * u * 0.92) + 'px';

    if (this.skin) {
      const factor = Math.min(0.26, h / 1500);
      if (!this.view || Math.abs(this.view.width - Math.round(807 * factor)) > 1) {
        this.view = new SkinPadView(this.skin.skin, this.skin.shape, factor);
        this.skinBox.replaceChildren(this.view.el);
      }
      this.skinBox.style.left = Math.round(Math.min(w - this.view.width - 10, sx + sw - this.view.width * 0.55)) + 'px';
      this.skinBox.style.top = Math.round(h - this.view.height - 6) + 'px';
    }
  }

  start() {
    if (this.raf || typeof requestAnimationFrame !== 'function') return;
    let last = 0;
    const step = (now) => {
      // Gone from the page (another page of Settings): no more frames
      if (!this.el.isConnected && last) {
        this.raf = 0;
        return;
      }
      this.raf = requestAnimationFrame(step);
      if (last && now - last < 33) return;
      if (!last) this.layout();
      last = now;
      this.frame(now);
    };
    this.raf = requestAnimationFrame(step);
  }

  stop() {
    cancelAnimationFrame(this.raf);
    this.raf = 0;
  }

  /** One moment: the controller plays by itself, one of the look's emotes rises every four seconds, the entrance plays once. */
  frame(now) {
    const still = calm();
    const t = now / 1000;
    if (this.view) {
      const p = still ? null : demoPad(t);
      this.view.update(p ? { buttons: p.b, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry } : null);
    }
    const since = (now - this.emotesFrom) / 1000 - 1;
    const pack = this.set && this.set.pack;
    if (pack) {
      const i = Math.max(0, Math.floor(since / 4));
      const at = !still && since >= 0 && since % 4 < 2.4 ? since % 4 : -1;
      this.emote.set(pack.id, (pack.emotes[i % pack.emotes.length] || {}).id || '', i);
      this.emote.el.hidden = at < 0;
      if (at >= 0) this.emote.draw(at);
    } else {
      this.emote.el.hidden = true;
    }
    this.drawEntrance(still ? -1 : (now - this.started) / 1000);
  }

  drawEntrance(elapsed) {
    const c = this.canvas;
    const w = this.sw || 0;
    const h = this.sh || 0;
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
      c.width = Math.round(w * dpr);
      c.height = Math.round(h * dpr);
    }
    const ctx = c.getContext('2d');
    if (!ctx) return;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, c.width, c.height);
    const e = this.set && this.set.entrance;
    if (!e || !w || !h || elapsed < 0 || elapsed > ENTRANCE_SECONDS) return;
    ctx.scale(dpr, dpr);
    const name = this.me.name || 'You';
    drawEntrance(ctx, entranceFrame(e.id, elapsed, 0, name, this.accent), {
      w, h, u: Math.min(h * 0.08, w / 7.4), atY: 0.3, name, picture: this.me.picture, pixelArt: e.id === 'pixel',
      art: (piece) => entranceArt(e.id, piece),
    });
  }
}
