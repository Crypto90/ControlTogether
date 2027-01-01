// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One guest's connection to a host: finding it through the meeting point,
// the direct connection (WebRTC), and the co-play protocol on top of it.
// Picture, sound and controllers go straight from browser to host and back;
// only the two notes that set the connection up pass a server.

import { bytesEqual, concat } from './bytes.js';
import { checkNewKey, nonceOfBrowser } from './hostproof.js';
import { ReachError, reach } from './reach.js';
import * as P from './proto.js';
import { FrameAssembler } from './video.js';
import { saneImage } from './imagecheck.js';

const HELLO_INTERVAL_MS = 250;
/** How long a guest waits for a host that lets each newcomer in by hand. */
const ADMISSION_TIMEOUT_MS = 120000;
const PING_INTERVAL_MS = 500;
const FAST_PING_INTERVAL_MS = 100;
const FAST_PINGS = 5;
/** How often the page tells the host how the picture arrives and plays here (StatsUp). */
const STATS_INTERVAL_MS = 1000;

/** What a stats report counts from one to the next (Session.report). */
function newReport() {
  return { at: 0, bytes: 0, fragments: 0, nacks: 0, frames: 0, timeSum: 0, timeCount: 0, times: [],
    lastAt: -1, lastCapture: 0, jitterMs: 0, jitterKnown: false };
}
/** Which picture this guest wants: sent this often until the host says it has it, then this often. */
const PICTURE_UP_INTERVAL_MS = 300;
const PICTURE_UP_REFRESH_MS = 5000;
/**
 * A key frame the decoder waits for is asked for again after this long (or two round trips), and only now and then
 * after a few tries: each one is made for everybody on that picture (coplay Client).
 */
const KEYFRAME_AGAIN_MS = 500;
const KEYFRAME_AGAIN_LATER_MS = 2000;
const KEYFRAME_QUICK_ASKS = 6;
/** The session states name other parameter sets than ours for this long: theirs got lost. */
const CONFIG_MISSING_MS = 300;
/** Refresh of an unchanged controller state; must stay well below the host's stale time. */
const INPUT_REFRESH_MS = 40;
/** A changed state is sent this many times in quick succession to survive packet loss. */
const INPUT_BURST = 3;
const INPUT_BURST_SPACING_MS = 4;
const HOST_TIMEOUT_MS = 6000;
const CHAT_RESEND_MS = 400;
const CHAT_GIVE_UP_MS = 20000;
/** A request to hand control on goes out again after this long, a few times. */
const CONTROL_RESEND_MS = 120;

/** Why joining did not work, in words for the person in front of the screen. */
/**
 * Found, and the two routers could not connect: the same steps as in the app
 * (coplay/src/reachhelp.cpp, GuestUnreachedText), with the port browsers come in on,
 * one above the sharing port unless the host changed it. A line each.
 */
export const UNREACHED_TEXT = 'The host is sharing, but your two routers could not connect. Try these, easiest first:\n'
  + '1. Use your home Wi-Fi instead of mobile data.\n'
  + '2. The host opens UDP port 9411 on their router to their computer.\n'
  + '3. The host shares through a relay: then everybody gets in.';

export class JoinError extends Error {
  constructor(message, kind = 'failed') {
    super(message);
    this.kind = kind;
  }
}

const nowMs = () => performance.now();

/** A sequence number that may start over after a pause, like VoiceSequence in the app. */
class LooseSequence {
  constructor() {
    this.have = false;
    this.last = 0;
    this.lastMs = 0;
  }

  accept(seq, now) {
    if (this.have && now - this.lastMs < 2000 && ((seq - this.last) | 0) <= 0) return false;
    this.have = true;
    this.last = seq;
    this.lastMs = now;
    return true;
  }
}

/** Which webcam pictures of one player are taken: about 20 a second, each whole (CamRate, coplay/media.h). */
export class CamRate {
  constructor() {
    this.taken = null;
    this.leftOut = null;
    this.lastMs = 0;
    this.creditMs = 500;
  }

  accept(seq, now) {
    const since = Math.max(0, now - this.lastMs);
    // Silent for a while: the sender may have started over with any number
    if (since > 1000) this.reset();
    this.lastMs = now;
    this.creditMs = Math.min(this.creditMs + since, 500);
    if (seq === this.taken) return true;
    if (this.leftOut !== null && ((seq - this.leftOut) | 0) <= 0) return false;
    if (this.taken !== null && ((seq - this.taken) | 0) < 0) return false;
    if (this.creditMs < 50) {
      this.leftOut = seq;
      return false;
    }
    this.creditMs -= 50;
    this.taken = seq;
    return true;
  }

  /** The webcam was switched off: the next one may start with any number. */
  reset() {
    this.taken = this.leftOut = null;
  }
}

