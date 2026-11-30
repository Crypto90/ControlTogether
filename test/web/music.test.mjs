// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The room's music on the browser page: the packet and the bits as coplay has them
// (coplay/include/coplay/protocol.h), a guest's session handing the music on in order and only
// while it asks for it, the sound's own stereo decoder and how the music makes room while
// somebody else talks, and the mixer on the audio thread (web/js/audio-worklet.js): volumes that
// change smoothly, and a sum that never goes past full scale.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { Session } = await import(path.join(web, 'session.js'));

// ------------------------------------------------------------------ the protocol

test('the constants are the app\'s', () => {
  const h = fs.readFileSync(path.join(here, '..', '..', 'coplay', 'include', 'coplay', 'protocol.h'), 'utf8');
  const value = (pattern) => {
    const m = h.match(pattern);
    assert.ok(m, String(pattern));
    return m[1].startsWith('0x') ? parseInt(m[1], 16) : 1 << Number(m[1]);
  };
  assert.equal(P.PT.Music, 0x2d);
  assert.equal(P.PT.Music, value(/\bMusic = (0x[0-9A-Fa-f]+)/));
  assert.equal(P.WANT_MUSIC, 1 << 6);
  assert.equal(P.WANT_MUSIC, value(/\bkWantMusic = 1 << (\d+)/));
  assert.equal(P.MEDIA_MUSIC, 1 << 6);
  assert.equal(P.MEDIA_MUSIC, value(/\bkMediaMusic = 1 << (\d+)/));
  assert.equal(P.MEDIA_MUSIC_IN_STREAMS, 1 << 7);
  assert.equal(P.MEDIA_MUSIC_IN_STREAMS, value(/\bkMediaMusicInStreams = 1 << (\d+)/));
  // A packet type of its own, and a want bit next to the others
  const types = Object.values(P.PT);
  assert.equal(types.filter((t) => t === P.PT.Music).length, 1);
  const wants = P.WANT_VIDEO | P.WANT_AUDIO | P.WANT_HAPTICS | P.WANT_INPUTS | P.WANT_VOICE | P.WANT_CAMS;
  assert.equal(wants & P.WANT_MUSIC, 0);
  assert.equal(wants | P.WANT_MUSIC, 0x7f);
  const media = P.MEDIA_VOICE | P.MEDIA_MUTED | P.MEDIA_CAMERA | P.MEDIA_SILENCED | P.MEDIA_LIVE | P.MEDIA_NO_STREAMS;
  assert.equal(media & (P.MEDIA_MUSIC | P.MEDIA_MUSIC_IN_STREAMS), 0);
});

test('the host shares music when its own entry, slot 0, says so', () => {
  const state = (hostMedia, guestMedia = 0) => ({
    participants: [{ slot: 0, host: true, media: hostMedia }, { slot: 2, media: guestMedia }],
  });
  assert.equal(P.hostSharesMusic(state(P.MEDIA_MUSIC)), true);
  assert.equal(P.hostSharesMusic(state(P.MEDIA_MUSIC | P.MEDIA_MUSIC_IN_STREAMS | P.MEDIA_VOICE)), true);
  assert.equal(P.hostSharesMusic(state(0)), false);
  assert.equal(P.hostSharesMusic(state(P.MEDIA_MUSIC_IN_STREAMS)), false);
  // A guest cannot share music with the room
  assert.equal(P.hostSharesMusic(state(0, P.MEDIA_MUSIC)), false);
  assert.equal(P.hostSharesMusic({ participants: [{ slot: 2, media: P.MEDIA_MUSIC }] }), false);
  assert.equal(P.hostSharesMusic(null), false);
  assert.equal(P.hostSharesMusic({}), false);
});

// ------------------------------------------------------------------ a guest's session

const ALL = P.WANT_VIDEO | P.WANT_AUDIO | P.WANT_VOICE | P.WANT_CAMS;

