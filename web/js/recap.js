// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The pictures of a game night (docs/supporters.md "After a good session"), to keep or to share,
// 1080 x 1350 each (4:5, as a post wants it): the game card (the game as it was, its name, the
// evening and its length) and a card for each of the evening's highlights (highlights.js: the
// moment everybody laughed, the wildest minute, everybody cheering), both with everybody's picture
// and controller in their look (padcanvas.js) and where ControlTogether is. Drawn here for the page
// and the phone apps (their web view), and by the app's GameNightPicture.qml the same way.

import { padCanvas } from './padcanvas.js';
import { drawFrame, fillName, nameplateOf } from './nameplates.js';
import { plateArtReady } from './platesart.js';

export const RECAP_W = 1080;
export const RECAP_H = 1350;

const GROUND = '#0c0a1d';
const TEXT = '#f3f1ff';
const SOFT = '#b9b4d6';
const BRAND_FROM = '#8c52ff';
const BRAND_TO = '#f0469b';
const FONT = '"Plus Jakarta Sans", system-ui, -apple-system, "Segoe UI", Roboto, sans-serif';

/** "1 h 42 min" / "45 min" / "2 h". */
export function lengthText(minutes) {
  const m = Math.max(1, Math.round(Number(minutes) || 0));
  const h = Math.floor(m / 60);
  const r = m % 60;
  return h ? (r ? `${h} h ${r} min` : `${h} h`) : `${m} min`;
}

/** "Friday, 12 December" in the browser's words. */
export function dayText(when, locale = undefined) {
  try {
    return new Intl.DateTimeFormat(locale, { weekday: 'long', day: 'numeric', month: 'long' }).format(when);
  } catch (e) {
    return '';
  }
}

let fontLoad = null;
/** The page's own type (fonts/PlusJakartaSans.ttf), once: the picture is set in it wherever it is drawn. */
function brandFont() {
  if (!fontLoad) {
    fontLoad = (async () => {
      if (typeof FontFace !== 'function' || !document.fonts) return;
      const has = [...document.fonts].some((f) => f.family.replace(/"/g, '') === 'Plus Jakarta Sans');
      if (!has) {
        const face = new FontFace('Plus Jakarta Sans', `url(${new URL('../fonts/PlusJakartaSans.ttf', import.meta.url)})`,
          { weight: '200 800' });
        document.fonts.add(await face.load());
      }
      await Promise.all([document.fonts.load(`800 72px ${FONT}`), document.fonts.load(`600 30px ${FONT}`)]);
    })().catch(() => {});
  }
  return fontLoad;
}

function roundRect(ctx, x, y, w, h, r) {
  ctx.beginPath();
  ctx.moveTo(x + r, y);
  ctx.arcTo(x + w, y, x + w, y + h, r);
  ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r);
  ctx.arcTo(x, y, x + w, y, r);
  ctx.closePath();
}

/** An image drawn to fill the box, cut to it (object-fit: cover). */
function cover(ctx, img, x, y, w, h) {
  const iw = img.naturalWidth || img.videoWidth || img.width;
  const ih = img.naturalHeight || img.videoHeight || img.height;
  if (!iw || !ih) return;
  const s = Math.max(w / iw, h / ih);
  const sw = w / s;
  const sh = h / s;
  ctx.drawImage(img, (iw - sw) / 2, (ih - sh) / 2, sw, sh, x, y, w, h);
}

/** Text cut with "…" to fit `max` pixels. */
function fit(ctx, text, max) {
  let t = String(text || '');
  if (ctx.measureText(t).width <= max) return t;
  while (t.length > 1 && ctx.measureText(t + '…').width > max) t = t.slice(0, -1);
  return t + '…';
}

function initials(name) {
  const t = String(name || '?').trim();
  return (t[0] || '?').toUpperCase();
}

function loadImage(src) {
  return new Promise((resolve) => {
    if (!src) return resolve(null);
    const img = new Image();
    img.onload = () => resolve(img);
    img.onerror = () => resolve(null);
    img.src = src;
  });
}

/** Where each of n people stands: centred, as wide as there is room for. */
function places(n, width, slot) {
  const gap = n > 4 ? 18 : 40;
  const total = n * slot + (n - 1) * gap;
  const start = (width - total) / 2;
  return Array.from({ length: n }, (_, i) => start + i * (slot + gap));
}

/** The ground: the brand's night, a glow of each of its colours. */
function ground(ctx) {
  ctx.fillStyle = GROUND;
  ctx.fillRect(0, 0, RECAP_W, RECAP_H);
  const glow = (x, y, r, colour) => {
    const g = ctx.createRadialGradient(x, y, 0, x, y, r);
    g.addColorStop(0, colour);
    g.addColorStop(1, 'rgba(12, 10, 29, 0)');
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, RECAP_W, RECAP_H);
  };
  glow(140, 760, 620, 'rgba(140, 82, 255, 0.30)');
  glow(980, 1180, 560, 'rgba(240, 70, 155, 0.22)');
}

