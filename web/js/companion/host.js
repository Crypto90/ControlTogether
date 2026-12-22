// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This page as what a companion shows (docs/companion.md): the devices let in and what each may do, the QR code, the
// question who may do what, and what changed since a device heard last. The apps' CompanionHost
// (gui/src/companionhost.cpp, mobile/core/src/ctcompanion.cpp) for a guest in a browser; what the page says and does is
// guestparts.js and app.js.

import { base64UrlDecode, base64UrlEncode, hex } from '../bytes.js';
import { CODE_MS, CompanionRoom, companionLink } from './hostroom.js';
import { qrSvg } from './qr.js';

export const LOOK = 1;
export const STREAM = 2;
export const EVERYTHING = 3;

/** Pictures wait while this much is on its way, so that a press's answer never waits behind them. */
const PICTURES_WAIT_AT = 96 * 1024;
const PARTS_WAIT_AT = 1024 * 1024;
/** How far a clock may be off before it is told anew. */
const CLOCK_OFF_MS = 1500;
/** The clocks in a part: how many of its units pass in a second. */
const CLOCKS = { seconds: 1, leftSeconds: -1, roundLeft: -1000 };
/** A code is replaced this long before it ends. */
const RENEW_MS = CODE_MS - 30000;
/** So long the room stays open after a last "no", for it to arrive. */
const LAST_WORD_MS = 1500;
/** The next question comes where the one before stood: a second click meant for that one is no answer to this one. */
const NEXT_MS = 700;
/** So long after an answer the next question says that it is about another device. */
const ANOTHER_MS = 120000;

/** What "Stream and chat" may do; an action nobody put here needs all rights (CompanionHost::Needs). */
const STREAMS = ['scene', 'countdown', 'place', 'live-start', 'live-stop', 'chat-big', 'chat-hide', 'chat-send',
  'chat-test', 'alert-skip', 'alert-pause', 'alert-clear', 'alert-test', 'overlay', 'display', 'look', 'clip', 'say', 'round-over',
  'queue-on', 'queue-set', 'queue-keep', 'queue-remove'];

export function needs(what) {
  return STREAMS.includes(what) ? STREAM : EVERYTHING;
}

const isObject = (v) => !!v && typeof v === 'object' && !Array.isArray(v);
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

/** Whether a part is to be sent again: something in it is another than `ms` ago, and it is not just a clock that went on. */
export function partNew(sent, now, ms) {
  if (sent === now || same(sent, now)) return false;
  if (!isObject(sent) || !isObject(now) || Object.keys(sent).length !== Object.keys(now).length) return true;
  for (const [key, b] of Object.entries(now)) {
    if (!(key in sent)) return true;
    const a = sent[key];
    if (same(a, b)) continue;
    const speed = typeof a === 'number' && typeof b === 'number' && !now.paused ? CLOCKS[key] || 0 : 0;
    if (speed) {
      if (Math.abs(Math.max(0, a + (speed * ms) / 1000) - b) <= (CLOCK_OFF_MS * Math.abs(speed)) / 1000) continue;
      return true;
    }
    if (partNew(a, b, ms)) return true;
  }
  return false;
}

/** What was kept for the next visit: {room: Uint8Array, own, devices}; a room of its own the first time. */
function readKept(text) {
  let kept = null;
  try {
    kept = JSON.parse(text || 'null');
  } catch (e) {
    // as if nothing was kept
  }
  const room = kept && typeof kept.room === 'string' ? base64UrlDecode(kept.room) : null;
  const fits = !!room && room.length === 16;
  const list = fits && Array.isArray(kept.devices) ? kept.devices : [];
  const own = fits && /^[0-9a-f]{32}$/.test(kept.own) ? kept.own : '';
  return {
    room: fits ? room : crypto.getRandomValues(new Uint8Array(16)),
    // Only this page has it: the devices know the room, too
    own: own || hex(crypto.getRandomValues(new Uint8Array(16))),
    fresh: fits && !own,
    devices: list.filter((d) => d && d.id && d.mark).map((d) => ({ id: String(d.id), mark: String(d.mark), name: String(d.name || 'Companion'),
      kind: String(d.kind || 'computer'), rights: [LOOK, STREAM, EVERYTHING].includes(d.rights) ? d.rights : LOOK })),
  };
}

