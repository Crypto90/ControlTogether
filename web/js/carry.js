// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a browser kept of the page at its old address, brought over once. From 0.7.0 to 0.9.0 the
// page's main address was https://play.gamernova.net/; from 0.9.1 it is
// https://play.controltogether.com/ (./servers.js), and the old one stays as the fallback for good.
// A browser keeps a page's data per address (its origin), so whoever used the old address would
// start empty at the new one. This brings it over with one click, inside the browser: nothing of
// it goes to a server (docs/web-guests.md, "The page's two addresses").
//
// How:
// 1. The page at the new address (./carryoffer.js) opens carry.html of the old address as a small
//    window of its own, with a word made for this one try after the "#" (which no server sees). A
//    top-level window, because only that sees the old address's own storage: Chrome, Safari and
//    Firefox give a hidden frame of another address an empty storage of its own (partitioned).
// 2. That window (./carrypage.js) reads what the page kept at the old address and hands it to the
//    window that opened it with postMessage, for the new address's origin only (the browser
//    delivers it to no other), with the word.
// 3. The new address takes it only from that window, from the old origin, with its word, once. It
//    says so to the window, which closes.
// The old address keeps all of it, and stays usable.
//
// What comes over:
// - The friends: what a backup or "Link another device" carries (friendsBundle() in
//   ./friends/client.js, as JSON): the identity's two key pairs (made exportable for exactly
//   this), friends, chats, groups and the friends settings. This browser becomes one more device
//   of the identity at the new address, with device keys of its own made there. The old address's
//   device keys and conversations are not exportable and stay where they are: two addresses that
//   were the same device would use the same message keys.
// - What the page keeps in localStorage under "psrpt.": the name and picture, the recent sessions
//   (put together with the ones kept here), Controllers, General, Voice & webcam, the controller
//   skin and the supporter key, the display's arrangements, the keyboard as a controller.
// Not: the camera and microphone chosen (a browser gives every address other names for its
// devices), what a browser allows per address (camera, microphone, notifications: it asks again),
// what is kept for one tab only (sessionStorage), and notifications for a closed page (a push
// subscription belongs to its address; it is made anew when notifications go on here).

/** The page at the old address that reads and hands over (web/carry.html). */
export const CARRY_PAGE = 'carry.html';
export const CARRY_VERSION = 1;
/** Old address -> new: what was kept there. */
export const CARRY_TYPE = 'psrpt-carry';
/** New address -> old: taken, the window can close. */
export const TAKEN_TYPE = 'psrpt-carry-taken';
/** Kept at the new address once it is done (or there was nothing, or the player did not want it): no offer any more. */
export const CARRY_KEY = 'psrpt.carry';
/** What the page keeps under this prefix in localStorage comes over. */
const PREFIX = 'psrpt.';
/**
 * Not brought over: whether friends are on (the friends say that themselves once they are here),
 * the device ids of the camera and the microphone (they differ per address), and this file's own.
 */
export const NOT_CARRIED = new Set([CARRY_KEY, 'psrpt.friends', 'psrpt.micDevice', 'psrpt.cameraDevice']);
/** Recent sessions: put together with the ones of the new address (./recent.js). */
const RECENT = 'psrpt.recent';
const MAX_RECENT = 8;
/** At most this much: a localStorage holds about 5 MB per address; the friends keep at most 500 messages a chat. */
const MAX_KEYS = 400;
const MAX_KEPT_CHARS = 5 * 1024 * 1024;
const MAX_FRIENDS_CHARS = 64 * 1024 * 1024;
const NONCE = /^[A-Za-z0-9_-]{22}$/;
const KEY = /^psrpt\.[A-Za-z0-9_.-]{1,80}$/;

function isObject(v) {
  return v !== null && typeof v === 'object' && !Array.isArray(v);
}

function originOf(url) {
  try {
    const u = new URL(url);
    return u.protocol === 'https:' || u.protocol === 'http:' ? u.origin : '';
  } catch (e) {
    return '';
  }
}

/**
 * The two addresses: from (the old one, which hands over) and to (the new one, which takes), as
 * origins; null if there is nothing to bring over (a build whose page has only one address).
 */
