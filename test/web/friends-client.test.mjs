// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's friends client (web/js/friends/client.js) end to end, as test/friends-client.cpp
// does it for the app's: clients with stores of their own against a real friends server
// (server/friends/psrpt_friends.php, started here with php -S on a free port and an empty data
// folder). Then the page and the app as friends: the app's client as a scripted peer
// (build/gui/friends-client-test --peer) answers a request and echoes messages.
//
// Without php, or without the built peer, those tests are skipped.
// Run: node --experimental-default-type=module --test test/web/*.test.mjs

import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';

import { base64UrlDecode, base64UrlEncode, hex } from '../../web/js/bytes.js';
import { chatHtml, withEmoji } from '../../web/js/friends/chattext.js';
import { FriendsClient, MUTE_FOREVER, cleanAnswers, cleanEmbed, cleanPlan, cleanReply, cleanRoom, fpsOf, friendsBundle, groupSigned,
  parseFriendLink } from '../../web/js/friends/client.js';
import * as fc from '../../web/js/friends/crypto.js';
import { readImageHead } from '../../web/js/imagecheck.js';
import { p256Public, publicFromPrivate } from '../../web/js/friends/p256.js';
import { IndexedDbStore, MemoryStore, WriteQueue } from '../../web/js/friends/store.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..', '..');
const PHP = spawnSync('php', ['-v'], { stdio: 'ignore' }).status === 0;
const PEER = path.join(root, 'build', 'gui', 'friends-client-test');
const HAVE_PEER = (() => {
  try {
    fs.accessSync(PEER, fs.constants.X_OK);
    return true;
  } catch (e) {
    return false;
  }
})();

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const b64 = base64UrlEncode;
const h = (s) => new Uint8Array((s.match(/../g) || []).map((x) => parseInt(x, 16)));

/** The card the server keeps for a fingerprint, read. */
async function serverCard(url, fp) {
  const answer = await (await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({ v: '1', op: 'card_get', fp }).toString() })).json();
  return answer.ok ? fc.decodeCard(base64UrlDecode(answer.card)) : null;
}

// ------------------------------------------------------------------ the friends server

const cleanup = [];
let serverStarted = null;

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

/** php -S with the server script and an empty data folder, once for the whole file. */
function friendsServer() {
  serverStarted ||= (async () => {
    const work = fs.mkdtempSync(path.join(os.tmpdir(), 'psrpt-friends-web-'));
    fs.mkdirSync(path.join(work, 'www'));
    fs.mkdirSync(path.join(work, 'data'));
    fs.copyFileSync(path.join(root, 'server', 'friends', 'psrpt_friends.php'), path.join(work, 'www', 'psrpt_friends.php'));
    const log = fs.openSync(path.join(work, 'php.log'), 'w');
    const port = await freePort();
    const proc = spawn('php', ['-S', `127.0.0.1:${port}`, '-t', path.join(work, 'www')], {
      // Every player here comes from one address: the limits per address an hour are raised
      env: { ...process.env, PSRPT_FRIENDS_DIR: path.join(work, 'data'), PSRPT_FRIENDS_IDENTITIES_PER_HOUR: '1000',
        PSRPT_FRIENDS_REQUESTS_PER_HOUR: '1000', PSRPT_FRIENDS_BUNDLES_PER_HOUR: '10000', PSRPT_FRIENDS_GROUP_CHANGES_PER_HOUR: '1000',
        PSRPT_FRIENDS_GROUPS_PER_HOUR: '1000', PSRPT_FRIENDS_LINKS_PER_HOUR: '1000', PSRPT_FRIENDS_REPORTS_PER_HOUR: '100',
        PSRPT_FRIENDS_CODE_LOOKUPS_PER_HOUR: '1000', PSRPT_FRIENDS_CODE_PUTS_PER_HOUR: '1000' },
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
        if ((await fetch(url)).ok) return { url, log: path.join(work, 'php.log'), www: path.join(work, 'www') };
      } catch (e) {
        // not listening yet
      }
      await sleep(25);
    }
    throw new Error('the friends server did not start');
  })();
  return serverStarted;
}

after(() => {
  for (const f of cleanup.reverse()) {
    try {
      f();
    } catch (e) {
      // gone already
    }
  }
});

// ------------------------------------------------------------------ helpers

/**
 * A memory store that remembers, of every state it was given, how far each sending chain had
 * got (the ratchet's own public key and its message number): a message may go out only once
 * its ratchet is stored past it.
 */
class RecordingStore extends MemoryStore {
  chains = new Map();

  async save(state) {
    await super.save(state);
    for (const entry of Object.values(state.sessions || {})) {
      for (const s of entry.s || []) {
        if (!s.r || !s.r.dhs) continue;
        const key = hex(s.r.dhs.pub);
        this.chains.set(key, Math.max(this.chains.get(key) ?? 0, s.r.ns));
      }
    }
  }
}

/** A fetch that checks every envelope against what the sender had stored before it went. */
function checkedFetch(store, early) {
  return async (url, init) => {
    const form = new URLSearchParams(init.body);
    const op = form.get('op');
    if (op === 'inbox_put' || op === 'request_put') {
      const e = fc.decodeEnvelope(base64UrlDecode(form.get('note')));
      if (!e || !((store.chains.get(hex(e.header.dh)) ?? 0) > e.header.n)) early.push(op);
    }
    return fetch(url, init);
  };
}

const early = [];

async function makeClient(url, name, store = new RecordingStore(), fetchOver = (f) => f) {
  const c = new FriendsClient({ timers: false, fetch: fetchOver(checkedFetch(store, early)) });
  c.store = store;
  await c.setStorage(store);
  await c.setServer(url);
  await c.setProfile(name);
  return c;
}

/** Until every client has nothing under way. */
function settle(...clients) {
  return Promise.all(clients.map((c) => c.idle()));
}

/** Asks the server again (each client in turn) and lets everything that follows finish. */
async function refresh(...clients) {
  for (const c of clients) {
    await c.refresh();
    await settle(...clients);
  }
}

/** x asks y, y says yes: friends on both sides. */
async function befriend(x, y) {
  await x.sendRequest(y.link, '');
  await settle(x, y);
  await refresh(y);
  await y.accept(x.fingerprint);
  await settle(x, y);
  await refresh(x, y, x);
  assert.equal(entry(x.friends, 'fp', y.fingerprint).fp, y.fingerprint);
  assert.equal(entry(y.friends, 'fp', x.fingerprint).fp, x.fingerprint);
}

function entry(list, key, value) {
  return list.find((x) => x[key] === value) || {};
}

function texts(c, chat, mine) {
  return c.messages(chat).filter((m) => (m.mine === true) === mine).map((m) => m.text);
}

async function until(what, check, ms = 30000) {
  const end = Date.now() + ms;
  for (;;) {
    if (await check()) return;
    if (Date.now() > end) throw new Error(`waited in vain for ${what}`);
    await sleep(200);
  }
}

// ------------------------------------------------------------------ the pieces

test('friend links as the app reads them', () => {
  const fp = 'AAECAwQFBgcICQoLDA0ODw';
  const lk = '_-7t7Ovq6ejn5uXk4-Lh4A';
  for (const link of [`psrpt://friend/${fp}.${lk}`, `https://crypto90.github.io/ControlTogether/#f=${fp}.${lk}`, ` ${fp}.${lk} `]) {
    const p = parseFriendLink(link);
    assert.ok(p, link);
    assert.equal(hex(p.fp), '000102030405060708090a0b0c0d0e0f');
    assert.equal(p.lk.length, 16);
    assert.equal(p.at, '');
  }
  const other = parseFriendLink(`psrpt://friend/${fp}.${lk}?at=https%3A%2F%2Fexample.org%2Ff.php`);
  assert.equal(other.at, 'https://example.org/f.php');
  assert.equal(parseFriendLink('not a link'), null);
  assert.equal(parseFriendLink(`psrpt://friend/${fp}`), null);
  assert.equal(parseFriendLink(`psrpt://friend/${fp}.AAAA`), null);
});

test('chat text as the app shows it', () => {
  assert.equal(withEmoji('gg :FIRE: :) a:)b <3'), 'gg 🔥 🙂 a:)b ❤️');
  assert.equal(chatHtml('<b>&"</b>\nsee https://example.org/a?b=1&c=2.'),
    '&lt;b&gt;&amp;&quot;&lt;/b&gt;<br>see <a href="https://example.org/a?b=1&amp;c=2" target="_blank" rel="noopener noreferrer">'
    + 'https://example.org/a?b=1&amp;c=2</a>.');
});

test('a room as friends see it: only what the app shows, each checked', () => {
  assert.deepEqual(cleanRoom({ title: 'no invite' }), {});
  assert.deepEqual(cleanRoom({ invite: 'javascript:alert(1)' }), {});
  assert.deepEqual(cleanRoom({
    invite: 'psrpt://join/abc', web: 'http://not-https.example', title: ' Friday\n racing ', host: 'x'.repeat(100), game: '',
    cover: 'https://image.api.playstation.com/vulcan/img/a.png', console: 'ps5', policy: 'open', control: 'turns',
    players: 3, max: 4, talk: true, secret: 1,
  }), {
    invite: 'psrpt://join/abc', title: 'Friday racing', host: 'x'.repeat(80), cover: 'https://image.api.playstation.com/vulcan/img/a.png',
    console: 'ps5', policy: 'open', control: 'turns', players: 3, max: 4, talk: true,
  });
  // Pictures from anywhere else, odd counts and unknown words go
  assert.deepEqual(cleanRoom({ invite: 'https://x.example/#r', cover: 'https://image.api.playstation.com.evil/x', console: 'switch',
    players: 5, max: 4 }), { invite: 'https://x.example/#r' });
  assert.deepEqual(cleanRoom({ invite: 'https://x.example/#r', players: 1.5, max: 4 }), { invite: 'https://x.example/#r' });
});

/** A real JPEG of 32 by 18 pixels (made with macOS sips), for link previews. */
const TINY_JPEG = '/9j/4AAQSkZJRgABAQAASABIAAD/4QCARXhpZgAATU0AKgAAAAgABAEaAAUAAAABAAAAPgEbAAUAAAABAAAARgEoAAMAAAABAAIAAIdpAAQAAAABAAAATgAAAAAAAABIAAAAAQAAAEgAAAABAAOgAQADAAAAAQABAACgAgAEAAAAAQAAACCgAwAEAAAAAQAAABIAAAAA/+0AOFBob3Rvc2hvcCAzLjAAOEJJTQQEAAAAAAAAOEJJTQQlAAAAAAAQ1B2M2Y8AsgTpgAmY7PhCfv/AABEIABIAIAMBIgACEQEDEQH/xAAfAAABBQEBAQEBAQAAAAAAAAAAAQIDBAUGBwgJCgv/xAC1EAACAQMDAgQDBQUEBAAAAX0BAgMABBEFEiExQQYTUWEHInEUMoGRoQgjQrHBFVLR8CQzYnKCCQoWFxgZGiUmJygpKjQ1Njc4OTpDREVGR0hJSlNUVVZXWFlaY2RlZmdoaWpzdHV2d3h5eoOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4eLj5OXm5+jp6vHy8/T19vf4+fr/xAAfAQADAQEBAQEBAQEBAAAAAAAAAQIDBAUGBwgJCgv/xAC1EQACAQIEBAMEBwUEBAABAncAAQIDEQQFITEGEkFRB2FxEyIygQgUQpGhscEJIzNS8BVictEKFiQ04SXxFxgZGiYnKCkqNTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqCg4SFhoeIiYqSk5SVlpeYmZqio6Slpqeoqaqys7S1tre4ubrCw8TFxsfIycrS09TV1tfY2dri4+Tl5ufo6ery8/T19vf4+fr/2wBDAAICAgICAgQCAgQGBAQEBggGBgYGCAoICAgICAoMCgoKCgoKDAwMDAwMDAwODg4ODg4QEBAQEBISEhISEhISEhL/2wBDAQMDAwUEBQgEBAgTDQsNExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExMTExP/3QAEAAL/2gAMAwEAAhEDEQA/AKVj2rtLHtXF2Pau0se1f13i+p8jxp9o7Sx7V2lj2ri7HtXaWPavmMX1P5J40+0f/9ClY9q7Sx7Vxdj2rtLHtX9d4vqfI8afaO0se1dpY9q4ux7V2lj2r5jF9T+SeNPtH//Z';

/** The JPEG with another size in its frame header (it still says JPEG, but would decode huge). */
function withJpegSize(base64, width, height) {
  const b = Uint8Array.from(atob(base64), (c) => c.charCodeAt(0));
  for (let i = 2; i + 8 < b.length;) {
    const marker = b[i + 1];
    if (marker === 0xc0 || marker === 0xc2) {
      b[i + 5] = height >> 8;
      b[i + 6] = height & 255;
      b[i + 7] = width >> 8;
      b[i + 8] = width & 255;
      break;
    }
    i += 2 + ((b[i + 2] << 8) | b[i + 3]);
  }
  return btoa(String.fromCharCode(...b));
}

test('a link preview as friends see it: the app\'s CleanEmbed', () => {
  assert.deepEqual(readImageHead(Uint8Array.from(atob(TINY_JPEG), (c) => c.charCodeAt(0))), { format: 'jpeg', width: 32, height: 18 });
  const text = 'Look https://example.org/track?id=1 !';
  const good = cleanEmbed({ url: 'https://example.org/track?id=1', site: ' Racing   club ', title: 'Friday\'s track',
    description: 'Twelve corners', image: TINY_JPEG, extra: 'dropped' }, text);
  assert.deepEqual(good, { url: 'https://example.org/track?id=1', site: 'Racing club', title: 'Friday\'s track',
    description: 'Twelve corners', image: TINY_JPEG });
  // Only for the link in the message: a preview never leads anywhere else
  assert.deepEqual(cleanEmbed({ url: 'https://evil.example/', title: 'Bank' }, text), {});
  assert.deepEqual(cleanEmbed({ url: 'javascript:alert(1)', title: 'x' }, 'javascript:alert(1)'), {});
  assert.deepEqual(cleanEmbed({ url: 'ftp://example.org/', title: 'x' }, 'ftp://example.org/'), {});
  assert.deepEqual(cleanEmbed('https://example.org/', text), {});
  // As the writer's app wrote it, percent-encoded
  assert.equal(cleanEmbed({ url: 'https://de.wikipedia.org/wiki/%C3%84', title: 'Ä' }, 'see https://de.wikipedia.org/wiki/Ä.').title, 'Ä');
  // Nothing to show but the link: no preview
  assert.deepEqual(cleanEmbed({ url: 'https://example.org/track?id=1' }, text), {});
  // Texts cut to their bytes, never inside a character
  const long = cleanEmbed({ url: 'https://example.org/track?id=1', title: '🔥'.repeat(40), site: 'x'.repeat(80) }, text);
  assert.equal(long.title, '🔥'.repeat(25));
  assert.equal(long.site, 'x'.repeat(48));
  // The picture: a small JPEG, its size from its header
  const noPicture = (image) => !('image' in cleanEmbed({ url: 'https://example.org/track?id=1', title: 't', image }, text));
  assert.ok(noPicture(withJpegSize(TINY_JPEG, 20000, 20000)));
  assert.ok(noPicture(withJpegSize(TINY_JPEG, 801, 10)));
  assert.ok(!noPicture(withJpegSize(TINY_JPEG, 800, 450)));
  assert.ok(noPicture(btoa('\x89PNG\r\n\x1a\n' + 'x'.repeat(100))));
  assert.ok(noPicture('not base64!'));
  assert.ok(noPicture(TINY_JPEG + 'A'.repeat(7000)));
  assert.ok(noPicture(btoa(String.fromCharCode(0xff, 0xd8, 0xff, 0xd9))));
});

test('plans, answers and fingerprint lists as the app takes them', () => {
  assert.equal(cleanPlan({ title: 'x' }), null);
  assert.equal(cleanPlan({ times: [] }), null);
  assert.deepEqual(cleanPlan({ title: '  Racing\n night ', times: [1, -5, 'x', 2.5, 3, 4, 5, 6, 7, 8, 9] }),
    { title: 'Racing night', times: [1, 2.5, 3, 4, 5, 6, 7, 8] });
  assert.equal(cleanPlan({ title: 'y'.repeat(90), times: [1] }).title.length, 80);
  assert.deepEqual(cleanAnswers([2, 1, 0, 5, -1, 1.5, 'x'], 8), [2, 1, 0, 2, 0, 0, 0, 0]);
  assert.deepEqual(cleanAnswers(null, 2), [0, 0]);
  const fp = 'AAECAwQFBgcICQoLDA0ODw';
  assert.deepEqual(fpsOf([fp, fp, 'short', 7, null, '_-7t7Ovq6ejn5uXk4-Lh4A']), [fp, '_-7t7Ovq6ejn5uXk4-Lh4A']);
});

test('what an admin signs for a group: lists in the order of their bytes', () => {
  const gid = new Uint8Array(16).fill(0x80);
  // In base64url text "_" sorts after "A"; as bytes 0xff... comes after 0x00...
  const low = base64UrlEncode(new Uint8Array(16));
  const high = base64UrlEncode(new Uint8Array(16).fill(0xff));
  const mid = base64UrlEncode(new Uint8Array(16).fill(0x7c));
  const a = groupSigned(gid, 3, 'Friday', 'all', [high, low, mid], [mid], []);
  const b = groupSigned(gid, 3, 'Friday', 'all', [mid, low, high], [mid], []);
  assert.deepEqual(a, b);
  const head = new TextEncoder().encode('psrpt group');
  assert.deepEqual(a.subarray(0, head.length), head);
  let at = head.length + 16;
  assert.deepEqual([...a.subarray(at, at + 4)], [0, 0, 0, 3]);
  at += 4;
  assert.deepEqual([...a.subarray(at, at + 2)], [0, 6]);
  at += 2 + 6;
  assert.equal(a[at], 1);
  assert.equal(a[at + 1], 3);
  assert.deepEqual(a.subarray(at + 2, at + 18), new Uint8Array(16));
  assert.deepEqual(a.subarray(at + 34, at + 50), new Uint8Array(16).fill(0xff));
  assert.notDeepEqual(groupSigned(gid, 3, 'Friday', 'admins', [low], [low], []), groupSigned(gid, 3, 'Friday', 'all', [low], [low], []));
});

test('the public key of a private key, computed and from WebCrypto alike', async () => {
  for (let i = 0; i < 3; i++) {
    const pair = await crypto.subtle.generateKey({ name: 'ECDH', namedCurve: 'P-256' }, true, ['deriveBits']);
    const jwk = await crypto.subtle.exportKey('jwk', pair.privateKey);
    const d = base64UrlDecode(jwk.d);
    const pub = new Uint8Array(await crypto.subtle.exportKey('raw', pair.publicKey));
    assert.deepEqual(p256Public(d), pub);
    assert.deepEqual(await publicFromPrivate(d), pub);
  }
  assert.equal(p256Public(new Uint8Array(32)), null);
  assert.equal(p256Public(new Uint8Array(32).fill(0xff)), null);
});