export class CompanionHost {
  /**
   * @param {{kept: string, page: string, meetUrl: string, meet?: string, room?: function, now?: function(): number}} o
   *   kept: what keep() said last; page: this page's address, for the link; meet: the meeting point for the link, where
   *   it is not the page's usual one; room: for tests, what makes a CompanionRoom
   * @param {{state: function(object), keep: function(string), seen: function(string[]), act: function(number, string, object)}} handlers
   *   state: for settings.js, as mobile/core/include/ctcompanion.h has it; seen: what devices look at now; act: a press
   *   its device may do, answered with done()
   */
  constructor(o, handlers) {
    this.o = o;
    this.h = handlers;
    this.now = o.now || (() => performance.now());
    const kept = readKept(o.kept);
    this.secret = kept.room;
    this.own = kept.own;
    this.known = kept.devices;
    this.room = null;
    this.on = false;
    this.pairs = false;
    this.link = '';
    this.renew = 0;
    this.asking = []; // {peer, name, kind, number, another}
    this.asked = -Infinity; // when the last question ended
    this.letting = 0; // said yes to, and not in yet
    this.peers = new Map(); // peer -> {id, rights, see, sent: Map(name -> {value, at}), chatSent}
    this.presses = new Map(); // press -> {peer, id}
    this.lastPress = 0;
    this.pictures = new Map(); // name -> {see, value}
    this.seenNow = '';
    this.stateNow = '';
    this.what = null; // the last look()
    this.partTexts = new Map();
    if (kept.fresh) this.keep(); // from before pages had one of their own at the meeting point
  }

  // ------------------------------------------------------------------ the settings

  /** It may run: the switch is on, and this is the page that has it (mine.js). */
  setOn(on) {
    this.on = on;
    this.apply();
  }

  /** The QR code is on the screen, or no longer. */
  pairing(on) {
    if (on === this.pairs) return;
    this.pairs = on;
    if (!on) {
      if (this.room) this.room.endCode();
      this.endLink();
    }
    this.apply();
  }

  /** A question ended, by its answer or by itself: the next one is about another device. */
  nextQuestion() {
    this.asked = this.now();
    if (this.asking.length) this.asking[0].another = true;
  }

  /** `peer`, who waits, may come in with these rights, or not (0); only the one the question is about. */
  allow(peer, rights) {
    const a = this.asking[0];
    if (!a || a.peer !== peer || this.now() < this.asked + NEXT_MS) return;
    this.asking.shift();
    this.nextQuestion();
    if (rights) {
      // Its token takes a moment: the room stays open for it
      this.letting++;
      const done = () => {
        this.letting--;
        this.apply();
      };
      this.room.allow(a.peer, Math.min(rights, EVERYTHING)).then(done, done);
      this.tell();
      return;
    }
    this.room.deny(a.peer);
    this.applySoon();
  }

  setRights(id, rights) {
    if (![LOOK, STREAM, EVERYTHING].includes(rights)) return;
    this.change(id, (d) => { d.rights = rights; });
    if (this.room) this.room.setRights(id, rights);
    // At once, also for one that is in
    for (const [peer, p] of this.peers) {
      if (p.id !== id) continue;
      p.rights = rights;
      p.sent.clear();
      this.send(peer, p);
    }
  }

  rename(id, name) {
    const clean = String(name || '').trim().slice(0, 40);
    if (!clean) return;
    this.change(id, (d) => { d.name = clean; });
    if (this.room) this.room.rename(id, clean);
  }

