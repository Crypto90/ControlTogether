// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Every page of web/ can start: its scripts parse, and what they import is there, in every folder.
// One slip in a module the page imports, and a browser shows nothing of the page at all, while the
// tests of the other modules pass (modulegraph.mjs looks, in a node of its own).
// Run: node --test test/web

import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');

function look(...where) {
  const r = spawnSync(process.execPath, ['--experimental-vm-modules', '--no-warnings', path.join(here, 'modulegraph.mjs'), ...where],
    { cwd: root, encoding: 'utf8' });
  assert.equal(r.status, 0, r.stderr);
  return JSON.parse(r.stdout);
}

test('every page\'s scripts parse, and everything they import is there', () => {
  // The desktop's own OBS pages go into the phone apps beside the page (mobile/android/app/build.gradle.kts)
  const { problems, modules } = look('web', 'live/obs=gui/res/overlay', 'live/obs/alertmotion.js=gui/src/qml/scenes/AlertMotion.js');
  assert.deepEqual(problems, []);
  assert.ok(modules > 150, `${modules} modules`);
});

test('a slip is found, wherever it is', (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ct-modules-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const put = (name, text) => {
    fs.mkdirSync(path.dirname(path.join(dir, 'web', name)), { recursive: true });
    fs.writeFileSync(path.join(dir, 'web', name), text);
  };
  put('index.html', '<link rel="stylesheet" href="css/gone.css">\n<!-- <script src="js/not-meant.js"></script> -->\n<script type="module" src="js/app.js"></script>');
  put('sub/index.html', '<script type="module" src="../js/other.js"></script><script src="../js/old.js"></script>');
  put('js/app.js', "import { Panel } from './friends/panel.js';\nnew Panel();\n");
  put('js/friends/panel.js', "export class Pane {}\n");
  put('js/other.js', "import './friends/view.js';\nimport { a } from './live/gone.js';\na(new URL('./gone.svg', import.meta.url));\n");
  put('js/friends/view.js', 'export const broken = ;\n');
  put('js/old.js', 'function old( {\n');
  put('js/live/alone.js', "import { Pane } from '../friends/panel.js';\nimport { b } from '../friends/panel.js';\nb(Pane);\n");
  const { problems } = look(path.join(dir, 'web'));
  const found = (pattern) => assert.ok(problems.some((p) => pattern.test(p)), `${pattern}\n${problems.join('\n\n')}`);
  found(/index\.html: names "css\/gone\.css"/);
  found(/web\/js\/app\.js: .*'\.\/friends\/panel\.js' does not provide an export named 'Panel'/);
  found(/web\/js\/friends\/view\.js: does not parse: Unexpected token ';'/);
  found(/web\/js\/old\.js: does not parse/);
  found(/web\/js\/live\/alone\.js: .*export named 'b'/);
  found(/web\/js\/other\.js: names "\.\/gone\.svg"/);
  put('js/friends/view.js', 'export const fine = 1;\n');
  assert.ok(look(path.join(dir, 'web')).problems.some((p) => /web\/js\/other\.js: imports "\.\/live\/gone\.js", which is not there/.test(p)));
});
