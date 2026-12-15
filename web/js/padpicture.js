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
//   page -> app   {type: 'card', id, png}         the card as a PNG (base64), "" if it could not be drawn
//
// The drawing itself is padcanvas.js's.

import { padCanvas } from './padcanvas.js';
import { readSkinFile } from './skinrender.js';
import { drawHighlight, drawNumbers, drawRecap } from './recap.js';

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

post({ type: 'ready' });
