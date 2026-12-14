// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances on the page and the phones' display (docs/entrances.md), as the app draws them
// (gui/src/qml/controls/EntranceView.qml): a canvas over the game picture on which each arrival plays
// its frames (entrancemotion.js), with its sound. drawEntrance() draws one frame; EntranceLayer plays
// them one after another as people come in.

import { ENTRANCE_SECONDS, LAYOUT, entranceFrame, entranceOf, pixelText } from './entrancemotion.js';
import { entranceArt, entranceFont, entranceReady, entranceSound, onEntrances, wantEntrance } from './entrancefiles.js';

const KINDS = ['glow', 'shaft', 'art', 'ring', 'streak', 'line', 'confetti', 'dot', 'glint', 'bulb', 'pix', 'heart'];
const STAR = 'M12 0 Q13.4 10.6 24 12 Q13.4 13.4 12 24 Q10.6 13.4 0 12 Q10.6 10.6 12 0 Z';
const HEART = 'M12 21 C6 17 1 13 1 8 C1 4.5 3.7 2 7 2 C9.2 2 11 3.2 12 5 C13 3.2 14.8 2 17 2 C20.3 2 23 4.5 23 8 C23 13 18 17 12 21 Z';
const DEG = Math.PI / 180;
let starPath = null;
let heartPath = null;

/** A colour as [r, g, b] (0..255) from #rrggbb, #rgb or rgb(). */
function rgbOf(c) {
  const s = String(c || '#ffffff').trim();
  if (s[0] === '#') {
    const h = s.length === 4 ? s.slice(1).split('').map((x) => x + x).join('') : s.slice(1, 7);
    return [parseInt(h.slice(0, 2), 16), parseInt(h.slice(2, 4), 16), parseInt(h.slice(4, 6), 16)];
  }
  const m = s.match(/\d+(\.\d+)?/g);
  return m ? m.slice(0, 3).map(Number) : [255, 255, 255];
}
function rgba(c, a) {
  const [r, g, b] = rgbOf(c);
  return `rgba(${r},${g},${b},${a})`;
}
/** Qt's darker(): the colour's value divided by f. */
function darker(c, f) {
  const [r, g, b] = rgbOf(c);
  return `rgb(${Math.round(r / f)},${Math.round(g / f)},${Math.round(b / f)})`;
}
/** Qt's lighter() for these bright colours: towards white by f. */
function lighter(c, f) {
  const [r, g, b] = rgbOf(c);
  const k = (v) => Math.min(255, Math.round(v * f));
  return `rgb(${k(r)},${k(g)},${k(b)})`;
}

function glow(ctx, x, y, w, h, c, o) {
  if (!(o > 0) || !(w > 0) || !(h > 0)) return;
  ctx.save();
  ctx.globalAlpha *= Math.min(1, o);
  ctx.translate(x, y);
  ctx.scale(1, h / w);
  const g = ctx.createRadialGradient(0, 0, 0, 0, 0, w / 2);
  g.addColorStop(0, rgba(c, 1));
  g.addColorStop(0.22, rgba(c, 0.62));
  g.addColorStop(0.5, rgba(c, 0.22));
  g.addColorStop(1, rgba(c, 0));
  ctx.fillStyle = g;
  ctx.beginPath();
  ctx.arc(0, 0, w / 2, 0, Math.PI * 2);
  ctx.fill();
  ctx.restore();
}

