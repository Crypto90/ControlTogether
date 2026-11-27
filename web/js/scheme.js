// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The project's links under the name it has since 0.9.0: "controltogether://…" for "psrpt://…" and
// "controltogether-relay://…" for "psrpt-relay://…". Pages and apps from 0.9.0 on read both; they write the old
// schemes until apps before 0.9.0 are gone, which read only those. The same as the app's
// coplay::WithOldScheme (coplay/src/invite.cpp).

/**
 * `text` with a new scheme where a link starts (at its beginning, or after a space, a quote, a
 * "#", "<" or "(") replaced by the old one; everything else as it was.
 * @param {string} text
 * @returns {string}
 */
export function withOldScheme(text) {
  return String(text ?? '').replace(/(^|[\s"'#<(])controltogether(-relay)?:\/\//g, (m, before, relay) => `${before}psrpt${relay || ''}://`);
}
