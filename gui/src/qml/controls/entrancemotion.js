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
];

/** The entrances that came as data (below), by id. */
const DATA_ENTRANCES = new Map();
let entranceSource = null;
let entranceCache = null;
/**
 * Each file's entrance as taken, by "id@version": a list read again takes only what is new, and keeps what was
 * found of a recorded motion (the app reads its whole list again whenever a file comes).
 */
const TAKEN = new Map();

/** The entrances the host never counts as sold (coplay/entrances.h EntranceSold): Kindred, earned with Bring your friends. */
const EARNED_IDS = ['kindred'];

/** An entrance that is earned and never sold (by the host's rule, or its file says): no Ko-fi item, and a supporter needs its proof too. */
function entranceEarned(id) {
  const e = DATA_ENTRANCES.get(id);
  return EARNED_IDS.includes(id) || !!(e && e.earned);
}

/** The entrance of an id, or the free one for an id this version does not know. */
function entranceOf(id) {
  return ENTRANCES.find((e) => e.id === id) || DATA_ENTRANCES.get(id) || ENTRANCES[0];
}

// ------------------------------------------------------------------ entrances that come as data

/**
 * Every entrance after Pop in comes as data: the entrance's signed file (docs/entrances.md) names it, its colour,
 * whether it is earned, its look for a look's own, the plate's size, and how it moves: by a style of this file's
 * (STYLES: drop, rise, mist, flicker, ember, stamp, swing, assemble, deal) with the colours it takes ("palette", by
 * the style's names) and the line over the name ("sub", the look's own words); or by its own recorded motion
 * ("timeline", see timelineData()). It carries its drawings, its sound and a look's typeface (the title's font is
 * then "look": the app shows it in that face). So a new entrance needs no new app.
 */
const HEX6 = /^#[0-9a-f]{6}$/i;
/** The styles a look's entrance may move by, with its own drawings and colours (their functions below). */
const STYLES = { drop, rise, mist, flicker, ember, stamp, swing, assemble, deal };
const ID = /^[a-z0-9-]{1,32}$/;

/**
 * An entrance file's JSON as an entrance of this list, or null. Lazy (the lists take it so): a recorded motion's
 * frames are checked as it first plays (timelineTake(): one that is not one plays nothing), not all of it now.
 */