/** One piece (entrancemotion.js) in units u, onto a context whose origin is the piece list's. */
function piece(ctx, p, u, art) {
  if (!(p.o > 0) && p.o !== undefined) return;
  const o = p.o === undefined ? 1 : p.o;
  const kind = p.a ? 'art' : p.k;
  switch (kind) {
    case 'glow':
      glow(ctx, p.x * u, p.y * u, p.w * u, p.h * u, p.c, o);
      break;
    case 'dot':
      glow(ctx, p.x * u, p.y * u, p.s * u, p.s * u, p.c, o);
      break;
    case 'shaft': {
      const ax = p.x2 - p.x1;
      const ay = p.y2 - p.y1;
      const len = Math.hypot(ax, ay) || 0.001;
      const nx = -ay / len;
      const ny = ax / len;
      ctx.save();
      ctx.globalAlpha *= o;
      for (const k of [1, 0.86, 0.72, 0.58, 0.44]) {
        const g = ctx.createLinearGradient(p.x1 * u, p.y1 * u, p.x2 * u, p.y2 * u);
        g.addColorStop(0, rgba(p.c, 0.26));
        g.addColorStop(0.75, rgba(p.c, 0.2));
        g.addColorStop(1, rgba(p.c, 0.07));
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.moveTo((p.x1 + nx * p.w1 / 2 * k) * u, (p.y1 + ny * p.w1 / 2 * k) * u);
        ctx.lineTo((p.x2 + nx * p.w2 / 2 * k) * u, (p.y2 + ny * p.w2 / 2 * k) * u);
        ctx.lineTo((p.x2 - nx * p.w2 / 2 * k) * u, (p.y2 - ny * p.w2 / 2 * k) * u);
        ctx.lineTo((p.x1 - nx * p.w1 / 2 * k) * u, (p.y1 - ny * p.w1 / 2 * k) * u);
        ctx.closePath();
        ctx.fill();
      }
      ctx.restore();
      break;
    }
    case 'streak': {
      const hx = p.x * u;
      const hy = p.y * u;
      const a = (p.r + 180) * DEG;
      const tx = hx + Math.cos(a) * p.len * u;
      const ty = hy + Math.sin(a) * p.len * u;
      const hw = Math.max(0.6, p.w * u / 2);
      const nx = -Math.sin(a);
      const ny = Math.cos(a);
      const g = ctx.createLinearGradient(hx, hy, tx, ty);
      g.addColorStop(0, rgba(p.c, 1));
      g.addColorStop(0.3, rgba(p.c, 0.7));
      g.addColorStop(1, rgba(p.c, 0));
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.moveTo(hx - Math.cos(a) * hw, hy - Math.sin(a) * hw);
      ctx.lineTo(hx + nx * hw, hy + ny * hw);
      ctx.lineTo(tx, ty);
      ctx.lineTo(hx - nx * hw, hy - ny * hw);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
      break;
    }
    case 'ring': {
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.strokeStyle = p.c;
      ctx.lineWidth = Math.max(0.5, p.w * u);
      ctx.lineCap = 'round';
      const a0 = p.a0 === undefined ? 0 : p.a0;
      const a1 = p.a1 === undefined ? 360 : p.a1;
      ctx.beginPath();
      ctx.arc(p.x * u, p.y * u, Math.max(0.1, p.d * u / 2), a0 * DEG, a1 * DEG, a1 < a0);
      ctx.stroke();
      ctx.restore();
      break;
    }
    case 'line': {
      const q = p.pts || [];
      if (q.length < 4) break;
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.strokeStyle = p.c;
      ctx.lineWidth = Math.max(0.5, p.w * u);
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      ctx.beginPath();
      ctx.moveTo(q[0] * u, q[1] * u);
      for (let i = 2; i + 1 < q.length; i += 2) ctx.lineTo(q[i] * u, q[i + 1] * u);
      ctx.stroke();
      ctx.restore();
      break;
    }
    case 'confetti': {
      const w = p.s * u;
      const h = w * 0.46;
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.translate(p.x * u, p.y * u);
      ctx.rotate((p.r || 0) * DEG);
      ctx.scale(p.sx === undefined ? 1 : p.sx, 1);
      ctx.fillStyle = darker(p.c, p.dk || 1);
      ctx.beginPath();
      if (ctx.roundRect) ctx.roundRect(-w / 2, -h / 2, w, h, h * 0.18);
      else ctx.rect(-w / 2, -h / 2, w, h);
      ctx.fill();
      ctx.restore();
      break;
    }
    case 'glint': {
      const d = Math.max(1, p.s * u);
      glow(ctx, p.x * u, p.y * u, p.s * 1.1 * u, p.s * 1.1 * u, p.c, 0.55 * o);
      if (!starPath) starPath = new Path2D(STAR);
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.translate(p.x * u, p.y * u);
      ctx.rotate((p.r || 0) * DEG);
      ctx.scale(d / 24, d / 24);
      ctx.translate(-12, -12);
      const g = ctx.createRadialGradient(12, 12, 0, 12, 12, 12);
      g.addColorStop(0, '#ffffff');
      g.addColorStop(0.35, lighter(p.c, 1.3));
      g.addColorStop(1, p.c);
      ctx.fillStyle = g;
      ctx.fill(starPath);
      ctx.restore();
      break;
    }
    case 'bulb': {
      const on = Math.max(0, (p.o - 0.3) / 0.7);
      glow(ctx, p.x * u, p.y * u, p.s * 2.6 * u, p.s * 2.6 * u, p.c, 0.75 * on);
      const d = p.s * u * 0.62;
      const mix = (a, b) => `rgb(${a.map((v, i) => Math.round(v + (b[i] - v) * on)).join(',')})`;
      const g = ctx.createLinearGradient(0, p.y * u - d / 2, 0, p.y * u + d / 2);
      g.addColorStop(0, mix([0x8a, 0x5c, 0x16], [255, 250, 230]));
      g.addColorStop(1, mix([0x4a, 0x2e, 0x08], [255, 217, 128]));
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(p.x * u, p.y * u, d / 2, 0, Math.PI * 2);
      ctx.fill();
      break;
    }
    case 'pix': {
      const s = p.s * u;
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.fillStyle = p.c;
      ctx.fillRect(p.x * u - s / 2, p.y * u - s / 2, s, s);
      ctx.restore();
      break;
    }
    case 'heart': {
      const d = Math.max(1, p.s * u);
      if (!heartPath) heartPath = new Path2D(HEART);
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.translate(p.x * u, p.y * u);
      ctx.rotate((p.r || 0) * DEG);
      ctx.scale(d / 24, d / 24);
      ctx.translate(-12, -12);
      ctx.fillStyle = p.c;
      ctx.fill(heartPath);
      ctx.strokeStyle = lighter(p.c, 1.35);
      ctx.lineWidth = 1.5;
      ctx.stroke(heartPath);
      ctx.restore();
      break;
    }
    case 'art': {
      const img = art(p.a);
      if (!img) break;
      const w = p.w * u;
      const h = p.h * u;
      ctx.save();
      ctx.globalAlpha *= o;
      ctx.translate(p.x * u, p.y * u);
      ctx.rotate((p.r || 0) * DEG);
      ctx.scale(p.sx === undefined ? 1 : p.sx, p.sy === undefined ? 1 : p.sy);
      ctx.drawImage(img, -w / 2, -h / 2, w, h);
      ctx.restore();
      break;
    }
    default:
      break;
  }
}

