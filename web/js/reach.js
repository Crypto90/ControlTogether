// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The way from a browser to an app of ours: the two sealed notes at the meeting point (meet.js), then the direct,
// encrypted connection (WebRTC) with its one data channel. A guest's session goes this way (session.js), and so does
// the companion (companion/link.js). Nothing but the two notes passes a server.

import { hex } from './bytes.js';
import { isProvable } from './hostproof.js';
import * as meet from './meet.js';
import { PROTOCOL_VERSION } from './proto.js';

export const STUN_SERVERS = ['stun:stun.l.google.com:19302', 'stun:stun.cloudflare.com:3478'];

/** A host that lets no browsers in says so in its note: this long it may still change its mind, as while it starts. */
const NO_BROWSERS_MS = 4000;

const nowMs = () => performance.now();
const sleep = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

/**
 * Why the way did not work out: `kind` is 'unsupported', 'routers' (found, and the two routers could not connect),
 * 'meet' (`detail`: what went wrong at the meeting point), 'no-web' (the app is there and does not answer browsers),
 * 'no-host', 'unproven' (somebody is there, but did not show that they are the host the invite names), 'other-day' (that
 * host's note is from another day), 'version'
 * (`detail`: the app's version of the protocol) or 'cancelled'.
 */
export class ReachError extends Error {
  constructor(kind, detail = '') {
    super(kind + (detail === '' ? '' : ': ' + detail));
    this.kind = kind;
    this.detail = detail;
  }
}

/**
 * Finds the app that has this key and opens the data channel to it. An invite that names its host (hostproof.js) leads
 * to that host alone: only notes it signed count, and this browser leaves its own once there is one.
 * @param {object} way
 * @param {Uint8Array} way.secret the key of the invite or of the companion's link
 * @param {string} way.meetUrl
 * @param {string} [way.stun] whom to ask for this browser's address on the internet: the link's choice ("off": nobody),
 *   otherwise the servers the app asks too
 * @param {string} way.label of the data channel, and `way.channel` its options
 * @param {boolean} [way.anyProtocol] the co-play protocol is not spoken there: its version does not matter
 * @param {boolean} [way.names] a page may be what is reached (companion/hostroom.js): this browser's name in its own network too
 * @param {function} way.made (pc, dc) as soon as they are there, so that the caller can end them
 * @param {function} way.gone whether the caller has given up
 * @param {function} way.lost the connection ended after it had been there
 * @param {function} [way.status] (text) how far it is
 * @param {AbortSignal} way.signal
 * @returns {Promise<{pc: RTCPeerConnection, dc: RTCDataChannel, own: Uint8Array, other: Uint8Array, host: Uint8Array|null}>}
 *   with the channel open; own and other: the fingerprints of the two certificates it was made with, this browser's and
 *   the app's; host: the public key of the host that was checked, null where the invite names none
 * @throws {ReachError}
 */
