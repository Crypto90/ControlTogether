// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The premium emote packs' pictures and sounds (docs/emotes.md): one signed file a pack, from the looks
// server (server/looks/README.md "Emote packs"), checked like a controller skin's (coplay/emotepack.h:
// "PSEM", the format, an Ed25519 signature with the project's content key, then the JSON as Qt's
// qCompress writes it). The free pack is the page's own (img/emotes/free, sounds/emotes/free).
//
// A pack is fetched the first time it is needed (an emote of it sent, its tab in the picker) and kept
// for the visit as blob URLs. The phone and TV apps check files natively, as they do skins (mobile/core
// ct_emote_pack_check), and hand them over checked (ctHud.emotePack): setEmotePackSource(). The OBS
// overlay asks the app for each picture: setEmotePictureBase().

import { addPackData, packData } from './emotemotion.js';
import { DEFAULT_LOOKS_URL } from './servers.js';
import { SKIN_PUBLIC_KEY } from './skinrender.js';

const HEADER = 4 + 1 + 64;
const MAX_FILE = 768 * 1024;
const MAX_BODY = 2 * 1024 * 1024;

/** id -> {version, pictures: Map(emote -> url), sounds: Map(emote -> url)} */
const packs = new Map();
/** id -> true while it is being fetched, false once it could not be */
const asked = new Map();
const listeners = new Set();
let looksUrl = DEFAULT_LOOKS_URL;
let listing = null;
let source = null;
let pictureBase = '';

function fromB64u(text) {
  const b = atob(String(text).replace(/-/g, '+').replace(/_/g, '/'));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

function fromB64(text) {
  const b = atob(String(text));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

/** What a pack's picture may be: the stickers' SVG (as promo/emotes/make-packs.cjs checks it). */
function svgProblem(svg) {
  if (typeof svg !== 'string' || !/^<svg[\s>]/.test(svg) || svg.length > 96 * 1024) return true;
  if (/<(script|foreignObject|image|filter|mask|text|style|a)[\s>/]/i.test(svg)) return true;
  return /clip-path|\son\w+\s*=|javascript:|href="(?!#)/i.test(svg);
}

/** Whether a pack comes as data (every pack but the free one: its emotes name their motions or carry them recorded). */
function asData(json) {
  return json.emotes.some((e) => e && (e.motion !== undefined || e.track !== undefined));
}

/** The JSON of a pack, checked: {pack} or {error}. */
function checkPack(json) {
  if (!json || json.format !== 1 || typeof json.id !== 'string' || !/^[a-z0-9-]{1,32}$/.test(json.id) || json.id === 'free') return { error: 'this is not an emote pack' };
  if (!Number.isInteger(json.version) || json.version < 1 || !Array.isArray(json.emotes) || json.emotes.length !== 8) return { error: 'this emote pack is damaged' };
  for (const e of json.emotes) {
    if (!e || typeof e.id !== 'string' || !/^[a-z0-9-]{1,32}$/.test(e.id) || svgProblem(e.svg) || typeof e.sound !== 'string') return { error: 'this emote pack is damaged' };
  }
  // A pack comes as data, its emotes naming or carrying their motions (emotemotion.js packData): all of it, or damaged
  if (asData(json) && !packData(json)) return { error: 'this emote pack is damaged' };
  return { pack: json };
}

/**
 * A pack file's contents, without checking its signature: only for a file checked already (the phone
 * and TV apps check natively, for web views that cannot check Ed25519).
 * @param {Uint8Array} bytes
 */
export async function readEmotePackBody(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_FILE) return { error: 'this is not an emote pack' };
  if (String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) !== 'PSEM' || bytes[4] !== 1) return { error: 'this is not an emote pack' };
  const body = bytes.subarray(HEADER);
  const length = ((body[0] << 24) >>> 0) + (body[1] << 16) + (body[2] << 8) + body[3];
  if (!length || length > MAX_BODY) return { error: 'this is not an emote pack' };
  let json;
  try {
    const stream = new Blob([body.subarray(4)]).stream().pipeThrough(new DecompressionStream('deflate'));
    const out = new Uint8Array(await new Response(stream).arrayBuffer());
    if (out.length !== length) return { error: 'this emote pack is damaged' };
    json = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(out));
  } catch (e) {
    return { error: 'this emote pack is damaged' };
  }
  return checkPack(json);
}

/**
 * A pack file read: {pack} if it is the project's and a pack, {error} otherwise.
 * @param {Uint8Array} bytes
 * @param {string} [publicKey] base64url; the project's content key by default
 */