/** A list of pieces, kind by kind as the app draws them (lights first, bits last). */
function pieces(ctx, list, u, art) {
  if (!list || !list.length) return;
  for (const kind of KINDS) {
    for (const p of list) {
      if ((p.a ? 'art' : p.k) === kind || (kind === 'dot' && !p.a && !KINDS.includes(p.k))) piece(ctx, p, u, art);
    }
  }
}

/** A small canvas, reused, cleared, at least w x h. */
const scratch = new Map();
function canvasFor(key, w, h) {
  let c = scratch.get(key);
  if (!c) {
    c = document.createElement('canvas');
    scratch.set(key, c);
  }
  const W = Math.max(1, Math.ceil(w));
  const H = Math.max(1, Math.ceil(h));
  if (c.width !== W || c.height !== H) {
    c.width = W;
    c.height = H;
  } else {
    c.getContext('2d').clearRect(0, 0, W, H);
  }
  return c;
}

function plate(ctx, f, u, art, pixelArt) {
  const P = f.plate;
  if (!P || !(P.o > 0.001)) return;
  const img = art(P.a);
  const pw = P.w * u;
  const ph = P.h * u;
  ctx.save();
  ctx.translate(P.x * u, 0);
  ctx.scale(P.sx, P.sy);
  ctx.globalAlpha *= P.o;
  // copies of it beside it
  for (const g of P.ghosts || []) {
    const gi = art(g.a);
    if (!gi) continue;
    ctx.save();
    ctx.globalAlpha *= g.o;
    ctx.drawImage(gi, -pw / 2 + g.dx * u, -ph / 2 + g.dy * u, pw, ph);
    ctx.restore();
  }
  // the drawing with its sheen and wash on it only, then shown as far as it has come, a shadow under it
  if (img) {
    const c = canvasFor('plate', pw, ph);
    const g = c.getContext('2d');
    g.imageSmoothingEnabled = !pixelArt;
    g.drawImage(img, 0, 0, c.width, c.height);
    g.globalCompositeOperation = 'source-atop';
    const sh = P.sheen;
    if (sh && sh.o > 0 && sh.p > 0 && sh.p < 1) {
      for (const [dx, bw, a] of [[0, 0.7, 0.85], [0.55, 0.16, 0.7]]) {
        const x = -u * 1.5 + (pw + u * 2.5) * sh.p + dx * u;
        g.save();
        g.translate(x + bw * u / 2, ph / 2);
        g.rotate(24 * DEG);
        const lg = g.createLinearGradient(-bw * u / 2, 0, bw * u / 2, 0);
        lg.addColorStop(0, 'rgba(255,255,255,0)');
        lg.addColorStop(0.5, `rgba(255,255,255,${sh.o * a})`);
        lg.addColorStop(1, 'rgba(255,255,255,0)');
        g.fillStyle = lg;
        g.fillRect(-bw * u / 2, -ph * 1.5, bw * u, ph * 3);
        g.restore();
      }
    }
    if (P.wash && P.wash.o > 0.001) {
      g.fillStyle = rgba(P.wash.c, Math.min(1, P.wash.o));
      g.fillRect(0, 0, c.width, c.height);
    }
    g.globalCompositeOperation = 'source-over';
    const reveal = Math.max(0, Math.min(1, P.reveal));
    const margin = u * 0.6;
    ctx.save();
    ctx.beginPath();
    if (P.from === 'center') ctx.rect(-pw * reveal / 2, -ph / 2 - margin, pw * reveal, ph + margin * 2);
    else ctx.rect(-pw / 2 - margin, -ph / 2 - margin, pw * reveal + margin, ph + margin * 2);
    ctx.clip();
    ctx.shadowColor = 'rgba(0,0,0,0.6)';
    ctx.shadowBlur = 30;
    ctx.shadowOffsetY = u * 0.08;
    ctx.imageSmoothingEnabled = !pixelArt;
    ctx.drawImage(c, -pw / 2, -ph / 2, pw, ph);
    ctx.restore();
    // a light on the edge being shown
    if (P.edge && P.edge.o > 0) {
      const xs = P.from === 'center' ? [-pw * reveal / 2, pw * reveal / 2] : [-pw / 2 + pw * reveal];
      for (const x of xs) {
        glow(ctx, x, 0, 0.5 * u, P.h * 1.5 * u, P.edge.c, 0.9);
        const lg = ctx.createLinearGradient(0, -ph * 0.62, 0, ph * 0.62);
        lg.addColorStop(0, 'rgba(255,255,255,0)');
        lg.addColorStop(0.5, '#ffffff');
        lg.addColorStop(1, 'rgba(255,255,255,0)');
        ctx.fillStyle = lg;
        ctx.fillRect(x - 1.5, -ph * 0.62, 3, ph * 1.24);
      }
    }
  }
  ctx.restore();
}

