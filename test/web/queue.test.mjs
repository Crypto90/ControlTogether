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

test('a queue that cannot be reached at first, or has us wait, is asked for a place again', async () => {
  const s = server();
  const timers = [];
  const answers = [() => { throw new Error('offline'); }, () => ({ json: async () => ({ v: 1, ok: false, code: 'rate_limited', error: 'why' }) }), null];
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: async (...a) => (answers[0] ? answers.shift()() : s.fetcher(...a)),
    random: (k) => new Uint8Array(k).fill(4), setTimer: (f, ms) => timers.push([f, ms]), clearTimer: () => {} }, {});
  await w.start(true);
  assert.equal(w.state.state, 'joining');
  assert.match(w.state.error, /cannot be reached/);
  let [f, ms] = timers.pop();
  assert.equal(ms, 5000);
  await f();
  assert.equal(w.state.state, 'joining');
  assert.match(w.state.error, /once more in a minute/);
  [f, ms] = timers.pop();
  assert.equal(ms, 60000);
  await f();
  assert.deepEqual([w.state.state, w.state.code, w.state.error], ['wait', 'K7P1', '']);
  assert.deepEqual(s.calls, ['join', 'poll']);
  assert.equal([...s.entries.values()][0].ready, true);
  // In line: asked for the place from now on, also after an answer that did not come
  answers.unshift(() => { throw new Error('offline'); });
  await timers.pop()[0]();
  await timers.pop()[0]();
  assert.deepEqual(s.calls, ['join', 'poll', 'poll']);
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

test('our turn after a reload: the way back in is kept until the turn is over', async () => {
  const s = server();
  const storage = memoryStorage();
  const timers = [];
  const called = [];
  const open = () => new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: s.fetcher, storage, random: (k) => new Uint8Array(k).fill(9),
    setTimer: (f) => timers.push(f), clearTimer: () => {} }, { onCalled: (i, t) => called.push([i, t]) });
  const w = open();
  await w.start();
  assert.equal(w.turn, null);
  s.word[w.entry] = { s: 'called', t: 'ticket-1', i: 'https://play.controltogether.com/#AAAA' };
  await timers.pop()();
  s.word[w.entry] = { s: 'playing' };

  // The page is loaded again: the same place, and what it was called with. Nothing joins by itself
  const again = open();
  await again.start();
  assert.equal(again.entry, w.entry);
  assert.equal(again.state.state, 'playing');
  assert.deepEqual(again.turn, { invite: 'https://play.controltogether.com/#AAAA', ticket: 'ticket-1' });
  assert.equal(called.length, 1);

  s.word[w.entry] = { s: 'done' };
  await timers.pop()();
  assert.equal(storage.getItem('psrpt.queue.0123456789abcdef'), null);
  assert.equal(open().turn, null);
});

test('our turn that cannot be taken yet is said again with every answer until it is', async () => {
  const s = server();
  const timers = [];
  const called = [];
  let free = false;
  const w = new Q.QueueWait({ queue: '0123456789abcdef', name: 'x', fetcher: s.fetcher, random: (k) => new Uint8Array(k).fill(9),
    setTimer: (f) => timers.push(f), clearTimer: () => {} }, { onCalled: (i, t) => (called.push(t), free) });
  await w.start();
  s.word[w.entry] = { s: 'called', t: 'ticket-1', i: 'https://play.controltogether.com/#AAAA' };
  await timers.pop()();
  await timers.pop()();
  assert.deepEqual(called, ['ticket-1', 'ticket-1']);
  free = true;
  await timers.pop()();
  await timers.pop()();
  assert.deepEqual(called, ['ticket-1', 'ticket-1', 'ticket-1'], 'taken: not said once more');
});

// ---- The page itself (web/js/app.js): its functions around the queue, read from the file as they are and run with
// a stand-in for the rest of the page

const APP = fs.readFileSync(path.join(root, 'web', 'js', 'app.js'), 'utf8');

