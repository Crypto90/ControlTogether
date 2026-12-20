// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a clip looks like (web/js/clip/scene.js), which the page, the phones' trim page and the app's videos share:
// where everything goes, what is chosen and kept, what shows at a moment, and that the app has every file of it.
// What it draws is looked at by test/cliprender.cpp, in the app's own canvas.

import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import * as S from '../../web/js/clip/scene.js';

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const pad = (slot) => ({ kind: 'colour', slot, shape: ['ds', 'xb', 'ds4'][slot % 3], colour: 'PS5' });
const clip = (n, { cams = n, pads = n, game = [1920, 1080] } = {}) => ({
  gameWidth: game[0], gameHeight: game[1], startMs: 1000, cams: Array.from({ length: cams }, (_, i) => i),
  people: Array.from({ length: n }, (_, slot) => ({ slot, name: `P${slot}`, plate: '', pad: slot < pads ? pad(slot) : null })),
  talk: [], presses: {}, emotes: [], entrances: [],
});
const look = (o) => Object.assign(S.usualLook(), o);
const meet = (a, b) => a.x < b.x + b.w - 1 && b.x < a.x + a.w - 1 && a.y < b.y + b.h - 1 && b.y < a.y + a.h - 1;

test('whatever is chosen, everything is in the picture and nothing lies over another', () => {
  let n = 0;
  for (const people of [1, 2, 3, 4, 5, 7, 9, 12, 16]) {
    for (const game of [[1920, 1080], [1280, 800], [3440, 1440], [1440, 1080], [0, 0]]) {
      for (const format of [0, 1]) {
        for (const layout of format ? [0, 1, 2] : [0]) {
          for (const at of [0, 1, 2, 3, 4, 5]) {
            for (const own of [true, false]) {
              for (const size of [0.5, 1, 1.6]) {
                const l = look({ format, layout, camsAt: (at * 2) % 6, camsSize: size, padsAt: at, padsSize: size, padsOwn: own, upPadsAt: at, upPadsSize: size, upPadsOwn: own, zoom: 1 + size, x: 1, y: 0.2 });
                const s = S.layOut(l, clip(people, { game, cams: Math.max(0, people - 1) }));
                const what = JSON.stringify({ people, game, format, layout, at, own, size });
                const boxes = [...s.tiles.map((t) => t.at), ...s.pads.map((p) => p.at)];
                for (const b of [...boxes, s.game]) {
                  assert.ok(b.x > -1 && b.y > -1 && b.x + b.w < s.width + 1 && b.y + b.h < s.height + 1 && b.w > 10 && b.h > 10, `${what} ${JSON.stringify(b)}`);
                }
                for (let i = 0; i < boxes.length; i++) for (let k = i + 1; k < boxes.length; k++) assert.ok(!meet(boxes[i], boxes[k]), `${what} ${i} over ${k}`);
                assert.ok(s.part.x >= 0 && s.part.y >= 0 && s.part.x + s.part.w < 1.001 && s.part.y + s.part.h < 1.001, what);
                // The game keeps its shape
                if (game[0]) assert.ok(Math.abs(s.game.w / s.game.h - s.part.w * game[0] / (s.part.h * game[1])) < 0.01, what);
                n++;
              }
            }
          }
        }
      }
    }
  }
  assert.ok(n > 3000);
});

test('a clip of friends as it usually is', () => {
  const s = S.layOut(look({}), clip(4));
  assert.deepEqual([s.width, s.height, s.tiles.length, s.pads.length, s.names], [1920, 1080, 4, 4, null]);
  assert.ok(s.padBox.y > 700 && s.padBox.x < 100 && s.camBox.x > 600, 'the webcams at the upper right, the controllers at the lower left');
  assert.ok(!meet(s.mark, s.padBox) && !meet(s.mark, s.camBox), 'the mark goes where nothing else is');
  const up = S.layOut(look({ format: 1 }), clip(4));
  assert.deepEqual([up.width, up.game.h, up.pads.length, up.tiles.every((t) => t.pad > 150)], [1080, 1110, 0, true], 'each controller on its player\'s webcam');
  // Nobody has a webcam: the players' own pictures; those and the controllers off, and the game has it all
  assert.equal(S.layOut(look({ format: 1 }), clip(4, { cams: 0 })).tiles.length, 4);
  const alone = S.layOut(look({ format: 1, cams: false, pads: false }), clip(4, { cams: 0 }));
  assert.deepEqual([alone.tiles.length, alone.game.h, alone.names.slots.length], [0, 1920, 4]);
  assert.ok(S.layOut(look({ format: 1, layout: 1 }), clip(2)).backdrop);
});

test('one player\'s webcam, controller or voice, or everybody\'s', () => {
  const l = look({});
  const all = [0, 1, 2];
  S.setOn(l, 'pad', 1, false, all);
  assert.deepEqual([S.hasOn(l, 'pad', 0), S.hasOn(l, 'pad', 1), S.howMany(l, 'pad', all)], [true, false, 0.5]);
  assert.deepEqual(S.layOut(l, clip(3)).pads.map((p) => p.slot), [0, 2]);
  S.setOn(l, 'pad', 0, false, all);
  S.setOn(l, 'pad', 2, false, all);
  assert.deepEqual([l.pads, l.noPad, S.howMany(l, 'pad', all)], [false, [], 0]);
  S.setOn(l, 'pad', 2, true, all);
  assert.deepEqual([l.pads, l.noPad], [true, [0, 1]]);
  S.setAll(l, 'pad', true);
  assert.equal(S.howMany(l, 'pad', all), 1);
  // Nothing left of one: no name either
  for (const what of ['cam', 'pad', 'voice']) S.setOn(l, what, 1, false, all);
  const s = S.layOut(l, clip(3, { cams: 1, pads: 1 }));
  assert.deepEqual(s.names.slots, [2]);
});

