// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The controller settings of the page (web/js/controllers.js), as the app has them: the
// buttons of a combination (GeneralPage.qml, ControllersPage.qml), rumble strength and how
// the game's haptics are scaled for it (StreamSession), the touchpad from the D-pad
// (StreamSession::HandleDpadTouchEvent), buttons by position, and a controller taught its
// buttons in the browser (ControllerMappingDialog.qml).
// Run: node --experimental-default-type=module --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import * as P from '../../web/js/proto.js';
import {
  BUTTON_NAMES, DEFAULT_MENU_BUTTONS, DEFAULT_RUMBLE, DEFAULT_SWITCH_BUTTONS, DPAD_TOUCH_RELEASE_MS, DpadTouch, MENU_CAPS,
  RUMBLE_NAMES, SWITCH_CAPS, TEACH_BUTTONS, buttonBit, cleanButtons, comboHeld, controllerPrefEntry, detectInput, faceSwap,
  generalPrefEntry, inputName, parseMappings, readControllerPrefs, readGeneralPrefs, readMapped, rumbleLevel, rumbleScale,
  snapshot, startMapping,
} from '../../web/js/controllers.js';

/** A gamepad as the Gamepad API gives it: buttons {pressed, value}, axes. */
function gamepad({ id = 'Test pad', mapping = 'standard', pressed = [], values = {}, axes = [0, 0, 0, 0], count = 18 } = {}) {
  const buttons = [];
  for (let i = 0; i < count; i++) {
    const value = values[i] !== undefined ? values[i] : pressed.includes(i) ? 1 : 0;
    buttons.push({ pressed: pressed.includes(i) || value > 0.5, value });
  }
  return { id, mapping, buttons, axes: axes.slice(), index: 0, connected: true };
}

test('the buttons of a combination are the app\'s, with the same bits', () => {
  assert.equal(BUTTON_NAMES.length, 17);
  assert.equal(MENU_CAPS.length, 17);
  assert.equal(SWITCH_CAPS.length, 17);
  assert.equal(buttonBit(0), 0);
  assert.equal(buttonBit(1), P.BTN.Cross);
  assert.equal(buttonBit(2), P.BTN.Circle);
  assert.equal(buttonBit(5), P.BTN.DpadLeft);
  assert.equal(buttonBit(8), P.BTN.DpadDown);
  assert.equal(buttonBit(9), P.BTN.L1);
  assert.equal(buttonBit(12), P.BTN.R3);
  assert.equal(buttonBit(14), P.BTN.Share);
  assert.equal(buttonBit(16), P.BTN.Ps);
  assert.equal(buttonBit(17), 0);
  assert.equal(BUTTON_NAMES[DEFAULT_MENU_BUTTONS[0]], 'L1');
  assert.deepEqual(DEFAULT_MENU_BUTTONS.map((n) => BUTTON_NAMES[n]), ['L1', 'R1', 'L3', 'R3']);
  assert.deepEqual(DEFAULT_SWITCH_BUTTONS.map((n) => BUTTON_NAMES[n]), ['L1', 'R1', 'D-pad up', 'None']);
});

test('a combination is held when all its chosen buttons are, and one of none never is', () => {
  const menu = P.BTN.L1 | P.BTN.R1 | P.BTN.L3 | P.BTN.R3;
  assert.equal(comboHeld(menu, DEFAULT_MENU_BUTTONS), true);
  assert.equal(comboHeld(menu | P.BTN.Cross, DEFAULT_MENU_BUTTONS), true);
  assert.equal(comboHeld(P.BTN.L1 | P.BTN.R1 | P.BTN.L3, DEFAULT_MENU_BUTTONS), false);
  // "None" in a place counts for nothing
  assert.equal(comboHeld(P.BTN.L1 | P.BTN.R1 | P.BTN.DpadUp, DEFAULT_SWITCH_BUTTONS), true);
  assert.equal(comboHeld(0xffff, [0, 0, 0, 0]), false);
  assert.equal(comboHeld(P.BTN.Options, [13, 0, 13, 0]), true);
  assert.deepEqual(cleanButtons([1, 99, -3, '4'], DEFAULT_MENU_BUTTONS), [1, 0, 0, 4]);
  assert.deepEqual(cleanButtons(null, DEFAULT_MENU_BUTTONS), DEFAULT_MENU_BUTTONS);
  assert.deepEqual(cleanButtons([1, 2], DEFAULT_MENU_BUTTONS), DEFAULT_MENU_BUTTONS);
});

