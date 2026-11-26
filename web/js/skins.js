// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins on the page (docs/controller-skins.md), as the app has them in
// gui/src/liveskins.cpp: the released skins of the project's server (server/looks), which are this
// browser's (all of them with a valid supporter key; bought ones, for good), codes redeemed here
// with their skins to choose, and one's own look, which everybody in a session sees. Kept in the
// browser's storage; the files of skins come from the server and are checked (skinrender.js).

import { base64UrlDecode, base64UrlEncode } from './bytes.js';
import { DEFAULT_LOOKS_URL, SUPPORTER_PUBLIC_KEY } from './servers.js';
import { readSkinFile, SKIN_PUBLIC_KEY } from './skinrender.js';

const KEY_MINE = 'psrpt.skins.mine';
const KEY_OWNED = 'psrpt.skins.owned';
const KEY_CREDITS = 'psrpt.skins.credits';
const KEY_OWNER = 'psrpt.skins.owner';
const KEY_FILE = 'psrpt.skins.file';
export const KEY_SUPPORTER = 'psrpt.supporter';

/** The free colours, as the app has them: the folders of the CryptoPad pictures, "PS5" is white. */
export const FREE_COLOURS = ['PS5', 'PS5 (30th anniversary)', 'PS5 (black)', 'PS5 (chroma indigo)', 'PS5 (chroma pearl)',
  'PS5 (chroma teal)', 'PS5 (cobalt blue)', 'PS5 (cosmic red)', 'PS5 (galactic purple)', 'PS5 (gray camouflage)',
  'PS5 (nova pink)', 'PS5 (starlight blue)', 'PS5 (sterling silver)', 'PS5 (volcanic red)'];

/** A code from the e-mail of a Ko-fi order (XXXX-XXXX-XXXX-XXXX, any case, with or without dashes), or ''. */
export function codeIn(text) {
  const s = String(text || '').toUpperCase().replace(/[\s-]/g, '');
  return /^[2-9A-HJ-NP-Z]{16}$/.test(s) ? s.match(/.{4}/g).join('-') : '';
}

/** A tease: a PNG of at most this many bytes and 12 x 7 pixels (the app's weeklylook.h, the server's PSRPT_LOOKS_TEASE_BYTES). */
const TEASE_BYTES = 2048;

/** A hint as the app shows it (weeklylook::Hint): one line, spaces made single, at most 80 characters (cut with "…"); '' for none. */
export function hintLine(text) {
  if (typeof text !== 'string') return '';
  const line = text.replace(/[\u0000-\u001f\u007f-\u009f\u2028\u2029]/g, ' ').replace(/\s+/g, ' ').trim();
  const chars = Array.from(line);
  return chars.length <= 80 ? line : chars.slice(0, 79).join('').trim() + '\u2026';
}

/**
 * The skin made for next week's look, as the server's list tells it ahead of the look's day
 * ("next": {"from", "hint", "skin": {"tease"}}, server/looks/README.md): {from, hint, tease (a data: URL
 * of its PNG)}, or null. Checked as the app checks it (weeklylook.cpp): a day after today (UTC), a
 * hint, a PNG of at most 12 x 7 pixels and 2 KB. Nothing else of the skin is ever in the list.
 */
export function nextSkinOf(next, now = new Date()) {
  if (!next || typeof next !== 'object') return null;
  const from = typeof next.from === 'string' && /^\d{4}-\d{2}-\d{2}$/.test(next.from) ? next.from : '';
  const at = from ? new Date(from + 'T00:00:00Z') : null;
  if (!at || Number.isNaN(at.getTime()) || at.toISOString().slice(0, 10) !== from || from <= now.toISOString().slice(0, 10)) return null;
  const hint = hintLine(next.hint);
  const tease = next.skin && typeof next.skin === 'object' && typeof next.skin.tease === 'string' ? next.skin.tease : '';
  if (!hint || !tease || tease.length > 4 * TEASE_BYTES || !/^[A-Za-z0-9+/]+={0,2}$/.test(tease)) return null;
  let bytes;
  try {
    bytes = Uint8Array.from(atob(tease), (c) => c.charCodeAt(0));
  } catch (e) {
    return null;
  }
  const word = (i) => ((bytes[i] << 24) | (bytes[i + 1] << 16) | (bytes[i + 2] << 8) | bytes[i + 3]) >>> 0;
  const png = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a].every((b, i) => bytes[i] === b)
    && String.fromCharCode(...bytes.slice(12, 16)) === 'IHDR';
  if (!png || bytes.length > TEASE_BYTES || word(16) < 1 || word(16) > 12 || word(20) < 1 || word(20) > 7) return null;
  return { from, hint, tease: 'data:image/png;base64,' + tease };
}

