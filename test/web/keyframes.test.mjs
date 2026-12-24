// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures arrive and the page cannot show them: the parameter sets of a switch got lost, the one
// request for a key frame did, the decoder fell behind, fails, or gives nothing back without a word.
// Session (web/js/session.js) asks the host until a key frame is here, VideoPlayer (web/js/video.js)
// looks after its decoder; both without a browser and with a clock the test turns.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

import * as P from '../../web/js/proto.js';
import { Writer } from '../../web/js/bytes.js';
import { Session } from '../../web/js/session.js';
import { VideoPlayer } from '../../web/js/video.js';

let clock = 1000;
performance.now = () => clock;
console.warn = () => {};
globalThis.requestAnimationFrame = () => 1;
globalThis.cancelAnimationFrame = () => {};

const SMALLER = (1 << 30) >>> 0;
const H264 = new Uint8Array([0, 0, 0, 1, 0x67, 0x64, 0, 0x20, 0, 0, 0, 1, 0x68, 0xee]);
const H265 = new Uint8Array([0, 0, 0, 1, 0x40, 0x01, 0x0c, 0, 0, 0, 1, 0x42, 0x01, 0x01, 0x01, 0x60, 0, 0, 0x03, 0, 0x90, 0, 0, 0x03, 0, 0, 0x03, 0, 0x78, 0xa0]);

// ------------------------------------------------------------------ the session

function guest() {
  const frames = [];
  const configs = [];
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) },
    { onVideoFrame: (f) => frames.push(f), onVideoConfig: (sets) => configs.push(sets) });
  s.connected = true;
  s.welcome = { slot: 1 };
  s.lastRxMs = clock;
  s.dc = { readyState: 'open', send: (b) => sent.push(b[0]) };
  const g = { s, frames, configs, asked: () => sent.filter((t) => t === P.PT.KeyframeRequest).length };
  g.config = (id) => s.onMessage(new Uint8Array([P.PT.VideoConfig, id >> 8, id & 255, ...H264]));
  g.frame = (seq, key = false) => {
    const w = new Writer(64);
    w.u8(P.PT.Video);
    w.u32(seq);
    w.u16(0);
    w.u16(1);
    w.u8(key ? P.VIDEO_KEY : 0);
    w.u8(0);
    w.u32(20);
    w.u32(clock);
    w.bytes(new Uint8Array(20));
    s.onMessage(w.done());
  };
  /** Frames from `seq` on, one every 16 ms for `ms`, each followed by the session's own tick; `states` in between. */
  g.play = (seq, ms, state = null) => {
    for (const end = clock + ms; clock < end;) {
      clock += 16;
      g.frame(seq++);
      if (state && (seq & 15) === 0) s.onMessage(state());
      s.tick();
    }
    return seq;
  };
  return g;
}

/** A guest that shows the host's original picture, whose host offers a smaller one. */
function playing() {
  const g = guest();
  g.s.picture = { step: 'original', target: 'original' };
  g.config(1);
  g.frame(1, true);
  g.next = g.play(2, 200);
  assert.equal(g.frames.length, g.next - 1);
  assert.equal(g.asked(), 0);
  return g;
}

/** The host's session state (made by coplay, queue-vectors.cpp) with this VideoConfig id and number. */
const STATE = Uint8Array.from(JSON.parse(fs.readFileSync(new URL('./queue-vectors.json', import.meta.url), 'utf8')).states[0].hex.match(/../g).map((b) => parseInt(b, 16)));
const ID_AT = STATE.findIndex((_, i) => {
  const b = STATE.slice();
  b[i] ^= 0x5a;
  const s = P.readState(b);
  return s && s.videoConfigId === (P.readState(STATE).videoConfigId ^ 0x5a00);
});
function state(id, seq = 1) {
  const b = STATE.slice();
  b.set([0, 0, 0, seq]);
  b.set([id >> 8, id & 255], ID_AT);
  assert.equal(P.readState(b).videoConfigId, id);
  return new Uint8Array([P.PT.State, ...b]);
}