function guest(want = ALL | P.WANT_MUSIC) {
  const music = [];
  const audio = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8), want },
    { onMusic: (opus) => music.push([...opus]), onAudio: (opus) => audio.push([...opus]) });
  s.connected = true;
  s.welcome = { slot: 2 };
  s.dc = { readyState: 'open', send: () => {} };
  return { s, music, audio };
}

const u32 = (v) => [(v >>> 24) & 255, (v >>> 16) & 255, (v >>> 8) & 255, v & 255];
const packet = (type, seq, ...opus) => new Uint8Array([type, ...u32(seq), ...opus]);
const music = (seq, ...opus) => packet(P.PT.Music, seq, ...opus);

test('music reaches the sound in order, one Opus frame each, without its number', () => {
  const { s, music: heard } = guest();
  const opus = Array.from({ length: 320 }, (_, i) => i & 255);
  s.onMessage(music(1, ...opus));
  s.onMessage(music(2, 7, 8, 9));
  s.onMessage(music(5, 10));
  assert.deepEqual(heard, [opus, [7, 8, 9], [10]]);
  assert.equal(s.stats.musicFrames, 3);
  assert.equal(s.lastMusicSeq, 5);
});

test('music that comes twice or late is dropped, and the numbers may go round', () => {
  const { s, music: heard } = guest();
  s.onMessage(music(10, 1));
  s.onMessage(music(10, 1)); // twice
  s.onMessage(music(9, 2)); // late
  s.onMessage(music(12, 3)); // one lost on the way: fine
  s.onMessage(music(11, 4)); // ... and it came after all, too late
  assert.deepEqual(heard, [[1], [3]]);
  assert.equal(s.stats.musicFrames, 2);
  // Past 2^32: 0 comes after 0xffffffff
  const { s: t, music: round } = guest();
  for (const seq of [0xfffffffe, 0xffffffff, 0, 1]) t.onMessage(music(seq, seq & 255));
  t.onMessage(music(0xffffffff, 9));
  assert.deepEqual(round, [[0xfe], [0xff], [0], [1]]);
});

test('without asking for music nothing reaches the sound, and the numbering goes on', () => {
  const { s, music: heard } = guest(ALL);
  s.onMessage(music(1, 1));
  s.onMessage(music(2, 2));
  assert.deepEqual(heard, []);
  // Counted as the app counts it, so that switching it on does not take old pieces
  assert.equal(s.stats.musicFrames, 2);
  s.pingNow = false;
  s.setWant(ALL | P.WANT_MUSIC);
  assert.equal(s.pingNow, true, 'the host is told at once');
  s.onMessage(music(2, 2));
  s.onMessage(music(3, 3));
  assert.deepEqual(heard, [[3]]);
  // Switched off again: what is still on its way is not played
  s.setWant(ALL);
  s.onMessage(music(4, 4));
  assert.deepEqual(heard, [[3]]);
});

test('a music packet without sound in it is nothing', () => {
  const { s, music: heard } = guest();
  s.onMessage(new Uint8Array([P.PT.Music]));
  s.onMessage(new Uint8Array([P.PT.Music, 0, 0, 1]));
  s.onMessage(music(1)); // a number and no Opus
  assert.deepEqual(heard, []);
  assert.equal(s.stats.musicFrames, 0);
  // ... and does not take the number either
  s.onMessage(music(1, 5));
  assert.deepEqual(heard, [[5]]);
});

test('music and the game\'s sound are numbered apart and go apart', () => {
  const { s, music: heard, audio } = guest();
  s.onMessage(packet(P.PT.Audio, 100, 1));
  s.onMessage(music(1, 2));
  s.onMessage(packet(P.PT.Audio, 101, 3));
  s.onMessage(music(2, 4));
  assert.deepEqual(audio, [[1], [3]]);
  assert.deepEqual(heard, [[2], [4]]);
  assert.equal(s.stats.audioFrames, 2);
  assert.equal(s.stats.musicFrames, 2);
  // Music without the game's sound (Just talk, Controller only): still there
  const { s: t, music: talk, audio: none } = guest(P.WANT_VOICE | P.WANT_MUSIC);
  t.onMessage(packet(P.PT.Audio, 1, 1));
  t.onMessage(music(1, 2));
  assert.deepEqual(none, []);
  assert.deepEqual(talk, [[2]]);
});

