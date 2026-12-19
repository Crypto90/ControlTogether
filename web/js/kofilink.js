// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your Ko-fi purchases, linked by e-mail (docs/kofi-link.md), as the desktop app has them
// (QmlSettings linkKofi … givePurchase): no account and no password. A number goes once to the
// address paid with on Ko-fi; then the looks server lists what that address bought, never a code,
// and each purchase can be used on this installation or given to a friend (a new code for the gift,
// made as it is sent; the code from Ko-fi's e-mail stops working then).
//
// Used by the looks page of the phone, tablet and TV apps (looksapp.js: link, use) and by the
// friends' gift sheet (friends/giftview.js: link, give), in the apps and on the page for browsers.
// A gift a friend sent is kept with an address of this player's own the same way (link with the
// gift's code, or keep when linked: docs/kofi-link.md "Gifts kept"), bought on Ko-fi or not.
// `post(fields)` sends one request to the looks server with this installation's owner token (and
// installation key) and resolves to {status, answer}.

import { whatOfPeek } from './friends/gift.js';

const EMAIL_KEY = 'ct.kofi.email';
const LINKED_KEY = 'ct.kofi.linked';
const SEEN_KEY = 'ct.kofi.seen';
const GIVEN_KEY = 'ct.kofi.given';
const KEPT_KEY = 'ct.kofi.kept';

const REF = /^[0-9a-f]{16}$/;
const ID = /^[a-z0-9][a-z0-9-]{0,39}$/;

function storage() {
  try {
    return window.localStorage;
  } catch (e) {
    return null;
  }
}

function readJson(key, empty) {
  try {
    const v = JSON.parse((storage() && storage().getItem(key)) || '');
    return v && typeof v === 'object' ? v : empty;
  } catch (e) {
    return empty;
  }
}

function write(key, value) {
  try {
    const s = storage();
    if (!s) return;
    if (value === null) s.removeItem(key);
    else s.setItem(key, typeof value === 'string' ? value : JSON.stringify(value));
  } catch (e) {
    // Storage off or full: it lasts while the page is open
  }
}

/** An e-mail address as typed, trimmed, or "" when it cannot be one (the server checks it again). */
export function addressIn(text) {
  const a = String(text ?? '').trim();
  return a.length <= 254 && /^[^\s@]+@[^\s@.][^\s@]*\.[^\s@]+$/.test(a) ? a : '';
}

/** A purchase as the server lists it, only well-formed, never a code. */
export function cleanPurchase(p) {
  if (!p || typeof p !== 'object' || !REF.test(String(p.ref))) return null;
  const ids = (v) => (Array.isArray(v) ? v.filter((x) => typeof x === 'string' && ID.test(x)) : []);
  const int = (v) => (Number.isInteger(v) && v >= 0 ? v : 0);
  return { ref: p.ref, looks: ids(p.looks), skins: ids(p.skins), skin_credits: int(p.skin_credits),
    emotes: ids(p.emotes), plates: ids(p.plates), entrances: ids(p.entrances),
    member: typeof p.member === 'string' ? p.member.slice(0, 40) : '', member_days: int(p.member_days), member_waits: p.member_waits === true, used: int(p.used), most: int(p.most),
    here: p.here === true, given: p.given === true, at: Number(p.at) || 0,
    // A gift a friend sent, kept with this address (docs/kofi-link.md "Gifts kept")
    ...(p.gift === true ? { gift: true } : {}),
    // One of a set's codes (matching skins): a gift of it is match:<set>
    ...(typeof p.set === 'string' && ID.test(p.set) ? { set: p.set } : {}) };
}

/** What a purchase is as a gift ("what" of gift.js), "" when it is several things. */
export function whatOfPurchase(p) {
  return whatOfPeek({ ok: true, ...p, member: p.member || undefined });
}

