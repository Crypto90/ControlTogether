// Friends in the phone, tablet and TV apps (friends.html, mobile/): the page's panel, filling the
// app's screen, with the app around it. What the app and the panel say to each other:
//
//   panel -> app  {type: 'ready', secure}        the panel is up (secure: WebCrypto is there)
//                 {type: 'fetch', id, url, body, method, binary}  a request to the friends server (or the
//                                                 looks server, for gifts): the app sends it without a
//                                                 page's Origin, as the desktop app does, and answers with
//                                                 ctFetchDone(id, status, text, base64); method "GET" has no
//                                                 body, binary asks for the bytes as base64 (a picture, a skin)
//                 {type: 'join', invite, web, title, name}  Join on a friend who hosts
//                 {type: 'count', news, online, on}  what the Friends buttons show (on: friends are
//                                                 on here, which the app's checks in the background need;
//                                                 left out while a check holds them or they cannot be read)
//                 {type: 'event', kind, name, text, title, group, chat, note}  a request, a message, a
//                                                 friend hosting; note: the system's notification for it
//                                                 (friends/check.js noteFor), for an app in the background
//                 {type: 'checked', state}        ctFriends.check() is done (its news came as events)
//                 {type: 'close'}                 the panel was closed
//                 {type: 'gift', code, id, what}   Open the gift: the app redeems the code on its Controller
//                                                 skins page and answers with ctFriends.giftOpened(id, ok, note)
//                 {type: 'giftuse', what}         where an opened gift is used (Controller skins)
//                 {type: 'open', url}             a link outside the app (Ko-fi, to buy a gift): https only
//                 {type: 'vouch', id, r}          Bring your friends: the app signs "psrpt-vouch1 <r>" with its
//                                                 installation key (ct_vouch_sign), answered with ctVouchDone(id, inst, sig)
//                 {type: 'identity', id}          this installation's owner token for the looks server (its
//                                                 linked Ko-fi purchases), answered with ctIdentityDone(id, owner)
//                 {type: 'plateArtWanted', id, part}  what decorates a nameplate's ring (platesart.js): the app
//                                                 fetches its file ("base" or "large"), checks it
//                                                 (ct_plate_art_check) and hands it over with
//                                                 ctFriends.plateArt(base64); nothing if it cannot
//                 {type: 'save-file', id, name, text}  a backup of the friends: the app opens the system's window to
//                                                 save it and answers with ctFileSaved(id, state) (friends/appfiles.js)
//   app -> panel  ctFriends.show(chat), .showLink(link), .setProfile(name, jpegBase64), .setPlaying(game | null),
//                 .setPad(pad | null) (the app's own controller as friends see it: friends/pad.js),
//                 .setPlate(id) (the app's own nameplate as friends see it: nameplates.js, '' for none),
//                 .played(names, ms) (Bring your friends: time in a session with these players),
//                 .setHosting(card | null) (the session the app hosts: {invite, web, title, host, game, cover,
//                 console, policy, control, players, max, talk, locked}; friends see it in the status and
//                 join from there while there is room, and it goes into chats with Invite),
//                 .check() (a look at the inboxes now: the app was woken in the background),
//                 .giftOpened(id, ok, note) (what redeeming a gift's code said),
//                 .plateArt(base64) (a nameplate's pictures file, checked by the app, after a plateArtWanted),
//                 .noFiles() (Restore: this device has no app to choose a file with)
//
// friends.html?check: no panel, one look at the inboxes for an app that is closed or in the
// background (friends/check.js). The app makes a web view without a window for it, and:
//
//   page -> app   {type: 'ready', check: true, secure}
//                 {type: 'fetch', ...}            as above
//                 {type: 'checked', state, items, news}  what came (items: the notifications)
//   app -> page   ctFriendsCheck.run(name)

