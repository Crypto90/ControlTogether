// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures of players' controllers for the phone, tablet and TV apps' own screens (docs/friends.md
// "Their controller"): their public rooms and their card after a good session are drawn by the apps
// themselves, the controller in them by the page, as padbadge.js draws it, into a PNG. The apps keep
// a web view without a window on padpicture.html for it and talk to it:
//
//   page -> app   {type: 'ready'}
//                 {type: 'pad', id, png, width, height}  png: base64 of a PNG with a clear background
//                                                 ("" for none), the controller at rest, its own size
//   app -> page   ctPad.draw(id, pad, width, skinBase64)  pad: friends/pad.js ({kind, id|colour, own,
//                                                 shape}); width: the picture's width in pixels;
//                                                 skinBase64: a skin's file (the looks server's, or a
//                                                 player's from the session), "" for a free colour
//                 ctPad.card(id, night, moment)  a picture of the game night (recap.js, 1080 x 1350):
//                                                 night {minutes, game, console, when (ms), frame
//                                                 (JPEG base64), people [{name, avatar (JPEG base64),
//                                                 pad, skin (the file, base64), plate (a nameplate's
//                                                 id, nameplates.js)}], oneself first};
//                                                 moment null for the evening's card; {numbers,
//                                                 stars} for "In numbers" (numbers as highlights.js
//                                                 numbers() gives them, players with their names;
//                                                 stars [{kind, minute}]); else a moment {kind,
//                                                 minute, rank, words, frame}
//                 ctPad.plate(id, plate, avatar, name, size)  a picture in its nameplate (the apps' You play as): avatar
//                                                 JPEG base64 ("" for the initial of name on the brand's
//                                                 colours), plate a nameplate's id (nameplates.js), size the
//                                                 picture's diameter in pixels
//   page -> app   {type: 'card', id, png}         the card as a PNG (base64), "" if it could not be drawn
//                 {type: 'plate', id, png, width, height}  the picture in its ring, square, the ring's room round
//                                                 it (nameplates.js ROOM); png "" if it could not be drawn
//                 {type: 'plates'}                a card's nameplate the page does not know: the app fetches
//                                                 the looks server's list, ctPad.plates(text)
//                 {type: 'plateArtWanted', id, part}  what decorates a nameplate's ring (platesart.js): the
//                                                 app fetches its file, checks it (ct_plate_art_check) and
//                                                 hands it over with ctPad.plateArt(base64); nothing if it cannot
//
// The drawing itself is padcanvas.js's.

import { padCanvas } from './padcanvas.js';
import { readSkinFile } from './skinrender.js';
import { drawHighlight, drawNumbers, drawRecap } from './recap.js';
import { ROOM, addPlates, drawFrame, nameplateOf } from './nameplates.js';
import { addCheckedPlateArt, plateArtReady, setPlateArtSource } from './platesart.js';

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

function bytes(base64) {
  try {
    const bin = atob(String(base64 || ''));
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  } catch (e) {
    return null;
  }
}

// The app fetches and checks the nameplates' pictures (the web view may not check their signature)
setPlateArtSource((id, part) => post({ type: 'plateArtWanted', id, part }));

/** The looks server's list as the app fetched it (every nameplate), once; null while it is asked. */
let platesListed = null;
let platesDone = null;

/** Every nameplate of `ids` known here, or the list asked of the app once (at most `wait` ms). */
export function platesFor(ids, wait = 8000) {
  if (!ids.some((id) => id && !nameplateOf(id))) return Promise.resolve();
  if (!platesListed) {
    platesListed = new Promise((resolve) => {
      // No answer: asked again for the next card
      const timer = setTimeout(() => {
        platesListed = null;
        resolve();
      }, wait);
      platesDone = () => {
        clearTimeout(timer);
        resolve();
      };
      post({ type: 'plates' });
    });
  }
  return platesListed;
}

/** The PNG of one controller, as base64 with its size; png "" for none. */
export async function padPicture(padValue, width, skinBytes) {
  const canvas = await padCanvas(padValue, width, { skinBytes });
  if (!canvas) return { png: '', width: 0, height: 0 };
  const url = canvas.toDataURL('image/png');
  return { png: url.slice(url.indexOf(',') + 1), width: canvas.width, height: canvas.height };
}

// One at a time: a free colour is laid out on the page
let queue = Promise.resolve();
window.ctPad = {
  draw(id, pad, width, skinBase64) {
    queue = queue.then(async () => {
      let out = { png: '', width: 0, height: 0 };
      try {
        out = await padPicture(typeof pad === 'string' ? JSON.parse(pad) : pad, width, bytes(skinBase64));
      } catch (e) {
        // none: the app shows the room or the card without it
      }
      post({ type: 'pad', id: String(id), ...out });
    });
  },
};
/** A picture from its JPEG's base64, or null. */
async function jpeg(base64) {
  const b = bytes(base64);
  if (!b || !b.length) return null;
  try {
    return await createImageBitmap(new Blob([b], { type: 'image/jpeg' }));
  } catch (e) {
    return null;
  }
}

