// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Entrances (docs/entrances.md): their motion is the same in the app and on the page
// (web/js/entrancemotion.js and its QML copy), every frame of every entrance is drawable, the free one's
// drawing and sound are the apps' own and a premium one's only in its signed file (web/js/entrancefiles.js,
// coplay/emotepack.h "PSEN"), which is never an emote pack's nor a skin's.
//
//   node --experimental-default-type=module --test test/web/entrances.test.mjs

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const web = path.join(root, 'web', 'js');
const M = await import(path.join(web, 'entrancemotion.js'));
const F = await import(path.join(web, 'entrancefiles.js'));
const { qmlCopy } = await import(path.join(root, 'scripts', 'emotes', 'copy-motion.mjs'));
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');

const KINDS = new Set(['glow', 'shaft', 'streak', 'ring', 'line', 'confetti', 'dot', 'glint', 'bulb', 'pix', 'heart']);
const LISTS = ['back', 'front', 'gback', 'gmid', 'gfront'];

/**
 * A made-up entrance recorded as a timeline (docs/entrances.md): Pop in's own frames, as its code draws them, through
 * the recorder's encoding (the player's colour as "accent"), and a letters' program.
 * @param {object} letters the program; a plain one when not given
 */
function recorded(letters, fps = 30, seeds = [4, 9]) {
  const accent = '#010203';
  const tables = { colours: new Map(), art: new Map(), texts: new Map() };
  const frames = Math.ceil(M.ENTRANCE_SECONDS * fps) + 1;
  const variants = seeds.map((seed) => {
    const out = [];
    for (let i = 0; i < frames; i++) out.push(...M.encodeTimelineFrame(M.entranceFrame('hello', i / fps, seed, '', accent), tables, [0.25 + i / frames]));
    return out;
  });
  const flat = (v) => Array(9).fill(v);
  return {
    fps, seeds, variants,
    colours: [...tables.colours.keys()].map((c) => (c === accent ? 'accent' : c)),
    art: [...tables.art.keys()], texts: [...tables.texts.keys()],
    letters: letters || { start: 0.5, step: 0.1, dur: 0.4, curve: { samples: 8, o: [0, 125, 250, 375, 500, 625, 750, 875, 1000], dx: flat(0), dy: flat(-200), s: flat(1000), r: flat(0) },
      before: [0, 0, 0, 1000, 0], after: [1000, 0, 0, 1000, 0] },
  };
}

test('the app moves its entrances with the page\'s own functions', () => {
  assert.equal(read('gui/src/qml/controls/entrancemotion.js'), qmlCopy(read('web/js/entrancemotion.js'), 'entrancemotion.js'));
  const qrc = read('gui/src/qml/qml.qrc');
  assert.ok(qrc.includes('<file>controls/EntranceView.qml</file>') && qrc.includes('<file>controls/entrancemotion.js</file>'));
  assert.match(read('gui/src/qml/controls/qmldir'), /^EntranceView 1\.0 EntranceView\.qml$/m);
});

/** A canvas that only notes what is drawn on it, and how: enough for drawEntrance(). */
function notedCanvas() {
  const ink = { globalAlpha: 1, shadowColor: 'transparent', shadowBlur: 0, shadowOffsetX: 0, shadowOffsetY: 0, font: '', fillStyle: '' };
  const kept = [];
  const plain = () => {};
  const gradient = () => ({ addColorStop: plain });
  const canvas = { width: 1, height: 1, drawn: [], rects: [] };
  const ctx = new Proxy(Object.assign(ink, {
    save() { kept.push(Object.assign({}, ink)); },
    restore() { Object.assign(ink, kept.pop()); },
    drawImage(what, x, y) { canvas.drawn.push({ what, x, y, blur: ink.shadowBlur, off: ink.shadowOffsetX, colour: ink.shadowColor }); },
    rect(x, y, w, h) { canvas.rects.push([x, y, w, h]); },
    measureText: (t) => ({ width: 10 * t.length }),
    createLinearGradient: gradient, createRadialGradient: gradient,
  }), { get: (o, k) => (k in o ? o[k] : plain) });
  canvas.getContext = () => ctx;
  return canvas;
}

