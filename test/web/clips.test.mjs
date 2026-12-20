// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips on the page (web/js/clip/clips.js): what a session puts into one, when one is kept, how many, and what
// everybody is told; the controller's way to one; the look as it is remembered; the line in the settings.

import assert from 'node:assert/strict';
import test from 'node:test';

globalThis.document ??= { querySelectorAll: () => [], querySelector: () => null };
// Node's own (22.2) sometimes keeps the process open after it was read: a plain one for the tests
globalThis.Blob = class {
  constructor(parts) {
    this.data = Buffer.concat(parts.map((p) => Buffer.from(p.buffer, p.byteOffset, p.byteLength)));
  }

  async arrayBuffer() {
    return this.data.buffer.slice(this.data.byteOffset, this.data.byteOffset + this.data.length);
  }
};
const { Clips, KEPT } = await import('../../web/js/clip/clips.js');
const { othersOf, videoName } = await import('../../web/js/clip/dialog.js');
const { PIECE, readJson, readPad } = await import('../../web/js/clip/core.js');
const { EmoteCombo } = await import('../../web/js/controllers.js');
const { clipsLine } = await import('../../web/js/generaldialog.js');
const P = await import('../../web/js/proto.js');

const CONFIG = Uint8Array.of(0, 0, 0, 1, 0x67, 1, 2, 3, 0, 0, 0, 1, 0x68, 1);
// Little sound: with megabytes of it Node 22.2 now and then never ended (its garbage collector at the process's end)
const SOUND = [new Float32Array(48).fill(0.1), new Float32Array(48).fill(0.1)];
const settle = () => new Promise((resolve) => setTimeout(resolve, 5));

async function page({ wanted = true, cannot = '' } = {}) {
  const heard = { told: [], saved: [], failed: [], changes: 0 };
  const state = { wanted, now: 1000 };
  const clips = new Clips({
    wanted: () => state.wanted, game: () => 'Helldivers 2', tell: (s) => heard.told.push(s), onSaved: (c) => heard.saved.push(c),
    onFailed: (why) => heard.failed.push(why), onChange: () => { heard.changes++; }, cannot: async () => cannot, thumb: async () => 'data:thumb',
  });
  clips.now = () => state.now;
  await settle();
  const play = (seconds) => {
    clips.videoConfig(CONFIG);
    for (let i = 0; i < seconds * 10; i++) {
      clips.video({ key: i % 20 === 0, data: new Uint8Array(40).fill(i) });
      clips.sound(0, SOUND);
      state.now += 100;
    }
  };
  return { clips, heard, state, play };
}

test('a clip is the last seconds of a session, with who was there, and everybody is told', async () => {
  const { clips, heard, play } = await page();
  assert.equal(clips.save(), 0, 'nothing plays: nothing happens');
  clips.begin();
  assert.ok(clips.on);
  assert.equal(clips.save(), 0);
  assert.deepEqual(heard.failed, ['There is nothing to keep yet. Try again in a moment.']);
  const face = Uint8Array.of(1, 2, 3);
  clips.players([{ slot: 0, name: 'Nova', noStreams: true }, { slot: 1, name: 'Leo', you: true, noStreams: true }, { slot: 2, name: 'Mia', plate: 'sakura' }], (slot) => (slot === 2 ? face : null),
    (p) => (p.slot === 2 ? { shape: 'ds', colour: 'PS5 (black)', own: '', skin: Uint8Array.of(5, 6) } : { shape: '', colour: '', own: '', skin: null }));
  play(6);
  clips.cam(2, Uint8Array.of(0xff, 0xd8));
  clips.talking(new Set([1, 2]));
  clips.talking(new Set([1, 2]));
  const held = { slot: 2, buttons: 1, l2: 0, r2: 255, lx: 32767, ly: -32768, rx: 0, ry: 0 };
  clips.presses([{ slot: 1, buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 }, held]);
  clips.presses([held]);
  clips.emote({ slot: 2, pack: 'free', index: 3, id: 7 });
  clips.entrance(2, 'hello', 'Mia', 4);
  assert.equal(clips.save(), 6);
  assert.deepEqual(heard.told, [6]);
  assert.equal(heard.saved.length, 1);
  await settle();
  assert.equal(clips.kept()[0].thumb, 'data:thumb');
  const clip = await clips.load(clips.kept()[0].id);
  assert.equal(clip.game, 'Helldivers 2');
  // Oneself first; who asked to be left out of streams is marked; of oneself one decides oneself
  assert.deepEqual(clip.people(), [{ slot: 1, self: true, leftOut: false, name: 'Leo' }, { slot: 0, self: false, leftOut: true, name: 'Nova' }, { slot: 2, self: false, leftOut: false, name: 'Mia' }]);
  assert.equal(othersOf(clip), 'Mia');
  assert.equal(clip.pieces.filter((p) => p.kind === 6).length, 1, 'who talks is told once');
  assert.deepEqual([...clip.pieces.find((p) => p.kind === 7).data], [1, 2, 3]);
  const of = (kind) => clip.pieces.filter((p) => p.kind === kind);
  assert.deepEqual(of(PIECE.Pad).map((p) => [p.track, ...readPad(p.data)]), [[2, 1, 0, 255, 127, -127, 0, 0]], 'what is held is told once, a controller at rest not at all');
  assert.deepEqual(of(PIECE.Emote).map((p) => readJson(p.data)), [{ pack: 'free', index: 3, id: 7 }]);
  assert.deepEqual(of(PIECE.Entrance).map((p) => [p.track, readJson(p.data).entrance]), [[2, 'hello']]);
  assert.deepEqual(of(PIECE.Style).map((p) => [p.track, readJson(p.data)]), [[0, { shape: '', colour: '', own: '', plate: '' }], [1, { shape: '', colour: '', own: '', plate: '' }],
    [2, { shape: 'ds', colour: 'PS5 (black)', own: '', plate: 'sakura' }]]);
  assert.deepEqual(of(PIECE.Skin).map((p) => [p.track, ...p.data]), [[2, 5, 6]]);
});

