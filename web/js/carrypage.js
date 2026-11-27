// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// carry.html at the page's old address: reads what this browser kept there and hands it to the
// page at the new address that opened this window, then closes (./carry.js says how and why).
// It does nothing at any other address, in a frame, or without the window that opened it; it
// sends nothing to a server, and it changes nothing of what is kept here.

import {
  carryMessage, carryOrigins, isNonce, isTaken, readFriendsState, readKept,
} from './carry.js';
import { friendsBundle } from './friends/client.js';
import { OLD_PAGE_URL, PAGE_URL } from './servers.js';

const $ = (id) => document.getElementById(id);
/** How long the new address has to say it took everything. */
const ANSWER_MS = 20000;
/** How long "Done" shows before the window closes. */
const CLOSE_MS = 1200;

const origins = carryOrigins(PAGE_URL, OLD_PAGE_URL);
const hostOf = (origin) => (origin ? new URL(origin).host : '');
const oldHost = origins ? hostOf(origins.from) : hostOf(OLD_PAGE_URL);
const newHost = origins ? hostOf(origins.to) : hostOf(PAGE_URL);

for (const node of document.querySelectorAll('[data-host="old"]')) node.textContent = oldHost;
for (const node of document.querySelectorAll('[data-host="new"]')) node.textContent = newHost;

function say(state, text) {
  document.body.dataset.state = state;
  $('carry-text').textContent = text;
}

function fail(text) {
  document.body.dataset.state = 'failed';
  $('carry-text').hidden = true;
  $('carry-problem').textContent = text;
  $('carry-problem').hidden = false;
  $('carry-close').textContent = 'Close';
}

$('carry-close').addEventListener('click', () => window.close());

async function run() {
  // The word for this try: after the "#", which no server sees; gone from the address at once
  const nonce = location.hash.slice(1);
  if (location.hash) history.replaceState(null, '', location.pathname);
  if (!origins || location.origin !== origins.from) {
    fail(`This window only does something at ${oldHost}.`);
    return;
  }
  // In a frame a browser shows this address an empty storage of its own (partitioned); and the
  // window that opened it is the only one that may get anything
  let framed = true;
  try {
    framed = window.top !== window.self;
  } catch (e) {
    framed = true;
  }
  const opener = window.opener;
  if (framed || !opener || !isNonce(nonce)) {
    fail(`Open this from ${newHost}: there, choose Bring them over.`);
    return;
  }

  say('reading', `Reading what this browser kept at ${oldHost}…`);
  const kept = readKept(localStorage);
  let friends = '';
  let missed = false;
  const state = await readFriendsState(globalThis.indexedDB);
  if (state) {
    try {
      const bundle = await friendsBundle(state);
      friends = bundle ? JSON.stringify(bundle) : '';
    } catch (e) {
      // Keys that cannot be exported: the friends stay here (a device link brings them over)
      missed = true;
    }
  }

  let taken = false;
  window.addEventListener('message', (e) => {
    if (taken || e.origin !== origins.to || e.source !== opener || !isTaken(e.data, nonce)) return;
    taken = true;
    say('done', `Done. ${oldHost} keeps everything too. This window closes by itself.`);
    setTimeout(() => window.close(), CLOSE_MS);
  });
  try {
    // To the new address's origin only: the browser hands it to no other page
    opener.postMessage(carryMessage(nonce, kept, friends, missed), origins.to);
  } catch (e) {
    fail(`This could not be handed to ${newHost}. Close this window and try again there.`);
    return;
  }
  say('handing', `Handing it over to ${newHost}…`);
  setTimeout(() => {
    if (!taken) {
      fail(`${newHost} did not answer. Close this window and choose Bring them over there again. Nothing has changed here.`);
    }
  }, ANSWER_MS);
}

run();
