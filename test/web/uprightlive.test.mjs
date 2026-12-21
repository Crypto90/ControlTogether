// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The phones' upright picture of a live stream (web/js/live/uprighthud.js, follow.js): its settings held to what the
// drawing takes, where the app draws the game, and a following page showing pictures under its own addresses.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { ownScene } from '../../web/js/live/follow.js';
import { installedLook, parseList, uprightSpot } from '../../web/js/live/lookpacks.js';
import { padWidth, uprightChoices, uprightGame } from '../../web/js/live/uprighthud.js';
import { uprightLayout } from '../../web/js/live/uprightlayout.js';

const chosen = (over = {}) => uprightChoices((key) => over[key]);

test('without settings: friends at the top, everything shown, the middle of the game', () => {
  assert.deepEqual(chosen(), { layout: 'friends', webcams: true, controllers: true, alerts: true, queue: true, clear: true, x: 50, y: 50, zoom: 100 });
});

test('settings out of their range are held to it', () => {
  const c = chosen({ 'live/upright_layout': 'sideways', 'live/upright_x': -4, 'live/upright_y': 300, 'live/upright_zoom': 900 });
  assert.equal(c.layout, 'friends');
  assert.equal(c.x, 0);
  assert.equal(c.y, 100);
  assert.equal(c.zoom, 200);
  assert.equal(chosen({ 'live/upright_x': 0 }).x, 0, 'the left edge is a choice, not nothing');
});

test('the game stays inside the picture, in every layout', () => {
  for (const layout of ['friends', 'whole', 'game']) {
    for (const people of [0, 1, 2, 5, 16]) {
      const c = chosen({ 'live/upright_layout': layout });
      const g = uprightGame(uprightLayout({ layout, people, cameras: true, webcams: true, controllers: true, clear: true }), c);
      for (const v of [g.x, g.y, g.w, g.h, g.x + g.w, g.y + g.h]) assert.ok(v >= 0 && v <= 1.0001, `${layout} ${people}: ${JSON.stringify(g)}`);
      assert.equal(g.zoom, 1);
      assert.equal(g.whole, layout === 'whole');
    }
  }
});

test('a controller is never wider than its tile', () => {
  for (const w of [200, 262, 356, 536, 1080]) {
    for (const h of [100, 180, 290, 590]) {
      for (const camera of [true, false]) assert.ok(padWidth({ w, h }, camera) < w);
    }
  }
});

test('a following page shows the players and the game under its own addresses', () => {
  const json = JSON.stringify({ scene: 'brb', gamePicture: 'blob:lead/9', players: [
    { slot: 0, name: 'Nova', avatarUrl: 'blob:lead/1' }, { slot: 1, name: 'Mika', avatarUrl: '' }, { slot: 2, name: 'Leo', avatarUrl: 'blob:lead/2' }] });
  const state = { players: [{ slot: 0, avatar: 'aa' }, { slot: 1, avatar: 'bb' }, { slot: 2 }] };
  const d = ownScene(json, state, (hash) => (hash ? `blob:own/${hash}` : ''), 'blob:own/game');
  assert.equal(d.gamePicture, 'blob:own/game');
  // Mika is left out of streams (no picture there): none here either
  assert.deepEqual(d.players.map((p) => p.avatarUrl), ['blob:own/aa', '', '']);
  assert.equal(ownScene(json, null, () => '', '').gamePicture, '');
  assert.deepEqual(ownScene('not json', state, () => '', ''), {});
  assert.deepEqual(ownScene('null', state, () => '', ''), {});
});

test('how a look stands upright: from its pack and from the list, nothing else passes', () => {
  assert.deepEqual(uprightSpot({ x: 0.61, top: true }), { x: 0.61, top: true });
  assert.deepEqual(uprightSpot({ x: 7 }), { x: 1, top: false });
  for (const bad of [null, undefined, 0.5, 'left', [], { top: true }, { x: '0.5' }, { x: NaN }]) assert.equal(uprightSpot(bad), null);
  assert.deepEqual(installedLook({ id: 'a-look', upright: { x: 0.2 } }).upright, { x: 0.2, top: false });
  assert.equal(installedLook({ id: 'a-look' }).upright, null);
  const list = parseList({ looks: [{ id: 'a-look', name: 'A look', version: '1.0', bytes: 5, sha256: 'a'.repeat(64), from: '2026-01-01', upright: { x: 0.7, top: true } }] }, '2026-12-21');
  assert.deepEqual(list.looks.map((l) => l.upright), [{ x: 0.7, top: true }]);
});
