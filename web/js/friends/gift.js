// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Gifts between friends (docs/friends-protocol.md, "Gifts"): a player buys something on Ko-fi for a
// friend, pastes the code Ko-fi's order e-mailed them, and the code goes to that friend inside their
// chat, sealed as every message. The friend's app shows a gift card and redeems the code with one
// button. Nothing here goes to the project's servers but a look into the code (the looks server's
// action peek) before it is sent, which redeems nothing.
//
// The same rules as the desktop app's (gui/src/friendgift.cpp); test/web/gift-vectors.json holds
// cases both are tested with.

import { truncateUtf8 } from '../bytes.js';

/** The project's Ko-fi shop and the two items that are no look or skin of their own. */
export const KOFI_SHOP = 'https://ko-fi.com/crypto90/shop';
export const KOFI_FOUR = 'd33b0bdbf8';
export const KOFI_YEAR = 'd164df39ab';

/** The card's three designs, as on controltogether.com/gift. */
export const DESIGNS = ['winter', 'ginger', 'neon'];

/** How long the parts may be, in bytes of UTF-8. */
export const NAME_BYTES = 80;
export const NOTE_BYTES = 500;

const decoder = new TextDecoder();
/** A text cut to at most max bytes of UTF-8, never inside a character. */
const cut = (text, max) => decoder.decode(truncateUtf8(text, max));

const WHAT = /^(?:(?:skin|look|lookskin|match):[a-z0-9][a-z0-9-]{0,39}|four|year)$/;
const CODE = /^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$/;

/** A code as typed or pasted (any case, spaces and dashes anywhere) as ABCD-EFGH-JKLM-NPQR, or "". */
export function normalCode(text) {
  const plain = String(text ?? '').slice(0, 64).replace(/[\s-]+/g, '').toUpperCase();
  return /^[2-9A-HJ-NP-Z]{16}$/.test(plain) ? plain.match(/.{4}/g).join('-') : '';
}

/** The first code in a text (an e-mail pasted whole), or "". */
export function codeIn(text) {
  const m = String(text ?? '').slice(0, 20000).toUpperCase()
    .match(/(?:^|[^0-9A-Z])([2-9A-HJ-NP-Z]{4}[\s-]?[2-9A-HJ-NP-Z]{4}[\s-]?[2-9A-HJ-NP-Z]{4}[\s-]?[2-9A-HJ-NP-Z]{4})(?![0-9A-Z])/);
  return m ? normalCode(m[1]) : '';
}

/**
 * The kind of a gift's "what": skin, look, lookskin, match (a code of a set of matching skins: the
 * friend matches the giver), four or year; "" for anything else.
 */
export function kindOf(what) {
  return WHAT.test(String(what ?? '')) ? String(what).split(':')[0] : '';
}

/** The id of a skin's, look's or set's gift ("skin:walnut" -> "walnut"); "" for four and year. */
export function idOf(what) {
  const s = String(what ?? '');
  return WHAT.test(s) && s.includes(':') ? s.slice(s.indexOf(':') + 1) : '';
}

/** The Ko-fi page to buy a gift on. */
export function kofiUrl(what, kofi = '') {
  const kind = kindOf(what);
  if (kind === 'four') return `https://ko-fi.com/s/${KOFI_FOUR}`;
  if (kind === 'year') return `https://ko-fi.com/s/${KOFI_YEAR}`;
  return /^[0-9a-f]{6,20}$/i.test(kofi) ? `https://ko-fi.com/s/${kofi}` : KOFI_SHOP;
}

/** What a gift is, in a few words, under its name. */
export function lineOf(what) {
  switch (kindOf(what)) {
    case 'skin': return 'A controller skin, theirs for good';
    case 'look': return 'A look for their stream';
    case 'lookskin': return 'A look with its controller skin';
    case 'match': return 'Matching controller skins, to match with you';
    case 'four': return 'Any 4 controller skins of their choice';
    case 'year': return 'Every look and every skin for a year, new ones too';
    default: return '';
  }
}

