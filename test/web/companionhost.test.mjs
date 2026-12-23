// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion of whoever joins in a browser: this page as the one that is reached (web/js/companion/host.js,
// hostroom.js, guestparts.js, qr.js), and the notes for it at the meeting point (web/js/meet.js).

import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import * as meet from '../../web/js/meet.js';
import * as P from '../../web/js/proto.js';
import { CompanionHost, EVERYTHING, LOOK, STREAM, needs, partNew } from '../../web/js/companion/host.js';
import { CompanionRoom, companionLink } from '../../web/js/companion/hostroom.js';
import { guestCan, guestLook } from '../../web/js/companion/guestparts.js';
import { Joiner, appNumber, appProof, hello, parseLink, pieces, tokenMark } from '../../web/js/companion/link.js';
import { qrModules, qrSvg } from '../../web/js/companion/qr.js';
import { HUD_KEYS, HUD_PRESETS, PresetSettings } from '../../web/js/presets.js';

// presets.js listens for another tab's changes
globalThis.window = globalThis.window || { addEventListener() {} };

const read = (path) => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8');
const wait = (ms = 0) => new Promise((resolve) => { setTimeout(resolve, ms); });
/** Until something is so: what is waited for goes through the browser's own encryption, which takes its time. */
async function until(what) {
  for (let i = 0; i < 400 && !what(); i++) await wait(5);
  assert.ok(what(), String(what));
}

const SECRET = new Uint8Array(16).map((_, i) => i + 1);
const FINGERPRINT = new Uint8Array(32).map((_, i) => 200 - i);
const NAME = '3b1f0c52-9a7d-4e6b-8c21-0d9e8f7a6b5c.local';

const sdp = (ufrag, setup, candidates = []) => ['v=0', 'a=mid:0', `a=ice-ufrag:${ufrag}`, 'a=ice-pwd:' + 'p'.repeat(24),
  'a=fingerprint:sha-256 ' + Array.from(FINGERPRINT, (b) => b.toString(16).padStart(2, '0')).join(':'), `a=setup:${setup}`,
  ...candidates.map((c) => `a=candidate:${c}`)].join('\r\n');

// ------------------------------------------------------------------ the notes

test('an offer and its answer go through the meeting point\'s notes, with the browser\'s name in its own network', async () => {
  const { noteKey } = await meet.deriveSession(SECRET);
  const candidates = [`1 1 udp 2113937151 ${NAME} 50000 typ host`, '2 1 udp 1677729535 203.0.113.5 50001 typ srflx raddr 0.0.0.0 rport 0'];
  const mine = meet.describeOffer(sdp('abcd', 'actpass', candidates), true);
  assert.deepEqual(mine.side.candidates.map((c) => c.type).sort(), [meet.CAND_REFLEXIVE, meet.CAND_NAME]);
  // Without the wish for names it is left out, as always before
  assert.deepEqual(meet.describeOffer(sdp('abcd', 'actpass', candidates)).side.candidates.map((c) => c.type), [meet.CAND_REFLEXIVE]);

  const peerId = new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8]);
  const offer = await meet.openOffer(noteKey, await meet.sealOffer(noteKey, { peerId, ...mine }));
  assert.equal(offer.peerId, '0102030405060708');
  assert.equal(offer.mid, '0');
  assert.deepEqual([...offer.fingerprint], [...FINGERPRINT]);
  const back = meet.offerSdp(offer);
  assert.match(back, /a=setup:actpass/);
  assert.match(back, /a=ice-ufrag:abcd/);
  assert.ok(offer.side.candidates.some((c, i) => meet.candidateLine(c, i).includes(` ${NAME} 50000 typ host`)));

  const side = meet.describeOffer(sdp('efgh', 'active', candidates), true).side;
  const answers = await meet.openAnswers(noteKey, await meet.sealAnswers(noteKey, FINGERPRINT, [{ peerId: offer.peerId, active: true, side }]));
  const text = JSON.stringify(answers, (k, v) => (v instanceof Uint8Array ? [...v] : v));
  assert.ok(text.includes('0102030405060708') && text.includes('efgh'), text);

  // Notes of others, and of the wrong kind, are none
  assert.equal(await meet.openOffer(noteKey, await meet.sealAnswers(noteKey, FINGERPRINT, [])), null);
  assert.equal(await meet.openOffer(noteKey, 'nonsense'), null);
  const other = await meet.deriveSession(new Uint8Array(16));
  assert.equal(await meet.openOffer(other.noteKey, await meet.sealOffer(noteKey, { peerId, ...mine })), null);
});

