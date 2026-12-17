// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A nameplate's pictures (web/js/platesart.js, coplay/nameplateart.h): a file is the project's only with
// its signature, then read and checked; anything else, or damaged, is refused. Made-up files, signed in
// the test with a key of its own (never one of the project's pictures).
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';
import { webcrypto } from 'node:crypto';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const A = await import(path.join(root, 'web', 'js', 'platesart.js'));

const b64u = (bytes) => Buffer.from(bytes).toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
const keys = await webcrypto.subtle.generateKey({ name: 'Ed25519' }, true, ['sign', 'verify']);
const pub = b64u(new Uint8Array(await webcrypto.subtle.exportKey('raw', keys.publicKey)));
const other = await webcrypto.subtle.generateKey({ name: 'Ed25519' }, true, ['sign', 'verify']);

/** A file as the private packer writes it: "PSPL", 1, the signature, then Qt's qCompress of the JSON. */
async function file(json, { key = keys.privateKey, magic = 'PSPL', format = 1, length = null } = {}) {
  const body = Buffer.from(typeof json === 'string' ? json : JSON.stringify(json));
  const len = Buffer.alloc(4);
  len.writeUInt32BE(length === null ? body.length : length);
  const packed = Buffer.concat([len, zlib.deflateSync(body)]);
  const head = Buffer.concat([Buffer.from(magic), Buffer.from([format])]);
  const sig = Buffer.from(await webcrypto.subtle.sign({ name: 'Ed25519' }, key, Buffer.concat([head, packed])));
  return new Uint8Array(Buffer.concat([head, sig, packed]));
}

const sheet = { webp: 'UklGRg==', r: 36, cell: 152, cols: 10, frames: 90, fps: 15, loop: 6 };
const base = { format: 1, id: 'test-plate', version: 2, part: 'base', licence: 'test', still: { webp: 'UklGRg==', r: 160 }, sheet };
const large = { format: 1, id: 'test-plate', version: 2, part: 'large', licence: 'test', sheet: Object.assign({}, sheet, { r: 80, cell: 336 }) };

test('the project\'s file is read: a still and a small sheet, or a large sheet', async () => {
  const b = await A.readPlateArtFile(await file(base), pub);
  assert.ok(b.art, b.error);
  assert.equal(b.art.part, 'base');
  assert.equal(b.art.version, 2);
  assert.deepEqual(b.art.still, { webp: 'UklGRg==', r: 160 });
  assert.deepEqual(b.art.sheet, sheet);
  const l = await A.readPlateArtFile(await file(large), pub);
  assert.equal(l.art.part, 'large');
  assert.equal(l.art.sheet.cell, 336);
  assert.ok(!('still' in l.art));
});

test('nothing else: another key, another kind, damage, or numbers that make no sense', async () => {
  assert.match((await A.readPlateArtFile(await file(base, { key: other.privateKey }), pub)).error, /not made by the project/);
  assert.match((await A.readPlateArtFile(await file(base, { magic: 'PSEM' }), pub)).error, /not a nameplate picture/);
  assert.match((await A.readPlateArtFile(await file(base, { format: 2 }), pub)).error, /not a nameplate picture/);
  assert.match((await A.readPlateArtFile(await file(base, { length: 7 }), pub)).error, /damaged/);
  const cut = await file(base);
  assert.ok((await A.readPlateArtFile(cut.subarray(0, 60), pub)).error);
  const flipped = await file(base);
  flipped[flipped.length - 3] ^= 1;
  assert.ok((await A.readPlateArtFile(flipped, pub)).error);
  const wrong = [
    Object.assign({}, base, { id: 'Bad Id' }),
    Object.assign({}, base, { part: 'medium' }),
    Object.assign({}, base, { version: 0 }),
    Object.assign({}, base, { still: null }),
    Object.assign({}, base, { sheet: Object.assign({}, sheet, { fps: 0 }) }),
    Object.assign({}, base, { sheet: Object.assign({}, sheet, { loop: -1 }) }),
    Object.assign({}, base, { sheet: Object.assign({}, sheet, { webp: '' }) }),
    Object.assign({}, large, { sheet: undefined }),
  ];
  for (const w of wrong) assert.match((await A.readPlateArtFile(await file(w), pub)).error, /not a nameplate picture/, JSON.stringify(w).slice(0, 80));
  assert.match((await A.readPlateArtFile(await file('{"not json'), pub)).error, /damaged/);
});

