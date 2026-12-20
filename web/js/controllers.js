// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The controller settings of the app, for the page: the buttons a combination is made of
// (the stream menu's, the D-pad's switch to the touchpad), how strongly the game's haptics
// rumble, the touchpad from the D-pad, buttons by position, and a controller taught its
// buttons. Ported from gui/src/qml/settings/GeneralPage.qml and ControllersPage.qml,
// gui/src/qml/ControllerMappingDialog.qml and StreamSession (gui/src/streamsession.cpp),
// with the same names, ranges and defaults (gui/src/settings.cpp). No DOM here: the windows
// are js/controllersdialog.js and js/generaldialog.js, the reading js/pad.js.

import { clipLength } from './clip/core.js';
import { readKey } from './clip/key.js';
import * as P from './proto.js';

// ------------------------------------------------------------------ buttons for a combination

/**
 * The buttons a combination can use, by the index the app keeps (Chiaki.settings.
 * streamMenuShortcut1…4, dpadTouchShortcut1…4); 0 is none. Index n is the button 1 << (n - 1).
 */
export const BUTTON_NAMES = ['None', 'Cross', 'Circle', 'Square', 'Triangle',
  'D-pad left', 'D-pad right', 'D-pad up', 'D-pad down',
  'L1', 'R1', 'L3', 'R3', 'Options', 'Create', 'Touchpad', 'PS'];

/** The same on a key cap, as GeneralPage.qml writes them (the stream menu's buttons). */
export const MENU_CAPS = ['', '✕', '○', '□', '△', '←', '→', '↑', '↓',
  'L1', 'R1', 'L3', 'R3', 'Options', 'Create', 'Touchpad', 'PS'];

/** The same on a key cap, as ControllersPage.qml writes them (the switch to the touchpad). */
export const SWITCH_CAPS = ['', '✕', '○', '□', '△', 'D-pad left', 'D-pad right', 'D-pad up',
  'D-pad down', 'L1', 'R1', 'L3', 'R3', 'Options', 'Create', 'Touchpad', 'PS'];

/** The app's defaults: the stream menu with L1+R1+L3+R3, the D-pad's switch with L1+R1+D-pad up. */
export const DEFAULT_MENU_BUTTONS = [9, 10, 11, 12];
export const DEFAULT_SWITCH_BUTTONS = [9, 10, 7, 0];

/** The controller button of an index of BUTTON_NAMES (the same bits as P.BTN); 0 for none. */
export function buttonBit(index) {
  const n = Math.trunc(Number(index));
  return n >= 1 && n <= 16 ? 1 << (n - 1) : 0;
}

/** Four indices as the app keeps them: each 0..16, anything else none. */
export function cleanButtons(list, fallback) {
  if (!Array.isArray(list) || list.length !== 4) return fallback.slice();
  return list.map((v) => {
    const n = Math.trunc(Number(v));
    return n >= 0 && n <= 16 ? n : 0;
  });
}

/** Whether all chosen buttons of a combination are held; a combination of none never is. */
export function comboHeld(buttons, indices) {
  const chosen = (indices || []).map(buttonBit).filter(Boolean);
  if (!chosen.length) return false;
  return chosen.every((bit) => (buttons & bit) !== 0);
}

/** The chosen buttons only, in their order: what the key caps show. */
export function chosenButtons(indices) {
  return (indices || []).filter((n) => buttonBit(n) !== 0);
}

// ------------------------------------------------------------------ rumble

/** Chiaki.settings.rumbleHapticsIntensity: 0 off … 5 very strong. */
export const RUMBLE_NAMES = ['Off', 'Very weak', 'Weak', 'Normal', 'Strong', 'Very strong'];
/**
 * How the game's haptics become rumble at each strength, as StreamSession applies them for
 * controllers without haptics: a fifth, half, as it is, twice, five times.
 */
export const RUMBLE_SCALES = [0, 0.2, 0.5, 1, 2, 5];
export const DEFAULT_RUMBLE = 3;

/** The multiplier of a rumble strength (pad.hapticsScale). */
export function rumbleScale(level) {
  const n = Math.round(Number(level));
  return n >= 0 && n < RUMBLE_SCALES.length ? RUMBLE_SCALES[n] : RUMBLE_SCALES[DEFAULT_RUMBLE];
}