/**
 * When a look comes out (at 00:00 UTC of `from`), as the app says it (weeklylook.h): its day short and
 * long and its weekday in English words, in the order of the reader's country ("7 Dec", "Dec 7"), and
 * how far off it is in calendar days where it is read: {day, date, weekday, days, when}.
 */
export function comingDay(from, now = new Date(), language = (globalThis.navigator && globalThis.navigator.language) || '') {
  const release = new Date(from + 'T00:00:00Z');
  const region = (/^[A-Za-z]{2,3}(?:-[A-Za-z]{4})?[-_]([A-Za-z]{2})(?:$|[-_])/.exec(language) || [])[1];
  let locale = region ? 'en-' + region.toUpperCase() : 'en-GB';
  try {
    new Intl.DateTimeFormat(locale);
  } catch (e) {
    locale = 'en-GB';
  }
  const format = (o) => new Intl.DateTimeFormat(locale, { timeZone: 'UTC', ...o }).format(release);
  // The calendar day each moment falls on here
  const local = (t) => Date.UTC(t.getFullYear(), t.getMonth(), t.getDate());
  const days = now >= release ? 0 : Math.max(0, Math.round((local(release) - local(now)) / 86400000));
  return {
    day: format({ day: 'numeric', month: 'short' }),
    date: format({ weekday: 'long', day: 'numeric', month: 'long' }),
    weekday: format({ weekday: 'long' }),
    days,
    when: days === 0 ? 'today' : days === 1 ? 'tomorrow' : `in ${days} days`,
  };
}

/**
 * Whether a supporter key is valid now, checked here with the project's public key alone as the app
 * does (coplay/supporter.h): {valid, until} or {valid: false, why}.
 */
