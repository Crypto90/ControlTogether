// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion (docs/companion.md) and the display on one's own game picture: what is shown there and how it is
// arranged, and one's emotes with their pictures, said as the desktop app says it (gui/src/appcompanion.cpp). For the
// phone apps' display (hudapp.js) and the page itself (host.js), which keep both in the browser.

import { allPacks, packOf } from '../emotemotion.js';
import { emoteDrawing, emotePackHere, onEmotePacks, wantEmotePack } from '../emotepacks.js';

const SHOWN = [['players_show', 'Players'], ['cams_show', 'Webcams in a corner'], ['pads_show', 'Everybody’s controller'],
  ['combined_show', 'The console’s controller'], ['notices', 'Joins and leaves'], ['entrances', 'Entrances'], ['chat', 'New chat messages']];

/** Its part of "overlays", from the display's settings (presets.js). */
export function displayOverlays(settings) {
  return SHOWN.map(([key, name]) => ({ id: `hud:${key}`, name, on: !!settings.values[key], group: 'On your own game picture' }));
}

/** The part "display". */
export function displayPart(settings) {
  return { presets: settings.presets, now: settings.active };
}

/** The presses "overlay" with one of these ids, and "display"; what went wrong, '' for nothing. */
export function pressDisplay(settings, what, given) {
  const w = given && typeof given === 'object' ? given : {};
  if (what === 'display') {
    settings.setActive(Number(w.index));
    return '';
  }
  const key = String(w.id || '').slice(4);
  if (!SHOWN.some(([k]) => k === key)) return 'There is no such overlay.';
  settings.set(key, !!w.on);
  return '';
}

/** The part "emotes": those of the packs one may send, the free ones first. */
export function emotesPart(owned) {
  const out = [];
  for (const p of allPacks()) {
    if (!owned.includes(p.id)) continue;
    p.emotes.forEach((e, index) => out.push({ pack: p.id, packName: p.name, index, id: e.id, name: e.name }));
  }
  return out;
}

const encoder = new TextEncoder();

function base64(text) {
  let raw = '';
  for (const b of encoder.encode(text)) raw += String.fromCharCode(b);
  return btoa(raw);
}

/** The emotes' pictures as data URLs, "emote.<pack>.<index>" each: told one by one while somebody looks. */
export class EmotePictures {
  /** @param {function(string, string): void} tell name, data URL */
  constructor(tell) {
    this.tell = tell;
    this.owned = [];
    this.on = false;
    this.told = new Set();
    this.stop = null;
  }

  look(on, owned) {
    this.owned = owned;
    this.on = on;
    if (!on) {
      this.told.clear(); // whoever comes next has none of them
      if (this.stop) this.stop();
      this.stop = null;
      return;
    }
    // A pack that arrives while somebody waits for its pictures
    if (!this.stop) this.stop = onEmotePacks((id) => this.pack(id));
    for (const id of owned) {
      if (emotePackHere(id)) this.pack(id);
      else wantEmotePack(id);
    }
  }

  async pack(id) {
    const pack = this.on && this.owned.includes(id) && !this.told.has(id) ? packOf(id) : null;
    if (!pack) return;
    this.told.add(id);
    for (let i = 0; i < pack.emotes.length; i++) {
      const svg = await emoteDrawing(id, pack.emotes[i].id).catch(() => '');
      if (!this.on) return;
      if (svg) this.tell(`emote.${id}.${i}`, `data:image/svg+xml;base64,${base64(svg)}`);
    }
  }
}
