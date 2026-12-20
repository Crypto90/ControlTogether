// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a clip's picture is made of (docs/clips.md): where everything goes, and everything that is drawn over the
// game: the webcams, the controllers with what was pressed, the names in their nameplates, the emotes and
// entrances of the session, the player's own text and emotes. One file for all: the page and the phones' trim
// page draw with it into a canvas (draw.js), and the app for computers runs this very file in its JavaScript
// engine, with a canvas of its own (gui/src/cliprender.cpp, clipcanvas.cpp). So nothing here needs a page or
// waits for anything, and the newest JavaScript stays out (no async, no object spread).

import { EMOTE_SECONDS, emoteOf, floatFrame } from '../emotemotion.js';
import { ENTRANCE_SECONDS, entranceFrame } from '../entrancemotion.js';
import { STILL, drawFrame, fillName, nameplateOf } from '../nameplates.js';
import { drawEmote } from '../emotedraw.js';
import { drawEntrance } from '../entrancedraw.js';
import { PAD_AT_REST, drawPad, padRatio } from '../paddraw.js';

export const WIDE = 0;
export const UPRIGHT = 1;
/** An upright clip's layouts; a wide one has everything over the game. */
export const FRIENDS = 0;
export const WHOLE = 1;
export const GAME = 2;
/** Names: each in its nameplate, plain, none. */
export const PLATES = 0;
export const PLAIN = 1;
export const NO_NAMES = 2;

/** The smallest and largest each can be made: [least, most, usual]. */
export const ZOOM = [1, 3, 1];
export const SIZE = [0.5, 1.6, 1];
export const HEIGHT = [0.35, 0.8, 0.578];
export const EMOTE_SIZE = [0.4, 2.5, 1];
/** The sounds' volumes, in percent. */
export const VOLUME = [0, 150, 100];
export const TEXT_LENGTH = 60;
/** How long "First 3 seconds" shows the text. */
export const TEXT_SECONDS = 3;
export const MOST_ADDED = 12;

const SPEAKING = '#34d399';
const PLATE = 'rgba(8, 6, 22, 0.72)';
const FONT = 'system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif';
/** As the display (hud.js): a colour a seat, for an entrance. */
const ACCENTS = ['#5ff0ff', '#ff5fa2', '#34d399', '#ffd84d', '#c77dff', '#8c52ff', '#ff8a3d', '#4dd0e1'];
/** As EmoteLayer (emotes.js): where over the picture one after the other plays. */
const LANES = [0.36, 0.62, 0.48, 0.7, 0.3, 0.56, 0.42, 0.66];

const rect = (x, y, w, h) => ({ x, y, w, h });
const clamp = (v, low, high) => Math.max(low, Math.min(high, v));
const within = (v, range) => (typeof v === 'number' && isFinite(v) ? clamp(v, range[0], range[1]) : range[2]);

// ------------------------------------------------------------------ what was chosen

/**
 * What a clip shows. Kept for the next clip but for what belongs to this one: the exceptions (noCam, noPad,
 * noVoice: slots), the zoom and the part of the game, the text and the added emotes.
 */
export function usualLook() {
  return {
    format: WIDE, layout: FRIENDS,
    cams: true, pads: true, voices: true, noCam: [], noPad: [], noVoice: [],
    names: PLATES,
    zoom: 1, x: 0.5, y: 0.5, height: HEIGHT[2],
    // Where: 0 to 2 along the top, 3 to 5 along the bottom, from the left. A wide clip's and an upright one's
    camsAt: 2, camsSize: 1,
    padsAt: 3, padsSize: 1, padsOwn: false,
    upPadsAt: 4, upPadsSize: 1, upPadsOwn: true,
    game: 100, voice: 100, extra: 100,
    emotes: true, entrances: true,
    text: '', textAt: 0, textFirst: false,
    // {pack, index, ms (from the clip's beginning), x, y (its middle, of the whole picture), size}
    added: [],
    mark: true,
  };
}

const KEPT = ['format', 'layout', 'cams', 'pads', 'voices', 'names', 'height', 'camsAt', 'camsSize', 'padsAt', 'padsSize', 'padsOwn',
  'upPadsAt', 'upPadsSize', 'upPadsOwn', 'game', 'voice', 'extra', 'emotes', 'entrances', 'textAt', 'textFirst', 'mark'];

/** The choices the next clip begins with, as text (readLook()). */
export function keepLook(look) {
  const out = {};
  for (const k of KEPT) out[k] = look[k];
  return JSON.stringify(out);
}

