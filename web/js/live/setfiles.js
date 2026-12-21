// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a look's whole set needs from the phone, tablet and TV apps to be shown (this week's showcase,
// js/weekshow.js; Stream scenes' stage, js/live/setstage.js): your name and picture, the looks server's
// list for a look's own nameplate, and the look's premium emote pack and entrance, which the app
// fetches and checks as for a session's display (LiveLooks.kt, LiveLooks.swift), and the pictures that
// decorate a nameplate's ring (platesart.js). Only to be seen: nothing here is worn or sent.
//   page -> app  {type:'look-me'}, {type:'look-plates'}, {type:'look-emote-pack', pack},
//                {type:'look-entrance', entrance}, {type:'look-plate-art', id, part}
//   app -> page  ctLive.me({name, avatar}) (avatar a data: url or ""), ctLive.plates(text),
//                ctLive.emotePack(base64), ctLive.entrance(base64), ctLive.plateArt(base64)

import { on, post } from './bridge.js';
import { addEmotePack, readEmotePackBody, setEmotePackSource } from '../emotepacks.js';
import { addEntrance, readEntranceBody, setEntranceSource } from '../entrancefiles.js';
import { addPlates } from '../nameplates.js';
import { addCheckedPlateArt, setPlateArtSource } from '../platesart.js';

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

let me = null;
let platesAsked = false;
const listeners = new Set();
const tell = (what) => {
  for (const fn of [...listeners]) fn(what);
};

setEmotePackSource((pack) => post({ type: 'look-emote-pack', pack }));
setEntranceSource((entrance) => post({ type: 'look-entrance', entrance }));
setPlateArtSource((id, part) => post({ type: 'look-plate-art', id, part }));

on('me', (m) => {
  me = { name: (m && m.name) || '', avatar: (m && m.avatar) || '' };
  tell('me');
});

on('plates', (text) => {
  try {
    const body = JSON.parse(text);
    if (addPlates(body && body.plates)) tell('plates');
  } catch (e) {
    // not the list: nothing new
  }
});

on('emotePack', (base64) => {
  if (!base64) return;
  readEmotePackBody(bytes(base64)).then((read) => {
    if (read.pack) addEmotePack(read.pack);
  });
});

on('plateArt', (base64) => {
  if (base64) addCheckedPlateArt(base64);
});

on('entrance', (base64) => {
  if (!base64) return;
  readEntranceBody(bytes(base64)).then((read) => {
    if (read.entrance) addEntrance(read.entrance);
  });
});

/**
 * Asks the app for your name and picture (again: they may have changed) and, once a visit, for the
 * looks' own nameplates; `fn('me')` and `fn('plates')` when they come.
 * @return {function(): void} to stop being told
 */
export function wantSetFiles(fn) {
  if (fn) listeners.add(fn);
  post({ type: 'look-me' });
  if (!platesAsked) {
    platesAsked = true;
    post({ type: 'look-plates' });
  }
  return () => listeners.delete(fn);
}

/** Asks once for the looks server's list: a look's own nameplate somebody wears that the page does not know. */
export function wantPlates(fn) {
  if (platesAsked) return;
  platesAsked = true;
  if (fn) listeners.add((what) => { if (what === 'plates') fn(); });
  post({ type: 'look-plates' });
}

/** Your name and picture as the app said them last, or null before. */
export function setMe() {
  return me;
}
