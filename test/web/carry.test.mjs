// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Bringing a browser's page data from the page's old address to its new one (web/js/carry.js):
// which addresses, what is read and written, what a message must be to count, and that a try can
// be repeated. The friends' part (friendsBundle, carryIn) is in friends-client.test.mjs, the two
// addresses in a real browser in test/web/carry-two-origins.mjs.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  CARRY_KEY, CARRY_PAGE, carryMessage, carryOrigins, carryUrl, isEmpty, isNonce, isTaken, mergeRecent, newNonce,
  offersCarry, readCarry, readFriendsState, readKept, summary, summaryText, takenMessage, writeKept,
} from '../../web/js/carry.js';
import { OLD_PAGE_URL, PAGE_URL } from '../../web/js/servers.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.resolve(here, '..', '..', 'web');

/** localStorage as a browser has it, with a way to make it full. */
class Storage {
  #map = new Map();
  full = false;

  get length() {
    return this.#map.size;
  }

  key(i) {
    return [...this.#map.keys()][i] ?? null;
  }

  getItem(k) {
    return this.#map.has(k) ? this.#map.get(k) : null;
  }

  setItem(k, v) {
    if (this.full) throw new Error('QuotaExceededError');
    this.#map.set(k, String(v));
  }

  removeItem(k) {
    this.#map.delete(k);
  }

  entries() {
    return Object.fromEntries(this.#map);
  }
}

const NONCE = 'AbCdEfGhIjKlMnOpQrStUv';

test('the two addresses: the new one takes, the old one hands over', () => {
  assert.equal(PAGE_URL, 'https://play.controltogether.com/');
  assert.equal(OLD_PAGE_URL, 'https://play.gamernova.net/');
  assert.deepEqual(carryOrigins(PAGE_URL, OLD_PAGE_URL), { from: 'https://play.gamernova.net', to: 'https://play.controltogether.com' });
  // A page with one address (a fork) brings nothing over
  assert.equal(carryOrigins(PAGE_URL, PAGE_URL), null);
  assert.equal(carryOrigins(PAGE_URL, ''), null);
  assert.equal(carryOrigins('https://example.org/play/', 'javascript:alert(1)'), null);
  assert.equal(carryUrl(OLD_PAGE_URL, NONCE), `https://play.gamernova.net/${CARRY_PAGE}#${NONCE}`);
  // Under a folder too, as on GitHub Pages
  assert.equal(carryUrl('https://crypto90.github.io/ControlTogether/', NONCE), `https://crypto90.github.io/ControlTogether/carry.html#${NONCE}`);
  assert.ok(fs.existsSync(path.join(web, CARRY_PAGE)));
});

test('a word for each try: 16 random bytes, and nothing else counts as one', () => {
  const a = newNonce();
  const b = newNonce();
  assert.ok(isNonce(a) && isNonce(b) && a !== b);
  assert.equal(newNonce(() => new Uint8Array(16).fill(0xff)), '_____________________w');
  for (const bad of ['', 'short', `${NONCE}x`, 'AbCdEfGhIjKlMnOpQrSt/v', null, 42, undefined]) assert.ok(!isNonce(bad), String(bad));
});

test('the offer: only at the new address, not in a frame, while friends are off and nothing was done', () => {
  const origins = carryOrigins(PAGE_URL, OLD_PAGE_URL);
  const storage = new Storage();
  const at = (origin, framed = false) => offersCarry({ origin, framed, storage, origins });
  assert.ok(at('https://play.controltogether.com'));
  assert.ok(!at('https://play.gamernova.net'));
  assert.ok(!at('https://crypto90.github.io'));
  assert.ok(!at('https://play.controltogether.com', true));
  assert.ok(!offersCarry({ origin: 'https://play.controltogether.com', framed: false, storage, origins: null }));
  // Settings of its own do not stop it (they are put together, or replaced by the old ones)
  storage.setItem('psrpt.name', 'Here');
  assert.ok(at('https://play.controltogether.com'));
  // Friends of its own do: one identity per device
  storage.setItem('psrpt.friends', '1');
  assert.ok(!at('https://play.controltogether.com'));
  storage.removeItem('psrpt.friends');
  for (const done of ['done', 'none', 'no']) {
    storage.setItem(CARRY_KEY, done);
    assert.ok(!at('https://play.controltogether.com'), done);
  }
  // A storage the browser blocks: no offer that could not be kept
  const blocked = { getItem() { throw new Error('SecurityError'); } };
  assert.ok(!offersCarry({ origin: 'https://play.controltogether.com', framed: false, storage: blocked, origins }));
});

test('what is read at the old address: the page\'s own keys, not the devices, not whether friends are on', () => {
  const s = new Storage();
  s.setItem('psrpt.name', 'Nico');
  s.setItem('psrpt.avatar', 'AAAA');
  s.setItem('psrpt.recent', '[]');
  s.setItem('psrpt.padmaps', '{"x":1}');
  s.setItem('psrpt.hud.presets', '[1]');
  s.setItem('psrpt.supporter', 'psrpt-s1.key');
  s.setItem('psrpt.friends', '1');
  s.setItem('psrpt.micDevice', 'id-of-this-address');
  s.setItem('psrpt.cameraDevice', 'id-of-this-address');
  s.setItem(CARRY_KEY, 'done');
  s.setItem('other.site', 'x');
  s.setItem('psrpt.bad key', 'x');
  assert.deepEqual(readKept(s), {
    'psrpt.name': 'Nico', 'psrpt.avatar': 'AAAA', 'psrpt.recent': '[]', 'psrpt.padmaps': '{"x":1}',
    'psrpt.hud.presets': '[1]', 'psrpt.supporter': 'psrpt-s1.key',
  });
  assert.deepEqual(readKept(new Storage()), {});
  assert.deepEqual(readKept({ get length() { throw new Error('SecurityError'); } }), {});
});

test('a message counts only with this try\'s word, in this shape, with the page\'s keys and texts', () => {
  const kept = { 'psrpt.name': 'Nico', 'psrpt.recent': '[]' };
  const m = carryMessage(NONCE, kept, '{"fp":"x"}');
  assert.deepEqual(readCarry(m, NONCE), { kept, friends: '{"fp":"x"}', missed: false });
  // Through structured cloning, as postMessage does
  assert.deepEqual(readCarry(structuredClone(m), NONCE), { kept, friends: '{"fp":"x"}', missed: false });
  assert.equal(readCarry(m, 'BbCdEfGhIjKlMnOpQrStUv'), null);
  assert.equal(readCarry(m, ''), null);
  assert.equal(readCarry({ ...m, nonce: '' }, ''), null);
  assert.equal(readCarry({ ...m, type: 'other' }, NONCE), null);
  assert.equal(readCarry({ ...m, v: 2 }, NONCE), null);
  assert.equal(readCarry({ ...m, kept: [] }, NONCE), null);
  assert.equal(readCarry({ ...m, friends: { fp: 'x' } }, NONCE), null);
  assert.equal(readCarry('text', NONCE), null);
  assert.equal(readCarry(null, NONCE), null);
  // Keys this file does not bring over, and values that are no text, stay out
  const odd = readCarry({ ...m, kept: { 'psrpt.name': 'Nico', 'psrpt.friends': '1', [CARRY_KEY]: 'no', 'psrpt.micDevice': 'x', 'evil': 'x', 'psrpt.x': 5 } }, NONCE);
  assert.deepEqual(odd.kept, { 'psrpt.name': 'Nico' });
  // Too much
  const many = {};
  for (let i = 0; i < 401; i++) many[`psrpt.k${i}`] = 'x';
  assert.equal(readCarry({ ...m, kept: many }, NONCE), null);
  assert.equal(readCarry({ ...m, kept: { 'psrpt.big': 'x'.repeat(5 * 1024 * 1024) } }, NONCE), null);
  // Friends that could not be read there: said so, only without friends
  assert.equal(readCarry(carryMessage(NONCE, {}, '', true), NONCE).missed, true);
  assert.equal(readCarry({ ...carryMessage(NONCE, {}, '{}', true) }, NONCE).missed, false);
  // The answer
  assert.ok(isTaken(takenMessage(NONCE), NONCE));
  assert.ok(!isTaken(takenMessage(NONCE), 'BbCdEfGhIjKlMnOpQrStUv'));
  assert.ok(!isTaken({ ...takenMessage(NONCE), type: 'psrpt-carry' }, NONCE));
  assert.ok(!isTaken(null, NONCE));
  // Nothing at all
  assert.ok(isEmpty(readCarry(carryMessage(NONCE, {}, ''), NONCE)));
  assert.ok(!isEmpty(readCarry(carryMessage(NONCE, {}, '', true), NONCE)));
  assert.ok(!isEmpty(readCarry(carryMessage(NONCE, {}, '{}'), NONCE)));
  assert.ok(!isEmpty(readCarry(carryMessage(NONCE, { 'psrpt.name': 'x' }, ''), NONCE)));
});

const entry = (invite, joined, host = 'Host') => ({ invite, host, console: 'ps5', title: '', game: '', cover: '', joined });

test('recent sessions of both addresses: newest first, each invite once (the newer), at most eight', () => {
  const here = JSON.stringify([entry('#A', 50, 'new'), entry('#B', 10)]);
  const there = JSON.stringify([entry('#A', 40, 'old'), entry('#C', 30), entry('#D', 5)]);
  const merged = JSON.parse(mergeRecent(here, there));
  assert.deepEqual(merged.map((e) => e.invite), ['#A', '#C', '#B', '#D']);
  assert.equal(merged[0].host, 'new');
  // The same again gives the same: a try can be repeated
  assert.equal(mergeRecent(mergeRecent(here, there), there), mergeRecent(here, there));
  const lots = JSON.stringify(Array.from({ length: 12 }, (_, i) => entry(`#K${i}`, i)));
  assert.equal(JSON.parse(mergeRecent(null, lots)).length, 8);
  assert.equal(JSON.parse(mergeRecent(null, lots))[0].invite, '#K11');
  // What does not read as a list or an entry stays out
  assert.deepEqual(JSON.parse(mergeRecent('not json', JSON.stringify([entry('#A', 1), 'x', null, { invite: '' }, { invite: 3 }]))).map((e) => e.invite), ['#A']);
  assert.equal(mergeRecent(null, null), '[]');
});

test('written at the new address: the old values, recent sessions put together, the same again gives the same', () => {
  const s = new Storage();
  s.setItem('psrpt.name', 'Guest here');
  s.setItem('psrpt.volume', '40');
  s.setItem('psrpt.recent', JSON.stringify([entry('#NEW', 99)]));
  const kept = {
    'psrpt.name': 'Nico', 'psrpt.rumble': '0', 'psrpt.recent': JSON.stringify([entry('#OLD', 1)]),
    'psrpt.friends': '1', [CARRY_KEY]: 'no',
  };
  assert.equal(writeKept(s, kept), 3);
  const first = s.entries();
  assert.equal(first['psrpt.name'], 'Nico');
  assert.equal(first['psrpt.rumble'], '0');
  assert.equal(first['psrpt.volume'], '40');
  assert.deepEqual(JSON.parse(first['psrpt.recent']).map((e) => e.invite), ['#NEW', '#OLD']);
  assert.ok(!('psrpt.friends' in first) && !(CARRY_KEY in first));
  assert.equal(writeKept(s, kept), 3);
  assert.deepEqual(s.entries(), first);
  // A full or blocked storage: none of it, said so
  s.full = true;
  assert.equal(writeKept(s, { 'psrpt.name': 'x' }), false);
  assert.equal(writeKept(s, {}), 0);
});

test('the words for what came over', () => {
  const s = (kept, friends = '') => summary({ kept, friends, missed: false });
  assert.deepEqual(s({ 'psrpt.name': ' Nico ', 'psrpt.avatar': 'A', 'psrpt.recent': JSON.stringify([entry('#A', 1), entry('#B', 2)]), 'psrpt.rumble': '0' }, '{}'),
    { name: 'Nico', picture: true, recent: 2, settings: 1, friends: true, missed: false });
  assert.equal(summaryText(s({ 'psrpt.name': 'Nico', 'psrpt.avatar': 'A', 'psrpt.recent': JSON.stringify([entry('#A', 1)]), 'psrpt.rumble': '0' }, '{}')),
    'your name and picture, your friends and chats, 1 recent session and your settings');
  assert.equal(summaryText(s({ 'psrpt.name': 'Nico' })), 'your name');
  assert.equal(summaryText(s({ 'psrpt.avatar': 'A', 'psrpt.zoom': '1' })), 'your picture and your settings');
  assert.equal(summaryText(s({ 'psrpt.recent': JSON.stringify([entry('#A', 1), entry('#B', 1), entry('#C', 1)]) })), '3 recent sessions');
  assert.equal(summaryText(s({})), '');
});

test('the friends are only read: nothing without a database', async () => {
  assert.equal(await readFriendsState(undefined), null);
  assert.equal(await readFriendsState({ open() { throw new Error('SecurityError'); } }), null);
});

test('carry.html: its own strict rules, the window\'s script, and the offer\'s card on the page', () => {
  const html = fs.readFileSync(path.join(web, CARRY_PAGE), 'utf8');
  const csp = html.match(/http-equiv="Content-Security-Policy" content="([^"]+)"/)[1];
  assert.match(csp, /default-src 'none'/);
  assert.match(csp, /script-src 'self'/);
  assert.match(csp, /connect-src 'none'/);
  assert.match(html, /<script type="module" src="js\/carrypage\.js"><\/script>/);
  const page = fs.readFileSync(path.join(web, 'js', 'carrypage.js'), 'utf8');
  // Only to the new address's origin, never to "*"; only an answer from there, from the window that opened it
  assert.match(page, /opener\.postMessage\(carryMessage\(nonce, kept, friends, missed\), origins\.to\)/);
  assert.ok(!/postMessage\([^)]*['"]\*['"]/.test(page));
  assert.match(page, /e\.origin !== origins\.to \|\| e\.source !== opener/);
  assert.ok(!/fetch\(|XMLHttpRequest|sendBeacon|WebSocket/.test(page));
  const offer = fs.readFileSync(path.join(web, 'js', 'carryoffer.js'), 'utf8');
  assert.match(offer, /e\.origin !== this\.o\.origins\.from \|\| e\.source !== t\.popup/);
  assert.match(offer, /postMessage\(takenMessage\(t\.nonce\), this\.o\.origins\.from\)/);
  assert.ok(!/noopener/.test(offer), 'the window must keep its opener');
  const index = fs.readFileSync(path.join(web, 'index.html'), 'utf8');
  for (const id of ['carry', 'carry-title', 'carry-text', 'carry-problem', 'carry-go', 'carry-go-text', 'carry-no', 'carry-ok']) {
    assert.ok(index.includes(`id="${id}"`), id);
  }
});