test('a switch whose parameter sets got lost: a key frame is asked for until they are here', () => {
  const g = playing();
  const shown = g.frames.length;
  let seq = g.play(SMALLER + 10, 280);
  assert.equal(g.asked(), 0, 'late ones of the other picture for a moment say nothing');
  seq = g.play(seq, 1700);
  assert.equal(g.asked(), 4, 'then every half second');
  assert.equal(g.frames.length, shown);
  g.config(0x8001);
  g.frame(seq++, true);
  g.play(seq, 1500);
  assert.ok(g.frames.length > shown + 80);
  assert.equal(g.asked(), 4, 'and no more once the picture runs');
});

test('the session states name parameter sets that never came: they come with the next key frame', () => {
  const g = playing();
  // The same state again and again, which says nothing new but them
  let seq = g.play(g.next, 1000, () => state(1));
  assert.equal(g.asked(), 0);
  seq = g.play(seq, 280, () => state(2));
  assert.equal(g.asked(), 0, 'they may be on their way');
  seq = g.play(seq, 700, () => state(2));
  assert.ok(g.asked() >= 1 && g.asked() <= 2, String(g.asked()));
  const asked = g.asked();
  g.config(2);
  g.frame(seq++, true);
  seq = g.play(seq, 1500, () => state(2));
  assert.equal(g.asked(), asked);
  // A state from before the switch that arrives late, and a guest without the picture: neither asks
  g.s.onMessage(state(3, 2));
  g.play(seq, 600, () => state(1, 1));
  assert.equal(g.asked(), asked);
  const off = playing();
  off.s.want = P.WANT_AUDIO;
  off.play(off.next, 1000, () => state(9));
  assert.equal(off.asked(), 0);
});

test('one request may get lost: asked again, after a few tries only now and then', () => {
  const g = playing();
  g.s.requestKeyframe();
  let seq = g.play(g.next, 990);
  assert.equal(g.asked(), 2);
  seq = g.play(seq, 9000);
  assert.ok(g.asked() >= 8 && g.asked() <= 10, String(g.asked()));
  const asked = g.asked();
  g.frame(seq++, true);
  seq = g.play(seq, 3000);
  assert.equal(g.asked(), asked, 'a key frame is here');
  // Far away: not before the answer can be here
  g.s.rttMs = 700;
  g.s.requestKeyframe();
  g.play(seq, 1300);
  assert.equal(g.asked(), asked + 1);
});

test('the picture switched off and on again: the same parameter sets count anew', () => {
  const g = playing();
  const all = g.s.want;
  g.config(1);
  assert.equal(g.configs.length, 1, 'while the picture runs they say nothing new');
  g.s.setWant(all & ~P.WANT_VIDEO);
  g.play(g.next, 500);
  g.s.setWant(all);
  // The host sends them again with a key frame, and for each key frame after it
  g.config(1);
  g.config(1);
  assert.equal(g.configs.length, 2, 'the new player has them, once');
  assert.deepEqual([...g.configs[1]], [...H264]);
  const shown = g.frames.length;
  g.frame(200, true);
  g.play(201, 200);
  assert.ok(g.frames.length > shown + 10);
});

// ------------------------------------------------------------------ the decoder

/** The browser's decoder: `works` says for a mode ('no-preference', 'prefer-software') what happens to its pictures. */
class FakeDecoder {
  static made = [];
  static works = () => 'yes';
  static supported = () => true;
  static delay = null;
  static async isConfigSupported(c) {
    if (FakeDecoder.delay) await FakeDecoder.delay;
    return { supported: FakeDecoder.supported(c) };
  }
  constructor(o) {
    this.o = o;
    this.state = 'unconfigured';
    this.decodeQueueSize = 0;
    this.types = [];
  }
  configure(c) {
    this.mode = c.hardwareAcceleration;
    this.codec = c.codec;
    this.state = 'configured';
    FakeDecoder.made.push(this);
  }
  decode(chunk) {
    this.types.push(chunk.type);
    const how = FakeDecoder.works(this.mode, chunk);
    if (how === 'fails') this.o.error(new Error('no'));
    else if (how === 'yes') this.o.output({ timestamp: chunk.timestamp, displayWidth: 1280, displayHeight: 720, close() {} });
  }
  close() {
    this.state = 'closed';
  }
}
globalThis.VideoDecoder = FakeDecoder;
globalThis.EncodedVideoChunk = class {
  constructor(o) {
    Object.assign(this, o);
  }
};

