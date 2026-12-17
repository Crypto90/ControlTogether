// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Choosing one's entrance and wearing it (docs/entrances.md "Choosing and wearing one"): the item
// "entrance:<id>" as coplay writes and reads it (wear-vectors.json), a supporter's Hello from the page with
// it, the page's rule (Pop in, or a supporter's every one but Kindred), the list to choose from, and every
// app passing the entrance a player arrives in on to its display.
//
//   node --experimental-default-type=module --test test/web/entrance-choice.test.mjs

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');
const P = await import(path.join(root, 'web', 'js', 'proto.js'));
const M = await import(path.join(root, 'web', 'js', 'entrancemotion.js'));
const C = await import(path.join(root, 'web', 'js', 'entrancechooser.js'));
const { SkinsDialog } = await import(path.join(root, 'web', 'js', 'skinsdialog.js'));
const V = JSON.parse(read('test/web/wear-vectors.json'));
const unhex = (h) => Uint8Array.from(h.match(/../g).map((b) => parseInt(b, 16)));
const hex = (b) => Buffer.from(b).toString('hex');

test('an entrance is worn as "entrance:<id>", by its form; Pop in never, and Kindred only with its proof', () => {
  for (const item of ['entrance:royal', 'entrance:kindred', 'entrance:coffee-house', 'entrance:a1']) assert.ok(P.validWearItem(item), item);
  for (const item of ['entrance:hello', 'entrance:', 'entrance:-x', 'entrance:Royal', 'Entrance:royal', `entrance:${'a'.repeat(33)}`]) {
    assert.ok(!P.validWearItem(item), item);
  }
  assert.ok(P.wearNeedsProof('entrance:kindred') && P.wearNeedsProof('plate:kindred'));
  assert.ok(!P.wearNeedsProof('entrance:royal') && !P.wearNeedsProof('plate:aurora'));
});

test('the entrance everybody arrives in, in the session state as coplay writes it (wear-vectors.json)', () => {
  const s = P.readState(unhex(V.entrances.hex));
  assert.ok(s);
  assert.deepEqual(s.participants.map((p) => p.entrance), V.entrances.entrances);
  assert.deepEqual(s.participants.map((p) => p.plate), V.entrances.plates);
  // A state without any: everybody in Pop in
  const plain = P.readState(unhex(V.states[4].hex));
  assert.ok(plain.participants.every((p) => p.entrance === ''));
  // A state of a host that knows only nameplates reads as before
  assert.ok(P.readState(unhex(V.states[0].hex)).participants.every((p) => p.entrance === ''));
});

test('a supporter\'s Hello from the page carries the entrance after the supporter\'s proof, as coplay writes it', () => {
  const base = { nonce: new Uint8Array(16), want: 7, controller: 1, name: 'Ann', avatar: null, media: 0, battery: 255,
    playerId: unhex('0102030405060708') };
  const frame = (o) => hex(P.helloFrame(Object.assign({}, base, o)).subarray(2));
  const sig = new Uint8Array(64).fill(0x11);
  const supporter = { supporterProof: 'psrpt-o1.abc.def', supporterSig: sig };
  // Kindred is never a supporter's: left out; what the page does not know neither
  assert.equal(frame({ ...supporter, wears: ['entrance:royal', 'entrance:kindred', 'hat:top'] }), V.helloEntrance);
  // Without the supporter's proof the page wears nothing (it has no proofs of its own)
  assert.equal(frame({ wears: ['entrance:royal'] }), frame({}));
  // Without an entrance, the supporter's Hello as before
  assert.equal(frame({ ...supporter, wears: [] }), frame(supporter));
  assert.ok(V.helloEntrance.startsWith(frame(supporter)));
});

test('the apps\' C++ knows the entrances to wear by their ids, Kindred never sold, as the page does', () => {
  const header = read('coplay/include/coplay/entrances.h');
  const block = /kEntranceIds\[\] = \{([^}]*)\}/.exec(header)[1];
  const ids = [...block.matchAll(/"([a-z-]+)"/g)].map((m) => m[1]);
  // every entrance but Pop in comes as data now (entrancemotion.js knows Pop in only); the host keeps their ids
  assert.ok(!ids.includes('hello') && ids.includes('kindred'));
  assert.deepEqual(M.ENTRANCES.map((e) => e.id), ['hello']);
  assert.match(header, /return id != "kindred";/);
  assert.ok(ids.every((id) => M.entranceEarned(id) === (id === 'kindred')));
  assert.match(header, /kFreeEntranceId\[\] = "hello"/);
});

