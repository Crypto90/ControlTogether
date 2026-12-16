// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The premium entrances' drawings and sounds (docs/entrances.md): one signed file an entrance, from the
// looks server (server/looks/README.md "Entrances"), checked like an emote pack (coplay/emotepack.h:
// "PSEN", the format, an Ed25519 signature with the project's content key, then the JSON as Qt's
// qCompress writes it). The free entrance (Pop in) is the page's own (img/entrances/hello,
// sounds/entrances/hello.mp3).
//
// An entrance is fetched the first time somebody arrives with it (or it is chosen) and kept for the
// visit as blob URLs and decoded pictures for the canvas (entrances.js). The phone and TV apps check
// files natively and hand them over checked (ctHud.entrance): setEntranceSource().

import { addEntranceData, entranceData } from './entrancemotion.js';
import { DEFAULT_LOOKS_URL } from './servers.js';
import { SKIN_PUBLIC_KEY } from './skinrender.js';

const HEADER = 4 + 1 + 64;
const MAX_FILE = 512 * 1024;
const MAX_BODY = 2 * 1024 * 1024;
const ID = /^[a-z0-9-]{1,32}$/;

/** id -> {version, art: Map(piece -> url), sound: url} */
const entrances = new Map();
/** id -> the family name of a look's typeface, once the browser has it (entranceFont) */
const fonts = new Map();
/** id -> true while it is being fetched, false once it could not be */
const asked = new Map();
/** url -> HTMLImageElement, decoded once for the canvas */
const images = new Map();
const listeners = new Set();
let looksUrl = DEFAULT_LOOKS_URL;
let listing = null;
let source = null;
let artBase = '';

function fromB64u(text) {
  const b = atob(String(text).replace(/-/g, '+').replace(/_/g, '/'));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

function fromB64(text) {
  const b = atob(String(text));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

/** What a drawing may be: the emote packs' SVG (as promo/entrances/make-entrances.cjs checks it). */
function svgProblem(svg) {
  if (typeof svg !== 'string' || !/^<svg[\s>]/.test(svg) || svg.length > 96 * 1024) return true;
  if (/<(script|foreignObject|image|filter|mask|text|style|a)[\s>/]/i.test(svg)) return true;
  return /clip-path|\son\w+\s*=|javascript:|href="(?!#)/i.test(svg);
}

/** The JSON of an entrance, checked: {entrance} or {error}. */
function checkEntrance(json) {
  if (!json || json.format !== 1 || typeof json.id !== 'string' || !ID.test(json.id) || json.id === 'hello') return { error: 'this is not an entrance' };
  if (!Number.isInteger(json.version) || json.version < 1 || !json.art || typeof json.art !== 'object' || typeof json.sound !== 'string') return { error: 'this entrance is damaged' };
  const pieces = Object.keys(json.art);
  if (!pieces.length || pieces.length > 24 || !json.art.plate) return { error: 'this entrance is damaged' };
  for (const piece of pieces) {
    if (!ID.test(piece) || svgProblem(json.art[piece])) return { error: 'this entrance is damaged' };
  }
  // Every entrance but Pop in comes as data (entrancemotion.js entranceData: its style and colours, or its motion
  // recorded; its words and a look's typeface): all of it, or it is damaged
  if (asData(json) && !entranceData(json)) return { error: 'this entrance is damaged' };
  if (json.font !== undefined && (typeof json.font !== 'string' || json.font.length > 400 * 1024)) return { error: 'this entrance is damaged' };
  return { entrance: json };
}

/** Whether an entrance's file says how it moves (a style, or its motion recorded). */
function asData(json) {
  return json.style !== undefined || json.timeline !== undefined;
}

function header(bytes) {
  return bytes instanceof Uint8Array && bytes.length >= HEADER + 6 && bytes.length <= MAX_FILE
    && String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) === 'PSEN' && bytes[4] === 1;
}

/**
 * An entrance file's contents, without checking its signature: only for a file checked already (the
 * phone and TV apps check natively, for web views that cannot check Ed25519).
 * @param {Uint8Array} bytes
 */
export async function readEntranceBody(bytes) {
  if (!header(bytes)) return { error: 'this is not an entrance' };
  const body = bytes.subarray(HEADER);
  const length = ((body[0] << 24) >>> 0) + (body[1] << 16) + (body[2] << 8) + body[3];
  if (!length || length > MAX_BODY) return { error: 'this is not an entrance' };
  let json;
  try {
    const stream = new Blob([body.subarray(4)]).stream().pipeThrough(new DecompressionStream('deflate'));
    const out = new Uint8Array(await new Response(stream).arrayBuffer());
    if (out.length !== length) return { error: 'this entrance is damaged' };
    json = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(out));
  } catch (e) {
    return { error: 'this entrance is damaged' };
  }
  return checkEntrance(json);
}

/**
 * An entrance file read: {entrance} if it is the project's and an entrance, {error} otherwise.
 * @param {Uint8Array} bytes
 * @param {string} [publicKey] base64url; the project's content key by default
 */