import { FriendsPanel } from './friends/panel.js';
import { DEFAULT_LOOKS_URL } from './servers.js';
import { setInSettings } from './insettings.js';
import { FriendsClient } from './friends/client.js';
import { AppFiles } from './friends/appfiles.js';
import { checkOnce, keepHosting, noteFor, readHosting, sawHosting } from './friends/check.js';
import { IndexedDbStore } from './friends/store.js';
import { OWNED_KEY, readOwned } from './ownedhere.js';
import { guestActivity, hostActivity, hostedRoom } from './friends/view.js';
import { addCheckedPlateArt, setPlateArtSource } from './platesart.js';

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
window.ctFetchDone = (id, status, text, base64 = '') => {
  const done = waiting.get(id);
  if (!done) return;
  waiting.delete(id);
  done.resolve({ ok: status >= 200 && status < 300, status, text: async () => text,
    arrayBuffer: async () => (bytes(base64) || new Uint8Array(0)).buffer });
};

// This installation's owner token for the looks server (its linked Ko-fi purchases), from the app
let idSeq = 0;
const idWaiting = new Map();
window.ctIdentityDone = (id, owner) => {
  const done = idWaiting.get(id);
  if (!done) return;
  idWaiting.delete(id);
  done(String(owner || ''));
};
// Bring your friends: the app's installation key signs the vouch (only an invite code, ct_vouch_sign)
const vouchWaiting = new Map();
window.ctVouchDone = (id, inst, sig) => {
  const done = vouchWaiting.get(id);
  if (!done) return;
  vouchWaiting.delete(id);
  done({ inst: String(inst || ''), sig: String(sig || '') });
};
// A backup's file: the app saves it (a web view inside an app writes no downloads)
const files = new AppFiles(post);
window.ctFileSaved = (id, state) => files.answered(id, String(state || ''));
function appVouch(r) {
  return new Promise((resolve) => {
    const id = ++idSeq;
    vouchWaiting.set(id, resolve);
    post({ type: 'vouch', id, r });
    setTimeout(() => {
      if (vouchWaiting.delete(id)) resolve({ inst: '', sig: '' });
    }, 10000);
  });
}