test('the choices of one clip are the next one\'s, but for what belongs to it alone', () => {
  const l = look({ format: 1, layout: 2, names: 2, camsSize: 1.3, padsOwn: true, voice: 40, mark: false, zoom: 2, x: 0.1, text: 'Wait', noCam: [1], added: [{ pack: 'free', index: 0, ms: 0, x: 0.5, y: 0.5, size: 1 }] });
  const next = S.readLook(S.keepLook(l), true);
  assert.deepEqual([next.format, next.layout, next.names, next.camsSize, next.padsOwn, next.voice, next.mark], [1, 2, 2, 1.3, true, 40, false]);
  assert.deepEqual([next.zoom, next.x, next.text, next.noCam, next.added], [1, 0.5, '', [], []]);
  assert.equal(S.readLook(S.keepLook(l), false).mark, true, 'only a supporter leaves it out');
  for (const broken of ['nonsense', null, '[]', '{"format":7,"camsSize":99,"voice":"x","camsAt":-1,"emotes":"no"}']) {
    const r = S.readLook(broken, true);
    assert.deepEqual(Object.keys(r), Object.keys(S.usualLook()));
    assert.ok(r.format === 0 && r.camsSize <= 1.6 && r.voice === 100 && r.camsAt === 2 && r.emotes === true);
  }
});

test('what was thrown and who came in, and how it sounds', () => {
  const info = clip(3);
  info.emotes = [{ ms: 2000, slot: 1, pack: 'free', index: 2, id: 1 }, { ms: 2500, slot: 9, pack: 'free', index: 1, id: 2 }];
  info.entrances = [{ ms: 3000, slot: 1, entrance: 'hello', name: 'P1', seed: 1 }, { ms: 3500, slot: 2, entrance: 'hello', name: 'P2', seed: 2 }];
  const over = new S.ClipOver(info);
  assert.equal(over.thrown(2100, look({})).emotes.length, 1);
  assert.equal(over.thrown(2600, look({})).emotes.length, 1, 'somebody left out throws nothing');
  assert.equal(over.thrown(4500, look({})).emotes.length, 0);
  assert.equal(over.thrown(2100, look({ emotes: false })).emotes.length, 0);
  assert.equal(over.thrown(3600, look({})).entrance.e.slot, 1);
  assert.equal(over.thrown(7000, look({})).entrance.e.slot, 2, 'one after the other');
  assert.equal(over.thrown(3600, look({ entrances: false })).entrance, null);
  const l = look({});
  assert.equal(S.addEmote(l, 'free', 0, 250), 0);
  assert.deepEqual(over.sounds(l).map((s) => [s.ms, s.id || s.entrance]), [[2000, 'fire'], [1250, 'gg'], [3000, 'hello'], [6800, 'hello']]);
  for (let i = 1; i < S.MOST_ADDED; i++) S.addEmote(l, 'free', i % 8, 0);
  assert.equal(S.addEmote(l, 'free', 0, 0), -1);
});

test('taking hold of things in the picture, and moving the game', () => {
  const over = new S.ClipOver(clip(4));
  const l = look({});
  const s = over.layOut(l);
  assert.equal(over.at(l, s.padBox.x + 5, s.padBox.y + 5, 1000).what, 'pads');
  assert.equal(over.at(l, s.camBox.x + 5, s.camBox.y + 5, 1000).what, 'cams');
  assert.equal(over.at(l, 960, 540, 1000).what, 'game');
  S.addEmote(l, 'free', 0, 500);
  assert.equal(over.at(l, 960, 0.45 * 1080, 1600).what, 'added');
  assert.equal(over.at(l, 960, 0.45 * 1080, 5000).what, 'game', 'it is over by then');
  assert.deepEqual(over.canMoveGame(l), { x: false, y: false });
  l.zoom = 2;
  over.moveGame(l, 0.5, 0.5, 192, -5000);
  assert.ok(Math.abs(l.x - 0.4) < 1e-9 && l.y === 1);
  assert.deepEqual([S.placeAt(0.1, 0.1), S.placeAt(0.5, 0.9), S.placeAt(0.99, 0.2)], [0, 4, 2]);
});

test('the app has every file the shared drawing takes in', () => {
  const qrc = readFileSync(path.join(root, 'gui/src/clipjs.qrc'), 'utf8');
  const seen = new Set();
  const follow = (file) => {
    if (seen.has(file)) return;
    seen.add(file);
    assert.ok(existsSync(file), file);
    assert.ok(qrc.includes(`../../${path.relative(root, file)}</file>`), `${file} is missing in gui/src/clipjs.qrc`);
    const text = readFileSync(file, 'utf8');
    for (const m of text.matchAll(/from '(\.[^']+)'/g)) follow(path.join(path.dirname(file), m[1]));
    // Its engine knows neither of these
    assert.doesNotMatch(text.replace(/\/\*[\s\S]*?\*\/|\/\/.*/g, ''), /\basync\b|\bawait\b|\{\s*\.\.\.|window\./, file);
  };
  follow(path.join(root, 'web/js/clip/scene.js'));
  assert.equal(seen.size, 8);
});
