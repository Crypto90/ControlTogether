// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances (docs/entrances.md): their motion is the same in the app and on the page
// (web/js/entrancemotion.js and its QML copy), every frame of every entrance is drawable, the free one's
// drawing and sound are the apps' own and a premium one's only in its signed file (web/js/entrancefiles.js,
// coplay/emotepack.h "PSEN"), which is never an emote pack's nor a skin's.
//
//   node --experimental-default-type=module --test test/web/entrances.test.mjs

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const web = path.join(root, 'web', 'js');
const M = await import(path.join(web, 'entrancemotion.js'));
const F = await import(path.join(web, 'entrancefiles.js'));
const { qmlCopy } = await import(path.join(root, 'scripts', 'emotes', 'copy-motion.mjs'));
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');

const KINDS = new Set(['glow', 'shaft', 'streak', 'ring', 'line', 'confetti', 'dot', 'glint', 'bulb', 'pix', 'heart']);
const LISTS = ['back', 'front', 'gback', 'gmid', 'gfront'];

test('the app moves its entrances with the page\'s own functions', () => {
  assert.equal(read('gui/src/qml/controls/entrancemotion.js'), qmlCopy(read('web/js/entrancemotion.js'), 'entrancemotion.js'));
  const qrc = read('gui/src/qml/qml.qrc');
  assert.ok(qrc.includes('<file>controls/EntranceView.qml</file>') && qrc.includes('<file>controls/entrancemotion.js</file>'));
  assert.match(read('gui/src/qml/controls/qmldir'), /^EntranceView 1\.0 EntranceView\.qml$/m);
});