test('a file checked natively (the phone and TV apps) is read without its signature', async () => {
  const b = await A.readPlateArtBody(await file(base, { key: other.privateKey }));
  assert.equal(b.art.id, 'test-plate');
  assert.ok((await A.readPlateArtBody(new Uint8Array(10))).error);
});

test('nothing is asked for a nameplate the looks server did not list, nor one without pictures', async () => {
  const { addPlates } = await import(path.join(root, 'web', 'js', 'nameplates.js'));
  addPlates([{ id: 'plain-one', name: 'Plain', ring: ['#111111', '#222222'], glow: '#333333', text: ['#444444', '#555555'] }]);
  const asked = [];
  A.setPlateArtSource((id, part) => asked.push([id, part]));
  assert.equal(A.plateArt('not-listed'), null);
  assert.equal(A.plateArt('plain-one'), null);
  assert.deepEqual(asked, []);
  addPlates([{ id: 'with-art', name: 'With', ring: ['#111111', '#222222'], glow: '#333333', text: ['#444444', '#555555'], art: 4 }]);
  assert.equal(A.plateArt('with-art'), null, 'not here yet');
  assert.equal(A.plateArt('with-art'), null);
  assert.deepEqual(asked, [['with-art', 'base']], 'asked once, the base file first');
  A.setPlateArtSource(null);
});

test('the phone and TV apps: asked of the app, handed over checked, drawn again once here', async () => {
  const { addPlates } = await import(path.join(root, 'web', 'js', 'nameplates.js'));
  addPlates([{ id: 'glue-plate', name: 'Glue', ring: ['#111111', '#222222'], glow: '#333333', text: ['#444444', '#555555'], art: 2 }]);
  // A picture "loads" a moment later, as in a web view
  globalThis.Image = class {
    set src(v) {
      this.s = v;
      setTimeout(() => this.onload && this.onload(), 0);
    }
    get src() {
      return this.s;
    }
  };
  try {
    const asked = [];
    A.setPlateArtSource((id, part) => asked.push([id, part]));
    assert.equal(A.plateArt('glue-plate', true), null);
    assert.deepEqual(asked, [['glue-plate', 'base']], 'the base file first, even for a big frame');
    // The app's answer: the file's bytes as base64, checked natively (its signature is not looked at here)
    const told = [];
    const stop = A.onPlateArt((id) => told.push(id));
    const b64 = (bytes) => Buffer.from(bytes).toString('base64');
    const read = await A.addCheckedPlateArt(b64(await file(Object.assign({}, base, { id: 'glue-plate' }), { key: other.privateKey })));
    assert.equal(read.art.id, 'glue-plate');
    await new Promise((r) => setTimeout(r, 20));
    assert.deepEqual(told, ['glue-plate'], 'those drawing it are told once its pictures can be drawn');
    const art = A.plateArt('glue-plate');
    assert.ok(art && art.still && art.small, 'the still picture and the small sheet');
    assert.equal(art.large, null);
    assert.equal(A.plateArt('glue-plate', true).still, art.still);
    assert.deepEqual(asked, [['glue-plate', 'base'], ['glue-plate', 'large']], 'the large sheet only for a big frame, once');
    A.plateArt('glue-plate', true);
    assert.equal(asked.length, 2);
    await A.addCheckedPlateArt(b64(await file(Object.assign({}, large, { id: 'glue-plate' }))));
    await new Promise((r) => setTimeout(r, 20));
    assert.ok(A.plateArt('glue-plate', true).large, 'the large sheet');
    assert.deepEqual(told, ['glue-plate', 'glue-plate']);
    // Anything that is not a nameplate picture is left out
    assert.ok((await A.addCheckedPlateArt(b64(new Uint8Array(200)))).error);
    assert.ok((await A.addCheckedPlateArt('')).error);
    stop();
  } finally {
    A.setPlateArtSource(null);
    delete globalThis.Image;
  }
});

