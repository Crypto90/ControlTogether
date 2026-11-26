// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controllers: the app's settings page of that name (gui/src/qml/settings/ControllersPage.qml),
// with the same rows and words: the controllers connected now, teaching one its buttons
// (ControllerMappingDialog.qml), buttons by position, rumble, and the touchpad from the D-pad.
// What a browser cannot do is said in its row: it reads controllers only while the page is in
// front, and it cannot play a DualSense's haptics. A controller taught here is kept in this
// browser, by the name the browser gives it (js/controllers.js).

import { button, el, select } from './dom.js';
import { icon } from './menu.js';
import { controllerKind, controllerName } from './pad.js';
import * as P from './proto.js';
import { group, pill, row, slider, toggle } from './setparts.js';
import {
  BUTTON_NAMES, DPAD_STEP_MAX, DPAD_STEP_MIN, RUMBLE_NAMES, SWITCH_CAPS, TEACH_BUTTONS, chosenButtons, detectInput,
  inputName, snapshot, startMapping,
} from './controllers.js';

/** How long after a result the controller's button that brought it is not an answer to it. */
const SETTLE_MS = 500;

/** The name a browser gives a controller, without the numbers it adds ("(Vendor: 045e …)"). */
function cleanId(id) {
  const s = String(id || '')
    .replace(/\s*\((?:STANDARD GAMEPAD\s*)?Vendor:[^)]*\)\s*/gi, ' ')
    .replace(/^[0-9a-f]{4}-[0-9a-f]{4}-/i, '')
    .trim();
  return s || 'Controller';
}

/** What the page calls a controller: the kind it knows, or the name the controller gives itself. */
export function padTitle(gamepad) {
  const kind = controllerKind(gamepad.id);
  return kind === P.CONTROLLER_OTHER ? cleanId(gamepad.id) : controllerName(kind);
}

/** Its charge in words and a colour, as the app's batteryInfo(): unknown is "Ready". */
function batteryInfo(level) {
  if (level === P.BATTERY_WIRED) return { text: 'On a cable', fill: -1, color: '#9ff0cc' };
  if (!(level <= 100)) return { text: 'Ready', fill: -1, color: '#9ff0cc' };
  if (level >= 90) return { text: 'Battery full', fill: 1, color: '#9ff0cc' };
  if (level >= 40) return { text: 'Battery half full', fill: 0.55, color: '#9ff0cc' };
  if (level >= 15) return { text: 'Battery low', fill: 0.25, color: '#fbd98c' };
  return { text: 'Battery almost empty', fill: 0.08, color: '#ff9a9a' };
}

/** Key caps for chosen buttons, "+" between them, or "No buttons". */
export function capsFor(indices, caps) {
  const wrap = el('span', 'ctl-caps');
  const chosen = chosenButtons(indices);
  if (!chosen.length) {
    wrap.append(el('span', 'ctl-none', 'No buttons'));
    return wrap;
  }
  chosen.forEach((n, i) => {
    if (i > 0) wrap.append(el('span', 'ctl-plus', '+'));
    wrap.append(el('kbd', '', caps[n] || '?'));
  });
  return wrap;
}

/** Four choices of a button each, as the app's "Buttons" row: up to four, held together. */
export function buttonSelects(indices, onChange) {
  const wrap = el('span', 'ctl-selects');
  const list = indices.slice();
  const selects = list.map((value, i) => {
    const s = select('ctl-select', BUTTON_NAMES, (v) => {
      list[i] = Number(v);
      onChange(list.slice());
    });
    s.value = String(value);
    s.setAttribute('aria-label', `Button ${i + 1}`);
    return s;
  });
  wrap.append(...selects);
  wrap.set = (next) => {
    next.forEach((v, i) => {
      list[i] = v;
      selects[i].value = String(v);
    });
  };
  return wrap;
}

/**
 * A card in front of everything, as the app's pop-up while it waits for a controller's button:
 * an icon, what to do, and "Waiting for a button…" with Cancel; or a result with OK.
 */
