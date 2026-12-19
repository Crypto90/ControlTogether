// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md) as coplay/include/coplay/clip.h does them: the last 30 seconds of a session kept as
// the pieces they came in, the file a kept clip is in, its sound, and where everything goes in its picture.
// The apps for computers and phones have the same in C++; test/web/clip.test.mjs checks both against
// test/web/clip-vectors.json, so a clip kept by one can be read, drawn and heard alike by the other.

/** How much of the session a clip keeps. */
export const CLIP_SECONDS = 30;
/** The sounds' rate. */
export const CLIP_RATE = 48000;
/** A piece's track: the game's sound; a player's voice is CLIP_VOICE + slot. */
export const CLIP_GAME = 0;
export const CLIP_VOICE = 16;
export const CLIP_KEY = 1;

export const PIECE = { Config: 1, Video: 2, Audio: 3, Cam: 4, People: 5, Talk: 6, Face: 7 };
export const FORMAT = { Wide: 0, Upright: 1 };
export const LAYOUT = { Friends: 0, Whole: 1, Game: 2 };

const MAGIC = 'CTCLIP1\n';
const MAX_PIECE = 64 * 1024 * 1024;
const utf8 = new TextEncoder();
const text = new TextDecoder();
const EMPTY = new Uint8Array(0);

/** @param {Array<{slot: number, name: string, self?: boolean, leftOut?: boolean}>} people */
export function writePeople(people) {
  const out = [Math.min(255, people.length)];
  for (const p of people.slice(0, 255)) {
    const name = utf8.encode(p.name).subarray(0, 255);
    out.push(p.slot & 255, (p.self ? 1 : 0) | (p.leftOut ? 2 : 0), name.length, ...name);
  }
  return Uint8Array.from(out);
}

/** @returns {Array|null} null where it is cut off */
export function readPeople(data) {
  const people = [];
  let at = 1;
  for (let i = 0; i < (data[0] || 0); i++) {
    if (at + 3 > data.length || at + 3 + data[at + 2] > data.length) return null;
    const n = data[at + 2];
    people.push({ slot: data[at], self: (data[at + 1] & 1) !== 0, leftOut: (data[at + 1] & 2) !== 0, name: text.decode(data.subarray(at + 3, at + 3 + n)) });
    at += 3 + n;
  }
  return data.length ? people : null;
}

// ------------------------------------------------------------------ a clip

/** {game, madeMs, startMs, endMs, pieces: [{kind, track, flags, width, height, ms, data}]} */
export class Clip {
  constructor() {
    this.game = '';
    this.madeMs = 0;
    this.startMs = 0;
    this.endMs = 0;
    this.pieces = [];
  }

  get length() {
    return Math.max(0, this.endMs - this.startMs);
  }

  /** Who was there at the end, and whoever was before and left; oneself first. */
  people() {
    const all = new Map();
    for (const p of this.pieces) {
      if (p.kind !== PIECE.People || p.ms > this.endMs) continue;
      for (const person of readPeople(p.data) || []) {
        const was = all.get(person.slot);
        all.set(person.slot, { ...person, leftOut: person.leftOut || !!(was && was.leftOut) });
      }
    }
    return Array.from(all.values()).sort((a, b) => a.slot - b.slot).sort((a, b) => (b.self ? 1 : 0) - (a.self ? 1 : 0));
  }

  /** The slots with a webcam picture in it, without those left out. */
  cams() {
    const seen = new Set(this.pieces.filter((p) => p.kind === PIECE.Cam && p.data.length && p.ms <= this.endMs).map((p) => p.track));
    return this.people().filter((p) => !p.leftOut && seen.has(p.slot)).map((p) => p.slot);
  }

