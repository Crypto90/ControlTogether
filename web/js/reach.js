// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The way from a browser to an app of ours: the two sealed notes at the meeting point (meet.js), then the direct,
// encrypted connection (WebRTC) with its one data channel. A guest's session goes this way (session.js), and so does
// the companion (companion/link.js). Nothing but the two notes passes a server.

import { hex } from './bytes.js';
import * as meet from './meet.js';
import { PROTOCOL_VERSION } from './proto.js';

export const STUN_SERVERS = ['stun:stun.l.google.com:19302', 'stun:stun.cloudflare.com:3478'];

const nowMs = () => performance.now();
const sleep = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

/**
 * Why the way did not work out: `kind` is 'unsupported', 'routers' (found, and the two routers could not connect),
 * 'meet' (`detail`: what went wrong at the meeting point), 'no-web' (the app is there and does not answer browsers),
 * 'no-host', 'version' (`detail`: the app's version of the protocol) or 'cancelled'.
 */
export class ReachError extends Error {
  constructor(kind, detail = '') {
    super(kind + (detail === '' ? '' : ': ' + detail));
    this.kind = kind;
    this.detail = detail;
  }
}

/**
 * Finds the app that has this key and opens the data channel to it.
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
 * @returns {Promise<{pc: RTCPeerConnection, dc: RTCDataChannel, own: Uint8Array, other: Uint8Array}>} with the channel
 *   open; own and other: the fingerprints of the two certificates it was made with, this browser's and the app's
 * @throws {ReachError}
 */
export async function reach(way) {
  const status = way.status || (() => {});
  const { room, noteKey } = await meet.deriveSession(way.secret);
  const peerId = crypto.getRandomValues(new Uint8Array(8));
  peerId[0] |= 1; // never all zeros
  const myId = hex(peerId);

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
  let answered = false;
  let answeredMs = 0;
  let hostProtocol = 0;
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
      throw new ReachError(hostSeen ? 'no-web' : 'no-host');
    }

    if (noteStale) {
      noteStale = false;
      note = await meet.sealOffer(noteKey, { peerId, fingerprint: mine.fingerprint, mid: mine.mid, side: mine.side });
    }
    let reply = null;
    try {
      reply = await meet.visit(way.meetUrl, room, peerId, note, way.signal);
      meetFailures = 0;
    } catch (e) {
      if (way.gone()) break;
      meetFailures++;
      meetProblem = e && e.message ? e.message : 'no answer';
    }
    if (reply) {
      if (reply.notes.length) hostSeen = true;
      for (const text of reply.notes) {
        const answers = await meet.openAnswers(noteKey, text);
        if (!answers) continue;
        hostProtocol = answers.protocol;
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
    }
    if (!way.anyProtocol && hostProtocol && hostProtocol !== PROTOCOL_VERSION) throw new ReachError('version', hostProtocol);
    if (!opened) await Promise.race([woken(), sleep(meetFailures ? 1500 : 700)]);
  }
  if (way.gone()) throw new ReachError('cancelled');

  // The note has done its work
  meet.visit(way.meetUrl, room, peerId, '', way.signal).catch(() => {});
  return { pc, dc, own: mine.fingerprint, other };
}
