// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Where the page's tooltip goes (web/js/tooltip.js), as the app's (ControlTogetherStyle/ToolTip.qml):
// above the element and centred, inside the window, below where above has no room.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { tipPlace } from '../../web/js/tooltip.js';

const rect = (left, top, width, height) => ({ left, top, width, height, right: left + width, bottom: top + height });

test('above the element, centred', () => {
  const p = tipPlace(rect(400, 300, 40, 40), 120, 34, 1280, 720);
  assert.deepEqual(p, { x: 360, y: 258, below: false });
});

test('kept inside the window at its sides', () => {
  assert.equal(tipPlace(rect(2, 300, 40, 40), 200, 34, 1280, 720).x, 10);
  assert.equal(tipPlace(rect(1260, 300, 40, 40), 200, 34, 1280, 720).x, 1280 - 10 - 200);
});

test('below where the top of the window leaves no room', () => {
  const p = tipPlace(rect(600, 4, 40, 40), 120, 34, 1280, 720);
  assert.deepEqual(p, { x: 560, y: 52, below: true });
});

test('a card taller than the room on either side stays in the window', () => {
  const p = tipPlace(rect(600, 20, 40, 380), 300, 360, 1280, 720);
  assert.ok(p.below && p.y >= 10 && p.y + 360 <= 720 - 10 + 0.5);
});