/** The price on Ko-fi, as the shop says it (a set's: 5 € for two codes, 9 € for four). */
export function priceOf(what, of = 2) {
  if (kindOf(what) === 'match') return of === 4 ? '9 €' : '5 €';
  return { skin: '3 €', look: '3 €', lookskin: '5 €', four: '9 €', year: '40 €' }[kindOf(what)] ?? '';
}

/**
 * Everything that can be given, from the looks server's list ({looks, skins}, as the looks page has
 * it, a matching skin with its set's fields: lookpacks.js parseSets): a year, any four skins, each
 * set of matching skins, each look on its own and with its skin, each skin. Only what is out and has
 * a Ko-fi item. [{what, name, line, price, kofi, look, skin, of}]
 */
export function catalogue(list) {
  const out = [
    { what: 'year', name: 'A year as a supporter', line: lineOf('year'), price: priceOf('year'), kofi: KOFI_YEAR },
    { what: 'four', name: 'Any 4 controller skins', line: lineOf('four'), price: priceOf('four'), kofi: KOFI_FOUR },
  ];
  const skins = Array.isArray(list?.skins) ? list.skins : [];
  // A set: its item brings a code for each friend; one of them goes as the gift
  const sets = new Set();
  for (const s of skins) {
    if (!s || typeof s.set !== 'string' || sets.has(s.set) || !WHAT.test(`match:${s.set}`) || !s.setKofi || (s.setOf !== 2 && s.setOf !== 4)) continue;
    sets.add(s.set);
    out.push({ what: `match:${s.set}`, name: String(s.setName || s.set), line: s.setOf === 4 ? 'Matching skins for your group of four' : 'Matching skins for the two of you',
      price: priceOf(`match:${s.set}`, s.setOf), kofi: s.setKofi, of: s.setOf });
  }
  const skinOfLook = new Map();
  for (const s of skins) if (s && typeof s.look === 'string' && s.look) skinOfLook.set(s.look, s);
  for (const l of Array.isArray(list?.looks) ? list.looks : []) {
    if (!l || !WHAT.test(`look:${l.id}`) || typeof l.name !== 'string' || !l.kofi) continue;
    out.push({ what: `look:${l.id}`, name: l.name, line: lineOf(`look:${l.id}`), price: priceOf(`look:${l.id}`), kofi: l.kofi, look: l.id });
    const s = skinOfLook.get(l.id);
    if (s && WHAT.test(`skin:${s.id}`)) {
      // One name for a look's whole set (its skin is called as the look): the name once, then the two types
      out.push({ what: `lookskin:${l.id}`, name: `${l.name} look with controller skin`, line: lineOf(`lookskin:${l.id}`), price: priceOf(`lookskin:${l.id}`),
        kofi: l.kofi, look: l.id, skin: s.id });
    }
  }
  for (const s of skins) {
    if (!s || !WHAT.test(`skin:${s.id}`) || typeof s.name !== 'string' || !s.kofi) continue;
    out.push({ what: `skin:${s.id}`, name: s.name, line: lineOf(`skin:${s.id}`), price: priceOf(`skin:${s.id}`), kofi: s.kofi, skin: s.id });
  }
  return out;
}

/**
 * Whether a code fits the gift chosen, from the server's peek ({looks, skins, skin_credits, member,
 * set, used}): "ok", "other" (it holds something else), "used" (it is on somebody's computer already;
 * the friend would share it), or "" when the answer says nothing.
 */
export function fits(what, peek) {
  if (!peek || peek.ok !== true) return '';
  const looks = Array.isArray(peek.looks) ? peek.looks : [];
  const skins = Array.isArray(peek.skins) ? peek.skins : [];
  const credits = Number.isInteger(peek.skin_credits) ? peek.skin_credits : 0;
  const id = idOf(what);
  let holds = false;
  switch (kindOf(what)) {
    case 'skin': holds = skins.includes(id); break;
    case 'look': holds = looks.includes(id); break;
    // Offered only once its skin is out, so a code for the look with its skin names the skin
    case 'lookskin': holds = looks.includes(id) && skins.length > 0; break;
    // One of a set's codes: the server names its set
    case 'match': holds = peek.set === id && skins.length > 0; break;
    case 'four': holds = credits + skins.length >= 4 && !looks.length; break;
    case 'year': holds = typeof peek.member === 'string' && peek.member !== ''; break;
    default: return '';
  }
  if (!holds) return 'other';
  return Number.isInteger(peek.used) && peek.used > 0 ? 'used' : 'ok';
}

