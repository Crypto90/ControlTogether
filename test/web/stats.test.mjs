// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's report of how the picture arrives and plays here (StatsUp, for the host's statistics of
// its guests): byte for byte as coplay writes it (stats-vectors.json, made by stats-vectors.cpp with
// coplay's own code), and a guest's session sending one a second while the picture comes.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { Session } = await import(path.join(web, 'session.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'stats-vectors.json'), 'utf8'));

const hex = (b) => Buffer.from(b).toString('hex');

test('the constants are the app\'s', () => {
  assert.equal(P.PT.StatsUp, V.type);
  assert.equal(P.ABILITY_STATS, V.ability);
  assert.equal(P.MAX_REPORT_FRAME_TIMES, V.max_frame_times);
  assert.equal(V.unit_us, 500, 'frame times in halves of a millisecond');
});

test('a report is written as the app writes it', () => {
  const unknown16 = (v) => (v === P.STAT_UNKNOWN16 ? -1 : v / 10);
  const unknown32 = (v) => (v === P.STAT_UNKNOWN32 ? -1 : v);
  for (const v of V.reports) {
    const frame = P.statsFrame({
      fps: unknown16(v.fps_x10),
      shownFps: unknown16(v.shown_fps_x10),
      kbps: unknown32(v.kbps),
      lossPermille: v.loss_permille === P.STAT_UNKNOWN16 ? -1 : v.loss_permille,
      frameTimeMs: unknown16(v.frame_time_x10),
      jitterMs: unknown16(v.jitter_x10),
      decodeMs: unknown16(v.decode_x10),
      framesLost: unknown32(v.frames_lost),
      framesDropped: unknown32(v.frames_dropped),
      frameTimes: v.frame_times,
    });
    assert.equal(frame[0], P.PT.StatsUp);
    assert.equal(hex(frame.subarray(1)), v.hex);
  }
});

test('the hello says the page reports', () => {
  const hello = P.helloFrame({ nonce: new Uint8Array(16), want: 7, controller: 0, name: 'Web', avatar: null,
    media: 0, battery: 0xff, playerId: new Uint8Array(8) });
  // type, version, nonce (16), want, controller, name (str8), avatar (8 + 2), media, battery, player id (8), abilities
  const abilities = hello[2 + 16 + 2 + 1 + 3 + 10 + 2 + 8];
  assert.equal(abilities & P.ABILITY_STATS, P.ABILITY_STATS);
  assert.equal(abilities & P.ABILITY_BIG_ROOMS, P.ABILITY_BIG_ROOMS);
});

test('a too long list keeps the newest frame times, and unknown numbers stay unknown', () => {
  const times = Array.from({ length: P.MAX_REPORT_FRAME_TIMES + 10 }, (_, i) => i % 200);
  const frame = P.statsFrame({ fps: NaN, kbps: undefined, frameTimes: times, lossPermille: 5000 });
  const view = new DataView(frame.buffer, frame.byteOffset, frame.byteLength);
  assert.equal(view.getUint16(2), P.STAT_UNKNOWN16, 'fps');
  assert.equal(view.getUint32(6), P.STAT_UNKNOWN32, 'kbps');
  assert.equal(view.getUint16(10), 1000, 'a loss beyond everything is all of it');
  assert.equal(frame[26], P.MAX_REPORT_FRAME_TIMES);
  assert.equal(frame[27], 10, 'the oldest ten are left out');
  assert.equal(frame.length, 27 + P.MAX_REPORT_FRAME_TIMES);
});

function guest() {
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) }, {});
  s.connected = true;
  s.dc = { readyState: 'open', send: (b) => sent.push(Uint8Array.from(b)) };
  return { s, sent };
}

test('the session reports once a second what arrived, with what the page tells', () => {
  const { s, sent } = guest();
  const reports = () => sent.filter((b) => b[0] === P.PT.StatsUp);
  s.sendStats(1000); // the first second starts
  assert.equal(reports().length, 0);
  // 60 pictures, every 16 or 17 ms, captured exactly that far apart: no jitter
  let at = 1000;
  let capture = 5000;
  for (let i = 0; i < 60; i++) {
    const gap = i % 3 === 2 ? 17 : 16;
    at += gap;
    capture += gap;
    s.noteFrameArrived({ captureMs: capture }, at);
  }
  s.stats.bytes += 2_000_000 / 8; // 2 Mbit
  s.setShownStats(59, 3.25, 2);
  s.sendStats(1500);
  assert.equal(reports().length, 0, 'not before a second');
  s.sendStats(2000);
  assert.equal(reports().length, 1);
  const r = reports()[0];
  const view = new DataView(r.buffer, r.byteOffset, r.byteLength);
  assert.equal(r[1], 1, 'version');
  assert.equal(view.getUint16(2), 600, '60 pictures in the second');
  assert.equal(view.getUint16(4), 590, 'shown, as the page said');
  assert.equal(view.getUint32(6), 2000, 'kbit/s');
  assert.equal(view.getUint16(12), 163, 'frame time 16.3 ms on average (the first has none before it)');
  assert.equal(view.getUint16(14), 0, 'no jitter');
  assert.equal(view.getUint16(16), 33, 'decode 3.25 ms');
  assert.equal(view.getUint32(22), 2, 'dropped, as the page said');
  assert.equal(r[26], 59, 'frame times: one less than pictures');
  assert.deepEqual([...r.subarray(27, 30)], [32, 34, 32], 'in halves of a millisecond');

  // A picture late by 30 ms against its capture time: jitter
  s.noteFrameArrived({ captureMs: capture + 16 }, at + 46);
  s.sendStats(3000);
  const r2 = reports()[1];
  const v2 = new DataView(r2.buffer, r2.byteOffset, r2.byteLength);
  assert.ok(v2.getUint16(14) > 0, 'jitter now');
  assert.equal(v2.getUint16(2), 10, 'one picture in that second');
});
