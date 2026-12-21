// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' looks in the phone, tablet and TV apps, as the desktop app knows them: an
// installed look as the scenes and alerts use it (gui/src/scenepacks.cpp Look()), which looks may be
// used (scenepacks::FromMembership, Usable), and the look of the week (gui/src/weeklylook.cpp,
// gui/src/livescenes.cpp storeLooks, nextLook, UsesScenes, AfterStore): what the project's list
// says, what is new, the days left, the hint, the tease. The app keeps the looks' files and checks
// the packs (mobile/core ctlooks.h); the pages decide here. No DOM.

import { ALERT_KINDS, ALERT_SOUNDS, DEFAULT_COLORS, ROLES, isColor, resolvedAlertStyle, typefaceStyle } from './looks.js';
import { parseSets } from '../skinsets.js';

export { parseSets, withSet } from '../skinsets.js';

/** Where the project's looks are (server/looks/psrpt_looks.php): built in, never a setting. */
export const LOOKS_URL = 'https://gamernova.net/api/psrpt_looks.php';
export const KOFI_SHOP = 'https://ko-fi.com/crypto90/shop';
/** The looks a code from Ko-fi covers, as the Controller skins page (looks.html) redeems them (localStorage). */
export const REDEEMED_KEY = 'ct.looks.redeemed';
export const KOFI_POSTS = 'https://ko-fi.com/crypto90/posts';
/** A look is new for this many days from its day (weeklylook::kNewDays). */
export const NEW_DAYS = 7;
export const MAX_HINT = 80;
export const TEASE_WIDTH = 12;
export const TEASE_HEIGHT = 7;
export const MAX_TEASE_BYTES = 2048;
/** From this moment the looks of the project need their proof or a supporter key (supporter::ProofsNeeded). */
export const PROOFS_NEEDED_FROM = 1803859200;

const isObject = (v) => !!v && typeof v === 'object' && !Array.isArray(v);
const obj = (v) => (isObject(v) ? v : {});
const list = (v) => (Array.isArray(v) ? v.filter((x) => typeof x === 'string') : []);
const SCENES = ['starting', 'brb', 'ending'];

/** Which part of a look's wide picture stands in an upright one ({x: 0..1, top}), or null (scenepacks::UprightSpot). */
export function uprightSpot(v) {
  const x = obj(v).x;
  return typeof x === 'number' && Number.isFinite(x) ? { x: Math.min(1, Math.max(0, x)), top: obj(v).top === true } : null;
}

// ------------------------------------------------------------------ an installed look

/**
 * An installed look as the pages use it, from the meta the app lists (ctlooks.h
 * ct_looks_installed(): {id, name, author, version, description, colors, alerts, typeface,
 * licensee, licence, files: {name: {size, w, h}}}), or null. File names stay names: the pages ask
 * for /look/<id>/<name>, /scene/look/background/<id>/<name> and "look:<id>/<name>".
 */
