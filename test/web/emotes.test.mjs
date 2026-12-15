// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Emotes in a session as the page has them: on the wire byte for byte as coplay writes them
// (emote-vectors.json, made by emote-vectors.cpp with coplay's own code), a guest's session sending
// them (once a second, twice each) and playing each that comes once, the controller's wheel (Create
// held), and the pieces the app shares with the page kept alike: the motion (the app's copy of
// emotemotion.js), the packs and their emotes (the app's table, its resources), each emote's
// picture and sound.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const web = path.join(root, 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const M = await import(path.join(web, 'emotemotion.js'));
const { Session } = await import(path.join(web, 'session.js'));
const { EmoteCombo, EMOTE_WHEEL_AFTER_MS, CREATE_TAP_MS } = await import(path.join(web, 'controllers.js'));
const { qmlCopy } = await import(path.join(root, 'scripts', 'emotes', 'copy-motion.mjs'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'emote-vectors.json'), 'utf8'));

/**
 * A made-up pack as its file's JSON (docs/emotes.md): each emote moving by a little recorded track, two takes.
 * @param {string} id
 * @param {object} over the pack's own fields to set (name, earned, look, bits)
 */
function dataPack(id, over = {}) {
  const frame = (x, o, bits) => [x, 0, 1000, 1000, 0, o, bits.length, ...bits.flat()];
  const take = (dx) => [frame(0, 1000, [[0, 100 + dx, -200, 300, 0, 900, 0]]), frame(500, 1000, []), frame(1000, 0, [])].flat();
  return {
    id, name: id.toUpperCase(), ...over,
    emotes: ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'].map((e, i) => ({
      id: e, name: `Emote ${e}`, color: '#336699', feeling: i ? '' : 'cheer',
      track: { fps: 20, kinds: ['spark'], colours: ['#ffcc00'], variants: [take(0), take(50)] },
    })),
  };
}

const hex = (b) => Buffer.from(b).toString('hex');
const unhex = (h) => new Uint8Array(Buffer.from(h, 'hex'));
const read = (p) => fs.readFileSync(path.join(root, p), 'utf8');

test('the constants are the app\'s', () => {
  assert.equal(P.PT.EmoteUp, 0x37);
  assert.equal(P.PT.Emote, 0x38);
  assert.equal(P.EMOTES_PER_PACK, 8);
  assert.equal(P.EMOTE_GAP_MS, 1000);
  assert.equal(P.EMOTE_REPEAT_MS, 120);
  assert.equal(M.EMOTE_GAP_MS, P.EMOTE_GAP_MS);
  const h = read('coplay/include/coplay/protocol.h');
  assert.match(h, /EmoteUp = 0x37/);
  assert.match(h, /Emote = 0x38/);
  assert.match(h, /kEmoteGapMs = 1000;/);
  assert.match(h, /kEmoteRepeatMs = 120;/);
  assert.match(h, /kFreeEmotePack\[\] = "free";/);
});

test('emotes go on the wire as the app writes them', () => {
  for (const v of V.ups) {
    const sig = Uint8Array.from({ length: 64 }, (_, k) => (k * 7 + 1) & 0xff);
    const frame = P.emoteUpFrame(v.id, v.pack, v.index, v.proof, v.proof ? sig : null);
    assert.equal(frame[0], P.PT.EmoteUp);
    assert.equal(hex(frame.subarray(1)), v.hex, JSON.stringify(v));
  }
  // A proof without its signature is not sent
  assert.equal(hex(P.emoteUpFrame(1, 'free', 0, 'psrpt-o1.e30.c2ln', null).subarray(1)), V.ups[0].hex);
});