/**
 * The rumble strength a browser has: the one it keeps ('psrpt.rumble', 0..5), or, from before
 * there were six, what its old choice ('psrpt.haptics': 0, 0.5, 1, 2) comes closest to.
 * @param {string|null} stored the new value, null if none
 * @param {string|null} [old] the old value, null if none
 */
export function rumbleLevel(stored, old = null) {
  if (stored !== null && stored !== undefined && stored !== '') {
    const n = Math.round(Number(stored));
    if (n >= 0 && n < RUMBLE_NAMES.length) return n;
  }
  if (old !== null && old !== undefined && old !== '') {
    const v = Number(old);
    if (v === 0) return 0;
    if (v === 0.5) return 2;
    if (v === 1) return 3;
    if (v === 2) return 4;
  }
  return DEFAULT_RUMBLE;
}

/*
 * The app's other row, "DualSense haptics" (Chiaki.settings.hapticOverride), has nothing to set
 * in a browser: it cannot play a DualSense's haptics, so they rumble as every controller's do.
 */

// ------------------------------------------------------------------ buttons by position

/** Chiaki.settings.buttonsByPosition: off in the app until switched on. */
export const DEFAULT_BY_POSITION = false;

/** A controller with Nintendo's layout: A on the right, B at the bottom, X at the top, Y on the left. */
export function nintendoStyle(id) {
  return /nintendo|pro controller|joy-?con|057e/i.test(id || '');
}

/**
 * The browser's "standard" layout goes by position: button 0 is the one at the bottom. The app
 * goes by the label unless "Buttons by position" is on: then for a Nintendo-style controller
 * A (on the right) is Cross and B (at the bottom) Circle, X (top) Square, Y (left) Triangle.
 * @returns {boolean} whether the standard layout's 0/1 and 2/3 are to be swapped for this controller
 */
export function faceSwap(id, byPosition) {
  return !byPosition && nintendoStyle(id);
}

// ------------------------------------------------------------------ the touchpad from the D-pad

/** The app's defaults (gui/src/settings.cpp): on, 30 a step (0.3 mm on the slider). */
export const DEFAULT_DPAD_TOUCH = true;
export const DEFAULT_DPAD_STEP = 30;
export const DPAD_STEP_MIN = 1;
export const DPAD_STEP_MAX = 1079;
/** How often the finger moves on while the D-pad is held (DPAD_TOUCH_UPDATE_INTERVAL_MS). */
export const DPAD_TOUCH_UPDATE_MS = 10;
/** How long the finger stays down after the D-pad is let go (NEW_DPAD_TOUCH_INTERVAL_MS). */
export const DPAD_TOUCH_RELEASE_MS = 500;

const DPAD = P.BTN.DpadLeft | P.BTN.DpadRight | P.BTN.DpadUp | P.BTN.DpadDown;
const TOUCH_ID_MASK = 0x7f;

/**
 * "Touchpad from the D-pad", as StreamSession does it: the switch's buttons held together flip
 * the D-pad between its own buttons and the touchpad, once for each hold. On the touchpad, a
 * press of the D-pad puts a finger at the edge it points to; held, the finger moves on by the
 * step every 10 ms; let go, the finger stays a moment (half a second) before it comes up, so
 * that one swipe can be made of several presses.
 */
export class DpadTouch {
  constructor() {
    this.enabled = DEFAULT_DPAD_TOUCH;
    this.step = DEFAULT_DPAD_STEP;
    this.combo = DEFAULT_SWITCH_BUTTONS.slice();
    /** The D-pad is the D-pad (true), or the touchpad. */
    this.regular = true;
    this.switched = false;
    this.id = -1;
    this.x = 0;
    this.y = 0;
    this.idNext = 0;
    this.movedAt = 0;
    this.stopAt = 0;
  }

  /** @param {{enabled?: boolean, step?: number, combo?: number[]}} s */
  configure(s) {
    if (s.enabled !== undefined) this.enabled = !!s.enabled;
    if (s.step !== undefined) this.step = Math.max(DPAD_STEP_MIN, Math.min(DPAD_STEP_MAX, Math.round(Number(s.step)) || DEFAULT_DPAD_STEP));
    if (s.combo !== undefined) this.combo = cleanButtons(s.combo, DEFAULT_SWITCH_BUTTONS);
    if (!this.enabled) this.reset();
  }

