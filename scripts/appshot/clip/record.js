// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// See record.html. What happens when, and who is there, is in evening.js.

import { PIECE, Clip, ClipBuffer } from '/web/js/clip/core.js';
import { makeVideo } from '/web/js/clip/make.js';
import { usualLook } from '/web/js/clip/scene.js';
import { PAD_BITS } from '/web/js/padshapes.js';
import { GAME, LENGTH, MADE, PEOPLE, LOOKS, pads, look, emotes, entrances, presses, talks } from './evening.js';
import { bringPieces, styleOf } from './pieces.js';

const FPS = 60;
const CAM_FPS = 15;
const utf8 = new TextEncoder();
const put = (name, body) => fetch(`/put/${name}`, { method: 'POST', body }).then((r) => { if (!r.ok) throw new Error(`put ${name}`); });
const real = () => new Promise((ok) => clock.real.raf(ok));

/** One webcam picture of somebody: how far the mouth is open, how they move, whether they blink. */
async function cam(who, ms) {
  const people = document.getElementById('people').contentWindow;
  const p = PEOPLE[who];
  const happy = Math.max(0, Math.min(1, (ms - 5000) / 400)) * Math.max(0, Math.min(1, (8800 - ms) / 900));
  const says = talks(ms).includes(who);
  const mouth = says ? 0.25 + 0.75 * Math.abs(Math.sin(ms / 95 + who) * Math.sin(ms / 61 + who * 2)) : happy * (0.75 + 0.25 * Math.sin(ms / 130 + who));
  const svg = people.person(p.room, p.tint, mouth);
  const sway = Math.sin(ms / 900 + who * 1.7) * 1.6 + happy * Math.sin(ms / 150 + who * 2) * 2.4;
  const lift = -happy * Math.abs(Math.sin(ms / 170 + who)) * 6;
  const figure = svg.lastElementChild;
  figure.setAttribute('transform', `translate(0 ${lift.toFixed(2)}) ${figure.getAttribute('transform')} rotate(${sway.toFixed(2)} 160 200)`);
  if ((ms + who * 830) % 2900 < 130) {
    for (const r of svg.querySelectorAll('rect[height="11"]')) {
      r.setAttribute('y', 90);
      r.setAttribute('height', 2.4);
      r.setAttribute('rx', 1.2);
    }
    for (const c of svg.querySelectorAll('circle[r="1.5"]')) c.setAttribute('opacity', 0);
  }
  svg.setAttribute('xmlns', 'http://www.w3.org/2000/svg');
  svg.setAttribute('width', 640);
  svg.setAttribute('height', 360);
  const img = new Image();
  img.src = URL.createObjectURL(new Blob([new XMLSerializer().serializeToString(svg)], { type: 'image/svg+xml' }));
  await img.decode();
  URL.revokeObjectURL(img.src);
  const c = new OffscreenCanvas(640, 360);
  c.getContext('2d').drawImage(img, 0, 0, 640, 360);
  return new Uint8Array(await (await c.convertToBlob({ type: 'image/jpeg', quality: 0.9 })).arrayBuffer());
}

/** The parameter sets of a key picture (Annex B), as a console sends them: apart. */
function configOf(data) {
  const at = [];
  for (let i = 0; i + 3 < data.length; i++) if (data[i] === 0 && data[i + 1] === 0 && data[i + 2] === 1) at.push(i + 3);
  const out = [];
  at.forEach((from, i) => {
    const type = data[from] & 31;
    if (type !== 7 && type !== 8) return;
    let to = i + 1 < at.length ? at[i + 1] - 3 : data.length;
    while (to > from && data[to - 1] === 0) to--;
    out.push(0, 0, 0, 1, ...data.subarray(from, to));
  });
  return Uint8Array.from(out);
}

