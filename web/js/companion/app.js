// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion (docs/companion.md): a phone, a tablet or a second window beside the app that runs the game. This
// file connects, keeps the state the app sends, and shows one page of it; what a page looks like is in its own file.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { CompanionLink, parseLink } from './link.js';
import { KnownApps, Store, deviceOf } from './store.js';
import { big, reicon, rows, say, sure } from './parts.js';
import { live, streams } from './live.js';
import { chat, viewersChat } from './chat.js';
import { room } from './room.js';
import { clips, device, look, overlays, queue, sound } from './more.js';
import { buttons, play } from './play.js';

/** In the order of the rail; a phone's bar has the first few, the rest behind More. */
const PAGES = [live, play, chat, room, queue, overlays, look, clips, sound, device, buttons];
const BAR = ['live', 'play', 'chat', 'room', 'buttons'];
/** Whoever does not stream (yet) has Live last, and on a phone behind More. */
const inBar = (app, id) => BAR.includes(id) && (id !== 'live' || streams(app));
/** A press the app says nothing about for this long did not arrive. */
const ANSWER_MS = 8000;
const ROLES = ['', 'only look', 'stream and chat', 'everything'];

const REFUSED = {
  code: ['This code was used already', 'Every code works once, for ten minutes. Show a new one in the app under Settings › Companion and scan it.'],
  forgotten: ['This device is not known any more', 'It was removed at the app. Scan a new code there under Settings › Companion.'],
  denied: ['The app said no', 'Whoever sits at the app did not let this device in.'],
  full: ['No more devices', 'Six can be connected at once. Close the companion on another one.'],
  version: ['The app is older than this page', 'Update ControlTogether on the computer, then scan a new code.'],
  unsupported: ['This browser cannot do it', 'It has no direct connections (WebRTC). Try Chrome, Edge, Firefox or Safari.'],
};
const NOT_FOUND = ['The app was not found', 'Is ControlTogether open, and the companion on? Both devices need the internet, or the same Wi-Fi.'];

function storage() {
  try {
    localStorage.setItem('ct-companion-try', '1');
    localStorage.removeItem('ct-companion-try');
    return localStorage;
  } catch {
    const map = new Map(); // a private window that keeps nothing
    return { getItem: (k) => (map.has(k) ? map.get(k) : null), setItem: (k, v) => map.set(k, String(v)), removeItem: (k) => map.delete(k) };
  }
}

export class CompanionApp {
  constructor(root) {
    this.root = root;
    this.kept = storage();
    this.known = new KnownApps(this.kept);
    this.device = deviceOf(navigator);
    this.store = new Store((name) => this.changed(name));
    this.pages = new Map();
    this.page = '';
    this.picked = false; // by a press, not by itself
    this.playing = false;
    this.waiting = new Map();
    this.id = 0;
    this.link = null;
    this.dirty = false;
    this.build();
    setInterval(() => this.tick(), 500);
    document.addEventListener('visibilitychange', () => {
      if (document.visibilityState !== 'visible') return;
      this.awake();
      if (this.link) this.link.hurry();
    });
    window.addEventListener('hashchange', () => this.open());
    window.addEventListener('online', () => { if (this.link) this.link.hurry(); });
  }

  get(name) { return this.store.get(name); }
  age(name) { return this.store.age(name); }

  /** The app knows this press, and this device may. */
  can(what) {
    const app = this.get('app');
    return !!app && Array.isArray(app.can) && app.can.includes(what);
  }

  // ------------------------------------------------------------------ the connection

  /** By the link this page was opened with, else to the app of last time. */
  open() {
    const local = /^(localhost|127\.0\.0\.1|\[::1\])$/.test(location.hostname);
    const link = parseLink(location.hash, local);
    // The code is good for one device: out of the address, so that neither a bookmark nor a shared link has it
    if (location.hash) history.replaceState(null, '', location.pathname + location.search);
    if (link) {
      // Scanned again it comes in as the device it is; the code is for the case that the app does not know it any more,
      // and then only after a press here: a link of somebody else does not take the place of the app this device knows
      const kept = this.known.find(link.secret);
      this.connect(Object.assign({}, link, kept ? { id: kept.id, token: kept.token, app: kept.app } : {}));
    } else if (this.known.list.length) {
      this.connect(Object.assign(KnownApps.options(this.known.list[0]), { app: this.known.list[0].app }));
    } else {
      if (this.link) this.link.end();
      this.link = null;
      this.state = ['new', ''];
      this.changed('app');
    }
  }

