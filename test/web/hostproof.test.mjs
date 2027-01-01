// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page checks who its host is (web/js/hostproof.js, docs/host-proof.md): against what the apps' code
// writes (hostproof-vectors.json, made by hostproof-vectors.cpp) and the fixed values of coplay/test/tests.cpp,
// then on the way in (web/js/reach.js) with a meeting point and a connection of its own in here.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { base64UrlEncode, concat, hex } from '../../web/js/bytes.js';
import { checkNewKey, checkNote, hostCheckText, isProvable, nonceOfBrowser, secretOfHost } from '../../web/js/hostproof.js';
import * as meet from '../../web/js/meet.js';
import * as P from '../../web/js/proto.js';
import { ReachError, reach } from '../../web/js/reach.js';
import { CLOSED, OPEN, lookForHost } from '../../web/js/recent.js';
import { Session } from '../../web/js/session.js';

const V = JSON.parse(fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), 'hostproof-vectors.json'), 'utf8'));
const un = (s) => new Uint8Array((s.match(/../g) || []).map((x) => parseInt(x, 16)));
const SECRET = un(V.secret);
const turned = (bytes, bit) => bytes.map((v, i) => (i === bit >> 3 ? v ^ (1 << (bit & 7)) : v));

test('an invite can name its host', async () => {
  // The same values stand in coplay/test/tests.cpp (hostproof_an_invite_can_name_its_host)
  assert.equal(V.secret, '3166b7f128fa60e8547a95888781a425');
  assert.equal(hex(await secretOfHost(un(V.point))), V.secret);
  assert.ok(await isProvable(SECRET));
  for (let bit = 0; bit < 128; bit++) assert.ok(!await isProvable(turned(SECRET, bit)));
  assert.ok(!await isProvable(SECRET.subarray(0, 15)) && !await isProvable(new Uint8Array(16)));
});

test('the page says what the apps say', () => {
  const source = fs.readFileSync(path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'coplay', 'src', 'hostproof.cpp'), 'utf8');
  const body = source.slice(source.indexOf('const char *HostCheckText'));
  for (const checked of [true, false]) assert.ok(body.includes(`return "${hostCheckText(checked)}";`), hostCheckText(checked));
});

test('the nonce names both certificates', async () => {
  const a = new Uint8Array(32).fill(0xaa);
  const b = new Uint8Array(32).fill(0xbb);
  assert.equal(V.browser_nonce, 'e6044abfc4bd08afdac104e436fa4373'); // as in coplay/test/tests.cpp
  assert.equal(hex(await nonceOfBrowser(a, b)), V.browser_nonce);
  assert.notEqual(hex(await nonceOfBrowser(b, a)), V.browser_nonce);
});

test('a host\'s note as the app writes it', async () => {
  const { noteKey } = await meet.deriveSession(SECRET);
  const then = V.minute * 60000;
  const empty = await meet.openAnswers(noteKey, V.empty, SECRET, then);
  assert.equal(hex(empty.fingerprint), V.fingerprint);
  assert.equal(hex(empty.proof.host), V.point);
  assert.deepEqual([empty.answers.length, empty.proof.noBrowsers, empty.protocol], [0, false, P.PROTOCOL_VERSION]);
  assert.equal((await meet.openAnswers(noteKey, V.no_browsers, SECRET, then)).proof.noBrowsers, true);
  const answer = await meet.openAnswers(noteKey, V.answer, SECRET, then);
  assert.ok(answer.proof);
  assert.equal(answer.answers[0].peerId, '0102030405060708');
  // Without a signature it is read and not proven; who does not ask, as with an invite that names nobody, is told nothing
  const unsigned = await meet.openAnswers(noteKey, V.unsigned, SECRET, then);
  assert.equal(unsigned.answers.length, 1);
  assert.equal(unsigned.proof, null);
  assert.equal((await meet.openAnswers(noteKey, V.answer)).proof, null);
  // It counts for a day, whichever clock is ahead
  for (const [hours, counts] of [[23, true], [-23, true], [25, false], [-25, false]]) {
    const read = await meet.openAnswers(noteKey, V.answer, SECRET, then + hours * 3600000);
    assert.deepEqual([!!read.proof, read.otherDay], [counts, !counts], `${hours} hours`);
  }
});

