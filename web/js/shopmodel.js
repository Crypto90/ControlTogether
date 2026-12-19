// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The shop (docs/shop.md): what the gift shop and one's own shop show, from the things that can be
// bought (the catalogue of friends/gift.js, or the desktop app's friendgift::Catalogue: the same
// entries). Its shelves, a look's own page with each way to get it, the newest looks up front, and,
// bought for oneself, what is one's own already. Words and drawing are each app's; the choices are
// here, once: the desktop app reads this file word for word (gui/src/qml/controls/shopmodel.mjs,
// test/web/shopmodel.test.mjs), so it is written in JavaScript the app's engine reads (no spread,
// no ?. and no ??).

/** The shelves in their order: key, title (titleMine bought for oneself, tabMine its tab's words then), the line beside it. */
export const SHELVES = [
  { key: 'sets', title: 'Full sets', titleMine: 'Full sets', line: 'Every piece of a look, for 9 €' },
  { key: 'looks', title: 'Looks', titleMine: 'Looks', line: 'For the stream scenes' },
  { key: 'plates', title: 'Nameplates', titleMine: 'Nameplates', line: 'Round the picture, wherever you play' },
  { key: 'emotes', title: 'Emote packs', titleMine: 'Emote packs', line: '8 emotes each, with their sounds' },
  { key: 'entrances', title: 'Entrances', titleMine: 'Entrances', line: 'Arriving in a session' },
  { key: 'skins', title: 'Controller skins', titleMine: 'Controller skins', line: 'On the controller, in every session' },
  { key: 'matching', title: 'Matching skins', titleMine: 'Matching skins', line: 'One item, a code for each friend: for two or four' },
  { key: 'more', title: 'Bigger gifts', titleMine: 'Bundles', tabMine: 'Memberships', line: 'Any four skins, or a year of everything' },
];

/**
 * The memberships on Ko-fi that unlock everything sold (never the earned Kindred set): one page lists the three
 * tiers, each with its Join (KOFI_TIERS); the year is an item of the shop ('year', friends/gift.js). Ko-fi gives
 * no tier to somebody else, so a gift shop offers the year alone (membershipView()).
 */
export const KOFI_TIERS = 'https://ko-fi.com/crypto90/tiers';
export const MEMBERSHIPS = [
  { key: 'supporter', name: 'Supporter', mark: '\u2665', price: '4 \u20ac', per: 'a month',
    line: 'Every look and controller skin with its nameplate, emotes and entrance, new ones every Friday, while you are a member',
    points: ['The project\'s relay: rooms of 16, you included', 'Your own room link, \u2665 next to your name'] },
  { key: 'streamer', name: 'Streamer', mark: '\u2605', price: '9 \u20ac', per: 'a month',
    line: 'Everything in Supporter, and a look made just for you once a year',
    points: ['Your colours, your name, music of its own', 'Your wishes looked at first'] },
  { key: 'venue', name: 'Venue', mark: '', price: '29 \u20ac', per: 'a month',
    line: 'For LAN caf\u00e9s, gaming bars and events: everything in Supporter for up to 4 consoles',
    points: ['A supporter key and a room link for each console', 'Help with setting it up'] },
];

/**
 * What the shop shows of the memberships, at its top and on the tab that has them ('more'): 'offer' (the three tiers
 * and the year, for oneself), 'member' (the same for a supporter, whose everything is already), 'gift' (the year
 * alone, for a friend), '' (another shelf open, or a search).
 * @param {{only?: string, search?: string, friend?: boolean, supporter?: boolean}} o
 */
export function membershipView(o) {
  if (!o || (o.only && o.only !== 'more') || (o.search && String(o.search).trim())) return '';
  if (o.friend) return 'gift';
  return o.supporter ? 'member' : 'offer';
}

/**
 * A tier's lengths paid once, the shortest first: its items ("member:streamer-3"), and for Supporter the year, which
 * has an item of its own. [] when the shop has none of it.
 */
