// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The long lists of premium pieces, fast as the catalogue grows, and their sounds only when asked: pictures fetched
// a few at a time, the latest asked first (web/js/inview.js Lanes); one preview sound at a time, never with the
// emote sounds off (web/js/hearing.js); the looks' entrances and emote packs taken once a file and their recorded
// motion found as it first plays (entrancemotion.js, emotemotion.js, the app's pieces.js), nameplates read once a
// change (nameplates.js addPlatesOf); the shop's catalogue looked up once (shopmodel.js); the app's lazy grids.
//
//   node --experimental-default-type=module --test test/web/premiumlists.test.mjs

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const web = path.join(root, 'web', 'js');
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');
const { Lanes, watch, whenNear } = await import(path.join(web, 'inview.js'));
const { Hearing, EMOTE_LEVEL, ENTRANCE_LEVEL } = await import(path.join(web, 'hearing.js'));
const E = await import(path.join(web, 'entrancemotion.js'));
const M = await import(path.join(web, 'emotemotion.js'));
const N = await import(path.join(web, 'nameplates.js'));
const S = await import(path.join(web, 'shopmodel.js'));

// ---------------------------------------------------------------- pictures a few at a time

test('pictures come a few at a time, the latest asked first, in the order asked within a moment', async () => {
  let now = 0;
  const lanes = new Lanes(2, () => now);
  const started = [];
  const gates = new Map();
  const job = (name) => () => {
    started.push(name);
    return new Promise((resolve) => gates.set(name, () => resolve(name)));
  };
  const done = [];
  const ask = (name) => lanes.run(job(name)).then((v) => done.push(v));
  // a moment: a list's cards top to bottom
  ask('a1');
  ask('a2');
  ask('a3');
  ask('a4');
  await Promise.resolve();
  await Promise.resolve();
  assert.deepEqual(started, ['a1', 'a2'], 'two lanes: the first two of the moment');
  // later, the list scrolled: these come before what still waits from before
  now = 1000;
  ask('b1');
  ask('b2');
  gates.get('a1')();
  await new Promise((r) => setTimeout(r, 0));
  assert.deepEqual(started, ['a1', 'a2', 'b1']);
  gates.get('a2')();
  await new Promise((r) => setTimeout(r, 0));
  assert.deepEqual(started, ['a1', 'a2', 'b1', 'b2']);
  gates.get('b1')();
  gates.get('b2')();
  await new Promise((r) => setTimeout(r, 0));
  assert.deepEqual(started.slice(4), ['a3', 'a4'], 'then the rest of the first moment, in its order');
  gates.get('a3')();
  gates.get('a4')();
  await new Promise((r) => setTimeout(r, 0));
  assert.deepEqual(done.sort(), ['a1', 'a2', 'a3', 'a4', 'b1', 'b2']);
});

test('without IntersectionObserver every card counts as seen at once', () => {
  const el = {};
  let seen = null;
  watch(el, (on) => { seen = on; });
  assert.equal(seen, true);
  let made = 0;
  whenNear(el, () => made++);
  assert.equal(made, 1);
});

// ---------------------------------------------------------------- one sound at a time, only when asked

function fakeAudio() {
  const made = [];
  const make = (url) => {
    const listeners = {};
    const a = {
      url, volume: 1, paused: true,
      addEventListener: (k, fn) => { listeners[k] = fn; },
      play() { this.paused = false; return Promise.resolve(); },
      pause() { this.paused = true; },
      end() { this.paused = true; if (listeners.ended) listeners.ended(); },
    };
    made.push(a);
    return a;
  };
  return { made, make };
}