/** The page as far as a queue goes: `card` is what it shows, `open(hash)` a link opened in its tab. */
function page(s, links) {
  const cut = (from, to) => {
    const a = APP.indexOf(from);
    assert.ok(a >= 0, from);
    return APP.slice(a, APP.indexOf(to, a) + to.length);
  };
  const code = ['function openQueue(', 'function rememberQueue(', 'function stillInLine(', 'function queueCalled(', 'function endQueue(', 'function leaveQueue(',
    'function renderQueue(', 'async function openRoomLink(', 'function cancelJoin('].map((f) => cut(f, '\n}\n')).join('\n')
    + cut("window.addEventListener('hashchange', () => {", '\n  });');
  const node = (tag, cls, text) => ({ tag, cls, text: text || '', kids: [], on: {}, set textContent(t) { this.text = t; this.kids = []; },
    append(...k) { this.kids.push(...k); }, addEventListener(type, f) { this.on[type] = f; } });
  const buttons = (n) => (n.tag === 'button' ? [n] : (n.kids || []).flatMap(buttons));
  const storage = memoryStorage();
  const timers = [];
  let hash = '';
  const item = {
    ui: Object.fromEntries(['landing', 'join', 'message', 'queue', 'stage'].map((n) => [n, Object.assign(node('section'), { hidden: n !== 'landing' })])),
    queueWait: null, queueId: '', queueLinkName: '', queueTicket: '', afterTurn: '', joining: null, joinSeq: 0, session: null, invite: null,
    joined: [], said: [], LOCAL: false, LOCAL_MEET: '', LOCAL_LINKS: '', LOCAL_QUEUE: '', PAGE_TITLE: '', TURN_NOW: '', TURN_SOON: '',
    document: { title: '', activeElement: null }, location: { origin: 'https://play.controltogether.com', pathname: '/' },
    window: { sessionStorage: storage, addEventListener: (type, f) => (item[type] = f) }, sessionStorage: storage, Audio: class { async play() {} },
    pad: { kind: 1, read() {} }, sound: { stopMic() {} }, DOOR_ICON: { cloneNode: () => node('svg') }, QUEUE_OVER: Q.OVER,
    $: () => ({ value: '', focus() {} }), recall: () => '', onPhoneOrTablet: () => false, el: node, placeYou() {}, syncControllerOff() {},
    showJoining() {}, focusJoinCancel() {}, frontError: (t) => t && item.said.push(t), info: (title, t) => item.said.push(t), showBroken() {},
    openFriendsFromAddress: () => false, parseInvite: (text) => ({ secret: text }),
    showJoin: () => item.show(item.ui.join),
    show: (card) => { for (const c of ['landing', 'join', 'message', 'queue']) item.ui[c].hidden = item.ui[c] !== card; },
    join: () => { item.joined.push([item.invite.secret, item.queueTicket]); item.queueTicket = ''; item.session = {}; },
    readInvite: () => (hash.startsWith('#q=') ? { queue: hash.slice(3) } : hash.startsWith('#r=') ? { roomLinkName: hash.slice(3) } : { secret: hash }),
    resolveRoomLink: async (name) => links[name] || { ok: false, error: 'The room link could not be looked up.' },
    QueueWait: class extends Q.QueueWait {
      constructor(o, on) {
        super({ ...o, fetcher: s.fetcher, setTimer: (f) => timers.push(f), clearTimer: () => {} }, on);
      }
    },
  };
  // eslint-disable-next-line no-new-func
  Object.assign(item, new Function('scope', `with (scope) {${code}; return { openQueue, stillInLine, renderQueue, queueCalled, openRoomLink, cancelJoin };}`)(item));
  const settle = () => new Promise((r) => setTimeout(r, 0));
  return { item, storage, settle,
    get card() { return Object.keys(item.ui).find((n) => !item.ui[n].hidden && n !== 'stage'); },
    get buttons() { return buttons(item.ui.queue).map((b) => b.text); },
    press: (text) => buttons(item.ui.queue).find((b) => b.text === text).on.click(),
    open: async (h) => { hash = h; item.hashchange(); await settle(); },
    poll: async () => { await timers.pop()(); await settle(); } };
}

test('the page: a link to the line it waits in keeps the place, and so does one that leads nowhere', async () => {
  const id = '0123456789abcdef';
  const s = server();
  const p = page(s, { nova: { ok: true, live: false, queue: id }, luna: { ok: true, live: false, queue: 'fedcba9876543210' },
    empty: { ok: true, live: false, error: 'Nobody hosts on the room link "empty" right now.' }, mika: { ok: true, live: true, invite: 'mikas-room' } });
  await p.open('#q=' + id);
  const place = p.item.queueWait;
  assert.deepEqual(s.calls, ['join', 'poll']);
  for (const link of ['#q=' + id, '#r=nova', '#r=empty', '#r=offline']) {
    await p.open(link);
    assert.equal(p.item.queueWait, place, link);
    assert.equal(p.card, 'queue', link);
    // A reload goes on in the same line, too
    assert.equal(p.storage.getItem('psrpt.invite'), '#q=' + id, link);
  }
  assert.deepEqual(p.item.said, ['Nobody hosts on the room link "empty" right now.', 'The room link could not be looked up.']);
  assert.deepEqual(s.calls, ['join', 'poll'], 'neither left nor joined again');
  // Into a room: the place is there until one is in that room (join())
  await p.open('#r=mika');
  assert.deepEqual([p.card, p.item.queueWait === place, place.stopped], ['join', true, false]);
  assert.match(APP, /\n  joining = null;\n[^\n]*\n  if \(queueWait && !invite\.turn\) endQueue\(\);\n/);
  // Another line: out of this one
  await p.open('#r=luna');
  assert.equal(place.stopped, true);
  assert.equal(p.item.queueWait.queue, 'fedcba9876543210');
  assert.ok(s.calls.includes('leave'));
});

