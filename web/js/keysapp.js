// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Keyboard & mouse in the phone and tablet apps (keys.html, mobile/): the page's own dialog of that
// name (keysdialog.js, the desktop's KeyboardPage.qml row by row), filling the app's screen. The
// app keeps what is set and hands it to its shared core, which plays the keyboard and the mouse as
// the controller (ct_keypad_bind, ct_keypad_options), with the keys as USB HID usages (hidkeys.js).
//
//   app -> page  ctKeys.load({bindings, options, keyboard, mouseTouch} | null, skin)
//                  what was kept (null: nothing yet, the shooter layout as the app plays it), and
//                  the controller the "Try it" picture shows ("PS5", "PS4", "Xbox")
//   app -> page  ctKeys.back() -> bool
//                  the remote's Back (a TV's has no Escape): a key waited for, or "Try it", ends; false when
//                  neither was on (then the app's Back closes the page)
//   page -> app  {type: 'ready'}
//                {type: 'keys', bindings, options, keyboard, mouseTouch, hid: [[function, input]]}
//                  on each change: keep the first five, play with `hid` and `options`
//                {type: 'close'}

import { hidBindings } from './hidkeys.js';
import './insettings.js';
import { KeysDialog } from './keysdialog.js';
import { Converter, LAYOUTS } from './keypad.js';
import { moveIn, topDialog } from './padnav.js';

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

const keypad = new Converter();
const switches = { keyboard: true, mouseTouch: true };
let skin = 'PS5';
let dialog = null;

/** What is set, to keep and to play with. */
function keep() {
  const bindings = keypad.getBindings();
  post({
    type: 'keys',
    bindings,
    options: keypad.options,
    keyboard: switches.keyboard,
    mouseTouch: switches.mouseTouch,
    hid: hidBindings(bindings),
  });
}

function show() {
  if (!dialog) {
    dialog = new KeysDialog(document.getElementById('keys'), document.getElementById('keys-body'), keypad, {
      // The apps catch the mouse while a game is played (Android's pointer capture, iOS's GCMouse)
      canAim: true,
      switches,
      skin: () => skin,
      onChange: keep,
    });
  } else {
    dialog.build();
  }
}

window.ctKeys = {
  load(kept, padSkin) {
    const k = typeof kept === 'string' ? JSON.parse(kept || 'null') : kept;
    if (padSkin) skin = padSkin;
    if (k && k.bindings) {
      keypad.setBindings(k.bindings);
      keypad.setOptions(k.options || {});
      switches.keyboard = k.keyboard !== false;
      switches.mouseTouch = k.mouseTouch !== false;
    } else {
      // As the app plays before anything is set: the shooter layout, the mouse aiming
      keypad.setBindings(LAYOUTS.shooter);
      keypad.setOptions({ ...keypad.options, aim: true, deadZone: 0.12 });
    }
    show();
  },
  back() {
    if (!dialog || (!dialog.listening && !dialog.trying)) return false;
    dialog.stopListening();
    dialog.setTrying(false);
    return true;
  },
};

document.getElementById('done').addEventListener('click', () => post({ type: 'close' }));

// A TV's remote and a controller's d-pad: from one control to the nearest, as the app's own pages (in an open
// window of the page only that). Not in a text field's cursor, on a slider or in a list's choice.
window.addEventListener('keydown', (e) => {
  const dirs = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' };
  const dir = dirs[e.key];
  if (!dir || e.defaultPrevented) return;
  const a = document.activeElement;
  const sideways = dir === 'left' || dir === 'right';
  if (a && a.tagName === 'INPUT' && (a.type === 'text' || a.type === 'range' || a.type === 'number') && sideways) return;
  if (a && a.tagName === 'SELECT' && !sideways) return;
  if (moveIn(topDialog() || document.querySelector('main'), dir)) e.preventDefault();
});

post({ type: 'ready' });
