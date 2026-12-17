// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What decorates a nameplate's ring (docs/controller-skins.md "Nameplates"): pictures the project drew,
// two signed files a nameplate from the looks server (server/looks/README.md "Nameplates"), checked like
// a controller skin's (coplay/nameplateart.h: "PSPL", the format, an Ed25519 signature with the
// project's content key, then the JSON as Qt's qCompress writes it):
//
//   base   {"format":1, "id", "version", "part":"base", "still":{"webp","r"}, "sheet":{…}}  a still
//          picture and a small sheet of the decoration moving: lists, a session's players
//   large  {"format":1, "id", "version", "part":"large", "sheet":{…}}  a large sheet: the big views
//   sheet  {"webp", "r", "cell", "cols", "frames", "fps", "loop"}: frames of `cell` pixels, `cols` to a row
//
// A nameplate's files are fetched the first time it is drawn (the large one when it is drawn large and
// moving) and kept for the visit. The phone and TV apps check files natively, as they do skins and emote
// packs (mobile/core ct_plate_art_check), and hand them over checked: setPlateArtSource().

import { DEFAULT_LOOKS_URL } from './servers.js';
import { SKIN_PUBLIC_KEY } from './skinrender.js';
import { nameplateOf } from './nameplates.js';

const HEADER = 4 + 1 + 64;
const MAX_FILE = 3 * 1024 * 1024;
const MAX_BODY = 5 * 1024 * 1024;
const PARTS = ['base', 'large'];

/** id -> {version, still, small, large}: what nameplates.js drawArt() takes, as the pictures arrive */
const arts = new Map();
/** `${id}/${part}` -> true while being fetched, false once it could not be */
const asked = new Map();
const listeners = new Set();
let looksUrl = DEFAULT_LOOKS_URL;
let source = null;

function fromB64u(text) {
  const b = atob(String(text).replace(/-/g, '+').replace(/_/g, '/'));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

function fromB64(text) {
  const b = atob(String(text));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

const whole = (n, most) => Number.isInteger(n) && n > 0 && n <= most;

/** A sheet as a file holds it, checked: its numbers make sense and its picture is a WebP. */
function sheetOf(s) {
  if (!s || typeof s !== 'object' || typeof s.webp !== 'string' || !s.webp) return null;
  if (!whole(s.r, 1000) || !whole(s.cell, 5000) || !whole(s.cols, 64) || !whole(s.frames, 1024) || !whole(s.fps, 60)) return null;
  if (typeof s.loop !== 'number' || !(s.loop > 0 && s.loop <= 60)) return null;
  return { webp: s.webp, r: s.r, cell: s.cell, cols: s.cols, frames: s.frames, fps: s.fps, loop: s.loop };
}

/** The JSON of a file, checked: {art} or {error}. */
function checkArt(json) {
  const bad = { error: 'this is not a nameplate picture' };
  if (!json || json.format !== 1 || typeof json.id !== 'string' || !/^[a-z0-9][a-z0-9-]{0,31}$/.test(json.id)) return bad;
  if (!Number.isInteger(json.version) || json.version < 1 || !PARTS.includes(json.part)) return bad;
  const sheet = sheetOf(json.sheet);
  if (!sheet) return bad;
  if (json.part === 'base') {
    const s = json.still;
    if (!s || typeof s.webp !== 'string' || !s.webp || !whole(s.r, 2000)) return bad;
    return { art: { id: json.id, version: json.version, part: 'base', still: { webp: s.webp, r: s.r }, sheet } };
  }
  return { art: { id: json.id, version: json.version, part: 'large', sheet } };
}

/**
 * A file's contents, without checking its signature: only for a file checked already (the phone and
 * TV apps check natively, for web views that cannot check Ed25519).
 * @param {Uint8Array} bytes
 */
export async function readPlateArtBody(bytes) {
  const bad = { error: 'this is not a nameplate picture' };
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_FILE) return bad;
  if (String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) !== 'PSPL' || bytes[4] !== 1) return bad;
  const body = bytes.subarray(HEADER);
  const length = ((body[0] << 24) >>> 0) + (body[1] << 16) + (body[2] << 8) + body[3];
  if (!length || length > MAX_BODY) return bad;
  let json;
  try {
    const stream = new Blob([body.subarray(4)]).stream().pipeThrough(new DecompressionStream('deflate'));
    const out = new Uint8Array(await new Response(stream).arrayBuffer());
    if (out.length !== length) return { error: 'this nameplate picture is damaged' };
    json = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(out));
  } catch (e) {
    return { error: 'this nameplate picture is damaged' };
  }
  return checkArt(json);
}

/**
 * A file read: {art} if it is the project's and a nameplate picture, {error} otherwise.
 * @param {Uint8Array} bytes
 * @param {string} [publicKey] base64url; the project's content key by default
 */
