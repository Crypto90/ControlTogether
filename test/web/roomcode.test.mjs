// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Room codes in the browser (web/js/roomcode.js) against the app's (coplay/src/roomcode.cpp):
// friends-vectors.json ("room_code") holds what the C++ made, and the page has to come out the
// same, byte for byte. Then looking a code up, against a stand-in for the list.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import * as rc from '../../web/js/roomcode.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const V = JSON.parse(fs.readFileSync(path.join(here, 'friends-vectors.json'), 'utf8')).room_code;

const h = (s) => new Uint8Array((s.match(/../g) || []).map((x) => parseInt(x, 16)));
const hex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
const b64url = (b) => Buffer.from(b).toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');

test('the code, its alias and the sealed invite are the app\'s', async () => {
  assert.equal(await rc.roomCode(h(V.secret)), V.code);
  assert.match(V.code, /^[0-9]{12}$/);
  assert.equal(rc.formatRoomCode(V.code), V.shown);
  assert.equal(V.iterations, rc.ROOM_CODE_ITERATIONS);
  const alias = await rc.roomCodeAlias(V.code);
  assert.equal(hex(alias.id), V.alias);
  assert.equal(hex(alias.key), V.key);
  // The app's sealed invite opens here, and the page seals it the same with the same nonce
  assert.deepEqual(await rc.openRoomCode(alias, h(V.data)), { invite: V.invite, web: V.web });
  assert.deepEqual(await rc.openRoomCode(alias, h(V.data_alone)), { invite: V.invite, web: '' });
  const nonce = h(V.data).slice(0, 12);
  assert.equal(hex(await rc.sealRoomCode(alias, V.invite, V.web, async () => nonce)), V.data);
});

test('another code, changed bytes and what cannot be sealed give nothing', async () => {
  const alias = await rc.roomCodeAlias(V.code);
  const other = await rc.roomCodeAlias('000000000000', 1000);
  assert.equal(await rc.openRoomCode(other, h(V.data)), null);
  assert.equal(await rc.openRoomCode({ id: other.id, key: alias.key }, h(V.data)), null);
  const changed = h(V.data);
  changed[30] ^= 1;
  assert.equal(await rc.openRoomCode(alias, changed), null);
  assert.equal(await rc.openRoomCode(alias, new Uint8Array(20)), null);
  assert.equal(await rc.sealRoomCode(alias, '', V.web), null);
  assert.equal(await rc.sealRoomCode(alias, V.invite + '\nx', ''), null);
  assert.equal(await rc.sealRoomCode(alias, V.invite, 'x'.repeat(2048)), null);
  // A friend code with the same digits leads elsewhere: another salt
  const fc = await import('../../web/js/friends/crypto.js');
  assert.notEqual(hex((await fc.friendCodeAlias(V.code, 1000)).id), hex((await rc.roomCodeAlias(V.code, 1000)).id));
});

test('the code is worked out again from what it led to', async () => {
  assert.equal(await rc.roomCodeFits(V.code, V.invite), true);
  assert.equal(await rc.roomCodeFits(V.code, V.web), true);
  // Another session's invite under this code: it opens, and has another code, as the app says too
  const alias = await rc.roomCodeAlias(V.code);
  assert.deepEqual(await rc.openRoomCode(alias, h(V.data_other)), { invite: V.other_invite, web: '' });
  assert.notEqual(V.other_code, V.code);
  assert.equal(await rc.roomCodeFits(V.other_code, V.other_invite), true);
  assert.equal(await rc.roomCodeFits(V.code, V.other_invite), false);
  for (const text of ['', 'https://example.org/', 'psrpt://-/KEY', V.code]) assert.equal(await rc.roomCodeFits(V.code, text), false);
  // Looked up, neither that nor a link of another session beside the right invite is handed on
  const list = (data) => async () => ({ json: async () => ({ v: 1, ok: true, data: b64url(h(data)) }) });
  for (const data of [V.data_other, V.data_other_web]) {
    const r = await rc.resolveRoomCode(V.code, 'x', list(data));
    assert.equal(r.ok, false);
    assert.match(r.error, /does not belong to it, so you were not connected/);
    assert.ok(!('invite' in r) && !('web' in r));
  }
  assert.deepEqual(await rc.resolveRoomCode(V.code, 'x', list(V.data)), { ok: true, invite: V.invite, web: V.web });
  assert.deepEqual(await rc.resolveRoomCode(V.code, 'x', list(V.data_alone)), { ok: true, invite: V.invite, web: '' });
});

test('what was typed, as a room code', () => {
  assert.deepEqual(rc.parseRoomCode('5335 4062-2863'), { kind: 2, digits: '533540622863' });
  assert.equal(rc.parseRoomCode('5335 40').kind, 1);
  assert.equal(rc.parseRoomCode('5335406228631').kind, 3);
  assert.equal(rc.parseRoomCode('psrpt://-/abc').kind, 0);
});

test('looking a code up', async () => {
  const alias = await rc.roomCodeAlias(V.code, 1000);
  const data = await rc.sealRoomCode(alias, V.invite, V.web);
  const asked = [];
  const list = (answer) => async (url) => {
    asked.push(url);
    return { json: async () => answer };
  };
  let r = await rc.resolveRoomCode(V.code, 'https://list.example/rooms.php', list({ v: 1, ok: true, data: b64url(data) }), 1000);
  assert.deepEqual(r, { ok: true, invite: V.invite, web: V.web });
  // The list is asked for the alias only, never the code
  assert.equal(asked[0], `https://list.example/rooms.php?v=1&code=${hex(alias.id)}`);
  assert.ok(!asked[0].includes(V.code));
  r = await rc.resolveRoomCode('123456789012', 'x', list({ v: 1, ok: false, error: 'no room has this code' }), 1000);
  assert.match(r.error, /No room has this code right now/);
  r = await rc.resolveRoomCode('123456789012', 'x', list({ v: 1, ok: false, error: 'too many codes tried' }), 1000);
  assert.match(r.error, /Too many room codes/);
  // A list from before room codes answers with its rooms
  r = await rc.resolveRoomCode('123456789012', 'x', list({ v: 1, ok: true, poll: 15000, rooms: [] }), 1000);
  assert.match(r.error, /does not know room codes yet/);
  // Sealed for another code
  r = await rc.resolveRoomCode('999999999999', 'x', list({ v: 1, ok: true, data: b64url(data) }), 1000);
  assert.match(r.error, /No room has this code right now/);
  r = await rc.resolveRoomCode('123456789012', 'x', async () => { throw new Error('offline'); }, 1000);
  assert.match(r.error, /could not be looked up/);
});