/** One request to the looks server through the app: its answer's JSON, or null. */
async function looksPost(fields) {
  try {
    const r = await appFetch(DEFAULT_LOOKS_URL, { method: 'POST', body: new URLSearchParams({ v: '1', ...fields }).toString(),
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
    return JSON.parse(await r.text());
  } catch (e) {
    return null;
  }
}

function appOwner() {
  return new Promise((resolve) => {
    const id = ++idSeq;
    idWaiting.set(id, resolve);
    post({ type: 'identity', id });
    setTimeout(() => {
      if (idWaiting.delete(id)) resolve('');
    }, 10000);
  });
}

function appFetch(url, init = {}) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    const get = String(init.method || 'POST').toUpperCase() === 'GET';
    post({ type: 'fetch', id, url: String(url), body: get ? '' : typeof init.body === 'string' ? init.body : String(init.body || ''),
      method: get ? 'GET' : 'POST', binary: !!init.binary });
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
  // The app fetches and checks the nameplates' pictures (the web view may not check their signature);
  // the frames draw themselves again once they are here (plateview.js, onPlateArt)
  setPlateArtSource((id, part) => post({ type: 'plateArtWanted', id, part }));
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
    app: window.CtNative ? 'android' : 'ios',
    onJoin: (card, name) => post({ type: 'join', invite: card.invite || '', web: card.web || '', title: card.title || '', name: name || '' }),
    onCount: (news, online) => {
      takeBack();
      const count = { type: 'count', news, online };
      // While a look in the background holds them, or they cannot be read, whether friends are on is not known here
      if (panel && !panel.fr.unreadable && !/another tab/.test(panel.fr.problem)) count.on = panel.fr.enabled;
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
    // Gifts open in the app's Controller skins page, which redeems the code; it answers with giftOpened
    onGift: (g) => post({ type: 'gift', code: g.code, id: g.id, what: g.what }),
    onGiftUse: (what) => post({ type: 'giftuse', what: what || '' }),
    // Get it under a friend's controller: the app's Controller skins, as for a gift that was opened
    onPad: (pad) => post({ type: 'giftuse', what: pad && pad.kind === 'skin' ? `skin:${pad.id}` : 'skin:' }),
    onOpenUrl: (url) => post({ type: 'open', url: String(url || '') }),
    onSaveFile: (name, text) => files.save(name, text),
    looksOwner: appOwner,
    // Bring your friends: the invite (the looks server, with the app's owner token), the vouch signed
    // by the app's installation key, and the set put on in the app's Controller skins (as a gift)
    onBring: async () => {
      const owner = await appOwner();
      const a = owner ? await looksPost({ action: 'invite', owner }) : null;
      if (a && a.ok === true && typeof a.r === 'string') {
        panel.setBring({ r: a.r, rewarded: a.rewarded === true, code: typeof a.code === 'string' ? a.code : '' });
      }
    },
    onVouch: async (r) => {
      const { inst, sig } = await appVouch(r);
      if (!inst || !sig) return false;
      const a = await looksPost({ action: 'vouch', r, inst, sig });
      return !!a && (a.ok === true || ['already', 'own', 'unknown'].includes(a.code));
    },
    onEarned: (code) => post({ type: 'gift', code, id: 'kindred', what: 'set' }),
    notifyWords: () => true,
    // The phone and tablet apps host sessions (the TV's too): friends may join them from the status
    hosts: true,
  });
  // Bring your friends: how far it is, again every hour (first when friends come on: onBring)
  setInterval(() => {
    if (panel.fr.enabled) panel.o.onBring();
  }, 3600 * 1000);
  // A friend who starts hosting while the app looks: the checks in the background do not tell it again
  panel.fr.addEventListener('hosting', (e) => sawHosting(storage(), e.detail && e.detail.fp));
  // What this app owns, as its Controller skins page keeps it (ownedhere.js): the friends are told
  // (docs/friends-protocol.md "Owned"), so nobody gives one something twice; again as it changes
  const tellOwned = () => {
    const o = readOwned();
    if (o && panel.fr.enabled) panel.fr.setOwned(o);
  };
  tellOwned();
  panel.fr.addEventListener('change', tellOwned);
  window.addEventListener('storage', (e) => {
    if (e.key === OWNED_KEY) tellOwned();
  });

  window.ctFriends = {
    giftOpened: (id, ok, note) => panel.giftOpened(String(id || ''), !!ok, String(note || '')),
    plateArt: (base64) => {
      if (base64) addCheckedPlateArt(String(base64)).catch(() => {});
    },
    noFiles: () => panel.noFiles(),
    show: (chat) => {
      setInSettings(false);
      panel.show(chat || '');
    },
    /**
     * Settings › Friends & chats in the app's Settings (as the desktop's page): the panel's settings alone,
     * under Settings' heading; false: the panel as before, for the next time it is shown.
     */
    settings: (on) => {
      setInSettings(on);
      if (on) {
        panel.open();
        panel.openSettings();
      } else {
        panel.face = 'main';
        panel.render();
      }
    },
    showLink: (link) => panel.showLink(link),
    setProfile: (name, jpegBase64) => panel.setProfile(name, bytes(jpegBase64)),
    setPad: (pad) => panel.setPad(pad && typeof pad === 'object' ? pad : null),
    setPlate: (id) => panel.setPlate(typeof id === 'string' ? id : ''),
    /** Bring your friends: some time played in a session with these players (their names), counted with friends. */
    played: (names, ms) => panel.played(Array.isArray(names) ? names.map(String) : [], Number(ms) || 0),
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
        if (panel.fr.unreadable) await panel.tryAgain();
        if (panel.fr.enabled) {
          await panel.fr.refresh();
          await panel.settled(20000);
          state = 'ok';
        } else if (panel.fr.unreadable) state = 'unreadable';
      } catch (e) {
        state = 'unreadable';
      }
      post({ type: 'checked', state });
    },
  };

  // The app's Back (a TV remote's, a controller's B): as Escape, one step at a time (a question, a menu, a
  // picker), and the panel closes after them. False: the panel was not open (the app closes its place itself).
  window.ctFriends.back = () => {
    const dialog = document.querySelector('dialog[open]');
    if (dialog) {
      dialog.dispatchEvent(new Event('cancel', { cancelable: true }));
      if (dialog.open) dialog.close();
      return true;
    }
    if (!panel.isOpen) return false;
    const target = document.activeElement && document.activeElement !== document.body ? document.activeElement : document;
    target.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', code: 'Escape', bubbles: true, cancelable: true }));
    return true;
  };
  // A TV remote's arrows (and a keyboard's): from button to button and field to field, as the app's own pages
  document.addEventListener('keydown', (e) => arrowFocus(e, panel));

  post({ type: 'ready', secure });
}

