// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Makes the MP4 of a clip in the browser: H.264 and AAC from its own encoders (WebCodecs), the index in front
// (mp4.js). Where it has no AAC encoder the sound goes in as Opus, which browsers and most players take too.

import { CLIP_RATE, FORMAT, mixClip } from './core.js';
import { ClipRender } from './draw.js';
import { Mp4Writer } from './mp4.js';

/** The encoder settings to try, the best first. */
function videoChoices(width, height, fps) {
  const bitrate = (fps > 30 ? 16_000_000 : 10_000_000) * (width * height < 1920 * 1080 ? 0.6 : 1);
  const list = [];
  for (const hardwareAcceleration of ['no-preference', 'prefer-software']) {
    for (const codec of ['avc1.64002a', 'avc1.4d002a', 'avc1.42002a', 'avc1.640033', 'avc1.42e033']) {
      list.push({ codec, width, height, bitrate, framerate: fps, hardwareAcceleration, latencyMode: 'quality', avc: { format: 'annexb' } });
    }
  }
  return list;
}

async function chooseVideo(width, height, fps) {
  if (typeof VideoEncoder !== 'function') return null;
  for (const c of videoChoices(width, height, fps)) {
    const s = await VideoEncoder.isConfigSupported(c).catch(() => null);
    if (s && s.supported) return c;
  }
  return null;
}

async function chooseAudio() {
  if (typeof AudioEncoder !== 'function') return null;
  for (const codec of ['mp4a.40.2', 'opus']) {
    const c = { codec, sampleRate: CLIP_RATE, numberOfChannels: 2, bitrate: 192000 };
    const s = await AudioEncoder.isConfigSupported(c).catch(() => null);
    if (s && s.supported) return c;
  }
  return null;
}

/** Whether this browser can make a video of a clip: '' or why not, in words for the player. */
export async function cannotMake() {
  if (typeof VideoDecoder !== 'function' || !await chooseVideo(1280, 720, 30)) {
    return 'This browser cannot make videos. Chrome and Edge can, a current Safari too, and so do the apps.';
  }
  return '';
}

const tick = () => new Promise((resolve) => setTimeout(resolve));

/** Encodes samples (interleaved, two channels) and hands each frame on; resolves with the encoder's description. */
async function encodeSound(config, samples, out) {
  let description = null;
  let problem = null;
  const encoder = new AudioEncoder({
    output: (chunk, meta) => {
      if (meta && meta.decoderConfig && meta.decoderConfig.description) {
        const d = meta.decoderConfig.description;
        description = d instanceof ArrayBuffer ? new Uint8Array(d.slice(0)) : new Uint8Array(d.buffer.slice(d.byteOffset, d.byteOffset + d.byteLength));
      }
      const data = new Uint8Array(chunk.byteLength);
      chunk.copyTo(data);
      out(data, chunk.duration);
    },
    error: (e) => { problem = e; },
  });
  encoder.configure(config);
  const frames = samples.length / 2;
  for (let at = 0; at < frames && !problem; at += 4800) {
    const n = Math.min(4800, frames - at);
    const data = new Float32Array(n * 2);
    for (let i = 0; i < n * 2; i++) data[i] = samples[at * 2 + i] / 32768;
    const piece = new AudioData({ format: 'f32', sampleRate: CLIP_RATE, numberOfFrames: n, numberOfChannels: 2, timestamp: Math.round(at * 1000000 / CLIP_RATE), data });
    encoder.encode(piece);
    piece.close();
  }
  if (!problem) await encoder.flush().catch((e) => { problem = e; });
  if (encoder.state !== 'closed') encoder.close();
  if (problem) throw problem;
  return description;
}

/**
 * How many samples this browser's encoder puts in front of the sound: each system's AAC encoder has another
 * run-up, and none says so. A click is encoded and decoded again, and where it comes out tells.
 */
async function runUp(config) {
  const click = new Int16Array(16384 * 2);
  for (let i = 0; i < 8; i++) click[(8000 + i) * 2] = click[(8000 + i) * 2 + 1] = i % 2 ? -30000 : 30000;
  const frames = [];
  const description = await encodeSound(config, click, (data) => frames.push(data));
  let at = 0;
  let best = -1;
  let loudest = 0;
  const decoder = new AudioDecoder({
    output: (data) => {
      const plane = new Float32Array(data.numberOfFrames);
      data.copyTo(plane, { planeIndex: 0, format: 'f32-planar' });
      for (let i = 0; i < plane.length; i++) {
        if (Math.abs(plane[i]) > loudest) {
          loudest = Math.abs(plane[i]);
          best = at + i;
        }
      }
      at += plane.length;
      data.close();
    },
    error: () => {},
  });
  decoder.configure({ codec: config.codec, sampleRate: CLIP_RATE, numberOfChannels: 2, ...(description ? { description } : {}) });
  frames.forEach((data, i) => decoder.decode(new EncodedAudioChunk({ type: 'key', timestamp: i * 20000, data })));
  await decoder.flush().catch(() => {});
  if (decoder.state !== 'closed') decoder.close();
  const found = best - 8003;
  return best >= 0 && found >= 0 && found <= 4096 ? found : 1024;
}

