// GENERATED from web/js/emotemotion.js (the same text without `export`, as a QML library):
// change that file, then run: node scripts/emotes/copy-motion.mjs
.pragma library

// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The emotes of a session and how each one moves: one picture (web/img/emotes/<pack>/<id>.svg)
// with its own motion and its own little bits flying off (sparks, tears, embers, hearts, ...),
// as a pure function of the time since it was sent. The app draws them with the same functions
// (gui/src/qml/emotemotion.js, the same text without `export`; test/web/emotes.test.mjs keeps
// the two alike), so an emote looks the same in the app, on the page and in the phone apps.
//
// A frame: {x, y, sx, sy, r, o, fx}. x and y move the picture's centre, in units of its size
// (1 = its width), sx and sy scale it, r turns it (degrees), o is its opacity. fx are the bits
// around it: {k, x, y, s, r, o, c} with k one of "spark", "ember", "heart", "tear", "line",
// "zig", "puff", "dot", "ring", "glow"; x and y their centre and s their size, in the same
// units; c a colour where the kind takes one (dot, line, ring, glow, spark, pixel). "pixel" is a square
// with sharp corners, "zee" a sleepy Z. Hearts and tears keep their own pink and blue unless `tinted`
// (a pack's data recoloured them, or a look's motion means its colour): then they are c too.

/** How long an emote stays over the picture, in seconds. */
const EMOTE_SECONDS = 2.4;
/** How long it stays at the player's name. */
const CHIP_SECONDS = 2.0;
/** Sent no more often than this (ms): the host drops what comes faster. */
const EMOTE_GAP_MS = 1000;

/**
 * The app's own pack: "free", for everybody. Every other pack (the premium ones, Kindred, each look's) comes as
 * data, in its signed file (see setPackData()), and is for whoever owns it (or supports the project).
 * The order of a pack's emotes is their number on the wire, on the keys 1 to 8 and on the
 * controller (the D-pad up, right, down, left, then the face buttons in the same order).
 */
const EMOTE_PACKS = [
  {
    id: 'free', name: 'Free', premium: false, emotes: [
      { id: 'gg', name: 'GG', color: '#9b5cff' },
      { id: 'laugh', name: 'Haha', color: '#ffc93c' },
      { id: 'fire', name: 'Fire', color: '#ff6a1f' },
      { id: 'heart', name: 'Heart', color: '#ff4f7b' },
      { id: 'wow', name: 'Wow', color: '#36d6ff' },
      { id: 'thumbs', name: 'Thumbs up', color: '#ffc43d' },
      { id: 'clap', name: 'Applause', color: '#ff8a1c' },
      { id: 'shock', name: 'Shock', color: '#7f9cff' },
    ],
  },
];

/** A pack that is earned and never sold (Kindred): no Ko-fi item, and a supporter needs its proof too. */
function packEarned(packId) {
  const pack = packOf(packId);
  return !!(pack && pack.earned);
}

/** Whether a pack's bits have the stickers' white edge (a pack's file may say "neon" or "pixel" instead). */
function bitsEdged(packId) {
  const pack = packOf(packId);
  return !(pack && pack.data) || pack.bits === 'edged';
}

/** {pack, emote, index} of a pack's id and an emote's number, or null for one this version does not know. */
function emoteOf(packId, index) {
  const pack = packOf(packId);
  if (!pack || !(index >= 0 && index < pack.emotes.length)) return null;
  return { pack, emote: pack.emotes[index], index };
}

// ------------------------------------------------------------------ packs that come as data

/**
 * Every pack after the free one comes as data: the pack's signed file (docs/emotes.md) names the pack, its bits'
 * style ("bits") and whether it is earned, and for each emote its name, its colour, how it moves, and its feeling
 * for the game night ("gg", "laugh", "cheer", "surprise" or none). It moves by one of this file's motions, by name
 * ("<pack>.<emote>", e.g. "look.steam"), with the colours its bits take instead of the motion's own ("recolor",
 * up to eight "#rrggbb": "#rrggbb"); or by its own recorded motion ("track", see trackData()), which this file
 * replays. So a new pack needs no new app: the apps hand each file's JSON to setPackData().
 */
const DATA_PACKS = new Map();
let dataSource = null;
let allCache = null;
const HEX = /^#[0-9a-f]{6}$/i;
const PART = /^[a-z0-9-]{1,32}$/;
const FEELING_WORDS = ['gg', 'laugh', 'cheer', 'surprise'];

/**
 * A pack file's JSON as a pack of this list ({id, name, premium, data, look, bits, emotes}), or null. Lazy (the
 * lists take it so): its emotes' recorded motions are checked as each first plays, not all of them now.
 */
