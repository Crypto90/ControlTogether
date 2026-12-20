// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// General: the parts of the app's settings page of that name (gui/src/qml/settings/GeneralPage.qml)
// that a browser has, with the same groups, rows and words: notifications, what happens when a
// session ends (closing the stream, reconnecting by itself) and the stream menu on the
// controller. Starting with the computer, the tray and the Steam Deck are the app's alone, so the
// app's first group ("Start, tray and notifications") is only "Notifications" here.

import { el } from './dom.js';
import { group, pill, row, segmented, slider, toggle } from './setparts.js';
import { MENU_CAPS } from './controllers.js';
import { buttonSelects, capsFor } from './controllersdialog.js';
import { STATS_ITEMS } from './statsline.js';
import { CLIP_LENGTHS } from './clip/core.js';
import { CLIP_KEY_USUAL, keyOf, keyText, keyUse } from './clip/key.js';

const MAC = /Mac|iPhone|iPad/.test((typeof navigator !== 'undefined' && (navigator.platform || navigator.userAgent)) || '');

/**
 * The line under "Notifications": the app's words, or what keeps them from this browser.
 * @param {{can: string, shows: boolean, denied: boolean, on: boolean, problem: string}} n
 *   can: notifications for a closed page ("ok", "home" or "none", js/friends/push.js support());
 *   shows: this browser shows notifications at all
 */
export function notificationsLine(n) {
  if (n.problem) return n.problem;
  if (n.can === 'home' && !n.on) return 'On an iPhone or iPad, add this page to your home screen first: Share, then Add to Home Screen (iOS 16.4 or later).';
  if (!n.shows) return 'This browser shows no notifications from pages.';
  if (n.denied && !n.on) return 'Notifications are blocked for this page. They can be allowed in the browser\'s settings for the site.';
  const line = 'Friend requests, new messages and friends who start hosting. Never while you are Busy; while you play, only on the game picture.';
  return n.can === 'ok' ? line : `${line} This browser shows them only while the page is open.`;
}

/** The line under "Clips": the app's words, and how long a page keeps them. */
export function clipsLine(withKey = true) {
  return `Keeps the last moments in memory while you play. Save clip in the stream menu, ${withKey ? 'the key below, ' : ''}or Create held and R3 make a clip of them. `
    + 'Nothing leaves this device, and your clips are kept until you close this page.';
}

/** The line under "Clip key". A page hears no key while another program is in front; the app for computers can. */
export function clipKeyLine(key) {
  if (!key) return 'None: the stream menu, or Create held and R3.';
  return key === CLIP_KEY_USUAL ? 'While you play, with this page in front. A key of your own can be one that a button of a Stream Deck presses.'
    : 'While you play, with this page in front: a button of a Stream Deck can press it too.';
}

