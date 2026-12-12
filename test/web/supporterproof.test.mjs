// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's supporter's proof (web/js/supporterproof.js, docs/supporters.md): a key of this
// browser's own, made once and kept; the proof asked for with the supporter key from the looks
// server only; a Hello's signature over the words coplay signs (ownership.cpp SupporterChallenge),
// which the browser's key checks; and never the supporter key in what a host gets.
//
//   node --experimental-default-type=module --test test/web/supporterproof.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { webcrypto } from 'node:crypto';

import { SupporterProof, readSupporterProof, supporterChallenge } from '../../web/js/supporterproof.js';
import { base64UrlDecode, base64UrlEncode } from '../../web/js/bytes.js';

if (!globalThis.crypto) globalThis.crypto = webcrypto;

function memoryStorage() {
  const m = new Map();
  return { getItem: (k) => (m.has(k) ? m.get(k) : null), setItem: (k, v) => m.set(k, String(v)), removeItem: (k) => m.delete(k), m };
}

/** A proof as server/looks/psrpt_looks.php writes it (its signature is not checked here). */
function proofFor(inst, exp, item = 'supporter:project') {
  const payload = `{"v":1,"inst":"${inst}","item":"${item}","iat":1700000000,"exp":${exp}}`;
  return 'psrpt-o1.' + base64UrlEncode(new TextEncoder().encode(payload)) + '.' + base64UrlEncode(new Uint8Array(64).fill(7));
}

test('the words a Hello signs, as coplay signs them', () => {
  const nonce = new Uint8Array(16).map((_, i) => i);
  const m = supporterChallenge(nonce);
  assert.equal(new TextDecoder().decode(m.subarray(0, m.length - 16)), 'psrpt-own1 supporter in this hello');
  assert.deepEqual([...m.subarray(m.length - 16)], [...nonce]);
});

test('only a supporter\'s proof is read as one', () => {
  const inst = 'A'.repeat(43);
  assert.deepEqual(readSupporterProof(proofFor(inst, 1800000000)), { inst, iat: 1700000000, exp: 1800000000 });
  assert.equal(readSupporterProof(proofFor(inst, 1800000000, 'skin:walnut')), null);
  assert.equal(readSupporterProof('psrpt-s1.abc.def'), null);
  assert.equal(readSupporterProof(''), null);
});

test('a key of its own, the proof from the looks server with the key, a Hello signed with it', async () => {
  const storage = memoryStorage();
  const asked = [];
  let answer = null;
  const fetcher = async (url, init) => {
    asked.push({ url, body: Object.fromEntries(new URLSearchParams(init.body)) });
    return { json: async () => answer };
  };
  const now = Date.now();
  const sp = new SupporterProof({ storage, fetcher, url: 'https://looks.example/psrpt_looks.php', subtle: globalThis.crypto.subtle });
  const mine = await sp.installation();
  assert.ok(mine && mine.pub.length === 43);
  answer = { ok: true, proofs: [proofFor('B'.repeat(43), Math.floor(now / 1000) + 3600), proofFor(mine.pub, Math.floor(now / 1000) + 3600)] };
  assert.equal(await sp.refresh('psrpt-s1.key.sig', { now }), true);
  // Asked once, of the looks server, with the key, its token and this browser's public key
  assert.equal(asked.length, 1);
  assert.equal(asked[0].url, 'https://looks.example/psrpt_looks.php');
  assert.deepEqual(Object.keys(asked[0].body).sort(), ['action', 'inst', 'key', 'owner', 'v']);
  assert.equal(asked[0].body.action, 'proof');
  assert.equal(asked[0].body.key, 'psrpt-s1.key.sig');
  assert.equal(asked[0].body.inst, mine.pub);
  // Kept: not asked again within 6 hours
  assert.equal(await sp.refresh('psrpt-s1.key.sig', { now: now + 1000 }), true);
  assert.equal(asked.length, 1);

  // The same key after a reload of the page: the kept one, no second key made
  const again = new SupporterProof({ storage, fetcher, subtle: globalThis.crypto.subtle });
  assert.equal((await again.installation()).pub, mine.pub);
  const nonce = globalThis.crypto.getRandomValues(new Uint8Array(16));
  const hello = await again.forHello(nonce);
  assert.ok(hello && hello.sig.length === 64 && hello.proof === proofFor(mine.pub, Math.floor(now / 1000) + 3600));
  assert.ok(!hello.proof.includes('psrpt-s1'));
  const pub = await globalThis.crypto.subtle.importKey('raw', base64UrlDecode(mine.pub), { name: 'Ed25519' }, false, ['verify']);
  assert.ok(await globalThis.crypto.subtle.verify({ name: 'Ed25519' }, pub, hello.sig, supporterChallenge(nonce)));
  // Signed for this Hello only
  const other = new Uint8Array(16).fill(9);
  assert.ok(!(await globalThis.crypto.subtle.verify({ name: 'Ed25519' }, pub, hello.sig, supporterChallenge(other))));
  // Nothing of the key kept by the proof's part
  assert.ok(![...storage.m.entries()].some(([k, v]) => k.startsWith('psrpt.supporter.') && String(v).includes('psrpt-s1')));

  // A key that is not valid any more brings no proof: the kept one goes
  answer = { ok: true, proofs: [], supporter: 'this key has run out' };
  assert.equal(await again.refresh('psrpt-s1.key.sig', { force: true, now: now + 2000 }), false);
  assert.equal(await again.forHello(nonce), null);
  // No key: none
  assert.equal(await again.refresh(''), false);
});

test('a server out of reach: the kept proof serves until it runs out', async () => {
  const storage = memoryStorage();
  const sp = new SupporterProof({ storage, fetcher: async () => ({ json: async () => ({ ok: true, proofs: [] }) }), subtle: globalThis.crypto.subtle });
  const mine = await sp.installation();
  const now = Date.now();
  storage.setItem('psrpt.supporter.proof', proofFor(mine.pub, Math.floor(now / 1000) + 3600));
  storage.setItem('psrpt.supporter.proofAt', String(now - 7 * 3600 * 1000));
  const down = new SupporterProof({ storage, fetcher: async () => { throw new Error('offline'); }, subtle: globalThis.crypto.subtle });
  assert.equal(await down.refresh('psrpt-s1.key.sig', { now }), true);
  assert.ok(await down.forHello(new Uint8Array(16)));
  // Another browser's proof is not this one's
  storage.setItem('psrpt.supporter.proof', proofFor('C'.repeat(43), Math.floor(now / 1000) + 3600));
  assert.equal(await down.forHello(new Uint8Array(16)), null);
});
