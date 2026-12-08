// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "Weak connection" over the picture: the page's rule (web/js/weaknote.js) answers as the app's
// (coplay/include/coplay/weaknote.h, which the desktop, Android and iOS use) to the same looks at a
// connection (weaknote-vectors.json, made by weaknote-vectors.cpp with the app's own code).
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const W = await import(path.join(here, '..', '..', 'web', 'js', 'weaknote.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'weaknote-vectors.json'), 'utf8'));

test('the same window and hold as the app', () => {
  assert.equal(W.WEAK_WINDOW_MS, V.window_ms);
  assert.equal(W.WEAK_HOLD_MS, V.hold_ms);
});

for (const c of V.cases) {
  test(`as the app: ${c.name}`, () => {
    const note = new W.WeakNote();
    const shown = c.looks.map(([at, loss, total]) => note.sample(at, loss, total, c.limit));
    assert.deepEqual(shown, c.shown);
  });
}

test('the Shield\'s case: everything repaired, never shown', () => {
  const c = V.cases.find((x) => x.name === 'repaired loss only');
  assert.ok(c.shown.every((s) => !s));
});

test('it does not blink: once shown, three seconds before it goes', () => {
  for (const c of V.cases) {
    for (let i = 1; i < c.shown.length; i++) {
      if (c.shown[i - 1] && !c.shown[i]) {
        // the last time it was weak lies at least the hold back
        let j = i - 1;
        while (j > 0 && c.shown[j - 1]) j--;
        assert.ok(c.looks[i][0] - c.looks[j][0] >= V.hold_ms, c.name);
      }
    }
  }
});

test('a new connection starts from nothing', () => {
  const note = new W.WeakNote();
  for (let s = 0; s < 5; s++) note.sample(1000 * s, 9, s * 3, 3);
  assert.equal(note.shown, true);
  note.reset();
  assert.equal(note.sample(6000, 9, 50, 3), false);
});
