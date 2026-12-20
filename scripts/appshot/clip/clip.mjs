#!/usr/bin/env node
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Pictures and videos of clips (docs/clips.md), made by the app's own code and by nobody's hand: a made-up evening
// (evening.js) is played and kept as a real clip, the page's own encoder makes its videos, and the window "Your
// clip" is photographed with it.
//
//   node scripts/appshot/clip/clip.mjs --site <the website's folder> --out <folder> [--pieces <folder>]
//        [--names Alex,Nova,Leo,Mia] [--looks wide,upright] [--shot <file.png>=<look>[:<tab>] …] [--keep]
//
//   --site     the website's folder: the game is its js/game.js
//   --pieces   released looks' signed files: plates.json (the looks server's list), skins/ and plates/; without it
//              everybody has a free colour and a plain name. Pictures made with it stay out of the repository
//   --names    other names for the four people
//   --looks    the videos to make (evening.js LOOKS)
//   --shot     the window with this look chosen, on this tab (People, Picture, Extras, Sound)
//   --keep     take the clip.ctclip that is in the folder already
//
// Needs Node 22 and Chrome (CHROME= for another path); nothing else, and nothing leaves this computer.

import { spawn } from 'node:child_process';
import { createReadStream, createWriteStream, existsSync, mkdirSync, mkdtempSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { dirname, extname, join, normalize, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

process.removeAllListeners('warning');
const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, '../../..');
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const TYPES = { '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8',
  '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg', '.webp': 'image/webp', '.json': 'application/json', '.woff2': 'font/woff2' };

const o = { looks: '', shots: [] };
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (a === '--site') o.site = process.argv[++i];
  else if (a === '--out') o.out = process.argv[++i];
  else if (a === '--pieces') o.pieces = process.argv[++i];
  else if (a === '--names') o.names = process.argv[++i];
  else if (a === '--looks') o.looks = process.argv[++i];
  else if (a === '--shot') o.shots.push(process.argv[++i]);
  else if (a === '--keep') o.keep = true;
  else throw new Error(`Unknown option ${a}`);
}
if (!o.site || !o.out) throw new Error('Needed: --site <the website\'s folder> --out <folder>');
mkdirSync(o.out, { recursive: true });

const folders = { site: o.site, web: join(ROOT, 'web'), shot: join(ROOT, 'scripts/appshot'), out: o.out, pieces: o.pieces };
const server = createServer((req, res) => {
  const path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  const [, first, ...rest] = path.split('/');
  if (first === 'put' && req.method === 'POST') {
    const file = join(o.out, rest[0].replace(/[^a-z0-9.-]/gi, ''));
    req.pipe(createWriteStream(file)).on('finish', () => res.writeHead(204).end());
    return;
  }
  const base = folders[first] && resolve(folders[first]);
  const file = base && normalize(join(base, ...rest));
  if (!base || !file.startsWith(base + sep) || !existsSync(file) || !statSync(file).isFile()) {
    res.writeHead(404).end();
    return;
  }
  res.writeHead(200, { 'content-type': TYPES[extname(file)] || 'application/octet-stream', 'content-length': statSync(file).size, 'cache-control': 'no-store' });
  createReadStream(file).pipe(res);
});
await new Promise((ok) => server.listen(0, '127.0.0.1', ok));
const origin = `http://127.0.0.1:${server.address().port}`;

const profile = mkdtempSync(join(tmpdir(), 'clip-shot-'));
const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--no-default-browser-check', '--hide-scrollbars',
  '--mute-audio', '--autoplay-policy=no-user-gesture-required', '--disable-background-networking', '--disable-component-update', '--password-store=basic', '--use-mock-keychain',
  'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const address = await new Promise((ok, fail) => {
  let said = '';
  chrome.stderr.on('data', (d) => {
    said += d;
    const m = /DevTools listening on (ws:\/\/\S+)/.exec(said);
    if (m) ok(m[1]);
  });
  chrome.on('exit', () => fail(new Error(`Chrome ended: ${said.slice(-400)}`)));
});

