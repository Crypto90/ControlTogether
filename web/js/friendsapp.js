// Friends in the phone, tablet and TV apps (friends.html, mobile/): the page's panel, filling the
// app's screen, with the app around it. What the app and the panel say to each other:
//
//   panel -> app  {type: 'ready', secure}        the panel is up (secure: WebCrypto is there)
//                 {type: 'fetch', id, url, body}  a request to the friends server: the app sends it
//                                                 without a page's Origin, as the desktop app does,
//                                                 and answers with ctFetchDone(id, status, text)
//                 {type: 'join', invite, web, title, name}  Join on a friend who hosts
//                 {type: 'count', news, online, on}  what the Friends buttons show (on: friends are
//                                                 on here, which the app's checks in the background need;
//                                                 left out while a check holds them)
//                 {type: 'event', kind, name, text, title, group, chat, note}  a request, a message, a
//                                                 friend hosting; note: the system's notification for it
//                                                 (friends/check.js noteFor), for an app in the background
//                 {type: 'checked', state}        ctFriends.check() is done (its news came as events)
//                 {type: 'close'}                 the panel was closed
//   app -> panel  ctFriends.show(chat), .showLink(link), .setProfile(name, jpegBase64), .setPlaying(game | null),
//                 .setHosting(card | null) (the session the app hosts: {invite, web, title, host, game, cover,
//                 console, policy, control, players, max, talk, locked}; friends see it in the status and
//                 join from there while there is room, and it goes into chats with Invite),
//                 .check() (a look at the inboxes now: the app was woken in the background)
//
// friends.html?check: no panel, one look at the inboxes for an app that is closed or in the
// background (friends/check.js). The app makes a web view without a window for it, and:
//
//   page -> app   {type: 'ready', check: true, secure}
//                 {type: 'fetch', ...}            as above
//                 {type: 'checked', state, items, news}  what came (items: the notifications)
//   app -> page   ctFriendsCheck.run(name)

import { FriendsPanel } from './friends/panel.js';
import { FriendsClient } from './friends/client.js';
import { checkOnce, keepHosting, noteFor, readHosting, sawHosting } from './friends/check.js';
import { IndexedDbStore } from './friends/store.js';
import { guestActivity, hostActivity, hostedRoom } from './friends/view.js';

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

// Requests through the app
let seq = 0;
const waiting = new Map();
window.ctFetchDone = (id, status, text) => {
  const done = waiting.get(id);
  if (!done) return;
  waiting.delete(id);
  done.resolve({ ok: status >= 200 && status < 300, status, text: async () => text });
};

function appFetch(url, init = {}) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    post({ type: 'fetch', id, url: String(url), body: typeof init.body === 'string' ? init.body : String(init.body || '') });
    setTimeout(() => {
      if (waiting.delete(id)) reject(new Error('The friends server did not answer.'));
    }, 20000);
  });
}

function bytes(base64) {
  if (!base64) return null;
  const s = atob(base64);
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
}

function storage() {
  try {
    return window.localStorage;
  } catch (e) {
    return null;
  }
}

const secure = !!(window.isSecureContext && window.crypto && window.crypto.subtle);

function startPanel() {
  let panel = null;
  // A look in the background (friends.html?check) holds the friends for a few seconds: they come
  // here once it is done, instead of saying that another tab has them
  let again = 0;
  const takeBack = () => {
    if (again || !panel || panel.fr.enabled || !/another tab/.test(panel.fr.problem)) return;
    again = setTimeout(() => {
      again = 0;
      panel.fr.setStorage(new IndexedDbStore());
    }, 2000);
  };
  panel = new FriendsPanel({
    fetch: appFetch,
    onJoin: (card, name) => post({ type: 'join', invite: card.invite || '', web: card.web || '', title: card.title || '', name: name || '' }),
    onCount: (news, online) => {
      takeBack();
      const count = { type: 'count', news, online };
      // While a look in the background holds them, whether friends are on is not known here
      if (panel && !/another tab/.test(panel.fr.problem)) count.on = panel.fr.enabled;
      post(count);
    },
    onEvent: (kind, detail, more) => post({
      type: 'event', kind,
      name: (detail && detail.name) || '', text: (detail && detail.text) || '', title: (detail && detail.title) || '',
      group: (more && more.group) || '',
      chat: kind === 'message' ? String((detail && detail.chat) || '') : kind === 'hosting' ? String((detail && detail.fp) || '') : '',
      note: noteFor(kind, detail, { group: (more && more.group) || '', words: true }),
    }),
    onClose: () => post({ type: 'close' }),
    notifyWords: () => true,
    // The phone and tablet apps host sessions (the TV's too): friends may join them from the status
    hosts: true,
  });
  // A friend who starts hosting while the app looks: the checks in the background do not tell it again
  panel.fr.addEventListener('hosting', (e) => sawHosting(storage(), e.detail && e.detail.fp));

  window.ctFriends = {
    show: (chat) => panel.show(chat || ''),
    showLink: (link) => panel.showLink(link),
    setProfile: (name, jpegBase64) => panel.setProfile(name, bytes(jpegBase64)),
    setActivity: (text) => panel.setActivity(text || ''),
    /** In a friend's session (the game's name, or empty), as the page and the desktop app say it; null: in none. */
    setPlaying: (game) => {
      panel.setHosted(null);
      panel.setActivity(game === null ? '' : guestActivity(game || ''));
    },
    /** Hosting (the session's card, as the desktop app's), or null: no longer. */
    setHosting: (card) => {
      const c = card && typeof card === 'object' && card.invite ? card : null;
      // Invite works whenever the app hosts (as the desktop's); the status lets friends join while there is room and it is open
      const { locked, ...invite } = c || {};
      panel.setHosted(c ? invite : null);
      panel.setActivity(c ? hostActivity(c) : '', c ? hostedRoom(c) : null);
    },
    /** A look at the inboxes now (the app was woken in the background): what came goes out as events. */
    check: async () => {
      let state = 'off';
      try {
        await panel.start();
        if (panel.fr.enabled) {
          await panel.fr.refresh();
          await panel.settled(20000);
          state = 'ok';
        }
      } catch (e) {
        state = 'unreadable';
      }
      post({ type: 'checked', state });
    },
  };

  post({ type: 'ready', secure });
}

function startCheck() {
  let running = null;
  window.ctFriendsCheck = {
    /** One look; the answer goes to the app as {type: 'checked'}. Once per page. */
    run: (name) => {
      running ||= (async () => {
        const store = storage();
        let answer;
        try {
          if (!secure) throw new Error('no WebCrypto');
          const client = new FriendsClient({ fetch: appFetch, timers: false });
          answer = await checkOnce({ client, store: new IndexedDbStore(), name: name || '', hosting: readHosting(store), words: true });
          if (answer.state === 'ok') keepHosting(store, answer.hosting);
          // The device's lock and the database go with the page, but not later than this
          client.close();
        } catch (e) {
          console.warn('friends check:', e);
          answer = { state: 'unreadable', items: [], news: 0 };
        }
        post({ type: 'checked', state: answer.state, items: answer.items, news: answer.news });
      })();
      return running;
    },
  };
  post({ type: 'ready', check: true, secure });
}

if (new URLSearchParams(window.location.search).has('check')) startCheck();
else startPanel();
