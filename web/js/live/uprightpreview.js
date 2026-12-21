// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live stream's upright picture as the settings show it (the desktop's qml/scenes/UprightPreview.qml): a phone
// with four people of the app's own in it, laid out as chosen by the stream's own display (uprighthud.js), over a
// game cut as the app cuts it. Shaded is about where TikTok and YouTube lay their own things over it. The game can
// be dragged to the part that shows.

import { el } from '../dom.js';
import { qr } from './bridge.js';
import { UPRIGHT_CHAT, UPRIGHT_CHAT_RIGHT, UPRIGHT_FOOT, UPRIGHT_H, UPRIGHT_TOP, UPRIGHT_W } from './uprightlayout.js';
import { UprightHud, uprightChoices, uprightCut } from './uprighthud.js';

const PICTURES = 'live/preview';
const PEOPLE = [['Nova', 'nova', 'PS5 (galactic purple)'], ['Mika', 'mika', 'PS5 (starlight blue)'], ['Leo', 'leo', 'PS5 (chroma teal)'],
  ['Ava', 'ava', 'PS5 (nova pink)']];
const ADDRESS = 'play.controltogether.com';

let code = null; // the QR code as the card shows it, made once
const codeUrl = () => (code = code || qr(`https://${ADDRESS}`).then((svg) => (svg ? `data:image/svg+xml;charset=utf-8,${encodeURIComponent(svg)}` : '')));

/** Where a drag of (dx, dy) game units puts the middle of the part, 0..100 each, held inside the 16 x 9 game. */
export function draggedTo(part, dx, dy) {
  const mx = part.x + part.w / 2 - dx;
  const my = part.y + part.h / 2 - dy;
  return {
    x: Math.round(Math.max(part.w / 2, Math.min(16 - part.w / 2, mx)) / 16 * 100),
    y: Math.round(Math.max(part.h / 2, Math.min(9 - part.h / 2, my)) / 9 * 100),
  };
}

export class UprightPreview {
  /**
   * @param {{values: function(string): any, width: number, only?: string, onMoved?: function(number, number): void}} o
   *   only: one layout whatever is chosen, small, without the shading; onMoved: the part of the game that shows
   */
  constructor(o) {
    this.o = o;
    this.scale = o.width / UPRIGHT_W;
    this.el = el('div', `upright-preview${o.only ? ' small' : ''}`);
    this.el.style.width = `${o.width}px`;
    this.el.style.height = `${Math.round(o.width * UPRIGHT_H / UPRIGHT_W)}px`;
    if (!o.only) {
      this.el.setAttribute('role', 'img');
      this.el.setAttribute('aria-label', 'The upright picture as it will be');
    } else {
      this.el.setAttribute('aria-hidden', 'true');
    }
    const canvas = el('div', 'upright-preview-canvas');
    canvas.style.transform = `scale(${this.scale})`;
    this.around = el('img', 'upright-preview-around');
    this.around.src = `${PICTURES}/game.jpg`;
    this.around.alt = '';
    this.place = el('div', 'upright-preview-game');
    this.game = el('img');
    this.game.src = `${PICTURES}/game.jpg`;
    this.game.alt = '';
    this.game.draggable = false;
    this.place.append(this.game);
    const over = el('div');
    canvas.append(this.around, this.place, over);
    this.el.append(canvas);
    if (!o.only) {
      this.shades = [[0, 0, UPRIGHT_W, UPRIGHT_TOP], [0, UPRIGHT_CHAT, UPRIGHT_CHAT_RIGHT, UPRIGHT_FOOT - UPRIGHT_CHAT],
        [0, UPRIGHT_FOOT, UPRIGHT_W, UPRIGHT_H - UPRIGHT_FOOT]].map(([x, y, w, h]) => {
        const s = el('div', 'upright-preview-shade');
        s.style.cssText = `left:${x}px;top:${y}px;width:${w}px;height:${h}px`;
        return s;
      });
      canvas.append(...this.shades);
      this.drag();
    }
    // The small ones show the layout alone, with everything in it
    const values = o.only ? (key) => (key === 'live/upright_layout' ? o.only : undefined) : o.values;
    this.values = values;
    this.hud = new UprightHud(over, { values, one: () => '', entrances: () => false, skinOf: () => null, onGame: () => {}, onLay: (lay) => this.lay(lay) });
    this.hud.setPlayers(PEOPLE.map((p, slot) => ({ slot, name: p[0], camera: true, controller: 1, look: 'colour', lookColour: p[2], avatarUrl: '' })), true);
    PEOPLE.forEach((p, slot) => this.hud.setCamFrame(slot, `${PICTURES}/${p[1]}.jpg`));
    if (!o.only) codeUrl().then((url) => this.hud.setQueue({ title: `Play with ${PEOPLE[0][0]}`, shown: ADDRESS, qr: url }));
  }

  /** A setting changed. */
  update() {
    this.hud.update();
  }

  lay(lay) {
    const c = uprightChoices(this.values || this.o.values);
    const g = lay.game;
    this.part = uprightCut(g.w, g.h, c.zoom / 100, c.x / 100, c.y / 100);
    this.unit = g.w / this.part.w;
    this.around.hidden = !lay.blurred;
    this.place.style.cssText = `left:${g.x}px;top:${g.y}px;width:${g.w}px;height:${g.h}px`;
    this.game.style.cssText = `left:${-this.part.x * this.unit}px;top:${-this.part.y * this.unit}px;width:${16 * this.unit}px;height:${9 * this.unit}px`;
    this.draggable = !this.o.only && !lay.whole;
    this.place.classList.toggle('draggable', this.draggable);
    // A finger that moves up or down scrolls the page, unless there is more of the game above and below
    this.place.style.touchAction = !this.draggable ? '' : this.part.h < 8.9 ? 'none' : 'pan-y';
    if (this.shades) for (const s of this.shades) s.style.opacity = c.clear ? '1' : '0.5';
  }

  drag() {
    let from = null;
    const p = this.place;
    p.addEventListener('pointerdown', (e) => {
      if (!this.draggable) return;
      from = { x: e.clientX, y: e.clientY, part: this.part, unit: this.unit * this.scale };
      p.setPointerCapture(e.pointerId);
      e.preventDefault();
    });
    p.addEventListener('pointermove', (e) => {
      if (!from) return;
      const to = draggedTo(from.part, (e.clientX - from.x) / from.unit, (e.clientY - from.y) / from.unit);
      this.o.onMoved(to.x, to.y);
    });
    for (const done of ['pointerup', 'pointercancel']) p.addEventListener(done, () => { from = null; });
  }
}
