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
 * The packs: "free" for everybody, the others for whoever owns them (or supports the project).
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
  {
    id: 'neon', name: 'Neon Nights', premium: true, emotes: [
      { id: 'crown', name: 'Champion', color: '#ffd84d' },
      { id: 'skull', name: 'Wrecked', color: '#ff4fa0' },
      { id: 'popcorn', name: 'Popcorn', color: '#ff4f7b' },
      { id: 'salt', name: 'Salty', color: '#5ff0ff' },
      { id: 'bolt', name: 'Clutch', color: '#ffe14d' },
      { id: 'snail', name: 'Lag', color: '#6bff8f' },
      { id: 'rage', name: 'Rage', color: '#ff4b5c' },
      { id: 'party', name: 'Party', color: '#c77dff' },
    ],
  },
  {
    id: 'pixel', name: 'Pixel Party', premium: true, emotes: [
      { id: 'heart', name: 'Extra life', color: '#ff3b5c' },
      { id: 'coin', name: 'Coin', color: '#ffd23f' },
      { id: 'trophy', name: 'Winner', color: '#ffd23f' },
      { id: 'skull', name: 'Game over', color: '#c9c3e6' },
      { id: 'star', name: 'Power up', color: '#ffd23f' },
      { id: 'potion', name: 'Potion', color: '#b84dff' },
      { id: 'sword', name: 'Attack', color: '#d9e2f2' },
      { id: 'ghost', name: 'Spooked', color: '#7ff5ff' },
    ],
  },
  {
    id: 'comic', name: 'Comic Pop', premium: true, emotes: [
      { id: 'pow', name: 'POW!', color: '#ff3b5c' },
      { id: 'boom', name: 'BOOM!', color: '#ff6a1f' },
      { id: 'yes', name: 'YES!', color: '#16b86a' },
      { id: 'nooo', name: 'NOOO!', color: '#2a5bff' },
      { id: 'oof', name: 'OOF', color: '#8c52ff' },
      { id: 'lol', name: 'LOL', color: '#f0469b' },
      { id: 'omg', name: 'OMG', color: '#00b8d4' },
      { id: 'nice', name: 'NICE!', color: '#3ccf6e' },
    ],
  },
  {
    id: 'critters', name: 'Critters', premium: true, emotes: [
      { id: 'cat', name: 'Cat laugh', color: '#ffa53c' },
      { id: 'dog', name: 'Good boy', color: '#f2c27a' },
      { id: 'frog', name: 'Frog shock', color: '#5fd66e' },
      { id: 'panda', name: 'Sleepy panda', color: '#7c86ff' },
      { id: 'bunny', name: 'Bunny love', color: '#ff4f7b' },
      { id: 'fox', name: 'Smug fox', color: '#ff8a2c' },
      { id: 'penguin', name: 'Penguin cheer', color: '#ffa62b' },
      { id: 'hamster', name: 'Angry hamster', color: '#ff3b5c' },
    ],
  },
  {
    id: 'space', name: 'Space Out', premium: true, emotes: [
      { id: 'rocket', name: 'Launch', color: '#ff5fa2' },
      { id: 'ufo', name: 'Abducted', color: '#7ff5ff' },
      { id: 'alien', name: 'Hello', color: '#7ee06a' },
      { id: 'planet', name: 'Out of this world', color: '#ff7ac8' },
      { id: 'blackhole', name: 'Rage quit', color: '#c77dff' },
      { id: 'astronaut', name: 'AFK', color: '#8c52ff' },
      { id: 'meteor', name: 'Incoming', color: '#ff8a2c' },
      { id: 'shooting', name: 'Lucky star', color: '#ffd23f' },
    ],
  },
  {
    id: 'snacks', name: 'Snack Attack', premium: true, emotes: [
      { id: 'pizza', name: 'Pizza party', color: '#ffb72e' },
      { id: 'donut', name: 'Sweet', color: '#ff6fb5' },
      { id: 'coffee', name: 'Coffee break', color: '#ff8a5b' },
      { id: 'taco', name: 'Tasty', color: '#5fd66e' },
      { id: 'chili', name: 'Spicy', color: '#ff2d3f' },
      { id: 'icecream', name: 'Chill', color: '#4cc9a0' },
      { id: 'cookie', name: 'Cookie', color: '#e0a456' },
      { id: 'cake', name: 'Celebrate', color: '#ff6fb5' },
    ],
  },
  {
    id: 'quest', name: 'Quest', premium: true, emotes: [
      { id: 'nat20', name: 'Nat 20', color: '#ffc22e' },
      { id: 'nat1', name: 'Nat 1', color: '#c81e3a' },
      { id: 'chest', name: 'Loot', color: '#ffd84d' },
      { id: 'dragon', name: 'Boss fight', color: '#3cbf5a' },
      { id: 'shield', name: 'Block', color: '#7c86ff' },
      { id: 'wand', name: 'Magic', color: '#c77dff' },
      { id: 'scroll', name: 'New quest', color: '#e8394f' },
      { id: 'levelup', name: 'Level up', color: '#16b86a' },
    ],
  },
  {
    // Kindred: earned, never sold (Bring your friends: three friends who came and played); a supporter
    // has it only by earning it too
    id: 'kindred', name: 'Kindred', premium: true, earned: true, emotes: [
      { id: 'highfive', name: 'High five', color: '#ffb84d' },
      { id: 'squad', name: 'Squad up', color: '#4dd0e1' },
      { id: 'backup', name: 'Got your back', color: '#8c52ff' },
      { id: 'match', name: 'Perfect match', color: '#ffd59a' },
      { id: 'hug', name: 'Big hug', color: '#f0469b' },
      { id: 'playertwo', name: 'Player two', color: '#4dd0e1' },
      { id: 'bff', name: 'Best friends', color: '#f0469b' },
      { id: 'cheers', name: 'Cheers', color: '#ffb84d' },
    ],
  },
];

/** A pack that is earned and never sold (Kindred): no Ko-fi item, and a supporter needs its proof too. */
function packEarned(packId) {
  const pack = packOf(packId);
  return !!(pack && pack.earned);
}

/** Whether a pack's bits have the stickers' white edge (not the neon signs' nor the pixels'). */
function bitsEdged(packId) {
  const pack = packOf(packId);
  if (pack && pack.data) return pack.bits === 'edged';
  return packId !== 'neon' && packId !== 'pixel';
}

/** {pack, emote, index} of a pack's id and an emote's number, or null for one this version does not know. */
function emoteOf(packId, index) {
  const pack = packOf(packId);
  if (!pack || !(index >= 0 && index < pack.emotes.length)) return null;
  return { pack, emote: pack.emotes[index], index };
}

// ------------------------------------------------------------------ packs that come as data

/**
 * The packs after the ones above (every look's own pack) come as data: the pack's signed file (docs/emotes.md)
 * names the pack and, for each emote, its name, its colour, its motion (one of this file's, as
 * "<pack>.<emote>", e.g. "kindred.hug" or "look.steam"), the colours its bits take instead of the motion's own
 * ("recolor", up to eight "#rrggbb": "#rrggbb"), and its feeling for the game night ("gg", "laugh", "cheer",
 * "surprise" or none). So a new pack needs no new app: the apps hand each file's JSON to setPackData().
 */
const DATA_PACKS = new Map();
let dataSource = null;
let allCache = null;
const HEX = /^#[0-9a-f]{6}$/i;
const PART = /^[a-z0-9-]{1,32}$/;
const FEELING_WORDS = ['gg', 'laugh', 'cheer', 'surprise'];