/** Choices read from text, each checked. Only a supporter may leave the mark out. */
export function readLook(saved, supporter) {
  let s = {};
  try {
    s = JSON.parse(saved || '{}') || {};
  } catch (e) {
    // the usual ones, then
  }
  const look = usualLook();
  const one = (k, values) => { if (values.indexOf(s[k]) >= 0) look[k] = s[k]; };
  const yes = (k) => { if (typeof s[k] === 'boolean') look[k] = s[k]; };
  const places = [0, 1, 2, 3, 4, 5];
  one('format', [0, 1]);
  one('layout', [0, 1, 2]);
  one('names', [0, 1, 2]);
  one('textAt', [0, 1, 2]);
  for (const k of ['camsAt', 'padsAt', 'upPadsAt']) one(k, places);
  for (const k of ['cams', 'pads', 'voices', 'padsOwn', 'upPadsOwn', 'emotes', 'entrances', 'textFirst', 'mark']) yes(k);
  for (const k of ['camsSize', 'padsSize', 'upPadsSize']) if (s[k] !== undefined) look[k] = within(s[k], SIZE);
  for (const k of ['game', 'voice', 'extra']) if (s[k] !== undefined) look[k] = Math.round(within(s[k], VOLUME));
  if (s.height !== undefined) look.height = within(s.height, HEIGHT);
  if (!supporter) look.mark = true;
  return look;
}

/** A whole look from its JSON, not checked: what the app's window hands its drawing thread ("" for the usual one). */
export function wholeLook(json) {
  return json ? Object.assign(usualLook(), JSON.parse(json)) : usualLook();
}

/** The three things each player has in a clip: the switch for everybody and the list of exceptions. */
const OF = { cam: ['cams', 'noCam'], pad: ['pads', 'noPad'], voice: ['voices', 'noVoice'] };

export function hasOn(look, what, slot) {
  return look[OF[what][0]] && look[OF[what][1]].indexOf(slot) < 0;
}

/** One player's webcam, controller or voice on or off; `slots`: everybody in the clip. */
export function setOn(look, what, slot, on, slots) {
  const [all, but] = OF[what];
  const off = slots.filter((s) => (s === slot ? !on : !hasOn(look, what, s)));
  look[all] = off.length < slots.length;
  look[but] = look[all] ? off : [];
}

/** Everybody's. */
export function setAll(look, what, on) {
  look[OF[what][0]] = on;
  look[OF[what][1]] = [];
}

/** 1: everybody's is on, 0: nobody's, 0.5: some. */
export function howMany(look, what, slots) {
  const n = slots.filter((s) => hasOn(look, what, s)).length;
  return n === 0 ? 0 : n === slots.length ? 1 : 0.5;
}

/** Of a wide clip or an upright one: "padsAt", "padsSize" or "padsOwn". */
export function padKey(look, k) {
  return look.format === UPRIGHT ? 'upP' + k.slice(1) : k;
}

/** Whether the controllers stand on the webcams (an upright clip of the game only has none). */
export function padsOnCams(look) {
  return !!look[padKey(look, 'padsOwn')] && !(look.format === UPRIGHT && look.layout === GAME);
}

/** The place (0 to 5) nearest to a point of the picture, each way from 0 to 1. */
export function placeAt(x, y) {
  return clamp(Math.floor(x * 3), 0, 2) + (y < 0.5 ? 0 : 3);
}

// ------------------------------------------------------------------ where everything goes

/** Tiles in rows that fill `at`: one wide, two beside each other, three and four as two rows, and so on. */
function grid(slots, at, gap, radius, letters, most) {
  const n = Math.min(slots.length, most);
  if (!n) return [];
  const columns = n <= 1 ? 1 : n <= 4 ? 2 : n <= 9 ? 3 : 4;
  const rows = Math.ceil(n / columns);
  const h = (at.h - gap * (rows - 1)) / rows;
  return slots.slice(0, n).map((slot, i) => {
    const row = Math.floor(i / columns);
    // The last row's tiles share its whole width
    const inRow = row + 1 === rows ? n - row * columns : columns;
    const w = (at.w - gap * (inRow - 1)) / inRow;
    return { slot, at: rect(at.x + (i % columns) * (w + gap), at.y + row * (h + gap), w, h), radius, text: letters };
  });
}

/** All around these. */
function around(list) {
  if (!list.length) return null;
  const x = Math.min.apply(null, list.map((r) => r.x));
  const y = Math.min.apply(null, list.map((r) => r.y));
  return rect(x, y, Math.max.apply(null, list.map((r) => r.x + r.w)) - x, Math.max.apply(null, list.map((r) => r.y + r.h)) - y);
}

const meet = (a, b) => !!a && !!b && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;

/** How high a row of controllers is for the width of one: the highest shape, and the name under it. */
const PAD_HIGH = 0.84;
const PAD_NAME = 0.24;
const PAD_GAP = 14;

/**
 * Where everything goes in the picture, in its own pixels (1920 x 1080 or 1080 x 1920).
 * @param {object} look usualLook()
 * @param {{gameWidth: number, gameHeight: number, people: Array<{slot: number, pad?: object}>, cams: number[]}} clip
 *   everybody in it (without those left out, oneself first), and the slots with a webcam
 * @returns {{width, height, game, part, backdrop, tiles, pads, names, mark, text, camBox, padBox}} game: where the
 *   game is, part: which part of it (of 0 to 1 each way); tiles: the webcams ({slot, at, radius, text: the name's
 *   letters, 0 for none, pad: its controller's width, 0 for none}); pads: the row of controllers ({slot, at,
 *   text}); names: who is named in a row of their own; camBox, padBox: around what can be moved, null for nothing
 */
