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

// A look's full set (set:<look>) and a look's single pieces: its nameplate, emote pack and entrance;
// a set of matching skins (match:<set>); a membership for so many months (member:<tier>-<months>, since 1.3.9; an app from
// before shows such a gift by its text)
const WHAT = /^(?:(?:skin|look|lookskin|set|plate|emotes|entrance|match):[a-z0-9][a-z0-9-]{0,39}|member:(?:supporter|streamer|venue)-(?:[1-9]|1[0-9]|2[0-4])|four|year)$/;
/** The membership tiers that can be given: the name, the sign on its picture, what it brings. */
const TIERS = {
  supporter: { name: 'Supporter', sign: '\u2665', line: 'Every look and every skin while it runs, new ones too' },
  streamer: { name: 'Streamer', sign: '\u2605', line: 'Everything in Supporter, and a look made just for them' },
  venue: { name: 'Venue', sign: '\u2665\u00d74', line: 'Everything in Supporter, for up to 4 consoles' },
};
/** The days the shop gives for so many months (PSRPT_KOFI_MEMBER_ITEMS on the website). */
const MONTHS_OF_DAYS = { 31: 1, 93: 3, 186: 6, 365: 12 };
/** The kinds of a look's own pieces, and the word each is called by. */
const PIECES = { plate: 'nameplate', emotes: 'emotes', entrance: 'entrance' };
/** The option of a look's Ko-fi item a gift is bought as (PSRPT_KOFI_SET_OPTIONS on the website). */
const OPTIONS = { lookskin: 'With its controller skin', set: 'Full set', plate: 'Nameplate', emotes: 'Emote pack', entrance: 'Entrance' };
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
 * friend matches the giver), member (a tier for so many months), four or year; "" for anything else.
 */
export function kindOf(what) {
  return WHAT.test(String(what ?? '')) ? String(what).split(':')[0] : '';
}

/** The id of a skin's, look's or set's gift ("skin:walnut" -> "walnut"); "" for four and year. */
export function idOf(what) {
  const s = String(what ?? '');
  return WHAT.test(s) && s.includes(':') ? s.slice(s.indexOf(':') + 1) : '';
}

/** A membership's tier and months ("member:streamer-3"; the year is twelve of Supporter), or null. */
export function memberOf(what) {
  if (what === 'year') return { tier: 'supporter', months: 12 };
  if (kindOf(what) !== 'member') return null;
  const id = idOf(what);
  return { tier: id.slice(0, id.lastIndexOf('-')), months: Number(id.slice(id.lastIndexOf('-') + 1)) };
}

/** So many months in words, as the Ko-fi item's variations are called: "1 month", "3 months", "1 year". */
export function monthsWords(months) {
  return months === 12 ? '1 year' : months === 1 ? '1 month' : `${months} months`;
}

/** The sign on a membership's picture: its tier's. */
export function memberSign(what) {
  const m = memberOf(what);
  return m ? TIERS[m.tier].sign : '';
}

/** What a code's membership is as a gift, from the server's peek ({member, member_days}; no days: an older server's year). */
function memberWhat(peek) {
  if (typeof peek.member !== 'string' || !peek.member) return '';
  const tier = peek.member.toLowerCase().replace(/[^a-z0-9]/g, '');
  const days = Number.isInteger(peek.member_days) ? peek.member_days : 0;
  if (days < 1) return 'year';
  const months = MONTHS_OF_DAYS[days] || Math.min(24, Math.max(1, Math.round(days / 30.4)));
  const key = TIERS[tier] ? tier : 'supporter';
  return key === 'supporter' && months === 12 ? 'year' : `member:${key}-${months}`;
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
    case 'member': return TIERS[memberOf(what).tier].line;
    case 'set': return 'The whole set: look, controller skin, nameplate, emotes and entrance';
    case 'plate': return 'A nameplate round their picture and name';
    case 'emotes': return '8 emotes to send in every session';
    case 'entrance': return 'An entrance as they join a session';
    default: return '';
  }
}