/** A picture of the game in a box with round corners, darker towards its lower edge; the brand's colours without one. */
function gamePicture(ctx, frame, x, y, w, h, r, shadeFrom = 0.45) {
  ctx.save();
  roundRect(ctx, x, y, w, h, r);
  ctx.clip();
  const band = ctx.createLinearGradient(0, y, 0, y + h);
  band.addColorStop(0, BRAND_FROM);
  band.addColorStop(1, BRAND_TO);
  ctx.fillStyle = band;
  ctx.fillRect(x, y, w, h);
  if (frame) cover(ctx, frame, x, y, w, h);
  const shade = ctx.createLinearGradient(0, y + h * shadeFrom, 0, y + h);
  shade.addColorStop(0, 'rgba(6, 5, 16, 0)');
  shade.addColorStop(1, 'rgba(6, 5, 16, 0.85)');
  ctx.fillStyle = shade;
  ctx.fillRect(x, y, w, h);
  ctx.restore();
  ctx.strokeStyle = 'rgba(255, 255, 255, 0.12)';
  ctx.lineWidth = 2;
  roundRect(ctx, x + 1, y + 1, w - 2, h - 2, r - 1);
  ctx.stroke();
}

/** A rounded label: "PS5", or a highlight's star and time on the brand's gradient. */
function chip(ctx, text, x, y, size, brand) {
  ctx.font = `800 ${size}px ${FONT}`;
  const h = Math.round(size * 1.75);
  const w = ctx.measureText(text).width + size * 1.3;
  if (brand) {
    const g = ctx.createLinearGradient(x, 0, x + w, 0);
    g.addColorStop(0, BRAND_FROM);
    g.addColorStop(1, BRAND_TO);
    ctx.fillStyle = g;
  } else ctx.fillStyle = 'rgba(255, 255, 255, 0.16)';
  roundRect(ctx, x, y, w, h, h / 2);
  ctx.fill();
  ctx.fillStyle = '#ffffff';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';
  ctx.fillText(text, x + size * 0.65, y + h / 2 + 1);
  return w;
}

/** A line of text in the brand's colours, centred, letters set apart. */
function kicker(ctx, text, y, size) {
  ctx.textBaseline = 'alphabetic';
  ctx.textAlign = 'center';
  ctx.font = `800 ${size}px ${FONT}`;
  if ('letterSpacing' in ctx) ctx.letterSpacing = `${Math.round(size / 5)}px`;
  const kw = ctx.measureText(text).width;
  const kg = ctx.createLinearGradient(RECAP_W / 2 - kw / 2, 0, RECAP_W / 2 + kw / 2, 0);
  kg.addColorStop(0, '#a77bff');
  kg.addColorStop(1, BRAND_TO);
  ctx.fillStyle = kg;
  ctx.fillText(text, RECAP_W / 2, y);
  if ('letterSpacing' in ctx) ctx.letterSpacing = '0px';
}

/**
 * Everybody in a row: their picture, their controller in front of it (a free colour fills its
 * drawing, a skin's has room around it: both come out the same size), their name under it.
 */