  forget(id) {
    this.known = this.known.filter((d) => d.id !== id);
    if (this.room) this.room.forget(id);
    this.keep();
    this.applySoon();
  }

  change(id, how) {
    for (const d of this.known) if (d.id === id) how(d);
    this.keep();
    this.tell();
  }

  /** What settings.js says (ct_companion_page()); "on" is the page's. */
  say(m) {
    if (m.do === 'pairing') this.pairing(!!m.on);
    else if (m.do === 'allow') this.allow(m.peer, m.rights | 0);
    else if (m.do === 'rights') this.setRights(m.id, m.rights);
    else if (m.do === 'rename') this.rename(m.id, m.name);
    else if (m.do === 'forget') this.forget(m.id);
  }

  // ------------------------------------------------------------------ the room

  /** Nobody known and no code on the screen: nobody could come in. */
  wanted() {
    return this.on && (this.pairs || !!this.asking.length || !!this.letting || !!this.known.length);
  }

  /** Somebody was told no, maybe the last one: the room ends in a moment, so that it still arrives. */
  applySoon() {
    if (!this.room || this.wanted()) {
      this.apply();
      return;
    }
    setTimeout(() => this.apply(), LAST_WORD_MS);
    this.tell();
  }

  apply() {
    if (this.wanted()) this.open();
    else this.close();
    if (this.room && this.pairs && !this.link) this.newLink();
    this.tell();
  }

  open() {
    if (this.room) return;
    const make = this.o.room || ((o, h) => new CompanionRoom(o, h));
    const room = make({ secret: this.secret, own: this.own, meetUrl: this.o.meetUrl, devices: this.known }, {
      ask: (peer, name, kind, number = '') => {
        this.asking.push({ peer, name, kind, number, another: this.now() < this.asked + ANOTHER_MS });
        // The code was used: a fresh one for the next device
        if (this.pairs) this.newLink();
        this.tell();
      },
      open: (peer, d) => {
        const p = { id: d.id, rights: d.rights, see: [], sent: new Map(), chatSent: false };
        this.peers.set(peer, p);
        this.tell();
        this.send(peer, p);
      },
      message: (peer, text) => this.message(peer, text),
      closed: (peer) => {
        if (this.asking.length && this.asking[0].peer === peer) {
          this.asking.shift();
          this.nextQuestion();
        } else this.asking = this.asking.filter((a) => a.peer !== peer);
        this.peers.delete(peer);
        this.tellSeen();
        this.apply();
      },
      devices: (list) => {
        this.known = list.map((d) => ({ ...d }));
        this.keep();
        this.tell();
      },
    });
    this.room = room;
    room.start();
  }

  close() {
    const { room } = this;
    if (!room) return;
    this.room = null;
    this.asking = [];
    this.peers.clear();
    this.presses.clear();
    this.endLink();
    room.stop();
    this.tellSeen();
  }

  newLink() {
    this.link = companionLink(this.o.page, this.secret, this.room.newCode(), { meet: this.o.meet });
    clearTimeout(this.renew);
    this.renew = setTimeout(() => {
      if (!this.room || !this.pairs) return;
      this.newLink();
      this.tell();
    }, RENEW_MS);
  }

  endLink() {
    clearTimeout(this.renew);
    this.link = '';
  }

  tell() {
    const inNow = new Set([...this.peers.values()].map((p) => p.id));
    const state = {
      on: this.on,
      problem: '',
      link: this.link,
      qr: this.link ? qrSvg(this.link) : '',
      asking: this.asking.length ? { ...this.asking[0] } : null,
      here: this.peers.size,
      devices: this.known.map((d) => ({ id: d.id, name: d.name, kind: d.kind, rights: d.rights, here: inNow.has(d.id) })),
    };
    const now = JSON.stringify(state);
    if (now === this.stateNow) return;
    this.stateNow = now;
    this.h.state(state);
  }

  keep() {
    this.h.keep(JSON.stringify({ room: base64UrlEncode(this.secret), own: this.own, devices: this.known }));
  }

