// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion of whoever joins in a browser (docs/companion.md): its window under Settings, the question over the
// game, and when it runs. Of several tabs of this page one has it, by a lock of the browser's: the one with the
// session, else the one in front. app.js says what plays and does what is pressed.

import { el } from '../dom.js';
import { EmotePictures } from './display.js';
import { CompanionHost } from './host.js';
import { CompanionSettings, askCard } from './settings.js';

const ON = 'psrpt.companion';
const KEPT = 'psrpt.companionDevices';
const LOCK = 'controltogether-companion';
/** How often what plays is looked at while a device is here. */
const LOOK_MS = 250;
/** In the back without a session this long: another tab may have it, and the meeting point its rest. */
const REST_MS = 60000;

export class PageCompanion {
  /**
   * @param {{dialog: HTMLDialogElement, body: HTMLElement, recall: function(string): string, remember: function(string, string): void,
   *   view: function(): object, packs: function(): string[], act: function(string, object): (string|Promise<string>),
   *   playing: function(): boolean, page: string, meetUrl: string, meet?: string, openWords: string,
   *   notice: function(string): void, locks?: LockManager}} o
   *   view: guestLook()'s; act: what went wrong, in the player's words, or ''; page: this page's address
   */
  constructor(o) {
    this.o = o;
    this.locks = 'locks' in o ? o.locks : navigator.locks;
    this.on = o.recall(ON) === '1';
    this.mine = false;
    this.asks = 0; // which request for the lock counts
    this.release = null;
    this.pairs = false;
    this.back = 0;
    this.rested = false;
    this.timer = 0;
    this.here = 0;
    this.emotes = '';
    this.host = null;
    this.keptText = '';
    this.pictures = new EmotePictures((name, url) => this.host && this.host.picture('emotes', name, url));
    this.settings = new CompanionSettings(o.body, {
      say: (m) => this.say(m),
      copy: (text) => navigator.clipboard && navigator.clipboard.writeText(text).catch(() => {}),
      open: (link) => window.open(link, '_blank', 'noopener'),
      openWords: o.openWords,
      me: 'this page',
    });
    o.dialog.addEventListener('close', () => {
      this.settings.show(false);
      this.apply();
      this.handOn();
    });
    // The question while its window is closed: over the game, until it is answered
    this.question = el('dialog', 'dialog companion-ask');
    // Left without an answer (Escape): that is a no
    this.question.addEventListener('close', () => {
      if (!this.asked) return;
      const { peer } = JSON.parse(this.asked);
      this.asked = '';
      this.say({ do: 'allow', peer, rights: 0 });
      this.draw(); // it was no answer yet: a second press meant for the question before
    });
    document.body.append(this.question);
    document.addEventListener('visibilitychange', () => this.seenOrNot());
    window.addEventListener('pagehide', () => this.letGo());
    window.addEventListener('pageshow', (e) => { if (e.persisted) this.apply(); });
    window.addEventListener('storage', (e) => {
      if (e.key !== ON) return;
      this.on = e.newValue === '1';
      this.apply();
    });
    this.make();
    this.apply();
  }

  /** Settings › Companion. */
  show() {
    if (!this.o.dialog.open) this.o.dialog.showModal();
    this.make();
    this.apply();
    this.settings.show(true);
  }

  /** A session began or ended here. */
  changed() {
    this.apply();
    this.soon();
  }

  // ------------------------------------------------------------------ which tab has it

  seenOrNot() {
    clearTimeout(this.back);
    this.rested = false;
    if (document.visibilityState !== 'visible') {
      this.back = setTimeout(() => {
        this.rested = true;
        this.apply();
      }, REST_MS);
    }
    this.apply();
  }

  apply() {
    const here = this.o.playing() || this.o.dialog.open;
    const wanted = this.on && (here || !this.rested);
    if (!wanted) this.letGo();
    else if (!this.mine && (here ? this.release !== 'taking' : !this.release)) this.take(here);
    this.host.setOn(this.mine && wanted);
    this.draw();
  }