test('emotes are read as the app writes them; what no emote is, is not', () => {
  for (const v of V.emotes) {
    assert.deepEqual(P.readEmote(unhex(v.hex)), { slot: v.slot, id: v.id, pack: v.pack, index: v.index });
    // What a later version adds behind it is not read
    assert.deepEqual(P.readEmote(unhex(v.hex + '99aa')), { slot: v.slot, id: v.id, pack: v.pack, index: v.index });
    const whole = unhex(v.hex);
    for (let cut = 0; cut < whole.length; cut++) assert.equal(P.readEmote(whole.subarray(0, cut)), null);
  }
  assert.equal(P.readEmote(unhex('0000010466726565' + '08')), null, 'a ninth');
  assert.equal(P.readEmote(unhex('00000104467265650' + '1')), null, 'a pack\'s id that cannot be one');
  assert.ok(P.validEmotePack('neon-2') && !P.validEmotePack('') && !P.validEmotePack('Neon') && !P.validEmotePack('a'.repeat(33)));
});

test('the signature of a pack owned is of the app\'s words', () => {
  assert.equal(hex(P.emoteChallenge(unhex(V.challenge.nonce), V.challenge.pack)), V.challenge.hex);
});

function guest(slot = 2) {
  const sent = [];
  const emotes = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) }, { onEmote: (e) => emotes.push(e) });
  s.connected = true;
  s.welcome = { slot };
  s.dc = { readyState: 'open', send: (b) => sent.push(Uint8Array.from(b)) };
  return { s, sent, emotes };
}

test('a guest sends an emote twice, at most one a second, and sees its own at once and once', () => {
  const { s, sent, emotes } = guest(2);
  assert.equal(s.sendEmote('free', 3), true);
  assert.equal(sent.length, 1);
  assert.equal(sent[0][0], P.PT.EmoteUp);
  const id = (sent[0][1] << 8) | sent[0][2];
  assert.deepEqual(emotes, [{ slot: 2, id, pack: 'free', index: 3, mine: true }]);
  // A second one so soon does not go, nor what is no emote
  assert.equal(s.sendEmote('free', 4), false);
  assert.equal(s.sendEmote('free', 8), false);
  assert.equal(s.sendEmote('Not', 1), false);
  assert.equal(sent.length, 1);
  // Once more a moment later
  s.emoteRepeats[0].at = 0;
  s.lastRxMs = Number.MAX_SAFE_INTEGER;
  s.tick();
  assert.equal(sent.filter((b) => b[0] === P.PT.EmoteUp).length, 2);
  assert.deepEqual([...sent.filter((b) => b[0] === P.PT.EmoteUp)[1]], [...sent[0]]);
  // The host passes it back, twice: not played again
  const back = new Uint8Array([P.PT.Emote, 2, id >> 8, id & 0xff, 4, ...Buffer.from('free'), 3]);
  s.onMessage(back);
  s.onMessage(back);
  assert.equal(emotes.length, 1);
  // Somebody else's, twice: once
  const other = unhex(V.emotes[1].hex);
  s.onMessage(new Uint8Array([P.PT.Emote, ...other]));
  s.onMessage(new Uint8Array([P.PT.Emote, ...other]));
  assert.deepEqual(emotes.slice(1), [{ slot: 3, id: 40000, pack: 'neon', index: 7, mine: false }]);
  // A second later, the next
  s.emoteSentMs -= P.EMOTE_GAP_MS;
  assert.equal(s.sendEmote('free', 4), true);
  const next = sent.filter((b) => b[0] === P.PT.EmoteUp).pop();
  assert.equal((next[1] << 8) | next[2], (id + 1) & 0xffff);
  // Not connected: nothing
  s.connected = false;
  s.emoteSentMs = -Infinity;
  assert.equal(s.sendEmote('free', 1), false);
});

// ------------------------------------------------------------------ the controller's wheel

function combo(packs = ['free', 'neon']) {
  const c = new EmoteCombo();
  const out = [];
  let pack = 'free';
  c.send = (p, i) => {
    out.push([p, i]);
    return true;
  };
  c.packs = () => packs;
  c.packNow = () => pack;
  c.packChosen = (p) => (pack = p);
  return { c, out };
}
const pad = (buttons) => ({ ...P.emptyPad(), buttons });
const B = P.BTN;