async function people(ctx, list, top, face) {
  const shown = (list || []).slice(0, 6);
  const slot = Math.round(face * (shown.length > 4 ? 1.14 : 1.36));
  const xs = places(shown.length, RECAP_W, slot);
  const pads = await Promise.all(shown.map((p) => {
    const kind = p.pad && p.pad.kind;
    return padCanvas(p.pad, Math.round(face * (kind === 'skin' ? 1.02 : 0.9)), { skin: p.skin || null }).catch(() => null);
  }));
  const pictures = await Promise.all(shown.map((p) => loadImage(p.avatarUrl || '')));
  // Their nameplates' decorations, still pictures (platesart.js): the picture is made once
  const arts = await Promise.all(shown.map((p) => (nameplateOf(p.plate) ? plateArtReady(p.plate) : null)));
  shown.forEach((p, i) => {
    const cx = xs[i] + slot / 2;
    const cy = top + face / 2;
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, face / 2, 0, Math.PI * 2);
    ctx.closePath();
    ctx.clip();
    if (pictures[i]) cover(ctx, pictures[i], cx - face / 2, cy - face / 2, face, face);
    else {
      const g = ctx.createLinearGradient(cx - face / 2, cy - face / 2, cx + face / 2, cy + face / 2);
      g.addColorStop(0, BRAND_FROM);
      g.addColorStop(1, BRAND_TO);
      ctx.fillStyle = g;
      ctx.fillRect(cx - face / 2, cy - face / 2, face, face);
      ctx.fillStyle = '#ffffff';
      ctx.textAlign = 'center';
      ctx.font = `800 ${Math.round(face * 0.42)}px ${FONT}`;
      ctx.textBaseline = 'middle';
      ctx.fillText(initials(p.name), cx, cy + 2);
    }
    ctx.restore();
    ctx.strokeStyle = GROUND;
    ctx.lineWidth = Math.max(3, face / 22);
    ctx.beginPath();
    ctx.arc(cx, cy, face / 2 + 2, 0, Math.PI * 2);
    ctx.stroke();
    // Their nameplate's frame (nameplates.js), where they have one
    const plate = nameplateOf(p.plate);
    drawFrame(ctx, plate, cx, cy, face / 2 + 2, undefined, arts[i], 2);
    const pad = pads[i];
    if (pad) {
      ctx.save();
      ctx.translate(cx + face * 0.4, cy + face * 0.3);
      ctx.rotate(-10 * Math.PI / 180);
      ctx.shadowColor = 'rgba(0, 0, 0, 0.55)';
      ctx.shadowBlur = face / 8;
      ctx.shadowOffsetY = face / 22;
      ctx.drawImage(pad, -pad.width / 2, -pad.height / 2);
      ctx.restore();
    }
    ctx.textAlign = 'center';
    ctx.textBaseline = 'alphabetic';
    ctx.font = `700 ${Math.round(face * 0.23)}px ${FONT}`;
    fillName(ctx, plate, fit(ctx, p.name || 'A friend', slot + 10), cx, top + face + face * 0.52, TEXT);
  });
}

/** Where it is: the icon, the name, the address. */
async function footer(ctx, logoUrl) {
  const logo = await loadImage(logoUrl || '');
  const foot = RECAP_H - 72;
  ctx.textBaseline = 'alphabetic';
  ctx.font = `800 36px ${FONT}`;
  const name = 'ControlTogether';
  const nw = ctx.measureText(name).width;
  const lw = 56;
  const gx = (RECAP_W - (lw + 18 + nw)) / 2;
  if (logo) {
    ctx.save();
    roundRect(ctx, gx, foot - 44, lw, lw, 14);
    ctx.clip();
    ctx.drawImage(logo, gx, foot - 44, lw, lw);
    ctx.restore();
  }
  ctx.textAlign = 'left';
  ctx.fillStyle = TEXT;
  ctx.fillText(name, gx + lw + 18, foot - 4);
  ctx.textAlign = 'center';
  ctx.font = `600 24px ${FONT}`;
  ctx.fillStyle = SOFT;
  ctx.fillText('Play together online, free · controltogether.com', RECAP_W / 2, foot + 44);
}

function begin(canvas) {
  canvas.width = RECAP_W;
  canvas.height = RECAP_H;
  return canvas.getContext('2d');
}