export function layOut(look, clip) {
  const upright = look.format === UPRIGHT;
  const W = upright ? 1080 : 1920;
  const H = upright ? 1920 : 1080;
  const slots = clip.people.map((p) => p.slot);
  const cams = clip.cams.filter((s) => hasOn(look, 'cam', s));
  const hasPad = clip.people.filter((p) => p.pad && hasOn(look, 'pad', p.slot)).map((p) => p.slot);
  // Whoever has nothing left in the clip is not named either
  const there = slots.filter((s) => hasOn(look, 'cam', s) || hasOn(look, 'pad', s) || hasOn(look, 'voice', s));
  const named = look.names !== NO_NAMES;
  const padsSize = look[padKey(look, 'padsSize')];
  const padsAt = look[padKey(look, 'padsAt')];
  const own = padsOnCams(look);
  const gw = clip.gameWidth || 1920;
  const gh = clip.gameHeight || 1080;
  const s = {
    width: W, height: H, game: rect(0, 0, W, H), part: rect(0, 0, 1, 1), backdrop: false, tiles: [], pads: [], names: null,
    mark: rect(0, 0, 0, upright ? 64 : 50), text: null, camBox: null, padBox: null,
  };
  let layout = look.layout;
  const friends = !cams.length && look.cams ? there.filter((x) => hasOn(look, 'cam', x)) : cams;
  if (upright && layout === FRIENDS && !friends.length) layout = GAME;
  // The row of controllers: how wide each is, and how high with its name
  let padsHigh = Infinity; // it may be no higher than that
  const padNames = named && !(upright && layout === GAME);
  const padHigh = PAD_HIGH + (padNames ? PAD_NAME : 0);
  const rowWidth = (n) => Math.min((upright ? 236 : 268) * padsSize, (W - 68 - PAD_GAP * (n - 1)) / n, padsHigh / padHigh);
  const rowHeight = (n) => rowWidth(n) * padHigh;

  // ---- the game: in this place, all of it or full, then zoomed
  const area = rect(0, 0, W, H);
  if (upright && layout === FRIENDS) area.h = Math.round(H * look.height);
  if (upright && layout === WHOLE) {
    s.backdrop = true;
    area.h = Math.min(1080 * gh / gw, H);
    area.y = (H - area.h) / 2;
  }
  const full = upright && layout !== WHOLE;
  const base = full ? Math.max(area.w / gw, area.h / gh) : Math.min(area.w / gw, area.h / gh);
  const iw = gw * base * look.zoom;
  const ih = gh * base * look.zoom;
  s.game = rect(0, 0, Math.min(area.w, iw), Math.min(area.h, ih));
  s.game.x = area.x + (area.w - s.game.w) / 2;
  s.game.y = area.y + (area.h - s.game.h) / 2;
  s.part.w = s.game.w / iw;
  s.part.h = s.game.h / ih;
  s.part.x = (1 - s.part.w) * clamp(look.x, 0, 1);
  s.part.y = (1 - s.part.h) * clamp(look.y, 0, 1);

  // ---- the webcams
  if (!upright) {
    const n = Math.min(cams.length, 12);
    if (n) {
      const columns = clamp(n <= 6 ? n : Math.floor((n + 1) / 2), 1, 6);
      const rows = Math.ceil(n / columns);
      const w = Math.min((columns <= 4 ? 307 : columns === 5 ? 260 : 228) * look.camsSize, (W - 62 - (columns - 1) * 19) / columns);
      const h = w * 9 / 16;
      const high = rows * h + (rows - 1) * 19;
      const left = look.camsAt % 3;
      const top = look.camsAt < 3 ? 28 : H - 28 - high;
      for (let i = 0; i < n; i++) {
        const row = Math.floor(i / columns);
        const inRow = Math.min(columns, n - row * columns);
        const wide = inRow * w + (inRow - 1) * 19;
        const x = left === 0 ? 31 : left === 1 ? (W - wide) / 2 : W - 31 - wide;
        s.tiles.push({ slot: cams[i], at: rect(x + (i % columns) * (w + 19), top + row * (h + 19), w, h), radius: 21, text: named ? clamp(23 * look.camsSize, 16, 32) : 0, pad: 0 });
      }
    }
  } else if (layout === FRIENDS) {
    s.tiles = grid(friends, rect(0, area.h + 8, W, H - area.h - 8), 8, 0, named ? 33 : 0, 12);
  } else if (layout === WHOLE) {
    // Half of the webcams above it, the others below
    const n = Math.min(cams.length, 8);
    const half = Math.floor((n + 1) / 2);
    const some = area.y >= 304; // room for any
    // The controllers' row stands at the edge, beyond the webcams: they share the space beside the game
    const shown = some ? cams.slice(0, n) : [];
    const inRow = hasPad.filter((slot) => !own || shown.indexOf(slot) < 0).length;
    if (some && inRow && (padsAt < 3 ? half : n - half)) padsHigh = (area.y - 88) * 0.45;
    const band = (list, onTop) => {
      if (!list.length || !some) return;
      // Between the mark's line, or the controllers, and the game
      const room = area.y - 34 - (inRow && onTop === padsAt < 3 ? 54 + rowHeight(inRow) : 150);
      const columns = list.length === 1 ? 1 : 2;
      const rows = Math.ceil(list.length / columns);
      const w = Math.min(480, (room - 26 * (rows - 1)) / rows * 1.6);
      const h = w / 1.6;
      list.forEach((slot, i) => {
        const row = Math.floor(i / columns);
        const inRow = Math.min(columns, list.length - row * columns);
        const left = (W - inRow * w - (inRow - 1) * 32) / 2;
        const y = onTop ? area.y - 34 - (rows - row) * h - (rows - 1 - row) * 26 : area.y + area.h + 34 + row * (h + 26);
        s.tiles.push({ slot, at: rect(left + (i - row * columns) * (w + 32), y, w, h), radius: 32, text: named ? 31 : 0 });
      });
    };
    band(cams.slice(0, half), true);
    band(cams.slice(half, n), false);
  }
  s.camBox = around(s.tiles.map((t) => t.at));

  // ---- the controllers: each on its player's webcam, the others in a row
  for (const t of s.tiles) t.pad = own && hasPad.indexOf(t.slot) >= 0 ? t.at.w * 0.37 * padsSize : 0;
  const row = hasPad.filter((slot) => !own || !s.tiles.some((t) => t.slot === slot)).slice(0, 16);
  if (row.length) {
    const gap = PAD_GAP;
    // In an upright clip with friends under the game they stand on the game
    const room = upright && layout === FRIENDS ? rect(0, 0, W, area.h) : rect(0, 0, W, H);
    const w = rowWidth(row.length);
    const h = rowHeight(row.length);
    const wide = row.length * w + gap * (row.length - 1);
    const place = padsAt % 3;
    const top = padsAt < 3;
    const box = rect(place === 0 ? 34 : place === 1 ? (W - wide) / 2 : W - 34 - wide, top ? room.y + 34 : room.y + room.h - 34 - h, wide, h);
    // Not over the webcams: under them, or above
    if (meet(box, s.camBox)) box.y = top ? s.camBox.y + s.camBox.h + 20 : s.camBox.y - 20 - h;
    row.forEach((slot, i) => s.pads.push({ slot, at: rect(box.x + i * (w + gap), box.y, w, h), text: padNames ? Math.max(13, w * 0.1) : 0 }));
    s.padBox = box;
  }

  // ---- whoever is not named at a webcam or a controller: in a row
  const at = s.tiles.filter((t) => t.text).map((t) => t.slot).concat(s.pads.filter((p) => p.text).map((p) => p.slot));
  const rest = named && !(upright && layout !== GAME) ? there.filter((x) => at.indexOf(x) < 0) : [];
  if (rest.length) {
    const letters = upright ? 36 : 30;
    const line = rect(upright ? 43 : 35, upright ? 54 : 32, W - (upright ? 86 : 70), letters * 1.85);
    for (const b of [s.camBox, s.padBox]) if (meet(line, b)) line.y = b.y + b.h + 24;
    s.names = { slots: rest, at: line, text: letters };
  }

  // ---- the mark in a corner that is free, the text where nothing else is
  const blocks = [s.camBox, s.padBox, s.names && s.names.at].filter(Boolean);
  const mh = s.mark.h;
  const mw = mh * 7.4;
  const left = upright ? 43 : 35;
  const edge = upright && layout === FRIENDS ? rect(0, 0, W, area.h) : rect(0, 0, W, H);
  const low = edge.y + edge.h - (upright && layout !== FRIENDS ? 54 : upright ? 34 : 32) - mh;
  const high = upright ? 54 : 32;
  const corners = [[left, low], [left, high], [W - left - mw, low], [W - left - mw, high]];
  if (upright && layout === WHOLE) corners.unshift([left, high]);
  if (s.padBox) corners.push([left, s.padBox.y - mh - 24], [left, s.padBox.y + s.padBox.h + 20]);
  const free = corners.find((c) => c[1] >= 0 && c[1] + mh <= H && !blocks.some((b) => meet(rect(c[0], c[1], mw, mh), b))) || corners[0];
  s.mark.x = free[0];
  s.mark.y = free[1];
  s.mark.w = mw;
  if (look.text) {
    const on = upright && layout === GAME ? rect(0, 0, W, H) : s.game;
    let from = on.y;
    let to = on.y + on.h;
    for (const b of blocks.concat(look.mark ? [s.mark] : [])) {
      const middle = b.y + b.h / 2;
      if (b.y + b.h <= on.y || b.y >= on.y + on.h) continue;
      if (middle < on.y + on.h * 0.4) from = Math.max(from, b.y + b.h);
      else if (middle > on.y + on.h * 0.6) to = Math.min(to, b.y);
    }
    s.text = { x: W / 2, from: from + 16, to: Math.max(to - 16, from + 60), w: W * 0.92, size: upright ? 104 : 96 };
  }
  s.layout = upright ? layout : -1;
  return s;
}