/** A host in here that signs: its keys, its invite and what it writes. */
async function makeHost() {
  const pair = await crypto.subtle.generateKey({ name: 'ECDSA', namedCurve: 'P-256' }, true, ['sign', 'verify']);
  const point = new Uint8Array(await crypto.subtle.exportKey('raw', pair.publicKey));
  const secret = await secretOfHost(point);
  const sign = async (label, ...parts) => new Uint8Array(await crypto.subtle.sign({ name: 'ECDSA', hash: 'SHA-256' }, pair.privateKey,
    concat(new TextEncoder().encode(label), new Uint8Array(1), ...parts)));
  const block = (...parts) => {
    const b = concat(...parts);
    return concat(new Uint8Array([b.length >> 8, b.length & 255]), b);
  };
  return {
    point,
    secret,
    note: async (body, flags = 0, minute = Math.floor(Date.now() / 60000)) => {
      const said = new Uint8Array([flags, minute >>> 24, minute >>> 16, minute >>> 8, minute]);
      return concat(body, block(new Uint8Array([1]), said, point, await sign('psrpt host browser note', said, body)));
    },
    newKey: async (number, next, nonce, joined = secret) => {
      const head = concat(new Uint8Array([0, 0, number >> 8, number & 255]), next);
      return concat(head, block(new Uint8Array([1]), await sign('psrpt host new invite', joined, next, head.subarray(0, 4), nonce)));
    },
  };
}

test('every bit of a note counts', async () => {
  const host = await makeHost();
  const other = await makeHost();
  const body = Uint8Array.from({ length: 12 }, (_, i) => i);
  const note = await host.note(body);
  assert.equal(hex((await checkNote(note, 12, host.secret)).host), hex(host.point));
  assert.ok(await checkNote(concat(note, new Uint8Array(3)), 12, host.secret)); // more behind it is read past
  const bits = Array.from({ length: note.length * 8 }, (_, i) => i);
  assert.ok((await Promise.all(bits.map((bit) => checkNote(turned(note, bit), 12, host.secret)))).every((v) => v === null));
  for (let size = 12; size < note.length; size++) assert.equal(await checkNote(note.subarray(0, size), 12, host.secret), null);
  assert.equal(await checkNote(await other.note(body), 12, host.secret), null);
  assert.equal(await checkNote(note, 12, other.secret), null);
});

test('a new invite counts from the host that was checked, for this guest', async () => {
  const joined = { host: un(V.point), secret: SECRET, nonce: un(V.nonce) };
  const packet = un(V.new_key);
  assert.ok(await checkNewKey(packet, joined));
  const bits = Array.from({ length: packet.length * 8 }, (_, i) => i);
  assert.ok((await Promise.all(bits.map((bit) => checkNewKey(turned(packet, bit), joined)))).every((v) => !v));
  for (let size = 0; size < packet.length; size++) assert.ok(!await checkNewKey(packet.subarray(0, size), joined));
  assert.ok(!await checkNewKey(packet, { ...joined, nonce: new Uint8Array(16) }));
  // Well signed, and it names nobody
  const host = await makeHost();
  const nobody = new Uint8Array(16).fill(5);
  const own = { host: host.point, secret: host.secret, nonce: joined.nonce };
  assert.ok(!await checkNewKey(await host.newKey(1, nobody, joined.nonce), own));
  assert.ok(await checkNewKey(await host.newKey(1, SECRET, joined.nonce), own));
});

test('a session takes only its host\'s new invites, each once', async () => {
  const [host, second, third, theirs] = await Promise.all([makeHost(), makeHost(), makeHost(), makeHost()]);
  const nonce = new Uint8Array(16).fill(7);
  const taken = [];
  const acks = [];
  const s = new Session({ secret: host.secret }, { onNewKey: (secret) => taken.push(hex(secret)) });
  s.send = (bytes) => acks.push(bytes[4]);
  s.proven = { host: host.point, secret: host.secret, nonce };
  assert.ok(s.hostChecked);
  const say = async (payload) => {
    acks.length = 0;
    s.onMessage(concat(new Uint8Array([P.PT.NewKey]), payload));
    await new Promise((r) => { setTimeout(r, 30); });
    return acks.join();
  };
  const bare = (number, secret) => concat(new Uint8Array([0, 0, 0, number]), secret);
  assert.equal(await say(bare(1, theirs.secret)), '');
  assert.equal(await say(await theirs.newKey(1, theirs.secret, nonce)), '');
  assert.equal(await say(await host.newKey(1, second.secret, nonce)), '1');
  assert.equal(await say(bare(1, second.secret)), '1'); // the same again, the word about it was lost
  assert.equal(await say(await second.newKey(2, third.secret, nonce)), ''); // not the key it came with
  assert.equal(await say(await host.newKey(3, third.secret, nonce)), '3');
  assert.equal(await say(await host.newKey(1, second.secret, nonce)), '');
  assert.deepEqual(taken, [hex(second.secret), hex(third.secret)]);
});

// ------------------------------------------------------------------ the way in