class WaitCard {
  constructor(onCancel) {
    this.onCancel = onCancel;
    this.d = el('dialog', 'dialog ask-card ctl-wait');
    this.tile = el('div', 'ctl-wait-tile');
    this.title = el('h2', '');
    this.text = el('p', '');
    const words = el('div', 'ctl-wait-words');
    words.append(this.title, this.text);
    const head = el('div', 'ctl-wait-head');
    head.append(this.tile, words);
    this.dot = el('span', 'ctl-wait-dot');
    this.waitText = el('span', 'ctl-wait-text', 'Waiting for a button…');
    this.gap = el('span', 'ctl-wait-gap');
    this.action = pill('ghost', 'Cancel', '', () => this.dismiss());
    const foot = el('div', 'ctl-wait-foot');
    foot.append(this.dot, this.waitText, this.gap, this.action);
    this.d.append(head, foot);
    // Escape: cancel, or OK
    this.d.addEventListener('cancel', (e) => {
      e.preventDefault();
      this.dismiss();
    });
    this.settling = false;
    this.waiting = false;
  }

  /** @param {'wait'|'done'|'info'} tone */
  show(tone, title, text) {
    this.waiting = tone === 'wait';
    this.d.dataset.tone = tone;
    this.tile.replaceChildren(icon(tone === 'done' ? 'check' : tone === 'info' ? 'info' : 'gamepad', 26));
    this.title.textContent = title;
    this.text.textContent = text;
    this.dot.hidden = !this.waiting;
    this.waitText.hidden = !this.waiting;
    this.gap.hidden = this.waiting;
    this.action.set(this.waiting ? 'ghost' : 'primary', this.waiting ? 'Cancel' : 'OK', '');
    if (!this.d.isConnected) document.body.append(this.d);
    if (!this.d.open) this.d.showModal();
    this.action.focus();
  }

  /** A result has come: the button that brought it does not close it at once. */
  settle() {
    this.settling = true;
    setTimeout(() => {
      this.settling = false;
    }, SETTLE_MS);
  }

  dismiss() {
    if (this.settling) return;
    const was = this.waiting;
    this.close();
    if (was && this.onCancel) this.onCancel();
  }

  close() {
    this.waiting = false;
    if (this.d.open) this.d.close();
    this.d.remove();
  }
}