test('a preview sound plays one at a time, at a session\'s level, and a polite one waits its turn', async () => {
  const { made, make } = fakeAudio();
  const h = new Hearing({ on: true }, make);
  const told = [];
  h.onChange((playing) => told.push(playing));
  const first = h.play('one.mp3', ENTRANCE_LEVEL);
  assert.equal(made.length, 1);
  assert.equal(made[0].volume, ENTRANCE_LEVEL);
  assert.ok(h.playing);
  // an emote over it, politely: not now
  assert.equal(await h.play('two.mp3', EMOTE_LEVEL, true), false);
  assert.equal(made.length, 1);
  // asked for plainly: the one before stops
  const second = h.play('three.mp3', EMOTE_LEVEL);
  assert.equal(await first, false, 'the first was stopped, not played to its end');
  assert.ok(made[0].paused && !made[1].paused);
  made[1].end();
  assert.equal(await second, true);
  assert.ok(!h.playing);
  assert.deepEqual(told, [true, false, true, false]);
  // stopped (its page closed)
  const third = h.play('four.mp3', EMOTE_LEVEL);
  h.stop();
  assert.equal(await third, false);
  assert.ok(made[2].paused && !h.playing);
});

test('with the emote sounds off nothing plays, whatever is asked', async () => {
  const { made, make } = fakeAudio();
  const h = new Hearing({ on: false }, make);
  assert.equal(await h.play('one.mp3', EMOTE_LEVEL), false);
  assert.equal(made.length, 0);
  assert.ok(!h.playing && !h.on);
});