/** What a peek says the code holds, as a gift's "what", when it is one thing; "" otherwise. */
export function whatOfPeek(peek) {
  if (!peek || peek.ok !== true) return '';
  const looks = Array.isArray(peek.looks) ? peek.looks : [];
  const skins = Array.isArray(peek.skins) ? peek.skins : [];
  const credits = Number.isInteger(peek.skin_credits) ? peek.skin_credits : 0;
  if (typeof peek.member === 'string' && peek.member) return 'year';
  if (typeof peek.set === 'string' && WHAT.test(`match:${peek.set}`) && !looks.length && !credits) return `match:${peek.set}`;
  if (looks.length === 1 && skins.length <= 1 && !credits) return `${skins.length ? 'lookskin' : 'look'}:${looks[0]}`;
  if (!looks.length && skins.length === 1 && !credits) return `skin:${skins[0]}`;
  if (!looks.length && credits + skins.length === 4) return 'four';
  return '';
}

/**
 * The text a gift message carries for whoever shows only text (an older app): what it is, the code,
 * where to redeem it, and the giver's note.
 */
export function giftText(gift) {
  const name = gift.name || lineOf(gift.what);
  const lines = [`🎁 A gift for you: ${name}`, `Your code: ${gift.code}`,
    'Redeem it in ControlTogether: Settings › Controller skins › Bought on Ko-fi.'];
  if (gift.note) lines.push('', gift.note);
  return lines.join('\n');
}

/** A gift to send: the message's fields (gift and text), or null when something is missing. */
export function makeGift({ code, what, name = '', design = 'winter', note = '' }) {
  const gift = cleanGift({ v: 1, code: normalCode(code), what, name, design, note });
  return gift ? { gift, text: giftText(gift) } : null;
}

/**
 * A received gift as a client keeps it, or null: version 1, a well-formed code and "what", the
 * name and note cut to their bytes on one line (the note may keep its line breaks), a known design.
 */
export function cleanGift(g) {
  if (!g || typeof g !== 'object' || Array.isArray(g) || g.v !== 1) return null;
  const code = typeof g.code === 'string' && CODE.test(g.code) ? g.code : '';
  const what = typeof g.what === 'string' && WHAT.test(g.what) ? g.what : '';
  if (!code || !what) return null;
  const name = typeof g.name === 'string' ? cut(g.name.replace(/[\u0000-\u001f\u007f]+/g, ' ').trim(), NAME_BYTES) : '';
  const note = typeof g.note === 'string' ? cut(g.note.replace(/[\u0000-\u0009\u000b-\u001f\u007f]+/g, ' ').trim(), NOTE_BYTES) : '';
  const design = DESIGNS.includes(g.design) ? g.design : 'winter';
  return { v: 1, code, what, name, design, note };
}

/** The receipt a friend's app sends once a gift is opened: the message's fields (opened and text). */
export function makeOpened(giftMessageId, name = '') {
  const id = typeof giftMessageId === 'string' && giftMessageId.length > 0 && giftMessageId.length <= 64 ? giftMessageId : '';
  if (!id) return null;
  const what = cut(String(name ?? '').replace(/[\u0000-\u001f\u007f]+/g, ' ').trim(), NAME_BYTES);
  return { opened: id, text: what ? `🎁 Opened your gift: ${what}` : '🎁 Opened your gift' };
}

/** A received receipt's gift message id, or "". */
export function cleanOpened(v) {
  return typeof v === 'string' && v.length > 0 && v.length <= 64 ? v : '';
}