test('the store: copies, one write at a time, a save waits for a write after it', async () => {
  const memory = new MemoryStore();
  assert.equal(await memory.load(), null);
  const state = { a: 1, keys: new Map([['k', new Uint8Array([1])]]) };
  await memory.save(state);
  state.a = 2;
  assert.equal((await memory.load()).a, 1);
  await memory.clear();
  assert.equal(await memory.load(), null);

  // A slow store that notes when writes start and end
  const log = [];
  let running = 0;
  const slow = {
    async save(s) {
      running++;
      assert.equal(running, 1, 'two writes at once');
      log.push(`start ${s.n}`);
      await sleep(20);
      log.push(`end ${s.n}`);
      running--;
    },
    async clear() {
      log.push('clear');
    },
  };
  const live = { n: 0 };
  const queue = new WriteQueue(slow, () => ({ ...live }));
  live.n = 1;
  const first = queue.save();
  await sleep(5);
  // The first write is under way: these wait for one after it, together
  live.n = 2;
  const second = queue.save();
  live.n = 3;
  const third = queue.save();
  assert.notEqual(first, second);
  assert.equal(second, third, 'saves asked for while one waits share it');
  await first;
  assert.deepEqual(log, ['start 1', 'end 1']);
  await third;
  // The second write took the state as it was when it started
  assert.deepEqual(log, ['start 1', 'end 1', 'start 3', 'end 3']);
  // A clear comes after the save asked for before it, and a save after the clear after that
  live.n = 4;
  const saved = queue.save();
  const cleared = queue.clear();
  live.n = 5;
  await Promise.all([saved, cleared, queue.save()]);
  assert.deepEqual(log.slice(4), ['start 5', 'end 5', 'clear', 'start 5', 'end 5']);
});

test('a store another tab has is neither read nor written', async () => {
  const writes = [];
  const taken = {
    claim: async () => false,
    load: async () => {
      writes.push('load');
      return null;
    },
    save: async () => writes.push('save'),
    clear: async () => writes.push('clear'),
  };
  const c = new FriendsClient({ timers: false, fetch: () => Promise.reject(new Error('no network in this test')) });
  await c.setStorage(taken);
  assert.equal(c.problem, 'Friends are open in another tab of this browser.');
  await c.enable();
  await c.setMyState('away');
  assert.equal(await c.restoreBackup('PSRPT-BACKUP 1\nAAAA', 'correct horse battery'), false);
  assert.equal(await c.carryIn('{"identity":{}}'), false);
  await c.idle();
  assert.ok(!c.enabled);
  assert.deepEqual(writes, []);
});

const NO_NETWORK = { timers: false, fetch: () => Promise.reject(new Error('no network in this test')) };

/** A store that has friends, and cannot read them for a while: `broken` says whether it can. */
async function brokenStore() {
  const store = new MemoryStore();
  const c = new FriendsClient(NO_NETWORK);
  await c.setStorage(store);
  await c.enable();
  await c.idle();
  const fp = c.fingerprint;
  c.close();
  const load = store.load.bind(store);
  const save = store.save.bind(store);
  store.broken = true;
  store.saved = 0;
  store.load = async () => {
    if (store.broken) throw new Error('Internal error opening backing store');
    return load();
  };
  store.save = async (state) => {
    store.saved++;
    await save(state);
  };
  return { store, fp, stored: load };
}

test('friends that cannot be read are not written over, and are back once they can be', async () => {
  const { store, fp, stored } = await brokenStore();
  const other = new FriendsClient(NO_NETWORK);
  const otherStore = new MemoryStore();
  await other.setStorage(otherStore);
  await other.enable();
  const backup = await other.saveBackup('correct horse battery');
  const c = new FriendsClient(NO_NETWORK);
  await c.setStorage(store);
  assert.equal(c.unreadable, true);
  assert.match(c.problem, /cannot be read/);
  // Everything that would make an identity here, and every switch
  await c.enable();
  assert.equal(await c.restoreBackup(backup, 'correct horse battery'), false);
  assert.equal(await c.carryIn(JSON.stringify(await friendsBundle(await otherStore.load()))), false);
  await c.joinLink('controltogether://link/AAAAAAAAAAAAAAAAAAAAAA');
  assert.equal(c.linkState, '');
  await c.setMyState('away');
  await c.setShareOwned(false);
  await c.setReadReceipts(false);
  await c.disable();
  await c.idle();
  assert.equal(c.enabled, false);
  assert.equal(store.saved, 0);
  assert.equal((await stored()).fp, fp);
  // Still not: it says so again
  await c.readAgain();
  assert.equal(c.unreadable, true);
  store.broken = false;
  await c.readAgain();
  assert.equal(c.unreadable, false);
  assert.equal(c.problem, '');
  assert.equal(c.enabled, true);
  assert.equal(c.fingerprint, fp);
  assert.deepEqual(store.aside, []);
  c.close();
  other.close();
});

test('a store that is still being read takes no new identity', async () => {
  const { store, fp } = await brokenStore();
  store.broken = false;
  const { load } = store;
  let read;
  const slow = new Promise((resolve) => { read = resolve; });
  store.load = () => slow.then(load);
  const c = new FriendsClient(NO_NETWORK);
  const reading = c.setStorage(store);
  await c.enable();
  assert.equal(store.saved, 0);
  read();
  await reading;
  await c.idle();
  assert.equal(c.fingerprint, fp);
  c.close();
});

test('starting new puts the friends that cannot be read aside, and only then', async () => {
  const { store, fp } = await brokenStore();
  const putAside = store.putAside.bind(store);
  // The old ones cannot be kept: nothing is changed
  store.putAside = async () => {
    throw new Error('blocked');
  };
  const c = new FriendsClient(NO_NETWORK);
  await c.setStorage(store);
  await c.startNew();
  assert.equal(c.unreadable, true);
  await c.enable();
  assert.equal(c.enabled, false);
  // Put aside: the place is empty and can be read
  store.putAside = async () => {
    await putAside();
    store.broken = false;
  };
  await c.startNew();
  assert.equal(c.unreadable, false);
  assert.equal(c.enabled, false);
  assert.equal(store.saved, 0);
  await c.enable();
  await c.idle();
  assert.ok(c.enabled && c.fingerprint !== fp);
  assert.deepEqual(store.aside.map((s) => s.fp), [fp]);
  // Switched off, nothing stays behind
  await c.disable();
  assert.deepEqual(store.aside, []);
  assert.equal(await store.load(), null);
});

test('starting new keeps the friends if they can be read by now', async () => {
  const { store, fp } = await brokenStore();
  const c = new FriendsClient(NO_NETWORK);
  await c.setStorage(store);
  store.broken = false;
  await c.startNew();
  assert.equal(c.enabled, true);
  assert.equal(c.fingerprint, fp);
  assert.deepEqual(store.aside, []);
  c.close();
});

/** What plays the browser's IndexedDB: one database, its object stores by name, and connections that can be lost. */
function fakeIndexedDb() {
  const db = { version: 0, stores: new Map(), opened: 0, lost: false };
  const later = (f) => setImmediate(f);
  const storeOf = (names) => (name) => {
    assert.ok(names.includes(name) && db.stores.has(name), name);
    let own = name;
    const answer = (value) => {
      const r = { result: value };
      later(() => r.onsuccess && r.onsuccess());
      return r;
    };
    return {
      get name() { return own; },
      set name(to) {
        db.stores.set(to, db.stores.get(own));
        db.stores.delete(own);
        own = to;
      },
      get: (key) => answer(db.stores.get(own).get(key)),
      put: (value, key) => answer(db.stores.get(own).set(key, structuredClone(value)) && key),
      clear: () => answer(db.stores.get(own).clear()),
    };
  };
  db.open = (_, version) => {
    const request = {};
    later(() => {
      db.opened++;
      const connection = {
        lost: db.lost,
        version: db.version,
        get objectStoreNames() { return [...db.stores.keys()]; },
        createObjectStore: (name) => db.stores.set(name, new Map()),
        transaction: (names) => {
          if (connection.lost) throw new Error('Connection to Indexed Database server lost');
          const tx = { objectStore: storeOf([].concat(names)) };
          setTimeout(() => tx.oncomplete && tx.oncomplete(), 5);
          return tx;
        },
        close() {},
      };
      request.result = connection;
      const to = version || db.version || 1;
      if (to < db.version) {
        request.error = new Error('VersionError');
        request.onerror();
        return;
      }
      if (to > db.version) {
        db.version = connection.version = to;
        request.transaction = { objectStore: storeOf([...db.stores.keys()]), abort() {} };
        request.onupgradeneeded();
      }
      later(() => request.onsuccess());
    });
    return request;
  };
  return db;
}

test('the browser\'s store: a lost connection is opened anew, a broken record is renamed as it is', async (t) => {
  const db = fakeIndexedDb();
  globalThis.indexedDB = db;
  t.after(() => delete globalThis.indexedDB);
  const store = new IndexedDbStore('test');
  assert.equal(await store.load(), null, 'nothing there yet');
  await store.save({ fp: 'old' });
  assert.deepEqual(await store.load(), { fp: 'old' });
  store.close();
  // The connection is lost right away; the one after it is not
  db.lost = true;
  await assert.rejects(store.load(), /lost/);
  db.lost = false;
  assert.deepEqual(await store.load(), { fp: 'old' });
  // There, but as nothing: not the same as no friends
  db.stores.get('state').set('state', null);
  await assert.rejects(store.load(), /cannot be opened/);
  await store.putAside();
  assert.equal(await store.load(), null);
  await store.save({ fp: 'new' });
  const aside = [...db.stores.keys()].filter((name) => name !== 'state');
  assert.equal(aside.length, 1);
  assert.match(aside[0], /^state-unreadable-\d+$/);
  assert.equal(db.stores.get(aside[0]).get('state'), null, 'as it was');
  // The next page opens the database as it is now
  const next = new IndexedDbStore('test');
  assert.deepEqual(await next.load(), { fp: 'new' });
  await next.clear();
  assert.equal(await next.load(), null);
  assert.equal(db.stores.get(aside[0]).size, 0);
});

// ------------------------------------------------------------------ two browsers

test('two browsers: a request, statuses, chats, a second device, a new link, unfriending, blocking, a restart',
  { timeout: 240000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const a = await makeClient(url, 'Alice');
    const b = await makeClient(url, 'Bob');
    assert.ok(!a.enabled && a.link === '');

    // ---- on: an identity each, cards on the server
    await a.enable();
    await b.enable();
    await settle(a, b);
    assert.ok(a.enabled && b.enabled);
    assert.ok(a.online && b.online);
    assert.ok(a.link.startsWith('controltogether://friend/'));
    assert.ok(b.webLink.startsWith('https://play.controltogether.com/#f='));
    const fa = a.fingerprint;
    const fb = b.fingerprint;
    assert.ok(fa && fa !== fb);
    // A browser's card says so
    const card = await fc.decodeCard(base64UrlDecode((await a.store.load()).card));
    assert.deepEqual(card.devices.map((d) => d.kind), [2]);

    // ---- a link looked up shows the name behind it
    let looked = null;
    a.addEventListener('looked', (ev) => {
      looked = ev.detail;
    });
    await a.lookUp(b.link);
    assert.ok(looked.ok && looked.name === 'Bob' && looked.fp === fb);
    await a.lookUp('not a link');
    assert.ok(!looked.ok);
    assert.equal((await a.lookUp(a.link)).error, 'That is your own friend link.');
    // A link of the default server while this one is another
    const elsewhere = await a.lookUp(b.link.replace(/\?at=.*$/, ''));
    assert.ok(!elsewhere.ok && elsewhere.error.includes('another friends server'));

    // ---- friend codes: twelve digits for the link, shown once the server has them
    assert.match(a.friendCode, /^[0-9]{4} [0-9]{4} [0-9]{4}$/);
    assert.match(b.friendCode, /^[0-9]{4} [0-9]{4} [0-9]{4}$/);
    assert.notEqual(a.friendCode, b.friendCode);
    assert.equal(a.friendCode, fc.formatFriendCode(await fc.friendCode(h((await a.store.load()).lk))));
    const byCode = await a.lookUp(b.friendCode);
    assert.ok(byCode.ok && byCode.name === 'Bob' && byCode.fp === fb);
    assert.equal(byCode.link, b.link);
    assert.ok((await a.lookUp(b.friendCode.replaceAll(' ', '-'))).ok);
    // Still typing: nothing yet, and no error
    assert.deepEqual(await a.lookUp('1234 56'), { ok: false, fp: '', name: '', avatar: '', error: '', link: '' });
    assert.equal((await a.lookUp('1234 5678 9012 3')).error, 'A friend code has 12 digits.');
    assert.equal((await a.lookUp(a.friendCode)).error, 'That is your own friend code.');
    assert.equal((await a.lookUp('0000 0000 0001')).error, 'Nobody has this friend code. Check the digits with them.');
    assert.equal((await a.lookUp('not a link')).error, 'That is no friend code or link.');

    // ---- a request, and a yes
    let requestsSeen = 0;
    b.addEventListener('request', (ev) => {
      if (ev.detail.fp === fa && ev.detail.name === 'Alice') requestsSeen++;
    });
    // By the code, as typed
    await a.sendRequest(b.friendCode, 'Hi Bob, from the forum');
    await settle(a, b);
    const out = entry(a.requests, 'fp', fb);
    assert.ok(out.fp && !out.incoming && !out.unsent);
    assert.equal(out.name, 'Bob');
    await refresh(b);
    const incoming = entry(b.requests, 'fp', fa);
    assert.ok(incoming.incoming);
    assert.equal(incoming.name, 'Alice');
    assert.equal(incoming.text, 'Hi Bob, from the forum');
    assert.equal(requestsSeen, 1);
    await b.accept(fa);
    await settle(a, b);
    await refresh(a, b, a);
    assert.equal(b.requests.length, 0);
    assert.equal(a.requests.length, 0);
    assert.equal(entry(a.friends, 'fp', fb).name, 'Bob');
    assert.equal(entry(b.friends, 'fp', fa).name, 'Alice');
    // Both see the same safety code
    const safety = entry(a.friends, 'fp', fb).safety;
    assert.equal(safety.length, 29);
    assert.equal(safety, entry(b.friends, 'fp', fa).safety);

    // ---- statuses: what one does, the other sees
    let hosting = null;
    a.addEventListener('hosting', (ev) => {
      hosting = ev.detail;
    });
    await b.setActivity('Playing Astro Bot on PS5', { invite: 'https://example.invalid/#r=room', title: 'Bob\'s room' });
    await a.setMyState('busy');
    await a.setMyFree('free after 8');
    await settle(a, b);
    await refresh(a, b);
    let bob = entry(a.friends, 'fp', fb);
    // Online in a web browser
    assert.equal(bob.state, 'web');
    assert.equal(bob.activity, 'Playing Astro Bot on PS5');
    // Friends may join by default, so the room shows
    assert.equal(bob.room.title, 'Bob\'s room');
    assert.deepEqual(hosting, { fp: fb, name: 'Bob', title: 'Bob\'s room' });
    const alice = entry(b.friends, 'fp', fa);
    assert.equal(alice.state, 'busy');
    assert.equal(alice.free, 'free after 8');
    // The game hidden: the status stays, without it
    await b.setShowGame(false);
    await b.setFriendsJoin('never');
    await settle(b);
    await refresh(a);
    bob = entry(a.friends, 'fp', fb);
    assert.equal(bob.state, 'web');
    assert.equal(bob.activity, '');
    assert.equal(bob.room, null);

    // ---- chats, both ways, several in a row
    let messagesSeen = 0;
    b.addEventListener('message', (ev) => {
      if (ev.detail.chat === fa && ev.detail.name === 'Alice') messagesSeen++;
    });
    a.send(fb, 'Hello Bob');
    a.send(fb, 'Tonight at 8?');
    await settle(a);
    const sent = a.messages(fb);
    assert.equal(sent.length, 2);
    assert.equal(sent[1].state, 'sent');
    await refresh(b);
    assert.deepEqual(texts(b, fa, false), ['Hello Bob', 'Tonight at 8?']);
    assert.equal(messagesSeen, 2);
    assert.equal(b.unread, 2);
    assert.equal(entry(b.chats, 'id', fa).last, 'Tonight at 8?');
    await b.markRead(fa);
    assert.equal(b.unread, 0);
    b.send(fa, 'Yes!');
    b.send(fa, 'I\'ll host.');
    a.send(fb, 'Great');
    await settle(a, b);
    await refresh(a, b);
    assert.deepEqual(texts(a, fb, false), ['Yes!', 'I\'ll host.']);
    assert.equal(texts(b, fa, false).length, 3);
    assert.equal(texts(b, fa, false).at(-1), 'Great');
    // Emoji typed as text, and a link shown as one
    await a.send(fb, '  gg :fire: see https://example.org/x.  ');
    await settle(a);
    await refresh(b);
    const last = b.messages(fa).at(-1);
    assert.equal(last.text, 'gg 🔥 see https://example.org/x.');
    assert.ok(last.html.includes('<a href="https://example.org/x"'));
    assert.equal(last.name, 'Alice');
    // A join card, only with what the app shows; none without an invite
    await b.sendJoin(fa, { title: 'No invite' });
    await b.sendJoin(fa, { invite: 'https://example.invalid/#r=room', title: '  Bob\'s   room ', cover: 'https://tracker.example/x.png',
      players: 2, max: 4, extra: 'dropped' });
    await settle(b);
    await refresh(a);
    assert.deepEqual(a.messages(fb).at(-1).join, { invite: 'https://example.invalid/#r=room', title: 'Bob\'s room', players: 2, max: 4 });
    assert.equal(a.messages(fb).at(-1).text, 'Invites you to Bob\'s room');
    assert.equal(entry(a.chats, 'id', fb).last, 'Invites you to Bob\'s room');
    assert.equal(entry(b.chats, 'id', fa).last, 'You invited them to Bob\'s room');
    assert.ok(!texts(a, fb, false).includes('Invites you to No invite'));

    // A gift: Bob gives Alice a skin; the chat list and notifications say what it is, never the code
    assert.equal(await b.sendGift(fa, { code: 'nope', what: 'four' }), false);
    assert.equal(await b.sendGift('no-such-friend', { code: 'ABCD-EFGH-JKLM-NPQR', what: 'four' }), false);
    assert.equal(await b.sendGift(fa, { code: 'abcd efgh jklm npqr', what: 'skin:walnut', name: 'Walnut', design: 'neon', note: 'Happy holidays!' }), true);
    await settle(b);
    await refresh(a);
    const given = a.messages(fb).at(-1);
    assert.deepEqual(given.gift, { v: 1, code: 'ABCD-EFGH-JKLM-NPQR', what: 'skin:walnut', name: 'Walnut', design: 'neon', note: 'Happy holidays!' });
    assert.equal(given.giftOpened, false);
    assert.ok(given.text.includes('ABCD-EFGH-JKLM-NPQR'));
    assert.equal(entry(a.chats, 'id', fb).last, 'A gift for you: Walnut');
    assert.equal(entry(b.chats, 'id', fa).last, 'You gave a gift: Walnut');
    await a.sendGiftOpened(fb, given.id);
    await settle(a);
    await refresh(b);
    assert.equal(a.messages(fb).find((m) => m.id === given.id).giftOpened, true);
    assert.equal(b.messages(fa).find((m) => m.id === given.id).giftOpened, true);
    assert.equal(b.messages(fa).at(-1).text, '🎁 Opened your gift: Walnut');

    // ---- a second device of Alice, from a backup
    assert.equal(await a.saveBackup('short'), null);
    const backup = await a.saveBackup('correct horse battery');
    assert.ok(backup.startsWith('PSRPT-BACKUP 1\n'));
    const a2 = await makeClient(url, 'Alice');
    assert.equal(await a2.restoreBackup(backup, 'wrong horse battery'), false);
    assert.equal(await a2.restoreBackup(backup, 'correct horse battery'), true);
    assert.equal(a2.fingerprint, fa);
    assert.equal(a2.myState, 'busy');
    await settle(a, a2, b);
    // The same link key: the same friend code, put again from here
    assert.ok(a2.friendCode && a2.friendCode === a.friendCode);
    await refresh(b, a);
    assert.equal(entry(a2.friends, 'fp', fb).name, 'Bob');
    // Bob writes once: both of Alice's devices have it
    await b.send(fa, 'To both of you');
    await settle(b);
    await refresh(a, a2);
    assert.ok(texts(a, fb, false).includes('To both of you'));
    assert.ok(texts(a2, fb, false).includes('To both of you'));
    // The new device writes: Bob has it, the first device has it as its own
    await a2.send(fb, 'Now from my laptop');
    await settle(a2);
    await refresh(b, a);
    assert.ok(texts(b, fa, false).includes('Now from my laptop'));
    assert.ok(texts(a, fb, true).includes('Now from my laptop'));
    // And the first device's own messages reach the second one
    await a.send(fb, 'Back on the desktop');
    await settle(a);
    await refresh(a2, b);
    assert.ok(texts(a2, fb, true).includes('Back on the desktop'));
    assert.ok(texts(b, fa, false).includes('Back on the desktop'));
    // Settings go to the other device too: a friend marked as checked
    await a.setChecked(fb, true);
    await settle(a);
    await refresh(a2);
    assert.equal(entry(a2.friends, 'fp', fb).checked, true);

    // ---- read again after a restart
    {
      const again = new FriendsClient({ timers: false });
      await again.setServer(url);
      await again.setStorage(a.store);
      assert.ok(again.enabled);
      assert.equal(again.fingerprint, fa);
      assert.equal(entry(again.friends, 'fp', fb).name, 'Bob');
      assert.equal(again.messages(fb).length, a.messages(fb).length);
      assert.equal(again.myState, 'busy');
      // Gone before it asks the server: the store is the first device's
      again.close();
    }
    // What a browser keeps: the identity can be exported (backups), this device's keys cannot
    const kept = await a.store.load();
    assert.ok(kept.identity.iks.ecdsa instanceof CryptoKey && kept.identity.iks.ecdsa.extractable);
    assert.equal(kept.device.spk.ecdh.extractable, false);
    assert.equal(Object.values(kept.device.opks)[0].ecdh.extractable, false);

    // ---- a new link: the old one leads nowhere, the friends stay; a new friend code with it
    const oldLink = b.link;
    const oldCode = b.friendCode;
    await b.newLink();
    await settle(b);
    assert.notEqual(b.link, oldLink);
    assert.ok(b.friendCode && b.friendCode !== oldCode);
    // Asked anew (Alice's second device never looked it up): the server has it no more
    assert.equal((await a2.lookUp(oldCode)).error, 'Nobody has this friend code. Check the digits with them.');
    assert.ok(!(await a.lookUp(oldCode)).ok);
    const newCode = await a2.lookUp(b.friendCode);
    assert.ok(newCode.ok && newCode.name === 'Bob' && newCode.link === b.link);
    await a.lookUp(oldLink);
    assert.ok(!looked.ok);
    await a.lookUp(b.link);
    assert.ok(looked.ok && looked.name === 'Bob');
    await refresh(a);
    assert.ok(entry(a.friends, 'fp', fb).fp);

    // ---- unfriending: gone on both sides, and on Alice's second device
    await b.unfriend(fa);
    await settle(b);
    await refresh(a, a2);
    assert.equal(b.friends.length, 0);
    assert.equal(a.friends.length, 0);
    assert.equal(a2.friends.length, 0);

    // ---- blocking: a new request comes, Bob blocks, the next one never shows
    await a.sendRequest(b.link, 'Sorry, again?');
    await settle(a);
    await refresh(b);
    assert.ok(entry(b.requests, 'fp', fa).incoming);
    await b.block(fa);
    await settle(b);
    assert.equal(b.requests.length, 0);
    assert.deepEqual(b.blocked.map((x) => x.fp), [fa]);
    await a.decline(fb);
    await a.sendRequest(b.link, 'Please?');
    await settle(a);
    await refresh(b);
    assert.equal(b.requests.length, 0);
    assert.equal(b.friends.length, 0);
    // Sent once more (on this server): it goes out, and still never shows
    await a.resendRequest(fb);
    await settle(a);
    assert.ok(entry(a.requests, 'fp', fb).fp && !entry(a.requests, 'fp', fb).unsent);
    await refresh(b);
    assert.equal(b.requests.length, 0);
    await b.unblock(fa);
    assert.equal(b.blocked.length, 0);

    // ---- off: nothing left in the store
    await a2.disable();
    assert.ok(!a2.enabled);
    assert.equal(a2.friends.length, 0);
    assert.equal(await a2.store.load(), null);

    // ---- every envelope went out after its ratchet was stored
    assert.deepEqual(early, []);
  });

