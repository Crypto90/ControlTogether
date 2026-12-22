// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The host makes a new invite while somebody is in from a web browser: the page is handed its key
// (web/js/session.js, NewKey of coplay/protocol.h) and goes by it from then on, also in the list of
// sessions joined before. The bytes are those of coplay/test/tests.cpp, new_key_round_trip.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { base64UrlEncode, hex } from '../../web/js/bytes.js';
import { DEFAULT_MEET_URL } from '../../web/js/servers.js';
import { parseInvite } from '../../web/js/meet.js';
import * as P from '../../web/js/proto.js';
import { addJoined, keyOf, replaceKey, withNewKey } from '../../web/js/recent.js';
import { Session } from '../../web/js/session.js';

const SECRET = Uint8Array.from({ length: 16 }, (_, i) => i);
const frame = (number, secret) => new Uint8Array([P.PT.NewKey, 0, 0, number >> 8, number & 0xff, ...secret]);

test('the packet as the host writes it', () => {
  const payload = frame(3, SECRET).subarray(1);
  assert.equal(hex(payload), '00000003000102030405060708090a0b0c0d0e0f');
  const k = P.readNewKey(payload);
  assert.equal(k.number, 3);
  assert.deepEqual(k.secret, SECRET);
  // More than this version knows is read past; a short one and one without a number are none
  assert.equal(P.readNewKey(new Uint8Array([...payload, 7])).number, 3);
  assert.equal(P.readNewKey(payload.subarray(0, 19)), null);
  assert.equal(P.readNewKey(new Uint8Array(20)), null);
});

test('a session takes a new key once, says so each time, and never goes back to an older one', () => {
  const taken = [];
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16) }, { onNewKey: (secret) => taken.push(hex(secret)) });
  s.send = (bytes) => sent.push(hex(bytes));
  const newer = SECRET.map((v) => v + 1);
  for (const f of [frame(1, SECRET), frame(1, SECRET), frame(2, newer), frame(1, SECRET), frame(2, newer).subarray(0, 9)]) s.onMessage(f);
  assert.deepEqual(taken, [hex(SECRET), hex(newer)]);
  assert.deepEqual(sent, ['3e00000001', '3e00000001', '3e00000002', '3e00000001']);
});

test('an invite keeps everything but its key', () => {
  const before = base64UrlEncode(new Uint8Array(16).fill(9));
  const after = base64UrlEncode(SECRET);
  for (const [text, want] of [
    [`https://play.example/#${before}?n=Ana&c=ps5&meet=meet.example.org/m.php`, `https://play.example/#${after}?n=Ana&c=ps5&meet=meet.example.org/m.php`],
    [`psrpt://203.0.113.7:9410/${before}`, `psrpt://203.0.113.7:9410/${after}`],
    [before, after],
  ]) assert.equal(withNewKey(text, SECRET), want);
  // Written another way (the last letter has bits to spare): the key and the meeting point stay
  const odd = `#${before.slice(0, -1)}${String.fromCharCode(before.charCodeAt(before.length - 1) + 1)}`;
  assert.equal(keyOf(odd), before);
  assert.equal(withNewKey(odd, SECRET), `#${after}?meet=${DEFAULT_MEET_URL}`);
  assert.deepEqual(parseInvite(withNewKey(odd, SECRET)).secret, SECRET);
  assert.equal(withNewKey('https://example.org/', SECRET), '');
});

test('the list of sessions joined before goes by the new key, in the same place', () => {
  const key = (n) => base64UrlEncode(new Uint8Array(16).fill(n));
  let list = addJoined([], `#${key(1)}`, 'Ana', 'ps5', { title: 'Late night', game: 'Racing', cover: '' }, 1000);
  list = addJoined(list, `#${key(2)}`, 'Ben', 'pc', null, 2000);
  const now = replaceKey(list, key(1), SECRET);
  assert.deepEqual(now.map((e) => [e.host, e.key]), [['Ben', key(2)], ['Ana', base64UrlEncode(SECRET)]]);
  assert.equal(now[1].invite, `#${base64UrlEncode(SECRET)}`);
  assert.equal(now[1].title, 'Late night');
  assert.equal(replaceKey(list, key(5), SECRET), list);
});