export class ControllersDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body where everything but the title and "Close" goes
   * @param {import('./pad.js').Pad} pad
   * @param {object} h
   * @param {() => {rumble: number, byPosition: boolean, dpadTouch: boolean, dpadStep: number, dpadCombo: number[]}} h.prefs
   * @param {(name: string, value: any) => void} h.onPref one of those changed, or 'mappings' (pad.mappings, set already)
   * @param {() => void} h.onKeys opens Keyboard & mouse
   */
  constructor(dialog, body, pad, h) {
    this.dialog = dialog;
    this.body = body;
    this.pad = pad;
    this.h = h;
    this.changingSwitch = false;
    /** Waiting for a controller's button: {mode: 'teach'|'reset'|'button', index, before, ...}, or null. */
    this.wait = null;
    /** After a press was taken, until the controller is let go: its buttons are nobody else's. */
    this.settleUntil = 0;
    this.settlePad = -1;
    this.timer = 0;
    this.padsKey = '';
    this.card = new WaitCard(() => this.stopWaiting());
    this.teach = null;
    dialog.addEventListener('close', () => {
      this.stopWaiting();
      this.card.close();
      this.stopPolling();
    });
    this.build();
  }

  /**
   * True while a controller's button is wanted here, and right after one came until it is let go:
   * the page's controller navigation leaves those presses alone.
   */
  get capturing() {
    if (this.wait) return true;
    if (!this.settleUntil) return false;
    const g = this.settlePad >= 0 ? this.gamepadAt(this.settlePad) : null;
    const held = !!g && Array.from(g.buttons || []).some((b) => b && (b.pressed || b.value > 0.5));
    if (held || performance.now() < this.settleUntil) return true;
    this.settleUntil = 0;
    return false;
  }

  show() {
    this.refresh();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
    this.startPolling();
  }

  // ------------------------------------------------------------------ building

  build() {
    const prefs = this.h.prefs();

    // ---- connected now
    this.padList = el('div', 'ctl-pads');
    this.teachButton = pill('ghost', 'Teach…', '', () => this.startWaiting('teach'));
    this.resetButton = pill('ghost', 'Reset…', '', () => this.startWaiting('reset'));
    this.teachRow = row({
      title: 'Teach a controller its buttons',
      subtitle: 'For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.',
      controls: [this.teachButton, this.resetButton],
    });
    const connected = group('Connected now', [this.padList, this.teachRow]);

    // ---- buttons
    const background = row({
      title: 'Also when another window is in front',
      subtitle: 'A browser reads the controller only while this page is in front: it cannot keep reading it in the background.',
      textMin: 150,
      controls: [],
    });
    this.positionSwitch = toggle('Buttons by position', prefs.byPosition, (on) => this.h.onPref('byPosition', on));
    const position = row({ title: 'Buttons by position', subtitle: 'By where they sit, not their label: for Nintendo-style layouts.', textMin: 150, switch: this.positionSwitch });
    const buttons = group('Buttons', [background, position]);

    // ---- rumble
    this.rumbleSlider = slider('Rumble strength', {
      min: 0, max: 5, step: 1, value: prefs.rumble, width: 210, valueWidth: 80, format: (v) => RUMBLE_NAMES[Math.round(v)] || '',
    }, (v) => this.h.onPref('rumble', Math.round(v)));
    const strength = row({
      title: 'Rumble strength',
      subtitle: 'For controllers without haptics. In a browser that is every controller: the game\'s haptics rumble.',
      textMin: 150,
      controls: [this.rumbleSlider],
    });
    const haptics = row({
      title: 'DualSense haptics',
      subtitle: 'A browser cannot play a DualSense\'s haptics: it rumbles, as strong as Rumble strength says.',
      textMin: 150,
      controls: [],
    });
    const rumble = group('Rumble', [strength, haptics]);

    // ---- the touchpad from the D-pad
    this.dpadSwitch = toggle('Swipe with the D-pad', prefs.dpadTouch, (on) => {
      this.h.onPref('dpadTouch', on);
      this.refresh();
    });
    const swipe = row({ title: 'Swipe with the D-pad', subtitle: 'Switch the D-pad to swiping on the touchpad.', textMin: 150, switch: this.dpadSwitch });
    this.stepSlider = slider('Swipe step', {
      min: DPAD_STEP_MIN, max: DPAD_STEP_MAX, step: 1, value: prefs.dpadStep, width: 210, valueWidth: 80,
      format: (v) => `${Math.round(v) / 100} mm`,
    }, (v) => this.h.onPref('dpadStep', Math.round(v)));
    this.stepRow = row({ title: 'Swipe step', subtitle: 'How far one press moves.', sub: true, textMin: 120, controls: [this.stepSlider] });
    this.switchCaps = el('span', 'ctl-caps-slot');
    this.switchChange = pill('ghost', 'Change…', '', () => {
      this.changingSwitch = !this.changingSwitch;
      this.refresh();
    });
    this.switchRow = row({
      title: 'Switch between D-pad and touchpad',
      subtitle: 'Hold these together.',
      sub: true,
      controls: [this.switchCaps, this.switchChange],
    });
    this.switchSelects = buttonSelects(prefs.dpadCombo, (list) => {
      this.h.onPref('dpadCombo', list);
      this.refresh();
    });
    this.switchSelects.classList.add('two');
    this.switchButtonsRow = row({ title: 'Buttons', subtitle: 'Up to four, held together.', sub: true, textMin: 120, controls: [this.switchSelects] });
    const dpad = group('Touchpad from the D-pad', [swipe, this.stepRow, this.switchRow, this.switchButtonsRow]);
    const note = el('span', 'ctl-group-note', 'for controllers without one');
    dpad.firstElementChild.after(note);
    const head = el('div', 'ctl-group-head');
    dpad.firstElementChild.before(head);
    head.append(dpad.querySelector('.set-label'), note);

    // Buttons and rumble on the left, the touchpad from the D-pad on the right, where there is room
    const left = el('div', 'ctl-column');
    left.append(buttons, rumble);
    const split = el('div', 'ctl-split');
    split.append(left, dpad);

    this.body.replaceChildren(connected, split);
    this.refresh();
  }

  // ------------------------------------------------------------------ what it shows

  refresh() {
    const prefs = this.h.prefs();
    this.positionSwitch.checked = !!prefs.byPosition;
    this.rumbleSlider.set(prefs.rumble);
    this.dpadSwitch.checked = !!prefs.dpadTouch;
    this.stepSlider.set(prefs.dpadStep);
    this.stepRow.setEnabled(!!prefs.dpadTouch);
    this.switchRow.setEnabled(!!prefs.dpadTouch);
    this.switchButtonsRow.setEnabled(!!prefs.dpadTouch);
    this.switchCaps.replaceChildren(capsFor(prefs.dpadCombo, SWITCH_CAPS));
    this.switchChange.set('ghost', this.changingSwitch ? 'Done' : 'Change…', '');
    this.switchButtonsRow.hidden = !this.changingSwitch;
    this.switchSelects.set(prefs.dpadCombo);
    this.drawPads(true);
  }

  /** The controllers the browser sees, drawn again only when that changes. */
  drawPads(force = false) {
    const pads = this.pad.gamepads();
    const ds = this.pad.dualsense;
    const battery = ds && ds.live ? this.pad.battery : P.BATTERY_UNKNOWN;
    const key = JSON.stringify([pads.map((g) => [g.index, g.id, g.mapping]), battery, Object.keys(this.pad.mappings || {})]);
    if (!force && key === this.padsKey) return;
    this.padsKey = key;
    const focused = this.padList.contains(document.activeElement);
    const rows = pads.map((g) => {
      const kind = controllerKind(g.id);
      const playStation = kind === P.CONTROLLER_DUALSENSE || kind === P.CONTROLLER_DUALSHOCK4;
      const taught = !!(this.pad.mappings || {})[g.id];
      const note = taught ? 'Taught its buttons in this browser. Reset gives it back the ones it came with.'
        : !playStation || g.mapping !== 'standard' ? 'If its buttons mix up, teach them below.' : '';
      return this.padRow(padTitle(g), note, playStation, batteryInfo(kind === P.CONTROLLER_DUALSENSE ? battery : P.BATTERY_UNKNOWN));
    });
    if (!rows.length) {
      const none = el('div', 'ctl-pad');
      const tile = el('div', 'ctl-pad-tile none');
      tile.append(icon('gamepad', 22));
      const texts = el('div', 'ctl-pad-texts');
      const link = button('ctl-link', 'Keyboard & mouse ›', () => this.h.onKeys());
      texts.append(el('b', 'ctl-pad-name', 'No controller connected'),
        el('span', 'ctl-pad-note', 'Plug one in with a cable or pair it over Bluetooth, then press a button on it: a browser only sees a controller once a button on it was pressed. The keyboard can be a controller too.'),
        link);
      none.append(tile, texts);
      rows.push(none);
    }
    this.padList.replaceChildren(...rows);
    this.teachRow.setEnabled(pads.length > 0);
    const other = pads.some((g) => controllerKind(g.id) === P.CONTROLLER_OTHER || g.mapping !== 'standard');
    this.teachButton.set(other ? 'primary' : 'ghost', 'Teach…', '');
    if (focused && !this.padList.contains(document.activeElement)) {
      const link = this.padList.querySelector('button');
      (link || this.teachButton).focus();
    }
  }

  padRow(name, note, known, battery) {
    const r = el('div', 'ctl-pad');
    const tile = el('div', 'ctl-pad-tile' + (known ? '' : ' other'));
    tile.append(icon('gamepad', 22));
    const texts = el('div', 'ctl-pad-texts');
    texts.append(el('b', 'ctl-pad-name', name));
    if (note) texts.append(el('span', 'ctl-pad-note', note));
    const charge = el('span', 'ctl-charge');
    charge.style.color = battery.color;
    if (battery.fill >= 0) {
      const cell = el('span', 'ctl-cell');
      const fill = el('span', 'ctl-cell-fill');
      fill.style.width = `${Math.max(2, 16 * battery.fill)}px`;
      fill.style.background = battery.color;
      cell.append(fill);
      charge.append(cell);
    }
    charge.append(el('span', '', battery.text));
    r.append(tile, texts, charge);
    return r;
  }

  // ------------------------------------------------------------------ the controllers, read while it is open

  startPolling() {
    if (this.timer) return;
    this.timer = setInterval(() => this.poll(), 16);
  }

  stopPolling() {
    clearInterval(this.timer);
    this.timer = 0;
  }

  gamepadAt(index) {
    return this.pad.gamepads().find((g) => g.index === index) || null;
  }

  poll() {
    const open = this.dialog.open || (this.teach && this.teach.d.open);
    if (!open && !this.wait) {
      this.stopPolling();
      return;
    }
    if (this.dialog.open) this.drawPads();
    const w = this.wait;
    if (!w) return;
    if (w.mode === 'teach' || w.mode === 'reset') {
      // Which controller: the one whose button goes down
      for (const g of this.pad.gamepads()) {
        const now = snapshot(g);
        const before = w.before.get(g.index);
        if (!before) {
          w.before.set(g.index, now);
          continue;
        }
        const pressed = now.buttons.some((b, i) => b && !before.buttons[i]);
        before.buttons = before.buttons.map((b, i) => (b && now.buttons[i] ? 1 : 0));
        if (pressed) {
          this.picked(g);
          return;
        }
      }
      return;
    }
    // A button of the controller being taught
    const g = this.gamepadAt(w.index);
    if (!g) return;
    const now = snapshot(g);
    const input = detectInput(w.before, now, { axesOnly: w.entry.kind === 'axis' });
    w.before.buttons = w.before.buttons.map((b, i) => (b && now.buttons[i] ? 1 : 0));
    if (input) this.taken(input);
  }

  // ------------------------------------------------------------------ teaching

  /** Waits for a button on any controller: the one to teach, or to give back its buttons. */
  startWaiting(mode) {
    const before = new Map();
    for (const g of this.pad.gamepads()) before.set(g.index, snapshot(g));
    this.wait = { mode, before };
    this.card.show('wait', 'Press a button on the controller', mode === 'teach'
      ? 'Any button on the controller you want to teach. Then you show it which button is which.'
      : 'Any button on the controller that should get back the buttons it came with.');
    this.startPolling();
  }

  stopWaiting() {
    this.wait = null;
  }

  /** The controller was picked by one of its buttons. */
  picked(g) {
    const mode = this.wait.mode;
    this.wait = null;
    this.settleUntil = performance.now() + SETTLE_MS;
    this.settlePad = g.index;
    if (mode === 'reset') {
      const maps = { ...(this.pad.mappings || {}) };
      if (!maps[g.id]) {
        this.card.show('info', 'Nothing to reset', 'This controller was never taught here: it has the buttons it came with.');
      } else {
        delete maps[g.id];
        this.pad.mappings = maps;
        this.h.onPref('mappings', maps);
        this.card.show('done', 'Its buttons are back', 'The controller has the buttons it came with again.');
      }
      this.card.settle();
      this.drawPads(true);
      return;
    }
    this.card.close();
    this.openTeach(g);
  }

  /** The teaching view, as the app's ControllerMappingDialog: the buttons in a grid, click one, press it. */
  openTeach(g) {
    const kept = (this.pad.mappings || {})[g.id];
    const name = padTitle(g);
    const t = {
      id: g.id,
      index: g.index,
      name,
      mapping: kept ? JSON.parse(JSON.stringify(kept)) : startMapping(g),
      altered: false,
      d: el('dialog', 'dialog settings ctl-teach'),
      grid: el('div', 'ctl-grid'),
      focus: null,
    };
    this.teach = t;
    const title = el('h2', '', 'Teach a controller its buttons');
    const sub = el('p', '', name);
    const body = el('div', 'set-body');
    const analog = toggle('Also the sticks and L2 / R2', t.mapping.analog, (on) => {
      t.mapping.analog = on;
      t.altered = true;
      this.drawTeach();
    });
    const controller = group('Controller', [row({
      title: 'Also the sticks and L2 / R2',
      subtitle: 'Teaches the sticks and the analogue triggers as well.',
      textMin: 180,
      switch: analog,
    })]);
    const about = el('p', 'set-note ctl-grid-about',
      'Click a button, then press the one on your controller that should do it. A second one is optional. Save at the bottom right.');
    const buttons = el('section', 'set-group');
    buttons.append(el('h3', 'set-label', 'Buttons'), about, t.grid);
    body.append(controller, buttons);
    const cancel = button('ghost', 'Cancel', () => t.d.close());
    this.saveButton = button('primary', 'Save the buttons', () => {
      const maps = { ...(this.pad.mappings || {}), [t.id]: t.mapping };
      this.pad.mappings = maps;
      this.h.onPref('mappings', maps);
      t.d.close();
    });
    const foot = el('div', 'row end');
    foot.append(cancel, this.saveButton);
    t.d.append(title, sub, body, foot);
    t.d.addEventListener('close', () => {
      this.stopWaiting();
      this.card.close();
      t.d.remove();
      if (this.teach === t) this.teach = null;
      this.drawPads(true);
      this.teachButton.focus();
    });
    document.body.append(t.d);
    this.drawTeach();
    t.d.showModal();
    const first = t.grid.querySelector('button');
    if (first) first.focus();
    this.startPolling();
  }

  drawTeach() {
    const t = this.teach;
    if (!t) return;
    this.saveButton.disabled = !t.altered;
    const focusKey = document.activeElement && document.activeElement.dataset ? document.activeElement.dataset.slot : '';
    const tiles = TEACH_BUTTONS.filter((b) => !b.analog || t.mapping.analog).map((b) => {
      const tile = el('div', 'ctl-tile');
      tile.append(el('span', 'ctl-tile-name', b.name));
      const inputs = t.mapping.map[b.key] || [];
      for (const which of [0, 1]) {
        const input = inputs[which];
        const empty = !input;
        const slot = button('ctl-slot' + (empty ? ' empty' : ''), '', () => this.waitForButton(b, which));
        slot.dataset.slot = `${b.key}:${which}`;
        if (empty) slot.append(...(which ? [icon('plus', 13)] : []), el('span', '', which ? 'Add' : 'Not set'));
        else slot.append(el('span', '', inputName(input, b.kind)));
        slot.setAttribute('aria-label', which === 0 ? `${b.name}: ${empty ? 'not set' : inputName(input, b.kind)}`
          : `${b.name}, second button: ${empty ? 'none' : inputName(input, b.kind)}`);
        if (empty && which === 1) slot.title = 'Add a second button';
        // The second one only once there is a first
        slot.disabled = which === 1 && !inputs[0];
        tile.append(slot);
      }
      return tile;
    });
    t.grid.replaceChildren(...tiles);
    if (focusKey) {
      const again = t.grid.querySelector(`[data-slot="${focusKey}"]`);
      if (again) again.focus();
    }
  }

  /** Waits for the button of this controller that should do `entry`. */
  waitForButton(entry, which) {
    const t = this.teach;
    if (!t) return;
    const g = this.gamepadAt(t.index);
    this.wait = { mode: 'button', index: t.index, entry, which, before: g ? snapshot(g) : { buttons: [], axes: [] } };
    this.card.show('wait', which === 0 ? `Press the button for ${entry.name}` : `Press a second button for ${entry.name}`,
      `Press the button on your ${t.name || 'controller'} that should be ${entry.name}, or cancel.`);
    this.startPolling();
  }

  taken(input) {
    const t = this.teach;
    const w = this.wait;
    this.wait = null;
    this.settleUntil = performance.now() + SETTLE_MS;
    this.settlePad = w.index;
    this.card.close();
    if (!t) return;
    const list = (t.mapping.map[w.entry.key] || []).slice();
    if (w.which === 0 || !list.length) list[0] = input;
    else list[1] = input;
    t.mapping.map[w.entry.key] = list.slice(0, 2);
    t.altered = true;
    this.drawTeach();
    const slot = t.grid.querySelector(`[data-slot="${w.entry.key}:${Math.min(w.which, list.length - 1)}"]`);
    if (slot) slot.focus();
  }
}
