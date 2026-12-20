// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Draws a clip (docs/clips.md) as the app's gui/src/cliprender.cpp does: its pictures decoded again, and over
// them everything scene.js has. The preview (dialog.js) and the finished video (make.js) are drawn by the same
// code, so what one sees is what one gets. One draw() at a time.

import { codecStrings } from '../video.js';
import { readSkinBody, spriteNames } from '../skinrender.js';
import { ClipArt } from './art.js';
import { CLIP_KEY, FORMAT, PIECE, readJson, readPad } from './core.js';
import { ClipOver } from './scene.js';

/** The last entry at or before `ms` of a list in order, or -1. */
function lastBefore(list, ms) {
  let low = 0;
  let high = list.length;
  while (low < high) {
    const mid = (low + high) >> 1;
    if (list[mid].ms <= ms) low = mid + 1;
    else high = mid;
  }
  return low - 1;
}

const picture = async (data, type) => {
  try {
    return await createImageBitmap(new Blob([data], type ? { type } : {}));
  } catch (e) {
    return null;
  }
};

/**
 * A part (of 0 to 1 each way) of a video's picture into `at`: the whole picture, larger, cut at the edges. WebKit
 * (Safari 18, iPhones) takes no part of a VideoFrame: drawImage() squeezes the whole one in.
 */
function drawPart(ctx, frame, part, at) {
  const w = at.w / part.w;
  const h = at.h / part.h;
  ctx.save();
  ctx.beginPath();
  ctx.rect(at.x, at.y, at.w, at.h);
  ctx.clip();
  ctx.drawImage(frame, at.x - part.x * w, at.y - part.y * h, w, h);
  ctx.restore();
}

export class ClipRender {
  /** @param {import('./core.js').Clip} clip @param {string} logo the icon's address */
  constructor(clip, logo = 'img/icon-192.png') {
    this.clip = clip;
    this.logo = logo;
    this.pictures = [];
    this.cams = new Map();
    this.camShown = new Map();
    this.art = new ClipArt();
    /** Everything over the game (scene.js), once it is open. */
    this.over = null;
    this.decoder = null;
    this.next = 0;
    this.shown = null; // {index, frame}
    this.ready = [];
    this.problem = '';
  }

  /** Reads what is in it and decodes the first picture. Throws in words for the player where that cannot be done. */
  async open() {
    const { clip } = this;
    const info = { gameWidth: 0, gameHeight: 0, startMs: clip.startMs, cams: clip.cams(), people: [], talk: [], presses: {}, emotes: [], entrances: [] };
    const styles = new Map();
    const skins = new Map();
    const faces = [];
    let config = null;
    for (const p of clip.pieces) {
      if (p.kind === PIECE.Config) config = p;
      else if (p.kind === PIECE.Video && (this.pictures.length || (p.flags & CLIP_KEY))) this.pictures.push({ ms: p.ms, config, piece: p });
      else if (p.kind === PIECE.Cam) {
        if (!this.cams.has(p.track)) this.cams.set(p.track, []);
        this.cams.get(p.track).push(p);
      } else if (p.kind === PIECE.Talk && p.data.length >= 4) info.talk.push(p.ms, new DataView(p.data.buffer, p.data.byteOffset, 4).getUint32(0));
      else if (p.kind === PIECE.Pad) {
        const state = readPad(p.data);
        if (state) (info.presses[p.track] || (info.presses[p.track] = [])).push(p.ms, ...state);
      } else if (p.kind === PIECE.Style) styles.set(p.track, readJson(p.data) || {});
      else if (p.kind === PIECE.Skin) skins.set(p.track, p.data);
      else if (p.kind === PIECE.Face) faces.push(p);
      else if (p.kind === PIECE.Emote) {
        const e = readJson(p.data);
        if (e && typeof e.pack === 'string') info.emotes.push({ ms: p.ms, slot: p.track, pack: e.pack, index: e.index | 0, id: e.id | 0 });
      } else if (p.kind === PIECE.Entrance) {
        const e = readJson(p.data);
        if (e && typeof e.entrance === 'string') info.entrances.push({ ms: p.ms, slot: p.track, entrance: e.entrance, name: String(e.name || ''), seed: e.seed | 0 });
      }
    }
    if (!this.pictures.length) throw new Error('There is no picture in this clip.');
    for (const p of clip.people()) {
      if (p.leftOut) continue;
      const style = styles.get(p.slot) || {};
      // Whatever is in a kept clip was checked before it went in (clips.js; the phone apps' core)
      const read = style.shape && skins.has(p.slot) ? await readSkinBody(skins.get(p.slot)) : null;
      let pad = style.shape ? { kind: 'colour', slot: p.slot, shape: style.shape, colour: style.colour || '', own: style.own || '' } : null;
      if (read && read.skin) {
        const shape = read.skin.shapes[style.shape] ? style.shape : 'ds';
        pad = { kind: 'skin', slot: p.slot, shape, skin: read.skin, names: spriteNames(read.skin, shape), vb: read.skin.shapes[shape].vb, travel: read.skin.shapes[shape].travel };
      }
      info.people.push({ slot: p.slot, name: p.name, self: p.self, plate: style.plate || '', pad });
    }
    this.people = info.people;
    const inClip = this.pictures.filter((p) => p.ms >= clip.startMs && p.ms <= clip.endMs).length;
    this.fps = clip.length && inClip * 1000 / clip.length > 45 ? 60 : 30;
    await Promise.all(faces.map(async (p) => this.art.faces.set(p.track, await picture(p.data))));
    this.art.iconPicture = await fetch(this.logo).then((r) => r.blob()).then((b) => createImageBitmap(b)).catch(() => null);
    const first = await this.frameAt(0);
    if (!first) throw new Error(this.problem || 'This browser cannot decode the picture of this clip.');
    info.gameWidth = first.displayWidth;
    info.gameHeight = first.displayHeight;
    this.over = new ClipOver(info);
    await this.art.open(info);
  }