test('a friend\'s controller: on the card from the start, there at once when it changes, gone when taken away',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const a = await makeClient(url, 'Alice');
    const b = await makeClient(url, 'Bob');
    // Chosen before friends are on: on the first card
    await a.setPad({ kind: 'colour', colour: 'PS5 (cosmic red)', shape: 'ds', junk: 1 });
    await a.enable();
    await b.enable();
    await settle(a, b);
    await befriend(a, b);
    assert.deepEqual(entry(b.friends, 'fp', a.fingerprint).pad, { kind: 'colour', colour: 'PS5 (cosmic red)', shape: 'ds' });
    assert.equal(entry(a.friends, 'fp', b.fingerprint).pad, null);
    // A change: a note to the friends, who fetch the card again
    await a.setPad({ kind: 'skin', id: 'night-drive', shape: 'xb' });
    await settle(a, b);
    await until('Bob sees the skin', async () => {
      await refresh(b);
      return entry(b.friends, 'fp', a.fingerprint).pad?.kind === 'skin';
    });
    assert.deepEqual(entry(b.friends, 'fp', a.fingerprint).pad, { kind: 'skin', id: 'night-drive', shape: 'xb' });
    // Kept with the friend: there after a restart of Bob's client too
    const b2 = new FriendsClient({ timers: false });
    await b2.setStorage(b.store);
    await b2.setServer(url);
    assert.deepEqual(entry(b2.friends, 'fp', a.fingerprint).pad, { kind: 'skin', id: 'night-drive', shape: 'xb' });
    b2.close();
    // Taken away
    await a.setPad(null);
    await settle(a, b);
    await until('Bob sees none', async () => {
      await refresh(b);
      return entry(b.friends, 'fp', a.fingerprint).pad === null;
    });
    a.close();
    b.close();
  });

test('what a friend owns: told on becoming friends and when it changes, junk left out, forgotten once switched off',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const a = await makeClient(url, 'Alice');
    const b = await makeClient(url, 'Bob');
    // Known before friends: told with the friends key
    await a.setOwned({ items: ['skin:walnut', 'look:ember', 'Bad Item', 'hat:red', 'plate:aurora'], all: false });
    await a.enable();
    await b.enable();
    await settle(a, b);
    await befriend(a, b);
    await until('Bob knows what Alice owns', async () => {
      await refresh(b);
      return !!entry(b.friends, 'fp', a.fingerprint).owned;
    });
    assert.deepEqual(entry(b.friends, 'fp', a.fingerprint).owned, { items: ['look:ember', 'plate:aurora', 'skin:walnut'], all: false });
    assert.equal(entry(a.friends, 'fp', b.fingerprint).owned, null, 'Bob\'s browser owns nothing it could tell');
    // A change: told again
    await a.setOwned({ items: ['skin:walnut', 'look:ember', 'plate:aurora', 'emotes:neon'], all: true });
    await settle(a, b);
    await until('Bob sees the change', async () => {
      await refresh(b);
      return entry(b.friends, 'fp', a.fingerprint).owned?.all === true;
    });
    assert.ok(entry(b.friends, 'fp', a.fingerprint).owned.items.includes('emotes:neon'));
    // Switched off: the friends forget it
    assert.equal(a.shareOwned, true);
    await a.setShareOwned(false);
    assert.equal(a.shareOwned, false);
    await settle(a, b);
    await until('Bob forgot it', async () => {
      await refresh(b);
      return entry(b.friends, 'fp', a.fingerprint).owned === null;
    });
    a.close();
    b.close();
  });

test('a friend\'s nameplate, and Bring your friends: the invite on the card, who came, time played, one vouch',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const nova = await makeClient(url, 'Nova');
    const leo = await makeClient(url, 'Leo');
    await nova.setPlate('aurora');
    await nova.setInvite('k7m2p9x4qa');
    await nova.setInvite('not an invite');
    await nova.setInvite('k7m2p9x4qa');
    await nova.enable();
    await leo.enable();
    await settle(nova, leo);
    // Leo is new here and adds Nova with her link: he came through her, and she learns it
    await befriend(leo, nova);
    assert.equal(entry(leo.friends, 'fp', nova.fingerprint).plate, 'aurora');
    assert.equal(entry(nova.friends, 'fp', leo.fingerprint).plate, '');
    assert.deepEqual(leo.bring.came, { fp: nova.fingerprint, name: 'Nova', r: 'k7m2p9x4qa', minutes: 0, vouched: false });
    assert.deepEqual(nova.bring.brought.map((f) => [f.name, f.minutes, f.done]), [['Leo', 0, false]]);
    // Playing together: counted for both, by the names in the session
    const vouches = [];
    leo.addEventListener('vouch', (e) => vouches.push(e.detail));
    for (let i = 0; i < 39; i++) {
      await leo.played(['Nova', 'Mia'], 30000);
      await nova.played(['Leo'], 30000);
    }
    assert.equal(leo.bring.came.minutes, 19);
    assert.equal(vouches.length, 0);
    await leo.played(['Mia'], 30000);
    assert.equal(leo.bring.came.minutes, 19, 'not without Nova');
    await leo.played(['Nova'], 30000);
    await nova.played(['Leo'], 30000);
    assert.deepEqual(vouches, [{ fp: nova.fingerprint, r: 'k7m2p9x4qa' }]);
    assert.deepEqual(nova.bring.brought.map((f) => [f.minutes, f.done]), [[20, true]]);
    // Until the app has vouched, asked again with more time; then never
    await leo.played(['Nova'], 30000);
    assert.equal(vouches.length, 2);
    await leo.vouched(nova.fingerprint);
    await leo.played(['Nova'], 30000);
    assert.equal(vouches.length, 2);
    assert.equal(leo.bring.came.vouched, true);
    // Not new any more: a third one's invite brings nothing
    const mia = await makeClient(url, 'Mia');
    await mia.setInvite('a2b3c4d5e6');
    await mia.enable();
    await settle(mia, leo);
    await befriend(leo, mia);
    assert.equal(leo.bring.came.fp, nova.fingerprint);
    assert.deepEqual(mia.bring.brought, []);
    nova.close();
    leo.close();
    mia.close();
  });

test('a friend\'s picture: shown only when it is one of a sane size, in a look-up, a request and the list',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const samples = JSON.parse(fs.readFileSync(path.join(here, 'image-vectors.json'), 'utf8')).pictures;
    const picture = (name) => Uint8Array.from(Buffer.from(samples.find((p) => p.name === name).hex, 'hex'));
    const b = await makeClient(url, 'Bob');
    await b.enable();
    for (const [name, mime] of [['a player\'s picture', 'jpeg'], ['a PNG', 'png'], ['a WebP too wide, kind \'L\'', ''], ['an SVG', '']]) {
      const a = await makeClient(url, 'Alice');
      await a.setProfile('Alice', picture(name));
      await a.enable();
      await settle(a, b);
      const shown = mime ? `data:image/${mime};base64,${Buffer.from(picture(name)).toString('base64')}` : '';
      const looked = await b.lookUp(a.link);
      assert.deepEqual([looked.name, looked.avatar], ['Alice', shown], name);
      await a.sendRequest(b.link, 'hi');
      await settle(a, b);
      await refresh(b);
      const asks = entry(b.requests, 'fp', a.fingerprint);
      assert.deepEqual([asks.name, asks.avatar], ['Alice', shown], name);
      await b.accept(a.fingerprint);
      await settle(a, b);
      await refresh(a, b);
      assert.equal(entry(b.friends, 'fp', a.fingerprint).avatar, shown, name);
      a.close();
    }
    // One kept from before is looked at as well
    const state = await b.store.load();
    const [fp] = Object.keys(state.friends);
    state.friends[fp].avatar = Buffer.from(picture('a PNG too high')).toString('base64');
    await b.store.save(state);
    const later = new FriendsClient({ timers: false });
    await later.setStorage(b.store);
    assert.equal(entry(later.friends, 'fp', fp).avatar, '');
    later.close();
    b.close();
  });

test('friend codes: the next one when another identity has it, none from a server that does not know them, gone when switched off',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    /** A fetch that answers code_put and code_get itself, as the test asks (null: the server's answer). */
    const answering = (answer) => async (to, init) => {
      const op = new URLSearchParams(init.body).get('op');
      const own = answer(op, new URLSearchParams(init.body));
      return own ? new Response(JSON.stringify({ poll: 30000, ...own }), { status: 200 }) : fetch(to, init);
    };

    // The first code of the link key is another identity's: the second one goes up and shows
    let refused = 0;
    const e = new FriendsClient({ timers: false, fetch: answering((op, form) => {
      if (op !== 'code_put' || !form.get('alias') || refused) return null;
      refused++;
      return { ok: false, error: 'box_taken' };
    }) });
    e.store = new MemoryStore();
    await e.setStorage(e.store);
    await e.setServer(url);
    await e.setProfile('Eve');
    await e.enable();
    await settle(e);
    const lk = h((await e.store.load()).lk);
    assert.equal(refused, 1);
    assert.equal(e.friendCode, fc.formatFriendCode(await fc.friendCode(lk, 1)));
    const f = await makeClient(url, 'Finn');
    await f.enable();
    await settle(f);
    const found = await f.lookUp(e.friendCode);
    assert.ok(found.ok && found.name === 'Eve' && found.fp === e.fingerprint);
    // Restarted, it keeps the second code and puts nothing again for days
    let puts = 0;
    const again = new FriendsClient({ timers: false, fetch: answering((op) => {
      if (op === 'code_put') puts++;
      return null;
    }) });
    await again.setServer(url);
    await again.setStorage(e.store);
    await again.refresh();
    await settle(again);
    assert.equal(again.friendCode, e.friendCode);
    assert.equal(puts, 0);
    again.close();

    // A server that does not know friend codes yet: no code shown, and a code typed says so
    const old = new FriendsClient({ timers: false, fetch: answering((op) => (op === 'code_put' || op === 'code_get'
      ? { ok: false, error: 'unknown_op' } : null)) });
    old.store = new MemoryStore();
    await old.setStorage(old.store);
    await old.setServer(url);
    await old.setProfile('Olga');
    await old.enable();
    await settle(old);
    assert.ok(old.enabled && old.link);
    assert.equal(old.friendCode, '');
    assert.equal((await old.lookUp(f.friendCode)).error, 'This friends server does not know friend codes yet. Use their friend link.');
    old.close();

    // Switched off on its only device: the code goes from the server
    const code = f.friendCode;
    assert.ok(code);
    await f.disable();
    await settle(f);
    assert.equal((await e.lookUp(code)).error, 'Nobody has this friend code. Check the digits with them.');
    e.close();
  });

// ------------------------------------------------------------------ more of what the app does

test('read receipts, statuses kept in boxes, invisible, long texts, junk in the request box', { timeout: 180000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  // Bob's requests to the server are watched: what his request box answers
  const boxAnswers = [];
  const bobStore = new RecordingStore();
  const b = new FriendsClient({ timers: false, fetch: async (address, init) => {
    const reply = await checkedFetch(bobStore, early)(address, init);
    const form = new URLSearchParams(init.body);
    if (form.get('op') === 'inbox_get' && form.has('box')) boxAnswers.push(JSON.parse(await reply.clone().text()));
    if (form.get('op') === 'status_put' || form.get('op') === 'status_get') boxAnswers.push({ op: form.get('op'), form: Object.fromEntries(form) });
    return reply;
  } });
  b.store = bobStore;
  await b.setStorage(bobStore);
  await b.setServer(url);
  await b.setProfile('Bob');
  await a.enable();
  await b.enable();
  await settle(a, b);
  await befriend(a, b);
  const fa = a.fingerprint;
  const fb = b.fingerprint;

  // ---- statuses under boxes only friends can name, today's and yesterday's asked for
  await refresh(b);
  const put = boxAnswers.filter((x) => x.op === 'status_put').at(-1);
  assert.ok(put.form.box && put.form.box.length === 22 && put.form.note);
  const asked = boxAnswers.filter((x) => x.op === 'status_get').at(-1);
  assert.equal(asked.form.boxes.split(',').length, 2);
  assert.ok(!asked.form.fps, 'no fingerprints asked for');
  assert.equal(entry(b.friends, 'fp', fa).state, 'web');
  // Invisible: the note goes at once, Alice looks offline
  await a.setMyState('invisible');
  await settle(a);
  await refresh(b);
  assert.equal(entry(b.friends, 'fp', fa).state, 'offline');
  await a.setMyState('online');
  await settle(a);
  await refresh(b);
  assert.equal(entry(b.friends, 'fp', fa).state, 'web');

  // ---- read receipts: "Read" under one's own messages once the friend has read them
  const a2 = await makeClient(url, 'Alice');
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a, a2, b);
  await refresh(b, a, a2);
  await a.send(fb, 'Read me');
  await settle(a);
  await refresh(b, a2);
  assert.equal(a.messages(fb).at(-1).read, false);
  assert.equal(b.unread, 1);
  await b.markRead(fa);
  await settle(b);
  await refresh(a, a2);
  assert.equal(a.messages(fb).at(-1).read, true);
  assert.equal(a2.messages(fb).at(-1).read, true);
  // Read on one device: read on the other too
  await b.send(fa, 'Got it');
  await settle(b);
  await refresh(a, a2);
  assert.equal(entry(a2.chats, 'id', fb).unread, 1);
  await a.markRead(fb);
  await settle(a);
  await refresh(a2, b);
  assert.equal(entry(a2.chats, 'id', fb).unread, 0);
  assert.equal(b.messages(fa).at(-1).read, true);
  // Off: none sent and none shown, but the own devices still hear what was read
  await a.setReadReceipts(false);
  assert.equal(a.readReceipts, false);
  assert.ok(!('read' in a.messages(fb).at(-1)));
  await b.send(fa, 'And this?');
  await settle(b);
  await refresh(a, a2);
  await a.markRead(fb);
  await settle(a);
  await refresh(a2, b);
  assert.equal(entry(a2.chats, 'id', fb).unread, 0);
  assert.equal(b.messages(fa).at(-1).read, false);
  await a.setReadReceipts(true);

  // ---- a text is at most 3500 bytes of UTF-8, cut between characters
  await a.send(fb, 'é'.repeat(3000));
  await settle(a);
  await refresh(b);
  const long = b.messages(fa).at(-1).text;
  assert.equal(long, 'é'.repeat(1750));
  assert.equal(a.messages(fb).at(-1).state, 'sent');

  // ---- a request box full of notes nobody can open is emptied (their senders have no card)
  const bobDevice = b.devices.find((d) => d.me);
  assert.ok(bobDevice && bobDevice.kind === 2);
  const box = b64(await fc.requestBox(parseFriendLink(b.link).lk));
  const stranger = await fc.generateKeyPair({ usage: 'ecdh' });
  const junk = fc.encodeEnvelope({ kind: 1, fromFp: crypto.getRandomValues(new Uint8Array(16)), fromDevice: new Uint8Array(8),
    toDevice: h(bobDevice.id), ek: stranger.pub, spkId: 1, opkId: 0, header: { dh: stranger.pub, pn: 0, n: 0 }, sealed: new Uint8Array(40) });
  const putJunk = await (await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({ v: '1', op: 'request_put', box, note: b64(junk) }).toString() })).json();
  assert.equal(putJunk.ok, true);
  boxAnswers.length = 0;
  await refresh(b);
  await refresh(b);
  const seen = boxAnswers.filter((x) => Array.isArray(x.notes));
  assert.equal(seen[0].notes.length, 1);
  assert.equal(seen.at(-1).notes.length, 0);
  assert.equal(b.requests.length, 0);

  // ---- the own devices, from the card; one taken off
  await refresh(a);
  await settle(a, a2);
  const devices = a.devices;
  assert.equal(devices.length, 2);
  assert.equal(devices.filter((d) => d.me).length, 1);
  assert.ok(devices.every((d) => d.kind === 2 && /^[0-9a-f]{16}$/.test(d.id)));
  const other = devices.find((d) => !d.me);
  await a.removeDevice(other.id);
  await settle(a);
  assert.deepEqual(a.devices.map((d) => d.id), devices.filter((d) => d.me).map((d) => d.id));
  // Bob's next message goes to that one device only
  await b.send(fa, 'Only one of you now');
  await settle(b);
  await refresh(a, a2);
  assert.ok(texts(a, fb, false).includes('Only one of you now'));
  assert.ok(!texts(a2, fb, false).includes('Only one of you now'));

  assert.equal((await serverCard(url, fa)).devices.length, 1);

  // ---- off: at once for the player, then nothing left (the last device stays on the card: a card has one at least)
  const off = a.disable();
  assert.ok(!a.enabled && a.friends.length === 0 && a.chats.length === 0 && a.devices.length === 0 && a.fingerprint === '');
  await off;
  assert.equal(await a.store.load(), null);
  a2.close();
  b.close();
  assert.deepEqual(early, []);
});

