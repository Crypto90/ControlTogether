// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Nameplates (docs/controller-skins.md "Nameplates"): a frame around a player's picture and the
// colour of their name, together, as everybody sees them: in the friends list, at the players in a
// session, on the pictures of a game night. Which nameplates there are comes from the looks server's
// list (`plates`: a few numbers each: the ring's colours, its light, the name's colours); what
// decorates a ring is a picture the project drew, in a signed file of the looks server (platesart.js,
// coplay/nameplateart.h), not part of the open source. Here only the drawing of the two together, the
// same in every app, so that a nameplate is a few bytes on the wire, never a picture.
//
// drawFrame(ctx, plate, cx, cy, r, t, art, scale): the frame around a picture of radius r at (cx, cy),
// t seconds into its motion (STILL for a still picture), with its decoration's pictures `art` once they
// are here (the ring alone until then); fillName(ctx, plate, text, x, y): the name in its colours.
// Only what the browser's canvas and the app's QML Canvas both draw alike, in JavaScript the app's
// engine reads too (no spread of objects or arguments): the app loads this very file
// (gui/src/qml/controls/nameplates.mjs, a copy word for word: test/web/nameplates.test.mjs).

/** The moment a still frame shows (its decoration's still picture is drawn at it). */
export const STILL = 0.6;

/** How much bigger than the picture the canvas of a frame is: room for what decorates the ring. */
export const ROOM = 4.2;

/** The apps' own nameplates: none any more; every one comes from the looks server's list. */
export const NAMEPLATES = {};

/**
 * The nameplates the looks server listed (`plates`, server/looks/README.md): id -> {name, ring (the
 * frame's colours, clockwise from the top), glow (its light), text (the name's colours, left to
 * right), accent (colours of its own), style ('' or 'squares': a ring of little squares in the accent
 * colours instead of a line), art (the version of its decoration's pictures, 0: none), look (the
 * stream look whose full set it belongs to), exclusive (never sold: earned, as Kindred)}.
 */
const SERVED = {};

