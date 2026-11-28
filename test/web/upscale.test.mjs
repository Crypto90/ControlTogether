// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Quality → HQ + spatial on the browser page (web/js/upscale.js): how large the picture is made,
// and when the player draws through it rather than the plain way. The shaders themselves need a
// browser with WebGL 2; they were checked in Chrome (a 640x360 picture made 1920x1080, compared
// with the browser's own scaling).
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { MAX_FACTOR, upscaleSize } from '../../web/js/upscale.js';
import { VideoPlayer } from '../../web/js/video.js';

globalThis.requestAnimationFrame = () => 1;
globalThis.cancelAnimationFrame = () => {};

test('made as large as it is shown, within four times and the largest side', () => {
  // 720p on a 1440p screen
  assert.deepEqual(upscaleSize(1280, 720, 2), { width: 2560, height: 1440 });
  // FSR goes up to four times; the page's own scaling does the rest
  assert.deepEqual(upscaleSize(640, 360, 10), { width: 640 * MAX_FACTOR, height: 360 * MAX_FACTOR });
  // 1080p zoomed far in on a 4K screen: no side over 4096
  const big = upscaleSize(1920, 1080, 6);
  assert.equal(big.width, 4096);
  assert.equal(big.height, Math.round(1080 * 4096 / 1920));
  // ... nor over what the graphics chip takes
  assert.deepEqual(upscaleSize(1280, 720, 4, 2048), { width: 2048, height: 1152 });
});

test('shown about as large as it comes, or smaller: drawn as it is', () => {
  assert.equal(upscaleSize(1920, 1080, 1), null);
  assert.equal(upscaleSize(1920, 1080, 1.04), null);
  assert.equal(upscaleSize(1920, 1080, 0.5), null);
  assert.equal(upscaleSize(0, 0, 2), null);
  assert.equal(upscaleSize(1920, 1080, NaN), null);
});

function fakeCanvas() {
  const canvas = {
    width: 1280,
    height: 720,
    hidden: true,
    drawings: [],
    addEventListener() {},
    getContext() {
      return { drawImage: (image, x, y, w, h) => canvas.drawings.push({ image, w, h }) };
    },
  };
  return canvas;
}

function fakeFrame(width, height) {
  return { displayWidth: width, displayHeight: height, closed: false, close() { this.closed = true; } };
}

/** A player whose screen shows the picture `scale` times as large, with a stand-in upscaler. */
function setUp(scale, upscalerWorks = true) {
  const plain = fakeCanvas();
  const sharp = fakeCanvas();
  const p = new VideoPlayer(plain, {
    onNeedKeyframe: () => {},
    onSize: () => {},
    onError: () => {},
    shownScale: () => scale,
  }, sharp);
  const calls = [];
  const upscaler = { maxSide: 4096, draw: (frame, w, h) => { calls.push({ frame, w, h }); return upscalerWorks; } };
  return { p, plain, sharp, calls, upscaler };
}

test('off by default: drawn the plain way however large it is shown', () => {
  const { p, plain, sharp } = setUp(3);
  assert.equal(p.upscaleOn, false);
  p.onFrame(fakeFrame(1280, 720));
  p.draw();
  assert.equal(plain.drawings.length, 1);
  assert.equal(sharp.hidden, true);
});

test('HQ + spatial: larger on its own canvas, the plain canvas keeps the picture\'s size', () => {
  const { p, plain, sharp, calls, upscaler } = setUp(2);
  p.setUpscale(true);
  p.upscaler = upscaler;
  const frame = fakeFrame(1280, 720);
  p.onFrame(frame);
  p.draw();
  assert.deepEqual(calls.map((c) => [c.frame, c.w, c.h]), [[frame, 2560, 1440]]);
  assert.equal(sharp.hidden, false);
  assert.equal(plain.drawings.length, 0);
  assert.deepEqual([plain.width, plain.height], [1280, 720], 'Fit, Zoom and Stretch go by the picture\'s size');
  assert.ok(frame.closed);

  // Off again: its canvas goes at once, the next picture is plain
  p.setUpscale(false);
  assert.equal(sharp.hidden, true);
  p.onFrame(fakeFrame(1280, 720));
  p.draw();
  assert.equal(plain.drawings.length, 1);
  assert.equal(calls.length, 1);
});

test('HQ + spatial where the picture is not shown larger: drawn as it is', () => {
  const { p, plain, sharp, calls, upscaler } = setUp(1);
  p.setUpscale(true);
  p.upscaler = upscaler;
  p.onFrame(fakeFrame(1920, 1080));
  p.draw();
  assert.equal(calls.length, 0);
  assert.equal(plain.drawings.length, 1);
  assert.equal(sharp.hidden, true);
});

test('HQ + spatial that cannot draw (no WebGL 2, context lost): the plain way', () => {
  const { p, plain, sharp, calls, upscaler } = setUp(2, false);
  p.setUpscale(true);
  p.upscaler = upscaler;
  p.onFrame(fakeFrame(1280, 720));
  p.draw();
  assert.equal(calls.length, 1);
  assert.equal(plain.drawings.length, 1);
  assert.equal(sharp.hidden, true);
});

test('without its canvas there is no HQ + spatial', () => {
  const plain = fakeCanvas();
  const p = new VideoPlayer(plain, { onNeedKeyframe: () => {}, onSize: () => {}, onError: () => {}, shownScale: () => 2 });
  p.setUpscale(true);
  assert.equal(p.upscaleOn, false);
  p.onFrame(fakeFrame(1280, 720));
  p.draw();
  assert.equal(plain.drawings.length, 1);
});
