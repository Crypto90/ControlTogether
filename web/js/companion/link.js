// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's connection to the app (coplay/include/coplay/companion.h, docs/companion.md): the way there is a
// guest's (reach.js), then text messages in pieces over an ordered channel. This device gets in by the one-time code of
// the QR code, afterwards by the token it was given for it; but both it says only to an app that showed that it is the
// one: whoever has an old picture of a QR code has the room's key, and could answer in the app's place.

import { base64UrlDecode, base64UrlEncode, concat } from '../bytes.js';
import { parseInvite } from '../meet.js';
import { ReachError, reach } from '../reach.js';

export const COMPANION_VERSION = 1;
const FIRST = 1;
const LAST = 2;
const PIECE = 1100;
/** The longest message of an app that is in (kCompanionMaxOut); before that it has nothing long to say. */
const MOST_IN = 2 * 1024 * 1024;
const MOST_FIRST = 1024;
/** After the connection was lost: again after this long, at most every half minute. */
const AGAIN_MS = [500, 1500, 3000, 6000, 12000, 30000];
/** After a "no" of somebody who did not show that it is the app. */
const DOUBT_MS = 10000;

const encoder = new TextEncoder();

/** A message in the pieces the channel carries. */
export function pieces(text) {
  const bytes = encoder.encode(text);
  const out = [];
  let from = 0;
  do {
    const part = bytes.subarray(from, from + PIECE);
    const flags = (from === 0 ? FIRST : 0) | (from + part.length === bytes.length ? LAST : 0);
    out.push(concat(new Uint8Array([flags]), part));
    from += part.length;
  } while (from < bytes.length);
  return out;
}

/** Puts the pieces together again: take() gives the message with its last one, else null. */
export class Joiner {
  /** @param {number} [most] bytes: a longer message is none, and `over` says so */
  constructor(most = Infinity) {
    this.most = most;
    this.parts = null;
    this.size = 0;
    this.over = false;
  }

  take(piece) {
    if (!piece.length) return null;
    if (piece.length === 1 && !(piece[0] & (FIRST | LAST))) return null; // nothing, however often
    if (piece[0] & FIRST) {
      this.parts = [];
      this.size = 0;
    }
    if (!this.parts) return null;
    this.size += piece.length - 1;
    if (this.size > this.most) {
      this.over = true;
      this.parts = null;
      return null;
    }
    this.parts.push(piece.subarray(1));
    if (!(piece[0] & LAST)) return null;
    const text = new TextDecoder().decode(concat(...this.parts));
    this.parts = null;
    return text;
  }
}

export function randomText(bytes) {
  return base64UrlEncode(crypto.getRandomValues(new Uint8Array(bytes)));
}

/** 32 bytes made of a secret, for one purpose (coplay::HkdfSha256()). */
async function derive(secret, about) {
  const key = await crypto.subtle.importKey('raw', encoder.encode(secret), 'HKDF', false, ['deriveBits']);
  return base64UrlEncode(new Uint8Array(await crypto.subtle.deriveBits(
    { name: 'HKDF', hash: 'SHA-256', salt: new Uint8Array(32), info: about }, key, 256)));
}

/** What an app keeps of a device's token: the token itself is only in its browser (CompanionTokenMark()). */
export async function tokenMark(token) {
  return token ? derive(token, encoder.encode('companion token')) : '';
}

/** What only the app behind this very connection can say (CompanionProof()): `known` is the code, or the token's mark. */
export async function appProof(known, random, app, device) {
  return known ? derive(known, concat(encoder.encode(`companion app\n${random}\n`), app, device)) : '';
}

/** Two digits of it, on this screen and in the question at the app (CompanionNumber()). */
export function appNumber(proof) {
  if (!proof || proof.length < 4) return '';
  const raw = base64UrlDecode(proof);
  return String(((raw[0] << 8) | raw[1]) % 100).padStart(2, '0');
}

/** The first message (coplay::Companion::OnHello): nothing secret. A name has no line breaks: they part the lines. */
export function hello({ token, id, random, name, kind }) {
  const line = String(name || '').replace(/[\r\n]+/g, ' ').trim();
  return ['hello', COMPANION_VERSION, token ? 'token' : 'code', token ? id || '' : '', random, line || 'Companion', kind].join('\n');
}

/**
 * The link of the QR code: what stands behind the "#", "KEY?p=CODE", with meet= and stun= as in an invite.
 * @returns {{secret: Uint8Array, meetUrl: string, stun: string, code: string}|null}
 */
export function parseLink(hash, pageIsLocal = false) {
  const invite = parseInvite(hash, pageIsLocal);
  if (!invite) return null;
  const code = /[?&]p=([A-Za-z0-9_-]{1,64})(?:&|$)/.exec(hash);
  return { secret: invite.secret, meetUrl: invite.meetUrl, stun: invite.stun, code: code ? code[1] : '' };
}

/**
 * One device's connection, made again by itself while the app lets it in.
 * `handlers`: state(name, detail) with 'connecting', 'waiting' (somebody has to allow it at the app; `detail`: the
 * number both show), 'open', 'lost' (it tries again), 'unknown' (`detail`: 'token' or 'version'; it tries again now and
 * then) and 'refused' (`detail`: 'code', 'forgotten', 'denied', 'full', 'version', or a ReachError's kind: it does not
 * try again); welcome({id, token, rights}); message(text).
 * 'unknown' is what anybody with the room's key can say; 'forgotten' said the app that had shown that it is the one.
 */