test('the page\'s two addresses: the old one\'s window hands over, the new one is one more device, both go on',
  { timeout: 180000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    // Alice at the old address, Bob her friend
    const a = await makeClient(url, 'Alice');
    const b = await makeClient(url, 'Bob');
    assert.equal(await friendsBundle({}), null);
    await a.enable();
    await b.enable();
    await settle(a, b);
    await befriend(a, b);
    const fa = a.fingerprint;
    const fb = b.fingerprint;
    await a.send(fb, 'Before the move');
    await settle(a);
    await refresh(b);
    await a.setMyState('away');
    await settle(a);

    // ---- the window at the old address: only what is stored there, read as carry.html reads it
    const stored = await a.store.load();
    const json = JSON.stringify(await friendsBundle(stored));
    const bundle = JSON.parse(json);
    // This device's keys and conversations stay at the old address; the identity comes as hex, as in a backup
    for (const k of ['device', 'sessions', 'bundle_opks', 'code']) assert.ok(!(k in bundle), k);
    assert.match(bundle.identity.iks, /^[0-9a-f]{64}$/);
    assert.match(bundle.identity.ikd, /^[0-9a-f]{64}$/);
    assert.equal(bundle.settings.state, 'away');
    assert.equal(bundle.fp, fa);
    // The old address's store as it was: reading changed nothing
    assert.deepEqual(Object.keys(await a.store.load()).sort(), Object.keys(stored).sort());

    // ---- the new address, friends off there
    const a2 = await makeClient(url, 'Alice');
    assert.equal(await a2.carryIn('not json'), false);
    assert.equal(await a2.carryIn(JSON.stringify({ ...bundle, identity: { iks: '00', ikd: '00' } })), false);
    // Keys of another identity than the one the bundle names
    assert.equal(await a2.carryIn(JSON.stringify({ ...bundle, fp: fb })), false);
    assert.ok(!a2.enabled);
    assert.equal(await a2.carryIn(json), true);
    assert.ok(a2.enabled);
    assert.equal(a2.fingerprint, fa);
    assert.equal(a2.myState, 'away');
    assert.equal(entry(a2.friends, 'fp', fb).name, 'Bob');
    assert.ok(texts(a2, fb, true).includes('Before the move'));
    // Not over friends that are on: one identity per device; a second try changes nothing
    assert.equal(await a2.carryIn(json), false);
    await settle(a, a2, b);
    // A device of its own, with its own keys, not exportable
    const kept2 = await a2.store.load();
    assert.notEqual(kept2.device.id, stored.device.id);
    assert.equal(kept2.device.spk.ecdh.extractable, false);
    assert.equal(Object.values(kept2.device.opks)[0].ecdh.extractable, false);
    assert.ok(a2.friendCode && a2.friendCode === a.friendCode);
    // Both browsers on the identity's card, this one as itself
    assert.deepEqual(a2.devices.map((d) => [d.kind, !!d.me]).sort(), [[2, false], [2, true]]);

    // ---- both addresses go on: Bob reaches both, each one reaches Bob and the other
    await refresh(b, a);
    await b.send(fa, 'Welcome at the new address');
    await settle(b);
    await refresh(a, a2);
    assert.ok(texts(a, fb, false).includes('Welcome at the new address'));
    assert.ok(texts(a2, fb, false).includes('Welcome at the new address'));
    await a2.send(fb, 'From the new address');
    await settle(a2);
    await refresh(b, a);
    assert.ok(texts(b, fa, false).includes('From the new address'));
    assert.ok(texts(a, fb, true).includes('From the new address'));
    await a.send(fb, 'Still at the old one');
    await settle(a);
    await refresh(b, a2);
    assert.ok(texts(b, fa, false).includes('Still at the old one'));
    assert.ok(texts(a2, fb, true).includes('Still at the old one'));
    // The old address is still the device it was
    assert.equal((await a.store.load()).device.id, stored.device.id);
    for (const c of [a, a2, b]) c.close();
  });

test('linking another browser: the link, the same six digits on both, the friends over', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob');
  await a.enable();
  await b.enable();
  await settle(a, b);
  await befriend(a, b);
  await a.send(b.fingerprint, 'Before the new device');
  await settle(a);

  // A link that is none fails at once
  const none = await makeClient(url, 'Nobody');
  await none.joinLink('not a link');
  assert.equal(none.linkState, 'failed');
  assert.ok(!none.enabled);
  none.close();

  const n = await makeClient(url, 'Alice');
  await a.startLinking();
  assert.equal(a.linkState, 'waiting');
  assert.ok(a.linkText.startsWith('controltogether://link/') && a.linkText.includes('?at='));
  await n.joinLink(a.linkText);
  await until('the six digits on both', () => a.linkState === 'code' && n.linkState === 'code', 30000);
  assert.match(a.linkCode, /^\d{3} \d{3}$/);
  assert.equal(n.linkCode, a.linkCode);
  // Only the device that has the friends sends them
  await n.confirmLinking();
  assert.equal(n.linkState, 'code');
  await a.confirmLinking();
  await until('linked', () => n.linkState === 'done', 30000);
  assert.equal(a.linkState, 'done');
  assert.ok(n.enabled);
  assert.equal(n.fingerprint, a.fingerprint);
  assert.equal(entry(n.friends, 'fp', b.fingerprint).name, 'Bob');
  assert.ok(texts(n, b.fingerprint, true).includes('Before the new device'));
  await settle(a, n);
  // Bob hears of the new device (its card changed) before he writes
  await refresh(b, n, a);
  assert.equal(n.devices.length, 2);
  assert.equal(n.devices.filter((d) => d.me).length, 1);
  // Bob writes once: the new device has it too
  await b.send(a.fingerprint, 'Hello new device');
  await settle(b);
  await refresh(a, n);
  assert.ok(texts(n, b.fingerprint, false).includes('Hello new device'));
  assert.ok(texts(a, b.fingerprint, false).includes('Hello new device'));
  a.cancelLinking();
  n.cancelLinking();
  assert.equal(a.linkState, '');
  // Off on the new device: it leaves the card first, so that friends stop writing to it
  assert.equal((await serverCard(url, a.fingerprint)).devices.length, 2);
  await n.disable();
  assert.deepEqual((await serverCard(url, a.fingerprint)).devices.map((d) => hex(d.id)), a.devices.filter((d) => d.me).map((d) => d.id));
  a.close();
  b.close();
  n.close();
});

test('what a reply carries, as received: only well-formed, the quote on one line and short', () => {
  assert.deepEqual(cleanReply({ reply: 'abc', quote: { from: 'Zm9v', text: 'Hello\n  there\t!' } }),
    { reply: 'abc', quote: { from: 'Zm9v', text: 'Hello there !' } });
  // The reply only as a string of at most 64 characters
  assert.deepEqual(cleanReply({ reply: 42 }), {});
  assert.deepEqual(cleanReply({ reply: '' }), {});
  assert.deepEqual(cleanReply({ reply: 'x'.repeat(65) }), {});
  assert.deepEqual(cleanReply({ reply: 'x'.repeat(64) }), { reply: 'x'.repeat(64) });
  // The quote only with both fields
  assert.deepEqual(cleanReply({ quote: { text: 'no writer' } }), {});
  assert.deepEqual(cleanReply({ quote: { from: 'Zm9v' } }), {});
  assert.deepEqual(cleanReply({ quote: { from: 7, text: 'x' } }), {});
  assert.deepEqual(cleanReply({ quote: { from: 'y'.repeat(65), text: 'x' } }), {});
  assert.deepEqual(cleanReply({ quote: 'a string' }), {});
  assert.deepEqual(cleanReply(null), {});
  // Cut to 160 bytes of UTF-8, never half a character
  const q = cleanReply({ quote: { from: 'Zm9v', text: '🔥'.repeat(60) } }).quote.text;
  assert.equal(q, '🔥'.repeat(40));
  // Nothing else of the quote comes along
  assert.deepEqual(Object.keys(cleanReply({ quote: { from: 'Zm9v', text: 'x', html: '<b>' } }).quote).sort(), ['from', 'text']);
});

test('replies, deleting, mentions and muting: two browsers and a second device', { timeout: 180000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  let a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob');
  await a.enable();
  await b.enable();
  await settle(a, b);
  await befriend(a, b);
  const fa = a.fingerprint;
  const fb = b.fingerprint;
  const a2 = await makeClient(url, 'Alice');
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a, a2);
  await refresh(b, a, a2);
  const events = [];
  const listen = (c) => c.addEventListener('message', (e) => events.push(e.detail));

  // A reply carries the message it answers and a copy of its start
  await b.send(fa, 'Hello Alice, racing at 8?');
  await settle(b);
  await refresh(a, a2);
  const hello = entry(a.messages(fb), 'text', 'Hello Alice, racing at 8?').id;
  await a.send(fb, 'Yes!', hello);
  // An id this chat does not have: no reply at all
  await a.send(fb, 'Nothing to answer', 'no such message');
  await settle(a);
  await refresh(b, a2);
  const yes = entry(b.messages(fa), 'text', 'Yes!');
  assert.equal(yes.reply, hello);
  assert.deepEqual(yes.quote, { from: fb, text: 'Hello Alice, racing at 8?' });
  assert.deepEqual(yes.quoted, { id: hello, from: fb, name: 'Bob', text: 'Hello Alice, racing at 8?', deleted: false, found: true });
  assert.ok(!('reply' in entry(b.messages(fa), 'text', 'Nothing to answer')));
  // The own other device has it too (through sync), with the quote
  const yes2 = entry(a2.messages(fb), 'text', 'Yes!');
  assert.equal(yes2.reply, hello);
  assert.equal(yes2.quoted.name, 'Bob');

  // Deleted by its writer: a stand-in everywhere, the reply now quotes "Deleted message"
  assert.equal(await a.deleteMessage(fb, hello), false, 'not one\'s own');
  assert.equal(await b.deleteMessage(fa, hello), true);
  await settle(b);
  await refresh(a, a2);
  for (const [x, chat] of [[a, fb], [a2, fb], [b, fa]]) {
    const gone = entry(x.messages(chat), 'id', hello);
    assert.equal(gone.deleted, true);
    assert.ok(!('text' in gone) && !('quote' in gone) && !('reactions' in gone));
    assert.equal(gone.from, fb);
    const answer = entry(x.messages(chat), 'text', 'Yes!');
    assert.equal(answer.quoted.text, 'Deleted message');
    assert.equal(answer.quoted.deleted, true);
  }
  assert.equal(await b.deleteMessage(fa, hello), false, 'once');
  assert.equal(entry(a.chats, 'id', fb).last, 'Nothing to answer');

  // Deleted on the own other device: through sync here too
  const nothing = entry(a.messages(fb), 'text', 'Nothing to answer').id;
  assert.equal(await a2.deleteMessage(fb, nothing), true);
  await settle(a2);
  await refresh(a, b);
  assert.equal(entry(a.messages(fb), 'id', nothing).deleted, true);
  assert.equal(entry(b.messages(fa), 'id', nothing).deleted, true);
  // No reactions on a stand-in
  await b.react(fa, nothing, '🔥');
  assert.ok(!('reactions' in entry(b.messages(fa), 'id', nothing)));

  // A message deleted before it was read is nothing to read
  await refresh(a);
  await a.markRead(fb);
  await settle(a);
  await b.send(fa, 'oops, wrong chat');
  await settle(b);
  const oops = entry(b.messages(fa), 'text', 'oops, wrong chat').id;
  await b.deleteMessage(fa, oops);
  await settle(b);
  await refresh(a);
  assert.equal(entry(a.chats, 'id', fb).unread, 0);
  assert.equal(entry(a.chats, 'id', fb).last, 'Message deleted');

  // Muted: no notification and nothing in the total, unless a message names Alice
  listen(a);
  await a.setMute(fb, Date.now() + 3600000);
  assert.ok(a.mutedUntil(fb) > Date.now());
  assert.equal(a2.mutedUntil(fb), 0, 'each device its own');
  await b.send(fa, 'quiet one');
  await settle(b);
  await refresh(a);
  assert.equal(events.length, 0);
  const muted = entry(a.chats, 'id', fb);
  assert.equal(muted.muted, true);
  assert.equal(muted.unread, 1);
  assert.equal(a.unread, 0);
  await b.send(fa, 'hey @alice, look');
  await settle(b);
  await refresh(a);
  assert.equal(events.length, 1);
  assert.equal(events[0].mention, true);
  assert.equal(entry(a.chats, 'id', fb).mentions, 1);
  assert.equal(a.unread, 1);
  assert.equal(entry(a.messages(fb), 'text', 'hey @alice, look').mention, true);
  assert.equal(entry(a.messages(fb), 'text', 'quiet one').mention, false);
  // Back on: all of it counts, and tells
  await a.setMute(fb, 0);
  assert.equal(a.mutedUntil(fb), 0);
  assert.equal(a.unread, 2);
  await b.send(fa, 'loud again');
  await settle(b);
  await refresh(a);
  assert.equal(events.length, 2);
  assert.equal(events[1].mention, false);
  await a.setMute(fb, MUTE_FOREVER);
  assert.equal(a.mutedUntil(fb), MUTE_FOREVER);
  await a.setMute(fb, 0);

  // A quote of a message the chat no longer has: the copy, with the friend's name; without a
  // copy, "A message from earlier". And a forged delete of somebody else's message is ignored.
  a.close();
  const state = await a.store.load();
  const msgs = state.chats[fb].m;
  const answerAt = msgs.findIndex((m) => m.text === 'Yes!');
  msgs.splice(0, msgs.length, ...msgs.filter((m) => m.id !== hello));
  msgs.push({ id: 'from-earlier', at: Date.now(), text: 'An old answer', from: fa, mine: true, state: 'sent', reply: 'gone-long-ago' });
  // Bob's "quiet one" made to look like Alice's own here, as a forger would
  const quiet = msgs.find((m) => m.text === 'quiet one');
  quiet.from = fa;
  quiet.mine = true;
  await a.store.save(state);
  assert.ok(answerAt >= 0);
  a = await makeClient(url, 'Alice', a.store);
  await settle(a);
  const copy = entry(a.messages(fb), 'text', 'Yes!');
  assert.deepEqual(copy.quoted, { id: hello, from: fb, name: 'Bob', text: 'Hello Alice, racing at 8?', deleted: false, found: false });
  assert.deepEqual(entry(a.messages(fb), 'id', 'from-earlier').quoted,
    { id: 'gone-long-ago', from: '', name: '', text: 'A message from earlier', deleted: false, found: false });
  assert.equal(await a.deleteMessage(fb, quiet.id), true);
  await settle(a);
  await refresh(b);
  assert.equal(entry(b.messages(fa), 'id', quiet.id).text, 'quiet one', 'only the writer deletes');
  assert.ok(!entry(b.messages(fa), 'id', quiet.id).deleted);
  a.close();
  a2.close();
  b.close();
});

test('a message that came is stored with the conversation it came in: closed after any write, nothing is lost', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob');
  await a.enable();
  await b.enable();
  await settle(a, b);
  await befriend(a, b);
  const fa = a.fingerprint;
  const fb = b.fingerprint;
  const gid = await a.createGroup('Two', [fb]);
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(b, a);
  // Both sides have answered by now
  for (const chat of [fa, gid]) await b.send(chat, 'before');
  await settle(b);
  await refresh(a);
  a.close();
  await settle(a);
  // The store takes only this many writes more, then the browser has closed the page
  for (const writes of [1, 2, 3]) {
    for (const chat of [fa, gid]) {
      await b.send(chat, `one ${writes}`);
      await b.send(chat, `two ${writes}`);
    }
    await settle(b);
    const state = await a.store.load();
    const store = new (class extends RecordingStore {
      left = Infinity;

      async save(s) {
        if (this.left-- > 0) await super.save(s);
      }
    })();
    await store.save(state);
    let acked = false;
    const page = await makeClient(url, 'Alice', store, (f) => (address, init) => {
      // It goes before it can tell the server
      acked ||= new URLSearchParams(init.body).get('op') === 'inbox_ack';
      return acked ? Promise.reject(new TypeError('fetch failed')) : f(address, init);
    });
    await settle(page);
    store.left = writes;
    await refresh(page);
    page.close();
    assert.ok(acked);
    // Opened again over what it had stored
    const again = await makeClient(url, 'Alice', store);
    store.left = Infinity;
    await settle(again);
    await refresh(again);
    for (const chat of [fb, gid]) {
      assert.deepEqual(texts(again, chat, false).filter((x) => x.endsWith(` ${writes}`)), [`one ${writes}`, `two ${writes}`], `${writes} writes`);
    }
    again.close();
    await settle(again);
    await a.store.save(await store.load());
  }
  b.close();
  assert.deepEqual(early, []);
});

test('linking stopped on the other device: the new device does not wait for ever', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const c = await makeClient(url, 'Carol');
  await a.enable();
  await c.enable();
  await settle(a, c);
  // Stopped after the six digits came up
  const n = await makeClient(url, 'Alice');
  await a.startLinking();
  await n.joinLink(a.linkText);
  await until('the six digits', () => a.linkState === 'code' && n.linkState === 'code', 30000);
  a.cancelLinking();
  // Stopped before anybody came: the box is gone when the new device asks
  const late = await makeClient(url, 'Carol');
  await c.startLinking();
  const text = c.linkText;
  c.cancelLinking();
  await settle(c);
  await late.joinLink(text);
  await until('the stopped link failed', () => n.linkState === 'failed', 15000);
  assert.match(n.problem, /run out/);
  assert.ok(!n.enabled);
  assert.equal(late.linkState, 'waiting');
  await until('the gone link failed', () => late.linkState === 'failed', 30000);
  assert.match(late.problem, /run out/);
  assert.ok(!late.enabled);
  a.close();
  c.close();
  n.close();
  late.close();
});

/** The identity in a client's backup, with its private keys, as a host app keeps one. */
async function identityOf(client) {
  const pass = 'correct horse battery';
  const bundle = JSON.parse(await fc.openBackup(pass, await client.saveBackup(pass)));
  const pair = async (text, usage) => {
    const d = h(text);
    return fc.importKeyPair(new Uint8Array([...d, ...await publicFromPrivate(d)]), { usage });
  };
  return fc.completeIdentity({ iks: await pair(bundle.identity.iks, 'ecdsa'), ikd: await pair(bundle.identity.ikd, 'ecdh') });
}

