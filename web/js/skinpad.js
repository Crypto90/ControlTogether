// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A controller in a player's skin (docs/controller-skins.md) for the page's display on the game
// picture (hud.js), as the app's controls/SkinPad.qml draws it: the skin's pictures stacked
// (skinrender.js), each control's pressed picture while it is pressed, the triggers as far as they
// are pulled, the stick caps where the sticks are. The same size as PadView, side by side with it.

import { el } from './dom.js';
import { spriteNames, spriteSvg } from './skinrender.js';

const BIT = {
  cross: 1 << 0, circle: 1 << 1, square: 1 << 2, triangle: 1 << 3,
  left: 1 << 4, right: 1 << 5, up: 1 << 6, down: 1 << 7,
  l1: 1 << 8, r1: 1 << 9, l3: 1 << 10, r3: 1 << 11,
  options: 1 << 12, share: 1 << 13, touchpad: 1 << 14, home: 1 << 15,
};

/** Each picture once, for every view of the same skin: "<skin id>/<shape>/<picture>" -> its address. */
const urls = new Map();

function pictureUrl(skin, shape, name) {
  const key = skin.id + '/' + skin.version + '/' + shape + '/' + name;
  let url = urls.get(key);
  if (!url) {
    url = URL.createObjectURL(new Blob([spriteSvg(skin, shape, name)], { type: 'image/svg+xml' }));
    urls.set(key, url);
  }
  return url;
}

export class SkinPadView {
  /**
   * @param {object} skin a skin read and checked (skinrender.js)
   * @param {string} shape "ds", "ds4" or "xb"
   * @param {number} factor size relative to PadView's 807 pixels in width
   */
  constructor(skin, shape = 'ds', factor = 0.2) {
    this.skin = skin;
    this.shape = skin.shapes[shape] ? shape : 'ds';
    const drawn = skin.shapes[this.shape];
    this.width = Math.round(807 * factor);
    this.height = Math.round(this.width * drawn.vb[3] / drawn.vb[2]);
    this.unit = this.width / drawn.vb[2];
    this.travel = drawn.travel;
    this.el = el('div', 'pad skin-pad');
    this.el.style.width = this.width + 'px';
    this.el.style.height = this.height + 'px';
    this.pictures = spriteNames(skin, this.shape).map((name) => {
      const img = el('img', 'sprite');
      img.alt = '';
      img.draggable = false;
      img.src = pictureUrl(skin, this.shape, name);
      this.el.append(img);
      return { name, img };
    });
    this.update(null);
  }

  /** @param {{buttons: number, l2: number, r2: number, lx: number, ly: number, rx: number, ry: number}|null} pad */
  update(pad) {
    const p = pad || { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
    const l = this.last;
    if (l && l.buttons === p.buttons && l.l2 === p.l2 && l.r2 === p.r2 && l.lx === p.lx && l.ly === p.ly && l.rx === p.rx && l.ry === p.ry) return;
    this.last = { buttons: p.buttons, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry };
    const down = (name) => (p.buttons & (BIT[name] || 0)) !== 0;
    const move = (x, y) => {
      const vx = Math.max(-1, Math.min(1, (x || 0) / 32767));
      const vy = Math.max(-1, Math.min(1, (y || 0) / 32767));
      if (Math.sqrt(vx * vx + vy * vy) < 0.12) return '';
      return `translate(${(vx * this.travel * this.unit).toFixed(1)}px, ${(vy * this.travel * this.unit).toFixed(1)}px)`;
    };
    for (const { name, img } of this.pictures) {
      let shown = true;
      let opacity = '';
      let transform = '';
      if (name === 'press.l2' || name === 'press.r2') {
        const v = (name === 'press.l2' ? p.l2 : p.r2) || 0;
        shown = v > 2;
        opacity = String(v / 255);
      } else if (name.startsWith('press.')) shown = down(name.slice(6));
      else if (name === 'cap0' || name === 'cap0on') {
        shown = (name === 'cap0on') === down('l3');
        transform = move(p.lx, p.ly);
      } else if (name === 'cap1' || name === 'cap1on') {
        shown = (name === 'cap1on') === down('r3');
        transform = move(p.rx, p.ry);
      }
      img.style.visibility = shown ? 'visible' : 'hidden';
      img.style.opacity = opacity;
      img.style.transform = transform;
    }
  }
}