export class CompanionLink {
  constructor(options, handlers) {
    this.options = options;
    this.h = handlers;
    this.token = options.token || '';
    this.id = options.id || '';
    this.tries = 0;
    this.ended = false;
    this.timer = 0;
    this.open = false;
    this.quiet = false; // trying again without a word
  }

  start() {
    this.ended = false;
    this.connect();
  }

  /** Now, not after the pause: the page is in front again. */
  hurry() {
    if (this.ended || this.open || !this.timer) return;
    clearTimeout(this.timer);
    this.timer = 0;
    this.tries = 0;
    this.connect();
  }

  end() {
    this.ended = true;
    clearTimeout(this.timer);
    this.timer = 0;
    this.close();
  }

  close() {
    this.open = false;
    this.proved = false;
    const { pc, abort } = this;
    this.pc = null;
    this.dc = null;
    if (abort) abort.abort();
    if (pc) pc.close();
  }

  send(message) {
    if (!this.open || !this.dc || this.dc.readyState !== 'open') return false;
    for (const piece of pieces(JSON.stringify(message))) this.dc.send(piece);
    return true;
  }

  async connect() {
    const abort = new AbortController();
    this.abort = abort;
    const mine = () => this.abort === abort && !this.ended;
    if (!this.quiet) this.h.state('connecting');
    try {
      const { dc, own, other } = await reach({
        secret: this.options.secret, meetUrl: this.options.meetUrl, stun: this.options.stun,
        label: 'companion', channel: { ordered: true }, anyProtocol: true, names: true,
        made: (pc, channel) => { this.pc = pc; this.dc = channel; },
        gone: () => !mine(),
        signal: abort.signal,
        lost: () => { if (mine() && this.dc) this.again(); },
      });
      const joiner = new Joiner(MOST_FIRST);
      this.joiner = joiner;
      const random = randomText(16);
      const proof = await appProof(this.token ? await tokenMark(this.token) : this.options.code, random, other, own);
      if (!mine()) return;
      const say = (text) => { for (const piece of pieces(text)) dc.send(piece); };
      dc.onmessage = (e) => {
        if (!mine()) return;
        const text = joiner.take(new Uint8Array(e.data));
        if (text !== null) this.take(text, proof, say);
        else if (joiner.over && !this.open) this.again('failed'); // not the app
      };
      say(hello({ token: this.token, id: this.id, random, name: this.options.name, kind: this.options.kind }));
    } catch (e) {
      if (!mine()) return;
      const kind = e instanceof ReachError ? e.kind : 'failed';
      // The app may be closed or the network gone for now: a device that is known waits for it
      if (this.token && kind !== 'unsupported') this.again(kind);
      else this.refused(kind);
    }
  }

  /** A message of the app: `proof` is what it has to show first, say() answers it. */
  take(text, proof, say) {
    if (this.open) {
      if (text === 'no\ntoken') this.refused('forgotten');
      else this.h.message(text);
      return;
    }
    const lines = text.split('\n');
    if (lines[0] === 'app' && !this.proved) {
      this.proved = !!proof && lines[1] === proof;
      if (this.proved) say(`secret\n${this.token || this.options.code}`);
      else if (this.token) this.again(); // it hears no token, and the real one may answer the next time
      else this.refused('code'); // the app has another code on its screen by now
    } else if (lines[0] === 'no') {
      if (!this.token) this.refused(lines[1] || 'failed');
      else if (!this.proved) this.doubt(lines[1] === 'version' ? 'version' : 'token');
      else if (lines[1] !== 'token') this.refused(lines[1] || 'failed');
      else if (this.options.code) this.anew();
      else this.refused('forgotten');
    } else if (!this.proved) {
      return; // whoever it is, it said nothing yet that counts
    } else if (lines[0] === 'wait') {
      this.h.state('waiting', appNumber(proof));
    } else if (lines[0] === 'ok') {
      this.open = true;
      this.quiet = false;
      this.tries = 0;
      if (this.joiner) this.joiner.most = MOST_IN;
      this.id = lines[1];
      this.token = lines[2];
      this.options.code = ''; // from now on by the token alone
      this.h.welcome({ id: lines[1], token: lines[2], rights: lines[3] });
      this.h.state('open');
    }
  }

  /**
   * A "no" of somebody who did not show that it is the app: that one may have forgotten this device, or it is somebody
   * else with an old picture of the code. The token stays, and this goes on trying.
   */
  doubt(why) {
    this.close();
    this.quiet = true;
    this.h.state('unknown', why);
    this.later(DOUBT_MS);
  }

  /** As a new device, with the code this page was opened with: after 'unknown' only when somebody pressed that. */
  anew() {
    if (!this.options.code) return;
    clearTimeout(this.timer);
    this.timer = 0;
    this.close();
    this.token = '';
    this.id = '';
    this.quiet = false;
    this.connect();
  }

  refused(why) {
    this.end();
    this.h.state('refused', why);
  }

  again(why = '') {
    this.close();
    if (!this.token) return this.refused(why || 'failed');
    this.quiet = false;
    this.h.state('lost', why);
    this.later(AGAIN_MS[Math.min(this.tries++, AGAIN_MS.length - 1)]);
    return undefined;
  }

  later(ms) {
    clearTimeout(this.timer);
    this.timer = setTimeout(() => {
      this.timer = 0;
      this.connect();
    }, ms);
  }
}