test('every web view of the phone and TV apps that draws nameplates gets their list and checked pictures from the app', () => {
  const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');
  const android = 'mobile/android/app/src/main/java/net/gamernova/controltogether/';
  const ios = 'mobile/ios/ControlTogether/';
  // The pages ask the app (their web views may not check Ed25519) and take what it checked
  for (const [page, ns] of [['hudapp.js', 'ctHud'], ['friendsapp.js', 'ctFriends'], ['looksapp.js', 'ctLooks'], ['padpicture.js', 'ctPad']]) {
    const js = read(`web/js/${page}`);
    assert.match(js, /setPlateArtSource\(\(id, part\) => post\(\{ type: 'plateArtWanted', id, part \}\)\)/, page);
    assert.match(js, /plateArt[(:= ]+\(?base64\)?(?: =>)? \{\n\s+if \(base64\) addCheckedPlateArt\(/, `${page}: ${ns}.plateArt`);
  }
  // Both apps answer each of them, the same way
  for (const [file, ns] of [[android + 'HudWeb.kt', 'ctHud'], [android + 'FriendsWeb.kt', 'ctFriends'], [android + 'LooksWeb.kt', 'ctLooks'],
    [android + 'PadPictures.kt', 'ctPad'], [ios + 'AppPages.swift', 'ctHud'], [ios + 'AppPages.swift', 'ctLooks'], [ios + 'FriendsWeb.swift', 'ctFriends'],
    [ios + 'PadPictures.swift', 'ctPad']]) {
    const src = read(file);
    assert.match(src, /"plateArtWanted"/, file);
    assert.match(src, /Plates\.wanted\(/, file);
    assert.ok(src.includes(`${ns}.plateArt(`), `${file}: ${ns}.plateArt`);
  }
  // The list of every nameplate, where the page asks the app for it (Friends and Controller skins fetch it through the app)
  for (const file of [android + 'HudWeb.kt', android + 'PadPictures.kt', ios + 'AppPages.swift', ios + 'PadPictures.swift']) {
    assert.match(read(file), /"plates"[\s\S]{0,200}Plates\.wantList/, file);
  }
  assert.match(read('web/js/hudapp.js'), /post\(\{ type: 'plates' \}\)/);
  assert.match(read('web/js/padpicture.js'), /post\(\{ type: 'plates' \}\)/);
  // Checked by the core before any page gets it, kept by its version
  const kt = read(android + 'Plates.kt');
  const swift = read(ios + 'Plates.swift');
  assert.match(kt, /Native\.plateArtCheck\(fetched\)/);
  assert.match(kt, /takeIf \{ Native\.plateArtCheck\(it\) \}/);
  assert.match(swift, /ct_plate_art_check\(/);
  for (const src of [kt, swift]) {
    assert.ok(src.includes('?v=1&plate='), 'from the looks server');
    assert.ok(src.includes('-v') && src.includes('.psrptplate'), 'kept by version');
  }
  assert.match(read(android + 'Native.kt'), /external fun plateArtCheck\(data: ByteArray\): Boolean/);
  assert.match(read('mobile/android/app/src/main/cpp/jni.cpp'), /FN\(plateArtCheck\)[\s\S]{0,200}ct_plate_art_check\(/);
  assert.match(read('mobile/core/include/ctmobile.h'), /int ct_plate_art_check\(const uint8_t \*data, size_t size\);/);
});
