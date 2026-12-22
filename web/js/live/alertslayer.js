// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The alerts of one of the live stream's pictures alone (livealertslayer.html), on a clear ground. The app puts it
// over the browser sources, which lie over everything else of the picture (live.html): only there while the picture has
// one of them. It draws what that picture's own page says (js/live/bridge.js, {type:'alerts-layer'}), and makes nothing
// happen itself.
//
//   livealertslayer.html                 the wide picture's
//   livealertslayer.html?shape=upright   the upright one's

import { on, post } from './bridge.js';
import { placeAlertCard } from './alertplace.js';
import { UPRIGHT_H, UPRIGHT_W } from './uprightlayout.js';

const upright = new URLSearchParams(location.search).get('shape') === 'upright';
const root = document.getElementById('live');
const place = document.getElementById('alerts-place');
const frame = document.getElementById('alerts');
root.classList.toggle('upright', upright);

function fit() {
  // (not window.innerWidth: stage.js says why)
  const { clientWidth, clientHeight } = document.documentElement;
  root.style.transform = `scale(${upright ? Math.min(clientWidth / UPRIGHT_W, clientHeight / UPRIGHT_H) : clientWidth / 1920})`;
}
window.addEventListener('resize', fit);
fit();

let newest = '{}';
let at = null;
const listeners = new Set();
window.ctLiveObs = {
  data: (kind) => (kind === 'alerts' ? newest : null),
  subscribe: (kind, fn) => { if (kind === 'alerts') listeners.add(fn); },
  unsubscribe: (kind, fn) => listeners.delete(fn),
  layout() {},
  frameReady() {},
};

/** The card is there a moment after its data; its font may change its height once more. */
function placeSoon() {
  if (!upright) return;
  for (const ms of [0, 60, 400]) setTimeout(() => { if (at) placeAlertCard(place, frame, at); }, ms);
}

on('alertsLayer', (data, where) => {
  const text = typeof data === 'string' ? data : JSON.stringify(data);
  if (where && typeof where === 'object') at = where;
  if (text !== newest) {
    newest = text;
    for (const fn of listeners) fn('alert', newest);
  }
  placeSoon();
});

frame.addEventListener('load', placeSoon);
frame.src = 'livealerts.html';
post({ type: 'ready', page: 'alerts-layer' });
