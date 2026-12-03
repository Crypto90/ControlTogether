// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The friends' look for the phone apps in the background (web/js/friends/check.js, run by
// friends.html?check): what one look tells as notifications, and end to end against a real
// friends server (server/friends/psrpt_friends.php with php -S, as test/web/friends-client.test.mjs
// starts it): a closed app's store is looked into by a client of its own, which finds what came
// since, once, without muted chats, nothing while Busy, and a friend who hosts once.
//
// Without php the end-to-end part is skipped.
// Run: node --experimental-default-type=module --test test/web/*.test.mjs

import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { HOSTING_KEY, MAX_LINES, checkOnce, keepHosting, noteFor, readHosting, sawHosting, summarize } from '../../web/js/friends/check.js';
import { FriendsClient, MUTE_FOREVER } from '../../web/js/friends/client.js';
import { tagFor } from '../../web/js/friends/push.js';
import { MemoryStore } from '../../web/js/friends/store.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..', '..');
const PHP = spawnSync('php', ['-v'], { stdio: 'ignore' }).status === 0;
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

/** localStorage as a page has it, in memory. */
class Storage {
  #m = new Map();
  getItem(k) {
    return this.#m.has(k) ? this.#m.get(k) : null;
  }
  setItem(k, v) {
    this.#m.set(k, String(v));
  }
}

const message = (chat, name, text, mention = false) => ({ kind: 'message', detail: { chat, name, text, mention } });

// ------------------------------------------------------------------ what a look tells

test('a notification says it as the page and the desktop do, one tag per chat', () => {
  assert.deepEqual(noteFor('message', { chat: 'F1', name: 'Mara', text: '  racing\n at 8? ' }, { group: '' }),
    { kind: 'message', chat: 'F1', tag: tagFor('message', 'F1'), title: 'Mara', body: 'racing at 8?', mention: false });
  assert.deepEqual(noteFor('message', { chat: 'G1', name: 'Mara', text: 'hi', mention: true }, { group: 'Friday racing', words: false }),
    { kind: 'message', chat: 'G1', tag: tagFor('message', 'G1'), title: 'Mara in Friday racing', body: 'New message', mention: true });
  assert.deepEqual(noteFor('request', { fp: 'F2', name: 'Noa' }),
    { kind: 'request', chat: '', tag: tagFor('request', ''), title: 'Friend request', body: 'Noa wants to be your friend.' });
  // A friend who hosts: a click opens the chat with them, as the desktop's tray does
  assert.deepEqual(noteFor('hosting', { fp: 'F3', name: 'Bob', title: 'Bob\'s room' }),
    { kind: 'hosting', chat: 'F3', tag: tagFor('hosting', 'F3'), title: 'Bob is hosting', body: 'Bob\'s room' });
  assert.equal(noteFor('hosting', { fp: 'F3', name: '' }).body, 'Join from the friends list.');
});

test('one notification per chat, its messages as lines, the newest last', () => {
  const events = [
    message('F1', 'Mara', 'one'),
    message('G1', 'Bob', 'in the group'),
    message('F1', 'Mara', 'two', true),
    ...Array.from({ length: 8 }, (_, i) => message('F1', 'Mara', `more ${i}`)),
  ];
  const { items } = summarize(events, { groupName: (chat) => (chat === 'G1' ? 'Friday racing' : '') });
  assert.equal(items.length, 2);
  const [mara, group] = items;
  assert.equal(mara.chat, 'F1');
  assert.equal(mara.count, 10);
  assert.equal(mara.lines.length, MAX_LINES);
  assert.equal(mara.lines.at(-1), 'more 7');
  assert.equal(mara.body, 'more 7');
  assert.equal(mara.mention, true, 'one of them named the player');
  assert.equal(group.title, 'Bob in Friday racing');
  assert.deepEqual(group.lines, ['in the group']);
});

