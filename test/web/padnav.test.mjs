// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The controller outside the game (web/js/padnav.js): the same steps as the app's controller
// gives its pages as keys (gui/src/qmlcontroller.cpp), and where the focus goes from there.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { BTN } from '../../web/js/proto.js';
import { PadKeys, REPEAT_FIRST_MS, REPEAT_MAX, REPEAT_MS, STICK_FAR, nearestIndex } from '../../web/js/padnav.js';

test('what is held when it starts does nothing; a press counts once', () => {
  const k = new PadKeys();
  assert.deepEqual(k.step(BTN.Cross | BTN.DpadDown, 0, 0, 0), { move: '', press: false, back: false, menu: false });
  // Still held: nothing, also no repeat of the direction held at the start
  assert.equal(k.step(BTN.Cross | BTN.DpadDown, 0, 0, 100).press, false);
  assert.equal(k.step(0, 0, 0, 120).press, false);
  assert.equal(k.step(BTN.Cross, 0, 0, 140).press, true);
  assert.equal(k.step(BTN.Cross, 0, 0, 160).press, false);
  assert.equal(k.step(BTN.Circle, 0, 0, 180).back, true);
  assert.equal(k.step(BTN.Options, 0, 0, 200).menu, true);
});

test('a direction moves once, then repeats after 250 ms every 80 ms, at most 50 times', () => {
  const k = new PadKeys();
  k.step(0, 0, 0, 0);
  assert.equal(k.step(BTN.DpadRight, 0, 0, 1000).move, 'right');
  assert.equal(k.step(BTN.DpadRight, 0, 0, 1000 + REPEAT_FIRST_MS - 1).move, '');
  assert.equal(k.step(BTN.DpadRight, 0, 0, 1000 + REPEAT_FIRST_MS).move, 'right');
  assert.equal(k.step(BTN.DpadRight, 0, 0, 1000 + REPEAT_FIRST_MS + REPEAT_MS - 1).move, '');
  assert.equal(k.step(BTN.DpadRight, 0, 0, 1000 + REPEAT_FIRST_MS + REPEAT_MS).move, 'right');
  let t = 1000 + REPEAT_FIRST_MS + REPEAT_MS;
  let repeats = 2;
  for (let i = 0; i < 200; i++) {
    t += REPEAT_MS;
    if (k.step(BTN.DpadRight, 0, 0, t).move) repeats++;
  }
  assert.equal(repeats, REPEAT_MAX);
  // Let go and pressed again: at once
  k.step(0, 0, 0, t + 1);
  assert.equal(k.step(BTN.DpadRight, 0, 0, t + 2).move, 'right');
});

test('the left stick counts from far out, as the D-pad', () => {
  const k = new PadKeys();
  k.step(0, 0, 0, 0);
  assert.equal(k.step(0, 0, STICK_FAR, 10).move, '');
  k.step(0, 0, 0, 20);
  assert.equal(k.step(0, 0, STICK_FAR + 1, 30).move, 'down');
  k.step(0, 0, 0, 40);
  assert.equal(k.step(0, -STICK_FAR - 1, 0, 50).move, 'left');
  k.step(0, 0, 0, 60);
  assert.equal(k.step(0, 0, -32768, 70).move, 'up');
});

test('another direction while one is held moves at once', () => {
  const k = new PadKeys();
  k.step(0, 0, 0, 0);
  assert.equal(k.step(BTN.DpadDown, 0, 0, 10).move, 'down');
  assert.equal(k.step(BTN.DpadLeft, 0, 0, 20).move, 'left');
});

test('settle(): what is held right then counts as held already', () => {
  const k = new PadKeys();
  k.step(0, 0, 0, 0);
  k.settle();
  assert.equal(k.step(BTN.Cross, 0, 0, 10).press, false);
  assert.equal(k.step(0, 0, 0, 20).press, false);
  assert.equal(k.step(BTN.Cross, 0, 0, 30).press, true);
});

const box = (left, top, width = 100, height = 40) => ({ rect: { left, top, width, height } });

test('the focus goes to what lies that way, in a straight line first', () => {
  // A column of three, and one off to the right a little lower than the middle one
  const from = { left: 0, top: 100, width: 100, height: 40 };
  const items = [box(0, 0), box(0, 200), box(0, 400), box(300, 210)];
  assert.equal(nearestIndex(from, items, 'up'), 0);
  assert.equal(nearestIndex(from, items, 'down'), 1);
  assert.equal(nearestIndex(from, items, 'right'), 3);
  assert.equal(nearestIndex(from, items, 'left'), -1);
});

test('beside each other on one line is left and right, not up and down', () => {
  const from = { left: 0, top: 0, width: 100, height: 40 };
  const items = [box(120, 2, 100, 36), box(0, 60)];
  assert.equal(nearestIndex(from, items, 'down'), 1);
  assert.equal(nearestIndex(from, items, 'right'), 0);
  assert.equal(nearestIndex(from, items, 'up'), -1);
});

test('nothing seen is never chosen', () => {
  const from = { left: 0, top: 0, width: 100, height: 40 };
  assert.equal(nearestIndex(from, [{ rect: { left: 0, top: 100, width: 0, height: 0 } }], 'down'), -1);
});

test('down goes to the next row, and there to what is closest to the side', () => {
  // A choice on the left of a row; the next row's switch sits far right, the row after that has a button under the choice
  const from = { left: 736, top: 295, width: 72, height: 34 };
  const items = [box(862, 374, 44, 26), box(762, 477, 90, 34), box(862, 481, 44, 26)];
  assert.equal(nearestIndex(from, items, 'down'), 0);
  // From the switch on, the next row's button and switch: the switch right under it
  assert.equal(nearestIndex({ left: 862, top: 374, width: 44, height: 26 }, items.slice(1), 'down'), 1);
});

/** A list as the page has one: a <select> with its entries, in a row of controls side by side or not. */
function fakeSelect(values, chosen, { inRow = false, inDialog = false } = {}) {
  const options = values.map((value) => ({ value, disabled: false, selected: value === chosen }));
  const changes = [];
  const n = {
    tagName: 'SELECT',
    options,
    get value() {
      return options.find((o) => o.selected).value;
    },
    set value(v) {
      for (const o of options) o.selected = o.value === v;
    },
    closest: (sel) => (sel === '[data-pad-across]' ? (inRow ? {} : null) : sel === 'dialog' ? (inDialog ? {} : null) : null),
    dispatchEvent: (e) => changes.push(e.type),
  };
  return { n, changes };
}

test('in a row of controls, Cross takes a list\'s next entry, round and round', async () => {
  const { across, changeValue, pressFocused } = await import('../../web/js/padnav.js');
  const { n, changes } = fakeSelect(['', 'ps5', 'ps4'], 'ps4', { inRow: true });
  assert.equal(across(n), true);
  globalThis.document = { activeElement: n, body: {}, documentElement: { classList: { add() {} } } };
  try {
    assert.equal(pressFocused(null), true);
    assert.equal(n.value, '', 'after the last comes the first');
    assert.deepEqual(changes, ['input', 'change']);
    pressFocused(null);
    assert.equal(n.value, 'ps5');
  } finally {
    delete globalThis.document;
  }
  // Elsewhere left and right change it, and stop at the ends, as before
  const other = fakeSelect(['a', 'b'], 'b');
  assert.equal(across(other.n), false);
  assert.equal(changeValue(other.n, 1), true);
  assert.equal(other.n.value, 'b');
  // In a window of the page (the filters on a phone) it is no row of controls
  assert.equal(across(fakeSelect(['a'], 'a', { inRow: true, inDialog: true }).n), false);
});
