// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The console's picture: fragments are put back together into frames
// (FrameAssembler, a port of coplay/src/video.cpp), frames are decoded by the
// browser's own decoder (WebCodecs) and drawn onto a canvas.

import { CODEC_H264, CODEC_H265, CODEC_H265_HDR, MAX_VIDEO_FRAME_SIZE, VIDEO_FRAGMENT_SIZE, VIDEO_KEY, VIDEO_RECOVERED, frameStep } from './proto.js';
import { Upscaler, upscaleSize } from './upscale.js';

/**
 * Puts fragments back together and hands out frames strictly in order. A
 * decoder cannot use a frame whose predecessor is missing, so after a loss
 * that cannot be repaired nothing is handed out until the next key frame.
 */
export class FrameAssembler {
  constructor() {
    this.nackDelayMs = 5;
    this.nackIntervalMs = 40;
    this.maxWaitMs = 150;
    this.keyframeIntervalMs = 500;
    this.maxPending = 64;
    /** @type {Map<number, object>} by frame number */
    this.pending = new Map();
    this.ready = [];
    this.missingNackMs = new Map();
    this.waitingForKey = true;
    this.keyframeRequestDue = true;
    this.nextSeq = 0;
    this.lostSinceDelivery = 0;
    this.recoveredPending = false;
    this.deliveredAny = false;
    this.lastDeliveredCaptureMs = 0;
    this.lastKeyframeRequestMs = 0;
    this.rttMs = 0;
    /**
     * Only frames of this picture (STEP_ORIGINAL, STEP_SMALLER, by their number); -1: all. What still
     * comes of a picture that was left (late, or sent again) would otherwise look like frames far ahead.
     */
    this.step = -1;
    /**
     * Where nothing but the other picture comes for otherStepMs, the host has switched and the parameter
     * sets that say so got lost: a key frame is asked for, they come with it. The other one's fragments
     * since the last one of ours: when the first and the last came (0: none).
     */
    this.otherStepMs = 300;
    this.otherStepSinceMs = 0;
    this.otherStepLastMs = 0;
    // restarts: how often the picture had to start over with a key frame after it had been running
    this.stats = { fragments: 0, duplicates: 0, delivered: 0, dropped: 0, nackFragments: 0, keyframeRequests: 0, restarts: 0 };
  }

  /** Drops everything and waits for a key frame. */
  reset() {
    this.pending.clear();
    this.ready.length = 0;
    this.missingNackMs.clear();
    this.waitingForKey = true;
    this.keyframeRequestDue = true;
    this.lostSinceDelivery = 0;
    this.recoveredPending = false;
    this.otherStepSinceMs = 0;
  }

  /**
   * Drops everything and waits for the key frame that is on its way: the host switched this guest
   * to another picture, whose parameter sets come right before its key frame. Asked for only if
   * it does not come within keyframeIntervalMs.
   */
  resetForKeyOnItsWay(nowMs) {
    this.reset();
    this.keyframeRequestDue = false;
    this.lastKeyframeRequestMs = nowMs;
  }

  get nackInterval() {
    return Math.max(this.nackIntervalMs, this.rttMs + this.rttMs / 2 + 10);
  }

  get maxWait() {
    return Math.max(this.maxWaitMs, this.rttMs * 3 + 60);
  }

  sortedSeqs() {
    return Array.from(this.pending.keys()).sort((a, b) => a - b);
  }

