// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The other players' webcam pictures in a guest's session: only of players whose webcam is on, and
// about twenty a second of each, as in the app (CamRate in coplay/media.h, TEST(cam_rate)).
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { CamRate, Session } = await import(path.join(web, 'session.js'));

const u16 = (v) => [(v >>> 8) & 255, v & 255];
const u32 = (v) => [(v >>> 24) & 255, (v >>> 16) & 255, (v >>> 8) & 255, v & 255];
/** A small webcam picture in one piece. */
const cam = (slot, seq) => new Uint8Array([P.PT.Cam, slot, ...u32(seq), ...u16(0), ...u16(1), ...u32(3), 1, 2, 3]);

function guest() {
  const seen = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8),
    want: P.WANT_VIDEO | P.WANT_CAMS }, { onCamFragment: (c) => seen.push(`${c.slot}/${c.frameSeq}`) });
  s.connected = true;
  s.welcome = { slot: 2 };
  s.dc = { readyState: 'open', send: () => {} };
  return { s, seen };
}

test('only the pictures of players whose webcam is on', () => {
  const { s, seen } = guest();
  s.onMessage(cam(1, 1)); // before the page knows who is here
  s.state = { participants: [{ slot: 0, media: P.MEDIA_CAMERA }, { slot: 1, media: P.MEDIA_VOICE }, { slot: 2, media: 0 }] };
  s.onMessage(cam(1, 2));
  s.onMessage(cam(0, 1));
  s.onMessage(cam(7, 1)); // nobody there
  assert.deepEqual(seen, ['0/1']);
  s.state.participants[1].media |= P.MEDIA_CAMERA;
  s.onMessage(cam(1, 3));
  assert.deepEqual(seen, ['0/1', '1/3']);
});

test('many at once: half a second\'s worth of each player, not more', () => {
  const { s, seen } = guest();
  s.state = { participants: [{ slot: 0, media: P.MEDIA_CAMERA }, { slot: 1, media: P.MEDIA_CAMERA }] };
  for (let seq = 1; seq <= 300; seq++) {
    s.onMessage(cam(0, seq));
    s.onMessage(cam(1, seq));
  }
  const of = (slot) => seen.filter((x) => x.startsWith(`${slot}/`)).length;
  // A machine that takes a while for these lets a few more through
  assert.ok(of(0) >= 10 && of(0) < 60, `${of(0)} of the host's`);
  assert.ok(of(1) >= 10 && of(1) < 60, `${of(1)} of the guest's`);
});

test('about twenty a second, each with all its pieces or with none', () => {
  const rate = new CamRate();
  let taken = 0;
  for (let seq = 1; seq <= 2000; seq++) { // 200 a second for ten seconds
    const now = 5000 + seq * 5;
    const first = rate.accept(seq, now);
    if (first) taken++;
    for (let i = 0; i < 5; i++) assert.equal(rate.accept(seq, now + i), first);
  }
  assert.ok(taken >= 200 && taken <= 211, `${taken} taken`);
  // The apps' fastest, 16 a second: every one, also after a stall that hands over several together
  const steady = new CamRate();
  for (let seq = 1; seq < 200; seq++) {
    const came = seq >= 100 && seq < 107 ? 5000 + 107 * 62 : 5000 + seq * 62;
    assert.ok(steady.accept(seq, came), `picture ${seq}`);
  }
  assert.equal(steady.accept(150, 5000 + 200 * 62), false); // a straggler
  assert.ok(steady.accept(3, 5000 + 200 * 62 + 1100)); // after a second without any the numbers may start over
  assert.equal(steady.accept(1, 5000 + 200 * 62 + 1200), false);
  steady.reset(); // switched off and on again: at once
  assert.ok(steady.accept(1, 5000 + 200 * 62 + 1200));
});