// ------------------------------------------------------------------ what there is at a moment

/** The index of the last entry at or before `ms` in a flat list of `step` numbers each, the first its time; -1. */
function lastBefore(list, step, ms) {
  let low = 0;
  let high = list.length / step;
  while (low < high) {
    const mid = (low + high) >> 1;
    if (list[mid * step] <= ms) low = mid + 1;
    else high = mid;
  }
  return low - 1;
}

/** How many numbers a controller's state is in `info.presses`: ms, buttons, l2, r2, lx, ly, rx, ry (-127 to 127). */
export const PRESS = 8;

/**
 * Everything over the game of one clip. `info`:
 *   {gameWidth, gameHeight, startMs, cams: [slot],
 *    people: [{slot, name, plate, pad: null or what drawPad() takes, with its slot}],
 *    talk: [ms, slots' bits, ...], presses: {slot: [ms, buttons, l2, r2, lx, ly, rx, ry, ...]},
 *    emotes: [{ms, slot, pack, index, id}], entrances: [{ms, slot, entrance, name, seed}]}
 * `art`, what it is drawn with (each null while it is not here):
 *   face(slot), cam(slot): pictures, the webcam's of this moment; icon(); sprite(pad, name), padFile(pad, folder,
 *   file): paddraw.js; plate(id): the nameplate's pictures (nameplates.js drawFrame); emote(pack, id); entrance(id, piece),
 *   entranceFont(id)
 */