export async function readPlateArtFile(bytes, publicKey = SKIN_PUBLIC_KEY) {
  if (!publicKey) return { error: 'this page knows no nameplate pictures' };
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_FILE) return { error: 'this is not a nameplate picture' };
  if (String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) !== 'PSPL' || bytes[4] !== 1) return { error: 'this is not a nameplate picture' };
  let key;
  try {
    key = await crypto.subtle.importKey('raw', fromB64u(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    return { error: 'this browser cannot check nameplate pictures' };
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
  if (!good) return { error: 'this nameplate picture was not made by the project' };
  return readPlateArtBody(bytes);
}

/** A picture ready to draw (an <img> once it has loaded), or null where there is no document. */
function pictureOf(webp, done) {
  if (typeof Image !== 'function') return null;
  const img = new Image();
  img.decoding = 'async';
  img.onload = done;
  img.src = `data:image/webp;base64,${webp}`;
  return img;
}

function tell(id) {
  for (const fn of [...listeners]) fn(id);
}

/** A read file (readPlateArtFile, readPlateArtBody), kept for the visit; those waiting are told once its pictures can be drawn. */
export function addPlateArt(art) {
  if (!art || typeof art.id !== 'string') return;
  let a = arts.get(art.id);
  if (!a || a.version < art.version) {
    a = { version: art.version, still: null, small: null, large: null };
    arts.set(art.id, a);
  } else if (a.version > art.version) {
    return;
  }
  // Asked for until its pictures can be drawn (decoding takes a moment): never fetched twice
  const key = `${art.id}/${art.part}`;
  asked.set(key, true);
  const sheet = (s) => ({ img: null, r: s.r, cell: s.cell, cols: s.cols, frames: s.frames, fps: s.fps, loop: s.loop });
  if (art.part === 'base') {
    const still = { img: null, r: art.still.r };
    const small = sheet(art.sheet);
    let waiting = 2;
    const ready = () => {
      waiting--;
      if (waiting === 0) {
        a.still = still;
        a.small = small;
        asked.delete(key);
        tell(art.id);
      }
    };
    still.img = pictureOf(art.still.webp, ready);
    small.img = pictureOf(art.sheet.webp, ready);
  } else {
    const large = sheet(art.sheet);
    large.img = pictureOf(art.sheet.webp, () => {
      a.large = large;
      asked.delete(key);
      tell(art.id);
    });
  }
}

/** Told the id of each nameplate whose pictures arrive. @return {function(): void} to stop */
export function onPlateArt(fn) {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

/** Where the looks server is (the page's default otherwise). */
export function setPlateArtLooksUrl(url) {
  looksUrl = url || DEFAULT_LOOKS_URL;
}

/** The phone and TV apps: they fetch and check the files themselves; `ask(id, part)` asks the app for one. */
export function setPlateArtSource(ask) {
  source = ask;
}

function fetchPart(id, part, version) {
  const key = `${id}/${part}`;
  if (asked.has(key)) return;
  asked.set(key, true);
  if (source) {
    source(id, part);
    return;
  }
  (async () => {
    try {
      const r = await fetch(`${looksUrl}?v=1&plate=${encodeURIComponent(id)}&part=${part}&version=${version}`);
      const read = r.ok ? await readPlateArtFile(new Uint8Array(await r.arrayBuffer())) : { error: 'not there' };
      if (read.art && read.art.id === id && read.art.part === part) addPlateArt(read.art);
      else asked.set(key, false);
    } catch (e) {
      asked.set(key, false);
    }
  })();
}

/**
 * A nameplate's pictures for drawFrame(): what is here of them, or null; asks for those missing (the
 * large sheet only with `large`, for a frame drawn big and moving).
 */
export function plateArt(id, large = false) {
  const plate = nameplateOf(id);
  if (!plate || !plate.art) return null;
  const a = arts.get(id);
  if (!a || a.version < plate.art) fetchPart(id, 'base', plate.art);
  else if (large && !a.large) fetchPart(id, 'large', plate.art);
  return a && a.still ? a : null;
}

/** For a picture made once (the game night's): the nameplate's still picture, or null once it cannot come. */
export function plateArtReady(id, wait = 8000) {
  return new Promise((resolve) => {
    const now = plateArt(id);
    if (now || !nameplateOf(id) || !nameplateOf(id).art) {
      resolve(now);
      return;
    }
    const stop = onPlateArt((got) => {
      if (got !== id) return;
      stop();
      clearTimeout(timer);
      resolve(plateArt(id));
    });
    const timer = setTimeout(() => {
      stop();
      resolve(plateArt(id));
    }, wait);
  });
}

/** Checked file bytes from the phone and TV apps (base64), kept as addPlateArt() keeps them. */
export async function addCheckedPlateArt(b64) {
  const read = await readPlateArtBody(fromB64(b64));
  if (read.art) addPlateArt(read.art);
  return read;
}
