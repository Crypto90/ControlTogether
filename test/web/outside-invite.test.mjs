// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// An invite from outside the phone apps (a link, a QR code, another app) is asked about before it is
// joined: both apps say the same words (OutsideInvite.kt, OutsideInvite.swift), and every way in from
// outside goes through the question.
// Run: node --experimental-default-type=module --test test/web/*.test.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const mobile = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'mobile');
const android = (file) => fs.readFileSync(path.join(mobile, 'android/app/src/main/java/net/gamernova/controltogether', file), 'utf8');
const ios = (file) => fs.readFileSync(path.join(mobile, 'ios/ControlTogether', file), 'utf8');

/** The sentences and answers of a file: its texts with a word in them, what is put in written the same way. */
function words(source) {
  const code = source.replace(/\/\*[\s\S]*?\*\//g, '').replace(/^\s*\/\/.*$/gm, '').replace(/\/\/\/?.*$/gm, '');
  return [...code.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => m[1].replace(/\\\((\w+)\)|\$(\w+)/g, (_, a, b) => `{${a || b}}`))
    .filter((t) => /[a-z]{2}/i.test(t) && !/^(ps4|ps5|xbox|pc|people)$/.test(t)).sort();
}

test('the question has the same words on Android and on an iPhone', () => {
  const dialog = android('ui/SessionDialogs.kt');
  const from = dialog.indexOf('fun OutsideInviteDialog');
  const own = words(android('OutsideInvite.kt').replace(/^(package|import) .*$/gm, '')).concat(words(dialog.slice(from, dialog.indexOf('/**', from))));
  const theirs = words(ios('OutsideInvite.swift'));
  assert.ok(own.length > 20);
  assert.deepEqual([...new Set(own)].sort(), [...new Set(theirs)].sort());
});

test('a link, another app and Shortcuts are asked about, the app\'s own shortcut is not', () => {
  const main = android('MainActivity.kt');
  assert.match(main, /override fun onNewIntent\(intent: Intent\) \{\s*super\.onNewIntent\(intent\)\s*readLink\(intent\)\s*if \(link\.isNotEmpty\(\)\) joinFromOutside\(link\)\s*\}/);
  assert.equal((main.match(/\bjoin\(link\)/g) || []).length, 0);
  assert.match(android('Automation.kt'), /val asked = intent\.getStringExtra\("own"\) != own\(activity\)/);
  const app = ios('App.swift');
  const open = app.slice(app.indexOf('func open(_ text: String)'), app.indexOf('func joinOutside('));
  assert.ok(open.includes('outside = ') && !/\b(join|openQueue)\(/.test(open.replace(/\/\/.*$/gm, '')));
  assert.match(ios('Automation.swift'), /pending = \.join\(invite, asked: true\)/);
});

test('joined from outside, the microphone and the webcam wait for the player', () => {
  assert.match(android('MainActivity.kt'), /val camToo = keep\.camOnStart && hasCamera && !quiet\s*if \(keep\.voiceOn && !quiet\)/);
  assert.match(ios('App.swift'), /p == \.playing, !quiet else \{ return \}\s*self\.startVoiceAndCam\(s\)/);
});
