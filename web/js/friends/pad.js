// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller in their look as a friend's profile, a public room and the card after a
// good session name it (docs/friends.md "Their controller"): read and checked here, without the
// page (the friends client and its checks in the background use it too); padbadge.js draws it.
// The app's gui/src/friends.cpp and coplayrooms.cpp write and read the same.

import { FREE_COLOURS } from '../skins.js';
import { PAD_SHAPES } from '../padshapes.js';

export const PAD_SHAPE_IDS = ['ds', 'ds4', 'xb'];
/** A skin's id as the looks server gives them (server/looks/psrpt_looks.php). */
const SKIN_ID = /^[a-z0-9][a-z0-9-]{0,39}$/;

/**
 * What a profile's or a room's "pad" says, checked: {kind: 'skin', id, shape} or
 * {kind: 'colour', colour, own, shape} (own: the PS4's or the Xbox controller's own free colour,
 * "" for the nearest of the PS5 one); null for none or anything else.
 */
export function padOf(v) {
  if (!v || typeof v !== 'object' || Array.isArray(v)) return null;
  const shape = PAD_SHAPE_IDS.includes(v.shape) ? v.shape : 'ds';
  if (v.kind === 'skin' && typeof v.id === 'string' && SKIN_ID.test(v.id)) return { kind: 'skin', id: v.id, shape };
  if (v.kind === 'colour' && FREE_COLOURS.includes(v.colour)) {
    const own = shape !== 'ds' && typeof v.own === 'string' && PAD_SHAPES[shape].folders.includes(v.own) ? v.own : '';
    return { kind: 'colour', colour: v.colour, own, shape };
  }
  return null;
}

/** The same, for a profile or a status to carry (padOf() of it gives it back). */
export function padField(pad) {
  const p = padOf(pad);
  if (!p) return null;
  return p.kind === 'skin' ? { kind: 'skin', id: p.id, shape: p.shape }
    : p.own ? { kind: 'colour', colour: p.colour, own: p.own, shape: p.shape } : { kind: 'colour', colour: p.colour, shape: p.shape };
}

/** A free colour's name as people say it: "PS5 (cosmic red)" -> "Cosmic Red", "PS5" -> "White". */
export function colourName(colour, own = '') {
  const m = /\(([^)]+)\)/.exec(own || colour || '');
  const words = m ? m[1] : 'white';
  return words.replace(/\b[a-z]/g, (c) => c.toUpperCase());
}

/** What the controller is called: the skin's name from the list the source has, or the colour's. */
export function padName(source, pad) {
  if (!pad) return '';
  if (pad.kind === 'colour') return colourName(pad.colour, pad.own);
  const listed = source && source.listed ? source.listed.skins || [] : [];
  const s = listed.find((x) => x.id === pad.id);
  return s && s.name ? s.name : '';
}
