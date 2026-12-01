// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A game computer's Game Mode and Desktop Mode in a room (from 0.9.7): the stream info's last three
// flag bits as the host writes them (coplay/src/protocol.cpp GcModeBits), a friend's request to
// switch, and the connecting screen while it switches, in the app's words.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import * as P from '../../web/js/proto.js';
import { connectChange, connectPhase, connectView } from '../../web/js/connectscreen.js';

test('the flags\' last three bits: which way it switches, and the mode where guests may switch it', () => {
  // As the host writes them: 1 to the desktop, 2 to Game Mode, 3 its desktop asks; 4 and 5 guests
  // may switch it in Game Mode / Desktop Mode; 6 they may, while its desktop asks (back to Game Mode)
  const expect = [
    [0, 0, 0], [1, 1, 0], [2, 2, 0], [3, 3, 0], [4, 0, 1], [5, 0, 2], [6, 3, 2],
    // From 0.9.10: the host's app comes back to its game computer after a drop
    [7, P.GC_RECONNECTING, 0],
  ];
  for (const [bits, switching, mode] of expect) {
    // The other flags (PS5, DualSense, the source, asleep) do not reach into them
    const flags = (bits << 5) | 0x1f;
    assert.deepEqual(P.gcModesOf(flags), { gcSwitching: switching, gcMode: mode }, String(bits));
  }
  assert.deepEqual(P.gcModesOf(0x1f), { gcSwitching: 0, gcMode: 0 }, 'a host before 0.9.7 sends none');
});

test('a friend asks for Desktop Mode or Game Mode: the packet type and the mode', () => {
  assert.equal(P.PT.ModeSwitchUp, 0x1f);
  assert.deepEqual([...P.modeSwitchFrame(2)], [0x1f, 2]);
  assert.deepEqual([...P.modeSwitchFrame(1)], [0x1f, 1]);
});

const JOINED = { failed: false, stage: true, talk: false, asleep: false, waking: false, picture: true, pictureSeen: true };
const COMPUTER = { codec: 0, width: 1920, height: 1080, fps: 60, ps5: true, source: 1, asleep: false, gcSwitching: 0, gcMode: 0 };

test('while it switches, the connecting screen; the picture back, it fades into the game', () => {
  assert.equal(connectPhase({ ...JOINED, switching: true }), 'switching', 'also with a picture seen before');
  assert.equal(connectPhase({ ...JOINED, switching: false }), '');
  assert.equal(connectChange('switching', ''), 'fade');
  assert.equal(connectPhase({ ...JOINED, switching: true, asleep: true }), 'asleep', 'a sleeping console comes first');
});

test('its words, as the app\'s switching screen', () => {
  const to = (way) => connectView('switching', { host: 'Mara', stream: { ...COMPUTER, gcSwitching: way } });
  assert.equal(to(1).title, 'Switching to Desktop Mode');
  assert.equal(to(2).title, 'Switching to Game Mode');
  assert.equal(to(3).title, 'Choose what to share');
  assert.equal(to(1).subtitle, 'The game computer changes modes. You stay connected: the picture comes back in a moment.');
  assert.match(to(3).subtitle, /asks on its own screen what to share/);
  assert.deepEqual(to(2).steps, ['Switching modes', 'The picture comes']);
  assert.equal(to(2).step, 0);
});

test('the host comes back to its game computer after a drop: the room stays, in the app\'s words', () => {
  const view = connectView('switching', { host: 'Mara', stream: { ...COMPUTER, gcSwitching: P.GC_RECONNECTING } });
  assert.equal(P.GC_RECONNECTING, 5);
  assert.equal(view.title, 'Reconnecting to the game computer');
  assert.match(view.subtitle, /You stay in the room/);
  assert.deepEqual(view.steps, ['Reaching it again', 'The picture comes']);
  assert.equal(connectPhase({ ...JOINED, switching: true }), 'switching');
});
