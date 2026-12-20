// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller with what they press, into a canvas: as hud.js's PadView and ShapePadView (a free colour)
// and skinpad.js's SkinPadView (a skin) show it on the game picture. For clips' videos (clip/scene.js), which the
// app makes with this very file too (gui/src/clipcanvas.cpp). So nothing here needs a page.

import { PAD_BITS, PAD_SHAPES, padFolder } from './padshapes.js';

/** The PS5 controller as hud.js's PadView lays it out, in the form of padshapes.js. */
export const DS_SHAPE = {
  w: 807, h: 651, parts: [
    { file: 'trigger.png', x: 94, y: 0, w: 111, h: 108, cx: 0, cy: 0, how: 'fade', on: 'l2' },
    { file: 'trigger.png', x: 602, y: 0, w: 111, h: 108, cx: 113, cy: 0, how: 'fade', on: 'r2' },
    { file: 'bumper.png', x: 93, y: 114, w: 110, h: 35, cx: 0, cy: 0, how: 'show', on: 'l1' },
    { file: 'bumper.png', x: 603, y: 114, w: 110, h: 35, cx: 0, cy: 0, how: 'show', on: 'r1', flip: true },
    { file: 'touchpad.png', x: 237, y: 118, w: 333, h: 177, cx: 0, cy: 0, how: 'show', on: 'touchpad' },
    { file: 'meta.png', x: 378, y: 356, w: 51, h: 40, cx: 0, cy: 0, how: 'show', on: 'home' },
    { file: 'back_start.png', x: 195, y: 140, w: 27, h: 57, cx: 0, cy: 0, how: 'show', on: 'share' },
    { file: 'back_start.png', x: 584, y: 140, w: 27, h: 57, cx: 28, cy: 0, how: 'show', on: 'options' },
    { file: 'button.png', x: 634, y: 301, w: 58, h: 58, cx: 0, cy: 0, px: 0, py: 59, how: 'press', on: 'cross' },
    { file: 'button.png', x: 696, y: 240, w: 58, h: 58, cx: 59, cy: 0, px: 59, py: 59, how: 'press', on: 'circle' },
    { file: 'button.png', x: 573, y: 239, w: 58, h: 58, cx: 118, cy: 0, px: 118, py: 59, how: 'press', on: 'square' },
    { file: 'button.png', x: 634, y: 178, w: 58, h: 58, cx: 177, cy: 0, px: 177, py: 59, how: 'press', on: 'triangle' },
    { file: 'face.png', x: 117, y: 196, w: 52, h: 63, cx: 0, cy: 68, how: 'show', on: 'up' },
    { file: 'face.png', x: 117, y: 277, w: 52, h: 63, cx: 54, cy: 68, how: 'show', on: 'down' },
    { file: 'face.png', x: 70, y: 243, w: 64, h: 52, cx: 108, cy: 68, how: 'show', on: 'left' },
    { file: 'face.png', x: 152, y: 242, w: 63, h: 52, cx: 175, cy: 68, how: 'show', on: 'right' },
    { file: 'stick.png', x: 220, y: 333, w: 100, h: 100, cx: 0, cy: 0, px: 102, py: 0, how: 'stick', on: 'l' },
    { file: 'stick.png', x: 487, y: 333, w: 100, h: 100, cx: 0, cy: 0, px: 102, py: 0, how: 'stick', on: 'r' },
  ],
};
/** PS5 colours that bring every picture; the others borrow all but body and face buttons from the white one. */
const WHOLE = ['PS5', 'PS5 (black)', 'PS5 (cosmic red)'];
/** How far a stick's cap travels, in the drawing's own pixels. */
const TRAVEL = 22;

export const PAD_AT_REST = { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };

const shapeOf = (shape) => (shape === 'ds4' || shape === 'xb' ? PAD_SHAPES[shape] : DS_SHAPE);

/** The folder (web/pad/) a picture of a free colour is in. */
function folderOf(shape, folder, file) {
  return shape === 'ds4' || shape === 'xb' || file === 'base.png' || file === 'button.png' || WHOLE.indexOf(folder) >= 0 ? folder : 'PS5';
}

/** Every picture of a free colour, as [folder, file]: what has to be here before drawPad(). */
export function padFiles(pad) {
  const shape = shapeOf(pad.shape);
  const folder = padFolder(pad.shape, pad.colour, pad.own);
  const out = [[folder, shape === DS_SHAPE ? 'base.png' : 'base.svg']];
  for (const p of shape.parts) {
    const at = folderOf(pad.shape, folder, p.file);
    if (!out.some((o) => o[0] === at && o[1] === p.file)) out.push([at, p.file]);
  }
  return out;
}

/** How high a controller is for its width. */
export function padRatio(pad) {
  if (pad.kind === 'skin' && pad.vb) return pad.vb[3] / pad.vb[2];
  const s = shapeOf(pad.shape);
  return s.h / s.w;
}

