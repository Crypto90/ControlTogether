// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips on the page (docs/clips.md), as gui/src/clips.cpp has them in the app: the running session's pieces,
// saving one of the last seconds, and the ones kept. A page keeps them until it is closed. The note that a
// clip was kept is the app's ClipNote.qml.

import { button, el } from '../dom.js';
import { codecOfConfig } from '../video.js';
import { CLIP_SECONDS, PIECE, Clip, ClipBuffer, clipMemory, clipWords } from './core.js';
import { ClipRender } from './draw.js';
import { cannotMake } from './make.js';
import { usualLook } from './scene.js';

/** How many are kept: each is up to 60 MB of the browser's memory. */
export const KEPT = 5;
/** And no more than this together, they are the page's memory; the newest always stays. */
export const KEPT_BYTES = 700 * 1024 * 1024;

/** How many of the kept ones stay: their sizes, the newest first. */
export function staying(sizes) {
  let all = 0;
  const gone = sizes.findIndex((size, i) => (all += size, i >= KEPT || (i > 0 && all > KEPT_BYTES)));
  return gone < 0 ? sizes.length : gone;
}
/** Pressed twice in the excitement: one clip. */
const AGAIN_MS = 2000;

export class Clips {
  /**
   * @param {object} h
   * @param {() => boolean} h.wanted the setting
   * @param {() => string} h.game what is played, as far as the page knows it
   * @param {() => number} [h.seconds] how many a clip has (core.js CLIP_LENGTHS); changed, call sync()
   * @param {(seconds: number) => void} h.tell everybody in the session
   * @param {(clip: {id: string, thumb: string, seconds: number}) => void} h.onSaved
   * @param {(why: string) => void} h.onFailed
   * @param {() => void} h.onChange one can be saved or not, or the kept ones are others
   * @param {() => Promise<string>} [h.cannot] why no video can be made here, or ''
   * @param {(clip: Clip) => Promise<string>} [h.thumb] its small picture
   */
  constructor(h) {
    this.h = h;
    this.buffer = new ClipBuffer();
    this.list = [];
    this.session = [];
    this.running = false;
    this.saving = false;
    this.savedAt = -AGAIN_MS;
    this.streamCodec = 0;
    this.config = null;
    this.codec = 0;
    this.talkKey = -1;
    this.own = new Map();
    /** Why this browser cannot make videos; '' where it can. Until it is known nothing is kept. */
    this.problem = null;
    (h.cannot || cannotMake)().then((why) => {
      this.problem = why;
      this.sync();
    });
  }

  now() {
    return performance.now();
  }

  /** Whether "Save clip" is there. */
  get on() {
    return this.running && this.problem === '' && this.h.wanted();
  }

  /** The kept ones, the newest first: {id, thumb, seconds}. */
  kept() {
    return this.list.map(({ id, thumb, seconds }) => ({ id, thumb, seconds }));
  }

  // ------------------------------------------------------------------ the session

  begin() {
    this.running = true;
    this.session = [];
    this.config = null;
    this.buffer.setOn(false);
    this.sync();
  }

  /** The session is over. @returns {Array} its clips that nobody has opened yet, the newest first */
  end() {
    this.running = false;
    this.sync();
    const left = this.session.filter((id) => this.list.some((c) => c.id === id));
    this.session = [];
    return left.map((id) => this.kept().find((c) => c.id === id));
  }

  /** One was opened: nothing waits any more. */
  seen() {
    this.session = [];
  }

  /** The setting was changed, or the session began or ended. */
  sync() {
    const was = this.buffer.on;
    const seconds = this.h.seconds ? this.h.seconds() : CLIP_SECONDS;
    this.buffer.setLimits(seconds, clipMemory(seconds, typeof navigator !== 'undefined' && navigator.deviceMemory <= 4));
    this.buffer.setOn(this.on);
    if (!was && this.buffer.on) {
      this.talkKey = -1;
      this.own.clear();
      if (this.config) this.buffer.addConfig(this.codec, this.config, this.now());
    }
    this.h.onChange();
  }

  // ------------------------------------------------------------------ its pieces

