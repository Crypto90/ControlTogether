// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Who invites, as the app's link for web browsers says it after the key (web/js/meet.js
// parseInvite, coplay::WebInviteLink): "#KEY?n=Name&c=ps5". Read by this page, skipped by
// the pages before it, and never more than words: no control characters, at most 32
// characters, shown as text only.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { base64UrlDecode, base64UrlEncode } from '../../web/js/bytes.js';
import { NAME_MAX, cleanName, parseInvite } from '../../web/js/meet.js';
import { withOldScheme } from '../../web/js/scheme.js';

const KEY = base64UrlEncode(new Uint8Array(16).map((_, i) => i + 1));

test('a link without a name reads as before', () => {
  for (const text of [`https://play.controltogether.com/#${KEY}`, `https://play.gamernova.net/#${KEY}`, `#${KEY}`, KEY, `psrpt://-/${KEY}`,
    `https://e.org/#${KEY}?meet=meet.example.org/m.php&stun=off`]) {
    const invite = parseInvite(text);
    assert.ok(invite, text);
    assert.equal(base64UrlEncode(invite.secret), KEY);
    assert.equal(invite.hostName, '');
    assert.equal(invite.console, '');
  }
  const invite = parseInvite(`https://e.org/#${KEY}?meet=meet.example.org/m.php&stun=off`);
  assert.equal(invite.meetUrl, 'https://meet.example.org/m.php');
  assert.equal(invite.stun, 'off');
});