test('one free entrance and the premium ones; Kindred is earned, never sold', () => {
  assert.deepEqual(M.ENTRANCES.filter((e) => !e.premium).map((e) => e.id), ['hello']);
  assert.deepEqual(M.ENTRANCES.filter((e) => e.earned).map((e) => e.id), ['kindred']);
  assert.ok(M.entranceEarned('kindred') && !M.entranceEarned('royal') && !M.entranceEarned('nope'));
  assert.equal(M.entranceOf('nope').id, 'hello');
  for (const e of M.ENTRANCES) {
    assert.match(e.id, /^[a-z0-9-]{1,32}$/);
    assert.match(e.color, /^#[0-9a-f]{6}$/);
    assert.ok(e.plate.w > 4 && e.plate.h > 0.9, e.id);
  }
});

test('every frame of every entrance can be drawn, the same each time, and nothing before or after', () => {
  for (const e of M.ENTRANCES) {
    const art = new Set();
    for (let t = 0; t <= M.ENTRANCE_SECONDS; t += 1 / 30) {
      const f = M.entranceFrame(e.id, t, 7, 'Mia', '#ff5fa2');
      assert.doesNotMatch(JSON.stringify(f), /NaN|Infinity/, `${e.id} at ${t.toFixed(2)}`);
      assert.equal(f.title.letters.length, 3);
      for (const list of LISTS) {
        for (const p of f[list]) {
          if (p.a) art.add(p.a);
          else assert.ok(KINDS.has(p.k), `${e.id}: a piece of kind ${p.k}`);
        }
      }
      art.add(f.plate.a);
      for (const g of f.plate.ghosts) art.add(g.a);
    }
    assert.deepEqual(M.entranceFrame(e.id, 1.234, 5, 'Leo', '#34d399'), M.entranceFrame(e.id, 1.234, 5, 'Leo', '#34d399'));
    for (const t of [-0.1, M.ENTRANCE_SECONDS + 0.1]) {
      const f = M.entranceFrame(e.id, t, 1, 'Leo', '#34d399');
      assert.equal(f.group.o + f.plate.o + f.avatar.o + f.title.o, 0);
    }
    // The free one draws only what the apps ship; a premium one only what its maker draws
    if (e.id === 'hello') {
      for (const a of art) assert.ok(fs.existsSync(path.join(root, 'web', 'img', 'entrances', 'hello', a + '.svg')), a);
    }
  }
});

test('names of any length and script: letters by code point, the pixel font where it can', () => {
  const f = M.entranceFrame('warp', 1.5, 1, 'Zoë 🎮', '#5ff0ff');
  assert.equal(f.title.letters.length, Array.from('Zoë 🎮').length);
  assert.equal(M.entranceFrame('pixel', 1.5, 1, 'Leo 2', '#fff').title.font, 'pixel');
  assert.equal(M.entranceFrame('pixel', 1.5, 1, 'Zoë', '#fff').title.font, 'sans');
  assert.ok(M.pixelReady('ABC xyz 019 -.!?') && !M.pixelReady('ü'));
  const p = M.pixelText('AB');
  assert.equal(p.w, 11);
  assert.ok(p.letters[0].cells.length > 10 && p.letters[1].x === 6);
  assert.equal(M.entranceFrame('hello', 1, 1, '', '#fff').title.letters.length, 0);
});

test('the free entrance\'s drawing and sound are the apps\' own; a premium one\'s are in its signed file only', () => {
  assert.ok(fs.existsSync(path.join(root, 'web', 'img', 'entrances', 'hello', 'plate.svg')));
  assert.ok(fs.statSync(path.join(root, 'web', 'sounds', 'entrances', 'hello.mp3')).size > 20000);
  assert.deepEqual(fs.readdirSync(path.join(root, 'web', 'img', 'entrances')), ['hello']);
  assert.deepEqual(fs.readdirSync(path.join(root, 'web', 'sounds', 'entrances')), ['hello.mp3']);
  assert.doesNotMatch(read('web/img/entrances/hello/plate.svg'), /<filter|<mask|<text|<style|clip-path/);
  assert.equal(F.entranceArtUrl('hello', 'plate'), 'img/entrances/hello/plate.svg');
  assert.equal(F.entranceSound('hello'), 'sounds/entrances/hello.mp3');
  assert.ok(F.entranceReady('hello') && !F.entranceReady('royal'));
});

// ---------------------------------------------------------------- the signed files

const keys = crypto.generateKeyPairSync('ed25519');
const pub = keys.publicKey.export({ format: 'jwk' }).x;
const other = crypto.generateKeyPairSync('ed25519');
const SVG = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 560 120"><rect width="560" height="120" rx="20" fill="#3a1640"/></svg>';

function entranceJson(over = {}) {
  return { format: 1, id: 'royal', name: 'Royal', version: 2, licence: 'test', art: { plate: SVG, crown: SVG }, sound: Buffer.from('ID3 not really').toString('base64'), ...over };
}

function file(json, magic = 'PSEN', key = keys.privateKey) {
  const body = Buffer.from(JSON.stringify(json), 'utf8');
  const len = Buffer.alloc(4);
  len.writeUInt32BE(body.length);
  const packed = Buffer.concat([len, zlib.deflateSync(body)]);
  const head = Buffer.concat([Buffer.from(magic, 'latin1'), Buffer.from([1])]);
  const sig = crypto.sign(null, Buffer.concat([head, packed]), key);
  return new Uint8Array(Buffer.concat([head, sig, packed]));
}

test('an entrance the project signed is read with its drawings and sound', async () => {
  const r = await F.readEntranceFile(file(entranceJson()), pub);
  assert.equal(r.error, undefined);
  assert.equal(r.entrance.id, 'royal');
  assert.deepEqual(Object.keys(r.entrance.art), ['plate', 'crown']);
});

test('never an entrance signed by anybody else, changed since, an emote pack or a skin', async () => {
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSEN', other.privateKey), pub)).error, /not made by the project/);
  const changed = file(entranceJson());
  changed[changed.length - 1] ^= 1;
  assert.ok((await F.readEntranceFile(changed, pub)).error);
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSEM'), pub)).error, /not an entrance/);
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSKN'), pub)).error, /not an entrance/);
  assert.ok((await F.readEntranceFile(file(entranceJson()), '')).error);
  assert.ok((await F.readEntranceFile(new Uint8Array(30), pub)).error);
});

test('a signed entrance with a drawing the apps do not draw, no plate or the free one\'s id is refused', async () => {
  for (const svg of ['<svg><script>alert(1)</script></svg>', '<svg onload="x()"/>', '<svg><image href="https://x/y.png"/></svg>',
    '<svg><text>hi</text></svg>', 'not an svg', '<svg><g clip-path="url(#c)"/></svg>']) {
    assert.match((await F.readEntranceFile(file(entranceJson({ art: { plate: svg } })), pub)).error, /damaged/, svg);
  }
  assert.match((await F.readEntranceFile(file(entranceJson({ art: { crown: SVG } })), pub)).error, /damaged/);
  assert.match((await F.readEntranceFile(file(entranceJson({ art: { plate: SVG, 'Bad Name': SVG } })), pub)).error, /damaged/);
  assert.match((await F.readEntranceFile(file(entranceJson({ id: 'hello' })), pub)).error, /not an entrance/);
  assert.match((await F.readEntranceFile(file(entranceJson({ sound: 3 })), pub)).error, /damaged/);
  // Checked natively (the phone apps): read without the signature, still checked as an entrance
  assert.equal((await F.readEntranceBody(file(entranceJson(), 'PSEN', other.privateKey))).entrance.id, 'royal');
});

test('an entrance\'s drawings and sound once it is here; those waiting are told', async () => {
  globalThis.URL.createObjectURL ??= () => 'blob:x';
  const told = [];
  const off = F.onEntrances((id) => told.push(id));
  assert.equal(F.entranceArtUrl('royal', 'plate'), '');
  F.addEntrance((await F.readEntranceFile(file(entranceJson()), pub)).entrance);
  off();
  assert.deepEqual(told, ['royal']);
  assert.ok(F.entranceReady('royal'));
  assert.ok(F.entranceArtUrl('royal', 'crown').startsWith('blob:'));
  assert.equal(F.entranceArtUrl('royal', 'nope'), '');
  assert.ok(F.entranceSound('royal').startsWith('blob:'));
});

// ---------------------------------------------------------------- who arrives (web/js/hud.js)

const { Hud } = await import(path.join(web, 'hud.js'));

/** The part of a Hud that notice() uses: players, who was there, its settings, notes and entrances. */
function display(cfg) {
  const h = Object.create(Hud.prototype);
  h.players = [];
  h.shared = false;
  h.known = null;
  h.knownReady = false;
  Object.defineProperty(h, 'cfg', { value: cfg, writable: true });
  h.notes = [];
  h.toast = (text) => h.notes.push(text);
  h.plays = [];
  h.entrances = { play: (who) => h.plays.push(who) };
  h.see = (players) => {
    h.players = players;
    h.shared = players.length > 0;
    h.notice();
  };
  return h;
}

const ALEX = { slot: 0, name: 'Alex', avatarUrl: 'a.jpg' };
const MIA = { slot: 1, name: 'Mia', avatarUrl: 'm.jpg', entrance: 'royal' };
const LEO = { slot: 2, name: 'Leo' };

test('who comes in after us arrives in their entrance, Pop in unless they wear another; nobody who was there', () => {
  const h = display({ notices: true, entrances: true });
  h.see([ALEX, LEO]);
  assert.deepEqual(h.plays, [], 'everybody who was there when we came in');
  h.see([ALEX, LEO, MIA]);
  assert.equal(h.plays.length, 1);
  assert.equal(h.plays[0].entrance, 'royal');
  assert.equal(h.plays[0].name, 'Mia');
  assert.equal(h.plays[0].picture, 'm.jpg');
  assert.match(h.plays[0].accent, /^#[0-9a-f]{6}$/);
  assert.deepEqual(h.notes, [], 'the entrance says who came: no note as well');
  h.see([ALEX, MIA]);
  assert.deepEqual(h.notes, ['Leo left']);
  h.see([ALEX, MIA, LEO]);
  assert.equal(h.plays[1].entrance, 'hello');
});

test('entrances switched off: the note says who came, as before; with notes off too, nothing', () => {
  const h = display({ notices: true, entrances: false });
  h.see([ALEX]);
  h.see([ALEX, MIA]);
  assert.deepEqual(h.plays, []);
  assert.deepEqual(h.notes, ['Mia joined']);
  const quiet = display({ notices: false, entrances: false });
  quiet.see([ALEX]);
  quiet.see([ALEX, MIA]);
  assert.deepEqual(quiet.plays, []);
  assert.deepEqual(quiet.notes, []);
  // The Nothing look keeps entrances off
  assert.equal(read('web/js/presets.js').includes("notices: false, entrances: false"), true);
});

test('a look\'s own words stand over its name, also in an approved scene that has words of its own', () => {
  const list = [
    { id: 'testquest', name: 'Test Quest', look: 'testquest', style: 'pixel', sub: 'Press start', plate: { w: 5.9, h: 1.4 } },
    { id: 'testforge', name: 'Test Forge', look: 'testforge', style: 'ember', sub: 'Fresh from the forge', plate: { w: 5.9, h: 1.4 } },
  ];
  M.setEntranceData(list);
  try {
    for (const e of list) {
      for (const t of [0.5, 1.5, 3]) assert.equal(M.entranceFrame(e.id, t, 1, 'Nova').title.sub.text, e.sub.toUpperCase());
    }
  } finally {
    M.setEntranceData([]);
  }
});