const settled = () => new Promise((r) => setImmediate(r));

/** A player, and a host that answers each request with a key frame two pictures later. */
function watching() {
  FakeDecoder.made = [];
  FakeDecoder.works = () => 'yes';
  FakeDecoder.supported = () => true;
  FakeDecoder.delay = null;
  const w = { asked: [], errors: [], key: 0 };
  w.p = new VideoPlayer({ width: 1280, height: 720 }, {
    onNeedKeyframe: () => {
      w.asked.push(clock);
      w.key = 2;
    },
    onSize: () => {},
    onError: (text) => w.errors.push(text),
  });
  w.push = (key = false) => w.p.push({ key, data: new Uint8Array(8), captureMs: 0 });
  w.play = async (ms) => {
    for (const end = clock + ms; clock < end;) {
      clock += 16;
      w.push(w.key > 0 && --w.key === 0);
      await settled();
    }
  };
  return w;
}

test('the key frame that comes while the browser is asked about the parameter sets is not lost', async () => {
  const w = watching();
  let say;
  FakeDecoder.delay = new Promise((r) => (say = r));
  const ready = w.p.setConfig(H264);
  w.push(); // of the picture before
  w.push(true);
  w.push();
  w.push();
  say();
  assert.equal(await ready, true);
  assert.deepEqual(FakeDecoder.made[0].types, ['key', 'delta', 'delta']);
  assert.deepEqual(w.asked, []);
  // More than is kept: another key frame
  FakeDecoder.delay = new Promise((r) => (say = r));
  const again = w.p.setConfig(H264);
  w.push(true);
  for (let i = 0; i < 20; i++) w.push();
  say();
  await again;
  assert.equal(FakeDecoder.made[1].types.length, 0);
  assert.equal(w.asked.length, 1);
  // Two at once: the later one counts, and only that one has a decoder
  FakeDecoder.delay = new Promise((r) => (say = r));
  const first = w.p.setConfig(H265);
  const second = w.p.setConfig(H264);
  say();
  assert.deepEqual([await first, await second], [false, true]);
  assert.equal(FakeDecoder.made.length, 3);
  assert.match(FakeDecoder.made[2].codec, /^avc1/);
  // Closed meanwhile: none
  FakeDecoder.delay = new Promise((r) => (say = r));
  const late = w.p.setConfig(H264);
  w.p.close();
  say();
  assert.equal(await late, false);
  assert.equal(FakeDecoder.made.length, 3);
  assert.deepEqual(w.errors, []);
});

