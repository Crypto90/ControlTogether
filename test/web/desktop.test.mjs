// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Remote desktop on the page (docs/remote-desktop.md): the host's word that this player may
// control its computer, the pointer's place over the picture on the wire, where the picture is
// drawn, and the keys that go to the host's computer.

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { DesktopControl, canvasPictureRect } = await import(path.join(web, 'keymouse.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'look-vectors.json'), 'utf8'));

const unhex = (h) => new Uint8Array(Buffer.from(h, 'hex'));

test('the session state says whether this guest may control the host computer', () => {
  // As coplay writes it: one byte after the looks
  const looks = unhex(V.stateLooks);
  assert.equal(P.readState(looks).desktop, false);
  const given = new Uint8Array(looks.length + 1);
  given.set(looks);
  given[looks.length] = 1;
  const s = P.readState(given);
  assert.ok(s && s.hasLooks && s.desktop);
  assert.equal(s.participants[1].look.colour, 'PS5 (cosmic red)');
  // Older hosts send nothing of it
  assert.equal(P.readState(unhex(V.statePlain)).desktop, false);
});

test('the pointer over the picture travels after the keys, as coplay reads it', () => {
  const km = { buttons: 1, moveX: 5, moveY: -3, wheelY: 120, wheelX: 0, keys: [0xe3, 0x2b] };
  const game = P.keyMouseFrame(7, km);
  const desk = P.keyMouseFrame(7, { ...km, absolute: true, x: 40000, y: 1000 });
  assert.equal(desk.length, game.length + 5);
  assert.deepEqual([...desk.subarray(0, game.length)], [...game]);
  // U8 1, then x and y high byte first (coplay/src/protocol.cpp WriteKeyMouseState)
  assert.deepEqual([...desk.subarray(game.length)], [1, 40000 >> 8, 40000 & 0xff, 1000 >> 8, 1000 & 0xff]);
  // Never beyond the wire's range
  const edge = P.keyMouseFrame(8, { ...km, absolute: true, x: 70000, y: -4 });
  assert.deepEqual([...edge.subarray(game.length)], [1, 0xff, 0xff, 0, 0]);
});

function canvas(w, h, box, fit) {
  return { width: w, height: h, style: { objectFit: fit }, getBoundingClientRect: () => box };
}

test('where the picture is drawn: fitted with bars, stretched, zoomed', () => {
  // A wide picture in a square box: bars above and below
  const fitted = canvasPictureRect(canvas(1920, 1080, { left: 0, top: 0, width: 1000, height: 1000 }, 'contain'));
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} is not ${b}`);
  near(fitted.left, 0);
  near(fitted.width, 1000);
  near(fitted.height, 562.5);
  near(fitted.top, 218.75);
  // Stretched: the whole box
  assert.deepEqual(canvasPictureRect(canvas(1920, 1080, { left: 10, top: 20, width: 800, height: 800 }, 'fill')),
    { left: 10, top: 20, width: 800, height: 800 });
  // Zoomed (a CSS scale): the box as it is drawn, larger than the page, the picture fitted in it
  const zoomed = canvasPictureRect(canvas(1600, 900, { left: -400, top: -225, width: 2400, height: 1350 }, 'contain'));
  assert.deepEqual(zoomed, { left: -400, top: -225, width: 2400, height: 1350 });
  assert.equal(canvasPictureRect(canvas(0, 0, { left: 0, top: 0, width: 10, height: 10 }, 'contain')), null);
});

test('the pointer, clicks and keys of remote desktop', () => {
  const sent = [];
  let paused = false;
  const rect = { left: 100, top: 50, width: 800, height: 450 };
  const d = new DesktopControl({}, () => rect, (s) => sent.push(s),
    (e) => e.code === 'KeyO' && (e.ctrlKey || e.metaKey), () => paused);
  // A corner of the picture, its middle, and beyond it (held at the edge)
  assert.ok(d.point(100, 50));
  assert.deepEqual([d.state.x, d.state.y], [0, 0]);
  assert.ok(d.point(500, 275));
  assert.equal(d.state.x, 32768);
  assert.equal(d.state.y, 32768);
  assert.ok(d.point(5000, 5000));
  assert.deepEqual([d.state.x, d.state.y], [65535, 65535]);
  assert.equal(d.point(6000, 6000), false); // the same place: nothing to send

  const key = (code, extra = {}) => ({ code, repeat: false, ctrlKey: false, metaKey: false,
    preventDefault() { this.prevented = true; }, stopImmediatePropagation() {}, ...extra });
  // The Windows/Command key and Tab go to the host's computer
  const meta = key('MetaLeft');
  d.key(meta, true);
  assert.ok(meta.prevented);
  d.key(key('Tab'), true);
  assert.deepEqual(sent.at(-1).keys, [0xe3, 0x2b]);
  assert.equal(sent.at(-1).absolute, true);
  d.key(key('Tab'), false);
  assert.deepEqual(sent.at(-1).keys, [0xe3]);
  // The stream menu's key stays the page's, and lets go of what is held
  const menu = key('KeyO', { metaKey: true });
  d.key(menu, true);
  assert.ok(!menu.prevented);
  assert.deepEqual(sent.at(-1).keys, []);
  // While a menu or a window of the page is open, the keys are the page's
  paused = true;
  const typed = key('KeyA');
  d.key(typed, true);
  assert.ok(!typed.prevented);
  assert.deepEqual(d.state.keys, []);
});

// ------------------------------------------------------------------ friends may control the computer

const fc = await import(path.join(web, 'friends', 'crypto.js'));
const { Session } = await import(path.join(web, 'session.js'));

function asked(onFriendAsk) {
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) }, { onFriendAsk });
  s.connected = true;
  s.welcome = { slot: 2 };
  s.helloNonce = crypto.getRandomValues(new Uint8Array(16));
  s.dc = { readyState: 'open', send: (b) => sent.push(Uint8Array.from(b)) };
  return { s, sent };
}

const settle = () => new Promise((resolve) => setTimeout(resolve, 30));

test('a host that lets its friends control its computer asks; a friend\'s page answers, once for each ask', async () => {
  const host = await fc.makeIdentity();
  const me = await fc.makeIdentity();
  const friends = [{ fp: host.fp, iks: host.iks.pub, ikd: host.ikd.pub }];
  const challenge = crypto.getRandomValues(new Uint8Array(16));
  let calls = 0;
  const { s, sent } = asked(async (ask, nonce) => {
    calls++;
    const answer = await fc.answerFriendAsk(me, friends, nonce, ask);
    return answer ? answer.proof : null;
  });
  const ask = await fc.makeFriendAsk(host, challenge, s.helloNonce);
  s.onMessage(new Uint8Array([P.PT.FriendAsk, ...ask]));
  await settle();
  assert.equal(sent.length, 1);
  assert.equal(sent[0][0], P.PT.FriendProof);
  // The host reads who answered, for this connection
  const proof = sent[0].subarray(1);
  assert.deepEqual([...await fc.checkFriendProof(host, challenge, s.helloNonce, proof)], [...me.fp]);
  // The same ask again, at once: nothing; a moment later: the same answer, not worked out again
  s.onMessage(new Uint8Array([P.PT.FriendAsk, ...ask]));
  await settle();
  assert.equal(sent.length, 1);
  s.friendAnswerAt = 0;
  s.onMessage(new Uint8Array([P.PT.FriendAsk, ...ask]));
  await settle();
  assert.equal(sent.length, 2);
  assert.deepEqual([...sent[1]], [...sent[0]]);
  assert.equal(calls, 1);
});

test('a page whose friends do not include the host, or without friends, sends nothing', async () => {
  const host = await fc.makeIdentity();
  const me = await fc.makeIdentity();
  const someone = await fc.makeIdentity();
  const challenge = crypto.getRandomValues(new Uint8Array(16));
  // Friends, but not the host
  const other = asked(async (ask, nonce) => {
    const answer = await fc.answerFriendAsk(me, [{ fp: someone.fp, iks: someone.iks.pub, ikd: someone.ikd.pub }], nonce, ask);
    return answer ? answer.proof : null;
  });
  other.s.onMessage(new Uint8Array([P.PT.FriendAsk, ...await fc.makeFriendAsk(host, challenge, other.s.helloNonce)]));
  await settle();
  assert.equal(other.sent.length, 0);
  // Friends off: the page has nothing to answer with
  const off = asked(null);
  off.s.onMessage(new Uint8Array([P.PT.FriendAsk, ...await fc.makeFriendAsk(host, challenge, off.s.helloNonce)]));
  await settle();
  assert.equal(off.sent.length, 0);
});
