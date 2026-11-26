// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Notifications from friends while the page is closed, and nothing else (docs/friends.md,
// "Web only"). The page has no service worker on purpose: it must be the newest every time it
// is opened, which the host's app counts on. This one only takes push messages and leaves
// loading the page alone: it has no fetch handler, keeps nothing in a cache and loads nothing.
// The page registers it only when the player switches notifications on (General), and removes
// it again when they switch them off.
//
// What a push brings is sealed for this browser alone (Web Push, RFC 8291): which friend's
// device wrote (the fingerprint the friends server sees on every note anyway), or which group's
// box got a message, or that a friend request came. It never says what: the messages stay sealed
// until the page opens them. So the notification says who wrote and where, as the app's does
// ("Mara", "Mara in Friday racing"), with the names this browser keeps for its friends; a click
// opens that chat. A friends server of an older version pushes nothing along: then it says
// only that something is new, and a click shows the friends.

const TITLE = 'PSRemotePlayTogether';
const TEXT = 'Something new from your friends';
const TAG = 'psrpt-friends';
/** What a push from a friend or a group says: it tells who and where, not whether it is a message. */
const CHAT_TEXT = 'Something new in your chat';
const ICON = 'img/icon-192.png';

/**
 * WebKit (Safari, a page on an iPhone's home screen) takes push messages away from a page that
 * does not show a notification for each one; the others need none while the page is in front.
 */
function mustShow(ua) {
  return /AppleWebKit/.test(ua) && !/Chrome|Chromium|Android/.test(ua);
}

const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const obj = (v) => (isObject(v) ? v : {});
const str = (v) => (typeof v === 'string' ? v : '');

/**
 * The friends as the page keeps them (js/friends/store.js: one record in IndexedDB), only read;
 * null if there are none. A database that is not there is left not there.
 */
function readState() {
  return new Promise((resolve) => {
    const idb = self.indexedDB;
    let request;
    try {
      request = idb ? idb.open('psrpt-friends') : null;
    } catch (e) {
      request = null;
    }
    if (!request) {
      resolve(null);
      return;
    }
    // There is none: nothing is made here (the open fails, and nothing is read)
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
        const get = db.transaction('state', 'readonly').objectStore('state').get('state');
        get.onsuccess = () => done(get.result);
        get.onerror = () => done(null);
      } catch (e) {
        done(null);
      }
    };
  });
}

/** Whether a chat is muted on this browser now (its "mute": until when, ms since 1970). */
function muted(chat, now) {
  const until = Number(obj(chat).mute);
  return Number.isFinite(until) && until > now;
}

/**
 * What a notification says for a push: {title, body, tag, chat, silent}. `note` is what the
 * push brought ({k: "m", f} a friend's device wrote, {k: "g", b, f} a message in a group's
 * box, {k: "r"} a friend request), `state` the friends this browser keeps. One notification
 * per chat (its tag): a newer one takes the older one's place. A muted chat's comes without
 * sound, since a browser has to show one for each push.
 */
function describe(note, state, now) {
  const generic = { title: TITLE, body: TEXT, tag: TAG, chat: '', silent: false };
  if (!isObject(note)) return generic;
  if (note.k === 'r') return { title: 'Friend request', body: 'Somebody wants to be your friend.', tag: 'psrpt-request', chat: '', silent: false };
  if (!isObject(state)) return generic;
  const friends = obj(state.friends);
  const chats = obj(state.chats);
  const from = str(note.f);
  const friend = from && Object.prototype.hasOwnProperty.call(friends, from) ? obj(friends[from]) : null;
  if (note.k === 'g') {
    const groups = obj(state.groups);
    const box = str(note.b);
    const id = box ? Object.keys(groups).find((gid) => str(obj(groups[gid]).box) === box && obj(groups[gid]).left !== true) : '';
    if (!id) return generic;
    const g = obj(groups[id]);
    if (friend && friend.state === 'blocked') return generic;
    const who = str(friend && friend.name) || str(obj(g.names)[from]) || 'A friend';
    return { title: `${who} in ${str(g.name) || 'a group'}`, body: CHAT_TEXT, tag: `psrpt-chat-${id}`, chat: id, silent: muted(chats[id], now) };
  }
  if (note.k === 'm') {
    // Somebody who is no friend (yet), or blocked: nothing named
    if (!friend || friend.state === 'blocked') return generic;
    return { title: str(friend.name) || 'A friend', body: CHAT_TEXT, tag: `psrpt-chat-${from}`, chat: from, silent: muted(chats[from], now) };
  }
  return generic;
}

async function onPush(data) {
  let note = null;
  try {
    note = data ? data.json() : null;
  } catch (e) {
    // an empty push (an older friends server), or one this page cannot read
    note = null;
  }
  const scope = self.registration.scope;
  const windows = await self.clients.matchAll({ type: 'window', includeUncontrolled: true });
  // A page that is open fetches what is new at once (and says it itself, in the same notification's place)
  for (const w of windows) {
    if (w.url.startsWith(scope)) w.postMessage({ type: 'psrpt-push' });
  }
  if (!mustShow(self.navigator ? self.navigator.userAgent : '')) {
    // The page is open and in front: it shows what is new itself
    if (windows.some((w) => w.focused && w.visibilityState === 'visible')) return;
  }
  const n = describe(note, await readState(), Date.now());
  await self.registration.showNotification(n.title, {
    body: n.body,
    tag: n.tag,
    icon: ICON,
    badge: ICON,
    silent: n.silent,
    data: { chat: n.chat },
  });
}

async function onClick(notification) {
  const chat = str(obj(notification && notification.data).chat);
  const scope = self.registration.scope;
  const windows = await self.clients.matchAll({ type: 'window', includeUncontrolled: true });
  const open = windows.find((w) => w.url.startsWith(scope));
  if (open) {
    // The page that is there already: in front, with the friends panel open (at that chat)
    await open.focus();
    open.postMessage(chat ? { type: 'psrpt-friends', chat } : { type: 'psrpt-friends' });
    return;
  }
  await self.clients.openWindow(scope + (chat ? `#friends=${chat}` : '#friends'));
}

self.addEventListener('push', (event) => {
  event.waitUntil(onPush(event.data));
});

self.addEventListener('notificationclick', (event) => {
  event.notification.close();
  event.waitUntil(onClick(event.notification));
});
