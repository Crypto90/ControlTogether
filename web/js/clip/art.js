// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The pictures and sounds a clip is drawn and heard with in a browser (scene.js ClipOver's `art`): the players' own
// pictures, their controllers (a skin from the clip itself, a free colour from the page's pictures), nameplates,
// emotes and entrances, each loaded before it is drawn, so that no picture of a video is without it.

import { CLIP_RATE } from './core.js';
import { emoteOf } from '../emotemotion.js';
import { emotePackHere, emotePicture, emoteSound, onEmotePacks, wantEmotePack } from '../emotepacks.js';
import { ENTRANCE_SECONDS, entranceFrame } from '../entrancemotion.js';
import { entranceArtUrl, entranceFont, entranceReady, entranceSound, onEntrances, wantEntrance } from '../entrancefiles.js';
import { nameplateOf } from '../nameplates.js';
import { padFiles, padRatio, padWidth } from '../paddraw.js';
import { padFolder } from '../padshapes.js';
import { plateArt, plateArtReady } from '../platesart.js';
import { spriteSvg } from '../skinrender.js';

/** A controller's pictures are made in these widths: a little larger than drawn, and few of them while a size is tried. */
const WIDTHS = [72, 96, 128, 168, 220, 290, 380, 500, 660];
const EMOTE_WIDTH = 384;
/** As loud as in the session (emotes.js EmoteSounds, entrances.js EntranceLayer), in percent. */
const EMOTE_LEVEL = 55;
const ENTRANCE_LEVEL = 80;
/** What has to be fetched first may take this long; then the clip is drawn without it. */
const WAIT = 5000;

function load(url) {
  return new Promise((resolve) => {
    const img = new Image();
    img.onload = () => resolve(img);
    img.onerror = () => resolve(null);
    img.src = url;
  });
}

/** An address drawn into a canvas `w` pixels wide. */
async function drawn(url, w, h = 0) {
  const img = await load(url);
  if (!img) return null;
  const c = document.createElement('canvas');
  c.width = Math.max(1, Math.round(w));
  c.height = Math.max(1, Math.round(h || w * (img.naturalHeight || 1) / (img.naturalWidth || 1)));
  const ctx = c.getContext('2d');
  ctx.imageSmoothingQuality = 'high';
  ctx.drawImage(img, 0, 0, c.width, c.height);
  return c;
}

/** Waits until `here()`, told by `on`, at most WAIT. */
function until(here, on) {
  if (here()) return Promise.resolve(true);
  return new Promise((resolve) => {
    let stop = () => {};
    const done = (v) => {
      stop();
      clearTimeout(timer);
      resolve(v);
    };
    const timer = setTimeout(() => done(false), WAIT);
    stop = on(() => here() && done(true));
    if (here()) done(true);
  });
}

export class ClipArt {
  constructor() {
    this.faces = new Map();
    this.cams = new Map();
    /** Of each slot: {w, pictures: Map(name -> canvas), k}. */
    this.pads = new Map();
    this.made = new Map();
    this.emotes = new Map();
    this.entrances = new Map();
    this.sounds = new Map();
    this.iconPicture = null;
  }

  // ---------------------------------------------------------------- what scene.js asks for
  face(slot) { return this.faces.get(slot) || null; }

  cam(slot) { return this.cams.get(slot) || null; }

  icon() { return this.iconPicture; }

  sprite(pad, name) {
    const set = this.pads.get(pad.slot);
    return (set && set.pictures.get(name)) || null;
  }

  padFile(pad, folder, file) {
    const set = this.pads.get(pad.slot);
    const c = set && set.pictures.get(`${folder}/${file}`);
    return c ? { img: c, k: set.k } : null;
  }

  plate(id) { return plateArt(id); }

  emote(pack, id) { return this.emotes.get(`${pack}/${id}`) || null; }

  entrance(id, piece) {
    const art = this.entrances.get(id);
    return (art && art.get(piece)) || null;
  }

  entranceFont(id) { return entranceFont(id); }

  // ---------------------------------------------------------------- loading
  /** Everything that does not change with the look: the nameplates, the thrown emotes, the entrances. */
  async open(info) {
    await Promise.all([
      ...info.people.map((p) => (p.plate && nameplateOf(p.plate) ? plateArtReady(p.plate) : null)),
      ...info.emotes.map((e) => this.wantEmote(e.pack, e.index)),
      ...info.entrances.map((e) => this.wantEntrance(e)),
    ]);
  }

  async wantEmote(pack, index) {
    if (pack !== 'free') {
      wantEmotePack(pack);
      await until(() => emotePackHere(pack), onEmotePacks);
    }
    const known = emoteOf(pack, index);
    if (!known) return;
    const key = `${pack}/${known.emote.id}`;
    if (this.emotes.get(key)) return;
    const url = emotePicture(pack, known.emote.id);
    if (url) this.emotes.set(key, await drawn(url, EMOTE_WIDTH));
  }

