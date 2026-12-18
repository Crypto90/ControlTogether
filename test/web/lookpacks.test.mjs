// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' looks in the phone, tablet and TV apps (web/js/live/lookpacks.js), against the
// desktop's rules: an installed look as scenepacks::Look() gives it to the scenes and alerts, which
// looks may be used (scenepacks::Usable), and the look of the week (gui/src/weeklylook.cpp,
// LiveScenes::storeLooks, nextLook, UsesScenes). A made-up look only; never a real pack's content.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const L = await import(path.join(here, '..', '..', 'web', 'js', 'live', 'lookpacks.js'));

const meta = {
  id: 'test-look', name: 'Test Look', author: 'Tester', version: '2', description: '',
  colors: { accent: '#FF2BD6', ground: '#101010', later: '#ffffff', ink: 'pink' },
  alerts: { entrance: 'pop', particles: 'snow', skin: { layout: 'banner', decor: [{ file: 'skin-decor-1.png' }, { file: 'skin-decor-2.png' }] } },
  typeface: { scenes: true, case: 'upper' },
  licensee: '0123456789abcdef', licence: 'x',
  files: {
    'background.jpg': { size: 10, w: 1920, h: 1080 }, 'preview.png': { size: 10, w: 640, h: 360 },
    'music-brb.ogg': { size: 10 }, 'alert-follow.flac': { size: 10 }, 'alert-chat.mp3': { size: 10 },
    'skin-frame.png': { size: 10, w: 400, h: 200 }, 'skin-texture.png': { size: 10, w: 64, h: 32 },
    'skin-icon-raid.png': { size: 10, w: 64, h: 64 }, 'skin-decor-1.png': { size: 10, w: 300, h: 150 },
    'skin-font.ttf': { size: 10 }, 'skin-font-licence.txt': { size: 10 },
  },
};

test('an installed look as the scenes and alerts use it', () => {
  const l = L.installedLook(meta);
  assert.equal(l.id, 'test-look');
  assert.equal(l.colors.accent, '#ff2bd6');
  assert.equal(l.colors.ground, '#101010');
  assert.equal(l.colors.ink, '#f3f1ff'); // not a colour: the app's own
  assert.ok(!('later' in l.colors));
  assert.equal(l.background, 'background.jpg');
  assert.equal(l.previewUrl, '/look/test-look/preview.png');
  assert.deepEqual(l.music, { brb: 'music-brb.ogg' });
  assert.deepEqual(l.alertSounds, { follow: 'alert-follow.flac', chat: 'alert-chat.mp3' });
  assert.equal(l.font, 'skin-font.ttf');
  assert.equal(l.typeface.scenes, true);
  assert.equal(l.typeface.case, 'upper');
  assert.deepEqual(l.skinFiles.textureSize, [64, 32]);
  assert.deepEqual(Object.keys(l.skinFiles.icons), ['raid']);
  // The alerts: the look's style with its colours in, its decor only where its picture is
  assert.equal(l.alertStyle.look, true);
  assert.equal(l.alertStyle.entrance, 'pop');
  assert.equal(l.alertStyle.skin.layout, 'banner');
  assert.equal(l.alertStyle.skin.on, true);
  assert.equal(l.alertStyle.skin.decor.length, 1);
  assert.equal(l.alertStyle.skin.decor[0].ratio, 0.5);
  assert.equal(l.alertStyle.skin.files.font, true);
  assert.equal(l.alertStyle.skin.v, 'test-look-2');
  assert.equal(l.alertStyle.card.panel, '#15122b');
  // A font without its licence is not used
  const noLicence = JSON.parse(JSON.stringify(meta));
  delete noLicence.files['skin-font-licence.txt'];
  assert.equal(L.installedLook(noLicence).font, '');
  assert.equal(L.installedLook({ id: '../x' }), null);
  assert.deepEqual(Object.keys(L.installedLooks({ 'test-look': meta, other: meta })), ['test-look']);
});