export class Session {
  /**
   * @param {object} options
   * @param {Uint8Array} options.secret the invite's key
   * @param {string} options.meetUrl
   * @param {string} options.name
   * @param {Uint8Array} options.playerId 8 random bytes, the same for as long as the page is open
   * @param {() => string[]} [options.wears] what we wear that everybody sees ("entrance:<id>"), asked at
   *   each Hello; sent only with the supporter's proof (supporterSign), which covers it
   * @param {object} handlers called as things happen; every one is optional
   */
  constructor(options, handlers) {
    this.options = options;
    this.h = handlers || {};
    this.pc = null;
    this.dc = null;
    this.closed = false;
    this.connected = false;
    this.welcome = null;
    this.state = null;
    this.haveState = false;
    this.want = options.want !== undefined ? options.want : (P.WANT_VIDEO | P.WANT_AUDIO | P.WANT_VOICE | P.WANT_CAMS);
    this.controller = P.CONTROLLER_NONE;
    this.media = 0;
    this.battery = P.BATTERY_UNKNOWN;
    this.rttMs = 0;
    this.pingId = 0;
    this.pingsSent = 0;
    this.lastPingMs = 0;
    this.pingNow = false;
    this.lastRxMs = 0;
    this.pad = P.emptyPad();
    this.inputSeq = 0;
    this.inputBurst = 0;
    this.lastInputMs = 0;
    this.assembler = new FrameAssembler();
    // A browser hands messages over in batches, between other work: a gap of a few
    // milliseconds inside a frame is no sign of loss yet
    this.assembler.nackDelayMs = 20;
    this.videoConfigId = 0;
    this.haveVideoConfig = false;
    // Another VideoConfig than ours that the session states name, and since when (noteConfigId)
    this.missingConfigId = 0;
    this.missingConfigSinceMs = 0;
    // A key frame is wanted until one is here; when it was asked for last, and how often
    this.keyframeWanted = false;
    this.keyframeAskedMs = -Infinity;
    this.keyframeAsks = 0;
    // Which picture this guest wants (setPicture), told until the host has it; what it gets
    this.pictureChoice = options.picture !== undefined ? options.picture : P.PICTURE_AUTO;
    this.pictureFlags = 0;
    this.pictureDue = true;
    this.pictureUpMs = 0;
    /** What the host said last (P.readPicture), or null: an older host, the original. */
    this.picture = null;
    this.haveAudio = false;
    this.lastAudioSeq = 0;
    this.haveMusic = false;
    this.lastMusicSeq = 0;
    /** Our presses of the room's music's controls, numbered (the host acts on each once). */
    this.musicControlSeq = 0;
    /** Our own music's frames to the room, numbered. */
    this.musicUpSeq = 0;
    this.voiceIn = new Map();
    this.camRates = new Map(); // slot -> CamRate
    this.voiceSeq = 0;
    this.camSeq = 0;
    this.haveHaptics = false;
    // A host's ask whether we are its friend (onFriendAsk): our Hello's nonce, the ask, our answer
    this.helloNonce = null;
    this.friendAsk = null;
    this.friendProof = null;
    this.friendBusy = false;
    this.friendAnswerAt = 0;
    this.lastHapticsSeq = 0;
    this.haveInputs = false;
    this.lastInputsSeq = 0;
    this.chatSeen = [];
    this.chatOut = new Map();
    this.chatUpSeq = 0;
    // Read marks and reactions (coplay Client): as the host told them, the newest mark number
    // applied for each thing, how far this player has read, and its reactions on their way
    this.chatMarks = P.newChatMarks();
    this.marksApplied = new Map();
    this.readWanted = 0;
    this.readSentMs = 0;
    this.readFirstMs = 0;
    this.reactionsOut = [];
    this.deletesOut = [];
    // Emotes (coplay protocol.h): our count (from a random start, as a player who comes back starts
    // elsewhere), when the last went, ours to send once more, and who sent what lately (each once)
    this.emoteId = (Math.random() * 0x10000) | 0;
    this.emoteSentMs = -Infinity;
    this.emoteRepeats = [];
    /** The last clip heard of from each player (slot): it is told twice. */
    this.clipsSeen = new Map();
    this.emotesSeen = [];
    /** The number of the last new key of the invite taken (onNewKey). */
    this.newKeyNumber = 0;
    this.newKeySecret = null;
    /** With an invite that names its host (hostproof.js): the host's public key, the invite we came with and our Hello's nonce. */
    this.proven = null;
    /** Handing control on: sent a few times, until the state shows it is done. */
    this.controlSeq = 0;
    this.controlOut = null;
    this.timer = 0;
    this.abort = new AbortController();
    this.stats = { packets: 0, bytes: 0, audioFrames: 0, musicFrames: 0 };
    /**
     * The report of how the picture arrives and plays here (statsFrame), once a second for the
     * host's statistics: what arrived since the last one, and what the page tells (setShownStats).
     */
    this.report = newReport();
    this.shownStats = { fps: -1, decodeMs: -1, dropped: -1 };
    this.blobs = new Map(); // what is being fetched: key -> {ref, data, got, asked}
    this.blobsDone = new Map(); // key -> Uint8Array
    this.lastBlobPollMs = 0;
  }

  status(text) {
    if (this.h.onStatus && !this.closed) this.h.onStatus(text);
  }

  // ------------------------------------------------------------------ getting in

  /**
   * Finds the host and connects. Resolves once the host has let this guest in.
   * @throws {JoinError}
   */
  async connect() {
    if (typeof RTCPeerConnection !== 'function') {
      throw new JoinError('This browser has no WebRTC, which the direct connection to the host needs.', 'unsupported');
    }
    const { secret, meetUrl, stun } = this.options;
    let way;
    try {
      way = await reach({
        secret, meetUrl, stun, label: 'psrpt',
        // Like UDP: no order, nothing sent again. The protocol repairs what it needs itself.
        channel: { ordered: false, maxRetransmits: 0 },
        made: (pc, dc) => { this.pc = pc; this.dc = dc; },
        status: (text) => this.status(text),
        gone: () => this.closed,
        signal: this.abort.signal,
        lost: () => { if (this.connected) this.lost('timeout'); },
      });
    } catch (e) {
      if (!(e instanceof ReachError)) throw e;
      throw new JoinError({
        unsupported: 'This browser describes its connection in a way this page does not understand.',
        routers: UNREACHED_TEXT,
        meet: `The meeting point could not be reached (${e.detail}). Check your internet connection.`,
        'no-web': 'The host is sharing, but its app did not answer a web browser. '
          + 'It needs a version that lets friends join from a browser, with "Browsers allowed" switched on on its Host page.',
        'no-host': 'No answer from the host, and it is not at the meeting point either. Check the link, and that the host is sharing right now.',
        unproven: 'Somebody is there with this invite, but could not show that they made it, or does not let web browsers in. Ask your host.',
        'other-day': 'What the host left at the meeting point is from another day. Check that the date and time are right on both devices, and that the host is sharing right now.',
        version: versionMessage(Number(e.detail) || 0),
        cancelled: 'Cancelled',
      }[e.kind] || e.message, e.kind);
    }

    this.status('Connected, saying hello…');
    // It names both certificates: the host sees that nobody sits in between
    const nonce = await nonceOfBrowser(way.other, way.own);
    if (way.host) this.proven = { host: way.host, secret, nonce };
    await this.handshake(nonce);
  }

  /** Whether the host has shown that it made the invite we came with; false where the invite cannot tell. */
  get hostChecked() {
    return !!this.proven;
  }

