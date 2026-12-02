// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Friends' news for the phone, tablet and TV apps while they are closed or in the background
// (mobile/): the app wakes now and then and runs the page headless (friends.html?check, through
// ../friendsapp.js), which looks into its inboxes once, as the panel's client does on every
// poll, and tells the app what came, for the system's notifications. The keys live in the page's
// storage, so only the page can read the inboxes; the friends server learns nothing new from it
// (the same requests as any poll).
//
// What a check does not do: put a status (nobody sees the player come online because the phone
// looked), publish the card, or keep the panel's timers. Muted chats give nothing, unless a
// message names the player (the client's own rule); Busy gives nothing at all, as in the app.
// A friend who hosts is told once per stretch of hosting: the friends who hosted at the last look
// are kept (HOSTING_KEY), since a check starts without the statuses it saw before.

import { tagFor } from './push.js';
import { newsCount, notifyText } from './view.js';

/** Kept in localStorage: the friends who were hosting at the last look (fp -> when it was seen). */
export const HOSTING_KEY = 'psrpt.check.hosting';
/** A notification of a chat shows at most this many of its new messages, the newest last. */
export const MAX_LINES = 6;

/**
 * One notification, as the page's and the desktop's say it (view.js notifyText): `kind`
 * ("message", "request" or "hosting"), `chat` (what a click opens: a chat, a friend who hosts,
 * or "" for the lists), `tag` (one per chat: a newer one takes the older one's place), `title`,
 * `body`, and for messages `mention` (it names the player).
 */
export function noteFor(kind, detail, o = {}) {
  const d = detail || {};
  const { title, body } = notifyText(kind, d, { group: o.group || '', words: o.words !== false });
  const chat = kind === 'message' ? String(d.chat || '') : kind === 'hosting' ? String(d.fp || '') : '';
  const note = { kind, chat, tag: tagFor(kind, chat), title, body };
  if (kind === 'message') note.mention = d.mention === true;
  return note;
}

/**
 * What one look found, as notifications: one per chat (its new messages as lines, newest last,
 * `count` how many), one per friend request, one per friend who started hosting (not one who
 * hosted at the last look already). Nothing while the player is Busy.
 * @param {Array<{kind: string, detail: object}>} events what the client told, in order
 * @param {object} o
 * @param {(chat: string) => string} [o.groupName] a group's name, "" for a chat with a friend
 * @param {boolean} [o.words] notifications show the words (as the app's: true)
 * @param {boolean} [o.busy] the player is Busy
 * @param {object} [o.hosting] the friends who hosted at the last look (fp -> ms)
 * @param {number} [o.now]
 * @returns {{items: object[], hosting: object}} the notifications, and who hosts now (to keep)
 */
export function summarize(events, o = {}) {
  const now = o.now ?? Date.now();
  const before = o.hosting && typeof o.hosting === 'object' ? o.hosting : {};
  const hosting = {};
  const items = [];
  const byTag = new Map();
  for (const e of events || []) {
    const d = (e && e.detail) || {};
    if (e.kind === 'hosting') {
      const fp = String(d.fp || '');
      if (!fp) continue;
      // Hosting since before the last look: told then (or seen in the app)
      const told = Object.prototype.hasOwnProperty.call(before, fp);
      hosting[fp] = told ? before[fp] : now;
      if (told || o.busy) continue;
    } else if (o.busy || (e.kind !== 'message' && e.kind !== 'request')) {
      continue;
    }
    const group = e.kind === 'message' && o.groupName ? o.groupName(String(d.chat || '')) : '';
    const note = noteFor(e.kind, d, { group, words: o.words });
    const same = byTag.get(note.tag);
    if (same && e.kind === 'message') {
      // Another message of the same chat: one notification with its lines
      same.lines = [...same.lines, note.body].slice(-MAX_LINES);
      same.body = note.body;
      same.count += 1;
      same.mention = same.mention || note.mention;
      continue;
    }
    if (same) {
      // A second request (or a friend hosting twice in one look): the newest says it
      Object.assign(same, note, { lines: [note.body], count: 1 });
      continue;
    }
    const item = { ...note, lines: [note.body], count: 1 };
    byTag.set(note.tag, item);
    items.push(item);
  }
  return { items, hosting };
}

/** The friends who hosted at the last look, as kept; {} if nothing (or nothing readable) is kept. */
export function readHosting(storage) {
  try {
    const v = JSON.parse((storage && storage.getItem(HOSTING_KEY)) || '{}');
    return v && typeof v === 'object' && !Array.isArray(v) ? v : {};
  } catch (e) {
    return {};
  }
}

export function keepHosting(storage, hosting) {
  try {
    if (storage) storage.setItem(HOSTING_KEY, JSON.stringify(hosting || {}));
  } catch (e) {
    // not kept: a friend who still hosts is told once more next time
  }
}

/**
 * A friend started hosting while the app looked itself (the panel): the next check in the
 * background does not tell it again.
 */
export function sawHosting(storage, fp, now = Date.now()) {
  if (!fp) return;
  const hosting = readHosting(storage);
  if (Object.prototype.hasOwnProperty.call(hosting, fp)) return;
  hosting[fp] = now;
  keepHosting(storage, hosting);
}

/**
 * One look into the inboxes with a client of its own.
 * @param {object} o
 * @param {import('./client.js').FriendsClient} o.client made with `timers: false`, not started
 * @param {object} o.store where the friends are kept (./store.js)
 * @param {string} [o.name] the player's name, which mentions in muted chats are found by (the
 *   card is never put from here, so the picture is not needed)
 * @param {object} [o.hosting] the friends who hosted at the last look (readHosting)
 * @param {boolean} [o.words]
 * @returns {Promise<{state: string, items: object[], hosting: object, news: number}>} state:
 *   "ok", "off" (friends are not on here), "elsewhere" (the app's own Friends have them now:
 *   they tell it themselves) or "unreadable"
 */
export async function checkOnce(o) {
  const { client } = o;
  const events = [];
  for (const kind of ['message', 'request', 'hosting']) {
    client.addEventListener(kind, (e) => events.push({ kind, detail: e.detail }));
  }
  const hosting = o.hosting && typeof o.hosting === 'object' ? o.hosting : {};
  // Only the name: setProfile puts nothing while the client has no state yet
  await client.setProfile(String(o.name || ''));
  await client.setStorage(o.store);
  if (!client.enabled) {
    const problem = String(client.problem || '');
    const state = /another tab/.test(problem) ? 'elsewhere' : problem ? 'unreadable' : 'off';
    return { state, items: [], hosting, news: 0 };
  }
  await client.refresh();
  // What the notes set going (answers, sender keys, the state on disk) ends before the page goes
  await client.idle();
  const { items, hosting: now } = summarize(events, {
    groupName: (chat) => {
      const g = client.group(chat);
      return g ? String(g.name || '') : '';
    },
    words: o.words,
    busy: client.myState === 'busy',
    hosting,
  });
  return { state: 'ok', items, hosting: now, news: newsCount(client) };
}