export function installedLook(meta) {
  if (!isObject(meta) || typeof meta.id !== 'string' || !/^[a-z0-9][a-z0-9-]{0,39}$/.test(meta.id)) return null;
  const files = obj(meta.files);
  const has = (name) => isObject(files[name]);
  const first = (names) => names.find(has) || '';
  const colors = Object.assign({}, DEFAULT_COLORS);
  for (const [k, v] of Object.entries(obj(meta.colors))) if (ROLES.includes(k) && isColor(v)) colors[k] = v.toLowerCase();
  const music = {};
  for (const s of SCENES) {
    const f = first([`music-${s}.ogg`, `music-${s}.flac`, `music-${s}.mp3`]);
    if (f) music[s] = f;
  }
  const alertSounds = {};
  for (const s of ALERT_SOUNDS) {
    const f = first([`alert-${s}.ogg`, `alert-${s}.flac`, `alert-${s}.mp3`]);
    if (f) alertSounds[s] = f;
  }
  // The alerts' skin: its files where they are, and the size of the pictures that need it
  const skinFiles = {};
  if (has('skin-frame.png')) skinFiles.frame = 'skin-frame.png';
  if (has('skin-medal.png')) skinFiles.medal = 'skin-medal.png';
  const texture = first(['skin-texture.jpg', 'skin-texture.png']);
  if (texture) {
    skinFiles.texture = texture;
    skinFiles.textureSize = [Number(files[texture].w) | 0, Number(files[texture].h) | 0];
  }
  const font = has('skin-font-licence.txt') ? first(['skin-font.otf', 'skin-font.ttf']) : '';
  if (font) skinFiles.font = font;
  const icons = {};
  for (const kind of ALERT_KINDS) if (has(`skin-icon-${kind}.png`)) icons[kind] = `skin-icon-${kind}.png`;
  skinFiles.icons = icons;
  const decor = {};
  for (let i = 1; i <= 8; i++) {
    const f = files[`skin-decor-${i}.png`];
    if (isObject(f) && Number(f.w) > 0 && Number(f.h) > 0) decor[`skin-decor-${i}`] = { path: `skin-decor-${i}.png`, w: Number(f.w), h: Number(f.h) };
  }
  skinFiles.decor = decor;
  const text = (v) => (typeof v === 'string' ? v : '');
  const preview = first(['preview.jpg', 'preview.png', 'background.jpg', 'background.png']);
  const look = {
    id: meta.id,
    name: text(meta.name),
    author: text(meta.author),
    version: text(meta.version),
    description: text(meta.description),
    colors,
    background: first(['background.jpg', 'background.png']),
    preview,
    previewUrl: preview ? `/look/${meta.id}/${preview}` : '',
    music,
    alerts: obj(meta.alerts),
    alertSounds,
    typeface: typefaceStyle(meta.typeface),
    upright: uprightSpot(meta.upright),
    licensee: /^(o-)?[0-9a-f]{16}$/.test(text(meta.licensee)) ? meta.licensee : '',
    skinFiles,
    font,
  };
  look.alertStyle = resolvedAlertStyle(look);
  return look;
}

/** Every installed look ({id: meta} as the app keeps it under scenes/installed_looks), by id. */
export function installedLooks(all) {
  const out = {};
  for (const [id, meta] of Object.entries(obj(all))) {
    const look = installedLook(meta);
    if (look && look.id === id) out[id] = look;
  }
  return out;
}

/** The installed looks as Settings › Stream scenes › Look lists them: by name. */
export function installedList(all) {
  return Object.values(installedLooks(all)).sort((a, b) => a.name.localeCompare(b.name) || a.id.localeCompare(b.id));
}

// ------------------------------------------------------------------ a membership's looks

/** Handed to a supporter key's id (not "o-…", bought; not none, a file) and not covered by a code redeemed here. */
export function fromMembership(look, redeemed) {
  const id = look && typeof look.id === 'string' ? look.id : '';
  return !!id && /^[0-9a-f]{16}$/.test(String(look.licensee || '')) && !list(redeemed).includes(id);
}

/**
 * Whether a look may be used here (scenepacks::Usable): a membership's only with a valid supporter
 * key, or once its ownership proof is here; from PROOFS_NEEDED_FROM every look of the project needs one of them.
 */
export function usable(look, redeemed, supporter, proven, proofsNeeded) {
  if (supporter) return true;
  const id = look && typeof look.id === 'string' ? look.id : '';
  if (!id || !String(look.licensee || '') || list(proven).includes(id)) return true;
  return !proofsNeeded && !fromMembership(look, redeemed);
}

/** What the app tells the pages about the membership: {redeemed, supporter, proven, proofsNeeded}. */
export function membership(values, extraRedeemed = []) {
  const redeemed = [...new Set([...list(values('looks/redeemed')), ...list(extraRedeemed)])];
  return { redeemed, supporter: !!values('live/supporter'), proven: list(values('looks/proven')), proofsNeeded: !!values('looks/proofs_needed') };
}

/**
 * The look the scenes and alerts use (LiveScenes::look): the chosen one while it is installed and
 * may be used, else null (the app's own); `locked` names the chosen one that may not be used now.
 */
