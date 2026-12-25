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

/** A part of a file: from `from` to the end of that function. */
const part = (source, from, to = '\n    }\n') => {
  assert.ok(source.includes(from), from);
  return source.slice(source.indexOf(from), source.indexOf(to, source.indexOf(from)));
};

test('a link to the line one is in already keeps the place in it', () => {
  const main = android('MainActivity.kt');
  const app = ios('App.swift');
  // Nothing is asked: the link leads to where one is
  assert.match(part(main, 'private fun joinFromOutside('), /outside\?\.leadsTo\(q\.queue, queueLinkName\) == true\) outside = null/);
  assert.match(part(app, 'func open(_ text: String)'), /outside\?\.leads\(to: q\.queue, by: RoomLinks\.nameIn\(q\.link\)\) == true \{ outside = nil \}/);
  // Asked all the same (a console plays here, a room link not seen before): the same queue again keeps the place and the
  // turn, and only another session ends
  assert.match(part(main, 'private fun join('), /q\.queue == queue && !q\.state\.value\.over\) \{\s*if \(session != null && queueTicket\.isEmpty\(\)\) leave\(keepQueue = true\)\s*joinedQuiet = quiet\s*\} else openQueue\(/);
  assert.match(part(app, 'func openQueue('), /if session != nil, queueFrom\?\.id != id \|\| queueWait\?\.now\.over != false \{ leave\(\) \}\s*joinedQuiet = quiet\s*if let q = queueWait, q\.queue == id, !q\.now\.over \{ return \}/);
});

test('a room link ends what is on here only once it is known that it leads somewhere', () => {
  const main = android('MainActivity.kt');
  const app = ios('App.swift');
  // With the answer to the question only an invite straight into a room ends something, or the link of a queue
  const answer = part(main, 'private fun joinOutside(');
  const answerIos = part(app, 'func joinOutside(');
  for (const [code, room] of [[answer, 'if (invite.room.isEmpty()) {'], [answerIos, 'if invite.room.isEmpty {']]) {
    const before = code.slice(0, code.indexOf(room));
    assert.ok(before.length > 0 && !/\bleave(Queue|Console)?\(\)/.test(before));
    const after = code.slice(code.indexOf('\n        }\n', code.indexOf(room)));
    assert.match(after, /^\n {8}\}\n {8}join\(invite\.text/);
  }
  assert.match(answer, /if \(!invite\.queue\) \{ if \(session != null\) leave\(\) else leaveQueue\(\) \}\s*if \(consoleSession != null\) leaveConsole\(\)/);
  assert.match(answerIos, /if !invite\.queue \{\s*if session != nil \{ leave\(\) \}\s*if queueWait != nil \{ leaveQueue\(\) \}\s*\}\s*if consoleSession != nil \{ leaveConsole\(\) \}/);
  // A room link: once the look-up has answered; a line is left where it leads into a room
  assert.match(part(main, 'private fun join('), /\.onSuccess \{\s*if \(QueueWait\.inLink\(it\)\.isEmpty\(\)\) \{ if \(session != null\) leave\(\) else leaveQueue\(\) \}\s*if \(consoleSession != null\) leaveConsole\(\)\s*join\(it, /);
  const look = part(app, 'func join(_ invite: String');
  assert.match(look, /let target = try await RoomLinks\.lookup\(name: roomLink\)\s*if consoleSession != nil \{ leaveConsole\(\) \}\s*switch target/);
  assert.match(look, /case \.invite\(let resolved\):[^\n]*\n[^\n]*\n\s*if session != nil \{ leave\(\) \}\s*if queueWait != nil \{ leaveQueue\(\) \}\s*join\(resolved, /);
});

test('Join again in a turn from a viewer queue goes back into it with its ticket', () => {
  assert.match(part(android('MainActivity.kt'), 'private fun joinAgain('), /val ticket = if \(queueWait != null\) queueTicket else ""[\s\S]*if \(ticket\.isNotEmpty\(\)\) join\(queueInvite, .*ticket = ticket/);
  assert.match(part(ios('App.swift'), 'func again('), /if let t = queueTurn, let q = queueWait, q\.now\.state == "called" \|\| q\.now\.state == "playing" \{[\s\S]*join\(t\.invite, .*ticket: t\.ticket/);
});

test('a call from the line that comes during another session stays, so that a link to that line leads into the turn', () => {
  assert.match(part(android('MainActivity.kt'), 'private fun queueCalled('), /: Boolean \{\s*val q = queueWait \?: return false\s*if \(session != null\) return false\s[\s\S]*join\([\s\S]*return true$/);
  assert.match(android('QueueWait.kt'), /ticket != called && onCalled\(invite, ticket\)\) called = ticket\n/);
  assert.match(part(ios('App.swift'), 'private func queueCalled('), /-> Bool \{\s*guard let q = queueWait, session == nil, consoleSession == nil else \{ return false \}\s[\s\S]*join\([\s\S]*return true$/);
  assert.match(ios('ViewerQueue.swift'), /ticket != called \{\s*if onCalled\?\(invite, ticket\) \?\? true \{ called = ticket \}/);
});

test('Start right away leaves alone who joins by a link or waits in a line', () => {
  const main = android('MainActivity.kt');
  const app = ios('App.swift');
  assert.match(part(main, 'private fun startRightAway('), /if \(startedRightAway \|\| session != null \|\| consoleSession != null \|\| outside != null \|\| queueWait != null \|\|/);
  assert.match(part(app, 'private func startRightAway('), /guard !startedRightAway, session == nil, consoleSession == nil, outside == nil, queueWait == nil,/);
  // Nor while a room link is looked up
  assert.match(part(main, 'private fun joinOutside('), /outside = null\s*startedRightAway = true/);
  assert.match(part(app, 'func joinOutside('), /outside = nil\s*startedRightAway = true/);
});