test('friends in a session: the page answers a friend who hosts, nobody else, and no more once unfriended',
  { timeout: 120000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const a = await makeClient(url, 'Alice');
    const b = await makeClient(url, 'Bob');
    const c = await makeClient(url, 'Carol');
    const off = await makeClient(url, 'Off');
    await a.enable();
    await b.enable();
    await c.enable();
    await settle(a, b, c);
    await befriend(a, b);
    const alice = await identityOf(a);
    const carol = await identityOf(c);
    assert.equal(b64(alice.fp), a.fingerprint);
    const challenge = fc.randomBytes(16);
    const nonce = fc.randomBytes(16);

    // Alice hosts and asks: Bob's page answers, and only Alice reads that it is Bob
    const proof = await b.answerFriendAsk(await fc.makeFriendAsk(alice, challenge, nonce), nonce);
    assert.ok(proof instanceof Uint8Array && proof.length === fc.FRIEND_PROOF_SIZE);
    assert.equal(b64(await fc.checkFriendProof(alice, challenge, nonce, proof)), b.fingerprint);
    assert.equal(await fc.checkFriendProof(carol, challenge, nonce, proof), null);
    // Carol is no friend of Bob's: no answer; nor from a page with friends off, nor from Alice herself
    assert.equal(await b.answerFriendAsk(await fc.makeFriendAsk(carol, challenge, nonce), nonce), null);
    assert.equal(await off.answerFriendAsk(await fc.makeFriendAsk(alice, challenge, nonce), nonce), null);
    assert.equal(await a.answerFriendAsk(await fc.makeFriendAsk(alice, challenge, nonce), nonce), null);
    // Somebody who knows Alice's fingerprint asks in her name: no answer either
    const posing = { ...carol, fp: alice.fp };
    assert.equal(await b.answerFriendAsk(await fc.makeFriendAsk(posing, challenge, nonce), nonce), null);
    // Unfriended: Bob no longer answers Alice
    await b.unfriend(a.fingerprint);
    await settle(a, b);
    assert.equal(await b.answerFriendAsk(await fc.makeFriendAsk(alice, challenge, nonce), nonce), null);
  });

test('the card is put only when the server said what is on it: no answer never takes the other devices off', { timeout: 180000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // The server as one device reaches it: answers in place of the real ones, for the ops named
  const instead = {};
  const over = (f) => (address, init) => {
    const op = new URLSearchParams(init.body).get('op');
    return instead[op] ? instead[op]() : f(address, init);
  };
  const failures = {
    'no connection': () => Promise.reject(new TypeError('fetch failed')),
    'a server that is overloaded': () => Promise.resolve(new Response('Service Unavailable', { status: 503 })),
    'a page in between': () => Promise.resolve(new Response('<html>Sign in to this network</html>', { status: 200 })),
    'a refusal': () => Promise.resolve(new Response('{"ok":false,"error":"cannot_write"}', { status: 503 })),
    'an answer without the card': () => Promise.resolve(new Response('{"ok":true,"poll":30000}', { status: 200 })),
  };
  const onCard = async (c) => (await serverCard(url, c.fingerprint)).devices.map((d) => hex(d.id)).sort();
  const nameOn = async (friend, c) => {
    // A friend who looks for the first time in a while
    return (await friend.lookUp(c.link)).name;
  };

  // Not even the first card without an answer; the next look at the server puts it
  instead.card_get = failures['no connection'];
  const a = await makeClient(url, 'Alice', new RecordingStore(), over);
  await a.enable();
  await settle(a);
  assert.equal(await serverCard(url, a.fingerprint), null);
  await refresh(a);
  assert.equal(await serverCard(url, a.fingerprint), null);
  delete instead.card_get;
  await refresh(a);
  assert.equal((await onCard(a)).length, 1);

  const b = await makeClient(url, 'Bob');
  await b.enable();
  await settle(b);
  await befriend(b, a);
  const fa = a.fingerprint;
  const fb = b.fingerprint;
  const a2 = await makeClient(url, 'Alice');
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a2);
  await refresh(a, b);
  const both = await onCard(a);
  assert.equal(both.length, 2);
  // The first device is the last to put the card, so nothing but the answer stands in its way
  await a.setProfile('Alice A');
  await settle(a);

  let n = 0;
  for (const [what, answer] of Object.entries(failures)) {
    // A message waits for the second device, whose inbox the server empties when it leaves the card
    const text = `for both of you, ${what}`;
    await b.send(fa, text);
    await settle(b);
    const before = (await serverCard(url, fa)).seq;
    instead.card_get = answer;
    const name = `Alice ${++n}`;
    await a.setProfile(name);
    await settle(a);
    assert.equal((await serverCard(url, fa)).seq, before, what);
    assert.deepEqual(await onCard(a), both, what);
    delete instead.card_get;
    // Later by itself, with both devices on it
    await refresh(a);
    assert.equal((await serverCard(url, fa)).seq, before + 1, what);
    assert.deepEqual(await onCard(a), both, what);
    assert.equal(await nameOn(b, a), name, what);
    // And put once: the next look at the server puts nothing more
    await refresh(a);
    assert.equal((await serverCard(url, fa)).seq, before + 1, what);
    await refresh(a2);
    assert.ok(texts(a2, fb, false).includes(text), what);
  }

  // A card the server did not take is put again too
  instead.card_put = failures['no connection'];
  await a.setProfile('Alice again');
  await settle(a);
  delete instead.card_put;
  assert.notEqual(await nameOn(b, a), 'Alice again');
  await refresh(a);
  assert.equal(await nameOn(b, a), 'Alice again');
  assert.deepEqual(await onCard(a), both);
  // Not one it refuses for good
  let puts = 0;
  instead.card_put = () => {
    puts++;
    return Promise.resolve(new Response('{"ok":false,"error":"banned"}', { status: 200 }));
  };
  await a.setProfile('Alice, banned');
  await settle(a);
  await refresh(a, a);
  assert.equal(puts, 1);
  delete instead.card_put;

  // Switched off while the server does not answer: the others stay on the card, with the friend code
  const a3 = await makeClient(url, 'Alice', new RecordingStore(), over);
  await a3.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery');
  await settle(a3);
  const three = await onCard(a);
  assert.equal(three.length, 3);
  const code = a3.friendCode;
  instead.card_get = failures['no connection'];
  await a3.disable();
  await settle(a3);
  assert.ok(!a3.enabled);
  assert.deepEqual(await onCard(a), three);
  assert.equal((await b.lookUp(code)).fp, fa);
  a3.close();

  // A device taken off while the server does not answer: nothing at once, and it is not forgotten, not even
  // after a restart
  const second = both.find((id) => id !== a.devices.find((d) => d.me).id);
  await a.removeDevice(second);
  await settle(a);
  assert.deepEqual(await onCard(a), three);
  a.close();
  delete instead.card_get;
  const again = await makeClient(url, 'Alice', a.store, over);
  await settle(again);
  await again.setProfile('Alice after a restart');
  await settle(again);
  assert.deepEqual(await onCard(again), three.filter((id) => id !== second));
  assert.ok(!again.devices.some((d) => d.id === second));
  for (const x of [b, a2, again]) x.close();
  assert.deepEqual(early, []);
});

test('a group: Alice (two devices), Bob, and Carol, who is no friend of Bob', { timeout: 300000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob');
  const c = await makeClient(url, 'Carol');
  for (const x of [a, b, c]) await x.enable();
  await settle(a, b, c);
  await befriend(a, b);
  await befriend(c, a);
  const fa = a.fingerprint;
  const fb = b.fingerprint;
  const fcarol = c.fingerprint;
  const a2 = await makeClient(url, 'Alice');
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a, a2);
  await refresh(b, c, a, a2);

  const gid = await a.createGroup('  Friday   racing ', [fb, fcarol, 'not a friend']);
  assert.ok(gid && a.isGroup(gid));
  assert.equal(base64UrlDecode(gid)[0] & 0x80, 0x80);
  assert.equal(entry(a.chats, 'id', gid).kind, 'group');
  assert.equal(entry(a.chats, 'id', gid).last, 'No messages yet');
  await settle(a);
  // The group to everybody, then everybody's sender keys through its box
  for (let round = 0; round < 3; round++) await refresh(b, c, a2, a);
  assert.ok(b.isGroup(gid) && c.isGroup(gid) && a2.isGroup(gid));
  const seenByCarol = c.group(gid);
  assert.equal(seenByCarol.name, 'Friday racing');
  assert.equal(seenByCarol.members.length, 3);
  assert.ok(!seenByCarol.admin && a.group(gid).admin && a2.group(gid).admin);
  assert.equal(entry(seenByCarol.members, 'fp', fb).name, 'Bob');
  assert.equal(entry(seenByCarol.members, 'fp', fb).friend, false);
  assert.equal(entry(seenByCarol.members, 'fp', fcarol).me, true);
  assert.equal(entry(c.chats, 'id', gid).kind, 'group');
  assert.equal(entry(c.chats, 'id', gid).members, 3);
  // A note in the chat: who added them
  assert.ok(c.messages(gid).some((m) => m.system && m.text === 'Alice added you to the group'));

  await b.send(gid, 'Hi all');
  await settle(b);
  await refresh(a, a2, c);
  assert.ok(texts(a, gid, false).includes('Hi all'));
  assert.ok(texts(a2, gid, false).includes('Hi all'));
  assert.ok(texts(c, gid, false).includes('Hi all'));
  // Carol knows Bob only from the group: his name comes with it
  assert.equal(entry(c.messages(gid), 'text', 'Hi all').name, 'Bob');
  assert.equal(entry(c.chats, 'id', gid).last, 'Bob: Hi all');
  await c.send(gid, 'Hey, Carol here');
  await a2.send(gid, 'Alice on the laptop');
  await settle(c, a2);
  await refresh(b, a);
  assert.ok(texts(b, gid, false).includes('Hey, Carol here'));
  assert.ok(texts(b, gid, false).includes('Alice on the laptop'));
  assert.ok(texts(a, gid, true).includes('Alice on the laptop'));
  // Bob's "Hi all", read by Alice and Carol
  await a.markRead(gid);
  await c.markRead(gid);
  await settle(a, c);
  await refresh(b, a2);
  assert.equal(entry(b.messages(gid), 'text', 'Hi all').readBy, 2);
  assert.equal(entry(a2.chats, 'id', gid).unread, 0);
  // Who read how far, for their pictures: Alice and Carol (whom Bob knows only from the group)
  const readersOfBob = b.readers(gid);
  assert.deepEqual(readersOfBob.map((r) => r.fp), [fa, fcarol].sort());
  assert.equal(entry(readersOfBob, 'fp', fcarol).name, 'Carol');
  assert.equal(entry(readersOfBob, 'fp', fcarol).avatar, '');
  assert.equal(entry(readersOfBob, 'fp', fa).name, 'Alice');
  assert.ok(entry(readersOfBob, 'fp', fa).at >= entry(b.messages(gid), 'text', 'Hi all').at);
  assert.ok(!c.readers(gid).some((r) => r.fp === fcarol), 'never oneself');
  // Read receipts off: none shown
  await b.setReadReceipts(false);
  assert.ok(!('readBy' in entry(b.messages(gid), 'text', 'Hi all')));
  assert.deepEqual(b.readers(gid), []);
  await b.setReadReceipts(true);

  // Reactions in the group, also from Carol, who is no friend of Bob: everybody has them, Alice's other device too
  const hiAll = entry(c.messages(gid), 'text', 'Hi all').id;
  await c.react(gid, hiAll, '🔥');
  await a.react(gid, hiAll, '🔥');
  await a.react(gid, hiAll, '👍');
  await settle(a, c);
  await refresh(b, a2, c, a);
  for (const x of [a, a2, b, c]) {
    const r = entry(x.messages(gid), 'id', hiAll).reactions;
    assert.deepEqual([...r['🔥']].sort(), [fa, fcarol].sort());
    assert.deepEqual(r['👍'], [fa]);
  }
  // Taken back on Alice's other device: gone everywhere
  await a2.react(gid, hiAll, '👍');
  await settle(a2);
  await refresh(a, b, c);
  for (const x of [a, a2, b, c]) {
    const r = entry(x.messages(gid), 'id', hiAll).reactions;
    assert.ok(!('👍' in r) && r['🔥'].length === 2);
  }
  // Not one emoji, or no such message: nothing
  await b.react(gid, hiAll, 'ok');
  await b.react(gid, 'no such message', '👍');
  await settle(b);
  await refresh(a);
  assert.deepEqual(Object.keys(entry(a.messages(gid), 'id', hiAll).reactions), ['🔥']);

  // A reply in the group: Carol answers Bob, whom she knows only from the group
  const carolsEvents = [];
  c.addEventListener('message', (e) => carolsEvents.push(e.detail));
  await c.send(gid, 'Count me in', hiAll);
  await settle(c);
  await refresh(a, a2, b);
  for (const x of [a, a2, b]) {
    const answer = entry(x.messages(gid), 'text', 'Count me in');
    assert.equal(answer.reply, hiAll);
    assert.deepEqual(answer.quote, { from: fb, text: 'Hi all' });
    assert.equal(answer.quoted.name, 'Bob');
    assert.equal(answer.quoted.found, true);
  }
  // A mention of Carol: marked for her, and her notification says so
  await b.send(gid, '@Carol bring the wheel');
  await settle(b);
  await refresh(c, a);
  assert.equal(entry(c.messages(gid), 'text', '@Carol bring the wheel').mention, true);
  assert.equal(entry(a.messages(gid), 'text', '@Carol bring the wheel').mention, false);
  assert.equal(carolsEvents.at(-1).mention, true);
  assert.equal(entry(c.chats, 'id', gid).mentions, 1);
  // Carol mutes the group: Bob's next message tells her nothing, a mention still does
  await c.markRead(gid);
  await c.setMute(gid, MUTE_FOREVER);
  const before = carolsEvents.length;
  await b.send(gid, 'just chatting');
  await settle(b);
  await refresh(c);
  assert.equal(carolsEvents.length, before);
  assert.equal(c.unread, 0);
  assert.equal(entry(c.chats, 'id', gid).unread, 1);
  await a.send(gid, 'right, @carol?');
  await settle(a);
  await refresh(c);
  assert.equal(carolsEvents.length, before + 1);
  assert.equal(c.unread, 1);
  await c.setMute(gid, 0);
  // Deleting in a group: only one's own; gone for everybody, the reply quoting it says so
  const countMeIn = entry(b.messages(gid), 'text', 'Count me in').id;
  assert.equal(await b.deleteMessage(gid, countMeIn), false);
  assert.equal(await c.deleteMessage(gid, countMeIn), true);
  await b.send(gid, 'Great', countMeIn);
  await settle(b, c);
  await refresh(a, a2, b, c);
  for (const x of [a, a2, b, c]) {
    assert.equal(entry(x.messages(gid), 'id', countMeIn).deleted, true);
    // Written while Bob still had it: the quote of it now says it is gone
    const great = entry(x.messages(gid), 'text', 'Great');
    assert.equal(great.quoted.text, 'Deleted message');
    assert.equal(great.quoted.deleted, true);
  }

  // A plan, and answers to it
  const t1 = Date.now() + 3600000;
  await b.sendPlan(gid, 'Racing', [t1, t1 + 3600000]);
  await settle(b);
  await refresh(a, c);
  const plan = a.messages(gid).find((m) => m.plan);
  assert.ok(plan && plan.plan.title === 'Racing' && plan.plan.times.length === 2);
  assert.equal(plan.text, 'When: Racing?');
  await a.vote(gid, plan.id, [2, 1]);
  await c.vote(gid, plan.id, [0, 2]);
  await settle(a, c);
  await refresh(b, a2);
  const votes = b.messages(gid).find((m) => m.id === plan.id).votes;
  assert.deepEqual(votes[fa], [2, 1]);
  assert.deepEqual(votes[fcarol], [0, 2]);
  assert.deepEqual(a2.messages(gid).find((m) => m.id === plan.id).votes[fa], [2, 1]);
  // And in a chat between two friends, synced to the own other device
  await a.sendPlan(fb, '', [t1]);
  await settle(a);
  await refresh(b, a2);
  const plan1 = b.messages(fa).find((m) => m.plan);
  assert.equal(plan1.text, 'When shall we play?');
  await b.vote(fa, plan1.id, [1]);
  await settle(b);
  await refresh(a, a2);
  assert.deepEqual(a.messages(fb).find((m) => m.id === plan1.id).votes[fb], [1]);
  // Reactions between two friends: to a card too, and Alice's own synced to her other device
  await b.react(fa, plan1.id, '😮');
  await a.react(fb, plan1.id, '❤️');
  await settle(a, b);
  await refresh(a, a2, b);
  for (const [x, chat] of [[a, fb], [a2, fb], [b, fa]]) {
    const r = x.messages(chat).find((m) => m.id === plan1.id).reactions;
    assert.deepEqual(r, { '😮': [fb], '❤️': [fa] });
  }
  // At most three different ones of one player: the fourth is refused, on both sides
  for (const emoji of ['😂', '🔥', '👍']) await b.react(fa, plan1.id, emoji);
  await settle(b);
  await refresh(a);
  const ofBob = (x, chat) => Object.entries(x.messages(chat).find((m) => m.id === plan1.id).reactions)
    .filter(([, who]) => who.includes(fb)).map(([emoji]) => emoji).sort();
  assert.deepEqual(ofBob(b, fa), ['😂', '😮', '🔥'].sort());
  assert.deepEqual(ofBob(a, fb), ['😂', '😮', '🔥'].sort());
  // The friend's picture for "read": with the friend's name
  await b.send(fa, 'See you then');
  await settle(b);
  await refresh(a);
  await a.markRead(fb);
  await settle(a);
  await refresh(b);
  assert.deepEqual(b.readers(fa).map((r) => [r.fp, r.name]), [[fa, 'Alice']]);
  assert.deepEqual(a2.messages(fb).find((m) => m.id === plan1.id).votes[fb], [1]);

  // A report: only what the player chose, opened, for the server's operator
  assert.equal(await c.report(gid, [entry(c.messages(gid), 'text', 'Hi all').id], 'spam'), true);

  // Carol taken out and banned: she reads nothing new, and only an admin could add her again
  await a.removeFromGroup(gid, fcarol, true);
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(c, b, a2, a);
  assert.equal(c.group(gid).left, true);
  assert.ok(c.messages(gid).some((m) => m.system && m.text === 'Alice took you out of the group'));
  assert.equal(b.group(gid).members.length, 2);
  assert.deepEqual(b.group(gid).banned.map((x) => x.fp), [fcarol]);
  await b.send(gid, 'Only us now');
  await settle(b);
  await refresh(c, a);
  assert.ok(texts(a, gid, false).includes('Only us now'));
  assert.ok(!texts(c, gid, false).includes('Only us now'));
  // Admins only
  await b.removeFromGroup(gid, fa, false);
  await b.renameGroup(gid, 'Mine now');
  await settle(b);
  assert.equal(b.group(gid).name, 'Friday racing');

  // Bob made an admin, then no longer one; a new name and everybody may add people
  await a.setGroupAdmin(gid, fb, true);
  await settle(a);
  await refresh(b, a2);
  assert.ok(b.group(gid).admin);
  await a.setGroupAdmin(gid, fb, false);
  await a.renameGroup(gid, 'Friday racing club');
  await a.setGroupAdd(gid, 'all');
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(b, a2);
  assert.ok(!b.group(gid).admin);
  assert.equal(b.group(gid).name, 'Friday racing club');
  assert.equal(b.group(gid).add, 'all');

  // Bob leaves: the admin takes him out
  await b.leaveGroup(gid);
  await settle(b);
  assert.ok(b.group(gid).left);
  assert.equal(b.messages(gid).at(-1).text, 'You left the group');
  for (let round = 0; round < 3; round++) await refresh(a, a2, b);
  assert.equal(a.group(gid).members.length, 1);
  assert.equal(a2.group(gid).members.length, 1);

  for (const x of [a, a2, b, c]) x.close();
  assert.deepEqual(early, []);
});

