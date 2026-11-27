// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The carry-over between the page's two addresses (web/js/carry.js) in a real browser, with two
// addresses of this machine as the old one and the new one: http://127.0.0.1:<port> (old) and
// http://localhost:<port> (new), two different sites as play.gamernova.net and
// play.controltogether.com are. Both serve web/ as it is; only js/servers.js names these two
// addresses. A friends server (php -S, server/friends) has exactly these two origins allowed, as
// the servers on gamernova.net will. Google Chrome runs headless with a profile of its own in a
// temporary folder (not the user's), driven over the DevTools protocol, with real clicks.
//
//   node --experimental-default-type=module test/web/carry-two-origins.mjs [folder for pictures]
//
// What it checks: the offer shows only at the new address; a click opens carry.html of the old
// address as a window of its own; the friends (identity, a friend, a chat), the name, the recent
// sessions and settings come over, and the page shows what came; the new address is a device of
// its own (other device keys, not exportable) and gets a friend's next message, and so does the old
// address, which keeps everything; the offer does not come again. Then: a page of a third
// address that opens carry.html itself gets nothing, and carry.html in a frame does nothing.
// Not a part of the usual test run (it needs Chrome and php); docs/web-guests.md says when to run it.

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { FriendsClient } from '../../web/js/friends/client.js';
import { MemoryStore } from '../../web/js/friends/store.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..', '..');
const web = path.join(root, 'web');
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const shots = process.argv[2] ? path.resolve(process.argv[2]) : '';
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const cleanup = [];
let failures = 0;

function check(what, ok, detail = '') {
  console.log(`${ok ? 'ok    ' : 'FAILED'} ${what}${ok || !detail ? '' : `: ${typeof detail === 'string' ? detail : JSON.stringify(detail)}`}`);
  if (!ok) failures++;
}

function freePort(host = '127.0.0.1') {
  return new Promise((resolve, reject) => {
    const s = net.createServer();
    s.on('error', reject);
    s.listen(0, host, () => {
      const { port } = s.address();
      s.close(() => resolve(port));
    });
  });
}

const TYPES = {
  '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.svg': 'image/svg+xml', '.png': 'image/png', '.json': 'application/json', '.webmanifest': 'application/manifest+json',
  '.woff2': 'font/woff2', '.jpg': 'image/jpeg', '.wasm': 'application/wasm',
};

/** web/ as GitHub Pages serves it, with servers.js naming the two test addresses; extra: path -> HTML. */
function serve(host, port, servers, extra = {}) {
  const server = http.createServer((req, res) => {
    const url = new URL(req.url, `http://${req.headers.host}`);
    // The room list and the meeting point, here instead of gamernova.net: an empty answer, so the test stays on this machine
    if (url.pathname === '/none') {
      res.writeHead(200, { 'Content-Type': 'text/plain', 'Access-Control-Allow-Origin': '*', 'Cache-Control': 'no-store' });
      res.end('');
      return;
    }
    if (extra[url.pathname]) {
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-store' });
      res.end(extra[url.pathname]);
      return;
    }
    if (url.pathname === '/js/servers.js') {
      res.writeHead(200, { 'Content-Type': TYPES['.js'], 'Cache-Control': 'no-store' });
      res.end(servers);
      return;
    }
    const file = path.join(web, decodeURIComponent(url.pathname === '/' ? '/index.html' : url.pathname));
    if (!file.startsWith(web + path.sep) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
      res.writeHead(404, { 'Content-Type': 'text/plain' });
      res.end('not here');
      return;
    }
    // As play.gamernova.net answers today: no Cross-Origin-Opener-Policy (it would cut the window off from its opener)
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store',
      'X-Frame-Options': 'SAMEORIGIN', 'X-Content-Type-Options': 'nosniff' });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(port, host, () => {
    cleanup.push(() => server.close());
    resolve();
  }));
}