/** A pack file's JSON as a pack of this list ({id, name, premium, data, look, bits, emotes}), or null. */
function packData(json) {
  if (!json || typeof json !== 'object' || !PART.test(json.id) || json.id === 'free') return null;
  if (typeof json.name !== 'string' || !json.name.trim() || json.name.length > 40) return null;
  if (!Array.isArray(json.emotes) || json.emotes.length !== 8) return null;
  const emotes = [];
  for (const e of json.emotes) {
    if (!e || !PART.test(e.id) || typeof e.name !== 'string' || !e.name.trim() || e.name.length > 32) return null;
    if (!HEX.test(e.color) || typeof e.motion !== 'string' || !/^[a-z0-9]{1,16}\.[a-z0-9]{1,24}$/.test(e.motion)) return null;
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
    emotes.push({ id: e.id, name: e.name.trim(), color: e.color, motion: e.motion, recolor, feeling });
  }
  if (new Set(emotes.map((e) => e.id)).size !== 8) return null;
  const bits = json.bits === undefined ? 'edged' : json.bits;
  if (!['edged', 'neon', 'pixel'].includes(bits)) return null;
  const look = json.look === undefined ? '' : json.look;
  if (look !== '' && !PART.test(look)) return null;
  return { id: json.id, name: json.name.trim(), premium: true, data: true, earned: false, look, bits, emotes };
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
  for (const json of Array.isArray(list) ? list : []) addPackData(json);
  return allPacks();
}

/** One pack's data, from its file's JSON (the page's packs come one by one). Whether it was taken. */
function addPackData(json) {
  const pack = packData(json);
  if (!pack || EMOTE_PACKS.some((p) => p.id === pack.id)) return false;
  DATA_PACKS.set(pack.id, pack);
  allCache = null;
  return true;
}