export function chosenLook(values, extraRedeemed = []) {
  const id = String(values('scenes/look') || '');
  const meta = id ? obj(values('scenes/installed_looks'))[id] : null;
  const look = meta ? installedLook(meta) : null;
  if (!look || look.id !== id) return { look: null, locked: null };
  const m = membership(values, extraRedeemed);
  if (!usable(look, m.redeemed, m.supporter, m.proven, m.proofsNeeded)) return { look: null, locked: { id: look.id, name: look.name } };
  return { look, locked: null };
}

// ------------------------------------------------------------------ days

/** "YYYY-MM-DD" when it is a day, else "" (weeklylook::Day). */
export function day(text) {
  if (typeof text !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(text)) return '';
  const [y, m, d] = text.split('-').map(Number);
  const t = new Date(Date.UTC(y, m - 1, d));
  return t.getUTCFullYear() === y && t.getUTCMonth() === m - 1 && t.getUTCDate() === d ? text : '';
}

const pad2 = (n) => String(n).padStart(2, '0');
const utcDay = (t) => `${t.getUTCFullYear()}-${pad2(t.getUTCMonth() + 1)}-${pad2(t.getUTCDate())}`;
const dayMs = (text) => {
  const [y, m, d] = text.split('-').map(Number);
  return Date.UTC(y, m - 1, d);
};

/** Today by UTC, as the server counts the looks' days. */
export function todayUtc(now = new Date()) {
  return utcDay(now);
}

/** Days from `a` to `b` ("YYYY-MM-DD"). */
export function daysBetween(a, b) {
  return Math.round((dayMs(b) - dayMs(a)) / 86400000);
}

/** New for a week from its day (weeklylook::IsNew). */
export function isNew(from, today) {
  const f = day(from);
  const t = day(today);
  return !!f && !!t && f <= t && daysBetween(f, t) < NEW_DAYS;
}

/** Newest first by day; those without a day last, in their order (weeklylook::SortNewestFirst). */
export function sortNewestFirst(looks) {
  return looks.map((l, i) => [l, i]).sort((a, b) => {
    const x = day(a[0].from);
    const y = day(b[0].from);
    if (x !== y) return !x ? 1 : !y ? -1 : (x < y ? 1 : -1);
    return a[1] - b[1];
  }).map((p) => p[0]);
}

/**
 * Until 00:00 UTC of `from`, in calendar days where it is read (weeklylook::Until): null once it
 * is out, else {days, when: "today" | "tomorrow" | "days"}.
 */
export function until(from, now = new Date()) {
  const f = day(from);
  if (!f) return null;
  const release = new Date(dayMs(f));
  if (now.getTime() >= release.getTime()) return null;
  const local = (t) => Date.UTC(t.getFullYear(), t.getMonth(), t.getDate());
  const days = Math.max(0, Math.round((local(release) - local(now)) / 86400000));
  return { days, when: days === 0 ? 'today' : days === 1 ? 'tomorrow' : 'days' };
}

/** "today", "tomorrow" or "in 5 days" (LiveScenes::nextLook). */
export function whenText(c) {
  return !c ? '' : c.when === 'today' ? 'today' : c.when === 'tomorrow' ? 'tomorrow' : `in ${c.days} days`;
}

/** The territory of the system's language: the days are English, written as people there write them (weeklylook::Locale). */
export function region(language = typeof navigator !== 'undefined' ? navigator.language : '') {
  try {
    const r = new Intl.Locale(language || 'en-US').maximize().region;
    if (r && /^[A-Z]{2}$/.test(r)) return r;
  } catch (e) {
    // an unknown tag: as in the United States
  }
  return 'US';
}

function format(text, r, options) {
  const f = day(text);
  if (!f) return null;
  let fmt;
  try {
    fmt = new Intl.DateTimeFormat(`en-${r || 'US'}`, Object.assign({ timeZone: 'UTC' }, options));
  } catch (e) {
    fmt = new Intl.DateTimeFormat('en-US', Object.assign({ timeZone: 'UTC' }, options));
  }
  return fmt.formatToParts(new Date(dayMs(f)));
}

