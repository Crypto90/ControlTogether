// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The browser answers late: it asks for the microphone, the webcam or a tab for as long as it
// likes, and the player goes on meanwhile. Whatever comes after it was switched off, or after the
// session was left, is let go again at once; pressing twice opens one device, not two.
// Run: node --test test/web

import assert from 'node:assert/strict';
import test from 'node:test';

/** A device the browser opened: its light is on until every track has been stopped. */
class FakeStream {
  constructor(kind) {
    this.track = { kind, label: kind, readyState: 'live', enabled: true, listeners: [],
      stop() { this.readyState = 'ended'; },
      addEventListener(type, f) { this.listeners.push(f); } };
  }
  getTracks() { return [this.track]; }
  getVideoTracks() { return this.track.kind === 'video' ? [this.track] : []; }
  getAudioTracks() { return this.track.kind === 'audio' ? [this.track] : []; }
  get live() { return this.track.readyState === 'live'; }
}

/** What the browser was asked for, oldest first: allow() or deny() answers. */
let asked = [];
const ask = (kind) => new Promise((resolve, reject) => {
  asked.push({
    allow() {
      const stream = new FakeStream(kind);
      resolve(stream);
      return stream;
    },
    deny() { reject(Object.assign(new Error('no'), { name: 'NotAllowedError' })); },
  });
});

const node = () => ({ connect() {}, disconnect() {}, gain: {}, port: {}, fftSize: 0, getFloatTimeDomainData() {} });
class FakeContext {
  constructor() {
    this.state = 'running';
    this.destination = {};
    this.sources = 0;
  }
  createMediaStreamSource() {
    this.sources++;
    return node();
  }
  createAnalyser() { return node(); }
  createGain() { return node(); }
  close() {
    this.state = 'closed';
    return Promise.resolve();
  }
}

Object.defineProperty(globalThis, 'navigator', { configurable: true, value: { mediaDevices: {
  getUserMedia: (c) => ask(c.video ? 'video' : 'audio'),
  getDisplayMedia: () => ask('audio'),
} } });
let playing = Promise.resolve();
globalThis.document = { createElement: () => ({ getContext: () => ({ drawImage() {} }), play: () => playing }) };
globalThis.window = globalThis;
globalThis.AudioContext = FakeContext;
globalThis.AudioWorkletNode = function AudioWorkletNode() { return node(); };
globalThis.AudioData = class {};
globalThis.MediaStream = class {};
globalThis.AudioEncoder = class {
  constructor() { this.state = 'unconfigured'; }
  configure() { this.state = 'configured'; }
  close() { this.state = 'closed'; }
};

// A device left open keeps its timer: the test then fails instead of waiting for it for ever
for (const name of ['setInterval', 'setTimeout']) {
  const real = globalThis[name];
  globalThis[name] = (...args) => real(...args).unref();
}

const { Camera } = await import('../../web/js/camera.js');
const { Sound } = await import('../../web/js/audio.js');
const { DeviceCheck } = await import('../../web/js/devicecheck.js');
const { OwnMusic } = await import('../../web/js/ownmusic.js');

const settle = () => new Promise((resolve) => setImmediate(resolve));

/** A sound that is ready, as after "Join". */
function readySound() {
  asked = [];
  const sound = new Sound();
  sound.context = new FakeContext();
  return sound;
}

function newCamera() {
  asked = [];
  playing = Promise.resolve();
  return new Camera();
}

test('the webcam pressed twice while the browser asks is one webcam, and off is off', async () => {
  const camera = newCamera();
  const first = camera.start(1);
  assert.ok(camera.starting);
  assert.equal(camera.on, false);
  const second = camera.start(1);
  assert.equal(asked.length, 1);
  const stream = asked[0].allow();
  assert.deepEqual([await first, await second], ['', '']);
  assert.equal(camera.on, true);
  assert.equal(camera.starting, null);
  camera.stop();
  assert.equal(stream.live, false);
  assert.equal(camera.on, false);
});

test('a webcam that comes after it was switched off is let go again', async () => {
  const camera = newCamera();
  const start = camera.start(1);
  camera.stop();
  assert.equal(camera.starting, null);
  const stream = asked[0].allow();
  assert.equal(await start, '');
  assert.equal(stream.live, false);
  assert.equal(camera.on, false);
  assert.equal(camera.timer, 0);
});

