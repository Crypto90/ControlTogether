// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// At the page's new address: the offer to bring over, with one click, what this browser kept at
// the old one (./carry.js says how), in the card #carry of index.html at the top of the start page.
// It opens carry.html of the old address as a small window, takes what that hands over (only from
// that window, from the old origin, with this try's word, once), puts it in place here and loads
// the page again, so that everything shows as if it had been set here. Closing the window, Cancel,
// or anything that goes wrong changes nothing that is not complete: a try can be made again.

import {
  CARRY_KEY, carryUrl, isEmpty, newNonce, offersCarry, readCarry, summary, summaryText, takenMessage, writeKept,
} from './carry.js';

const $ = (id) => document.getElementById(id);
/** Kept for this tab while the page loads again after a try: what came over, to say so. */
const DONE_KEY = 'psrpt.carried';
/** How long the window at the old address has to hand everything over. */
const WAIT_MS = 60000;
/** How often the page looks whether that window was closed. */
const POLL_MS = 400;
/** At most this long for the friends' new device to be on the server before the page loads again. */
const SETTLE_MS = 20000;
/** The window: small, as a browser's own sign-in windows are. */
const WINDOW_FEATURES = 'popup=yes,width=480,height=600';

function get(storage, key) {
  try {
    return storage.getItem(key);
  } catch (e) {
    return null;
  }
}

function set(storage, key, value) {
  try {
    if (value === null) storage.removeItem(key);
    else storage.setItem(key, value);
    return true;
  } catch (e) {
    return false;
  }
}

export class CarryOffer {
  /**
   * @param {object} o
   * @param {{from: string, to: string}|null} o.origins the two addresses (carryOrigins()), null for none
   * @param {string} o.oldUrl the old address, where carry.html is
   * @param {(json: string) => Promise<string>} o.friends takes the friends: "ok", "here", "elsewhere" or "bad" (FriendsPanel.carryIn)
   * @param {(ms: number) => Promise<void>} o.settled until the friends have nothing under way (FriendsPanel.settled)
   * @param {() => void} o.profile the name and picture that came over go to the friends' card
   * @param {() => boolean} o.busy joining or in a session: the page must not load again now
   */
  constructor(o) {
    this.o = o;
    this.card = $('carry');
    this.try = null;
    if (!this.card || !o.origins) return;
    const oldHost = new URL(o.origins.from).host;
    const newHost = new URL(o.origins.to).host;
    this.oldHost = oldHost;
    this.newHost = newHost;
    for (const node of this.card.querySelectorAll('[data-host="old"]')) node.textContent = oldHost;
    for (const node of this.card.querySelectorAll('[data-host="new"]')) node.textContent = newHost;
    $('carry-go').addEventListener('click', () => this.go());
    $('carry-no').addEventListener('click', () => this.no());
    $('carry-ok').addEventListener('click', () => this.close());
    window.addEventListener('message', (e) => this.received(e));

    // After a try: what came over, once
    const done = get(sessionStorage, DONE_KEY);
    if (done !== null) {
      set(sessionStorage, DONE_KEY, null);
      let s = null;
      try {
        s = JSON.parse(done);
      } catch (e) {
        s = null;
      }
      if (s && typeof s === 'object') {
        this.showDone(s);
        return;
      }
    }
    let framed = true;
    try {
      framed = window.top !== window.self;
    } catch (e) {
      framed = true;
    }
    if (offersCarry({ origin: location.origin, framed, storage: localStorage, origins: o.origins })) this.showOffer();
  }

  // ---------------------------------------------------------------- faces

  face(state, title, text) {
    this.card.dataset.state = state;
    $('carry-title').textContent = title;
    $('carry-text').textContent = text;
    $('carry-go').hidden = state !== 'offer' && state !== 'waiting';
    $('carry-go').disabled = state === 'waiting';
    $('carry-go-text').textContent = state === 'waiting' ? 'Bringing them over…' : 'Bring them over';
    $('carry-no').hidden = state !== 'offer' && state !== 'waiting';
    $('carry-no').textContent = state === 'waiting' ? 'Cancel' : 'No thanks';
    $('carry-ok').hidden = state !== 'done' && state !== 'nothing';
    this.card.hidden = false;
  }

  problem(text) {
    const p = $('carry-problem');
    p.textContent = text;
    p.hidden = !text;
  }

  /**
   * Shown to everybody at the new address until it is answered, also to somebody who never used the
   * old one (no page can see what a browser kept at another address): the title asks, and the line
   * says what a newcomer does.
   */
  showOffer(problem = '') {
    this.face('offer', `Used the page at ${this.oldHost} before?`,
      `It is at ${this.newHost} now, and your browser kept your name, picture, friends, chats, recent sessions and `
      + 'settings at the old address. One click brings them here, and they stay there too. New here? Choose No thanks.');
    this.problem(problem);
  }

