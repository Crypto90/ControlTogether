// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Companion (docs/companion.md), the desktop's CompanionPage.qml and CompanionAsk.qml: the switch, the code
// to scan, the question who may do what, and the devices let in. In the phone and tablet apps as a page of their
// Settings (companionsettings.html, settingsapp.js) and in the page's own settings (host.js there). It shows the state
// it is given and says what is pressed:
//
//   state     {on, problem, link, qr, asking: {peer, name, kind, number, another} | null, here, devices: [{id, name, kind, rights, here}]}
//             (mobile/core/include/ctcompanion.h)
//   say(m)    {do: 'on', on} {do: 'pairing', on} {do: 'allow', peer, rights} {do: 'rights', id, rights}
//             {do: 'rename', id, name} {do: 'forget', id}

import { button, el, select } from '../dom.js';
import { icon } from '../menu.js';
import { group, pill, row, toggle } from '../setparts.js';

/** Its words are the desktop app's. */
export const RIGHTS = ['Only look', 'Stream and chat', 'Everything'];
const MAY = [[3, 'Everything', 'As if you sat here'], [2, 'Stream and chat', 'Scenes, chat, alerts, queue'], [1, 'Only look', 'Chat and numbers']];
const STEPS = [['Scan the code', 'With the camera of the phone or tablet. No app is needed, it opens in the browser.'],
  ['Say what it may do', 'This app asks you, once for each device. You can change it below at any time.'],
  ['Put it on the home screen', 'Then it opens like an app, and connects by itself.']];
const PROBLEMS = {
  build: 'This version of the app was built without what the companion needs.',
  meet: 'The meeting point is switched off (Settings, Network & invites): the companion cannot find this app without it.',
  page: 'The address of the web page (Settings, Network & invites) is none a browser can open.',
};
const kindIcon = (kind) => (kind === 'phone' || kind === 'tablet' ? kind : 'monitor');
const kindWords = (kind) => (kind === 'phone' ? 'A phone' : kind === 'tablet' ? 'A tablet' : 'A computer');

/** The app's sentence, in a browser about the page. */
const inWords = (line, me) => (me === 'the app' ? line : line.replace('This app', 'This page').replace('the app', me));

/** What stands under the switch. */
export function hereWords(state, me = 'the app') {
  if (state.problem) return PROBLEMS[state.problem] || state.problem;
  if (state.here === 1) return 'One device is connected now.';
  if (state.here > 1) return `${state.here} devices are connected now.`;
  return inWords('Devices you let in once connect by themselves while the app is open.', me);
}

/** Somebody opened the companion with the code from this screen: may they, and what. The answer names whom it is for. */
export function askCard(asking, say, me = 'the app') {
  const answer = (rights) => say({ do: 'allow', peer: asking.peer, rights });
  const card = el('section', 'ask-card');
  const head = el('div', 'ask-head');
  const words = el('div', 'ask-words');
  words.append(el('b', '', `“${asking.name}” wants to be a companion${asking.another ? ' too' : ''}`),
    el('small', '', `${asking.another ? 'Another device. ' : ''}${kindWords(asking.kind)} opened the code from this screen. Does it show the number ${asking.number}? Then say what it may do.`));
  head.append(icon(kindIcon(asking.kind), 30), words, pill('danger', 'Not at all', '', () => answer(0)));
  const answers = el('div', 'ask-answers');
  // The fourth is the button on top; on a phone it stands here, with the others
  for (const [rights, title, line] of [...MAY, [0, 'Not at all', 'It stays out']]) {
    const b = button(`ask-answer${rights === 3 ? ' most' : rights ? '' : ' no'}`, '', () => answer(rights));
    // Joined in a browser, there is no stream of one's own (guestparts.js)
    b.append(el('b', '', title), el('small', '', rights === 2 && me !== 'the app' ? 'Chat, clips, overlays' : line));
    answers.append(b);
  }
  card.append(head, answers);
  card.setAttribute('role', 'alertdialog');
  card.setAttribute('aria-label', `${asking.name} wants to be a companion`);
  return card;
}

export class CompanionSettings {
  /**
   * @param {HTMLElement} root
   * @param {{say: function(object): void, copy: function(string): void, open?: function(string): void, openWords?: string, me?: string}} o
   *   open: another way than scanning, with openWords on its button; me: 'this page' in a browser, else 'the app'
   */
  constructor(root, o) {
    this.o = o;
    this.me = o.me || 'the app';
    this.state = { on: false, problem: '', link: '', qr: '', asking: null, here: 0, devices: [] };
    this.shown = false;
    this.pairs = false;
    /** Streamer mode: the code shows to whoever films the screen, so only after a press. */
    this.hidden = false;
    this.anyway = false;
    this.renaming = '';
    this.asked = '';

    this.onSwitch = toggle('Companion', false, (on) => this.o.say({ do: 'on', on }));
    this.first = row({ title: 'Companion', subtitle: hereWords(this.state, this.me), textMin: 180, switch: this.onSwitch });
    this.ask = el('div', 'ask-place');
    this.ask.setAttribute('aria-live', 'polite');

    this.code = el('div', 'pair-code');
    const steps = el('ol', 'pair-steps');
    for (const [head, line] of STEPS) {
      const li = el('li');
      li.append(el('b', '', head), el('small', '', inWords(line, this.me)));
      steps.append(li);
    }
    this.copyButton = pill('ghost', 'Copy the link', 'copy', () => {
      this.o.copy(this.state.link);
      this.copyButton.set('ghost', 'Copied', 'check');
      clearTimeout(this.copied);
      this.copied = setTimeout(() => this.copyButton.set('ghost', 'Copy the link', 'copy'), 1500);
    });
    const ways = el('div', 'pair-ways');
    ways.append(this.copyButton);
    if (o.open) {
      this.openButton = pill('ghost', o.openWords, 'external', () => this.o.open(this.state.link));
      ways.append(this.openButton);
    }
    const how = el('div', 'pair-how');
    how.append(steps, ways);
    const pair = el('div', 'pair');
    pair.append(this.code, how);
    this.connect = group('Connect a device', [pair]);

    this.list = el('div');
    this.devices = group('Your devices', [this.list]);
    const note = el('p', 'pair-note', 'Only devices you let in here get in, each with a key of its own. The connection is encrypted and goes straight from device to device. Stream keys and sign-ins never leave this device.');
    root.replaceChildren(group('', [this.first]), this.ask, this.connect, this.devices, note);
    this.draw();
  }

