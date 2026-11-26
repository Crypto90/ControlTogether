// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Which picture a guest gets: the console's own (the original) or a smaller one the host makes.
// The page reads the host's Picture message as the app does, takes only the frames of the
// picture it gets, finds the codec in the parameter sets, and says what it gets and why with
// the app's very words (gui/src/qml/picturewords.js).
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { FrameAssembler, codecOfConfig } from '../../web/js/video.js';
import * as P from '../../web/js/proto.js';
import { Writer } from '../../web/js/bytes.js';
import { pictureWords, PICTURE_CHOICES } from '../../web/js/picture.js';

/** A Picture message as coplay's WritePictureState writes it. */
function pictureMessage(p) {
  const w = new Writer(64);
  w.u8(p.choice);
  w.u8(p.step);
  w.u8(p.target);
  w.u8(p.reason);
  w.u8(p.flags);
  w.u32(p.retryMs);
  for (const f of [p.original, p.smaller]) {
    w.u8(f.codec);
    w.u16(f.width);
    w.u16(f.height);
    w.u8(f.fps);
    w.u32(f.kbps);
  }
  return w.done();
}

const ORIGINAL = { codec: P.CODEC_H265, width: 1920, height: 1080, fps: 60, kbps: 0 };
const SMALLER = { codec: P.CODEC_H264, width: 1280, height: 720, fps: 60, kbps: 4500 };

test('the Picture message reads as the app writes it', () => {
  const bytes = pictureMessage({ choice: 0, step: 1, target: 1, reason: 2, flags: P.PICTURE_OFFERED, retryMs: 41000, original: ORIGINAL, smaller: SMALLER });
  const p = P.readPicture(bytes);
  assert.equal(p.choice, 'auto');
  assert.equal(p.step, 'smaller');
  assert.equal(p.target, 'smaller');
  assert.equal(p.reason, 'behind');
  assert.equal(p.offered, true);
  assert.equal(p.retryMs, 41000);
  assert.deepEqual(p.smaller, SMALLER);
  assert.deepEqual(p.original, ORIGINAL);
  // what a later version adds is not read; a reason it adds reads as the one that says least
  const later = new Uint8Array([...bytes, 9, 9]);
  later[3] = 200;
  assert.equal(P.readPicture(later).reason, 'chosen');
  // a picture that does not exist is not taken
  const wrong = bytes.slice();
  wrong[1] = 2;
  assert.equal(P.readPicture(wrong), null);
  assert.equal(P.readPicture(bytes.subarray(0, 10)), null);
  assert.deepEqual([...P.pictureUpFrame(P.PICTURE_SMALLER, P.PICTURE_CANNOT_DECODE_ORIGINAL)], [P.PT.PictureUp, 2, 1]);
});

test('each picture numbers its frames and parameter sets apart', () => {
  assert.equal(P.frameStep(1), P.STEP_ORIGINAL);
  assert.equal(P.frameStep(0x3fffffff), P.STEP_ORIGINAL);
  assert.equal(P.frameStep((1 << 30) + 5), P.STEP_SMALLER);
  assert.equal(P.configStep(0x7fff), P.STEP_ORIGINAL);
  assert.equal(P.configStep(0x8001), P.STEP_SMALLER);
});

/** A frame small enough for one fragment. */
function fragment(frameSeq, key) {
  const data = new Uint8Array(100).fill(frameSeq & 0xff);
  return { frameSeq, flags: key ? P.VIDEO_KEY : 0, framesLost: 0, totalSize: data.length, fragCount: 1, fragIndex: 0, captureMs: 0, data };
}

test('the picture it left sends nothing more that counts', () => {
  const smaller = (1 << 30) >>> 0;
  const a = new FrameAssembler();
  a.step = P.STEP_ORIGINAL;
  a.onFragment(fragment(10, true), 0);
  a.onFragment(fragment(11, false), 1);
  // a frame of the smaller picture, sent again late: nothing waits for the frames up to it
  a.onFragment(fragment(smaller + 40, false), 2);
  a.onFragment(fragment(12, false), 3);
  const seqs = [];
  for (let f = a.popReady(); f; f = a.popReady()) seqs.push(f.seq);
  assert.deepEqual(seqs, [10, 11, 12]);
  const { nacks, needKeyframe } = a.poll(1000);
  assert.deepEqual(nacks, []);
  assert.equal(needKeyframe, false);

  // switched to the smaller picture: its frames from its key frame on, nothing of the original
  a.reset();
  a.step = P.STEP_SMALLER;
  a.onFragment(fragment(13, false), 4);
  a.onFragment(fragment(smaller + 41, true), 5);
  a.onFragment(fragment(smaller + 42, false), 6);
  const after = [];
  for (let f = a.popReady(); f; f = a.popReady()) after.push(f.seq);
  assert.deepEqual(after, [smaller + 41, smaller + 42]);
});

