// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's room when this page is what it shows (docs/companion.md): a guest in a browser with a phone beside
// it. The other side of link.js, as coplay/src/companion.cpp is in the apps: a room of its own at the meeting point,
// who gets in and with what, and text messages in pieces. What is said there is host.js's.

import { base64UrlEncode } from '../bytes.js';
import * as meet from '../meet.js';
import { STUN_SERVERS } from '../reach.js';
import { COMPANION_VERSION, Joiner, appNumber, appProof, pieces, randomText, tokenMark } from './link.js';

export const CODE_MS = 10 * 60 * 1000;
/** Connected at once; one more is told "full". */
const MOST = 6;
/** On their way in at the same time; one more has to wait a few seconds. */
const MOST_COMING = 4;
const MOST_IN = 64 * 1024;
/** Who is not in yet has nothing long to say. */
const MOST_FIRST = 1024;
const MOST_OUT = 2 * 1024 * 1024;
/** Connected, and no word of who it is; or told no, and still there. */
const IDLE_MS = 10000;
/** A browser that has not connected after this long is given up. */
const CONNECT_MS = 30000;
/** How often it asks at the meeting point: as long as the page is open, and closer while a code is on the screen. */
const POLL_MS = 6000;
const POLL_PAIRING_MS = 3000;
const RETRY_MS = 5000;
const RETRY_MOST_MS = 60000;
const RIGHTS = ['', 'look', 'stream', 'everything'];

/** Takes as long for a wrong text as for a right one. */
function sameText(a, b) {
  if (!a || a.length !== b.length) return false;
  let differ = 0;
  for (let i = 0; i < a.length; i++) differ |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return differ === 0;
}

export class CompanionRoom {
  /**
   * @param {{secret: Uint8Array, own: string, meetUrl: string, stun?: string, devices: object[], now?: function(): number,
   *   visit?: function, peer?: function(object): RTCPeerConnection, certificate?: function(): Promise<object>}} o
   *   own: what keeps the room at the meeting point its own (meet.js, visit()); devices: those let in before,
   *   {id, mark, name, kind, rights}; the last four for tests
   * @param {{ask: function(string, string, string), open: function(string, object), message: function(string, string),
   *   closed: function(string), devices: function(object[])}} handlers
   *   ask(peer, name, kind): it waits for allow() or deny(); closed: also one that only waited
   */
  constructor(o, handlers) {
    this.o = o;
    this.h = handlers;
    this.now = o.now || (() => performance.now());
    this.visit = o.visit || meet.visit;
    this.devices = o.devices.map((d) => ({ ...d }));
    /** Of the browsers, by the id of their note: {stage: 'coming', 'new', 'named', 'asking', 'in' or 'refused', …} */
    this.peers = new Map();
    this.seen = [];
    this.code = '';
    this.codeUntil = 0;
    this.ended = false;
    this.abort = new AbortController();
    this.id = crypto.getRandomValues(new Uint8Array(8));
    this.id[0] |= 1;
    this.fingerprint = new Uint8Array(32);
    this.wake = () => {};
  }

  start() {
    this.run().catch((e) => console.warn('companion:', e));
  }

  stop() {
    if (this.ended) return;
    this.ended = true;
    this.abort.abort();
    this.wake();
    for (const id of [...this.peers.keys()]) this.drop(id);
    // Nobody is to look for an answer here
    if (this.room) this.visit(this.o.meetUrl, this.room, this.id, '', undefined, this.o.own).catch(() => {});
  }

  // ------------------------------------------------------------------ the meeting point

  async run() {
    const { room, noteKey } = await meet.deriveSession(this.o.secret);
    this.noteKey = noteKey;
    // One for all: the note names it once
    const make = this.o.certificate || (() => RTCPeerConnection.generateCertificate({ name: 'ECDSA', namedCurve: 'P-256' }));
    this.certificate = await make();
    if (this.ended) return;
    this.room = room;
    let failures = 0;
    while (!this.ended) {
      this.changed = false;
      this.sweep();
      const answers = [...this.peers].filter(([, p]) => p.side && p.stage === 'coming')
        .map(([peerId, p]) => ({ peerId, active: p.active, side: p.side }));
      let pause = this.code ? POLL_PAIRING_MS : POLL_MS;
      try {
        const note = await meet.sealAnswers(noteKey, this.fingerprint, answers);
        const reply = await this.visit(this.o.meetUrl, room, this.id, note, this.abort.signal, this.o.own);
        failures = 0;
        pause = Math.max(pause, Math.min(reply.pollMs, RETRY_MOST_MS));
        for (const text of reply.notes) {
          const offer = await meet.openOffer(noteKey, text);
          if (offer && !this.ended) this.offer(offer);
        }
      } catch (e) {
        if (this.ended) return;
        pause = Math.min(RETRY_MS * 2 ** failures++, RETRY_MOST_MS);
      }
      // An answer goes out at once, but not while the meeting point fails
      if (this.changed && !failures) continue;
      await new Promise((resolve) => {
        const timer = setTimeout(resolve, pause);
        this.wake = () => {
          if (failures && !this.ended) return;
          clearTimeout(timer);
          resolve();
        };
      });
      this.wake = () => {};
    }
  }