test('packets of kinds the page does not know are still passed over', () => {
  const { s, music: heard, audio } = guest();
  for (const type of [0x2c, 0x2e, 0x2f, 0x7f, 0xff]) {
    assert.doesNotThrow(() => s.onMessage(packet(type, 1, 1, 2, 3)));
  }
  assert.deepEqual(heard, []);
  assert.deepEqual(audio, []);
  assert.equal(s.stats.packets, 5);
  // ... and the music after them is as it was
  s.onMessage(music(1, 9));
  assert.deepEqual(heard, [[9]]);
});

// ------------------------------------------------------------------ the sound (web/js/audio.js)

const decoders = [];
globalThis.AudioDecoder = class {
  constructor(init) {
    this.init = init;
    this.state = 'unconfigured';
    this.chunks = [];
    decoders.push(this);
  }

  configure(config) {
    this.config = config;
    this.state = 'configured';
  }

  decode(chunk) {
    this.chunks.push(chunk);
  }

  close() {
    this.state = 'closed';
  }
};
globalThis.EncodedAudioChunk = class {
  constructor(o) {
    Object.assign(this, o);
  }
};

const A = await import(path.join(web, 'audio.js'));

function sound() {
  const s = new A.Sound();
  const posted = [];
  s.mixer = { port: { postMessage: (m) => posted.push(m) } };
  return { s, posted };
}

const gains = (posted) => posted.filter((m) => m.type === 'gain' && m.id === 'music').map((m) => [Math.round(m.gain * 1000) / 1000, m.ramp]);

test('music has a stereo decoder of its own, 20 ms a piece, into the mixer as "music"', () => {
  decoders.length = 0;
  const { s, posted } = sound();
  s.pushMusic(new Uint8Array([1, 2, 3]));
  s.pushMusic(new Uint8Array([4]));
  s.pushMusic(new Uint8Array([5]));
  assert.equal(decoders.length, 1);
  const d = decoders[0];
  assert.deepEqual(d.config, { codec: 'opus', sampleRate: 48000, numberOfChannels: 2 });
  assert.deepEqual(d.chunks.map((c) => c.timestamp), [20000, 40000, 60000]);
  assert.deepEqual([...d.chunks[0].data], [1, 2, 3]);
  // What it decodes goes to the mixer with the music's jitter buffer and volume (70 % unless changed)
  let closed = false;
  d.init.output({
    numberOfChannels: 2,
    numberOfFrames: 960,
    copyTo: (plane, o) => plane.fill(o.planeIndex ? 0.25 : 0.5),
    close: () => {
      closed = true;
    },
  });
  const pcm = posted.find((m) => m.type === 'pcm');
  assert.equal(pcm.id, 'music');
  assert.equal(pcm.start, 2880);
  assert.equal(pcm.max, 14400);
  assert.equal(pcm.gain, 0.7);
  assert.equal(pcm.planes.length, 2);
  assert.equal(pcm.planes[0][959], 0.5);
  assert.equal(pcm.planes[1][0], 0.25);
  assert.ok(closed);
  // Not the game's decoder, nor a voice's
  assert.equal(s.gameDecoder, null);
  assert.equal(s.voices.size, 0);
  // A decoder that broke is made again
  d.state = 'closed';
  s.pushMusic(new Uint8Array([6]));
  assert.equal(decoders.length, 2);
  assert.equal(decoders[1].config.numberOfChannels, 2);
});

test('nothing is decoded before the sound has started', () => {
  decoders.length = 0;
  const s = new A.Sound();
  s.pushMusic(new Uint8Array([1]));
  assert.equal(decoders.length, 0);
});

