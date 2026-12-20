// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md) as coplay/include/coplay/clip.h does them: the last seconds of a session kept as
// the pieces they came in, the file a kept clip is in, and its sound. The apps for computers and phones have the
// same in C++; test/web/clip.test.mjs checks both against test/web/clip-vectors.json, so a clip kept by one can be
// read and heard alike by the other. What it looks like is scene.js, one file for all.

/** How much of the session a clip keeps. */
export const CLIP_SECONDS = 30;
/** The lengths to choose from (General, "Clip length"), in seconds; phones have those up to a minute. */
export const CLIP_LENGTHS = [15, 30, 60, 120];
export const CLIP_LONGEST_ON_PHONE = 60;

/** A length as it was kept: one of the choices up to `longest`, or the usual one. */
export const clipLength = (seconds, longest = 120) => (CLIP_LENGTHS.includes(Number(seconds)) && Number(seconds) <= longest ? Number(seconds) : CLIP_SECONDS);

/** How much memory the last `seconds` may take at most (clip.h ClipMemory()); half of it where the device has little. */
export function clipMemory(seconds, little = false) {
  return (200 + 5 * Math.max(0, seconds - CLIP_SECONDS)) * 1024 * 1024 / (little ? 2 : 1);
}

/** "30 seconds", "2 minutes". */
export const clipWords = (seconds) => (seconds === 120 ? '2 minutes' : `${seconds} seconds`);
/** The sounds' rate. */
export const CLIP_RATE = 48000;
/** A piece's track: the game's sound; a player's voice is CLIP_VOICE + slot. */
export const CLIP_GAME = 0;
export const CLIP_VOICE = 16;
export const CLIP_KEY = 1;

/**
 * Pad: what a player presses (writePad()), Style: how the player looks (JSON, readStyle()), Skin: the file of the
 * controller's skin, Emote and Entrance: one thrown, one coming in (JSON); the player's slot is the track of each.
 */
export const PIECE = { Config: 1, Video: 2, Audio: 3, Cam: 4, People: 5, Talk: 6, Face: 7, Pad: 8, Style: 9, Skin: 10, Emote: 11, Entrance: 12 };
export const FORMAT = { Wide: 0, Upright: 1 };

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

/**
 * What a player presses in 10 bytes: the buttons, the triggers, the sticks in 127 steps each way (finer is not
 * seen, and a stick at rest trembles less).
 */
export function writePad(p) {
  const out = new Uint8Array(10);
  const v = new DataView(out.buffer);
  v.setUint32(0, (p.buttons || 0) >>> 0);
  out[4] = p.l2 || 0;
  out[5] = p.r2 || 0;
  [p.lx, p.ly, p.rx, p.ry].forEach((s, i) => v.setInt8(6 + i, Math.max(-127, Math.min(127, Math.trunc((s || 0) / 258)))));
  return out;
}

/** The numbers of such a piece, in the order scene.js has them. @returns {number[]|null} */
export function readPad(data) {
  if (data.length < 10) return null;
  const v = new DataView(data.buffer, data.byteOffset, 10);
  return [v.getUint32(0), data[4], data[5], v.getInt8(6), v.getInt8(7), v.getInt8(8), v.getInt8(9)];
}