function avatar(ctx, f, u, picture, name) {
  const A = f.avatar;
  if (!A || !(A.o > 0.001) || !(A.s > 0.001)) return;
  const d = A.d * u;
  ctx.save();
  ctx.translate(A.x * u, A.y * u);
  ctx.rotate((A.r || 0) * DEG);
  ctx.scale(A.s, A.s);
  ctx.globalAlpha *= A.o;
  glow(ctx, 0, 0.05 * u, 1.9 * u, 1.9 * u, '#000000', 0.45);
  const square = A.shape === 'square';
  ctx.save();
  ctx.beginPath();
  if (square) ctx.rect(-d / 2, -d / 2, d, d);
  else ctx.arc(0, 0, d / 2, 0, Math.PI * 2);
  ctx.clip();
  if (picture && picture.complete && picture.naturalWidth > 0) {
    // cropped to a square, coarse while it comes in (pixels)
    const s = Math.min(picture.naturalWidth, picture.naturalHeight);
    const sx = (picture.naturalWidth - s) / 2;
    const sy = (picture.naturalHeight - s) / 2;
    if (A.pixels > 0) {
      const c = canvasFor('pixels', A.pixels, A.pixels);
      c.getContext('2d').drawImage(picture, sx, sy, s, s, 0, 0, A.pixels, A.pixels);
      ctx.imageSmoothingEnabled = false;
      ctx.drawImage(c, -d / 2, -d / 2, d, d);
      ctx.imageSmoothingEnabled = true;
    } else {
      ctx.drawImage(picture, sx, sy, s, s, -d / 2, -d / 2, d, d);
    }
  } else {
    const g = ctx.createLinearGradient(0, -d / 2, 0, d / 2);
    g.addColorStop(0, '#8c52ff');
    g.addColorStop(1, '#f0469b');
    ctx.fillStyle = g;
    ctx.fillRect(-d / 2, -d / 2, d, d);
    ctx.fillStyle = '#ffffff';
    ctx.font = `900 ${Math.round(d * 0.46)}px ${fontFamily()}`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText((name || '?').trim().charAt(0).toUpperCase(), 0, 0);
  }
  ctx.restore();
  const R = A.ring;
  if (R && R.w > 0 && R.p > 0 && R.o > 0) {
    ctx.save();
    ctx.globalAlpha *= R.o;
    ctx.strokeStyle = R.c;
    ctx.lineWidth = Math.max(1, R.w * u);
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.arc(0, 0, d / 2 + R.w * u / 2, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * R.p);
    ctx.stroke();
    ctx.restore();
  }
  ctx.restore();
}

