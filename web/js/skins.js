// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's own controller on the page (docs/controller-skins.md), as far as a browser has it: a free
// colour and the Controller shape, which everybody in a session sees, and the supporter key (the
// heart next to one's name). The project's skins are chosen in the app only (a decision of
// 2026-11-27); the page draws the others' skins in a session (skinrender.js) but sets none. Kept in
// the browser's storage.

import { base64UrlDecode } from './bytes.js';
import { SUPPORTER_PUBLIC_KEY } from './servers.js';

const KEY_MINE = 'psrpt.skins.mine';
const KEY_SHAPE = 'psrpt.skins.shape';
/** The PS4's and the Xbox controller's own free colour, and the PS5 colour chosen last (since 0.9.8). */
const KEY_COLOUR_DS4 = 'psrpt.skins.colourDs4';
const KEY_COLOUR_XB = 'psrpt.skins.colourXb';
const KEY_COLOUR_DS = 'psrpt.skins.colourDs';
/** The PS4's and the Xbox controller's own colours, as their pictures' folders (padshapes.js shapeColours). */
export const OWN_COLOURS = {
  ds4: ['PS4', 'PS4 (white)', 'PS4 (blue)', 'PS4 (red)', 'PS4 (dracula)', 'PS4 (gold)', 'PS4 (silver)', 'PS4 (rose gold)', 'PS4 (midnight blue)', 'PS4 (steel black)', 'PS4 (titanium blue)', 'PS4 (electric purple)', 'PS4 (sunset orange)', 'PS4 (green camouflage)', 'PS4 (crystal)'],
  xb: ['Xbox', 'Xbox (white)', 'Xbox (blue)', 'Xbox (dracula)', 'Xbox (pulse red)', 'Xbox (shock blue)', 'Xbox (electric volt)', 'Xbox (deep pink)', 'Xbox (velocity green)', 'Xbox (astral purple)', 'Xbox (stellar shift)', 'Xbox (mineral camo)', 'Xbox (arctic camo)', 'Xbox (elite series 2)', 'Xbox (elite core white)', 'Xbox (elite core red)', 'Xbox (elite core blue)'],
};
export const KEY_SUPPORTER = 'psrpt.supporter';
/** What the page kept before skins were the app's alone: cleared the first time it starts. */
const KEYS_GONE = ['psrpt.skins.owned', 'psrpt.skins.credits', 'psrpt.skins.owner', 'psrpt.skins.file'];

/** The free colours, as the app has them: the folders of the CryptoPad pictures, "PS5" is white. */
export const FREE_COLOURS = ['PS5', 'PS5 (30th anniversary)', 'PS5 (black)', 'PS5 (chroma indigo)', 'PS5 (chroma pearl)',
  'PS5 (chroma teal)', 'PS5 (cobalt blue)', 'PS5 (cosmic red)', 'PS5 (galactic purple)', 'PS5 (gray camouflage)',
  'PS5 (nova pink)', 'PS5 (starlight blue)', 'PS5 (sterling silver)', 'PS5 (volcanic red)'];

/** The Controller shapes: "" Automatic (the controller one holds), "ds" PS5, "ds4" PS4, "xb" Xbox. */
export const SHAPES = ['', 'ds', 'ds4', 'xb'];

/**
 * Whether a supporter key is valid now, checked here with the project's public key alone as the app
 * does (coplay/supporter.h): {valid, until} or {valid: false, why}.
 */
