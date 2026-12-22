// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's connection to the app (coplay/include/coplay/companion.h, docs/companion.md): the way there is a
// guest's (reach.js), then text messages in pieces over an ordered channel. The first says who this device is: by the
// one-time code of the QR code, afterwards by the token it was given for it.

import { concat } from '../bytes.js';
import { parseInvite } from '../meet.js';
import { ReachError, reach } from '../reach.js';

export const COMPANION_VERSION = 1;
const FIRST = 1;
const LAST = 2;
const PIECE = 1100;
/** After the connection was lost: again after this long, at most every half minute. */
const AGAIN_MS = [500, 1500, 3000, 6000, 12000, 30000];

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

/** The first message (coplay::Companion::OnHello). A name has no line breaks: they part the lines. */
export function hello({ token, code, name, kind }) {
  const line = String(name || '').replace(/[\r\n]+/g, ' ').trim();
  return ['hello', COMPANION_VERSION, token ? 'token' : 'code', token || code || '', line || 'Companion', kind].join('\n');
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
 * `handlers`: state(name, detail) with 'connecting', 'waiting' (somebody has to allow it at the app), 'open',
 * 'lost' (it tries again) and 'refused' (`detail`: 'code', 'token', 'denied', 'full', 'version', or a ReachError's
 * kind: it does not try again); welcome({id, token, rights}); message(text).
 */
export class CompanionLink {
  constructor(options, handlers) {
    this.options = options;
    this.h = handlers;
    this.token = options.token || '';
    this.tries = 0;
    this.ended = false;
    this.timer = 0;
    this.open = false;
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
    this.h.state('connecting');
    try {
      const { dc } = await reach({
        secret: this.options.secret, meetUrl: this.options.meetUrl, stun: this.options.stun,
        label: 'companion', channel: { ordered: true }, anyProtocol: true, names: true,
        made: (pc, channel) => { this.pc = pc; this.dc = channel; },
        gone: () => !mine(),
        signal: abort.signal,
        lost: () => { if (mine() && this.dc) this.again(); },
      });
      const joiner = new Joiner();
      dc.onmessage = (e) => {
        if (!mine()) return;
        const text = joiner.take(new Uint8Array(e.data));
        if (text !== null) this.take(text);
      };
      for (const piece of pieces(hello({ token: this.token, code: this.options.code, name: this.options.name, kind: this.options.kind }))) dc.send(piece);
    } catch (e) {
      if (!mine()) return;
      const kind = e instanceof ReachError ? e.kind : 'failed';
      // The app may be closed or the network gone for now: a device that is known waits for it
      if (this.token && kind !== 'unsupported') this.again(kind);
      else this.refused(kind);
    }
  }

  take(text) {
    if (this.open) {
      if (text === 'no\ntoken') this.refused('token'); // forgotten at the app
      else this.h.message(text);
      return;
    }
    const lines = text.split('\n');
    if (lines[0] === 'wait') this.h.state('waiting');
    else if (lines[0] === 'no') this.refused(lines[1] || 'failed');
    else if (lines[0] === 'ok') {
      this.open = true;
      this.tries = 0;
      this.token = lines[2];
      this.h.welcome({ id: lines[1], token: lines[2], rights: lines[3] });
      this.h.state('open');
    }
  }

  refused(why) {
    this.end();
    this.h.state('refused', why);
  }

  again(why = '') {
    this.close();
    if (!this.token) return this.refused(why || 'failed');
    this.h.state('lost', why);
    clearTimeout(this.timer);
    this.timer = setTimeout(() => {
      this.timer = 0;
      this.connect();
    }, AGAIN_MS[Math.min(this.tries++, AGAIN_MS.length - 1)]);
    return undefined;
  }
}