/** Every pack this app knows: its own, then those that came as data (by name). */
function allPacks() {
  if (!allCache) allCache = EMOTE_PACKS.concat([...DATA_PACKS.values()].sort((a, b) => a.name.localeCompare(b.name)));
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
function outBounce(t) {
  let c = clamp(t);
  if (c < 1 / 2.75) return 7.5625 * c * c;
  if (c < 2 / 2.75) { c -= 1.5 / 2.75; return 7.5625 * c * c + 0.75; }
  if (c < 2.5 / 2.75) { c -= 2.25 / 2.75; return 7.5625 * c * c + 0.9375; }
  c -= 2.625 / 2.75;
  return 7.5625 * c * c + 0.984375;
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

// ------------------------------------------------------------------ Neon Nights

/** A neon sign switching on: flickers, catches, glows. */
function neonOn(t, f, color) {
  const o = t < 0.06 ? t / 0.06 : t < 0.1 ? 0.15 : t < 0.16 ? 1 : t < 0.2 ? 0.4 : 1;
  f.o = o;
  f.sx = f.sy = 0.92 + 0.08 * outCubic(t / 0.3);
  if (t >= 0.16)
    f.fx.push({ k: 'glow', x: 0, y: 0, s: 1.5, r: 0, o: clamp((t - 0.16) / 0.2) * (0.55 + 0.2 * Math.sin(t * 9)), c: color });
}

const NEON = {
  crown(t, f, seed) {
    neonOn(t, f, '#ffd84d');
    f.y = -0.35 * (1 - outBounce(t / 0.55));
    burst(f.fx, t, 0.5, 0.6, 5, 'spark', 0.3, 0.75, 0.13, ['#ffd84d', '#ff5fa2'], seed, -1.6);
  },
  skull(t, f, seed) {
    neonOn(t, f, '#ff4fa0');
    f.r = 10 * Math.sin(t * 15) * fall(t - 0.2, 0.5) * (t > 0.2 ? 1 : 0);
    f.y = -0.03 * Math.abs(Math.sin(t * 15)) * fall(t - 0.2, 0.5) * (t > 0.2 ? 1 : 0);
  },
  popcorn(t, f, seed) {
    neonOn(t, f, '#ff4f7b');
    f.sy *= 1 + 0.05 * bump((t - 0.3) % 0.18, 0.09) * (t > 0.3 && t < 1.3 ? 1 : 0);
    thrown(f.fx, t, {
      k: 'dot', n: 9, t0: 0.3, every: 0.1, life: 0.7, x0: 0, y0: -0.2, vx: 0, vy: -1.35, g: 3.6,
      spread: 1.1, size: 0.075, colors: ['#ffe36b', '#fff6c4'], seed,
    });
  },
  salt(t, f, seed) {
    neonOn(t, f, '#5ff0ff');
    f.r = t > 0.3 && t < 1.3 ? 13 * Math.sin((t - 0.3) * 19) * bump(t - 0.3, 1.0) : 0;
    thrown(f.fx, t, {
      k: 'dot', n: 14, t0: 0.35, every: 0.06, life: 0.55, x0: -0.28, y0: -0.3, vx: -0.15, vy: 0.1, g: 3.2,
      spread: 0.4, size: 0.04, colors: ['#ffffff', '#bdfaff'], seed,
    });
  },
  bolt(t, f, seed) {
    neonOn(t, f, '#ffe14d');
    if (t < 0.14) {
      f.sy = 0.2 + 1.1 * outCubic(t / 0.14);
      f.y = -0.5 + 0.5 * f.sy;
    } else {
      f.sy = 1 + 0.12 * fall(t - 0.14, 0.08);
      f.x = 0.012 * Math.sin(t * 120) * (t < 1.2 ? 1 : 0);
    }
    ring(f.fx, t, 0.14, 0.4, 0.6, 1.7, '#ffe14d');
    burst(f.fx, t, 0.14, 0.45, 6, 'line', 0.4, 0.85, 0.12, ['#ff8a1c', '#ffe14d'], seed, 0.2);
  },
  snail(t, f, seed) {
    neonOn(t, f, '#6bff8f');
    f.x = 0.08 - 0.16 * clamp(t / 2.0);
    f.sy *= 1 + 0.03 * Math.sin(t * 5);
    for (let i = 0; i < 3; ++i) {
      const on = Math.floor(t / 0.3) % 4 > i;
      f.fx.push({ k: 'dot', x: 0.13 + i * 0.094, y: -0.27, s: 0.06, r: 0, o: on && t > 0.2 ? 1 : 0.15, c: '#ff5fa2' });
    }
  },
  rage(t, f, seed) {
    neonOn(t, f, '#ff4b5c');
    f.x = 0.028 * Math.sin(t * 62) * (t > 0.2 && t < 1.5 ? 1 : 0);
    f.sx = f.sy = f.sx * (1 + 0.05 * bump((t - 0.2) % 0.5, 0.2) * (t > 0.2 ? 1 : 0));
    thrown(f.fx, t, {
      k: 'puff', n: 6, t0: 0.25, every: 0.18, life: 0.7, x0: 0.3, y0: -0.3, vx: 0.15, vy: -0.6, g: 0,
      spread: 0.2, size: 0.2, sides: true, colors: ['#ffd0d6'], seed,
    });
  },
  party(t, f, seed) {
    neonOn(t, f, '#c77dff');
    f.r = lerp(-14, 0, outBack(t / 0.35, 3));
    f.sx = f.sy = f.sx * (1 + 0.1 * bump(t - 0.2, 0.15));
    thrown(f.fx, t, {
      k: 'line', n: 14, t0: 0.2, every: 0.02, life: 0.9, x0: 0.05, y0: 0.0, vx: 0.9, vy: -1.3, g: 2.6,
      spread: 1.4, size: 0.08, spin: 540, colors: ['#5ff0ff', '#ff5fa2', '#ffe36b', '#c77dff'], seed,
    });
  },
};


// ------------------------------------------------------------------ Pixel Party

/** Time in the steps of an old game (12 a second), and a place on its pixels (18 to the picture). */
function stepped(t) {
  return Math.floor(t * 12) / 12;
}
function onPixel(v) {
  return Math.round(v * 18) / 18;
}
/** Square bits flying off, on the pixel grid. */
function pixels(fx, t, opt) {
  const before = fx.length;
  thrown(fx, stepped(t), opt);
  for (let i = before; i < fx.length; ++i) {
    fx[i].k = 'pixel';
    fx[i].x = onPixel(fx[i].x);
    fx[i].y = onPixel(fx[i].y);
    fx[i].r = 0;
    fx[i].o = fx[i].o > 0.5 ? 1 : fx[i].o > 0.15 ? 0.5 : 0;
  }
}
/** Pops in, in three steps. */
function popSteps(t, f) {
  const q = stepped(t);
  f.sx = f.sy = q < 1 / 12 ? 0.5 : q < 2 / 12 ? 1.2 : 1;
}

const PIXEL = {
  heart(t, f, seed) {
    popSteps(t, f);
    const q = stepped(t);
    for (const at of [0.42, 0.75, 1.08])
      if (q >= at && q < at + 1 / 12) f.sx = f.sy = 1.2;
    pixels(f.fx, t, {
      k: 'pixel', n: 7, t0: 0.3, every: 0.12, life: 0.8, x0: 0, y0: -0.4, vx: 0, vy: -0.8, g: 0,
      spread: 1.1, size: 0.07, colors: ['#ff3b5c', '#ffb3c6', '#ffffff'], seed,
    });
  },
  coin(t, f, seed) {
    const q = stepped(t);
    f.o = q < 1 / 12 ? 0 : 1;
    const up = clamp(q / 0.6);
    f.y = onPixel(-0.38 * Math.sin(Math.PI * up));
    f.sx = q < 0.6 ? Math.max(0.15, Math.abs(Math.cos(q * 12))) : 1;
    if (q >= 0.6 && q < 1.1) {
      const p = (q - 0.6) / 0.5;
      f.fx.push({ k: 'spark', x: 0.3, y: -0.32, s: 0.2 * (1 - p), r: 0, o: 1, c: '#ffffff' });
      f.fx.push({ k: 'pixel', x: onPixel(0.42), y: onPixel(-0.2), s: 0.06, r: 0, o: p < 0.5 ? 1 : 0, c: '#ffd23f' });
    }
  },
  trophy(t, f, seed) {
    const q = stepped(t);
    f.y = q < 0.25 ? onPixel(-0.6 + q * 2.4) : q < 0.33 ? -0.06 : 0;
    f.sy = q >= 0.25 && q < 0.33 ? 0.85 : 1;
    f.sx = q >= 0.25 && q < 0.33 ? 1.12 : 1;
    pixels(f.fx, t, {
      k: 'pixel', n: 12, t0: 0.25, every: 0.015, life: 0.9, x0: 0, y0: -0.3, vx: 0, vy: -1.3, g: 2.8,
      spread: 2.2, size: 0.06, colors: ['#ff3b5c', '#ffd23f', '#7ff5ff', '#34d399', '#b84dff'], seed,
    });
  },
  skull(t, f, seed) {
    const q = stepped(t);
    f.o = q < 1 / 12 ? 1 : q < 2 / 12 ? 0.2 : q < 3 / 12 ? 1 : q < 4 / 12 ? 0.4 : 1;
    f.x = q > 0.3 && q < 0.8 ? (Math.floor(q * 12) % 2 ? 1 : -1) / 18 : 0;
    f.y = q > 0.9 ? onPixel(Math.min(0.12, (q - 0.9) * 0.2)) : 0;
    pixels(f.fx, t, {
      k: 'pixel', n: 5, t0: 0.35, every: 0.1, life: 0.6, x0: 0, y0: 0.35, vx: 0, vy: 0.2, g: 1.5,
      spread: 0.8, size: 0.05, colors: ['#c9c3e6', '#8f99b8'], seed,
    });
  },
  star(t, f, seed) {
    popSteps(t, f);
    const q = stepped(t);
    f.o = q > 0.3 && q < 1.2 && Math.floor(q * 12) % 3 === 0 ? 0.55 : 1;
    for (const at of [0.2, 0.7]) {
      const before = f.fx.length;
      burst(f.fx, q, at, 0.5, 8, 'pixel', 0.4, 0.95, 0.07, ['#ffd23f', '#ffffff', '#ff8a1c'], seed + Math.round(at * 10), 0.4);
      for (let i = before; i < f.fx.length; ++i) {
        f.fx[i].x = onPixel(f.fx[i].x);
        f.fx[i].y = onPixel(f.fx[i].y);
        f.fx[i].r = 0;
      }
    }
  },
  potion(t, f, seed) {
    popSteps(t, f);
    const q = stepped(t);
    f.r = q > 0.2 && q < 1.4 ? (Math.floor(q * 6) % 2 ? 8 : -8) : 0;
    pixels(f.fx, t, {
      k: 'pixel', n: 8, t0: 0.25, every: 0.13, life: 0.8, x0: 0, y0: -0.45, vx: 0, vy: -0.7, g: 0,
      spread: 0.6, size: 0.06, sway: 0.05, colors: ['#ffb3c6', '#b84dff', '#7ff5ff'], seed,
    });
  },
  sword(t, f, seed) {
    const q = stepped(t);
    f.o = q < 1 / 12 ? 0 : 1;
    f.r = q < 0.15 ? -50 : q < 0.25 ? -10 : q < 0.35 ? 25 : q < 0.5 ? 10 : 0;
    const p = (q - 0.2) / 0.35;
    if (p >= 0 && p < 1) {
      for (let i = 0; i < 5; ++i) {
        const a = (-150 + i * 30) * Math.PI / 180;
        f.fx.push({ k: 'line', x: Math.cos(a) * 0.55, y: Math.sin(a) * 0.55 + 0.05, s: 0.14, r: -60 + i * 30, o: 1 - p, c: '#ffffff' });
      }
    }
  },
  ghost(t, f, seed) {
    const q = stepped(t);
    f.o = q < 1 / 12 ? 0.3 : q < 0.5 ? 1 : (Math.floor(q * 4) % 2 ? 0.65 : 1);
    f.y = onPixel(-0.06 * Math.sin(q * 6));
    f.x = onPixel(0.04 * Math.sin(q * 3.1));
    pixels(f.fx, t, {
      k: 'pixel', n: 6, t0: 0.2, every: 0.18, life: 0.6, x0: 0, y0: 0.42, vx: 0, vy: 0.25, g: 0,
      spread: 0.7, size: 0.05, colors: ['#ffffff', '#c9c3e6'], seed,
    });
  },
};

// ------------------------------------------------------------------ Comic Pop

/** Speed lines around a comic word: short white strokes flying out. */
function speedLines(fx, t, t0, n, seed) {
  const p = (t - t0) / 0.4;
  if (p < 0 || p >= 1) return;
  for (let i = 0; i < n; ++i) {
    const a = (i / n) * Math.PI * 2 + 0.3 + (noise(seed, i) - 0.5) * 0.4;
    const d = lerp(0.5, 0.95, outCubic(p));
    fx.push({ k: 'line', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.16 * (1 - 0.4 * p), r: a * 180 / Math.PI + 90, o: 1 - inQuad(p), c: '#ffffff' });
  }
}

const COMIC = {
  pow(t, f, seed) {
    f.x = -0.6 * (1 - outBack(t / 0.18, 2));
    f.r = lerp(-24, 0, outBack(t / 0.25, 3));
    f.o = clamp(t / 0.06);
    f.sx = f.sy = 1 + 0.18 * fall(t - 0.18, 0.08) * (t > 0.18 ? 1 : 0);
    f.x += t > 0.18 ? 0.03 * Math.sin((t - 0.18) * 90) * fall(t - 0.18, 0.1) : 0;
    ring(f.fx, t, 0.18, 0.35, 0.6, 1.7, '#ffffff');
    burst(f.fx, t, 0.18, 0.5, 7, 'spark', 0.4, 0.95, 0.14, ['#ffe14d', '#ffffff'], seed, 0);
  },
  boom(t, f, seed) {
    f.sx = f.sy = t < 0.15 ? lerp(0.3, 1.35, outCubic(t / 0.15)) : 1 + 0.35 * fall(t - 0.15, 0.1) * Math.cos((t - 0.15) * 30);
    f.x = 0.05 * Math.sin(t * 80) * fall(t, 0.3);
    f.y = 0.04 * Math.sin(t * 67) * fall(t, 0.3);
    ring(f.fx, t, 0.05, 0.5, 0.7, 2.1, '#ffb347');
    burst(f.fx, t, 0.08, 0.6, 9, 'spark', 0.4, 1.1, 0.15, ['#ffe14d', '#ff6a1f', '#ffffff'], seed, 0.2);
    thrown(f.fx, t, {
      k: 'puff', n: 6, t0: 0.1, every: 0.03, life: 0.8, x0: 0.35, y0: 0.1, vx: 0.35, vy: -0.4, g: 0,
      spread: 0.5, size: 0.24, sides: true, colors: ['#9aa0b5'], seed,
    });
  },
  yes(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2.2);
    f.y = -0.2 * (bump(t - 0.2, 0.25) + 0.7 * bump(t - 0.5, 0.22));
    f.r = -4 * bump(t - 0.2, 0.25) + 4 * bump(t - 0.5, 0.22);
    burst(f.fx, t, 0.3, 0.55, 8, 'spark', 0.4, 1.0, 0.13, ['#ffe14d', '#a8ffcb'], seed, 0);
    speedLines(f.fx, t, 0.22, 5, seed + 1);
  },
  nooo(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.22, 1.8);
    const sink = clamp((t - 0.3) / 1.0);
    f.sy *= 1 - 0.18 * outCubic(sink);
    f.sx *= 1 + 0.06 * outCubic(sink);
    f.y = 0.12 * outCubic(sink);
    f.r = 6 * Math.sin(t * 9) * fall(t - 0.3, 0.6) * (t > 0.3 ? 1 : 0);
    thrown(f.fx, t, {
      k: 'tear', n: 6, t0: 0.35, every: 0.15, life: 0.6, x0: 0.3, y0: 0.0, vx: 0.4, vy: -0.4, g: 3.2,
      spread: 0.3, size: 0.15, spin: 120, turn: 30, sides: true, colors: ['#4fb8ff'], seed,
    });
  },
  oof(t, f, seed) {
    const hit = 0.12;
    f.sx = f.sy = t < hit ? lerp(1.5, 1, t / hit) : 1;
    const q = t >= hit ? 0.26 * fall(t - hit, 0.12) * Math.cos((t - hit) * 28) : 0;
    f.sx *= 1 + q;
    f.sy *= 1 - q;
    f.o = clamp(t / 0.05);
    // Dizzy: three stars going round above it
    if (t > 0.3 && t < 1.9) {
      for (let i = 0; i < 3; ++i) {
        const a = (t - 0.3) * 6 + i * Math.PI * 2 / 3;
        f.fx.push({ k: 'spark', x: Math.cos(a) * 0.32, y: -0.5 + Math.sin(a) * 0.09, s: 0.12, r: a * 60,
          o: clamp((t - 0.3) / 0.2) * (1 - clamp((t - 1.5) / 0.4)), c: '#ffe14d' });
      }
    }
  },
  lol(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2.4);
    const ph = Math.max(0, t - 0.15) * Math.PI * 2 * 3.2;
    const env = t < 0.15 ? 0 : fall(t - 0.15, 0.8);
    f.y = -0.07 * Math.abs(Math.sin(ph)) * env;
    f.r = 9 * Math.sin(ph) * env;
    thrown(f.fx, t, {
      k: 'tear', n: 6, t0: 0.2, every: 0.12, life: 0.55, x0: 0.42, y0: 0, vx: 0.9, vy: -0.9, g: 3.6,
      spread: 0.4, size: 0.15, spin: 150, turn: 30, sides: true, colors: ['#4fb8ff'], seed,
    });
  },
  omg(t, f, seed) {
    const s = 1 + 0.15 * (bump(t - 0.15, 0.18) + bump(t - 0.45, 0.18) + bump(t - 0.75, 0.18));
    f.sx = f.sy = outBack(t / 0.15, 2.5) * s;
    for (const at of [0.15, 0.45, 0.75]) ring(f.fx, t, at, 0.35, 0.7, 1.6, '#7ff5ff');
    burst(f.fx, t, 0.15, 0.6, 8, 'spark', 0.4, 1.05, 0.13, ['#ff4fa0', '#ffffff'], seed, 0.3);
  },
  nice(t, f, seed) {
    f.x = 0.5 * (1 - outBack(t / 0.25, 1.8));
    f.r = lerp(20, 0, outBack(t / 0.3, 2.4));
    f.o = clamp(t / 0.08);
    f.sx = f.sy = 1 + 0.08 * bump(t - 0.35, 0.2);
    speedLines(f.fx, t, 0.3, 6, seed);
    burst(f.fx, t, 0.35, 0.6, 6, 'spark', 0.35, 0.9, 0.14, ['#ffe14d', '#e2ffb0'], seed + 3, 0.5);
  },
};

