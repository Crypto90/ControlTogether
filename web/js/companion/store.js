// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the app told the companion, and what this browser keeps of the apps it knows (docs/companion.md). No drawing
// here: app.js asks for a part, and is told which ones changed.

import { base64UrlDecode, base64UrlEncode } from '../bytes.js';

/** So many messages of the viewers' chat, as the app keeps itself. */
const CHAT_MOST = 200;

/** The parts of the state, each as the app sent it last. */
export class Store {
  /** `changed(name)`: a part came, "chat.lines" for the viewers' messages. */
  constructor(changed) {
    this.changed = changed || (() => {});
    this.now = () => performance.now();
    this.clear();
  }

  clear() {
    this.parts = {};
    this.at = {};
    this.lines = [];
  }

  get(name) {
    const part = this.parts[name];
    return part === undefined ? null : part;
  }

  /** Milliseconds since a part came: a clock in it went on that long. */
  age(name) {
    return name in this.at ? this.now() - this.at[name] : 0;
  }

  /** A message of the app; false for one that is not the state's. */
  take(message) {
    if (message.t === 'set' && typeof message.name === 'string') {
      if (message.value === null || message.value === undefined) delete this.parts[message.name];
      else this.parts[message.name] = message.value;
      this.at[message.name] = this.now();
      this.changed(message.name);
      return true;
    }
    if (message.t === 'chat') {
      this.takeChat(message);
      return true;
    }
    return false;
  }

  takeChat({ add, drop, all }) {
    const gone = new Set(drop || []);
    let lines = all ? [] : this.lines.filter((m) => !gone.has(m.key));
    for (const m of add || []) {
      if (!m || typeof m.key !== 'string') continue;
      const i = lines.findIndex((l) => l.key === m.key); // hidden, or shown again
      if (i < 0) lines.push(m);
      else lines[i] = m;
    }
    if (lines.length > CHAT_MOST) lines = lines.slice(-CHAT_MOST);
    this.lines = lines;
    this.changed('chat.lines');
  }
}

const KEPT = 'ct-companion';

/**
 * The apps this browser is let in at: {key, meet, stun, id, token, app}, the last used first. The token is as good as the
 * app's "yes": it stays here, in this browser's own storage, and "Forget" at the app ends it.
 */
export class KnownApps {
  constructor(storage) {
    this.storage = storage;
    try {
      const list = JSON.parse(storage.getItem(KEPT) || '[]');
      this.list = Array.isArray(list) ? list.filter((a) => a && [a.key, a.id, a.token].every((v) => v && typeof v === 'string')) : [];
    } catch {
      this.list = [];
    }
  }

  save() {
    try {
      this.storage.setItem(KEPT, JSON.stringify(this.list));
    } catch { /* a private window: known until it is closed */ }
  }

  find(secret) {
    const key = base64UrlEncode(secret);
    return this.list.find((a) => a.key === key) || null;
  }

  /** Was let in: remembered, and the first from now on. */
  keep({ secret, meetUrl, stun, id, token, app }) {
    const key = base64UrlEncode(secret);
    const before = this.list.find((a) => a.key === key);
    this.list = [{ key, meet: meetUrl, stun, id, token, app: app || (before && before.app) || '' }, ...this.list.filter((a) => a.key !== key)];
    this.save();
  }

  forget(key) {
    this.list = this.list.filter((a) => a.key !== key);
    this.save();
  }

  /** What CompanionLink wants of a kept one. */
  static options(kept) {
    return { secret: base64UrlDecode(kept.key), meetUrl: kept.meet, stun: kept.stun, id: kept.id, token: kept.token, code: '' };
  }
}

/** What this device is, by what its browser says: for the question at the app and the list there. */
export function deviceOf(nav) {
  const ua = String(nav.userAgent || '');
  const touch = (nav.maxTouchPoints || 0) > 1;
  if (/iPhone|iPod/.test(ua)) return { name: 'iPhone', kind: 'phone' };
  // An iPad says it is a Mac, only a Mac has no touch screen
  if (/iPad/.test(ua) || (/Macintosh/.test(ua) && touch)) return { name: 'iPad', kind: 'tablet' };
  if (/Android/.test(ua)) return /Mobile/.test(ua) ? { name: 'Android phone', kind: 'phone' } : { name: 'Android tablet', kind: 'tablet' };
  if (/CrOS/.test(ua)) return { name: 'Chromebook', kind: 'computer' };
  if (/Windows/.test(ua)) return { name: 'Windows browser', kind: 'computer' };
  if (/Macintosh/.test(ua)) return { name: 'Mac browser', kind: 'computer' };
  if (/Linux/.test(ua)) return { name: 'Linux browser', kind: 'computer' };
  return { name: 'Browser', kind: 'computer' };
}