test('the name\'s glow stays with the name, however its banner tilts or grows', async () => {
  const D = await import(path.join(web, 'entrancedraw.js'));
  global.Path2D = global.Path2D || class {};
  D.setCanvasMaker(notedCanvas);
  const picture = notedCanvas();
  const f = M.entranceFrame('hello', 1.6, 4, 'Mika', '#8c52ff');
  f.group.r = 3;
  f.group.s = 0.8;
  f.title.glow = { c: '#9d8bff', o: 0.5, r: 0.16 };
  D.drawEntrance(picture.getContext(), f, { w: 1280, h: 720, u: 50, name: 'Mika', art: () => null, picture: null });
  // a shadow's offset knows no transform: on the picture itself nothing is drawn far off to be brought back by one
  assert.deepEqual(picture.drawn.filter((d) => d.off || Math.abs(d.x) > 5000), []);
  // the glow is a layer of its own, made far off and brought back in there, and laid where the letters are
  const halo = picture.drawn.find((d) => d.what.drawn && d.what.drawn.some((x) => x.off === 10000));
  assert.ok(halo, 'the glow is drawn');
  assert.ok(halo.what.drawn.every((d) => d.x === -10000 && d.off === 10000 && d.blur === 8 && d.colour === '#9d8bff'));
  const letters = picture.drawn[picture.drawn.length - 1];
  assert.deepEqual([halo.x, halo.y], [letters.x, letters.y]);
});

test('a banner shown whole has room for its shadow at both ends', async () => {
  const D = await import(path.join(web, 'entrancedraw.js'));
  D.setCanvasMaker(notedCanvas);
  for (const from of ['left', 'center']) {
    const f = M.entranceFrame('hello', 1.6, 4, 'Mika', '#8c52ff');
    const half = f.plate.w * 50 / 2;
    const ends = (reveal) => {
      const picture = notedCanvas();
      Object.assign(f.plate, { from, reveal });
      D.drawEntrance(picture.getContext(), f, { w: 1280, h: 720, u: 50, name: 'Mika', art: (a) => (a ? notedCanvas() : null), picture: null });
      const [x, , w] = picture.rects.find((r) => r[3] > f.plate.h * 50);
      return [x, x + w];
    };
    const [left, right] = ends(1);
    assert.ok(left < -half - 20 && right > half + 20, `${from}: from ${left} to ${right}, half of it is ${half}`);
    // while it is being shown, nothing past the edge it is shown to
    assert.ok(ends(0.5)[1] <= half / 2 + 0.01 && ends(0.5)[1] <= (from === 'center' ? half / 2 : 0) + 0.01);
  }
});