  /** What mixClip() needs for this look: the volumes, who is silent, the sounds of the emotes and entrances. */
  async sound(look) {
    return {
      game: look.game, voice: look.voices ? look.voice : 0, silent: look.noVoice,
      extra: await this.art.extra(this.over.sounds(look), look.extra),
    };
  }

  async configure(index) {
    const p = this.pictures[index];
    const config = p.config ? p.config.data : p.piece.data;
    for (const codec of codecStrings(p.piece.track, config)) {
      for (const hardwareAcceleration of ['no-preference', 'prefer-software']) {
        const settings = { codec, hardwareAcceleration, optimizeForLatency: true };
        const ok = await VideoDecoder.isConfigSupported(settings).then((s) => s.supported, () => false);
        if (!ok) continue;
        this.decoder = new VideoDecoder({
          output: (frame) => {
            this.ready.push({ index: Math.round(frame.timestamp / 1000), frame });
            if (this.wake) this.wake();
          },
          error: (e) => {
            this.problem = 'This browser cannot decode the picture of this clip.';
            console.warn('clip decoder:', e);
            if (this.wake) this.wake();
          },
        });
        this.decoder.configure(settings);
        this.settings = settings;
        return true;
      }
    }
    return false;
  }

  forget() {
    for (const r of this.ready) r.frame.close();
    this.ready = [];
    if (this.shown) this.shown.frame.close();
    this.shown = null;
  }

  /** The last decoded picture at or before this one; null if none could be. */
  async frameAt(index) {
    index = Math.min(index, this.pictures.length - 1);
    if (index < 0) return null;
    let key = index;
    while (key > 0 && !(this.pictures[key].piece.flags & CLIP_KEY)) key--;
    if (!this.decoder || this.decoder.state !== 'configured' || (this.shown && this.shown.index > index) || (!this.shown && this.next > index) || key > this.next + 1 || this.flushed) {
      if (this.shown && this.shown.index === index) return this.shown.frame;
      this.forget();
      if (!this.decoder || this.decoder.state === 'closed') {
        if (!await this.configure(key)) return null;
      } else {
        this.decoder.reset();
        this.decoder.configure(this.settings);
      }
      this.flushed = false;
      this.next = key;
    }
    for (let idle = 0; ;) {
      while (this.ready.length && this.ready[0].index <= index) {
        if (this.shown) this.shown.frame.close();
        this.shown = this.ready.shift();
      }
      if ((this.shown && this.shown.index >= index) || this.ready.length || this.flushed || this.decoder.state !== 'configured') break;
      // A few ahead keep a decoder going that gives a picture only once it has the next ones
      if (this.next < this.pictures.length && this.next <= index + 4 + idle) {
        const p = this.pictures[this.next];
        const whole = (p.piece.flags & CLIP_KEY) !== 0;
        let data = p.piece.data;
        if (whole && p.config) {
          data = new Uint8Array(p.config.data.length + p.piece.data.length);
          data.set(p.config.data);
          data.set(p.piece.data, p.config.data.length);
        }
        this.decoder.decode(new EncodedVideoChunk({ type: whole ? 'key' : 'delta', timestamp: this.next * 1000, data }));
        this.next++;
        if (this.next <= index) continue;
      }
      if (this.next >= this.pictures.length) {
        this.flushed = true;
        await this.decoder.flush().catch(() => {});
        continue;
      }
      const came = await new Promise((resolve) => {
        this.wake = () => resolve(true);
        if (this.ready.length) resolve(true);
        else setTimeout(() => resolve(false), 60);
      });
      this.wake = null;
      if (!came) idle += 4;
    }
    return this.shown ? this.shown.frame : null;
  }

