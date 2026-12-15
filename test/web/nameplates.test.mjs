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

test('24 nameplates to buy and Kindred in the apps, each whole', () => {
  const ids = Object.keys(P.NAMEPLATES);
  assert.equal(ids.length, 25);
  assert.equal(ids.indexOf('kindred'), 24, 'the 24 first, then Kindred');
  assert.deepEqual(ids.filter((id) => !P.sold(id)), ['kindred'], 'only Kindred is never sold');
  for (const id of ids) {
    const p = P.NAMEPLATES[id];
    assert.match(id, /^[a-z]+(-[a-z]+)*$/, id);
    assert.ok(p.name && typeof p.name === 'string', `${id} name`);
    assert.ok(Array.isArray(p.ring) && p.ring.length >= 2, `${id} ring`);
    assert.ok(Array.isArray(p.text) && p.text.length >= 2 && p.text.length <= 3, `${id} text colours`);
    assert.ok(p.glow, `${id} glow`);
    assert.ok(Array.isArray(p.accent) && p.accent.length >= 1, `${id} accent`);
  }
  assert.equal(new Set(ids.map((id) => P.NAMEPLATES[id].name)).size, ids.length, 'names differ');
});

test('the apps\' C++ knows the same ids, in the same order', () => {
  const header = read('coplay/include/coplay/nameplates.h');
  const block = /kNameplateIds\[\] = \{([^}]*)\}/.exec(header)[1];
  const ids = [...block.matchAll(/"([a-z-]+)"/g)].map((m) => m[1]);
  assert.deepEqual(ids, Object.keys(P.NAMEPLATES));
  const longest = Number(/kMaxNameplateId = (\d+)/.exec(header)[1]);
  assert.ok(ids.every((id) => id.length <= longest));
});

test('nameplateOf: a known id, nothing else', () => {
  assert.equal(P.nameplateOf('aurora').id, 'aurora');
  assert.equal(P.nameplateOf('aurora').name, P.NAMEPLATES.aurora.name);
  for (const bad of ['', 'nope', 'toString', '__proto__', null, undefined, 3]) assert.equal(P.nameplateOf(bad), null, String(bad));
  assert.ok(!('id' in P.NAMEPLATES.aurora), 'the table itself stays as it is');
});

for (const browser of [true, false]) {
  test(`every plate draws at every moment (${browser ? 'browser' : 'app'} canvas)`, () => {
    for (const id of Object.keys(P.NAMEPLATES)) {
      const plate = P.nameplateOf(id);
      for (const t of [0, 0.6, 1.3, 7.77, 123.4]) {
        const { ctx, calls } = fakeCanvas(browser);
        P.drawFrame(ctx, plate, 100, 100, 40, t);
        assert.ok((calls.stroke || 0) + (calls.fill || 0) + (calls.fillRect || 0) > 0, `${id} at ${t} draws`);
        assert.equal(calls.save || 0, calls.restore || 0, `${id} at ${t}: save and restore pair up`);
      }
    }
  });
}

test('a name: its colours with a plate, plain without', () => {
  const plain = fakeCanvas(true);
  P.fillName(plain.ctx, null, 'Nova', 10, 10, '#abcdef');
  assert.equal(plain.ctx.fillStyle, '#abcdef');
  assert.equal(plain.calls.fillText, 1);
  const coloured = fakeCanvas(false);
  P.fillName(coloured.ctx, P.nameplateOf('neon'), 'Nova', 10, 10);
  assert.equal(coloured.calls.fillText, 1);
  assert.equal(typeof coloured.ctx.fillStyle, 'object', 'a gradient');
  assert.equal(coloured.ctx.shadowColor, P.NAMEPLATES.neon.glow);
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

test('the looks\' own nameplates come as data from the looks server, drawn with a decoration the app knows', () => {
  const served = ['steam', 'prism', 'route', 'geode', 'trails', 'plumes', 'lanterns', 'corona', 'hazard', 'kites', 'clover', 'powder', 'eggs', 'azulejo', 'honeycomb', 'tulips', 'bluebells', 'balloons', 'lotus', 'citrus', 'ferns', 'icing', 'beacon', 'flowercrown', 'synthwave', 'peaks', 'fireflies', 'planet', 'artdeco', 'branch', 'jellies', 'blinds', 'matrix', 'raindrops', 'dunes', 'gumballs', 'nebula', 'gears', 'curtains', 'mirrorball', 'storm', 'chrome', 'lagoon', 'rosewindow', 'cabin', 'pumpkins', 'comic', 'puzzleday', 'puzzlenight', 'acehearts', 'acediamonds', 'aceclubs', 'acespades', 'seethrough', 'cartridge', 'woodgrain', 'arcadedeck', 'forge', 'carbon', 'holofoil', 'pixelcastle'].map((deco, i) => ({
    id: `look-${deco}`, name: `Look ${i}`, look: `look-${deco}`, deco, ring: ['#f8e8d0', '#d9955a', '#7a4a24'],
    glow: 'rgba(217, 149, 90, 0.55)', text: ['#ffe4c8', '#e8b27a'], accent: ['#f8e8d0', '#5a3418', '#3f9a6a', '#4cc9ff', '#9d8bff', '#ffd166'] }));
  const bad = [
    { id: 'aurora', name: 'Not the apps\' own', ring: ['#000000', '#111111'], glow: '#000000', text: ['#000000', '#111111'] },
    { id: 'Bad Id', ring: ['#000000', '#111111'], glow: '#000000', text: ['#000000', '#111111'] },
    { id: 'no-colours', ring: ['red'], glow: '#000000', text: ['#000000', '#111111'] },
    'not an object', null,
  ];
  assert.equal(P.addPlates([...served, ...bad, { id: 'new-deco', name: 'Newer', deco: 'from-a-later-app', ring: ['#123456', '#654321'],
    glow: 'rgba(0, 0, 0, 0.5)', text: ['#ffffff', '#eeeeee'], earned: true }]), served.length + 1);
  assert.equal(P.nameplateOf('aurora').name, 'Aurora', 'the apps\' own stay theirs');
  assert.equal(P.nameplateOf('Bad Id'), null);
  assert.equal(P.nameplateOf('no-colours'), null);
  assert.equal(P.nameplateOf('look-steam').look, 'look-steam');
  assert.equal(P.nameplateOf('new-deco').deco, '', 'a decoration this version does not know: the ring alone');
  assert.equal(P.sold('new-deco'), false, 'an earned one is not sold');
  assert.ok(P.allPlates()['look-prism']);
  for (const browser of [true, false]) {
    for (const p of [...served.map((x) => P.nameplateOf(x.id)), P.nameplateOf('new-deco')]) {
      for (const t of [0, 0.6, 2.1, 9.9]) {
        const { ctx, calls } = fakeCanvas(browser);
        P.drawFrame(ctx, p, 100, 100, 40, t);
        assert.ok((calls.stroke || 0) + (calls.fill || 0) > 0, `${p.id} at ${t}`);
        assert.equal(calls.save || 0, calls.restore || 0, `${p.id} at ${t}: save and restore pair up`);
      }
    }
  }
});