function entranceData(json, lazy = false) {
  if (!json || typeof json !== 'object' || !ID.test(json.id) || ENTRANCES.some((e) => e.id === json.id)) return null;
  if (typeof json.name !== 'string' || !json.name.trim() || json.name.length > 40) return null;
  // a style of this file's, or its own motion recorded
  const timeline = json.timeline === undefined ? null : timelineData(json.timeline, lazy);
  if (json.timeline !== undefined ? !timeline : !Object.prototype.hasOwnProperty.call(STYLES, json.style)) return null;
  // the style's colours by their names
  const palette = {};
  if (json.palette !== undefined) {
    if (!json.palette || typeof json.palette !== 'object' || Array.isArray(json.palette)) return null;
    const pairs = Object.entries(json.palette);
    if (pairs.length > 32) return null;
    for (const [k, c] of pairs) {
      if (!HEX6.test(c) || !/^[a-z][a-z0-9]{0,23}$/.test(k)) return null;
      palette[k] = c.toLowerCase();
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
    id: json.id, name: json.name.trim(), premium: true, data: true, earned: json.earned === true, look, color,
    style: timeline ? '' : json.style, timeline, palette, sub: sub.trim(), plate: { w: pl.w, h: pl.h },
  };
}

/**
 * The app's list as plain data: the app hands over its C++ lists as Qt's sequences, not arrays (Array.isArray
 * is false, also for each list inside an item), with a length and indices; JSON keeps them as arrays. A page's
 * list is already plain and is used as it is.
 * @param {*} list
 * @returns {Array<object>}
 */
function plainList(list) {
  if (!list || typeof list !== 'object' || typeof list.length !== 'number') return [];
  try {
    const copy = JSON.parse(JSON.stringify(Array.from(list)));
    return Array.isArray(copy) ? copy : [];
  } catch (e) {
    return [];
  }
}

/** The entrances that came as data, from their files' JSON (replacing the ones before). Returns allEntrances(). */
function setEntranceData(list) {
  if (list === entranceSource) return allEntrances();
  entranceSource = list;
  DATA_ENTRANCES.clear();
  entranceCache = null;
  for (const json of Array.isArray(list) ? list : plainList(list)) addEntranceData(json);
  return allEntrances();
}

/** One entrance's data from its file's JSON, taken once a version (a file's "version"). Whether it was taken. */
function addEntranceData(json) {
  const key = json && typeof json === 'object' && Number.isInteger(json.version) ? `${json.id}@${json.version}` : '';
  const e = key && TAKEN.has(key) ? TAKEN.get(key) : entranceData(json, true);
  if (key) TAKEN.set(key, e);
  if (!e) return false;
  DATA_ENTRANCES.set(e.id, e);
  entranceCache = null;
  return true;
}

/**
 * The entrances that came as data, as the app lists them: `keys` their "id@version", `json(id)` one's data (its
 * file's JSON as an object). Only those not taken yet are read; those no longer listed are forgotten. Cheap when
 * nothing changed: the app's list holds every file's recorded motion, too much to read whole for each change.
 * Returns allEntrances().
 */
function syncEntranceData(keys, json) {
  const listed = new Set();
  for (const key of Array.from(keys || [])) {
    const k = String(key);
    const id = k.slice(0, k.lastIndexOf('@'));
    if (!ID.test(id)) continue;
    listed.add(id);
    if (!TAKEN.has(k)) {
      let data = null;
      try {
        data = json(id);
      } catch (e) {
        data = null;
      }
      TAKEN.set(k, data && data.id === id ? entranceData(data, true) : null);
    }
    const e = TAKEN.get(k);
    if (e && DATA_ENTRANCES.get(id) !== e) {
      DATA_ENTRANCES.set(id, e);
      entranceCache = null;
    }
  }
  for (const id of [...DATA_ENTRANCES.keys()]) {
    if (!listed.has(id)) {
      DATA_ENTRANCES.delete(id);
      entranceCache = null;
    }
  }
  entranceSource = null;
  return allEntrances();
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

// ------------------------------------------------------------------ entrances recorded as timelines

/**
 * An entrance may carry its motion recorded (its file's "timeline", docs/entrances.md): the frames entranceFrame()
 * gives with no name, `fps` times a second for ENTRANCE_SECONDS, in one to four takes (a seed picks one, and
 * "seeds" says each take's own), and how the name's letters come ("letters", below). Each take is one list of
 * whole numbers, frame after frame, laid out as FRAME, then the title's fill, the plate's ghosts, the letters'
 * numbers ("g") and the five lists of pieces (each its count, then each piece as its kind's index into
 * PIECE_KINDS and its fields): a number in thousandths, a colour, a drawing or a text as its index into
 * "colours", "art" or "texts"; a line's points as their count, then each. A colour "accent" is the player's own.
 */
const FRAME = [
  ['dim', 'n'], ['vig', 'n'], ['flash.o', 'n'], ['flash.c', 'c'], ['shake.x', 'n'], ['shake.y', 'n'],
  ['group.x', 'n'], ['group.y', 'n'], ['group.r', 'n'], ['group.s', 'n'], ['group.o', 'n'],
  ['plate.a', 'a'], ['plate.x', 'n'], ['plate.w', 'n'], ['plate.h', 'n'], ['plate.o', 'n'], ['plate.sx', 'n'],
  ['plate.sy', 'n'], ['plate.reveal', 'n'], ['plate.from', 's'], ['plate.edge.o', 'n'], ['plate.edge.c', 'c'],
  ['plate.sheen.p', 'n'], ['plate.sheen.o', 'n'], ['plate.wash.o', 'n'], ['plate.wash.c', 'c'],
  ['avatar.x', 'n'], ['avatar.y', 'n'], ['avatar.d', 'n'], ['avatar.o', 'n'], ['avatar.s', 'n'], ['avatar.r', 'n'],
  ['avatar.shape', 's'], ['avatar.pixels', 'n'], ['avatar.ring.c', 'c'], ['avatar.ring.w', 'n'], ['avatar.ring.p', 'n'],
  ['avatar.ring.o', 'n'],
  ['title.x', 'n'], ['title.y', 'n'], ['title.size', 'n'], ['title.font', 's'], ['title.track', 'n'], ['title.o', 'n'],
  ['title.glow.c', 'c'], ['title.glow.o', 'n'], ['title.glow.r', 'n'], ['title.shadow.dx', 'n'], ['title.shadow.dy', 'n'],
  ['title.shadow.c', 'c'], ['title.shadow.o', 'n'], ['title.sub.text', 's'], ['title.sub.o', 'n'], ['title.sub.dx', 'n'],
  ['title.sub.dy', 'n'], ['title.sub.c', 'c'], ['title.sub.track', 'n'], ['title.sub.font', 's'],
];
/** Each kind of piece and its fields in order (n a number, c a colour, a a drawing, p a line's points). */
const PIECES = {
  art: [['a', 'a'], ['x', 'n'], ['y', 'n'], ['w', 'n'], ['h', 'n'], ['r', 'n'], ['o', 'n'], ['sx', 'n'], ['sy', 'n']],
  glow: [['x', 'n'], ['y', 'n'], ['w', 'n'], ['h', 'n'], ['c', 'c'], ['o', 'n']],
  shaft: [['x1', 'n'], ['y1', 'n'], ['w1', 'n'], ['x2', 'n'], ['y2', 'n'], ['w2', 'n'], ['c', 'c'], ['o', 'n']],
  streak: [['x', 'n'], ['y', 'n'], ['len', 'n'], ['r', 'n'], ['w', 'n'], ['c', 'c'], ['o', 'n']],
  ring: [['x', 'n'], ['y', 'n'], ['d', 'n'], ['w', 'n'], ['c', 'c'], ['o', 'n'], ['a0', 'n'], ['a1', 'n']],
  line: [['pts', 'p'], ['w', 'n'], ['c', 'c'], ['o', 'n']],
  confetti: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['r', 'n'], ['sx', 'n'], ['c', 'c'], ['dk', 'n'], ['o', 'n']],
  dot: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['r', 'n'], ['c', 'c'], ['o', 'n']],
  glint: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['r', 'n'], ['c', 'c'], ['o', 'n']],
  bulb: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['c', 'c'], ['o', 'n']],
  pix: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['c', 'c'], ['o', 'n']],
  heart: [['x', 'n'], ['y', 'n'], ['s', 'n'], ['r', 'n'], ['c', 'c'], ['o', 'n']],
};
const PIECE_KINDS = Object.keys(PIECES);
const LISTS = ['back', 'front', 'gback', 'gmid', 'gfront'];
/** What a piece's field is when it has none (an art piece unscaled, a dot unturned, confetti unshaded). */
const PIECE_DEFAULT = { sx: 1, sy: 1, r: 0, dk: 1 };
const LETTER_FIELDS = ['o', 'dx', 'dy', 's', 'r'];
/** Kinds of value in a frame's list: a number, a colour, a drawing, a text, how many follow, a piece's kind. */
const N = 0;
const COLOUR = 1;
const DRAWING = 2;
const TEXT = 3;
const COUNT = 4;
const KIND = 5;
const TYPE = { n: N, c: COLOUR, a: DRAWING, s: TEXT };

