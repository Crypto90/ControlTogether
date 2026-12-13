// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A player's controller in their look, small (docs/friends.md "Their controller"): next to a
// friend's name, in front of a public room's cover, with the people on the card after a good
// session (what each says about it: pad.js). Its picture: a skin's file from the looks server
// (giftview.js GiftSource, kept for the page's life), a free colour from the page's own pictures
// (hud.js freePadView), as the app's controls/PadBadge.qml draws them.

import { el } from '../dom.js';
import { SkinPadView } from '../skinpad.js';
import { freePadView } from '../hud.js';
import { padName, padOf } from './pad.js';

export { padName, padOf };

/**
 * The picture: `width` pixels wide, the controller's own height under it. A skin comes in when its
 * file is there (`source.skin(id)`), so the box keeps its place meanwhile; one that never comes
 * leaves it empty. `skin` (a skin read and checked) draws one the caller has already.
 */
export function padBadge(source, pad, width = 52, skin = null) {
  const box = el('span', 'pad-badge');
  box.setAttribute('aria-hidden', 'true');
  box.style.width = width + 'px';
  box.style.height = Math.round(width * 672 / 868) + 'px';
  if (!pad) return box;
  if (pad.kind === 'colour') {
    const view = freePadView(pad.shape, pad.colour, width / 807, pad.own);
    box.classList.add('colour');
    box.append(view.el);
    return box;
  }
  const put = (read) => {
    if (!read || !read.shapes) return;
    const view = new SkinPadView(read, read.shapes[pad.shape] ? pad.shape : 'ds', width / 807);
    box.classList.add('skin');
    box.replaceChildren(view.el);
  };
  if (skin) put(skin);
  else if (source && source.skin) source.skin(pad.id).then(put, () => {});
  return box;
}