test('nothing but letters gets into a session description', async () => {
  const { noteKey } = await meet.deriveSession(SECRET);
  const peerId = new Uint8Array(8).fill(7);
  const mine = meet.describeOffer(sdp('abcd', 'actpass'), true);
  for (const bad of [{ side: { ...mine.side, ufrag: 'ab\r\na=x' } }, { side: { ...mine.side, pwd: 'short' } }, { mid: '0\r\na=x:1' }]) {
    assert.equal(await meet.openOffer(noteKey, await meet.sealOffer(noteKey, { peerId, ...mine, ...bad })), null, JSON.stringify(bad));
  }
});

test('many answers: as many as a note has room for', async () => {
  const { noteKey } = await meet.deriveSession(SECRET);
  const side = meet.describeOffer(sdp('efgh', 'active', Array.from({ length: 8 }, (_, i) =>
    `${i} 1 udp 1 2001:db8::${i + 1} ${50000 + i} typ host`)), true).side;
  const text = await meet.sealAnswers(noteKey, FINGERPRINT, Array.from({ length: 9 }, (_, i) => ({ peerId: `010203040506070${i}`, active: false, side })));
  assert.ok(text.length <= 1024);
  assert.ok((await meet.openOffer(noteKey, text)) === null);
});

// ------------------------------------------------------------------ the room

/** A meeting point and connections of paper: what a phone sends arrives at the room, and the other way round. */
function paper() {
  const point = { hosts: [], notes: [], pcs: [] };
  point.visit = async (url, room, id, note, signal, host) => {
    point.hosts.push({ note, host });
    return { notes: point.notes.splice(0), pollMs: 1 };
  };
  point.peer = () => {
    const pc = {
      connectionState: 'new', localDescription: null, candidates: [],
      async setRemoteDescription(d) { pc.remote = d; },
      async createAnswer() { return { type: 'answer', sdp: sdp('efgh', 'active', [`1 1 udp 1 ${NAME} 40000 typ host`]) }; },
      async setLocalDescription(d) { pc.localDescription = d; },
      async addIceCandidate(c) { pc.candidates.push(c.candidate); },
      close() { pc.closed = true; },
    };
    point.pcs.push(pc);
    return pc;
  };
  return point;
}

class Phone {
  constructor() {
    this.got = [];
    this.joiner = new Joiner();
    this.dc = { bufferedAmount: 0, send: (piece) => {
      const text = this.joiner.take(piece);
      if (text !== null) this.got.push(text);
    } };
  }

  /** Its note is there, then its channel, and it says hello; what it knows it says to an app that shows it is the one. */
  async come(point, noteKey, first) {
    const peerId = crypto.getRandomValues(new Uint8Array(8));
    const before = point.pcs.length;
    point.notes.push(await meet.sealOffer(noteKey, { peerId, ...meet.describeOffer(sdp('abcd', 'actpass', [`1 1 udp 1 ${NAME} 50000 typ host`]), true) }));
    point.room.hurry(); // it would ask again in a few seconds
    await until(() => point.pcs.length > before && point.pcs[before].localDescription);
    this.pc = point.pcs[before];
    // The page is a host for the meeting point, and its note has the answer
    const id = Buffer.from(peerId).toString('hex');
    for (let i = 0; ; i++) {
      const { note, host } = point.hosts.at(-1);
      if (host && note && JSON.stringify(await meet.openAnswers(noteKey, note)).includes(id)) break;
      assert.ok(i < 400);
      await wait(5);
    }
    this.pc.ondatachannel({ channel: this.dc });
    const random = '0123456789abcdef';
    this.say(hello({ ...first, random }));
    await until(() => this.got.length || this.pc.closed);
    if (!this.got.length || !this.got[0].startsWith('app\n')) return;
    // Both certificates are the same here (sdp())
    this.number = appNumber(this.got[0].slice(4));
    this.proved = this.got.shift() === `app\n${await appProof(first.token ? await tokenMark(first.token) : first.code, random, FINGERPRINT, FINGERPRINT)}`;
    this.say(`secret\n${first.token || first.code}`);
  }