test('the levels are a session\'s: emotes as EmoteSounds, entrances as EntranceLayer', () => {
  assert.match(read('web/js/emotes.js'), new RegExp(`a\\.volume = ${EMOTE_LEVEL};`));
  assert.match(read('web/js/entrances.js'), new RegExp(`this\\.volume = ${ENTRANCE_LEVEL};`));
  // and the desktop's previews as loud as its session's (LiveAlerts::OnEmote, playEntrance)
  const alerts = read('gui/src/livealerts.cpp');
  assert.match(alerts, /sounds->Preview\(\*pcm, 75,/);
  assert.match(alerts, /Play\(\*pcm, 75\)/);
});

// ---------------------------------------------------------------- recorded motion found as it plays

/** A recorded entrance: Pop in's frames through the recorder's encoding (as entrances.test.mjs makes one). */
function recorded(fps = 30, seeds = [4, 9]) {
  const accent = '#010203';
  const tables = { colours: new Map(), art: new Map(), texts: new Map() };
  const frames = Math.ceil(E.ENTRANCE_SECONDS * fps) + 1;
  const variants = seeds.map((seed) => {
    const out = [];
    for (let i = 0; i < frames; i++) out.push(...E.encodeTimelineFrame(E.entranceFrame('hello', i / fps, seed, '', accent), tables, [0.25 + i / frames]));
    return out;
  });
  const flat = (v) => Array(9).fill(v);
  return {
    fps, seeds, variants,
    colours: [...tables.colours.keys()].map((c) => (c === accent ? 'accent' : c)),
    art: [...tables.art.keys()], texts: [...tables.texts.keys()],
    letters: { start: 0.5, step: 0.1, dur: 0.4, curve: { samples: 8, o: [0, 125, 250, 375, 500, 625, 750, 875, 1000], dx: flat(0), dy: flat(-200), s: flat(1000), r: flat(0) },
      before: [0, 0, 0, 1000, 0], after: [1000, 0, 0, 1000, 0] },
  };
}

test('a listed entrance\'s recorded motion is found as it plays, the same frames as checked whole', () => {
  const tl = recorded();
  const one = { id: 'test-lazy', name: 'Test Lazy', version: 3, plate: { w: 5.7, h: 1.16 }, timeline: tl };
  try {
    E.setEntranceData([one]);
    const lazy = [];
    for (let k = 0; k <= 38; k++) for (const seed of [0, 1]) lazy.push(E.entranceFrame('test-lazy', k * 0.1, seed, 'Alex', '#8c52ff'));
    // the same, checked whole first (a file read on the page)
    const strict = E.entranceData(JSON.parse(JSON.stringify(Object.assign({}, one, { id: 'test-strict' }))));
    assert.ok(strict && strict.timeline.variants.every((v) => v.starts && v.starts.length === strict.timeline.frames));
    E.setEntranceData([JSON.parse(JSON.stringify(Object.assign({}, one, { id: 'test-strict' })))]);
    let i = 0;
    for (let k = 0; k <= 38; k++) for (const seed of [0, 1]) assert.deepEqual(E.entranceFrame('test-strict', k * 0.1, seed, 'Alex', '#8c52ff'), lazy[i++]);
  } finally {
    E.setEntranceData([]);
  }
});

test('a listed entrance whose recording is not one is never drawn, as a file read whole is refused', () => {
  const bad = recorded();
  bad.variants[0][3] = 9999;
  const json = { id: 'test-broken', name: 'Broken', plate: { w: 5.8, h: 1.2 }, timeline: bad };
  assert.equal(E.entranceData(json), null, 'read whole (the page\'s file, the tests): refused');
  try {
    E.setEntranceData([json]);
    // listed (its name and colour from the list), but the take with the bad frame plays nothing
    const f = E.entranceFrame('test-broken', 0, 0, 'Alex', '#8c52ff');
    assert.equal(f.group.o, 0);
    assert.equal(f.plate.o, 0);
    const other = E.entranceFrame('test-broken', 1, 1, 'Alex', '#8c52ff');
    assert.ok(other.group.o > 0, 'the other take is fine');
  } finally {
    E.setEntranceData([]);
  }
});

test('the app\'s entrances are read once a file: only what is new, what is no longer listed forgotten', () => {
  const asked = [];
  const json = (id) => {
    asked.push(id);
    return { id, name: id.toUpperCase(), style: 'drop', plate: { w: 5, h: 1.1 } };
  };
  try {
    E.syncEntranceData(['look-a@1', 'look-b@2'], json);
    assert.deepEqual(asked, ['look-a', 'look-b']);
    assert.ok(E.allEntrances().some((e) => e.id === 'look-a'));
    // a file came: only it is read
    E.syncEntranceData(['look-a@1', 'look-b@2', 'look-c@1'], json);
    assert.deepEqual(asked, ['look-a', 'look-b', 'look-c']);
    // a new version of one, and one gone
    E.syncEntranceData(['look-a@2', 'look-c@1'], json);
    assert.deepEqual(asked, ['look-a', 'look-b', 'look-c', 'look-a']);
    assert.ok(!E.allEntrances().some((e) => e.id === 'look-b'));
    // nothing new: nothing read
    E.syncEntranceData(['look-a@2', 'look-c@1'], json);
    assert.equal(asked.length, 4);
  } finally {
    E.syncEntranceData([], json);
    E.setEntranceData([]);
  }
});

/** A made-up pack as its file's JSON (as emotes.test.mjs makes one): each emote by a little recorded track. */
function dataPack(id, over = {}) {
  const frame = (x, o, bits) => [x, 0, 1000, 1000, 0, o, bits.length, ...bits.flat()];
  const take = (dx) => [frame(0, 1000, [[0, 100 + dx, -200, 300, 0, 900, 0]]), frame(500, 1000, []), frame(1000, 0, [])].flat();
  return Object.assign({
    id, name: id.toUpperCase(),
    emotes: ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'].map((e) => ({
      id: e, name: `Emote ${e}`, color: '#336699', track: { fps: 20, kinds: ['spark'], colours: ['#ffcc00'], variants: [take(0), take(50)] },
    })),
  }, over);
}

test('the app\'s emote packs are read once a file; a listed pack\'s recorded motion is found as it plays', () => {
  const asked = [];
  const json = (id) => {
    asked.push(id);
    return dataPack(id);
  };
  try {
    M.syncPackData(['pack-a@1'], json);
    M.syncPackData(['pack-a@1', 'pack-b@1'], json);
    assert.deepEqual(asked, ['pack-a', 'pack-b']);
    assert.equal(M.emoteFrame('pack-b', 'a', 0.05, 0).x, 0.5);
    // a recording that is not one: listed, and the emote shows nothing
    const bad = dataPack('pack-bad');
    bad.emotes[0].track.variants[0][6] = 99;
    assert.equal(M.packData(bad), null, 'read whole (the page\'s file): refused');
    M.syncPackData(['pack-a@1', 'pack-bad@1'], () => bad);
    assert.ok(M.packOf('pack-bad'));
    assert.equal(M.emoteFrame('pack-bad', 'a', 0, 0).o, 0);
    assert.equal(M.emoteFrame('pack-bad', 'a', 0, 1).o, 1, 'its other take plays');
    assert.ok(!M.packOf('pack-b'), 'no longer listed: forgotten');
  } finally {
    M.syncPackData([], json);
    M.setPackData([]);
  }
});