  /** Something for the next note, or a wish to ask sooner. */
  hurry() {
    this.changed = true;
    this.wake();
  }

  sweep() {
    for (const [id, p] of this.peers) {
      // Who waits for a word does so as long as a code lives, not for ever in the way of others
      const longest = { coming: CONNECT_MS, asking: CODE_MS, in: Infinity }[p.stage] || IDLE_MS;
      if (this.now() > p.since + longest) this.gone(id);
    }
  }

  offer(offer) {
    const known = this.peers.get(offer.peerId);
    if (known) {
      // The same browser with more ways to it than a moment ago
      if (known.stage === 'coming' && known.side) this.ways(known, offer);
      return;
    }
    // A note stays at the meeting point for half a minute and is seen again and again
    if (this.seen.includes(offer.peerId)) return;
    if ([...this.peers.values()].filter((p) => p.stage === 'coming').length >= MOST_COMING) return;
    this.seen.push(offer.peerId);
    if (this.seen.length > 64) this.seen.shift();
    this.answer(offer).catch((e) => {
      console.warn('companion:', e);
      this.drop(offer.peerId);
    });
  }

  ways(p, offer) {
    offer.side.candidates.forEach((c, i) => {
      const line = meet.candidateLine(c, i);
      const key = line.split(' ').slice(4, 8).join(' ');
      if (p.ways.has(key)) return;
      p.ways.add(key);
      p.pc.addIceCandidate({ candidate: line, sdpMid: offer.mid, sdpMLineIndex: 0 }).catch(() => {});
    });
  }

  async answer(offer) {
    const id = offer.peerId;
    const stun = this.o.stun || '';
    const iceServers = stun === 'off' ? [] : [{ urls: stun ? 'stun:' + stun : STUN_SERVERS }];
    const make = this.o.peer || ((config) => new RTCPeerConnection(config));
    const pc = make({ iceServers, certificates: [this.certificate] });
    const p = { stage: 'coming', since: this.now(), pc, dc: null, side: null, active: true, ways: new Set(),
      joiner: new Joiner(MOST_FIRST), certificate: offer.fingerprint, by: '', name: '', kind: '', number: '', device: '' };
    this.peers.set(id, p);
    const early = [];
    pc.onicecandidate = (e) => {
      if (!e.candidate || !e.candidate.candidate) return;
      if (!p.side) early.push(e.candidate.candidate);
      else if (meet.addCandidate(p.side.candidates, e.candidate.candidate, true)) this.hurry();
    };
    pc.onconnectionstatechange = () => {
      if (pc.connectionState === 'failed' || pc.connectionState === 'closed') this.gone(id);
    };
    pc.ondatachannel = (e) => {
      if (p.dc) return;
      p.dc = e.channel;
      p.dc.binaryType = 'arraybuffer';
      p.dc.onmessage = (m) => this.take(id, new Uint8Array(m.data));
      p.dc.onclose = () => this.gone(id);
      p.stage = 'new'; // it says hello first
      p.since = this.now();
      this.hurry();
    };
    await pc.setRemoteDescription({ type: 'offer', sdp: meet.offerSdp(offer) });
    this.ways(p, offer);
    await pc.setLocalDescription(await pc.createAnswer());
    const mine = meet.describeOffer(pc.localDescription.sdp, true);
    if (!mine) throw new Error('no answer to describe');
    this.fingerprint = mine.fingerprint;
    p.active = !/^a=setup:passive/m.test(pc.localDescription.sdp);
    for (const line of early) meet.addCandidate(mine.side.candidates, line, true);
    p.side = mine.side;
    this.hurry();
  }

  /** The connection is gone, by itself or because we ended it. */
  gone(id) {
    const p = this.drop(id);
    if (p && (p.stage === 'asking' || p.stage === 'in')) this.h.closed(id);
  }

  drop(id) {
    const p = this.peers.get(id);
    if (!p) return null;
    this.peers.delete(id);
    p.pc.onconnectionstatechange = null;
    p.pc.onicecandidate = null;
    if (p.dc) {
      p.dc.onclose = null;
      p.dc.onmessage = null;
    }
    p.pc.close();
    return p;
  }

  // ------------------------------------------------------------------ who gets in

  /** A new code, for a QR code on the screen; the one before does not work any more. */
  newCode() {
    this.code = randomText(9);
    this.codeUntil = this.now() + CODE_MS;
    this.wake();
    return this.code;
  }

  endCode() {
    this.code = '';
  }

  take(id, piece) {
    const p = this.peers.get(id);
    if (!p || p.stage === 'refused') return;
    const text = p.joiner.take(piece);
    if (p.joiner.over) {
      this.gone(id);
      return;
    }
    if (text === null) return;
    const failed = () => this.gone(id);
    if (p.stage === 'new') this.hello(id, p, text).catch(failed);
    else if (p.stage === 'named') this.secret(id, p, text).catch(failed);
    else if (p.stage === 'in') this.h.message(id, text);
  }

