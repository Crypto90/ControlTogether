// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Keyboard & mouse in the phone and tablet apps (web/keys.html): the page's inputs as the apps'
// shared core takes them (web/js/hidkeys.js), keys as USB HID usages, functions in the desktop's
// order (mobile/core/include/ctguest.h, ct_keypad_bind).
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { HID_MOUSE, HID_WHEEL_DOWN, HID_WHEEL_UP, codeOfHid, hidBindings, hidOfCode, hidOfInput } from '../../web/js/hidkeys.js';
import { FUNCTIONS, LAYOUTS } from '../../web/js/keypad.js';

test('keys by where they sit, as USB HID usages', () => {
  assert.equal(hidOfCode('KeyA'), 0x04);
  assert.equal(hidOfCode('KeyW'), 0x1a);
  assert.equal(hidOfCode('KeyZ'), 0x1d);
  assert.equal(hidOfCode('Digit1'), 0x1e);
  assert.equal(hidOfCode('Digit0'), 0x27);
  assert.equal(hidOfCode('Space'), 0x2c);
  assert.equal(hidOfCode('Enter'), 0x28);
  assert.equal(hidOfCode('Escape'), 0x29);
  assert.equal(hidOfCode('Tab'), 0x2b);
  assert.equal(hidOfCode('F1'), 0x3a);
  assert.equal(hidOfCode('F8'), 0x41);
  assert.equal(hidOfCode('F12'), 0x45);
  assert.equal(hidOfCode('ArrowRight'), 0x4f);
  assert.equal(hidOfCode('ArrowUp'), 0x52);
  assert.equal(hidOfCode('Numpad5'), 0x5d);
  assert.equal(hidOfCode('ShiftLeft'), 0xe1);
  assert.equal(hidOfCode('AltLeft'), 0xe2);
  assert.equal(hidOfCode('ControlLeft'), 0xe0);
  assert.equal(hidOfCode('NoSuchKey'), 0);
  for (const code of ['KeyQ', 'Digit7', 'F5', 'Numpad0', 'Backquote', 'MetaRight', 'PageDown'])
    assert.equal(codeOfHid(hidOfCode(code)), code);
});

test('mouse buttons and the wheel', () => {
  assert.equal(hidOfInput('m:1'), HID_MOUSE + 1);
  assert.equal(hidOfInput('m:5'), HID_MOUSE + 5);
  assert.equal(hidOfInput('m:6'), 0);
  assert.equal(hidOfInput('w:up'), HID_WHEEL_UP);
  assert.equal(hidOfInput('w:down'), HID_WHEEL_DOWN);
  assert.equal(hidOfInput('k:KeyD'), 0x07);
  assert.equal(hidOfInput(''), 0);
});

test('bindings in the desktop order, as the core binds them', () => {
  // keymouse::Function: Cross 0 … PS 17, the sticks 18 to 25, Walk 26, the mouse's key 27
  assert.equal(FUNCTIONS.length, 28);
  assert.equal(FUNCTIONS[0][0], 'cross');
  assert.equal(FUNCTIONS[10][0], 'l2');
  assert.equal(FUNCTIONS[18][0], 'left_up');
  assert.equal(FUNCTIONS[26][0], 'walk');
  assert.equal(FUNCTIONS[27][0], 'mouse');
  const pairs = hidBindings(LAYOUTS.shooter);
  assert.deepEqual(pairs.filter(([f]) => f === 18), [[18, 0x1a]]); // W walks forward
  assert.deepEqual(pairs.filter(([f]) => f === 11), [[11, HID_MOUSE + 1]]); // the left click is R2
  assert.deepEqual(pairs.filter(([f]) => f === 3), [[3, 0x1e], [3, HID_WHEEL_UP], [3, HID_WHEEL_DOWN]]);
  assert.deepEqual(pairs.filter(([f]) => f === 27), [[27, 0x41]]); // F8 catches the mouse
  assert.deepEqual(hidBindings({ cross: ['k:Nothing', 'k:Space'] }), [[0, 0x2c]]);
  assert.deepEqual(hidBindings(null), []);
});