test('the app reads its lists of entrances, packs and nameplates once a change, not for every binding', () => {
  const pieces = read('gui/src/qml/controls/pieces.js');
  assert.match(pieces, /syncPackData\(emotes\.dataKeys\(\)/);
  assert.match(pieces, /syncEntranceData\(source\.dataKeys\(\)/);
  assert.match(read('gui/src/qml/qml.qrc'), /<file>controls\/pieces\.js<\/file>/);
  for (const f of ['Shop.qml', 'LookShowcase.qml', 'GiftPicture.qml', 'EmoteWheel.qml', 'StreamHud.qml', 'WeeklyLookNotice.qml', 'LookSetStage.qml',
    'settings/StylePage.qml', 'controls/EmotePicker.qml']) {
    const qml = read(`gui/src/qml/${f}`);
    assert.ok(!/setPackData\(|setEntranceData\(/.test(qml), `${f} reads through pieces.js`);
  }
  for (const f of ['controls/Nameplate.qml', 'controls/NameText.qml', 'GiftPicture.qml', 'GameNightCard.qml', 'settings/StylePage.qml']) {
    const qml = read(`gui/src/qml/${f}`);
    assert.ok(!/Plates\.addPlates\(/.test(qml) && /addPlatesOf\(/.test(qml), `${f} reads the nameplates once a change`);
  }
  assert.match(read('gui/include/liveskins.h'), /Q_PROPERTY\(int platesRevision/);
  assert.match(read('gui/include/liveemotes.h'), /Q_INVOKABLE QStringList dataKeys\(\) const;/);
  assert.match(read('gui/include/liveentrances.h'), /Q_INVOKABLE QString dataJson\(const QString &entrance\) const;/);
});

test('nameplates are read again only when their revision changes', () => {
  let reads = 0;
  const list = () => {
    reads++;
    return [{ id: 'rev-test', name: 'Rev', ring: ['#112233', '#445566'], text: ['#778899', '#aabbcc'], glow: 'rgba(1, 2, 3, 0.5)' }];
  };
  assert.equal(N.addPlatesOf(41, list), 1);
  assert.equal(N.addPlatesOf(41, list), 0);
  assert.equal(N.addPlatesOf(41, list), 0);
  assert.equal(reads, 1);
  assert.equal(N.addPlatesOf(42, list), 1);
  assert.equal(reads, 2);
  assert.ok(N.nameplateOf('rev-test'));
});

// ---------------------------------------------------------------- the shop's catalogue looked up once

test('a look\'s page is the same looked up once, and a new catalogue is looked up anew', () => {
  const items = [
    { what: 'set:x', name: 'X set' }, { what: 'look:x', name: 'X' }, { what: 'lookskin:x', name: 'X skin', skin: 's' },
    { what: 'plate:p', name: 'P', option: 'Nameplate', look: 'x' }, { what: 'emotes:e', name: 'E', option: 'Emote pack', look: 'x' },
    { what: 'look:x', name: 'X again' }, { what: 'skin:s', name: 'S' },
  ];
  const naive = (list, look) => S.OPTION_ORDER.map((k) => list.find((it) => it.what.split(':')[0] === k
    && ((['set', 'look', 'lookskin'].includes(k) ? it.what.split(':')[1] : it.option ? it.look || '' : '') === look))).filter(Boolean);
  assert.deepEqual(S.lookPage(items, 'x'), naive(items, 'x'));
  assert.equal(S.lookPage(items, 'x').find((i) => i.what === 'look:x').name, 'X', 'the first of a kind, as listed');
  const more = items.concat([{ what: 'entrance:n', name: 'N', option: 'Entrance', look: 'x' }]);
  assert.deepEqual(S.lookPage(more, 'x').map((i) => i.what), naive(more, 'x').map((i) => i.what));
  assert.equal(S.lookPage(more, 'x').length, 6);
});

test('the shop model is the app\'s word for word, and still no spread or ?. there', () => {
  const page = read('web/js/shopmodel.js');
  assert.equal(read('gui/src/qml/controls/shopmodel.mjs'), page);
  const code = page.split('\n').filter((l) => !/^\s*(\/\/|\*|\/\*)/.test(l)).join('\n');
  assert.ok(!/\.\.\.[A-Za-z_({[]/.test(code) && !/\?\./.test(code) && !/\?\?/.test(code));
});

// ---------------------------------------------------------------- the app's long grids

test('the app\'s long grids are made as they come on the screen, with a quiet placeholder meanwhile', () => {
  const qmldir = read('gui/src/qml/controls/qmldir');
  assert.match(qmldir, /^LazyGrid 1\.0 LazyGrid\.qml$/m);
  assert.match(qmldir, /^Shimmer 1\.0 Shimmer\.qml$/m);
  const qrc = read('gui/src/qml/qml.qrc');
  assert.ok(qrc.includes('<file>controls/LazyGrid.qml</file>') && qrc.includes('<file>controls/Shimmer.qml</file>'));
  assert.match(read('gui/src/qml/Shop.qml'), /C\.LazyGrid \{\s*id: shelfGrid/);
  const style = read('gui/src/qml/settings/StylePage.qml');
  assert.equal((style.match(/C\.LazyGrid \{/g) || []).length, 3, 'nameplates, entrances and packs');
  assert.ok(!/opacity: 0\.35\s*\}\s*Image/.test(style), 'no box in the entrance\'s colour while its banner comes');
  assert.match(read('gui/src/qml/settings/SkinsPage.qml'), /C\.LazyGrid \{/);
  // nothing moves off the screen
  const pic = read('gui/src/qml/GiftPicture.qml');
  assert.ok((pic.match(/pic\.seen/g) || []).length >= 3);
  assert.match(read('gui/src/qml/controls/Nameplate.qml'), /renderStrategy: Canvas\.Threaded/);
});

// ---------------------------------------------------------------- a card moves only while pointed at (1.3.5)

test('a shop card moves only while seen and pointed at or focused, never a whole row by itself', async () => {
  const { whileSeenAndHeld } = await import(path.join(web, 'inview.js'));
  // A card with its listeners, and no IntersectionObserver: seen at once (as the test above)
  const listeners = {};
  let hovered = false;
  const card = {
    addEventListener: (k, fn) => { listeners[k] = fn; },
    removeEventListener: (k) => { delete listeners[k]; },
    matches: (q) => q === ':hover' && hovered,
    contains: () => false,
  };
  const picture = { closest: (sel) => (sel === '.shop-card' ? card : null) };
  const log = [];
  const off = whileSeenAndHeld(picture, () => log.push('start'), () => log.push('stop'));
  assert.deepEqual(log, [], 'seen, but nobody points at it: still');
  hovered = true;
  listeners.pointerenter();
  assert.deepEqual(log, ['start'], 'pointed at: it moves');
  hovered = false;
  listeners.pointerleave();
  assert.deepEqual(log, ['start', 'stop'], 'left: still again');
  listeners.focusin();
  assert.deepEqual(log, ['start', 'stop', 'start'], 'focused by the keyboard: it moves');
  listeners.focusout({ type: 'focusout', relatedTarget: null });
  assert.deepEqual(log, ['start', 'stop', 'start', 'stop']);
  listeners.pointerenter();
  off();
  assert.deepEqual(log.slice(-2), ['start', 'stop'], 'stopped when unwatched');
  assert.equal(Object.keys(listeners).length, 0, 'its listeners gone');
});