const socket = new WebSocket(address);
await new Promise((ok, fail) => {
  socket.addEventListener('open', ok);
  socket.addEventListener('error', () => fail(new Error('No connection to Chrome')));
});
let id = 0;
const waiting = new Map();
const loaded = new Map();
socket.addEventListener('message', (e) => {
  const m = JSON.parse(e.data);
  if (m.id) {
    const { ok, fail, method } = waiting.get(m.id);
    waiting.delete(m.id);
    if (m.error) fail(new Error(`${method}: ${m.error.message}`));
    else ok(m.result);
  } else if (m.method === 'Page.loadEventFired' && loaded.has(m.sessionId)) loaded.get(m.sessionId)();
  else if (m.method === 'Runtime.consoleAPICalled' && ['error', 'warning'].includes(m.params.type)) console.error('  page:', m.params.args.map((a) => a.value ?? a.description).join(' ').slice(0, 600));
  else if (m.method === 'Runtime.exceptionThrown') console.error('  page:', (m.params.exceptionDetails.exception || {}).description || m.params.exceptionDetails.text);
});
const call = (method, params = {}, sessionId = undefined) => new Promise((ok, fail) => {
  waiting.set(++id, { ok, fail, method });
  socket.send(JSON.stringify({ id, method, params, sessionId }));
});

/** Opens a page, waits until its title says it is done, and hands on what it can be asked. */
async function page(path, width, height, dpr = 1) {
  const { targetId } = await call('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await call('Target.attachToTarget', { targetId, flatten: true });
  const send = (m, p) => call(m, p, sessionId);
  await send('Page.enable');
  await send('Runtime.enable');
  await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: dpr, mobile: false });
  const here = new Promise((ok) => loaded.set(sessionId, ok));
  await send('Page.navigate', { url: origin + path });
  await here;
  const ask = async (expression) => {
    const r = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error((r.exceptionDetails.exception || {}).description || r.exceptionDetails.text);
    return r.result.value;
  };
  const title = await ask('new Promise((ok) => { const look = () => (document.title === "done" || document.title.startsWith("failed") ? ok(document.title) : setTimeout(look, 100)); look(); })');
  if (title !== 'done') throw new Error(title);
  return { send, ask, close: () => call('Target.closeTarget', { targetId }) };
}

let problem = null;
try {
  const pieces = `${o.pieces ? '&pieces' : ''}${o.names ? `&names=${encodeURIComponent(o.names)}` : ''}`;
  if (!o.keep || o.looks) {
    const from = Date.now();
    const p = await page(`/shot/clip/record.html?looks=${o.looks}${pieces}${o.keep ? '&keep' : ''}`, 1920, 1400);
    await p.close();
    console.log(`clip.ctclip ${(statSync(join(o.out, 'clip.ctclip')).size / 1e6).toFixed(1)} MB${o.looks ? ` and ${o.looks}` : ''}, ${((Date.now() - from) / 1000).toFixed(0)} s`);
  }
  for (const shot of o.shots) {
    const [file, what] = shot.split('=');
    const [look, tab = ''] = what.split(':');
    const p = await page(`/shot/clip/window.html?look=${look}&tab=${tab}${pieces}`, 1240, 850, 2);
    const r = await p.send('Page.captureScreenshot', { format: 'png' });
    writeFileSync(file, Buffer.from(r.data, 'base64'));
    await p.close();
    console.log(file);
  }
} catch (e) {
  problem = e;
}
const gone = new Promise((ok) => chrome.on('exit', ok));
chrome.removeAllListeners('exit');
chrome.on('exit', () => {});
chrome.kill();
await Promise.race([gone, new Promise((ok) => setTimeout(ok, 3000))]);
server.close();
rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
if (problem) {
  console.error(problem.message);
  process.exit(1);
}
process.exit(0);