test('Create held: the wheel shows, the D-pad and the face buttons send, nothing of it reaches the game', () => {
  const { c, out } = combo();
  let p = c.apply(pad(B.Share), 0);
  assert.equal(p.buttons, 0);
  assert.equal(c.wheel(10).shown, false);
  assert.equal(c.wheel(EMOTE_WHEEL_AFTER_MS).shown, true);
  // Right on the D-pad: the second emote; held, it sends no more
  p = c.apply(pad(B.Share | B.DpadRight), 300);
  assert.equal(p.buttons, 0);
  p = c.apply(pad(B.Share | B.DpadRight), 320);
  assert.deepEqual(out, [['free', 1]]);
  assert.equal(c.wheel(330).lit, 1);
  // Circle: the sixth; Square: the eighth
  c.apply(pad(B.Share | B.Circle), 400);
  c.apply(pad(B.Share), 410);
  c.apply(pad(B.Share | B.Square), 420);
  assert.deepEqual(out, [['free', 1], ['free', 5], ['free', 7]]);
  // R1: the next pack, then its emotes
  c.apply(pad(B.Share | B.R1), 500);
  c.apply(pad(B.Share), 510);
  c.apply(pad(B.Share | B.DpadUp), 520);
  assert.deepEqual(out.pop(), ['neon', 0]);
  // Let go: the game gets no press of Create, since emotes went
  p = c.apply(pad(0), 600);
  assert.equal(p.buttons, 0);
  assert.equal(c.wheel(600).shown, false);
});

test('a press of Create alone reaches the game; buttons held before go on', () => {
  const { c, out } = combo();
  // Cross held (accelerating), then Create: Cross goes on, Create does not until it is let go
  let p = c.apply(pad(B.Cross), 0);
  p = c.apply(pad(B.Cross | B.Share), 10);
  assert.equal(p.buttons, B.Cross);
  p = c.apply(pad(B.Cross | B.Share | B.Cross), 50);
  assert.equal(p.buttons, B.Cross);
  // Let go without an emote: a short press of Create for the game
  p = c.apply(pad(B.Cross), 100);
  assert.equal(p.buttons, B.Cross | B.Share);
  p = c.apply(pad(B.Cross), 100 + CREATE_TAP_MS - 1);
  assert.equal(p.buttons, B.Cross | B.Share);
  p = c.apply(pad(B.Cross), 100 + CREATE_TAP_MS);
  assert.equal(p.buttons, B.Cross);
  assert.deepEqual(out, []);
  // Switched off, or no session: Create is the game's as it is
  c.enabled = false;
  assert.equal(c.apply(pad(B.Share | B.DpadUp), 1000).buttons, B.Share | B.DpadUp);
  c.enabled = true;
  assert.equal(c.apply(pad(B.Share | B.DpadUp), 2000, false).buttons, B.Share | B.DpadUp);
  assert.deepEqual(out, []);
});

// ------------------------------------------------------------------ the app's copies, kept alike

test('the app moves its emotes with the page\'s own functions', () => {
  assert.equal(read('gui/src/qml/controls/emotemotion.js'), qmlCopy(read('web/js/emotemotion.js')),
    'run: node scripts/emotes/copy-motion.mjs');
});

test('the app knows the packs and their emotes in the page\'s order', () => {
  // One table for the desktop, the phones and your game night (coplay::kEmotePacks)
  const cpp = read('coplay/src/protocol.cpp');
  const table = [...cpp.matchAll(/\{ "([a-z0-9-]+)", \{ ((?:"[a-z0-9-]+"(?:, )?){8}) \} \}/g)]
    .map((m) => ({ id: m[1], emotes: [...m[2].matchAll(/"([a-z0-9-]+)"/g)].map((x) => x[1]) }));
  assert.deepEqual(table, M.EMOTE_PACKS.map((p) => ({ id: p.id, emotes: p.emotes.map((e) => e.id) })));
  // the free pack only: every other comes as data, in its signed file (docs/emotes.md)
  assert.deepEqual(M.EMOTE_PACKS.map((p) => p.id), ['free']);
  // The desktop and the phone core read it, they keep no list of their own
  assert.match(read('gui/src/streamsession_emotes.cpp'), /coplay::EmotePackIds\(\)/);
  assert.match(read('mobile/core/src/ctmobile.cpp'), /: EmotePackIds\(\)\)/);
  assert.doesNotMatch(read('mobile/core/src/ctmobile.cpp'), /kPacks\[\] = \{/);
});