export function memberLengths(items, tier) {
  const out = [];
  for (let i = 0; i < items.length; i++) {
    const what = items[i].what;
    if (kindOf(what) === 'member' && idOf(what).slice(0, idOf(what).lastIndexOf('-')) === tier) out.push(items[i]);
  }
  if (!out.length) return [];
  const months = (it) => Number(it.what.slice(it.what.lastIndexOf('-') + 1));
  out.sort((a, b) => months(a) - months(b));
  if (tier === 'supporter') for (let i = 0; i < items.length; i++) if (items[i].what === 'year') out.push(items[i]);
  return out;
}

/** A tier's words when it is paid once for a time, for oneself or for a friend (MEMBERSHIPS' are a running one's). */
export function timedLine(line, friend) {
  const s = line.replace(', while you are a member', '');
  return friend ? s.replace('just for you', 'just for them') : s;
}

/** The tiers that can be bought for a time, or given: each membership with its lengths, only where it has some. */
export function memberTiers(items) {
  const out = [];
  for (let i = 0; i < MEMBERSHIPS.length; i++) {
    const m = MEMBERSHIPS[i];
    const lengths = memberLengths(items, m.key);
    if (lengths.length) out.push({ key: m.key, name: m.name, mark: m.mark, line: m.line, points: m.points, lengths: lengths });
  }
  return out;
}

/** The tier whose page an item is on ("" for one that is no membership with lengths). */
export function tierOf(items, what) {
  if (kindOf(what) === 'member') return idOf(what).slice(0, idOf(what).lastIndexOf('-'));
  return what === 'year' && memberLengths(items, 'supporter').length ? 'supporter' : '';
}

/** A look's ways to get it, in the order its page shows them. */
export const OPTION_ORDER = ['set', 'lookskin', 'look', 'plate', 'emotes', 'entrance'];

/** The words of a look's ways, on its page (for a friend; "mine" for oneself); short: where two stand side by side. */
export const OPTION_WORDS = {
  set: { name: 'The whole set', line: 'Look, skin, nameplate, 8 emotes, entrance' },
  lookskin: { name: 'Look with its controller skin', short: 'Look with skin', line: 'Stream scenes and controller' },
  look: { name: 'Just the look', line: 'The stream scenes' },
  plate: { name: 'Nameplate', line: 'Round the picture and name' },
  emotes: { name: 'Emotes', line: '8 emotes with their sounds' },
  entrance: { name: 'Entrance', line: 'How they arrive in a session' },
};

/**
 * The pieces of a look's set as the right side shows them (the stage and the row under it: shopstage.js,
 * ShopStage.qml), in that order: what each is, in a few words for oneself, and the ways to get the look that hold it.
 */
export const PIECES = [
  { key: 'look', name: 'Look', line: 'Your stream scenes, alerts and music', ways: ['set', 'lookskin', 'look'] },
  { key: 'skin', name: 'Skin', line: 'On your controller, for everybody in the session to see', ways: ['set', 'lookskin'] },
  { key: 'plate', name: 'Nameplate', line: 'Round your picture and name', ways: ['set', 'plate'] },
  { key: 'emotes', name: 'Emotes', line: '8 to send in every session, each with its sound', ways: ['set', 'emotes'] },
  { key: 'entrance', name: 'Entrance', line: 'How you arrive in every session', ways: ['set', 'entrance'] },
];

/**
 * What the right side can show of a look, whichever way is chosen: [{key, name, line, what, inside}], the whole set
 * ("All") first where there is one. `inside`: the chosen way holds it (the others are shown dimmed: a look at them
 * costs nothing). [] when there is but one thing to show.
 * @param {Array} options the look's ways (lookPage())
 * @param {string} what the chosen one
 */