let family = '';
function fontFamily() {
  if (!family) {
    family = (typeof document !== 'undefined' && getComputedStyle(document.body).fontFamily) || 'system-ui, sans-serif';
  }
  return family;
}

/** Letters drawn one by one, with spacing; ch stands in for a letter while it decodes. */
function letterLayout(ctx, chars, px, track, face) {
  ctx.font = face ? `400 ${px}px "${face}"` : `900 ${px}px ${fontFamily()}`;
  const out = [];
  let x = 0;
  for (const ch of chars) {
    const w = ctx.measureText(ch).width;
    out.push({ x, w });
    x += w + track;
  }
  return { letters: out, width: Math.max(0, x - track) };
}

function title(ctx, f, u, name, lookFont) {
  const T = f.title;
  // a look's entrance names you in the look's own typeface, once the browser has it
  const face = T && T.font === 'look' && lookFont ? lookFont : '';
  if (!T || !(T.o > 0.001)) return;
  const chars = Array.from(name || '');
  const pad = u * 0.7;
  const pixelFont = T.font === 'pixel';
  ctx.save();
  ctx.translate(T.x * u, T.y * u);
  ctx.globalAlpha *= T.o;

  // the line above the name
  const S = T.sub;
  if (S && S.o > 0.001) {
    ctx.save();
    ctx.globalAlpha *= S.o;
    ctx.translate(S.dx * u, (LAYOUT.sub.y - LAYOUT.title.y) * u + S.dy * u);
    ctx.fillStyle = S.c;
    if (S.font === 'pixel') {
      const c = LAYOUT.sub.size * u * 0.15;
      for (const l of pixelText(S.text).letters) {
        for (const [cx, cy] of l.cells) ctx.fillRect((l.x + cx) * c, (cy - 3.5) * c, c + 0.3, c + 0.3);
      }
    } else {
      ctx.font = face ? `400 ${LAYOUT.sub.size * u}px "${face}"` : `700 ${LAYOUT.sub.size * u}px ${fontFamily()}`;
      ctx.textBaseline = 'middle';
      let x = 0;
      for (const ch of Array.from(S.text)) {
        ctx.fillText(ch, x, 0);
        x += ctx.measureText(ch).width + S.track * u;
      }
    }
    ctx.restore();
  }

  // the letters, white, into a layer: then its glow, its shadow, and its fill through it
  const baseSize = T.size * u;
  let px = baseSize;
  let cell = 0;
  let layout;
  let width;
  const pl = pixelFont ? pixelText(name) : null;
  if (pixelFont) {
    cell = Math.min(px * 0.105, (LAYOUT.title.max * u) / Math.max(1, pl.w));
    width = pl.w * cell;
  } else {
    const probe = canvasFor('probe', 1, 1).getContext('2d');
    layout = letterLayout(probe, chars, baseSize, T.track * u, face);
    const fit = Math.min(1, (LAYOUT.title.max * u) / Math.max(1, layout.width));
    if (fit < 1) {
      px = baseSize * fit;
      layout = letterLayout(probe, chars, px, T.track * u, face);
    }
    width = layout.width;
  }
  const lw = width + pad * 2 + px;
  const lh = px * 1.2 + pad * 2;
  const letters = canvasFor('letters', lw, lh);
  const lc = letters.getContext('2d');
  lc.fillStyle = '#ffffff';
  const mid = pad + px * 0.6;
  if (pixelFont) {
    pl.letters.forEach((l, i) => {
      const L = T.letters[i] || { o: 1, dx: 0, dy: 0 };
      if (!(L.o > 0)) return;
      lc.globalAlpha = L.o;
      for (const [cx, cy] of l.cells) lc.fillRect(pad + (l.x + cx) * cell + L.dx * u, mid - cell * 3.5 + cy * cell + L.dy * u, cell + 0.4, cell + 0.4);
    });
  } else {
    lc.font = face ? `400 ${px}px "${face}"` : `900 ${px}px ${fontFamily()}`;
    lc.textAlign = 'center';
    lc.textBaseline = 'middle';
    chars.forEach((ch, i) => {
      const L = T.letters[i] || { o: 1, dx: 0, dy: 0, s: 1, r: 0, ch: '' };
      if (!(L.o > 0)) return;
      const box = layout.letters[i];
      lc.save();
      lc.globalAlpha = L.o;
      lc.translate(pad + box.x + box.w / 2 + L.dx * u, mid + L.dy * u);
      lc.rotate((L.r || 0) * DEG);
      lc.scale(L.s || 1, L.s || 1);
      lc.fillText(L.ch || ch, 0, 0);
      lc.restore();
    });
  }
  lc.globalAlpha = 1;
  const C = T.cursor;
  if (C && C.o > 0) {
    const at = Math.min(C.at, chars.length);
    let x;
    if (pixelFont) x = at > 0 ? pl.letters[at - 1].x * cell + 6 * cell : 0;
    else x = at > 0 ? layout.letters[at - 1].x + layout.letters[at - 1].w + T.track * u : 0;
    const w = pixelFont ? cell * 5 : px * 0.42;
    const h = pixelFont ? cell * 7 : px * 0.78;
    lc.fillRect(pad + x, mid - h / 2, w, h);
  }
  const ox = -pad;
  const oy = -px * 0.6 - pad;

  const tinted = (key, colour) => {
    const c = canvasFor(key, letters.width, letters.height);
    const g = c.getContext('2d');
    g.drawImage(letters, 0, 0);
    g.globalCompositeOperation = 'source-in';
    g.fillStyle = colour;
    g.fillRect(0, 0, c.width, c.height);
    g.globalCompositeOperation = 'source-over';
    return c;
  };
  // its glow: the letters' shadow alone, far off and brought back
  const G = T.glow;
  if (G && G.o > 0) {
    const c = tinted('glow', G.c);
    ctx.save();
    ctx.globalAlpha *= Math.min(1, G.o);
    ctx.shadowColor = G.c;
    ctx.shadowBlur = Math.max(1, G.r * u);
    ctx.shadowOffsetX = 10000;
    ctx.drawImage(c, ox - 10000, oy);
    ctx.drawImage(c, ox - 10000, oy);
    ctx.restore();
  }
  // its shadow
  const Sh = T.shadow;
  if (Sh && Sh.o > 0) {
    const c = tinted('shadow', Sh.c);
    ctx.save();
    ctx.globalAlpha *= Sh.o;
    if (!pixelFont) {
      ctx.shadowColor = Sh.c;
      ctx.shadowBlur = 2;
    }
    ctx.drawImage(c, ox + Sh.dx * u, oy + Sh.dy * u);
    ctx.restore();
  }
  // its colours, top to bottom, through the letters
  const F = T.fill && T.fill.length ? T.fill : ['#ffffff', '#ffffff'];
  const fill = canvasFor('fill', letters.width, letters.height);
  const fc = fill.getContext('2d');
  const top = pad + px * 0.2;
  const bottom = pad + px;
  const lg = fc.createLinearGradient(0, top, 0, bottom);
  F.forEach((c, i) => lg.addColorStop(F.length > 1 ? i / (F.length - 1) : 0, c));
  fc.fillStyle = lg;
  fc.fillRect(0, 0, fill.width, fill.height);
  fc.globalCompositeOperation = 'destination-in';
  fc.drawImage(letters, 0, 0);
  fc.globalCompositeOperation = 'source-over';
  ctx.drawImage(fill, ox, oy);
  ctx.restore();
}

