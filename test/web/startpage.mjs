// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Opens the start page of web/ in a real browser, from a server on this computer, and fails when it
// stays empty: a page whose scripts do not start shows its head and its foot and nothing between them.
// The Pages workflow does this before it publishes (.github/workflows/pages.yml); every other address
// than this computer's is unknown to the browser, so no server of ours is asked.
//
//   node test/web/startpage.mjs [folder]     (the browser: CHROME, or google-chrome)

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import http from 'node:http';

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml',
  '.png': 'image/png', '.ttf': 'font/ttf', '.webmanifest': 'application/manifest+json', '.json': 'application/json' };

if (!isMainThread) {
  // The server, on a thread of its own: the other one waits for the browser
  const root = workerData;
  http.createServer((request, response) => {
    const name = decodeURIComponent(new URL(request.url, 'http://127.0.0.1').pathname).replace(/\/$/, '/index.html');
    fs.readFile(path.join(root, path.normalize(name)), (error, data) => {
      response.writeHead(error ? 404 : 200, { 'Content-Type': TYPES[path.extname(name)] || 'application/octet-stream' });
      response.end(error ? '' : data);
    });
  }).listen(0, '127.0.0.1', function listening() {
    parentPort.postMessage(this.address().port);
  });
} else {
  const root = path.resolve(process.argv[2] || 'web');
  const server = new Worker(new URL(import.meta.url), { workerData: root });
  const port = await new Promise((resolve, reject) => {
    server.once('message', resolve);
    server.once('error', reject);
  });
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'ct-startpage-'));
  let shown = false;
  let r = null;
  // Twice: a browser that does not come up in time says nothing about the page
  for (let i = 0; i < 2 && !shown; i++) {
    r = spawnSync(process.env.CHROME || 'google-chrome', ['--headless=new', '--no-sandbox', '--disable-gpu', '--no-first-run',
      `--user-data-dir=${path.join(profile, String(i))}`, '--no-proxy-server', '--host-resolver-rules=MAP * ~NOTFOUND , EXCLUDE 127.0.0.1',
      '--enable-logging=stderr', '--virtual-time-budget=10000', '--dump-dom', `http://127.0.0.1:${port}/`],
    { encoding: 'utf8', timeout: 60000, maxBuffer: 64 * 1024 * 1024 });
    // In the page's file every card is hidden: its scripts show the one for this address
    const card = (r.stdout || '').match(/<section id="card-landing"[^>]*>/);
    shown = !!card && !/\shidden\b/.test(card[0]);
  }
  await server.terminate();
  try {
    fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
  } catch (e) {
    // the browser still writes there: the system's temporary folder is emptied by itself
  }
  if (shown) {
    console.log('the start page shows');
  } else {
    // What the page's scripts said, for whoever has to find out why
    const said = (r.stderr || '').split('\n').filter((line) => /CONSOLE/.test(line));
    console.log(`::error::The start page stays empty${r.error ? ` (${r.error.message})` : r.stdout ? '' : ' (the browser gave no page)'}`);
    console.log((said.length ? said : (r.stderr || '').split('\n').slice(-20)).join('\n'));
    process.exitCode = 1;
  }
}