  /** Back to the D-pad, no finger down (a new session, or switched off). */
  reset() {
    this.regular = true;
    this.switched = false;
    this.id = -1;
    this.stopAt = 0;
  }

  /** Whether the D-pad is the touchpad right now. */
  get touching() {
    return this.enabled && !this.regular;
  }

  /**
   * Applies it to the controller state of everything together, as the app does before sending.
   * @param {object} pad a P.emptyPad()-shaped state; changed in place and returned
   * @param {number} now milliseconds (performance.now())
   */
  apply(pad, now) {
    // The switch: once for each time its buttons are held together
    if (comboHeld(pad.buttons, this.combo)) {
      if (!this.switched) {
        this.switched = true;
        this.regular = !this.regular;
      }
    } else {
      this.switched = false;
    }
    if (!this.enabled) return pad;

    const dpad = pad.buttons & DPAD;
    if (!this.regular && dpad) {
      this.press(pad, now);
    } else if (this.id >= 0 && !this.stopAt) {
      this.stopAt = now + DPAD_TOUCH_RELEASE_MS;
    }
    if (this.id >= 0 && this.stopAt && now >= this.stopAt) {
      this.id = -1;
      this.stopAt = 0;
    }
    if (this.id >= 0) this.put(pad);
    return pad;
  }

  /** One direction of the D-pad, in the app's order: left, right, down, up; the others stay buttons. */
  press(pad, now) {
    const W = P.TOUCHPAD_WIDTH;
    const H = P.TOUCHPAD_HEIGHT;
    let dir = '';
    if (pad.buttons & P.BTN.DpadLeft) dir = 'left';
    else if (pad.buttons & P.BTN.DpadRight) dir = 'right';
    else if (pad.buttons & P.BTN.DpadDown) dir = 'down';
    else dir = 'up';
    const bit = { left: P.BTN.DpadLeft, right: P.BTN.DpadRight, down: P.BTN.DpadDown, up: P.BTN.DpadUp }[dir];
    pad.buttons &= ~bit;
    this.stopAt = 0;
    if (this.id < 0) {
      // A new finger, at the edge the D-pad points away from
      this.id = this.idNext;
      this.idNext = (this.idNext + 1) & TOUCH_ID_MASK;
      this.x = dir === 'left' ? 0 : dir === 'right' ? W : Math.trunc(W / 2);
      this.y = dir === 'up' ? 0 : dir === 'down' ? H : Math.trunc(H / 2);
      this.movedAt = now;
      return;
    }
    // On by the step every 10 ms while held
    const steps = Math.min(50, Math.floor((now - this.movedAt) / DPAD_TOUCH_UPDATE_MS));
    if (steps <= 0) return;
    this.movedAt += steps * DPAD_TOUCH_UPDATE_MS;
    const d = steps * this.step;
    if (dir === 'left') this.x = Math.max(0, this.x - d);
    else if (dir === 'right') this.x = Math.min(W, this.x + d);
    else if (dir === 'down') this.y = Math.min(H, this.y + d);
    else this.y = Math.max(0, this.y - d);
  }

  /** The finger on the touchpad, where no other finger is. */
  put(pad) {
    const free = pad.touches.findIndex((t) => t.id < 0);
    if (free < 0) return;
    pad.touches = pad.touches.map((t) => ({ ...t }));
    pad.touches[free] = { id: this.id, x: this.x, y: this.y };
    if (!pad.touches.some((t, i) => i !== free && t.id >= 0)) pad.touchIdNext = this.idNext;
  }
}

// ------------------------------------------------------------------ teaching a controller its buttons

/**
 * What can be taught, in the order of the app's ControllerMappingDialog (by the button's value):
 * the buttons, then L2 and R2 and the sticks, which are only taught with "Also the sticks and
 * L2 / R2". `kind`: 'button' (a bit of P.BTN), 'trigger' (l2, r2) or 'axis' (lx, ly, rx, ry).
 */
