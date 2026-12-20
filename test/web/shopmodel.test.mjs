// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The shop's choices (web/js/shopmodel.js), the same file in the desktop app
// (gui/src/qml/controls/shopmodel.mjs): shelves, a look's page, the newest looks, what is one's own.

import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import * as S from '../../web/js/shopmodel.js';
import { catalogue } from '../../web/js/friends/gift.js';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');

const list = {
  looks: [{ id: 'lighthouse', name: 'Lighthouse', kofi: 'bb22cc33dd', from: '2026-12-11' }, { id: 'gingerbread', name: 'Gingerbread', kofi: 'aa11bb22cc', from: '2026-12-04' },
    { id: 'noir', name: 'Noir', kofi: 'cc33dd44ee' }, { id: 'kindred', name: 'Kindred', kofi: '', earned: true, from: '2026-12-14' }],
  skins: [{ id: 'harbour-light', name: 'Lighthouse', look: 'lighthouse', kofi: 'dd44ee55ff' }, { id: 'sugar-glaze', name: 'Gingerbread', look: 'gingerbread', kofi: 'ee55ff66aa' },
    { id: 'walnut', name: 'Walnut', kofi: 'ff66aa77bb' }],
};
const pieces = [
  { kind: 'plate', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse' }, { kind: 'plate', id: 'gingerbread', name: 'Gingerbread', look: 'gingerbread' },
  { kind: 'emotes', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse' }, { kind: 'emotes', id: 'neon', name: 'Neon Nights', kofi: '1122334455' },
];
const items = catalogue(list, pieces);

test('the app chooses with the page\'s own file, in words its engine reads', () => {
  const page = read('web/js/shopmodel.js');
  assert.equal(read('gui/src/qml/controls/shopmodel.mjs'), page, 'copy web/js/shopmodel.js to gui/src/qml/controls/shopmodel.mjs');
  assert.ok(!/\.\.\.[A-Za-z_({[]/.test(page), 'no spread');
  assert.ok(!/\?\.|\?\?/.test(page.replace(/\/\/.*$/gm, '').replace(/\/\*[\s\S]*?\*\//g, '')), 'no ?. and no ??');
  assert.match(read('gui/src/qml/qml.qrc'), /<file>controls\/shopmodel\.mjs<\/file>/);
});

test('shelves: full sets, one card a look, nameplates, emote packs, skins, bundles', () => {
  const shelves = S.shelves(items, { looks: list.looks, today: '2026-12-14' });
  assert.deepEqual(shelves.map((s) => s.key), ['sets', 'looks', 'plates', 'emotes', 'skins', 'more']);
  const of = (k) => shelves.find((s) => s.key === k).cards;
  assert.deepEqual(of('sets').map((c) => [c.name, c.price, c.isNew]), [['Lighthouse', '9 €', true]]);
  assert.deepEqual(of('looks').map((c) => [c.name, c.price, c.choose]), [['Lighthouse', 'from 3 €', 'lookskin:lighthouse'],
    ['Gingerbread', 'from 3 €', 'lookskin:gingerbread'], ['Noir', '3 €', 'look:noir']]);
  assert.deepEqual(of('plates').map((c) => [c.name, c.look]), [['Lighthouse', 'lighthouse'], ['Gingerbread', 'gingerbread']]);
  assert.deepEqual(of('emotes').map((c) => [c.name, c.look]), [['Lighthouse', 'lighthouse'], ['Neon Nights', '']]);
  // Newest first: Gingerbread (4 December) after Lighthouse (11 December), Noir (no day) last
  assert.deepEqual(S.shelves(items, { looks: [list.looks[2], list.looks[1], list.looks[0]] }).find((s) => s.key === 'looks').cards.map((c) => c.name),
    ['Lighthouse', 'Gingerbread', 'Noir']);
  assert.deepEqual(of('skins').map((c) => c.name), ['Lighthouse', 'Gingerbread', 'Walnut']);
  assert.deepEqual(of('more').map((c) => c.what), ['year', 'four']);
  // Entrances too: a look's newest first, one of its own (no day) after them, as the server lists a premium one first
  const withEntrances = catalogue(list, [{ kind: 'entrance', id: 'spotlight', name: 'Spotlight', kofi: '2233445566' },
    { kind: 'entrance', id: 'gingerbread', name: 'Gingerbread', look: 'gingerbread', kofi: 'aa11bb22cc' },
    { kind: 'entrance', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse', kofi: 'bb22cc33dd' }]);
  assert.deepEqual(S.shelves(withEntrances, { looks: list.looks, today: '2026-12-14' }).find((s) => s.key === 'entrances').cards.map((c) => [c.name, c.isNew]),
    [['Lighthouse', true], ['Gingerbread', false], ['Spotlight', false]]);
  assert.ok(!shelves.some((s) => s.cards.some((c) => c.look === 'kindred')), 'never Kindred');
});

test('controller skins: a look\'s own skin as new as its look and first, as the server lists it anywhere', () => {
  // As the server lists them: the newest look's skin far back, an older look's skin before it
  const server = {
    looks: [...list.looks, { id: 'golden', name: 'Golden', kofi: 'ab12ab12ab', from: '2026-12-11', skin: 'walnut' }],
    skins: [{ id: 'walnut', name: 'Walnut', kofi: 'ff66aa77bb' }, { id: 'sugar-glaze', name: 'Gingerbread', look: 'gingerbread', kofi: 'ee55ff66aa' },
      { id: 'night-drive', name: 'Night Drive', kofi: '1a2b3c4d5e' }, { id: 'harbour-light', name: 'Lighthouse', look: 'lighthouse', kofi: 'dd44ee55ff' }],
  };
  const skins = S.shelves(catalogue(server, pieces), { looks: server.looks, today: '2026-12-14' }).find((s) => s.key === 'skins').cards;
  // Lighthouse (11 December, new), Gingerbread (4 December), then the skins of their own as listed; Walnut stays as old as
  // it is, though a new look (Golden) was made for it
  assert.deepEqual(skins.map((c) => [c.name, c.isNew]), [['Lighthouse', true], ['Gingerbread', false], ['Walnut', false], ['Night Drive', false]]);
  // The skin's card is the skin's, not its look's (its picture, its page)
  assert.deepEqual(skins.map((c) => c.look), ['', '', '', '']);
  assert.equal(skins[0].what, 'skin:harbour-light');
  // A week on, nothing is new and the order stays newest first
  assert.deepEqual(S.shelves(catalogue(server, pieces), { looks: server.looks, today: '2026-12-21' }).find((s) => s.key === 'skins').cards
    .map((c) => [c.name, c.isNew]), [['Lighthouse', false], ['Gingerbread', false], ['Walnut', false], ['Night Drive', false]]);
});

test('a look\'s page: each way to get it, the whole set first', () => {
  assert.deepEqual(S.lookPage(items, 'lighthouse').map((i) => [i.what, i.price]), [['set:lighthouse', '9 €'], ['lookskin:lighthouse', '5 €'],
    ['look:lighthouse', '3 €'], ['plate:lighthouse', '2 €'], ['emotes:lighthouse', '2 €']]);
  assert.deepEqual(S.lookPage(items, 'noir').map((i) => i.what), ['look:noir']);
  assert.deepEqual(S.lookPage(items, 'nothing'), []);
});

test('the newest looks first, a look without a day after them, never an earned one', () => {
  assert.deepEqual(S.newest(items, list.looks, 3).map((n) => [n.look, n.what]), [['lighthouse', 'set:lighthouse'], ['gingerbread', 'lookskin:gingerbread'],
    ['noir', 'look:noir']]);
  assert.equal(S.newest(items, list.looks, 1).length, 1);
  assert.ok(S.isNew('2026-12-11', '2026-12-14') && !S.isNew('2026-12-04', '2026-12-14') && !S.isNew('2026-12-18', '2026-12-14') && !S.isNew('', '2026-12-14'));
});

test('for oneself: what is one\'s own already, a whole set only with each piece', () => {
  const have = new Set(['look:lighthouse', 'skin:harbour-light', 'plate:lighthouse']);
  const o = { owns: (w) => have.has(w) };
  assert.equal(S.mineOf(items, 'look:lighthouse', o), 'yours');
  assert.equal(S.mineOf(items, 'lookskin:lighthouse', o), 'yours');
  assert.equal(S.mineOf(items, 'set:lighthouse', o), '', 'its emotes are missing');
  have.add('emotes:lighthouse');
  assert.equal(S.mineOf(items, 'set:lighthouse', o), 'yours');
  assert.equal(S.mineOf(items, 'lookskin:gingerbread', o), '');
  assert.equal(S.mineOf(items, 'four', o), '', 'any four can be bought again');
  assert.equal(S.mineOf(items, 'skin:walnut', { owns: () => false, supporter: true }), 'included');
  assert.equal(S.mineOf(items, 'skin:walnut', null), '', 'for a friend nothing is one\'s own');
  const mine = S.shelves(items, { looks: list.looks, owns: o.owns });
  assert.equal(mine.find((s) => s.key === 'looks').cards[0].mine, 'yours');
});

test('a set of matching skins: on its own shelf, the price of its size', () => {
  const sets = catalogue({ looks: [], skins: [{ id: 'golden-hour', name: 'Golden Hour', kofi: 'aa11bb22cc', set: 'perfect-fit', setName: 'Perfect Fit', setOf: 2, setKofi: 'bb22cc33dd' },
    { id: 'blue-hour', name: 'Blue Hour', kofi: 'cc33dd44ee', set: 'perfect-fit', setName: 'Perfect Fit', setOf: 2, setKofi: 'bb22cc33dd' }] }, []);
  const shelf = S.shelves(sets, {}).find((s) => s.key === 'matching');
  assert.deepEqual(shelf.cards.map((c) => [c.what, c.name, c.price]), [['match:perfect-fit', 'Perfect Fit', '5 €']]);
});

test('a search and one shelf', () => {
  assert.deepEqual(S.shelves(items, { words: 'neon' }).map((s) => [s.key, s.cards.map((c) => c.name)]), [['emotes', ['Neon Nights']]]);
  assert.deepEqual(S.shelves(items, { only: 'skins' }).map((s) => s.key), ['skins']);
  assert.deepEqual(S.shelves(items, { words: 'nothing like it' }), []);
  const n = S.counts(items, { looks: list.looks });
  assert.equal(n.sets, 1);
  assert.equal(n.all, 1 + 3 + 2 + 2 + 3 + 2);
});

test('the memberships: three tiers on Ko-fi, the year for a friend, a supporter\'s bar, nothing on a shelf or a search', () => {
  assert.deepEqual(S.MEMBERSHIPS.map((m) => [m.key, m.price, m.per]),
    [['supporter', '4 \u20ac', 'a month'], ['streamer', '9 \u20ac', 'a month'], ['venue', '29 \u20ac', 'a month']]);
  assert.equal(S.KOFI_TIERS, 'https://ko-fi.com/crypto90/tiers');
  for (const m of S.MEMBERSHIPS) assert.ok(m.name && m.line && Array.isArray(m.points) && m.points.length, m.key);
  assert.match(S.MEMBERSHIPS[0].line, /while you are a member/, 'a membership unlocks only while it runs');
  assert.equal(S.membershipView({}), 'offer');
  assert.equal(S.membershipView({ supporter: true }), 'member');
  assert.equal(S.membershipView({ friend: true, supporter: true }), 'gift', 'a gift shop offers the year, whoever gives it');
  assert.equal(S.membershipView({ only: 'sets' }), '');
  // Their own tab shows them too, to everybody (until 1.3.8 a supporter saw no tier anywhere, and nobody saw one there)
  assert.equal(S.membershipView({ only: 'more' }), 'offer');
  assert.equal(S.membershipView({ only: 'more', supporter: true }), 'member');
  assert.equal(S.membershipView({ only: 'more', friend: true }), 'gift');
  assert.equal(S.membershipView({ only: 'more', search: 'neon' }), '');
  assert.equal(S.membershipView({ search: 'neon' }), '');
  assert.equal(S.membershipView({ search: '   ' }), 'offer');
  assert.equal(S.membershipView(null), '');
  // the year stays an item of the shop (friends/gift.js), so that it can be given
  assert.ok(catalogue({ looks: [], skins: [] }, []).some((i) => i.what === 'year'));
  // On that tab the year stands beside the tiers, not once more on the shelf below; a search still finds it
  const items = catalogue({ looks: [], skins: [] }, []);
  const on = (o) => S.shelves(items, o).flatMap((s) => s.cards.map((c) => c.what));
  assert.deepEqual(on({ only: 'more' }), ['four']);
  assert.deepEqual(on({ only: 'more', words: 'year' }), ['year']);
  assert.ok(on({}).includes('year'));
  // Its number: what one sees there, the three tiers with the year and the four skins; as a gift the year and the four
  assert.equal(S.counts(items, { memberships: 'mine' }).more, S.MEMBERSHIPS.length + 2);
  assert.equal(S.counts(items, {}).more, 2);
  assert.equal(S.counts(items, { memberships: 'gift' }).more, 2, 'no lengths on the server: the year alone, as before');
  assert.equal(S.SHELVES.find((s) => s.key === 'more').tabMine, 'Memberships');
});

test('memberships for a time, to give or paid once: each tier with its lengths, from the server', () => {
  const memberships = [
    { tier: 'supporter', kofi: 'aaaaaa1111', lengths: [{ months: 1, price: '4 \u20ac' }, { months: 3, price: '12 \u20ac' }, { months: 6, price: '22 \u20ac' }, { months: 12, price: '40 \u20ac' }] },
    { tier: 'streamer', kofi: 'aaaaaa2222', lengths: [{ months: 12, price: '90 \u20ac' }, { months: 1, price: '9 \u20ac' }] },
    { tier: 'venue', kofi: '', lengths: [{ months: 1, price: '29 \u20ac' }] },
    { tier: 'owner', kofi: 'aaaaaa3333', lengths: [{ months: 1, price: '1 \u20ac' }] },
  ];
  const items = catalogue({ looks: [], skins: [], memberships }, []);
  const what = items.map((i) => i.what);
  // Supporter's twelve months are the year, which has an item of its own; a tier without an item is not offered
  assert.deepEqual(what, ['year', 'four', 'member:supporter-1', 'member:supporter-3', 'member:supporter-6', 'member:streamer-12', 'member:streamer-1']);
  const three = items.find((i) => i.what === 'member:supporter-3');
  assert.deepEqual([three.name, three.price, three.kofi, three.option], ['Supporter, 3 months', '12 \u20ac', 'aaaaaa1111', '3 months']);
  // A tier's page: the shortest first, Supporter's ends with the year
  assert.deepEqual(S.memberLengths(items, 'supporter').map((i) => i.what), ['member:supporter-1', 'member:supporter-3', 'member:supporter-6', 'year']);
  assert.deepEqual(S.memberLengths(items, 'streamer').map((i) => i.price), ['9 \u20ac', '90 \u20ac']);
  assert.deepEqual(S.memberTiers(items).map((t) => [t.key, t.lengths.length]), [['supporter', 4], ['streamer', 2]]);
  assert.equal(S.tierOf(items, 'member:streamer-12'), 'streamer');
  assert.equal(S.tierOf(items, 'year'), 'supporter');
  assert.equal(S.tierOf(catalogue({ looks: [], skins: [] }, []), 'year'), '', 'without lengths the year is a page of its own');
  assert.equal(S.tierOf(items, 'skin:walnut'), '');
  // Cards above the shelf, not eleven more on it; a search finds each; the tab counts the tiers
  const on = (o) => S.shelves(items, o).flatMap((s) => s.cards.map((c) => c.what));
  assert.ok(!on({}).some((w) => w.startsWith('member:')));
  assert.deepEqual(on({ words: 'streamer' }), ['member:streamer-12', 'member:streamer-1']);
  assert.equal(S.counts(items, { memberships: 'gift' }).more, 2 + 2);
  // Paid once its words promise nothing of a running membership, and speak of the friend in a gift shop
  assert.ok(!S.timedLine(S.MEMBERSHIPS[0].line, false).includes('member'));
  assert.match(S.timedLine(S.MEMBERSHIPS[1].line, true), /just for them/);
  // Nobody has it already, whatever they own: a supporter can be given more time, and can give it away
  assert.equal(S.mineOf(items, 'member:supporter-3', { owns: () => true, supporter: true }), '');
});

test('the right side shows every piece of a look and which ones the chosen way holds', () => {
  const options = S.lookPage(items, 'lighthouse');
  const of = (what) => S.stagePieces(options, what).map((p) => `${p.key}${p.inside ? '+' : '-'}`).join(' ');
  // This list has no entrance for it: no tile for one
  assert.deepEqual(S.stagePieces(options, 'set:lighthouse').map((p) => p.what),
    ['set:lighthouse', 'look:lighthouse', 'skin:harbour-light', 'plate:lighthouse', 'emotes:lighthouse']);
  assert.equal(of('set:lighthouse'), 'set+ look+ skin+ plate+ emotes+');
  assert.equal(of('lookskin:lighthouse'), 'set- look+ skin+ plate- emotes-');
  assert.equal(of('look:lighthouse'), 'set- look+ skin- plate- emotes-');
  assert.equal(of('plate:lighthouse'), 'set- look- skin- plate+ emotes-');
  assert.equal(of('emotes:lighthouse'), 'set- look- skin- plate- emotes+');
  const entrance = catalogue(list, pieces.concat([{ kind: 'entrance', id: 'lighthouse', name: 'Lighthouse', look: 'lighthouse' }]));
  const all = S.stagePieces(S.lookPage(entrance, 'lighthouse'), 'entrance:lighthouse');
  assert.deepEqual(all.filter((p) => p.inside).map((p) => p.what), ['entrance:lighthouse']);
  // One thing alone has no row of pieces
  assert.deepEqual(S.stagePieces([{ what: 'look:noir' }], 'look:noir'), []);
  assert.deepEqual(S.stagePieces([], 'skin:walnut'), []);
  // The stage starts at what was chosen
  assert.deepEqual(['set:a', 'lookskin:a', 'look:a', 'plate:a', 'emotes:a', 'entrance:a', 'skin:a', 'four'].map(S.stageStart),
    ['set', 'look', 'look', 'plate', 'emotes', 'entrance', 'skin', 'four']);
  // Every way but the whole set holds only pieces that are there, the whole set all of them
  for (const p of S.PIECES) assert.ok(p.ways.includes('set') && p.name && p.line, p.key);
});

test('one\'s own shop speaks to oneself, a gift shop of the friend', () => {
  for (const what of ['skin:walnut', 'four']) {
    const it = items.find((i) => i.what === what);
    assert.match(it.line, /their/);
    assert.doesNotMatch(S.ownWords(it.line), /their/);
  }
  const line = (o) => S.shelves(items, o).find((s) => s.key === 'skins').cards.find((c) => c.what === 'skin:walnut').line;
  assert.equal(line({}), 'A controller skin, yours for good');
  assert.equal(line({ friend: true }), 'A controller skin, theirs for good');
  for (const p of S.PIECES) assert.doesNotMatch(S.theirWords(p.line), /\b(you|your)\b/i, p.key);
  for (const m of S.MEMBERSHIPS) for (const words of m.points) assert.doesNotMatch(S.theirWords(words), /\b(you|your)\b/i, words);
});

test('the general look of buttons stays out of the shop, whose cards and rows are buttons too', () => {
  const css = fs.readFileSync(new URL('../../web/css/style.css', import.meta.url), 'utf8');
  const general = css.match(/^:where\(\.front, \.dialog, \.friends\) button(?::where\(:not\(\.shop \*\)\))?(?::hover:not\(:disabled\)|:active:not\(:disabled\))? \{$/gm);
  assert.equal(general.length, 3);
  // Without it they were flex rows in the real page: no picture on any card (the shop's preview has no window around it)
  for (const rule of general) assert.ok(rule.includes('button:where(:not(.shop *))'), rule);
});