test('when the host stops, and when the session ends, the music goes', () => {
  decoders.length = 0;
  const { s, posted } = sound();
  s.pushMusic(new Uint8Array([1]));
  s.forgetMusic();
  assert.equal(decoders[0].state, 'closed');
  assert.equal(s.musicDecoder, null);
  assert.deepEqual(posted.at(-1), { type: 'remove', id: 'music' });
  // It starts again where the host shares again
  s.pushMusic(new Uint8Array([2]));
  assert.equal(decoders.length, 2);
  assert.equal(decoders[1].chunks[0].timestamp, 20000);
  posted.length = 0;
  s.reset();
  assert.equal(decoders[1].state, 'closed');
  assert.ok(posted.some((m) => m.type === 'remove' && m.id === 'music'));
  assert.ok(posted.some((m) => m.type === 'remove' && m.id === 'game'));
});

test('the music\'s volume and muting go to the mixer, on their own', () => {
  const { s, posted } = sound();
  s.setMusicVolume(0.5);
  s.setMusicMuted(true);
  s.setMusicMuted(false);
  s.setMusicVolume(0);
  assert.deepEqual(gains(posted), [[0.5, undefined], [0, undefined], [0.5, undefined], [0, undefined]]);
  // The game's and the voices' volumes stay theirs
  s.setGameVolume(0.8);
  s.setVoiceVolume(1.5);
  assert.equal(s.musicGain(), 0);
  assert.ok(posted.some((m) => m.type === 'gain' && m.id === 'game' && m.gain === 0.8));
});

test('while somebody else talks the music goes down to 30 %, quickly, and back up slowly', () => {
  const { s, posted } = sound();
  s.selfSlot = 2;
  s.talking.set(3, 1000);
  s.updateDuck(1010);
  assert.equal(s.ducked, true);
  assert.deepEqual(gains(posted), [[0.21, A.DUCK_DOWN_MS]]);
  assert.equal(A.DUCK_DOWN_MS, 150);
  // A pause between two words keeps it down
  s.updateDuck(1500);
  s.talking.set(3, 1550);
  s.updateDuck(2100);
  assert.equal(gains(posted).length, 1);
  // Nobody for 600 ms: back up, over half a second
  s.updateDuck(1550 + A.DUCK_HOLD_MS + 1);
  assert.equal(s.ducked, false);
  assert.deepEqual(gains(posted).at(-1), [0.7, A.DUCK_UP_MS]);
  assert.equal(A.DUCK_UP_MS, 500);
  assert.equal(A.DUCK_HOLD_MS, 600);
  // The volume changed while it is down: still 30 % of it
  s.updateDuck(5000);
  s.talking.set(4, 5000);
  s.updateDuck(5001);
  s.setMusicVolume(1);
  assert.deepEqual(gains(posted).at(-1), [0.3, undefined]);
});

test('one\'s own voice, a player muted here and voices switched off do not lower the music', () => {
  const { s, posted } = sound();
  s.selfSlot = 2;
  s.talking.set(2, 1000);
  s.updateDuck(1001);
  assert.equal(s.ducked, false);
  s.setPlayerMuted(3, true);
  s.talking.set(3, 1000);
  s.updateDuck(1002);
  assert.equal(s.ducked, false);
  s.setPlayerMuted(3, false);
  s.setDeafened(true);
  s.updateDuck(1003);
  assert.equal(s.ducked, false);
  s.setDeafened(false);
  s.updateDuck(1004);
  assert.equal(s.ducked, true);
  assert.deepEqual(gains(posted), [[0.21, 150]]);
});

test('"Lower the music while someone talks" switched off leaves the music as it is', () => {
  const { s, posted } = sound();
  s.talking.set(3, 1000);
  s.updateDuck(1001);
  assert.equal(s.ducked, true);
  // Off while it is down: back up at once, slowly
  s.setMusicDuck(false);
  assert.equal(s.ducked, false);
  assert.deepEqual(gains(posted).at(-1), [0.7, 500]);
  s.talking.set(3, performance.now());
  s.updateDuck();
  assert.equal(s.ducked, false);
  // On again while somebody talks: down
  s.setMusicDuck(true);
  assert.equal(s.ducked, true);
  // Muted, it stays silent however it is lowered
  s.setMusicMuted(true);
  assert.equal(s.musicGain(), 0);
});