/** Time runs thirty times as fast in here. */
const FAST = 30;
function hurry(t) {
  const now = performance.now.bind(performance);
  const wait = globalThis.setTimeout;
  const start = now();
  performance.now = () => start + (now() - start) * FAST;
  globalThis.setTimeout = (fn, ms, ...args) => wait(fn, ms / FAST, ...args);
  t.after(() => {
    performance.now = now;
    globalThis.setTimeout = wait;
  });
}

/** A browser's connection that opens once it has an answer. */
function standIn(t) {
  const made = [];
  class Connection {
    constructor() {
      this.iceGatheringState = 'complete';
      this.connectionState = 'new';
      this.remote = [];
      made.push(this);
    }

    createDataChannel() {
      this.dc = { close() {} };
      return this.dc;
    }

    async createOffer() {
      const print = Array(32).fill('CC').join(':');
      return { type: 'offer', sdp: `a=mid:0\r\na=ice-ufrag:abcd\r\na=ice-pwd:abcdefghijklmnopqrstuvwx\r\na=fingerprint:sha-256 ${print}\r\n` };
    }

    async setLocalDescription(d) { this.localDescription = d; }

    async setRemoteDescription(d) {
      this.remote.push(d.sdp);
      setTimeout(() => this.dc.onopen(), 50);
    }

    async addIceCandidate() {}
  }
  const before = globalThis.RTCPeerConnection;
  globalThis.RTCPeerConnection = Connection;
  t.after(() => { globalThis.RTCPeerConnection = before; });
  return made;
}

/** A meeting point with hosts at it; each says what its note is now, given the offer it can open. */
function meetingPoint(t, hosts) {
  const left = [];
  const before = globalThis.fetch;
  globalThis.fetch = async (url, options) => {
    const form = new URLSearchParams(options.body);
    left.push(form.get('note'));
    const notes = (await Promise.all(hosts.map((h) => h(form.get('note'))))).filter(Boolean);
    return { ok: true, text: async () => ['psrpt-meet 1', ...notes.map((n) => `note ${n}`)].join('\n') };
  };
  t.after(() => { globalThis.fetch = before; });
  return left;
}

/** A host's notes: signed by `by` or not; it answers whoever left an offer, with this certificate. */
async function hostAt(secret, by, print, flags = 0, protocol = P.PROTOCOL_VERSION, minute = undefined) {
  const { noteKey } = await meet.deriveSession(secret);
  return async (note) => {
    const offer = note ? await meet.openOffer(noteKey, note) : null;
    const side = { ufrag: 'efgh', pwd: 'abcdefghijklmnopqrstuvwx', candidates: [{ type: meet.CAND_HOST, address: new Uint8Array([127, 0, 0, 1]), port: 9411 }] };
    const text = await meet.sealAnswers(noteKey, print, offer ? [{ peerId: offer.peerId, active: true, side }] : []);
    const raw = Buffer.from(text, 'base64url');
    const open = new Uint8Array(await crypto.subtle.decrypt({ name: 'AES-GCM', iv: raw.subarray(0, 12) }, noteKey, raw.subarray(12)));
    open[3] = protocol;
    const body = by ? await by.note(open, flags, minute) : open;
    const sealKey = await keyOf(secret);
    const iv = crypto.getRandomValues(new Uint8Array(12));
    return base64UrlEncode(concat(iv, new Uint8Array(await crypto.subtle.encrypt({ name: 'AES-GCM', iv }, sealKey, body))));
  };
}
const keyOf = async (secret) => (await meet.deriveSession(secret)).noteKey;

const way = (secret, more = {}) => ({
  secret, meetUrl: 'https://meet.test/', label: 'psrpt', channel: {}, made() {}, gone: () => false, lost() {}, signal: undefined, ...more,
});
const HOSTS = new Uint8Array(32).fill(0x11);
const THEIRS = new Uint8Array(32).fill(0x22);

test('an invite that names its host leads past everybody else', async (t) => {
  hurry(t);
  const made = standIn(t);
  const host = await makeHost();
  const other = await makeHost();
  let there = false;
  const own = await hostAt(host.secret, host, HOSTS);
  const left = meetingPoint(t, [
    await hostAt(host.secret, null, THEIRS, 0, 99), // their version does not count either
    await hostAt(host.secret, other, THEIRS),
    (note) => (there ? own(note) : ''),
  ]);
  setTimeout(() => { there = true; }, 5000);
  const got = await reach(way(host.secret));
  assert.equal(hex(got.other), hex(HOSTS));
  assert.equal(hex(got.own), 'cc'.repeat(32));
  assert.equal(hex(got.host), hex(host.point));
  assert.equal(made[0].remote.length, 1);
  assert.ok(made[0].remote[0].includes('a=fingerprint:sha-256 11:11:'));
  // The page's own note was left only once its host was there
  const first = left.findIndex((note) => note);
  assert.ok(first > 3, `after ${first} looks`);
});

