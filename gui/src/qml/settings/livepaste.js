// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// What somebody copied for a live stream's place: its address, its key, or both. The same lines are in
// web/js/live/places.js for the phones (test/web/liveplaces.test.mjs holds them together).
.pragma library

// ---- what was copied (shared)
/** {url, key}, "" where it is not in there: a stream URL and one other word beside it at most. */
function copied(text) {
  const words = String(text || '').trim().split(/\s+/).filter((w) => w.length > 0);
  const urls = words.filter((w) => /^rtmps?:\/\/\S+$/i.test(w));
  const others = words.filter((w) => !/^[a-z]+:\/\//i.test(w));
  const key = others.length === 1 && urls.length + 1 === words.length && others[0].length <= 300 ? others[0] : '';
  return { url: urls.length === 1 ? urls[0] : '', key: key };
}
// ---- what was copied (shared) end