/** A piece's JSON, or null. */
export function readJson(data) {
  try {
    const o = JSON.parse(text.decode(data));
    return o && typeof o === 'object' ? o : null;
  } catch (e) {
    return null;
  }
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
      if (kind >= PIECE.Config && kind <= PIECE.Entrance) {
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
    /** Each player's own picture, look and skin: the last word, "<kind>/<slot>" -> its piece. */
    this.own = new Map();
    this.cams = new Map();
    this.pads = new Map();
    this.pressed = new Map();
  }

  /** Off, it keeps nothing and forgets what it had. */
  setOn(on) {
    if (this.on === on) return;
    this.on = on;
    this.reset();
  }

  /** Another length, also while one plays: longer, it goes on from what it has; shorter, the oldest goes. */
  setLimits(seconds, maxBytes) {
    this.seconds = seconds;
    this.maxBytes = maxBytes;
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

  /** What a player has in the whole clip, the last word counts: PIECE.Face, Style or Skin; null for none. */
  addOwn(kind, slot, data, now) {
    if (!this.on) return;
    if (data && data.length) this.own.set(`${kind}/${slot}`, { kind, track: slot, flags: 0, width: 0, height: 0, ms: now, data });
    else this.own.delete(`${kind}/${slot}`);
  }

  /** What a player presses now ({buttons, l2, r2, lx, ly, rx, ry} as the session has it): kept where it changed. */
  addPad(slot, state, now) {
    if (!this.on) return;
    const data = writePad(state);
    const last = this.pressed.get(slot);
    if (last ? same(last, data) : data.every((v) => v === 0)) return;
    this.pressed.set(slot, data);
    this.addOther({ kind: PIECE.Pad, track: slot, flags: 0, width: 0, height: 0, ms: now, data }, now);
  }

  /** An emote thrown (PIECE.Emote: {pack, index, id}) or somebody coming in (PIECE.Entrance: {entrance, name, seed}). */
  addEvent(kind, slot, what, now) {
    if (this.on) this.addOther({ kind, track: slot, flags: 0, width: 0, height: 0, ms: now, data: utf8.encode(JSON.stringify(what)) }, now);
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
      else if (o.kind === PIECE.Pad) this.pads.set(o.track, o);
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
    for (const [, p] of Array.from(this.own).sort((a, b) => a[1].kind - b[1].kind || a[1].track - b[1].track)) add(p, start);
    add(this.people, start);
    add(this.talk, start);
    for (const held of [this.cams, this.pads]) for (const [, p] of Array.from(held).sort((a, b) => a[0] - b[0])) add(p, start);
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
      else if (p.ms < start && p.kind !== PIECE.Audio && p.kind !== PIECE.Emote && p.kind !== PIECE.Entrance) add(p, start);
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
 * @param {{game?: number, voice?: number, silent?: number[], extra?: Array<{ms: number, gain: number, samples: Int16Array}>}} [o]
 *   the volumes in percent, who is not heard (slots), and the emotes' and entrances' own sounds (two channels,
 *   interleaved, 48 kHz; gain in percent too)
 * @returns {Int16Array}
 */
export function mixClip(clip, fromMs, toMs, { game = 100, voice = 100, silent = [], extra = [] } = {}) {
  if (toMs <= fromMs) return new Int16Array(0);
  const frames = Math.floor((toMs - fromMs) * CLIP_RATE / 1000);
  // Hundredths of a sample: the volumes are percent
  const sum = new Float64Array(frames * 2);
  const leftOut = new Set(clip.people().filter((p) => p.leftOut).map((p) => p.slot).concat(silent));
  const at = new Map();
  for (const p of clip.pieces) {
    if (p.kind !== PIECE.Audio || p.width < 1 || p.width > 2) continue;
    const gain = p.track === CLIP_GAME ? game : voice;
    if (!gain || (p.track !== CLIP_GAME && (p.track < CLIP_VOICE || leftOut.has(p.track - CLIP_VOICE)))) continue;
    const count = Math.floor(p.data.length / 2 / p.width);
    const came = Math.trunc((p.ms - fromMs) * CLIP_RATE / 1000);
    let pos = at.get(p.track);
    if (pos === undefined || came > pos + GAP) pos = came;
    else if (pos > came + HEAP) continue;
    const v = new DataView(p.data.buffer, p.data.byteOffset, p.data.byteLength);
    for (let i = Math.max(0, -pos); i < count && pos + i < frames; i++) {
      for (let c = 0; c < 2; c++) sum[(pos + i) * 2 + c] += gain * v.getInt16((i * p.width + (p.width === 2 ? c : 0)) * 2, true);
    }
    at.set(p.track, pos + count);
  }
  for (const e of extra) {
    const pos = Math.trunc((e.ms - fromMs) * CLIP_RATE / 1000);
    const count = e.samples.length / 2;
    for (let i = Math.max(0, -pos); i < count && pos + i < frames; i++) {
      for (let c = 0; c < 2; c++) sum[(pos + i) * 2 + c] += e.gain * e.samples[i * 2 + c];
    }
  }
  const out = new Int16Array(sum.length);
  for (let i = 0; i < sum.length; i++) {
    const a = Math.abs(sum[i]) / 3276800;
    const bent = a <= 0.8 ? a : 0.8 + 0.2 * Math.tanh((a - 0.8) / 0.2);
    // Away from zero at a half, as C's lround
    out[i] = Math.sign(sum[i]) * Math.floor(bent * 32767 + 0.5);
  }
  return out;
}