// ------------------------------------------------------------------ groups and devices that come later

/** One more device of c's identity, linked from c (the six digits confirmed). */
async function linkDevice(url, c, name, store = new RecordingStore(), over = undefined) {
  const n = await makeClient(url, name, store, over);
  await c.startLinking();
  await n.joinLink(c.linkText);
  await until('the six digits on both', () => c.linkState === 'code' && n.linkState === 'code');
  await c.confirmLinking();
  await until('linked', () => n.linkState === 'done');
  await settle(c, n);
  c.cancelLinking();
  n.cancelLinking();
  await settle(c, n);
  return n;
}

/** A client made anew over what another one stored, after `change` was made to it. */
async function reopened(url, c, name, change = () => {}, over = undefined) {
  c.close();
  await settle(c);
  const state = await c.store.load();
  change(state);
  await c.store.save(state);
  return makeClient(url, name, c.store, over);
}

/** Every envelope in a group's box on the server, as { id, from, to } (devices as "fp:device" and as hex). */
async function envelopesIn(url, c, gid) {
  const g = (await c.store.load()).groups[gid];
  const notes = [];
  for (let more = true; more;) {
    const answer = await (await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({ v: '1', op: 'group_get', box: g.box, token: g.token, after: String(notes.at(-1)?.id ?? 0) }).toString() })).json();
    assert.ok(answer.ok);
    notes.push(...answer.notes);
    more = answer.more;
  }
  return notes.map((n) => ({ id: n.id, bytes: base64UrlDecode(n.note) })).filter((n) => n.bytes[1] === 1 || n.bytes[1] === 2)
    .map((n) => ({ id: n.id, e: fc.decodeEnvelope(n.bytes) }))
    .map(({ id, e }) => ({ id, from: `${b64(e.fromFp)}:${hex(e.fromDevice)}`, to: hex(e.toDevice) }));
}

const deviceOf = (c) => c.devices.find((d) => d.me).id;

/** Alice, Bob and Carol in a group Alice made: Bob and Carol are friends of hers, not of each other. */
async function threeInAGroup(url, over = {}) {
  const a = await makeClient(url, 'Alice', new RecordingStore(), over.a);
  const b = await makeClient(url, 'Bob', new RecordingStore(), over.b);
  const c = await makeClient(url, 'Carol', new RecordingStore(), over.c);
  for (const x of [a, b, c]) await x.enable();
  await settle(a, b, c);
  await befriend(a, b);
  await befriend(c, a);
  const gid = await a.createGroup('Friday racing', [b.fingerprint, c.fingerprint]);
  await settle(a);
  for (let round = 0; round < 3; round++) await refresh(b, c, a);
  for (const [x, text] of [[a, 'Alice before'], [b, 'Bob before'], [c, 'Carol before']]) {
    await x.send(gid, text);
    await settle(x);
  }
  await refresh(a, b, c);
  for (const x of [a, b, c]) assert.deepEqual(groupTexts(x, gid), ['Alice before', 'Bob before', 'Carol before']);
  return { a, b, c, gid };
}

/** What a chat's members wrote, sorted (messages of the same moment have no order). */
function groupTexts(c, gid) {
  return c.messages(gid).filter((m) => !m.system).map((m) => m.text).sort();
}

const without = (list, gone) => list.filter((x) => !gone.includes(x));

/** Everybody writes once and everybody looks: what each of the others then has of it. */
async function everybodyWrites(writers, readers, gid, what) {
  for (const x of writers) await x.send(gid, `${what} from ${x.profileName}`);
  await settle(...writers);
  await refresh(...readers);
  return writers.map((x) => `${what} from ${x.profileName}`).sort();
}

test('a device linked after the group was made reads on where the other one is, whoever writes', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  const a2 = await linkDevice(url, a, 'Alice');
  const before = ['Alice before', 'Bob before', 'Carol before'];
  assert.deepEqual(groupTexts(a2, gid), before);
  assert.equal(a2.group(gid).members.length, 3);
  // The others' apps have not heard of it yet, nor has Alice's other device: what they write is read all the same
  const first = await everybodyWrites([a, b, c], [a2], gid, 'at once');
  assert.deepEqual(groupTexts(a2, gid), [...before, ...first].sort());
  assert.ok(texts(a2, gid, true).includes('at once from Alice') && !texts(a2, gid, false).includes('at once from Alice'));
  // It writes, and everybody reads that
  await a2.send(gid, 'from the new device');
  await settle(a2);
  for (let round = 0; round < 2; round++) await refresh(a, b, c, a2);
  for (const x of [a, b, c]) assert.ok(groupTexts(x, gid).includes('from the new device'), x.profileName);
  // By now each of the others gave it their key themselves: noted with their own, and never a second time
  const second = `${a.fingerprint}:${deviceOf(a2)}`;
  for (const x of [a, b, c]) assert.ok((await x.store.load()).groups[gid].mine.has.includes(second), x.profileName);
  const keys = async () => (await envelopesIn(url, a, gid)).filter((e) => e.to === deviceOf(a2)).length;
  const given = await keys();
  assert.ok(given >= 3);
  const later = await everybodyWrites([a, b, c], [a, b, c, a2], gid, 'later');
  for (const x of [a, a2, b, c]) assert.deepEqual(groupTexts(x, gid), [...before, ...first, 'from the new device', ...later].sort(), x.profileName);
  assert.equal(await keys(), given);
  for (const x of [a, a2, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('a device from a backup gets everybody\'s sender keys for what is written from then on, one taken off nothing more',
  { timeout: 240000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    const { url } = await friendsServer();
    const { a, b, c, gid } = await threeInAGroup(url);
    const backup = await a.saveBackup('correct horse battery');
    // A file keeps no sender key
    const inside = JSON.parse(await fc.openBackup('correct horse battery', backup));
    for (const key of ['mine', 'chains', 'waiting', 'asked']) assert.ok(!(key in inside.groups[gid]), key);
    const between = await everybodyWrites([a, b, c], [a, b, c], gid, 'after the file');

    const a2 = await makeClient(url, 'Alice');
    assert.equal(await a2.restoreBackup(backup, 'correct horse battery'), true);
    await settle(a2);
    for (let round = 0; round < 3; round++) await refresh(a, b, c, a2);
    const before = ['Alice before', 'Bob before', 'Carol before'];
    // Its keys open nothing from before it was there
    assert.deepEqual(groupTexts(a2, gid), before);
    const then = await everybodyWrites([a, b, c], [a, b, c, a2], gid, 'now');
    assert.deepEqual(groupTexts(a2, gid), [...before, ...then].sort());
    for (const x of [a, b, c]) assert.deepEqual(groupTexts(x, gid), [...before, ...between, ...then].sort(), x.profileName);

    // Taken off the card: every member, friend or not, makes a new key before the next message, and it goes to
    // everybody but that device
    const gone = deviceOf(a2);
    const last = Math.max(...(await envelopesIn(url, a, gid)).map((e) => e.id));
    await a.removeDevice(gone);
    await settle(a);
    await refresh(a, b, c);
    const late = await everybodyWrites([a, b, c], [a, b, c], gid, 'without it');
    for (const x of [a, b, c]) assert.deepEqual(groupTexts(x, gid), [...before, ...between, ...then, ...late].sort(), x.profileName);
    for (let round = 0; round < 2; round++) await refresh(a2, a, b, c);
    assert.deepEqual(groupTexts(a2, gid), [...before, ...then].sort());
    assert.deepEqual((await envelopesIn(url, a, gid)).filter((e) => e.id > last && e.to === gone), []);
    for (const x of [a, b, c]) {
      assert.ok(!(await x.store.load()).groups[gid].mine.has.some((device) => device.endsWith(`:${gone}`)), x.profileName);
    }
    // Asking helps it nothing: nobody answers a device that is not on the card
    const asking = await reopened(url, a2, 'Alice', (state) => {
      assert.ok(state.groups[gid].waiting.length >= 3);
      for (const w of state.groups[gid].waiting) w.since -= 3600000;
    }, (f) => (address, init) => (new URLSearchParams(init.body).get('op') === 'card_put' ? Promise.reject(new TypeError('fetch failed')) : f(address, init)));
    await refresh(asking);
    assert.ok((await envelopesIn(url, a, gid)).some((e) => e.id > last && e.from.endsWith(`:${gone}`)));
    for (let round = 0; round < 2; round++) await refresh(a, b, c, asking);
    assert.deepEqual((await envelopesIn(url, a, gid)).filter((e) => e.id > last && e.to === gone), []);
    assert.deepEqual(groupTexts(asking, gid), [...before, ...then].sort());
    for (const x of [a, asking, b, c]) x.close();
    assert.deepEqual(early, []);
  });

test('a device taken off the card reads nothing more, whoever was away and whatever got lost', { timeout: 300000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // What becomes of the next `times` requests of Alice's or Bob's device, by op (and `of` whom): they do not reach
  // the server, only their answer does not come back (`lost`), or it comes late (`until`)
  const faults = { a: {}, b: {} };
  const over = (who) => (f) => async (address, init) => {
    const form = new URLSearchParams(init.body);
    const fault = faults[who][form.get('op')];
    if (!fault || !fault.times || (fault.of && fault.of !== form.get('fp'))) return f(address, init);
    fault.times--;
    const reply = fault.lost || fault.until ? await f(address, init) : null;
    if (!fault.until) throw new TypeError('fetch failed');
    await fault.until;
    return reply;
  };
  const players = await threeInAGroup(url, { a: over('a'), b: over('b') });
  const { gid, c } = players;
  let { a, b } = players;
  const fromBackup = async () => {
    const n = await makeClient(url, 'Alice');
    assert.equal(await n.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
    await settle(n);
    return n;
  };
  // Everybody has looked and writes again: all of them read it, the device taken off none of it
  const readsNothing = async (gone, what) => {
    for (let round = 0; round < 2; round++) await refresh(a, b, c);
    const had = groupTexts(gone, gid);
    const said = [...await everybodyWrites([b, c, a], [a, b, c], gid, `${what}, one`), ...await everybodyWrites([c, a, b], [a, b, c], gid, `${what}, two`)];
    for (const x of [a, b, c]) assert.deepEqual(said.filter((text) => !groupTexts(x, gid).includes(text)), [], `${what}: ${x.profileName}`);
    for (let round = 0; round < 2; round++) await refresh(gone);
    assert.deepEqual(groupTexts(gone, gid), had, what);
    gone.close();
  };

  // Linked, and taken off before anybody's app has looked: nobody noted that it has their keys
  let gone = await linkDevice(url, a, 'Alice');
  await a.removeDevice(deviceOf(gone));
  await settle(a);
  await readsNothing(gone, 'at once');

  // Bob's app was closed from before it came until after it went
  for (const how of ['linked', 'from a backup']) {
    gone = how === 'linked' ? await linkDevice(url, a, 'Alice') : await fromBackup();
    for (let round = 0; round < 2; round++) await refresh(a, c, gone);
    assert.ok(Object.keys((await gone.store.load()).groups[gid].chains).length >= 3, how);
    await a.removeDevice(deviceOf(gone));
    await settle(a);
    await refresh(a, c);
    await readsNothing(gone, `${how} while Bob was away`);
  }

  // Bob gave it his key, but the answer to that did not come back: he did not note it. Nor did the
  // server's answer to Alice that it has the card without it
  gone = await fromBackup();
  faults.b.group_put = { times: 20, lost: true };
  await refresh(b);
  delete faults.b.group_put;
  assert.ok(!(await b.store.load()).groups[gid].mine.has.some((device) => device.endsWith(`:${deviceOf(gone)}`)));
  for (let round = 0; round < 2; round++) await refresh(gone, a, c);
  faults.a.card_put = { times: 1, lost: true };
  await a.removeDevice(deviceOf(gone));
  await settle(a);
  assert.equal(faults.a.card_put.times, 0);
  assert.equal((await serverCard(url, a.fingerprint)).devices.length, 1);
  await readsNothing(gone, 'without an answer');

  // Nothing of what tells the group goes out, and Alice's app is closed; it is told once it is open again
  gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, gone);
  faults.a.group_put = { times: 1000 };
  await a.removeDevice(deviceOf(gone));
  await settle(a);
  a = await reopened(url, a, 'Alice', () => {}, over('a'));
  await refresh(a);
  delete faults.a.group_put;
  await readsNothing(gone, 'told later');

  // Bob hears of it and cannot fetch the card then
  gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, gone);
  await a.removeDevice(deviceOf(gone));
  await settle(a);
  faults.b.card_get = { times: 1000 };
  await refresh(b);
  b = await reopened(url, b, 'Bob', () => {}, over('b'));
  await refresh(b);
  delete faults.b.card_get;
  await readsNothing(gone, 'no card for Bob');

  // The server does not take the card for a while: what Alice's device writes leaves it out from the first
  gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, gone);
  faults.a.card_put = { times: 1 };
  await a.removeDevice(deviceOf(gone));
  await a.send(gid, 'before the card is up');
  await settle(a);
  assert.equal((await serverCard(url, a.fingerprint)).devices.length, 2);
  await refresh(gone);
  assert.ok(!groupTexts(gone, gid).includes('before the card is up'));
  await readsNothing(gone, 'card later');

  // The card with it on, asked for before, comes after all that
  gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, gone);
  a = await reopened(url, a, 'Alice', () => {}, over('a'));
  await settle(a);
  let comes;
  faults.a.card_get = { of: a.fingerprint, times: 1, until: new Promise((resolve) => { comes = resolve; }) };
  const sending = a.send(b.fingerprint, 'and a copy for her other devices');
  await until('the card is asked for', () => !faults.a.card_get.times);
  await a.removeDevice(deviceOf(gone));
  assert.equal((await serverCard(url, a.fingerprint)).devices.length, 1);
  await sleep(300);
  comes();
  await sending;
  await settle(a);
  const its = deviceOf(gone);
  assert.ok(!(await a.store.load()).groups[gid].mine.has.some((device) => device.endsWith(`:${its}`)));
  await readsNothing(gone, 'an old card');
  for (const x of [b, c]) assert.ok(groupTexts(x, gid).includes('before the card is up'), x.profileName);

  // Once everybody has heard of it nothing goes out about it any more
  assert.equal((await a.store.load()).device.tell, undefined);
  const chains = async () => Promise.all([a, b, c].map(async (x) => (await x.store.load()).groups[gid].mine.chain));
  const [chainsThen, sentThen] = [await chains(), (await envelopesIn(url, a, gid)).length];
  for (let round = 0; round < 2; round++) await everybodyWrites([a, b, c], [a, b, c], gid, 'quiet');
  assert.deepEqual(await chains(), chainsThen);
  assert.equal((await envelopesIn(url, a, gid)).length, sentThen);

  // Its player's app does not say that it went (it switched friends off itself): seen by the card, which is
  // looked at again with the first message after a while
  gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, gone);
  const last = deviceOf(gone);
  await gone.disable();
  await settle(gone);
  b = await reopened(url, b, 'Bob', () => {}, over('b'));
  const [, before] = await chains();
  for (const text of ['a first message', 'a second one']) {
    await b.send(gid, text);
    await settle(b);
  }
  const mine = (await b.store.load()).groups[gid].mine;
  assert.equal(mine.chain, before + 1);
  assert.ok(!mine.has.some((device) => device.endsWith(`:${last}`)));
  for (const x of [a, b, c, gone]) x.close();
  assert.deepEqual(early, []);
});

test('a sender key is made anew when notes left the box unseen, and goes only to devices on the cards as they are then', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // A box that has let go everything but its newest note by the time Bob looks
  let lost = false;
  const { a, b, c, gid } = await threeInAGroup(url, {
    b: (f) => async (address, init) => {
      const reply = await f(address, init);
      if (!lost || new URLSearchParams(init.body).get('op') !== 'group_get') return reply;
      const answer = await reply.json();
      return new Response(JSON.stringify({ ...answer, notes: answer.notes.slice(-1) }), { status: 200 });
    },
  });
  const chain = async (x) => (await x.store.load()).groups[gid].mine.chain;
  // Nothing new, or everything there: the key stays
  const before = await chain(b);
  await everybodyWrites([a, c], [b], gid, 'seen');
  await refresh(b);
  await b.send(gid, 'the same key');
  await settle(b);
  assert.equal(await chain(b), before);
  const gone = await linkDevice(url, a, 'Alice');
  for (let round = 0; round < 2; round++) await refresh(a, c, gone);
  await a.removeDevice(deviceOf(gone));
  await settle(a);
  await refresh(c);
  await everybodyWrites([a, c], [a, c], gid, 'while Bob was away');
  const had = groupTexts(gone, gid);
  lost = true;
  await refresh(b);
  lost = false;
  await b.send(gid, 'back again');
  await settle(b);
  assert.equal(await chain(b), before + 1);
  await refresh(gone, a, c, gone);
  assert.deepEqual(groupTexts(gone, gid), had);
  for (const x of [a, c]) assert.ok(groupTexts(x, gid).includes('back again'), x.profileName);

  // Dana, a friend of Alice's, has her card from a moment before a device was taken off it, and comes into the group then
  const d = await makeClient(url, 'Dana');
  await d.enable();
  await settle(d);
  await befriend(d, a);
  const next = await linkDevice(url, a, 'Alice');
  await refresh(d, a);
  assert.ok((await fc.decodeCard(base64UrlDecode((await d.store.load()).cards[a.fingerprint]))).devices.some((x) => hex(x.id) === deviceOf(next)));
  await a.removeDevice(deviceOf(next));
  await settle(a);
  await a.addToGroup(gid, [d.fingerprint]);
  await settle(a);
  for (let round = 0; round < 3; round++) await refresh(d, b, c, a);
  await d.send(gid, 'Dana is here');
  await settle(d);
  await refresh(a, b, c, next);
  for (const x of [a, b, c]) assert.ok(groupTexts(x, gid).includes('Dana is here'), x.profileName);
  const [dana, off] = [`${d.fingerprint}:${deviceOf(d)}`, deviceOf(next)];
  const from = (await envelopesIn(url, a, gid)).filter((e) => e.from === dana);
  assert.ok(from.some((e) => e.to === deviceOf(a)));
  assert.deepEqual(from.filter((e) => e.to === off), []);
  for (const x of [a, b, c, d, gone, next]) x.close();
  assert.deepEqual(early, []);
});

test('a device from a backup is told of again until the server answered that it has the card with it', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob');
  for (const x of [a, b]) await x.enable();
  await settle(a, b);
  await befriend(a, b);
  // Bob has Alice's card as it is now
  await b.send(a.fingerprint, 'before');
  await settle(b);
  await refresh(a);
  // The server takes the new device's card, but its answer does not come back
  let lost = 1;
  const a2 = await makeClient(url, 'Alice', new RecordingStore(), (f) => async (address, init) => {
    const reply = await f(address, init);
    if (new URLSearchParams(init.body).get('op') !== 'card_put' || !lost) return reply;
    lost--;
    throw new TypeError('fetch failed');
  });
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a2);
  assert.equal(lost, 0);
  assert.equal((await serverCard(url, a.fingerprint)).devices.length, 2);
  await refresh(a2, b, a2);
  await b.send(a.fingerprint, 'to both of you');
  await settle(b);
  await refresh(a, a2);
  for (const x of [a, a2]) assert.ok(texts(x, b.fingerprint, false).includes('to both of you'));
  // Told once: not again with its next card
  const notes = [];
  const seen = await reopened(url, a2, 'Alice', () => {}, (f) => (address, init) => {
    notes.push(new URLSearchParams(init.body).get('op'));
    return f(address, init);
  });
  await settle(seen);
  assert.ok(notes.includes('card_put') && !notes.includes('inbox_put'));
  for (const x of [a, b, seen]) x.close();
  assert.deepEqual(early, []);
});

