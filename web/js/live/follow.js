// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page of a live stream's second picture on the phones: it draws what the first one's page (lead.js) says, as
// the app hands it on (ctLive.mirror), and makes nothing happen itself: no Twitch, no sounds, no scene of its own.
// Pictures come to it from the app as to the first: an address made in one page is nothing to another.

import { on } from './bridge.js';

/** What the leading page's scene data is here: the players' pictures and the still of the game under this page's addresses. */
export function ownScene(json, state, avatarUrl, gamePicture) {
  let d;
  try {
    d = JSON.parse(json);
  } catch (e) {
    return {};
  }
  if (!d || typeof d !== 'object') return {};
  const avatars = new Map(((state && state.players) || []).map((p) => [p.slot, p.avatar || '']));
  if (Array.isArray(d.players)) {
    d.players = d.players.map((p) => Object.assign({}, p, { avatarUrl: p.avatarUrl ? avatarUrl(avatars.get(p.slot) || '') : '' }));
  }
  d.gamePicture = d.gamePicture ? gamePicture : '';
  return d;
}

/** @param {object} o as lead.js leading()'s */
export function following(o) {
  const newest = { scene: '{}', alerts: '{}', twitch: '{}' };
  let data = {};
  let state = null;
  let gamePicture = '';
  let shownJson = '';

  function refresh() {
    data = ownScene(newest.scene, state, o.avatarUrl, gamePicture);
    const json = JSON.stringify(data);
    if (json === shownJson) return;
    shownJson = json;
    o.onScene();
  }

  on('mirror', (kind, text) => {
    if (!(kind in newest)) return;
    newest[kind] = typeof text === 'string' ? text : JSON.stringify(text);
    if (kind === 'scene') refresh();
    else if (kind === 'alerts') o.emit('alerts', 'alert', newest.alerts);
    else o.pushTwitch();
  });

  return {
    page: (kind) => (kind === 'scene' ? JSON.stringify(data) : newest[kind] || null),
    shown: () => data.scene || 'game',
    data: () => data,
    refresh,
    start() {},
    settingsChanged() {},
    hudChanged() {},
    setStatus() {},
    setSession() {},
    setState(s) {
      state = s;
      refresh();
    },
    setTalking() {},
    setGamePicture(url) {
      gamePicture = url;
      refresh();
    },
  };
}