test('a voice that arrives lowers the music at once, without waiting for the next piece of it', () => {
  decoders.length = 0;
  const { s, posted } = sound();
  s.pushVoice(3, new Uint8Array([1]));
  assert.equal(decoders[0].config.numberOfChannels, 1, 'the voice\'s own decoder');
  assert.equal(s.ducked, true);
  assert.deepEqual(gains(posted), [[0.21, 150]]);
  // The music's pieces look again: still somebody there
  s.pushMusic(new Uint8Array([2]));
  assert.equal(gains(posted).length, 1);
  // A session that ends forgets who talked
  s.reset();
  assert.equal(s.ducked, false);
  assert.equal(s.talking.size, 0);
});

// ------------------------------------------------------------------ the mixer (web/js/audio-worklet.js)

const processors = {};
globalThis.sampleRate = 48000;
globalThis.AudioWorkletProcessor = class {
  constructor() {
    this.port = { onmessage: null, postMessage: () => {} };
  }
};
globalThis.registerProcessor = (name, cls) => {
  processors[name] = cls;
};
await import(path.join(web, 'audio-worklet.js'));

function mixer() {
  const m = new processors['psrpt-mixer']();
  return {
    m,
    say: (data) => m.port.onmessage({ data }),
    /** One block of the audio thread: what came out, left and right. */
    block: (channels = 2) => {
      const out = Array.from({ length: channels }, () => new Float32Array(128));
      assert.equal(m.process([], [out]), true);
      return out;
    },
  };
}

const flat = (n, v) => new Float32Array(n).fill(v);

/** Plays `samples` of a stream that never runs dry, and gives what came out on the left. */
function play(x, id, samples, level) {
  const out = [];
  for (let done = 0; done < samples; done += 128) {
    const s = x.m.streams.get(id);
    if (s.buffered < 2880) x.say({ type: 'pcm', id, planes: [flat(960, level), flat(960, level)] });
    out.push(...x.block()[0]);
  }
  return out;
}

test('the mixer knows the music as a stream of its own', () => {
  assert.ok(processors['psrpt-mixer']);
  assert.ok(processors['psrpt-microphone']);
  const x = mixer();
  x.say({ type: 'pcm', id: 'music', planes: [flat(2880, 0.5), flat(2880, 0.25)], start: 2880, max: 14400, gain: 0.7 });
  const s = x.m.streams.get('music');
  assert.equal(s.channels, 2);
  assert.equal(s.startSamples, 2880);
  assert.equal(s.maxSamples, 14400);
  // Its first volume at once, not faded in from 1
  assert.equal(s.gain, 0.7);
  const [left, right] = x.block();
  assert.ok(Math.abs(left[0] - 0.35) < 1e-6);
  assert.ok(Math.abs(right[127] - 0.175) < 1e-6);
  x.say({ type: 'remove', id: 'music' });
  assert.equal(x.m.streams.has('music'), false);
  assert.equal(x.block()[0][0], 0);
});

