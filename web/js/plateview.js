// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's nameplate in the page (docs/controller-skins.md "Nameplates"): its frame round a round
// picture, drawn by nameplates.js on a canvas laid over the picture, and their name in its colours.
// In lists it moves only where the pointer is (and never for whoever asked for less motion); the
// app's own (gui/src/qml/controls/Nameplate.qml, NameText.qml) draws the same with the same file.

import { drawFrame, nameplateOf, STILL } from './nameplates.js';
import { onPlateArt, plateArt } from './platesart.js';

/** How much bigger than the picture the canvas is: room for what decorates the frame. */
const ROOM = 2.1;

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

/**
 * The frame for a round picture `size` pixels wide, or null for no plate: a canvas centred on the
 * picture's box (its parent must be positioned). It moves while `hover` (an element) has the
 * pointer, or always with `always`, at most `fps` pictures a second; `stop()` on it ends that.
 */
export function plateFrame(id, size, { hover = null, always = false, fps = 60 } = {}) {
  const plate = nameplateOf(id);
  if (!plate || typeof document === 'undefined') return null;
  const box = Math.ceil(size * ROOM);
  const dpr = Math.min(3, Math.max(1, globalThis.devicePixelRatio || 1));
  const c = document.createElement('canvas');
  c.className = 'plate-frame';
  c.width = Math.round(box * dpr);
  c.height = Math.round(box * dpr);
  c.setAttribute('aria-hidden', 'true');
  Object.assign(c.style, {
    position: 'absolute',
    left: '50%',
    top: '50%',
    width: `${box}px`,
    height: `${box}px`,
    transform: 'translate(-50%, -50%)',
    pointerEvents: 'none',
  });
  const ctx = c.getContext('2d');
  let t = STILL;
  // Drawn big and moving: the large sheet of its decoration (platesart.js), else the small one
  const big = size / 2 * dpr > 43;
  const paint = () => {
    if (!ctx) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, box, box);
    drawFrame(ctx, plate, box / 2, box / 2, size / 2, t, plateArt(id, big && t !== STILL), dpr);
  };
  paint();
  // Its decoration's pictures, once they are here (a frame that does not move is drawn again then)
  const unArt = onPlateArt((got) => {
    if (got !== id) return;
    if (!c.isConnected && last) {
      unArt();
      return;
    }
    if (!frame) paint();
  });
  let frame = 0;
  let last = 0;
  const step = (now) => {
    // Gone from the page (a list drawn again under the pointer): no more frames
    if (!c.isConnected && last) {
      frame = 0;
      return;
    }
    // Fewer pictures where asked (a session's chips: a gentle motion beside the game)
    if (last && now - last < 1000 / fps - 2) {
      frame = requestAnimationFrame(step);
      return;
    }
    if (last) t += Math.min(0.1, (now - last) / 1000);
    last = now;
    paint();
    frame = requestAnimationFrame(step);
  };
  const start = () => {
    if (frame || calm() || typeof requestAnimationFrame !== 'function') return;
    last = 0;
    frame = requestAnimationFrame(step);
  };
  const end = () => {
    if (frame) cancelAnimationFrame(frame);
    frame = 0;
  };
  if (always) start();
  else if (hover) {
    hover.addEventListener('pointerenter', start);
    hover.addEventListener('pointerleave', end);
  }
  c.stop = () => {
    end();
    unArt();
    if (hover) {
      hover.removeEventListener('pointerenter', start);
      hover.removeEventListener('pointerleave', end);
    }
  };
  return c;
}

/** A name in its plate's colours (`el`'s text), with the plate's light; plain again for no plate. */
export function plateName(el, id) {
  const plate = nameplateOf(id);
  if (!el) return el;
  if (!plate) {
    for (const k of ['backgroundImage', 'webkitBackgroundClip', 'backgroundClip', 'color', 'filter']) el.style[k] = '';
    el.classList.remove('plate-name');
    return el;
  }
  el.classList.add('plate-name');
  Object.assign(el.style, {
    backgroundImage: `linear-gradient(90deg, ${plate.text.join(', ')})`,
    webkitBackgroundClip: 'text',
    backgroundClip: 'text',
    color: 'transparent',
    // A drop shadow, not a text shadow: that would lie over the colours
    filter: `drop-shadow(0 0 5px ${plate.glow})`,
  });
  return el;
}
