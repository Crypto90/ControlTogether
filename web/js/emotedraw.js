// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One emote at a moment of its motion (emotemotion.js) into a canvas, as emotes.js's EmoteView and the app's
// EmoteView.qml show it on the game picture: for clips' videos (clip/scene.js), which the app makes with this very
// file too (gui/src/clipcanvas.cpp). So nothing here needs a page.

import { bitsEdged, emoteFrame } from './emotemotion.js';

/** The bits' drawings, on a 24 x 24 grid. */
export const EMOTE_PATHS = {
  spark: 'M12 0 Q13.8 10.2 24 12 Q13.8 13.8 12 24 Q10.2 13.8 0 12 Q10.2 10.2 12 0 Z',
  heart: 'M12 21 C6 17 1 13 1 8 C1 4.5 3.7 2 7 2 C9.2 2 11 3.2 12 5 C13 3.2 14.8 2 17 2 C20.3 2 23 4.5 23 8 C23 13 18 17 12 21 Z',
  tear: 'M12 1 C15 6 19 10 19 14 A7 7 0 0 1 5 14 C5 10 9 6 12 1 Z',
  zig: 'M2 12 L7 5 L12 19 L17 5 L22 12',
  puff: 'M5 17 C1 17 1 11 5 11 C5 6 11 4 13 8 C15 4 22 6 20 11 C24 11 24 17 20 17 Z',
  zee: 'M5 5 H19 L5 19 H19',
};
const DEG = Math.PI / 180;
const paths = {};

function alpha(hex, a) {
  const m = /^#([0-9a-f]{6})$/i.exec(hex || '');
  if (!m) return `rgba(255,255,255,${a})`;
  const n = parseInt(m[1], 16);
  return `rgba(${(n >> 16) & 255},${(n >> 8) & 255},${n & 255},${a})`;
}

function soft(ctx, r, c, a, from) {
  const g = ctx.createRadialGradient(0, 0, 0, 0, 0, r);
  g.addColorStop(0, alpha(c, a));
  if (from > 0) g.addColorStop(from, alpha(c, a));
  g.addColorStop(1, alpha(c, 0));
  ctx.fillStyle = g;
  ctx.beginPath();
  ctx.arc(0, 0, r, 0, Math.PI * 2);
  ctx.fill();
}

/** One bit, `s` the emote's size. */
function bit(ctx, b, s, edged) {
  if (!(b.o > 0.01)) return;
  const px = b.s * s;
  if (!(px > 0)) return;
  ctx.save();
  ctx.globalAlpha *= Math.min(1, b.o);
  ctx.translate(b.x * s, b.y * s);
  ctx.rotate((b.r || 0) * DEG);
  const d = EMOTE_PATHS[b.k];
  if (d) {
    const stroked = b.k === 'zig' || b.k === 'puff' || b.k === 'zee';
    const tint = b.tinted ? b.c : b.k === 'heart' ? '#ff4f7b' : b.k === 'tear' ? '#4fb8ff' : b.c;
    const path = paths[b.k] || (paths[b.k] = new Path2D(d));
    ctx.scale(px / 24, px / 24);
    ctx.translate(-12, -12);
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    if (edged || stroked) {
      ctx.strokeStyle = edged ? '#ffffff' : alpha(tint, 0.35);
      ctx.lineWidth = stroked ? 6 : 3;
      ctx.stroke(path);
    }
    if (stroked) {
      ctx.strokeStyle = tint;
      ctx.lineWidth = 2.6;
      ctx.stroke(path);
    } else {
      ctx.fillStyle = tint;
      ctx.fill(path);
    }
  } else if (b.k === 'ring') {
    const w = Math.max(2, s * 0.035);
    ctx.strokeStyle = b.c;
    ctx.lineWidth = w;
    ctx.beginPath();
    ctx.arc(0, 0, Math.max(0.1, (px - w) / 2), 0, Math.PI * 2);
    ctx.stroke();
  } else if (b.k === 'glow') {
    soft(ctx, px / 2 * 0.99, b.c, 0.55, 0);
  } else if (b.k === 'pixel') {
    ctx.fillStyle = b.c;
    ctx.fillRect(-px / 2, -px / 2, px, px);
  } else if (b.k === 'line') {
    const w = Math.max(2, px * 0.3);
    if (edged) {
      const e = Math.max(1.5, s * 0.013);
      ctx.fillStyle = '#ffffff';
      ctx.beginPath();
      ctx.roundRect(-w / 2 - e, -px / 2 - e, w + e * 2, px + e * 2, w / 2 + e);
      ctx.fill();
    }
    ctx.fillStyle = b.c;
    ctx.beginPath();
    ctx.roundRect(-w / 2, -px / 2, w, px, Math.min(w, px) / 2);
    ctx.fill();
  } else {
    // A dot, an ember (a dot with a glow)
    soft(ctx, px * 1.1, b.c, 0.3, 0.45);
    ctx.fillStyle = b.c;
    ctx.beginPath();
    ctx.arc(0, 0, px / 2, 0, Math.PI * 2);
    ctx.fill();
    if (b.k === 'ember') {
      ctx.fillStyle = '#fff3c4';
      ctx.beginPath();
      ctx.arc(0, 0, Math.max(0.1, px / 2 - Math.max(1, px * 0.22)), 0, Math.PI * 2);
      ctx.fill();
    }
  }
  ctx.restore();
}

/**
 * An emote centred on (cx, cy), `size` wide, `t` seconds after it was sent (negative: at rest), with its picture
 * (null while it is not here: its bits only).
 */
export function drawEmote(ctx, pack, id, seed, t, cx, cy, size, picture) {
  const f = t < 0 ? { x: 0, y: 0, sx: 1, sy: 1, r: 0, o: 1, fx: [] } : emoteFrame(pack, id, t, seed);
  const edged = bitsEdged(pack);
  ctx.save();
  ctx.translate(cx, cy);
  for (const b of f.fx) if (b.k === 'ring' || b.k === 'glow') bit(ctx, b, size, edged);
  if (picture && f.o > 0.001) {
    ctx.save();
    ctx.globalAlpha *= Math.min(1, f.o);
    ctx.translate(f.x * size, f.y * size);
    ctx.rotate(f.r * DEG);
    ctx.scale(f.sx, f.sy);
    ctx.drawImage(picture, -size / 2, -size / 2, size, size);
    ctx.restore();
  }
  for (const b of f.fx) if (b.k !== 'ring' && b.k !== 'glow') bit(ctx, b, size, edged);
  ctx.restore();
}