function packData(json, lazy = false) {
  if (!json || typeof json !== 'object' || !PART.test(json.id) || json.id === 'free') return null;
  if (typeof json.name !== 'string' || !json.name.trim() || json.name.length > 40) return null;
  if (!Array.isArray(json.emotes) || json.emotes.length !== 8) return null;
  const emotes = [];
  for (const e of json.emotes) {
    if (!e || !PART.test(e.id) || typeof e.name !== 'string' || !e.name.trim() || e.name.length > 32) return null;
    const named = typeof e.motion === 'string' && /^[a-z0-9]{1,16}\.[a-z0-9]{1,24}$/.test(e.motion);
    const track = e.track === undefined ? null : trackData(e.track, lazy);
    if (!HEX.test(e.color) || (e.motion !== undefined && !named) || (e.track !== undefined && !track) || (!named && !track)) return null;
    const recolor = {};
    if (e.recolor !== undefined) {
      if (!e.recolor || typeof e.recolor !== 'object' || Array.isArray(e.recolor)) return null;
      const pairs = Object.entries(e.recolor);
      if (pairs.length > 8) return null;
      for (const [from, to] of pairs) {
        if (!HEX.test(from) || !HEX.test(to)) return null;
        recolor[from.toLowerCase()] = to.toLowerCase();
      }
    }
    const feeling = e.feeling === undefined ? '' : e.feeling;
    if (feeling !== '' && !FEELING_WORDS.includes(feeling)) return null;
    emotes.push({ id: e.id, name: e.name.trim(), color: e.color, motion: named ? e.motion : '', track, recolor, feeling });
  }
  if (new Set(emotes.map((e) => e.id)).size !== 8) return null;
  const bits = json.bits === undefined ? 'edged' : json.bits;
  if (!['edged', 'neon', 'pixel'].includes(bits)) return null;
  const look = json.look === undefined ? '' : json.look;
  if (look !== '' && !PART.test(look)) return null;
  return { id: json.id, name: json.name.trim(), premium: true, data: true, earned: json.earned === true, look, bits, emotes };
}

/**
 * A recorded motion (an emote's "track"): the frames emoteFrame() gives, sampled `fps` times a second for
 * EMOTE_SECONDS, in one to four takes ("variants": a send picks one by its seed, so bits do not fly the same way
 * each time). Each take is one list of whole numbers, frame after frame: x, y, sx, sy and o in thousandths, r in
 * tenths of a degree, then how many bits, then each bit as its kind (an index into "kinds"), x, y, s and o in
 * thousandths, r in tenths of a degree and its colour (an index into "colours"). Returns the parsed track, or
 * null for anything else.
 */
const TRACK_KINDS = ['dot', 'spark', 'line', 'heart', 'glow', 'tear', 'pixel', 'ember', 'zig', 'zee', 'puff', 'ring'];
function trackData(json, lazy = false) {
  if (!json || typeof json !== 'object' || !Number.isInteger(json.fps) || json.fps < 20 || json.fps > 120) return null;
  const kinds = json.kinds;
  const colours = json.colours;
  if (!Array.isArray(kinds) || kinds.length > 16 || !kinds.every((k) => TRACK_KINDS.includes(k))) return null;
  if (!Array.isArray(colours) || colours.length > 48 || !colours.every((c) => HEX.test(c))) return null;
  const takes = json.variants;
  if (!Array.isArray(takes) || takes.length < 1 || takes.length > 4) return null;
  const frames = Math.ceil(EMOTE_SECONDS * json.fps) + 1;
  const variants = [];
  for (const data of takes) {
    if (!Array.isArray(data) || data.length > frames * (7 + 24 * 7)) return null;
    variants.push({ data, starts: null, bad: false });
  }
  const track = { fps: json.fps, frames, kinds, colours: colours.map((c) => c.toLowerCase()), variants };
  // every take's frames now, unless lazy (the lists take them so: found as each first plays, trackTake())
  for (let take = 0; !lazy && take < variants.length; take++) if (!trackTake(track, take)) return null;
  return track;
}

/**
 * A take of a recorded motion with its frames found and checked, once (a pack's eight are many numbers: found as
 * each first plays); null for one that is not one.
 */
function trackTake(track, take) {
  const v = track.variants[take];
  if (!v || v.bad) return null;
  if (v.starts) return v;
  const data = v.data;
  const starts = [];
  let at = 0;
  while (at < data.length) {
    let ok = at + 7 <= data.length && starts.length < track.frames;
    const n = ok ? data[at + 6] : 0;
    ok = ok && Number.isInteger(n) && n >= 0 && n <= 24;
    const end = at + 7 + n * 7;
    ok = ok && end <= data.length;
    for (let i = at; ok && i < end; i++) ok = Number.isInteger(data[i]) && Math.abs(data[i]) <= 1e6;
    for (let b = at + 7; ok && b < end; b += 7) {
      ok = data[b] >= 0 && data[b] < track.kinds.length && data[b + 6] >= 0 && data[b + 6] < track.colours.length;
    }
    if (!ok) {
      v.bad = true;
      return null;
    }
    starts.push(at);
    at = end;
  }
  if (!starts.length) {
    v.bad = true;
    return null;
  }
  v.starts = starts;
  return v;
}

