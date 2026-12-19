// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Draws a clip (docs/clips.md) as the app's gui/src/cliprender.cpp does: its pictures decoded again, the
// webcams, the names. The preview (dialog.js) and the finished video (make.js) are drawn by the same code, so
// what one sees is what one gets. One draw() at a time.

import { codecStrings } from '../video.js';
import { CLIP_KEY, FORMAT, PIECE, layOutClip } from './core.js';

const SPEAKING = '#34d399';
const PLATE = 'rgba(8, 6, 22, 0.72)';
const FONT = 'system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif';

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
    this.talk = [];
    this.faces = new Map();
    this.camShown = new Map();
    this.decoder = null;
    this.next = 0;
    this.shown = null; // {index, frame}
    this.ready = [];
    this.problem = '';
  }

  /** Reads what is in it and decodes the first picture. Throws in words for the player where that cannot be done. */
  async open() {
    const { clip } = this;
    let config = null;
    for (const p of clip.pieces) {
      if (p.kind === PIECE.Config) config = p;
      else if (p.kind === PIECE.Video && (this.pictures.length || (p.flags & CLIP_KEY))) this.pictures.push({ ms: p.ms, config, piece: p });
      else if (p.kind === PIECE.Cam) {
        if (!this.cams.has(p.track)) this.cams.set(p.track, []);
        this.cams.get(p.track).push(p);
      } else if (p.kind === PIECE.Talk && p.data.length >= 4) {
        this.talk.push({ ms: p.ms, slots: new DataView(p.data.buffer, p.data.byteOffset, 4).getUint32(0) });
      }
    }
    if (!this.pictures.length) throw new Error('There is no picture in this clip.');
    this.people = clip.people().filter((p) => !p.leftOut);
    this.slots = this.people.map((p) => p.slot);
    this.camSlots = clip.cams();
    const inClip = this.pictures.filter((p) => p.ms >= clip.startMs && p.ms <= clip.endMs).length;
    this.fps = clip.length && inClip * 1000 / clip.length > 45 ? 60 : 30;
    await Promise.all(clip.pieces.filter((p) => p.kind === PIECE.Face).map(async (p) => this.faces.set(p.track, await picture(p.data))));
    this.icon = await fetch(this.logo).then((r) => r.blob()).then((b) => createImageBitmap(b)).catch(() => null);
    const first = await this.frameAt(0);
    if (!first) throw new Error(this.problem || 'This browser cannot decode the picture of this clip.');
    this.gameWidth = first.displayWidth;
    this.gameHeight = first.displayHeight;
  }

  scene(look) {
    return layOutClip(look, this.gameWidth, this.gameHeight, this.camSlots, this.slots);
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
   * @param {{format, layout, cams, names, focus, mark}} look
   */
  async draw(ctx, ms, look, w, h) {
    const scene = this.scene(look);
    const scale = w / scene.width;
    const frame = await this.frameAt(Math.max(0, lastBefore(this.pictures, ms)));
    const cams = new Map();
    if (look.cams) {
      for (const tile of scene.tiles) cams.set(tile.slot, await this.camAt(tile.slot, ms));
    }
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
    const at = lastBefore(this.talk, ms);
    const talking = at >= 0 ? this.talk[at].slots : 0;
    const talks = (slot) => slot < 32 && ((talking >>> slot) & 1) === 1;
    for (const tile of scene.tiles) this.tile(ctx, tile, cams.get(tile.slot) || null, talks(tile.slot));
    if (scene.names.h) this.names(ctx, scene.names, talks);
    if (look.mark !== false) this.mark(ctx, scene.mark);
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

  person(slot) {
    return this.people.find((p) => p.slot === slot) || null;
  }

  tile(ctx, tile, cam, talks) {
    const { x, y, w, h } = tile.at;
    const person = this.person(tile.slot);
    ctx.save();
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, tile.radius);
    ctx.clip();
    if (cam) {
      // The whole tile full, the middle of the webcam's picture
      const want = w / h;
      const have = cam.width / cam.height;
      const cw = want < have ? cam.height * want : cam.width;
      const ch = want < have ? cam.height : cam.width / want;
      ctx.drawImage(cam, (cam.width - cw) / 2, (cam.height - ch) / 2, cw, ch, x, y, w, h);
    } else {
      // No webcam at this moment: the player's own picture, or the name's first letter
      const ground = ctx.createLinearGradient(x, y, x + w, y + h);
      ground.addColorStop(0, '#2b215c');
      ground.addColorStop(1, '#181234');
      ctx.fillStyle = ground;
      ctx.fillRect(x, y, w, h);
      this.face(ctx, tile.slot, person, x + w / 2, y + h / 2, Math.min(w, h) * 0.23);
    }
    ctx.restore();
    if (talks) {
      const line = Math.max(2, w * 0.012);
      ctx.strokeStyle = SPEAKING;
      ctx.lineWidth = line;
      ctx.beginPath();
      ctx.roundRect(x + line / 2, y + line / 2, w - line, h - line, tile.radius);
      ctx.stroke();
    }
    if (tile.text && person && person.name) {
      const t = tile.text;
      ctx.font = `800 ${t}px ${FONT}`;
      ctx.textBaseline = 'middle';
      const name = this.fit(ctx, person.name, w - t * 2.1);
      const pw = ctx.measureText(name).width + t;
      const ph = t * 1.45;
      const px = x + t * 0.55;
      const py = y + h - t * 0.55 - ph;
      ctx.fillStyle = PLATE;
      ctx.beginPath();
      ctx.roundRect(px, py, pw, ph, t * 0.45);
      ctx.fill();
      ctx.fillStyle = talks ? '#7ff0c3' : '#ffffff';
      ctx.fillText(name, px + t * 0.5, py + ph / 2 + t * 0.04);
    }
  }

  face(ctx, slot, person, cx, cy, r) {
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.clip();
    const face = this.faces.get(slot);
    if (face) ctx.drawImage(face, cx - r, cy - r, r * 2, r * 2);
    else {
      ctx.fillStyle = '#7a3cf5';
      ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
      ctx.fillStyle = '#ffffff';
      ctx.font = `800 ${r * 0.92}px ${FONT}`;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(person && person.name ? Array.from(person.name)[0].toUpperCase() : '?', cx, cy + r * 0.05);
    }
    ctx.restore();
  }

  fit(ctx, name, room) {
    if (ctx.measureText(name).width <= room) return name;
    const letters = Array.from(name);
    while (letters.length > 1 && ctx.measureText(letters.join('') + '…').width > room) letters.pop();
    return letters.join('') + '…';
  }

  /** Who played, in a row: their small pictures and names. */
  names(ctx, box, talks) {
    const { h } = box;
    let x = box.x;
    ctx.font = `800 ${h * 0.42}px ${FONT}`;
    for (const person of this.people) {
      if (!person.name) continue;
      ctx.font = `800 ${h * 0.42}px ${FONT}`;
      ctx.textBaseline = 'middle';
      const w = h + ctx.measureText(person.name).width + h * 0.42;
      if (x + w > box.x + box.w) break;
      ctx.fillStyle = PLATE;
      ctx.beginPath();
      ctx.roundRect(x, box.y, w, h, h / 2);
      ctx.fill();
      this.face(ctx, person.slot, person, x + h / 2, box.y + h / 2, h * 0.4);
      const on = talks(person.slot);
      if (on) {
        ctx.strokeStyle = SPEAKING;
        ctx.lineWidth = h * 0.05;
        ctx.beginPath();
        ctx.arc(x + h / 2, box.y + h / 2, h * 0.4, 0, Math.PI * 2);
        ctx.stroke();
      }
      ctx.fillStyle = on ? '#7ff0c3' : '#ffffff';
      ctx.fillText(person.name, x + h * 0.98, box.y + h / 2 + h * 0.02);
      x += w + h * 0.22;
    }
  }

  mark(ctx, { x, y, h }) {
    if (this.icon) ctx.drawImage(this.icon, x, y, h, h);
    ctx.font = `800 ${h * 0.58}px ${FONT}`;
    ctx.textBaseline = 'middle';
    ctx.fillStyle = 'rgba(0, 0, 0, 0.51)';
    ctx.fillText('controltogether.com', x + h * 1.28, y + h / 2 + h * 0.035);
    ctx.fillStyle = 'rgba(255, 255, 255, 0.94)';
    ctx.fillText('controltogether.com', x + h * 1.28, y + h / 2);
  }

  close() {
    this.forget();
    if (this.decoder && this.decoder.state !== 'closed') this.decoder.close();
    this.decoder = null;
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