export class ClipOver {
  constructor(info) {
    this.info = info;
    this.who = {};
    for (const p of info.people) this.who[p.slot] = p;
  }

  layOut(look) {
    return layOut(look, this.info);
  }

  /** What one takes hold of at a point of the picture (its own pixels) at `ms`: {what: "added", index}, "pads", "cams" or "game". */
  at(look, x, y, ms) {
    const s = this.layOut(look);
    for (let i = look.added.length - 1; i >= 0; i--) {
      if (!this.shows(look.added[i], ms)) continue;
      const r = addedSize(s, look.added[i]) / 2;
      if (Math.abs(x - look.added[i].x * s.width) < r && Math.abs(y - look.added[i].y * s.height) < r) return { what: 'added', index: i };
    }
    const inside = (b) => b && x > b.x - 16 && x < b.x + b.w + 16 && y > b.y - 16 && y < b.y + b.h + 16;
    if (inside(s.padBox)) return { what: 'pads', index: -1 };
    if (look.format === WIDE && inside(s.camBox)) return { what: 'cams', index: -1 };
    return { what: 'game', index: -1 };
  }

  /** Whether an added emote is in the picture at `ms` (the clip's own clock). */
  shows(e, ms) {
    const t = (ms - this.info.startMs - e.ms) / 1000;
    return t >= 0 && t < EMOTE_SECONDS;
  }

  /** The box around what is taken hold of (at()), in the picture's own pixels; null for what is not there now. */
  box(look, what, index, ms) {
    const s = this.layOut(look);
    const e = what === 'added' ? look.added[index] : null;
    if (what === 'added' && (!e || !this.shows(e, ms))) return null;
    if (e) {
      const size = addedSize(s, e);
      return rect(e.x * s.width - size / 2, e.y * s.height - size / 2, size, size);
    }
    return what === 'pads' ? s.padBox : what === 'cams' && look.format === WIDE ? s.camBox : null;
  }

  /** The game moved by (dx, dy) of the picture's own pixels, from where it was (x, y of a look). */
  moveGame(look, x, y, dx, dy) {
    const s = this.layOut(look);
    const overW = s.game.w / s.part.w - s.game.w;
    const overH = s.game.h / s.part.h - s.game.h;
    look.x = overW > 1 ? clamp(x - dx / overW, 0, 1) : x;
    look.y = overH > 1 ? clamp(y - dy / overH, 0, 1) : y;
  }

  /** Whether there is more of the game than shows: {x, y}, sideways and up or down. */
  canMoveGame(look) {
    const { part } = this.layOut(look);
    return { x: part.w < 0.999, y: part.h < 0.999 };
  }

  /** What was thrown and who came in so that some of it shows at `ms`. */
  thrown(ms, look) {
    const out = { emotes: [], entrance: null };
    if (look.emotes) {
      this.info.emotes.forEach((e, i) => {
        const t = (ms - e.ms) / 1000;
        if (t >= 0 && t < EMOTE_SECONDS && this.who[e.slot]) out.emotes.push({ e, t, lane: LANES[i % LANES.length] });
      });
    }
    if (look.entrances) {
      // One after another, as in the session
      let free = -Infinity;
      for (const e of this.info.entrances) {
        const from = Math.max(e.ms, free);
        free = from + ENTRANCE_SECONDS * 1000;
        const t = (ms - from) / 1000;
        if (t >= 0 && t < ENTRANCE_SECONDS && this.who[e.slot]) out.entrance = { e, t };
      }
    }
    return out;
  }