  say(text) {
    for (const piece of pieces(text)) if (this.dc.onmessage) this.dc.onmessage({ data: piece.slice().buffer });
  }
}

test('the room: one code lets one device in, its token again and again', async () => {
  const point = paper();
  const { noteKey } = await meet.deriveSession(SECRET);
  let number = '';
  const seen = [];
  let kept = [];
  const own = 'a1'.repeat(16);
  const make = (devices) => new CompanionRoom({ secret: SECRET, own, meetUrl: 'x', devices, visit: point.visit, peer: point.peer, certificate: async () => ({}) }, {
    ask: (peer, name, kind, shown) => { number = shown; seen.push(['ask', peer, name, kind]); },
    open: (peer, d) => seen.push(['open', peer, d.name, d.rights]),
    message: (peer, text) => seen.push(['message', text]),
    closed: (peer) => seen.push(['closed', peer]),
    devices: (list) => { kept = list.map((d) => ({ ...d })); },
  });
  let room = make([]);
  room.start();
  point.room = room;
  const code = room.newCode();
  const phone = new Phone();
  await phone.come(point, noteKey, { code, name: 'Mika’s phone', kind: 'phone' });
  await until(() => seen.length === 1);
  assert.deepEqual(seen[0].slice(2), ['Mika’s phone', 'phone']);
  assert.ok(number && number === phone.number); // the one on its screen
  assert.deepEqual(phone.got, ['wait']);
  assert.ok(phone.proved);
  assert.ok(phone.pc.candidates[0].includes(NAME));

  await room.allow(seen[0][1], STREAM);
  assert.deepEqual(seen[1].slice(2), ['Mika’s phone', STREAM]);
  const [ok, id, token] = phone.got[1].split('\n');
  assert.equal(ok, 'ok');
  // It shows the meeting point that it is the same host every time
  assert.ok(point.hosts.length > 1 && point.hosts.every((h) => h.host === own));
  // What is kept is no key
  assert.equal(kept.length, 1);
  assert.equal(kept[0].id, id);
  assert.equal(kept[0].mark, await tokenMark(token));
  assert.ok(!JSON.stringify(kept).includes(token));
  phone.say('{"t":"see","parts":[]}');
  assert.deepEqual(seen[2], ['message', '{"t":"see","parts":[]}']);

  // The code is used up
  const second = new Phone();
  await second.come(point, noteKey, { code, name: 'x', kind: 'phone' });
  await until(() => second.got.length);
  assert.deepEqual(second.got, ['no\ncode']);

  // The page opens again: the token is enough, a wrong one is not
  room.stop();
  assert.ok(phone.pc.closed);
  room = make(kept);
  room.start();
  point.room = room;
  const again = new Phone();
  await again.come(point, noteKey, { token, id, name: 'x', kind: 'phone' });
  await until(() => again.got.length);
  assert.ok(again.got[0].startsWith('ok\n') && again.proved);
  const wrong = new Phone();
  await wrong.come(point, noteKey, { token: 'wrong', id, name: 'x', kind: 'phone' });
  await until(() => wrong.got.length);
  assert.deepEqual(wrong.got, ['no\ntoken']);
  assert.ok(!wrong.proved);
  // Six at once, also of those somebody says yes to; nothing is kept of the seventh
  for (let i = 0; i < 5; i++) {
    const more = new Phone();
    await more.come(point, noteKey, { token, id, name: 'x', kind: 'phone' });
    await until(() => more.got.length);
  }
  const seventh = new Phone();
  seen.length = 0;
  await seventh.come(point, noteKey, { code: room.newCode(), name: '', kind: 'phone' });
  await until(() => seen.length);
  assert.equal(seen[0][2], 'Companion');
  await room.allow(seen[0][1], EVERYTHING);
  assert.deepEqual(seventh.got, ['wait', 'no\nfull']);
  assert.equal(room.devices.length, 1);
  // Forgotten it is out, and told so
  room.forget(id);
  assert.equal(again.got.at(-1), 'no\ntoken');
  // Too much before it is known who it is
  const loud = new Phone();
  await loud.come(point, noteKey, { code: 'x', name: 'x'.repeat(4000), kind: 'phone' });
  await until(() => loud.pc.closed);
  assert.deepEqual(loud.got, []);
  room.stop();
});