test("a membership's looks need a valid supporter key, or their proof", () => {
  const look = { id: 'test-look', licensee: '0123456789abcdef' };
  const bought = { id: 'test-look', licensee: 'o-0123456789abcdef' };
  const file = { id: 'own-look', licensee: '' };
  assert.equal(L.fromMembership(look, []), true);
  assert.equal(L.fromMembership(look, ['test-look']), false);
  assert.equal(L.fromMembership(bought, []), false);
  assert.equal(L.usable(look, [], true, [], false), true);
  assert.equal(L.usable(look, [], false, [], false), false);
  assert.equal(L.usable(look, ['test-look'], false, [], false), true);
  assert.equal(L.usable(bought, [], false, [], false), true);
  assert.equal(L.usable(bought, [], false, [], true), false); // proofs needed: a bought one without its proof
  assert.equal(L.usable(bought, [], false, ['test-look'], true), true);
  assert.equal(L.usable(file, [], false, [], true), true); // a pack of one's own
  // The chosen one while locked: the app's own, named as locked
  const values = (k) => ({ 'scenes/look': 'test-look', 'scenes/installed_looks': { 'test-look': meta }, 'live/supporter': false })[k];
  const c = L.chosenLook(values);
  assert.equal(c.look, null);
  assert.deepEqual(c.locked, { id: 'test-look', name: 'Test Look' });
  const withKey = (k) => (k === 'live/supporter' ? true : values(k));
  assert.equal(L.chosenLook(withKey).look.id, 'test-look');
  assert.equal(L.chosenLook(values, ['test-look']).look.id, 'test-look'); // redeemed on the skins page
});

test('the days of the look of the week', () => {
  assert.equal(L.day('2026-12-07'), '2026-12-07');
  assert.equal(L.day('2026-02-30'), '');
  assert.equal(L.day('7 Dec'), '');
  assert.equal(L.isNew('2026-12-07', '2026-12-07'), true);
  assert.equal(L.isNew('2026-12-07', '2026-12-13'), true);
  assert.equal(L.isNew('2026-12-07', '2026-12-14'), false);
  assert.equal(L.isNew('2026-12-08', '2026-12-07'), false);
  assert.equal(L.shortDay('2026-12-07', 'DE'), '7 Dec');
  assert.equal(L.shortDay('2026-12-07', 'US'), 'Dec 7');
  assert.equal(L.shortDay('2026-09-07', 'GB'), '7 Sep');
  assert.equal(L.longDay('2026-12-14', 'DE'), 'Monday, 14 December');
  assert.equal(L.longDay('2026-12-14', 'US'), 'Monday, December 14');
  assert.equal(L.weekday('2026-12-14'), 'Monday');
  // Calendar days until 00:00 UTC of that day, where it is read
  const c = L.until('2026-12-14', new Date(Date.UTC(2026, 11, 9, 12)));
  assert.ok(c && c.days >= 4 && c.days <= 5);
  assert.equal(L.until('2026-12-14', new Date(Date.UTC(2026, 11, 14, 0, 0, 1))), null);
  assert.equal(L.whenText({ days: 5, when: 'days' }), 'in 5 days');
  assert.equal(L.whenText({ days: 1, when: 'tomorrow' }), 'tomorrow');
  assert.equal(L.whenText({ days: 0, when: 'today' }), 'today');
});

test('the hint: one line, at most 80 characters', () => {
  assert.equal(L.hint('  Neon\nnights \u2028 and  rain '), 'Neon nights and rain');
  const long = 'a'.repeat(100);
  assert.equal(L.hint(long), `${'a'.repeat(79)}…`);
  assert.equal([...L.hint('😀'.repeat(90))].length, 80);
});

/** A PNG's first bytes: signature and IHDR of w x h (all the tease check reads). */
function png(w, h, extra = 0) {
  const b = Buffer.alloc(33 + extra);
  Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 13]).copy(b, 0);
  b.write('IHDR', 12, 'latin1');
  b.writeUInt32BE(w, 16);
  b.writeUInt32BE(h, 20);
  return b.toString('base64');
}