export function carryOrigins(pageUrl, oldPageUrl) {
  const to = originOf(pageUrl);
  const from = originOf(oldPageUrl);
  return to && from && to !== from ? { from, to } : null;
}

/** A word for one try, 16 random bytes in base64url. */
export function newNonce(random = (n) => globalThis.crypto.getRandomValues(new Uint8Array(n))) {
  const bytes = random(16);
  let s = '';
  for (const b of bytes) s += String.fromCharCode(b);
  return btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

/** Whether a word is one this file makes. */
export function isNonce(text) {
  return typeof text === 'string' && NONCE.test(text);
}

/** The window at the old address for one try. */
export function carryUrl(oldPageUrl, nonce) {
  return new URL(CARRY_PAGE, oldPageUrl).href + '#' + nonce;
}

function get(storage, key) {
  try {
    return storage.getItem(key);
  } catch (e) {
    return null;
  }
}

/**
 * Whether the page at this address offers to bring things over: only at the new address, not in
 * a frame, while friends are off here (they cannot be two identities) and nothing was brought
 * over, found missing or turned down before.
 */
export function offersCarry({ origin, framed, storage, origins }) {
  if (!origins || origin !== origins.to || framed) return false;
  try {
    // A storage the browser blocks for this page could keep nothing that came over
    return storage.getItem(CARRY_KEY) === null && storage.getItem('psrpt.friends') !== '1';
  } catch (e) {
    return false;
  }
}

/** What the page kept in localStorage that comes over: { key: text }. */
export function readKept(storage) {
  const kept = {};
  let count = 0;
  let chars = 0;
  let n = 0;
  try {
    n = storage.length;
  } catch (e) {
    return kept;
  }
  for (let i = 0; i < n; i++) {
    let key = null;
    try {
      key = storage.key(i);
    } catch (e) {
      key = null;
    }
    if (typeof key !== 'string' || !key.startsWith(PREFIX) || !KEY.test(key) || NOT_CARRIED.has(key)) continue;
    const value = get(storage, key);
    if (typeof value !== 'string') continue;
    if (count + 1 > MAX_KEYS || chars + key.length + value.length > MAX_KEPT_CHARS) break;
    kept[key] = value;
    count++;
    chars += key.length + value.length;
  }
  return kept;
}

/**
 * The message the window at the old address sends. friends: friendsBundle() as JSON, or "" if
 * friends are off there; missed: there are friends there, but their keys could not be read.
 */
export function carryMessage(nonce, kept, friends, missed = false) {
  return { type: CARRY_TYPE, v: CARRY_VERSION, nonce, kept, friends: friends || '', missed: !!missed };
}

/** The answer of the new address. */
export function takenMessage(nonce) {
  return { type: TAKEN_TYPE, v: CARRY_VERSION, nonce };
}

/**
 * What a message from the old address carries, if it is one for this try: { kept, friends, missed },
 * with only keys this file brings over and texts in them; null for anything else.
 */
export function readCarry(data, nonce) {
  if (!isObject(data) || data.type !== CARRY_TYPE || data.v !== CARRY_VERSION || !isNonce(nonce) || data.nonce !== nonce) return null;
  if (!isObject(data.kept) || typeof data.friends !== 'string' || data.friends.length > MAX_FRIENDS_CHARS) return null;
  const kept = {};
  let count = 0;
  let chars = 0;
  for (const [key, value] of Object.entries(data.kept)) {
    if (!KEY.test(key) || NOT_CARRIED.has(key) || typeof value !== 'string') continue;
    if (++count > MAX_KEYS || (chars += key.length + value.length) > MAX_KEPT_CHARS) return null;
    kept[key] = value;
  }
  return { kept, friends: data.friends, missed: data.missed === true && !data.friends };
}

/** Whether an answer of the new address is the one for this try. */
export function isTaken(data, nonce) {
  return isObject(data) && data.type === TAKEN_TYPE && data.v === CARRY_VERSION && isNonce(nonce) && data.nonce === nonce;
}

/** Whether anything came over at all. */
export function isEmpty(carry) {
  return !carry || (!carry.friends && !carry.missed && Object.keys(carry.kept).length === 0);
}

function recentList(text) {
  try {
    const list = JSON.parse(text || '[]');
    return Array.isArray(list) ? list.filter(isObject) : [];
  } catch (e) {
    return [];
  }
}

/**
 * The recent sessions of both addresses as one list, as ./recent.js keeps it: newest first, an
 * invite once (the newer one wins), at most eight. Whatever does not read as an entry stays out;
 * recent.js checks every entry again when it reads the list.
 */
export function mergeRecent(here, there) {
  const all = [...recentList(here), ...recentList(there)].filter((e) => typeof e.invite === 'string' && e.invite.trim());
  all.sort((a, b) => (Number.isFinite(b.joined) ? b.joined : 0) - (Number.isFinite(a.joined) ? a.joined : 0));
  const seen = new Set();
  const out = [];
  for (const e of all) {
    const invite = e.invite.trim();
    if (seen.has(invite)) continue;
    seen.add(invite);
    out.push(e);
    if (out.length === MAX_RECENT) break;
  }
  return JSON.stringify(out);
}

/**
 * Puts what came over into this address's localStorage: each key as it was at the old address
 * (the player asked for those), the recent sessions of both put together. The same again gives
 * the same, so a try can be repeated. Returns how many keys were written; false if the storage
 * took none of them (full, or blocked).
 */
export function writeKept(storage, kept) {
  let written = 0;
  let failed = 0;
  for (const [key, value] of Object.entries(kept)) {
    if (!KEY.test(key) || NOT_CARRIED.has(key) || typeof value !== 'string') continue;
    const next = key === RECENT ? mergeRecent(get(storage, key), value) : value;
    try {
      storage.setItem(key, next);
      written++;
    } catch (e) {
      failed++;
    }
  }
  return failed && !written ? false : written;
}

/** What came over, for the line that says so: the name, how many recent sessions and settings, whether friends. */
export function summary(carry) {
  const kept = carry ? carry.kept : {};
  const keys = Object.keys(kept);
  const recent = RECENT in kept ? recentList(kept[RECENT]).length : 0;
  const settings = keys.filter((k) => k !== RECENT && k !== 'psrpt.name' && k !== 'psrpt.avatar').length;
  return {
    name: typeof kept['psrpt.name'] === 'string' ? kept['psrpt.name'].trim().slice(0, 32) : '',
    picture: 'psrpt.avatar' in kept,
    recent,
    settings,
    friends: !!(carry && carry.friends),
    missed: !!(carry && carry.missed),
  };
}

/** The words for what came over: "your name and picture, 3 recent sessions, your friends and chats and your settings". */
export function summaryText(s) {
  const parts = [];
  if (s.name && s.picture) parts.push('your name and picture');
  else if (s.name) parts.push('your name');
  else if (s.picture) parts.push('your picture');
  if (s.friends) parts.push('your friends and chats');
  if (s.recent) parts.push(s.recent === 1 ? '1 recent session' : `${s.recent} recent sessions`);
  if (s.settings) parts.push('your settings');
  if (!parts.length) return '';
  return parts.length === 1 ? parts[0] : `${parts.slice(0, -1).join(', ')} and ${parts.at(-1)}`;
}

/**
 * The friends as the page keeps them at this address (./friends/store.js: one record in IndexedDB),
 * only read: null if there are none. A database that is not there is not made (as push-sw.js reads it).
 */
export function readFriendsState(idb = globalThis.indexedDB, name = 'psrpt-friends') {
  return new Promise((resolve) => {
    let request = null;
    try {
      request = idb ? idb.open(name) : null;
    } catch (e) {
      request = null;
    }
    if (!request) {
      resolve(null);
      return;
    }
    // There is none: the open fails, and nothing is made
    request.onupgradeneeded = () => {
      try {
        request.transaction.abort();
      } catch (e) {
        // aborted already
      }
    };
    request.onerror = () => resolve(null);
    request.onblocked = () => resolve(null);
    request.onsuccess = () => {
      const db = request.result;
      const done = (value) => {
        try {
          db.close();
        } catch (e) {
          // closed already
        }
        resolve(isObject(value) ? value : null);
      };
      try {
        if (!db.objectStoreNames.contains('state')) {
          done(null);
          return;
        }
        const read = db.transaction('state', 'readonly').objectStore('state').get('state');
        read.onsuccess = () => done(read.result);
        read.onerror = () => done(null);
      } catch (e) {
        done(null);
      }
    };
  });
}
