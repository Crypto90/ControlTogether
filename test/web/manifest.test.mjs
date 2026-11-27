// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The browser page as something that can be installed on a home screen: its manifest says
// what a browser needs, every picture it names is there in the size it says, the page
// points to it, and the page keeps nothing on the device (it has to be the newest every
// time it is opened: the host's app counts on that).
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { PAGE_URL } from '../../web/js/servers.js';

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'web');
const manifest = JSON.parse(fs.readFileSync(path.join(web, 'manifest.webmanifest'), 'utf8'));
const page = fs.readFileSync(path.join(web, 'index.html'), 'utf8');

/** Width and height of a PNG, from its first chunk. */
function pngSize(file) {
  const b = fs.readFileSync(file);
  assert.deepEqual([...b.subarray(0, 8)], [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a], `${file} is not a PNG`);
  assert.equal(b.toString('latin1', 12, 16), 'IHDR');
  return [b.readUInt32BE(16), b.readUInt32BE(20)];
}

test('the manifest says what a browser needs to install the page', () => {
  assert.equal(manifest.name, 'ControlTogether');
  assert.ok(manifest.short_name.length > 0 && manifest.short_name.length <= 13, 'a short name fits under an icon');
  assert.ok(['fullscreen', 'standalone'].includes(manifest.display));
  assert.match(manifest.background_color, /^#[0-9a-f]{6}$/i);
  assert.match(manifest.theme_color, /^#[0-9a-f]{6}$/i);
});

test('it starts at the page itself, wherever the page is served from', () => {
  // The page is served from a folder (…/ControlTogether/), and from others when somebody hosts it themselves
  assert.equal(manifest.start_url, './');
  assert.equal(manifest.scope, './');
  for (const icon of manifest.icons) assert.ok(!/^([a-z]+:|\/)/i.test(icon.src), `${icon.src} is not relative`);
});

test('every picture it names is there, in the size it says', () => {
  assert.ok(manifest.icons.length >= 3);
  for (const icon of manifest.icons) {
    const [w, h] = pngSize(path.join(web, icon.src));
    assert.equal(icon.sizes, `${w}x${h}`, icon.src);
    assert.equal(icon.type, 'image/png');
  }
  const has = (size, purpose) => manifest.icons.some((i) => i.sizes === size && i.purpose === purpose);
  assert.ok(has('192x192', 'any'), 'a small one');
  assert.ok(has('512x512', 'any'), 'a large one');
  assert.ok(has('512x512', 'maskable'), 'one a phone can cut its own shape from');
});

test('the page points to the manifest and has a picture for iOS', () => {
  assert.match(page, /<link rel="manifest" href="manifest\.webmanifest">/);
  const touch = page.match(/<link rel="apple-touch-icon" href="([^"]+)">/);
  assert.ok(touch, 'no apple-touch-icon');
  assert.deepEqual(pngSize(path.join(web, touch[1])), [180, 180]);
  assert.match(page, /<meta name="apple-mobile-web-app-capable" content="yes">/);
  // What the page's own rules allow: pictures and the manifest from the page itself
  assert.match(page, /default-src 'self'/);
});

/** A script without its comments, for what it does rather than what it says. */
function code(file) {
  return fs.readFileSync(file, 'utf8').replace(/\/\*[\s\S]*?\*\//g, '').replace(/(^|[^:\\])\/\/.*$/gm, '$1');
}

test('nothing of the page is kept on the device', () => {
  // A copy kept by a service worker could be older than the host's app expects. The one service
  // worker there is takes friends' push messages only (push-sw.js, docs/friends.md "Web only"),
  // registered by js/friends/push.js once the player switches notifications on
  const registering = [];
  for (const file of fs.readdirSync(path.join(web, 'js'), { recursive: true }).filter((f) => f.endsWith('.js'))) {
    const text = code(path.join(web, 'js', file));
    const calls = [...text.matchAll(/serviceWorker\s*\.\s*register\s*\(\s*([^,)]*)/g)];
    if (calls.length) registering.push(file.split(path.sep).join('/'));
    for (const call of calls) assert.equal(call[1].trim(), "'push-sw.js'", `${file} registers ${call[1]}`);
  }
  assert.deepEqual(registering, ['friends/push.js']);
  // No other script beside the page that could be registered for all of it
  assert.deepEqual(fs.readdirSync(web).filter((f) => /\.m?js$/.test(f)), ['push-sw.js']);
  assert.equal(manifest.serviceworker, undefined);

  // And that one leaves loading the page alone: no fetch handler, no cache, nothing loaded into it
  const worker = code(path.join(web, 'push-sw.js'));
  const listened = [...worker.matchAll(/addEventListener\(\s*['"]([a-z]+)['"]/g)].map((m) => m[1]).sort();
  assert.deepEqual(listened, ['notificationclick', 'push']);
  assert.ok(!/\bself\s*\.\s*on[a-z]+\s*=/.test(worker), 'push-sw.js sets an on… handler');
  assert.ok(!/['"`]fetch['"`]|\bfetch\s*\(/.test(worker), 'push-sw.js answers or makes fetches');
  assert.ok(!/\bcaches\b|\bCache(Storage)?\b/.test(worker), 'push-sw.js keeps something');
  // It reads the names the page keeps for its friends, and writes nothing there
  assert.ok(!/readwrite|versionchange|\.(put|add|delete|clear|createObjectStore|deleteObjectStore)\s*\(|deleteDatabase/.test(worker),
    'push-sw.js changes what the page keeps');
  assert.ok(!/importScripts|\bimport\s*\(|^\s*import\s/m.test(worker), 'push-sw.js loads code');
  assert.ok(!/skipWaiting|clients\s*\.\s*claim/.test(worker), 'push-sw.js takes over pages');
});

/** The content of a <meta> of the page, by its property or name. */
function meta(key) {
  const tag = page.match(new RegExp(`<meta (?:property|name)="${key.replace(/[.:]/g, '\\$&')}" content="([^"]*)">`));
  return tag ? tag[1] : null;
}

test('a shared link gets a preview: title, words, a large picture', () => {
  assert.equal(meta('og:type'), 'website');
  assert.equal(meta('og:site_name'), 'ControlTogether');
  assert.ok(meta('og:title'), 'og:title');
  assert.ok(meta('og:description'), 'og:description');
  // The page's main address since 0.9.1 (js/servers.js PAGE_URL)
  assert.equal(meta('og:url'), PAGE_URL);
  assert.equal(PAGE_URL, 'https://play.controltogether.com/');
  assert.equal(meta('twitter:card'), 'summary_large_image');
  // Chat apps fetch the picture on their own: an absolute address on the page's own host
  const image = meta('og:image');
  assert.equal(image, 'https://play.controltogether.com/img/og.png');
  assert.equal(meta('twitter:image'), image);
  const file = path.join(web, new URL(image).pathname);
  assert.deepEqual(pngSize(file), [1200, 630]);
  assert.equal(meta('og:image:width'), '1200');
  assert.equal(meta('og:image:height'), '630');
  assert.ok(fs.statSync(file).size < 300 * 1024, 'og.png is small enough for every chat app');
});

test('the preview says nothing of a session: chat apps keep it for days', () => {
  // The same for every link (what follows the "#" never reaches a preview's fetcher): no game,
  // no players, no "Open now", nothing the page fills in later
  for (const key of ['og:title', 'og:description', 'og:image:alt', 'twitter:title', 'twitter:description']) {
    const words = meta(key) || '';
    assert.ok(!/open now|players?\b|\d+ of \d+|invites you/i.test(words), `${key}: ${words}`);
  }
  // The picture's source has no script that could make one of its own per link
  const source = fs.readFileSync(path.join(web, 'img', 'og-source.html'), 'utf8');
  assert.ok(!/<script/i.test(source), 'og-source.html runs no script');
  // and loads nothing from outside the repository
  const refs = [...source.matchAll(/(?:src|href)="([^"]+)"|url\("?([^")]+)"?\)/g)].map((m) => m[1] || m[2]);
  assert.ok(refs.length >= 2);
  const repo = path.join(web, '..');
  for (const ref of refs) {
    assert.ok(!/^[a-z]+:/i.test(ref) && !ref.startsWith('//'), `${ref} is not in the repository`);
    const target = path.resolve(path.join(web, 'img'), ref);
    assert.ok(target.startsWith(repo + path.sep) && fs.existsSync(target), `${ref} is missing`);
  }
});
