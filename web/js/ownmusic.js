// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Our own music to the room from a web browser (docs/room-music.md), where the host lets guests
// play theirs: music files that play through the page, or the sound of a browser tab (Spotify's
// web player, YouTube Music) through the browser's tab sharing. Either is cut into stereo pieces of
// 20 ms (audio-worklet.js, psrpt-music-capture) and encoded as the room's music (Opus, 128 kbit/s),
// as the app's player does (gui/src/roommusicfiles.cpp).

const RATE = 48000;
const FRAME = 960;

/** "03 - Midnight_City.mp3" → "03 - Midnight City" */
export function titleOf(name) {
  return String(name || '').replace(/\.[^.]+$/, '').replace(/_/g, ' ').replace(/\s+/g, ' ').trim();
}

export class OwnMusic {
  /**
   * @param {object} sound the page's Sound (audio.js): its AudioContext, started
   * @param {{onFrame: function(Uint8Array, boolean), onNow: function(object), onEnd: function(string)}} h
   *   onFrame: an Opus frame, and whether to hear it here too (files; a tab is heard from the tab);
   *   onNow: what plays changed; onEnd: it stopped by itself (the tab's sharing ended), with why
   */
  constructor(sound, h) {
    this.sound = sound;
    this.h = h;
    this.kind = 0; // 0 nothing, 1 a tab's sound, 2 files
    this.files = [];
    this.index = -1;
    this.playing = false;
    this.track = 0;
    this.buffer = null;
    this.source = null;
    this.startedAt = 0;
    this.pausedAt = 0;
    this.stream = null;
    this.tabSource = null;
    this.tabTurn = 0; // counted up by stopTab(): a tab that is chosen after it is let go again
    this.capture = null;
    this.encoder = null;
    this.time = 0;
    this.loopback = false;
  }

  static supported() {
    return typeof AudioEncoder === 'function' && typeof AudioData === 'function' && typeof AudioWorkletNode === 'function';
  }

  static tabSupported() {
    return OwnMusic.supported() && !!(navigator.mediaDevices && navigator.mediaDevices.getDisplayMedia);
  }

  get on() {
    return this.kind !== 0;
  }

  /** The capture and the encoder, made once. */
  ensure() {
    const ctx = this.sound && this.sound.context;
    if (!ctx) throw new Error('The sound has not been started.');
    if (!this.capture) {
      this.capture = new AudioWorkletNode(ctx, 'psrpt-music-capture', {
        numberOfInputs: 1, numberOfOutputs: 0, channelCount: 2, channelCountMode: 'explicit', channelInterpretation: 'speakers',
      });
      this.capture.port.onmessage = (e) => this.encode(e.data);
    }
    if (!this.encoder || this.encoder.state === 'closed') {
      this.encoder = new AudioEncoder({
        output: (chunk) => {
          const data = new Uint8Array(chunk.byteLength);
          chunk.copyTo(data);
          if (this.on) this.h.onFrame(data, this.loopback);
        },
        error: (e) => console.warn('music encoder:', e),
      });
      this.encoder.configure({ codec: 'opus', sampleRate: RATE, numberOfChannels: 2, bitrate: 128000,
        opus: { frameDuration: 20000, application: 'audio' } });
    }
    return ctx;
  }

  encode(frame) {
    if (!this.on || !this.encoder || this.encoder.state !== 'configured') return;
    if (this.kind === 2 && !this.playing) return;
    this.time += 20000;
    const data = new AudioData({ format: 'f32-planar', sampleRate: RATE, numberOfFrames: FRAME, numberOfChannels: 2,
      timestamp: this.time, data: frame });
    try {
      this.encoder.encode(data);
    } catch (e) {
      console.warn('music encode:', e);
    }
    data.close();
  }

  // ------------------------------------------------------------ files

  /** Plays these files, the first at once; returns why not, or ''. */
  async playFiles(list) {
    const files = Array.from(list || []).filter((f) => f && f.size > 0);
    if (!files.length) return '';
    try {
      this.ensure();
    } catch (e) {
      return e.message;
    }
    this.stopTab();
    this.files = files.map((file) => ({ file, title: titleOf(file.name), durationMs: 0 }));
    this.kind = 2;
    this.loopback = true;
    return this.start(0);
  }

  async start(index, atMs = 0) {
    if (index < 0 || index >= this.files.length) return '';
    const ctx = this.ensure();
    this.stopSource();
    this.index = index;
    const entry = this.files[index];
    try {
      const bytes = await entry.file.arrayBuffer();
      if (this.index !== index || this.kind !== 2) return '';
      this.buffer = await ctx.decodeAudioData(bytes);
    } catch (e) {
      // One that cannot be played: the next one, or the end
      if (this.files.length > 1 && index + 1 < this.files.length) return this.start(index + 1);
      this.stop();
      return `“${entry.title}” cannot be played in this browser.`;
    }
    entry.durationMs = Math.round(this.buffer.duration * 1000);
    this.track++;
    this.playing = true;
    this.begin(atMs / 1000);
    this.h.onNow(this.now());
    return '';
  }