test('requests and hosting: each once, and nothing while Busy', () => {
  const t0 = 1_000_000;
  const events = [
    { kind: 'request', detail: { fp: 'R1', name: 'Noa' } },
    { kind: 'request', detail: { fp: 'R2', name: 'Eli' } },
    { kind: 'hosting', detail: { fp: 'H1', name: 'Bob', title: 'Racing' } },
    { kind: 'hosting', detail: { fp: 'H2', name: 'Ann', title: '' } },
    { kind: 'looked', detail: {} },
    { kind: 'hosting', detail: { fp: '' } },
  ];
  const first = summarize(events, { hosting: { H2: t0 - 5 }, now: t0 });
  // Requests share one notification (the newest says it), as the page's do
  assert.deepEqual(first.items.map((i) => [i.kind, i.title, i.body]), [
    ['request', 'Friend request', 'Eli wants to be your friend.'],
    ['hosting', 'Bob is hosting', 'Racing'],
  ]);
  // Who hosts now is kept: Ann since the look before, Bob from now on
  assert.deepEqual(first.hosting, { H1: t0, H2: t0 - 5 });
  // The next look: Bob still hosts (told already), Ann stopped (forgotten, so told again next time)
  const second = summarize([{ kind: 'hosting', detail: { fp: 'H1', name: 'Bob' } }], { hosting: first.hosting, now: t0 + 1 });
  assert.deepEqual(second.items, []);
  assert.deepEqual(second.hosting, { H1: t0 });
  // Busy: nothing at all, but who hosts is still kept
  const busy = summarize([message('F1', 'Mara', 'hi'), ...events], { busy: true, now: t0 });
  assert.deepEqual(busy.items, []);
  assert.deepEqual(Object.keys(busy.hosting).sort(), ['H1', 'H2']);
});

test('who hosted at the last look, kept in the page\'s storage', () => {
  const s = new Storage();
  assert.deepEqual(readHosting(s), {});
  assert.deepEqual(readHosting(null), {});
  keepHosting(s, { A: 1 });
  assert.deepEqual(readHosting(s), { A: 1 });
  // Seen in the app itself: the background does not tell it again; once is enough
  sawHosting(s, 'B', 5);
  sawHosting(s, 'B', 9);
  sawHosting(s, '', 9);
  assert.deepEqual(readHosting(s), { A: 1, B: 5 });
  for (const bad of ['not json', '[1,2]', 'null', '7']) {
    s.setItem(HOSTING_KEY, bad);
    assert.deepEqual(readHosting(s), {}, bad);
  }
  // A storage that refuses: nothing kept, nothing thrown
  const refusing = { getItem() { throw new Error('no'); }, setItem() { throw new Error('no'); } };
  assert.deepEqual(readHosting(refusing), {});
  keepHosting(refusing, { A: 1 });
  sawHosting(refusing, 'A');
});

test('a look without friends here, or while the app\'s own Friends have them', async () => {
  const off = await checkOnce({ client: new FriendsClient({ timers: false }), store: new MemoryStore() });
  assert.deepEqual(off, { state: 'off', items: [], hosting: {}, news: 0 });
  // Another web view of the app holds the device's lock: it tells what comes itself
  const taken = new MemoryStore();
  taken.claim = async () => false;
  const elsewhere = await checkOnce({ client: new FriendsClient({ timers: false }), store: taken, hosting: { A: 1 } });
  assert.equal(elsewhere.state, 'elsewhere');
  assert.deepEqual(elsewhere.hosting, { A: 1 }, 'what was kept stays');
  const broken = new MemoryStore();
  broken.load = async () => {
    throw new Error('unreadable');
  };
  assert.equal((await checkOnce({ client: new FriendsClient({ timers: false }), store: broken })).state, 'unreadable');
});

test('the app\'s own Friends try again once a look lets go: what held them before is forgotten', async () => {
  // friendsapp.js: the panel found the look holding the friends, and sets its store again later
  const c = new FriendsClient({ timers: false });
  const held = new MemoryStore();
  held.claim = async () => false;
  await c.setStorage(held);
  assert.match(c.problem, /another tab/);
  assert.equal(c.enabled, false);
  await c.setStorage(new MemoryStore());
  assert.equal(c.problem, '', 'free now: no other tab any more');
  assert.equal(c.enabled, false, 'and friends were never on here');
  c.close();
});