test('a switch waits for its key frame, which is on its way, before asking for one', () => {
  const a = new FrameAssembler();
  a.resetForKeyOnItsWay(1000);
  assert.equal(a.poll(1100).needKeyframe, false);
  assert.equal(a.poll(1600).needKeyframe, true);
  const b = new FrameAssembler();
  b.reset();
  assert.equal(b.poll(1000).needKeyframe, true);
});

test('the parameter sets say their codec: the smaller picture is H.264 whatever the console sends', () => {
  const h264 = new Uint8Array([0, 0, 0, 1, 0x67, 0x64, 0, 0x20, 0, 0, 0, 1, 0x68, 0xee]);
  const h265 = new Uint8Array([0, 0, 0, 1, 0x40, 0x01, 0x0c, 0, 0, 0, 1, 0x42, 0x01, 0x01]);
  assert.equal(codecOfConfig(h264, P.CODEC_H265), P.CODEC_H264);
  assert.equal(codecOfConfig(h265, P.CODEC_H264), P.CODEC_H265);
  assert.equal(codecOfConfig(h265, P.CODEC_H265_HDR), P.CODEC_H265_HDR);
  assert.equal(codecOfConfig(new Uint8Array([1, 2, 3]), P.CODEC_H265), P.CODEC_H265);
});

/** The app's words, from its QML library, as a function. */
function appWords() {
  const source = readFileSync(new URL('../../gui/src/qml/picturewords.js', import.meta.url), 'utf8')
    .replace('.pragma library', '');
  return new Function(`${source}; return { pictureWords, PICTURE_CHOICES };`)();
}

test('the page says what it gets, and why, with the words of the app', () => {
  const app = appWords();
  assert.deepEqual(app.PICTURE_CHOICES, PICTURE_CHOICES);
  const reasons = P.PICTURE_REASONS;
  let compared = 0;
  for (const choice of ['auto', 'original', 'smaller']) {
    for (const step of ['original', 'smaller']) {
      for (const target of ['original', 'smaller']) {
        for (const reason of reasons) {
          for (const retryMs of [0, 41000, 245000]) {
            const p = { choice, step, target, reason, offered: true, retryMs, original: ORIGINAL, smaller: SMALLER };
            assert.deepEqual(app.pictureWords(p), pictureWords(p), JSON.stringify(p));
            compared++;
          }
        }
      }
    }
  }
  assert.ok(compared > 200);
  assert.deepEqual(app.pictureWords(null), pictureWords(null));
});

test('what a guest is told', () => {
  const base = { choice: 'auto', step: 'smaller', target: 'smaller', reason: 'behind', offered: true, retryMs: 41000, original: ORIGINAL, smaller: SMALLER };
  let w = pictureWords(base);
  assert.equal(w.badge, 'Smaller picture');
  assert.equal(w.line, 'Smaller picture, 1280×720 · Auto: your connection could not keep up with the original. The original is tried again in 41 s.');
  w = pictureWords({ ...base, retryMs: 245000 });
  assert.match(w.line, /tried again in 4 min\.$/);
  w = pictureWords({ ...base, step: 'original', target: 'original', reason: 'smooth' });
  assert.equal(w.line, 'Original picture, 1920×1080 · Auto: your connection carries the original.');
  w = pictureWords({ ...base, step: 'original', target: 'smaller' });
  assert.equal(w.line, 'Original picture, 1920×1080 · Switching to the smaller picture…');
  w = pictureWords({ ...base, choice: 'smaller', step: 'original', target: 'original', reason: 'notOffered', offered: false });
  assert.equal(w.line, 'Original picture, 1920×1080 · The host offers only the original.');
  assert.equal(w.offered, false);
  w = pictureWords({ ...base, choice: 'smaller', reason: 'chosen' });
  assert.equal(w.line, 'Smaller picture, 1280×720 · As you chose.');
});