  connect(to) {
    if (this.link) this.link.end();
    this.store.clear();
    this.to = to;
    const link = new CompanionLink(Object.assign({}, to, { name: this.device.name, kind: this.device.kind }), {
      state: (name, why) => {
        if (this.link !== link) return;
        this.state = [name, why || ''];
        if (name === 'refused' && why === 'forgotten') this.forget();
        if (name === 'open') this.awake();
        if (name !== 'open') this.fail('The connection was lost');
        this.changed('app');
      },
      welcome: ({ id, token }) => {
        this.store.clear(); // everything comes anew
        Object.assign(to, { id, token, code: '' });
        this.known.keep(to);
        this.sees = '';
      },
      message: (text) => this.message(text),
    });
    this.link = link;
    link.start();
  }

  forget() {
    const kept = this.known.find(this.to.secret);
    if (kept) this.known.forget(kept.key);
  }

  message(text) {
    let m;
    try {
      m = JSON.parse(text);
    } catch {
      return;
    }
    if (!m || typeof m !== 'object' || this.store.take(m)) return;
    if (m.t === 'done' && this.waiting.has(m.id)) {
      const done = this.waiting.get(m.id);
      this.waiting.delete(m.id);
      done(String(m.error || ''));
    }
  }

  fail(why) {
    for (const done of this.waiting.values()) done(why);
    this.waiting.clear();
  }

  /** A press: '' once the app did it, else why not (told here already). `ok` is said when it worked. */
  do(what, args = {}, ok = '') {
    const id = ++this.id;
    if (!this.link || !this.link.send({ t: 'do', id, what, with: args })) {
      this.toast('Not connected right now', true);
      return Promise.resolve('not connected');
    }
    return new Promise((resolve) => {
      const timer = setTimeout(() => {
        this.waiting.delete(id);
        finish('The app did not answer');
      }, ANSWER_MS);
      const finish = (error) => {
        clearTimeout(timer);
        if (error) this.toast(error, true);
        else if (ok) this.toast(ok);
        resolve(error);
      };
      this.waiting.set(id, finish);
    });
  }

  flipMic() {
    const s = this.get('session');
    return s && s.mic ? this.do('mic', { on: !s.mic.on }) : Promise.resolve('');
  }

  /** What is shown now: only for that the app makes pictures. */
  see() {
    const page = PAGES.find((p) => p.id === this.page);
    const sees = document.visibilityState === 'visible' && page && page.sees ? page.sees : [];
    const key = sees.join();
    if (key === this.sees || !this.link || !this.link.open) return;
    if (this.link.send({ t: 'see', parts: sees })) this.sees = key;
  }

  /** A tablet beside the game stays on. */
  async awake() {
    if (!navigator.wakeLock || !this.link || !this.link.open || document.visibilityState !== 'visible') return;
    try {
      if (!this.lock || this.lock.released) this.lock = await navigator.wakeLock.request('screen');
    } catch { /* low battery: it turns off as always */ }
  }

  // ------------------------------------------------------------------ the frame

  build() {
    this.shell = el('div', 'c-shell');
    const top = el('header', 'c-top');
    const logo = el('img', 'c-logo');
    logo.src = '../img/logo.svg';
    logo.alt = '';
    const words = el('div', 'c-title');
    this.title = el('h1', '', 'Companion');
    this.sub = el('p', 'c-soft');
    this.dot = el('i', 'c-dot');
    this.where = el('span');
    this.sub.append(this.dot, this.where);
    words.append(this.title, this.sub);
    this.places = el('span', 'c-places-now');
    this.mic = big('mic', 'Mic on', () => this.flipMic(), 'top');
    this.end = this.endButton('top');
    top.append(logo, words, this.places, this.mic, this.end);

    this.rail = el('nav', 'c-rail');
    this.rail.setAttribute('aria-label', 'Pages');
    this.body = el('div', 'c-body');
    this.beside = el('aside', 'c-beside');
    this.beside.setAttribute('aria-label', 'Chat');
    const besideHead = el('div', 'c-head');
    this.watching = el('span', 'c-soft');
    besideHead.append(el('h2', '', 'Chat'), this.watching);
    this.besideChat = viewersChat(this);
    this.beside.append(besideHead, this.besideChat.root);
    this.lost = el('div', 'c-lost');
    this.lost.setAttribute('role', 'status');
    this.shell.append(top, this.rail, this.body, this.beside, this.lost);

    this.gate = el('div', 'c-gate');
    this.toasts = el('div', 'c-toast');
    this.toasts.setAttribute('role', 'status');
    this.toasts.hidden = true;
    this.root.replaceChildren(this.shell, this.gate, this.toasts);
    this.state = ['new', ''];
  }

