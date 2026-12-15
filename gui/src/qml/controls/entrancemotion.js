// GENERATED from web/js/entrancemotion.js (the same text without `export`, as a QML library):
// change that file, then run: node scripts/emotes/copy-motion.mjs
.pragma library

// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances (docs/entrances.md): when somebody comes into a room, everybody sees them arrive over the
// game picture in the way they chose, with its sound: their picture and name on the entrance's own
// banner, with its light, drawings and bits. Pure functions of time, so that the app
// (gui/src/qml/controls/EntranceView.qml, through its generated copy), the page and the phones'
// display move them the same.
//
// entranceFrame(id, t, seed, name, accent) gives, for t seconds since the entrance began, what to
// draw, in units u (the banner's height, LAYOUT) around the entrance's middle, y down:
//   dim, vig        how dark the scene goes behind it, all over and at its edges (0..1)
//   flash           {o, c}: the whole view washed with a colour
//   shake           {x, y}: everything moved by this
//   back, front     pieces behind and in front of everything else, in the scene
//   group           {x, y, r, s, o}: the banner with the picture and the name, moved, turned
//                   (degrees), scaled and faded as one; its pieces (gback behind the plate, gmid on
//                   it, gfront over the picture and the name) move with it
//   plate           {a, x, w, h, o, sx, sy, reveal, from, edge, sheen, wash, ghosts}: the banner's
//                   drawing a, shown from `from` ('left' or 'center') as far as `reveal` (0..1), a
//                   light on the edge being shown (edge {o, c}), a light sweeping over it (sheen
//                   {p, o}), a colour over it (wash {o, c}), copies of other drawings beside it
//                   (ghosts [{a, dx, dy, o}])
//   avatar          {x, y, d, o, s, r, shape ('round', 'square'), pixels (0: sharp), ring {c, w, p, o}}
//   title           {x, y, size, font ('sans', 'pixel', 'look': the look's own face), track, o, fill (colours top to bottom), glow
//                   {c, o, r}, shadow {dx, dy, c, o}, letters [{o, dx, dy, s, r, ch}] (ch: shown for a
//                   moment instead of the letter), cursor {o, at} (after `at` letters), sub {text, o,
//                   dx, dy, c, track, font}}
// A piece is an art piece {a, x, y, w, h, r, o, sx, sy} of the entrance's drawings, or one the app
// draws: glow {x, y, w, h, c, o}, shaft {x1, y1, w1, x2, y2, w2, c, o}, streak {x, y, len, r, w, c, o}
// (its head at x, y, its tail toward r + 180 degrees), ring {x, y, d, w, c, o, a0, a1}, line {pts, w,
// c, o}, confetti {x, y, s, r, sx, c, dk, o}, dot {x, y, s, c, o}, glint {x, y, s, r, c, o}, bulb {x,
// y, s, c, o}, pix {x, y, s, c, o}, heart {x, y, s, r, c, o}.

/** How long an entrance lasts. */
const ENTRANCE_SECONDS = 3.8;

/** Where things sit, in u: the picture on the left, the name beside it, the plate behind both. */
const LAYOUT = {
  plateX: 0.3,
  avatar: { x: -2.3, d: 1.3 },
  title: { x: -1.42, y: 0.12, size: 0.58, max: 3.95 },
  sub: { y: -0.3, size: 0.15 },
};

const ENTRANCES = [
  { id: 'hello', name: 'Pop in', premium: false, color: '#8c52ff', plate: { w: 5.7, h: 1.16 } },
  { id: 'spotlight', name: 'Spotlight', premium: true, color: '#ffd84d', plate: { w: 5.9, h: 1.4 } },
  { id: 'warp', name: 'Warp', premium: true, color: '#5ff0ff', plate: { w: 5.9, h: 1.3 } },
  { id: 'royal', name: 'Royal', premium: true, color: '#ffd23f', plate: { w: 6.6, h: 1.5 } },
  { id: 'thunder', name: 'Thunder', premium: true, color: '#7cc8ff', plate: { w: 5.9, h: 1.3 } },
  { id: 'ninja', name: 'Ninja', premium: true, color: '#ff4d5e', plate: { w: 6.2, h: 1.45 } },
  { id: 'pixel', name: 'Pixel', premium: true, color: '#ff3b5c', plate: { w: 5.9, h: 1.4 } },
  // Kindred: earned, never sold (Bring your friends); a supporter has it only by earning it too
  { id: 'kindred', name: 'Kindred', premium: true, earned: true, color: '#f0469b', plate: { w: 5.8, h: 1.24 } },
];

/** The entrances that came as data (below), by id. */
const DATA_ENTRANCES = new Map();
let entranceSource = null;
let entranceCache = null;

/** An entrance that is earned and never sold (Kindred): no Ko-fi item, and a supporter needs its proof too. */
function entranceEarned(id) {
  const e = ENTRANCES.find((x) => x.id === id);
  return !!(e && e.earned);
}

/** The entrance of an id, or the free one for an id this version does not know. */
function entranceOf(id) {
  return ENTRANCES.find((e) => e.id === id) || DATA_ENTRANCES.get(id) || ENTRANCES[0];
}

// ------------------------------------------------------------------ entrances that come as data

/**
 * The entrances after the ones above (every look's own) come as data: the entrance's signed file
 * (docs/entrances.md) names it and its look, a style of this file's (STYLES: cafe, beam, drop, rise, mist, flicker,
 * ember, stamp, swing, assemble, deal; or one of the approved scenes, SCENES) with the colours it takes ("palette":
 * by the style's names, or for a scene "#its colour": "#the look's"), the line over the name ("sub", the look's own words),
 * the plate's size, and carries its drawings, its sound and the look's typeface (the title's font is then
 * "look": the app shows it in that face). So a new look's entrance needs no new app.
 */
const HEX6 = /^#[0-9a-f]{6}$/i;
const ID = /^[a-z0-9-]{1,32}$/;

/** An entrance file's JSON as an entrance of this list, or null. */
function entranceData(json) {
  if (!json || typeof json !== 'object' || !ID.test(json.id) || ENTRANCES.some((e) => e.id === json.id)) return null;
  if (typeof json.name !== 'string' || !json.name.trim() || json.name.length > 40) return null;
  if (typeof json.style !== 'string' || !/^[a-z]{1,24}$/.test(json.style)) return null;
  // the style's colours by their names, and for an approved scene used as a style its own colours turned
  // into the look's ("#rrggbb": "#rrggbb")
  const palette = {};
  const recolor = {};
  if (json.palette !== undefined) {
    if (!json.palette || typeof json.palette !== 'object' || Array.isArray(json.palette)) return null;
    const pairs = Object.entries(json.palette);
    if (pairs.length > 32) return null;
    for (const [k, c] of pairs) {
      if (!HEX6.test(c)) return null;
      if (HEX6.test(k)) recolor[k.toLowerCase()] = c.toLowerCase();
      else if (/^[a-z][a-z0-9]{0,23}$/.test(k)) palette[k] = c.toLowerCase();
      else return null;
    }
  }
  const pl = json.plate;
  if (!pl || !(pl.w >= 3 && pl.w <= 7.2) || !(pl.h >= 0.8 && pl.h <= 1.8)) return null;
  const sub = json.sub === undefined ? '' : json.sub;
  if (typeof sub !== 'string' || sub.length > 32) return null;
  const color = json.color === undefined ? '#8c52ff' : json.color;
  if (!HEX6.test(color)) return null;
  const look = json.look === undefined ? '' : json.look;
  if (look !== '' && !ID.test(look)) return null;
  return {
    id: json.id, name: json.name.trim(), premium: true, data: true, earned: false, look, color, style: json.style,
    palette, recolor, sub: sub.trim(), plate: { w: pl.w, h: pl.h },
  };
}

/** The entrances that came as data, from their files' JSON (replacing the ones before). Returns allEntrances(). */
function setEntranceData(list) {
  if (list === entranceSource) return allEntrances();
  entranceSource = list;
  DATA_ENTRANCES.clear();
  entranceCache = null;
  for (const json of Array.isArray(list) ? list : []) addEntranceData(json);
  return allEntrances();
}

/** One entrance's data from its file's JSON. Whether it was taken. */
function addEntranceData(json) {
  const e = entranceData(json);
  if (!e) return false;
  DATA_ENTRANCES.set(e.id, e);
  entranceCache = null;
  return true;
}

/** Every entrance this app knows: its own, then those that came as data (by name). */
function allEntrances() {
  if (!entranceCache) entranceCache = ENTRANCES.concat([...DATA_ENTRANCES.values()].sort((a, b) => a.name.localeCompare(b.name)));
  return entranceCache;
}

// ------------------------------------------------------------------ easing and chance

