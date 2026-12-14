// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The premium emote packs' signed files on the page (web/js/emotepacks.js, coplay/emotepack.h): only the
// project's packs are read, never a skin file, nor one changed or with a picture the apps do not draw.
//
//   node --experimental-default-type=module --test test/web/emotepacks.test.mjs

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';

const here = path.dirname(fileURLToPath(import.meta.url));
const P = await import(path.join(here, '..', '..', 'web', 'js', 'emotepacks.js'));

const keys = crypto.generateKeyPairSync('ed25519');
const pub = keys.publicKey.export({ format: 'jwk' }).x;
const other = crypto.generateKeyPairSync('ed25519');

const SVG = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128"><circle cx="64" cy="64" r="50" fill="#ff5fa2"/></svg>';
const IDS = ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'];

function packJson(over = {}) {
  return {
    format: 1, id: 'testpack', name: 'Test Pack', version: 2, licence: 'test',
    emotes: IDS.map((id) => ({ id, name: id.toUpperCase(), svg: SVG, sound: Buffer.from('ID3 not really an mp3 ' + id).toString('base64') })),
    ...over,
  };
}

function file(json, magic = 'PSEM', key = keys.privateKey) {
  const body = Buffer.from(JSON.stringify(json), 'utf8');
  const len = Buffer.alloc(4);
  len.writeUInt32BE(body.length);
  const packed = Buffer.concat([len, zlib.deflateSync(body)]);
  const head = Buffer.concat([Buffer.from(magic, 'latin1'), Buffer.from([1])]);
  const sig = crypto.sign(null, Buffer.concat([head, packed]), key);
  return new Uint8Array(Buffer.concat([head, sig, packed]));
}

test('a pack the project signed is read, with its eight pictures and sounds', async () => {
  const read = await P.readEmotePackFile(file(packJson()), pub);
  assert.equal(read.error, undefined);
  assert.equal(read.pack.id, 'testpack');
  assert.equal(read.pack.emotes.length, 8);
  assert.equal(read.pack.emotes[0].svg, SVG);
});

test('never a pack signed by anybody else, changed since, or a skin file', async () => {
  assert.match((await P.readEmotePackFile(file(packJson(), 'PSEM', other.privateKey), pub)).error, /not made by the project/);
  const changed = file(packJson());
  changed[changed.length - 1] ^= 1;
  assert.ok((await P.readEmotePackFile(changed, pub)).error);
  assert.match((await P.readEmotePackFile(file(packJson(), 'PSKN'), pub)).error, /not an emote pack/);
  assert.ok((await P.readEmotePackFile(new Uint8Array(40), pub)).error);
  assert.ok((await P.readEmotePackFile(file(packJson()), '')).error);
});

test('a signed pack with a picture the apps do not draw, or not eight emotes, is damaged', async () => {
  for (const svg of ['<svg><script>alert(1)</script></svg>', '<svg onload="x()"/>', '<svg><image href="https://x/y.png"/></svg>',
    '<svg><text>hi</text></svg>', 'not an svg', '<svg><a href="https://x">x</a></svg>']) {
    const bad = packJson();
    bad.emotes[3].svg = svg;
    assert.match((await P.readEmotePackFile(file(bad), pub)).error, /damaged/, svg);
  }
  assert.match((await P.readEmotePackFile(file(packJson({ emotes: packJson().emotes.slice(1) })), pub)).error, /damaged/);
  assert.match((await P.readEmotePackFile(file(packJson({ id: 'free' })), pub)).error, /not an emote pack/);
  // Checked natively (the phone apps): read without the signature, still checked as a pack
  assert.equal((await P.readEmotePackBody(file(packJson(), 'PSEM', other.privateKey))).pack.id, 'testpack');
});

test('the free pack is the page\'s own; a premium pack\'s pictures and sounds once it is here', async () => {
  assert.equal(P.emotePicture('free', 'gg'), 'img/emotes/free/gg.svg');
  assert.equal(P.emoteSound('free', 'gg'), 'sounds/emotes/free/gg.mp3');
  assert.equal(P.emotePicture('testpack', 'a'), '');
  assert.equal(P.emotePackHere('testpack'), false);
  const told = [];
  const off = P.onEmotePacks((id) => told.push(id));
  P.addEmotePack((await P.readEmotePackFile(file(packJson()), pub)).pack);
  off();
  assert.deepEqual(told, ['testpack']);
  assert.match(P.emotePicture('testpack', 'a'), /^blob:/);
  assert.match(P.emoteSound('testpack', 'h'), /^blob:/);
  assert.equal(P.emotePicture('testpack', 'z'), '');
  // An older version never replaces a newer one
  const before = P.emotePicture('testpack', 'a');
  P.addEmotePack(packJson({ version: 1 }));
  assert.equal(P.emotePicture('testpack', 'a'), before);
});
