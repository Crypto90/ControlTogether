// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sound: the game's audio, the other players' voices and the room's music (what
// the host shares of a program on its computer) are Opus, decoded by the browser
// (WebCodecs) and played through one mixer on the audio thread. The own
// microphone goes the other way.

import { micConstraints } from './devices.js';

const RATE = 48000;
const VOICE_FRAME = 960; // 20 ms
/** A voice frame quieter than this is not sent ... */
export const GATE_RMS = 0.006;
/** ... unless somebody was heard this short a time ago. */
const HANGOVER_MS = 450;

/** While somebody else talks, the music plays this loud (of its volume) ... */
export const MUSIC_DUCKED = 0.3;
/** ... goes down this quickly when they start, ... */
export const DUCK_DOWN_MS = 150;
/** ... and back up this slowly ... */
export const DUCK_UP_MS = 500;
/** ... once nobody else has been heard for this long: a pause between two words keeps it down. */
export const DUCK_HOLD_MS = 600;

export class Sound {
  constructor() {
    this.context = null;
    this.mixer = null;
    this.gameDecoder = null;
    this.gameChannels = 2;
    this.gameTime = 0;
    this.gameVolume = 1;
    this.voiceVolume = 1;
    /** @type {Map<number, object>} by player */
    this.voices = new Map();
    this.muted = new Set();
    this.deafened = false;
    this.micStream = null;
    /** The start of the microphone the browser has not answered yet, null without one. */
    this.micStarting = null;
    this.micTurn = 0; // counted up by stopMic(): a microphone that comes after it is let go again
    this.micNode = null;
    this.micSource = null;
    this.encoder = null;
    this.micMuted = false;
    this.micTime = 0;
    this.lastLoudMs = 0;
    this.onVoiceFrame = null;
    this.onTalking = null;
    this.talking = new Map(); // player -> when last heard
    this.selfTalkingMs = 0;
    /** This player's own place: its voice never lowers the music. */
    this.selfSlot = -1;
    this.musicDecoder = null;
    this.musicTime = 0;
    this.musicVolume = 0.7;
    this.musicMuted = false;
    /** "Lower the music while someone talks", and whether it is lowered right now. */
    this.musicDuck = true;
    this.ducked = false;
    this.problem = '';
  }

  static supported() {
    return typeof AudioDecoder === 'function' && typeof AudioWorkletNode === 'function';
  }

  static canSpeak() {
    return typeof AudioEncoder === 'function' && typeof AudioData === 'function'
      && !!(navigator.mediaDevices && navigator.mediaDevices.getUserMedia);
  }

  /** Has to be called from a click or key press: browsers only start sound then. */
  async start() {
    if (this.context) {
      await this.wake();
      return true;
    }
    if (!Sound.supported()) {
      this.problem = 'This browser cannot play the sound (it lacks WebCodecs audio). A current Chrome, Edge, Firefox or Safari can.';
      return false;
    }
    try {
      this.context = new AudioContext({ sampleRate: RATE, latencyHint: 'interactive' });
      await this.context.audioWorklet.addModule(new URL('./audio-worklet.js', import.meta.url));
      this.mixer = new AudioWorkletNode(this.context, 'psrpt-mixer', { numberOfInputs: 0, outputChannelCount: [2] });
      this.mixer.connect(this.context.destination);
      await this.wake();
      return true;
    } catch (e) {
      this.problem = 'The sound could not be started: ' + (e && e.message ? e.message : e);
      this.context = null;
      return false;
    }
  }

  /**
   * Asks the browser to let the sound play. It only does so after a click or a key
   * press, and some browsers leave the question open until then: this never waits
   * for longer than a moment, and is simply asked again at the next click.
   */
  async wake() {
    if (!this.context || this.context.state !== 'suspended') return;
    const resumed = this.context.resume().catch(() => {});
    await Promise.race([resumed, new Promise((resolve) => setTimeout(resolve, 600))]);
  }

  post(id, audioData, start, max, gain) {
    const channels = audioData.numberOfChannels;
    const planes = [];
    for (let c = 0; c < channels; c++) {
      const plane = new Float32Array(audioData.numberOfFrames);
      audioData.copyTo(plane, { planeIndex: c, format: 'f32-planar' });
      planes.push(plane);
    }
    // How loud a player's voice is (the highlights of a game night: levelsNow())
    if (id.startsWith('voice')) this.measure(Number(id.slice(5)), planes[0]);
    audioData.close();
    // For clips (clip/clips.js), as heard here: nobody muted on this page is in them
    if (this.onSamples && id !== 'music') this.onSamples(id === 'game' ? -1 : Number(id.slice(5)), planes);
    this.mixer.port.postMessage({ type: 'pcm', id, planes, start, max, gain }, planes.map((p) => p.buffer));
  }