test('the same sender key once more is taken only where it reaches further back', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  // The new device's group box answers later than its inbox: what Alice's other device hands on is there first
  const a2 = await makeClient(url, 'Alice', new RecordingStore(), (f) => async (address, init) => {
    if (new URLSearchParams(init.body).get('op') === 'group_get') await sleep(300);
    return f(address, init);
  });
  assert.equal(await a2.restoreBackup(await a.saveBackup('correct horse battery'), 'correct horse battery'), true);
  await settle(a2);
  // Bob's app gives it his key, and he writes; Alice's other device reads that, and answers it with the key as it is by then
  await refresh(b);
  const said = ['one', 'two', 'three'];
  for (const text of said) {
    await b.send(gid, text);
    await settle(b);
  }
  await refresh(a);
  await b.send(gid, 'four');
  await settle(b);
  for (let round = 0; round < 2; round++) await refresh(a2, a, b);
  const bob = `${b.fingerprint}:${deviceOf(b)}`;
  const written = (x) => groupTexts(x, gid).filter((text) => [...said, 'four'].includes(text));
  assert.deepEqual(written(a), [...said, 'four'].sort());
  assert.deepEqual(written(a2), [...said, 'four'].sort());
  // Further on, it changes nothing: neither the place it is at nor the keys of messages that did not come yet
  const kept = async (x) => (await x.store.load()).groups[gid].chains[bob];
  const now = await kept(a2);
  assert.ok(now.iter >= 4);
  for (const x of [a, a2]) assert.deepEqual((await kept(x)).iter, now.iter);
  for (const x of [a, a2, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('another controller or nameplate is told to the friends once it is on the card, whenever that is', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  let failing = '';
  const sent = [];
  const over = (f) => (address, init) => {
    const op = new URLSearchParams(init.body).get('op');
    sent.push(op);
    if (op !== failing) return f(address, init);
    failing = '';
    return Promise.resolve(new Response('Service Unavailable', { status: 503 }));
  };
  let a = await makeClient(url, 'Alice', new RecordingStore(), over);
  const b = await makeClient(url, 'Bob');
  for (const x of [a, b]) await x.enable();
  await settle(a, b);
  await befriend(a, b);
  const seen = () => entry(b.friends, 'fp', a.fingerprint);
  const looks = { '': ['galaxy', 'night-drive'], card_get: ['sakura', 'ember'], card_put: ['aurora', 'tide'] };
  for (const [op, [plate, id]] of Object.entries(looks)) {
    // Bob looks before the card is up, too: whatever he was told by then
    failing = op;
    await a.setPlate(plate);
    await settle(a);
    await refresh(b, a, b);
    assert.equal(seen().plate, plate, op);
    failing = op;
    await a.setPad({ kind: 'skin', id, shape: 'ds' });
    await settle(a);
    await refresh(b, a, b);
    assert.equal(seen().pad?.id, id, op);
    assert.equal(failing, '');
  }
  // Told once for each change, not for each start of the page
  sent.length = 0;
  a = await reopened(url, a, 'Alice', () => {}, over);
  await a.setPlate('aurora');
  await a.setPad({ kind: 'skin', id: 'tide', shape: 'ds' });
  await settle(a);
  assert.ok(sent.includes('card_put') && !sent.includes('inbox_put'));
  for (const x of [a, b]) x.close();
  assert.deepEqual(early, []);
});

test('a new member of a group gets nothing written before, a member taken out nothing written after', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  const d = await makeClient(url, 'Dana');
  await d.enable();
  await settle(d);
  await befriend(d, a);
  await a.addToGroup(gid, [d.fingerprint]);
  await settle(a);
  for (let round = 0; round < 3; round++) await refresh(d, b, c, a);
  // Dana's second device comes later still
  const d2 = await linkDevice(url, d, 'Dana');
  for (let round = 0; round < 2; round++) await refresh(a, b, c, d, d2);
  const then = await everybodyWrites([a, b, c, d], [a, b, c, d, d2], gid, 'with Dana');
  for (const x of [d, d2]) assert.deepEqual(groupTexts(x, gid), then);
  await a.removeFromGroup(gid, d.fingerprint, false);
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(b, c, a, d, d2);
  await everybodyWrites([a, b, c], [a, b, c, d, d2], gid, 'without Dana');
  for (const x of [d, d2]) assert.deepEqual(groupTexts(x, gid), then);
  // Nor by asking, with what they still have of the group
  assert.equal(d.group(gid).left, true);
  for (const x of [b, c]) {
    assert.ok(groupTexts(x, gid).includes('without Dana from Alice'));
    assert.ok(!(await x.store.load()).groups[gid].mine.has.some((device) => device.startsWith(d.fingerprint)));
  }
  for (const x of [a, b, c, d, d2]) x.close();
  assert.deepEqual(early, []);
});

test('a sender key that never came is asked for: from the own other devices, who may have it, and from the writer', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // What Bob and Carol write to a device is lost on its way, as if their apps did not know of devices that come later
  let lost = '';
  const losing = (f) => (address, init) => {
    const form = new URLSearchParams(init.body);
    if (lost && form.get('op') === 'group_put') {
      const e = fc.decodeEnvelope(base64UrlDecode(form.get('note')));
      if (e && hex(e.toDevice) === lost) return Promise.resolve(new Response('{"ok":true,"poll":30000,"id":1}', { status: 200 }));
    }
    return f(address, init);
  };
  const { a: first, b, c, gid } = await threeInAGroup(url, { b: losing, c: losing });
  // Alice's has keys of many devices more (of Bob's, that were there once): more than fit one note
  const more = [];
  for (let i = 0; i < 45; i++) more.push([`${b.fingerprint}:${hex(fc.randomBytes(8))}`, (await fc.generateKeyPair({ usage: 'ecdsa' })).pub]);
  const a = await reopened(url, first, 'Alice', (state) => {
    for (const [device, pub] of more) state.groups[gid].chains[device] = { chain: 1, iter: 4000000000, ck: hex(fc.randomBytes(32)), pub: b64(pub), skipped: {} };
  });
  const backup = await a.saveBackup('correct horse battery');
  let a2 = await makeClient(url, 'Alice');
  // Its id is known only once it is there, and so what is lost
  await a2.restoreBackup(backup, 'correct horse battery');
  lost = (await a2.store.load()).device.id;
  await settle(a2);
  // Alice's other device has Bob's and Carol's keys, and gives them when the new one asks (at once, as it has none)
  await refresh(a, a2);
  const chains = Object.keys((await a2.store.load()).groups[gid].chains);
  assert.ok(more.every(([device]) => chains.includes(device)));
  const others = chains.filter((device) => !more.some(([one]) => one === device));
  assert.deepEqual(others.map((device) => device.split(':')[0]).sort(), [a.fingerprint, b.fingerprint, c.fingerprint].sort());
  await refresh(b, c);
  const said = await everybodyWrites([a, b, c], [a2], gid, 'handed on');
  assert.deepEqual(groupTexts(a2, gid), ['Alice before', 'Bob before', 'Carol before', ...said].sort());

  // Bob makes a new key while Alice's other device is away for good: his messages wait, and are asked for once they
  // have waited a while (not at once: a key may be on its way)
  a.close();
  const b2 = await reopened(url, b, 'Bob', (state) => {
    state.groups[gid].mine.made -= 8 * 24 * 3600 * 1000;
  }, losing);
  await b2.send(gid, 'nobody told you the key');
  await settle(b2);
  await refresh(a2, b2, a2);
  const waiting = async () => (await a2.store.load()).groups[gid].waiting.length;
  assert.equal(await waiting(), 1);
  assert.equal((await a2.store.load()).groups[gid].asked, undefined);
  lost = '';
  const store = a2.store;
  a2 = await reopened(url, a2, 'Alice', (state) => {
    for (const w of state.groups[gid].waiting) w.since -= 3600000;
  });
  const device = deviceOf(b2);
  await refresh(a2);
  assert.deepEqual(Object.keys((await store.load()).groups[gid].asked), [`${b.fingerprint}:${device}`]);
  // Asked once, however often it looks
  const asks = async () => (await envelopesIn(url, a2, gid)).filter((e) => e.from.startsWith(a.fingerprint) && e.to === device).length;
  const asked = await asks();
  await refresh(a2, a2);
  assert.equal(await asks(), asked);
  await refresh(b2, a2);
  // The key as it is now: that message is over for this device, the next ones are read
  assert.equal(await waiting(), 0);
  await b2.send(gid, 'here it is');
  await settle(b2);
  await refresh(a2);
  assert.ok(groupTexts(a2, gid).includes('here it is') && !groupTexts(a2, gid).includes('nobody told you the key'));
  assert.equal((await store.load()).groups[gid].asked, undefined);
  for (const x of [a2, b2, c]) x.close();
  assert.deepEqual(early, []);
});

test('two members go at the same time: both are out, with one new write token for each of them', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const alices = {};
  const { a, b, c, gid } = await threeInAGroup(url, { a: counting(alices) });
  const second = await a.createGroup('Saturday racing', [b.fingerprint, c.fingerprint]);
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(b, c, a);
  alices.group_token = 0;
  // They leave before Alice's app looks again
  await b.leaveGroup(gid);
  await c.leaveGroup(gid);
  await settle(b, c);
  await refresh(a);
  assert.equal(alices.group_token, 2);
  // Alice takes both out, one asked for twice
  await Promise.all([a.removeFromGroup(second, b.fingerprint, false), a.removeFromGroup(second, b.fingerprint, false),
    a.removeFromGroup(second, c.fingerprint, true)]);
  await settle(a);
  for (let round = 0; round < 2; round++) await refresh(b, c, a);
  for (const [group, banned] of [[gid, []], [second, [c.fingerprint]]]) {
    assert.deepEqual(a.group(group).members.map((m) => m.fp), [a.fingerprint]);
    assert.deepEqual(a.group(group).banned.map((x) => x.fp), banned);
    assert.deepEqual([b.group(group).left, c.group(group).left], [true, true]);
  }
  assert.equal(alices.group_token, 4);
  for (const x of [a, b, c]) x.close();
  assert.deepEqual(early, []);
});

/** Waits for something, but only so long. */
function atMost(ms, p) {
  let timer;
  return Promise.race([p, new Promise((resolve) => { timer = setTimeout(resolve, ms); })]).finally(() => clearTimeout(timer));
}

/** A client's requests, counted by op, and by whose card it asks for ("card_get <fp>"). */
function counting(seen) {
  return (f) => (address, init) => {
    const form = new URLSearchParams(init.body);
    const op = form.get('op');
    for (const what of op === 'card_get' ? [op, `${op} ${form.get('fp')}`] : [op]) seen[what] = (seen[what] || 0) + 1;
    return f(address, init);
  };
}