/**
 * The game card: the game as it was, the evening and how long, everybody.
 *
 * @param {HTMLCanvasElement} canvas
 * @param {object} night
 * @param {CanvasImageSource|null} night.frame the game as it was (a frame of the stream), or null
 * @param {string} night.game the game's name ("" when it is not known)
 * @param {string} night.console "PS5", "PS4", "Xbox", "PC" or ""
 * @param {number} night.minutes how long
 * @param {Date} night.when the evening
 * @param {Array<{name: string, avatarUrl?: string, pad?: object, skin?: object}>} night.people
 *   everybody, oneself first; pad and skin as friends/pad.js and skinrender.js have them
 * @param {string} [night.logo] the app's icon's address
 */
export async function drawRecap(canvas, night) {
  const ctx = begin(canvas);
  await brandFont();
  ground(ctx);

  // The game as it was, its name over its lower edge
  const fx = 48;
  const fy = 48;
  const fw = RECAP_W - 96;
  const fh = Math.round(fw * 9 / 16);
  gamePicture(ctx, night.frame, fx, fy, fw, fh, 36);
  let tx = fx + 40;
  const ty = fy + fh - 44;
  if (night.console) tx += chip(ctx, night.console, tx, ty - 34, 26, false) + 18;
  if (night.game) {
    ctx.font = `800 58px ${FONT}`;
    ctx.fillStyle = '#ffffff';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    ctx.shadowColor = 'rgba(0, 0, 0, 0.6)';
    ctx.shadowBlur = 18;
    ctx.fillText(fit(ctx, night.game, fx + fw - 40 - tx), tx, ty + 6);
    ctx.shadowBlur = 0;
  }

  // The evening: its day in the brand's colours, how long in big (in the page's own language)
  kicker(ctx, `GAME NIGHT · ${dayText(night.when || new Date(), 'en-GB').toUpperCase()}`, fy + fh + 92, 26);
  ctx.font = `800 72px ${FONT}`;
  ctx.fillStyle = TEXT;
  ctx.fillText(`${lengthText(night.minutes)} together`, RECAP_W / 2, fy + fh + 176);

  await people(ctx, night.people, fy + fh + 248, (night.people || []).length > 4 ? 120 : 144);
  await footer(ctx, night.logo);
  return canvas;
}

/** What a highlight is called on its card, by what made it one (highlights.js). */
export const HIGHLIGHT_WORDS = {
  laugh: 'Everybody laughed',
  loud: 'It got loud',
  lostIt: 'Somebody lost it',
  calm: 'The calm before the storm',
  rush: 'The wildest minute',
  allHands: 'All hands on deck',
  bigMoment: 'A big moment',
  gg: 'GG all round',
  cheer: 'Everybody cheered',
  surprise: 'Nobody saw that coming',
  crew: 'The whole crew',
  joined: 'Somebody joined the party',
  last: 'The last round',
};

/** "1:12 in" for a moment 72 minutes into the evening, "12 min in" before an hour. */
export function atText(minutes) {
  const m = Math.max(0, Math.round(Number(minutes) || 0));
  return m >= 60 ? `${Math.floor(m / 60)}:${String(m % 60).padStart(2, '0')} in` : `${m} min in`;
}

/**
 * A highlight's card: the game in that moment, large, what made it one and when, the game and the
 * evening below, everybody.
 *
 * @param {HTMLCanvasElement} canvas
 * @param {object} night as drawRecap() takes it
 * @param {{frame: CanvasImageSource|null, kind: string, minute: number, rank: number, words?: string}} moment
 *   the highlight: its picture, what made it one (its words, with the name it is about: gamenight.js
 *   momentWords(); else HIGHLIGHT_WORDS), how far into the evening, 1 to 3
 */