/** The price on Ko-fi, as the shop says it (a matching set's: 5 € for two codes, 9 € for four). */
export function priceOf(what, of = 2) {
  if (kindOf(what) === 'match') return of === 4 ? '9 €' : '5 €';
  return { skin: '3 €', look: '3 €', lookskin: '5 €', four: '9 €', year: '40 €', set: '9 €', plate: '2 €', emotes: '2 €', entrance: '2 €' }[kindOf(what)] ?? '';
}

/**
 * Everything that can be given, from the looks server's list ({looks, skins}, as the looks page has
 * it, a matching skin with its set's fields: lookpacks.js parseSets): a year, any four skins, each tier of
 * membership for each of its lengths (memberships: the server's, with their prices), each
 * set of matching skins, each look on its own and with its skin, each skin. Only what is out and has
 * a Ko-fi item. [{what, name, line, price, kofi, look, skin, of, option}]: option, the option to
 * choose on the Ko-fi item when it is the look's (the look alone is its first, "" here).
 *
 * pieces: a look's own pieces as each app knows them ([{kind: plate | emotes | entrance, id, name, look,
 * kofi, earned}]): each one is a gift of its own (on its own item, else its look's), and a look whose
 * emote pack is out has its whole set too, on the look's item. Never an earned one (Kindred).
 */