// ------------------------------------------------------------------ Critters

const CRITTERS = {
  cat(t, f, seed) {
    FREE.laugh(t, f, seed);
  },
  dog(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 2.2);
    const wag = t > 0.2 ? fall(t - 0.2, 0.9) : 0;
    f.r = 9 * Math.sin(t * 26) * wag;
    f.y = -0.12 * (bump(t - 0.25, 0.22) + bump(t - 0.6, 0.22));
    thrown(f.fx, t, {
      k: 'heart', n: 4, t0: 0.4, every: 0.18, life: 0.8, x0: 0.25, y0: -0.4, vx: 0.15, vy: -0.6, g: 0,
      spread: 0.3, size: 0.14, sway: 0.05, sides: true, colors: ['#ff4f7b'], seed,
    });
  },
  frog(t, f, seed) {
    const crouch = bump(t - 0.05, 0.2);
    const air = clamp((t - 0.2) / 0.45);
    const land = bump(t - 0.65, 0.16);
    f.o = clamp(t / 0.06);
    f.sy = 1 - 0.18 * crouch + 0.12 * bump(t - 0.2, 0.2) - 0.16 * land;
    f.sx = 1 + 0.12 * crouch - 0.06 * bump(t - 0.2, 0.2) + 0.14 * land;
    f.y = -0.42 * Math.sin(Math.PI * air) * (t > 0.2 && t < 0.65 ? 1 : 0);
    // Shocked: zigzags flashing out above its head as it lands
    for (let i = 0; i < 4; ++i) {
      const p = (t - 0.65) / 0.4;
      if (p < 0 || p >= 1) continue;
      const deg = 215 + i * 37;
      const a = deg * Math.PI / 180;
      const d = lerp(0.58, 0.72, outCubic(p));
      f.fx.push({ k: 'zig', x: Math.cos(a) * d, y: -0.05 + Math.sin(a) * d, s: 0.18, r: deg + 90, o: 1 - inQuad(p), c: '#5b7cff' });
    }
  },
  panda(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.3, 1.6) * (1 + 0.03 * Math.sin(t * 3));
    f.r = 4 * Math.sin(t * 2.6);
    for (let i = 0; i < 3; ++i) {
      const dt = t - (0.3 + i * 0.4);
      if (dt < 0 || dt > 1.1) continue;
      const p = dt / 1.1;
      f.fx.push({ k: 'zee', x: 0.44 + p * 0.2, y: -0.62 - p * 0.3, s: 0.12 + 0.1 * p, r: -10, o: Math.min(1, dt / 0.15) * (1 - inQuad(p)), c: '#7c86ff' });
    }
  },
  bunny(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.24, 2);
    f.y = -0.14 * (bump(t - 0.25, 0.25) + bump(t - 0.6, 0.25) + bump(t - 0.95, 0.25));
    f.sy *= 1 - 0.08 * (bump(t - 0.5, 0.1) + bump(t - 0.85, 0.1));
    thrown(f.fx, t, {
      k: 'heart', n: 7, t0: 0.3, every: 0.12, life: 0.95, x0: 0, y0: -0.45, vx: 0, vy: -0.7, g: 0,
      spread: 1.2, size: 0.17, sway: 0.08, colors: ['#ff4f7b'], seed,
    });
  },
  fox(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.3, 1.5) * (1 + 0.05 * clamp((t - 0.3) / 0.6));
    f.r = lerp(0, 8, outCubic((t - 0.3) / 0.6)) * (t > 0.3 ? 1 : 0);
    const p = (t - 0.55) / 0.5;
    if (p >= 0 && p < 1)
      f.fx.push({ k: 'spark', x: 0.3, y: -0.08, s: 0.22 * Math.sin(Math.PI * p), r: 90 * p, o: 1, c: '#ffffff' });
  },
  penguin(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.22, 2);
    const waddle = t > 0.2 ? Math.sin((t - 0.2) * 14) : 0;
    f.r = 10 * waddle * (t < 1.4 ? 1 : fall(t - 1.4, 0.2));
    f.y = -0.05 * Math.abs(waddle) * (t < 1.4 ? 1 : 0);
    thrown(f.fx, t, {
      k: 'line', n: 14, t0: 0.25, every: 0.02, life: 0.9, x0: 0, y0: -0.3, vx: 0, vy: -1.3, g: 2.6,
      spread: 2.2, size: 0.08, spin: 540, colors: ['#5ff0ff', '#ff5fa2', '#ffe36b', '#c77dff'], seed,
    });
  },
  hamster(t, f, seed) {
    const puff = 1 + 0.08 * (bump(t - 0.2, 0.2) + bump(t - 0.55, 0.2) + bump(t - 0.9, 0.2));
    f.sx = f.sy = outBack(t / 0.2, 2) * puff;
    f.x = 0.03 * Math.sin(t * 64) * (t > 0.15 && t < 1.3 ? 1 : 0);
    thrown(f.fx, t, {
      k: 'puff', n: 6, t0: 0.25, every: 0.18, life: 0.7, x0: 0.3, y0: -0.35, vx: 0.15, vy: -0.6, g: 0,
      spread: 0.2, size: 0.2, sides: true, colors: ['#ffffff'], seed,
    });
  },
};