  /** @returns {boolean} false if the fragment is malformed */
  onFragment(h, nowMs) {
    if (h.totalSize === 0 || h.totalSize > MAX_VIDEO_FRAME_SIZE) return false;
    if (h.fragCount !== Math.ceil(h.totalSize / VIDEO_FRAGMENT_SIZE) || h.fragIndex >= h.fragCount) return false;
    const expected = h.fragIndex + 1 < h.fragCount ? VIDEO_FRAGMENT_SIZE
      : h.totalSize - (h.fragCount - 1) * VIDEO_FRAGMENT_SIZE;
    if (h.data.length !== expected) return false;
    if (this.step >= 0 && frameStep(h.frameSeq) !== this.step) {
      // Of the picture it had before, or of the next one, whose parameter sets are not here (poll)
      if (!this.otherStepSinceMs || nowMs - this.otherStepLastMs >= this.otherStepMs) this.otherStepSinceMs = nowMs;
      this.otherStepLastMs = nowMs;
      return true;
    }
    this.otherStepSinceMs = 0;
    this.stats.fragments++;

    if (!this.waitingForKey && h.frameSeq < this.nextSeq) {
      this.stats.duplicates++; // already delivered or given up on
      return true;
    }

    let p = this.pending.get(h.frameSeq);
    if (!p) {
      if (this.pending.size >= this.maxPending) {
        const seqs = this.sortedSeqs();
        if (h.frameSeq < seqs[0]) return true; // older than everything we keep
        // Hopelessly behind: frames pile up faster than they complete
        if (!this.waitingForKey) this.startWaitingForKey();
        if (this.pending.size >= this.maxPending) {
          this.stats.dropped++;
          this.pending.delete(this.sortedSeqs()[0]);
        }
      }
      p = {
        flags: h.flags & (VIDEO_KEY | VIDEO_RECOVERED),
        framesLost: h.framesLost,
        totalSize: h.totalSize,
        fragCount: h.fragCount,
        captureMs: h.captureMs,
        data: new Uint8Array(h.totalSize),
        received: new Uint8Array(h.fragCount),
        receivedCount: 0,
        firstMs: nowMs,
        lastRxMs: nowMs,
        lastNackMs: 0,
      };
      this.pending.set(h.frameSeq, p);
      this.missingNackMs.delete(h.frameSeq);
    } else if (p.totalSize !== h.totalSize || p.fragCount !== h.fragCount) return false;

    if (p.received[h.fragIndex]) {
      this.stats.duplicates++;
      return true;
    }
    p.data.set(h.data, h.fragIndex * VIDEO_FRAGMENT_SIZE);
    p.received[h.fragIndex] = 1;
    p.receivedCount++;
    p.lastRxMs = nowMs;
    if (p.receivedCount === p.fragCount) this.deliver();
    return true;
  }

  startWaitingForKey() {
    this.waitingForKey = true;
    this.keyframeRequestDue = true;
    this.recoveredPending = true;
    this.missingNackMs.clear();
    // Only a key frame and what follows it is still useful
    for (const seq of this.sortedSeqs()) {
      if (this.pending.get(seq).flags & VIDEO_KEY) break;
      this.pending.delete(seq);
      this.stats.dropped++;
      this.lostSinceDelivery++;
    }
  }

  /** The newest complete key frame among the given frames, or -1. */
  newestCompleteKey(seqs) {
    let key = -1;
    for (const seq of seqs) {
      const p = this.pending.get(seq);
      if (p.receivedCount === p.fragCount && (p.flags & VIDEO_KEY)) key = seq;
    }
    return key;
  }

  dropBefore(seq) {
    for (const s of this.sortedSeqs()) {
      if (s >= seq) break;
      this.pending.delete(s);
    }
  }

  deliver() {
    if (this.waitingForKey) {
      const seqs = this.sortedSeqs();
      const key = this.newestCompleteKey(seqs);
      if (key < 0) return;
      const dropped = seqs.filter((s) => s < key).length;
      this.stats.dropped += dropped;
      this.lostSinceDelivery += dropped;
      this.dropBefore(key);
      this.nextSeq = key;
      this.waitingForKey = false;
      this.keyframeRequestDue = false;
      this.missingNackMs.clear();
      if (this.deliveredAny) this.stats.restarts++;
    }

    for (;;) {
      const head = this.pending.get(this.nextSeq);
      if (head && head.receivedCount === head.fragCount) {
        this.ready.push({
          seq: this.nextSeq,
          key: (head.flags & VIDEO_KEY) !== 0,
          recovered: (head.flags & VIDEO_RECOVERED) !== 0 || (this.recoveredPending && this.deliveredAny),
          framesLost: head.framesLost + this.lostSinceDelivery,
          captureMs: head.captureMs,
          data: head.data,
        });
        this.lastDeliveredCaptureMs = head.captureMs;
        this.pending.delete(this.nextSeq);
        this.missingNackMs.delete(this.nextSeq);
        this.nextSeq++;
        this.lostSinceDelivery = 0;
        this.recoveredPending = false;
        this.deliveredAny = true;
        this.stats.delivered++;
        continue;
      }
      // The head is not ready. A complete key frame further ahead makes everything before it unnecessary.
      const key = this.newestCompleteKey(this.sortedSeqs().filter((s) => s > this.nextSeq));
      if (key < 0) break;
      const skipped = key - this.nextSeq;
      this.stats.dropped += skipped;
      this.lostSinceDelivery += skipped;
      this.recoveredPending = true;
      if (this.deliveredAny) this.stats.restarts++;
      this.dropBefore(key);
      this.nextSeq = key;
      this.missingNackMs.clear();
    }
  }

