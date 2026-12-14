// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What this app owns, as one list (the shop's "<kind>:<id>", shopmodel.js), for the phone and TV
// apps: their Controller skins page (looksapp.js) knows it and keeps it here; their friends panel
// (friendsapp.js, the same origin and storage) tells it to the friends (docs/friends-protocol.md
// "Owned"). The desktop app makes its list itself (FriendsClient::SetOwned).

export const OWNED_KEY = 'ct.owned';

const ID = /^[a-z0-9][a-z0-9-]{0,39}$/;
/** A proof's kind (the looks server's "item") as the shop names it. */
const KINDS = { look: 'look', skin: 'skin', plate: 'plate', emote: 'emotes', entrance: 'entrance' };

/** The things the looks server's proofs name ("psrpt-o1.<payload>.<sig>", item "<kind>:<id>"), unexpired. */
export function ownedOfProofs(proofs, now = Date.now()) {
  const out = [];
  for (const proof of Array.isArray(proofs) ? proofs : []) {
    const parts = typeof proof === 'string' && proof.startsWith('psrpt-o1.') ? proof.slice(9).split('.') : [];
    if (parts.length !== 2) continue;
    try {
      const payload = JSON.parse(atob(parts[0].replace(/-/g, '+').replace(/_/g, '/')));
      const m = typeof payload.item === 'string' ? /^([a-z]+):(.+)$/.exec(payload.item) : null;
      if (!m || !KINDS[m[1]] || !ID.test(m[2]) || (payload.exp && payload.exp * 1000 < now)) continue;
      out.push(`${KINDS[m[1]]}:${m[2]}`);
    } catch (e) {
      // not one
    }
  }
  return out;
}

/**
 * One list of what is owned: skins and looks by their ids, nameplates, and the proofs' things.
 * @return {{items: string[], all: boolean}}
 */
export function ownedFrom({ skins = [], looks = [], plates = [], proofs = [], supporter = false } = {}) {
  const items = new Set();
  const add = (kind, ids) => {
    for (const id of Array.isArray(ids) ? ids : []) if (typeof id === 'string' && ID.test(id)) items.add(`${kind}:${id}`);
  };
  add('skin', skins);
  add('look', looks);
  add('plate', plates);
  for (const x of ownedOfProofs(proofs)) items.add(x);
  return { items: [...items].sort(), all: supporter === true };
}

/** Keeps the list for the friends panel; a change shows there at once (a storage event). */
export function keepOwned(owned, store = globalThis.localStorage) {
  try {
    const now = JSON.stringify({ items: owned.items, all: owned.all });
    if (store.getItem(OWNED_KEY) !== now) store.setItem(OWNED_KEY, now);
  } catch (e) {
    // storage off: the friends learn nothing
  }
}

/** The kept list, or null when this app has not made one (a browser). */
export function readOwned(store = globalThis.localStorage) {
  try {
    const v = JSON.parse(store.getItem(OWNED_KEY) || 'null');
    return v && Array.isArray(v.items) ? { items: v.items, all: v.all === true } : null;
  } catch (e) {
    return null;
  }
}