  /** The clip as a file (".ctclip"): its parts, for a Blob. */
  write() {
    const game = utf8.encode(this.game).subarray(0, 65535);
    const head = new Uint8Array(MAGIC.length + 2 + game.length + 8 + 12);
    const v = new DataView(head.buffer);
    head.set(utf8.encode(MAGIC));
    let at = MAGIC.length;
    v.setUint16(at, game.length);
    head.set(game, at + 2);
    at += 2 + game.length;
    v.setBigUint64(at, BigInt(Math.round(this.madeMs)));
    v.setUint32(at + 8, this.startMs);
    v.setUint32(at + 12, this.endMs);
    v.setUint32(at + 16, this.pieces.length);
    const parts = [head];
    for (const p of this.pieces) {
      const line = new Uint8Array(15);
      const l = new DataView(line.buffer);
      line[0] = p.kind;
      line[1] = p.track;
      line[2] = p.flags;
      l.setUint16(3, p.width);
      l.setUint16(5, p.height);
      l.setUint32(7, p.ms);
      l.setUint32(11, p.data.length);
      parts.push(line, p.data);
    }
    return parts;
  }

  /** Reads such a file. @param {Uint8Array} data @returns {Clip} @throws where it is none, or cut off */
  static read(data) {
    const v = new DataView(data.buffer, data.byteOffset, data.byteLength);
    const cut = () => new Error('the clip\'s file is cut off');
    if (data.length < MAGIC.length || text.decode(data.subarray(0, MAGIC.length)) !== MAGIC) throw new Error('this is no clip');
    const clip = new Clip();
    let at = MAGIC.length;
    if (at + 2 > data.length) throw cut();
    const n = v.getUint16(at);
    at += 2;
    if (at + n + 20 > data.length) throw cut();
    clip.game = text.decode(data.subarray(at, at + n));
    at += n;
    clip.madeMs = Number(v.getBigUint64(at));
    clip.startMs = v.getUint32(at + 8);
    clip.endMs = v.getUint32(at + 12);
    const count = v.getUint32(at + 16);
    at += 20;
    for (let i = 0; i < count; i++) {
      if (at + 15 > data.length) throw cut();
      const size = v.getUint32(at + 11);
      if (size > MAX_PIECE || at + 15 + size > data.length) throw cut();
      const kind = data[at];
      // A kind this version does not know is left out
      if (kind >= PIECE.Config && kind <= PIECE.Face) {
        clip.pieces.push({ kind, track: data[at + 1], flags: data[at + 2], width: v.getUint16(at + 3), height: v.getUint16(at + 5),
          ms: v.getUint32(at + 7), data: data.subarray(at + 15, at + 15 + size) });
      }
      at += 15 + size;
    }
    if (clip.endMs <= clip.startMs) throw cut();
    return clip;
  }
}

// ------------------------------------------------------------------ the buffer

const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);

/**
 * Keeps the last seconds while one plays. The picture is dropped by whole stretches from one key frame to
 * the next, so that what is kept can always be decoded; where the next key frame is long in coming, the
 * stretch may grow up to `maxBytes`, and then it begins again with the next one.
 */
export class ClipBuffer {
  constructor({ seconds = CLIP_SECONDS, maxBytes = 200 * 1024 * 1024 } = {}) {
    this.seconds = seconds;
    this.maxBytes = maxBytes;
    this.on = false;
    this.reset();
  }

  reset() {
    this.config = null;
    this.stretches = [];
    this.others = [];
    this.otherBytes = 0;
    this.people = null;
    this.lastPeople = null;
    this.talk = null;
    this.faces = new Map();
    this.cams = new Map();
  }

  /** Off, it keeps nothing and forgets what it had. */
  setOn(on) {
    if (this.on === on) return;
    this.on = on;
    this.reset();
  }

  addConfig(codec, data, now) {
    if (!this.on || !data.length) return;
    if (this.config && this.config.track !== codec) this.stretches = [];
    this.config = { kind: PIECE.Config, track: codec, flags: 0, width: 0, height: 0, ms: now, data };
  }

  addVideo(codec, key, data, now) {
    if (!this.on || !data.length || (!key && !this.stretches.length)) return;
    if (key) {
      const last = this.stretches[this.stretches.length - 1];
      if (last && last.pictures.length && last.pictures[last.pictures.length - 1].track !== codec) this.stretches = [];
      this.stretches.push({ config: this.config, pictures: [], bytes: 0 });
    }
    const s = this.stretches[this.stretches.length - 1];
    s.bytes += data.length;
    s.pictures.push({ kind: PIECE.Video, track: codec, flags: key ? CLIP_KEY : 0, width: 0, height: 0, ms: now, data });
    this.trim(now);
  }

