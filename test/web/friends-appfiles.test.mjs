// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A backup of the friends out of the phone, tablet and TV apps (web/js/friends/appfiles.js): the app saves
// the file and says how it went, and only a file that was written is called saved.
// Run: node --experimental-default-type=module --test test/web/*.test.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { AppFiles } from '../../web/js/friends/appfiles.js';
import { NO_FILES_RESTORE, backupSavedText } from '../../web/js/friends/view.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const read = (file) => fs.readFileSync(path.join(root, file), 'utf8');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

test('the file goes to the app, which says how it went', async () => {
  const sent = [];
  const files = new AppFiles((m) => sent.push(m), 20);
  for (const [said, heard] of [['saved', 'saved'], ['cancelled', 'cancelled'], ['none', 'none'], ['failed', 'failed'], ['', 'failed'], ['what', 'failed']]) {
    const saving = files.save('friends.psrpt-backup', 'sealed');
    const { type, id, name, text } = sent.at(-1);
    assert.deepEqual({ type, name, text }, { type: 'save-file', name: 'friends.psrpt-backup', text: 'sealed' });
    files.answered(id, said);
    assert.equal(await saving, heard);
  }
  assert.equal(new Set(sent.map((m) => m.id)).size, sent.length, 'each file has a number of its own');
});

test('the window may stay open for any time; an app that says nothing at all is not waited for', async () => {
  const sent = [];
  const files = new AppFiles((m) => sent.push(m), 20);
  const open = files.save('a', 'x');
  files.answered(sent[0].id, 'open');
  const silent = files.save('b', 'y');
  assert.equal(await silent, 'silent');
  await sleep(40);
  files.answered(sent[1].id, 'saved'); // too late, and for nobody
  files.answered(sent[0].id, 'saved');
  assert.equal(await open, 'saved');
});

test('Backup saved is said for a file that was written, and for nothing else', () => {
  assert.equal(backupSavedText('saved')[0], 'Backup saved');
  const words = new Set();
  for (const state of ['cancelled', 'failed', 'none', 'silent', '']) {
    const [title, text] = backupSavedText(state);
    assert.equal(title, 'Backup not saved', state);
    assert.ok(text.length > 20 && !/saved\b.*keep/i.test(text));
    words.add(text);
  }
  assert.equal(words.size, 4, 'each says its own reason (no answer: the same words as an unknown one)');
  assert.match(backupSavedText('none')[1], /Link another device/);
  assert.match(NO_FILES_RESTORE, /Link another device/);
});

test('both apps and the page speak of it with the same words', () => {
  const page = read('web/js/friendsapp.js');
  const android = read('mobile/android/app/src/main/java/net/gamernova/controltogether/FriendsWeb.kt');
  const ios = read('mobile/ios/ControlTogether/FriendsWeb.swift');
  assert.match(page, /window\.ctFileSaved = /);
  for (const app of [android, ios]) {
    assert.ok(app.includes('"save-file"'));
    assert.ok(app.includes('ctFileSaved('));
  }
  // Choosing a file: an iPhone's web view has its own window for it, Android's asks the app
  assert.match(android, /override fun onShowFileChooser/);
  assert.match(android, /ctFriends\.noFiles\(\)/);
  assert.match(page, /noFiles: \(\) => panel\.noFiles\(\)/);
});
