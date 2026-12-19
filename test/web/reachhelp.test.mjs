// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a friend reads when the two routers could not connect: the page says the same steps as the
// apps (coplay/src/reachhelp.cpp, GuestUnreachedText), with the port browsers come in on.

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const { UNREACHED_TEXT } = await import(join(root, 'web', 'js', 'session.js'));

test('the page says the apps\' steps', () => {
  const source = readFileSync(join(root, 'coplay', 'src', 'reachhelp.cpp'), 'utf8');
  const body = source.slice(source.indexOf('std::string GuestUnreachedText'));
  // The text for a friend whose own router is fine, its pieces put together as the function does
  const pieces = [...body.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => JSON.parse(`"${m[1]}"`))
    .filter((p) => !p.startsWith('1. Your own router'));
  const [before, , ...rest] = [pieces.slice(0, 3).join(''), null, ...pieces.slice(3)];
  assert.equal(UNREACHED_TEXT, `${before}9411${rest.join('')}`);
});

test('a line for each step', () => {
  const lines = UNREACHED_TEXT.split('\n');
  assert.equal(lines.length, 4);
  for (let i = 1; i < 4; i++) assert.ok(lines[i].startsWith(`${i}. `), lines[i]);
});