function getPath(o, path) {
  return path.split('.').reduce((v, k) => (v == null ? v : v[k]), o);
}
function setPath(o, path, v) {
  const keys = path.split('.');
  const last = keys.pop();
  keys.reduce((x, k) => x[k], o)[last] = v;
}

/**
 * A frame as a take's numbers (for the recorder; the tables gather the colours, drawings and texts as it goes:
 * {colours, art, texts}, each a Map of a value to its index). `g`: the letters' numbers at this moment.
 */
function encodeTimelineFrame(f, tables, g = []) {
  const out = [];
  const index = (map, v) => {
    if (!map.has(v)) map.set(v, map.size);
    return map.get(v);
  };
  const value = (type, v) => {
    if (type === 'n') out.push(Math.round((v || 0) * 1000));
    else if (type === 'c') out.push(index(tables.colours, String(v).toLowerCase()));
    else if (type === 'a') out.push(index(tables.art, v));
    else if (type === 's') out.push(index(tables.texts, String(v)));
    else if (type === 'p') {
      out.push(v.length);
      v.forEach((x) => out.push(Math.round(x * 1000)));
    }
  };
  FRAME.forEach(([path, type]) => value(type, getPath(f, path)));
  out.push(f.title.fill.length);
  f.title.fill.forEach((c) => value('c', c));
  out.push(f.plate.ghosts.length);
  f.plate.ghosts.forEach((gh) => {
    value('a', gh.a);
    ['dx', 'dy', 'o'].forEach((k) => value('n', gh[k]));
  });
  out.push(g.length);
  g.forEach((v) => value('n', v));
  for (const list of LISTS) {
    out.push(f[list].length);
    for (const piece of f[list]) {
      const kind = piece.k || 'art';
      if (!PIECES[kind]) throw new Error(`no piece kind ${kind}`);
      out.push(PIECE_KINDS.indexOf(kind));
      for (const [k, type] of PIECES[kind]) value(type, piece[k] === undefined ? PIECE_DEFAULT[k] : piece[k]);
    }
  }
  return out;
}

