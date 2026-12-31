// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Room codes (docs/room-codes.md): twelve digits for the session somebody hosts, easier to say or
// type than an invite. Like friend codes: the code comes from the invite's secret, the list of
// public rooms (server/rooms/psrpt_rooms.php) keeps the invite sealed under an alias worked out
// from the code, and never sees the code or the invite. Byte for byte what
// coplay/src/roomcode.cpp does; both are held to test/web/friends-vectors.json ("room_code").

import { formatFriendCode, hkdf, open, parseFriendCode, randomBytes, seal, twelveDigits } from './friends/crypto.js';
import { parseInvite } from './meet.js';
import { DEFAULT_ROOMS_URL } from './servers.js';

/** PBKDF2 rounds from a room code to its alias, as for friend codes. */
export const ROOM_CODE_ITERATIONS = 200000;
/** The most a sealed room code holds. */
const MAX_PLAIN = 2048;

const encoder = new TextEncoder();

/** The room code of a session: twelve digits from its 16-byte secret. x = HKDF(-, secret, "psrpt room code", 60). */
export async function roomCode(secret) {
  return twelveDigits(await hkdf(null, secret, 'psrpt room code', 60));
}

/** "1234 5678 9012" */
export const formatRoomCode = formatFriendCode;

/**
 * What was typed, as a room code: spaces and dashes left out. kind 0 no code, 1 fewer than twelve
 * digits (still typing), 2 a code, 3 more than twelve.
 * @returns {{kind: number, digits: string}}
 */
export const parseRoomCode = parseFriendCode;

/**
 * K = PBKDF2(digits, "psrpt room code", rounds, 32); x = HKDF(-, K, "psrpt code alias", 64): the
 * alias id x[0..32] (what the list sees) and the key x[32..64]. Another salt than friend codes'.
 * @returns {Promise<{id: Uint8Array, key: Uint8Array}>}
 */
export async function roomCodeAlias(digits, iterations = ROOM_CODE_ITERATIONS) {
  const subtle = globalThis.crypto.subtle;
  const key = await subtle.importKey('raw', encoder.encode(digits), 'PBKDF2', false, ['deriveBits']);
  const k = new Uint8Array(await subtle.deriveBits(
    { name: 'PBKDF2', hash: 'SHA-256', salt: encoder.encode('psrpt room code'), iterations }, key, 256));
  const x = await hkdf(null, k, 'psrpt code alias', 64);
  return { id: x.slice(0, 32), key: x.slice(32) };
}

/** nonce || Seal(key, nonce, id, invite [|| "\n" || web]); null for what cannot be sealed. */
export async function sealRoomCode(alias, invite, web = '', rnd = null) {
  if (!invite || invite.includes('\n') || web.includes('\n')) return null;
  const plain = encoder.encode(web ? `${invite}\n${web}` : invite);
  if (plain.length > MAX_PLAIN) return null;
  const nonce = rnd ? await rnd(12) : randomBytes(12);
  const sealed = await seal(alias.key, nonce, alias.id, plain);
  const out = new Uint8Array(12 + sealed.length);
  out.set(nonce);
  out.set(sealed, 12);
  return out;
}

/** @returns {Promise<{invite: string, web: string}|null>} null if it does not open */
export async function openRoomCode(alias, data) {
  if (!(data instanceof Uint8Array) || data.length < 12 + 16) return null;
  const plain = await open(alias.key, data.subarray(0, 12), alias.id, data.subarray(12));
  if (!plain) return null;
  let text;
  try {
    text = new TextDecoder('utf-8', { fatal: true }).decode(plain);
  } catch (e) {
    return null;
  }
  const line = text.indexOf('\n');
  const invite = line < 0 ? text : text.slice(0, line);
  return invite ? { invite, web: line < 0 ? '' : text.slice(line + 1) } : null;
}

/**
 * Whether `text`, an invite or a link for web browsers, has this room code: the digits come from an
 * invite's secret, so whoever looks a code up works them out again from what came back, and joins
 * only if they are the ones that were typed. False as well for what is no invite.
 */
export async function roomCodeFits(digits, text) {
  // As on a computer of one's own: a meeting point there does not matter for the code
  const read = parseInvite(text, true);
  return !!read && await roomCode(read.secret) === digits;
}

function hex(bytes) {
  return Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
}

function fromBase64Url(text) {
  if (typeof text !== 'string' || !/^[A-Za-z0-9_-]*$/.test(text)) return null;
  const b64 = text.replace(/-/g, '+').replace(/_/g, '/') + '='.repeat((4 - (text.length % 4)) % 4);
  try {
    return Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
  } catch (e) {
    return null;
  }
}

/**
 * The session a room code stands for, from the list: {ok: true, invite, web} or {ok: false, error}.
 * @param {string} digits twelve digits
 * @param {string} [url] the list (one of one's own, for trying things out)
 */
export async function resolveRoomCode(digits, url = DEFAULT_ROOMS_URL, fetcher = fetch, iterations = ROOM_CODE_ITERATIONS) {
  const alias = await roomCodeAlias(digits, iterations);
  let answer;
  try {
    const r = await fetcher(`${url}?v=1&code=${hex(alias.id)}`, { cache: 'no-store' });
    answer = await r.json();
  } catch (e) {
    return { ok: false, error: 'The room code could not be looked up. Check your connection and try again.' };
  }
  if (!answer || answer.ok !== true) {
    const error = answer && typeof answer.error === 'string' ? answer.error : '';
    if (error === 'no room has this code') {
      return { ok: false, error: 'No room has this code right now. Check the digits, or ask whether they still host.' };
    }
    if (error === 'too many codes tried') {
      return { ok: false, error: 'Too many room codes were tried from this network in the last hour. Try again later, or ask for their invite.' };
    }
    return { ok: false, error: error || 'The room code could not be looked up.' };
  }
  // A list from before room codes answers with its rooms
  if (typeof answer.data !== 'string') return { ok: false, error: 'This list of rooms does not know room codes yet. Ask for their invite.' };
  const opened = await openRoomCode(alias, fromBase64Url(answer.data));
  if (!opened) return { ok: false, error: 'No room has this code right now. Check the digits, or ask whether they still host.' };
  if (!await roomCodeFits(digits, opened.invite) || (opened.web && !await roomCodeFits(digits, opened.web))) {
    return { ok: false, error: 'This room code led to an invite that does not belong to it, so you were not connected. Ask for their invite.' };
  }
  return { ok: true, invite: opened.invite, web: opened.web };
}