export function stagePieces(options, what) {
  const by = {};
  for (let i = 0; i < options.length; i++) by[kindOf(options[i].what)] = options[i];
  const kind = kindOf(what);
  const scenes = by.look || by.lookskin || by.set;
  const skin = (by.set && by.set.skin) || (by.lookskin && by.lookskin.skin) || '';
  const shown = { look: scenes ? 'look:' + idOf(scenes.what) : '', skin: skin ? 'skin:' + skin : '', plate: by.plate ? by.plate.what : '',
    emotes: by.emotes ? by.emotes.what : '', entrance: by.entrance ? by.entrance.what : '' };
  const out = [];
  if (by.set) out.push({ key: 'set', name: 'All', line: 'Everything of it, in one go', what: by.set.what, inside: kind === 'set' });
  for (let i = 0; i < PIECES.length; i++) {
    const p = PIECES[i];
    if (shown[p.key]) out.push({ key: p.key, name: p.name, line: p.line, what: shown[p.key], inside: p.ways.indexOf(kind) >= 0 });
  }
  return out.length > 1 ? out : [];
}

/** Which piece stands on the stage as a way is chosen: the whole set's all of it, a look's its scenes, a piece itself. */
export function stageStart(what) {
  const kind = kindOf(what);
  return kind === 'lookskin' ? 'look' : kind;
}

/**
 * The catalogue's words are a giver's ("theirs for good"); one's own shop says them to oneself, and a gift shop
 * says the words for oneself (PIECES) of the friend.
 */
export function ownWords(line) {
  return String(line || '').replace('theirs for good', 'yours for good').replace('of their choice', 'of your choice')
    .replace('for their stream', 'for your stream').replace('round their picture', 'round your picture')
    .replace('as they join', 'as you join').replace('to match with you', 'to match with a friend').replace('just for them', 'just for you');
}
export function theirWords(line) {
  return String(line || '').replace('how you arrive', 'how they arrive').replace('How you arrive', 'How they arrive').replace('you included', 'them included')
    .replace(/\byour\b/g, 'their').replace(/\bYour\b/g, 'Their');
}

function kindOf(what) {
  const s = String(what || '');
  const at = s.indexOf(':');
  return at > 0 ? s.slice(0, at) : s;
}

function idOf(what) {
  const s = String(what || '');
  const at = s.indexOf(':');
  return at > 0 ? s.slice(at + 1) : '';
}

/** The shelf an item stands on. */
export function shelfOf(item) {
  const kind = kindOf(item.what);
  if (kind === 'set') return 'sets';
  if (kind === 'look' || kind === 'lookskin') return 'looks';
  if (kind === 'plate') return 'plates';
  if (kind === 'emotes') return 'emotes';
  if (kind === 'entrance') return 'entrances';
  if (kind === 'skin') return 'skins';
  if (kind === 'match') return 'matching';
  if (kind === 'four' || kind === 'year' || kind === 'member') return 'more';
  return '';
}

/** The look an item belongs to ('' for one of its own: a skin without a look, a pack of its own, four, year). */
function lookOfItem(item) {
  const kind = kindOf(item.what);
  if (kind === 'set' || kind === 'look' || kind === 'lookskin') return idOf(item.what);
  if (kind === 'plate' || kind === 'emotes' || kind === 'entrance') return item.option ? item.look || '' : '';
  return '';
}

/**
 * The catalogue looked up once (asked for every card: a catalogue of hundreds was read through again for each of
 * them): each look's ways to get it by kind, the first of each as listed; each item by its what, the last as listed.
 */
let indexedItems = null;
let indexed = null;
function catalogueIndex(items) {
  if (items === indexedItems && indexed) return indexed;
  const pages = new Map();
  const byWhat = new Map();
  for (let i = 0; i < items.length; i++) {
    const it = items[i];
    byWhat.set(it.what, it);
    const kind = kindOf(it.what);
    if (OPTION_ORDER.indexOf(kind) < 0) continue;
    const look = lookOfItem(it);
    let page = pages.get(look);
    if (!page) {
      page = {};
      pages.set(look, page);
    }
    if (!page[kind]) page[kind] = it;
  }
  indexedItems = items;
  indexed = { pages: pages, byWhat: byWhat };
  return indexed;
}

/**
 * A look's own page: its name, its day and each way to get it, in OPTION_ORDER. [] of options
 * when nothing of it can be bought.
 * @param {Array} items the catalogue
 * @param {string} look the look's id
 */
