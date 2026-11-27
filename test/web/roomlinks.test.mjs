// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Supporters' room links on the page (web/js/roomlinks.js, docs/supporters.md): the names it
// reads, in the form of 0.8.1 ("https://play.gamernova.net/r/<name>", whose path a chat app's
// preview fetcher sends to the server) and as links of 0.8.0 and before said them ("…/#r=<name>"),
// as the app reads them (gui/src/supporterlinks.cpp, test/supporterlinks.cpp); what is no room
// link; and 404.html, which sends "/r/<name>" on to the page where no server answers it.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { resolveRoomLink, roomLinkName, roomLinkPage } from '../../web/js/roomlinks.js';

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'web');

test('a room link of 0.8.1: its path ends in /r/<name>, wherever the page is', () => {
  for (const [text, name] of [
    ['https://play.controltogether.com/r/nico', 'nico'],
    ['play.controltogether.com/r/Crypto90', 'crypto90'],
    ['https://play.gamernova.net/r/nico', 'nico'],
    ['  play.gamernova.net/r/nico/\n', 'nico'],
    ['http://play.gamernova.net/r/crypto90', 'crypto90'],
    ['https://crypto90.github.io/ControlTogether/r/nico', 'nico'],
    ['http://127.0.0.1:8765/web/r/nico', 'nico'],
    ['/r/nico', 'nico'],
    ['r/nico', 'nico'],
    ['https://play.gamernova.net/r/nico?utm_source=x', 'nico'],
    ['https://play.gamernova.net/r/nico#later', 'nico'],
    ['https://play.gamernova.net/r/the-longest-room-name-24', 'the-longest-room-name-24'],
  ]) assert.equal(roomLinkName(text), name, text);
});

test('typed with capitals, as a room\'s preview spells its owner\'s name: the same link', () => {
  for (const [text, name] of [
    ['https://play.gamernova.net/r/Crypto90', 'crypto90'],
    ['play.gamernova.net/r/NICO', 'nico'],
    ['https://play.gamernova.net/#r=Nico', 'nico'],
  ]) assert.equal(roomLinkName(text), name, text);
  assert.equal(roomLinkPage('/r/Crypto90'), '/#r=crypto90');
  assert.equal(roomLinkPage('/ControlTogether/r/NiCo/'), '/ControlTogether/#r=nico');
});

test('the room links of 0.8.0 and before still work', () => {
  for (const text of ['https://play.gamernova.net/#r=nico', 'https://crypto90.github.io/ControlTogether/#r=nico',
    '#r=nico', 'r=nico', 'https://play.gamernova.net/#r=nico&n=Crypto90']) {
    assert.equal(roomLinkName(text), 'nico', text);
  }
});

test('names the room links never give out, and addresses that only look alike', () => {
  for (const text of ['https://play.gamernova.net/r/Ni--co', 'https://play.gamernova.net/r/Nicö', 'https://play.gamernova.net/r/ab', 'https://play.gamernova.net/r/-nico',
    'https://play.gamernova.net/r/nico-', 'https://play.gamernova.net/r/ni--co', 'https://play.gamernova.net/r/this-name-is-far-too-long-for-it',
    'https://play.gamernova.net/r/nico/more', 'https://play.gamernova.net/r/../etc', 'https://play.gamernova.net/rr/nico',
    'https://play.gamernova.net/r/', 'https://play.gamernova.net/', '', null, undefined,
    // an invite whose meeting point has "/r/<something>" in its address is an invite
    'https://play.gamernova.net/#AbCdEfGhIjKlMnOpQrStUv?meet=meet.example.org/r/abcd',
    'https://play.gamernova.net/#AbCdEfGhIjKlMnOpQrStUv?meet=https://meet.example.org/r/abcd&n=Ann',
    'psrpt://-/AbCdEfGhIjKlMnOpQrStUv']) {
    assert.equal(roomLinkName(text), '', String(text));
  }
});

test('404.html sends /r/<name> on to the page in its own folder, and nothing else', () => {
  assert.equal(roomLinkPage('/r/nico'), '/#r=nico');
  assert.equal(roomLinkPage('/r/nico/'), '/#r=nico');
  assert.equal(roomLinkPage('/ControlTogether/r/nico'), '/ControlTogether/#r=nico');
  assert.equal(roomLinkPage('/ControlTogether/r/the-longest-room-name-24'), '/ControlTogether/#r=the-longest-room-name-24');
  for (const p of ['/', '/r/', '/r/Ni--Co', '/r/ab', '/r/ni--co', '/r/nico/more', '/rr/nico', '/x', '/img/missing.png', '',
    // never another site: no "//host" can come out of it
    '//evil.example/r/nico', '/%2F%2Fevil.example/r/nico', null]) {
    assert.equal(roomLinkPage(p), '', String(p));
  }
  for (const p of ['/r/nico', '/a/b/r/nico', '/ControlTogether/r/nico']) assert.ok(roomLinkPage(p).startsWith('/') && !roomLinkPage(p).startsWith('//'));
});

test('404.html runs only the page\'s own script, from the folder above /r/<name>', () => {
  const page = fs.readFileSync(path.join(web, '404.html'), 'utf8');
  const csp = /<meta http-equiv="Content-Security-Policy" content="([^"]+)">/.exec(page);
  assert.ok(csp, 'a Content-Security-Policy');
  assert.match(csp[1], /script-src 'self'/);
  assert.ok(!/unsafe-inline/.test(csp[1]));
  const scripts = [...page.matchAll(/<script\b([^>]*)>([\s\S]*?)<\/script>/g)];
  assert.equal(scripts.length, 1);
  assert.equal(scripts[0][2].trim(), '', 'no inline script');
  assert.match(scripts[0][1], /type="module" src="\.\.\/js\/notfound\.js"/);
  assert.ok(fs.existsSync(path.join(web, 'js', 'notfound.js')));
  assert.match(page, /<link rel="stylesheet" href="\.\.\/css\/style\.css">/);
  assert.match(page, /<meta name="robots" content="noindex">/);
  // The same preview as the page itself, and nothing of a session in it
  const index = fs.readFileSync(path.join(web, 'index.html'), 'utf8');
  const tags = (html) => [...html.matchAll(/<meta (?:property|name)="((?:og|twitter):[^"]+)" content="([^"]*)">/g)]
    .filter((m) => m[1] !== 'og:url').map((m) => `${m[1]}=${m[2]}`);
  assert.deepEqual(tags(page), tags(index));
});

test('a room link is looked up by its name, the server\'s words said as sentences', async () => {
  const asked = [];
  const answer = (body) => async (url) => {
    asked.push(url);
    return { json: async () => body };
  };
  let r = await resolveRoomLink('nico', 'https://links.example/l.php', answer({ ok: true, live: true, invite: 'psrpt://-/x', web: 'https://p/#x' }));
  assert.deepEqual(r, { ok: true, live: true, invite: 'psrpt://-/x', web: 'https://p/#x' });
  assert.equal(asked[0], 'https://links.example/l.php?v=1&name=nico');
  r = await resolveRoomLink('nico', 'https://links.example/l.php', answer({ ok: true, live: false }));
  assert.equal(r.live, false);
  assert.match(r.error, /Nobody hosts on the room link "nico"/);
  r = await resolveRoomLink('nico', 'https://links.example/l.php', answer({ ok: false, error: 'no such room link' }));
  assert.equal(r.error, 'There is no room link "nico".');
  r = await resolveRoomLink('nico', 'https://links.example/l.php', async () => { throw new Error('offline'); });
  assert.equal(r.ok, false);
});