test('rumble strength has the app\'s six levels and scales the haptics as the app does', () => {
  assert.deepEqual(RUMBLE_NAMES, ['Off', 'Very weak', 'Weak', 'Normal', 'Strong', 'Very strong']);
  assert.equal(DEFAULT_RUMBLE, 3);
  assert.deepEqual([0, 1, 2, 3, 4, 5].map(rumbleScale), [0, 0.2, 0.5, 1, 2, 5]);
  assert.equal(rumbleScale(9), 1);
  // Kept by this browser
  assert.equal(rumbleLevel('5'), 5);
  assert.equal(rumbleLevel('0'), 0);
  // From before there were six: the old four come over as the closest
  assert.equal(rumbleLevel(null, '0'), 0);
  assert.equal(rumbleLevel(null, '0.5'), 2);
  assert.equal(rumbleLevel(null, '1'), 3);
  assert.equal(rumbleLevel(null, '2'), 4);
  // The new one wins; nothing kept is Normal
  assert.equal(rumbleLevel('1', '2'), 1);
  assert.equal(rumbleLevel(null, null), 3);
  assert.equal(rumbleLevel('x', null), 3);
});

test('what a browser keeps comes back with the app\'s defaults', () => {
  const none = () => null;
  const c = readControllerPrefs(none);
  assert.deepEqual(c, { rumble: 3, byPosition: false, dpadTouch: true, dpadStep: 30, dpadCombo: [9, 10, 7, 0], mappings: {} });
  const g = readGeneralPrefs(none);
  assert.deepEqual(g, { closing: 'ask', reconnect: true, menuOn: true, menuButtons: [9, 10, 11, 12], notifyWords: false, clips: true,
    clipSeconds: 30, clipKey: 'Alt+KeyK',
    statsLevel: 0, statsItems: 1 | 4 | 8 | 16, statsCorner: 1, weakWifi: 3 });

  const store = new Map();
  const keep = (entry) => store.set(entry[0], entry[1]);
  keep(controllerPrefEntry('rumble', 5));
  keep(controllerPrefEntry('byPosition', true));
  keep(controllerPrefEntry('dpadTouch', false));
  keep(controllerPrefEntry('dpadStep', 250));
  keep(controllerPrefEntry('dpadCombo', [13, 0, 0, 0]));
  keep(generalPrefEntry('closing', 'on'));
  keep(generalPrefEntry('reconnect', false));
  keep(generalPrefEntry('menuOn', false));
  keep(generalPrefEntry('menuButtons', [15, 16, 0, 0]));
  keep(generalPrefEntry('notifyWords', true));
  keep(generalPrefEntry('clips', false));
  keep(generalPrefEntry('clipSeconds', 120));
  keep(generalPrefEntry('clipKey', 'F13'));
  keep(generalPrefEntry('weakWifi', 12.4));
  const get = (k) => (store.has(k) ? store.get(k) : null);
  assert.deepEqual(readControllerPrefs(get), { rumble: 5, byPosition: true, dpadTouch: false, dpadStep: 250, dpadCombo: [13, 0, 0, 0], mappings: {} });
  assert.deepEqual(readGeneralPrefs(get), { closing: 'on', reconnect: false, menuOn: false, menuButtons: [15, 16, 0, 0], notifyWords: true, clips: false,
    clipSeconds: 120, clipKey: 'F13',
    statsLevel: 0, statsItems: 1 | 4 | 8 | 16, statsCorner: 1, weakWifi: 12 });
  // The old rumble choice is only read while there is no new one
  assert.equal(readControllerPrefs((k) => (k === 'psrpt.haptics' ? '0.5' : null)).rumble, 2);
});

// ------------------------------------------------------------------ the touchpad from the D-pad

function state(buttons = 0) {
  const pad = P.emptyPad();
  pad.buttons = buttons;
  return pad;
}

/** A DpadTouch switched over to the touchpad with its combination (L1 + R1 + D-pad up). */
function touching() {
  const d = new DpadTouch();
  // The switch has D-pad up in it: that press puts a finger down already, which comes up again
  d.apply(state(P.BTN.L1 | P.BTN.R1 | P.BTN.DpadUp), 0);
  d.apply(state(0), 5);
  d.apply(state(0), 5 + DPAD_TOUCH_RELEASE_MS);
  return d;
}

