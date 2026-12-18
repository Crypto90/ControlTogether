// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The memberships' pictures at the top of their cards (shopview.js renderMembers, the shop's "Everything, every
// week"; the desktop app draws the same in Shop.qml): what each one unlocks, shown rather than told.
//   supporter: the newest looks fanned out, drifting, a heart beating
//   streamer:  one look in a gold frame, a star twinkling (a look made just for you)
//   venue:     four controllers lighting up one after another (up to 4 consoles)
//   year:      twelve months filling a ring round "52 looks" (a year of Fridays)
// Their motion is CSS, running only while the section is seen (`.moving` on it, shopview.js) and never with less
// motion asked for (css/shop.css); the looks' pictures come from the looks server (GiftSource.preview()).

import { el } from './dom.js';
import { icon } from './menu.js';

/** The newest released looks for sale (not an earned one), newest first: up to `n` ids. */
export function newestLooks(looks, n) {
  return (Array.isArray(looks) ? looks : [])
    .filter((l) => l && typeof l.id === 'string' && !l.earned && l.preview !== false)
    .slice()
    .sort((a, b) => String(b.from || '').localeCompare(String(a.from || '')))
    .slice(0, n)
    .map((l) => l.id);
}

/** A look's picture that fills in once the looks server sent it (a quiet frame until then). */
function lookPicture(source, id, cls) {
  const frame = el('span', `ma-look ${cls || ''}`.trim());
  const img = el('img', '');
  img.alt = '';
  img.decoding = 'async';
  frame.append(img);
  if (source && typeof source.preview === 'function' && id) {
    source.preview(id).then((url) => {
      if (!url) return;
      img.onload = () => frame.classList.add('here');
      img.src = url;
    }).catch(() => {});
  }
  return frame;
}

/**
 * The picture for a membership's card (`key`: supporter, streamer, venue, year).
 * @param {string} key
 * @param {{preview?: (id: string) => Promise<string>}|null} source the looks server for the looks' pictures
 * @param {object[]} looks the looks server's list of looks
 */
export function memberArt(key, source, looks) {
  const art = el('span', `ma ma-${key}`);
  art.setAttribute('aria-hidden', 'true');
  if (key === 'supporter') {
    const ids = newestLooks(looks, 3);
    ids.forEach((id, i) => art.append(lookPicture(source, id, `ma-fan ma-fan-${i}`)));
    const heart = el('span', 'ma-heart');
    heart.append(icon('heart', 18));
    art.append(heart);
  } else if (key === 'streamer') {
    const [id] = newestLooks(looks, 1);
    art.append(lookPicture(source, id, 'ma-gold'));
    for (let i = 0; i < 3; i++) art.append(el('span', `ma-star ma-star-${i}`, '\u2605'));
    art.append(el('span', 'ma-yours', 'Yours'));
  } else if (key === 'venue') {
    const row = el('span', 'ma-pads');
    for (let i = 0; i < 4; i++) {
      const pad = el('span', `ma-pad ma-pad-${i}`);
      pad.append(icon('gamepad', 22));
      row.append(pad);
    }
    art.append(row);
  } else if (key === 'year') {
    const ns = 'http://www.w3.org/2000/svg';
    const svg = document.createElementNS(ns, 'svg');
    svg.setAttribute('viewBox', '0 0 100 100');
    svg.setAttribute('class', 'ma-ring');
    // twelve months round a ring, each lighting in turn
    for (let i = 0; i < 12; i++) {
      const a0 = (i / 12) * Math.PI * 2 - Math.PI / 2 + 0.06;
      const a1 = ((i + 1) / 12) * Math.PI * 2 - Math.PI / 2 - 0.06;
      const r = 40;
      const p = document.createElementNS(ns, 'path');
      p.setAttribute('d', `M ${50 + r * Math.cos(a0)} ${50 + r * Math.sin(a0)} A ${r} ${r} 0 0 1 ${50 + r * Math.cos(a1)} ${50 + r * Math.sin(a1)}`);
      p.setAttribute('class', `ma-month ma-month-${i}`);
      p.style.setProperty('--i', String(i));
      svg.append(p);
    }
    art.append(svg, el('span', 'ma-year-words', '52'), el('span', 'ma-year-small', 'looks'));
  }
  return art;
}