  /** Every sound of them between two moments: {ms, pack, id} of an emote, {ms, entrance} of an entrance. */
  sounds(look) {
    const out = [];
    const add = (ms, pack, index) => {
      const known = emoteOf(pack, index);
      if (known) out.push({ ms, pack, id: known.emote.id, entrance: '' });
    };
    if (look.emotes) for (const e of this.info.emotes) if (this.who[e.slot]) add(e.ms, e.pack, e.index);
    for (const e of look.added) add(this.info.startMs + e.ms, e.pack, e.index);
    if (look.entrances) {
      let free = -Infinity;
      for (const e of this.info.entrances) {
        const from = Math.max(e.ms, free);
        free = from + ENTRANCE_SECONDS * 1000;
        if (this.who[e.slot]) out.push({ ms: from, pack: '', id: '', entrance: e.entrance });
      }
    }
    return out;
  }

  state(slot, ms) {
    const list = this.info.presses[slot];
    const i = list ? lastBefore(list, PRESS, ms) : -1;
    if (i < 0) return PAD_AT_REST;
    const k = i * PRESS;
    return { buttons: list[k + 1], l2: list[k + 2], r2: list[k + 3], lx: list[k + 4] / 127, ly: list[k + 5] / 127, rx: list[k + 6] / 127, ry: list[k + 7] / 127 };
  }

  /**
   * One moment (of the clip's own clock) over the game, which is drawn already. The context is scaled by `scale`
   * (the picture's own pixels to the canvas's). `from`: where the video begins, for a text of its first seconds.
   */
  draw(ctx, ms, look, scale, art, from) {
    const s = this.layOut(look);
    const i = lastBefore(this.info.talk, 2, ms);
    const bits = i >= 0 ? this.info.talk[i * 2 + 1] : 0;
    const m = {
      ms, look, scale, art, talks: (slot) => slot < 32 && ((bits >>> slot) & 1) === 1,
      // A nameplate moves on with the clip
      time: STILL + Math.max(0, ms - this.info.startMs) / 1000,
    };
    for (const t of s.tiles) this.tile(ctx, m, t);
    for (const p of s.pads) {
      const who = this.who[p.slot];
      const w = p.at.w;
      const high = w * padRatio(who.pad);
      drawPad(ctx, who.pad, this.state(p.slot, ms), p.at.x, p.at.y + w * PAD_HIGH - high, w, art);
      if (p.text) {
        const wide = this.chipWidth(ctx, m, who, p.text, w);
        this.chip(ctx, m, who, p.at.x + (w - wide) / 2, p.at.y + w * PAD_HIGH + p.text * 0.32, p.text, w);
      }
    }
    if (s.names) {
      let x = s.names.at.x;
      for (const slot of s.names.slots) {
        const who = this.who[slot];
        if (!who.name) continue;
        const wide = this.chipWidth(ctx, m, who, s.names.text, s.names.at.w);
        if (x + wide > s.names.at.x + s.names.at.w) break;
        this.chip(ctx, m, who, x, s.names.at.y, s.names.text, s.names.at.w);
        x += wide + s.names.text * 0.6;
      }
    }
    const now = this.thrown(ms, look);
    if (now.entrance) this.entrance(ctx, m, s.game, now.entrance);
    for (const e of now.emotes) this.emote(ctx, m, s.game, e);
    if (s.text && (!look.textFirst || ms - from < TEXT_SECONDS * 1000)) this.text(ctx, look, s.text, look.textFirst ? clamp((TEXT_SECONDS * 1000 - (ms - from)) / 250, 0, 1) : 1);
    for (const e of look.added) {
      const t = (ms - this.info.startMs - e.ms) / 1000;
      const known = t >= 0 && t < EMOTE_SECONDS ? emoteOf(e.pack, e.index) : null;
      if (!known) continue;
      const lift = floatFrame(t);
      const size = addedSize(s, e);
      ctx.save();
      ctx.globalAlpha *= lift.o;
      drawEmote(ctx, e.pack, known.emote.id, Math.round(e.ms), t, e.x * s.width, e.y * s.height, size * lift.s, art.emote(e.pack, known.emote.id));
      ctx.restore();
    }
    if (look.mark) this.mark(ctx, m, s.mark);
  }

  // ---------------------------------------------------------------- its pieces