  // ------------------------------------------------------------------ the game

  /** What the console's sound looks like: {channels, rate}. */
  setGameFormat(header) {
    const channels = header && header.valid && header.channels ? header.channels : 2;
    if (this.gameDecoder && channels === this.gameChannels) return;
    this.gameChannels = channels;
    this.closeDecoder(this.gameDecoder);
    this.gameDecoder = null;
  }

  /** One Opus frame of the game's sound. */
  pushGame(opus) {
    if (!this.mixer) return;
    if (!this.gameDecoder || this.gameDecoder.state !== 'configured') {
      this.closeDecoder(this.gameDecoder);
      this.gameDecoder = new AudioDecoder({
        // 40 ms before it starts, never more than 150 ms behind
        output: (data) => this.post('game', data, 1920, 7200, this.gameVolume),
        error: (e) => console.warn('game sound decoder:', e),
      });
      this.gameDecoder.configure({ codec: 'opus', sampleRate: RATE, numberOfChannels: this.gameChannels });
    }
    this.gameTime += 10000;
    try {
      this.gameDecoder.decode(new EncodedAudioChunk({ type: 'key', timestamp: this.gameTime, data: opus }));
    } catch (e) {
      console.warn('game sound:', e);
    }
  }

  setGameVolume(volume) {
    this.gameVolume = volume;
    if (this.mixer) this.mixer.port.postMessage({ type: 'gain', id: 'game', gain: volume });
  }

  // ------------------------------------------------------------------ the others' voices

  voiceGain(slot) {
    return this.deafened || this.muted.has(slot) ? 0 : this.voiceVolume;
  }

  /** One Opus frame of a player's microphone. */
  pushVoice(slot, opus) {
    if (!this.mixer) return;
    let v = this.voices.get(slot);
    if (!v || v.decoder.state !== 'configured') {
      if (v) this.closeDecoder(v.decoder);
      const id = 'voice' + slot;
      v = { time: 0 };
      v.decoder = new AudioDecoder({
        // 60 ms before it starts, never more than 300 ms behind
        output: (data) => this.post(id, data, 2880, 14400, this.voiceGain(slot)),
        error: (e) => console.warn('voice decoder:', e),
      });
      v.decoder.configure({ codec: 'opus', sampleRate: RATE, numberOfChannels: 1 });
      this.voices.set(slot, v);
    }
    v.time += 20000;
    try {
      v.decoder.decode(new EncodedAudioChunk({ type: 'key', timestamp: v.time, data: opus }));
    } catch (e) {
      console.warn('voice:', e);
    }
    this.talking.set(slot, performance.now());
    // Somebody talks: the music makes room at once, not only with its next piece
    this.updateDuck();
  }

  /** Adds a piece of a voice to its player's loudness since levelsNow() was asked last. */
  measure(slot, samples) {
    if (!this.loudness) this.loudness = new Map();
    let l = this.loudness.get(slot);
    if (!l) this.loudness.set(slot, (l = { sum: 0, count: 0 }));
    for (let i = 0; i < samples.length; i++) l.sum += samples[i] * samples[i];
    l.count += samples.length;
  }

  /**
   * How loud each voice was since the last time asked (about every half second), by player, the own
   * place with selfSlot: the RMS times three, at most 1, as coplay/highlights.h takes it; 0 for
   * silence, for a muted microphone and for anybody one does not hear. Measured as it plays: nothing
   * is kept.
   */
  levelsNow(selfSlot) {
    const out = new Map();
    for (const [slot, l] of this.loudness || []) {
      if (l.count && !this.muted.has(slot)) out.set(slot, Math.min(1, Math.sqrt(l.sum / l.count) * 3));
      l.sum = 0;
      l.count = 0;
    }
    if (selfSlot !== undefined && this.selfLoud && this.selfLoud.count) {
      out.set(selfSlot, Math.min(1, Math.sqrt(this.selfLoud.sum / this.selfLoud.count) * 3));
    }
    if (this.selfLoud) {
      this.selfLoud.sum = 0;
      this.selfLoud.count = 0;
    }
    return out;
  }

  /** Who has been heard in the last moment, by player; the own place with selfSlot. */
  talkingNow(selfSlot) {
    const now = performance.now();
    const out = new Set();
    for (const [slot, at] of this.talking) if (now - at < 350) out.add(slot);
    if (selfSlot !== undefined && now - this.selfTalkingMs < 350) out.add(selfSlot);
    return out;
  }