export async function checkSupporterKey(key, publicKey = SUPPORTER_PUBLIC_KEY, now = Date.now() / 1000) {
  const m = /^psrpt-s1\.([A-Za-z0-9_-]+)\.([A-Za-z0-9_-]+)$/.exec(String(key || '').trim());
  if (!m) return { valid: false, why: 'This is not a supporter key.' };
  let payload, sig, pub;
  try {
    payload = base64UrlDecode(m[1]);
    sig = base64UrlDecode(m[2]);
    pub = await crypto.subtle.importKey('raw', base64UrlDecode(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    // The phone and TV apps (mobile/) check it natively where their web view cannot
    if (typeof globalThis.ctCheckSupporterKey === 'function') return globalThis.ctCheckSupporterKey(String(key).trim());
    return { valid: false, why: 'This browser cannot check supporter keys.' };
  }
  const text = new TextDecoder().decode(payload);
  const p = /^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/.exec(text);
  if (!p || sig.length !== 64) return { valid: false, why: 'This is not a supporter key.' };
  let good = false;
  try {
    good = await crypto.subtle.verify({ name: 'Ed25519' }, pub, sig, payload);
  } catch (e) {
    if (typeof globalThis.ctCheckSupporterKey === 'function') return globalThis.ctCheckSupporterKey(String(key).trim());
    good = false;
  }
  if (!good) return { valid: false, why: 'This key was not made by the project.' };
  const exp = Number(p[2]);
  if (exp <= now) return { valid: false, why: 'This key has run out.', until: exp };
  return { valid: true, until: exp, id: p[1] };
}

export class Skins {
  /** @param {Storage} storage where the choice and the supporter key are kept */
  constructor({ storage = globalThis.localStorage } = {}) {
    this.storage = storage;
    this.supporter = false;
    this.onChange = null;
    for (const key of KEYS_GONE) this.set(key, null);
  }

  get(key, fallback) {
    try {
      const v = this.storage.getItem(key);
      return v === null ? fallback : v;
    } catch (e) {
      return fallback;
    }
  }

  set(key, value) {
    try {
      if (value === null) this.storage.removeItem(key);
      else this.storage.setItem(key, value);
    } catch (e) {
      // kept for this visit only
    }
  }

  changed() {
    if (this.onChange) this.onChange();
  }

  /** "" (none) or "colour:<free colour>"; a skin chosen here before is none now. */
  get mine() {
    const v = this.get(KEY_MINE, '');
    return v.startsWith('colour:') && FREE_COLOURS.includes(v.slice(7)) ? v : '';
  }

  setMine(value) {
    if (value && !(value.startsWith('colour:') && FREE_COLOURS.includes(value.slice(7)))) return;
    this.set(KEY_MINE, value || null);
    if (value) this.set(KEY_COLOUR_DS, value.slice(7));
    this.changed();
  }

  /**
   * The PS4's and the Xbox controller's own free colour (since 0.9.8, as in the app and CryptoPad):
   * one of their folders, or "" for the nearest of the PS5 colour. Choosing one makes one's look a
   * free colour, with the PS5 colour chosen last.
   */
  ownColour(shape) {
    if (shape !== 'ds4' && shape !== 'xb') return '';
    const v = this.get(shape === 'ds4' ? KEY_COLOUR_DS4 : KEY_COLOUR_XB, '');
    return OWN_COLOURS[shape].includes(v) ? v : '';
  }

  setOwnColour(shape, folder) {
    if (shape !== 'ds4' && shape !== 'xb') return;
    const clean = OWN_COLOURS[shape].includes(folder) ? folder : '';
    this.set(shape === 'ds4' ? KEY_COLOUR_DS4 : KEY_COLOUR_XB, clean || null);
    if (clean && !this.mine) this.set(KEY_MINE, 'colour:' + this.colourDs);
    this.changed();
  }

  /** The PS5 colour chosen last ("PS5" at first), also while one's look is none. */
  get colourDs() {
    const mine = this.mine;
    if (mine) return mine.slice(7);
    const kept = this.get(KEY_COLOUR_DS, '');
    return FREE_COLOURS.includes(kept) ? kept : 'PS5';
  }

  /** Controller shape: "" (Automatic), "ds", "ds4" or "xb". */
  get shape() {
    const v = this.get(KEY_SHAPE, '');
    return SHAPES.includes(v) ? v : '';
  }

  setShape(value) {
    if (!SHAPES.includes(value)) return;
    this.set(KEY_SHAPE, value || null);
    this.changed();
  }

  get supporterKey() {
    return this.get(KEY_SUPPORTER, '');
  }

  /** A supporter key typed in; '' takes it away. Says what it is. */
  async setSupporterKey(key) {
    const k = String(key || '').trim();
    if (!k) {
      this.set(KEY_SUPPORTER, null);
      this.supporter = false;
      this.changed();
      return { valid: false, why: '' };
    }
    const check = await checkSupporterKey(k);
    this.set(KEY_SUPPORTER, k);
    this.supporter = check.valid;
    this.changed();
    return check;
  }

  /** Whether the kept supporter key is valid now. */
  async refresh() {
    this.supporter = this.supporterKey ? (await checkSupporterKey(this.supporterKey)).valid : false;
    this.changed();
  }

  /**
   * One's own look for a session: {kind: 0 none, 1 a free colour, 3 with the PS4's or the Xbox's own
   * (proto.js LOOK_COLOURS), colour, colourDs4, colourXb}. Never a skin: those are the app's.
   */
  async ownLook() {
    const mine = this.mine;
    if (!mine) return { kind: 0 };
    const colourDs4 = this.ownColour('ds4');
    const colourXb = this.ownColour('xb');
    return { kind: colourDs4 || colourXb ? 3 : 1, colour: mine.slice(7), colourDs4, colourXb };
  }
}