// ------------------------------------------------------------------ Space Out

/** Twinkles: little stars that come and go at their own places around it. */
function twinkles(fx, t, t0, n, seed, colors) {
  for (let i = 0; i < n; ++i) {
    const at = t0 + i * 0.22;
    const p = (t - at) / 0.5;
    if (p < 0 || p >= 1) continue;
    const a = noise(seed, i) * Math.PI * 2;
    const d = 0.55 + 0.25 * noise(seed, i + 30);
    fx.push({ k: 'spark', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.13 * Math.sin(Math.PI * p), r: 45 * p, o: 1, c: colors[i % colors.length] });
  }
}

const SPACE = {
  rocket(t, f, seed) {
    f.o = clamp(t / 0.06);
    const go = clamp((t - 0.35) / 0.35);
    f.x = t < 0.35 ? 0.025 * Math.sin(t * 95) : 0;
    f.y = t < 0.35 ? 0.05 : lerp(0.05, -0.12, outBack(go, 2)) + 0.025 * Math.sin((t - 0.35) * 5);
    f.sy = t < 0.35 ? 0.94 : 1 + 0.12 * bump(t - 0.35, 0.2);
    f.sx = t < 0.35 ? 1.04 : 1 - 0.06 * bump(t - 0.35, 0.2);
    thrown(f.fx, t, {
      k: 'puff', n: 8, t0: 0.05, every: 0.09, life: 0.7, x0: -0.28, y0: 0.42, vx: -0.3, vy: 0.35, g: 0,
      spread: 0.7, size: 0.2, colors: ['#ffffff', '#e6e1ff'], seed,
    });
    thrown(f.fx, t, {
      k: 'ember', n: 6, t0: 0.35, every: 0.06, life: 0.5, x0: -0.3, y0: 0.4, vx: -0.4, vy: 0.6, g: 0,
      spread: 0.5, size: 0.1, colors: ['#ffb22e', '#ff3b5c', '#fff6a8'], seed: seed + 1,
    });
  },
  ufo(t, f, seed) {
    f.x = -0.6 * (1 - outBack(t / 0.35, 1.6));
    f.r = lerp(-18, 0, outBack(t / 0.45, 2));
    f.o = clamp(t / 0.08);
    f.y = 0.04 * Math.sin(t * 4.5);
    if (t > 0.35)
      f.fx.push({ k: 'glow', x: 0, y: 0.35, s: 0.9, r: 0, o: clamp((t - 0.35) / 0.2) * (0.4 + 0.15 * Math.sin(t * 12)), c: '#7ff5ff' });
    thrown(f.fx, t, {
      k: 'dot', n: 8, t0: 0.4, every: 0.13, life: 0.7, x0: 0, y0: 0.55, vx: 0, vy: -0.75, g: 0,
      spread: 0.45, size: 0.05, sway: 0.04, colors: ['#ffffff', '#7ff5ff'], seed,
    });
  },
  alien(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 2.2);
    const env = t < 0.2 ? 0 : fall(t - 0.2, 0.9);
    f.r = 9 * Math.sin((t - 0.2) * 11) * env;
    f.y = -0.04 * Math.abs(Math.sin((t - 0.2) * 11)) * env;
    burst(f.fx, t, 0.25, 0.55, 6, 'spark', 0.45, 0.9, 0.13, ['#7ee06a', '#5ff0ff', '#ffd84d'], seed, 0.4);
  },
  planet(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.3, 1.8);
    f.r = lerp(-50, 0, outBack(t / 0.45, 1.6)) + 4 * Math.sin(t * 2.4) * (t > 0.45 ? 1 : 0);
    // Two little moons going round it
    if (t > 0.2) {
      for (let i = 0; i < 2; ++i) {
        const a = (t - 0.2) * 3.4 + i * Math.PI;
        const front = Math.sin(a) > 0;
        f.fx.push({ k: 'dot', x: Math.cos(a) * 0.62, y: Math.sin(a) * 0.2 - 0.05, s: front ? 0.08 : 0.06, r: 0,
          o: clamp((t - 0.2) / 0.2) * (front ? 1 : 0.5), c: i ? '#5ff0ff' : '#ffd84d' });
      }
    }
    twinkles(f.fx, t, 0.4, 5, seed, ['#ffffff', '#ffd84d']);
  },
  blackhole(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 1.8) * (1 + 0.05 * Math.sin(t * 7));
    f.r = t * 150;
    // Bits pulled in, spiralling to its middle
    for (let i = 0; i < 8; ++i) {
      const at = 0.2 + i * 0.13;
      const p = (t - at) / 0.6;
      if (p < 0 || p >= 1) continue;
      const a = noise(seed, i) * Math.PI * 2 + p * 3;
      const d = lerp(0.95, 0.05, inQuad(p));
      f.fx.push({ k: i % 3 ? 'dot' : 'spark', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.09 * (1 - 0.6 * p), r: p * 300,
        o: Math.min(1, p * 4) * (1 - p), c: ['#ffb347', '#ff5fa2', '#5ff0ff', '#ffffff'][i % 4] });
    }
  },
  astronaut(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.35, 1.4);
    f.y = 0.06 * Math.sin(t * 2.2);
    f.x = 0.04 * Math.sin(t * 1.4);
    f.r = 12 * Math.sin(t * 1.6);
    twinkles(f.fx, t, 0.25, 7, seed, ['#ffffff', '#5ff0ff', '#ffd84d']);
  },
  meteor(t, f, seed) {
    const hit = 0.25;
    const p = clamp(t / hit);
    f.x = lerp(0.7, 0, inQuad(p));
    f.y = lerp(-0.7, 0, inQuad(p));
    f.o = clamp(t / 0.05);
    f.sx = t < hit ? 1 : 1 + 0.2 * fall(t - hit, 0.1);
    f.sy = t < hit ? 1 : 1 - 0.18 * fall(t - hit, 0.1);
    f.x += t > hit ? 0.04 * Math.sin((t - hit) * 70) * fall(t - hit, 0.15) : 0;
    ring(f.fx, t, hit, 0.4, 0.6, 1.7, '#ffb347');
    burst(f.fx, t, hit, 0.55, 8, 'ember', 0.4, 1.0, 0.12, ['#ffb22e', '#ff3b5c', '#fff6a8'], seed, 0);
    thrown(f.fx, t, {
      k: 'puff', n: 4, t0: hit, every: 0.02, life: 0.7, x0: 0.3, y0: 0.35, vx: 0.4, vy: -0.2, g: 0,
      spread: 0.3, size: 0.22, sides: true, colors: ['#c9c3e6'], seed,
    });
  },
  shooting(t, f, seed) {
    const p = clamp(t / 0.32);
    f.x = lerp(-0.7, 0, outCubic(p));
    f.y = lerp(0.7, 0, outCubic(p));
    f.o = clamp(t / 0.05);
    f.sx = f.sy = 1 + 0.15 * bump(t - 0.3, 0.25);
    f.r = 8 * Math.sin(t * 3) * (t > 0.4 ? 1 : 0);
    thrown(f.fx, t, {
      k: 'spark', n: 9, t0: 0.05, every: 0.04, life: 0.6, x0: -0.2, y0: 0.2, vx: -0.5, vy: 0.5, g: 0,
      spread: 0.4, size: 0.1, spin: 200, colors: ['#ffffff', '#5ff0ff', '#ff5fa2', '#ffd23f'], seed,
    });
    twinkles(f.fx, t, 0.5, 5, seed + 2, ['#ffd23f', '#ffffff']);
  },
};