test('what one chooses from: Pop in\'s place, those of no look in the server\'s order, then the looks\' own by name', () => {
  const list = C.wearableEntrances([
    { id: 'royal', name: 'Royal', kofi: 'ABC123' },
    { id: 'kindred', name: 'Kindred', earned: true },
    { id: 'winter-cabin', name: 'Winter Cabin', look: 'winter-cabin', kofi: 'k1' },
    { id: 'coffee-house', name: 'Coffee House', look: 'coffee-house' },
    { id: 'coffee-house', name: 'Twice' },
    { id: 'hello', name: 'Pop in' },
    { id: '../up', name: 'Escape' },
    null,
  ]);
  assert.deepEqual(list.map((e) => e.id), ['royal', 'kindred', 'coffee-house', 'winter-cabin']);
  assert.equal(list.find((e) => e.id === 'royal').kofi, 'abc123');
  assert.equal(list.find((e) => e.id === 'kindred').earned, true);
  assert.deepEqual(list.find((e) => e.id === 'winter-cabin'), { id: 'winter-cabin', name: 'Winter Cabin', earned: false, look: 'winter-cabin', kofi: 'k1' });
  assert.ok(C.entranceIdForm('royal') && !C.entranceIdForm('hello') && !C.entranceIdForm('') && !C.entranceIdForm('A'));
});

test('on the page: Pop in, or as a supporter every entrance but Kindred; never one the server marks earned', () => {
  const store = new Map();
  const skins = { supporter: false, get: (k, f) => (store.has(k) ? store.get(k) : f), set: (k, v) => store.set(k, v) };
  const dialog = new SkinsDialog({ addEventListener() {} }, null, skins, { onChange() {} });
  skins.set(C.KEY_ENTRANCE, 'royal');
  assert.equal(dialog.entrance, '', 'not a supporter: Pop in');
  skins.supporter = true;
  assert.equal(dialog.entrance, 'royal');
  skins.set(C.KEY_ENTRANCE, 'kindred');
  assert.equal(dialog.entrance, '', 'Kindred needs its proof, which the page has not');
  dialog.listedEntrances = [{ id: 'friends-only', earned: true }, { id: 'coffee-house', look: 'coffee-house' }];
  skins.set(C.KEY_ENTRANCE, 'friends-only');
  assert.equal(dialog.entrance, '');
  skins.set(C.KEY_ENTRANCE, 'coffee-house');
  assert.equal(dialog.entrance, 'coffee-house');
  skins.set(C.KEY_ENTRANCE, 'hello');
  assert.equal(dialog.entrance, '', 'Pop in is no entrance to wear');
});

test('every app hands the entrance a player arrives in to its display, as the host checked it', () => {
  // The page and the phones' display (hud.js arrive(p) plays p.entrance)
  assert.match(read('web/js/app.js'), /entrance: p\.entrance \|\| ''/);
  assert.match(read('web/js/app.js'), /wears: \(\) => \{/);
  assert.match(read('web/js/hudapp.js'), /entrance: typeof p\.entrance === 'string' \? p\.entrance : ''/);
  // The phones' core: a guest's state and a host's
  assert.match(read('mobile/core/src/ctmobile.cpp'), /"entrance\\":" \+ Quote\(WornOf\(p\.wears, "entrance"\)\)/);
  assert.match(read('mobile/core/src/cthost.cpp'), /"entrance\\":" \+ Js\(WornOf\(g\.wears, "entrance"\)\)/);
  // The desktop app: its guests and its host (StreamHud.qml arrive(p)), and OBS (overlay.js)
  const desktop = read('gui/src/streamsession_coplay.cpp');
  assert.equal((desktop.match(/\["entrance"\] = QString::fromStdString\(coplay::WornOf\(/g) || []).length, 3);
  assert.match(desktop, /o\["entrance"\] = p\.value\("entrance"\)\.toString\(\);/);
  // Chosen in each app under Settings › Your style, below the nameplate (Controller skins links there)
  const page = read('gui/src/qml/settings/StylePage.qml');
  assert.ok(page.indexOf('title: qsTr("Entrance")') > page.indexOf('title: qsTr("Nameplate")'));
  assert.match(page, /page\.skins\.setEntrance\(/);
  assert.match(read('gui/src/qml/settings/SkinsPage.qml'), /page\.openPage\("style"/);
  const looks = read('web/js/looksapp.js');
  assert.match(looks, /this\.platesGroup\(\), this\.entrancesGroup\(\), this\.emotesGroup\(\)/);
  assert.match(looks, /call\('setEntrance', \{ id \}\)/);
  assert.match(looks, /call\('openSettings', \{ page: 'style' \}\)/);
  // The page: its own Your style takes the entrance group of Controller skins' dialog
  assert.match(read('web/js/app.js'), /entrances: \(\) => skinsDialog\.entrancesGroup\(\)/);
  assert.match(read('web/js/skinsdialog.js'), /this\.styleLinkGroup\(\)/);
});