test('a card older than its player says it is: asked for a few times, and no sender key goes out by it', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const [bobs, carols] = [{}, {}];
  const { a, b, c: first, gid } = await threeInAGroup(url, { b: counting(bobs) });
  // Carol took a device off; the server has her card from before that
  const c = await reopened(url, first, 'Carol', (state) => {
    state.gone = { [first.fingerprint]: { seq: 1000, at: Date.now() } };
    state.groups[gid].mine.over = true;
  }, counting(carols));
  for (const seen of [bobs, carols]) for (const key of Object.keys(seen)) delete seen[key];
  await c.send(gid, 'by a new key');
  await atMost(10000, settle(c));
  await atMost(10000, refresh(b));
  assert.ok(groupTexts(b, gid).includes('by a new key'));
  const last = Math.max(...(await envelopesIn(url, a, gid)).map((e) => e.id));
  b.send(gid, 'from Bob');
  b.send(a.fingerprint, 'to Alice alone');
  await atMost(10000, settle(b));
  const card = `card_get ${c.fingerprint}`;
  assert.ok(bobs[card] >= 1 && bobs[card] <= 8, `Bob's app asked ${bobs[card]} times`);
  assert.ok(!(carols[card] > 8), `Carol's app asked ${carols[card]} times`);
  await refresh(a);
  assert.ok(groupTexts(a, gid).includes('from Bob') && texts(a, b.fingerprint, false).includes('to Alice alone'));
  assert.deepEqual((await envelopesIn(url, a, gid)).filter((e) => e.id > last && e.to === deviceOf(c)), []);
  for (const x of [a, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('a card that is to be looked at again and again is asked for only so often, and messages go on', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const bobs = {};
  const a = await makeClient(url, 'Alice');
  const b = await makeClient(url, 'Bob', new RecordingStore(), counting(bobs));
  for (const x of [a, b]) await x.enable();
  await settle(a, b);
  await befriend(a, b);
  const card = `card_get ${a.fingerprint}`;
  // The time between two requests stands still here until the test moves it on
  let now = performance.now();
  performance.now = () => now;
  try {
    // Eighty changes of Alice's card, each told: more than anybody makes before the next poll
    for (let i = 0; i < 80; i++) await a.setPlate(i % 2 ? 'galaxy' : 'sakura');
    await settle(a);
    bobs[card] = 0;
    await refresh(b);
    assert.ok(bobs[card] >= 10 && bobs[card] <= 60, `asked ${bobs[card]} times`);
    const then = bobs[card];
    for (const plate of ['aurora', 'galaxy']) {
      await a.setPlate(plate);
      await settle(a);
      await refresh(b);
    }
    assert.equal(bobs[card], then);
    // A message goes by the card known here; a sender key waits until the card can be looked at
    await b.send(a.fingerprint, 'a message');
    const gid = await b.createGroup('Friday racing', [a.fingerprint]);
    await settle(b);
    assert.equal(bobs[card], then);
    assert.deepEqual(await envelopesIn(url, b, gid), []);
    await refresh(a);
    assert.ok(texts(a, b.fingerprint, false).includes('a message'));
    assert.equal(a.group(gid).members.length, 2);
    now += 10000;
    await b.send(gid, 'with the key');
    await settle(b);
    assert.equal(bobs[card], then + 1);
    await refresh(a);
    assert.ok(groupTexts(a, gid).includes('with the key'));
    assert.equal(entry(b.friends, 'fp', a.fingerprint).plate, 'galaxy');
  } finally {
    delete performance.now;
  }
  for (const x of [a, b]) x.close();
  assert.deepEqual(early, []);
});

test('what waits is read to its end at one look, and an answer that brings nothing on is not asked for again at once', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // What Bob's app gets, by op: made from the server's answer, or (`alone`) without asking it
  let instead = {};
  const bobs = {};
  const { a, b, c, gid } = await threeInAGroup(url, {
    b: (f) => counting(bobs)(async (address, init) => {
      const change = instead[new URLSearchParams(init.body).get('op')];
      if (!change) return f(address, init);
      const answer = instead.alone ? { ok: true, poll: 30000 } : await (await f(address, init)).json();
      return new Response(JSON.stringify({ ...answer, ...change() }), { status: 200 });
    }),
  });
  const look = async (what) => {
    instead = what;
    for (const key of Object.keys(bobs)) delete bobs[key];
    await atMost(20000, refresh(b));
    const seen = { ...bobs };
    instead = {};
    await settle(b);
    return seen;
  };
  // More than one answer holds
  const said = [];
  for (let i = 0; i < 230; i++) said.push(`message ${i}`);
  for (const text of said) await a.send(gid, text);
  await settle(a);
  let seen = await look({});
  assert.deepEqual(without(said, groupTexts(b, gid)), []);
  assert.equal(seen.group_get, 2);
  // More is waiting, says the server, and gives nothing
  const nothing = () => ({ notes: [], more: true });
  seen = await look({ alone: true, group_get: nothing, inbox_get: nothing });
  assert.deepEqual([seen.group_get, seen.inbox_get], [1, 2]);
  // Or does not take away what was read
  await a.send(b.fingerprint, 'only once');
  await settle(a);
  seen = await look({ inbox_get: () => ({ more: true }), inbox_ack: () => ({ removed: 0 }) });
  assert.deepEqual([seen.group_get, seen.inbox_get, seen.inbox_ack], [1, 2, 1]);
  await refresh(b);
  assert.deepEqual(texts(b, a.fingerprint, false), ['only once']);
  // Or has something new each time, without an end: the rest is for the next look, and the card, which the server
  // does not take, is put once for each look
  let id = 1000000;
  instead = { card_put: () => ({ ok: false, error: 'cannot_write' }) };
  await b.setProfile('Bob again');
  await settle(b);
  seen = await look({ alone: true, group_get: () => ({ notes: [{ id: ++id, note: 'AAAA' }], more: true }), inbox_get: () => ({ notes: [] }),
    status_get: () => ({ notes: {} }), card_put: () => ({ ok: false, error: 'cannot_write' }) });
  assert.deepEqual([seen.group_get, seen.card_put], [200, 1]);
  for (const x of [a, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('a sender key is asked for only once the group\'s box was read to its end: it may be further on', { timeout: 120000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  // Bob's new sender key goes into the box only when it may, after his message and one of Carol's
  let letGo;
  const may = new Promise((resolve) => { letGo = resolve; });
  const { a: first, b: before, c, gid } = await threeInAGroup(url);
  const b = await reopened(url, before, 'Bob', (state) => {
    state.groups[gid].mine.made -= 8 * 24 * 3600 * 1000;
  }, (f) => async (address, init) => {
    const form = new URLSearchParams(init.body);
    if (form.get('op') === 'group_put' && base64UrlDecode(form.get('note'))[1] < 0x80) await may;
    return f(address, init);
  });
  b.send(gid, 'from Bob');
  await until('it is in the box', async () => b.messages(gid).some((m) => m.text === 'from Bob' && m.state === 'sent'));
  await c.send(gid, 'from Carol');
  await settle(c);
  letGo();
  await settle(b);
  // Alice's app gets one note with each answer, and at first only one answer
  let answers = 1;
  const alices = {};
  const over = (f) => counting(alices)(async (address, init) => {
    if (new URLSearchParams(init.body).get('op') !== 'group_get') return f(address, init);
    if (answers-- <= 0) throw new TypeError('fetch failed');
    const answer = await (await f(address, init)).json();
    return new Response(JSON.stringify({ ...answer, notes: answer.notes.slice(0, 1), more: answer.notes.length > 1 }), { status: 200 });
  });
  let a = await reopened(url, first, 'Alice', () => {}, over);
  await refresh(a);
  a = await reopened(url, a, 'Alice', (state) => {
    assert.equal(state.groups[gid].waiting.length, 1);
    state.groups[gid].waiting[0].since -= 3600000;
  }, over);
  await settle(a);
  answers = 100;
  for (const key of Object.keys(alices)) delete alices[key];
  await refresh(a);
  // Carol's message, and Bob's key for each of the two
  assert.equal(alices.group_get, 3);
  assert.deepEqual(without(['from Bob', 'from Carol'], groupTexts(a, gid)), []);
  assert.deepEqual([alices.group_put, alices.inbox_put], [undefined, undefined]);
  for (const x of [a, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('messages that waited for a sender key are kept until they are opened and stored', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  // Bob's key is not here yet when his messages come
  let bobs = null;
  const mine = `${b.fingerprint}:${deviceOf(b)}`;
  let page = await reopened(url, a, 'Alice', (state) => {
    bobs = state.groups[gid].chains[mine];
    delete state.groups[gid].chains[mine];
  });
  const said = ['one', 'two', 'three'];
  for (const text of said) await b.send(gid, text);
  await settle(b);
  await refresh(page);
  // Now it is, and a new one of Carol's has them looked at again; the store takes only so many writes more, then the
  // browser has closed the page
  const c2 = await reopened(url, c, 'Carol', (state) => {
    state.groups[gid].mine.made -= 8 * 24 * 3600 * 1000;
  });
  await c2.send(gid, 'a new key');
  await settle(c2);
  page = await reopened(url, page, 'Alice', (state) => {
    assert.equal(state.groups[gid].waiting.length, 3);
    state.groups[gid].chains[mine] = bobs;
  });
  page.close();
  await settle(page);
  const state = await page.store.load();
  for (let writes = 1; writes <= 8; writes++) {
    const store = new (class extends RecordingStore {
      left = Infinity;

      async save(s) {
        if (this.left-- > 0) await super.save(s);
      }
    })();
    await store.save(state);
    const closing = await makeClient(url, 'Alice', store);
    await settle(closing);
    store.left = writes;
    await refresh(closing);
    closing.close();
    const again = await makeClient(url, 'Alice', store);
    store.left = Infinity;
    await settle(again);
    await refresh(again, again);
    assert.deepEqual(without(groupTexts(again, gid), ['Alice before', 'Bob before', 'Carol before', 'a new key']), [...said].sort(), `${writes} writes`);
    assert.equal((await store.load()).groups[gid].waiting.length, 0);
    again.close();
    await settle(again);
  }
  for (const x of [b, c2]) x.close();
  assert.deepEqual(early, []);
});

test('a member who leaves is taken out by a device that is on the admin\'s card, not left to one that has gone', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  const a2 = await linkDevice(url, a, 'Alice');
  await refresh(a, a2, b, c);
  // Of Alice's two, the one with the lowest id does it; it is switched off, and nothing tells the other one
  const [acts, other] = deviceOf(a) < deviceOf(a2) ? [a, a2] : [a2, a];
  await acts.disable();
  await settle(acts);
  assert.equal(other.devices.length, 2);
  await b.leaveGroup(gid);
  await settle(b);
  await refresh(other, c);
  assert.deepEqual(other.group(gid).members.map((m) => m.name).sort(), ['Alice', 'Carol']);
  assert.equal(c.group(gid).members.length, 2);
  assert.equal(other.devices.length, 1);
  for (const x of [a, a2, b, c]) x.close();
  assert.deepEqual(early, []);
});

test('a group\'s sender key from before its devices were noted is made anew with the next message', { timeout: 240000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  const { url } = await friendsServer();
  const { a, b, c, gid } = await threeInAGroup(url);
  const old = (await b.store.load()).groups[gid].mine.chain;
  const b2 = await reopened(url, b, 'Bob', (state) => {
    delete state.groups[gid].mine.has;
  });
  const said = await everybodyWrites([b2, a], [a, b2, c], gid, 'once more');
  for (const x of [a, b2, c]) assert.deepEqual(groupTexts(x, gid), ['Alice before', 'Bob before', 'Carol before', ...said].sort());
  const mine = (await b2.store.load()).groups[gid].mine;
  assert.equal(mine.chain, old + 1);
  assert.deepEqual([...mine.has].sort(), [`${a.fingerprint}:${deviceOf(a)}`, `${c.fingerprint}:${deviceOf(c)}`].sort());
  for (const x of [a, b2, c]) x.close();
  assert.deepEqual(early, []);
});

// ------------------------------------------------------------------ the page and the app

/** The app's client as a peer (friends-client-test --peer), or as a device that is to be linked (--device). */
function startPeer(url, name, seconds, mode = '--peer') {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'psrpt-friends-peer-'));
  const proc = spawn(PEER, [url, mode, folder, name, String(seconds)], { stdio: ['pipe', 'pipe', 'ignore'] });
  const lines = [];
  readline.createInterface({ input: proc.stdout }).on('line', (line) => lines.push(line));
  const stop = () => {
    if (proc.exitCode === null && proc.signalCode === null) proc.kill('SIGKILL');
    fs.rmSync(folder, { recursive: true, force: true });
  };
  cleanup.push(stop);
  return {
    lines,
    /** The first line the test accepts, once it came. */
    async line(accept, ms = 30000) {
      const end = Date.now() + ms;
      for (;;) {
        const hit = lines.find(accept);
        if (hit !== undefined) return hit;
        if (Date.now() > end || proc.exitCode !== null) throw new Error(`the app's client did not say it; it said:\n${lines.join('\n')}`);
        await sleep(50);
      }
    },
    /** A line on its input ("code <digits>"). */
    say(text) {
      if (proc.exitCode === null) proc.stdin.write(`${text}\n`);
    },
    async quit() {
      if (proc.exitCode === null) {
        proc.stdin.write('quit\n');
        let timer;
        await new Promise((resolve) => {
          proc.once('exit', resolve);
          timer = setTimeout(resolve, 10000);
        });
        clearTimeout(timer);
      }
      proc.stdin.end();
      stop();
    },
  };
}

test('the page and the app: a request the app takes, statuses, and chats both ways', { timeout: 180000 }, async (t) => {
  if (!PHP) {
    t.skip('php is not installed');
    return;
  }
  if (!HAVE_PEER) {
    t.skip('no build/gui/friends-client-test: cmake --build build --target friends-client-test');
    return;
  }
  const { url, www } = await friendsServer();
  const peer = startPeer(url, 'Mara', 150);
  const link = (await peer.line((l) => l.startsWith('LINK '))).slice(5);
  const peerFp = (await peer.line((l) => l.startsWith('FP '))).slice(3);
  assert.ok(link.startsWith('psrpt://friend/'));

  const c = await makeClient(url, 'Bea in a browser');
  await c.enable();
  await settle(c);
  const looked = await c.lookUp(link);
  assert.ok(looked.ok && looked.name === 'Mara');

  // ---- friend codes: the app's opens in the page, the page's in the app
  const peerCode = (await peer.line((l) => l.startsWith('CODE '))).slice(5);
  assert.match(peerCode, /^[0-9]{4} [0-9]{4} [0-9]{4}$/);
  const byCode = await c.lookUp(peerCode);
  // The page shows links in the new scheme (controltogether://), the app's wire stays psrpt://: the same friend
  const sameLink = (a, b) => a.replace(/^[a-z]+:\/\//, '') === b.replace(/^[a-z]+:\/\//, '');
  assert.ok(byCode.ok && byCode.name === 'Mara' && byCode.fp === peerFp && sameLink(byCode.link, link));
  assert.match(c.friendCode, /^[0-9]{4} [0-9]{4} [0-9]{4}$/);
  peer.say(`code ${c.friendCode}`);
  await peer.line((l) => l === `LOOKED ${c.fingerprint} Bea in a browser`);

  // ---- the request goes to the app (by its code), which says yes
  await c.sendRequest(peerCode, 'Hi from the browser');
  await settle(c);
  const out = entry(c.requests, 'fp', peerFp);
  assert.ok(out.fp && !out.unsent && out.name === 'Mara');
  await peer.line((l) => l === `ACCEPTED ${c.fingerprint}`);
  await until('the app as a friend, with its status', async () => {
    await refresh(c);
    const f = entry(c.friends, 'fp', peerFp);
    return f.name === 'Mara' && f.activity === 'Playing Peer Game on PS5';
  });
  // The app is online as the app, not in a browser
  assert.equal(entry(c.friends, 'fp', peerFp).state, 'online');
  assert.equal(c.requests.length, 0);

  // ---- a message there, its echo back
  await c.send(peerFp, 'Hello app');
  await settle(c);
  assert.equal(c.messages(peerFp).at(-1).state, 'sent');
  await peer.line((l) => l === `GOT ${c.fingerprint} Hello app`);
  await until('the echo', async () => {
    await refresh(c);
    return texts(c, peerFp, false).includes('echo: Hello app');
  });

  // ---- several in a row: the app gets them in order, and answers each
  c.send(peerFp, 'one');
  c.send(peerFp, 'two');
  c.send(peerFp, 'three');
  await settle(c);
  await peer.line((l) => l === `GOT ${c.fingerprint} three`);
  const got = peer.lines.filter((l) => l.startsWith(`GOT ${c.fingerprint} `)).map((l) => l.slice(`GOT ${c.fingerprint} `.length));
  assert.deepEqual(got, ['Hello app', 'one', 'two', 'three']);
  await until('the three echoes', async () => {
    await refresh(c);
    return texts(c, peerFp, false).length === 4;
  });
  assert.deepEqual(texts(c, peerFp, false), ['echo: Hello app', 'echo: one', 'echo: two', 'echo: three']);
  assert.equal(c.unread, 4);

  // ---- a link: the app makes the preview of its echo, the page shows it (and never opens the link)
  fs.writeFileSync(path.join(www, 'track.jpg'), Buffer.from(TINY_JPEG, 'base64'));
  fs.writeFileSync(path.join(www, 'track.html'), '<html><head><meta property="og:title" content="Friday&#39;s track">' +
    '<meta property="og:site_name" content="Racing club"><meta property="og:image" content="track.jpg"></head></html>');
  const page = new URL('track.html', url).href;
  await c.send(peerFp, `Track: ${page}`);
  await settle(c);
  await until('the echo with its preview', async () => {
    await refresh(c);
    return texts(c, peerFp, false).includes(`echo: Track: ${page}`);
  });
  const echo = c.messages(peerFp).find((m) => m.text === `echo: Track: ${page}`);
  assert.equal(echo.embed.url, page);
  assert.equal(echo.embed.title, 'Friday\'s track');
  assert.equal(echo.embed.site, 'Racing club');
  assert.ok(echo.embed.image.startsWith('data:image/jpeg;base64,/9j/'));
  // The page's own message has none: a browser cannot look at other sites
  assert.ok(!c.messages(peerFp).find((m) => m.text === `Track: ${page}`).embed);
  // The app's echo is a reply to what it answers
  assert.equal(echo.quoted.found, true);
  assert.equal(echo.quoted.text, `Track: ${page}`);

  // ---- replies and deleting, between the page and the app
  await c.send(peerFp, 'Answering your echo', echo.id);
  await settle(c);
  await peer.line((l) => l === `QUOTE ${c.fingerprint} echo: Track: ${page}`);
  const mineOne = c.messages(peerFp).find((m) => m.text === 'one' && m.mine);
  assert.equal(await c.deleteMessage(peerFp, mineOne.id), true);
  await settle(c);
  await peer.line((l) => l === `GONE ${mineOne.id}`);
  await c.send(peerFp, 'delete your echo');
  await settle(c);
  const deletedLine = await peer.line((l) => l.startsWith('DELETED '));
  const echoGone = deletedLine.slice('DELETED '.length);
  await until('the app\'s echo deleted here too', async () => {
    await refresh(c);
    const m = c.messages(peerFp).find((x) => x.id === echoGone);
    return !!m && m.deleted === true;
  });

  await peer.quit();
  assert.deepEqual(early, []);
});

test('the page and the app in a group: the app checks the page\'s versions, sender keys both ways, a member who is no friend of the app',
  { timeout: 240000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    if (!HAVE_PEER) {
      t.skip('no build/gui/friends-client-test: cmake --build build --target friends-client-test');
      return;
    }
    const { url } = await friendsServer();
    const peer = startPeer(url, 'Noa', 200);
    const link = (await peer.line((l) => l.startsWith('LINK '))).slice(5);
    const peerFp = (await peer.line((l) => l.startsWith('FP '))).slice(3);
    const a = await makeClient(url, 'Bea');
    const c = await makeClient(url, 'Cid');
    await a.enable();
    await c.enable();
    await settle(a, c);
    await a.sendRequest(link, '');
    await settle(a);
    await peer.line((l) => l === `ACCEPTED ${a.fingerprint}`);
    await until('the app as a friend', async () => {
      await refresh(a);
      return entry(a.friends, 'fp', peerFp).name === 'Noa';
    });
    await befriend(a, c);

    // The app takes the group from its friend (a version it checks), and says it was added: that
    // note, echoed into the group, opens in both browsers with the app's sender key
    const gid = await a.createGroup('Page and app', [peerFp, c.fingerprint]);
    await settle(a);
    await peer.line((l) => l === `GOT ${gid} Bea added you to the group`, 60000);
    await until('the app\'s echo in both browsers', async () => {
      await refresh(a, c);
      return texts(a, gid, false).includes('echo: Bea added you to the group')
        && texts(c, gid, false).includes('echo: Bea added you to the group');
    }, 60000);
    // Cid is no friend of the app's player: the name comes with the group
    assert.equal(entry(c.messages(gid), 'text', 'echo: Bea added you to the group').name, 'Noa');

    // The browsers' sender keys reach the app through the group's box: the app reads both
    await c.send(gid, 'Hello from Cid');
    await settle(c);
    await peer.line((l) => l === `GOT ${gid} Hello from Cid`, 60000);
    await a.send(gid, 'Hello from Bea');
    await settle(a);
    await peer.line((l) => l === `GOT ${gid} Hello from Bea`, 60000);
    await until('both echoes in both browsers', async () => {
      await refresh(a, c);
      return ['echo: Hello from Cid', 'echo: Hello from Bea'].every((x) => texts(a, gid, false).includes(x) && texts(c, gid, false).includes(x));
    }, 60000);

    await peer.quit();
    a.close();
    c.close();
    assert.deepEqual(early, []);
  });

test('the page and the app in a group, and a device that comes later: from a backup, the app linked to the page, the page to the app',
  { timeout: 300000 }, async (t) => {
    if (!PHP) {
      t.skip('php is not installed');
      return;
    }
    if (!HAVE_PEER) {
      t.skip('no build/gui/friends-client-test: cmake --build build --target friends-client-test');
      return;
    }
    const { url } = await friendsServer();
    const noa = startPeer(url, 'Noa', 280);
    const link = (await noa.line((l) => l.startsWith('LINK '))).slice(5);
    const fn = (await noa.line((l) => l.startsWith('FP '))).slice(3);
    const a = await makeClient(url, 'Bea');
    const c = await makeClient(url, 'Cid');
    await a.enable();
    await c.enable();
    await settle(a, c);
    await a.sendRequest(link, '');
    await settle(a);
    await noa.line((l) => l === `ACCEPTED ${a.fingerprint}`);
    await until('the app as a friend', async () => {
      await refresh(a);
      return entry(a.friends, 'fp', fn).name === 'Noa';
    });
    await befriend(a, c);
    const gid = await a.createGroup('Page and app', [fn, c.fingerprint]);
    await settle(a);
    await noa.line((l) => l === `GOT ${gid} Bea added you to the group`, 60000);
    const has = (x, text) => until(`"${text}"`, async () => {
      await refresh(x);
      return groupTexts(x, gid).includes(text);
    }, 60000);
    for (const x of [a, c]) await has(x, 'echo: Bea added you to the group');
    // Everybody has the page's keys too, before any other device is there
    await c.send(gid, 'Hello from Cid');
    await settle(c);
    await has(a, 'echo: Hello from Cid');

    // ---- the app gives its key to a page from a backup, while the first page is not there
    const backup = await a.saveBackup('correct horse battery');
    const a2 = await makeClient(url, 'Bea');
    assert.equal(await a2.restoreBackup(backup, 'correct horse battery'), true);
    await settle(a2);
    const second = `${a.fingerprint}:${deviceOf(a2)}`;
    await until('the app\'s key for the page from the backup', async () => {
      await refresh(a2);
      return Object.keys((await a2.store.load()).groups[gid].chains || {}).some((device) => device.startsWith(fn));
    }, 60000);
    noa.say(`say ${gid} to the page from the backup`);
    await has(a2, 'to the page from the backup');
    // And the page its own to every later one
    await refresh(a, c);
    for (const x of [a, c]) assert.ok((await x.store.load()).groups[gid].mine.has.includes(second), x.profileName);
    await a2.send(gid, 'Hello from the second page');
    await settle(a2);
    await noa.line((l) => l === `GOT ${gid} Hello from the second page`, 60000);

    // ---- the app as one more device of the page's player
    const app = startPeer(url, 'Bea', 280, '--device');
    await a.startLinking();
    app.say(`join ${a.linkText}`);
    await until('the six digits on both', () => a.linkState === 'code', 30000);
    await app.line((l) => l === `STATE code ${a.linkCode}`);
    await a.confirmLinking();
    await app.line((l) => l.startsWith('STATE done'));
    a.cancelLinking();
    // Written before anybody has heard of it, and read there: the page's own words as its own
    await a.send(gid, 'Hello from the first page');
    await c.send(gid, 'Hello again from Cid');
    noa.say(`say ${gid} hello from the app`);
    await settle(a, c);
    await app.line((l) => l === `HAS ${gid} mine Hello from the first page`, 60000);
    await app.line((l) => l === `HAS ${gid} theirs Hello again from Cid`, 60000);
    await app.line((l) => l === `HAS ${gid} theirs hello from the app`, 60000);
    app.say(`say ${gid} from Bea's computer`);
    for (const x of [a, c, a2]) await has(x, 'from Bea\'s computer');
    assert.equal(entry(a.messages(gid), 'text', 'from Bea\'s computer').mine, true);
    await noa.line((l) => l === `GOT ${gid} from Bea's computer`, 60000);

    // ---- the page as one more device of the app's player
    const n2 = await makeClient(url, 'Noa');
    noa.say('show');
    const shown = (await noa.line((l) => l.startsWith('SHOWN '))).slice(6);
    await n2.joinLink(shown);
    await until('the six digits on both', () => n2.linkState === 'code', 30000);
    await noa.line((l) => l === `STATE code ${n2.linkCode}`);
    noa.say('confirm');
    await until('linked', () => n2.linkState === 'done', 30000);
    await settle(n2);
    await c.send(gid, 'Hello to Noa\'s page');
    noa.say(`say ${gid} from Noa's computer`);
    await settle(c);
    await has(n2, 'Hello to Noa\'s page');
    await has(n2, 'from Noa\'s computer');
    assert.equal(entry(n2.messages(gid), 'text', 'from Noa\'s computer').mine, true);
    await n2.send(gid, 'from Noa\'s page');
    await settle(n2);
    for (const x of [a, c, a2]) await has(x, 'from Noa\'s page');
    await app.line((l) => l === `HAS ${gid} theirs from Noa's page`, 60000);

    // ---- a page taken off reads nothing more: the page's and the app's next messages come with new keys
    await a.removeDevice(deviceOf(a2));
    await settle(a);
    await refresh(a, c);
    const chain = (await c.store.load()).groups[gid].chains;
    const of = (device) => Object.entries(device).filter(([k]) => k.startsWith(fn)).map(([, v]) => v.chain);
    await until('the app\'s new key', async () => {
      noa.say(`say ${gid} still there?`);
      await sleep(1000);
      await refresh(c);
      return Math.max(...of((await c.store.load()).groups[gid].chains)) > Math.max(...of(chain));
    }, 60000);
    await c.send(gid, 'only for the others');
    noa.say(`say ${gid} not for the old page`);
    await settle(c);
    for (const x of [a, c]) {
      await has(x, 'only for the others');
      await has(x, 'not for the old page');
    }
    await refresh(a2, a2);
    assert.ok(!groupTexts(a2, gid).some((x) => x === 'only for the others' || x === 'not for the old page'));

    await app.quit();
    await noa.quit();
    for (const x of [a, a2, c, n2]) x.close();
    assert.deepEqual(early, []);
  });