async function record() {
  const buffer = new ClipBuffer({ seconds: 60, maxBytes: 1 << 30 });
  buffer.setOn(true);
  buffer.addPeople(PEOPLE.map((p, slot) => ({ slot, name: p.name, self: slot === 0 })), 0);
  for (let slot = 0; slot < PEOPLE.length; slot++) {
    const p = PEOPLE[slot];
    buffer.addOwn(PIECE.Face, slot, new Uint8Array(await (await fetch(`/shot/data/people/${p.face}.jpg`)).arrayBuffer()), 0);
    const { style, skin } = await styleOf(p);
    buffer.addOwn(PIECE.Style, slot, utf8.encode(JSON.stringify(style)), 0);
    if (skin) buffer.addOwn(PIECE.Skin, slot, skin, 0);
  }

  const game = PSRPT.game(document.getElementById('game'));
  // Until the game knows it is on the page, and its parts are painted at their full size
  for (let i = 0; i < 30; i++) await real();
  game.party(4);
  game.ui(1);
  game.look(look(0)[0], look(0)[1]);
  for (let i = 0; i < 260; i++) {
    clock.step(1000 / FPS);
    if (i % 20 === 0) await real();
  }

  let configured = false;
  const encoder = new VideoEncoder({
    output: (chunk) => {
      const data = new Uint8Array(chunk.byteLength);
      chunk.copyTo(data);
      const ms = Math.round(chunk.timestamp / 1000);
      if (chunk.type === 'key' && !configured) {
        buffer.addConfig(0, configOf(data), ms);
        configured = true;
      }
      buffer.addVideo(0, chunk.type === 'key', data, ms);
    },
    error: (e) => { throw e; },
  });
  encoder.configure({ codec: 'avc1.64002a', width: 1920, height: 1080, bitrate: 24_000_000, framerate: FPS, latencyMode: 'realtime', avc: { format: 'annexb' } });
  const list = presses();
  let next = 0;
  let spoke = -1;
  for (let i = 0; i <= LENGTH * FPS / 1000; i++) {
    const ms = i * 1000 / FPS;
    while (next < list.length && list[next].ms <= ms) game.press(list[next++].who);
    const at = look(ms);
    game.look(at[0], at[1]);
    clock.step(1000 / FPS);
    if (game.canvas.width !== 1920) throw new Error(`the game is ${game.canvas.width} wide`);
    const frame = new VideoFrame(game.canvas, { timestamp: Math.round(ms * 1000) });
    encoder.encode(frame, { keyFrame: i % FPS === 0 });
    frame.close();
    PEOPLE.forEach((p, slot) => {
      const s = pads(slot, ms, list);
      buffer.addPad(slot, { ...s, buttons: s.down.reduce((bits, name) => bits | PAD_BITS[name], 0) }, ms);
    });
    const bits = talks(ms).reduce((b, slot) => b | 1 << slot, 0);
    if (bits !== spoke) buffer.addTalk(bits, ms);
    spoke = bits;
    if (i % (FPS / CAM_FPS) === 0) for (let slot = 0; slot < PEOPLE.length; slot++) buffer.addCam(slot, await cam(slot, ms), ms);
    while (encoder.encodeQueueSize > 4) await real();
  }
  await encoder.flush();
  encoder.close();
  emotes().forEach((e, n) => buffer.addEvent(PIECE.Emote, e.who, { pack: e.pack, index: e.index, id: n + 1 }, e.ms));
  entrances().forEach((e) => buffer.addEvent(PIECE.Entrance, e.who, { entrance: e.entrance, name: PEOPLE[e.who].name, seed: e.seed }, e.ms));
  clock.give();
  return buffer.take(GAME, MADE, LENGTH);
}

try {
  await bringPieces();
  const asked = new URLSearchParams(location.search);
  const wanted = asked.get('looks') || '';
  if (asked.has('keep')) clock.give();
  const clip = asked.has('keep') ? Clip.read(new Uint8Array(await (await fetch('/out/clip.ctclip')).arrayBuffer())) : await record();
  if (!asked.has('keep')) await put('clip.ctclip', new Blob(clip.write()));
  for (const name of wanted.split(',').filter(Boolean)) {
    const video = await makeVideo(clip, { fromMs: clip.startMs, toMs: clip.endMs, look: Object.assign(usualLook(), LOOKS[name]) }, () => {}, { stopped: false });
    await put(`${name}.mp4`, video);
  }
  document.title = 'done';
} catch (e) {
  console.error(e);
  document.title = `failed: ${e && e.stack || e}`;
}