const part = (parts, type) => ((parts || []).find((p) => p.type === type) || {}).value || '';
// Qt's English short months: "Sep", never "Sept"
const shortMonth = (m) => (m === 'Sept' ? 'Sep' : m.replace(/\.$/, ''));

/** "7 Dec" or "Dec 7", as people in that territory write it (weeklylook::ShortDay). */
export function shortDay(text, r = region()) {
  const parts = format(text, r, { day: 'numeric', month: 'short' });
  if (!parts) return '';
  const d = part(parts, 'day');
  const m = shortMonth(part(parts, 'month'));
  const dayFirst = parts.findIndex((p) => p.type === 'day') < parts.findIndex((p) => p.type === 'month');
  return dayFirst ? `${d} ${m}` : `${m} ${d}`;
}

/** "Friday, 11 December" or "Friday, December 11" (weeklylook::LongDay). */
export function longDay(text, r = region()) {
  const parts = format(text, r, { day: 'numeric', month: 'long' });
  if (!parts) return '';
  const d = part(parts, 'day');
  const m = part(parts, 'month');
  const dayFirst = parts.findIndex((p) => p.type === 'day') < parts.findIndex((p) => p.type === 'month');
  return `${weekday(text)}, ${dayFirst ? `${d} ${m}` : `${m} ${d}`}`;
}

/** "Friday" (QLocale::dayName). */
export function weekday(text) {
  const parts = format(text, 'US', { weekday: 'long' });
  return parts ? part(parts, 'weekday') : '';
}

/** The hint as one line, at most MAX_HINT characters with "…" (weeklylook::Hint). */
export function hint(text) {
  const line = String(typeof text === 'string' ? text : '').replace(/[\p{Cc}\u2028\u2029]/gu, ' ').replace(/\s+/g, ' ').trim();
  const chars = [...line];
  if (chars.length <= MAX_HINT) return line;
  return `${chars.slice(0, MAX_HINT - 1).join('').trim()}…`;
}

function bytesOf(base64) {
  if (typeof atob === 'function') {
    const text = atob(base64);
    const out = new Uint8Array(text.length);
    for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
    return out;
  }
  return new Uint8Array(Buffer.from(base64, 'base64'));
}

/**
 * A tease as the server sends it (base64 PNG, at most 12 x 7 and 2048 bytes; weeklylook::Tease):
 * a data: address of it, or "" for none or anything else. The cards draw it large and blurred.
 */
export function tease(value) {
  if (typeof value !== 'string' || !value || value.length > 4 * MAX_TEASE_BYTES) return '';
  if (!/^[A-Za-z0-9+/]*={0,2}$/.test(value) || value.length % 4 !== 0) return '';
  let b;
  try {
    b = bytesOf(value);
  } catch (e) {
    return '';
  }
  const sig = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
  if (b.length < 33 || b.length > MAX_TEASE_BYTES || sig.some((v, i) => b[i] !== v)) return '';
  if (String.fromCharCode(b[12], b[13], b[14], b[15]) !== 'IHDR') return '';
  const w = (b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19]) >>> 0;
  const h = (b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23]) >>> 0;
  if (w < 1 || h < 1 || w > TEASE_WIDTH || h > TEASE_HEIGHT) return '';
  return `data:image/png;base64,${value}`;
}

// ------------------------------------------------------------------ the project's list

/**
 * The looks server's list ({looks, next, skins}) as the desktop reads it (weeklylook::Parse and
 * LiveSkins): the released looks newest first; the next one by its day, hint and teases alone,
 * only while its day is still to come; the skins with their looks' names and Ko-fi items, and a
 * matching skin with its set's (parseSets).
 */
