// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The lobby's layouts (web/js/lobbylayout.js): the same text in the app (qml/scenes/LobbyLayout.js)
// and its OBS scene (res/overlay/scene.js); 1 to 17 people in any window without overlapping,
// 16 people (a full room with the host) as 4 x 4; one big with the others beside or below; keys
// and a controller going to the next tile; who talks, without jumping back and forth.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { lobbyGridFit, lobbyOrder, lobbyPlaces, lobbyStep, nextSpeaker } from '../../web/js/lobbylayout.js';

const root = new URL('../../', import.meta.url);
const read = (path) => readFileSync(new URL(path, root), 'utf8');

/** The part the three files share. */
function shared(text) {
  const begin = text.indexOf('// ---- lobby layout (shared) begin');
  const end = text.indexOf('// ---- lobby layout (shared) end');
  assert.ok(begin >= 0 && end > begin, 'the shared part is marked');
  return text.slice(begin, end).replace(/^export function/gm, 'function');
}

test('the app, its OBS scene and the page lay the lobby out with the same code', () => {
  const page = shared(read('web/js/lobbylayout.js'));
  assert.equal(shared(read('gui/src/qml/scenes/LobbyLayout.js')), page);
  assert.equal(shared(read('gui/res/overlay/scene.js')), page);
});

const slots = (n) => Array.from({ length: n }, (_, i) => i);

function overlaps(a, b) {
  return a.x < b.x + b.w - 0.01 && b.x < a.x + a.w - 0.01 && a.y < b.y + b.h - 0.01 && b.y < a.y + a.h - 0.01;
}

// The lobby's stage in the windows that matter: 1920 x 1080, a Steam Deck's 1280 x 800 (a
// 1920 x 1200 canvas), a small window, one standing upright, and a phone's
const STAGES = [[1776, 830], [1776, 1010], [1120, 560], [720, 1040], [400, 700], [1376, 600]];

test('1 to 17 people never overlap and stay inside, in every layout and window', () => {
  for (const [w, h] of STAGES) {
    for (let n = 1; n <= 17; n++) {
      for (const [mode, big] of [['grid', -1], ['talker', 0], ['one', n - 1]]) {
        const gap = n > 9 ? 18 : 28;
        const places = lobbyPlaces(slots(n), w, h, mode, big, gap);
        const list = Object.values(places);
        assert.equal(list.length, n, `${n} in ${mode} at ${w}x${h}`);
        for (const r of list) {
          assert.ok(r.w > 0 && r.h > 0, 'a size');
          assert.ok(r.x >= -0.01 && r.y >= -0.01 && r.x + r.w <= w + 0.01 && r.y + r.h <= h + 0.01, `inside at ${w}x${h}, ${n} ${mode}`);
          assert.ok(r.w / r.h <= 1.9 + 1e-6 && r.w / r.h >= 0.8 - 1e-6, 'not too wide or too tall');
        }
        for (let i = 0; i < list.length; i++) {
          for (let j = i + 1; j < list.length; j++) assert.ok(!overlaps(list[i], list[j]), `${n} ${mode} at ${w}x${h}: ${i} and ${j}`);
        }
      }
    }
  }
});

test('a full room of 16 is 4 x 4 in a wide window; rows hold the same number or one more', () => {
  for (const [w, h] of [[1776, 830], [1776, 1010], [1120, 560]]) {
    const fit = lobbyGridFit(16, w, h, 18);
    assert.equal(`${fit.columns}x${fit.rows}`, '4x4', `${w}x${h}`);
  }
  // 17 (a 0.8.0 host's room): every row 5 or 6, or 4 or 5, never a row of 2
  for (const [w, h] of STAGES) {
    const places = lobbyPlaces(slots(17), w, h, 'grid', -1, 18);
    const rows = new Map();
    for (const r of Object.values(places)) rows.set(Math.round(r.y), (rows.get(Math.round(r.y)) || 0) + 1);
    const counts = [...rows.values()];
    assert.ok(Math.max(...counts) - Math.min(...counts) <= 1, `${w}x${h}: ${counts}`);
  }
});

test('each row sits in the middle', () => {
  const places = lobbyPlaces(slots(7), 1776, 830, 'grid', -1, 28);
  const rows = new Map();
  for (const r of Object.values(places)) {
    const y = Math.round(r.y);
    const row = rows.get(y) || { left: Infinity, right: -Infinity };
    row.left = Math.min(row.left, r.x);
    row.right = Math.max(row.right, r.x + r.w);
    rows.set(y, row);
  }
  for (const row of rows.values()) assert.ok(Math.abs(row.left - (1776 - row.right)) < 0.5);
});

test('one big: the big one is larger than the rest, beside in a wide window and below in an upright one', () => {
  const wide = lobbyPlaces(slots(9), 1776, 830, 'one', 4, 28);
  assert.equal(wide[4].big, true);
  for (const s of slots(9).filter((s) => s !== 4)) {
    assert.ok(wide[s].w * wide[s].h < wide[4].w * wide[4].h / 4);
    assert.ok(wide[s].x > wide[4].x + wide[4].w, 'the strip is beside');
  }
  const upright = lobbyPlaces(slots(9), 720, 1040, 'one', 4, 28);
  for (const s of slots(9).filter((s) => s !== 4)) assert.ok(upright[s].y > upright[4].y + upright[4].h, 'the strip is below');
  // Somebody who is not there: everybody alike
  const gone = lobbyPlaces(slots(4), 1776, 830, 'one', 9, 28);
  assert.ok(Object.values(gone).every((r) => !r.big));
});

test('keys and a controller go to the nearest tile that way; the big one comes first', () => {
  const grid = lobbyPlaces(slots(9), 1776, 830, 'grid', -1, 28);
  assert.equal(lobbyStep(grid, 0, 'right'), 1);
  assert.equal(lobbyStep(grid, 0, 'down'), 3);
  assert.equal(lobbyStep(grid, 4, 'up'), 1);
  assert.equal(lobbyStep(grid, 0, 'up'), -1);
  assert.equal(lobbyStep(grid, 0, 'left'), -1);
  const one = lobbyPlaces(slots(5), 1776, 830, 'one', 3, 28);
  assert.equal(lobbyOrder(one)[0], 3);
  assert.notEqual(lobbyStep(one, 3, 'right'), -1);
});

test('who talks: on to another one only after a moment, kept while nobody talks', () => {
  let sp = { slot: -1, since: 0 };
  sp = nextSpeaker(sp, [], [1, 2, 3], 0);
  assert.equal(sp.slot, -1);
  sp = nextSpeaker(sp, [2], [1, 2, 3], 100);
  assert.equal(sp.slot, 2);
  // Another one starts while 2 still talks: 2 stays
  sp = nextSpeaker(sp, [2, 3], [1, 2, 3], 200);
  assert.equal(sp.slot, 2);
  // 2 stops and 3 talks within the moment: still 2
  sp = nextSpeaker(sp, [3], [1, 2, 3], 900);
  assert.equal(sp.slot, 2);
  // ... and after it, 3
  sp = nextSpeaker(sp, [3], [1, 2, 3], 1700);
  assert.equal(sp.slot, 3);
  // Nobody talks: 3 stays; 3 leaves: nobody until somebody talks
  sp = nextSpeaker(sp, [], [1, 2, 3], 5000);
  assert.equal(sp.slot, 3);
  sp = nextSpeaker(sp, [], [1, 2], 5100);
  assert.equal(sp.slot, -1);
});