export async function checkSupporterKey(key, publicKey = SUPPORTER_PUBLIC_KEY, now = Date.now() / 1000) {
  const m = /^psrpt-s1\.([A-Za-z0-9_-]+)\.([A-Za-z0-9_-]+)$/.exec(String(key || '').trim());
  if (!m) return { valid: false, why: 'This is not a supporter key.' };
  let payload, sig, pub;
  try {
    payload = base64UrlDecode(m[1]);
    sig = base64UrlDecode(m[2]);
    pub = await crypto.subtle.importKey('raw', base64UrlDecode(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    return { valid: false, why: 'This browser cannot check supporter keys.' };
  }
  const text = new TextDecoder().decode(payload);
  const p = /^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/.exec(text);
  if (!p || sig.length !== 64) return { valid: false, why: 'This is not a supporter key.' };
  let good = false;
  try {
    good = await crypto.subtle.verify({ name: 'Ed25519' }, pub, sig, payload);
  } catch (e) {
    good = false;
  }
  if (!good) return { valid: false, why: 'This key was not made by the project.' };
  const exp = Number(p[2]);
  if (exp <= now) return { valid: false, why: 'This key has run out.', until: exp };
  return { valid: true, until: exp, id: p[1] };
}

export class Skins {
  /**
   * @param {Storage} storage where the choice, the purchases and the chosen skin's file are kept
   * @param {Function} fetcher fetch, or a stand-in for tests
   */
  constructor({ storage = globalThis.localStorage, fetcher = (...a) => fetch(...a), url = DEFAULT_LOOKS_URL, publicKey = SKIN_PUBLIC_KEY } = {}) {
    this.storage = storage;
    this.fetcher = fetcher;
    this.url = url;
    this.publicKey = publicKey;
    /** The released skins: {id, name, family, look, version, kofi}. */
    this.list = [];
    /** The skin of next week's look, ahead of its day: {from, hint, tease}, or null (nextSkinOf). */
    this.nextSkin = null;
    /** id -> the skin read and checked, and its file */
    this.files = new Map();
    this.supporter = false;
    this.problem = '';
    this.onChange = null;
  }

  get(key, fallback) {
    try {
      const v = this.storage.getItem(key);
      return v === null ? fallback : v;
    } catch (e) {
      return fallback;
    }
  }

  set(key, value) {
    try {
      if (value === null) this.storage.removeItem(key);
      else this.storage.setItem(key, value);
    } catch (e) {
      // kept for this visit only
    }
  }

  changed() {
    if (this.onChange) this.onChange();
  }

  /** "" (none), "colour:<free colour>" or "skin:<id>". */
  get mine() {
    return this.get(KEY_MINE, '');
  }

  setMine(value) {
    if (value && !value.startsWith('colour:') && !value.startsWith('skin:')) return;
    this.set(KEY_MINE, value || null);
    // The chosen skin's file goes along, so that it works at once next time, also offline
    if (value && value.startsWith('skin:')) {
      const f = this.files.get(value.slice(5));
      if (f) this.set(KEY_FILE, base64UrlEncode(f.bytes));
    }
    this.changed();
  }

  get owned() {
    try {
      const list = JSON.parse(this.get(KEY_OWNED, '[]'));
      return Array.isArray(list) ? list.filter((s) => typeof s === 'string') : [];
    } catch (e) {
      return [];
    }
  }

  isOwned(id) {
    return this.supporter || this.owned.includes(id);
  }

  /** Codes with skins to choose: [{code, end (its last four), left}]. */
  get credits() {
    let map = {};
    try {
      map = JSON.parse(this.get(KEY_CREDITS, '{}')) || {};
    } catch (e) {
      map = {};
    }
    return Object.entries(map).filter(([, left]) => Number(left) > 0).map(([code, left]) => ({ code, end: code.slice(-4), left: Number(left) }));
  }

  /** The browser's own owner token for codes (as each installation of the app has one), made once. */
  get owner() {
    let token = this.get(KEY_OWNER, '');
    if (!/^[A-Za-z0-9_-]{43}$/.test(token)) {
      token = base64UrlEncode(crypto.getRandomValues(new Uint8Array(32)));
      this.set(KEY_OWNER, token);
    }
    return token;
  }

  get supporterKey() {
    return this.get(KEY_SUPPORTER, '');
  }

  /** A supporter key typed in; '' takes it away. Says what it is. */
  async setSupporterKey(key) {
    const k = String(key || '').trim();
    if (!k) {
      this.set(KEY_SUPPORTER, null);
      this.supporter = false;
      this.changed();
      return { valid: false, why: '' };
    }
    const check = await checkSupporterKey(k);
    this.set(KEY_SUPPORTER, k);
    this.supporter = check.valid;
    this.changed();
    return check;
  }

  /** What a redeemed or chosen code holds: its skins are this browser's, its credits kept for later. */
  take(code, skins, credits) {
    const owned = this.owned;
    for (const id of skins || []) if (typeof id === 'string' && !owned.includes(id)) owned.push(id);
    this.set(KEY_OWNED, JSON.stringify(owned));
    let map = {};
    try {
      map = JSON.parse(this.get(KEY_CREDITS, '{}')) || {};
    } catch (e) {
      map = {};
    }
    if (credits > 0) map[code] = credits;
    else delete map[code];
    this.set(KEY_CREDITS, JSON.stringify(map));
    this.changed();
  }

  async post(fields) {
    const body = new URLSearchParams(Object.assign({ v: '1' }, fields));
    let r;
    try {
      r = await this.fetcher(this.url, { method: 'POST', body, headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
    } catch (e) {
      return { ok: false, error: 'The project\'s server could not be reached. Check your connection and try again.' };
    }
    let answer = null;
    try {
      answer = await r.json();
    } catch (e) {
      answer = null;
    }
    if (!answer || answer.ok !== true) return { ok: false, code: answer && answer.code, error: (answer && answer.error) || `The project's server answered with ${r.status}.` };
    return answer;
  }

  /** Redeems a code for this browser: its skins, its skins to choose, a membership's key. */
  async redeem(text) {
    const code = codeIn(text);
    if (!code) return { ok: false, error: 'That is not a code. A code has 16 letters and digits, like ABCD-EFGH-JKLM-NPQR in the e-mail of your order.' };
    const a = await this.post({ action: 'redeem', code, owner: this.owner });
    if (!a.ok) return a;
    this.take(code, a.skins, a.skin_credits || 0);
    if (a.member === 'active' && typeof a.key === 'string' && a.key) await this.setSupporterKey(a.key);
    return a;
  }

  /** Spends one of the code's skins to choose (by its last four) on this skin, for good. */
  async choose(end, id) {
    const c = this.credits.find((x) => x.end === end);
    if (!c) return { ok: false, error: 'This code has no skins left to choose.' };
    const a = await this.post({ action: 'choose', code: c.code, owner: this.owner, skin: id });
    if (a.ok) this.take(c.code, a.skins, a.skin_credits || 0);
    return a;
  }

  /** The released skins from the server, and what the codes with credits hold now. */
  async refresh() {
    this.supporter = this.supporterKey ? (await checkSupporterKey(this.supporterKey)).valid : false;
    let answer = null;
    try {
      const r = await this.fetcher(this.url + '?v=1', { cache: 'no-cache' });
      answer = await r.json();
    } catch (e) {
      answer = null;
    }
    if (!answer || answer.ok !== true) {
      this.problem = 'The skins could not be fetched. Check your connection and try again.';
      this.changed();
      return;
    }
    this.problem = '';
    // Only what the server lists is out: a look's skin comes with its look, never before
    this.list = (Array.isArray(answer.skins) ? answer.skins : [])
      .filter((s) => s && typeof s.id === 'string' && /^[a-z0-9][a-z0-9-]{0,39}$/.test(s.id))
      .map((s) => ({ id: s.id, name: String(s.name || s.id).slice(0, 60), family: String(s.family || 'own'), look: String(s.look || ''),
        version: Number(s.version) || 1, kofi: /^[a-z0-9]{1,40}$/.test(s.kofi || '') ? s.kofi : '' }));
    // The skin of next week's look: its tease, the look's day and hint, nothing that names it
    this.nextSkin = nextSkinOf(answer.next);
    this.changed();
    for (const c of this.credits) {
      this.post({ action: 'redeem', code: c.code, owner: this.owner }).then((a) => {
        if (a.ok) this.take(c.code, a.skins, a.skin_credits || 0);
      });
    }
  }

  /** A skin read and checked: {skin, bytes, ref}, or null; fetched once. */
  async file(id) {
    if (this.files.has(id)) return this.files.get(id);
    let bytes;
    try {
      const r = await this.fetcher(this.url + '?v=1&skin=' + encodeURIComponent(id));
      if (!r.ok) return null;
      bytes = new Uint8Array(await r.arrayBuffer());
    } catch (e) {
      return null;
    }
    return this.keep(id, bytes);
  }

  async keep(id, bytes) {
    const read = await readSkinFile(bytes, this.publicKey);
    if (!read.skin) return null;
    const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
    const f = { skin: read.skin, bytes, ref: { hash: digest.slice(0, 8), size: bytes.length, valid: true } };
    this.files.set(id, f);
    this.changed();
    return f;
  }

  /**
   * One's own look for a session: {kind: 0 none, 1 a free colour, 2 a skin, colour, skin: {ref, data}}.
   * A skin only when it is this browser's and its file the project's.
   */
  async ownLook() {
    const mine = this.mine;
    if (mine.startsWith('colour:')) return { kind: 1, colour: mine.slice(7) };
    if (!mine.startsWith('skin:')) return { kind: 0 };
    const id = mine.slice(5);
    if (!this.supporter && this.supporterKey) this.supporter = (await checkSupporterKey(this.supporterKey)).valid;
    if (!this.isOwned(id)) return { kind: 0 };
    let f = this.files.get(id);
    if (!f) {
      const kept = this.get(KEY_FILE, '');
      if (kept) {
        try {
          f = await this.keep(id, base64UrlDecode(kept));
        } catch (e) {
          f = null;
        }
      }
    }
    if (!f) f = await this.file(id);
    if (!f || f.skin.id !== id) return { kind: 0 };
    return { kind: 2, skin: { ref: f.ref, data: f.bytes } };
  }
}
