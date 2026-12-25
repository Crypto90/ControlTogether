// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Friends, chats, groups and status for the browser page (docs/friends.md; the protocol in
// docs/friends-protocol.md). The same client as the app's (gui/src/friends.cpp): the same state,
// the same requests to the friends server (server/friends/psrpt_friends.php), the same answers to
// every note, so that a browser is a device like the app on a computer. Everything sealed and
// opened goes through ./crypto.js.
//
// What a browser does its own way:
// - The state is one object in IndexedDB (./store.js), private keys as CryptoKeys in it. Only the
//   identity's two key pairs and a group's owner key can be exported, because a backup file, a
//   newly linked device and the page's other address (1.2.2's carry-over) carry them; the owner key is
//   kept as the app keeps it (hex).
// - Its card says device kind 2 (a web browser), its status "web": true.
// - It asks the server every 30 seconds while the page is visible, every 2 minutes while not.
// - WebCrypto is asynchronous, so what the app does in one go is guarded here: a conversation is
//   used by one message at a time (its ratchet is stored before the message goes out), the
//   messages to one friend leave in the order they were written, a group's own sender key seals
//   one message at a time, and a group's versions are signed one after the other.
//
// Usage:
//   const friends = new FriendsClient();
//   await friends.setStorage(new IndexedDbStore());
//   friends.addEventListener('change', render);   // also 'request', 'message', 'hosting', 'looked'
//   friends.setProfile(name, jpegBytes);
//   if (!friends.enabled) await friends.enable();
//
// Only here, not in the app: pushKey() and setPush() for the browser's push messages while the
// page is closed (./push.js, docs/friends.md "Web only").
//
// Every method that changes something returns a promise; nothing throws. idle() resolves once
// nothing is under way any more (tests wait for it).

import { withOldScheme } from '../scheme.js';
import { base64UrlDecode, base64UrlEncode, bytesEqual, concat, hex, truncateUtf8 } from '../bytes.js';
import { QUOTE_BYTES, mentions } from '../chatmarks.js';
import { MAX_REACTION_KINDS, MAX_REACTIONS_PER_PLAYER, validReaction } from '../proto.js';
import { DEFAULT_FRIENDS_URL, PAGE_URL } from '../servers.js';
import { pictureUrl as checkedPicture, saneImage } from '../imagecheck.js';
import { chatHtml, withEmoji } from './chattext.js';
import { cleanGift, cleanOpened, lineOf, makeGift, makeOpened } from './gift.js';
import { padField } from './pad.js';
import * as fc from './crypto.js';
import { publicFromPrivate } from './p256.js';
import { WriteQueue } from './store.js';

// The page's servers and its own address (../servers.js)
const DEFAULT_SERVER = DEFAULT_FRIENDS_URL;
const DEFAULT_PAGE = PAGE_URL;
/** One-time prekeys made at a time, and how few may be left on the server before more go up. */
const PREKEY_BATCH = 50;
const PREKEY_LOW = 20;
/** Private one-time prekeys kept: the ones the server gave out but nobody used go in the end. */
const PREKEYS_KEPT = 300;
/** A status is fresh this long; the own one is put again every minute. */
const STATUS_FRESH_MS = 3 * 60 * 1000;
const STATUS_PUT_MS = 60 * 1000;
/** A friend's status note counts only if it was written this close to now (a server could hand out an old one again). */
const STATUS_MAX_AGE_MS = 10 * 60 * 1000;
const DAY_MS = 24 * 3600 * 1000;
/** Signed prekeys are renewed after a week; the one before stays usable. */
const SPK_RENEW_MS = 7 * DAY_MS;
/** The friend code's alias is put again this often (the server keeps it 30 days), and tried again this long after a failure. */
const CODE_REFRESH_MS = 3 * DAY_MS;
const CODE_RETRY_MS = 10 * 60 * 1000;
const MESSAGES_KEPT = 500;
const CARD_CACHE_MS = 10 * 60 * 1000;
/** One card is asked for this many times in a row at most, then once in this while (#mayAsk). */
const CARD_ASKS = 60;
const CARD_ASK_MS = 10 * 1000;
/** Why the server never takes a card: it is not put again by itself. */
const CARD_REFUSED = ['banned', 'bad_card', 'bad_signature', 'malformed', 'version', 'unknown_op', 'too_big'];
const POLL_VISIBLE_MS = 30000;
const POLL_HIDDEN_MS = 120000;
/** What waits in the boxes is read in this many answers at most, the rest at the next poll. */
const POLL_ROUNDS = 200;
const CALL_TIMEOUT_MS = 15000;
const MAX_ANSWER = 4 * 1024 * 1024;
const DEVICE_KIND_WEB = 2;
/** Conversations kept per other device, and ephemeral keys remembered per other device. */
const SESSIONS_KEPT = 4;
const EKS_KEPT = 64;
/** A message's text, in UTF-8 bytes: with what sealing adds, a note stays under the server's 8 KB. */
const TEXT_MAX_BYTES = 3500;
/** A message's id as a reply names it, and a quote's writer: at most this many characters. */
const REPLY_ID_MAX = 64;
/** Muted until turned back on: a time that never comes. */
export const MUTE_FOREVER = 8640000000000000;
const MAX_GROUP_MEMBERS = 50;
/** A sender key is made anew at least this often (and whenever who is in the group changes). */
const SENDER_KEY_RENEW_MS = 7 * DAY_MS;
/** Group messages whose writer's sender key has not come yet wait this long, at most this many. */
const WAITING_MS = 7 * DAY_MS;
const WAITING_MAX = 200;
/** One that has waited this long asks for the key, and again this much later; a device's asking is answered this often. */
const KEY_ASK_MS = 60 * 1000;
const KEY_ASK_AGAIN_MS = DAY_MS;
const KEY_ANSWER_MS = 60 * 1000;
/** Sender keys of others in one note to an own device: with what sealing adds, it stays under the server's 8 KB. */
const KEYS_PER_NOTE = 20;
const KEYS_PER_ASK = 100;
/** Linking another device: how often the link box is looked at, and the size of the parts. */
const LINK_POLL_MS = 1500;
const LINK_CHUNK = 192 * 1024;
const LINK_GRACE_MS = 10000;
/** Switching off waits this long at most for the card without this device. */
const DISABLE_WAIT_MS = 10000;

const encoder = new TextEncoder();
const decoder = new TextDecoder();

// ------------------------------------------------------------------ small helpers

const b64 = base64UrlEncode;

/** base64url to bytes; null if it is none, or not `size` bytes long. */
function unb64(text, size) {
  if (typeof text !== 'string') return null;
  const out = base64UrlDecode(text);
  return out && (size === undefined || out.length === size) ? out : null;
}