test('an earned pack (Kindred) is never a supporter\'s by being one, in every app', async () => {
  const { ownedPacks } = await import(path.join(web, 'emotes.js'));
  // its file says it is earned
  M.setPackData([dataPack('sold-one', { name: 'A sold one' }), dataPack('earned-one', { name: 'B earned one', earned: true })]);
  assert.ok(M.packEarned('earned-one') && !M.packEarned('sold-one') && !M.packEarned('free') && !M.packEarned('nope'));
  assert.deepEqual(ownedPacks(false), ['free']);
  assert.deepEqual(ownedPacks(true), ['free', 'sold-one']);
  assert.deepEqual(ownedPacks(true, ['earned-one']), ['free', 'sold-one', 'earned-one']);
  assert.deepEqual(ownedPacks(false, ['earned-one', 'sold-one']), ['free', 'sold-one', 'earned-one']);
  M.setPackData([]);
  // The host's rule, the desktop's and the phones' own lists, and the phones' "Bring 3 friends"
  assert.match(read('coplay/src/protocol.cpp'), /bool EmotePackEarned\(const std::string &pack\)\n\{\n\treturn pack == "kindred";\n\}/);
  assert.match(read('coplay/src/host.cpp'), /!\(g\.supporter && !EmotePackEarned\(up\.pack\)\)/);
  assert.match(read('gui/src/streamsession_emotes.cpp'), /\(all && !coplay::EmotePackEarned\(pack\)\)/);
  assert.match(read('mobile/core/src/ctmobile.cpp'), /\(supporter && !coplay::EmotePackEarned\(pack\)\)/);
  assert.match(read('mobile/android/app/src/main/java/net/gamernova/controltogether/Emotes.kt'), /val EARNED = setOf\("kindred"\)/);
  assert.match(read('mobile/ios/ControlTogether/Emotes.swift'), /static let earned: Set<String> = \["kindred"\]/);
});