  /** The next frame for the decoder, or null. */
  popReady() {
    return this.ready.length ? this.ready.shift() : null;
  }

  /** How long nothing may arrive of a frame before its gaps count as lost. */
  get nackDelay() {
    // The sender spreads a large frame over the time its packets take to be confirmed
    return Math.max(this.nackDelayMs, this.rttMs / 2 + 8);
  }

  collectNack(seq, p, nowMs, nacks) {
    // Fragments are still coming in: give them a moment before calling the gaps lost
    if (nowMs - p.lastRxMs < this.nackDelay) return;
    if (p.lastNackMs && nowMs - p.lastNackMs < this.nackInterval) return;
    const missing = p.fragCount - p.receivedCount;
    const fragments = [];
    if (missing <= 512) {
      for (let i = 0; i < p.fragCount; i++) if (!p.received[i]) fragments.push(i);
    }
    // else: an empty list = send the whole frame again
    this.stats.nackFragments += missing;
    p.lastNackMs = nowMs;
    nacks.push({ frameSeq: seq, fragments });
  }

  /**
   * Call regularly.
   * @returns {{nacks: object[], needKeyframe: boolean}} what to ask the host for
   */
  poll(nowMs) {
    const nacks = [];
    let needKeyframe = false;
    let seqs = this.sortedSeqs();

    if (!this.waitingForKey && this.otherStepSinceMs && this.otherStepLastMs - this.otherStepSinceMs >= this.otherStepMs) {
      this.startWaitingForKey();
      seqs = this.sortedSeqs();
    }
    if (!this.waitingForKey && seqs.length) {
      // The head frame blocks delivery. Is it still worth waiting for?
      const head = this.pending.get(this.nextSeq);
      const first = this.pending.get(seqs[0]);
      const newest = this.pending.get(seqs[seqs.length - 1]);
      const blockedSince = head ? head.firstMs : first.firstMs;
      const headCapture = head ? head.captureMs : (this.deliveredAny ? this.lastDeliveredCaptureMs : first.captureMs);
      const behindMs = (newest.captureMs - headCapture) | 0;
      if (nowMs - blockedSince >= this.maxWait || behindMs > this.maxWait || seqs[seqs.length - 1] - this.nextSeq > 1024) {
        this.startWaitingForKey();
        seqs = this.sortedSeqs();
      }
    }

    if (this.waitingForKey) {
      if (this.keyframeRequestDue || nowMs - this.lastKeyframeRequestMs >= this.keyframeIntervalMs) {
        needKeyframe = true;
        this.keyframeRequestDue = false;
        this.lastKeyframeRequestMs = nowMs;
        this.stats.keyframeRequests++;
      }
      // A key frame that is partly here is the fastest way back to a picture
      for (const seq of seqs) {
        const p = this.pending.get(seq);
        if ((p.flags & VIDEO_KEY) && p.receivedCount !== p.fragCount) this.collectNack(seq, p, nowMs, nacks);
      }
      return { nacks, needKeyframe };
    }
    if (!seqs.length) return { nacks, needKeyframe };

    const highest = seqs[seqs.length - 1];
    let later = 0; // index into seqs of the first frame after seq
    for (let seq = this.nextSeq; seq <= highest; seq++) {
      const p = this.pending.get(seq);
      if (p) {
        if (p.receivedCount !== p.fragCount) this.collectNack(seq, p, nowMs, nacks);
        continue;
      }
      // Nothing of this frame arrived, but a later frame did
      while (later < seqs.length && seqs[later] <= seq) later++;
      if (later >= seqs.length || nowMs - this.pending.get(seqs[later]).firstMs < this.nackDelay) continue;
      const last = this.missingNackMs.get(seq) || 0;
      if (last && nowMs - last < this.nackInterval) continue;
      this.missingNackMs.set(seq, nowMs);
      nacks.push({ frameSeq: seq, fragments: [] });
      this.stats.nackFragments++;
    }
    return { nacks, needKeyframe };
  }
}

// ------------------------------------------------------------------ what the stream is

