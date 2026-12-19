// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your Ko-fi purchases linked by e-mail (web/js/kofilink.js, docs/kofi-link.md): the page's and the
// phone apps' side, against a stand-in of the looks server's answers.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import { createHash, webcrypto } from 'node:crypto';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const store = new Map();
globalThis.window = { localStorage: { getItem: (k) => (store.has(k) ? store.get(k) : null), setItem: (k, v) => store.set(k, String(v)), removeItem: (k) => store.delete(k) } };
if (!globalThis.crypto) globalThis.crypto = webcrypto;

const here = path.dirname(fileURLToPath(import.meta.url));
const K = await import(path.join(here, '..', '..', 'web', 'js', 'kofilink.js'));

test('addresses, purchases and what they are as gifts', async () => {
  assert.equal(K.addressIn('  ava@example.com '), 'ava@example.com');
  assert.equal(K.addressIn('not an address'), '');
  assert.equal(K.cleanPurchase({ ref: 'zz' }), null);
  // One of a set's codes (matching skins) keeps its set, and is a gift of the set
  const ofSet = K.cleanPurchase({ ref: '0123456789abcdef', looks: [], skins: ['golden-hour', 'blue-hour'], set: 'perfect-fit', used: 0, most: 6 });
  assert.equal(ofSet.set, 'perfect-fit');
  assert.equal(K.whatOfPurchase(ofSet), 'match:perfect-fit');
  assert.equal(K.cleanPurchase({ ref: '0123456789abcdef', set: 'Bad Set' }).set, undefined);
  const p = K.cleanPurchase({ ref: '0123456789abcdef', looks: ['ember', 'Bad Id'], skins: ['ember-glow'], skin_credits: -1, used: 0, most: 6, here: 1, code: 'ABCD-EFGH-JKLM-NPQR' });
  assert.deepEqual(p, { ref: '0123456789abcdef', looks: ['ember'], skins: ['ember-glow'], skin_credits: 0, emotes: [], plates: [], entrances: [],
    member: '', member_days: 0, member_waits: false, used: 0, most: 6, here: false, given: false, at: 0 });
  // A membership bought to give away: its days wait, and it is a gift of its own (friends/gift.js)
  const gift = K.cleanPurchase({ ref: '0123456789abcdef', looks: [], skins: [], member: 'Streamer', member_days: 93, member_waits: true, used: 0, most: 6 });
  assert.deepEqual([gift.member_days, gift.member_waits, K.whatOfPurchase(gift)], [93, true, 'member:streamer-3']);
  // A full set's pieces and a piece alone: kept, and a piece alone is a gift
  const piece = K.cleanPurchase({ ref: '0123456789abcdef', plates: ['coffee-house', 'Bad Id'], emotes: [], entrances: [] });
  assert.deepEqual(piece.plates, ['coffee-house']);
  assert.equal(K.whatOfPurchase(piece), 'plate:coffee-house');
  assert.equal(K.whatOfPurchase({ ...p, skins: ['ember-glow'], plates: ['ember'], emotes: ['ember'], entrances: ['ember'] }), 'set:ember');
  assert.equal(K.whatOfPurchase(p), 'lookskin:ember');
  assert.equal(K.whatOfPurchase({ ...p, looks: [], skins: [], skin_credits: 4 }), 'four');
  assert.equal(K.whatOfPurchase({ ...p, member: 'Supporter' }), 'year');
  assert.equal(await K.refOf('ABCD-EFGH-JKLM-NPQR'), createHash('sha256').update('ABCD-EFGH-JKLM-NPQR').digest('hex').slice(0, 16));
  assert.equal(K.stateOf({ used: 0 }), 'Not used yet');
  assert.equal(K.stateOf({ here: true, used: 3 }), 'Yours here, and on 2 more devices');
  assert.equal(K.stateOf({ given: true, givenTo: 'Leo' }), 'Given to Leo');
});