export function parseList(answer, today = todayUtc()) {
  const a = obj(answer);
  const kofiOf = (v) => {
    const k = String(obj(v).kofi || '').toLowerCase();
    return /^[a-z0-9]{1,40}$/.test(k) ? k : '';
  };
  const looks = [];
  const byId = {};
  for (const v of Array.isArray(a.looks) ? a.looks : []) {
    const l = obj(v);
    const id = typeof l.id === 'string' ? l.id : '';
    if (!/^[a-z0-9][a-z0-9-]{0,39}$/.test(id)) continue;
    byId[id] = l;
    const accent = obj(l.colors).accent;
    looks.push({
      id,
      name: String(typeof l.name === 'string' ? l.name : '').slice(0, 60),
      version: Number.isInteger(l.version) ? l.version : 1,
      size: typeof l.size === 'number' ? l.size : 0,
      preview: l.preview === true,
      kofi: /^[a-z0-9]{1,40}$/.test(String(l.kofi || '')) ? l.kofi : '',
      from: day(l.from) ? l.from : '',
      accent: isColor(accent) ? accent.toLowerCase() : '',
      // Earned with friends, never sold (Kindred): no Ko-fi, no supporter key, no weekly notice
      earned: l.earned === true,
      // The skin it was made for, where that skin is not its own (a skin out before it, a matching one)
      skin: typeof l.skin === 'string' && /^[a-z0-9][a-z0-9-]{0,39}$/.test(l.skin) ? l.skin : '',
      // A piece of its music to listen to (New this week's speaker, the shop's Listen)
      music: l.preview === true && Array.isArray(l.shows) && l.shows.includes('music'),
      upright: uprightSpot(l.upright),
    });
  }
  const out = { looks: sortNewestFirst(looks), next: null, skins: [] };
  const n = obj(a.next);
  const from = day(n.from);
  const h = hint(n.hint);
  if (from && from > day(today) && h) {
    out.next = { from, hint: h, tease: tease(n.tease), skinTease: tease(obj(n.skin).tease) };
  }
  const sets = parseSets(a);
  for (const v of Array.isArray(a.skins) ? a.skins : []) {
    const s = obj(v);
    const id = typeof s.id === 'string' ? s.id : '';
    if (!/^[a-z0-9][a-z0-9-]{0,39}$/.test(id)) continue;
    const look = typeof s.look === 'string' ? s.look : '';
    out.skins.push(Object.assign({ id, name: String(typeof s.name === 'string' ? s.name : id).slice(0, 60), family: String(s.family || ''), look,
      version: Math.max(1, Number.isInteger(s.version) ? s.version : 1), kofi: kofiOf(s), lookKofi: kofiOf(byId[look]),
      lookName: String(obj(byId[look]).name || '').slice(0, 60) }, typeof s.set === 'string' && sets[s.set] ? sets[s.set] : {}));
  }
  return out;
}

/** The version of an installed look as a number, at least 1 (QString::toInt, as the desktop compares them). */
export function versionNumber(v) {
  const s = String(v == null ? '' : v).trim();
  return Math.max(1, /^[+-]?\d+$/.test(s) ? parseInt(s, 10) : 0);
}

/**
 * The project's looks as Settings › Stream scenes › Look shows them (LiveScenes::storeLooks): with
 * installed, update, busy, owned, locked, shopUrl, previewUrl, day, isNew, tried, ribbon, byItself
 * and accent. `ctx`: {installed: [installedLook], redeemed, supporter, proven, proofsNeeded, tried,
 * byThemselves, busy: Set, today, region}.
 */