test('the apps know Pop in only; every other entrance comes as data, Kindred and what its file calls earned never sold', () => {
  assert.deepEqual(M.ENTRANCES.map((e) => e.id), ['hello']);
  assert.ok(M.entranceEarned('kindred') && !M.entranceEarned('royal') && !M.entranceEarned('nope'));
  M.setEntranceData([{ id: 'test-earned', name: 'Test Earned', earned: true, plate: { w: 5.8, h: 1.2 }, timeline: recorded() }]);
  assert.ok(M.entranceEarned('test-earned'));
  M.setEntranceData([]);
  assert.ok(!M.entranceEarned('test-earned'));
  assert.equal(M.entranceOf('nope').id, 'hello');
  for (const e of M.ENTRANCES) {
    assert.match(e.id, /^[a-z0-9-]{1,32}$/);
    assert.match(e.color, /^#[0-9a-f]{6}$/);
    assert.ok(e.plate.w > 4 && e.plate.h > 0.9, e.id);
  }
});

test('every frame of every entrance can be drawn, the same each time, and nothing before or after', () => {
  for (const e of M.ENTRANCES) {
    const art = new Set();
    for (let t = 0; t <= M.ENTRANCE_SECONDS; t += 1 / 30) {
      const f = M.entranceFrame(e.id, t, 7, 'Mia', '#ff5fa2');
      assert.doesNotMatch(JSON.stringify(f), /NaN|Infinity/, `${e.id} at ${t.toFixed(2)}`);
      assert.equal(f.title.letters.length, 3);
      for (const list of LISTS) {
        for (const p of f[list]) {
          if (p.a) art.add(p.a);
          else assert.ok(KINDS.has(p.k), `${e.id}: a piece of kind ${p.k}`);
        }
      }
      art.add(f.plate.a);
      for (const g of f.plate.ghosts) art.add(g.a);
    }
    assert.deepEqual(M.entranceFrame(e.id, 1.234, 5, 'Leo', '#34d399'), M.entranceFrame(e.id, 1.234, 5, 'Leo', '#34d399'));
    for (const t of [-0.1, M.ENTRANCE_SECONDS + 0.1]) {
      const f = M.entranceFrame(e.id, t, 1, 'Leo', '#34d399');
      assert.equal(f.group.o + f.plate.o + f.avatar.o + f.title.o, 0);
    }
    // The free one draws only what the apps ship; a premium one only what its maker draws
    if (e.id === 'hello') {
      for (const a of art) assert.ok(fs.existsSync(path.join(root, 'web', 'img', 'entrances', 'hello', a + '.svg')), a);
    }
  }
});

test('names of any length and script: letters by code point, the pixel font where it can', () => {
  M.setEntranceData([
    { id: 'test-typed', name: 'Test Typed', plate: { w: 5.8, h: 1.2 }, timeline: recorded({ start: 0.5, step: 0.07, typed: true, pixel: true }) },
  ]);
  const f = M.entranceFrame('test-typed', 1.5, 1, 'Zoë 🎮', '#5ff0ff');
  assert.equal(f.title.letters.length, Array.from('Zoë 🎮').length);
  assert.equal(M.entranceFrame('test-typed', 1.5, 1, 'Leo 2', '#fff').title.font, 'pixel');
  assert.equal(M.entranceFrame('test-typed', 1.5, 1, 'Zoë', '#fff').title.font, 'sans');
  M.setEntranceData([]);
  assert.ok(M.pixelReady('ABC xyz 019 -.!?') && !M.pixelReady('ü'));
  const p = M.pixelText('AB');
  assert.equal(p.w, 11);
  assert.ok(p.letters[0].cells.length > 10 && p.letters[1].x === 6);
  assert.equal(M.entranceFrame('hello', 1, 1, '', '#fff').title.letters.length, 0);
});

test('the free entrance\'s drawing and sound are the apps\' own; a premium one\'s are in its signed file only', () => {
  assert.ok(fs.existsSync(path.join(root, 'web', 'img', 'entrances', 'hello', 'plate.svg')));
  assert.ok(fs.statSync(path.join(root, 'web', 'sounds', 'entrances', 'hello.mp3')).size > 20000);
  assert.deepEqual(fs.readdirSync(path.join(root, 'web', 'img', 'entrances')), ['hello']);
  assert.deepEqual(fs.readdirSync(path.join(root, 'web', 'sounds', 'entrances')), ['hello.mp3']);
  assert.doesNotMatch(read('web/img/entrances/hello/plate.svg'), /<filter|<mask|<text|<style|clip-path/);
  assert.equal(F.entranceArtUrl('hello', 'plate'), 'img/entrances/hello/plate.svg');
  assert.equal(F.entranceSound('hello'), 'sounds/entrances/hello.mp3');
  assert.ok(F.entranceReady('hello') && !F.entranceReady('royal'));
});

// ---------------------------------------------------------------- the signed files

const keys = crypto.generateKeyPairSync('ed25519');
const pub = keys.publicKey.export({ format: 'jwk' }).x;
const other = crypto.generateKeyPairSync('ed25519');
const SVG = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 560 120"><rect width="560" height="120" rx="20" fill="#3a1640"/></svg>';

function entranceJson(over = {}) {
  return { format: 1, id: 'royal', name: 'Royal', version: 2, licence: 'test', art: { plate: SVG, crown: SVG }, sound: Buffer.from('ID3 not really').toString('base64'), ...over };
}

function file(json, magic = 'PSEN', key = keys.privateKey) {
  const body = Buffer.from(JSON.stringify(json), 'utf8');
  const len = Buffer.alloc(4);
  len.writeUInt32BE(body.length);
  const packed = Buffer.concat([len, zlib.deflateSync(body)]);
  const head = Buffer.concat([Buffer.from(magic, 'latin1'), Buffer.from([1])]);
  const sig = crypto.sign(null, Buffer.concat([head, packed]), key);
  return new Uint8Array(Buffer.concat([head, sig, packed]));
}

test('an entrance the project signed is read with its drawings and sound', async () => {
  const r = await F.readEntranceFile(file(entranceJson()), pub);
  assert.equal(r.error, undefined);
  assert.equal(r.entrance.id, 'royal');
  assert.deepEqual(Object.keys(r.entrance.art), ['plate', 'crown']);
});

test('never an entrance signed by anybody else, changed since, an emote pack or a skin', async () => {
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSEN', other.privateKey), pub)).error, /not made by the project/);
  const changed = file(entranceJson());
  changed[changed.length - 1] ^= 1;
  assert.ok((await F.readEntranceFile(changed, pub)).error);
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSEM'), pub)).error, /not an entrance/);
  assert.match((await F.readEntranceFile(file(entranceJson(), 'PSKN'), pub)).error, /not an entrance/);
  assert.ok((await F.readEntranceFile(file(entranceJson()), '')).error);
  assert.ok((await F.readEntranceFile(new Uint8Array(30), pub)).error);
});

test('a signed entrance with a drawing the apps do not draw, no plate or the free one\'s id is refused', async () => {
  for (const svg of ['<svg><script>alert(1)</script></svg>', '<svg onload="x()"/>', '<svg><image href="https://x/y.png"/></svg>',
    '<svg><text>hi</text></svg>', 'not an svg', '<svg><g clip-path="url(#c)"/></svg>']) {
    assert.match((await F.readEntranceFile(file(entranceJson({ art: { plate: svg } })), pub)).error, /damaged/, svg);
  }
  assert.match((await F.readEntranceFile(file(entranceJson({ art: { crown: SVG } })), pub)).error, /damaged/);
  assert.match((await F.readEntranceFile(file(entranceJson({ art: { plate: SVG, 'Bad Name': SVG } })), pub)).error, /damaged/);
  assert.match((await F.readEntranceFile(file(entranceJson({ id: 'hello' })), pub)).error, /not an entrance/);
  assert.match((await F.readEntranceFile(file(entranceJson({ sound: 3 })), pub)).error, /damaged/);
  // Checked natively (the phone apps): read without the signature, still checked as an entrance
  assert.equal((await F.readEntranceBody(file(entranceJson(), 'PSEN', other.privateKey))).entrance.id, 'royal');
});

test('an entrance\'s drawings and sound once it is here; those waiting are told', async () => {
  globalThis.URL.createObjectURL ??= () => 'blob:x';
  const told = [];
  const off = F.onEntrances((id) => told.push(id));
  assert.equal(F.entranceArtUrl('royal', 'plate'), '');
  F.addEntrance((await F.readEntranceFile(file(entranceJson()), pub)).entrance);
  off();
  assert.deepEqual(told, ['royal']);
  assert.ok(F.entranceReady('royal'));
  assert.ok(F.entranceArtUrl('royal', 'crown').startsWith('blob:'));
  assert.equal(F.entranceArtUrl('royal', 'nope'), '');
  assert.ok(F.entranceSound('royal').startsWith('blob:'));
});

// ---------------------------------------------------------------- who arrives (web/js/hud.js)

const { Hud } = await import(path.join(web, 'hud.js'));

/** The part of a Hud that notice() uses: players, who was there, its settings, notes and entrances. */
function display(cfg) {
  const h = Object.create(Hud.prototype);
  h.players = [];
  h.shared = false;
  h.known = null;
  h.knownReady = false;
  Object.defineProperty(h, 'cfg', { value: cfg, writable: true });
  h.notes = [];
  h.toast = (text) => h.notes.push(text);
  h.plays = [];
  h.entrances = { play: (who) => h.plays.push(who) };
  h.see = (players) => {
    h.players = players;
    h.shared = players.length > 0;
    h.notice();
  };
  return h;
}

const ALEX = { slot: 0, name: 'Alex', avatarUrl: 'a.jpg' };
const MIA = { slot: 1, name: 'Mia', avatarUrl: 'm.jpg', entrance: 'royal' };
const LEO = { slot: 2, name: 'Leo' };

test('who comes in after us arrives in their entrance, Pop in unless they wear another; nobody who was there', () => {
  const h = display({ notices: true, entrances: true });
  h.see([ALEX, LEO]);
  assert.deepEqual(h.plays, [], 'everybody who was there when we came in');
  h.see([ALEX, LEO, MIA]);
  assert.equal(h.plays.length, 1);
  assert.equal(h.plays[0].entrance, 'royal');
  assert.equal(h.plays[0].name, 'Mia');
  assert.equal(h.plays[0].picture, 'm.jpg');
  assert.match(h.plays[0].accent, /^#[0-9a-f]{6}$/);
  assert.deepEqual(h.notes, [], 'the entrance says who came: no note as well');
  h.see([ALEX, MIA]);
  assert.deepEqual(h.notes, ['Leo left']);
  h.see([ALEX, MIA, LEO]);
  assert.equal(h.plays[1].entrance, 'hello');
});

test('entrances switched off: the note says who came, as before; with notes off too, nothing', () => {
  const h = display({ notices: true, entrances: false });
  h.see([ALEX]);
  h.see([ALEX, MIA]);
  assert.deepEqual(h.plays, []);
  assert.deepEqual(h.notes, ['Mia joined']);
  const quiet = display({ notices: false, entrances: false });
  quiet.see([ALEX]);
  quiet.see([ALEX, MIA]);
  assert.deepEqual(quiet.plays, []);
  assert.deepEqual(quiet.notes, []);
  // The Nothing look keeps entrances off
  assert.equal(read('web/js/presets.js').includes("notices: false, entrances: false"), true);
});

test('a look\'s own words stand over its name; a recorded one\'s are as recorded', () => {
  const list = [
    { id: 'testforge', name: 'Test Forge', look: 'testforge', style: 'ember', sub: 'Fresh from the forge', plate: { w: 5.9, h: 1.4 } },
  ];
  M.setEntranceData(list);
  try {
    for (const t of [0.5, 1.5, 3]) assert.equal(M.entranceFrame('testforge', t, 1, 'Nova').title.sub.text, 'FRESH FROM THE FORGE');
    // a style no longer of the apps' (an approved scene's motion is its file's now, recorded) is no entrance
    assert.equal(M.entranceData({ ...list[0], id: 'testquest', style: 'pixel' }), null);
  } finally {
    M.setEntranceData([]);
  }
});

// ---------------------------------------------------------------- recorded timelines

test('a recorded entrance plays as the code it was recorded from: every frame, the player\'s colour, each take', () => {
  const tl = recorded();
  M.setEntranceData([{ id: 'test-recorded', name: 'Test Recorded', plate: { w: 5.7, h: 1.16 }, timeline: tl }]);
  try {
    const def = M.entranceOf('test-recorded');
    assert.ok(def.data && def.timeline && !def.style);
    const near = (a, b, where) => {
      if (typeof a === 'number') return assert.ok(Math.abs(a - b) <= 0.0006, `${where}: ${a} vs ${b}`);
      if (Array.isArray(a)) {
        assert.equal(a.length, b.length, where);
        return a.forEach((x, i) => near(x, b[i], `${where}[${i}]`));
      }
      if (a && typeof a === 'object') {
        for (const k of Object.keys(a)) near(a[k], b[k] === undefined && k in { sx: 1, sy: 1, r: 1, dk: 1 } ? (k === 'r' ? 0 : 1) : b[k], `${where}.${k}`);
        return;
      }
      assert.equal(a, b, where);
    };
    tl.seeds.forEach((seed, take) => {
      for (let i = 0; i < 114; i += 7) {
        const was = M.entranceFrame('hello', i / 30, seed, '', '#ff8800');
        const now = M.entranceFrame('test-recorded', i / 30, take, '', '#ff8800');
        const { letters, cursor, ...title } = now.title;
        near({ ...was, title: { ...was.title, letters: [], cursor: was.title.cursor } }, { ...now, title: { ...title, letters, cursor } }, `take ${take} frame ${i}`);
      }
    });
    // between two frames the one before holds; after its time nothing shows
    assert.deepEqual(M.entranceFrame('test-recorded', 1 / 30 + 0.01, 0, '', '#fff').front, M.entranceFrame('test-recorded', 1 / 30, 0, '', '#fff').front);
    const gone = M.entranceFrame('test-recorded', M.ENTRANCE_SECONDS + 0.1, 0, 'Leo', '#fff');
    assert.equal(gone.group.o + gone.plate.o + gone.avatar.o + gone.title.o, 0);
  } finally {
    M.setEntranceData([]);
  }
});

test('a recorded entrance\'s letters: by their own time on a curve, every other turned, faded, typed, decoded, swept, with dust', () => {
  const ramp = (a, b) => Array.from({ length: 5 }, (_, k) => Math.round(a + ((b - a) * k) / 4));
  const curve = { samples: 4, o: ramp(0, 1000), dx: ramp(-500, 0), dy: Array(5).fill(0), s: ramp(2000, 1000), r: ramp(-40, 0) };
  const at = (id, t, name = 'Leo', seed = 0) => M.entranceFrame(id, t, seed, name, '#fff');
  M.setEntranceData([
    { id: 'test-curve', name: 'Curve', plate: { w: 5.8, h: 1.2 },
      timeline: recorded({ start: 1, step: 0.1, dur: 0.4, curve, before: [0, -500, 0, 2000, -40], after: [1000, 0, 0, 1000, 0], alt: ['r'], fade: 0 }) },
    { id: 'test-fit', name: 'Fit', plate: { w: 5.8, h: 1.2 },
      timeline: recorded({ start: 1, step: 0.09, fit: 0.9, dur: 0.2, curve, before: [0, 0, 0, 1000, 0], after: [1000, 0, 0, 1000, 0], fadeEach: [3, 0.01, 0.2] }) },
    { id: 'test-decode', name: 'Decode', plate: { w: 5.8, h: 1.2 },
      timeline: recorded({ start: 1, step: 0.05, dur: 0.2, curve: { ...curve, o: Array(5).fill(1000) }, before: [0, 0, 0, 1000, 0], after: [1000, 0, 0, 1000, 0], scramble: true, cursor: { hz: 3, extra: 0.2 } }) },
    { id: 'test-sweep', name: 'Sweep', plate: { w: 5.8, h: 1.2 },
      timeline: recorded({ start: 0, step: 0, sweep: { at: 0, back: 0, reach: 0.4, width: 0.8, low: 0.2, swell: 0.1 } }) },
    { id: 'test-dust', name: 'Dust', plate: { w: 5.8, h: 1.2 },
      timeline: recorded({ start: 1, step: 0.1, typed: true,
        dust: { list: 'gfront', kind: 'dot', delay: 0.05, life: 0.7, y: 0.3, s: 0.04, c: 0, o: 0.7, each: 1, takes: [[100, 200, -100, 300, 0, 100], [0, 0, 0, 0, 0, 0]] } }) },
  ]);
  try {
    // before its time, on its way (halfway on the curve), there; every other letter turned the other way
    let L = at('test-curve', 0.5).title.letters;
    assert.deepEqual(L.map((x) => x.o), [0, 0, 0]);
    L = at('test-curve', 1.2).title.letters;
    assert.ok(Math.abs(L[0].s - 1.5) < 1e-9 && Math.abs(L[0].dx + 0.25) < 1e-9);
    assert.ok(L[0].r < 0 && L[1].r > 0 && Math.abs(L[1].r + at('test-curve', 1.1).title.letters[0].r) < 1e-9);
    // faded by the frame's own number (0.25 at the start, growing): its o times that
    const f = at('test-curve', 2.5);
    assert.ok(f.title.letters.every((x) => x.o > 0.3 && x.o < 1));
    // a long name comes quicker (at most fit / n apart), and they go one after another
    // (without it the last of thirty would start at 1 + 29 * 0.09 s; with it at 1 + 29 * 0.9 / 30)
    const long = at('test-fit', 1.95, 'x'.repeat(30)).title.letters;
    assert.ok(long[29].o > 0 && at('test-fit', 1.85, 'x'.repeat(30)).title.letters[29].o === 0, 'the last of thirty starts within the fit');
    const going = at('test-fit', 3.1, 'Leo').title.letters;
    assert.ok(going[0].o < going[1].o && going[1].o < going[2].o);
    // decoded: a sign until each letter is there, a cursor after those come, blinking once all are
    const d = at('test-decode', 1.08, 'Leo', 3);
    assert.ok(d.title.letters[0].ch && d.title.letters[1].ch && !d.title.letters[2].ch);
    assert.deepEqual(d.title.cursor, { o: 1, at: 2 });
    assert.equal(at('test-decode', 0.5).title.cursor.o, 0);
    assert.ok([0, 1].includes(at('test-decode', 2).title.cursor.o) && at('test-decode', 2).title.cursor.at === 3);
    assert.equal(at('test-decode', 2, 'Leo', 3).title.letters[0].ch, '');
    // dust off each letter as it comes, as far as its take's throws reach, gone after its life
    const dust = (t, seed, name = 'Leo') => at('test-dust', t, name, seed).gfront.filter((p) => p.k === 'dot' && p.s === 0.04);
    assert.equal(dust(1.3, 0).length, 3);
    assert.equal(dust(1.3, 0, 'Leonardo').length, 3, 'the takes have throws for three letters here');
    assert.notDeepEqual(dust(1.3, 0).map((p) => p.x), dust(1.3, 1).map((p) => p.x));
    assert.equal(dust(2.5, 0).length, 0);
    // swept: a letter the light has passed is lit (the frame's own number says where it is)
    const s = at('test-sweep', 1, 'Leonardo').title.letters;
    assert.ok(s.every((x) => x.o >= 0.2 && x.o <= 1));
  } finally {
    M.setEntranceData([]);
  }
});

test('a recorded entrance that is not one is refused, all of it', () => {
  const good = recorded();
  assert.ok(M.timelineData(good));
  const variant = (change) => {
    const t = JSON.parse(JSON.stringify(good));
    change(t);
    return t;
  };
  for (const [why, bad] of [
    ['too slow', variant((t) => (t.fps = 5))],
    ['a frame cut short', variant((t) => t.variants[0].pop())],
    ['a frame too many', variant((t) => t.variants[0].push(...t.variants[0].slice(0, 200)))],
    ['a colour that is none', variant((t) => (t.colours[0] = 'pink'))],
    ['a colour not listed', variant((t) => (t.variants[0][3] = 99))],
    ['a drawing that is no name', variant((t) => (t.art[0] = '../plate'))],
    ['a number that is no whole one', variant((t) => (t.variants[1][0] = 0.5))],
    ['no seed for a take', variant((t) => t.seeds.pop())],
    ['five takes', variant((t) => { t.variants = Array(5).fill(t.variants[0]); t.seeds = [1, 2, 3, 4, 5]; })],
    ['no letters', variant((t) => delete t.letters)],
    ['a curve cut short', variant((t) => t.letters.curve.o.pop())],
    ['letters turned by a field they have not', variant((t) => (t.letters.alt = ['z']))],
    ['dust on a list there is not', variant((t) => (t.letters.dust = { list: 'sky', kind: 'dot', delay: 0, life: 1, y: 0, s: 0.1, c: 0, o: 1, each: 1, takes: [[], []] }))],
  ]) {
    assert.equal(M.timelineData(bad), null, why);
    assert.equal(M.entranceData({ id: 'test-bad', name: 'Bad', plate: { w: 5.8, h: 1.2 }, timeline: bad }), null, why);
  }
});
