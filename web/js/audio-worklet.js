// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Runs on the browser's audio thread: plays the sound that arrives from the
// host (the game, each player's voice, the room's music) and collects the microphone.

/** The audio thread's rate (the page asks for 48 kHz); the global is only there on that thread. */
const RATE = typeof sampleRate === 'number' ? sampleRate : 48000;
/**
 * How long a change of volume takes when nobody says otherwise: too short to be heard as a
 * fade, long enough that a sudden change does not click.
 */
const RAMP_MS = 20;
/** From here up, the sum of everything is bent softly towards full scale instead of being cut off. */
const KNEE = 0.9;

/**
 * Game, voices and music added up can go past full scale: below the knee nothing changes, above
 * it the sound is bent towards 1 (it gets there only at infinity), so it never goes over.
 */
function limit(x) {
  const m = x < 0 ? -x : x;
  if (m <= KNEE) return x;
  const y = m === Infinity ? 1 : KNEE + (1 - KNEE) * Math.tanh((m - KNEE) / (1 - KNEE));
  return x < 0 ? -y : y;
}

/**
 * One stream of sound that arrives in pieces over the network. It starts
 * playing once a little is buffered, so that a late piece does not make a
 * gap, and skips ahead when too much has piled up, so that the sound never
 * falls behind the picture.
 */
class Stream {
  constructor(channels, startSamples, maxSamples) {
    this.channels = channels;
    this.size = 48000; // one second
    this.buffers = [];
    for (let c = 0; c < channels; c++) this.buffers.push(new Float32Array(this.size));
    this.read = 0;
    this.write = 0;
    this.buffered = 0;
    this.started = false;
    this.startSamples = startSamples;
    this.maxSamples = maxSamples;
    // The volume now, where it is going, and by how much it gets there each sample
    this.gain = 1;
    this.target = 1;
    this.step = 0;
  }

  /** Goes to a volume over `ms` in a straight line (0: at once), so that a change never clicks. */
  setGain(gain, ms = RAMP_MS) {
    this.target = gain;
    const samples = Math.round((Math.max(0, ms) * RATE) / 1000);
    if (samples === 0 || gain === this.gain) {
      this.gain = gain;
      this.step = 0;
    } else this.step = (gain - this.gain) / samples;
  }

  /** The volume after `n` more samples of its way, stopping where it was going. */
  ramped(n) {
    if (this.gain === this.target) return this.gain;
    const g = this.gain + this.step * n;
    return this.step === 0 || (this.step > 0 ? g >= this.target : g <= this.target) ? this.target : g;
  }

  push(planes) {
    const n = planes[0].length;
    for (let c = 0; c < this.channels; c++) {
      const src = planes[Math.min(c, planes.length - 1)];
      const dst = this.buffers[c];
      let w = this.write;
      for (let i = 0; i < n; i++) {
        dst[w] = src[i];
        w = w + 1 === this.size ? 0 : w + 1;
      }
    }
    this.write = (this.write + n) % this.size;
    this.buffered += n;
    if (this.buffered > this.maxSamples) {
      // Too far behind: jump to where playing started from
      const skip = this.buffered - this.startSamples;
      this.read = (this.read + skip) % this.size;
      this.buffered -= skip;
    }
    if (!this.started && this.buffered >= this.startSamples) this.started = true;
  }

  /** Adds this stream to the output. */
  mix(left, right) {
    const n = left.length;
    if (this.started && this.buffered < n) {
      // Ran dry: collect a little again before going on
      this.started = false;
      this.read = this.write;
      this.buffered = 0;
    }
    if (!this.started) {
      // The volume goes its way meanwhile, so that it is where it should be once sound comes again
      this.gain = this.ramped(n);
      return;
    }
    const a = this.buffers[0];
    const b = this.buffers[this.channels > 1 ? 1 : 0];
    let r = this.read;
    if (this.gain === this.target) {
      const g = this.gain;
      for (let i = 0; i < n; i++) {
        left[i] += a[r] * g;
        right[i] += b[r] * g;
        r = r + 1 === this.size ? 0 : r + 1;
      }
    } else {
      // On the way to another volume: a little closer with every sample
      for (let i = 0; i < n; i++) {
        const g = this.ramped(1);
        this.gain = g;
        left[i] += a[r] * g;
        right[i] += b[r] * g;
        r = r + 1 === this.size ? 0 : r + 1;
      }
    }
    this.read = r;
    this.buffered -= n;
  }
}

class Mixer extends AudioWorkletProcessor {
  constructor() {
    super();
    /** @type {Map<string, Stream>} */
    this.streams = new Map();
    this.port.onmessage = (e) => {
      const m = e.data;
      if (m.type === 'pcm') {
        let s = this.streams.get(m.id);
        if (!s) {
          s = new Stream(m.planes.length, m.start || 1920, m.max || 7200);
          s.setGain(m.gain === undefined ? 1 : m.gain, 0);
          this.streams.set(m.id, s);
        }
        s.push(m.planes);
      } else if (m.type === 'gain') {
        // `ramp`: over how many milliseconds (the music makes room for a voice slowly)
        const s = this.streams.get(m.id);
        if (s) s.setGain(m.gain, m.ramp === undefined ? RAMP_MS : m.ramp);
      } else if (m.type === 'remove') this.streams.delete(m.id);
    };
  }

  process(inputs, outputs) {
    const out = outputs[0];
    const left = out[0];
    const right = out.length > 1 ? out[1] : out[0];
    for (const s of this.streams.values()) s.mix(left, right);
    if (out.length === 1) for (let i = 0; i < left.length; i++) left[i] *= 0.5;
    // Never past full scale, however much plays at once
    for (let i = 0; i < left.length; i++) left[i] = limit(left[i]);
    if (right !== left) for (let i = 0; i < right.length; i++) right[i] = limit(right[i]);
    return true;
  }
}

/** Cuts the microphone into pieces of 20 ms, which is what the voice chat sends. */
class Microphone extends AudioWorkletProcessor {
  constructor() {
    super();
    this.frame = new Float32Array(960);
    this.fill = 0;
  }

  process(inputs) {
    const input = inputs[0];
    if (!input || !input.length) return true;
    const src = input[0];
    for (let i = 0; i < src.length; i++) {
      this.frame[this.fill++] = src[i];
      if (this.fill === this.frame.length) {
        const copy = this.frame.slice();
        this.port.postMessage(copy, [copy.buffer]);
        this.fill = 0;
      }
    }
    return true;
  }
}

/** Cuts our own music (a file that plays, a tab's sound) into stereo pieces of 20 ms for the room. */
class MusicCapture extends AudioWorkletProcessor {
  constructor() {
    super();
    this.left = new Float32Array(960);
    this.right = new Float32Array(960);
    this.fill = 0;
  }

  process(inputs) {
    const input = inputs[0];
    if (!input || !input.length) return true;
    const l = input[0];
    const r = input.length > 1 ? input[1] : input[0];
    for (let i = 0; i < l.length; i++) {
      this.left[this.fill] = l[i];
      this.right[this.fill] = r[i];
      if (++this.fill === 960) {
        const frame = new Float32Array(1920);
        frame.set(this.left, 0);
        frame.set(this.right, 960);
        this.port.postMessage(frame, [frame.buffer]);
        this.fill = 0;
      }
    }
    return true;
  }
}

registerProcessor('psrpt-mixer', Mixer);
registerProcessor('psrpt-microphone', Microphone);
registerProcessor('psrpt-music-capture', MusicCapture);