  async handshake(nonce = crypto.getRandomValues(new Uint8Array(16))) {
    const dc = this.dc;
    // A host that asks whether we are its friend binds the answer to it (onFriendAsk)
    this.helloNonce = nonce;
    // That we support the project: the looks server's proof, signed for this Hello (never the key)
    let supporter = null;
    try {
      supporter = this.options.supporterSign ? await this.options.supporterSign(nonce) : null;
    } catch (e) {
      supporter = null;
    }
    const hello = P.helloFrame({
      nonce,
      want: this.want,
      controller: this.controller,
      name: this.options.name,
      avatar: this.options.avatar ? this.options.avatar.ref : null,
      media: this.media,
      battery: this.battery,
      playerId: this.options.playerId,
      // How our controller looks: a free colour, or a skin whose file the host fetches from us
      look: this.options.look ? { kind: this.options.look.kind, colour: this.options.look.colour, colourDs4: this.options.look.colourDs4 || '',
        colourXb: this.options.look.colourXb || '', skin: this.options.look.skin ? this.options.look.skin.ref : null } : null,
      supporterProof: supporter ? supporter.proof : '',
      supporterSig: supporter ? supporter.sig : null,
      // What we wear that everybody sees (the entrance we arrive in): a supporter's, with the proof above
      wears: supporter && typeof this.options.wears === 'function' ? this.options.wears() : [],
      // A streamer's viewer queue called us (docs/viewer-queue.md): its one-time ticket lets us in
      ticket: typeof this.options.ticket === 'string' ? this.options.ticket : '',
    });
    let resolve;
    let reject;
    const done = new Promise((res, rej) => {
      resolve = res;
      reject = rej;
    });
    dc.onmessage = (e) => {
      const data = new Uint8Array(e.data);
      if (!data.length) return;
      if (data[0] === P.PT.Welcome) {
        const w = P.readWelcome(data.subarray(1));
        if (w && !this.welcome) {
          this.welcome = w;
          resolve();
        }
      } else if (data[0] === P.PT.Waiting) {
        // A host that lets each newcomer in by hand: it may take a while
        if (!waitingSince) {
          waitingSince = nowMs();
          this.status('Waiting for the host to let you in…');
        }
      } else if (data[0] === P.PT.Reject) {
        const reason = P.readReject(data.subarray(1));
        const why = {
          [P.REJECT_FULL]: ['The session is full.', 'full'],
          [P.REJECT_VERSION]: [versionMessage(0), 'version'],
          [P.REJECT_REFUSED]: ['The host did not let you in.', 'refused'],
          [P.REJECT_LOCKED]: ['The host has closed the session to newcomers.', 'locked'],
        }[reason] || ['The host declined the connection.', 'failed'];
        reject(new JoinError(why[0], why[1]));
      } else if (this.welcome) this.onMessage(data); // nothing may get lost between the two
    };
    const started = nowMs();
    let waitingSince = 0;
    const repeat = setInterval(() => {
      if (this.welcome || this.closed) return;
      if (waitingSince && nowMs() - waitingSince > ADMISSION_TIMEOUT_MS) {
        reject(new JoinError('The host did not answer your request to join.', 'failed'));
      } else if (!waitingSince && nowMs() - started > 8000) {
        reject(new JoinError('The host did not answer. Try again.', 'failed'));
      } else if (dc.readyState === 'open') dc.send(hello);
    }, HELLO_INTERVAL_MS);
    try {
      if (dc.readyState === 'open') dc.send(hello);
      await done;
    } finally {
      clearInterval(repeat);
    }
    if (this.closed) throw new JoinError('Cancelled', 'cancelled');

    this.connected = true;
    this.lastRxMs = nowMs();
    dc.onmessage = (e) => this.onMessage(new Uint8Array(e.data));
    // The host counts this guest in from its Hello on; from here it is kept informed
    this.timer = setInterval(() => this.tick(), 4);
    this.sendPing();
    if (this.h.onWelcome) this.h.onWelcome(this.welcome);
  }

  // ------------------------------------------------------------------ sending

  send(bytes) {
    const dc = this.dc;
    if (!dc || dc.readyState !== 'open') return false;
    try {
      dc.send(bytes);
      return true;
    } catch (e) {
      return false;
    }
  }

  sendPing() {
    this.pingId++;
    this.pingsSent++;
    this.lastPingMs = nowMs();
    this.send(P.pingFrame({
      id: this.pingId,
      sentUs: Math.round(performance.now() * 1000),
      want: this.want,
      rtt: Math.round(this.rttMs),
      controller: this.controller,
      media: this.media,
      battery: this.battery,
    }));
  }

  /** What the host should send: WANT_* flags. */
  setWant(want) {
    if (want === this.want) return;
    const videoOn = (want & P.WANT_VIDEO) && !(this.want & P.WANT_VIDEO);
    this.want = want;
    if (videoOn) {
      // The host sends its parameter sets again, for the player made anew: also when they are the same ones
      this.haveVideoConfig = false;
      this.assembler.reset();
      this.report = newReport();
    }
    this.pingNow = true;
  }

  /**
   * What only the page knows, for the report to the host: pictures shown a second, a picture's time
   * in the decoder (ms), pictures that arrived but were not shown. A negative one is not known.
   */
  setShownStats(fps, decodeMs, dropped) {
    this.shownStats = { fps, decodeMs, dropped };
  }

  /** A whole picture arrived now: its time since the one before, and the jitter (the app's Client::NoteFrameArrived). */
  noteFrameArrived(frame, now = performance.now()) {
    const r = this.report;
    r.frames++;
    if (r.lastAt >= 0 && now >= r.lastAt) {
      const gap = now - r.lastAt;
      r.timeSum += gap;
      r.timeCount++;
      if (r.times.length >= P.MAX_REPORT_FRAME_TIMES) r.times.shift();
      r.times.push(Math.min(255, Math.round(gap * 2)));
      // RFC 3550's interarrival jitter on the capture times (the host's clock, which wraps)
      const captured = (frame.captureMs - r.lastCapture) | 0;
      const d = Math.abs(gap - captured);
      if (d < 1000) r.jitterMs += (d - r.jitterMs) / 16;
      r.jitterKnown = true;
    }
    r.lastAt = now;
    r.lastCapture = frame.captureMs >>> 0;
  }

  /** Once a second while the picture comes: how it arrives and plays here (StatsUp). */
  sendStats(now) {
    const r = this.report;
    const a = this.assembler.stats;
    if (!r.at) {
      Object.assign(r, { at: now, bytes: this.stats.bytes, fragments: a.fragments, nacks: a.nackFragments });
      return;
    }
    const elapsed = now - r.at;
    if (elapsed < STATS_INTERVAL_MS) return;
    const fragments = a.fragments - r.fragments;
    const nacks = a.nackFragments - r.nacks;
    const shown = this.shownStats;
    this.send(P.statsFrame({
      fps: (r.frames * 1000) / elapsed,
      shownFps: shown.fps,
      kbps: ((this.stats.bytes - r.bytes) * 8) / elapsed,
      lossPermille: fragments + nacks > 0 ? (nacks * 1000) / (fragments + nacks) : 0,
      frameTimeMs: r.timeCount ? r.timeSum / r.timeCount : -1,
      jitterMs: r.jitterKnown ? r.jitterMs : -1,
      decodeMs: shown.decodeMs,
      framesLost: a.dropped,
      framesDropped: shown.dropped,
      frameTimes: r.times,
    }));
    Object.assign(r, { at: now, bytes: this.stats.bytes, fragments: a.fragments, nacks: a.nackFragments,
      frames: 0, timeSum: 0, timeCount: 0, times: [] });
  }