test('the link of the QR code is one the companion page reads', () => {
  const link = companionLink('https://play.test/', SECRET, 'CODE-1', { meet: 'https://example.org/meet.php' });
  assert.ok(link.startsWith('https://play.test/companion/#'));
  const back = parseLink(link.slice(link.indexOf('#')));
  assert.deepEqual([...back.secret], [...SECRET]);
  assert.equal(back.code, 'CODE-1');
  assert.equal(back.meetUrl, 'https://example.org/meet.php');
});

// ------------------------------------------------------------------ who may do what, and what they hear

/** A host whose room is of paper: `rooms` has each one it opened. */
function bench(kept = '') {
  const b = { rooms: [], state: null, kept, seen: null, acted: [], clock: 1000 };
  b.host = new CompanionHost({ kept, page: 'https://play.test/', meetUrl: 'x', now: () => b.clock, room: (o, h) => {
    const room = { o, h, open: true, sent: {}, wait: 0, codes: 0,
      start() {}, stop() { room.open = false; }, newCode: () => `CODE${++room.codes}`, endCode() { room.ended = true; },
      async allow(peer, rights) {
        await wait(5); // the token's mark
        if (!room.open) return;
        const d = { id: `d${peer}`, mark: `m${peer}`, name: peer, kind: 'phone', rights };
        o.devices.push(d);
        h.devices(o.devices);
        h.open(peer, d);
      },
      deny: (peer) => room.send(peer, 'no'), setRights() {}, rename() {}, forget(id) { room.forgot = id; },
      send(peer, text) { (room.sent[peer] = room.sent[peer] || []).push(text); return true; }, waiting: () => room.wait };
    room.o = { ...o, devices: o.devices };
    b.rooms.push(room);
    return room;
  } }, {
    state: (s) => { b.state = s; }, keep: (t) => { b.kept = t; }, seen: (s) => { b.seen = s; },
    act: (press, what, given) => { b.acted.push([press, what, given]); },
  });
  b.room = () => b.rooms.at(-1);
  b.got = (peer) => (b.room().sent[peer] || []).splice(0).map((t) => (t.startsWith('{') ? JSON.parse(t) : t));
  return b;
}