/** A line's points among a piece's fields (its count, then the numbers), beside N, COLOUR, DRAWING and TEXT. */
const POINTS = 6;
/** The kinds of FRAME's values, and of each piece's fields by its kind's index: a frame is read without looking them up. */
const FRAME_KINDS = FRAME.map(([, type]) => TYPE[type]);
const PIECE_FIELDS = PIECE_KINDS.map((kind) => PIECES[kind].map(([, type]) => (type === 'p' ? POINTS : TYPE[type])));
const FILL_KINDS = [COLOUR];
const GHOST_KINDS = [DRAWING, N, N, N];
const NUMBER_KINDS = [N];

/**
 * Values of the kinds `kinds` from data at i (each a whole number, a colour, drawing or text one of the timeline's
 * tables): where they end, or -1 where they are not. Into `vals` where one is given (a frame drawn), else checked.
 */
function readKinds(data, i, kinds, tl, vals) {
  const n = data.length;
  for (let k = 0; k < kinds.length; k++) {
    const kind = kinds[k];
    if (i < 0 || i >= n) return -1;
    const v = data[i++];
    if (!Number.isInteger(v) || v > 1e7 || v < -1e7) return -1;
    if (kind === POINTS) {
      if (v < 0 || v > 64 || v % 2 || i + v > n) return -1;
      if (vals) vals.push(v);
      for (let q = 0; q < v; q++) {
        const p = data[i++];
        if (!Number.isInteger(p) || p > 1e7 || p < -1e7) return -1;
        if (vals) vals.push(p);
      }
      continue;
    }
    if (kind === COLOUR ? !(v >= 0 && v < tl.colours.length) : kind === DRAWING ? !(v >= 0 && v < tl.art.length)
      : kind === TEXT ? !(v >= 0 && v < tl.texts.length) : false) return -1;
    if (vals) vals.push(v);
  }
  return i;
}

/** How many follow (from min to max) at i, then that many runs of `kinds`: where they end, or -1. */
function readCounted(data, i, min, max, kinds, tl, vals) {
  if (i < 0 || i >= data.length) return -1;
  const c = data[i++];
  if (!Number.isInteger(c) || c < min || c > max) return -1;
  if (vals) vals.push(c);
  for (let k = 0; k < c && i >= 0; k++) i = readKinds(data, i, kinds, tl, vals);
  return i;
}

/** Each piece's number of fields by its kind's index, and where a line's points count stands among them (-1: none). */
const PIECE_SIZES = PIECE_FIELDS.map((f) => f.length);
const PIECE_POINTS = PIECE_FIELDS.map((f) => f.indexOf(POINTS));

/**
 * Where a take's frame from `at` ends, by its counts and kinds alone (its values are checked as it is drawn,
 * frameEnd()): a recorded motion is found quickly as it first plays. -1 where its counts are not.
 */
function frameSkip(data, at) {
  const n = data.length;
  const count = (i, min, max) => (i >= 0 && i < n && Number.isInteger(data[i]) && data[i] >= min && data[i] <= max ? data[i] : -1);
  let i = at + FRAME_KINDS.length;
  let c = count(i, 1, 6);
  if (c < 0) return -1;
  i += 1 + c;
  c = count(i, 0, 8);
  if (c < 0) return -1;
  i += 1 + 4 * c;
  c = count(i, 0, 8);
  if (c < 0) return -1;
  i += 1 + c;
  for (let l = 0; l < LISTS.length; l++) {
    c = count(i, 0, 240);
    if (c < 0) return -1;
    i++;
    for (let k = 0; k < c; k++) {
      const kind = count(i, 0, PIECE_SIZES.length - 1);
      if (kind < 0) return -1;
      i++;
      const at = PIECE_POINTS[kind];
      if (at >= 0) {
        // the fields before its points, its points' count and points, the fields after them
        const pts = count(i + at, 0, 64);
        if (pts < 0 || pts % 2) return -1;
        i += PIECE_SIZES[kind] + pts;
      } else {
        i += PIECE_SIZES[kind];
      }
    }
  }
  return i <= n ? i : -1;
}