  setController(kind, battery = P.BATTERY_UNKNOWN) {
    if (kind === this.controller && battery === this.battery) return;
    this.controller = kind;
    this.battery = battery;
    this.pingNow = true;
  }

  /** What this player contributes to the conversation: MEDIA_* flags. */
  setMedia(media) {
    if (media === this.media) return;
    this.media = media;
    this.pingNow = true;
  }

  /** The state of this player's controller; sent at once when it changed. */
  setPad(pad) {
    if (!this.connected) return;
    if (P.padEquals(pad, this.pad) && this.inputSeq !== 0) return;
    this.pad = P.copyPad(pad);
    this.inputBurst = INPUT_BURST - 1;
    this.sendInput();
  }

  sendInput() {
    this.inputSeq = (this.inputSeq + 1) >>> 0;
    this.lastInputMs = nowMs();
    this.send(P.inputFrame(this.inputSeq, this.pad));
  }

  /** Asks the host to switch its game computer (1 Game Mode, 2 Desktop Mode); it acts on the first that arrives. */
  requestModeSwitch(mode) {
    if (!this.connected) return;
    for (let i = 0; i < 3; i++) this.send(P.modeSwitchFrame(mode));
  }

  /**
   * Presses a control of the room's music (P.MUSIC_PLAY …), where the host lets guests; `track`
   * is the MusicNow track it was pressed on. Sent three times, the host acts on it once.
   */
  sendMusicControl(action, track, positionMs = 0) {
    if (!this.connected) return;
    const frame = P.musicControlFrame(++this.musicControlSeq, action, track, positionMs);
    for (let i = 0; i < 3; i++) this.send(frame);
  }

  /** One Opus frame of our own music to the room, where the host lets guests play theirs. */
  sendMusicUp(opus) {
    if (!this.connected) return;
    this.send(P.musicUpFrame(++this.musicUpSeq, opus));
  }

  /** What our own music is (kind 0 when it stops); again every two seconds while it plays. */
  sendMusicNowUp(m) {
    if (!this.connected) return;
    this.send(P.musicNowUpFrame(m));
  }

  /** Asks the host to wake its sleeping console; it acts on the first that arrives. */
  requestWake() {
    if (!this.connected) return;
    for (let i = 0; i < 3; i++) this.send(P.wakeFrame());
  }

  /** Mouse and keyboard for a game on the host's computer; sent at once, and again a moment later. */
  setKeyMouse(km) {
    if (!this.connected) return;
    this.keyMouse = km;
    this.keyMouseBurst = INPUT_BURST - 1;
    this.sendKeyMouse();
  }

  sendKeyMouse() {
    this.keyMouseSeq = ((this.keyMouseSeq || 0) + 1) >>> 0;
    this.lastKeyMouseMs = nowMs();
    this.send(P.keyMouseFrame(this.keyMouseSeq, this.keyMouse));
  }

  /** One picture of the own webcam, as JPEG. */
  sendCamFrame(jpeg) {
    if (!this.connected) return;
    this.camSeq = (this.camSeq + 1) >>> 0;
    for (const packet of P.camUpFrames(this.camSeq, jpeg)) this.send(packet);
  }

  sendVoice(opus) {
    if (!this.connected || !opus.length || opus.length > P.MAX_VOICE_FRAME) return;
    this.voiceSeq = (this.voiceSeq + 1) >>> 0;
    this.send(P.voiceUpFrame(this.voiceSeq, opus));
  }

  /**
   * @param {string} text
   * @param {number} [reply] the message it answers (the host's numbering), 0 for none
   * @returns {number} the message's own number, 0 if it could not be sent
   */
  sendChat(text, reply = 0) {
    const clean = text.trim();
    if (!this.connected || !clean) return 0;
    const id = ++this.chatUpSeq;
    const payload = P.chatUpFrame(id, clean, reply);
    this.chatOut.set(id, { payload, firstMs: nowMs(), lastMs: nowMs() });
    this.send(payload);
    return id;
  }

  /** The chat is read up to this message (the host's numbering); told again until the host's marks show it. */
  setChatRead(seq) {
    if (!this.connected || this.closed || !seq || seq <= this.readWanted) return;
    this.readWanted = seq;
    this.readSentMs = this.readFirstMs = nowMs();
    this.send(P.chatSeenFrame(seq));
  }

  /**
   * An emote of ours (a pack's id and its 0..7), to everybody through the host and to onEmote right
   * away; sent once more a moment later. A pack other than the free one only a supporter sends here
   * (the Hello's proof says so; the page buys none). False sooner than a second after the last one.
   */
  sendEmote(pack, index) {
    if (!this.connected || this.closed || !this.welcome || !P.validEmotePack(pack) || !(index >= 0 && index < P.EMOTES_PER_PACK)) return false;
    const now = nowMs();
    if (now - this.emoteSentMs < P.EMOTE_GAP_MS) return false;
    this.emoteSentMs = now;
    this.emoteId = (this.emoteId + 1) & 0xffff;
    const payload = P.emoteUpFrame(this.emoteId, pack, index);
    this.send(payload);
    this.emoteRepeats.push({ at: now + P.EMOTE_REPEAT_MS, payload });
    const e = { slot: this.welcome.slot, id: this.emoteId, pack, index };
    this.emoteIsNew(e.slot, e.id, now);
    if (this.h.onEmote) this.h.onEmote({ ...e, mine: true });
    return true;
  }

  /** This player saved a clip of the last seconds: everybody is told, through the host; nothing of the clip is sent. */
  tellClip(seconds) {
    if (!this.connected || this.closed || !this.welcome) return;
    this.clipId = this.clipId === undefined ? Math.floor(Math.random() * 0x10000) : (this.clipId + 1) & 0xffff;
    const payload = P.clipUpFrame(this.clipId, seconds);
    this.clipsSeen.set(this.welcome.slot, this.clipId);
    this.send(payload);
    this.emoteRepeats.push({ at: nowMs() + P.EMOTE_REPEAT_MS, payload });
  }

  /** Whether an emote (slot, id) is new here: each comes twice. */
  emoteIsNew(slot, id, now) {
    this.emotesSeen = this.emotesSeen.filter((s) => now - s.at < 10000);
    if (this.emotesSeen.some((s) => s.slot === slot && s.id === id)) return false;
    this.emotesSeen.push({ slot, id, at: now });
    if (this.emotesSeen.length > 64) this.emotesSeen.shift();
    return true;
  }