export async function readEntranceFile(bytes, publicKey = SKIN_PUBLIC_KEY) {
  if (!publicKey) return { error: 'this page knows no entrances' };
  if (!header(bytes)) return { error: 'this is not an entrance' };
  let key;
  try {
    key = await crypto.subtle.importKey('raw', fromB64u(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    return { error: 'this browser cannot check entrances' };
  }
  const message = new Uint8Array(bytes.length - 64);
  message.set(bytes.subarray(0, 5), 0);
  message.set(bytes.subarray(HEADER), 5);
  let good = false;
  try {
    good = await crypto.subtle.verify({ name: 'Ed25519' }, key, bytes.subarray(5, HEADER), message);
  } catch (e) {
    good = false;
  }
  if (!good) return { error: 'this entrance was not made by the project' };
  return readEntranceBody(bytes);
}

/** A read entrance, kept for the visit; those waiting for it are told. */
export function addEntrance(json) {
  const old = entrances.get(json.id);
  if (old && old.version >= json.version) return;
  if (old) {
    for (const url of [...old.art.values(), old.sound]) {
      images.delete(url);
      URL.revokeObjectURL(url);
    }
  }
  const art = new Map();
  for (const [piece, svg] of Object.entries(json.art)) art.set(piece, URL.createObjectURL(new Blob([svg], { type: 'image/svg+xml' })));
  const sound = URL.createObjectURL(new Blob([fromB64(json.sound)], { type: 'audio/mpeg' }));
  entrances.set(json.id, { version: json.version, art, sound });
  // how it moves (its style and colours, or its motion recorded), a look's typeface for the name
  if (asData(json)) addEntranceData(json);
  if (typeof json.font === 'string' && typeof FontFace !== 'undefined' && typeof document !== 'undefined') {
    const family = `ct-look-${json.id}`;
    new FontFace(family, fromB64(json.font)).load().then((face) => {
      document.fonts.add(face);
      fonts.set(json.id, family);
      for (const fn of [...listeners]) fn(json.id);
    }).catch(() => {});
  }
  asked.delete(json.id);
  for (const fn of [...listeners]) fn(json.id);
}

/** Told the id of each entrance as it arrives. @return {function(): void} to stop */
export function onEntrances(fn) {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

/** Where the looks server is (the page's default otherwise). */
export function setEntranceLooksUrl(url) {
  looksUrl = url || DEFAULT_LOOKS_URL;
  listing = null;
}

/** The phone and TV apps: they fetch and check entrances themselves; `ask(id)` asks the app for one. */
export function setEntranceSource(ask) {
  source = ask;
}

/** The OBS overlay: every drawing from the app (`<base><entrance>/<piece>.svg`), none fetched here. */
export function setEntranceArtBase(base) {
  artBase = base || '';
}

/** The released entrances of the looks server (id -> {version, size, kofi, earned}), asked once a visit. */
export function entranceList() {
  if (!listing) {
    listing = fetch(looksUrl + '?v=1', { cache: 'no-cache' })
      .then((r) => (r.ok ? r.json() : null))
      .then((b) => new Map((b && Array.isArray(b.entrances) ? b.entrances : []).filter((e) => e && typeof e.id === 'string').map((e) => [e.id, e])))
      .catch(() => {
        listing = null;
        return new Map();
      });
  }
  return listing;
}

/** Fetches an entrance if this visit has none of it yet. */
export function wantEntrance(id) {
  if (id === 'hello' || !ID.test(String(id)) || entrances.has(id) || asked.has(id) || artBase) return;
  asked.set(id, true);
  if (source) {
    source(id);
    return;
  }
  entranceList().then(async (list) => {
    const e = list.get(id);
    if (!e || !e.size) {
      asked.set(id, false);
      return;
    }
    try {
      const r = await fetch(`${looksUrl}?v=1&entrance=${encodeURIComponent(id)}`);
      const read = r.ok ? await readEntranceFile(new Uint8Array(await r.arrayBuffer())) : { error: 'not there' };
      if (read.entrance && read.entrance.id === id) addEntrance(read.entrance);
      else asked.set(id, false);
    } catch (e) {
      asked.set(id, false);
    }
  });
}

/** Whether an entrance can be drawn now: the free one always, another once its file is here. */
export function entranceReady(id) {
  return id === 'hello' || entrances.has(id) || !!artBase;
}

/** The url of one of an entrance's drawings: the free one's file, another's once it is here, or ''. */
export function entranceArtUrl(id, piece) {
  if (artBase) return `${artBase}${encodeURIComponent(id)}/${encodeURIComponent(piece)}.svg`;
  if (id === 'hello') return `img/entrances/hello/${encodeURIComponent(piece)}.svg`;
  const e = entrances.get(id);
  return (e && e.art.get(piece)) || '';
}

/** One of an entrance's drawings as a picture for the canvas, once it has loaded (null until then). */
export function entranceArt(id, piece) {
  const url = entranceArtUrl(id, piece);
  if (!url) return null;
  let img = images.get(url);
  if (!img) {
    img = new Image();
    img.decoding = 'async';
    img.src = url;
    images.set(url, img);
  }
  return img.complete && img.naturalWidth > 0 ? img : null;
}

/** The family of a look entrance's own typeface once it is loaded (the title's font "look"), or ''. */
export function entranceFont(id) {
  if (artBase) return `ct-look-${id}`;
  return fonts.get(id) || '';
}

/** An entrance's sound, as entranceArtUrl(). */
export function entranceSound(id) {
  if (id === 'hello') return 'sounds/entrances/hello.mp3';
  const e = entrances.get(id);
  return (e && e.sound) || '';
}
