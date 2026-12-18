// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks server's list for gifts and the shop (web/js/friends/giftview.js GiftSource): asked once, and again
// once a new UTC day began (a look comes out at 00:00 UTC with its skin, nameplate, emotes and entrance, and the
// phone apps keep the page open for days) or six hours went by; an answer that does not come keeps the old list.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const { GiftSource } = await import(path.join(here, '..', '..', 'web', 'js', 'friends', 'giftview.js'));

test('a list from before today is asked again, one from today is not', async () => {
  let asked = 0;
  let looks = ['lighthouse'];
  let up = true;
  const source = new GiftSource(async () => {
    asked++;
    if (!up) throw new Error('no answer');
    return { ok: true, text: async () => JSON.stringify({ ok: true, looks: looks.map((id) => ({ id })), skins: [], plates: [], emotes: [], entrances: [] }) };
  }, 'https://example.test/looks');
  let now = Date.UTC(2026, 11, 17, 23, 50);
  source.now = () => now;
  let changed = 0;
  source.onChange = () => changed++;
  assert.deepEqual((await source.list()).looks.map((l) => l.id), ['lighthouse']);
  now += 5 * 60 * 1000;
  await source.list();
  assert.equal(asked, 1, 'the same day, within six hours: the list it has');
  // Midnight UTC: Coffee House is out
  looks = ['coffee-house', 'lighthouse'];
  now = Date.UTC(2026, 11, 18, 0, 2);
  assert.deepEqual((await source.list()).looks.map((l) => l.id), ['coffee-house', 'lighthouse']);
  assert.equal(asked, 2);
  assert.equal(changed, 2, 'whoever draws hears of the new list');
  // Six hours later on the same day: asked again
  now += 6 * 3600 * 1000 + 1000;
  await source.list();
  assert.equal(asked, 3);
  // No answer: the old list stays, and is not asked for again within a minute
  up = false;
  now = Date.UTC(2026, 11, 19, 0, 1);
  assert.deepEqual((await source.list()).looks.map((l) => l.id), ['coffee-house', 'lighthouse']);
  assert.equal(asked, 4);
  await source.list();
  assert.equal(asked, 4, 'a failed try waits a minute');
  up = true;
  now += 61 * 1000;
  await source.list();
  assert.equal(asked, 5);
});

test('two asking at once share one request', async () => {
  let asked = 0;
  const source = new GiftSource(async () => {
    asked++;
    return { ok: true, text: async () => JSON.stringify({ ok: true, looks: [], skins: [] }) };
  }, 'https://example.test/looks');
  await Promise.all([source.list(), source.list()]);
  assert.equal(asked, 1);
});
