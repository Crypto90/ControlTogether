// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Nameplates (docs/controller-skins.md "Nameplates"): a frame around a player's picture and the
// colour of their name, together, as everybody sees them: in the friends list, at the players in a
// session, on the pictures of a game night. Each is drawn from a few numbers (its colours, what
// decorates its ring, how that moves), the same in every app (the app's controls/Nameplate.qml draws
// these with the same numbers), so a nameplate is a few bytes on the wire, never a picture.
//
// drawFrame(ctx, plate, cx, cy, r, t): the frame around a picture of radius r at (cx, cy), t seconds
// into its motion (0 for a still picture); fillName(ctx, plate, text, x, y): the name in its colours.
// Only what the browser's canvas and the app's QML Canvas both draw alike, in JavaScript the app's
// engine reads too (no spread of objects or arguments): the app loads this very file
// (gui/src/qml/controls/nameplates.mjs, a copy word for word: test/web/nameplates.test.mjs).

/**
 * The nameplates: id -> {name, ring (the frame's colours, clockwise from the top), glow (its light),
 * text (the name's colours, left to right), deco (what sits on the ring: DECO below), accent (the
 * decoration's own colours), exclusive (never sold: Kindred, of Bring your friends' set), look (the
 * stream look whose full set it belongs to: promo/looks/RULES.md "Full set")}.
 */
export const NAMEPLATES = {
  aurora: { name: 'Aurora', ring: ['#00f2ff', '#8c52ff', '#f0469b', '#ffd166', '#00f2ff'], glow: 'rgba(140, 82, 255, 0.65)',
    text: ['#7cf7ff', '#b89bff', '#ff8cc6'], deco: 'shimmer', accent: ['#ffffff'] },
  laurel: { name: 'Gold Laurel', ring: ['#fff1b8', '#e8b64c', '#a8741a', '#e8b64c', '#fff1b8'], glow: 'rgba(232, 182, 76, 0.55)',
    text: ['#fff1b8', '#f0c45a', '#d99a2b'], deco: 'laurel', accent: ['#e8b64c', '#fff1b8'] },
  neon: { name: 'Neon Pulse', ring: ['#00f2ff', '#00f2ff', '#ff2bd6', '#ff2bd6', '#00f2ff'], glow: 'rgba(0, 242, 255, 0.75)',
    text: ['#5ff8ff', '#ff6be3'], deco: 'double', accent: ['#ff2bd6'] },
  ember: { name: 'Ember', ring: ['#ffd36e', '#ff7a2f', '#e3262f', '#ff7a2f', '#ffd36e'], glow: 'rgba(255, 106, 47, 0.6)',
    text: ['#ffd36e', '#ff7a2f', '#ff4b3e'], deco: 'sparks', accent: ['#ffd36e', '#ff7a2f'], look: 'ember' },
  frost: { name: 'Frost', ring: ['#ffffff', '#bfe9ff', '#6cc4ff', '#bfe9ff', '#ffffff'], glow: 'rgba(140, 210, 255, 0.6)',
    text: ['#ffffff', '#b8e6ff', '#7fcbff'], deco: 'crystals', accent: ['#ffffff', '#bfe9ff'] },
  pixel: { name: 'Pixel', ring: ['#39ff8f', '#39ff8f', '#ffe14d', '#ff5e9c', '#39ff8f'], glow: 'rgba(57, 255, 143, 0.5)',
    text: ['#39ff8f', '#ffe14d', '#ff5e9c'], deco: 'steps', accent: ['#39ff8f', '#ffe14d', '#ff5e9c'] },
  galaxy: { name: 'Galaxy', ring: ['#1b0f4a', '#5b2bd6', '#c06bff', '#3c7bff', '#1b0f4a'], glow: 'rgba(120, 80, 255, 0.7)',
    text: ['#c9b5ff', '#8fb3ff', '#ffffff'], deco: 'stars', accent: ['#ffffff', '#cfe0ff'] },
  sweetheart: { name: 'Sweetheart', ring: ['#ff9ac7', '#ff4f8b', '#d81b60', '#ff4f8b', '#ff9ac7'], glow: 'rgba(255, 79, 139, 0.6)',
    text: ['#ffc2dc', '#ff6fa3'], deco: 'hearts', accent: ['#ff4f8b', '#ffc2dc'], look: 'sweetheart' },
  sakura: { name: 'Sakura', ring: ['#ffe4ef', '#ffb3cf', '#f48fb1', '#ffb3cf', '#ffe4ef'], glow: 'rgba(255, 179, 207, 0.55)',
    text: ['#ffe4ef', '#ff9fc2'], deco: 'petals', accent: ['#ffc6dc', '#ff9fc2'] },
  deepsea: { name: 'Abyss', ring: ['#00e5ff', '#0091ea', '#01579b', '#0091ea', '#00e5ff'], glow: 'rgba(0, 170, 255, 0.6)',
    text: ['#9ff4ff', '#3fc3ff'], deco: 'bubbles', accent: ['#c9fbff'] },
  thunder: { name: 'Thunder', ring: ['#fff59d', '#ffd400', '#3d5afe', '#ffd400', '#fff59d'], glow: 'rgba(255, 212, 0, 0.6)',
    text: ['#fff59d', '#ffd400', '#8ea2ff'], deco: 'bolts', accent: ['#ffe94d', '#ffffff'] },
  royal: { name: 'Royal', ring: ['#ffd76a', '#7b2ff7', '#4a148c', '#7b2ff7', '#ffd76a'], glow: 'rgba(123, 47, 247, 0.6)',
    text: ['#ffe28a', '#c59bff'], deco: 'crown', accent: ['#ffd76a', '#ff4f8b'] },
  orbit: { name: 'Orbit', ring: ['#9be7ff', '#4dd0e1', '#26a69a', '#4dd0e1', '#9be7ff'], glow: 'rgba(77, 208, 225, 0.55)',
    text: ['#c8f6ff', '#6fe0ea'], deco: 'orbit', accent: ['#ff8a65', '#ffe0b2'] },
  slime: { name: 'Slime', ring: ['#ccff90', '#76ff03', '#33b800', '#76ff03', '#ccff90'], glow: 'rgba(118, 255, 3, 0.55)',
    text: ['#e2ffb8', '#8dff3a'], deco: 'drips', accent: ['#76ff03', '#b2ff59'] },
  jungle: { name: 'Jungle', ring: ['#a5d66f', '#43a047', '#1b5e20', '#43a047', '#a5d66f'], glow: 'rgba(67, 160, 71, 0.55)',
    text: ['#c5e8a0', '#66bb6a'], deco: 'vines', accent: ['#66bb6a', '#2e7d32', '#ff8a80'] },
  turbo: { name: 'Turbo', ring: ['#ffffff', '#ff1744', '#ffffff', '#ff1744', '#ffffff'], glow: 'rgba(255, 23, 68, 0.55)',
    text: ['#ffffff', '#ff5a6e'], deco: 'checker', accent: ['#ffffff', '#111111', '#ff1744'] },
  rhythm: { name: 'Rhythm', ring: ['#ea80fc', '#7c4dff', '#18ffff', '#7c4dff', '#ea80fc'], glow: 'rgba(124, 77, 255, 0.6)',
    text: ['#f3b0ff', '#6ff8ff'], deco: 'notes', accent: ['#ffffff', '#18ffff'] },
  jewel: { name: 'Jewel', ring: ['#e0f7fa', '#80deea', '#ce93d8', '#80deea', '#e0f7fa'], glow: 'rgba(206, 147, 216, 0.55)',
    text: ['#ffffff', '#d7b4ff', '#9ff0ff'], deco: 'gems', accent: ['#ff4081', '#40c4ff', '#69f0ae', '#ffd740'] },
  winter: { name: 'Winter', ring: ['#ffffff', '#e3f2fd', '#90caf9', '#e3f2fd', '#ffffff'], glow: 'rgba(187, 222, 251, 0.6)',
    text: ['#ffffff', '#bbdefb'], deco: 'snow', accent: ['#ffffff'] },
  kitty: { name: 'Kitty', ring: ['#ffd1e8', '#ff8fc7', '#b388ff', '#ff8fc7', '#ffd1e8'], glow: 'rgba(255, 143, 199, 0.55)',
    text: ['#ffd1e8', '#d4b3ff'], deco: 'ears', accent: ['#ff8fc7', '#ffd1e8'] },
  imp: { name: 'Imp', ring: ['#ff8a80', '#ff1744', '#7f0000', '#ff1744', '#ff8a80'], glow: 'rgba(255, 23, 68, 0.6)',
    text: ['#ff9e9e', '#ff3d5a'], deco: 'horns', accent: ['#ff1744', '#ff8a80'] },
  angel: { name: 'Angel', ring: ['#ffffff', '#fff8e1', '#ffe082', '#fff8e1', '#ffffff'], glow: 'rgba(255, 236, 179, 0.7)',
    text: ['#ffffff', '#ffe9a8'], deco: 'halo', accent: ['#ffe082', '#ffffff'] },
  glitch: { name: 'Glitch', ring: ['#ffffff', '#00ffd5', '#ffffff', '#ff2a6d', '#ffffff'], glow: 'rgba(0, 255, 213, 0.5)',
    text: ['#00ffd5', '#ffffff', '#ff2a6d'], deco: 'glitch', accent: ['#00ffd5', '#ff2a6d'] },
  sunburst: { name: 'Sunburst', ring: ['#fff3c4', '#ffb300', '#ff6f00', '#ffb300', '#fff3c4'], glow: 'rgba(255, 179, 0, 0.6)',
    text: ['#fff3c4', '#ffb300', '#ff8a3d'], deco: 'rays', accent: ['#ffcc33', '#fff3c4'] },
  // Bring your friends' own (docs/friends.md): four lights, the one who brought them and the three who
  // came, linked by threads, gathering now and then
  kindred: { name: 'Kindred', ring: ['#ffd59a', '#ffb84d', '#f0469b', '#8c52ff', '#ffd59a'], glow: 'rgba(255, 184, 77, 0.6)',
    text: ['#ffd59a', '#ff8cc6', '#b89bff'], deco: 'kindred', accent: ['#ffb84d', '#f0469b', '#8c52ff', '#4dd0e1'], exclusive: true },
};

/**
 * The looks' own nameplates (promo/looks/RULES.md "Full set"), as the looks server lists those out
 * (`plates`, server/looks/README.md): data only, each drawn with a decoration of DECO, so that a new
 * look's nameplate needs no new app. Kept here once the app or page has read the list (addPlates()).
 */
const SERVED = {};

