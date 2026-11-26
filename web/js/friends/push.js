// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Notifications from friends (docs/friends.md, "Web only"). While the page is closed: the
// browser's push messages, which only come to a page with a service worker. The one this page
// registers (../../push-sw.js) does only that and nothing for loading the page, and only once
// the player switches notifications on (General): the browser asks for the permission then, not
// before. Switching them off takes the subscription and the worker away. While the page is open
// but not in front, showNow() shows what the friends client tells, as the app's tray does.
//
// The friends server's push is signed with its own key (VAPID) and sealed for this browser
// (RFC 8291): the browser's push service learns that something is new and nothing else. What it
// carries is which friend's device wrote or which group's box got a message, which the server
// sees anyway; never what.

import { pushSupport } from './view.js';

const SCOPE = './';

/** What this browser can do: "ok", "home" (an iPhone or iPad: from the home screen only) or "none". */
export function support() {
  const nav = globalThis.navigator || {};
  return pushSupport({
    ua: nav.userAgent || '',
    platform: nav.platform || '',
    touchPoints: nav.maxTouchPoints || 0,
    standalone: nav.standalone === true
      || (typeof matchMedia === 'function' && ['standalone', 'fullscreen'].some((m) => matchMedia(`(display-mode: ${m})`).matches)),
    serviceWorker: 'serviceWorker' in nav,
    push: typeof globalThis.PushManager === 'function',
    notification: typeof globalThis.Notification === 'function',
  });
}

/** "granted", "denied" or "default" ("" where there are no notifications). */
export function permission() {
  return typeof globalThis.Notification === 'function' ? Notification.permission : '';
}

/** Whether this browser shows notifications from pages at all (an iPhone only for one on the home screen). */
export function shows() {
  return typeof globalThis.Notification === 'function';
}

/** Asks for the permission where it is not given yet; resolves to whether notifications may show. */
export async function allow() {
  if (!shows()) return false;
  let asked = permission();
  if (asked !== 'granted' && asked !== 'denied') {
    try {
      asked = await Notification.requestPermission();
    } catch (e) {
      asked = 'denied';
    }
  }
  return asked === 'granted';
}

/** The tag of a notification: one per chat, so that a newer one takes the older one's place (the worker's too). */
export function tagFor(kind, chat) {
  if (kind === 'request') return 'psrpt-request';
  if (kind === 'hosting') return `psrpt-hosting-${chat}`;
  return chat ? `psrpt-chat-${chat}` : 'psrpt-friends';
}

/**
 * Shows a notification of the system while the page is open but not in front: through the
 * service worker where there is one (Chrome on Android takes no other), else as a Notification.
 * A click brings the page to the front and calls `onClick`.
 */
export async function showNow(title, body, tag, chat, onClick) {
  if (permission() !== 'granted') return;
  const options = { body, tag, icon: 'img/icon-192.png', badge: 'img/icon-192.png', data: { chat } };
  const reg = await registration();
  if (reg && reg.active) {
    try {
      // A click goes to the worker, which brings this page to the front at that chat
      await reg.showNotification(title, options);
      return;
    } catch (e) {
      // as a Notification, then
    }
  }
  try {
    const n = new Notification(title, options);
    n.onclick = () => {
      try {
        window.focus();
      } catch (e) {
        // as it is
      }
      n.close();
      onClick(chat);
    };
  } catch (e) {
    // a browser that wants them from a worker only
  }
}

async function registration() {
  if (support() !== 'ok') return null;
  try {
    return (await navigator.serviceWorker.getRegistration(SCOPE)) || null;
  } catch (e) {
    return null;
  }
}

/** The subscription there is, or null. */
async function subscription() {
  const reg = await registration();
  if (!reg || !reg.pushManager) return null;
  try {
    return await reg.pushManager.getSubscription();
  } catch (e) {
    return null;
  }
}

/** Whether notifications are on in this browser: permitted, and subscribed. */
export async function isOn() {
  return permission() === 'granted' && !!(await subscription());
}

