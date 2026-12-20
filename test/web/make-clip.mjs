// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Puts a made-up clip where an app keeps its own (docs/clips.md): clip-sample.h264 (480x270, 30 pictures a second,
// 3 seconds, a whole one each second) with a tone as the game's sound, a friend talking in the second second, a
// webcam, two controllers, an emote and somebody coming in. For the iPhone simulator, which nobody can press Save clip in (mobile/ios/scripts/clips-check.sh):
//
//   node --experimental-default-type=module test/web/make-clip.mjs FOLDER   (writes <made>.ctclip and <made>.json)

import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { CLIP_GAME, CLIP_VOICE, ClipBuffer, PIECE } from '../../web/js/clip/core.js';
import { nalUnits } from '../../web/js/clip/mp4.js';

const CAM = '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';

/** The sample as a session would have kept it. */
export function sampleClip(made = Date.now()) {
  const data = new Uint8Array(readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), 'clip-sample.h264')));
  const start = Uint8Array.of(0, 0, 0, 1);
  const unit = (u) => Buffer.concat([start, u]);
  const b = new ClipBuffer();
  b.setOn(true);
  b.addPeople([{ slot: 0, name: 'Nova' }, { slot: 1, name: 'Leo', self: true }], 0);
  const text = new TextEncoder();
  b.addOwn(PIECE.Style, 0, text.encode(JSON.stringify({ shape: 'xb', colour: 'PS5', own: '', plate: '' })), 0);
  b.addOwn(PIECE.Style, 1, text.encode(JSON.stringify({ shape: 'ds', colour: 'PS5 (black)', own: '', plate: '' })), 0);
  let config = [];
  let n = 0;
  for (const [at, size] of nalUnits(data)) {
    const u = data.subarray(at, at + size);
    const type = u[0] & 31;
    const ms = n * 1000 / 30;
    if (type === 7 || type === 8) {
      config.push(unit(u));
      if (type === 8) {
        b.addConfig(0, new Uint8Array(Buffer.concat(config)), ms);
        config = [];
      }
    }
    if (type !== 1 && type !== 5) continue;
    b.addVideo(0, type === 5, new Uint8Array(unit(u)), ms);
    const tone = (hz, level) => Float32Array.from({ length: 1600 }, (_, i) => level * Math.sin((n * 1600 + i) * 2 * Math.PI * hz / 48000));
    b.addAudio(CLIP_GAME, [tone(220, 0.2)], ms);
    const talks = n >= 30 && n < 60;
    b.addAudio(CLIP_VOICE, [tone(660, talks ? 0.3 : 0)], ms);
    for (const slot of [0, 1]) b.addPad(slot, { buttons: 1 << ((n / 5 + slot * 3) % 12 | 0), l2: 0, r2: (n * 8) % 256, lx: 32000 * Math.sin(n / 6 + slot), ly: 32000 * Math.cos(n / 6 + slot), rx: 0, ry: 0 }, ms);
    if (n === 15) b.addEvent(PIECE.Emote, 0, { pack: 'free', index: 2, id: 7 }, ms);
    if (n === 40) b.addEvent(PIECE.Entrance, 0, { entrance: 'hello', name: 'Nova', seed: 3 }, ms);
    if (n === 30 || n === 60) b.addTalk(talks ? 1 : 0, ms);
    if (n % 4 === 0) b.addCam(0, new Uint8Array(Buffer.from(CAM, 'base64')), ms);
    n++;
  }
  return b.take('Test game', made, n * 1000 / 30);
}

if (process.argv[2] && process.argv[1] === fileURLToPath(import.meta.url)) {
  const made = Date.now();
  const clip = sampleClip(made);
  mkdirSync(process.argv[2], { recursive: true });
  writeFileSync(path.join(process.argv[2], `${made}.ctclip`), Buffer.concat(clip.write().map((p) => Buffer.from(p.buffer, p.byteOffset, p.byteLength))));
  writeFileSync(path.join(process.argv[2], `${made}.json`), JSON.stringify({ seconds: 3, game: clip.game, made }));
  console.log(`${made}: ${clip.length} ms, ${clip.pieces.length} pieces`);
}
