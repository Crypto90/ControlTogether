// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips on the page (web/js/clip/) against the app's own code (coplay/src/clip.cpp): what it wrote into
// clip-vectors.json the page has to make alike, byte for byte: the kept clip's file, its sound, the MP4.
// Run with: node --test test/web/

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';

import * as C from '../../web/js/clip/core.js';
import { Mp4Writer, nalUnits } from '../../web/js/clip/mp4.js';

const vectors = JSON.parse(readFileSync(new URL('./clip-vectors.json', import.meta.url)));
const unhex = (s) => Uint8Array.from(s.match(/../g) || [], (h) => parseInt(h, 16));
const hex = (b) => Array.from(b, (v) => v.toString(16).padStart(2, '0')).join('');
const fnv = (values) => values.reduce((sum, v) => Math.imul(sum ^ v, 16777619) >>> 0, 2166136261);

function joined(parts) {
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) {
    out.set(p, at);
    at += p.length;
  }
  return out;
}

const PEOPLE = [{ slot: 1, name: 'Nova' }, { slot: 0, name: 'Jörg', self: true }, { slot: 2, name: 'Leo', leftOut: true }];

function fed() {
  const b = new C.ClipBuffer({ seconds: 2 });
  b.setOn(true);
  const tone = (frames, value) => new Float32Array(frames).fill(value / 32768);
  for (const [what, ms, ...more] of vectors.feed) {
    if (what === 'people') b.addPeople(PEOPLE, ms);
    else if (what === 'face') b.addOwn(C.PIECE.Face, more[0], unhex(more[1]), ms);
    else if (what === 'skin') b.addOwn(C.PIECE.Skin, more[0], unhex(more[1]), ms);
    else if (what === 'style') b.addOwn(C.PIECE.Style, more[0], new TextEncoder().encode(JSON.stringify({ shape: more[1], colour: more[2], own: more[3], plate: more[4] })), ms);
    else if (what === 'pad') b.addPad(more[0], { buttons: more[1], l2: more[2], r2: 0, lx: more[3], ly: 0, rx: 0, ry: more[4] }, ms);
    else if (what === 'emote') b.addEvent(C.PIECE.Emote, more[0], { pack: more[1], index: more[2], id: more[3] }, ms);
    else if (what === 'entrance') b.addEvent(C.PIECE.Entrance, more[0], { entrance: more[1], name: more[2], seed: more[3] }, ms);
    else if (what === 'config') b.addConfig(0, unhex(more[0]), ms);
    else if (what === 'video') b.addVideo(0, more[0], unhex(more[1]), ms);
    else if (what === 'cam') b.addCam(more[0], unhex(more[1]), ms);
    else if (what === 'talk') b.addTalk(more[0], ms);
    else if (what === 'game') b.addAudio(C.CLIP_GAME, [tone(2400, more[0]), tone(2400, more[0])], ms);
    else if (what === 'voice') b.addAudio(C.CLIP_VOICE + more[0], [tone(2400, more[1])], ms);
  }
  return b;
}

test('a kept clip is the same file as the app\'s, and reads back', () => {
  const clip = fed().take('Hollow Crown', 1790000000123, 5000);
  const v = vectors.clip;
  assert.deepEqual([clip.startMs, clip.endMs, clip.pieces.length], [v.start, v.end, v.pieces]);
  const file = joined(clip.write());
  assert.equal(file.length, v.size);
  assert.equal(hex(file.subarray(0, 200)), v.head);
  assert.equal(fnv(file), v.fnv);
  const back = C.Clip.read(file);
  assert.deepEqual([back.game, back.madeMs, back.startMs, back.endMs], ['Hollow Crown', 1790000000123, v.start, v.end]);
  assert.deepEqual(back.people().map((p) => p.name), ['Jörg', 'Nova', 'Leo']);
  assert.deepEqual(back.cams(), [1], 'Leo asked to be left out');
  // What was pressed before the clip begins still holds then; an emote from before is over, one in it is there
  const pads = back.pieces.filter((p) => p.kind === C.PIECE.Pad);
  assert.equal(pads[0].ms, back.startMs);
  assert.ok(pads.length > 30 && C.readPad(pads[5].data).length === 7);
  assert.deepEqual(back.pieces.filter((p) => p.kind === C.PIECE.Emote).map((p) => C.readJson(p.data)), [{ pack: 'free', index: 2, id: 50 }]);
  assert.deepEqual(back.pieces.filter((p) => p.kind === C.PIECE.Entrance).map((p) => C.readJson(p.data).name), ['Le"o\\ Jörg\n']);
  assert.deepEqual(C.readJson(back.pieces.find((p) => p.kind === C.PIECE.Style).data), { shape: 'ds4', colour: 'PS5 (black)', own: 'PS4 (gold)', plate: 'galaxy' });
  for (const cut of [0, 5, 20, 40, file.length >> 1, file.length - 1]) assert.throws(() => C.Clip.read(file.subarray(0, cut)));
});