  /** This player's reaction to a message, given or taken back; sent again until the host shows it. */
  react(seq, emoji, on) {
    if (!this.connected || this.closed || !seq || !P.validReaction(emoji)) return;
    const now = nowMs();
    // The newest wish for that reaction is the one that counts
    this.reactionsOut = this.reactionsOut.filter((o) => !(o.seq === seq && o.emoji === emoji));
    const payload = P.chatReactUpFrame(seq, emoji, on);
    this.reactionsOut.push({ seq, emoji, on, payload, firstMs: now, lastMs: now });
    this.send(payload);
  }

  /** Deletes an own message for everybody; asked again until the host's mark shows it (or given up). */
  deleteChat(seq) {
    if (!this.connected || this.closed || !seq || this.chatMarks.deleted.has(seq)) return;
    const now = nowMs();
    this.deletesOut = this.deletesOut.filter((o) => o.seq !== seq);
    this.deletesOut.push({ seq, firstMs: now, lastMs: now });
    this.send(P.chatDeleteUpFrame(seq));
  }

  /**
   * While this player is in control: hands it to another player (0: back to the host), where the
   * host lets them (TURN_HOST_PICKS with CONTROL_MAY_PASS).
   */
  passControl(slot) {
    this.sendControl(P.CONTROL_PASS_TO, slot);
  }

  /** While it is this player's turn (TURN_TURNS): ends it, the next player's begins. */
  endTurn() {
    this.sendControl(P.CONTROL_END_TURN, 0);
  }

  sendControl(action, slot) {
    if (!this.connected || this.closed) return;
    this.controlSeq = (this.controlSeq + 1) & 0xffff;
    const payload = P.controlUpFrame(this.controlSeq, action, slot);
    this.controlOut = { payload, left: 3, lastMs: nowMs() };
    this.send(payload);
  }

  /** Whether this player has given that reaction to a message, as the host last said. */
  reacted(seq, emoji) {
    const kinds = this.chatMarks.reactions.get(seq);
    const slots = kinds ? kinds.get(emoji) : null;
    return !!slots && !!this.welcome && slots.includes(this.welcome.slot);
  }

  /** Reactions and the read mark again, until the host's marks show them. */
  resendMarks(now) {
    // Handing control on, a few times: the host acts on it once
    if (this.controlOut && this.controlOut.left > 0 && now - this.controlOut.lastMs >= CONTROL_RESEND_MS) {
      this.controlOut.left--;
      this.controlOut.lastMs = now;
      this.send(this.controlOut.payload);
    }
    // Deleting, until the host's mark shows it (or given up like a message)
    this.deletesOut = this.deletesOut.filter((o) => now - o.firstMs <= CHAT_GIVE_UP_MS);
    for (const o of this.deletesOut) {
      if (now - o.lastMs >= CHAT_RESEND_MS) {
        o.lastMs = now;
        this.send(P.chatDeleteUpFrame(o.seq));
      }
    }
    this.reactionsOut = this.reactionsOut.filter((o) => now - o.firstMs <= CHAT_GIVE_UP_MS);
    for (const o of this.reactionsOut) {
      if (now - o.lastMs >= CHAT_RESEND_MS) {
        o.lastMs = now;
        this.send(o.payload);
      }
    }
    // A host without read marks never shows it: given up like a message, told again with the next one read
    const own = this.welcome ? this.chatMarks.read.get(this.welcome.slot) || 0 : 0;
    if (this.readWanted && own < this.readWanted && now - this.readFirstMs <= CHAT_GIVE_UP_MS &&
      now - this.readSentMs >= CHAT_RESEND_MS * 3) {
      this.readSentMs = now;
      this.send(P.chatSeenFrame(this.readWanted));
    }
  }

  /** Asks the host for a key frame, and again until one is here: the request or the key frame may get lost. */
  requestKeyframe() {
    const now = nowMs();
    if (this.keyframeWanted && now - this.keyframeAskedMs < KEYFRAME_AGAIN_MS) return;
    this.keyframeWanted = true;
    this.keyframeAsks = 0;
    this.askKeyframe(now);
  }

  askKeyframe(now) {
    this.keyframeAsks++;
    this.keyframeAskedMs = now;
    this.send(new Uint8Array([P.PT.KeyframeRequest]));
  }

  /** Whether to ask (again) for a key frame that the assembler does not wait for (requestKeyframe, noteConfigId). */
  keyframeDue(now) {
    if (!this.keyframeWanted) return false;
    const wait = this.keyframeAsks < KEYFRAME_QUICK_ASKS ? Math.max(KEYFRAME_AGAIN_MS, this.rttMs * 2) : KEYFRAME_AGAIN_LATER_MS;
    return !this.keyframeAsks || now - this.keyframeAskedMs >= wait;
  }

  /**
   * What the session state says the host's parameter sets are: others than ours for a while, and theirs
   * got lost. They come with the next key frame.
   */
  noteConfigId(id, now) {
    if (!id || !(this.want & P.WANT_VIDEO) || (this.haveVideoConfig && id === this.videoConfigId)) {
      this.missingConfigId = 0;
    } else if (id !== this.missingConfigId) {
      this.missingConfigId = id;
      this.missingConfigSinceMs = now;
    } else if (now - this.missingConfigSinceMs >= CONFIG_MISSING_MS) this.keyframeWanted = true;
  }

  /**
   * Which picture this guest wants (P.PICTURE_AUTO, _ORIGINAL, _SMALLER), and whether it cannot
   * decode the original at all: told to the host until it says it has it.
   */
  setPicture(choice, cannotDecodeOriginal = this.pictureFlags !== 0) {
    const flags = cannotDecodeOriginal ? P.PICTURE_CANNOT_DECODE_ORIGINAL : 0;
    if (choice === this.pictureChoice && flags === this.pictureFlags) return;
    this.pictureChoice = choice;
    this.pictureFlags = flags;
    this.pictureDue = true;
    this.pictureUpMs = 0;
  }

  /** Until the host has it, often; then now and then, so that a lost change still arrives (coplay Client). */
  sendPicture(now) {
    const interval = this.pictureDue ? PICTURE_UP_INTERVAL_MS : PICTURE_UP_REFRESH_MS;
    if (this.pictureUpMs && now - this.pictureUpMs < interval) return;
    this.pictureUpMs = now;
    this.send(P.pictureUpFrame(this.pictureChoice, this.pictureFlags));
  }

  // ------------------------------------------------------------------ receiving