  /** Samples at 48 kHz: one Float32Array for each channel (one or two), as the browser decodes them. */
  addAudio(track, planes, now) {
    if (!this.on || !planes.length || !planes[0].length) return;
    const channels = Math.min(2, planes.length);
    const samples = new Int16Array(planes[0].length * channels);
    for (let c = 0; c < channels; c++) {
      const plane = planes[c];
      for (let i = 0; i < plane.length; i++) samples[i * channels + c] = Math.max(-32768, Math.min(32767, Math.round(plane[i] * 32768)));
    }
    this.addOther({ kind: PIECE.Audio, track, flags: 0, width: channels, height: 0, ms: now, data: new Uint8Array(samples.buffer) }, now);
  }

  /** A webcam's JPEG; empty when it went off. */
  addCam(slot, jpeg, now) {
    if (this.on) this.addOther({ kind: PIECE.Cam, track: slot, flags: 0, width: 0, height: 0, ms: now, data: jpeg || EMPTY }, now);
  }

  addPeople(people, now) {
    if (!this.on) return;
    const data = writePeople(people);
    if (this.lastPeople && same(this.lastPeople, data)) return;
    this.lastPeople = data;
    const p = { kind: PIECE.People, track: 0, flags: 0, width: 0, height: 0, ms: now, data };
    if (this.people) this.others.push(p);
    else this.people = p;
  }

  /** Who talks: one bit for each slot. */
  addTalk(slots, now) {
    if (!this.on) return;
    const data = new Uint8Array(4);
    new DataView(data.buffer).setUint32(0, slots >>> 0);
    this.others.push({ kind: PIECE.Talk, track: 0, flags: 0, width: 0, height: 0, ms: now, data });
  }

  /** A player's own picture (PNG or JPEG); null for none. */
  addFace(slot, picture, now) {
    if (!this.on) return;
    if (picture && picture.length) this.faces.set(slot, { kind: PIECE.Face, track: slot, flags: 0, width: 0, height: 0, ms: now, data: picture });
    else this.faces.delete(slot);
  }

  addOther(p, now) {
    this.otherBytes += p.data.length;
    this.others.push(p);
    this.trim(now);
  }

  trim(now) {
    const from = now - this.seconds * 1000;
    while (this.stretches.length > 1 && this.stretches[1].pictures[0].ms <= from) this.stretches.shift();
    let bytes = this.bytes();
    while (bytes > this.maxBytes && this.stretches.length) bytes -= this.stretches.shift().bytes;
    let gone = 0;
    for (; gone < this.others.length && this.others[gone].ms < from; gone++) {
      const o = this.others[gone];
      this.otherBytes -= o.data.length;
      // What still holds when the clip begins
      if (o.kind === PIECE.People) this.people = o;
      else if (o.kind === PIECE.Talk) this.talk = o;
      else if (o.kind === PIECE.Cam) this.cams.set(o.track, o);
    }
    if (gone) this.others.splice(0, gone);
  }

  bytes() {
    return this.stretches.reduce((sum, s) => sum + s.bytes, this.otherBytes);
  }

  /** How far back the pictures reach, at most `seconds`, in milliseconds. */
  ready(now) {
    if (!this.stretches.length) return 0;
    return Math.max(0, Math.min(now - this.stretches[0].pictures[0].ms, this.seconds * 1000));
  }

  /** The last seconds as a clip of its own; null while there is no picture yet. */
  take(game, madeMs, now) {
    if (!this.stretches.length) return null;
    const zero = this.stretches[0].pictures[0].ms;
    const start = Math.max(zero, now - this.seconds * 1000);
    if (now <= start) return null;
    const clip = new Clip();
    clip.game = game;
    clip.madeMs = madeMs;
    clip.startMs = Math.round(start - zero);
    clip.endMs = Math.round(now - zero);
    const add = (p, ms) => {
      if (p) clip.pieces.push({ ...p, ms: Math.max(0, Math.round(ms - zero)) });
    };
    for (const face of this.faces.values()) add(face, start);
    add(this.people, start);
    add(this.talk, start);
    for (const cam of this.cams.values()) add(cam, start);
    let told = null;
    for (const s of this.stretches) {
      if (s.config && s.config !== told) {
        add(s.config, s.pictures[0].ms);
        told = s.config;
      }
      for (const p of s.pictures) if (p.ms <= now) add(p, p.ms);
    }
    for (const p of this.others) {
      if (p.ms >= start && p.ms <= now) add(p, p.ms);
      else if (p.ms < start && p.kind !== PIECE.Audio) add(p, start);
    }
    clip.pieces.sort((a, b) => a.ms - b.ms);
    return clip;
  }
}