test('linking with the number, the purchases, giving one, and what this device remembers', async () => {
  store.clear();
  const asked = [];
  const purchases = [{ ref: '1111111111111111', looks: [], skins: ['walnut'], skin_credits: 0, used: 0, most: 6, here: false, given: false, at: 2 },
    { ref: '2222222222222222', looks: ['ember'], skins: [], skin_credits: 0, used: 1, most: 6, here: true, given: false, at: 1 }];
  const answers = {
    link: () => ({ status: 200, answer: { v: 1, ok: true } }),
    link_confirm: (f) => (f.number === '123456' ? { status: 200, answer: { ok: true, purchases } }
      : { status: 403, answer: { ok: false, code: 'wrong', left: 4 } }),
    purchases: () => ({ status: 200, answer: { ok: true, purchases: [...purchases, { ref: '3333333333333333', looks: [], skins: ['pixel-quest'], used: 0, most: 6, at: 3 }] } }),
    give: () => ({ status: 200, answer: { ok: true, code: 'WXYZ-2345-6789-ABCD', ref: 'aaaaaaaaaaaaaaaa' } }),
    unlink: () => ({ status: 200, answer: { ok: true } }),
  };
  const k = new K.KofiLink(async (fields) => {
    asked.push(fields);
    return answers[fields.action](fields);
  });
  assert.equal(await k.link('nope'), false);
  assert.match(k.note, /not an e-mail address/);
  assert.equal(await k.link(' Ava@Example.com '), true);
  assert.equal(k.waiting, true);
  assert.equal(k.email, 'Ava@Example.com');
  assert.deepEqual(asked.at(-1), { action: 'link', email: 'Ava@Example.com' });
  assert.equal(await k.confirm('12 34 56x'), false);
  assert.equal(await k.confirm('654321'), false);
  assert.match(k.note, /4 more tries/);
  assert.equal(k.waiting, true);
  assert.equal(await k.confirm('123 456'), true);
  assert.equal(k.linked, true);
  assert.equal(k.waiting, false);
  // What was there before linking is not new; what comes after is
  assert.deepEqual(k.shown().map((p) => p.isNew), [false, false]);
  await k.refresh();
  assert.deepEqual(k.shown().map((p) => [p.ref, p.isNew]), [['1111111111111111', false], ['2222222222222222', false], ['3333333333333333', true]]);
  k.seen();
  assert.equal(k.shown().some((p) => p.isNew), false);
  // Given: the new code, and this device notes to whom
  const given = await k.give('1111111111111111');
  assert.deepEqual(given, { code: 'WXYZ-2345-6789-ABCD' });
  await k.noteGiven('wxyz 2345 6789 abcd'.toUpperCase().replace(/ /g, '-'), 'Leo');
  const ref = await K.refOf('WXYZ-2345-6789-ABCD');
  k.purchases.push(K.cleanPurchase({ ref, looks: [], skins: ['walnut'], used: 0, most: 6, given: true }));
  assert.equal(k.shown().find((p) => p.ref === ref).givenTo, 'Leo');
  await k.unlink();
  assert.equal(k.linked, false);
  assert.deepEqual(k.purchases, []);
});

test('a server that does not know linking yet, or says the link is gone', async () => {
  store.clear();
  const k = new K.KofiLink(async () => ({ status: 501, answer: { ok: false, code: 'unavailable' } }));
  assert.equal(await k.link('ava@example.com'), false);
  assert.match(k.note, /cannot link purchases yet/);
  store.set('ct.kofi.linked', '1');
  const gone = new K.KofiLink(async () => ({ status: 404, answer: { ok: false, code: 'not_linked' } }));
  await gone.refresh();
  assert.equal(gone.linked, false);
});

test('a gift kept with an address of the friend\'s own (docs/kofi-link.md "Gifts kept")', async () => {
  store.clear();
  const code = 'GIFT-2345-6789-ABCD';
  const ref = await K.refOf(code);
  const asked = [];
  let kept = false;
  const answers = {
    link: () => ({ status: 200, answer: { v: 1, ok: true } }),
    link_confirm: () => ({ status: 200, answer: { ok: true, purchases: [{ ref, looks: ['ember'], used: 1, most: 6, here: true, gift: true, at: 1 }] } }),
    keep: () => ({ status: 200, answer: { ok: true, kept } }),
    unlink: () => ({ status: 200, answer: { ok: true } }),
  };
  const k = new K.KofiLink(async (fields) => {
    asked.push(fields);
    return answers[fields.action](fields);
  });
  // Not linked: keep says no without asking; linking sends the gift's code with the address
  assert.equal(await k.keep(code), false);
  assert.equal(asked.length, 0);
  assert.equal(await k.isKept(code), false);
  assert.equal(await k.link('mia@example.org', code), true);
  assert.deepEqual(asked.at(-1), { action: 'link', email: 'mia@example.org', gift: code });
  assert.match(k.note, /A number is on its way/);
  assert.equal(await k.confirm('123456'), true);
  // Linked: the gift is kept, and listed as a gift
  assert.equal(await k.isKept(code), true);
  assert.equal(k.purchases[0].gift, true);
  assert.equal(K.stateOf(k.purchases[0]), 'A gift, yours here');
  assert.equal(K.stateOf({ ...k.purchases[0], here: false }), 'A gift, kept safe');
  // Another gift, kept on the linked app by its code
  const other = 'MORE-2345-6789-ABCD';
  assert.equal(await k.keep(other), false);
  assert.equal(await k.isKept(other), false);
  kept = true;
  assert.equal(await k.keep(other), true);
  assert.deepEqual(asked.at(-1), { action: 'keep', code: other });
  assert.equal(await k.isKept(other), true);
  // Unlinked: nothing is kept on this device any more
  await k.unlink();
  assert.equal(await k.isKept(other), false);
  // The link gone on the server: keep notices
  store.set('ct.kofi.linked', '1');
  const gone = new K.KofiLink(async () => ({ status: 404, answer: { ok: false, code: 'not_linked' } }));
  assert.equal(await gone.keep(code), false);
  assert.equal(gone.linked, false);
});