/** A recorded motion's frame at `t`: its picture's place, size, turn and opacity between two frames; its bits as recorded. */
function replay(track, t, seed, f) {
  const v = trackTake(track, (seed >>> 0) % track.variants.length);
  // a take that is not one shows nothing
  if (!v) {
    f.o = 0;
    return;
  }
  const last = v.starts.length - 1;
  const pos = Math.max(0, t * track.fps);
  // a frame's own time lands on it (123 / 60 * 60 is 122.999...)
  const i0 = Math.min(last, Math.floor(pos + 1e-6));
  const i1 = Math.min(last, i0 + 1);
  const u = i0 === last ? 0 : Math.max(0, pos - i0);
  const d = v.data;
  const a = v.starts[i0];
  const b = v.starts[i1];
  const at = (k, scale) => lerp(d[a + k], d[b + k], u) / scale;
  f.x = at(0, 1000);
  f.y = at(1, 1000);
  f.sx = at(2, 1000);
  f.sy = at(3, 1000);
  f.r = at(4, 10);
  f.o = at(5, 1000);
  for (let j = 0, p = a + 7; j < d[a + 6]; j++, p += 7) {
    f.fx.push({ k: track.kinds[d[p]], x: d[p + 1] / 1000, y: d[p + 2] / 1000, s: d[p + 3] / 1000, r: d[p + 4] / 10,
      o: d[p + 5] / 1000, c: track.colours[d[p + 6]], tinted: true });
  }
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

/**
 * The packs that came as data, from their files' JSON: replaces the ones before, skips what is not a pack and
 * any pack this file has of its own. Cheap to call again with the same list. Returns allPacks().
 * @param {Array<object>} list
 */
function setPackData(list) {
  if (list === dataSource) return allPacks();
  dataSource = list;
  DATA_PACKS.clear();
  allCache = null;
  for (const json of Array.isArray(list) ? list : plainList(list)) addPackData(json);
  return allPacks();
}

/**
 * Each file's pack as taken, by "id@version": a list read again takes only what is new (the app reads its whole
 * list again whenever a file comes, and a pack's recorded motions are large).
 */
const TAKEN_PACKS = new Map();

/** One pack's data, from its file's JSON (the page's packs come one by one), taken once a version. Whether it was taken. */
function addPackData(json) {
  const key = json && typeof json === 'object' && Number.isInteger(json.version) ? `${json.id}@${json.version}` : '';
  const pack = key && TAKEN_PACKS.has(key) ? TAKEN_PACKS.get(key) : packData(json, true);
  if (key) TAKEN_PACKS.set(key, pack);
  if (!pack || EMOTE_PACKS.some((p) => p.id === pack.id)) return false;
  DATA_PACKS.set(pack.id, pack);
  allCache = null;
  return true;
}

/**
 * The packs that came as data, as the app lists them: `keys` their "id@version", `json(id)` one's data (its file's
 * JSON as an object). Only those not taken yet are read; those no longer listed are forgotten. Cheap when nothing
 * changed. Returns allPacks().
 */
function syncPackData(keys, json) {
  const listed = new Set();
  for (const key of Array.from(keys || [])) {
    const k = String(key);
    const id = k.slice(0, k.lastIndexOf('@'));
    if (!PART.test(id)) continue;
    listed.add(id);
    if (!TAKEN_PACKS.has(k)) {
      let data = null;
      try {
        data = json(id);
      } catch (e) {
        data = null;
      }
      TAKEN_PACKS.set(k, data && data.id === id ? packData(data, true) : null);
    }
    const pack = TAKEN_PACKS.get(k);
    if (pack && !EMOTE_PACKS.some((p) => p.id === id) && DATA_PACKS.get(id) !== pack) {
      DATA_PACKS.set(id, pack);
      allCache = null;
    }
  }
  for (const id of [...DATA_PACKS.keys()]) {
    if (!listed.has(id)) {
      DATA_PACKS.delete(id);
      allCache = null;
    }
  }
  dataSource = null;
  return allPacks();
}

/** Every pack this app knows: its own, then those that came as data (those of no look first, each by name). */
function allPacks() {
  if (!allCache) {
    allCache = EMOTE_PACKS.concat([...DATA_PACKS.values()]
      .sort((a, b) => (a.look ? 1 : 0) - (b.look ? 1 : 0) || a.name.localeCompare(b.name)));
  }
  return allCache;
}

/** A pack by its id, its own or one that came as data, or null. */
function packOf(packId) {
  return EMOTE_PACKS.find((p) => p.id === packId) || DATA_PACKS.get(packId) || null;
}

/** An emote's feeling for the game night ("gg", "laugh", "cheer", "surprise") if its pack names one, or ''. */
function emoteFeeling(packId, emoteId) {
  const pack = DATA_PACKS.get(packId);
  const emote = pack && pack.emotes.find((e) => e.id === emoteId);
  return emote ? emote.feeling : '';
}

// ------------------------------------------------------------------ easing

function clamp(v, a, b) {
  return Math.min(b === undefined ? 1 : b, Math.max(a === undefined ? 0 : a, v));
}
function lerp(a, b, t) {
  return a + (b - a) * t;
}
function outCubic(t) {
  return 1 - Math.pow(1 - clamp(t), 3);
}
function inQuad(t) {
  const c = clamp(t);
  return c * c;
}
function outBack(t, s) {
  const k = s === undefined ? 1.70158 : s;
  const c = clamp(t) - 1;
  return c * c * ((k + 1) * c + k) + 1;
}
/** 0, up to 1 and back to 0 over `len` seconds from 0. */
function bump(t, len) {
  return t <= 0 || t >= len ? 0 : Math.sin(Math.PI * t / len);
}
function fall(t, tau) {
  return t < 0 ? 0 : Math.exp(-t / tau);
}
/** The same numbers every time for the same seed: where the bits fly. */
function noise(seed, i) {
  let h = (Math.imul(seed | 0, 0x9e3779b1) ^ Math.imul(i + 1, 0x85ebca6b)) >>> 0;
  h = Math.imul(h ^ (h >>> 15), 0x2c1b3c6d) >>> 0;
  h = Math.imul(h ^ (h >>> 12), 0x297a2d39) >>> 0;
  return ((h ^ (h >>> 15)) >>> 0) / 4294967296;
}

// ------------------------------------------------------------------ bits

/** `n` bits from the centre outwards, all at once at `t0`, out over `len` seconds. */
function burst(fx, t, t0, len, n, k, d0, d1, size, colors, seed, turn) {
  const p = (t - t0) / len;
  if (p < 0 || p >= 1) return;
  const e = outCubic(p);
  for (let i = 0; i < n; ++i) {
    const a = (i / n) * Math.PI * 2 + (turn || 0) + (noise(seed, i) - 0.5) * 0.5;
    const d = lerp(d0, d1, e) * (0.85 + 0.3 * noise(seed, i + 40));
    fx.push({
      k, x: Math.cos(a) * d, y: Math.sin(a) * d, s: size * (1 - 0.45 * p), r: 160 * p + i * 25,
      o: 1 - inQuad(p), c: colors[i % colors.length],
    });
  }
}
function ring(fx, t, t0, len, s0, s1, color) {
  const p = (t - t0) / len;
  if (p < 0 || p >= 1) return;
  fx.push({ k: 'ring', x: 0, y: 0, s: lerp(s0, s1, outCubic(p)), r: 0, o: 0.85 * (1 - p), c: color });
}
/** Bits thrown from (x0, y0) one after another, each with a speed and gravity. */
function thrown(fx, t, opt) {
  for (let i = 0; i < opt.n; ++i) {
    const dt = t - (opt.t0 + i * opt.every);
    if (dt < 0 || dt >= opt.life) continue;
    const side = opt.sides ? (i % 2 === 0 ? -1 : 1) : 1;
    const vx = (opt.vx + (noise(opt.seed, i) - 0.5) * opt.spread) * side;
    const vy = opt.vy * (0.85 + 0.3 * noise(opt.seed, i + 20));
    const x = opt.x0 * side + vx * dt + (opt.sway ? opt.sway * Math.sin(dt * 8 + i) : 0);
    const y = opt.y0 + vy * dt + 0.5 * opt.g * dt * dt;
    const p = dt / opt.life;
    // A tear flies round end first, its point trailing back where it came from (the point is the
    // picture's top): turned along its flight. Other bits spin as they were thrown.
    const r = opt.k === 'tear'
      ? Math.atan2(-(vx + (opt.sway ? opt.sway * 8 * Math.cos(dt * 8 + i) : 0)), vy + opt.g * dt) * 180 / Math.PI
      : (opt.spin || 0) * dt * side + (opt.turn || 0) * side;
    fx.push({
      k: opt.k, x, y, s: opt.size * (0.8 + 0.4 * noise(opt.seed, i + 60)) * outBack(Math.min(1, dt / 0.12), 2),
      r, o: 1 - inQuad(p), c: opt.colors[i % opt.colors.length],
    });
  }
}

// ------------------------------------------------------------------ the free pack

const FREE = {
  // Slams down onto the picture, squashes, shakes, a ring and sparks fly off
  gg(t, f, seed) {
    const hit = 0.2;
    if (t < hit) {
      const k = t / hit;
      f.sx = f.sy = 2.4 - 1.4 * k * k;
      f.o = clamp(t / 0.08);
      f.r = -16 * (1 - k);
    } else {
      const q = 0.2 * fall(t - hit, 0.09) * Math.cos((t - hit) * 38);
      f.sx = 1 + q;
      f.sy = 1 - q;
      f.x = 0.03 * fall(t - hit, 0.07) * Math.sin((t - hit) * 95);
      f.y = -0.025 * Math.sin(Math.max(0, t - 0.9) * 5);
    }
    ring(f.fx, t, hit, 0.45, 0.6, 1.9, '#b07cff');
    burst(f.fx, t, hit, 0.65, 7, 'spark', 0.38, 1.0, 0.17, ['#ffe45c', '#7ff5ff'], seed, 0.3);
  },
  // Pops up and rolls with laughter, tears flying off both sides
  laugh(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 2.5);
    const ph = Math.max(0, t - 0.2) * Math.PI * 2 * 2.6;
    const env = t < 0.2 ? 0 : fall(t - 0.2, 0.9);
    f.y = -0.09 * Math.abs(Math.sin(ph)) * env;
    f.r = 11 * Math.sin(ph) * env;
    f.sy *= 1 - 0.07 * (1 - Math.abs(Math.sin(ph))) * env;
    thrown(f.fx, t, {
      k: 'tear', n: 6, t0: 0.25, every: 0.14, life: 0.6, x0: 0.42, y0: 0.02, vx: 0.95, vy: -0.95, g: 3.8,
      spread: 0.4, size: 0.2, spin: 160, turn: 30, sides: true, colors: ['#4fb8ff'], seed,
    });
  },
  // Catches, flickers and burns, embers rising
  fire(t, f, seed) {
    const s = outBack(t / 0.32, 1.8);
    f.sx = s * (1 + 0.045 * Math.sin(t * 29) + 0.02 * Math.sin(t * 53));
    f.sy = s * (1 + 0.06 * Math.sin(t * 23 + 1) + 0.025 * Math.sin(t * 61));
    f.y = 0.5 - 0.5 * f.sy;
    f.r = 3 * Math.sin(t * 13);
    thrown(f.fx, t, {
      k: 'ember', n: 11, t0: 0.12, every: 0.11, life: 0.85, x0: 0, y0: -0.2, vx: 0, vy: -1.05, g: 0.4,
      spread: 0.55, size: 0.085, sway: 0.06, colors: ['#ffb02e', '#ff5a1f', '#ffe14d'], seed,
    });
  },
  // Beats twice, twice: lub-dub, lub-dub; small hearts float up
  heart(t, f, seed) {
    const b = 0.2 * bump(t - 0.32, 0.14) + 0.12 * bump(t - 0.5, 0.14) + 0.2 * bump(t - 0.92, 0.14) + 0.12 * bump(t - 1.1, 0.14);
    f.sx = f.sy = outBack(t / 0.24, 2) * (1 + b);
    ring(f.fx, t, 0.32, 0.5, 0.7, 1.6, '#ff6f96');
    ring(f.fx, t, 0.92, 0.5, 0.7, 1.6, '#ff6f96');
    thrown(f.fx, t, {
      k: 'heart', n: 6, t0: 0.34, every: 0.12, life: 0.95, x0: 0, y0: -0.42, vx: 0, vy: -0.7, g: 0,
      spread: 1.2, size: 0.19, sway: 0.08, turn: 0, colors: ['#ff4f7b'], seed,
    });
  },
  // Pops out wide-eyed, a ring of stars around it
  wow(t, f, seed) {
    const s = t < 0.18 ? 1.32 * outCubic(t / 0.18) : 1 + 0.32 * fall(t - 0.18, 0.12) * Math.cos((t - 0.18) * 22);
    f.sx = f.sy = s;
    f.r = t > 0.5 ? 4 * Math.sin((t - 0.5) * 5) : 0;
    ring(f.fx, t, 0.12, 0.5, 0.7, 2.0, '#36d6ff');
    burst(f.fx, t, 0.12, 0.7, 10, 'spark', 0.35, 1.1, 0.14, ['#7ff5ff', '#ffe45c'], seed, 0);
  },
  // Comes up from below with a twist, sparkles at the thumb, then a nod
  thumbs(t, f, seed) {
    f.y = 0.55 * (1 - outBack(t / 0.34, 2.2)) - 0.04 * bump(t - 0.95, 0.25);
    f.o = clamp(t / 0.08);
    f.r = lerp(-40, 0, outBack(t / 0.4, 2.6)) + 9 * bump(t - 0.95, 0.25);
    f.sx = f.sy = 0.7 + 0.3 * outCubic(t / 0.3);
    const p = (t - 0.36) / 0.5;
    if (p >= 0 && p < 1) {
      f.fx.push({ k: 'spark', x: 0.0, y: -0.44, s: 0.26 * outBack(p * 3, 2.5) * (1 - p), r: 90 * p, o: 1 - inQuad(p), c: '#ffe45c' });
      for (let i = 0; i < 3; ++i) {
        const a = (-90 + (i - 1) * 40) * Math.PI / 180;
        const d = 0.5 + 0.22 * outCubic(p);
        f.fx.push({ k: 'line', x: Math.cos(a) * d * 0.6, y: -0.3 + Math.sin(a) * d * 0.6, s: 0.11, r: (i - 1) * 40, o: 1 - inQuad(p), c: '#ffc43d' });
      }
    }
  },
  // Claps four times, lines flying off each clap
  clap(t, f, seed) {
    let squash = 0;
    let turn = 0;
    for (let k = 0; k < 4; ++k) {
      const c = 0.28 + k * 0.2;
      squash += bump(t - c + 0.06, 0.12);
      turn += (k % 2 === 0 ? 1 : -1) * bump(t - c + 0.06, 0.12);
      const p = (t - c) / 0.26;
      if (p >= 0 && p < 1) {
        for (let i = 0; i < 3; ++i) {
          const a = (-90 + (i - 1) * 42) * Math.PI / 180;
          const d = lerp(0.42, 0.66, outCubic(p));
          f.fx.push({ k: 'line', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.12, r: (i - 1) * 42, o: 1 - inQuad(p), c: '#ff8a1c' });
        }
      }
    }
    f.sx = outBack(t / 0.22, 1.8) * (1 - 0.16 * squash);
    f.sy = outBack(t / 0.22, 1.8) * (1 + 0.04 * squash);
    f.r = 4 * turn;
    burst(f.fx, t, 0.88, 0.5, 6, 'spark', 0.3, 0.8, 0.12, ['#ffe45c', '#ffffff'], seed, 0.5);
  },
  // A jolt, a hard shake, zigzags out of the head; and once more
  shock(t, f, seed) {
    f.sx = f.sy = t < 0.08 ? lerp(0.6, 1.18, t / 0.08) : 1 + 0.18 * fall(t - 0.08, 0.1) + 0.1 * bump(t - 0.85, 0.12);
    f.x = 0.05 * Math.sin(t * 75) * fall(t, 0.35) + (t > 0.85 ? 0.04 * Math.sin((t - 0.85) * 80) * fall(t - 0.85, 0.25) : 0);
    ring(f.fx, t, 0.04, 0.4, 0.8, 1.8, '#9fc0ff');
    for (const t0 of [0.05, 0.85]) {
      const p = (t - t0) / 0.42;
      if (p < 0 || p >= 1) continue;
      for (let i = 0; i < 4; ++i) {
        const a = (45 + i * 90) * Math.PI / 180;
        const d = lerp(0.5, 0.74, outCubic(p));
        f.fx.push({ k: 'zig', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.24, r: 45 + i * 90 + 90, o: 1 - inQuad(p), c: '#5b7cff' });
      }
    }
  },
};