const FOCUSABLE = 'button, input:not([type="hidden"]), select, textarea, a[href], [tabindex]';

/** Where the arrows may go now: a question in front, an open menu, else what the panel shows. */
function arrowScope(panel) {
  return document.querySelector('dialog[open]') || document.querySelector('.set-menu') || (panel.isOpen ? panel.currentFace() : null);
}

/**
 * The remote's arrows on the panel: the nearest button that way (as the app's own pages, ui/Remote.kt),
 * kept in sight. A text field keeps Left and Right while its caret can go that way; a menu keeps Up and
 * Down (setparts.js menuUnder). Nothing that way: the arrow scrolls as it would.
 */
function arrowFocus(e, panel) {
  const dirs = { ArrowUp: [0, -1], ArrowDown: [0, 1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] };
  const dir = dirs[e.key];
  if (!dir || e.defaultPrevented || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey || !panel) return;
  const scope = arrowScope(panel);
  if (!scope) return;
  const here = document.activeElement;
  if (here && (here.tagName === 'TEXTAREA' || (here.tagName === 'INPUT' && /^(text|search|url|email|tel|password|number|)$/.test(here.type || '')))) {
    const len = (here.value || '').length;
    let start = 0;
    let end = len;
    try {
      start = here.selectionStart ?? 0;
      end = here.selectionEnd ?? len;
    } catch (err) {
      // a field without a caret (number): the arrows move on
    }
    if (e.key === 'ArrowLeft' && start > 0) return;
    if (e.key === 'ArrowRight' && end < len) return;
    if (here.tagName === 'TEXTAREA' && ((e.key === 'ArrowUp' && start > 0) || (e.key === 'ArrowDown' && end < len))) return;
  }
  const items = Array.from(scope.querySelectorAll(FOCUSABLE)).filter((n) => {
    if (n.disabled || n.tabIndex < 0 || n.closest('[inert], [hidden]')) return false;
    const r = n.getBoundingClientRect();
    return r.width > 0 && r.height > 0 && getComputedStyle(n).visibility !== 'hidden';
  });
  if (!items.length) return;
  let best = null;
  if (!here || !scope.contains(here) || !items.includes(here)) {
    // Nothing lit yet: the first thing at the top
    best = items.slice().sort((a, b) => {
      const ra = a.getBoundingClientRect();
      const rb = b.getBoundingClientRect();
      return Math.abs(ra.top - rb.top) > 4 ? ra.top - rb.top : ra.left - rb.left;
    })[0];
  } else {
    const c = here.getBoundingClientRect();
    const cx = c.left + c.width / 2;
    const cy = c.top + c.height / 2;
    let score = Infinity;
    for (const n of items) {
      if (n === here) continue;
      const r = n.getBoundingClientRect();
      // How far it is that way (edge to edge), and how far beside the way
      const along = dir[0] ? (dir[0] > 0 ? r.left - c.right : c.left - r.right) : (dir[1] > 0 ? r.top - c.bottom : c.top - r.bottom);
      const centre = dir[0] ? (r.left + r.width / 2 - cx) * dir[0] : (r.top + r.height / 2 - cy) * dir[1];
      if (centre <= 4 || along < -Math.min(c[dir[0] ? 'width' : 'height'], r[dir[0] ? 'width' : 'height']) / 2) continue;
      const beside = dir[0] ? Math.max(0, Math.abs(r.top + r.height / 2 - cy) - (r.height + c.height) / 2)
        : Math.max(0, Math.abs(r.left + r.width / 2 - cx) - (r.width + c.width) / 2);
      const s = Math.max(0, along) + beside * 3 + (dir[0] ? Math.abs(r.top + r.height / 2 - cy) : 0) * 0.5;
      if (s < score) {
        score = s;
        best = n;
      }
    }
  }
  if (!best) return;
  e.preventDefault();
  best.focus({ preventScroll: true });
  best.scrollIntoView({ block: 'nearest', inline: 'nearest' });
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
