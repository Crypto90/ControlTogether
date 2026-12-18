// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Gifts between friends: the page's rules (web/js/friends/gift.js) against the cases the desktop
// app is tested with too (gift-vectors.json; gui/src/friendgift.cpp in test/friends-client).
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const G = await import(path.join(here, '..', '..', 'web', 'js', 'friends', 'gift.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'gift-vectors.json'), 'utf8'));

test('codes as typed or pasted', () => {
  for (const [typed, want] of V.codes) assert.equal(G.normalCode(typed), want, typed);
});

test('a code found in a pasted e-mail', () => {
  for (const [text, want] of V.found) assert.equal(G.codeIn(text), want, text);
});

test('what a gift is', () => {
  for (const [what, kind, id] of V.kinds) {
    assert.equal(G.kindOf(what), kind, what);
    assert.equal(G.idOf(what), id, what);
  }
});

test('a received gift is kept only well-formed', () => {
  for (const [given, want] of V.clean) assert.deepEqual(G.cleanGift(given), want, JSON.stringify(given));
});

test('whether a code fits the gift chosen', () => {
  for (const [what, peek, want] of V.fits) assert.equal(G.fits(what, peek), want, `${what} ${JSON.stringify(peek)}`);
});

test('what a code holds, as a gift', () => {
  for (const [peek, want] of V.whatOfPeek) assert.equal(G.whatOfPeek(peek), want, JSON.stringify(peek));
});

test('names and notes are cut to their bytes, never inside a character', () => {
  const g = G.cleanGift({ v: 1, code: 'ABCD-EFGH-JKLM-NPQR', what: 'four', name: '🎁'.repeat(40), note: 'ü'.repeat(400) });
  assert.equal(new TextEncoder().encode(g.name).length, 80);
  assert.equal(g.name, '🎁'.repeat(20));
  assert.equal(new TextEncoder().encode(g.note).length, 500);
});

test('the catalogue: a year, any four, each set of matching skins, each look alone and with its skin, each skin', () => {
  const set = (id, name, of, kofi) => ({ set: id, setName: name, setOf: of, setKofi: kofi });
  const list = {
    looks: [{ id: 'ember', name: 'Ember', kofi: 'aa11bb22cc' }, { id: 'noir', name: 'Noir', kofi: '' }],
    skins: [{ id: 'ember-glow', name: 'Ember', look: 'ember', kofi: 'dd33ee44ff' }, { id: 'walnut', name: 'Walnut', kofi: '1234567890' },
      { id: 'Bad Id', name: 'x', kofi: '1234567890' },
      // A set's skins have no item of their own: the set has one, a code for each friend
      { id: 'golden-hour', name: 'Golden Hour', ...set('perfect-fit', 'Perfect Fit', 2, 'ab12cd34ef') },
      { id: 'blue-hour', name: 'Blue Hour', ...set('perfect-fit', 'Perfect Fit', 2, 'ab12cd34ef') },
      { id: 'ace-of-hearts', name: 'Ace of Hearts', ...set('four-of-a-kind', 'Four of a Kind', 4, 'fe98dc76ba') },
      { id: 'no-item', name: 'No Item', ...set('no-item-yet', 'No Item Yet', 2, '') }],
  };
  const items = G.catalogue(list);
  assert.deepEqual(items.map((i) => i.what), ['year', 'four', 'match:perfect-fit', 'match:four-of-a-kind', 'look:ember', 'lookskin:ember',
    'skin:ember-glow', 'skin:walnut']);
  assert.equal(items.find((i) => i.what === 'lookskin:ember').name, 'Ember look with controller skin');
  // A look's own skin names its look (the shop's shelf: as new as the look), any other skin none
  assert.equal(items.find((i) => i.what === 'skin:ember-glow').look, 'ember');
  assert.equal(items.find((i) => i.what === 'skin:walnut').look, undefined);
  assert.equal(items.find((i) => i.what === 'match:perfect-fit').name, 'Perfect Fit');
  assert.equal(items.find((i) => i.what === 'match:four-of-a-kind').of, 4);
  // Each with its price and words, as the app's catalogue
  assert.deepEqual(items.map((i) => i.price), ['40 €', '9 €', '5 €', '9 €', '3 €', '5 €', '3 €', '3 €']);
  assert.equal(G.kofiUrl('match:perfect-fit', 'ab12cd34ef'), 'https://ko-fi.com/s/ab12cd34ef');
  assert.ok(items.every((i) => i.line.length > 0));
  assert.equal(G.kofiUrl('lookskin:ember', 'aa11bb22cc'), 'https://ko-fi.com/s/aa11bb22cc');
  assert.equal(G.kofiUrl('four'), 'https://ko-fi.com/s/d33b0bdbf8');
  assert.equal(G.kofiUrl('year'), 'https://ko-fi.com/s/d164df39ab');
  assert.equal(G.kofiUrl('skin:x', 'javascript:alert(1)'), G.KOFI_SHOP);
  assert.equal(G.catalogue(null).length, 2);
});

test('the catalogue: a look\'s own pieces, each on its own item or its look\'s, and its whole set once its emote pack is out', () => {
  const list = {
    looks: [{ id: 'ember', name: 'Ember', kofi: 'aa11bb22cc' }, { id: 'lighthouse', name: 'Lighthouse', kofi: 'bb22cc33dd' },
      { id: 'kindred', name: 'Kindred', kofi: '', earned: true }],
    skins: [{ id: 'harbour-light', name: 'Lighthouse', look: 'lighthouse', kofi: 'cc33dd44ee' }],
  };
  const pieces = [
    { kind: 'plate', id: 'ember', name: 'Ember', look: 'ember' },
    { kind: 'plate', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse' },
    // as the looks server lists them: a look's pack and entrance with their look's own item
    { kind: 'emotes', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse', kofi: 'bb22cc33dd' },
    { kind: 'entrance', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse', kofi: 'bb22cc33dd' },
    { kind: 'emotes', id: 'neon', name: 'Neon Nights', kofi: 'ee55ff66aa' },
    { kind: 'entrance', id: 'spotlight', name: 'Spotlight', kofi: 'ff66aa77bb' },
    { kind: 'entrance', id: 'pop-in', name: 'Pop in', kofi: '' },
    { kind: 'plate', id: 'kindred', name: 'Kindred', look: 'kindred', earned: true },
  ];
  const items = G.catalogue(list, pieces);
  const own = items.filter((i) => /^(set|plate|emotes|entrance):/.test(i.what));
  assert.deepEqual(own.map((i) => [i.what, i.name, i.price, i.kofi]), [
    ['set:lighthouse', 'Lighthouse, the whole set', '9 €', 'bb22cc33dd'],
    ['plate:ember', 'Ember nameplate', '2 €', 'aa11bb22cc'],
    ['plate:lighthouse', 'Lighthouse nameplate', '2 €', 'bb22cc33dd'],
    ['emotes:lighthouse', 'Lighthouse emotes', '2 €', 'bb22cc33dd'],
    ['entrance:lighthouse', 'Lighthouse entrance', '2 €', 'bb22cc33dd'],
    ['emotes:neon', 'Neon Nights emotes', '2 €', 'ee55ff66aa'],
    ['entrance:spotlight', 'Spotlight entrance', '2 €', 'ff66aa77bb'],
  ]);
  assert.equal(items.find((i) => i.what === 'set:lighthouse').skin, 'harbour-light');
  // A look made for a skin that is not its own (a classic one out before it, a matching one) names it: its set and
  // its look with its skin bring that skin, and the skin stays on sale on its own
  const named = G.catalogue({
    looks: [{ id: 'glass-grape', name: 'Glass Grape', kofi: 'dd44ee55ff', skin: 'glass-grape' }],
    skins: [{ id: 'glass-grape', name: 'Glass Grape', family: 'classic', kofi: 'ee55ff66aa' }],
  }, [{ kind: 'emotes', id: 'glass-grape', name: 'Glass Grape', look: 'glass-grape', kofi: 'dd44ee55ff' }]);
  assert.equal(named.find((i) => i.what === 'set:glass-grape').skin, 'glass-grape');
  assert.equal(named.find((i) => i.what === 'lookskin:glass-grape').skin, 'glass-grape');
  assert.equal(named.find((i) => i.what === 'skin:glass-grape').kofi, 'ee55ff66aa');
  // Which option of the look's item to choose on Ko-fi (also for a piece listed with its look's item); none on a
  // pack's or an entrance's own item
  assert.deepEqual(own.map((i) => i.option), ['Full set', 'Nameplate', 'Nameplate', 'Emote pack', 'Entrance', '', '']);
  assert.ok(own.every((i) => i.line.length > 0));
  // An entrance without an item of its own or a look's, and anything earned: not on offer
  assert.ok(!items.some((i) => i.what.endsWith(':kindred') || i.what === 'entrance:pop-in'));
});

test('the message: the gift and a text for older apps that carries the code', () => {
  const m = G.makeGift({ code: 'abcd efgh jklm npqr', what: 'skin:walnut', name: 'Walnut', design: 'ginger', note: 'For you, Ava' });
  assert.equal(m.gift.code, 'ABCD-EFGH-JKLM-NPQR');
  assert.match(m.text, /^🎁 A gift for you: Walnut\nYour code: ABCD-EFGH-JKLM-NPQR\n.*Bought on Ko-fi\.\n\nFor you, Ava$/s);
  assert.equal(G.makeGift({ code: 'nope', what: 'four' }), null);
  assert.deepEqual(G.makeOpened('m1', 'Walnut'), { opened: 'm1', text: '🎁 Opened your gift: Walnut' });
  assert.equal(G.makeOpened(''), null);
  assert.equal(G.cleanOpened('x'.repeat(65)), '');
});