// ------------------------------------------------------------------ for the looks' packs

/**
 * Motions made for the looks' own packs, to be named as "look.<name>" (a look's pack may name any motion of
 * this file). In plain colours the pack's file recolours.
 */
/** The bits pushed since `from` take their colour, hearts and tears too (a look's motion means it). */
function tinted(fx, from) {
  for (let i = from; i < fx.length; ++i) fx[i].tinted = true;
}

const LOOK = {
  // Pops in and settles with a little bob, a soft burst of sparks (and what a pack's motion falls back to
  // in an app that does not know it yet)
  pop(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.24, 2.2);
    f.y = -0.03 * Math.sin(Math.max(0, t - 0.4) * 4);
    burst(f.fx, t, 0.18, 0.6, 7, 'spark', 0.38, 0.95, 0.14, ['#ffd84d', '#ffffff'], seed, 0.2);
  },
  // Something hot and calm: settles with a slow sway while soft puffs of steam rise off its top
  steam(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.3, 1.7) * (1 + 0.03 * Math.sin(t * 3.2));
    f.r = 3.5 * Math.sin(t * 2.2);
    thrown(f.fx, t, {
      k: 'puff', n: 6, t0: 0.25, every: 0.24, life: 1.0, x0: 0, y0: -0.42, vx: 0, vy: -0.42, g: 0,
      spread: 0.3, size: 0.16, sway: 0.09, colors: ['#ffffff'], seed,
    });
  },
  // Wired: pops in fast and buzzes, zigzags of energy flying off twice
  jitter(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.16, 2.6) * (1 + 0.05 * bump(t - 0.2, 0.12) + 0.05 * bump(t - 0.62, 0.12));
    const buzz = t > 0.18 && t < 1.3 ? fall(t - 0.18, 0.7) : 0;
    f.x = 0.03 * Math.sin(t * 92) * buzz;
    f.r = 4 * Math.sin(t * 61) * buzz;
    burst(f.fx, t, 0.2, 0.5, 6, 'zig', 0.42, 0.95, 0.16, ['#ffd84d', '#ffffff'], seed, 0.3);
    burst(f.fx, t, 0.62, 0.5, 6, 'zig', 0.42, 0.95, 0.14, ['#ffd84d', '#ffffff'], seed + 1, 0.8);
  },
  // Knocked over: tips into its pose (drawn tipped to the right), lands with a jolt, and what was in it
  // splashes out to the right and down (drops and a few specks, in the drink's colour)
  spill(t, f, seed) {
    const land = 0.3;
    f.o = clamp(t / 0.06);
    f.r = t < land ? lerp(-32, 0, outCubic(t / land)) : 6 * fall(t - land, 0.12) * Math.cos((t - land) * 30);
    f.sx = t < land ? 1 : 1 + 0.1 * fall(t - land, 0.1);
    f.sy = t < land ? 1 : 1 - 0.1 * fall(t - land, 0.1);
    const from = f.fx.length;
    thrown(f.fx, t, {
      k: 'tear', n: 7, t0: land, every: 0.035, life: 0.75, x0: 0.25, y0: 0.15, vx: 0.85, vy: -0.6, g: 3.4,
      spread: 0.7, size: 0.15, colors: ['#8a5a3a', '#c98a5a'], seed,
    });
    thrown(f.fx, t, {
      k: 'dot', n: 5, t0: land + 0.02, every: 0.05, life: 0.6, x0: 0.3, y0: 0.3, vx: 0.6, vy: -0.3, g: 2.6,
      spread: 0.6, size: 0.06, colors: ['#c98a5a'], seed: seed + 1,
    });
    tinted(f.fx, from);
  },
  // On a rough sea: rocks to and fro on the swell, and spray flies up off the top twice
  wave(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.24, 1.8);
    const roll = t < 0.2 ? 0 : Math.sin((t - 0.2) * 5.5) * (0.5 + 0.5 * fall(t - 0.2, 1.2));
    f.r = 9 * roll;
    f.y = -0.04 * Math.abs(Math.sin((t - 0.2) * 5.5)) * (t > 0.2 ? 1 : 0);
    const from = f.fx.length;
    for (const [k, at] of [0.32, 0.9].entries()) {
      thrown(f.fx, t, {
        k: 'tear', n: 5, t0: at, every: 0.03, life: 0.7, x0: 0.2, y0: -0.4, vx: 0, vy: -0.9, g: 3.2,
        spread: 1.3, size: 0.13, colors: ['#6fc8d0', '#cfe8f0'], seed: seed + k,
      });
    }
    tinted(f.fx, from);
  },
  // Dropped in from above: falls, lands with a squash and a bounce, sparkles fly off at the landing
  drop(t, f, seed) {
    const land = 0.28;
    f.o = clamp(t / 0.05);
    f.y = t < land ? lerp(-0.7, 0, inQuad(t / land)) : -0.07 * bump(t - land - 0.06, 0.22);
    f.sx = t < land ? 0.94 : 1 + 0.16 * fall(t - land, 0.09) * Math.cos((t - land) * 26);
    f.sy = t < land ? 1.08 : 1 - 0.16 * fall(t - land, 0.09) * Math.cos((t - land) * 26);
    ring(f.fx, t, land, 0.4, 0.6, 1.5, '#ffd84d');
    burst(f.fx, t, land, 0.6, 8, 'spark', 0.38, 1.0, 0.15, ['#ffd84d', '#ffffff'], seed, 0.4);
  },
  // Something drops into it from above, twice (coins into a jar): it gives a little each time, and sparkles
  coin(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.24, 2.2) * (1 - 0.06 * bump(t - 0.55, 0.12) - 0.06 * bump(t - 0.95, 0.12));
    for (const [k, at] of [0.3, 0.7].entries()) {
      const p = (t - at) / 0.25;
      if (p >= 0 && p < 1) f.fx.push({ k: 'dot', x: 0.04 * (k ? -1 : 1), y: lerp(-0.95, -0.3, inQuad(p)), s: 0.11, r: 0, o: 1, c: '#ffd84d' });
      burst(f.fx, t, at + 0.25, 0.45, 5, 'spark', 0.32, 0.75, 0.12, ['#ffd84d', '#ffffff'], seed + k, 0.5 * k);
    }
  },
  // Hung from its top and rung: swings to and fro, a ring going out at each end of the swing
  swing(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2);
    const a = t < 0.2 ? 0 : 22 * Math.sin((t - 0.2) * 9) * Math.exp(-(t - 0.2) / 0.9);
    f.r = a;
    const rad = (a * Math.PI) / 180;
    f.x = 0.5 * Math.sin(rad);
    f.y = 0.5 * (1 - Math.cos(rad));
    for (const at of [0.37, 0.72, 1.07]) ring(f.fx, t, at, 0.5, 0.7, 1.6, '#ffd84d');
    burst(f.fx, t, 0.37, 0.5, 6, 'spark', 0.4, 0.95, 0.13, ['#ffd84d', '#ffffff'], seed, 0);
  },
  // Rung: tilts quickly to and fro about its middle, a ring going out with each of two strokes, sparks at the first
  ring(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2);
    f.r = t < 0.25 ? 0 : 11 * Math.sin((t - 0.25) * 15) * Math.exp(-(t - 0.25) / 0.7);
    // a ship's bell's two strokes, as a real one is rung
    for (const at of [0.3, 0.61]) ring(f.fx, t, at, 0.5, 0.65, 1.6, '#ffd84d');
    burst(f.fx, t, 0.3, 0.5, 6, 'spark', 0.4, 0.95, 0.13, ['#ffd84d', '#ffffff'], seed, 0);
  },
  // A light that keeps burning: rises in softly, a warm glow breathing behind it, a few motes drifting up
  glow(t, f, seed) {
    f.o = clamp(t / 0.25);
    f.sx = f.sy = 0.9 + 0.1 * outCubic(t / 0.4);
    f.y = 0.04 * Math.sin(t * 2.4);
    f.fx.push({ k: 'glow', x: 0, y: 0.02, s: 1.4, r: 0, o: clamp((t - 0.1) / 0.4) * (0.45 + 0.15 * Math.sin(t * 3.4)), c: '#ffd84d' });
    thrown(f.fx, t, {
      k: 'dot', n: 5, t0: 0.4, every: 0.3, life: 1.0, x0: 0, y0: -0.2, vx: 0, vy: -0.35, g: 0,
      spread: 0.5, size: 0.05, sway: 0.06, colors: ['#ffd84d'], seed,
    });
  },
  // A beacon: pops up, its light flashes twice, rays of sparks going out from the top each time
  beacon(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.24, 2);
    for (const at of [0.3, 0.85]) {
      const p = (t - at) / 0.5;
      if (p >= 0 && p < 1) f.fx.push({ k: 'glow', x: 0, y: -0.25, s: lerp(0.6, 1.7, outCubic(p)), r: 0, o: 0.8 * (1 - p), c: '#ffd84d' });
      burst(f.fx, t, at, 0.55, 8, 'spark', 0.35, 1.05, 0.14, ['#ffd84d', '#ffffff'], seed + (at > 0.5 ? 1 : 0), 0.2);
    }
  },
};