async function friendsServer(origins) {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'psrpt-carry-friends-'));
  fs.mkdirSync(path.join(work, 'www'));
  fs.mkdirSync(path.join(work, 'data'));
  fs.copyFileSync(path.join(root, 'server', 'friends', 'psrpt_friends.php'), path.join(work, 'www', 'psrpt_friends.php'));
  const port = await freePort();
  const log = fs.openSync(path.join(work, 'php.log'), 'w');
  const proc = spawn('php', ['-S', `127.0.0.1:${port}`, '-t', path.join(work, 'www')], {
    env: { ...process.env, PSRPT_FRIENDS_DIR: path.join(work, 'data'), PSRPT_FRIENDS_ORIGINS: origins.join(','), PSRPT_FRIENDS_CORS: '*',
      PSRPT_FRIENDS_IDENTITIES_PER_HOUR: '1000', PSRPT_FRIENDS_REQUESTS_PER_HOUR: '1000', PSRPT_FRIENDS_BUNDLES_PER_HOUR: '10000',
      PSRPT_FRIENDS_LINKS_PER_HOUR: '1000', PSRPT_FRIENDS_CODE_LOOKUPS_PER_HOUR: '1000', PSRPT_FRIENDS_CODE_PUTS_PER_HOUR: '1000' },
    stdio: ['ignore', log, log],
  });
  cleanup.push(() => {
    proc.kill('SIGKILL');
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

// ------------------------------------------------------------------ Chrome over the DevTools protocol

class Cdp {
  #ws;
  #id = 0;
  #waiting = new Map();
  #listeners = [];

  static async open(url) {
    const c = new Cdp();
    c.#ws = new WebSocket(url);
    await new Promise((resolve, reject) => {
      c.#ws.onopen = resolve;
      c.#ws.onerror = reject;
    });
    c.#ws.onmessage = (m) => {
      const msg = JSON.parse(m.data);
      if (msg.id && c.#waiting.has(msg.id)) {
        const { resolve, reject } = c.#waiting.get(msg.id);
        c.#waiting.delete(msg.id);
        if (msg.error) reject(new Error(`${msg.error.message} ${msg.error.data || ''}`));
        else resolve(msg.result);
      } else if (msg.method) {
        for (const l of c.#listeners) l(msg);
      }
    };
    return c;
  }

  send(method, params = {}, sessionId = undefined) {
    const id = ++this.#id;
    this.#ws.send(JSON.stringify({ id, method, params, ...(sessionId ? { sessionId } : {}) }));
    return new Promise((resolve, reject) => this.#waiting.set(id, { resolve, reject }));
  }

  on(fn) {
    this.#listeners.push(fn);
  }

  close() {
    this.#ws.close();
  }
}

async function chrome() {
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'psrpt-carry-chrome-'));
  const proc = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run',
    '--no-default-browser-check', '--disable-extensions', '--disable-sync', '--mute-audio', '--window-size=1280,900', 'about:blank'],
  { stdio: 'ignore' });
  cleanup.push(() => {
    proc.kill('SIGKILL');
    fs.rmSync(profile, { recursive: true, force: true });
  });
  const file = path.join(profile, 'DevToolsActivePort');
  for (let i = 0; i < 200 && !fs.existsSync(file); i++) await sleep(50);
  const [port, wsPath] = fs.readFileSync(file, 'utf8').trim().split('\n');
  return Cdp.open(`ws://127.0.0.1:${port}${wsPath}`);
}