test('the switch flips between the D-pad and the touchpad once for each hold', () => {
  const d = new DpadTouch();
  assert.equal(d.touching, false);
  const combo = P.BTN.L1 | P.BTN.R1 | P.BTN.DpadUp;
  d.apply(state(combo), 0);
  assert.equal(d.touching, true);
  // Held on: no flipping back and forth
  for (let t = 4; t < 400; t += 4) d.apply(state(combo), t);
  assert.equal(d.touching, true);
  d.apply(state(0), 404);
  d.apply(state(combo), 500);
  assert.equal(d.touching, false);
  // Switched off, the D-pad stays the D-pad
  const off = new DpadTouch();
  off.configure({ enabled: false });
  const pad = off.apply(state(combo), 0);
  assert.equal(off.touching, false);
  assert.equal(pad.buttons, combo);
});

test('on the touchpad a D-pad press puts a finger at the edge it points to, as the app', () => {
  const W = P.TOUCHPAD_WIDTH;
  const H = P.TOUCHPAD_HEIGHT;
  const cases = [
    [P.BTN.DpadLeft, 0, Math.trunc(H / 2)],
    [P.BTN.DpadRight, W, Math.trunc(H / 2)],
    [P.BTN.DpadDown, Math.trunc(W / 2), H],
    [P.BTN.DpadUp, Math.trunc(W / 2), 0],
  ];
  for (const [bit, x, y] of cases) {
    const d = touching();
    const pad = d.apply(state(bit | P.BTN.Cross), 100);
    assert.equal(pad.buttons, P.BTN.Cross, 'the D-pad\'s button is taken out, the others stay');
    assert.equal(pad.touches[0].id >= 0, true);
    assert.equal(pad.touches[0].x, x);
    assert.equal(pad.touches[0].y, y);
  }
});

test('held, the finger moves on by the step every 10 ms, and stops at the edge', () => {
  const d = touching();
  d.configure({ step: 30 });
  d.apply(state(P.BTN.DpadLeft), 100);
  let pad = d.apply(state(P.BTN.DpadLeft), 105);
  assert.equal(pad.touches[0].x, 0, 'from the left edge it cannot go further left');
  const r = touching();
  r.configure({ step: 30 });
  r.apply(state(P.BTN.DpadUp), 100);
  pad = r.apply(state(P.BTN.DpadUp), 109);
  assert.equal(pad.touches[0].y, 0, 'not yet 10 ms');
  r.apply(state(P.BTN.DpadDown), 110);
  pad = r.apply(state(P.BTN.DpadDown), 130);
  assert.equal(pad.touches[0].y, 90, 'three steps down: 10 ms and 20 ms more');
  pad = r.apply(state(P.BTN.DpadRight), 140);
  assert.equal(pad.touches[0].x, Math.trunc(P.TOUCHPAD_WIDTH / 2) + 30);
  // A large step stops at the edge
  r.configure({ step: 1079 });
  pad = r.apply(state(P.BTN.DpadDown), 150);
  assert.equal(pad.touches[0].y, P.TOUCHPAD_HEIGHT);
});

test('let go, the finger stays half a second and then comes up', () => {
  const d = touching();
  const down = d.apply(state(P.BTN.DpadRight), 100);
  const id = down.touches[0].id;
  let pad = d.apply(state(0), 120);
  assert.equal(pad.touches[0].id, id, 'still down right after');
  pad = d.apply(state(0), 120 + DPAD_TOUCH_RELEASE_MS - 1);
  assert.equal(pad.touches[0].id, id);
  // Pressed again in time: the same finger goes on
  pad = d.apply(state(P.BTN.DpadRight), 120 + DPAD_TOUCH_RELEASE_MS - 1);
  assert.equal(pad.touches[0].id, id);
  pad = d.apply(state(0), 700);
  pad = d.apply(state(0), 700 + DPAD_TOUCH_RELEASE_MS);
  assert.equal(pad.touches[0].id, -1, 'up after half a second');
  // The next press is a new finger
  pad = d.apply(state(P.BTN.DpadLeft), 2000);
  assert.notEqual(pad.touches[0].id, id);
  assert.equal(pad.touches[0].x, 0);
});

