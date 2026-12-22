// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Browser sources in the phone, tablet and TV apps: web pages in the live stream (docs/live-streaming.md). The rules
// of the desktop's gui/src/websources.cpp, SourcePlace.qml and SourcePicture.qml: which addresses count, where a page
// starts and how far it may go, what is kept (`sources/list`, one JSON text, the same as the desktop's) and how a page
// is dragged. The app reads the same text (LiveSources.kt, LiveSources.swift) and runs the pages; their sound is taken
// apart by the core (mobile/core ctlive.h, ct_live_page).

/** Sources: each is a web page that runs. */
export const MOST = 40;
export const PLACES = ['wide', 'upright', 'both', 'screen'];
const WIDE_PAGE = [1920, 1080];
const UPRIGHT_PAGE = [1080, 1920];

/** The stream's pictures, in their own units. */
export const pictureSize = (picture) => (picture === 'upright' ? { w: 1080, h: 1920 } : { w: 1920, h: 1080 });

const clamp = (v, low, high) => Math.min(high, Math.max(low, v));
const finite = (v, other) => (typeof v === 'number' && Number.isFinite(v) ? v : other);
const whole = (v, other) => (typeof v === 'number' && Number.isInteger(v) ? v : other);
const same = (page, size) => page[0] === size[0] && page[1] === size[1];

