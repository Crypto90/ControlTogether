// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller in their look drawn into a canvas (docs/controller-skins.md "Where friends
// see it"), as padbadge.js shows it on the page: for pictures, the phone apps' own screens
// (padpicture.js) and the picture of a game night (recap.js). A skin is its pictures stacked
// (skinrender.js), all but the pressed ones and the sticks pushed in; a free colour is the page's
// own pictures laid out by hud.js (PadView, ShapePadView), each piece drawn where it shows, as the
// browser lays it out (in a stage nobody sees: friends.css .pad-stage).

import { readSkinFile, spriteNames, spriteSvg } from './skinrender.js';
import { freePadView } from './hud.js';
import { padOf } from './friends/pad.js';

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
  let holder = document.getElementById('pad-stage');
  if (!holder) {
    holder = document.createElement('div');
    holder.id = 'pad-stage';
    holder.className = 'pad-stage';
    holder.setAttribute('aria-hidden', 'true');
    // Laid out where nobody sees it: the drawing needs the browser's layout, not the screen
    holder.style.left = '-10000px';
    document.body.append(holder);
  }
  // A place of its own in the stage: several are drawn at once (everybody on a picture)
  const place = document.createElement('div');
  place.style.position = 'relative';
  place.append(view.el);
  holder.append(place);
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
  place.remove();
  return canvas;
}

/**
 * One controller at rest in a canvas of its own, `width` pixels wide: a skin from its file's bytes
 * or as read already (`skin`), a free colour from the page's pictures; null for none.
 */
export async function padCanvas(padValue, width, { skinBytes = null, skin = null } = {}) {
  const pad = padOf(padValue);
  const w = Math.max(16, Math.min(1024, Math.round(Number(width) || 0)));
  if (!pad) return null;
  if (pad.kind === 'skin') {
    let read = skin;
    if (!read && skinBytes && skinBytes.length) {
      const file = await readSkinFile(skinBytes);
      read = file && file.skin ? file.skin : null;
    }
    return read ? drawSkin(read, pad.shape, w) : null;
  }
  return drawColour(pad, w);
}