/** A tab: open at url, attached, with helpers. */
async function tab(cdp, url, { width = 1280, height = 900, mobile = false } = {}) {
  const { targetId } = await cdp.send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await cdp.send('Target.attachToTarget', { targetId, flatten: true });
  const t = {
    targetId, sessionId,
    /** What the page said went wrong: script errors, refused loads (CSP), errors in its console. */
    errors: [],
    /** Every address the page asked for. */
    requests: [],
    send: (m, p) => cdp.send(m, p, sessionId),
    async eval(expression) {
      const r = await t.send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
      if (r.exceptionDetails) throw new Error(`${expression.slice(0, 80)}: ${r.exceptionDetails.exception ? r.exceptionDetails.exception.description : r.exceptionDetails.text}`);
      return r.result.value;
    },
    async until(what, expression, ms = 20000) {
      const end = Date.now() + ms;
      let last;
      for (;;) {
        try {
          last = await t.eval(expression);
          if (last) return last;
        } catch (e) {
          last = e.message; // between two pages
        }
        if (Date.now() > end) throw new Error(`waited in vain for ${what} (${JSON.stringify(last)})`);
        await sleep(150);
      }
    },
    async go(to) {
      await t.send('Page.navigate', { url: to });
      await sleep(200);
      await t.until(`${to} to load`, `document.readyState === 'complete' && location.href.startsWith(${JSON.stringify(to.split('?')[0])})`);
    },
    /** A real click (a user gesture, which window.open needs) in the middle of an element. */
    async click(selector) {
      const box = await t.until(`${selector} on screen`, `(() => { const e = document.querySelector(${JSON.stringify(selector)});
        if (!e || e.hidden || e.offsetParent === null) return null; e.scrollIntoView({ block: 'center' });
        const r = e.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`);
      for (const type of ['mousePressed', 'mouseReleased']) {
        await t.send('Input.dispatchMouseEvent', { type, x: box.x, y: box.y, button: 'left', clickCount: 1 });
      }
    },
    async shot(name) {
      if (!shots) return;
      const { data } = await t.send('Page.captureScreenshot', { format: 'png' });
      fs.writeFileSync(path.join(shots, `${name}.png`), Buffer.from(data, 'base64'));
    },
  };
  cdp.on((msg) => {
    if (msg.sessionId !== sessionId) return;
    if (msg.method === 'Runtime.exceptionThrown') t.errors.push(msg.params.exceptionDetails.text);
    if (msg.method === 'Log.entryAdded' && msg.params.entry.level === 'error') t.errors.push(msg.params.entry.text);
    if (msg.method === 'Runtime.consoleAPICalled' && msg.params.type === 'error') t.errors.push(JSON.stringify(msg.params.args.map((a) => a.value)));
    if (msg.method === 'Network.requestWillBeSent') t.requests.push(msg.params.request.url);
  });
  await t.send('Page.enable');
  await t.send('Runtime.enable');
  await t.send('Log.enable');
  await t.send('Network.enable');
  await t.send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile });
  if (url) await t.go(url);
  return t;
}

/** The friends state as the page keeps it in IndexedDB, only read: fp, device id, chats, whether the device keys are exportable. */
const READ_STATE = `new Promise((resolve) => {
  const r = indexedDB.open('psrpt-friends');
  r.onupgradeneeded = () => r.transaction.abort();
  r.onerror = () => resolve(null);
  r.onsuccess = () => {
    const db = r.result;
    if (!db.objectStoreNames.contains('state')) { db.close(); resolve(null); return; }
    const g = db.transaction('state').objectStore('state').get('state');
    g.onsuccess = () => {
      db.close();
      const s = g.result;
      if (!s) { resolve(null); return; }
      const texts = [];
      for (const c of Object.values(s.chats || {})) for (const m of (c.messages || c.m || [])) texts.push(m.text);
      resolve({ fp: s.fp, device: s.device && s.device.id, spkExportable: !!(s.device && s.device.spk && s.device.spk.ecdh && s.device.spk.ecdh.extractable),
        friends: Object.keys(s.friends || {}), chatsText: JSON.stringify(s.chats || {}), texts });
    };
    g.onerror = () => { db.close(); resolve(null); };
  };
})`;

// ------------------------------------------------------------------ the run