/**
 * A take's frame from `at`: where the next one begins, or -1 where it is not one (out of its tables). Its values
 * (the counts and the pieces' kinds among them) go into `vals` where one is given, in order, for fillFrame().
 */
function frameEnd(data, at, tl, vals = null) {
  let i = readKinds(data, at, FRAME_KINDS, tl, vals);
  i = readCounted(data, i, 1, 6, FILL_KINDS, tl, vals);
  i = readCounted(data, i, 0, 8, GHOST_KINDS, tl, vals);
  i = readCounted(data, i, 0, 8, NUMBER_KINDS, tl, vals);
  for (let l = 0; l < LISTS.length; l++) {
    if (i < 0 || i >= data.length) return -1;
    const c = data[i++];
    if (!Number.isInteger(c) || c < 0 || c > 240) return -1;
    if (vals) vals.push(c);
    for (let k = 0; k < c; k++) {
      if (i >= data.length) return -1;
      const kind = data[i++];
      if (!Number.isInteger(kind) || kind < 0 || kind >= PIECE_FIELDS.length) return -1;
      if (vals) vals.push(kind);
      i = readKinds(data, i, PIECE_FIELDS[kind], tl, vals);
      if (i < 0) return -1;
    }
  }
  return i;
}

/** Puts a frame's values into f (the player's colour for "accent"); returns its letters' numbers. */
function fillFrame(f, vals, tl, accent) {
  let i = 0;
  const value = (type) => {
    const v = vals[i++];
    if (type === 'n') return v / 1000;
    if (type === 'c') return tl.colours[v] === 'accent' ? accent : tl.colours[v];
    if (type === 'a') return tl.art[v];
    return tl.texts[v];
  };
  FRAME.forEach(([path, type]) => setPath(f, path, value(type)));
  f.title.fill = Array.from({ length: vals[i++] }, () => value('c'));
  f.plate.ghosts = Array.from({ length: vals[i++] }, () => ({ a: value('a'), dx: value('n'), dy: value('n'), o: value('n') }));
  const g = Array.from({ length: vals[i++] }, () => value('n'));
  for (const list of LISTS) {
    f[list] = Array.from({ length: vals[i++] }, () => {
      const kind = PIECE_KINDS[vals[i++]];
      const piece = kind === 'art' ? {} : { k: kind };
      for (const [k, type] of PIECES[kind]) {
        if (type === 'p') piece[k] = Array.from({ length: vals[i++] }, () => vals[i++] / 1000);
        else piece[k] = value(type);
      }
      return piece;
    });
  }
  return g;
}

const SCRAMBLE = 'ABCDEFGHJKLMNPQRSTUVWXYZ0123456789#%&@$<>/';
/** A letter being decoded: a sign that changes 30 times a second. */
function scrambled(seed, n, t) {
  return SCRAMBLE[Math.floor(hash(seed * 977 + n * 131 + Math.floor(t * 30)) * SCRAMBLE.length)];
}

const num = (v, lo, hi) => typeof v === 'number' && Number.isFinite(v) && v >= lo && v <= hi;
const ints = (a, n, max) => Array.isArray(a) && a.length === n && a.every((v) => Number.isInteger(v) && Math.abs(v) <= max);

/**
 * How the name's letters come (a timeline's "letters"): letter i (of n) on its way from start + i * step (step at
 * most `fit` / n, where it says) for `dur` seconds, at p (0..1) of it, its o, dx, dy, s and r from "curve" (each
 * `samples` + 1 values in thousandths, from just after 0 to just before 1; "before" and "after" outside). Or:
 * "typed" (each there at its moment); "sweep" (lit by a light passing over its place: the frame's letters' numbers
 * `at` and `back`). "alt": fields turned the other way on every other letter; "fade": a letters' number its o is
 * multiplied by; "fadeEach": each going in turn [start, step, dur]; "scramble": signs until each is there;
 * "cursor": a blinking block after the letters there ({hz, extra, until}); "pixel": the pixel font for a name it
 * has every letter of; "dust": bits thrown off each letter as it comes ({list, kind, delay, life, y, s, c, o,
 * each, takes: for each take the bits' [vx, vy] for each letter in turn, in thousandths}).
 */