export async function drawHighlight(canvas, night, moment) {
  const ctx = begin(canvas);
  await brandFont();
  ground(ctx);

  // The moment, large: 5:4 across the card, what made it one over its lower edge
  const fx = 48;
  const fy = 48;
  const fw = RECAP_W - 96;
  const fh = Math.round(fw * 4 / 5);
  gamePicture(ctx, moment.frame, fx, fy, fw, fh, 36, 0.5);
  // The best three are highlights, the evening's other moments only moments
  const rank = moment.rank || 1;
  chip(ctx, `★  ${rank <= 3 ? `HIGHLIGHT ${rank}` : 'MOMENT'} · ${atText(moment.minute).toUpperCase()}`, fx + 36, fy + 36, 24, true);
  ctx.font = `800 76px ${FONT}`;
  ctx.fillStyle = '#ffffff';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'alphabetic';
  ctx.shadowColor = 'rgba(0, 0, 0, 0.6)';
  ctx.shadowBlur = 22;
  ctx.fillText(fit(ctx, moment.words || HIGHLIGHT_WORDS[moment.kind] || HIGHLIGHT_WORDS.loud, fw - 80), fx + 40, fy + fh - 52);
  ctx.shadowBlur = 0;

  // The game and the evening, one line
  const line = [night.game, night.console, dayText(night.when || new Date(), 'en-GB')].filter(Boolean).join(' · ');
  kicker(ctx, line.toUpperCase(), fy + fh + 72, 24);

  await people(ctx, night.people, fy + fh + 122, (night.people || []).length > 4 ? 100 : 116);
  await footer(ctx, night.logo);
  return canvas;
}

/** What a highlight's star says on the curve: a word or two. */
const STAR_WORDS = {
  laugh: 'laughed', loud: 'loud', lostIt: 'lost it', calm: 'storm', rush: 'wild', allHands: 'all hands', bigMoment: 'big moment',
  gg: 'GG', cheer: 'cheers', surprise: 'wow', crew: 'all here', joined: 'joined', last: 'last round',
};

/**
 * The evening's little awards, from its numbers (highlights.js numbers()): only kind ones, each to
 * whoever stood out, and only where it means something. [{title, name, line}].
 */
export function awards(numbers, nameOf) {
  const out = [];
  const players = (numbers && numbers.players) || [];
  const top = (key, least) => {
    let best = null;
    for (const p of players) if (p[key] >= least && (!best || p[key] > best[key])) best = p;
    return best;
  };
  const presses = top('presses', 50);
  if (presses) out.push({ title: 'Button wizard', name: nameOf(presses.id), line: `${presses.presses.toLocaleString('en-GB')} buttons` });
  const laugh = top('loudest', 0.3);
  if (laugh) out.push({ title: 'Loudest laugh', name: nameOf(laugh.id), line: 'the room heard it' });
  const talk = top('talkMs', 60000);
  if (talk) out.push({ title: 'Most to say', name: nameOf(talk.id), line: `${lengthText(talk.talkMs / 60000)} of talking` });
  const emotes = top('emotes', 3);
  if (emotes) out.push({ title: 'Emote star', name: nameOf(emotes.id), line: `${emotes.emotes} emotes` });
  return out;
}

/**
 * The evening in numbers: how lively it was minute by minute (the highlights as stars on it), how
 * long each one talked and how many buttons they pressed, its little awards, a few numbers.
 *
 * @param {HTMLCanvasElement} canvas
 * @param {object} night as drawRecap() takes it; its people are found in the numbers by `id` or by name
 * @param {object} numbers highlights.js numbers()
 * @param {Array<{kind: string, minute: number}>} stars the highlights, to mark on the curve
 */