function clamp(v, a = 0, b = 1) {
  return v < a ? a : v > b ? b : v;
}
function lerp(a, b, p) {
  return a + (b - a) * p;
}
/** How far t is from a to b, 0..1. */
function seg(t, a, b) {
  return clamp((t - a) / (b - a));
}
function outCubic(p) {
  const c = clamp(p) - 1;
  return c * c * c + 1;
}
function outQuint(p) {
  const c = clamp(p) - 1;
  return c * c * c * c * c + 1;
}
function inCubic(p) {
  const c = clamp(p);
  return c * c * c;
}
function inQuad(p) {
  const c = clamp(p);
  return c * c;
}
function inOut(p) {
  const c = clamp(p);
  return c < 0.5 ? 4 * c * c * c : 1 - Math.pow(-2 * c + 2, 3) / 2;
}
function outBack(p, k = 1.70158) {
  const c = clamp(p) - 1;
  return 1 + (k + 1) * c * c * c + k * c * c;
}
function inBack(p, k = 1.70158) {
  const c = clamp(p);
  return (k + 1) * c * c * c - k * c * c;
}
/** A spring settling at 1: it overshoots and rings f times over p's way, damped by d. */
function spring(p, f = 1.4, d = 6) {
  if (p <= 0) return 0;
  if (p >= 1) return 1;
  return 1 - Math.exp(-d * p) * Math.cos(2 * Math.PI * f * p);
}
/** A bump around time c, w wide. */
function pulse(t, c, w) {
  const x = (t - c) / w;
  return Math.exp(-x * x);
}
/** A number 0..1 for an integer, the same on every system. */
function hash(n) {
  let x = Math.imul((n | 0) ^ 0x9e3779b9, 0x85ebca6b);
  x ^= x >>> 13;
  x = Math.imul(x, 0xc2b2ae35);
  x ^= x >>> 16;
  return (x >>> 0) / 4294967296;
}
/** Numbers 0..1, the same for the same seed and stream (mulberry32). */
function rng(seed, stream) {
  let a = Math.imul((seed | 0) + 0x632be5ab, 2654435761) ^ Math.imul((stream | 0) + 1, 40503);
  return () => {
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
/** Where something thrown is after tau seconds: speed v0, pulled by g, slowed by air (k). */
function thrown(p0, v0, g, k, tau) {
  if (k <= 0) return p0 + v0 * tau + 0.5 * g * tau * tau;
  const vt = g / k;
  return p0 + vt * tau + ((v0 - vt) * (1 - Math.exp(-k * tau))) / k;
}
const DEG = Math.PI / 180;

// ------------------------------------------------------------------ bits used by several

/** Confetti thrown from x, y at t0: turning, fluttering (sx), darker while seen edge on (dk). */
function confetti(list, R, n, t, t0, x, y, o) {
  const tau = t - t0;
  for (let i = 0; i < n; i++) {
    const a = lerp(o.a0, o.a1, R()) * DEG;
    const v = lerp(o.v0, o.v1, R());
    const s = lerp(0.075, 0.14, R());
    const c = o.colors[Math.floor(R() * o.colors.length)];
    const spin = lerp(-540, 540, R());
    const flip = lerp(6, 14, R());
    const ph = R() * 6.283;
    const life = lerp(1.7, 2.7, R());
    const sway = lerp(0.08, 0.2, R());
    const ox = (R() - 0.5) * 0.35;
    const oy = (R() - 0.5) * 0.35;
    if (tau <= 0 || tau >= life) continue;
    const sx = Math.cos(ph + flip * tau);
    list.push({
      k: 'confetti',
      x: thrown(x + ox, Math.cos(a) * v, 0, 2.6, tau) + Math.sin(ph + tau * 4) * sway * seg(tau, 0.3, 1),
      y: thrown(y + oy, Math.sin(a) * v, 4.2, 2.6, tau),
      s,
      r: ph * 57 + spin * tau,
      sx,
      c,
      dk: 1 + 0.8 * (1 - Math.abs(sx)),
      o: 1 - seg(tau, life - 0.55, life),
    });
  }
}

/** Stars that twinkle once each, between t0 and t1, along the top and bottom of a box. */
function twinkles(list, R, n, t, t0, t1, box, c, size) {
  for (let i = 0; i < n; i++) {
    const at = lerp(t0, t1, R());
    const dur = lerp(0.45, 0.8, R());
    const x = lerp(box.x0, box.x1, R());
    const top = R() < 0.5;
    const y = top ? lerp(box.y0, box.y0 + 0.22, R()) : lerp(box.y1 - 0.22, box.y1, R());
    const s = size * lerp(0.6, 1.15, R());
    const r0 = R() * 40;
    const p = seg(t, at - dur / 2, at + dur / 2);
    if (p <= 0 || p >= 1) continue;
    list.push({ k: 'glint', x, y, s: s * Math.sin(Math.PI * p), r: r0 + 70 * p, c, o: 1 });
  }
}

/** Sparks thrown out from a point (spread wide), falling, their tails along their way. */
function sparks(list, R, n, t, t0, x, y, o) {
  const tau = t - t0;
  const g = o.g === undefined ? 9 : o.g;
  for (let i = 0; i < n; i++) {
    const a = lerp(o.a0, o.a1, R()) * DEG;
    const v = lerp(o.v0, o.v1, R());
    const life = lerp(0.35, o.life || 0.8, R());
    const c = o.colors[Math.floor(R() * o.colors.length)];
    const ox = (R() - 0.5) * (o.spread || 0);
    if (tau <= 0 || tau >= life) continue;
    const vx = Math.cos(a) * v;
    const vy = Math.sin(a) * v;
    const nvx = vx * Math.exp(-3 * tau);
    const nvy = (vy - g / 3) * Math.exp(-3 * tau) + g / 3;
    list.push({
      k: 'streak',
      x: thrown(x + ox, vx, 0, 3, tau),
      y: thrown(y, vy, g, 3, tau),
      len: clamp(Math.hypot(nvx, nvy) * 0.045, 0.04, 0.4),
      r: Math.atan2(nvy, nvx) / DEG,
      w: o.w || 0.03,
      c,
      o: 1 - seg(tau, life * 0.5, life),
    });
  }
}

/** A jagged line from one point to another, for lightning: n pieces, amp u to the sides. */
function zap(R, x1, y1, x2, y2, n, amp) {
  const pts = [x1, y1];
  const dx = x2 - x1;
  const dy = y2 - y1;
  const len = Math.hypot(dx, dy) || 1;
  const nx = -dy / len;
  const ny = dx / len;
  for (let i = 1; i < n; i++) {
    const p = i / n;
    const off = (R() - 0.5) * 2 * amp * Math.sin(Math.PI * p);
    pts.push(x1 + dx * p + nx * off, y1 + dy * p + ny * off);
  }
  pts.push(x2, y2);
  return pts;
}

// ------------------------------------------------------------------ the pixel font (Pixel)

// 5x7 letters, row by row: A-Z, 0-9 and some marks; small letters are shown as capitals
const GLYPHS = {
  A: '.###.|#...#|#...#|#####|#...#|#...#|#...#', B: '####.|#...#|#...#|####.|#...#|#...#|####.',
  C: '.###.|#...#|#....|#....|#....|#...#|.###.', D: '####.|#...#|#...#|#...#|#...#|#...#|####.',
  E: '#####|#....|#....|####.|#....|#....|#####', F: '#####|#....|#....|####.|#....|#....|#....',
  G: '.###.|#...#|#....|#.###|#...#|#...#|.####', H: '#...#|#...#|#...#|#####|#...#|#...#|#...#',
  I: '.###.|..#..|..#..|..#..|..#..|..#..|.###.', J: '..###|...#.|...#.|...#.|...#.|#..#.|.##..',
  K: '#...#|#..#.|#.#..|##...|#.#..|#..#.|#...#', L: '#....|#....|#....|#....|#....|#....|#####',
  M: '#...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#', N: '#...#|#...#|##..#|#.#.#|#..##|#...#|#...#',
  O: '.###.|#...#|#...#|#...#|#...#|#...#|.###.', P: '####.|#...#|#...#|####.|#....|#....|#....',
  Q: '.###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#', R: '####.|#...#|#...#|####.|#.#..|#..#.|#...#',
  S: '.####|#....|#....|.###.|....#|....#|####.', T: '#####|..#..|..#..|..#..|..#..|..#..|..#..',
  U: '#...#|#...#|#...#|#...#|#...#|#...#|.###.', V: '#...#|#...#|#...#|#...#|#...#|.#.#.|..#..',
  W: '#...#|#...#|#...#|#.#.#|#.#.#|#.#.#|.#.#.', X: '#...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#',
  Y: '#...#|#...#|.#.#.|..#..|..#..|..#..|..#..', Z: '#####|....#|...#.|..#..|.#...|#....|#####',
  0: '.###.|#...#|#..##|#.#.#|##..#|#...#|.###.', 1: '..#..|.##..|..#..|..#..|..#..|..#..|.###.',
  2: '.###.|#...#|....#|...#.|..#..|.#...|#####', 3: '####.|....#|....#|.###.|....#|....#|####.',
  4: '...#.|..##.|.#.#.|#..#.|#####|...#.|...#.', 5: '#####|#....|####.|....#|....#|#...#|.###.',
  6: '.###.|#....|#....|####.|#...#|#...#|.###.', 7: '#####|....#|...#.|..#..|.#...|.#...|.#...',
  8: '.###.|#...#|#...#|.###.|#...#|#...#|.###.', 9: '.###.|#...#|#...#|.####|....#|....#|.###.',
  '-': '.....|.....|.....|#####|.....|.....|.....', '.': '.....|.....|.....|.....|.....|.##..|.##..',
  '!': '..#..|..#..|..#..|..#..|..#..|.....|..#..', '?': '.###.|#...#|....#|...#.|..#..|.....|..#..',
  "'": '..#..|..#..|.#...|.....|.....|.....|.....', _: '.....|.....|.....|.....|.....|.....|#####',
  ' ': '.....|.....|.....|.....|.....|.....|.....',
};

function glyph(ch) {
  const g = GLYPHS[ch] || GLYPHS[ch.toUpperCase()];
  if (!g) return null;
  const cells = [];
  g.split('|').forEach((row, y) => {
    for (let x = 0; x < 5; x++) if (row[x] === '#') cells.push([x, y]);
  });
  return cells;
}

/** Whether a text can be written in the pixel font. */
function pixelReady(text) {
  return Array.from(text || '').every((ch) => !!(GLYPHS[ch] || GLYPHS[ch.toUpperCase()]));
}

/** A text in the pixel font: for each letter its left edge and its cells, in cells (7 high), and the width. */
function pixelText(text) {
  const letters = [];
  let x = 0;
  for (const ch of Array.from(text || '')) {
    letters.push({ x, cells: glyph(ch) || [] });
    x += ch === ' ' ? 4 : 6;
  }
  return { letters, w: Math.max(0, x - 1) };
}

// ------------------------------------------------------------------ the frame

function blank(def, name, accent) {
  const n = Array.from(name || '').length;
  return {
    dim: 0,
    vig: 0,
    flash: { o: 0, c: '#ffffff' },
    shake: { x: 0, y: 0 },
    back: [],
    front: [],
    group: { x: 0, y: 0, r: 0, s: 1, o: 1 },
    gback: [],
    gmid: [],
    gfront: [],
    plate: {
      a: 'plate', x: LAYOUT.plateX, w: def.plate.w, h: def.plate.h, o: 1, sx: 1, sy: 1, reveal: 1, from: 'left',
      edge: { o: 0, c: accent }, sheen: { p: 0, o: 0 }, wash: { o: 0, c: '#ffffff' }, ghosts: [],
    },
    avatar: {
      x: LAYOUT.avatar.x, y: 0, d: LAYOUT.avatar.d, o: 1, s: 1, r: 0, shape: 'round', pixels: 0,
      ring: { c: accent, w: 0.06, p: 1, o: 1 },
    },
    title: {
      x: LAYOUT.title.x, y: LAYOUT.title.y, size: LAYOUT.title.size, font: 'sans', track: 0.01, o: 1,
      fill: ['#ffffff', '#ffffff'], glow: { c: accent, o: 0, r: 0.16 }, shadow: { dx: 0, dy: 0.03, c: '#000000', o: 0.5 },
      letters: Array.from({ length: n }, () => ({ o: 1, dx: 0, dy: 0, s: 1, r: 0, ch: '' })),
      cursor: { o: 0, at: 0 },
      sub: { text: 'JOINED THE ROOM', o: 1, dx: 0, dy: 0, c: accent, track: 0.045, font: 'sans' },
    },
  };
}

/** Each letter of the name, i from the left, at p (0..1) of its own way from start + i * step on. */
function eachLetter(T, t, start, step, dur, fn) {
  T.letters.forEach((L, i) => fn(L, seg(t, start + i * step, start + i * step + dur), i));
}

// ------------------------------------------------------------------ Pop in (free)

function hello(f, t, seed, A) {
  const ax = LAYOUT.avatar.x;
  // A light where the picture is born, and two rings going out from it
  const b = seg(t, 0, 0.55);
  if (b < 1) f.back.push({ k: 'glow', x: ax, y: 0, w: lerp(0.5, 3.8, outCubic(b)), h: lerp(0.5, 3.8, outCubic(b)), c: A, o: 0.9 * (1 - b) });
  const w1 = seg(t, 0.05, 0.75);
  if (w1 > 0 && w1 < 1) f.front.push({ k: 'ring', x: ax, y: 0, d: lerp(0.9, 4.8, outCubic(w1)), w: lerp(0.1, 0.012, w1), c: A, o: 0.9 * (1 - w1), a0: 0, a1: 360 });
  const w2 = seg(t, 0.14, 0.85);
  if (w2 > 0 && w2 < 1) f.front.push({ k: 'ring', x: ax, y: 0, d: lerp(0.7, 3.4, outCubic(w2)), w: lerp(0.05, 0.008, w2), c: '#ffffff', o: 0.75 * (1 - w2), a0: 0, a1: 360 });

  const letterOut = (i) => seg(t, 3.1 + i * 0.012, 3.28 + i * 0.012);
  const plateOut = inCubic(seg(t, 3.2, 3.52));
  const picOut = seg(t, 3.44, 3.72);

  // The picture springs up, its ring drawn round it
  const ap = seg(t, 0.03, 0.85);
  f.avatar.s = t < 3.44 ? spring(ap, 1.25, 5.5) : 1 - inBack(picOut, 2.4);
  f.avatar.o = clamp(ap * 6) * (1 - seg(t, 3.64, 3.72));
  f.avatar.ring = { c: A, w: 0.07, p: outCubic(seg(t, 0.18, 0.8)), o: 1 };
  const pop = seg(t, 3.62, 3.8);
  if (pop > 0 && pop < 1) f.front.push({ k: 'glow', x: ax, y: 0, w: lerp(0.4, 2.2, outCubic(pop)), h: lerp(0.4, 2.2, outCubic(pop)), c: A, o: 0.7 * (1 - pop) });

  // The glass plate grows out of it, a light on its growing edge; later a light runs over the glass
  const rp = outQuint(seg(t, 0.2, 0.84));
  const P = f.plate;
  P.from = 'left';
  P.reveal = rp * (1 - plateOut);
  P.o = clamp(rp * 5);
  P.edge = { o: (rp > 0.01 && rp < 0.99) || (plateOut > 0.01 && plateOut < 0.99) ? 1 : 0, c: A };
  P.sheen = { p: seg(t, 0.95, 1.75), o: 0.6 };

  // The name: the line above slides in, the letters rise one after another
  const T = f.title;
  T.fill = ['#ffffff', '#ece6ff'];
  T.glow = { c: A, o: 0.5, r: 0.16 };
  const sp = outCubic(seg(t, 0.42, 0.8));
  T.sub.o = sp * (1 - letterOut(0));
  T.sub.dx = (1 - sp) * -0.3;
  eachLetter(T, t, 0.52, 0.04, 0.55, (L, p, i) => {
    const q = letterOut(i);
    L.o = clamp(p * 3) * (1 - q);
    L.dy = (1 - outBack(p, 2.2)) * 0.42 - q * 0.2;
    L.s = lerp(0.55, 1, outBack(p, 1.6));
  });

  // Confetti out of the picture, and stars along the plate
  confetti(f.front, rng(seed, 1), 48, t, 0.24, ax, -0.1, {
    a0: -172, a1: -8, v0: 3.4, v1: 8.2, colors: [A, '#ffd84d', '#ff5fa2', '#5ff0ff', '#8c52ff', '#ffffff', '#34d399'],
  });
  twinkles(f.front, rng(seed, 2), 8, t, 1.0, 3.0, { x0: -1.6, x1: 3.1, y0: -0.78, y1: 0.78 }, '#ffffff', 0.26);
  f.group.y = Math.sin((t - 0.8) * 2.2) * 0.014 * seg(t, 0.8, 1.3);
}

// ------------------------------------------------------------------ Spotlight

const SPOT_LAND = 1.0;

/** The marquee's bulbs, in the group: 15 along the top and the bottom, 2 down each end, in a ring. */
function spotlightBulbs() {
  const P = LAYOUT.plateX;
  const out = [];
  for (let i = 0; i < 15; i++) out.push([P - 2.6 + (i * 5.2) / 14, -0.56]);
  out.push([P + 2.83, -0.19], [P + 2.83, 0.19]);
  for (let i = 14; i >= 0; i--) out.push([P - 2.6 + (i * 5.2) / 14, 0.56]);
  out.push([P - 2.83, 0.19], [P - 2.83, -0.19]);
  return out;
}

function spotlight(f, t, seed) {
  const P = LAYOUT.plateX;
  const inn = outCubic(seg(t, 0, 0.4));
  const gone = seg(t, 3.25, 3.8);
  f.dim = 0.62 * inn * (1 - gone);
  f.vig = 0.9 * inn * (1 - gone);

  // Two lights from high in the corners sweep in and meet on the marquee; at the end they swing away
  const meet = inOut(seg(t, 0.1, 0.95));
  const away = inCubic(seg(t, 3.15, 3.7));
  const lo = seg(t, 0.04, 0.3) * (1 - away);
  [-1, 1].forEach((side, n) => {
    const tx = P + side * (lerp(3.8, 0.6, meet) + away * 3.4);
    const ty = lerp(1.7, 0.3, meet) + away * 0.6;
    const x1 = P + side * 6.6;
    const y1 = -5.8;
    const w2 = lerp(3.1, 2.4, meet);
    f.back.push({ k: 'shaft', x1, y1, w1: 0.32, x2: tx, y2: ty, w2, c: '#ffefc8', o: 0.2 * lo });
    f.back.push({ k: 'shaft', x1, y1, w1: 0.14, x2: tx, y2: ty, w2: w2 * 0.5, c: '#fffaf0', o: 0.16 * lo });
    f.back.push({ k: 'glow', x: x1 - side * 0.25, y: y1 + 0.35, w: 1.3, h: 1.3, c: '#ffffff', o: 0.5 * lo });
    f.back.push({ k: 'glow', x: tx, y: ty + 0.35, w: w2 * 1.35, h: 1.0, c: '#ffe2a6', o: 0.4 * lo });
    // the dust floating in the light
    const R = rng(seed, 11 + n);
    const ax = tx - x1;
    const ay = ty - y1;
    const len = Math.hypot(ax, ay);
    const nx = -ay / len;
    const ny = ax / len;
    for (let i = 0; i < 20; i++) {
      const u0 = lerp(0.3, 1.0, R());
      const v0 = R() - 0.5;
      const ph = R() * 6.283;
      const s = lerp(0.025, 0.065, R());
      const u = clamp(u0 + Math.sin(t * 0.6 + ph) * 0.04);
      const v = v0 + Math.sin(t * 0.9 + ph * 2) * 0.1;
      const wid = lerp(0.32, w2, u) * 0.85;
      f.back.push({
        k: 'dot', x: lerp(x1, tx, u) + nx * v * wid, y: lerp(y1, ty, u) + ny * v * wid, s, c: '#fff6e2',
        o: lo * (0.3 + 0.7 * (0.5 + 0.5 * Math.sin(t * 2.6 + ph * 3))),
      });
    }
  });
  // A pool of light on the floor under the marquee once the lights meet
  f.back.push({ k: 'glow', x: P, y: 1.15, w: 8, h: 1.5, c: '#ffd890', o: 0.32 * seg(t, 0.7, 1.1) * (1 - away) });

  // The marquee drops on its wires, lands, swings a little; at the end it is pulled up again
  let y;
  let r;
  const k = t - SPOT_LAND;
  if (k < 0) {
    const p = seg(t, 0.6, SPOT_LAND);
    y = -5.2 * (1 - inQuad(p));
    r = -4 * (1 - p);
  } else {
    y = -0.22 * Math.exp(-6.5 * k) * Math.abs(Math.sin(k * 11));
    r = 3 * Math.exp(-3.6 * k) * Math.sin(k * 8.5);
  }
  const up = inCubic(seg(t, 3.22, 3.7));
  f.group.y = y - 5.6 * up;
  f.group.r = r;
  f.group.o = seg(t, 0.6, 0.66);
  for (const wx of [P - 2.2, P + 2.2]) f.gback.push({ k: 'line', pts: [wx, -0.68, wx, -7], w: 0.022, c: '#4a4032', o: 0.95 });
  if (k > 0) {
    f.flash = { o: 0.2 * Math.exp(-12 * k), c: '#fff3d6' };
    f.shake = { x: 0, y: 0.05 * Math.exp(-12 * k) * Math.sin(k * 70) };
    // dust kicked off its bottom edge
    const R = rng(seed, 13);
    for (let i = 0; i < 16; i++) {
      const side = i % 2 ? 1 : -1;
      const x0 = P + side * lerp(0.4, 2.8, R());
      const v = lerp(0.6, 2.2, R());
      const life = lerp(0.6, 1.1, R());
      const s = lerp(0.08, 0.18, R());
      const vy = -lerp(0.2, 0.9, R());
      if (k >= life) continue;
      f.front.push({
        k: 'dot', x: thrown(x0, side * v, 0, 3, k), y: thrown(0.72 + y, vy, 1.2, 3, k), s: s * (1 + k), c: '#ffe8c0',
        o: 0.55 * (1 - seg(k, life * 0.3, life)),
      });
    }
  }

  // The bulbs: dark while it falls, all lit as it lands, then chasing round
  const step = Math.floor(Math.max(0, k) * 9);
  spotlightBulbs().forEach(([bx, by], i) => {
    let o = 0.28;
    if (k >= 0) o = k < 0.35 ? 1 : (i + step) % 3 === 0 ? 0.3 : 1;
    f.gmid.push({ k: 'bulb', x: bx, y: by, s: 0.15, c: '#ffe6a0', o });
  });

  f.avatar.ring = { c: '#ffd36b', w: 0.06, p: 1, o: 1 };
  const T = f.title;
  T.fill = ['#fffbea', '#ffe08a', '#d4951c'];
  T.glow = { c: '#ffb340', o: 0.55, r: 0.16 };
  T.shadow = { dx: 0, dy: 0.035, c: '#2a0d00', o: 0.85 };
  T.sub.c = '#ffe7a3';
  T.sub.o = seg(t, SPOT_LAND + 0.02, SPOT_LAND + 0.25);
  eachLetter(T, t, SPOT_LAND + 0.06, 0.045, 0.4, (L, p) => {
    L.s = lerp(1.8, 1, outBack(p, 1.3));
    L.o = clamp(p * 3);
  });
  twinkles(f.front, rng(seed, 14), 8, t, 1.2, 3.05, { x0: -2.4, x1: 3.2, y0: -0.95, y1: 0.95 }, '#fff3c4', 0.3);
}

// ------------------------------------------------------------------ Warp

const SCRAMBLE = 'ABCDEFGHJKLMNPQRSTUVWXYZ0123456789#%&@$<>/';

function scrambled(seed, n, t) {
  return SCRAMBLE[Math.floor(hash(seed * 977 + n * 131 + Math.floor(t * 30)) * SCRAMBLE.length)];
}

function warp(f, t, seed) {
  const P = LAYOUT.plateX;
  // Hyperspace: streaks rushing out of the middle, faster and longer
  const R = rng(seed, 21);
  const so = seg(t, 0, 0.12) * (1 - seg(t, 0.55, 0.85));
  for (let i = 0; i < 46; i++) {
    const a = R() * 360 * DEG;
    const r0 = lerp(0.2, 1.6, R());
    const v = lerp(4, 13, R());
    const c = ['#ffffff', '#9ff6ff', '#5ff0ff', '#b388ff'][Math.floor(R() * 4)];
    const w = lerp(0.015, 0.05, R());
    if (so <= 0) continue;
    const d = r0 + v * t * t * 1.4;
    f.back.push({
      k: 'streak', x: P + Math.cos(a) * d, y: Math.sin(a) * d * 0.62, len: lerp(0.15, 2.6, t / 0.85) * (0.5 + v / 13),
      r: Math.atan2(Math.sin(a) * 0.62, Math.cos(a)) / DEG, w, c, o: so,
    });
  }
  // A portal of arcs turning, that collapses into a flash
  const grow = outBack(seg(t, 0, 0.42), 1.4);
  const fold = inCubic(seg(t, 0.48, 0.7));
  const ps = grow * (1 - fold);
  if (ps > 0.001) {
    f.back.push({ k: 'glow', x: P, y: 0, w: 3.2 * ps, h: 3.2 * ps, c: '#7b5cff', o: 0.75 });
    f.back.push({ k: 'glow', x: P, y: 0, w: 1.4 * ps, h: 1.4 * ps, c: '#bff9ff', o: 0.9 });
    const rings = [
      [2.9, 0.05, 30, 280, 260, '#5ff0ff'], [2.3, 0.07, 200, 330, -380, '#b388ff'],
      [1.7, 0.04, 90, 300, 520, '#ffffff'], [3.4, 0.025, 0, 120, -200, '#5ff0ff'], [3.4, 0.025, 180, 300, -200, '#5ff0ff'],
    ];
    for (const [d, w, a0, a1, spin, c] of rings) {
      f.back.push({ k: 'ring', x: P, y: 0, d: d * ps, w, c, o: 0.9, a0: a0 + spin * t, a1: a1 + spin * t });
    }
  }
  const FL = 0.7;
  if (t > FL) {
    const k = t - FL;
    f.flash = { o: 0.5 * Math.exp(-9 * k), c: '#bff9ff' };
    const sw = seg(k, 0, 0.6);
    if (sw < 1) f.front.push({ k: 'ring', x: P, y: 0, d: lerp(0.3, 8, outCubic(sw)), w: lerp(0.12, 0.01, sw), c: '#9ff6ff', o: 0.9 * (1 - sw), a0: 0, a1: 360 });
  }

  // The panel: a line of light opens sideways, then up and down; it flickers and glitches in
  const pl = f.plate;
  const glitch = (a, b) => t > a && t < b;
  const qt = Math.floor(t * 30);
  pl.from = 'center';
  pl.reveal = outCubic(seg(t, 0.7, 0.82)) * (1 - outCubic(seg(t, 3.42, 3.55)));
  pl.sy = lerp(0.04, 1, outBack(seg(t, 0.82, 0.98), 1.2)) * (1 - inCubic(seg(t, 3.28, 3.42)) * 0.96);
  pl.o = t < 0.7 ? 0 : t < 1.2 ? 0.7 + 0.3 * hash(seed + qt) : 0.96 + 0.04 * hash(seed + qt);
  pl.edge = { o: t > 0.7 && t < 0.84 ? 1 : 0, c: '#bff9ff' };
  pl.wash = { o: 0.7 * (1 - seg(t, 0.82, 1.1)) * (t > 0.7 ? 1 : 0) + 0.8 * seg(t, 3.28, 3.42), c: '#bff9ff' };
  if (glitch(0.84, 1.25) || glitch(2.18, 2.3) || glitch(3.12, 3.32)) {
    const j = hash(seed * 3 + qt) - 0.5;
    const big = t > 3.1 ? 2 : 1;
    pl.ghosts = [
      { a: 'ghost-m', dx: -0.07 * big + j * 0.08, dy: 0, o: 0.55 },
      { a: 'ghost-c', dx: 0.07 * big - j * 0.08, dy: 0, o: 0.55 },
    ];
    f.group.x = j * 0.06 * big;
  }
  // a line of light scanning down the panel, again and again
  const sc = ((t - 1.0) / 1.3) % 1;
  if (t > 1.0 && t < 3.2) f.gfront.push({ k: 'glow', x: P, y: lerp(-0.6, 0.6, sc), w: 5.6, h: 0.08, c: '#c8fbff', o: 0.45 });

  // The picture flickers in, with rings of light turning round it
  const ax = LAYOUT.avatar.x;
  const aon = t < 0.88 ? 0 : t < 1.12 ? (hash(seed * 5 + qt) > 0.35 ? 1 : 0.25) : 1;
  const aoff = seg(t, 3.15, 3.3);
  f.avatar.o = aon * (1 - aoff);
  f.avatar.ring = { c: '#5ff0ff', w: 0.04, p: 1, o: 0.9 };
  const ro = seg(t, 0.85, 1.1) * (1 - aoff);
  if (ro > 0) {
    f.gfront.push({ k: 'ring', x: ax, y: 0, d: 1.62, w: 0.035, c: '#5ff0ff', o: 0.85 * ro, a0: 40 + t * 160, a1: 150 + t * 160 });
    f.gfront.push({ k: 'ring', x: ax, y: 0, d: 1.62, w: 0.035, c: '#5ff0ff', o: 0.85 * ro, a0: 220 + t * 160, a1: 330 + t * 160 });
    f.gfront.push({ k: 'ring', x: ax, y: 0, d: 1.86, w: 0.018, c: '#b388ff', o: 0.7 * ro, a0: -t * 110, a1: 70 - t * 110 });
    f.gfront.push({ k: 'ring', x: ax, y: 0, d: 1.86, w: 0.018, c: '#b388ff', o: 0.7 * ro, a0: 180 - t * 110, a1: 250 - t * 110 });
  }

  // The name: decoded letter by letter, a cursor in front of it
  const T = f.title;
  T.fill = ['#ffffff', '#c8fbff', '#5fe3f0'];
  T.glow = { c: '#4dd0e1', o: 0.75, r: 0.2 };
  T.shadow = { dx: 0, dy: 0, c: '#000000', o: 0 };
  T.track = 0.03;
  T.o = 1 - seg(t, 3.12, 3.28);
  const start = 1.0;
  const stepL = 0.055;
  let shown = 0;
  eachLetter(T, t, start, stepL, 0.2, (L, p, i) => {
    L.o = p > 0 ? 1 : 0;
    if (p > 0) shown = i + 1;
    L.ch = p > 0 && p < 1 ? scrambled(seed, i, t) : '';
  });
  const done = start + T.letters.length * stepL + 0.2;
  T.cursor = { o: t < start ? 0 : t < done ? 1 : Math.floor((t - done) * 3) % 2 === 0 ? 1 : 0, at: shown };
  const subText = 'JOINED THE ROOM';
  let sub = '';
  for (let i = 0; i < subText.length; i++) {
    const ch = subText[i];
    sub += ch === ' ' || t > 0.98 + i * 0.022 ? ch : scrambled(seed + 7, i, t);
  }
  T.sub.text = sub;
  T.sub.o = seg(t, 0.84, 0.88);
  T.sub.c = '#7fe9f5';
  T.sub.track = 0.06;

  // Bits of data rising off the panel
  const D = rng(seed, 22);
  for (let i = 0; i < 18; i++) {
    const at = lerp(1.1, 2.9, D());
    const x = P + lerp(-2.7, 2.9, D());
    const life = lerp(0.6, 1.1, D());
    const s = lerp(0.035, 0.07, D());
    const tau = t - at;
    if (tau <= 0 || tau >= life) continue;
    const blink = hash(seed + i * 17 + Math.floor(t * 12)) > 0.3 ? 1 : 0.3;
    f.gfront.push({ k: 'pix', x, y: -0.66 - tau * 0.7, s, c: '#9ff6ff', o: blink * (1 - tau / life) });
  }
  // Gone: the line it became shrinks to a point of light
  const dot = seg(t, 3.52, 3.72);
  if (dot > 0 && dot < 1) f.front.push({ k: 'glow', x: P, y: 0, w: lerp(1.2, 0.1, dot), h: lerp(1.2, 0.1, dot), c: '#bff9ff', o: 1 - dot });
}

// ------------------------------------------------------------------ Royal

function royal(f, t, seed) {
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const gone = seg(t, 3.2, 3.75);
  // Golden rays turning slowly behind, a warm light
  const ro = outCubic(seg(t, 0.05, 0.8)) * (1 - gone);
  f.back.push({ k: 'glow', x: P, y: 0, w: 8.5, h: 3.2, c: '#ffb238', o: 0.42 * ro });
  f.back.push({ a: 'rays', x: P, y: 0, w: 9, h: 9, r: t * 9, o: 0.55 * ro, sx: lerp(0.7, 1, ro), sy: lerp(0.7, 1, ro) });

  // The crimson ribbon unrolls from the middle; little lights ride its two ends
  const pl = f.plate;
  const rp = outQuint(seg(t, 0.18, 0.8));
  const back = inCubic(seg(t, 3.25, 3.6));
  pl.from = 'center';
  pl.reveal = rp * (1 - back);
  pl.o = clamp(rp * 5);
  pl.sheen = { p: t < 2.3 ? seg(t, 1.35, 2.05) : seg(t, 2.6, 3.2), o: 0.55 };
  if ((rp > 0.02 && rp < 0.985) || (back > 0.02 && back < 0.98)) {
    const half = (pl.w / 2) * pl.reveal;
    for (const s of [-1, 1]) f.gfront.push({ k: 'glint', x: P + s * half, y: 0, s: 0.5, r: t * 200, c: '#fff1b8', o: 1 });
  }

  // The picture in its golden frame, the laurel round it, then the crown drops onto it
  const ap = seg(t, 0.3, 0.72);
  const aOut = seg(t, 3.42, 3.7);
  f.avatar.s = outBack(ap, 2) * (1 - inBack(aOut));
  f.avatar.o = clamp(ap * 5) * (1 - seg(t, 3.6, 3.7));
  f.avatar.ring = { c: '#ffd36b', w: 0, p: 0, o: 0 };
  f.gfront.push({ a: 'frame', x: ax, y: 0, w: 1.58, h: 1.58, o: f.avatar.o, sx: f.avatar.s, sy: f.avatar.s });
  const lp = seg(t, 0.48, 0.95);
  const ls = lerp(0.7, 1, outBack(lp, 1.8)) * (1 - inBack(aOut));
  f.gback.push({ a: 'laurel', x: ax, y: 0.08, w: 2.3, h: 2.05, o: clamp(lp * 3) * (1 - seg(t, 3.55, 3.7)), sx: ls, sy: ls, r: (1 - outCubic(lp)) * -14 });

  const LAND = 1.12;
  const k = t - LAND;
  let cy;
  let cr;
  if (k < 0) {
    const p = seg(t, 0.82, LAND);
    cy = lerp(-3.6, -0.86, inQuad(p));
    cr = lerp(-28, -10, p);
  } else {
    cy = -0.86 - 0.13 * Math.exp(-6 * k) * Math.abs(Math.sin(k * 12));
    cr = -10 + 7 * Math.exp(-5 * k) * Math.sin(k * 11);
  }
  const lift = inCubic(seg(t, 3.15, 3.42));
  f.gfront.push({ a: 'crown', x: ax - 0.06, y: cy - lift * 1.2, w: 1.05, h: 0.8, r: cr - lift * 12, o: seg(t, 0.82, 0.86) * (1 - lift) });
  if (k > 0) {
    f.flash = { o: 0.22 * Math.exp(-10 * k), c: '#ffe7a0' };
    const R = rng(seed, 31);
    for (let i = 0; i < 10; i++) {
      const a = ((i / 10) * 360 + R() * 20) * DEG;
      const s = lerp(0.2, 0.38, R());
      const d = lerp(0.3, 1.5, outCubic(seg(k, 0, 0.55)));
      const o = 1 - seg(k, 0.25, 0.6);
      if (o <= 0) continue;
      f.gfront.push({ k: 'glint', x: ax - 0.06 + Math.cos(a) * d, y: -0.86 + Math.sin(a) * d * 0.8, s, r: a / DEG, c: '#fff1b8', o });
    }
  }

  // The name in gold, rising
  const T = f.title;
  T.fill = ['#fffaea', '#ffd76a', '#d89a1a', '#ffeaa0'];
  T.glow = { c: '#ffc23a', o: 0.45, r: 0.14 };
  T.shadow = { dx: 0, dy: 0.04, c: '#3d0710', o: 0.9 };
  T.track = 0.025;
  T.sub.c = '#ffe9a8';
  T.sub.track = 0.07;
  const tOut = seg(t, 3.15, 3.32);
  T.sub.o = seg(t, 0.85, 1.15) * (1 - tOut);
  eachLetter(T, t, 0.95, 0.05, 0.6, (L, p) => {
    L.o = clamp(p * 2.5) * (1 - tOut);
    L.dy = (1 - outCubic(p)) * 0.32;
    L.s = lerp(0.85, 1, outCubic(p));
  });

  // Gold glitter falling
  const G = rng(seed, 32);
  for (let i = 0; i < 36; i++) {
    const at = lerp(0.9, 2.7, G());
    const x = lerp(-4.2, 4.8, G());
    const v = lerp(0.8, 1.5, G());
    const s = lerp(0.08, 0.2, G());
    const ph = G() * 6.283;
    const tau = t - at;
    const life = 1.6;
    if (tau <= 0 || tau >= life) continue;
    const tw = 0.5 + 0.5 * Math.sin(tau * 9 + ph);
    f.front.push({
      k: i % 3 ? 'glint' : 'dot', x: x + Math.sin(tau * 2 + ph) * 0.15, y: -2.6 + tau * v * 2.2, s: s * (0.5 + 0.7 * tw),
      r: tau * 90, c: i % 2 ? '#ffe08a' : '#fff6d6', o: 1 - seg(tau, 1.1, life),
    });
  }
}

// ------------------------------------------------------------------ Thunder

const STRIKES = [
  { at: 0.42, x: -1.4, a: 'bolt-a', w: 1.3, sx: 1, o: 0.45 },
  { at: 0.6, x: 2.7, a: 'bolt-b', w: 1.1, sx: -1, o: 0.3 },
  { at: 0.86, x: -2.25, a: 'bolt-a', w: 1.6, sx: 1, o: 0.7, main: true },
  { at: 3.12, x: 1.6, a: 'bolt-b', w: 1.2, sx: 1, o: 0.35 },
];

function thunder(f, t, seed) {
  const P = LAYOUT.plateX;
  const inn = outCubic(seg(t, 0, 0.35));
  const gone = seg(t, 3.3, 3.8);
  f.dim = 0.5 * inn * (1 - gone);
  f.vig = 0.85 * inn * (1 - gone);

  // Rain
  const Rr = rng(seed, 41);
  const ro = seg(t, 0.15, 0.5) * (1 - gone);
  for (let i = 0; i < 48; i++) {
    const x0 = lerp(-5, 6, Rr());
    const ph = Rr();
    const v = lerp(7, 10, Rr());
    const len = lerp(0.25, 0.45, Rr());
    const y = ((ph * 6 + t * v) % 6) - 3;
    f.back.push({ k: 'streak', x: x0 + (y + 3) * 0.18, y, len, r: 80, w: 0.012, c: '#cfe6ff', o: 0.3 * ro });
  }

  // Lightning, the clouds lit from inside at each strike
  let lit = 0;
  for (const s of STRIKES) {
    const k = t - s.at;
    if (k < 0 || k > 0.16) continue;
    const on = k < 0.03 ? 1 : k < 0.055 ? 0.25 : k < 0.1 ? 1 : 1 - (k - 0.1) / 0.06;
    lit = Math.max(lit, on * s.o);
    const top = -2.2;
    const bottom = s.main ? -0.1 : lerp(-0.2, 0.5, (s.x + 3) / 6);
    f.back.push({ a: s.a, x: s.x, y: (top + bottom) / 2, w: s.w, h: bottom - top, sx: s.sx, o: on });
    f.back.push({ k: 'glow', x: s.x, y: bottom, w: 2.4, h: 1.2, c: '#bfe6ff', o: 0.7 * on });
  }
  f.flash = { o: Math.min(0.42, lit * 0.7), c: '#dcefff' };

  // Storm clouds rolling in over the top
  const co = outCubic(seg(t, 0, 0.5));
  const cgo = inCubic(seg(t, 3.3, 3.8));
  const clouds = [
    ['cloud-a', -3.3, -2.15, 4.6, 1.7, -1], ['cloud-b', 1.0, -2.45, 5.4, 1.9, 1], ['cloud-a', 4.6, -2.0, 4.0, 1.5, 1],
  ];
  for (const [a, x, y, w, h, dir] of clouds) {
    const cx = x + dir * (1 - co) * 2.5 + dir * cgo * 3 + Math.sin(t * 0.5 + x) * 0.08;
    f.back.push({ a, x: cx, y, w, h, o: 0.97 * co * (1 - cgo), sx: dir });
    f.back.push({ a: a + '-lit', x: cx, y, w, h, o: Math.min(0.7, lit * 1.1) * (1 - cgo), sx: dir });
  }

  // The steel plate slams down with the big strike
  const SLAM = 0.86;
  const k = t - SLAM;
  const g = f.group;
  if (k < 0) g.o = 0;
  else {
    const p = seg(k, 0, 0.1);
    g.s = lerp(1.35, 1, inCubic(p));
    g.o = clamp(p * 3);
    const sh = 0.11 * Math.exp(-8 * k);
    f.shake = { x: sh * (hash(seed + Math.floor(t * 40)) - 0.5) * 2, y: sh * (hash(seed * 7 + Math.floor(t * 40)) - 0.5) * 2 };
    const sw = seg(k, 0.08, 0.6);
    if (sw > 0 && sw < 1) f.front.push({ k: 'ring', x: P, y: 0, d: lerp(1, 8, outCubic(sw)), w: lerp(0.14, 0.01, sw), c: '#9fd4ff', o: 0.8 * (1 - sw), a0: 0, a1: 360 });
    sparks(f.front, rng(seed, 42), 34, t, SLAM + 0.08, P, 0.5, { a0: -170, a1: -10, v0: 3, v1: 9, colors: ['#ffffff', '#bfe6ff', '#7cc8ff', '#ffe9a8'], spread: 5.4, g: 9, life: 0.9 });
  }
  // the plate flickers out at the end
  const fo = seg(t, 3.18, 3.46);
  if (fo > 0) g.o *= fo >= 1 ? 0 : (hash(seed + Math.floor(t * 30)) > fo ? 1 : 0.15) * (1 - fo * 0.5);
  f.plate.wash = { o: k > 0 ? 0.55 * Math.exp(-14 * k) : 0, c: '#e8f6ff' };

  // Electric arcs crawling along the plate's edges and round the picture
  const ar = seg(t, 1.0, 1.1) * (1 - seg(t, 3.0, 3.15));
  if (ar > 0) {
    const q = Math.floor(t * 16);
    const busy = t < 2.0 ? 3 : 2;
    for (let j = 0; j < busy; j++) {
      const Rz = rng(seed * 31 + q, 43 + j);
      if (Rz() > 0.75) continue;
      const pick = Rz();
      let pts;
      if (pick < 0.8) {
        const ey = pick < 0.4 ? -0.64 : 0.64;
        const xa = P + lerp(-2.6, 2.3, Rz());
        pts = zap(Rz, xa, ey, xa + lerp(0.5, 1.2, Rz()), ey, 7, 0.16);
      } else {
        const a = Rz() * 360;
        const ax = LAYOUT.avatar.x;
        const rr = 0.76;
        pts = zap(Rz, ax + Math.cos(a * DEG) * rr, Math.sin(a * DEG) * rr, ax + Math.cos((a + 70) * DEG) * rr, Math.sin((a + 70) * DEG) * rr, 6, 0.14);
      }
      f.gfront.push({ k: 'line', pts, w: 0.09, c: '#6fb7ff', o: 0.35 * ar });
      f.gfront.push({ k: 'line', pts, w: 0.022, c: '#ffffff', o: ar });
    }
  }

  // The name stamped in, letter by letter
  f.avatar.ring = { c: '#9fd4ff', w: 0.05, p: 1, o: 1 };
  const T = f.title;
  T.fill = ['#ffffff', '#d9f0ff', '#7cc8ff'];
  T.glow = { c: '#59a8ff', o: 0.6 + 0.35 * (ar > 0 ? hash(seed + Math.floor(t * 16)) : 0), r: 0.2 };
  T.shadow = { dx: 0, dy: 0.035, c: '#00122a', o: 0.9 };
  T.track = 0.02;
  T.sub.c = '#9fd4ff';
  T.sub.o = seg(t, 0.95, 1.05);
  eachLetter(T, t, 1.0, 0.04, 0.18, (L, p) => {
    L.s = lerp(2.2, 1, outBack(p, 1.2));
    L.o = clamp(p * 4);
  });
}

// ------------------------------------------------------------------ Ninja

function ninja(f, t, seed) {
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  // A blade's slash across, a line of it left in the air for a moment
  const x1 = -3.6;
  const y1 = 0.95;
  const x2 = 3.9;
  const y2 = -0.75;
  const ang = Math.atan2(y2 - y1, x2 - x1) / DEG;
  const sp = seg(t, 0.02, 0.2);
  if (sp > 0 && sp < 1) {
    const hx = lerp(x1, x2, outCubic(sp));
    const hy = lerp(y1, y2, outCubic(sp));
    f.front.push({ k: 'streak', x: hx, y: hy, len: lerp(1, 5, sp), r: ang, w: 0.22, c: '#ff2d48', o: 0.45 });
    f.front.push({ k: 'streak', x: hx, y: hy, len: lerp(1, 5, sp), r: ang, w: 0.05, c: '#ffffff', o: 1 });
  }
  const sl = seg(t, 0.2, 0.55);
  if (sl > 0 && sl < 1) f.front.push({ k: 'line', pts: [x1, y1, x2, y2], w: lerp(0.04, 0.005, sl), c: '#ffffff', o: 1 - sl });
  if (t > 0.12) f.flash = { o: 0.25 * Math.exp(-12 * (t - 0.12)), c: '#ffffff' };

  // Ink splashes out where it cut, and the brush paints the banner from left to right
  const spl = seg(t, 0.16, 0.42);
  const vanish = seg(t, 3.3, 3.5);
  const ss = lerp(0.4, 1.04, outCubic(spl));
  f.gback.push({ a: 'splash', x: P - 0.1, y: 0.06, w: 6.8, h: 2.3, o: clamp(spl * 6) * lerp(1, 0.6, seg(t, 0.6, 1.3)), sx: ss, sy: ss });
  const pl = f.plate;
  pl.from = 'left';
  pl.reveal = outQuint(seg(t, 0.24, 0.72));
  pl.o = clamp(pl.reveal * 6);

  // The picture out of a puff of smoke, a thin red ring drawn round it
  const sm = rng(seed, 51);
  const puff = (list, at, x, y, n, spread, size) => {
    for (let i = 0; i < n; i++) {
      const a = sm() * 360 * DEG;
      const d = lerp(0.1, spread, sm());
      const s = lerp(0.6, 1.1, sm()) * size;
      const r0 = sm() * 360;
      const tau = t - at;
      if (tau <= 0 || tau >= 0.9) continue;
      const p = outCubic(tau / 0.9);
      list.push({
        a: 'smoke', x: x + Math.cos(a) * d * (0.4 + p), y: y + Math.sin(a) * d * (0.4 + p) * 0.7 - p * 0.15,
        w: s * lerp(0.5, 1.4, p), h: s * lerp(0.5, 1.4, p), r: r0 + tau * 40, o: 0.85 * (1 - inQuad(tau / 0.9)),
      });
    }
  };
  puff(f.gfront, 0.42, ax, 0, 8, 0.75, 0.9);
  f.avatar.o = seg(t, 0.5, 0.64);
  f.avatar.s = lerp(0.85, 1, outBack(seg(t, 0.5, 0.75)));
  f.avatar.ring = { c: '#ff4d5e', w: 0.045, p: outCubic(seg(t, 0.55, 0.95)), o: 1 };

  // A red seal stamped at the end of the banner
  const SEAL = 0.95;
  const stp = seg(t, SEAL, SEAL + 0.09);
  f.gfront.push({ a: 'seal', x: P + 2.62, y: 0.2, w: 0.66, h: 0.66, r: -7, o: clamp(stp * 4), sx: lerp(1.9, 1, inCubic(stp)), sy: lerp(1.9, 1, inCubic(stp)) });
  const sk = t - SEAL - 0.09;
  let shake = 0;
  if (sk > 0) shake = 0.035 * Math.exp(-14 * sk) * Math.sin(sk * 80);

  // A throwing star thuds into the top corner and wobbles
  const HIT = 1.32;
  const fly = seg(t, 1.12, HIT);
  const hk = t - HIT;
  const stx = P + 2.86;
  const sty = -0.58;
  if (fly > 0) {
    const fx = lerp(7, stx, fly);
    const fy = lerp(-2.6, sty, fly);
    const r = hk < 0 ? t * 1900 : 380 + 14 * Math.exp(-9 * hk) * Math.sin(hk * 42);
    f.gfront.push({ a: 'shuriken', x: fx, y: fy, w: 0.62, h: 0.62, r, o: 1 });
    if (hk < 0) f.front.push({ k: 'streak', x: fx, y: fy, len: 1.4, r: Math.atan2(sty + 2.6, stx - 7) / DEG, w: 0.04, c: '#ffffff', o: 0.5 });
  }
  if (hk > 0) {
    shake += 0.03 * Math.exp(-16 * hk) * Math.sin(hk * 90);
    sparks(f.gfront, rng(seed, 52), 8, t, HIT, stx - 0.1, sty + 0.05, { a0: 120, a1: 250, v0: 2, v1: 5, colors: ['#ffffff', '#ffd2a0'], g: 6, life: 0.45 });
  }
  f.shake = { x: shake, y: shake * 0.5 };

  // The name: white ink, sliding in fast
  const T = f.title;
  T.fill = ['#ffffff', '#efe6dc'];
  T.glow = { c: '#ff2d48', o: 0.32, r: 0.12 };
  T.shadow = { dx: 0.025, dy: 0.035, c: '#000000', o: 0.85 };
  T.track = 0.02;
  T.sub.c = '#ff6a78';
  T.sub.track = 0.08;
  T.sub.o = seg(t, 0.6, 0.85);
  T.sub.dx = (1 - outQuint(seg(t, 0.6, 0.85))) * -0.4;
  eachLetter(T, t, 0.66, 0.035, 0.3, (L, p) => {
    L.dx = (1 - outQuint(p)) * -0.55;
    L.o = clamp(p * 2.2);
  });

  // Gone in a puff of smoke
  puff(f.front, 3.26, P - 0.3, 0, 14, 2.6, 1.5);
  f.group.o = 1 - vanish;

  // Cherry petals drifting through
  const Rp = rng(seed, 53);
  for (let i = 0; i < 22; i++) {
    const at = lerp(0.5, 2.6, Rp());
    const x0 = lerp(-1.5, 6.5, Rp());
    const v = lerp(0.9, 1.4, Rp());
    const s = lerp(0.16, 0.27, Rp());
    const ph = Rp() * 6.283;
    const fl = lerp(4, 8, Rp());
    const tau = t - at;
    const life = 1.8;
    if (tau <= 0 || tau >= life) continue;
    f.front.push({
      a: 'petal', x: x0 - tau * v * 1.6 + Math.sin(tau * 2.4 + ph) * 0.25, y: -2.6 + tau * v * 1.5, w: s, h: s * 0.8,
      r: ph * 57 + tau * 160, sx: Math.cos(ph + tau * fl), o: clamp(tau * 4) * (1 - seg(tau, life - 0.4, life)),
    });
  }
}

// ------------------------------------------------------------------ Pixel

function pixel(f, t, seed, A, name) {
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const snap = (v) => Math.round(v * 20) / 20;
  // An old screen switching on: a line of light, then the window
  const ln = outCubic(seg(t, 0, 0.12));
  const off1 = seg(t, 3.2, 3.32);
  const off2 = seg(t, 3.32, 3.44);
  if (t < 0.32) {
    f.front.push({ k: 'glow', x: P, y: 0, w: lerp(0.1, 6.4, ln), h: 0.07, c: '#ffffff', o: 1 - seg(t, 0.2, 0.32) });
    f.front.push({ k: 'glow', x: P, y: 0, w: lerp(0.3, 7, ln), h: 0.5, c: '#ff9fb2', o: 0.6 * (1 - seg(t, 0.2, 0.32)) });
  }
  const pl = f.plate;
  pl.from = 'center';
  pl.reveal = 1 - outCubic(off2);
  pl.sy = Math.max(0.03, outCubic(seg(t, 0.1, 0.24))) * (1 - off1 * 0.97);
  pl.o = t < 0.1 || off2 >= 1 ? 0 : 1;
  pl.wash = { o: t > 0.1 ? Math.max(1 - seg(t, 0.22, 0.5), off1) : 0, c: '#ffffff' };
  if (off2 > 0) {
    const d = seg(t, 3.44, 3.62);
    if (d < 1) f.front.push({ k: 'glow', x: P, y: 0, w: lerp(0.5, 0.06, d), h: lerp(0.5, 0.06, d), c: '#ffffff', o: 1 - d });
  }
  // scan lines over it, and a brighter band rolling down
  const on = t > 0.24 && t < 3.2;
  f.gfront.push({ a: 'scanlines', x: P, y: 0, w: pl.w - 0.2, h: pl.h - 0.2, o: on ? 0.2 : 0 });
  if (on) f.gfront.push({ k: 'glow', x: P, y: lerp(-0.6, 0.6, ((t - 0.24) / 1.8) % 1), w: 5.6, h: 0.22, c: '#ffffff', o: 0.07 });

  // The picture comes in coarse, then finer, then sharp, in a square pixel frame
  f.avatar.shape = 'square';
  f.avatar.pixels = t < 0.38 ? 4 : t < 0.48 ? 8 : t < 0.58 ? 16 : 0;
  f.avatar.o = t < 0.3 || t > 3.2 ? 0 : 1;
  f.avatar.ring = { c: A, w: 0, p: 0, o: 0 };
  f.gfront.push({ a: 'frame', x: ax, y: 0, w: 1.56, h: 1.56, o: f.avatar.o });

  // The name typed in the pixel font, a block cursor after it
  const T = f.title;
  T.font = pixelReady(name) ? 'pixel' : 'sans';
  T.fill = ['#ffffff', '#ffe3ea'];
  T.glow = { c: '#ff3b5c', o: 0, r: 0 };
  T.shadow = { dx: 0.055, dy: 0.055, c: '#2b1d6b', o: 1 };
  T.o = t > 3.2 ? 0 : 1;
  T.sub.font = 'pixel';
  T.sub.c = '#ff6b85';
  T.sub.text = 'JOINED THE ROOM!';
  T.sub.o = t < 0.4 ? 0 : 1;
  const start = 0.5;
  const step = 0.07;
  let shown = 0;
  T.letters.forEach((L, i) => {
    L.o = t >= start + i * step ? 1 : 0;
    if (L.o) shown = i + 1;
  });
  const done = start + T.letters.length * step;
  T.cursor = { o: t < start || t > 3.2 ? 0 : t < done ? 1 : Math.floor((t - done) * 2.5) % 2 === 0 ? 1 : 0, at: shown };

  // Coins hop out of the window's top, turning
  const C = rng(seed, 61);
  for (let i = 0; i < 7; i++) {
    const at = 1.25 + i * 0.11;
    const x0 = P + lerp(-1.6, 2.6, C());
    const vx = lerp(-1.2, 1.2, C());
    const vy = -lerp(4.2, 5.6, C());
    const tau = t - at;
    if (tau <= 0 || tau >= 1.1) continue;
    const turn = Math.cos(Math.floor(tau * 16) * 0.9);
    f.gfront.push({
      a: 'coin', x: snap(x0 + vx * tau), y: snap(-0.68 + vy * tau + 6 * tau * tau), w: 0.34, h: 0.34,
      sx: Math.abs(turn) < 0.25 ? 0.2 : turn, o: tau > 0.85 ? (Math.floor(tau * 20) % 2 ? 0 : 1) : 1,
    });
  }
  // Pixel stars blinking round the window
  const S = rng(seed, 62);
  for (let i = 0; i < 9; i++) {
    const at = lerp(0.7, 3.0, S());
    const x = P + (S() < 0.5 ? -1 : 1) * lerp(1.6, 3.3, S());
    const y = (S() < 0.5 ? -1 : 1) * lerp(0.82, 1.1, S());
    const p = seg(t, at, at + 0.5);
    if (p <= 0 || p >= 1) continue;
    const size = [0.4, 0.75, 1, 0.75, 0.4][Math.min(4, Math.floor(p * 5))];
    f.front.push({ a: 'star', x: snap(x), y: snap(y), w: 0.36 * size, h: 0.36 * size, o: 1 });
  }
}

// ------------------------------------------------------------------ Kindred (earned)

const KINDRED = ['#ffb84d', '#f0469b', '#8c52ff', '#4dd0e1'];

function kindred(f, t, seed) {
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const MEET = 0.9;
  const BLOOM = 1.42;
  // Four lights, one for each friend, coming from the four corners and meeting in the middle; after
  // the bloom they go round the plate (z > 0: in front of it), at the end out again
  const orb = (j, tt) => {
    if (tt < BLOOM) {
      const e = inOut(seg(tt, 0, MEET));
      const th = (45 + 90 * j + 230 * e) * DEG;
      const r = 4.3 * (1 - e);
      return { x: P + Math.cos(th) * r, y: Math.sin(th) * r * 0.55, z: 1 };
    }
    const ph = (45 + 90 * j + 30 * (tt - BLOOM)) * DEG;
    const r = outBack(seg(tt, BLOOM, BLOOM + 0.5), 1.4) + inCubic(seg(tt, 3.2, 3.62)) * 2.2;
    return { x: P + Math.cos(ph) * 3.35 * r, y: Math.sin(ph) * 0.95 * r, z: Math.sin(ph) };
  };
  const side = (z) => (z >= 0 ? f.gfront : f.gback);
  if (t < MEET || t > BLOOM) {
    const fade = 1 - seg(t, 3.5, 3.72);
    for (let j = 0; j < 4; j++) {
      const c = KINDRED[j];
      let prev = orb(j, t);
      for (let n = 1; n <= 9; n++) {
        const tt = t - n * 0.03;
        if (tt < 0 || (tt > MEET && tt < BLOOM)) break;
        const p = orb(j, tt);
        side(p.z).push({ k: 'line', pts: [prev.x, prev.y, p.x, p.y], w: 0.09 * (1 - n / 10), c, o: 0.75 * (1 - n / 10) * fade });
        prev = p;
      }
      const p = orb(j, t);
      const depth = t > BLOOM ? lerp(0.75, 1.1, (p.z + 1) / 2) : 1;
      side(p.z).push({ k: 'dot', x: p.x, y: p.y, s: 0.5 * depth, c, o: 0.8 * fade });
      side(p.z).push({ k: 'dot', x: p.x, y: p.y, s: 0.16 * depth, c: '#ffffff', o: fade });
    }
  }
  // Once round the plate, threads of light link them along their way
  if (t > BLOOM + 0.25 && t < 3.3) {
    const to = seg(t, BLOOM + 0.25, BLOOM + 0.7) * (1 - seg(t, 3.1, 3.3));
    for (let j = 0; j < 4; j++) {
      const a0 = 45 + 90 * j + 30 * (t - BLOOM);
      let px = null;
      let py = null;
      for (let s = 0; s <= 12; s++) {
        const ph = (a0 + (s / 12) * 90) * DEG;
        const x = P + Math.cos(ph) * 3.35;
        const y = Math.sin(ph) * 0.95;
        if (px !== null) side(Math.sin(ph)).push({ k: 'line', pts: [px, py, x, y], w: 0.025, c: KINDRED[(j + (s > 6 ? 1 : 0)) % 4], o: 0.55 * to });
        px = x;
        py = y;
      }
    }
  }
  // Where they meet: a heart that beats twice and blooms into the plate
  const hp = outBack(seg(t, MEET - 0.02, MEET + 0.16), 2);
  const beat = 1 + 0.16 * pulse(t, 1.08, 0.05) + 0.16 * pulse(t, 1.3, 0.05);
  const bloom = seg(t, BLOOM, BLOOM + 0.3);
  const hs = hp * beat * lerp(1, 1.7, outCubic(bloom));
  if (t > MEET - 0.02 && bloom < 1) {
    f.back.push({ k: 'glow', x: P, y: 0, w: 2.6 * hs, h: 2.3 * hs, c: '#ff6fa8', o: 0.7 * (1 - bloom) });
    f.back.push({ a: 'heart', x: P, y: 0, w: 0.95 * hs, h: 0.86 * hs, o: 1 - bloom });
  }
  if (t > MEET) f.flash = { o: 0.18 * Math.exp(-10 * (t - MEET)) + (t > BLOOM ? 0.22 * Math.exp(-9 * (t - BLOOM)) : 0), c: '#ffe7d0' };
  const rw = seg(t, BLOOM, BLOOM + 0.6);
  if (rw > 0 && rw < 1) f.front.push({ k: 'ring', x: P, y: 0, d: lerp(0.6, 7.5, outCubic(rw)), w: lerp(0.1, 0.01, rw), c: '#ffb3d1', o: 0.8 * (1 - rw), a0: 0, a1: 360 });

  const pl = f.plate;
  pl.from = 'center';
  pl.reveal = outQuint(seg(t, BLOOM, BLOOM + 0.45)) * (1 - inCubic(seg(t, 3.3, 3.58)));
  pl.o = t > BLOOM ? 1 : 0;
  pl.wash = { o: 0.85 * (1 - seg(t, BLOOM + 0.05, BLOOM + 0.5)), c: '#fff1e6' };
  pl.sheen = { p: seg(t, 2.1, 2.8), o: 0.5 };
  // the heart once more as it goes
  const hb = seg(t, 3.52, 3.8);
  if (hb > 0 && hb < 1) {
    const s = outBack(seg(hb, 0, 0.4));
    f.front.push({ a: 'heart', x: P, y: 0, w: 0.7 * s, h: 0.64 * s, o: 1 - seg(hb, 0.5, 1) });
  }

  // The picture, its ring in the four colours
  const ap = seg(t, BLOOM + 0.12, BLOOM + 0.5);
  f.avatar.s = outBack(ap, 1.8) * (1 - inBack(seg(t, 3.3, 3.55)));
  f.avatar.o = clamp(ap * 5) * (1 - seg(t, 3.45, 3.55));
  f.avatar.ring = { c: '#ffd59a', w: 0, p: 0, o: 0 };
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.6, h: 1.6, r: t * 40, o: f.avatar.o, sx: f.avatar.s, sy: f.avatar.s });

  // The name, warm, rising gently
  const T = f.title;
  T.fill = ['#fff3df', '#ffc27a', '#ff8fb8'];
  T.glow = { c: '#f0469b', o: 0.5, r: 0.18 };
  T.shadow = { dx: 0, dy: 0.035, c: '#3a0a2a', o: 0.75 };
  T.sub.c = '#ffd59a';
  const tOut = seg(t, 3.15, 3.32);
  T.sub.o = seg(t, BLOOM + 0.25, BLOOM + 0.55) * (1 - tOut);
  eachLetter(T, t, BLOOM + 0.32, 0.05, 0.6, (L, p) => {
    L.o = clamp(p * 2.5) * (1 - tOut);
    L.dy = (1 - outBack(p, 1.6)) * 0.3;
  });

  // Little hearts rising from the plate
  const H = rng(seed, 71);
  for (let i = 0; i < 14; i++) {
    const at = lerp(1.9, 3.0, H());
    const x = P + lerp(-2.4, 2.8, H());
    const s = lerp(0.12, 0.22, H());
    const c = KINDRED[Math.floor(H() * 4)];
    const ph = H() * 6.283;
    const tau = t - at;
    if (tau <= 0 || tau >= 1.2) continue;
    f.front.push({ k: 'heart', x: x + Math.sin(tau * 3 + ph) * 0.12, y: -0.5 - tau * 1.1, s: s * outBack(seg(tau, 0, 0.25)), r: Math.sin(tau * 4 + ph) * 15, c, o: 1 - seg(tau, 0.7, 1.2) });
  }
}