export function lookPage(items, look) {
  const options = [];
  const page = catalogueIndex(items).pages.get(look);
  for (let k = 0; page && k < OPTION_ORDER.length; k++) {
    if (page[OPTION_ORDER[k]]) options.push(page[OPTION_ORDER[k]]);
  }
  return options;
}

/**
 * What a card stands for and the page it opens: a look's whole set, the look itself (one card a
 * look, its best way first chosen), a piece of a look (its page, that piece chosen), or an item of its
 * own (its own page, no options).
 */
function cardOf(item, look, name, line, price) {
  return { what: item.what, name: name, line: line, price: price, look: look, choose: item.what, kind: kindOf(item.what) };
}

/** Whether a look counts as new: out at most 7 days before today (YYYY-MM-DD). */
export function isNew(from, today) {
  if (!from || !today) return false;
  const a = Date.parse(from + 'T00:00:00Z');
  const b = Date.parse(today + 'T00:00:00Z');
  return !isNaN(a) && !isNaN(b) && b >= a && b - a < 7 * 86400000;
}

/**
 * The newest looks that can be bought, for the banner: [{look, name, from, what, price}] at most
 * `most`, newest first. A look without a day (one of the first ones) comes after every dated one.
 * @param {Array} items the catalogue
 * @param {Array} looks the looks as the server lists them ({id, name, from, earned})
 */
export function newest(items, looks, most) {
  const out = [];
  const list = (Array.isArray(looks) ? looks : []).filter((l) => l && !l.earned && typeof l.id === 'string');
  list.sort((a, b) => String(b.from || '').localeCompare(String(a.from || '')));
  for (let i = 0; i < list.length && out.length < (most || 3); i++) {
    const options = lookPage(items, list[i].id);
    if (!options.length) continue;
    out.push({ look: list[i].id, name: list[i].name || options[0].name, from: list[i].from || '', what: options[0].what, price: options[0].price,
      options: options });
  }
  return out;
}

/**
 * The shop's shelves: [{key, title, line, cards}] with each card {what, name, line, price, look,
 * choose, kind, mine, isNew}; empty shelves left out.
 * @param {Array} items the catalogue
 * @param {object} o {looks: the server's looks (for their names and days), today: 'YYYY-MM-DD',
 *   words: a search ('' for all), only: one shelf's key ('' for all), owns: (what) => bool for
 *   oneself (null for a friend), supporter: true when everything is one's own, friend: a gift shop
 *   (its words of the friend; one's own shop says them to oneself)}
 */