function lettersData(L, tl, takes) {
  if (!L || typeof L !== 'object' || !num(L.start, 0, 4) || !num(L.step, 0, 1)) return null;
  const out = { start: L.start, step: L.step, fit: 0, dur: 0, typed: L.typed === true, sweep: null, curve: null, alt: [],
    fade: -1, fadeEach: null, scramble: L.scramble === true, cursor: null, pixel: L.pixel === true, dust: null };
  if (L.fit !== undefined && !num(L.fit, 0, 4)) return null;
  out.fit = L.fit || 0;
  if (L.sweep !== undefined) {
    const S = L.sweep;
    if (!S || !Number.isInteger(S.at) || !Number.isInteger(S.back) || S.at < 0 || S.at > 7 || S.back < 0 || S.back > 7
      || !num(S.reach, -4, 4) || !num(S.width, 0.01, 4) || !num(S.low, 0, 1) || !num(S.swell, -1, 1)) return null;
    out.sweep = { at: S.at, back: S.back, reach: S.reach, width: S.width, low: S.low, swell: S.swell };
  } else if (!out.typed) {
    const C = L.curve;
    if (!num(L.dur, 0.01, 4) || !C || !Number.isInteger(C.samples) || C.samples < 1 || C.samples > 128) return null;
    out.dur = L.dur;
    out.curve = { samples: C.samples };
    for (const k of LETTER_FIELDS) {
      if (!ints(C[k], C.samples + 1, 1e6)) return null;
      out.curve[k] = C[k];
    }
    if (!ints(L.before, 5, 1e6) || !ints(L.after, 5, 1e6)) return null;
    out.before = L.before;
    out.after = L.after;
  }
  if (L.alt !== undefined && !(Array.isArray(L.alt) && L.alt.every((k) => LETTER_FIELDS.includes(k)))) return null;
  out.alt = L.alt || [];
  if (L.fade !== undefined && !(Number.isInteger(L.fade) && L.fade >= 0 && L.fade <= 7)) return null;
  out.fade = L.fade === undefined ? -1 : L.fade;
  if (L.fadeEach !== undefined && !(Array.isArray(L.fadeEach) && L.fadeEach.length === 3 && num(L.fadeEach[0], 0, 4)
    && num(L.fadeEach[1], 0, 1) && num(L.fadeEach[2], 0.01, 4))) return null;
  out.fadeEach = L.fadeEach || null;
  if (L.cursor !== undefined) {
    const K = L.cursor;
    if (!K || !num(K.hz, 0.1, 30) || !num(K.extra, 0, 4) || (K.until !== undefined && !num(K.until, 0, 4))) return null;
    out.cursor = { hz: K.hz, extra: K.extra, until: K.until === undefined ? Infinity : K.until };
  }
  if (L.dust !== undefined) {
    const D = L.dust;
    if (!D || !LISTS.includes(D.list) || !['dot', 'glint', 'pix'].includes(D.kind) || !num(D.delay, 0, 4) || !num(D.life, 0.01, 4)
      || !num(D.y, -4, 4) || !num(D.s, 0, 1) || !num(D.o, 0, 1) || !Number.isInteger(D.each) || D.each < 1 || D.each > 4
      || !Number.isInteger(D.c) || D.c < 0 || D.c >= tl.colours.length || !Array.isArray(D.takes) || D.takes.length !== takes) return null;
    for (const v of D.takes) if (!Array.isArray(v) || v.length % (2 * D.each) || v.length > 2 * D.each * 64 || !ints(v, v.length, 1e6)) return null;
    out.dust = { list: D.list, kind: D.kind, delay: D.delay, life: D.life, y: D.y, s: D.s, c: D.c, o: D.o, each: D.each, takes: D.takes };
  }
  return out;
}

/**
 * A timeline (an entrance file's "timeline"), checked and ready to play, or null. Lazy: its takes' frames are found
 * and checked as each first plays (timelineTake()), not all now.
 */