test('a volume goes down and up in a straight line over the time it is given', () => {
  const x = mixer();
  x.say({ type: 'pcm', id: 'music', planes: [flat(2880, 0.5), flat(2880, 0.5)], start: 2880, max: 14400, gain: 1 });
  assert.equal(play(x, 'music', 128, 0.5)[0], 0.5);
  // Down to 30 % over 150 ms: 7200 samples
  x.say({ type: 'gain', id: 'music', gain: 0.3, ramp: 150 });
  const down = play(x, 'music', 7680, 0.5);
  const per = (0.5 * 0.7) / 7200;
  assert.ok(down[0] < 0.5 && down[0] > 0.5 - 2 * per, 'no step at the start');
  for (let i = 1; i < down.length; i++) {
    assert.ok(down[i] <= down[i - 1] + 1e-7, `down at ${i}`);
    assert.ok(down[i - 1] - down[i] < 2 * per, `smooth at ${i}`);
  }
  assert.ok(Math.abs(down[3599] - 0.5 * 0.65) < 1e-3, 'half way after half the time');
  assert.ok(Math.abs(down[7199] - 0.15) < 1e-6);
  assert.ok(Math.abs(down[7679] - 0.15) < 1e-6, 'and stays there');
  // Back up over 500 ms: 24000 samples
  x.say({ type: 'gain', id: 'music', gain: 1, ramp: 500 });
  const up = play(x, 'music', 24320, 0.5);
  for (let i = 1; i < up.length; i++) assert.ok(up[i] >= up[i - 1] - 1e-7, `up at ${i}`);
  assert.ok(Math.abs(up[11999] - 0.5 * 0.65) < 1e-3);
  assert.ok(up[23000] < 0.5);
  assert.ok(Math.abs(up[24319] - 0.5) < 1e-6);
  assert.equal(x.m.streams.get('music').gain, 1);
});

test('the game\'s and the voices\' volumes change as before, only without a click', () => {
  const x = mixer();
  x.say({ type: 'pcm', id: 'game', planes: [flat(1920, 0.4), flat(1920, 0.4)] });
  const s = x.m.streams.get('game');
  assert.equal(s.startSamples, 1920);
  assert.equal(s.maxSamples, 7200);
  x.say({ type: 'gain', id: 'game', gain: 0 });
  const out = play(x, 'game', 1280, 0.4);
  // Not a hard step to nothing, and gone within 20 ms (960 samples)
  assert.ok(out[0] > 0.39);
  assert.ok(out[480] > 0.15 && out[480] < 0.25);
  assert.equal(out[960], 0);
  assert.equal(out[1279], 0);
  // A gain for a stream that is not there changes nothing
  assert.doesNotThrow(() => x.say({ type: 'gain', id: 'voice5', gain: 1 }));
});

test('a volume keeps going its way while its stream is silent', () => {
  const x = mixer();
  // Less than it needs to start
  x.say({ type: 'pcm', id: 'music', planes: [flat(960, 0.5), flat(960, 0.5)], start: 2880, max: 14400, gain: 1 });
  x.say({ type: 'gain', id: 'music', gain: 0.3, ramp: 150 });
  // 56 blocks of 128 are 7168 samples, a little short of 150 ms (7200)
  for (let i = 0; i < 56; i++) assert.equal(x.block()[0][0], 0);
  const s = x.m.streams.get('music');
  assert.ok(s.gain > 0.3 && s.gain < 0.31);
  x.block();
  assert.equal(s.gain, 0.3, 'there after 150 ms all the same');
  // Once it plays, it plays at the volume it went to
  x.say({ type: 'pcm', id: 'music', planes: [flat(1920, 0.5), flat(1920, 0.5)] });
  assert.ok(Math.abs(x.block()[0][0] - 0.15) < 1e-6);
});