test('the D-pad\'s finger leaves a real finger where it is', () => {
  const d = touching();
  const pad = state(P.BTN.DpadUp);
  pad.touches = [{ id: 7, x: 100, y: 200 }, { id: -1, x: 0, y: 0 }];
  d.apply(pad, 100);
  assert.deepEqual(pad.touches[0], { id: 7, x: 100, y: 200 });
  assert.equal(pad.touches[1].id >= 0, true);
  assert.equal(pad.touches[1].y, 0);
});

// ------------------------------------------------------------------ buttons by position

test('by label (the app\'s default) a Nintendo-style controller has A as Cross', () => {
  assert.equal(faceSwap('Pro Controller (STANDARD GAMEPAD Vendor: 057e Product: 2009)', false), true);
  assert.equal(faceSwap('Nintendo Switch Pro Controller', false), true);
  assert.equal(faceSwap('Joy-Con (L/R)', false), true);
  // By position: as the browser has it already
  assert.equal(faceSwap('Pro Controller (STANDARD GAMEPAD Vendor: 057e Product: 2009)', true), false);
  // Every other controller has its labels where they sit
  assert.equal(faceSwap('DualSense Wireless Controller (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)', false), false);
  assert.equal(faceSwap('Xbox Wireless Controller', false), false);
});

// ------------------------------------------------------------------ teaching a controller its buttons

test('a new press is told from what was held, and an axis from where it rests', () => {
  const rest = snapshot(gamepad({ pressed: [3], axes: [0, 0, -1, 0.02] }));
  assert.equal(detectInput(rest, snapshot(gamepad({ pressed: [3], axes: [0, 0, -1, 0.02] }))), null, 'nothing new');
  assert.deepEqual(detectInput(rest, snapshot(gamepad({ pressed: [3, 5], axes: [0, 0, -1, 0.02] }))), { t: 'b', i: 5 });
  // An axis pushed far enough, with the way it went and where it rests
  assert.deepEqual(detectInput(rest, snapshot(gamepad({ pressed: [3], axes: [0.7, 0, -1, 0.02] }))), { t: 'a', i: 0, s: 1, r: 0 });
  assert.deepEqual(detectInput(rest, snapshot(gamepad({ pressed: [3], axes: [0, -0.9, -1, 0.02] }))), { t: 'a', i: 1, s: -1, r: 0 });
  // A trigger that rests at one end
  assert.deepEqual(detectInput(rest, snapshot(gamepad({ pressed: [3], axes: [0, 0, 0, 0.02] }))), { t: 'a', i: 2, s: 1, r: -1 });
  // Not far enough
  assert.equal(detectInput(rest, snapshot(gamepad({ pressed: [3], axes: [0.4, 0, -1, 0.02] }))), null);
  // A stick waits for an axis only
  assert.equal(detectInput(rest, snapshot(gamepad({ pressed: [3, 5], axes: [0, 0, -1, 0.02] })), { axesOnly: true }), null);
  // A D-pad the browser reports as one axis (a hat): each direction is a value of its own
  const hat = snapshot(gamepad({ axes: [0, 0, 0, 0, 0, 0, 0, 0, 0, 1.2857] }));
  assert.deepEqual(detectInput(hat, snapshot(gamepad({ axes: [0, 0, 0, 0, 0, 0, 0, 0, 0, -1] }))), { t: 'h', i: 9, v: -1 });
  assert.deepEqual(detectInput(hat, snapshot(gamepad({ axes: [0, 0, 0, 0, 0, 0, 0, 0, 0, -0.4286] }))), { t: 'h', i: 9, v: -0.43 });
  assert.equal(inputName({ t: 'b', i: 3 }), 'Button 3');
  assert.equal(inputName({ t: 'a', i: 2, s: -1, r: 0 }), 'Axis 2 −');
  assert.equal(inputName({ t: 'a', i: 2, s: 1, r: 0 }, 'axis'), 'Axis 2');
});