// ------------------------------------------------------------------ Snack Attack

/** Crumbs or sprinkles knocked off its edge at (x0, y0) (and the same on the other side), falling. */
function crumbs(fx, t, t0, n, seed, colors, size, k, x0, y0) {
  thrown(fx, t, {
    k: k || 'dot', n, t0, every: 0.01, life: 0.6, x0, y0, vx: 0.45, vy: -0.6, g: 3.2,
    spread: 0.8, size: size || 0.05, spin: 300, sides: true, colors, seed,
  });
}

const SNACKS = {
  pizza(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.18, 2);
    // Tossed like a pizza: up, a whole turn, and caught
    const air = clamp((t - 0.2) / 0.5);
    f.y = -0.32 * Math.sin(Math.PI * air) * (t > 0.2 && t < 0.7 ? 1 : 0);
    f.r = 360 * outCubic(air) * (t > 0.2 ? 1 : 0);
    const land = bump(t - 0.7, 0.16);
    f.sy *= 1 - 0.12 * land;
    f.sx *= 1 + 0.1 * land;
    thrown(f.fx, t, {
      k: 'line', n: 12, t0: 0.7, every: 0.015, life: 0.9, x0: 0, y0: -0.3, vx: 0, vy: -1.2, g: 2.8,
      spread: 2.0, size: 0.08, spin: 500, colors: ['#ffd84d', '#ff3b5c', '#5fd66e', '#ffffff'], seed,
    });
  },
  donut(t, f, seed) {
    const p = clamp(t / 0.45);
    f.x = lerp(-0.6, 0, outCubic(p));
    f.r = lerp(-300, 0, outCubic(p));
    f.o = clamp(t / 0.06);
    f.y = -0.14 * bump(t - 0.5, 0.25) - 0.07 * bump(t - 0.78, 0.2);
    crumbs(f.fx, t, 0.5, 8, seed, ['#5ff0ff', '#ffd84d', '#8c52ff', '#34d399', '#ff3b5c'], 0.07, 'line', 0.4, -0.3);
    twinkles(f.fx, t, 0.6, 3, seed + 1, ['#ffffff']);
  },
  coffee(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.3, 1.6) * (1 + 0.04 * Math.sin(t * 3));
    f.r = 5 * Math.sin(t * 2.4);
    thrown(f.fx, t, {
      k: 'puff', n: 5, t0: 0.2, every: 0.28, life: 0.9, x0: 0, y0: -0.4, vx: 0, vy: -0.45, g: 0,
      spread: 0.25, size: 0.17, sway: 0.08, colors: ['#ffffff'], seed,
    });
    thrown(f.fx, t, {
      k: 'heart', n: 2, t0: 0.7, every: 0.45, life: 0.9, x0: 0.35, y0: -0.3, vx: 0.1, vy: -0.45, g: 0,
      spread: 0.1, size: 0.13, sway: 0.05, colors: ['#ff8a5b'], seed: seed + 1,
    });
  },
  taco(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2);
    // Chomp, chomp, chomp
    for (const at of [0.3, 0.6, 0.9]) {
      const c = bump(t - at, 0.14);
      f.sy *= 1 - 0.14 * c;
      f.sx *= 1 + 0.08 * c;
      crumbs(f.fx, t, at + 0.04, 4, seed + Math.round(at * 10), ['#5fd66e', '#ff4f5e', '#ffe14d'], 0.06, 'dot', 0.38, -0.22);
    }
    f.r = 4 * Math.sin(t * 6) * fall(t - 0.3, 0.8) * (t > 0.3 ? 1 : 0);
  },
  chili(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2.2) * (1 + 0.06 * clamp((t - 0.3) / 0.6));
    f.x = t > 0.25 && t < 1.4 ? 0.035 * Math.sin(t * 70) : 0;
    f.r = t > 0.25 && t < 1.4 ? 4 * Math.sin(t * 43) : 0;
    thrown(f.fx, t, {
      k: 'ember', n: 10, t0: 0.25, every: 0.09, life: 0.7, x0: 0.25, y0: -0.45, vx: 0, vy: -0.9, g: 0,
      spread: 0.6, size: 0.12, sway: 0.05, colors: ['#ffb22e', '#ff3b5c', '#fff6a8'], seed,
    });
    thrown(f.fx, t, {
      k: 'tear', n: 4, t0: 0.4, every: 0.22, life: 0.55, x0: 0.4, y0: -0.1, vx: 0.7, vy: -0.6, g: 3.4,
      spread: 0.3, size: 0.13, sides: true, colors: ['#4fb8ff'], seed: seed + 1,
    });
  },
  icecream(t, f, seed) {
    f.x = 0.5 * (1 - outCubic(clamp(t / 0.4)));
    f.o = clamp(t / 0.1);
    f.r = lerp(15, 0, outBack(t / 0.5, 1.6)) + 3 * Math.sin(t * 2) * (t > 0.5 ? 1 : 0);
    // The glint on the sunglasses
    const g = (t - 0.55) / 0.4;
    if (g >= 0 && g < 1)
      f.fx.push({ k: 'spark', x: -0.22, y: -0.18, s: 0.22 * Math.sin(Math.PI * g), r: 90 * g, o: 1, c: '#ffffff' });
    thrown(f.fx, t, {
      k: 'tear', n: 3, t0: 0.8, every: 0.35, life: 0.7, x0: 0.3, y0: 0.05, vx: 0.02, vy: 0.1, g: 1.2,
      spread: 0.05, size: 0.1, colors: ['#4cc9a0'], seed,
    });
  },
  cookie(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2);
    for (const [k, at] of [0.25, 0.5, 0.75].entries()) {
      const c = bump(t - at, 0.1);
      f.sx *= 1 - 0.1 * c;
      f.sy *= 1 - 0.1 * c;
      f.r += (k % 2 ? 6 : -6) * c;
      crumbs(f.fx, t, at + 0.03, 5, seed + k, ['#c47f33', '#5a2f17', '#e0a456'], 0.05, 'dot', 0.4, -0.3);
    }
  },
  cake(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 2.2);
    f.y = -0.08 * bump(t - 0.25, 0.25);
    const fl = t > 0.25 ? 0.12 + 0.04 * Math.sin(t * 25) : 0;
    if (fl) f.fx.push({ k: 'glow', x: 0.01, y: -0.45, s: 0.3, r: 0, o: 0.5 + 0.2 * Math.sin(t * 31), c: '#ffb22e' });
    thrown(f.fx, t, {
      k: 'line', n: 14, t0: 0.3, every: 0.015, life: 0.95, x0: 0, y0: -0.3, vx: 0, vy: -1.3, g: 2.6,
      spread: 2.2, size: 0.08, spin: 540, colors: ['#ff6fb5', '#5ff0ff', '#ffd84d', '#8c52ff'], seed,
    });
  },
};