const MOTIONS = { free: FREE, look: LOOK };

/** A motion by its name ("<pack>.<emote>"), or null. */
function motionNamed(name) {
  const dot = name.indexOf('.');
  const group = MOTIONS[name.slice(0, dot)];
  return (group && Object.prototype.hasOwnProperty.call(group, name.slice(dot + 1)) && group[name.slice(dot + 1)]) || null;
}

/**
 * The emote at `t` seconds after it was sent, before anything that moves it over the picture.
 * @param {string} packId
 * @param {string} emoteId
 * @param {number} t seconds
 * @param {number} seed any number; the same seed throws the bits the same way
 */
function emoteFrame(packId, emoteId, t, seed) {
  const f = { x: 0, y: 0, sx: 1, sy: 1, r: 0, o: 1, fx: [] };
  const own = MOTIONS[packId];
  let move = own && packId !== 'look' && Object.prototype.hasOwnProperty.call(own, emoteId) ? own[emoteId] : null;
  let recolor = null;
  if (!move) {
    const pack = DATA_PACKS.get(packId);
    const emote = pack && pack.emotes.find((e) => e.id === emoteId);
    if (emote && emote.track) {
      if (t >= 0) replay(emote.track, t, seed | 0, f);
      return f;
    }
    if (emote) {
      move = motionNamed(emote.motion) || LOOK.pop;
      recolor = emote.recolor;
    }
  }
  if (move && t >= 0) move(t, f, seed | 0);
  if (recolor) {
    for (const b of f.fx) {
      const to = b.c && recolor[b.c.toLowerCase()];
      if (to) {
        b.c = to;
        b.tinted = true;
      }
    }
  }
  return f;
}

/**
 * Over the picture: the emote rises a little while it plays and fades at the end; the name
 * under it comes and goes with it.
 * @returns {{x: number, y: number, s: number, o: number, label: number}}
 */
function floatFrame(t) {
  const end = EMOTE_SECONDS;
  const out = clamp((t - (end - 0.45)) / 0.45);
  return { x: 0, y: -0.55 * outCubic(t / end), s: 1 - 0.12 * out, o: 1 - out, label: clamp((t - 0.15) / 0.25) * (1 - out) };
}

/** At the player's name: comes out of the picture, plays, goes. The ring lights in the emote's colour. */
function chipFrame(t) {
  const end = CHIP_SECONDS;
  const out = clamp((t - (end - 0.35)) / 0.35);
  return { x: 0, y: -0.12 * outCubic(t / end), s: 1 - 0.2 * out, o: 1 - out, ring: bump(t, 0.9) };
}