  onMessage(data) {
    if (data.length < 1 || this.closed) return;
    const now = nowMs();
    this.lastRxMs = now;
    this.stats.packets++;
    this.stats.bytes += data.length;
    const payload = data.subarray(1);
    switch (data[0]) {
      case P.PT.Pong: {
        const pong = P.readPong(payload);
        if (!pong) break;
        const sample = Math.max(0, performance.now() - pong.sentUs / 1000);
        this.rttMs = this.rttMs ? (this.rttMs * 7 + sample) / 8 : sample;
        this.assembler.rttMs = this.rttMs;
        break;
      }
      case P.PT.State: {
        const s = P.readState(payload);
        if (!s) break;
        const newer = this.haveState ? (s.seq - this.state.seq) | 0 : 1;
        // A switch to the other picture is no new state, but the state names its parameter sets
        if (newer >= 0) this.noteConfigId(s.videoConfigId, now);
        if (newer <= 0) break;
        this.haveState = true;
        // When it came, so that a turn's clock can be counted down from it
        s.receivedMs = nowMs();
        this.state = s;
        if (this.controlOut && this.welcome && s.control.holder !== this.welcome.slot) this.controlOut = null;
        for (const [slot, rate] of this.camRates) {
          if (!s.participants.some((p) => p.slot === slot && (p.media & P.MEDIA_CAMERA))) rate.reset();
        }
        for (const p of s.participants) {
          this.wantBlob(p.avatar);
          if (p.look && p.look.kind === P.LOOK_SKIN) this.wantBlob(p.look.skin);
        }
        if (this.h.onState) this.h.onState(s);
        break;
      }
      case P.PT.VideoConfig: {
        if (payload.length < 3) break;
        const id = (payload[0] << 8) | payload[1];
        if (!id || (this.haveVideoConfig && id === this.videoConfigId)) break;
        const otherStep = this.haveVideoConfig && P.configStep(id) !== P.configStep(this.videoConfigId);
        this.haveVideoConfig = true;
        this.videoConfigId = id;
        this.missingConfigId = 0;
        // Frames encoded against the old parameter sets are of no use any more. Switched to another
        // picture: its key frame comes right behind, nobody needs to ask for one.
        if (this.picture && otherStep) this.assembler.resetForKeyOnItsWay(now);
        else this.assembler.reset();
        // A host that has pictures numbers each one apart: what still comes of the other is dropped
        if (this.picture) this.assembler.step = P.configStep(id);
        if (this.h.onVideoConfig) this.h.onVideoConfig(payload.subarray(2), P.configStep(id));
        break;
      }
      case P.PT.Picture: {
        const p = P.readPicture(payload);
        if (!p) break;
        const changed = JSON.stringify(p) !== JSON.stringify(this.picture);
        if (!this.picture && this.haveVideoConfig) this.assembler.step = P.configStep(this.videoConfigId);
        this.picture = p;
        if (p.choice === ['auto', 'original', 'smaller'][this.pictureChoice]) this.pictureDue = false;
        if (changed && this.h.onPicture) this.h.onPicture(p);
        break;
      }
      case P.PT.Video: {
        if (!(this.want & P.WANT_VIDEO)) break;
        const h = P.readVideoFragment(payload);
        if (!h || !this.assembler.onFragment(h, now)) break;
        for (let frame = this.assembler.popReady(); frame; frame = this.assembler.popReady()) {
          if (!this.haveVideoConfig) {
            // Cannot decode without parameter sets; they come with the next key frame
            this.assembler.reset();
            break;
          }
          if (frame.key) {
            this.keyframeWanted = false;
            if (!this.missingConfigId) this.keyframeAsks = 0;
          }
          this.noteFrameArrived(frame);
          if (this.h.onVideoFrame) this.h.onVideoFrame(frame);
        }
        break;
      }
      case P.PT.Audio: {
        if (payload.length < 5) break;
        const seq = ((payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3]) >>> 0;
        if (this.haveAudio && ((seq - this.lastAudioSeq) | 0) <= 0) break; // late or twice
        this.haveAudio = true;
        this.lastAudioSeq = seq;
        this.stats.audioFrames++;
        if (this.h.onAudio && (this.want & P.WANT_AUDIO)) this.h.onAudio(payload.subarray(4));
        break;
      }
      case P.PT.Music: {
        // The room's music: a stream of its own, numbered apart from the game's sound
        if (payload.length < 5) break;
        const seq = ((payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3]) >>> 0;
        if (this.haveMusic && ((seq - this.lastMusicSeq) | 0) <= 0) break; // late or twice
        this.haveMusic = true;
        this.lastMusicSeq = seq;
        this.stats.musicFrames++;
        // What is still on its way after the music was switched off here is not played
        if (this.h.onMusic && (this.want & P.WANT_MUSIC)) this.h.onMusic(payload.subarray(4));
        break;
      }
      case P.PT.MusicNow: {
        // What the room's music is now; its cover comes as a blob
        const m = P.readMusicNow(payload);
        if (!m) break;
        if (m.cover.valid) this.wantBlob(m.cover);
        if (m.list.valid) this.wantBlob(m.list);
        if (this.h.onMusicNow) this.h.onMusicNow(m);
        break;
      }
      case P.PT.Haptics: {
        if (payload.length < 5 || !(this.want & P.WANT_HAPTICS)) break;
        const seq = ((payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3]) >>> 0;
        if (this.haveHaptics && ((seq - this.lastHapticsSeq) | 0) <= 0) break;
        this.haveHaptics = true;
        this.lastHapticsSeq = seq;
        if (this.h.onHaptics) this.h.onHaptics(payload.subarray(4));
        break;
      }
      case P.PT.Inputs: {
        const inputs = P.readInputs(payload);
        if (!inputs || (this.haveInputs && ((inputs.seq - this.lastInputsSeq) | 0) <= 0)) break;
        this.haveInputs = true;
        this.lastInputsSeq = inputs.seq;
        if (this.h.onInputs) this.h.onInputs(inputs);
        break;
      }
      case P.PT.Voice: {
        const v = P.readVoice(payload);
        if (!v || !(this.want & P.WANT_VOICE)) break;
        let seq = this.voiceIn.get(v.slot);
        if (!seq) this.voiceIn.set(v.slot, (seq = new LooseSequence()));
        if (seq.accept(v.seq, now) && this.h.onVoice) this.h.onVoice(v.slot, v.data);
        break;
      }
      case P.PT.Cam: {
        const c = P.readCam(payload);
        if (!c || !(this.want & P.WANT_CAMS) || !this.h.onCamFragment) break;
        // Only of players whose webcam is on, and a few pictures a second of each
        const from = this.state && this.state.participants.find((p) => p.slot === c.slot);
        if (!from || !(from.media & P.MEDIA_CAMERA)) break;
        let rate = this.camRates.get(c.slot);
        if (!rate) this.camRates.set(c.slot, (rate = new CamRate()));
        if (rate.accept(c.frameSeq, now)) this.h.onCamFragment(c, now);
        break;
      }
      case P.PT.Chat: {
        const m = P.readChat(payload);
        if (!m) break;
        // Always acknowledged: the earlier answer may have been lost
        this.send(P.u32Frame(P.PT.ChatAck, m.seq));
        if (this.chatSeen.includes(m.seq)) break;
        this.chatSeen.push(m.seq);
        if (this.chatSeen.length > 256) this.chatSeen.shift();
        if (m.embed && m.embed.image.valid) this.wantBlob(m.embed.image);
        if (this.h.onChat) this.h.onChat(m);
        break;
      }
      case P.PT.ChatMark: {
        const m = P.readChatMark(payload);
        if (!m) break;
        // Always acknowledged: the earlier answer may have been lost
        this.send(P.chatMarkAckFrame(m.mark));
        // A mark older than one applied for the same thing changes nothing
        const key = P.chatMarkKey(m);
        let changed = false;
        if (m.mark > (this.marksApplied.get(key) || 0)) {
          this.marksApplied.set(key, m.mark);
          changed = P.applyChatMark(this.chatMarks, m);
        }
        // This player's own reaction, as the host has it now as wanted: no need to send it again.
        // A mark the other way is an older wish (taking it back got lost) or a refusal over the
        // limits: sent again, until it shows or is given up
        if (m.kind === P.MARK_REACTION && this.welcome && m.slot === this.welcome.slot) {
          this.reactionsOut = this.reactionsOut.filter((o) => !(o.seq === m.seq && o.emoji === m.emoji && o.on === m.on));
        }
        // Deleted: no need to ask again
        if (m.kind === P.MARK_DELETED) this.deletesOut = this.deletesOut.filter((o) => o.seq !== m.seq);
        if (changed && this.h.onChatMarks) this.h.onChatMarks(this.chatMarks);
        break;
      }
      case P.PT.ChatUpAck: {
        if (payload.length >= 4) {
          const id = ((payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3]) >>> 0;
          this.chatOut.delete(id);
        }
        break;
      }
      case P.PT.BlobRequest: {
        // The host asks for this player's picture
        const request = P.readBlobRequest(payload);
        // Our picture, or our controller skin's file
        const skin = this.options.look && this.options.look.skin;
        const avatar = request && this.options.avatar && P.hashKey(request.hash) === P.hashKey(this.options.avatar.ref.hash) ? this.options.avatar
          : request && skin && P.hashKey(request.hash) === P.hashKey(skin.ref.hash) ? skin : null;
        if (!request || !avatar) break;
        const chunk = P.blobChunkFrame(avatar.ref.hash, avatar.data, request.index);
        if (chunk) this.send(chunk);
        break;
      }
      case P.PT.BlobChunk: {
        const chunk = P.readBlobChunk(payload);
        if (chunk) this.onBlobChunk(chunk);
        break;
      }
      case P.PT.Emote: {
        // Somebody's emote (it comes twice): each once
        const e = P.readEmote(payload);
        if (!e || !this.emoteIsNew(e.slot, e.id, now)) break;
        if (this.h.onEmote) this.h.onEmote({ ...e, mine: !!this.welcome && e.slot === this.welcome.slot });
        break;
      }
      case P.PT.Clip: {
        // Somebody saved a clip (it comes twice): each once
        const c = P.readClipNews(payload);
        if (!c || this.clipsSeen.get(c.slot) === c.id) break;
        this.clipsSeen.set(c.slot, c.id);
        if (this.h.onClip) this.h.onClip(c);
        break;
      }
      case P.PT.FriendAsk:
        this.onFriendAsk(payload, now);
        break;
      case P.PT.NewKey: {
        // The host made a new invite: the one we came with leads in no more, this key does
        const k = P.readNewKey(payload);
        if (!k) break;
        if (!this.proven || (k.number === this.newKeyNumber && bytesEqual(k.secret, this.newKeySecret))) this.takeNewKey(k);
        else if (k.number > this.newKeyNumber) {
          // Of a host that showed who it is, one counts only if the host says so itself
          const own = payload.slice();
          checkNewKey(own, this.proven).then((good) => { if (good && !this.closed) this.takeNewKey(k); });
        }
        break;
      }
      case P.PT.Bye: {
        const reason = payload.length ? payload[0] : P.BYE_HOST_ENDED;
        this.lost(reason === P.BYE_KICKED ? 'kicked' : reason === P.BYE_RECONNECTING ? 'reconnecting'
          : reason === P.BYE_TURN_OVER ? 'turnover' : 'ended');
        break;
      }
      default:
        break;
    }
  }