export class GeneralDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body where everything but the title and "Close" goes
   * @param {object} h
   * @param {() => {closing: 'ask'|'on', reconnect: boolean, menuOn: boolean, menuButtons: number[], notifyWords: boolean}} h.prefs
   * @param {(name: string, value: any) => void} h.onPref one of those changed
   * @param {() => {on: boolean, working: boolean, can: string, shows: boolean, denied: boolean, problem: string}} h.notifications
   *   where notifications stand (the friends panel keeps them: js/friends/panel.js)
   * @param {(on: boolean) => Promise<void>} h.onNotifications switches them on or off
   * @param {() => string} [h.clipsProblem] why this browser has no clips, or ''
   * @param {number} [h.longestClip] in seconds: a phone has less memory to give
   * @param {boolean} [h.keys] there is a keyboard to choose a key on
   */
  constructor(dialog, body, h) {
    this.dialog = dialog;
    this.body = body;
    this.h = h;
    this.changingCombination = false;
    this.build();
  }

  show() {
    this.refresh();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
  }

  build() {
    const prefs = this.h.prefs();

    // ---- notifications (the app's "Start, tray and notifications")
    this.notifySwitch = toggle('Notifications', false, async (on) => {
      // What it is comes from the browser's answer
      this.notifySwitch.checked = !on;
      await this.h.onNotifications(on);
      this.refresh();
    });
    this.notifyRow = row({ title: 'Notifications', subtitle: ' ', switch: this.notifySwitch });
    this.wordsSwitch = toggle('Show the words in notifications', prefs.notifyWords, (on) => this.h.onPref('notifyWords', on));
    this.wordsRow = row({
      title: 'Show the words in notifications',
      subtitle: 'Off, a notification says who wrote, not what. On, anyone who sees your screen can read it.',
      sub: true,
      switch: this.wordsSwitch,
    });
    const notify = group('Notifications', [this.notifyRow, this.wordsRow]);

    // ---- when a session ends
    this.closingSeg = segmented('Closing the stream', ['Ask me', 'Leave it on'], prefs.closing === 'on' ? 1 : 0,
      (index) => {
        this.h.onPref('closing', index === 1 ? 'on' : 'ask');
        this.refresh();
      });
    const closing = row({
      title: 'Closing the stream',
      // A guest is never asked to put a friend's console to sleep unless the host lets guests decide it
      subtitle: 'What happens to the console when you leave. It is your friend\'s: you are only asked where the host lets guests decide that.',
      controls: [this.closingSeg],
    });
    this.reconnectSwitch = toggle('Reconnect by itself', prefs.reconnect, (on) => this.h.onPref('reconnect', on));
    const reconnect = row({
      title: 'Reconnect by itself',
      subtitle: 'Gets a lost connection back without asking: as a guest, to the host.',
      switch: this.reconnectSwitch,
    });
    const ends = group('When a session ends', [closing, reconnect]);

    // ---- while streaming
    this.clipsSwitch = toggle('Clips', prefs.clips, (on) => this.h.onPref('clips', on));
    this.clipsRow = row({ title: 'Clips', subtitle: ' ', switch: this.clipsSwitch });
    this.clipLengths = CLIP_LENGTHS.filter((s) => s <= (this.h.longestClip || Infinity));
    this.lengthSeg = segmented('Clip length', this.clipLengths.map((s) => (s < 60 ? `${s} s` : `${s / 60} min`)), this.clipLengths.indexOf(prefs.clipSeconds),
      (index) => {
        this.h.onPref('clipSeconds', this.clipLengths[index]);
        this.refresh();
      });
    this.lengthRow = row({
      title: 'Clip length',
      subtitle: 'How far back a clip reaches. A minute takes about 110 MB of memory while you play, at a PS5’s best quality twice that.',
      sub: true,
      controls: [this.lengthSeg],
    });
    this.clipKeyButton = pill('ghost', ' ', '', () => {
      this.waitingForKey = !this.waitingForKey;
      this.keyHint = 'Press it now, on the keyboard or a Stream Deck. Escape keeps the one you have, Delete leaves none.';
      this.refresh();
    });
    this.clipKeyButton.addEventListener('keydown', (e) => this.keyPressed(e));
    this.clipKeyButton.addEventListener('blur', () => {
      if (!this.waitingForKey) return;
      this.waitingForKey = false;
      this.refresh();
    });
    this.clipKeyRow = row({ title: 'Clip key', subtitle: ' ', sub: true, controls: [this.clipKeyButton] });
    this.clipKeyRow.hidden = this.h.keys === false;
    this.menuCaps = el('span', 'ctl-caps-slot');
    this.menuChange = pill('ghost', 'Change…', '', () => {
      this.changingCombination = !this.changingCombination;
      this.refresh();
    });
    this.menuSwitch = toggle('Stream menu on the controller', prefs.menuOn, (on) => {
      this.h.onPref('menuOn', on);
      this.refresh();
    });
    const menu = row({
      title: 'Stream menu on the controller',
      subtitle: MAC ? 'Hold these buttons together. On the keyboard it is always ⌘O.'
        : 'Hold these buttons together. On the keyboard it is always Ctrl+O.',
      controls: [this.menuCaps, this.menuChange, this.menuSwitch],
    });
    this.menuSelects = buttonSelects(prefs.menuButtons, (list) => {
      this.h.onPref('menuButtons', list);
      this.refresh();
    });
    this.menuButtonsRow = row({ title: 'Buttons', subtitle: 'Up to four, held together.', sub: true, textMin: 120, controls: [this.menuSelects] });
    const streaming = group('While streaming', [this.clipsRow, this.lengthRow, this.clipKeyRow, menu, this.menuButtonsRow]);

    // ---- Weak connection (the app's Settings › Sound & Wi-Fi): its warning and the stream statistics, the
    // same rows and words; what the app tells its own console (the loss, a fresh picture) is not a guest's
    this.weakSlider = slider('Warn about weak Wi-Fi', {
      min: 0, max: 100, step: 1, value: prefs.weakWifi, width: 190, valueWidth: 48, format: (v) => `${Math.round(v)} %`,
    }, (v) => this.h.onPref('weakWifi', Math.round(v)));
    const weak = row({
      title: 'Warn about weak Wi-Fi',
      subtitle: 'When more than this share of packets gets lost and the picture suffers from it.',
      textMin: 180,
      controls: [this.weakSlider],
    });
    this.statsSeg = segmented('Stream statistics while playing', ['Off', 'Compact', 'Detailed'], prefs.statsLevel || 0,
      (index) => {
        this.h.onPref('statsLevel', index);
        this.refresh();
      });
    this.statsRow = row({ title: 'Stream statistics while playing', subtitle: ' ', controls: [this.statsSeg] });
    this.cornerSeg = segmented('Where they stand', ['Top left', 'Top right', 'Bottom left', 'Bottom right'], prefs.statsCorner,
      (index) => {
        this.h.onPref('statsCorner', index);
        this.refresh();
      });
    this.cornerRow = row({ title: 'Where they stand', subtitle: 'The corner of the picture for the line or the card.', sub: true, controls: [this.cornerSeg] });
    this.itemRows = STATS_ITEMS.map((item) => {
      const t = toggle(item.title, (prefs.statsItems & item.bit) !== 0, (on) => {
        const now = this.h.prefs().statsItems;
        this.h.onPref('statsItems', on ? (now | item.bit) : (now & ~item.bit));
      });
      const r = row({ title: item.title, subtitle: item.text, sub: true, switch: t });
      r.toggle_ = t;
      r.bit_ = item.bit;
      return r;
    });
    const stats = group('Weak connection', [weak, this.statsRow, this.cornerRow, ...this.itemRows]);

    this.body.replaceChildren(notify, ends, streaming, stats);
    this.refresh();
  }

  /** A key while the button of "Clip key" waits for one (KeyButton.qml). */
  keyPressed(e) {
    if (!this.waitingForKey) return;
    e.preventDefault();
    e.stopPropagation();
    // A modifier alone: wait for the rest
    if (['Control', 'Shift', 'Alt', 'Meta'].includes(e.key)) return;
    if (e.key === 'Escape' || e.key === 'Delete' || e.key === 'Backspace') {
      this.waitingForKey = false;
      if (e.key !== 'Escape') this.h.onPref('clipKey', '');
    } else {
      const key = keyOf(e);
      const use = key && keyUse(key);
      if (!key) this.keyHint = 'That one cannot be it: Ctrl, Alt or ⌘ with a letter or a digit, or F1 to F24.';
      else if (use) this.keyHint = `${keyText(key)} is for ${use} already. Press another one.`;
      else {
        this.waitingForKey = false;
        this.h.onPref('clipKey', key);
      }
    }
    this.refresh();
  }

  refresh() {
    const prefs = this.h.prefs();
    const n = this.h.notifications();
    this.notifySwitch.checked = n.on;
    this.notifySwitch.disabled = n.working || !n.shows;
    this.notifyRow.setSubtitle(notificationsLine(n));
    this.wordsSwitch.checked = !!prefs.notifyWords;
    this.wordsRow.setEnabled(n.on);
    this.closingSeg.set(prefs.closing === 'on' ? 1 : 0);
    this.reconnectSwitch.checked = !!prefs.reconnect;
    // Where the browser cannot make a video of a clip, the line says so
    const cannot = this.h.clipsProblem ? this.h.clipsProblem() : '';
    this.clipsSwitch.checked = !cannot && !!prefs.clips;
    this.clipsSwitch.disabled = !!cannot;
    this.clipsRow.setSubtitle(cannot || clipsLine(this.h.keys !== false));
    this.lengthRow.setEnabled(this.clipsSwitch.checked);
    this.lengthSeg.set(this.clipLengths.indexOf(prefs.clipSeconds));
    this.clipKeyRow.setEnabled(this.clipsSwitch.checked);
    this.clipKeyRow.setSubtitle(this.waitingForKey ? this.keyHint : clipKeyLine(prefs.clipKey));
    this.clipKeyButton.set('ghost', this.waitingForKey ? 'Press the key…' : keyText(prefs.clipKey) || 'None', '');
    this.clipKeyButton.setAttribute('aria-label', `Key to save a clip: ${keyText(prefs.clipKey) || 'none'}`);
    this.menuSwitch.checked = !!prefs.menuOn;
    this.menuCaps.replaceChildren(capsFor(prefs.menuButtons, MENU_CAPS));
    this.menuCaps.hidden = !prefs.menuOn;
    this.menuChange.hidden = !prefs.menuOn;
    this.menuChange.set('ghost', this.changingCombination ? 'Done' : 'Change…', '');
    this.menuButtonsRow.hidden = !(this.changingCombination && prefs.menuOn);
    this.menuSelects.set(prefs.menuButtons);
    if (this.weakSlider) this.weakSlider.set(prefs.weakWifi);
    if (this.statsSeg) {
      const level = prefs.statsLevel || 0;
      this.statsSeg.set(level);
      this.statsRow.setSubtitle(level === 1 ? 'One small line of what you choose below.'
        : level === 2 ? 'Every number on a card.' : 'The stats button in the stream menu steps through these too.');
      this.cornerSeg.set(prefs.statsCorner);
      this.cornerRow.hidden = level === 0;
      for (const r of this.itemRows) {
        r.toggle_.checked = (prefs.statsItems & r.bit_) !== 0;
        r.hidden = level !== 1;
      }
    }
  }
}