/** A list of nameplates from the looks server (its `plates`), checked, added to those known here. */
export function addPlates(list) {
  // The app hands over its C++ lists as Qt's sequences: not arrays (Array.isArray is false), but with a
  // length and indices; anything else is no list
  const listOf = (v) => (Array.isArray(v) ? v : v && typeof v === 'object' && typeof v.length === 'number' ? Array.from(v) : []);
  const colour = (c) => typeof c === 'string' && (/^#[0-9a-f]{6}$/i.test(c) || /^rgba\(\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*(0|1|0?\.\d+)\s*\)$/.test(c));
  const colours = (v, most) => listOf(v).filter(colour).slice(0, most);
  let added = 0;
  for (const p of listOf(list)) {
    if (!p || typeof p !== 'object' || typeof p.id !== 'string' || !/^[a-z0-9][a-z0-9-]{0,31}$/.test(p.id)) continue;
    const ring = colours(p.ring, 8);
    const text = colours(p.text, 3);
    if (ring.length < 2 || text.length < 2 || !colour(p.glow)) continue;
    const accent = colours(p.accent, 6);
    const plate = {
      name: typeof p.name === 'string' && p.name.trim() ? p.name.trim().slice(0, 40) : p.id,
      ring, glow: p.glow, text,
      accent: accent.length ? accent : [ring[0]],
      // A style this version does not know: the plain ring
      style: p.style === 'squares' ? 'squares' : '',
      art: Number.isInteger(p.art) && p.art > 0 ? p.art : 0,
    };
    if (typeof p.look === 'string' && /^[a-z0-9][a-z0-9-]{0,39}$/.test(p.look)) plate.look = p.look;
    if (p.earned === true) plate.exclusive = true;
    SERVED[p.id] = plate;
    added++;
  }
  return added;
}

let platesRead = null;

/**
 * addPlates() of a list that changes only with its `revision` (the app's, LiveSkins' platesRevision): `list()` is
 * asked for it only when the revision is new, as reading the app's list copies all of it, and every nameplate drawn
 * asks. How many were added.
 */
export function addPlatesOf(revision, list) {
  if (revision === platesRead) return 0;
  platesRead = revision;
  return addPlates(list());
}

/** Every nameplate known here: those the looks server listed. */
export function allPlates() {
  return Object.assign({}, SERVED);
}

/** Whether a nameplate is sold (on Ko-fi), not only earned (Kindred). */
export function sold(id) {
  return Object.prototype.hasOwnProperty.call(SERVED, id) && !SERVED[id].exclusive;
}

/** A nameplate by its id (as the looks server listed it), or null. */
export function nameplateOf(id) {
  if (typeof id !== 'string') return null;
  return Object.prototype.hasOwnProperty.call(SERVED, id) ? Object.assign({ id }, SERVED[id]) : null;
}

/** A gradient round (cx, cy) from `start` (the browser's conic one; the app's QML Canvas: its conical one). */
function roundGradient(ctx, start, cx, cy, rr) {
  if (typeof ctx.createConicGradient === 'function') return ctx.createConicGradient(start, cx, cy);
  if (typeof ctx.createConicalGradient === 'function') return ctx.createConicalGradient(cx, cy, -start);
  return ctx.createLinearGradient(cx - rr, cy - rr, cx + rr, cy + rr);
}

/**
 * The decoration's picture at t, centred on (cx, cy) for a picture of radius r: the still one at
 * STILL, else the frame of the moving sheet whose radius suits `r * scale` (the device pixels) best,
 * the large one only once it is here. `art` = {still, small, large}, each {img (what ctx.drawImage
 * takes: an image in a browser, a loaded URL in the app's Canvas), r, and for a sheet cell, cols,
 * frames, fps, loop}.
 */
export function drawArt(ctx, art, cx, cy, r, t, scale) {
  if (!art) return;
  const box = r * ROOM;
  const s = art.still;
  const moving = t !== STILL && art.small && art.small.img;
  if (!moving) {
    if (s && s.img) ctx.drawImage(s.img, cx - box / 2, cy - box / 2, box, box);
    return;
  }
  const want = r * (scale || 1);
  const sheet = art.large && art.large.img && want > art.small.r * 1.2 ? art.large : art.small;
  const n = sheet.frames;
  const loop = sheet.loop;
  // (a hair over, so that a moment on a frame's edge is that frame, never the one before)
  let i = Math.floor(((((t - STILL) % loop) + loop) % loop) * sheet.fps + 1e-6);
  if (i >= n) i = n - 1;
  if (i < 0) i = 0;
  const sx = (i % sheet.cols) * sheet.cell;
  const sy = Math.floor(i / sheet.cols) * sheet.cell;
  ctx.drawImage(sheet.img, sx, sy, sheet.cell, sheet.cell, cx - box / 2, cy - box / 2, box, box);
}

/**
 * The frame around a picture of radius `r` at (cx, cy), `t` seconds into its motion (STILL for a
 * still picture): a ring in the nameplate's colours with its light, and its decoration's pictures
 * (`art`, once here) over it; `scale` the device pixels a pixel, to pick the sharper sheet.
 */
export function drawFrame(ctx, plate, cx, cy, r, t, art, scale) {
  if (!plate) return;
  if (t === undefined) t = STILL;
  const w = Math.max(3, r * 0.16);
  const rr = r + w * 0.55;
  ctx.save();
  if (plate.style === 'squares') {
    // A ring of little squares in its colours, moving round, as a game of old drew one
    const n = Math.max(16, Math.round(r * 0.9));
    ctx.shadowColor = plate.glow;
    ctx.shadowBlur = r * 0.25;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2;
      ctx.fillStyle = plate.accent[(i + Math.floor(t * 6)) % plate.accent.length];
      const s = w * 0.95;
      ctx.fillRect(Math.round(cx + Math.cos(a) * rr - s / 2), Math.round(cy + Math.sin(a) * rr - s / 2), s, s);
    }
  } else {
    // The ring, in its colours, turning slowly, with its light behind it
    ctx.shadowColor = plate.glow;
    ctx.shadowBlur = r * 0.45;
    const g = roundGradient(ctx, -Math.PI / 2 + t * 0.6, cx, cy, rr);
    plate.ring.forEach((c, i) => g.addColorStop(i / (plate.ring.length - 1), c));
    ctx.strokeStyle = g;
    ctx.lineWidth = w;
    ctx.beginPath();
    ctx.arc(cx, cy, rr, 0, Math.PI * 2);
    ctx.stroke();
  }
  ctx.shadowBlur = 0;
  ctx.restore();
  if (art) {
    ctx.save();
    drawArt(ctx, art, cx, cy, r, t, scale);
    ctx.restore();
  }
}

/** The name in its nameplate's colours (or plain `fallback`), set already in ctx.font, at (x, y). */
export function fillName(ctx, plate, text, x, y, fallback = '#f3f1ff') {
  if (!plate) {
    ctx.fillStyle = fallback;
    ctx.fillText(text, x, y);
    return;
  }
  const w = ctx.measureText(text).width;
  const left = ctx.textAlign === 'center' ? x - w / 2 : ctx.textAlign === 'right' ? x - w : x;
  const g = ctx.createLinearGradient(left, 0, left + w, 0);
  plate.text.forEach((c, i) => g.addColorStop(plate.text.length === 1 ? 0 : i / (plate.text.length - 1), c));
  ctx.save();
  ctx.shadowColor = plate.glow;
  ctx.shadowBlur = 10;
  ctx.fillStyle = g;
  ctx.fillText(text, x, y);
  ctx.restore();
}