export async function drawNumbers(canvas, night, numbers, stars = []) {
  const ctx = begin(canvas);
  await brandFont();
  ground(ctx);
  const people = night.people || [];
  const tallyList = (numbers && numbers.players) || [];
  // A player by the numbers' id, or by name where the people come without ids (gamenight.js names them)
  const nameOf = (id) => (people.find((p) => p.id === id) || tallyList.find((t) => t.id === id) || {}).name || 'Somebody';
  const tallyOf = (p) => tallyList.find((t) => (p.id !== undefined && t.id === p.id) || (t.name && t.name === p.name));

  // The heading: the evening, in numbers
  kicker(ctx, `THE EVENING IN NUMBERS · ${dayText(night.when || new Date(), 'en-GB').toUpperCase()}`, 104, 24);
  ctx.font = `800 64px ${FONT}`;
  ctx.fillStyle = TEXT;
  ctx.textAlign = 'center';
  const title = night.game ? `${lengthText(night.minutes)} of ${night.game}` : `${lengthText(night.minutes)} together`;
  ctx.fillText(fit(ctx, title, RECAP_W - 120), RECAP_W / 2, 182);

  // How lively each minute was: a soft hill in the brand's colours, the highlights as stars on it
  const gx = 72;
  const gy = 236;
  const gw = RECAP_W - 144;
  const gh = 300;
  const curve = numbers && numbers.curve && numbers.curve.length ? numbers.curve : [0];
  const n = curve.length;
  const px = (i) => gx + (n === 1 ? gw / 2 : (gw * i) / (n - 1));
  const py = (v) => gy + gh - (gh * Math.max(0, Math.min(100, v))) / 100;
  ctx.save();
  roundRect(ctx, gx - 24, gy - 24, gw + 48, gh + 76, 28);
  ctx.fillStyle = 'rgba(255, 255, 255, 0.04)';
  ctx.fill();
  ctx.restore();
  const path = () => {
    ctx.beginPath();
    ctx.moveTo(px(0), py(curve[0]));
    for (let i = 1; i < n; i++) {
      const x0 = px(i - 1);
      const x1 = px(i);
      const mid = (x0 + x1) / 2;
      ctx.bezierCurveTo(mid, py(curve[i - 1]), mid, py(curve[i]), x1, py(curve[i]));
    }
  };
  path();
  ctx.lineTo(px(n - 1), gy + gh);
  ctx.lineTo(px(0), gy + gh);
  ctx.closePath();
  const fill = ctx.createLinearGradient(0, gy, 0, gy + gh);
  fill.addColorStop(0, 'rgba(240, 70, 155, 0.55)');
  fill.addColorStop(1, 'rgba(140, 82, 255, 0.05)');
  ctx.fillStyle = fill;
  ctx.fill();
  path();
  const line = ctx.createLinearGradient(gx, 0, gx + gw, 0);
  line.addColorStop(0, '#a77bff');
  line.addColorStop(1, BRAND_TO);
  ctx.strokeStyle = line;
  ctx.lineWidth = 5;
  ctx.lineJoin = 'round';
  ctx.stroke();
  // Time along the bottom: the start, every half hour or quarter, the end
  ctx.font = `600 20px ${FONT}`;
  ctx.fillStyle = SOFT;
  ctx.textAlign = 'center';
  const every = n > 90 ? 30 : n > 30 ? 15 : 5;
  for (let m = 0; m < n; m += every) ctx.fillText(m >= 60 ? `${Math.floor(m / 60)}:${String(m % 60).padStart(2, '0')}` : `${m} min`, px(m), gy + gh + 36);
  // The stars, with a word
  for (const s of stars) {
    const i = Math.max(0, Math.min(n - 1, Math.round(s.minute)));
    const x = px(i);
    const y = py(curve[i]) - 10;
    ctx.fillStyle = '#ffffff';
    ctx.font = `800 34px ${FONT}`;
    ctx.shadowColor = 'rgba(240, 70, 155, 0.9)';
    ctx.shadowBlur = 16;
    ctx.fillText('★', x, y);
    ctx.shadowBlur = 0;
    ctx.font = `700 20px ${FONT}`;
    ctx.fillStyle = TEXT;
    ctx.fillText(STAR_WORDS[s.kind] || '', x, y - 34);
  }

  // Everybody: their picture and controller, how long they talked, how many buttons
  const tallies = (numbers && numbers.players) || [];
  const shown = people.slice(0, 5);
  const rowTop = gy + gh + 92;
  const rowH = shown.length > 4 ? 66 : 78;
  const maxTalk = Math.max(1, ...tallies.map((t) => t.talkMs));
  const maxPress = Math.max(1, ...tallies.map((t) => t.presses));
  const pads = await Promise.all(shown.map((p) => padCanvas(p.pad, p.pad && p.pad.kind === 'skin' ? 64 : 56, { skin: p.skin || null }).catch(() => null)));
  const pictures = await Promise.all(shown.map((p) => loadImage(p.avatarUrl || '')));
  ctx.font = `700 20px ${FONT}`;
  ctx.fillStyle = SOFT;
  ctx.textAlign = 'left';
  ctx.fillText('TALKED', 470, rowTop - 14);
  ctx.fillText('BUTTONS', 770, rowTop - 14);
  shown.forEach((p, i) => {
    const y = rowTop + i * rowH;
    const cy = y + rowH / 2 - 4;
    const face = rowH - 22;
    ctx.save();
    ctx.beginPath();
    ctx.arc(72 + face / 2, cy, face / 2, 0, Math.PI * 2);
    ctx.clip();
    if (pictures[i]) cover(ctx, pictures[i], 72, cy - face / 2, face, face);
    else {
      ctx.fillStyle = BRAND_FROM;
      ctx.fillRect(72, cy - face / 2, face, face);
    }
    ctx.restore();
    if (pads[i]) {
      ctx.save();
      ctx.translate(72 + face + 18, cy + 8);
      ctx.rotate(-10 * Math.PI / 180);
      ctx.drawImage(pads[i], -pads[i].width / 2, -pads[i].height / 2);
      ctx.restore();
    }
    ctx.font = `700 28px ${FONT}`;
    ctx.fillStyle = TEXT;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillText(fit(ctx, p.name || 'A friend', 210), 72 + face + 62, cy);
    const t = tallyOf(p) || { talkMs: 0, presses: 0 };
    const bar = (x, w, value, max, words) => {
      ctx.fillStyle = 'rgba(255, 255, 255, 0.07)';
      roundRect(ctx, x, cy - 13, w, 26, 13);
      ctx.fill();
      const g = ctx.createLinearGradient(x, 0, x + w, 0);
      g.addColorStop(0, BRAND_FROM);
      g.addColorStop(1, BRAND_TO);
      ctx.fillStyle = g;
      roundRect(ctx, x, cy - 13, Math.max(26, (w * value) / max), 26, 13);
      ctx.fill();
      ctx.font = `700 20px ${FONT}`;
      ctx.fillStyle = TEXT;
      ctx.fillText(words, x + w + 14, cy + 1);
    };
    bar(470, 160, t.talkMs, maxTalk, lengthText(t.talkMs / 60000));
    bar(770, 140, t.presses, maxPress, t.presses.toLocaleString('en-GB'));
    ctx.textBaseline = 'alphabetic';
  });

  // The awards, and a few numbers of the evening
  const won = awards(numbers, nameOf).slice(0, 4);
  const ay = rowTop + shown.length * rowH + 40;
  const aw = (RECAP_W - 96 - (won.length - 1) * 16) / Math.max(1, won.length);
  won.forEach((a, i) => {
    const x = 48 + i * (aw + 16);
    ctx.fillStyle = 'rgba(255, 255, 255, 0.05)';
    roundRect(ctx, x, ay, aw, 112, 22);
    ctx.fill();
    ctx.strokeStyle = 'rgba(167, 123, 255, 0.35)';
    ctx.lineWidth = 2;
    roundRect(ctx, x + 1, ay + 1, aw - 2, 110, 21);
    ctx.stroke();
    ctx.textAlign = 'center';
    ctx.font = `800 18px ${FONT}`;
    if ('letterSpacing' in ctx) ctx.letterSpacing = '3px';
    ctx.fillStyle = '#cdb6ff';
    ctx.fillText(a.title.toUpperCase(), x + aw / 2, ay + 34);
    if ('letterSpacing' in ctx) ctx.letterSpacing = '0px';
    ctx.font = `800 30px ${FONT}`;
    ctx.fillStyle = TEXT;
    ctx.fillText(fit(ctx, a.name, aw - 24), x + aw / 2, ay + 70);
    ctx.font = `600 18px ${FONT}`;
    ctx.fillStyle = SOFT;
    ctx.fillText(fit(ctx, a.line, aw - 24), x + aw / 2, ay + 96);
  });
  const facts = [];
  if (numbers && numbers.laughs) facts.push(numbers.laughs === 1 ? 'everybody laughed once' : `everybody laughed ${numbers.laughs} times`);
  if (numbers && numbers.longestQuietMs >= 60000) facts.push(`the longest quiet: ${lengthText(numbers.longestQuietMs / 60000)}`);
  if (facts.length) {
    ctx.textAlign = 'center';
    ctx.font = `600 24px ${FONT}`;
    ctx.fillStyle = SOFT;
    const words = facts.join(' · ');
    ctx.fillText(words[0].toUpperCase() + words.slice(1), RECAP_W / 2, Math.min(RECAP_H - 170, ay + (won.length ? 160 : 20)));
  }
  await footer(ctx, night.logo);
  return canvas;
}