  tellSeen() {
    const all = [...new Set([...this.peers.values()].flatMap((p) => p.see))].sort();
    for (const [name, picture] of this.pictures) if (!all.includes(picture.see)) this.pictures.delete(name);
    const now = all.join(' ');
    if (now === this.seenNow) return;
    this.seenNow = now;
    this.h.seen(all);
  }

  // ------------------------------------------------------------------ what the devices say

  message(peer, text) {
    const p = this.peers.get(peer);
    let m = null;
    try {
      m = JSON.parse(text);
    } catch (e) {
      return; // not a message of the companion's
    }
    if (!p || !isObject(m)) return;
    if (m.t === 'see') {
      p.see = (Array.isArray(m.parts) ? m.parts : []).filter((w) => typeof w === 'string' && /^[\w.-]{1,40}$/.test(w)).slice(0, 16);
      this.tellSeen();
      this.send(peer, p);
    } else if (m.t === 'do') {
      const what = String(m.what || '');
      const id = m.id === undefined ? null : m.id;
      if (!this.what || !this.what.can.includes(what)) this.answer(peer, id, 'That is not possible right now.');
      else if (p.rights < needs(what)) this.answer(peer, id, 'This device may not do that. The app under Settings, Companion changes it.');
      else {
        this.presses.set(++this.lastPress, { peer, id });
        this.h.act(this.lastPress, what, isObject(m.with) ? m.with : {});
      }
    }
  }

  answer(peer, id, error) {
    if (this.room) this.room.send(peer, JSON.stringify({ t: 'done', id, error }));
  }

  /** The press is done; `error` '' or what went wrong, in the player's words. */
  done(press, error) {
    const p = this.presses.get(press);
    this.presses.delete(press);
    if (p && this.peers.has(p.peer)) this.answer(p.peer, p.id, error || '');
  }

  // ------------------------------------------------------------------ what they hear

  /** What is: {app, can, parts}, while somebody is here; only what changed goes out. */
  look(what) {
    // A part as it was stays the same object: then there is nothing to compare for each device
    const parts = {};
    for (const [name, value] of Object.entries(what.parts)) {
      const text = JSON.stringify(value);
      const had = this.partTexts.get(name);
      parts[name] = had && had.text === text ? had.value : value;
      if (!had || had.text !== text) this.partTexts.set(name, { text, value });
    }
    this.what = { ...what, parts };
    for (const [peer, p] of this.peers) this.send(peer, p);
  }

  /** A picture somebody looks at (seen()): a data URL, '' for none. */
  picture(see, name, value) {
    if (!this.seenNow.split(' ').includes(see)) return;
    this.pictures.set(name, { see, value });
    for (const [peer, p] of this.peers) if (p.see.includes(see)) this.send(peer, p);
  }

  send(peer, p) {
    if (!this.what || !this.room || this.room.waiting(peer) > PARTS_WAIT_AT) return; // a slow way gets the newest once there is room
    const now = this.now();
    const send = (name, value) => {
      const had = p.sent.get(name);
      if (had ? !partNew(had.value, value, now - had.at) : value === null) return;
      this.room.send(peer, JSON.stringify({ t: 'set', name, value }));
      p.sent.set(name, { value, at: now });
    };
    send('app', { ...this.what.app, can: this.what.can.filter((w) => p.rights >= needs(w)), rights: p.rights });
    for (const [name, value] of Object.entries(this.what.parts)) send(name, value);
    // The viewers' chat: a guest in a browser has none, and the page waits for the word
    if (!p.chatSent) {
      p.chatSent = true;
      this.room.send(peer, JSON.stringify({ t: 'chat', add: [], drop: [], all: true }));
    }
    for (const [name, { see, value }] of this.pictures) {
      if (!p.see.includes(see)) continue;
      if (this.room.waiting(peer) > PICTURES_WAIT_AT) return;
      send(name, value);
    }
  }
}