test('everything together never goes past full scale, and below the knee nothing changes', () => {
  const x = mixer();
  for (const id of ['game', 'voice1', 'music']) x.say({ type: 'pcm', id, planes: [flat(2880, 0.25), flat(2880, -0.25)], start: 1920 });
  let [left, right] = x.block();
  assert.equal(left[0], 0.75);
  assert.equal(right[0], -0.75);
  // Louder: bent towards 1, never past it, and louder still is still a little louder (as far as
  // the audio thread's numbers tell apart: very close to 1 they are all 1)
  const loud = (level) => {
    const y = mixer();
    for (const id of ['game', 'voice1', 'music']) y.say({ type: 'pcm', id, planes: [flat(2880, level), flat(2880, -level)], start: 1920 });
    const [l, r] = y.block();
    assert.equal(r[0], -l[0]);
    return l[0];
  };
  let before = 0.75;
  for (const level of [0.31, 0.32, 0.35, 0.4]) {
    const y = loud(level);
    assert.ok(y < 1 && y > before, `${level}: ${y}`);
    before = y;
  }
  for (const level of [0.6, 1, 4, 1000]) {
    const y = loud(level);
    assert.ok(y <= 1 && y >= before, `${level}: ${y}`);
  }
  // One channel: the two sides half each, and the same bend
  const z = mixer();
  z.say({ type: 'pcm', id: 'music', planes: [flat(2880, 1), flat(2880, 1)], start: 1920 });
  z.say({ type: 'pcm', id: 'game', planes: [flat(2880, 1), flat(2880, 1)], start: 1920 });
  const [mono] = z.block(1);
  assert.ok(mono[0] <= 1 && mono[0] > 0.9);
});

// ------------------------------------------------------------------ what plays now (0.9.8)

/** A MusicNow as coplay/src/protocol.cpp WriteMusicNow writes it. */
function musicNowBytes({ kind = 2, playing = true, track = 7, positionMs = 61000, durationMs = 214000, title = 'Midnight City',
  artist = 'M83', album = 'Hurry Up', hash = new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8]), size = 5000, index = 3, count = 12,
  guestsControl = null, guestsPlay = false, dj = null }) {
  const enc = new TextEncoder();
  const parts = [];
  const u8 = (v) => parts.push(Uint8Array.of(v));
  const u16 = (v) => parts.push(Uint8Array.of(v >> 8, v & 255));
  const u32 = (v) => parts.push(Uint8Array.of(v >>> 24, (v >>> 16) & 255, (v >>> 8) & 255, v & 255));
  const str = (t) => { const b = enc.encode(t); u8(b.length); parts.push(b); };
  u8(kind); u8(playing ? 1 : 0); u32(track); u32(positionMs); u32(durationMs);
  str(title); str(artist); str(album);
  parts.push(hash); u16(size);
  u16(index); u16(count);
  if (guestsControl !== null) u8(guestsControl ? 1 : 0);
  if (dj !== null) { parts.pop(); u8((guestsControl ? 1 : 0) | (guestsPlay ? 2 : 0)); u8(dj); }
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) { out.set(p, at); at += p.length; }
  return out;
}

test('what plays now, as the host writes it', () => {
  const m = P.readMusicNow(musicNowBytes({ guestsControl: true }));
  assert.equal(m.kind, P.MUSIC_FILES);
  assert.equal(m.playing, true);
  assert.equal(m.track, 7);
  assert.equal(m.positionMs, 61000);
  assert.equal(m.durationMs, 214000);
  assert.equal(m.title, 'Midnight City');
  assert.equal(m.artist, 'M83');
  assert.equal(m.album, 'Hurry Up');
  assert.equal(m.cover.valid, true);
  assert.equal(m.cover.size, 5000);
  assert.equal(m.index, 3);
  assert.equal(m.count, 12);
  assert.equal(m.guestsControl, true);
  // A guest plays to the room, and the host lets guests play
  const dj = P.readMusicNow(musicNowBytes({ guestsControl: false, guestsPlay: true, dj: 2 }));
  assert.equal(dj.dj, 2);
  assert.equal(dj.guestsPlay, true);
  assert.equal(dj.guestsControl, false);
  // Without the last byte: the host does not let guests
  assert.equal(P.readMusicNow(musicNowBytes({})).guestsControl, false);
  // No cover; a program's sound; a kind of a newer host reads as nothing; cut short is nothing
  assert.equal(P.readMusicNow(musicNowBytes({ size: 0 })).cover.valid, false);
  assert.equal(P.readMusicNow(musicNowBytes({ kind: 1, durationMs: 0 })).kind, P.MUSIC_PROGRAM);
  assert.equal(P.readMusicNow(musicNowBytes({ kind: 9 })).kind, P.MUSIC_NONE);
  const whole = musicNowBytes({});
  assert.equal(P.readMusicNow(whole.subarray(0, whole.length - 3)), null);
});