// ------------------------------------------------------------------ the sound

/** A track that is this far behind what came begins anew there; what is further ahead than HEAP is left out. */
const GAP = CLIP_RATE / 10;
const HEAP = CLIP_RATE * 4 / 10;

/**
 * A clip's sound between two moments of its own clock: 48 kHz, two channels, interleaved, as clip.cpp MixClip().
 * @returns {Int16Array}
 */
export function mixClip(clip, fromMs, toMs, { game = true, voices = true } = {}) {
  if (toMs <= fromMs) return new Int16Array(0);
  const frames = Math.floor((toMs - fromMs) * CLIP_RATE / 1000);
  const sum = new Int32Array(frames * 2);
  const leftOut = new Set(clip.people().filter((p) => p.leftOut).map((p) => p.slot));
  const at = new Map();
  for (const p of clip.pieces) {
    if (p.kind !== PIECE.Audio || p.width < 1 || p.width > 2) continue;
    if (p.track === CLIP_GAME ? !game : (!voices || p.track < CLIP_VOICE || leftOut.has(p.track - CLIP_VOICE))) continue;
    const count = Math.floor(p.data.length / 2 / p.width);
    const came = Math.trunc((p.ms - fromMs) * CLIP_RATE / 1000);
    let pos = at.get(p.track);
    if (pos === undefined || came > pos + GAP) pos = came;
    else if (pos > came + HEAP) continue;
    const v = new DataView(p.data.buffer, p.data.byteOffset, p.data.byteLength);
    for (let i = Math.max(0, -pos); i < count && pos + i < frames; i++) {
      for (let c = 0; c < 2; c++) sum[(pos + i) * 2 + c] += v.getInt16((i * p.width + (p.width === 2 ? c : 0)) * 2, true);
    }
    at.set(p.track, pos + count);
  }
  const out = new Int16Array(sum.length);
  for (let i = 0; i < sum.length; i++) {
    const a = Math.abs(sum[i]) / 32768;
    const bent = a <= 0.8 ? a : 0.8 + 0.2 * Math.tanh((a - 0.8) / 0.2);
    // Away from zero at a half, as C's lround
    out[i] = Math.sign(sum[i]) * Math.floor(bent * 32767 + 0.5);
  }
  return out;
}

// ------------------------------------------------------------------ the picture

const rect = (x, y, w, h) => ({ x, y, w, h });

/** The largest part of the game with the shape of `w` x `h`, `focus` of the way from one side to the other. */
function partFor(gameW, gameH, w, h, focus) {
  const part = rect(0, 0, 1, 1);
  if (!gameW || !gameH) return part;
  const have = gameW / gameH;
  const want = w / h;
  if (want < have) {
    part.w = want / have;
    part.x = (1 - part.w) * Math.min(1, Math.max(0, focus));
  } else {
    part.h = have / want;
    part.y = (1 - part.h) / 2;
  }
  return part;
}

/** Tiles in rows that fill `at`. */
function grid(slots, at, gap, radius, letters, most) {
  const n = Math.min(slots.length, most);
  if (!n) return [];
  const columns = n <= 1 ? 1 : n <= 4 ? 2 : n <= 9 ? 3 : 4;
  const rows = Math.ceil(n / columns);
  const h = (at.h - gap * (rows - 1)) / rows;
  return slots.slice(0, n).map((slot, i) => {
    const row = Math.floor(i / columns);
    const inRow = row + 1 === rows ? n - row * columns : columns;
    const w = (at.w - gap * (inRow - 1)) / inRow;
    return { slot, at: rect(at.x + (i % columns) * (w + gap), at.y + row * (h + gap), w, h), radius, text: letters };
  });
}