/**
 * @param {import('./core.js').Clip} clip
 * @param {{fromMs: number, toMs: number, look: object}} what on the clip's own clock; look: scene.js usualLook()
 * @param {(part: number) => void} progress
 * @param {{stopped: boolean}} stop
 * @param {string} [logo]
 * @param {{begin: function({fromMs, toMs, sound, width, height}), picture: function(Uint8Array, number, boolean), end: function(number): Promise<any>, stop: function()}} [sink]
 *   the phone apps (clipapp.js): they take the encoded pictures and make the sound and the file themselves
 * @returns {Promise<Blob|any|null>} the video (with a sink: what its end() gave); null when stopped; throws in words for the player
 */
export async function makeVideo(clip, what, progress, stop, logo, sink = null) {
  const render = new ClipRender(clip, logo);
  let encoder = null;
  try {
    await render.open();
    const from = Math.max(what.fromMs, clip.startMs);
    const to = Math.min(what.toMs, clip.endMs);
    if (to < from + 200) throw new Error('There is nothing left of this clip.');
    // Full HD with all its pictures; what a weaker phone's encoder cannot take, with half of them, then smaller
    let width = 0;
    let height = 0;
    let fps = 0;
    let config = null;
    for (const [long, short, most] of [[1920, 1080, 60], [1920, 1080, 30], [1280, 720, 60], [1280, 720, 30]]) {
      if (config || (most === 60 && render.fps < 60)) continue;
      [width, height] = what.look.format === FORMAT.Wide ? [long, short] : [short, long];
      fps = most;
      config = await chooseVideo(width, height, fps);
    }
    if (!config) throw new Error(await cannotMake() || 'The video could not be encoded.');
    const file = sink ? null : new Mp4Writer();
    if (file) file.setVideo(width, height);
    else sink.begin({ fromMs: from, toMs: to, sound: await render.sound(what.look), width, height });
    let problem = null;
    encoder = new VideoEncoder({
      output: (chunk) => {
        const data = new Uint8Array(chunk.byteLength);
        chunk.copyTo(data);
        if (file) file.addVideo(data, chunk.timestamp, chunk.timestamp, chunk.type === 'key');
        else sink.picture(data, chunk.timestamp, chunk.type === 'key');
      },
      error: (e) => { problem = e; },
    });
    encoder.configure(config);
    const canvas = document.createElement('canvas');
    canvas.width = width;
    canvas.height = height;
    const ctx = canvas.getContext('2d', { alpha: false });
    // A few pictures wait in the encoder at a time. One that wants more before it gives the first back gets them; one
    // that stays silent is given up (the iPhone simulator's is)
    let most = 4;
    let moved = performance.now();
    const room = async () => {
      let size = encoder.encodeQueueSize;
      while (size > most && !problem && !stop.stopped) {
        await tick();
        if (encoder.encodeQueueSize < size) moved = performance.now();
        size = encoder.encodeQueueSize;
        const still = performance.now() - moved;
        if (still > 400 && most < 16) {
          most += 4;
          moved = performance.now();
        } else if (still > 10000) throw new Error('This device\'s video encoder does not answer. Try it once more, or restart the device.');
      }
    };
    const count = Math.max(1, Math.trunc((to - from) * fps / 1000));
    for (let i = 0; i < count; i++) {
      if (stop.stopped) return null;
      if (problem) throw problem;
      await render.draw(ctx, from + Math.trunc(i * 1000 / fps), what.look, width, height, from);
      const frame = new VideoFrame(canvas, { timestamp: Math.trunc(i * 1000000 / fps), duration: Math.trunc(1000000 / fps) });
      encoder.encode(frame, { keyFrame: i % (fps * 2) === 0 });
      frame.close();
      await room();
      progress(0.95 * (i + 1) / count);
      // The page stays awake: its buttons, and Stop
      if (i % 4 === 3) await tick();
    }
    await encoder.flush();
    if (problem) throw problem;
    if (sink) {
      if (stop.stopped) return null;
      const made = await sink.end(Math.trunc(count * 1000000 / fps));
      progress(1);
      return made;
    }
    const sound = await chooseAudio();
    if (sound) {
      const samples = mixClip(clip, from, to, await render.sound(what.look));
      const priming = sound.codec === 'opus' ? 312 : await runUp(sound);
      const frames = [];
      const description = await encodeSound(sound, samples, (data) => frames.push(data));
      if (sound.codec === 'opus') file.setAudio('opus', CLIP_RATE, 2, null, priming, 960);
      else file.setAudio('aac', CLIP_RATE, 2, description || Uint8Array.of(0x11, 0x90), priming);
      for (const data of frames) file.addAudio(data);
    }
    if (stop.stopped) return null;
    const done = file.finish(Math.trunc(count * 1000000 / fps));
    if (!done) throw new Error('The video could not be encoded.');
    progress(1);
    return new Blob([done], { type: 'video/mp4' });
  } catch (e) {
    if (stop.stopped) return null;
    console.warn('clip video:', e);
    throw e instanceof DOMException ? new Error('The video could not be encoded.') : e;
  } finally {
    if (encoder && encoder.state !== 'closed') encoder.close();
    if (sink && stop.stopped) sink.stop();
    render.close();
  }
}