/** A list of nameplates from the looks server (its `plates`), checked, added to those known here. */
export function addPlates(list) {
  const colour = (c) => typeof c === 'string' && (/^#[0-9a-f]{6}$/i.test(c) || /^rgba\(\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*(0|1|0?\.\d+)\s*\)$/.test(c));
  const colours = (v, most) => (Array.isArray(v) ? v.filter(colour).slice(0, most) : []);
  let added = 0;
  for (const p of Array.isArray(list) ? list : []) {
    if (!p || typeof p !== 'object' || typeof p.id !== 'string' || !/^[a-z0-9][a-z0-9-]{0,31}$/.test(p.id)) continue;
    if (Object.prototype.hasOwnProperty.call(NAMEPLATES, p.id)) continue;
    const ring = colours(p.ring, 8);
    const text = colours(p.text, 3);
    if (ring.length < 2 || text.length < 2 || !colour(p.glow)) continue;
    const accent = colours(p.accent, 6);
    const plate = {
      name: typeof p.name === 'string' && p.name.trim() ? p.name.trim().slice(0, 40) : p.id,
      ring, glow: p.glow, text,
      // A decoration this version does not know: the ring alone, in its colours
      deco: typeof p.deco === 'string' && Object.prototype.hasOwnProperty.call(DECO, p.deco) ? p.deco : '',
      accent: accent.length ? accent : [ring[0]],
    };
    if (typeof p.look === 'string' && /^[a-z0-9][a-z0-9-]{0,39}$/.test(p.look)) plate.look = p.look;
    if (p.earned === true) plate.exclusive = true;
    SERVED[p.id] = plate;
    added++;
  }
  return added;
}

/** Every nameplate known here: the apps' own, then the looks' own the server listed. */
export function allPlates() {
  return Object.assign({}, NAMEPLATES, SERVED);
}

/** Whether a nameplate is sold (on Ko-fi), not only earned (Kindred). */
export function sold(id) {
  const all = allPlates();
  return Object.prototype.hasOwnProperty.call(all, id) && !all[id].exclusive;
}

/** A nameplate by its id (the apps' own, or a look's the server listed), or null. */
export function nameplateOf(id) {
  if (typeof id !== 'string') return null;
  if (Object.prototype.hasOwnProperty.call(NAMEPLATES, id)) return Object.assign({ id }, NAMEPLATES[id]);
  return Object.prototype.hasOwnProperty.call(SERVED, id) ? Object.assign({ id }, SERVED[id]) : null;
}

// ------------------------------------------------------------------ small shapes

/**
 * An oval at (x, y), turned by `turn`, added to the path (begun before): the browser's ellipse() and
 * the app's QML Canvas take different numbers, this the same everywhere.
 */
function oval(ctx, x, y, rx, ry, turn = 0) {
  ctx.save();
  ctx.translate(x, y);
  ctx.rotate(turn);
  ctx.scale(rx, ry);
  ctx.moveTo(1, 0);
  ctx.arc(0, 0, 1, 0, Math.PI * 2);
  ctx.restore();
}

/** A gradient round (cx, cy) from `start` (the browser's conic one; the app's QML Canvas: its conical one). */
function roundGradient(ctx, start, cx, cy, rr) {
  if (typeof ctx.createConicGradient === 'function') return ctx.createConicGradient(start, cx, cy);
  if (typeof ctx.createConicalGradient === 'function') return ctx.createConicalGradient(cx, cy, -start);
  return ctx.createLinearGradient(cx - rr, cy - rr, cx + rr, cy + rr);
}

function star(ctx, x, y, outer, inner, points = 5, turn = 0) {
  ctx.beginPath();
  for (let i = 0; i < points * 2; i++) {
    const r = i % 2 ? inner : outer;
    const a = turn - Math.PI / 2 + (i * Math.PI) / points;
    if (i) ctx.lineTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
    else ctx.moveTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
  }
  ctx.closePath();
}

function heart(ctx, x, y, s) {
  ctx.beginPath();
  ctx.moveTo(x, y + s * 0.35);
  ctx.bezierCurveTo(x - s * 1.1, y - s * 0.35, x - s * 0.45, y - s * 1.05, x, y - s * 0.45);
  ctx.bezierCurveTo(x + s * 0.45, y - s * 1.05, x + s * 1.1, y - s * 0.35, x, y + s * 0.35);
  ctx.closePath();
}

function around(cx, cy, r, a) {
  return [cx + Math.cos(a) * r, cy + Math.sin(a) * r];
}

/** A #rrggbb colour at an opacity, as rgba() (a gradient into it keeps its hue, never darkens). */
function faded(hex, alpha) {
  const n = parseInt(String(hex).slice(1, 7), 16) || 0;
  return `rgba(${(n >> 16) & 255}, ${(n >> 8) & 255}, ${n & 255}, ${alpha})`;
}

/** A flare's four thin points round (x, y). */
function spikesAt(ctx, x, y, len, colour, width) {
  ctx.strokeStyle = colour;
  ctx.lineWidth = width;
  ctx.beginPath();
  ctx.moveTo(x - len, y);
  ctx.lineTo(x + len, y);
  ctx.moveTo(x, y - len);
  ctx.lineTo(x, y + len);
  ctx.stroke();
}

/** A soft dot of light. */
function glint(ctx, x, y, s, colour = 'rgba(255, 255, 255, 0.95)') {
  const g = ctx.createRadialGradient(x, y, 0, x, y, s);
  g.addColorStop(0, colour);
  g.addColorStop(1, 'rgba(255, 255, 255, 0)');
  ctx.fillStyle = g;
  ctx.beginPath();
  ctx.arc(x, y, s, 0, Math.PI * 2);
  ctx.fill();
}

// ------------------------------------------------------------------ what sits on the ring

/** Each decoration: (ctx, plate, cx, cy, r (the picture), rr (the ring's middle), w (its width), t). */
/** A jigsaw frame round the ring for a pair's two nameplates: pieces of sky over sea, one missing, the partner's
 *  piece floating beside the gap. day: a sunset sky with a sun; otherwise a night sky with a moon and stars. */
function jigsawFrame(ctx, p, cx, cy, rr, w, t, day) {
  const n = 10;
  const rin = rr + w * 0.5, rout = rr + w * 2.1, mid = (rin + rout) / 2;
  const kr = (rout - rin) * 0.28;
  const step = (Math.PI * 2) / n;
  const edge = (k) => -Math.PI / 2 + k * step;
  // The gap: upper right for the day piece, upper left for the night one, so the two fit side by side
  const gap = day ? 1 : 8;
  const sky = ctx.createLinearGradient(0, cy - rout, 0, cy + rout);
  sky.addColorStop(0, p.ring[0]);
  sky.addColorStop(0.5, p.accent[0]);
  sky.addColorStop(1, p.accent[2]);
  const knob = (k) => {
    const a = edge(k);
    const sgn = k % 2 ? 1 : -1;
    const [mx, my] = around(cx, cy, mid, a);
    const tx = -Math.sin(a) * sgn, ty = Math.cos(a) * sgn;
    return { a, sgn, x: mx + tx * kr * 0.8, y: my + ty * kr * 0.8, fx: tx, fy: ty };
  };
  const cut = (k) => {
    const c = knob(k);
    const [n1x, n1y] = around(cx, cy, mid - kr * 0.55, c.a);
    const [n2x, n2y] = around(cx, cy, mid + kr * 0.55, c.a);
    const t1 = Math.atan2(n1y - c.y, n1x - c.x), t2 = Math.atan2(n2y - c.y, n2x - c.x);
    const far = Math.atan2(c.fy, c.fx);
    const norm = (v) => ((v % (Math.PI * 2)) + Math.PI * 2) % (Math.PI * 2);
    const anti = !(norm(far - t1) < norm(t2 - t1));
    const [ix, iy] = around(cx, cy, rin, c.a);
    const [ox, oy] = around(cx, cy, rout, c.a);
    ctx.moveTo(ix, iy);
    ctx.lineTo(n1x, n1y);
    ctx.arc(c.x, c.y, kr, t1, t2, anti);
    ctx.lineTo(ox, oy);
  };
  // The pieces: one band of sky and sea, the window kept clear
  ctx.fillStyle = sky;
  ctx.beginPath();
  ctx.arc(cx, cy, rout, 0, Math.PI * 2);
  ctx.arc(cx, cy, rin, 0, Math.PI * 2, true);
  ctx.fill();
  // The light in the sky: a low sun, or a moon with stars
  const [lx, ly] = around(cx, cy, mid, -Math.PI / 2 + (day ? -0.25 : 0.25));
  if (day) {
    glint(ctx, lx, ly, w * 1.4, 'rgba(255, 240, 176, 0.9)');
    ctx.fillStyle = '#fff6d0';
    ctx.beginPath();
    ctx.arc(lx, ly, w * 0.42, 0, Math.PI * 2);
    ctx.fill();
  } else {
    glint(ctx, lx, ly, w * 1.1, 'rgba(220, 230, 255, 0.7)');
    ctx.fillStyle = '#eef2ff';
    ctx.beginPath();
    ctx.arc(lx, ly, w * 0.38, 0, Math.PI * 2);
    ctx.fill();
    for (let i = 0; i < 7; i++) {
      const tw = 0.5 + 0.5 * Math.sin(t * 2 + i * 1.9);
      const [sx, sy] = around(cx, cy, rin + (rout - rin) * (0.25 + 0.5 * ((i * 0.37) % 1)), -Math.PI * (0.95 - i * 0.13));
      glint(ctx, sx, sy, w * 0.2 * (0.5 + tw), 'rgba(255, 255, 255, 0.9)');
    }
  }
  // Glitter on the sea in the lower pieces
  for (let i = 0; i < 6; i++) {
    const lit = Math.max(0, Math.sin(t * 2.2 + i * 1.7));
    const [gx, gy] = around(cx, cy, mid + (i % 2 ? 0.3 : -0.3) * w, Math.PI * (0.2 + i * 0.12));
    glint(ctx, gx, gy, w * 0.35 * lit, day ? 'rgba(255, 236, 190, 0.9)' : 'rgba(210, 225, 255, 0.85)');
  }
  // The missing piece: night shows through, the neighbours' knobs reaching into it
  ctx.fillStyle = '#0c0a16';
  ctx.beginPath();
  ctx.arc(cx, cy, rout + 1, edge(gap), edge(gap + 1));
  ctx.arc(cx, cy, rin - 1, edge(gap + 1), edge(gap), true);
  ctx.closePath();
  ctx.fill();
  for (const k of [gap, gap + 1]) {
    const c = knob(k);
    const intoGap = (k === gap && c.sgn > 0) || (k === gap + 1 && c.sgn < 0);
    ctx.fillStyle = intoGap ? sky : '#0c0a16';
    ctx.beginPath();
    ctx.arc(c.x, c.y, kr, 0, Math.PI * 2);
    ctx.fill();
  }
  // The cuts between the pieces and the frame's edges
  ctx.strokeStyle = 'rgba(20, 12, 30, 0.75)';
  ctx.lineWidth = Math.max(1, w * 0.09);
  ctx.lineJoin = 'round';
  ctx.beginPath();
  for (let k = 0; k < n; k++) cut(k);
  ctx.stroke();
  ctx.beginPath();
  ctx.arc(cx, cy, rout, edge(gap + 1), edge(gap) + Math.PI * 2);
  ctx.moveTo(cx + Math.cos(edge(gap)) * rin, cy + Math.sin(edge(gap)) * rin);
  ctx.arc(cx, cy, rin, edge(gap), edge(gap + 1), false);
  ctx.stroke();
  ctx.beginPath();
  ctx.arc(cx, cy, rin, edge(gap + 1), edge(gap) + Math.PI * 2);
  ctx.stroke();
  // The partner's piece, floating out beside the gap, turning a little
  const ga = (edge(gap) + edge(gap + 1)) / 2;
  const [fx, fy] = around(cx, cy, rout + w * 1.7 + Math.sin(t * 1.4) * w * 0.25, ga);
  const sz = w * 1.25;
  ctx.save();
  ctx.translate(fx, fy);
  ctx.rotate(ga + Math.PI / 2 + Math.sin(t * 0.9) * 0.18);
  const pg = ctx.createLinearGradient(0, -sz, 0, sz);
  pg.addColorStop(0, '#ffffff');
  pg.addColorStop(0.4, p.accent[1]);
  pg.addColorStop(1, p.accent[1]);
  ctx.fillStyle = pg;
  ctx.strokeStyle = 'rgba(20, 12, 30, 0.75)';
  ctx.lineWidth = Math.max(1, w * 0.09);
  ctx.beginPath();
  ctx.moveTo(-sz, -sz);
  ctx.lineTo(-sz * 0.3, -sz);
  ctx.arc(0, -sz - sz * 0.22, sz * 0.34, Math.PI * 0.75, Math.PI * 0.25, false);
  ctx.lineTo(sz, -sz);
  ctx.lineTo(sz, -sz * 0.3);
  ctx.arc(sz + sz * 0.22, 0, sz * 0.34, Math.PI * 1.25, Math.PI * 0.75, false);
  ctx.lineTo(sz, sz);
  ctx.lineTo(-sz, sz);
  ctx.closePath();
  ctx.fill();
  ctx.stroke();
  ctx.restore();
  glint(ctx, fx - sz * 0.4, fy - sz * 0.4, w * 0.5 * (0.6 + 0.4 * Math.sin(t * 2)), 'rgba(255, 255, 255, 0.8)');
}

/** A suit's pip at (x, y), about 2s tall, in its colour. */
function suitPip(ctx, suit, x, y, s, colour) {
  ctx.fillStyle = colour;
  if (suit === 'hearts') {
    heart(ctx, x, y + s * 0.35, s * 0.95);
    ctx.fill();
  } else if (suit === 'diamonds') {
    ctx.beginPath();
    ctx.moveTo(x, y - s);
    ctx.lineTo(x + s * 0.72, y);
    ctx.lineTo(x, y + s);
    ctx.lineTo(x - s * 0.72, y);
    ctx.closePath();
    ctx.fill();
  } else if (suit === 'clubs') {
    ctx.beginPath();
    ctx.arc(x, y - s * 0.45, s * 0.42, 0, Math.PI * 2);
    ctx.moveTo(x - s * 0.06 + s * 0.42, y + s * 0.12);
    ctx.arc(x - s * 0.48, y + s * 0.12, s * 0.42, 0, Math.PI * 2);
    ctx.moveTo(x + s * 0.48 + s * 0.42, y + s * 0.12);
    ctx.arc(x + s * 0.48, y + s * 0.12, s * 0.42, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x + s * 0.3, y + s * 0.95);
    ctx.lineTo(x - s * 0.3, y + s * 0.95);
    ctx.closePath();
    ctx.fill();
  } else {
    ctx.save();
    ctx.translate(x, y - s * 0.05);
    ctx.rotate(Math.PI);
    heart(ctx, 0, s * 0.35, s * 0.95);
    ctx.fill();
    ctx.restore();
    ctx.beginPath();
    ctx.moveTo(x, y + s * 0.1);
    ctx.lineTo(x + s * 0.3, y + s * 0.95);
    ctx.lineTo(x - s * 0.3, y + s * 0.95);
    ctx.closePath();
    ctx.fill();
  }
}

/** The four aces fanned out by the ring, the wearer's own on top, and a stack of chips in its colours. */
function acesFan(ctx, p, cx, cy, rr, w, t, suit) {
  const ink = (su) => (su === 'hearts' || su === 'diamonds' ? '#d42a3c' : '#1c1c26');
  const order = ['spades', 'hearts', 'clubs', 'diamonds'].filter((su) => su !== suit);
  const wC = w * 3.0, hC = w * 4.2;
  const [px, py] = around(cx, cy, rr + w * 0.4, -Math.PI * 0.25);
  const base = -Math.PI * 0.24 + Math.PI / 2;
  const card = (su, a, lift, top) => {
    ctx.save();
    ctx.translate(px, py);
    ctx.rotate(a);
    ctx.translate(0, -lift);
    const x0 = -wC / 2, y0 = -hC, rad = wC * 0.14;
    ctx.beginPath();
    ctx.moveTo(x0 + rad, y0);
    ctx.lineTo(x0 + wC - rad, y0);
    ctx.quadraticCurveTo(x0 + wC, y0, x0 + wC, y0 + rad);
    ctx.lineTo(x0 + wC, -rad);
    ctx.quadraticCurveTo(x0 + wC, 0, x0 + wC - rad, 0);
    ctx.lineTo(x0 + rad, 0);
    ctx.quadraticCurveTo(x0, 0, x0, -rad);
    ctx.lineTo(x0, y0 + rad);
    ctx.quadraticCurveTo(x0, y0, x0 + rad, y0);
    ctx.closePath();
    ctx.fillStyle = '#fbf6ea';
    ctx.shadowColor = 'rgba(0, 0, 0, 0.45)';
    ctx.shadowBlur = w * 0.4;
    ctx.fill();
    ctx.shadowBlur = 0;
    ctx.strokeStyle = top ? p.accent[1] : 'rgba(60, 50, 40, 0.45)';
    ctx.lineWidth = Math.max(1, w * (top ? 0.1 : 0.06));
    ctx.stroke();
    // The corner: an A and a small pip under it
    const ax = x0 + wC * 0.2, ay = y0 + wC * 0.24;
    ctx.strokeStyle = ink(su);
    ctx.lineWidth = Math.max(1, w * 0.08);
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.moveTo(ax - wC * 0.08, ay + wC * 0.1);
    ctx.lineTo(ax, ay - wC * 0.1);
    ctx.lineTo(ax + wC * 0.08, ay + wC * 0.1);
    ctx.moveTo(ax - wC * 0.045, ay + wC * 0.03);
    ctx.lineTo(ax + wC * 0.045, ay + wC * 0.03);
    ctx.stroke();
    suitPip(ctx, su, ax, ay + wC * 0.3, wC * 0.08, ink(su));
    // The ace's big pip in the middle
    suitPip(ctx, su, 0, -hC * 0.48, wC * 0.26, ink(su));
    ctx.restore();
  };
  card(order[0], base - 0.54, 0, false);
  card(order[1], base - 0.18, 0, false);
  card(order[2], base + 0.54, 0, false);
  card(suit, base + 0.18, w * (0.35 + 0.2 * Math.sin(t * 1.6)), true);
  // A twinkle on the own ace
  const tw = Math.max(0, Math.sin(t * 2.2));
  const [sx, sy] = around(cx, cy, rr + w * 4.6, -Math.PI * 0.2);
  glint(ctx, sx, sy, w * 0.6 * tw);
  spikesAt(ctx, sx, sy, w * 0.8 * tw, 'rgba(255, 255, 255, 0.9)', Math.max(1, w * 0.05));
  // Chips stacked at the lower left, in the suit's two colours
  const [qx, qy] = around(cx, cy, rr + w * 2.4, Math.PI * 0.8);
  const cr = w * 1.5;
  for (let k = 0; k < 4; k++) {
    const y = qy - k * w * 0.48;
    const colour = k % 2 ? p.accent[1] : p.accent[0];
    ctx.fillStyle = 'rgba(0, 0, 0, 0.35)';
    ctx.beginPath();
    oval(ctx, qx, y + w * 0.18, cr, cr * 0.4, 0);
    ctx.fill();
    ctx.fillStyle = colour;
    ctx.beginPath();
    oval(ctx, qx, y, cr, cr * 0.4, 0);
    ctx.fill();
    // The edge spots
    ctx.fillStyle = 'rgba(255, 255, 255, 0.85)';
    for (let q = 0; q < 6; q++) {
      const a = (q / 6) * Math.PI * 2 + k;
      ctx.beginPath();
      oval(ctx, qx + Math.cos(a) * cr * 0.8, y + Math.sin(a) * cr * 0.32, w * 0.2, w * 0.09, a);
      ctx.fill();
    }
  }
  const topY = qy - 3 * w * 0.48;
  suitPip(ctx, suit, qx, topY, w * 0.36, 'rgba(255, 255, 255, 0.85)');
}

const DECO = {
  // ---- the looks' own
  steam(ctx, p, cx, cy, r, rr, w, t) {
    // Steam curling up from the top of the cup's rim, three wisps; two coffee beans on the ring below
    ctx.lineCap = 'round';
    for (let i = 0; i < 3; i++) {
      const x0 = cx + (i - 1) * w * 2.2;
      const phase = (t * 0.45 + i * 0.33) % 1;
      const y0 = cy - rr - w * 0.4 - phase * w * 1.2;
      const g = ctx.createLinearGradient(0, y0, 0, y0 - w * 6);
      g.addColorStop(0, 'rgba(248, 232, 208, 0)');
      g.addColorStop(0.25, 'rgba(248, 232, 208, ' + (0.75 * (1 - phase * 0.6)).toFixed(3) + ')');
      g.addColorStop(1, 'rgba(248, 232, 208, 0)');
      ctx.strokeStyle = g;
      ctx.lineWidth = Math.max(1, w * 0.42);
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      const sway = Math.sin(t * 1.3 + i) * w * 0.9;
      ctx.bezierCurveTo(x0 + w * 1.4 + sway, y0 - w * 1.8, x0 - w * 1.4 + sway, y0 - w * 3.6, x0 + sway * 0.6, y0 - w * 5.6);
      ctx.stroke();
    }
    for (const [a, turn] of [[Math.PI * 0.68, 0.5], [Math.PI * 0.32, -0.6]]) {
      const [x, y] = around(cx, cy, rr + w * 0.15, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn + Math.sin(t * 1.1) * 0.08);
      ctx.fillStyle = p.accent[1];
      ctx.shadowColor = 'rgba(0, 0, 0, 0.5)';
      ctx.shadowBlur = w * 0.6;
      ctx.beginPath();
      oval(ctx, 0, 0, w * 1.15, w * 0.8, 0);
      ctx.fill();
      ctx.shadowBlur = 0;
      // The bean's crease
      ctx.strokeStyle = 'rgba(248, 232, 208, 0.55)';
      ctx.lineWidth = Math.max(1, w * 0.16);
      ctx.beginPath();
      ctx.moveTo(-w * 0.8, 0);
      ctx.bezierCurveTo(-w * 0.3, -w * 0.35, w * 0.3, w * 0.35, w * 0.8, 0);
      ctx.stroke();
      ctx.restore();
    }
  },
  prism(ctx, p, cx, cy, r, rr, w, t) {
    // A glass prism on top of the ring: a white beam goes in, the spectrum fans out over the ring
    const px = cx, py = cy - rr - w * 1.1;
    const s = w * 1.9;
    const fan = 0.18 + 0.05 * Math.sin(t * 1.5);
    for (let i = 0; i < 6; i++) {
      const a = -0.15 + (i - 2.5) * fan * 0.5;
      ctx.strokeStyle = p.accent[i];
      ctx.globalAlpha = 0.8;
      ctx.lineWidth = Math.max(1, w * 0.35);
      ctx.beginPath();
      ctx.moveTo(px + s * 0.3, py + s * 0.1);
      ctx.lineTo(px + s * 0.3 + Math.cos(a) * w * 5.5, py + s * 0.1 + Math.sin(a) * w * 5.5 + w * 1.4);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
    // The beam coming in from the upper left
    const beam = ctx.createLinearGradient(px - w * 6, py - w * 2.5, px, py);
    beam.addColorStop(0, 'rgba(255, 255, 255, 0)');
    beam.addColorStop(1, 'rgba(255, 255, 255, 0.95)');
    ctx.strokeStyle = beam;
    ctx.lineWidth = Math.max(1, w * 0.4);
    ctx.beginPath();
    ctx.moveTo(px - w * 6, py - w * 2.5);
    ctx.lineTo(px - s * 0.2, py);
    ctx.stroke();
    // The prism itself: clear glass with a bright edge
    ctx.beginPath();
    ctx.moveTo(px, py - s * 0.75);
    ctx.lineTo(px + s * 0.75, py + s * 0.55);
    ctx.lineTo(px - s * 0.75, py + s * 0.55);
    ctx.closePath();
    ctx.fillStyle = 'rgba(220, 235, 255, 0.28)';
    ctx.fill();
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.9)';
    ctx.lineWidth = Math.max(1, w * 0.22);
    ctx.stroke();
    // Light caught by the ring, running round it
    for (let i = 0; i < 3; i++) {
      const [x, y] = around(cx, cy, rr, t * 0.9 + i * (Math.PI * 2 / 3));
      glint(ctx, x, y, w * 1.1, 'rgba(255, 255, 255, 0.8)');
    }
  },
  route(ctx, p, cx, cy, r, rr, w, t) {
    // A dotted route walked round the ring to a red X, a compass star on top
    const out = rr + w * 1.15;
    const from = Math.PI * 0.85, to = Math.PI * 2.2;
    const walked = ((t * 0.12) % 1);
    const dots = 16;
    for (let i = 0; i < dots; i++) {
      const k = i / (dots - 1);
      if (k > walked + 0.25) break;
      const [x, y] = around(cx, cy, out + Math.sin(k * 9) * w * 0.35, from + (to - from) * k);
      ctx.fillStyle = 'rgba(244, 228, 196, ' + (0.45 + 0.5 * Math.min(1, (walked + 0.25 - k) * 4)).toFixed(3) + ')';
      ctx.beginPath();
      ctx.arc(x, y, Math.max(1, w * 0.2), 0, Math.PI * 2);
      ctx.fill();
    }
    // X marks the spot
    const [xx, xy] = around(cx, cy, out, to);
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = Math.max(1.5, w * 0.42);
    ctx.lineCap = 'round';
    ctx.shadowColor = 'rgba(192, 48, 72, 0.8)';
    ctx.shadowBlur = w;
    const xs = w * 0.85;
    ctx.beginPath();
    ctx.moveTo(xx - xs, xy - xs);
    ctx.lineTo(xx + xs, xy + xs);
    ctx.moveTo(xx + xs, xy - xs);
    ctx.lineTo(xx - xs, xy + xs);
    ctx.stroke();
    ctx.shadowBlur = 0;
    // The compass rose's star at the top, turning a little as if found north
    const [sx, sy] = around(cx, cy, rr + w * 0.2, -Math.PI / 2);
    ctx.save();
    ctx.translate(sx, sy);
    ctx.rotate(Math.sin(t * 0.8) * 0.15);
    ctx.fillStyle = p.accent[1];
    ctx.beginPath();
    for (let i = 0; i < 8; i++) {
      const a = (i / 8) * Math.PI * 2 - Math.PI / 2;
      const len = i % 2 === 0 ? w * 2.1 : w * 0.7;
      ctx.lineTo(Math.cos(a) * len, Math.sin(a) * len);
    }
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.moveTo(0, -w * 2.1);
    ctx.lineTo(w * 0.45, 0);
    ctx.lineTo(-w * 0.45, 0);
    ctx.closePath();
    ctx.fill();
    ctx.restore();
  },
  geode(ctx, p, cx, cy, r, rr, w, t) {
    // Crystal clusters growing on the ring from below, amethyst and citrine, light running in them
    const clusters = [[Math.PI * 0.72, 0, 3], [Math.PI * 0.28, 1, 3], [Math.PI * 1.08, 0, 2], [Math.PI * -0.08, 1, 2]];
    for (const [a, colour, n] of clusters) {
      const [bx, by] = around(cx, cy, rr, a);
      for (let k = 0; k < n; k++) {
        const tilt = a + (k - (n - 1) / 2) * 0.38;
        const len = w * (n === 3 ? 4.2 - Math.abs(k - 1) * 1.1 : 2.9 - k * 0.6);
        const dirx = Math.cos(tilt), diry = Math.sin(tilt);
        const nx = -diry, ny = dirx;
        const hw = w * 0.62;
        const tipx = bx + dirx * len, tipy = by + diry * len;
        const g = ctx.createLinearGradient(bx, by, tipx, tipy);
        g.addColorStop(0, colour === 0 ? '#4a1a8a' : '#a06a10');
        g.addColorStop(0.6, p.accent[colour]);
        g.addColorStop(1, p.accent[2]);
        ctx.fillStyle = g;
        ctx.beginPath();
        ctx.moveTo(bx + nx * hw, by + ny * hw);
        ctx.lineTo(bx + nx * hw + dirx * len * 0.75, by + ny * hw + diry * len * 0.75);
        ctx.lineTo(tipx, tipy);
        ctx.lineTo(bx - nx * hw + dirx * len * 0.75, by - ny * hw + diry * len * 0.75);
        ctx.lineTo(bx - nx * hw, by - ny * hw);
        ctx.closePath();
        ctx.fill();
        // The facet's bright edge
        ctx.strokeStyle = 'rgba(255, 255, 255, 0.45)';
        ctx.lineWidth = Math.max(1, w * 0.12);
        ctx.beginPath();
        ctx.moveTo(bx + dirx * len * 0.2, by + diry * len * 0.2);
        ctx.lineTo(tipx, tipy);
        ctx.stroke();
        // A sparkle that runs up a crystal now and then
        const run = (t * 0.6 + k * 0.3 + a) % 1.6;
        if (run < 1) glint(ctx, bx + dirx * len * run, by + diry * len * run, w * 0.9);
      }
    }
  },
  trails(ctx, p, cx, cy, r, rr, w, t) {
    // Long-exposure light trails racing round: a blue one and a lime one, each with a long fading tail
    ctx.lineCap = 'round';
    for (const [colour, speed, lane, start] of [[p.accent[0], 1.6, 0.0, 0], [p.accent[1], 1.25, 1.05, 2.2]]) {
      const head = start + t * speed;
      const out = rr + w * (0.1 + lane);
      const parts = 14;
      for (let i = 0; i < parts; i++) {
        const a0 = head - (i + 1) * 0.11, a1 = head - i * 0.11;
        ctx.strokeStyle = colour;
        ctx.globalAlpha = Math.pow(1 - i / parts, 1.6);
        ctx.lineWidth = Math.max(1, w * (0.55 - i * 0.025));
        ctx.shadowColor = colour;
        ctx.shadowBlur = w * 1.2;
        ctx.beginPath();
        ctx.arc(cx, cy, out, a0, a1);
        ctx.stroke();
      }
      ctx.globalAlpha = 1;
      const [hx, hy] = around(cx, cy, out, head);
      glint(ctx, hx, hy, w * 0.9);
    }
    ctx.shadowBlur = 0;
    // A gauge's ticks on top
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.7)';
    ctx.lineWidth = Math.max(1, w * 0.16);
    for (let i = 0; i < 7; i++) {
      const a = -Math.PI / 2 + (i - 3) * 0.14;
      const [x0, y0] = around(cx, cy, rr - w * 0.9, a);
      const [x1, y1] = around(cx, cy, rr - w * (i % 3 === 0 ? 1.7 : 1.35), a);
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
  },
  plumes(ctx, p, cx, cy, r, rr, w, t) {
    // Feather plumes fanning out at both upper sides, sequins round the ring, confetti falling
    for (const side of [-1, 1]) {
      for (let k = 0; k < 3; k++) {
        const base = around(cx, cy, rr, -Math.PI / 2 + side * (0.95 + k * 0.22));
        const ang = -Math.PI / 2 + side * (0.75 + k * 0.42) + Math.sin(t * 1.4 + k + side) * 0.06;
        const len = w * (5.6 - k * 0.9);
        const tipx = base[0] + Math.cos(ang) * len, tipy = base[1] + Math.sin(ang) * len;
        const colour = p.accent[(k + (side > 0 ? 1 : 0)) % 3];
        // The quill and its barbs
        ctx.strokeStyle = colour;
        ctx.lineCap = 'round';
        for (let b = 1; b < 12; b++) {
          const f = b / 12;
          const x = base[0] + (tipx - base[0]) * f, y = base[1] + (tipy - base[1]) * f;
          const spread = w * 1.25 * Math.sin(f * Math.PI) * (1 - f * 0.25);
          const nx = -Math.sin(ang), ny = Math.cos(ang);
          ctx.globalAlpha = 0.85;
          ctx.lineWidth = Math.max(1, w * 0.18);
          ctx.beginPath();
          ctx.moveTo(x + nx * spread, y + ny * spread);
          ctx.quadraticCurveTo(x + Math.cos(ang) * w * 0.4, y + Math.sin(ang) * w * 0.4, x - nx * spread, y - ny * spread);
          ctx.stroke();
        }
        ctx.globalAlpha = 1;
        // The eye of a peacock feather on the longest
        if (k === 0) {
          ctx.fillStyle = p.accent[1];
          ctx.beginPath();
          ctx.arc(tipx - Math.cos(ang) * w * 0.9, tipy - Math.sin(ang) * w * 0.9, w * 0.55, 0, Math.PI * 2);
          ctx.fill();
          ctx.fillStyle = p.accent[2];
          ctx.beginPath();
          ctx.arc(tipx - Math.cos(ang) * w * 0.9, tipy - Math.sin(ang) * w * 0.9, w * 0.28, 0, Math.PI * 2);
          ctx.fill();
        }
      }
    }
    // Sequins round the lower ring, catching the light in turn
    for (let i = 0; i < 9; i++) {
      const a = Math.PI * 0.15 + i * (Math.PI * 0.7 / 8);
      const [x, y] = around(cx, cy, rr, a);
      const lit = (Math.sin(t * 3 + i * 1.3) + 1) / 2;
      ctx.fillStyle = p.accent[i % 3];
      ctx.beginPath();
      ctx.arc(x, y, w * 0.38, 0, Math.PI * 2);
      ctx.fill();
      if (lit > 0.8) glint(ctx, x, y, w * 0.9 * lit);
    }
    // Confetti drifting down past the sides
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.35 + i * 0.17) % 1;
      const x = cx + (i % 2 ? 1 : -1) * (rr + w * (1.2 + (i % 3))) + Math.sin(t * 2 + i) * w * 0.5;
      const y = cy - rr + k * rr * 2;
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(t * 3 + i);
      ctx.globalAlpha = 1 - k * 0.7;
      ctx.fillStyle = p.accent[i % 4];
      ctx.fillRect(-w * 0.35, -w * 0.18, w * 0.7, w * 0.36);
      ctx.restore();
    }
  },
  lanterns(ctx, p, cx, cy, r, rr, w, t) {
    // Two red lanterns with gold tassels hanging from the upper ring, swaying; gold sparks drifting up
    for (const [side, phase] of [[-1, 0], [1, 1.7]]) {
      const [rx, ry] = around(cx, cy, rr + w * 0.4, -Math.PI / 2 + side * 0.62);
      const ax = rx + side * w * 2.4, ay = ry - w * 0.2;
      // The cord from the ring out to where the lantern hangs
      ctx.strokeStyle = '#ffc24a';
      ctx.lineWidth = Math.max(1, w * 0.14);
      ctx.beginPath();
      ctx.moveTo(rx, ry);
      ctx.quadraticCurveTo(rx + side * w * 1.2, ry + w * 0.5, ax, ay);
      ctx.stroke();
      const sway = Math.sin(t * 1.6 + phase) * 0.22;
      ctx.save();
      ctx.translate(ax, ay);
      ctx.rotate(sway);
      const hang = w * 1.4;
      ctx.strokeStyle = '#ffc24a';
      ctx.lineWidth = Math.max(1, w * 0.14);
      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.lineTo(0, hang);
      ctx.stroke();
      // The lantern: a red body lit from inside, gold caps
      const ly = hang + w * 1.25;
      const g = ctx.createRadialGradient(0, ly, 0, 0, ly, w * 1.6);
      g.addColorStop(0, '#ffb030');
      g.addColorStop(0.45, p.accent[0]);
      g.addColorStop(1, '#7a1a10');
      ctx.fillStyle = g;
      ctx.shadowColor = 'rgba(255, 120, 40, 0.8)';
      ctx.shadowBlur = w * 1.5;
      ctx.beginPath();
      oval(ctx, 0, ly, w * 1.25, w * 1.1, 0);
      ctx.fill();
      ctx.shadowBlur = 0;
      // Ribs of the paper
      ctx.strokeStyle = 'rgba(122, 26, 16, 0.6)';
      ctx.lineWidth = Math.max(1, w * 0.1);
      for (const k of [-0.5, 0, 0.5]) {
        ctx.beginPath();
        ctx.moveTo(k * w * 1.25, ly - w * 1.0);
        ctx.quadraticCurveTo(k * w * 2.0, ly, k * w * 1.25, ly + w * 1.0);
        ctx.stroke();
      }
      ctx.fillStyle = '#ffc24a';
      ctx.fillRect(-w * 0.55, ly - w * 1.25, w * 1.1, w * 0.32);
      ctx.fillRect(-w * 0.55, ly + w * 0.95, w * 1.1, w * 0.32);
      // The tassel
      ctx.strokeStyle = '#ffc24a';
      ctx.lineWidth = Math.max(1, w * 0.12);
      for (let k = -2; k <= 2; k++) {
        ctx.beginPath();
        ctx.moveTo(0, ly + w * 1.27);
        ctx.lineTo(k * w * 0.12 + Math.sin(t * 2 + k) * w * 0.08, ly + w * 2.4);
        ctx.stroke();
      }
      ctx.restore();
    }
    for (let i = 0; i < 5; i++) {
      const k = (t * 0.4 + i * 0.21) % 1;
      const x = cx + Math.sin(i * 2.3 + t) * rr * 0.9;
      const y = cy - rr - k * w * 5;
      glint(ctx, x, y, w * 0.45 * (1 - k), 'rgba(255, 194, 74, 0.9)');
    }
  },
  corona(ctx, p, cx, cy, r, rr, w, t) {
    // A total eclipse round the picture: pearly corona streamers, pink prominences, the diamond ring
    ctx.lineCap = 'round';
    const n = 22;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2 + Math.sin(i * 7.1) * 0.08;
      const len = w * (1.6 + 1.4 * Math.abs(Math.sin(i * 2.7 + t * 0.4)));
      const [x0, y0] = around(cx, cy, rr + w * 0.4, a);
      const [x1, y1] = around(cx, cy, rr + w * 0.4 + len, a + Math.sin(t * 0.3 + i) * 0.05);
      const g = ctx.createLinearGradient(x0, y0, x1, y1);
      g.addColorStop(0, 'rgba(255, 248, 240, 0.75)');
      g.addColorStop(1, 'rgba(200, 208, 255, 0)');
      ctx.strokeStyle = g;
      ctx.lineWidth = Math.max(1, w * (0.18 + (i % 3) * 0.08));
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
    // Prominences: small pink arcs on the rim
    for (const a of [Math.PI * 0.85, Math.PI * 1.9]) {
      const [x, y] = around(cx, cy, rr + w * 0.3, a);
      ctx.strokeStyle = p.accent[1];
      ctx.shadowColor = p.accent[1];
      ctx.shadowBlur = w;
      ctx.lineWidth = Math.max(1, w * 0.3);
      ctx.beginPath();
      ctx.arc(x, y, w * 0.6, a - Math.PI * 0.9, a + Math.PI * 0.9);
      ctx.stroke();
    }
    ctx.shadowBlur = 0;
    // The diamond ring: one bright bead going round slowly, flaring now and then
    const [dx, dy] = around(cx, cy, rr, -Math.PI * 0.25 + t * 0.15);
    const flare = 0.7 + 0.5 * Math.max(0, Math.sin(t * 1.3));
    glint(ctx, dx, dy, w * 1.8 * flare);
    spikesAt(ctx, dx, dy, w * 3 * flare, 'rgba(255, 255, 255, 0.8)', Math.max(1, w * 0.12));
  },
  hazard(ctx, p, cx, cy, r, rr, w, t) {
    // Caution stripes on the lower ring, four bolts, welding sparks at one spot, a hologram scan
    const from = Math.PI * 0.1, to = Math.PI * 0.9;
    const n = 14;
    const band = rr + w * 1.15;
    ctx.lineWidth = w * 1.5;
    ctx.strokeStyle = '#1a1d24';
    ctx.beginPath();
    ctx.arc(cx, cy, band, from, to);
    ctx.stroke();
    for (let i = 0; i < n; i += 2) {
      const a0 = from + (to - from) * (i / n), a1 = from + (to - from) * ((i + 1) / n);
      // A slanted stripe: from the outer edge at a0 to the inner at a1
      const [x0, y0] = around(cx, cy, band + w * 0.75, a0);
      const [x1, y1] = around(cx, cy, band + w * 0.75, a1);
      const [x2, y2] = around(cx, cy, band - w * 0.75, a1 + 0.08);
      const [x3, y3] = around(cx, cy, band - w * 0.75, a0 + 0.08);
      ctx.fillStyle = p.accent[0];
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.lineTo(x2, y2);
      ctx.lineTo(x3, y3);
      ctx.closePath();
      ctx.fill();
    }
    for (const a of [-Math.PI * 0.25, -Math.PI * 0.75, Math.PI * 0.08, Math.PI * 0.92]) {
      const [x, y] = around(cx, cy, rr, a);
      ctx.fillStyle = '#9ab0c4';
      ctx.beginPath();
      ctx.arc(x, y, w * 0.42, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = '#3a4450';
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.moveTo(x - w * 0.25, y);
      ctx.lineTo(x + w * 0.25, y);
      ctx.stroke();
    }
    // Sparks of welding, spraying from the upper right
    const [sx, sy] = around(cx, cy, rr, -Math.PI * 0.35);
    for (let i = 0; i < 14; i++) {
      const k = (t * 1.8 + i * 0.09) % 1;
      const a = -Math.PI * 0.35 + (i - 6.5) * 0.16;
      const x = sx + Math.cos(a) * k * w * 7;
      const y = sy + Math.sin(a) * k * w * 7 + k * k * w * 4.5;
      ctx.strokeStyle = k < 0.4 ? '#ffffff' : p.accent[0];
      ctx.globalAlpha = 1 - k;
      ctx.lineWidth = Math.max(1, w * 0.24);
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.lineTo(x - Math.cos(a) * w * 0.9, y - Math.sin(a) * w * 0.9);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
    glint(ctx, sx, sy, w * 2.2, 'rgba(255, 255, 255, 0.95)');
    // The hologram's scan: a cyan arc sweeping the upper ring
    const scan = -Math.PI * 0.9 + ((t * 0.5) % 1) * Math.PI * 0.8;
    ctx.strokeStyle = p.accent[1];
    ctx.shadowColor = p.accent[1];
    ctx.shadowBlur = w * 1.2;
    ctx.lineWidth = Math.max(1, w * 0.3);
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 1.1, scan, scan + 0.35);
    ctx.stroke();
    ctx.shadowBlur = 0;
  },
  kites(ctx, p, cx, cy, r, rr, w, t) {
    // Two paper kites flying up and out on their strings, ribbon tails waving
    for (const [side, colour, tail, size, phase] of [[1, p.accent[0], p.accent[1], 1.25, 0], [-1, p.accent[2], p.accent[0], 1.0, 1.4]]) {
      const [ax, ay] = around(cx, cy, rr, -Math.PI / 2 + side * 0.45);
      const kx = ax + side * w * (3.2 + Math.sin(t * 0.9 + phase) * 0.5);
      const ky = ay - w * (4.2 + Math.cos(t * 1.1 + phase) * 0.4);
      // The string
      ctx.strokeStyle = 'rgba(255, 251, 232, 0.6)';
      ctx.lineWidth = Math.max(1, w * 0.08);
      ctx.beginPath();
      ctx.moveTo(ax, ay);
      ctx.quadraticCurveTo(ax + side * w * 0.6, ay - w * 2.5, kx, ky + w * size);
      ctx.stroke();
      // The tail: a ribbon of little bows
      for (let i = 1; i <= 4; i++) {
        const tx = kx - side * w * 0.2 * i + Math.sin(t * 3 + i + phase) * w * 0.35;
        const ty = ky + w * size + w * 0.75 * i;
        ctx.fillStyle = i % 2 ? tail : 'rgba(255, 251, 232, 0.9)';
        ctx.beginPath();
        ctx.moveTo(tx - w * 0.35, ty - w * 0.18);
        ctx.lineTo(tx + w * 0.35, ty + w * 0.18);
        ctx.lineTo(tx + w * 0.35, ty - w * 0.18);
        ctx.lineTo(tx - w * 0.35, ty + w * 0.18);
        ctx.closePath();
        ctx.fill();
      }
      // The kite: a diamond of paper on two crossed sticks
      ctx.save();
      ctx.translate(kx, ky);
      ctx.rotate(side * 0.25 + Math.sin(t * 1.3 + phase) * 0.12);
      const s = w * size;
      ctx.fillStyle = colour;
      ctx.shadowColor = 'rgba(0, 0, 0, 0.4)';
      ctx.shadowBlur = w * 0.6;
      ctx.beginPath();
      ctx.moveTo(0, -s * 1.5);
      ctx.lineTo(s * 1.05, -s * 0.2);
      ctx.lineTo(0, s * 1.2);
      ctx.lineTo(-s * 1.05, -s * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.shadowBlur = 0;
      ctx.fillStyle = 'rgba(255, 255, 255, 0.25)';
      ctx.beginPath();
      ctx.moveTo(0, -s * 1.5);
      ctx.lineTo(s * 1.05, -s * 0.2);
      ctx.lineTo(0, -s * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = 'rgba(122, 90, 8, 0.8)';
      ctx.lineWidth = Math.max(1, w * 0.1);
      ctx.beginPath();
      ctx.moveTo(0, -s * 1.5);
      ctx.lineTo(0, s * 1.2);
      ctx.moveTo(-s * 1.05, -s * 0.2);
      ctx.lineTo(s * 1.05, -s * 0.2);
      ctx.stroke();
      ctx.restore();
    }
  },
  clover(ctx, p, cx, cy, r, rr, w, t) {
    // Shamrocks on the ring, a violet clover blossom, dewdrops that catch the light in turn
    const leaf = (x, y, s, turn) => {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn);
      for (let k = 0; k < 3; k++) {
        ctx.save();
        ctx.rotate((k / 3) * Math.PI * 2);
        const g = ctx.createLinearGradient(0, 0, 0, -s * 1.1);
        g.addColorStop(0, '#1b6b45');
        g.addColorStop(1, p.accent[0]);
        ctx.fillStyle = g;
        heart(ctx, 0, -s * 0.55, s * 0.62);
        ctx.fill();
        ctx.restore();
      }
      ctx.restore();
    };
    const spots = [[Math.PI * 0.75, 1.25], [Math.PI * 0.25, 1.0], [-Math.PI * 0.62, 1.1], [Math.PI * 1.05, 0.85]];
    spots.forEach(([a, size], i) => {
      const [x, y] = around(cx, cy, rr + w * 0.25, a);
      leaf(x, y, w * size * 1.9, a + Math.sin(t * 0.9 + i) * 0.12);
    });
    // The blossom: a violet head of little petals
    const [bx, by] = around(cx, cy, rr + w * 0.1, -Math.PI * 0.2);
    for (let k = 0; k < 9; k++) {
      const a = (k / 9) * Math.PI * 2;
      ctx.fillStyle = k % 2 ? p.accent[1] : '#ecdcf8';
      ctx.beginPath();
      ctx.arc(bx + Math.cos(a) * w * 0.8, by + Math.sin(a) * w * 0.8, w * 0.5, 0, Math.PI * 2);
      ctx.fill();
    }
    // Dew on the leaves
    spots.forEach(([a], i) => {
      const [x, y] = around(cx, cy, rr + w * 0.25, a);
      const dx = x + w * 0.4, dy = y - w * 0.5;
      ctx.fillStyle = 'rgba(230, 242, 236, 0.35)';
      ctx.beginPath();
      ctx.arc(dx, dy, w * 0.32, 0, Math.PI * 2);
      ctx.fill();
      const lit = (Math.sin(t * 2.2 + i * 1.7) + 1) / 2;
      if (lit > 0.6) glint(ctx, dx - w * 0.1, dy - w * 0.1, w * 0.6 * lit);
    });
  },
  powder(ctx, p, cx, cy, r, rr, w, t) {
    // Clouds of colour powder bursting out round the ring in turn, grains drifting from them
    const colours = p.accent;
    for (let i = 0; i < 4; i++) {
      const k = (t * 0.35 + i * 0.25) % 1;
      const a = -Math.PI * 0.8 + i * (Math.PI * 0.53) + Math.sin(i * 4.1) * 0.2;
      const [x, y] = around(cx, cy, rr + w * (0.6 + k * 2.2), a);
      const size = w * (2.2 + k * 3.4);
      const c = colours[i % colours.length];
      const g = ctx.createRadialGradient(x, y, 0, x, y, size);
      g.addColorStop(0, c);
      g.addColorStop(0.55, faded(c, 0.55));
      g.addColorStop(1, faded(c, 0));
      ctx.globalAlpha = 0.95 * (1 - k * 0.7);
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, size, 0, Math.PI * 2);
      ctx.fill();
      // Grains
      ctx.fillStyle = c;
      for (let j = 0; j < 6; j++) {
        const ga = a + (j - 2.5) * 0.18;
        const [gx, gy] = around(cx, cy, rr + w * (1 + k * 3.4 + (j % 3) * 0.5), ga);
        ctx.fillRect(gx, gy, Math.max(1, w * 0.3), Math.max(1, w * 0.3));
      }
    }
    ctx.globalAlpha = 1;
  },
  eggs(ctx, p, cx, cy, r, rr, w, t) {
    // Three folk-painted eggs nestled at the foot of the ring, wobbling, a blossom sprig on top
    const egg = (x, y, s, turn, base, band, dots) => {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn);
      ctx.beginPath();
      ctx.moveTo(0, -s * 1.3);
      ctx.bezierCurveTo(s * 0.95, -s * 1.3, s * 1.05, s * 0.9, 0, s * 0.95);
      ctx.bezierCurveTo(-s * 1.05, s * 0.9, -s * 0.95, -s * 1.3, 0, -s * 1.3);
      ctx.closePath();
      ctx.save();
      ctx.clip();
      ctx.fillStyle = base;
      ctx.fillRect(-s * 1.2, -s * 1.4, s * 2.4, s * 2.5);
      // A painted band with a zigzag, and dots above and below it
      ctx.fillStyle = band;
      ctx.fillRect(-s * 1.2, -s * 0.18, s * 2.4, s * 0.42);
      ctx.strokeStyle = '#eafff6';
      ctx.lineWidth = Math.max(1, s * 0.12);
      ctx.beginPath();
      for (let k = 0; k <= 8; k++) ctx.lineTo(-s * 1.2 + k * s * 0.3, k % 2 ? -s * 0.1 : s * 0.16);
      ctx.stroke();
      ctx.fillStyle = dots;
      for (let k = -2; k <= 2; k++) {
        ctx.beginPath();
        ctx.arc(k * s * 0.4, -s * 0.62, s * 0.11, 0, Math.PI * 2);
        ctx.arc(k * s * 0.4 + s * 0.2, s * 0.55, s * 0.11, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.restore();
      // A shine
      ctx.fillStyle = 'rgba(255, 255, 255, 0.3)';
      ctx.beginPath();
      oval(ctx, -s * 0.35, -s * 0.6, s * 0.18, s * 0.38, -0.3);
      ctx.fill();
      ctx.restore();
    };
    const eggsAt = [[Math.PI * 0.68, 1.5, p.accent[0], p.accent[1], '#ffd25a'], [Math.PI * 0.5, 1.75, p.accent[1], '#ffd25a', p.accent[0]],
      [Math.PI * 0.32, 1.45, '#ffd25a', p.accent[0], p.accent[1]]];
    eggsAt.forEach(([a, size, base, band, dots], i) => {
      const [x, y] = around(cx, cy, rr + w * 0.9, a);
      egg(x, y, w * size, (a - Math.PI / 2) * 0.6 + Math.sin(t * 2.2 + i * 1.4) * 0.08, base, band, dots);
    });
    // A blossom sprig on the top of the ring: pale blossoms on a twig
    const [tx, ty] = around(cx, cy, rr + w * 0.2, -Math.PI * 0.62);
    ctx.strokeStyle = '#6a4a2a';
    ctx.lineWidth = Math.max(1, w * 0.2);
    ctx.beginPath();
    ctx.moveTo(tx, ty);
    ctx.quadraticCurveTo(tx + w * 1.5, ty - w * 1.6, tx + w * 3.4, ty - w * 1.4);
    ctx.stroke();
    for (let k = 0; k < 4; k++) {
      const bx = tx + w * (0.9 + k * 0.8), by = ty - w * (1.0 + Math.sin(k * 1.7) * 0.5);
      for (let q = 0; q < 5; q++) {
        const a = (q / 5) * Math.PI * 2 + t * 0.2;
        ctx.fillStyle = '#ffe0d8';
        ctx.beginPath();
        ctx.arc(bx + Math.cos(a) * w * 0.32, by + Math.sin(a) * w * 0.32, w * 0.24, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.fillStyle = '#ffd25a';
      ctx.beginPath();
      ctx.arc(bx, by, w * 0.15, 0, Math.PI * 2);
      ctx.fill();
    }
  },
  azulejo(ctx, p, cx, cy, r, rr, w, t) {
    // Blue-and-white tiles round the lower ring, an orange with leaves on top, white blossoms falling
    const n = 9;
    for (let i = 0; i < n; i++) {
      const a = Math.PI * 0.12 + i * (Math.PI * 0.76 / (n - 1));
      const [x, y] = around(cx, cy, rr + w * 0.95, a);
      const s = w * 0.85;
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.PI / 4);
      ctx.fillStyle = '#f2efe4';
      ctx.fillRect(-s, -s, s * 2, s * 2);
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      for (let q = 0; q < 4; q++) {
        ctx.save();
        ctx.rotate((q * Math.PI) / 2);
        ctx.moveTo(0, 0);
        ctx.quadraticCurveTo(s * 0.7, -s * 0.15, 0, -s * 0.85);
        ctx.quadraticCurveTo(-s * 0.7, -s * 0.15, 0, 0);
        ctx.restore();
      }
      ctx.fill();
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, s * 0.12);
      ctx.strokeRect(-s * 0.92, -s * 0.92, s * 1.84, s * 1.84);
      ctx.restore();
    }
    // The orange on the upper right, two leaves
    const [ox, oy] = around(cx, cy, rr + w * 0.8, -Math.PI * 0.3);
    const sway = Math.sin(t * 1.2) * 0.1;
    for (const side of [-1, 1]) {
      ctx.save();
      ctx.translate(ox, oy - w * 1.1);
      ctx.rotate(side * 0.7 + sway);
      ctx.fillStyle = '#2f7a3a';
      ctx.beginPath();
      oval(ctx, 0, -w * 0.9, w * 0.45, w * 1.0, 0);
      ctx.fill();
      ctx.restore();
    }
    const og = ctx.createRadialGradient(ox - w * 0.5, oy - w * 0.5, 0, ox, oy, w * 1.5);
    og.addColorStop(0, '#ffd2a0');
    og.addColorStop(0.5, p.accent[0]);
    og.addColorStop(1, '#b25418');
    ctx.fillStyle = og;
    ctx.beginPath();
    ctx.arc(ox, oy, w * 1.4, 0, Math.PI * 2);
    ctx.fill();
    // Blossoms falling past the left side
    for (let i = 0; i < 4; i++) {
      const k = (t * 0.25 + i * 0.27) % 1;
      const x = cx - rr - w * (1 + (i % 2) * 1.5) + Math.sin(t * 1.5 + i) * w * 0.6;
      const y = cy - rr * 0.8 + k * rr * 1.8;
      ctx.globalAlpha = 1 - k;
      for (let q = 0; q < 5; q++) {
        const a = (q / 5) * Math.PI * 2 + t + i;
        ctx.fillStyle = '#f2efe4';
        ctx.beginPath();
        ctx.arc(x + Math.cos(a) * w * 0.25, y + Math.sin(a) * w * 0.25, w * 0.2, 0, Math.PI * 2);
        ctx.fill();
      }
    }
    ctx.globalAlpha = 1;
  },
  honeycomb(ctx, p, cx, cy, r, rr, w, t) {
    // Wax cells on the lower right of the ring, honey dripping, a bee flying a figure of eight
    const hex = (x, y, s, fill) => {
      ctx.beginPath();
      for (let k = 0; k < 6; k++) {
        const a = (k / 6) * Math.PI * 2 + Math.PI / 6;
        ctx.lineTo(x + Math.cos(a) * s, y + Math.sin(a) * s);
      }
      ctx.closePath();
      ctx.fillStyle = fill;
      ctx.fill();
      ctx.strokeStyle = '#7a4a04';
      ctx.lineWidth = Math.max(1, s * 0.16);
      ctx.stroke();
    };
    const s = w * 0.95;
    const [hx, hy] = around(cx, cy, rr + w * 0.6, Math.PI * 0.18);
    const cells = [[0, 0], [1, 0], [0.5, 1], [-0.5, 1], [1.5, 1], [0, 2], [1, 2]];
    cells.forEach(([q, r2], i) => {
      const x = hx + (q - 0.5) * s * 1.73, y = hy + (r2 - 1) * s * 1.5;
      const full = (i + Math.floor(t * 0.7)) % 3 !== 0;
      const g = ctx.createRadialGradient(x - s * 0.3, y - s * 0.3, 0, x, y, s);
      g.addColorStop(0, full ? '#fff0c0' : '#e8b860');
      g.addColorStop(1, full ? p.accent[0] : '#b07818');
      hex(x, y, s, g);
    });
    // A drop of honey running down and falling
    const k = (t * 0.4) % 1;
    const [dx, dy] = around(cx, cy, rr + w * 0.2, Math.PI * 0.55);
    const len = k < 0.6 ? k / 0.6 * w * 2.2 : w * 2.2;
    const fall = k < 0.6 ? 0 : (k - 0.6) / 0.4 * w * 5;
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.moveTo(dx - w * 0.3, dy);
    ctx.quadraticCurveTo(dx, dy + len, dx + w * 0.3, dy);
    ctx.fill();
    ctx.globalAlpha = k < 0.6 ? 1 : 1 - (k - 0.6) / 0.4;
    ctx.beginPath();
    ctx.arc(dx, dy + len + fall, w * 0.38, 0, Math.PI * 2);
    ctx.fill();
    ctx.globalAlpha = 1;
    // The bee
    const u = t * 1.1;
    const bx = cx + Math.sin(u) * (rr + w * 2.2);
    const by = cy - rr * 0.55 + Math.sin(u * 2) * w * 1.6;
    ctx.save();
    ctx.translate(bx, by);
    ctx.rotate(Math.cos(u) * 0.4);
    ctx.fillStyle = 'rgba(255, 255, 255, 0.7)';
    const flap = Math.sin(t * 40) * 0.3;
    ctx.beginPath();
    oval(ctx, -w * 0.25, -w * 0.55, w * 0.35, w * 0.55, -0.5 + flap);
    oval(ctx, w * 0.25, -w * 0.55, w * 0.35, w * 0.55, 0.5 - flap);
    ctx.fill();
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    oval(ctx, 0, 0, w * 0.75, w * 0.5, 0);
    ctx.fill();
    ctx.fillStyle = '#2a1a04';
    ctx.fillRect(-w * 0.2, -w * 0.48, w * 0.18, w * 0.96);
    ctx.fillRect(w * 0.18, -w * 0.45, w * 0.16, w * 0.9);
    ctx.restore();
  },
  tulips(ctx, p, cx, cy, r, rr, w, t) {
    // A row of tulips growing up from the foot of the ring, swaying; a windmill turning on the right
    // Two little beds of them beside the foot of the ring, outside it
    const blooms = [[-1, 0, p.accent[0], 1.15], [-1, 1, '#ff9ab8', 0.95], [-1, 2, '#ffd25a', 0.8],
      [1, 0, '#ff9ab8', 1.1], [1, 1, p.accent[0], 1.25], [1, 2, '#ffd25a', 0.85]];
    blooms.forEach(([side, k, colour, size], i) => {
      const [ex, ey] = around(cx, cy, rr + w * 0.5, Math.PI / 2 - side * 0.62);
      const bx = ex + side * w * (0.6 + k * 1.25);
      const by = ey + w * (0.6 - k * 0.55);
      const sway = Math.sin(t * 1.3 + i * 0.9) * 0.12;
      const top = by + w * (0.2 - 2.4 * size);
      const tx = bx + Math.sin(sway) * w * 2.4 * size;
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, w * 0.22);
      ctx.beginPath();
      ctx.moveTo(bx, by + w * 0.8);
      ctx.quadraticCurveTo(bx, by - w, tx, top);
      ctx.stroke();
      // A leaf
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      oval(ctx, bx + w * 0.4, by, w * 0.3, w * 0.9, 0.5);
      ctx.fill();
      // The cup of the bloom
      const s = w * 0.75 * size;
      ctx.save();
      ctx.translate(tx, top);
      ctx.rotate(sway);
      ctx.fillStyle = colour;
      ctx.beginPath();
      ctx.moveTo(-s, -s * 0.4);
      ctx.quadraticCurveTo(-s, s * 1.1, 0, s * 1.1);
      ctx.quadraticCurveTo(s, s * 1.1, s, -s * 0.4);
      ctx.lineTo(s * 0.5, 0);
      ctx.lineTo(0, -s * 0.6);
      ctx.lineTo(-s * 0.5, 0);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = 'rgba(255, 255, 255, 0.25)';
      ctx.beginPath();
      oval(ctx, -s * 0.35, s * 0.3, s * 0.18, s * 0.45, 0.2);
      ctx.fill();
      ctx.restore();
    });
    // The windmill: a tower and four sails turning
    const [mx, my] = around(cx, cy, rr + w * 2.4, -Math.PI * 0.28);
    ctx.fillStyle = '#8a7aa8';
    ctx.beginPath();
    ctx.moveTo(mx - w * 0.6, my + w * 2.2);
    ctx.lineTo(mx - w * 0.35, my);
    ctx.lineTo(mx + w * 0.35, my);
    ctx.lineTo(mx + w * 0.6, my + w * 2.2);
    ctx.closePath();
    ctx.fill();
    ctx.strokeStyle = '#fff4f6';
    ctx.lineWidth = Math.max(1, w * 0.18);
    for (let k = 0; k < 4; k++) {
      const a = t * 0.9 + (k * Math.PI) / 2;
      ctx.beginPath();
      ctx.moveTo(mx, my);
      ctx.lineTo(mx + Math.cos(a) * w * 2, my + Math.sin(a) * w * 2);
      ctx.stroke();
      ctx.fillStyle = 'rgba(255, 244, 246, 0.35)';
      ctx.beginPath();
      ctx.moveTo(mx + Math.cos(a) * w * 0.6, my + Math.sin(a) * w * 0.6);
      ctx.lineTo(mx + Math.cos(a) * w * 2, my + Math.sin(a) * w * 2);
      ctx.lineTo(mx + Math.cos(a + 0.28) * w * 1.9, my + Math.sin(a + 0.28) * w * 1.9);
      ctx.closePath();
      ctx.fill();
    }
  },
  bluebells(ctx, p, cx, cy, r, rr, w, t) {
    // Bluebell stems arching over both sides with hanging bells, sunbeams through, pollen drifting
    for (const side of [-1, 1]) {
      // From the lower ring, arching out and up on the outside, the bells hanging away from the picture
      const [bx, by] = around(cx, cy, rr + w * 0.3, Math.PI / 2 - side * 0.75);
      const tipx = bx + side * w * 4.4, tipy = by - w * 6.2;
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, w * 0.28);
      ctx.beginPath();
      ctx.moveTo(bx, by);
      ctx.quadraticCurveTo(bx + side * w * 5, by - w * 1.6, tipx, tipy);
      ctx.stroke();
      for (let k = 0; k < 5; k++) {
        const f = 0.35 + k * 0.15;
        // Along the arch, a little more down each one
        // On the quadratic arch (control point as drawn), outside the ring
        const ctlx = bx + side * w * 5, ctly = by - w * 1.6;
        const x = (1 - f) * (1 - f) * bx + 2 * (1 - f) * f * ctlx + f * f * tipx;
        const y = (1 - f) * (1 - f) * by + 2 * (1 - f) * f * ctly + f * f * tipy;
        const swing = Math.sin(t * 1.6 + k + side) * 0.18;
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(side * 0.3 + swing);
        ctx.strokeStyle = p.accent[1];
        ctx.lineWidth = Math.max(1, w * 0.1);
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.lineTo(0, w * 0.5);
        ctx.stroke();
        const s = w * (0.85 - k * 0.06);
        ctx.fillStyle = p.accent[0];
        ctx.beginPath();
        ctx.moveTo(-s * 0.6, w * 0.5);
        ctx.quadraticCurveTo(-s * 0.7, w * 0.5 + s * 1.4, -s * 1.0, w * 0.5 + s * 1.6);
        ctx.lineTo(s * 1.0, w * 0.5 + s * 1.6);
        ctx.quadraticCurveTo(s * 0.7, w * 0.5 + s * 1.4, s * 0.6, w * 0.5);
        ctx.closePath();
        ctx.fill();
        ctx.restore();
      }
    }
    // Sunbeams slanting down on the ring from the upper left, ending on it, never over the face
    ctx.save();
    ctx.globalAlpha = 0.22 + 0.08 * Math.sin(t * 0.7);
    ctx.fillStyle = '#ffe9a8';
    for (let k = 0; k < 3; k++) {
      const a = -Math.PI * 0.82 + k * 0.16;
      const [x0, y0] = around(cx, cy, rr + w * 5, a - 0.25);
      const [x1, y1] = around(cx, cy, rr + w * 0.4, a);
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x0 + w * 0.9, y0 - w * 0.3);
      ctx.lineTo(x1 + w * 0.5, y1 - w * 0.2);
      ctx.lineTo(x1, y1);
      ctx.closePath();
      ctx.fill();
    }
    ctx.restore();
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.12 + i * 0.17) % 1;
      const x = cx - rr * 0.9 + k * rr * 1.2 + Math.sin(t + i) * w * 0.4;
      const y = cy - rr - w * 2 + k * rr * 0.6;
      glint(ctx, x, y, w * 0.35, 'rgba(255, 233, 168, 0.9)');
    }
  },
  balloons(ctx, p, cx, cy, r, rr, w, t) {
    // Two hot-air balloons rising beside the ring, bobbing, their striped envelopes over little baskets
    const balloon = (x, y, s, colours) => {
      ctx.save();
      ctx.translate(x, y);
      // Ropes to the basket
      ctx.strokeStyle = 'rgba(255, 242, 228, 0.7)';
      ctx.lineWidth = Math.max(1, s * 0.08);
      ctx.beginPath();
      ctx.moveTo(-s * 0.55, s * 0.9);
      ctx.lineTo(-s * 0.25, s * 1.55);
      ctx.moveTo(s * 0.55, s * 0.9);
      ctx.lineTo(s * 0.25, s * 1.55);
      ctx.stroke();
      ctx.fillStyle = '#7a3a14';
      ctx.fillRect(-s * 0.3, s * 1.5, s * 0.6, s * 0.45);
      // The envelope, in stripes
      ctx.save();
      ctx.beginPath();
      ctx.moveTo(0, -s * 1.35);
      ctx.bezierCurveTo(s * 1.4, -s * 1.3, s * 1.2, s * 0.4, s * 0.45, s * 0.95);
      ctx.lineTo(-s * 0.45, s * 0.95);
      ctx.bezierCurveTo(-s * 1.2, s * 0.4, -s * 1.4, -s * 1.3, 0, -s * 1.35);
      ctx.closePath();
      ctx.clip();
      for (let k = -3; k <= 3; k++) {
        ctx.fillStyle = colours[(k + 3) % colours.length];
        ctx.fillRect(k * s * 0.38 - s * 0.19, -s * 1.5, s * 0.38, s * 2.6);
      }
      // Its roundness
      const g = ctx.createRadialGradient(-s * 0.4, -s * 0.6, 0, 0, -s * 0.2, s * 1.6);
      g.addColorStop(0, 'rgba(255, 255, 255, 0.35)');
      g.addColorStop(1, 'rgba(10, 14, 32, 0.35)');
      ctx.fillStyle = g;
      ctx.fillRect(-s * 1.5, -s * 1.5, s * 3, s * 2.6);
      ctx.restore();
      ctx.restore();
    };
    const [lx, ly] = around(cx, cy, rr + w * 2.6, -Math.PI * 0.82);
    const [rx, ry] = around(cx, cy, rr + w * 3.0, -Math.PI * 0.2);
    balloon(lx, ly + Math.sin(t * 0.9) * w * 0.6, w * 1.85, [p.accent[0], '#fff2e4', p.accent[1]]);
    balloon(rx, ry + Math.sin(t * 0.9 + 1.8) * w * 0.6, w * 1.4, [p.accent[1], '#ffd86a', p.accent[2]]);
    // A soft dawn mist along the foot of the ring
    for (let k = 0; k < 3; k++) {
      const [mx, my] = around(cx, cy, rr + w * 0.8, Math.PI * (0.32 + k * 0.18));
      const g = ctx.createRadialGradient(mx + Math.sin(t * 0.4 + k) * w, my, 0, mx, my, w * 2.6);
      g.addColorStop(0, 'rgba(255, 242, 228, 0.35)');
      g.addColorStop(1, 'rgba(255, 242, 228, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(mx, my, w * 2.6, 0, Math.PI * 2);
      ctx.fill();
    }
  },
  lotus(ctx, p, cx, cy, r, rr, w, t) {
    // Lotus pads and a blooming lotus at the foot of the ring, koi gliding round it, ripples spreading
    for (const [a, size] of [[Math.PI * 0.68, 1.6], [Math.PI * 0.3, 1.3]]) {
      const [x, y] = around(cx, cy, rr + w * 1.1, a);
      ctx.fillStyle = '#1f7a5a';
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.arc(x, y, w * size, a + 0.3, a + Math.PI * 2 - 0.3);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = 'rgba(232, 255, 244, 0.3)';
      ctx.lineWidth = Math.max(1, w * 0.08);
      for (let k = 0; k < 5; k++) {
        const v = a + 0.6 + k * 1.1;
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x + Math.cos(v) * w * size * 0.9, y + Math.sin(v) * w * size * 0.9);
        ctx.stroke();
      }
    }
    // The flower: pointed petals in layers, opening and closing a little
    const [fx, fy] = around(cx, cy, rr + w * 0.7, Math.PI * 0.5);
    const open = 0.85 + 0.1 * Math.sin(t * 0.8);
    for (const [n, len, colour] of [[7, 2.7, p.accent[0]], [5, 2.0, '#ffd8e8']]) {
      for (let k = 0; k < n; k++) {
        const a = -Math.PI / 2 + (k - (n - 1) / 2) * (0.42 * open);
        ctx.save();
        ctx.translate(fx, fy);
        ctx.rotate(a + Math.PI / 2);
        ctx.fillStyle = colour;
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.quadraticCurveTo(w * 0.7, -w * len * 0.6, 0, -w * len);
        ctx.quadraticCurveTo(-w * 0.7, -w * len * 0.6, 0, 0);
        ctx.fill();
        ctx.restore();
      }
    }
    glint(ctx, fx, fy - w * 0.3, w * 0.5, 'rgba(255, 220, 120, 0.9)');
    // Two koi going round, under and over the ring
    for (const [speed, phase, colour] of [[0.5, 0, p.accent[2]], [0.5, Math.PI, '#ffffff']]) {
      const a = phase + t * speed;
      const [kx, ky] = around(cx, cy, rr + w * 2.7, a);
      ctx.save();
      ctx.translate(kx, ky);
      ctx.rotate(a + Math.PI);
      const wag = Math.sin(t * 6 + phase) * 0.35;
      ctx.fillStyle = colour;
      ctx.beginPath();
      oval(ctx, 0, 0, w * 0.68, w * 1.4, 0);
      ctx.fill();
      ctx.save();
      ctx.translate(0, -w * 1.3);
      ctx.rotate(wag);
      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.lineTo(w * 0.7, -w * 1.0);
      ctx.lineTo(-w * 0.7, -w * 1.0);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
      if (colour === '#ffffff') {
        ctx.fillStyle = p.accent[2];
        ctx.beginPath();
        ctx.arc(0, w * 0.3, w * 0.34, 0, Math.PI * 2);
        ctx.arc(w * 0.15, -w * 0.5, w * 0.22, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.restore();
    }
    // A ripple spreading from where a koi rose
    const k = (t * 0.4) % 1;
    const [rx, ry] = around(cx, cy, rr + w * 2.7, -Math.PI * 0.25);
    ctx.strokeStyle = `rgba(232, 255, 244, ${(0.5 * (1 - k)).toFixed(3)})`;
    ctx.lineWidth = Math.max(1, w * 0.12);
    ctx.beginPath();
    oval(ctx, rx, ry, w * (0.5 + k * 2.6), w * (0.25 + k * 1.3), 0);
    ctx.stroke();
  },
  citrus(ctx, p, cx, cy, r, rr, w, t) {
    // Citrus wheels tumbling round the ring, an ice cube, bubbles fizzing up
    const wheel = (x, y, s, rind, flesh, turn) => {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn);
      ctx.fillStyle = rind;
      ctx.beginPath();
      ctx.arc(0, 0, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#fffbe0';
      ctx.beginPath();
      ctx.arc(0, 0, s * 0.86, 0, Math.PI * 2);
      ctx.fill();
      for (let k = 0; k < 8; k++) {
        const a0 = (k / 8) * Math.PI * 2 + 0.06, a1 = ((k + 1) / 8) * Math.PI * 2 - 0.06;
        ctx.fillStyle = flesh;
        ctx.beginPath();
        ctx.moveTo(Math.cos((a0 + a1) / 2) * s * 0.12, Math.sin((a0 + a1) / 2) * s * 0.12);
        ctx.arc(0, 0, s * 0.76, a0, a1);
        ctx.closePath();
        ctx.fill();
      }
      ctx.restore();
    };
    const slices = [[-Math.PI * 0.78, 1.5, '#4f7f18', p.accent[0]], [-Math.PI * 0.2, 1.3, '#e0700a', p.accent[1]], [Math.PI * 0.75, 1.2, '#e0b800', '#ffe14d']];
    slices.forEach(([a, size, rind, flesh], i) => {
      const [x, y] = around(cx, cy, rr + w * 1.3, a + Math.sin(t * 0.6 + i) * 0.06);
      wheel(x, y, w * size, rind, flesh, t * (0.5 + i * 0.2) + i);
    });
    // An ice cube on the lower right, catching light
    const [ix, iy] = around(cx, cy, rr + w * 1.2, Math.PI * 0.3);
    ctx.save();
    ctx.translate(ix, iy);
    ctx.rotate(0.35 + Math.sin(t * 0.7) * 0.08);
    ctx.fillStyle = 'rgba(220, 245, 255, 0.35)';
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.8)';
    ctx.lineWidth = Math.max(1, w * 0.12);
    ctx.beginPath();
    ctx.moveTo(-w * 0.9, -w * 0.9);
    ctx.lineTo(w * 0.9, -w * 0.9);
    ctx.lineTo(w * 0.9, w * 0.9);
    ctx.lineTo(-w * 0.9, w * 0.9);
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
    ctx.restore();
    glint(ctx, ix - w * 0.4, iy - w * 0.4, w * 0.7);
    // Fizz
    for (let i = 0; i < 8; i++) {
      const k = (t * 0.5 + i * 0.13) % 1;
      const x = cx + (i % 2 ? 1 : -1) * (rr + w * (0.8 + (i % 3) * 0.7)) + Math.sin(t * 3 + i) * w * 0.3;
      const y = cy + rr * 0.6 - k * rr * 1.8;
      ctx.strokeStyle = `rgba(240, 255, 200, ${(0.8 * (1 - k)).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * 0.1);
      ctx.beginPath();
      ctx.arc(x, y, w * (0.2 + (i % 3) * 0.1), 0, Math.PI * 2);
      ctx.stroke();
    }
  },
  ferns(ctx, p, cx, cy, r, rr, w, t) {
    // Hoarfrost on the ring: a coat of fine ice needles grown out from its edge, some forked, lit rose by the dawn on
    // one side, a soft frost bloom behind them and crystals glittering in turn
    const rnd = (i) => {
      const v = Math.sin(i * 12.9898 + 78.233) * 43758.5453;
      return v - Math.floor(v);
    };
    const edge = rr + w * 0.42;
    const bloom = ctx.createRadialGradient(cx, cy, edge, cx, cy, edge + w * 1.6);
    bloom.addColorStop(0, 'rgba(220, 238, 255, 0.28)');
    bloom.addColorStop(1, 'rgba(220, 238, 255, 0)');
    ctx.fillStyle = bloom;
    ctx.beginPath();
    ctx.arc(cx, cy, edge + w * 1.6, 0, Math.PI * 2);
    ctx.arc(cx, cy, edge, 0, Math.PI * 2, true);
    ctx.fill();
    // Three passes by colour: ice white, glacier blue, dawn rose (the needles facing the light on the right)
    const n = 200;
    const groups = [['rgba(240, 248, 255, 0.85)', 0], ['rgba(159, 208, 245, 0.8)', 1], ['rgba(246, 168, 189, 0.85)', 2]];
    ctx.lineCap = 'round';
    ctx.shadowColor = 'rgba(159, 208, 245, 0.7)';
    ctx.shadowBlur = w * 0.3;
    for (const [colour, group] of groups) {
      ctx.strokeStyle = colour;
      ctx.lineWidth = Math.max(0.75, w * 0.075);
      ctx.beginPath();
      for (let i = 0; i < n; i++) {
        const a = (i / n) * Math.PI * 2 + (rnd(i) - 0.5) * 0.05;
        const lit = Math.cos(a + 0.35) > 0.55 && rnd(i + 500) > 0.35;
        const mine = lit ? 2 : (rnd(i + 900) > 0.6 ? 1 : 0);
        if (mine !== group) continue;
        // Longer on the top and the dawn side, short and fine below
        const len = w * (0.25 + 1.6 * rnd(i + 100) * rnd(i + 100)) * (0.65 + 0.35 * (1 - Math.sin(a)) / 2 + 0.2 * Math.max(0, Math.cos(a)));
        const d = a + (rnd(i + 200) - 0.5) * 0.55;
        const [x0, y0] = around(cx, cy, edge, a);
        const x1 = x0 + Math.cos(d) * len, y1 = y0 + Math.sin(d) * len;
        ctx.moveTo(x0, y0);
        ctx.lineTo(x1, y1);
        if (len > w * 0.7) {
          // A fork two thirds out, as needle frost grows
          const fx = x0 + (x1 - x0) * 0.62, fy = y0 + (y1 - y0) * 0.62;
          const side = rnd(i + 300) > 0.5 ? 1 : -1;
          ctx.moveTo(fx, fy);
          ctx.lineTo(fx + Math.cos(d + side * 0.55) * len * 0.38, fy + Math.sin(d + side * 0.55) * len * 0.38);
        }
      }
      ctx.stroke();
    }
    ctx.shadowBlur = 0;
    // The ring itself iced over: a crust of fine frost grains on it
    for (let i = 0; i < 150; i++) {
      const a = rnd(i + 1100) * Math.PI * 2;
      const [x, y] = around(cx, cy, rr + w * (rnd(i + 1200) - 0.5) * 0.85, a);
      ctx.fillStyle = `rgba(245, 250, 255, ${(0.25 + 0.45 * rnd(i + 1300)).toFixed(3)})`;
      ctx.beginPath();
      ctx.arc(x, y, w * (0.04 + 0.07 * rnd(i + 1400)), 0, Math.PI * 2);
      ctx.fill();
    }
    // Crystals glittering among the needles, a few at a time
    for (let i = 0; i < 14; i++) {
      const tw = Math.max(0, Math.sin(t * 1.6 + i * 2.39));
      if (tw < 0.25) continue;
      const a = rnd(i + 700) * Math.PI * 2;
      const [x, y] = around(cx, cy, edge + w * (0.3 + 0.8 * rnd(i + 800)), a);
      const s = w * (0.25 + 0.35 * tw);
      glint(ctx, x, y, s * 1.6, Math.cos(a + 0.35) > 0.55 ? 'rgba(246, 183, 160, 0.7)' : 'rgba(220, 238, 255, 0.7)');
      ctx.strokeStyle = `rgba(255, 255, 255, ${(0.4 + 0.6 * tw).toFixed(3)})`;
      ctx.lineWidth = Math.max(0.75, w * 0.07);
      ctx.beginPath();
      for (let k = 0; k < 3; k++) {
        const q = (k * Math.PI) / 3 + i;
        ctx.moveTo(x - Math.cos(q) * s, y - Math.sin(q) * s);
        ctx.lineTo(x + Math.cos(q) * s, y + Math.sin(q) * s);
      }
      ctx.stroke();
    }
  },
  icing(ctx, p, cx, cy, r, rr, w, t) {
    // The whole frame one iced gingerbread biscuit with a window: baked biscuit round the ring out to its scalloped
    // edge, spice flecks, royal icing piped along the edge with sugar pearls, a dotted icing line round the window;
    // a gingerbread figure waving, an iced star, a star anise and a turning peppermint beside it
    const n = 18;
    const R = rr + w * 1.25;
    const scallops = (dy, from) => {
      for (let i = 0; i < n; i++) {
        const a0 = (i / n) * Math.PI * 2, a1 = ((i + 1) / n) * Math.PI * 2;
        const [x0, y0] = around(cx, cy + dy, R, a0);
        const [x1, y1] = around(cx, cy + dy, R, a1);
        const [mx, my] = around(cx, cy + dy, R + w * 1.0, (a0 + a1) / 2);
        if (from || i) ctx.lineTo(x0, y0);
        else ctx.moveTo(x0, y0);
        ctx.quadraticCurveTo(mx, my, x1, y1);
      }
    };
    // The biscuit: the scalloped shape with the window cut out (wound the other way)
    const dough = ctx.createRadialGradient(cx, cy, rr, cx, cy, R + w * 0.6);
    dough.addColorStop(0, '#9a5424');
    dough.addColorStop(0.45, '#b8743a');
    dough.addColorStop(1, '#8a4a1e');
    ctx.fillStyle = dough;
    ctx.shadowColor = 'rgba(40, 14, 4, 0.6)';
    ctx.shadowBlur = w * 0.6;
    ctx.shadowOffsetY = w * 0.15;
    ctx.beginPath();
    scallops(0, false);
    ctx.closePath();
    ctx.moveTo(cx + rr, cy);
    ctx.arc(cx, cy, rr, 0, -Math.PI * 2, true);
    ctx.closePath();
    ctx.fill();
    ctx.shadowBlur = 0;
    ctx.shadowOffsetY = 0;
    // The ring again on top, as the biscuit's baked rim round the window
    const rim = roundGradient(ctx, -Math.PI / 2 + t * 0.6, cx, cy, rr);
    p.ring.forEach((c, i) => rim.addColorStop(i / (p.ring.length - 1), c));
    ctx.strokeStyle = rim;
    ctx.lineWidth = w;
    ctx.beginPath();
    ctx.arc(cx, cy, rr, 0, Math.PI * 2);
    ctx.stroke();
    for (let i = 0; i < 40; i++) {
      const [x, y] = around(cx, cy, rr + w * (0.75 + 0.9 * Math.abs(Math.sin(i * 2.7))), i * 0.157 + Math.sin(i) * 0.06);
      ctx.fillStyle = 'rgba(70, 30, 10, 0.5)';
      ctx.beginPath();
      ctx.arc(x, y, w * (0.05 + 0.05 * Math.abs(Math.sin(i * 1.3))), 0, Math.PI * 2);
      ctx.fill();
    }
    // Dotted icing round the window
    ctx.fillStyle = '#ffffff';
    for (let i = 0; i < 36; i++) {
      const [x, y] = around(cx, cy, rr + w * 0.78, (i / 36) * Math.PI * 2);
      ctx.beginPath();
      ctx.arc(x, y, w * 0.11, 0, Math.PI * 2);
      ctx.fill();
    }
    const piping = (dy, colour, width) => {
      ctx.strokeStyle = colour;
      ctx.lineWidth = width;
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      ctx.beginPath();
      scallops(dy, false);
      ctx.closePath();
      ctx.stroke();
    };
    piping(w * 0.16, 'rgba(50, 20, 6, 0.6)', Math.max(1, w * 0.36));
    piping(0, '#ffffff', Math.max(1, w * 0.3));
    for (let i = 0; i < n; i++) {
      const [x, y] = around(cx, cy, R, (i / n) * Math.PI * 2);
      ctx.fillStyle = i % 2 ? p.accent[0] : '#ffffff';
      ctx.beginPath();
      ctx.arc(x, y, w * 0.3, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = 'rgba(255, 255, 255, 0.7)';
      ctx.beginPath();
      ctx.arc(x - w * 0.09, y - w * 0.09, w * 0.09, 0, Math.PI * 2);
      ctx.fill();
    }
    // The iced star, upper left
    const [sx, sy] = around(cx, cy, rr + w * 3.2, -Math.PI * 0.76);
    ctx.save();
    ctx.translate(sx, sy);
    ctx.rotate(Math.sin(t * 0.9) * 0.12);
    star(ctx, 0, 0, w * 1.9, w * 0.85);
    ctx.fillStyle = '#b8743a';
    ctx.fill();
    ctx.strokeStyle = 'rgba(80, 36, 12, 0.6)';
    ctx.lineWidth = Math.max(1, w * 0.12);
    ctx.stroke();
    star(ctx, 0, 0, w * 1.45, w * 0.62);
    ctx.strokeStyle = '#ffffff';
    ctx.lineWidth = Math.max(1, w * 0.16);
    ctx.stroke();
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.arc(0, 0, w * 0.32, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
    // A star anise, upper right
    const [ax, ay] = around(cx, cy, rr + w * 2.9, -Math.PI * 0.28);
    ctx.save();
    ctx.translate(ax, ay);
    ctx.rotate(0.3 + t * 0.15);
    for (let k = 0; k < 8; k++) {
      ctx.save();
      ctx.rotate((k * Math.PI) / 4);
      ctx.fillStyle = '#6a3418';
      ctx.beginPath();
      oval(ctx, w * 0.8, 0, w * 0.78, w * 0.4, 0);
      ctx.fill();
      ctx.fillStyle = '#d39a5a';
      ctx.beginPath();
      oval(ctx, w * 0.9, 0, w * 0.28, w * 0.16, 0);
      ctx.fill();
      ctx.restore();
    }
    ctx.restore();
    // A peppermint, lower left, turning
    const [mx, my] = around(cx, cy, rr + w * 2.6, Math.PI * 0.8);
    ctx.save();
    ctx.translate(mx, my);
    ctx.rotate(t * 0.8);
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(0, 0, w * 1.25, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = p.accent[0];
    for (let k = 0; k < 6; k++) {
      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.arc(0, 0, w * 1.25, (k / 6) * Math.PI * 2, (k / 6) * Math.PI * 2 + 0.5);
      ctx.closePath();
      ctx.fill();
    }
    ctx.restore();
    glint(ctx, mx - w * 0.45, my - w * 0.45, w * 0.6, 'rgba(255, 255, 255, 0.8)');
    // The gingerbread figure, lower right, waving
    const s = w * 2.0;
    const [gx, gy] = around(cx, cy, rr + w * 3.4, Math.PI * 0.2);
    const wave = Math.sin(t * 3) * 0.35;
    ctx.save();
    ctx.translate(gx, gy);
    ctx.rotate(-0.12);
    ctx.strokeStyle = '#b8743a';
    ctx.fillStyle = '#b8743a';
    ctx.lineCap = 'round';
    ctx.lineWidth = s * 0.48;
    ctx.beginPath();
    ctx.moveTo(0, s * 0.15);
    ctx.lineTo(-s * 0.42, s * 0.95);
    ctx.moveTo(0, s * 0.15);
    ctx.lineTo(s * 0.42, s * 0.95);
    ctx.moveTo(0, -s * 0.38);
    ctx.lineTo(-s * 0.78, -s * 0.08);
    ctx.moveTo(0, -s * 0.38);
    ctx.lineTo(Math.cos(-0.9 + wave) * s * 0.8, -s * 0.38 + Math.sin(-0.9 + wave) * s * 0.8);
    ctx.stroke();
    ctx.beginPath();
    oval(ctx, 0, -s * 0.12, s * 0.42, s * 0.52, 0);
    ctx.fill();
    ctx.beginPath();
    ctx.arc(0, -s * 0.98, s * 0.46, 0, Math.PI * 2);
    ctx.fill();
    // Icing: squiggles at the hands and feet, eyes, a smile, red buttons
    ctx.strokeStyle = '#ffffff';
    ctx.lineWidth = Math.max(1, s * 0.07);
    const squiggle = (x, y, a) => {
      ctx.beginPath();
      for (let k = -2; k <= 2; k++) {
        const px = x + Math.cos(a + Math.PI / 2) * k * s * 0.07 + Math.cos(a) * (k % 2 ? s * 0.06 : -s * 0.06);
        const py = y + Math.sin(a + Math.PI / 2) * k * s * 0.07 + Math.sin(a) * (k % 2 ? s * 0.06 : -s * 0.06);
        if (k === -2) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      }
      ctx.stroke();
    };
    squiggle(-s * 0.36, s * 0.83, Math.atan2(0.8, -0.42));
    squiggle(s * 0.36, s * 0.83, Math.atan2(0.8, 0.42));
    squiggle(-s * 0.66, -s * 0.12, Math.atan2(0.3, -0.78));
    squiggle(Math.cos(-0.9 + wave) * s * 0.68, -s * 0.38 + Math.sin(-0.9 + wave) * s * 0.68, -0.9 + wave);
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(-s * 0.16, -s * 1.05, s * 0.07, 0, Math.PI * 2);
    ctx.arc(s * 0.16, -s * 1.05, s * 0.07, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.arc(0, -s * 0.92, s * 0.2, 0.25, Math.PI - 0.25);
    ctx.stroke();
    ctx.fillStyle = p.accent[0];
    for (const by of [-s * 0.32, -s * 0.06]) {
      ctx.beginPath();
      ctx.arc(0, by, s * 0.08, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.restore();
    // Sugar sparkling here and there
    for (let i = 0; i < 5; i++) {
      const lit = (Math.sin(t * 2.5 + i * 1.9) + 1) / 2;
      const [x, y] = around(cx, cy, rr + w * 2.2, i * 1.3 + 0.4);
      if (lit > 0.6) glint(ctx, x, y, w * 0.7 * lit, 'rgba(255, 224, 112, 0.9)');
    }
  },
  beacon(ctx, p, cx, cy, r, rr, w, t) {
    // A little lighthouse at the lower right, its beam sweeping across the top through the fog
    const [lx, ly] = around(cx, cy, rr + w * 2.0, Math.PI * 0.2);
    const tall = w * 5.6;
    const top = ly - tall;
    // The beam first, behind the tower: a wide soft wedge turning
    const a = -Math.PI * 0.5 + Math.sin(t * 0.6) * 1.1;
    const g = ctx.createRadialGradient(lx, top, 0, lx, top, rr * 2.4);
    g.addColorStop(0, 'rgba(255, 242, 208, 0.75)');
    g.addColorStop(1, 'rgba(255, 242, 208, 0)');
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.moveTo(lx, top);
    ctx.arc(lx, top, rr * 2.4, a - 0.16, a + 0.16);
    ctx.closePath();
    ctx.fill();
    // The tower: red and white bands, the lantern room on top
    ctx.save();
    ctx.beginPath();
    ctx.moveTo(lx - w * 1.15, ly);
    ctx.lineTo(lx - w * 0.7, top + w * 0.6);
    ctx.lineTo(lx + w * 0.7, top + w * 0.6);
    ctx.lineTo(lx + w * 1.15, ly);
    ctx.closePath();
    ctx.clip();
    for (let k = 0; k < 6; k++) {
      ctx.fillStyle = k % 2 ? '#fff2d0' : p.accent[1];
      ctx.fillRect(lx - w * 1.3, top + w * 0.6 + k * (tall - w * 0.6) / 6, w * 2.6, (tall - w * 0.6) / 6 + 1);
    }
    ctx.restore();
    ctx.fillStyle = '#2a3a40';
    ctx.fillRect(lx - w * 0.75, top - w * 0.2, w * 1.5, w * 0.9);
    glint(ctx, lx, top + w * 0.25, w * 1.3, 'rgba(255, 242, 208, 0.95)');
    ctx.fillStyle = p.accent[1];
    ctx.beginPath();
    ctx.moveTo(lx - w * 0.9, top - w * 0.2);
    ctx.lineTo(lx, top - w * 1.1);
    ctx.lineTo(lx + w * 0.9, top - w * 0.2);
    ctx.closePath();
    ctx.fill();
    // Fog drifting low, and the rock it stands on
    ctx.fillStyle = '#16262c';
    ctx.beginPath();
    oval(ctx, lx, ly + w * 0.2, w * 2.0, w * 0.6, 0);
    ctx.fill();
    for (let k = 0; k < 3; k++) {
      const [fx, fy] = around(cx, cy, rr + w * 1.2, Math.PI * (0.45 + k * 0.18));
      const fg = ctx.createRadialGradient(fx + Math.sin(t * 0.5 + k) * w, fy, 0, fx, fy, w * 2.4);
      fg.addColorStop(0, 'rgba(111, 200, 208, 0.4)');
      fg.addColorStop(1, 'rgba(111, 200, 208, 0)');
      ctx.fillStyle = fg;
      ctx.beginPath();
      ctx.arc(fx, fy, w * 2.4, 0, Math.PI * 2);
      ctx.fill();
    }
  },
  flowercrown(ctx, p, cx, cy, r, rr, w, t) {
    // A midsummer flower crown woven over the top of the ring, birch leaves, the bonfire's glow below
    const flowers = ['#ffffff', p.accent[1], '#ffd25a', p.accent[0], '#ffffff', p.accent[1], '#ffd25a'];
    flowers.forEach((colour, i) => {
      const a = -Math.PI / 2 + (i - (flowers.length - 1) / 2) * 0.32;
      const [x, y] = around(cx, cy, rr + w * 0.3, a);
      // Leaves between the flowers
      ctx.fillStyle = '#5a9a4a';
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.PI / 2 + 0.6);
      ctx.beginPath();
      oval(ctx, w * 0.9, 0, w * 0.6, w * 0.28, 0.2);
      ctx.fill();
      ctx.restore();
      const s = w * (0.55 + (i % 2) * 0.15) * (1 + 0.05 * Math.sin(t * 1.5 + i));
      for (let q = 0; q < 6; q++) {
        const pa = (q / 6) * Math.PI * 2 + i;
        ctx.fillStyle = colour;
        ctx.beginPath();
        ctx.arc(x + Math.cos(pa) * s * 0.75, y + Math.sin(pa) * s * 0.75, s * 0.55, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.fillStyle = '#ffb030';
      ctx.beginPath();
      ctx.arc(x, y, s * 0.4, 0, Math.PI * 2);
      ctx.fill();
    });
    // The bonfire's glow below the ring, flickering, a few sparks rising past it
    const [bx, by] = around(cx, cy, rr + w * 1.2, Math.PI / 2);
    const flick = 0.8 + 0.2 * Math.sin(t * 7) * Math.sin(t * 3.1);
    glint(ctx, bx, by, w * 4.4 * flick, 'rgba(255, 138, 58, 0.85)');
    // Little flames licking up
    for (let i = 0; i < 3; i++) {
      const h = w * (1.6 + 0.5 * Math.sin(t * 6 + i * 2.1)) * (i === 1 ? 1.4 : 1);
      const fx = bx + (i - 1) * w * 0.8;
      const g = ctx.createLinearGradient(fx, by + w * 0.6, fx, by + w * 0.6 - h);
      g.addColorStop(0, '#ffe070');
      g.addColorStop(0.5, p.accent[0]);
      g.addColorStop(1, 'rgba(255, 90, 40, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.moveTo(fx - w * 0.5, by + w * 0.6);
      ctx.quadraticCurveTo(fx - w * 0.4, by + w * 0.6 - h * 0.6, fx + Math.sin(t * 5 + i) * w * 0.2, by + w * 0.6 - h);
      ctx.quadraticCurveTo(fx + w * 0.4, by + w * 0.6 - h * 0.6, fx + w * 0.5, by + w * 0.6);
      ctx.closePath();
      ctx.fill();
    }
    for (let i = 0; i < 7; i++) {
      const k = (t * 0.6 + i * 0.15) % 1;
      const x = bx + Math.sin(t * 2 + i * 2) * w * 2;
      const y = by - k * w * 5;
      glint(ctx, x, y, w * 0.5 * (1 - k), 'rgba(255, 200, 120, 0.95)');
    }
  },
  synthwave(ctx, p, cx, cy, r, rr, w, t) {
    // The ring a sun going down into a neon grid: the horizon through it, the grid running toward us on both sides,
    // two palms against the glow, stars above
    const outside = (x, y) => Math.hypot(x - cx, y - cy) > rr + w * 0.6;
    const hy = cy + rr * 0.42;
    const bottom = cy + rr + w * 1.6;
    const left = cx - rr - w * 5.5, right = cx + rr + w * 5.5;
    const fade = ctx.createLinearGradient(left, 0, right, 0);
    fade.addColorStop(0, faded(p.accent[1], 0));
    fade.addColorStop(0.3, faded(p.accent[1], 0.9));
    fade.addColorStop(0.7, faded(p.accent[1], 0.9));
    fade.addColorStop(1, faded(p.accent[1], 0));
    ctx.strokeStyle = fade;
    ctx.shadowColor = p.accent[1];
    ctx.shadowBlur = w * 0.5;
    ctx.lineWidth = Math.max(1, w * 0.1);
    ctx.beginPath();
    // Lines across, coming closer
    for (let k = 0; k < 6; k++) {
      const f = ((k + (t * 0.5) % 1) / 6);
      const y = hy + (bottom - hy) * f * f;
      for (let x = left; x < right; x += w * 0.25) {
        if (outside(x, y) && outside(x + w * 0.25, y)) {
          ctx.moveTo(x, y);
          ctx.lineTo(x + w * 0.25, y);
        }
      }
    }
    // Lines running toward the vanishing point in the ring's middle
    for (let j = -7; j <= 7; j++) {
      const x0 = cx + j * w * 0.5, x1 = cx + j * w * 2.4;
      for (let q = 0; q < 16; q++) {
        const f0 = q / 16, f1 = (q + 1) / 16;
        const ax = x0 + (x1 - x0) * f0, ay = hy + (bottom - hy) * f0;
        const bx = x0 + (x1 - x0) * f1, by = hy + (bottom - hy) * f1;
        if (outside(ax, ay) && outside(bx, by)) {
          ctx.moveTo(ax, ay);
          ctx.lineTo(bx, by);
        }
      }
    }
    ctx.stroke();
    // The horizon itself, hot pink
    ctx.strokeStyle = p.accent[0];
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 0.8;
    ctx.lineWidth = Math.max(1, w * 0.16);
    const span = Math.sqrt(Math.max(0, (rr + w * 0.6) * (rr + w * 0.6) - (hy - cy) * (hy - cy)));
    ctx.beginPath();
    ctx.moveTo(left + w, hy);
    ctx.lineTo(cx - span, hy);
    ctx.moveTo(cx + span, hy);
    ctx.lineTo(right - w, hy);
    ctx.stroke();
    ctx.shadowBlur = 0;
    // Two palms on the horizon, one each side
    const palm = (x, h, lean) => {
      ctx.strokeStyle = '#1a0626';
      ctx.fillStyle = '#1a0626';
      ctx.lineWidth = Math.max(1, w * 0.32);
      ctx.lineCap = 'round';
      const tx = x + lean * w * 1.2, ty = hy - h;
      ctx.beginPath();
      ctx.moveTo(x, hy);
      ctx.quadraticCurveTo(x + lean * w * 0.2, hy - h * 0.6, tx, ty);
      ctx.stroke();
      const sway = Math.sin(t * 1.2 + x) * 0.08;
      for (let k = 0; k < 6; k++) {
        const a = -Math.PI / 2 + (k - 2.5) * 0.55 + sway;
        const len = w * (2.0 + (k % 2) * 0.5);
        const ex = tx + Math.cos(a) * len, ey = ty + Math.sin(a) * len + len * 0.45;
        ctx.lineWidth = Math.max(1, w * 0.26);
        ctx.beginPath();
        ctx.moveTo(tx, ty);
        ctx.quadraticCurveTo(tx + Math.cos(a) * len * 0.6, ty + Math.sin(a) * len * 0.6 - w * 0.4, ex, ey);
        ctx.stroke();
      }
      // A neon rim on the trunk
      ctx.strokeStyle = faded(p.accent[0], 0.7);
      ctx.lineWidth = Math.max(1, w * 0.07);
      ctx.beginPath();
      ctx.moveTo(x + w * 0.16, hy);
      ctx.quadraticCurveTo(x + lean * w * 0.2 + w * 0.16, hy - h * 0.6, tx + w * 0.12, ty);
      ctx.stroke();
    };
    palm(cx - rr - w * 2.4, w * 4.2, -1);
    palm(cx + rr + w * 2.0, w * 3.2, 1);
    for (let i = 0; i < 6; i++) {
      const lit = (Math.sin(t * 2 + i * 1.7) + 1) / 2;
      const [x, y] = around(cx, cy, rr + w * (2 + (i % 3)), -Math.PI * (0.15 + i * 0.13));
      glint(ctx, x, y, w * (0.25 + 0.35 * lit), i % 2 ? 'rgba(62, 230, 255, 0.9)' : 'rgba(255, 85, 220, 0.9)');
    }
  },
  peaks(ctx, p, cx, cy, r, rr, w, t) {
    // Northern lights across the sky over the ring: bands waving from side to side, each with a bright mint hem low
    // down and its light rising from it, fading into violet; snow-capped peaks below on both sides
    ctx.lineCap = 'round';
    const x0 = cx - rr - w * 5.2, x1 = cx + rr + w * 5.2;
    const mint = [90, 239, 196], violet = [179, 155, 255];
    const band = (phase, lift, height, strength) => {
      const steps = 48;
      const hem = [], tall = [];
      for (let i = 0; i <= steps; i++) {
        const f = i / steps;
        const x = x0 + (x1 - x0) * f;
        const u = (x - cx) / (x1 - cx);
        hem.push([x, cy - rr - w * lift + u * u * rr * 0.85 + Math.sin(f * 5.5 + t * 0.6 + phase) * w * 0.55]);
        tall.push(w * height * (0.55 + 0.45 * Math.sin(f * 4.1 - t * 0.45 + phase)) * (1 - 0.45 * u * u));
      }
      // Its light, in layers rising from the hem, mint into violet, fading as it goes up
      const layers = 7;
      for (let k = 0; k < layers; k++) {
        const lo = k / layers, hi = (k + 1) / layers;
        const m = (k + 0.5) / layers;
        const c = mint.map((v, j) => Math.round(v + (violet[j] - v) * m));
        // Fade in at both ends of the band
        ctx.fillStyle = `rgba(${c[0]}, ${c[1]}, ${c[2]}, ${(strength * 0.6 * (1 - m) * (1 - m) + 0.05).toFixed(3)})`;
        ctx.beginPath();
        for (let i = 0; i <= steps; i++) {
          const e = Math.min(1, Math.min(i, steps - i) / 8);
          const [x, y] = hem[i];
          const yy = y - tall[i] * lo * e;
          if (i) ctx.lineTo(x, yy);
          else ctx.moveTo(x, yy);
        }
        for (let i = steps; i >= 0; i--) {
          const e = Math.min(1, Math.min(i, steps - i) / 8);
          ctx.lineTo(hem[i][0], hem[i][1] - tall[i] * hi * e);
        }
        ctx.closePath();
        ctx.fill();
      }
      // Rays standing in it, of many heights
      ctx.strokeStyle = `rgba(205, 255, 238, ${(0.1 * strength).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * 0.3);
      ctx.shadowColor = 'rgba(205, 255, 238, 0.5)';
      ctx.shadowBlur = w * 0.5;
      ctx.beginPath();
      for (let i = 3; i <= steps - 3; i += 2) {
        const k = 0.35 + 0.65 * Math.abs(Math.sin(i * 1.93 + phase + t * 0.3));
        ctx.moveTo(hem[i][0], hem[i][1]);
        ctx.lineTo(hem[i][0], hem[i][1] - tall[i] * k);
      }
      ctx.stroke();
      // The bright hem
      ctx.strokeStyle = faded(p.accent[1], 0.55 * strength);
      ctx.shadowColor = faded(p.accent[1], 0.9);
      ctx.shadowBlur = w * 1.0;
      ctx.lineWidth = Math.max(1, w * 0.18);
      ctx.beginPath();
      for (let i = 2; i <= steps - 2; i++) {
        if (i === 2) ctx.moveTo(hem[i][0], hem[i][1]);
        else ctx.lineTo(hem[i][0], hem[i][1]);
      }
      ctx.stroke();
      ctx.shadowBlur = 0;
    };
    band(1.7, 2.3, 4.0, 0.6);
    band(0, 1.2, 3.6, 1);
    // Peaks: a range each side of the ring's foot, dark with snow on the tops
    const base = cy + rr * 0.85;
    const range = (pts) => {
      const rock = ctx.createLinearGradient(0, base - w * 4.5, 0, base);
      rock.addColorStop(0, '#2c5578');
      rock.addColorStop(1, '#12243c');
      ctx.fillStyle = rock;
      ctx.beginPath();
      ctx.moveTo(pts[0][0], base);
      pts.forEach(([x, y]) => ctx.lineTo(x, y));
      ctx.lineTo(pts[pts.length - 1][0], base);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = 'rgba(168, 229, 255, 0.55)';
      ctx.lineWidth = Math.max(1, w * 0.07);
      ctx.stroke();
      // Snow: a cap under each summit
      ctx.fillStyle = '#eaf6ff';
      for (let i = 1; i < pts.length - 1; i++) {
        const [x, y] = pts[i];
        if (y > pts[i - 1][1] || y > pts[i + 1][1]) continue;
        const [lx, ly] = pts[i - 1];
        const [nx, ny] = pts[i + 1];
        const k = 0.4;
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x + (lx - x) * k, y + (ly - y) * k);
        ctx.lineTo(x + (lx - x) * k * 0.6, y + (ly - y) * k * 0.75);
        ctx.lineTo(x, y + (ly - y) * k * 0.55);
        ctx.lineTo(x + (nx - x) * k * 0.6, y + (ny - y) * k * 0.8);
        ctx.lineTo(x + (nx - x) * k, y + (ny - y) * k);
        ctx.closePath();
        ctx.fill();
      }
    };
    const L = cx - rr - w * 0.2, R = cx + rr + w * 0.2;
    range([[L + w * 0.8, base], [L - w * 1.0, base - w * 3.0], [L - w * 2.0, base - w * 2.0], [L - w * 3.3, base - w * 4.2],
      [L - w * 5.0, base - w * 1.6], [L - w * 5.8, base]]);
    range([[R - w * 0.8, base], [R + w * 1.3, base - w * 3.8], [R + w * 2.5, base - w * 2.3], [R + w * 3.6, base - w * 3.2],
      [R + w * 5.4, base]]);
    for (let i = 0; i < 5; i++) {
      const lit = (Math.sin(t * 1.8 + i * 2.1) + 1) / 2;
      const [x, y] = around(cx, cy, rr + w * (4.2 + (i % 2)), -Math.PI * (0.2 + i * 0.15));
      glint(ctx, x, y, w * (0.2 + 0.3 * lit));
    }
  },
  fireflies(ctx, p, cx, cy, r, rr, w, t) {
    // A clearing at dusk: firs standing on both sides of the ring, mist low between them, fireflies drifting and blinking
    const ground = cy + rr * 0.9;
    const fir = (x, h, shade) => {
      ctx.fillStyle = shade;
      ctx.strokeStyle = 'rgba(185, 201, 53, 0.45)';
      ctx.lineWidth = Math.max(1, w * 0.07);
      ctx.lineJoin = 'round';
      ctx.beginPath();
      const tiers = 4;
      for (let k = 0; k < tiers; k++) {
        const top = ground - h + (k * h) / (tiers + 0.6);
        const half = w * (0.6 + k * 0.42) * (h / (w * 5));
        const low = top + h * 0.38;
        ctx.moveTo(x, top);
        ctx.lineTo(x + half, low);
        ctx.lineTo(x - half, low);
        ctx.closePath();
      }
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = '#3a2a18';
      ctx.fillRect(x - w * 0.15, ground - h * 0.1, w * 0.3, h * 0.1);
    };
    fir(cx - rr - w * 3.2, w * 4.0, '#1f4a30');
    fir(cx - rr - w * 1.4, w * 5.6, '#2c6e3a');
    fir(cx + rr + w * 3.1, w * 3.4, '#1f4a30');
    fir(cx + rr + w * 1.5, w * 4.8, '#2c6e3a');
    // Moss light on the trees' edges facing the ring
    for (let k = 0; k < 3; k++) {
      const [mx, my] = around(cx, cy, rr + w * 0.9, Math.PI * (0.28 + k * 0.22));
      const g = ctx.createRadialGradient(mx + Math.sin(t * 0.4 + k) * w, my, 0, mx, my, w * 2.8);
      g.addColorStop(0, 'rgba(226, 245, 184, 0.28)');
      g.addColorStop(1, 'rgba(226, 245, 184, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(mx, my, w * 2.8, 0, Math.PI * 2);
      ctx.fill();
    }
    // Fireflies, each on its own slow wander, blinking on and off
    for (let i = 0; i < 11; i++) {
      const a = i * 2.39 + Math.sin(t * 0.3 + i) * 0.4;
      const d = rr + w * (1.2 + (i % 4) * 0.9 + Math.sin(t * 0.7 + i * 1.3) * 0.5);
      const [x, y] = around(cx, cy, d, a);
      const blink = Math.max(0, Math.sin(t * 1.5 + i * 1.9));
      if (blink < 0.05) continue;
      glint(ctx, x, y, w * (0.6 + 0.9 * blink), `rgba(243, 238, 144, ${(0.35 + 0.5 * blink).toFixed(3)})`);
      ctx.fillStyle = `rgba(255, 252, 210, ${(0.5 + 0.5 * blink).toFixed(3)})`;
      ctx.beginPath();
      ctx.arc(x, y, w * 0.16, 0, Math.PI * 2);
      ctx.fill();
    }
  },
  planet(ctx, p, cx, cy, r, rr, w, t) {
    // Pixel art in space: a ringed pixel planet at the upper right, a little pixel ship flying round the ring,
    // pixel stars twinkling
    const px = Math.max(2, Math.round(w * 0.34));
    const dot = (x, y, colour) => {
      ctx.fillStyle = colour;
      ctx.fillRect(Math.round(x), Math.round(y), px, px);
    };
    const [qx, qy] = around(cx, cy, rr + w * 3.0, -Math.PI * 0.27);
    const R = 6;
    const bands = [p.accent[0], p.accent[0], '#ff8a3a', p.accent[1], p.accent[1], '#ff8a3a', p.accent[0]];
    // The back half of the planet's ring first, then the planet, then the front half
    const ringAt = (front) => {
      for (let i = -11; i <= 11; i++) {
        for (let j = -4; j <= 4; j++) {
          const e = (i * i) / 110 + (j * j) / 6;
          if (Math.abs(e - 1) > 0.22) continue;
          const tilted = j + i * 0.3;
          if ((tilted >= 0) !== front) continue;
          dot(qx + i * px, qy + tilted * px, (i + j) % 3 ? '#62d0ff' : '#c6f1ff');
        }
      }
    };
    ringAt(false);
    for (let i = -R; i <= R; i++) {
      for (let j = -R; j <= R; j++) {
        if (i * i + j * j > R * R + 1) continue;
        const shade = i + j > 4 ? 'rgba(7, 8, 28, 0.35)' : null;
        dot(qx + i * px, qy + j * px, bands[Math.floor(((j + R) / (2 * R + 1)) * bands.length)]);
        if (shade) dot(qx + i * px, qy + j * px, shade);
      }
    }
    dot(qx - 3 * px, qy - 3 * px, '#fff0b8');
    ringAt(true);
    // The ship, upright, flying round the ring, its flame flickering
    const ship = ['___X___', '__XXX__', '__XWX__', '_XXXXX_', 'XXRXRXX', 'X_XXX_X'];
    const a = t * 0.55 + Math.PI * 0.6;
    const [sx, sy] = around(cx, cy, rr + w * 2.4, a);
    ship.forEach((row, j) => {
      for (let i = 0; i < row.length; i++) {
        const c = row[i];
        if (c === '_') continue;
        dot(sx + (i - 3) * px, sy + (j - 3) * px, c === 'W' ? '#ffffff' : c === 'R' ? p.accent[1] : '#62d0ff');
      }
    });
    if (Math.floor(t * 12) % 2) dot(sx, sy + 3 * px, p.accent[0]);
    dot(sx, sy + 4 * px, Math.floor(t * 12) % 2 ? '#ff8a3a' : p.accent[0]);
    // A shot now and then, going up
    const k = (t * 0.8) % 1;
    if (k < 0.5) dot(sx, sy - (4 + k * 14) * px, '#fff0b8');
    // Pixel stars: little crosses blinking
    for (let i = 0; i < 6; i++) {
      const lit = Math.sin(t * 2.2 + i * 2.3) > 0.1;
      const [x, y] = around(cx, cy, rr + w * (1.8 + (i % 3) * 0.9), Math.PI * (0.55 + i * 0.27));
      if (!lit) continue;
      dot(x, y, '#ffffff');
      dot(x - px, y, 'rgba(255, 255, 255, 0.5)');
      dot(x + px, y, 'rgba(255, 255, 255, 0.5)');
      dot(x, y - px, 'rgba(255, 255, 255, 0.5)');
      dot(x, y + px, 'rgba(255, 255, 255, 0.5)');
    }
  },
  artdeco(ctx, p, cx, cy, r, rr, w, t) {
    // Art deco in gold: a sunburst fanning over the ring in fine rays, an arc at its foot, ziggurat wings on the sides,
    // a diamond below, a sheen of light sweeping across it
    const sweep = -Math.PI * 0.95 + ((t * 0.25) % 1.4) * Math.PI;
    const gold = (a, base) => {
      const near = Math.max(0, 1 - Math.abs(a - sweep) / 0.35);
      return near > 0 ? `rgba(255, 246, 214, ${(base + (1 - base) * near).toFixed(3)})` : faded(p.accent[0], base);
    };
    ctx.lineCap = 'butt';
    for (let i = 0; i <= 24; i++) {
      const a = -Math.PI * 0.92 + (i / 24) * Math.PI * 0.84;
      const long = i % 2 === 0;
      const [x0, y0] = around(cx, cy, rr + w * 0.9, a);
      const [x1, y1] = around(cx, cy, rr + w * (long ? 3.4 : 2.3), a);
      ctx.strokeStyle = gold(a, long ? 0.95 : 0.7);
      ctx.lineWidth = Math.max(1, w * (long ? 0.14 : 0.09));
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
    // A fine arc at the fan's foot
    for (const [d, width] of [[0.75, 0.16]]) {
      ctx.strokeStyle = faded(p.accent[0], 0.95);
      ctx.lineWidth = Math.max(1, w * width);
      ctx.beginPath();
      ctx.arc(cx, cy, rr + w * d, -Math.PI * 0.94, -Math.PI * 0.06);
      ctx.stroke();
    }
    // Ziggurat wings at both sides: bars stepping out
    for (const side of [-1, 1]) {
      for (let k = 0; k < 3; k++) {
        const len = w * (2.6 - k * 0.7);
        const y = cy + (k - 1) * w * 0.55;
        const x0 = cx + side * (rr + w * 0.8);
        ctx.fillStyle = k === 1 ? p.accent[0] : faded(p.accent[0], 0.75);
        ctx.fillRect(side > 0 ? x0 : x0 - len, y - w * 0.14, len, w * 0.28);
      }
    }
    // A diamond below, set in a fine frame
    const [dx, dy] = around(cx, cy, rr + w * 1.6, Math.PI / 2);
    ctx.save();
    ctx.translate(dx, dy);
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.moveTo(0, -w * 0.9);
    ctx.lineTo(w * 0.7, 0);
    ctx.lineTo(0, w * 0.9);
    ctx.lineTo(-w * 0.7, 0);
    ctx.closePath();
    ctx.fill();
    ctx.strokeStyle = faded(p.accent[0], 0.8);
    ctx.lineWidth = Math.max(1, w * 0.08);
    ctx.beginPath();
    ctx.moveTo(0, -w * 1.35);
    ctx.lineTo(w * 1.05, 0);
    ctx.lineTo(0, w * 1.35);
    ctx.lineTo(-w * 1.05, 0);
    ctx.closePath();
    ctx.stroke();
    ctx.restore();
    glint(ctx, dx, dy - w * 0.2, w * (0.5 + 0.3 * Math.sin(t * 2)), 'rgba(255, 246, 214, 0.9)');
  },
  branch(ctx, p, cx, cy, r, rr, w, t) {
    // A blossoming cherry branch reaching over the ring at dusk, a pale moon behind it, petals drifting down
    const [mx, my] = around(cx, cy, rr + w * 2.6, -Math.PI * 0.22);
    glint(ctx, mx, my, w * 3.2, 'rgba(243, 217, 164, 0.35)');
    ctx.fillStyle = '#fbeccb';
    ctx.beginPath();
    ctx.arc(mx, my, w * 1.5, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = 'rgba(214, 190, 150, 0.5)';
    ctx.beginPath();
    ctx.arc(mx - w * 0.4, my + w * 0.3, w * 0.3, 0, Math.PI * 2);
    ctx.arc(mx + w * 0.5, my - w * 0.4, w * 0.2, 0, Math.PI * 2);
    ctx.fill();
    // The branch: from the left, up and over the top, thinning; two twigs off it
    const pts = [];
    for (let i = 0; i <= 20; i++) {
      const f = i / 20;
      pts.push(around(cx, cy, rr + w * (1.0 + 0.6 * Math.sin(f * Math.PI)), Math.PI * (0.95 + 0.85 * f)));
    }
    ctx.strokeStyle = '#6a4252';
    ctx.lineCap = 'round';
    for (let i = 0; i < 20; i++) {
      ctx.lineWidth = Math.max(1, w * (0.55 - i * 0.022));
      ctx.beginPath();
      ctx.moveTo(pts[i][0], pts[i][1]);
      ctx.lineTo(pts[i + 1][0], pts[i + 1][1]);
      ctx.stroke();
    }
    const twig = (i, a, len) => {
      const [x, y] = pts[i];
      ctx.lineWidth = Math.max(1, w * 0.16);
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.lineTo(x + Math.cos(a) * len, y + Math.sin(a) * len);
      ctx.stroke();
      return [x + Math.cos(a) * len, y + Math.sin(a) * len];
    };
    const ends = [twig(6, -Math.PI * 0.8, w * 1.7), twig(12, -Math.PI * 0.4, w * 1.5)];
    // Blossoms along it and at the twigs' ends
    const blossom = (x, y, s, turn, colour) => {
      for (let q = 0; q < 5; q++) {
        const a = turn + (q / 5) * Math.PI * 2;
        ctx.fillStyle = colour;
        ctx.beginPath();
        oval(ctx, x + Math.cos(a) * s * 0.62, y + Math.sin(a) * s * 0.62, s * 0.55, s * 0.42, a);
        ctx.fill();
      }
      ctx.fillStyle = '#f3d9a4';
      ctx.beginPath();
      ctx.arc(x, y, s * 0.22, 0, Math.PI * 2);
      ctx.fill();
    };
    const spots = [[3, 1.0], [5, 0.8], [8, 1.1], [10, 0.75], [14, 0.95], [17, 0.7], [20, 0.6]];
    spots.forEach(([i, size], k) => {
      const [x, y] = pts[i];
      blossom(x + Math.sin(k * 2.1) * w * 0.4, y - w * 0.35, w * size, t * 0.1 + k, k % 2 ? '#ffd9e5' : p.accent[0]);
    });
    ends.forEach(([x, y], k) => blossom(x, y, w * 0.85, k + 0.4, k ? p.accent[0] : '#ffd9e5'));
    // Petals drifting down the right side
    for (let i = 0; i < 5; i++) {
      const k = (t * 0.18 + i * 0.2) % 1;
      const x = cx + rr + w * (0.8 + (i % 3) * 1.1) + Math.sin(t * 1.3 + i * 2) * w * 0.8;
      const y = cy - rr * 0.6 + k * rr * 2;
      ctx.globalAlpha = Math.min(1, (1 - k) * 1.5);
      ctx.fillStyle = i % 2 ? '#ffd9e5' : p.accent[0];
      ctx.beginPath();
      oval(ctx, x, y, w * 0.32, w * 0.2, t * 2 + i);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
  },
  jellies(ctx, p, cx, cy, r, rr, w, t) {
    // Deep under a sunlit sea: light netting rippling over the top, two glowing jellyfish drifting up beside the
    // ring, their bells pulsing, marine snow sinking past
    ctx.lineCap = 'round';
    // Sunlight from above in soft shafts, swaying, ending on the ring
    for (let k = 0; k < 4; k++) {
      const sway = Math.sin(t * 0.5 + k * 1.3) * w * 0.6;
      const xTop = cx + (k - 1.5) * w * 2.6 + sway;
      const yTop = cy - rr - w * 5.5;
      const [xe, ye] = around(cx, cy, rr + w * 0.6, -Math.PI / 2 + (k - 1.5) * 0.32);
      const g = ctx.createLinearGradient(0, yTop, 0, ye);
      g.addColorStop(0, 'rgba(143, 242, 223, 0)');
      g.addColorStop(0.6, `rgba(143, 242, 223, ${(0.1 + 0.05 * Math.sin(t * 0.9 + k)).toFixed(3)})`);
      g.addColorStop(1, 'rgba(143, 242, 223, 0.02)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.moveTo(xTop - w * 0.3, yTop);
      ctx.lineTo(xTop + w * 0.3, yTop);
      ctx.lineTo(xe + w * 1.4, ye);
      ctx.lineTo(xe - w * 1.4, ye);
      ctx.closePath();
      ctx.fill();
    }
    const jelly = (x, y, s, colour, phase) => {
      const pulse = 1 + 0.12 * Math.sin(t * 2.4 + phase);
      glint(ctx, x, y, s * 2.4, faded(colour, 0.35));
      // Tentacles, trailing and waving
      ctx.strokeStyle = faded(colour, 0.7);
      ctx.lineWidth = Math.max(1, s * 0.09);
      for (let k = 0; k < 5; k++) {
        const bx = x + (k - 2) * s * 0.32;
        ctx.beginPath();
        ctx.moveTo(bx, y + s * 0.25);
        for (let q = 1; q <= 6; q++) {
          ctx.lineTo(bx + Math.sin(t * 2 + q * 0.9 + k + phase) * s * 0.18, y + s * 0.25 + q * s * 0.38);
        }
        ctx.stroke();
      }
      // The bell
      const g = ctx.createRadialGradient(x, y - s * 0.3, 0, x, y, s * pulse);
      g.addColorStop(0, 'rgba(255, 240, 230, 0.95)');
      g.addColorStop(0.6, faded(colour, 0.75));
      g.addColorStop(1, faded(colour, 0.35));
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.moveTo(x - s * pulse, y + s * 0.25);
      ctx.bezierCurveTo(x - s * pulse, y - s * 1.1, x + s * pulse, y - s * 1.1, x + s * pulse, y + s * 0.25);
      ctx.quadraticCurveTo(x, y + s * 0.05, x - s * pulse, y + s * 0.25);
      ctx.fill();
    };
    const drift = (t * 0.25) % 1;
    jelly(cx - rr - w * 2.3, cy + rr * 0.15 - Math.sin(t * 0.6) * w * 0.8, w * 1.9, p.accent[0], 0);
    jelly(cx + rr + w * 2.4, cy - rr * 0.3 - Math.sin(t * 0.6 + 2) * w * 0.8, w * 1.45, p.accent[1], 2);
    for (let i = 0; i < 9; i++) {
      const k = (drift + i * 0.11) % 1;
      const [x0, y0] = around(cx, cy, rr + w * (1 + (i % 4) * 1.1), Math.PI * (-0.2 + i * 0.27));
      glint(ctx, x0 + Math.sin(t + i) * w * 0.3, y0 + k * w * 2, w * 0.28, `rgba(239, 251, 249, ${(0.7 * (1 - k)).toFixed(3)})`);
    }
  },
  blinds(ctx, p, cx, cy, r, rr, w, t) {
    // Film noir: light falling through the blinds in slanted bars, smoke curling up past the ring, one red neon
    // tube along its lower edge, flickering now and then
    ctx.save();
    ctx.beginPath();
    ctx.rect(cx - rr - w * 8, cy - rr - w * 8, (rr + w * 8) * 2, (rr + w * 8) * 2);
    ctx.arc(cx, cy, rr + w * 0.55, 0, Math.PI * 2, true);
    ctx.clip();
    ctx.translate(cx, cy);
    ctx.rotate(-0.42);
    for (let k = -4; k <= 4; k++) {
      const y = k * w * 1.25;
      const g = ctx.createLinearGradient(-rr - w * 6, 0, rr + w * 6, 0);
      g.addColorStop(0, 'rgba(255, 255, 255, 0)');
      g.addColorStop(0.2, 'rgba(255, 255, 255, 0.16)');
      g.addColorStop(0.35, 'rgba(255, 255, 255, 0)');
      g.addColorStop(0.65, 'rgba(255, 255, 255, 0)');
      g.addColorStop(0.8, 'rgba(255, 255, 255, 0.12)');
      g.addColorStop(1, 'rgba(255, 255, 255, 0)');
      ctx.fillStyle = g;
      ctx.fillRect(-rr - w * 6, y - w * 0.38, (rr + w * 6) * 2, w * 0.76);
    }
    ctx.restore();
    // Smoke: a few soft curls rising on the left, drifting
    ctx.lineCap = 'round';
    for (let k = 0; k < 3; k++) {
      const x0 = cx - rr - w * (1.2 + k * 0.6);
      const y0 = cy + rr * 0.8;
      ctx.strokeStyle = `rgba(220, 220, 225, ${(0.22 - k * 0.05).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * (0.45 - k * 0.1));
      ctx.shadowColor = 'rgba(220, 220, 225, 0.5)';
      ctx.shadowBlur = w * 0.8;
      ctx.beginPath();
      for (let q = 0; q <= 20; q++) {
        const f = q / 20;
        const x = x0 + Math.sin(f * 6 + t * 0.9 + k * 2) * w * (0.4 + f * 1.2);
        const y = y0 - f * rr * 1.7;
        if (q) ctx.lineTo(x, y);
        else ctx.moveTo(x, y);
      }
      ctx.stroke();
    }
    ctx.shadowBlur = 0;
    // The red neon, a tube on the ring's lower right, flickering out for a moment now and then
    const flicker = (Math.sin(t * 0.7) > 0.93 && Math.sin(t * 37) > 0) ? 0.25 : 1;
    ctx.strokeStyle = faded(p.accent[0], flicker);
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 1.4 * flicker;
    ctx.lineWidth = Math.max(1, w * 0.32);
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 1.15, Math.PI * 0.02, Math.PI * 0.42);
    ctx.stroke();
    ctx.strokeStyle = `rgba(255, 220, 224, ${(0.9 * flicker).toFixed(3)})`;
    ctx.lineWidth = Math.max(1, w * 0.1);
    ctx.stroke();
    ctx.shadowBlur = 0;
    for (const a of [Math.PI * 0.02, Math.PI * 0.42]) {
      const [x, y] = around(cx, cy, rr + w * 1.15, a);
      ctx.fillStyle = '#2a2a2e';
      ctx.fillRect(x - w * 0.22, y - w * 0.22, w * 0.44, w * 0.44);
    }
  },
  matrix(ctx, p, cx, cy, r, rr, w, t) {
    // A phosphor terminal: dot-matrix characters falling in columns down both sides, the head of each bright,
    // scanlines over the ring, a cursor blinking below it
    const dotSize = Math.max(1, w * 0.2);
    const glyph = (x, y, seed, alpha) => {
      ctx.fillStyle = `rgba(34, 224, 122, ${alpha.toFixed(3)})`;
      for (let j = 0; j < 5; j++) {
        for (let i = 0; i < 3; i++) {
          const v = Math.sin(seed * 12.9898 + (j * 3 + i) * 78.233) * 43758.5453;
          if (v - Math.floor(v) < 0.45) continue;
          ctx.fillRect(x + i * dotSize * 1.4, y + j * dotSize * 1.4, dotSize, dotSize);
        }
      }
    };
    const cell = dotSize * 1.4 * 5 + dotSize * 1.5;
    const columns = [[-1, 1.3, 1.0], [-1, 2.9, 1.4], [-1, 4.5, 0.8], [1, 1.4, 1.2], [1, 3.0, 0.9], [1, 4.6, 1.5]];
    columns.forEach(([side, out, speed], c) => {
      const x = cx + side * (rr + w * out) - dotSize * 2;
      const top = cy - rr - w * 1.5;
      const rows = Math.floor((rr * 2 + w * 3) / cell);
      const head = (t * speed * 4 + c * 5.3) % (rows + 6);
      for (let k = 0; k < rows; k++) {
        const behind = head - k;
        if (behind < 0 || behind > 6) continue;
        const alpha = behind < 1 ? 1 : 0.85 * (1 - behind / 7);
        glyph(x, top + k * cell, Math.floor(t * 3 + k * 7 + c * 13), alpha);
        if (behind < 1) glint(ctx, x + dotSize * 1.5, top + k * cell + dotSize * 3, w * 0.8, 'rgba(212, 255, 226, 0.5)');
      }
    });
    // Scanlines over the ring band
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 0.5, 0, Math.PI * 2);
    ctx.arc(cx, cy, rr - w * 0.5, 0, Math.PI * 2, true);
    ctx.clip();
    ctx.fillStyle = 'rgba(1, 2, 1, 0.35)';
    for (let y = cy - rr - w; y < cy + rr + w; y += dotSize * 2.4) ctx.fillRect(cx - rr - w, y, (rr + w) * 2, dotSize);
    ctx.restore();
    // The cursor, under the ring
    if (Math.floor(t * 2) % 2 === 0) {
      const [x, y] = around(cx, cy, rr + w * 1.3, Math.PI / 2);
      ctx.fillStyle = p.accent[0];
      ctx.shadowColor = p.accent[0];
      ctx.shadowBlur = w * 0.8;
      ctx.fillRect(x - w * 0.45, y - w * 0.3, w * 0.9, w * 0.6);
      ctx.shadowBlur = 0;
    }
  },
  raindrops(ctx, p, cx, cy, r, rr, w, t) {
    // A rainy window at night: city lights blurred behind the glass, drops on it round the ring, some running down
    for (let i = 0; i < 8; i++) {
      const [x, y] = around(cx, cy, rr + w * (1.8 + (i % 3) * 1.1), Math.PI * (0.05 + i * 0.25));
      const amber = i % 3 !== 1;
      glint(ctx, x, y, w * (1.0 + (i % 2) * 0.6) * (0.9 + 0.1 * Math.sin(t + i)), amber ? 'rgba(255, 159, 58, 0.4)' : 'rgba(143, 184, 224, 0.38)');
    }
    const drop = (x, y, s) => {
      const g = ctx.createRadialGradient(x - s * 0.3, y - s * 0.35, 0, x, y, s);
      g.addColorStop(0, 'rgba(255, 255, 255, 0.85)');
      g.addColorStop(0.35, 'rgba(159, 200, 255, 0.25)');
      g.addColorStop(1, 'rgba(111, 156, 198, 0.45)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = 'rgba(220, 235, 255, 0.4)';
      ctx.lineWidth = Math.max(1, s * 0.12);
      ctx.beginPath();
      ctx.arc(x, y, s * 0.92, Math.PI * 0.15, Math.PI * 0.85);
      ctx.stroke();
    };
    // Drops sitting still on the glass
    for (let i = 0; i < 12; i++) {
      const v = Math.sin(i * 91.7) * 1000;
      const f = v - Math.floor(v);
      const [x, y] = around(cx, cy, rr + w * (0.9 + f * 2.2), i * 0.53 + 0.2);
      drop(x, y, w * (0.22 + 0.3 * f));
    }
    // Drops running down, leaving a thin wet trail
    for (let i = 0; i < 3; i++) {
      const k = (t * 0.22 + i * 0.37) % 1;
      const x = cx + (i - 1) * (rr + w * 2.2) * 0.95 + (i === 1 ? rr + w * 1.6 : 0);
      const y0 = cy - rr * 0.9;
      const y = y0 + k * rr * 1.8;
      ctx.strokeStyle = `rgba(200, 220, 245, ${(0.35 * (1 - k * 0.5)).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.moveTo(x + Math.sin(i) * w * 0.2, y0);
      ctx.quadraticCurveTo(x - w * 0.2, (y0 + y) / 2, x, y);
      ctx.stroke();
      drop(x, y, w * 0.45);
    }
  },
  dunes(ctx, p, cx, cy, r, rr, w, t) {
    // Dunes at dusk on both sides of the ring, lit on one face and shadowed on the other, a saguaro on a crest,
    // a crescent moon and the first stars
    const base = cy + rr * 0.95;
    const dune = (x0, x1, crestX, h) => {
      const crestY = base - h;
      // The whole dune in shadow first: a smooth rise to the crest and a long fall
      const shade = ctx.createLinearGradient(0, crestY, 0, base);
      shade.addColorStop(0, '#6a3428');
      shade.addColorStop(1, '#2a1a30');
      ctx.fillStyle = shade;
      ctx.beginPath();
      ctx.moveTo(x0, base);
      ctx.bezierCurveTo(x0 + (crestX - x0) * 0.45, base - h * 0.15, crestX - (crestX - x0) * 0.3, crestY, crestX, crestY);
      ctx.bezierCurveTo(crestX + (x1 - crestX) * 0.3, crestY + h * 0.05, x1 - (x1 - crestX) * 0.35, base - h * 0.1, x1, base);
      ctx.closePath();
      ctx.fill();
      // The lit face: from the left foot up to the crest, down a curving ridge to the ground
      const ridgeX = crestX + (x1 - crestX) * 0.35;
      const lit = ctx.createLinearGradient(x0, base, crestX, crestY);
      lit.addColorStop(0, '#8c3f22');
      lit.addColorStop(0.6, '#d9774d');
      lit.addColorStop(1, '#f4d6a6');
      ctx.fillStyle = lit;
      ctx.beginPath();
      ctx.moveTo(x0, base);
      ctx.bezierCurveTo(x0 + (crestX - x0) * 0.45, base - h * 0.15, crestX - (crestX - x0) * 0.3, crestY, crestX, crestY);
      ctx.bezierCurveTo(crestX + w * 0.2, crestY + h * 0.45, ridgeX - w * 0.6, base - h * 0.2, ridgeX, base);
      ctx.closePath();
      ctx.fill();
      // The sharp ridge, catching the last light
      ctx.strokeStyle = 'rgba(255, 236, 200, 0.7)';
      ctx.lineWidth = Math.max(1, w * 0.07);
      ctx.beginPath();
      ctx.moveTo(crestX, crestY);
      ctx.bezierCurveTo(crestX + w * 0.2, crestY + h * 0.45, ridgeX - w * 0.6, base - h * 0.2, ridgeX, base);
      ctx.stroke();
      // Wind ripples on the lit face
      ctx.strokeStyle = 'rgba(255, 236, 200, 0.3)';
      ctx.lineWidth = Math.max(1, w * 0.05);
      for (let k = 1; k <= 3; k++) {
        const f = k / 4;
        const yy = base - h * f * 0.7;
        ctx.beginPath();
        ctx.moveTo(x0 + (crestX - x0) * (0.35 + f * 0.4), yy);
        ctx.quadraticCurveTo(x0 + (crestX - x0) * (0.6 + f * 0.25), yy - h * 0.12, crestX - w * 0.1 + (ridgeX - crestX) * f * 0.5, yy + h * 0.05);
        ctx.stroke();
      }
    };
    dune(cx - rr - w * 6.8, cx - rr + w * 2.2, cx - rr - w * 1.8, w * 3.7);
    dune(cx + rr - w * 1.0, cx + rr + w * 7.0, cx + rr + w * 2.5, w * 2.8);
    // A saguaro on the right crest
    const sx = cx + rr + w * 4.2, sy = base - w * 1.0;
    ctx.strokeStyle = '#3e4a2a';
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.5);
    ctx.beginPath();
    ctx.moveTo(sx, sy);
    ctx.lineTo(sx, sy - w * 3.4);
    ctx.moveTo(sx, sy - w * 1.4);
    ctx.lineTo(sx - w * 0.9, sy - w * 1.4);
    ctx.lineTo(sx - w * 0.9, sy - w * 2.5);
    ctx.moveTo(sx, sy - w * 1.9);
    ctx.lineTo(sx + w * 0.8, sy - w * 1.9);
    ctx.lineTo(sx + w * 0.8, sy - w * 2.9);
    ctx.stroke();
    ctx.strokeStyle = 'rgba(244, 214, 166, 0.45)';
    ctx.lineWidth = Math.max(1, w * 0.08);
    ctx.beginPath();
    ctx.moveTo(sx - w * 0.18, sy);
    ctx.lineTo(sx - w * 0.18, sy - w * 3.4);
    ctx.stroke();
    // The crescent moon, upper left: a pale disc with a darker one taken out of it
    const [mx, my] = around(cx, cy, rr + w * 2.4, -Math.PI * 0.74);
    glint(ctx, mx, my, w * 2.6, 'rgba(244, 214, 166, 0.3)');
    // The crescent: the big disc's outer arc, then back along the inside of the disc taken out of it
    const R1 = w * 1.3, R2 = w * 1.1, ox = w * 0.55, oy = -w * 0.35;
    const d = Math.hypot(ox, oy), phi = Math.atan2(oy, ox);
    const alpha = Math.acos((d * d + R1 * R1 - R2 * R2) / (2 * d * R1));
    const beta = Math.acos((d * d + R2 * R2 - R1 * R1) / (2 * d * R2));
    ctx.fillStyle = '#fbe9c6';
    ctx.beginPath();
    ctx.arc(mx, my, R1, phi + alpha, phi - alpha + Math.PI * 2, false);
    ctx.arc(mx + ox, my + oy, R2, phi + Math.PI + beta, phi + Math.PI - beta, true);
    ctx.closePath();
    ctx.fill();
    for (let i = 0; i < 6; i++) {
      const lit = (Math.sin(t * 1.7 + i * 2.2) + 1) / 2;
      const [x, y] = around(cx, cy, rr + w * (1.8 + (i % 3) * 1.2), -Math.PI * (0.05 + i * 0.12));
      glint(ctx, x, y, w * (0.2 + 0.35 * lit), 'rgba(223, 231, 255, 0.95)');
    }
  },
  gumballs(ctx, p, cx, cy, r, rr, w, t) {
    // Sweet and bubbly: glossy gumballs piled at the foot of the ring, a swirl lollipop turning at the upper right,
    // soap bubbles floating up with a rainbow sheen
    const ball = (x, y, s, colour) => {
      const g = ctx.createRadialGradient(x - s * 0.35, y - s * 0.4, s * 0.1, x, y, s);
      g.addColorStop(0, '#ffffff');
      g.addColorStop(0.25, colour);
      g.addColorStop(1, faded(colour, 1));
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = 'rgba(0, 0, 0, 0.12)';
      ctx.beginPath();
      ctx.arc(x + s * 0.1, y + s * 0.15, s * 0.9, 0.2, Math.PI - 0.2);
      ctx.fill();
    };
    const balls = [[0.62, 1.1, p.accent[0]], [0.54, 0.9, '#ffe36e'], [0.46, 1.2, p.accent[1]], [0.38, 0.95, '#ff9a5a'],
      [0.7, 0.85, '#b49aff'], [0.3, 0.8, p.accent[0]]];
    balls.forEach(([f, size, colour], i) => {
      const [x, y] = around(cx, cy, rr + w * (0.9 + (i % 2) * 0.6), Math.PI * f);
      ball(x, y + Math.sin(t * 2 + i) * w * 0.08, w * size, colour);
    });
    // The lollipop: a stick and a spiral disc, turning
    const [lx, ly] = around(cx, cy, rr + w * 2.6, -Math.PI * 0.27);
    ctx.strokeStyle = '#fff4fb';
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.3);
    ctx.beginPath();
    ctx.moveTo(lx, ly);
    ctx.lineTo(lx - w * 1.4, ly + w * 2.6);
    ctx.stroke();
    ctx.save();
    ctx.translate(lx, ly);
    ctx.rotate(t * 0.9);
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(0, 0, w * 1.6, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = Math.max(1, w * 0.36);
    ctx.beginPath();
    for (let q = 0; q <= 60; q++) {
      const a = q * 0.22;
      const d = (q / 60) * w * 1.45;
      if (q) ctx.lineTo(Math.cos(a) * d, Math.sin(a) * d);
      else ctx.moveTo(0, 0);
    }
    ctx.stroke();
    ctx.restore();
    glint(ctx, lx - w * 0.6, ly - w * 0.6, w * 0.7, 'rgba(255, 255, 255, 0.85)');
    // Soap bubbles rising on the left
    for (let i = 0; i < 4; i++) {
      const k = (t * 0.2 + i * 0.25) % 1;
      const s = w * (0.5 + (i % 3) * 0.3);
      const x = cx - rr - w * (1.2 + (i % 2) * 1.4) + Math.sin(t * 1.4 + i * 2) * w * 0.5;
      const y = cy + rr * 0.5 - k * rr * 1.7;
      const sheen = roundGradient(ctx, t + i, x, y, s);
      sheen.addColorStop(0, 'rgba(255, 95, 183, 0.8)');
      sheen.addColorStop(0.33, 'rgba(255, 227, 110, 0.8)');
      sheen.addColorStop(0.66, 'rgba(95, 240, 196, 0.8)');
      sheen.addColorStop(1, 'rgba(255, 95, 183, 0.8)');
      ctx.globalAlpha = Math.min(1, (1 - k) * 2);
      ctx.strokeStyle = sheen;
      ctx.lineWidth = Math.max(1, w * 0.09);
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.stroke();
      ctx.fillStyle = 'rgba(255, 255, 255, 0.08)';
      ctx.fill();
      glint(ctx, x - s * 0.4, y - s * 0.4, s * 0.35, 'rgba(255, 255, 255, 0.85)');
    }
    ctx.globalAlpha = 1;
  },
  nebula(ctx, p, cx, cy, r, rr, w, t) {
    // Deep space: glowing gas clouds drifting round the ring in rose, orchid and peach, a dark dust lane through
    // them, a young star cluster sparkling at the upper right
    const clouds = [[-0.8, 2.2, 3.4, 'rgba(181, 125, 255, 0.6)'], [-0.62, 3.2, 2.8, 'rgba(255, 138, 166, 0.55)'],
      [-0.92, 3.4, 2.2, 'rgba(255, 203, 154, 0.45)'], [0.18, 2.2, 3.0, 'rgba(255, 203, 154, 0.5)'], [0.34, 3.0, 2.6, 'rgba(181, 125, 255, 0.5)'],
      [0.82, 2.0, 2.6, 'rgba(255, 138, 166, 0.45)']];
    clouds.forEach(([f, out, size, colour], i) => {
      const [x, y] = around(cx, cy, rr + w * out, Math.PI * f + Math.sin(t * 0.2 + i) * 0.05);
      const s = w * size * (1 + 0.06 * Math.sin(t * 0.5 + i * 1.7));
      glint(ctx, x, y, s, colour);
      glint(ctx, x + s * 0.35, y - s * 0.2, s * 0.6, colour);
    });
    // Dust: dark wisps across the clouds
    for (let i = 0; i <= 10; i++) {
      const f = i / 10;
      const [x, y] = around(cx, cy, rr + w * (2.6 + Math.sin(f * 7 + t * 0.3) * 0.5), -Math.PI * (0.95 - f * 0.3));
      glint(ctx, x, y, w * (0.9 + 0.4 * Math.sin(f * 5)), 'rgba(10, 4, 22, 0.35)');
    }
    // A few young stars scattered in the gas
    for (let i = 0; i < 6; i++) {
      const tw = 0.5 + 0.5 * Math.sin(t * 2.4 + i * 2.1);
      const [x, y] = around(cx, cy, rr + w * (1.6 + (i % 3) * 1.1), Math.PI * (-0.95 + i * 0.36));
      glint(ctx, x, y, w * (0.25 + 0.3 * tw), 'rgba(255, 240, 230, 0.9)');
    }
    // The cluster: a handful of bright stars with fine spikes
    const [sx, sy] = around(cx, cy, rr + w * 2.6, -Math.PI * 0.22);
    const stars = [[0, 0, 1.0], [-1.1, 0.7, 0.6], [0.9, 0.9, 0.7], [0.4, -1.0, 0.5], [-0.6, -0.6, 0.45], [1.5, -0.2, 0.4]];
    stars.forEach(([dx, dy, size], i) => {
      const tw = 0.7 + 0.3 * Math.sin(t * 2.1 + i * 1.9);
      const x = sx + dx * w, y = sy + dy * w;
      glint(ctx, x, y, w * size * 1.4 * tw, 'rgba(255, 232, 220, 0.85)');
      spikesAt(ctx, x, y, w * size * 1.3 * tw, 'rgba(255, 255, 255, 0.85)', Math.max(1, w * 0.06));
    });
  },
  gears(ctx, p, cx, cy, r, rr, w, t) {
    // Clockwork: two brass gears meshing at the lower left, a riveted copper pipe up the right side with a pressure
    // gauge on it, its needle trembling, and steam puffing from a valve
    const gear = (x, y, R, teeth, turn, colour) => {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn);
      ctx.beginPath();
      for (let k = 0; k < teeth * 2; k++) {
        const a0 = (k / (teeth * 2)) * Math.PI * 2, a1 = ((k + 1) / (teeth * 2)) * Math.PI * 2;
        const d = k % 2 ? R : R * 1.22;
        ctx.lineTo(Math.cos(a0) * d, Math.sin(a0) * d);
        ctx.lineTo(Math.cos(a1) * d, Math.sin(a1) * d);
      }
      ctx.closePath();
      const g = ctx.createRadialGradient(-R * 0.4, -R * 0.4, 0, 0, 0, R * 1.3);
      g.addColorStop(0, '#f4e0a0');
      g.addColorStop(0.5, colour);
      g.addColorStop(1, '#5a3a14');
      ctx.fillStyle = g;
      ctx.fill();
      ctx.fillStyle = '#2a1a0c';
      ctx.beginPath();
      ctx.arc(0, 0, R * 0.3, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = 'rgba(60, 36, 12, 0.6)';
      ctx.lineWidth = Math.max(1, R * 0.08);
      ctx.beginPath();
      ctx.arc(0, 0, R * 0.68, 0, Math.PI * 2);
      ctx.stroke();
      for (let k = 0; k < 4; k++) {
        const a = (k * Math.PI) / 2;
        ctx.beginPath();
        ctx.moveTo(Math.cos(a) * R * 0.3, Math.sin(a) * R * 0.3);
        ctx.lineTo(Math.cos(a) * R * 0.68, Math.sin(a) * R * 0.68);
        ctx.stroke();
      }
      ctx.restore();
    };
    const [g1x, g1y] = around(cx, cy, rr + w * 1.8, Math.PI * 0.72);
    const R1 = w * 1.9, R2 = w * 1.2;
    gear(g1x, g1y, R1, 10, t * 0.5, '#d9b25a');
    const [g2x, g2y] = [g1x - R1 * 1.05, g1y - R1 * 1.55];
    gear(g2x, g2y, R2, 7, -t * 0.5 * (10 / 7) + 0.2, '#c47a4a');
    // The pipe: up the right side, bending over the top right, rivets along it
    const pipe = [];
    for (let i = 0; i <= 18; i++) pipe.push(around(cx, cy, rr + w * 1.3, Math.PI * (0.42 - i * 0.04)));
    ctx.lineCap = 'butt';
    for (const [width, colour] of [[0.95, '#5a2e16'], [0.75, '#c47a4a'], [0.22, 'rgba(255, 224, 196, 0.6)']]) {
      ctx.strokeStyle = colour;
      ctx.lineWidth = Math.max(1, w * width);
      ctx.beginPath();
      pipe.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
      ctx.stroke();
    }
    for (let i = 2; i < pipe.length; i += 4) {
      const [x, y] = pipe[i];
      ctx.fillStyle = '#eccb76';
      ctx.beginPath();
      ctx.arc(x, y, w * 0.2, 0, Math.PI * 2);
      ctx.fill();
    }
    // The gauge on the pipe
    const [gx, gy] = around(cx, cy, rr + w * 2.9, -Math.PI * 0.06);
    ctx.fillStyle = '#7c4426';
    ctx.beginPath();
    ctx.arc(gx, gy, w * 1.75, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#d9b25a';
    ctx.beginPath();
    ctx.arc(gx, gy, w * 1.55, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#fbf0d8';
    ctx.beginPath();
    ctx.arc(gx, gy, w * 1.35, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#3a2410';
    ctx.lineWidth = Math.max(1, w * 0.07);
    ctx.beginPath();
    for (let k = 0; k <= 8; k++) {
      const a = Math.PI * (0.75 + k * 0.1875);
      ctx.moveTo(gx + Math.cos(a) * w * 1.0, gy + Math.sin(a) * w * 1.0);
      ctx.lineTo(gx + Math.cos(a) * w * 1.25, gy + Math.sin(a) * w * 1.25);
    }
    ctx.stroke();
    const needle = Math.PI * 1.6 + Math.sin(t * 1.3) * 0.25 + Math.sin(t * 9) * 0.04;
    ctx.strokeStyle = '#c8324f';
    ctx.lineWidth = Math.max(1, w * 0.12);
    ctx.beginPath();
    ctx.moveTo(gx, gy);
    ctx.lineTo(gx + Math.cos(needle) * w * 1.1, gy + Math.sin(needle) * w * 1.1);
    ctx.stroke();
    // Steam from the pipe's top end
    const [vx, vy] = pipe[pipe.length - 1];
    for (let i = 0; i < 4; i++) {
      const k = (t * 0.5 + i * 0.25) % 1;
      glint(ctx, vx - k * w * 1.5 + Math.sin(t * 2 + i) * w * 0.3, vy - k * w * 3, w * (0.6 + k * 1.2), `rgba(240, 235, 225, ${(0.45 * (1 - k)).toFixed(3)})`);
    }
  },
  curtains(ctx, p, cx, cy, r, rr, w, t) {
    // A royal stage: crimson velvet curtains drawn back to both sides of the ring, a gold-fringed valance swagged
    // over the top, gold tassels, a warm spotlight glow behind
    glint(ctx, cx, cy - rr * 0.2, rr + w * 2, 'rgba(244, 214, 140, 0.18)');
    const top = cy - rr - w * 1.6;
    const curtain = (side) => {
      const outer = cx + side * (rr + w * 3.2);
      const inner = cx + side * (rr + w * 0.6);
      const tie = cy + rr * 0.25;
      const g = ctx.createLinearGradient(outer, 0, inner, 0);
      g.addColorStop(0, 'rgba(90, 14, 30, 0)');
      g.addColorStop(0.3, 'rgba(110, 18, 36, 0.95)');
      g.addColorStop(0.65, p.accent[0]);
      g.addColorStop(1, '#7e1a2e');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.moveTo(outer, top);
      ctx.lineTo(cx + side * (rr * 0.35), top);
      ctx.quadraticCurveTo(inner, cy - rr * 0.4, cx + side * (rr + w * 1.1), tie);
      ctx.quadraticCurveTo(cx + side * (rr + w * 0.8), cy + rr * 0.75, cx + side * (rr + w * 1.5), cy + rr + w * 0.5);
      // A hem in soft folds out to the side
      for (let k = 1; k <= 3; k++) {
        const x = cx + side * (rr + w * (1.5 + k * 0.55));
        ctx.quadraticCurveTo(x - side * w * 0.28, cy + rr + w * (0.5 + (k % 2 ? 0.35 : -0.08)), x, cy + rr + w * 0.5);
      }
      ctx.lineTo(outer, cy + rr + w * 0.2);
      ctx.closePath();
      ctx.fill();
      // Gold trim down the curtain's inner edge
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.moveTo(cx + side * (rr * 0.35), top);
      ctx.quadraticCurveTo(inner, cy - rr * 0.4, cx + side * (rr + w * 1.1), tie);
      ctx.quadraticCurveTo(cx + side * (rr + w * 0.8), cy + rr * 0.75, cx + side * (rr + w * 1.5), cy + rr + w * 0.5);
      ctx.stroke();
      // Folds
      ctx.strokeStyle = 'rgba(40, 4, 12, 0.45)';
      ctx.lineWidth = Math.max(1, w * 0.14);
      for (let k = 1; k <= 2; k++) {
        const x = outer - side * k * w * 0.8;
        ctx.beginPath();
        ctx.moveTo(x, top + w * 0.9);
        ctx.quadraticCurveTo(x - side * w * 0.45, tie, x + side * w * 0.15, cy + rr + w * 0.4);
        ctx.stroke();
      }
      // The tassel at the tie-back
      const [tx, ty] = [cx + side * (rr + w * 1.2), tie];
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.arc(tx, ty, w * 0.34, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, w * 0.07);
      ctx.beginPath();
      for (let k = -2; k <= 2; k++) {
        ctx.moveTo(tx, ty + w * 0.25);
        ctx.lineTo(tx + k * w * 0.11 + Math.sin(t * 1.5 + k) * w * 0.04, ty + w * 1.0);
      }
      ctx.stroke();
    };
    curtain(-1);
    curtain(1);
    // The valance: swags of velvet across the top with gold fringe
    const swags = 3;
    const left = cx - rr - w * 2.9, right = cx + rr + w * 2.9;
    // The gold rod the valance hangs from
    ctx.strokeStyle = p.accent[1];
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.22);
    ctx.beginPath();
    ctx.moveTo(left - w * 0.3, top - w * 0.55);
    ctx.lineTo(right + w * 0.3, top - w * 0.55);
    ctx.stroke();
    for (const x of [left - w * 0.3, right + w * 0.3]) {
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.arc(x, top - w * 0.55, w * 0.28, 0, Math.PI * 2);
      ctx.fill();
    }
    const span = (right - left) / swags;
    for (let k = 0; k < swags; k++) {
      const x0 = left + k * span, x1 = x0 + span;
      ctx.fillStyle = '#9a2238';
      ctx.beginPath();
      ctx.moveTo(x0, top - w * 0.5);
      ctx.lineTo(x1, top - w * 0.5);
      ctx.lineTo(x1, top + w * 0.1);
      ctx.quadraticCurveTo((x0 + x1) / 2, top + w * 1.5, x0, top + w * 0.1);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = p.accent[1];
      ctx.lineWidth = Math.max(1, w * 0.13);
      ctx.beginPath();
      ctx.moveTo(x1, top + w * 0.1);
      ctx.quadraticCurveTo((x0 + x1) / 2, top + w * 1.5, x0, top + w * 0.1);
      ctx.stroke();
      // Fringe hanging from it
      ctx.lineWidth = Math.max(1, w * 0.06);
      ctx.beginPath();
      for (let q = 1; q < 10; q++) {
        const f = q / 10;
        const x = x0 + (x1 - x0) * f;
        const y = top + w * 0.1 + (1 - (2 * f - 1) * (2 * f - 1)) * w * 0.7;
        ctx.moveTo(x, y);
        ctx.lineTo(x, y + w * 0.38);
      }
      ctx.stroke();
    }
  },
  mirrorball(ctx, p, cx, cy, r, rr, w, t) {
    // Seventies night: a mirror ball hanging over the ring, turning, its facets flashing and spots of light sweeping
    // round; groovy stripes in tangerine, mustard and teal curving under the ring
    const stripes = [p.accent[0], '#ffcf4a', p.accent[1]];
    stripes.forEach((colour, k) => {
      ctx.strokeStyle = colour;
      ctx.lineWidth = Math.max(1, w * 0.42);
      ctx.lineCap = 'round';
      ctx.beginPath();
      ctx.arc(cx, cy, rr + w * (1.0 + k * 0.55), Math.PI * 0.12, Math.PI * 0.88);
      ctx.stroke();
    });
    // The ball on its string
    const [bx, by] = [cx, cy - rr - w * 3.4];
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.5)';
    ctx.lineWidth = Math.max(1, w * 0.06);
    ctx.beginPath();
    ctx.moveTo(bx, by - w * 3.6);
    ctx.lineTo(bx, by - w * 2.2);
    ctx.stroke();
    const R = w * 2.2;
    ctx.save();
    ctx.beginPath();
    ctx.arc(bx, by, R, 0, Math.PI * 2);
    ctx.clip();
    ctx.fillStyle = '#5a6a78';
    ctx.fillRect(bx - R, by - R, R * 2, R * 2);
    const rows = 6, cols = 8;
    for (let j = 0; j < rows; j++) {
      const lat = -Math.PI / 2 + ((j + 0.5) / rows) * Math.PI;
      const y = by + Math.sin(lat) * R;
      const ring = Math.cos(lat) * R;
      for (let i = 0; i < cols; i++) {
        const lon = (i / cols) * Math.PI * 2 + t * 0.8;
        const x = bx + Math.sin(lon) * ring;
        if (Math.cos(lon) < 0) continue;
        const lit = (Math.sin(lon * 3 + j * 1.7 + t * 2) + 1) / 2;
        ctx.fillStyle = `rgba(${Math.round(190 + 65 * lit)}, ${Math.round(200 + 55 * lit)}, ${Math.round(210 + 45 * lit)}, 1)`;
        const fw = Math.max(1, ring * 0.32 * Math.cos(lon)), fh = R * 0.3;
        ctx.fillRect(x - fw / 2, y - fh / 2, fw, fh);
      }
    }
    ctx.restore();
    const flash = (Math.sin(t * 3) + 1) / 2;
    glint(ctx, bx - R * 0.35, by - R * 0.35, w * (0.6 + 0.8 * flash));
    spikesAt(ctx, bx - R * 0.35, by - R * 0.35, w * 1.2 * flash, 'rgba(255, 255, 255, 0.9)', Math.max(1, w * 0.07));
    // Spots of light thrown round the ring, sweeping
    for (let i = 0; i < 8; i++) {
      const a = t * 0.6 + (i / 8) * Math.PI * 2;
      const [x, y] = around(cx, cy, rr + w * (2.3 + (i % 3) * 0.8), a);
      if (y > cy + rr * 0.3) continue;
      glint(ctx, x, y, w * 0.45, i % 2 ? 'rgba(79, 224, 207, 0.85)' : 'rgba(255, 207, 74, 0.85)');
    }
  },
  storm(ctx, p, cx, cy, r, rr, w, t) {
    // A storm rolling in: heavy clouds over the ring lit from within, a forked violet bolt striking down the right
    // side now and then, rain slanting past on the left
    const flash = Math.max(0, Math.sin(t * 0.9) - 0.82) / 0.18;
    // Puffs close enough to run together: a lower row along the ring and a higher row billowing above it
    const puffs = [];
    for (let i = 0; i <= 11; i++) {
      const f = i / 11;
      const swell = Math.sin(f * Math.PI);
      puffs.push([-0.97 + f * 0.94, 1.5 + swell * 0.6, 1.3 + swell * 0.7]);
    }
    for (let i = 0; i <= 6; i++) {
      const f = i / 6;
      const swell = Math.sin(f * Math.PI);
      puffs.push([-0.82 + f * 0.64, 2.6 + swell * 1.0, 1.4 + swell * 0.9]);
    }
    // One cloud bank: all the puffs in a single shape, shaded from a lit top to a dark belly
    const shapes = puffs.map(([f, out, size], i) => {
      const [x, y] = around(cx, cy, rr + w * out, Math.PI * f + Math.sin(t * 0.3 + i) * 0.02);
      return [x, y, w * size];
    });
    const cloudTop = cy - rr - w * 5.6, cloudBottom = cy - rr * 0.1;
    const body = ctx.createLinearGradient(0, cloudTop, 0, cloudBottom);
    body.addColorStop(0, flash > 0 ? `rgba(200, 190, 255, ${(0.85 + 0.15 * flash).toFixed(3)})` : '#5a5488');
    body.addColorStop(0.5, '#34305a');
    body.addColorStop(1, '#1c1a34');
    ctx.fillStyle = body;
    ctx.beginPath();
    shapes.forEach(([x, y, s2]) => {
      ctx.moveTo(x + s2, y);
      ctx.arc(x, y, s2, 0, Math.PI * 2);
    });
    ctx.fill();
    // Soft light along the tops of the puffs
    shapes.forEach(([x, y, s2], i) => {
      ctx.strokeStyle = `rgba(185, 168, 255, ${(0.25 + 0.4 * flash).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.arc(x, y, s2 * 0.96, Math.PI * 1.15, Math.PI * 1.85);
      ctx.stroke();
    });
    // The glow inside the clouds, pulsing
    const [ix, iy] = around(cx, cy, rr + w * 2.8, -Math.PI * 0.55);
    glint(ctx, ix, iy, w * (1.8 + 2 * flash), `rgba(141, 107, 255, ${(0.35 + 0.5 * flash).toFixed(3)})`);
    // The bolt, when it strikes
    if (flash > 0) {
      const pts = [[0, 0], [-0.6, 1.4], [0.5, 2.2], [-0.3, 3.6], [0.6, 4.4], [0.1, 5.8]];
      const [bx, by] = around(cx, cy, rr + w * 2.2, -Math.PI * 0.12);
      ctx.strokeStyle = `rgba(238, 240, 255, ${flash.toFixed(3)})`;
      ctx.shadowColor = p.accent[0];
      ctx.shadowBlur = w * 1.5;
      ctx.lineWidth = Math.max(1, w * 0.22);
      ctx.lineJoin = 'round';
      ctx.beginPath();
      pts.forEach(([dx, dy], i) => (i ? ctx.lineTo(bx + dx * w, by + dy * w) : ctx.moveTo(bx + dx * w, by + dy * w)));
      ctx.moveTo(bx + 0.5 * w, by + 2.2 * w);
      ctx.lineTo(bx + 1.5 * w, by + 3.0 * w);
      ctx.lineTo(bx + 1.3 * w, by + 3.8 * w);
      ctx.stroke();
      ctx.shadowBlur = 0;
    }
    // Rain, slanting, on the left and under the clouds
    ctx.strokeStyle = 'rgba(127, 182, 255, 0.45)';
    ctx.lineWidth = Math.max(1, w * 0.07);
    ctx.beginPath();
    for (let i = 0; i < 16; i++) {
      const k = (t * 1.6 + i * 0.137) % 1;
      const x = cx - rr - w * (0.8 + (i % 4) * 1.1) + k * w * 1.2;
      const y = cy - rr * 0.5 + (i % 5) * w * 0.4 + k * rr * 1.3;
      ctx.moveTo(x, y);
      ctx.lineTo(x + w * 0.35, y + w * 1.0);
    }
    ctx.stroke();
  },
  chrome(ctx, p, cx, cy, r, rr, w, t) {
    // Y2K chrome: liquid silver blobs welling out of the ring and wobbling, a holographic sheen of lilac and aqua
    // running over them, four-pointed sparkles
    const chromeFill = (x0, y0, x1, y1) => {
      const g = ctx.createLinearGradient(x0, y0, x1, y1);
      g.addColorStop(0, '#ffffff');
      g.addColorStop(0.25, '#c8d2ff');
      g.addColorStop(0.45, '#4a4f66');
      g.addColorStop(0.6, '#eddcff');
      g.addColorStop(0.8, '#8ef3e8');
      g.addColorStop(1, '#ffffff');
      return g;
    };
    // Bulges welling up out of the ring's upper edge
    for (const [a, size, phase] of [[-Math.PI * 0.72, 1.5, 0], [-Math.PI * 0.2, 1.1, 2]]) {
      const [bx, by] = around(cx, cy, rr + w * 0.3, a);
      const s2 = w * size * (1 + 0.08 * Math.sin(t * 1.6 + phase));
      ctx.fillStyle = chromeFill(bx - s2, by - s2, bx + s2, by + s2);
      ctx.beginPath();
      ctx.arc(bx, by, s2, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = 'rgba(255, 255, 255, 0.85)';
      ctx.beginPath();
      oval(ctx, bx - s2 * 0.35, by - s2 * 0.42, s2 * 0.28, s2 * 0.13, -0.6);
      ctx.fill();
    }
    // Drips running down from the ring's lower edge, stretching and gathering
    for (const [a, len, phase] of [[Math.PI * 0.28, 1.5, 0], [Math.PI * 0.68, 1.7, 1.7], [Math.PI * 0.84, 1.1, 3.1]]) {
      const [bx, by] = around(cx, cy, rr + w * 0.35, a);
      const stretch = len * (0.8 + 0.2 * Math.sin(t * 1.2 + phase));
      const bulb = w * 0.62;
      const tipY = by + w * stretch;
      ctx.fillStyle = chromeFill(bx - bulb, by, bx + bulb, tipY + bulb);
      ctx.beginPath();
      ctx.moveTo(bx - w * 0.55, by - w * 0.2);
      ctx.quadraticCurveTo(bx - w * 0.2, by + w * stretch * 0.5, bx - bulb, tipY);
      ctx.arc(bx, tipY, bulb, Math.PI, 0, true);
      ctx.quadraticCurveTo(bx + w * 0.2, by + w * stretch * 0.5, bx + w * 0.55, by - w * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = 'rgba(255, 255, 255, 0.8)';
      ctx.beginPath();
      oval(ctx, bx - bulb * 0.35, tipY - bulb * 0.2, bulb * 0.18, bulb * 0.35, 0.3);
      ctx.fill();
    }
    // A thin holographic line round the ring's outside
    const holo = roundGradient(ctx, t * 0.8, cx, cy, rr);
    holo.addColorStop(0, '#b48cff');
    holo.addColorStop(0.33, '#8ef3e8');
    holo.addColorStop(0.66, '#ffd6f5');
    holo.addColorStop(1, '#b48cff');
    ctx.strokeStyle = holo;
    ctx.lineWidth = Math.max(1, w * 0.14);
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 0.75, 0, Math.PI * 2);
    ctx.stroke();
    // Four-pointed sparkles
    for (let i = 0; i < 4; i++) {
      const tw = Math.max(0, Math.sin(t * 1.8 + i * 1.6));
      if (tw < 0.1) continue;
      const [x, y] = around(cx, cy, rr + w * (2.2 + (i % 2) * 1.2), Math.PI * (-0.45 + i * 0.5));
      star(ctx, x, y, w * 1.1 * tw, w * 0.18 * tw, 4);
      ctx.fillStyle = '#ffffff';
      ctx.fill();
      glint(ctx, x, y, w * 0.8 * tw, 'rgba(200, 210, 255, 0.7)');
    }
  },
  lagoon(ctx, p, cx, cy, r, rr, w, t) {
    // High noon at the sea: a dazzling sun at the upper right, palm fronds reaching in from the upper left,
    // turquoise waves lapping round the ring's foot with white foam
    const [sx, sy] = around(cx, cy, rr + w * 2.3, -Math.PI * 0.25);
    glint(ctx, sx, sy, w * 3.2, 'rgba(255, 227, 166, 0.5)');
    // Soft rays turning slowly round the sun
    ctx.save();
    ctx.translate(sx, sy);
    ctx.rotate(t * 0.15);
    ctx.fillStyle = 'rgba(255, 236, 180, 0.4)';
    for (let k = 0; k < 12; k++) {
      const a = (k / 12) * Math.PI * 2;
      const len = w * (2.0 + (k % 2) * 0.7);
      ctx.beginPath();
      ctx.moveTo(Math.cos(a - 0.09) * w * 1.15, Math.sin(a - 0.09) * w * 1.15);
      ctx.lineTo(Math.cos(a) * len, Math.sin(a) * len);
      ctx.lineTo(Math.cos(a + 0.09) * w * 1.15, Math.sin(a + 0.09) * w * 1.15);
      ctx.closePath();
      ctx.fill();
    }
    ctx.restore();
    const disc = ctx.createRadialGradient(sx - w * 0.3, sy - w * 0.3, 0, sx, sy, w * 1.15);
    disc.addColorStop(0, '#ffffff');
    disc.addColorStop(1, '#ffe3a6');
    ctx.fillStyle = disc;
    ctx.beginPath();
    ctx.arc(sx, sy, w * 1.15, 0, Math.PI * 2);
    ctx.fill();
    // A palm at the left: a curved ringed trunk rising beside the ring, a crown of drooping fronds swaying
    const baseX = cx - rr - w * 2.6, baseY = cy + rr * 0.55;
    const topX = cx - rr - w * 0.9, topY = cy - rr * 0.62;
    const ctlX = cx - rr - w * 3.4, ctlY = cy - rr * 0.1;
    ctx.lineCap = 'round';
    ctx.strokeStyle = '#8a6a3a';
    // The trunk, tapering up
    for (let i = 0; i < 10; i++) {
      const f0 = i / 10, f1 = (i + 1) / 10;
      const ax = (1 - f0) * (1 - f0) * baseX + 2 * (1 - f0) * f0 * ctlX + f0 * f0 * topX;
      const ay = (1 - f0) * (1 - f0) * baseY + 2 * (1 - f0) * f0 * ctlY + f0 * f0 * topY;
      const bx2 = (1 - f1) * (1 - f1) * baseX + 2 * (1 - f1) * f1 * ctlX + f1 * f1 * topX;
      const by2 = (1 - f1) * (1 - f1) * baseY + 2 * (1 - f1) * f1 * ctlY + f1 * f1 * topY;
      ctx.lineWidth = Math.max(1, w * (0.75 - f0 * 0.35));
      ctx.beginPath();
      ctx.moveTo(ax, ay);
      ctx.lineTo(bx2, by2);
      ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(60, 40, 20, 0.6)';
    ctx.lineWidth = Math.max(1, w * 0.08);
    ctx.beginPath();
    for (let i = 1; i < 9; i++) {
      const f = i / 9;
      const x = (1 - f) * (1 - f) * baseX + 2 * (1 - f) * f * ctlX + f * f * topX;
      const y = (1 - f) * (1 - f) * baseY + 2 * (1 - f) * f * ctlY + f * f * topY;
      ctx.moveTo(x - w * 0.26, y);
      ctx.lineTo(x + w * 0.26, y - w * 0.08);
    }
    ctx.stroke();
    const sway = Math.sin(t * 1.1) * 0.06;
    // Fronds: a drooping spine each, with pointed leaflets along both sides, lit on top and shaded below
    const leaflet = (x, y, a, len, colour) => {
      const wid = len * 0.2;
      const tx = x + Math.cos(a) * len, ty = y + Math.sin(a) * len;
      const nx = -Math.sin(a) * wid, ny = Math.cos(a) * wid;
      const mx = x + Math.cos(a) * len * 0.45, my = y + Math.sin(a) * len * 0.45;
      ctx.fillStyle = colour;
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.quadraticCurveTo(mx + nx, my + ny, tx, ty);
      ctx.quadraticCurveTo(mx - nx, my - ny, x, y);
      ctx.fill();
    };
    const fronds = [[-2.75, 4.0], [-2.1, 4.4], [-1.45, 3.9], [-0.8, 4.3], [-0.1, 3.6]];
    // The back ones first, darker, then the front ones
    [1, 3, 0, 2, 4].forEach((k) => {
      const [a, len] = fronds[k];
      const dir = a + sway * (k % 2 ? 1 : -1);
      const L = w * len;
      const ex = topX + Math.cos(dir) * L, ey = topY + Math.sin(dir) * L + L * 0.55;
      const mx = topX + Math.cos(dir) * L * 0.55, my = topY + Math.sin(dir) * L * 0.55 - L * 0.18;
      const back = k % 2 === 1;
      for (let i = 1; i <= 14; i++) {
        const f = i / 15;
        const x = (1 - f) * (1 - f) * topX + 2 * (1 - f) * f * mx + f * f * ex;
        const y = (1 - f) * (1 - f) * topY + 2 * (1 - f) * f * my + f * f * ey;
        const tx = 2 * (1 - f) * (mx - topX) + 2 * f * (ex - mx), ty = 2 * (1 - f) * (my - topY) + 2 * f * (ey - my);
        const along = Math.atan2(ty, tx);
        const len2 = w * (1.5 * Math.sin(Math.PI * Math.min(1, f * 1.15)) + 0.35);
        // Leaflets lean toward the tip and hang down a little
        const down = Math.cos(along) > 0 ? 0.35 : -0.35;
        leaflet(x, y, along - 0.75 + down * 0.4, len2, back ? '#24622e' : '#2f7a3a');
        leaflet(x, y, along + 0.75 + down * 0.4, len2, back ? '#2f7a3a' : '#4fb562');
      }
      ctx.strokeStyle = back ? '#1e4a24' : '#2a6a30';
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.moveTo(topX, topY);
      ctx.quadraticCurveTo(mx, my, ex, ey);
      ctx.stroke();
    });
    // Coconuts under the crown
    ctx.fillStyle = '#6a4a22';
    for (const [dx, dy] of [[-0.3, 0.35], [0.25, 0.4], [0, 0.65]]) {
      ctx.beginPath();
      ctx.arc(topX + dx * w, topY + dy * w, w * 0.3, 0, Math.PI * 2);
      ctx.fill();
    }
    // The lagoon across the ring's foot: turquoise water with a moving wave line, foam on it, sun glitter, its ends
    // tapering away; a little mound of white sand under the palm
    const seaTop = cy + rr * 0.62, seaBottom = cy + rr + w * 1.2;
    const sx0 = cx - rr - w * 4, sx1 = cx + rr + w * 4;
    // How far up the water reaches at x: full in the middle, easing smoothly down to nothing at both ends
    const reach = (x) => {
      const f = Math.max(0, Math.min(1, (x - sx0) / (w * 4.5), (sx1 - x) / (w * 4.5)));
      return f * f * (3 - 2 * f);
    };
    const crest = (x, k) => {
      const y = seaTop + k * w * 0.75 + Math.sin(x / w * (0.9 - k * 0.2) + t * (1.6 + k * 0.5) + k * 2.1) * w * 0.2;
      return seaBottom - (seaBottom - y) * reach(x);
    };
    ctx.save();
    ctx.beginPath();
    ctx.rect(sx0 - w, seaTop - w * 3, sx1 - sx0 + w * 2, seaBottom - seaTop + w * 6);
    ctx.arc(cx, cy, rr + w * 0.5, 0, Math.PI * 2, true);
    ctx.clip();
    // Two waves: the far one pale turquoise, the near one deeper, each with foam riding its crest
    for (const [k, top, mid] of [[0, 'rgba(95, 225, 214, 0.75)', 'rgba(31, 181, 232, 0.5)'], [1, 'rgba(31, 181, 232, 0.9)', 'rgba(11, 106, 166, 0.55)']]) {
      const sea = ctx.createLinearGradient(0, seaTop + k * w * 0.6, 0, seaBottom);
      sea.addColorStop(0, top);
      sea.addColorStop(0.6, mid);
      sea.addColorStop(1, 'rgba(11, 106, 166, 0)');
      ctx.fillStyle = sea;
      ctx.beginPath();
      ctx.moveTo(sx0, seaBottom);
      for (let x = sx0; x <= sx1 + 0.01; x += w * 0.2) ctx.lineTo(x, crest(x, k));
      ctx.lineTo(sx1, seaBottom);
      ctx.closePath();
      ctx.fill();
      ctx.strokeStyle = `rgba(255, 255, 255, ${k ? 0.75 : 0.9})`;
      ctx.lineCap = 'round';
      ctx.lineWidth = Math.max(1, w * (k ? 0.14 : 0.18));
      ctx.beginPath();
      let on = false;
      for (let x = sx0 + w * 2.5; x <= sx1 - w * 2.5; x += w * 0.2) {
        if (reach(x) < 0.5) {
          on = false;
          continue;
        }
        const y = crest(x, k);
        if (!on) {
          ctx.moveTo(x, y);
          on = true;
        } else ctx.lineTo(x, y);
      }
      ctx.stroke();
    }
    for (let i = 0; i < 5; i++) {
      const lit = Math.max(0, Math.sin(t * 2.6 + i * 1.9));
      const x = cx + rr * 0.15 + i * w * 1.1;
      glint(ctx, x, crest(x, 1) + w * 0.45, w * 0.5 * lit, 'rgba(255, 255, 255, 0.95)');
    }
    ctx.restore();
    const sand = ctx.createLinearGradient(0, baseY - w * 0.4, 0, baseY + w * 0.6);
    sand.addColorStop(0, '#fff0d0');
    sand.addColorStop(1, '#e0b878');
    ctx.fillStyle = sand;
    ctx.beginPath();
    ctx.moveTo(baseX - w * 1.8, baseY + w * 0.6);
    ctx.quadraticCurveTo(baseX - w * 0.4, baseY - w * 0.6, baseX + w * 1.6, baseY + w * 0.6);
    ctx.closePath();
    ctx.fill();
  },
  rosewindow(ctx, p, cx, cy, r, rr, w, t) {
    // A rose window: the ring at its heart, pointed panes of ruby, sapphire and emerald glass leaded round it, the
    // light through them passing slowly from pane to pane, a band of stone tracery holding them
    const n = 12;
    const inner = rr + w * 0.5, outer = rr + w * 1.6;
    const glass = [p.accent[1], p.accent[0], '#3fcf8e', p.accent[0]];
    const lead = '#1a1620';
    // Stone behind the glass, so the spaces between the panes are tracery, not night
    const stone = ctx.createRadialGradient(cx, cy, inner, cx, cy, outer + w * 1.1);
    stone.addColorStop(0, '#3a3442');
    stone.addColorStop(1, '#24202c');
    ctx.fillStyle = stone;
    ctx.beginPath();
    ctx.arc(cx, cy, outer + w * 1.1, 0, Math.PI * 2);
    ctx.arc(cx, cy, inner, 0, Math.PI * 2, true);
    ctx.fill();
    for (let i = 0; i < n; i++) {
      const a0 = (i / n) * Math.PI * 2 - Math.PI / 2, a1 = ((i + 1) / n) * Math.PI * 2 - Math.PI / 2;
      const mid = (a0 + a1) / 2;
      const pane = () => {
        ctx.beginPath();
        const [ax, ay] = around(cx, cy, inner, a0);
        ctx.moveTo(ax, ay);
        const [bx, by] = around(cx, cy, outer, a0);
        ctx.lineTo(bx, by);
        const [c1x, c1y] = around(cx, cy, outer + w * 0.55, a0 + (mid - a0) * 0.35);
        const [tx, ty] = around(cx, cy, outer + w * 0.9, mid);
        ctx.quadraticCurveTo(c1x, c1y, tx, ty);
        const [c2x, c2y] = around(cx, cy, outer + w * 0.55, a1 - (a1 - mid) * 0.35);
        const [dx, dy] = around(cx, cy, outer, a1);
        ctx.quadraticCurveTo(c2x, c2y, dx, dy);
        const [ex, ey] = around(cx, cy, inner, a1);
        ctx.lineTo(ex, ey);
        ctx.arc(cx, cy, inner, a1, a0, true);
        ctx.closePath();
      };
      const glow = 0.6 + 0.4 * Math.max(0, Math.sin(t * 0.8 - i * 0.52));
      const [gx, gy] = around(cx, cy, (inner + outer) / 2, mid);
      const g = ctx.createRadialGradient(gx, gy, 0, gx, gy, w * 1.4);
      g.addColorStop(0, faded('#ffffff', 0.16 * glow));
      g.addColorStop(0.35, glass[i % glass.length]);
      g.addColorStop(1, glass[i % glass.length]);
      ctx.globalAlpha = 0.55 + 0.45 * glow;
      ctx.fillStyle = g;
      pane();
      ctx.fill();
      ctx.globalAlpha = 1;
      ctx.strokeStyle = lead;
      ctx.lineWidth = Math.max(1, w * 0.16);
      ctx.lineJoin = 'round';
      pane();
      ctx.stroke();
      // A cross bar of lead in each pane
      const [qx, qy] = around(cx, cy, (inner + outer) / 2 + w * 0.1, a0);
      const [zx, zy] = around(cx, cy, (inner + outer) / 2 + w * 0.1, a1);
      ctx.lineWidth = Math.max(1, w * 0.09);
      ctx.beginPath();
      ctx.moveTo(qx, qy);
      ctx.quadraticCurveTo(gx, gy + 0, zx, zy);
      ctx.stroke();
    }
    // Little round lights of gold glass between the panes' tips
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2 - Math.PI / 2;
      const [ox, oy] = around(cx, cy, outer + w * 0.55, a);
      const lit = 0.7 + 0.3 * Math.max(0, Math.sin(t * 0.8 - i * 0.52 + 0.26));
      ctx.fillStyle = faded('#e7c05a', lit);
      ctx.beginPath();
      ctx.arc(ox, oy, w * 0.27, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = lead;
      ctx.lineWidth = Math.max(1, w * 0.08);
      ctx.stroke();
    }
    // The stone ring round it, with a worn highlight
    ctx.strokeStyle = '#6a6272';
    ctx.lineWidth = Math.max(1, w * 0.28);
    ctx.beginPath();
    ctx.arc(cx, cy, outer + w * 1.1, 0, Math.PI * 2);
    ctx.stroke();
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.18)';
    ctx.lineWidth = Math.max(1, w * 0.06);
    ctx.beginPath();
    ctx.arc(cx, cy, outer + w * 1.0, Math.PI * 1.05, Math.PI * 1.75);
    ctx.stroke();
    // Dust in the coloured light, glinting as it drifts
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.12 + i * 0.17) % 1;
      const [x, y] = around(cx, cy, outer + w * (1.6 + (i % 2) * 0.6), Math.PI * (-0.9 + i * 0.32) + k * 0.3);
      glint(ctx, x, y, w * 0.3, faded(glass[i % glass.length], 0.8 * (1 - k)));
    }
  },
  cabin(ctx, p, cx, cy, r, rr, w, t) {
    // A snowy night: a log cabin at the lower right with a warm window and plaid curtains, smoke from its chimney,
    // a snow-laden fir at the left, snow falling
    const [bx, by] = around(cx, cy, rr + w * 3.0, Math.PI * 0.18);
    const W = w * 4.4, H = w * 2.8;
    // Logs
    ctx.fillStyle = '#5a3420';
    ctx.fillRect(bx - W / 2, by - H, W, H);
    ctx.strokeStyle = 'rgba(30, 14, 6, 0.6)';
    ctx.lineWidth = Math.max(1, w * 0.07);
    ctx.beginPath();
    for (let k = 1; k < 5; k++) {
      ctx.moveTo(bx - W / 2, by - H + (k * H) / 5);
      ctx.lineTo(bx + W / 2, by - H + (k * H) / 5);
    }
    ctx.stroke();
    // The window, glowing, with its curtains
    const flick = 0.85 + 0.15 * Math.sin(t * 5) * Math.sin(t * 2.3);
    glint(ctx, bx, by - H * 0.5, w * 2.2 * flick, 'rgba(255, 200, 116, 0.55)');
    ctx.fillStyle = '#ffd08a';
    ctx.fillRect(bx - w * 0.9, by - H * 0.78, w * 1.8, w * 1.4);
    ctx.fillStyle = p.accent[0];
    ctx.fillRect(bx - w * 0.9, by - H * 0.78, w * 0.45, w * 1.4);
    ctx.fillRect(bx + w * 0.45, by - H * 0.78, w * 0.45, w * 1.4);
    ctx.strokeStyle = 'rgba(255, 240, 220, 0.6)';
    ctx.lineWidth = Math.max(1, w * 0.05);
    ctx.beginPath();
    for (const x of [bx - w * 0.68, bx + w * 0.6]) {
      ctx.moveTo(x, by - H * 0.78);
      ctx.lineTo(x, by - H * 0.78 + w * 1.4);
    }
    ctx.stroke();
    // The roof under snow, the chimney
    ctx.fillStyle = '#3a2418';
    ctx.fillRect(bx + W * 0.18, by - H - w * 2.0, w * 0.6, w * 1.5);
    ctx.fillStyle = '#4a2c1c';
    ctx.beginPath();
    ctx.moveTo(bx - W / 2 - w * 0.4, by - H);
    ctx.lineTo(bx, by - H - w * 1.9);
    ctx.lineTo(bx + W / 2 + w * 0.4, by - H);
    ctx.closePath();
    ctx.fill();
    ctx.fillStyle = '#f4f7ff';
    ctx.beginPath();
    ctx.moveTo(bx - W / 2 - w * 0.5, by - H + w * 0.1);
    ctx.lineTo(bx, by - H - w * 2.15);
    ctx.lineTo(bx + W / 2 + w * 0.5, by - H + w * 0.1);
    ctx.quadraticCurveTo(bx + W * 0.25, by - H - w * 0.6, bx, by - H - w * 1.4);
    ctx.quadraticCurveTo(bx - W * 0.25, by - H - w * 0.6, bx - W / 2 - w * 0.5, by - H + w * 0.1);
    ctx.fill();
    // Icicles along the eaves
    ctx.fillStyle = 'rgba(230, 240, 255, 0.9)';
    for (let k = 0; k < 7; k++) {
      const x = bx - W / 2 + (k + 0.5) * (W / 7);
      const len = w * (0.25 + 0.2 * Math.abs(Math.sin(k * 2.3)));
      ctx.beginPath();
      ctx.moveTo(x - w * 0.09, by - H + w * 0.05);
      ctx.lineTo(x + w * 0.09, by - H + w * 0.05);
      ctx.lineTo(x, by - H + w * 0.05 + len);
      ctx.closePath();
      ctx.fill();
    }
    // Smoke from the chimney
    for (let i = 0; i < 4; i++) {
      const k = (t * 0.35 + i * 0.25) % 1;
      glint(ctx, bx + W * 0.32 + Math.sin(t + i) * w * 0.4 + k * w, by - H - w * 2.2 - k * w * 3, w * (0.5 + k), `rgba(230, 230, 240, ${(0.4 * (1 - k)).toFixed(3)})`);
    }
    // A fir with snow on its boughs, at the left
    const [fx, fy] = around(cx, cy, rr + w * 2.4, Math.PI * 0.8);
    for (let k = 0; k < 4; k++) {
      const top = fy - w * 6.6 + k * w * 1.4;
      const half = w * (0.9 + k * 0.6);
      ctx.fillStyle = '#1f5a38';
      ctx.beginPath();
      ctx.moveTo(fx, top);
      ctx.lineTo(fx + half, top + w * 2.1);
      ctx.lineTo(fx - half, top + w * 2.1);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = '#f4f7ff';
      ctx.beginPath();
      ctx.moveTo(fx, top);
      ctx.lineTo(fx + half * 0.55, top + w * 1.1);
      ctx.quadraticCurveTo(fx, top + w * 0.8, fx - half * 0.55, top + w * 1.1);
      ctx.closePath();
      ctx.fill();
    }
    ctx.fillStyle = '#3a2418';
    ctx.fillRect(fx - w * 0.22, fy - w * 0.2, w * 0.44, w * 0.7);
    // Snow on the ground from the fir to the cabin, under the ring, the window's warm light on it
    ctx.save();
    ctx.beginPath();
    ctx.rect(cx - rr - w * 8, cy - rr, (rr + w * 8) * 2, rr * 2 + w * 6);
    ctx.arc(cx, cy, rr + w * 0.5, 0, Math.PI * 2, true);
    ctx.clip();
    const g0 = Math.min(fy, by) + w * 0.2;
    const snow = ctx.createLinearGradient(0, g0 - w * 0.5, 0, g0 + w * 2.2);
    snow.addColorStop(0, '#f4f7ff');
    snow.addColorStop(1, 'rgba(200, 214, 240, 0)');
    ctx.fillStyle = snow;
    ctx.beginPath();
    ctx.moveTo(fx - w * 3.4, g0 + w * 2.2);
    ctx.quadraticCurveTo(fx - w * 2.6, g0 - w * 0.2, fx, g0 + w * 0.15);
    ctx.quadraticCurveTo(cx, g0 + w * 0.9, bx, by + w * 0.05);
    ctx.quadraticCurveTo(bx + W * 0.9, by - w * 0.3, bx + W * 0.9 + w * 1.2, g0 + w * 2.2);
    ctx.closePath();
    ctx.fill();
    ctx.restore();
    glint(ctx, bx, by + w * 0.4, w * 1.6 * flick, 'rgba(255, 200, 116, 0.35)');
    // Snow falling
    for (let i = 0; i < 12; i++) {
      const k = (t * 0.15 + i * 0.083) % 1;
      const x = cx + (i % 2 ? 1 : -1) * (rr + w * (0.8 + (i % 4) * 1.0)) + Math.sin(t + i * 1.7) * w * 0.5;
      const y = cy - rr - w * 2 + k * (rr * 2 + w * 3);
      ctx.fillStyle = `rgba(255, 255, 255, ${(0.85 * Math.min(1, (1 - k) * 3)).toFixed(3)})`;
      ctx.beginPath();
      ctx.arc(x, y, w * (0.1 + (i % 3) * 0.05), 0, Math.PI * 2);
      ctx.fill();
    }
  },
  pumpkins(ctx, p, cx, cy, r, rr, w, t) {
    // A haunted night: a bare twisted branch over the ring, bats flitting, fog low, and two carved jack-o'-lanterns
    // at the foot glowing and flickering
    ctx.lineCap = 'round';
    ctx.strokeStyle = '#2a1a2e';
    const twig = (x, y, a, len, width, depth) => {
      const x1 = x + Math.cos(a) * len, y1 = y + Math.sin(a) * len;
      ctx.lineWidth = Math.max(1, width);
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.quadraticCurveTo(x + Math.cos(a + 0.4) * len * 0.5, y + Math.sin(a + 0.4) * len * 0.5, x1, y1);
      ctx.stroke();
      if (depth > 0) {
        twig(x1, y1, a - 0.5, len * 0.62, width * 0.6, depth - 1);
        twig(x1, y1, a + 0.45, len * 0.55, width * 0.6, depth - 1);
      }
    };
    // The huge moon behind the branch
    const [mx, my] = around(cx, cy, rr + w * 2.6, -Math.PI * 0.72);
    glint(ctx, mx, my, w * 4, 'rgba(255, 230, 170, 0.3)');
    const moon = ctx.createRadialGradient(mx - w * 0.5, my - w * 0.5, 0, mx, my, w * 2.1);
    moon.addColorStop(0, '#fff6dc');
    moon.addColorStop(1, '#f0d898');
    ctx.fillStyle = moon;
    ctx.beginPath();
    ctx.arc(mx, my, w * 2.1, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = 'rgba(200, 170, 110, 0.35)';
    ctx.beginPath();
    ctx.arc(mx + w * 0.6, my + w * 0.4, w * 0.45, 0, Math.PI * 2);
    ctx.arc(mx - w * 0.7, my + w * 0.6, w * 0.3, 0, Math.PI * 2);
    ctx.arc(mx - w * 0.1, my - w * 0.9, w * 0.25, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#1a0e1e';
    const [bx, by] = around(cx, cy, rr + w * 0.8, -Math.PI * 0.88);
    twig(bx, by, -Math.PI * 0.42, w * 3.8, w * 0.65, 3);
    // Bats
    // A bat: body, head with ears, scalloped wings beating between level and raised, eyes glowing
    const bat = (x, y, s, flap) => {
      // flap: 0 wings level, 1 raised high
      const tipY = y - s * (0.05 + 0.75 * flap);
      const arch = y - s * (0.5 + 0.4 * flap);
      ctx.beginPath();
      for (const side of [-1, 1]) {
        ctx.moveTo(x + side * s * 0.15, y - s * 0.15);
        ctx.quadraticCurveTo(x + side * s * 0.95, arch - s * 0.2, x + side * s * 2.0, tipY);
        // Back along the lower edge in three scallops
        let px = x + side * s * 2.0, py = tipY;
        for (const [fx, lift] of [[1.5, 0.55], [1.0, 0.38], [0.45, 0.25]]) {
          const qx = x + side * s * fx;
          const qy = y + s * 0.3 + (tipY - y) * (fx / 2.0) * 0.6;
          ctx.quadraticCurveTo((px + qx) / 2, (py + qy) / 2 - s * lift * 0.5, qx, qy);
          px = qx;
          py = qy;
        }
        ctx.quadraticCurveTo(x + side * s * 0.25, y + s * 0.1, x + side * s * 0.15, y - s * 0.15);
      }
      ctx.fill();
      ctx.stroke();
      ctx.beginPath();
      oval(ctx, x, y + s * 0.05, s * 0.32, s * 0.48, 0);
      ctx.fill();
      ctx.stroke();
      ctx.beginPath();
      ctx.moveTo(x - s * 0.27, y - s * 0.38);
      ctx.lineTo(x - s * 0.22, y - s * 0.9);
      ctx.lineTo(x - s * 0.06, y - s * 0.58);
      ctx.lineTo(x + s * 0.06, y - s * 0.58);
      ctx.lineTo(x + s * 0.22, y - s * 0.9);
      ctx.lineTo(x + s * 0.27, y - s * 0.38);
      ctx.quadraticCurveTo(x, y - s * 0.1, x - s * 0.27, y - s * 0.38);
      ctx.fill();
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(x, y - s * 0.42, s * 0.27, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#ffb65c';
      ctx.beginPath();
      ctx.arc(x - s * 0.1, y - s * 0.45, s * 0.06, 0, Math.PI * 2);
      ctx.arc(x + s * 0.1, y - s * 0.45, s * 0.06, 0, Math.PI * 2);
      ctx.fill();
    };
    for (let i = 0; i < 3; i++) {
      // Each on its own loop over the top of the ring, never across the picture
      const a = -Math.PI / 2 + Math.sin(t * 0.45 + i * 2.1) * 1.15;
      const [x, y] = around(cx, cy, rr + w * (2.4 + i * 0.7) + Math.sin(t * 1.3 + i) * w * 0.4, a);
      ctx.fillStyle = '#1e1028';
      ctx.strokeStyle = 'rgba(192, 140, 255, 0.55)';
      ctx.lineWidth = Math.max(1, w * 0.06);
      bat(x, y, w * (1.3 - i * 0.2), 0.5 + 0.5 * Math.sin(t * 10 + i * 2));
    }
    // Fog drifting low
    for (let k = 0; k < 4; k++) {
      const [fx, fy] = around(cx, cy, rr + w * 1.0, Math.PI * (0.22 + k * 0.19));
      const g = ctx.createRadialGradient(fx + Math.sin(t * 0.4 + k) * w, fy, 0, fx, fy, w * 2.4);
      g.addColorStop(0, 'rgba(192, 140, 255, 0.22)');
      g.addColorStop(1, 'rgba(192, 140, 255, 0)');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(fx, fy, w * 2.4, 0, Math.PI * 2);
      ctx.fill();
    }
    // The jack-o'-lanterns
    const lantern = (x, y, s, phase) => {
      const flick = 0.75 + 0.25 * Math.sin(t * 7 + phase) * Math.sin(t * 3.3 + phase);
      glint(ctx, x, y, s * 2.4 * flick, `rgba(255, 138, 31, ${(0.45 * flick).toFixed(3)})`);
      for (const [dx, rx] of [[-0.45, 0.6], [0.45, 0.6], [0, 0.7]]) {
        const g = ctx.createRadialGradient(x + dx * s - s * 0.2, y - s * 0.3, 0, x + dx * s, y, s);
        g.addColorStop(0, '#ffb65c');
        g.addColorStop(1, '#a84d0e');
        ctx.fillStyle = g;
        ctx.beginPath();
        oval(ctx, x + dx * s, y, s * rx, s * 0.85, 0);
        ctx.fill();
      }
      ctx.fillStyle = '#3a5a1e';
      ctx.fillRect(x - s * 0.1, y - s * 1.1, s * 0.2, s * 0.35);
      // The carved face, lit from inside
      ctx.fillStyle = `rgba(255, 224, 120, ${flick.toFixed(3)})`;
      for (const side of [-1, 1]) {
        ctx.beginPath();
        ctx.moveTo(x + side * s * 0.45, y - s * 0.35);
        ctx.lineTo(x + side * s * 0.2, y - s * 0.05);
        ctx.lineTo(x + side * s * 0.6, y - s * 0.05);
        ctx.closePath();
        ctx.fill();
      }
      ctx.beginPath();
      ctx.moveTo(x - s * 0.55, y + s * 0.2);
      ctx.quadraticCurveTo(x, y + s * 0.75, x + s * 0.55, y + s * 0.2);
      ctx.lineTo(x + s * 0.3, y + s * 0.32);
      ctx.lineTo(x + s * 0.15, y + s * 0.2);
      ctx.lineTo(x, y + s * 0.34);
      ctx.lineTo(x - s * 0.15, y + s * 0.2);
      ctx.lineTo(x - s * 0.3, y + s * 0.32);
      ctx.closePath();
      ctx.fill();
    };
    const [l1x, l1y] = around(cx, cy, rr + w * 2.1, Math.PI * 0.74);
    const [l2x, l2y] = around(cx, cy, rr + w * 1.8, Math.PI * 0.26);
    lantern(l1x, l1y, w * 2.0, 0);
    lantern(l2x, l2y, w * 1.55, 2);
  },
  comic(ctx, p, cx, cy, r, rr, w, t) {
    // Straight out of a comic: a jagged burst round the ring in sunshine yellow with an ink outline and red
    // halftone dots, speed lines streaking off one side
    const n = 16;
    const pulse = 1 + 0.04 * Math.sin(t * 4);
    const pts = [];
    for (let i = 0; i < n * 2; i++) {
      const a = (i / (n * 2)) * Math.PI * 2 + 0.1;
      const v = Math.sin(i * 7.3) * 0.5 + 0.5;
      const d = i % 2 ? rr + w * 1.1 : rr + w * (2.2 + v * 0.9) * pulse;
      pts.push(around(cx, cy, d, a));
    }
    // The burst, with the ring's window kept clear
    ctx.fillStyle = '#ffe14d';
    ctx.beginPath();
    pts.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
    ctx.closePath();
    ctx.moveTo(cx + rr + w * 0.5, cy);
    ctx.arc(cx, cy, rr + w * 0.5, 0, -Math.PI * 2, true);
    ctx.closePath();
    ctx.fill();
    // Halftone dots on it: bigger toward the tips
    ctx.save();
    ctx.beginPath();
    pts.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
    ctx.closePath();
    ctx.clip();
    ctx.fillStyle = 'rgba(255, 59, 48, 0.55)';
    const step = w * 0.55;
    for (let y = cy - rr - w * 4; y < cy + rr + w * 4; y += step) {
      for (let x = cx - rr - w * 4; x < cx + rr + w * 4; x += step) {
        const d = Math.hypot(x - cx, y - cy);
        if (d < rr + w * 0.8) continue;
        const sz = Math.min(step * 0.45, (d - rr - w * 0.8) / (w * 2.4) * step * 0.45);
        ctx.beginPath();
        ctx.arc(x + ((Math.round((y - cy) / step) % 2) ? step / 2 : 0), y, sz, 0, Math.PI * 2);
        ctx.fill();
      }
    }
    ctx.restore();
    ctx.strokeStyle = '#111014';
    ctx.lineWidth = Math.max(1, w * 0.22);
    ctx.lineJoin = 'miter';
    ctx.beginPath();
    pts.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
    ctx.closePath();
    ctx.stroke();
    // A red outline inside the ink, then speed lines streaking off to the left
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = Math.max(1, w * 0.12);
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 0.62, 0, Math.PI * 2);
    ctx.stroke();
    // A speech bubble with a bang, bobbing at the upper right
    const [qx, qy0] = around(cx, cy, rr + w * 3.2, -Math.PI * 0.27);
    const qy = qy0 + Math.sin(t * 2.2) * w * 0.2;
    ctx.fillStyle = '#ffffff';
    ctx.strokeStyle = '#111014';
    ctx.lineWidth = Math.max(1, w * 0.18);
    ctx.lineJoin = 'round';
    ctx.beginPath();
    oval(ctx, qx, qy, w * 1.55, w * 1.15, 0);
    ctx.fill();
    ctx.stroke();
    ctx.beginPath();
    ctx.moveTo(qx - w * 0.9, qy + w * 0.6);
    ctx.lineTo(qx - w * 1.9, qy + w * 1.6);
    ctx.lineTo(qx - w * 0.3, qy + w * 1.0);
    ctx.fill();
    ctx.stroke();
    ctx.beginPath();
    oval(ctx, qx, qy, w * 1.45, w * 1.05, 0);
    ctx.fill();
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.moveTo(qx - w * 0.2, qy - w * 0.72);
    ctx.lineTo(qx + w * 0.2, qy - w * 0.72);
    ctx.lineTo(qx + w * 0.1, qy + w * 0.22);
    ctx.lineTo(qx - w * 0.1, qy + w * 0.22);
    ctx.closePath();
    ctx.fill();
    ctx.beginPath();
    ctx.arc(qx, qy + w * 0.55, w * 0.16, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.85)';
    ctx.lineCap = 'round';
    for (let k = 0; k < 5; k++) {
      const y = cy - rr * 0.5 + k * rr * 0.25;
      const len = w * (1.6 + (k % 2) * 1.2) * (0.8 + 0.2 * Math.sin(t * 6 + k));
      const x = cx - rr - w * 3.6 - (k % 3) * w * 0.4;
      ctx.lineWidth = Math.max(1, w * 0.12);
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.lineTo(x - len, y);
      ctx.stroke();
    }
  },
  puzzleday(ctx, p, cx, cy, r, rr, w, t) {
    // Golden Hour: a jigsaw of the sea at sunset round the ring, one piece missing, Blue Hour's piece beside it
    jigsawFrame(ctx, p, cx, cy, rr, w, t, true);
  },
  puzzlenight(ctx, p, cx, cy, r, rr, w, t) {
    // Blue Hour: the same jigsaw at night, its gap mirrored, Golden Hour's piece beside it
    jigsawFrame(ctx, p, cx, cy, rr, w, t, false);
  },
  acehearts(ctx, p, cx, cy, r, rr, w, t) {
    acesFan(ctx, p, cx, cy, rr, w, t, 'hearts');
  },
  acediamonds(ctx, p, cx, cy, r, rr, w, t) {
    acesFan(ctx, p, cx, cy, rr, w, t, 'diamonds');
  },
  aceclubs(ctx, p, cx, cy, r, rr, w, t) {
    acesFan(ctx, p, cx, cy, rr, w, t, 'clubs');
  },
  acespades(ctx, p, cx, cy, r, rr, w, t) {
    acesFan(ctx, p, cx, cy, rr, w, t, 'spades');
  },
  seethrough(ctx, p, cx, cy, r, rr, w, t) {
    // Glass Grape: a see-through grape shell over the ring's top with the board inside - copper traces, pads, two
    // screws, a rumble motor turning its brass weight - and a ribbon cable down the right side
    const a0 = -Math.PI * 0.92, a1 = -Math.PI * 0.08;
    const inner = rr + w * 0.55, outer = rr + w * 2.7;
    const shell = ctx.createRadialGradient(cx, cy, inner, cx, cy, outer);
    shell.addColorStop(0, 'rgba(160, 112, 255, 0.28)');
    shell.addColorStop(1, 'rgba(196, 168, 255, 0.45)');
    ctx.fillStyle = shell;
    ctx.beginPath();
    ctx.arc(cx, cy, outer, a0, a1);
    ctx.arc(cx, cy, inner, a1, a0, true);
    ctx.closePath();
    ctx.fill();
    // Copper traces running round with steps, and their pads
    ctx.strokeStyle = 'rgba(240, 160, 80, 0.95)';
    ctx.lineWidth = Math.max(1, w * 0.13);
    ctx.lineJoin = 'round';
    for (let k = 0; k < 3; k++) {
      const d0 = inner + w * (0.4 + k * 0.6);
      const from = a0 + 0.12 + k * 0.18, to = a1 - 0.2 - k * 0.1;
      const mid = (from + to) / 2;
      ctx.beginPath();
      ctx.arc(cx, cy, d0, from, mid);
      const [jx, jy] = around(cx, cy, d0 + w * 0.3, mid + 0.05);
      ctx.lineTo(jx, jy);
      ctx.arc(cx, cy, d0 + w * 0.3, mid + 0.05, to);
      ctx.stroke();
      for (const a of [from, to]) {
        const [x, y] = around(cx, cy, a === from ? d0 : d0 + w * 0.3, a);
        ctx.fillStyle = '#e8a860';
        ctx.beginPath();
        ctx.arc(x, y, w * 0.17, 0, Math.PI * 2);
        ctx.fill();
      }
    }
    // Two screws in the shell
    for (const a of [-Math.PI * 0.86, -Math.PI * 0.14]) {
      const [x, y] = around(cx, cy, (inner + outer) / 2, a);
      ctx.fillStyle = '#c8ccd8';
      ctx.beginPath();
      ctx.arc(x, y, w * 0.38, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = '#5a5e6a';
      ctx.lineWidth = Math.max(1, w * 0.08);
      ctx.beginPath();
      ctx.moveTo(x - w * 0.18, y);
      ctx.lineTo(x + w * 0.18, y);
      ctx.moveTo(x, y - w * 0.18);
      ctx.lineTo(x, y + w * 0.18);
      ctx.stroke();
    }
    // The rumble motor: a can with its brass half-moon weight spinning
    const [mx, my] = around(cx, cy, (inner + outer) / 2, -Math.PI * 0.5);
    ctx.fillStyle = '#8a90a0';
    ctx.fillRect(mx - w * 1.0, my - w * 0.5, w * 1.3, w * 1.0);
    ctx.save();
    ctx.translate(mx + w * 0.6, my);
    ctx.rotate(t * 9);
    ctx.fillStyle = '#d8b050';
    ctx.beginPath();
    ctx.arc(0, 0, w * 0.6, 0, Math.PI);
    ctx.closePath();
    ctx.fill();
    ctx.restore();
    // The shell's glassy edge and sheen
    ctx.strokeStyle = faded(p.accent[0], 0.9);
    ctx.lineWidth = Math.max(1, w * 0.14);
    ctx.beginPath();
    ctx.arc(cx, cy, outer, a0, a1);
    ctx.stroke();
    const sweep = a0 + ((t * 0.3) % 1.3) * (a1 - a0);
    if (sweep < a1) {
      ctx.strokeStyle = 'rgba(255, 255, 255, 0.35)';
      ctx.lineWidth = Math.max(1, w * 0.5);
      ctx.beginPath();
      ctx.arc(cx, cy, outer - w * 0.4, sweep, Math.min(a1, sweep + 0.25));
      ctx.stroke();
    }
    // The ribbon cable, grey with its coloured first wire, hanging down the right side
    ctx.lineCap = 'butt';
    for (let k = 0; k < 5; k++) {
      ctx.strokeStyle = k === 0 ? p.accent[1] : k % 2 ? '#d8dce6' : '#b8bcc8';
      ctx.lineWidth = Math.max(1, w * 0.16);
      ctx.beginPath();
      const [sx, sy] = around(cx, cy, rr + w * (0.8 + k * 0.17), -Math.PI * 0.08);
      ctx.moveTo(sx, sy);
      ctx.bezierCurveTo(sx + w * 1.2, sy + w * 2, sx + w * 0.4, sy + w * 4, sx + w * 1.2, sy + w * 5.2);
      ctx.stroke();
    }
  },
  cartridge(ctx, p, cx, cy, r, rr, w, t) {
    // Eighty-Three: a gold pinstripe round the ring, the television's glow behind with its scan lines, two game
    // cartridges leaning at the lower right
    ctx.strokeStyle = '#e8cf8a';
    ctx.lineWidth = Math.max(1, w * 0.1);
    for (const d of [0.85, 1.15]) {
      ctx.beginPath();
      ctx.arc(cx, cy, rr + w * d, 0, Math.PI * 2);
      ctx.stroke();
    }
    // The TV at the upper left: a rounded screen glowing, flickering a little
    const [tx, ty] = around(cx, cy, rr + w * 3.0, -Math.PI * 0.76);
    const flick = 0.85 + 0.15 * Math.sin(t * 13) * Math.sin(t * 3.7);
    glint(ctx, tx, ty, w * 3 * flick, 'rgba(127, 224, 208, 0.35)');
    const W = w * 3.8, H = w * 2.9;
    ctx.fillStyle = '#3a2a22';
    ctx.beginPath();
    ctx.moveTo(tx - W / 2 - w * 0.3, ty - H / 2 - w * 0.3);
    ctx.lineTo(tx + W / 2 + w * 0.3, ty - H / 2 - w * 0.3);
    ctx.lineTo(tx + W / 2 + w * 0.3, ty + H / 2 + w * 0.3);
    ctx.lineTo(tx - W / 2 - w * 0.3, ty + H / 2 + w * 0.3);
    ctx.closePath();
    ctx.fill();
    const g = ctx.createRadialGradient(tx, ty, 0, tx, ty, W * 0.7);
    g.addColorStop(0, `rgba(190, 255, 240, ${(0.95 * flick).toFixed(3)})`);
    g.addColorStop(1, 'rgba(60, 120, 120, 0.9)');
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.moveTo(tx - W / 2 + w * 0.3, ty - H / 2);
    ctx.quadraticCurveTo(tx, ty - H / 2 - w * 0.2, tx + W / 2 - w * 0.3, ty - H / 2);
    ctx.quadraticCurveTo(tx + W / 2 + w * 0.15, ty, tx + W / 2 - w * 0.3, ty + H / 2);
    ctx.quadraticCurveTo(tx, ty + H / 2 + w * 0.2, tx - W / 2 + w * 0.3, ty + H / 2);
    ctx.quadraticCurveTo(tx - W / 2 - w * 0.15, ty, tx - W / 2 + w * 0.3, ty - H / 2);
    ctx.fill();
    ctx.fillStyle = 'rgba(20, 40, 40, 0.28)';
    for (let k = 0; k < 9; k++) ctx.fillRect(tx - W / 2 + w * 0.2, ty - H / 2 + (k + 0.5) * (H / 9), W - w * 0.4, Math.max(1, w * 0.06));
    // Two cartridges at the lower right, labels in burgundy and gold
    const cart = (x, y, turn, label) => {
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(turn);
      ctx.scale(1.4, 1.4);
      ctx.fillStyle = '#5a5a62';
      ctx.fillRect(-w * 0.9, -w * 1.3, w * 1.8, w * 2.4);
      ctx.fillStyle = '#46464e';
      ctx.fillRect(-w * 0.9, w * 0.9, w * 1.8, w * 0.2);
      ctx.fillStyle = label;
      ctx.fillRect(-w * 0.7, -w * 1.05, w * 1.4, w * 1.2);
      ctx.fillStyle = '#e8cf8a';
      ctx.fillRect(-w * 0.7, -w * 0.25, w * 1.4, w * 0.12);
      ctx.restore();
    };
    const [cx1, cy1] = around(cx, cy, rr + w * 2.6, Math.PI * 0.2);
    cart(cx1 + w * 0.9, cy1, 0.25, '#7a1c28');
    cart(cx1 - w * 0.9, cy1 + w * 0.4, -0.12, '#f05866');
  },
  woodgrain(ctx, p, cx, cy, r, rr, w, t) {
    // Walnut: a band of varnished walnut round the ring with its grain, a chrome trim, black ribs below, and the
    // joystick with its orange fire button at the lower right
    const outer = rr + w * 1.7;
    const wood = roundGradient(ctx, 0.4, cx, cy, outer);
    wood.addColorStop(0, '#8a4e26');
    wood.addColorStop(0.3, '#c07c44');
    wood.addColorStop(0.6, '#7a4220');
    wood.addColorStop(1, '#8a4e26');
    ctx.fillStyle = wood;
    ctx.beginPath();
    ctx.arc(cx, cy, outer, Math.PI * 1.02, Math.PI * 1.98);
    ctx.arc(cx, cy, rr + w * 0.5, Math.PI * 1.98, Math.PI * 1.02, true);
    ctx.closePath();
    ctx.fill();
    ctx.strokeStyle = 'rgba(40, 18, 6, 0.45)';
    ctx.lineWidth = Math.max(1, w * 0.06);
    for (let k = 0; k < 5; k++) {
      ctx.beginPath();
      for (let i = 0; i <= 30; i++) {
        const a = Math.PI * (1.04 + i * 0.0307);
        const [x, y] = around(cx, cy, rr + w * (0.7 + k * 0.22) + Math.sin(i * 0.9 + k * 2) * w * 0.06, a);
        if (i) ctx.lineTo(x, y);
        else ctx.moveTo(x, y);
      }
      ctx.stroke();
    }
    ctx.strokeStyle = '#d8dce4';
    ctx.lineWidth = Math.max(1, w * 0.14);
    ctx.beginPath();
    ctx.arc(cx, cy, outer, Math.PI * 1.02, Math.PI * 1.98);
    ctx.stroke();
    // Black ribs on the lower left
    ctx.strokeStyle = '#141418';
    ctx.lineWidth = Math.max(1, w * 0.2);
    for (let k = 0; k < 7; k++) {
      const a = Math.PI * (0.62 + k * 0.05);
      const [x0, y0] = around(cx, cy, rr + w * 0.6, a);
      const [x1, y1] = around(cx, cy, rr + w * 1.6, a);
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
    // The joystick: a black base, a stick leaning as it is pushed, its knob; the orange fire button glowing
    const [jx, jy] = around(cx, cy, rr + w * 2.4, Math.PI * 0.16);
    const lean = Math.sin(t * 1.6) * 0.35;
    ctx.fillStyle = '#18181c';
    ctx.strokeStyle = 'rgba(208, 138, 84, 0.6)';
    ctx.lineWidth = Math.max(1, w * 0.08);
    ctx.beginPath();
    oval(ctx, jx, jy + w * 0.6, w * 1.7, w * 0.65, 0);
    ctx.fill();
    ctx.stroke();
    ctx.strokeStyle = '#3a3a42';
    ctx.lineWidth = Math.max(1, w * 0.38);
    ctx.lineCap = 'round';
    const kx = jx + Math.sin(lean) * w * 2.4, ky = jy + w * 0.5 - Math.cos(lean) * w * 2.4;
    ctx.beginPath();
    ctx.moveTo(jx, jy + w * 0.5);
    ctx.lineTo(kx, ky);
    ctx.stroke();
    ctx.fillStyle = '#26262e';
    ctx.beginPath();
    ctx.arc(kx, ky, w * 0.58, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = 'rgba(255, 255, 255, 0.25)';
    ctx.beginPath();
    ctx.arc(kx - w * 0.18, ky - w * 0.18, w * 0.18, 0, Math.PI * 2);
    ctx.fill();
    const [bx, by] = around(cx, cy, rr + w * 1.4, Math.PI * 0.42);
    const press = (Math.sin(t * 2.4) + 1) / 2;
    glint(ctx, bx, by, w * (0.9 + 0.6 * press), 'rgba(255, 106, 30, 0.55)');
    ctx.fillStyle = p.accent[0];
    ctx.beginPath();
    ctx.arc(bx, by, w * 0.62, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = 'rgba(255, 220, 190, 0.6)';
    ctx.beginPath();
    ctx.arc(bx - w * 0.12, by - w * 0.12, w * 0.14, 0, Math.PI * 2);
    ctx.fill();
  },
  arcadedeck(ctx, p, cx, cy, r, rr, w, t) {
    // Arcade Candy: candy buttons round the foot of the ring lighting up one after another, the red ball-top stick
    // at the upper left, side-art stripes running down the right
    const colours = [p.accent[0], '#ffd23a', p.accent[1], '#3ab0ff', '#ff8a3a', p.accent[0]];
    colours.forEach((colour, k) => {
      const [x, y] = around(cx, cy, rr + w * 1.5, Math.PI * (0.16 + k * 0.136));
      const lit = Math.max(0, Math.sin(t * 3 - k * 0.9));
      ctx.fillStyle = '#101018';
      ctx.beginPath();
      ctx.arc(x, y + w * 0.15, w * 0.92, 0, Math.PI * 2);
      ctx.fill();
      glint(ctx, x, y, w * (1.1 + 0.9 * lit), faded(colour, 0.3 + 0.5 * lit));
      const g = ctx.createRadialGradient(x - w * 0.2, y - w * 0.26, 0, x, y, w * 0.8);
      g.addColorStop(0, '#ffffff');
      g.addColorStop(0.35, colour);
      g.addColorStop(1, faded(colour, 0.85));
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(x, y, w * 0.78, 0, Math.PI * 2);
      ctx.fill();
    });
    // The ball-top stick
    const [sx, sy] = around(cx, cy, rr + w * 2.2, -Math.PI * 0.76);
    const lean = Math.sin(t * 2.2) * 0.4;
    ctx.fillStyle = '#18181e';
    ctx.beginPath();
    ctx.arc(sx, sy + w * 1.1, w * 1.0, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#c8ccd6';
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.26);
    const kx = sx + Math.sin(lean) * w * 2.0, ky = sy + w * 1.1 - Math.cos(lean) * w * 2.0;
    ctx.beginPath();
    ctx.moveTo(sx, sy + w * 0.9);
    ctx.lineTo(kx, ky);
    ctx.stroke();
    const ball = ctx.createRadialGradient(kx - w * 0.3, ky - w * 0.3, 0, kx, ky, w * 0.95);
    ball.addColorStop(0, '#ff9aa0');
    ball.addColorStop(0.4, '#ff2a3a');
    ball.addColorStop(1, '#8a0a14');
    ctx.fillStyle = ball;
    ctx.beginPath();
    ctx.arc(kx, ky, w * 0.9, 0, Math.PI * 2);
    ctx.fill();
    // Side-art: three slanted stripes down the right
    const stripes = ['#ffd23a', p.accent[0], '#3ab0ff'];
    stripes.forEach((colour, k) => {
      const x = cx + rr + w * (1.4 + k * 0.6);
      ctx.fillStyle = colour;
      ctx.beginPath();
      ctx.moveTo(x, cy - rr * 0.8);
      ctx.lineTo(x + w * 0.42, cy - rr * 0.8 - w * 0.4);
      ctx.lineTo(x + w * 0.42, cy + rr * 0.3 - w * 0.4);
      ctx.lineTo(x, cy + rr * 0.3);
      ctx.closePath();
      ctx.fill();
    });
  },
  forge(ctx, p, cx, cy, r, rr, w, t) {
    // Forged Iron: hammered iron plates round the ring with rivets, one seam glowing white-hot to red, sparks flying
    // from it, and a maker's mark stamped below
    const outer = rr + w * 1.6;
    const plates = 6;
    for (let k = 0; k < plates; k++) {
      const a0 = (k / plates) * Math.PI * 2 + 0.03, a1 = ((k + 1) / plates) * Math.PI * 2 - 0.03;
      const g = ctx.createRadialGradient(cx, cy - rr * 0.6, rr * 0.4, cx, cy, outer);
      g.addColorStop(0, '#7a8494');
      g.addColorStop(1, '#3a4048');
      ctx.fillStyle = g;
      ctx.beginPath();
      ctx.arc(cx, cy, outer, a0, a1);
      ctx.arc(cx, cy, rr + w * 0.5, a1, a0, true);
      ctx.closePath();
      ctx.fill();
      // Hammer dents
      for (let q = 0; q < 3; q++) {
        const [hx, hy] = around(cx, cy, rr + w * (0.8 + (q % 2) * 0.5), a0 + (a1 - a0) * (0.25 + q * 0.25));
        ctx.fillStyle = 'rgba(255, 255, 255, 0.08)';
        ctx.beginPath();
        ctx.arc(hx, hy, w * 0.3, 0, Math.PI * 2);
        ctx.fill();
      }
      // Rivets at the ends
      for (const a of [a0 + 0.07, a1 - 0.07]) {
        const [x, y] = around(cx, cy, (rr + w * 0.5 + outer) / 2, a);
        ctx.fillStyle = '#9aa4b4';
        ctx.beginPath();
        ctx.arc(x, y, w * 0.18, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = 'rgba(0, 0, 0, 0.35)';
        ctx.beginPath();
        ctx.arc(x + w * 0.05, y + w * 0.05, w * 0.1, 0, Math.PI * 2);
        ctx.fill();
      }
    }
    // The hot seam at the upper right, pulsing
    const heat = 0.75 + 0.25 * Math.sin(t * 2.2);
    const seam = -Math.PI / 6;
    const [s0x, s0y] = around(cx, cy, rr + w * 0.5, seam);
    const [s1x, s1y] = around(cx, cy, outer, seam);
    const hot = ctx.createLinearGradient(s0x, s0y, s1x, s1y);
    hot.addColorStop(0, `rgba(255, 90, 30, ${heat.toFixed(3)})`);
    hot.addColorStop(0.5, `rgba(255, 240, 200, ${heat.toFixed(3)})`);
    hot.addColorStop(1, `rgba(255, 90, 30, ${heat.toFixed(3)})`);
    ctx.strokeStyle = hot;
    ctx.shadowColor = '#ff5420';
    ctx.shadowBlur = w * 1.2;
    ctx.lineWidth = Math.max(1, w * 0.3);
    ctx.beginPath();
    ctx.moveTo(s0x, s0y);
    ctx.lineTo(s1x, s1y);
    ctx.stroke();
    ctx.shadowBlur = 0;
    // Sparks flying out of it
    for (let i = 0; i < 9; i++) {
      const k = (t * 0.9 + i * 0.113) % 1;
      const a = seam + (Math.sin(i * 7.1) * 0.6);
      const [x0, y0] = around(cx, cy, outer, seam);
      const x = x0 + Math.cos(a) * k * w * 4, y = y0 + Math.sin(a) * k * w * 4 + k * k * w * 2;
      ctx.strokeStyle = `rgba(255, ${Math.round(220 - 120 * k)}, 120, ${(1 - k).toFixed(3)})`;
      ctx.lineWidth = Math.max(1, w * 0.1);
      ctx.beginPath();
      ctx.moveTo(x, y);
      ctx.lineTo(x - Math.cos(a) * w * 0.5, y - Math.sin(a) * w * 0.5);
      ctx.stroke();
    }
    // The maker's mark below: a stamped ring with a hammer in it
    const [mx, my] = around(cx, cy, (rr + w * 0.5 + outer) / 2, Math.PI / 2);
    ctx.strokeStyle = 'rgba(20, 22, 26, 0.75)';
    ctx.lineWidth = Math.max(1, w * 0.1);
    ctx.beginPath();
    ctx.arc(mx, my, w * 0.5, 0, Math.PI * 2);
    ctx.stroke();
    ctx.fillStyle = 'rgba(20, 22, 26, 0.75)';
    ctx.fillRect(mx - w * 0.06, my - w * 0.25, w * 0.12, w * 0.5);
    ctx.fillRect(mx - w * 0.25, my - w * 0.3, w * 0.5, w * 0.16);
  },
  carbon(ctx, p, cx, cy, r, rr, w, t) {
    // Carbon Racer: a band of carbon weave round the ring, a twin red racing stripe over the top, red stitching,
    // blue anodised bolts, a chequered fade at the lower right
    const outer = rr + w * 1.5;
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, outer, 0, Math.PI * 2);
    ctx.arc(cx, cy, rr + w * 0.5, 0, Math.PI * 2, true);
    ctx.clip();
    ctx.fillStyle = '#16181c';
    ctx.fillRect(cx - outer, cy - outer, outer * 2, outer * 2);
    const cell = w * 0.42;
    for (let y = cy - outer; y < cy + outer; y += cell) {
      for (let x = cx - outer; x < cx + outer; x += cell) {
        const odd = (Math.round((x - cx) / cell) + Math.round((y - cy) / cell)) % 2 === 0;
        ctx.fillStyle = odd ? 'rgba(90, 96, 110, 0.5)' : 'rgba(40, 44, 52, 0.6)';
        ctx.fillRect(x, y, cell * 0.92, cell * 0.92);
      }
    }
    // The clear coat's sheen sweeping round
    const sheen = roundGradient(ctx, t * 0.6, cx, cy, outer);
    sheen.addColorStop(0, 'rgba(255, 255, 255, 0.22)');
    sheen.addColorStop(0.15, 'rgba(255, 255, 255, 0)');
    sheen.addColorStop(1, 'rgba(255, 255, 255, 0)');
    ctx.fillStyle = sheen;
    ctx.fillRect(cx - outer, cy - outer, outer * 2, outer * 2);
    // The twin stripe over the top
    ctx.fillStyle = p.accent[0];
    ctx.fillRect(cx - w * 0.75, cy - outer, w * 0.5, outer * 0.6);
    ctx.fillRect(cx + w * 0.25, cy - outer, w * 0.5, outer * 0.6);
    ctx.restore();
    // Red stitching along both edges
    ctx.strokeStyle = '#ff3a50';
    ctx.lineWidth = Math.max(1, w * 0.08);
    for (const d of [rr + w * 0.68, outer - w * 0.16]) {
      for (let i = 0; i < 44; i++) {
        const a = (i / 44) * Math.PI * 2;
        const [x0, y0] = around(cx, cy, d, a);
        const [x1, y1] = around(cx, cy, d, a + 0.07);
        ctx.beginPath();
        ctx.moveTo(x0, y0);
        ctx.lineTo(x1, y1);
        ctx.stroke();
      }
    }
    // Blue anodised bolts
    for (const a of [Math.PI * 0.25, Math.PI * 0.75, Math.PI * 1.25, Math.PI * 1.75]) {
      const [x, y] = around(cx, cy, (rr + w * 0.5 + outer) / 2, a);
      const g = ctx.createRadialGradient(x - w * 0.1, y - w * 0.1, 0, x, y, w * 0.32);
      g.addColorStop(0, '#9ad4ff');
      g.addColorStop(1, p.accent[1]);
      ctx.fillStyle = g;
      ctx.beginPath();
      for (let k = 0; k < 6; k++) {
        const q = (k / 6) * Math.PI * 2;
        ctx.lineTo(x + Math.cos(q) * w * 0.3, y + Math.sin(q) * w * 0.3);
      }
      ctx.closePath();
      ctx.fill();
    }
    // The chequered fade at the lower right
    const step = w * 0.42;
    for (let j = 0; j < 4; j++) {
      for (let i = 0; i < 5; i++) {
        if ((i + j) % 2) continue;
        const [x, y] = around(cx, cy, outer + w * 0.4 + i * step, Math.PI * 0.2);
        ctx.fillStyle = `rgba(242, 244, 248, ${(0.85 - i * 0.17).toFixed(3)})`;
        ctx.fillRect(x, y + (j - 2) * step, step, step);
      }
    }
  },
  holofoil(ctx, p, cx, cy, r, rr, w, t) {
    // Prism Foil: a holographic foil ribbon twisting round the ring through the rainbow, glints on it, a cut
    // crystal at the upper right and a chrome bead at the lower left
    const holo = roundGradient(ctx, t * 0.7, cx, cy, rr);
    ['#ff8fd0', '#fff4b0', '#7ff0d8', '#a8b8ff', '#ff8fd0'].forEach((c, i) => holo.addColorStop(i / 4, c));
    ctx.strokeStyle = holo;
    for (let side = 0; side < 2; side++) {
      ctx.lineWidth = Math.max(1, w * (side ? 0.5 : 0.25));
      ctx.globalAlpha = side ? 0.9 : 0.55;
      ctx.beginPath();
      for (let i = 0; i <= 90; i++) {
        const a = (i / 90) * Math.PI * 2;
        const twist = Math.sin(a * 3 + t * 1.2 + side * Math.PI);
        const [x, y] = around(cx, cy, rr + w * (1.05 + 0.45 * twist), a);
        if (i) ctx.lineTo(x, y);
        else ctx.moveTo(x, y);
      }
      ctx.closePath();
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
    for (let i = 0; i < 4; i++) {
      const tw = Math.max(0, Math.sin(t * 2.4 + i * 1.6));
      const [x, y] = around(cx, cy, rr + w * 1.1, i * 1.57 + 0.4);
      if (tw > 0.2) spikesAt(ctx, x, y, w * 0.8 * tw, 'rgba(255, 255, 255, 0.9)', Math.max(1, w * 0.06));
    }
    // The cut crystal: a faceted gem catching the colours
    const [gx, gy] = around(cx, cy, rr + w * 2.4, -Math.PI * 0.26);
    ctx.save();
    ctx.translate(gx, gy + Math.sin(t * 1.4) * w * 0.2);
    ctx.scale(1.45, 1.45);
    const facets = [[0, -1.3], [0.9, -0.5], [0.6, 1.1], [-0.6, 1.1], [-0.9, -0.5]];
    facets.forEach(([fx, fy], k) => {
      const [nx, ny] = facets[(k + 1) % facets.length];
      ctx.fillStyle = ['#ffd8f0', '#c8f8ff', '#a8b8ff', '#7ff0d8', '#fff4b0'][k];
      ctx.beginPath();
      ctx.moveTo(0, -w * 0.1);
      ctx.lineTo(fx * w, fy * w);
      ctx.lineTo(nx * w, ny * w);
      ctx.closePath();
      ctx.fill();
    });
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.7)';
    ctx.lineWidth = Math.max(1, w * 0.06);
    ctx.beginPath();
    facets.forEach(([fx, fy], k) => (k ? ctx.lineTo(fx * w, fy * w) : ctx.moveTo(fx * w, fy * w)));
    ctx.closePath();
    ctx.stroke();
    ctx.restore();
    // The chrome bead
    const [bx, by] = around(cx, cy, rr + w * 1.9, Math.PI * 0.78);
    const bead = ctx.createRadialGradient(bx - w * 0.4, by - w * 0.4, 0, bx, by, w * 1.2);
    bead.addColorStop(0, '#ffffff');
    bead.addColorStop(0.45, '#b8c0d0');
    bead.addColorStop(0.7, '#4a5060');
    bead.addColorStop(1, '#c8d0e0');
    ctx.fillStyle = bead;
    ctx.beginPath();
    ctx.arc(bx, by, w * 1.1, 0, Math.PI * 2);
    ctx.fill();
  },
  pixelcastle(ctx, p, cx, cy, r, rr, w, t) {
    // Pixel Quest: a pixel night - the big moon at the upper left, clouds drifting, a shooting star now and then,
    // dithered stars, and the castle at the end of the road at the lower right, its windows lit
    const px = Math.max(2, Math.round(w * 0.32));
    const dot = (x, y, colour) => {
      ctx.fillStyle = colour;
      ctx.fillRect(Math.round(x), Math.round(y), px, px);
    };
    const [mx, my] = around(cx, cy, rr + w * 3.4, -Math.PI * 0.76);
    const R = 5;
    for (let j = -R; j <= R; j++) {
      for (let i = -R; i <= R; i++) {
        if (i * i + j * j > R * R + 1) continue;
        dot(mx + i * px, my + j * px, (i + j) > 3 ? '#e8d890' : '#fff3b0');
      }
    }
    dot(mx - px, my - px * 2, '#e8d890');
    dot(mx + px * 2, my + px, '#e8d890');
    // Clouds drifting across under the moon
    const drift = ((t * 0.3) % 1) * w * 4;
    for (const [ox, oy, n] of [[-1.5, 1.2, 6], [1.0, 0.4, 4]]) {
      for (let i = 0; i < n; i++) {
        for (let j = 0; j < 2; j++) {
          if (j === 0 && (i === 0 || i === n - 1)) continue;
          dot(mx + ox * w * 2 + drift + i * px, my + oy * w * 2 + j * px, 'rgba(200, 216, 255, 0.85)');
        }
      }
    }
    // Dithered stars, blinking
    for (let i = 0; i < 7; i++) {
      if (Math.sin(t * 2 + i * 2.3) < 0) continue;
      const [x, y] = around(cx, cy, rr + w * (1.4 + (i % 3)), -Math.PI * (0.1 + i * 0.12));
      dot(x, y, '#ffffff');
    }
    // A shooting star now and then
    const k = (t * 0.25) % 1;
    if (k < 0.3) {
      const f = k / 0.3;
      const [sx, sy] = around(cx, cy, rr + w * 3.5, -Math.PI * 0.35);
      for (let i = 0; i < 5; i++) dot(sx - f * w * 4 - i * px, sy + f * w * 2 + i * px * 0.5, i === 0 ? '#ffffff' : 'rgba(255, 243, 176, 0.6)');
    }
    // The castle: two towers and a wall, battlements, lit windows flickering
    const [kx, ky] = around(cx, cy, rr + w * 3.0, Math.PI * 0.2);
    const stone = '#5a6aa0';
    const big = Math.max(2, Math.round(w * 0.46));
    const castle = (x, y, colour) => {
      ctx.fillStyle = colour;
      ctx.fillRect(Math.round(x), Math.round(y), big, big);
    };
    const rows = [[-4, 4, 0, 5], [-6, -4, -3, 5], [4, 6, -3, 5]];
    rows.forEach(([i0, i1, j0, j1]) => {
      for (let i = i0; i <= i1; i++) for (let j = j0; j <= j1; j++) castle(kx + i * big, ky + j * big, stone);
    });
    for (const i of [-6, -4, 4, 6, -3, -1, 1, 3]) castle(kx + i * big, ky + (Math.abs(i) >= 4 ? -4 : -1) * big, stone);
    // A pennant on the right tower, waving
    castle(kx + 5 * big, ky - 6 * big, '#c8ccd6');
    castle(kx + 5 * big, ky - 5 * big, '#c8ccd6');
    castle(kx + (Math.sin(t * 4) > 0 ? 6 : 5) * big, ky - 6 * big, p.accent[2]);
    for (const [i, j] of [[-5, -1], [5, -1], [0, 2], [-2, 1], [2, 1]]) {
      const lit = Math.sin(t * 3 + i * 1.7 + j) > -0.6;
      castle(kx + i * big, ky + j * big, lit ? p.accent[2] : '#2a3050');
    }
    // The road to it
    for (let i = 0; i < 6; i++) castle(kx - (6 + i) * big, ky + (5 + Math.floor(i / 2)) * big, '#c8a060');
  },
  kindred(ctx, p, cx, cy, r, rr, w, t) {
    // Four lights round the top, now spread, now gathered close (a breath every four seconds)
    const breath = 0.5 - 0.5 * Math.cos(((t * 0.25) % 1) * Math.PI * 2);
    const near = breath * breath;
    const gap = Math.PI * 0.42 * (1 - near) + 0.3 * near;
    const middle = -Math.PI / 2 + Math.sin(t * 0.5) * 0.35;
    const out = rr + w * 0.95;
    const at = [0, 1, 2, 3].map((i) => middle + (i - 1.5) * gap);
    // The threads between them, just outside the ring
    ctx.save();
    ctx.lineCap = 'round';
    ctx.shadowColor = p.glow;
    ctx.shadowBlur = w * 1.2;
    for (let i = 0; i < 3; i++) {
      const [x0, y0] = around(cx, cy, out, at[i]);
      const [x1, y1] = around(cx, cy, out, at[i + 1]);
      const g = ctx.createLinearGradient(x0, y0, x1, y1);
      g.addColorStop(0, p.accent[i]);
      g.addColorStop(1, p.accent[i + 1]);
      ctx.strokeStyle = g;
      ctx.lineWidth = Math.max(1, w * 0.3);
      ctx.globalAlpha = 0.85;
      ctx.beginPath();
      ctx.arc(cx, cy, out, at[i], at[i + 1]);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
    // The lights: a colour each, a white heart of light
    for (let i = 0; i < 4; i++) {
      const [x, y] = around(cx, cy, out, at[i]);
      const s = w * (0.8 + 0.1 * Math.sin(t * 3 + i * 1.7));
      ctx.fillStyle = p.accent[i];
      ctx.shadowColor = p.accent[i];
      ctx.shadowBlur = w * 1.6;
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.shadowBlur = 0;
      glint(ctx, x - s * 0.25, y - s * 0.25, s * 0.75);
    }
    // Gathered: a small heart rises over them
    if (near > 0.6) {
      // It grows as it rises, and is there whole only where they are closest
      const k = Math.min(1, (near - 0.6) / 0.35);
      const [hx, hy] = around(cx, cy, out + w * (1.8 + k), middle);
      ctx.globalAlpha = Math.min(1, k * 1.6);
      ctx.fillStyle = '#ff8cc6';
      ctx.shadowColor = 'rgba(255, 140, 198, 0.9)';
      ctx.shadowBlur = w * 1.5;
      heart(ctx, hx, hy + w * 0.4, w * (0.6 + 0.9 * k));
      ctx.fill();
    }
    ctx.restore();
  },
  shimmer(ctx, p, cx, cy, r, rr, w, t) {
    const [x, y] = around(cx, cy, rr, -Math.PI / 2 + t * 1.4);
    glint(ctx, x, y, w * 2.4);
  },
  double(ctx, p, cx, cy, r, rr, w, t) {
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = w * 0.35;
    ctx.globalAlpha = 0.75 + 0.25 * Math.sin(t * 4);
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 2;
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 1.1, 0, Math.PI * 2);
    ctx.stroke();
  },
  laurel(ctx, p, cx, cy, r, rr, w) {
    for (const side of [-1, 1]) {
      for (let i = 0; i < 6; i++) {
        const a = Math.PI / 2 + side * (0.25 + i * 0.22);
        const [x, y] = around(cx, cy, rr + w * 0.6, a);
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(a + (side > 0 ? -0.9 : 0.9) + Math.PI / 2);
        ctx.fillStyle = i % 2 ? p.accent[1] : p.accent[0];
        ctx.beginPath();
        oval(ctx, 0, 0, w * 0.55, w * 1.15, 0);
        ctx.fill();
        ctx.restore();
      }
    }
  },
  sparks(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const k = (t * 0.5 + i / 5) % 1;
      const a = -Math.PI / 2 + (i - 2) * 0.35;
      const x = cx + Math.cos(a) * rr + Math.sin(i * 7 + k * 6) * w * 0.6;
      const y = cy + Math.sin(a) * rr - k * r * 0.55;
      ctx.globalAlpha = 1 - k;
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.arc(x, y, w * (0.45 - k * 0.25), 0, Math.PI * 2);
      ctx.fill();
    }
  },
  crystals(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 4; i++) {
      const a = -Math.PI / 4 + i * (Math.PI / 2);
      const [x, y] = around(cx, cy, rr, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a);
      // A shard of ice, longer outwards, catching the light now and then
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.moveTo(w * 2.2, 0);
      ctx.lineTo(0, w * 0.55);
      ctx.lineTo(-w * 0.9, 0);
      ctx.lineTo(0, -w * 0.55);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = p.accent[0];
      ctx.beginPath();
      ctx.moveTo(w * 2.2, 0);
      ctx.lineTo(0, -w * 0.55);
      ctx.lineTo(w * 0.3, 0);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
      if (((t * 0.7 + i * 0.25) % 1) < 0.18) {
        const [gx, gy] = around(cx, cy, rr + w * 1.6, a);
        glint(ctx, gx, gy, w * 1.4);
      }
    }
  },
  stars(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 7; i++) {
      const a = -Math.PI / 2 + i * 0.9 + t * 0.15;
      const d = rr + w * (1.3 + (i % 3) * 0.7);
      const [x, y] = around(cx, cy, d, a);
      const tw = 0.55 + 0.45 * Math.sin(t * 3 + i * 1.7);
      ctx.globalAlpha = tw;
      ctx.fillStyle = p.accent[i % 2];
      ctx.shadowColor = '#ffffff';
      ctx.shadowBlur = w * 1.5;
      star(ctx, x, y, w * (0.55 + (i % 2) * 0.35) * (0.7 + tw * 0.3), w * 0.2, 4, i);
      ctx.fill();
    }
  },
  hearts(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const a = -Math.PI / 2 + i * ((Math.PI * 2) / 5) + Math.sin(t * 2 + i) * 0.06;
      const [x, y] = around(cx, cy, rr + w * 0.15, a);
      const beat = 1 + 0.15 * Math.max(0, Math.sin(t * 6 + i));
      ctx.fillStyle = p.accent[i % 2];
      ctx.shadowColor = p.glow;
      ctx.shadowBlur = w * 1.4;
      heart(ctx, x, y + w * 0.35, w * 1.6 * beat);
      ctx.fill();
    }
  },
  petals(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.25 + i / 6) % 1;
      const a = -Math.PI * 0.15 + i * 0.32;
      const [x0, y0] = around(cx, cy, rr, a);
      const x = x0 + k * r * 0.5 + Math.sin(k * 7 + i) * w;
      const y = y0 + k * r * 0.7;
      ctx.save();
      ctx.globalAlpha = 1 - k * 0.8;
      ctx.translate(x, y);
      ctx.rotate(k * 4 + i);
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.moveTo(0, -w * 0.9);
      ctx.quadraticCurveTo(w * 0.8, -w * 0.2, 0, w * 0.9);
      ctx.quadraticCurveTo(-w * 0.8, -w * 0.2, 0, -w * 0.9);
      ctx.fill();
      ctx.restore();
    }
  },
  bubbles(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.35 + i / 6) % 1;
      const [x0, y0] = around(cx, cy, rr + w * 0.4, 0.15 + i * 0.12);
      const x = x0 + Math.sin(k * 6 + i) * w * 0.8;
      const y = y0 - k * r * 1.1;
      const s = w * (0.6 + (i % 3) * 0.3);
      ctx.globalAlpha = 1 - k * 0.85;
      ctx.fillStyle = 'rgba(160, 240, 255, 0.18)';
      ctx.strokeStyle = p.accent[0];
      ctx.lineWidth = Math.max(1.2, w * 0.22);
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      glint(ctx, x - s * 0.35, y - s * 0.35, s * 0.55);
    }
  },
  bolts(ctx, p, cx, cy, r, rr, w, t) {
    for (const side of [-1, 1]) {
      const flash = ((t * 0.8 + (side > 0 ? 0.5 : 0)) % 1) < 0.12 ? 1.4 : 1;
      const [x, y] = around(cx, cy, rr + w * 0.6, side > 0 ? -0.55 : Math.PI + 0.55);
      ctx.save();
      ctx.translate(x, y);
      ctx.scale(side * flash, flash);
      ctx.fillStyle = p.accent[0];
      ctx.shadowColor = p.accent[1];
      ctx.shadowBlur = w * 2.5 * flash;
      ctx.beginPath();
      ctx.moveTo(w * 0.2, -w * 1.9);
      ctx.lineTo(w * 1.3, -w * 1.9);
      ctx.lineTo(w * 0.6, -w * 0.3);
      ctx.lineTo(w * 1.5, -w * 0.3);
      ctx.lineTo(-w * 0.3, w * 2.1);
      ctx.lineTo(w * 0.25, w * 0.25);
      ctx.lineTo(-w * 0.6, w * 0.25);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    }
  },
  crown(ctx, p, cx, cy, r, rr, w, t) {
    const y = cy - rr - w * 0.4;
    const s = w * 1.7;
    ctx.fillStyle = p.accent[0];
    ctx.shadowColor = p.glow;
    ctx.shadowBlur = w * 1.2;
    ctx.beginPath();
    ctx.moveTo(cx - s * 1.5, y + s * 0.4);
    ctx.lineTo(cx - s * 1.6, y - s * 0.9);
    ctx.lineTo(cx - s * 0.7, y - s * 0.15);
    ctx.lineTo(cx, y - s * 1.25);
    ctx.lineTo(cx + s * 0.7, y - s * 0.15);
    ctx.lineTo(cx + s * 1.6, y - s * 0.9);
    ctx.lineTo(cx + s * 1.5, y + s * 0.4);
    ctx.closePath();
    ctx.fill();
    ctx.shadowBlur = 0;
    ctx.fillStyle = p.accent[1];
    for (const dx of [-1.6, 0, 1.6]) {
      ctx.beginPath();
      ctx.arc(cx + dx * s * (dx ? 1 : 1), y - s * (dx ? 0.9 : 1.25), s * 0.22, 0, Math.PI * 2);
      ctx.fill();
    }
    glint(ctx, cx - s * 0.6 + ((t * 0.6) % 1) * s * 1.2, y - s * 0.2, s * 0.6, 'rgba(255, 255, 255, 0.8)');
  },
  orbit(ctx, p, cx, cy, r, rr, w, t) {
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(-0.35);
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.35)';
    ctx.lineWidth = Math.max(1, w * 0.18);
    ctx.beginPath();
    oval(ctx, 0, 0, rr + w * 1.6, (rr + w * 1.6) * 0.38, 0);
    ctx.stroke();
    const a = t * 1.1;
    const x = Math.cos(a) * (rr + w * 1.6);
    const y = Math.sin(a) * (rr + w * 1.6) * 0.38;
    // In front of the picture on the lower half of its way, as a planet goes round
    const g = ctx.createRadialGradient(x - w * 0.3, y - w * 0.3, 0, x, y, w * 1.1);
    g.addColorStop(0, p.accent[1]);
    g.addColorStop(1, p.accent[0]);
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.arc(x, y, w * 1.05, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  },
  drips(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const a = Math.PI / 2 + (i - 2) * 0.32;
      const [x, y] = around(cx, cy, rr, a);
      const len = w * (1.2 + ((Math.sin(t * 1.3 + i * 2) + 1) / 2) * 1.6 + (i % 2) * 0.6);
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.moveTo(x - w * 0.45, y);
      ctx.lineTo(x - w * 0.3, y + len);
      ctx.arc(x, y + len, w * 0.42, Math.PI, 0, true);
      ctx.lineTo(x + w * 0.45, y);
      ctx.closePath();
      ctx.fill();
      glint(ctx, x - w * 0.15, y + len - w * 0.1, w * 0.25);
    }
  },
  vines(ctx, p, cx, cy, r, rr, w, t) {
    ctx.strokeStyle = p.accent[1];
    ctx.lineWidth = Math.max(1, w * 0.3);
    ctx.beginPath();
    for (let i = 0; i <= 60; i++) {
      const a = (i / 60) * Math.PI * 2;
      const d = rr + Math.sin(a * 7) * w * 0.6;
      const [x, y] = around(cx, cy, d, a);
      if (i) ctx.lineTo(x, y);
      else ctx.moveTo(x, y);
    }
    ctx.stroke();
    for (let i = 0; i < 9; i++) {
      const a = (i / 9) * Math.PI * 2 + 0.2;
      const [x, y] = around(cx, cy, rr + w * 0.9, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.sin(t * 2 + i) * 0.2);
      ctx.fillStyle = p.accent[0];
      ctx.beginPath();
      oval(ctx, 0, 0, w * 0.9, w * 0.45, 0);
      ctx.fill();
      ctx.restore();
    }
    // One flower
    const [fx, fy] = around(cx, cy, rr + w * 0.4, -Math.PI * 0.8);
    ctx.fillStyle = p.accent[2];
    for (let k = 0; k < 5; k++) {
      const [px, py] = around(fx, fy, w * 0.6, (k / 5) * Math.PI * 2 + t * 0.4);
      ctx.beginPath();
      ctx.arc(px, py, w * 0.5, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.fillStyle = '#fff59d';
    ctx.beginPath();
    ctx.arc(fx, fy, w * 0.35, 0, Math.PI * 2);
    ctx.fill();
  },
  checker(ctx, p, cx, cy, r, rr, w, t) {
    // A racing ring of black and white, and speed lines behind it
    const n = 24;
    for (let i = 0; i < n; i++) {
      const a0 = (i / n) * Math.PI * 2 + t * 0.6;
      ctx.strokeStyle = i % 2 ? p.accent[1] : p.accent[0];
      ctx.lineWidth = w * 0.9;
      ctx.beginPath();
      ctx.arc(cx, cy, rr + w * 0.9, a0, a0 + (Math.PI * 2) / n);
      ctx.stroke();
    }
    ctx.strokeStyle = p.accent[2];
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.3);
    for (let i = 0; i < 3; i++) {
      const y = cy - r * 0.35 + i * r * 0.35;
      const run = ((t * 1.5 + i * 0.3) % 1) * w * 2;
      ctx.beginPath();
      ctx.moveTo(cx - rr - w * (2.2 + i) - run, y);
      ctx.lineTo(cx - rr - w * 1.2 - run, y);
      ctx.stroke();
    }
  },
  notes(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 3; i++) {
      const k = (t * 0.4 + i / 3) % 1;
      const [x0, y0] = around(cx, cy, rr + w, -0.3 + i * 0.25);
      const x = x0 + k * w * 2 + Math.sin(k * 6) * w * 0.5;
      const y = y0 - k * r * 0.8;
      ctx.globalAlpha = 1 - k;
      ctx.fillStyle = p.accent[i % 2];
      ctx.strokeStyle = p.accent[i % 2];
      ctx.lineWidth = Math.max(1, w * 0.25);
      ctx.beginPath();
      oval(ctx, x, y, w * 0.55, w * 0.4, -0.4);
      ctx.fill();
      ctx.beginPath();
      ctx.moveTo(x + w * 0.45, y);
      ctx.lineTo(x + w * 0.45, y - w * 1.8);
      ctx.quadraticCurveTo(x + w * 1.3, y - w * 1.4, x + w * 1.1, y - w * 0.8);
      ctx.stroke();
    }
  },
  gems(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 4; i++) {
      const a = -Math.PI / 2 + i * (Math.PI / 2);
      const [x, y] = around(cx, cy, rr, a);
      const s = w * 1.15;
      ctx.fillStyle = p.accent[i];
      ctx.shadowColor = p.accent[i];
      ctx.shadowBlur = w * 1.5;
      ctx.beginPath();
      ctx.moveTo(x, y - s);
      ctx.lineTo(x + s * 0.85, y);
      ctx.lineTo(x, y + s);
      ctx.lineTo(x - s * 0.85, y);
      ctx.closePath();
      ctx.fill();
      ctx.shadowBlur = 0;
      ctx.fillStyle = 'rgba(255, 255, 255, 0.55)';
      ctx.beginPath();
      ctx.moveTo(x, y - s);
      ctx.lineTo(x + s * 0.4, y - s * 0.2);
      ctx.lineTo(x - s * 0.4, y - s * 0.2);
      ctx.closePath();
      ctx.fill();
      if (((t * 0.5 + i * 0.25) % 1) < 0.15) glint(ctx, x + s * 0.3, y - s * 0.4, s);
    }
  },
  snow(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.2 + i / 6) % 1;
      const a = -Math.PI / 2 + (i - 2.5) * 0.55;
      const [x0, y0] = around(cx, cy, rr + w * 1.2, a);
      const x = x0 + Math.sin(k * 6 + i) * w * 0.6;
      const y = y0 + k * w * 3;
      const s = w * (0.6 + (i % 3) * 0.25);
      ctx.globalAlpha = 1 - k * 0.6;
      ctx.strokeStyle = p.accent[0];
      ctx.lineWidth = Math.max(1, w * 0.18);
      for (let j = 0; j < 3; j++) {
        const b = (j / 3) * Math.PI + k;
        ctx.beginPath();
        ctx.moveTo(x - Math.cos(b) * s, y - Math.sin(b) * s);
        ctx.lineTo(x + Math.cos(b) * s, y + Math.sin(b) * s);
        ctx.stroke();
      }
    }
  },
  ears(ctx, p, cx, cy, r, rr, w, t) {
    const twitch = Math.max(0, Math.sin(t * 2.5)) ** 8 * 0.25;
    for (const side of [-1, 1]) {
      const a = -Math.PI / 2 + side * 0.62;
      const [x, y] = around(cx, cy, rr, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.PI / 2 + side * twitch);
      const s = w * 2.1;
      ctx.fillStyle = p.ring[1];
      ctx.beginPath();
      ctx.moveTo(-s * 0.75, s * 0.2);
      ctx.quadraticCurveTo(-s * 0.2, -s * 1.3, 0, -s * 1.4);
      ctx.quadraticCurveTo(s * 0.2, -s * 1.3, s * 0.75, s * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.moveTo(-s * 0.38, s * 0.05);
      ctx.quadraticCurveTo(0, -s * 0.95, s * 0.38, s * 0.05);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    }
  },
  horns(ctx, p, cx, cy, r, rr, w, t) {
    for (const side of [-1, 1]) {
      const a = -Math.PI / 2 + side * 0.55;
      const [x, y] = around(cx, cy, rr, a);
      const g = ctx.createLinearGradient(x, y, x + side * w * 2, y - w * 3);
      g.addColorStop(0, p.accent[0]);
      g.addColorStop(1, p.accent[1]);
      ctx.fillStyle = g;
      ctx.shadowColor = p.glow;
      ctx.shadowBlur = w * (1 + 0.5 * Math.sin(t * 3));
      ctx.beginPath();
      ctx.moveTo(x - side * w * 1.3, y + w * 0.6);
      ctx.quadraticCurveTo(x - side * w * 0.2, y - w * 2.2, x + side * w * 2.6, y - w * 4.2);
      ctx.quadraticCurveTo(x + side * w * 0.9, y - w * 1.6, x + side * w * 1.4, y + w * 0.7);
      ctx.closePath();
      ctx.fill();
      // A light along its edge
      ctx.strokeStyle = 'rgba(255, 220, 220, 0.6)';
      ctx.lineWidth = Math.max(1, w * 0.18);
      ctx.beginPath();
      ctx.moveTo(x - side * w * 0.6, y - w * 0.2);
      ctx.quadraticCurveTo(x + side * w * 0.2, y - w * 2.2, x + side * w * 2.4, y - w * 3.9);
      ctx.stroke();
    }
  },
  halo(ctx, p, cx, cy, r, rr, w, t) {
    const y = cy - rr - w * 2.2 + Math.sin(t * 2) * w * 0.4;
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = w * 0.6;
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 3;
    ctx.beginPath();
    oval(ctx, cx, y, r * 0.62, r * 0.17, 0);
    ctx.stroke();
    ctx.shadowBlur = 0;
    glint(ctx, cx + Math.cos(t * 1.5) * r * 0.62, y + Math.sin(t * 1.5) * r * 0.17, w * 1.4);
  },
  glitch(ctx, p, cx, cy, r, rr, w, t) {
    // The ring twice more, shifted in its two colours, jumping now and then
    const jump = ((t * 1.7) % 1) < 0.15 ? 1.6 : 0.9;
    ctx.globalCompositeOperation = 'lighter';
    ctx.lineWidth = w * 0.7;
    ctx.strokeStyle = p.accent[0];
    ctx.beginPath();
    ctx.arc(cx - w * 0.6 * jump, cy, rr, 0, Math.PI * 2);
    ctx.stroke();
    ctx.strokeStyle = p.accent[1];
    ctx.beginPath();
    ctx.arc(cx + w * 0.6 * jump, cy + w * 0.2 * jump, rr, 0, Math.PI * 2);
    ctx.stroke();
    ctx.globalCompositeOperation = 'source-over';
    // Slices of the ring pushed sideways, and broken bars beside it
    for (let i = 0; i < 3; i++) {
      const a = ((t * 0.7 + i * 0.37) % 1) * Math.PI * 2;
      const [x, y] = around(cx, cy, rr, a);
      ctx.fillStyle = p.accent[i % 2];
      ctx.fillRect(x - w * 0.9 + (i % 2 ? w : -w) * jump, y - w * 0.3, w * 1.8, w * 0.6);
    }
    ctx.fillStyle = p.accent[Math.floor(t * 3) % 2];
    const by = cy - rr * 0.6 + ((t * 0.9) % 1) * rr * 1.2;
    ctx.fillRect(cx + rr + w * 0.4, by, w * 2.4 * jump, w * 0.45);
    ctx.fillRect(cx - rr - w * 2.6, by + w * 2.5, w * 1.8 * jump, w * 0.4);
  },
  rays(ctx, p, cx, cy, r, rr, w, t) {
    const n = 16;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2 + t * 0.25;
      const len = w * (i % 2 ? 1.1 : 1.9) * (0.85 + 0.15 * Math.sin(t * 3 + i));
      const [x0, y0] = around(cx, cy, rr + w * 0.7, a);
      const [x1, y1] = around(cx, cy, rr + w * 0.7 + len, a);
      ctx.strokeStyle = p.accent[i % 2];
      ctx.lineCap = 'round';
      ctx.lineWidth = Math.max(1, w * (i % 2 ? 0.3 : 0.45));
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
  },
};

/**
 * The frame around a picture of radius `r` at (cx, cy), `t` seconds into its motion (0 for a still
 * picture): a ring in the nameplate's colours with its light, and what decorates it.
 */
export function drawFrame(ctx, plate, cx, cy, r, t = 0) {
  if (!plate) return;
  const w = Math.max(3, r * 0.16);
  const rr = r + w * 0.55;
  ctx.save();
  if (plate.deco === 'steps') {
    // A ring of little squares, as a game of old drew one
    const n = Math.max(16, Math.round(r * 0.9));
    ctx.shadowColor = plate.glow;
    ctx.shadowBlur = r * 0.25;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2;
      ctx.fillStyle = plate.accent[(i + Math.floor(t * 6)) % plate.accent.length];
      const s = w * 0.95;
      ctx.fillRect(Math.round(cx + Math.cos(a) * rr - s / 2), Math.round(cy + Math.sin(a) * rr - s / 2), s, s);
    }
    ctx.restore();
    return;
  }
  // The ring, in its colours, turning slowly, with its light behind it
  ctx.shadowColor = plate.glow;
  ctx.shadowBlur = r * 0.45;
  const g = roundGradient(ctx, -Math.PI / 2 + t * 0.6, cx, cy, rr);
  plate.ring.forEach((c, i) => g.addColorStop(i / (plate.ring.length - 1), c));
  ctx.strokeStyle = g;
  ctx.lineWidth = w;
  ctx.beginPath();
  ctx.arc(cx, cy, rr, 0, Math.PI * 2);
  ctx.stroke();
  ctx.shadowBlur = 0;
  const deco = DECO[plate.deco];
  if (deco) {
    ctx.save();
    deco(ctx, plate, cx, cy, r, rr, w, t);
    ctx.restore();
  }
  ctx.restore();
}

/** The name in its nameplate's colours (or plain `fallback`), set already in ctx.font, at (x, y). */
export function fillName(ctx, plate, text, x, y, fallback = '#f3f1ff') {
  if (!plate) {
    ctx.fillStyle = fallback;
    ctx.fillText(text, x, y);
    return;
  }
  const w = ctx.measureText(text).width;
  const left = ctx.textAlign === 'center' ? x - w / 2 : ctx.textAlign === 'right' ? x - w : x;
  const g = ctx.createLinearGradient(left, 0, left + w, 0);
  plate.text.forEach((c, i) => g.addColorStop(plate.text.length === 1 ? 0 : i / (plate.text.length - 1), c));
  ctx.save();
  ctx.shadowColor = plate.glow;
  ctx.shadowBlur = 10;
  ctx.fillStyle = g;
  ctx.fillText(text, x, y);
  ctx.restore();
}
