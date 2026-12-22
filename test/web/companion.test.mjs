// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's side in the browser (web/js/companion/): its messages, as coplay/src/companion.cpp takes and makes them.

import test from 'node:test';
import assert from 'node:assert/strict';
import { CompanionLink, Joiner, hello, parseLink, pieces } from '../../web/js/companion/link.js';

test('a message goes in pieces the channel carries, and comes back whole', () => {
  for (const text of ['', 'x', 'ü'.repeat(4000), 'y'.repeat(1100), 'z'.repeat(1101)]) {
    const parts = pieces(text);
    assert.equal(parts[0][0] & 1, 1);
    assert.equal(parts.at(-1)[0] & 2, 2);
    assert.ok(parts.every((p) => p.length <= 1101));
    const joiner = new Joiner();
    joiner.take(new Uint8Array([1, 65])); // one that never ended is forgotten
    const got = parts.map((p) => joiner.take(p));
    assert.equal(got.pop(), text);
    assert.ok(got.every((g) => g === null));
  }
  assert.equal(new Joiner().take(new Uint8Array([2, 65])), null);
});

test('the first message says who it is, a line each', () => {
  assert.equal(hello({ code: 'abc', name: 'Nico\'s\ntablet', kind: 'tablet' }), 'hello\n1\ncode\nabc\nNico\'s tablet\ntablet');
  assert.equal(hello({ token: 't', code: 'abc', name: '', kind: 'phone' }), 'hello\n1\ntoken\nt\nCompanion\nphone');
});

test('the link of the QR code', () => {
  const key = 'yIn_mSg6XiIh29W7uS5Cnw';
  const link = parseLink(`#${key}?p=CODE-1_2&meet=example.org/meet.php&stun=off`);
  assert.equal(Buffer.from(link.secret).toString('base64url'), key);
  assert.equal(link.code, 'CODE-1_2');
  assert.equal(link.meetUrl, 'https://example.org/meet.php');
  assert.equal(link.stun, 'off');
  assert.equal(parseLink(key).code, '');
  assert.equal(parseLink('#short?p=x'), null);
  assert.equal(parseLink(''), null);
});

test('the answers of the app, and what is tried again', (t) => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  const seen = [];
  const link = new CompanionLink({ code: 'c' }, {
    state: (name, detail) => seen.push(detail ? `${name} ${detail}` : name),
    welcome: (w) => seen.push(w),
    message: (m) => seen.push(m),
  });
  let connects = 0;
  link.connect = () => { connects++; };
  link.start();
  link.take('wait');
  link.take('ok\nid1\ntok\nstream');
  link.take('{"a":1}');
  assert.deepEqual(seen, ['waiting', { id: 'id1', token: 'tok', rights: 'stream' }, 'open', '{"a":1}']);
  // Lost: again by itself, sooner when the page comes to the front
  seen.length = 0;
  link.again();
  assert.deepEqual(seen, ['lost']);
  t.mock.timers.tick(499);
  assert.equal(connects, 1);
  t.mock.timers.tick(1);
  assert.equal(connects, 2);
  link.again();
  link.hurry();
  assert.equal(connects, 3);
  t.mock.timers.tick(60000);
  assert.equal(connects, 3);
  // Forgotten at the app: the end
  link.take('ok\nid1\ntok\nlook');
  seen.length = 0;
  link.take('no\ntoken');
  assert.deepEqual(seen, ['refused token']);
  t.mock.timers.tick(60000);
  assert.equal(connects, 3);
  // A new device whose code does not count has nothing to try again with
  const other = new CompanionLink({ code: 'old' }, { state: (name, detail) => seen.push(`${name} ${detail}`), welcome() {}, message() {} });
  other.connect = () => {};
  other.start();
  other.take('no\ncode');
  assert.equal(seen.at(-1), 'refused code');
});