test('a taught controller is read as it was taught', () => {
  // A controller whose face buttons the browser reports in another order, and its D-pad as a hat
  const mapping = startMapping(gamepad({ mapping: '', count: 12 }));
  assert.deepEqual(mapping.map.cross, [], 'not standard: nothing is assumed');
  mapping.map.cross = [{ t: 'b', i: 1 }];
  mapping.map.circle = [{ t: 'b', i: 2 }, { t: 'b', i: 9 }];
  mapping.map.dpup = [{ t: 'h', i: 9, v: -1 }];
  mapping.map.dpright = [{ t: 'h', i: 9, v: -0.43 }];
  mapping.map.l1 = [{ t: 'a', i: 5, s: 1, r: -1 }];
  const pad = (o) => gamepad({ mapping: '', count: 12, axes: [0, 0, 0, 0, 0, -1, 0, 0, 0, 1.2857], ...o });
  assert.equal(readMapped(pad({ pressed: [1] }), mapping).buttons, P.BTN.Cross);
  assert.equal(readMapped(pad({ pressed: [0] }), mapping).buttons, 0);
  assert.equal(readMapped(pad({ pressed: [9] }), mapping).buttons, P.BTN.Circle, 'the second button does it too');
  assert.equal(readMapped(pad({ axes: [0, 0, 0, 0, 0, -1, 0, 0, 0, -1] }), mapping).buttons, P.BTN.DpadUp);
  assert.equal(readMapped(pad({ axes: [0, 0, 0, 0, 0, -1, 0, 0, 0, -0.4286] }), mapping).buttons, P.BTN.DpadRight);
  assert.equal(readMapped(pad({ axes: [0, 0, 0, 0, 0, 0.5, 0, 0, 0, 1.2857] }), mapping).buttons, P.BTN.L1, 'an axis that rests at one end, past half way');
  // Without "Also the sticks and L2 / R2" the sticks and triggers are the browser's
  const sticks = readMapped(pad({ values: { 6: 0.5 }, axes: [1, -1, 0, 0, 0, -1, 0, 0, 0, 1.2857] }), mapping);
  assert.equal(sticks.lx, 32767);
  assert.equal(sticks.ly, -32767);
  assert.equal(sticks.l2, 128);
  // With it, what was taught
  mapping.analog = true;
  mapping.map.lx = [{ t: 'a', i: 3, s: 1, r: 0 }];
  mapping.map.l2 = [{ t: 'a', i: 4, s: 1, r: -1 }];
  const taught = readMapped(pad({ axes: [1, 0, 0, -0.5, 1, -1, 0, 0, 0, 1.2857] }), mapping);
  assert.equal(taught.lx, Math.round(-0.5 * 32767));
  assert.equal(taught.ly, 0, 'not taught: none');
  assert.equal(taught.l2, 255);
});

test('a standard controller starts teaching with the browser\'s layout, and what is kept is checked', () => {
  const m = startMapping(gamepad());
  assert.equal(m.analog, false);
  assert.deepEqual(m.map.cross, [{ t: 'b', i: 0 }]);
  assert.deepEqual(m.map.touchpad, [{ t: 'b', i: 17 }]);
  assert.deepEqual(m.map.lx, [{ t: 'a', i: 0, s: 1, r: 0 }]);
  assert.equal(Object.keys(m.map).length, TEACH_BUTTONS.length);
  // Read as it is: the same as the browser's standard layout
  assert.equal(readMapped(gamepad({ pressed: [0, 12, 16] }), m).buttons, P.BTN.Cross | P.BTN.DpadUp | P.BTN.Ps);

  const kept = parseMappings(JSON.stringify({
    'Pad A': { analog: 1, map: { cross: [{ t: 'b', i: 2 }, { t: 'b', i: 3 }, { t: 'b', i: 4 }], circle: [{ t: 'x', i: 1 }], lx: [{ t: 'a', i: 0, s: -5, r: 0.2 }] } },
    'Pad B': 'nonsense',
  }));
  assert.deepEqual(Object.keys(kept), ['Pad A']);
  assert.equal(kept['Pad A'].analog, true);
  assert.deepEqual(kept['Pad A'].map.cross, [{ t: 'b', i: 2 }, { t: 'b', i: 3 }], 'two at most');
  assert.deepEqual(kept['Pad A'].map.circle, []);
  assert.deepEqual(kept['Pad A'].map.lx, [{ t: 'a', i: 0, s: -1, r: 0 }]);
  assert.deepEqual(parseMappings('not json'), {});
  assert.deepEqual(parseMappings(null), {});
});