// ------------------------------------------------------------------ against the friends server

const cleanup = [];
after(() => {
  for (const f of cleanup.reverse()) {
    try {
      f();
    } catch (e) {
      // gone already
    }
  }
});

function freePort() {
  return new Promise((resolve, reject) => {
    const s = net.createServer();
    s.on('error', reject);
    s.listen(0, '127.0.0.1', () => {
      const { port } = s.address();
      s.close(() => resolve(port));
    });
  });
}

async function friendsServer() {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'psrpt-friends-check-'));
  fs.mkdirSync(path.join(work, 'www'));
  fs.mkdirSync(path.join(work, 'data'));
  fs.copyFileSync(path.join(root, 'server', 'friends', 'psrpt_friends.php'), path.join(work, 'www', 'psrpt_friends.php'));
  const log = fs.openSync(path.join(work, 'php.log'), 'w');
  const port = await freePort();
  const proc = spawn('php', ['-S', `127.0.0.1:${port}`, '-t', path.join(work, 'www')], {
    env: { ...process.env, PSRPT_FRIENDS_DIR: path.join(work, 'data'), PSRPT_FRIENDS_IDENTITIES_PER_HOUR: '1000',
      PSRPT_FRIENDS_REQUESTS_PER_HOUR: '1000', PSRPT_FRIENDS_BUNDLES_PER_HOUR: '10000', PSRPT_FRIENDS_GROUP_CHANGES_PER_HOUR: '1000',
      PSRPT_FRIENDS_GROUPS_PER_HOUR: '1000', PSRPT_FRIENDS_CODE_LOOKUPS_PER_HOUR: '1000', PSRPT_FRIENDS_CODE_PUTS_PER_HOUR: '1000' },
    stdio: ['ignore', log, log],
  });
  cleanup.push(() => {
    proc.kill('SIGKILL');
    fs.closeSync(log);
    fs.rmSync(work, { recursive: true, force: true });
  });
  const url = `http://127.0.0.1:${port}/psrpt_friends.php`;
  for (let i = 0; i < 200; i++) {
    try {
      if ((await fetch(url)).ok) return url;
    } catch (e) {
      // not listening yet
    }
    await sleep(25);
  }
  throw new Error('the friends server did not start');
}

async function makeClient(url, name, store = new MemoryStore()) {
  const c = new FriendsClient({ timers: false });
  await c.setStorage(store);
  await c.setServer(url);
  await c.setProfile(name);
  await c.enable();
  return c;
}

const settle = (...clients) => Promise.all(clients.map((c) => c.idle()));

async function refresh(...clients) {
  for (const c of clients) {
    await c.refresh();
    await settle(...clients);
  }
}

async function befriend(x, y) {
  await x.sendRequest(y.link, '');
  await settle(x, y);
  await refresh(y);
  await y.accept(x.fingerprint);
  await settle(x, y);
  await refresh(x, y, x);
}

/** The app in the background: a look with a client of its own into what the app keeps. */
async function look(store, name, hosting = {}) {
  const client = new FriendsClient({ timers: false });
  const answer = await checkOnce({ client, store, name, hosting });
  client.close();
  return answer;
}

/** The app's own Friends, open for a moment (to mute a chat, say), then closed again. */
async function inApp(store, name, fn) {
  const c = new FriendsClient({ timers: false });
  await c.setStorage(store);
  await c.setProfile(name);
  await fn(c);
  await c.idle();
  c.close();
}

