// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// How players' controllers look, on the page (docs/controller-skins.md): the looks in the session
// state and in the Hello, byte for byte as coplay writes them (look-vectors.json, made by
// look-vectors.cpp with coplay's own code), and the page's own skins (web/js/skins.js): codes, skins
// to choose, the supporter key checked in the browser, and the look a session starts with.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { Skins, checkSupporterKey, codeIn } = await import(path.join(web, 'skins.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'look-vectors.json'), 'utf8'));
const fixture = JSON.parse(fs.readFileSync(path.join(here, '..', 'fixtures', 'skin.json'), 'utf8'));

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
function fakeServer(files) {
  const codes = new Map([['ABCD-EFGH-JKLM-NPQR', { skins: ['walnut'], credits: 2 }]]);
  const calls = [];
  const json = (o, status = 200) => ({ ok: status === 200, status, json: async () => o, arrayBuffer: async () => new ArrayBuffer(0) });
  const fetcher = async (url, init) => {
    calls.push([url, init && init.body ? String(init.body) : '']);
    if (init && init.method === 'POST') {
      const f = Object.fromEntries(new URLSearchParams(String(init.body)));
      const c = codes.get(f.code);
      if (!c) return json({ v: 1, ok: false, error: 'this code is not known; check it against the e-mail' }, 404);
      if (f.action === 'choose') {
        if (c.credits < 1) return json({ v: 1, ok: false, code: 'none', error: 'this code has no skins left to choose' }, 403);
        c.skins.push(f.skin);
        c.credits--;
      }
      return json({ v: 1, ok: true, looks: [], skins: c.skins.slice(), skin_credits: c.credits });
    }
    const u = new URL(url);
    if (u.searchParams.has('skin')) {
      const bytes = files.get(u.searchParams.get('skin'));
      return bytes ? { ok: true, status: 200, arrayBuffer: async () => bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length) } : json({ ok: false }, 404);
    }
    return json({ v: 1, ok: true, looks: [], skins: [{ id: 'test-skin', name: 'Test Skin', family: 'own', version: 2 }, { id: 'walnut', name: 'Walnut', family: 'classic' }] });
  };
  return { fetcher, calls };
}

function memoryStorage() {
  const m = new Map();
  return { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k) };
}

function signedFile(json, privateKey) {
  const text = Buffer.from(JSON.stringify(json));
  const len = Buffer.alloc(4);
  len.writeUInt32BE(text.length);
  const body = Buffer.concat([len, zlib.deflateSync(text)]);
  const head = Buffer.from('PSKN\x01', 'latin1');
  return new Uint8Array(Buffer.concat([head, crypto.sign(null, Buffer.concat([head, body]), privateKey), body]));
}

test('the page\'s skins: codes, skins to choose, and the look a session starts with', async () => {
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const pub = b64u(publicKey.export({ format: 'der', type: 'spki' }).subarray(-32));
  const server = fakeServer(new Map([['test-skin', signedFile(fixture, privateKey)]]));
  const skins = new Skins({ storage: memoryStorage(), fetcher: server.fetcher, url: 'https://looks.example/psrpt_looks.php', publicKey: pub });
  await skins.refresh();
  assert.deepEqual(skins.list.map((s) => s.id), ['test-skin', 'walnut']);
  assert.equal(skins.isOwned('test-skin'), false);
  // Nothing bought: a skin chosen anyway is no look at all
  skins.setMine('skin:test-skin');
  assert.deepEqual(await skins.ownLook(), { kind: 0 });
  skins.setMine('colour:PS5 (black)');
  assert.deepEqual(await skins.ownLook(), { kind: 1, colour: 'PS5 (black)' });
  // A code: its skin is this browser's, its skins to choose wait
  assert.equal((await skins.redeem('not a code')).ok, false);
  const a = await skins.redeem('abcd efgh jklm npqr');
  assert.equal(a.ok, true);
  assert.deepEqual(skins.owned, ['walnut']);
  assert.deepEqual(skins.credits.map((c) => [c.end, c.left]), [['NPQR', 2]]);
  assert.ok(/^[A-Za-z0-9_-]{43}$/.test(new URLSearchParams(server.calls.at(-1)[1]).get('owner')));
  const chosen = await skins.choose('NPQR', 'test-skin');
  assert.equal(chosen.ok, true);
  assert.deepEqual(skins.owned, ['walnut', 'test-skin']);
  assert.deepEqual(skins.credits.map((c) => c.left), [1]);
  // Now one's own: the session starts with it, its file checked and its reference made
  skins.setMine('skin:test-skin');
  const look = await skins.ownLook();
  assert.equal(look.kind, 2);
  assert.equal(look.skin.ref.size, look.skin.data.length);
  assert.equal(look.skin.ref.hash.length, 8);
  // A file of another key is no skin
  const other = crypto.generateKeyPairSync('ed25519');
  const forged = new Skins({ storage: memoryStorage(), fetcher: fakeServer(new Map([['test-skin', signedFile(fixture, other.privateKey)]])).fetcher,
    url: 'https://looks.example/psrpt_looks.php', publicKey: pub });
  assert.equal(await forged.file('test-skin'), null);
});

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
  assert.equal(codeIn('abcd-efgh-jklm-npqr'), 'ABCD-EFGH-JKLM-NPQR');
  assert.equal(codeIn('ABCD-EFGH-JKLM-NPQ1'), '');
});
