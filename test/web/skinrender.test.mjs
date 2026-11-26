// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins on the page (web/js/skinrender.js, docs/controller-skins.md): a file is read
// only when it is the project's (here a key of the tests' own), only allowed drawing gets through,
// and the pictures are those the app makes (test/skins.cpp checks the same files against the same
// sum, test/fixtures/skin.sprites.sha256).
// Run: node --experimental-default-type=module --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

import { checkFragment, checkSkin, readSkinFile, shapeForController, spriteNames, spriteSvg, MAX_SKIN_FILE, SKIN_PUBLIC_KEY }
  from '../../web/js/skinrender.js';

const fixtures = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'fixtures');
const fixture = JSON.parse(fs.readFileSync(path.join(fixtures, 'skin.json'), 'utf8'));
const b64u = (buf) => Buffer.from(buf).toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');

/** A file as the project's generator writes one (promo/skins), signed with a key pair of the test's own. */
function makeFile(json, privateKey, magic = 'PSKN') {
  const text = Buffer.from(typeof json === 'string' ? json : JSON.stringify(json), 'utf8');
  const len = Buffer.alloc(4);
  len.writeUInt32BE(text.length);
  const body = Buffer.concat([len, zlib.deflateSync(text)]);
  const head = Buffer.concat([Buffer.from(magic, 'latin1'), Buffer.from([1])]);
  const sig = crypto.sign(null, Buffer.concat([head, body]), privateKey);
  return new Uint8Array(Buffer.concat([head, sig, body]));
}
function keys() {
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const raw = publicKey.export({ format: 'der', type: 'spki' }).subarray(-32);
  return { privateKey, pub: b64u(raw) };
}

test('the pictures are exactly those the app makes from the same skin', () => {
  assert.equal(checkSkin(fixture), '');
  let all = '';
  for (const shape of ['ds', 'ds4', 'xb']) {
    for (const name of spriteNames(fixture, shape)) all += shape + '/' + name + '\n' + spriteSvg(fixture, shape, name) + '\n';
  }
  const want = fs.readFileSync(path.join(fixtures, 'skin.sprites.sha256'), 'utf8').trim();
  assert.equal(crypto.createHash('sha256').update(all).digest('hex'), want);
  // Bottom first; the empty ones left out (only ds has a top, nothing has a pressed Options)
  assert.deepEqual(spriteNames(fixture, 'ds'), ['back', 'press.l2', 'front', 'press.cross', 'cap0', 'cap0on', 'cap1', 'cap1on', 'top']);
  assert.deepEqual(spriteNames(fixture, 'xb'), ['back', 'press.l2', 'front', 'press.cross', 'cap0', 'cap0on', 'cap1', 'cap1on']);
  // Only the defs a picture uses, also through another def, in the file's order
  const front = spriteSvg(fixture, 'ds', 'front');
  assert.ok(front.startsWith('<svg xmlns="http://www.w3.org/2000/svg" viewBox="-34 -6 868 672"><defs><linearGradient id="k0"'));
  assert.ok(front.includes('id="k2"') && !front.includes('id="k1"') && !front.includes('id="k3"'));
  assert.ok(spriteSvg(fixture, 'ds', 'cap0').includes('id="k3"'));
  assert.equal(spriteSvg(fixture, 'ds', 'press.options'), '');
  assert.equal(spriteSvg(fixture, 'nope', 'front'), '');
});

test('the same drawing is taken or refused as the app takes or refuses it', () => {
  const cases = JSON.parse(fs.readFileSync(path.join(fixtures, 'skin-fragments.json'), 'utf8'));
  for (const piece of cases.good) assert.equal(checkFragment(piece), '', piece);
  for (const piece of cases.bad) assert.notEqual(checkFragment(piece), '', piece);
});

test('a skin is the shape of a skin', () => {
  const broken = (change) => {
    const s = structuredClone(fixture);
    change(s);
    return checkSkin(s);
  };
  assert.notEqual(broken((s) => { s.format = 2; }), '');
  assert.notEqual(broken((s) => { s.id = 'Not An Id'; }), '');
  assert.notEqual(broken((s) => { s.press = 'red'; }), '');
  assert.notEqual(broken((s) => { delete s.shapes.ds4; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.vb = [0, 0, 0, 10]; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.press.jump = '<rect/>'; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.caps = ['<rect/>']; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.defs.push('<rect id="x"/>'); }), '');
  assert.notEqual(broken((s) => { s.shapes.xb.front += '<script/>'; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.top = null; }), '');
  assert.notEqual(broken((s) => { s.shapes.ds.travel = 500; }), '');
});

test('a file is read only when it is the project\'s and whole', async () => {
  const { privateKey, pub } = keys();
  const good = makeFile(fixture, privateKey);
  const read = await readSkinFile(good, pub);
  assert.equal(read.error, undefined);
  assert.deepEqual(read.skin, fixture);
  // The file the app's test reads too, made by the generator
  const shared = new Uint8Array(fs.readFileSync(path.join(fixtures, 'skin-test.psrptskin')));
  const sharedRead = await readSkinFile(shared, fs.readFileSync(path.join(fixtures, 'skin-test.pub'), 'utf8').trim());
  assert.deepEqual(sharedRead.skin, fixture);

  const other = keys();
  assert.match((await readSkinFile(good, other.pub)).error, /not made by the project/);
  for (const at of [4, 5, 70, good.length - 1]) {
    const bad = good.slice();
    bad[at] ^= 1;
    assert.ok((await readSkinFile(bad, pub)).error, 'changed at ' + at);
  }
  assert.ok((await readSkinFile(makeFile(fixture, privateKey, 'PSKX'), pub)).error);
  assert.ok((await readSkinFile(good.subarray(0, 60), pub)).error);
  assert.match((await readSkinFile(makeFile('not json', privateKey), pub)).error, /damaged/);
  const sneaky = structuredClone(fixture);
  sneaky.shapes.ds.front = '<image href="https://example.com/x.png"/>';
  assert.match((await readSkinFile(makeFile(sneaky, privateKey), pub)).error, /damaged/);
  const big = new Uint8Array(MAX_SKIN_FILE + 1);
  big.set(good.subarray(0, 69));
  assert.ok((await readSkinFile(big, pub)).error);
  // Without the project's key (a fork, or before it is made) the page draws no skins
  assert.ok((await readSkinFile(good)).error || SKIN_PUBLIC_KEY);
});

test('each controller on its own shape', () => {
  assert.equal(shapeForController(1), 'ds');
  assert.equal(shapeForController(4), 'ds4');
  assert.equal(shapeForController(2), 'xb');
  assert.equal(shapeForController(3), 'ds');
  assert.equal(shapeForController(0), 'ds');
  assert.equal(shapeForController(undefined), 'ds');
});