test('pressed twice it is one clip, and a page keeps only a few', async () => {
  const { clips, heard, state, play } = await page();
  clips.begin();
  play(3);
  assert.equal(clips.save(), 3);
  assert.equal(clips.save(), 0);
  assert.deepEqual(heard.failed, []);
  for (let i = 0; i < KEPT + 2; i++) {
    await settle();
    play(3);
    assert.ok(clips.save() > 0);
  }
  await settle();
  assert.equal(clips.kept().length, KEPT);
  assert.equal(heard.saved.length, KEPT + 3);
  state.now += 1;
});

test('after the session the clips nobody has opened are said once more; a new one begins empty', async () => {
  const { clips, play } = await page();
  clips.begin();
  play(3);
  clips.save();
  await settle();
  const id = clips.kept()[0].id;
  assert.deepEqual(clips.end().map((c) => c.id), [id]);
  assert.equal(clips.on, false);
  clips.begin();
  play(3);
  clips.save();
  await settle();
  clips.seen();
  assert.deepEqual(clips.end(), []);
  clips.begin();
  assert.equal(clips.save(), 0, 'the seconds of the session before are not in it');
  clips.remove(id);
  assert.ok(!clips.kept().some((c) => c.id === id));
});

test('switched off, or where the browser cannot make videos, nothing is kept in memory', async () => {
  const off = await page({ wanted: false });
  off.clips.begin();
  off.play(3);
  assert.equal(off.clips.buffer.bytes(), 0);
  assert.equal(off.clips.save(), 0);
  assert.deepEqual(off.heard.failed, ['Clips are switched off under General.']);
  // Switched on while one plays: from the next whole picture on
  off.state.wanted = true;
  off.clips.sync();
  off.play(3);
  assert.equal(off.clips.save(), 3);
  const cannot = await page({ cannot: 'This browser cannot make videos.' });
  cannot.clips.begin();
  cannot.play(3);
  assert.equal(cannot.clips.on, false);
  assert.equal(cannot.clips.buffer.bytes(), 0);
  assert.equal(cannot.clips.save(), 0);
  assert.deepEqual(cannot.heard.failed, ['This browser cannot make videos.']);
});

test('the packets are coplay\'s: WriteClipUp and ReadClipNews', () => {
  assert.equal(P.PT.ClipUp, 0x39);
  assert.equal(P.PT.Clip, 0x3a);
  assert.deepEqual([...P.clipUpFrame(0x1234, 30)], [0x39, 0x12, 0x34, 30]);
  assert.deepEqual(P.readClipNews(Uint8Array.of(2, 0x12, 0x34, 30)), { slot: 2, id: 0x1234, seconds: 30 });
  assert.equal(P.readClipNews(Uint8Array.of(2, 0x12)), null);
});

test('Create held and the right stick pressed keep one: no emote, no wheel, and the game gets neither', () => {
  const combo = new EmoteCombo();
  let clips = 0;
  let emotes = 0;
  combo.clip = () => { clips++; };
  combo.send = () => { emotes++; return true; };
  const press = (buttons, now) => {
    const pad = { ...P.emptyPad(), buttons };
    combo.apply(pad, now);
    return pad.buttons;
  };
  assert.equal(press(P.BTN.Share, 0), 0);
  assert.equal(press(P.BTN.Share | P.BTN.R3, 50), 0);
  assert.equal(press(P.BTN.Share | P.BTN.R3, 60), 0);
  assert.equal(clips, 1);
  assert.equal(combo.wheel(70).shown, false);
  assert.equal(press(0, 100), 0, 'and Create is not a tap for the game either');
  assert.equal(press(P.BTN.R3, 200), P.BTN.R3, 'without Create it is the game\'s');
  assert.equal(clips, 1);
  assert.equal(emotes, 0);
});

test('a video is named after its game, its day and its format', () => {
  const when = new Date(2026, 11, 19, 21, 5);
  assert.equal(videoName({ game: 'Ratchet & Clank: Rift Apart', madeMs: 0 }, 0, when), 'Ratchet & Clank Rift Apart 2026-12-19 21.05.mp4');
  assert.equal(videoName({ game: '', madeMs: 0 }, 1, when), 'Clip 2026-12-19 21.05 upright.mp4');
});

test('the settings say how, and where a clip stays', () => {
  assert.match(clipsLine(false), /Alt\+K/);
  assert.match(clipsLine(true), /⌥K/);
  assert.match(clipsLine(false), /Nothing leaves this device/);
});