// ------------------------------------------------------------------ Quest

/** A die thrown in from the left: tumbling, bouncing twice, landing at `land`. */
function rolled(t, f, land) {
  const p = clamp(t / land);
  f.x = lerp(-0.65, 0, outCubic(p));
  f.r = lerp(-540, 0, outCubic(p));
  f.y = -0.2 * Math.abs(Math.sin(p * Math.PI * 2)) * (1 - p);
  f.o = clamp(t / 0.05);
}

const QUEST = {
  nat20(t, f, seed) {
    const land = 0.55;
    rolled(t, f, land);
    f.sx = f.sy = t < land ? 1 : 1 + 0.3 * fall(t - land, 0.15) * Math.cos((t - land) * 18);
    if (t > land)
      f.fx.push({ k: 'glow', x: 0, y: 0, s: 1.3, r: 0, o: clamp((t - land) / 0.15) * (0.5 + 0.1 * Math.sin(t * 8)), c: '#ffd84d' });
    ring(f.fx, t, land, 0.45, 0.6, 1.8, '#ffd84d');
    burst(f.fx, t, land, 0.6, 10, 'spark', 0.45, 1.05, 0.14, ['#ffd84d', '#ffffff', '#fff3a8'], seed, 0);
    twinkles(f.fx, t, land + 0.3, 5, seed + 1, ['#ffd84d', '#ffffff']);
  },
  nat1(t, f, seed) {
    const land = 0.55;
    rolled(t, f, land);
    const after = clamp((t - land) / 0.8);
    f.sy = 1 - (t > land ? 0.12 * outCubic(after) : 0) - 0.1 * bump(t - land, 0.12);
    f.sx = 1 + 0.08 * bump(t - land, 0.12);
    f.y += 0.08 * outCubic(after);
    f.r += t > land ? 5 * Math.sin((t - land) * 9) * fall(t - land, 0.5) : 0;
    for (let i = 0; i < 3; ++i) {
      const p = (t - land - i * 0.04) / 0.4;
      if (p < 0 || p >= 1) continue;
      const deg = 220 + i * 50;
      const a = deg * Math.PI / 180;
      const d = lerp(0.55, 0.7, outCubic(p));
      f.fx.push({ k: 'zig', x: Math.cos(a) * d, y: -0.05 + Math.sin(a) * d, s: 0.17, r: deg + 90, o: 1 - inQuad(p), c: '#ff3b5c' });
    }
    thrown(f.fx, t, {
      k: 'puff', n: 3, t0: land, every: 0.03, life: 0.6, x0: 0.35, y0: 0.4, vx: 0.4, vy: 0, g: 0,
      spread: 0.2, size: 0.2, sides: true, colors: ['#9aa0b5'], seed,
    });
  },
  chest(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.2, 2);
    f.x = t > 0.12 && t < 0.42 ? 0.03 * Math.sin(t * 80) : 0;
    const pop = 0.45;
    f.sy *= 1 + 0.15 * bump(t - pop, 0.18);
    f.sx *= 1 - 0.06 * bump(t - pop, 0.18);
    if (t > pop)
      f.fx.push({ k: 'glow', x: 0, y: -0.2, s: 1.0, r: 0, o: clamp((t - pop) / 0.15) * 0.45, c: '#fff6a8' });
    thrown(f.fx, t, {
      k: 'dot', n: 9, t0: pop, every: 0.035, life: 0.85, x0: 0, y0: -0.25, vx: 0, vy: -1.5, g: 3.4,
      spread: 1.6, size: 0.08, colors: ['#ffd84d', '#ffb22e', '#fff3a8'], seed,
    });
    burst(f.fx, t, pop, 0.5, 6, 'spark', 0.35, 0.85, 0.13, ['#ffffff', '#5ff0ff'], seed + 1, 0.3);
  },
  dragon(t, f, seed) {
    // Breathes in, then roars fire
    const inhale = clamp((t - 0.1) / 0.3);
    f.sx = f.sy = outBack(t / 0.2, 2) * (1 + 0.08 * Math.sin(Math.PI * inhale) * (t < 0.4 ? 1 : 0));
    f.y = -0.05 * Math.sin(Math.PI * inhale) * (t < 0.4 ? 1 : 0);
    f.x = t > 0.42 && t < 1.2 ? 0.025 * Math.sin(t * 75) - 0.04 * fall(t - 0.42, 0.15) : 0;
    thrown(f.fx, t, {
      k: 'ember', n: 14, t0: 0.42, every: 0.045, life: 0.55, x0: 0.48, y0: 0.08, vx: 1.2, vy: -0.15, g: -0.6,
      spread: 0.25, size: 0.15, colors: ['#fff6a8', '#ffb22e', '#ff3b5c'], seed,
    });
    thrown(f.fx, t, {
      k: 'puff', n: 3, t0: 1.0, every: 0.12, life: 0.7, x0: 0.45, y0: 0.0, vx: 0.4, vy: -0.4, g: 0,
      spread: 0.2, size: 0.18, colors: ['#9aa0b5'], seed: seed + 1,
    });
  },
  shield(t, f, seed) {
    const hit = 0.3;
    f.sx = f.sy = t < hit ? lerp(1.3, 1, outCubic(t / hit)) : 1 + 0.06 * fall(t - hit, 0.12);
    f.o = clamp(t / 0.06);
    f.x = t > hit ? 0.06 * fall(t - hit, 0.12) * Math.cos((t - hit) * 30) : 0;
    ring(f.fx, t, hit, 0.4, 0.6, 1.5, '#ffffff');
    // Blows glancing off its front: sparks and short lines thrown back
    for (let i = 0; i < 6; ++i) {
      const p = (t - hit) / 0.45;
      if (p < 0 || p >= 1) continue;
      const a = (150 + (i - 2.5) * 22) * Math.PI / 180;
      const d = lerp(0.45, 1.0, outCubic(p));
      f.fx.push({ k: i % 2 ? 'spark' : 'line', x: Math.cos(a) * d, y: Math.sin(a) * d, s: 0.13 * (1 - 0.4 * p),
        r: (150 + (i - 2.5) * 22) + 90, o: 1 - inQuad(p), c: i % 2 ? '#ffd84d' : '#ffffff' });
    }
  },
  wand(t, f, seed) {
    f.o = clamp(t / 0.06);
    f.r = t < 0.2 ? lerp(-40, 14, outCubic(t / 0.2)) : t < 0.45 ? lerp(14, -8, outCubic((t - 0.2) / 0.25)) : -8 * fall(t - 0.45, 0.3)
      + 10 * bump(t - 0.9, 0.3);
    f.sx = f.sy = outBack(t / 0.2, 1.6);
    thrown(f.fx, t, {
      k: 'spark', n: 14, t0: 0.12, every: 0.07, life: 0.7, x0: 0.28, y0: -0.32, vx: 0.2, vy: -0.3, g: 0.8,
      spread: 1.0, size: 0.12, spin: 200, sway: 0.05, colors: ['#ff5fa2', '#5ff0ff', '#ffd84d', '#c77dff', '#ffffff'], seed,
    });
  },
  scroll(t, f, seed) {
    f.sx = outBack(t / 0.15, 1.5);
    f.sy = t < 0.1 ? 0.15 : lerp(0.15, 1, outBack((t - 0.1) / 0.3, 2));
    f.y = 0.02 * Math.sin(t * 3) * (t > 0.5 ? 1 : 0);
    f.sx *= 1 + 0.1 * bump(t - 0.5, 0.2);
    f.sy *= 1 + 0.1 * bump(t - 0.5, 0.2);
    ring(f.fx, t, 0.5, 0.4, 0.6, 1.5, '#ffd84d');
    burst(f.fx, t, 0.5, 0.55, 7, 'spark', 0.45, 0.95, 0.13, ['#ffd84d', '#ffffff'], seed, 0.2);
  },
  levelup(t, f, seed) {
    f.y = lerp(0.45, 0, outBack(clamp(t / 0.35), 2.2));
    f.o = clamp(t / 0.08);
    f.sx = f.sy = 1 + 0.1 * bump(t - 0.35, 0.2);
    if (t > 0.3)
      f.fx.push({ k: 'glow', x: 0, y: 0, s: 1.2, r: 0, o: clamp((t - 0.3) / 0.2) * (0.4 + 0.1 * Math.sin(t * 9)), c: '#34d399' });
    ring(f.fx, t, 0.35, 0.45, 0.6, 1.6, '#a8ffcb');
    thrown(f.fx, t, {
      k: 'line', n: 9, t0: 0.3, every: 0.1, life: 0.6, x0: 0.6, y0: 0.35, vx: 0, vy: -1.5, g: 0,
      spread: 0.15, size: 0.12, sides: true, colors: ['#a8ffcb', '#ffd84d', '#ffffff'], seed,
    });
    twinkles(f.fx, t, 0.5, 5, seed + 1, ['#ffd84d', '#ffffff']);
  },
};