/** How wide a free colour's drawing is, in its own pixels. */
export function padWidth(pad) {
  return shapeOf(pad.shape).w;
}

const moved = (x, y, by) => {
  const vx = Math.max(-1, Math.min(1, x || 0));
  const vy = Math.max(-1, Math.min(1, y || 0));
  return Math.sqrt(vx * vx + vy * vy) < 0.12 ? [0, 0] : [vx * by, vy * by];
};

/**
 * A controller `w` wide with its upper left corner at (x, y).
 * @param {{kind: 'skin'|'colour', shape: string, colour?: string, own?: string, names?: string[], vb?: number[], travel?: number}} pad
 * @param {{buttons: number, l2: number, r2: number, lx: number, ly: number, rx: number, ry: number}} state the
 *   triggers 0 to 255, the sticks -1 to 1
 * @param {object} art sprite(pad, name, w): a skin's picture, the whole controller's size; padFile(pad, folder, file,
 *   w): a free colour's, as {img, k}, k how much smaller than the original it is here; for a controller drawn `w`
 *   wide. null for one that is not here
 */
export function drawPad(ctx, pad, state, x, y, w, art) {
  const down = (name) => ((state.buttons || 0) & (PAD_BITS[name] || 0)) !== 0;
  const ratio = padRatio(pad);
  const put = (img, dx, dy, o) => {
    if (!img) return;
    ctx.save();
    if (o < 1) ctx.globalAlpha *= o;
    ctx.drawImage(img, x + dx, y + dy, w, w * ratio);
    ctx.restore();
  };
  if (pad.kind === 'skin') {
    const unit = w / pad.vb[2];
    for (const name of pad.names) {
      if (name === 'press.l2' || name === 'press.r2') {
        const v = (name === 'press.l2' ? state.l2 : state.r2) || 0;
        if (v > 2) put(art.sprite(pad, name, w), 0, 0, v / 255);
      } else if (name.indexOf('press.') === 0) {
        if (down(name.slice(6))) put(art.sprite(pad, name, w), 0, 0, 1);
      } else if (name.indexOf('cap') === 0) {
        const left = name[3] === '0';
        if ((name.length > 4) !== down(left ? 'l3' : 'r3')) continue;
        const by = left ? moved(state.lx, state.ly, pad.travel * unit) : moved(state.rx, state.ry, pad.travel * unit);
        put(art.sprite(pad, name, w), by[0], by[1], 1);
      } else put(art.sprite(pad, name, w), 0, 0, 1);
    }
    return;
  }
  const shape = shapeOf(pad.shape);
  const folder = padFolder(pad.shape, pad.colour, pad.own);
  const k = w / shape.w;
  const base = art.padFile(pad, folder, shape === DS_SHAPE ? 'base.png' : 'base.svg', w);
  if (base) ctx.drawImage(base.img, x, y, w, shape.h * k);
  for (const p of shape.parts) {
    const stick = p.how === 'stick';
    const pressed = stick ? down(p.on === 'l' ? 'l3' : 'r3') : down(p.on);
    if (p.how === 'show' && !pressed) continue;
    const pull = p.how === 'fade' ? ((p.on === 'l2' ? state.l2 : state.r2) || 0) / 255 : 1;
    if (pull < 0.01) continue;
    const a = art.padFile(pad, folderOf(pad.shape, folder, p.file), p.file, w);
    if (!a) continue;
    ctx.save();
    if (pull < 1) ctx.globalAlpha *= pull;
    const by = !stick ? [0, 0] : p.on === 'l' ? moved(state.lx, state.ly, TRAVEL) : moved(state.rx, state.ry, TRAVEL);
    ctx.translate(x + (p.x + by[0]) * k, y + (p.y + by[1] + (pressed && p.dy && p.how === 'press' ? p.dy : 0)) * k);
    if (p.flip) {
      ctx.translate(p.w * k, 0);
      ctx.scale(-1, 1);
    }
    if (p.fit) {
      const fit = Math.min(p.w / (a.img.width / a.k), p.h / (a.img.height / a.k));
      const fw = a.img.width / a.k * fit;
      const fh = a.img.height / a.k * fit;
      ctx.drawImage(a.img, (p.w - fw) / 2 * k, (p.h - fh) / 2 * k, fw * k, fh * k);
    } else {
      const cx = pressed && p.px !== undefined ? p.px : p.cx || 0;
      const cy = pressed && p.py !== undefined ? p.py : p.cy || 0;
      // No further than the picture goes: a piece at its edge is smaller than its place
      const pw = Math.min(p.w, a.img.width / a.k - cx);
      const ph = Math.min(p.h, a.img.height / a.k - cy);
      if (pw > 0 && ph > 0) ctx.drawImage(a.img, cx * a.k, cy * a.k, pw * a.k, ph * a.k, 0, 0, pw * k, ph * k);
    }
    ctx.restore();
  }
}
