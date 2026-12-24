// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures arrive and the page cannot show them: the parameter sets of a switch got lost, or the one
// request for a key frame did. Session (web/js/session.js) asks the host until a key frame is here;
// without a browser and with a clock the test turns.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

import * as P from '../../web/js/proto.js';
import { Writer } from '../../web/js/bytes.js';
import { Session } from '../../web/js/session.js';

let clock = 1000;
performance.now = () => clock;

const SMALLER = (1 << 30) >>> 0;
const H264 = new Uint8Array([0, 0, 0, 1, 0x67, 0x64, 0, 0x20, 0, 0, 0, 1, 0x68, 0xee]);

// ------------------------------------------------------------------ the session

function guest() {
  const frames = [];
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) },
    { onVideoFrame: (f) => frames.push(f) });
  s.connected = true;
  s.welcome = { slot: 1 };
  s.lastRxMs = clock;
  s.dc = { readyState: 'open', send: (b) => sent.push(b[0]) };
  const g = { s, frames, asked: () => sent.filter((t) => t === P.PT.KeyframeRequest).length };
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