test('the room is open only while somebody can come in, and long enough for the last word', async (t) => {
  const b = bench();
  b.host.setOn(true);
  assert.equal(b.rooms.length, 0);
  b.host.pairing(true);
  assert.ok(b.state.link.includes('p=CODE1') && b.state.qr.startsWith('<svg'));
  b.room().h.ask('p1', 'Phone', 'phone', '47');
  assert.deepEqual(b.state.asking, { peer: 'p1', name: 'Phone', kind: 'phone', number: '47', another: false });
  assert.ok(b.state.link.includes('p=CODE2'), 'a fresh code for the next one');
  // The window is closed before the answer: the question stays, and so does the room until the phone is in
  b.host.pairing(false);
  assert.equal(b.state.link, '');
  assert.ok(b.state.asking && b.room().open);
  b.host.allow('p1', EVERYTHING);
  assert.ok(b.room().open);
  await until(() => b.state.here === 1);
  assert.equal(b.rooms.length, 1);
  assert.equal(b.state.devices[0].rights, EVERYTHING);
  assert.equal(JSON.parse(b.kept).devices.length, 1);

  t.mock.timers.enable({ apis: ['setTimeout'] });
  b.host.forget('dp1');
  b.room().h.closed('p1');
  t.mock.timers.tick(2000);
  assert.ok(!b.rooms[0].open);

  b.host.pairing(true);
  b.room().h.ask('p2', 'Phone', 'phone');
  b.host.pairing(false);
  b.clock += 1000;
  b.host.allow('p2', 0);
  assert.deepEqual(b.got('p2'), ['no']);
  assert.ok(b.room().open, 'the no still has to arrive');
  t.mock.timers.tick(2000);
  assert.ok(!b.room().open);
});

test('an answer is for the one the question was about, and a second click for nobody', async () => {
  const b = bench();
  b.host.setOn(true);
  b.host.pairing(true);
  b.room().h.ask('mine', 'iPhone', 'phone');
  b.room().h.ask('theirs', 'iPhone', 'phone'); // somebody else who saw the code
  const say = (peer, rights) => b.host.say({ do: 'allow', peer, rights });
  say('theirs', EVERYTHING);
  say(undefined, EVERYTHING);
  assert.equal(b.state.asking.peer, 'mine');
  say('mine', EVERYTHING);
  assert.deepEqual(b.state.asking, { peer: 'theirs', name: 'iPhone', kind: 'phone', number: '', another: true });
  say('mine', EVERYTHING);
  say('theirs', EVERYTHING);
  assert.equal(b.state.asking.peer, 'theirs');
  await until(() => b.state.here === 1);
  assert.equal(b.state.devices.length, 1);
  b.clock += 1000;
  say('theirs', 0);
  assert.equal(b.state.asking, null);
  assert.deepEqual(b.got('theirs'), ['no']);
  // One that goes by itself, under the finger: the next one's question is another
  b.clock += 1000;
  b.room().h.ask('a', 'A', 'phone');
  b.room().h.ask('b', 'B', 'phone');
  b.room().h.closed('a');
  say('b', EVERYTHING);
  assert.equal(b.state.asking.peer, 'b');
  b.host.setOn(false);
});

test('a host shows the meeting point a token of its own, a guest none', async () => {
  const sent = [];
  const before = globalThis.fetch;
  globalThis.fetch = async (url, o) => {
    sent.push(Object.fromEntries(new URLSearchParams(o.body)));
    return { ok: true, text: async () => 'psrpt-meet 1\npoll 3000\ntaken 1\n' };
  };
  try {
    const id = new Uint8Array(8);
    assert.deepEqual(await meet.visit('x', 'room', id, 'n', undefined, 'a1'.repeat(16)), { notes: [], pollMs: 3000 });
    await meet.visit('x', 'room', id, 'n', undefined);
  } finally {
    globalThis.fetch = before;
  }
  assert.deepEqual([sent[0].role, sent[0].token, sent[0].again], ['h', 'a1'.repeat(16), '1']);
  assert.deepEqual([sent[1].role, sent[1].token, sent[1].again], ['g', undefined, undefined]);
});

