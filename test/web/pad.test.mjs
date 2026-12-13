// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller as a friend's profile, a public room and the card after a good session
// name it (web/js/friends/pad.js): only a skin's id or one of the free colours, on one of the
// three shapes, and the colour of its own only where that shape has one.
// Run: node --test test/web

import test from 'node:test';
import assert from 'node:assert/strict';

import { colourName, padField, padName, padOf } from '../../web/js/friends/pad.js';

test('a skin: its id as the looks server writes ids, on a shape (the PS5 one when it says none)', () => {
  assert.deepEqual(padOf({ kind: 'skin', id: 'night-drive' }), { kind: 'skin', id: 'night-drive', shape: 'ds' });
  assert.deepEqual(padOf({ kind: 'skin', id: 'a1', shape: 'xb', more: 1 }), { kind: 'skin', id: 'a1', shape: 'xb' });
  assert.deepEqual(padOf({ kind: 'skin', id: 'x', shape: 'n64' }), { kind: 'skin', id: 'x', shape: 'ds' });
  for (const id of ['', '-x', 'Night', '../x', 'a b', 'x'.repeat(41), 7, null]) assert.equal(padOf({ kind: 'skin', id }), null, String(id));
});

test('a free colour: one of the list, the PS4\'s or the Xbox\'s own only on its shape', () => {
  assert.deepEqual(padOf({ kind: 'colour', colour: 'PS5 (cosmic red)' }), { kind: 'colour', colour: 'PS5 (cosmic red)', own: '', shape: 'ds' });
  assert.deepEqual(padOf({ kind: 'colour', colour: 'PS5', own: 'Xbox (white)', shape: 'xb' }),
    { kind: 'colour', colour: 'PS5', own: 'Xbox (white)', shape: 'xb' });
  assert.deepEqual(padOf({ kind: 'colour', colour: 'PS5', own: 'Xbox (white)', shape: 'ds4' }), { kind: 'colour', colour: 'PS5', own: '', shape: 'ds4' });
  assert.deepEqual(padOf({ kind: 'colour', colour: 'PS5', own: 'Xbox (white)' }), { kind: 'colour', colour: 'PS5', own: '', shape: 'ds' });
  assert.equal(padOf({ kind: 'colour', colour: 'Gold' }), null);
  for (const v of [null, undefined, 'skin', [], [1], { kind: 'look', id: 'x' }, {}]) assert.equal(padOf(v), null, JSON.stringify(v));
});

test('what a profile or a room carries: no empty colour of its own, and back the same through padOf', () => {
  assert.deepEqual(padField({ kind: 'colour', colour: 'PS5', shape: 'ds' }), { kind: 'colour', colour: 'PS5', shape: 'ds' });
  assert.equal(JSON.stringify(padField({ kind: 'skin', id: 'night-drive', shape: 'xb', junk: '<' })), '{"kind":"skin","id":"night-drive","shape":"xb"}');
  for (const v of [{ kind: 'skin', id: 'night-drive', shape: 'ds4' }, { kind: 'colour', colour: 'PS5 (cosmic red)', own: 'PS4 (gold)', shape: 'ds4' }]) {
    assert.deepEqual(padField(padOf(padField(v))), padField(v));
  }
  assert.equal(padField({ kind: 'colour', colour: 'x' }), null);
});

test('names: a colour as people say it, a skin by the looks server\'s list', () => {
  assert.equal(colourName('PS5 (cosmic red)'), 'Cosmic Red');
  assert.equal(colourName('PS5'), 'White');
  assert.equal(colourName('PS5', 'Xbox (electric volt)'), 'Electric Volt');
  const source = { listed: { looks: [], skins: [{ id: 'night-drive', name: 'Night Drive' }] } };
  assert.equal(padName(source, { kind: 'skin', id: 'night-drive', shape: 'ds' }), 'Night Drive');
  assert.equal(padName(source, { kind: 'skin', id: 'other', shape: 'ds' }), '');
  assert.equal(padName(null, { kind: 'skin', id: 'night-drive', shape: 'ds' }), '');
  assert.equal(padName(null, { kind: 'colour', colour: 'PS5 (chroma teal)', own: '', shape: 'ds' }), 'Chroma Teal');
  assert.equal(padName(source, null), '');
});