test('the free pack\'s pictures and sounds are the apps\' own; a premium pack\'s are in its signed file only', () => {
  const qrc = read('gui/res/resources.qrc');
  for (const pack of M.EMOTE_PACKS) {
    assert.equal(pack.emotes.length, 8, pack.id);
    for (const e of pack.emotes) {
      assert.match(e.color, /^#[0-9a-f]{6}$/);
      const svg = `web/img/emotes/${pack.id}/${e.id}.svg`;
      const mp3 = `web/sounds/emotes/${pack.id}/${e.id}.mp3`;
      if (pack.premium) {
        // Private (promo/emotes, docs/emotes.md): never in the repository, the page or the app's resources
        assert.ok(!fs.existsSync(path.join(root, svg)) && !fs.existsSync(path.join(root, mp3)), svg);
        assert.ok(!qrc.includes(`/${pack.id}/${e.id}.`), svg);
        continue;
      }
      assert.ok(fs.existsSync(path.join(root, svg)), svg);
      assert.ok(fs.statSync(path.join(root, mp3)).size > 4000, mp3);
      assert.ok(qrc.includes(`<file alias="${pack.id}/${e.id}.svg">../../${svg}</file>`), svg);
      assert.ok(qrc.includes(`<file alias="emotes/${pack.id}/${e.id}.mp3">../../${mp3}</file>`), mp3);
      // No filters, masks or text in the pictures: Qt's SVG renderer draws them as a browser does
      assert.doesNotMatch(read(svg), /<filter|<mask|<text|clip-path/);
    }
  }
  assert.equal(M.EMOTE_PACKS.filter((p) => !p.premium).map((p) => p.id).join(), 'free');
  // and no other pack's
  assert.deepEqual(fs.readdirSync(path.join(root, 'web/img/emotes')), ['free']);
  assert.deepEqual(fs.readdirSync(path.join(root, 'web/sounds/emotes')), ['free']);
});

test('each emote moves, throws its bits within its time, and the same every time', () => {
  for (const pack of M.EMOTE_PACKS) {
    for (const e of pack.emotes) {
      let moved = false;
      for (let t = 0; t < M.EMOTE_SECONDS; t += 0.05) {
        const f = M.emoteFrame(pack.id, e.id, t, 7);
        for (const k of ['x', 'y', 'sx', 'sy', 'r', 'o']) assert.ok(Number.isFinite(f[k]), `${e.id} ${k} ${t}`);
        assert.ok(f.fx.length <= 16, `${e.id}: at most 16 bits at once (the app has 16)`);
        for (const b of f.fx) {
          for (const k of ['x', 'y', 's', 'r', 'o']) assert.ok(Number.isFinite(b[k]), `${e.id} bit ${k}`);
          assert.ok(['spark', 'ember', 'heart', 'tear', 'line', 'zig', 'puff', 'dot', 'ring', 'glow', 'pixel', 'zee'].includes(b.k), b.k);
        }
        if (f.x || f.y || f.sx !== 1 || f.sy !== 1 || f.r) moved = true;
      }
      assert.ok(moved, `${e.id} moves`);
      assert.deepEqual(M.emoteFrame(pack.id, e.id, 0.5, 3), M.emoteFrame(pack.id, e.id, 0.5, 3));
      // At rest at the end, nothing left flying
      const end = M.emoteFrame(pack.id, e.id, 2.3, 3);
      assert.ok(end.fx.every((b) => b.k === 'dot' || b.k === 'glow'), `${e.id} at its end`);
    }
  }
  // Over the picture it fades at its end; at the name sooner
  assert.ok(M.floatFrame(M.EMOTE_SECONDS).o < 1e-9);
  assert.ok(M.chipFrame(M.CHIP_SECONDS).o < 1e-9);
  assert.ok(M.floatFrame(1).o === 1 && M.chipFrame(0.5).ring > 0);
  assert.equal(M.emoteOf('later-pack', 0), null);
  M.setPackData([dataPack('later-pack')]);
  assert.equal(M.emoteOf('later-pack', 4).emote.id, 'e');
  M.setPackData([]);
  assert.equal(M.emoteOf('later-pack', 0), null);
  assert.equal(M.emoteOf('free', 8), null);
});

test('a pack\'s recorded motion (track) is replayed: smooth between its frames, its bits as recorded, a take by the seed', () => {
  M.setPackData([dataPack('recorded', { bits: 'neon' })]);
  const pack = M.packOf('recorded');
  assert.ok(pack && pack.data && pack.premium && !pack.earned);
  assert.equal(pack.emotes[0].feeling, 'cheer');
  // a frame's own time is that frame (20 a second: frame 1 at 0.05 s)
  let f = M.emoteFrame('recorded', 'a', 0, 2);
  assert.deepEqual([f.x, f.y, f.sx, f.sy, f.r, f.o], [0, 0, 1, 1, 0, 1]);
  assert.deepEqual(f.fx, [{ k: 'spark', x: 0.1, y: -0.2, s: 0.3, r: 0, o: 0.9, c: '#ffcc00', tinted: true }]);
  f = M.emoteFrame('recorded', 'a', 0.05, 2);
  assert.equal(f.x, 0.5);
  assert.equal(f.fx.length, 0);
  // between two frames the picture moves smoothly; the bits are the frame's before
  f = M.emoteFrame('recorded', 'a', 0.025, 2);
  assert.ok(Math.abs(f.x - 0.25) < 1e-9);
  assert.equal(f.fx.length, 1);
  f = M.emoteFrame('recorded', 'a', 0.075, 2);
  assert.ok(Math.abs(f.x - 0.75) < 1e-9 && Math.abs(f.o - 0.5) < 1e-9);
  // after its last frame it stays there; before it is sent nothing moves
  f = M.emoteFrame('recorded', 'a', 2, 2);
  assert.deepEqual([f.x, f.o, f.fx.length], [1, 0, 0]);
  assert.deepEqual(M.emoteFrame('recorded', 'a', -1, 2), { x: 0, y: 0, sx: 1, sy: 1, r: 0, o: 1, fx: [] });
  // the seed picks the take: an even seed the first, an odd one the second
  assert.equal(M.emoteFrame('recorded', 'a', 0, 3).fx[0].x, 0.15);
  assert.equal(M.emoteFrame('recorded', 'a', 0, 4).fx[0].x, 0.1);
  // its bits are the file's style
  assert.equal(M.bitsEdged('recorded'), false);
  assert.ok(M.bitsEdged('free') && M.bitsEdged('nope'));
  M.setPackData([]);
});

test('a recorded motion that is not one is no pack: all of a pack or none', () => {
  const good = dataPack('fine').emotes[0].track;
  assert.ok(M.trackData(good));
  const variant = (change) => {
    const t = JSON.parse(JSON.stringify(good));
    change(t);
    return t;
  };
  for (const [why, bad] of [
    ['too slow', variant((t) => (t.fps = 10))],
    ['too fast', variant((t) => (t.fps = 240))],
    ['a kind no app draws', variant((t) => (t.kinds = ['rocket']))],
    ['a colour that is none', variant((t) => (t.colours = ['yellow']))],
    ['no take', variant((t) => (t.variants = []))],
    ['five takes', variant((t) => (t.variants = [0, 1, 2, 3, 4].map(() => t.variants[0])))],
    ['a cut frame', variant((t) => t.variants[0].pop())],
    ['a bit of a kind not listed', variant((t) => (t.variants[0][7] = 1))],
    ['a bit of a colour not listed', variant((t) => (t.variants[0][13] = 1))],
    ['a number that is no whole one', variant((t) => (t.variants[0][0] = 0.5))],
    ['too many bits', variant((t) => (t.variants[0] = [0, 0, 1000, 1000, 0, 1000, 25, ...Array(25 * 7).fill(0)]))],
    ['too many frames', variant((t) => (t.variants[0] = Array(60).fill([0, 0, 1000, 1000, 0, 1000, 0]).flat()))],
  ]) {
    assert.equal(M.trackData(bad), null, why);
    const pack = dataPack('broken');
    pack.emotes[3].track = bad;
    assert.equal(M.packData(pack), null, why);
  }
  // an emote moves by a motion named or recorded; one of neither is no pack's
  const none = dataPack('none');
  delete none.emotes[1].track;
  assert.equal(M.packData(none), null);
  const named = dataPack('named');
  named.emotes[1] = { ...named.emotes[1], track: undefined, motion: 'look.pop' };
  assert.ok(M.packData(named));
  // nor is a pack of a bit style no app draws, nor the free one again
  assert.equal(M.packData(dataPack('odd', { bits: 'glitter' })), null);
  assert.equal(M.packData(dataPack('free')), null);
});

test('your game night knows each emote\'s feeling by its id, the same in the core and on the page', async () => {
  const H = await import(path.join(web, 'highlights.js'));
  const ids = new Set(M.EMOTE_PACKS.flatMap((p) => p.emotes.map((e) => e.id)));
  const seen = new Set();
  const cpp = read('coplay/include/coplay/highlights.h');
  const body = cpp.slice(cpp.indexOf('static Kind Feeling('), cpp.indexOf('return Kind::Loud;'));
  const kinds = { gg: 'GG', laugh: 'Laugh', cheer: 'Cheer', surprise: 'Surprise' };
  for (const [kind, names] of Object.entries(H.FEELINGS)) {
    for (const n of names) {
      // the feelings' own words are what a look's pack hands over for its emotes (EmoteNightName)
      assert.ok(ids.has(n) || n === kind, `${n} is no emote`);
      assert.ok(!seen.has(n), `${n} twice`);
      seen.add(n);
    }
    const block = body.match(new RegExp(`if\\(([^)]*)\\)\\s*return Kind::${kinds[kind]};`))[1];
    assert.deepEqual([...block.matchAll(/name == "([a-z0-9-]+)"/g)].map((m) => m[1]), names, kind);
  }
  // Every free emote that is a feeling is one; an emote of no feeling counts for no moment
  for (const id of ['gg', 'laugh', 'fire', 'heart', 'wow', 'thumbs', 'clap', 'shock']) assert.ok(seen.has(id), id);
  assert.ok(!seen.has('rage') && !seen.has('salt'));
});
