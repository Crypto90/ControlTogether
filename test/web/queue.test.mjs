// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A streamer's viewer queue on the page (docs/viewer-queue.md): the Hello with the queue's ticket and the
// session state's rights byte for byte as coplay writes them (queue-vectors.json, made by
// test/web/queue-vectors.cpp), room links that lead to a queue, "#q=" links, and the waiting itself
// (web/js/queuewait.js) against a stand-in for the queue server.
//
//   node --experimental-default-type=module --test test/web/queue.test.mjs

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const P = await import(path.join(root, 'web', 'js', 'proto.js'));
const Q = await import(path.join(root, 'web', 'js', 'queuewait.js'));
const { resolveRoomLink } = await import(path.join(root, 'web', 'js', 'roomlinks.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'queue-vectors.json'), 'utf8'));
const unhex = (h) => Uint8Array.from(h.match(/../g).map((b) => parseInt(b, 16)));
const hex = (b) => Buffer.from(b).toString('hex');

const base = { nonce: new Uint8Array(16), want: 7, controller: 1, name: 'Ann', avatar: null, media: 0, battery: 255,
  playerId: unhex('0102030405060708') };
const frame = (o) => hex(P.helloFrame(Object.assign({}, base, o)).subarray(2));

test('the Hello carries the ticket after everything else, as coplay writes it', () => {
  assert.equal(frame({ ticket: V.ticket }), V.helloTicket);
  const supporter = { supporterProof: 'psrpt-o1.abc.def', supporterSig: new Uint8Array(64).fill(0x11), wears: ['entrance:royal'] };
  assert.equal(frame({ ...supporter, ticket: V.ticket }), V.helloSupporterTicket);
  // Without a ticket: as before
  assert.equal(frame({}), V.helloPlain);
  assert.equal(frame({ ticket: '' }), V.helloPlain);
  // One that is too long, or not plain text, is not sent
  assert.equal(frame({ ticket: 'x'.repeat(P.MAX_TICKET + 1) }), V.helloPlain);
  assert.equal(frame({ ticket: 'ti cket' }), V.helloPlain);
});

test('the session state says what the host does not let us do, and who runs its queue', () => {
  for (const c of V.states) {
    const s = P.readState(unhex(c.hex));
    assert.ok(s, c.hex);
    assert.equal(s.rights, c.rights);
    assert.equal(s.desktop, c.desktop);
    assert.equal(s.participants[0].plate, c.plate);
    // Who runs the host's queue (from 1.4.2): that player's tile says so
    assert.equal(s.queueManager, c.queueManager || 0);
    for (const p of s.participants) assert.equal(p.runsQueue, !!c.queueManager && p.slot === c.queueManager);
  }
  assert.equal(P.RIGHT_NO_CAMERA | P.RIGHT_NO_CHAT | P.RIGHT_FROM_QUEUE, 7);
  assert.equal(P.BYE_TURN_OVER, 5);
});

test('a room link leads to the queue while it is on, and "#q=" names one', async () => {
  const answer = (body) => async () => ({ json: async () => body });
  const r = await resolveRoomLink('nova', 'x', answer({ v: 1, ok: true, live: false, queue: '0123456789abcdef' }));
  assert.deepEqual(r, { ok: true, live: false, queue: '0123456789abcdef' });
  const bad = await resolveRoomLink('nova', 'x', answer({ v: 1, ok: true, live: false, queue: '../x' }));
  assert.equal(bad.queue, undefined);
  assert.equal(Q.queueInHash('#q=0123456789abcdef'), '0123456789abcdef');
  assert.equal(Q.queueInHash('#r=nova&q=0123456789abcdef'), '0123456789abcdef');
  assert.equal(Q.queueInHash('#q=0123'), '');
  assert.equal(Q.queueInHash('#AbCdq=0123456789abcdef'), '');
});

test('sounds when we are next and when it is our turn, once each', () => {
  assert.equal(Q.soundFor('wait', 'next'), 'soon');
  assert.equal(Q.soundFor('next', 'next'), '');
  assert.equal(Q.soundFor('next', 'called'), 'now');
  assert.equal(Q.soundFor('wait', 'called'), 'now');
  assert.equal(Q.soundFor('called', 'playing'), '');
  assert.equal(Q.soundFor('playing', 'next'), '');
  assert.deepEqual(Q.readRights('m-h'), { microphone: true, camera: false, chat: true });
  assert.deepEqual(Q.readRights(undefined), { microphone: false, camera: false, chat: false });
});

/** A stand-in for psrpt_queue.php: one queue, the streamer's word set by the test. */
function server() {
  const s = { entries: new Map(), word: {}, calls: [], codes: 0 };
  s.fetcher = async (url, init) => {
    const f = new URLSearchParams(init.body.toString());
    s.calls.push(f.get('action'));
    const id = f.get('entry');
    const json = (body) => ({ json: async () => ({ v: 1, ...body }) });
    if (s.gone) return json({ ok: false, code: 'gone', error: 'this queue is closed' });
    const mine = s.entries.get(id);
    if (mine && mine.token !== f.get('token')) return json({ ok: false, error: 'this place belongs to somebody else' });
    if (f.get('action') === 'join') {
      if (!mine) s.entries.set(id, { token: f.get('token'), code: 'K7P' + ++s.codes, name: f.get('name'), ready: f.get('ready') === '1' });
      return json({ ok: true, code: s.entries.get(id).code, poll: 3000 });
    }
    if (f.get('action') === 'leave') {
      s.entries.delete(id);
      return json({ ok: true });
    }
    if (!mine) return json({ ok: false, code: 'out', error: 'you are not in this line (any more)' });
    const w = s.word[id] || {};
    if (f.get('action') === 'code') {
      if (w.tw && w.c === mine.code) mine.code = 'K7P' + ++s.codes;
      return json({ ok: true, code: mine.code, poll: 3000 });
    }
    mine.ready = f.get('ready') === '1';
    if (s.late) await s.late;
    const you = { code: mine.code, state: w.s || 'wait', place: w.p || 0, name: w.n || mine.name, twitch: !!w.tw, rights: w.r || '' };
    if (w.c) you.new_code = !!w.tw && w.c === mine.code;
    if (you.new_code === false) Object.assign(you, { twitch: false, name: mine.name });
    if (you.state === 'called') Object.assign(you, { ticket: w.t, invite: w.i });
    return json({ ok: true, you, line: { playing: ['luna_plays'], next: ['sunny_k'] }, queue: { host: 'Nova', seats: 2, round: 1, ends: 0, count: 3 }, poll: 3000 });
  };
  return s;
}

function memoryStorage() {
  const m = new Map();
  return { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k) };
}

test('waiting in line: the code, the place, the sounds, the ticket once, and the turn over', async () => {
  const s = server();
  const timers = [];
  const sounds = [];
  const called = [];
  const states = [];
  const storage = memoryStorage();
  let n = 0;
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: ' tobi_rx ', fetcher: s.fetcher, storage,
    random: (k) => new Uint8Array(k).fill(++n), setTimer: (f, ms) => timers.push({ f, ms }) && timers.length, clearTimer: () => {} },
  { onChange: (st) => states.push(st.state), onSound: (x) => sounds.push(x), onCalled: (i, t) => called.push([i, t]) });
  await w.start(true);
  assert.equal(w.state.code, 'K7P1');
  assert.equal(w.state.state, 'wait');
  assert.equal(w.state.host, 'Nova');
  assert.deepEqual(w.state.playing, ['luna_plays']);
  const entry = w.entry;
  assert.match(entry, /^[0-9a-f]{16}$/);
  assert.equal([...s.entries.values()][0].ready, true);
  assert.equal([...s.entries.values()][0].name, 'tobi_rx');

  // Proven by Twitch chat, then next: one sound
  s.word[entry] = { s: 'next', p: 1, n: 'tobi_rx', tw: true, r: '--h' };
  await timers.pop().f();
  assert.equal(w.state.twitch, true);
  assert.deepEqual(w.state.rights, { microphone: false, camera: false, chat: true });
  await timers.pop().f();
  assert.deepEqual(sounds, ['soon']);
  assert.ok(timers[timers.length - 1].ms <= 2000, 'asked more often when next');

  // Called: the ticket and the invite, handed over once
  s.word[entry] = { s: 'called', n: 'tobi_rx', tw: true, r: '--h', t: 'ticket-1', i: 'https://play.controltogether.com/#AAAA' };
  await timers.pop().f();
  await timers.pop().f();
  assert.deepEqual(called, [['https://play.controltogether.com/#AAAA', 'ticket-1']]);
  assert.deepEqual(sounds, ['soon', 'now']);

  // A reload keeps the place
  const again = new Q.QueueWait({ queue: '0123456789abcdef', name: 'tobi_rx', fetcher: s.fetcher, storage, random: () => new Uint8Array(16) },
    {});
  assert.equal(again.entry, entry);

  // Playing, then the streamer's word: done. The waiting ends and the place is forgotten
  s.word[entry] = { s: 'playing' };
  await timers.pop().f();
  s.word[entry] = { s: 'done' };
  await timers.pop().f();
  assert.equal(w.state.state, 'done');
  assert.equal(storage.getItem('psrpt.queue.0123456789abcdef'), null);
  const before = timers.length;
  await w.poll();
  assert.equal(timers.length, before, 'nothing more is asked');
});