export function catalogue(list, pieces = []) {
  const out = [
    { what: 'year', name: 'A year as a supporter', line: lineOf('year'), price: priceOf('year'), kofi: KOFI_YEAR },
    { what: 'four', name: 'Any 4 controller skins', line: lineOf('four'), price: priceOf('four'), kofi: KOFI_FOUR },
  ];
  for (const m of Array.isArray(list?.memberships) ? list.memberships : []) {
    if (!m || typeof m.tier !== 'string' || !Object.hasOwn(TIERS, m.tier) || typeof m.kofi !== 'string' || !m.kofi) continue;
    for (const l of Array.isArray(m.lengths) ? m.lengths : []) {
      const what = `member:${m.tier}-${l?.months}`;
      // Supporter for twelve months is the year, on its own item
      if (!WHAT.test(what) || typeof l.price !== 'string' || !l.price || what === 'member:supporter-12' || out.some((i) => i.what === what)) continue;
      out.push({ what, name: `${TIERS[m.tier].name}, ${monthsWords(l.months)}`, line: lineOf(what), price: l.price, kofi: m.kofi, option: monthsWords(l.months) });
    }
  }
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
  // A look made for a skin that is not its own (out before it, or a matching one) names it: its item sells them together
  for (const l of Array.isArray(list?.looks) ? list.looks : []) {
    const s = l && typeof l.skin === 'string' && !skinOfLook.has(l.id) ? skins.find((x) => x && x.id === l.skin) : null;
    if (s) skinOfLook.set(l.id, s);
  }
  for (const l of Array.isArray(list?.looks) ? list.looks : []) {
    if (!l || !WHAT.test(`look:${l.id}`) || typeof l.name !== 'string' || !l.kofi) continue;
    out.push({ what: `look:${l.id}`, name: l.name, line: lineOf(`look:${l.id}`), price: priceOf(`look:${l.id}`), kofi: l.kofi, look: l.id });
    const s = skinOfLook.get(l.id);
    if (s && WHAT.test(`skin:${s.id}`)) {
      // One name for a look's whole set (its skin is called as the look): the name once, then the two types
      out.push({ what: `lookskin:${l.id}`, name: `${l.name} look with controller skin`, line: lineOf(`lookskin:${l.id}`), price: priceOf(`lookskin:${l.id}`),
        kofi: l.kofi, look: l.id, skin: s.id, option: OPTIONS.lookskin });
    }
  }
  for (const s of skins) {
    if (!s || !WHAT.test(`skin:${s.id}`) || typeof s.name !== 'string' || !s.kofi) continue;
    const item = { what: `skin:${s.id}`, name: s.name, line: lineOf(`skin:${s.id}`), price: priceOf(`skin:${s.id}`), kofi: s.kofi, skin: s.id };
    // A look's own skin names its look: as new as the look on the shop's shelf (skins have no day of their own)
    if (typeof s.look === 'string' && WHAT.test(`look:${s.look}`)) item.look = s.look;
    out.push(item);
  }
  const looks = new Map();
  for (const l of Array.isArray(list?.looks) ? list.looks : []) {
    if (l && WHAT.test(`look:${l.id}`) && typeof l.name === 'string' && l.kofi && !l.earned) looks.set(l.id, l);
  }
  const own = (Array.isArray(pieces) ? pieces : []).filter((p) => p && PIECES[p.kind] && WHAT.test(`${p.kind}:${p.id}`)
    && p.id !== 'kindred' && !p.earned && typeof p.name === 'string' && p.name);
  // A look's whole set, once its own emote pack is out (on the look's item, its "Full set")
  for (const l of looks.values()) {
    if (!own.some((p) => p.kind === 'emotes' && p.look === l.id)) continue;
    const s = skinOfLook.get(l.id);
    out.push({ what: `set:${l.id}`, name: `${l.name}, the whole set`, line: lineOf(`set:${l.id}`), price: priceOf(`set:${l.id}`), kofi: l.kofi, look: l.id,
      skin: s && WHAT.test(`skin:${s.id}`) ? s.id : '', option: OPTIONS.set });
  }
  // Each piece on its own: on its own item, else on its look's ("Nameplate", "Emote pack", "Entrance"). The
  // looks server names a look's emote pack and entrance with their look's item: still that item's option
  for (const p of own) {
    const ofLook = looks.get(p.look)?.kofi || '';
    const listed = typeof p.kofi === 'string' && p.kofi ? p.kofi : '';
    const itsOwn = listed && listed !== ofLook ? listed : '';
    const kofi = itsOwn || ofLook;
    if (!kofi) continue;
    const what = `${p.kind}:${p.id}`;
    out.push({ what, name: `${p.name} ${PIECES[p.kind]}`, line: lineOf(what), price: priceOf(what), kofi, look: typeof p.look === 'string' ? p.look : '',
      option: itsOwn ? '' : OPTIONS[p.kind] });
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
  const list = (key) => (Array.isArray(peek[key]) ? peek[key] : []);
  const id = idOf(what);
  // Kindred is earned with friends, never given
  if ([looks, skins, list('plates'), list('emotes'), list('entrances')].some((l) => l.includes('kindred'))) return 'other';
  let holds = false;
  switch (kindOf(what)) {
    case 'skin': holds = skins.includes(id); break;
    case 'look': holds = looks.includes(id); break;
    // Offered only once its skin is out, so a code for the look with its skin names the skin
    case 'lookskin': holds = looks.includes(id) && skins.length > 0; break;
    // One of a set's codes: the server names its set
    case 'match': holds = peek.set === id && skins.length > 0; break;
    case 'four': holds = credits + skins.length >= 4 && !looks.length; break;
    case 'year':
    case 'member': holds = memberWhat(peek) === what; break;
    // The whole set: the look with more of its own than its skin (offered once its emote pack is out)
    case 'set': holds = looks.includes(id) && (list('plates').length + list('emotes').length + list('entrances').length) > 0; break;
    case 'plate': holds = list('plates').includes(id); break;
    case 'emotes': holds = list('emotes').includes(id); break;
    case 'entrance': holds = list('entrances').includes(id); break;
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
  const plates = Array.isArray(peek.plates) ? peek.plates : [];
  const emotes = Array.isArray(peek.emotes) ? peek.emotes : [];
  const entrances = Array.isArray(peek.entrances) ? peek.entrances : [];
  const pieces = plates.length + emotes.length + entrances.length;
  // Kindred is earned with friends, never given
  if ([looks, skins, plates, emotes, entrances].some((l) => l.includes('kindred'))) return '';
  if (typeof peek.member === 'string' && peek.member) return memberWhat(peek);
  if (typeof peek.set === 'string' && WHAT.test(`match:${peek.set}`) && !looks.length && !credits) return `match:${peek.set}`;
  if (looks.length === 1 && skins.length <= 1 && !credits) return `${pieces ? 'set' : skins.length ? 'lookskin' : 'look'}:${looks[0]}`;
  if (!looks.length && !skins.length && !credits && pieces === 1) {
    return plates.length ? `plate:${plates[0]}` : emotes.length ? `emotes:${emotes[0]}` : `entrance:${entrances[0]}`;
  }
  if (pieces) return '';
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