  takeNewKey(k) {
    // Always acknowledged: the earlier answer may have been lost
    this.send(P.u32Frame(P.PT.NewKeyAck, k.number));
    if (k.number <= this.newKeyNumber) return; // the same again, or an older one that comes late
    this.newKeyNumber = k.number;
    this.newKeySecret = k.secret;
    if (this.h.onNewKey) this.h.onNewKey(k.secret);
  }

  /**
   * The host asks whether we are one of its friends (it lets its friends control its computer,
   * docs/remote-desktop.md): onFriendAsk(ask, helloNonce) answers with the proof when the host is a
   * friend of ours, else nothing. A new ask is worked on once a second at most; the same ask again
   * gets the same answer.
   */
  onFriendAsk(ask, now) {
    if (!this.h.onFriendAsk || !this.helloNonce || this.friendBusy || now < this.friendAnswerAt) return;
    if (this.friendAsk && bytesEqual(ask, this.friendAsk)) {
      this.friendAnswerAt = now + 500;
      if (this.friendProof) this.send(this.friendProof);
      return;
    }
    const asked = ask.slice();
    this.friendAsk = asked;
    this.friendProof = null;
    this.friendBusy = true;
    this.friendAnswerAt = now + 1000;
    Promise.resolve()
      .then(() => this.h.onFriendAsk(asked, this.helloNonce))
      .then((proof) => {
        if (this.closed || this.friendAsk !== asked || !(proof instanceof Uint8Array) || !proof.length) return;
        this.friendProof = concat(new Uint8Array([P.PT.FriendProof]), proof);
        this.send(this.friendProof);
      }, () => {})
      .finally(() => {
        this.friendBusy = false;
      });
  }

