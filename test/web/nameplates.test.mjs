// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The nameplates (web/js/nameplates.js): the app draws them with the very same file
// (gui/src/qml/controls/nameplates.mjs, a copy word for word), in JavaScript its engine reads and with
// only what its Canvas has; every plate is whole and draws at any moment of its motion, on a canvas
// with the browser's extras and on one without them (as the app's); a name in its colours.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');
const P = await import(path.join(root, 'web', 'js', 'nameplates.js'));

/** A canvas that only counts what is drawn; `browser` adds what only the browser's canvas has. */
function fakeCanvas(browser) {
  const calls = {};
  const gradient = () => ({ addColorStop(at, colour) { assert.ok(at >= 0 && at <= 1, `stop ${at}`); assert.ok(colour); } });
  const ctx = new Proxy({}, {
    get(target, key) {
      if (key in target) return target[key];
      if (key === 'measureText') return (text) => ({ width: String(text).length * 10 });
      if (['createLinearGradient', 'createRadialGradient'].includes(key)) return gradient;
      if (key === 'createConicGradient') return browser ? gradient : undefined;
      if (key === 'createConicalGradient') return browser ? undefined : gradient;
      if (key === 'ellipse' || key === 'roundRect' || key === 'letterSpacing') return undefined;
      return (...args) => {
        for (const a of args) assert.ok(typeof a !== 'number' || Number.isFinite(a), `${String(key)}(${args.join(', ')})`);
        calls[key] = (calls[key] || 0) + 1;
      };
    },
    set(target, key, value) {
      if (['fillStyle', 'strokeStyle', 'shadowColor'].includes(key)) assert.ok(value !== undefined && value !== null, `${key} unset`);
      target[key] = value;
      return true;
    },
  });
  return { ctx, calls };
}