  /** Ends the session, or leaves it: on top where there is room, on a phone under More, away from the thumb. */
  endButton(cls, what = 'end', more = '') {
    const b = button(`c-button bad ${cls}`, '');
    const words = el('span', '', 'End session');
    b.append(words);
    const isGuest = () => (this.get('session') || {}).role === 'guest';
    sure(b, words, () => (isGuest() ? 'Really leave?' : 'Really end it?'),
      () => this.do(what, {}, isGuest() ? 'You have left' : 'The session has ended'));
    b.draw = () => {
      const s = this.get('session');
      b.hidden = !s || !this.can(what);
      const calm = more ? (isGuest() ? 'Leave' : 'End') + more : isGuest() ? 'Leave' : 'End session';
      if (words.textContent === b.calmWords) say(words, calm);
      b.calmWords = calm;
    };
    return b;
  }

  toast(text, bad = false) {
    clearTimeout(this.toastTimer);
    say(this.toasts, text);
    this.toasts.classList.toggle('bad', bad);
    this.toasts.hidden = false;
    this.toastTimer = setTimeout(() => { this.toasts.hidden = true; }, bad ? 5000 : 2400);
  }

  changed() {
    if (this.dirty) return;
    this.dirty = true;
    // Many parts come at once: drawn once. Not requestAnimationFrame: a window in the back has none
    setTimeout(() => {
      this.dirty = false;
      this.draw();
    }, 16);
  }

  show(id) {
    this.page = id;
    this.picked = true;
    this.draw();
    this.body.scrollTop = 0;
  }

  draw() {
    const app = this.get('app');
    const ready = !!app && (this.state[0] === 'open' || this.state[0] === 'lost' || this.state[0] === 'connecting');
    this.shell.hidden = !ready;
    this.gate.hidden = ready;
    if (!ready) {
      this.drawGate();
      return;
    }
    const kept = this.known.find(this.to.secret);
    if (kept && app.name && kept.app !== app.name) {
      kept.app = app.name;
      this.known.save();
    }
    this.lost.hidden = this.state[0] === 'open';
    say(this.lost, 'The connection was lost. It comes back by itself.');
    this.drawTop(app);

    const last = (p) => (p.id === 'live' && !streams(this) ? 1 : 0);
    const pages = PAGES.filter((p) => p.shown(this)).sort((a, b) => last(a) - last(b));
    // A session began: to its first page, unless somebody went to another one
    const playing = !!this.get('session');
    if (playing !== this.playing) {
      this.playing = playing;
      if (!this.picked) this.page = '';
    }
    if (!pages.some((p) => p.id === this.page) && this.page !== 'more') {
      this.page = pages.length ? pages[0].id : 'none';
      this.picked = false;
    }
    this.drawRail(pages);
    this.drawPage(pages);
    // On a wide screen the viewers' chat stays beside every page but its own
    this.beside.hidden = !this.get('chat') || this.page === 'chat';
    this.shell.classList.toggle('with-chat', !this.beside.hidden);
    if (!this.beside.hidden) this.besideChat.draw();
    this.see();
  }

  drawTop(app) {
    const s = this.get('session');
    const l = this.get('live');
    say(this.title, (s && (s.title || s.game)) || app.name || 'Companion');
    this.dot.className = `c-dot ${this.state[0] === 'open' ? 'on' : ''}`;
    say(this.where, s ? app.name || '' : 'Nothing runs right now');
    const at = l && l.on ? (l.places || []).filter((p) => p.state === 'live').length : 0;
    say(this.places, l && l.on ? (at === 1 ? 'Live in 1 place' : `Live in ${at} places`) : '');
    this.places.hidden = !l || !l.on;
    const watching = l && l.on && typeof l.viewers === 'number' ? `${l.viewers} watching` : '';
    say(this.watching, watching);
    this.mic.hidden = !s || !s.mic || !this.can('mic');
    if (!this.mic.hidden) {
      const words = s.mic.on ? 'Mic on' : 'Mic off';
      say(this.mic.words, words);
      this.mic.setAttribute('aria-label', words);
      reicon(this.mic, s.mic.on ? 'mic' : 'mic-off');
      this.mic.classList.toggle('off', !s.mic.on);
    }
    this.end.draw();
  }

  drawRail(pages) {
    const more = { id: 'more', name: 'More', icon: 'more', bar: true };
    const list = pages.concat(more);
    rows(this.rail, list, (p) => p.id, (p) => {
      const b = button('c-tabbed', '', () => this.show(p.id));
      const name = el('span', p.short ? 'full' : '', p.name);
      const short = el('span', 'short', p.short || '');
      const count = el('em', 'c-count');
      b.append(icon(p.icon, 24), name, ...(p.short ? [short] : []), count);
      return { root: b, name, count };
    }, (row, p) => {
      row.root.classList.toggle('bar', p.bar === true || inBar(this, p.id));
      row.root.classList.toggle('only-bar', p.bar === true);
      const here = this.page === p.id || (p.id === 'more' && !inBar(this, this.page));
      row.root.setAttribute('aria-current', here ? 'page' : 'false');
      const n = p.count ? p.count(this) : 0;
      row.count.hidden = !n;
      say(row.count, n > 99 ? '99' : String(n));
    });
  }

