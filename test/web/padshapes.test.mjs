// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The PS4 and the Xbox controller in the free colours (web/js/padshapes.js): the page's table and the
// app's (gui/src/qml/controls/padshapes.js) and the OBS overlay's colours (gui/res/overlay/overlay.js)
// are the same; every picture the table names is there, for the page and in the app's resources; each
// piece lies inside its picture; the nearest colours and the shape a player shows, as the app finds them.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import vm from 'node:vm';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');
const S = await import(path.join(root, 'web', 'js', 'padshapes.js'));
const { FREE_COLOURS } = await import(path.join(root, 'web', 'js', 'skins.js'));

const block = (text, open, close) => text.slice(text.indexOf(open), text.indexOf(close) + close.length);

/** The app's padshapes.js, run as QML runs a .pragma library: its functions and tables. */
function appShapes() {
  const code = read('gui/src/qml/controls/padshapes.js').replace(/^\.pragma library\s*$/m, '');
  const context = {};
  vm.runInNewContext(code + '\nthis.out = { PAD_SHAPES, PAD_COLOURS, PAD_BITS, shapeOfKind, padFolder };', context);
  return context.out;
}

/** An SVG's own size, from its width and height (or its viewBox). */
function svgSize(file) {
  const head = fs.readFileSync(file, 'utf8').slice(0, 2000);
  const tag = /<svg\b[^>]*>/.exec(head)[0];
  const num = (name) => {
    const m = new RegExp(`\\b${name}="([0-9.]+)(?:px|pt)?"`).exec(tag);
    return m ? Number(m[1]) : NaN;
  };
  let w = num('width');
  let h = num('height');
  if (Number.isNaN(w) || Number.isNaN(h)) {
    const vb = /viewBox="([^"]+)"/.exec(tag)[1].trim().split(/[\s,]+/).map(Number);
    [w, h] = [vb[2], vb[3]];
  }
  return { w, h };
}

test('the app and the page draw from the same table, the OBS overlay from the same colours', () => {
  const page = read('web/js/padshapes.js');
  const app = read('gui/src/qml/controls/padshapes.js');
  const pageTable = block(page, '// <pad-shapes>', '// </pad-shapes>').replace(/export const /g, 'var ');
  assert.equal(block(app, '// <pad-shapes>', '// </pad-shapes>'), pageTable);
  const overlay = block(read('gui/res/overlay/overlay.js'), '// <pad-colours>', '// </pad-colours>');
  const colours = JSON.parse(/const PAD_COLOURS = (\{[\s\S]*?\n {2}\});/.exec(overlay)[1]);
  assert.deepEqual(colours, S.PAD_COLOURS);
  const a = appShapes();
  assert.deepEqual(JSON.parse(JSON.stringify(a.PAD_SHAPES)), S.PAD_SHAPES);
  assert.deepEqual({ ...a.PAD_BITS }, S.PAD_BITS);
});

test('every free colour has its nearest on the PS4 and the Xbox controller, as the app finds it', () => {
  const a = appShapes();
  assert.deepEqual(Object.keys(S.PAD_COLOURS).sort(), [...FREE_COLOURS].sort());
  for (const shape of ['ds', 'ds4', 'xb']) {
    for (const colour of ['', 'Neon', 'PS4 (blue)', ...FREE_COLOURS]) {
      const folder = S.padFolder(shape, colour);
      assert.equal(a.padFolder(shape, colour), folder, `${shape} ${colour}`);
      if (shape === 'ds') assert.equal(folder, FREE_COLOURS.includes(colour) ? colour : 'PS5');
      else assert.ok(S.PAD_SHAPES[shape].folders.includes(folder), `${shape} ${colour} -> ${folder}`);
    }
  }
  // No colour: the plain controller of the shape, as the OBS overlay has drawn it
  assert.equal(S.padFolder('ds', ''), 'PS5');
  assert.equal(S.padFolder('ds4', ''), 'PS4');
  assert.equal(S.padFolder('xb', ''), 'Xbox');
  assert.equal(S.padFolder('xb', 'PS5 (cosmic red)'), 'Xbox (pulse red)');
  assert.equal(S.padFolder('ds4', 'PS5 (cosmic red)'), 'PS4 (red)');
  for (const kind of [0, 1, 2, 3, 4, 9]) assert.equal(a.shapeOfKind(kind), S.shapeOfKind(kind));
});

test('the shape a player shows: what they hold, or the one chosen; no controller stays none', () => {
  assert.equal(S.shownKind(0, 'xb'), 0);
  assert.equal(S.shownKind(1, ''), 1);
  assert.equal(S.shownKind(3, ''), 3);
  assert.equal(S.shownKind(1, 'xb'), 2);
  assert.equal(S.shownKind(2, 'ds4'), 4);
  assert.equal(S.shownKind(4, 'ds'), 1);
  assert.equal(S.shownKind(3, 'n64'), 3);
});

test('every picture is there, for the page and in the app, and each piece lies inside its picture', () => {
  const qrc = read('gui/res/overlay/overlay.qrc');
  for (const [shape, layout] of Object.entries(S.PAD_SHAPES)) {
    assert.ok(layout.folders.includes(layout.plain), shape);
    for (const folder of layout.folders) {
      for (const file of ['base.svg', ...new Set(layout.parts.map((p) => p.file))]) {
        const app = path.join(root, 'gui/res/overlay/cryptopad/static/images', folder, file);
        const page = path.join(root, 'web/pad', folder, file);
        assert.ok(fs.existsSync(app), app);
        assert.ok(fs.existsSync(page), page);
        assert.equal(fs.readFileSync(page, 'utf8'), fs.readFileSync(app, 'utf8'), page);
        assert.ok(qrc.includes(`<file>cryptopad/static/images/${folder}/${file}</file>`), `${folder}/${file} in overlay.qrc`);
      }
    }
    // The pieces of the default colour's sheets (the others are drawn to the same sizes)
    const base = svgSize(path.join(root, 'web/pad', layout.plain, 'base.svg'));
    assert.ok(Math.abs(base.w - layout.w) < 1 && Math.abs(base.h - layout.h) < 1, `${shape} base ${base.w}x${base.h}`);
    for (const p of layout.parts) {
      assert.ok(['show', 'press', 'fade', 'stick'].includes(p.how), p.how);
      assert.ok(p.x >= 0 && p.y >= 0 && p.x + p.w <= layout.w + 1 && p.y + p.h <= layout.h + 1, `${shape} ${p.on} inside the controller`);
      assert.ok(p.how === 'stick' ? ['l', 'r'].includes(p.on) : p.how === 'fade' ? ['l2', 'r2'].includes(p.on) : p.on in S.PAD_BITS, p.on);
      if (p.fit) continue;
      const sheet = svgSize(path.join(root, 'web/pad', layout.plain, p.file));
      for (const [x, y] of [[p.cx, p.cy], [p.px ?? p.cx, p.py ?? p.cy]]) {
        assert.ok(x >= 0 && y >= 0 && x + p.w <= sheet.w + 1 && y + p.h <= sheet.h + 1,
          `${shape} ${p.on}: ${x},${y} ${p.w}x${p.h} in ${p.file} ${sheet.w}x${sheet.h}`);
      }
    }
  }
});