test('looks in the background: what came since, once each', async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const url = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const bobStore = new MemoryStore();
  const b = await makeClient(url, 'Bob', bobStore);
  const c = await makeClient(url, 'Carol');
  await settle(a, b, c);
  await befriend(a, b);
  await befriend(c, a);
  const fa = a.fingerprint;
  // Bob's app goes to the background: its own client stops
  b.close();

  await a.send(b.fingerprint, 'Racing at 8?');
  await a.send(b.fingerprint, 'Bring the wheel');
  await settle(a);
  const first = await look(bobStore, 'Bob');
  assert.equal(first.state, 'ok');
  assert.equal(first.items.length, 1);
  const [note] = first.items;
  assert.equal(note.kind, 'message');
  assert.equal(note.chat, fa);
  assert.equal(note.title, 'Alice');
  assert.deepEqual(note.lines, ['Racing at 8?', 'Bring the wheel']);
  assert.equal(note.count, 2);
  assert.equal(first.news, 2, 'unread, for the Friends button');
  // Taken: the next look finds nothing new
  assert.deepEqual((await look(bobStore, 'Bob')).items, []);

  // A group: its name in the title
  const gid = await a.createGroup('Friday racing', [b.fingerprint, c.fingerprint]);
  await settle(a);
  for (let round = 0; round < 3; round++) {
    await refresh(c, a);
    await look(bobStore, 'Bob');
  }
  await a.send(gid, 'Who brings snacks?');
  await settle(a);
  const inGroup = await look(bobStore, 'Bob');
  assert.deepEqual(inGroup.items.map((i) => [i.chat, i.title, i.body]), [[gid, 'Alice in Friday racing', 'Who brings snacks?']]);

  // Muted: nothing, unless a message names Bob
  await inApp(bobStore, 'Bob', (bob) => bob.setMute(fa, MUTE_FOREVER));
  await a.send(b.fingerprint, 'Muted words');
  await a.send(b.fingerprint, '@Bob look at this');
  await settle(a);
  const muted = await look(bobStore, 'Bob');
  assert.deepEqual(muted.items.map((i) => [i.body, i.mention]), [['@Bob look at this', true]]);

  // Busy: nothing at all; what came is read all the same (it shows in the app)
  await inApp(bobStore, 'Bob', async (bob) => {
    await bob.setMute(fa, 0);
    await bob.setMyState('busy');
  });
  await a.send(b.fingerprint, 'While you are busy');
  await settle(a);
  assert.deepEqual((await look(bobStore, 'Bob')).items, []);
  await inApp(bobStore, 'Bob', (bob) => bob.setMyState('online'));
  assert.deepEqual((await look(bobStore, 'Bob')).items, [], 'not told afterwards either');

  // A friend request
  const d = await makeClient(url, 'Dana');
  await settle(d);
  await inApp(bobStore, 'Bob', async (bob) => {
    await d.sendRequest(bob.link, 'Hi Bob');
  });
  await settle(d);
  const request = await look(bobStore, 'Bob');
  assert.deepEqual(request.items.map((i) => [i.kind, i.body]), [['request', 'Dana wants to be your friend.']]);

  // Alice hosts: told once, not again while she goes on hosting
  await a.setActivity('Playing on PS5', { invite: 'https://example.invalid/#r=room', title: 'Alice\'s room' });
  await settle(a);
  const hosting = await look(bobStore, 'Bob');
  assert.deepEqual(hosting.items.map((i) => [i.kind, i.chat, i.title, i.body]), [['hosting', fa, 'Alice is hosting', 'Alice\'s room']]);
  assert.ok(fa in hosting.hosting);
  const again = await look(bobStore, 'Bob', hosting.hosting);
  assert.deepEqual(again.items, []);
  // She stops; the next time she hosts, Bob hears it again
  await a.setActivity('', null);
  await settle(a);
  const stopped = await look(bobStore, 'Bob', again.hosting);
  assert.deepEqual(stopped.hosting, {});
  await a.setActivity('Playing on PS5', { invite: 'https://example.invalid/#r=room2', title: 'Again' });
  await settle(a);
  assert.deepEqual((await look(bobStore, 'Bob', stopped.hosting)).items.map((i) => i.body), ['Again']);

  // The app comes back while a look holds the friends: its own Friends take them once it is done
  const app = new FriendsClient({ timers: false });
  const held = new MemoryStore();
  held.claim = async () => false;
  await app.setStorage(held);
  assert.equal(app.enabled, false);
  await app.setStorage(bobStore);
  assert.equal(app.enabled, true);
  assert.equal(app.problem, '');
  app.close();

  a.close();
  c.close();
  d.close();
});