  /** s: summary() of what came over, and took: what the friends said ("ok", "here", "bad", "none"). */
  showDone(s) {
    const what = summaryText({ ...s, friends: s.took === 'ok' });
    const lines = [what ? `From ${this.oldHost} came ${what}. They stay there too.` : `Everything ${this.oldHost} kept is here now, and stays there too.`];
    if (s.missed || s.took === 'bad') {
      lines.push('Your friends could not come over this way: in Friends, choose From a backup or my other device.');
    } else if (s.took === 'here') {
      lines.push('Your friends here stay as they are: this browser has friends of its own at this address.');
    }
    lines.push('Here the browser asks once more for your camera, your microphone and notifications, as it does for every address.');
    this.face('done', s.took === 'ok' ? 'Your friends and settings are here' : 'Your settings are here', lines.join(' '));
    this.problem('');
  }

  close() {
    this.card.hidden = true;
  }

  // ---------------------------------------------------------------- what the player does

  /** "No thanks": no offer any more at this address (Friends can still link the other device). */
  no() {
    if (this.try) {
      this.stop(true);
      this.showOffer('Stopped. Nothing has changed.');
      return;
    }
    set(localStorage, CARRY_KEY, 'no');
    this.close();
  }

  go() {
    if (this.try) return;
    // Another tab of the page did it meanwhile
    if (get(localStorage, CARRY_KEY) !== null) {
      this.close();
      return;
    }
    if (this.o.busy()) {
      this.problem('Once you are in the session, or have stopped joining, this can be done.');
      return;
    }
    // Opened right in the click, or a browser blocks the window
    const nonce = newNonce();
    let popup = null;
    try {
      popup = window.open(carryUrl(this.o.oldUrl, nonce), 'psrpt-carry', WINDOW_FEATURES);
    } catch (e) {
      popup = null;
    }
    if (!popup) {
      this.problem(`The browser did not open the window of ${this.oldHost}. Allow pop-ups for ${this.newHost}, then try again.`);
      return;
    }
    const t = { nonce, popup, taking: false, waited: 0, timer: 0 };
    this.try = t;
    t.timer = setInterval(() => {
      if (this.try !== t || t.taking) return;
      t.waited += POLL_MS;
      let closed = false;
      try {
        closed = popup.closed;
      } catch (e) {
        closed = true;
      }
      if (closed) {
        this.stop(false);
        this.showOffer('The window was closed before anything came over. Nothing has changed.');
      } else if (t.waited >= WAIT_MS) {
        this.stop(true);
        this.showOffer(`Nothing came from ${this.oldHost}. Try again, or add this browser from your other one: there, `
          + 'Friends → Settings → Link another device.');
      }
    }, POLL_MS);
    this.face('waiting', `Bring over your friends and settings from ${this.oldHost}`,
      `A small window of ${this.oldHost} reads what this browser kept there and hands it to this page. Nothing goes to a server.`);
    this.problem('');
  }

  /** Ends a try; closes its window when asked. */
  stop(closeWindow) {
    const t = this.try;
    if (!t) return;
    this.try = null;
    clearInterval(t.timer);
    if (closeWindow) {
      try {
        t.popup.close();
      } catch (e) {
        // gone already
      }
    }
  }

  /** A message: only from this try's window, from the old origin, with this try's word, once. */
  received(e) {
    const t = this.try;
    if (!t || t.taking || e.origin !== this.o.origins.from || e.source !== t.popup) return;
    const carry = readCarry(e.data, t.nonce);
    if (!carry) return;
    t.taking = true;
    this.take(t, carry);
  }

  /** The window has done its part: it closes. */
  taken(t) {
    try {
      t.popup.postMessage(takenMessage(t.nonce), this.o.origins.from);
    } catch (e) {
      // closed already
    }
  }

  async take(t, carry) {
    this.face('waiting', `Bring over your friends and settings from ${this.oldHost}`, 'Putting everything in place…');
    if (isEmpty(carry)) {
      this.taken(t);
      this.stop(false);
      set(localStorage, CARRY_KEY, 'none');
      this.face('nothing', `Nothing to bring over from ${this.oldHost}`,
        `This browser has nothing kept at ${this.oldHost}. If you used the page in another browser or on another device, `
        + 'link this one from there: Friends → Settings → Link another device.');
      return;
    }
    // The settings first: the same again gives the same, so a try that stops after them can be made again
    if (writeKept(localStorage, carry.kept) === false) {
      this.taken(t);
      this.stop(false);
      this.showOffer(`This browser did not let the page keep anything at ${this.newHost}: its storage for this page is full or blocked.`);
      return;
    }
    let friends = carry.missed ? 'bad' : 'none';
    if (carry.friends) {
      this.o.profile();
      friends = await this.o.friends(carry.friends);
    }
    this.taken(t);
    this.stop(false);
    if (friends === 'elsewhere') {
      // Settings are here; the friends come with the next try, once the other tab is closed
      this.showOffer(`Your settings are here. Your friends are open in another tab of ${this.newHost}: close that tab, then choose Bring them over again.`);
      return;
    }
    set(localStorage, CARRY_KEY, 'done');
    const done = { ...summary(carry), took: friends };
    set(sessionStorage, DONE_KEY, JSON.stringify(done));
    // The friends' new device on the server before the page goes
    if (friends === 'ok') await this.o.settled(SETTLE_MS);
    if (this.o.busy()) {
      this.showDone(done);
      set(sessionStorage, DONE_KEY, null);
      return;
    }
    location.reload();
  }
}
