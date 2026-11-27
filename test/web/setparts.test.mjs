// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's question (web/js/setparts.js ask()) shows what the app's box shows
// (gui/src/qml/ConfirmDialog.qml on controls/ModalDialog.qml): its kind and icon, the small
// line, the paragraphs, the answers named by what they do, red where it can't be undone.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { askShape, restQuestion } from '../../web/js/setparts.js';

test('a plain question: Continue and Cancel, the question badge, no small line', () => {
  const s = askShape('Restart?', 'The picture changes after a restart.');
  assert.equal(s.kind, 'question');
  assert.equal(s.icon, 'help');
  assert.equal(s.kicker, '');
  assert.equal(s.yes, 'Continue');
  assert.equal(s.no, 'Cancel');
  assert.equal(s.danger, false);
  assert.equal(s.focus, 'yes');
  assert.deepEqual(s.paragraphs, ['The picture changes after a restart.']);
});

test('each kind has the app\'s icon; a danger box is red unless it says otherwise', () => {
  assert.equal(askShape('t', 'x', { kind: 'info' }).icon, 'info');
  assert.equal(askShape('t', 'x', { kind: 'warning' }).icon, 'alert');
  assert.equal(askShape('t', 'x', { kind: 'done' }).icon, 'check');
  const del = askShape('Delete it?', 'x', { kind: 'danger' });
  assert.equal(del.icon, 'trash');
  assert.equal(del.danger, true);
  assert.equal(askShape('t', 'x', { kind: 'danger', danger: false }).danger, false);
  // A warning that replaces something: red as well, with its own icon
  const keys = askShape('Keys only?', 'x', { kind: 'warning', icon: 'keyboard', danger: true, yes: 'Replace my keys' });
  assert.equal(keys.icon, 'keyboard');
  assert.equal(keys.danger, true);
  assert.equal(keys.yes, 'Replace my keys');
  // Anything else is a question
  assert.equal(askShape('t', 'x', { kind: 'nonsense' }).kind, 'question');
});

test('paragraphs come apart at blank lines; the size follows the text as in the app', () => {
  const s = askShape('t', 'One.\n\nTwo.\n  \nThree.');
  assert.deepEqual(s.paragraphs, ['One.', 'Two.', 'Three.']);
  assert.equal(askShape('Quit?', '').size, 'small');
  assert.deepEqual(askShape('Quit?', '').paragraphs, []);
  assert.equal(askShape('t', 'A short sentence.').size, 'medium');
  assert.equal(askShape('t', 'x'.repeat(261)).size, 'wide');
  assert.equal(askShape('t', 'x'.repeat(261), { size: 'small' }).size, 'small');
});

test('the chat\'s delete question starts on Cancel', () => {
  const s = askShape('Delete for everybody?', 'x', { kind: 'danger', icon: 'chat', kicker: 'Chat', yes: 'Delete', focus: 'no' });
  assert.equal(s.focus, 'no');
  assert.equal(s.kicker, 'Chat');
  assert.equal(s.icon, 'chat');
});

test('a question whose × and Escape are an answer of their own', () => {
  assert.equal(askShape('t', 'x').dismiss, false);
  assert.equal(askShape('t', 'x', { dismiss: true }).dismiss, true);
});

test('leaving as the last one out: rest mode or leave it on, the × stays, as the app asks', () => {
  const q = restQuestion('Mara', true);
  assert.equal(q.title, 'Put Mara’s console into rest mode?');
  assert.equal(q.text, 'You’re the last one here. Rest mode ends the session for Mara too.');
  const s = askShape(q.title, q.text, q.o);
  assert.equal(s.kind, 'question');
  assert.equal(s.icon, 'moon');
  assert.equal(s.kicker, 'Leaving Mara’s room');
  assert.equal(s.yes, 'Rest mode');
  assert.equal(s.no, 'Leave it on');
  assert.equal(s.danger, false);
  assert.equal(s.dismiss, true);
  assert.equal(s.focus, 'yes');
});

test('an older host lets everybody decide: rest mode is red and says it ends it for all', () => {
  const q = restQuestion('Mara', false);
  const s = askShape(q.title, q.text, q.o);
  assert.equal(s.kind, 'warning');
  assert.equal(s.no, 'Just leave');
  assert.equal(s.danger, true);
  assert.match(q.text, /everybody in the room/);
});

test('a host without a name', () => {
  const q = restQuestion('  ', true);
  assert.equal(q.title, 'Put the host’s console into rest mode?');
  assert.equal(q.o.kicker, 'Leaving the room');
  assert.equal(q.text, 'You’re the last one here. Rest mode ends the session for the host too.');
});