/** The NAL units of a buffer with start codes (00 00 01), each without its start code. */
function nalUnits(bytes) {
  const units = [];
  let start = -1;
  let i = 0;
  while (i + 3 <= bytes.length) {
    if (bytes[i] === 0 && bytes[i + 1] === 0 && bytes[i + 2] === 1) {
      if (start >= 0) {
        let end = i;
        while (end > start && bytes[end - 1] === 0) end--; // a longer start code's zeros
        units.push(bytes.subarray(start, end));
      }
      start = i + 3;
      i += 3;
    } else i++;
  }
  if (start >= 0) units.push(bytes.subarray(start));
  return units;
}

/** Takes out the bytes an encoder puts in so that no start code appears inside a unit. */
function unescapeNal(nal, limit) {
  const out = [];
  for (let i = 0; i < nal.length && out.length < limit; i++) {
    if (i >= 2 && nal[i] === 3 && nal[i - 1] === 0 && nal[i - 2] === 0) continue;
    out.push(nal[i]);
  }
  return out;
}

const hex2 = (v) => v.toString(16).padStart(2, '0');

/**
 * The name a browser's decoder wants for the stream, read from its parameter sets.
 * @returns {string[]} names to try, the most fitting first; empty if the parameter sets make no sense
 */
/**
 * The codec of parameter sets: an H.264 SPS or PPS, or an H.265 VPS; the fallback if neither. A host
 * that offers a smaller picture sends it in H.264, whatever the console's own is (protocol.h,
 * CodecOfConfig).
 */
export function codecOfConfig(config, fallback) {
  for (let i = 0; i + 3 < config.length; i++) {
    if (config[i] !== 0 || config[i + 1] !== 0 || config[i + 2] !== 1) continue;
    const nal = config[i + 3];
    const h264 = nal & 0x1f;
    const h265 = (nal >> 1) & 0x3f;
    if (h264 === 7 || h264 === 8) return CODEC_H264;
    if (h265 >= 32 && h265 <= 34) return fallback === CODEC_H265_HDR ? CODEC_H265_HDR : CODEC_H265;
    return fallback;
  }
  return fallback;
}

export function codecStrings(codec, config) {
  const units = nalUnits(config);
  if (codec === CODEC_H264) {
    const sps = units.find((u) => (u[0] & 0x1f) === 7);
    if (!sps || sps.length < 4) return [];
    return [`avc1.${hex2(sps[1])}${hex2(sps[2])}${hex2(sps[3])}`];
  }
  const sps = units.find((u) => ((u[0] >> 1) & 0x3f) === 33);
  if (!sps) return [];
  const b = unescapeNal(sps, 16);
  if (b.length < 15) return [];
  // After the two bytes of the unit's header and one byte of ids: profile, tier and level
  const space = ['', 'A', 'B', 'C'][b[3] >> 6];
  const tier = (b[3] >> 5) & 1 ? 'H' : 'L';
  const profile = b[3] & 0x1f;
  let compat = 0;
  const flags = ((b[4] << 24) | (b[5] << 16) | (b[6] << 8) | b[7]) >>> 0;
  for (let i = 0; i < 32; i++) if (flags & (1 << i)) compat |= 1 << (31 - i);
  compat >>>= 0;
  const constraints = b.slice(8, 14);
  while (constraints.length && constraints[constraints.length - 1] === 0) constraints.pop();
  const level = b[14];
  const tail = `${space}${profile}.${compat.toString(16)}.${tier}${level}`
    + (constraints.length ? '.' + constraints.map((c) => c.toString(16)).join('.') : '');
  // hev1: the parameter sets travel with the stream, which is what the console sends
  return [`hev1.${tail}`, `hvc1.${tail}`];
}

/**
 * Which decoded frame the screen shows at each of its refreshes.
 *
 * Frames come over the network a little unevenly: two within one refresh of the
 * screen, then none in the next. Shown as they come, the first of the two would
 * never be seen and the second would stay for two refreshes, which the eye reads
 * as a stutter, however fast the connection is. So one frame may wait for the
 * next refresh (`hold`): the picture then moves evenly, and that frame is seen
 * one refresh later than it could have been (17 ms on most screens).
 *
 * More than that never waits. What piles up beyond it (a burst after a gap, a
 * screen that is slower than the stream) is skipped, oldest first, so the
 * picture never falls further behind than `hold` refreshes.
 */
export class FramePacer {
  /** @param {number} hold how many frames may wait behind the one shown next; 0: none, the newest always wins */
  constructor(hold = 1) {
    this.hold = hold;
    this.waiting = [];
  }