test('the teases: tiny PNGs or nothing', () => {
  assert.ok(L.tease(png(12, 7)).startsWith('data:image/png;base64,'));
  assert.equal(L.tease(png(13, 7)), '');
  assert.equal(L.tease(png(12, 8)), '');
  assert.equal(L.tease(png(9, 7, 3000)), '');
  assert.equal(L.tease('not base64!'), '');
  assert.equal(L.tease(Buffer.from('GIF89a').toString('base64')), '');
});

test("the project's list, the next look and what the Look page shows", () => {
  const answer = {
    ok: true,
    looks: [
      { id: 'older', name: 'Older', version: 1, from: '2026-11-23', preview: true, kofi: 'abc123', shows: ['lobby', 'music'] },
      { id: 'newest', name: 'Newest', version: 3, from: '2026-11-30', preview: false, colors: { accent: '#AABBCC' } },
      { id: 'Bad Id', name: 'x' },
      { id: 'undated', name: 'Undated', version: 2.5 },
    ],
    next: { from: '2026-12-07', hint: 'Snow\nfalls', tease: png(12, 7), skin: { tease: png(9, 7) } },
    skins: [{ id: 'newest-skin', name: 'Newest skin', family: 'look', look: 'newest', version: 2, kofi: 'XYZ' }],
  };
  const a = L.parseList(answer, '2026-12-03');
  assert.deepEqual(a.looks.map((l) => l.id), ['newest', 'older', 'undated']);
  assert.equal(a.looks[0].accent, '#aabbcc');
  assert.equal(a.looks[2].version, 1);
  // Its music: only with its pictures (preview) and a music among its shows
  assert.deepEqual(a.looks.map((l) => l.music), [false, true, false]);
  assert.equal(a.next.hint, 'Snow falls');
  assert.ok(a.next.tease && a.next.skinTease);
  assert.equal(a.skins[0].lookName, 'Newest');
  assert.equal(a.skins[0].kofi, 'xyz');
  // Matching skins: a skin of a set the list has gets the set's name, size and item; any other set is none
  const withSets = L.parseList(Object.assign({}, answer, {
    skins: [{ id: 'golden-hour', name: 'Golden Hour', family: 'matching', set: 'perfect-fit' }, { id: 'odd', name: 'Odd', set: 'no-such-set' }],
    sets: [{ id: 'perfect-fit', name: 'Perfect Fit', of: 2, kofi: 'AB12', about: 'Two skies.' }, { id: 'three', name: 'Three', of: 3 }, { id: 'Bad Id', of: 2 }],
  }), '2026-12-03');
  assert.deepEqual(withSets.skins.map((s) => [s.id, s.set, s.setName, s.setOf, s.setKofi, s.setAbout]),
    [['golden-hour', 'perfect-fit', 'Perfect Fit', 2, 'ab12', 'Two skies.'], ['odd', undefined, undefined, undefined, undefined, undefined]]);
  assert.deepEqual(Object.keys(L.parseSets({ sets: [{ id: 'perfect-fit', of: 2 }, { id: 'three', of: 3 }, { id: 'Bad Id', of: 2 }, null] })), ['perfect-fit']);
  assert.deepEqual(L.withSet({ id: 'x', set: 'gone', setName: 'Old' }, {}), { id: 'x' });
  // Out by now: no next look
  assert.equal(L.parseList(answer, '2026-12-07').next, null);
  assert.equal(L.parseList(Object.assign({}, answer, { next: { from: '2026-12-07', hint: '  ' } }), '2026-12-03').next, null);

  const installed = [L.installedLook(Object.assign({}, meta, { id: 'newest', version: '2' }))];
  const store = L.storeLooks(a.looks, { installed, redeemed: [], supporter: false, proven: [], proofsNeeded: false,
    tried: [], byThemselves: ['newest'], busy: new Set(['older']), today: '2026-12-03', region: 'DE' });
  const newest = store[0];
  assert.equal(newest.installed, true);
  assert.equal(newest.update, true); // 2 < 3
  assert.equal(newest.locked, true); // a membership's, without a key
  assert.equal(newest.isNew, true);
  assert.equal(newest.ribbon, true); // never tried
  assert.equal(newest.byItself, true);
  assert.equal(newest.day, '30 Nov');
  assert.equal(newest.shopUrl, 'https://ko-fi.com/crypto90/shop');
  assert.equal(newest.previewUrl, '');
  const older = store[1];
  assert.equal(older.busy, true);
  assert.equal(older.isNew, false);
  assert.equal(older.shopUrl, 'https://ko-fi.com/s/abc123');
  assert.equal(older.previewUrl, '/look/-preview/older?v=1');
  assert.equal(older.accent, '');

  // The notice: the first new one neither noticed nor tried; what installs by itself
  assert.equal(L.noticeFor(a.looks, '2026-12-03', [], []), 'newest');
  assert.equal(L.noticeFor(a.looks, '2026-12-03', ['newest'], []), '');
  assert.equal(L.noticeFor(a.looks, '2026-12-03', [], ['newest']), '');
  assert.deepEqual(L.toInstall(store, '2026-12-03', []), ['newest']); // an update
  const none = L.storeLooks(a.looks, { installed: [], today: '2026-12-03' });
  assert.deepEqual(L.toInstall(none, '2026-12-03', []), ['newest']);
  assert.deepEqual(L.toInstall(none, '2026-12-03', ['newest']), []); // removed after it came: not again

  const n = L.nextLook(a.next, new Date(Date.UTC(2026, 11, 3, 12)), 'DE');
  assert.equal(n.day, '7 Dec');
  assert.equal(n.date, 'Monday, 7 December');
  assert.equal(n.weekday, 'Monday');
  assert.ok(n.when === 'in 4 days' || n.when === 'in 3 days' || n.when === 'in 5 days');
  assert.equal(L.nextLook(a.next, new Date(Date.UTC(2026, 11, 7, 1)), 'DE'), null);
});