export const TEACH_BUTTONS = [
  { key: 'cross', name: 'Cross', kind: 'button', bit: P.BTN.Cross },
  { key: 'circle', name: 'Circle', kind: 'button', bit: P.BTN.Circle },
  { key: 'square', name: 'Square', kind: 'button', bit: P.BTN.Square },
  { key: 'triangle', name: 'Triangle', kind: 'button', bit: P.BTN.Triangle },
  { key: 'dpleft', name: 'D-pad left', kind: 'button', bit: P.BTN.DpadLeft },
  { key: 'dpright', name: 'D-pad right', kind: 'button', bit: P.BTN.DpadRight },
  { key: 'dpup', name: 'D-pad up', kind: 'button', bit: P.BTN.DpadUp },
  { key: 'dpdown', name: 'D-pad down', kind: 'button', bit: P.BTN.DpadDown },
  { key: 'l1', name: 'L1', kind: 'button', bit: P.BTN.L1 },
  { key: 'r1', name: 'R1', kind: 'button', bit: P.BTN.R1 },
  { key: 'l3', name: 'L3', kind: 'button', bit: P.BTN.L3 },
  { key: 'r3', name: 'R3', kind: 'button', bit: P.BTN.R3 },
  { key: 'options', name: 'Options', kind: 'button', bit: P.BTN.Options },
  { key: 'create', name: 'Create / Share', kind: 'button', bit: P.BTN.Share },
  { key: 'touchpad', name: 'Touchpad', kind: 'button', bit: P.BTN.Touchpad },
  { key: 'ps', name: 'PS button', kind: 'button', bit: P.BTN.Ps },
  { key: 'l2', name: 'L2', kind: 'trigger', analog: true },
  { key: 'r2', name: 'R2', kind: 'trigger', analog: true },
  { key: 'lx', name: 'Left stick X', kind: 'axis', analog: true },
  { key: 'ly', name: 'Left stick Y', kind: 'axis', analog: true },
  { key: 'rx', name: 'Right stick X', kind: 'axis', analog: true },
  { key: 'ry', name: 'Right stick Y', kind: 'axis', analog: true },
];

/** The browser's standard layout: which input does what, before anything is taught. */
const STANDARD = {
  cross: { t: 'b', i: 0 }, circle: { t: 'b', i: 1 }, square: { t: 'b', i: 2 }, triangle: { t: 'b', i: 3 },
  l1: { t: 'b', i: 4 }, r1: { t: 'b', i: 5 }, l2: { t: 'b', i: 6 }, r2: { t: 'b', i: 7 },
  create: { t: 'b', i: 8 }, options: { t: 'b', i: 9 }, l3: { t: 'b', i: 10 }, r3: { t: 'b', i: 11 },
  dpup: { t: 'b', i: 12 }, dpdown: { t: 'b', i: 13 }, dpleft: { t: 'b', i: 14 }, dpright: { t: 'b', i: 15 },
  ps: { t: 'b', i: 16 }, touchpad: { t: 'b', i: 17 },
  lx: { t: 'a', i: 0, s: 1, r: 0 }, ly: { t: 'a', i: 1, s: 1, r: 0 }, rx: { t: 'a', i: 2, s: 1, r: 0 }, ry: { t: 'a', i: 3, s: 1, r: 0 },
};

/** Where the controllers' taught buttons are kept in this browser, by the name the browser gives each. */
export const MAPPINGS_KEY = 'psrpt.padmaps';

/** A new mapping for a controller to teach: what the browser's layout does now, nothing taught yet. */
export function startMapping(gamepad) {
  const map = {};
  for (const b of TEACH_BUTTONS) {
    const standard = gamepad && gamepad.mapping === 'standard' ? STANDARD[b.key] : null;
    const usable = standard && (standard.t === 'b' ? standard.i < (gamepad.buttons || []).length : standard.i < (gamepad.axes || []).length);
    map[b.key] = usable ? [{ ...standard }] : [];
  }
  return { analog: false, map };
}

function cleanInput(x) {
  if (!x || typeof x !== 'object') return null;
  const i = Math.trunc(Number(x.i));
  if (!(i >= 0 && i < 64)) return null;
  if (x.t === 'b') return { t: 'b', i };
  if (x.t === 'h') {
    const v = Number(x.v);
    return v >= -1.01 && v <= 1.01 ? { t: 'h', i, v: Math.round(v * 100) / 100 } : null;
  }
  if (x.t === 'a') {
    const s = Number(x.s) < 0 ? -1 : 1;
    const r = Number(x.r) <= -0.5 ? -1 : Number(x.r) >= 0.5 ? 1 : 0;
    return { t: 'a', i, s, r };
  }
  return null;
}