  async wantEntrance(e) {
    if (this.entrances.has(e.entrance)) return;
    if (e.entrance !== 'hello') {
      wantEntrance(e.entrance);
      // Not to be had: they come in as everybody may (entrances.js does so too)
      if (!await until(() => entranceReady(e.entrance), onEntrances)) e.entrance = 'hello';
      if (this.entrances.has(e.entrance)) return;
    }
    const art = new Map();
    this.entrances.set(e.entrance, art);
    // Its drawings: whatever any of its moments asks for
    const names = new Set();
    for (let t = 0; t < ENTRANCE_SECONDS; t += 0.05) {
      const f = entranceFrame(e.entrance, t, e.seed || 0, e.name || '', '#8c52ff');
      if (f.plate && f.plate.a) names.add(f.plate.a);
      for (const g of (f.plate && f.plate.ghosts) || []) names.add(g.a);
      for (const list of [f.back, f.gback, f.gmid, f.gfront, f.front]) for (const p of list || []) if (p.a) names.add(p.a);
    }
    await Promise.all(Array.from(names, async (name) => {
      const url = entranceArtUrl(e.entrance, name);
      if (url) art.set(name, await load(url));
    }));
  }

  /** The controllers in the widths this scene has them, and the added emotes. Quick when nothing is new. */
  async ready(scene, look, info, scale) {
    const wants = [];
    for (const t of scene.tiles) if (t.pad) wants.push([t.slot, t.pad * scale]);
    for (const p of scene.pads) wants.push([p.slot, p.at.w * scale]);
    for (const [slot, need] of wants) {
      const w = WIDTHS.find((x) => x >= need) || WIDTHS[WIDTHS.length - 1];
      const key = `${slot}/${w}`;
      let set = this.made.get(key);
      if (!set) {
        set = this.controller(info.people.find((p) => p.slot === slot).pad, w);
        this.made.set(key, set);
      }
      if (set.then) {
        set = await set;
        this.made.set(key, set);
      }
      this.pads.set(slot, set);
    }
    for (const e of look.added) await this.wantEmote(e.pack, e.index);
  }

  async controller(pad, w) {
    const pictures = new Map();
    if (pad.kind === 'skin') {
      await Promise.all(pad.names.map(async (name) => {
        const url = URL.createObjectURL(new Blob([spriteSvg(pad.skin, pad.shape, name)], { type: 'image/svg+xml' }));
        pictures.set(name, await drawn(url, w, w * padRatio(pad)));
        URL.revokeObjectURL(url);
      }));
      return { w, k: 1, pictures };
    }
    const natural = new Map();
    const files = padFiles(pad);
    await Promise.all(files.map(async ([folder, file]) => {
      const img = await load(`pad/${encodeURIComponent(folder)}/${encodeURIComponent(file)}`);
      if (img) natural.set(`${folder}/${file}`, img);
    }));
    // All alike smaller than they are: their pieces are counted in the drawing's own pixels
    const base = natural.get(`${padFolder(pad.shape, pad.colour, pad.own)}/${pad.shape === 'ds' ? 'base.png' : 'base.svg'}`);
    const k = w / padWidth(pad);
    for (const [key, img] of natural) {
      const c = document.createElement('canvas');
      const whole = img === base;
      c.width = Math.max(1, Math.round(whole ? w : img.naturalWidth * k));
      c.height = Math.max(1, Math.round(whole ? w * padRatio(pad) : img.naturalHeight * k));
      const ctx = c.getContext('2d');
      ctx.imageSmoothingQuality = 'high';
      ctx.drawImage(img, 0, 0, c.width, c.height);
      pictures.set(key, c);
    }
    return { w, k, pictures };
  }

  // ---------------------------------------------------------------- sounds
  async sound(url) {
    if (!this.sounds.has(url)) {
      this.sounds.set(url, (async () => {
        try {
          const data = await (await fetch(url)).arrayBuffer();
          const Offline = window.OfflineAudioContext || window.webkitOfflineAudioContext;
          const b = await new Offline(2, 1, CLIP_RATE).decodeAudioData(data);
          const planes = [b.getChannelData(0), b.getChannelData(b.numberOfChannels > 1 ? 1 : 0)];
          const out = new Int16Array(b.length * 2);
          for (let c = 0; c < 2; c++) for (let i = 0; i < b.length; i++) out[i * 2 + c] = Math.max(-32768, Math.min(32767, Math.round(planes[c][i] * 32768)));
          return out;
        } catch (e) {
          return null;
        }
      })());
    }
    return this.sounds.get(url);
  }

  /** The emotes' and entrances' sounds for mixClip(), `volume` in percent. @param {Array} list ClipOver.sounds() */
  async extra(list, volume) {
    if (!volume) return [];
    const out = await Promise.all(list.map(async (e) => {
      const url = e.entrance ? entranceSound(entranceReady(e.entrance) ? e.entrance : 'hello') : emoteSound(e.pack, e.id);
      const samples = url ? await this.sound(url) : null;
      return samples && { ms: e.ms, gain: volume * (e.entrance ? ENTRANCE_LEVEL : EMOTE_LEVEL) / 100, samples };
    }));
    return out.filter(Boolean);
  }

  close() {
    for (const list of [this.faces, this.cams]) {
      for (const img of list.values()) if (img && img.close) img.close();
      list.clear();
    }
    for (const list of [this.pads, this.made, this.emotes, this.entrances, this.sounds]) list.clear();
  }
}