  /**
   * A frame has been decoded.
   * @returns {object[]} frames that will not be shown any more
   */
  offer(frame) {
    this.waiting.push(frame);
    const skipped = [];
    while (this.waiting.length > this.hold + 1) skipped.push(this.waiting.shift());
    return skipped;
  }

  /** The frame for this refresh of the screen, or null if none waits. */
  take() {
    return this.waiting.length ? this.waiting.shift() : null;
  }

  get length() {
    return this.waiting.length;
  }

  /** @returns {object[]} everything that waited */
  clear() {
    const all = this.waiting;
    this.waiting = [];
    return all;
  }
}

/**
 * How many frames wait, on average, as the app works it out for its statistics
 * (QmlMainWindow::updateQueueDepthAverage): each new count weighs 15 %.
 */
export function depthAverage(current, depth) {
  return current * 0.85 + depth * 0.15;
}

/** So many failures one after the other, and a decoder is given up: the browser's own choice, then its software one. */
const DECODER_FAILURES = 3;
/** Each try after the second one waits this long. */
const DECODER_RETRY_MS = 500;
/** So many pictures without a failure, and the ones before are forgotten. */
const DECODER_GOOD_FRAMES = 300;
/** Pictures go in and none comes out for this long: it has failed without a word. */
const DECODER_SILENT_MS = 2000;
const DECODER_SILENT_FRAMES = 8;
/** Nothing went in for this long (the page slept, the picture stood still): that time counts anew. */
const DECODER_PAUSE_MS = 500;
/** More than this waits in the decoder: it is behind, and goes on with a key frame once no more than that waits. */
const DECODER_BEHIND = 8;
const DECODER_CAUGHT_UP = 2;
/**
 * Behind again within DECODER_BEHIND_AGAIN_MS: the next key frame is asked for this long after the one before,
 * twice as long each time, up to the most. Each one is made for everybody on this picture.
 */
const DECODER_BEHIND_WAIT_MS = 500;
const DECODER_BEHIND_WAIT_MOST_MS = 2000;
const DECODER_BEHIND_AGAIN_MS = 15000;
/** So many pictures are kept while the browser says whether it can play them (a few tens of ms). */
const DECODER_HELD_FRAMES = DECODER_BEHIND;

/**
 * Decodes the frames and draws them. A frame is shown at the screen's next
 * refresh after it was decoded; which one, when more than one is ready, is the
 * FramePacer's business.
 */
export class VideoPlayer {
  /**
   * @param {HTMLCanvasElement} canvas
   * @param {{onNeedKeyframe: function(): void, onSize: function(number, number): void, onError: function(string): void, onShown: (function(): void)|undefined, shownScale: (function(number, number): number)|undefined}} handlers
   *   onNeedKeyframe: the decoder can go on with a key frame only; said once, asked for until one is here (Session)
   *   onError: this browser cannot play the picture (`unsupported`), or its decoder keeps failing
   *   onShown: a picture is on the screen (each one; the connecting screen waits for the first)
   *   shownScale: how many of the screen's pixels one pixel of a picture of that size covers, as
   *   it is shown now (for HQ + spatial)
   * @param {HTMLCanvasElement|null} sharpCanvas over `canvas`, for HQ + spatial (setUpscale())
   */
  constructor(canvas, handlers, sharpCanvas = null) {
    this.canvas = canvas;
    // HQ + spatial (upscale.js): a canvas of its own over the plain one, shown while it draws
    this.sharpCanvas = sharpCanvas;
    this.upscaler = null;
    this.upscaleOn = false;
    // Made at the first frame, once the canvas has the picture's size (see draw())
    this.ctx = null;
    this.handlers = handlers;
    this.decoder = null;
    this.codec = CODEC_H264;
    /** The console's codec, as the host's state says: what parameter sets of H.265 are (HDR or not). */
    this.streamCodec = CODEC_H264;
    this.config = null;
    this.codecName = '';
    this.configured = false;
    this.needKey = true;
    /** Every start of a decoder, numbered: what an earlier one still waits for counts no more. */
    this.starts = 0;
    /** The pictures that came while the browser was asked about the parameter sets, from their key frame on; null: not asked. */
    this.held = null;
    this.keyMissed = false;
    // The decoder's failures one after the other, and the pictures since the last one
    this.failures = 0;
    this.goodFrames = 0;
    this.retryTimer = 0;
    /** The browser's software decoder: its own choice cannot play this codec, or kept failing. */
    this.software = false;
    // Pictures that went in since the last one came out, since when, and when the last one was pushed
    this.silentFrames = 0;
    this.silentSinceMs = 0;
    this.pushedMs = -Infinity;
    // It fell behind: when the last key frame was asked for because of that, and how long the next one waits
    this.behind = false;
    this.behindAskedMs = -Infinity;
    this.behindWaitMs = 0;
    this.pacer = new FramePacer();
    this.rafId = 0;
    this.timestamp = 0;
    this.unsupported = '';
    this.stats = { decoded: 0, shown: 0, skipped: 0, errors: 0, queue: 0 };
    /**
     * For "Stream statistics while playing", as the app counts them: how many frames wait to be
     * shown on average (decoded or still in the decoder), and how long the last one shown waited
     * after it was decoded (ms).
     */
    this.queueAverage = 0;
    this.frameAgeMs = 0;
    this.decodedAt = new WeakMap();
    /** A picture's time in the decoder, smoothed (ms); -1 before the first. By timestamp: when each went in. */
    this.decodeMs = -1;
    this.decodeStart = new Map();
  }

