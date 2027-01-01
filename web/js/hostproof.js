// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Who the host is, as a page checks it (docs/host-proof.md; coplay/include/coplay/hostproof.h is the apps' side).
// An invite can name its host: it is made from the host's public key. Such a host signs its note for browsers, which
// holds the certificate to connect to, and every new invite. An invite that names nobody works as it always did.

import { Reader, bytesEqual, concat } from './bytes.js';

const SECRET_SIZE = 16;
const NAMED_SIZE = 13;
const POINT_SIZE = 65;
const SIGNATURE_SIZE = 64;
const FORM = 1;
/** Flag of a note: this host lets no web browsers in. */
const NO_BROWSERS = 1;

const encoder = new TextEncoder();
const ECDSA = { name: 'ECDSA', namedCurve: 'P-256' };

/** What a statement begins with: what it is about, and a zero. */
const label = (text) => concat(encoder.encode(text), new Uint8Array(1));

async function hkdf(ikm, info) {
  const key = await crypto.subtle.importKey('raw', ikm, 'HKDF', false, ['deriveBits']);
  const bits = await crypto.subtle.deriveBits(
    { name: 'HKDF', hash: 'SHA-256', salt: new Uint8Array(32), info: encoder.encode(info) }, key, 256);
  return new Uint8Array(bits);
}

/** What we know of who the host is, in the apps' words (coplay HostCheckText). */
export function hostCheckText(checked) {
  return checked ? 'Host checked: it is the one who made your invite.' : 'Host not checked: this invite cannot show who made it.';
}

/** The last three bytes of an invite that names its host: they come from the first thirteen. */
const markOf = async (named) => (await hkdf(named, 'psrpt coplay invite names its host')).subarray(0, SECRET_SIZE - NAMED_SIZE);

/** Whether this invite names its host, so that the host has to show who it is. */
export async function isProvable(secret) {
  return secret.length === SECRET_SIZE && bytesEqual(await markOf(secret.subarray(0, NAMED_SIZE)), secret.subarray(NAMED_SIZE));
}

/** The invite that names the host with this public key (65 bytes, as browsers write a point). */
export async function secretOfHost(point) {
  const packed = concat(new Uint8Array([2 + (point[POINT_SIZE - 1] & 1)]), point.subarray(1, 33));
  const named = (await hkdf(packed, 'psrpt coplay invite of host')).subarray(0, NAMED_SIZE);
  return concat(named, await markOf(named));
}

async function signedBy(point, signature, statement) {
  try {
    // A point that is not on the curve is not taken here
    const key = await crypto.subtle.importKey('raw', point, ECDSA, false, ['verify']);
    return await crypto.subtle.verify({ name: 'ECDSA', hash: 'SHA-256' }, key, signature, statement);
  } catch (e) {
    return false;
  }
}

/**
 * Checks what a host's note for browsers ends with.
 * @param {Uint8Array} body the whole note, opened
 * @param {number} end where its answers end
 * @param {Uint8Array} secret the invite, which names its host
 * @returns {Promise<{host: Uint8Array, noBrowsers: boolean}|null>} the host's public key; null: not shown to be this host's
 */
export async function checkNote(body, end, secret) {
  const length = new Reader(body.subarray(end));
  const size = length.u16();
  const block = length.bytes(size);
  if (!length.ok) return null;
  const r = new Reader(block);
  const form = r.u8();
  const flags = r.u8();
  const point = r.bytes(POINT_SIZE);
  const signature = r.bytes(SIGNATURE_SIZE);
  if (!r.ok || form !== FORM || point[0] !== 4 || !bytesEqual(await secretOfHost(point), secret)) return null;
  const statement = concat(label('psrpt host browser note'), new Uint8Array([flags]), body.subarray(0, end));
  return await signedBy(point, signature, statement) ? { host: point.slice(), noBrowsers: (flags & NO_BROWSERS) !== 0 } : null;
}

/**
 * Whether a new invite comes from the host this page checked when it joined, and names it again.
 * @param {Uint8Array} payload of the NewKey packet: its number (4 bytes), the new invite, and the signature's block
 * @param {{host: Uint8Array, secret: Uint8Array, nonce: Uint8Array}} joined the host's key, the invite joined with, our Hello's nonce
 */
export async function checkNewKey(payload, joined) {
  const r = new Reader(payload);
  const head = r.bytes(4 + SECRET_SIZE);
  const block = new Reader(r.bytes(r.u16()));
  const form = block.u8();
  const signature = block.bytes(SIGNATURE_SIZE);
  if (!r.ok || !block.ok || form !== FORM) return false;
  const next = head.subarray(4);
  if (!await isProvable(next)) return false;
  return signedBy(joined.host, signature,
    concat(label('psrpt host new invite'), joined.secret, next, head.subarray(0, 4), joined.nonce));
}

/**
 * The nonce a page says hello with: it names the two certificates its connection was made with, so that the host
 * sees that nobody sits in between.
 * @param {Uint8Array} host the fingerprint of the certificate there (the host's, or its relay's)
 * @param {Uint8Array} own this browser's
 */
export async function nonceOfBrowser(host, own) {
  const bytes = await crypto.subtle.digest('SHA-256', concat(label('psrpt browser nonce'), host, own));
  return new Uint8Array(bytes).slice(0, 16);
}
