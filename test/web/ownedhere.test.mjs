// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the phone and TV apps own, as one list for their friends (web/js/ownedhere.js).

import test from 'node:test';
import assert from 'node:assert/strict';
import { OWNED_KEY, keepOwned, ownedFrom, ownedOfProofs, readOwned } from '../../web/js/ownedhere.js';

const proof = (item, exp = 0) => `psrpt-o1.${Buffer.from(JSON.stringify({ item, ...(exp ? { exp } : {}) })).toString('base64url')}.sig`;

test('the proofs\' things, as the shop names them, never an expired one or junk', () => {
  assert.deepEqual(ownedOfProofs([proof('emote:neon'), proof('entrance:pop'), proof('plate:aurora'), proof('look:ember'), proof('skin:walnut'),
    proof('supporter:x'), proof('emote:Bad Id'), proof('plate:old', 1), 'junk', 7]),
  ['emotes:neon', 'entrance:pop', 'plate:aurora', 'look:ember', 'skin:walnut']);
});

test('one list: skins, looks, nameplates and the proofs\' things, sorted, a supporter\'s all', () => {
  const o = ownedFrom({ skins: ['walnut', 'Bad'], looks: ['ember'], plates: ['aurora'], proofs: [proof('emote:neon'), proof('skin:walnut')], supporter: true });
  assert.deepEqual(o, { items: ['emotes:neon', 'look:ember', 'plate:aurora', 'skin:walnut'], all: true });
  assert.deepEqual(ownedFrom(), { items: [], all: false });
});

test('kept for the friends panel, read back; none before it was kept', () => {
  const m = new Map();
  const store = { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)) };
  assert.equal(readOwned(store), null);
  keepOwned({ items: ['skin:walnut'], all: false }, store);
  assert.deepEqual(readOwned(store), { items: ['skin:walnut'], all: false });
  assert.ok(m.has(OWNED_KEY));
});
