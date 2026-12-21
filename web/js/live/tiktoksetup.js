// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The way to a TikTok stream for somebody who never saw a stream key: open TikTok's own page, copy what it shows, press
// Paste (the desktop's TikTokSetup.qml). The app asks TikTok for nothing and signs in nowhere; who gets a key is
// TikTok's to say.

import { el } from '../dom.js';
import { pill } from '../setparts.js';

export const TIKTOK_PAGE = 'https://livecenter.tiktok.com/producer';
export const TIKNOVA = 'https://github.com/Crypto90/TikNova/releases/latest';

/**
 * @param {{post: function(object): void, paste: function(): void}} o paste: whichever of the two was copied goes where
 *   it belongs
 * @returns {HTMLElement & {update: function({url: boolean, key: boolean, note: string}): void}}
 */
export function tiktokSetup(o) {
  const box = el('div', 'tiktok-setup');
  const title = el('h4');
  const again = el('p', '', 'TikTok may give you a new key for every stream. Then do the same two steps again, here or under Go live in the menu.');

  const step = (n, name, text, action) => {
    const s = el('div', 'tiktok-step');
    const mark = el('span', 'tiktok-mark', String(n));
    const words = el('div', 'tiktok-words');
    words.append(el('b', '', name), el('p', '', text));
    s.append(mark, words, action);
    s.done = (is) => {
      mark.classList.toggle('done', is);
      mark.textContent = is ? '' : String(n);
    };
    return s;
  };
  const open = pill('primary', 'Open TikTok', '', () => o.post({ type: 'open', url: TIKTOK_PAGE }));
  const paste = pill('primary', 'Paste', '', o.paste);
  const first = step(1, "Open TikTok's LIVE page", 'Sign in there with your own account and set up your LIVE. Accounts that may stream from other programs find a server URL and a stream key there.', open);
  const second = step(2, 'Copy both to here', 'Copy one of them there, press Paste here, then the other. The app knows which is which.', paste);

  const got = el('div', 'tiktok-got');
  const url = el('span', '', 'Server URL');
  const key = el('span', '', 'Stream key');
  got.append(url, key);
  const note = el('p', 'live-place-note');

  const nova = el('div', 'tiktok-more');
  nova.append(el('b', '', 'No key there? Try TikNova'),
    el('p', '', 'Our free program for your computer can get you a server URL and a stream key too, through Streamlabs. It also brings alerts, games your chat plays and many overlays.'),
    pill('ghost', 'Get TikNova', '', () => o.post({ type: 'open', url: TIKNOVA })));
  const none = el('div', 'tiktok-more');
  none.append(el('b', '', 'Without a key: TikTok LIVE Studio'),
    el('p', '', "TikTok's own program for computers. ControlTogether there can hand it the upright picture: stream menu → Go live → Preview → Upright."));
  box.append(title, again, first, second, got, note, nova, none);

  box.update = (now) => {
    const ready = now.url && now.key;
    title.textContent = ready ? 'TikTok is set up' : 'Two steps to TikTok';
    again.hidden = !ready;
    second.done(ready);
    url.classList.toggle('there', now.url);
    key.classList.toggle('there', now.key);
    open.set(ready ? 'ghost' : 'primary', 'Open TikTok', '');
    paste.set(ready ? 'ghost' : 'primary', 'Paste', '');
    note.textContent = now.note;
    note.hidden = !now.note;
  };
  return box;
}