/** A worker that is running: subscribing needs one. */
function active(reg) {
  if (reg.active) return Promise.resolve(reg.active);
  return new Promise((resolve, reject) => {
    const worker = reg.installing || reg.waiting;
    if (!worker) {
      reject(new Error('no service worker'));
      return;
    }
    worker.addEventListener('statechange', () => {
      if (worker.state === 'activated') resolve(worker);
      else if (worker.state === 'redundant') reject(new Error('the service worker did not start'));
    });
  });
}

function sameKey(a, b) {
  if (!a || !b) return false;
  const x = new Uint8Array(a);
  const y = new Uint8Array(b);
  return x.length === y.length && x.every((v, i) => v === y[i]);
}

function keysOf(sub) {
  const json = sub.toJSON();
  return { endpoint: json.endpoint, p256dh: (json.keys && json.keys.p256dh) || '', auth: (json.keys && json.keys.auth) || '' };
}

/**
 * Switches notifications on: the permission (the browser asks now), the worker, the
 * subscription with the friends server's key, and the server told where to push. Resolves to
 * an empty string, or why it did not work.
 */
export async function switchOn(client) {
  const can = support();
  if (can === 'home') return 'On an iPhone or iPad, add this page to your home screen first: Share, then Add to Home Screen (iOS 16.4 or later).';
  if (can !== 'ok') return 'This browser cannot show notifications while the page is closed.';
  if (!(await allow())) return 'Notifications are blocked for this page. They can be allowed in the browser\'s settings for the site.';
  const key = await client.pushKey();
  if (!key) return 'The friends server cannot be reached right now.';
  let reg;
  let sub = null;
  try {
    reg = await navigator.serviceWorker.register('push-sw.js', { scope: SCOPE });
    await active(reg);
    sub = await reg.pushManager.getSubscription();
    // Made for another friends server: its key is another
    if (sub && !sameKey(sub.options && sub.options.applicationServerKey, key)) {
      await sub.unsubscribe();
      sub = null;
    }
    if (!sub) sub = await reg.pushManager.subscribe({ userVisibleOnly: true, applicationServerKey: key });
  } catch (e) {
    if (reg) await reg.unregister().catch(() => {});
    return 'This browser did not give the page a way to receive notifications.';
  }
  if (!(await client.setPush(keysOf(sub)))) {
    await sub.unsubscribe().catch(() => {});
    await reg.unregister().catch(() => {});
    return 'The friends server did not take it. Try again later.';
  }
  return '';
}

/** Switches notifications off: the server forgets where to push, the subscription and the worker go. */
export async function switchOff(client) {
  await client.setPush(null);
  const reg = await registration();
  if (!reg) return;
  try {
    const sub = await reg.pushManager.getSubscription();
    if (sub) await sub.unsubscribe();
  } catch (e) {
    // gone with the worker
  }
  await reg.unregister().catch(() => {});
}

/**
 * At the start, while notifications are on: the server hears again where to push (it may
 * have dropped the subscription, or the friends server changed and wants another one).
 */
export async function refresh(client) {
  if (!client.enabled || permission() !== 'granted') return;
  const sub = await subscription();
  if (!sub) return;
  const key = await client.pushKey();
  if (key && !sameKey(sub.options && sub.options.applicationServerKey, key)) {
    await switchOn(client);
    return;
  }
  await client.setPush(keysOf(sub));
}

/**
 * What the worker tells the open page: a click on a notification (`onOpen(chat)` shows the
 * friends, at that chat if there is one), and a push that came (`onPush()`: fetch at once).
 */
export function listen(onOpen, onPush = () => {}) {
  const container = globalThis.navigator && navigator.serviceWorker;
  if (!container) return;
  container.addEventListener('message', (e) => {
    const d = e.data;
    if (!d) return;
    if (d.type === 'psrpt-friends') onOpen(typeof d.chat === 'string' && /^[A-Za-z0-9_-]{1,64}$/.test(d.chat) ? d.chat : '');
    else if (d.type === 'psrpt-push') onPush();
  });
  container.startMessages();
}