test('a decoder that keeps failing: three tries, then the software one, then the page says so', async () => {
  const timeouts = [];
  const realTimeout = globalThis.setTimeout;
  globalThis.setTimeout = (f, ms) => timeouts.push({ f, at: clock + ms });
  try {
    const w = watching();
    const play = async (ms) => {
      for (const end = clock + ms; clock < end;) {
        await w.play(16);
        for (const t of timeouts.splice(0)) (t.at <= clock ? t.f() : timeouts.push(t));
        await settled();
      }
    };
    FakeDecoder.works = () => 'fails';
    await w.p.setConfig(H265);
    w.key = 1;
    const start = clock;
    await play(10000);
    assert.deepEqual(FakeDecoder.made.map((d) => d.mode), ['no-preference', 'no-preference', 'no-preference',
      'prefer-software', 'prefer-software', 'prefer-software']);
    assert.equal(w.asked.length, 5);
    assert.ok(w.asked[4] - start < 3000, 'within a few seconds');
    assert.equal(w.errors.length, 1);
    assert.match(w.errors[0], /keeps failing/);
    assert.equal(w.p.unsupported, '');

    // The smaller picture, H.264: the browser's own choice again, and it plays
    FakeDecoder.works = () => 'yes';
    await w.p.setConfig(H264);
    w.key = 1;
    await play(1000);
    assert.equal(FakeDecoder.made[6].mode, 'no-preference');
    assert.ok(w.p.stats.decoded > 50);

    // The software one plays what the other cannot: it stays
    const s = watching();
    FakeDecoder.works = (mode) => (mode === 'prefer-software' ? 'yes' : 'fails');
    await s.p.setConfig(H265);
    s.key = 1;
    for (let i = 0; i < 200; i++) {
      await s.play(16);
      for (const t of timeouts.splice(0)) (t.at <= clock ? t.f() : timeouts.push(t));
    }
    assert.equal(FakeDecoder.made.length, 4);
    assert.ok(s.p.stats.decoded > 50);
    await s.p.setConfig(H265);
    assert.equal(FakeDecoder.made[4].mode, 'prefer-software');
    assert.deepEqual(s.errors, []);

    // A failure now and then in a long session adds up to nothing
    const l = watching();
    let n = 0;
    FakeDecoder.works = () => (++n % 400 ? 'yes' : 'fails');
    await l.p.setConfig(H264);
    l.key = 1;
    for (let i = 0; i < 60; i++) {
      await l.play(6600);
      for (const t of timeouts.splice(0)) t.f();
    }
    assert.ok(l.p.stats.errors > 50);
    assert.ok(FakeDecoder.made.every((d) => d.mode === 'no-preference'));
    assert.deepEqual(l.errors, []);
  } finally {
    globalThis.setTimeout = realTimeout;
  }
});

test('a decoder that fell behind catches up first, and asks less often each time', async () => {
  const w = watching();
  await w.p.setConfig(H264);
  w.push(true);
  const d = FakeDecoder.made[0];
  d.decodeQueueSize = 9;
  await w.play(300);
  assert.deepEqual(w.asked, [], 'a key frame would only wait behind the others');
  assert.equal(w.p.stats.skipped, 1);
  d.decodeQueueSize = 1;
  await w.play(100);
  assert.equal(w.asked.length, 1);
  assert.ok(d.types.length > 3 && w.p.needKey === false, 'and it goes on');
  // A machine that is too slow: behind again as soon as it goes on
  for (const end = clock + 12000; clock < end;) {
    d.decodeQueueSize = 9;
    await w.play(48);
    d.decodeQueueSize = 0;
    await w.play(48);
  }
  const gaps = w.asked.slice(1).map((at, i) => at - w.asked[i]);
  assert.ok(gaps[0] >= 500 && gaps[1] >= 1000 && gaps.slice(2).every((g) => g >= 2000), gaps.join(' '));
  assert.ok(w.asked.length >= 6);
  // After a good while it is as at first
  await w.play(20000);
  const before = w.asked.length;
  d.decodeQueueSize = 9;
  await w.play(48);
  d.decodeQueueSize = 0;
  await w.play(48);
  assert.equal(w.asked.length, before + 1);
});

test('a decoder that gives nothing back without a word has failed too', async () => {
  const w = watching();
  let dead = false;
  FakeDecoder.works = () => (dead ? 'silent' : 'yes');
  await w.p.setConfig(H264);
  w.key = 1;
  await w.play(500);
  dead = true;
  await w.play(1900);
  assert.equal(FakeDecoder.made.length, 1);
  await w.play(300);
  assert.equal(FakeDecoder.made.length, 2);
  assert.equal(w.asked.length, 1);
  dead = false;
  await w.play(500);
  assert.equal(w.p.stats.errors, 1);
  // A page that slept: the pictures it gets at once say nothing about the decoder
  dead = true;
  await w.play(200);
  clock += 5000;
  for (let i = 0; i < 6; i++) w.push();
  assert.equal(w.p.stats.errors, 1);
});