  static supported() {
    return typeof VideoDecoder === 'function' && typeof EncodedVideoChunk === 'function';
  }

  /** The console's codec. The parameter sets say which codec they are; only HDR comes from here. */
  setCodec(codec) {
    if (codec === this.streamCodec) return;
    this.streamCodec = codec;
    const actual = this.config ? codecOfConfig(this.config, codec) : codec;
    if (actual !== this.codec) {
      this.codec = actual;
      this.configured = false;
      if (this.config) this.setConfig(this.config);
    }
  }

  /** New parameter sets: the decoder starts over, with their codec (the host's smaller picture is H.264). */
  async setConfig(config) {
    this.config = config.slice();
    const codec = codecOfConfig(this.config, this.streamCodec);
    // Another codec has another decoder: the browser's own choice first
    if (codec !== this.codec) this.software = false;
    this.codec = codec;
    this.failures = 0;
    const ok = await this.startDecoder();
    if (ok !== false) return !!ok;
    this.handlers.onError(this.codec === CODEC_H264
      ? `This browser cannot play the host's picture (H.264, ${this.unsupported}).`
      : `This browser cannot play the host's picture: it is H.265 (${this.unsupported}). Chrome, Edge and Safari can on most computers; otherwise the host can switch the app to H.264 under Settings → Video.`);
    return false;
  }

  /**
   * A new decoder for the parameter sets we have.
   * @returns {Promise<boolean|null>} false: this browser cannot play them; null: another start came in between
   */
  async startDecoder() {
    clearTimeout(this.retryTimer);
    const start = ++this.starts;
    this.configured = false;
    this.needKey = true;
    this.behind = false;
    this.held = [];
    this.keyMissed = false;
    const names = codecStrings(this.codec, this.config);
    for (const name of names) {
      for (const hardwareAcceleration of this.software ? ['prefer-software'] : ['no-preference', 'prefer-software']) {
        const settings = { codec: name, optimizeForLatency: true, hardwareAcceleration };
        let ok = false;
        try {
          ok = (await VideoDecoder.isConfigSupported(settings)).supported;
        } catch (e) {
          ok = false;
        }
        if (start !== this.starts) return null;
        if (!ok) continue;
        this.closeDecoder();
        const decoder = new VideoDecoder({
          output: (frame) => this.onFrame(frame),
          error: (e) => {
            if (decoder === this.decoder) this.onDecoderError(e);
          },
        });
        this.decoder = decoder;
        this.decoder.configure(settings);
        this.codecName = name;
        this.configured = true;
        this.unsupported = '';
        this.software = hardwareAcceleration === 'prefer-software';
        this.silentFrames = 0;
        const held = this.held;
        this.held = null;
        for (const frame of held) this.push(frame);
        // Its key frame came and could not be kept: another one
        if (this.needKey && this.keyMissed) this.handlers.onNeedKeyframe();
        return true;
      }
    }
    this.held = null;
    this.unsupported = names.length ? names[0] : 'unknown';
    return false;
  }