/**
 * Where everything goes in the picture, in its own pixels (1920 x 1080 or 1080 x 1920): clip.cpp LayOutClip().
 * @param {{format: number, layout: number, cams: boolean, names: boolean, focus: number}} choice
 * @param {number[]} allCams the slots with a webcam in this clip @param {number[]} people everybody's
 */
export function layOutClip(choice, gameW, gameH, allCams, people) {
  const cams = choice.cams ? allCams : [];
  const have = gameW && gameH ? gameW / gameH : 16 / 9;
  const s = { width: 1920, height: 1080, game: rect(0, 0, 0, 0), part: rect(0, 0, 1, 1), backdrop: false, tiles: [], names: rect(0, 0, 0, 0), mark: rect(35, 0, 0, 50) };
  if (choice.format === FORMAT.Wide) {
    s.game.w = Math.min(1920, 1080 * have);
    s.game.h = Math.min(1080, 1920 / have);
    s.game.x = (1920 - s.game.w) / 2;
    s.game.y = (1080 - s.game.h) / 2;
    const n = Math.min(cams.length, 12);
    const columns = Math.min(Math.max(n <= 6 ? n : Math.floor((n + 1) / 2), 1), 6);
    const w = columns <= 4 ? 307 : columns === 5 ? 260 : 228;
    const h = w * 9 / 16;
    for (let i = 0; i < n; i++) {
      const row = Math.floor(i / columns);
      const inRow = Math.min(columns, n - row * columns);
      s.tiles.push({ slot: cams[i], at: rect(1920 - 31 - (inRow - i % columns) * (w + 19) + 19, 28 + row * (h + 19), w, h), radius: 21, text: choice.names ? 26 : 0 });
    }
    if (choice.names && n === 0 && people.length) s.names = rect(35, 32, 1850, 62);
    s.mark.y = 1080 - 32 - s.mark.h;
    return s;
  }
  s.width = 1080;
  s.height = 1920;
  s.mark = rect(43, 0, 0, 64);
  let layout = choice.layout;
  const friends = !cams.length && choice.cams ? people : cams;
  if (layout === LAYOUT.Friends && !friends.length) layout = LAYOUT.Game;
  if (layout === LAYOUT.Friends) {
    const top = friends.length <= 2 ? 1280 : 1110;
    s.game = rect(0, 0, 1080, top);
    s.part = partFor(gameW, gameH, 1080, top, choice.focus);
    s.tiles = grid(friends, rect(0, top + 8, 1080, 1920 - top - 8), 8, 0, choice.names ? 36 : 0, 12);
    s.mark.y = top - 34 - s.mark.h;
  } else if (layout === LAYOUT.Whole) {
    s.backdrop = true;
    s.game.w = 1080;
    s.game.h = Math.min(1080 / have, 1920);
    s.game.y = (1920 - s.game.h) / 2;
    const n = Math.min(cams.length, 8);
    const half = Math.floor((n + 1) / 2);
    const room = s.game.y - 150 - 34;
    const band = (slots, onTop) => {
      if (!slots.length || room < 120) return;
      const columns = slots.length === 1 ? 1 : 2;
      const rows = Math.ceil(slots.length / columns);
      const w = Math.min(480, (room - 26 * (rows - 1)) / rows * 1.6);
      const h = w / 1.6;
      slots.forEach((slot, i) => {
        const row = Math.floor(i / columns);
        const inRow = Math.min(columns, slots.length - row * columns);
        const left = (1080 - inRow * w - (inRow - 1) * 32) / 2;
        const y = onTop ? s.game.y - 34 - (rows - row) * h - (rows - 1 - row) * 26 : s.game.y + s.game.h + 34 + row * (h + 26);
        s.tiles.push({ slot, at: rect(left + (i - row * columns) * (w + 32), y, w, h), radius: 32, text: choice.names ? 34 : 0 });
      });
    };
    band(cams.slice(0, half), true);
    band(cams.slice(half, n), false);
    s.mark.y = 54;
  } else {
    s.game = rect(0, 0, 1080, 1920);
    s.part = partFor(gameW, gameH, 1080, 1920, choice.focus);
    if (choice.names && people.length) s.names = rect(43, 54, 994, 86);
    s.mark.y = 1920 - 54 - s.mark.h;
  }
  return s;
}
