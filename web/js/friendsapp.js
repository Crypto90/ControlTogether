// Friends in the phone, tablet and TV apps (friends.html, mobile/): the page's panel, filling the
// app's screen, with the app around it. What the app and the panel say to each other:
//
//   panel -> app  {type: 'ready', secure}        the panel is up (secure: WebCrypto is there)
//                 {type: 'fetch', id, url, body}  a request to the friends server: the app sends it
//                                                 without a page's Origin, as the desktop app does,
//                                                 and answers with ctFetchDone(id, status, text)
//                 {type: 'join', invite, web, title, name}  Join on a friend who hosts
//                 {type: 'count', news, online}   what the Friends buttons show
//                 {type: 'event', kind, name, text, title, group}  a request, a message, a friend hosting
//                 {type: 'close'}                 the panel was closed
//   app -> panel  ctFriends.show(chat), .showLink(link), .setProfile(name, jpegBase64), .setPlaying(game | null)

import { FriendsPanel } from './friends/panel.js';
import { guestActivity } from './friends/view.js';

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

const panel = new FriendsPanel({
  fetch: appFetch,
  onJoin: (card, name) => post({ type: 'join', invite: card.invite || '', web: card.web || '', title: card.title || '', name: name || '' }),
  onCount: (news, online) => post({ type: 'count', news, online }),
  onEvent: (kind, detail, more) => post({
    type: 'event', kind,
    name: (detail && detail.name) || '', text: (detail && detail.text) || '', title: (detail && detail.title) || '',
    group: (more && more.group) || '',
  }),
  onClose: () => post({ type: 'close' }),
  notifyWords: () => true,
});

function bytes(base64) {
  if (!base64) return null;
  const s = atob(base64);
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
}

window.ctFriends = {
  show: (chat) => panel.show(chat || ''),
  showLink: (link) => panel.showLink(link),
  setProfile: (name, jpegBase64) => panel.setProfile(name, bytes(jpegBase64)),
  setActivity: (text) => panel.setActivity(text || ''),
  /** In a friend's session (the game's name, or empty), as the page and the desktop app say it; null: in none. */
  setPlaying: (game) => panel.setActivity(game === null ? '' : guestActivity(game || '')),
};

post({ type: 'ready', secure: !!(window.isSecureContext && window.crypto && window.crypto.subtle) });