  applyVoiceGains() {
    if (!this.mixer) return;
    for (const slot of this.voices.keys()) {
      this.mixer.port.postMessage({ type: 'gain', id: 'voice' + slot, gain: this.voiceGain(slot) });
    }
  }

  setVoiceVolume(volume) {
    this.voiceVolume = volume;
    this.applyVoiceGains();
  }

  setDeafened(on) {
    this.deafened = on;
    this.applyVoiceGains();
  }

  setPlayerMuted(slot, on) {
    if (on) this.muted.add(slot);
    else this.muted.delete(slot);
    this.applyVoiceGains();
  }

  /** A player has left: its place may go to somebody else. */
  forgetVoice(slot) {
    const v = this.voices.get(slot);
    if (v) this.closeDecoder(v.decoder);
    this.voices.delete(slot);
    this.talking.delete(slot);
    this.muted.delete(slot);
    if (this.mixer) this.mixer.port.postMessage({ type: 'remove', id: 'voice' + slot });
  }

  // ------------------------------------------------------------------ the room's music

  /** One Opus frame of the music the host shares: stereo, 20 ms. */
  pushMusic(opus) {
    if (!this.mixer) return;
    if (!this.musicDecoder || this.musicDecoder.state !== 'configured') {
      this.closeDecoder(this.musicDecoder);
      this.musicDecoder = new AudioDecoder({
        // 60 ms before it starts, never more than 300 ms behind, like a voice: music has no
        // picture to keep up with, and a gap in it is heard more than a little delay
        output: (data) => this.post('music', data, 2880, 14400, this.musicGain()),
        error: (e) => console.warn('music decoder:', e),
      });
      this.musicDecoder.configure({ codec: 'opus', sampleRate: RATE, numberOfChannels: 2 });
    }
    // Looked at with every piece: whether somebody has stopped talking for long enough
    this.updateDuck();
    this.musicTime += 20000;
    try {
      this.musicDecoder.decode(new EncodedAudioChunk({ type: 'key', timestamp: this.musicTime, data: opus }));
    } catch (e) {
      console.warn('music:', e);
    }
  }

  /** How loud the music plays now: its volume, lowered while somebody else talks, nothing while muted. */
  musicGain() {
    if (this.musicMuted) return 0;
    return this.musicVolume * (this.ducked ? MUSIC_DUCKED : 1);
  }

  sendMusicGain(rampMs) {
    if (this.mixer) this.mixer.port.postMessage({ type: 'gain', id: 'music', gain: this.musicGain(), ramp: rampMs });
  }

  /**
   * Whether another player has been heard a moment ago: the voices that make the rings around
   * the players (talkingNow), but not one's own, nor anybody one does not hear (muted here, or
   * all voices off).
   */
  othersTalking(now = performance.now()) {
    if (this.deafened) return false;
    for (const [slot, at] of this.talking) {
      if (slot !== this.selfSlot && !this.muted.has(slot) && now - at < DUCK_HOLD_MS) return true;
    }
    return false;
  }

  /** Lowers the music while somebody else talks, quickly; brings it back slowly once they stop. */
  updateDuck(now = performance.now()) {
    const duck = this.musicDuck && this.othersTalking(now);
    if (duck === this.ducked) return;
    this.ducked = duck;
    this.sendMusicGain(duck ? DUCK_DOWN_MS : DUCK_UP_MS);
  }

  /** @param {number} volume 0..1 */
  setMusicVolume(volume) {
    this.musicVolume = volume;
    this.sendMusicGain();
  }

  setMusicMuted(on) {
    this.musicMuted = on;
    this.sendMusicGain();
  }

  /** "Lower the music while someone talks". */
  setMusicDuck(on) {
    this.musicDuck = on;
    this.updateDuck();
  }

  /** The host has stopped sharing music: what is left of it goes. */
  forgetMusic() {
    this.closeDecoder(this.musicDecoder);
    this.musicDecoder = null;
    this.musicTime = 0;
    if (this.mixer) this.mixer.port.postMessage({ type: 'remove', id: 'music' });
  }

  // ------------------------------------------------------------------ the own microphone

  get micOn() {
    return !!this.micStream;
  }

  /**
   * Opens the microphone (the browser asks for permission). Once more while it still asks is the
   * same start, not a second microphone; one that was stopped meanwhile leaves nothing open.
   * @returns {Promise<string>} empty if it worked, otherwise why not
   */
  async startMic() {
    if (this.micStream) return '';
    if (!this.micStarting) {
      const starting = this.openMic().finally(() => {
        if (this.micStarting === starting) this.micStarting = null;
      });
      this.micStarting = starting;
    }
    return this.micStarting;
  }