test('off and on again while the browser asks: only the second webcam stays, whichever comes first', async () => {
  for (const order of [[0, 1], [1, 0]]) {
    const camera = newCamera();
    camera.start(1);
    camera.stop();
    camera.start(1);
    const streams = [];
    for (const i of order) {
      streams[i] = asked[i].allow();
      await settle();
    }
    assert.equal(streams[0].live, false);
    assert.equal(streams[1].live, true);
    assert.equal(camera.stream, streams[1]);
    camera.stop();
    assert.equal(streams[1].live, false);
  }
});

test('a late "no" to a webcam that is not wanted any more takes nothing from the next one', async () => {
  const camera = newCamera();
  const first = camera.start(1);
  camera.stop();
  const second = camera.start(1);
  const stream = asked[1].allow();
  assert.equal(await second, '');
  asked[0].deny();
  assert.equal(await first, '');
  assert.equal(camera.stream, stream);
  camera.stop();
  // Asked again after a "no", it asks the browser again
  const third = camera.start(1);
  asked[2].deny();
  assert.match(await third, /not allowed/);
  assert.equal(camera.starting, null);
  camera.start(1);
  assert.equal(asked.length, 4);
  camera.stop();
});

test('a webcam switched off before its picture plays sends none', async () => {
  const camera = newCamera();
  let play;
  playing = new Promise((resolve) => { play = resolve; });
  const start = camera.start(1);
  const stream = asked[0].allow();
  await settle();
  assert.equal(camera.on, true);
  camera.stop();
  play();
  assert.equal(await start, '');
  assert.equal(stream.live, false);
  assert.equal(camera.timer, 0);
});

test('a microphone that comes after the voice chat was left hears nobody', async () => {
  const sound = readySound();
  const start = sound.startMic();
  assert.ok(sound.micStarting);
  sound.stopMic();
  assert.equal(sound.micStarting, null);
  const stream = asked[0].allow();
  assert.equal(await start, '');
  assert.equal(stream.live, false);
  assert.equal(sound.micOn, false);
  assert.equal(sound.encoder, null);
  assert.equal(sound.context.sources, 0);
});

test('the microphone asked for twice is one microphone', async () => {
  const sound = readySound();
  const both = [sound.startMic(), sound.startMic()];
  assert.equal(asked.length, 1);
  const stream = asked[0].allow();
  assert.deepEqual(await Promise.all(both), ['', '']);
  assert.equal(sound.context.sources, 1);
  assert.equal(await sound.startMic(), '');
  assert.equal(asked.length, 1);
  sound.stopMic();
  assert.equal(stream.live, false);
});

test('left and joined again while the browser asks: only the second microphone stays', async () => {
  for (const order of [[0, 1], [1, 0]]) {
    const sound = readySound();
    sound.startMic();
    sound.stopMic();
    sound.startMic();
    const streams = [];
    for (const i of order) {
      streams[i] = asked[i].allow();
      await settle();
    }
    assert.equal(streams[0].live, false);
    assert.equal(streams[1].live, true);
    assert.equal(sound.micStream, streams[1]);
    assert.equal(sound.context.sources, 1);
    sound.stopMic();
    assert.equal(streams[1].live, false);
  }
});

test('the microphone test, stopped and started again while the browser asks, listens to one', async () => {
  asked = [];
  const check = new DeviceCheck();
  const first = check.startMic();
  check.stopMic();
  const second = check.startMic();
  const streams = [asked[0].allow(), asked[1].allow()];
  await Promise.all([first, second]);
  assert.equal(streams[0].live, false);
  assert.equal(streams[1].live, true);
  check.stopMic();
  assert.equal(streams[1].live, false);
});

test('a tab chosen after the session was left is not shared', async () => {
  const sound = readySound();
  const now = [];
  const music = new OwnMusic(sound, { onFrame() {}, onNow: (n) => now.push(n.kind), onEnd() {} });
  const share = music.shareTab();
  music.stop();
  const stream = asked[0].allow();
  assert.equal(await share, '');
  assert.equal(stream.live, false);
  assert.equal(music.on, false);
  assert.deepEqual(now, [0]);
});