  /** The console's codec, as the host's state says it (video.js setCodec()). */
  setCodec(codec) {
    this.streamCodec = codec;
    if (this.config) this.videoConfig(this.config);
  }

  videoConfig(config) {
    const codec = codecOfConfig(config, this.streamCodec);
    if (this.config === config && this.codec === codec) return;
    this.config = config;
    this.codec = codec;
    this.buffer.addConfig(codec, config, this.now());
  }

  video(frame) {
    this.buffer.addVideo(this.codec, frame.key, frame.data, this.now());
  }

  /** Decoded sound of a track (core.js CLIP_GAME, CLIP_VOICE + slot). */
  sound(track, planes) {
    this.buffer.addAudio(track, planes, this.now());
  }

  cam(slot, jpeg) {
    this.buffer.addCam(slot, jpeg, this.now());
  }

  /**
   * Who is here, as the page's player list has them.
   * @param {Array<{slot: number, name: string, you: boolean, noStreams: boolean, plate: string}>} players
   * @param {(slot: number) => Uint8Array|null} faceOf a player's own picture
   * @param {(player: object) => {shape: string, colour: string, own: string, skin: Uint8Array|null}} padOf their
   *   controller as everybody sees it: shape "" for none; a skin's file only where it was checked
   */
  players(players, faceOf, padOf = () => ({ shape: '', colour: '', own: '', skin: null })) {
    if (!this.buffer.on) return;
    this.buffer.addPeople(players.map((p) => ({ slot: p.slot, name: p.name || '', self: !!p.you, leftOut: !p.you && !!p.noStreams })), this.now());
    for (const p of players) {
      const pad = padOf(p);
      this.has(PIECE.Face, p.slot, faceOf(p.slot));
      this.has(PIECE.Skin, p.slot, pad.skin);
      this.has(PIECE.Style, p.slot, JSON.stringify({ shape: pad.shape, colour: pad.colour, own: pad.own, plate: p.plate || '' }));
    }
  }

  /** What a player has, put in where it is another than before. */
  has(kind, slot, what) {
    const key = `${kind}/${slot}`;
    if (this.own.get(key) === what) return;
    this.own.set(key, what);
    this.buffer.addOwn(kind, slot, typeof what === 'string' ? new TextEncoder().encode(what) : what, this.now());
  }

  /** @param {Array<{slot: number, buttons, l2, r2, lx, ly, rx, ry}>} players what everybody presses now */
  presses(players) {
    if (!this.buffer.on) return;
    for (const p of players) this.buffer.addPad(p.slot, p, this.now());
  }

  /** Somebody's emote: {slot, pack, index, id}. */
  emote(e) {
    this.buffer.addEvent(PIECE.Emote, e.slot, { pack: e.pack, index: e.index, id: e.id }, this.now());
  }

  /** Somebody comes in: the entrance they arrive in, as the display shows it. */
  entrance(slot, entrance, name, seed) {
    this.buffer.addEvent(PIECE.Entrance, slot, { entrance, name, seed }, this.now());
  }

  /** @param {Iterable<number>} slots who talks */
  talking(slots) {
    let key = 0;
    for (const slot of slots) if (slot < 32) key |= 1 << slot;
    if (!this.buffer.on || key === this.talkKey) return;
    this.talkKey = key;
    this.buffer.addTalk(key, this.now());
  }

  // ------------------------------------------------------------------ saving

  /** Keeps the last seconds. @returns {number} how many; 0 where there is nothing to keep (onFailed says why) */
  save() {
    if (!this.running) return 0;
    if (this.problem) {
      this.h.onFailed(this.problem);
      return 0;
    }
    if (!this.h.wanted()) {
      this.h.onFailed('Clips are switched off under General.');
      return 0;
    }
    const now = this.now();
    if (now - this.savedAt < AGAIN_MS) return 0;
    const made = Date.now();
    const clip = this.buffer.take(this.h.game(), made, now);
    if (!clip || clip.length < 1000) {
      this.h.onFailed('There is nothing to keep yet. Try again in a moment.');
      return 0;
    }
    this.savedAt = now;
    const seconds = Math.round(clip.length / 1000);
    this.h.tell(seconds);
    this.saving = true;
    this.h.onChange();
    this.keep(clip, String(made), seconds);
    return seconds;
  }