export async function reach(way) {
  const status = way.status || (() => {});
  const { room, noteKey } = await meet.deriveSession(way.secret);
  const peerId = crypto.getRandomValues(new Uint8Array(8));
  peerId[0] |= 1; // never all zeros
  const myId = hex(peerId);
  // A companion's key names nobody
  const named = !way.anyProtocol && await isProvable(way.secret) ? way.secret : null;

  status('Getting ready…');
  const stun = way.stun || '';
  const iceServers = stun === 'off' ? [] : stun ? [{ urls: 'stun:' + stun }] : [{ urls: STUN_SERVERS }];
  const pc = new RTCPeerConnection({ iceServers });
  const dc = pc.createDataChannel(way.label, way.channel);
  dc.binaryType = 'arraybuffer';
  way.made(pc, dc);

  let opened = false;
  let failed = false;
  let wake = () => {};
  const woken = () => new Promise((resolve) => { wake = resolve; });
  dc.onopen = () => {
    opened = true;
    wake();
  };
  pc.onconnectionstatechange = () => {
    if (pc.connectionState === 'failed') {
      failed = true;
      wake();
    }
    if (pc.connectionState === 'failed' || pc.connectionState === 'closed') way.lost();
  };
  dc.onclose = () => way.lost();

  await pc.setLocalDescription(await pc.createOffer());
  const mine = meet.describeOffer(pc.localDescription.sdp, way.names);
  if (!mine) throw new ReachError('unsupported');
  let noteStale = true;
  let gathered = pc.iceGatheringState === 'complete';
  pc.onicecandidate = (e) => {
    if (e.candidate && e.candidate.candidate) {
      if (meet.addCandidate(mine.side.candidates, e.candidate.candidate, way.names)) noteStale = true;
    } else gathered = true;
    wake();
  };
  // A moment for the browser to learn its address on the internet; the note is
  // written again if more turns up later
  const gatherStart = nowMs();
  while (!gathered && nowMs() - gatherStart < 1500
    && !mine.side.candidates.some((c) => c.type === meet.CAND_REFLEXIVE)) {
    await Promise.race([woken(), sleep(100)]);
  }

  status('Looking for the host…');
  const started = nowMs();
  let note = '';
  let hostSeen = false;
  let host = null;
  let otherDay = false;
  let noBrowsersMs = 0;
  let answered = false;
  let answeredMs = 0;
  let remoteSet = false;
  let other = null;
  const added = new Set();
  let meetProblem = '';
  let meetFailures = 0;

  while (!opened && !way.gone()) {
    const elapsed = nowMs() - started;
    if (failed || (answered && nowMs() - answeredMs > 25000)) throw new ReachError('routers');
    if (!answered && elapsed > 20000) {
      if (meetFailures > 3 && !hostSeen) throw new ReachError('meet', meetProblem);
      throw new ReachError(!hostSeen ? 'no-host' : named && !host ? (otherDay ? 'other-day' : 'unproven') : 'no-web');
    }
    if (noBrowsersMs && nowMs() - noBrowsersMs > NO_BROWSERS_MS) throw new ReachError('no-web');

    if (noteStale) {
      noteStale = false;
      note = await meet.sealOffer(noteKey, { peerId, fingerprint: mine.fingerprint, mid: mine.mid, side: mine.side });
    }
    let reply = null;
    const known = !named || host;
    try {
      reply = await meet.visit(way.meetUrl, room, peerId, known ? note : '', way.signal);
      meetFailures = 0;
    } catch (e) {
      if (way.gone()) break;
      meetFailures++;
      meetProblem = e && e.message ? e.message : 'no answer';
    }
    if (reply) {
      if (reply.notes.length) hostSeen = true;
      // Of two notes a host left, before and after an update, the one of our version counts
      let otherProtocol = 0;
      let ours = false;
      for (const text of reply.notes) {
        const answers = await meet.openAnswers(noteKey, text, named);
        if (answers && answers.otherDay) otherDay = true;
        if (!answers || (named && !answers.proof)) continue;
        if (named) {
          host = answers.proof.host;
          noBrowsersMs = answers.proof.noBrowsers ? noBrowsersMs || nowMs() : 0;
        }
        if (!way.anyProtocol && answers.protocol !== PROTOCOL_VERSION) {
          otherProtocol = answers.protocol;
          continue;
        }
        ours = true;
        const answer = answers.answers.find((a) => a.peerId === myId);
        if (!answer) continue;
        if (!remoteSet) {
          remoteSet = true;
          other = answers.fingerprint;
          answered = true;
          answeredMs = nowMs();
          status('Host found, connecting…');
          await pc.setRemoteDescription({ type: 'answer', sdp: meet.answerSdp(mine.mid, answers.fingerprint, answer) });
        }
        for (let i = 0; i < answer.side.candidates.length; i++) {
          const line = meet.candidateLine(answer.side.candidates[i], i);
          const key = line.split(' ').slice(4, 8).join(' ');
          if (added.has(key)) continue;
          added.add(key);
          try {
            await pc.addIceCandidate({ candidate: line, sdpMid: mine.mid, sdpMLineIndex: 0 });
          } catch (e) {
            console.warn('candidate not taken:', line, e);
          }
        }
      }
      if (otherProtocol && !ours && !remoteSet) throw new ReachError('version', otherProtocol);
    }
    // The host is there: now it can have this browser's note
    if (!known && host) continue;
    if (!opened) await Promise.race([woken(), sleep(meetFailures ? 1500 : 700)]);
  }
  if (way.gone()) throw new ReachError('cancelled');

  // The note has done its work
  meet.visit(way.meetUrl, room, peerId, '', way.signal).catch(() => {});
  return { pc, dc, own: mine.fingerprint, other, host };
}