function unhex(text, size) {
  if (typeof text !== 'string' || text.length % 2 || !/^[0-9a-fA-F]*$/.test(text)) return null;
  const out = new Uint8Array(text.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(text.substr(2 * i, 2), 16);
  return size === undefined || out.length === size ? out : null;
}

function str(v) {
  return typeof v === 'string' ? v : '';
}

function num(v) {
  return typeof v === 'number' && Number.isFinite(v) ? v : 0;
}

function isObject(v) {
  return v !== null && typeof v === 'object' && !Array.isArray(v);
}

function parseObject(text) {
  try {
    const v = JSON.parse(text);
    return isObject(v) ? v : {};
  } catch (e) {
    return {};
  }
}

function randomId() {
  return b64(fc.randomBytes(16));
}

function u32b(v) {
  const out = new Uint8Array(4);
  new DataView(out.buffer).setUint32(0, v >>> 0);
  return out;
}

function u16b(v) {
  const out = new Uint8Array(2);
  new DataView(out.buffer).setUint16(0, v & 0xffff);
  return out;
}

/** Standard base64 (with + / and padding), as Qt's toBase64 writes a picture into the profile. */
function standardBase64(bytes) {
  let s = '';
  for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
  return btoa(s);
}

/** Percent-encodes all but the unreserved characters, as QUrl::toPercentEncoding. */
function percentEncode(text) {
  return encodeURIComponent(text).replace(/[!'()*]/g, (c) => '%' + c.charCodeAt(0).toString(16).toUpperCase());
}

function sessionKey(fp, device) {
  return `${fp}:${hex(device)}`;
}

async function tokenHash(token) {
  return b64(await fc.sha256(unb64(token) || new Uint8Array(0)));
}

function sameBytes(a, b) {
  if (!a || !b) return !a && !b;
  return bytesEqual(a, b);
}

/** A promise that gives up after ms (and keeps no timer alive once it is settled). */
function withTimeout(p, ms) {
  let timer = null;
  const late = new Promise((resolve) => {
    timer = setTimeout(resolve, ms);
    if (timer && timer.unref) timer.unref();
  });
  return Promise.race([p, late]).finally(() => clearTimeout(timer));
}

/** The text cut to at most `max` bytes of UTF-8, without half a character at the end. */
function cutUtf8(text, max) {
  const bytes = encoder.encode(text);
  if (bytes.length <= max) return text;
  return decoder.decode(bytes.subarray(0, max)).replace(/�+$/, '');
}

/**
 * Reads "psrpt://friend/FP.LK" (or "controltogether://friend/…", since 0.9.0), "https://.../#f=FP.LK" or "FP.LK", each maybe with "?at=<server>".
 * @returns {{fp: Uint8Array, lk: Uint8Array, at: string}|null}
 */
export function parseFriendLink(text) {
  let s = withOldScheme(text).trim();
  const f = s.indexOf('#f=');
  if (f >= 0) s = s.slice(f + 3);
  else if (s.startsWith('psrpt://friend/')) s = s.slice(15);
  let at = '';
  const q = s.indexOf('?');
  if (q >= 0) {
    try {
      at = new URLSearchParams(s.slice(q + 1)).get('at') || '';
    } catch (e) {
      at = '';
    }
    s = s.slice(0, q);
  }
  const parts = s.split('.');
  if (parts.length !== 2) return null;
  const fp = unb64(parts[0], 16);
  const lk = unb64(parts[1], 16);
  return fp && lk ? { fp, lk, at } : null;
}

const COVER = /^https:\/\/image\.api\.playstation\.com\/[A-Za-z0-9._~/%-]{1,300}$/;

/** Trimmed, every run of white space one space, as QString::simplified. */
function simplified(text) {
  return str(text).replace(/\s+/g, ' ').trim();
}

/**
 * A session as a friend shows it (a join card in a chat, the room in a status): only what the
 * app knows to show, each checked; {} if it has no invite. The picture only from Sony's image
 * server, as in the public rooms: any other address would tell whoever runs it who looked.
 */
export function cleanRoom(r) {
  const out = {};
  if (!isObject(r)) return out;
  // "controltogether://" (since 0.9.0) as the "psrpt://" it stands for
  const invite = withOldScheme(str(r.invite));
  if (invite.length > 2000 || !(invite.startsWith('psrpt://') || invite.startsWith('https://'))) return out;
  out.invite = invite;
  const web = str(r.web);
  if (web.length <= 2000 && web.startsWith('https://')) out.web = web;
  for (const name of ['title', 'host', 'game']) {
    const text = simplified(r[name]).slice(0, 80);
    if (text) out[name] = text;
  }
  if (COVER.test(str(r.cover))) out.cover = r.cover;
  if (['ps5', 'ps4', 'pc', 'xbox'].includes(r.console)) out.console = r.console;
  if (['ask', 'watch', 'open'].includes(r.policy)) out.policy = r.policy;
  if (['all', 'turns', 'host', 'each'].includes(r.control)) out.control = r.control;
  const max = Number.isInteger(r.max) ? r.max : 0;
  const players = Number.isInteger(r.players) ? r.players : 0;
  if (max >= 2 && max <= 16 && players >= 1 && players <= max) {
    out.players = players;
    out.max = max;
  }
  if (r.talk === true) out.talk = true;
  return out;
}

// A link preview (made by the writer's app, as in a session's chat; the app's CleanEmbed): the
// texts' limits in UTF-8 bytes (coplay's kMaxChatUrl, kMaxChatSite, …) and the picture's
const MAX_EMBED_URL = 256;
const EMBED_TEXTS = [['site', 48], ['title', 100], ['description', 160]];
const MAX_EMBED_IMAGE = 5600;
const MAX_EMBED_SIDE = 800;

/** The first http(s) link in a text (the app's CoPlayLinkPreview::FirstLink), or ''. */
function firstLink(text) {
  const m = /https?:\/\/[^\s<>"']+/i.exec(text);
  if (!m) return '';
  let s = m[0];
  while (s && '.,;:!?)]}'.includes(s.at(-1))) s = s.slice(0, -1);
  return s;
}

function hrefOf(url) {
  try {
    return new URL(url).href;
  } catch (e) {
    return null;
  }
}

/**
 * A link preview as a friend sent it, as the app's CleanEmbed keeps it: only for a link that is
 * in the message itself (as typed, or as the writer's app wrote it, percent-encoded), short
 * texts, and a small JPEG whose size is read from its header. {} if there is nothing to show
 * but the link.
 */
export function cleanEmbed(e, text) {
  const out = {};
  if (!isObject(e)) return out;
  const url = str(e.url);
  if (!url || encoder.encode(url).length > MAX_EMBED_URL || !/^https?:\/\/[^\s<>"']+$/i.test(url)) return out;
  let parsed;
  try {
    parsed = new URL(url);
  } catch (err) {
    return out;
  }
  if ((parsed.protocol !== 'https:' && parsed.protocol !== 'http:') || !parsed.hostname) return out;
  const first = firstLink(str(text));
  if (!str(text).includes(url) && !(first && hrefOf(first) === parsed.href)) return out;
  out.url = url;
  for (const [name, max] of EMBED_TEXTS) {
    const value = decoder.decode(truncateUtf8(simplified(e[name]), max));
    if (value) out[name] = value;
  }
  const image = str(e.image);
  if (image && image.length <= Math.ceil(MAX_EMBED_IMAGE / 3) * 4 && /^[A-Za-z0-9+/]+={0,2}$/.test(image)) {
    let jpeg = null;
    try {
      jpeg = Uint8Array.from(atob(image), (c) => c.charCodeAt(0));
    } catch (err) {
      jpeg = null;
    }
    if (jpeg && jpeg.length <= MAX_EMBED_IMAGE && saneImage(jpeg, MAX_EMBED_SIDE) === 'jpeg') out.image = image;
  }
  if (!out.title && !out.description && !out.image) return {};
  return out;
}

/** A plan as sent: a title and 1 to 8 times (ms); null if it has no time. */
export function cleanPlan(p) {
  if (!isObject(p)) return null;
  const times = [];
  for (const t of Array.isArray(p.times) ? p.times : []) {
    if (typeof t === 'number' && Number.isFinite(t) && t > 0 && times.length < 8) times.push(t);
  }
  if (!times.length) return null;
  return { title: simplified(p.title).slice(0, 80), times };
}

/**
 * What a text answers, as received (docs/friends-protocol.md, "Replies"): `reply` only as a
 * string of at most 64 characters, `quote` only with both fields, `from` at most 64 characters,
 * its text on one line and cut to 160 bytes of UTF-8. {} if neither.
 */
export function cleanReply(p) {
  const out = {};
  if (!isObject(p)) return out;
  if (typeof p.reply === 'string' && p.reply.length > 0 && p.reply.length <= REPLY_ID_MAX) out.reply = p.reply;
  const q = p.quote;
  if (isObject(q) && typeof q.from === 'string' && q.from.length > 0 && q.from.length <= REPLY_ID_MAX && typeof q.text === 'string') {
    out.quote = { from: q.from, text: cutUtf8(simplified(q.text), QUOTE_BYTES) };
  }
  return out;
}

/** The start of a message as a reply quotes it: on one line, at most 160 bytes (a card or plan: its text; a gift: what it is, never its code). */
function quoteOf(m) {
  return cutUtf8(simplified(shownText(m)), QUOTE_BYTES);
}

/** A gift message in a word or two, without its code (gift.js): for the chat list, notifications, quotes and reports. */
function giftSummary(m) {
  const g = isObject(m.gift) ? m.gift : {};
  return `🎁 ${str(g.name) || lineOf(str(g.what))}`;
}

/** The text a message stands for outside its bubble: a gift's summary, else its text. */
function shownText(m) {
  return isObject(m.gift) ? giftSummary(m) : str(m.text);
}

/** A gift and a gift's receipt from a payload, as a client keeps them (gift.js). */
function takeGift(p, m) {
  delete m.gift;
  delete m.opened;
  const gift = cleanGift(p.gift);
  if (gift) m.gift = gift;
  const opened = cleanOpened(p.opened);
  if (opened) m.opened = opened;
}

/** A plan's answers as sent: one per time, 0 no, 1 maybe, 2 yes (anything else counts as no). */
export function cleanAnswers(v, times) {
  const a = Array.isArray(v) ? v : [];
  const out = [];
  for (let i = 0; i < times; i++) {
    const x = i < a.length ? a[i] : 0;
    out.push(Number.isInteger(x) ? Math.min(2, Math.max(0, x)) : 0);
  }
  return out;
}

/** Fingerprints from a list: each once, each a real one. */
export function fpsOf(v) {
  const out = [];
  for (const x of Array.isArray(v) ? v : []) {
    if (typeof x === 'string' && unb64(x, 16) && !out.includes(x)) out.push(x);
  }
  return out;
}

function sameSet(a, b) {
  return a.length === b.length && [...a].sort().join(',') === [...b].sort().join(',');
}

/**
 * What an admin signs for a version of a group: "psrpt group" || id || u32 version || u16 name ||
 * u8 add (1: everybody may add people) || members, admins, banned (each u8 count and the
 * fingerprints in the order of their bytes; base64url text sorts differently).
 */
export function groupSigned(gid, version, name, add, members, admins, banned) {
  const n = encoder.encode(name).slice(0, 200);
  const parts = [encoder.encode('psrpt group'), gid, u32b(version), u16b(n.length), n, new Uint8Array([add === 'all' ? 1 : 0])];
  for (const list of [members, admins, banned]) {
    const ids = list.map((fp) => unb64(fp, 16) || new Uint8Array(16)).sort(fc.compareBytes);
    parts.push(new Uint8Array([ids.length]), ...ids);
  }
  return concat(...parts);
}

/** A key pair from its private scalar (hex), as the app keeps group owner keys; null if it is none. */
async function pairFromHex(hexD, usage) {
  const d = unhex(hexD, 32);
  const pub = d ? await publicFromPrivate(d) : null;
  return pub ? fc.importKeyPair(concat(d, pub), { usage }) : null;
}

/** An identity from a backup: the private scalars as hex (as the app writes them), or d || pub. */
async function importIdentity(stored) {
  const pair = async (text, usage) => {
    let data = unhex(text);
    if (data && data.length === 32) {
      const pub = await publicFromPrivate(data);
      if (!pub) return null;
      data = concat(data, pub);
    }
    return data && data.length === 97 ? fc.importKeyPair(data, { usage, extractable: true }) : null;
  };
  const iks = await pair(stored.iks, 'ecdsa');
  const ikd = await pair(stored.ikd, 'ecdh');
  return iks && ikd ? fc.completeIdentity({ iks, ikd }) : null;
}

/**
 * What a backup, a linked device and the page's other address (1.2.2's carry-over) get of a browser's
 * friends: everything but this device's own keys and conversations, as plain JSON. The identity's
 * two private scalars as hex, as the app writes them (they are made exportable for this); null
 * while friends are off. $myState and $myFree: the status as it is now, the stored one otherwise.
 * $keys (linking only, never a file): with the groups' sender keys as they are here, so that the
 * new device reads on where this one is.
 */
export async function friendsBundle(state, myState = undefined, myFree = undefined, keys = false) {
  if (!isObject(state) || !isObject(state.identity) || !state.identity.iks || !state.identity.ikd) return null;
  const bundle = {};
  for (const [k, v] of Object.entries(state)) {
    // The friend code comes from the link key; each device puts it on the server it uses
    if (k !== 'device' && k !== 'sessions' && k !== 'bundle_opks' && k !== 'identity' && k !== 'groups' && k !== 'code') bundle[k] = v;
  }
  const id = state.identity;
  // As the app writes it: the private scalars as hex
  bundle.identity = {
    iks: hex((await fc.exportPrivate(id.iks)).subarray(0, 32)),
    ikd: hex((await fc.exportPrivate(id.ikd)).subarray(0, 32)),
  };
  const settings = isObject(state.settings) ? state.settings : {};
  bundle.settings = { ...settings, state: myState ?? (str(settings.state) || 'online'), free: myFree ?? str(settings.free) };
  // A group's sender key is each device's own, and so is what it waits and has asked for
  const groups = {};
  for (const [gid, g] of Object.entries(isObject(state.groups) ? state.groups : {})) {
    if (!isObject(g)) continue;
    const { mine, chains, waiting, asked, ...rest } = g;
    groups[gid] = rest;
    if (!keys || g.left === true) continue;
    rest.chains = keysOf(g);
    // This device's messages too: its key as the others have it
    if (isObject(mine) && mine.sign && isObject(state.device)) {
      rest.chains[`${state.fp}:${state.device.id}`] = { chain: mine.chain, iter: mine.iter, ck: mine.ck, pub: b64(mine.sign.pub) };
    }
  }
  bundle.groups = groups;
  return bundle;
}

/** Somebody else's sender key as kept: the chain key and its skipped message keys in hex. */
function saveTheirChain(c) {
  const skipped = {};
  for (const [i, mk] of c.skipped) skipped[String(i)] = hex(mk);
  return { chain: c.chain, iter: c.iter, ck: hex(c.ck), pub: b64(c.signPub), skipped };
}

/** The others' sender keys a group has here, for an own other device: without the keys of messages that were skipped. */
function keysOf(g) {
  const out = {};
  for (const [key, c] of Object.entries(isObject(g.chains) ? g.chains : {})) {
    if (isObject(c)) out[key] = { chain: c.chain, iter: c.iter, ck: c.ck, pub: c.pub };
  }
  return out;
}

function loadTheirChain(c) {
  if (!isObject(c)) return null;
  const ck = unhex(c.ck, 32);
  const signPub = unb64(c.pub, 65);
  if (!ck || !signPub) return null;
  const skipped = new Map();
  for (const [k, v] of Object.entries(isObject(c.skipped) ? c.skipped : {})) {
    const mk = unhex(v, 32);
    if (mk) skipped.set(Number(k) >>> 0, mk);
  }
  return { chain: num(c.chain) >>> 0, iter: num(c.iter) >>> 0, ck, signPub, skipped };
}

/** A card's picture is at most this long, as base64. */
const MAX_PICTURE_TEXT = 16000;
/** The pictures looked at lately (imagecheck.js), by their text: each is shown again with every change of the list. */
const looked = new Map();

/** Somebody's picture as their card has it (base64), as a data: address; '' unless it is one of a sane size. */
function pictureUrl(avatar) {
  const text = str(avatar);
  if (!text || text.length > MAX_PICTURE_TEXT) return '';
  let url = looked.get(text);
  if (url === undefined) {
    url = checkedPicture(text);
    looked.set(text, url);
    if (looked.size > 200) looked.delete(looked.keys().next().value);
  }
  return url;
}

/** The picture a card has, to be kept with who it is of: '' unless it may be shown (pictureUrl()). */
function cleanAvatar(v) {
  return pictureUrl(v) ? v : '';
}

/** Bring your friends: minutes played together before a new friend vouches; how long one is new. */
export const BRING_MINUTES = 20;
const NEW_FOR_MS = 14 * 24 * 3600 * 1000;

/** A profile's "invite": an invite code of the looks server's (10 letters) as it is, else ''. */
function inviteField(v) {
  return typeof v === 'string' && /^[2-9a-hjkmnp-z]{10}$/.test(v) ? v : '';
}

/** Each kind of thing one can own, as the shop names it (shopmodel.js): "<kind>:<id>". */
const OWNED_ITEM = /^(?:look|skin|plate|emotes|entrance):[a-z0-9][a-z0-9-]{0,39}$/;
/** At most this many owned things in one note (docs/friends-protocol.md "Owned"). */
export const OWNED_MOST = 600;

/** What is owned, as told ({items, all}), only well-formed; null for nothing usable. */
export function ownedField(v) {
  if (!isObject(v)) return null;
  const items = Array.isArray(v.items) ? [...new Set(v.items.filter((x) => typeof x === 'string' && OWNED_ITEM.test(x)))].slice(0, OWNED_MOST) : [];
  return { items: items.sort(), all: v.all === true };
}

/**
 * A profile's "plate": a nameplate's id as it is (of the looks server's list, which may come after: any
 * id of its form, as coplay's NameplateIdForm), else ''.
 */
function plateField(v) {
  return typeof v === 'string' && /^[a-z0-9][a-z0-9-]{0,31}$/.test(v) ? v : '';
}

function avatarUrl(f) {
  return pictureUrl(f.avatar);
}

/** A friend record's name, as the app reads it: the record's own if it has one, else the fallback. */
function nameOr(record, fallback) {
  return isObject(record) && typeof record.name === 'string' ? record.name : fallback;
}

// ------------------------------------------------------------------ the client

export class FriendsClient extends EventTarget {
  #fetch;
  #timers;
  #store = null;
  #queue = null;
  #server = DEFAULT_SERVER;
  #enabled = false;
  /** The store has friends that could not be read: they stay as they are until the player starts new. */
  #unreadable = false;
  /** Switched off: what is left of the state is not written any more. */
  #discard = false;
  /** Counts up with every switch on or off: a late clean-up never touches a newer identity. */
  #generation = 0;
  #online = false;
  #problem = '';
  #background = false;
  #myState = 'online';
  #myFree = '';
  #activity = '';
  #room = null;
  #profileName = '';
  #profileAvatar = null;
  /** The own controller in its look (pad.js), or null: friends see it next to the name. */
  #profilePad = null;
  /** The own nameplate's id (nameplates.js), or '': friends see its frame and colours. */
  #profilePlate = '';
  /** Which of these two ('pad', 'plate') were set since the page started: a change is told to the friends once it is on the card. */
  #lookSet = new Set();
  /** What this app owns (setOwned), null while it does not know: a browser owns nothing it could tell. */
  #owned = null;
  /** The own invite code of Bring your friends (the looks server's), or '': on the card for new friends. */
  #profileInvite = '';
  /** Everything kept: the app's state object, with CryptoKeys where the app has hex. */
  #state = {};
  /** Friends' statuses as last read (fp -> status), when each card was fetched (fp -> ms): not kept. */
  #statuses = new Map();
  #cardFetched = new Map();
  /** By when each card may be asked for as at first again (fp -> ms of performance.now(); #mayAsk): not kept. */
  #cardAsks = new Map();
  /** Cards read before (base64url -> promise of the card), and the safety codes (fp -> text). */
  #decoded = new Map();
  #safety = new Map();
  /** The own devices, from the newest own card known: each {id, kind, me}. */
  #devicesList = [];
  /** Seconds this clock is behind the server's, once the server said so. */
  #clockOffset = 0;
  #statusInFlight = false;
  #statusAgain = false;
  /** The status note was taken away (invisible, or shown to nobody). */
  #statusHidden = false;
  #publishing = null;
  #publishAgain = false;
  /** The card is not on the server as it should be: put again at the next poll. */
  #cardDue = false;
  #toppingUp = false;
  #polling = null;
  #pollAgain = false;
  #busy = 0;
  #idleWaiters = [];
  #lockTail = Promise.resolve();
  #lines = new Map();
  #pollTimer = null;
  #statusTimer = null;
  #onVisibility = null;
  /** Linking another device, while it runs: {side, state, code, text, secret, ek, key, commit, box, busy, timer}. */
  #link = null;
  /** Counts the sender keys that came: a group message waiting for one is tried again. */
  #keysCame = 0;
  /** When a device that asked for sender keys was last answered ("group|fp:device" -> ms). */
  #keysAnswered = new Map();
  /** The push subscription last given to the server, and the group boxes it was given with. */
  #pushSub = null;
  #pushGroups = '';
  /** The own friend code's alias on its way to the server. */
  #codeBusy = false;
  /** Friend codes looked up, and the links they stand for (digits -> link); not kept. */
  #codeLinks = new Map();

  /**
   * @param {{fetch?: Function, timers?: boolean}} options timers: false asks the server only on
   *   refresh() and puts the status only on changes (tests)
   */
  constructor({ fetch: fetchFn = null, timers = true } = {}) {
    super();
    this.#fetch = fetchFn || ((...args) => globalThis.fetch(...args));
    this.#timers = timers;
  }

  // ---------------------------------------------------------------- setup

  /** Where the state is kept (./store.js); reads it, and starts asking the server if friends are on. */
  setStorage(store) {
    return this.#task(async () => {
      this.#stopTimers();
      this.#store = store;
      // Written only once it was read: until then, and if it cannot be, nothing goes over what is there
      this.#queue = null;
      this.#state = {};
      this.#enabled = false;
      this.#discard = false;
      this.#statusHidden = false;
      this.#devicesList = [];
      this.#statuses.clear();
      this.#safety.clear();
      this.#cardFetched.clear();
      this.#unreadable = false;
      // What the store before had against it (another tab had it) is not this one's
      this.#problem = '';
      if (store && store.claim && !(await store.claim())) {
        // Another tab is this browser's device: this one neither reads nor writes the state
        this.#problem = 'Friends are open in another tab of this browser.';
        this.#changed();
        return;
      }
      let loaded = null;
      try {
        loaded = store ? await store.load() : null;
      } catch (e) {
        console.warn('friends:', e);
        this.#unreadable = true;
        this.#problem = 'The friends of this browser cannot be read right now. Nothing was changed.';
        this.#changed();
        return;
      }
      if (store) this.#queue = new WriteQueue(store, () => this.#state);
      if (isObject(loaded)) {
        this.#state = loaded;
        this.#enabled = isObject(loaded.identity) && !!loaded.identity.iks;
        this.#server = str(loaded.server) || DEFAULT_SERVER;
        const settings = isObject(loaded.settings) ? loaded.settings : {};
        this.#myState = str(settings.state) || 'online';
        this.#myFree = str(settings.free);
      }
      if (this.#enabled) {
        this.#startTimers();
        if (this.#timers) {
          this.#poll();
          this.#spawn(this.#putStatus());
        }
        this.#spawn(this.#refreshDevices());
      }
      this.#changed();
    });
  }

  /** Reads the store once more, after it could not be read. */
  readAgain() {
    return this.#unreadable ? this.setStorage(this.#store) : Promise.resolve();
  }

  /**
   * Gives up friends that cannot be read (the player was asked): they are put aside in the store and
   * friends are off here, ready to be switched on, restored or linked. Nothing is changed if they
   * can be read by now, or cannot be put aside (`unreadable` says so still).
   */
  startNew() {
    return this.#task(async () => {
      await this.readAgain();
      if (!this.#unreadable) return;
      await this.#store.putAside();
      await this.readAgain();
    });
  }

  /** The friends server; empty or blank for the default one. */
  setServer(url) {
    return this.#task(async () => {
      const trimmed = String(url ?? '').trim();
      const next = trimmed || DEFAULT_SERVER;
      if (next === this.#server) return;
      this.#server = next;
      if (this.#enabled) {
        // Everything starts again on the other server: the card, the prekeys, the boxes
        this.#state.server = this.server;
        delete this.#state.device.next_opk;
        // The friend code goes to the other server too
        if (isObject(this.#state.code)) {
          delete this.#state.code.at;
          delete this.#state.code.tried;
        }
        this.#cardFetched.clear();
        this.#statuses.clear();
        this.#codeLinks.clear();
        await this.#save();
        this.#publishCard();
      }
      this.#changed();
    });
  }

  /** The name and picture (JPEG bytes, at most 4 KB) friends see. */
  setProfile(name, avatarJpeg = null) {
    const n = String(name ?? '').slice(0, 32);
    // The card carries a small picture only (a whole request has to fit in 8 KB)
    const a = avatarJpeg instanceof Uint8Array && avatarJpeg.length && avatarJpeg.length <= 4096 ? avatarJpeg.slice() : null;
    if (n === this.#profileName && sameBytes(a, this.#profileAvatar)) return Promise.resolve();
    this.#profileName = n;
    this.#profileAvatar = a;
    return this.#enabled ? this.#publishCard() : Promise.resolve();
  }

  /**
   * The own controller in its look, as friends see it next to the name (pad.js: a skin or a free
   * colour on a shape; null for none). A change goes on the card, and the friends are told, so
   * that it is there at once (docs/friends.md "Their controller").
   */
  setPad(pad) {
    const p = padField(pad);
    if (JSON.stringify(p) === JSON.stringify(this.#profilePad)) return Promise.resolve();
    this.#profilePad = p;
    this.#lookSet.add('pad');
    return this.#enabled ? this.#publishCard() : Promise.resolve();
  }

  /**
   * The own nameplate (nameplates.js: its id, '' for none), as friends see it round the picture and
   * in the name (docs/friends.md "Their nameplate"). Told like the controller.
   */
  setPlate(id) {
    const p = plateField(id);
    if (p === this.#profilePlate) return Promise.resolve();
    this.#profilePlate = p;
    this.#lookSet.add('plate');
    return this.#enabled ? this.#publishCard() : Promise.resolve();
  }

  /**
   * What this app owns ({items: ["look:<id>", "skin:<id>", "plate:<id>", "emotes:<id>", "entrance:<id>"],
   * all: true for a supporter}), told to the friends while sharing it is on (docs/friends-protocol.md
   * "Owned"), so that nobody gives one something twice. Told once for each change.
   */
  setOwned(owned) {
    const o = ownedField(owned);
    if (JSON.stringify(o) === JSON.stringify(this.#owned)) return Promise.resolve();
    this.#owned = o;
    return this.#tellOwned();
  }

  /** Whether friends are told what one owns (on unless switched off). */
  get shareOwned() {
    return this.#state.share_owned !== false;
  }

  setShareOwned(on) {
    if ((on !== false) === this.shareOwned) return Promise.resolve();
    if (on === false) this.#state.share_owned = false;
    else delete this.#state.share_owned;
    this.#changed();
    return this.#save().then(() => this.#tellOwned());
  }

  /** The note of what one owns for a friend; {off} once switched off; null while nothing is known. */
  #ownedPayload() {
    if (!this.shareOwned) return { t: 'owned', off: true };
    return this.#owned ? { t: 'owned', items: this.#owned.items, all: this.#owned.all } : null;
  }

  async #tellOwned() {
    const p = this.#ownedPayload();
    if (!this.#enabled || !p) return;
    const key = JSON.stringify(p);
    if (this.#state.owned_told === key) return;
    this.#state.owned_told = key;
    await this.#save();
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (f.state === 'friend') this.#spawn(this.#sendPayload(fp, p, false));
    }
  }

  /**
   * One's invite code of Bring your friends (docs/friends.md "Bring your friends"; the looks server's
   * action=invite), '' for none: on the card, sealed as the rest, so that a friend new to
   * ControlTogether who comes through one's link can vouch for one after playing together.
   */
  setInvite(r) {
    const code = inviteField(r);
    if (code === this.#profileInvite) return Promise.resolve();
    this.#profileInvite = code;
    return this.#enabled ? this.#publishCard() : Promise.resolve();
  }

  /**
   * Bring your friends as this browser sees it: who came through one's link ({fp, name, avatar,
   * minutes, done}: 20 minutes played together), and the friend one came through oneself, if one is
   * new ({fp, name, r, minutes, vouched}), or null.
   */
  get bring() {
    const brought = [];
    let came = null;
    if (!this.#enabled) return { brought, came };
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (f.state !== 'friend') continue;
      const minutes = Math.floor(num(f.together_ms) / 60000);
      if (f.brought === true) {
        brought.push({ fp, name: str(f.name), avatar: avatarUrl(f), minutes: Math.min(minutes, BRING_MINUTES), done: minutes >= BRING_MINUTES });
      }
      if (isObject(f.came) && inviteField(f.came.r)) {
        came = { fp, name: str(f.name), r: f.came.r, minutes: Math.min(minutes, BRING_MINUTES), vouched: f.came.vouched === true };
      }
    }
    brought.sort((x, y) => Number(y.done) - Number(x.done) || y.minutes - x.minutes);
    return { brought, came };
  }

  /**
   * Some time played together in a session with these players (their names as the session shows
   * them): a friend of Bring your friends among them (one who came through one's link, or the one
   * one came through) gets the time. The friend one came through, once 20 minutes are together, is
   * vouched for: 'vouch' ({fp, r}) tells the app, which signs it with its installation key and then
   * calls vouched().
   */
  played(names, ms) {
    if (!this.#enabled || !(ms > 0)) return Promise.resolve();
    const here = new Set((Array.isArray(names) ? names : []).map((n) => str(n)).filter((n) => n));
    let changed = false;
    const due = [];
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (f.state !== 'friend' || !(f.brought === true || isObject(f.came)) || !here.has(str(f.name))) continue;
      const before = num(f.together_ms);
      if (before >= BRING_MINUTES * 60000 && !(isObject(f.came) && f.came.vouched !== true)) continue;
      f.together_ms = before + Math.min(ms, 120000);
      changed = true;
      if (isObject(f.came) && f.came.vouched !== true && f.together_ms >= BRING_MINUTES * 60000) due.push({ fp, r: f.came.r });
    }
    if (!changed) return Promise.resolve();
    this.#changed();
    for (const d of due) this.#emit('vouch', d);
    return this.#save();
  }

  /** The friend one came through was vouched for (or cannot be any more): asked no more. */
  vouched(fp) {
    const f = this.#friendsObj()[fp];
    if (!f || !isObject(f.came) || f.came.vouched === true) return Promise.resolve();
    f.came.vouched = true;
    this.#changed();
    return this.#save();
  }

  /** New to ControlTogether: friends switched on here lately, and no friend yet but maybe `fp`. */
  #isNew(fp) {
    const born = num(this.#state.born);
    if (!born || Date.now() - born > NEW_FOR_MS) return false;
    return !Object.entries(this.#friendsObj()).some(([k, f]) => k !== fp && f.state === 'friend');
  }

  /** What this browser is doing, for the status: "In a session with friends", a room to join (or null). */
  setActivity(text, room = null) {
    const t = String(text ?? '');
    const clean = isObject(room) && Object.keys(room).length ? cleanRoom(room) : {};
    const r = Object.keys(clean).length ? clean : null;
    if (t === this.#activity && JSON.stringify(r) === JSON.stringify(this.#room)) return Promise.resolve();
    this.#activity = t;
    this.#room = r;
    return this.#enabled ? this.#task(() => this.#putStatus()) : Promise.resolve();
  }

  /** Asking the server less often, as for a hidden page. */
  setBackground(inBackground) {
    this.#background = !!inBackground;
    if (this.#pollTimer !== null) this.#schedulePoll();
  }

  /** Stops asking the server (the state stays as it is). */
  close() {
    this.#stopTimers();
    this.cancelLinking();
    if (this.#store && this.#store.close) this.#store.close();
  }

  // ---------------------------------------------------------------- properties

  static get defaultServer() {
    return DEFAULT_SERVER;
  }

  get defaultServer() {
    return DEFAULT_SERVER;
  }

  get enabled() {
    return this.#enabled;
  }

  get online() {
    return this.#online;
  }

  /** The friends are there but could not be read: readAgain() or startNew(), nothing else brings them on. */
  get unreadable() {
    return this.#unreadable;
  }

  /** A store that was not read, or that another tab has: nothing is switched on here. */
  get #barred() {
    return !!this.#store && !this.#queue;
  }

  get problem() {
    return this.#problem;
  }

  /** The friends server, empty for the default one. */
  get server() {
    return this.#server === DEFAULT_SERVER ? '' : this.#server;
  }

  /** Work under way (requests, sealing, storing). */
  get pending() {
    return this.#busy;
  }

  /** The name this player goes by (the profile's), which "@" mentions them with. */
  get profileName() {
    return this.#profileName;
  }

  get fingerprint() {
    return this.#enabled ? str(this.#state.fp) : '';
  }

  #linkPart() {
    const lk = unhex(this.#state.lk, 16) || new Uint8Array(0);
    let s = `${this.#state.fp}.${b64(lk)}`;
    if (this.#server !== DEFAULT_SERVER) s += `?at=${percentEncode(this.#server)}`;
    return s;
  }

  /** The own friend link for the app, as people see and copy it (apps from 0.9.0 read it; parseFriendLink both). */
  get link() {
    return this.#enabled ? `controltogether://friend/${this.#linkPart()}` : '';
  }

  /** The own friend link for a web browser. */
  get webLink() {
    return this.#enabled ? `${DEFAULT_PAGE}#f=${this.#linkPart()}` : '';
  }

  /** The own friend code, twelve digits for the link, as shown ("1234 5678 9012"); empty until the server has it. */
  get friendCode() {
    const c = this.#state.code;
    // Shown once the server has it: a code it does not know would lead nowhere
    if (!this.#enabled || !isObject(c) || c.lk !== this.#state.lk || !(num(c.at) > 0)) return '';
    return fc.formatFriendCode(str(c.digits));
  }

  /** Linking another device: "" (not), "waiting", "code" (both show linkCode), "sending", "receiving", "done", "failed". */
  get linkState() {
    return this.#link ? this.#link.state : '';
  }

  /** The six digits both devices show, to compare. */
  get linkCode() {
    return this.#link ? this.#link.code : '';
  }

  /** On the device that has the friends: what the new device needs (psrpt://link/...). */
  get linkText() {
    return this.#link ? this.#link.text : '';
  }

  /** The devices of this identity: id (hex), kind (1 the app, 2 a web browser), me (this one). */
  get devices() {
    return this.#enabled ? this.#devicesList.map((d) => ({ ...d })) : [];
  }

  /** Each: fp, name, avatar (data URL), state (online, away, busy, web, offline), activity, room, free, checked, safety, pad (pad.js, or null), plate (nameplates.js id, or ''). */
  get friends() {
    const out = [];
    if (!this.#enabled) return out;
    const now = Date.now();
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (f.state !== 'friend') continue;
      const st = this.#statuses.get(fp);
      const fresh = !!st && now - num(st.seen) < STATUS_FRESH_MS;
      let s = fresh ? str(st.state) || 'online' : 'offline';
      if (fresh && st.web === true && s === 'online') s = 'web';
      out.push({
        fp, name: str(f.name), avatar: avatarUrl(f), state: s,
        activity: fresh ? str(st.activity) : '',
        room: fresh && isObject(st.room) ? { ...st.room } : null,
        free: fresh ? str(st.free) : '',
        checked: f.checked === true,
        safety: this.#safety.get(fp) || '',
        pad: padField(f.pad),
        plate: plateField(f.plate),
        owned: isObject(f.owned) ? ownedField(f.owned) : null,
      });
    }
    // Who plays or is online first, then by name
    out.sort((x, y) => {
      const xo = x.state !== 'offline';
      const yo = y.state !== 'offline';
      if (xo !== yo) return xo ? -1 : 1;
      const a = x.name.toLowerCase();
      const b = y.name.toLowerCase();
      return a < b ? -1 : a > b ? 1 : 0;
    });
    return out;
  }

  /**
   * A host's ask in a session whether we are its friend (it lets its friends control its computer,
   * docs/remote-desktop.md): the proof to send back when the host is one of our friends and its
   * signature in the ask is good, else null. Only that host can read who answered.
   * @param {Uint8Array} ask the FriendAsk's payload
   * @param {Uint8Array} helloNonce the nonce of our Hello on that connection
   */
  async answerFriendAsk(ask, helloNonce) {
    const id = this.#enabled ? this.#identity() : null;
    if (!id) return null;
    const fps = [];
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      const bytes = f.state === 'friend' ? unb64(fp, 16) : null;
      if (bytes) fps.push(bytes);
    }
    // Only the card of the friend the ask names is opened: its keys check the host's signature
    const named = await fc.friendAskedBy(fps, ask);
    const card = named ? await this.#decode(str(isObject(this.#state.cards) ? this.#state.cards[b64(named)] : '')) : null;
    if (!card || !bytesEqual(card.fp, named)) return null;
    const answer = await fc.answerFriendAsk(id, [{ fp: card.fp, iks: card.iks, ikd: card.ikd }], helloNonce, ask);
    return answer ? answer.proof : null;
  }

  /** Each: fp, name, avatar, text, incoming, unsent, at. */
  get requests() {
    const out = [];
    if (!this.#enabled) return out;
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (f.state !== 'incoming' && f.state !== 'requested') continue;
      out.push({ fp, name: str(f.name), avatar: avatarUrl(f), text: str(f.text), incoming: f.state === 'incoming', unsent: f.unsent === true,
        at: num(f.since) });
    }
    return out;
  }

  /** Each: fp, name. */
  get blocked() {
    if (!this.#enabled) return [];
    return Object.entries(this.#friendsObj()).filter(([, f]) => f.state === 'blocked').map(([fp, f]) => ({ fp, name: str(f.name) }));
  }

  /**
   * Each: id, kind ("friend" or "group"), title, avatar, last, at, unread, mentions (of the unread,
   * how many name this player), muted and mutedUntil, and for a group also members (how many) and
   * left; the newest first. Every group shows, also before its first message.
   */
  get chats() {
    const out = [];
    if (!this.#enabled) return out;
    const chats = isObject(this.#state.chats) ? this.#state.chats : {};
    const friends = this.#friendsObj();
    const groups = isObject(this.#state.groups) ? this.#state.groups : {};
    const ids = Object.keys(chats);
    for (const gid of Object.keys(groups)) if (!ids.includes(gid)) ids.push(gid);
    for (const id of ids) {
      const c = isObject(chats[id]) ? chats[id] : {};
      const msgs = Array.isArray(c.m) ? c.m : [];
      const g = isObject(groups[id]) ? groups[id] : null;
      if (!msgs.length && !g) continue;
      const last = msgs.length ? msgs[msgs.length - 1] : null;
      const f = isObject(friends[id]) ? friends[id] : {};
      const entry = { id, kind: g ? 'group' : 'friend', title: g ? str(g.name) : str(f.name), avatar: g ? '' : avatarUrl(f) };
      if (g) {
        entry.members = Array.isArray(g.members) ? g.members.length : 0;
        entry.left = g.left === true;
      }
      const card = last && isObject(last.join) ? last.join : null;
      const cardTitle = card && typeof card.title === 'string' ? card.title : 'a session';
      let line = !last ? 'No messages yet'
        : last.deleted === true ? 'Message deleted'
          : isObject(last.gift) ? (last.mine === true ? `You gave a gift: ${giftSummary(last).slice(3)}` : `A gift for you: ${giftSummary(last).slice(3)}`)
          : !card ? str(last.text)
            : last.mine === true ? `You invited them to ${cardTitle}` : `Invites you to ${cardTitle}`;
      // In a group: who wrote it
      if (g && last && last.system !== true) {
        const from = str(last.from);
        const names = isObject(g.names) ? g.names : {};
        const who = last.mine === true ? 'You' : nameOr(friends[from], str(names[from]));
        if (who) line = `${who}: ${line}`;
      }
      entry.last = line;
      entry.at = last ? num(last.at) : num(g.made);
      const seen = num(c.seen);
      // A stand-in for a deleted message is nothing to read
      const unread = msgs.filter((m) => m.mine !== true && m.system !== true && m.deleted !== true && num(m.at) > seen);
      entry.unread = unread.length;
      entry.mentions = unread.filter((m) => mentions(str(m.text), this.#profileName)).length;
      entry.muted = num(c.mute) > Date.now();
      entry.mutedUntil = entry.muted ? num(c.mute) : 0;
      out.push(entry);
    }
    out.sort((a, b) => b.at - a.at);
    return out;
  }

  /** What is new to read, in all chats; a muted chat counts only the messages that name this player. */
  get unread() {
    return this.chats.reduce((n, c) => n + (c.muted ? c.mentions : c.unread), 0);
  }

  get myState() {
    return this.#myState;
  }

  set myState(s) {
    this.setMyState(s);
  }

  get myFree() {
    return this.#myFree;
  }

  set myFree(text) {
    this.setMyFree(text);
  }

  get showStatus() {
    return str(this.#settings().show_status) || 'all';
  }

  set showStatus(who) {
    this.setShowStatus(who);
  }

  get showGame() {
    const v = this.#settings().show_game;
    return typeof v === 'boolean' ? v : true;
  }

  set showGame(on) {
    this.setShowGame(on);
  }

  /** On or off: "always" or "never"; "ask" from older states counts as on. */
  get friendsJoin() {
    return str(this.#settings().friends_join) === 'never' ? 'never' : 'always';
  }

  set friendsJoin(who) {
    this.setFriendsJoin(who);
  }

  /** Read receipts, both ways: off sends none and shows none. */
  get readReceipts() {
    const v = this.#settings().read_receipts;
    return typeof v === 'boolean' ? v : true;
  }

  set readReceipts(on) {
    this.setReadReceipts(on);
  }

  setMyState(s) {
    if (s === this.#myState || !['online', 'away', 'busy', 'invisible'].includes(s)) return Promise.resolve();
    this.#myState = s;
    return this.#settingChanged();
  }

  setMyFree(text) {
    const t = String(text ?? '');
    if (t === this.#myFree) return Promise.resolve();
    this.#myFree = t.slice(0, 80);
    return this.#settingChanged();
  }

  setShowStatus(who) {
    this.#settings(true).show_status = who === 'nobody' ? 'nobody' : 'all';
    return this.#settingChanged();
  }

  setShowGame(on) {
    this.#settings(true).show_game = !!on;
    return this.#settingChanged();
  }

  setFriendsJoin(who) {
    this.#settings(true).friends_join = who === 'never' ? 'never' : 'always';
    return this.#settingChanged();
  }

  setReadReceipts(on) {
    this.#settings(true).read_receipts = !!on;
    this.#changed();
    return this.#save();
  }

  #settings(make = false) {
    if (isObject(this.#state.settings)) return this.#state.settings;
    if (!make) return {};
    this.#state.settings = {};
    return this.#state.settings;
  }

  #settingChanged() {
    this.#changed();
    return this.#task(async () => {
      await this.#save();
      await this.#putStatus();
    });
  }

  // ---------------------------------------------------------------- on and off

  /** Switches friends on: makes the identity and this browser's keys, and puts the card on the server. */
  enable() {
    return this.#task(async () => {
      if (this.#enabled || this.#barred) return;
      let id;
      try {
        id = await fc.makeIdentity();
      } catch (e) {
        this.#problem = 'No keys could be made in this browser.';
        this.#changed();
        return;
      }
      if (this.#enabled || this.#barred) return;
      this.#generation++;
      this.#discard = false;
      this.#statusHidden = false;
      this.#state = {
        v: 1,
        identity: id,
        fp: b64(id.fp),
        server: this.server,
        device: { id: hex(fc.randomBytes(8)) },
        lk: hex(fc.randomBytes(16)),
        // The friends key for statuses: a new epoch now
        fk: { epoch: 1, key: hex(fc.randomBytes(32)), start: Date.now() },
        // A token for the own devices' inboxes
        self_token: b64(fc.randomBytes(16)),
        // When friends came on here: new to ControlTogether for a while (Bring your friends)
        born: Date.now(),
      };
      this.#statuses.clear();
      this.#safety.clear();
      this.#cardFetched.clear();
      this.#devicesList = [];
      this.#enabled = true;
      this.#problem = '';
      await this.#save();
      this.#publishCard();
      this.#startTimers();
      this.#changed();
    });
  }

  /**
   * Switches friends off in this browser: off at once, then this browser leaves the card (so
   * that friends stop writing to it, 10 seconds at most), then everything here is forgotten.
   */
  disable() {
    this.cancelLinking();
    const generation = ++this.#generation;
    const own = this.#enabled && isObject(this.#state.device) ? str(this.#state.device.id) : '';
    this.#stopTimers();
    this.#enabled = false;
    this.#discard = true;
    this.#pushSub = null;
    this.#changed();
    return this.#task(async () => {
      if (own) await withTimeout(this.#publishOnce(true), DISABLE_WAIT_MS);
      // Never over an identity made since
      if (generation !== this.#generation) return;
      this.#state = {};
      this.#statuses.clear();
      this.#safety.clear();
      this.#cardFetched.clear();
      this.#devicesList = [];
      if (this.#queue) {
        try {
          await this.#queue.clear();
        } catch (e) {
          this.#problem = 'The friends of this browser cannot be removed.';
        }
      }
      this.#changed();
    });
  }

  /** Asks the server now: requests, messages, groups, statuses. Resolves once all of it is read. */
  refresh() {
    return this.#enabled ? this.#poll() : Promise.resolve();
  }

  /** Resolves once nothing is under way any more. */
  idle() {
    if (this.#busy === 0) return Promise.resolve();
    return new Promise((resolve) => this.#idleWaiters.push(resolve));
  }

  // ---------------------------------------------------------------- the own devices

  /** Another device of this identity off the card: friends no longer write to it. */
  removeDevice(id) {
    if (!this.#enabled || !id || id === str(isObject(this.#state.device) ? this.#state.device.id : '')) return Promise.resolve();
    return this.#task(async () => {
      // Kept with this device until the server has the card without it; nothing goes to it from now on
      const dev = this.#state.device;
      dev.off = [...(Array.isArray(dev.off) ? dev.off : []).filter((d) => d !== id), id];
      this.#renewKeys(this.#state.fp);
      await this.#publishCard();
      this.#changed();
    });
  }

  /** The newest card of an identity known here, or null; the own one: the one this device put, or one fetched since. */
  async #cardOf(fp) {
    const fetched = await this.#decode(str(isObject(this.#state.cards) ? this.#state.cards[fp] : ''));
    if (fp !== this.#state.fp) return fetched;
    const put = await this.#decode(str(this.#state.card));
    let card = put && b64(put.fp) === this.#state.fp ? put : null;
    if (fetched && b64(fetched.fp) === this.#state.fp && (!card || fetched.seq > card.seq)) card = fetched;
    return card;
  }

  /** The own devices from the newest own card known. */
  async #refreshDevices() {
    const card = await this.#cardOf(this.#state.fp);
    const mine = str(isObject(this.#state.device) ? this.#state.device.id : '');
    const list = card ? card.devices.map((d) => ({ id: hex(d.id), kind: d.kind, me: hex(d.id) === mine })) : [];
    if (JSON.stringify(list) === JSON.stringify(this.#devicesList)) return;
    this.#devicesList = list;
    this.#changed();
  }

  /** Whether a device is one of the own that was taken off here; the card on the server may still list it. */
  #takenOff(fp, id) {
    const dev = this.#state.device;
    return fp === this.#state.fp && isObject(dev) && Array.isArray(dev.off) && dev.off.includes(hex(id));
  }

  /** Of this identity's devices, the one that acts where only one may (the lowest id). */
  #actingDevice() {
    const mine = str(isObject(this.#state.device) ? this.#state.device.id : '');
    return !this.#devicesList.some((d) => d.id < mine);
  }

  // ---------------------------------------------------------------- friend links and requests

  /**
   * Looks a friend link or friend code up: { ok, fp, name, avatar, error, link }, also as a
   * 'looked' event; link is the friend link a code stands for. Fewer than twelve digits (still
   * typing) answer not ok, without an error.
   */
  lookUp(text) {
    return this.#task(async () => {
      const looked = (ok, fp, name, avatar, error, link = '') => {
        const detail = { ok, fp, name, avatar, error, link };
        this.#emit('looked', detail);
        return detail;
      };
      let link = String(text ?? '').trim();
      const code = fc.parseFriendCode(link);
      const fromCode = this.#enabled && code.kind !== 0;
      if (fromCode) {
        // Still typing: nothing to say yet
        if (code.kind === 1) return looked(false, '', '', '', '');
        if (code.kind === 3) return looked(false, '', '', '', 'A friend code has 12 digits.');
        const resolved = await this.#resolveCode(code.digits);
        if (!resolved.link) return looked(false, '', '', '', resolved.error);
        link = resolved.link;
      }
      const parsed = parseFriendLink(link);
      if (!this.#enabled || !parsed) return looked(false, '', '', '', 'That is no friend code or link.');
      const fp = b64(parsed.fp);
      // Friends meet on one server: a link from another one leads nowhere here
      if ((parsed.at || DEFAULT_SERVER) !== this.#server) {
        return looked(false, fp, '', '',
          `This link is for another friends server (${parsed.at || 'the default one'}). Both of you need the same one: Settings → Friends.`);
      }
      if (fp === this.#state.fp) return looked(false, fp, '', '', fromCode ? 'That is your own friend code.' : 'That is your own friend link.');
      const { ok, answer } = await this.#call('card_get', { fp });
      const card = ok ? await this.#decode(answer.card) : null;
      const json = card && bytesEqual(card.fp, parsed.fp) ? await fc.openProfile(parsed.lk, parsed.fp, card.profile) : null;
      if (json === null) return looked(false, fp, '', '', fromCode ? 'Nobody uses this friend code any more.' : 'Nobody uses this link any more.');
      const profile = parseObject(json);
      return looked(true, fp, str(profile.name).slice(0, 32), pictureUrl(profile.avatar), '', link);
    });
  }

  /** The friend link a friend code stands for, from the server: { link } or { error }. */
  async #resolveCode(digits) {
    const known = this.#codeLinks.get(digits);
    if (known) return { link: known };
    const generation = this.#generation;
    const alias = await fc.friendCodeAlias(digits);
    if (generation !== this.#generation || !this.#enabled) return { error: 'Friends are off in this browser.' };
    const { ok, answer } = await this.#call('code_get', { alias: b64(alias.id) });
    const data = ok ? unb64(answer.data) : null;
    const opened = data ? await fc.openCodeLink(alias, data) : null;
    if (opened) {
      // The link it stands for, on this server: codes are looked up where they were put
      let link = `controltogether://friend/${b64(opened.fp)}.${b64(opened.lk)}`;
      if (this.#server !== DEFAULT_SERVER) link += `?at=${percentEncode(this.#server)}`;
      this.#codeLinks.set(digits, link);
      return { link };
    }
    if (ok || answer.error === 'unknown') return { error: 'Nobody has this friend code. Check the digits with them.' };
    if (answer.error === 'rate_limited') {
      return { error: 'Too many friend codes were tried from this network in the last hour. Try again later, or use their friend link.' };
    }
    if (answer.error === 'unknown_op') return { error: 'This friends server does not know friend codes yet. Use their friend link.' };
    return { error: 'The friends server does not answer. Try again in a moment.' };
  }

  /** Puts the own friend code's alias when the link key changed, or it was put days ago; force: also right after a failure. */
  async #putCode(force = false) {
    if (!this.#enabled || this.#codeBusy) return;
    const lkHex = str(this.#state.lk);
    const lk = unhex(lkHex, 16);
    if (!lk) return;
    let c = isObject(this.#state.code) ? this.#state.code : {};
    if (c.lk !== lkHex) {
      // A new link key (or the first time): a new code, which replaces the one before on the server
      c = { lk: lkHex, n: 0 };
      this.#state.code = c;
      this.#changed();
      await this.#save();
    }
    // Put lately; or failed lately, unless asked now (the card has just gone up)
    const now = Date.now();
    if (now - num(c.at) < CODE_REFRESH_MS || (!force && now - num(c.tried) < CODE_RETRY_MS)) return;
    this.#codeBusy = true;
    const generation = this.#generation;
    const n = num(c.n);
    let again = false;
    try {
      const digits = await fc.friendCode(lk, n);
      let alias = c.digits === digits ? { id: unhex(c.alias, 32), key: unhex(c.key, 32) } : null;
      if (!alias || !alias.id || !alias.key) alias = await fc.friendCodeAlias(digits);
      const id = this.#identity();
      // Switched off, or another link meanwhile
      const current = () => generation === this.#generation && this.#enabled && this.#state.code === c && c.lk === this.#state.lk
        && num(c.n) === n;
      if (!id || !current()) {
        again = generation === this.#generation && this.#enabled;
        return;
      }
      const data = await fc.sealCodeLink(alias, id.fp, lk);
      c.digits = digits;
      c.alias = hex(alias.id);
      c.key = hex(alias.key);
      await this.#save();
      const { ok, answer } = await this.#call('code_put', { alias: b64(alias.id), data: b64(data) }, true);
      if (!current()) {
        again = generation === this.#generation && this.#enabled;
        return;
      }
      if (ok) {
        c.at = Date.now();
        delete c.tried;
      } else if (answer.error === 'box_taken' && n + 1 < fc.FRIEND_CODE_CANDIDATES) {
        // Another identity has this code: the next one of this link key
        this.#state.code = { lk: lkHex, n: n + 1 };
        again = true;
      } else {
        // Tried again in a while (a server that does not know codes yet answers unknown_op)
        c.tried = Date.now();
      }
      this.#changed();
      await this.#save();
    } finally {
      this.#codeBusy = false;
    }
    if (again) await this.#putCode(true);
  }

  /** Asks the owner of a friend link (or friend code) to become friends. */
  sendRequest(link, text) {
    return this.#task(async () => {
      // A friend code: the link it stands for (looked up once already, as a rule)
      const code = fc.parseFriendCode(String(link ?? '').trim());
      if (this.#enabled && code.kind === 2) {
        const resolved = await this.#resolveCode(code.digits);
        if (!resolved.link) return;
        link = resolved.link;
      }
      const parsed = parseFriendLink(link);
      if (!this.#enabled || !parsed || (parsed.at || DEFAULT_SERVER) !== this.#server) return;
      const key = b64(parsed.fp);
      if (key === this.#state.fp) return;
      const friends = this.#friendsObj();
      const before = friends[key] || {};
      if (before.state === 'friend') return;
      // Sent again: the token handed out with the request before goes
      if (str(before.my_token)) this.#removeToken(before.my_token);
      const words = String(text ?? '').slice(0, 200);
      const myToken = this.#newToken(key);
      const record = { ...before, state: 'requested', lk: hex(parsed.lk), my_token: myToken, text: words, since: Date.now() };
      delete record.unsent;
      friends[key] = record;
      this.#changed();
      await this.#save();
      // On the server before the request goes: the answer comes with it
      await this.#call('token_add', { hash: await tokenHash(myToken) }, true);
      this.#syncOwn(key);
      const payload = { t: 'request', lk: b64(unhex(this.#state.lk, 16)), text: words, token: myToken };
      const unsent = async () => {
        const f = this.#friendsObj()[key];
        if (!f || f.state !== 'requested') return;
        f.unsent = true;
        this.#changed();
        await this.#save();
      };
      // Their card first: their name for the list, and the devices the request goes to
      const card = await this.#withCard(key);
      if (!card) {
        await unsent();
        return;
      }
      await this.#refreshProfile(key, card);
      // New here, through a link with an invite on it: one came through them (Bring your friends)
      const asked = this.#friendsObj()[key];
      if (asked && inviteField(asked.invite) && this.#isNew(key)) {
        asked.came = { r: asked.invite };
        payload.brought = true;
      }
      this.#changed();
      await this.#save();
      if (!(await this.#sendPayload(key, payload, true))) await unsent();
    });
  }

  /** A request that did not go out (or got no answer), once more. */
  resendRequest(fp) {
    const f = this.#friendsObj()[fp];
    const lk = f && unhex(f.lk, 16);
    if (!f || f.state !== 'requested' || !lk) return Promise.resolve();
    // The link as it was, on this client's server
    let link = `psrpt://friend/${fp}.${b64(lk)}`;
    if (this.#server !== DEFAULT_SERVER) link += `?at=${percentEncode(this.#server)}`;
    return this.sendRequest(link, str(f.text));
  }

  accept(fp) {
    return this.#task(async () => {
      const f = this.#friendsObj()[fp];
      if (!f || f.state !== 'incoming') return;
      const myToken = this.#newToken(fp);
      // New here, and their card has an invite: one came through them (Bring your friends)
      const brought = !!inviteField(f.invite) && this.#isNew(fp);
      if (brought) f.came = { r: f.invite };
      f.state = 'friend';
      f.my_token = myToken;
      f.since = Date.now();
      this.#changed();
      await this.#save();
      await this.#call('token_add', { hash: await tokenHash(myToken) }, true);
      const fk = isObject(this.#state.fk) ? this.#state.fk : {};
      const sending = this.#sendPayload(fp, { t: 'accept', lk: b64(unhex(this.#state.lk, 16)), token: myToken,
        fk: { key: fk.key, epoch: fk.epoch }, ...(brought ? { brought: true } : {}) }, true);
      this.#syncOwn(fp);
      this.#spawn(this.#putStatus());
      const owned = this.#ownedPayload();
      if (owned && !owned.off) this.#spawn(this.#sendPayload(fp, owned, false));
      await sending;
    });
  }

  decline(fp) {
    return this.#task(async () => {
      const friends = this.#friendsObj();
      const f = friends[fp];
      const sending = f && f.state === 'incoming' ? this.#sendPayload(fp, { t: 'decline' }, true) : null;
      delete friends[fp];
      this.#syncOwn(fp);
      this.#changed();
      await this.#save();
      if (sending) await sending;
    });
  }

  unfriend(fp) {
    return this.#task(async () => {
      const friends = this.#friendsObj();
      const f = friends[fp];
      if (!f) return;
      const sending = this.#sendPayload(fp, { t: 'unfriend' }, true);
      if (str(f.my_token)) this.#removeToken(f.my_token);
      delete friends[fp];
      this.#newFriendsEpoch();
      this.#statuses.delete(fp);
      // Everybody else gets the new key, so the removed one reads no status any more
      for (const [other, g] of Object.entries(friends)) if (g.state === 'friend') this.#sendFriendsKey(other);
      this.#syncOwn(fp, true);
      this.#changed();
      await this.#save();
      this.#spawn(this.#putStatus());
      await sending;
    });
  }

  block(fp) {
    return this.#task(async () => {
      const friends = this.#friendsObj();
      const f = friends[fp] || {};
      if (str(f.my_token)) this.#removeToken(f.my_token);
      const wasFriend = f.state === 'friend';
      const blocked = { state: 'blocked' };
      if (f.name !== undefined) blocked.name = f.name;
      friends[fp] = blocked;
      // Their conversations go
      const sessions = isObject(this.#state.sessions) ? this.#state.sessions : {};
      for (const k of Object.keys(sessions)) if (k.startsWith(`${fp}:`)) delete sessions[k];
      if (wasFriend) this.#newFriendsEpoch();
      this.#statuses.delete(fp);
      if (wasFriend) {
        for (const [other, g] of Object.entries(friends)) if (g.state === 'friend') this.#sendFriendsKey(other);
        this.#spawn(this.#putStatus());
      }
      this.#syncOwn(fp, wasFriend);
      this.#changed();
      await this.#save();
    });
  }

  /** They may send requests again (they become no friend by it). */
  unblock(fp) {
    return this.#task(async () => {
      const friends = this.#friendsObj();
      if (!friends[fp] || friends[fp].state !== 'blocked') return;
      delete friends[fp];
      this.#syncOwn(fp);
      this.#changed();
      await this.#save();
    });
  }

  setChecked(fp, checked) {
    return this.#task(async () => {
      const f = this.#friendsObj()[fp];
      if (!f) return;
      f.checked = !!checked;
      this.#syncOwn(fp);
      this.#changed();
      await this.#save();
    });
  }

  /** A new link: the old one stops working, the friends stay. */
  newLink() {
    return this.#task(async () => {
      if (!this.#enabled) return;
      const lk = fc.randomBytes(16);
      this.#state.lk = hex(lk);
      await this.#save();
      // The card's profile is sealed with the new key; the friends get it to keep reading it
      this.#publishCard();
      for (const [fp, f] of Object.entries(this.#friendsObj())) {
        if (f.state === 'friend') this.#spawn(this.#sendPayload(fp, { t: 'lk', lk: b64(lk) }, false));
      }
      this.#syncOwn('', false, true);
      this.#changed();
    });
  }

  #newToken(fp) {
    const token = b64(fc.randomBytes(16));
    if (!isObject(this.#state.issued)) this.#state.issued = {};
    this.#state.issued[token] = fp;
    return token;
  }

  /** A write token for this identity's inboxes taken back. */
  #removeToken(token) {
    this.#spawn(tokenHash(token).then((hash) => this.#call('token_remove', { hash }, true)));
  }

  /** A new friends key epoch: the one before stays with whoever was removed. */
  #newFriendsEpoch() {
    const fk = isObject(this.#state.fk) ? this.#state.fk : {};
    this.#state.fk = { ...fk, epoch: num(fk.epoch) + 1, key: hex(fc.randomBytes(32)), start: Date.now() };
  }

  #sendFriendsKey(fp) {
    const fk = isObject(this.#state.fk) ? this.#state.fk : {};
    this.#spawn(this.#sendPayload(fp, { t: 'fk', key: fk.key, epoch: fk.epoch }, false));
    // A new friend learns what one owns with it (docs/friends-protocol.md "Owned")
    const owned = this.#ownedPayload();
    if (owned && !owned.off) this.#spawn(this.#sendPayload(fp, owned, false));
  }

  /** Tells the own other devices about a changed friend, the friends key or the link key. */
  #syncOwn(friendFp = '', fk = false, lk = false) {
    if (!this.#enabled) return;
    const p = { t: 'own' };
    if (friendFp) {
      const friends = this.#friendsObj();
      const record = { ...(friends[friendFp] || {}) };
      // The picture comes from their card on the other device too
      delete record.avatar;
      record.fp = friendFp;
      if (!(friendFp in friends)) record.removed = true;
      p.friend = record;
    }
    if (fk) p.fk = this.#state.fk;
    if (lk) p.lk = this.#state.lk;
    this.#spawn(this.#sendPayload(this.#state.fp, p, false));
  }

  // ---------------------------------------------------------------- chats

  /**
   * The messages of a chat, oldest first: id, from, name, mine, text, html, at, state ("sending",
   * "sent", "failed"), join, plan and votes, system (a note of the group), and on the own
   * messages read (a friend's chat) or readBy (how many in a group) while read receipts are on.
   */
  messages(chat) {
    if (!this.#enabled) return [];
    const friends = this.#friendsObj();
    const g = this.#group(chat);
    const names = g && isObject(g.names) ? g.names : {};
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    const msgs = c && Array.isArray(c.m) ? c.m : [];
    const read = c && isObject(c.read) ? c.read : {};
    const receipts = this.readReceipts;
    const me = this.#state.fp;
    const byId = new Map(msgs.map((m) => [str(m.id), m]));
    const nameOf = (fp) => (fp === me ? this.#profileName : nameOr(friends[fp], str(names[fp])));
    // Gifts opened: a receipt (a message with "opened") from whoever did not give it
    const opened = new Set();
    for (const r of msgs) {
      const gift = r && r.opened ? byId.get(str(r.opened)) : null;
      if (gift && isObject(gift.gift) && str(gift.from) !== str(r.from)) opened.add(str(r.opened));
    }
    return msgs.map((m) => {
      const out = { ...m };
      if (isObject(m.gift)) {
        out.gift = { ...m.gift };
        out.giftOpened = opened.has(str(m.id));
      }
      const from = str(m.from);
      out.name = m.mine === true ? this.#profileName : nameOr(friends[from], str(names[from]));
      out.html = chatHtml(str(m.text));
      // What it answers: the message itself while the chat has it, else the copy, else only that it was earlier
      if (m.deleted !== true && (m.reply || m.quote)) {
        const original = m.reply ? byId.get(str(m.reply)) : null;
        if (original) {
          const of = str(original.from);
          out.quoted = { id: str(m.reply), from: of, name: original.mine === true ? this.#profileName : nameOf(of),
            text: original.deleted === true ? 'Deleted message' : quoteOf(original), deleted: original.deleted === true, found: true };
        } else if (isObject(m.quote)) {
          out.quoted = { id: str(m.reply), from: str(m.quote.from), name: nameOf(str(m.quote.from)), text: str(m.quote.text),
            deleted: false, found: false };
        } else out.quoted = { id: str(m.reply), from: '', name: '', text: 'A message from earlier', deleted: false, found: false };
      }
      // Somebody else's message that names this player
      out.mention = m.mine !== true && m.system !== true && m.deleted !== true && mentions(str(m.text), this.#profileName);
      if (isObject(m.plan)) out.plan = { ...m.plan, times: [...(m.plan.times || [])] };
      if (isObject(m.votes)) out.votes = Object.fromEntries(Object.entries(m.votes).map(([k, v]) => [k, [...v]]));
      if (isObject(m.reactions)) out.reactions = Object.fromEntries(Object.entries(m.reactions).map(([k, v]) => [k, [...v]]));
      // The preview's picture as the chat shows it
      if (isObject(m.embed)) out.embed = { ...m.embed, image: m.embed.image ? `data:image/jpeg;base64,${m.embed.image}` : '' };
      // Read: by the friend, or by how many in a group (neither with read receipts off)
      if (m.mine === true && receipts) {
        const at = num(m.at);
        if (!g) out.read = num(read[chat]) >= at;
        else out.readBy = Object.entries(read).filter(([fp, v]) => fp !== me && num(v) >= at).length;
      }
      return out;
    });
  }

  /**
   * A text message: emoji for :shortcodes:, at most 3500 bytes of UTF-8. With `reply` (a
   * message's id in this chat) it answers that one, with a copy of its start (`quote`).
   */
  send(chat, text, reply = '') {
    return this.#task(async () => {
      const trimmed = cutUtf8(withEmoji(String(text ?? '').trim()), TEXT_MAX_BYTES);
      if (!this.#enabled || !trimmed) return;
      const payload = { t: 'text', id: randomId(), at: Date.now(), text: trimmed };
      const answered = reply ? this.#messageIn(chat, String(reply)) : null;
      if (answered && answered.system !== true && answered.deleted !== true && str(answered.id).length <= REPLY_ID_MAX && str(answered.from)) {
        payload.reply = str(answered.id);
        payload.quote = { from: str(answered.from), text: quoteOf(answered) };
      }
      await this.#sendMessage(chat, payload);
    });
  }

  /**
   * Tells whoever shows notifications that a message came ('message': chat, name, text, mention),
   * unless the chat is muted and the message does not name this player.
   */
  #notify(chat, name, text) {
    const mention = mentions(str(text), this.#profileName);
    if (this.mutedUntil(chat) && !mention) return;
    this.#emit('message', { chat, name, text, mention });
  }

  /** A message of a chat by its id, as kept; null if there is none. */
  #messageIn(chat, id) {
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    return (c && Array.isArray(c.m) ? c.m : []).find((m) => str(m.id) === id) || null;
  }

  /**
   * Deletes one of this player's own messages for everybody in the chat: here at once, then to
   * the friend (and the own other devices) or the group. Resolves to whether it went.
   */
  deleteMessage(chat, message) {
    return this.#task(async () => {
      if (!this.#enabled) return false;
      const id = String(message ?? '');
      if (!(await this.#applyDelete(chat, id, this.#state.fp))) return false;
      await this.#sendToChat(chat, { t: 'delete', msg: id });
      return true;
    });
  }

  /**
   * A message deleted by its writer: only the writer's own (`from`), never a note of the group,
   * and once. What stays is a stand-in ("Message deleted"): its id, time, writer and state.
   * Resolves to whether it changed something.
   */
  #applyDelete(chat, id, fp) {
    const m = this.#messageIn(chat, id);
    if (!m || m.system === true || m.deleted === true || str(m.from) !== fp) return Promise.resolve(false);
    for (const key of Object.keys(m)) {
      if (!['id', 'at', 'from', 'mine', 'state'].includes(key)) delete m[key];
    }
    m.deleted = true;
    this.#changed();
    return this.#save().then(() => true);
  }

  // ---------------------------------------------------------------- muting (this device only)

  /**
   * Mutes a chat until a time (ms since 1970; MUTE_FOREVER until turned back on), or 0 to turn
   * it back on. Muted, it gives no notifications and does not count in the unread total, unless
   * a message names this player. Nothing of it is sent.
   */
  setMute(chat, until) {
    return this.#task(async () => {
      if (!this.#enabled || !chat) return;
      if (!isObject(this.#state.chats)) this.#state.chats = {};
      const chats = this.#state.chats;
      if (!isObject(chats[chat])) chats[chat] = {};
      const v = Number(until);
      if (Number.isFinite(v) && v > Date.now()) chats[chat].mute = Math.min(v, MUTE_FOREVER);
      else delete chats[chat].mute;
      this.#changed();
      await this.#save();
    });
  }

  /** Until when a chat is muted (ms since 1970), 0 if it is not. */
  mutedUntil(chat) {
    const c = this.#enabled && isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    const until = c ? num(c.mute) : 0;
    return until > Date.now() ? until : 0;
  }

  /** A join card for a room: invite, title, game, console, … (what cleanRoom keeps). */
  sendJoin(chat, room) {
    return this.#task(async () => {
      if (!this.#enabled) return;
      const card = cleanRoom(room);
      if (!Object.keys(card).length) return;
      // The text for whoever shows only text (a notification, an older app)
      await this.#sendMessage(chat, { t: 'join', id: randomId(), at: Date.now(), join: card,
        text: `Invites you to ${card.title ?? 'a session'}` });
    });
  }

  /**
   * A gift for a friend (never a group): a code from Ko-fi with what it is ({code, what, name,
   * design, note}; gift.js), sealed into their chat as a message whose text carries the code for
   * an older app. Resolves to false when the chat is no friend's or the gift is not well-formed.
   */
  sendGift(chat, gift) {
    return this.#task(async () => {
      if (!this.#enabled || this.#group(chat) || !isObject(this.#friendsObj()[chat])) return false;
      const made = makeGift(isObject(gift) ? gift : {});
      if (!made) return false;
      await this.#sendMessage(chat, { t: 'text', id: randomId(), at: Date.now(), gift: made.gift, text: made.text });
      return true;
    });
  }

  /** The receipt for a gift opened here, to its giver: the card shows it opened on both sides. */
  sendGiftOpened(chat, giftMessage) {
    return this.#task(async () => {
      if (!this.#enabled || this.#group(chat)) return;
      const gift = this.#messageIn(chat, String(giftMessage ?? ''));
      if (!gift || !isObject(gift.gift) || gift.mine === true) return;
      const made = makeOpened(str(gift.id), str(gift.gift.name));
      if (!made) return;
      await this.#sendMessage(chat, { t: 'text', id: randomId(), at: Date.now(), opened: made.opened, text: made.text });
    });
  }

  /** A plan: a title and times to choose from (ms since 1970), in any chat. */
  sendPlan(chat, title, times) {
    return this.#task(async () => {
      if (!this.#enabled) return;
      const plan = cleanPlan({ title: String(title ?? ''), times });
      if (!plan) return;
      await this.#sendMessage(chat, { t: 'plan', id: randomId(), at: Date.now(), plan,
        text: plan.title ? `When: ${plan.title}?` : 'When shall we play?' });
    });
  }

  /** This player's answers to a plan: one per time, 0 no, 1 maybe, 2 yes. */
  vote(chat, plan, answers) {
    return this.#task(async () => {
      if (!this.#enabled) return;
      const a = Array.isArray(answers) ? answers.slice(0, 8) : [];
      await this.#applyVote(chat, plan, this.#state.fp, a);
      await this.#sendToChat(chat, { t: 'vote', plan, answers: a });
    });
  }

  /** This player's reaction to a message: given, or taken back if it was given already. */
  react(chat, message, emoji) {
    return this.#task(async () => {
      if (!this.#enabled || !validReaction(String(emoji ?? ''))) return;
      const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
      const m = c && Array.isArray(c.m) ? c.m.find((x) => str(x.id) === String(message)) : null;
      // Given already: taken back
      const given = !!m && isObject(m.reactions) && Array.isArray(m.reactions[emoji]) && m.reactions[emoji].includes(this.#state.fp);
      // Only what changed here goes out (not over the limits, not for a message that is not here)
      if (!(await this.#applyReaction(chat, String(message), this.#state.fp, String(emoji), !given))) return;
      await this.#sendToChat(chat, { t: 'react', msg: String(message), emoji: String(emoji), on: !given });
    });
  }

  /**
   * Who has read how far in a chat: {fp, name, avatar, at} for everybody but this player (the
   * friend, or the members of a group); nobody with read receipts off.
   */
  readers(chat) {
    if (!this.#enabled || !this.readReceipts) return [];
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    const read = c && isObject(c.read) ? c.read : {};
    const friends = this.#friendsObj();
    const g = this.#group(chat);
    const names = g && isObject(g.names) ? g.names : {};
    const out = [];
    // In the app's order (a QJsonObject's keys)
    for (const fp of Object.keys(read).sort()) {
      if (fp === this.#state.fp) continue;
      const f = friends[fp];
      out.push({ fp, name: nameOr(f, str(names[fp])), avatar: isObject(f) ? avatarUrl(f) : '', at: num(read[fp]) });
    }
    return out;
  }

  async #sendMessage(chat, payload) {
    const saved = this.#addMessage(chat, { ...payload, from: this.#state.fp, mine: true, state: 'sending' });
    // In line now, before anything is awaited: the messages to one friend leave in this order
    const sending = this.#sendToChat(chat, payload);
    await saved;
    const ok = await sending;
    await this.#addMessage(chat, { id: payload.id, state: ok ? 'sent' : 'failed' });
  }

  /** Sends to a chat, whichever it is: a friend's devices (and the own ones), or a group. */
  #sendToChat(chat, payload) {
    return this.#group(chat) ? this.#track(this.#sendGroup(chat, payload)) : this.#sendPayload(chat, payload, true);
  }

  /**
   * Read up to the newest message: unread no more here; "read up to here" to the others while
   * read receipts are on, and to the own other devices always.
   */
  markRead(chat) {
    if (!this.#enabled) return Promise.resolve();
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    if (!isObject(c)) return Promise.resolve();
    const msgs = Array.isArray(c.m) ? c.m : [];
    // Only when something was unread: a change says so to everybody who shows the chat
    const seen = num(c.seen);
    if (!msgs.some((m) => m.mine !== true && num(m.at) > seen)) return Promise.resolve();
    // The newest message's time, not this clock's: a friend's clock ahead of ours would stay unread
    let newest = Date.now();
    let upto = '';
    let uptoAt = 0;
    for (const m of msgs) {
      newest = Math.max(newest, num(m.at));
      if (m.mine !== true && m.system !== true && num(m.at) >= uptoAt) {
        upto = str(m.id);
        uptoAt = num(m.at);
      }
    }
    c.seen = newest;
    this.#changed();
    return this.#task(async () => {
      await this.#save();
      if (!upto) return;
      const seenPayload = { t: 'seen', upto, upto_at: uptoAt };
      if (this.readReceipts) await this.#sendToChat(chat, seenPayload);
      else if (!this.#group(chat)) await this.#sendPayload(this.#state.fp, { t: 'sync', to: chat, of: seenPayload }, false);
    });
  }

  /** Somebody read a chat up to the message written at `at` (the writer's clock). */
  #applyRead(chat, fp, at) {
    if (!isObject(this.#state.chats)) this.#state.chats = {};
    const chats = this.#state.chats;
    if (!isObject(chats[chat])) chats[chat] = {};
    const c = chats[chat];
    if (!isObject(c.read)) c.read = {};
    if (num(c.read[fp]) >= at) return Promise.resolve();
    c.read[fp] = at;
    this.#changed();
    return this.#save();
  }

  /** Another own device read it: here too. */
  #markSeenUpTo(chat, at) {
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    if (!isObject(c) || num(c.seen) >= at) return Promise.resolve();
    c.seen = at;
    this.#changed();
    return this.#save();
  }

  /**
   * A reaction from one player to a message, given or taken back. The same rules as in a
   * session's chat: one emoji, at most 3 different ones of one player and 12 on a message.
   * Resolves false if it changed nothing.
   */
  #applyReaction(chat, message, fp, emoji, on) {
    if (!validReaction(emoji)) return Promise.resolve(false);
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    const msgs = c && Array.isArray(c.m) ? c.m : [];
    const m = msgs.find((x) => str(x.id) === message && x.system !== true && x.deleted !== true);
    if (!m) return Promise.resolve(false);
    const reactions = isObject(m.reactions) ? m.reactions : {};
    const who = Array.isArray(reactions[emoji]) ? reactions[emoji].filter((x) => typeof x === 'string') : [];
    const has = who.includes(fp);
    if (on === has) return Promise.resolve(false);
    if (on) {
      const own = Object.values(reactions).filter((list) => Array.isArray(list) && list.includes(fp)).length;
      if ((!(emoji in reactions) && Object.keys(reactions).length >= MAX_REACTION_KINDS) || own >= MAX_REACTIONS_PER_PLAYER) {
        return Promise.resolve(false);
      }
      who.push(fp);
    } else who.splice(who.indexOf(fp), 1);
    if (who.length) reactions[emoji] = who;
    else delete reactions[emoji];
    m.reactions = reactions;
    this.#changed();
    return this.#save().then(() => true);
  }

  /** A plan's answers from one player, kept with the plan. */
  #applyVote(chat, plan, fp, answers) {
    const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
    const msgs = c && Array.isArray(c.m) ? c.m : [];
    const m = msgs.find((x) => str(x.id) === plan && isObject(x.plan));
    if (!m) return Promise.resolve();
    if (!isObject(m.votes)) m.votes = {};
    m.votes[fp] = cleanAnswers(answers, Array.isArray(m.plan.times) ? m.plan.times.length : 0);
    this.#changed();
    return this.#save();
  }

  /** Adds a message where its writer's time puts it, or changes the state of one there is. */
  #addMessage(chat, message) {
    if (!isObject(this.#state.chats)) this.#state.chats = {};
    const chats = this.#state.chats;
    if (!isObject(chats[chat])) chats[chat] = {};
    const c = chats[chat];
    if (!Array.isArray(c.m)) c.m = [];
    const msgs = c.m;
    const id = str(message.id);
    const there = msgs.find((m) => str(m.id) === id);
    if (there) {
      // The same message again (a resend, or the own copy): only its state changes
      if ('state' in message) there.state = message.state;
    } else {
      // In the order they were written: two sent at once may reach the server the other way round
      const at = num(message.at);
      let place = msgs.length;
      while (place > 0 && num(msgs[place - 1].at) > at) place--;
      msgs.splice(place, 0, message);
      while (msgs.length > MESSAGES_KEPT) msgs.shift();
    }
    this.#changed();
    return this.#save();
  }

  /** Sends these messages of a chat, opened, to the server's operator, with a line of why. */
  report(chat, ids, why = '') {
    return this.#task(async () => {
      const list = Array.isArray(ids) ? ids : [];
      if (!this.#enabled || !list.length) return false;
      // Only what the player chose, opened: the server cannot read anything else
      const c = isObject(this.#state.chats) ? this.#state.chats[chat] : null;
      const picked = (c && Array.isArray(c.m) ? c.m : [])
        .filter((m) => list.includes(str(m.id)) && m.mine !== true && m.deleted !== true)
        .map((m) => ({ from: m.from, at: m.at, text: shownText(m) }));
      if (!picked.length) return false;
      const text = { why: String(why ?? '').slice(0, 500), by: this.#state.fp, group: !!this.#group(chat), messages: picked };
      const { ok } = await this.#call('report', { text: JSON.stringify(text) });
      return ok;
    });
  }

  // ---------------------------------------------------------------- groups

  #group(gid) {
    const groups = this.#state.groups;
    return isObject(groups) && isObject(groups[gid]) ? groups[gid] : null;
  }

  #putGroup(gid, g) {
    if (!isObject(this.#state.groups)) this.#state.groups = {};
    this.#state.groups[gid] = g;
  }

  isGroup(chat) {
    return this.#enabled && !!this.#group(chat);
  }

  /**
   * A group as the panel shows it: id, name, admin (this player is one), add ("admins" or "all"),
   * left, members (each: fp, name, admin, friend, me), banned (each: fp, name); null if there is none.
   */
  group(chat) {
    const g = this.#group(chat);
    if (!g || !this.#enabled) return null;
    const me = this.#state.fp;
    const admins = fpsOf(g.admins);
    const friends = this.#friendsObj();
    const names = isObject(g.names) ? g.names : {};
    const nameOf = (fp) => {
      if (fp === me) return this.#profileName;
      const name = str((friends[fp] || {}).name);
      return name || str(names[fp]) || 'A member';
    };
    return {
      id: chat,
      name: str(g.name),
      admin: admins.includes(me),
      add: str(g.add) || 'admins',
      left: g.left === true,
      members: fpsOf(g.members).map((fp) => ({ fp, name: nameOf(fp), admin: admins.includes(fp), me: fp === me,
        friend: (friends[fp] || {}).state === 'friend' })),
      banned: fpsOf(g.banned).map((fp) => ({ fp, name: nameOf(fp) })),
    };
  }

  /** A new group with these friends in it, this player its admin. Resolves to its id ("" if none was made). */
  createGroup(name, list) {
    return this.#task(async () => {
      const id = this.#identity();
      if (!this.#enabled || !id) return '';
      const gid = fc.randomBytes(16);
      // Its first byte tells a group message from an envelope in the group's box (kind 1 or 2 there)
      gid[0] |= 0x80;
      const owner = await fc.generateKeyPair({ usage: 'ecdsa', extractable: true });
      const ownerD = (await fc.exportPrivate(owner)).subarray(0, 32);
      const token = fc.randomBytes(16);
      const me = this.#state.fp;
      const friends = this.#friendsObj();
      const members = [me];
      for (const fp of Array.isArray(list) ? list : []) {
        if (!members.includes(fp) && members.length < MAX_GROUP_MEMBERS && (friends[fp] || {}).state === 'friend') members.push(fp);
      }
      const key = b64(gid);
      const box = b64(await fc.groupBox(gid));
      const clean = simplified(name).slice(0, 48);
      this.#putGroup(key, {
        name: clean || 'Group', version: 0, members, admins: [me], banned: [], add: 'admins',
        token: b64(token), owner: hex(ownerD), box, after: 0, made: Date.now(),
      });
      await this.#save();
      this.#changed();
      // The box on the server first; then the group's first version to everybody, then the sender key
      this.#spawn((async () => {
        const { ok } = await this.#call('group_new', { box, owner: b64(owner.pub), hash: b64(await fc.sha256(token)) });
        if (!ok) return;
        this.#spawn(this.#publishGroup(key));
        this.#spawn(this.#newSenderKey(key));
      })());
      return key;
    });
  }

  addToGroup(chat, list) {
    return this.#task(async () => {
      const g = this.#group(chat);
      const me = this.#state.fp;
      if (!this.#enabled || !g || g.left === true) return;
      const admin = fpsOf(g.admins).includes(me);
      if (!admin && g.add !== 'all') return;
      const members = fpsOf(g.members);
      const banned = fpsOf(g.banned);
      const friends = this.#friendsObj();
      let more = false;
      for (const fp of Array.isArray(list) ? list : []) {
        if (members.includes(fp) || members.length >= MAX_GROUP_MEMBERS || (banned.includes(fp) && !admin)
          || (friends[fp] || {}).state !== 'friend') continue;
        members.push(fp);
        more = true;
      }
      if (!more) return;
      // An admin lifts a ban by adding them again
      g.members = members;
      g.banned = banned.filter((fp) => !members.includes(fp));
      await this.#save();
      this.#changed();
      // The newcomers get the own sender key with everybody's new ones
      this.#spawn(this.#publishGroup(chat));
      this.#spawn(this.#newSenderKey(chat));
    });
  }

  /** Admins only; a ban keeps them from being added again by anybody but an admin. */
  removeFromGroup(chat, fp, ban) {
    // One after the other, each from the group as the one before left it: two members may go at the same time
    return this.#task(() => this.#inLine(`gr:${chat}`, async () => {
      const g = this.#group(chat);
      const me = this.#state.fp;
      // Who is out by now needs nothing more, but to be kept out
      if (!this.#enabled || !g || fp === me || !fpsOf(g.admins).includes(me) || !str(g.owner)
        || (!ban && !fpsOf(g.members).includes(fp))) return;
      // An admin taken out also had the owner key: a new one first, which they do not get
      if (fpsOf(g.admins).includes(fp) && !(await this.#rotateOwner(chat))) return;
      // A new write token: they write nothing more into the box
      const now = this.#group(chat);
      const owner = now ? await pairFromHex(now.owner, 'ecdsa') : null;
      if (!owner) return;
      const token = fc.randomBytes(16);
      const { ok } = await this.#callOwner('group_token', { box: str(now.box), hash: b64(await fc.sha256(token)) }, owner);
      const after = this.#group(chat);
      if (!ok || !after) return;
      after.members = fpsOf(after.members).filter((x) => x !== fp);
      after.admins = fpsOf(after.admins).filter((x) => x !== fp);
      const banned = fpsOf(after.banned);
      after.banned = ban && !banned.includes(fp) ? [...banned, fp] : banned;
      after.token = b64(token);
      await this.#save();
      this.#changed();
      await this.#publishGroup(chat, [fp]);
      this.#spawn(this.#newSenderKey(chat));
    }));
  }

  setGroupAdmin(chat, fp, admin) {
    return this.#task(async () => {
      const g = this.#group(chat);
      const me = this.#state.fp;
      if (!this.#enabled || !g) return;
      let admins = fpsOf(g.admins);
      if (!admins.includes(me) || !fpsOf(g.members).includes(fp) || admins.includes(fp) === !!admin) return;
      admins = admin ? [...admins, fp] : admins.filter((x) => x !== fp);
      if (!admins.length) return;
      g.admins = admins;
      await this.#save();
      this.#changed();
      // No longer an admin: a new owner key they do not get
      if (!admin) await this.#rotateOwner(chat);
      await this.#publishGroup(chat);
    });
  }

  renameGroup(chat, name) {
    return this.#task(async () => {
      const g = this.#group(chat);
      const clean = simplified(name).slice(0, 48);
      if (!this.#enabled || !g || !clean || !fpsOf(g.admins).includes(this.#state.fp)) return;
      g.name = clean;
      await this.#save();
      this.#changed();
      await this.#publishGroup(chat);
    });
  }

  /** "admins" or "all": who may add people. */
  setGroupAdd(chat, who) {
    return this.#task(async () => {
      const g = this.#group(chat);
      if (!this.#enabled || !g || !fpsOf(g.admins).includes(this.#state.fp)) return;
      g.add = who === 'all' ? 'all' : 'admins';
      await this.#save();
      this.#changed();
      await this.#publishGroup(chat);
    });
  }

  /**
   * Leaves a group: an admin with a version of their own (the last admin hands it on to whoever
   * has been in it longest), a member with "leave" to everybody, which an admin carries out.
   */
  leaveGroup(chat) {
    return this.#task(async () => {
      let g = this.#group(chat);
      const me = this.#state.fp;
      if (!this.#enabled || !g || g.left === true) return;
      let admins = fpsOf(g.admins);
      let members = fpsOf(g.members);
      let handOver = null;
      if (admins.includes(me)) {
        members = members.filter((x) => x !== me);
        admins = admins.filter((x) => x !== me);
        if (!admins.length && members.length) admins = [members[0]];
        g.members = members;
        g.admins = admins;
        // A new owner key for those who stay, then the version without this player
        if (members.length) {
          const rotating = this.#rotateOwner(chat);
          handOver = (async () => {
            await rotating;
            await this.#publishGroup(chat, [me]);
            const after = this.#group(chat);
            if (after) delete after.owner;
            await this.#save();
          })();
        }
      } else {
        // The admins take them out
        for (const fp of members) if (fp !== me) this.#spawn(this.#sendInGroup(chat, fp, { t: 'leave', group: chat }));
      }
      g = this.#group(chat);
      g.left = true;
      delete g.mine;
      delete g.chains;
      delete g.owner;
      await this.#addMessage(chat, { id: randomId(), at: Date.now(), text: 'You left the group', system: true });
      if (handOver) await handOver;
    });
  }

  /** A new owner key for a group (when an admin goes): signed with the one before. Resolves to whether it worked. */
  async #rotateOwner(gid) {
    const g = this.#group(gid);
    // The key before, read at once: the caller may take it away right after
    const oldHex = g ? str(g.owner) : '';
    const box = g ? str(g.box) : '';
    const old = oldHex ? await pairFromHex(oldHex, 'ecdsa') : null;
    if (!old) return false;
    const fresh = await fc.generateKeyPair({ usage: 'ecdsa', extractable: true });
    const { ok } = await this.#callOwner('group_owner', { box, owner: b64(fresh.pub) }, old);
    const now = this.#group(gid);
    if (ok && now) {
      now.owner = hex((await fc.exportPrivate(fresh)).subarray(0, 32));
      await this.#save();
    }
    return ok;
  }

  /** A request signed with a group's owner key (group_token, group_owner): as every signed request, without fp. */
  async #callOwner(op, fieldsIn, owner) {
    const fields = { ...fieldsIn, n: b64(fc.randomBytes(8)) };
    const t = String(Math.floor(Date.now() / 1000) + this.#clockOffset);
    const sig = await fc.sign(owner, fc.requestMessage(op, t, fields));
    return this.#call(op, { ...fields, t, sig: b64(sig) });
  }

  /** The group's newest version, signed by this player, to every member (and to whoever was taken out). */
  #publishGroup(gid, alsoTo = []) {
    return this.#track(this.#inLine(`gp:${gid}`, () => this.#publishGroupNow(gid, alsoTo)));
  }

  async #publishGroupNow(gid, alsoTo) {
    const id = this.#identity();
    const gidb = unb64(gid, 16);
    let g = this.#group(gid);
    if (!id || !gidb || !g) return;
    const me = this.#state.fp;
    const version = num(g.version) + 1;
    const members = fpsOf(g.members);
    const admins = fpsOf(g.admins);
    const banned = fpsOf(g.banned);
    const name = str(g.name);
    const add = str(g.add) || 'admins';
    const sig = await fc.sign(id.iks, groupSigned(gidb, version, name, add, members, admins, banned));
    g = this.#group(gid);
    if (!g) return;
    // The names the members go by, for those who are no friends of each other
    const friends = this.#friendsObj();
    const names = { ...(isObject(g.names) ? g.names : {}) };
    names[me] = this.#profileName;
    for (const fp of members) {
      const n = str((friends[fp] || {}).name);
      if (n) names[fp] = n;
    }
    g.names = names;
    g.version = version;
    await this.#save();
    const p = { t: 'group', group: gid, version, name, add, members, admins, banned, by: me, sig: b64(sig), names };
    const friend = (fp) => (friends[fp] || {}).state === 'friend';
    // Whoever was taken out learns it, without the new token
    for (const fp of alsoTo) {
      if (fp === me || members.includes(fp)) continue;
      this.#spawn(friend(fp) ? this.#sendPayload(fp, p, false) : this.#sendInGroup(gid, fp, p));
    }
    const withToken = { ...p, token: str(g.token) };
    const forAdmins = { ...withToken, owner: str(g.owner) };
    for (const fp of members) {
      const payload = admins.includes(fp) ? forAdmins : withToken;
      if (fp === me) this.#spawn(this.#sendPayload(me, payload, false)); // the own other devices
      else if (friend(fp)) this.#spawn(this.#sendPayload(fp, payload, false));
      else this.#spawn(this.#sendInGroup(gid, fp, payload));
    }
  }

  /**
   * A version of a group from `from`: taken if the protocol's rules allow it ("Groups" in
   * docs/friends-protocol.md) and its signature is `by`'s. Resolves to whether it was taken.
   */
  async #applyGroup(from, p) {
    const gid = str(p.group);
    const by = str(p.by);
    const gidb = unb64(gid, 16);
    // Only who signed it hands a version on
    if (!gidb || !(gidb[0] & 0x80) || by !== from) return false;
    const box = b64(await fc.groupBox(gidb));
    const sentOwner = str(p.owner);
    const ownerOk = sentOwner ? !!(await pairFromHex(sentOwner, 'ecdsa')) : false;
    for (let attempt = 0; attempt < 3; attempt++) {
      const before = this.#group(gid);
      const knownVersion = before ? num(before.version) : 0;
      // Versions count up a little at a time: a jump to the end of the numbers would freeze the group
      const sentVersion = p.version;
      if (typeof sentVersion !== 'number' || !Number.isInteger(sentVersion) || sentVersion < 1 || sentVersion > 2147483647
        || (before && (sentVersion <= knownVersion || sentVersion > knownVersion + 16))) return false;
      const members = fpsOf(p.members);
      const admins = fpsOf(p.admins);
      const banned = fpsOf(p.banned);
      const name = simplified(p.name).slice(0, 48);
      const add = p.add === 'all' ? 'all' : 'admins';
      if (!members.length || members.length > MAX_GROUP_MEMBERS || !admins.length) return false;
      if (admins.some((a) => !members.includes(a))) return false;
      // A group new here comes only from a friend, and only with this player in it: nobody else
      // puts anybody into a group (the first version reaches a new member through their inbox)
      const me = this.#state.fp;
      if (!before && from !== me && ((this.#friendsObj()[from] || {}).state !== 'friend' || !members.includes(me))) return false;
      // Who may: an admin of the version known so far (of this one, for a group new here); where
      // everybody may add people, a member who adds somebody who is not banned, and changes nothing else
      const oldMembers = before ? fpsOf(before.members) : [];
      const byAdmin = before ? fpsOf(before.admins).includes(by) : admins.includes(by);
      let allowed = byAdmin;
      if (!allowed && before && before.add === 'all' && oldMembers.includes(by)) {
        allowed = members.length > oldMembers.length && name === str(before.name) && add === 'all'
          && sameSet(admins, fpsOf(before.admins)) && sameSet(banned, fpsOf(before.banned))
          && oldMembers.every((m) => members.includes(m))
          && members.every((m) => oldMembers.includes(m) || !banned.includes(m));
      }
      if (!allowed) return false;
      // Signed with their identity key, from their card
      const card = await this.#decode(str(isObject(this.#state.cards) ? this.#state.cards[by] : ''));
      const sig = unb64(p.sig, 64);
      if (!card || !sig || !(await fc.verify(card.iks, groupSigned(gidb, sentVersion, name, add, members, admins, banned), sig))) return false;
      // Changed meanwhile: looked at again
      const g = this.#group(gid);
      if (g !== before || (g && num(g.version) !== knownVersion)) continue;
      this.#takeGroupVersion(gid, gidb, box, before, { version: sentVersion, members, admins, banned, name, add, by, byAdmin,
        token: typeof p.token === 'string' ? p.token : null, owner: ownerOk ? sentOwner : '', names: isObject(p.names) ? p.names : {} });
      return true;
    }
    return false;
  }

  /** A version that passed every check: kept, with a note in the chat where this player came or went. */
  #takeGroupVersion(gid, gidb, box, before, v) {
    const me = this.#state.fp;
    const fresh = !before;
    const wasMember = !fresh && before.left !== true;
    const member = v.members.includes(me);
    const oldMembers = before ? fpsOf(before.members) : [];
    const g = before || {};
    g.name = v.name || 'Group';
    g.version = v.version;
    g.members = v.members;
    g.admins = v.admins;
    g.banned = v.banned;
    g.add = v.add;
    g.box = box;
    const names = isObject(g.names) ? g.names : {};
    for (const fp of v.members) {
      const n = simplified(v.names[fp]).slice(0, 32);
      if (n) names[fp] = n;
    }
    g.names = names;
    // The write token and the owner key only from an admin: a member who only adds somebody hands on neither
    if (v.byAdmin && v.token !== null) g.token = v.token;
    if (v.byAdmin && v.admins.includes(me) && v.owner) g.owner = v.owner;
    else if (!v.admins.includes(me)) delete g.owner;
    if (fresh) g.after = 0;
    const who = nameOr(this.#friendsObj()[v.by], str(names[v.by]));
    let note = '';
    if (!member) {
      g.left = true;
      delete g.mine;
      delete g.chains;
      delete g.owner;
      if (wasMember) note = `${who} took you out of the group`;
    } else {
      g.left = false;
      if (fresh || !wasMember) note = `${who} added you to the group`;
    }
    this.#putGroup(gid, g);
    this.#spawn(this.#save());
    if (note) this.#spawn(this.#addMessage(gid, { id: `v${v.version}`, at: Date.now(), text: note, system: true, from: v.by }));
    // A new sender key whenever who is in it changed: whoever left reads nothing new
    if (member && (!sameSet(oldMembers, v.members) || !isObject(g.mine))) this.#spawn(this.#newSenderKey(gid));
    if (fresh && member) this.#notify(gid, who, note);
    this.#changed();
  }

  /** This device's sender key, new, to every member's devices (and the own other ones). */
  #newSenderKey(gid) {
    return this.#track(this.#inLine(`gs:${gid}`, () => this.#newSenderKeyNow(gid)));
  }

  async #newSenderKeyNow(gid) {
    let g = this.#group(gid);
    if (!g || g.left === true) return;
    const c = await fc.newSenderChain(num(isObject(g.mine) ? g.mine.chain : 0) + 1);
    g = this.#group(gid);
    if (!g || g.left === true) return;
    // `has`: the devices this key went to ("fp:device"), so that one that comes later gets it as well
    g.mine = { chain: c.chain, iter: c.iter, ck: hex(c.ck), sign: c.sign, made: Date.now(), has: [] };
    await this.#save();
    for (const fp of fpsOf(g.members)) {
      // To the devices on the members' cards as they are now
      this.#cardFetched.delete(fp);
      this.#spawn(this.#handOutKey(gid, fp));
    }
  }

  /**
   * This device's sender key to every device on the members' cards that does not have it, a new one
   * where one is due. Resolves to whether every device (by the cards known here) has it already.
   */
  async #keyToAll(gid) {
    const without = await this.#membersWithoutKey(gid);
    if (!without) {
      await this.#newSenderKeyNow(gid);
      return false;
    }
    for (const fp of without) this.#spawn(this.#handOutKey(gid, fp));
    // Cards fetched a while ago are looked at again beside it, for the next message: a device may
    // have left one, and nobody said so
    for (const fp of fpsOf((this.#group(gid) || {}).members)) if (!without.includes(fp)) this.#spawn(this.#withCard(fp));
    return !without.length;
  }

  /** In every group with `fp`: the next message comes with a new sender key of this device. */
  #renewKeys(fp) {
    for (const g of Object.values(isObject(this.#state.groups) ? this.#state.groups : {})) {
      if (isObject(g) && isObject(g.mine) && fpsOf(g.members).includes(fp)) g.mine.over = true;
    }
  }

  /**
   * A device was taken off the card of `fp`; `seq`: the number of the card without it, the same
   * whoever says so. That device may have this one's sender keys from another of its player's
   * devices, so they are over, whatever is noted here (`has`).
   */
  #deviceGone(fp, seq) {
    if (num(seq) <= this.#goneLately(fp)) return;
    const lately = Object.entries(isObject(this.#state.gone) ? this.#state.gone : {}).filter(([who]) => this.#goneLately(who));
    this.#state.gone = { ...Object.fromEntries(lately), [fp]: { seq: num(seq), at: Date.now() } };
    this.#renewKeys(fp);
  }

  /** The number of the card of `fp` without the last device taken off it, for as long as a sender key is used; else 0. */
  #goneLately(fp) {
    const one = isObject(this.#state.gone) ? this.#state.gone[fp] : null;
    return isObject(one) && Date.now() - num(one.at) < SENDER_KEY_RENEW_MS ? num(one.seq) : 0;
  }

  /**
   * This device's sender key of a group, as it is now (nothing written before opens with it), to
   * the devices of one member that do not have it: only those on their card when it goes out, and
   * only while they are in the group and the key is the newest. Through the group's box: members
   * need not be friends.
   */
  #handOutKey(gid, fp) {
    const now = () => {
      const g = this.#group(gid);
      return this.#enabled && g && g.left !== true && isObject(g.mine) && Array.isArray(g.mine.has) && fpsOf(g.members).includes(fp) ? g.mine : null;
    };
    const mine = now();
    if (!mine || !mine.sign) return Promise.resolve(false);
    const { sign, has } = mine;
    const p = { t: 'senderkey', group: gid, chain: mine.chain, iter: mine.iter, ck: mine.ck, pub: b64(sign.pub) };
    // With it, whether a device was taken off the own card lately: who reads this one's key makes a new one, too
    const gone = this.#goneLately(this.#state.fp);
    if (gone) p.gone = gone;
    return this.#sendInGroup(gid, fp, p, {
      wants: (device) => (now() || {}).sign === sign && !has.includes(device),
      got: (device) => has.push(device),
    });
  }

  /** A member's card came: their devices without this device's sender key get it, in every group shared with them. */
  #handOutKeys(fp) {
    if (!this.#enabled) return;
    for (const gid of Object.keys(isObject(this.#state.groups) ? this.#state.groups : {})) this.#spawn(this.#handOutKey(gid, fp));
  }

  /**
   * Who has to get this device's sender key before the next message, by the cards known here: the
   * members with a device that does not have it. Null when a new key is due: there is none yet, it
   * is a week old, a device was taken off a member's card (`over`), or one has it that is on no
   * member's card any more.
   */
  async #membersWithoutKey(gid) {
    const g = this.#group(gid);
    const mine = g && isObject(g.mine) ? g.mine : null;
    if (!mine || !Array.isArray(mine.has) || mine.over === true || Date.now() - num(mine.made) > SENDER_KEY_RENEW_MS) return null;
    const self = sessionKey(this.#state.fp, this.#ownDevice() || new Uint8Array(0));
    const out = [];
    const listed = new Set();
    for (const fp of fpsOf(g.members)) {
      const card = await this.#cardOf(fp);
      // Without a card here nothing speaks against the devices that have the key
      const devices = card ? card.devices.filter((d) => !this.#takenOff(fp, d.id)).map((d) => sessionKey(fp, d.id))
        : mine.has.filter((k) => k.startsWith(`${fp}:`));
      for (const device of devices) listed.add(device);
      if ((!card && !devices.length) || devices.some((device) => device !== self && !mine.has.includes(device))) out.push(fp);
    }
    return mine.has.every((device) => listed.has(device)) ? out : null;
  }

  /**
   * Asks for the sender keys that messages here have waited for a while (their writer's app did not
   * send one, or it was lost): the writer's device, and the own other devices, which may have it.
   */
  async #askForKeys(gid) {
    const g = this.#group(gid);
    if (!g || g.left === true || !Array.isArray(g.waiting) || (!g.waiting.length && !g.asked)) return;
    const members = fpsOf(g.members);
    const lacked = new Map();
    let here = false;
    for (const w of g.waiting) {
      const m = fc.decodeGroupMessage(unb64(w.note) || new Uint8Array(0));
      if (!m || b64(m.group) !== gid || !members.includes(b64(m.fp))) continue;
      const device = sessionKey(b64(m.fp), m.device);
      const known = isObject(g.chains) && isObject(g.chains[device]) ? num(g.chains[device].chain) : 0;
      if (known && known >= m.chain) here = true;
      else if (Date.now() - num(w.since) >= KEY_ASK_MS) lacked.set(device, Math.max(lacked.get(device) || 0, m.chain));
    }
    // The key came, and the page was closed before the message was opened
    if (here) this.#spawn(this.#takeGroupNotes(gid, g.waiting));
    const before = isObject(g.asked) ? g.asked : {};
    const asked = {};
    const due = [];
    for (const [device, chain] of lacked) {
      const last = isObject(before[device]) ? before[device] : {};
      const again = due.length < KEYS_PER_ASK && (chain > num(last.chain) || Date.now() - num(last.at) > KEY_ASK_AGAIN_MS);
      asked[device] = again ? { chain, at: Date.now() } : last;
      if (again) due.push(device);
    }
    if (lacked.size) g.asked = asked;
    else delete g.asked;
    if (!due.length) return;
    await this.#save();
    this.#spawn(this.#sendPayload(this.#state.fp, { t: 'askkeys', group: gid, of: due }, false));
    for (const fp of new Set(due.map((device) => device.split(':')[0]))) {
      if (fp === this.#state.fp) continue;
      const theirs = due.filter((device) => device.startsWith(`${fp}:`));
      this.#spawn(this.#sendInGroup(gid, fp, { t: 'askkeys', group: gid, of: theirs }, { wants: (device) => theirs.includes(device) }));
    }
  }

  /**
   * A member's device asks for sender keys (`of`: whose; without it, an own device for all of
   * them): this device's own, and to an own other device the others' as they are here. Only if it
   * is on their card, looked at now.
   */
  async #answerKeys(gid, from, fromDevice, of) {
    const asker = `${from}:${fromDevice}`;
    const answered = `${gid}|${asker}`;
    if (Date.now() - (this.#keysAnswered.get(answered) || 0) < KEY_ANSWER_MS) return;
    this.#keysAnswered.set(answered, Date.now());
    this.#cardFetched.delete(from);
    const card = await this.#withCard(from);
    const g = this.#group(gid);
    if (!card || !card.devices.some((d) => hex(d.id) === fromDevice && !this.#takenOff(from, d.id)) || !g || g.left === true) return;
    const wanted = (device) => !Array.isArray(of) || of.includes(device);
    if (wanted(sessionKey(this.#state.fp, this.#ownDevice() || new Uint8Array(0))) && isObject(g.mine) && Array.isArray(g.mine.has)) {
      // It says that it does not have it, whatever is noted here
      const at = g.mine.has.indexOf(asker);
      if (at >= 0) g.mine.has.splice(at, 1);
      this.#spawn(this.#handOutKey(gid, from));
    }
    if (from !== this.#state.fp) return;
    const keys = Object.entries(keysOf(g)).filter(([device]) => device !== asker && wanted(device));
    for (let i = 0; i < keys.length; i += KEYS_PER_NOTE) {
      this.#spawn(this.#sendPayload(from, { t: 'senderkeys', group: gid, chains: Object.fromEntries(keys.slice(i, i + KEYS_PER_NOTE)) }, false));
    }
  }

  /**
   * Keeps the sender key of another device in a group, sent by itself or (`handed`) by an own other
   * device, which never takes the place of a newer one. Resolves to whether it is new here.
   */
  async #takeKey(gid, device, c, handed = false) {
    const ck = unhex(c.ck, 32);
    const pub = unb64(c.pub, 65);
    if (!ck || !pub || !(await fc.validPublic(pub))) return false;
    const g = this.#group(gid);
    if (!g || g.left === true) return false;
    if (!isObject(g.chains)) g.chains = {};
    const chain = num(c.chain) >>> 0;
    const known = isObject(g.chains[device]) ? g.chains[device] : null;
    const iter = num(c.iter) >>> 0;
    // The same key once more counts only where it reaches further back: what was written in between opens, too
    const same = known && num(known.chain) === chain && known.pub === b64(pub);
    const further = same ? num(known.iter) - iter : 0;
    if (same ? further <= 0 || further > fc.MAX_GROUP_SKIPPED_KEYS : known && handed && num(known.chain) >= chain) return false;
    g.chains[device] = { chain, iter, ck: hex(ck), pub: b64(pub), skipped: same && isObject(known.skipped) ? known.skipped : {} };
    this.#keysCame++;
    return true;
  }

  /** After sender keys came: the messages that waited for them (each waits until it is opened and stored). */
  async #openWaiting(gid) {
    const g = this.#group(gid);
    const waiting = g && Array.isArray(g.waiting) ? g.waiting : [];
    await this.#save();
    if (waiting.length) this.#spawn(this.#takeGroupNotes(gid, waiting));
  }

  /**
   * A payload sealed for every device of one member, through the group's box; with `only`, for the
   * devices it wants (#sendSealedNow).
   */
  #sendInGroup(gid, fp, payloadIn, only = null) {
    const g = this.#group(gid);
    if (!g || !str(g.token) || !str(g.box)) return Promise.resolve(false);
    const payload = { ...payloadIn };
    if (!('id' in payload)) payload.id = randomId();
    if (!('at' in payload)) payload.at = Date.now();
    const plain = JSON.stringify(payload);
    const box = str(g.box);
    const token = str(g.token);
    return this.#track(this.#inLine(fp, () => this.#sendSealedNow(fp, plain, 'group', box, token, only)));
  }

  /** A group message: sealed once with this device's sender key, into the group's box. */
  async #sendGroup(gid, payloadIn) {
    const id = this.#identity();
    const ownDevice = this.#ownDevice();
    const gidb = unb64(gid, 16);
    if (!this.#enabled || !id || !ownDevice || !gidb) return false;
    const payload = { ...payloadIn };
    if (!('id' in payload)) payload.id = randomId();
    if (!('at' in payload)) payload.at = Date.now();
    const sealed = await this.#inLine(`gs:${gid}`, async () => {
      let g = this.#group(gid);
      if (!g || g.left === true) return null;
      // Every device on the members' cards gets the key before this message, and no other one has it
      await this.#keyToAll(gid);
      g = this.#group(gid);
      if (!g || !isObject(g.mine)) return null;
      const mine = g.mine;
      const ck = unhex(mine.ck, 32);
      if (!ck || !mine.sign) return null;
      const own = { chain: num(mine.chain), iter: num(mine.iter), ck, sign: mine.sign };
      const note = await fc.groupSeal(own, gidb, id.fp, ownDevice, JSON.stringify(payload));
      if (!note) return null;
      // Kept before it goes out: one message key is never used twice
      const now = this.#group(gid);
      if (now && now.mine === mine) now.mine = { ...mine, iter: own.iter, ck: hex(own.ck) };
      await this.#save();
      return { note, box: str(g.box), token: str(g.token) };
    });
    if (!sealed) return false;
    const { ok } = await this.#call('group_put', { box: sealed.box, token: sealed.token, note: b64(sealed.note) });
    return ok;
  }

  async #pollGroups() {
    const groups = isObject(this.#state.groups) ? this.#state.groups : {};
    await Promise.all(Object.entries(groups).map(async ([gid, g]) => {
      if (!isObject(g) || g.left === true || !str(g.token)) return;
      const after = Math.trunc(num(g.after));
      const { ok, answer } = await this.#call('group_get', { box: str(g.box), token: str(g.token), after: String(after) });
      if (!ok) {
        // Not even an old token opens it: taken out (or gone a month)
        if (answer.error === 'bad_token' || answer.error === 'unknown') {
          const now = this.#group(gid);
          if (now && now.left !== true) {
            now.left = true;
            delete now.mine;
            await this.#addMessage(gid, { id: randomId(), at: Date.now(), text: 'You are no longer in this group', system: true });
          }
        }
        return;
      }
      // Notes left the box before this device saw them (their ids count up by one): one of them may
      // have said that a device was taken off
      const notes = Array.isArray(answer.notes) ? answer.notes : [];
      const now = this.#group(gid);
      if (after && num((notes.at(-1) || {}).id) - after > notes.length && now && isObject(now.mine)) now.mine.over = true;
      await this.#takeGroupNotes(gid, notes);
      // Read to its end: a sender key that is still missing is not in the box. More waiting than one
      // answer holds: again once these are read
      if (answer.more !== true) await this.#askForKeys(gid);
      else if (Math.trunc(num((this.#group(gid) || {}).after)) > after) this.#pollAgain = true;
    }));
  }

  /** What came through a group's box: envelopes for this device, and group messages. */
  async #takeGroupNotes(gid, notesIn) {
    const notes = Array.isArray(notesIn) ? notesIn.filter(isObject) : [];
    if (!notes.length) return;
    const ownDevice = this.#ownDevice();
    if (!ownDevice) return;
    // Who starts a conversation through the box is looked up first: X3DH needs their card
    const cards = isObject(this.#state.cards) ? this.#state.cards : {};
    const unknown = new Set();
    for (const n of notes) {
      const bytes = unb64(n.note);
      if (!bytes || bytes.length < 2 || (bytes[1] !== 1 && bytes[1] !== 2)) continue;
      const e = fc.decodeEnvelope(bytes);
      if (e && bytesEqual(e.toDevice, ownDevice) && e.kind === 1 && !cards[b64(e.fromFp)]) unknown.add(b64(e.fromFp));
    }
    await Promise.all([...unknown].filter((fp) => this.#mayAsk(fp)).map(async (fp) => {
      const { ok, answer } = await this.#call('card_get', { fp });
      if (ok && (await this.#keepCard(fp, answer.card))) this.#cardFetched.set(fp, Date.now());
    }));
    let after = num((this.#group(gid) || {}).after);
    const take = async (n) => {
      const bytes = unb64(n.note);
      if (!bytes || bytes.length < 2) return true;
      if (bytes[1] === 1 || bytes[1] === 2) {
        const e = fc.decodeEnvelope(bytes);
        return e && bytesEqual(e.toDevice, ownDevice) ? this.#handleEnvelope(bytes, false, gid) : true;
      }
      return this.#handleGroupMessage(gid, bytes);
    };
    let keys = this.#keysCame;
    let wait = [];
    for (const n of notes) {
      after = Math.max(after, num(n.id));
      if (!(await take(n))) wait.push('since' in n ? { ...n } : { ...n, since: Date.now() });
      // A message can reach the box before its writer's sender key for this device (that one takes
      // a card and a bundle first): the key came later in this same lot, so its messages once more,
      // before a newer key takes its place
      if (this.#keysCame === keys) continue;
      keys = this.#keysCame;
      const again = [];
      for (const w of wait) if (!(await take(w))) again.push(w);
      wait = again;
    }
    const g = this.#group(gid);
    if (!g) return;
    g.after = after;
    // What still waits for a sender key (what waited before and was in this lot is in `wait`, or done):
    // a while, not for ever
    const waiting = [];
    const ids = new Set();
    const lot = new Set(notes.map((n) => num(n.id)));
    for (const w of [...(Array.isArray(g.waiting) ? g.waiting : []).filter((w) => !lot.has(num(w.id))), ...wait]) {
      const id = num(w.id);
      if (ids.has(id) || Date.now() - num(w.since) > WAITING_MS) continue;
      ids.add(id);
      waiting.push(w);
    }
    while (waiting.length > WAITING_MAX) waiting.shift();
    g.waiting = waiting;
    await this.#save();
  }

  /** False if the writer's sender key has not come yet. */
  #handleGroupMessage(gid, bytes) {
    return this.#inLine(`gm:${gid}`, async () => {
      const m = fc.decodeGroupMessage(bytes);
      const ownDevice = this.#ownDevice();
      if (!m || b64(m.group) !== gid || !ownDevice) return true;
      const from = b64(m.fp);
      const me = this.#state.fp;
      const g = this.#group(gid);
      if (!g || g.left === true || !fpsOf(g.members).includes(from)) return true;
      // This device's own, shown when it was written; a blocked player's, not at all
      if ((from === me && bytesEqual(m.device, ownDevice)) || (this.#friendsObj()[from] || {}).state === 'blocked') return true;
      const key = `${from}:${hex(m.device)}`;
      const stored = isObject(g.chains) ? g.chains[key] : null;
      const chain = loadTheirChain(stored);
      if (!chain) return false;
      // A newer chain whose key has not come yet waits; an older one is over
      if (m.chain !== chain.chain) return m.chain < chain.chain;
      const plain = await fc.groupOpen(chain, m);
      if (!plain) return true;
      // Stored with what the message brings, in one
      const now = this.#group(gid);
      if (now && isObject(now.chains) && now.chains[key] === stored) now.chains[key] = saveTheirChain(chain);
      const p = parseObject(decoder.decode(plain));
      const t = str(p.t);
      const names = isObject(g.names) ? g.names : {};
      const name = from === me ? this.#profileName : nameOr(this.#friendsObj()[from], str(names[from]) || 'A member');
      if (t === 'vote') {
        await this.#applyVote(gid, str(p.plan), from, p.answers);
        return true;
      }
      if (t === 'react') {
        await this.#applyReaction(gid, str(p.msg), from, str(p.emoji), p.on === true);
        return true;
      }
      if (t === 'delete') {
        await this.#applyDelete(gid, str(p.msg), from);
        return true;
      }
      if (t === 'seen') {
        if (from === me) await this.#markSeenUpTo(gid, num(p.upto_at));
        else await this.#applyRead(gid, from, num(p.upto_at));
        return true;
      }
      if (t !== 'text' && t !== 'join' && t !== 'plan') return true;
      const msg = { id: p.id, at: p.at, text: str(p.text).slice(0, 4000), from, mine: from === me };
      if (from === me) msg.state = 'sent';
      if (t === 'text') {
        const embed = cleanEmbed(p.embed, msg.text);
        if (Object.keys(embed).length) msg.embed = embed;
        Object.assign(msg, cleanReply(p));
      }
      if (t === 'join') {
        const card = cleanRoom(p.join);
        if (!Object.keys(card).length) return true;
        msg.join = card;
      }
      if (t === 'plan') {
        const plan = cleanPlan(p.plan);
        if (!plan) return true;
        msg.plan = plan;
      }
      const isNew = !this.#messageIn(gid, str(msg.id));
      await this.#addMessage(gid, msg);
      if (from !== me && isNew) this.#notify(gid, name, msg.text);
      return true;
    });
  }

  // ---------------------------------------------------------------- backup, linking another device

  /** What a backup or a linked device (`keys`) gets: everything but this device's own keys and conversations. */
  #bundle(keys = false) {
    return friendsBundle(this.#state, this.#myState, this.#myFree, keys);
  }

  /**
   * The backup file's text: everything of the identity, sealed with the passphrase (at least
   * 8 characters); null if it cannot be made. A restored copy is a new device.
   */
  saveBackup(passphrase) {
    return this.#task(async () => {
      if (!this.#enabled || typeof passphrase !== 'string' || passphrase.length < 8) return null;
      return fc.sealBackup(passphrase, JSON.stringify(await this.#bundle()));
    });
  }

  /** Makes this browser a new device of the identity in a backup file's text. */
  restoreBackup(text, passphrase) {
    return this.#task(async () => {
      if (this.#barred) return false;
      const json = await fc.openBackup(String(passphrase ?? ''), String(text ?? ''));
      return json !== null && (await this.#restoreFrom(parseObject(json)));
    });
  }

  /**
   * The friends of this browser at the page's other address (1.2.2's carry-over), as friendsBundle()
   * made them there: this browser becomes one more device of the identity, as with a backup, on
   * the friends server the other address used. Only while friends are off here (one identity per
   * device); false if they are on, another tab has them, or the bundle is none.
   */
  carryIn(bundleJson) {
    return this.#task(async () => {
      if (this.#enabled || !this.#queue) return false;
      const bundle = parseObject(String(bundleJson ?? ''));
      if (!isObject(bundle) || !isObject(bundle.identity)) return false;
      const before = this.#server;
      const server = str(bundle.server).trim();
      if (server) this.#server = server;
      const ok = await this.#restoreFrom(bundle);
      if (!ok) this.#server = before;
      return ok;
    });
  }

  /**
   * The identity from a backup or another device: this browser becomes one more device of it.
   * `keys`: from the other device itself, with the groups' sender keys as it has them.
   */
  async #restoreFrom(restored, keys = false) {
    if (this.#barred || !isObject(restored) || !isObject(restored.identity)) return false;
    const identity = await importIdentity(restored.identity);
    // The keys have to be the identity the bundle names
    if (!identity || restored.fp !== b64(identity.fp)) return false;
    restored.identity = identity;
    // This browser becomes a new device of the identity, on the server it is set to
    restored.device = { id: hex(fc.randomBytes(8)), fresh: true };
    delete restored.sessions;
    delete restored.bundle_opks;
    delete restored.code;
    const groups = isObject(restored.groups) ? restored.groups : {};
    for (const g of Object.values(groups)) {
      if (!isObject(g)) continue;
      delete g.mine;
      if (!keys) delete g.chains;
      delete g.waiting;
      delete g.asked;
    }
    restored.server = this.server;
    this.#stopTimers();
    this.#generation++;
    this.#discard = false;
    this.#statusHidden = false;
    this.#state = restored;
    const settings = this.#settings();
    this.#myState = ['online', 'away', 'busy', 'invisible'].includes(settings.state) ? settings.state : 'online';
    this.#myFree = str(settings.free);
    this.#statuses.clear();
    this.#safety.clear();
    this.#cardFetched.clear();
    this.#devicesList = [];
    this.#enabled = true;
    this.#problem = '';
    await this.#save();
    // Once it is on the card, its sender keys go to every group, which tells the others of it
    this.#publishCard();
    this.#startTimers();
    this.#changed();
    return true;
  }

  /** On the device that has the friends: a link for the new one, then waits for it. */
  startLinking() {
    return this.#task(async () => {
      if (!this.#enabled) return;
      this.cancelLinking();
      const link = { side: 1, state: 'waiting', code: '', text: '', secret: fc.randomBytes(16), ek: null, key: null, commit: null,
        box: '', busy: false, timer: null };
      this.#link = link;
      this.#problem = '';
      link.ek = await fc.generateKeyPair({ usage: 'ecdh' });
      link.box = b64(await fc.linkBox(link.secret));
      if (this.#link !== link) return;
      // As people see and copy it; joinLink reads this and the "psrpt://link/" of apps before it
      link.text = `controltogether://link/${b64(link.secret)}`;
      if (this.#server !== DEFAULT_SERVER) link.text += `?at=${percentEncode(this.#server)}`;
      this.#changed();
      // Part 0: only the hash of this side's key. The key itself comes once the other side has put
      // its own, so that nobody can try keys until the six digits happen to match
      const { ok } = await this.#call('link_put', { box: link.box, side: '1', part: '0', data: b64(await fc.sha256(link.ek.pub)) });
      if (this.#link !== link) return;
      if (!ok) {
        this.#linkFailed(link, 'The friends server did not take the link.');
        return;
      }
      this.#startLinkTimer(link);
    });
  }

  /** On the new device (friends off here): the link the other device shows. */
  joinLink(text) {
    return this.#task(async () => {
      if (this.#enabled || this.#barred) return;
      this.cancelLinking();
      let s = withOldScheme(text).trim();
      const at = s.indexOf('psrpt://link/');
      if (at >= 0) s = s.slice(at + 13);
      const q = s.indexOf('?');
      if (q >= 0) {
        let server = '';
        try {
          server = new URLSearchParams(s.slice(q + 1)).get('at') || '';
        } catch (e) {
          server = '';
        }
        s = s.slice(0, q);
        if (server) await this.setServer(server);
      } else {
        await this.setServer('');
      }
      const link = { side: 2, state: 'waiting', code: '', text: '', secret: unb64(s, 16), ek: null, key: null, commit: null,
        box: '', busy: false, timer: null, joined: Date.now() };
      this.#link = link;
      if (!link.secret) {
        this.#linkFailed(link, 'That is no link from another device.');
        return;
      }
      link.ek = await fc.generateKeyPair({ usage: 'ecdh' });
      link.box = b64(await fc.linkBox(link.secret));
      if (this.#link !== link) return;
      // The other side's commitment comes first; this side's key is put once it is there
      this.#problem = '';
      this.#changed();
      this.#startLinkTimer(link);
    });
  }

  cancelLinking() {
    const link = this.#link;
    if (!link) return;
    this.#link = null;
    clearInterval(link.timer);
    if (link.box && link.state !== 'done' && link.state !== 'failed') {
      this.#spawn(this.#call('link_put', { box: link.box, side: String(link.side), part: '0', data: '' }));
    }
    this.#changed();
  }

  /** The codes are the same on both: the keys and friends go to the new device. */
  confirmLinking() {
    return this.#task(async () => {
      const link = this.#link;
      if (!link || link.side !== 1 || link.state !== 'code' || !link.key) return;
      link.state = 'sending';
      this.#changed();
      // Everything of the identity, sealed with the key only the two devices have
      const nonce = fc.randomBytes(12);
      const sealed = await fc.seal(link.key, nonce, await fc.linkBox(link.secret), JSON.stringify(await this.#bundle(true)));
      const all = concat(nonce, sealed);
      // In parts of at most 192 KB (parts 2 to n + 1); the first says how many there are
      const parts = Math.ceil((all.length + 2) / LINK_CHUNK);
      const datas = [];
      let at = 0;
      for (let part = 1; part <= parts; part++) {
        const head = part === 1 ? new Uint8Array([parts >> 8, parts & 0xff]) : new Uint8Array(0);
        const take = Math.min(LINK_CHUNK - head.length, all.length - at);
        datas.push(concat(head, all.subarray(at, at + take)));
        at += take;
      }
      const put = async (part, data) => (await this.#call('link_put', { box: link.box, side: '1', part: String(part), data: b64(data) })).ok;
      // The rest first, the first part (which says how many) last: the new device starts once it sees it
      const rest = await Promise.all(datas.slice(1).map((data, i) => put(i + 3, data)));
      if (this.#link !== link) return;
      if (!rest.every(Boolean) || !(await put(2, datas[0]))) {
        this.#linkFailed(link, 'The friends server did not take everything.');
        return;
      }
      if (this.#link !== link) return;
      link.state = 'done';
      link.key = null;
      this.#changed();
    });
  }

  #startLinkTimer(link) {
    clearInterval(link.timer);
    link.timer = setInterval(() => this.#spawn(this.#pollLink(link)), LINK_POLL_MS);
    if (link.timer.unref) link.timer.unref();
    this.#spawn(this.#pollLink(link));
  }

  #linkFailed(link, why) {
    clearInterval(link.timer);
    link.state = 'failed';
    link.code = '';
    link.key = null;
    link.busy = false;
    this.#problem = why;
    this.#changed();
  }

  /** The digits from the other side's key; false if it is no key. */
  async #linkKeyFrom(link, data) {
    if (!data || data.length !== 65 || !(await fc.validPublic(data))) return false;
    const dhOut = await fc.dh(link.ek, data);
    if (!dhOut) return false;
    link.key = await fc.linkKey(link.secret, dhOut);
    link.code = await fc.linkCode(link.key);
    link.state = 'code';
    return true;
  }

  async #pollLink(link) {
    if (this.#link !== link || link.busy || link.state === 'failed' || link.state === 'done') return;
    link.busy = true;
    try {
      await (link.side === 1 ? this.#pollLinkGiving(link) : this.#pollLinkTaking(link));
    } finally {
      link.busy = false;
    }
  }

  async #linkGet(link, side, part) {
    const { ok, answer } = await this.#call('link_get', { box: link.box, side, part: String(part) });
    return { ok, answer, data: unb64(str(answer.data)) || new Uint8Array(0) };
  }

  /** Taken away by the other device, or run out. */
  #linkGone(link, answer) {
    if (answer.error === 'unknown' && link.state !== 'waiting') this.#linkFailed(link, 'The link has run out. Start it again on the other device.');
  }

  /**
   * The new device: the server answers a box it no longer has like an empty one, so a box
   * without the other side's commitment (part 0, put as the link is shown and kept until
   * the box goes) was taken away by the other device or has run out. True if so.
   */
  #linkVanished(link, answer) {
    if (!Array.isArray(answer.parts) || answer.parts.includes(0)) return false;
    // The other device shows its link while it puts the commitment: a moment's grace for that
    if (!link.commit && Date.now() - link.joined < LINK_GRACE_MS) return false;
    this.#linkFailed(link, 'The link has run out. Start it again on the other device.');
    return true;
  }

  /** The device that has the friends: the new device's key, then this side's own, out of hiding, and the digits. */
  async #pollLinkGiving(link) {
    if (link.state !== 'waiting') return;
    const { ok, answer, data } = await this.#linkGet(link, '2', 0);
    if (this.#link !== link) return;
    if (!ok) {
      this.#linkGone(link, answer);
      return;
    }
    if (!data.length) return;
    if (!(await this.#linkKeyFrom(link, data))) {
      this.#linkFailed(link, "The other device's answer is broken.");
      return;
    }
    clearInterval(link.timer);
    this.#changed();
    const put = await this.#call('link_put', { box: link.box, side: '1', part: '1', data: b64(link.ek.pub) });
    if (!put.ok && this.#link === link) this.#linkFailed(link, 'The friends server did not take the link.');
  }

  /** The new device: the commitment, then its own key, then the other key, then the parts. */
  async #pollLinkTaking(link) {
    if (!link.commit) {
      const { ok, answer, data } = await this.#linkGet(link, '1', 0);
      if (this.#link !== link || !ok || this.#linkVanished(link, answer) || data.length !== 32) return;
      link.commit = data;
      const put = await this.#call('link_put', { box: link.box, side: '2', part: '0', data: b64(link.ek.pub) });
      if (!put.ok && this.#link === link) this.#linkFailed(link, 'The link has run out. Start it again on the other device.');
      return;
    }
    if (link.state === 'waiting') {
      const { ok, answer, data } = await this.#linkGet(link, '1', 1);
      if (this.#link !== link) return;
      if (!ok) {
        this.#linkGone(link, answer);
        return;
      }
      if (!data.length) {
        this.#linkVanished(link, answer);
        return;
      }
      // The key has to be the one committed to
      if (!bytesEqual(await fc.sha256(data), link.commit) || !(await this.#linkKeyFrom(link, data))) {
        this.#linkFailed(link, "The other device's answer is broken.");
        return;
      }
      this.#changed();
      return;
    }
    if (link.state !== 'code') return;
    // Part 2 says how many parts there are (2 to n + 1), then all of them
    const { ok, answer, data } = await this.#linkGet(link, '1', 2);
    if (this.#link !== link) return;
    if (!ok) {
      this.#linkGone(link, answer);
      return;
    }
    if (data.length < 2) {
      this.#linkVanished(link, answer);
      return;
    }
    const parts = (data[0] << 8) | data[1];
    link.state = 'receiving';
    clearInterval(link.timer);
    this.#changed();
    const chunks = [data.subarray(2)];
    for (let part = 3; part <= parts + 1; part++) {
      const r = await this.#call('link_get', { box: link.box, side: '1', part: String(part) });
      const chunk = r.ok ? unb64(str(r.answer.data)) : null;
      if (this.#link !== link) return;
      if (!chunk) {
        this.#linkFailed(link, 'Not everything came from the other device.');
        return;
      }
      chunks.push(chunk);
    }
    // Opened with the key both sides worked out
    const all = concat(...chunks);
    const plain = all.length >= 12 + 16 ? await fc.open(link.key, all.subarray(0, 12), await fc.linkBox(link.secret), all.subarray(12)) : null;
    if (this.#link !== link) return;
    if (!plain || !(await this.#restoreFrom(parseObject(decoder.decode(plain)), true))) {
      this.#linkFailed(link, 'What came from the other device does not open.');
      return;
    }
    this.#spawn(this.#call('link_put', { box: link.box, side: '2', part: '0', data: '' }));
    link.state = 'done';
    link.key = null;
    this.#changed();
  }

  // ---------------------------------------------------------------- push messages (web only)

  /**
   * The friends server's public key for push subscriptions (VAPID, 65 bytes), or null. Only a
   * browser needs it: the app is woken by nothing but its own timers.
   */
  pushKey() {
    return this.#task(async () => {
      const { ok, answer } = await this.#call('push_key', {});
      return ok ? unb64(answer.key, 65) : null;
    });
  }

  /** The group boxes whose messages wake this browser too, each "box.token" (a token that reads it). */
  #pushGroupList() {
    const out = [];
    for (const g of Object.values(isObject(this.#state.groups) ? this.#state.groups : {})) {
      if (isObject(g) && g.left !== true && str(g.box) && str(g.token) && out.length < 200) out.push(`${g.box}.${g.token}`);
    }
    return out.join(',');
  }

  /**
   * Where this browser takes push messages: {endpoint, p256dh, auth} with the keys as base64url,
   * as PushSubscription.toJSON() has them; or null for nowhere any more. The server then sends
   * an empty push whenever something arrives for this device, also in its groups' boxes.
   * Resolves to whether it took it.
   */
  setPush(subscription) {
    return this.#task(async () => {
      const device = this.#ownDevice();
      if (!this.#enabled || !device) return false;
      const fields = { device: b64(device), endpoint: '' };
      let sub = null;
      let groups = '';
      if (subscription && subscription.endpoint) {
        const p256dh = unb64(subscription.p256dh, 65);
        const auth = unb64(subscription.auth, 16);
        if (!p256dh || !auth) return false;
        sub = { endpoint: String(subscription.endpoint), p256dh: b64(p256dh), auth: b64(auth) };
        Object.assign(fields, sub);
        groups = this.#pushGroupList();
        if (groups) fields.groups = groups;
      }
      const { ok } = await this.#call('push_set', fields, true);
      if (ok) {
        this.#pushSub = sub;
        this.#pushGroups = groups;
      }
      return ok;
    });
  }

  // ---------------------------------------------------------------- the state

  #friendsObj() {
    if (!isObject(this.#state.friends)) this.#state.friends = {};
    return this.#state.friends;
  }

  #identity() {
    const id = this.#state.identity;
    return isObject(id) && id.iks && id.ikd && id.fp ? id : null;
  }

  #ownDevice() {
    return isObject(this.#state.device) ? unhex(this.#state.device.id, 8) : null;
  }

  /** Stores the state; false if the browser would not. Resolves once a write after this call is done. */
  #save() {
    if (!this.#queue || this.#discard) return Promise.resolve(true);
    if (this.#enabled) {
      const settings = this.#settings(true);
      settings.state = this.#myState;
      settings.free = this.#myFree;
    }
    return this.#track(this.#queue.save().then(() => true, () => {
      this.#problem = 'The friends of this browser cannot be stored.';
      this.#changed();
      return false;
    }));
  }

  #changed() {
    // The safety codes take a moment (SHA-256 is asynchronous here): made once per friend
    const own = unb64(this.#state.fp, 16);
    if (own) {
      for (const [fp, f] of Object.entries(this.#friendsObj())) {
        if (f.state !== 'friend' || this.#safety.has(fp)) continue;
        const theirs = unb64(fp, 16);
        if (!theirs) continue;
        this.#safety.set(fp, '');
        this.#spawn(fc.safetyCode(own, theirs).then((code) => {
          this.#safety.set(fp, code);
          this.dispatchEvent(new Event('change'));
        }));
      }
    }
    this.dispatchEvent(new Event('change'));
  }

  #emit(type, detail) {
    this.dispatchEvent(new CustomEvent(type, { detail }));
  }

  // ---------------------------------------------------------------- what is under way

  #track(p) {
    this.#busy++;
    const end = () => {
      if (--this.#busy === 0) {
        const waiters = this.#idleWaiters;
        this.#idleWaiters = [];
        for (const w of waiters) w();
      }
    };
    p.then(end, end);
    return p;
  }

  /** Runs fn, tracked; never rejects (a bug is logged, the answer is undefined). */
  #task(fn) {
    return this.#track((async () => {
      try {
        return await fn();
      } catch (e) {
        console.warn('friends:', e);
        return undefined;
      }
    })());
  }

  /** Something that goes on by itself, tracked. */
  #spawn(p) {
    this.#track(Promise.resolve(p).catch((e) => console.warn('friends:', e)));
  }

  /** One at a time: what uses a conversation (sealing, opening) and stores it. */
  #exclusive(fn) {
    const result = this.#lockTail.then(fn);
    this.#lockTail = result.then(() => {}, () => {});
    return result;
  }

  /**
   * In the order asked, one after the other, per key: what goes to one identity's devices (its
   * fingerprint), a group's own sender key ("gs:"), its versions ("gp:"), its messages ("gm:").
   */
  #inLine(key, fn) {
    const before = this.#lines.get(key) || Promise.resolve();
    const result = before.then(fn);
    const tail = result.then(() => {}, () => {});
    this.#lines.set(key, tail);
    tail.then(() => {
      if (this.#lines.get(key) === tail) this.#lines.delete(key);
    });
    return result;
  }

  // ---------------------------------------------------------------- timers

  #pollInterval() {
    const hidden = typeof document !== 'undefined' && document.visibilityState === 'hidden';
    return this.#background || hidden ? POLL_HIDDEN_MS : POLL_VISIBLE_MS;
  }

  #schedulePoll() {
    clearTimeout(this.#pollTimer);
    this.#pollTimer = setTimeout(() => {
      this.#pollTimer = null;
      if (!this.#enabled) return;
      this.#poll();
      this.#schedulePoll();
    }, this.#pollInterval());
    if (this.#pollTimer && this.#pollTimer.unref) this.#pollTimer.unref();
  }

  #startTimers() {
    if (!this.#timers || this.#statusTimer !== null) return;
    this.#schedulePoll();
    this.#statusTimer = setInterval(() => this.#spawn(this.#putStatus()), STATUS_PUT_MS);
    if (this.#statusTimer.unref) this.#statusTimer.unref();
    if (typeof document !== 'undefined' && document.addEventListener) {
      this.#onVisibility = () => {
        // Back on the page: what came meanwhile at once
        if (document.visibilityState === 'visible' && this.#enabled) this.#poll();
        this.#schedulePoll();
      };
      document.addEventListener('visibilitychange', this.#onVisibility);
    }
  }

  #stopTimers() {
    clearTimeout(this.#pollTimer);
    clearInterval(this.#statusTimer);
    this.#pollTimer = null;
    this.#statusTimer = null;
    if (this.#onVisibility) document.removeEventListener('visibilitychange', this.#onVisibility);
    this.#onVisibility = null;
  }

  // ---------------------------------------------------------------- talking to the server

  /**
   * One request. Signed ones carry fp, a nonce n, the time t and sig over all fields but v, op,
   * t and sig. @returns {Promise<{ok: boolean, answer: object}>}
   */
  async #call(op, fields, signed = false, again = true) {
    const all = { ...fields };
    const form = new URLSearchParams();
    form.set('v', '1');
    form.set('op', op);
    if (signed) {
      const id = this.#identity();
      if (!id) return { ok: false, answer: {} };
      all.fp = b64(id.fp);
      // A few random bytes: two requests in the same second are not the same request
      all.n = b64(fc.randomBytes(8));
      // The server's time where this clock is off
      const t = String(Math.floor(Date.now() / 1000) + this.#clockOffset);
      const sig = await fc.sign(id.iks, fc.requestMessage(op, t, all));
      form.set('t', t);
      form.set('sig', b64(sig));
    }
    for (const [k, v] of Object.entries(all)) form.set(k, String(v));
    let reached = false;
    let answer = {};
    try {
      const reply = await this.#fetch(this.#server, {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: form.toString(),
        credentials: 'omit',
        referrerPolicy: 'no-referrer',
        signal: AbortSignal.timeout(CALL_TIMEOUT_MS),
      });
      reached = reply.ok;
      const text = await reply.text();
      if (text.length <= MAX_ANSWER) answer = parseObject(text);
    } catch (e) {
      reached = false;
    }
    const ok = reached && answer.ok === true;
    if (answer.error === 'stale_time' && typeof answer.now === 'number') {
      this.#clockOffset = Math.trunc(answer.now) - Math.floor(Date.now() / 1000);
      // Once more with the server's time: a clock that is off loses no request
      if (signed && again) return this.#call(op, fields, signed, false);
    }
    const online = reached && Object.keys(answer).length > 0;
    if (online !== this.#online) {
      this.#online = online;
      this.#changed();
    }
    return { ok, answer };
  }

  #poll() {
    if (this.#polling) {
      this.#pollAgain = true;
      return this.#polling;
    }
    this.#polling = this.#task(async () => {
      try {
        let rounds = 0;
        do {
          this.#pollAgain = false;
          await this.#pollOnce(rounds === 0);
        } while (this.#pollAgain && this.#enabled && ++rounds < POLL_ROUNDS);
      } finally {
        this.#polling = null;
      }
    });
    return this.#polling;
  }

  /** What waits on the server, as much as one answer holds; `first`: and what is to be tried again at each poll. */
  async #pollOnce(first) {
    if (!this.#enabled) return;
    if (first) {
      // The card, when the server did not take it (or did not answer) the last time
      if (this.#cardDue && !this.#publishing) this.#publishCard();
      // The groups, when not everybody has heard of a change of the card yet
      this.#spawn(this.#tellGroups());
      // The friend code's alias, when it is due
      this.#spawn(this.#putCode());
    }
    const device = b64(this.#ownDevice() || new Uint8Array(0));
    const lk = unhex(this.#state.lk, 16);
    await Promise.all([
      // The inbox of this device
      (async () => {
        const { ok, answer } = await this.#call('inbox_get', { device }, true);
        if (!ok) return;
        // More waiting than one answer holds: again once some of these are taken away
        if ((await this.#takeNotes(answer.notes, false, 'device', device)) && answer.more === true) this.#pollAgain = true;
        if (typeof answer.prekeys === 'number' && answer.prekeys < PREKEY_LOW) this.#spawn(this.#topUpPrekeys());
      })(),
      // The groups' boxes
      this.#pollGroups(),
      // The request box of the current link
      (async () => {
        if (!lk) return;
        const box = b64(await fc.requestBox(lk));
        const { ok, answer } = await this.#call('inbox_get', { box }, true);
        if (ok) await this.#takeNotes(answer.notes, true, 'box', box);
      })(),
      // The friends' statuses
      this.#pollStatuses(),
    ]);
    // In a group since the push subscription went to the server, or out of one: the server hears it
    if (this.#pushSub && this.#pushGroupList() !== this.#pushGroups) this.#spawn(this.setPush(this.#pushSub));
  }

  /**
   * The friends' statuses: each under a name worked out from their friends key and the day
   * (today's, and yesterday's around midnight, when clocks differ).
   */
  async #pollStatuses() {
    const today = Math.floor(Date.now() / DAY_MS);
    const boxes = [];
    const boxOf = new Map();
    for (const [fp, f] of Object.entries(this.#friendsObj())) {
      if (boxes.length >= 400) break;
      const key = f.state === 'friend' && isObject(f.fk) ? unhex(f.fk.key, 32) : null;
      if (!key) continue;
      const list = [];
      for (const day of [today, today - 1]) list.push(b64(await fc.statusBox(key, day)));
      boxes.push(...list);
      boxOf.set(fp, list);
    }
    if (!boxes.length) return;
    const { ok, answer } = await this.#call('status_get', { boxes: boxes.join(',') });
    if (ok) await this.#readStatuses(isObject(answer.notes) ? answer.notes : {}, boxOf);
  }

  async #readStatuses(notes, boxOf) {
    for (const fp of Object.keys(this.#friendsObj())) {
      const f = this.#friendsObj()[fp];
      if (!f) continue;
      // Today's note if there is one, else yesterday's
      const found = (boxOf.get(fp) || []).find((box) => typeof notes[box] === 'string');
      const note = found ? unb64(notes[found]) : null;
      const fk = isObject(f.fk) ? f.fk : {};
      const key = unhex(fk.key, 32);
      const fpBytes = unb64(fp, 16);
      if (!note || !key || !fpBytes) {
        this.#statuses.delete(fp);
        continue;
      }
      const opened = await fc.openStatus(key, num(fk.epoch), fpBytes, note);
      if (!opened) continue;
      const st = parseObject(opened.json);
      // Only a fresh one: a server could hand out an old note of the same key again
      if (Math.abs(Date.now() - num(st.at)) > STATUS_MAX_AGE_MS) continue;
      if ('room' in st) {
        const clean = cleanRoom(st.room);
        if (Object.keys(clean).length) st.room = clean;
        else delete st.room;
      }
      const before = this.#statuses.get(fp) || {};
      st.seen = Date.now();
      this.#statuses.set(fp, st);
      // Somebody opened a room since the last look
      const roomNow = isObject(st.room) ? st.room : {};
      if (Object.keys(roomNow).length && !(isObject(before.room) && Object.keys(before.room).length)) {
        this.#emit('hosting', { fp, name: str(f.name), title: str(roomNow.title) });
      }
    }
    this.#changed();
  }

  /** This device's signed prekey, made or renewed; the one before stays for a while. */
  async #ensureSignedPrekey(dev) {
    if (dev.spk && Date.now() - num(dev.spk_made) < SPK_RENEW_MS) return;
    const spk = await fc.generateKeyPair({ usage: 'ecdh' });
    if (dev.spk) {
      dev.spk_prev = dev.spk;
      dev.spk_prev_id = dev.spk_id;
    }
    dev.spk = spk;
    dev.spk_id = num(dev.spk_id) + 1;
    dev.spk_made = Date.now();
  }

  /**
   * Puts the card with this device on the server, without the devices taken off it (removeDevice);
   * one at a time, once more if asked meanwhile.
   */
  #publishCard() {
    if (this.#publishing) {
      this.#publishAgain = true;
      return this.#publishing;
    }
    this.#publishing = this.#task(async () => {
      try {
        do {
          this.#publishAgain = false;
          await this.#publishOnce();
        } while (this.#publishAgain && this.#enabled);
      } finally {
        this.#publishing = null;
      }
    });
    return this.#publishing;
  }

  /** The card once; `leaving`: without this device (friends switched off here). */
  async #publishOnce(leaving = false) {
    const id = this.#identity();
    const dev = this.#state.device;
    if (!id || !isObject(dev)) return;
    this.#cardDue = true;
    await this.#ensureSignedPrekey(dev);
    await this.#save();
    // The card on the server lists the other own devices too: they stay
    const { ok, answer } = await this.#call('card_get', { fp: b64(id.fp) });
    if (this.#identity() !== id) return;
    let seq = num(this.#state.seq);
    let devices = [];
    const current = ok ? await this.#decode(answer.card) : null;
    if (current && bytesEqual(current.fp, id.fp)) {
      seq = Math.max(seq, current.seq);
      devices = current.devices;
    } else if (answer.error !== 'unknown') {
      // Only the server's "unknown" means that there is none yet: without an answer nobody knows
      // which devices are on it, and nothing is put until the next poll
      return;
    }
    const mineId = this.#ownDevice();
    if (!mineId || !dev.spk) return;
    // A device the card did not list yet: the friends hear of it, so they write to it too. A new one
    // (`fresh`) until the server said that it has the card with it
    const newDevice = dev.fresh === true || !devices.some((d) => bytesEqual(d.id, mineId));
    const off = Array.isArray(dev.off) ? dev.off : [];
    const spkId = num(dev.spk_id);
    const mine = { id: mineId, kind: DEVICE_KIND_WEB, spkId, spk: dev.spk.pub, spkSig: await fc.signPrekey(id, mineId, spkId, dev.spk.pub) };
    devices = devices.filter((d) => !bytesEqual(d.id, mineId) && !off.includes(hex(d.id)));
    if (!leaving) devices.unshift(mine);
    if (!devices.length) {
      // The last device goes: its friend code with it (the card runs out by itself)
      if (leaving) await this.#call('code_put', { alias: '' }, true);
      return;
    }
    devices = devices.slice(0, fc.MAX_DEVICES);
    const profile = { name: this.#profileName };
    if (this.#profileAvatar) profile.avatar = standardBase64(this.#profileAvatar);
    if (this.#profilePad) profile.pad = this.#profilePad;
    if (this.#profilePlate) profile.plate = this.#profilePlate;
    if (this.#profileInvite) profile.invite = this.#profileInvite;
    const lk = unhex(this.#state.lk, 16) || new Uint8Array(16);
    const card = { seq: seq + 1, devices, profile: await fc.sealProfile(lk, id.fp, JSON.stringify(profile)) };
    const out = await fc.encodeCard(id, card);
    if (!out || this.#identity() !== id) return;
    this.#state.seq = card.seq;
    this.#state.card = b64(out);
    await this.#save();
    const put = await this.#call('card_put', { card: b64(out) }, true);
    if (put.ok) this.#spawn(this.#refreshDevices());
    if (put.ok || CARD_REFUSED.includes(put.answer.error)) this.#cardDue = false;
    if (!put.ok || leaving || this.#identity() !== id) return;
    this.#cardFetched.delete(this.#state.fp);
    delete dev.fresh;
    // Noted until a card without them was taken for sure, so whoever has to know is told now, also
    // when the answer to an earlier try was lost
    const removed = off.length > 0;
    if (removed) {
      dev.off = dev.off.filter((d) => !off.includes(d));
      this.#deviceGone(this.#state.fp, card.seq);
    }
    if (newDevice || removed) {
      this.#renewKeys(this.#state.fp);
      dev.tell = Date.now();
    }
    // Another controller or nameplate: told once for each change, not for each start of the page
    // (the last one told is kept), now that it is on the card
    let look = false;
    for (const key of this.#lookSet) {
      if (JSON.stringify(this.#state[key] || null) === JSON.stringify(profile[key] || null)) continue;
      look = true;
      if (profile[key]) this.#state[key] = profile[key];
      else delete this.#state[key];
    }
    await this.#save();
    if (newDevice || look) {
      for (const [fp, f] of Object.entries(this.#friendsObj())) {
        if (f.state === 'friend') this.#spawn(this.#sendPayload(fp, { t: 'card' }, false));
      }
    }
    if (newDevice || removed) this.#spawn(this.#sendPayload(this.#state.fp, { t: 'card' }, false));
    // The sender keys of the others, from the own other devices: none came with a backup
    for (const [gid, g] of Object.entries(newDevice && isObject(this.#state.groups) ? this.#state.groups : {})) {
      if (isObject(g) && g.left !== true && !isObject(g.chains)) this.#spawn(this.#sendPayload(this.#state.fp, { t: 'askkeys', group: gid }, false));
    }
    this.#spawn(this.#tellGroups());
    // The request box of the current link, and the own devices' token
    const box = b64(await fc.requestBox(unhex(this.#state.lk, 16) || new Uint8Array(16)));
    this.#spawn(this.#call('requests_set', { box }, true));
    // The friend code of the current link: the card is on the server now, the code's alias goes with it
    this.#spawn(this.#putCode(true));
    this.#spawn(tokenHash(this.#state.self_token).then((hash) => this.#call('token_add', { hash }, true)));
    // The first one-time prekeys; later ones when the server says it has few left
    if (this.#state.device.next_opk === undefined) this.#spawn(this.#topUpPrekeys());
  }

  /**
   * The own card lists a device more or less (`tell`: since when): in every group the others get a
   * new sender key of this device. By it they see one that is new on the card, and hear of one that
   * was taken off (#handOutKey). At every poll again, until each device of the members has it.
   */
  async #tellGroups() {
    const dev = this.#state.device;
    const since = isObject(dev) ? num(dev.tell) : 0;
    if (!since || !this.#enabled) return;
    let told = true;
    for (const [gid, g] of Object.entries(isObject(this.#state.groups) ? this.#state.groups : {})) {
      if (isObject(g) && g.left !== true && !(await this.#inLine(`gs:${gid}`, () => this.#keyToAll(gid)))) told = false;
    }
    // A sender key from before is over after a week in any case
    if ((!told && Date.now() - since < SENDER_KEY_RENEW_MS) || dev.tell !== since) return;
    delete dev.tell;
    await this.#save();
  }

  async #topUpPrekeys() {
    if (this.#toppingUp || !this.#enabled) return;
    this.#toppingUp = true;
    try {
      const dev = this.#state.device;
      if (!isObject(dev.opks)) dev.opks = {};
      let next = num(dev.next_opk) || 1;
      const keys = new Uint8Array(PREKEY_BATCH * 69);
      const view = new DataView(keys.buffer);
      for (let i = 0; i < PREKEY_BATCH; i++) {
        const pair = await fc.generateKeyPair({ usage: 'ecdh' });
        const id = next++;
        dev.opks[id] = pair;
        view.setUint32(i * 69, id);
        keys.set(pair.pub, i * 69 + 4);
      }
      // Prekeys the server gave out but nobody used are not kept forever: the oldest go
      const ids = Object.keys(dev.opks).map(Number).sort((a, b) => a - b);
      for (let i = 0; i < ids.length - PREKEYS_KEPT; i++) delete dev.opks[ids[i]];
      dev.next_opk = next;
      await this.#save();
      await this.#call('prekeys_put', { device: b64(unhex(dev.id, 8)), keys: b64(keys) }, true);
    } finally {
      this.#toppingUp = false;
    }
  }

  /** Puts the own status note; invisible or shown to nobody, the note goes (one empty put). */
  async #putStatus() {
    if (!this.#enabled) return;
    if (this.#statusInFlight) {
      this.#statusAgain = true;
      return;
    }
    this.#statusInFlight = true;
    try {
      await this.#putStatusOnce();
    } finally {
      this.#statusInFlight = false;
    }
    // Whatever changed while this one was on its way
    if (this.#statusAgain) {
      this.#statusAgain = false;
      await this.#putStatus();
    }
  }

  async #putStatusOnce() {
    const id = this.#identity();
    if (!id) return;
    if (this.#myState === 'invisible' || this.showStatus === 'nobody') {
      if (this.#statusHidden) return;
      this.#statusHidden = true;
      await this.#call('status_put', { note: '' }, true);
      return;
    }
    this.#statusHidden = false;
    let fk = isObject(this.#state.fk) ? this.#state.fk : {};
    let day = Math.floor((Date.now() - num(fk.start)) / DAY_MS);
    if (day > 365) {
      // A year on one epoch: a new one, sent to every friend
      this.#newFriendsEpoch();
      fk = this.#state.fk;
      day = 0;
      await this.#save();
      for (const [fp, f] of Object.entries(this.#friendsObj())) if (f.state === 'friend') this.#sendFriendsKey(fp);
      this.#syncOwn('', true);
    }
    const st = { state: this.#myState, web: true };
    if (this.showGame && this.#activity) st.activity = this.#activity;
    if (this.friendsJoin !== 'never' && this.#room) st.room = this.#room;
    if (this.#myFree) st.free = this.#myFree;
    st.at = Date.now();
    const key = unhex(fk.key, 32);
    if (!key) return;
    const note = await fc.sealStatus(key, num(fk.epoch), Math.max(0, day), id.fp, JSON.stringify(st));
    const box = b64(await fc.statusBox(key, Math.floor(Date.now() / DAY_MS)));
    await this.#call('status_put', { note: b64(note), box }, true);
  }

  // ---------------------------------------------------------------- cards

  /** A card from its base64url text, its signatures checked; the same text is read once. */
  #decode(text) {
    if (typeof text !== 'string' || !text) return Promise.resolve(null);
    let p = this.#decoded.get(text);
    if (!p) {
      const bytes = unb64(text);
      p = bytes ? fc.decodeCard(bytes).catch(() => null) : Promise.resolve(null);
      if (this.#decoded.size > 200) this.#decoded.clear();
      this.#decoded.set(text, p);
    }
    return p;
  }

  /** Keeps a card fetched for fp if it is valid; an older one than the card kept does not win. */
  async #keepCard(fp, text) {
    const card = await this.#decode(text);
    if (!card || b64(card.fp) !== fp) return null;
    for (;;) {
      if (!isObject(this.#state.cards)) this.#state.cards = {};
      const cards = this.#state.cards;
      const oldText = cards[fp];
      if (oldText && oldText !== text) {
        const old = await this.#decode(oldText);
        if (this.#state.cards !== cards || cards[fp] !== oldText) continue;
        if (old && old.seq > card.seq) return old;
      }
      cards[fp] = text;
      if (fp === this.#state.fp) this.#spawn(this.#refreshDevices());
      return card;
    }
  }

  /** A friend's name and picture from their card, opened with their link key. */
  async #refreshProfile(fp, card) {
    const f = this.#friendsObj()[fp];
    const lk = f && unhex(f.lk, 16);
    if (!lk) return;
    const json = await fc.openProfile(lk, card.fp, card.profile);
    if (json === null || this.#friendsObj()[fp] !== f) return;
    const profile = parseObject(json);
    f.name = str(profile.name).slice(0, 32);
    f.avatar = cleanAvatar(profile.avatar);
    const pad = padField(profile.pad);
    if (pad) f.pad = pad;
    else delete f.pad;
    const plate = plateField(profile.plate);
    if (plate) f.plate = plate;
    else delete f.plate;
    const invite = inviteField(profile.invite);
    if (invite) f.invite = invite;
    else delete f.invite;
  }

  /**
   * Whether a card may be asked for now: a few times in a row, then once in a while. Notes and answers
   * can have the same card looked at again and again; whatever they say, this keeps it from going on
   * without a pause.
   */
  #mayAsk(fp) {
    const now = performance.now();
    const next = Math.max(this.#cardAsks.get(fp) || 0, now) + CARD_ASK_MS;
    if (next - now > CARD_ASKS * CARD_ASK_MS) return false;
    this.#cardAsks.set(fp, next);
    return true;
  }

  /**
   * A card, from the cache if it was fetched a short while ago, else from the server; null if none.
   * While it may not be asked for (#mayAsk) none either, or with `known` the newest one known here.
   */
  async #withCard(fp, known = false) {
    const cached = isObject(this.#state.cards) ? this.#state.cards[fp] : null;
    if (cached && Date.now() - (this.#cardFetched.get(fp) || 0) < CARD_CACHE_MS) {
      const card = await this.#decode(cached);
      if (card && card.seq >= this.#goneLately(fp)) return card;
    }
    if (!this.#mayAsk(fp)) return known ? this.#cardOf(fp) : null;
    const { ok, answer } = await this.#call('card_get', { fp });
    const card = ok ? await this.#keepCard(fp, answer.card) : null;
    if (!card) return null;
    this.#cardFetched.set(fp, Date.now());
    await this.#refreshProfile(fp, card);
    await this.#save();
    // A device that is new on it gets the sender keys of the groups shared with them; by a card from
    // before a device was taken off nobody gets any (#sendSealedNow)
    if (card.seq >= this.#goneLately(fp)) this.#handOutKeys(fp);
    return card;
  }

  // ---------------------------------------------------------------- sending sealed payloads

  #sessionsOf(key) {
    const entry = isObject(this.#state.sessions) ? this.#state.sessions[key] : null;
    return entry && Array.isArray(entry.s) ? entry.s : [];
  }

  #storeSessions(key, list) {
    if (!isObject(this.#state.sessions)) this.#state.sessions = {};
    const sessions = this.#state.sessions;
    // Older ones stay a while: both sides may have started one at the same moment
    const kept = list.slice(0, SESSIONS_KEPT);
    if (!kept.length) {
      delete sessions[key];
      return;
    }
    sessions[key] = { ...(isObject(sessions[key]) ? sessions[key] : {}), s: kept };
  }

  /** The ephemeral keys a device started conversations with: a first message comes only once. */
  #seenEk(key, ek) {
    const entry = isObject(this.#state.sessions) ? this.#state.sessions[key] : null;
    return !!entry && Array.isArray(entry.ek) && entry.ek.includes(ek);
  }

  #rememberEk(key, ek) {
    if (!isObject(this.#state.sessions)) this.#state.sessions = {};
    const sessions = this.#state.sessions;
    const entry = isObject(sessions[key]) ? sessions[key] : (sessions[key] = {});
    const eks = Array.isArray(entry.ek) ? entry.ek : (entry.ek = []);
    if (eks.includes(ek)) return;
    eks.push(ek);
    while (eks.length > EKS_KEPT) eks.shift();
  }

  /**
   * Seals a payload for every device of an identity (a friend's, or the own other devices) and
   * sends it: a request into their request box, everything else into their devices' inboxes.
   * Called in the order the payloads should arrive in; resolves to whether every copy went out.
   */
  #sendPayload(fp, payloadIn, toOwnDevices = true) {
    if (!this.#enabled) return Promise.resolve(false);
    const payload = { ...payloadIn };
    if (!('id' in payload)) payload.id = randomId();
    if (!('at' in payload)) payload.at = Date.now();
    const plain = JSON.stringify(payload);
    // Taken now: the record may go right after (a "no", unfriending)
    const f = this.#friendsObj()[fp] || {};
    const own = fp === this.#state.fp;
    const requestBox = payload.t === 'request';
    const lkHex = f.lk;
    const token = own ? str(this.#state.self_token) : str(f.token);
    return this.#track(this.#inLine(fp, async () => {
      let target = '';
      if (requestBox) {
        const lk = unhex(lkHex, 16);
        if (lk) target = b64(await fc.requestBox(lk));
      } else {
        target = token;
      }
      if (!target || !this.#enabled) return false;
      // The own other devices get a copy, so each of them shows the whole chat
      if (toOwnDevices && !own) this.#spawn(this.#sendPayload(this.#state.fp, { t: 'sync', to: fp, of: payload }, false));
      return this.#sendSealedNow(fp, plain, requestBox ? 'request' : 'inbox', target, '');
    }));
  }

  /**
   * A sealed payload for every device of one identity (but this one, and the own ones taken off),
   * the way the route says; with `only`, for the devices it wants ("fp:device"), told of each one
   * that got it, and none by a card from before a device was taken off it.
   */
  async #sendSealedNow(fp, plain, route, target, token, only = null) {
    const own = fp === this.#state.fp;
    const off = own && isObject(this.#state.device) && Array.isArray(this.#state.device.off) ? this.#state.device.off : [];
    // A message goes by the card known here where it may not be looked at again now, a sender key does not
    const card = await this.#withCard(fp, !only);
    if (!card) return false;
    const ownDevice = this.#ownDevice();
    const others = (c) => c.devices.filter((d) => !(own && ownDevice && bytesEqual(d.id, ownDevice)) && !off.includes(hex(d.id))
      && (!only || (c.seq >= this.#goneLately(fp) && only.wants(sessionKey(fp, d.id)))));
    // Devices without a conversation yet get a one-time prekey each; the others need none
    const missing = others(card).filter((d) => !this.#sessionsOf(sessionKey(fp, d.id)).length).map((d) => b64(d.id));
    let use = card;
    let prekeys = {};
    if (missing.length) {
      const { ok, answer } = await this.#call('bundle_get', { fp, devices: missing.join(',') });
      if (ok) {
        use = (await this.#keepCard(fp, answer.card)) || card;
        prekeys = isObject(answer.prekeys) ? answer.prekeys : {};
      }
    }
    const to = others(use);
    const sent = await Promise.all(to.map((d) =>
      this.#sendToDevice(fp, use, d, prekeys[b64(d.id)], plain, route, target, token)));
    if (only && only.got && sent.some(Boolean)) {
      to.forEach((d, i) => sent[i] && only.got(sessionKey(fp, d.id)));
      await this.#save();
    }
    return sent.every(Boolean);
  }

  async #sendToDevice(fp, card, device, opk, plain, route, target, token) {
    const id = this.#identity();
    const ownDevice = this.#ownDevice();
    if (!id || !ownDevice) return false;
    let bundleOpk = null;
    if (isObject(opk)) {
      const pub = unb64(opk.pub, 65);
      if (pub && (await fc.validPublic(pub)) && num(opk.id) > 0) bundleOpk = { id: num(opk.id) >>> 0, pub };
    }
    const key = sessionKey(fp, device.id);
    const note = await this.#exclusive(async () => {
      const list = this.#sessionsOf(key).slice();
      let session = list[0];
      if (!isObject(session) || !session.r) {
        // A new conversation with this device: X3DH with its signed prekey, and a one-time prekey if the server had one
        const bundle = { fp: card.fp, ikd: card.ikd, device: device.id, spkId: device.spkId, spk: device.spk,
          opkId: bundleOpk ? bundleOpk.id : 0, opk: bundleOpk ? bundleOpk.pub : null };
        const start = await fc.x3dhInitiate(id, ownDevice, bundle);
        const r = start && (await fc.ratchetInitInitiator(start.sk, device.spk));
        if (!r) return null;
        session = { ad: start.ad, x3dh: { ek: b64(start.ek.pub), spk_id: bundle.spkId, opk_id: bundle.opkId }, r };
        list.unshift(session);
      }
      const e = { kind: 2, fromFp: id.fp, fromDevice: ownDevice, toDevice: device.id };
      // Until the other device has answered, every message carries what X3DH needs
      if (isObject(session.x3dh)) {
        e.kind = 1;
        e.ek = unb64(session.x3dh.ek, 65);
        e.spkId = num(session.x3dh.spk_id);
        e.opkId = num(session.x3dh.opk_id);
        if (!e.ek) return null;
      }
      const sealed = await fc.ratchetEncrypt(session.r, session.ad, plain);
      if (!sealed) return null;
      e.header = sealed.header;
      e.sealed = sealed.sealed;
      const bytes = fc.encodeEnvelope(e);
      // Kept before it goes out: one message key is never used twice, even after a crash
      this.#storeSessions(key, list);
      if (!(await this.#save()) || !bytes) return null;
      return b64(bytes);
    });
    if (!note) return false;
    let r;
    if (route === 'request') r = await this.#call('request_put', { box: target, note });
    else if (route === 'group') r = await this.#call('group_put', { box: target, token, note });
    else r = await this.#call('inbox_put', { fp, device: b64(device.id), token: target, note });
    return r.ok;
  }

  // ---------------------------------------------------------------- receiving

  /**
   * Notes from an inbox or the request box: unknown senders' cards first, then each one, then the ack.
   * Resolves to whether the server took some of them away.
   */
  async #takeNotes(notesIn, fromRequestBox, ackField, ackValue) {
    const notes = Array.isArray(notesIn) ? notesIn.filter(isObject) : [];
    if (!notes.length) return false;
    const ownDevice = this.#ownDevice();
    if (!ownDevice) return false;
    const read = notes.map((n) => {
      const bytes = unb64(n.note);
      return { id: str(n.id), bytes, e: bytes ? fc.decodeEnvelope(bytes) : null };
    });
    // Who starts a conversation is looked up first: X3DH needs their card
    const cards = isObject(this.#state.cards) ? this.#state.cards : {};
    const unknown = new Set();
    for (const { e } of read) {
      if (e && bytesEqual(e.toDevice, ownDevice) && e.kind === 1 && !cards[b64(e.fromFp)]) unknown.add(b64(e.fromFp));
    }
    // Senders the server has no card of: their notes can never be opened and go (a box full of
    // them would keep real requests out)
    const gone = new Set();
    await Promise.all([...unknown].filter((fp) => this.#mayAsk(fp)).map(async (fp) => {
      const { ok, answer } = await this.#call('card_get', { fp });
      if (ok && (await this.#keepCard(fp, answer.card))) this.#cardFetched.set(fp, Date.now());
      else if (answer.error === 'unknown') gone.add(fp);
    }));
    const ids = [];
    for (const { id, bytes, e } of read) {
      // The request box is shared by the own devices: each takes away only its own notes
      if (e && fromRequestBox && !bytesEqual(e.toDevice, ownDevice)) continue;
      if (!e || (await this.#handleEnvelope(bytes, fromRequestBox)) || gone.has(b64(e.fromFp))) ids.push(id);
    }
    if (!ids.length) return false;
    const { ok, answer } = await this.#call('inbox_ack', { [ackField]: ackValue, ids: ids.join(',') }, true);
    return ok && num(answer.removed) > 0;
  }

  /** False if it has to wait (the sender's card is missing); true once it is done with, opened or not. */
  async #handleEnvelope(bytes, fromRequestBox, group = '') {
    const opened = await this.#exclusive(() => this.#openEnvelope(bytes, fromRequestBox, group));
    if (opened.payload) {
      // Stored with what was in it, in one: a page that goes away in between opens the note again
      await this.#handlePayload(opened.from, opened.payload, opened.own, opened.device, group);
      await this.#save();
      this.#spawn(this.#meetDevice(opened.from, opened.device));
    }
    return opened.done;
  }

  /** A device that is not on the card known here wrote: that card is fetched again (#withCard). */
  async #meetDevice(fp, device) {
    const card = await this.#cardOf(fp);
    if (!card || card.devices.some((d) => hex(d.id) === device)) return;
    this.#cardFetched.delete(fp);
    await this.#withCard(fp);
  }

  async #openEnvelope(bytes, fromRequestBox, group) {
    const e = fc.decodeEnvelope(bytes);
    const id = this.#identity();
    const ownDevice = this.#ownDevice();
    if (!e || !id || !ownDevice || !bytesEqual(e.toDevice, ownDevice)) return { done: true };
    const from = b64(e.fromFp);
    const own = from === this.#state.fp;
    const f = this.#friendsObj()[from];
    if ((f && f.state === 'blocked') || (own && bytesEqual(e.fromDevice, ownDevice))) return { done: true };
    // Strangers reach only the request box, and members of a shared group its box
    const g = group ? this.#group(group) : null;
    const member = !!g && fpsOf(g.members).includes(from);
    if (!own && !f && !fromRequestBox && !member) return { done: true };
    const key = sessionKey(from, e.fromDevice);
    const list = this.#sessionsOf(key).slice();
    const ek = b64(e.ek);
    const now = Date.now();
    let plain = null;
    let session = null;
    let used = -1;
    // A conversation already there: the newest first, then the older ones
    for (let i = 0; i < list.length && used < 0; i++) {
      const s = list[i];
      if (!isObject(s) || !s.r || !s.ad) continue;
      if (e.kind === 1 && s.their_ek !== ek) continue;
      const p = await fc.ratchetDecrypt(s.r, s.ad, e.header, e.sealed, now);
      if (!p) continue;
      // They answered: our messages need no X3DH part any more
      delete s.x3dh;
      session = s;
      used = i;
      plain = p;
    }
    if (used < 0) {
      // A first message that started a conversation before is a copy: starting it again would
      // put a second conversation next to the one the other side goes on with
      if (e.kind !== 1 || this.#seenEk(key, ek)) return { done: true };
      // A new conversation: X3DH with this device's prekeys and their identity from their card
      const cardText = isObject(this.#state.cards) ? this.#state.cards[from] : null;
      const card = cardText ? await this.#decode(cardText) : null;
      if (!card) return { done: false };
      const dev = this.#state.device;
      let spk = null;
      if (dev.spk && num(dev.spk_id) === e.spkId) spk = dev.spk;
      else if (dev.spk_prev && num(dev.spk_prev_id) === e.spkId) spk = dev.spk_prev;
      // A first message for a signed prekey gone, or a one-time prekey used already
      if (!spk) return { done: true };
      let opk = null;
      if (e.opkId) {
        opk = isObject(dev.opks) ? dev.opks[e.opkId] : null;
        if (!opk) return { done: true };
      }
      const x = await fc.x3dhRespond(id, ownDevice, spk, opk, e.fromFp, card.ikd, e.fromDevice, e.ek);
      if (!x) return { done: true };
      const r = fc.ratchetInitResponder(x.sk, spk);
      plain = await fc.ratchetDecrypt(r, x.ad, e.header, e.sealed, now);
      if (!plain) return { done: true };
      session = { their_ek: ek, ad: x.ad, r };
      if (e.opkId) delete dev.opks[e.opkId];
      list.unshift(session);
      used = 0;
    }
    // The one that worked is the one to answer with
    list.splice(used, 1);
    list.unshift(session);
    this.#storeSessions(key, list);
    if (e.kind === 1) this.#rememberEk(key, ek);
    return { done: true, payload: parseObject(decoder.decode(plain)), from, own, device: hex(e.fromDevice) };
  }

  /** Reads the link key a request or a yes carries and the profile it opens on their card. */
  async #profileFrom(from, lkText) {
    const lk = unb64(lkText, 16);
    if (!lk) return null;
    const out = { lk: hex(lk) };
    const cardText = isObject(this.#state.cards) ? this.#state.cards[from] : null;
    const card = cardText ? await this.#decode(cardText) : null;
    const json = card ? await fc.openProfile(lk, card.fp, card.profile) : null;
    if (json !== null) {
      const profile = parseObject(json);
      out.name = str(profile.name).slice(0, 32);
      out.avatar = cleanAvatar(profile.avatar);
      const pad = padField(profile.pad);
      if (pad) out.pad = pad;
      const plate = plateField(profile.plate);
      if (plate) out.plate = plate;
      const invite = inviteField(profile.invite);
      if (invite) out.invite = invite;
    }
    return out;
  }

  async #handlePayload(from, p, ownDevice, fromDevice = '', group = '') {
    if (!this.#enabled) return;
    const t = str(p.t);
    const friends = this.#friendsObj();
    const f = friends[from];
    const fState = f ? str(f.state) : '';

    // Somebody who is no friend: from the request box only what a request needs, from a group's
    // box only what the group needs
    if (!ownDevice && fState !== 'friend') {
      const allowed = group ? ['group', 'senderkey', 'askkeys', 'leave'] : ['request', 'accept', 'decline', 'card'];
      if (!allowed.includes(t)) return;
    }
    // What concerns a group: from any member (friends or not), through any way it came
    if (t === 'group') {
      await this.#applyGroup(from, p);
      return;
    }
    if (t === 'senderkey' || t === 'askkeys' || t === 'leave') {
      const gid = str(p.group);
      const g = this.#group(gid);
      if (!g || g.left === true || !fpsOf(g.members).includes(from)) return;
      if (t === 'leave') {
        // One admin takes them out (the one with the lowest fingerprint), on one of its devices:
        // two would each make a token of their own
        const admins = fpsOf(g.admins).map((a) => unb64(a, 16)).sort(fc.compareBytes);
        if (ownDevice || !admins.length || b64(admins[0]) !== this.#state.fp) return;
        // By the devices on the card now: nobody waits for one that has left
        this.#cardFetched.delete(this.#state.fp);
        await this.#withCard(this.#state.fp);
        await this.#refreshDevices();
        if (this.#actingDevice() && fpsOf((this.#group(gid) || {}).members).includes(from)) await this.removeFromGroup(gid, from, false);
        return;
      }
      if (!fromDevice) return;
      // Answered beside the notes that come: it looks at the card first
      if (t === 'askkeys') {
        this.#spawn(this.#answerKeys(gid, from, fromDevice, p.of));
        return;
      }
      this.#deviceGone(from, p.gone);
      if (await this.#takeKey(gid, `${from}:${fromDevice}`, p)) await this.#openWaiting(gid);
      return;
    }
    // Their card changed (a new device, their controller): fetched again now, for the name,
    // the picture and the controller in the list (older apps fetch it before the next message)
    if (t === 'card') {
      this.#cardFetched.delete(from);
      this.#spawn((async () => {
        if (await this.#withCard(from)) {
          this.#changed();
          await this.#save();
        }
      })());
      return;
    }
    if (ownDevice) {
      // What another device of the own identity did
      if (t === 'sync') {
        const of = isObject(p.of) ? p.of : {};
        const to = str(p.to);
        if (of.t === 'seen') await this.#markSeenUpTo(to, num(of.upto_at));
        else if (of.t === 'vote') await this.#applyVote(to, str(of.plan), this.#state.fp, of.answers);
        else if (of.t === 'react') await this.#applyReaction(to, str(of.msg), this.#state.fp, str(of.emoji), of.on === true);
        else if (of.t === 'delete') await this.#applyDelete(to, str(of.msg), this.#state.fp);
        else if (of.t === 'text' || of.t === 'join' || of.t === 'plan') {
          const mine = { ...of, from: this.#state.fp, mine: true, state: 'sent' };
          for (const key of ['embed', 'reply', 'quote', 'deleted', 'system', 'reactions', 'votes', 'gift', 'opened']) delete mine[key];
          if (of.t === 'text') {
            const embed = cleanEmbed(of.embed, str(of.text));
            if (Object.keys(embed).length) mine.embed = embed;
            Object.assign(mine, cleanReply(of));
            // Gifts and their receipts only between two friends, never in a group
            if (!this.#group(to)) takeGift(of, mine);
          }
          await this.#addMessage(to, mine);
        }
      } else if (t === 'senderkeys') {
        // The sender keys of others in a group, as another own device has them
        const gid = str(p.group);
        const members = fpsOf((this.#group(gid) || {}).members);
        let came = false;
        for (const [device, c] of Object.entries(isObject(p.chains) ? p.chains : {})) {
          const [fp, id] = device.split(':');
          if (!members.includes(fp) || !unhex(id, 8) || !isObject(c) || device === sessionKey(this.#state.fp, this.#ownDevice() || new Uint8Array(0))) continue;
          came = (await this.#takeKey(gid, device, c, true)) || came;
        }
        if (came) await this.#openWaiting(gid);
      } else if (t === 'own') {
        // A friend's record, the friends key or the link key changed on another own device
        const record = isObject(p.friend) ? p.friend : {};
        const who = str(record.fp);
        if (who && who !== this.#state.fp) {
          if (record.removed === true) {
            delete friends[who];
            this.#statuses.delete(who);
          } else {
            const merged = isObject(friends[who]) ? friends[who] : {};
            for (const [k, v] of Object.entries(record)) if (k !== 'fp') merged[k] = v;
            friends[who] = merged;
          }
          // Their name and picture come with their card, fetched next time
          this.#cardFetched.delete(who);
        }
        if (isObject(p.fk)) this.#state.fk = p.fk;
        if (typeof p.lk === 'string') this.#state.lk = p.lk;
        this.#changed();
        await this.#save();
        // A new link key from another own device: its friend code here too
        if (typeof p.lk === 'string') this.#spawn(this.#putCode());
      }
      return;
    }

    if (t === 'request') {
      if (fState === 'friend' || fState === 'blocked') return;
      const profile = await this.#profileFrom(from, p.lk);
      const now = this.#friendsObj()[from];
      const nowState = now ? str(now.state) : '';
      if (!profile || nowState === 'friend' || nowState === 'blocked') return;
      // Both asked each other at once: that is a yes from both sides
      const both = nowState === 'requested';
      const record = { ...(now || {}), ...profile, state: both ? 'friend' : 'incoming', token: str(p.token),
        text: str(p.text).slice(0, 200), since: Date.now(), ...(p.brought === true ? { brought: true } : {}) };
      this.#friendsObj()[from] = record;
      if (both) this.#sendFriendsKey(from);
      else this.#emit('request', { fp: from, name: str(record.name) });
      this.#changed();
      await this.#save();
    } else if (t === 'accept') {
      if (fState !== 'requested') return;
      const profile = await this.#profileFrom(from, p.lk);
      const now = this.#friendsObj()[from];
      if (!profile || !now || now.state !== 'requested') return;
      this.#friendsObj()[from] = { ...now, ...profile, state: 'friend', token: str(p.token), fk: isObject(p.fk) ? p.fk : {},
        since: Date.now(), ...(p.brought === true ? { brought: true } : {}) };
      // And our friends key for them
      this.#sendFriendsKey(from);
      this.#spawn(this.#putStatus());
      this.#changed();
      await this.#save();
    } else if (fState !== 'friend') {
      // From here on: friends only, but a "no" to our request
      if (t === 'decline' && fState === 'requested') {
        if (str(f.my_token)) this.#removeToken(f.my_token);
        delete friends[from];
        this.#changed();
        await this.#save();
      }
    } else if (t === 'fk') {
      const fk = {};
      if (p.key !== undefined) fk.key = p.key;
      if (p.epoch !== undefined) fk.epoch = p.epoch;
      f.fk = fk;
      await this.#save();
    } else if (t === 'owned') {
      // What the friend owns (docs/friends-protocol.md "Owned"): the shop marks it; "off" forgets it
      const o = p.off === true ? null : ownedField(p);
      if (o) f.owned = { items: o.items, all: o.all, at: Date.now() };
      else delete f.owned;
      this.#changed();
      await this.#save();
    } else if (t === 'lk') {
      const lk = unb64(p.lk, 16);
      if (lk) {
        f.lk = hex(lk);
        await this.#save();
      }
    } else if (t === 'vote') {
      await this.#applyVote(from, str(p.plan), from, p.answers);
    } else if (t === 'react') {
      await this.#applyReaction(from, str(p.msg), from, str(p.emoji), p.on === true);
    } else if (t === 'delete') {
      await this.#applyDelete(from, str(p.msg), from);
    } else if (t === 'seen') {
      await this.#applyRead(from, from, num(p.upto_at));
    } else if (t === 'text' || t === 'join' || t === 'plan') {
      const m = {};
      if (p.id !== undefined) m.id = p.id;
      if (p.at !== undefined) m.at = p.at;
      m.text = str(p.text).slice(0, 4000);
      m.from = from;
      m.mine = false;
      if (t === 'text') {
        const embed = cleanEmbed(p.embed, m.text);
        if (Object.keys(embed).length) m.embed = embed;
        Object.assign(m, cleanReply(p));
        takeGift(p, m);
      }
      if (t === 'join') {
        const card = cleanRoom(p.join);
        if (!Object.keys(card).length) return;
        m.join = card;
      }
      if (t === 'plan') {
        const plan = cleanPlan(p.plan);
        if (!plan) return;
        m.plan = plan;
      }
      const isNew = !this.#messageIn(from, str(m.id));
      await this.#addMessage(from, m);
      if (isNew) this.#notify(from, str(f.name), isObject(m.gift) ? `A gift for you: ${giftSummary(m).slice(3)}` : m.text);
    } else if (t === 'unfriend') {
      // Their write token for this identity's inboxes goes too
      if (str(f.my_token)) this.#removeToken(f.my_token);
      delete friends[from];
      this.#statuses.delete(from);
      this.#changed();
      await this.#save();
    }
  }
}