  async take(steal) {
    const mine = () => {
      this.make();
      this.mine = true;
      this.host.setOn(true);
      this.draw();
    };
    const id = ++this.asks;
    if (this.abort) this.abort.abort();
    if (typeof this.release === 'function') this.release();
    if (!this.locks) {
      this.release = () => {};
      mine();
      return;
    }
    this.release = steal ? 'taking' : 'waiting';
    const abort = new AbortController();
    this.abort = abort;
    try {
      await this.locks.request(LOCK, steal ? { steal: true } : { signal: abort.signal }, () => {
        if (id !== this.asks) return undefined;
        return new Promise((resolve) => {
          this.release = resolve;
          mine();
        });
      });
    } catch (e) {
      // taken over by another tab, or not wanted any more
    }
    if (id !== this.asks) return;
    this.release = null;
    this.mine = false;
    this.host.setOn(false);
    // The other tab has it now: at once in line behind it, so that it finds this one when it lets go
    if (this.on && !this.rested) this.take(false);
  }

  /** Its window is closed, and there is no session here: to the tab that waits for it, if one does. */
  async handOn() {
    if (!this.mine || !this.locks || this.o.playing()) return;
    const { pending } = await this.locks.query();
    if (!pending.some((l) => l.name === LOCK) || this.o.playing() || this.o.dialog.open) return;
    this.letGo();
    this.apply();
  }

  letGo() {
    this.asks++;
    if (this.abort) this.abort.abort();
    if (typeof this.release === 'function') this.release();
    this.release = null;
    this.abort = null;
    this.mine = false;
    this.host.setOn(false);
  }

  // ------------------------------------------------------------------ the host

  /** With what is kept now: another tab may have let a device in. */
  make() {
    const kept = this.o.recall(KEPT);
    if (this.host && kept === this.keptText) return;
    if (this.host) this.host.setOn(false);
    this.keptText = kept;
    this.host = new CompanionHost({ kept, page: this.o.page, meetUrl: this.o.meetUrl, meet: this.o.meet }, {
      state: (s) => {
        this.state = s;
        if (s.here !== this.here) this.watch(s.here);
        this.draw();
      },
      keep: (text) => {
        this.keptText = text;
        this.o.remember(KEPT, text);
      },
      seen: (see) => this.seen(see.includes('emotes')),
      act: (press, what, given) => this.act(press, what, given),
    });
    this.host.pairing(this.pairs);
    this.host.tell();
  }

  say(m) {
    if (m.do === 'on') {
      this.on = !!m.on;
      this.o.remember(ON, this.on ? '1' : '0');
      this.apply();
      return;
    }
    if (m.do === 'pairing') this.pairs = !!m.on;
    this.host.say(m);
  }

  draw() {
    if (!this.state) return;
    this.settings.set({ ...this.state, on: this.on });
    const { asking } = this.state;
    const wanted = asking && !this.o.dialog.open ? JSON.stringify(asking) : '';
    if (wanted === (this.asked || '')) return;
    this.asked = wanted;
    if (!wanted) {
      this.question.close();
      return;
    }
    this.question.replaceChildren(askCard(asking, (m) => this.say(m), 'this page'));
    if (!this.question.open) this.question.showModal();
  }

  // ------------------------------------------------------------------ what they hear and press

  watch(here) {
    this.here = here;
    clearInterval(this.timer);
    this.timer = here ? setInterval(() => this.look(), LOOK_MS) : 0;
    this.look();
  }

  look() {
    if (!this.here) return;
    if (this.emotes) this.seen(true); // a pack that became ours
    this.host.look(this.o.view());
  }

  soon() {
    setTimeout(() => this.look(), 30);
  }

  seen(emotes) {
    const packs = emotes ? this.o.packs() : [];
    const now = packs.join(' ');
    if (now === this.emotes) return;
    this.emotes = now;
    this.pictures.look(emotes, packs);
  }

  async act(press, what, given) {
    const { host } = this;
    let error;
    try {
      error = await this.o.act(what, given);
    } catch (e) {
      console.warn('companion:', what, e);
      error = 'That did not work.';
    }
    host.done(press, error);
    this.look();
  }
}