// ------------------------------------------------------------------ the looks' styles

/** A look's palette: its file's colours over the style's own. */
function paletteOf(own, given) {
  return Object.assign({}, own, given || {});
}

/** Where the i-th of n letters of the name sits, roughly (u, from the picture's side), for bits along it. */
function letterX(i, n) {
  const w = Math.min(0.34, LAYOUT.title.max / Math.max(1, n));
  return LAYOUT.title.x + (i + 0.5) * w;
}

/**
 * Café: a chalk menu board in a wooden frame slides along the wall under two pendant lamps that swing in;
 * the picture sits in a cup on its saucer with steam curling off it, and the name is chalked onto the
 * board letter by letter, a little chalk dust at each. Notes of the café's music drift past.
 * Drawings: plate (the board), lamp, cup (the saucer ring round the picture), steam, note.
 */
const CAFE = {
  lamp: '#ffd9a0', pool: '#ffb766', chalk: '#f4efe4', chalk2: '#d9cfbd', dust: '#efe7d8', sub: '#e8b27a',
  ring: '#f8e8d0', cord: '#2a1a10', glow: '#ffcf8a',
};

function cafe(f, t, seed, A, name, given) {
  const C = paletteOf(CAFE, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const inn = outCubic(seg(t, 0, 0.5));
  const gone = seg(t, 3.3, 3.8);
  f.dim = 0.5 * inn * (1 - gone);
  f.vig = 0.78 * inn * (1 - gone);

  // Two pendant lamps come down on their cords and swing a little; warm pools of light under them
  const away = inCubic(seg(t, 3.15, 3.65));
  [[P - 1.55, 0.0], [P + 1.95, 0.12]].forEach(([lx, d], k) => {
    const down = outBack(seg(t, 0.05 + d, 0.6 + d), 1.4);
    const ly = lerp(-5.4, -1.32, down) - 4.2 * away;
    const sw = 4 * Math.sin(t * 1.7 + k * 1.3) * (0.6 + 0.4 * (1 - seg(t, 0.6, 2.0)));
    const on = seg(t, 0.45 + d, 0.75 + d) * (1 - away);
    f.back.push({ k: 'line', pts: [lx, ly - 0.3, lx + Math.sin(sw * DEG) * -4.6, ly - 4.9], w: 0.018, c: C.cord, o: 0.9 * seg(t, 0.05, 0.2) });
    f.back.push({ k: 'glow', x: lx, y: ly + 1.05, w: 3.4, h: 2.6, c: C.pool, o: 0.32 * on });
    f.back.push({ k: 'glow', x: lx, y: ly + 0.25, w: 0.9, h: 0.7, c: C.lamp, o: 0.85 * on });
    f.back.push({ a: 'lamp', x: lx + Math.sin(sw * DEG) * 0.3, y: ly, w: 0.95, h: 0.86, r: sw, o: seg(t, 0.05, 0.25) * (1 - away) });
  });

  // The board slides in from the right along the wall, stops with a little rock; at the end it slides on
  const STOP = 0.95;
  const inP = seg(t, 0.3, STOP);
  const out = inCubic(seg(t, 3.18, 3.62));
  const k = t - STOP;
  f.group.x = lerp(7.5, 0, outCubic(inP)) - 8.5 * out;
  f.group.r = k < 0 ? lerp(-3, -1, inP) : -2.2 * Math.exp(-5 * k) * Math.sin(k * 13);
  f.group.y = k < 0 ? 0 : -0.04 * Math.exp(-7 * k) * Math.abs(Math.sin(k * 15));
  f.group.o = seg(t, 0.3, 0.42) * (1 - seg(t, 3.5, 3.62));
  if (k > 0) {
    f.shake = { x: 0.03 * Math.exp(-14 * k) * Math.sin(k * 60), y: 0 };
    // chalk dust shaken off the board's edges as it stops
    const R = rng(seed, 21);
    for (let i = 0; i < 18; i++) {
      const left = i % 3 !== 0;
      const x0 = left ? P - 2.9 + R() * 0.3 : P + 2.6 + R() * 0.3;
      const y0 = lerp(-0.6, 0.6, R());
      const life = lerp(0.7, 1.3, R());
      if (k >= life) continue;
      f.front.push({
        k: 'dot', x: thrown(x0, (left ? -1 : 1) * lerp(0.3, 1.2, R()), 0, 2.5, k), y: thrown(y0, -lerp(0, 0.5, R()), 0.9, 2.5, k),
        s: lerp(0.04, 0.1, R()) * (1 + k), c: C.dust, o: 0.6 * (1 - seg(k, life * 0.4, life)),
      });
    }
  }

  // The picture in a cup on its saucer; steam curls up off it
  f.avatar.ring = { c: C.ring, w: 0.06, p: outCubic(seg(t, STOP - 0.1, STOP + 0.4)), o: 1 };
  f.gback.push({ a: 'cup', x: ax, y: 0.05, w: 1.95, h: 1.95, o: 1 });
  const R2 = rng(seed, 22);
  for (let i = 0; i < 4; i++) {
    const at = 1.1 + i * 0.5 + R2() * 0.2;
    const tau = t - at;
    const life = 1.5;
    if (tau <= 0 || tau >= life) continue;
    const q = tau / life;
    f.gfront.push({
      a: 'steam', x: ax + (i % 2 ? 0.12 : -0.1) + Math.sin(tau * 2.6 + i) * 0.12, y: -0.75 - q * 1.15, w: 0.5, h: 0.9,
      r: Math.sin(tau * 2 + i) * 10, sx: i % 2 ? -1 : 1, sy: 1, o: 0.75 * Math.sin(Math.PI * q) * (1 - out),
    });
  }

  // The name, chalked onto the board: each letter comes with a tremble and a little dust
  const T = f.title;
  T.font = 'look';
  T.fill = [C.chalk, C.chalk2];
  T.glow = { c: C.glow, o: 0.12, r: 0.12 };
  T.shadow = { dx: 0.01, dy: 0.025, c: '#000000', o: 0.35 };
  T.sub.c = C.sub;
  T.sub.o = seg(t, STOP + 0.05, STOP + 0.3) * (1 - seg(t, 3.2, 3.35));
  T.sub.dx = (1 - outCubic(seg(t, STOP + 0.05, STOP + 0.35))) * 0.25;
  const n = T.letters.length;
  const step = Math.min(0.09, 0.9 / Math.max(1, n));
  const write0 = STOP + 0.15;
  eachLetter(T, t, write0, step, 0.16, (L, p, i) => {
    L.o = clamp(p * 2.2);
    L.dy = (1 - p) * 0.04;
    L.r = (1 - p) * (i % 2 ? 4 : -4);
    L.s = lerp(1.08, 1, p);
  });
  const R3 = rng(seed, 23);
  for (let i = 0; i < n; i++) {
    const tau = t - (write0 + i * step + 0.05);
    const x = letterX(i, n);
    for (let j = 0; j < 2; j++) {
      const vx = (R3() - 0.5) * 0.5;
      const vy = lerp(0.1, 0.4, R3());
      if (tau <= 0 || tau >= 0.7) continue;
      f.gfront.push({ k: 'dot', x: x + vx * tau, y: 0.32 + vy * tau, s: 0.035, c: C.dust, o: 0.7 * (1 - tau / 0.7) });
    }
  }

  // Notes of the café's music drift up past the board
  const R4 = rng(seed, 24);
  for (let i = 0; i < 6; i++) {
    const at = lerp(1.1, 2.6, R4());
    const x0 = P + lerp(-1.5, 3.2, R4());
    const tau = t - at;
    const life = 1.3;
    const s = lerp(0.3, 0.42, R4());
    const ph = R4() * 6.283;
    if (tau <= 0 || tau >= life) continue;
    f.front.push({
      a: 'note', x: x0 + Math.sin(tau * 3 + ph) * 0.15, y: -0.55 - tau * 0.75, w: s, h: s * 1.3, r: Math.sin(tau * 3.5 + ph) * 14,
      o: Math.sin(Math.PI * (tau / life)) * 0.9,
    });
  }
}

/**
 * Beam: a stormy night at sea. Rain slants through the dark; a lighthouse's beam sweeps in from the right,
 * and where it passes the brass plate in its rope and the name light up, the picture in a porthole. A gull
 * crosses the light; at the end the beam swings away and the dark takes it back.
 * Drawings: plate (the brass plate laid in rope), porthole (round the picture), gull.
 */
const BEAM = {
  night: '#061016', beam: '#fff1c4', core: '#fffaf0', rain: '#bcd8e2', fog: '#2c5560', gold: '#f2c46a',
  gold2: '#c9902e', ink: '#fff6dc', sub: '#f2c46a', ring: '#e8c06a', glint: '#fff2d0',
};

function beam(f, t, seed, A, name, given) {
  const C = paletteOf(BEAM, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const inn = outCubic(seg(t, 0, 0.45));
  const gone = seg(t, 3.3, 3.8);
  f.dim = 0.66 * inn * (1 - gone);
  f.vig = 0.95 * inn * (1 - gone);

  // Rain slanting down through it all
  const R = rng(seed, 31);
  const rainO = seg(t, 0, 0.4) * (1 - seg(t, 3.4, 3.8));
  for (let i = 0; i < 46; i++) {
    const x0 = lerp(-7.5, 8.5, R());
    const sp = lerp(5.5, 8.5, R());
    const ph = R();
    const len = lerp(0.22, 0.42, R());
    const y = ((ph * 7 + t * sp) % 7) - 3.5;
    f.back.push({ k: 'streak', x: x0 - (y + 3.5) * 0.28, y, len, r: 105, w: 0.012, c: C.rain, o: 0.32 * rainO });
  }
  // Low fog drifting
  for (let i = 0; i < 3; i++) {
    f.back.push({ k: 'glow', x: lerp(-4, 4, i / 2) + Math.sin(t * 0.4 + i) * 0.6, y: 1.3, w: 5.5, h: 1.4, c: C.fog, o: 0.45 * inn * (1 - gone) });
  }

  // The beam: from the lighthouse far off to the right, sweeping across to the left, then back to rest
  // behind the plate, breathing; at the end it swings away to the left
  const sx = P + 6.8;
  const sy = -2.2;
  const sweep = inOut(seg(t, 0.2, 1.35));
  const back = inOut(seg(t, 1.35, 2.1));
  const leave = inCubic(seg(t, 3.0, 3.55));
  let tx = lerp(P + 5.5, P - 4.2, sweep);
  tx = lerp(tx, P + 0.6, back);
  tx = lerp(tx, P - 7.5, leave);
  const ty = lerp(0.25, 0.1, back);
  const bo = seg(t, 0.15, 0.35) * (1 - seg(t, 3.35, 3.6));
  const breathe = 1 + 0.08 * Math.sin(t * 3.1);
  f.back.push({ k: 'shaft', x1: sx, y1: sy, w1: 0.28, x2: tx, y2: ty, w2: 3.2 * breathe, c: C.beam, o: 0.22 * bo });
  f.back.push({ k: 'shaft', x1: sx, y1: sy, w1: 0.12, x2: tx, y2: ty, w2: 1.4 * breathe, c: C.core, o: 0.2 * bo });
  f.back.push({ k: 'glow', x: sx, y: sy, w: 1.6, h: 1.6, c: C.core, o: 0.8 * bo });
  f.back.push({ k: 'glow', x: tx, y: ty + 0.2, w: 4.2, h: 2.4, c: C.beam, o: 0.24 * bo });
  // rain caught in the light shines
  const R5 = rng(seed, 35);
  for (let i = 0; i < 14; i++) {
    const u = lerp(0.35, 1, R5());
    const ph = R5();
    const y0 = lerp(sy, ty, u);
    const x0 = lerp(sx, tx, u) + (R5() - 0.5) * 2.2 * u;
    const yy = y0 + ((ph * 1.6 + t * 6) % 1.6) - 0.8;
    f.back.push({ k: 'streak', x: x0, y: yy, len: 0.3, r: 105, w: 0.018, c: C.core, o: 0.55 * bo });
  }

  // How lit the plate is: where the beam has passed (and stays while it rests behind it)
  const passed = clamp((P + 3.2 - lerp(P + 5.5, P - 4.2, sweep)) / 6.4);
  const lit = Math.max(passed, back) * (1 - leave * 0.9);
  const PL = f.plate;
  PL.o = seg(t, 0.25, 0.5) * (1 - seg(t, 3.45, 3.7));
  PL.wash = { o: 0.78 * (1 - lit), c: C.night };
  PL.sheen = { p: clamp(1 - (tx - (P - 3)) / 6), o: 0.55 * bo * (1 - back) };
  PL.edge = { o: 0, c: C.gold };
  f.group.o = 1;
  f.group.y = Math.sin(t * 1.4) * 0.03 * seg(t, 0.5, 1.2);
  f.group.r = Math.sin(t * 1.1) * 0.6 * seg(t, 0.5, 1.2);

  // The picture behind a porthole's glass, its brass catching the light
  f.avatar.o = seg(t, 0.25, 0.5) * (1 - seg(t, 3.45, 3.7));
  f.avatar.ring = { c: C.ring, w: 0.05, p: 1, o: lit };
  f.gfront.push({ a: 'porthole', x: ax, y: 0, w: 1.86, h: 1.86, o: f.avatar.o });
  twinkles(f.front, rng(seed, 36), 6, t, 1.2, 3.0, { x0: -2.9, x1: 3.2, y0: -0.8, y1: 0.8 }, C.glint, 0.24);

  // The name lights up letter by letter as the beam passes over it
  const T = f.title;
  T.font = 'look';
  T.fill = [C.ink, C.gold, C.gold2];
  T.shadow = { dx: 0, dy: 0.035, c: '#000000', o: 0.7 };
  const n = T.letters.length;
  T.glow = { c: C.gold, o: 0.45 * lit, r: 0.16 };
  T.sub.c = C.sub;
  T.sub.o = lit * (1 - seg(t, 3.2, 3.4));
  const beamAt = lerp(P + 5.5, P - 4.2, sweep);
  T.letters.forEach((L, i) => {
    const x = letterX(i, n);
    const hit = clamp((x + 0.4 - beamAt) / 0.8);
    const q = Math.max(hit, back);
    L.o = (0.18 + 0.82 * q) * (1 - seg(t, 3.3 + i * 0.01, 3.5 + i * 0.01));
    L.s = 1 + 0.12 * Math.sin(Math.PI * hit) * (1 - back);
  });

  // A gull crosses the light
  const g = seg(t, 1.5, 3.3);
  if (g > 0 && g < 1) {
    const flap = Math.sin(t * 13);
    f.front.push({ a: 'gull', x: lerp(-5.2, 5.6, g), y: -1.55 - Math.sin(g * 3.1) * 0.35, w: 0.9, h: 0.5, r: -6 + flap * 3, sy: 0.75 + 0.25 * flap, o: 0.95 });
  }
}


// ------------------------------------------------------------------ the looks' styles, for any look
//
// Each takes the look's colours (its palette: the names below, each with a default) and its drawings by role:
//   plate   the banner (required)                ring  round the picture (d about 1.9 u)
//   bit     a small drawing thrown or drifting (a petal, a snowflake, a bubble, a shard, a card, an ember)
//   top     something above the plate (a bow, a lantern, a bar it hangs from)          back  a card's back (deal)
// A drawing a look does not have is simply not drawn. The name comes in the look's typeface (font "look").

/** The common end: everything goes between 3.25 and 3.75 s; how far (0..1). */
function going(t) {
  return seg(t, 3.25, 3.75);
}

/** The name and the line above it in the look's colours: a fill top to bottom, a glow, a shadow. */
function lookTitle(f, C, glow) {
  const T = f.title;
  T.font = 'look';
  T.fill = [C.ink, C.ink2 || C.ink];
  T.glow = { c: C.glow, o: glow, r: 0.15 };
  T.shadow = { dx: 0, dy: 0.03, c: '#000000', o: 0.55 };
  T.sub.c = C.sub;
  return T;
}

/** Bits (the look's drawing, or a soft glow dot) drifting across the view: falling (dir 1) or rising (-1). */
function drift(list, R, n, t, t0, t1, dir, C, size, sway, art) {
  for (let i = 0; i < n; i++) {
    const at = lerp(t0, t1, R());
    const x0 = lerp(-4.2, 4.6, R());
    const life = lerp(1.6, 2.6, R());
    const s = size * lerp(0.6, 1.2, R());
    const ph = R() * 6.283;
    const sp = lerp(0.9, 1.6, R());
    const tau = t - at;
    if (tau <= 0 || tau >= life) continue;
    const y = dir > 0 ? -2.4 + tau * sp : 2.2 - tau * sp;
    const x = x0 + Math.sin(tau * 2.2 + ph) * sway;
    const o = Math.min(1, tau / 0.3, (life - tau) / 0.5);
    if (art) list.push({ a: 'bit', x, y, w: s, h: s, r: Math.sin(tau * 1.7 + ph) * 40, o });
    else list.push({ k: 'dot', x, y, s: s * 0.25, c: i % 2 ? C.bit1 : C.bit2, o: o * 0.8 });
  }
}

/** A burst of the look's bits from a point, thrown up and out, falling. */
function burstBits(list, R, n, t, t0, x, y, C, size, art) {
  const tau = t - t0;
  if (tau <= 0) return;
  for (let i = 0; i < n; i++) {
    const a = lerp(-165, -15, R()) * DEG;
    const v = lerp(2.2, 5.2, R());
    const life = lerp(0.8, 1.4, R());
    const s = size * lerp(0.6, 1.1, R());
    const spin = lerp(-360, 360, R());
    if (tau >= life) continue;
    const px = thrown(x + (R() - 0.5) * 1.6, Math.cos(a) * v, 0, 2.2, tau);
    const py = thrown(y, Math.sin(a) * v, 6.5, 2.2, tau);
    const o = 1 - seg(tau, life * 0.6, life);
    if (art) list.push({ a: 'bit', x: px, y: py, w: s, h: s, r: spin * tau, o });
    else list.push({ k: 'glint', x: px, y: py, s: s * 0.6, r: spin * tau, c: i % 2 ? C.bit1 : C.bit2, o });
  }
}

/**
 * Drop: the plate comes down on two ribbons, lands with a squash and a bounce, and a handful of the look's
 * bits jump off it; more drift down (sparkles, snow, petals). Letters pop in after the landing.
 * Palette: glow, ink, ink2, sub, ring, string, bit1, bit2, dust.
 */
const DROP = { glow: '#ffd59a', ink: '#ffffff', ink2: '#ffe8c8', sub: '#ffd59a', ring: '#ffffff', string: '#d8c3a0',
  bit1: '#ffffff', bit2: '#ffd59a', dust: '#fff2dc' };

function drop(f, t, seed, A, name, given) {
  const C = paletteOf(DROP, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.42 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  f.vig = 0.6 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  const LAND = 0.62;
  const k = t - LAND;
  let y;
  if (k < 0) y = -6 * (1 - inQuad(seg(t, 0.12, LAND)));
  else y = -0.3 * Math.exp(-6 * k) * Math.abs(Math.sin(k * 10));
  const up = inCubic(seg(t, 3.2, 3.7));
  f.group.y = y - 6.5 * up;
  f.group.r = k < 0 ? -3 * (1 - seg(t, 0.12, LAND)) : 2.4 * Math.exp(-4 * k) * Math.sin(k * 9);
  f.group.s = k < 0 ? 1 : 1 + 0.05 * Math.exp(-14 * k) * Math.cos(k * 30);
  f.group.o = seg(t, 0.12, 0.2);
  for (const sx of [P - 2.1, P + 2.1]) f.gback.push({ k: 'line', pts: [sx, -0.62, sx, -7], w: 0.03, c: C.string, o: 0.95 });
  f.gfront.push({ a: 'top', x: P, y: -0.86, w: 1.2, h: 0.8, o: 1 });
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: f.group.o });
  if (k > 0) {
    f.shake = { x: 0, y: 0.04 * Math.exp(-13 * k) * Math.sin(k * 70) };
    f.flash = { o: 0.12 * Math.exp(-12 * k), c: C.glow };
    burstBits(f.front, rng(seed, 41), 10, t, LAND, P, 0.6 + y, C, 0.34, true);
    const R = rng(seed, 42);
    for (let i = 0; i < 12; i++) {
      const side = i % 2 ? 1 : -1;
      const life = lerp(0.6, 1.1, R());
      if (k >= life) continue;
      f.front.push({ k: 'dot', x: thrown(P + side * lerp(0.5, 2.8, R()), side * lerp(0.5, 1.8, R()), 0, 3, k),
        y: thrown(0.7 + y, -lerp(0.2, 0.8, R()), 1.2, 3, k), s: lerp(0.05, 0.12, R()) * (1 + k), c: C.dust, o: 0.5 * (1 - k / life) });
    }
  }
  drift(f.back, rng(seed, 43), 14, t, 0.6, 3.0, 1, C, 0.26, 0.25, true);
  f.avatar.ring = { c: C.ring, w: 0.06, p: outCubic(seg(t, LAND, LAND + 0.4)), o: 1 };
  const T = lookTitle(f, C, 0.3);
  T.sub.o = seg(t, LAND + 0.05, LAND + 0.3) * (1 - seg(t, 3.2, 3.35));
  eachLetter(T, t, LAND + 0.08, 0.05, 0.35, (L, p) => {
    L.o = clamp(p * 3);
    L.s = lerp(0.3, 1, outBack(p, 2.4));
    L.dy = (1 - outBack(p, 1.6)) * -0.25;
  });
}

/**
 * Rise: from below, the plate floats up with the look's bits rising round it (bubbles, petals, fireflies,
 * hearts), lit from underneath; the letters come up one by one. Palette: glow, light, ink, ink2, sub, ring, bit1, bit2.
 */
const RISE = { glow: '#bfe9ff', light: '#e8f7ff', ink: '#ffffff', ink2: '#e8f2ff', sub: '#bfe9ff', ring: '#ffffff',
  bit1: '#bfe9ff', bit2: '#ffffff' };

function rise(f, t, seed, A, name, given) {
  const C = paletteOf(RISE, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.45 * outCubic(seg(t, 0, 0.5)) * (1 - g);
  f.vig = 0.7 * outCubic(seg(t, 0, 0.5)) * (1 - g);
  const up = outCubic(seg(t, 0.1, 1.0));
  const away = inCubic(seg(t, 3.15, 3.7));
  f.group.y = lerp(4.2, 0, up) + Math.sin(t * 1.9) * 0.05 * seg(t, 0.9, 1.4) - 3.5 * away;
  f.group.r = Math.sin(t * 1.4) * 1.2 * seg(t, 0.6, 1.2);
  f.group.o = seg(t, 0.1, 0.4) * (1 - seg(t, 3.4, 3.7));
  f.back.push({ k: 'glow', x: P, y: 1.4 + f.group.y, w: 7, h: 2.6, c: C.light, o: 0.35 * f.group.o });
  f.back.push({ k: 'glow', x: P, y: 0.2 + f.group.y, w: 6.4, h: 2.2, c: C.glow, o: 0.25 * f.group.o });
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  drift(f.back, rng(seed, 51), 16, t, 0.0, 2.6, -1, C, 0.32, 0.3, true);
  drift(f.front, rng(seed, 52), 8, t, 0.3, 2.8, -1, C, 0.22, 0.2, true);
  // a few small lights blinking (fireflies, glints in water)
  const R = rng(seed, 53);
  for (let i = 0; i < 10; i++) {
    const x = lerp(-3.6, 4.2, R());
    const y = lerp(-1.6, 1.4, R());
    const ph = R() * 6.283;
    const o = Math.max(0, Math.sin(t * lerp(2, 4, R()) + ph)) * seg(t, 0.4, 0.9) * (1 - g);
    f.back.push({ k: 'glow', x, y, w: 0.35, h: 0.35, c: C.bit1, o: 0.8 * o });
    f.back.push({ k: 'dot', x, y, s: 0.04, c: C.light, o });
  }
  f.avatar.ring = { c: C.ring, w: 0.05, p: outCubic(seg(t, 0.6, 1.1)), o: 1 };
  const T = lookTitle(f, C, 0.4);
  T.sub.o = seg(t, 0.85, 1.15) * (1 - seg(t, 3.2, 3.4));
  eachLetter(T, t, 0.95, 0.06, 0.5, (L, p) => {
    L.o = clamp(p * 2);
    L.dy = (1 - outCubic(p)) * 0.3;
  });
}

/**
 * Mist: cold fog banks drift and part; the plate comes out of it sharpening, the letters clear as frost
 * melting; the look's bits fall (snow) and stars twinkle. Palette: fog, glow, ink, ink2, sub, ring, glint, bit1, bit2.
 */
const MIST = { fog: '#9fb6cc', glow: '#cfe6ff', ink: '#ffffff', ink2: '#dcecff', sub: '#cfe6ff', ring: '#e8f4ff',
  glint: '#ffffff', bit1: '#ffffff', bit2: '#dcecff' };

function mist(f, t, seed, A, name, given) {
  const C = paletteOf(MIST, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.5 * outCubic(seg(t, 0, 0.6)) * (1 - g);
  f.vig = 0.85 * outCubic(seg(t, 0, 0.6)) * (1 - g);
  const clear = outCubic(seg(t, 0.3, 1.6));
  const back = seg(t, 3.0, 3.6);
  const thick = Math.max(1 - clear, back) * (1 - seg(t, 3.6, 3.8));
  const R = rng(seed, 61);
  for (let i = 0; i < 7; i++) {
    const y = lerp(-1.4, 1.4, R());
    const sp = lerp(0.25, 0.6, R()) * (i % 2 ? 1 : -1);
    const x = lerp(-5, 5, R()) + t * sp;
    const w = lerp(4, 7, R());
    f.front.push({ k: 'glow', x, y, w, h: lerp(1.2, 2.2, R()), c: C.fog, o: (0.12 + 0.55 * thick) * seg(t, 0, 0.3) });
  }
  const PL = f.plate;
  PL.wash = { o: 0.7 * (1 - clear) + 0.6 * back, c: C.fog };
  f.group.o = seg(t, 0.15, 0.7) * (1 - seg(t, 3.45, 3.75));
  f.group.s = lerp(1.05, 1, clear);
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  drift(f.front, rng(seed, 62), 22, t, 0.0, 3.2, 1, C, 0.24, 0.35, true);
  twinkles(f.back, rng(seed, 63), 10, t, 0.8, 3.0, { x0: -4, x1: 4.6, y0: -2.2, y1: -1 }, C.glint, 0.22);
  f.avatar.ring = { c: C.ring, w: 0.05, p: 1, o: clear };
  const T = lookTitle(f, C, 0.35 * clear);
  T.sub.o = seg(t, 1.0, 1.4) * (1 - seg(t, 3.1, 3.3));
  eachLetter(T, t, 0.7, 0.07, 0.7, (L, p) => {
    L.o = clamp(p * 1.4) * (1 - back * 0.85);
    L.s = lerp(1.12, 1, outCubic(p));
  });
}

/**
 * Flicker: in the dark a sign comes on like neon or an old screen: stutters, catches, hums; each letter
 * lights on its own; sparks at the flickers. Palette: neon, glow, ink, ink2, sub, ring, spark.
 */
const FLICKER = { neon: '#ff4fa0', glow: '#ff4fa0', ink: '#ffffff', ink2: '#ffd2ec', sub: '#5ff0ff', ring: '#5ff0ff',
  spark: '#ffffff' };
const FLICKS = [[0.18, 0.24], [0.3, 0.33], [0.4, 0.5], [0.56, 9]];

function lit(t, flicks) {
  return flicks.some(([a, b]) => t >= a && t < b) ? 1 : 0;
}

function flicker(f, t, seed, A, name, given) {
  const C = paletteOf(FLICKER, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  const off = t > 3.3 ? (lit(t - 3.3, [[0, 0.05], [0.12, 0.16]]) ? 1 : 0) : 1;
  const on = lit(t, FLICKS) * (t > 3.3 ? off * (1 - seg(t, 3.5, 3.55)) : 1);
  const hum = 0.92 + 0.08 * Math.sin(t * 47) * Math.sin(t * 13);
  f.dim = 0.62 * outCubic(seg(t, 0, 0.3)) * (1 - g);
  f.vig = 0.9 * outCubic(seg(t, 0, 0.3)) * (1 - g);
  f.group.o = seg(t, 0.12, 0.2) * (1 - seg(t, 3.55, 3.75));
  const PL = f.plate;
  PL.wash = { o: 0.7 * (1 - on), c: '#000000' };
  PL.edge = { o: on * hum, c: C.neon };
  f.back.push({ k: 'glow', x: P, y: 0, w: 7.4, h: 2.8, c: C.glow, o: 0.35 * on * hum });
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 0.4 + 0.6 * on });
  for (const [a] of FLICKS) {
    sparks(f.front, rng(seed, 70 + Math.round(a * 100)), 6, t, a, P + 2.9, -0.6, { a0: -150, a1: -30, v0: 2, v1: 5, colors: [C.spark, C.neon], g: 8, life: 0.5 });
  }
  f.avatar.ring = { c: C.ring, w: 0.05, p: 1, o: on };
  f.avatar.o = (0.3 + 0.7 * on) * f.group.o;
  const T = lookTitle(f, C, 0.65 * on * hum);
  T.sub.o = lit(t, [[0.7, 0.74], [0.8, 9]]) * on;
  T.letters.forEach((L, i) => {
    const a = 0.6 + i * 0.07;
    L.o = (0.12 + 0.88 * lit(t, [[a, a + 0.03], [a + 0.07, 9]])) * (0.3 + 0.7 * on);
  });
}

/**
 * Ember: warm dark; embers rise from below; the plate glows in red-hot and cools into its own colours,
 * sparks crack off it as if struck. Palette: hot, glow, ink, ink2, sub, ring, ember1, ember2.
 */
const EMBER = { hot: '#ff5a1f', glow: '#ff9a3c', ink: '#fff4e0', ink2: '#ffd08a', sub: '#ffb35c', ring: '#ffb35c',
  ember1: '#ffb02e', ember2: '#ff5a1f' };

function ember(f, t, seed, A, name, given) {
  const C = paletteOf(EMBER, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.55 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  f.vig = 0.85 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  const R = rng(seed, 81);
  for (let i = 0; i < 30; i++) {
    const at = lerp(0, 3.2, R());
    const x0 = lerp(-4.4, 4.8, R());
    const life = lerp(1.0, 2.0, R());
    const ph = R() * 6.283;
    const tau = t - at;
    if (tau <= 0 || tau >= life) continue;
    const o = Math.min(1, tau / 0.2, (life - tau) / 0.5) * (1 - g);
    f.back.push({ k: 'dot', x: x0 + Math.sin(tau * 3 + ph) * 0.2, y: 2.2 - tau * lerp(1.2, 2.2, R()), s: lerp(0.025, 0.06, R()), c: i % 3 ? C.ember1 : C.ember2, o });
  }
  const STRIKE = 0.42;
  const cool = seg(t, STRIKE, 1.6);
  f.group.o = seg(t, 0.15, 0.35) * (1 - seg(t, 3.45, 3.75));
  f.group.s = t < STRIKE ? lerp(0.9, 1, outCubic(seg(t, 0.15, STRIKE))) : 1 + 0.03 * Math.exp(-12 * (t - STRIKE)) * Math.cos((t - STRIKE) * 40);
  f.group.y = Math.sin(t * 23) * 0.006 * (1 - cool);
  const PL = f.plate;
  PL.wash = { o: 0.75 * (1 - cool) + 0.5 * seg(t, 3.1, 3.5), c: C.hot };
  PL.edge = { o: 0.8 * (1 - cool), c: C.glow };
  f.back.push({ k: 'glow', x: P, y: 0, w: 7.2, h: 2.6, c: C.hot, o: (0.15 + 0.4 * (1 - cool)) * f.group.o });
  if (t > STRIKE) {
    f.flash = { o: 0.18 * Math.exp(-14 * (t - STRIKE)), c: C.glow };
    sparks(f.front, rng(seed, 82), 26, t, STRIKE, P - 0.3, 0.2, { a0: -170, a1: -10, v0: 3, v1: 8, colors: [C.ember1, '#fff2c0', C.ember2], g: 9, spread: 2.4 });
  }
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  f.avatar.ring = { c: C.ring, w: 0.06, p: outCubic(seg(t, STRIKE, STRIKE + 0.4)), o: 1 };
  const T = lookTitle(f, C, 0.25 + 0.5 * (1 - cool));
  T.fill = [C.ink, C.ink2];
  T.sub.o = seg(t, STRIKE + 0.2, STRIKE + 0.5) * (1 - seg(t, 3.2, 3.4));
  eachLetter(T, t, STRIKE + 0.05, 0.04, 0.4, (L, p) => {
    L.o = clamp(p * 2.5);
    L.s = lerp(1.25, 1, outCubic(p));
  });
}

/**
 * Stamp: the plate comes down hard like a rubber stamp: big, then slammed flat; the impact shakes the view,
 * a ring goes out, the look's bits and confetti burst. Palette: ink, ink2, sub, ring, shock, bit1, bit2, bit3.
 */
const STAMP = { ink: '#ffffff', ink2: '#ffe14d', sub: '#ffe14d', ring: '#ffffff', shock: '#ffffff', glow: '#ff3b5c',
  bit1: '#ff3b5c', bit2: '#ffe14d', bit3: '#2a5bff' };

function stamp(f, t, seed, A, name, given) {
  const C = paletteOf(STAMP, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const HIT = 0.38;
  const k = t - HIT;
  f.dim = 0.4 * outCubic(seg(t, 0, 0.3)) * (1 - going(t));
  f.vig = 0.5 * outCubic(seg(t, 0, 0.3)) * (1 - going(t));
  f.group.s = k < 0 ? lerp(2.6, 1, inCubic(seg(t, 0.08, HIT))) : 1 + 0.06 * Math.exp(-16 * k) * Math.cos(k * 34);
  f.group.r = k < 0 ? lerp(-9, -2, seg(t, 0.08, HIT)) : -2 * Math.exp(-5 * k);
  f.group.o = clamp(seg(t, 0.08, 0.2) * 1.4) * (1 - seg(t, 3.45, 3.75));
  const lift = inCubic(seg(t, 3.25, 3.7));
  f.group.s *= 1 + 0.6 * lift;
  if (k > 0) {
    f.shake = { x: 0.07 * Math.exp(-12 * k) * Math.sin(k * 60), y: 0.05 * Math.exp(-12 * k) * Math.cos(k * 75) };
    f.flash = { o: 0.22 * Math.exp(-11 * k), c: C.shock };
    const w = seg(t, HIT, HIT + 0.55);
    if (w < 1) f.back.push({ k: 'ring', x: P, y: 0, d: lerp(3, 9, outCubic(w)), w: lerp(0.18, 0.02, w), c: C.shock, o: 0.8 * (1 - w), a0: 0, a1: 360 });
    confetti(f.front, rng(seed, 91), 40, t, HIT, P, 0, { a0: -175, a1: -5, v0: 3, v1: 8.5, colors: [C.bit1, C.bit2, C.bit3, '#ffffff'] });
    burstBits(f.front, rng(seed, 92), 6, t, HIT, P, 0.3, C, 0.42, true);
  }
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  f.avatar.ring = { c: C.ring, w: 0.07, p: 1, o: 1 };
  const T = lookTitle(f, C, 0.2);
  T.shadow = { dx: 0.04, dy: 0.05, c: '#000000', o: 0.8 };
  T.sub.o = k > 0 ? 1 - seg(t, 3.2, 3.35) : 0;
  eachLetter(T, t, HIT, 0.0, 0.25, (L, p) => {
    L.o = p > 0 ? 1 : 0;
    L.s = lerp(1.18, 1, outCubic(p));
  });
}

/**
 * Swing: the plate swings in hung from a bar on two ropes, a pendulum settling; the look's bits sway down.
 * Palette: rope, glow, ink, ink2, sub, ring, bit1, bit2.
 */
const SWING = { rope: '#e8cf9a', glow: '#ffd59a', ink: '#ffffff', ink2: '#fff0d0', sub: '#ffd59a', ring: '#ffffff',
  bit1: '#ffffff', bit2: '#ffd59a' };

function swing(f, t, seed, A, name, given) {
  const C = paletteOf(SWING, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.4 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  f.vig = 0.6 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  const IN = 0.75;
  const L = 2.6;
  let a;
  if (t < IN) a = lerp(-38, 0, outCubic(seg(t, 0.05, IN))) + 0;
  else a = 11 * Math.exp(-(t - IN) / 0.6) * Math.sin((t - IN) * 5.2);
  a -= 40 * inCubic(seg(t, 3.2, 3.7));
  const rad = a * DEG;
  f.group.r = a;
  f.group.x = Math.sin(rad) * L;
  f.group.y = (1 - Math.cos(rad)) * L - 0.15;
  f.group.o = seg(t, 0.05, 0.2) * (1 - seg(t, 3.5, 3.75));
  for (const sx of [P - 2.2, P + 2.2]) f.gback.push({ k: 'line', pts: [sx, -0.62, sx, -L - 0.62], w: 0.035, c: C.rope, o: 0.95 });
  f.gback.push({ a: 'top', x: P, y: -L - 0.62, w: 5.4, h: 0.5, o: 1 });
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  drift(f.front, rng(seed, 101), 14, t, 0.4, 3.0, 1, C, 0.3, 0.45, true);
  f.avatar.ring = { c: C.ring, w: 0.05, p: outCubic(seg(t, IN - 0.2, IN + 0.3)), o: 1 };
  const T = lookTitle(f, C, 0.3);
  T.sub.o = seg(t, IN, IN + 0.3) * (1 - seg(t, 3.2, 3.35));
  eachLetter(T, t, IN - 0.1, 0.05, 0.4, (Lt, p) => {
    Lt.o = clamp(p * 2.5);
    Lt.r = (1 - outBack(p, 2)) * 25;
  });
}

/**
 * Assemble: shards of the look's material (its bit drawing: crystals, glass, cells, jigsaw pieces) fly in
 * and lock into the plate, which lights up as they arrive; a light runs over it; at the end it breaks apart
 * again. Palette: glow, glint, ink, ink2, sub, ring.
 */
const ASSEMBLE = { glow: '#c77dff', glint: '#ffffff', ink: '#ffffff', ink2: '#efe0ff', sub: '#e0c8ff', ring: '#ffffff' };

function assemble(f, t, seed, A, name, given) {
  const C = paletteOf(ASSEMBLE, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.5 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  f.vig = 0.75 * outCubic(seg(t, 0, 0.4)) * (1 - g);
  const R = rng(seed, 111);
  const N = 22;
  let arrived = 0;
  for (let i = 0; i < N; i++) {
    const tx = P + lerp(-2.7, 2.7, (i % 11) / 10) + (R() - 0.5) * 0.2;
    const ty = (i < 11 ? -0.32 : 0.32) + (R() - 0.5) * 0.15;
    const a = R() * 6.283;
    const d = lerp(4, 7, R());
    const t0 = 0.1 + R() * 0.45;
    const p = outCubic(seg(t, t0, t0 + 0.4));
    const out = seg(t, 3.25, 3.65);
    if (p >= 1) arrived++;
    const x = lerp(tx + Math.cos(a) * d, tx, p) + Math.cos(a) * out * 6;
    const y = lerp(ty + Math.sin(a) * d, ty, p) + Math.sin(a) * out * 4 + out * out * 3;
    const o = clamp(p * 4) * (p < 1 ? 1 : 1 - seg(t, t0 + 0.4, t0 + 0.6)) + out * (1 - seg(out, 0.6, 1));
    if (o > 0.01) f.front.push({ a: 'bit', x, y, w: 0.55, h: 0.55, r: (1 - p) * 300 + out * 200 + i * 37, o });
  }
  const whole = arrived / N;
  f.group.o = Math.max(seg(t, 0.35, 0.95), 0) * (1 - seg(t, 3.25, 3.45));
  const PL = f.plate;
  PL.wash = { o: 0.5 * (1 - whole), c: C.glow };
  PL.sheen = { p: seg(t, 1.0, 1.7), o: 0.7 };
  PL.edge = { o: 0, c: C.glow };
  f.back.push({ k: 'glow', x: P, y: 0, w: 7, h: 2.6, c: C.glow, o: 0.3 * f.group.o });
  twinkles(f.front, rng(seed, 112), 10, t, 1.0, 3.0, { x0: P - 2.8, x1: P + 2.8, y0: -0.7, y1: 0.7 }, C.glint, 0.26);
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: 1 });
  f.avatar.ring = { c: C.ring, w: 0.05, p: outCubic(seg(t, 0.8, 1.2)), o: 1 };
  const T = lookTitle(f, C, 0.45);
  T.sub.o = seg(t, 1.0, 1.3) * (1 - seg(t, 3.15, 3.3));
  eachLetter(T, t, 0.95, 0.05, 0.35, (L, p) => {
    L.o = clamp(p * 3) * (1 - seg(t, 3.15, 3.3));
    L.s = lerp(0.6, 1, outBack(p, 1.8));
  });
}

/**
 * Deal: the plate is dealt like a card: it flies in face down, spinning, and flips over; a fan of the look's
 * cards opens behind the picture; the letters are dealt one by one. Palette: felt, glow, ink, ink2, sub, ring.
 */
const DEAL = { felt: '#0f5a3c', glow: '#ffe7a6', ink: '#ffffff', ink2: '#ffe7a6', sub: '#ffe7a6', ring: '#ffe7a6' };

function deal(f, t, seed, A, name, given) {
  const C = paletteOf(DEAL, given);
  const P = LAYOUT.plateX;
  const ax = LAYOUT.avatar.x;
  const g = going(t);
  f.dim = 0.45 * outCubic(seg(t, 0, 0.3)) * (1 - g);
  f.vig = 0.7 * outCubic(seg(t, 0, 0.3)) * (1 - g);
  f.back.push({ k: 'glow', x: P, y: 0.2, w: 8, h: 3, c: C.felt, o: 0.45 * (1 - g) });
  const fly = outCubic(seg(t, 0.05, 0.55));
  const flip = seg(t, 0.5, 0.85);
  const sweep = inCubic(seg(t, 3.2, 3.65));
  f.group.x = lerp(7, 0, fly) - 9 * sweep;
  f.group.y = lerp(-1.6, 0, fly);
  f.group.r = lerp(-28, 0, fly) - 18 * sweep;
  f.group.o = seg(t, 0.05, 0.12);
  const cos = Math.cos(Math.PI * (1 - flip));
  const PL = f.plate;
  PL.sx = Math.max(0.02, Math.abs(cos));
  if (cos < 0) PL.a = 'back';
  f.avatar.o = cos > 0 ? f.group.o : 0;
  f.title.o = cos > 0 ? 1 : 0;
  // the fan behind the picture: a hand of three cards opening upwards and outwards, so that their tops
  // stand over the picture's ring and the plate (centred on the picture, the ring and plate hid them all)
  const fan = outBack(seg(t, 0.85, 1.25), 1.6) * (1 - sweep);
  for (let i = 0; i < 3; i++) {
    const k = i - 1;
    f.gback.push({ a: 'bit', x: ax - 0.05 + k * 0.55 * fan, y: lerp(-0.3, -0.92 + Math.abs(k) * 0.12, fan), w: 1.05, h: 1.45,
      r: k * 20 * fan, o: Math.min(1, fan) });
  }
  f.gfront.push({ a: 'ring', x: ax, y: 0, w: 1.9, h: 1.9, o: cos > 0 ? 1 : 0 });
  f.avatar.ring = { c: C.ring, w: 0.05, p: outCubic(seg(t, 0.85, 1.2)), o: 1 };
  twinkles(f.front, rng(seed, 121), 8, t, 1.0, 3.0, { x0: P - 2.8, x1: P + 2.8, y0: -0.7, y1: 0.7 }, C.glow, 0.24);
  const T = lookTitle(f, C, 0.3);
  T.sub.o = seg(t, 0.95, 1.2) * (1 - seg(t, 3.15, 3.3));
  eachLetter(T, t, 0.9, 0.06, 0.3, (L, p) => {
    L.o = clamp(p * 3);
    L.dx = (1 - outCubic(p)) * 1.2;
    L.r = (1 - outCubic(p)) * -20;
  });
}

/** A built-in scene used as a look's style, its colours turned into the look's ("#from": "#to" pairs). */
function recolourFrame(f, map) {
  const m = (c) => (typeof c === 'string' && map[c.toLowerCase()]) || c;
  const pieces = (list) => list.forEach((p) => {
    if (p.c) p.c = m(p.c);
  });
  [f.back, f.front, f.gback, f.gmid, f.gfront].forEach(pieces);
  f.flash.c = m(f.flash.c);
  f.plate.edge.c = m(f.plate.edge.c);
  f.plate.wash.c = m(f.plate.wash.c);
  f.avatar.ring.c = m(f.avatar.ring.c);
  const T = f.title;
  T.fill = T.fill.map(m);
  T.glow.c = m(T.glow.c);
  T.sub.c = m(T.sub.c);
}

const STYLES = { cafe, beam, drop, rise, mist, flicker, ember, stamp, swing, assemble, deal };
/** The approved scenes a look's entrance may use as its style, with its own drawings and colours. */
const SCENES = ['spotlight', 'warp', 'royal', 'thunder', 'ninja', 'pixel'];


const MOVES = { hello, spotlight, warp, royal, thunder, ninja, pixel, kindred };

/**
 * What an entrance shows t seconds after it began: the seed varies its bits, the name and the
 * player's colour (accent) are theirs.
 */
function entranceFrame(id, t, seed, name, accent) {
  const def = entranceOf(id);
  const A = accent || '#8c52ff';
  const f = blank(def, name || '', A);
  if (!(t >= 0 && t <= ENTRANCE_SECONDS)) {
    f.group.o = 0;
    f.title.o = 0;
    f.avatar.o = 0;
    f.plate.o = 0;
    return f;
  }
  if (def.data) {
    if (SCENES.includes(def.style)) {
      // an approved scene as the look's style: its motion, the look's drawings, typeface and colours
      MOVES[def.style](f, t, seed | 0, A, name || '');
      recolourFrame(f, def.recolor);
      if (def.style !== 'pixel') f.title.font = 'look';
    } else {
      (STYLES[def.style] || hello)(f, t, seed | 0, A, name || '', def.palette);
    }
    // the look's own words over the name, after the motion (a scene has words of its own)
    if (def.sub) f.title.sub.text = def.sub.toUpperCase();
  } else {
    MOVES[def.id](f, t, seed | 0, A, name || '');
  }
  return f;
}
