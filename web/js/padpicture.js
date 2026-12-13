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
//
// A skin is its pictures stacked (skinrender.js), all but the pressed ones and the sticks pushed in;
// a free colour is the page's own pictures laid out by hud.js (PadView, ShapePadView), each piece
// drawn where it shows, as the browser lays it out.

import { readSkinFile, spriteNames, spriteSvg } from './skinrender.js';
import { freePadView } from './hud.js';
import { padOf } from './friends/pad.js';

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

/** A picture from an address of the app's own, as a blob of this page (so that the canvas stays readable). */
async function image(url) {
  const r = await fetch(url);
  if (!r.ok) throw new Error(`${url}: ${r.status}`);
  return blobImage(await r.blob());
}

function blobImage(blob) {
  return new Promise((resolve, reject) => {
    const img = new Image();
    const address = URL.createObjectURL(blob);
    img.onload = () => {
      URL.revokeObjectURL(address);
      resolve(img);
    };
    img.onerror = () => {
      URL.revokeObjectURL(address);
      reject(new Error('a picture did not load'));
    };
    img.src = address;
  });
}

/** A skin at rest: its pictures, each the whole controller's size, one over the other. */
async function drawSkin(skin, shape, width) {
  const s = skin.shapes[shape] ? shape : 'ds';
  const vb = skin.shapes[s].vb;
  const canvas = document.createElement('canvas');
  canvas.width = Math.round(width);
  canvas.height = Math.round(width * vb[3] / vb[2]);
  const ctx = canvas.getContext('2d');
  const names = spriteNames(skin, s).filter((n) => !n.startsWith('press.') && !/^cap[0-9]+on$/.test(n));
  for (const name of names) {
    const img = await blobImage(new Blob([spriteSvg(skin, s, name)], { type: 'image/svg+xml' }));
    ctx.drawImage(img, 0, 0, canvas.width, canvas.height);
  }
  return canvas;
}

/** 'url("pad/PS5%20(cosmic%20red)/base.png")' -> its address (a folder's name has brackets in it). */
function urlOf(background) {
  const m = /url\("([^"]+)"\)/.exec(background || '') || /url\('([^']+)'\)/.exec(background || '');
  return m ? m[1] : '';
}

/** Whether a piece shows: none of it or its parents up to the controller hidden or clear. */
function shows(node, top) {
  for (let n = node; n && n !== top.parentNode; n = n.parentNode) {
    const cs = getComputedStyle(n);
    if (cs.display === 'none' || cs.visibility === 'hidden' || Number(cs.opacity) === 0) return false;
  }
  return true;
}

/** A free colour at rest, as the browser lays out the page's pictures of it. */
async function drawColour(pad, width) {
  const view = freePadView(pad.shape, pad.colour, width / 807, pad.own);
  const holder = document.getElementById('stage');
  holder.replaceChildren(view.el);
  const box = view.el.getBoundingClientRect();
  const canvas = document.createElement('canvas');
  canvas.width = Math.round(box.width);
  canvas.height = Math.round(box.height);
  const ctx = canvas.getContext('2d');
  const pictures = new Map();
  for (const node of view.el.querySelectorAll('.pad-sprite')) {
    if (!shows(node, view.el)) continue;
    const cs = getComputedStyle(node);
    const url = urlOf(cs.backgroundImage);
    if (!url) continue;
    if (!pictures.has(url)) pictures.set(url, image(url).catch(() => null));
    const img = await pictures.get(url);
    if (!img) continue;
    const r = node.getBoundingClientRect();
    const dx = r.left - box.left;
    const dy = r.top - box.top;
    // The piece's own size before the drawing is scaled (its style), and how much the drawing is scaled
    const w = parseFloat(node.style.width) || r.width;
    const h = parseFloat(node.style.height) || r.height;
    const scale = r.width / w;
    const size = cs.backgroundSize;
    ctx.save();
    // A mirrored piece (the other trigger or bumper): drawn mirrored around its middle
    if (/^matrix\(-/.test(cs.transform)) {
      ctx.translate(dx + r.width / 2, 0);
      ctx.scale(-1, 1);
      ctx.translate(-(dx + r.width / 2), 0);
    }
    if (size === '100% 100%') ctx.drawImage(img, dx, dy, r.width, r.height);
    else if (size === 'contain') {
      const fit = Math.min(r.width / img.naturalWidth, r.height / img.naturalHeight);
      const fw = img.naturalWidth * fit;
      const fh = img.naturalHeight * fit;
      ctx.drawImage(img, dx + (r.width - fw) / 2, dy + (r.height - fh) / 2, fw, fh);
    } else {
      // A piece of a sheet of pictures: the part the background position shows, at the drawing's scale
      const [px, py] = cs.backgroundPosition.split(' ').map((v) => parseFloat(v) || 0);
      ctx.drawImage(img, -px, -py, w, h, dx, dy, w * scale, h * scale);
    }
    ctx.restore();
  }
  holder.replaceChildren();
  return canvas;
}

/** The PNG of one controller, as base64 with its size; png "" for none. */
export async function padPicture(padValue, width, skinBytes) {
  const pad = padOf(padValue);
  const w = Math.max(16, Math.min(1024, Math.round(Number(width) || 0)));
  if (!pad) return { png: '', width: 0, height: 0 };
  let canvas = null;
  if (pad.kind === 'skin') {
    const read = skinBytes && skinBytes.length ? await readSkinFile(skinBytes) : null;
    if (!read || !read.skin) return { png: '', width: 0, height: 0 };
    canvas = await drawSkin(read.skin, pad.shape, w);
  } else canvas = await drawColour(pad, w);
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
post({ type: 'ready' });