/** The first 16 hex digits of a code's SHA-256: how the server names its purchase (ref). */
export async function refOf(code) {
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(String(code))));
  return [...digest.slice(0, 8)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

/** How a purchase stands, in words (as the desktop's Bought on Ko-fi). */
export function stateOf(p) {
  if (p.given) return p.givenTo ? `Given to ${p.givenTo}` : 'Given away';
  if (p.gift && p.here) return 'A gift, yours here';
  if (p.gift) return 'A gift, kept safe';
  if (p.here) return p.used > 1 ? `Yours here, and on ${p.used - 1} more device${p.used - 1 === 1 ? '' : 's'}` : 'Yours here';
  if (p.used > 0) return `In use on ${p.used} device${p.used === 1 ? '' : 's'}`;
  return 'Not used yet';
}

export class KofiLink {
  /** @param {(fields: object) => Promise<{status: number, answer: object|null}>} post */
  constructor(post) {
    this.post = post;
    this.purchases = [];
    this.waiting = false;
    this.busy = false;
    this.note = '';
    this.failed = false;
    /** The gift's code a number was asked for (link with gift), kept as such once linked. */
    this.keeping = '';
  }

  get linked() {
    return !!(storage() && storage().getItem(LINKED_KEY) === '1');
  }

  get email() {
    return (storage() && storage().getItem(EMAIL_KEY)) || '';
  }

  /** The purchases with what this device knows: given to whom (gifts by code), new since last seen. */
  shown() {
    const seen = readJson(SEEN_KEY, []);
    const given = readJson(GIVEN_KEY, {});
    return this.purchases.map((p) => {
      const out = { ...p };
      if (given[p.ref]) {
        out.given = true;
        out.givenTo = String(given[p.ref]);
      }
      out.isNew = !seen.includes(p.ref) && !out.here && !out.given && out.used === 0;
      return out;
    });
  }

  /**
   * A number to the address, when it bought anything (the same note whether or not); with a gift's code
   * (`gift`), to any address of this player's, to keep that gift with it.
   */
  async link(email, gift = '') {
    const address = addressIn(email);
    if (!address) {
      this.failed = true;
      this.note = gift ? 'That is not an e-mail address. Type one of yours.' : 'That is not an e-mail address. Type the one you pay with on Ko-fi.';
      return false;
    }
    this.busy = true;
    const { status, answer } = await this.post({ action: 'link', email: address, ...(gift ? { gift: String(gift) } : {}) });
    this.busy = false;
    this.failed = !answer || !answer.ok;
    if (this.failed) {
      this.note = status === 501 ? 'The project\'s server cannot link purchases yet.' : `Nothing could be sent: ${(answer && answer.error) || 'no answer'}`;
      return false;
    }
    write(EMAIL_KEY, address);
    this.waiting = true;
    this.keeping = gift ? String(gift) : '';
    this.note = gift ? 'A number is on its way to this address. Type it here within an hour.'
      : 'If this address bought something on Ko-fi, or you have a gift here to keep safe, a number is on its way to it. Type it here within an hour.';
    return true;
  }

  /** The number from the e-mail: linked, with the address's purchases. */
  async confirm(number) {
    const digits = String(number ?? '').replace(/\s+/g, '');
    if (!/^[0-9]{6}$/.test(digits)) {
      this.failed = true;
      this.note = 'The number from the e-mail has 6 digits.';
      return false;
    }
    this.busy = true;
    const { answer } = await this.post({ action: 'link_confirm', number: digits });
    this.busy = false;
    this.failed = !answer || !answer.ok;
    if (this.failed) {
      const c = answer && answer.code;
      this.note = c === 'wrong' ? `That is not the number from the e-mail (${answer.left} more tr${answer.left === 1 ? 'y' : 'ies'}).`
        : ['tries', 'expired', 'none'].includes(c) ? 'This number no longer works. Ask for a new one.'
          : `It could not be linked: ${(answer && answer.error) || 'no answer'}`;
      if (c !== 'wrong') this.waiting = false;
      return false;
    }
    this.waiting = false;
    write(LINKED_KEY, '1');
    this.purchases = (Array.isArray(answer.purchases) ? answer.purchases : []).map(cleanPurchase).filter(Boolean);
    // The gift asked for, and every gift the server now lists for the address, are kept here as such
    const keeping = this.keeping;
    this.keeping = '';
    if (keeping) {
      const ref = await refOf(keeping);
      if (this.purchases.some((p) => p.ref === ref)) await this.noteKept(keeping);
    }
    // What was there before linking is not new
    write(SEEN_KEY, this.purchases.map((p) => p.ref));
    this.note = this.purchases.length ? `Linked: ${this.purchases.length} purchase${this.purchases.length === 1 ? '' : 's'} found.`
      : 'Linked. What you buy on Ko-fi with this address shows up here.';
    return true;
  }

  /** The purchases again; unlinked when the server says so (Remove this computer elsewhere). */
  async refresh() {
    if (!this.linked) return this.purchases;
    const { status, answer } = await this.post({ action: 'purchases' });
    if (answer && answer.ok && Array.isArray(answer.purchases)) {
      this.purchases = answer.purchases.map(cleanPurchase).filter(Boolean);
    } else if (status === 404 && answer && answer.code === 'not_linked') {
      write(LINKED_KEY, null);
      this.purchases = [];
    }
    return this.purchases;
  }

  /** One nobody uses yet, as a gift: {code} with its new code, or {error, reason}. */
  async give(ref, again = false) {
    const { answer } = await this.post({ action: 'give', ref, ...(again ? { again: '1' } : {}) });
    if (answer && answer.ok && typeof answer.code === 'string') return { code: answer.code };
    return { error: (answer && answer.error) || 'no answer', reason: (answer && answer.code) || '' };
  }

  /**
   * A gift kept with the linked address, by its code (docs/kofi-link.md "Gifts kept"): true when it is safe
   * with it now (kept, or bought with it), false when not (or not linked: then link with the gift).
   */
  async keep(code) {
    if (!this.linked) return false;
    const { status, answer } = await this.post({ action: 'keep', code: String(code) });
    if (status === 404 && answer && answer.code === 'not_linked') {
      write(LINKED_KEY, null);
      return false;
    }
    const kept = !!(answer && answer.ok && answer.kept === true);
    if (kept) await this.noteKept(code);
    return kept;
  }

  /** Whether a gift's code is safe with this device's linked address (kept here, or listed as the address's). */
  async isKept(code) {
    if (!this.linked) return false;
    const ref = await refOf(code);
    return readJson(KEPT_KEY, []).includes(ref) || this.purchases.some((p) => p.ref === ref && !p.given);
  }

  /** Notes a gift kept with the linked address, so that its card says so on this device. */
  async noteKept(code) {
    const kept = readJson(KEPT_KEY, []).filter((r) => typeof r === 'string');
    const ref = await refOf(code);
    if (!kept.includes(ref)) kept.push(ref);
    write(KEPT_KEY, kept.slice(-300));
  }

  /** One used here: the server's answer, as redeem's. */
  async use(ref) {
    return this.post({ action: 'use', ref });
  }

  async unlink() {
    await this.post({ action: 'unlink' });
    write(LINKED_KEY, null);
    write(SEEN_KEY, null);
    write(KEPT_KEY, null);
    this.purchases = [];
    this.waiting = false;
    this.failed = false;
    this.note = 'Unlinked. What you use here stays.';
  }

  /** Starts again with another address. */
  restart() {
    this.waiting = false;
    this.keeping = '';
    this.failed = false;
    this.note = '';
  }

  seen() {
    const seen = new Set(readJson(SEEN_KEY, []));
    for (const p of this.purchases) seen.add(p.ref);
    write(SEEN_KEY, [...seen].slice(-500));
  }

  /** A gift's code went to a friend from here: its purchase shows "Given to <name>". */
  async noteGiven(code, name) {
    const given = readJson(GIVEN_KEY, {});
    given[await refOf(code)] = String(name || '').slice(0, 80);
    const keys = Object.keys(given);
    for (const k of keys.slice(0, Math.max(0, keys.length - 300))) delete given[k];
    write(GIVEN_KEY, given);
  }
}
