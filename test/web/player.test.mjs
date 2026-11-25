// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// How the browser page's player (VideoPlayer in web/js/video.js) puts a decoded
// frame onto its canvas, without a browser: a canvas that records what is done to
// it, and frames that only have a size.
//
// A friend on Windows saw only the top left two thirds of the picture, enlarged,
// whatever Fit, Zoom, Stretch or full screen said: the canvas was shown at the
// page's starting 1280x720 while the picture was drawn at 1920x1080. The canvas
// had been given the low-latency hint ("desynchronized") at that starting size.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { VideoPlayer } from '../../web/js/video.js';

/** A canvas as the page has it (index.html: 1280x720), recording its context and drawings. */
function fakeCanvas() {
  const canvas = {
    width: 1280,
    height: 720,
    contexts: [],
    drawings: [],
    getContext(kind, options) {
      canvas.contexts.push({ kind, options: { ...options }, width: canvas.width, height: canvas.height });
      if (!canvas.ctx) {
        canvas.ctx = {
          drawImage(image, x, y, w, h) {
            canvas.drawings.push({ image, x, y, w, h, canvasWidth: canvas.width, canvasHeight: canvas.height });
          },
        };
      }
      return canvas.ctx;
    },
  };
  return canvas;
}

function fakeFrame(width, height) {
  return { displayWidth: width, displayHeight: height, closed: false, close() { this.closed = true; } };
}

function player(canvas, sizes) {
  return new VideoPlayer(canvas, {
    onNeedKeyframe: () => {},
    onSize: (w, h) => sizes.push([w, h]),
    onError: () => {},
  });
}

// The player asks for the next refresh of the screen; here the test draws by hand
globalThis.requestAnimationFrame = () => 1;
globalThis.cancelAnimationFrame = () => {};

test('the canvas has the picture\'s size before it gets its context, and no low-latency hint', () => {
  const canvas = fakeCanvas();
  const sizes = [];
  const p = player(canvas, sizes);
  assert.equal(canvas.contexts.length, 0, 'no context before the first frame');

  const frame = fakeFrame(1920, 1080);
  p.onFrame(frame);
  p.draw();

  assert.equal(canvas.contexts.length, 1);
  const made = canvas.contexts[0];
  assert.equal(made.kind, '2d');
  assert.equal(made.width, 1920);
  assert.equal(made.height, 1080);
  assert.ok(!made.options.desynchronized, 'without "desynchronized"');
  assert.equal(made.options.alpha, false);

  assert.deepEqual(sizes, [[1920, 1080]]);
  assert.equal(canvas.drawings.length, 1);
  const d = canvas.drawings[0];
  assert.equal(d.image, frame);
  assert.deepEqual([d.x, d.y, d.w, d.h], [0, 0, 1920, 1080]);
  assert.deepEqual([d.canvasWidth, d.canvasHeight], [1920, 1080]);
  assert.ok(frame.closed, 'a shown frame is let go');
});

test('another size later: the canvas follows, the whole picture is drawn', () => {
  const canvas = fakeCanvas();
  const sizes = [];
  const p = player(canvas, sizes);
  p.onFrame(fakeFrame(1920, 1080));
  p.draw();
  p.onFrame(fakeFrame(1280, 720));
  p.draw();

  assert.deepEqual(sizes, [[1920, 1080], [1280, 720]]);
  const last = canvas.drawings[canvas.drawings.length - 1];
  assert.deepEqual([last.w, last.h, last.canvasWidth, last.canvasHeight], [1280, 720, 1280, 720]);
});

test('a frame of the canvas\'s own size draws without resizing', () => {
  const canvas = fakeCanvas();
  const sizes = [];
  const p = player(canvas, sizes);
  p.onFrame(fakeFrame(1280, 720));
  p.draw();
  assert.deepEqual(sizes, []);
  assert.equal(canvas.contexts.length, 1);
  assert.ok(!canvas.contexts[0].options.desynchronized);
  assert.deepEqual([canvas.drawings[0].w, canvas.drawings[0].h], [1280, 720]);
});