/** The address as it is opened, or '' when what was typed is not one of a web page. */
export function sourceAddress(typed) {
  let text = String(typed === undefined || typed === null ? '' : typed).trim();
  if (!text || text.length > 4000 || /\s/.test(text)) return '';
  if (!/^[a-zA-Z][a-zA-Z0-9+.-]*:\/\//.test(text)) {
    // "javascript:...", "data:...", "about:blank": no pages to put into a stream
    if (/^[a-zA-Z][a-zA-Z0-9+-]*:(?!\d)/.test(text)) return '';
    // "localhost:5000/x" and "192.168.1.5/x" are at home, everything else on the internet
    const home = /^(localhost|127\.|10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.|[^/:]+\.local\b)/.test(text);
    text = `${home ? 'http://' : 'https://'}${text}`;
  }
  const host = /^https?:\/\/(?:[^/?#@]*@)?(\[[^\]/?#]*\]|[^/?#:@]*)(?=[/?#:]|$)/i.exec(text);
  if (!host || (host[1].toLowerCase() !== 'localhost' && !/[.:]/.test(host[1]))) return '';
  let url = null;
  try {
    url = new URL(text);
  } catch (e) {
    return '';
  }
  // As it was typed: no slash of the browser's own behind the server's name
  return /^https?:\/\/[^/?#]*\//i.test(text) ? url.href : url.href.replace(/^(https?:\/\/[^/?#]*)\//i, '$1');
}

/** Where a page may lie: {x, y, w, h} for the x, y and width wished for. */
export function fitSource(want, page, picture) {
  const p = pictureSize(picture);
  const shape = page[0] / Math.max(1, page[1]);
  const w = clamp(finite(want.w, p.w), 40, p.w * 3);
  const h = w / shape;
  // It may hang over an edge, but a part of it can always be taken hold of
  const keepX = Math.min(60, w);
  const keepY = Math.min(60, h);
  return { x: clamp(finite(want.x, 0), keepX - w, p.w - keepX), y: clamp(finite(want.y, 0), keepY - h, p.h - keepY), w, h };
}

/** Where a page goes first. */
export function startSource(page, picture) {
  const p = pictureSize(picture);
  const shape = page[0] / Math.max(1, page[1]);
  // Made for the whole picture: it covers it. About its shape is enough, an overlay is empty at its edges
  if (page[0] >= p.w * 0.6 && Math.abs(shape - p.w / p.h) < 0.12) return fitSource({ x: 0, y: 0, w: p.w }, page, picture);
  if (picture === 'upright') {
    // Between the faces above and the chat that TikTok lays over it below (uprightlayout.js)
    const w = Math.min(p.w, page[0] * 1.5, 980 * shape);
    return fitSource({ x: (p.w - w) / 2, y: Math.max(150, 1160 - w / shape), w }, page, picture);
  }
  // A wide band along the bottom, or in its corner, at its own size where there is room
  const w = Math.min(p.w - (shape > 3 ? 0 : 80), page[0], 640 * shape);
  return fitSource({ x: w > p.w * 0.9 ? (p.w - w) / 2 : 40, y: p.h - w / shape - (shape > 3 && w > 1900 ? 0 : 40), w }, page, picture);
}

const started = (s) => ({ ...s, wide: startSource(s.page, 'wide'), upright: startSource(s.page, 'upright') });

/** A page of a whole picture's size takes the shape of the one it shows on. */
function suited(s) {
  const alone = s.where === 'upright';
  if ((same(s.page, WIDE_PAGE) && alone) || (same(s.page, UPRIGHT_PAGE) && !alone && !s.overlay)) {
    return started({ ...s, page: (alone ? UPRIGHT_PAGE : WIDE_PAGE).slice() });
  }
  return s;
}

function newId() {
  let id = '';
  while (id.length < 10) id += Math.random().toString(36).slice(2);
  return id.slice(0, 10);
}

/** A page just added, or null when `typed` is no address or there are enough. */
export function newSource(list, typed) {
  const address = sourceAddress(typed);
  if (!address || list.length >= MOST) return null;
  return started({ id: newId(), address, name: '', title: '', on: true, where: 'wide', screen: false, page: WIDE_PAGE.slice(), sound: true, volume: 100,
    scenes: false });
}

/** The source with one of its settings changed; null when that cannot be. */
export function changedSource(s, key, value) {
  switch (key) {
    case 'name':
      return { ...s, name: String(value === undefined || value === null ? '' : value).replace(/\s+/g, ' ').trim().slice(0, 60) };
    case 'address': {
      const address = sourceAddress(value);
      if (!address || s.overlay) return null;
      return address === s.address ? s : { ...s, address, title: '' };
    }
    case 'on':
    case 'screen':
    case 'sound':
    case 'scenes':
      return { ...s, [key]: !!value };
    case 'where':
      return PLACES.includes(value) ? suited({ ...s, where: value }) : null;
    case 'volume':
      return { ...s, volume: clamp(Math.trunc(Number(value)) || 0, 0, 200) };
    case 'width':
    case 'height': {
      const to = clamp(Math.trunc(Number(value)) || 0, 50, 3840);
      const page = key === 'width' ? [to, s.page[1]] : [s.page[0], to];
      return { ...s, page, wide: fitSource(s.wide, page, 'wide'), upright: fitSource(s.upright, page, 'upright') };
    }
    default:
      return null;
  }
}

/** The source at another place of one picture. */
export function placedSource(s, picture, x, y, w) {
  return { ...s, [picture === 'upright' ? 'upright' : 'wide']: fitSource({ x, y, w }, s.page, picture) };
}

/** Changes places with its neighbour; the later one lies on top. */
export function movedSources(list, id, by) {
  const at = list.findIndex((s) => s.id === id);
  const to = at + (by > 0 ? 1 : -1);
  if (at < 0 || !by || to < 0 || to >= list.length) return list;
  const next = list.slice();
  [next[at], next[to]] = [next[to], next[at]];
  return next;
}

/** What a page calls itself, as it may be kept: '' for nothing. While it loads, a web engine calls a page by its address. */
export function titleOf(s, title) {
  const name = String(title === undefined || title === null ? '' : title).replace(/\s+/g, ' ').trim().slice(0, 60);
  return !name || name.includes('://') || name.includes('/') || String(s.address || '').includes(name) ? '' : name;
}

/** What it is called: never the address itself, which can hold a secret. */
export function sourceName(s) {
  if (s.name || s.title) return s.name || s.title;
  try {
    return new URL(s.address).hostname;
  } catch (e) {
    return s.overlay || '';
  }
}

/** Only on the streamer's own screen, whose places are those of the wide picture. */
export const onlyMine = (s, picture) => picture === 'wide' && (s.where === 'screen' || (s.screen && s.where === 'upright'));
/** In the picture that goes out. */
export const showsOn = (s, picture) => s.on && (s.where === 'both' || s.where === picture);
/** Has a place on that picture in the settings. */
export const placedOn = (s, picture) => showsOn(s, picture) || (s.on && onlyMine(s, picture));

// ------------------------------------------------------------------ kept

const rectOf = (v) => {
  if (!Array.isArray(v) || v.length !== 4) return null;
  const [x, y, w, h] = v.map((n) => finite(n, 0));
  return w > 0 && h > 0 ? { x, y, w } : null;
};
const toRect = (r) => [r.x, r.y, r.w, r.h].map((n) => Math.round(n));

/** The sources kept in `sources/list`: whatever is wrong in it is left out or put right. */
export function readSources(text) {
  let all = null;
  try {
    all = JSON.parse(text || '[]');
  } catch (e) {
    return [];
  }
  const list = [];
  for (const o of Array.isArray(all) ? all : []) {
    if (!o || typeof o !== 'object' || typeof o.id !== 'string' || !o.id || list.length >= MOST || list.some((s) => s.id === o.id)) continue;
    const overlay = typeof o.overlay === 'string' ? o.overlay : '';
    const address = overlay ? '' : sourceAddress(typeof o.address === 'string' ? o.address : '');
    if (!overlay && !address) continue;
    const page = Array.isArray(o.page) && o.page.length === 2 ? o.page.map((n) => clamp(whole(n, 0), 50, 3840)) : WIDE_PAGE.slice();
    const wide = rectOf(o.wide);
    const upright = rectOf(o.upright);
    const s = { id: o.id, address, name: typeof o.name === 'string' ? o.name : '', title: typeof o.title === 'string' ? o.title : '',
      on: o.on === undefined || typeof o.on !== 'boolean' ? true : o.on, where: PLACES.includes(o.where) ? o.where : 'wide', screen: o.screen === true, page,
      wide: wide ? fitSource(wide, page, 'wide') : startSource(page, 'wide'),
      upright: upright ? fitSource(upright, page, 'upright') : startSource(page, 'upright'),
      sound: typeof o.sound === 'boolean' ? o.sound : true, volume: clamp(whole(o.volume, 100), 0, 200), scenes: o.scenes === true };
    if (overlay) {
      // TikNova's, on the computer it runs on: not run here, but not lost either
      s.overlay = overlay;
      if (o.options && typeof o.options === 'object') s.options = o.options;
    }
    list.push(s);
  }
  return list;
}

/** As the desktop writes them. */
export function writeSources(list) {
  return JSON.stringify(list.map((s) => {
    const o = { id: s.id, on: s.on, where: s.where, page: s.page, wide: toRect(s.wide), upright: toRect(s.upright), sound: s.sound, volume: s.volume };
    if (s.overlay) {
      o.overlay = s.overlay;
      if (s.options) o.options = s.options;
    } else {
      o.address = s.address;
    }
    if (s.name) o.name = s.name;
    if (s.title) o.title = s.title;
    if (s.screen) o.screen = true;
    if (s.scenes) o.scenes = true;
    return o;
  }));
}

// ------------------------------------------------------------------ its place, without dragging (SourcePlace.qml)

/** What the list of places says, in its order. */
export const SPOTS = ['Where you put it', 'Whole picture', 'Top left', 'Top', 'Top right', 'Left', 'Middle', 'Right', 'Bottom left', 'Bottom',
  'Bottom right'];

function spotAt(i, picture, w, h) {
  const up = picture === 'upright';
  const p = pictureSize(picture);
  // The upright picture's top and lower part have the app's own things over them (uprightlayout.js)
  const [upper, lower, side] = up ? [150, 1160, 24] : [40, 1040, 40];
  const col = i % 3;
  const line = Math.floor(i / 3);
  return { x: col === 0 ? side : col === 1 ? (p.w - w) / 2 : p.w - side - w, y: line === 0 ? upper : line === 1 ? (upper + lower - h) / 2 : lower - h };
}

/** Which of SPOTS a page is on, 0 for none of them. */
export function spotOf(at, picture) {
  const p = pictureSize(picture);
  const near = (a, b) => Math.abs(a - b) < 2;
  if (near(at.w, p.w) && near(at.x, 0) && near(at.y, (p.h - at.h) / 2)) return 1;
  for (let i = 0; i < 9; i++) {
    const s = spotAt(i, picture, at.w, at.h);
    if (near(s.x, at.x) && near(s.y, at.y)) return i + 2;
  }
  return 0;
}

/** Where choosing one of SPOTS puts it: {x, y, w}, or null for the first. */
export function onSpot(at, picture, index) {
  const p = pictureSize(picture);
  if (index === 1) return { x: 0, y: (p.h - (p.w * at.h) / at.w) / 2, w: p.w };
  if (index < 2 || index >= SPOTS.length) return null;
  // A page as large as the picture has no corners to go to: smaller first
  const w = at.w > p.w * 0.8 ? p.w * 0.4 : at.w;
  return { ...spotAt(index - 2, picture, w, (w * at.h) / at.w), w };
}

/** Another size, in hundredths of the picture's width: its middle stays where it is. */
export function sizedTo(at, picture, percent) {
  const w = (percent / 100) * pictureSize(picture).w;
  const h = (w * at.h) / at.w;
  return { x: at.x + (at.w - w) / 2, y: at.y + (at.h - h) / 2, w };
}

// ------------------------------------------------------------------ its place, by hand (SourcePicture.qml)

/** The pages under a point of the picture, the smallest first: one that covers all does not hide the others. */
export function sourcesUnder(list, picture, x, y) {
  return list.filter((s) => {
    const at = s[picture];
    return placedOn(s, picture) && x >= at.x && x <= at.x + at.w && y >= at.y && y <= at.y + at.h;
  }).sort((a, b) => a[picture].w * a[picture].h - b[picture].w * b[picture].h);
}

/** Dragged by (dx, dy): {x, y, w, guideX, guideY}, held to the picture's edges and middle within `near`; a guide is -1 for none. */
export function draggedBy(from, picture, dx, dy, near) {
  const p = pictureSize(picture);
  const out = { x: from.x + dx, y: from.y + dy, w: from.w, guideX: -1, guideY: -1 };
  for (const [to, line] of [[0, 0], [(p.w - from.w) / 2, p.w / 2], [p.w - from.w, p.w - 1]]) {
    if (Math.abs(out.x - to) < near) {
      out.x = to;
      out.guideX = line;
      break;
    }
  }
  for (const [to, line] of [[0, 0], [(p.h - from.h) / 2, p.h / 2], [p.h - from.h, p.h - 1]]) {
    if (Math.abs(out.y - to) < near) {
      out.y = to;
      out.guideY = line;
      break;
    }
  }
  return out;
}

/** Pulled at a corner (0 to 3: upper left, upper right, lower left, lower right) by (dx, dy): the opposite one stays. */
export function pulledBy(from, page, picture, corner, dx, dy, near) {
  const p = pictureSize(picture);
  const shape = page[0] / Math.max(1, page[1]);
  const right = corner % 2 === 1;
  const low = corner > 1;
  const byX = from.w + (right ? dx : -dx);
  const byY = (from.h + (low ? dy : -dy)) * shape;
  let w = Math.max(40, Math.abs(byX - from.w) > Math.abs(byY - from.w) ? byX : byY);
  let guideX = -1;
  // To the picture's edge, if it is almost there
  const edge = right ? p.w - from.x : from.x + from.w;
  if (Math.abs(w - edge) < near) {
    w = edge;
    guideX = right ? p.w - 1 : 0;
  }
  return { x: right ? from.x : from.x + from.w - w, y: low ? from.y : from.y + from.h - w / shape, w, guideX, guideY: -1 };
}

// ------------------------------------------------------------------ in words (SourceCard.qml)

/** The line under a page's name: {text, tone: ''|'good'|'wait'}. `now`: what the app says of it, {state, note}. */
export function stateLine(s, now) {
  const state = (now && now.state) || '';
  if (!s.on) return { text: 'Off', tone: '' };
  if (state === 'failed') {
    return { text: now.note ? `Does not load (${now.note}). It tries again by itself` : 'Does not load. It tries again by itself', tone: 'wait' };
  }
  if (state === 'loading') return { text: 'Loading…', tone: '' };
  if (s.where === 'screen') return { text: 'Only on your own screen', tone: 'good' };
  const on = s.where === 'both' ? 'Shows on both pictures' : s.where === 'upright' ? 'Shows on the upright picture' : 'Shows on the wide picture';
  return { text: s.screen ? `${on}, and on your own screen` : on, tone: 'good' };
}