test('who wants the list without the page, and what is remembered', () => {
  const v = (o) => (k) => o[k];
  assert.equal(L.usesScenes(v({})), false);
  assert.equal(L.usesScenes(v({ 'twitch/login': 'me' })), true);
  assert.equal(L.usesScenes(v({ 'looks/tried': ['a'] })), true);
  assert.equal(L.usesScenes(v({ 'live/stream-key-custom_saved': true })), true);
  assert.equal(L.weeklyWanted(v({ 'looks/tell_me': true })), true);
  assert.equal(L.weeklyWanted(v({ 'live/supporter': true })), true); // installs by themselves unless switched off
  assert.equal(L.weeklyWanted(v({ 'live/supporter': true, 'looks/auto_install': false })), false);
  const many = Array.from({ length: 200 }, (_, i) => `l${i}`);
  const kept = L.remember(many, 'new');
  assert.equal(kept.length, 200);
  assert.equal(kept[0], 'l1');
  assert.equal(kept[199], 'new');
  assert.deepEqual(L.remember(['a'], 'a'), ['a']);
  assert.equal(L.versionNumber('1.3'), 1);
  assert.equal(L.versionNumber(' 4 '), 4);
});

test('Install new looks by themselves: the weekday of the looks server\'s days, the desktop\'s words', async () => {
  const C = await import(path.join(here, '..', '..', 'web', 'js', 'live', 'lookcards.js'));
  const line = (d) => `Each ${d}'s look comes into this list on its own while you're a supporter. You choose when to use it.`;
  // The desktop's own line while nothing is known yet (ScenesPage.qml)
  assert.equal(C.byThemselvesLine(null, []), line('Friday'));
  // Next week's look decides; else the newest look on the list
  assert.equal(C.byThemselvesLine({ weekday: 'Saturday' }, [{ from: '2026-12-04' }]), line('Saturday'));
  assert.equal(C.byThemselvesLine(null, [{ from: '2026-11-30' }, { from: '2026-12-08' }, { from: 'soon' }]), line('Tuesday'));
});