export function shelves(items, o) {
  o = o || {};
  const looks = Array.isArray(o.looks) ? o.looks : [];
  // each look's day, looked up once (the first as listed)
  const days = new Map();
  for (let i = 0; i < looks.length; i++) if (looks[i] && !days.has(looks[i].id)) days.set(looks[i].id, looks[i].from || '');
  const dayOf = (id) => days.get(id) || '';
  const words = String(o.words || '').trim().toLowerCase();
  const out = [];
  for (let s = 0; s < SHELVES.length; s++) {
    const shelf = SHELVES[s];
    if (o.only && o.only !== shelf.key) continue;
    const cards = [];
    const seenLooks = {};
    // each card's day: its look's (a look's own skin has its look's, skins have no day of their own)
    const dayOfCard = {};
    for (let i = 0; i < items.length; i++) {
      const it = items[i];
      if (shelfOf(it) !== shelf.key) continue;
      // On its own tab the year stands above the shelf, beside the tiers (not while searching: they are away then)
      if (o.only === 'more' && !words && kindOf(it.what) === 'year') continue;
      // A tier's lengths are chosen on its page, from its card above (memberTiers()): only a search lists each
      if (!words && kindOf(it.what) === 'member') continue;
      const look = lookOfItem(it);
      const dayLook = look || (shelf.key === 'skins' && typeof it.look === 'string' ? it.look : '');
      let card;
      if (shelf.key === 'looks') {
        // One card a look: the look itself, its page chosen on the look with its skin if there is one
        if (seenLooks[look]) continue;
        seenLooks[look] = true;
        const options = lookPage(items, look);
        let own = null;
        let both = null;
        for (let k = 0; k < options.length; k++) {
          if (kindOf(options[k].what) === 'look') own = options[k];
          if (kindOf(options[k].what) === 'lookskin') both = options[k];
        }
        const base = own || it;
        card = cardOf(base, look, base.name, both ? 'With its controller skin, or the look alone' : o.friend ? base.line : ownWords(base.line),
          both ? 'from ' + base.price : base.price);
        card.choose = (both || base).what;
        card.mine = mineOf(items, base.what, o);
      } else if (shelf.key === 'sets') {
        card = cardOf(it, look, it.name.replace(/, the whole set$/, ''), 'Look, skin, nameplate, emotes, entrance', it.price);
      } else {
        const named = it.name.replace(/ (nameplate|emotes|entrance)$/, '');
        card = cardOf(it, look, named, o.friend ? it.line : ownWords(it.line), it.price);
      }
      card.isNew = !!dayLook && isNew(dayOf(dayLook), o.today);
      if (card.mine === undefined) card.mine = mineOf(items, it.what, o);
      if (words && (card.name + ' ' + card.line + ' ' + it.name).toLowerCase().indexOf(words) < 0) continue;
      dayOfCard[card.what] = dayLook ? dayOf(dayLook) : '';
      cards.push(card);
    }
    // A look's things newest first (a look without a day after the dated ones), the rest as listed
    if (shelf.key === 'sets' || shelf.key === 'looks' || shelf.key === 'plates' || shelf.key === 'emotes' || shelf.key === 'entrances'
      || shelf.key === 'skins') {
      const at = {};
      for (let i = 0; i < cards.length; i++) at[cards[i].what] = i;
      cards.sort((a, b) => {
        const da = dayOfCard[a.what] || '';
        const db = dayOfCard[b.what] || '';
        return da === db ? at[a.what] - at[b.what] : db.localeCompare(da);
      });
    }
    if (cards.length) out.push({ key: shelf.key, title: shelf.title, line: shelf.line, cards: cards });
  }
  return out;
}

/**
 * Whether something is one's own already, bought for oneself: "included" (a supporter's), "yours",
 * or "" (not yet, or bought for a friend). A look with its skin is one's own when both are; a whole
 * set when the look, its skin and each piece of it on its page are. Any four skins and a year can
 * always be bought again.
 * @param {object} o {owns: (what) => bool for look:, skin:, plate:, emotes:, entrance:; supporter}
 */
export function mineOf(items, what, o) {
  if (!o || typeof o.owns !== 'function') return '';
  const kind = kindOf(what);
  if (kind === 'four' || kind === 'year' || kind === 'member') return '';
  if (o.supporter) return 'included';
  if (kind === 'lookskin' || kind === 'set') {
    const id = idOf(what);
    if (!o.owns('look:' + id)) return '';
    const item = catalogueIndex(items).byWhat.get(what) || null;
    if (item && item.skin && !o.owns('skin:' + item.skin)) return '';
    if (kind === 'set') {
      const options = lookPage(items, id);
      for (let i = 0; i < options.length; i++) {
        const k = kindOf(options[i].what);
        if ((k === 'plate' || k === 'emotes' || k === 'entrance') && !o.owns(options[i].what)) return '';
      }
    }
    return 'yours';
  }
  return o.owns(what) ? 'yours' : '';
}

/** How many cards each shelf has (for the shelf buttons), with "all". */
export function counts(items, o) {
  const all = shelves(items, { looks: o && o.looks, today: o && o.today });
  const out = { all: 0 };
  for (let i = 0; i < all.length; i++) {
    out[all[i].key] = all[i].cards.length;
    out.all += all[i].cards.length;
  }
  // The last tab has the memberships too, above its shelf (membershipView()): for oneself the three tiers, as a gift
  // those that can be given (memberTiers())
  const tiers = !o ? 0 : o.memberships === 'mine' ? MEMBERSHIPS.length : o.memberships === 'gift' ? memberTiers(items).length : 0;
  if (tiers) {
    out.more = (out.more || 0) + tiers;
    out.all += tiers;
  }
  return out;
}