test('its sound is the app\'s, sample for sample', () => {
  const clip = fed().take('', 0, 5000);
  for (const v of vectors.sound) {
    const samples = Int16Array.from({ length: 9600 }, (_, i) => (i % 2 ? 3000 : -2500));
    const more = v.more ? { silent: [1], extra: [{ ms: clip.startMs - 40, gain: 55, samples }, { ms: clip.startMs + 700, gain: 120, samples }] } : {};
    const mix = C.mixClip(clip, clip.startMs, clip.endMs, { game: v.game, voice: v.voice, ...more });
    assert.equal(mix.length, v.samples);
    assert.deepEqual(v.some.map((_, i) => mix[i * 9601]), v.some);
    assert.equal(fnv(Array.from(mix, (x) => x & 0xffff)), v.fnv);
  }
});

test('the MP4 is the app\'s, byte for byte', () => {
  const picture = (key, mark, size) => {
    const out = key ? [0, 0, 0, 1, 0x67, 0x64, 0, 0x28, 0xac, 0, 0, 0, 1, 0x68, 0xee, 0x3c, 0x80] : [];
    out.push(0, 0, 0, 1, key ? 0x65 : 0x41, mark);
    for (let i = 0; i < size; i++) out.push(((mark * 7 + i * 13) & 255) | 2);
    return Uint8Array.from(out);
  };
  const w = new Mp4Writer();
  assert.equal(w.finish(1000), null);
  w.setVideo(1080, 1920);
  w.setAudio('aac', 48000, 2, Uint8Array.of(0x11, 0x90), 1024);
  for (let i = 0; i < 40; i++) {
    const us = Math.trunc(i * 1000000 / 30) + (i > 20 ? 700000 : 0);
    assert.equal(w.addVideo(picture(i % 20 === 0, i, 5 + i % 4), us + (i % 3 === 1 ? 33333 : 0), us, i % 20 === 0), true);
  }
  for (let i = 0; i < 97; i++) w.addAudio(new Uint8Array(3 + i % 4).fill(i + 1));
  assert.equal(hex(w.finish(2100000)), vectors.mp4);
  assert.deepEqual(nalUnits(Uint8Array.of(0, 0, 1, 5, 6, 0, 0, 0, 1, 7, 0, 0)), [[3, 2], [9, 1]]);
  assert.deepEqual(nalUnits(new Uint8Array(0)), []);
});

test('off it keeps nothing; a long stretch without a key frame grows only to its limit', () => {
  const b = new C.ClipBuffer({ maxBytes: 1000 });
  b.addVideo(0, true, new Uint8Array(10), 0);
  assert.equal(b.take('', 0, 100), null);
  b.setOn(true);
  b.addVideo(0, false, new Uint8Array(10), 0);
  assert.equal(b.ready(100), 0);
  b.addVideo(0, true, new Uint8Array(10), 100);
  for (let ms = 120; ms < 40100; ms += 500) b.addVideo(0, false, new Uint8Array(10), ms);
  assert.equal(b.ready(40100), 30000);
  assert.equal(b.take('', 0, 40100).length, 30000);
  b.addVideo(0, false, new Uint8Array(400), 40200);
  assert.equal(b.ready(40200), 0);
  b.setOn(false);
  assert.equal(b.bytes(), 0);
});

test('an MP4 takes the first picture\'s own parameter sets, and no filler', () => {
  const nal = (...bytes) => [0, 0, 0, 1, ...bytes];
  const file = new Mp4Writer();
  file.setVideo(1920, 1080, Uint8Array.of(0x67, 0x64, 0, 0x2a, 0xaa), Uint8Array.of(0x68, 0xbb));
  assert.ok(file.addVideo(Uint8Array.from([...nal(0x67, 0x64, 0, 0x2a, 0xcc), ...nal(0x68, 0xdd), ...nal(0x65, 1, 2), ...nal(0x0c, 0xff, 0xff, 0x80)]), 0, 0, true));
  const made = Buffer.from(file.finish(16667));
  assert.ok(made.includes(Buffer.from([0x67, 0x64, 0, 0x2a, 0xcc])) && made.includes(Buffer.from([0x68, 0xdd])));
  assert.ok(!made.includes(Buffer.from([0x67, 0x64, 0, 0x2a, 0xaa])) && !made.includes(Buffer.from([0x0c, 0xff, 0xff])));
});

test('pictures an encoder reordered are shown at their own time, as clip.cpp writes it', () => {
  const file = new Mp4Writer();
  file.setVideo(1280, 720);
  const shown = [0, 3, 1, 2, 6, 4, 5];
  shown.forEach((at, i) => file.addVideo(Uint8Array.from([...(i ? [] : [0, 0, 0, 1, 0x67, 0x64, 0, 0x2a, 0xaa, 0, 0, 0, 1, 0x68, 0xbb]), 0, 0, 0, 1, i ? 0x41 : 0x65, i, 9]), at * 100000, i * 100000, !i));
  const made = Buffer.from(file.finish(700000));
  const runs = (type) => {
    const at = made.indexOf(type) + 4;
    const out = [];
    for (let r = 0; r < made.readUInt32BE(at + 4); r++) for (let n = made.readUInt32BE(at + 8 + r * 8); n; n--) out.push(made.readUInt32BE(at + 12 + r * 8));
    return out;
  };
  const begins = made.readUInt32BE(made.indexOf('elst') + 16);
  let decoded = 0;
  const steps = runs('stts');
  assert.deepEqual(runs('ctts').map((offset, i) => {
    const at = decoded + offset - begins;
    decoded += steps[i];
    return at / 9000;
  }), shown);
});