  tile(ctx, m, tile) {
    const { x, y, w, h } = tile.at;
    const who = this.who[tile.slot];
    const talks = m.talks(tile.slot);
    const cam = hasOn(m.look, 'cam', tile.slot) ? m.art.cam(tile.slot) : null;
    ctx.save();
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, tile.radius);
    ctx.clip();
    if (cam) {
      // The whole tile full, the middle of the webcam's picture
      const want = w / h;
      const have = cam.width / cam.height;
      const cw = want < have ? cam.height * want : cam.width;
      const ch = want < have ? cam.height : cam.width / want;
      ctx.drawImage(cam, (cam.width - cw) / 2, (cam.height - ch) / 2, cw, ch, x, y, w, h);
    } else {
      // No webcam at this moment: the player's own picture, or the name's first letter
      const ground = ctx.createLinearGradient(x, y, x + w, y + h);
      ground.addColorStop(0, '#2b215c');
      ground.addColorStop(1, '#181234');
      ctx.fillStyle = ground;
      ctx.fillRect(x, y, w, h);
      this.face(ctx, m, who, x + w / 2, y + h / 2, Math.min(w, h) * 0.23);
    }
    ctx.restore();
    if (talks) {
      const line = Math.max(2, w * 0.012);
      ctx.strokeStyle = SPEAKING;
      ctx.lineWidth = line;
      ctx.beginPath();
      ctx.roundRect(x + line / 2, y + line / 2, w - line, h - line, tile.radius);
      ctx.stroke();
    }
    if (tile.pad) {
      const high = tile.pad * padRatio(who.pad);
      drawPad(ctx, who.pad, this.state(tile.slot, m.ms), x + w - tile.pad - w * 0.02, y + h - high - h * 0.03, tile.pad, m.art);
    }
    if (tile.text && who.name) {
      const t = tile.text;
      this.chip(ctx, m, who, x + t * 0.5, y + h - t * 0.5 - t * 1.85, t, w - t - (tile.pad ? tile.pad + w * 0.02 : 0));
    }
  }

  /** A player's picture, or the first letter of the name. */
  face(ctx, m, who, cx, cy, r) {
    const face = m.art.face(who.slot);
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.clip();
    if (face) ctx.drawImage(face, cx - r, cy - r, r * 2, r * 2);
    else {
      ctx.fillStyle = '#7a3cf5';
      ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
      ctx.fillStyle = '#ffffff';
      ctx.font = `800 ${r * 0.92}px ${FONT}`;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(who.name ? Array.from(who.name)[0].toUpperCase() : '?', cx, cy + r * 0.05);
    }
    ctx.restore();
  }

  plateOf(m, who) {
    return m.look.names === PLATES && who.plate ? nameplateOf(who.plate) : null;
  }

  /** The room a chip has beside the name: before the picture, the picture, behind it, at the end. */
  chipParts(m, who, t) {
    const ring = !!this.plateOf(m, who);
    return { before: t * (ring ? 0.5 : 0.32), face: t * 1.25, gap: t * (ring ? 0.62 : 0.42), end: t * 0.7 };
  }

  chipName(ctx, m, who, t, most) {
    const p = this.chipParts(m, who, t);
    ctx.font = `800 ${t}px ${FONT}`;
    const room = most - p.before - p.face - p.gap - p.end;
    if (ctx.measureText(who.name).width <= room) return who.name;
    const letters = Array.from(who.name);
    while (letters.length > 1 && ctx.measureText(letters.join('') + '…').width > room) letters.pop();
    return letters.join('') + '…';
  }

  chipWidth(ctx, m, who, t, most) {
    const p = this.chipParts(m, who, t);
    const name = this.chipName(ctx, m, who, t, most);
    return p.before + p.face + p.gap + ctx.measureText(name).width + p.end;
  }

  /** The picture and the name, `t` the letters' height: in the player's nameplate, or plain. */
  chip(ctx, m, who, x, y, t, most) {
    const p = this.chipParts(m, who, t);
    const name = this.chipName(ctx, m, who, t, most);
    const h = t * 1.85;
    const w = p.before + p.face + p.gap + ctx.measureText(name).width + p.end;
    const plate = this.plateOf(m, who);
    const talks = m.talks(who.slot);
    ctx.fillStyle = PLATE;
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, h / 2);
    ctx.fill();
    const r = p.face / 2;
    const cx = x + p.before + r;
    const cy = y + h / 2;
    this.face(ctx, m, who, cx, cy, r);
    if (plate) drawFrame(ctx, plate, cx, cy, r, m.time, m.art.plate(who.plate), m.scale);
    else if (talks) {
      ctx.strokeStyle = SPEAKING;
      ctx.lineWidth = t * 0.12;
      ctx.beginPath();
      ctx.arc(cx, cy, r, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.font = `800 ${t}px ${FONT}`;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    fillName(ctx, plate, name, x + p.before + p.face + p.gap, cy + t * 0.04, talks ? '#7ff0c3' : '#ffffff');
  }

  /** Somebody's emote over the game, their name under it, as in the session. */
  emote(ctx, m, game, thrown) {
    const { e, t, lane } = thrown;
    const known = emoteOf(e.pack, e.index);
    if (!known) return;
    const size = clamp(Math.min(game.h, game.w) * 0.16, 96, 190);
    const lift = floatFrame(t);
    const cx = game.x + game.w * lane;
    const cy = game.y + game.h * 0.5 + lift.y * size;
    ctx.save();
    ctx.globalAlpha *= lift.o;
    ctx.translate(cx, cy);
    ctx.scale(lift.s, lift.s);
    drawEmote(ctx, e.pack, known.emote.id, (e.id * 7919 + e.slot * 131) | 0, t, 0, 0, size, m.art.emote(e.pack, known.emote.id));
    const name = this.who[e.slot].name;
    if (name && m.look.names !== NO_NAMES && lift.label > 0.01) {
      const f = size * 0.135;
      ctx.globalAlpha *= lift.label;
      ctx.font = `800 ${f}px ${FONT}`;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      const w = ctx.measureText(name).width + f * 2.9;
      const h = f * 2;
      const y = size / 2 + f * 0.75;
      ctx.fillStyle = PLATE;
      ctx.beginPath();
      ctx.roundRect(-w / 2, y, w, h, h / 2);
      ctx.fill();
      ctx.fillStyle = known.emote.color;
      ctx.beginPath();
      ctx.arc(-w / 2 + f, y + h / 2, f * 0.27, 0, Math.PI * 2);
      ctx.fill();
      ctx.fillStyle = '#ffffff';
      ctx.fillText(name, -w / 2 + f * 1.8, y + h / 2 + f * 0.04);
    }
    ctx.restore();
  }

  /** Somebody came in: their entrance over the game. */
  entrance(ctx, m, game, now) {
    const { e, t } = now;
    const who = this.who[e.slot];
    ctx.save();
    ctx.beginPath();
    ctx.rect(game.x, game.y, game.w, game.h);
    ctx.clip();
    ctx.translate(game.x, game.y);
    drawEntrance(ctx, entranceFrame(e.entrance, t, e.seed || 0, e.name || who.name || '', ACCENTS[e.slot % ACCENTS.length]), {
      w: game.w, h: game.h, u: Math.min(game.h * 0.08, game.w / 7.4), atY: 0.3, name: e.name || who.name || '', picture: m.art.face(e.slot),
      pixelArt: e.entrance === 'pixel', art: (piece) => m.art.entrance(e.entrance, piece), lookFont: m.art.entranceFont(e.entrance),
    });
    ctx.restore();
  }

  /** The player's own line: large, white, with a dark edge, on as few lines as it needs. */
  text(ctx, look, box, o) {
    let { size } = box;
    const words = look.text.trim().split(/\s+/);
    let lines = [];
    for (let round = 0; round < 6; round++) {
      ctx.font = `900 ${size}px ${FONT}`;
      lines = [];
      let line = '';
      for (const word of words) {
        const longer = line ? line + ' ' + word : word;
        if (line && ctx.measureText(longer).width > box.w) {
          lines.push(line);
          line = word;
        } else line = longer;
      }
      if (line) lines.push(line);
      const widest = Math.max.apply(null, lines.map((l) => ctx.measureText(l).width));
      if (widest <= box.w && lines.length * size * 1.14 <= box.to - box.from) break;
      size *= 0.8;
    }
    const high = lines.length * size * 1.14;
    const top = box.from + (box.to - box.from - high) * [0.06, 0.5, 0.94][look.textAt];
    ctx.save();
    ctx.globalAlpha *= o;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.lineJoin = 'round';
    ctx.lineWidth = size * 0.17;
    ctx.strokeStyle = '#0a0718';
    ctx.fillStyle = '#ffffff';
    lines.forEach((line, i) => ctx.strokeText(line, box.x, top + (i + 0.5) * size * 1.14));
    lines.forEach((line, i) => ctx.fillText(line, box.x, top + (i + 0.5) * size * 1.14));
    ctx.restore();
  }

  mark(ctx, m, { x, y, h }) {
    const icon = m.art.icon();
    if (icon) ctx.drawImage(icon, x, y, h, h);
    ctx.font = `800 ${h * 0.58}px ${FONT}`;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = 'rgba(0, 0, 0, 0.51)';
    ctx.fillText('controltogether.com', x + h * 1.28, y + h / 2 + h * 0.035);
    ctx.fillStyle = 'rgba(255, 255, 255, 0.94)';
    ctx.fillText('controltogether.com', x + h * 1.28, y + h / 2);
  }
}

/** An emote of one's own into the clip at `ms` (from its beginning), in the middle of the game. Its index, or -1 for too many. */
export function addEmote(look, pack, index, ms) {
  if (look.added.length >= MOST_ADDED) return -1;
  look.added.push({ pack, index, ms: Math.max(0, Math.round(ms)), x: 0.5, y: look.format === UPRIGHT && look.layout !== GAME ? 0.32 : 0.45, size: 1 });
  return look.added.length - 1;
}

/** Where the six places (0 to 5) are for an added emote: its middle, of the whole picture. */
export function spotOf(place) {
  return { x: [0.18, 0.5, 0.82][place % 3], y: place < 3 ? 0.25 : 0.75 };
}

/** An added emote's size in the picture's own pixels. */
export function addedSize(s, e) {
  return Math.min(s.width, s.height) * 0.24 * e.size;
}