test('a name from the chat that is not ours: a new code, and the place stays', async () => {
  const s = server();
  const timers = [];
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'tobi_rx', fetcher: s.fetcher, random: (k) => new Uint8Array(k).fill(5),
    setTimer: (f) => timers.push(f), clearTimer: () => {} }, {});
  await w.start();
  // A queue server or a streamer's app from before says nothing of new codes: none is asked for
  s.word[w.entry] = { p: 4, n: 'somebody', tw: true };
  await timers.pop()();
  assert.deepEqual([w.state.twitch, w.state.newCode], [true, false]);
  await w.askNewCode();
  assert.ok(!s.calls.includes('code'));

  s.word[w.entry].c = 'K7P1';
  await timers.pop()();
  assert.deepEqual([w.state.name, w.state.newCode], ['somebody', true]);
  // While an answer to a question from before is still on its way: that one says nothing any more
  let answer;
  s.late = new Promise((r) => (answer = r));
  const before = timers.pop()();
  await w.askNewCode();
  const shown = [w.state.code, w.state.twitch, w.state.name, w.state.place, w.state.state];
  assert.deepEqual(shown, ['K7P2', false, 'tobi_rx', 4, 'wait']);
  answer();
  await before;
  s.late = null;
  assert.equal(timers.length, 1, 'asked again once');
  assert.deepEqual([w.state.code, w.state.twitch], ['K7P2', false]);
  s.word[w.entry] = { p: 4, n: 'tobi_rx', tw: true, c: 'K7P2' };
  await timers.pop()();
  assert.deepEqual([w.state.name, w.state.twitch, w.state.newCode], ['tobi_rx', true, true]);
  // The server does not answer: the place is as it was, and asked for again
  const fetcher = w.fetcher;
  w.fetcher = async () => { throw new Error('offline'); };
  await w.askNewCode();
  w.fetcher = fetcher;
  assert.equal(w.state.code, 'K7P2');
  await timers.pop()();
  assert.equal(w.state.newCode, true);
});