  /** @param {{key: boolean, data: Uint8Array, captureMs: number}} frame one whole frame as the console sent it */
  push(frame) {
    if (this.held) {
      if (frame.key) this.held = [frame];
      else if (this.held.length >= DECODER_HELD_FRAMES) {
        this.held = [];
        this.keyMissed = true;
      } else if (this.held.length) this.held.push(frame);
      return;
    }
    if (!this.configured || !this.decoder || this.decoder.state !== 'configured') return;
    const now = performance.now();
    if (this.silent(now)) {
      this.onDecoderError(new Error('pictures go in and none comes out'));
      return;
    }
    // The decoder falls behind (a slow machine, a tab in the background): skip to the next key frame
    if (this.decoder.decodeQueueSize > DECODER_BEHIND) {
      if (!this.behind) this.stats.skipped++;
      this.behind = true;
      this.needKey = true;
      return;
    }
    if (this.needKey && !frame.key) {
      // Not before it has caught up: a key frame would only wait with the others
      if (this.behind && this.decoder.decodeQueueSize <= DECODER_CAUGHT_UP && now - this.behindAskedMs >= this.behindWaitMs) {
        this.behind = false;
        this.behindWaitMs = now - this.behindAskedMs < DECODER_BEHIND_AGAIN_MS
          ? Math.min(this.behindWaitMs * 2, DECODER_BEHIND_WAIT_MOST_MS) : DECODER_BEHIND_WAIT_MS;
        this.behindAskedMs = now;
        this.handlers.onNeedKeyframe();
      }
      return;
    }
    let data = frame.data;
    if (frame.key) {
      // The parameter sets in front, so that the decoder can start right here
      data = new Uint8Array(this.config.length + frame.data.length);
      data.set(this.config);
      data.set(frame.data, this.config.length);
      this.needKey = false;
      this.behind = false;
    }
    this.timestamp += 1;
    this.decodeStart.set(this.timestamp * 1000, now);
    // Pictures the decoder never gave back (a reset) are forgotten
    if (this.decodeStart.size > 32) this.decodeStart.delete(this.decodeStart.keys().next().value);
    if (!this.silentFrames++) this.silentSinceMs = now;
    try {
      this.decoder.decode(new EncodedVideoChunk({
        type: frame.key ? 'key' : 'delta',
        timestamp: this.timestamp * 1000,
        data,
      }));
    } catch (e) {
      this.onDecoderError(e);
    }
    this.stats.queue = this.decoder ? this.decoder.decodeQueueSize : 0;
  }

  /** Whether pictures go in and none comes out. */
  silent(now) {
    if (now - this.pushedMs >= DECODER_PAUSE_MS) {
      this.silentFrames = 0;
      this.silentSinceMs = now;
    }
    this.pushedMs = now;
    return this.silentFrames >= DECODER_SILENT_FRAMES && now - this.silentSinceMs >= DECODER_SILENT_MS;
  }

  onFrame(frame) {
    this.stats.decoded++;
    this.goodFrames++;
    this.silentFrames = 0;
    const started = this.decodeStart.get(frame.timestamp);
    if (started !== undefined) {
      this.decodeStart.delete(frame.timestamp);
      const ms = performance.now() - started;
      this.decodeMs = this.decodeMs < 0 ? ms : this.decodeMs * 0.9 + ms * 0.1;
    }
    this.decodedAt.set(frame, performance.now());
    for (const old of this.pacer.offer(frame)) {
      old.close();
      this.stats.skipped++;
    }
    this.queueAverage = depthAverage(this.queueAverage, this.pacer.length + (this.decoder ? this.decoder.decodeQueueSize : 0));
    if (!this.rafId) this.rafId = requestAnimationFrame(() => this.draw());
  }