test('what was kept is read again, and nonsense is a new start', () => {
  const kept = JSON.stringify({ room: Buffer.from(SECRET).toString('base64url'), devices: [{ id: 'a', mark: 'b', name: 'Tablet', kind: 'tablet', rights: 2 }, { id: 'x' }] });
  const b = bench(kept);
  assert.deepEqual([...b.host.secret], [...SECRET]);
  b.host.setOn(true);
  assert.equal(b.rooms.length, 1);
  assert.deepEqual(b.state.devices, [{ id: 'a', name: 'Tablet', kind: 'tablet', rights: 2, here: false }]);
  b.host.rename('a', '  Beside the couch ');
  assert.equal(JSON.parse(b.kept).devices[0].name, 'Beside the couch');
  // What an older page kept gets its own token for the meeting point at once, and keeps it
  const { own } = JSON.parse(bench(kept).kept);
  assert.match(own, /^[0-9a-f]{32}$/);
  const again = bench(JSON.stringify({ ...JSON.parse(kept), own }));
  assert.equal(again.host.own, own);
  for (const text of ['', 'nonsense', '{"room":"short","devices":[{"id":"a","mark":"b"}]}', '[]']) {
    const n = bench(text);
    n.host.setOn(true);
    assert.equal(n.rooms.length, 0, text);
    assert.equal(n.host.secret.length, 16);
  }
});

test('each device hears what is new and may press what its rights are for', async () => {
  const b = bench();
  b.host.setOn(true);
  b.host.pairing(true);
  const look = (parts, can = ['say', 'end', 'clip']) => b.host.look({ app: { name: 'Leo’s browser' }, can, parts });
  look({ session: { title: 'Mika’s session' }, live: null });
  for (const [peer, rights] of [['all', EVERYTHING], ['some', STREAM], ['none', LOOK]]) {
    b.room().h.ask(peer, peer, 'phone');
    b.clock += 1000;
    b.host.allow(peer, rights);
    await until(() => b.state.devices.length && b.state.devices.at(-1).name === peer);
  }
  const app = (peer) => b.got(peer).find((m) => m.name === 'app').value;
  assert.deepEqual(app('some'), { name: 'Leo’s browser', can: ['say', 'clip'], rights: STREAM });
  assert.deepEqual(app('none').can, []);
  const all = b.got('all');
  assert.deepEqual(all.map((m) => m.name || m.t), ['app', 'session', 'chat']); // a part that is not there is not told
  // Nothing new: nothing said. Then only what is
  look({ session: { title: 'Mika’s session' }, live: null });
  assert.deepEqual(b.got('all'), []);
  look({ session: null, live: null });
  assert.deepEqual(b.got('all'), [{ t: 'set', name: 'session', value: null }]);

  const press = (peer, what, id = 1) => b.room().h.message(peer, JSON.stringify({ t: 'do', id, what, with: { on: true } }));
  press('some', 'end');
  assert.match(b.got('some').at(-1).error, /may not/);
  press('all', 'wake');
  assert.match(b.got('all').at(-1).error, /not possible/);
  press('all', 'end', 7);
  assert.deepEqual(b.acted, [[1, 'end', { on: true }]]);
  b.host.done(1, '');
  assert.deepEqual(b.got('all'), [{ t: 'done', id: 7, error: '' }]);
  // Other rights count at once, and the device hears of them
  b.got('some');
  b.host.setRights('dsome', EVERYTHING);
  assert.equal(app('some').rights, EVERYTHING);
  press('some', 'end');
  assert.equal(b.acted.length, 2);

  // Pictures only for whoever looks, and not before what is said while the way is slow
  b.room().h.message('all', '{"t":"see","parts":["emotes","no good"]}');
  assert.deepEqual(b.seen, ['emotes']);
  b.got('all');
  b.host.picture('emotes', 'emote.free.0', 'data:x');
  assert.deepEqual(b.got('all'), [{ t: 'set', name: 'emote.free.0', value: 'data:x' }]);
  assert.ok(!b.got('some').some((m) => m.name === 'emote.free.0'));
  b.room().wait = 2e6;
  look({ session: { title: 'x' }, live: null });
  assert.deepEqual(b.got('all'), []);
  b.room().wait = 0;
  look({ session: { title: 'y' }, live: null });
  assert.equal(b.got('all')[0].value.title, 'y');
  // Nonsense changes nothing
  for (const text of ['', '7', '[]', '{"t":"see","parts":5}', '{"t":"do"}', 'x'.repeat(100)]) b.room().h.message('all', text);
  b.room().h.closed('all');
  assert.equal(b.state.here, 2);
  b.host.setOn(false);
  assert.ok(!b.rooms[0].open && !b.state.here && !b.state.link);
});