async function main() {
  if (!fs.existsSync(CHROME)) {
    console.log(`skipped: no Chrome at ${CHROME} (set CHROME)`);
    return;
  }
  if (spawnSync('php', ['-v'], { stdio: 'ignore' }).status !== 0) {
    console.log('skipped: php is not installed');
    return;
  }
  if (shots) fs.mkdirSync(shots, { recursive: true });
  const oldPort = await freePort();
  const newPort = await freePort();
  const evilPort = await freePort();
  const OLD = `http://127.0.0.1:${oldPort}`;
  const NEW = `http://localhost:${newPort}`;
  const EVIL = `http://localhost:${evilPort}`;
  const friendsUrl = await friendsServer([OLD, NEW]);
  const servers = fs.readFileSync(path.join(web, 'js', 'servers.js'), 'utf8')
    .replace(/export const PAGE_URL = '[^']*';/, `export const PAGE_URL = '${NEW}/';`)
    .replace(/export const OLD_PAGE_URL = '[^']*';/, `export const OLD_PAGE_URL = '${OLD}/';`);
  if (!servers.includes(`'${NEW}/'`) || !servers.includes(`'${OLD}/'`)) throw new Error('servers.js has no PAGE_URL or OLD_PAGE_URL to replace');
  // A page of a third address that opens carry.html itself, and one that puts it in a frame
  const evil = {
    '/open.html': `<!doctype html><button id="b">x</button><script>
      window.got = []; addEventListener('message', (e) => window.got.push(e.origin));
      document.getElementById('b').onclick = () => { window.w = window.open('${OLD}/carry.html#AbCdEfGhIjKlMnOpQrStUv', 'x', 'popup=yes'); };
      </script>`,
    '/frame.html': `<!doctype html><script>window.got = []; addEventListener('message', (e) => window.got.push(e.origin));</script>
      <iframe id="f" src="${OLD}/carry.html#AbCdEfGhIjKlMnOpQrStUv"></iframe>`,
  };
  await serve('127.0.0.1', oldPort, servers);
  await serve('localhost', newPort, servers);
  await serve('localhost', evilPort, servers, evil);
  // On a machine's own address the page takes servers of its own (js/app.js LOCAL): nothing goes to gamernova.net
  const q = `?friends=${encodeURIComponent(friendsUrl)}&rooms=${encodeURIComponent(`${NEW}/none`)}&meet=${encodeURIComponent(`${NEW}/none`)}`
    + `&links=${encodeURIComponent(`${NEW}/none`)}`;

  const cdp = await chrome();
  await cdp.send('Target.setDiscoverTargets', { discover: true });
  const popups = [];
  // Every page the browser opens, with its address as it changes
  cdp.on((msg) => {
    if (msg.method !== 'Target.targetCreated' && msg.method !== 'Target.targetInfoChanged') return;
    const info = msg.params.targetInfo;
    if (info.type !== 'page') return;
    const known = popups.find((x) => x.targetId === info.targetId);
    if (known) {
      Object.assign(known, info);
      known.urls.push(info.url);
    } else {
      popups.push({ ...info, urls: [info.url] });
    }
  });

  // Bob, a friend, in this process
  const bob = new FriendsClient({ timers: false });
  await bob.setStorage(new MemoryStore());
  await bob.setServer(friendsUrl);
  await bob.setProfile('Bob');
  await bob.enable();
  await bob.idle();

  // ---- the old address: Alice uses the page there, friends on, a friend, a chat, settings
  const old = await tab(cdp, `${OLD}/${q}`);
  check('the old address shows no offer', await old.eval(`document.getElementById('carry').hidden`));
  const alice = await old.eval(`(async () => {
    const { FriendsClient } = await import('./js/friends/client.js');
    const { IndexedDbStore } = await import('./js/friends/store.js');
    const c = new FriendsClient({ timers: false });
    await c.setStorage(new IndexedDbStore());
    await c.setServer(${JSON.stringify(friendsUrl)});
    await c.setProfile('Alice');
    await c.enable();
    await c.idle();
    await c.sendRequest(${JSON.stringify(bob.link)}, '');
    await c.idle();
    window.alice = c;
    return { fp: c.fingerprint, code: c.friendCode };
  })()`);
  await bob.refresh();
  await bob.idle();
  await bob.accept(alice.fp);
  await bob.idle();
  await bob.send(alice.fp, 'Hi Alice, before the move');
  await bob.idle();
  await old.eval(`(async () => { await window.alice.refresh(); await window.alice.idle(); await window.alice.send(${JSON.stringify(bob.fingerprint)}, 'Hi Bob'); await window.alice.idle(); window.alice.close(); return true; })()`);
  await old.eval(`(() => {
    localStorage.setItem('psrpt.friends', '1');
    localStorage.setItem('psrpt.name', 'Alice');
    localStorage.setItem('psrpt.volume', '35');
    localStorage.setItem('psrpt.rumble', '0');
    localStorage.setItem('psrpt.micDevice', 'an-id-of-the-old-address');
    // An invite with this machine's meeting point, as a host on it writes one: its lookup stays here too
    localStorage.setItem('psrpt.recent', JSON.stringify([{ invite: ${JSON.stringify(`${NEW}/#AAAAAAAAAAAAAAAAAAAAAA?meet=${encodeURIComponent(`${NEW}/none`)}`)},
      host: 'Bob', console: 'ps5', title: '', game: 'Astro Bot', cover: '', joined: 1764000000000 }]));
    return true;
  })()`);
  const oldBefore = await old.eval(READ_STATE);
  check('the old address keeps the friends in IndexedDB', !!oldBefore && oldBefore.fp === alice.fp, oldBefore);

  // ---- the new address: the offer
  const page = await tab(cdp, `${NEW}/${q}`);
  await page.until('the offer', `!document.getElementById('carry').hidden`);
  check('the new address offers it', (await page.eval(`document.getElementById('carry-title').textContent`)).startsWith('Bring over your friends and settings from 127.0.0.1:'));
  check('with both addresses in it', await page.eval(`[...document.querySelectorAll('#carry [data-host]')].map((e) => e.textContent).join(' > ')`) === `127.0.0.1:${oldPort} > localhost:${newPort}`);
  await page.shot('1-offer');

  // ---- one click: the window of the old address, then the page again with everything
  const before = popups.length;
  await page.click('#carry-go');
  const popup = await (async () => {
    for (let i = 0; i < 100; i++) {
      const p = popups.slice(before).find((x) => x.urls.some((u) => u.startsWith(`${OLD}/carry.html`)));
      if (p) return p;
      await sleep(50);
    }
    return null;
  })();
  check('a click opens carry.html of the old address as a window of its own', !!popup, popups.map((p) => p.url));
  check('the word for this try is in its address, after the #', !!popup && popup.urls.some((u) => /\/carry\.html#[A-Za-z0-9_-]{22}$/.test(u)), popup && popup.urls);
  await page.until('the page loaded again with what came over', `document.getElementById('carry').dataset.state === 'done' && !document.getElementById('carry').hidden`, 30000);
  const done = await page.eval(`({ title: document.getElementById('carry-title').textContent, text: document.getElementById('carry-text').textContent })`);
  check('it says what came over', done.title === 'Your friends and settings are here'
    && done.text.includes('your name, your friends and chats, 1 recent session and your settings'), done);
  await page.shot('2-done');
  const after = await page.eval(`({ name: localStorage.getItem('psrpt.name'), volume: localStorage.getItem('psrpt.volume'), rumble: localStorage.getItem('psrpt.rumble'),
    mic: localStorage.getItem('psrpt.micDevice'), carry: localStorage.getItem('psrpt.carry'), friends: localStorage.getItem('psrpt.friends'),
    recent: JSON.parse(localStorage.getItem('psrpt.recent') || '[]').length, field: document.getElementById('join-name').value })`);
  check('the name, settings and recent sessions are here, the old microphone id is not', after.name === 'Alice' && after.volume === '35' && after.rumble === '0'
    && after.recent === 1 && after.mic === null && after.field === 'Alice', after);
  check('friends are on, and the offer is done', after.friends === '1' && after.carry === 'done', after);
  const newState = await page.until('the friends state at the new address', READ_STATE);
  check('the same identity at the new address', newState.fp === alice.fp, newState);
  check('as a device of its own, keys not exportable', newState.device !== oldBefore.device && !newState.spkExportable, newState);
  check('with the friend and the chat', newState.friends.includes(bob.fingerprint) && newState.chatsText.includes('Hi Alice, before the move'), newState);
  const closed = await (async () => {
    for (let i = 0; i < 60; i++) {
      const { targetInfos } = await cdp.send('Target.getTargets');
      if (!targetInfos.some((x) => x.targetId === popup.targetId)) return true;
      await sleep(100);
    }
    return false;
  })();
  check('the window closed itself', closed);

  // ---- both addresses go on: Bob writes once, both get it
  await bob.refresh();
  await bob.idle();
  await bob.send(alice.fp, 'Welcome at the new address');
  await bob.idle();
  await page.go(`${NEW}/${q}`);
  await page.until('the message at the new address', `${READ_STATE}.then((s) => s && s.chatsText.includes('Welcome at the new address'))`, 30000);
  check('the new address gets the friend\'s next message', true);
  check('and offers nothing any more', await page.eval(`document.getElementById('carry').hidden`));
  await old.go(`${OLD}/${q}`);
  await old.until('the message at the old address', `${READ_STATE}.then((s) => s && s.chatsText.includes('Welcome at the new address'))`, 30000);
  const oldAfter = await old.eval(READ_STATE);
  check('the old address keeps everything and stays the device it was', oldAfter.device === oldBefore.device
    && (await old.eval(`localStorage.getItem('psrpt.name')`)) === 'Alice', oldAfter);

  // ---- a page of another address gets nothing
  const bad = await tab(cdp, `${EVIL}/open.html`);
  const n = popups.length;
  await bad.click('#b');
  await sleep(2500);
  const badPopup = popups.slice(n).find((x) => x.urls.some((u) => u.startsWith(`${OLD}/carry.html`)));
  check('a third address can open carry.html', !!badPopup);
  check('but gets nothing from it', (await bad.eval('window.got.length')) === 0);
  if (badPopup) {
    const { sessionId } = await cdp.send('Target.attachToTarget', { targetId: badPopup.targetId, flatten: true });
    const r = await cdp.send('Runtime.evaluate', { expression: `document.body.dataset.state`, returnByValue: true }, sessionId);
    check('the window there waits for an answer that does not come', r.result.value === 'handing', r.result.value);
    const { data } = await cdp.send('Page.captureScreenshot', { format: 'png' }, sessionId);
    if (shots) fs.writeFileSync(path.join(shots, '4-window-elsewhere.png'), Buffer.from(data, 'base64'));
  }
  const framed = await tab(cdp, `${EVIL}/frame.html`);
  await sleep(1500);
  check('carry.html in a frame hands nothing to the page around it', (await framed.eval('window.got.length')) === 0);
  // The window as it looks on its own (opened without the page at the new address)
  const alone = await tab(cdp, `${OLD}/carry.html`, { width: 480, height: 600 });
  await alone.until('its words', `document.body.dataset.state === 'failed'`);
  check('carry.html on its own says where to start', (await alone.eval(`document.getElementById('carry-problem').textContent`)).startsWith(`Open this from localhost:${newPort}`));
  await alone.shot('3-window-alone');
  check('carry.html loads without an error (its strict CSP refuses nothing it needs)', alone.errors.length === 0, alone.errors);
  check('the page went through all of it without an error', page.errors.length === 0, page.errors);
  const elsewhere = [...page.requests, ...old.requests, ...alone.requests]
    .filter((u) => !u.startsWith('data:') && !u.startsWith(`${OLD}/`) && !u.startsWith(`${NEW}/`) && !u.startsWith(friendsUrl));
  check('nothing went anywhere but these addresses and the friends server', elsewhere.length === 0, [...new Set(elsewhere)]);

  // ---- the offer on a phone, and "No thanks"
  const phone = await tab(cdp, `${NEW}/${q}`, { width: 390, height: 844, mobile: true });
  await phone.eval(`localStorage.clear(); indexedDB.deleteDatabase('psrpt-friends'); true`);
  await phone.go(`${NEW}/${q}`);
  await phone.until('the offer on a phone', `!document.getElementById('carry').hidden`);
  await phone.shot('5-offer-phone');
  await phone.click('#carry-no');
  check('"No thanks" puts it away for good', (await phone.eval(`localStorage.getItem('psrpt.carry')`)) === 'no');
  await phone.go(`${NEW}/${q}`);
  check('and it stays away', await phone.eval(`document.getElementById('carry').hidden`));

  bob.close();
  cdp.close();
}

try {
  await main();
} catch (e) {
  console.log(`FAILED ${e.stack || e}`);
  failures++;
} finally {
  for (const f of cleanup.reverse()) {
    try {
      f();
    } catch (e) {
      // gone already
    }
  }
}
console.log(failures ? `${failures} failed` : 'all passed');
process.exit(failures ? 1 : 0);
