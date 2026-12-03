// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's inputs ("k:KeyW", "m:1", "w:up": keypad.js) as the phone and tablet apps' shared core
// names them (mobile/core/include/ctguest.h, ct_keypad_bind): a key by its USB HID usage, which is
// what iOS's GCKeyCode is and what the Android app maps its key codes to; a mouse button as
// 0x40000000 + 1..5; the wheel as 0x40001001 (up) and 0x40001002 (down). For keys.html, whose
// bindings the apps hand to their core.

import { FUNCTIONS } from './keypad.js';

export const HID_MOUSE = 0x40000000;
export const HID_WHEEL_UP = 0x40001001;
export const HID_WHEEL_DOWN = 0x40001002;

const NAMED = {
  Enter: 0x28, Escape: 0x29, Backspace: 0x2a, Tab: 0x2b, Space: 0x2c, Minus: 0x2d, Equal: 0x2e,
  BracketLeft: 0x2f, BracketRight: 0x30, Backslash: 0x31, Semicolon: 0x33, Quote: 0x34, Backquote: 0x35,
  Comma: 0x36, Period: 0x37, Slash: 0x38, CapsLock: 0x39,
  PrintScreen: 0x46, ScrollLock: 0x47, Pause: 0x48, Insert: 0x49, Home: 0x4a, PageUp: 0x4b, Delete: 0x4c,
  End: 0x4d, PageDown: 0x4e, ArrowRight: 0x4f, ArrowLeft: 0x50, ArrowDown: 0x51, ArrowUp: 0x52,
  NumLock: 0x53, NumpadDivide: 0x54, NumpadMultiply: 0x55, NumpadSubtract: 0x56, NumpadAdd: 0x57,
  NumpadEnter: 0x58, NumpadDecimal: 0x63, IntlBackslash: 0x64, ContextMenu: 0x65, NumpadEqual: 0x67,
  ControlLeft: 0xe0, ShiftLeft: 0xe1, AltLeft: 0xe2, MetaLeft: 0xe3,
  ControlRight: 0xe4, ShiftRight: 0xe5, AltRight: 0xe6, MetaRight: 0xe7,
};

/** A key's code as a browser names it (KeyboardEvent.code) as its USB HID usage; 0 when it has none. */
export function hidOfCode(code) {
  let m = /^Key([A-Z])$/.exec(code);
  if (m) return 0x04 + m[1].charCodeAt(0) - 65;
  m = /^Digit([0-9])$/.exec(code);
  if (m) return m[1] === '0' ? 0x27 : 0x1e + Number(m[1]) - 1;
  m = /^F([0-9]{1,2})$/.exec(code);
  if (m) {
    const n = Number(m[1]);
    if (n >= 1 && n <= 12) return 0x3a + n - 1;
    if (n >= 13 && n <= 24) return 0x68 + n - 13;
  }
  m = /^Numpad([0-9])$/.exec(code);
  if (m) return m[1] === '0' ? 0x62 : 0x59 + Number(m[1]) - 1;
  return NAMED[code] || 0;
}

/** The other way: a USB HID usage as the code a browser names (for showing what the app knows); '' when none. */
export function codeOfHid(usage) {
  if (usage >= 0x04 && usage <= 0x1d) return 'Key' + String.fromCharCode(65 + usage - 0x04);
  if (usage >= 0x1e && usage <= 0x26) return 'Digit' + (usage - 0x1e + 1);
  if (usage === 0x27) return 'Digit0';
  if (usage >= 0x3a && usage <= 0x45) return 'F' + (usage - 0x3a + 1);
  if (usage >= 0x68 && usage <= 0x73) return 'F' + (usage - 0x68 + 13);
  if (usage >= 0x59 && usage <= 0x61) return 'Numpad' + (usage - 0x59 + 1);
  if (usage === 0x62) return 'Numpad0';
  for (const [code, value] of Object.entries(NAMED)) if (value === usage) return code;
  return '';
}

/** One input ("k:KeyW", "m:2", "w:up") as the core's number; 0 when it has none. */
export function hidOfInput(input) {
  if (typeof input !== 'string') return 0;
  if (input.startsWith('k:')) return hidOfCode(input.slice(2));
  if (input.startsWith('m:')) {
    const n = Number(input.slice(2));
    return n >= 1 && n <= 5 ? HID_MOUSE + n : 0;
  }
  if (input === 'w:up') return HID_WHEEL_UP;
  if (input === 'w:down') return HID_WHEEL_DOWN;
  return 0;
}

/**
 * Bindings as keypad.js keeps them ({function: [inputs]}) as the core takes them: [function's
 * number in the desktop's order (keymouse::Function), input] pairs, what has no number left out.
 */
export function hidBindings(bindings) {
  const out = [];
  FUNCTIONS.forEach(([id], index) => {
    for (const input of (bindings && bindings[id]) || []) {
      const code = hidOfInput(input);
      if (code) out.push([index, code]);
    }
  });
  return out;
}