export function storeLooks(looks, ctx) {
  const c = ctx || {};
  const installed = new Map();
  const accents = new Map();
  const locked = new Set();
  for (const l of c.installed || []) {
    installed.set(l.id, versionNumber(l.version));
    accents.set(l.id, (l.colors || {}).accent || '');
    if (!usable(l, c.redeemed, c.supporter, c.proven, c.proofsNeeded)) locked.add(l.id);
  }
  const redeemed = list(c.redeemed);
  const tried = list(c.tried);
  const noticed = list(c.noticed);
  const byThemselves = list(c.byThemselves);
  const busy = c.busy || new Set();
  const today = c.today || todayUtc();
  return (looks || []).map((l) => {
    const m = Object.assign({}, l);
    const id = m.id;
    const version = Math.max(1, Number(m.version) || 1);
    m.installed = installed.has(id);
    m.update = installed.has(id) && installed.get(id) < version;
    m.busy = busy.has(id);
    m.owned = redeemed.includes(id);
    m.locked = locked.has(id) && !redeemed.includes(id);
    m.shopUrl = m.kofi ? `https://ko-fi.com/s/${m.kofi}` : KOFI_SHOP;
    // The server's picture, through the app (the pages load nothing from elsewhere): LookStore.preview()
    m.previewUrl = m.preview ? `/look/-preview/${encodeURIComponent(id)}?v=${version}` : '';
    const fresh = isNew(m.from, today);
    m.day = day(m.from) ? shortDay(m.from, c.region) : '';
    m.isNew = fresh;
    m.tried = tried.includes(id);
    m.noticed = noticed.includes(id);
    m.ribbon = fresh && (!installed.has(id) || !tried.includes(id));
    m.byItself = installed.has(id) && byThemselves.includes(id);
    if (!m.accent) m.accent = accents.get(id) || '';
    return m;
  });
}

/** Next week's look while its day is to come (LiveScenes::nextLook): with day, date, weekday, days and when; else null. */
export function nextLook(next, now = new Date(), r = region()) {
  if (!next || !day(next.from) || day(next.from) <= todayUtc(now)) return null;
  const left = until(next.from, now) || { days: 0, when: 'today' };
  return Object.assign({}, next, { day: shortDay(next.from, r), date: longDay(next.from, r), weekday: weekday(next.from),
    days: left.days, when: whenText(left) });
}

/** The first new look of the list neither noticed nor tried (weeklylook::NoticeFor), or "". */
export function noticeFor(looks, today, noticed, tried) {
  for (const l of looks || []) {
    if (!l.earned && isNew(l.from, today) && !list(noticed).includes(l.id) && !list(tried).includes(l.id)) return l.id;
  }
  return '';
}

/** What a supporter's looks install by themselves (weeklylook::ToInstall): the new ones never here, then updates. */
export function toInstall(store, today, came) {
  const fresh = [];
  const updates = [];
  for (const l of store || []) {
    if (l.installed) {
      if (l.update) updates.push(l.id);
    } else if (!l.earned && isNew(l.from, today) && !list(came).includes(l.id)) {
      fresh.push(l.id);
    }
  }
  return fresh.concat(updates);
}

/** Whether the player uses stream scenes (LiveScenes::UsesScenes): a look chosen, tried or here, a stream key, Twitch. */
export function usesScenes(values) {
  return !!values('scenes/look') || list(values('looks/tried')).length > 0 || Object.keys(obj(values('scenes/installed_looks'))).length > 0
    || !!values('live/stream-key-twitch_saved') || !!values('live/stream-key-custom_saved')
    || !!values('live/live-stream-key-twitch_saved') || !!values('live/live-stream-key-custom_saved') || !!values('twitch/login');
}

/** Whether the project's list is fetched without the page (LiveScenes::WeeklyWanted). */
export function weeklyWanted(values) {
  return !!values('looks/tell_me') || (!!values('live/supporter') && autoInstall(values)) || usesScenes(values);
}

/** A supporter's new looks install by themselves: on unless switched off. */
export function autoInstall(values) {
  return values('looks/auto_install') !== false;
}

/** An id added to one of the remembered lists (LiveScenes::Remember): only the last 200. */
export function remember(ids, id) {
  const out = list(ids);
  if (!id || out.includes(id)) return out;
  out.push(id);
  while (out.length > 200) out.shift();
  return out;
}

/**
 * A look's controller skin: its own (family "look", look = its id), or the one it was made for (the list's "skin":
 * a skin out before it, or a matching one); null without.
 */
export function skinOfLook(skins, looks, id) {
  const list = Array.isArray(skins) ? skins : [];
  const own = list.find((k) => k && k.family === 'look' && k.look === id);
  if (own) return own;
  const l = (Array.isArray(looks) ? looks : []).find((x) => x && x.id === id);
  return l && l.skin ? list.find((k) => k && k.id === l.skin) || null : null;
}