/** The taught controllers as kept ({id: {analog, map}}), anything broken left out. */
export function parseMappings(text) {
  let raw = null;
  try {
    raw = JSON.parse(text || 'null');
  } catch (e) {
    return {};
  }
  const out = {};
  if (!raw || typeof raw !== 'object') return out;
  for (const [id, m] of Object.entries(raw)) {
    if (!m || typeof m !== 'object' || !m.map || typeof m.map !== 'object') continue;
    const map = {};
    for (const b of TEACH_BUTTONS) {
      const list = Array.isArray(m.map[b.key]) ? m.map[b.key].map(cleanInput).filter(Boolean).slice(0, 2) : [];
      map[b.key] = list;
    }
    out[String(id).slice(0, 200)] = { analog: !!m.analog, map };
  }
  return out;
}

/** A gamepad as it is right now, to tell what has changed since. */
export function snapshot(gamepad) {
  return {
    buttons: Array.from(gamepad.buttons || [], (b) => (b && (b.pressed || b.value > 0.5) ? 1 : 0)),
    values: Array.from(gamepad.buttons || [], (b) => (b ? b.value || 0 : 0)),
    axes: Array.from(gamepad.axes || [], (v) => v || 0),
  };
}

/** Pushed this far from where it rests, an axis counts. */
export const AXIS_PUSH = 0.6;

/**
 * The input that was just pressed: a button that went down, or an axis pushed past AXIS_PUSH from
 * where it rested (as {t:'a', i, s: the direction, r: where it rests, -1, 0 or 1}); null if none.
 * @param {{buttons: number[], axes: number[]}} before
 * @param {{buttons: number[], axes: number[]}} now
 * @param {{axesOnly?: boolean}} [o] a stick waits for an axis only
 */
export function detectInput(before, now, o = {}) {
  if (!o.axesOnly) {
    for (let i = 0; i < now.buttons.length; i++) {
      if (now.buttons[i] && !before.buttons[i]) return { t: 'b', i };
    }
  }
  for (let i = 0; i < now.axes.length; i++) {
    const rest = before.axes[i] || 0;
    const moved = now.axes[i] - rest;
    // A D-pad that the browser reports as one axis (a "hat"): it rests outside -1..1, and each
    // direction is a value of its own
    if (Math.abs(rest) > 1.01) {
      if (Math.abs(moved) >= 0.1 && Math.abs(now.axes[i]) <= 1.01) return { t: 'h', i, v: Math.round(now.axes[i] * 100) / 100 };
      continue;
    }
    if (Math.abs(moved) >= AXIS_PUSH) {
      const r = rest <= -0.5 ? -1 : rest >= 0.5 ? 1 : 0;
      return { t: 'a', i, s: moved < 0 ? -1 : 1, r };
    }
  }
  return null;
}

/** How an input is written on its key: "Button 3", "Axis 2 +", "Axis 2 −". */
export function inputName(input, kind = 'button') {
  if (!input) return '';
  if (input.t === 'b') return `Button ${input.i}`;
  if (input.t === 'h') return `Hat ${input.i} · ${input.v.toFixed(2)}`;
  if (kind === 'axis') return `Axis ${input.i}`;
  return `Axis ${input.i} ${input.s < 0 ? '−' : '+'}`;
}

/** How far an input is pressed, 0..1. */
function inputAmount(gamepad, input) {
  if (input.t === 'b') {
    const b = (gamepad.buttons || [])[input.i];
    if (!b) return 0;
    return Math.max(b.value || 0, b.pressed && !(b.value > 0) ? 1 : 0);
  }
  const v = (gamepad.axes || [])[input.i] || 0;
  if (input.t === 'h') return Math.abs(v - input.v) < 0.1 ? 1 : 0;
  // From where it rests, towards the direction it was taught with: a trigger that rests at one
  // end goes the whole way, one that rests in the middle half of it
  const span = input.r !== 0 && input.r === -input.s ? 2 : 1;
  return Math.max(0, Math.min(1, ((v - input.r) * input.s) / span));
}

/** Whether an input is pressed, as a button. */
function inputPressed(gamepad, input) {
  if (input.t === 'b') {
    const b = (gamepad.buttons || [])[input.i];
    return !!b && (b.pressed || b.value > 0.5);
  }
  if (input.t === 'h') return inputAmount(gamepad, input) > 0;
  return inputAmount(gamepad, input) > 0.5;
}