function timelineData(json, lazy = false) {
  if (!json || typeof json !== 'object' || !Number.isInteger(json.fps) || json.fps < 10 || json.fps > 120) return null;
  const strings = (a, max, re) => Array.isArray(a) && a.length >= 1 && a.length <= max && a.every((v) => typeof v === 'string' && re.test(v));
  if (!strings(json.colours, 96, /^(#[0-9a-f]{6}|accent)$/i) || !strings(json.art, 24, ID)) return null;
  if (!strings(json.texts, 128, /^[^\u0000-\u001f]{0,40}$/)) return null;
  const tl = { fps: json.fps, colours: json.colours.map((c) => c.toLowerCase()), art: json.art, texts: json.texts };
  const takes = json.variants;
  if (!Array.isArray(takes) || takes.length < 1 || takes.length > 4) return null;
  if (!Array.isArray(json.seeds) || json.seeds.length !== takes.length || !json.seeds.every((v) => Number.isInteger(v) && v >= 0 && v < 2 ** 31)) return null;
  tl.frames = Math.ceil(ENTRANCE_SECONDS * json.fps) + 1;
  tl.variants = [];
  for (const data of takes) {
    if (!Array.isArray(data) || data.length > 400000) return null;
    tl.variants.push({ data, starts: null, bad: false });
  }
  tl.seeds = json.seeds;
  tl.letters = lettersData(json.letters, tl, takes.length);
  if (!tl.letters) return null;
  // every take's frames now and every value checked, unless lazy (then each take found as it first plays, each frame's
  // values checked as it is drawn)
  tl.lazy = !!lazy;
  for (let take = 0; !lazy && take < tl.variants.length; take++) if (!timelineTake(tl, take)) return null;
  return tl;
}

/**
 * A take of a timeline with its frames found and checked (a recorded motion is large: found as it first plays, and
 * lazily only as far as frame `upTo`, the rest as it plays on); null for one that is not one (a frame out of its
 * tables, too few or too many).
 */
function timelineTake(tl, take, upTo = Infinity) {
  const v = tl.variants[take];
  if (!v || v.bad) return null;
  if (!v.starts) {
    v.starts = [];
    v.at = 0;
  }
  const want = Math.min(tl.frames, upTo + 1);
  while (v.at < v.data.length && v.starts.length < want) {
    const end = tl.lazy ? frameSkip(v.data, v.at) : frameEnd(v.data, v.at, tl);
    if (end < 0) {
      v.bad = true;
      return null;
    }
    v.starts.push(v.at);
    v.at = end;
  }
  // found all of it: exactly its frames
  if (v.at >= v.data.length ? v.starts.length !== tl.frames : v.starts.length >= tl.frames) {
    v.bad = true;
    return null;
  }
  if (v.starts.length < want) {
    v.bad = true;
    return null;
  }
  return v;
}

/** The letters of a name of n at t, as the timeline's "letters" say; and its bits, cursor and font. */
function timelineLetters(f, L, tl, take, g, t, seed, name) {
  const T = f.title;
  const n = Array.from(name).length;
  const step = L.fit ? Math.min(L.step, L.fit / Math.max(1, n)) : L.step;
  let shown = 0;
  T.letters = [];
  for (let i = 0; i < n; i++) {
    const at = L.start + i * step;
    const one = { o: 1, dx: 0, dy: 0, s: 1, r: 0, ch: '' };
    let p;
    if (L.sweep) {
      const S = L.sweep;
      const hit = clamp((letterX(i, n) + S.reach - (g[S.at] || 0)) / S.width);
      const back = g[S.back] || 0;
      one.o = S.low + (1 - S.low) * Math.max(hit, back);
      one.s = 1 + S.swell * Math.sin(Math.PI * hit) * (1 - back);
      p = 1;
    } else if (L.typed) {
      p = t >= at ? 1 : 0;
      one.o = p;
    } else {
      p = seg(t, at, at + L.dur);
      let v;
      if (p <= 0) v = L.before;
      else if (p >= 1) v = L.after;
      else {
        const pos = p * L.curve.samples;
        const k = Math.min(L.curve.samples - 1, Math.floor(pos));
        const u = pos - k;
        v = LETTER_FIELDS.map((key) => lerp(L.curve[key][k], L.curve[key][k + 1], u));
      }
      LETTER_FIELDS.forEach((key, j) => {
        one[key] = (v[j] / 1000) * (L.alt.includes(key) && i % 2 ? -1 : 1);
      });
      if (L.scramble && p > 0 && p < 1) one.ch = scrambled(seed, i, t);
    }
    if (p > 0) shown = i + 1;
    if (L.fade >= 0) one.o *= g[L.fade] === undefined ? 1 : g[L.fade];
    if (L.fadeEach) one.o *= 1 - seg(t, L.fadeEach[0] + i * L.fadeEach[1], L.fadeEach[0] + L.fadeEach[2] + i * L.fadeEach[1]);
    T.letters.push(one);
  }
  if (L.cursor) {
    const done = L.start + n * step + L.cursor.extra;
    T.cursor = {
      o: t < L.start || t > L.cursor.until ? 0 : t < done ? 1 : Math.floor((t - done) * L.cursor.hz) % 2 === 0 ? 1 : 0, at: shown,
    };
  }
  if (L.pixel) T.font = pixelReady(name) ? 'pixel' : 'sans';
  if (L.dust) {
    const D = L.dust;
    const v = D.takes[take];
    for (let i = 0; i < n; i++) {
      const tau = t - (L.start + i * step + D.delay);
      const x = letterX(i, n);
      for (let j = 0; j < D.each; j++) {
        const q = (i * D.each + j) * 2;
        if (q + 1 >= v.length || tau <= 0 || tau >= D.life) continue;
        f[D.list].push({ k: D.kind, x: x + (v[q] / 1000) * tau, y: D.y + (v[q + 1] / 1000) * tau, s: D.s, c: tl.colours[D.c], o: D.o * (1 - tau / D.life) });
      }
    }
  }
}

/**
 * An entrance's recorded frame at t: the one at or before it, as recorded (not blended with the next: a bit born
 * again elsewhere, or a scene's stepped motion, would pass through what was never drawn), then its letters at t.
 */
function replayTimeline(f, tl, t, seed, name, accent) {
  const take = (seed >>> 0) % tl.variants.length;
  const pos = Math.max(0, t * tl.fps);
  // as far as the frame after this one
  const v = timelineTake(tl, take, Math.floor(pos + 1e-6) + 1);
  // a take that is not one plays nothing
  if (!v) {
    f.group.o = 0;
    f.title.o = 0;
    f.avatar.o = 0;
    f.plate.o = 0;
    return;
  }
  const last = tl.frames - 1;
  const i0 = Math.min(last, Math.floor(pos + 1e-6));
  const vals = [];
  // a frame whose values are not (a take found by its counts alone): nothing
  if (frameEnd(v.data, v.starts[i0], tl, vals) !== (i0 < last ? v.starts[i0 + 1] : v.data.length)) {
    f.group.o = 0;
    f.title.o = 0;
    f.avatar.o = 0;
    f.plate.o = 0;
    return;
  }
  let g = fillFrame(f, vals, tl, accent);
  // the letters' numbers move smoothly (a light's place, a fade): those between two frames
  const u = pos - i0;
  if (g.length && i0 < last && u > 1e-6) {
    const nextVals = [];
    const ok = i0 + 2 < v.starts.length ? frameEnd(v.data, v.starts[i0 + 1], tl, nextVals) === v.starts[i0 + 2]
      : frameEnd(v.data, v.starts[i0 + 1], tl, nextVals) >= 0;
    const next = ok ? globalsOf(nextVals) : [];
    if (next.length === g.length) g = g.map((x, j) => x + (next[j] - x) * u);
  }
  timelineLetters(f, tl.letters, tl, take, g, t, tl.seeds[take], name);
}

/** A frame's letters' numbers (after FRAME, the fill and the ghosts). */
function globalsOf(vals) {
  let i = FRAME.length;
  i += 1 + vals[i];
  i += 1 + 4 * vals[i];
  return vals.slice(i + 1, i + 1 + vals[i]).map((v) => v / 1000);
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
  if (def.timeline) {
    // its own motion, recorded (its colours, typeface and words as they were made)
    replayTimeline(f, def.timeline, t, seed | 0, name || '', A);
  } else if (def.data) {
    STYLES[def.style](f, t, seed | 0, A, name || '', def.palette);
    // the look's own words over the name, after the motion
    if (def.sub) f.title.sub.text = def.sub.toUpperCase();
  } else {
    hello(f, t, seed | 0, A);
  }
  return f;
}
