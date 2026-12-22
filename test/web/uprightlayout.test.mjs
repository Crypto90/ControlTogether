// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The upright picture of a live stream (web/js/live/uprightlayout.js): the same text in the desktop app
// (qml/scenes/UprightLayout.js); 1 to 16 people without overlapping and without a gap at the edges; faces, alerts
// and the queue's card out of what TikTok and YouTube lay over a stream, if that is wanted.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { UPRIGHT_CHAT, UPRIGHT_H, UPRIGHT_TOP, UPRIGHT_W, uprightLayout, uprightRows, uprightScene, uprightTiles } from '../../web/js/live/uprightlayout.js';

const root = new URL('../../', import.meta.url);
const read = (path) => readFileSync(new URL(path, root), 'utf8');

function shared(text) {
  const begin = text.indexOf('// ---- upright layout (shared) begin');
  const end = text.indexOf('// ---- upright layout (shared) end');
  assert.ok(begin >= 0 && end > begin, 'the shared part is marked');
  return text.slice(begin, end).replace(/^export (function|const)/gm, '$1');
}

test('the desktop app and the phones lay the upright picture out with the same code', () => {
  assert.equal(shared(read('gui/src/qml/scenes/UprightLayout.js')), shared(read('web/js/live/uprightlayout.js')));
});

test('the scenes in a browser (OBS, the phones) put a look\'s picture upright with the same code', () => {
  const scene = read('gui/res/overlay/scene.js');
  const begin = scene.indexOf('// ---- upright scene (shared) begin');
  const end = scene.indexOf('// ---- upright scene (shared) end');
  assert.ok(begin >= 0 && end > begin, 'the shared part is marked');
  const fn = (text) => /^(?:export )?(function uprightScene[\s\S]*?^})/m.exec(text)[1].replace(/\s+/g, ' ');
  assert.equal(fn(scene.slice(begin, end)), fn(read('web/js/live/uprightlayout.js')));
});

const near = (a, b) => Math.abs(a - b) < 0.01;
const overlaps = (a, b) => a.x < b.x + b.w - 0.01 && b.x < a.x + a.w - 0.01 && a.y < b.y + b.h - 0.01 && b.y < a.y + a.h - 0.01;

test('two people stand side by side, four two by two, sixteen four by four', () => {
  assert.deepEqual(uprightRows(1, 1080, 590), [1]);
  assert.deepEqual(uprightRows(2, 1080, 590), [2]);
  assert.deepEqual(uprightRows(3, 1080, 590), [3]);
  assert.deepEqual(uprightRows(4, 1080, 590), [2, 2]);
  assert.deepEqual(uprightRows(5, 1080, 590), [3, 2]);
  assert.deepEqual(uprightRows(8, 1080, 590), [4, 4]);
  assert.deepEqual(uprightRows(16, 1080, 590), [4, 4, 4, 4]);
});

test('up to 16 people fill their place from edge to edge, nobody over another', () => {
  for (let n = 1; n <= 16; n++) {
    const tiles = uprightTiles(n, 0, 150, 1080, 590, 8);
    assert.equal(tiles.length, n);
    assert.ok(near(Math.min(...tiles.map((t) => t.x)), 0) && near(Math.max(...tiles.map((t) => t.x + t.w)), 1080));
    assert.ok(near(Math.min(...tiles.map((t) => t.y)), 150) && near(Math.max(...tiles.map((t) => t.y + t.h)), 740));
    for (let i = 0; i < n; i++) {
      assert.ok(tiles[i].w >= 200 && tiles[i].h >= 120, `${n} people: ${tiles[i].w} x ${tiles[i].h}`);
      for (let j = i + 1; j < n; j++) assert.ok(!overlaps(tiles[i], tiles[j]));
    }
  }
});

test('faces, alerts and the queue card keep clear of the apps, the game goes on under their chat', () => {
  for (const layout of ['friends', 'whole', 'game']) {
    for (let people = 1; people <= 16; people++) {
      for (const cameras of [true, false]) {
        for (const webcams of [true, false]) {
          const l = uprightLayout({ layout, people, cameras, webcams, controllers: true, clear: true });
          for (const t of l.tiles) assert.ok(t.y >= UPRIGHT_TOP && t.y + t.h <= UPRIGHT_CHAT && !overlaps(t, l.game));
          assert.equal(l.tiles.length, layout === 'game' ? 0 : people);
          assert.ok(l.alert.y >= UPRIGHT_TOP && l.alert.y < UPRIGHT_CHAT - 300, 'room for an alert above the chat');
          assert.ok(l.game.y + l.game.h <= UPRIGHT_H + 0.01 && l.game.x === 0 && l.game.w === UPRIGHT_W);
          if (layout === 'whole') assert.ok(near(l.game.w / l.game.h, 16 / 9));
          else {
            assert.ok(near(l.game.y + l.game.h, UPRIGHT_H), 'the game reaches the bottom');
            assert.ok(l.card.y <= UPRIGHT_CHAT);
            // The viewers' chat ends where the apps' begins, and stands on the queue's card
            assert.equal(l.chat.y, l.card.y);
            assert.ok(l.chat.x + l.chat.w <= UPRIGHT_W - 200, 'clear of the buttons on the right');
            assert.ok(l.chat.y - l.chat.h >= l.game.y + 24 && l.chat.y - l.chat.h > UPRIGHT_TOP, 'never up into the people');
            assert.ok(l.chat.h > 120, 'room for a line of it');
            assert.equal(uprightLayout({ layout, people, cameras, webcams, controllers: true, clear: true, card: true }).chat.y, l.card.y - 194);
          }
        }
      }
    }
  }
});

test('nobody shown: the game takes their place', () => {
  const none = uprightLayout({ layout: 'friends', people: 3, cameras: true, webcams: false, controllers: false, clear: true });
  assert.equal(none.tiles.length, 0);
  assert.deepEqual(none.game, { x: 0, y: 0, w: UPRIGHT_W, h: UPRIGHT_H });
  const whole = uprightLayout({ layout: 'whole', people: 3, cameras: true, webcams: false, controllers: false, clear: true });
  assert.ok(whole.game.y > UPRIGHT_TOP && whole.game.y + whole.game.h < UPRIGHT_CHAT, 'all of the game in what is free');
});

test('without keeping clear, the people begin at the very top', () => {
  const l = uprightLayout({ layout: 'friends', people: 4, cameras: true, webcams: true, controllers: true, clear: false });
  assert.equal(l.tiles[0].y, 0);
  assert.ok(l.card.y > UPRIGHT_CHAT);
});

test('a scene has its words in what the apps leave free, and its picture fills the width', () => {
  for (const spot of [undefined, {}, { x: 0 }, { x: 1 }, { x: 0.6, top: true }, { x: 7, top: true }]) {
    const { box: b, picture: p } = uprightScene(spot);
    assert.ok(b.y >= UPRIGHT_TOP && b.y + b.h <= UPRIGHT_CHAT && b.x >= 40 && b.x + b.w <= UPRIGHT_W - 40);
    assert.ok(p.x <= 0 && p.x + p.w >= UPRIGHT_W, 'no gap beside the picture');
    assert.ok(Math.abs(p.w / p.h - 16 / 9) < 0.01);
  }
  const below = uprightScene();
  assert.equal(below.picture.y + below.picture.h, UPRIGHT_H);
  assert.ok(below.box.w / below.box.h < 1.15, 'one big and the others below, not beside');
  const above = uprightScene({ x: 0.6, top: true });
  assert.equal(above.picture.y, 0);
  assert.ok(above.box.y >= above.picture.h * 0.25, 'the words begin below what hangs from the top');
});