  // ------------------------------------------------------------------ pictures of the players

  wantBlob(ref) {
    if (!ref || !ref.valid || ref.size > P.MAX_AVATAR_SIZE) return;
    const key = P.hashKey(ref.hash);
    if (this.blobsDone.has(key) || this.blobs.has(key)) return;
    if (this.blobs.size >= 32) return;
    const count = Math.ceil(ref.size / P.BLOB_CHUNK_SIZE);
    this.blobs.set(key, { ref, data: new Uint8Array(ref.size), got: new Uint8Array(count), gotCount: 0, asked: new Float64Array(count) });
  }

  /** The bytes of a file by its name (a skin, the music's list), or null while it is not here. */
  blob(ref) {
    return ref && ref.valid ? this.blobsDone.get(P.hashKey(ref.hash)) || null : null;
  }

  /** The bytes of a picture (a player's, a cover, a link's) that is one of a sane size (imagecheck.js), else null. */
  pictureBytes(ref) {
    const data = this.blob(ref);
    return data && saneImage(data) ? data : null;
  }

  onBlobChunk(chunk) {
    const key = P.hashKey(chunk.hash);
    const d = this.blobs.get(key);
    if (!d || chunk.totalSize !== d.ref.size || chunk.index >= d.got.length || d.got[chunk.index]) return;
    const offset = chunk.index * P.BLOB_CHUNK_SIZE;
    const expected = Math.min(P.BLOB_CHUNK_SIZE, d.ref.size - offset);
    if (chunk.data.length !== expected) return;
    d.data.set(chunk.data, offset);
    d.got[chunk.index] = 1;
    d.gotCount++;
    if (d.gotCount !== d.got.length) return;
    this.blobs.delete(key);
    // Only what matches the name it was asked for under is kept
    crypto.subtle.digest('SHA-256', d.data).then((digest) => {
      if (P.hashKey(new Uint8Array(digest).subarray(0, 8)) !== key) return;
      this.blobsDone.set(key, d.data);
      if (this.h.onBlob) this.h.onBlob(d.ref, d.data);
    });
  }

  pollBlobs(now) {
    let budget = 8;
    for (const d of this.blobs.values()) {
      for (let i = 0; i < d.got.length && budget > 0; i++) {
        if (d.got[i] || (d.asked[i] && now - d.asked[i] < 200)) continue;
        d.asked[i] = now;
        budget--;
        this.send(P.blobRequestFrame(d.ref.hash, i));
      }
    }
  }

  // ------------------------------------------------------------------ keeping it going

  tick() {
    if (!this.connected || this.closed) return;
    const now = nowMs();
    if (now - this.lastRxMs > HOST_TIMEOUT_MS) {
      this.lost('timeout');
      return;
    }

    const pingInterval = this.pingsSent < FAST_PINGS ? FAST_PING_INTERVAL_MS : PING_INTERVAL_MS;
    if (this.pingNow || now - this.lastPingMs >= pingInterval) {
      this.pingNow = false;
      this.sendPing();
    }
    if (this.want & P.WANT_VIDEO) this.sendStats(now);
    if (this.emoteRepeats.length) {
      const due = this.emoteRepeats.filter((r) => now >= r.at);
      this.emoteRepeats = this.emoteRepeats.filter((r) => now < r.at);
      for (const r of due) this.send(r.payload);
    }

    if (this.inputBurst > 0) {
      if (now - this.lastInputMs >= INPUT_BURST_SPACING_MS) {
        this.inputBurst--;
        this.sendInput();
      }
    } else if (now - this.lastInputMs >= INPUT_REFRESH_MS) this.sendInput();
    if (this.keyMouse) {
      if (this.keyMouseBurst > 0) {
        if (now - this.lastKeyMouseMs >= INPUT_BURST_SPACING_MS) {
          this.keyMouseBurst--;
          this.sendKeyMouse();
        }
      } else if (now - this.lastKeyMouseMs >= INPUT_REFRESH_MS) this.sendKeyMouse();
    }

    for (const [id, m] of this.chatOut) {
      if (now - m.firstMs > CHAT_GIVE_UP_MS) {
        this.chatOut.delete(id);
        // Said so on the message, as the app does
        if (this.h.onChatFailed) this.h.onChatFailed(id);
      }
      else if (now - m.lastMs >= CHAT_RESEND_MS) {
        m.lastMs = now;
        this.send(m.payload);
      }
    }

    this.resendMarks(now);
    this.sendPicture(now);

    if (now - this.lastBlobPollMs >= 50) {
      this.lastBlobPollMs = now;
      this.pollBlobs(now);
    }

    if (this.want & P.WANT_VIDEO) {
      const { nacks, needKeyframe } = this.assembler.poll(now);
      for (const packet of P.nackFrames(nacks)) this.send(packet);
      // The assembler asks as long as it waits for one itself
      if (needKeyframe || (!this.assembler.waitingForKey && this.keyframeDue(now))) this.askKeyframe(now);
    }
    if (this.h.onTick) this.h.onTick(now);
  }

  /** The connection ended without this side wanting it. */
  lost(reason) {
    if (this.closed) return;
    const wasConnected = this.connected;
    this.shutdown();
    if (wasConnected && this.h.onClosed) this.h.onClosed(reason);
  }

  /**
   * Leaves the session.
   * @param {boolean} [sleepConsole] also asks the host to put the console to sleep; only for a
   *   guest the session state allows it to (maySleep), any other host just sees a goodbye
   */
  close(sleepConsole = false) {
    if (this.closed) return;
    if (this.connected) {
      const bye = P.byeFrame(sleepConsole ? P.BYE_SLEEP : P.BYE_QUIT);
      this.send(bye);
      this.send(bye);
    }
    // A moment for the goodbye to get out
    const pc = this.pc;
    const dc = this.dc;
    this.pc = null;
    this.dc = null;
    this.shutdown();
    setTimeout(() => {
      try {
        if (dc) dc.close();
        if (pc) pc.close();
      } catch (e) {
        // gone already
      }
    }, 150);
  }

  shutdown() {
    this.closed = true;
    this.connected = false;
    clearInterval(this.timer);
    this.abort.abort();
    try {
      if (this.dc) this.dc.close();
      if (this.pc) this.pc.close();
    } catch (e) {
      // gone already
    }
  }
}

function versionMessage(hostProtocol) {
  if (hostProtocol && hostProtocol < P.PROTOCOL_VERSION) {
    return 'The host runs an older version of the app than this page works with. The host needs to update.';
  }
  return 'The host runs a different version of the app than this page works with. Reload the page; if that does not help, the host needs to update.';
}