test('only others there: nothing of the page\'s goes to them, and it says so', async (t) => {
  hurry(t);
  const made = standIn(t);
  const host = await makeHost();
  const left = meetingPoint(t, [await hostAt(host.secret, null, THEIRS)]);
  await assert.rejects(reach(way(host.secret)), (e) => e instanceof ReachError && e.kind === 'unproven');
  assert.ok(left.length > 10 && left.every((note) => !note));
  assert.equal(made[0].remote.length, 0);
});

test('a note the host signed long ago leads nowhere, and it says why', async (t) => {
  hurry(t);
  const made = standIn(t);
  const host = await makeHost();
  const old = await hostAt(host.secret, host, HOSTS, 0, P.PROTOCOL_VERSION, Math.floor(Date.now() / 60000) - 2 * 24 * 60);
  const left = meetingPoint(t, [old]);
  await assert.rejects(reach(way(host.secret)), (e) => e instanceof ReachError && e.kind === 'other-day');
  assert.ok(left.every((note) => !note));
  assert.equal(made[0].remote.length, 0);
  const entry = { invite: `#${base64UrlEncode(host.secret)}?meet=meet.example.org/m.php` };
  const text = await old('');
  assert.equal(await lookForHost(entry, false, undefined, async () => ({ notes: [text], pollMs: 0 })), CLOSED);
});

test('of two notes the host left, the one of our version counts', async (t) => {
  hurry(t);
  standIn(t);
  for (const secretOf of ['named', 'plain']) {
    const host = await makeHost();
    const secret = secretOf === 'named' ? host.secret : new Uint8Array(16).fill(4);
    const by = secretOf === 'named' ? host : null;
    for (const turn of [false, true]) {
      const hosts = [await hostAt(secret, by, HOSTS), await hostAt(secret, by, THEIRS, 0, 99)];
      meetingPoint(t, turn ? hosts.reverse() : hosts);
      assert.equal(hex((await reach(way(secret))).other), hex(HOSTS));
    }
  }
});

test('a host that lets no browsers in says so', async (t) => {
  hurry(t);
  standIn(t);
  const host = await makeHost();
  meetingPoint(t, [await hostAt(host.secret, host, HOSTS, 1).then((h) => () => h(''))]);
  const started = performance.now();
  await assert.rejects(reach(way(host.secret)), (e) => e instanceof ReachError && e.kind === 'no-web');
  assert.ok(performance.now() - started < 12000);
});

test('another version of the host\'s own counts at once', async (t) => {
  hurry(t);
  standIn(t);
  const host = await makeHost();
  meetingPoint(t, [await hostAt(host.secret, host, HOSTS, 0, 99)]);
  await assert.rejects(reach(way(host.secret)), (e) => e instanceof ReachError && e.kind === 'version' && e.detail === 99);
});

test('an invite that names nobody works as ever, and so does a companion\'s key', async (t) => {
  hurry(t);
  standIn(t);
  const plain = new Uint8Array(16).fill(3);
  const left = meetingPoint(t, [await hostAt(plain, null, HOSTS)]);
  const got = await reach(way(plain));
  assert.equal(hex(got.other), hex(HOSTS));
  assert.equal(got.host, null);
  assert.ok(left[0]); // the page's note from the first look on
  const host = await makeHost();
  const left2 = meetingPoint(t, [await hostAt(host.secret, null, HOSTS)]);
  assert.equal((await reach(way(host.secret, { anyProtocol: true }))).host, null);
  assert.ok(left2[0]);
});

test('sessions joined before: the host is there when its own note is', async () => {
  const host = await makeHost();
  const entry = { invite: `#${base64UrlEncode(host.secret)}?meet=meet.example.org/m.php` };
  const app = base64UrlEncode(concat(new Uint8Array([5]), new Uint8Array(60)));
  const theirs = await (await hostAt(host.secret, null, THEIRS))('');
  const own = await (await hostAt(host.secret, host, HOSTS))('');
  const look = (...notes) => lookForHost(entry, false, undefined, async () => ({ notes, pollMs: 0 }));
  assert.equal(await look(), CLOSED);
  assert.equal(await look(app, theirs), CLOSED);
  assert.equal(await look(app, theirs, own), OPEN);
  const plain = { invite: `#${base64UrlEncode(new Uint8Array(16).fill(3))}` };
  assert.equal(await lookForHost(plain, false, undefined, async () => ({ notes: [app], pollMs: 0 })), OPEN);
});
