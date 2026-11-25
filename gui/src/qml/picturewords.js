// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Which picture a guest gets from the host, and why, in words: the console's own (the original)
// or a smaller one the host makes (protocol.h, PictureStep). The page for browsers says it with
// the same words (web/js/picture.js); test/web/picture.test.mjs keeps the two alike.
.pragma library

/** The choices as the menu offers them, in the order of Auto, Original, Smaller (coplay::PictureChoice). */
var PICTURE_CHOICES = ['Auto', 'Original', 'Smaller'];

/** "40 s", or "3 min" for longer. */
function duration(ms) {
  const s = Math.max(1, Math.ceil(ms / 1000));
  return s < 90 ? `${s} s` : `${Math.round(s / 60)} min`;
}

/**
 * @param {object|null} p what the host said last (StreamSession::coplayPicture), or null: a host without a choice
 * @returns {{badge: string, line: string, smaller: boolean, offered: boolean}}
 */
function pictureWords(p) {
  if (!p || !p.step) return { badge: '', line: '', smaller: false, offered: false };
  const smaller = p.step === 'smaller';
  const f = smaller ? p.smaller : p.original;
  const size = f && f.width && f.height ? `, ${f.width}×${f.height}` : '';
  const what = (smaller ? 'Smaller picture' : 'Original picture') + size;
  let why;
  if (p.target !== p.step) {
    why = p.target === 'smaller' ? 'Switching to the smaller picture…' : 'Switching to the original picture…';
  } else {
    switch (p.reason) {
      case 'notOffered': why = 'The host offers only the original.'; break;
      case 'unavailable': why = 'The host cannot make the smaller one right now.'; break;
      case 'smooth': why = 'Auto: your connection carries the original.'; break;
      case 'behind': why = 'Auto: your connection could not keep up with the original.'; break;
      case 'loss': why = 'Auto: too much of the original got lost on the way.'; break;
      case 'cannotDecode': why = 'Auto: this browser cannot play the original.'; break;
      case 'trying': why = 'Auto: trying the original again.'; break;
      default: why = 'As you chose.';
    }
    if (smaller && p.choice === 'auto' && p.retryMs > 0) why += ` The original is tried again in ${duration(p.retryMs)}.`;
  }
  return { badge: smaller ? 'Smaller picture' : 'Original picture', line: `${what} · ${why}`, smaller, offered: !!p.offered };
}