  /** The webcam's picture of this moment, or null. */
  async camAt(slot, ms) {
    const list = this.cams.get(slot);
    const at = list ? lastBefore(list, ms) : -1;
    if (at < 0 || !list[at].data.length) return null;
    const was = this.camShown.get(slot);
    if (was && was.piece === list[at]) return was.image;
    const image = await picture(list[at].data, 'image/jpeg');
    if (was && was.image) was.image.close();
    this.camShown.set(slot, { piece: list[at], image });
    return image;
  }

  /**
   * One moment (of the clip's own clock) into a 2D context, `w` x `h` in the scene's shape.
   * @param {object} look scene.js usualLook() @param {number} [from] where the video begins, for a text of its first seconds
   */
  async draw(ctx, ms, look, w, h, from = this.clip.startMs) {
    const scene = this.over.layOut(look);
    const scale = w / scene.width;
    await this.art.ready(scene, look, this.over.info, scale);
    const frame = await this.frameAt(Math.max(0, lastBefore(this.pictures, ms)));
    for (const tile of scene.tiles) this.art.cams.set(tile.slot, await this.camAt(tile.slot, ms));
    ctx.save();
    ctx.scale(scale, scale);
    ctx.imageSmoothingQuality = 'high';
    ctx.fillStyle = '#08061a';
    ctx.fillRect(0, 0, scene.width, scene.height);
    if (frame) {
      const { game: g, part } = scene;
      if (scene.backdrop) {
        // The video's picture is drawn once only, which is the slow part (WebKit's most): the rest comes from that
        const game = this.game || (this.game = document.createElement('canvas'));
        const gw = Math.max(1, Math.round(g.w * scale));
        const gh = Math.max(1, Math.round(g.h * scale));
        if (game.width !== gw || game.height !== gh) {
          game.width = gw;
          game.height = gh;
        }
        const c = game.getContext('2d', { alpha: false });
        c.imageSmoothingQuality = 'high';
        drawPart(c, frame, part, { x: 0, y: 0, w: gw, h: gh });
        this.backdrop(ctx, game, scene);
        this.shadow(ctx, scene, scale);
        ctx.drawImage(game, g.x, g.y, g.w, g.h);
      } else drawPart(ctx, frame, part, g);
    }
    this.over.draw(ctx, ms, look, scale, this.art, from);
    ctx.restore();
  }

  /** The game once more behind everything: made small and large again it is soft, then darker. */
  backdrop(ctx, game, scene) {
    if (!this.soft) {
      this.soft = document.createElement('canvas');
      this.soft.width = 36;
      this.soft.height = 64;
      this.softer = document.createElement('canvas');
      this.softer.width = 144;
      this.softer.height = 256;
    }
    const shape = scene.width / scene.height * game.height / game.width;
    const pw = Math.min(1, shape) * game.width;
    const ph = Math.min(1, 1 / shape) * game.height;
    const a = this.soft.getContext('2d');
    a.imageSmoothingQuality = 'high';
    a.drawImage(game, (game.width - pw) / 2, (game.height - ph) / 2, pw, ph, 0, 0, 36, 64);
    const b = this.softer.getContext('2d');
    b.imageSmoothingQuality = 'high';
    b.drawImage(this.soft, 0, 0, 144, 256);
    ctx.drawImage(this.softer, 0, 0, scene.width, scene.height);
    ctx.fillStyle = 'rgba(8, 6, 26, 0.51)';
    ctx.fillRect(0, 0, scene.width, scene.height);
  }

  /** The game's soft shadow on its backdrop: drawn once for a size, as a blur for each picture is slow (WebKit's most). */
  shadow(ctx, scene, scale) {
    const { x, y, w, h } = scene.game;
    const key = `${scale}/${x}/${y}/${w}/${h}`;
    if (this.shade !== key) {
      this.shade = key;
      this.shadeCanvas = document.createElement('canvas');
      this.shadeCanvas.width = Math.ceil(scene.width * scale);
      this.shadeCanvas.height = Math.ceil((h + 160) * scale);
      const s = this.shadeCanvas.getContext('2d');
      s.scale(scale, scale);
      s.shadowColor = 'rgba(0, 0, 0, 0.5)';
      s.shadowBlur = 40 * scale;
      s.fillStyle = '#000000';
      s.fillRect(x, 80, w, h);
    }
    ctx.drawImage(this.shadeCanvas, 0, y - 80, scene.width, h + 160);
  }

  close() {
    this.forget();
    if (this.decoder && this.decoder.state !== 'closed') this.decoder.close();
    this.decoder = null;
    this.art.cams.clear();
    this.art.close();
    for (const { image } of this.camShown.values()) if (image) image.close();
    this.camShown.clear();
  }
}

/** The scene's size, and one that fits into `w` x `h`. */
export function sizeFor(format, w, h) {
  const [sw, sh] = format === FORMAT.Wide ? [1920, 1080] : [1080, 1920];
  const scale = Math.min(1, w / sw, h / sh);
  return [Math.round(sw * scale), Math.round(sh * scale)];
}