  draw() {
    this.rafId = 0;
    const frame = this.pacer.take();
    if (!frame) return;
    // One that waited is shown at the next refresh
    if (this.pacer.length) this.rafId = requestAnimationFrame(() => this.draw());
    const w = frame.displayWidth;
    const h = frame.displayHeight;
    if (this.canvas.width !== w || this.canvas.height !== h) {
      this.canvas.width = w;
      this.canvas.height = h;
      this.handlers.onSize(w, h);
    }
    // A plain canvas, without the low-latency hint ("desynchronized"), which makes the browser
    // show the canvas in a way of its own. A friend on Windows (0.7.0, Chromium) saw only the
    // top left two thirds of the picture, enlarged, whatever Fit, Zoom, Stretch or full screen
    // said: what is seen when the canvas is shown at the page's starting 1280x720 while the
    // picture is drawn at 1920x1080. The context is also made only now, at the picture's
    // size, so that it never starts at another one.
    // HQ + spatial: larger on the graphics chip, where the picture is shown larger than it comes.
    // The plain canvas keeps the picture's size, for the page's Fit, Zoom and Stretch
    const sharp = this.upscaleOn && this.upscaler && this.handlers.shownScale
      ? upscaleSize(w, h, this.handlers.shownScale(w, h), this.upscaler.maxSide) : null;
    if (sharp && this.upscaler.draw(frame, sharp.width, sharp.height)) {
      this.sharpCanvas.hidden = false;
    } else {
      if (this.sharpCanvas) this.sharpCanvas.hidden = true;
      if (!this.ctx) this.ctx = this.canvas.getContext('2d', { alpha: false });
      this.ctx.drawImage(frame, 0, 0, w, h);
    }
    const decoded = this.decodedAt.get(frame);
    if (decoded !== undefined) this.frameAgeMs = performance.now() - decoded;
    // Asked for a picture of the game (gamenight.js): this frame, smaller, before it goes
    if (this.grabs && this.grabs.length) {
      const asked = this.grabs.splice(0);
      const width = Math.min(w, Math.max(...asked.map((a) => a.width)));
      const height = Math.max(1, Math.round(width * h / w));
      const copy = frame.clone();
      createImageBitmap(copy, { resizeWidth: width, resizeHeight: height, resizeQuality: 'medium' })
        .then((bmp) => asked.forEach((a) => a.resolve(bmp)), () => asked.forEach((a) => a.resolve(null)))
        .finally(() => copy.close());
    }
    frame.close();
    this.stats.shown++;
    if (this.handlers.onShown) this.handlers.onShown();
  }

  /**
   * A picture of the game as the next frame shows it, `width` pixels wide at most (its own height): an
   * ImageBitmap, or null (none comes within a second, or the browser cannot make one).
   */
  grab(width = 960) {
    return new Promise((resolve) => {
      if (!this.grabs) this.grabs = [];
      const asked = { width, resolve };
      this.grabs.push(asked);
      setTimeout(() => {
        const at = this.grabs.indexOf(asked);
        if (at < 0) return;
        this.grabs.splice(at, 1);
        resolve(null);
      }, 1000);
    });
  }

  /** HQ + spatial on or off (each player's own choice, off by default). */
  setUpscale(on) {
    this.upscaleOn = !!on && !!this.sharpCanvas;
    if (this.upscaleOn && !this.upscaler) this.upscaler = new Upscaler(this.sharpCanvas);
    if (!this.upscaleOn && this.sharpCanvas) this.sharpCanvas.hidden = true;
  }

  /** The decoder failed: again with the same one, then with the software one, then no more (setConfig() begins anew). */
  onDecoderError(e) {
    if (this.held) return; // the one before; another is on its way
    this.stats.errors++;
    console.warn('video decoder:', e);
    this.configured = false;
    this.needKey = true;
    this.closeDecoder();
    if (this.goodFrames >= DECODER_GOOD_FRAMES) this.failures = 0;
    this.goodFrames = 0;
    this.failures++;
    if (this.failures >= DECODER_FAILURES) {
      if (this.software) {
        this.giveUp();
        return;
      }
      this.software = true;
      this.failures = 0;
    }
    // Start over with the same parameter sets and a fresh key frame
    const again = async () => {
      const ok = await this.startDecoder();
      if (ok === false) this.giveUp();
      else if (ok && this.needKey && !this.keyMissed) this.handlers.onNeedKeyframe();
    };
    clearTimeout(this.retryTimer);
    if (this.failures > 1) this.retryTimer = setTimeout(again, DECODER_RETRY_MS);
    else again();
  }

  giveUp() {
    this.unsupported = '';
    this.handlers.onError('This browser\'s video decoder keeps failing at the host\'s picture.');
  }

  closeDecoder() {
    if (this.decoder && this.decoder.state !== 'closed') {
      try {
        this.decoder.close();
      } catch (e) {
        // already gone
      }
    }
    this.decoder = null;
  }

  close() {
    this.starts++;
    this.held = null;
    clearTimeout(this.retryTimer);
    this.closeDecoder();
    if (this.sharpCanvas) this.sharpCanvas.hidden = true;
    if (this.rafId) cancelAnimationFrame(this.rafId);
    this.rafId = 0;
    for (const frame of this.pacer.clear()) frame.close();
    this.configured = false;
  }
}
