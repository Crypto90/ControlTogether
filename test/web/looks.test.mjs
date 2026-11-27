// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// How players' controllers look, on the page (docs/controller-skins.md): the looks in the session
// state and in the Hello, byte for byte as coplay writes them (look-vectors.json, made by
// look-vectors.cpp with coplay's own code), and the page's own controller (web/js/skins.js): a free
// colour and the Controller shape, never a skin (those are chosen in the app), the supporter key
// checked in the browser, and the look a session starts with.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { Skins, checkSupporterKey, SHAPES } = await import(path.join(web, 'skins.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'look-vectors.json'), 'utf8'));

const hex = (b) => Buffer.from(b).toString('hex');
const unhex = (h) => new Uint8Array(Buffer.from(h, 'hex'));
const b64u = (buf) => Buffer.from(buf).toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');

test('the looks in the session state, as coplay writes them', () => {
  const plain = P.readState(unhex(V.statePlain));
  assert.ok(plain && !plain.hasLooks && plain.participants.every((p) => p.look.kind === P.LOOK_NONE));
  const s = P.readState(unhex(V.stateLooks));
  assert.ok(s && s.hasLooks);
  assert.equal(s.participants[0].look.kind, P.LOOK_SKIN);
  assert.equal(hex(s.participants[0].look.skin.hash), '1021324354657687');
  assert.equal(s.participants[0].look.skin.size, 31000);
  assert.deepEqual(s.participants[1].look, { kind: P.LOOK_COLOUR, colour: 'PS5 (cosmic red)' });
  assert.equal(s.participants[2].look.kind, P.LOOK_NONE);
  // A cut or broken block of looks costs only the looks
  const cut = unhex(V.stateLooks).subarray(0, unhex(V.stateLooks).length - 3);
  const c = P.readState(cut);
  assert.ok(c && !c.hasLooks && c.participants.length === 3);
});

test('the Hello with a look and a supporter key, as coplay writes it', () => {
  const base = { nonce: new Uint8Array(16), want: 7, controller: 1, name: 'Ann', avatar: null, media: 0, battery: 255,
    playerId: unhex('0102030405060708') };
  const frame = (o) => hex(P.helloFrame(Object.assign({}, base, o)).subarray(2));
  assert.equal(frame({ look: { kind: P.LOOK_COLOUR, colour: 'PS5 (black)' } }), V.helloColour);
  assert.equal(frame({ look: { kind: P.LOOK_SKIN, skin: { hash: unhex('0102030405060708'), size: 0x7918, valid: true } }, supporterKey: 'psrpt-s1.abc.def' }), V.helloSkin);
  assert.equal(frame({ supporterKey: 'psrpt-s1.abc.def' }), V.helloKeyOnly);
  // Without a look and a key, the Hello of 0.8.0
  assert.equal(frame({}), V.helloKeyOnly.slice(0, V.helloKeyOnly.length - 2 * (1 + 'psrpt-s1.abc.def'.length)));
  assert.equal(P.cleanLookColour('a\nb'), '');
  assert.equal(P.cleanLookColour('x'.repeat(33)), '');
});

/** A server as server/looks/psrpt_looks.php answers, for the page's Skins. */
function memoryStorage() {
  const m = new Map();
  return { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k) };
}

test('a supporter key is checked in the browser, as the app checks it', async () => {
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const pub = b64u(publicKey.export({ format: 'der', type: 'spki' }).subarray(-32));
  const key = (exp, priv = privateKey) => {
    const payload = Buffer.from(`{"v":1,"id":"0123456789abcdef","exp":${exp}}`);
    return 'psrpt-s1.' + b64u(payload) + '.' + b64u(crypto.sign(null, payload, priv));
  };
  const now = 1_800_000_000;
  assert.equal((await checkSupporterKey(key(now + 3600), pub, now)).valid, true);
  assert.equal((await checkSupporterKey(key(now - 1), pub, now)).valid, false);
  assert.equal((await checkSupporterKey(key(now + 3600, crypto.generateKeyPairSync('ed25519').privateKey), pub, now)).valid, false);
  assert.equal((await checkSupporterKey('psrpt-s1.nope', pub, now)).valid, false);
});

test('the page sets a free colour and the Controller shape, never a skin', async () => {
  const storage = memoryStorage();
  // What the page kept when it still chose skins goes, and a skin chosen then is no look now
  for (const k of ['psrpt.skins.owned', 'psrpt.skins.credits', 'psrpt.skins.owner', 'psrpt.skins.file']) storage.setItem(k, 'x');
  storage.setItem('psrpt.skins.mine', 'skin:walnut');
  const skins = new Skins({ storage });
  for (const k of ['psrpt.skins.owned', 'psrpt.skins.credits', 'psrpt.skins.owner', 'psrpt.skins.file']) assert.equal(storage.getItem(k), null, k);
  assert.equal(skins.mine, '');
  assert.deepEqual(await skins.ownLook(), { kind: 0 });
  skins.setMine('skin:walnut');
  assert.equal(skins.mine, '');
  skins.setMine('colour:PS5 (cosmic red)');
  assert.deepEqual(await skins.ownLook(), { kind: 1, colour: 'PS5 (cosmic red)' });
  skins.setMine('colour:Neon');
  assert.equal(skins.mine, 'colour:PS5 (cosmic red)');
  skins.setMine('');
  assert.deepEqual(await skins.ownLook(), { kind: 0 });
  // The shape: Automatic, PS5, PS4, Xbox, as the app's
  assert.deepEqual(SHAPES, ['', 'ds', 'ds4', 'xb']);
  assert.equal(skins.shape, '');
  skins.setShape('xb');
  assert.equal(skins.shape, 'xb');
  skins.setShape('n64');
  assert.equal(skins.shape, 'xb');
  skins.setShape('');
  assert.equal(skins.shape, '');
  assert.equal(storage.getItem('psrpt.skins.shape'), null);
});