  /** Who it is. It hears first that this is the app it means (coplay/include/coplay/companion.h), then tells its secret. */
  async hello(id, p, text) {
    const [word, version, by, device, random, name, kind] = text.split('\n');
    if (word !== 'hello' || version !== String(COMPANION_VERSION) || kind === undefined || random.length < 16) return this.refuse(id, 'version');
    p.by = by === 'token' ? 'token' : 'code';
    const d = this.devices.find((k) => k.id === device);
    const known = p.by === 'token' ? (d ? d.mark : '') : this.now() < this.codeUntil ? this.code : '';
    if (!known) return this.refuse(id, p.by);
    p.stage = 'busy'; // one hello, and one secret: nothing else counts meanwhile
    p.device = p.by === 'token' ? device : '';
    p.name = meet.cleanName(name) || 'Companion';
    p.kind = kind === 'phone' || kind === 'tablet' ? kind : 'computer';
    const proof = await appProof(known, random, this.fingerprint, p.certificate);
    if (this.peers.get(id) !== p) return undefined;
    p.stage = 'named';
    p.number = appNumber(proof);
    this.say(p, `app\n${proof}`);
    return undefined;
  }

  async secret(id, p, text) {
    const [word, secret = ''] = text.split('\n');
    p.stage = 'busy';
    if (word !== 'secret') return this.refuse(id, p.by);
    if (p.by === 'token') {
      const mark = await tokenMark(secret);
      if (this.peers.get(id) !== p) return undefined;
      const device = this.devices.find((d) => d.id === p.device);
      if (!device || !sameText(device.mark, mark)) return this.refuse(id, 'token');
      return this.letIn(id, p, device, secret);
    }
    if (this.now() >= this.codeUntil || !sameText(this.code, secret)) return this.refuse(id, 'code');
    this.code = ''; // once
    p.stage = 'asking';
    p.since = this.now();
    this.say(p, 'wait');
    this.h.ask(id, p.name, p.kind, p.number);
    return undefined;
  }

  full() {
    return [...this.peers.values()].filter((p) => p.stage === 'in').length >= MOST;
  }

  refuse(id, why) {
    const p = this.peers.get(id);
    if (!p) return;
    this.say(p, 'no\n' + why);
    p.stage = 'refused'; // the page closes, or sweep() does
    p.since = this.now();
  }

  letIn(id, p, device, token) {
    if (this.full()) {
      this.refuse(id, 'full');
      return;
    }
    p.stage = 'in';
    p.device = device.id;
    p.joiner = new Joiner(MOST_IN);
    this.say(p, ['ok', device.id, token, RIGHTS[device.rights]].join('\n'));
    this.h.open(id, { ...device });
  }

  async allow(id, rights) {
    const token = randomText(24);
    const mark = await tokenMark(token);
    const p = this.peers.get(id);
    if (!p || p.stage !== 'asking') return;
    if (this.full()) {
      this.refuse(id, 'full'); // and nothing is kept of it: it may ask again
      return;
    }
    const device = { id: randomText(6), mark, name: p.name, kind: p.kind, rights };
    this.devices.push(device);
    this.h.devices(this.devices);
    this.letIn(id, p, device, token);
  }

  deny(id) {
    const p = this.peers.get(id);
    if (p && p.stage === 'asking') this.refuse(id, 'denied');
  }

  setRights(id, rights) {
    for (const d of this.devices) if (d.id === id) d.rights = rights;
  }

  rename(id, name) {
    for (const d of this.devices) if (d.id === id) d.name = name;
  }

  /** Its token does not work any more, and it is out if it is in. */
  forget(id) {
    this.devices = this.devices.filter((d) => d.id !== id);
    for (const [peer, p] of this.peers) {
      if (p.stage !== 'in' || p.device !== id) continue;
      this.h.closed(peer);
      this.refuse(peer, 'token');
    }
  }

  // ------------------------------------------------------------------ messages

  send(id, text) {
    const p = this.peers.get(id);
    return !!p && p.stage === 'in' && text.length <= MOST_OUT && this.say(p, text);
  }

  say(p, text) {
    try {
      for (const piece of pieces(text)) p.dc.send(piece);
      return true;
    } catch (e) {
      return false; // closed in the meantime
    }
  }

  /** Bytes on their way to it: the next state can wait while there are many. */
  waiting(id) {
    const p = this.peers.get(id);
    return p && p.dc ? p.dc.bufferedAmount : 0;
  }
}

/** The link of the QR code: "https://<page>/companion/#KEY?p=CODE", with meet= and stun= as in a browser guest's link. */
export function companionLink(page, secret, code, { meet: point = '', stun = '' } = {}) {
  return `${page}${page.endsWith('/') ? '' : '/'}companion/#${base64UrlEncode(secret)}?p=${code}${point ? '&meet=' + point : ''}${stun ? '&stun=' + stun : ''}`;
}