test('a clock that goes on is nothing new', () => {
  const was = { control: { holder: 1, leftSeconds: 40, paused: false }, players: [{ slot: 1 }] };
  const now = (leftSeconds, more = {}) => ({ control: { holder: 1, leftSeconds, paused: false, ...more }, players: [{ slot: 1 }] });
  assert.equal(partNew(was, now(30), 10000), false);
  assert.equal(partNew(was, now(36), 10000), true); // it stood still for a while
  assert.equal(partNew(was, now(30, { holder: 2 }), 10000), true);
  assert.equal(partNew(null, null, 0), false);
  assert.equal(partNew(null, {}, 0), true);
  assert.equal(partNew({ roundLeft: 9000 }, { roundLeft: 4000 }, 5000), false);
  assert.equal(partNew({ slot: 1 }, { slot: 2 }, 1000), true);
});

test('the rights are the apps\'', () => {
  const core = read('mobile/core/src/ctcompanion.cpp');
  const list = core.slice(core.indexOf('kStream[] = {'), core.indexOf('};', core.indexOf('kStream[] = {')));
  const streams = [...list.matchAll(/"([^"]+)"/g)].map((m) => m[1]);
  assert.ok(streams.length > 20);
  for (const what of streams) assert.equal(needs(what), STREAM, what);
  const page = read('web/js/companion/host.js');
  const mine = page.slice(page.indexOf('const STREAMS = ['), page.indexOf('];', page.indexOf('const STREAMS = [')));
  assert.deepEqual([...mine.matchAll(/'([^']+)'/g)].map((m) => m[1]), streams);
  assert.equal(needs('kick'), EVERYTHING);
});

// ------------------------------------------------------------------ what the page says

function view(more = {}, control = {}) {
  return {
    name: 'Leo’s browser', version: '1.4.6', device: 'computer', now: 5000, date: Date.UTC(2026, 11, 22, 12), hostName: 'Mika', title: '', game: 'A game',
    state: { yourSlot: 1, mixMode: P.MIX_LAST_ACTIVE, receivedMs: 4000, stream: { source: P.SOURCE_CONSOLE },
      control: { has: true, policy: P.TURN_TURNS, holder: 1, next: 0, turnMs: 40000, leftMs: 30000, paused: false, mayPass: true, ...control } },
    players: [{ slot: 0, name: 'Mika', host: true, canControl: true }, { slot: 1, name: 'Leo', you: true, web: true, inControl: true, voice: true, muted: true }],
    canVoice: true, micOn: false, canCamera: true, cameraOn: false, rights: 0, picture: { mode: 'fit', stats: false }, numbers: { mbps: 12, loss: 0.25, dropped: 3 },
    asleep: false, mayWake: false, mayRest: false, display: new PresetSettings('hud', HUD_KEYS, HUD_PRESETS), packs: [],
    chat: [{ key: 'a', seq: 1, name: 'Mika', text: 'hi' }, { key: 'b', seq: 2, name: 'Mika', text: 'gone' }, { key: 'c', name: 'Leo', text: 'mine', mine: true },
      { key: 'd', name: 'Leo', text: 'never arrived', failed: true }],
    deleted: new Set([2]), volumes: { game: 100, voices: 100, music: 70 }, music: { now: null, list: null, own: null },
    clips: { wanted: true, seconds: 30, lengths: [15, 30], saving: false, kept: [{ id: String(Date.UTC(2020, 0, 1)), seconds: 30 }] }, ...more,
  };
}

test('what a companion shows of a session in the browser', () => {
  const { app, parts } = guestLook(view());
  assert.ok(app.page);
  assert.equal(parts.session.title, 'Mika’s session');
  assert.deepEqual(parts.session.mic, { on: false });
  assert.deepEqual(parts.room.control, { policy: 'turns', holder: 1, next: 0, turnSeconds: 40, leftSeconds: 29, paused: false });
  assert.equal(parts.room.players[1].voice, false);
  assert.deepEqual(parts.roomchat, [{ key: 'a', name: 'Mika', text: 'hi' }, { key: 'b', name: 'Mika', text: '', gone: true }, { key: 'c', name: 'Leo', text: 'mine', mine: true }]);
  assert.deepEqual(parts.sound.map((s) => s.value), [100, 50, 70]);
  assert.deepEqual(parts.device.numbers.map((n) => n.value), ['12 Mbit/s', '0.3 %', '3']);
  assert.ok(parts.overlays.length && parts.display.presets.length);
  // Only what the apps' pages know
  const named = new Set(read('test/web/companion-demo.jsonl').split('\n').filter(Boolean).map((l) => JSON.parse(l)).filter((m) => m.t === 'set').map((m) => m.name));
  for (const name of Object.keys(parts)) if (name !== 'chat') assert.ok(named.has(name), name);

  const none = guestLook(view({ state: null }));
  assert.deepEqual(Object.entries(none.parts).filter(([, v]) => v !== null).map(([k]) => k), ['clips', 'sound']);
  assert.deepEqual(none.can, ['clips-on', 'clips-length', 'clip-remove', 'volume']);
  // Only a controller here, the picture elsewhere
  const pad = guestLook(view({ picture: null, volumes: null, numbers: null }));
  assert.equal(pad.parts.overlays, null);
  assert.equal(pad.parts.sound, null);
  assert.ok(!pad.can.includes('picture') && !pad.can.includes('volume'));
});

test('what may be pressed follows what the host allows', () => {
  const can = (more, control) => guestCan(view(more, control));
  assert.ok(can().includes('next-turn') && !can().includes('give'));
  assert.ok(!can({}, { next: P.NO_SLOT }).includes('next-turn'));
  assert.ok(!can({}, { holder: 0 }).includes('next-turn'));
  assert.ok(can({}, { policy: P.TURN_HOST_PICKS }).includes('give'));
  assert.ok(!can({}, { policy: P.TURN_HOST_PICKS, mayPass: false }).includes('give'));
  assert.ok(can().includes('say') && !can({ rights: P.RIGHT_NO_CHAT }).includes('say'));
  assert.ok(can().includes('camera') && !can({ rights: P.RIGHT_NO_CAMERA }).includes('camera'));
  assert.ok(!can().includes('end-sleep') && can({ mayRest: true }).includes('end-sleep'));
  assert.ok(!can({ asleep: true }).includes('wake') && can({ asleep: true, mayWake: true }).includes('wake'));
  assert.ok(!can().includes('music') && can({ music: { now: { kind: 1, guestsControl: true }, list: null } }).includes('music'));

  // Each has its way in the page (app.js, companionAct())
  const page = read('web/js/app.js');
  const does = page.slice(page.indexOf('function companionAct('), page.indexOf('\n}', page.indexOf('function companionAct(')));
  const every = new Set([can({ mayRest: true, asleep: true, mayWake: true, music: { now: null, list: null, own: { now: {}, files: [] } } }),
    can({}, { policy: P.TURN_HOST_PICKS })].flat());
  for (const what of every) assert.ok(does.includes(`'${what}'`), what);
});

// ------------------------------------------------------------------ the QR code

test('the QR code is the one the apps draw', () => {
  // Of both generators, module by module (mobile/core/src/ctlive_qr.cpp)
  const text = 'https://play.controltogether.com/companion/#AQIDBAUGBwgJCgsMDQ4PEA?p=abcdefghijkl';
  const rows = qrModules(text);
  assert.equal(rows.length, 37);
  assert.equal(createHash('sha256').update(rows.flat().map((on) => (on ? 1 : 0)).join('')).digest('hex'), 'f5cd15f96de5f60fe739054696e8759b638c452643ee0ace4e76d074f06c427d');
  assert.match(qrSvg(text), /^<svg [^>]+viewBox="0 0 41 41"/);
  assert.equal(qrSvg('x'.repeat(5000)), '');
});