export async function readEmotePackFile(bytes, publicKey = SKIN_PUBLIC_KEY) {
  if (!publicKey) return { error: 'this page knows no emote packs' };
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_FILE) return { error: 'this is not an emote pack' };
  if (String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) !== 'PSEM' || bytes[4] !== 1) return { error: 'this is not an emote pack' };
  let key;
  try {
    key = await crypto.subtle.importKey('raw', fromB64u(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    return { error: 'this browser cannot check emote packs' };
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
  if (!good) return { error: 'this emote pack was not made by the project' };
  return readEmotePackBody(bytes);
}

/** A read pack, kept for the visit; those waiting for it are told. */
export function addEmotePack(json) {
  const old = packs.get(json.id);
  if (old && old.version >= json.version) return;
  if (old) {
    for (const url of [...old.pictures.values(), ...old.sounds.values()]) URL.revokeObjectURL(url);
  }
  const pictures = new Map();
  const sounds = new Map();
  const drawn = new Map();
  for (const e of json.emotes) {
    drawn.set(e.id, e.svg);
    pictures.set(e.id, URL.createObjectURL(new Blob([e.svg], { type: 'image/svg+xml' })));
    sounds.set(e.id, URL.createObjectURL(new Blob([fromB64(e.sound)], { type: 'audio/mpeg' })));
  }
  packs.set(json.id, { version: json.version, pictures, sounds, drawn });
  // its names and motions for everybody's drawing of it
  if (asData(json)) addPackData(json);
  asked.delete(json.id);
  for (const fn of [...listeners]) fn(json.id);
}

/** Told the id of each pack as it arrives. @return {function(): void} to stop */
export function onEmotePacks(fn) {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

/** Where the looks server is (the page's default otherwise). */
export function setLooksUrl(url) {
  looksUrl = url || DEFAULT_LOOKS_URL;
  listing = null;
}

/** The phone and TV apps: they fetch and check packs themselves; `ask(id)` asks the app for one. */
export function setEmotePackSource(ask) {
  source = ask;
}

/** The OBS overlay: every picture from the app (`<base><pack>/<id>.svg`), none fetched here. */
export function setEmotePictureBase(base) {
  pictureBase = base || '';
}

/** The released packs of the looks server (id -> {version, size, kofi}), asked once a visit. */
export function emotePackList() {
  if (!listing) {
    listing = fetch(looksUrl + '?v=1', { cache: 'no-cache' })
      .then((r) => (r.ok ? r.json() : null))
      .then((b) => new Map((b && Array.isArray(b.emotes) ? b.emotes : []).filter((p) => p && typeof p.id === 'string').map((p) => [p.id, p])))
      .catch(() => {
        listing = null;
        return new Map();
      });
  }
  return listing;
}

/** A supporter has every released pack: each is fetched (its file names the looks' packs to the picker). */
export function wantReleasedPacks() {
  emotePackList().then((list) => {
    for (const id of list.keys()) wantEmotePack(id);
  });
}

/** Fetches a pack if this visit has none of it yet (an emote of it arrived, its tab was opened). */
export function wantEmotePack(id) {
  if (id === 'free' || packs.has(id) || asked.has(id) || pictureBase) return;
  asked.set(id, true);
  if (source) {
    source(id);
    return;
  }
  emotePackList().then(async (list) => {
    const p = list.get(id);
    if (!p || !p.size) {
      asked.set(id, false);
      return;
    }
    try {
      const r = await fetch(`${looksUrl}?v=1&emote=${encodeURIComponent(id)}`);
      const read = r.ok ? await readEmotePackFile(new Uint8Array(await r.arrayBuffer())) : { error: 'not there' };
      if (read.pack && read.pack.id === id) addEmotePack(read.pack);
      else asked.set(id, false);
    } catch (e) {
      asked.set(id, false);
    }
  });
}

/** An emote's picture: the free pack's file, a pack's once it is here, or '' until then. */
export function emotePicture(pack, id) {
  if (pack === 'free') return `img/emotes/free/${encodeURIComponent(id)}.svg`;
  if (pictureBase) return `${pictureBase}${encodeURIComponent(pack)}/${encodeURIComponent(id)}.svg`;
  const p = packs.get(pack);
  return (p && p.pictures.get(id)) || '';
}

/** An emote's picture as SVG text, to pass on (the companion); '' until its pack is here. */
export async function emoteDrawing(pack, id) {
  if (pack === 'free') {
    const r = await fetch(emotePicture(pack, id));
    return r.ok ? r.text() : '';
  }
  const p = packs.get(pack);
  return (p && p.drawn.get(id)) || '';
}

/** An emote's sound, as emotePicture(). */
export function emoteSound(pack, id) {
  if (pack === 'free') return `sounds/emotes/free/${encodeURIComponent(id)}.mp3`;
  const p = packs.get(pack);
  return (p && p.sounds.get(id)) || '';
}

/** Whether a pack's pictures are here (the free one always). */
export function emotePackHere(pack) {
  return pack === 'free' || !!pictureBase || packs.has(pack);
}