test('controltogether://, the scheme since 0.9.0, reads as psrpt://', () => {
  for (const text of [`controltogether://-/${KEY}`, `  controltogether://203.0.113.7:9410/${KEY}?n=Ann `, `https://e.org/#controltogether://-/${KEY}`,
    `https://e.org/#${encodeURIComponent(`controltogether://-/${KEY}`)}`]) {
    const invite = parseInvite(text);
    assert.ok(invite, text);
    assert.equal(base64UrlEncode(invite.secret), KEY);
  }
  assert.equal(withOldScheme('controltogether://a/b'), 'psrpt://a/b');
  assert.equal(withOldScheme('see "controltogether://a/b" and (controltogether-relay://r:1/x)'), 'see "psrpt://a/b" and (psrpt-relay://r:1/x)');
  assert.equal(withOldScheme('abcontroltogether://a/b'), 'abcontroltogether://a/b');
  assert.equal(withOldScheme('psrpt://controltogether://'), 'psrpt://controltogether://');
});

test('the host\'s name and console are read after a "?" or a "&", beside the meeting point', () => {
  let invite = parseInvite(`https://play.gamernova.net/#${KEY}?n=Crypto90&c=ps5`);
  assert.equal(base64UrlEncode(invite.secret), KEY);
  assert.equal(invite.hostName, 'Crypto90');
  assert.equal(invite.console, 'ps5');
  assert.equal(invite.meetUrl, parseInvite(`#${KEY}`).meetUrl);

  invite = parseInvite(`https://play.gamernova.net/#${KEY}&n=Crypto90&c=ps4`);
  assert.equal(invite.hostName, 'Crypto90');
  assert.equal(invite.console, 'ps4');

  invite = parseInvite(`https://e.org/#${KEY}?n=Lea%20M%C3%BCller%20%26%20Co&c=pc&meet=meet.example.org/m.php&stun=off`);
  assert.equal(invite.hostName, 'Lea Müller & Co');
  assert.equal(invite.console, 'pc');
  assert.equal(invite.meetUrl, 'https://meet.example.org/m.php');
  assert.equal(invite.stun, 'off');

  invite = parseInvite(`https://e.org/#${KEY}?meet=meet.example.org/m.php&n=Lea&c=xbox`);
  assert.equal(invite.meetUrl, 'https://meet.example.org/m.php');
  assert.equal(invite.hostName, 'Lea');
  assert.equal(invite.console, 'xbox');
});

test('a name\'s encoded "&", "?" and "=" stay in the name', () => {
  const invite = parseInvite(`https://e.org/#${KEY}?n=A%26meet%3Devil.example%3Fx%26stun%3Doff`);
  assert.equal(invite.hostName, 'A&meet=evil.example?x&stun=off');
  assert.equal(invite.meetUrl, parseInvite(`#${KEY}`).meetUrl);
  assert.equal(invite.stun, '');
});

test('the name is cleaned: no control characters or direction marks, 32 characters at most', () => {
  let invite = parseInvite(`https://e.org/#${KEY}?n=%20%20Bad%0A%1B%5B31mName%E2%80%AE%20%20x%09&c=ps6`);
  assert.equal(invite.hostName, 'Bad [31mName x');
  assert.equal(invite.console, '', 'only the console kinds the app knows');
  invite = parseInvite(`https://e.org/#${KEY}?n=${'a'.repeat(40)}`);
  assert.equal(invite.hostName, 'a'.repeat(NAME_MAX));
  // characters, not bytes or UTF-16 units
  assert.equal(cleanName('ä'.repeat(40)), 'ä'.repeat(32));
  assert.equal(Array.from(cleanName('🎮'.repeat(40))).length, 32);
  assert.equal(cleanName('‏⁦x‮'), 'x');
  assert.equal(cleanName('  Nico \t  Sp '), 'Nico Sp');
  assert.equal(cleanName('<b>hi</b>'), '<b>hi</b>', 'markup stays text: the page shows it with textContent');
  // what does not decode is taken as it is, and is no reason to refuse the invite
  invite = parseInvite(`https://e.org/#${KEY}?n=50%&c=pc`);
  assert.equal(invite.hostName, '50%');
});

test('a name and console make no invite of what is none', () => {
  assert.equal(parseInvite('https://play.gamernova.net/#n=Crypto90&c=ps5'), null);
  assert.equal(parseInvite('https://play.gamernova.net/#&n=Crypto90'), null);
  assert.equal(parseInvite(`https://play.gamernova.net/#${KEY.slice(0, 10)}?n=Crypto90`), null);
});

/**
 * How the page of 0.8.0 read a link (web/js/meet.js parseInvite then, its key, meeting point
 * and STUN server), kept here to show that a link with a name still opens there.
 */
function parseInvite080(text) {
  let s = (text || '').trim();
  const hash = s.lastIndexOf('#');
  if (hash >= 0) s = s.slice(hash + 1);
  try {
    s = decodeURIComponent(s);
  } catch (e) {
    // taken as it is
  }
  let meet = '';
  let stun = '';
  const query = s.indexOf('?');
  if (query >= 0) {
    for (const part of s.slice(query + 1).split('&')) {
      if (part.startsWith('meet=')) meet = part.slice(5);
      else if (part.startsWith('stun=')) stun = part.slice(5);
    }
    s = s.slice(0, query);
  }
  const secret = base64UrlDecode(s);
  if (!secret || secret.length !== 16) return null;
  return { key: base64UrlEncode(secret), meet, stun };
}

test('the links the app writes still open on the page of 0.8.0', () => {
  // As coplay::WebInviteLink writes them: the name and console behind a "?"
  for (const tail of ['?n=Crypto90&c=ps5', '?n=Lea%20M%C3%BCller%20%26%20Co&c=pc&meet=meet.example.org/m.php&stun=off',
    '?n=Who%3F&c=ps4', '?n=%23hash']) {
    const old = parseInvite080(`https://play.gamernova.net/#${KEY}${tail}`);
    assert.ok(old, tail);
    assert.equal(old.key, KEY);
  }
  assert.equal(parseInvite080(`https://e.org/#${KEY}?n=Lea&c=pc&meet=meet.example.org/m.php&stun=off`).meet, 'meet.example.org/m.php');
  // Right after the key with a "&", as first planned, it would not: why the app writes "?"
  assert.equal(parseInvite080(`https://play.gamernova.net/#${KEY}&n=Crypto90&c=ps5`), null);
});
