// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The OBS overlay's pages in a real browser (Chromium, with Playwright), all open at once as the sources of one OBS
// are, from the overlay's own server with stand-ins for the session (test/overlayserver.cpp, serve): eight friends
// with webcams, one more who comes and goes, their voices, Twitch alerts and the lobby scene. Everything shows and
// moves on every page, and none holds an ordinary connection open: a browser has six for all of them together.
//
//   node test/overlaypages.mjs build/gui/overlayserver-test [folder for pictures of the pages]
//
// Not part of test/web: it needs the built server, Playwright and its Chromium.

import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createRequire } from 'node:module';
import path from 'node:path';

const { chromium } = createRequire(import.meta.url)('playwright');
const [binary, pictures] = process.argv.slice(2);
const PORT = 19500;
const wait = (ms) => new Promise((r) => { setTimeout(r, ms); });

async function serve() {
  const server = spawn(binary, ['serve', String(PORT)], { stdio: ['ignore', 'pipe', 'inherit'] });
  await once(server.stdout, 'data');
  return server;
}

/** Runs in every page: counts the sound that is played and the alerts' sounds that could start. */
function listen() {
  window.heard = { seconds: 0, since: 0, alerts: 0 };
  const start = AudioBufferSourceNode.prototype.start;
  AudioBufferSourceNode.prototype.start = function (...args) {
    window.heard.since = window.heard.since || performance.now();
    window.heard.seconds += this.buffer ? this.buffer.duration : 0;
    return start.apply(this, args);
  };
  const Real = window.Audio;
  window.Audio = function (src) {
    const a = new Real(src);
    a.addEventListener('playing', () => { window.heard.alerts++; });
    return a;
  };
}

/** What a page shows: whose webcam each one is (by its colour) and how light it is just now, and the rest. */
function look() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 8;
  const ctx = canvas.getContext('2d', { willReadFrequently: true });
  const cams = [...document.querySelectorAll('.card .cam img, .tile img.cam')].filter((i) => i.offsetParent).map((img) => {
    if (!img.complete || !img.naturalWidth) return null; // the next picture is just being read; the last one is painted until then
    ctx.drawImage(img, 0, 0, 8, 8);
    const all = ctx.getImageData(0, 0, 8, 8).data;
    const [r, g, b] = [0, 1, 2].map((c) => all.reduce((sum, v, i) => sum + (i % 4 === c ? v : 0), 0) / 64);
    const max = Math.max(r, g, b);
    const d = max - Math.min(r, g, b) || 1;
    const h = 60 * (max === r ? ((g - b) / d + 6) % 6 : max === g ? (b - r) / d + 2 : (r - g) / d + 4);
    return [Math.round(h / 40), Math.round(max / 8)];
  });
  // The entrances' own canvas over everything: something is drawn in it
  const layer = window.psrptEntrances && window.psrptEntrances.el;
  if (layer && layer.width) {
    canvas.width = canvas.height = 64;
    ctx.drawImage(layer, 0, 0, 64, 64);
  }
  const entrance = !!layer && layer.width > 0 && ctx.getImageData(0, 0, canvas.width, canvas.height).data.some((v) => v > 0);
  return {
    cams,
    pads: [...document.querySelectorAll('.card .pad iframe')].filter((f) => f.contentDocument && f.contentDocument.querySelector('.controller, #gamepads, .fconsole')).length,
    names: [...document.querySelectorAll('.card .name')].filter((n) => n.offsetParent).length,
    entrance,
    note: !!document.querySelector('.toast.joined'),
    alert: (document.querySelector('.sc-who, .bigrow .v') || {}).textContent || '',
    heard: Object.assign({ now: performance.now() }, window.heard),
  };
}

const server = { now: await serve() };
const browser = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
const problems = [];
let checks = 0;
function check(what, good, got) {
  checks++;
  if (!good) problems.push(`${what}: ${JSON.stringify(got)}`);
  console.log(`${good ? 'ok' : 'FAILED'}  ${what}${good ? '' : `: ${JSON.stringify(got)}`}`);
}

/** All of these pages at once, as one OBS has them; what they show over some seconds. */
async function open(addresses) {
  // Half the size of a stream: drawn without a graphics card
  const context = await browser.newContext({ viewport: { width: 960, height: 540 } });
  await context.addInitScript(listen);
  const pages = [];
  for (const address of addresses) {
    const page = await context.newPage();
    const p = { address, page, sockets: 0, pending: new Set(), missing: [], seen: [] };
    page.on('websocket', () => { p.sockets++; });
    page.on('request', (r) => { if (r.url().startsWith('http')) p.pending.add(r); });
    page.on('requestfinished', (r) => p.pending.delete(r));
    page.on('requestfailed', (r) => p.pending.delete(r));
    page.on('response', (r) => {
      // CryptoPad's own pages name a logo that some of its skins do not have
      if (r.status() >= 400 && !/^\/pad\/.*\/logo\.\w+$/.test(new URL(r.url()).pathname)) p.missing.push(r.url());
    });
    page.on('pageerror', (e) => p.missing.push(String(e)));
    pages.push(p);
    // In the order they come, without waiting for each other
    page.goto(`http://localhost:${PORT}${address}`, { waitUntil: 'commit' }).catch((e) => p.missing.push(String(e)));
  }
  await wait(4000);
  for (const p of pages) p.early = [...p.pending];
  await watch(pages);
  return { context, pages, of: (address) => pages.find((p) => p.address === address) };
}