  /** The page is on the screen, or no more: the code lives only that long. */
  show(on) {
    this.shown = on;
    if (!on) this.anyway = false;
    this.draw();
  }

  /** Streamer mode is on in the app. */
  setHidden(on) {
    this.hidden = on;
    this.draw();
  }

  set(state) {
    this.state = Object.assign({}, this.state, state);
    this.draw();
  }

  draw() {
    const s = this.state;
    const waits = this.hidden && !this.anyway;
    this.onSwitch.checked = !!s.on;
    this.onSwitch.disabled = s.problem === 'build';
    this.first.setSubtitle(hereWords(s, this.me));
    this.connect.hidden = !s.on || !!s.problem;

    // The code only while somebody can see it here
    const wanted = this.shown && s.on && !s.problem && !waits;
    if (wanted !== this.pairs) {
      this.pairs = wanted;
      this.o.say({ do: 'pairing', on: wanted });
    }
    this.drawCode(waits);
    this.copyButton.disabled = !s.link;
    if (this.openButton) this.openButton.disabled = !s.link;

    const asked = s.asking && s.asking.name ? JSON.stringify(s.asking) : '';
    if (asked !== this.asked) {
      this.asked = asked;
      this.ask.replaceChildren(...(asked ? [askCard(s.asking, this.o.say, this.me)] : []));
      if (asked) this.ask.scrollIntoView({ block: 'nearest' });
    }
    this.drawDevices();
  }

  drawCode(waits) {
    const { link, qr } = this.state;
    const now = waits ? 'hidden' : link;
    if (this.code.dataset.now === now && this.code.childElementCount) return;
    this.code.dataset.now = now;
    this.code.classList.toggle('empty', !link || waits);
    if (waits) {
      this.code.replaceChildren(el('small', '', 'Hidden, as Streamer mode is on'), pill('ghost', 'Show the code', 'eye', () => {
        this.anyway = true;
        this.draw();
      }));
    } else if (link && qr) {
      const picture = el('img');
      picture.src = `data:image/svg+xml,${encodeURIComponent(qr)}`;
      picture.alt = 'QR code of the companion';
      this.code.replaceChildren(picture);
    } else {
      this.code.replaceChildren(el('small', '', ''));
    }
  }

  drawDevices() {
    const { devices } = this.state;
    this.devices.hidden = !devices.length;
    const now = JSON.stringify([devices, this.renaming]);
    // A name being written stays under the fingers
    if (now === this.drawnDevices) return;
    const typed = this.renaming && this.field && this.field.isConnected ? { value: this.field.value, focus: document.activeElement === this.field } : null;
    this.drawnDevices = now;
    this.field = null;
    this.list.replaceChildren(...devices.map((d) => this.device(d)));
    if (typed && this.field) {
      this.field.value = typed.value;
      if (typed.focus) this.field.focus();
    }
  }

  device(d) {
    const { say } = this.o;
    const small = (name, words, onClick) => {
      const b = button('icon-button', '', onClick);
      b.append(icon(name, 18));
      b.setAttribute('aria-label', words);
      b.title = words;
      return b;
    };
    const controls = [];
    if (this.renaming === d.id) {
      const field = el('input', 'device-name');
      field.type = 'text';
      field.maxLength = 40;
      field.value = d.name;
      field.setAttribute('aria-label', 'The device’s name');
      const done = (keep) => {
        this.renaming = '';
        if (keep && field.value.trim()) say({ do: 'rename', id: d.id, name: field.value.trim() });
        this.draw();
      };
      field.addEventListener('keydown', (e) => {
        if (e.key !== 'Enter' && e.key !== 'Escape') return;
        e.preventDefault();
        done(e.key === 'Enter');
      });
      this.field = field;
      controls.push(field, small('check', 'Keep this name', () => done(true)));
    } else {
      const sign = icon(kindIcon(d.kind), 20, d.here ? 'here' : '');
      const may = select('', RIGHTS.map((words, i) => [String(i + 1), words]), (value) => say({ do: 'rights', id: d.id, rights: Number(value) }));
      may.value = String(d.rights);
      may.setAttribute('aria-label', `What ${d.name} may do`);
      controls.push(sign, small('pencil', 'Give it another name', () => {
        this.renaming = d.id;
        this.draw();
        this.field.focus();
        this.field.select();
      }), may, small('trash', 'Forget this device', () => say({ do: 'forget', id: d.id })));
    }
    const r = row({ title: d.name, subtitle: d.here ? 'Connected now' : 'Connects by itself when it opens the companion', textMin: 180, controls });
    r.classList.add('device');
    return r;
  }
}
