// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The card after a good session on the page (web/js/supportnotice.js), as the app decides it
// (gui/src/qml/Main.qml): half an hour or more with somebody, at most once in 30 days, never to a
// supporter; who was there, each name once; the words of the kicker and the gift.
//
//   node --experimental-default-type=module --test test/web/supportnotice.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';

import {
  KEY_SUPPORT_SHOWN, SUPPORT_EVERY_MS, SUPPORT_MIN_MS, SessionTally, duration, giftLine, names, supportNoticeDue, supportNoticeShown,
} from '../../web/js/supportnotice.js';

function memoryStorage() {
  const m = new Map();
  return { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k) };
}

test('each one\'s controller as last seen, with the skin itself; none for the ones without', () => {
  const t = new SessionTally();
  const skin = { id: 'night-drive', version: 1, shapes: {} };
  t.start(0);
  t.see([{ name: 'Nova', pad: { kind: 'colour', colour: 'PS5 (cosmic red)', shape: 'ds' } }, { name: 'Leo' }, { name: 'Mia', pad: { kind: 'bad' } }]);
  t.see([{ name: 'Nova', pad: { kind: 'skin', id: 'night-drive', shape: 'xb' }, skin }, { name: 'Leo' }]);
  const { people } = t.end(SUPPORT_MIN_MS);
  assert.deepEqual(people, [
    { name: 'Nova', avatarUrl: '', pad: { kind: 'skin', id: 'night-drive', shape: 'xb' }, skin },
    { name: 'Leo', avatarUrl: '' },
    { name: 'Mia', avatarUrl: '' },
  ]);
});

test('half an hour or more with somebody, each one once', () => {
  const t = new SessionTally();
  assert.equal(t.end(1000), null); // never started
  t.start(0);
  t.see([{ name: 'Me', you: true }, { name: 'Nova', avatarUrl: '' }, { name: 'Leo', avatarUrl: 'blob:leo' }]);
  t.see([{ name: 'Nova', avatarUrl: 'blob:nova' }, { name: 'Leo', avatarUrl: 'blob:other' }, { name: '' }]);
  assert.deepEqual(t.end(SUPPORT_MIN_MS + 2 * 60000), {
    minutes: 32, people: [{ name: 'Nova', avatarUrl: 'blob:nova' }, { name: 'Leo', avatarUrl: 'blob:leo' }],
  });
  // Too short, or alone: none
  t.start(0);
  t.see([{ name: 'Nova' }]);
  assert.equal(t.end(SUPPORT_MIN_MS - 1), null);
  t.start(0);
  t.see([{ name: 'Me', you: true }]);
  assert.equal(t.end(SUPPORT_MIN_MS * 4), null);
  // Who is seen before the start does not count
  t.see([{ name: 'Ghost' }]);
  t.start(0);
  assert.equal(t.end(SUPPORT_MIN_MS * 2), null);
});

test('at most once in 30 days, never to a supporter', () => {
  const s = memoryStorage();
  assert.equal(supportNoticeDue(s, false, 1e12), true);
  assert.equal(supportNoticeDue(s, true, 1e12), false);
  supportNoticeShown(s, 1e12);
  assert.equal(s.getItem(KEY_SUPPORT_SHOWN), String(1e12));
  assert.equal(supportNoticeDue(s, false, 1e12 + SUPPORT_EVERY_MS - 1), false);
  assert.equal(supportNoticeDue(s, false, 1e12 + SUPPORT_EVERY_MS), true);
  // A browser that keeps nothing
  const broken = { getItem: () => { throw new Error('no'); }, setItem: () => { throw new Error('no'); } };
  assert.equal(supportNoticeDue(broken, false), true);
  supportNoticeShown(broken);
});

test('the words, as the app has them', () => {
  const p = (...n) => n.map((name) => ({ name }));
  assert.equal(names(p('Nova')), 'Nova');
  assert.equal(names(p('Nova', 'Leo', 'Mia')), 'Nova, Leo and Mia');
  assert.equal(names(p('A', 'B', 'C', 'D', 'E', 'F')), 'A, B, C and 3 others');
  assert.equal(giftLine([]), 'A skin or a look for a friend');
  assert.equal(giftLine(p('Nova')), 'A skin or a look for Nova');
  assert.equal(giftLine(p('Nova', 'Leo', 'Mia', 'Ravi')), 'A skin or a look for Nova, Leo or Mia');
  assert.equal(duration(102), '1 h 42 min');
  assert.equal(duration(35), '35 min');
});