async function watch(pages) {
  for (const p of pages) p.seen = [];
  for (let i = 0; i < 24; i++) {
    await wait(250);
    // A page that never comes up answers nothing
    await Promise.all(pages.map(async (p) => {
      const seen = await Promise.race([p.page.evaluate(look).catch(() => null), wait(5000)]);
      if (seen) p.seen.push(seen);
    }));
  }
}

const most = (p, what) => Math.max(0, ...p.seen.map((s) => s[what]));
/** Every friend's webcam is there, in its place, and none stands still. */
function webcams(p) {
  const places = [0, 1, 2, 3, 4, 5, 6, 7].map((i) => {
    const seen = p.seen.map((s) => s.cams[i]).filter((cam) => cam);
    return { whose: [...new Set(seen.map(([slot]) => slot))].join(), lights: new Set(seen.map(([, light]) => light)).size };
  });
  check(`${p.address}: eight webcams, each its own, moving`,
    p.seen.length > 0 && p.seen.every((s) => s.cams.length === 8) && places.every((c, i) => c.whose === String(i + 1) && c.lights > 2), places);
}
function voices(p) {
  const { heard } = p.seen.at(-1) || { heard: { seconds: 0, since: 0, now: 0 } };
  // All of them, unless this computer is far too slow for the pages: then some are left out rather than late
  const share = heard.seconds * 1000 / (heard.now - heard.since);
  check(`${p.address}: the voices`, share > 0.6 && share < 1.1, { share, heard });
}
function connections({ pages }) {
  for (const p of pages) {
    const lasting = p.early.filter((r) => p.pending.has(r) && !r.frame().isDetached()).map((r) => r.url());
    check(`${p.address}: one connection of its own, no ordinary one kept`, p.sockets === 1 && !lasting.length, { sockets: p.sockets, lasting });
    check(`${p.address}: nothing missing`, !p.missing.length, p.missing);
  }
}

async function shoot({ pages }, name) {
  if (!pictures) return;
  for (const p of pages) await p.page.screenshot({ path: path.join(pictures, `${name}${p.address.replace(/[^a-z]+/g, '-')}.png`) });
}

try {
  // ---- one overlay with everything, the alerts and a scene
  const all = await open(['/', '/alerts', '/scene/lobby']);
  const whole = () => {
    webcams(all.of('/'));
    webcams(all.of('/scene/lobby'));
    check('/: everybody\'s controller and the console\'s', most(all.of('/'), 'pads') >= 9, most(all.of('/'), 'pads'));
    voices(all.of('/'));
    check('/: who comes in arrives in their entrance', all.of('/').seen.some((s) => s.entrance), all.of('/').seen.at(-1));
    check('/alerts: alerts come', new Set(all.of('/alerts').seen.map((s) => s.alert)).size > 1, all.of('/alerts').seen.map((s) => s.alert));
    check('/alerts: and are heard', most(all.of('/alerts'), 'heard') !== 0 && all.of('/alerts').seen.at(-1).heard.alerts > 0, all.of('/alerts').seen.at(-1));
  };
  whole();
  connections(all);
  await shoot(all, 'one');

  // ---- the app goes and comes back
  server.now.kill();
  await once(server.now, 'exit');
  await wait(1000);
  check('/: empty without the app', !(await all.of('/').page.evaluate(look)).names, 'names');
  server.now = await serve();
  await all.of('/').page.evaluate(() => { window.heard.seconds = window.heard.since = 0; });
  await wait(4000);
  await watch(all.pages);
  console.log('after the app came back:');
  whole();
  await all.context.close();

  // ---- the sources of the README, each by itself, and the alerts and the scene
  const parts = await open(['/?show=players', '/?show=pads', '/?show=cams', '/?show=combined', '/?show=twitch', '/alerts', '/scene/current']);
  check('/?show=players: everybody', most(parts.of('/?show=players'), 'names') >= 9, most(parts.of('/?show=players'), 'names'));
  check('/?show=pads: every controller', most(parts.of('/?show=pads'), 'pads') >= 9, most(parts.of('/?show=pads'), 'pads'));
  webcams(parts.of('/?show=cams'));
  check('/?show=combined: the console\'s controller', most(parts.of('/?show=combined'), 'pads') === 1, most(parts.of('/?show=combined'), 'pads'));
  // Who comes in arrives once on the stream: where the players are
  for (const p of parts.pages.filter((one) => one.address.startsWith('/?show='))) {
    const players = p.address === '/?show=players';
    check(`${p.address}: who comes in ${players ? 'arrives in their entrance' : 'has a note, no entrance'}`,
      p.seen.some((s) => s.entrance) === players && p.seen.some((s) => s.note) !== players, p.seen.map((s) => [s.entrance, s.note]));
  }
  webcams(parts.of('/scene/current'));
  voices(parts.of('/?show=players'));
  voices(parts.of('/?show=combined'));
  check('/alerts: heard beside all of them', parts.of('/alerts').seen.some((s) => s.heard.alerts > 0), parts.of('/alerts').seen.at(-1));
  connections(parts);
  await shoot(parts, 'parts');
} finally {
  await browser.close();
  server.now.kill();
}
console.log(`${checks} checks, ${problems.length} failed`);
assert.equal(problems.length, 0, problems.join('\n'));