test('a press of the music controls, as the host reads it', () => {
  const f = P.musicControlFrame(42, P.MUSIC_SEEK, 7, 90000.4);
  assert.deepEqual(Array.from(f), [P.PT.MusicControlUp, 0, 0, 0, 42, P.MUSIC_SEEK, 0, 0, 0, 7, 0, 1, 0x5f, 0x90]);
  assert.equal(P.PT.MusicNow, 0x2e);
  assert.equal(P.PT.MusicControlUp, 0x32);
});

test("a guest's own music, as the host reads it", async () => {
  const { titleOf } = await import(path.join(web, 'ownmusic.js'));
  const long = 'ä'.repeat(70); // 140 bytes: cut where a character ends
  const f = P.musicNowUpFrame({ kind: 2, playing: true, track: 4, positionMs: 1234.6, durationMs: 200000, title: long,
    artist: 'Mia', index: 2, count: 5 });
  assert.equal(f[0], P.PT.MusicNowUp);
  const m = P.readMusicNow(f.subarray(1));
  assert.equal(m.kind, 2);
  assert.equal(m.playing, true);
  assert.equal(m.track, 4);
  assert.equal(m.positionMs, 1235);
  assert.equal(m.durationMs, 200000);
  assert.equal(m.title, 'ä'.repeat(60));
  assert.equal(m.artist, 'Mia');
  assert.equal(m.cover.valid, false);
  assert.equal(m.index, 2);
  assert.equal(m.count, 5);
  // It stops
  assert.equal(P.readMusicNow(P.musicNowUpFrame({ kind: 0 }).subarray(1)).kind, 0);
  // A frame: the type, the sequence, the Opus bytes
  assert.deepEqual(Array.from(P.musicUpFrame(258, Uint8Array.of(7, 8))), [P.PT.MusicUp, 0, 0, 1, 2, 7, 8]);
  assert.equal(titleOf('03 - Midnight_City.mp3'), '03 - Midnight City');
});

test("the host's list and its Spotify Jam", () => {
  const enc = new TextEncoder();
  const parts = [Uint8Array.of(0, 3, 0, 2)];
  for (const [t, a, d] of [['One', 'A', 1000], ['Two', 'B', 70000]]) {
    const tb = enc.encode(t), ab = enc.encode(a);
    parts.push(Uint8Array.of(tb.length), tb, Uint8Array.of(ab.length), ab, Uint8Array.of(d >>> 24, (d >>> 16) & 255, (d >>> 8) & 255, d & 255));
  }
  const bytes = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) { bytes.set(p, at); at += p.length; }
  const list = P.readMusicList(bytes);
  assert.equal(list.total, 3);
  assert.deepEqual(list.entries, [{ title: 'One', artist: 'A', durationMs: 1000 }, { title: 'Two', artist: 'B', durationMs: 70000 }]);
  assert.equal(P.readMusicList(bytes.subarray(0, 9)), null);
  assert.equal(P.musicListId({ hash: Uint8Array.of(1, 2, 3, 4, 5, 6, 7, 8) }), 0x01020304);
  // In MusicNow: after whose it is
  const now = musicNowBytes({ guestsControl: true, dj: 0 });
  const jam = enc.encode('https://spotify.link/xyz');
  const full = new Uint8Array(now.length + 10 + 1 + jam.length);
  full.set(now);
  full.set(Uint8Array.of(9, 9, 9, 9, 9, 9, 9, 9, 0, 50), now.length);
  full[now.length + 10] = jam.length;
  full.set(jam, now.length + 11);
  const m = P.readMusicNow(full);
  assert.equal(m.list.valid, true);
  assert.equal(m.list.size, 50);
  assert.equal(m.jam, 'https://spotify.link/xyz');
  assert.equal(P.readMusicNow(now).list.valid, false);
  assert.equal(P.readMusicNow(now).jam, '');
});
