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

test('the Hello with a look and a supporter\'s proof, as coplay writes it, never a key', () => {
  const base = { nonce: new Uint8Array(16), want: 7, controller: 1, name: 'Ann', avatar: null, media: 0, battery: 255,
    playerId: unhex('0102030405060708') };
  const frame = (o) => hex(P.helloFrame(Object.assign({}, base, o)).subarray(2));
  const sig = new Uint8Array(64).fill(0x11);
  assert.equal(frame({ look: { kind: P.LOOK_COLOUR, colour: 'PS5 (black)' } }), V.helloColour);
  assert.equal(frame({ look: { kind: P.LOOK_SKIN, skin: { hash: unhex('0102030405060708'), size: 0x7918, valid: true } },
    supporterProof: 'psrpt-o1.abc.def', supporterSig: sig }), V.helloSkin);
  assert.equal(frame({ supporterProof: 'psrpt-o1.abc.def', supporterSig: sig }), V.helloProofOnly);
  // A key given by mistake is never written; a proof without its signature neither
  assert.equal(frame({ supporterKey: 'psrpt-s1.abc.def' }), frame({}));
  assert.equal(frame({ supporterProof: 'psrpt-o1.abc.def' }), frame({}));
  // Without a look and a proof, the Hello of 0.8.0
  assert.ok(V.helloProofOnly.startsWith(frame({})) && frame({}).endsWith('0102030405060708' + '05'));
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
  assert.deepEqual(await skins.ownLook(), { kind: 1, colour: 'PS5 (cosmic red)', colourDs4: '', colourXb: '' });
  skins.setMine('colour:Neon');
  assert.equal(skins.mine, 'colour:PS5 (cosmic red)');
  // The PS4's and the Xbox's own colour (since 0.9.8): then the look carries all three
  skins.setOwnColour('ds4', 'PS4 (white)');
  skins.setOwnColour('xb', 'Xbox (gold)');
  assert.deepEqual(await skins.ownLook(), { kind: 3, colour: 'PS5 (cosmic red)', colourDs4: 'PS4 (white)', colourXb: '' });
  skins.setOwnColour('ds4', '');
  assert.equal(skins.ownColour('ds4'), '');
  skins.setMine('');
  assert.deepEqual(await skins.ownLook(), { kind: 0 });
  // Choosing a PS4 or Xbox colour makes the look a free colour again, with the PS5 one chosen last
  skins.setOwnColour('xb', 'Xbox (blue)');
  assert.equal(skins.mine, 'colour:PS5 (cosmic red)');
  assert.deepEqual(await skins.ownLook(), { kind: 3, colour: 'PS5 (cosmic red)', colourDs4: '', colourXb: 'Xbox (blue)' });
  skins.setOwnColour('xb', '');
  skins.setMine('');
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

test('a colour for each controller travels as coplay writes it, and as before without the PS4\'s and Xbox\'s own', async () => {
  const { Writer, Reader } = await import(path.join(web, 'bytes.js'));
  const write = (look) => {
    const w = new Writer(64);
    P.writeLook(w, look);
    return w.done();
  };
  // The bytes of coplay's test look_colours_per_controller_and_as_before_without_them
  const both = write({ kind: P.LOOK_COLOURS, colour: 'PS5 (cosmic red)', colourDs4: 'PS4 (red)', colourXb: '' });
  const name = 'PS5 (cosmic red)';
  assert.equal(both.length, 2 + 3 + name.length + 'PS4 (red)'.length);
  assert.deepEqual([...both.subarray(0, 3)], [3, 3 + name.length + 9, name.length]);
  assert.equal(both[both.length - 1], 0);
  assert.deepEqual(P.readLook(new Reader(both)), { kind: P.LOOK_COLOURS, colour: name, colourDs4: 'PS4 (red)', colourXb: '' });
  // Without them: kind 1, which every version reads
  const plain = write({ kind: P.LOOK_COLOURS, colour: name, colourDs4: '', colourXb: '' });
  assert.deepEqual([...plain.subarray(0, 2)], [1, name.length]);
  assert.deepEqual(P.readLook(new Reader(plain)), { kind: P.LOOK_COLOUR, colour: name });
  // A broken inside: no look, and what follows stays readable
  const r = new Reader(new Uint8Array([3, 5, 0, 2, 0x50, 0x53, 0, 7]));
  assert.deepEqual(P.readLook(r), { kind: P.LOOK_NONE });
  assert.equal(r.u8(), 7);
});

test('the PS4 and the Xbox controller in a player\'s own colour, the nearest otherwise; names as CryptoPad says them', async () => {
  const S = await import(path.join(web, 'padshapes.js'));
  assert.equal(S.padFolder('ds4', 'PS5 (cosmic red)'), 'PS4 (red)');
  assert.equal(S.padFolder('ds4', 'PS5 (cosmic red)', 'PS4 (white)'), 'PS4 (white)');
  assert.equal(S.padFolder('xb', 'PS5 (cosmic red)', 'PS4 (white)'), 'Xbox (pulse red)'); // not the Xbox's: the nearest
  assert.equal(S.padFolder('ds', 'PS5 (cosmic red)', 'PS4 (white)'), 'PS5 (cosmic red)');
  // CryptoPad's own first (black, white, blue, red, dracula), then the ones scripts/padcolours/make.py draws
  assert.deepEqual(S.shapeColours('ds4'), ['PS4', 'PS4 (white)', 'PS4 (blue)', 'PS4 (red)', 'PS4 (dracula)', 'PS4 (gold)', 'PS4 (silver)', 'PS4 (rose gold)', 'PS4 (midnight blue)', 'PS4 (steel black)', 'PS4 (titanium blue)', 'PS4 (electric purple)', 'PS4 (sunset orange)', 'PS4 (green camouflage)', 'PS4 (crystal)']);
  assert.deepEqual(S.shapeColours('xb'), ['Xbox', 'Xbox (white)', 'Xbox (blue)', 'Xbox (dracula)', 'Xbox (pulse red)', 'Xbox (shock blue)', 'Xbox (electric volt)', 'Xbox (deep pink)', 'Xbox (velocity green)', 'Xbox (astral purple)', 'Xbox (stellar shift)', 'Xbox (mineral camo)', 'Xbox (arctic camo)', 'Xbox (elite series 2)', 'Xbox (elite core white)', 'Xbox (elite core red)', 'Xbox (elite core blue)']);
  assert.equal(S.shapeColours('ds').length, 14);
  assert.deepEqual(['PS5', 'PS4', 'Xbox', 'PS5 (30th anniversary)', 'PS4 (dracula)', 'Xbox (white)', 'Xbox (elite series 2)', 'PS4 (green camouflage)'].map(S.colourName),
    ['White', 'Black', 'Black', '30th Anniversary', 'Dracula', 'White', 'Elite Series 2', 'Green Camouflage']);
  // Every folder the pickers offer is a picture the shapes have
  for (const shape of ['ds4', 'xb']) for (const f of S.shapeColours(shape)) assert.ok(S.PAD_SHAPES[shape].folders.includes(f), f);
  // and the page has every picture each one draws with, and the nearest of every PS5 colour is one of them
  for (const shape of ['ds4', 'xb']) {
    assert.equal(S.PAD_SHAPES[shape].folders.length, S.shapeColours(shape).length);
    for (const f of S.PAD_SHAPES[shape].folders)
      for (const part of new Set(S.PAD_SHAPES[shape].parts.map((p) => p.file).concat(['base.svg'])))
        assert.ok(fs.existsSync(path.join(web, '..', 'pad', f, part)), f + '/' + part);
    for (const near of Object.values(S.PAD_COLOURS)) assert.ok(S.PAD_SHAPES[shape].folders.includes(near[shape]), near[shape]);
  }
});

test('the demo plays as CryptoPad\'s: one button at a time, sticks round, triggers in turn; the app\'s is the same', async () => {
  const S = await import(path.join(web, 'padshapes.js'));
  const seen = new Set();
  for (let i = 0; i < 20; i++) {
    const p = S.demoPad(i * 0.4 + 0.01);
    assert.equal(p.b & (p.b - 1), 0, 'one button at a time');
    seen.add(p.b);
    assert.ok(Math.abs(p.l2 + p.r2 - 255) <= 1, 'the triggers in turn');
    assert.ok(Math.abs(Math.hypot(p.lx, p.ly) - 32767) < 2, 'the left stick on its edge');
  }
  assert.equal(seen.size, 16); // every button of the controller
  assert.deepEqual(S.demoPad(0), { b: S.PAD_BITS.cross, l2: 128, r2: 128, lx: 32767, ly: 0, rx: 0, ry: 32767 });
  // The app's padshapes.js and the overlay server (overlayserver.cpp DemoPad) play the same round
  const app = fs.readFileSync(path.join(here, '..', '..', 'gui', 'src', 'qml', 'controls', 'padshapes.js'), 'utf8');
  const order = JSON.parse(app.match(/var DEMO_ORDER = (\[[^\]]*\])/)[1].replace(/\s+/g, ' '));
  assert.deepEqual(order, S.DEMO_ORDER);
  const cpp = fs.readFileSync(path.join(here, '..', '..', 'gui', 'src', 'overlayserver.cpp'), 'utf8');
  const bits = cpp.match(/static const int order\[\] = \{([^}]*)\}/)[1].split(',').map((n) => 1 << Number(n));
  assert.deepEqual(bits, S.DEMO_ORDER.map((b) => S.PAD_BITS[b]));
});