test('the page: called while a link is looked up, it joins; a turn that is over is no place to keep', async () => {
  const id = '0123456789abcdef';
  const s = server();
  let answer;
  const p = page(s, { get nova() { return new Promise((r) => (answer = r)); } });
  await p.open('#q=' + id);
  const entry = p.item.queueWait.entry;
  await p.open('#r=nova');
  assert.ok(p.item.joining);
  s.word[entry] = { s: 'called', t: 'ticket-1', i: 'the-room' };
  await p.poll();
  assert.deepEqual(p.item.joined, [['the-room', 'ticket-1']]);
  answer({ ok: true, live: false, queue: id });
  await p.settle();
  assert.deepEqual([p.item.queueWait.entry, p.item.joined.length], [entry, 1]);
  // The host ended the turn (onClosed()): the same link makes a new place
  p.item.session = null;
  p.item.afterTurn = id;
  await p.open('#q=' + id);
  assert.notEqual(p.item.queueWait.entry, entry);
});

test('the page: called while another room is being joined, it joins once that one did not work', async () => {
  const s = server();
  const p = page(s, {});
  await p.open('#q=0123456789abcdef');
  p.item.invite = { secret: 'mikas-room' };
  p.storage.setItem('psrpt.invite', '#mikas-room');
  p.item.joining = { from: 'invite' };
  s.word[p.item.queueWait.entry] = { s: 'called', t: 'ticket-1', i: 'the-room' };
  await p.poll();
  await p.poll();
  assert.deepEqual([p.item.joined, p.item.invite.secret], [[], 'mikas-room'], 'the room that is being joined goes on');
  p.item.joining = null;
  await p.poll();
  assert.deepEqual(p.item.joined, [['the-room', 'ticket-1']]);
  assert.equal(p.storage.getItem('psrpt.invite'), '#q=0123456789abcdef', 'a reload in the turn is back at it');
});

test('the page: out of the room while our turn goes on, its card has the way back in', async () => {
  const id = '0123456789abcdef';
  const s = server();
  const p = page(s, {});
  await p.open('#q=' + id);
  const entry = p.item.queueWait.entry;
  s.word[entry] = { s: 'called', t: 'ticket-1', i: 'the-room' };
  await p.poll();
  s.word[entry] = { s: 'playing' };
  await p.poll();
  assert.ok(!p.buttons.includes('Join again'), 'in the room: nothing to go back to');
  p.item.session = null;
  await p.open('#q=' + id);
  assert.deepEqual([p.card, p.buttons], ['queue', ['Leave the line', 'Join again']]);
  p.press('Join again');
  assert.deepEqual(p.item.joined, [['the-room', 'ticket-1'], ['the-room', 'ticket-1']]);
});

test('the page: Join tries again with the ticket of our turn when the first way in did not work', async () => {
  const s = server();
  const p = page(s, {});
  await p.open('#q=0123456789abcdef');
  const from = APP.indexOf('async function join(');
  const code = APP.slice(from, APP.indexOf('\n}\n', from) + 2);
  const tickets = [];
  Object.assign(p.item, { controllerOff: false, controllerOnly: false, voiceOn: false, micMuted: false, leaving: false, reconnecting: '',
    RTCPeerConnection: function () {}, JoinError: class extends Error {}, remember() {}, Sound: { supported: () => false }, sound: { start: async () => true, stopMic() {} },
    $: () => ({ value: '', checked: false }),
    makeSession: () => { tickets.push(p.item.queueTicket); p.item.queueTicket = ''; return { connect: async () => { throw new Error('The meeting point could not be reached.'); } }; } });
  // eslint-disable-next-line no-new-func
  p.item.join = new Function('scope', `with (scope) { return (${code}); }`)(p.item);
  s.word[p.item.queueWait.entry] = { s: 'called', t: 'ticket-1', i: 'the-room' };
  await p.poll();
  await p.settle();
  assert.deepEqual([tickets, p.item.session, p.card], [['ticket-1'], null, 'join']);
  await p.item.join();
  assert.deepEqual(tickets, ['ticket-1', 'ticket-1']);
  // Over: nothing to come in with
  s.word[p.item.queueWait.entry] = { s: 'missed' };
  await p.poll();
  await p.item.join();
  assert.deepEqual(tickets, ['ticket-1', 'ticket-1', '']);
});

test('the app for computers takes what the queue hands it in our turn as an invite, as the page does, and follows no link in it', () => {
  const app = fs.readFileSync(path.join(root, 'gui', 'src', 'qmlbackend_coplay.cpp'), 'utf8');
  const from = app.indexOf('void QmlBackend::joinCoPlay(');
  const join = app.slice(from, app.indexOf('\n}\n', from));
  assert.match(join, /const bool turn = !coplay_join_ticket\.isEmpty\(\);/);
  assert.match(join, /if \(!turn\) \{\s*static const QRegularExpression queue_link/);
  assert.match(join, /= turn \? 0 : coplay::friends::ParseFriendCode\(/);
  assert.match(join, /= turn \? QString\(\) : supporter::NameInLink\(/);
});
