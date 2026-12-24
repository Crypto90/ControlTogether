// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Whether what somebody else sent as a picture is one, and of a sane size: read from its first bytes, before
// the browser decodes anything (a port of coplay/include/coplay/imagecheck.h, with its limits). A browser goes by
// the bytes of a picture, not by the name it is given, so every picture of a friend, a player, a room or a link
// goes through here before an <img>, a canvas or a style sheet gets it. test/web/imagecheck.test.mjs holds both to
// the same answers (image-vectors.json).

/** The most pixels a side: pictures and covers, and a webcam's. */
export const MAX_IMAGE_SIDE = 1024;
export const MAX_CAM_SIDE = 1920;
/** The most passes of a JPEG that builds up in steps, and the most pictures inside one (a thumbnail, a light map). */
const MAX_JPEG_SCANS = 32;
const MAX_JPEG_INNER = 8;

const starts = (b, text, at = 0) => [...text].every((c, i) => b[at + i] === c.charCodeAt(0));

/** A JPEG's head from `start` on: its markers up to the frame's, one after the other as decoders read them. */
function readJpegHead(b, start = 0) {
  const size = b.length;
  if (size - start < 4 || b[start] !== 0xff || b[start + 1] !== 0xd8 || b[start + 2] !== 0xff) return null;
  let at = start + 2;
  while (at + 4 <= size && b[at] === 0xff) {
    const marker = b[at + 1];
    if (marker === 0xff) {
      at++; // filling
      continue;
    }
    const length = (b[at + 2] << 8) | b[at + 3];
    const tables = marker === 0xc4 || marker === 0xc8 || marker === 0xcc;
    if (marker >= 0xc0 && marker <= 0xcf && !tables) {
      if (at + 9 > size) return null;
      return { format: 'jpeg', width: (b[at + 7] << 8) | b[at + 8], height: (b[at + 5] << 8) | b[at + 6] };
    }
    // Picture data before the size, or a marker that has no place here
    if (marker < 0xc0 || (marker >= 0xd0 && marker <= 0xda) || length < 2) return null;
    at += 2 + length;
  }
  return null;
}

/**
 * What the first bytes of a picture say.
 * @param {Uint8Array} b
 * @returns {{format: 'jpeg'|'png'|'webp', width: number, height: number}|null} null: none of the three, or cut
 *   off before its size
 */
export function readImageHead(b) {
  if (!(b instanceof Uint8Array)) return null;
  if (b.length >= 24 && starts(b, '\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR')) {
    const be32 = (at) => ((b[at] << 24) | (b[at + 1] << 16) | (b[at + 2] << 8) | b[at + 3]) >>> 0;
    return { format: 'png', width: be32(16), height: be32(20) };
  }
  if (b.length >= 30 && starts(b, 'RIFF') && starts(b, 'WEBPVP8', 8)) {
    // Three kinds: the lossy frame, the lossless one, and the extended file that names its canvas
    const le24 = (at) => b[at] | (b[at + 1] << 8) | (b[at + 2] << 16);
    let width = 0;
    let height = 0;
    if (b[15] === 0x20 && b[23] === 0x9d && b[24] === 0x01 && b[25] === 0x2a) {
      width = (b[26] | (b[27] << 8)) & 0x3fff;
      height = (b[28] | (b[29] << 8)) & 0x3fff;
    } else if (b[15] === 0x4c && b[20] === 0x2f) {
      width = ((b[21] | (b[22] << 8)) & 0x3fff) + 1;
      height = (((b[22] >> 6) | (b[23] << 2) | (b[24] << 10)) & 0x3fff) + 1;
    } else if (b[15] === 0x58) {
      width = le24(24) + 1;
      height = le24(27) + 1;
    }
    return width && height ? { format: 'webp', width, height } : null;
  }
  return readJpegHead(b);
}

const fits = (head, most) => head.width > 0 && head.height > 0 && head.width <= most && head.height <= most;

/**
 * The format of a JPEG, PNG or WebP of at most `most` pixels a side that is no costlier to decode than such a one
 * is; '' for anything else.
 */
export function saneImage(b, most = MAX_IMAGE_SIDE) {
  const head = readImageHead(b);
  if (!head || !fits(head, most)) return '';
  if (head.format !== 'jpeg') return head.format;
  // The passes, and the pictures behind the first one, which some decoders read along
  let scans = 0;
  let inner = 0;
  for (let at = b.indexOf(0xff, 2); at >= 0 && at + 1 < b.length; at = b.indexOf(0xff, at + 1)) {
    if (b[at + 1] === 0xda && ++scans > MAX_JPEG_SCANS) return '';
    if (b[at + 1] !== 0xd8 || at + 2 >= b.length || b[at + 2] !== 0xff) continue;
    const other = readJpegHead(b, at);
    if (++inner > MAX_JPEG_INNER || (other && !fits(other, most))) return '';
  }
  return 'jpeg';
}

/** A picture's bytes as a Blob for URL.createObjectURL(); null when they are no such picture. */
export function pictureBlob(b, most = MAX_IMAGE_SIDE) {
  const format = saneImage(b, most);
  return format ? new Blob([b], { type: `image/${format}` }) : null;
}

/** The data: address of a picture that came as base64 text; '' when it is no such picture. */
export function pictureUrl(text, most = MAX_IMAGE_SIDE) {
  if (typeof text !== 'string' || !/^[A-Za-z0-9+/]+={0,2}$/.test(text)) return '';
  let bytes;
  try {
    bytes = Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
  } catch (e) {
    return '';
  }
  const format = saneImage(bytes, most);
  return format ? `data:image/${format};base64,${text}` : '';
}

/** A picture address that the page made itself or pictureUrl() let through: nothing else goes into an <img> or CSS. */
export const SAFE_PICTURE = /^(data:image\/(?:jpeg|png|webp);base64,[A-Za-z0-9+/]+={0,2}|blob:[A-Za-z0-9:/._-]+)$/;