  async openMic() {
    if (!this.context) return 'The sound has not been started.';
    if (!Sound.canSpeak()) return 'This browser cannot send a microphone (it lacks WebCodecs audio encoding).';
    const turn = this.micTurn;
    try {
      // The microphone chosen under Voice & webcam, where it is there
      const stream = await navigator.mediaDevices.getUserMedia({ audio: micConstraints(), video: false });
      // The voice chat or the session was left while the browser asked: nobody is to hear this one
      if (turn !== this.micTurn) {
        for (const track of stream.getTracks()) track.stop();
        return '';
      }
      this.micStream = stream;
    } catch (e) {
      if (turn !== this.micTurn) return '';
      return e && e.name === 'NotAllowedError' ? 'The browser was not allowed to use the microphone.'
        : 'No microphone could be opened: ' + (e && e.message ? e.message : e);
    }
    try {
      this.encoder = new AudioEncoder({
        output: (chunk) => {
          const data = new Uint8Array(chunk.byteLength);
          chunk.copyTo(data);
          if (this.onVoiceFrame) this.onVoiceFrame(data);
        },
        error: (e) => console.warn('voice encoder:', e),
      });
      this.encoder.configure({
        codec: 'opus',
        sampleRate: RATE,
        numberOfChannels: 1,
        bitrate: 32000,
        opus: { frameDuration: 20000, application: 'voip', signal: 'voice', useinbandfec: true, packetlossperc: 5 },
      });
      this.micSource = this.context.createMediaStreamSource(this.micStream);
      this.micNode = new AudioWorkletNode(this.context, 'psrpt-microphone', { numberOfInputs: 1, numberOfOutputs: 0 });
      this.micNode.port.onmessage = (e) => this.onMicFrame(e.data);
      this.micSource.connect(this.micNode);
    } catch (e) {
      this.stopMic();
      return 'The microphone could not be started: ' + (e && e.message ? e.message : e);
    }
    return '';
  }

  onMicFrame(frame) {
    if (!this.encoder || this.encoder.state !== 'configured' || this.micMuted) return;
    let sum = 0;
    for (let i = 0; i < frame.length; i++) sum += frame[i] * frame[i];
    const rms = Math.sqrt(sum / frame.length);
    const now = performance.now();
    // The own loudness, as the others' (levelsNow()): only while the microphone is on and not muted
    if (!this.selfLoud) this.selfLoud = { sum: 0, count: 0 };
    this.selfLoud.sum += sum;
    this.selfLoud.count += frame.length;
    if (rms >= GATE_RMS) this.lastLoudMs = now;
    // Silence is not sent; the end of a word still is
    if (now - this.lastLoudMs > HANGOVER_MS) return;
    this.selfTalkingMs = now;
    if (this.onSamples && this.selfSlot >= 0) this.onSamples(this.selfSlot, [frame]);
    this.micTime += 20000;
    const data = new AudioData({
      format: 'f32-planar',
      sampleRate: RATE,
      numberOfFrames: VOICE_FRAME,
      numberOfChannels: 1,
      timestamp: this.micTime,
      data: frame,
    });
    try {
      this.encoder.encode(data);
    } catch (e) {
      console.warn('voice encode:', e);
    }
    data.close();
  }

  setMicMuted(on) {
    this.micMuted = on;
  }

  stopMic() {
    this.micTurn++;
    this.micStarting = null;
    if (this.micNode) {
      this.micNode.port.onmessage = null;
      this.micNode.disconnect();
    }
    if (this.micSource) this.micSource.disconnect();
    if (this.micStream) for (const track of this.micStream.getTracks()) track.stop();
    this.closeDecoder(this.encoder);
    this.micNode = null;
    this.micSource = null;
    this.micStream = null;
    this.encoder = null;
  }

  // ------------------------------------------------------------------

  closeDecoder(coder) {
    if (coder && coder.state !== 'closed') {
      try {
        coder.close();
      } catch (e) {
        // gone already
      }
    }
  }

  /** The session is over; the sound itself stays ready for the next one. */
  reset() {
    this.closeDecoder(this.gameDecoder);
    this.gameDecoder = null;
    for (const slot of Array.from(this.voices.keys())) this.forgetVoice(slot);
    this.forgetMusic();
    this.talking.clear();
    this.ducked = false;
    this.selfSlot = -1;
    if (this.mixer) this.mixer.port.postMessage({ type: 'remove', id: 'game' });
  }

  close() {
    this.reset();
    this.stopMic();
    if (this.context) this.context.close().catch(() => {});
    this.context = null;
    this.mixer = null;
  }
}