  drawPage(pages) {
    let page = this.pages.get(this.page);
    if (!page) {
      const what = PAGES.find((p) => p.id === this.page);
      page = what ? what.make(this) : this.page === 'more' ? this.morePage() : this.nonePage();
      this.pages.set(this.page, page);
    }
    if (this.body.firstElementChild !== page.root) this.body.replaceChildren(page.root);
    page.draw(pages);
  }

  /** A phone's More: the pages that have no place in its bar, and this device itself. */
  morePage() {
    const root = el('div', 'c-page');
    const list = el('div', 'c-more');
    const me = el('p', 'c-soft');
    const away = button('c-button', '');
    const words = el('span', '', 'Forget this app');
    away.append(words);
    sure(away, words, 'Forget it now?', () => {
      this.forget();
      this.link.end();
      this.store.clear();
      this.state = ['new', ''];
      this.changed();
    });
    const end = this.endButton('tall-text');
    const sleep = this.endButton('tall-text', 'end-sleep', ' and put the console into rest mode');
    root.append(list, end, sleep, me, away);
    return {
      root,
      draw: (pages) => {
        rows(list, pages.filter((p) => !inBar(this, p.id)), (p) => p.id, (p) => {
          const b = button('c-card c-go', '', () => this.show(p.id));
          b.append(icon(p.icon, 24), el('b', '', p.name));
          return { root: b };
        }, () => {});
        end.draw();
        sleep.draw();
        say(me, `This ${this.device.kind === 'computer' ? 'window' : this.device.kind} may: ${ROLES[this.get('app').rights] || ROLES[1]}. ${this.get('app').page ? 'The page you play in changes that under Companion.' : 'The app under Settings › Companion changes that.'}`);
      },
    };
  }

  nonePage() {
    const root = el('div', 'c-page c-nothing');
    root.append(icon('gamepad', 40), el('h2', '', 'Nothing runs right now'), el('p', 'c-soft', this.get('app').page ? 'Join a friend in the page you play in. This one follows by itself.' : 'Start a game in the app, or join a friend. This page follows by itself.'));
    return { root, draw() {} };
  }

  // ------------------------------------------------------------------ before it is connected

  drawGate() {
    const [state, why] = this.state;
    const name = (this.to && this.to.app) || 'the app';
    const key = `${state}:${why}:${name}`;
    if (this.gateKey === key) return;
    this.gateKey = key;
    const card = el('div', 'c-gate-card');
    const logo = el('img');
    logo.src = '../img/logo.svg';
    logo.alt = '';
    logo.width = 72;
    logo.height = 72;
    card.append(logo);
    const words = (title, text) => card.append(el('h1', '', title), el('p', 'c-soft', text));
    if (state === 'new') {
      words('Your companion', 'This phone, tablet or window as a control panel beside the game: scenes, chat, players and clips.');
      const steps = el('ol', 'c-steps');
      for (const step of ['Open ControlTogether on the device you play on.', 'Go to Settings › Companion. In a browser it is the button Companion.', 'Scan the code there with this device’s camera.']) steps.append(el('li', '', step));
      card.append(steps);
    } else if (state === 'waiting') {
      words('Say yes at the app', `ControlTogether asks there whether this ${this.device.kind === 'computer' ? 'window' : this.device.kind} may come in, and names this number:`);
      card.append(el('b', 'c-number', why), el('i', 'c-wait'));
    } else if (state === 'unknown') {
      const code = !!this.to.code;
      const [title, text] = why === 'version' ? REFUSED.version : ['This device is not known there',
        `Was it removed at the app? Then ${code ? 'connect it as a new device' : 'scan a new code there under Settings › Companion'}. If not, this goes on by itself.`];
      words(title, text);
      if (code) card.append(button('c-button go', 'Connect as a new device', () => this.link.anew()));
      card.append(button('c-button', 'Forget this app', () => {
        this.forget();
        this.open(); // to the next one it knows
      }));
    } else if (state === 'refused') {
      const [title, text] = REFUSED[why] || NOT_FOUND;
      words(title, text);
      if (!REFUSED[why] || why === 'full') card.append(button('c-button go', 'Try again', () => this.connect(this.to)));
    } else {
      words(`Connecting to ${name}`, state === 'lost' ? 'It is not reachable right now. This goes on by itself.' : 'A moment.');
      card.append(el('i', 'c-wait'));
    }
    this.gate.replaceChildren(card);
  }

  tick() {
    if (this.shell.hidden) return;
    const page = this.pages.get(this.page);
    if (page && page.tick) page.tick();
  }
}

const root = typeof document !== 'undefined' && document.getElementById('companion');
if (root) {
  const app = new CompanionApp(root);
  app.open();
  app.draw();
}