  async keep(clip, id, seconds) {
    const one = { id, seconds, thumb: '', blob: new Blob(clip.write()) };
    this.list.unshift(one);
    this.list.length = staying(this.list.map((c) => c.blob.size));
    if (this.running) this.session.unshift(id);
    this.h.onSaved({ id, seconds, thumb: '' });
    // Its small picture takes a moment beside the game: the note is there at once, and the picture follows
    one.thumb = await (this.h.thumb || thumbOf)(clip).catch(() => '');
    if (one.thumb) for (const img of document.querySelectorAll(`img[data-clip="${id}"]`)) img.src = one.thumb;
    this.saving = false;
    this.h.onChange();
  }

  async load(id) {
    const one = this.list.find((c) => c.id === id);
    if (!one) throw new Error('This clip cannot be read any more.');
    return Clip.read(new Uint8Array(await one.blob.arrayBuffer()));
  }

  remove(id) {
    this.list = this.list.filter((c) => c.id !== id);
    this.h.onChange();
  }
}

/** A clip's small picture: four seconds before its end, where what one saved it for mostly is. */
async function thumbOf(clip) {
  const r = new ClipRender(clip);
  try {
    await r.open();
    const c = document.createElement('canvas');
    c.width = 480;
    c.height = 270;
    await r.draw(c.getContext('2d', { alpha: false }), clip.endMs - Math.min(clip.length, 4000),
      Object.assign(usualLook(), { mark: false }), 480, 270);
    return c.toDataURL('image/jpeg', 0.82);
  } finally {
    r.close();
  }
}

/**
 * The note that a clip was kept: on the game picture, or at the foot of the front page afterwards.
 * @param {{id: string, thumb: string, seconds: number}} clip
 * @param {{waiting?: number, parent: HTMLElement, onOpen: (id: string) => void}} o waiting: how many, after a session
 */
export function clipNote(clip, { waiting = 0, parent, onOpen }) {
  hideClipNote();
  const n = el('div', 'clip-note' + (waiting ? '' : ' playing'));
  n.setAttribute('role', 'status');
  const img = el('img', '');
  img.alt = '';
  img.dataset.clip = clip.id;
  if (clip.thumb) img.src = clip.thumb;
  const words = el('div', 'clip-note-words');
  words.append(el('b', '', waiting > 1 ? `${waiting} clips of this evening are waiting` : waiting === 1 ? 'Your clip of this evening is waiting'
    : `The last ${clipWords(clip.seconds)} are saved`),
  el('small', '', waiting ? 'Cut it and make a video of it, wide or upright' : 'Make a video of them now, or after the game'));
  const open = button('clip-note-open', 'Open', () => {
    n.remove();
    onOpen(clip.id);
  });
  const x = button('clip-note-x', '×', () => n.remove());
  x.setAttribute('aria-label', 'Close');
  n.append(img, words, open, x);
  parent.append(n);
  setTimeout(() => n.remove(), waiting ? 60000 : 8000);
  return n;
}

export function hideClipNote() {
  document.querySelector('.clip-note')?.remove();
}

/** Saves the finished video as any download. */
export async function downloadVideo(blob, name) {
  const a = el('a');
  a.href = URL.createObjectURL(blob);
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  return 'Saved. Share it wherever you like.';
}

/** The system's own share sheet, where this browser hands videos to it; null elsewhere. */
export function shareVideo() {
  const probe = () => new File([new Uint8Array(1)], 'clip.mp4', { type: 'video/mp4' });
  try {
    if (typeof navigator.share !== 'function' || !navigator.canShare || !navigator.canShare({ files: [probe()] })) return null;
  } catch (e) {
    return null;
  }
  return async (blob, name) => {
    try {
      await navigator.share({ files: [new File([blob], name, { type: 'video/mp4' })] });
      return '';
    } catch (e) {
      if (e && e.name === 'AbortError') return '';
      // Making it took longer than the browser lets a press count: the video is there, the next press shares it
      if (e && e.name === 'NotAllowedError') return 'The video is ready. Press Share once more.';
      throw new Error('This browser could not share the video. Save it instead.');
    }
  };
}
