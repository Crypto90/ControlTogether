// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A viewer's place in a streamer's viewer queue (docs/viewer-queue.md), on the page: gets in line on the
// queue server (server/queue/psrpt_queue.php), asks for its place every few seconds, says when to play a
// sound (next, and our turn), and hands over the invite and the one-time ticket when it is our turn. The
// place is kept for the tab (sessionStorage), so that reloading the page keeps it, and so is the way in
// while our turn lasts. No DOM here: app.js draws the card, test/web/queue.test.mjs checks it with a
// stand-in server.

import { DEFAULT_QUEUE_URL } from './servers.js';

/** A viewer's states that end its waiting: the card says why, and nothing more is asked. */
export const OVER = ['missed', 'done', 'removed', 'gone', 'closed', 'full'];

/** "#q=<16 hex>" in a page's address: a streamer's queue without a room link. '' for none. */
export function queueInHash(hash) {
  const m = /(?:^#|[#&])q=([0-9a-f]{16})(?:&|$)/.exec(hash || '');
  return m ? m[1] : '';
}

/** Which sound a change of state asks for: 'soon' when we are next, 'now' when it is our turn, else ''. */
export function soundFor(before, now) {
  if (now === before) return '';
  if (now === 'called') return 'now';
  if (now === 'next' && before !== 'called' && before !== 'playing') return 'soon';
  return '';
}

/** "mch" with "-" for not: microphone, webcam, chat while playing. */
export function readRights(word) {
  const r = typeof word === 'string' ? word : '';
  return { microphone: r[0] === 'm', camera: r[1] === 'c', chat: r[2] === 'h' };
}

function hex(bytes) {
  return Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
}

export class QueueWait {
  /**
   * @param {{queue: string, name: string, kind?: string, url?: string, fetcher?: Function, storage?: Storage,
   *   random?: (n: number) => Uint8Array, setTimer?: Function, clearTimer?: Function}} o
   * @param {{onChange?: Function, onCalled?: Function, onSound?: Function}} on
   *   onCalled(invite, ticket) returns false where our turn cannot be taken yet
   */
  constructor(o, on = {}) {
    this.queue = o.queue;
    this.name = (o.name || '').trim().slice(0, 32);
    this.kind = o.kind || 'browser';
    this.url = o.url || DEFAULT_QUEUE_URL;
    this.fetcher = o.fetcher || ((...a) => fetch(...a));
    this.storage = o.storage || null;
    this.random = o.random || ((n) => crypto.getRandomValues(new Uint8Array(n)));
    this.setTimer = o.setTimer || ((f, ms) => setTimeout(f, ms));
    this.clearTimer = o.clearTimer || ((t) => clearTimeout(t));
    this.on = on;
    this.ready = false;
    this.state = { state: 'joining' };
    this.timer = null;
    this.stopped = false;
    /** The queue has taken our join: before that there is no place to ask for. */
    this.inLine = false;
    this.called = '';
    /** What the queue called us with, {invite, ticket}, or null: leads back in until the turn is over, also after a reload. */
    this.turn = null;
    /** New codes asked for: an answer to what was asked before one says nothing any more. */
    this.codes = 0;
    // Our place, kept for the tab: a reload keeps it
    this.storageKey = `psrpt.queue.${this.queue}`;
    let kept = null;
    try {
      kept = JSON.parse(this.storage ? this.storage.getItem(this.storageKey) || 'null' : 'null');
    } catch (e) {
      kept = null;
    }
    if (kept && /^[0-9a-f]{16}$/.test(kept.entry || '') && /^[0-9a-f]{32}$/.test(kept.token || '')) {
      this.entry = kept.entry;
      this.token = kept.token;
      if (typeof kept.invite === 'string' && typeof kept.ticket === 'string') this.turn = { invite: kept.invite, ticket: kept.ticket };
    } else {
      this.entry = hex(this.random(8));
      this.token = hex(this.random(16));
      this.keep();
    }
  }

  keep() {
    try {
      if (this.storage) this.storage.setItem(this.storageKey, JSON.stringify({ entry: this.entry, token: this.token, ...this.turn }));
    } catch (e) {
      // A private window without storage: the place lasts as long as the page
    }
  }

  async post(action, extra = {}) {
    const body = new URLSearchParams({ v: '1', action, queue: this.queue, entry: this.entry, token: this.token, ...extra });
    const r = await this.fetcher(this.url, { method: 'POST', body, cache: 'no-store', credentials: 'omit',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
    return r.json();
  }

  change(next) {
    const before = this.state.state;
    this.state = next;
    const sound = soundFor(before, next.state);
    if (sound && this.on.onSound) this.on.onSound(sound);
    if (this.on.onChange) this.on.onChange(this.state);
  }

  /** Gets in line (again: the same place), then asks for it until the waiting is over. */
  async start(ready = false) {
    this.ready = !!ready;
    let a;
    try {
      a = await this.post('join', { name: this.name, kind: this.kind, ready: this.ready ? '1' : '0' });
    } catch (e) {
      this.change({ ...this.state, error: 'The queue cannot be reached right now. Trying again…' });
      this.schedule(5000);
      return;
    }
    if (this.stopped) return;
    if (!a || a.ok !== true) {
      this.over(a);
      return;
    }
    this.inLine = true;
    this.change({ ...this.state, state: 'wait', code: a.code, error: '' });
    await this.poll();
  }

  setReady(ready) {
    this.ready = !!ready;
  }

  /** Asks again in `ms`: for our place, or for one while the queue has not taken our join (not reached, or too many tries). */
  schedule(ms) {
    if (this.stopped) return;
    if (this.timer !== null) this.clearTimer(this.timer);
    this.timer = this.setTimer(() => {
      this.timer = null;
      return this.inLine ? this.poll() : this.start(this.ready);
    }, ms);
  }

  over(a) {
    const code = a && typeof a.code === 'string' ? a.code : 'gone';
    if (code === 'rate_limited') {
      this.change({ ...this.state, error: 'Too many tries from here: once more in a minute.' });
      this.schedule(60000);
      return;
    }
    this.stopped = true;
    this.forget();
    this.change({ ...this.state, state: code === 'out' ? 'removed' : code, error: a && typeof a.error === 'string' ? a.error : '' });
  }

  /**
   * The name from the chat on our place is not ours: a new code to type, and the place stays (state.newCode says
   * whether the queue server and the streamer's app can).
   */
  async askNewCode() {
    if (this.stopped || !this.state.newCode) return;
    this.codes++;
    this.change({ ...this.state, newCode: false });
    let a;
    try {
      a = await this.post('code');
    } catch (e) {
      a = null;
    }
    if (this.stopped) return;
    if (a && a.ok === true && typeof a.code === 'string') {
      this.change({ ...this.state, code: a.code, twitch: false, name: this.name, error: '' });
    }
    this.schedule(3000);
  }

  async poll() {
    if (this.stopped) return;
    const codes = this.codes;
    let a;
    try {
      a = await this.post('poll', { ready: this.ready ? '1' : '0' });
    } catch (e) {
      if (codes !== this.codes) return;
      this.change({ ...this.state, error: 'The queue cannot be reached right now. Trying again…' });
      this.schedule(5000);
      return;
    }
    if (this.stopped || codes !== this.codes) return; // askNewCode() asks again
    if (!a || a.ok !== true) {
      // Not in line any more while we have been called or played: the turn is over
      if (a && a.code === 'out' && (this.state.state === 'playing' || this.state.state === 'called')) {
        this.over({ code: 'done' });
        return;
      }
      this.over(a);
      return;
    }
    const you = a.you || {};
    const about = a.queue || {};
    const line = a.line || {};
    const now = typeof you.state === 'string' ? you.state : 'wait';
    const next = {
      state: now,
      code: typeof you.code === 'string' ? you.code : this.state.code,
      place: Number.isInteger(you.place) ? you.place : 0,
      name: typeof you.name === 'string' ? you.name : this.name,
      twitch: !!you.twitch,
      newCode: !!you.new_code,
      rights: readRights(you.rights),
      host: typeof about.host === 'string' ? about.host : '',
      title: typeof about.title === 'string' ? about.title : '',
      channel: typeof about.twitch === 'string' ? about.twitch : '',
      seats: Number.isInteger(about.seats) ? about.seats : 1,
      round: Number.isInteger(about.round) ? about.round : 0,
      endsMs: Number.isInteger(about.ends) ? about.ends : 0,
      count: Number.isInteger(about.count) ? about.count : 0,
      onlyTwitch: !!about.only_twitch,
      // The streamer's app reads "!join CODE" in its chat (older ones did not say: they do)
      chat: about.chat !== false,
      playing: Array.isArray(line.playing) ? line.playing.filter((n) => typeof n === 'string') : [],
      next: Array.isArray(line.next) ? line.next.filter((n) => typeof n === 'string') : [],
      error: '',
    };
    this.change(next);
    if (OVER.includes(now)) {
      this.stopped = true;
      this.forget();
      return;
    }
    if (now === 'called' && typeof you.ticket === 'string' && typeof you.invite === 'string' && you.ticket !== this.called) {
      this.turn = { invite: you.invite, ticket: you.ticket };
      this.keep();
      // Not taken yet (another room is being joined): said again with the next answer
      if (!this.on.onCalled || this.on.onCalled(you.invite, you.ticket) !== false) this.called = you.ticket;
    }
    const poll = Math.min(15000, Math.max(1000, Number(a.poll) || 3000));
    this.schedule(now === 'next' || now === 'called' ? Math.min(poll, 2000) : poll);
  }

  forget() {
    try {
      if (this.storage) this.storage.removeItem(this.storageKey);
    } catch (e) {
      // nothing kept
    }
  }

  /** Leaves the line. */
  async leave() {
    this.stopped = true;
    if (this.timer !== null) this.clearTimer(this.timer);
    this.timer = null;
    this.forget();
    try {
      await this.post('leave');
    } catch (e) {
      // The place goes by itself a minute later
    }
  }
}
