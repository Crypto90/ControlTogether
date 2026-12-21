// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances on the page and the phones' display (docs/entrances.md), as the app draws them
// (gui/src/qml/controls/EntranceView.qml): a canvas over the game picture on which each arrival plays
// its frames (entrancemotion.js, drawn by entrancedraw.js), with its sound, one after another as people
// come in.

import { ENTRANCE_SECONDS, entranceFrame } from './entrancemotion.js';
import { drawEntrance } from './entrancedraw.js';
import { entranceArt, entranceFont, entranceReady, entranceSound, onEntrances, wantEntrance } from './entrancefiles.js';

/**
 * The entrances of a session: a canvas over the game picture. play() queues an arrival; one plays at
 * a time, as in the app, each with its sound (unless muted). An entrance whose file has not come yet
 * waits for it a moment, then plays as Pop in.
 */
export class EntranceLayer {
  constructor() {
    this.el = document.createElement('canvas');
    this.el.className = 'entrance-layer';
    this.el.setAttribute('aria-hidden', 'true');
    this.queue = [];
    this.now = null;
    this.raf = 0;
    this.muted = false;
    this.volume = 0.8;
    this.atY = 0.3;
    /** How large it is drawn, from the canvas' width and height; its banner is a little over seven of these wide. */
    this.unit = (w, h) => Math.min(h * 0.08, w / 7.4);
    this.pictures = new Map();
    this.stopWaiting = onEntrances(() => this.kick());
  }

  /** Somebody came in: {entrance, name, picture (url), accent, seed}. */
  play(who) {
    // a look's entrance may not be known yet: it is fetched, and plays once its file is here (or Pop in)
    const id = typeof who.entrance === 'string' && /^[a-z0-9-]{1,32}$/.test(who.entrance) ? who.entrance : 'hello';
    if (id !== 'hello') wantEntrance(id);
    this.queue.push(Object.assign({}, who, { entrance: id, asked: performance.now() }));
    if (this.queue.length > 6) this.queue.splice(0, this.queue.length - 6);
    this.kick();
  }

  /** Stops what plays and forgets the queue (the session ended). */
  clear() {
    this.queue = [];
    this.now = null;
    cancelAnimationFrame(this.raf);
    this.raf = 0;
    this.draw(null);
  }

  kick() {
    if (!this.raf) this.raf = requestAnimationFrame((t) => this.tick(t));
  }

  picture(url) {
    if (!url) return null;
    let img = this.pictures.get(url);
    if (!img) {
      img = new Image();
      img.src = url;
      this.pictures.set(url, img);
      if (this.pictures.size > 32) this.pictures.delete(this.pictures.keys().next().value);
    }
    return img;
  }

  tick(t) {
    this.raf = 0;
    if (!this.now && this.queue.length) {
      const next = this.queue[0];
      // its file a moment to come; then Pop in rather than nothing
      if (!entranceReady(next.entrance) && t - next.asked < 1500) {
        this.raf = requestAnimationFrame((x) => this.tick(x));
        return;
      }
      this.queue.shift();
      if (!entranceReady(next.entrance)) next.entrance = 'hello';
      this.now = Object.assign(next, { start: t, img: this.picture(next.picture) });
      if (!this.muted) {
        const url = entranceSound(next.entrance);
        if (url) {
          const a = new Audio(url);
          a.volume = this.volume;
          a.play().catch(() => {});
        }
      }
    }
    if (!this.now) {
      this.draw(null);
      return;
    }
    const elapsed = (t - this.now.start) / 1000;
    if (elapsed > ENTRANCE_SECONDS) {
      this.now = null;
      this.draw(null);
      if (this.queue.length) this.kick();
      return;
    }
    this.draw(elapsed);
    this.raf = requestAnimationFrame((x) => this.tick(x));
  }

  draw(elapsed) {
    const c = this.el;
    const w = c.clientWidth;
    const h = c.clientHeight;
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
      c.width = Math.round(w * dpr);
      c.height = Math.round(h * dpr);
    }
    const ctx = c.getContext('2d');
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, c.width, c.height);
    if (elapsed === null || !this.now || !w || !h) return;
    ctx.scale(dpr, dpr);
    const n = this.now;
    // the banner a twelfth of the picture's height, never so wide that it leaves it
    const u = this.unit(w, h);
    drawEntrance(ctx, entranceFrame(n.entrance, elapsed, n.seed || 0, n.name || '', n.accent || '#8c52ff'), {
      w, h, u, atY: this.atY, name: n.name || '', picture: n.img, pixelArt: n.entrance === 'pixel',
      art: (piece) => entranceArt(n.entrance, piece), lookFont: entranceFont(n.entrance),
    });
  }
}