test('a queue that is gone, closed, full, or that took us out', async () => {
  for (const [code, expect] of [['gone', 'gone'], ['closed', 'closed'], ['full', 'full'], ['out', 'removed']]) {
    const s = server();
    const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: async () => ({ json: async () => ({ v: 1, ok: false, code, error: 'why' }) }),
      random: (k) => new Uint8Array(k), setTimer: () => 0, clearTimer: () => {} }, {});
    await w.start();
    assert.equal(w.state.state, expect, code);
    assert.equal(w.state.error, 'why');
    assert.ok(s);
  }
  // Taken out while playing: the turn is over
  const s = server();
  const timers = [];
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: s.fetcher, random: (k) => new Uint8Array(k).fill(7),
    setTimer: (f) => timers.push(f), clearTimer: () => {} }, {});
  await w.start();
  s.word[w.entry] = { s: 'playing' };
  await timers.pop()();
  s.entries.clear();
  await timers.pop()();
  assert.equal(w.state.state, 'done');
});

test('leaving the line tells the server and stops asking', async () => {
  const s = server();
  const timers = [];
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: s.fetcher, random: (k) => new Uint8Array(k).fill(3),
    setTimer: (f) => timers.push(f), clearTimer: () => {} }, {});
  await w.start();
  await w.leave();
  assert.equal(s.entries.size, 0);
  assert.equal(s.calls[s.calls.length - 1], 'leave');
  const asked = s.calls.length;
  await w.poll();
  assert.equal(s.calls.length, asked);
});