test('the app draws with the page\'s own file, in words its engine reads', () => {
  const page = read('web/js/nameplates.js');
  assert.equal(read('gui/src/qml/controls/nameplates.mjs'), page, 'copy web/js/nameplates.js to gui/src/qml/controls/nameplates.mjs');
  assert.ok(!/\.\.\.[A-Za-z_({[]/.test(page), 'no spread of objects or arguments (the app\'s engine stops at it)');
  assert.ok(!/ctx\.ellipse\(/.test(page), 'ovals through oval(): the app\'s Canvas takes other numbers');
  assert.match(read('gui/src/qml/qml.qrc'), /<file>controls\/nameplates\.mjs<\/file>/);
  assert.match(read('gui/src/qml/qml.qrc'), /<file>controls\/Nameplate\.qml<\/file>/);
  assert.match(read('gui/src/qml/qml.qrc'), /<file>controls\/NameText\.qml<\/file>/);
});

// Made-up nameplates as the looks server lists them (never one of the project's: those are not open source)
const LISTED = [
  { id: 'test-ring', name: 'Test Ring', ring: ['#112233', '#445566', '#778899'], glow: 'rgba(17, 34, 51, 0.5)', text: ['#ffffff', '#eeeeee'],
    accent: ['#aabbcc'], art: 3 },
  { id: 'test-squares', name: 'Test Squares', style: 'squares', ring: ['#010203', '#040506'], glow: 'rgba(1, 2, 3, 0.4)',
    text: ['#ffffff', '#cccccc', '#999999'], accent: ['#ff0000', '#00ff00', '#0000ff'] },
  { id: 'test-look', name: 'Test Look', look: 'test-look', ring: ['#123456', '#654321'], glow: '#333333', text: ['#444444', '#555555'],
    accent: ['#666666', 'javascript:x'], art: 1, deco: 'from-an-older-list' },
  { id: 'test-earned', name: 'Test Earned', earned: true, style: 'a later style', ring: ['#111111', '#222222'], glow: '#333333',
    text: ['#444444', '#555555'] },
];

test('no nameplate of the project is in the open source: the apps draw what the looks server lists', () => {
  assert.deepEqual(Object.keys(P.NAMEPLATES), [], 'the apps\' own table is empty');
  const page = read('web/js/nameplates.js');
  assert.ok(page.length < 16000, 'the engine only: ring, light, name, the decoration as pictures');
  assert.ok(!/\bDECO\b|function deco|steam\(|laurel\(/.test(page), 'no decoration is drawn by code');
});

test('the apps\' own ids are the same in C++ and on the looks server (no designs, only the names of the ids)', () => {
  const header = read('coplay/include/coplay/nameplates.h');
  const block = /kNameplateIds\[\] = \{([^}]*)\}/.exec(header)[1];
  const ids = [...block.matchAll(/"([a-z-]+)"/g)].map((m) => m[1]);
  const server = read('server/looks/psrpt_looks.php');
  const list = /const PSRPT_LOOKS_PLATES = \[([^\]]*)\]/.exec(server)[1];
  const onServer = [...list.matchAll(/'([a-z-]+)'/g)].map((m) => m[1]);
  assert.deepEqual(onServer, ids);
  const longest = Number(/kMaxNameplateId = (\d+)/.exec(header)[1]);
  assert.ok(ids.every((id) => id.length <= longest));
});

test('the looks server\'s list: checked, kept, an unknown style a plain ring', () => {
  const bad = [
    { id: 'Bad Id', ring: ['#000000', '#111111'], glow: '#000000', text: ['#000000', '#111111'] },
    { id: 'no-colours', ring: ['red'], glow: '#000000', text: ['#000000', '#111111'] },
    'not an object', null,
  ];
  assert.equal(P.addPlates([...LISTED, ...bad]), LISTED.length);
  assert.equal(P.nameplateOf('Bad Id'), null);
  assert.equal(P.nameplateOf('no-colours'), null);
  const ring = P.nameplateOf('test-ring');
  assert.equal(ring.id, 'test-ring');
  assert.equal(ring.art, 3);
  assert.equal(ring.style, '');
  assert.equal(P.nameplateOf('test-squares').style, 'squares');
  assert.equal(P.nameplateOf('test-look').look, 'test-look');
  assert.deepEqual(P.nameplateOf('test-look').accent, ['#666666'], 'only colours');
  assert.ok(!('deco' in P.nameplateOf('test-look')), 'a decoration is a picture, never a name the app draws');
  assert.equal(P.nameplateOf('test-earned').style, '', 'a style this version does not know: the plain ring');
  assert.equal(P.sold('test-earned'), false, 'an earned one is not sold');
  assert.equal(P.sold('test-ring'), true);
  assert.ok(P.allPlates()['test-look']);
  for (const bad2 of ['', 'nope', 'toString', '__proto__', null, undefined, 3]) assert.equal(P.nameplateOf(bad2), null, String(bad2));
});

for (const browser of [true, false]) {
  test(`every listed plate draws at every moment, with and without its pictures (${browser ? 'browser' : 'app'} canvas)`, () => {
    P.addPlates(LISTED);
    const sheet = (r) => ({ img: { sheet: r }, r, cell: Math.ceil(r * P.ROOM), cols: 10, frames: 90, fps: 15, loop: 6 });
    const art = { still: { img: { still: true }, r: 160 }, small: sheet(36), large: sheet(80) };
    for (const p of LISTED.map((x) => P.nameplateOf(x.id))) {
      for (const pictures of [null, art]) {
        for (const t of [P.STILL, 0, 1.3, 7.77, 123.4]) {
          const { ctx, calls } = fakeCanvas(browser);
          P.drawFrame(ctx, p, 100, 100, 40, t, pictures, 2);
          assert.ok((calls.stroke || 0) + (calls.fillRect || 0) > 0, `${p.id} at ${t}: the ring`);
          assert.equal(calls.drawImage || 0, pictures ? 1 : 0, `${p.id} at ${t}: its decoration once, as a picture`);
          assert.equal(calls.save || 0, calls.restore || 0, `${p.id} at ${t}: save and restore pair up`);
        }
      }
    }
  });
}

test('the decoration\'s pictures: the still one when still, the frame of the time when moving, the large sheet when big', () => {
  const drawn = [];
  const ctx = { drawImage: (...a) => drawn.push(a) };
  const sheet = (name, r) => ({ img: name, r, cell: 100, cols: 10, frames: 90, fps: 15, loop: 6 });
  const art = { still: { img: 'still', r: 160 }, small: sheet('small', 36), large: sheet('large', 80) };
  P.drawArt(ctx, art, 50, 50, 20, P.STILL, 1);
  assert.equal(drawn[0][0], 'still');
  assert.deepEqual(drawn[0].slice(1), [50 - 42, 50 - 42, 84, 84], 'ROOM picture radii wide, centred');
  drawn.length = 0;
  P.drawArt(ctx, art, 50, 50, 20, P.STILL + 1, 1);
  assert.equal(drawn[0][0], 'small');
  assert.deepEqual(drawn[0].slice(1, 5), [500, 100, 100, 100], 'frame 15 of the small sheet');
  drawn.length = 0;
  P.drawArt(ctx, art, 50, 50, 30, P.STILL + 6 + 1 / 15, 2);
  assert.equal(drawn[0][0], 'large', 'big on a sharp screen');
  assert.deepEqual(drawn[0].slice(1, 5), [100, 0, 100, 100], 'the loop starts again: frame 1');
  drawn.length = 0;
  P.drawArt(ctx, { still: art.still, small: art.small, large: { img: null, r: 80 } }, 50, 50, 30, P.STILL + 1, 2);
  assert.equal(drawn[0][0], 'small', 'the large sheet only once it is here');
  drawn.length = 0;
  P.drawArt(ctx, null, 50, 50, 30, 2, 1);
  assert.equal(drawn.length, 0);
});

test('a name: its colours with a plate, plain without', () => {
  P.addPlates(LISTED);
  const plain = fakeCanvas(true);
  P.fillName(plain.ctx, null, 'Nova', 10, 10, '#abcdef');
  assert.equal(plain.ctx.fillStyle, '#abcdef');
  assert.equal(plain.calls.fillText, 1);
  const coloured = fakeCanvas(false);
  P.fillName(coloured.ctx, P.nameplateOf('test-ring'), 'Nova', 10, 10);
  assert.equal(coloured.calls.fillText, 1);
  assert.equal(typeof coloured.ctx.fillStyle, 'object', 'a gradient');
  assert.equal(coloured.ctx.shadowColor, 'rgba(17, 34, 51, 0.5)');
});

test('players\' nameplates in the session state, as the app writes them (wear-vectors.json)', async () => {
  const { readState } = await import(path.join(root, 'web', 'js', 'proto.js'));
  const V = JSON.parse(read('test/web/wear-vectors.json'));
  const hex = (h) => Uint8Array.from(h.match(/../g).map((b) => parseInt(b, 16)));
  for (const v of V.states) {
    const s = readState(hex(v.hex));
    assert.ok(s, v.hex.slice(0, 20));
    assert.deepEqual(s.participants.map((p) => p.plate), v.plates);
    assert.equal(s.desktop, v.desktop);
    assert.equal(s.participants[1].look.kind !== 0, v.looks);
  }
  const odd = readState(hex(V.unknown.hex));
  assert.deepEqual(odd.participants.map((p) => p.plate), V.unknown.plates);
  assert.deepEqual(odd.participants[1].wears, ['plate:imp'], 'what the page does not know is left out');
  // Broken after the desktop byte: the players keep their looks and the desktop, without nameplates
  const broken = hex(V.states[2].hex).slice(0, -3);
  const b = readState(broken);
  assert.ok(b && b.desktop === true && b.participants.every((p) => p.plate === ''));
});