  begin(offset) {
    const ctx = this.sound.context;
    const src = ctx.createBufferSource();
    src.buffer = this.buffer;
    src.connect(this.capture);
    src.onended = () => {
      // The end of the song (not ours stopping it): the next one
      if (this.source === src && this.playing) this.next(true);
    };
    src.start(0, Math.max(0, Math.min(offset, this.buffer.duration)));
    this.source = src;
    this.startedAt = ctx.currentTime - offset;
  }

  stopSource() {
    const src = this.source;
    this.source = null;
    if (src) {
      src.onended = null;
      try {
        src.stop();
      } catch (e) {
        // not started yet
      }
      src.disconnect();
    }
  }

  positionMs() {
    if (this.kind !== 2 || !this.buffer) return 0;
    const at = this.playing ? this.sound.context.currentTime - this.startedAt : this.pausedAt;
    return Math.max(0, Math.min(this.buffer.duration, at)) * 1000;
  }

  toggle() {
    if (this.kind !== 2) return;
    if (this.playing) {
      this.pausedAt = this.positionMs() / 1000;
      this.playing = false;
      this.stopSource();
    } else if (this.buffer) {
      this.playing = true;
      this.begin(this.pausedAt);
    }
    this.h.onNow(this.now());
  }

  next(byItself = false) {
    if (this.kind !== 2) return;
    if (this.index + 1 < this.files.length) {
      this.start(this.index + 1);
    } else if (byItself) {
      // The end of the list: quiet
      this.stop();
    } else {
      this.start(0);
    }
  }

  previous() {
    if (this.kind !== 2) return;
    if (this.positionMs() > 3000 || this.index === 0) this.seek(0);
    else this.start(this.index - 1);
  }

  seek(ms) {
    if (this.kind !== 2 || !this.buffer) return;
    const at = Math.max(0, Math.min(this.buffer.duration * 1000, ms)) / 1000;
    this.track++;
    if (this.playing) {
      this.stopSource();
      this.begin(at);
    } else {
      this.pausedAt = at;
    }
    this.h.onNow(this.now());
  }

  // ------------------------------------------------------------ a tab's sound

  /** Shares a browser tab's sound (the browser asks which, with its sound); returns why not, or ''. */
  async shareTab() {
    let ctx;
    try {
      ctx = this.ensure();
    } catch (e) {
      return e.message;
    }
    const turn = ++this.tabTurn;
    let stream;
    try {
      // A picture has to be asked for too; only its sound is used
      stream = await navigator.mediaDevices.getDisplayMedia({ video: true, audio: true, systemAudio: 'include', preferCurrentTab: false });
    } catch (e) {
      return e && e.name === 'NotAllowedError' ? '' : 'The tab could not be shared: ' + (e && e.message ? e.message : e);
    }
    // The session was left, or other music chosen, while the browser asked which tab
    if (turn !== this.tabTurn) {
      for (const t of stream.getTracks()) t.stop();
      return '';
    }
    const audio = stream.getAudioTracks()[0];
    if (!audio) {
      for (const t of stream.getTracks()) t.stop();
      return 'That came without its sound. Share a tab, and tick "Share tab audio" (or "Also share tab audio").';
    }
    for (const t of stream.getVideoTracks()) t.enabled = false;
    this.stopSource();
    this.stopTab();
    this.stream = stream;
    this.tabSource = ctx.createMediaStreamSource(new MediaStream([audio]));
    this.tabSource.connect(this.capture);
    audio.addEventListener('ended', () => {
      if (this.stream === stream) {
        this.stop();
        this.h.onEnd('');
      }
    });
    this.kind = 1;
    this.loopback = false;
    this.playing = true;
    this.track++;
    this.tabTitle = audio.label && !/^(System|Tab|Screen)/i.test(audio.label) ? audio.label : '';
    this.h.onNow(this.now());
    return '';
  }

  stopTab() {
    this.tabTurn++;
    if (this.tabSource) this.tabSource.disconnect();
    if (this.stream) for (const t of this.stream.getTracks()) t.stop();
    this.tabSource = null;
    this.stream = null;
  }

  // ------------------------------------------------------------ together

  stop() {
    this.stopSource();
    this.stopTab();
    this.kind = 0;
    this.playing = false;
    this.buffer = null;
    this.index = -1;
    this.h.onNow(this.now());
  }

  /** What plays, as the host gets it (proto.js musicNowUpFrame). */
  now() {
    if (this.kind === 1) {
      return { kind: 1, playing: true, track: this.track, title: this.tabTitle || 'A browser tab' };
    }
    if (this.kind === 2 && this.index >= 0) {
      const f = this.files[this.index];
      return { kind: 2, playing: this.playing, track: this.track, positionMs: this.positionMs(), durationMs: f.durationMs,
        title: f.title, index: this.index + 1, count: this.files.length };
    }
    return { kind: 0 };
  }
}