/** The game night's card (or a moment's) as a PNG's base64; "" if it could not be drawn. */
export async function cardPicture(night, moment) {
  const people = await Promise.all((night.people || []).map(async (p) => {
    const file = p.skin ? await readSkinFile(bytes(p.skin) || new Uint8Array(0)).catch(() => null) : null;
    const pic = bytes(p.avatar);
    return { name: String(p.name || ''), pad: p.pad || null, skin: file && file.skin ? file.skin : null,
      plate: typeof p.plate === 'string' ? p.plate : '',
      avatarUrl: pic && pic.length ? URL.createObjectURL(new Blob([pic], { type: 'image/jpeg' })) : '' };
  }));
  // Their nameplates come with the looks server's list (nameplates.js): asked of the app once
  await platesFor(people.map((p) => p.plate));
  const base = { minutes: Number(night.minutes) || 0, game: String(night.game || ''), console: String(night.console || ''),
    when: new Date(Number(night.when) || Date.now()), logo: 'img/logo.svg', people };
  const canvas = document.createElement('canvas');
  if (moment && moment.numbers) {
    await drawNumbers(canvas, base, moment.numbers, Array.isArray(moment.stars) ? moment.stars : []);
  } else if (moment) {
    await drawHighlight(canvas, base, { frame: await jpeg(moment.frame), kind: String(moment.kind || ''), minute: Number(moment.minute) || 0,
      rank: Number(moment.rank) || 1, words: String(moment.words || '') });
  } else await drawRecap(canvas, { ...base, frame: await jpeg(night.frame) });
  for (const p of people) if (p.avatarUrl) URL.revokeObjectURL(p.avatarUrl);
  const url = canvas.toDataURL('image/png');
  return url.slice(url.indexOf(',') + 1);
}

window.ctPad.card = (id, night, moment) => {
  queue = queue.then(async () => {
    let png = '';
    try {
      png = await cardPicture(typeof night === 'string' ? JSON.parse(night) : night,
        typeof moment === 'string' ? JSON.parse(moment || 'null') : moment);
    } catch (e) {
      // none: the app shows the evening without that picture
    }
    post({ type: 'card', id: String(id), png });
  });
};

/**
 * A picture in its nameplate, still, as friends see one round it (the apps' You play as): its JPEG, or the
 * initial on the brand's colours; the ring's room round it. A PNG's base64 with its size, png "" if none.
 */
export async function platePicture(plateId, avatarBase64, name, size) {
  const id = typeof plateId === 'string' ? plateId : '';
  await platesFor([id]);
  const plate = nameplateOf(id);
  if (!plate) return { png: '', width: 0, height: 0 };
  const art = await plateArtReady(id);
  const d = Math.max(24, Math.min(512, Math.round(Number(size) || 96)));
  const r = d / 2;
  const side = Math.ceil(r * ROOM);
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = side;
  const ctx = canvas.getContext('2d');
  const c = side / 2;
  ctx.save();
  ctx.beginPath();
  ctx.arc(c, c, r, 0, Math.PI * 2);
  ctx.clip();
  const face = await jpeg(avatarBase64);
  if (face) {
    const s = Math.min(face.width, face.height);
    ctx.drawImage(face, (face.width - s) / 2, (face.height - s) / 2, s, s, c - r, c - r, d, d);
  } else {
    const g = ctx.createLinearGradient(c, c - r, c, c + r);
    g.addColorStop(0, '#8c52ff');
    g.addColorStop(1, '#f0469b');
    ctx.fillStyle = g;
    ctx.fillRect(c - r, c - r, d, d);
    ctx.fillStyle = '#ffffff';
    ctx.font = `800 ${Math.round(r * 0.92)}px system-ui, sans-serif`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText((String(name || '?').trim() || '?').charAt(0).toUpperCase(), c, c + r * 0.04);
  }
  ctx.restore();
  drawFrame(ctx, plate, c, c, r, undefined, art, 1);
  const url = canvas.toDataURL('image/png');
  return { png: url.slice(url.indexOf(',') + 1), width: side, height: side };
}

window.ctPad.plate = (id, plateId, avatarBase64, name, size) => {
  queue = queue.then(async () => {
    let out = { png: '', width: 0, height: 0 };
    try {
      out = await platePicture(plateId, avatarBase64, name, size);
    } catch (e) {
      // none: the app shows the picture without its ring
    }
    post({ type: 'plate', id: String(id), ...out });
  });
};

/** The looks server's list (its text), after a plates: every nameplate the cards may show. */
window.ctPad.plates = (text) => {
  try {
    const a = JSON.parse(text);
    addPlates(a && a.plates);
  } catch (e) {
    // none, then: the cards without frames
  }
  if (platesDone) platesDone();
};

/** A nameplate's pictures file the app has fetched and checked (ct_plate_art_check), after a plateArtWanted. */
window.ctPad.plateArt = (base64) => {
  if (base64) addCheckedPlateArt(String(base64)).catch(() => {});
};

post({ type: 'ready' });
