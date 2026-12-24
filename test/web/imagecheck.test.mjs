// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures from somebody else on the page (web/js/imagecheck.js): only a JPEG, PNG or WebP of a sane size, by its
// first bytes, gets an address an <img> or a style sheet can show. The same samples and answers as the app's own check
// (coplay/include/coplay/imagecheck.h), written by test/web/image-vectors.cpp.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';

import * as I from '../../web/js/imagecheck.js';
import * as P from '../../web/js/proto.js';
import { Session } from '../../web/js/session.js';

const V = JSON.parse(fs.readFileSync(new URL('./image-vectors.json', import.meta.url), 'utf8'));
const unhex = (h) => Uint8Array.from((h.match(/../g) || []).map((b) => parseInt(b, 16)));
const sample = (name) => unhex(V.pictures.find((p) => p.name === name).hex);

test('each sample as the app\'s check has it: format, size, a picture or not, a webcam\'s or not', () => {
  assert.equal(I.MAX_IMAGE_SIDE, V.side);
  assert.equal(I.MAX_CAM_SIDE, V.camSide);
  assert.ok(V.pictures.length > 30);
  for (const p of V.pictures) {
    const b = unhex(p.hex);
    const head = I.readImageHead(b);
    if (p.format) assert.deepEqual(head, { format: p.format, width: p.width, height: p.height }, p.name);
    else assert.equal(head, null, p.name);
    assert.equal(I.saneImage(b), p.picture ? p.format : '', p.name);
    assert.equal(I.saneImage(b, I.MAX_CAM_SIDE), p.cam ? p.format : '', p.name);
    // From the middle of a larger buffer, as pictures come out of a message
    const inside = new Uint8Array(b.length + 9).fill(0xff);
    inside.set(b, 5);
    assert.equal(I.saneImage(inside.subarray(5, 5 + b.length)), p.picture ? p.format : '', p.name);
    // Cut off anywhere: nothing thrown, and no other size
    for (let n = 0; n < b.length; n += 3) {
      const cut = I.readImageHead(b.slice(0, n));
      if (cut) assert.deepEqual([cut.width, cut.height], [p.width, p.height], p.name);
    }
  }
  for (const none of [null, undefined, '', 'ffd8ff', [0xff, 0xd8, 0xff], new ArrayBuffer(40)]) assert.equal(I.saneImage(none), '');
});

test('the addresses a picture gets name what it is', () => {
  const text = (name) => Buffer.from(sample(name)).toString('base64');
  assert.equal(I.pictureUrl(text('a player\'s picture')), `data:image/jpeg;base64,${text('a player\'s picture')}`);
  assert.ok(I.pictureUrl(text('a PNG')).startsWith('data:image/png;base64,'));
  assert.ok(I.pictureUrl(text('a WebP of kind \'L\'')).startsWith('data:image/webp;base64,'));
  for (const name of ['a WebP too wide, kind \'L\'', 'a PNG too high', 'one wider', 'an SVG', 'a GIF', 'nothing']) assert.equal(I.pictureUrl(text(name)), '', name);
  const good = text('a player\'s picture');
  for (const wrong of [null, 5, `${good}")`, `${good}====`, ` ${good}`, good.slice(0, 7)]) assert.equal(I.pictureUrl(wrong), '');

  assert.equal(I.pictureBlob(sample('a PNG')).type, 'image/png');
  assert.equal(I.pictureBlob(sample('one wider')), null);
  assert.equal(I.pictureBlob(sample('one wider'), I.MAX_CAM_SIDE).type, 'image/jpeg');

  assert.ok(I.SAFE_PICTURE.test(I.pictureUrl(text('a WebP of kind \' \''))) && I.SAFE_PICTURE.test('blob:https://play.example/1-2'));
  for (const no of ['data:image/svg+xml;base64,AAAA', 'data:image/gif;base64,AAAA', 'https://elsewhere.example/a.jpg', `data:image/jpeg;base64,AAAA");`]) {
    assert.ok(!I.SAFE_PICTURE.test(no), no);
  }
});

test('a player\'s picture in a session: whatever came under its name, only a sane one is handed out as a picture', async () => {
  for (const [name, fine] of [['a player\'s picture', true], ['a PNG', true], ['a PNG too wide', false], ['an SVG', false]]) {
    const data = sample(name);
    const hash = Uint8Array.from(createHash('sha256').update(data).digest().subarray(0, 8));
    const ref = { valid: true, hash, size: data.length };
    let came = null;
    const arrived = new Promise((r) => (came = r));
    const s = new Session({ secret: new Uint8Array(16) }, { onBlob: () => came() });
    s.wantBlob(ref);
    s.onBlobChunk({ hash, totalSize: data.length, index: 0, data });
    await arrived;
    assert.equal(s.pictureBytes(ref) !== null, fine, name);
    // A skin's file or a list of songs is no picture, and is there all the same
    assert.deepEqual(s.blob(ref), data);
    assert.equal(s.pictureBytes({ valid: false }), null);
  }
  assert.ok(P.MAX_AVATAR_SIZE > 0);
});

test('the page shows pictures of others only through the check', () => {
  // Every place that makes an address for a picture from bytes, or reads one that came as text
  const app = fs.readFileSync(new URL('../../web/js/app.js', import.meta.url), 'utf8');
  const made = app.split('\n').filter((l) => /createObjectURL\((?!blob\))/.test(l)).map((l) => l.trim());
  // Those that are left are one's own picture
  assert.ok(made.length > 0 && made.every((l) => /avatar\.data/.test(l)), made.join('\n'));
  const client = fs.readFileSync(new URL('../../web/js/friends/client.js', import.meta.url), 'utf8');
  assert.equal((client.match(/data:image\//g) || []).length, 1, 'the one of cleanEmbed()');
});