// ------------------------------------------------------------------ Kindred

const KINDRED_COLOURS = ['#ffd59a', '#ffb84d', '#f0469b', '#8c52ff'];

/** The four lights of Kindred going round it, linked. */
function fourLights(fx, t, t0, r, speed) {
  if (t < t0) return;
  const p = clamp((t - t0) / 0.3);
  for (let i = 0; i < 4; ++i) {
    const a = (t - t0) * speed + i * Math.PI / 2;
    fx.push({ k: 'dot', x: Math.cos(a) * r, y: Math.sin(a) * r * 0.9, s: 0.09, r: 0, o: p, c: KINDRED_COLOURS[i] });
  }
}

const KINDRED = {
  highfive(t, f, seed) {
    const hit = 0.24;
    f.sx = t < hit ? lerp(1.35, 1, inQuad(t / hit)) : 1 + 0.12 * fall(t - hit, 0.1);
    f.sy = t < hit ? lerp(0.85, 1, inQuad(t / hit)) : 1 - 0.08 * fall(t - hit, 0.1);
    f.o = clamp(t / 0.06);
    ring(f.fx, t, hit, 0.4, 0.6, 1.6, '#ffd59a');
    burst(f.fx, t, hit, 0.6, 9, 'spark', 0.4, 1.0, 0.15, ['#ffd59a', '#4dd0e1', '#f0469b'], seed, 0);
  },
  squad(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.25, 2);
    f.r = 360 * outCubic(clamp((t - 0.22) / 0.6));
    fourLights(f.fx, t, 0.6, 0.66, 3.2);
    thrown(f.fx, t, {
      k: 'heart', n: 3, t0: 0.85, every: 0.25, life: 0.8, x0: 0, y0: -0.3, vx: 0, vy: -0.7, g: 0,
      spread: 0.5, size: 0.13, sway: 0.05, colors: ['#f0469b'], seed,
    });
  },
  backup(t, f, seed) {
    f.y = lerp(0.45, 0, outBack(clamp(t / 0.3), 2));
    f.o = clamp(t / 0.06);
    f.sx = f.sy = 1 + 0.08 * bump(t - 0.3, 0.2);
    ring(f.fx, t, 0.3, 0.4, 0.6, 1.5, '#8c52ff');
    burst(f.fx, t, 0.32, 0.6, 6, 'heart', 0.4, 0.95, 0.13, ['#f0469b', '#ffd59a'], seed, 0);
  },
  match(t, f, seed) {
    const click = 0.3;
    f.sx = t < click ? lerp(1.3, 1, outCubic(t / click)) : 1 - 0.06 * fall(t - click, 0.08);
    f.sy = t < click ? 1 : 1 + 0.06 * fall(t - click, 0.08);
    f.o = clamp(t / 0.06);
    burst(f.fx, t, click, 0.5, 8, 'spark', 0.35, 0.95, 0.14, ['#ffd59a', '#ffffff', '#4dd0e1'], seed, 0.4);
    thrown(f.fx, t, {
      k: 'heart', n: 2, t0: click + 0.1, every: 0.3, life: 0.9, x0: 0, y0: -0.45, vx: 0, vy: -0.6, g: 0,
      spread: 0.3, size: 0.14, sway: 0.05, colors: ['#f0469b'], seed: seed + 1,
    });
  },
  hug(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.22, 2);
    const squeeze = bump(t - 0.3, 0.25) + bump(t - 0.7, 0.25);
    f.sx *= 1 - 0.1 * squeeze;
    f.sy *= 1 + 0.06 * squeeze;
    thrown(f.fx, t, {
      k: 'heart', n: 6, t0: 0.3, every: 0.13, life: 0.9, x0: 0, y0: -0.4, vx: 0, vy: -0.75, g: 0,
      spread: 1.0, size: 0.15, sway: 0.07, colors: ['#f0469b', '#ffb84d', '#8c52ff'], seed,
    });
  },
  playertwo(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.22, 2);
    f.y = -0.08 * (bump(t - 0.25, 0.2) + bump(t - 0.55, 0.2) + bump(t - 0.85, 0.2));
    f.r = 4 * Math.sin(t * 10) * fall(t - 0.25, 0.8) * (t > 0.25 ? 1 : 0);
    fourLights(f.fx, t, 0.3, 0.7, 2.6);
    burst(f.fx, t, 0.25, 0.5, 6, 'spark', 0.4, 0.9, 0.12, ['#4dd0e1', '#ffd59a'], seed, 0.3);
  },
  bff(t, f, seed) {
    f.sx = f.sy = outBack(t / 0.22, 2) * (1 + 0.1 * (bump(t - 0.3, 0.16) + bump(t - 0.5, 0.16) + bump(t - 0.95, 0.16) + bump(t - 1.15, 0.16)));
    thrown(f.fx, t, {
      k: 'heart', n: 4, t0: 0.35, every: 0.22, life: 0.9, x0: 0, y0: -0.4, vx: 0, vy: -0.7, g: 0,
      spread: 0.9, size: 0.13, sway: 0.06, colors: ['#f0469b', '#8c52ff'], seed,
    });
  },
  cheers(t, f, seed) {
    const clink = 0.28;
    f.o = clamp(t / 0.06);
    f.sx = f.sy = outBack(t / 0.22, 2);
    f.r = t < clink ? lerp(-10, 0, outCubic(t / clink)) : 6 * Math.sin((t - clink) * 22) * fall(t - clink, 0.15);
    burst(f.fx, t, clink, 0.45, 7, 'spark', 0.3, 0.8, 0.13, ['#ffffff', '#ffd59a'], seed, 0);
    thrown(f.fx, t, {
      k: 'dot', n: 7, t0: clink + 0.05, every: 0.1, life: 0.8, x0: 0, y0: -0.35, vx: 0, vy: -0.7, g: 0,
      spread: 0.7, size: 0.06, sway: 0.05, colors: ['#4dd0e1', '#ffffff'], seed: seed + 1,
    });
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

const MOTIONS = {
  free: FREE, neon: NEON, pixel: PIXEL, comic: COMIC, critters: CRITTERS, space: SPACE, snacks: SNACKS, quest: QUEST,
  kindred: KINDRED, look: LOOK,
};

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