/**
 * One frame of an entrance onto a canvas context (its size w x h in CSS pixels): the scene darkened,
 * its light, its drawings, the banner with the picture and the name, its bits. `art(piece)` gives a
 * drawing as a loaded picture or null; `picture` is the player's (an HTMLImageElement or null).
 */
export function drawEntrance(ctx, frame, o) {
  const { w, h, u, atX = 0.5, atY = 0.32, art, picture, name, pixelArt = false, lookFont = '' } = o;
  const f = frame;
  if (f.dim > 0) {
    ctx.fillStyle = `rgba(0,0,0,${f.dim})`;
    ctx.fillRect(0, 0, w, h);
  }
  if (f.vig > 0) {
    const g = ctx.createRadialGradient(w * atX, h * atY, 0, w * atX, h * atY, Math.max(w, h) * 0.75);
    g.addColorStop(0, 'rgba(0,0,0,0)');
    g.addColorStop(0.45, 'rgba(0,0,0,0.05)');
    g.addColorStop(1, 'rgba(0,0,0,0.85)');
    ctx.save();
    ctx.globalAlpha = f.vig;
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, w, h);
    ctx.restore();
  }
  ctx.save();
  ctx.translate(w * atX + f.shake.x * u, h * atY + f.shake.y * u);
  ctx.imageSmoothingEnabled = !pixelArt;
  pieces(ctx, f.back, u, art);
  const g = f.group;
  if (g.o > 0.001) {
    ctx.save();
    ctx.translate(g.x * u, g.y * u);
    ctx.rotate(g.r * DEG);
    ctx.scale(g.s, g.s);
    ctx.globalAlpha *= g.o;
    pieces(ctx, f.gback, u, art);
    plate(ctx, f, u, art, pixelArt);
    pieces(ctx, f.gmid, u, art);
    avatar(ctx, f, u, picture, name);
    title(ctx, f, u, name, lookFont);
    pieces(ctx, f.gfront, u, art);
    ctx.restore();
  }
  pieces(ctx, f.front, u, art);
  ctx.restore();
  if (f.flash.o > 0.001) {
    ctx.fillStyle = rgba(f.flash.c, Math.min(1, f.flash.o));
    ctx.fillRect(0, 0, w, h);
  }
}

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
    const u = Math.min(h * 0.08, w / 7.4);
    drawEntrance(ctx, entranceFrame(n.entrance, elapsed, n.seed || 0, n.name || '', n.accent || '#8c52ff'), {
      w, h, u, atY: this.atY, name: n.name || '', picture: n.img, pixelArt: n.entrance === 'pixel',
      art: (piece) => entranceArt(n.entrance, piece), lookFont: entranceFont(n.entrance),
    });
  }
}