const stickValue = (v) => Math.max(-32768, Math.min(32767, Math.round(v * 32767)));

/**
 * A taught controller, read: its buttons, triggers and sticks as the console wants them. The
 * sticks and triggers come from the standard layout unless they were taught too ("Also the
 * sticks and L2 / R2").
 * @returns {{buttons: number, l2: number, r2: number, lx: number, ly: number, rx: number, ry: number}}
 */
export function readMapped(gamepad, mapping) {
  const out = { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
  const map = mapping.map || {};
  for (const b of TEACH_BUTTONS) {
    if (b.kind !== 'button') continue;
    for (const input of map[b.key] || []) {
      if (inputPressed(gamepad, input)) out.buttons |= b.bit;
    }
  }
  const analog = !!mapping.analog;
  for (const key of ['l2', 'r2']) {
    const inputs = analog ? map[key] || [] : [STANDARD[key]];
    let v = 0;
    for (const input of inputs) v = Math.max(v, inputAmount(gamepad, input));
    out[key] = Math.max(0, Math.min(255, Math.round(v * 255)));
  }
  for (const key of ['lx', 'ly', 'rx', 'ry']) {
    const inputs = analog ? map[key] || [] : [STANDARD[key]];
    let v = 0;
    for (const input of inputs) {
      // A stick is an axis as it is; a button taught for one pushes it all the way
      const a = input.t === 'a' ? (gamepad.axes || [])[input.i] || 0 : inputAmount(gamepad, input);
      if (Math.abs(a) > Math.abs(v)) v = a;
    }
    out[key] = stickValue(v);
  }
  return out;
}

// ------------------------------------------------------------------ what this browser keeps

/**
 * The controller settings this browser keeps, with the app's defaults where nothing is kept
 * yet. `get(key)` gives what is kept under a key, or null (localStorage.getItem).
 * @returns {{rumble: number, byPosition: boolean, dpadTouch: boolean, dpadStep: number, dpadCombo: number[], mappings: object}}
 */
export function readControllerPrefs(get) {
  let combo = null;
  try {
    combo = JSON.parse(get('psrpt.dpadCombo') || 'null');
  } catch (e) {
    combo = null;
  }
  const step = Number(get('psrpt.dpadStep'));
  return {
    rumble: rumbleLevel(get('psrpt.rumble'), get('psrpt.haptics')),
    byPosition: get('psrpt.byPosition') === null ? DEFAULT_BY_POSITION : get('psrpt.byPosition') === '1',
    dpadTouch: get('psrpt.dpadTouch') === null ? DEFAULT_DPAD_TOUCH : get('psrpt.dpadTouch') === '1',
    dpadStep: step >= DPAD_STEP_MIN && step <= DPAD_STEP_MAX ? Math.round(step) : DEFAULT_DPAD_STEP,
    dpadCombo: cleanButtons(combo, DEFAULT_SWITCH_BUTTONS),
    mappings: parseMappings(get(MAPPINGS_KEY)),
  };
}

/** How a controller setting is kept: [key, text] for localStorage. */
export function controllerPrefEntry(name, value) {
  switch (name) {
    case 'rumble': return ['psrpt.rumble', String(value)];
    case 'byPosition': return ['psrpt.byPosition', value ? '1' : '0'];
    case 'dpadTouch': return ['psrpt.dpadTouch', value ? '1' : '0'];
    case 'dpadStep': return ['psrpt.dpadStep', String(value)];
    case 'dpadCombo': return ['psrpt.dpadCombo', JSON.stringify(value)];
    case 'mappings': return [MAPPINGS_KEY, JSON.stringify(value)];
    default: return null;
  }
}

/** Puts the controller settings into the controller (js/pad.js): what it reads and how it rumbles. */
export function applyControllerPrefs(pad, prefs) {
  pad.byPosition = !!prefs.byPosition;
  pad.dpadTouch.configure({ enabled: prefs.dpadTouch, step: prefs.dpadStep, combo: prefs.dpadCombo });
  pad.hapticsScale = rumbleScale(prefs.rumble);
  pad.mappings = prefs.mappings || {};
}

/** "Closing the stream": ask about the console's sleep where the host allows it, or leave it on. */
export const CLOSING_CHOICES = ['ask', 'on'];

/**
 * The general settings this browser keeps (GeneralPage.qml's, as far as a browser has them).
 * @returns {{closing: 'ask'|'on', reconnect: boolean, menuOn: boolean, menuButtons: number[]}}
 */
export function readGeneralPrefs(get) {
  let buttons = null;
  try {
    buttons = JSON.parse(get('psrpt.menuButtons') || 'null');
  } catch (e) {
    buttons = null;
  }
  return {
    closing: get('psrpt.closing') === 'on' ? 'on' : 'ask',
    reconnect: get('psrpt.reconnect') !== '0',
    menuOn: get('psrpt.menuOn') !== '0',
    menuButtons: cleanButtons(buttons, DEFAULT_MENU_BUTTONS),
    // Notifications say who wrote, not what, unless the player wants the words (off, as in the app)
    notifyWords: get('psrpt.notifyWords') === '1',
    // Clips (clip/clips.js): the last seconds are kept while one plays; on, as in the app. How many, and the key
    clips: get('psrpt.clips') !== '0',
    clipSeconds: clipLength(get('psrpt.clipSeconds')),
    clipKey: readKey(get('psrpt.clipKey')),
    // The stream statistics (js/statsline.js): off, compact, detailed; on before 1.0.0 is detailed
    statsLevel: get('psrpt.statsLevel') !== null && get('psrpt.statsLevel') !== undefined
      ? Math.max(0, Math.min(2, Number(get('psrpt.statsLevel')) || 0)) : (get('psrpt.stats') === '1' ? 2 : 0),
    statsItems: Number.isFinite(Number(get('psrpt.statsItems'))) && get('psrpt.statsItems') !== null && get('psrpt.statsItems') !== undefined
      ? Number(get('psrpt.statsItems')) & 255 : 1 | 4 | 8 | 16,
    statsCorner: [0, 1, 2, 3].includes(Number(get('psrpt.statsCorner'))) && get('psrpt.statsCorner') !== null && get('psrpt.statsCorner') !== undefined
      ? Number(get('psrpt.statsCorner')) : 1,
    // Warn about weak Wi-Fi (per cent), the app's Sound & Wi-Fi and its default (js/weaknote.js)
    weakWifi: get('psrpt.weakWifi') !== null && get('psrpt.weakWifi') !== undefined && Number.isFinite(Number(get('psrpt.weakWifi')))
      ? Math.max(0, Math.min(100, Math.round(Number(get('psrpt.weakWifi'))))) : 3,
  };
}

/** How a general setting is kept: [key, text] for localStorage. */
export function generalPrefEntry(name, value) {
  switch (name) {
    case 'closing': return ['psrpt.closing', value === 'on' ? 'on' : 'ask'];
    case 'reconnect': return ['psrpt.reconnect', value ? '1' : '0'];
    case 'menuOn': return ['psrpt.menuOn', value ? '1' : '0'];
    case 'menuButtons': return ['psrpt.menuButtons', JSON.stringify(value)];
    case 'notifyWords': return ['psrpt.notifyWords', value ? '1' : '0'];
    case 'clips': return ['psrpt.clips', value ? '1' : '0'];
    case 'clipSeconds': return ['psrpt.clipSeconds', String(clipLength(value))];
    case 'clipKey': return ['psrpt.clipKey', value ? readKey(value) : ''];
    case 'statsLevel': return ['psrpt.statsLevel', String(value)];
    case 'statsItems': return ['psrpt.statsItems', String(value & 255)];
    case 'statsCorner': return ['psrpt.statsCorner', String(value)];
    case 'weakWifi': return ['psrpt.weakWifi', String(Math.max(0, Math.min(100, Math.round(value))))];
    default: return null;
  }
}

// ------------------------------------------------------------------ the emote wheel

const EMOTE_DPAD = [P.BTN.DpadUp, P.BTN.DpadRight, P.BTN.DpadDown, P.BTN.DpadLeft];
/** Triangle, Circle, Cross, Square: the face buttons where the D-pad's directions are (Y, B, A, X). */
const EMOTE_FACE = [P.BTN.Triangle, P.BTN.Circle, P.BTN.Cross, P.BTN.Square];
const EMOTE_WHEEL_BUTTONS = EMOTE_DPAD.concat(EMOTE_FACE, [P.BTN.L1, P.BTN.R1, P.BTN.R3]).reduce((a, b) => a | b, 0);
/** Held this long, the wheel shows (a quicker emote shows it as it goes). */
export const EMOTE_WHEEL_AFTER_MS = 220;
/** Let go without an emote: Create reaches the game as a press this long. */
export const CREATE_TAP_MS = 90;

/**
 * Create (Share, View) held in a session: the emote wheel, as the app does it (StreamSession::EmoteCombo).
 * Create and what goes down while it is held stay out of the game; what was held before goes on. The
 * D-pad sends emotes 1 to 4 (up, right, down, left), the face buttons 5 to 8 (Triangle, Circle, Cross,
 * Square), L1 and R1 switch packs. Let go without an emote, the game gets a short press of Create.
 */
export class EmoteCombo {
  constructor() {
    this.enabled = true;
    /** @type {function(string, number): boolean} sends an emote; false when it did not go */
    this.send = () => false;
    /** @type {function(): string[]} the packs this player may send, in their order */
    this.packs = () => ['free'];
    /** @type {function(): string} the pack chosen last */
    this.packNow = () => 'free';
    /** @type {function(string): void} another pack chosen on the wheel */
    this.packChosen = () => {};
    /** @type {function(): void} the right stick pressed meanwhile: the last seconds are kept (clip/clips.js) */
    this.clip = () => {};
    this.reset();
  }

  reset() {
    this.held = false;
    this.used = false;
    this.before = 0;
    this.seen = 0;
    this.since = 0;
    this.lit = -1;
    this.litAt = 0;
    this.pack = '';
    this.tapUntil = 0;
    this.pressedOnce = false;
  }

  /** What the HUD shows: {shown, pack, lit, litAt, more}. */
  wheel(now) {
    return {
      shown: this.held && (this.pressedOnce || now - this.since >= EMOTE_WHEEL_AFTER_MS),
      pack: this.pack || this.packNow(), lit: this.lit, litAt: this.litAt, more: this.packs().length > 1,
    };
  }

  /**
   * Before the state goes to the game: changed in place and returned.
   * @param {object} pad a P.emptyPad()-shaped state
   * @param {number} now milliseconds (performance.now())
   * @param {boolean} active a session where emotes go (not the lobby, not alone)
   */
  apply(pad, now, active = true) {
    const on = this.enabled && active;
    const create = (pad.buttons & P.BTN.Share) !== 0;
    if (on && create && !this.held) {
      this.reset();
      this.held = true;
      this.since = now;
      this.before = pad.buttons & ~P.BTN.Share;
      this.pack = this.packNow();
    }
    if (this.held) {
      if (on && create) {
        pad.buttons &= ~P.BTN.Share;
        this.before &= pad.buttons;
        const fresh = pad.buttons & EMOTE_WHEEL_BUTTONS & ~this.before;
        const pressed = fresh & ~this.seen;
        this.seen = fresh;
        pad.buttons &= ~fresh;
        if (pressed) {
          // The right stick keeps the last seconds: no emote, and the wheel stays as it was
          if (pressed & P.BTN.R3) {
            this.used = true;
            this.clip();
          }
          this.pressedOnce = this.pressedOnce || (pressed & ~P.BTN.R3) !== 0;
          const packs = this.packs();
          if (pressed & (P.BTN.L1 | P.BTN.R1)) {
            const at = Math.max(0, packs.indexOf(this.pack));
            this.pack = packs[(at + ((pressed & P.BTN.R1) ? 1 : packs.length - 1)) % packs.length] || 'free';
            this.packChosen(this.pack);
            this.used = true;
            this.lit = -1;
          }
          for (let i = 0; i < 8; i++) {
            if (pressed & (i < 4 ? EMOTE_DPAD[i] : EMOTE_FACE[i - 4])) {
              this.used = true;
              if (this.send(this.pack, i)) {
                this.lit = i;
                this.litAt = now;
              }
              break;
            }
          }
        }
      } else {
        const tap = on && !this.used;
        this.held = false;
        if (tap) this.tapUntil = now + CREATE_TAP_MS;
      }
    }
    if (this.tapUntil) {
      if (now < this.tapUntil) pad.buttons |= P.BTN.Share;
      else this.tapUntil = 0;
    }
    return pad;
  }
}
